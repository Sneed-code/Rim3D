# Executions: putting someone on the ground to death

sneed 2026-12-24. Rules in `data/defs/Rules/ExecutionRules.json`, code in `ColonySim/Executions.h`, drawing in
`ExecutionSubsystem`, blows measured by `tools/executions/blow.py`.

## Fixed limits (sneed and the coordinator; never loosen)

- Adults only. Anyone under 18, or whose age isn't known, can never be executed or targeted, by the player or by AI.
- Nothing sexual in any move, clip, line or sound. The long spear move pins the back with a foot; the spear goes in at the
  side of the back, low under the ribs, up through the chest. There is no other way in.
- Previews show clothed bodies. The player's own character never speaks, and no AI executes it.

## Who and when

- Victims: people who are downed, out cold or crawling, or knocked down with a body part at half its hit points or less. An
  enemy, never a friend, guest or prisoner (prisoners have their own system).
- Player: X beside them. A tap is the short blow, a hold (0.3 s) the long one where the weapon has one (spears; swords do the same for both so far). Elsewhere, or with a weapon that has no
  execution, X does what it always did. X
  during the move breaks it off (before the killing blow) and gives the camera back.
- AI: enemies and allies, only with no danger near. Whoever was hurt by the victim nearly always takes the long way, others
  rarely (`aiRevengeSlow`, `aiSlow`). Your own people do it on their own only out of revenge, and not often
  (`aiOwnRevengeChance`; 0 turns it off). Revenge gives +8 mood for 3 days (`TookRevenge`), to player and AI alike.
- A hit that hurts the killer breaks it off; both are free again at once.

## The way it is done (second try; sneed rejected the first film, 2026-12-24)

The first try cut two bodies' motions together and bent hands and feet to meet: "janky and awful", arms deformed, no physics.
A clipping check says nothing about whether a move looks human. So now:

1. **The killer** gives one whole recorded blow of its weapon, the very clip of normal melee, played by `BodyMotion`. Nothing is
   corrected. `blow.py` measures from the clip where the outer third of the blade comes down for a neck at each height; the
   killer walks to the one spot from which it lands, for the best of the directions in `turns` that has room for feet and blade.
   The clip is cut at `end`, the blade low and through, and the killer lingers bent over the body before it straightens.
