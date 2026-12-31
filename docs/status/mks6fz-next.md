# The pack after the small one (branch mks6fz-next)

Sits on the small pack (mks6fz-small). Joined 12-31. Not compiled in Unreal yet, no online run yet.

| Branch | What it brings |
|---|---|
| fw4a14 | shadowbolt, frost nova; feet frozen to the ground; one rule for how long anything holds a body by its weight |
| y1j3te | flurry of blows with bare hands; the guard, and when the AI puts it up |
| ofs4t2 | crushing wave: water that flows for real |

**Slots and bar places:** shadowbolt 30/32, frost nova 31/33, flurry 32/34, guard 33/35 (Pause), crushing wave 34/36 (Scroll Lock). 36 places in all.
**Casting moves:** nova 21, shadow 22, ward 23, cover 24, tide 25 (`CastMotion.h`, `tools/spellfx/casting.py`, `tools/melee/arts.py`).
**Settled in the join:** both of two branches had taken the developer command's `z` for themselves: enemies who cast keep `z`, "everybody guards" is `aimX`.
A guard held up in front stops a frost nova's ice, a crushing wave and a shadowbolt's shove as it stops a shockwave (unit test in HandArtsTests).
Nobody starts a move in the middle of an execution. Frozen feet: no flurry, dash or leap, but a guard. In the master menu "least", "heavy", "high", "wide"
and "breaks" mean different things for these spells, so they have names of their own there (`Guard/least` and so on).
The wave's and the flurry's sounds were not in `assets/pc_files.txt` and not watched by their art step: both added, and a test says so from now on.

**Found by playing it in the cloud:** the AI turned its guard towards the spot a wave or shockwave would run over, so its back was to the water: it looks to where
it comes from now (`GrenadeDanger::rushes`). In the smoke the targets of shadowbolt, frost nova and wave belonged to the colony and were spared: raiders now, who hold still.

**PC files:** `ofs4t2/Spell_Sounds_Wave.tar.gz` and `y1j3te/sounds/Martial_Sounds_1.tar.gz` into Rim3D_Codex\_backlog; `Mocap/clean/Flurry`.
**Art steps:** belt-art, spell-art, mind-art, blizzard-art, wave-art, astra-gun-sounds, and the one that takes in `assets/animations.json`.
**Smokes to add by hand:** `spells melee gore hud executions`

**Joined 12-31, 11:30pm: hitstop, late jump, light ripples in water** (e0jids 605b82148). Settled: the flurry stops both only at its last kick (.06 s, "stop" in its numbers); save sections commands 18, parkour 3, hitstop 1 meet nobody else's; the duel tool writes "stood still for a blow" as its last column (stage.py reads column 23). On the PC: art step water-art runs again, no new files. Smokes to add by hand, besides those above: `jump parkour pool water flood`; their new checks only record.

**Joined 12-31, midnight: Thalassa can be broken** (iokg7y 9be10fecc). The crushing wave, shockwave, blast wave, singularity and meteor break the city too (unit test in CityDamageTests), and a player who spares buildings spares the city. PC: `mks6fz-next/city-district-add/part-41-0.bin` on top of the small pack's parts, then art step district-art once. Smokes to add by hand: `district devtravel`; its new phase devtravel_break has never run.

**Joined 1-1: Thalassa's new centre** (vfermz b3995b52c: glass and mega towers, moving screens, a raised floor for people on foot, new roads and pavements in the whole city). PC: `mks6fz-next/city-district-add/part-42-0.bin` to `part-42-9.bin` and part-41-0.bin, then art step district-art ONCE (new master material M_DistrictRoad). The three pictures T_EstateSheet_* are in no list of the packs: they come with ATLAS (project files pack-reading/city-estate-sheet), look that they lie in Rim3D_Codex/CityDistrict before the step. Look at: roads and pavements everywhere, the screens, frame time.
