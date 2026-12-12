# Hand-keyed melee attacks (sneed 2026-12-08: "thrust attacks animations gifs are shown, do your best to make them fluid",
# a two-handed blunt lunge, a two-handed sharp lunge, one-handed blunt and sharp lunges, dual wielding with an alternating
# three-blow combo ending in a both-hands overhead slam and its own lunge, and the zeushammer's strong attack "slams the
# hammer in the ground stupidly ... the top of the hammer and not aiming forward or stepping forward").
#
# No free mocap has these moves (sneed's reference gifs are a paid pack), so they are posed here on the game's shared clip
# rig (game/Saved/Mocap/MixamoNew/Rig.blend, written by mixamo_prep.py), like sleep_poses.py, but animated: every clip is
# a list of keys on a few channels (the hips' path and lean, the chest's bend, each hand's grip point and the line its
# weapon points along, each foot's place on the ground), eased between keys by monotone cubic curves (no overshoot,
# flat where a value holds: a planted foot never slides), and solved every frame by two-bone IK (elbows and knees bend
# about their own hinges, aimed by pole directions), the hand turned so the game's blade frame (HoldDraw::BladeFrame: the
# index-to-pinky line leaned 15 degrees to the fingers) points the weapon where the key says. The hips' ground travel is
# the clip's root motion (the sim carries the body along it, body-motion.md), so a lunge really covers its ground.
#
# Each clip goes out as the armature alone, as mixamo_prep.py writes clips, to game/Saved/Mocap/Melee/<Name>.fbx and is
# listed (category Melee) in game/Saved/Mocap/Mixamo/mixamo.json, so `MakeHumanArt -Clips -Only=...` imports them as
# Mixamo/Melee/A_<Name> (art step melee-clips). --root <file.json> writes each clip's measured root path and blow time
# (what data/defs/MotionClips/MotionClips.json holds; the rig is the one -run=MotionClips measures, metresScale 1).
#   blender.exe -b -noaudio --python tools/makehuman/melee_clips.py -- game/Saved/Mocap/MixamoNew [--root out.json] [--only A,B]
import json
import math
import os
import sys

import bpy
from mathutils import Matrix, Quaternion, Vector

FPS = 30
RIG = "MixamoRig"
PRE = "mixamorig:"

# ---- Clip definitions --------------------------------------------------------------------------------------------
# Frame of a clip: x forward (where the body faces at the start), y to its right, z up, metres, the start's hips over
# the origin. Channels (each has its own keys, so arms and legs need not change together):
#   hips   (forward, right, height)      the pelvis
#   lean   (pitch fwd, yaw right, roll right) degrees, the pelvis's turn
#   chest  (bend fwd, twist right, side right) degrees, spread over the three spine bones above the hips
#   look   (forward, right, height)      where the eyes are on, from the hips' ground point
#   rh, lh (forward, right, height)      a hand's grip point, from the hips' ground point (moves with the body)
#   rw, lw (forward, right, up)          the line the weapon in that hand points along
#   rp, lp (forward, right, up)          the elbow's pole (which way it bends out)
#   re, le (forward, right, up)          optional: the way the weapon's edge faces (the blade frame's +Z, the way the
#                                        fingers point; an axe's bit, a sword's cutting edge). Without it the hand's roll
#                                        follows the forearm. A strong swing keys it along the swing so the edge leads
#                                        (sneed 2026-12-09: "axes use the side"). A two-handed clip's left hand uses re.
#   ew     0..1                          how much the edge keys turn the hand (0: the forearm's roll, as the stance idles
#                                        hold it, so a clip starts and ends on the idle's hand; 1 when unkeyed)
#   rf, lf (forward, right, height)      the ankle, in the clip's frame (fixed to the ground: a planted foot holds)
#   rt, lt degrees                       the foot's pitch: 0 flat, + heel up (toes stay down), - toes up
# A two-handed clip ("twoHand") puts the left hand on the haft below the right (Hold_TwoHandBlade: 9 cm apart).
# `hit` is the blow (seconds), `seconds` the length.


def K(t, **ch):
    return (t, ch)


# Stances the clips start and end in, measured from the stance idles each hold style plays (HoldStyles stance):
# GreatSwordIdle (two-handed), ProMeleeAxeStandingIdle (club, axe, dual wield), SwordAndShieldIdle (one-handed blades).
TWO_STANCE = dict(hips=(0.0, 0.0, 0.76), lean=(6, 0, 0), chest=(6, 0, 0), look=(4.0, 0.0, 1.3),
                  rh=(0.42, 0.0, 0.82), rw=(0.78, 0.03, 0.63), rp=(-0.2, 0.9, -0.4), lp=(-0.2, -0.9, -0.4),
                  rf=(-0.11, 0.19, 0.07), lf=(0.12, -0.17, 0.06), rt=0, lt=0)
CLUB_STANCE = dict(hips=(0.0, 0.0, 0.69), lean=(6, 0, 0), chest=(4, 0, 0), look=(4.0, 0.0, 1.3),
                   rh=(0.31, 0.34, 0.75), rw=(0.73, -0.14, 0.67), lh=(0.18, -0.38, 0.72), lw=(0.86, -0.4, 0.31),
                   rp=(-0.2, 0.9, -0.4), lp=(-0.2, -0.9, -0.4), rf=(-0.09, 0.32, 0.07), lf=(0.11, -0.33, 0.06), rt=0, lt=0)
BLADE_STANCE = dict(CLUB_STANCE, rh=(0.23, 0.33, 0.84), rw=(0.5, -0.2, 0.85), lh=(0.3, -0.25, 0.9), lw=(0.5, 0.0, 0.85),
                    rf=(-0.145, 0.37, 0.07), lf=(0.12, -0.34, 0.06))
DUAL_STANCE = dict(CLUB_STANCE, lh=(0.3, -0.33, 0.78), lw=(0.75, 0.12, 0.65))


def stance(base, **over):
    d = dict(base)
    d.update(over)
    return d


CLIPS = {}

# The two-handed blunt lunge (sneed's 2hcluntlunge.gif; every two-handed blunt weapon and polearm, not the spear): from
# the guard it sinks, the hammer swings up behind the head as the legs drive, a long leap with the knees tucked and the
# hammer cocked overhead, then over and down as it lands in a deep lunge, the head of the hammer meeting the ground a
# long step ahead; a beat down there, then it rises and draws the hammer back to the guard.
TWO = stance(TWO_STANCE, rh=(0.36, -0.02, 0.84))


def hammer_leap(hit_rh, hit_rw, hold_rh, hold_rw):
    """The two-handed leap (2hcluntlunge.gif, 2hsharplunge.gif): sink, swing up behind the head as the legs drive, a long
    leap with the knees tucked and the weapon cocked overhead, over and down as the lead foot lands in a deep lunge."""
    return [
        K(0.0, **TWO),
        K(0.20, hips=(0.06, 0.0, 0.60), lean=(20, 0, 0), chest=(12, 15, 0), rh=(0.15, 0.25, 0.72), rw=(-0.7, 0.3, 0.2),
          rf=(-0.11, 0.19, 0.07), lf=(0.12, -0.17, 0.06), rt=0, lt=0),
        K(0.34, hips=(0.30, 0.0, 0.84), lean=(2, 0, 0), chest=(-10, 6, 0), rh=(0.0, 0.08, 1.62), rw=(-0.8, 0.05, 0.6),
          rp=(0.1, 0.9, 0.4), lp=(0.1, -0.9, 0.4), rt=40, lt=25, look=(4.0, 0.0, 1.3)),
        K(0.42, rf=(0.12, 0.20, 0.28), rt=30, lf=(0.45, -0.16, 0.35), lt=10),
        K(0.56, hips=(1.20, 0.0, 1.18), lean=(8, 0, 0), chest=(-16, 0, 0), rh=(-0.05, 0.06, 1.95), rw=(-0.92, 0.0, 0.38),
          lf=(1.35, -0.15, 0.70), rf=(0.85, 0.20, 0.62), look=(3.5, 0.0, 1.0)),
        K(0.68, hips=(1.85, 0.0, 1.02), lean=(16, 0, 0), chest=(2, 0, 0), rh=(0.15, 0.04, 1.85), rw=(0.0, 0.0, 1.0),
          lf=(2.25, -0.16, 0.42), lt=0, rf=(1.35, 0.21, 0.50)),
        K(0.77, hips=(2.22, 0.0, 0.74), lean=(24, 0, 0), chest=(16, 0, 0), rh=(0.55, 0.0, 1.30), rw=(0.8, 0.0, 0.6),
          rp=(-0.3, 0.9, -0.3), lp=(-0.3, -0.9, -0.3), lf=(2.62, -0.17, 0.07), rf=(1.75, 0.22, 0.22), rt=35),
        K(0.86, hips=(2.34, 0.0, 0.56), lean=(34, 0, 0), chest=(30, 0, 0), rh=hit_rh, rw=hit_rw,
          rf=(1.86, 0.22, 0.07), rt=55, look=(1.5, 0.0, 0.0)),
        K(1.06, hips=(2.36, 0.0, 0.54), lean=(35, 0, 0), chest=(31, 0, 0), rh=hold_rh, rw=hold_rw),
        K(1.30, hips=(2.38, 0.0, 0.62), lean=(18, 0, 0), chest=(14, 0, 0), rh=(0.48, 0.03, 0.58), rw=(0.92, 0.05, 0.05),
          rf=(1.86, 0.22, 0.07), rt=20, look=(4.0, 0.0, 1.2)),
        K(1.48, rf=(2.12, 0.21, 0.13), rt=0),
        K(1.62, hips=(2.48, 0.0, 0.72), rf=(2.39, 0.19, 0.07)),
        K(1.9, **stance(TWO, hips=(2.50, 0.0, 0.76), lf=(2.62, -0.17, 0.06), rf=(2.39, 0.19, 0.07))),
    ]


