# Adds Mixamo clips that were prepared on another copy of the game to this one (docs/design/makehuman.md, "Animation
# clips"; sneed 2026-11-22). The punches (Lead Jab, Cross Punch, Hook Punch) and the downward blows at a body on the
# ground (Stabbing, Bayonet Stab, Sword And Shield Slash, Great Sword Slash, Stomping) went through
# tools/makehuman/mixamo_prep.py in a test copy (Rim3D-motion) and never reached the one game: the moves that use them
# had nothing to play. Their prepared FBX files (already on the shared rig) live in assets/raw/mixamo/extra/ (not in
# Git: Mixamo's files). This copies each into game/Saved/Mocap/Mixamo/ and lists it in that folder's mixamo.json, so
# `MakeHumanArt -Clips` (all of them, or -Only=<names>) imports it like any other clip.
#   python tools/makehuman/mixamo_extra.py            (from the repository root)
import json
import os
import shutil
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SRC = os.path.join(ROOT, "assets", "raw", "mixamo", "extra")
# Clips downloaded later (assets/raw/mixamo/new, raw Y Bot files) that the art step `mixamo-guard` put through
# mixamo_prep.py into this folder: listed the same way (its Rig.fbx is the skeleton, not a clip).
PREPARED = os.path.join(ROOT, "game", "Saved", "Mocap", "MixamoNew")
DST = os.path.join(ROOT, "game", "Saved", "Mocap", "Mixamo")
# Name (the FBX's file name) -> category, the folder under Animations/Mixamo/ the clip lands in.
CATEGORIES = {
    "LeadJab": "Fighting", "CrossPunch": "Fighting", "HookPunch": "Fighting",
    # sneed 2026-12-14: the Lead Jab with its feet planted (tools/makehuman/inplace_clip.py, art step mixamo-inplace).
    "LeadJabInPlace": "Fighting",
    "KnifeStabLow": "Fighting", "SpearStabLow": "Fighting", "OneHandHackLow": "Fighting",
    "TwoHandHackLow": "Fighting", "UnarmedStomp": "Fighting",
    # sneed 2026-11-23: a boxer's guard for blocking with bare fists (Mixamo "Center Block"), and "Body Block" spare.
    "BoxingGuard": "Fighting", "BodyBlock": "Fighting",
    # sneed 2026-11-28 (parkour): Mixamo "Climbing Up Wall", hand over hand up a face, the middle of a tall climb.
    "ClimbWall": "Traversal",
    # sneed 2026-11-29 (more moves): ladders, stairs, wall runs, hangs, slides; social, dances, catwalk; sick in bed.
    "AscendingStairs": "Traversal", "BracedHangDrop": "Traversal", "BracedHangShimmy": "Traversal",
    "BracedHangToCrouch": "Traversal", "BracedHang": "Traversal", "ChangeDirection": "Traversal",
    "ClimbingDownWall": "Traversal", "ClimbingDown": "Traversal", "ClimbingLadder": "Traversal",
    "ClimbingToTop": "Traversal", "DescendingStairs": "Traversal", "DescendingStairsB": "Traversal",
    "DiagonalWallRun": "Traversal", "DropToFreehang": "Traversal", "FreehangClimb": "Traversal",
    "FreehangDrop": "Traversal", "HangingIdle": "Traversal", "IdleToBracedHang": "Traversal",
    "JumpToHang": "Traversal", "LeftShimmy": "Traversal", "RightShimmy": "Traversal", "RunningSlide": "Traversal",
    "RunningUpStairs": "Traversal", "StartClimbingLadder": "Traversal", "WalkingUpTheStairs": "Traversal",
    "WallRun": "Traversal", "WallRunB": "Traversal",
    "AngryGesture": "Social", "Bashful": "Social", "Beckoning": "Social", "BlowAKiss": "Social", "Cheering": "Social",
    "CheeringWhileSitting": "Social", "Clapping": "Social", "Kiss": "Social", "KissB": "Social", "Laughing": "Social",
    "ShakingHands1": "Social", "ShakingHands2": "Social", "SittingClap": "Social", "SittingLaughing": "Social",
    "SittingTalking": "Social", "StandingArguing": "Social", "StandingArguingB": "Social", "Waving": "Social",
    "BellyDance": "Dance", "ChickenDance": "Dance", "HipHopDancing": "Dance", "JazzDancing": "Dance",
    "NorthernSoulDance": "Dance", "RumbaDancing": "Dance", "SalsaDancing": "Dance", "SambaDancing": "Dance",
    "SillyDancing": "Dance", "SwingDancing": "Dance", "TwistDance": "Dance", "CatwalkIdle": "Dance",
    "CatwalkIdleTwistL": "Dance", "CatwalkSequence01": "Dance", "CatwalkWalkForward": "Dance",
    "CatwalkWalkStop": "Dance", "CatwalkWalkTurn180Wide": "Dance",
    "LayingMildCough": "Sick", "LayingSeizure": "Sick", "LayingSevereCough": "Sick", "LayingVomiting": "Sick",
    "DrunkIdle": "Sick", "DrunkWalk": "Sick",
    "SwattingBugs": "Idle", "WipingSweat": "Idle", "Yawn": "Idle",
}


def main():
    manifest_path = os.path.join(DST, "mixamo.json")
    if not os.path.isfile(manifest_path):
        print(f"mixamo_extra: no {manifest_path} (run mixamo_prep.py first); nothing done")
        return 0
    sources = [d for d in (SRC, PREPARED) if os.path.isdir(d)]
    if not sources:
        print(f"mixamo_extra: no {SRC}; nothing to add")
        return 0
    with open(manifest_path, encoding="utf-8") as f:
        manifest = json.load(f)
    clips = manifest.setdefault("clips", [])
    by_name = {c.get("name"): c for c in clips}
    added = []
    files = [(src, f) for src in sources for f in sorted(os.listdir(src))]
    for src, file in files:
        name, ext = os.path.splitext(file)
        if ext.lower() != ".fbx" or name == "Rig":
            continue
        target = os.path.join(DST, file)
        shutil.copy2(os.path.join(src, file), target)
        entry = {"name": name, "category": CATEGORIES.get(name, "Other"), "fbx": target.replace("\\", "/")}
        if by_name.get(name) != entry:
            if name in by_name:
                by_name[name].update(entry)
            else:
                clips.append(entry)
            added.append(name)
    with open(manifest_path, "w", encoding="utf-8") as f:
        json.dump(manifest, f, indent=1)
    print(f"mixamo_extra: {len(added)} clip(s) listed: {', '.join(added) if added else 'none new'}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
