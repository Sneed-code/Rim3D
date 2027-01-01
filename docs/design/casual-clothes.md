# Casual clothes and outfit looks

sneed, 2026-12-26: "we need more casual clothes like miniskirts sports bras etc and pawns can have an appearance thats different
from their wear set with rules in outfits ... any shirt / pants (or dress) worn can be any appearance ... ie outfit fem1 fem2.
also we lack dresses, physics fabrics". Adults only, ordinary everyday wear.

## The garments

Thirteen, made by rules and not modelled: `tools/clothes/cuts.py` has one entry each.

| for women | for men |
|---|---|
| sports bra, cropped T-shirt, satin camisole | sleeveless T-shirt, henley |
| denim miniskirt, pleated miniskirt, denim shorts, leggings | chino shorts |
| flowered summer dress, wrap dress, fitted knit dress | |

- **Shape** (`shape.py`): a garment is `cut` parts (the skin's surface cut along smooth lines, lifted off, pulled taut or falling
  straight), `skirt` parts (a tube from the waist with flare, gathers or pleats) and `strap` parts. Edges are given on the plain
  body; the same points in the same order come out for every body, so builds and races are morphs like any other garment's.
  Cloth bridges chest and lap in one soft curve. Every skirt and dress has a short lining, so nothing shows when it swings.
- **Pictures** (`paint.py`): photographed fabric at its real size (Poly Haven, ambientCG, CC0), then hems, stitches, puckered seams,
  waistbands, pockets, rivets, buttons, soft creases. Clean; wear and dirt come from the game. The game dyes by the picture's
  light and dark, so a pattern must be told by brightness. `python3 tools/clothes/paint.py [names] --jobs 4` writes `assets/raw/clothes/` (not in Git).
- **In the pipeline**: a `"rule": "tools/clothes/garment.py"` garment of `assets/makehuman_garments.json`. `"cover": false`: they hide no
  skin of their own (nothing may be missing under a skirt that swings). `"rough"`: the material's roughness (satin .42).
  A skirt carries its own bone weights (hips and thighs; `own` in the shape file), which the "follow the skin" steps leave alone.
- **Movement** comes by itself: the one cloth rule (`cloth.md`) takes every worn garment, by its fabric and how freely it hangs.
- **One more garment** = an entry in `cuts.py`, one in `assets/makehuman_garments.json`, its sewing in `paint.py`, its name in a
  def's `visual.cuts`. A top that ends above the legwear, and a dress, get no puff at the waist (`PuffWaist`). Legwear must reach at least 12 cm below the crotch: the skin there is not drawn under it.

**Clothes with their own colours**: `PunkTop`, `PunkSkirt`, `PunkVest` (Wren Kessock's outfit in the main story, which the player keeps). Their items have no stuff, so the game doesn't dye them; paint, steel
studs, pins and tartan are in the picture (`punk` in `paint.py`). The jacket is light armour, since one piece of clothing goes on the chest.

## The items

`Apparel_Dress`, `Apparel_Skirt` (both `apparel.gender: "Female"`: `wearableBy` refuses them for men), `Apparel_Shorts`,
`Apparel_SportsTop`; sewn at the tailor's bench with complex clothing. Numbers are ours, after the T-shirt and pants. The T-shirt can
also come out cropped (women) or as a henley (men). A cut without a mesh for the wearer's sex is never picked.

## Looks

An outfit has a look for its women and one for its men. A look picks what the **top**, the **legwear** and the **coat** are drawn as, and
a colour each. Only the drawing changes: armour, warmth, wear and tears stay those of the worn piece (its holes show in the look).

- **Data**: `ClothingLooks` (what can be picked: sex, place, cuts), `LookSets` (ready-made: Fem 1 to 7, Masc 1 to 4), `LookRules` (18 colours),
  `Outfits.*.looks` (the ready-made outfits Casual 1 to 4). Checked by `check_defs.py`.
- **Rules** (`OutfitLook.h`, `drawnGarments`): a dress stands for top and legwear together; on somebody with only one of them it is
  still a whole dress. Nothing is drawn where nothing is worn. A worn one-piece is drawn as two garments only if both are
  picked. Hats, armour, belts and packs are always drawn as themselves. "No coat drawn" leaves the coat out. Women's looks only
  on women, men's only on men; people of other sides keep their own clothes.
- **Order**: `SetOutfitLookCommand{outfit, female, look}`; saved (apparel section 7), replayed, part of the state hash.
- **Drawing**: `USimPawnSubsystem::MakeApparel` swaps the cuts, the fabric's tear and the colour. A body the look has no mesh for
  (a race with cuts of its own) gets the real piece (`FSimWornPiece::RealCuts`). Armour over it hides it as it hides clothes.
- **Window**: Outfits, part "Looks": a ready-made look or three pieces with colours, for women and for men.

Tests: `OutfitLookTests.cpp`; smoke `hud` (`hud_outfits` sets a look for each sex).
