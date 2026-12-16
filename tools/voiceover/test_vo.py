"""Tests for the voice-over pipeline (no network, no GPU): python tools/voiceover/test_vo.py"""
import base64
import json
import math
import subprocess
import sys
import tempfile
import textwrap
import unittest
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

import voaudio as va  # noqa: E402
import vogemini as gm  # noqa: E402
import vo  # noqa: E402


def sine(freq, rate, seconds, amp=1.0):
    t = np.arange(int(rate * seconds)) / rate
    return (amp * np.sin(2 * np.pi * freq * t)).astype(np.float32)


class AudioTests(unittest.TestCase):
    def test_loudness_matches_bs1770_reference(self):
        # A full-scale 997 Hz sine reads -3.01 LUFS by definition.
        for rate in (24000, 48000):
            self.assertAlmostEqual(va.loudness_lufs(sine(997, rate, 3.0), rate), -3.01, delta=0.1)

    def test_normalize_hits_target_and_ceiling(self):
        x = va.normalize(sine(440, 24000, 2.0, 0.05), 24000, -19.0, -1.0)
        self.assertAlmostEqual(va.loudness_lufs(x, 24000), -19.0, delta=0.2)
        self.assertLessEqual(np.abs(x).max(), va.gain(-1.0) + 1e-6)

    def test_wav_round_trip_and_formats(self):
        x = sine(300, 22050, 0.5, 0.5)
        with tempfile.TemporaryDirectory() as d:
            va.write_wav(Path(d) / "a.wav", x, 22050)
            y, rate = va.read_wav(Path(d) / "a.wav")
        self.assertEqual(rate, 22050)
        self.assertLess(np.abs(x - y).max(), 1e-3)
        # 32-bit float stereo, as torchaudio writes it.
        st = np.stack([x, x], axis=1).astype("<f4").tobytes()
        hdr = b"RIFF" + (36 + len(st)).to_bytes(4, "little") + b"WAVEfmt " + (16).to_bytes(4, "little")
        hdr += (3).to_bytes(2, "little") + (2).to_bytes(2, "little") + (22050).to_bytes(4, "little")
        hdr += (22050 * 8).to_bytes(4, "little") + (8).to_bytes(2, "little") + (32).to_bytes(2, "little")
        y, _ = va.read_wav_bytes(hdr + b"data" + len(st).to_bytes(4, "little") + st)
        self.assertLess(np.abs(x - y).max(), 1e-6)

    def test_resample_keeps_pitch_and_length(self):
        y = va.resample(sine(440, 22050, 1.0), 22050, 24000)
        self.assertEqual(len(y), 24000)
        peak_hz = np.argmax(np.abs(np.fft.rfft(y))) * 24000 / len(y)
        self.assertAlmostEqual(peak_hz, 440, delta=2)

    def test_trim_and_radio_channel(self):
        rate = 24000
        x = np.concatenate([np.zeros(rate), sine(1000, rate, 0.5, 0.3), np.zeros(rate)])
        t = va.trim_silence(x, rate)
        self.assertLess(len(t), int(0.8 * rate))
        radio = {"lowHz": 320, "highHz": 3300, "drive": 1.8, "noiseDb": -46, "squelch": True}
        y = va.apply_channel(sine(100, rate, 1.0, 0.3) + sine(1000, rate, 1.0, 0.3), rate, radio, 1)
        spec = np.abs(np.fft.rfft(y))
        f = np.fft.rfftfreq(len(y), 1 / rate)
        self.assertLess(spec[np.argmin(abs(f - 100))], spec[np.argmin(abs(f - 1000))] * 0.05)
        self.assertTrue(np.array_equal(y, va.apply_channel(sine(100, rate, 1.0, 0.3) + sine(1000, rate, 1.0, 0.3),
                                                           rate, radio, 1)))  # deterministic per line


