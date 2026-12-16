"""CosyVoice (2 or 3) batch worker, the alternative local backend. Runs in the CosyVoice environment.

    <cosyvoice-python> cosyvoice_worker.py --repo <CosyVoice> --model-dir pretrained_models/CosyVoice2-0.5B --jobs jobs.jsonl

Same job lines as indextts2_worker.py. Uses instruct mode: the reference clip gives the speaker and the
line's emotion becomes the natural-language instruction. CosyVoice's Python API has changed between
releases (CosyVoice2 class vs AutoModel, prompt tensor vs prompt path); both shapes are tried. Less
tested than IndexTTS2: check the first renders before running a whole script through it.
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
    ap.add_argument("--model-dir", default="pretrained_models/CosyVoice2-0.5B")
    ap.add_argument("--fp16", action="store_true")
    args = ap.parse_args()

    jobs_path = os.path.abspath(args.jobs)
    os.chdir(args.repo)
    sys.path.insert(0, os.path.abspath(args.repo))
    sys.path.insert(0, os.path.abspath(os.path.join(args.repo, "third_party", "Matcha-TTS")))
    import torch  # noqa: E402
    import torchaudio  # noqa: E402

    try:
        from cosyvoice.cli.cosyvoice import AutoModel  # noqa: E402
        model = AutoModel(model_dir=args.model_dir)
    except ImportError:
        from cosyvoice.cli.cosyvoice import CosyVoice2  # noqa: E402
        model = CosyVoice2(args.model_dir, load_jit=False, load_trt=False, fp16=args.fp16)
    v3 = "cosyvoice3" in args.model_dir.lower()
    print("READY", flush=True)

    def prompt_for(ref):
        try:
            from cosyvoice.utils.file_utils import load_wav
            return load_wav(ref, 16000)
        except Exception:
            return ref

    failed = 0
    with open(jobs_path, encoding="utf-8") as f:
        jobs = [json.loads(line) for line in f if line.strip()]
    for job in jobs:
        try:
            torch.manual_seed(int(job.get("seed", 0)))
            os.makedirs(os.path.dirname(job["out"]), exist_ok=True)
            instruct = f"请用{job['emotion']}的语气说这句话。" if job.get("emotion") else "请自然地说这句话。"
            instruct = (f"You are a helpful assistant. {instruct}<|endofprompt|>" if v3 else f"{instruct}<|endofprompt|>")
            try:
                chunks = list(model.inference_instruct2(job["text"], instruct, job["ref"], stream=False))
            except Exception:
                chunks = list(model.inference_instruct2(job["text"], instruct, prompt_for(job["ref"]), stream=False))
            speech = torch.cat([c["tts_speech"] for c in chunks], dim=1)
            torchaudio.save(job["out"], speech, model.sample_rate)
            print(f"DONE {job['id']}", flush=True)
        except Exception as e:
            failed += 1
            traceback.print_exc(file=sys.stderr)
            print(f"FAIL {job['id']} {type(e).__name__}: {e}", flush=True)
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
