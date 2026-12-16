"""Audio helpers for the voice-over pipeline: WAV I/O, resampling, trimming, loudness, channel effects.

NumPy only (no scipy / ffmpeg), so the pipeline runs on a bare checkout. Every function takes and
returns mono float32 in [-1, 1] at an explicit sample rate.
"""
from __future__ import annotations

import io
import math
import shutil
import struct
import subprocess
import wave
import zlib
from pathlib import Path

import numpy as np


# --- WAV I/O ---------------------------------------------------------------------------------------

def read_wav_bytes(data: bytes) -> tuple[np.ndarray, int]:
    """Decode a RIFF/WAVE file: PCM 16/24/32-bit, IEEE float 32/64, or WAVE_FORMAT_EXTENSIBLE of those."""
    if data[:4] != b"RIFF" or data[8:12] != b"WAVE":
        raise ValueError("not a RIFF/WAVE file")
    pos = 12
    fmt = None
    pcm = None
    while pos + 8 <= len(data):
        cid, size = data[pos:pos + 4], struct.unpack_from("<I", data, pos + 4)[0]
        body = data[pos + 8:pos + 8 + size]
        if cid == b"fmt ":
            tag, channels, rate, _, _, bits = struct.unpack_from("<HHIIHH", body)
            if tag == 0xFFFE and len(body) >= 26:
                tag = struct.unpack_from("<H", body, 24)[0]  # sub-format GUID starts with the real tag
            fmt = (tag, channels, rate, bits)
        elif cid == b"data":
            # Streamed WAVs sometimes carry a 0 / 0xFFFFFFFF data size: take the rest of the file.
            pcm = data[pos + 8:] if size in (0, 0xFFFFFFFF) else body
        pos += 8 + size + (size & 1)
    if fmt is None or pcm is None:
        raise ValueError("WAV without fmt or data chunk")
    tag, channels, rate, bits = fmt
    if tag == 1 and bits == 16:
        x = np.frombuffer(pcm[: len(pcm) // 2 * 2], "<i2").astype(np.float32) / 32768.0
    elif tag == 1 and bits == 24:
        b = np.frombuffer(pcm[: len(pcm) // 3 * 3], np.uint8).reshape(-1, 3)
        v = b[:, 0].astype(np.int32) | (b[:, 1].astype(np.int32) << 8) | (b[:, 2].astype(np.int32) << 16)
        v = np.where(v >= 1 << 23, v - (1 << 24), v)
        x = v.astype(np.float32) / float(1 << 23)
    elif tag == 1 and bits == 32:
        x = np.frombuffer(pcm[: len(pcm) // 4 * 4], "<i4").astype(np.float32) / float(1 << 31)
    elif tag == 3 and bits == 32:
        x = np.frombuffer(pcm[: len(pcm) // 4 * 4], "<f4").astype(np.float32)
    elif tag == 3 and bits == 64:
        x = np.frombuffer(pcm[: len(pcm) // 8 * 8], "<f8").astype(np.float32)
    else:
        raise ValueError(f"unsupported WAV format tag {tag} / {bits} bit")
    if channels > 1:
        x = x[: len(x) // channels * channels].reshape(-1, channels).mean(axis=1)
    return np.ascontiguousarray(x, dtype=np.float32), rate


def read_wav(path: Path) -> tuple[np.ndarray, int]:
    return read_wav_bytes(Path(path).read_bytes())


def pcm16_to_wav_bytes(pcm: bytes, rate: int) -> bytes:
    buf = io.BytesIO()
    with wave.open(buf, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(pcm)
    return buf.getvalue()


def write_wav(path: Path, x: np.ndarray, rate: int) -> None:
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    pcm = (np.clip(x, -1.0, 1.0) * 32767.0).round().astype("<i2").tobytes()
    tmp = path.with_suffix(path.suffix + ".tmp")
    tmp.write_bytes(pcm16_to_wav_bytes(pcm, rate))
    tmp.replace(path)


def find_ffmpeg() -> str:
    root = Path(__file__).resolve().parents[2]
    for candidate in (
        root / "src/ThirdParty/ffmpeg/bin/ffmpeg.exe",
        root / "src/ThirdParty/ffmpeg/bin/ffmpeg",
        root / "out/build/windows/bin/ffmpeg.exe",
        root / "out/build/linux/bin/ffmpeg",
        root / "out/build/macos-arm64/bin/ffmpeg",
    ):
        if candidate.is_file():
            return str(candidate)
    found = shutil.which("ffmpeg")
    if found:
        return found
    raise RuntimeError("ffmpeg not found (run `gnb paks fetch ffmpeg` or install ffmpeg on PATH)")


def write_mp3(path: Path, x: np.ndarray, rate: int, bitrate: str = "192k", channels: int = 2) -> None:
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    pcm = (np.clip(x, -1.0, 1.0) * 32767.0).round().astype("<i2").tobytes()
    # MPEG-2 Layer III (<=24kHz) caps at 160 kbps; upsample to 44.1kHz when >=192 kbps.
    kbps = int(bitrate.lower().rstrip("k")) if bitrate.lower().rstrip("k").isdigit() else 192
    out_rate = max(rate, 44100) if kbps >= 192 else rate
    tmp = path.with_suffix(".tmp.mp3")
    cmd = [
        find_ffmpeg(), "-y", "-hide_banner", "-loglevel", "error",
        "-f", "s16le", "-ar", str(rate), "-ac", "1", "-i", "pipe:0",
        "-c:a", "libmp3lame", "-b:a", bitrate, "-ar", str(out_rate), "-ac", str(channels),
        str(tmp),
    ]
    res = subprocess.run(cmd, input=pcm, capture_output=True)
    if res.returncode != 0:
        tmp.unlink(missing_ok=True)
        raise RuntimeError(f"ffmpeg mp3 encode failed: {res.stderr.decode('utf-8', 'replace')[:300]}")
    tmp.replace(path)


# --- basic DSP -------------------------------------------------------------------------------------

def db(x: float) -> float:
    return 20.0 * math.log10(max(x, 1e-12))


def gain(dbv: float) -> float:
    return 10.0 ** (dbv / 20.0)


def resample(x: np.ndarray, src: int, dst: int) -> np.ndarray:
    """Band-limited resampling in the frequency domain (fine for clips of a few seconds)."""
    if src == dst or len(x) == 0:
        return x.astype(np.float32)
    n = len(x)
    m = max(1, int(round(n * dst / src)))
    spec = np.fft.rfft(x)
    keep = min(len(spec), m // 2 + 1)
    out = np.zeros(m // 2 + 1, dtype=complex)
    out[:keep] = spec[:keep]
    y = np.fft.irfft(out, m) * (m / n)
    return y.astype(np.float32)


def lfilter(b, a, x: np.ndarray) -> np.ndarray:
    """Direct-form II transposed biquad (len(b) == len(a) == 3)."""
    b0, b1, b2 = (v / a[0] for v in b)
    a1, a2 = a[1] / a[0], a[2] / a[0]
    y = np.empty_like(x, dtype=np.float64)
    z1 = z2 = 0.0
    for i, s in enumerate(x.astype(np.float64)):
        out = b0 * s + z1
        z1 = b1 * s - a1 * out + z2
        z2 = b2 * s - a2 * out
        y[i] = out
    return y.astype(np.float32)


def spectral_shape(x: np.ndarray, rate: int, low_hz: float, high_hz: float, slope_hz: float = 120.0) -> np.ndarray:
    """Zero-phase band-pass with smooth (raised-cosine) skirts; high_hz <= 0 means no low-pass."""
    if len(x) == 0:
        return x
    n = 1 << int(math.ceil(math.log2(len(x) + rate // 10)))
    spec = np.fft.rfft(x, n)
    f = np.fft.rfftfreq(n, 1.0 / rate)
    g = np.ones_like(f)
    if low_hz > 0:
        g *= np.clip((f - (low_hz - slope_hz)) / (2 * slope_hz), 0, 1)
    if high_hz > 0:
        g *= np.clip(((high_hz + slope_hz) - f) / (2 * slope_hz), 0, 1)
    g = 0.5 - 0.5 * np.cos(np.pi * g)
    return np.fft.irfft(spec * g, n)[: len(x)].astype(np.float32)


# --- trimming and loudness -------------------------------------------------------------------------

def trim_silence(x: np.ndarray, rate: int, head_pad: float = 0.06, tail_pad: float = 0.12,
                 floor_db: float = -50.0, below_peak_db: float = 40.0) -> np.ndarray:
    hop = max(1, rate // 100)
    frames = len(x) // hop
    if frames < 3:
        return x
    rms = np.sqrt(np.mean(x[: frames * hop].reshape(frames, hop) ** 2, axis=1) + 1e-12)
    thresh = max(gain(floor_db), rms.max() * gain(-below_peak_db))
    voiced = np.nonzero(rms > thresh)[0]
    if len(voiced) == 0:
        return x
    a = max(0, voiced[0] * hop - int(head_pad * rate))
    b = min(len(x), (voiced[-1] + 1) * hop + int(tail_pad * rate))
    y = x[a:b].copy()
    fade = min(len(y) // 4, int(0.008 * rate))
    if fade > 1:
        ramp = np.linspace(0.0, 1.0, fade, dtype=np.float32)
        y[:fade] *= ramp
        y[-fade:] *= ramp[::-1]
    return y


def _k_weighting(rate: int):
    """ITU-R BS.1770 K-weighting biquads at any sample rate (pre-filter shelf, RLB high-pass)."""
    f0, g, q = 1681.974450955533, 3.999843853973347, 0.7071752369554196
    k = math.tan(math.pi * f0 / rate)
    vh = 10 ** (g / 20)
    vb = vh ** 0.4996667741545416
    a0 = 1 + k / q + k * k
    shelf = ([(vh + vb * k / q + k * k) / a0, 2 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0],
             [1.0, 2 * (k * k - 1) / a0, (1 - k / q + k * k) / a0])
    f0, q = 38.13547087602444, 0.5003270373238773
    k = math.tan(math.pi * f0 / rate)
    a0 = 1 + k / q + k * k
    hp = ([1.0, -2.0, 1.0], [1.0, 2 * (k * k - 1) / a0, (1 - k / q + k * k) / a0])
    return shelf, hp


def loudness_lufs(x: np.ndarray, rate: int) -> float:
    """Gated integrated loudness (BS.1770-4); short clips fall back to one block over the whole clip."""
    if len(x) == 0:
        return -120.0
    shelf, hp = _k_weighting(rate)
    y = lfilter(*hp, lfilter(*shelf, x))
    block, step = int(0.4 * rate), int(0.1 * rate)
    if len(y) <= block:
        powers = np.array([np.mean(y.astype(np.float64) ** 2)])
    else:
        starts = range(0, len(y) - block + 1, step)
        powers = np.array([np.mean(y[s:s + block].astype(np.float64) ** 2) for s in starts])
    lk = -0.691 + 10 * np.log10(powers + 1e-20)
    gated = powers[lk > -70.0]
    if len(gated) == 0:
        return -120.0
    rel = -0.691 + 10 * math.log10(gated.mean()) - 10.0
    gated = powers[(lk > -70.0) & (lk > rel)]
    if len(gated) == 0:
        return -120.0
    return -0.691 + 10 * math.log10(gated.mean())


def normalize(x: np.ndarray, rate: int, target_lufs: float, peak_db: float) -> np.ndarray:
    lufs = loudness_lufs(x, rate)
    if lufs > -100:
        x = x * gain(target_lufs - lufs)
    return soft_limit(x, peak_db)


def soft_limit(x: np.ndarray, peak_db: float) -> np.ndarray:
    """Leave everything below the knee alone; round the rest into the ceiling."""
    ceiling = gain(peak_db)
    knee = ceiling * 0.8
    y = x.astype(np.float32).copy()
    over = np.abs(y) > knee
    if over.any():
        s = np.sign(y[over])
        excess = (np.abs(y[over]) - knee) / (ceiling - knee)
        y[over] = s * (knee + (ceiling - knee) * np.tanh(excess))
    return y


# --- channel effects -------------------------------------------------------------------------------

def seed_of(text: str) -> int:
    return zlib.crc32(text.encode("utf-8"))


def _noise(rng: np.random.Generator, n: int, rate: int, low: float, high: float) -> np.ndarray:
    v = spectral_shape(rng.standard_normal(n).astype(np.float32), rate, low, high)
    peak = np.abs(v).max() if len(v) else 0.0
    return v / peak if peak > 0 else v


def _squelch(rng: np.random.Generator, rate: int, seconds: float, level_db: float, low: float, high: float) -> np.ndarray:
    n = max(1, int(seconds * rate))
    env = np.exp(-np.linspace(0, 5, n)).astype(np.float32)
    env[: max(1, n // 20)] *= np.linspace(0, 1, max(1, n // 20), dtype=np.float32)
    return _noise(rng, n, rate, low, high) * env * gain(level_db)


def apply_channel(x: np.ndarray, rate: int, preset: dict, seed: int) -> np.ndarray:
    """Channel colour from a preset in voiceover.json "channels" (see docs for the keys)."""
    if not preset:
        return x
    rng = np.random.default_rng(seed)
    y = spectral_shape(x, rate, float(preset.get("lowHz", 0)), float(preset.get("highHz", 0)))
    drive = float(preset.get("drive", 0))
    if drive > 0:
        peak = np.abs(y).max() or 1.0
        y = np.tanh(y / peak * drive) / math.tanh(drive) * peak
    dropouts = float(preset.get("dropouts", 0))
    if dropouts > 0 and len(y) > rate // 4:
        # Signal fades: short gaps where the voice sinks under the static, never at the very start.
        t = int(0.25 * rate)
        while t < len(y):
            t += int(rng.uniform(0.25, 0.9) * rate)
            if rng.random() < dropouts and t < len(y):
                n = int(rng.uniform(0.06, 0.22) * rate)
                gate = np.ones(min(n, len(y) - t), dtype=np.float32) * gain(float(preset.get("dropoutDb", -24)))
                ramp = min(len(gate) // 3, int(0.01 * rate))
                if ramp > 1:
                    gate[:ramp] = np.linspace(1, gate[ramp], ramp)
                    gate[-ramp:] = np.linspace(gate[-ramp - 1], 1, ramp)
                y[t:t + len(gate)] *= gate
                t += n
    low, high = float(preset.get("lowHz", 300)), float(preset.get("highHz", 3400)) or rate / 2.2
    pre = _squelch(rng, rate, 0.07, float(preset.get("squelchDb", -26)), low, high) if preset.get("squelch") else np.zeros(0, np.float32)
    post = _squelch(rng, rate, 0.11, float(preset.get("squelchDb", -26)), low, high) if preset.get("squelch") else np.zeros(0, np.float32)
    pad = int(0.03 * rate) if preset.get("squelch") else 0
    y = np.concatenate([pre, np.zeros(pad, np.float32), y, np.zeros(pad, np.float32), post])
    noise_db = preset.get("noiseDb")
    if noise_db is not None:
        y = y + _noise(rng, len(y), rate, low, high) * gain(float(noise_db))
    crackle = float(preset.get("crackle", 0))
    if crackle > 0:
        clicks = rng.random(len(y)) < crackle / rate
        y = y + clicks.astype(np.float32) * rng.uniform(-1, 1, len(y)).astype(np.float32) * gain(-20)
    return y.astype(np.float32)


# --- placeholder voice -----------------------------------------------------------------------------

PITCH_HZ = {("male", "low"): 105, ("male", "medium"): 125, ("male", "high"): 150,
            ("female", "low"): 175, ("female", "medium"): 205, ("female", "high"): 235}


def placeholder(text: str, rate: int, gender: str, pitch: str, seed: int, chars_per_second: float = 4.3) -> np.ndarray:
    """A hummed stand-in with the timing of real Mandarin speech, for testing timing before models exist."""
    rng = np.random.default_rng(seed)
    f0 = PITCH_HZ.get((gender, pitch), 140)
    pieces = []
    for ch in text:
        if ch in "，。！？、；：…—,.!?;: ":
            pieces.append(np.zeros(int((0.22 if ch in "。！？…" else 0.12) * rate), np.float32))
            continue
        n = int(rate / chars_per_second * rng.uniform(0.8, 1.1))
        t = np.arange(n) / rate
        contour = f0 * (1 + 0.12 * np.sin(2 * np.pi * rng.uniform(1.5, 3.5) * t + rng.uniform(0, 6)))
        phase = 2 * np.pi * np.cumsum(contour) / rate
        tone = 0.6 * np.sin(phase) + 0.25 * np.sin(2 * phase) + 0.1 * np.sin(3 * phase)
        env = np.sin(np.pi * np.clip(t / (n / rate), 0, 1)) ** 0.6
        pieces.append((tone * env * 0.3).astype(np.float32))
    return np.concatenate(pieces) if pieces else np.zeros(int(0.3 * rate), np.float32)
