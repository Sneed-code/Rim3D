# Combined branch 6, empire: imperial ship, real animals, Thalassa district (2026-12-22)

In it so far: `bhmdtz` (imperial cruiser with working guns and rooms), `f103ru` (real animals, animal ways, dogs and cats) and
`dhl24z` (one real district of Thalassa, walkable; its plan: `docs/setup/district-pc-test.md`). To come when their threads finish: `v4wpke`
(Concord troops), `7n9xzd` (riding; built on `f103ru`).

- **Files for the PC first:** `bhmdtz/kit/imperial_ship_kit.tar.xz` (project files) unpacked to `Rim3D_Codex\ImperialShip`; the 38 downloads and
  the `pets` folder of `Desktop\Rim3D_animals_3` into `assets\raw\sketchfab\rim3d-animals-3` of the tested folder (details in `f103ru.md`).
  Project files `dhl24z/city-district-pack/` (0.9 GB) as `district-pc-test.md` says; it also needs the plant library's art step (in `land`).
  New art steps: `district-art`, `animal-wild-prep`, `animal-pet-prep`, `imperial-art`; `animal-art` runs again.
- **Smokes:** load, parkour, animals, imperial, hud, devtravel, screens, district.
- **Merged on purpose:** both events of tame animals coming in stay (farm animals from `eetunu`, stray dogs and cats from here); an animal
  going round an enemy, drinking or watching doesn't fall asleep; the AI-made sphynx cat stays out. Save section `animals` is version 4. Thalassa's tile
  is always the district, even when the town rules would give that settlement one of the town layouts; ruins still show as ruins.

These combined branches replace the separate ones: open no PR from a branch named here. Each group holds the one before
it, so they go in one at a time in this order: PR 723, `colony`, `story`, `war`, `bases`, `land`, `empire` (all named
`claude/project-thread-mks6fz-<group>`). The original branches are untouched; every merge is a merge commit, so git knows
they are in. **Nothing here has been compiled or seen in Unreal.**
