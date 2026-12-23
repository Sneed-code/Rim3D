# GH_Sounds: sound effects for the glass house kit  [Codex Astra 6.3, HIGH]

You are making a SET OF GAME SOUND EFFECTS (no 3D model) for Rim3D, a realistic 3D colony survival game in Unreal Engine
5.8. `concept.png` in this folder shows the glass house. Work only inside the current folder, with Python (numpy, scipy,
soundfile/wave). Make every sound yourself by **physically based synthesis** (modal synthesis of glass plates and steel
bars with real material properties: soda-lime float glass E ~ 72 GPa, density 2500 kg/m3, low damping; crack and
fracture models as cascades of micro-impulses; granular synthesis for shard showers; filtered noise for scraping,
air and water; convolution with impulse responses you synthesise): no downloaded or recorded audio. Keep your scripts in
`scripts/` so the set can be remade.

## The objects
Glass houses: **30 mm (3 cm) thick float glass panes** (about 1 x 1 m) held in a thin steel glazing frame with rubber
gaskets; steel-framed glass doors; an outdoor irrigation unit (pump, tanks, valves, hoses, sprinklers). Shot, hit and
blown apart in a war; shards fall on different ground. Heard mostly outdoors at 2 to 40 m, sometimes from inside the
glass house (a little bright reflection from the glass walls, no cathedral reverb). Thick glass rings LOWER, duller and
shorter than a wine glass or a thin window: a heavy "tunk" with a bright glassy edge, not a tinkle; but shards and
small pieces are bright and tinkly.

## Sounds (folder per cue, files `<Cue>/<Cue>_<n>.wav`, n from 1)
| cue | how many | what |
|---|---|---|
| `Glass_BulletCrack` | 6 | a bullet hitting the 30 mm pane WITHOUT breaking it out: sharp crack-snap, a short crunch of crazing, glass ring |
| `Glass_BulletBreak` | 6 | a bullet shattering the pane: crack, then the pane bursting, big shards falling out and smashing below (1.5-3 s) |
| `Glass_Blunt` | 5 | a club, sledge or body hitting the pane and it holding: deep thick-glass thump/"tunk" with frame rattle |
| `Glass_SmashLarge` | 5 | a heavy blow or a person crashing through: loud burst, big slabs crashing, cascade of shards (2-4 s) |
| `Glass_BlastShatter` | 4 | an explosion's pressure wave blowing several panes in at once: sharp burst, a shower/rain of shards (3-5 s) |
| `Glass_Crack` | 5 | a damaged pane creaking and a crack running across it (thermal/stress), single sharp ticks and a slow run |
| `Glass_Blade` | 4 | a sword or axe edge striking: clack plus a squealing scrape across glass |
| `Shards_Dirt` | 4 | a handful of large shards landing on soil: dull clinks, little ring |
| `Shards_Stone` | 4 | on stone/concrete: bright clinks, breaking further, skittering |
| `Shards_Metal` | 4 | on a steel floor/grate: bright clinks with metallic ring |
| `Shards_Wood` | 4 | on a wooden floor: knocks and clinks |
| `Shards_Small` | 6 | small glass bits tinkling and settling (0.5-1.5 s) |
| `Shards_Step` | 8 | a boot stepping on broken glass on hard ground: crunch and grind (each 0.2-0.5 s) |
| `GlassFrame_Collapse` | 3 | a whole section of glass house (frame and several panes) collapsing: steel bending and crashing, mass of glass breaking (3-5 s) |
| `GlassDoor_SlideOpen`, `GlassDoor_SlideClose` | 3 each | the heavy double sliding glass door on a steel top track: roller rumble, gasket seal unsticking / thunk-seal shut, glass resonance |
| `GlassDoor_SwingOpen`, `GlassDoor_SwingClose` | 3 each | the single steel-framed glass door: latch click, push bar clack, hinge, door closer hiss, glass rattle on closing |
| `RoofVent_Open`, `RoofVent_Close` | 2 each | a motor/gas-strut roof vent opening/closing |
| `Glazing_Fit` | 4 | construction: a glazier setting a pane into the frame: glass touching steel, rubber gasket squeak, the pressure cap bolted (ratchet clicks) |
| `Frame_Bolt` | 4 | construction: steel bars being bolted together (impact wrench bursts, clanks) |
| `Glass_Repair` | 3 | repair: old gasket pulled out, glazing putty/sealant gun, pane tapped into place |
| `Irrigator_Pump_Loop` | 1 | seamless 8 s loop: electric pump running (motor hum ~50 Hz harmonics, water through pipes, a faint rattle) |
| `Irrigator_Start`, `Irrigator_Stop` | 2 each | pump spin-up with a valve clunk and pressure surge; spin-down with a water hammer thud |
| `Sprinkler_Loop` | 1 | seamless 8 s loop: misters/sprinklers hissing and water pattering on leaves inside the glass house |
| `Drip_Loop` | 1 | seamless 8 s loop: quiet drip irrigation, many small drips on soil and leaves |
| `Rain_OnGlass_Loop` | 2 | seamless 10 s loops heard INSIDE: heavy tropical rain drumming on the glass roof (one light, one heavy) |
| `Irrigator_Break` | 3 | the irrigation unit being blown apart: tank rupturing, water gushing out, pipes snapping |

## Technical
- WAV, 48 kHz, 16-bit PCM, MONO. Attack within 5 ms of the start, natural decay, last 30 ms faded (loops: seamless,
  zero-crossing joined, no fade), no clipping, peaks normalised to -1 dBFS, loudness consistent within a cue.
- Realism first: believable contact transients, real modal frequencies for 30 mm glass plates and 50-60 mm steel
  sections, variation between takes (pitch, damping, number and timing of shard impacts), short outdoor early
  reflections only.
- Check your work by analysis: `spectrogram_<Cue>.png` for each cue (takes stacked); check durations, peaks and that
  takes differ. Do at least one improvement pass comparing against what real recordings of thick glass breaking,
  shard showers and greenhouse doors sound like (write in the README what you changed).
- Deliver `sounds.json` (`{cue: {"files": [...], "seconds": [...], "peakDb": [...], "loop": bool}}`), the
  spectrograms, `contact_sheet.jpg` (spectrograms grid, quality 85, at most 2400 px wide) and `README.md`.
