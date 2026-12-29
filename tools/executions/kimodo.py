"""Whole moves from NVIDIA's Kimodo, on the cloud's own processor (no graphics card; about 40 s a try). It is told in a sentence what happens and gets a few
poses it has to pass through, taken from our recorded clips; it fills in the body between them. Living faces and animals are never made with it.

    <venv>/bin/python tools/executions/kimodo.py drive|struggle|turn_back|turn_side ... [--tries 2] [--seed N]
        makes clips/Try_<job>_<n>.npz (the clip man's format, man.py); copy the best one over clips/<JOBS[job][0]>.npz, then run drive.py,
        victim.py, turn.py. The chosen ones are kept in the project files: 0xse71/kimodo/.

Set up under KIMODO (default /root/work/kimodo); download.pytorch.org is closed to the cloud, so everything comes from PyPI and huggingface.co:
    kimodo/          git clone https://github.com/nv-tlabs/kimodo                                            code Apache-2.0
    venv/            torch==2.9.1 (newer ones have no jit.script), transformers==5.1.0, hydra-core, omegaconf, scipy, einops ...
    models/kimodo/   huggingface.co/nvidia/Kimodo-SOMA-RP-v1.2                    NVIDIA Open Model License: commercial use allowed, NVIDIA claims nothing made with it
    models/adapter/  huggingface.co/ubaada/kimodo-qwen3-0.6b-adapter              Apache-2.0; its config.json names models/qwen as the base model
    models/qwen/     huggingface.co/Qwen/Qwen3-Embedding-0.6B                     Apache-2.0

Fewer than 20 poses, at most 10 s, sentences that begin with "A person". Kimodo's man: y up, facing +z; ours: z up, facing -y, 1.5 m."""
import json, os, sys, time
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from man import *

HOME = os.environ.get("KIMODO", "/root/work/kimodo")
TURN = ["A person holding a spear pushes something heavy on the ground over with their right foot, then walks around to the right and stops.",
        "A person kicks something low slowly with the right foot, pushing it over, then takes a few steps turning right while holding a spear in both hands."]
# job: the clip it becomes, the sentence, frames, seed
JOBS = dict(
    drive=("KimodoDrive", "A person puts their left foot on something low, lifts a pole high with both hands, one hand above the head, drives it straight down into the ground, leans their whole weight on it with straight arms, pushes harder, and pulls it out upward with the legs and back.", 260, 11),
    struggle=("KimodoStruggle", "A person lying face down on the ground struggles and squirms, pushing up with their arms and kicking their legs, then goes limp.", 226, 21),
    turn_back=("KimodoTurnBack", TURN[0], 112, 31), turn_side=("KimodoTurnSide", TURN[1], 112, 32))
ENDS, ROUND = dict(turn_back=(.542, -.826), turn_side=(.521, -.610)), -101.      # where the turn ends (his left, his back; metres): there the execution begins; how far he has turned


import acts, kneel                           # the executions of the other weapons
JOBS |= acts.JOBS | kneel.JOBS


def poses(job):
    """[(frame, man, turns, hips)] the move has to pass through."""
    if job in acts.JOBS: return acts.poses(job)
    if job in kneel.JOBS: return kneel.poses(job)
    def of(clip, times): m = Man(clip); o = m.P[0, 0] * [1, 1, 0]; return [(round(t * FPS), m, m.R[round(t * FPS)], m.P[round(t * FPS), 0] - o) for t in times]
    if job == "drive": return of("DriveKeys", [0, .9, 1.7, 2.4, 3.2, 3.74, 4.3, 4.8, 5.9, 6.6, 7.3, 8.6])       # drive.py --keys
    if job == "struggle": return of("VictimRecorded", [0, 1.12, 2.1, 3.55, 7.4])                                                   # victim.py --recorded
    start = of("DriveKeys", [0])[0]; _, m, R, hip = start; Z = about((0, 0, 1), ROUND); to = np.array([*ENDS[job], 0.]); end = np.array([Z @ r for r in R]), Z @ hip + to
    return [(0, m, R, hip), (1, m, R, hip)] + [(f + 4, *rest) for f, *rest in of("ExecShove", [f / FPS for f in (17, 24, 31, 38)])] + [(f, m, *end) for f in (110, 111)]


# ours <- Kimodo's
M = np.array([[1, 0, 0], [0, 0, -1], [0, 1, 0]], float); SCALE = .80 / .955      # its axes; the hips' height, ours over theirs
OURS = {"Hips": "Hips", "Spine": "Spine1", "Spine1": "Spine2", "Spine2": "Chest", "Neck": "Neck1", "Head": "Head"}
for _s in ("Left", "Right"): OURS |= {_s + a: _s + b for a, b in (("Shoulder", "Shoulder"), ("Arm", "Arm"), ("ForeArm", "ForeArm"), ("Hand", "Hand"), ("UpLeg", "Leg"), ("Leg", "Shin"), ("Foot", "Foot"), ("ToeBase", "ToeBase"))}
NEXT = dict(Shoulder="Arm", Arm="ForeArm", ForeArm="Hand", UpLeg="Leg", Leg="Foot", Foot="ToeBase")


