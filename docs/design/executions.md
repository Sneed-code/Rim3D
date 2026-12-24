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
- Player: X beside them. A tap or a hold (0.3 s): the same blow until there is a longer one. Elsewhere, or with a weapon that has no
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
2. **The victim** plays no part. Out cold it lies limp (Unreal's physics); awake and hurt in the body or a leg it goes on
   crawling away, and the blow leads it by the little it will have crawled. When the blade lands the sim kills it as any wound does,
   the head comes off by the usual rule, and physics has the body, with a shove along the blade.
3. **Unreal tells the sim** where a drawn neck really is (`BodyLiesCommand`), since a limp body falls its own way.

**A move made for an execution** (`man.py`) is still one whole performance. Feet, hips and back lead, arms and shaft follow; only three
things may be changed: when each moment plays, how high the raised foot lies, and the shaft, turned about the upper hand to its spot (fists closed round it: video gives open fingers; check that no wrist bends past 45 degrees). The tool
says how far each was off. If that gets large, change where the killer stands or take another clip, never the arms.

**Held down** (`pin`, `pierce`, `kill` beats): a crawler crawls until the foot lands (`pin`); from then on Unreal's physics has the body, with one
soft hold under the foot and one where the spear is in, and if it is awake its limbs struggle, weaker once it is run through. It dies as the
spear comes out (`kill`). Stopped after `pierce` it dies anyway; stopped before, it lives.

No room for the blade beside a wall: "there is no room for it here". Nobody is dragged, turned or slid.

## Weapons

- **Two-handed swords** (`Motion_Exec_Sword`, made by `tools/executions/sword.py`): the first cut of the longsword's string. sneed found the
  leg stiff, so the hips now sink with the wind-up and drop into the blow, and the rear foot steps round to a stand with both knees bent.
- **Spears** (`Motion_Exec_SpearLong`, made by `tools/executions/spear.py`): one whole filmed performance (`SpearFinish`). He steps up, sets a
  foot between the shoulder blades, raises the spear, drives it in beside the spine low under the ribs with his weight, stays on it, draws it out
  and goes back to his guard. He begins and ends on the feet of the spear stance, so nobody shuffles first. The ikwa is too short for it.

Nothing else until sneed has judged the spear. **No gun
executions** (sneed: "we dont need those"). A weapon gets its blow by kind (`kinds`), so a new two-handed sword needs nothing.

To add a kind: pick a whole melee clip that ends low, add it to `ExecutionMoves.json` (`clip`, `reach`, `length`, `end`, `linger`, `turns`, `beats`), run
`python3 tools/executions/blow.py --write`, then look at it with `blender -b -P tools/executions/blowfilm.py -- <folder> --victim out|crawl`, from the
side at the moment of contact too. If it lands badly pick another clip or spot; never bend an arm.

## Drawing

- `WeaponDrawSubsystem`: during a spear one the shaft runs through both fists as steep as they hold it, the upper hand slid down it.
- `ExecutionSubsystem`: blood, a pool and a shake as the blade lands, the shove (`PushRagdollAt`), the head let drop, camera, X key.
- The victim's face shows fear and its voice begs, defies or stays silent, by person (`begs`, `defies`: women, men), wordless, in
  the voice of its race.
- Camera (player's own only): picks the clearest of 48 views, cuts to another if something gets in the way. `Execution.Camera 0` turns it off.
- Smoke `executions`: sword and spear, each on one out cold and one crawling, every frame saved so that sneed can watch it as a film.
