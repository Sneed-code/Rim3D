# Magnet gauntlets

sneed 2026-12-09: "a magnet in each hand (bulky sci-fi tech); when used it thrums with visible electricity and holds an
object. The object can then be fired as a projectile adhering to the laws of physics: heavy objects slower, lighter faster.
Min 5 kg, max 100 kg; 10 kg flung at 10 m/s. Physics-based damage, not overpowered. A fun spacer-tech weapon you research.
At melee range against mechs it stuns them (only once, then that mech adapts) and does damage."

## How it plays

The gauntlets are a gun (`Gun_MagnetGauntlets`, `CrashLanding.json`): research **Magnet gauntlets** (spacer, 2400, after
pulse-charged munitions and the multi-analyzer), make them at the machining fabricator (plasteel 40, copper 30, 2 advanced
components). One trigger does three things, picked by the sim (`SimMagnet.cpp`, called from `CombatSystem::launch` through
its magnet hook, so the player's trigger and fighters' shots use the same path):

1. **Holding something: fling it.** It flies as a real projectile (`Magnet_Fling`, drawn as the object itself, tumbling).
2. **A pawn within 2.2 m in front: shock it** (12 blunt). A machine (mechanoid race) is **stunned 5 s the first time**
   and gets `MagnetAdapted`: later shocks only hurt it.
3. **Otherwise grab** the item of 5 to 100 kg nearest the crosshair (player, within 2.5 m of it, up to 10 m away) or
   nearest the shooter (AI). A heavier stack gives up as much as one grab can carry (at most one stack); lighter ones are
   refused. The held thing floats before the palms in arcs of lightning (`FightSubsystem::UpdateMagnetFx`), humming.

Downed, unarmed or off the map: the held thing drops. Saves keep holds, flights in the air land where they are.

## Physics

One magnetic energy for every fling, E = 500 J, so v = sqrt(2E/m): **5 kg at 14.1 m/s, 10 kg at 10 m/s, 100 kg at
3.2 m/s**. Damage scales with momentum relative to 10 kg at 10 m/s (100 kg m/s): factor = p / 100, so 5 kg hits at 0.71x,
10 kg 1x, 100 kg 3.2x of the projectile's 24 blunt (12 after the ranged -50%). A 100 kg fling is slow (easy to dodge, 2.5 s
cooldown, short range) and only then hits like a heavy rifle round; nothing is one-shot. Constants in `Magnet.h`.

## Sounds and art

Cues `Magnet_Equip/Grab/Hold (loop)/Fling/Flyby/Shock` and impacts by what hit: `MagnetHit_Metal/Stone/Wood/Soft/Crate`
(Stable Audio 3 Medium on sneed's PC, prompts `tools/sounds/magnet_pod_prompts.json`). Model: Neon (brief
`tools/neon_assets/Gun_MagnetGauntlets.md`), both gauntlets in one gun mesh (`assets/guns.json`), the left one placed
0.34 m to the left at prep (`placeGroup` in `assets/codex_art.json`, the brief had it on the wrong side); the rotors spin
while firing. Hold `Hold_Magnet`: open hands, palms forward.
