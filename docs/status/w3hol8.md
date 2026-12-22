# Living jungle ambience (2026-12-22)

sneed (2026-12-22): keep the ambient sounds, drop the music. The ambience is now a mix chosen by rules from what is around the
ears: cicadas and night insects, frogs, wind in trees or over open ground, rain on leaves and on roofs, rivers, shores, surf,
crowds, plus single calls (frogs, geckos, gibbons, drips). It changes with the forest, the hour and the weather, goes quiet
after a shot, and no layer repeats audibly. Detail: `docs/design/soundscape.md`.

- **Sim library:** `Soundscape.h/.cpp` (reads the map and weather, no sim state, own random stream), `SoundscapeTests.cpp`,
  `Tools/soundscape` renders and measures a walk without Unreal.
- **Data:** `data/defs/Rules/Soundscape.json`, 16 new `Amb_*` cues: 59 cuts (52 MB) from 40 free recordings (CC0 or CC BY).
  `assets/sound_ambience.json` lists each with its author and licence; `tools/sounds/ambience.py` cuts them. The cuts are in
  Git: nothing to download on the PC, no art step.
- **Unreal:** `USoundSubsystem::UpdateScape`; the `sound` smoke logs `scape_voices` and fails when it is silent.
- **Kept:** sneed's birds rule, the Insect sounds setting, silence on the title, no music, the Ambience slider.
- **Not proven in Unreal yet:** it has not been compiled on the PC, no smoke has run, and the mix was
  checked by measuring and by spectrogram only, not by ear (the market crowds could hold a clear word or two).
  `Sound.Soundscape 0` goes back to the old single bed.
