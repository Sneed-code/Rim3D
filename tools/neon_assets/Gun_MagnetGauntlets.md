# Shared brief for every Rim3D Codex asset (read this first)

You are making ONE finished, game-ready, photoreal 3D asset for Rim3D, a 3D colony survival game in
Unreal Engine 5.8 (realistic look, like a modern AAA survival shooter; NOT stylised, NOT low-poly cartoon).
Setting: a tropical frontier world in the year 6650; tech is a mix of rugged industrial and worn spacer
gear built and repaired by colonists. Everything should look used: scuffs, chipped paint, dirt in
crevices, sun-faded paint, light rust on steel, finger grease on handles. Original design (do not copy any
existing game's art or any trademark/logo). No text except small generic stencils/warning stripes.

Work only inside the current folder. Use Blender 5.x from the command line (`blender -b --factory-startup
-P <script>.py`; find blender.exe under C:\Program Files\Blender Foundation\ if it is not on PATH) and Python
(numpy/Pillow) to model, UV, texture and export. Keep your build script in the folder so the asset can be
remade.

## Must deliver (in this folder)
1. `<Name>.glb`: one glTF binary exported with Blender's glTF exporter at its default settings (it writes the file Y-up, as glTF requires; do NOT turn off +Y up), metres, +Z up in Blender, real-world scale (check it with a 1.8 m reference human
   while you work), textures embedded.
2. PBR textures, made procedurally or painted by you (no downloaded textures): BaseColor (sRGB, NO baked
   lighting, NO baked shadows or AO in the colour), Normal (OpenGL / +Y), and ORM packed (R = ambient
   occlusion, G = roughness, B = metallic). 2048x2048 unless the brief says otherwise; one material per
   asset if possible, at most three.
3. Clean, non-overlapping UVs in UV0 (lightmap UV1 not needed). Real modelled shape and bevels: silhouettes
   and edges must read up close, not a box with a picture on it. Normal map for small detail
   (screws, panel seams, weld beads, knurling).
4. Separate named mesh objects for anything that moves or is swapped (names given in the brief); each moving
   part's origin at its real pivot. Everything else joined into the main body object.
5. Triangle budget as given in the brief; no hidden internal faces, no n-gons, consistent outward normals,
   applied transforms (scale 1).
6. Previews rendered from the GLB as re-imported into a fresh Blender scene (Cycles or EEVEE, neutral grey
   studio, soft key light + HDRI-ish sky light, 1600x1200): `preview_front.png`, `preview_side.png`,
   `preview_34.png` (three-quarter from above-front), `preview_close.png` (detail close-up), and
   `preview_scale.png` with a plain 1.8 m grey human silhouette next to the asset. Then
   `contact_sheet.jpg`: all five in one 2x3 grid, quality 85, max 2400 px wide.
7. `README.md`: final size in metres (x, y, z), triangle count, texture list, part names and pivots, the
   axis convention used, and anything not finished.

## Quality bar
Before finishing, look at your own previews critically, as a picky art director would, and fix what looks
fake: flat untextured areas, stretched UVs, floating parts, wrong scale, plastic-looking metal, missing
bevels, baked shadows in the colour. Do at least one improvement pass after the first full render.

## Axis conventions
- Hand weapons: +X out of the muzzle, +Z up, the firing hand's palm on the grip at the origin (0,0,0), the
  weapon's right side towards -Y in Blender. Thrown items: origin at the centre of mass.
- Buildings, turrets and big props: footprint centred on the origin, bottom at z = 0, the front (the side a
  colonist works at, or where the barrel points at rest) facing -Y in Blender. Footprint cells are 1 m.
- Small items lying on the ground: origin at the bottom centre.

---

# Gun_MagnetGauntlets (budget 30k tris for the pair, 2048 textures + emissive, at most 2 materials). DETAIL IS THE PRIORITY.
Game use: the **magnet gauntlets**, a spacer-tech weapon worn on **both hands**: each hand wears one bulky sci-fi
electromagnet gauntlet. Held out together, the pair **thrums with visible electricity and holds a heavy object (5 to
100 kg) floating in front of the hands**, then flings it like a projectile. At melee range it can also shock a machine.
It is a fun, chunky, powerful-looking device. Sneed's own original design: do not copy any game's gravity gun or
gauntlet.

