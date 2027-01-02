# Scanned skin (MetaHuman scans on the MakeHuman bodies)

sneed, 2026-11-28: "so we'd use metahuman and do all the stuff you said ... i assume this is the best skin option?"
MakeHuman's skins are painted 2K textures (`makehuman.md` "Skin realism"); the MetaHuman Creator plugin that ships with
UE 5.8 has real scanned skin for free: body colour maps and surface detail normals
(`/MetaHumanCharacter/Optional/BodyTextures`, about 600 MB) and a face texture synthesis model that makes a face's colour
and normal map for any Creator preset. This moves them onto the creator bases' own texture layout, so everything that
uses that layout keeps working: the pawn's skin colour (the material shifts the texture's average to it), the pigment
mask, wrinkles, markings, skin blood, the garment cover and the 4K switch.

Paid scans (Texturing XYZ, about US$50 to $150 a head) are the only clearly better source; free photo-to-texture AI
tools give colour only, no pore depth or shine.

## Steps (both automatic, `tools/art_steps.json`)

1. **`scan-skin-export`**, the `ScanSkin` commandlet (`game/Source/Rim3DEditor/ScanSkinCommandlet.cpp`, config
   `assets/scan_skin.json`) writes to `game/Saved/ScanSkin`:
   - `mesh_body.json` (the Creator's template body `SKM_Body`) and `mesh_face.json` (Kellan's face mesh): points,
     triangles, texture coordinates, material slots, skin weights and the skeleton's bind pose, in Unreal's terms;
   - `textures/*.png`, every texture under `textureFolders` from its source art, and `textures.json`, a list of every
     texture under `listFolders` (to pick from);
   - `face_<Preset>_albedo.png` and `_normal.png` from the texture synthesis model (the biggest one the plugin ships)
     for each preset in `faceSynth`, as PawnFaces makes the face skins.
2. **`scan-skin-bake`**, `tools/makehuman/scan_skin.py` (system Python; it installs OpenCV contrib and downloads the
   54 MB LBF landmark model the first time) runs Blender twice per base (`scan_skin_blend.py`):
   - **Skeleton line-up**: the MetaHuman parts are turned, moved and scaled onto the base by the two skeletons
     (pelvis, head, hips; a mirror is caught by the toes), then every MetaHuman bone is moved onto the matching
     MakeHuman joint (the torso and neck by share of the chain: MetaHuman has five spine and two neck bones, the
     game rig three and one; the hands rolled by the knuckles) and the skin carried by its own weights.
   - **Face landmarks**: both faces drawn from the front (Cycles, orthographic); OpenCV's LBF model finds 68 points on
     each; the 33 of the nose, eyes and outer lips are cast back onto the meshes; a similarity (refitted three times
     without far misses), then a thin-plate spline through what is left, both fading out below the chin.
   - **Settle**: each MetaHuman point moves to the nearest base skin point facing the same way (within 7 cm), the
     moves smoothed over the surface.
   - **Bake** (Cycles, selected to active, 2.5 cm rays): coverage, which part (face or body), colour, normal
     (Unreal's green-down normal maps flipped for Blender and back), roughness and cavity, 4096 px. The face is
     brought to the body's tone at the neck; where the scan doesn't reach (inner lips, genitals, horns' bases) the
     base's own 4K maps stay, tone-matched. Roughness is centred on mid-grey (the material's own value); cavity makes
     pores a little rougher and is written as `skin_scan_cavity.png` too.
   - Out: `skin_scan.png`, `skin_scan_normal.png`, `skin_scan_rough.png` beside each base's FBX; pictures of each
     step (faces with landmarks, coverage) and Blender logs in `game/Saved/ScanSkin/work`.
3. **`makehuman-bodies`** (MakeHumanArt) uses `skin_scan*.png` for `MI_MH_<base>_Skin4K` when they are there,
   `skin_4k.png` otherwise.

Which texture is which goes in `assets/scan_skin.json` `bases` (an exported texture by asset name, or
`synth:<Preset>:albedo|normal`); `"colour": "detail"` keeps MakeHuman's colours and only adds the scan's fine detail.
`SCAN_SKIN_SIZE=1024` for a quick try.

## Tested

The whole bake on a stand-in (MakeHuman's CC0 base mesh as both the base and a reposed, 4% taller "MetaHuman" with a UV
gradient texture, Blender 5.2's Python module): landmarks found on both faces, 32 of 33 pairs kept, the baked colour
within 0.2% of the gradient over 72% of the texture. `tools/tests/test_scan_skin.py` covers the line-up maths.

On the PC (2026-11-29, both creator bases, 4096 px, about 3 min a base): what the real assets needed.
- The Creator's body colour maps (`T_Skin_V1/V2_Body_BC`) are tone-neutral greys its material tints, not a skin tone,
  so the body is `"bodyColour": "detail"`: the base's own colours (its nipples, lips, nails) times the scan's fine
  detail (the local ratio, clamped to 0.8-1.25, taken per MetaHuman part, faded out at island edges). The face's map
  is a real tone (synth faces, about 6-8x darker in linear than the light bases): brought to the base's own tone over
  the face, and faded into the body's colours down the neck in 3D (a "Fade" point colour, full to 4 cm below the
  lower lip, none by 10 cm), since the base's neck and chest are separate texture islands.
- "Chest" textures (`T_Chr00xx_Chest_N/_Ca`, `T_Skin_V1_Chest_BC`) are laid out on the head, not the chest. Picks:
  body V1 BC (more pore detail than V2), body normal `T_Chr0005_Body_N`, cavity the red channel of `_Ca`; the head's
  normal Kellan's `T_HeadLOD1_Normal` (2048, far sharper than the synth normals) on the male, `T_Chr0005_Chest_N` on
  the female (no stubble); head roughness the green channel of Kellan's `T_HeadLOD3_Specular` (`name@G` picks one
  channel). Kellan's head colour is only 1024 px (LOD1); synth faces are 1024 too.
