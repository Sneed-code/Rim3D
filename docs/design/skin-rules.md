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
  go), `tile` (freckles, moles, hairs, blotches; ranked, so a slider brings them out one by one).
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

## Per person

`CreatorRandomSkinRules` gives every random person their own values from numbers of their own, so the people existing seeds give
stay who they are. `CreatorApply` sets them on the pawn's skin instance: `SkinFreckles`, `SkinMoles`, `SkinVeins`, `SkinBodyHair`,
`SkinFlush`, `SkinNailDirt`, `SkinAge`, `SkinSeed`, `SkinOil`, `SkinHairColour`. No custom primitive data is used. Character screen sliders (look keys):
Freckles `freckles`, Moles `moles`, Veins `veins`, Rosy skin `rosy`, Arm and leg hair `bodyHair`.

## Cost

Only close up: a pixel that covers more than 0.005 of the texture (about 5 m away at 1080p, further at 4K) leaves before any texture
is read. The four textures are about 25 MB of video memory, once for everybody, and share the engine's samplers.

## Muscle relief

For the body-build work: the material has a normal map `MuscleNormal` (flat unless set, green down) and `MuscleDefinition`
(0 to 1, default 0). A `muscle_normal.png` beside a base's FBX (`game/Saved/MakeHuman/<base>/`) is set on that base's skins by the
`SkinRules` commandlet. Leave veins out of it: they are here.

## Where the shape comes from

`skin_rules_mesh.npz` holds points, texture layout, nail, ear and lip groups and joints from MakeHuman's base mesh (`base.obj`,
CC0, makehumancommunity.org, by way of the MPFB2 repository). Nothing from MetaHuman is in it or in the drawn textures.

## Not done

Lips keep the scan's own texture. Strand hair on arms is drawn, not real strands. Previews are from Blender with a copy of the
shader's sums; Unreal has not compiled it yet.
