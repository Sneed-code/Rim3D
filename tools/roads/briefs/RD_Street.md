# Rim3D city streets kit: shared rules (read ALL of it first; you work alone, nobody answers questions, finish it)

You are making part of ONE finished, game-ready, PHOTOREAL **city street kit** (roads, pavements, kerbs, street
furniture) for Rim3D, a realistic 3D colony survival game in Unreal Engine 5.8 (AAA current-gen realism, Nanite and
Lumen on; NOT stylised, NOT low poly, NOT a mobile game). The kit builds the streets of ruined and living cities the
player visits, and the roads and pavements the player builds in their own base.

## Art direction (the owner: "no excuses on quality")
The look is the **gritty, lived-in near-future megacity street of the best modern open-world city games**: dense,
heavy, physically believable infrastructure that has been used hard for decades. Think late-21st-century urban
industrial: chunky brutalist concrete, thick powder-coated steel with chipped paint over primer and bare metal,
oversized bolts and welded brackets, cable conduits and junction boxes strapped on as afterthoughts, stencilled ID
numbers and hazard stripes, layers of peeled stickers and fly-posters, spray-paint tags and scratched graffiti, rust
bleeding from every fixing, oil and soot staining, chewing-gum spots, cigarette butts in corners, sun-bleached and
faded plastics, cracked and patched surfaces. Lights are practical (LED and sodium), with small backlit or LED details
used sparingly (an indicator, a backlit panel, a status lamp). **NOT neon everywhere, NOT glowing outlines, NOT clean
sci-fi.** It must feel like a real street photographed on a grey morning, just a few decades from now.
**Never copy any existing game's, film's or company's assets, logos, fonts or branding.** All text, logos, brands,
street names, ad posters and stickers are your own invention (fictional brands, a fictional city "Port Sallow"), in a
plausible mix of English with some Spanish and Japanese-style words; keep text short and legible where it would be.

## How the game uses the kit (so your pieces fit)
Streets are laid out by the game on a 1 m grid, in any shape: straight runs, curves, T junctions, crossroads, dead ends.
The game generates the large flat surfaces itself (asphalt carriageway and pavement slabs as meshes of any outline,
textured with tiling photo-scanned materials) and places YOUR pieces along and on them:
- **Linear pieces** (kerbs, gutters, rails) are placed end to end and **bent by the game along curves** (Unreal spline
  meshes) and scaled along their length (0.5x to 2x). So they are modelled straight along **+X from x = 0 to x = 1.0**,
  **evenly subdivided along their length (an edge loop at least every 5 cm)**, detail spread evenly, nothing that looks
  wrong when stretched or bent, and both ends cut square so neighbours meet without a gap.
- **Placed pieces** (manholes, drains, street furniture) are dropped where the game decides.
- **Breaking:** the game breaks every model itself (it splits each model into its separate mesh parts and cracks each
  part like its material, steel bends/snaps, concrete chunks, glass shatters). So build every model from its **real
  separate parts as separate closed mesh islands** (pole, bracket, arm, lamp head, lens, door, sign plate, bolts may be
  merged into their part), touching where they are fixed, never one welded blob, and never intersecting more than the
  few mm a real fixing does. **No pre-fractured chunks are needed.**

Frame and grid facts (metres): map cells 1.0 x 1.0. **Road surface level is z = 0. Pavement (sidewalk) top is
z = +0.15** (the kerb upstand). In the cross-section of linear road pieces **the road (carriageway) side is -Y and the
pavement side is +Y**; y = 0 is the line where the road surface meets the face of the kerb. Placed props: origin at the
centre of the footprint at ground level (bottom at z = 0), the **front (the side people use or read) faces -Y**.

## Common technical rules
- Work only inside the current folder. Blender 5.3.1:
  `C:\Program Files\Blender Foundation\Blender 5.3\blender.exe -b --factory-startup -P scripts\<script>.py`
  (check `--version` first; only if a script truly breaks on 5.3.1 use `...\Blender 5.2\blender.exe` and say so).
  Python with numpy/Pillow/scipy. Keep every build script in `scripts/` so the kit can be remade.
- Make every texture yourself (procedural, painted, baked from high-poly): no downloaded textures or models.
- Units metres, Blender +Z up, export with Blender's glTF exporter at default settings (Y-up file, as glTF requires).
- **One GLB per piece**: `pieces/<Piece>.glb` holding the piece as named objects (the part names below where given,
  else sensible names), transforms applied (scale 1), every part watertight with consistent outward normals, no
  n-gons, clean non-overlapping UV0. Origins and frames as each piece's table says.
- Real modelled geometry for anything over ~2 mm deep (bevels on every edge, real bolt heads, weld beads, lips,
  real thickness: sheet steel is 2-4 mm, not zero); normal maps for finer detail. Nanite is on, so dense is fine within
  each budget given.
- Materials: a shared library of **at most 12 materials** for your run, names starting with the prefix your brief gives
  (unique to your run: other runs work at once). Texture sets of **4096 x 4096 PNGs** in `textures/`:
  `T_<Material>_BaseColor.png` (sRGB, NO baked light/AO; alpha = opacity only where the brief says), `_Normal.png`
  (OpenGL +Y), `_ORM.png` (R AO, G roughness, B metallic), `_Emissive.png` only for glowing parts. Trim sheets and
  world-scale tiling UVs; texel density at least 1024 px per metre. GLBs reference materials by name and embed the images.
- Emissive (lamps, LEDs, backlit panels) is always its **own material** on its own mesh part, so the game can switch it.

## Weathering and realism (top priority)
Decades of city use in a warm, wet, polluted coastal city: traffic grime and soot band on the bottom 60 cm of
everything near the road, splash dirt, oil and tyre rubber on kerb faces, rust bleeding below every fixing, paint
chipped at edges and impact points (bumper scrapes at 0.4-0.6 m), sun-faded plastics, water staining and efflorescence
on concrete, moss and dirt in joints, gum and litter in corners, stickers and tags on anything at hand height. All
physically motivated (where water runs, where hands touch, where cars hit), never random noise. Roughness varies
hugely (wet-looking grime, dusty tops, polished hand-worn spots). Look at your own renders as a picky art director:
anything that reads as plastic, tiling, CG noise, stretched UVs, baked light, too clean or too uniform gets fixed.
**Do at least one full improvement pass after your first renders** and write in the README what you changed.

## Previews (Cycles on the CPU, another program uses the GPU; 64-128 samples, denoised, AgX, 1600 x 1200)
Rendered from your GLBs re-imported into a fresh scene: a grey concrete/asphalt ground, overcast sky plus a low
warm sun, a 1.8 m human silhouette for scale where useful. Your brief lists which previews.
`contact_sheet.jpg`: all previews in a grid, quality 85, at most 2400 px wide. `pieces.json`: for every piece
`{ "name", "file", "bounds": [[minx,miny,minz],[maxx,maxy,maxz]], "tris", "parts": [...], "materials": [...],
"emissive": [...] }`. `README.md`: piece list, sizes, triangle counts, textures, method, anything not finished.
**Finish everything**: if time is short, make every piece at full quality before any extra variant.

---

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