CLIPS["LungeTwoHandBlunt"] = dict(twoHand=True, seconds=1.9, hit=0.86, keys=hammer_leap(
    (0.55, -0.03, 0.36), (0.93, 0.0, -0.37), (0.53, -0.03, 0.35), (0.94, 0.0, -0.34)))
# The two-handed sharp lunge (2hsharplunge.gif): the same leap; the blade ends low and pointing ahead, not in the ground.
CLIPS["LungeTwoHandSharp"] = dict(twoHand=True, seconds=1.9, hit=0.86, keys=hammer_leap(
    (0.56, -0.02, 0.42), (0.96, 0.0, -0.27), (0.54, -0.02, 0.41), (0.97, 0.0, -0.22)))

# The one-handed blunt lunge (club1hlunge.gif; maces, clubs, warhammers): sink with the club drawn back, leap with the
# free arm out ahead for balance and the club cocked high behind the head, then a big overhand blow down and forward
# as the lead foot lands, the free arm flung back; low a beat, then up into the guard.
CLIPS["LungeOneHandBlunt"] = dict(seconds=1.7, hit=0.78, keys=[
    K(0.0, **CLUB_STANCE),
    K(0.18, hips=(0.05, 0.0, 0.58), lean=(22, 0, 0), chest=(14, 20, 0), rh=(-0.05, 0.40, 0.70), rw=(-0.6, 0.3, 0.5),
      lh=(0.35, -0.25, 0.85), lw=(0.8, 0.2, 0.4), rf=(-0.09, 0.32, 0.07), lf=(0.11, -0.33, 0.06), rt=0, lt=0),
    K(0.32, hips=(0.28, 0.0, 0.82), lean=(10, 0, 0), chest=(0, 25, 0), rh=(-0.15, 0.35, 1.25), rw=(-0.5, 0.2, 0.85),
      lh=(0.45, -0.25, 1.0), rt=40, lt=25),
    K(0.40, rf=(0.12, 0.30, 0.28), rt=30, lf=(0.45, -0.30, 0.35), lt=10),
    K(0.52, hips=(1.0, 0.0, 1.05), lean=(12, 0, 0), chest=(-8, 25, 0), rh=(-0.10, 0.30, 1.55), rw=(-0.3, 0.1, 0.95),
      rp=(-0.4, 0.9, 0.2), lh=(0.50, -0.30, 1.10), lf=(1.15, -0.28, 0.58), rf=(0.70, 0.30, 0.55)),
    K(0.66, hips=(1.55, 0.0, 0.92), lean=(22, 0, 0), chest=(12, 0, 0), rh=(0.40, 0.25, 1.40), rw=(0.5, 0.0, 0.86),
      lh=(0.20, -0.40, 0.95), lw=(0.2, -0.3, 0.8), lf=(1.95, -0.28, 0.35), lt=0, rf=(1.25, 0.30, 0.45)),
    K(0.72, hips=(1.82, 0.0, 0.72), lf=(2.15, -0.30, 0.07)),
    K(0.78, hips=(1.95, 0.0, 0.58), lean=(30, 0, 0), chest=(22, -15, 0), rh=(0.62, 0.12, 0.80), rw=(0.6, -0.1, -0.8),
      rp=(-0.2, 0.9, -0.4), lh=(-0.05, -0.42, 0.80), lw=(-0.5, -0.3, 0.5), rf=(1.45, 0.30, 0.07), rt=50, look=(1.6, 0.0, 0.0)),
    K(0.98, hips=(1.98, 0.0, 0.55), rh=(0.58, 0.10, 0.62), rw=(0.55, -0.15, -0.82)),
    K(1.20, hips=(2.0, 0.0, 0.62), lean=(14, 0, 0), chest=(8, 0, 0), rh=(0.45, 0.30, 0.62), rw=(0.8, -0.1, 0.4),
      lh=(0.15, -0.38, 0.72), lw=(0.86, -0.4, 0.31), rt=20, look=(4.0, 0.0, 1.3)),
    K(1.34, rf=(1.72, 0.31, 0.13), rt=0),
    K(1.46, rf=(1.95, 0.32, 0.07), hips=(2.03, 0.0, 0.67)),
    K(1.7, **stance(CLUB_STANCE, hips=(2.04, 0.0, 0.69), lf=(2.15, -0.30, 0.06), rf=(1.95, 0.32, 0.07))),
])

# The one-handed sharp lunge (sharp1hlunge.gif; swords, knives, axes): the blade swept back low as it sinks, a long low
# leap with the sword arm behind, then the arm whips through to full stretch, the blade level and pointing ahead as the
# lead foot lands, the free arm thrown back.
CLIPS["LungeOneHandSharp"] = dict(seconds=1.5, hit=0.68, keys=[
    K(0.0, **BLADE_STANCE),
    K(0.16, hips=(0.05, 0.0, 0.58), lean=(20, 0, 0), chest=(10, 25, 0), rh=(-0.10, 0.42, 0.80), rw=(-0.7, 0.4, 0.3),
      lh=(0.40, -0.25, 0.90), lw=(0.6, 0.0, 0.5), rf=(-0.145, 0.37, 0.07), lf=(0.12, -0.34, 0.06), rt=0, lt=0),
    K(0.30, hips=(0.28, 0.0, 0.80), lean=(15, 0, 0), chest=(4, 30, 0), rh=(-0.25, 0.45, 1.05), rw=(-0.6, 0.2, 0.6),
      rt=40, lt=25),
    K(0.38, rf=(0.12, 0.36, 0.28), rt=30, lf=(0.45, -0.32, 0.32), lt=10),
    K(0.48, hips=(0.95, 0.0, 1.0), lean=(18, 0, 0), chest=(0, 20, 0), rh=(-0.20, 0.50, 1.10), rw=(-0.6, -0.1, 0.5),
      lf=(1.05, -0.32, 0.55), rf=(0.65, 0.36, 0.52)),
    K(0.60, hips=(1.50, 0.0, 0.90), lean=(22, 0, 0), chest=(8, -10, 0), rh=(0.50, 0.25, 1.05), rw=(0.5, -0.85, 0.15),
      lf=(1.80, -0.34, 0.25), lt=0, rf=(1.15, 0.37, 0.40)),
    K(0.64, lf=(1.95, -0.34, 0.07)),
    K(0.68, hips=(1.75, 0.0, 0.74), lean=(26, 0, 0), chest=(14, -20, 0), rh=(0.62, 0.05, 0.92), rw=(0.8, -0.58, -0.1),
      lh=(-0.15, -0.40, 0.95), lw=(-0.6, -0.3, 0.4), rf=(1.25, 0.37, 0.30), rt=30, look=(3.0, 0.0, 0.8)),
    K(0.78, hips=(1.80, 0.0, 0.62), rf=(1.38, 0.37, 0.07), rt=40),
    K(0.95, hips=(1.82, 0.0, 0.60), rh=(0.58, 0.05, 0.80), rw=(0.75, -0.6, -0.25)),
    K(1.15, hips=(1.83, 0.0, 0.66), lean=(8, 0, 0), chest=(4, 0, 0), rh=(0.35, 0.30, 0.84), rw=(0.6, -0.2, 0.75),
      lh=(0.3, -0.25, 0.9), lw=(0.5, 0.0, 0.85), rt=15, look=(4.0, 0.0, 1.3)),
    K(1.25, rf=(1.55, 0.36, 0.12), rt=0),
    K(1.35, rf=(1.685, 0.37, 0.07)),
    K(1.5, **stance(BLADE_STANCE, hips=(1.83, 0.0, 0.69), lf=(1.95, -0.34, 0.06), rf=(1.685, 0.37, 0.07))),
])

# The dual-wield lunge (dualwieldlunge1.gif; any two one-handed melee weapons): sink with both weapons low, spring up
# with both raised overhead, then both come down together into the ground ahead as it lands in a squat.
CLIPS["LungeDualWield"] = dict(seconds=1.7, hit=0.80, keys=[
    K(0.0, **DUAL_STANCE),
    K(0.18, hips=(0.05, 0.0, 0.56), lean=(22, 0, 0), chest=(10, 0, 0), rh=(0.30, 0.30, 0.62), rw=(0.7, 0.1, -0.2),
      lh=(0.30, -0.30, 0.62), lw=(0.7, -0.1, -0.2), rf=(-0.09, 0.32, 0.07), lf=(0.11, -0.33, 0.06), rt=0, lt=0),
    K(0.34, hips=(0.28, 0.0, 0.82), lean=(5, 0, 0), chest=(-8, 0, 0), rh=(0.05, 0.25, 1.58), rw=(-0.6, 0.2, 0.75),
      lh=(0.05, -0.25, 1.58), lw=(-0.6, -0.2, 0.75), rp=(0.0, 0.9, 0.3), lp=(0.0, -0.9, 0.3), rt=40, lt=40),
    K(0.42, rf=(0.25, 0.32, 0.30), rt=25, lf=(0.40, -0.32, 0.32), lt=20),
    K(0.56, hips=(1.0, 0.0, 1.15), lean=(5, 0, 0), chest=(-12, 0, 0), rh=(0.0, 0.22, 1.86), rw=(-0.7, 0.15, 0.6),
      lh=(0.0, -0.22, 1.86), lw=(-0.7, -0.15, 0.6), lf=(1.10, -0.30, 0.66), rf=(0.85, 0.32, 0.62), lt=0, rt=0),
    K(0.70, hips=(1.55, 0.0, 0.95), lean=(12, 0, 0), chest=(0, 0, 0), rh=(0.2, 0.25, 1.75), rw=(0.1, 0.1, 1.0),
      lh=(0.2, -0.25, 1.75), lw=(0.1, -0.1, 1.0), lf=(1.80, -0.32, 0.30), rf=(1.55, 0.34, 0.30)),
    K(0.76, hips=(1.70, 0.0, 0.66), lf=(1.85, -0.33, 0.07), rf=(1.65, 0.34, 0.07), rp=(-0.3, 0.9, -0.3), lp=(-0.3, -0.9, -0.3)),
    K(0.80, hips=(1.74, 0.0, 0.48), lean=(35, 0, 0), chest=(25, 0, 0), rh=(0.50, 0.18, 0.33), rw=(0.9, 0.05, -0.42),
      lh=(0.50, -0.18, 0.33), lw=(0.9, -0.05, -0.42), look=(1.2, 0.0, 0.0)),
    K(1.0, hips=(1.75, 0.0, 0.45), rh=(0.48, 0.18, 0.31), lh=(0.48, -0.18, 0.31)),
    K(1.3, hips=(1.75, 0.0, 0.60), lean=(15, 0, 0), chest=(8, 0, 0), rh=(0.40, 0.30, 0.62), rw=(0.8, 0.0, 0.3),
      lh=(0.40, -0.30, 0.62), lw=(0.8, 0.0, 0.3), look=(4.0, 0.0, 1.3)),
    K(1.7, **stance(DUAL_STANCE, hips=(1.74, 0.0, 0.69), lf=(1.85, -0.33, 0.06), rf=(1.65, 0.34, 0.07))),
])

