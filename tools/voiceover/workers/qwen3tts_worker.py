"""Qwen3-TTS batch worker (zero-shot voice cloning). Runs inside external/qwen3-tts/.venv.

    <qwen3-tts>/.venv/Scripts/python.exe qwen3tts_worker.py --repo <qwen3-tts> --model-dir models/Qwen3-TTS-12Hz-1.7B-Base --jobs jobs.jsonl

Each job line: {"id", "text", "ref", "refText", "out", "emotion", "seed"}.
Uses Qwen3-TTS Base's generate_voice_clone with (ref_audio, ref_text), caching per-speaker
voice clone prompts across lines when supported.
"""
import argparse
import json
import os
import sys
import traceback


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--repo", required=True)
    ap.add_argument("--jobs", required=True)
    ap.add_argument("--model-dir", default="models/Qwen3-TTS-12Hz-1.7B-Base")
    ap.add_argument("--fp16", action="store_true", help="use bfloat16 on CUDA")
    ap.add_argument("--lang", default="Chinese")
    args = ap.parse_args()

    jobs_path = os.path.abspath(args.jobs)
    os.chdir(args.repo)
    sys.path.insert(0, os.path.abspath(args.repo))
    import soundfile as sf  # noqa: E402
    import torch  # noqa: E402
    from qwen_tts import Qwen3TTSModel  # noqa: E402

    device = "cuda:0" if torch.cuda.is_available() else "cpu"
    dtype = torch.bfloat16 if (args.fp16 and torch.cuda.is_available()) else torch.float32
    model_path = args.model_dir
    model = Qwen3TTSModel.from_pretrained(model_path, device_map=device, dtype=dtype)
    print("READY", flush=True)

    with open(jobs_path, encoding="utf-8") as f:
        jobs = [json.loads(line) for line in f if line.strip()]

    prompt_cache = {}
    has_prompt_api = hasattr(model, "create_voice_clone_prompt")

    failed = 0
    for job in jobs:
        try:
            seed = int(job.get("seed", 0))
            torch.manual_seed(seed)
            if torch.cuda.is_available():
                torch.cuda.manual_seed_all(seed)
            os.makedirs(os.path.dirname(job["out"]), exist_ok=True)
            ref = job["ref"]
            ref_text = (job.get("refText") or "").strip()
            cache_key = (ref, ref_text)
            if has_prompt_api:
                if cache_key not in prompt_cache:
                    if ref_text:
                        prompt_cache[cache_key] = model.create_voice_clone_prompt(
                            ref_audio=ref, ref_text=ref_text, x_vector_only_mode=False
                        )
                    else:
                        prompt_cache[cache_key] = model.create_voice_clone_prompt(
                            ref_audio=ref, x_vector_only_mode=True
                        )
                wavs, sr = model.generate_voice_clone(
                    text=job["text"],
                    language=args.lang,
                    voice_clone_prompt=prompt_cache[cache_key],
                )
            else:
                kwargs = dict(text=job["text"], language=args.lang, ref_audio=ref)
                if ref_text:
                    kwargs["ref_text"] = ref_text
                else:
                    kwargs["x_vector_only_mode"] = True
                wavs, sr = model.generate_voice_clone(**kwargs)
            sf.write(job["out"], wavs[0], sr)
            print(f"DONE {job['id']}", flush=True)
        except Exception as e:
            failed += 1
            traceback.print_exc(file=sys.stderr)
            print(f"FAIL {job['id']} {type(e).__name__}: {e}", flush=True)
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
