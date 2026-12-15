"""yrxrmz: raw Stable Audio 3 Medium takes for Tank_Sounds (prompts_tank.py). Usage: python gen_tank.py <out dir>
Run with the SA3 app's python (see game/Saved/agj11y_sounds/HOW.txt on the PC). Skips takes that exist."""
import os, sys, time, json
APP = r"C:\pinokio\api\stable-audio-3-small.pinokio\app"
sys.path.insert(0, APP)
os.environ.setdefault("HF_HOME", r"C:\pinokio\cache\HF_HOME")
os.environ.setdefault("HF_HUB_OFFLINE", "1")
import soundfile as sf
import stable_audio_3.model as model_module
import stable_audio_3.model_configs as model_configs
from stable_audio_3.model_configs import ModelConfig
from stable_audio_3 import StableAudioModel
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import prompts_tank as P
OUT = sys.argv[1]
os.makedirs(OUT, exist_ok=True)
jobs = [(k, pr, dur, sd) for k, pr, dur, seeds in P.JOBS for sd in seeds]
json.dump([dict(file="%s_s%d.wav" % (k, sd), prompt=pr, seed=sd, dur=dur) for k, pr, dur, sd in jobs],
          open(os.path.join(OUT, "jobs.json"), "w"), indent=1)
todo = [j for j in jobs if not os.path.exists(os.path.join(OUT, "%s_s%d.wav" % (j[0], j[3])))]
if not todo:
    print("all takes exist"); sys.exit(0)
REPO = "cocktailpeanut/stable-audio-3-medium"
cfg = ModelConfig(REPO, "model_config.json", "model.safetensors")
model_configs.models["medium"] = cfg
model_configs.all_models["medium"] = cfg
model_module.all_models = model_configs.all_models
t0 = time.time()
model = StableAudioModel.from_pretrained("medium")
sr = model.model.sample_rate
for i, (name, prompt, dur, sd) in enumerate(todo):
    dst = os.path.join(OUT, "%s_s%d.wav" % (name, sd))
    audio = None
    for attempt in range(5):
        try:
            audio = model.generate(prompt=prompt, duration=dur, seed=sd)
            break
        except RuntimeError as e:
            if "out of memory" not in str(e).lower():
                raise
            import torch; torch.cuda.empty_cache(); print("OOM, waiting", flush=True); time.sleep(60)
    if audio is None:
        continue
    a = audio.detach().float().cpu().numpy()
    if a.ndim == 3:
        a = a[0]
    sf.write(dst, a.T, sr, subtype="FLOAT")
    print(i, len(todo), name, sd, "%.0fs" % (time.time() - t0), flush=True)
print("done %.0fs" % (time.time() - t0), flush=True)