# Dual wielding's quick combo (sneed: "a good three combo attack like the one hand but it alternates hands and the 3rd
# one swipes with both over head down at the same time"). Each blow steps in and ends where the next begins, so the
# string flows; the third ends in the guard.
CLIPS["DualCombo1"] = dict(seconds=1.0, hit=0.42, keys=[
    K(0.0, **DUAL_STANCE),
    K(0.18, lf=(0.25, -0.33, 0.12)),
    K(0.20, hips=(0.02, 0.0, 0.66), lean=(6, 0, 0), chest=(4, 30, 0), rh=(0.05, 0.45, 1.30), rw=(-0.3, 0.5, 0.8),
      lh=(0.35, -0.25, 0.85), lw=(0.7, 0.2, 0.6), rp=(-0.3, 0.9, 0.2)),
    K(0.34, lf=(0.46, -0.33, 0.06)),
    K(0.42, hips=(0.28, 0.0, 0.62), lean=(14, 0, 0), chest=(10, -25, 0), rh=(0.55, -0.08, 0.88), rw=(0.2, -0.9, -0.4),
      rp=(-0.2, 0.9, -0.4), lh=(0.25, -0.40, 0.85), lw=(0.7, 0.2, 0.5), rf=(-0.09, 0.32, 0.07), rt=25),
    K(0.55, rf=(0.06, 0.32, 0.11), rt=0),
    K(0.62, hips=(0.32, 0.0, 0.63), chest=(8, -35, 0), rh=(0.40, -0.20, 0.78), rw=(-0.3, -0.8, -0.5),
      lh=(0.05, -0.50, 1.20), lw=(-0.3, -0.5, 0.8), lp=(-0.3, -0.9, 0.2)),
    K(0.68, rf=(0.26, 0.32, 0.07)),
    K(1.0, hips=(0.35, 0.0, 0.65), lean=(8, 0, 0), chest=(6, -30, 0), rh=(0.30, 0.05, 0.85), rw=(0.6, -0.3, 0.6),
      lh=(0.05, -0.50, 1.20), lw=(-0.3, -0.5, 0.8)),
])
CLIPS["DualCombo2"] = dict(seconds=0.95, hit=0.38, keys=[
    K(0.0, hips=(0.0, 0.0, 0.65), lean=(8, 0, 0), chest=(6, -30, 0), look=(4.0, 0.0, 1.3), rh=(0.30, 0.05, 0.85),
      rw=(0.6, -0.3, 0.6), lh=(0.05, -0.50, 1.20), lw=(-0.3, -0.5, 0.8), rp=(-0.2, 0.9, -0.4), lp=(-0.3, -0.9, 0.2),
      lf=(0.11, -0.33, 0.06), rf=(-0.09, 0.32, 0.07), lt=0, rt=0),
    K(0.14, chest=(6, -38, 0), lh=(0.0, -0.52, 1.32), lw=(-0.4, -0.5, 0.75), rh=(0.35, 0.25, 0.85), rw=(0.7, 0.0, 0.6),
      lf=(0.22, -0.33, 0.12)),
    K(0.30, lf=(0.41, -0.33, 0.06)),
    K(0.38, hips=(0.26, 0.0, 0.62), lean=(14, 0, 0), chest=(10, 25, 0), lh=(0.55, 0.08, 0.88), lw=(0.2, 0.9, -0.4),
      lp=(-0.2, -0.9, -0.4), rh=(0.25, 0.40, 0.85), rw=(0.7, -0.2, 0.5), rf=(-0.09, 0.32, 0.07), rt=25),
    K(0.50, rf=(0.06, 0.32, 0.11), rt=0),
    K(0.58, chest=(8, 32, 0), lh=(0.40, 0.20, 0.78), lw=(-0.3, 0.8, -0.5)),
    K(0.64, rf=(0.21, 0.32, 0.07)),
    K(0.95, hips=(0.30, 0.0, 0.64), lean=(4, 0, 0), chest=(0, 5, 0), rh=(0.25, 0.28, 1.05), rw=(0.4, 0.1, 0.9),
      lh=(0.25, -0.28, 1.05), lw=(0.4, -0.1, 0.9), lp=(-0.2, -0.9, -0.4)),
])
CLIPS["DualCombo3"] = dict(seconds=1.25, hit=0.55, keys=[
    K(0.0, hips=(0.0, 0.0, 0.64), lean=(4, 0, 0), chest=(0, 5, 0), look=(4.0, 0.0, 1.3), rh=(0.25, 0.28, 1.05),
      rw=(0.4, 0.1, 0.9), lh=(0.25, -0.28, 1.05), lw=(0.4, -0.1, 0.9), rp=(-0.2, 0.9, -0.4), lp=(-0.2, -0.9, -0.4),
      lf=(0.11, -0.33, 0.06), rf=(-0.09, 0.32, 0.07), lt=0, rt=0),
    K(0.25, lf=(0.30, -0.33, 0.12)),
    K(0.28, hips=(0.05, 0.0, 0.72), lean=(-4, 0, 0), chest=(-12, 0, 0), rh=(-0.02, 0.24, 1.58), rw=(-0.75, 0.15, 0.6),
      lh=(-0.02, -0.24, 1.58), lw=(-0.75, -0.15, 0.6), rp=(0.0, 0.9, 0.3), lp=(0.0, -0.9, 0.3)),
    K(0.45, lf=(0.56, -0.33, 0.06)),
    K(0.55, hips=(0.40, 0.0, 0.52), lean=(30, 0, 0), chest=(22, 0, 0), rh=(0.50, 0.18, 0.55), rw=(0.9, 0.05, -0.42),
      lh=(0.50, -0.18, 0.55), lw=(0.9, -0.05, -0.42), rp=(-0.3, 0.9, -0.3), lp=(-0.3, -0.9, -0.3), rt=30,
      look=(1.4, 0.0, 0.0)),
    K(0.75, hips=(0.43, 0.0, 0.50), rh=(0.48, 0.18, 0.50), lh=(0.48, -0.18, 0.50)),
    K(0.9, rf=(-0.09, 0.32, 0.07), rt=10),
    K(0.95, hips=(0.44, 0.0, 0.60), lean=(12, 0, 0), chest=(6, 0, 0), rh=(0.40, 0.32, 0.70), rw=(0.75, -0.1, 0.6),
      lh=(0.35, -0.33, 0.75), lw=(0.75, 0.12, 0.65), look=(4.0, 0.0, 1.3), rf=(0.15, 0.32, 0.11), rt=0),
    K(1.05, rf=(0.36, 0.32, 0.07)),
    K(1.25, **stance(DUAL_STANCE, hips=(0.45, 0.0, 0.69), lf=(0.56, -0.33, 0.06), rf=(0.36, 0.32, 0.07))),
])

# The zeushammer's strong attack (sneed 2026-12-08: it "slams the hammer in the ground stupidly and jankily doing the
# top of the hammer and not aiming forward or stepping forward"): a sledgehammer blow. The hammer comes up over the
# right shoulder and high behind the head as the weight rocks back, the lead foot steps a long stride in, and the
# hammer goes over the top in one vertical arc and down far ahead, the hands at the knees and the haft sloping down
# so the head's face meets the ground flat; a beat, then the hammer is drawn back up and the rear foot steps in.
CLIPS["HammerSledgeSlam"] = dict(twoHand=True, seconds=2.0, hit=1.0, keys=[
    K(0.0, **TWO),
    K(0.30, hips=(-0.05, 0.0, 0.74), lean=(0, 0, 0), chest=(-6, 35, 0), rh=(0.0, 0.25, 1.35), rw=(-0.5, 0.3, 0.8),
      rp=(-0.1, 0.9, 0.2), lp=(0.0, -0.9, 0.0), rf=(-0.11, 0.19, 0.07), lf=(0.12, -0.17, 0.06), rt=0, lt=0),
    K(0.45, lf=(0.35, -0.17, 0.14), lt=0),
    K(0.55, hips=(0.10, 0.0, 0.80), chest=(-14, 10, 0), rh=(0.05, 0.10, 1.72), rw=(-0.85, 0.05, 0.5),
      rp=(0.1, 0.9, 0.4), lp=(0.1, -0.9, 0.4), look=(4.0, 0.0, 1.2)),
    K(0.70, lf=(0.62, -0.17, 0.06)),
    K(0.80, hips=(0.30, 0.0, 0.70), lean=(15, 0, 0), chest=(10, 0, 0), rh=(0.40, 0.03, 1.55), rw=(0.4, 0.0, 0.92),
      rp=(-0.3, 0.9, -0.2), lp=(-0.3, -0.9, -0.2), rt=15),
    K(0.92, rh=(0.62, 0.0, 1.0), rw=(0.95, 0.0, 0.15)),
    K(1.0, hips=(0.40, 0.0, 0.56), lean=(34, 0, 0), chest=(30, 0, 0), rh=(0.55, -0.03, 0.36), rw=(0.93, 0.0, -0.37),
      rt=45, look=(1.8, 0.0, 0.0)),
    K(1.25, hips=(0.42, 0.0, 0.54), lean=(35, 0, 0), chest=(31, 0, 0), rh=(0.53, -0.03, 0.35), rw=(0.94, 0.0, -0.34)),
    K(1.55, hips=(0.45, 0.0, 0.66), lean=(16, 0, 0), chest=(12, 0, 0), rh=(0.48, 0.03, 0.58), rw=(0.9, 0.05, 0.1),
      rf=(-0.11, 0.19, 0.07), rt=10, look=(4.0, 0.0, 1.3)),
    K(1.62, rf=(0.15, 0.20, 0.13), rt=0),
    K(1.76, rf=(0.39, 0.19, 0.07)),
    K(2.0, **stance(TWO, hips=(0.50, 0.0, 0.76), lf=(0.62, -0.17, 0.06), rf=(0.39, 0.19, 0.07))),
])


