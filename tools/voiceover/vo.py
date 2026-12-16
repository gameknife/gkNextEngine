#!/usr/bin/env python3
"""Voice-over pipeline: character voices from Gemini, every line rendered by a local model.

    python tools/voiceover/vo.py check                 # validate lines + characters, write the review script
    python tools/voiceover/vo.py design [ids]          # Gemini Voice design: audition takes per character
    python tools/voiceover/vo.py pick <id> <take>      # lock the chosen take's voice
    python tools/voiceover/vo.py reference [ids]       # read each character's reference text in that voice
    python tools/voiceover/vo.py render [--backend B]  # render changed lines -> raw -> post -> output
    python tools/voiceover/vo.py post [--only GLOB]    # re-run trimming / channel / loudness only
    python tools/voiceover/vo.py status

--project NAME reads assets/configs/NAME/voiceover.json (default nextwandering); --config PATH any file.
A voiced line is any JSON object in a source file with "id", "speaker" and "text". Renders are cached by
a hash of everything that shapes them, so editing one line re-renders that line only.
Needs NumPy. Gemini steps need GEMINI_API_KEY; local backends run in their own environment (see
docs/projects/nextwandering/nextwandering-voiceover.md).
"""
from __future__ import annotations

import argparse
import fnmatch
import hashlib
import json
import os
import re
import subprocess
import sys
import time
from dataclasses import dataclass
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))

import voaudio as va  # noqa: E402
import vogemini as gm  # noqa: E402

ID_RE = re.compile(r"^[a-z0-9_]+$")
NEEDS_SAY_RE = re.compile(r"[A-Za-z0-9]")
TAG_RE = re.compile(r"<[^<>]+>")
CHARS_PER_SECOND = 4.3


# --- config, lines, characters ---------------------------------------------------------------------

def rel(p: Path) -> str:
    try:
        return Path(p).resolve().relative_to(ROOT).as_posix()
    except ValueError:
        return str(p)


def load_json(path: Path, default=None):
    if not path.exists():
        if default is not None:
            return default
        raise SystemExit(f"missing {rel(path)}")
    return json.loads(path.read_text(encoding="utf-8"))


