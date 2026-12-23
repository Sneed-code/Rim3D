"""MetaHuman's whole face rig on our MakeHuman head (docs/design/faces-mocap.md, "Full MetaHuman face rig"; sneed
2026-12-14: "copy as much as you can for face rigging to get the most expression we can", the current MetaHuman face
shapes staying the default and this an option to tick in the character creator).

    python tools/makehuman/mh_facerig.py --dna Ada.dna --base base.obj --dump expressions.json [--out assets/mh_facerig]

The "MetaHuman face shapes" (mh_faceshapes.py) are 51 whole ARKit faces, each MetaHuman's rig evaluated for one ARKit
shape alone, laid on top of each other in the game. MetaHuman's rig does more than add them: it works in its own face
controls (raw controls: CTRL_expressions.mouthLipsPressL, jawOpen, ...) and, when controls act together, adds
corrective expressions (RigLogic's PSDs: a lip press while the jaw is open, a smile with the mouth open, the cheek
under a squint, ...), each a product of the controls that make it. This bakes that rig onto our head:

1. One morph per raw control that any face we play moves (the ARKit mapping pose asset's controls and every control
   MetaHuman's own expression takes move): `Face_MR_<control>`, the rig evaluated with that control alone at 1.
2. One morph per corrective expression those controls can make: `Face_MC_<n>`, the rig evaluated with only that PSD
   at 1 (every rig output is linear in RigLogic's inputs, so this is exactly what the PSD adds on top of its controls).
   Those that move our head by less than PRUNE_CM are left out.
   Then arcs: in-betweens (Face_MI_) and cross shapes for pairs turning the same joint (Face_MX_), where our faces use
   them (see "Arcs" below): MetaHuman's joints turn, morphs only slide.
3. assets/face_mocap/mh_rig.json: the controls, which ARKit shape moves which control by how much (the mapping pose
   asset), and each kept PSD's inputs and weights. The game (PawnFaceMocap.cpp ToMetaHumanRig) turns the face's ARKit
   weights into controls, works out the PSDs as RigLogic does (product of input times weight, clamped 0..1) and sets
   the morphs: MetaHuman's rig, live, on our head.
4. assets/face_mocap/mh_rig_clips.json: for every MetaHuman expression take in mh_clips.json, per frame, what the
   ARKit curves lost (mh_expressions.py solves MetaHuman's controls back to 52 ARKit curves; lip presses, lip rolls,
   nasolabial lines and more have no ARKit shape): the take's own controls minus what its curves give, one signed byte
   per control per frame. The game adds it back while that take plays, so MetaHuman's expressions play with every
   control MetaHuman moved.

Same transfer as mh_faceshapes.py (its Transfer: the wrap of our head onto MetaHuman's, helpers on teeth and eyes).
"""
import argparse
import base64
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, ".."))
import mh_expressions  # noqa: E402
import mh_faceshapes  # noqa: E402
from face_mocap import ARKIT  # noqa: E402

PRUNE_CM = 0.05        # a corrective that moves our head by less than half a millimetre at full is left out
ACTIVE = 0.02          # a control an expression take moves by more than this is part of the rig
PREFIX = "CTRL_expressions."
RAW_MORPH = "Face_MR_"
PSD_MORPH = "Face_MC_"
MID_MORPH = "Face_MI_"
CROSS_MORPH = "Face_MX_"
ARC_CM = 0.05          # an arc missed by more than half a millimetre gets its in-between or cross shape
CROSS_TRIED = 400      # pairs of controls (most used together first) whose cross shape is worked out
RESIDUAL_SCALE = 127.0
TEETH_CM = 0.03        # a shape that moves the teeth or tongue more than this is built in Blender (linear_morphs.py)


def short(raw_name):
    return raw_name[len(PREFIX):]


def arkit_rows(poses, index):
    """ARKit curve -> {raw index: value} from the mapping pose asset (assets/face_mocap/mh_arkit_pose.json)."""
    out = {}
    for key, pose in poses.items():
        curve = key[0].lower() + key[1:]
        if curve not in ARKIT:
            continue
        row = {}
        for name, value in pose.items():
            i = index.get(PREFIX + name)
            if i is not None and value != 0:
                row[i] = float(value)
        out[curve] = row
    return out