# ---- Strong attacks (sneed 2026-12-09) ---------------------------------------------------------------------------------
# "its just like a quick attack but slower, stronger with a diagonal swipe that feels stronger - so for all cases theres a
# delayed wind up as they pull back (.3-.4 sec approx) then a strong fast swipe and two steps forward while they swipe.
# dual wield strong attack should be both arms go wide and they bring them with the weapons facing outwards like a clap.
# also ensure for other two hand strong weapons the sharp / weapon face faces the direction of swing". No hold in the air
# (the movesets are noCharge): the pull back takes 0.35 s, the swipe 0.15 s to the blow, and the feet take two steps
# through it (the lead foot a long step as the swipe starts, the rear foot passing through as it lands, ending with the
# lead foot stepping back in front for the guard). Played at their own pace (the movesets' heavyPace 1). The edge keys
# (re, le) turn each weapon so its edge leads the swing.

# One-handed weapons: from the sword guard, the blade drawn back high over the right shoulder, the weight rocking back,
# then a big diagonal from high right to low left across the body.
CLIPS["HeavyOneHand"] = dict(seconds=1.3, hit=0.50, keys=[
    K(0.0, **BLADE_STANCE, ew=0),
    K(0.14, ew=1, hips=(-0.05, 0.0, 0.66), lean=(2, 0, 0), chest=(-2, 28, 0), rh=(0.05, 0.45, 1.15), rw=(-0.3, 0.45, 0.85),
      re=(0.3, -0.3, 0.9), lh=(0.32, -0.22, 0.95), lw=(0.6, 0.1, 0.6)),
    K(0.18, lf=(0.12, -0.34, 0.06), lt=0),
    K(0.26, lt=15),
    K(0.35, hips=(0.02, 0.0, 0.64), lean=(4, 0, 0), chest=(-6, 45, 0), rh=(-0.04, 0.40, 1.34), rw=(-0.55, 0.35, 0.75),
      re=(0.45, -0.1, 0.85), rp=(-0.1, 0.9, 0.3), lh=(0.34, -0.18, 1.0), lw=(0.7, 0.2, 0.5), lf=(0.36, -0.34, 0.16),
      look=(4.0, 0.0, 1.3)),
    K(0.38, rf=(-0.145, 0.37, 0.07), rt=10),
    K(0.42, hips=(0.36, 0.0, 0.63), lean=(14, 0, 0), chest=(4, 15, 0), rh=(0.28, 0.42, 1.32), rw=(0.55, 0.35, 0.75),
      re=(0.4, -0.55, -0.7), lf=(0.50, -0.34, 0.06), lt=0, rt=35),
    K(0.50, hips=(0.62, 0.0, 0.62), lean=(16, 0, 0), chest=(8, -30, 0), rh=(0.48, -0.02, 0.88), rw=(0.75, -0.6, -0.25),
      re=(0.05, -0.75, -0.65), rp=(-0.2, 0.9, -0.4), lh=(0.05, -0.42, 0.85), lw=(-0.4, -0.4, 0.5),
      rf=(0.40, 0.37, 0.24), look=(2.5, -0.2, 0.6)),
    K(0.56, rf=(0.935, 0.37, 0.07), rt=0, hips=(0.78, 0.0, 0.59)),
    K(0.64, hips=(0.86, 0.0, 0.63), lean=(14, 0, 0), chest=(10, -45, 0), rh=(0.30, -0.24, 0.70), rw=(0.1, -0.85, -0.5),
      re=(-0.35, -0.3, -0.85)),
    K(0.80, hips=(0.94, 0.0, 0.63), lean=(10, 0, 0), chest=(6, -20, 0), rh=(0.35, 0.10, 0.75), rw=(0.6, -0.3, 0.5),
      re=(0.3, 0.4, -0.85), ew=0.6, lf=(0.50, -0.34, 0.06), lt=20, look=(4.0, 0.0, 1.3)),
    K(0.90, lf=(0.85, -0.34, 0.14), lt=0),
    K(1.0, lf=(1.20, -0.34, 0.06), hips=(1.06, 0.0, 0.67)),
    K(1.3, **stance(BLADE_STANCE, hips=(1.08, 0.0, 0.69), lf=(1.20, -0.34, 0.06), rf=(0.935, 0.37, 0.07),
                    re=(0.4, 0.2, -0.9), ew=0)),
])

# Dual wielding: both arms swing out wide and back, the weapons pointing out to the sides, then both come in together
# in front like a clap, the weapons still facing outwards, their edges leading in.
CLIPS["HeavyDual"] = dict(seconds=1.3, hit=0.50, keys=[
    K(0.0, **DUAL_STANCE, ew=0),
    K(0.14, ew=1, hips=(-0.04, 0.0, 0.67), lean=(0, 0, 0), chest=(-6, 0, 0), rh=(0.05, 0.52, 1.0), rw=(0.0, 0.9, 0.4),
      lh=(0.05, -0.52, 1.0), lw=(0.0, -0.9, 0.4), re=(0.9, 0.0, 0.3), le=(0.9, 0.0, 0.3),
      rp=(-0.6, 0.6, -0.4), lp=(-0.6, -0.6, -0.4)),
    K(0.18, lf=(0.11, -0.33, 0.06), lt=0),
    K(0.26, lt=15),
    K(0.35, hips=(0.02, 0.0, 0.66), lean=(-2, 0, 0), chest=(-12, 0, 0), rh=(-0.10, 0.60, 1.12), rw=(-0.35, 0.85, 0.35),
      lh=(-0.10, -0.60, 1.12), lw=(-0.35, -0.85, 0.35), re=(0.9, 0.2, 0.3), le=(0.9, -0.2, 0.3),
      lf=(0.34, -0.33, 0.16), look=(4.0, 0.0, 1.3)),
    K(0.38, rf=(-0.09, 0.32, 0.07), rt=10),
    K(0.43, hips=(0.36, 0.0, 0.64), lean=(10, 0, 0), chest=(0, 0, 0), rh=(0.35, 0.52, 1.10), rw=(0.45, 0.85, 0.25),
      lh=(0.35, -0.52, 1.10), lw=(0.45, -0.85, 0.25), re=(0.75, -0.6, 0.0), le=(0.75, 0.6, 0.0),
      lf=(0.55, -0.33, 0.06), lt=0, rt=35),
    K(0.50, hips=(0.62, 0.0, 0.61), lean=(12, 0, 0), chest=(8, 0, 0), rh=(0.56, 0.11, 1.0), rw=(0.55, 0.8, 0.15),
      lh=(0.56, -0.11, 1.0), lw=(0.55, -0.8, 0.15), re=(0.6, -0.8, 0.0), le=(0.6, 0.8, 0.0),
      rp=(-0.3, 0.9, -0.4), lp=(-0.3, -0.9, -0.4), rf=(0.40, 0.32, 0.24), look=(2.5, 0.0, 0.8)),
    K(0.56, rf=(0.95, 0.32, 0.07), rt=0, hips=(0.80, 0.0, 0.61)),
    K(0.64, hips=(0.88, 0.0, 0.63), lean=(12, 0, 0), chest=(8, 0, 0), rh=(0.52, 0.05, 0.90), rw=(0.45, 0.85, 0.0),
      lh=(0.52, -0.05, 0.90), lw=(0.45, -0.85, 0.0), re=(0.5, -0.8, -0.2), le=(0.5, 0.8, -0.2)),
    K(0.80, hips=(0.94, 0.0, 0.64), lean=(10, 0, 0), chest=(6, 0, 0), rh=(0.40, 0.30, 0.72), rw=(0.75, -0.1, 0.6),
      lh=(0.35, -0.33, 0.75), lw=(0.75, 0.12, 0.65), re=(0.3, 0.3, -0.9), le=(0.3, -0.3, -0.9), ew=0.6,
      lf=(0.55, -0.33, 0.06), lt=20, look=(4.0, 0.0, 1.3)),
    K(0.90, lf=(0.85, -0.33, 0.14), lt=0),
    K(1.0, lf=(1.15, -0.33, 0.06), hips=(1.02, 0.0, 0.68)),
    K(1.3, **stance(DUAL_STANCE, hips=(1.04, 0.0, 0.69), lf=(1.15, -0.33, 0.06), rf=(0.95, 0.32, 0.07), ew=0)),
])

