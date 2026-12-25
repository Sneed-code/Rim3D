# Motions for two, on any two bodies

sneed, 2026-12-23: "some looks bad ... pawns all vary in shape and size so can mocap adjust for that?" and "we need
universal rules, cheap, efficient, applies to all". So: no clip and no pair of people gets work of its own.

**What was wrong.** The captured clips of a pair fit two people of one size. The game only spaced the two by their mean
height, so with a tall and a short pawn a hug's hands lay on faces and in heads, a couple's arm went through the shorter
one's head, and a proposal's hands missed each other. Heights run from 0.88 to 1.05 of 1.80 m; build matters far less
(1 to 4 cm of girth; 12 cm on a giant and obese body).

**The rule** (`colony::pairfit`, `PairFit.h`; plain C++, tested in `PairFitTests.cpp`):

1. *Touches.* A clip says only "from 1.1 s to 3.3 s the left hand rests on the other's upper back, left". Where that is, is
   looked up on the other's body as it is drawn. Nine places: hand, forearm, upper arm, shoulder, upper and lower back,
   chest, belly, thigh. The game's arm solver takes the hand there, inside human joint limits, elbow round the other's body.
2. *Lean.* The taller of two who hold each other bends from the waist by half the shoulders' difference, 24 degrees at most.
3. *Eyes.* Both tip their heads by what the difference in height puts between their eyes (28 degrees at most).
4. *Heads clear.* Two heads in one place part, each to the side it is already on.
5. *Spacing.* Mean height, plus a little for a heavy body and its real room for a giant or obese one (5.5 cm for every step past heavy, `kFitHuge`). Pairs that hold each other stand nearer (`closer`): the camera
   can't see exactly how far apart two bodies are when one hides the other.
6. *Can't reach.* Short arms round a big body go lower and to the near side; a hand that still can't get there stays with
   the clip rather than point at it.
7. *Strokes.* A hand that travels up and down the back of somebody lying down (a massage) has a touch that `slides`: it keeps the
   clip's place along the back and is set on the skin there, on the near side if the arm is short.
8. *No jumps.* `Follow` eases everything from frame to frame.

**Where touches come from.** `tools/mocap/pair/find_touches.py` finds them in the captured motion (a hand that stays within a
hand's length of a place for half a second) and writes `touches` and `closer` into `data/defs/Motions/Motions.json`. A new
clip for two needs only that command; nothing is set by hand.

**In the game.** `ASimPawnActor::UpdatePairFit` runs for pawns in a motion with someone else (`MotionView::with`) and does
nothing for the rest: reading 16 joints of each and a few sums, no rays, no physics, no extra animation. It sets
`UMakeHumanAnimInstance::SetPairHand` (priority over a weapon's grip, under free hand mode), `SetHeadTip` and the spine bend that
kisses use. A medic's hands follow the patient's body on the ground the same way (`TendOnGround`): the sim names the patient in
`MotionView::with`. The Kiss keeps its own lean (`UpdateKissLean`).

**An animal** has no joints we know, so a hand on it goes to the top of its measured tubes under the hand (`topOf`, `strokeFit`,
`Follow::stroke`; the motion's `strokes` say which hand and when). Used for petting.

**Operating at a bed** (`PairSurgery`, remade 12-24): one hand on the patient's chest, one on the shoulder, found by the tool.

**Not covered.** Fighting has its own reach rules (melee.md). MetaHuman bodies without the MakeHuman mesh keep the clip.

**Previews without Unreal.** `tools/mocap/pair/setup.sh`, `extract.py`, then `film.py`: six dressed people of very different sizes,
today's game next to the rule, the rule being the same C++ the game runs.
