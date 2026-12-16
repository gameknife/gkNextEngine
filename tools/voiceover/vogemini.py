"""Gemini TTS over REST (stdlib only): Voice design and single-speaker synthesis.

API shape follows the Gemini 3.8 TTS docs (v1beta): designed voices come from POST /voices
(type "prompted", returns a persistent voice_... id and a sample WAV); speech comes from
POST /interactions with the transcript as text and the acting in speech_metadata.style.
The key is read from GEMINI_API_KEY (or GOOGLE_API_KEY) and never written anywhere.
"""
from __future__ import annotations

import base64
import http.client
import json
import os
import time
import urllib.error
import urllib.request

from voaudio import pcm16_to_wav_bytes


class GeminiError(RuntimeError):
    pass


def api_key() -> str:
    key = os.environ.get("GEMINI_API_KEY") or os.environ.get("GOOGLE_API_KEY")
    if not key:
        raise GeminiError("set GEMINI_API_KEY (or GOOGLE_API_KEY) to use the Gemini steps")
    return key


def _request(endpoint: str, path: str, body: dict | None, method: str = "POST", retries: int = 4) -> dict:
    url = endpoint.rstrip("/") + "/" + path.lstrip("/")
    data = None if body is None else json.dumps(body, ensure_ascii=False).encode("utf-8")
    for attempt in range(retries + 1):
        req = urllib.request.Request(url, data=data, method=method)
        req.add_header("x-goog-api-key", api_key())
        req.add_header("Content-Type", "application/json")
        try:
            with urllib.request.urlopen(req, timeout=180) as resp:
                text = resp.read().decode("utf-8")
                return json.loads(text) if text else {}
        except urllib.error.HTTPError as e:
            detail = e.read().decode("utf-8", "replace")[:800]
            if e.code in (429, 500, 502, 503, 504) and attempt < retries:
                time.sleep(2.0 * (2 ** attempt))
                continue
            raise GeminiError(f"{method} {path}: HTTP {e.code}: {detail}") from None
        except (urllib.error.URLError, http.client.IncompleteRead, ConnectionError, TimeoutError) as e:
            # A cut-off response (IncompleteRead) is common on long audio bodies: retry it like a network error.
            if attempt < retries:
                time.sleep(2.0 * (2 ** attempt))
                continue
            raise GeminiError(f"{method} {path}: {getattr(e, 'reason', e)!r}") from None
    raise GeminiError("unreachable")


def _audio_blocks(node) -> list[dict]:
    """Every {"type": "audio", "data": ...} block in a response, in document order."""
    found = []
    if isinstance(node, dict):
        if node.get("type") == "audio" and isinstance(node.get("data"), str):
            found.append(node)
        for v in node.values():
            found.extend(_audio_blocks(v))
    elif isinstance(node, list):
        for v in node:
            found.extend(_audio_blocks(v))
    return found


def _wav(data_b64: str, mime: str | None, rate: int = 24000) -> bytes:
    raw = base64.b64decode(data_b64)
    if raw[:4] == b"RIFF":
        return raw
    if mime and "l16" not in mime.lower() and "pcm" not in mime.lower():
        raise GeminiError(f"unexpected audio mime type {mime}")
    return pcm16_to_wav_bytes(raw, rate)  # headerless 16-bit little-endian PCM


def design_voice(endpoint: str, model: str, display_name: str, gender: str, language_code: str | None,
                 prompt: str) -> tuple[str, bytes | None, dict]:
    """Create a persistent designed voice. Returns (voice id, sample WAV or None, raw voice JSON)."""
    voice = {"model": model, "type": "prompted", "display_name": display_name, "prompted": {"input": prompt}}
    if gender in ("male", "female", "neutral"):
        voice["gender"] = gender
    if language_code:
        voice["language_code"] = language_code
    try:
        resp = _request(endpoint, "voices", {"store": True, "voice": voice})
    except GeminiError as e:
        # An unrecognised language tag should not block casting: retry once without it.
        if language_code and "language" in str(e).lower():
            voice.pop("language_code")
            resp = _request(endpoint, "voices", {"store": True, "voice": voice})
        else:
            raise
    v = resp.get("voice", resp) if isinstance(resp.get("voice"), dict) else resp
    voice_id = v.get("id") or v.get("name", "").split("/")[-1]
    if not voice_id:
        raise GeminiError(f"voices.create returned no id: {json.dumps(resp)[:400]}")
    sample = v.get("sample_audio") or v.get("sampleAudio") or {}
    wav = _wav(sample["data"], sample.get("mime_type") or sample.get("mimeType")) if sample.get("data") else None
    return voice_id, wav, {k: val for k, val in v.items() if k not in ("sample_audio", "sampleAudio")}


def synthesize(endpoint: str, model: str, voice: str, text: str, style: str = "") -> bytes:
    """One single-speaker turn in a prebuilt or designed voice. Returns a WAV file's bytes."""
    item = {"type": "text", "text": text}
    if style:
        item["annotations"] = [{"type": "speech_metadata", "style": style}]
    body = {
        "model": model,
        "input": [{"type": "user_input", "content": [item]}],
        "response_format": {"type": "audio"},
        "generation_config": {"speech_config": [{"voice": voice}]},
    }
    resp = _request(endpoint, "interactions", body)
    blocks = _audio_blocks(resp.get("steps", resp))
    if not blocks:
        raise GeminiError(f"interactions returned no audio: {json.dumps(resp, ensure_ascii=False)[:400]}")
    last = blocks[-1]
    return _wav(last["data"], last.get("mime_type") or last.get("mimeType"))
