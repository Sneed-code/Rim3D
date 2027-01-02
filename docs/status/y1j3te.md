# Flurry of blows and guard (branch y1j3te, 2026-12-31)

On the small pack (mks6fz-small), for the pack after it. No PR of its own. sneed asked for both on 2026-12-31. How they work: [martial-arts.md](../design/martial-arts.md)
"Flurry of blows", "Guard"; the wall: [field-bubble.md](../design/field-bubble.md) "A wall".

- Done: both moves in the sim (`MartialHands.cpp`), the AI's guard (`SimGuard.cpp`, `GuardSense.cpp`), drawing, keys, icons, numbers in the ability number menu, developer tick "Every fighter knows the guard".
- **Never compiled or seen in Unreal.** uecheck and simcheck are clean.
- sneed's numbers: flurry 20 focus, 20 s, 1.1 s, two punches, kick, punch, high kick, kicks 1.5 times a punch; guard 10 focus, 12 s, 2 s, 100 damage, front only. Ours: how far the wall reaches round (60 degrees each way, so that it ends at their sides), how far off the flurry still closes in, how hard each blow shoves.
- Second round after sneed's look at the rough film: the flurry's clip is new (whole body, straight punches, overlapping), the struck one covers up, the wall is narrower. The arms that never punched in the first film were partly a fault of the film: tools/melee/arts.py laid the guard's arms over the flurry.
- Tests on Linux 2026-12-31: all four unit quarters and the 50 simulated games pass, but for one stopwatch check (LooseJointTests "a heap of limbs stays cheap", 65 ms against 60 on a slow cloud machine; that code isn't touched here). No online run yet (machines were busy), so no Windows build.
- Newest film: project files y1j3te/flurry_guard_rough_3.mp4.
- No enemy knows the guard by itself yet: give `Guard` to a kind of fighter and the AI uses it.
- Slots 32 and 33, bar places 34 and 35 (keys Num +, Pause); shadowbolt and frost nova have places 32 and 33, crushing wave slot 34 and place 36 (Scroll Lock). Joining: no two may share one. Save section "martial" is 2.
- `AbilitySystem::find(DefId)` was missing in the small pack and is added here; if the pack adds it too, keep one.
- On the PC: one new clip, `Mocap/clean/Flurry` (`assets/pc_files.txt`), taken in by the art step that reads `assets/animations.json`; sounds `y1j3te/sounds/Martial_Sounds_1.tar.gz` for `astra-gun-sounds`. Smoke `spells`, phases spells_flurry and spells_guard (they only record).
- Look at first on the PC: feet in the flurry on a small and a huge body, the high kick at a giant, the struck one's arms (bare and with a gun), the wall close up at night, the put-away weapon coming back.
- Films without Unreal: `tools/melee/arts.py` scenes flurry, chase, guard; `tools/melee/wall.py` draws the wall by the game's shader.