- The MetaHuman head comes out about 30% big after the skeleton fit (eye spacing 7.4 cm vs 5.7 cm on CreatorFemale),
  so the source face is drawn framed by its own eyes and the landmark similarity may scale 0.6-1.6 (guarded by the
  miss left after it, under 1 cm): 29 of 33 pairs kept, 0.36 cm left after the similarity on both bases.
- The FBX's morphs come in with values set (the face was a gaping mess): zeroed. The MetaHuman's faces came out
  pointing in (checked against the body's axis, winding turned). The tail and the anatomy's inner faces (laid as
  slivers over the torso's texels, over 12x the usual texels per area) are left out of the target.
- Normals keep only the scan's detail: a second bake of the source's bare shape is taken off texel by texel, so
  where the MetaHuman's shape doesn't lie exactly on the base (the neck where the face was scaled) no tilt shows.
- Male head colour: 13 synth presets recoloured to CreatorMale's tone and scored (green in the darkest quarter,
  sharpness): Mateo, Cameron, Jorge, Dominic and Mikel carry dark stubble that turns olive-green when scaled 6-20x;
  Bruce (light, k about 2.4, clean, sharp) is used.
- MakeHuman painted the genitals about a quarter lighter and pinker than the thighs (a pale patch on deep skin, since
  the material only moves the average): the base's own colours within 16-28 cm of the crotch (baked from a copy of
  the base carrying the distance as a point colour) are brought to the body's tone (x0.92) over a 6 mm scale. Skin
  the scan misses below the neck is matched to the scanned skin nearest it on the texture, not only to the average.
- Settle: 93% of body points and 85-90% of face points find the skin; coverage 62-63% of the texture (the rest is
  background, eyes' sockets, inner mouth, genitals, which keep the base's own maps).

## Lips, chin and eyes (sneed, 2026-11-30)

- **Inner lip line**: the scans miss the slit where the lips meet, so the bake filled it with skin and a skin-coloured
  line showed between the lips. `M_MH_SkinDetail` now takes the lip colour from just above and below the slit (4 samples
  at mip 2) and paints it over a thin ellipse at the mouth's middle (`LipArea`, `LipInnerFix`).
