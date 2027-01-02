# Elves and dwarves, made and waiting, in no game (2027-01-02)

sneed, 2027-01-02: the newer races "aren't in this game at least atm", "just making them with rules". Branch `claude/project-thread-lhgufk` on
`claude/project-thread-rm1h66` (d202f9601). **No PR, in no pack.** Nothing in `data/` or `game/` is changed.

- `tools/races/folk/` (its README lists the files): elves and dwarves, four women and four men each, every one their own face, skin, eyes, hair.
  Race numbers kept free: 9 `elf`, 10 `dwarf`.
- `assets/folk/`: head, ears, body, hands, feet and four faces per sex as MakeHuman shapes, `people.json` (looks, height, leg length, builds), and
  beards, plaits and hairline hairs as strands in the form of `assets/hair_own` (shape: MakeHuman's plain head).
- `tools/makehuman/face_preview.py` has small additions only (`person`, `draw`, `group`, `border`): what it drew before is unchanged.
- Tests: `tools/tests/test_folk.py`. `strandcheck.py <work>`: no beard, plait or hairline hair goes into skin or cloth (passes). `python3 tools/races/folk/folk.py <MH> check` (20 s): iris in the middle of each eye, each eye 5.5 to 12 mm open,
  no body point moved by a head. `... export` (40 s) also checks that the human blink shuts every eye.

**Dwarf build** (sneed, 2027-01-02, three rounds: "much stockier, broad shoulders, thick legs"; then "look more like gnomes", "legs aren't thick,
muscular", "shoulders not jacked enough", "female faces look bad"; then "blockyness of the shoulders", "slightly
thicker legs arms", "another pass on faces"). `folk.stocky` makes the same body broader and deeper by one rule: the trunk about
its middle, each limb about its own bone (thickness at as many even steps along it as the
numbers give), blended by whose skin it is; the skin lifted only beside a thick short
neck and the shoulder caps let down (`lift`, `drop`), the muscle between them a long slope (`traps`), the arm narrow at its root, full at the cap, narrow
again, full at the biceps: that is what stops shoulders reading as boxes; the builds Muscle_Arms, _Torso, _Legs on top. Man 1.40 m, woman 1.30 m (shape times `height`), heads
small enough not to read as gnomes. Women's faces: high cheekbones, strong jaw, no full cheeks. `age` of a dwarf never under 0.25 (the test holds it).
**Lived-in faces.** `age` .34 to .72, own lids, and **skin layers for any humanoid race** (`assets/skin_layers`, made by `tools/makehuman/skin_layers.py build`):
age folds (8 patterns), weathered skin, freckles, red cheeks, scars (brow, cheek, chin, nose, either side), each a slider 0 to 1 laid over the shared skin, which
is only read; all at 0 changes nothing. Each person's sliders stand under `layers` in `people.json`; the previews lay on the same files. `layers.json` says how a game
material must do it (`how`, `numbers`). Scars only where somebody set them, never by chance (`skin-rules.md`). Not in a game material yet. Test: `test_skin_layers.py`. The pictures
also roll the game's own uneven faces (`mh_uneven.py`); the files in `assets/folk` stay even, because the game adds its own. Dwarves' brows are bushy strands.
**Arms at rest.** `show.py let_down`: arms come down to `hang` and the forearm turns out until skin is 1 cm clear of trunk and thighs (the plain stand pose put a
dwarf woman's forearms 2 cm into her hips). THE GAME'S CLIPS NEED THE SAME for dwarves: run the clipping check on this build first.

**Anatomy.** The body is everybody's mesh, points and bones, nothing removed, smoothed or covered. What differs is build: the dwarf's skin at the
groin is stretched with the rest, women 0.96 to 1.64 times (middle 1.33), men 0.62 to 2.02 (middle 1.23), before the race's smaller size; the most
muscular heavy human man 0.49 to 1.58. Elves lie inside the human range. No unclothed picture was made.

**To switch them on in a game** (not done): one entry each in `mh_races.py` of kind "fitted", the shapes into creator.json (names must not start
with `Face_` or `Shape`, or the new smooth outline leaves them out), size by `height`, lineage and names as data, then one body run on the PC
(shared with any other new race). **Two things the game needs first for dwarves:** `legLength` (-27 %) is below the game's floor of 0.9
(`SmokeTestCreator.cpp`), and the shoulder and hip joints must move out with the broad body (men about 6 cm and 4 cm a side, shoulders 2 cm down; women 4 and 3.5 cm, 1 cm down), or arms bend beside their joints.
Clothes follow the builds and the race shape by rule, as with the orcs. Eyes and skin are the shared human ones, so the accepted version drops in.
The four combed-back hair styles in `hair.json` go into `tools/makehuman/hair_styles.json`. Long ears need helmets and hats that hide them.

**Not proven:** nothing was seen in Unreal. Clothes in the pictures are the preview's fit, not the game's own.
**Found on the way, not changed:** the game's SweaterFisherman garment misses one face on the breastbone, a hole about 3 cm high, on women and men.
**Pictures:** project files `lhgufk/elves-dwarves-all-16.jpg`, `elves-dwarves-faces.jpg`; waiting for sneed's look. In the preview two garments over
each other still poke through (shirt under the long cardigan), so everybody wears one layer; the game has its own rule for that.
