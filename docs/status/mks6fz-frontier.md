# Pack "frontier" (12-27), on mks6fz-wilds

The pack after wilds; at most about eight parts, then it is closed.

- **amxbhh f0837275c**: chain lightning and flight spells (docs/status/amxbhh.md). PC file amxbhh/Spell_Sounds_3.tar.gz into Rim3D_Codex\_backlog, then art step astra-gun-sounds.
  `spells` has three new phases that only record. The action bar has 17 slots (keys ' and Backspace). Joined by hand: KeyBindings.h (both slots before CallMount), pc_files.txt.
- **fkwbfi c41564d26**: the great temple, chapter 6 (docs/status/fkwbfi.md). Unzip fkwbfi/temple_raw.zip (replaced 12-27, unzip it again) into assets/raw, then temple-kit-models and temple-kit-art.
  Joined with the wild fire kit: each bowl's flame has a number of its own (FireSubsystem.cpp), else all bowls would share one flame. Smokes `temple` (new, never on the PC) `aboard fire devtravel`.
- **hc9jzp 89c83f9ab**: the 18 pre-made buildings (docs/status/hc9jzp.md). No files to copy. New art step preset-pieces (internet, 10 min), then stuff-textures, surface-materials,
  codex-models, codex-art, building-detail, build-look, solid-shapes. Joined with 8xpyfd: `make_preset.py` alone writes the 21 buildings and leaves hospital and hangar as they are
  (their FT_H_ and FT_A_ pieces are finished models: no finishes, no window rule); those two are written by `make_preset.py --big tools/presets/pieces/buildings_22_23.json`.
- **esyscu 76b3e924**: Thalassa's streets join up, 52 open rooms, Astra's street pieces, gentle railway slopes (h2nkh6 is in it). To the PC, on top of the packs of le650g, dhl24z and the
  railway: h2nkh6/city-district-add/part-24-0.bin and esyscu/city-district-add part-23-0, part-25-0 to 4 and part-26-0 (119 MB); then district-art once. Look: `devtravel` to Thalassa (docs/status/esyscu.md).
- **Joining the hospital and hangar with hc9jzp's tests** (their full run found it): their walls, doors and ceilings now carry wires; their ground is level at the land's height (they name no
  plinth); a pre-made building's wide outdoor pieces (ambulance canopies) are no longer left out on a slope its own earthworks will level (`whyNotInBlueprint`'s ownGround); the hangar's
  top roof has no stair, so the walk test doesn't ask for one there.
- **kxne0t 17fac19d4**: automatic lock-on, swing where you click, move while attacking (docs/status/kxne0t.md). No files to copy, no art step. Save sections `melee` and `commands` are 16 now.
  `melee` has two new phases that only record (swing_click, swing_walk): look at the feet when the body turns in a blow.
- **9uah0v ecce1a578**: the missing sounds (docs/status/9uah0v.md). PC file 9uah0v/World_Sounds_4.tar.gz into Rim3D_Codex\_backlog, then astra-gun-sounds (one run for this set and Spell_Sounds_3).
  Mended here: a cue's name was held by reference while the list behind it grew (WorldSoundsSubsystem::Slot now gives a copy), and make_preset.py knows the new sounds of the
  pre-made buildings, or its next run would have dropped them. Compile first: UiSounds.cpp (ImGui's inner header).
- **This pack is full.** Only newer versions of its own parts still come here; everything else starts the next pack.
- **yvjma9 ab8053ded**: first person view on Caps Lock with gun holds of its own (docs/status/yvjma9.md). No files to copy, no art step; powers and machines moved to Insert.
  `firstperson` is new and never ran on the PC: it needs a pass on the compile copy before the PR. Read first: WeaponDrawFirstPerson.cpp, FMakeHumanViewNode, ProtagonistPawn.cpp.

- **Smokes to add by hand:** `spells temple aboard fire devtravel buildings levels walls melee firstperson protagonist`.
