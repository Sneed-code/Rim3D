# Living jungle ambience (2026-12-22)

sneed (2026-12-22): keep the ambient sounds, drop the music. The ambience is now a mix chosen by rules from what is around the
ears: cicadas and night insects, frogs, wind in trees or over open ground, rain on leaves and on roofs, rivers, shores, surf,
crowds, plus single calls (frogs, geckos, gibbons, drips). It changes with the forest, the hour and the weather, goes quiet
after a shot, and no layer repeats audibly. Detail: `docs/design/soundscape.md`.

- **Sim library:** `Soundscape.h/.cpp` (reads the map and weather, no sim state, own random stream), `SoundscapeTests.cpp`,
  `Tools/soundscape` renders and measures a walk without Unreal.
- **Data:** `data/defs/Rules/Soundscape.json`, 16 new `Amb_*` cues, `assets/sound_ambience.json` (every recording, author,
  licence), cut by `tools/sounds/ambience.py`. The cut WAVs are in Git: nothing to download on the PC, no art step.
- **Unreal:** `USoundSubsystem::UpdateScape`; the `sound` smoke logs `scape_voices` and fails when it is silent.
- **Kept:** sneed's birds rule, the Insect sounds setting, silence on the title, no music, the Ambience slider.
- **Not proven in Unreal yet:** it has not been compiled on the PC, no smoke has run, and nobody has judged the mix in the game.
  `Sound.Soundscape 0` goes back to the old single bed.
