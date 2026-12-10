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
- **Thinning.** Every `fadeEvery` (64) ticks a cell loses `toxFade` (3) or `smokeFade` (13, ours: see Smoke screens). Under a roof it thins at
  `roofedFadeFactor` (0.5, ours: the wiki gives no figure) of that pace.
- **Walls.** Rock, walls (anything that blocks movement) and closed doors stop gas; an open door lets it through.

## Smoke screens (sneed 2026-12-10)

"smoke is like tox but lasts 40 sec its a smoke screen (and pawns cannot see through it so they have to guess to shoot)".

- **How long.** `smokeFade` is 13 (ours; RimWorld's is 4): a full cell empties in 255 / 13 x 64 = 1255 steps, about 42 s
  at 1x. It thins evenly over that time and still hides what is behind it to the end (below).
- **Sight.** `Cover::lineOfSight` adds up the smoke along the line (`Cover::smokeAlong`: each cell's density times the
  metres of the line inside it) and the line is blocked at `kSmokeSightMetres` (1.5 m of full smoke, ours). So someone
  standing in the cloud right next to you is seen; one behind the 10 m screen or deep in it is not, even when the cloud
  has thinned to a fifth. Every sight check in the sim goes through it: noticing enemies (stealth), choosing targets and
  firing positions, field care, hunting, room views.
- **Blind fire.** A fighter whose target is hidden only by smoke (`lineOfSight(..., throughSmoke = true)` would see it)
  still fires, at the spot it last saw the target (`KnownEnemy`), off by up to 0.8 m plus 2 cm for each step since it saw
  it, at most 3 m (`kFightBlindMissM`, `kFightBlindDriftM`, `kFightBlindMaxM`, ours). The shot is a real bullet at that
  point: it hits whoever is in its way. `FighterSystem::blindShots()` counts them. Turrets and the player are not changed
  (the player sees the drawn smoke).
- **Drawn.** Smoke cells keep about 4.5 puffs alive each (tox 3), 2.6 to 5.6 m across, from 0.6 to 2.6 m up, opacity
  up to 0.95: a wall nothing shows through. Smoke test phases `blast_smokescreen` (4 s) and `blast_smokescreen_30s`
  picture it and check the sim's sight across it.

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

- Turrets ignoring targets in smoke (they see as pawns do now, so they lose them, but don't fire blind).
- Pawns avoiding gas or fleeing it; tox packs, tox grenades, tox IED traps, rot stink, vents.
- Lung rot and the rest of Biotech's pollution.
