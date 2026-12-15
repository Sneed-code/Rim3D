# Rules for every gun remake job  [Codex Astra 6.3, medium]

These add to the general Astra rules above and **win where the two differ**. This is a **video game art asset**:
a hero weapon model seen in first person at 30-60 cm in a photoreal Unreal 5 game. Model the outside of the weapon
and the parts a player sees move (slide, bolt handle, hammer, trigger, magazine, cylinder, pump, cover, barrels); no
hidden internal mechanism is wanted, and no real-world specifications. Every gun in the game is being remade to one
contract so a later step can play shared motion-capture body reloads on all of them: the hands are pinned by IK to
the grip points you mark, and each gun plays its own part animations at the moments the body clip says. **Names,
frames and points in this contract are read by scripts: get them exactly right.**

## FINAL QUALITY ONLY (sneed's rule; a first attempt was rejected)
- **No drafts, no placeholders, no "simplified" or "approximate" anything, no shortcuts.** The general rule "a
  complete job at slightly lower detail beats a perfect half" does **not** apply here: this job makes ONE gun and
  must make it to the standard of a current AAA first-person shooter's hero weapon. Take the time that needs (hours
  are fine); do not stop early to save time or tokens.
- A previous attempt (in `v1/` if present) was rejected for lacking detail: 20-50k triangles, flat panels, simplified
  motion, decorative shells, missing sockets and clips. Do not reuse its geometry; you may read its scripts.
- Do not write limitations into the report as an excuse: if an acceptance check fails, keep working until it passes.

## Look
- Extreme photorealism, as in a current AAA shooter seen in first person at 30-60 cm: machined steel with tool marks,
  parkerised and blued finishes, anodised aluminium, glass-filled polymer with fine stipple, rubber, worn cerakote.
  Wear where hands and holsters rub (bright steel on edges, polished slide serrations, shiny trigger face), carbon
  fouling round the muzzle and ejection port, a faint oil sheen in the action. Tropical frontier use: light dust in
  recesses, a little surface rust on exposed steel screws. No mud, no heavy damage on the clean asset.
- A believable, original exterior design (no copied real product, no brand marks or real trademarks), with every
  part a player sees move modelled as its own clean piece that moves the way such a part visibly moves. Small stencils allowed: calibre, serial, safe/fire marks (S F A), arrows.
- Industrial guns look like 21st-century firearms aged by use; spacer guns (energy family) look like believable
  far-future military hardware: same real-world finishes, panel lines, fasteners, cooling fins, power cells, small
  status lights; no glowing toy colours.
- Everything you can see from 30 cm is geometry: rails, screws, pins, springs where visible, the rifling at the
  muzzle, extractor claw, ejection port edges, sight posts and apertures, the rounds in the magazine.
- Detail you must model (where the gun has it), each checked in a close-up render: bevelled and chamfered edges on
  every part (no hard 90-degree CG edges), machining and tool marks, slide/handle serrations, knurling and stippling
  as real geometry or a 4K normal map baked from high-poly, every screw/pin/rivet head with its slot, springs and
  extractor where visible, sight posts and apertures with inserts, rail slots, sling points, magazine lips and the
  rounds in them, the crown and bore at the muzzle, the ejection port's inner edges, small stamped/stencilled
  markings, rubber and polymer grip texture.
- Triangles per gun (all parts, not counting loose rounds and casings): **pistol 90-150k, rifle/shotgun/energy
  140-250k, heavy/launcher 160-300k** of real shape (no padding by plain subdivision). Textures 4096 px for the body
  (over 2048 px per metre), 2048 px for magazines, rounds and small parts. Bake normals and AO from a high-poly
  version; base colour has no baked light.

## Wet look
The game makes everything wet in rain by lowering roughness toward a water film and darkening porous materials (it
does this itself from your maps), so the maps must be physically right: true metallic 0 or 1, roughness per material
(oiled steel 0.25-0.4, parkerised 0.5-0.65, polymer 0.55-0.75, rubber 0.8-0.9, wood 0.6-0.8 with grain), and a
separate **`T_<Def>_WetMask.png`** (2048 px greyscale: white where water beads and runs and stays glossy longest:
upper faces, recesses, grooves, porous wood and rubber; black where it sheds fast). On the contact sheet add a
**wet render** (your own wet material: roughness pulled toward 0.1 by the mask, porous areas darkened, small water
beads) beside the dry one, so sneed can see it shine.

## Acceptance checks (run them; write the results as a table in REPORT.md; fix and rerun until all pass)
1. Triangle count inside the range above; textures at the sizes above; every material has BaseColor, Normal, ORM.
2. Every bone, socket and hand point in this contract that applies to the gun exists with the right parent and axes
   (script check, listed by name).