def anim_raw(dna, anim):
    """An expression take's raw controls (frames x raw count), from the dump's lower-case curve names."""
    lower = {n.lower().replace(".", "_"): i for i, n in enumerate(dna.raw_names)}
    Y = np.zeros((anim["frames"], len(dna.raw_names)))
    for name, values in anim["curves"].items():
        i = lower.get(name.lower())
        if i is not None:
            v = np.asarray(values, dtype=float)
            Y[:len(v), i] = v[:anim["frames"]]
    return np.clip(Y, 0.0, 1.0)


def takes(dump):
    """(clip name in mh_clips.json, raw frames, held?) for every take mh_expressions.py made a clip from, in its order."""
    out = []
    for anim in dump["anims"]:
        if not mh_expressions.emotion_of(anim["path"]) or len(anim["curves"]) < 20:
            continue
        out.append((anim["name"], anim, None))
    for _emotion, where, frame in mh_expressions.HELD:
        anim = next((a for a in dump["anims"] if where in a["path"] and len(a["curves"]) >= 20), None)
        if anim is not None:
            out.append((f"{anim['name']}_{frame}", anim, frame))
    return out


def control_usage(dna, raws, rows, take_raw, clips_path, step=4):
    """How our faces use the controls: every MetaHuman take's frames and every capture clip's (every `step`th frame,
    through MetaHuman's ARKit mapping). Returns p95 (per control, its 95th percentile) and both (per pair, the 99th
    percentile of the two together, x_a * x_b)."""
    slot = {i: k for k, i in enumerate(raws)}
    frames = [Y[:, raws] for Y in take_raw.values()]
    if os.path.exists(clips_path):
        with open(clips_path, encoding="utf-8") as f:
            capture = json.load(f)
        P = np.zeros((len(ARKIT), len(raws)))
        for c, curve in enumerate(ARKIT):
            for i, v in rows.get(curve, {}).items():
                if i in slot:
                    P[c, slot[i]] = v
        for clip in capture["clips"]:
            frames.append(np.clip(unpack(clip["data"], clip["frames"])[::step] @ P, 0.0, 1.0))
    X = np.concatenate(frames)
    both = np.zeros((len(raws), len(raws)))
    active = np.where(X.max(axis=0) > 0.05)[0]
    for a in active:
        both[a, active] = np.percentile(X[:, a:a + 1] * X[:, active], 99, axis=0)
    return {"p95": np.percentile(X, 95, axis=0), "both": both}


