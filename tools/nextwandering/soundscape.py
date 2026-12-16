#!/usr/bin/env python3
"""NextWandering soundscape audio: original fallback wind, and a local trial import.

    python tools/nextwandering/soundscape.py synth                # original wind beds (committed)
    python tools/nextwandering/soundscape.py import --source DIR  # local trial copies (never committed)
    python tools/nextwandering/soundscape.py status
    python tools/nextwandering/soundscape.py clean                # remove the local trial copies

`synth` writes assets/sounds/nextwandering/soundscape/amb/wind_open.wav and wind_strong.wav: filtered
noise, no recordings. They are what NextWanderingNorth and a checkout without trial files hear.

`import` reads an audio export of SnowRunner that you made from your own installed copy: DIR holds
SnowRunner_环境氛围音效/ (WAV) and SnowRunner_背景音乐/ (FLAC). It cuts seamless loops, trims the spot
sounds, normalises loudness (beds -26 LUFS, spots -22, music -18) and writes WAV loops and MP3 music
(the engine is built without FLAC) into <runtime root>/local/nextwandering/soundscape/ of every desktop
build under out/build/ (or --runtime-root). That is third-party audio for local listening only: it
stays out of git and out of any package. Restart the game after importing.

The file names the game knows are in assets/configs/nextwandering/soundscape.json; the mapping from
the export is TRIAL below. Requires NumPy and ffmpeg (PATH, --ffmpeg, or the imageio_ffmpeg package).
"""
from __future__ import annotations

import argparse
import json
import math
import shutil
import subprocess
import sys
import wave
from dataclasses import dataclass
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
ASSETS = ROOT / "assets/sounds/nextwandering/soundscape"
CONFIG = ROOT / "assets/configs/nextwandering/soundscape.json"
LOCAL = Path("local/nextwandering/soundscape")
AMB = "SnowRunner_环境氛围音效"
MUS = "SnowRunner_背景音乐/music"

BED_LUFS, SPOT_LUFS, MUSIC_LUFS = -26.0, -22.0, -18.0
BED_RATE, SPOT_RATE = 32000, 32000


# --- the trial mapping --------------------------------------------------------------------------
# No birds, wolves or deer: the surface of a wandering Earth is frozen dead. Night loops, wind, the
# groan of cold steel, ice under load.

@dataclass(frozen=True)
class Bed:
    source: str
    seconds: float | None = None  # None: the whole loop
    start: float = 0.0


@dataclass(frozen=True)
class Spots:
    folder: str
    count: int
    stem: str


@dataclass(frozen=True)
class Music:
    source: str
    note: str


TRIAL_BEDS = {
    "amb/wind_open.wav": Bed(f"{AMB}/amb/amb_ru_winter/amb_ru_winter_night_open_loop.wav", 75, 20),
    "amb/wind_strong.wav": Bed(f"{AMB}/amb/amb_ru_winter/amb_dom_ru_winter_day_wind_strong_loop.wav", 75, 30),
    "amb/wind_howl.wav": Bed(f"{AMB}/actors/actor_ru_winter_wind_howl_01_loop.wav"),
    "amb/industry.wav": Bed(f"{AMB}/amb/domains/amb_dom_us_winter_industrial_loop.wav", 75, 40),
    "amb/ice.wav": Bed(f"{AMB}/amb/amb_ru_winter/amb_dom_ru_winter_lake_rnd_set/amb_dom_ru_winter_lake_loop__1.wav"),
    "amb/garage.wav": Bed(f"{AMB}/amb/amb_garage_loop_00.wav"),
}

TRIAL_SPOTS = [
    Spots(f"{AMB}/amb/amb_ru_winter/amb_ru_winter_night_open_wind_snow_rnd_set", 9, "spots/gust"),
    Spots(f"{AMB}/amb/amb_us_winter/amb_us_winter_night_windgust_rnd_set", 8, "spots/ridge_gust"),
    Spots(f"{AMB}/amb/domains/amb_dom_winter_industrial_creaky_rnd_set", 7, "spots/creak"),
    Spots(f"{AMB}/amb/domains/amb_dom_winter_industrial_gust_rnd_set", 7, "spots/station_gust"),
    Spots(f"{AMB}/amb/amb_ru_winter/amb_ru_winter_ship_metal_moan_rnd_set", 8, "spots/moan"),
    Spots(f"{AMB}/amb/domains/amb_dom_winter_ice_stress_rnd_set", 10, "spots/ice"),
]

