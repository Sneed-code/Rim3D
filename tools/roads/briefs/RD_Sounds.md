# RD_Sounds: sound effects for city streets  [Codex Astra 6.3]

You are making a SET OF GAME SOUND EFFECTS (no 3D model) for Rim3D, a realistic 3D colony survival game in Unreal Engine
5.8, for its city streets: asphalt roads, concrete pavements and kerbs, and street furniture (steel lamp columns,
traffic signals, sign posts, bollards, concrete and plastic barriers, cones, benches, steel bins, dumpsters, fire
hydrants, a glass bus shelter, street cabinets, parking meters). The look is a gritty, lived-in near-future city.
Things get shot, hit with melee weapons, run into, blown up and knocked over in a war; colonists also build and repair
roads. Work only inside the current folder, with Python (numpy, scipy, soundfile/wave). Make every sound yourself by
**physically based synthesis** (modal synthesis of steel tubes, plates and cast iron with real material properties,
concrete and asphalt contact as filtered noise bursts with stiff low resonances, plastic as heavily damped low modes;
fracture as cascades of micro-impulses; granular synthesis for debris; synthesised short outdoor early reflections off
building walls): no downloaded or recorded audio. Keep your scripts in `scripts/` so the set can be remade. Heard
mostly outdoors at 2 to 40 m between buildings (a little slap-back from facades, no cathedral reverb).