def unpack(data, frames):
    raw = np.frombuffer(base64.b64decode(data), dtype=np.uint8).astype(float) / 255.0
    return raw.reshape(frames, len(ARKIT))


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--dna", required=True)
    ap.add_argument("--base", required=True)
    ap.add_argument("--dump", required=True, help="the MetaHumanDump commandlet's expressions.json (expression takes)")
    ap.add_argument("--out", default=os.path.join(REPO, "assets", "mh_facerig"))
    ap.add_argument("--rig", default=os.path.join(REPO, "assets", "face_mocap", "mh_rig.json"))
    ap.add_argument("--clips", default=os.path.join(REPO, "assets", "face_mocap", "mh_clips.json"))
    ap.add_argument("--rig-clips", default=os.path.join(REPO, "assets", "face_mocap", "mh_rig_clips.json"))
    ap.add_argument("--creator", default=os.path.join(HERE, "creator.json"), help="creator.json to give the rig's morphs ('' to leave it)")
    args = ap.parse_args(argv)

    with open(mh_faceshapes.POSES, encoding="utf-8") as f:
        poses = json.load(f)["poses"]
    with open(args.dump, encoding="utf-8") as f:
        dump = json.load(f)
    with open(args.clips, encoding="utf-8") as f:
        mh_clips = {c["name"]: c for c in json.load(f)["clips"]}

    tr = mh_faceshapes.Transfer(args.dna, args.base)
    dna = tr.dna
    nraw = len(dna.raw_names)
    index = dna.raw_index()
    rows = arkit_rows(poses, index)

    # Which controls are in play: the ARKit mapping's, and every one an expression take moves (tongue controls left
    # out, as mh_expressions.py leaves them out of the held faces: the tongue only comes out with tongueOut).
    used = set()
    for row in rows.values():
        used |= set(row)
    all_takes = takes(dump)
    take_raw = {}
    for name, anim, frame in all_takes:
        Y = anim_raw(dna, anim)
        if frame is not None:
            Y = Y[min(frame, len(Y) - 1)][None, :]
        take_raw[name] = Y
        for i in np.where(Y.max(axis=0) > ACTIVE)[0]:
            if "tongue" not in dna.raw_names[i].lower() and dna.raw_names[i].startswith(PREFIX):
                used.add(int(i))
    # Controls that drive nothing at LOD 0 are no use.
    feeds = set()
    for g in dna.joint_groups:
        nrow = int(g["lods"][0]) if len(g["lods"]) else len(g["out"])
        if nrow and len(g["inp"]):
            M = g["vals"].reshape(len(g["out"]), len(g["inp"]))[:nrow]
            feeds |= {int(i) for j, i in enumerate(g["inp"]) if np.abs(M[:, j]).max() > 0}
    n = int(dna.bs_lods[0]) if len(dna.bs_lods) else len(dna.bs_in)
    feeds |= {int(i) for i in dna.bs_in[:n]}
    psd_in = {}
    for r, c, v in zip(dna.psd_rows, dna.psd_cols, dna.psd_vals):
        psd_in.setdefault(int(r), []).append((int(c), float(v)))
    psds = sorted(r for r, ins in psd_in.items() if all(c in used for c, _ in ins) and r in feeds)
    # A control is kept if it moves the face itself or makes a kept PSD.
    raws = sorted(used)
    print(f"[mh_facerig] {len(raws)} controls in play ({len(feeds & used)} move the face), {len(psds)} correctives they can make")

    os.makedirs(args.out, exist_ok=True)
    for old in os.listdir(args.out):
        if old.endswith(".target"):
            os.remove(os.path.join(args.out, old))
    x = np.zeros(nraw + dna.psd_count)
    raw_out = []
    for i in raws:
        entry = {"name": short(dna.raw_names[i]), "shape": False}
        if i in feeds:
            x[:] = 0.0
            x[i] = 1.0
            d = tr.delta_x(x)
            move = np.linalg.norm(d, axis=1).max() * 10.0
            if move >= PRUNE_CM:
                mh_faceshapes.write_target(os.path.join(args.out, "raw_" + entry["name"] + ".target"), d)
                entry["shape"] = True
                entry["cm"] = round(float(move), 2)
        raw_out.append(entry)
    slot = {i: k for k, i in enumerate(raws)}
    psd_out = []
    moves = []
    for r in psds:
        x[:] = 0.0
        x[r] = 1.0
        d = tr.delta_x(x)
        move = np.linalg.norm(d, axis=1).max() * 10.0
        moves.append(move)
        if move < PRUNE_CM:
            continue
        k = r - nraw
        mh_faceshapes.write_target(os.path.join(args.out, f"psd_{k}.target"), d)
        psd_out.append({"n": k, "cm": round(float(move), 2),
                        "in": [[slot[c], round(v, 5)] for c, v in psd_in[r]],
                        "of": "*".join(raw_out[slot[c]]["name"] for c, _ in psd_in[r])})
    moves = np.array(moves)
    print(f"[mh_facerig] correctives: {len(psd_out)} kept of {len(psds)} (moves: median {np.median(moves):.2f} cm, "
          f"over 0.2 cm {(moves > 0.2).sum()}, over 0.5 cm {(moves > 0.5).sum()}, largest {moves.max():.2f} cm)")
    shapes = sum(e["shape"] for e in raw_out)
    print(f"[mh_facerig] {shapes} control shapes + {len(psd_out)} corrective shapes -> {args.out}")

    # Arcs. A control that turns a joint (the jaw, the lids, the lip corners) moves our points along an arc, and a morph
    # along a straight line: at half the control, or with two turning the same joint, the sum of straight lines misses
    # the arc (a lid half shut bulged out, a smile with the jaw half open off by 3 mm). So, for the controls and pairs
    # our faces actually use (MetaHuman's takes and the capture, as controls):
    # - an in-between per control whose half-way point is off by more than ARC_CM: the shape at 0.5 minus half the full
    #   shape (Face_MI_<control>, weight 4x(1-x): exact at 0, 0.5 and 1);
    # - a cross shape per pair turning the same joint whose together-at-full is off by more than ARC_CM where they are
    #   used together: the shape of both at 1 minus each alone (Face_MX_<a>_<b>, weight x_a * x_b).
    usage = control_usage(dna, raws, rows, take_raw, os.path.join(os.path.dirname(args.clips), "clips.json"))
    single = {}

    def alone(k, value=1.0):
        x[:] = 0.0
        x[raws[k]] = value
        return tr.delta_x(x)

    def full(k):
        if k not in single:
            single[k] = alone(k)
        return single[k]
    rotates = {}
    for k, e in enumerate(raw_out):
        if e["shape"]:
            x[:] = 0.0
            x[raws[k]] = 1.0
            rotates[k] = set(np.where(np.abs(dna.joint_deltas(x)[:, 3:6]).max(axis=1) > 0.5)[0].tolist())
    betweens = 0
    for k in rotates:
        if not rotates[k]:
            continue
        bow = alone(k, 0.5) - 0.5 * full(k)
        if np.linalg.norm(bow, axis=1).max() * 10.0 >= ARC_CM:
            mh_faceshapes.write_target(os.path.join(args.out, "mid_" + raw_out[k]["name"] + ".target"), bow)
            raw_out[k]["between"] = True
            betweens += 1
    pairs = []
    for a in rotates:
        for b in rotates:
            if a < b and rotates[a] & rotates[b] and usage["both"][a, b] > 0.1:
                pairs.append((usage["both"][a, b], a, b))
    pairs.sort(reverse=True)
    cross_out = []
    for together, a, b in pairs[:CROSS_TRIED]:
        x[:] = 0.0
        x[raws[a]] = 1.0
        x[raws[b]] = 1.0
        c = tr.delta_x(x) - full(a) - full(b)
        off = np.linalg.norm(c, axis=1).max() * 10.0
        if off * together >= ARC_CM:
            name = f"{raw_out[a]['name']}_{raw_out[b]['name']}"
            mh_faceshapes.write_target(os.path.join(args.out, "cross_" + name + ".target"), c)
            cross_out.append({"a": a, "b": b, "name": name, "cm": round(float(off), 2)})
    print(f"[mh_facerig] arcs: {betweens} in-betweens, {len(cross_out)} cross shapes (of {len(pairs)} pairs used together, "
          f"{min(CROSS_TRIED, len(pairs))} tried)")

    # The creator bases' morphs (creator.json): one per shape, laid on without a Blender build each ("linear",
    # linear_morphs.py) unless it moves the teeth or tongue (those are fitted by scale, so built in Blender).
    mouth = np.concatenate([tr.helpers[g] for g in ("helper-upper-teeth", "helper-lower-teeth", "helper-tongue") if g in tr.helpers])
    shapes_now = [("raw_" + e["name"], RAW_MORPH + e["name"]) for e in raw_out if e["shape"]] + \
                 [(f"psd_{p['n']}", f"{PSD_MORPH}{p['n']}") for p in psd_out] + \
                 [("mid_" + e["name"], MID_MORPH + e["name"]) for e in raw_out if e.get("between")] + \
                 [("cross_" + c["name"], CROSS_MORPH + c["name"]) for c in cross_out]
    lower = {}
    for _f, morph in shapes_now:
        assert morph.lower() not in lower, f"{morph} and {lower[morph.lower()]} differ only in case (FName is case-blind)"
        lower[morph.lower()] = morph
    built = []
    morph_specs = {}
    for fname, morph in shapes_now:
        d = np.zeros_like(tr.V)
        with open(os.path.join(args.out, fname + ".target"), encoding="utf-8") as f:
            for line in f:
                if line.strip() and not line.startswith("#"):
                    q = line.split()
                    d[int(q[0])] = [float(v) for v in q[1:4]]
        teeth = np.linalg.norm(d[mouth], axis=1).max() * 10.0 if len(mouth) else 0.0
        spec = {"targets": {"{mhrig}/" + fname: 1.0}}
        if teeth < TEETH_CM:
            spec["linear"] = True
        else:
            built.append(morph)
        morph_specs[morph] = spec
    if args.creator:
        with open(args.creator, encoding="utf-8") as f:
            creator = json.load(f)
        for base in creator["bases"]:
            kept = {k: v for k, v in base["morphs"].items() if not k.startswith((RAW_MORPH, PSD_MORPH, MID_MORPH, CROSS_MORPH))}
            kept.update(morph_specs)
            base["morphs"] = kept
        with open(args.creator, "w", encoding="utf-8", newline="\n") as f:
            json.dump(creator, f, indent=2)
            f.write("\n")
        print(f"[mh_facerig] creator.json: {len(morph_specs)} rig morphs per base, {len(built)} built in Blender (they move the "
              f"teeth): {', '.join(built)}")

    arkit = {}
    for curve in ARKIT:
        if curve in rows:
            arkit[curve] = [[slot[i], round(v, 5)] for i, v in sorted(rows[curve].items()) if i in slot]
    rig = {"comment": "MetaHuman's face rig on our head (tools/makehuman/mh_facerig.py, docs/design/faces-mocap.md 'Full MetaHuman face "
                      "rig'): controls (Face_MR_<name> where shape), what each ARKit curve sets them to, and the corrective "
                      "expressions (Face_MC_<n>, value = product of input times weight, clamped 0..1).",
           "controls": raw_out, "arkit": arkit, "psd": psd_out, "cross": cross_out}
    with open(args.rig, "w", encoding="utf-8", newline="\n") as f:
        json.dump(rig, f, indent=1)

    # What the ARKit curves lost on MetaHuman's own takes, per frame.
    P = np.zeros((len(ARKIT), len(raws)))
    for c, curve in enumerate(ARKIT):
        for i, v in rows.get(curve, {}).items():
            if i in slot:
                P[c, slot[i]] = v
    blink = set()
    for curve in ("eyeBlinkLeft", "eyeBlinkRight"):
        blink |= {slot[i] for i in rows.get(curve, {}) if i in slot}
    clips = []
    lost = []
    for name, anim, frame in all_takes:
        clip = mh_clips.get(name)
        if clip is None:
            print(f"[mh_facerig] {name}: not in mh_clips.json, skipped")
            continue
        F = unpack(clip["data"], clip["frames"])
        Y = take_raw[name][:, raws]
        if frame is not None:
            Y = np.repeat(Y, clip["frames"], axis=0)
        Y = Y[:clip["frames"]]
        if len(Y) < clip["frames"]:
            Y = np.concatenate([Y, np.repeat(Y[-1:], clip["frames"] - len(Y), axis=0)])
        for k, i in enumerate(raws):
            if "tongue" in dna.raw_names[i].lower():
                Y[:, k] = 0.0
        R = Y - np.clip(F @ P, 0.0, 1.0)
        if frame is not None:
            # A held face: the clip ramps in and blinks (mh_expressions.held_clip); the blink stays the curves'.
            ramp = 0.85 + 0.15 * np.clip(np.arange(clip["frames"]) / 6.0, 0.0, 1.0)
            R = (Y * ramp[:, None]) - np.clip(F @ P, 0.0, 1.0)
            R[:, sorted(blink)] = 0.0
        lost.append(float(np.sqrt(np.mean(R ** 2))))
        q = np.clip(np.round(R * RESIDUAL_SCALE), -127, 127).astype(np.int8)
        clips.append({"name": name, "frames": clip["frames"], "data": base64.b64encode(q.tobytes()).decode("ascii")})
    with open(args.rig_clips, "w", encoding="utf-8", newline="\n") as f:
        json.dump({"comment": "Per MetaHuman expression take (mh_clips.json by name): its controls minus what its ARKit curves give, "
                              "a signed byte per control (mh_rig.json order) per frame, /127 (tools/makehuman/mh_facerig.py).",
                   "controls": len(raws), "scale": RESIDUAL_SCALE, "clips": clips}, f)
    print(f"[mh_facerig] {len(clips)} takes: controls the ARKit curves lost, rms {np.mean(lost):.3f} (most {max(lost):.3f})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