# Kola: slow guitar. Calm tracks are the steady ones; the darkest, slowest pieces go to the film and
# the story beats, the long six-minute swell to the shift's end, the brightest to the epilogue.
TRIAL_MUSIC = {
    "music/calm_a.mp3": Music(f"{MUS}/kola/kola_day__2.flac", "steady, mid tempo"),
    "music/calm_b.mp3": Music(f"{MUS}/kola/kola_day__3.flac", "sparse, slowest of the day set"),
    "music/calm_c.mp3": Music(f"{MUS}/kola/kola_morning__2.flac", ""),
    "music/calm_d.mp3": Music(f"{MUS}/kola/kola_morning__3.flac", ""),
    "music/calm_e.mp3": Music(f"{MUS}/kola/kola_morning__4.flac", "long quiet opening"),
    "music/calm_f.mp3": Music(f"{MUS}/kola/kola_evening__1.flac", ""),
    "music/calm_g.mp3": Music(f"{MUS}/kola/kola_day__4.flac", "quiet 40 s opening, then full"),
    "music/prologue.mp3": Music(f"{MUS}/kola/kola_evening__2.flac", "darkest, warm low guitar"),
    "music/story_a.mp3": Music(f"{MUS}/kola/kola_night__2.flac", "builds to the biggest peak"),
    "music/story_b.mp3": Music(f"{MUS}/kola/kola_day__1.flac", "near silent opening, wide arc"),
    "music/finale.mp3": Music(f"{MUS}/kola/kola_night__1.flac", "slowest; six-minute crescendo"),
    "music/epilogue.mp3": Music(f"{MUS}/kola/kola_morning__1.flac", "brightest: dawn after the crisis"),
    "music/garage.mp3": Music(f"{MUS}/kola/garage_kola.flac", ""),
    "music/sting_intro.mp3": Music(f"{MUS}/music_jingle_kola_level_intro.flac", ""),
    "music/sting_task.mp3": Music(f"{MUS}/music_jingle_kola_task.flac", ""),
    "music/sting_contract.mp3": Music(f"{MUS}/music_jingle_kola_contract.flac", ""),
    "music/sting_relief.mp3": Music(f"{MUS}/music_jingle_kola_watchtower.flac", ""),
}


# --- audio helpers ------------------------------------------------------------------------------

def find_ffmpeg(explicit: str | None) -> str:
    if explicit:
        return explicit
    found = shutil.which("ffmpeg")
    if found:
        return found
    try:
        import imageio_ffmpeg  # type: ignore

        return imageio_ffmpeg.get_ffmpeg_exe()
    except ImportError:
        sys.exit("ffmpeg not found: put it on PATH, pass --ffmpeg, or pip install imageio-ffmpeg")


def decode(ffmpeg: str, path: Path, rate: int | None, channels: int | None) -> tuple[np.ndarray, int]:
    """Any file ffmpeg reads -> float32 (frames, channels)."""
    if channels is None:
        channels = probe_channels(ffmpeg, path)
    if rate is None:
        rate = probe_rate(ffmpeg, path)
    raw = subprocess.run([ffmpeg, "-v", "error", "-i", str(path), "-ac", str(channels), "-ar", str(rate),
                          "-f", "f32le", "-"], capture_output=True, check=True).stdout
    x = np.frombuffer(raw, np.float32).reshape(-1, channels)
    return np.ascontiguousarray(x), rate


def _probe(ffmpeg: str, path: Path) -> str:
    return subprocess.run([ffmpeg, "-hide_banner", "-i", str(path)], capture_output=True, text=True,
                          encoding="utf-8", errors="replace").stderr


def probe_channels(ffmpeg: str, path: Path) -> int:
    info = _probe(ffmpeg, path)
    return 1 if " mono" in info else 2


def probe_rate(ffmpeg: str, path: Path) -> int:
    import re

    m = re.search(r"(\d+) Hz", _probe(ffmpeg, path))
    return int(m.group(1)) if m else 44100


def _biquad_response(b, a, freqs, rate):
    z = np.exp(-2j * np.pi * freqs / rate)
    return (b[0] + b[1] * z + b[2] * z * z) / (a[0] + a[1] * z + a[2] * z * z)