## Shape (real metres), per gauntlet (left is the mirror image of right)
- A **forearm cuff** from just behind the wrist to about 0.30 m up the forearm, about 0.13 m across inside (a forearm
  goes through it), chunky outside (about 0.20 m across): armoured shells with straps and buckles, quick-release clamps.
- On top of the cuff a **capacitor bank**: three or four glowing cyan cells in a cage, cable runs and a small status
  readout (three dots of light), cooling fins.
- Over the back of the hand a **heavy coil housing**, and in front of the palm a big **emitter**: a ring about 0.16 m
  across of copper coil windings in a dark metal frame with a glowing cyan-white core plate in its centre, facing out
  of the palm. Around the ring **three emitter prongs** (curved claws of dark metal with copper tips), lying folded
  along the ring at rest, that open forward 35 degrees when the magnet is on.
- A spinning **coil rotor** (a thick ring of copper windings with gaps) between the cuff and the emitter, turning about
  the forearm axis when charged.
- The fingers stay free inside (the gauntlet covers the back of the hand and the palm edge, not the fingers): leave
  room for a hand with open fingers to sit in it.
## Materials and wear
Dark gunmetal and matte graphite armour with orange-yellow hazard edging, polished copper coils, rubberised black
straps, glowing cyan cells and core. Used: scuffs, worn edges, grime in seams, heat-coloured copper at the emitter, a
burn mark. Emissive: cells, core plate, status dots (cyan-blue).
## Parts and pivots (separate named mesh objects)
For EACH hand (suffix `_R` right hand, `_L` left hand; the left is a mirror image placed 0.4 m along -Y from the right
for the preview, but each gauntlet's own origin is at its own palm):
- `Gauntlet_R` / `Gauntlet_L`: the cuff, capacitor bank, coil housing and emitter frame joined.
- `Rotor_R` / `Rotor_L`: the coil rotor (pivot on the forearm axis).
- `ProngA_R`, `ProngB_R`, `ProngC_R` (and `_L`): each prong, pivot at its hinge on the ring.
- `Core_R` / `Core_L`: the glowing core plate (pivot at its centre), own emissive material.
- Empties `Emitter_R` / `Emitter_L` at the centre of each emitter face, pointing out of the palm (where the game starts
  the electric arcs).
Axis: hand-weapon convention per gauntlet: **the palm centre at the origin**, the fingers and the emitter's facing
along **+X**, the forearm running back along -X, the back of the hand up (+Z) at rest (the hand held flat, palm down);
the right gauntlet's thumb side towards +Y. State in README how the left one is placed.

## Animation (this asset must move)
- `Charge`: 0.6 s: the prongs swing open 35 degrees, the rotors spin up from still to 4 turns per second, the cores
  scale 1.0 to 1.15. Holds the last pose.
- `Hold`: seamless 1 s loop: rotors steady at 4 turns per second, prongs trembling 2 degrees, cores pulsing 1.1 to 1.2.
- `Fire`: 0.35 s: the prongs snap forward 10 more degrees and back, the cores flash to 1.4 and drop to 1.0, the rotors
  keep spinning.
- `Release`: 0.8 s: rotors spin down, prongs fold back flat, cores to 1.0.
- Put each action in the GLB as its own glTF animation (Blender actions pushed to NLA tracks, exported by the glTF
  exporter), named exactly as above, 24 fps, linear interpolation for loops so they loop seamlessly. Both hands move
  together in every action.
- Every moving part named in the brief must be its own mesh object with its origin at the real pivot, and the actions
  must move only those parts (never the gauntlet bodies).
- Render `preview_anim.gif`: three-quarter view of the pair, 800x600, 48 frames covering Charge, Hold, Fire, Release,
  looping, so each motion is clearly visible. Check it plays.
- Extra previews: `preview_worn.png`: the pair on a plain grey mannequin's forearms (hands held out in front, palms
  forward, as if holding something between them) to show scale; `preview_emitter.png`: a close-up of one emitter face.
- List the actions, their frame ranges, lengths and the frame rate in README.md.