def save_json(path: Path, data) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_suffix(path.suffix + ".tmp")
    tmp.write_text(json.dumps(data, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    tmp.replace(path)


def load_config(args) -> dict:
    path = Path(args.config) if args.config else ROOT / "assets/configs" / args.project / "voiceover.json"
    cfg = load_json(path)
    cfg["_path"] = path
    for key in ("characters", "lock", "refs", "output", "work"):
        cfg[key] = ROOT / cfg[key]
    cfg["sources"] = [ROOT / s for s in cfg["sources"]]
    return cfg


@dataclass
class Line:
    id: str
    speaker: str
    who: str
    emotion: str
    direction: str
    channel: str
    text: str
    say: str
    cond: str
    intensity: float | None
    seed: int
    source: str
    where: str

    @property
    def spoken(self) -> str:
        return self.say or self.text

    @property
    def plain(self) -> str:
        """What a local model reads: no Gemini inline tags such as <sigh>."""
        return re.sub(r"\s{2,}", " ", TAG_RE.sub("", self.spoken)).strip()


def extract(cfg) -> tuple[list[Line], list[str]]:
    """Every voiced line in the sources, in document order, plus old-format lines that need upgrading."""
    lines, legacy = [], []

    def walk(node, path, src):
        if isinstance(node, dict):
            if "text" in node and ("speaker" in node or "id" in node):
                ch = node.get("channel") or cfg.get("defaultChannel", "radio")
                inten = node.get("intensity")
                lines.append(Line(str(node.get("id", "")), str(node.get("speaker", "")), str(node.get("who", "")),
                                  str(node.get("emotion", "")), str(node.get("direction", "")), ch,
                                  str(node.get("text", "")), str(node.get("say", "")), str(node.get("if", "")),
                                  float(inten) if inten is not None else None, int(node.get("seed", 0)), src, path))
                return
            for k, v in node.items():
                walk(v, f"{path}.{k}" if path else k, src)
        elif isinstance(node, list):
            for i, v in enumerate(node):
                # The old ["who", "text", "if"] form, possibly mixed into a half-converted list.
                if isinstance(v, list) and 2 <= len(v) <= 3 and all(isinstance(s, str) for s in v):
                    legacy.append(f"{src}:{path}[{i}] {v[1][:24]}")
                else:
                    walk(v, f"{path}[{i}]", src)

    for src in cfg["sources"]:
        walk(load_json(src), "", rel(src))
    return lines, legacy


def characters(cfg) -> dict[str, dict]:
    return {c["id"]: c for c in load_json(cfg["characters"])["characters"]}


def validate(cfg, lines, legacy, chars) -> tuple[list[str], list[str]]:
    errors, warnings = [], []
    errors += [f"old-format line (needs id/speaker/emotion): {x}" for x in legacy]
    for cid, c in chars.items():
        v = c.get("voice", {})
        if not ID_RE.match(cid):
            errors.append(f"character id {cid!r}: use lower_snake_case")
        if not v.get("design"):
            errors.append(f"character {cid}: voice.design is empty")
        if not v.get("reference", {}).get("text"):
            errors.append(f"character {cid}: voice.reference.text is empty")
        if v.get("gender", c.get("gender")) not in ("male", "female", "neutral"):
            errors.append(f"character {cid}: gender must be male / female / neutral")
    seen = {}
    for ln in lines:
        at = f"{ln.source}:{ln.where}"
        if not ln.id:
            errors.append(f"{at}: line has no id")
        elif not ID_RE.match(ln.id):
            errors.append(f"{at}: id {ln.id!r} must be lower_snake_case (it names the audio file)")
        elif ln.id in seen:
            errors.append(f"{at}: duplicate id {ln.id} (also {seen[ln.id]})")
        else:
            seen[ln.id] = at
        c = chars.get(ln.speaker)
        if c is None:
            errors.append(f"{ln.id or at}: unknown speaker {ln.speaker!r}")
        elif ln.who not in c.get("labels", [c.get("name", "")]):
            errors.append(f"{ln.id}: who {ln.who!r} is not a label of {ln.speaker} {c.get('labels')}")
        if not ln.emotion.strip():
            errors.append(f"{ln.id or at}: emotion is empty")
        if ln.channel not in cfg["channels"]:
            errors.append(f"{ln.id or at}: unknown channel {ln.channel!r} (have {', '.join(cfg['channels'])})")
        if not ln.text.strip():
            errors.append(f"{ln.id or at}: empty text")
        if NEEDS_SAY_RE.search(ln.text) and not ln.say:
            warnings.append(f"{ln.id}: text has Latin letters or digits ({ln.text[:20]}...); add \"say\" with how it is read")
        if ln.intensity is not None and not 0.0 <= ln.intensity <= 1.0:
            errors.append(f"{ln.id}: intensity must be within 0..1")
    used = {ln.speaker for ln in lines}
    warnings += [f"character {cid} has no lines" for cid in chars if cid not in used]
    return errors, warnings


def selected(lines: list[Line], only: list[str] | None, speakers: list[str] | None) -> list[Line]:
    out = lines
    if only:
        out = [ln for ln in out if any(fnmatch.fnmatchcase(ln.id, pat) for pat in only)]
    if speakers:
        out = [ln for ln in out if ln.speaker in speakers]
    return out


def checked(cfg) -> tuple[list[Line], dict]:
    lines, legacy = extract(cfg)
    chars = characters(cfg)
    errors, _ = validate(cfg, lines, legacy, chars)
    if errors:
        print("\n".join(f"error: {e}" for e in errors))
        raise SystemExit(f"{len(errors)} error(s): run `vo.py check` and fix them first")
    return lines, chars


def sha(obj) -> str:
    data = obj if isinstance(obj, bytes) else json.dumps(obj, ensure_ascii=False, sort_keys=True).encode("utf-8")
    return hashlib.sha256(data).hexdigest()[:16]


def lock(cfg) -> dict:
    data = load_json(cfg["lock"], {"version": 1, "characters": {}})
    data.setdefault("characters", {})
    return data


# --- check / script --------------------------------------------------------------------------------

def cmd_check(cfg, args) -> int:
    lines, legacy = extract(cfg)
    chars = characters(cfg)
    errors, warnings = validate(cfg, lines, legacy, chars)
    by = {}
    for ln in lines:
        by.setdefault(ln.speaker, []).append(ln)
    print(f"{len(lines)} lines, {len(chars)} characters ({rel(cfg['characters'])})")
    print(f"  {'speaker':16} {'name':10} {'lines':>5} {'chars':>6} {'~sec':>6}")
    total = 0.0
    for cid, c in chars.items():
        ls = by.get(cid, [])
        n = sum(len(ln.plain) for ln in ls)
        sec = n / CHARS_PER_SECOND + 0.4 * len(ls)
        total += sec
        print(f"  {cid:16} {c.get('name', ''):10} {len(ls):5} {n:6} {sec:6.0f}")
    print(f"  about {total / 60:.1f} minutes of speech")
    write_script(cfg, lines, chars)
    for w in warnings:
        print(f"warning: {w}")
    for e in errors:
        print(f"error: {e}")
    return 1 if errors else 0


def write_script(cfg, lines, chars) -> None:
    """The review copy: a flat JSON (one object per line) and a Markdown sheet grouped by character."""
    work = cfg["work"]
    flat = [{k: v for k, v in (("id", ln.id), ("speaker", ln.speaker), ("who", ln.who), ("emotion", ln.emotion),
                                ("direction", ln.direction), ("channel", ln.channel), ("text", ln.text),
                                ("say", ln.say), ("if", ln.cond)) if v} for ln in lines]
    save_json(work / "script.json", flat)
    md = [f"# 配音台本 · {cfg.get('project', '')}", "", f"共 {len(lines)} 句。由 `tools/voiceover/vo.py check` 生成，请勿手改。", ""]
    for cid, c in chars.items():
        ls = [ln for ln in lines if ln.speaker == cid]
        v = c.get("voice", {})
        md += [f"## {c.get('name', cid)}（`{cid}`）", "", f"- {c.get('role', '')}，{c.get('age', '')}",
               f"- 音色：{v.get('brief', '')}", f"- 说话方式：{c.get('speech', '')}", ""]
        if not ls:
            md += ["（没有台词）", ""]
            continue
        md += ["| id | 情绪 | 表演指示 | 声道 | 台词 |", "|---|---|---|---|---|"]
        for ln in ls:
            text = ln.text + (f"<br>读作：{ln.say}" if ln.say else "")
            md.append(f"| `{ln.id}` | {ln.emotion} | {ln.direction} | {ln.channel} | {text} |")
        md.append("")
    (work / "script.md").write_text("\n".join(md), encoding="utf-8")
    print(f"review script: {rel(work / 'script.md')}, {rel(work / 'script.json')}")


# --- Gemini: design, pick, reference ---------------------------------------------------------------

def design_sha(cfg, c) -> str:
    v = c["voice"]
    return sha({"model": cfg["gemini"]["model"], "design": v["design"], "gender": v.get("gender", c.get("gender"))})


def cmd_design(cfg, args) -> int:
    chars = characters(cfg)
    ids = args.ids or list(chars)
    data = lock(cfg)
    g = cfg["gemini"]
    takes = args.takes or int(g.get("designTakes", 2))
    for cid in ids:
        c = chars.get(cid) or sys.exit(f"unknown character {cid}")
        entry = data["characters"].setdefault(cid, {})
        dsha = design_sha(cfg, c)
        current = [t for t in entry.get("candidates", []) if t.get("designSha") == dsha]
        want = takes if args.more else max(0, takes - len(current))
        if args.force:
            want = takes
        if want == 0:
            print(f"{cid}: {len(current)} take(s) for this design already (use --more for extra takes)")
            continue
        for _ in range(want):
            take = max([t["take"] for t in entry.get("candidates", [])] + [0]) + 1
            voice_id, wav, meta = gm.design_voice(g["endpoint"], g["model"], f"{cfg.get('project', '')}-{cid}-{take}",
                                                  c["voice"].get("gender", c.get("gender", "")), cfg.get("language"),
                                                  c["voice"]["design"])
            sample = cfg["work"] / "design" / cid / f"take{take}.wav"
            if wav:
                sample.parent.mkdir(parents=True, exist_ok=True)
                sample.write_bytes(wav)
            entry.setdefault("candidates", []).append({"take": take, "voiceId": voice_id, "designSha": dsha,
                                                       "model": g["model"], "sample": rel(sample) if wav else "",
                                                       "created": time.strftime("%Y-%m-%d %H:%M")})
            save_json(cfg["lock"], data)
            print(f"{cid}: take {take} -> {voice_id}  {rel(sample) if wav else '(no sample returned)'}")
    print("listen to the takes, then: vo.py pick <character> <take>")
    return 0


def cmd_pick(cfg, args) -> int:
    chars = characters(cfg)
    if args.id not in chars:
        sys.exit(f"unknown character {args.id}")
    data = lock(cfg)
    entry = data["characters"].setdefault(args.id, {})
    voice_id = args.take
    if args.take.isdigit():
        match = [t for t in entry.get("candidates", []) if t["take"] == int(args.take)]
        if not match:
            sys.exit(f"{args.id} has no take {args.take}")
        voice_id = match[0]["voiceId"]
        entry["designSha"] = match[0]["designSha"]
    else:
        entry["designSha"] = ""  # a voice id from elsewhere (AI Studio, the voice library)
    entry["voiceId"] = voice_id
    save_json(cfg["lock"], data)
    print(f"{args.id}: voice {voice_id}. Next: vo.py reference {args.id}")
    return 0


def reference_key(cfg, c, voice_id) -> str:
    r = c["voice"]["reference"]
    return sha({"voice": voice_id, "text": r["text"], "style": r.get("style", ""), "model": cfg["gemini"]["model"]})


def cmd_reference(cfg, args) -> int:
    chars = characters(cfg)
    data = lock(cfg)
    g = cfg["gemini"]
    rate = int(cfg["render"]["sampleRate"])
    for cid in args.ids or list(chars):
        c = chars.get(cid) or sys.exit(f"unknown character {cid}")
        entry = data["characters"].get(cid, {})
        if not entry.get("voiceId"):
            print(f"{cid}: no voice picked yet, skipped")
            continue
        key = reference_key(cfg, c, entry["voiceId"])
        ref = entry.get("reference", {})
        out = cfg["refs"] / f"{cid}.wav"
        r = c["voice"]["reference"]
        if args.from_sample:
            # Stand-in: the preview clip Voice design returned for the picked take (no TTS call, no cost).
            # Its words are Gemini's choice, so the key differs and `status` keeps showing it as stale.
            take = [t for t in entry.get("candidates", []) if t["voiceId"] == entry["voiceId"] and t.get("sample")]
            if not take or not (ROOT / take[0]["sample"]).exists():
                print(f"{cid}: picked voice has no design sample, skipped")
                continue
            key, r = f"sample:{entry['voiceId']}", {"text": "", "style": ""}
            if ref.get("key") == key and out.exists() and not args.force:
                print(f"{cid}: reference (design sample) up to date")
                continue
            wav = (ROOT / take[0]["sample"]).read_bytes()
        else:
            if ref.get("key") == key and out.exists() and not args.force:
                print(f"{cid}: reference up to date")
                continue
            wav = gm.synthesize(g["endpoint"], g["model"], entry["voiceId"], r["text"], r.get("style", ""))
        raw = cfg["work"] / "refs" / f"{cid}.raw.wav"
        raw.parent.mkdir(parents=True, exist_ok=True)
        raw.write_bytes(wav)
        x, sr = va.read_wav_bytes(wav)
        x = va.trim_silence(va.resample(x, sr, rate), rate)
        x = va.normalize(x, rate, float(cfg["render"]["loudnessLufs"]), float(cfg["render"]["peakDb"]))
        va.write_wav(out, x, rate)
        entry["reference"] = {"file": rel(out), "text": r["text"], "style": r.get("style", ""), "key": key,
                              "sha256": hashlib.sha256(out.read_bytes()).hexdigest(), "seconds": round(len(x) / rate, 2)}
        save_json(cfg["lock"], data)
        note = "" if 6 <= len(x) / rate <= 20 else "  (local models clone best from 6-20 s; adjust reference.text)"
        print(f"{cid}: {rel(out)} {len(x) / rate:.1f}s{note}")
    return 0


# --- render ----------------------------------------------------------------------------------------

def backend_conf(cfg, name: str) -> dict:
    conf = dict(cfg.get("backends", {}).get(name, {}))
    env = name.upper().replace("-", "_")
    repo = os.environ.get(f"GK_VO_{env}_DIR") or conf.get("repo", "")
    conf["repo"] = Path(repo) if Path(repo).is_absolute() else ROOT / repo
    py = os.environ.get(f"GK_VO_{env}_PY") or conf.get("python", "")
    if not py:
        venv = conf["repo"] / ".venv"
        py = str(venv / ("Scripts/python.exe" if os.name == "nt" else "bin/python"))
    conf["python"] = py
    return conf


def voice_for(cfg, data, chars, ln: Line, backend: str) -> str:
    """What carries the speaker's identity into this backend (part of the render key)."""
    entry = data["characters"].get(ln.speaker, {})
    if backend == "placeholder":
        c = chars[ln.speaker]
        return f"placeholder:{c['voice'].get('gender', c.get('gender'))}:{c['voice'].get('pitch', 'medium')}"
    if backend == "gemini":
        if not entry.get("voiceId"):
            raise SystemExit(f"{ln.id}: {ln.speaker} has no picked voice (vo.py design / pick)")
        return entry["voiceId"]
    ref = entry.get("reference", {})
    path = ROOT / ref.get("file", "-")
    if not ref or not path.exists():
        raise SystemExit(f"{ln.id}: {ln.speaker} has no reference clip (vo.py design / pick / reference)")
    return "ref:" + hashlib.sha256(path.read_bytes()).hexdigest()[:16]


def render_key(cfg, ln: Line, backend: str, voice: str) -> str:
    r = cfg["render"]
    conf = {k: v for k, v in cfg.get("backends", {}).get(backend, {}).items() if k in ("modelDir", "fp16", "version")}
    gem = backend == "gemini"
    return sha({"backend": backend, "conf": conf, "model": cfg["gemini"]["model"] if gem else "",
                "text": ln.spoken if gem else ln.plain, "emotion": ln.emotion,
                "direction": ln.direction if gem else "", "alpha": ln.intensity if ln.intensity is not None else r.get("emoAlpha"),
                "voice": voice, "seed": [r.get("seed", 0), ln.seed]})


def post_key(cfg, ln: Line, rkey: str) -> str:
    r = cfg["render"]
    return sha({"render": rkey, "channel": cfg["channels"][ln.channel], "rate": r["sampleRate"],
                "lufs": r["loudnessLufs"], "peak": r["peakDb"],
                "format": r.get("format", "wav"), "bitrate": r.get("bitrate", "192k"),
                "channels": r.get("channels", 2), "id": ln.id})


def gemini_style(ln: Line) -> str:
    return "，".join(s for s in (ln.emotion, ln.direction) if s)


def run_worker(cfg, backend: str, jobs: list[dict]) -> set[str]:
    conf = backend_conf(cfg, backend)
    worker = HERE / "workers" / {"qwen3tts": "qwen3tts_worker.py", "cosyvoice": "cosyvoice_worker.py"}[backend]
    if not Path(conf["python"]).exists():
        raise SystemExit(f"{backend}: python not found at {conf['python']} "
                         f"(set backends.{backend}.python or GK_VO_{backend.upper()}_PY)")
    if not conf["repo"].exists():
        raise SystemExit(f"{backend}: checkout not found at {conf['repo']} (set GK_VO_{backend.upper()}_DIR)")
    jobs_path = cfg["work"] / "jobs" / f"{backend}.jsonl"
    jobs_path.parent.mkdir(parents=True, exist_ok=True)
    jobs_path.write_text("".join(json.dumps(j, ensure_ascii=False) + "\n" for j in jobs), encoding="utf-8")
    cmd = [conf["python"], str(worker), "--repo", str(conf["repo"]), "--jobs", str(jobs_path),
           "--model-dir", conf.get("modelDir", "")] + (["--fp16"] if conf.get("fp16") else [])
    env = dict(os.environ, PYTHONIOENCODING="utf-8", PYTHONUTF8="1")
    done = set()
    print(f"{backend}: {len(jobs)} line(s), loading model...")
    with subprocess.Popen(cmd, stdout=subprocess.PIPE, text=True, encoding="utf-8", errors="replace", env=env) as p:
        for out in p.stdout:
            out = out.rstrip()
            if out.startswith("DONE "):
                done.add(out[5:])
                print(f"  [{len(done)}/{len(jobs)}] {out[5:]}")
            elif out.startswith("FAIL ") or out == "READY":
                print(f"  {out}")
    return done


def cmd_render(cfg, args) -> int:
    lines, chars = checked(cfg)
    lines = selected(lines, args.only, args.speaker)
    backend = args.backend or cfg["render"]["backend"]
    data = lock(cfg)
    raw_dir = cfg["work"] / "raw"
    todo = []
    for ln in lines:
        key = render_key(cfg, ln, backend, voice_for(cfg, data, chars, ln, backend))
        meta = load_json(raw_dir / f"{ln.id}.json", {})
        if args.force or meta.get("key") != key or not (raw_dir / f"{ln.id}.wav").exists():
            todo.append((ln, key))
    print(f"{len(lines)} line(s) selected, {len(todo)} to render with {backend}")
    if args.limit:
        todo = todo[: args.limit]
    if args.dry_run:
        for ln, _ in todo:
            print(f"  {ln.id:28} {ln.speaker:14} [{ln.emotion}] {ln.plain}")
        return 0

    rendered = set()
    rate = int(cfg["render"]["sampleRate"])
    if backend == "placeholder":
        for ln, _ in todo:
            c = chars[ln.speaker]
            x = va.placeholder(ln.plain, rate, c["voice"].get("gender", c.get("gender", "")), c["voice"].get("pitch", "medium"),
                               va.seed_of(ln.id) + ln.seed)
            va.write_wav(raw_dir / f"{ln.id}.wav", x, rate)
            rendered.add(ln.id)
    elif backend == "gemini":
        g = cfg["gemini"]
        delay = float(args.delay if getattr(args, "delay", None) is not None else g.get("requestDelaySec", 6.5))
        for i, (ln, key) in enumerate(todo, 1):
            if i > 1 and delay > 0:
                time.sleep(delay)
            wav = gm.synthesize(g["endpoint"], g["model"], data["characters"][ln.speaker]["voiceId"], ln.spoken, gemini_style(ln))
            (raw_dir / f"{ln.id}.wav").parent.mkdir(parents=True, exist_ok=True)
            (raw_dir / f"{ln.id}.wav").write_bytes(wav)
            save_json(raw_dir / f"{ln.id}.json", {"key": key, "backend": backend, "speaker": ln.speaker})
            rendered.add(ln.id)
            print(f"  [{i}/{len(todo)}] {ln.id}", flush=True)
    elif backend in ("qwen3tts", "cosyvoice"):
        r = cfg["render"]
        jobs = [{"id": ln.id, "text": ln.plain, "emotion": ln.emotion,
                 "ref": str(ROOT / data["characters"][ln.speaker]["reference"]["file"]),
                 "refText": data["characters"][ln.speaker]["reference"].get("text", ""),
                 "out": str(raw_dir / f"{ln.id}.wav"),
                 "emoAlpha": ln.intensity if ln.intensity is not None else r.get("emoAlpha", 0.6),
                 "seed": (int(r.get("seed", 0)) * 7919 + ln.seed * 104729 + va.seed_of(ln.id)) & 0x7FFFFFFF}
                for ln, _ in todo]
        if jobs:
            rendered = run_worker(cfg, backend, jobs)
    else:
        raise SystemExit(f"unknown backend {backend} (placeholder, gemini, qwen3tts, cosyvoice)")
    for ln, key in todo:
        if ln.id in rendered:
            save_json(raw_dir / f"{ln.id}.json", {"key": key, "backend": backend, "speaker": ln.speaker})
    failed = len(todo) - len([1 for ln, _ in todo if ln.id in rendered])
    post_lines(cfg, lines, force=False, prune=args.prune and not args.only and not args.speaker)
    return 1 if failed else 0


def post_lines(cfg, lines: list[Line], force: bool, prune: bool = False) -> None:
    r = cfg["render"]
    rate = int(r["sampleRate"])
    fmt = str(r.get("format", "wav")).lower()
    bitrate = str(r.get("bitrate", "192k"))
    channels = int(r.get("channels", 2))
    out_dir, raw_dir = cfg["output"], cfg["work"] / "raw"
    manifest = load_json(out_dir / "manifest.json", {"version": 1, "lines": {}})
    manifest["sampleRate"] = rate
    manifest["format"] = fmt
    entries = manifest.setdefault("lines", {})
    count = 0
    for ln in lines:
        meta = load_json(raw_dir / f"{ln.id}.json", {})
        if not meta or not (raw_dir / f"{ln.id}.wav").exists():
            continue
        pkey = post_key(cfg, ln, meta["key"])
        fname = f"{ln.id}.{fmt}"
        if not force and entries.get(ln.id, {}).get("postKey") == pkey and (out_dir / fname).exists():
            continue
        x, sr = va.read_wav(raw_dir / f"{ln.id}.wav")
        x = va.trim_silence(va.resample(x, sr, rate), rate)
        x = va.apply_channel(x, rate, cfg["channels"][ln.channel], va.seed_of(ln.id))
        x = va.normalize(x, rate, float(r["loudnessLufs"]), float(r["peakDb"]))
        if fmt == "mp3":
            va.write_mp3(out_dir / fname, x, rate, bitrate, channels)
            (out_dir / f"{ln.id}.wav").unlink(missing_ok=True)
        else:
            va.write_wav(out_dir / fname, x, rate)
            (out_dir / f"{ln.id}.mp3").unlink(missing_ok=True)
        entries[ln.id] = {"file": fname, "speaker": ln.speaker, "seconds": round(len(x) / rate, 3),
                          "backend": meta["backend"], "renderKey": meta["key"], "postKey": pkey}
        count += 1
    if prune:
        live = {ln.id for ln in lines}
        for gone in [i for i in entries if i not in live]:
            (out_dir / entries[gone]["file"]).unlink(missing_ok=True)
            del entries[gone]
            print(f"  pruned {gone}")
    manifest["lines"] = dict(sorted(entries.items()))
    save_json(out_dir / "manifest.json", manifest)
    print(f"post: {count} file(s) written to {rel(out_dir)}")


def cmd_post(cfg, args) -> int:
    lines, _ = checked(cfg)
    post_lines(cfg, selected(lines, args.only, args.speaker), force=True)
    return 0


# --- status ----------------------------------------------------------------------------------------

def cmd_status(cfg, args) -> int:
    lines, chars = checked(cfg)
    data = lock(cfg)
    backend = args.backend or cfg["render"]["backend"]
    manifest = load_json(cfg["output"] / "manifest.json", {"lines": {}})["lines"]
    print(f"{'character':16} {'takes':>5}  {'voice':24} {'reference':10} {'lines':>5} {'done':>5} {'stale':>5}")
    for cid, c in chars.items():
        e = data["characters"].get(cid, {})
        takes = len(e.get("candidates", []))
        voice = e.get("voiceId", "-")
        if voice != "-" and e.get("designSha") and e["designSha"] != design_sha(cfg, c):
            voice += " (design edited)"
        ref = e.get("reference", {})
        if not ref:
            refs = "-"
        elif ref.get("key", "").startswith("sample:"):
            refs = "sample" if ref["key"] == f"sample:{e.get('voiceId')}" else "stale"
        elif voice == "-" or ref.get("key") != reference_key(cfg, c, e.get("voiceId", "")):
            refs = "stale"
        else:
            refs = f"{ref.get('seconds', 0):.1f}s"
        ls = [ln for ln in lines if ln.speaker == cid]
        done = stale = 0
        for ln in ls:
            m = manifest.get(ln.id)
            if not m:
                continue
            try:
                key = render_key(cfg, ln, m.get("backend", backend), voice_for(cfg, data, chars, ln, m.get("backend", backend)))
            except SystemExit:
                key = None
            if key == m.get("renderKey") and post_key(cfg, ln, key) == m.get("postKey"):
                done += 1
            else:
                stale += 1
        print(f"{cid:16} {takes:5}  {voice[:24]:24} {refs:10} {len(ls):5} {done:5} {stale:5}")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--project", default="nextwandering")
    ap.add_argument("--config", help="voiceover.json path (overrides --project)")
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("check", help="validate lines and characters, write the review script")
    p = sub.add_parser("design", help="Gemini Voice design takes per character")
    p.add_argument("ids", nargs="*")
    p.add_argument("--takes", type=int, default=0)
    p.add_argument("--more", action="store_true", help="add takes even if some exist for this design")
    p.add_argument("--force", action="store_true")
    p = sub.add_parser("pick", help="lock a design take (or any voice_... id) for a character")
    p.add_argument("id")
    p.add_argument("take", help="take number from `design`, or a voice id")
    p = sub.add_parser("reference", help="synthesize each character's reference clip in the picked voice")
    p.add_argument("ids", nargs="*")
    p.add_argument("--force", action="store_true")
    p.add_argument("--from-sample", action="store_true",
                   help="use the picked take's free design preview as a stand-in reference (no TTS call)")
    for name in ("render", "post", "status"):
        p = sub.add_parser(name)
        p.add_argument("--only", nargs="*", help="line id globs, e.g. patrol_* finale_0?")
        p.add_argument("--speaker", nargs="*")
        p.add_argument("--backend", choices=["gemini", "qwen3tts", "cosyvoice", "placeholder"])
        if name == "render":
            p.add_argument("--force", action="store_true")
            p.add_argument("--dry-run", action="store_true")
            p.add_argument("--limit", type=int, default=0)
            p.add_argument("--delay", type=float, default=None, help="seconds to wait between Gemini requests")
            p.add_argument("--prune", action="store_true", help="delete output files of lines that no longer exist")
    args = ap.parse_args()
    cfg = load_config(args)
    try:
        return {"check": cmd_check, "design": cmd_design, "pick": cmd_pick, "reference": cmd_reference,
                "render": cmd_render, "post": cmd_post, "status": cmd_status}[args.cmd](cfg, args)
    except gm.GeminiError as e:
        print(f"gemini: {e}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