class GeminiTests(unittest.TestCase):
    def test_synthesize_reads_last_audio_block(self):
        pcm = (np.arange(240) % 100).astype("<i2").tobytes()
        wav = va.pcm16_to_wav_bytes(pcm, 24000)
        seen = {}

        def fake(endpoint, path, body, method="POST", retries=4):
            seen["path"], seen["body"] = path, body
            return {"steps": [{"type": "user_input"},
                              {"type": "model_output", "content": [
                                  {"type": "audio", "mime_type": "audio/l16", "data": base64.b64encode(pcm).decode()},
                                  {"type": "audio", "mime_type": "audio/wav", "data": base64.b64encode(wav).decode()}]}]}

        old, gm._request = gm._request, fake
        try:
            out = gm.synthesize("https://x/v1beta", "m", "voice_1", "你好", "平静")
        finally:
            gm._request = old
        self.assertEqual(out, wav)
        self.assertEqual(seen["path"], "interactions")
        item = seen["body"]["input"][0]["content"][0]
        self.assertEqual(item["annotations"][0]["style"], "平静")
        self.assertEqual(seen["body"]["generation_config"]["speech_config"], [{"voice": "voice_1"}])

    def test_raw_l16_is_wrapped(self):
        pcm = np.zeros(10, "<i2").tobytes()
        x, rate = va.read_wav_bytes(gm._wav(base64.b64encode(pcm).decode(), "audio/l16"))
        self.assertEqual((len(x), rate), (10, 24000))

    def test_design_voice_returns_id_and_sample(self):
        wav = va.pcm16_to_wav_bytes(np.zeros(10, "<i2").tobytes(), 24000)
        calls = []

        def fake(endpoint, path, body, method="POST", retries=4):
            calls.append(body)
            return {"id": "voice_abc", "type": "prompted",
                    "sample_audio": {"mime_type": "audio/wav", "data": base64.b64encode(wav).decode()}}

        old, gm._request = gm._request, fake
        try:
            vid, sample, _ = gm.design_voice("e", "m", "n", "male", "zh-CN", "A gruff man.")
        finally:
            gm._request = old
        self.assertEqual((vid, sample), ("voice_abc", wav))
        self.assertEqual(calls[0]["voice"]["prompted"]["input"], "A gruff man.")
        self.assertTrue(calls[0]["store"])


def project(d: Path, lines, chars=None):
    """A throwaway project: one source file, characters, config, all inside d."""
    chars = chars or [{"id": "zhou", "name": "老周", "labels": ["老周"], "gender": "male",
                       "voice": {"design": "A man.", "pitch": "low", "reference": {"text": "参考。"}}}]
    (d / "src.json").write_text(json.dumps({"radio": lines}, ensure_ascii=False), encoding="utf-8")
    (d / "chars.json").write_text(json.dumps({"characters": chars}, ensure_ascii=False), encoding="utf-8")
    cfg = {"project": "t", "characters": str(d / "chars.json"), "sources": [str(d / "src.json")],
           "lock": str(d / "lock.json"), "refs": str(d / "refs"), "output": str(d / "out"), "work": str(d / "work"),
           "defaultChannel": "radio", "gemini": {"endpoint": "e", "model": "m"},
           "render": {"backend": "placeholder", "sampleRate": 16000, "loudnessLufs": -20, "peakDb": -1, "emoAlpha": 0.6,
                      "seed": 1},
           "backends": {"qwen3tts": {"repo": str(d / "repo"), "python": sys.executable, "modelDir": "ck"}},
           "channels": {"clean": {}, "radio": {"lowHz": 300, "highHz": 3400}}}
    (d / "vo.json").write_text(json.dumps(cfg), encoding="utf-8")
    return d / "vo.json"


def run_vo(cfg_path, *args):
    return subprocess.run([sys.executable, str(HERE / "vo.py"), "--config", str(cfg_path), *args],
                          capture_output=True, text=True, encoding="utf-8")