def loudness(x: np.ndarray, rate: int) -> float:
    """Gated integrated loudness (ITU-R BS.1770-4), K-weighting applied in the frequency domain."""
    if x.ndim == 1:
        x = x[:, None]
    n = x.shape[0]
    if n == 0:
        return -120.0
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
    size = 1 << int(math.ceil(math.log2(n)))
    freqs = np.fft.rfftfreq(size, 1.0 / rate)
    gain = np.abs(_biquad_response(*shelf, freqs, rate) * _biquad_response(*hp, freqs, rate))
    block, step = int(0.4 * rate), int(0.1 * rate)
    power = None
    for c in range(x.shape[1]):
        y = np.fft.irfft(np.fft.rfft(x[:, c].astype(np.float64), size) * gain, size)[:n]
        if n <= block:
            p = np.array([np.mean(y * y)])
        else:
            csum = np.concatenate(([0.0], np.cumsum(y * y)))
            starts = np.arange(0, n - block + 1, step)
            p = (csum[starts + block] - csum[starts]) / block
        power = p if power is None else power + p
    lk = -0.691 + 10 * np.log10(power + 1e-20)
    gated = power[lk > -70.0]
    if gated.size == 0:
        return -120.0
    rel = -0.691 + 10 * math.log10(gated.mean()) - 10.0
    gated = power[(lk > -70.0) & (lk > rel)]
    return -0.691 + 10 * math.log10(gated.mean()) if gated.size else -120.0


def normalise(x: np.ndarray, rate: int, target: float, peak_db: float = -1.0) -> np.ndarray:
    lufs = loudness(x, rate)
    if lufs > -100.0:
        x = x * np.float32(10 ** ((target - lufs) / 20))
    ceiling = 10 ** (peak_db / 20)
    knee = ceiling * 0.8
    over = np.abs(x) > knee
    if over.any():
        # Round the few peaks above the knee into the ceiling instead of clipping them.
        x = x.copy()
        s = np.sign(x[over])
        x[over] = s * (knee + (ceiling - knee) * np.tanh((np.abs(x[over]) - knee) / (ceiling - knee)))
    return x.astype(np.float32)


def seamless(x: np.ndarray, rate: int, seconds: float | None, start: float, crossfade: float = 2.0) -> np.ndarray:
    """A loop whose end runs into its start: the head is blended with what followed the tail."""
    fade = int(crossfade * rate)
    begin = int(start * rate)
    length = (x.shape[0] - begin - fade) if seconds is None else int(seconds * rate)
    length = min(length, x.shape[0] - begin - fade)
    if length <= fade * 2:
        raise ValueError("source too short for a seamless loop")
    seg = x[begin:begin + length + fade]
    y = seg[:length].copy()
    t = (np.arange(fade, dtype=np.float32) + 0.5) / fade
    fin, fout = np.sin(t * np.pi / 2)[:, None], np.cos(t * np.pi / 2)[:, None]
    y[:fade] = seg[:fade] * fin + seg[length:length + fade] * fout
    return y


