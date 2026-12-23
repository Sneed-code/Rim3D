# RD_Street: street lights, traffic signals, signs, bollards and barriers  [Codex Astra 6.3]

Run name `RD_Street`. Material prefix `RD_S_`. Another run makes the road construction pieces and one the furniture
(benches, bins, shelters); you make the street's lighting, traffic control, signage and barriers. These are placed
props: origin at the centre of the footprint at ground level (z = 0 = the pavement top they stand on), front (the
side facing the road / the reader) toward **-Y**. Each must break like the real thing (see the shared rules: real
separate parts). Moving or switchable parts are separate objects with the names given.

| piece | box (x, y, z) m | notes | tris max |
|---|---|---|---|
| `StreetLight_Single` | 0.5 x 2.6 x 9.0 | 8.5 m tapered octagonal galvanised steel column on a bolted base plate with an access hatch and a wired-on junction box, a 2.2 m outreach arm over the road (-Y), a flat LED luminaire head; parts `Column`, `Arm`, `Head`, `Lamp` (the glowing lens: material `RD_S_LampWarm`, emissive warm white 3500 K), `Hatch` | 40,000 |
| `StreetLight_Double` | 0.5 x 5.0 x 10.0 | central-median column with two arms each way (-Y and +Y), two heads, `LampA`, `LampB` | 50,000 |
| `StreetLight_Old` | 0.6 x 1.8 x 7.5 | an older concrete column with a curved steel bracket and a sodium cobra-head (`Lamp`, material `RD_S_LampSodium`, orange 2000 K), cracked concrete with exposed rebar at the base, cable bodged up the side in conduit | 40,000 |
| `PedestrianLamp` | 0.5 x 0.5 x 4.2 | 4 m heavy steel post with a cylindrical lantern top (`Lamp`) for plazas and pavements | 20,000 |
| `TrafficSignal_Mast` | 0.8 x 7.0 x 7.0 | the junction signal: a heavy column with a 6 m cantilever mast arm over the road (-Y) carrying two 3-aspect signal heads with visors and backboards (hazard-stripe borders), plus one head on the column at 3 m; the lit lenses are separate parts `Red1`,`Amber1`,`Green1`,`Red2`,`Amber2`,`Green2`,`Red3`,`Amber3`,`Green3` with materials `RD_S_SignalRed`, `RD_S_SignalAmber`, `RD_S_SignalGreen` (dark when off: the game lights one at a time), a control cabinet strapped to the column, a camera pod, cables | 70,000 |
| `TrafficSignal_Post` | 0.5 x 0.6 x 3.6 | a 3 m post with one 3-aspect head (`Red`,`Amber`,`Green`) and below it a pedestrian head (`WalkMan` green walking figure, `StopMan` red standing figure, materials `RD_S_SignalGreen`/`RD_S_SignalRed`) and a push-button box with a tactile arrow and a small LED "WAIT" lamp (`Wait`, material `RD_S_LampAmberSmall`) | 30,000 |
| `Sign_Stop` | 0.8 x 0.2 x 2.6 | octagonal STOP sign on a galvanised post with clamp bands; retro-reflective sheeting with real wear, stickers, a dent, bullet hole | 8,000 |
| `Sign_GiveWay` | 0.9 x 0.2 x 2.6 | inverted triangle give-way sign | 8,000 |
| `Sign_Speed` | 0.7 x 0.2 x 2.6 | round speed limit "40" | 8,000 |
| `Sign_NoEntry` | 0.7 x 0.2 x 2.6 | round no-entry | 8,000 |
| `Sign_Crossing` | 0.8 x 0.2 x 2.8 | square blue pedestrian crossing sign with a backlit box (`Lamp`, cool white, dim) | 10,000 |
| `Sign_StreetName` | 1.4 x 0.3 x 3.0 | a post with two crossed street-name blades (fictional names, e.g. "KOVAC AVE", "CALLE 19") and a small district plate, a CCTV dome strapped on top | 10,000 |
| `Sign_Overhead` | 8.0 x 1.0 x 7.5 | an overhead gantry over a 4-lane road: two lattice steel legs, a truss beam, two big green direction signs (fictional destinations: "PORT", "SECTOR 7", "OLD TOWN" with route numbers), walkway grating, maintenance lights | 80,000 |
| `Bollard_Steel` | 0.25 x 0.25 x 1.0 | concrete-filled steel pipe bollard, yellow paint worn and scraped black at bumper height, a reflective band | 4,000 |
| `Bollard_Concrete` | 0.5 x 0.5 x 0.8 | chunky precast concrete bollard (truncated cone or cube with chamfers), chipped, tagged | 4,000 |
| `Bollard_Light` | 0.25 x 0.25 x 1.0 | short steel lighting bollard with a louvred `Lamp` | 6,000 |
| `Barrier_Jersey` | 2.0 x 0.6 x 0.81 | precast concrete jersey barrier with lifting loops and keyed ends, cracked, rust stains, hazard stencils | 8,000 |
| `Barrier_Water` | 2.0 x 0.5 x 1.0 | red/white rotomoulded plastic water-filled barrier, faded, scuffed, filler cap | 8,000 |
| `Barrier_Works` | 1.5 x 0.6 x 1.1 | road-works A-frame barrier: red/white chevron board on two steel trestle legs, a flashing amber lamp on top (`Lamp`, `RD_S_LampAmberSmall`) | 6,000 |
| `Barrier_Arm` | 4.5 x 0.6 x 1.3 | a car park / checkpoint boom barrier: a motor housing pedestal (cabinet door, key lock) and a 4 m striped boom (`Boom`, its origin at the hinge, rotates about X up to 90 degrees), a red/green lamp on the housing | 15,000 |
| `Cone` | 0.4 x 0.4 x 0.75 | traffic cone (fluorescent orange PVC, two reflective collars, black square base), scuffed and dirty | 2,000 |
| `Fence_Temp` | 3.5 x 0.7 x 2.0 | temporary mesh fence panel on two weighted concrete feet with clamps, a torn tarp banner tied on (fictional construction firm) | 12,000 |
| `Pole_Utility` | 0.6 x 1.6 x 9.0 | a utility/power pole of weathered timber (or steel lattice: your choice, one) with a cross-arm, ceramic insulators, a pole-top transformer drum, a tangle of cable drops and conduit, posters stapled on at eye level | 40,000 |
| `CCTV_Pole` | 0.5 x 0.9 x 6.0 | slim steel pole with a hooded camera pair, a speaker horn and an IR lamp (`Lamp`, very dim red) | 12,000 |

Materials (at most 12): galvanised steel (dull, zinc spangle, white rust), painted steel (dark grey/olive powder coat
chipped to primer and rust), concrete, retro-reflective sign sheeting (as one atlas: all sign faces in one texture
set), plastic, glass/lenses, the emissive lamp and signal materials (named as above).

## Previews (fresh scene, from your GLBs)
- `preview_lights.png`: all lights in a row at dusk with the lamps switched on (emissive), human silhouette.
- `preview_signals.png`: both signal pieces, front and three-quarter, one with red lit, one with green and the walking man lit.
- `preview_signs.png`: every sign and the overhead gantry in daylight, readable.
- `preview_barriers.png`: bollards, barriers, cone, fence, boom (one up, one down).
- `preview_close.png`: three 0.6 m close-ups: a column base (bolts, hatch, stickers, rust), a signal head, a sign face.
- `preview_street.png`: a 15 m street corner mock-up (plain asphalt and grey pavement planes) with a sensible selection
  of everything placed as a city would, eye level 1.7 m, grey morning light.