class PipelineTests(unittest.TestCase):
    def test_validation_catches_each_mistake(self):
        with tempfile.TemporaryDirectory() as d:
            cfg_path = project(Path(d), [
                {"id": "a_01", "speaker": "zhou", "who": "老周", "emotion": "平静", "text": "好。"},
                {"id": "a_01", "speaker": "zhou", "who": "老周", "emotion": "平静", "text": "重复。"},
                {"id": "b_01", "speaker": "nobody", "emotion": "x", "text": "谁？"},
                {"id": "c_01", "speaker": "zhou", "who": "老张", "emotion": "x", "text": "名字不对。"},
                {"id": "d_01", "speaker": "zhou", "who": "老周", "emotion": "", "text": "没情绪。"},
                {"id": "e_01", "speaker": "zhou", "who": "老周", "emotion": "x", "channel": "tv", "text": "坏声道。"},
                {"id": "f_01", "speaker": "zhou", "who": "老周", "emotion": "x", "text": "去3号井。"},
                ["老周", "旧格式。"],
            ])
            r = run_vo(cfg_path, "check")
        out = r.stdout
        self.assertEqual(r.returncode, 1, out)
        for needle in ("duplicate id a_01", "unknown speaker 'nobody'", "who '老张'", "d_01: emotion is empty",
                       "unknown channel 'tv'", "f_01: text has Latin letters or digits", "old-format line"):
            self.assertIn(needle, out)

    def test_render_is_incremental_and_post_follows_channel(self):
        with tempfile.TemporaryDirectory() as d:
            d = Path(d)
            line = {"id": "a_01", "speaker": "zhou", "who": "老周", "emotion": "平静", "text": "车先别动。"}
            cfg_path = project(d, [line, {**line, "id": "a_02", "text": "等风小一点。", "channel": "clean"}])
            self.assertEqual(run_vo(cfg_path, "render").returncode, 0)
            manifest = json.loads((d / "out/manifest.json").read_text(encoding="utf-8"))
            self.assertEqual(sorted(manifest["lines"]), ["a_01", "a_02"])
            self.assertIn("0 to render", run_vo(cfg_path, "render").stdout)
            # Editing one emotion re-renders that line only.
            src = json.loads((d / "src.json").read_text(encoding="utf-8"))
            src["radio"][1]["emotion"] = "着急"
            (d / "src.json").write_text(json.dumps(src, ensure_ascii=False), encoding="utf-8")
            out = run_vo(cfg_path, "render").stdout
            self.assertIn("1 to render", out)
            self.assertIn("post: 1 file", out)
            # A line that is removed is pruned on request.
            src["radio"].pop(0)
            (d / "src.json").write_text(json.dumps(src, ensure_ascii=False), encoding="utf-8")
            self.assertIn("pruned a_01", run_vo(cfg_path, "render", "--prune").stdout)
            self.assertFalse((d / "out/a_01.wav").exists())

    def test_qwen3tts_worker_protocol_with_a_stub_model(self):
        # A fake qwen3-tts checkout: the real worker script and vo.py drive it exactly as they would the model.
        with tempfile.TemporaryDirectory() as d:
            d = Path(d)
            (d / "repo").mkdir(parents=True)
            (d / "repo/torch.py").write_text(textwrap.dedent("""
                float32 = "fp32"
                bfloat16 = "bf16"
                class cuda:
                    @staticmethod
                    def is_available(): return False
                    @staticmethod
                    def manual_seed_all(s): pass
                def manual_seed(s): pass
                """))
            (d / "repo/soundfile.py").write_text(textwrap.dedent("""
                import wave
                def write(path, data, sr):
                    with wave.open(path, "wb") as w:
                        w.setnchannels(1); w.setsampwidth(2); w.setframerate(sr)
                        w.writeframes(b"\\x00\\x10" * len(data))
                """))
            (d / "repo/qwen_tts.py").write_text(textwrap.dedent("""
                import json
                class Qwen3TTSModel:
                    @classmethod
                    def from_pretrained(cls, model_path, **kw):
                        assert model_path == "ck"
                        return cls()
                    def create_voice_clone_prompt(self, ref_audio, ref_text="", x_vector_only_mode=False):
                        assert ref_audio.endswith("zhou.wav")
                        return {"ref_audio": ref_audio, "ref_text": ref_text, "xvec": x_vector_only_mode}
                    def generate_voice_clone(self, text, language, voice_clone_prompt):
                        if "炸" in text:
                            raise RuntimeError("boom")
                        assert language == "Chinese"
                        self._last = {"text": text, "prompt": voice_clone_prompt}
                        return [[0] * 24000], 24000
                """))
            line = {"id": "a_01", "speaker": "zhou", "who": "老周", "emotion": "低沉、疲惫", "text": "车先别动。",
                    "say": "车先 <sigh> 别动。"}
            cfg_path = project(d, [line, {**line, "id": "a_02", "text": "炸。", "say": ""}])
            va.write_wav(d / "refs/zhou.wav", sine(200, 16000, 1.0, 0.2), 16000)
            (d / "lock.json").write_text(json.dumps({"version": 1, "characters": {"zhou": {
                "voiceId": "voice_x", "reference": {"file": str(d / "refs/zhou.wav"), "text": "参考。"}}}}), encoding="utf-8")
            r = run_vo(cfg_path, "render", "--backend", "qwen3tts")
            self.assertEqual(r.returncode, 1, r.stdout + r.stderr)  # one line failed
            self.assertIn("[1/2] a_01", r.stdout)
            self.assertIn("FAIL a_02", r.stdout)
            manifest = json.loads((d / "out/manifest.json").read_text(encoding="utf-8"))
            self.assertEqual(list(manifest["lines"]), ["a_01"])
            self.assertAlmostEqual(manifest["lines"]["a_01"]["seconds"], 1.0, delta=0.25)


class ProjectDataTests(unittest.TestCase):
    def test_nextwandering_lines_validate(self):
        r = subprocess.run([sys.executable, str(HERE / "vo.py"), "check"], capture_output=True, text=True,
                           encoding="utf-8", env={**__import__("os").environ, "PYTHONIOENCODING": "utf-8"})
        self.assertEqual(r.returncode, 0, r.stdout)
        self.assertNotIn("warning:", r.stdout)


if __name__ == "__main__":
    unittest.main(verbosity=2)