- **Shadow under the lower lip**: the dark mark between lower lip and chin is the scanned actor's own crease shadow,
  baked into the MetaHuman scan's colour map. It is lifted towards the surrounding skin (local colour against a wide blur,
  only ever lightened) unless the face slider "Shadow under the lower lip" (`chinShadow`, custom data 6, default 0)
  fades it back in.
- **Eyes** looked milky: the whole eye had a 0.25 sheen plus a strong clear coat mirroring the sky over the iris. The iris
  now has its own low specular (`IrisSpecular` 0.05), a weaker coat (0.45), keeps more of its colour and can be brighter
  (`IrisBrightest` 0.36).

## Next

- One texture set per base for now (the material recolours it). Light, medium and deep sets picked by tone if
  undertones look flat.
- Nipple landmarks from the pigment mask if the scan's areolae land off MakeHuman's.
- Peach fuzz.

## Texture seams (sneed, 2026-11-30)

A thin reddish line round the waist and the thighs: the MetaHuman body texture is cut there (its UV seams), and the
padding past the seam got baked in as a band about 8 texels wide, 10-15% less green and blue. `scan_skin_blend.py` now
finds the source seam points (`uv_seam_points`: a point used with two UVs, or on an open edge), bakes a fade
(`seam_weight`, 0 at the seam to 1 at 8 mm), and scales the scanned detail by it (colour ratio, normal, cavity,
roughness), so at the seam the MakeHuman skin shows through untouched. About 8% of the skin is touched at all.

**Second pass (sneed 2026-12-16, the line was still there).** Two causes, both fixed in `scan_skin_blend.py`:

- About a hundred of the female anatomy's inner faces are thin slivers on the texture, laid right across the waist
  and down to both hips. They baked the crotch's colour (and the groin tone step) over those texels: a thin line round
  the waist and two faint diagonals. `make_target_object` already left out faces with over 12x the usual texture area
  per body area; it now also leaves out faces with over 12x the usual texture length per body length (5 more faces).
- Fading the scan's detail out at the MetaHuman's seams left a plain band. `seam_fill` now has each texel near a seam
  borrow the detail of the nearest clear texel a few texels away (colour, normal, cavity, roughness), and the local
  tone average skips the padding.

## Other people's skins (2026-12-26)

`skins` in `assets/scan_skin.json`, five more per body: see `photoreal-people.md` "Real skins".

## MetaHuman mesh (sneed 2026-12-16)

**Not shown any more (2026-12-25):** the box now keeps the person's own face and skin (`makehuman.md`), so the game no
longer uses this bake; the step is left as it was. How it worked:

With the creator's METAHUMAN MESH box ticked the head took a real MetaHuman's shape (see `makehuman.md`), and the
face skin is baked again from that MetaHuman's own head mesh and UVs (`Ada.dna` on women, `Taro.dna` on men, read by
`mh_dna.py`; `assets/scan_skin.json` "mhMesh"): the bake's MetaHumanHead shape key is on and `fit_face` is skipped,
since the shapes already match. Output `skin_scan_mh*.png` next to `skin_scan*.png`; the commandlet makes
`MI_MH_<base>_Skin4KMH`, which the game used for the ticked look (`CreatorSkinMaterial`). The DNA files are fetched
from Epic's public MetaHuman-DNA-Calibration repo into `game/Saved/ScanSkin` (never committed).

## The body's own colour (12-29, not run on the PC yet)

sneed: "why cant we get metahuman color to?" The Creator's body maps are greys that its material colours by a gain and a bias per channel, so until now our
bodies took only their detail. The ScanSkin commandlet writes each preset's skin settings to `body_tones.json` (`BodyGain`, `BodyBias`, read by name; all settings are
logged) and `toned_body()` colours the map with them, choosing the reading whose neck fits that person's own face. Without the
numbers it takes gain and bias from the face's neck. What is painted on the base itself (nipples, nails, folds) stays.
`"bodyColour": "toned"`; only the lifelike people's skins (`skins/<base>/<Name>.png`), so the old skin is untouched. `"detail"` is the way back.
**Look in the log** for "body in the MetaHuman's own colour, by ...; its neck was ... off": under 0.1 means the formula was read right.
