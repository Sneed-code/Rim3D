# Limb_BionicLeg (budget 8k tris worn, 2048 textures)
Game use: Bionic leg: an advanced cybernetic leg grown to look like the patient's own leg, cyberpunk style. On top of the natural skin: a handful of thin curved armour plates (satin graphite and pale ceramic, chamfered edges, 1.5 to 3 mm thick) on the outer thigh, the kneecap and the shin; thin dark recessed notch lines and panel seams running along the leg between them (narrow raised-rim channels on the skin, not just texture); two or three tiny cyan status light dots near the knee and a small port at the ankle; a slim metal collar ring over the seam at the top of the thigh. Covers about 30 to 40% of the leg: plenty of skin shows. Keep the sole of the foot bare. Clean, high-tech, a little worn.

## This is a WORN skin overlay for an artificial limb (read carefully: it overrides the item rules above where they differ)

Rim3D colonists who lose an arm or leg get it replaced surgically. This tier restores the colonist's own limb: in game the
body's own natural skin is drawn as usual, and THIS asset is drawn on top of it as a thin overlay that makes the limb read as
artificial. The overlay is skinned to the skin under it (every vertex follows the nearest skin), so it bends exactly with the
body and fits every body shape. It must be thin: every vertex 0.3 to 3 mm off the reference skin (inside the skin is not
allowed), so it never pokes through sleeves.

**Reference body** (in this folder): `limb_reference.glb` and `limb_reference.json`. Import the GLB into Blender with the
glTF importer: you get `Ref_body_CreatorMale` (a 1.84 m male in the game's rest A-pose, metres, Blender Z-up, facing -Y, his
LEFT side is +X), `Ref_<limb>_skin` (the region of the limb; your overlay goes on this skin and must stay on it) and
`Seam_<limb>` (where the limb meets the body). Build for the LEFT limb only, in place on this body, in these exact world
coordinates (the game mirrors it for the right).

Model the overlay pieces directly on the reference skin (shrinkwrap with an offset, then solidify/bevel for thickness, or
project curves onto the skin). Join them into ONE object named `overlay`. Where the limb meets the body, finish at or just past
the seam with a clean edge (a thin collar ring over the seam is good: it marks where flesh ends and the artificial limb starts).

**Deliver** (in this folder, besides the usual README):
1. `<Name>_Worn.glb`: ONLY the `overlay` object (no body or reference objects), in the reference space, one material (two at
   most), textures embedded, plus an `Emissive` colour texture if pieces glow (embedded as the glTF emissive texture).
   Triangle budget 8k triangles.
2. `<Name>.glb`: the item lying on the ground: a whole artificial left leg (a smooth synthetic skin-tone limb shaped like
   the reference body's leg, cut cleanly at the top with a neat socket face) wearing your overlay, joined into one object
   `Body`, small-item convention above (origin at bottom centre, lying on its side, the limb along X, the hand/foot towards +X).
3. Previews: `preview_worn_front.png`, `preview_worn_side.png`, `preview_worn_close.png` (the overlay on the reference body; the
   body shaded in a medium natural skin tone so the look reads), `preview_item.png`, and `contact_sheet.jpg` of all of them.
