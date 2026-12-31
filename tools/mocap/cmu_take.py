"""Recordings from the CMU motion capture library made ready for clip_clean.py, as if they came from a video.

    blender -b --python tools/mocap/cmu_take.py -- <a cleaned clip's .fbx> <out folder> <take>[+<partner take>] ...

A take such as 60_02 is <out>/../sk/60_02.glb or fetched there: huggingface.co/datasets/codepawl/cmu-mocap-glb, skeleton/<take>, free for any
use. Writes <out>/cmu_60_02/cmu_60_02_mixamo_retargeted.fbx (two people: cmu_pair_60_02 with _p1 and _p2), whole; the
cuts and loops are in assets/mocap_clips.json like every other clip's. A pair's two halves share one floor (cmu_pair.py)."""
import json
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
import numpy as np
from cmu_pair import read, write

LIBRARY = "https://huggingface.co/datasets/codepawl/cmu-mocap-glb/resolve/main/"


def fetch(take, folder):
    path = f"{folder}/{take}.glb"
    if os.path.exists(path):
        return path
    os.makedirs(folder, exist_ok=True)
    index = f"{folder}/metadata.jsonl"
    if not os.path.exists(index):
        subprocess.run(["curl", "-sfL", "-o", index, LIBRARY + "metadata.jsonl"], check=True)
    row = next(r for r in map(json.loads, open(index, encoding="utf-8")) if r["id"].split("-")[0] == take)
    subprocess.run(["curl", "-sfL", "-o", path, LIBRARY + row["files"]["skeleton"]], check=True)
    return path


def main():
    template, out, *takes = sys.argv[sys.argv.index("--") + 1:]
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=template, use_anim=False)
    arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    at = {b.name.split(":")[-1]: arm.matrix_world @ b.head_local for b in arm.data.bones}
    ours = (at["LeftUpLeg"] - at["LeftLeg"]).length + (at["LeftLeg"] - at["LeftFoot"]).length
    for names in takes:
        people = [read(fetch(t, os.path.normpath(out + "/../sk"))) for t in names.split("+")]
        # One size for both, so they keep fitting: our legs against the first one's own.
        p = people[0][1]
        theirs = np.linalg.norm(p["lfemur"][0] - p["ltibia"][0]) + np.linalg.norm(p["ltibia"][0] - p["lfoot"][0])
        name = "cmu_" + ("pair_" if len(people) > 1 else "") + names.split("+")[0]
        for i, person in enumerate(people):
            tail = f"_p{i + 1}" if len(people) > 1 else ""
            write(person, ours / theirs, template, f"{out}/{name}/{name}{tail}_mixamo_retargeted.fbx", back=False)


main()
