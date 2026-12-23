# One real Thalassa district (2026-12-22)

sneed 2026-12-22: "do it all" (one real Thalassa district matched to the concept art), then "wanna try improve it? ... also
the shapes etc." and "workflows you learn form this are retained". Branch `claude/project-thread-dhl24z`, cloud only,
**no PR until the coordinator says the PC line is clear**.

- Place: Harbourside, tile C4 of layout A. The square under the highway matches "Rainlit Commons Beneath the Ringway" from its
  own camera; the market lane matches "Night market procession".
- **How to do it again: `docs/design/art-playbook.md`** (loop, sizes, surfaces, light, detail settings, brief for Astra).
- The rules are in the sim (`ColonySim/CityDistrict.h`): streets, square, facades, stalls, crowd places, four graphics
  settings, measured solid shapes. 13 tests. Rules: `docs/design/city-district-rules.md`.
- Pieces: 110 of our own (`data/city/district_pieces.json`), 95 ready-made (scanned props, highway, shop row and street kits).
- Unreal side, **written and checked with uecheck only, never compiled or run**: `DistrictArtCommandlet` (models, five master
  materials), `UDistrictSubsystem` (draws a scene), smoke `district` (pictures and frame times at Low to Ultra), Debug scene
  "City district", art step `district-art`.
- Needs on the PC first: `Rim3D_Codex/CityDistrict/{kit,borrowed,scans}` (about 1.3 GB, made by the scripts in
  `tools/citygen/district/`, see its README; they live only in the cloud container until copied) and the plant library's art
  step (branch zpm2gg) for palms, vines and shrubs. Without those plants the smoke fails with their names.
- Only the PC can prove: that it compiles, the look of the materials, lamp brightness (first guess), frame rate per setting.
- **Walkable since 2026-12-22**: one coastal town of every world is Thalassa, its map is this district (`CityGround.h`, rules doc "On a
  tile's map"), with 60 living people round the square. Developer travel (branch dugvkj, merged in here) lands on the square. Tests:
  `CityGroundTests.cpp`. PC smoke: `devtravel` has a new phase `devtravel_city`; the drawing over the map has never been run.
- Close-up pass: lamp posts, brass rail, storm lanterns, cook's counter, food, light panels, fluted towers, 62 preview people from real
  motions (`people.py`; pictures only, the game uses live pawns). Second round: golden
  streaks, lower paler housing, lamp-wound palms mid-square (`DX_TrunkLamps0/1` follow the library palms' trunks). Two Concord city guards (branch v4wpke) stand at the railing in the picture; in the
  game they are living pawns of the Concord guard kind, suits on their own skeleton (`suit-body.md` on v4wpke), not wired up here.
- sneed 2026-12-22: the empire is spacer, not medieval, so no crowns. Out of shop names, a shop icon, a street mark, one street and the
  district "Crown Centre" (now Concord Core). The count's palace is planned as Concord Governance
  (`city-buildings.md`); the layout tools still call its plot `Palace`.
- Last look pass: spires stand on lit stepped buildings so their sweeping feet show, tarpaulin roofs with seams, folds and hems, smaller stones
  with worn joints. Far versions capped, pieces nobody can get near left out: triangles halved on High and Ultra.
- **Finer shared pieces (12-23)**: windows with moulded frames, bars, sills and a real room behind the glass (three small kinds chosen by rule), cast lamp
  posts, caged lamps, pear bulbs, a clock with a glass dial, figures and shaped hands. `tools/citygen/district/detail.py` holds the shapes, each drawn
  anew for every detail level, so triangles round you stay the same; about 290 more draws. Far blocks have lit windows in the game now (they had none).
- **Windows and weather (12-23, sneed's ask)**: about one room in five softly lit, none by day (`MPC_District`, Night follows the sun); unlit windows show
  their room through dusty glass; runoff, rubbed edges and cracks by rule on every piece; brick patches, vents, tie plates, wiring, rain heads.
- **Slave market (12-23)**: buying and selling people for any trader who deals in them, and a market one block from the square with cells, a stage and
  a dealer. `docs/design/slave-market.md`. Fixed on the way: trades and gifts struck on another map went to the home colony.
- **Empire emblem (12-23)**: the new ornate emblem (branch bhmdtz, `tools/imperial/emblem.py`) as a bronze medal over the slave market's gate and gold on
  four crimson banners (`IS_Medal`, `IS_EmblemCloth`). The guards' armour carries it already. Under 0.1 M triangles, 3 draws.
- **Far city and green streets (12-23, sneed's red circle)**: the plain boxes beyond 215 m are gone. About 9,300 houses and slabs wear photographs of our own
  walls, on every side, out to 1.5 km (`CityDistrictFar.cpp`, `far_kit.py`, `wall_sheet.py`). Street trees in planters, creepers, moss and weeds by cause,
  overgrown plots (`CityDistrictGreen.cpp`, `green_kit.py`). Venues get both without doing anything. Fixed on the way: walk-ups with every window bricked up,
  panes hidden behind the wall, side walls that would have flickered.
- **Ready for its first PC test: `docs/setup/district-pc-test.md`** (order, pack, cost, what only Unreal can prove).
- Not done: entering buildings, shop signs and water in the Unreal view, people sitting or serving in their places.
- Reads the layout of city branch gklgn0 and the highways of 3divcl; shop signs from 72cfxk.
- `tools/signs/fonts.json`: LuckiestGuy moved to `apache/` upstream, link and licence fixed.
