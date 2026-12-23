# SP_Sounds: sound effects for the star port  [Codex Astra 6.3]

THIS BRIEF REPLACES THE GENERIC 3D-ASSET BRIEF ABOVE: you are making a SET OF GAME SOUND EFFECTS, no 3D model, no GLB,
no textures. Ignore every deliverable of the generic brief; deliver what this brief lists.

You are making the sound effects for the **star port** of Rim3D, a realistic 3D colony survival game in Unreal Engine
5.8. `concept.png` in this folder shows it: a 16 x 16 m concrete landing pad (2 x 2 m slabs, raised concrete kerb
rim, steel edge angle, lamp boxes) with a sci-fi control and fabrication building along one side (heavy steel clad
walls, big 20 mm glass windows, a heavy hinged steel door with a porthole, a ribbed steel roller door, steel roof with
a spinning radar, satellite dish, antenna mast, twin-fan AC unit, server racks and consoles inside, a fabrication bench
where colonists build and repair aircraft). It is built piece by piece by colonists, shot and blown apart in raids and
falls down in pieces. Heard mostly outdoors at 2 to 40 m, sometimes from inside the building (small steel room,
short bright early reflections, no cathedral reverb).

Work only inside the current folder, with Python (numpy, scipy, soundfile/wave). Make every sound yourself by
**physically based synthesis**: modal synthesis of steel plates, beams, pipes and sheet (real material properties:
steel E ~ 200 GPa, density 7850 kg/m3; concrete E ~ 30 GPa, 2400 kg/m3, heavy damping; 20 mm glass E ~ 72 GPa, 2500
kg/m3), fracture as cascades of micro-impulses, granular synthesis for debris and gravel, filtered noise for air,
motors, scraping and dust, convolution with impulse responses you synthesise. No downloaded or recorded audio. Keep
your scripts in `scripts/` so the set can be remade.

