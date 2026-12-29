# Executions: putting someone on the ground to death

sneed 2026-12-24, 12-25. Rules in `data/defs/Rules/ExecutionRules.json`, the moves in `ExecutionMoves.json` (written by
`tools/executions/togame.py`), code in `ColonySim/Executions.h` and `ExecutionFit.h`, drawing in `ExecutionSubsystem`.

## Fixed limits (sneed and the coordinator; never loosen)

- Adults only. Anyone under 18, or whose age isn't known, can never be executed or targeted, by the player or by AI.
- Nothing sexual in any move, clip, line or sound. The long spear move pins the back with a foot; the spear goes in at the
  side of the back, low under the ribs, up through the chest. There is no other way in.
- Previews show clothed bodies. The player's own character never speaks, and no AI executes it.

## Who and when

- Victims: people who are downed, out cold or crawling, or knocked down with a body part at half its hit points or less. An
  enemy, never a friend, guest or prisoner (prisoners have their own system).
- Player: X beside them; long ones only (sneed 12-25: a plain blow does what the short ones did). Elsewhere, or with a gun, X does what it always
  did. X during the move breaks it off (before the killing wound) and gives the camera back.
- AI: enemies and allies, only with no danger near. Your own people do it on their own only out of revenge, and not often
  (`aiOwnRevengeChance`; 0 turns it off). Revenge gives +8 mood for 3 days (`TookRevenge`), to player and AI alike.
- A hit that hurts the killer breaks it off; both are free again at once.

## In the game (12-27; the sim is tested, nothing of it compiled in Unreal yet)

1. **The killer walks up** as anybody walks, round the body and not over it, and turns to its work. A crawler crawls on meanwhile.
2. **On the back?** Pushed over with the foot first (`turn`: the push clip fits the weapon in hand), then the killer comes round. Where the
   move throws the victim onto the back anyway (hammer, fists) it comes into its part there instead (`joinBack`).
3. **The scene**: two clips made for each other start together. Out cold or not, the victim comes to for it (`wake`) and plays its part.
   The killer's place is worked out from both sizes: what the weapon meets grows with the victim, the weapon not at all, the rest with the
   killer (`ExecutionStand`). `play.py`'s own fit and this rule agree within 3 cm on slight and huge bodies.
4. **The last centimetres** are `ExecutionFit` (one rule for all): the hand that holds goes to that very nape, hair or chest; the weapon is led to that very
   neck as it lands, at most 18 cm, eased; one already in the body only shifts sideways. Knees, feet and elbows are kept out of the other body by the
   no-clipping rule, which counts the two as partners.
5. **Dead** (`kill` beat): the victim's clip stops, physics has the body with a shove from the blow. A cut-off head stays in the hand that has its hair
   and is tossed (`head`).

