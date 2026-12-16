"""Run independent NextWandering processes against one disposable validation slot."""
import json
import os
from pathlib import Path
import subprocess
import tempfile
import sys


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
    run(slot, SCRIPTS / "fixtures" / "nextwandering-save-write.agentscript.json")
    original = file.read_bytes()
    partial = json.loads(original)
    area = partial["data"]["areas"]["surface"]
    assert [n for key, n in area["book"]["tasks"] if key[0] == "west_bridge"] == [1]
    assert area["book"]["bays"][area["active"]][0][1] == "girder"
    assert area["book"]["beds"][area["active"]] == "flat"
    assert area["book"]["setups"][area["active"]] == {"engine": "heavy", "tires": "snow", "lamps": False, "guard": False, "rack": False}

    run(slot, SCRIPTS / "fixtures" / "nextwandering-save-read.agentscript.json")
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


def verify_garage(slot):
    # Save a favorite without fitting it, then resume through the regular menu.
    writer = json.loads((SCRIPTS / "nextwandering-garage.agentscript.json").read_bytes())
    favorite = next(i for i, step in enumerate(writer["steps"]) if step.get("code") == "p")
    end = next(i for i, step in enumerate(writer["steps"]) if i > favorite and step.get("code") == "ESCAPE")
    writer["steps"][favorite:favorite] = [dict(type="key", code=k) for k in ("6", "7", "8")]
    end += 3
    writer["steps"] = writer["steps"][:end+1]
    writer["name"] = "nw-garage-write"
    path = slot / "nw-garage-write.agentscript.json"
    path.write_text(json.dumps(writer), encoding="utf-8")
    subprocess.run([str(GNB), "validate", "--lint", str(path)], cwd=ROOT, check=True)
    run(slot, path)
    file = slot / "shift.json"
    area = json.loads(file.read_bytes())["data"]["areas"]["surface"]
    lead = area["active"]
    assert area["vehicles"][lead]["preset"] == {"heavy": True, "tires": "snow", "bed": "flat", "lamps": True, "guard": True, "rack": True}
    assert area["book"]["beds"][lead] == "framed"
    assert all("preset" not in car for k, car in area["vehicles"].items() if k != lead)
    probe(slot, "nw-garage-read", [
        check("garagePreset", True), check("flatbed", False), check("heavyEngine", False),
        dict(type="key", code="k"), check("workshop", True), dict(type="key", code="l"),
        check("garageParts", 7), check("frameVisible", False), check("tires", "road"), dict(type="key", code="RETURN"),
        check("flatbed", True), check("heavyEngine", True), check("tires", "snow"),
    ])
    print("Verified garage preset identity and independent preview, cancellation and installation.")


def verify_trailers(slot):
    file = slot / "shift.json"

    def area():
        return json.loads(file.read_bytes())["data"]["areas"]["surface"]

    def key(code):
        return dict(type="key", code=code)

    def warp(at):
        return [dict(type="cvar", name="nw.debugWarp", set=at), dict(type="wait-frames", n=80),
                dict(type="wait-until", query="game.speedKmh", op="lt", value=1.5, fatal=True)]

    # Reuse actual workshop and freight inputs up to the fully loaded S05.
    writer = json.loads((SCRIPTS / "nextwandering-semi-relay.agentscript.json").read_bytes())
    end = next(i for i, step in enumerate(writer["steps"]) if step.get("value") == "girder,girder,cable")
    writer["steps"] = writer["steps"][:end+1] + warp("@-269,180,-102") + [key("ESCAPE"), key("F6")]
    writer["name"] = "nw-trailer-write"
    path = slot / "nw-trailer-write.agentscript.json"
    path.write_text(json.dumps(writer), encoding="utf-8")
    subprocess.run([str(GNB), "validate", "--lint", str(path)], cwd=ROOT, check=True)
    run(slot, path)
    loaded = area()
    assert loaded["book"]["semiTow"] == ["", loaded["active"]]
    assert not loaded["S05"]["legs"] and len(loaded["book"]["bays"]["S05"]) == 3
    probe(slot, "nw-trailer-detach", [
        check("coupled", True), check("bayCargo", "girder,girder,cable"),
        check("semiZ", -300, "gt"), key("y"), check("coupled", False),
        check("semiUsed", 5), check("bayUsed", 0), check("nextStop", "S05"),
    ])
    parked = area()
    assert parked["S05"]["legs"] and parked["book"]["bays"] == loaded["book"]["bays"]
    assert parked["book"]["semiTow"] == ["", ""]
    # Exercise invalid link fallback without touching a real player profile.
    good = json.loads(file.read_bytes())
    write_fixture(slot / "shift.bak", good)
    good["data"]["areas"]["surface"]["book"]["semiTow"][1] = "missing"
    write_fixture(file, good)
    probe(slot, "nw-trailer-recover", [
        check("coupled", False), check("nextStop", "S05"),
        *warp("@-269,180,-102"), check("semiUsed", 5),
        key("ESCAPE"), key("5"), key("7"), key("RETURN"), check("bayUsed", 0),
    ])
    fixed = area()
    assert fixed["book"]["bays"]["S05"] == [] and fixed["S05"]["legs"]
    assert fixed["book"]["tasks"] == loaded["book"]["tasks"]
    assert fixed["S04"] == loaded["S04"]
    # Restore the same mixed load with an overturned trailer. Invalid poses must not
    # reattach the truck, discard any item, or credit delivery at the destination.
    damaged = json.loads(file.read_bytes())
    damaged["data"]["areas"]["surface"] = loaded
    loaded["S05"]["pose"][3:] = [0, 1, 0, 0]
    write_fixture(file, damaged)
    probe(slot, "nw-trailer-rollover", [
        check("coupled", False), check("nextStop", "S05"), check("bayUsed", 0),
    ])
    safe = area()
    assert safe["S05"]["legs"] and safe["S05"]["pose"][2] < -320
    assert safe["book"]["bays"] == loaded["book"]["bays"]
    assert safe["book"]["tasks"] == loaded["book"]["tasks"]

    run(slot, SCRIPTS / "nextwandering-semi-south.agentscript.json")
    areas = json.loads(file.read_bytes())["data"]["areas"]
    assert areas["surface"] == safe
    assert areas["antarctic"]["book"]["bays"]["S05"] == []
    assert areas["antarctic"]["book"]["semiTow"][1] == areas["antarctic"]["active"]
    print("Verified mixed loads, backup, parking, rollover, independent recovery and both areas.")


if __name__ == "__main__":
    base = Path(tempfile.gettempdir()) / "NextWandering-validation"
    base.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=base, prefix="verify-") as directory:
        if "--garage" in sys.argv:
            verify_garage(Path(directory))
        elif "--trailers" in sys.argv:
            verify_trailers(Path(directory))
        else:
            verify(Path(directory))
