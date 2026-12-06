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

# Chitinid_Tunnelwyrm (budget 90k tris, 2048 textures, 2 materials). DETAIL IS THE PRIORITY.
Game use: the **tunnel wyrm**, a giant **burrowing centipede-like hive creature**. It travels UNDER the ground (the
game hides it and draws a moving ridge of churned earth), then **bursts up out of the ground** right beside its prey,
rears high and strikes down with huge venom fangs, and dives back into the earth to come up somewhere else. An original
design: think a giant armoured centipede crossed with a burrowing beetle larva and a trapdoor spider's digging tools.
Size: **4.6 m long**, body 0.55 m wide and 0.45 m tall lying flat (top of the back), the head 0.7 m wide, about 260 kg.
When it rears up it lifts the front third of its body **2.2 m** high.

Shape: a broad flat **digging head**: a heavy shovel-like head shield (clypeus) with a sharp serrated front edge for
cutting soil, worn bright on the edge, small deep-set eye clusters, two short thick antennae, a pair of **huge curved
forcipule fangs** (venom claws, 0.45 m each, glossy dark tips with a venom groove and a wet bead at the tip), smaller
maxillae; **18 body segments**, each a wide armoured back plate (tergite) with a raised keel and a serrated rear edge,
overlapping the next one, pale pleated membrane between segments (visible when it bends), a belly of smaller plates;
**one pair of legs per segment** (36 legs): short, strong, spiny digging legs with hooked tips (not thin spidery
legs), the front two pairs larger as **digging rakes** with flat spade-like tibiae; the last segment carries two long
**trailing tail spurs/pincers** (ultimate legs). Soil packed in every crease, mud caked on the legs and belly,
scratches on the back plates, the head shield polished by digging.