After `pierce` it dies even if the killer is stopped; before it, it is again what it was. Beside a wall the victim is pulled clear, at most 0.6 m, over most
of a second as the two come together (sneed: the killer's place is safe, bring the victim there); no room even so: "there is no room for it here".

**Swapping a clip:** put the finished pair in the clips folder, run `python3 tools/executions/togame.py [names]`, then `tofbx.py` for those names, copy the
FBX to the project files (`Mocap/clean`) and correct their sizes in `assets/pc_files.txt`. No code names a clip.

**Do they go into each other?** `python3 tools/executions/clear.py <name> [killer,victim ...]` runs both through the game's own no-clipping rule as partners:
how deep before, what is left after it, and how far it had to push a limb. One-handed sword, axe and club: under 1 cm left; the two-handed ones 3 to 4 cm for a moment, a hand on a collar. Fists: 2 cm (6 cm for a slight killer on a
huge body, 3 % of the frames). A push over about 20 cm shows in the game, so mend the clip then: that is why the fists' victim draws the near arm in.

Why not the older ways: two motions cut together with hands and feet bent to meet looked "janky and awful" (first film); a limp body under one
recorded blow had nobody playing the victim. A clipping check says nothing about whether a move looks human.

## The long spear made with Kimodo (sneed 2026-12-25)

sneed: no short ones, X does only the long one; no filming for these; "the killer positions themselves walking normally, then a fluid motion
[to turn the victim], then the execution, body first, then the weapon to the point, on any body size". So three clips each, one after another:

| | killer | the one on the ground |
|---|---|---|
| walk up | the game's own walk and spear hold, untouched | lies or crawls as the game has it |
| turn over (only face up or on the side) | `ExecTurnBack`, `ExecTurnSide`: pushes them over with the foot, steps round | `ExecRollBack`, `ExecRollSide`: rolls away from the foot |
| the execution | `ExecSpearHeld` | `ExecSpearHeldVictim` |

- **Staging = the first film's** (sneed: right spear angle, sounds and blood; only the limbs were bad): the killer faces the victim's head, right foot
  planted beside the hips, left foot on the back, and the shaft slants from the right hip up toward the chest, in low under the ribs. `drive.py` holds
  it as numbers. In the game the shaft runs through both fists.
- The bodies are made by NVIDIA's Kimodo (`tools/executions/kimodo.py`: set-up, licences, sentences, poses), 15 to 40 s a try in the cloud. It gets a few
  poses of ours and fills in the rest, so the staging stays and the body moves as a whole. Take several tries, keep the best.
- **Kimodo wrings whoever lies down:** its joints are in the right places, but single bones are turned up to 180 degrees about themselves (sneed: "all
  contorted"). `man.untwisted` builds every turn again from the joints. Never use a made clip of a lying person without it.
- **How a person does it** (sneed 2026-12-28: "think logically how it's done"; numbers at the top of `drive.py`): both hands turn over on the shaft, thumbs to
  the butt, over a foot apart; the upper fist goes above the head, both arms and the back come down together; then he hangs his weight on it with bent knees; legs
  and back draw it out. The shaft stands steep (78 degrees) before his chest: any flatter, it runs through his own shoulder as he leans.
- What it doesn't know, our tools add: thumbs toward the point in the guard, straight wrists, elbows that bend about their own axis (`drive.py grip`), eyes on the
  work (`man.look`), a foot lifted over a leg in the way (`turn.py`), hands and feet that lie on the ground (`roll.py laid`), a slack end (`victim.py`).
- **The body rule** (`scene.py`, films): people are thicker than the recorded man, so from the skin itself the trunk is lifted onto the
  ground, the face held off it, the legs let down from the hip; the hands go where the clip has them, the killer's foot onto this very back.
- Every clip begins on the last pose of the one before. `scene.py` strings them together; `blowfilm.py --scene back|side|front --who killer,victim
  [--close]` films it with blood (`gore.py`), `cut.py` adds the first film's sounds.
- **No film goes out before these pass:** `python3 tools/executions/wrung.py` (how far neighbouring bones are twisted against each other and how much is
  left of waist, knees, elbows, shoulders, every frame, slight to huge) and `blowfilm.py --clear` (how near the bodies come). Then stills
  from close by, of the victim too: measured alone, "no clipping" was also true while foot and spear came down beside the body.

## All the long ones (round 3, sneed 2026-12-26)

sneed: "with my way where hes behind etc theres no clipping", "all the other execution varieties", "good fluid natural non jarring motions", "be
cognisant of wings / tails", dead bodies "weighted ragdoll ... relaxed arms joints".

| Kind of weapon | Act | What happens |
|---|---|---|
| Spear, pila | `spear` | stands behind, beside the hips, one foot on the back; in low under the ribs, up through the chest, like a post driven into the ground; dies as it comes out |
| Two-handed sword, plasma sword | `slash2` | pulled up to the knees by the collar, head bowed; the sword goes up in front of the face, over the head and straight down through the neck, in one line |
| Two-handed axe, breach axe | `axe2` | on the knees, the head pushed down, one chop |
| Two-handed hammer, Zeus hammer | `blunt2` | thrown onto the back, the hammer down on the face through the raised hands |
| One-handed sword, knife | `slash1` | a knee on the back, the head pulled up by the hair, the blade to and fro; the head is held up and tossed |
| One-handed axe | `axe1` | a foot on the back, three chops |
| Club, mace | `blunt1` | a knee on the back, one hand leans on the shoulders, four blows on the back of the head |
| Bare hands | `fists` | down on both knees beside them (on the side where the punching hand is by the head), pushed over onto the back, held down by the chest, four punches with the whole back |

A plasma sword burns the cut shut (embers, hardly any blood); a Zeus hammer strikes lightning and the body jolts as it dies.

- **Stand behind, facing the head.** From there the arms work past the killer's own legs. `acts.py` (two hands) and `kneel.py` (one) hold the staging.
- **The check covers the killer's own arms, legs and weapon against each other too**, every frame, on slight to huge bodies: `python3 tools/executions/play.py
  NAME killer,victim ...`. It takes limbs as round rods, so a hand lying on a back or a blade at a throat reads as a few cm inside; look at those from close by.
  `kneel.py build` lifts a leg over a body and an arm round the own thigh by measure (`inside`), nothing by hand.
- **An elbow that jumps** (over 200 m/s2 in the check): the direction it is told to point in lies along the arm at some moment, or the hand comes so near the
  shoulder that the arm folds up. Choose a direction square to the whole swing, and draw a fist back from the shoulder, not from what it hits.
- **At the moment of death the clip lets go** and the body is a weighted ragdoll from the pose and speed it had (`limp.py` stands in for Unreal's physics).
  Whoever dies on hands and knees gets a nudge sideways, or the body stays propped up on its straight arms (`play.py`, axe2).
- **Wings and tails** (`wear.py`, for whoever kills or is killed): face down, folded wings slide apart to a V before the foot or knee lands between them;
  on the back they lie out to both sides; on the knees they stay packed; at the death they fall open. The killer's own are pulled in tight. A tail hangs by its
  weight and is pushed out of both people's legs. `python3 tools/executions/wear.py NAME killer,victim` measures it. In the game that is `WingRest` (one more
  number: how far apart) and `TailRest` (which already keeps clear of other people).
- **Cheap films** (`show.py`): plain ground, one light, still cameras, the real bodies, clothes and weapons; about a second a picture. sneed wants no scenery.

- **Shoulders hang** (sneed 2026-12-27: "why is the pawns shoulders hunched (executor?)"). Two causes: the cloud preview put clips on a body with the
  collarbones turned by the recording's own rest pose (its shoulders hang 24 degrees lower than ours, so everybody's went up; the game's retargeter points them the
  same way as the recording and hasn't got this fault), and many recordings are hunched themselves. `tools/melee/shoulders.py` is one rule for every clip and body: a
  shoulder rises only as far as its own arm is raised, and the hands stay where they were. `play.py` then swings an elbow, or lifts the hand with the weapon, out of
  the own legs and trunk, and says HUNCHED over 5 degrees. **In the game** the two-handed sword set (`A_GreatSword*`, stance of longswords and all that borrow it)
  is hunched in the recording itself: 18 and 29 degrees up while standing, more in its swings. One-handed, axe, fists and the bow's dodges are fine or nearly. The same rule belongs in
  the live arm pass there (`MakeHumanAnimInstance`), once, for every clip. Worked out from the clips, not yet looked at in the running game.

- **Nothing rigid** (sneed 2026-12-27: "executions better still rigid"). Measured against recorded blows (`python3 tools/executions/live.py CLIP ...`): where a killer kneels only the arm
  swung, on a back that stayed bent and still (hips turning 27 degrees a second, recorded blows 70 to 130), and whoever lay underneath was dead still 53 to 64% of the time. `live.py` is one rule for
  everybody: hips wind up first, then the back, then the arm; the hips sink into the blow and ride on the body under the knee; both bodies give and swing back, the head last; the held one heaves,
  kicks and weakens with every blow; the kneeling one rocks, sobs and shakes the head; breath and sway never stop. It adds only what a clip lacks, so recorded swings stay as they are. Feet, knees
  and whatever a hand holds or hits stay in place; a hand that holds on limits how far the trunk rears up. A new act gets it by calling `loosen` (and `straining` for someone on the ground).

## Weight and wrists, two rules for every move (sneed 2026-12-28)

- **Nobody floats** (`weight.py`). Two ends carry a body: hips or knees behind; in front the chest, hands and elbows that push off, or the killer's hand in hair or collar. An end nothing
  carries falls until something does. Legs and feet lie down between two kicks. Squirming is fine, but only by pushing off the ground.
- **No hand spins** (`wrists.py`, run by `man.keep()` on every clip saved): a wrist bends at most 72 degrees and turns against the forearm at most 900 degrees a second. A hand that turns
  over on a shaft opens, rolls with the forearm and closes again (`drive.grips`).
- A new or changed move: build it, `weight.py --bake NAME`, then `weight.py NAME` (floating and wrists on three pairs of bodies must say ok), `clear.py NAME`, `togame.py NAME`, `tofbx.py`.

## Weapons

By kind (`kinds`: hold style, hands, edge, name), so a new weapon has its move without anyone naming it; a weapon's own `execution` wins (the pila
is a gun that kills like a spear). **No gun executions** (sneed: "we dont need those").

## Drawing

- `WeaponDrawSubsystem`: a shield goes on the back for it; for the spear the shaft runs through both fists as steep as they hold it.
- `ExecutionSubsystem`: `ExecWounds` says for every cue how much blood, pool and shake; a weapon's own burst (plasma, Zeus) comes with the blow.
- Wings of whoever lies there open to the sides (`HarpyWingsAside`) before foot or knee comes down. Where `WingRest`/`TailRest` are (branch zapxou), use
  those: folded and slid apart, 36 to 82 degrees (`wear.py spread`).
- The victim's face shows fear and its voice begs, defies or stays silent, by person (`begs`, `defies`: women, men), wordless, in
  the voice of its race.
- Camera (player's own only): picks the clearest of 48 views, cuts to another if something gets in the way. `Execution.Camera 0` turns it off.
- Smoke `executions`: all eight moves, on one out cold or one crawling, every frame saved so that sneed can watch it as a film.
