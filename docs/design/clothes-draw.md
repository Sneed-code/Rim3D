# Clothes on pawns

Code: `game/Source/Rim3D/PawnActor.*` (`ApplyApparel`, the skin layer, the worn meshes), `PawnSubsystem.*`
(`MakeApparel`, `ApparelKey`, `GetClothesAsset`), `Rim3DEditor/ClothesArtCommandlet.cpp` (the garment
material and the bare skin meshes). Smoke test: `clothes` (`tools/smoke.ps1 -Test clothes`). Task U16. Unreal
side only; the sim ([apparel.md](apparel.md), C15) is untouched. The meshes are A5's ([looks.md](looks.md)).

**The sim decides, Unreal shows.** What a pawn wears is `ThingView::firstApparel` and `apparelCount` into
`Snapshot::apparel` (item, def, stuff, `hitPointShare`). Unreal draws exactly that list and nothing else; taking
clothes off, stripping, a piece wearing out (`ApparelDestroyed`) and putting on a new one are all just the list
changing.

## What is on a MetaHuman

Kellan's MetaHuman body only has hands and feet; his hoodie and trousers are what cover the rest. So:

1. **Kellan's own top and trousers are hidden** (the shoes stay: the sim has no footwear yet).
2. **A skin layer** is always drawn: `SK_Body_Bare_0` (torso and arms) and `SK_Body_Bare_1` (legs), copies of the
   hoodie and cargo trousers (hood and hands cut away, 1.2 cm slimmer) on the garment material, coloured with the
   pawn's skin (`FSimPawnLooks::Skin`). Where nothing is worn this is what shows. With the PawnFaces assets it is drawn
   with `M_PawnBareSkin` instead (V2b, [looks.md](looks.md)): lit like the face and hands, in the pawn's skin colour, with
   a fine tiled skin normal (the skin texture's UVs do not fit these meshes). The shape is the loose hoodie's, so a bare
   pawn looks a little padded.
3. **Each worn piece** puts its `visual.worn` meshes on over the skin, in the order the sim lists them (the order
   put on; the garments' thickness grows by layer, A5): a skinned mesh follows the same leader pose as the
   hoodie did and gets the same body-shape morphs (`Thin`, `Heavy`, `Female`...), so it fits every body type; a
   mesh with a `bone` (hats) is attached to that bone of the MetaHuman's body.
4. **Hair** hides while a piece with `apparel.hidesHair` (tuque, simple helmet) is worn; the cowboy hat lets it show.

Since the real body ([looks.md](looks.md), character creator step 1) the MetaHuman's own body is the engine's whole body,
all skin, so steps 1 and 3 stay but there is no skin layer (step 2): where nothing is worn, and through torn holes, the
body shows. The skin layer is only made for older generated assets.

If the clothes assets (or the looks assets) are missing, Kellan's own clothes stay and nothing else changes.
Mannequins have no clothes. A pawn's meshes are remade only when the list's items, defs or stuffs change.

## Tint and tear

One material, `M_Garment` (made by the ClothesArt commandlet), for everything: base colour, a mask and a custom
primitive data input, so no material instance is made per pawn. Index 0 to 2 is the cloth's colour, 3 the wear.

- **Tint**: a piece made of a stuff takes the stuff's `visual.color` (cloth, leather, devilstrand...); a piece with
  none (the flak vest) keeps its own colour.
- **Torn look**: wear is 0 down to 70% of the hit points and grows to 1 at none, in sixteenths. The material cuts holes
  where a noise on the garment's UVs is under 55% of the wear (the skin layer shows through), edges them dark, and
  darkens the whole cloth by up to 30%. A piece at 5% is mostly holes. Hit points come from the sim's wear and tear
  and from armor absorbing damage (C15), so cloth that has been shot looks it.
- **Destroyed**: the sim takes the piece off the list; its meshes go the same frame.

## MakeHuman bodies (2026-11-20)

The MakeHuman people (the creator's women and men, `docs/design/makehuman.md`) wear real clothes: free MakeHuman
community garments (`.mhclo`, CC0 and CC-BY, list and authors in `assets/makehuman_garments.json`) fitted to the base
body by MPFB.

- **Making them**: `python tools/makehuman/mh_garments.py` (it runs Blender once per base) fits every garment to the base,
  builds the same slider variants as the body so each garment gets **the same morph targets** (a fat, thin, tall or
  muscled body moves its clothes with it), and writes `game/Saved/MakeHuman/<Base>/Garments/<G>/<G>.fbx` plus
  `cover.png`/`cover.json`. `UnrealEditor-Cmd ... -run=MakeHumanArt -Garments` imports them as `SK_MHG_<Base>_<G>` on the
  body's skeleton with one `M_MH_Garment` instance per slot.
- **Women's and men's cuts**: a garment with `bases` is made for that base only (blouse for women; polo and untucked
  shirt for men), and a few have a per-base `.mhclo` (tees, tank, trousers, jeans, uniform jacket, tactical vest).
- **Tearing**: how a piece tears comes from its stuff; `visual.tear` (`Woven`, `Knit`, `Leather`, `Plate`) says it for a
  def itself ([body-health.md](body-health.md), Torn clothes)
- **Cuts**: a def's `visual.cuts` lists the looks a piece can have; `+` joins garments drawn together
  (`"VikingTunic+VikingPants"`). Each item picks one by its id among the cuts its wearer's base has, so the same
  T-shirt always looks the same and a colony in one fabric still looks varied. `check_defs.py` checks the names.
- **Colour is a look, not the stuff** (sneed 2026-11-20): a made-of-stuff garment takes one of 16 clothing colours
  (navy, olive, khaki, greys, browns, denim, maroon...) picked by its item id, over the garment's own shading (its light and dark capped at 1.4x the average, so a bright print or stripe stays cloth, not a pale patch). The stuff
  only changes the numbers. Gear without a stuff (flak) keeps its own colours. A dye or recolour choice is in the backlog.
- **Worn look and wet**: `M_MH_Garment` keeps the torn holes and darkening from the wear (custom data 3) and the
  wetness of the wearer (12).
- **Layers**: all garments are made to sit on the skin, so a top is pushed out along its normals over trousers (1.5 cm
  for a piece over the torso, 0.8 cm for legwear so its waistband covers the skin kept above it, 0.6 cm more per layer above the skin; custom data 5, `FSimWornPiece::Puff`). Since 2026-12-03 a top's 1.5 cm is only round the waist and hips (`FSimWornPiece::PuffWaist`, custom data 6): full below 104 cm of the body's rest height, none above 116 cm (pre-skinned position in M_MH_Garment, so in any pose). Pushed out everywhere, a top stood 1.5 cm off the shoulders and chest, which sneed saw on the title screen ("clothes don't sit on shoulders / chest ... it floats"); the title's outfit takes the same puff.
- **Following the body**: each garment is a skinned mesh component on the body's leader pose; the body's morph weights
  are copied onto it when they change.
- **Hats**: a drawn overhead piece switches the strand hair to its under-a-hat groom (pressed flat above the brim, hanging
  below it; `WearsDrawnHeadwear`); a `hidesHair` piece hides the scalp hair sections.

### Clothes under armour (sneed, 2026-12-10)

"Clothes are hidden visually when you wear armour, unless stated otherwise" (trousers poked through marine armour's
legs). `USimPawnSubsystem::MakeApparel` leaves out of the drawn pieces any piece whose body part groups are all covered by
armour (`gear.kind` Armour) on a higher layer: trousers under marine armour go, a shirt under a flak vest stays (its
sleeves show), a duster over a vest stays (the duster is not armour). The piece is still worn (warmth, armour, wear);
it is only not drawn. Headwear, head and back props, and any piece marked `visual.showUnderArmour` are always drawn.

### Jiggle (sneed, 2026-11-30)

The body's soft bones (buttocks, belly, thighs, upper arms: `add_soft_bones`, `add_body_soft_bones`) are made after
MPFB fits the garments, so the garments had none of their weights: the flesh swung out through tight trousers and
tops that stayed put. `mh_common.follow_soft_bones` now gives each garment point the soft-bone weights of the skin
nearest it (barycentric on its triangle), the other bones scaled down to make room as on the body, fully within 3 cm of
the skin and fading out by 8 cm (a skirt's hem or a coat's tails hanging off the body keep MakeHuman's own weights). The
breast bones come with MakeHuman's rig, so garments already had theirs. On the PC the `garments-fit` art step makes
the garments again (its inputs changed).

### Skin under clothes

Skin poking through tight clothes when the body bends is cut away instead of pushed in. `mh_garments.py` casts a ray
along each body normal and marks the faces a garment covers within 3 cm (or up to 10 cm where the ray meets the cloth
from its inside: a top bridging the cleavage, the underbust or the small of the back; sneed 2026-12-02, large breasts
poked through a tank top whose cover was only a sliver; and skin that pokes **out through** the cloth, a nipple through a
tank top, sneed 2026-12-14, counts as covered when the cloth lies within 3.5 cm behind it along the skin's normal, 1.2 cm
on the arms), then keeps only skin more than 1.5 cm from any uncovered skin
(it was 4 cm, which left a band under a shirt's hem and a trouser waistband wider than most overlaps, so the waist poked
through a top worn over trousers), so the skin at a hem or between a top and trousers stays drawn even when the cloth shifts a little in play (no holes through the body), and headwear (lowest point above the chin line) hides no skin; each garment that covers 40 faces or more gets
one bit (up to 31) in a per-base cover texture on the body's UVs (`T_MHG_<Base>_Cover`, 32 bits in RGBA8, bit 31 the crotch, nearest
filtering). The garment keeps its bit as `UGarmentCoverData`. While worn, the pawn sets the bits on the body (custom
data 30 low 16, 31 high 16) and the skin material (masked) clips the skin where a worn bit is set.

**Never up to a cloth edge (sneed 2026-12-10, the fourth time: holes through the back of a tank top inside its back
neckline and behind the armpits).** The rays out of the upper back meet the straps and the neckline's edge from inside
(the 10 cm reach), so the skin was marked covered right up to where the cloth ends and past it under the straps; the
1.5 cm erosion only measures to skin no ray covered, and there was none near. Once the arms came down and the cloth slid,
the hidden skin was in plain view: you saw through the body. `_clear_cloth_edges` now uncovers every skin vertex within
3 cm of any open edge of the garment (neckline, armholes, hem, cuffs; 5 cm on the shoulders and armpits), for every
garment on every body, so hidden skin always stops short of the cloth. Art step `garments-fit` reruns.

The crotch (genitals, pubic area and inner thighs: a box round the crotch plus the `genital` vertex group) stands out
past trousers fitted to the basemesh, so it has its own bit, 31, set whenever a piece with `bCoversCrotch` is drawn.
Pubic hair (its own
material sections) is hidden while a piece over the legs on the skin or middle layer is drawn (`bCoversCrotch`).

## Cost

12 pawns with 3 pieces each: 4 ms game thread at 888 x 500, 2.5 to 4 ms GPU. 100 pawns in a shirt and trousers
(`clothes_crowd_100`): 13 to 15 ms game thread, 6 to 9 ms render thread, 64 fps (the 100 shaped MetaHumans of the `looks`
test, with Kellan's own clothes, measured 18 ms game thread on a different scene). Every worn mesh is a skinned mesh
component of its own, so a pawn with 4 pieces costs about 7 components; the clothes are not yet dropped at a distance
(a later pass can hide the skin layer and garments of far pawns).

## Not done

Boots, gloves, belts and backpacks (no defs); a sleeve or leg that the sim's coverage says is bare but the garment
mesh covers (the meshes are A5's approximations: a duster is thickened trousers, tribalwear a tunic and shorts); a skin
texture on the bare layer; dead man's clothes (tainted) have no look of their own; wet and bloody clothes; clothes on
animals; faces and hair styles are still Kellan's.

## Smoke test `clothes`

Twelve pawns in a row (a naked one, the A5 pieces in eleven combinations, women and men) on a flat map at midday
(`Sky.Hour 11`). Every frame it checks each pawn's actor against the snapshot: Kellan's top and trousers hidden, the two
skin layers there and in the pawn's skin colour, exactly the meshes the worn defs need (a skinned mesh follows its
leader pose and has the pawn's morph weights; a hat is on the `head` socket), the wear in the custom data equals the
hit points' wear, and hair hidden exactly when a covering hat is worn. Then it wears pieces down (the worst piece
draws at wear above 0.9), takes a duster off, strips a pawn and wears a tuque out (their meshes go, hair returns),
spawns a crowd of 100, and switches to mannequins (no clothes, nothing breaks). Screenshots in
`game/Saved/Smoke/clothes/`.

To make the assets again: `python tools/clothes_art.py` (hat download), then
`UnrealEditor-Cmd.exe game\Rim3D.uproject -run=ClothesArt -unattended -nosplash -AllowCommandletRendering`
(about 1 minute, after the PawnLooks commandlet). Run it again after pulling U16: it adds the skin meshes and the
torn-look material.

## Following the skin (sneed, 2026-11-30)

Thin builds left tops floating at the shoulders and the biggest builds clipped: MakeHuman fits each garment per body
shape, and summing those fits for a mix of sliders doesn't match the summed body. `mh_common.follow_skin_morphs` (run in
`garments-fit`) gives each garment point a spot on the nearest skin triangle (barycentric plus an offset along its
normal) and, for every body shape key, moves it with that spot. Within 3 cm of the skin a point follows the skin fully;
beyond 7 cm it keeps MakeHuman's fit; between, a blend. Breast and other independent sliders are body shape keys too, so
they carry the garment the same way.

### Bending with the skin (sneed, 2026-12-02)

A tank top still floated over the shoulders of a slim woman on the title screen: the morphs followed the skin, but the
garment's bone weights were MPFB's (from its own proxy), so once the arms came down from the fitting pose the deltoid and
trapezius skin and the cloth on them bent differently. `mh_common.follow_skin_weights` (run after `follow_soft_bones`,
before the garments are exported) gives each garment point within 3 cm of the skin the skin's own weights there
(barycentric on the nearest triangle, every deform bone including the soft bones), fading back to MakeHuman's own by 7 cm,
at most 8 bones a point (`skin_weight_mix`, tested in `tools/tests/test_garment_skin_weights.py`). Together with
`follow_skin_morphs` a garment now keeps its place on any body type in any pose. The `garments-fit` art step makes the
garments again.

### Bend shapes (sneed, 2026-12-12)

"Clothes clip through the body at the elbows, armpits, hips, crotch and knees." The garments already bend with the
skin's own weights, but linear skinning shrinks whatever stands off the skin at a deeply bent joint (the blended bone
matrices scale the few millimetres of gap down), so at the outside of a bent elbow or knee, an arm over the head or a
thigh pulled up the cloth sinks into the skin. Where the skin under it is hidden (the cover bits) that is unseen, but the
skin near a hem, cuff or armhole stays drawn (or the body shows holes when the cloth slides), and there it pokes through.

Each garment now carries 26 corrective morphs, `Bend_<example>_<l|r>` (`tools/makehuman/mh_bend_shapes.py`, called by
`mh_export.py` in the `garments-fit` art step after `follow_skin_morphs`): for each example pose the rig is bent in
Blender and every garment point within 3 to 7 cm of the skin (the same follow weight as the weights and morphs) is moved
out to at least its rest distance off its own spot on the posed skin (2 mm at least), and out of any other skin it ends
up inside (the chest under a sleeve; not in a crease, where both sides can't be met), at most 2.5 cm, **only ever
outwards**. The move is taken back through the point's own blended bone matrix into rest space and smoothed a little, so
it is an ordinary morph the game adds before skinning; whatever the rest pose itself would move is left out, so several
morphs at once never add it up twice. Examples, per side: the upper arm down at the side, out level, straight up, forward,
across the chest and swung back (in the chest's frame); the thigh forward 45, 90 and 120 degrees, out to the side and
back (in the pelvis's frame); the elbow bent to 140 and the knee to 130 degrees.

In the game `ASimPawnActor::UpdateGarmentBends` (every frame after `SyncGarmentMorphs`, pawns on screen only) reads the
body's joints and weights the morphs with `ColonySim/GarmentBends.h`: arm and leg directions blend between the examples
and the rest pose by inverse distance on the angle (exactly one example at its own pose), the elbow and knee linearly
from their rest bend to the example's. Everything is built from joint positions and the chest's and pelvis's rotations,
so Blender and Unreal (mirrored axes) agree; `tools/tests/test_bend_shapes.py` checks the Python and C++ examples match.
Weights change a garment's morphs only when one moves by more than 0.01. `Garments.Bends 0` turns it off (plain
skinning) for comparing. All body types: the morphs are made on each base body and ride on top of the slider morphs.

### Sitting on the shoulders (sneed, 2026-12-03)

"Clothes still don't sit on shoulders / chest if they don't fit. It floats ... I see this on the title screen." The skin
weights and morph following (above) were in sneed's game; what still lifted every top was the layering puff: 1.5 cm out
along the normals over the whole garment, meant only to get a top over the trousers' waistband. Now that 1.5 cm fades out
above the waist (`PuffWaist`), so the cloth lies on the shoulders, collarbones and chest of every body type; the jacket
over a shirt keeps its 0.6 cm a layer everywhere. The title stage dresses its pawn with the same rule.
The waist push goes straight out from the body's upright centre line (rest pose), not along the vertex normals: garments
are sewn panels with split normals at the seams, and pushed along those the seams opened into thin lines of bare skin
(seen on the tank top under the bust and down the sides in the first PC check).

### Drawn as something else (sneed, 2026-12-26)

An outfit can have its clothes drawn as other garments; the thirteen casual ones are made by rules. [casual-clothes.md](casual-clothes.md).

### Tucked in (sneed, 2026-12-06)

"Some clothes still clip: shirts go over pants. This woman is larger, heavy set, with larger buttocks, so make this fix
universal." A puff only moves cloth a fixed distance, and over a big seat and hips the trousers, fitted to the same
body, still came through the shirt in patches. Now a top on the skin layer over the torso (`FSimWornPiece::bTuckIn`) is
**tucked into the legwear worn with it** (`bLegwear`: trousers, shorts, a skirt; not a shell): nothing of the top is
drawn below the legwear's top edge (its mesh's rest-pose height, less 3 cm of overlap, `MakeHumanTuckOverlapCm`). The
rest height is the pre-skinned position, so it holds in every pose and on every body shape (the tuck cuts by height,
which a body's width and seat don't change). Custom data 7 (`MakeHumanGarmentTuckIndex`, -10000 for no tuck) in
M_MH_Garment's opacity. Jackets, dusters and other middle and shell layers still hang over.

### Clean seams (sneed, 2026-12-03)

The women's tank top showed thin pale lines, a U under the bust and lines down both sides. Its textures and mesh were
clean: the garment textures were named `T_MHG_<Garment>_<Slot>` without the base, so for a garment with a per-base
`.mhclo` (Tank, Tees, Jeans, Trousers, UniformJacket, TacticalVest) the man's maps, imported second, replaced the
woman's, and her tank top wore his tank shirt's texture on her own UVs. The maps are now `T_MHG_<Base>_<Garment>_<Slot>`.
Two more seam fixes in the same pass: the colour map's alpha cuts the cloth only for slots `materials.json` marks
`"alpha"` (`UseAlpha` on M_MH_Garment; taken everywhere, its mips opened see-through slits along every UV seam), and the
texels outside the UV islands (alpha under one half) are filled with the islands' own colours, push-pull over a mip
pyramid, in the colour map and, by the same mask, the normal map (`MhFillOutside`), so filtering never bleeds the
background into a seam.

With the right texture the tank top showed one more pale line, along its hem: the texture's own lime trim. The tint
shades by the texture's light and dark about its average luminance, and that average (`MhAverage`, made for skin)
skipped texels darker than 0.03, which was every texel of the charcoal cloth, so the cloth was shaded about its bright trim
alone: the body came out nearly black (and glossy, all specular) and the trim at the full tint. `SourceLuminance` is now
the median of the cloth's texels, leaving out the pure black background (`MhClothLuminance`), floored at 0.002 instead of
0.02, so the body takes the tint and trim or prints stay within 1.4x of it.
