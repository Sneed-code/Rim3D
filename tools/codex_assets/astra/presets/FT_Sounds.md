# FT_Sounds: Frontier Tropical building sounds, 97 cues  [Codex Astra 6.3 HIGH, final quality]

You work alone and nobody will answer questions. Make every cue to final quality (real, weighty, physical; listen-
check each by analysis: spectrum, attack, tail, loudness, variations really different) and iterate until none sounds
synthetic or thin; final message at most 10 lines.

Rim3D is a 3D colony game on a hot, wet tropical frontier world. Its preset buildings (rendered block, sage-green
steel frames, corrugated iron roofs, teak louvres, insect screens, roller doors; see concepts/) need sounds for being
built, hit, broken and settling as debris, per material; doors and storage; machine hums; footsteps; work at benches;
rain on the tin roofs. The game picks one variant at random each time and places it in 3D.

## Make
- `cues/<Cue>/astra_1.wav` ... `astra_<Variants>.wav` for every cue below: **48 kHz, 16-bit, mono WAV**, peak -1 dBFS,
  no silence at the start (under 10 ms), short natural tail, no music, no voices.
- **Loops** (Loop yes): one file, exactly the given length, seamless (crossfade the loop point; check by playing it
  twice end to start), steady level.
- Variants differ for real (different impacts, pitch +-8 %, different debris patterns), not copies with gain changes.
- Realistic and physical: layer impacts, resonances, debris, room tone; break cues have a big hit, the structure
  giving way, and pieces falling (2-4 s); debris cues are the settling tail only.
- Make them yourself: synthesis and physical modelling with numpy/scipy (and free-licence recordings ONLY if you can
  name the CC0 source in README; prefer synthesis).