2. **The victim of a short one** plays no part. Out cold it lies limp (Unreal's physics); awake and hurt in the body or a leg it goes on
   crawling away, and the blow leads it by the little it will have crawled. When the blade lands the sim kills it as any wound does,
   the head comes off by the usual rule, and physics has the body, with a shove along the blade.
3. **Unreal tells the sim** where a drawn neck really is (`BodyLiesCommand`), since a limp body falls its own way.

**A move made for an execution** (`man.py`) is still one whole performance. Feet, hips and back lead, arms and shaft follow; only three
things may be changed: when each moment plays, how high the raised foot lies, and the shaft, turned about the upper hand to its spot (fists closed round it: video gives open fingers; check that no wrist bends past 45 degrees). The tool
says how far each was off. If that gets large, change where the killer stands or take another clip, never the arms.

**Held down** (`pin`, `pierce`, `kill` beats): a crawler crawls until the foot lands (`pin`); from then on Unreal's physics has the body, with one
soft hold under the foot and one where the spear is in, and if it is awake its limbs struggle, weaker once it is run through. It dies as the
spear comes out (`kill`). Stopped after `pierce` it dies anyway; stopped before, it lives.

**A long one with two parts** (`victim`, `victimFrom`; sneed 2026-12-25): the victim performs too, and always the same: whoever was out cold comes to for
it with a gasp (`wake`), a crawler goes over into it as the foot comes down. Both play one clip each, made to fit: the killer's foot, hips and shaft
ride on the back of the victim's clip (`victim.py`, `drive.py`), so nothing is solved while the game runs. The victim's place eases to where
the clip has the hips, the neck staying put. At `kill` its clip stops and Unreal's physics has the body. Let go before the spear is in, it is again what it was.
It costs what two people in a melee fight cost: two clips, then one limp body.

No room for the blade beside a wall: "there is no room for it here". Nobody is dragged, turned or slid.

## The long spear made with Kimodo (trial, sneed 2026-12-25; NOT in the game yet, waits for sneed's word)

sneed: no short ones, X does only the long one; no filming for these; "the killer positions themselves walking normally, then a fluid motion
[to turn the victim], then the execution, body first, then the weapon to the point, on any body size". So three clips each, one after another:

| | killer | the one on the ground |
|---|---|---|
| walk up | the game's own walk and spear hold, untouched | lies or crawls as the game has it |
| turn over (only face up or on the side) | `ExecTurnBack`, `ExecTurnSide`: pushes them over with the foot, steps round | `ExecRollBack`, `ExecRollSide`: rolls away from the foot |
| the execution | `ExecSpearHeld` | `ExecSpearHeldVictim` |

- **Staging = the first film's** (sneed: right spear angle, sounds and blood; only the limbs were bad): the killer faces the victim's head, right foot
  planted beside the hips, left foot on the back, and the shaft slants from the right hip up toward the chest, in low under the ribs. `drive.py` holds
  it as numbers. In the game the shaft slides through the fists as the clip needs it (`GRIP`), so that the point meets the back.
- The bodies are made by NVIDIA's Kimodo (`tools/executions/kimodo.py`: set-up, licences, sentences, poses), 15 to 40 s a try in the cloud. It gets a few
  poses of ours and fills in the rest, so the staging stays and the body moves as a whole. Take several tries, keep the best.
- **Kimodo wrings whoever lies down:** its joints are in the right places, but single bones are turned up to 180 degrees about themselves (sneed: "all
  contorted"). `man.untwisted` builds every turn again from the joints. Never use a made clip of a lying person without it.
- What it doesn't know, our tools add: thumbs toward the point, straight wrists, elbows that bend about their own axis (`drive.py grip`), eyes on the
  work (`man.look`), a foot lifted over a leg in the way (`turn.py`), hands and feet that lie on the ground (`roll.py laid`), a slack end (`victim.py`).
- **The body rule** (`scene.py`; the game needs the same): people are thicker than the recorded man, so from the skin itself the trunk is lifted onto the
  ground, the face held off it, the legs let down from the hip; the hands go where the clip has them, the killer's foot onto this very back.
- Every clip begins on the last pose of the one before. `scene.py` strings them together; `blowfilm.py --scene back|side|front --who killer,victim
  [--close]` films it with blood (`gore.py`), `cut.py` adds the first film's sounds.
- **No film goes out before these pass:** `python3 tools/executions/wrung.py` (how far neighbouring bones are twisted against each other and how much is
  left of waist, knees, elbows, shoulders, every frame, slight to huge) and `blowfilm.py --clear` (how near the bodies come). Then stills
  from close by, of the victim too: measured alone, "no clipping" was also true while foot and spear came down beside the body.

## All the long ones (round 3, sneed 2026-12-26; films only, NOT in the game yet)

sneed: "with my way where hes behind etc theres no clipping", "all the other execution varieties", "good fluid natural non jarring motions", "be
cognisant of wings / tails", dead bodies "weighted ragdoll ... relaxed arms joints".

| Kind of weapon | Act | What happens |
|---|---|---|
| Spear, pila | `spear` | stands behind, beside the hips, one foot on the back; in low under the ribs, up through the chest; dies as it comes out |
| Two-handed sword, plasma sword | `slash2` | pulled up to the knees by the collar, one sweep through the neck |
| Two-handed axe, breach axe | `axe2` | on the knees, the head pushed down, one chop |
| Two-handed hammer, Zeus hammer | `blunt2` | thrown onto the back, the hammer down on the face through the raised hands |
| One-handed sword, knife | `slash1` | a knee on the back, the head pulled up by the hair, the blade to and fro; the head is held up and tossed |
| One-handed axe | `axe1` | a foot on the back, three chops |
| Club, mace | `blunt1` | a knee on the back, a hand on the neck, five blows on the side of the head |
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

## Weapons

- **Two-handed swords** (`Motion_Exec_Sword`, made by `tools/executions/sword.py`): the first cut of the longsword's string. sneed found the
  leg stiff, so the hips now sink with the wind-up and drop into the blow, and the rear foot steps round to a stand with both knees bent.
- **Spears** (`Motion_Exec_SpearLong`, made by `tools/executions/spear.py`): one whole filmed performance (`SpearFinish`). He steps up, sets a
  foot between the shoulder blades, raises the spear, drives it in beside the spine low under the ribs with his weight, stays on it, draws it out
  and goes back to his guard. Held (`Motion_Exec_SpearHeld`, 8.6 s) he treads the crawler flat, stands on them while they push up twice, leans in
  harder each time, drives it in, stays on it while they claw at the ground, and draws it out. He begins and ends on the feet of the spear stance, so nobody shuffles first. The ikwa is too short for it.

The other kinds: "All the long ones" above. **No gun
executions** (sneed: "we dont need those"). A weapon gets its blow by kind (`kinds`), so a new two-handed sword needs nothing.

To add a kind: pick a whole melee clip that ends low, add it to `ExecutionMoves.json` (`clip`, `reach`, `length`, `end`, `linger`, `turns`, `beats`), run
`python3 tools/executions/blow.py --write`, then look at it with `blender -b -P tools/executions/blowfilm.py -- <folder> --victim out|crawl|held` (`--clear` measures instead how near legs and spear come to the other body), from the
side at the moment of contact too. If it lands badly pick another clip or spot; never bend an arm.

## Drawing

- `WeaponDrawSubsystem`: during a spear one the shaft runs through both fists as steep as they hold it, the upper hand slid down it.
- `ExecutionSubsystem`: blood, a pool and a shake as the blade lands, the shove (`PushRagdollAt`), the head let drop, camera, X key.
- The victim's face shows fear and its voice begs, defies or stays silent, by person (`begs`, `defies`: women, men), wordless, in
  the voice of its race.
- Camera (player's own only): picks the clearest of 48 views, cuts to another if something gets in the way. `Execution.Camera 0` turns it off.
- Smoke `executions`: sword, spear and spear held, each on one out cold and one crawling, every frame saved so that sneed can watch it as a film.
