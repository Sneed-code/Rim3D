"""When what a clip's right hand holds is at the mouth: draws on a smoke, sips (docs/design/smoking.md).

    blender -b --python tools/mocap/draws.py -- <folder of cleaned clips> <out.json> <Name> ...
    python3 tools/mocap/draws.py --register <out.json>      (the `draws` rows of data/defs/MotionTakes)

A draw is when the fingers stay within `NEAR` of the nearest they come to the lips that time, at most `FAR` from them, for
at least `SHORTEST` seconds. Written as from, to, from, to ... seconds into the clip."""
import json
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
NEAR, FAR, SHORTEST = 0.035, 0.17, 0.2
# The lips from the head joint, the way the face looks and up, metres at 1.80 m (measured on the game's own body).
LIPS = (0.115, 0.045)


def draws(distance, fps):
    """Spans of frames at the mouth: from each local nearest outwards while it stays near that."""
    out, f = [], 0
    while f < len(distance):
        if distance[f] > FAR:
            f += 1
            continue
        end = f
        while end + 1 < len(distance) and distance[end + 1] <= FAR:
            end += 1
        least = min(distance[f:end + 1])
        at = [i for i in range(f, end + 1) if distance[i] <= least + NEAR]
        if (at[-1] - at[0]) / fps >= SHORTEST:
            out += [round(at[0] / fps, 2), round(at[-1] / fps, 2)]
        f = end + 1
    return out


def measure(folder, out, names):
    import bpy
    from mathutils import Vector
    result = {}
    for name in names:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        path = Path(folder) / name / f"{name}.fbx"
        bpy.ops.import_scene.fbx(filepath=str(path if path.exists() else folder))
        arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
        scene = bpy.context.scene
        fps = scene.render.fps / scene.render.fps_base
        bones = {b.name.split(":")[-1]: b for b in arm.pose.bones}
        rest = {k: arm.matrix_world @ b.bone.matrix_local for k, b in bones.items()}
        head = rest["Head"]
        size = head.translation.z / 1.58
        lips = head.inverted() @ (head.translation + Vector((0, -LIPS[0], LIPS[1])) * size)  # the body faces -Y at rest
        first, last = (int(round(v)) for v in arm.animation_data.action.frame_range)
        distance = []
        for f in range(first, last + 1):
            scene.frame_set(f)
            m = arm.matrix_world
            mouth = m @ bones["Head"].matrix @ lips
            tips = [m @ bones[b].tail for b in ("RightHandIndex2", "RightHandMiddle2") if b in bones]
            tip = sum(tips, Vector()) / len(tips)
            distance.append((tip - mouth).length / size)
        result[name] = {"draws": draws(distance, fps), "nearest": round(min(distance), 3), "distance": [round(d, 3) for d in distance]}
        print(name, result[name]["draws"], "nearest", result[name]["nearest"])
    Path(out).write_text(json.dumps(result))


def register(path):
    takes = REPO / "data/defs/MotionTakes/MotionTakes.json"
    rows = json.loads(takes.read_text(encoding="utf-8"))
    for name, info in json.loads(Path(path).read_text()).items():
        for row in rows:
            if row["defName"] == name:
                row["draws"] = info["draws"]
    takes.write_text("[\n  " + ",\n  ".join(json.dumps(r) for r in rows) + "\n]\n", encoding="utf-8")


if __name__ == "__main__":
    if "--register" in sys.argv:
        register(sys.argv[sys.argv.index("--register") + 1])
    else:
        measure(*sys.argv[sys.argv.index("--") + 1:][:2], sys.argv[sys.argv.index("--") + 3:])
