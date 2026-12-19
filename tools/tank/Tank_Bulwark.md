# Tank_Bulwark: the Bulwark main battle tank  [Codex Astra 6.3]

Budget: whole file at most **420k triangles**; any one assembled tank (hull + one variant per plate slot + running
gear with track links) at most **260k**. Textures as listed below. At most 3 materials + emissive. REALISM IS THE
PRIORITY: this is the biggest, heaviest machine in the game and is seen from 3 m away (a colonist climbing on it) as well
as from the overseer camera 60 m up.

`concept.png` in this folder is the look to match (sneed's picture): a large, low, heavily armoured **main battle tank**,
olive drab, mud and dust caked, everything covered in **bolted add-on armour plates** with rivets and weld seams, some
plates bare light-grey composite, **seven big road wheels** per side behind deep **side skirts**, **chunky modelled
steel track links** with grousers, rear drive sprocket, front idler, a wide angular **welded turret** with sloped cheek
armour, a long **120 mm smoothbore gun with a fluted muzzle brake**, a boxy **gunner's sight** in the right cheek, a
**commander's cupola** with a rotating panoramic sight, a small **remote weapon station** (camera box + machine gun) on
the roof, two whip **antennas**, a **turret bustle rack** with canvas bags, ammo boxes and jerry cans, engine **grilles**
on the rear deck, twin **light clusters** and **tow shackles** on the front, smoke grenade dischargers. Match its
proportions and character; you may add realistic detail it implies (periscopes, grab handles, lifting eyes, tow cables,
fire extinguisher handles, spare track links bolted on as armour). ORIGINAL design: no real brand, insignia, numbers,
flags or text; only small generic hazard stencils. A machine, not a living thing.

## Size (real metres; check against 1.8 m humans)
- Hull **7.6 m long, 3.7 m wide over the skirts, 2.45 m to the turret roof** (about 2.9 m to the top of the cupola
  sight, antennas extra), ground clearance 0.48 m, **9.8 m long with the gun forward**. Track 0.64 m wide, track
  centres 2.9 m apart, track contact length 4.9 m. Road wheels 0.72 m diameter (rubber tyred, twin wheels), drive
  sprocket at the REAR (0.70 m, 11 to 13 teeth), idler at the FRONT (0.66 m), three small return rollers per side.
- Turret ring 2.2 m; gun trunnions 2.05 m above the ground; barrel 5.3 m from trunnion to muzzle.
- Combat weight 62 t (write it in rig.json; the game uses it).

## Parts (rigid, separate named objects, each origin at its real pivot; NOT skinned, no armature)
- `Hull` (everything fixed, joined: hull, deck, grilles, lights, tow hooks, fixed tools; NOT the slot plates).
- `Turret` (yaw about +Z through the turret ring centre; everything on the turret that is not listed below).
- `Gun` (mantlet + breech + coax machine gun; pitch about the trunnion axis, Blender X; origin on that axis at the
  barrel's centre line). Elevation -9 to +20 degrees.
- `Barrel` (tube + fume extractor + muzzle brake; origin on the barrel axis at the trunnion line; it **slides back 0.45 m
  along its axis** on firing: the game moves it; the tube must stay hidden inside the mantlet when slid back).
- `CupolaSight` (commander's panoramic sight head, yaw about its own vertical axis), `RWS` (remote weapon station base,
  yaw) and `RWSGun` (its machine gun + camera box, pitch, -15 to +60).
- `HatchCommander`, `HatchLoader`, `HatchDriver` (hatch lids; origin on the hinge axis; write each one's hinge axis
  and open angle in rig.json; the opening underneath is a real dark hole with a rim, not painted).
- `Antenna1`, `Antenna2` (whips: origin at the base mount; the game sways them).
- Running gear per side S in {L, R}: `RoadWheel{S}1`..`{S}7` (front to back; origin at the axle centre, spin axis
  Blender X), `Arm{S}1`..`{S}7` (torsion bar trailing arms; origin at the hull pivot; the wheel hangs off the arm's
  other end), `Sprocket{S}`, `Idler{S}`, `Roller{S}1`..`{S}3` (return rollers), each origin at its axle.
- **Tracks:** `TrackLink` (ONE link: steel shoe with rubber pad and grousers, two pin bosses, end connectors, centre
  guide horn; origin at the centre of its front pin, the link lying flat on the ground, its length along -Y (front of the
  tank), its width across X; about 400 to 900 triangles; it is instanced about 85 times per side by the game). Write in
  rig.json `trackPath` for each side: the closed loop through the pin centres (at least 240 points, metres, Blender axes,
  in the direction the top run moves when driving forward), going round the sprocket teeth, idler and under the road
  wheels at rest, with a natural sag between return rollers; `linkPitch` (metres) and `linkCount` (an integer so that
  linkCount x linkPitch equals the loop length to within 1 mm). ALSO deliver `TrackL` and `TrackR`: all links joined along
  that path (the far-distance stand-in and for previews).
- **Swappable armour plate slots** (see below): objects `Plate_<Slot>_<V>`.
- Breakable pieces that fly off when it is wrecked (also separate objects, origin at their centre of mass):
  `Stowage1`..`Stowage6` (bags, boxes and jerry cans on the bustle rack), `LightFL`, `LightFR`, `SmokeLauncherL`,
  `SmokeLauncherR` (the discharger banks), `ToolRack` (shovel, crowbar, tow cable on the hull side), `Fender{S}F` (front
  mud guards). The plates in the slots also fly off.

## Swappable armour plate variants (the game picks one variant per slot at random for each tank built)
Every slot has three variants A, B, C. All variants of a slot share the SAME origin (the slot's mount point on the hull
or turret) and fit the same space so any combination looks right: no gaps showing bare mounting points, no
interpenetration, bolt holes line up. Slots (names exactly):
- `SkirtL1`..`SkirtL6`, `SkirtR1`..`SkirtR6`: side skirt panels over the track, front to back.
  A = thick riveted steel skirt plate with rubber flap at the bottom; B = rows of explosive reactive armour bricks
  bolted on a skirt plate; C = colony-made: welded spare track links and scrap plate over a thin skirt.
- `CheekL`, `CheekR`: turret front cheeks. A = angled light-grey composite block with bolt rows (as in concept.png);
  B = reactive armour bricks in a wedge; C = spaced armour: a plate on stand-off posts with a gap.
- `TurretSideL`, `TurretSideR`: A = welded stowage bins with latches; B = reactive bricks; C = slat (bar) armour cage.
- `Glacis`: hull front. A = bolted appliqué plate (light grey, as in concept.png); B = reactive bricks; C = colony
  field armour: sandbags on a welded frame with a few logs and a tarp.
- `Bustle`: turret rear rack. A = basket with canvas bags and ammo boxes (as concept.png); B = slat cage with jerry
  cans; C = tarp-covered crates with cargo straps.
- `HullSideL`, `HullSideR` (above the skirts, along the hull top edge): A = stowage boxes; B = reactive bricks;
  C = spare road wheel and track links.
Variants must differ clearly in silhouette, not only in texture.

## Materials and colour schemes
- `M_Hull` (hull, turret, gun, hatches): 4096 textures. `M_Running` (wheels, sprockets, rollers, track link, arms):
  2048. `M_Kit` (all plates, stowage, canvas, optics, lights, antennas, launchers): 4096. Emissive for lights, sight
  glass glints and the RWS camera lens, as an emissive map on M_Hull/M_Kit (dark except those).
- Paint: worn **olive drab** as in concept.png (sun-faded, chipped to primer and bare steel on edges, rust streaks from
  bolts, oily grime round hatches and the engine deck, heavy **mud and red dust** on the lower hull and running gear,
  dusty top surfaces). Rubber, canvas, glass, bare steel and brass keep their own colours.
- Deliver colour SCHEMES as alternative BaseColor maps for M_Hull and M_Kit, same UVs and same wear/mud/dirt, only the
  paint changes: `_Olive` (the concept), `_Desert` (sand tan), `_Grey` (dark urban grey), `_Jungle` (three-tone green,
  brown and black camouflage with hard soft-edged blobs that flow across panels), `_Arctic` (worn white over grey). Also
  a **paint mask** per material (`T_..._PaintMask.png`, white where paint is, black for rubber/canvas/glass/bare
  metal/mud) so the game can tint later.
- ALSO a **burnt** set for all three materials (`_Burnt` BaseColor and ORM): blackened, blistered paint, soot, burnt
  rubber, red-brown heat rust, same UVs, for the wreck.
- No baked lighting, shadows or AO in any colour map. Names: `T_Tank_Bulwark_<Mat>_<Map>[_<Scheme>].png`.

## Empties (named exactly; positions and, where a direction matters, the empty's -Y axis pointing that way)
`MUZZLE` (barrel tip, parented to Barrel), `COAX` (coax MG muzzle, parented to Gun), `RWS_MUZZLE` (parented to RWSGun),
`SMOKE_1`..`SMOKE_8` (discharger tube mouths, pointing where each grenade flies), `EXHAUST_L`, `EXHAUST_R` (rear deck
exhaust outlets, pointing up/back), `ENGINE` (engine centre, rear hull), `AMMO` (the turret's ammunition rack in the
bustle: where a cook-off flame vents), `FUEL_L`, `FUEL_R` (fuel tanks), `LIGHT_L`, `LIGHT_R` (headlights), `TAIL_L`,
`TAIL_R`, `CMD_HEAD` (where a commander's head and shoulders stand out of the open cupola hatch), `DRIVER` (driver's
eyes), `CLIMB_L`, `CLIMB_R` (a foot step on the hull side by the turret, where a colonist climbs up), `ROOF_STAND`
(where a colonist stands on the hull roof beside the commander's hatch before dropping in).

## rig.json
Every part's pivot, axis and limits, every empty's position (and direction), wheel and sprocket radii, the track paths,
link pitch and count, the road-wheel arm travel (wheel up 0.30 m, down 0.20 m from rest, arm angles at each), turret
traverse 360 at 40 degrees a second, gun elevation limits, barrel recoil 0.45 m, the mass, and a list of `hitSpheres`
(centre x, y, z, radius in metres; 8 to 14 spheres covering hull and turret). Also `slots`: each slot's name, origin and
its variants' object names.

## Animation (glTF actions, 30 fps; for checking and previews; the game drives the parts itself)
`Idle` 2 s loop (engine shake, antennas swaying), `Drive` 2 s loop (wheels, sprockets, idlers and rollers turning, the
links travelling round the path by whole link pitches so the loop is seamless), `Turret` 4 s (turret traverses 90
degrees and back, gun elevates to +20 and depresses to -9), `Fire` 1.5 s (barrel slams back 0.45 m in 0.06 s and returns
in 0.9 s, the hull rocks back 1.5 degrees on its suspension and settles, antennas whip), `Hatches` 2 s (all three hatches
open and close), `Wreck` 3 s (ammunition cook-off: the turret lifts and tumbles off sideways, plates and stowage fly off,
burnt textures).

## Extra previews
`preview_variants.png` (four tanks side by side with different random slot variants AND different colour schemes, same
camera), `preview_slots.png` (each slot's three variants in a labelled grid), `preview_tracks.png` (low close-up of the
sprocket, links and road wheels), `preview_turret.png` (turret at 45 degrees with the gun up 15 and the barrel in recoil),
`preview_hatches.png` (hatches open, a 1.8 m grey human standing on the roof at ROOF_STAND), `preview_wreck.png`
(wreck pose with burnt textures), `preview_anim.gif` (all actions, labelled). Put the variants and wreck previews in the
contact sheet too.

## README
Add: triangles of the default build and of each slot variant, texture list, how the track path and link count fit,
and anything not finished.
