# Casual clothes, dresses, and outfit looks (2026-12-26)

sneed 2026-12-26: more casual clothes (miniskirts, sports bras, dresses, with moving fabric), and pawns drawn differently from what
they wear, by rules in outfits. On top of `mks6fz-arcana`. Built and tested in the cloud, **never compiled in Unreal**, no PR.
Design: `docs/design/casual-clothes.md`.

- **Garments**: thirteen made by rules (`tools/clothes/`), ten for women (three dresses, two skirts, shorts, leggings, sports bra,
  cropped tee, camisole), three for men (chino shorts, sleeveless tee, henley). They follow builds and races like every garment and are
  picked up by the cloth rule without a list.
- **Items**: `Apparel_Dress`, `Apparel_Skirt`, `Apparel_Shorts`, `Apparel_SportsTop`; new rule `apparel.gender`.
- **Looks**: defs `ClothingLooks`, `LookSets`, `LookRules`; order `SetOutfitLook`; outfits Casual 1 to 4; "Looks" in the Outfits window.
  Save: apparel section 7 (older saves load without looks).
- **Before the PC test**: unpack `9qjkqq/clothes-pack.tar.gz` (project files) into the repo: 26 pictures in `assets/raw/clothes/`. Listed in
  `assets/pc_files.txt`. Art steps that run: garments-fit, makehuman-garments.
- **Smokes**: `hud clothes load`; `hud_outfits` sets a look for women and for men and checks it is kept.
- **Look at**: hems of skirts while running, sitting and riding; the waist of dresses and sports bras (no puff there now, `PawnActor.cpp`
  after `MakeHumanGarmentTuckIndex`); satin camisole's shine; a woman and a man on "Casual 1"; armour over a look; a harpy or kin on a
  look (gets the look if her body has the mesh, else her real clothes).
- **Meets other branches**: `MakeApparel` in `PawnSubsystem.cpp` now loops over `colony::drawnGarments`, not over the worn pieces: keep that
  loop and put new per-piece lines inside it. `Save.cpp`: whoever else raises the apparel section takes the next number.
