# Limb_MechanicalArm (budget 14k tris worn, 2048 textures)
Game use: Mechanical arm: a rugged industrial robot arm, human sized. Load-bearing steel and dark graphite-polymer frame, exposed hydraulic pistons along the upper arm and forearm, braided cable bundles and hoses, chunky servo housings at the shoulder, elbow and wrist with bolted caps, armoured steel finger segments with rubberised grip pads, a small vented actuator pack on the forearm. Scuffed gunmetal and worn safety-yellow paint on a few covers, oil at the joints, light rust in crevices. The `cuff` is a heavy bolted steel shoulder mount with a thick rubber gasket lip where it meets the skin. Reads clearly as a robot arm from across a room. It may stand up to 15 mm past the skin (not 10) at the joints.

## This is a WORN artificial limb (read carefully: it overrides the item rules above where they differ)

Rim3D colonists who lose an arm or leg get it replaced surgically. This asset is drawn ON the colonist's body in game: it
rides the body's skeleton, bends at every joint with all animations (walking, running, sword swings, gun holds, finger grips)
and is scaled to every body shape. It must look seamless: a snug socket/cuff hugging the shoulder (arm) or upper thigh (leg),
never floating, never gore.

**Reference body** (in this folder): `limb_reference.glb` and `limb_reference.json`. Import the GLB into Blender with the
glTF importer: you get `Ref_body_CreatorMale` (a 1.84 m male in the game's rest A-pose, metres, Blender Z-up, facing -Y, his
LEFT side is +X), `Ref_<limb>_skin` (the skin that is HIDDEN in game while the limb is fitted) and `Seam_<limb>` (the edge of
that hidden skin). `limb_reference.json` has the exact head/tail of every left arm and leg bone (`bones`) and the seam points
(`seams`). Build the LEFT limb only, in place on this body, in these exact world coordinates (the game mirrors it for the right).

**Parts = bones.** Every rigid piece is a separate mesh object named EXACTLY after the bone it rides; in game it is weighted
100% to that bone, so it moves rigidly with it. Origins can stay at the world origin (do NOT move the parts away from the body;
apply transforms). Use only these names:
`upperarm_l`, `lowerarm_l`, `hand_l`, `thumb_01_l`, `thumb_02_l`, `thumb_03_l`, `index_01_l`..`index_03_l`, `middle_01_l`..`middle_03_l`, `ring_01_l`..`ring_03_l`, `pinky_01_l`..`pinky_03_l` (each finger segment its own object on its own bone)
plus `cuff`: the socket that hugs the skin over the seam. The cuff is NOT rigid: in game it is skinned to the body's skin under it,
so it bends with the shoulder or hip. It must sit 1 to 6 mm off the reference skin everywhere (follow the skin's shape closely,
like a tight sleeve), overlap the seam by at least 3 cm on the body side and at least 3 cm down the limb, and be a closed,
thick-walled shape (no open edges visible from outside). The cuff's top edge must end in a clean rolled or bevelled lip,
flush to the skin.

**Joints must survive animation.** Elbow and knee bend up to 150 degrees about the joint at the head of `lowerarm_l` / `calf_l`;
the wrist turns +-70 degrees; fingers curl up to 100 degrees at each knuckle; the hip and shoulder swing widely inside the cuff.
Rotate your parts about those bone heads in Blender and check there are no gaps, no exposed open ends and no gross
interpenetration: use ball or hinge joints centred on the bone heads, overlapping sleeves, and end caps.

**Size limits:** every part stays inside the reference skin's volume plus 10 mm (it is worn under sleeves and trousers), except
where the brief says. Keep the overall silhouette close to a human limb of this body so animations, weapon grips and clothes fit.
The hand (arms) must keep the real hand's size and finger layout (fingers on the finger bones) so it can hold weapons.

**Deliver** (in this folder, besides the usual README):
1. `<Name>_Worn.glb`: ONLY the limb parts (no body, no seam, no reference objects), named as above, in the reference space, one
   material (two at most), textures embedded. Triangle budget 14k triangles for the worn limb.
2. `<Name>.glb`: the same limb as an item lying on the ground (small-item convention above: origin at bottom centre, lying on
   its side, joined into one object `Body`, the limb along X, the hand/foot towards +X).
3. Previews: `preview_worn_front.png`, `preview_worn_side.png`, `preview_worn_close.png` (the limb on the reference body, the
   body in plain light grey), `preview_bent.png` (the worn limb posed with elbow/knee bent 100 degrees and fingers curled, made by
   rotating the parts about the bone heads, to prove the joints), `preview_item.png`, and `contact_sheet.jpg` of all of them.