# Two-handed swords and axes (not the hammer, which keeps its sledge slam): the weapon drawn back over the right
# shoulder, then a big diagonal from high right to low left, the edge (an axe's bit) leading all the way.
CLIPS["HeavyTwoHand"] = dict(twoHand=True, seconds=1.35, hit=0.50, keys=[
    K(0.0, **TWO, re=(0.6, 0.0, -0.8), ew=0),
    K(0.14, ew=1, hips=(-0.05, 0.0, 0.73), lean=(2, 0, 0), chest=(-4, 30, 0), rh=(0.12, 0.30, 1.22), rw=(-0.2, 0.5, 0.85),
      re=(0.3, -0.2, 0.9), rp=(-0.1, 0.9, 0.1), lp=(-0.3, -0.9, -0.1)),
    K(0.18, lf=(0.12, -0.17, 0.06), lt=0),
    K(0.26, lt=15),
    K(0.35, hips=(0.0, 0.0, 0.72), lean=(4, 0, 0), chest=(-8, 42, 0), rh=(-0.02, 0.30, 1.48), rw=(-0.55, 0.45, 0.70),
      re=(0.45, -0.1, 0.85), rp=(0.0, 0.9, 0.3), lp=(-0.1, -0.9, 0.2), lf=(0.36, -0.17, 0.16), look=(4.0, 0.0, 1.3)),
    K(0.38, rf=(-0.11, 0.19, 0.07), rt=10),
    K(0.42, hips=(0.36, 0.0, 0.70), lean=(14, 0, 0), chest=(2, 15, 0), rh=(0.25, 0.30, 1.42), rw=(0.45, 0.35, 0.82),
      re=(0.4, -0.5, -0.75), lf=(0.55, -0.17, 0.06), lt=0, rt=35),
    K(0.50, hips=(0.62, 0.0, 0.66), lean=(16, 0, 0), chest=(10, -30, 0), rh=(0.52, 0.0, 0.97), rw=(0.80, -0.5, -0.30),
      re=(0.1, -0.7, -0.7), rp=(-0.2, 0.9, -0.4), lp=(-0.2, -0.9, -0.4), rf=(0.40, 0.19, 0.24), look=(2.5, -0.2, 0.6)),
    K(0.56, rf=(0.85, 0.19, 0.07), rt=0, hips=(0.78, 0.0, 0.65)),
    K(0.66, hips=(0.86, 0.0, 0.67), lean=(14, 0, 0), chest=(12, -45, 0), rh=(0.34, -0.30, 0.66), rw=(0.15, -0.80, -0.58),
      re=(-0.4, -0.2, -0.9)),
    K(0.84, hips=(0.92, 0.0, 0.70), lean=(10, 0, 0), chest=(8, -15, 0), rh=(0.40, 0.0, 0.80), rw=(0.75, 0.0, 0.5),
      re=(0.5, 0.0, -0.85), ew=0.6, lf=(0.55, -0.17, 0.06), lt=20, look=(4.0, 0.0, 1.3)),
    K(0.94, lf=(0.80, -0.17, 0.14), lt=0),
    K(1.04, lf=(1.08, -0.17, 0.06), hips=(0.95, 0.0, 0.75)),
    K(1.35, **stance(TWO, hips=(0.96, 0.0, 0.76), lf=(1.08, -0.17, 0.06), rf=(0.85, 0.19, 0.07), re=(0.6, 0.0, -0.8), ew=0)),
])


def mirror_keys(keys):
    """Left and right swapped (a blow with the other hand): every right component negated, the channels' sides swapped."""
    swap = {"rh": "lh", "lh": "rh", "rw": "lw", "lw": "rw", "rp": "lp", "lp": "rp", "rf": "lf", "lf": "rf", "rt": "lt", "lt": "rt",
            "re": "le", "le": "re"}
    out = []
    for t, ch in keys:
        m = {}
        for k, v in ch.items():
            name = swap.get(k, k)
            if isinstance(v, (int, float)):
                m[name] = v
            elif k in ("lean", "chest"):
                m[name] = (v[0], -v[1], -v[2])
            else:
                m[name] = (v[0], -v[1], v[2])
        out.append((t, m))
    return out


# ---- Interpolation ---------------------------------------------------------------------------------------------------

def monotone(ts, vs):
    """Fritsch-Carlson monotone cubic through (ts, vs): returns f(t). Flat where neighbours are equal, no overshoot."""
    n = len(ts)
    if n == 1:
        return lambda t: vs[0]
    d = [(vs[i + 1] - vs[i]) / (ts[i + 1] - ts[i]) for i in range(n - 1)]
    m = [0.0] * n
    m[0], m[-1] = d[0], d[-1]
    for i in range(1, n - 1):
        m[i] = 0.0 if d[i - 1] * d[i] <= 0 else (d[i - 1] + d[i]) / 2
    for i in range(n - 1):
        if d[i] == 0:
            m[i] = m[i + 1] = 0.0
            continue
        a, b = m[i] / d[i], m[i + 1] / d[i]
        s = a * a + b * b
        if s > 9:
            tau = 3 / math.sqrt(s)
            m[i], m[i + 1] = tau * a * d[i], tau * b * d[i]
    # ends ease in and out (a clip starts and ends at rest)
    m[0] = m[-1] = 0.0

    def f(t):
        if t <= ts[0]:
            return vs[0]
        if t >= ts[-1]:
            return vs[-1]
        i = max(k for k in range(n - 1) if ts[k] <= t)
        h = ts[i + 1] - ts[i]
        u = (t - ts[i]) / h
        h00, h10, h01, h11 = 2 * u ** 3 - 3 * u ** 2 + 1, u ** 3 - 2 * u ** 2 + u, -2 * u ** 3 + 3 * u ** 2, u ** 3 - u ** 2
        return h00 * vs[i] + h10 * h * m[i] + h01 * vs[i + 1] + h11 * h * m[i + 1]
    return f


def channels(keys, seconds):
    names = sorted({k for _, ch in keys for k in ch})
    out = {}
    for name in names:
        pts = [(t, ch[name]) for t, ch in keys if name in ch]
        if pts[-1][0] < seconds:
            pts.append((seconds, pts[-1][1]))
        if pts[0][0] > 0:
            pts.insert(0, (0.0, pts[0][1]))
        ts = [p[0] for p in pts]
        if isinstance(pts[0][1], (int, float)):
            out[name] = (lambda f: (lambda t: f(t)))(monotone(ts, [float(p[1]) for p in pts]))
        else:
            fs = [monotone(ts, [float(p[1][i]) for p in pts]) for i in range(3)]
            out[name] = (lambda fs: (lambda t: Vector((fs[0](t), fs[1](t), fs[2](t)))))(fs)
    return out


# ---- Arms clear of the body (sneed 2026-12-10: "make it so the body never clips the body"; the game's own fix is
# colony::arm::clearArmOfBody, docs/design/weapon-hold.md "Arms clear of the body") -------------------------------------
# The same tubes and thicknesses as the game's (shares of the shoulder width and of the bones' lengths), so a clip made
# here is clean before it ever reaches the game: each arm's elbow is swung round the shoulder-grip line to the least
# swing that keeps the arm out of the chest, neck and skull. An arm that is already clear keeps its keyed pole exactly.
BODY_CHEST_R, BODY_CHEST_SPLIT, BODY_NECK_R, BODY_HEAD_R, BODY_HEAD_UP = 0.27, 0.08, 0.15, 0.27, 0.30
ARM_UPPER_THICK, ARM_LOWER_THICK, ARM_HAND_FREE, ARM_SHOULDER_FREE, ARM_SKIN = 0.16, 0.14, 0.3, 0.2, 0.01
BODY_DEADBAND, BODY_HAND_BALL = 0.015, 0.15


def seg_dist(p0, p1, q0, q1):
    """The closest distance between segments p0-p1 and q0-q1."""
    d1, d2, r = p1 - p0, q1 - q0, p0 - q0
    a, e, f = d1.dot(d1), d2.dot(d2), d2.dot(r)
    if a < 1e-12 and e < 1e-12:
        return r.length
    if a < 1e-12:
        s_, t_ = 0.0, max(0.0, min(1.0, f / e))
    else:
        c = d1.dot(r)
        if e < 1e-12:
            t_, s_ = 0.0, max(0.0, min(1.0, -c / a))
        else:
            b = d1.dot(d2)
            den = a * e - b * b
            s_ = max(0.0, min(1.0, (b * f - c * e) / den)) if den > 1e-12 else 0.0
            t_ = (b * s_ + f) / e
            if t_ < 0.0:
                t_, s_ = 0.0, max(0.0, min(1.0, -c / a))
            elif t_ > 1.0:
                t_, s_ = 1.0, max(0.0, min(1.0, (b - c) / a))
    return ((p0 + d1 * s_) - (q0 + d2 * t_)).length


def body_tubes(P, r):
    """The chest (two tubes side by side), neck and skull from the posed spine, as the game's bodyCapsules."""
    at = lambda n: P[r.name(n)].translation
    sl, sr = r.rest[r.name("LeftArm")].translation, r.rest[r.name("RightArm")].translation
    w = (sr - sl).length
    c = r.name("Spine2")
    side = (P[c].to_3x3() @ (r.rest[c].to_3x3().inverted() @ (sr - sl))).normalized()  # carried by the chest's turn
    waist, chest, neck, head = at("Spine"), at("Spine2"), at("Neck"), at("Head")
    split = side * (BODY_CHEST_SPLIT * w)
    tubes = [(waist - split, chest - split, BODY_CHEST_R * w), (waist + split, chest + split, BODY_CHEST_R * w),
             (chest, head, BODY_NECK_R * w)]
    along = (head - neck).normalized()
    skull = head + along * (BODY_HEAD_UP * w)
    tubes.append((skull, skull + along * (0.08 * w), BODY_HEAD_R * w))
    return tubes


