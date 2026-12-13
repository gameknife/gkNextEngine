"""Run independent NextWandering processes against one disposable validation slot."""
import json
import os
from pathlib import Path
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[2]
GNB = ROOT / ("gnb.bat" if os.name == "nt" else "gnb.sh")
SCRIPTS = ROOT / "assets" / "agentscripts"


def check(name, value, op="eq"):
    return dict(type="assert", query="game." + name, op=op, value=value, fatal=True)


def run(slot, script):
    env = dict(os.environ, NW_TEST_SAVE_SLOT=slot.name)
    subprocess.run([str(GNB), "validate", "--script", str(script)], cwd=ROOT, env=env, check=True)


def probe(slot, name, actions):
    # Use the normal menu and keep this fixture out of the shipped assets.
    steps = [
        {"type": "wait-frames", "readyQuery": "scene.ready", "n": 10},
        check("mode", "menu"),
        {"type": "key", "code": "RETURN"},
        {"type": "wait-until", "query": "game.mode", "op": "eq",
         "value": "drive", "timeoutMs": 120000, "fatal": True},
        {"type": "wait-frames", "readyQuery": "scene.ready", "n": 45},
        check("resumed", True),
        *actions,
    ]
    path = slot / (name + ".agentscript.json")
    path.write_text(json.dumps(dict(name=name, target="NextWandering", waitReady=False, steps=steps)),
                    encoding="utf-8")
    subprocess.run([str(GNB), "validate", "--lint", str(path)], cwd=ROOT, check=True)
    run(slot, path)


def write_fixture(path, doc):
    # Version 1 uses FNV-1a over the compact, sorted UTF-8 payload.
    payload = json.dumps(doc["data"], sort_keys=True, separators=(",", ":"), ensure_ascii=False)
    checksum = 2166136261
    for byte in payload.encode("utf-8"):
        checksum = ((checksum ^ byte) * 16777619) & 0xffffffff
    doc["checksum"] = checksum
    path.write_text(json.dumps(doc), encoding="utf-8")


def verify(slot):
    file = slot / "shift.json"
    run(slot, SCRIPTS / "nextwandering-save-write.agentscript.json")
    original = file.read_bytes()
    partial = json.loads(original)
    area = partial["data"]["areas"]["surface"]
    assert [n for key, n in area["book"]["tasks"] if key[0] == "west_bridge"] == [1]
    assert area["book"]["bays"][area["active"]][0][1] == "girder"
    assert area["book"]["beds"][area["active"]] == "flat"
    assert area["book"]["setups"][area["active"]] == {"engine": "heavy", "tires": "snow"}

    run(slot, SCRIPTS / "nextwandering-save-read.agentscript.json")
    probe(slot, "nw-checkpoint-complete", [
        check("shiftComplete", True), check("pendingResult", True), check("bayUsed", 0),
        check("hopperVisible", False), check("resumeSite", "ridge_obs"),
        check("heavyEngine", True), check("tires", "snow"),
        check("flatbed", True), check("frameVisible", False), check("bayCapacity", 2),
        {"type": "key", "code": "RETURN"}, check("review", "report"),
        {"type": "key", "code": "ESCAPE"}, check("pendingResult", False),
        {"type": "key", "code": "w", "action": "down"},
        {"type": "wait-until", "query": "game.playerX", "op": "gt", "value": -577,
         "timeoutMs": 20000, "fatal": True},
        {"type": "key", "code": "w", "action": "up"},
    ])
    assert json.loads(file.read_bytes())["data"]["areas"]["surface"]["reportSeen"]

    # Leave the partially loaded lead truck at a removed site. A different truck
    # is active and must retain its own fuel and bulk cargo at a non-fuelling depot.
    cars = area["vehicles"]
    lead = area["active"]
    other = next(key for key in cars if key != lead)
    cars[lead].update(station="retired_site", fuel=211.0)
    cars[other].update(station="warehouse", fuel=143.0)
    area["active"] = other
    write_fixture(slot / "shift.bak", partial)
    file.write_bytes(b'{"version":1,')
    probe(slot, "nw-checkpoint-repair", [
        check("heavyEngine", False), check("tires", "road"),
        check("requiredDone", 1), check("resumeSite", "warehouse"), check("bayCargo", "flint_bulk"),
        check("fuel", 142, "gt"), check("fuel", 144, "lt"), check("saveStatus", "ready"),
    ])
    fixed = json.loads(file.read_bytes())["data"]["areas"]["surface"]
    assert fixed["active"] == other
    assert fixed["vehicles"][lead] == {"station": "garage", "fuel": 211.0}
    assert fixed["book"]["bays"] == area["book"]["bays"]
    assert fixed["book"]["beds"] == area["book"]["beds"]
    assert fixed["book"]["setups"] == area["book"]["setups"]
    print("Verified partial delivery, bridge crossing, completed shift, backup, vehicle IDs, fuel and parking.")


if __name__ == "__main__":
    base = Path(tempfile.gettempdir()) / "NextWandering-validation"
    base.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=base, prefix="verify-") as directory:
        verify(Path(directory))