def trim(x: np.ndarray, rate: int, floor_db: float = -55.0) -> np.ndarray:
    hop = max(1, rate // 100)
    mono = np.abs(x).max(axis=1)
    frames = len(mono) // hop
    if frames < 3:
        return x
    env = mono[: frames * hop].reshape(frames, hop).max(axis=1)
    loud = np.nonzero(env > 10 ** (floor_db / 20))[0]
    if loud.size == 0:
        return x
    y = x[max(0, loud[0] * hop - hop): min(len(x), (loud[-1] + 2) * hop)].copy()
    fade = min(len(y) // 4, int(0.01 * rate))
    ramp = np.linspace(0, 1, fade, dtype=np.float32)[:, None]
    y[:fade] *= ramp
    y[-fade:] *= ramp[::-1]
    return y


def write_wav(path: Path, x: np.ndarray, rate: int) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    pcm = np.clip(np.rint(x * 32767.0), -32768, 32767).astype("<i2")
    with wave.open(str(path), "wb") as w:
        w.setnchannels(x.shape[1])
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(pcm.tobytes())


def write_mp3(ffmpeg: str, path: Path, x: np.ndarray, rate: int, bitrate: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run([ffmpeg, "-v", "error", "-y", "-f", "f32le", "-ar", str(rate), "-ac", str(x.shape[1]), "-i", "-",
                    "-c:a", "libmp3lame", "-b:a", bitrate, str(path)],
                   input=np.ascontiguousarray(x, np.float32).tobytes(), check=True)


# --- commands -----------------------------------------------------------------------------------

def runtime_roots(explicit: list[str] | None) -> list[Path]:
    if explicit:
        return [Path(p).resolve() for p in explicit]
    builds = ROOT / "out/build"
    return sorted(p for p in builds.iterdir() if (p / "bin").is_dir()) if builds.is_dir() else []


def config_files() -> list[str]:
    cfg = json.loads(CONFIG.read_text(encoding="utf-8"))
    files = [b["file"] for b in cfg["ambience"]["beds"]]
    files += [f for s in cfg["ambience"]["spots"] for f in s["files"]]
    files += [t if isinstance(t, str) else t["file"] for t in cfg["music"]["tracks"].values()]
    files += [s["file"] for s in cfg["music"]["stings"].values()]
    return files


def cmd_import(args) -> None:
    ffmpeg = find_ffmpeg(args.ffmpeg)
    source = Path(args.source)
    if not (source / AMB).is_dir() or not (source / MUS).is_dir():
        sys.exit(f"{source} needs {AMB}/ and {MUS}/")
    roots = runtime_roots(args.runtime_root)
    if not roots:
        sys.exit("no desktop build under out/build/: build NextWandering first or pass --runtime-root")
    staging = ROOT / "out/soundscape-trial"  # built once, copied into every runtime root
    if staging.exists():
        shutil.rmtree(staging)
    provenance = {}

    for name, bed in TRIAL_BEDS.items():
        x, rate = decode(ffmpeg, source / bed.source, BED_RATE, None)
        y = normalise(seamless(x, rate, bed.seconds, bed.start), rate, BED_LUFS)
        write_wav(staging / name, y, rate)
        provenance[name] = bed.source
        print(f"  {name:28s} {y.shape[0] / rate:5.1f} s  {y.shape[1]} ch  {loudness(y, rate):6.1f} LUFS")

    for group in TRIAL_SPOTS:
        files = sorted((source / group.folder).glob("*.wav"),
                       key=lambda p: int(''.join(c for c in p.stem.rsplit('_', 1)[-1] if c.isdigit()) or 0))
        if len(files) < group.count:
            sys.exit(f"{group.folder}: {len(files)} files, {group.count} needed")
        # Spread the picks over the whole set rather than taking the first few.
        picks = [files[round(i * (len(files) - 1) / max(1, group.count - 1))] for i in range(group.count)]
        for i, src in enumerate(picks, 1):
            x, rate = decode(ffmpeg, src, SPOT_RATE, 1)
            y = normalise(trim(x, rate), rate, SPOT_LUFS)
            name = f"{group.stem}_{i:02d}.mp3"
            write_mp3(ffmpeg, staging / name, y, rate, "96k")
            provenance[name] = str(src.relative_to(source)).replace("\\", "/")
        print(f"  {group.stem + '_*':28s} {group.count} spot sounds")

    for name, music in TRIAL_MUSIC.items():
        x, rate = decode(ffmpeg, source / music.source, 44100, 2)
        y = normalise(x, rate, MUSIC_LUFS)
        write_mp3(ffmpeg, staging / name, y, rate, "160k")
        provenance[name] = music.source
        print(f"  {name:28s} {y.shape[0] / rate:5.1f} s  {music.note}")

    missing = [f for f in config_files() if f not in provenance and not (ASSETS / f).exists()]
    if missing:
        print("warning: soundscape.json names files this import does not make:", ", ".join(missing))
    (staging / "SOURCE.json").write_text(json.dumps({
        "note": "Third-party audio from a local SnowRunner export, for local listening only. Never commit or ship.",
        "files": provenance}, ensure_ascii=False, indent=2), encoding="utf-8")
    for root in roots:
        target = root / LOCAL
        if target.exists():
            shutil.rmtree(target)
        shutil.copytree(staging, target)
        print(f"-> {target}")
    shutil.rmtree(staging)
    print("Restart NextWandering to hear them (sounds are cached per process).")


def cmd_clean(args) -> None:
    for root in runtime_roots(args.runtime_root):
        target = root / LOCAL
        if target.exists():
            shutil.rmtree(target)
            print(f"removed {target}")


def cmd_status(args) -> None:
    files = config_files()
    for root in runtime_roots(args.runtime_root) or [None]:
        local = root / LOCAL if root else None
        have_local = sum(1 for f in files if local and (local / f).exists())
        have_asset = sum(1 for f in files if (ASSETS / f).exists())
        print(f"{root or '(no build)'}: {have_local}/{len(files)} local trial files, {have_asset} original assets")
        for f in files:
            where = "local" if local and (local / f).exists() else "asset" if (ASSETS / f).exists() else "-"
            if args.verbose or where == "-":
                print(f"   {where:5s} {f}")


# --- original fallback --------------------------------------------------------------------------

def cmd_synth(args) -> None:
    """Gusting polar wind from filtered noise. Every modulation runs a whole number of cycles over the
    loop, and the noise is circular, so the file loops without a seam."""
    rate, seconds = 22050, 16
    n = rate * seconds
    t = np.arange(n) / n  # 0..1 over the loop
    rng = np.random.default_rng(17)
    freqs = np.fft.rfftfreq(n, 1 / rate)

    def band(lo: float, hi: float, tilt: float = 0.0) -> np.ndarray:
        spec = np.fft.rfft(rng.standard_normal(n))
        shape = np.exp(-0.5 * ((np.log(np.maximum(freqs, 1.0)) - math.log(math.sqrt(lo * hi))) /
                               (0.5 * math.log(hi / lo))) ** 2)
        shape *= np.maximum(freqs, 1.0) ** tilt
        spec *= shape
        spec[freqs < 25] = 0
        y = np.fft.irfft(spec, n)
        return y / np.std(y)

    def swell(*cycles: tuple[int, float]) -> np.ndarray:
        e = sum(np.sin(2 * np.pi * (k * t + phase)) / k ** 0.5 for k, phase in cycles)
        e = (e - e.min()) / (e.max() - e.min())
        return e

    def wind(strength: float) -> np.ndarray:
        gust = swell((1, 0.1), (2, 0.6), (3, 0.3), (5, 0.8), (7, 0.15)) ** (1.4 - 0.5 * strength)
        drift = swell((1, 0.45), (3, 0.05), (4, 0.7))
        rumble = band(40, 200) * (0.55 + 0.45 * gust)
        # The body moves between four bands as the gusts rise: it reads as the wind's pitch drifting.
        bands = [(260, 420), (380, 640), (560, 900), (820, 1400), (1200, 2400)]
        body = sum(band(lo, hi) * np.clip(1.2 * gust - 0.3 * i + 0.25 * drift, 0, None) ** 1.5
                   for i, (lo, hi) in enumerate(bands))
        hiss = band(2200, 7000, tilt=-0.2) * gust ** 2.2
        whistle = band(980, 1150) * np.clip(gust - 0.55, 0, None) ** 2 * (0.6 + strength)
        y = 0.45 * rumble + 0.8 * body + (0.30 + 0.35 * strength) * hiss + 0.45 * whistle
        return y[:, None].astype(np.float32)

    for name, strength in (("amb/wind_open.wav", 0.0), ("amb/wind_strong.wav", 1.0)):
        y = normalise(wind(strength), rate, BED_LUFS)
        write_wav(ASSETS / name, y, rate)
        print(f"{ASSETS / name}: {seconds} s, {loudness(y, rate):.1f} LUFS")


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("synth", help="write the original fallback wind beds into assets/")
    imp = sub.add_parser("import", help="convert a local SnowRunner audio export into the local trial folder")
    imp.add_argument("--source", required=True, help="folder holding the SnowRunner_* exports")
    imp.add_argument("--ffmpeg")
    status = sub.add_parser("status", help="which files the game will find")
    status.add_argument("-v", "--verbose", action="store_true")
    clean = sub.add_parser("clean", help="remove the local trial copies")
    for p in (imp, status, clean):
        p.add_argument("--runtime-root", action="append", help="desktop runtime root (default: out/build/*)")
    args = ap.parse_args()
    {"synth": cmd_synth, "import": cmd_import, "status": cmd_status, "clean": cmd_clean}[args.cmd](args)


if __name__ == "__main__":
    main()