def arm_body_clip(S, E, W, tubes, a, b):
    """How deep the arm (and a ball at the wrist) sinks into the tubes past the skin (m), as colony::arm::bodyClip."""
    keep = max(0.0, b - ARM_HAND_FREE * b)
    skip = min(ARM_SHOULDER_FREE * a, a * 0.8)
    us = S + (E - S).normalized() * skip
    fe = E + (W - E).normalized() * keep
    ur, lr, hb = ARM_UPPER_THICK * a, ARM_LOWER_THICK * b, BODY_HAND_BALL * b
    up = lo = hand = 0.0
    for (ta, tb, tr) in tubes:
        up = max(up, ur + tr - seg_dist(us, E, ta, tb) - ARM_SKIN)
        lo = max(lo, lr + tr - seg_dist(E, fe, ta, tb) - ARM_SKIN)
        hand = max(hand, hb + tr - seg_dist(W, W, ta, tb) - ARM_SKIN)
    return max(0.0, up) + max(0.0, lo) + max(0.0, hand)


def two_bone(S, W, a, b, pole):
    d = min((W - S).length, (a + b) * 0.995)
    n = (W - S).normalized()
    along = (d * d + a * a - b * b) / (2 * d)
    h = math.sqrt(max(0.0, a * a - along * along))
    pp = (pole - n * pole.dot(n)).normalized()
    return S + n * along + pp * h, S + n * d


def clear_pole(S, W, a, b, pole, tubes):
    """The pole swung round the shoulder-wrist line to the least swing that keeps the arm out of the body (the keyed pole
    when that is already clear). Returns (pole, clip before, clip after, degrees)."""
    n = (W - S).normalized()

    def clip_at(deg):
        p = Matrix.Rotation(math.radians(deg), 3, n) @ pole
        E, T = two_bone(S, W, a, b, p)
        return arm_body_clip(S, E, T, tubes, a, b), p
    before, _ = clip_at(0.0)
    if before <= BODY_DEADBAND:
        return pole, before, before, 0.0
    best, best_cost, best_clip, best_p = 0.0, before * 1200.0, before, pole
    for deg in [10.0 * i for i in range(-15, 16)]:
        c, p = clip_at(deg)
        cost = c * 1200.0 + abs(deg) * 0.1  # 12 per cm, as kArmClipCost
        if cost < best_cost - 1e-9:
            best, best_cost, best_clip, best_p = deg, cost, c, p
    coarse = best
    for deg in [coarse + 2.0 * i for i in range(-4, 5)]:
        c, p = clip_at(deg)
        cost = c * 1200.0 + abs(deg) * 0.1
        if cost < best_cost - 1e-9:
            best, best_cost, best_clip, best_p = deg, cost, c, p
    return best_p, before, best_clip, best


# ---- The rig -----------------------------------------------------------------------------------------------------------

class Rig:
    def __init__(self, arm):
        self.arm = arm
        self.rest = {b.name: b.matrix_local.copy() for b in arm.data.bones}
        self.parent = {b.name: (b.parent.name if b.parent else None) for b in arm.data.bones}
        self.order = []

        def walk(b):
            self.order.append(b.name)
            for c in b.children:
                walk(c)
        for b in arm.data.bones:
            if b.parent is None:
                walk(b)
        H = lambda n: self.rest[PRE + n].translation
        up = (H("Head") - H("Hips")).normalized()
        right = H("RightArm") - H("LeftArm")
        right = (right - up * right.dot(up)).normalized()
        fwd = up.cross(right).normalized()
        # clip frame (x fwd, y right, z up) -> armature
        self.C = Matrix((fwd, right, up)).transposed()
        self.hips_rest_h = H("Hips").z
        self.ground = min(self.rest[PRE + n].translation.z for n in ("LeftFoot", "RightFoot")) - 0.0
        self.len = {}
        for a, b in (("RightArm", "RightForeArm"), ("RightForeArm", "RightHand"), ("LeftArm", "LeftForeArm"),
                     ("LeftForeArm", "LeftHand"), ("RightUpLeg", "RightLeg"), ("RightLeg", "RightFoot"),
                     ("LeftUpLeg", "LeftLeg"), ("LeftLeg", "LeftFoot")):
            self.len[a] = (H(b) - H(a)).length
        # each limb's hinge, in its bones' own frames: the bend's axis at rest (arms bent forward, knees forward)
        self.hinge = {}
        for s in ("Right", "Left"):
            for up_b, lo_b, end_b, pole in ((s + "Arm", s + "ForeArm", s + "Hand", None), (s + "UpLeg", s + "Leg", s + "Foot", fwd)):
                S, E, T = H(up_b), H(lo_b), H(end_b)
                n = (T - S).normalized()
                p = pole if pole is not None else (E - S)
                p = (p - n * p.dot(n)).normalized()
                axis = n.cross(p).normalized()
                self.hinge[PRE + up_b] = self.rest[PRE + up_b].to_3x3().inverted() @ axis
                self.hinge[PRE + lo_b] = self.rest[PRE + lo_b].to_3x3().inverted() @ axis
        # the hands' blade frame in the hand bone's own frame (HoldDraw::BladeFrame)
        self.grip = {}
        for s in ("Right", "Left"):
            Hd, I, Kp, M = H(s + "Hand"), H(s + "HandIndex1"), H(s + "HandPinky1"), H(s + "HandMiddle1")
            x = (I - Kp).normalized()
            f = (M - Hd)
            f = (f - x * f.dot(x)).normalized()
            g = (I + Kp) * 0.5 + f * 0.005
            inv = self.rest[PRE + s + "Hand"].inverted()
            r = inv.to_3x3()
            self.grip[s] = (r @ x, r @ f, inv @ g)
        self.feet = {}
        for s in ("Right", "Left"):
            ft, toe = H(s + "Foot"), H(s + "ToeBase")
            self.feet[s] = (toe - ft).length

    def name(self, n):
        return PRE + n


def aim(rot, y_from, y_to, x_from=None, x_to=None):
    """A rotation turning the bone frame `rot` so its local Y points along y_to (and local x_from along x_to, kept square)."""
    y_to = y_to.normalized()
    if x_from is None:
        cur = rot @ Vector((0, 1, 0))
        return (cur.rotation_difference(y_to).to_matrix() @ rot)
    x_to = (x_to - y_to * x_to.dot(y_to)).normalized()
    z_to = x_to.cross(y_to)
    # local basis: Y and the given local axis
    xl = (x_from - Vector((0, 1, 0)) * x_from.dot(Vector((0, 1, 0)))).normalized()
    zl = xl.cross(Vector((0, 1, 0)))
    L = Matrix((xl, Vector((0, 1, 0)), zl)).transposed()
    W = Matrix((x_to, y_to, z_to)).transposed()
    return W @ L.inverted()


