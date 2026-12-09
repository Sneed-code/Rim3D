# Smoke and tox gas

Code: `ColonySim/Gas.h`, `Private/Gas.cpp` (the layer); Unreal draws it in `UBlastFxSubsystem::UpdateGas` and
`SpawnGasBurst` ([blast-draw.md](blast-draw.md)). Tests: `Tests/GasTests.cpp`. Data: `GasRules` in
`data/defs/Rules/GasRules.json`, `explosion.gas` on Projectiles defs, the `ToxGasExposure` hediff, `apparel.stopsToxGas`
and `equippedStatOffsets.toxicEnvironmentResistance` on gear. sneed 2026-12-09: "add tox smoke to the tox gun".

## The layer

RimWorld 1.4's gas: each ground cell holds a density of **smoke** and of **tox gas**, 0 to 255 (100%), in a sparse map,
so only cells with gas cost anything. Ground level only, like fire. One sim step counts as one RimWorld tick here (as
combat counts warm-ups and cooldowns), so the gas lives and spreads at the pace of a fight.

- **Release.** A blast whose projectile def has `explosion.gas` (`"ToxGas"` or `"Smoke"`) fills every open cell in its
  radius, reachable from the blast without crossing a wall, to `explosion.gasDensity` (255). What doesn't fit (cells
  already full) is pushed on to the nearest open cells, up to `overflowReach` (40) cells out. The toxbomb launcher's shell
  (radius 1.9, the wiki) and the smoke launcher's shell (4.9) release gas; both do no damage, so `CombatSystem::explode`
  sends only their Explosion event (with the shell as `struckDef`) for the gas, the look and the sound.
- **Spreading.** Tox gas only: each cell averages its density with a random open neighbour that holds less, once every
  `diffuseEvery` (32) ticks, staggered by cell so the cloud creeps, while it is over `diffuseMin` (17, 6.66%). Smoke stays
  where it was put.
- **Thinning.** Every `fadeEvery` (64) ticks a cell loses `toxFade` (3) or `smokeFade` (4). Under a roof it thins at
  `roofedFadeFactor` (0.5, ours: the wiki gives no figure) of that pace.
- **Walls.** Rock, walls (anything that blocks movement) and closed doors stop gas; an open door lets it through.

## Breathing it

Every `effectEvery` (60) ticks, for each living pawn on the map:

- **Irritation:** the `ToxGasExposure` hediff (Environment class) at the tox density where it stands: mild under 20%
  (pain +10%, sight -10%, breathing -15%), moderate under 50% (+15%, -25%, -30%), severe above (+25%, -40%, -60%), the
  wiki's stages. Never deadly by itself. Out of the gas it falls by `exposureFadePerCheck` (0.25, ours) a check. A worn
  gas mask (`apparel.stopsToxGas`) stops it; animals feel none of it (`animalIrritation` 0).
- **Poison:** toxic buildup (`ToxicBuildup`, the same hediff as toxic fallout) of `buildupPerTick` (0.00037) per tick at
  100% gas, so 100% buildup (death) in about 45 RimWorld seconds of thick gas (the wiki's test), times one minus the pawn's
  toxic environment resistance (worn gear's `equippedStatOffsets.toxicEnvironmentResistance`: a gas mask's 0.8). Animals
  take it too. Buildup recovers as it does after fallout (DisasterSystem, 10% a day).
- **Machines** (`race.mechanical`) are immune.

Environment hediffs now add their stage's `painOffset` to pain (only `ToxGasExposure` has one).

## Saves, snapshot, events

The section "gas" (version 1) keeps every cell's densities and the count of releases; the state hash covers them.
`Snapshot::gas` lists the cells with gas (`GasView {cell, smoke, tox}`), rewritten when `Gas::changes()` moves.
`ExplodeCommand` takes an optional `projectile` (a Projectiles defName) so a dev blast can be a gas shell ("commands"
section 14 saves it).

## Drawn

`UBlastFxSubsystem::UpdateGas` keeps puffs of the smoke flipbook alive over each gas cell within 250 m of the camera,
about two per full cell, fewer as it thins: sickly yellow-green and heavy for tox gas (it hugs the ground), grey-white
and lifting a little for smoke, drifting a little with the wind, each a slow stretch of the flipbook's middle frames so
the cloud churns gently. A gas shell's burst (`SpawnGasBurst`) is a small pop, casing bits and gas jetting out low along
the ground and billowing up; no fireball, scorch, crater, debris or thrown bodies, and only a small camera thump. The
clouds take at most 60% of `Blast.MaxSprites`. `Blast.Gas 0` hides them.

## Not yet

- Smoke lowering the hit chance of shots through it (RimWorld: smoke blocks turrets' targeting and cuts accuracy).
- Pawns avoiding gas or fleeing it; tox packs, tox grenades, tox IED traps, rot stink, vents.
- Lung rot and the rest of Biotech's pollution.
