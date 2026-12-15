"""vd8uyh: raw Stable Audio 3 Medium takes for the Astra mech remake (prompts_mechs.py).
  <SA3 python> gen_mechs.py <Rim3D_Codex\\_mechs>   writes <folder>/<cue>_s<seed>.wav + jobs.json + DONE.txt per folder.
Run with the SA3 app's python (C:\\Dev\\Rim3D\\game\\Saved\\agj11y_sounds\\HOW.txt). Skips takes that exist."""
import json
import os
import sys
import time

APP = r"C:\pinokio\api\stable-audio-3-small.pinokio\app"
sys.path.insert(0, APP)
os.environ.setdefault("HF_HOME", r"C:\pinokio\cache\HF_HOME")
os.environ.setdefault("HF_HUB_OFFLINE", "1")
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import prompts_mechs as P  # noqa: E402

ROOT = sys.argv[1]
model = None
t0 = time.time()
# Shared set first (every machine uses it), then machines in brief order.
for folder, jobs in P.JOBS.items():
    out = os.path.join(ROOT, *folder.split("/"))
    os.makedirs(out, exist_ok=True)
    takes = [(k, pr, dur, sd) for k, pr, dur, seeds in jobs for sd in seeds]
    json.dump([dict(file="%s_s%d.wav" % (k, sd), prompt=pr, seed=sd, dur=dur) for k, pr, dur, sd in takes],
              open(os.path.join(out, "jobs.json"), "w"), indent=1)
    todo = [j for j in takes if not os.path.exists(os.path.join(out, "%s_s%d.wav" % (j[0], j[3])))]
    if todo and model is None:
        import soundfile as sf  # noqa: F401
        import stable_audio_3.model as model_module
        import stable_audio_3.model_configs as model_configs
        from stable_audio_3.model_configs import ModelConfig
        from stable_audio_3 import StableAudioModel
        cfg = ModelConfig("cocktailpeanut/stable-audio-3-medium", "model_config.json", "model.safetensors")
        model_configs.models["medium"] = cfg
        model_configs.all_models["medium"] = cfg
        model_module.all_models = model_configs.all_models
        model = StableAudioModel.from_pretrained("medium")
    for name, prompt, dur, sd in todo:
        import soundfile as sf
        dst = os.path.join(out, "%s_s%d.wav" % (name, sd))
        audio = None
        for _ in range(5):
            try:
                audio = model.generate(prompt=prompt, duration=dur, seed=sd)
                break
            except RuntimeError as e:
                if "out of memory" not in str(e).lower():
                    raise
                import torch
                torch.cuda.empty_cache()
                print("OOM, waiting", flush=True)
                time.sleep(60)
        if audio is None:
            continue
        a = audio.detach().float().cpu().numpy()
        if a.ndim == 3:
            a = a[0]
        sf.write(dst, a.T, model.model.sample_rate, subtype="FLOAT")
    with open(os.path.join(out, "DONE.txt"), "w") as f:
        f.write("%d takes, %.0f s\n" % (len(takes), time.time() - t0))
    print(folder, "done %.0fs" % (time.time() - t0), flush=True)
print("all done %.0fs" % (time.time() - t0), flush=True)