class Theirs:
    def __init__(s, skeleton):
        s.names = list(skeleton.bone_order_names); s.parents = [int(p) for p in skeleton.joint_parents]; s.rest = np.asarray(skeleton.neutral_joints, float); s.i = {n: k for k, n in enumerate(s.names)}

    def align(s, m):
        """The turn from our bone's rest direction to theirs: the two men don't stand in the same pose at rest."""
        A = {}
        for k, q in OURS.items():
            side = next((x for x in ("Left", "Right") if k.startswith(x)), ""); b = k[len(side):]; A[k] = np.eye(3)
            if side and b in NEXT: A[k] = between(m.H0[m.i[side + NEXT[b]]] - m.H0[m.i[k]], M @ (s.rest[s.i[OURS[side + NEXT[b]]]] - s.rest[s.i[q]]))
            if b == "Hand": A[k] = A[side + "ForeArm"]
            if b == "ToeBase": A[k] = A[side + "Foot"]
        return A

    def ours(s, turns, hips, base="SpearFinish"):
        """Its world turns and hips as our clip."""
        m = Man(base); A = s.align(m); P, R = [], []
        for g, h in zip(turns, hips):
            r = np.empty((len(m.names), 3, 3))
            for k in m.order: n = m.names[k]; r[k] = M @ g[s.i[OURS[n]]] @ M.T @ A[n] @ m.R0[k] if n in OURS else r[m.par[k]] @ m.R0[m.par[k]].T @ m.R0[k]
            R.append(r); P.append(m.fk(r, M @ h * SCALE))
        return m, np.array(P), np.array(R)

    def keys(s, poses):
        """Our poses as what Kimodo calls a full body constraint."""
        from scipy.spatial.transform import Rotation
        back = {v: k for k, v in OURS.items()}; out = dict(type="fullbody", frame_indices=[], local_joints_rot=[], root_positions=[])
        for f, m, R, hip in poses:
            A = s.align(m); G = np.empty((len(s.names), 3, 3))
            for j, n in enumerate(s.names): k = m.i.get(back.get(n)); p = s.parents[j]; G[j] = M.T @ (R[k] @ m.R0[k].T @ A[back[n]].T) @ M if k is not None else G[p] if p >= 0 else np.eye(3)
            local = np.array([G[j] if p < 0 else G[p].T @ G[j] for j, p in enumerate(s.parents)]); out["frame_indices"].append(int(f)); out["local_joints_rot"].append(Rotation.from_matrix(local).as_rotvec().tolist()); out["root_positions"].append((M.T @ np.asarray(hip) / SCALE).tolist())
        return out


def load():
    os.environ["TQDM_DISABLE"] = "1"; sys.path[:0] = [HOME + "/kimodo", HOME + "/models/adapter"]
    import torch, kimodo_qwen_encoder
    from hydra.utils import instantiate
    from omegaconf import OmegaConf
    torch.set_num_threads(os.cpu_count()); D = HOME + "/models/kimodo"; text = kimodo_qwen_encoder.QwenKimodoEncoder.from_pretrained(HOME + "/models/adapter", device="cpu")
    c = OmegaConf.to_container(OmegaConf.merge(OmegaConf.load(D + "/config.yaml"), {"checkpoint_dir": D}), resolve=True); c.pop("checkpoint_dir"); model = instantiate(OmegaConf.create(c), device="cpu", text_encoder=text).eval(); slow = model.denoiser.forward
    half = "amx_bf16" in open("/proc/cpuinfo").read() or "avx512_bf16" in open("/proc/cpuinfo").read()
    def quick(*a, **k):   # half precision for the denoiser alone: twice as fast, looks the same; on a processor that can't do it (some cloud machines) seven times slower
        with torch.autocast("cpu", dtype=torch.bfloat16, enabled=half): o = slow(*a, **k)
        return o.float() if isinstance(o, torch.Tensor) else o
    model.denoiser.forward = quick; return model


if __name__ == "__main__":
    import argparse, tempfile
    a = argparse.ArgumentParser(); a.add_argument("job", choices=JOBS, nargs="+"); a.add_argument("--tries", type=int, default=2); a.add_argument("--seed", type=int); a = a.parse_args(); model = load(); import torch
    from kimodo.constraints import load_constraints_lst
    from kimodo.tools import seed_everything
    from kimodo.skeleton import SOMASkeleton30
    them = Theirs(SOMASkeleton30().somaskel77)
    for job in a.job:
        _, says, frames, seed = JOBS[job]; t = time.time(); seed_everything(a.seed or seed)
        with tempfile.NamedTemporaryFile("w", suffix=".json") as f: json.dump([them.keys(poses(job))], f); f.flush(); must = load_constraints_lst(f.name, model.skeleton)
        with torch.no_grad(): o = model([says], [frames], constraint_lst=must, num_denoising_steps=50, num_samples=a.tries, multi_prompt=True, num_transition_frames=5, post_processing=False, return_numpy=True, progress_bar=lambda x: x, first_heading_angle=torch.tensor([0.] * a.tries), cfg_type="separated", cfg_weight=[2., 2.])
        for n in range(a.tries): m, P, R = them.ours(o["global_rot_mats"][n], o["posed_joints"][n][:, 0]); keep(m, P, R, f"Try_{job}_{n}"); print(f"Try_{job}_{n}: hardest", hardest(m, P), flush=True)
        print(f"{(time.time() - t) / a.tries:.0f} s a try", flush=True)