3. Every core clip and every family clip for this gun exists under its exact name, with its events, and moves the
   right bones (script check); `anim_sheet.jpg` shows each one.
4. Close-up renders at 25-40 cm (muzzle, action and ejection port, grip and trigger, magazine and well, sights) in
   `closeups/` show the detail list above; name each close-up in the report against the items it shows.
5. Old model, previous attempt and new model side by side in `compare.jpg`: the new one is clearly more detailed.
6. The GLB re-imports into Blender cleanly with all actions and rigid weights.

## Frame and units (differs from the general rules)
- Blender metres. **Muzzle points along Blender +X, up is +Z, the gun's right side (the ejection side for a
  right-hander) faces Blender -Y.** The **origin is the centre of the firing hand's palm on the grip** (where the web
  of the hand sits under the beavertail or tang, half way into the grip). Transforms applied, scale 1.
- Keep the old model's overall size within +-10 % (the job lists each muzzle distance) so sights, holsters and back
  carry still fit. Better proportions than the old model are welcome inside that.

## Rig: one armature per gun, rigid parts
- Export each gun as `<Def>/<Def>.glb` with one armature named `<Def>_Rig` and one skinned mesh `<Def>` (parts as
  separate material slots or objects all skinned to the same armature). Every vertex weighted 100 % to one bone
  (rigid parts, no blending). Rest pose = **ready to fire**: magazine in, round chambered, hammer or striker cocked,
  bolt/slide forward, safety on fire, dust covers closed, bipods folded.
- Bone names (use the ones that exist on the gun; add more as `<Part>` in PascalCase if a gun needs them):
  `Root` (at the origin, parent of all), `Body`, `Trigger`, `Hammer`, `Safety`, `MagRelease`, `Slide` or `Bolt` or
  `BoltCarrier`, `BoltHandle`, `ChargingHandle`, `BoltRelease`, `Extractor`, `DustCover`, `Mag` (parent of
  `MagFollower`, `MagSpring` and the rounds `MagRound_01..NN` top first), `ChamberRound`, `Cylinder` (`Crane`,
  `EjectorRod`, `CylRound_01..06`), `Pump`, `LoadingGate`, `TubeRound_01..NN`, `FeedCover`, `FeedTray`,
  `Belt_01..NN` (one bone per visible link+round), `AmmoBox`, `BarrelCluster`, `Breech`, `Tube_01..03`,
  `Rocket_01..03`, `Cell`, `CellLatch`, `Vent_L/R`, `BipodLeg_L/R`, `Sight` (flip-up parts).
