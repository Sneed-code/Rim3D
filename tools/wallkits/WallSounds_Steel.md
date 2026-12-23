# WallSounds_Steel: sounds for riveted steel walls (Codex Astra 6.3, reasoning HIGH)

You are making a SET OF GAME SOUND EFFECTS (no 3D model) for Rim3D, a realistic 3D colony survival game in Unreal Engine
5.8. Work only inside the current folder, with Python (numpy, scipy, soundfile/wave). Make every sound yourself by
**physically based synthesis** (modal synthesis of plates and bars with real steel material properties, contact/impact
models, filtered noise for tearing and scraping, granular debris, convolution with impulse responses you synthesise):
no downloaded or recorded audio. Keep your scripts in the folder so the set can be remade.

## The object
A wall made of a **2 cm (20 mm) thick steel plate** (1 m, 2 m or 3 m wide, 3 m tall), riveted to a **thin 50 mm steel
frame** behind it. Being shot, hit and torn apart in a war; pieces (plate fragments 10-60 cm, rivets, frame bits) fly off
and land on different ground. Mostly heard outdoors at 2 to 40 m.

## Sounds (folder per cue, files `<Cue>/<Cue>_<n>.wav`; n from 1)
| cue | how many | what |
|---|---|---|
| `SteelWall_Bullet` | 8 | a rifle/pistol bullet striking the 20 mm plate and stopping: hard sharp crack/smack, short bright metallic ping, then the big plate's low ring decaying (0.5-1.5 s); vary calibre feel and where on the plate (near a rivet line rings shorter) |
| `SteelWall_Ricochet` | 4 | the bullet glancing off: impact crack then the classic whine/whizz zipping away (Doppler) |
| `SteelWall_Pierce` | 4 | a heavy round punching THROUGH: harsh crunch-punch, tearing burr, plate shudder |
| `SteelWall_Blunt` | 5 | a sledge, club or fist-of-a-mech blow: deep heavy BONG/boom of the whole panel, rivets and frame rattling, long low ring |
| `SteelWall_Blade` | 4 | a sword or axe edge hitting and scraping: clang with a gritty scrape |
| `SteelWall_Tear` | 4 | the plate tearing loose: screeching groan, metal ripping, 2-5 rivets popping like shots, the sheet bending |
| `SteelWall_Collapse` | 3 | a section of steel wall giving way and crashing down: big crash of plates and frame, clatter, settling scrapes (2-4 s) |
| `SteelWall_Creak` | 3 | a damaged hanging sheet groaning and creaking under its own weight (1.5-3 s) |
| `SteelDebris_Dirt` | 4 | a steel plate fragment (5-20 kg) landing on dirt/earth: dull heavy thud, little ring (soil damps it), one small bounce |
| `SteelDebris_Stone` | 4 | the same landing on stone/concrete/rock: hard clank, bright ring, a bounce and a skitter |
| `SteelDebris_Metal` | 4 | landing on other steel (a metal floor or other debris): loud clang, both pieces ringing |
| `SteelDebris_Wood` | 4 | landing on a wooden floor: hollow knock-thud with some metal ring |
| `SteelDebris_Small` | 6 | small bits (rivets, bolts, finger-sized shards) raining and tinkling onto hard ground and each other |

## Technical
- WAV, 48 kHz, 16-bit PCM, MONO. Each file trimmed: the attack within 5 ms of the start, natural decay to silence at
  the end (fade the last 30 ms), no clipping, peaks normalised to -1 dBFS, loudness consistent within a cue.
- Realism first: real steel plate modes (a 20 mm plate rings LOWER and SHORTER than thin sheet: think deep "bonng",
  not a tin can), believable contact transients (the crack of a bullet is very short and broadband), some distant
  outdoor early reflections (a little ground bounce, no cathedral reverb), variation between takes (pitch, damping,
  number of rattles, timing) so repeated hits don't sound identical.
- Listen to your own work by analysis: make `spectrogram_<Cue>.png` for each cue (all takes stacked) and check durations,
  peaks and that takes differ. Do at least one improvement pass where you compare against what real recordings of steel
  plate impacts sound like (describe in the README what you changed).
- Deliver `sounds.json` (`{cue: {"files": [...], "seconds": [...], "peakDb": [...]}}`), all the spectrograms,
  `contact_sheet.jpg` (the spectrograms in a grid, quality 85, at most 2400 px wide), and `README.md` (method, what each cue
  is, anything not finished).
