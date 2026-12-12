"""Original N-017 transport cues. No input recordings or third-party samples.

Run python tools/nextwandering/drive_audio.py from this checkout (requires NumPy).
The four beds have six-second periods, shared with the in-game mixer.
"""
from pathlib import Path
import wave

import numpy as np

OUT = Path(__file__).resolve().parents[2] / "assets/sounds/nextwandering"
RATE = 24000
DURATION = 6
T = np.arange(RATE * DURATION) / RATE
TAU = 2 * np.pi


def noise(seed, centre, width):
    # Filter a circular noise buffer in the frequency domain to keep the join clean.
    rng = np.random.default_rng(seed)
    spectrum = np.fft.rfft(rng.standard_normal(T.size))
    freq = np.fft.rfftfreq(T.size, 1 / RATE)
    spectrum *= np.exp(-0.5 * ((freq - centre) / width) ** 2)
    spectrum[freq < 32] = 0
    signal = np.fft.irfft(spectrum)
    return signal / np.std(signal)


def write(name, signal):
    pcm = np.rint(np.tanh(signal) * 28500).astype("<i2")
    with wave.open(str(OUT / (name + ".wav")), "wb") as stream:
        stream.setparams((1, 2, RATE, 0, "NONE", ""))
        stream.writeframes(pcm.tobytes())


def motor(base, seed):
    phase = TAU * base * T + 0.18 * np.sin(TAU * 2 * T) + 0.35 * np.sin(TAU * 0.5 * T)
    engine = sum(np.sin(n * phase + n**2) / n**1.25 for n in range(1, 9))
    pulses = (0.5 + 0.5 * np.sin(phase / 4)) ** 4
    return 0.48 * engine + 0.13 * noise(seed, 110, 55) + (0.04 + pulses * 0.14) * noise(seed + 1, 510, 210)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    write("idle", motor(48, 7))
    write("pull", motor(88, 12) + 0.08 * np.sin(TAU * 352 * T + np.sin(TAU * T)))
    churn = (0.65 + 0.35 * np.sin(TAU * 7 * T + 0.5 * np.sin(TAU * 3 * T)))
    write("snow", churn * (0.34 * noise(18, 430, 200) + 0.18 * noise(19, 2800, 1400)))
    ratchet = (0.5 + 0.5 * np.sin(TAU * 17 * T)) ** 9
    write("reel", 0.25 * np.sin(TAU * 196 * T + 0.4 * np.sin(TAU * 17 * T)) +
          0.11 * np.sin(TAU * 588 * T) + ratchet * 0.48 * noise(25, 1500, 670))
    # Coupling impact followed by a two-note radio acknowledgement.
    ack = noise(32, 160, 95) * np.exp(-T * 22) * 0.8
    for start, hz in [(0.11, 660), (0.24, 990)]:
        x = np.maximum(T - start, 0)
        ack += 0.48 * np.sin(TAU * hz * x) * np.exp(-x * 12)
    write("received", ack[:RATE])


if __name__ == "__main__":
    main()