## Sounds (folder per cue, files `<Cue>/<Cue>_<n>.wav`, n from 1)
| cue | how many | what |
|---|---|---|
| `Impact_Pole` | 6 | a bullet or blow hitting a hollow steel lamp column / signal pole: sharp ping with a long ringing hollow-tube tail (pitch varies by take) |
| `Impact_SignPlate` | 5 | a bullet through / a blow on an aluminium sign plate: bright tinny clang with plate wobble |
| `Impact_CastIron` | 5 | a hit on a hydrant, cast-iron bench frame or manhole: dull heavy clank, short |
| `Impact_SheetSteel` | 5 | a hit on a steel bin, dumpster or cabinet: boomy sheet-metal bong with rattle |
| `Impact_Concrete` | 5 | a bullet or blow on concrete (kerb, barrier, bollard, bench): crack with chips and dust patter |
| `Impact_Plastic` | 5 | a hit on a plastic water barrier, cone, bin lid: hollow damped thock |
| `Impact_Asphalt` | 5 | a bullet hitting the road: sharp snap and grit spray |
| `Pole_Fall` | 4 | a lamp or signal column snapping at its base and falling: metal tearing groan, whoosh, a huge ringing crash on asphalt, glass of the head breaking, bounces (3-5 s) |
| `Pole_Bend` | 3 | a column bending over slowly (hit by a vehicle): long metal groan and creak (2-3 s) |
| `Lamp_Break` | 4 | a street lamp's head/lens shattering: glass pop and tinkle with an electrical fizz |
| `Signal_Break` | 3 | a traffic signal head smashed: plastic housing cracking, lenses breaking, electrical buzz cut off |
| `Electric_Sparks` | 4 | a broken lamp/cabinet sparking: crackling arcs and buzz bursts (1-2 s) |
| `Lamp_Hum_Loop` | 1 | seamless 8 s loop: an old sodium street lamp's quiet ballast hum and occasional tick |
| `Signal_Beep_Loop` | 1 | seamless 4 s loop: a pedestrian crossing's slow "wait" tick (1 per second, a dry knock) |
| `Signal_Walk_Loop` | 1 | seamless 4 s loop: the fast "walk now" crossing pips (your own distinct electronic tone, not copied from a real country's) |
| `Concrete_Break` | 4 | a concrete barrier, bollard or bench breaking apart: heavy crack, chunks thudding down, dust and grit (1.5-3 s) |
| `Plastic_Break` | 3 | a plastic barrier/bin splitting: crack, water gushing out (for the water barrier), bouncing hollow pieces |
| `Glass_Shelter_Break` | 4 | a bus shelter's toughened glass pane exploding into thousands of small cubes: a burst and a long sizzling shower of tiny pieces on pavement (2-3 s) |
| `SheetSteel_Break` | 3 | a steel bin, cabinet or dumpster torn open: metal tearing, crumpling, door flapping, contents spilling |
| `Hydrant_Break` | 2 | a hydrant snapped off: iron crack then a powerful water jet starting |
| `Hydrant_Spray_Loop` | 1 | seamless 8 s loop: a gushing broken hydrant fountain splashing on the road |
| `Bench_Break` | 3 | a bench breaking: wood/plastic slats cracking and clattering, a steel frame clang |
| `Cone_Knock` | 4 | a traffic cone knocked over and rolling on asphalt |
| `Barrier_Arm` | 2 | a boom barrier motor lifting the arm (whirr, clunk) |
| `Manhole_Clank` | 4 | a loose manhole cover rocking/clanking as someone steps or drives over it |
| `Debris_Asphalt` | 5 | chunks of asphalt and gravel raining down after a blast and settling (1-3 s) |
| `Road_Crater` | 3 | an explosion's ground-tearing component on a road: asphalt ripping, big lumps thrown, a heavy settle (layer under the blast) |
| `Road_Build_Asphalt` | 3 | construction: rakers spreading hot asphalt, a vibrating plate compactor running, shovel scrapes (3-4 s, loopable feel) |
| `Road_Build_Kerb` | 3 | construction: setting a heavy kerbstone into wet concrete (scrape, thunk, rubber mallet taps, trowel) |
| `Road_Build_Paving` | 3 | construction: laying pavement slabs (slab dropped onto sand, mallet taps, broom on joints) |
| `Road_Repair` | 3 | repair: a jackhammer burst breaking out a pothole, then shovelled cold-patch and tamping |
| `Road_Paint` | 2 | road marking: a line-painting cart rolling and hissing (3 s) |
| `Step_Asphalt` | 8 | a boot step on dry asphalt (each 0.15-0.35 s) |
| `Step_Concrete` | 8 | a boot step on concrete pavement slabs, slightly brighter, occasional slab rock |
| `Step_Cobble` | 8 | a boot step on stone setts with grit |
| `Step_Grate` | 6 | a boot step on a steel drain/tree grate: metallic clank |
| `Tyre_Asphalt_Loop` | 1 | seamless 8 s loop: tyres rolling on asphalt at 40 km/h (no engine) |
| `Tyre_Gravel_Loop` | 1 | seamless 8 s loop: tyres on gravel/dirt road (no engine) |
| `City_Ambience_Loop` | 2 | seamless 30 s loops: an EMPTY ruined city street: wind between buildings, a loose sign rattling, a distant dog, dripping, a far-off siren once; one by day, one by night (insects, distant hum) |

## Technical
- WAV, 48 kHz, 16-bit PCM, MONO. Attack within 5 ms of the start, natural decay, last 30 ms faded (loops: seamless,
  zero-crossing joined, no fade), no clipping, peaks normalised to -1 dBFS (loops and ambience -6 dBFS), loudness
  consistent within a cue.
- Realism first: believable contact transients, real modal frequencies for 3-4 mm wall steel tubes of 150-250 mm
  diameter, 2-3 mm aluminium sign plates, 1.5 mm sheet steel bins, cast iron; variation between takes (pitch,
  damping, number and timing of debris impacts); short outdoor early reflections only.
- Check your work by analysis: `spectrogram_<Cue>.png` for each cue (takes stacked); check durations, peaks and that
  takes differ. Do at least one improvement pass comparing against what real recordings of these things sound like
  (write in the README what you changed).
- Deliver `sounds.json` (`{cue: {"files": [...], "seconds": [...], "peakDb": [...], "loop": bool}}`), the
  spectrograms, `contact_sheet.jpg` (spectrograms grid, quality 85, at most 2400 px wide) and `README.md`.
