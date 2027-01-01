# Skin rules: nails, creases, veins, freckles on every pawn

sneed, 2026-12-23: "they dont have finger nails etc? can [we] improve realism on other parts like skin etc as rules?"

## What was missing

The nails are modelled in MakeHuman's mesh, but the painted skin only had pale smears there. Hands and feet wear
MakeHuman's own blurry, blotchy paint: the MetaHuman scan gives colour to the face and only fine bumps below it. Nobody had
freckles, moles, veins, red knuckles or hair on their arms, and the sun was not allowed through thin skin.

## How it works

Every MakeHuman pawn (both creator bases, the MetaHuman head variant, every slider, age and skin tone, harpies) shares one
texture layout, so one set of four textures and one block in the skin material does it for everybody:

- `tools/makehuman/skin_rules.py` draws the textures from MakeHuman's own shape (about a minute, no Blender):
  `hand_n`, `hand_m` (one hand and one foot, 2048 each, mirrored for the other side), `body` (where blood, veins, sun and hair
  go; round the mouth its last channel is the lips' inner edge), `tile` (freckles, moles, hairs, mottling; ranked, so a slider brings them out one by one).
- The `SkinRules` commandlet brings them in and adds the rules to `M_MH_SkinDetail`, **under** tattoos, scars, dents, wetness and
  blood. Skin colour stays the person's own: every rule is a ratio or a mask on it.
- Art step `skin-rules`, about two minutes. It runs after `makehuman-bodies` but does not make that step, or any body or garment,
  run again. `makehuman-bodies` makes the skin material anew, so `skin-rules` follows it by itself.

| What | Where |
| --- | --- |
| Nails: plate, pale tip, moon, cuticle, dirt under the edge, smooth shine | fingers and toes |
| Creases: knuckles, finger folds, palm lines, wrist, sole; fine skin net and fingerprints | hands and feet |
| Redder skin | fingertips, knuckles, palms, elbows, knees, heels, ears, nose, cheeks |
| Veins | back of the hand, forearm, foot; more with muscle and age, less with weight |
| Freckles | face, shoulders, arms, back of the hand; common on fair skin and red hair |
| Moles, uneven tone | everywhere (no moles on palms, soles and nails) |
| Short hairs | forearms and shins; men more |
| Oil sheen | nose, forehead, cheeks |
| Face lines at rest | forehead, brow, smile and nose creases (the wrinkle map), by age |
| Light through skin | ears and fingers, against the sun (`Sun->bTransmission`) |

**Never by chance: scars, tattoos, jewellery** (only what the player picks).

## Never a doll (sneed, 2026-12-23)

- **Mottling is sharp, not blurred.** The old hands had it as blurred paint. Now one drawn pattern (patches with clear edges, small
  islands, grain) is read at three sizes: pinker and paler patches, slow warm and cool shifts. Palms and heels are yellower,
  knuckles and fingertips redder (darker on dark skin), veins faint blue.
- **No white skin.** Real skin gives back about half the light at most. Skin lighter than that is held under it, softly, and warmed
  (`SKIN_LIGHT` in the shader), at every distance. Darker skin is not touched.
- **Shine is uneven**, and dark hands are less oily than the old map had them.
- **Nails** melt into the skin over half a millimetre, with rounded corners and no even dark line round them. Pinkness, white of the
  tip and shine differ from person to person (`SkinSeed`).
- **Lips:** the scan has a pale ring at the lips' inner edge, which showed as a white gap. By a mask from the mesh, the person's own lip
  colour runs over the edge and darkens into wet gum pink. It is on the skin itself, so it moves with every expression.

Hands were compared with photos of real hands of several skin tones (a public hand photo set, looked at only, not in the repo).
Faces and feet were judged by eye without a photo set beside them.

## Up close

sneed, 2026-12-29: "close up the skins a bit blurry?" A picture of the whole face has a dot every 0.13 mm at best, so pores melt. `assets/people_skin/micro.png`
(drawn by `tools/makehuman/skin_micro.py`) is a 2 cm patch with one every 0.02 mm: the net of fine furrows and the pores in it. It repeats, laid twice at two
sizes and a quarter turned, so no repeat shows. It gives relief, colour and shine, less on lids and lips, and fades out past arm's length.
With it come rosier lids and drier temples. The blush is .85 of the person's own instead of 1.5 there: the scans are flushed already and noses came out orange. Per person `SkinClose` (1 on humans while "Lifelike people" is ticked, 0 on everybody else for now).
The relief picture `assets/people_skin/relief.png` was cleaned of the scanned man's nostril ring, scars and ear outlines (`relief_clean.py`).

## Livelier skin

`Pawns.SkinLively` (0 until sneed has judged it in the game) sets `SkinClose` to 2: more shine on cheekbones, nose, lids, forehead and chin, glossier lips, deeper pores (on dark
skin too), 1.45 times the blood, more uneven tone, lashes at 0.78. sneed, 2026-12-31, liked the dark-skinned woman of the "six skin tones" preview better and found the later faces doll-like: "why
did you remove the shine and unevenness?". Before and after in the cloud: `skin_preview.py ... live=1`, `face_preview.py ... light=side lash=.78`. A low light from one side is half of that look: flat light hides shine and relief.

## Before and after in the game

`newgame` smoke, phases `newgame_skin_<fair|dark>_<part>_old` and `_new`: the same person in the same light with the tick box off and
on: face (with MetaHuman eyes), lips, hand, foot. Pictures in
`game/Saved/Smoke/newgame/`. Only these, without the rest of the smoke:

```
powershell -File tools\smoke.ps1 -Test newgame -NoBuild -ExtraArgs "-SmokePhases=newgame_title+newgame_loadpage+newgame_scenario+newgame_people+newgame_skin_fair_face_old+newgame_skin_fair_face_new+newgame_skin_fair_lips_old+newgame_skin_fair_lips_new+newgame_skin_fair_hand_old+newgame_skin_fair_hand_new+newgame_skin_fair_foot_old+newgame_skin_fair_foot_new+newgame_skin_dark_face_old+newgame_skin_dark_face_new+newgame_skin_dark_hand_old+newgame_skin_dark_hand_new"
```

## The tick box

"New skin detail" (sneed, 2026-12-23: "tickbox options so i can see before after and we keep old stuff if the new stuff is bad"),
on the character screen under the MetaHuman boxes and in Settings, on by default. One switch for everybody (`Pawns.SkinDetail`), live, kept
with the graphics options. Off is the old skin exactly: the rules hand every value on untouched, the sun stops shining through
ears, and the five sliders grey out. The old skin maps are never changed or replaced.

## Per person

`CreatorRandomSkinRules` gives every random person their own values from numbers of their own, so the people existing seeds give
stay who they are. `CreatorApply` sets them on the pawn's skin instance: `SkinFreckles`, `SkinMoles`, `SkinVeins`, `SkinBodyHair`,
`SkinFlush`, `SkinNailDirt`, `SkinAge`, `SkinSeed`, `SkinOil`, `SkinHairColour`. No custom primitive data is used. Character screen sliders (look keys):
Freckles `freckles`, Moles `moles`, Veins `veins`, Rosy skin `rosy`, Arm and leg hair `bodyHair`.

## Cost

Only close up (the brightness limit alone is everywhere, no texture read): a pixel that covers more than 0.005 of the texture (about 5 m away at 1080p, further at 4K) leaves before any texture
is read. The four textures are about 25 MB of video memory, once for everybody, and share the engine's samplers.

## Muscle relief

For the body-build work: the material has a normal map `MuscleNormal` (flat unless set, green down) and `MuscleDefinition`
(0 to 1, default 0). A `muscle_normal.png` beside a base's FBX (`game/Saved/MakeHuman/<base>/`) is set on that base's skins by the
`SkinRules` commandlet. Leave veins out of it: they are here.

## Where the shape comes from

`skin_rules_mesh.npz` holds points, texture layout, nail, ear and lip groups and joints from MakeHuman's base mesh (`base.obj`,
CC0, makehumancommunity.org, by way of the MPFB2 repository). Nothing from MetaHuman is in it or in the drawn textures.

## Not done

Strand hair on arms is drawn, not real strands. Previews are from Blender with a copy of the
shader's sums; Unreal has not compiled it yet.

## Made from a clean M_PawnSkin (2026-12-28)

`M_MH_SkinDetail` is a copy of `M_PawnSkin` with more on top. The wet look also wraps `M_PawnSkin`, and since the close-up grain
(micro-surfaces) that wrap feeds its normal too. A copy made after a wet-look run took the grain's colour for the skin's normal:
every face dark and blotchy (PR 735). So the art step `makehuman-bodies` first takes the wrap out (`-run=WetLook -TakeOut=...`), the
grain leaves `M_PawnSkin` alone (`assets/micro_surfaces.json` "left"), and the wet-look step fails if a body's material has it.