Bones, beyond the creature rules below: `Root` -> `Body` -> `Seg01` (behind the head) ... `Seg18` as ONE chain (each
segment's bone at its front joint, so the body bends like a real centipede); `Seg01` -> `Head` -> `FangL/R`,
`AntennaL/R`, `MaxillaL/R`; each segment `SegNN` -> `LegNNL`/`LegNNR` -> `LegNNL_Tip`/`LegNNR_Tip` (two bones per leg);
`Seg18` -> `TailL/R` -> `TailL_Tip/TailR_Tip`. About 130 bones is fine for this one (ignore the ~80 cap).
Speeds: Walk 1.2 m/s (body waves gently side to side, legs ripple in a metachronal wave front to back), Run 6.0 m/s (a
fast slithering rush, low, the legs a blur of waves).
Actions (all beyond the creature rules list are needed):
- `Idle` 4 s loop: lying flat, head lifted a little, antennae feeling, fangs opening and closing, a slow ripple of legs.
- `Walk`, `Run` as above (in place).
- `Attack` ~1.0 s: rears up the front third, then **strikes down** with both fangs, head driving forward and down.
- `AttackBite` ~0.8 s: a fast sideways head sweep with the fangs snapping shut (no rear-up).
- `Threat` 1.5 s: rears up 2.2 m, fangs spread wide, head swaying, tail spurs raised.
- `Hit` 0.4 s flinch. `Death` ~2.0 s: it thrashes, rolls onto its side and curls into a loose spiral, legs curling;
  ends lying still on z = 0.
- **`Burrow` ~2.0 s**: it lifts the head, then **dives head-first down into the ground**: the head shield tips down and
  drives below z = 0 at a steep angle, and the body follows through the same entry point segment by segment like a train
  into a tunnel, legs shovelling, the tail spurs last. **Ends with the whole body below the ground** (z < 0, at least
  0.3 m under everywhere). Below-ground parts ARE allowed in this action and the next.
- **`Emerge` ~1.6 s**: the reverse but explosive: starting fully below ground (the last pose of Burrow, mirrored so it
  comes up facing forward), the **head bursts up out of the ground** at the origin, the front third rears up to 2.2 m with
  fangs spread, then the rest of the body pulls out behind it and it drops into the Idle pose, lying flat on z = 0.
- `Underground` 1 s loop: the whole body below z = 0 moving in place (the game uses it only while hidden; a simple
  ripple is enough).
Extra previews: `preview_rear.png` (Threat pose), `preview_head.png` (close-up of the digging head and fangs),
`preview_burrow.png` (a frame halfway through Burrow, with a flat ground plane drawn at z = 0 so the cut is visible),
plus `preview_colours.png` (see Insect rules).

# Insect rules (sneed 2026-12-04: "really good detail and exo-skeleton like insects")
This is a LIVING insect, so the usual "machine" words in the shared brief do not apply, but build it the way hard-surface
armour is built, because a real insect IS hard armour: an **exoskeleton of separate rigid chitin plates** (sclerites)
with crisp, thick edges you can see, overlapping segment rings on the abdomen, sutures and seams between plates, pits,
fine ridges, keels, spines, hairs (setae) as thin geometry or cards on legs and joints, and **soft pale joint membrane**
visible in the gaps between plates where the body bends (pleated, slightly wet). NO blobby or melted shapes, NO
smooth toy-like surfaces, NO cartoon faces. Study real wasps, hornets, mantises, tiger beetles and ant soldiers:
compound eyes as a dense faceted dome (real facets in the normal map), segmented antennae, mandibles with serrated inner
edges, leg segments (coxa, trochanter, femur, tibia, tarsus with tiny claws) with real joints. Original design, it must
not copy any game's creature: only the general idea "giant hive insect" is wanted.

## Colour per hive (VERY IMPORTANT, the game recolours it)
Different hives have different chitin colours, so the game tints the chitin in the engine. Use exactly these material
slots (names exact):
- `Chitinid_Tunnelwyrm_Chitin`: every hard plate. Its BaseColor must be painted **light and nearly grey** (value 0.55 to 0.85,
  saturation under 0.15) with all the detail (wear, scratches, darker sutures, dirt in creases) in value, plus the
  dark pattern markings in a near-black. ALSO deliver `T_Chitinid_Tunnelwyrm_ChitinMask.png` (2048, same UVs, linear): **R = main
  chitin colour area (1 where the hive colour goes), G = marking/pattern area (stripes, bands, spots; second hive
  colour), B = 0**. The game multiplies the grey by the hive's colour A in R and colour B in G. Also render
  `preview_colours.png`: the insect four times side by side tinted (yellow + black, red + black, pale bone + purple,
  green + brown) by multiplying the BaseColor in a quick shader, to prove the tint looks good.
- `Chitinid_Tunnelwyrm_Soft`: joint membranes, mouthparts' soft inner parts, inside caps: pale yellow-cream, wet (low roughness).
- (no wings on this one): the wings. BaseColor with an **alpha channel** (veins opaque dark, membrane
  alpha about 0.35, slightly iridescent blue-green tint), roughness low, two-sided. Keep wings as separate thin plates
  (2 to 4 mm thick, one-sided cards are fine if marked double-sided).
- Eyes may stay in `Chitinid_Tunnelwyrm_Chitin` (glossy black/very dark red, low roughness from the ORM). No emissive needed.

## Built to come apart (the game severs parts and throws them when it dies or is hit)
Every leg segment, every wing, the head, the antennae, the mandibles, the stinger and each abdomen segment must be
**weighted 100% to its own bone** (rigid, no blending across the cut except the thin soft membrane ring, which may
blend), so cutting along a bone gives a clean piece. Close each part's open end with a **cap of `Chitinid_Tunnelwyrm_Soft`
flesh-coloured, slightly yellow-green inner tissue** (a "cross-section": pale ring of chitin, wet yellowish meat
inside), so a severed leg or a broken wing root shows insect insides, not a hole. Its blood is yellow; the game draws
that.

## Rig and actions
### Creature rules (rigged and animated)
These override the building/hand-weapon parts of the shared brief:
- One `Armature` with a clean bone hierarchy (root bone `Root` at the ground under the body centre, then
  `Body`/`Pelvis`, spine/segments, every leg, arm, wing, head and stinger as its own bone chain), and ONE skinned mesh
  object parented to it (armature modifier). Hard-surface parts may be weighted 100% to a single bone (rigid
  skinning is fine and preferred for armour plates); soft joints (cables, hoses, insect joints) may blend two bones.
  No shape keys, no constraints or drivers left in the export (bake them into the actions), no IK bones needed at
  runtime. Max 4 bone influences per vertex, at most ~80 bones.
- Real size in metres, standing in its rest pose with feet on z = 0, facing **-Y** in Blender (the glTF exporter makes
  that the file's +Z forward; say in README which way it faces). Origin and `Root` at the ground under the body.
- The actions below, each its own glTF animation (Blender actions pushed to NLA tracks, exported by the glTF exporter,
  "Animation > Group by NLA track" default), named exactly as written, 30 fps. Loops must loop seamlessly (first
  frame = last frame pose). Walk/Run are **in place** (the root bone does not travel; the game moves the creature):
  feet plant and push back with no sliding against the speed given, so the game can match it.
  - `Idle`: 4 s loop: breathing/servo sway, a small head or sensor turn, weight shift.
  - `Walk`: one full stride cycle in place, at the walk speed given below.
  - `Run`: one full stride cycle in place, at the run speed given below.
  - `Attack`: about 0.9 s, its melee strike (or the brief's attack), starting and ending in the Idle pose.
  - `Hit`: 0.4 s flinch, back to Idle pose.
  - `Death`: about 1.5 s collapse onto the ground (body ends lying still on z = 0, nothing below the ground), held on
    the last frame.
- Render `preview_anim.gif` (three-quarter view, 800x600, every action one after another, each labelled in the corner)
  and check it: no feet sliding, no parts flying apart, no mesh tearing at joints, death ends on the ground.
- Test the export: re-import the GLB in a fresh Blender, check the armature, skin and all six actions are there and
  play, and render the previews from that re-import. List bones, actions (frames, length) and the walk/run stride
  length per cycle (metres) in README.md.
- Triangle budget as given; 2048 textures (BaseColor, Normal, ORM, plus Emissive for eyes/lights), one material if
  possible.
- Also write `rig.json`: every bone's head and tail in metres (Blender axes).

