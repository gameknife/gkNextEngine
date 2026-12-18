"""Audit a fresh NextWanderingNorth --asset-trace log, not a shipping manifest."""
import argparse
from pathlib import Path
import re
import shutil
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SCAD = "assets/scad/source/frostline/"
SOUND = "assets/sounds/nextwandering/"
MODULES = {"carrier.scad", "station.scad", "relay.scad"}
CUES = "deep high ice idle pull received reel road skid_ice skid_road skid_snow snow"
SKIES = ("river_road_2 canary_wharf_1k kloppenheim_01_puresky_1k kloppenheim_07_1k std_env "
         "rainforest_trail_1k studio_small_03_1k studio_small_09_1k sunset_fairway_1k "
         "umhlanga_sunrise_1k shanghai_bund_1k")
FONTS = "Roboto-Regular Roboto-BoldCondensed DroidSansFallback fa-regular-400 fa-solid-900 fa-brands-400 gamepad-icons"


def stage_probe(paths):
    """Build a fresh loose-file Windows test tree without paks or local overrides."""
    build = ROOT / "out/build"
    source = build / "windows"
    executable = source / "bin/NextWanderingNorth.exe"
    if not executable.is_file():
        raise SystemExit("Build NextWanderingNorth first")
    stage = Path(tempfile.mkdtemp(prefix="north-probe-", dir=build))
    (stage / "bin").mkdir()
    for file in [executable, *(source / "bin").glob("*.dll")]:
        shutil.copy2(file, stage / "bin")
    for path in sorted(paths):
        if not (source / path).is_file():
            continue  # The optional HDR catalogue may be available only in paks.
        target = stage / path
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source / path, target)
    print(f"Staged in {stage}")
    print(f".\\gnb.bat --preset {stage.name} validate --script assets/agentscripts/nextwandering-north-relay.agentscript.json")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trace", type=Path)
    parser.add_argument("--stage", action="store_true", help="stage a fresh Windows probe under out/build")
    args = parser.parse_args()
    seen = {s.strip().replace("\\", "/") for s in args.trace.read_text(encoding="utf-8-sig").splitlines() if s.strip()}
    required = {SCAD + m for m in MODULES} | {
        "assets/configs/frostline/north.json", "assets/configs/frostline/jobs.json",
        SOUND + "idle.wav", SOUND + "road.wav", SOUND + "received.wav",
    }
    allowed = required | {"assets/configs/cvar_default.json", "assets/scad/lib/gk_texgraph.scad"}
    allowed.update(SOUND + c + ".wav" for c in CUES.split())
    # The engine probes its HDR catalogue. Optional entries may come from paks.
    skies = {f"assets/textures/{s}.hdr" for s in SKIES.split()}
    allowed.update(f"assets/fonts/{f}.ttf" for f in FONTS.split())
    errors = ["missing from trace: " + p for p in sorted(required - seen)]
    for path in sorted(seen - allowed - skies):
        if not re.fullmatch(r"assets/shaders/[\w.-]+\.spv", path):
            errors.append("undeclared asset: " + path)
    # Fonts bypass the trace. Also check cues that only play on other surfaces.
    for path in sorted(allowed):
        if not (ROOT / path).is_file():
            errors.append("missing source: " + path)
    for name in sorted(MODULES):
        source = (ROOT / SCAD / name).read_text(encoding="utf-8")
        for dep in re.findall(r"\b(?:use|include)\s*<([^>]+)>", source):
            if dep not in MODULES:
                errors.append(f"{name}: undeclared module {dep}")
    if errors:
        raise SystemExit("\n".join(errors))
    print(f"North dependencies OK ({len(seen)} distinct traced paths)")
    if args.stage:
        stage_probe(allowed | seen)


if __name__ == "__main__":
    main()
