# Area C: hit reactions and staggers, and sliding when hit or interacting

## Goal

1. **Hit reactions**: people hit in combat (melee blows, bullets, blasts, falls) react naturally and in proportion:
   a light hit gives a quick partial flinch (upper body / the hit part, layered, the legs keep working), a strong or
   poise-breaking hit a real stagger with steps that carry the body the way the hit pushed it, a big one a knockdown.
   The direction follows the hit. sneed: reactions must **never prevent fluid attack movement and recovery**: the
   attacker's swing, follow-through and next blow are never frozen or cut by the victim's reaction, a victim with
   hyper armour (heavy attacks) keeps attacking with only a layered flinch, and a victim's own recovery from a stagger
   flows back into guard/stance/attack without a snap. No reaction may reset the body to a stance pose.
2. **Sliding**: "sometimes when a pawn interacts or is hit and they move, they slide". Find every way a pawn's place
   changes while its drawn feet do not step: hit push-back and shoves (SoulsRules `push`, `advance`, `shoveSteps`,
   `fightPushPerStep`, `shieldPushPerStep`, thrust drag), warps to a target, fight-room separation, the impale hold,
   execution pulls, interaction walk-ins and snaps to a work spot or bed or seat, carry pick-up, turn-in-place, getting
   up. For each: either animate it (a step/stagger clip whose root covers the move, or the locomotion's walk cycle
   with matching speed) or make the move ride an existing clip's root, so planted feet never skate.

## You own

- Flinch/Stagger/Knockdown/GetUp/Executed/hit entries in `data/defs/MotionClips/MotionClips.json`; SoulsRules
  `swingReactions`, `flinch*`, `staggerClip`, `clipSwings`, `push`/shove/room numbers (keep sneed's numbers unless they
  are the cause; say so in the report).
- Sim: hit reaction and push code (`Combat.cpp`, `Fighters.cpp`, `Souls.cpp` reaction parts, `BodyMotion.h`, the
  movement code that applies pushes and warps, interaction approach/snap code in the job system) with tests.
- Unreal: `PawnActor::PlayHitReaction` and the reaction/lean code, the HitLayer in `PawnAnimInstance.cpp`,
  `DrawnHit.cpp`, the locomotion speed/stride matching in `PawnAnimInstance.cpp` (feet vs actor speed), how the actor
  follows the sim place (`PawnActor.cpp` movement smoothing), `SmokeTestHurt.cpp`, `SmokeTestFights.cpp`,
  `SmokeTestMotion.cpp`, `SmokeTestHandsOn.cpp`.
- Not attack clips (area A) and not weapon holds (area B). The settle layer (`PawnSettle.cpp`) belongs to everyone:
  change it only if a measured reaction pop needs it.

## Do

1. Inventory every reaction path (sim event -> Unreal clip or layered lean), and every place-changing path above.
2. Measure: reaction clip quality in Blender (feet planted vs root, start/end pose vs the stance it meets, does it read
   as a reaction to that direction), and for each place change: metres moved vs what the feet do (slide cm/s).
3. Fix: layered partial flinches for light hits (additive upper body on top of whatever is playing, attack included),
   full stagger clips with matching roots for poise breaks, knockdowns into the get-up-by-lying-side path. Make every
   push/warp/approach ride a stepping animation or the walk cycle at matching speed, or shorten it below what reads as a
   slide. Locomotion: the walk/run cycle's stride must match the actor's real speed (play rate or blend), including
   while strafing in lock-on and backpedalling.
4. Check the attacker is never frozen by a victim's reaction (sim: no shared hold steps unless it is an execution/
   impale by design), and that a reacting victim can still guard/dodge/attack after the reaction's own short window.
5. Smoke checks for the PC run: a slide meter (planted foot world speed) in the hurt/fights/duel smokes during hits
   and pushes, PopGuard on reacting pawns, and a check that the attacker's clip plays to its end when the victim
   reacts. Doctest tests for sim changes.

## Read also

`docs/design/body-motion.md`, `souls-combat.md` (poise, stagger, push), `health.md`/`body-health.md` (downing),
`fights.md`, `handson.md`, `pawn-carry.md`, `gait.md`, `movement.md`, `smoke-tests.md`.