- **Visible rounds:** model the top rounds that can be seen in the mag lips, the tube, the cylinder or the belt as
  separate bones, so the game can hide spent ones by scaling a bone to zero. A box magazine shows its top 3-4 rounds
  plus a witness-hole column if it has one; `MagFollower` slides up as rounds run out (the game drives it from the
  round count, so make its travel a straight line along the bone's own +Z from full (rest) to empty).
- Separate meshes in the same GLB, also on their own (not skinned): `<Def>_Mag` (full) and `<Def>_MagEmpty` (follower
  up, no rounds) with origin at the mag's top-centre seat point, `<Def>_Round` (a live round) and `<Def>_Casing`
  (fired, mouth slightly flared, origin at its centre). Shotguns: `<Def>_Shell` and `<Def>_ShellSpent`. Launchers
  and energy guns: their projectile/cell as `<Def>_Round` and the spent cell or empty can as `<Def>_Casing`.
  The game uses these for dropped mags, carried mags, loose rounds and ejected casings.

## Points (bones with no mesh, all children of `Root` or of the moving part they ride on)
Sockets, +X of each points the way the thing goes:
- `S_Muzzle` (at the crown, +X out), `S_Eject` (in the ejection port, +X the way casings fly: right, a little up and
  back), `S_MagWell` (where the mag seats, +X the direction it slides in), `S_Sight` (the eye point behind the rear
  sight or optic, on the line of sight), `S_Stock` (centre of the butt pad, on the shoulder), `S_Chamber` (the
  chamber mouth, for a peek-check), `S_Heat` (hottest point of the barrel, for heat shimmer). Energy guns also
  `S_CellGlow`.
Hand points, the IK targets the body pins its hands to. Each is a palm frame: **origin at the centre of the palm,
+X along the fingers, +Z out of the back of the hand, +Y toward the thumb**, so a hand placed on it holds that part
correctly. Put each one on the part it moves with (`G_ChargingHandle` on `ChargingHandle`, `G_Pump` on `Pump`, ...):
- `G_Main` (firing hand on the grip, = origin), `G_TriggerFinger` (fingertip on the trigger face), `G_Off` (support
  hand where it holds when aiming: handguard, foregrip, pump or under the launcher), `G_OffHip` (support hand at
  low ready if different), `G_MagGrab` (support hand gripping the inserted mag, on `Mag`), `G_MagWell` (that same
  grip when the mag is at the well mouth, ready to insert), `G_MagRelease` (thumb or finger tip on the release),
  `G_ChargingHandle` / `G_SlideRear` (overhand rack: palm over the rear serrations) / `G_BoltHandle`,
  `G_BoltRelease`, `G_Pump`, `G_LoadingGate` (thumb pushing a shell in), `G_Cylinder` (support thumb pushing the
  cylinder out), `G_EjectorRod`, `G_FeedCover`, `G_Belt` (left hand laying the belt on the tray), `G_Breech`
  (hand opening the action), `G_Tube` (hand sliding a rocket in), `G_Cell` (hand gripping the cell), `G_Carry`
  (carry handle if any).

## Gun animations (on the gun's own bones only; no hands)
30 fps, each an action exported in the GLB under exactly these names. Moves must look mechanical and real: fast
snaps for springs (a slide returns in 2 frames), ease only where a hand moves a part. All guns get the **core set**;
the job lists each family's extra clips. Frame 0 of every clip = the rest pose unless the clip says otherwise.
- `Fire` one shot: trigger pull, hammer fall, the action cycles (slide or bolt back and forward), `ChamberRound`
  re-shown at the end. Automatic guns: the cycle is one shot long (the game loops it per shot).
- `FireLast` the last round: as Fire but the action **locks open** (slide back, bolt held open, follower up) and
  stays there at the end.
- `Dry` trigger pull on an empty gun: trigger and click only, no cycle (starts from the locked-open or closed pose
  as the family says).
- `MagOut` release pressed, mag drops free of the well (ends with the mag 15 cm below the well, so the body clip can
  catch or let it fall; the game swaps in a loose `<Def>_Mag` there).
- `MagIn` mag from the well mouth to seated, with the last 1 cm a hard seat.
- `Chamber` from locked open (or empty and closed) to ready: the charging handle, slide, bolt or pump is pulled back
  and released, a round goes up. `ChamberRelease` the same from locked open by the bolt or slide release only.
- `Check` press-check / mag check: the action pulled 1 cm to show brass in `S_Chamber` and back (or the mag half out
  and back in for guns that can't press-check).
- `Jam` the gun stops with a fault: a stovepipe (a casing caught upright in the port, slide/bolt 1 cm short of
  closed) or a double feed for open-bolt guns. Ship the stuck casing as its own bone `JamCasing`.
- `ClearJam` from the Jam pose: rack hard, the stuck casing flies out (animate `JamCasing` out of the port then
  scale it to zero), back to ready.
- `Inspect` a 3-4 s idle fidget for the gun only (safety flick, small action movement) the body can play over.
For every clip, in `manifest.json` list its frame count and its **events** with frame numbers, using these names
where they apply: `TriggerBreak`, `Shot`, `CasingOut`, `ActionBack`, `ActionForward`, `LockOpen`, `MagReleased`,
`MagFree`, `MagAtWell`, `MagSeated`, `HandleGrab`, `HandleBack`, `HandleRelease`, `RoundUp`, `ShellIn`,
`PumpBack`, `PumpForward`, `CylOpen`, `CasingsOut`, `CylClosed`, `CoverOpen`, `BeltOn`, `CoverClosed`, `BreechOpen`,
`ShellOut`, `BreechClosed`, `CellOut`, `CellIn`, `ChargeUp`, `SpinUp`, `SpinDown`, `JamClear`. The body reloads
are timed against these events and the sounds are played on them.

## Damage and wear
Weapons don't break into chunks, but each gun ships `T_<Def>_Wear.png` (greyscale, 2048 px: white where wear,
scratches, rust and grime build up first) so the game can make a worn or damaged gun look it.

## Deliver (per job folder)
- `<Def>/<Def>.glb` + its PNGs beside it for every gun, one `manifest.json` (per gun: size in cm, bones with their
  part and pivot, every point with position and axes, every clip with frames and events, round counts per visible
  bone list, triangles), `contact_sheet.jpg` (each gun: right side, left side, 3/4 front, top, a 30 cm first-person
  view over the sights, an exploded parts view, and a 1.8 m figure for scale), `anim_sheet.jpg` (each gun: 4 key
  frames from each clip with the frame number under it), `compare.jpg`, `closeups/`, `T_<Def>_WetMask.png`, `REPORT.md`
  with the acceptance table, `scripts/`.
- Do not make sounds in a model job: the sound jobs make them against the event names above.
