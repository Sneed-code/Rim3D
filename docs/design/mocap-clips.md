# Video mocap clips (Omni and Muse dummies)

AI-made videos of faceless mannequins doing everyday work and two-person interactions become game animation clips.
Source videos: project files `Mocap/omni/` (one person) and `Mocap/muse/` (pairs, red = initiator, blue = partner);
the list with each clip's use is `Mocap/README.md`. The videos are never in Git.

## Pipeline

1. **Mocap (cloud CPU, no PC).** FlowHMR from the RGB MoCap app (sneed's `C:\Tools\RGBMoCap`) runs on a Linux cloud
   box: `tools/mocap/cloud/`. The app's code and model files were copied once to project files
   (`Mocap/cloudkit/`, about 5 GB); `setup.sh` unpacks it and builds the Python env; `patch_rgbmocap.sh` and
   `rgbcpu_shim.py` are the changes that make the Windows/CUDA app run on CPU (tensors on CPU, CUDA memory queries
   answered, Windows-only bits removed, motion correction rebuilt for Linux). About 22 minutes per 10 s take on 4 cores
   (the PC GPU does it in about 1). `run_batch_cloud.py [list]` runs clips and copies results to
   `Mocap/cloud_out/<video>/` (`<video>[_p1|_p2]_mixamo_retargeted.fbx`: the motion on sneed's Mixamo "pale woman").
   Pair clips: YOLO does not see the coloured dummies as people, so `color_discover.py` finds person 1 and 2 from red
   and blue masks instead of the app's Find person.
2. **Checks.** `make_checks_cloud.py` renders each result beside its video (`Mocap/cloud_checks/`).
3. **Clean-up.** `tools/mocap/clip_clean.py` (Blender 4.5) cuts each video's result into the pieces listed in
   `assets/mocap_clips.json` (seconds from/to), centres each piece on the origin facing the rest pose's way, keeps loop
   pieces in place (hip drift removed) and eases their last 0.4 s into the first pose so they loop without a pop, and
   writes `<Name>/<Name>.fbx` (skeleton and body mesh). Pairs are moved by the initiator's transform only, so `<Name>Partner`
   keeps its offset and facing: both play from the same spot and facing and stay in contact.
   `clean_report.json` lists per clip its length, loop pop (degrees before easing), worst planted-toe slide and,
   for pairs, the partner's start offset.
4. **Game.** Each clip is registered in `assets/animations.json` (`fbx` = `game/Saved/Mocap/<Name>/<Name>.fbx`),
   retargeted onto the mannequin by MakeHumanArt `-Clips` like the other mocap.

## In the game

Which clip plays for what is data: `data/defs/Motions/Motions.json` (one def per everyday motion) and
`data/defs/MotionTakes/MotionTakes.json` (every clip those use: asset, length, loop; written by
`tools/mocap/game_prep.py --register`, never by hand).

- **The sim picks and places** (`WorkMotions.h`, `SimMotions.cpp`, only for drawing: not saved, no random numbers, read by
  nothing in the sim). When a pawn stands still at its work, on a seat, in bed, in a talk or in a mental break,
  `Sim::addMotions` finds its motion (`MotionBook`, lowest `order` first) and works out where the body goes: up to the
  bench and turned to it, over the chair the way the chair looks, along its own place in the bed with the head on the
  pillow, two who talk face to face about the middle between them. The result is `Snapshot::motions` and
  `ThingView::motion`.
- **Nothing plays** for a pawn that is moving, hurt and down, drafted, fighting, in cover, climbing, swimming, riding,
  carried or stunned: it leaves the clip that very step and the clip fades out over its `fadeOut`. The body the player
  drives plays clips but is never moved or turned.
- **Unreal shows it.** `ASimPawnActor::UpdateMotionCue` runs one `colony::MotionTrack` per pawn: entry clip, main clip,
  exit clip, each starting where the last left off. Work with a tool goes through `UWorkToolSubsystem` (`"work": true`).
  A clip whose asset is missing falls back to the motion the game had before. Console: `Work.Mocap 0` turns the work
  clips off.
- **Cost:** one lookup per pawn per snapshot, one short struct per pawn that plays something. No extra tick, no extra
  components, except the broom and shovel in the hand.

Fields of a motion: `jobs`, `activities` (recreation), `breaks`, `talks` say when; `at` limits it to buildings;
`bed`/`seated`/`high`/`rising`/`low`/`tight`/`self` narrow it; `enter`, `clip`, `exit`, `partner` are the takes; `from`,
`to`, `rate`, `once`, `fadeIn`, `fadeOut` how they play; `forward` steps up to the bench; `sideways` is where a bed clip
stands beside the bed (no room there: `tight`, the plain sleeping pose); `apart`, `leadTurn`, `partnerTurn` place a pair.

### Clips cut for the game

`tools/mocap/game_prep.py` (Blender) cuts and re-centres cleaned clips: `BedLieDown`, `BedGetUp`, `BedGetUpB`,
`FloorGetUp`, `SitDown`, `StandUp`, and one file per person of a pair about its own spot (`PairChitchatB`,
`PairArgumentB`, `PairProposalB`, `PairHugA`, `PairHugB`). The hug is also brought closer (`closer`): tracking had kept
the two 65 cm apart. **Every clip must carry the body mesh**: MakeHumanArt imports it as a skeletal mesh and reads the
rest pose off it.

### Getting up

A sleeper in a bed now gets up before it walks off: `LayDown` has a third step, Rise, of `rest.riseSeconds` (Rules.json,
150 game seconds, 5 s at 1x). Skipped from the bare ground, with fire near, when hunger woke it and for the player's own
sleep.

### Not played by anything yet

PushUps, Squats, shower, fishing, sofa and TV, HaulCrate, HuntStalk, HuntKneelShoot, HarvestPick, LimpWalk, Cower,
Surrender, Vomit, DrunkStagger, Guitar, CommsConsole, Quench, Sculpt, PairBrawl, PairArrest, PairHelpUp,
PairRescueCarry, PairKiss, PairCuddle, PairHoldHandsWalk, PairSitOnBed, PairSitBedEdge, and PairSlowDance (the partner
spins: a tracking error). Horses and vehicles belong to the riding branch (7n9xzd). HandOver (feeding a patient or
prisoner) is still being made.

## Where the clips play (first plan; the defs above are what is true)

| Sim state | Clips |
|---|---|
| Mine | MineRock |
| CutPlant (tree) | ChopTree |
| SowCrop / HarvestPlant | SowKneel / HarvestPick |
| BuildFrame low / high | HammerLow / HammerHigh |
| CleanFilth | SweepFloor |
| HaulToCell (heavy) | HaulCrate |
| DoBill at a stove / smithy / tailor bench / sculpting / stonecutting / drug lab / butcher table / crafting bench | CookStove / SmithAnvil / SewCloth / Sculpt / Stonecutting / DrugLab / ButcherTable / SawBench |
| Research | ResearchDesk |
| Ingest at a table | SitToEat then EatAtTable |
| LayDown / BedRest | LieDownBed, SleepBed, GetUpFromBed |
| ExtinguishFire | BeatOutFire (FireExtinguisher with an extinguisher) |
| Refuel | Refuel |
| Hunt (bow) | HuntStalk, HuntKneelShoot |
| RepairBuilding / RepairGear | RepairMachine |
| Earthworks / dig | DigSpade |
| TendPatient / Operate | PairTend / PairSurgery |
| Rescue / CapturePrisoner | PairRescueCarry / PairArrest, PairHelpUp |
| Recreation: meditate, campfire, horseshoes, chess, billiards, music, TV, workout | Pray, CampfireSit, Horseshoes, Chess, Billiards, Guitar, WatchTv, PushUps/Squats |
| Talk (Chitchat, DeepTalk, KindWords) / Insult, Slight / lovers | PairChitchat / PairArgument / PairHug, PairKiss, PairCuddle, PairHoldHandsWalk, PairSlowDance |
| Mental breaks: Tantrum / sad ones / social fight | Tantrum / SadSlump+SadHuddle / PairBrawl |
| Drunk or high; leg injury; nausea; fear | DrunkStagger; LimpWalk, SelfBandage; Vomit; Surrender, Cower |
| Vehicles | Mount/Ride/DismountBike, Quad, Enter/Drive/ExitBuggy, Enter/Fly/ExitCockpit, MechClimbInOut |

## Batch 6 (2026-12-22): what had no proper animation, ranked by how often a player sees it

Checked against `PickEverydayMotion` and `GetActionAnimation` (Unreal side), the Mixamo set, and the 96 clips above.
Prompts are in project files `Mocap/prompts/batch6.md`.

| # | Action (sim state) | Shown today | New clip |
|---|---|---|---|
| 1 | Going to bed (`LieDown`, `LayDown`) | a half-second crouch, then a sleep pose | LieDownInBed |
| 2 | Eating with no table, or from the bag (`Eat`) | the same crouch | EatStanding |
| 3 | Taming, training, feeding animals (`Handle`) | nothing | OfferFeed |
| 4 | Putting clothes on (`WearApparel`) | nothing | PutOnClothes |
| 5 | A couple at bedtime (the approach to a shared bed) and in the morning | each alone | PairSitOnBed, PairSitBedEdge, WakeUpStretch, WakeUpRubEyes (the walk there: PairHoldHandsWalk) |
| 6 | Roof areas and overhead building (`AffectRoof`) | nothing | HammerOverhead |
| 7 | Poker | nothing | PokerPlay |
| 8 | Skygaze, watch clouds | nothing | LieDownSkygaze, Skygaze |
| 9 | Setting a sprung trap (`Rearm`) | nothing | SetTrap |
| 10 | Mortars (`Man`) | nothing | LoadMortar |
| 11 | Marriage proposal | the plain kiss clip | PairProposal |
| 12 | Feeding a patient or prisoner (`FeedPawn`) | nothing | dropped: in two videos the spoon never reached the patient |
| 13 | Scanner, deep drill (`Scan`, `Drill`) | nothing | WorkControls |
| 14 | Butchering a kill where it lies | a crouch | FieldButcher |
| 15 | Getting on and off a horse (asked for by the riding work) | nothing | MountHorse, DismountHorse |
| 16 | Training an animal (points at the floor, palm up for stay, two pats) | OfferFeed | TrainAnimal |
| 17 | Handing food or a thing over (`FeedPawn`, giving) | nothing | HandOver |
| 18 | Shearing, telescope, pulling up a blanket | a crouch or nothing | not made yet |

Already covered, so not made again: stripping a body (Mixamo `Rummaging`), picking things up (Mixamo `PickingUp`), hugs,
kisses, cuddling on a seat, slow dance, walking hand in hand. A couple asleep in each other's arms stays with the lovin
poses the game has (side by side, spooning, embracing).
