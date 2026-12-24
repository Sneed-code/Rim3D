# ise5x4: own bodies for the eleven stand-in animals (2026-12-24)

Branch `claude/project-thread-ise5x4`, on `mks6fz-more`, made in the cloud. sneed asked which animal models were missing. No PR until the
coordinator says the line is clear; the packing thread takes it.

- Muffalo, yak, musk ox, caribou, sheep, gazelle, cougar, cassowary, hen and rooster, iguana and squirrel have their own bodies, coats and
  movements. How, and how to add one: "Bodies made by rule" in [animal-ways.md](../design/animal-ways.md).
- Changed: `assets/animal_art.json` (12 new imports, 11 defs, no `stand_in` left), `assets/pc_files.txt`, new tools `tools/animals/kind*.py`.
  No game code, no sim, no defs.
- Second pass after sneed's "janky" (same day): real walk and run for cougar (our leopard's) and squirrel (a raccoon's), shoulders and
  hips that slide under the skin, even steps, finer short fur, muscle shape; the eight four-legged GLBs are new. Two half-turn
  bones per side were added to their skeletons. Cougar and squirrel are now private use only.
- Male and female chickens differ (`femaleModel`), as deer do.

**Before the PC test**: the 12 GLBs from the project files (`ise5x4/animals/`) go to
`assets/raw/sketchfab/rim3d-animals-4/clean/` (listed in `assets/pc_files.txt`), then the animal import runs again.

**Unproven in Unreal** (never imported): clip names, hair and feather cards (alpha masked, two-sided), coat tints on the new
materials, cost of the cards in a big herd (32 to 141 thousand triangles each; they need the import's lower detail levels), icons.
Smoke: `animals`, `animals_close`.

**Known limits**: the cougar and squirrel have no sniffing, drinking or petted movement; carried animals still use the idle pose.
