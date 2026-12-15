# Job: remake the pistols (autopistol, machine pistol, revolver)

Remake the game's three one-handed guns to the gun contract. Inputs: `old/<Def>/` (the old model and its contact
sheet: keep the size and use it only as a starting idea; the new design should be clearly better). Make all three.

| Def | Muzzle from grip origin | What it is |
| --- | --- | --- |
| `Gun_Autopistol` | 14 cm forward, 4.5 cm up | Full-size 10 mm-class semi-auto, 15-round double-stack mag, tilting-barrel short recoil, polymer frame, steel slide with front and rear serrations, external hammer, ambidextrous safety, accessory rail, three-dot sights. |
| `Gun_MachinePistol` | 21 cm forward, 8 cm up | Compact select-fire 9 mm-class, 20-round stick mag that sticks out below the grip, folding front grip under the frame, fixed side charging knob, ported short barrel, small folding wire stock (folded in rest pose). |
| `Gun_Revolver` | 25.6 cm forward, 7.5 cm up | Heavy double-action .44-class six-shot, swing-out cylinder on a crane opening to the left, ejector rod with star, full-lug barrel, rubber grip, adjustable rear sight. |

Extra clips beyond the core set:
- Autopistol and machine pistol: `Fire` slide cycle (barrel tilts), `FireLast` slide locks back, `Dry` from slide
  back; `ChamberRelease` (slide stop pressed), `Chamber` (overhand rack, `G_SlideRear`). Machine pistol also
  `StockUnfold` / `StockFold` and `GripUnfold` / `GripFold`.
- Revolver: no magazine, so instead of `MagOut`/`MagIn`/`Chamber`: `CylOpen` (crane swings out 75 degrees),
  `Eject` (rod pushed, all six casings lift out on `CylRound_01..06` and fall, event `CasingsOut`), `LoadOne`
  (one round into the next chamber, the game plays it per round), `LoadAll` (speed-strip style, six at once),
  `CylClose`. `Fire` = hammer back, cylinder indexes 60 degrees, hammer falls. `Check` = cylinder half open and back.
  `Jam`/`ClearJam` = a stuck cylinder (bulged primer): thumb the cylinder release, slap closed. No `FireLast`.
  Ship six `<Def>_Round` and six `<Def>_Casing` bones in the cylinder; the game hides fired ones.
