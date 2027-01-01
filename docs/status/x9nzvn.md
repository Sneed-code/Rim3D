# x9nzvn: harpies (2026-12-23)

Branch on top of `claude/project-thread-mks6fz-empire` and the floating mountains (`7hxvjo`); no PR until the line is clear.
Design: `docs/design/harpies.md`, `docs/design/flight.md`.

- **What:** any woman pawn can be a harpy: wings, bird legs with bending toes (three kinds of foot), ears swept back, scales in the
  skin. She stays the pawn; every body slider, garment and motion still applies. Women only. Leg and arm length sliders for every pawn.
- **New: feral harpies** (faction `HarpyFeral`, tropics only): live in nests on the floating mountains, 3 to 6 to a nest; come out when
  somebody is within 45 m, raid, and may carry off grown men, who can be fetched back from the nest. Spears, clubs, bows, stones.
- **New: flight for any creature** whose def or gene has a `flight` block with wings (`glideSpeed`): take-off, climb, glide, circle,
  hover, land, perch, tiredness, weight carried; round the floating rocks and trees; shot down they fall by the thrown-body rule.
  Attacks: talon dive, spear or club pass (beside the target by `passBeside`, never through them), grab and drop, stones. A def with only `flight.height` (the hunter drone) just hovers.
- **New: scraps** (hide, cloth, bone, feather) made on any body by one rule, `tools/harpy/scraps.py`; ordinary clothes fit too.
- **New in the game's drawing:** `PawnFlightNode` (body and wings in the air), men held in the talons, `NestSubsystem`. Smoke `flight`.
- **Checked in the cloud:** the full sim build and all 2,856 tests, on top of empire 61a048b6 and the floating mountains 8d98c70e, `check_defs`, `uecheck`,
  all sim files compiled as one, the nest through `codex_prep.py` and `check_surfaces.py`, the scraps on bodies of several builds.
- **Film from the sim's own numbers:** `x9nzvn/harpy5_flight.mp4` in the project files; old beside new flight: `x9nzvn/harpy6_old_new.mp4`.
- **12-24, sneed's wishes after the film:** softer flight (a switch in Settings, the first one kept exactly), abduction only of the downed or those with
  broken poise, a second's hold and a slow climb, others go after the harpy (docs/design/flight.md "Soft flight", harpies.md "Carrying off").
  Save section `flight` is now 2. All 2,862 sim tests, `check_defs`, `uecheck` and the one-file compile pass; not compiled in Unreal.
- **12-24, one more pass:** a third, most fluid flight beside the other two (flight.md "Fluid flight"), for lift-off, flying, turning, attacks, carrying,
  dropping, being hit and landing. Settings has a three-way choice; the fluid one is the default (sneed 12-24). Presentation only: no save or sim
  change. Film: `x9nzvn/harpy7_soft_fluid.mp4`. Look at first in Unreal: the landing going over into the standing animation.
- **12-24, the toes:** on landing the toes hang curled, touch first and lie down one after another; the reverse on lift-off; slopes and edges by the same
  rule. **`HarpyLeg_Worn.glb` in `harpy_pack.zip` is new** (three shapes for each toe instead of three for all): with the old one the toes don't move, so
  unpack the pack again before makehuman-bodies. Film: `x9nzvn/harpy8_toes.mp4`.
- **12-25, eggs:** harpy, Serpentrix and lizard-kin women lay an egg about every 5 days, by their bed, after waking or before sleeping, and carry it to
  the food store (docs/design/egg-laying.md). The branch now sits on `claude/project-thread-4b78f7`. New: `EggLaying`, `EggPose`, `PawnEgg.cpp`,
  `ULooseSubsystem::DropItem`, save section `eggLaying`, events `EggStrain`/`EggLaid`, job `LayEgg`, art steps `eggs`, `eggs-prep`, `eggs-art`; a cook gets six
  simple meals out of one. Smoke `rest`, phase `rest_egg`. The strain and relief cues come from the voices' branch; silent until then.
  All 3,451 sim tests ran: one failure, not ours (StoryTests.cpp:479, there before). `check_defs`, `uecheck` and the tool tests pass; not compiled in
  Unreal. Film: `x9nzvn/harpy-egg-rough.mp4`.
  Look at first in Unreal: trousers off and on again without a hitch, the egg's fall, the squat of big and small bodies.
- **12-25, eggs on the bed (sneed):** always on her own bed, on the ground only if she has none; only on waking or going to sleep; held for as long as needed.
  She steps up onto the bed; feet and egg lie on the bedding as its model has it; the egg comes out wet and leaves a damp patch that dries. New: `eggStepPose`,
  `UBuildingSubsystem::GetBedding`/`GetShapeFromAbove`, `UBloodSubsystem::AddDamp`, `WetnessShared::OwnDataIndex` (the art step `wet-look` must run again
  for all materials), `mattressTop`. Fixed on the way: feather ends and talons went into the ground while squatting. Film: `x9nzvn/harpy-egg-bed-rough.mp4`.
  All sim tests ran: the same one old failure (StoryTests.cpp:479). `check_defs`, `uecheck`, the one-file compile and the tool tests pass; not compiled in Unreal.
  Look at first in Unreal: the step up onto the bed, the height of her feet on real bedding, the royal bed's canopy, the damp patch on a duvet.
- **Never compiled in Unreal; seen only in Blender pictures.** The scraps have not been through the whole garments step.
- **Needs on the PC:** `assets/raw/harpy` (not in Git; `x9nzvn/harpy_pack.zip` in the project files, unpacked into `assets/raw/`), then the
  art steps creator-bodies, garments-fit, makehuman-bodies, makehuman-garments, harpy-art, harpy-nest, harpy-nest-art and suit-art.
  The first two take long; run them once together with body builds (`3ior03`) and kin (`t39zkd`).
- **Look at first in Unreal:** wings folding and opening at take-off and landing; the body's lean in turns; the man in the talons; the nest
  on its rock; the wing seat on the back while walking and sitting; the scale line under trousers; feet and knees (`FitLegs`); ears
  under headgear.
- **Touches shared code:** `MakeHumanAnimInstance`, `PawnActor`, `Fighters`, `Raids`, `Save` (sections flight, nests; roof areas on the floating
  level), the garment pipeline (`mh_common.make_rule_garments`), the garment and suit materials.
