# Rules for the gun sound jobs  [Codex Astra 6.3, medium]

These add to the general Astra rules above and win where they differ. sneed wants guns that sound **strong,
impactful and real**, like a current AAA shooter: a hard close crack with body, the gun's own mechanics, and a tail
that tells you where you are. Thin synthesised pops are a fail.

## FINAL QUALITY ONLY (sneed's rule; a first attempt was rejected)
A first attempt in `v1/` took 5 minutes and is not good enough. The general rule "a complete job at slightly lower
detail beats a perfect half" does **not** apply: take the hours this needs. For every cue, listen-check by analysis:
spectrum (a shot needs real low-end body under 150 Hz and a crack above 2 kHz), envelope (sharp attack under 2 ms),
loudness spread across variations under 2 dB, and no two variations near-identical. Build mechanical event cues from
real recorded Foley in the libraries (mag drops, metal clicks, slides), layered and edited, not synthesised. You may
reuse good material from `v1/` after checking it. Write the checks as a table in REPORT.md.

## Sources (differs from the general rules: real recordings are required)
- `sounds_in/LIBRARIES.txt` lists the folders on this PC that hold the game's sound libraries (read them in place,
  copy only what you use): the game's current cues, the CC0 firearm library (`oga-firearms`, hundreds of real
  takes per gun type), `oga-gunshots`, Freesound picks, and `sources.json` naming each file's author and licence.
  Use them as raw layers.
- You **may download more** if this machine has internet: only CC0 or CC-BY recordings (Freesound HQ previews,
  OpenGameArt, Sonniss GDC bundles; not BBC Sound Effects, whose licence forbids games). Record every file you use in
  `sources.json` (url, author, licence). Never use anything ripped from a game or film.
- Build each cue by **layering and processing** (numpy/scipy, or sox/ffmpeg if installed): a transient/crack layer,
  a body/punch layer (the low thump, 60-150 Hz, short), a mechanical layer (this gun's action), and a tail. Add your
  own synthesised layers only to fill a gap (sub thump, high crack, room). Compress and saturate gently so it hits
  hard but never clips; peak -1 dBFS; no DC offset; 5 ms fades at the ends.
- Make guns sound like themselves: a pistol cracks and snaps, a battle rifle booms with a sharp edge, a heavy SMG
  thuds, a shotgun is a deep wide blast, an LMG chugs, a minigun is a tearing buzz, energy guns hum, zap and
  crack with a real air-split crack (no sci-fi laser pews), launchers thump and whoosh.

## Cue names and sets
Files: `<Cue>/<Cue>_01.wav ...`, 48 kHz 16-bit, **mono** for anything heard at a place (shots, mechanics, impacts),
**stereo** only for tails. Every gun `<G>` (the def name without `Gun_`) gets:
- `Shot_<G>` (close, 3 m: 5 variations), `ShotMech_<G>` (the action cycling, heard in first person: 3),
  `ShotTailOut_<G>` (outdoor tail, open jungle, 1.5-3 s, stereo: 3), `ShotTailIn_<G>` (indoor room slap and short
  reverb, 0.6-1.2 s, stereo: 3), `ShotDistant_<G>` (100-400 m: low-passed, softer crack, longer echo: 3),
  `ShotFar_<G>` (1-2 km: a dull thump and rumble: 3), `Dry_<G>` (empty click: 3), `Last_<G>` (the extra ping or
  lock-back clack of the last round, where the gun has one: 2).
- One cue per **gun event** the gun's animations use (see the job list): `<G>_<Event>`, for example
  `AssaultRifle_MagReleased`, `AssaultRifle_MagFree`, `AssaultRifle_MagSeated`, `AssaultRifle_HandleBack`,
  `AssaultRifle_HandleRelease`: 3 variations each, recorded close and dry (the game adds the room).
- Automatic guns: shots must stack cleanly at their rate of fire (test by rendering 2 s of full auto at the job's
  rate into `preview/<G>_auto.wav` and listening for phase smear); make the tail start only after the last shot.
- Previews: `preview/<G>_demo.wav` per gun: 3 single shots, a burst, a dry click, a full reload in event order with
  realistic gaps, then the distant shot. sneed judges by these.

## Deliver
The cue folders, `sources.json`, `cues.json` (every cue: files, length, peak, loudness in LUFS-S, and which events it
answers), `preview/`, `REPORT.md` (max 40 lines), `scripts/`. No models in a sound job.
