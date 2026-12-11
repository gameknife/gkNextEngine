#!/usr/bin/env python3
"""
Beat alignment capture tool for NextWandering.

Drives NextWandering via `gnb validate` using native CVar `nw.shotTime` to capture
deterministic screenshots into `out/nextwandering/align/`, either at the beat starts
(`--beats 1-10`) or at arbitrary shot times (`--times 0.25,3.25,12.75`). If matching
reference frames exist in `external/nextwandering_ref/` (gitignored; `beat_<n>.jpg` for
beats, `t_<shot seconds, 2 decimals>.jpg` such as `t_12.75.jpg` for times; shot time =
reference video time - 2.75 s), it writes side-by-side + 50% overlay comparison sheets.
Reference footage stays outside the repository and the paks.

`--take antarctic` captures the second long take (scene longtake_antarctic.scad, references in
`external/nextwandering2_ref/`, shot time = reference video time - 260.83 s).

`--view "x,y,z>tx,ty,tz"` (SCAD coordinates) frames any corner of the map with the free camera
instead of the film camera, at each `--times` shot time (machines and route vehicles still follow
the shot clock); those captures are `v_<time>.jpg` and get no comparison sheet.
"""

from __future__ import annotations

import argparse
import json
import subprocess
import sys
import tempfile
from pathlib import Path

BEAT_TIMES = [0.0, 5.0, 9.0, 16.8, 21.3, 26.3, 30.15, 34.3, 41.3, 48.3]
# Second long take: scene, reference directory and beat starts (gameplay.json takes[].shot.beatTimes)
TAKES = {
    "surface": {"scene": "assets/scad/source/wandering/longtake_surface.scad", "ref": "nextwandering_ref",
                "beats": BEAT_TIMES},
    "antarctic": {"scene": "assets/scad/source/wandering/longtake_antarctic.scad", "ref": "nextwandering2_ref",
                  "beats": [0.0, 8.0, 14.0, 21.0, 27.0, 35.0, 39.0, 52.0, 57.5, 67.5]},
}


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


def parse_times(spec: str) -> list[float]:
    return sorted(set(float(p) for p in spec.split(",") if p.strip()))


def find_reference(ref_dir: Path, stem: str) -> Path | None:
    for ext in (".jpg", ".jpeg", ".png"):
        candidate = ref_dir / f"{stem}{ext}"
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
    parser.add_argument("--beats", default="1-10", help="Beat list/range, e.g. 1-10 or 1,4,7,10")
    parser.add_argument("--times", default="", help="Comma-separated shot times; overrides --beats")
    parser.add_argument("--frames", type=int, default=45, help="Warm-up frames per beat")
    parser.add_argument("--width", type=int, default=1280)
    parser.add_argument("--height", type=int, default=720)
    parser.add_argument("--ui", action="store_true", help="Include ImGui HUD / letterbox in captures")
    parser.add_argument("--view", default="", help="Free camera 'x,y,z>tx,ty,tz' (SCAD) instead of the film camera")
    parser.add_argument("--take", default="surface", choices=sorted(TAKES), help="Which long take to capture")
    args = parser.parse_args()
    take = TAKES[args.take]
    beat_times = take["beats"]

    repo_root = Path(__file__).resolve().parents[2]
    out_dir = repo_root / "out" / "nextwandering" / "align"
    ref_dir = repo_root / "external" / take["ref"]
    out_dir.mkdir(parents=True, exist_ok=True)

    if args.view and not args.times:
        print("--view needs --times", file=sys.stderr)
        return 1
    if args.times:
        prefix = "v" if args.view else "t"
        captures = [(f"{prefix}_{t:.2f}", t) for t in parse_times(args.times)]
    else:
        captures = [(f"beat_{b}", beat_times[b - 1]) for b in parse_beats(args.beats)]
    if not captures:
        print(f"No valid beats selected (1..{len(BEAT_TIMES)}).", file=sys.stderr)
        return 1

    steps = [
        {"type": "cvar", "name": "nw.plumeLockToShot", "set": True},
        {"type": "cvar", "name": "nw.letterbox", "set": bool(args.ui)},
    ]
    for stem, t in captures:
        shot_step = {"type": "screenshot", "out": f"screenshots/nw_align_{stem}"}
        if args.ui:
            shot_step["ui"] = True
        steps.append({"type": "cvar", "name": "nw.shotTime", "set": t})
        if args.view:
            steps.extend([
                {"type": "cvar", "name": "nw.debugWarp", "set": ""},
                {"type": "cvar", "name": "nw.debugWarp", "set": f"#{args.view}"},
            ])
        steps.extend([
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
    script["scene"] = take["scene"]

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

    for stem, _ in captures:
        req = f"screenshots/nw_align_{stem}"
        src = shot_map.get(req)
        if src is None or not src.exists():
            print(f"[align] warning: missing captured image for {stem} ({req})", file=sys.stderr)
            continue
        dst = out_dir / f"{stem}.jpg"
        dst.write_bytes(src.read_bytes())
        ref = find_reference(ref_dir, stem)
        if ref is not None:
            make_comparison(dst, ref, out_dir / f"{stem}_compare.jpg")
            print(f"[align] {stem} compared with {ref.name} -> {out_dir / f'{stem}_compare.jpg'}")
        else:
            print(f"[align] {stem} captured -> {dst}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
