# Tank_Sounds: sound effects for the Bulwark main battle tank  [Codex Astra 6.3]

THIS BRIEF REPLACES THE GENERIC 3D-ASSET BRIEF ABOVE: you are making a SET OF GAME SOUND EFFECTS, no 3D model, no GLB,
no textures. Ignore every deliverable of the generic brief; deliver what this brief lists.

The tank: a 62-tonne main battle tank (V12 diesel ~1500 hp, steel tracks, 120 mm smoothbore gun with an autoloader,
coax and roof machine guns, smoke dischargers, bolted add-on armour, some explosive reactive armour bricks). It is the
biggest machine in Rim3D, a realistic 3D colony survival game in Unreal Engine 5.8. Heard outdoors from 2 to 300 m, often
while the player rides it (third-person camera about 8 m behind). **Sounds are key for sneed: they must sound like real
recordings of a real tank, heavy, punchy and detailed, never thin, synthetic or toy-like.**

## What you start from
`raw/` holds 256 raw takes made for you with Stable Audio 3 Medium (a generative audio model): `raw/<Cue>_<a|b>_s<seed>.wav`
(44.1 kHz stereo float), and `raw/jobs.json` lists each file's prompt. They are good material but untrustworthy: some
takes will have music, voices, wrong content, clicks, noise beds, weak low end or smeared transients. Listen by analysis
(spectrograms, envelopes, onset detection, low-frequency energy, spectral flatness, a check for tonal/musical content)
and use only what really fits.

