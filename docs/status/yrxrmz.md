# Bulwark main battle tank (2026-12-15)

sneed 2026-12-15 asked for the large main battle tank in his picture, made by Codex Astra 6.3 (medium), with sounds,
destruction, smoke, movement, reloading, random armour plate variants and colour schemes, stats, built at the vehicle
yard, and weight. Sim: tracked driving (turns on the spot, pulls away within 60°, backs up straight), turret at 40°/s,
120 mm main gun loading a round in 6 s, coax, smoke salvos, heavy armour (bullets scratch it), crippled engine, cook-off
with the crew bailing out, crushing walls/trees/people by weight, resupply on a yard or pad; research Armoured vehicles
and the bill at the workshop's gantry crane, whose vehicle yard (`starPort.yard`) is the bay under it. Unreal: plate
variants, colour schemes and burnt wreck textures, instanced track links, wheels with their tracks, recoil, hull rock,
hatches, antennas, exhaust, damage smoke and fire, plates and turret thrown, every tank sound; smoke `tank`. The gun
pitch role now reads the sim's radians (it was taken as degrees, so ground gun turrets barely elevated).
This branch stacks on the star port branch (pijurp). Detail: `docs/design/tank.md`.
