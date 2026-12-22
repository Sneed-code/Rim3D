# Suits with a body of their own

sneed, 2026-12-22: the space armour "makes people bulky (taller in feet etc)"; the armour is made as pieces for any pawn, not
as a person; women get only a slight change of shape, and only on the thin suits. So a worn suit can change the body that is
drawn in it, and it all goes back when the suit comes off. Only the drawing changes: speed, reach, hits and damage don't.

## Data (`visual.suit` of an Apparel def)

| Key | What |
|---|---|
| `meshes` | The suit's skinned pieces, `/Game/Rim3D/Generated/Suits/SK_Suit_<name>`. All of them must be imported, or the def's older look (`cuts`, `headProp`) is drawn on the plain body instead. |
| `hides` | Clothes whose skin cover the suit borrows, so the body inside is not drawn through it. Arms, hands, legs and feet are hidden whole. |
| `body.scale` | The whole body's size, times its own. |
| `body.sole` | Metres of sole under the feet. |
| `body.arm`, `body.leg` | Metres each shoulder and hip joint goes outward. |
| `body.hand`, `body.armLength` | Size of the hands; how much further out elbow and wrist sit. |
| `back` | How far it stands out behind the back (m): slung weapons hang over it. |

Heavy suits (breaker, assault, cataphract): 1.09 larger, 5.5 cm sole, joints 7.8 cm out, hands 1.36, arms 13 % longer. Thin
ones (guard, trooper, gunner): the pawn's own size, 2.2 cm sole, arms 5 % longer.

## Limits (`suitScaleFor`, LooksRules)

- **Doors** are 2.2 m high: sole, body and helmet stay under `suitTallest` (2.16 m), so a tall pawn grows less than a short one.
- **Beds** are 2 m long: lying down, body and helmet stay under `suitLongest` (2.05 m).
- **Saddles and cockpits** are made for a body's own size: seated, a suit adds no size, only its soles, width and arms. The seat's
  leg solver counts the sole, so the boot stands on the pad and not in it.
- Everything else (paths, cover, a one-cell door's width) belongs to the sim and knows nothing of it. Shoulders are about 1 m wide,
  a cell is 1 m: in a doorway the shoulder plates touch the frame.

## Drawing

- `ASimPawnActor::MakeSuit` puts the pieces on the body's pose. They are made on the creator's man with the suit's longer arms as
  their rest pose, and follow any body by bone name.
- `FMakeHumanSuitNode` runs first in the pose, before saddle legs, hand grips and wounds: it lifts the body by the sole, moves the
  shoulders and hips out, sets elbows and wrists further along the arm, and sizes the hands. Because the arm solver runs after it and
  measures the arm as it finds it, hands still go to the weapon's grips with the longer arm.
- `UpdateSuitBody` eases all of it in and out over about half a second, and at once when a pawn is first drawn or teleported. A limp
  body keeps the size its physics was made at. Body weight goes by the pawn's own size (`GetOwnScale`).
- Women in a thin suit get its `Womens` morph (`tools/imperial/womens_fit.py`): same points, same paint.
- Wear shows as the damaged paint coming through in patches; rain darkens the plate and makes it shine.

## Making the models

1. Paint: `tools/imperial/run_paint.sh`; tone: `grade.py` (grey, dirty ivory, deep crimson and gold); lighter copies: `lods.py`.
2. `rig.py` puts each piece on the game's skeleton (three levels of detail) and reads every file back to compare the bones.
3. `install_pack.py <pack> --sums` writes the pack's checksums. On the PC the art step `concord-pack` checks them and lays the files
   out; `suit-art` (SuitArt commandlet) imports the suits; `concord-models` and `concord-art` do weapons, shield and robot.

## Checks

Sim test "a bulky suit makes its wearer larger, still under a door, and taking it off gives the body back". Smoke `suits`: eight people in a
row with their own weapons (pieces drawn, size, height, both hands within 4 cm of the grips), pictures front and back, a cataphract through a door,
and the suit taken off again.