Work only inside the current folder, with Python (numpy, scipy, soundfile). Build each cue by **selecting, cleaning,
editing and layering** the best raw takes, and **add your own physically based synthesis layers** where the raw takes
are weak: sharp mechanical transients (breech blocks, hatches, latches, plate clangs, link clanks) by modal synthesis
of thick steel (E ~200 GPa, 7850 kg/m3, real plate sizes: a 25 kg hatch, a 300 kg breech block), low-frequency body for
the cannon (an N-wave blast with ground reflection, a 20-60 Hz thump, the muzzle brake's sideways bark), track link
impacts at the right rhythm for the speed (link pitch 0.15 m: about 66 link strikes a second at 10 m/s), engine firing
order harmonics (V12 four-stroke: 6 firings per revolution; idle 650 rpm = 65 Hz, drive 1500 rpm, high 2300 rpm) for the
loops. No downloaded audio. Keep your scripts in `scripts/` so the set can be remade.

## Sounds (folder per cue, files `<Cue>/<Cue>_<n>.wav`, n from 1)
| cue | how many | what |
|---|---|---|
| `Tank_EngineIdle` | 1 seamless 8 s LOOP | a 1500 horsepower V12 diesel engine of a main battle tank idling, deep throbbing rumble, turbo whistle, steady, heavy steel hull resonance, close |
| `Tank_EngineDrive` | 1 seamless 8 s LOOP | a main battle tank driving at medium speed, huge diesel engine under load, deep roar and turbo whine, steady, no tracks |
| `Tank_EngineHigh` | 1 seamless 8 s LOOP | a main battle tank at full throttle, huge V12 diesel screaming at high rpm, roaring exhaust and turbo, constant |
| `Tank_Tracks` | 1 seamless 6 s LOOP | steel tank tracks clanking and squealing at speed on dirt, track links rattling over sprockets and road wheels, rhythmic heavy metal clatter, constant |
| `Tank_TracksSlow` | 1 seamless 6 s LOOP | tank tracks moving slowly, heavy steel links clanking one by one, deep squeaks, creaking suspension, gravel crunching, steady |
| `Tank_TurretTraverse` | 1 seamless 4 s LOOP | tank turret rotating, electric hydraulic traverse motor whine, gear grinding hum, heavy metal ring bearing rumble, steady |
| `Tank_GunElevate` | 1 seamless 3 s LOOP | tank cannon elevating, hydraulic actuator hum and creak, servo whine, short |
| `Tank_EngineStart` | 2 | a main battle tank diesel engine starting up, starter motor whine, cough, huge diesel roaring to life then settling to idle |
| `Tank_EngineStop` | 2 | a tank diesel engine shutting down, rumble winding down to silence, turbo spinning down, a last shudder and metal ticks |
| `Tank_CannonFire` | 5 | 120mm tank cannon firing up close, enormous concussive boom, muzzle blast, deep chest thump, dust and debris rain, metallic recoil clank |
| `Tank_CannonDistant` | 3 | distant tank cannon shot echoing across a valley, deep boom and long rolling thunder |
| `Tank_Reload` | 3 | tank autoloader reloading the main gun: heavy breech block opening clank, spent stub casing drop, shell sliding on a tray, hydraulic rammer thrust, breech slamming shut, ready click |
| `Tank_StubEject` | 3 | a heavy brass shell casing stub dropping onto a steel floor inside a tank, clank and roll |
| `Tank_Hit_SmallArms` | 8 | rifle bullets hitting thick tank armour, sharp metallic pings and spangs, ricochets whining |
| `Tank_Hit_Heavy` | 4 | a rocket hitting a tank's armour without penetrating, huge deep metallic clang and blast, steel ringing |
| `Tank_Hit_Penetrate` | 3 | an anti tank round punching through armour, sharp crack, screeching spall inside, metal tearing, sparks |
| `Tank_Ricochet` | 4 | a large shell ricocheting off sloped tank armour, violent metallic spang and whirring whine flying off |
| `Tank_ERA` | 3 | explosive reactive armour brick detonating on a tank, sharp loud bang, metal fragments spraying |
| `Tank_PlateOff` | 4 | a heavy steel armour plate torn off and crashing to the ground, metal shriek and big clang |
| `Tank_TrackBreak` | 2 | a tank track snapping, loud metallic crack, heavy steel links whipping and clattering off the wheels, grinding |
| `Tank_CookOff` | 2 | tank ammunition cook-off, a roaring jet of fire, chain of detonations, then a huge explosion blowing the turret off, metal crash, burning crackle |
| `Tank_TurretLand` | 2 | a twenty ton steel tank turret crashing to the ground, enormous metallic thud, ground shaking, metal groan |
| `Tank_Burning` | 1 seamless 10 s LOOP | a destroyed tank burning, roaring fire, crackling, occasional small ammunition pops, metal ticking and creaking, constant |
| `Tank_EngineDamaged` | 1 seamless 8 s LOOP | a damaged tank diesel engine running rough, misfiring, knocking, coughing and sputtering, grinding, constant |
| `Tank_HatchOpen` | 3 | a heavy armoured tank hatch being unlatched and swung open, steel latch clack, hinge creak, thud against stop |
| `Tank_HatchClose` | 3 | a heavy tank hatch slammed shut and latched, deep steel clang, latch lever clack |
| `Tank_Climb` | 4 | a soldier climbing onto a tank, boots on steel armour, gloved hands grabbing metal handles, gear rattle |
| `Tank_SmokeLaunch` | 2 | tank smoke grenade launchers firing a salvo, several sharp pops and whooshes, grenades bursting into hissing smoke |
| `Tank_Crush` | 4 | a tank driving over and crushing a brick wall and wooden crates, crunching, splintering, rubble falling |
| `Tank_Brake` | 2 | a heavy tank braking hard, track squeal, hydraulic brake hiss, suspension creak |
| `Tank_Gearshift` | 3 | a tank transmission shifting gear, heavy mechanical clunk, engine revs dip then pull, short |
| `Tank_Creak` | 3 | heavy steel tank suspension creaking and settling, torsion bars groaning, metal ticks |

## Game timing the sounds must match
- `Tank_Reload` takes must each last **exactly 6.0 s** (the gun reloads in 6 s): breech opens at 0.1 s, stub drops ~0.4 s,
  shell rammed ~3.5 s, breech closes ~4.6 s, a quiet "ready" clack at ~5.8 s. They are heard from inside/near the turret.
- `Tank_CannonFire` 3-4 s: the first 5 ms must carry the blast; it should shake the player. Make a close version that
  stays clear (no smeared attack) with a long rolling outdoor tail.
- Loops cross-fade with each other by speed (idle -> drive -> high; tracks slow -> fast), so keep the engine loops in
  the same tonal family and similar loudness; the game also pitches them +-15%.
- `Tank_CookOff` 6-9 s: fire jet roar, a chain of detonations, the big blast at about 2/3 that throws the turret.

## Technical
- WAV, 48 kHz, 16-bit PCM, MONO (the game places them in 3D). Attack within 5 ms of the start for one-shots, natural
  decay, last 30 ms faded (loops: seamless, cross-faded joins with no click, no fade), no clipping, peaks normalised to
  -1 dBFS, loudness consistent within a cue (loops about 6 dB quieter than the cannon).
- No music, tonal pads, voices, beeps from the generator; no hiss beds; remove DC; high-pass below 18 Hz.
- Variation between takes of a cue (different raw takes, pitch, timing, layer mix).
- Check your work by analysis: `spectrogram_<Cue>.png` for each cue (takes stacked), durations, peaks, loop seams
  (sample-step at the join), and that takes differ. Do at least one improvement pass comparing against what real
  recordings of these things sound like (write in the README what you changed).
- Deliver the cue folders, `sounds.json` (`{cue: {"files": [...], "seconds": [...], "peakDb": [...], "loop": bool}}`),
  the spectrograms, `contact_sheet.jpg` (spectrograms grid, quality 85, at most 2400 px wide) and `README.md` (which raw
  takes each cue used, what you synthesised, what you would still improve). No GLB is needed.
