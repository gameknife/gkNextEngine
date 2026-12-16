"""Prepare user-supplied vehicle WAVs for local audition only. Never writes to assets/."""
import argparse
from pathlib import Path
import wave

import numpy as np

BANKS = {"scout": "jeep_wrangler", "light": "int_loadstar_1700"}
COMMON = {
    "gear": "truck_gear_shift_medium_rnd_set/truck_gear_shift_medium_rnd__2",
    "heavy_gear": "truck_gear_shift_heavy_rnd_set/truck_gear_shift_heavy_rnd__1",
    "diff": "truck_diff_lock_rnd_set/truck_diff_lock_rnd__1",
    "awd": "truck_awd_rnd_set/truck_awd_rnd__2",
    "brake": "truck_brake_release_rnd_set/truck_brake_release_rnd__1",
    "bump": "truck_stress_small_rnd_set/truck_stress_small_rnd__2",
    "fit": "truck_addon_add", "latch": "truck_pack", "release": "truck_unpack",
    "hand_on": "truck_handbrake_switch", "hand_off": "truck_handbrake_switch_off",
}


def prepare(src, dst, loop=False):
    with wave.open(str(src), "rb") as w:
        if w.getsampwidth() != 2:
            raise ValueError(f"Expected signed 16-bit PCM in {src}")
        rate = w.getframerate()
        x = np.frombuffer(w.readframes(w.getnframes()), "<i2").reshape(-1, w.getnchannels()).mean(axis=1) / 32768
    x -= x.mean()
    if dst.name == "start.wav" and dst.parent.name == "scout":
        # Keep cranking and ignition. Let the interactive RPM mix take over the tail.
        x = x[round(rate * 1.12):round(rate * 4.24)]
        x[:rate // 50] *= np.linspace(0, 1, rate // 50)
        x[-(rate // 2):] *= np.linspace(1, 0, rate // 2)
    if loop:
        # Crossfade the last 45 ms into the beginning, leaving a continuous loop boundary.
        n = min(len(x) // 4, round(rate * 0.045))
        fade = np.linspace(0, np.pi / 2, n)
        x[:n] = x[-n:] * np.cos(fade) + x[:n] * np.sin(fade)
        x = x[:-n]
    peak = max(abs(x))
    if peak < 0.0001:
        raise ValueError(f"Empty cue {src}")
    x *= min(0.94 / peak, (0.165 if loop else 0.135) / x.std())
    dst.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(dst), "wb") as w:
        w.setparams((1, 2, rate, 0, "NONE", ""))
        w.writeframes(np.rint(x * 32767).astype("<i2").tobytes())
    print(dst.name, round(len(x) / rate, 2), round(x.std(), 3))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, required=True)
    parser.add_argument("--runtime-root", type=Path, required=True)
    args = parser.parse_args()
    root = args.source / "trucks"
    out = args.runtime_root / "local/nextwandering/vehicles"
    for bank, truck in BANKS.items():
        for cue in ("idle", "pull", "high", "start", "stop"):
            name = "low" if cue == "pull" else cue
            prepare(root / truck / f"{truck}_{name}.wav", out / bank / f"{cue}.wav",
                    cue not in ("start", "stop"))
    for cue in ("start", "stop"):
        prepare(root / "azov_4220_antarctic" / f"azov_4220_antarctic_{cue}.wav", out / "heavy" / f"{cue}.wav")
    for cue in ("start", "loop", "stop"):
        prepare(root / "krs_58_bandit" / f"krs_58_bandit_crane_move_{cue}.wav",
                out / f"hoist_{cue}.wav", cue == "loop")
    for cue, path in COMMON.items():
        prepare(root / "common" / (path + ".wav"), out / (cue + ".wav"))
    prepare(root / "jeep_wrangler/jeep_wrangler_gear_shift__2.wav", out / "scout/gear.wav")


if __name__ == "__main__":
    main()
