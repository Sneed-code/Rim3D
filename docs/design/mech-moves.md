# The Remnant's own moves, the last machines and their commanders

sneed 2026-12-23: the machines RimWorld has and we lacked, and machines really using their slam, throw, ram and the rest.
Numbers from the RimWorld wiki (each def's `note` names the page and day); ours are marked `ours`.

## Moves (MechMoves.h, SimMechMoves.cpp)

A machine's def has a `moves` list, most wanted first. A move is a clip, a kind, and when it strikes; the sim times the blow to the
clip (`strikes`, seconds), carries the body, and `ThingView.mechMove` tells Unreal which clip to play. A new move is one line of data.

| Kind | What it does | Who |
|---|---|---|
| hit | one or more blows, each at its own time | striker and sentinel kick, reaper combo and heavy blow, breacher stab |
| area | everybody in reach, or in an arc before it | juggernaut slam and claw sweep, bastion leg swipe, disruptor arc, furnace fire burst |
| grab | seizes at the first time, throws at the second | juggernaut |
| ram | runs straight on, hurls whoever it meets | centroid, borer, disruptor |
| leap | springs and strikes where it lands | scorcher |
| away | springs back from somebody at its throat | dragoon, regent |
| dodge, parry | steps out of a gun's line; turns a blow on its way | trooper and reaper; reaper |
| shell | aims long at one spot, then fires its `weapon` there: whoever walks off is safe | furnace |
| brood | lets out small machines | matriarch |
| raise | puts dead machines back on their feet | regent |

Fields: `minRange`, `maxRange`, `foes` (how many must be near), `seconds`, `cooldownSeconds`, `charges`, `damage`, `penetration`,
`damageDef`, `radius`, `arc`, `weapon`, `makes`, `count`. A stunned or downed machine drops its move. Machines that shoot still keep
their distance: their close moves are for whoever gets to them. Saved in section `mechMoves`. Event `MechMoveStruck` at each blow.

## The machines

| Ours | RimWorld | In a line |
|---|---|---|
| searer | tesseron | thin two-legged; a burning beam that passes domes and sets alight |
| gazer | cyclops | an eye on four legs; stares four seconds, then burns five times a second |
| furnace (commander) | diabolus | a cannon that winds up 7.5 s and removes what stands at the spot; a burst of fire when it is crowded |
| matriarch (commander) | war queen | six legs, a lit belly; three spikers every 15 s, 24 in all |
| spiker | war urchin | dies by itself after 250 s |
| regent (commander) | apocriton | raises the dead within 10 m (30 charges), leaps out of melee, its thoughts weigh on everybody's mood; when it dies every machine stops for 20 s |

The searer and the gazer come in ordinary raids and clusters; commanders and spikers never do (`race.neverRaids`).

## Calling a commander

A binder calls one from the powers panel (command `StartThreat`, kind `CallBoss:<def>`; `Boss:<def>` without asking, for tests).
Furnace first, the matriarch after a furnace has fallen, the regent after a matriarch. It drops near the colony with an escort that
grows with each call (`Rules/BossRules.json`, 8 waves each). Beaten, it leaves its chip: signal chip, powerfocus chip, nano structuring
chip. The vats grow the searer, the furnace (two signal chips) and the matriarch (one nano structuring chip) for a binder.

## Models (tools/remnant_mechs)

Ours, by script: `war.py` (faceted hulls, armour plates, walking legs, one `dress()` rule for small detail, `endcap()` for hull ends),
one short file a machine, `moves.py` for the walks and falls. Paint, skeleton and motion checks are those of `tools/worker_mechs`
(`run.py` runs them on these files). 4096 px sheets, 2048 for the spiker.

    blender -b --factory-startup -P tools/remnant_mechs/run.py -- paint.py <machine> <out> <scans> 4096
    blender -b --factory-startup -P tools/remnant_mechs/run.py -- rig.py <machine> <out>
    python3 tools/remnant_mechs/wire.py <out>      # clips, strike times, sounds, measured hit shapes into the game's data

Sounds are borrowed from the machine nearest in size, timed to these clips. The finished `Mech_*` folders belong in `Rim3D_Codex`.

## Left

No voices of their own. The matriarch's 4 m belly shares one 4096 sheet with the rest of it, so it is softer close up than the small
ones. A low shield lets thrown grenades through.