## Sounds (folder per cue, files `<Cue>/<Cue>_<n>.wav`, n from 1)
| cue | how many | what |
|---|---|---|
| `SP_Build_Concrete` | 4 | building a pad slab or kerb: shovel scrape in wet concrete, concrete pouring from a chute, a vibrating poker burst, trowel strokes (each 2-4 s) |
| `SP_Build_Rebar` | 4 | rebar being laid and tied: bars clanking down, wire tie twists, a tap with a hammer (1.5-3 s) |
| `SP_Build_Steel` | 5 | wall/roof frame and cladding being fitted: impact wrench bursts, bolts, a panel set into place with a deep steel thunk, rivet gun (2-4 s) |
| `SP_Build_Weld` | 4 | arc welding crackle and sizzle with a short pause and slag chip taps (3-5 s, may be looped by the game) |
| `SP_Build_Glass` | 3 | a 20 mm window pane set into its steel frame: glass touching steel, gasket squeak, clamps tightened |
| `SP_Build_Done` | 3 | a piece finished: a last heavy bolt torqued, a final clank and a short settling creak |
| `SP_Fab_Work` | 1 | seamless 10 s loop: work at the aircraft fabrication bench: robotic arm servo whines, a small grinder, ratchet clicks, metal parts set down, a hiss of an air line |
| `SP_Fab_Done` | 2 | an aircraft finished on the pad: a pneumatic hiss, a heavy clamp released, a power-up whine of its systems settling to idle (3-4 s) |
| `SP_Repair` | 4 | repairing a damaged aircraft or piece: hammering a dented panel, a drill, a ratchet, a panel snapped back on (2-4 s) |
| `SP_Door_Open`, `SP_Door_Close` | 3 each | the heavy hinged steel door: lever handle, latch clack, pneumatic seal release hiss, heavy hinge, door closer hiss, a deep solid shut with a short ring |
| `SP_Roller_Open`, `SP_Roller_Close` | 2 each | the ribbed steel roller door: motor start clunk, chain drive whir, slats rattling and rolling up (4 s) / down ending in a hard thud on the ground |
| `SP_Radar_Loop` | 1 | seamless 8 s loop: the rooftop radar turning: low motor hum (50 Hz harmonics), gear whine, a soft periodic tick each turn |
| `SP_AC_Loop` | 1 | seamless 8 s loop: the twin-fan AC unit: fan whoosh with blade-pass tone, compressor hum, a faint rattle |
| `SP_Control_Loop` | 1 | seamless 10 s loop heard inside the control room: server fans, quiet electronic hum, soft random console beeps |
| `SP_Pad_Lights_On` | 2 | the pad lights coming on at dusk: relay clunks in sequence round the pad, a faint electrical buzz rising |
| `SP_Hit_Concrete` | 6 | a bullet striking a concrete slab or kerb: sharp crack, chips and grit spraying (0.3-0.8 s) |
| `SP_Hit_SteelPanel` | 6 | a bullet striking the heavy steel cladding: a hard "tank" ping with panel ring, a few spall bits |
| `SP_Hit_Blunt` | 5 | a club, sledge or body hitting a wall: deep hollow steel boom with panel rattle |
| `SP_Hit_Glass` | 5 | a bullet hitting the 20 mm window without breaking it out: crack-snap, crazing crunch, thick-glass ring |
| `SP_Break_Glass` | 4 | a window breaking out: burst, big shards falling and smashing on concrete (2-3 s) |
| `SP_Break_Concrete` | 5 | a slab or kerb blown apart: deep cracking thud, concrete chunks breaking off, rebar bending and twanging, debris raining (2-4 s) |
| `SP_Break_SteelWall` | 5 | a wall piece blown or shot apart: steel tearing and bending (creaks, shrieks), panels ripping off, insulation thump, frame snapping, pieces clanging down (2-4 s) |
| `SP_Break_Door` | 3 | a door being smashed in: hinge shearing, the leaf crashing down flat on concrete |
| `SP_Break_Prop` | 4 | a console, rack or bench smashed: electronics crunch, a spark crackle, glass screen pop, metal clatter |
| `SP_Break_Radar` | 2 | the radar or dish torn off the roof: motor grinding to a stop, a mast bending, a big crash on the roof |
| `SP_Collapse` | 4 | a section of the building collapsing after its walls are blown out: long steel groan, roof plates folding, a big crash and a dust settle with small bits still falling (4-6 s) |
| `SP_Debris_Concrete` | 6 | single concrete chunks landing on concrete or soil after a break (0.3-1 s, varied sizes) |
| `SP_Debris_Steel` | 6 | single steel pieces/panels landing: clangs and scrapes (0.3-1.2 s, varied sizes) |
| `SP_Creak` | 4 | a damaged structure settling: deep steel creaks and a few pops (1.5-3 s) |
| `SP_Step_Pad` | 8 | a boot on the concrete pad (each 0.2-0.4 s) |
| `SP_Step_Roof` | 6 | a boot on the steel roof plate (each 0.2-0.4 s) |

## Technical
- WAV, 48 kHz, 16-bit PCM, MONO. Attack within 5 ms of the start, natural decay, last 30 ms faded (loops: seamless,
  zero-crossing joined, no fade), no clipping, peaks normalised to -1 dBFS, loudness consistent within a cue.
- Realism first: believable contact transients, real modal frequencies for the materials and sizes above (a 1 x 3 m
  steel wall panel rings far lower than a pipe), variation between takes (pitch, damping, number and timing of debris
  impacts), short outdoor early reflections only.
- Check your work by analysis: `spectrogram_<Cue>.png` for each cue (takes stacked); check durations, peaks and that
  takes differ. Do at least one improvement pass comparing against what real recordings of these things sound like
  (write in the README what you changed).
- Deliver the cue folders, `sounds.json` (`{cue: {"files": [...], "seconds": [...], "peakDb": [...], "loop": bool}}`),
  the spectrograms, `contact_sheet.jpg` (spectrograms grid, quality 85, at most 2400 px wide) and `README.md`. No GLB is
  needed.