## Cues
| Cue | Sounds like | Loop | Variants | Length s |
|---|---|---|---|---|
| `FT_Battery_Loop` | battery bank faint electrical hum | yes | 1 | 6.0 |
| `FT_Break_Block` | block wall cracking and caving, blocks tumbling, render slabs dropping | no | 3 | 2.5 |
| `FT_Break_Ceramic` | porcelain cracking and smashing | no | 3 | 2.5 |
| `FT_Break_Concrete` | concrete slab cracking through with a deep crunch, rebar groan | no | 3 | 2.5 |
| `FT_Break_Electronics` | electronics bursting: spark crackle, pop, glass and case crunch | no | 3 | 2.5 |
| `FT_Break_Fabric` | fabric ripping, frame snapping under it | no | 3 | 2.5 |
| `FT_Break_Glass` | pane shattering and falling out of its frame | no | 3 | 2.5 |
| `FT_Break_Mesh` | mesh tearing from posts, wire snapping, frame crash | no | 3 | 2.5 |
| `FT_Break_Panel` | panel skin ripping, foam core crunching, panel crash | no | 3 | 2.5 |
| `FT_Break_Roof` | corrugated roof tearing, sheets folding and crashing down with purlins | no | 3 | 3.0 |
| `FT_Break_Steel` | steel tearing and buckling, bolts shearing, sheet crash | no | 3 | 2.5 |
| `FT_Break_Timber` | timber splitting and snapping, splintering crash | no | 3 | 2.5 |
| `FT_Brew_Loop` | brew kettle bubbling and steam | yes | 1 | 6.0 |
| `FT_Build_Block` | blocks laid, trowel scrape and tap | no | 3 | 1.5 |
| `FT_Build_Ceramic` | ceramic fitted, grout scrape, silicone | no | 3 | 1.5 |
| `FT_Build_Concrete` | concrete poured and trowelled, formwork knocks | no | 3 | 1.5 |
| `FT_Build_Electronics` | panel screwed shut, cable ties, power-up chirp | no | 3 | 1.5 |
| `FT_Build_Fabric` | canvas and cushions fitted, zips, staple gun | no | 3 | 1.5 |
| `FT_Build_Glass` | glazing bead tapped in, pane set with a clunk | no | 3 | 1.5 |
| `FT_Build_Mesh` | mesh panel lifted, tied and tensioned | no | 3 | 1.5 |
| `FT_Build_Panel` | insulated panels slotted, rivets popped | no | 3 | 1.5 |
| `FT_Build_Steel` | steel bolted up, impact wrench, sheet clatter | no | 3 | 1.5 |
| `FT_Build_Timber` | hardwood sawn and nailed, hammer blows | no | 3 | 1.5 |
| `FT_Comms_Loop` | radio console static, faint chatter and beeps | yes | 1 | 6.0 |
| `FT_Cooler_Loop` | cold room evaporator and outdoor condenser: compressor hum and fan | yes | 1 | 6.0 |
| `FT_Debris_Block` | block chunks and rubble thudding and settling, dust hiss | no | 3 | 1.5 |
| `FT_Debris_Ceramic` | ceramic shards clattering | no | 3 | 1.5 |
| `FT_Debris_Concrete` | concrete lumps landing, gravel skitter | no | 3 | 1.5 |
| `FT_Debris_Electronics` | small plastic and circuit bits skittering | no | 3 | 1.5 |
| `FT_Debris_Fabric` | soft scraps flopping down | no | 3 | 1.5 |
| `FT_Debris_Glass` | glass shards tinkling and sliding | no | 3 | 1.5 |
| `FT_Debris_Mesh` | wire and post bits clinking | no | 3 | 1.5 |
| `FT_Debris_Panel` | foam and thin sheet scraps landing softly | no | 3 | 1.5 |
| `FT_Debris_Steel` | steel bits clattering and bouncing, sheet wobble | no | 3 | 1.5 |
| `FT_Debris_Timber` | wood pieces knocking down, splinters | no | 3 | 1.5 |
| `FT_Door_Bars_Close` | barred gate slams home, lock bolt shoots | no | 2 | 0.8 |
| `FT_Door_Bars_Open` | barred gate slides on its track, rattle | no | 2 | 1.0 |
| `FT_Door_Cold_Close` | cold room door thuds shut and seals, strip curtain | no | 2 | 0.8 |
| `FT_Door_Cold_Open` | cold room door: seal pops, heavy hinge, strip curtain rustle | no | 2 | 1.0 |
| `FT_Door_FenceGate_Close` | chain-link gate swings shut, chain rattle, latch | no | 2 | 0.8 |
| `FT_Door_FenceGate_Open` | chain-link gate: drop-latch clink, hinge squeak | no | 2 | 1.0 |
| `FT_Door_Gate_Close` | vehicle gate rolls shut, clang into the catch | no | 2 | 0.8 |
| `FT_Door_Gate_Open` | sliding vehicle gate: motor, wheels rumbling on the track | no | 2 | 1.0 |
| `FT_Door_Paddock_Close` | timber gate knocks shut on its post | no | 2 | 0.8 |
| `FT_Door_Paddock_Open` | timber paddock gate: wire loop lifted, gate drags | no | 2 | 1.0 |
| `FT_Door_RailGate_Close` | steel tube gate clangs on its post | no | 2 | 0.8 |
| `FT_Door_RailGate_Open` | steel tube gate latch and swing | no | 2 | 1.0 |
| `FT_Door_Roller_Close` | roller door rolling down, slats rattling, bottom bar thump | no | 2 | 0.8 |
| `FT_Door_Roller_Open` | roller door motor whine, chain and slats rolling up | no | 2 | 1.0 |
| `FT_Door_Screen_Close` | screen door slaps shut on its spring, double bounce | no | 2 | 0.8 |
| `FT_Door_Screen_Open` | insect screen door: spring stretch and creak | no | 2 | 1.0 |
| `FT_Door_Steel_Close` | steel door bangs shut, latch clack | no | 2 | 0.8 |
| `FT_Door_Steel_Open` | steel door: heavy lever latch, hinge groan | no | 2 | 1.0 |
| `FT_Door_Timber_Close` | teak door closes with a wooden knock and latch | no | 2 | 0.8 |
| `FT_Door_Timber_Open` | teak louvre door: latch, hinge creak | no | 2 | 1.0 |
| `FT_Fab_Work` | fabrication bench: servo whirr, soldering, small tool clicks | no | 3 | 2.0 |
| `FT_Fan_Loop` | slow ceiling fan: soft whoosh and faint motor tick | yes | 1 | 6.0 |
| `FT_Forge_Loop` | gas forge roar and burner hiss | yes | 1 | 6.0 |
| `FT_Fridge_Loop` | domestic fridge compressor hum, occasional click | yes | 1 | 6.0 |
| `FT_Generator_Loop` | chemfuel generator diesel-like chug and exhaust | yes | 1 | 6.0 |
| `FT_Hit_Block` | hard dull knock on rendered block, grit trickle | no | 4 | 0.4 |
| `FT_Hit_Ceramic` | hard ceramic tock | no | 4 | 0.4 |
| `FT_Hit_Concrete` | heavy thud on thick concrete, chip spray | no | 4 | 0.4 |
| `FT_Hit_Electronics` | metal case knock with an electrical buzz | no | 4 | 0.4 |
| `FT_Hit_Fabric` | soft thump in cushion or canvas | no | 4 | 0.4 |
| `FT_Hit_Glass` | glass thunk with ring (not yet broken) | no | 4 | 0.4 |
| `FT_Hit_Mesh` | chain-link and weld-mesh rattle and twang | no | 4 | 0.4 |
| `FT_Hit_Panel` | hollow drum thump on insulated sandwich panel | no | 4 | 0.4 |
| `FT_Hit_Roof` | corrugated roof sheet struck: big tinny boom and rattle along the sheets | no | 3 | 1.2 |
| `FT_Hit_Steel` | steel sheet and frame struck, ringing clang with rattle | no | 4 | 0.4 |
| `FT_Hit_Timber` | hollow hardwood knock with splinter crack | no | 4 | 0.4 |
| `FT_Hum_Loop` | switchboard transformer hum | yes | 1 | 6.0 |
| `FT_Hydro_Loop` | hydroponics pumps trickling and grow lights buzzing | yes | 1 | 6.0 |
| `FT_Lab_Loop` | lab analyser whirr, pumps and beeps | yes | 1 | 6.0 |
| `FT_Lab_Work` | typing, glassware clinks, notes scribbled | no | 3 | 2.0 |
| `FT_Louvre_Wind` | wind whistling softly through teak louvres and insect mesh | yes | 1 | 6.0 |
| `FT_Machine_Work` | lathe and drill cutting steel | no | 3 | 2.0 |
| `FT_Pump_Loop` | small water pump motor | yes | 1 | 6.0 |
| `FT_Rain_Roof` | tropical rain drumming on a corrugated steel roof, gutter overflow (heard under and near the roof) | yes | 1 | 6.0 |
| `FT_Refinery_Loop` | refinery: burner, bubbling still, pipe ticks | yes | 1 | 6.0 |
| `FT_Server_Loop` | server rack fans and drive chatter | yes | 1 | 6.0 |
| `FT_Sew_Work` | electric sewing machine bursts | no | 3 | 2.0 |
| `FT_Smith_Work` | hammer on hot steel over an anvil | no | 3 | 2.0 |
| `FT_Step_Deck` | footstep on a hollow hardwood veranda deck | no | 3 | 0.25 |
| `FT_Step_Grate` | footstep on a steel grating deck or stair tread | no | 3 | 0.25 |
| `FT_Step_Straw` | footstep in straw bedding | no | 3 | 0.3 |
| `FT_Stone_Work` | stone saw cutting block, water spray | no | 3 | 2.0 |
| `FT_Use_Cupboard_Close` | timber cupboard door closing with a knock | no | 3 | 0.4 |
| `FT_Use_Cupboard_Open` | timber cupboard door creak open | no | 3 | 0.5 |
| `FT_Use_Fridge_Close` | fridge door thump shut, seal suck, bottles clink | no | 3 | 0.5 |
| `FT_Use_Fridge_Open` | fridge door unsealing, light hum up | no | 3 | 0.6 |
| `FT_Use_Locker_Close` | steel locker or lid slammed shut, latch click | no | 3 | 0.4 |
| `FT_Use_Locker_Open` | steel locker or lid latch and door swing | no | 3 | 0.5 |
| `FT_Use_Shelf_Steel` | goods put on or slid off a steel shelf | no | 3 | 0.4 |
| `FT_Use_Shelf_Timber` | goods put on or slid off a timber shelf | no | 3 | 0.4 |
| `FT_Washer_Loop` | washing machine drum turning, water slosh | yes | 1 | 6.0 |
| `FT_Wind_Loop` | wind turbine blades swishing, gearbox whine | yes | 1 | 6.0 |

## Deliverables
`cues/` as above, `scripts/` (remakes everything), `README.md` (method per cue family, sources if any),
`contact.txt` (every file with length, peak dBFS, loop yes/no).

## Acceptance (check yourself, list failures in README)
Every cue folder exists with its variant count; all files 48 kHz/16-bit/mono; no clipping; loops click-free at the
seam; break cues 2-4 s, hit cues under 0.8 s, steps under 0.4 s; levels sensible relative to each other (a wall breaking
far louder than a fridge hum).
