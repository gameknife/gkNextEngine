#!/usr/bin/env python3
"""
Beat alignment capture tool for NextWandering.

Drives NextWandering via `gnb validate` using native CVar `nw.shotTime` to capture
deterministic screenshots for beats 1..9 into `out/nextwandering/align/`. If matching
reference frames (`beat_1.jpg`..`beat_9.jpg` or `.png`) exist in
`external/nextwandering_ref/` (gitignored), generates side-by-side and 50% overlay
comparison sheets automatically.
"""

from __future__ import annotations

import argparse
import json
import subprocess
import sys
import tempfile
from pathlib import Path

BEAT_TIMES = [0.0, 4.6, 7.4, 12.6, 15.8, 19.2, 27.8, 32.4, 37.8, 45.4, 52.5]


def parse_beats(spec: str) -> list[int]:
    beats: list[int] = []
    for part in spec.split(","):
        part = part.strip()
        if not part:
            continue
        if "-" in part:
            lo, hi = part.split("-", 1)
            beats.extend(range(int(lo), int(hi) + 1))
        else:
            beats.append(int(part))
    return sorted(set(b for b in beats if 1 <= b <= len(BEAT_TIMES)))


def find_reference(ref_dir: Path, beat: int) -> Path | None:
    for ext in (".jpg", ".jpeg", ".png"):
        candidate = ref_dir / f"beat_{beat}{ext}"
        if candidate.exists():
            return candidate
    return None


def make_comparison(shot_path: Path, ref_path: Path, out_path: Path) -> None:
    try:
        from PIL import Image
    except ImportError:
        print("[align] Pillow not installed; skipping overlay composite")
        return
    shot = Image.open(shot_path).convert("RGB")
    ref = Image.open(ref_path).convert("RGB").resize(shot.size)
    blend = Image.blend(ref, shot, 0.5)
    canvas = Image.new("RGB", (shot.width * 3, shot.height))
    canvas.paste(ref, (0, 0))
    canvas.paste(shot, (shot.width, 0))
    canvas.paste(blend, (shot.width * 2, 0))
    canvas.save(out_path, quality=92)


def main() -> int:
    parser = argparse.ArgumentParser(description="Capture NextWandering long-take beats for alignment.")
    parser.add_argument("--beats", default="1-11", help="Beat list/range, e.g. 1-11 or 1,4,7,11")
    parser.add_argument("--frames", type=int, default=45, help="Warm-up frames per beat")
    parser.add_argument("--width", type=int, default=1280)
    parser.add_argument("--height", type=int, default=720)
    parser.add_argument("--ui", action="store_true", help="Include ImGui HUD / letterbox in captures")
    args = parser.parse_args()

    repo_root = Path(__file__).resolve().parents[2]
    out_dir = repo_root / "out" / "nextwandering" / "align"
    ref_dir = repo_root / "external" / "nextwandering_ref"
    out_dir.mkdir(parents=True, exist_ok=True)

    beats = parse_beats(args.beats)
    if not beats:
        print(f"No valid beats selected (1..{len(BEAT_TIMES)}).", file=sys.stderr)
        return 1

    steps = [
        {"type": "cvar", "name": "nw.plumeLockToShot", "set": True},
        {"type": "cvar", "name": "nw.letterbox", "set": bool(args.ui)},
    ]
    for beat in beats:
        t = BEAT_TIMES[beat - 1]
        shot_step = {"type": "screenshot", "out": f"screenshots/nw_align_beat_{beat}"}
        if args.ui:
            shot_step["ui"] = True
        steps.extend([
            {"type": "cvar", "name": "nw.shotTime", "set": t},
            {"type": "wait-frames", "n": args.frames},
            shot_step,
        ])

    script = {
        "name": "nextwandering_align",
        "target": "NextWandering",
        "defaults": {"waitFrames": 2, "stepTimeoutMs": 20000},
        "viewport": {"width": args.width, "height": args.height},
        "steps": steps,
    }

    with tempfile.NamedTemporaryFile("w", suffix=".agentscript.json", delete=False, encoding="utf-8") as tmp:
        json.dump(script, tmp, indent=2)
        tmp_path = Path(tmp.name)

    gnb = str(repo_root / ("gnb.bat" if sys.platform == "win32" else "gnb.sh"))
    try:
        proc = subprocess.run([gnb, "validate", "--script", str(tmp_path)], cwd=repo_root)
        if proc.returncode != 0:
            return proc.returncode
    finally:
        tmp_path.unlink(missing_ok=True)

    preset = "windows" if sys.platform == "win32" else ("macos-arm64" if sys.platform == "darwin" else "linux")
    report_path = repo_root / "out" / "build" / preset / "agent_reports" / "nextwandering_align.json"
    if not report_path.exists():
        print(f"[align] missing validation report: {report_path}", file=sys.stderr)
        return 1

    report = json.loads(report_path.read_text(encoding="utf-8"))
    shot_map: dict[str, Path] = {}
    for step in report.get("steps", []):
        if step.get("type") == "screenshot" and step.get("requestedOut") and step.get("out"):
            shot_map[step["requestedOut"]] = Path(step["out"])

    for beat in beats:
        req = f"screenshots/nw_align_beat_{beat}"
        src = shot_map.get(req)
        if src is None or not src.exists():
            print(f"[align] warning: missing captured image for beat {beat} ({req})", file=sys.stderr)
            continue
        dst = out_dir / f"beat_{beat}.jpg"
        dst.write_bytes(src.read_bytes())
        ref = find_reference(ref_dir, beat)
        if ref is not None:
            make_comparison(dst, ref, out_dir / f"beat_{beat}_compare.jpg")
            print(f"[align] beat {beat} compared with {ref.name} -> {out_dir / f'beat_{beat}_compare.jpg'}")
        else:
            print(f"[align] beat {beat} captured -> {dst}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