class Solver:
    def __init__(self, rig, clip):
        self.r = rig
        self.clip = clip
        self.ch = channels(clip["keys"], clip["seconds"])
        self.warn = set()

    def v(self, name, t, default=None):
        f = self.ch.get(name)
        return f(t) if f else default

    def solve(self, t):
        r, C = self.r, self.r.C
        P = {}  # armature-space matrices of posed bones
        self.drawn = {}  # per hand: grip, weapon line, edge, elbow, shoulder (the --preview sheet)

        def carried(n):
            p = r.parent[n]
            if p is None:
                return r.rest[n].copy()
            return P[p] @ r.rest[p].inverted() @ r.rest[n]

        def body(vec):  # clip direction -> armature
            return C @ vec

        hips = self.v("hips", t)
        lean = self.v("lean", t, Vector((0, 0, 0)))
        ground = Vector((hips.x, hips.y, 0.0))
        fwd, right, up = C.col[0], C.col[1], C.col[2]

        def R(axis, deg):
            return Matrix.Rotation(math.radians(deg), 3, axis)
        turn = R(up, -lean.y) @ R(right, -lean.x) @ R(fwd, lean.z)  # the clip frame is left-handed: signs by hand
        hn = r.name("Hips")
        m = (turn @ r.rest[hn].to_3x3()).to_4x4()
        m.translation = body(Vector((hips.x, hips.y, 0))) + up * hips.z
        P[hn] = m
        # spine
        chest = self.v("chest", t, Vector((0, 0, 0)))
        for n in ("Spine", "Spine1", "Spine2"):
            bn = r.name(n)
            c = carried(bn)
            rot = R(c.to_3x3() @ (r.rest[bn].to_3x3().inverted() @ right), -chest.x / 3) @ \
                R(c.to_3x3() @ (r.rest[bn].to_3x3().inverted() @ up), -chest.y / 3) @ \
                R(c.to_3x3() @ (r.rest[bn].to_3x3().inverted() @ fwd), chest.z / 3)
            m = (rot @ c.to_3x3()).to_4x4()
            m.translation = c.translation
            P[bn] = m
        # neck and head: the eyes on the look point
        look = self.v("look", t, Vector((4, 0, 1.3)))
        target = body(Vector((ground.x + look.x, ground.y + look.y, 0))) + up * look.z
        for n, share in (("Neck", 0.4), ("Head", 1.0)):
            bn = r.name(n)
            c = carried(bn)
            face = c.to_3x3() @ (r.rest[bn].to_3x3().inverted() @ fwd)
            want = (target - c.translation).normalized()
            q = face.rotation_difference(want)
            q = Quaternion().slerp(q, share)
            m = (q.to_matrix() @ c.to_3x3()).to_4x4()
            m.translation = c.translation
            P[bn] = m
        # arms
        rh = self.v("rh", t)
        rw = self.v("rw", t)
        hands = {}
        edges = {"Right": self.v("re", t), "Left": self.v("re" if self.clip.get("twoHand") else "le", t)}
        if rh is not None:
            hands["Right"] = (body(Vector((ground.x + rh.x, ground.y + rh.y, 0))) + up * rh.z, body(rw).normalized())
        if self.clip.get("twoHand") and rh is not None:
            g, w = hands["Right"]
            hands["Left"] = (g - w * 0.09, w)
        else:
            lh = self.v("lh", t)
            if lh is not None:
                hands["Left"] = (body(Vector((ground.x + lh.x, ground.y + lh.y, 0))) + up * lh.z, body(self.v("lw", t)).normalized())
        tubes = body_tubes(P, r)
        self.body_clip = getattr(self, "body_clip", {})
        # A grip keyed inside the body (a hammer cocked behind the head with the hands in the skull) comes out of it,
        # both hands together on a two-handed weapon, before the elbows are chosen.
        self.hand_push = getattr(self, "hand_push", {})
        two = self.clip.get("twoHand")
        for side_set in ((("Right", "Left"),) if two else (("Right",), ("Left",))):
            moved = Vector((0, 0, 0))
            for _ in range(4):
                deepest, away = 0.0, None
                for s in side_set:
                    if s not in hands:
                        continue
                    g = hands[s][0] + moved
                    hb = BODY_HAND_BALL * r.len[s + "ForeArm"]
                    for (ta, tb, tr) in tubes:
                        d = hb + tr - seg_dist(g, g, ta, tb) - ARM_SKIN
                        if d > deepest:
                            ab = tb - ta
                            k = max(0.0, min(1.0, (g - ta).dot(ab) / max(ab.dot(ab), 1e-12)))
                            deepest, away = d, (g - (ta + ab * k)).normalized()
                if away is None or deepest <= 0.0:
                    break
                moved = moved + away * (deepest + 0.005)
            # Still in (an arm raised over the head, the grip behind it, that no elbow swing clears): the grip moved a
            # little at a time the way that clears the arms best (up, forward, out...), at most 15 cm.
            def arms_in(mv):
                worst_ = 0.0
                for s in side_set:
                    if s not in hands:
                        continue
                    sh_n, ua_n = r.name(s + "Shoulder"), r.name(s + "Arm")
                    S0 = (carried(sh_n) @ r.rest[sh_n].inverted() @ r.rest[ua_n]).translation
                    pole0 = body(self.v("rp" if s == "Right" else "lp", t, Vector((-0.2, 0.9 * (1 if s == "Right" else -1), -0.4)))).normalized()
                    worst_ = max(worst_, clear_pole(S0, hands[s][0] + mv, r.len[s + "Arm"], r.len[s + "ForeArm"], pole0, tubes)[2])
                return worst_
            now = arms_in(moved)
            dirs = [Vector((x, y, z)).normalized() for x in (-1, 0, 1) for y in (-1, 0, 1) for z in (-1, 0, 1) if (x, y, z) != (0, 0, 0)]
            for _ in range(10):
                if now <= BODY_DEADBAND or moved.length >= 0.15:
                    break
                step = min(0.03, max(0.01, now))
                best_mv, best_in = None, now
                for d in dirs:
                    mv = moved + d * step
                    v_ = arms_in(mv) + mv.length * 0.05
                    if v_ < best_in - 1e-6:
                        best_mv, best_in = mv, v_
                if best_mv is None:
                    break
                moved, now = best_mv, arms_in(best_mv)
            if moved.length > 1e-6:
                for s in side_set:
                    if s in hands:
                        hands[s] = (hands[s][0] + moved, hands[s][1])
                worst = self.hand_push.get(side_set[0], (0.0, 0.0))
                if moved.length > worst[1]:
                    self.hand_push[side_set[0]] = (t, moved.length)
        for s, sign in (("Right", 1), ("Left", -1)):
            sh = r.name(s + "Shoulder")
            c = carried(sh)
            if s in hands:
                g, w = hands[s]
                # a shrug as the hand rises over the shoulder, the shoulder forward as it reaches ahead
                rise = max(0.0, min(1.0, (g.z - c.translation.z + 0.1) / 0.5))
                reach = max(0.0, min(1.0, (g - c.translation).dot(fwd) / 0.6))
                rot = R(fwd, -sign * 18 * rise) @ R(up, sign * 12 * reach)
                m = (rot @ c.to_3x3()).to_4x4()
            else:
                m = c.to_3x3().to_4x4()
            m.translation = c.translation
            P[sh] = m
            if s not in hands:
                for n in (s + "Arm", s + "ForeArm", s + "Hand"):
                    cc = carried(r.name(n))
                    P[r.name(n)] = cc
                continue
            g, w = hands[s]
            pole = body(self.v("rp" if s == "Right" else "lp", t, Vector((-0.2, 0.9 * sign, -0.4)))).normalized()
            ua, fa, hd = r.name(s + "Arm"), r.name(s + "ForeArm"), r.name(s + "Hand")
            S = carried(ua).translation
            # the keyed pole swung clear of the chest, neck and skull (the grip as the wrist's stand-in: the hand's own
            # length barely moves the elbow)
            pole, before, after, deg = clear_pole(S, g, r.len[s + "Arm"], r.len[s + "ForeArm"], pole, tubes)
            self.body_after = getattr(self, "body_after", {})
            self.body_after[s] = max(self.body_after.get(s, 0.0), after)
            if before > BODY_DEADBAND:
                worst = self.body_clip.get(s, (0.0, 0.0, 0.0, 0.0))
                if before > worst[1]:
                    self.body_clip[s] = (t, before, after, deg)
            xl, fl, gl = r.grip[s]
            # hand frame from the weapon line and the forearm (fingers carry on from it), twice: the forearm moves
            A = (g - S).normalized()
            for _ in range(3):
                F = (A - w * A.dot(w))
                if edges[s] is not None:
                    # the edge keyed: the fingers (the blade frame's +Z) point the way the edge faces
                    e = body(edges[s])
                    Fe = e - w * e.dot(w)
                    ew = max(0.0, min(1.0, self.v("ew", t, 1.0)))
                    if Fe.length > 1e-3 and ew > 0.0:
                        Fb = F.normalized() * (1.0 - ew) + Fe.normalized() * ew if F.length > 1e-4 else Fe
                        F = Fb if Fb.length > 0.2 else Fe
                if F.length < 1e-4:
                    F = up - w * up.dot(w)
                F.normalize()
                X = (w - F * 0.27).normalized()
                X = (X - F * X.dot(F)).normalized()
                # local (x along index-pinky, f fingers) -> world (X, F)
                Lb = Matrix((xl, fl, xl.cross(fl))).transposed()
                Wb = Matrix((X, F, X.cross(F))).transposed()
                Hrot = Wb @ Lb.inverted()
                wrist = g - Hrot @ gl
                a, b = r.len[s + "Arm"], r.len[s + "ForeArm"]
                d = (wrist - S).length
                if d > (a + b) * 0.995:
                    if os.environ.get("MELEE_DEBUG"):
                        Ci = C.inverted()
                        g0 = body(Vector((ground.x, ground.y, 0)))
                        print(f"  dbg {s} t{t:.2f} shoulder {tuple(round(x, 2) for x in Ci @ (S - g0))} wrist {tuple(round(x, 2) for x in Ci @ (wrist - g0))}")
                    self.warn.add(f"{s} arm stretched at {t:.2f}s ({d:.2f}/{a + b:.2f})")
                    d = (a + b) * 0.995
                n = (wrist - S).normalized()
                along = (d * d + a * a - b * b) / (2 * d)
                h = math.sqrt(max(0.0, a * a - along * along))
                pp = (pole - n * pole.dot(n)).normalized()
                E = S + n * along + pp * h
                T = S + n * d
                A = (T - E).normalized()
            hinge = n.cross(pp).normalized()
            m = aim(None, None, E - S, r.hinge[ua], hinge).to_4x4()
            m.translation = S
            P[ua] = m
            m = aim(None, None, T - E, r.hinge[fa], hinge).to_4x4()
            m.translation = E
            P[fa] = m
            m = Hrot.to_4x4()
            m.translation = T
            P[hd] = m
            self.drawn[s] = (g, w, F.normalized(), E, S)
        # legs
        for s, key, tkey in (("Right", "rf", "rt"), ("Left", "lf", "lt")):
            fp = self.v(key, t)
            pitch = max(0.0, self.v(tkey, t, 0.0))
            ul, lo, ft, toe = r.name(s + "UpLeg"), r.name(s + "Leg"), r.name(s + "Foot"), r.name(s + "ToeBase")
            S = carried(ul).translation
            ankle = body(Vector((fp.x, fp.y, 0))) + up * fp.z
            # heel up: the ankle rises about the ball of the foot
            fl = r.feet[s]
            ball = ankle + fwd * fl * 0.95 - up * 0.04
            if pitch > 0:
                ankle = ball + (ankle - ball).length * (-(fwd * math.cos(math.radians(pitch + 18))) + up * math.sin(math.radians(pitch + 18)))
            a, b = r.len[s + "UpLeg"], r.len[s + "Leg"]
            d = (ankle - S).length
            if d > (a + b) * 0.998:
                self.warn.add(f"{s} leg stretched at {t:.2f}s ({d:.2f}/{a + b:.2f})")
                d = (a + b) * 0.998
            n = (ankle - S).normalized()
            along = (d * d + a * a - b * b) / (2 * d)
            h = math.sqrt(max(0.0, a * a - along * along))
            sidev = right if s == "Right" else -right
            pole = (fwd + sidev * 0.12).normalized()
            pp = (pole - n * pole.dot(n)).normalized()
            E = S + n * along + pp * h
            T = S + n * d
            hinge = n.cross(pp).normalized()
            m = aim(None, None, E - S, r.hinge[ul], hinge).to_4x4()
            m.translation = S
            P[ul] = m
            m = aim(None, None, T - E, r.hinge[lo], hinge).to_4x4()
            m.translation = E
            P[lo] = m
            # foot: from the ankle down to the ball, toes out a little; then the toes flat on the ground
            toe_dir = ball - T
            c = carried(ft)
            m = aim(c.to_3x3(), None, toe_dir).to_4x4()
            m.translation = T
            P[ft] = m
            c = carried(toe)
            m = aim(c.to_3x3(), None, fwd + sidev * 0.05).to_4x4()
            m.translation = c.translation
            P[toe] = m
        # everything else carried
        for n in r.order:
            if n not in P:
                P[n] = carried(n)
        return P

    def basis(self, P):
        r = self.r
        out = {}
        for n in r.order:
            p = r.parent[n]
            if p is None:
                out[n] = r.rest[n].inverted() @ P[n]
            else:
                out[n] = (r.rest[p].inverted() @ r.rest[n]).inverted() @ P[p].inverted() @ P[n]
        return out


# ---- Build, export ------------------------------------------------------------------------------------------------------

def load_rig(rig_blend):
    for obj in list(bpy.data.objects):
        bpy.data.objects.remove(obj, do_unlink=True)
    for action in list(bpy.data.actions):
        bpy.data.actions.remove(action)
    with bpy.data.libraries.load(rig_blend) as (data_from, data_to):
        data_to.objects = list(data_from.objects)
    rig = None
    for obj in data_to.objects:
        if obj is not None and obj.type == "ARMATURE":
            bpy.context.scene.collection.objects.link(obj)
            rig = obj
    rig.name = RIG
    if rig.animation_data:
        rig.animation_data.action = None
    for pb in rig.pose.bones:
        pb.rotation_mode = "QUATERNION"
        pb.matrix_basis = Matrix.Identity(4)
    bpy.context.view_layer.update()
    return rig


def build(arm, name, clip):
    rig = Rig(arm)
    sol = Solver(rig, clip)
    frames = int(round(clip["seconds"] * FPS))
    scene = bpy.context.scene
    scene.render.fps = FPS
    scene.frame_start, scene.frame_end = 1, frames + 1
    arm.animation_data_create()
    act = bpy.data.actions.new(name)
    arm.animation_data.action = act
    root = []
    last = {}
    for f in range(frames + 1):
        t = f / FPS
        P = sol.solve(t)
        B = sol.basis(P)
        hips = sol.v("hips", t)
        root.append([round(hips.x, 4), round(hips.y, 4), 0])
        for n, mb in B.items():
            pb = arm.pose.bones[n]
            loc, q, _ = mb.decompose()
            if n in last and last[n].dot(q) < 0:
                q = -q  # no flips between frames
            last[n] = q
            pb.location = loc
            pb.rotation_quaternion = q
            pb.keyframe_insert("location", frame=f + 1)
            pb.keyframe_insert("rotation_quaternion", frame=f + 1)
    for w in sorted(sol.warn):
        print(f"[melee_clips] {name}: {w}", flush=True)
    for s, (t, cm) in sorted(getattr(sol, "hand_push", {}).items()):
        print(f"[melee_clips] {name}: {s} hand keyed inside the body, moved out (most at {t:.2f}s: {cm * 100:.1f} cm)", flush=True)
    for s, (t, before, after, deg) in sorted(getattr(sol, "body_clip", {}).items()):
        print(f"[melee_clips] {name}: {s} arm kept out of the body (worst at {t:.2f}s: {before * 100:.1f} cm in as keyed, "
              f"{after * 100:.1f} cm after swinging the elbow {deg:+.0f} deg; deepest left anywhere "
              f"{sol.body_after.get(s, 0.0) * 100:.1f} cm)", flush=True)
    return act, root


def preview(rig, clip, name, out_dir, length=0.8):
    """A stick-figure contact sheet (side, front and top views every 0.1 s) of a clip, the weapon drawn from the grip with
    a tick the way its edge faces: to check a clip in the cloud without Unreal (`--preview <dir>`; needs matplotlib)."""
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    sol = Solver(rig, clip)
    Ci = rig.C.inverted()
    bones = [("Hips", "Spine"), ("Spine", "Spine1"), ("Spine1", "Spine2"), ("Spine2", "Neck"), ("Neck", "Head"),
             ("Spine2", "RightShoulder"), ("RightShoulder", "RightArm"), ("RightArm", "RightForeArm"), ("RightForeArm", "RightHand"),
             ("Spine2", "LeftShoulder"), ("LeftShoulder", "LeftArm"), ("LeftArm", "LeftForeArm"), ("LeftForeArm", "LeftHand"),
             ("Hips", "RightUpLeg"), ("RightUpLeg", "RightLeg"), ("RightLeg", "RightFoot"), ("RightFoot", "RightToeBase"),
             ("Hips", "LeftUpLeg"), ("LeftUpLeg", "LeftLeg"), ("LeftLeg", "LeftFoot"), ("LeftFoot", "LeftToeBase")]
    times = sorted({round(t, 2) for t, _ in clip["keys"] if len(_) > 3} | {clip["hit"], clip["seconds"]})
    views = (("side (fwd right, up)", 0, 2), ("front (right, up)", 1, 2), ("top (fwd up, right)", 0, 1))
    armed = {"Right"} | ({"Left"} if clip.get("twoHand") or "Dual" in name else set())
    fig, axes = plt.subplots(len(views), len(times), figsize=(2.6 * len(times), 2.6 * len(views)))
    for col, t in enumerate(times):
        P = sol.solve(t)
        pts = {n[len(PRE):]: Ci @ P[n].translation for n in P}
        for row, (title, a, b) in enumerate(views):
            ax = axes[row][col]
            for u, v in bones:
                if u in pts and v in pts:
                    side = "tab:red" if "Right" in v else ("tab:blue" if "Left" in v else "k")
                    ax.plot([pts[u][a], pts[v][a]], [pts[u][b], pts[v][b]], color=side, lw=1.2)
            for s, (g, w, F, E, S) in sol.drawn.items():
                if s not in armed:
                    continue
                g, w, F = Ci @ g, Ci @ w, Ci @ F
                tip = g + w * length
                ax.plot([g[a] - w[a] * 0.15, tip[a]], [g[b] - w[b] * 0.15, tip[b]], color="tab:green", lw=2)
                mid = g + w * length * 0.8
                ax.plot([mid[a], mid[a] + F[a] * 0.12], [mid[b], mid[b] + F[b] * 0.12], color="orange", lw=2)
            if b == 2:
                ax.axhline(0, color="0.7", lw=0.5)
            ax.set_aspect("equal")
            ax.set_xlim(-0.6, 1.8) if a == 0 else ax.set_xlim(-1.0, 1.0)
            ax.set_ylim(-0.05, 1.9) if b == 2 else ax.set_ylim(-1.0, 1.0)
            ax.set_xticks([])
            ax.set_yticks([])
            if row == 0:
                ax.set_title(f"{t:.2f}s" + (" HIT" if abs(t - clip["hit"]) < 1e-6 else ""), fontsize=8)
            if col == 0:
                ax.set_ylabel(title, fontsize=7)
    fig.suptitle(f"{name}: green weapon, orange tick = edge, red right side, blue left", fontsize=9)
    fig.tight_layout()
    path = os.path.join(out_dir, name + "_preview.png")
    fig.savefig(path, dpi=70)
    plt.close(fig)
    print("[melee_clips] preview", path, flush=True)


def export(path):
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={"ARMATURE"}, add_leaf_bones=False,
                             bake_anim=True, bake_anim_use_all_actions=False, bake_anim_use_nla_strips=False)


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    dst = os.path.abspath(argv[0])
    opts = {argv[i]: argv[i + 1] for i in range(1, len(argv) - 1, 2)}
    rig_blend = os.path.join(dst, "Rig.blend")
    out_dir = opts.get("--out", os.path.join(os.path.dirname(dst), "Melee"))
    manifest_path = os.path.join(os.path.dirname(dst), "Mixamo", "mixamo.json")
    only = set(opts["--only"].split(",")) if "--only" in opts else None
    if not os.path.isfile(rig_blend):
        print(f"[melee_clips] no {rig_blend} (run the art step mixamo-motions first); nothing done", flush=True)
        return
    os.makedirs(out_dir, exist_ok=True)
    roots = {}
    made = []
    for name, clip in CLIPS.items():
        if only and name not in only:
            continue
        arm = load_rig(rig_blend)
        act, root = build(arm, name, clip)
        roots[name] = {"seconds": clip["seconds"], "hitSeconds": clip["hit"], "root": root}
        if "--preview" in opts:
            os.makedirs(opts["--preview"], exist_ok=True)
            preview(Rig(arm), clip, name, opts["--preview"], 1.0 if clip.get("twoHand") else 0.75)
            continue
        if "--blend" in opts:
            act.use_fake_user = True
            bpy.ops.wm.save_as_mainfile(filepath=os.path.join(out_dir, name + ".blend"))
        else:
            out = os.path.join(out_dir, name + ".fbx")
            export(out)
            made.append({"name": name, "category": "Melee", "fbx": out.replace("\\", "/")})
        print("[melee_clips]", name, f"{clip['seconds']} s, blow {clip['hit']} s, travel {root[-1][0]:.2f} m", flush=True)
    if "--root" in opts:
        with open(opts["--root"], "w", encoding="utf-8") as fh:
            json.dump(roots, fh, indent=1)
    if made and os.path.isfile(manifest_path):
        with open(manifest_path, encoding="utf-8") as fh:
            manifest = json.load(fh)
        names = {m["name"] for m in made}
        manifest["clips"] = [c for c in manifest.get("clips", []) if c.get("name") not in names] + made
        with open(manifest_path, "w", encoding="utf-8") as fh:
            json.dump(manifest, fh, indent=1)
    print("[melee_clips]", len(roots), "clips", flush=True)


main()
