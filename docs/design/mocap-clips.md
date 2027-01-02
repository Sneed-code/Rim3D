# Video mocap clips (Omni and Muse dummies)

AI-made videos of faceless mannequins doing everyday work and two-person interactions become game animation clips.
Source videos: project files `Mocap/omni/` (one person) and `Mocap/muse/` (pairs, red = initiator, blue = partner);
the list with each clip's use is `Mocap/README.md`. The videos are never in Git.

Every clip on one page (what it shows, video, finished file, played by the game or not): project files `Mocap/INDEX.md`, written by
`tools/mocap/clip_index.py`.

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
- **Sitting at a table to chat** (`SitAtTable`) is SeatedIdle, hands on the table; a chair anywhere else keeps SofaSit.
- **Unreal shows it.** `ASimPawnActor::UpdateMotionCue` runs one `colony::MotionTrack` per pawn: entry clip, main clip,
  exit clip, each starting where the last left off. Work with a tool goes through `UWorkToolSubsystem` (`"work": true`).
  A clip whose asset is missing falls back to the motion the game had before. Console: `Work.Mocap 0` turns the work
  clips off.
- **Cost:** one lookup per pawn per snapshot, one short struct per pawn that plays something. No extra tick, no extra
  components, except what is in the hand.

Fields of a motion: `jobs`, `activities` (recreation), `breaks`, `talks` say when; `at` limits it to buildings;
`bed`/`seated`/`high`/`rising`/`low`/`tight`/`self` narrow it; `enter`, `clip`, `exit`, `partner` are the takes; `from`,
`to`, `rate`, `once`, `fadeIn`, `fadeOut` how they play; `forward` steps up to the bench; `sideways` is where a bed clip
stands beside the bed (no room there: `tight`, the plain sleeping pose); `apart`, `leadTurn`, `partnerTurn` place a pair. `closer` and
`touches` fit the pair to bodies of any size and are found by a tool, never set by hand ([pair-motions.md](pair-motions.md)).

### Clips cut for the game

`tools/mocap/game_prep.py` (Blender) cuts and re-centres cleaned clips: `BedLieDown`, `BedGetUp`, `BedGetUpB`,
`FloorGetUp`, `SitDown`, `StandUp`, and one file per person of a pair about its own spot (`PairChitchatB`,
`PairArgumentB`, `PairProposalB`, `PairHugA`, `PairHugB`, `PairCuddleB`). It also joins two clips into one: `ResearchLong`,
`SewLong`, `SmithLong` (now and then a stretch, the cloth held up, hot metal cooled), `SofaSit`, `SofaWatch` and
`LiftWounded`. The hug is also brought closer (`closer`): tracking had kept
the two 65 cm apart. **Every clip must carry the body mesh**: MakeHumanArt imports it as a skeletal mesh and reads the
rest pose off it.

### Getting up

A sleeper in a bed now gets up before it walks off: `LayDown` has a third step, Rise, of `rest.riseSeconds` (Rules.json,
150 game seconds, 5 s at 1x). Skipped from the bare ground, when hunger woke it and for the player's own sleep. **A raid
alarm, a fire at home or a fire near the bed ends it that very second**, also half way up, for everybody, medics and those
who ignore alarms too (`JobSystem::setEmergency`). The clips start 7 cm further up the bed, so the toes stay inside it.

### Things only a motion holds

A motion with a `tool` but no `work` holds a thing of its own (`ThingView::motionTool`): the fishing rod and the ukulele.
`UWorkToolSubsystem::PlaceHeld` puts it in the hands while the main clip runs, as `Rules/WorkTools.json` `motionTools.<Name>`
says: `hold` "across" is an instrument (strummed at the right hand, neck to the left one), "ahead" a rod (out at `slant`
degrees, tipped up to 18 degrees either way so the float, `lineM` under the tip, lies on the water; the sim gives the
water's height as `MotionView::seatM`). Models: `tools/fishing_rod.py` (ours, scanned textures) and Poly Haven's
Ukulele_01 (`assets/polyhaven_models.json`, `neck`).

An overseer's whip and cane (`tools/overseer_tools.py`, `hold` "fist"): `overseeing.md`. Of a pair only the one who leads
holds the tool.

### What a pawn is in, or has in it

- `"when": "carrying"`: LiftWounded, driven by the sim's lift (`MotionView::sync` from `carryShare`), backwards when the
  body is laid down. The old bend of the back only adds the last lean.
- `"when": "sheltering"`: Cower, the unarmed once they stand in their alarm shelter (they count as drafted: this one motion
  is let through).
- `"when": "petting"`: PetAnimal, someone with nothing to do whom a tame dog or cat has come to (animal-ways.md "Being
  petted"). The body goes `apart` (at 1.80 m) from the animal's middle line, the clip runs on the animal's clock, and
  `strokes` say when which hand lies on its back; how high that is comes from the animal's measured tubes
  (`pairfit::strokeFit`), so a cat, a pup and a big dog all work. For a low one the back bends further.
- `"when": "couple"`: PairCuddle, spouses or lovers side by side on one couch in their free time.
- `hediffs` + `fromSeverity` (+ `every`): idle and drunk sways (alcohol from 0.4, "drunk"); food poisoning or a pounding
  hangover is sick for 9 s about every minute and a half. Only to look at: vomiting as a job is not built.
- `talking` + `older`: chatting on a chair keeps the Mixamo gestures; between talks SofaSit.

"cowering": a slave for a moment after a session with an overseer (`overseeing.md`).

### Not used, and why

- Walking clips (LimpWalk, SadSlump, HuntStalk, HaulCrate, PairHoldHandsWalk): the game's own walk keeps the feet on the
  ground at any speed and limps by itself.
- Nothing in the game to play them for: Shower, FireExtinguisher, CommsConsole, Surrender, PairArrest, PairComfort, Sculpt,
  PairSitBedEdge, PairSitOnBed.
- The game has a better one: PairKiss, PairBrawl (real punches), PairHelpUp (getting up by itself), HuntKneelShoot (the gun
  hold owns the hands). PairSlowDance has a tracking error (the partner spins): `PairSlowDanceA/B` (game_prep) keep only the good seconds, there and back, and are what the game plays (SlowDance).
- Horses, vehicles, cockpit and mech clips belong to 7n9xzd and ttf5kw.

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
| Talk (Chitchat, DeepTalk, KindWords) / Insult, Slight / lovers | PairChitchat / PairArgument / PairHug, PairKiss, PairCuddle, PairHoldHandsWalk, PairSlowDanceA/B |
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
| 18 | Petting a dog or cat: kneels, strokes a back 0.45 m high, pats with the other hand, stands up | nothing | PetAnimal |
| 19 | Sitting at a table, hands resting on it | nothing | SeatedIdle (loop) |
| 20 | Operating (remake: patient and surgeon close together; the surgeon stands at the patient's head) | the old clip had them too far apart | PairSurgery (loop; table top 0.75 m real, PairSurgeryPartner lies on it) |
| 21 | Finishing a downed enemy with a spear: walks up, right foot on the body, two-handed drive with the body's weight, pulls out, back to guard | hand-made executions | SpearFinish (point goes in at 4.0 s, out from 6.0 s, foot off at 8.0 s) |
| 22 | Back massage on the massage table | nothing | PairBackRubTableA (giver, stands), PairBackRubTableB (client, face down), loop |
| 23 | Floating on the back | a stroke clip | FloatOnBack, loop |
| 24 | Shearing, heaving a fallen thing upright, workbench, telescope, pulling up a blanket | a crouch or nothing | not made yet |

## Grok batch (2026-12-27): mounts, spells, storm, fright
Filmed with Grok (prompts: project files Mocap/prompts/grok1.md), tracked and cleaned like the rest. Nothing in the game plays them yet.
A clip in this table is ready only if it is also in `assets/animations.json`. Lengths are in clean_report.json.
`"floor": true` in a cut lifts a fallen or lying body so that nothing is under the floor. Heights are real ones: the seat is where the hips end.

| Clip | What it is | For |
|---|---|---|
| MountTall, DismountTall | right foot in a stirrup, left leg over, sits; the same backwards | raptor, tall horse (mirror it for the other side) |
| MountVault | hands on the back, springs up from the ground, sits | a quick start on a horse or motorcycle |
| RideCrouched, RideGallop (loops) | low over the neck; hips rolling at a gallop | raptor at a sprint, horse at a gallop |
| CallMount | whistles on two fingers, waves, beckons | calling an own mount |
| FallFromMount | knocked back out of the saddle, over the side, down, up on one elbow | a rider who is shot |
| CastPush | gathers at the hip, thrusts both palms, holds for 4 s | cone of cold, frostbolt |
| CastRaise | sinks down, lifts something out of the earth overhead | void rift, starless maw |
| CastSky | circles one arm overhead, whips it down ahead | twister, thunderbolt |
| StormWalk (loop), StormFall | leaning into a gale; blown over, clings to the ground, gets up | cyclones |
| PatOutFire | beats at the chest, drops, rolls, pats the legs | burning people |
| FlinchDuck, BlastBrace, TerrifiedFall | a shot close by; arms up against a blast, down on one knee; backs off from something huge and falls | gunfire, explosions, big monsters |
| HeaveUpright, WorkbenchAssemble (loop), ThrowBucket, LoadLauncher, ClapCheer | raising a wall frame, small assembly, water on a fire, a rocket into a tube, applause | building, crafting, fire fighting, launchers, festivals |
| BagClub, BagFists, BagPinned, BagSaw, BagStaff, ShieldLying | blows on a padded sack lying on the floor, each with its own tool; the last lies behind a shield | the executions thread |
| WoundedCrawl | drags itself on by the elbows, on the spot | badly hurt people |
| ChokeSmoke | coughs, arm over the face, sinks down | smoke, toxic gas |
| LadderClimb, ClimbWall, ForceDoor | two rungs up (0.23 m each) a leaning ladder; jumps, hangs and pulls up onto a wall 2 m high, ends sitting on it; shoulder against a door | storeys, raids |
| PushCart, DragCrate, ShoulderSack, ThrowOverWall, ClearRubble | moving heavy things (PushCart: the feet skate 16 cm a second, so use its upper body over a slow walk) | hauling, clearing |
| CprPress (loop), CarryBeamEnd, ArmWrestle, ToastDrink | one person of a pair, tracked alone: kneeling chest presses (hands near the floor: IK them up onto the chest); squats, lifts one end of a beam, carries it, puts it down; arm on a table; raises a mug and drinks | first aid, building, evenings; the other person plays the same clip (a lying patient needs none) |
| ScreamCower, PanicRun (loop, on the spot), CowerRise | hands over the ears: struck and sinking into a half crouch; running; getting up again from a deep crouch (blend 0.5 s from ScreamCower's end) | psychic scream, any fear |
| TrollWalk (loop), TrollSmash | bent far forward, arms hanging; two-handed club overhead to the ground, then a swing to the side | troll, big brutes |
| SkeletonWalk, SkeletonGuardWalk (loops) | stiff walk, arms hanging; the same with bent, raised arms | skeletons |
| LichGesture | right arm slowly up from the side, thrust with a step, left hand low as on a staff | lich, casters |
| FlayerGlide (loop), FlayerPush | small smooth steps, hands held before the body; still, then both open hands pushed forward | mind flayers |
| MarshalAircraft | two lit wands, waves an aircraft in | landing pads |

### From real recordings (2026-12-24)

The CMU motion capture library (free for any use) has whole people and pairs; look there before filming. `tools/mocap/cmu_take.py`
fetches a take and writes it where `clip_clean.py` looks (`cmu_<take>` in `assets/mocap_clips.json`); fingers are not recorded.

| Clip | What | Take |
| --- | --- | --- |
| DanceCharleston, DanceTwist, DanceStep, DanceSalsa, DanceSalsaLead | dancing alone, loops (the last has a deep lunge) | 103_03, 141_12, 111_05, 61_12, 60_02 |
| DrinkStanding | takes a bottle or cup, drinks it standing, right hand | 79_33 |
| PlayViolin, PlayDrums | playing on one's feet, loops | 80_36, 80_13 |
| GiveSpeech | talking to a crowd with the right hand, loop | 80_14 |
| Cheer | throws the arms up, glad, several times | 79_69 |
| PoolClimbOut | hands on the edge, knee up, stands: out of the water onto a ledge 0.6 m up (the take played backwards, `reverse`) | 81_14 |
| PoolLadderUp, PoolLadderDown | two or three rungs, 0.58 m, facing the ladder, hands on rails | 143_37 |
| EdgeSitKick | sits on an edge, hands beside the hips, swings the legs, loop | 14_29 |
| CaneStroke, WhipStroke | one-handed stroke sideways, feet planted; overhand stroke with a step, right hand | 02_09, 113_24 |
| WashWindow, MopFloor, PushBroom, RakeLeaves (loops) | wiping a pane; mopping while moving about; short push broom strokes; raking | 13_20, 14_13, 143_28, 80_34 |
| StandingRow (loop) | rowing on one's feet, like a gondolier or raftsman | 79_95 |
| PickUpBasket, PlantTree | lifts a laundry basket off the floor and turns away; bends and sets a young tree in the ground | 143_13, 79_26 |
| WaitRestless, WaitHandOnHip, BentOldWait (loops) | waiting for somebody, turning about; hands on hips, shifting the weight; bent very low, hands near the knees | 40_10, 137_28, 137_32 |
| ShiverCold, LaughHard, SwatBugs | arms wrapped, shivering (loop); doubles over laughing, slaps the knees; fights off insects | 79_68, 14_17, 76_05 |
| DirectTraffic (loop), SitGroundRelax (loop) | waves and points carts along; sits on the ground, knees up | 14_24, 82_05 |
| PairPassDrink (+ Partner) | one hands the other a drink, who drinks it | 22_13 + 23_13 |
| SmokeStandB | 80_28 | stands and smokes with the right hand (at the mouth about 8 to 9.5 s and 13 to 15 s), drinks with the left (10 to 12 s); hands down at both ends, loops |

The salsa couples (60 and 61) look right but don't pass `tools/clipping/check.py pairs`: 8 to 18 cm of clipping between different body sizes.

Already covered, so not made again: stripping a body (Mixamo `Rummaging`), picking things up (Mixamo `PickingUp`), hugs,
kisses, cuddling on a seat, slow dance, walking hand in hand. A couple asleep in each other's arms stays with the lovin
poses the game has (side by side, spooning, embracing).

## Smoking and drugs (1 Jan 2027, filmed with Grok)
Right hand holds the thing. Seats 45 cm. Ready only when also in `assets/animations.json`. All are played in the towns (`Rules/TownLife.json`, motions `Town*` and `PairTown*`).

| Clip | What it shows | Video |
|---|---|---|
| SmokeStand (loop) | arms at the sides, one slow draw, hand down, breathes out | grok_212 |
| LightUp | cigarette to the mouth, left hand shields, lighter, first draw, head back, breathes out | grok_190 |
| SmokeArms (loop) | left arm across the belly holding the right elbow, draws, flicks the ash | grok_191 |
| SmokeLean (loop) | back against a wall, one foot on it, draws, long breath out | grok_192 |
| SmokeBench (loop) | on a bench, elbows on the knees, draws, looks at the tip | grok_193 |
| SmokeGround (loop) | on the ground, one knee up, leaning back on the left hand | grok_194 |
| SmokeSquat (loop) | on the heels, forearms on the knees, two draws | grok_211 |
| SmokeCough, SmokeStub | a big draw and a coughing fit; grinds it out with the right foot | grok_197 |
| SmokeWalk (loop, on the spot) | strolls, draws while walking | grok_209 |
| SmokeLounge (loop) | far back in an armchair, hand on the arm rest, breathes out upwards | grok_218 |
| SmokeChair (loop) | on a chair, one leg over the other, smokes and talks with the hand | grok_219 |
| SmokeRailing (loop) | leaning on a railing 105 cm, both forearms on it | grok_220 |
| SmokeNervous (loop) | standing, short quick draw, rubs the neck with the other hand | grok_221 |
| SmokePipe (loop) | short pipe: puffs, takes it out, points with the stem | grok_195 |
| WaterPipe (loop) | cross-legged on the floor, hose in the right hand, leans back to breathe out | grok_196 |
| PairPassJoint (+ Partner) | one draws and hands it over, the other draws | grok_198 |
| PairGiveLight (+ Partner) | gives a light to the other, who bends forward | grok_199 |
| PairShareBench (+ Partner) | side by side on a bench, passes it across | grok_200 |
| PairTalkSmoke (+ Partner, loop) | two smokers chatting 1.2 m apart | grok_201 |
| Snort | bends over a table 90 cm high, sniffs along it, head back, rubs the nose | grok_202 |
| InjectArm | presses an injector into the left elbow, stretches the arm, rolls the shoulders | grok_210 |
| TakePill | tosses a pill from the right palm into the mouth, swallows, wipes the mouth | grok_204 |
| TeaSip | bowl in both hands, blows, sips, lowers it | grok_205 |
| DreamySway (loop) | high: sways, watches its own hand | grok_206 |
| WiredIdle (loop) | jittery: looks about, scratches, rubs the nose | grok_207 |
| NodOff (loop) | on a bench against a wall, head sinks, jerks half awake | grok_208 |
| Shakes (loop) | withdrawal: hugs itself, shivers, scratches | grok_213 |
| DrinkSeated (loop) | bottle on the right thigh, two sips | grok_214 |
| AmpedIdle (loop) | bounces, rolls the shoulders, shakes out the arms | grok_215 |
| HoldHead (loop) | hangover: hunched, rubs the temples, sways | grok_216 |

## Town life (Jan 2027, filmed with Grok, Omni and Meta Muse)
Ready only when also in `assets/animations.json`.

| Clip | What it shows | Video |
|---|---|---|
| Juggle (loop) | three balls | grok_170_juggle |
| ScrubWashing (loop) | bent over a tub, scrubs on a board, wrings | grok_171_scrub_washing |
| PlayFlute (loop) | standing, flute to the right | grok_172_flute |
| CarryOnHead (loop) | walks on the spot with a basket on the head, one hand up | grok_173_basket_head |
| WeaveLoom (loop) | seated on a stool 45 cm at an upright loom | grok_174_weave |
| TownCrier | rings a hand bell, unrolls a sheet and reads it out | grok_175_town_crier |
| GrindGrain (loop) | turns a hand mill on a table 75 cm | grok_176_grind_grain |
| SharpenBlade (loop) | pedals a grindstone 90 cm, holds the blade to it, looks along it | grok_177_sharpen_blade |
| PaintWall (loop) | long brush strokes, high and low | grok_178_paint_wall |
| ReadNotice | bends towards a notice board, points, scratches the head | grok_179_notice_board |
| SitSteps (loop) | sits on steps 45 cm, chin in the hand, looks about | grok_180_sit_steps |
| ShearWool (loop) | bent over a fleece on a bench 50 cm, works with shears | grok_181_shear |
| PairPickpocket (+ Partner) | one sneaks up from behind and takes something from the other's belt | grok_182_pickpocket_pair |
| PairGiveBread (+ Partner) | a loaf over a table, thanks | grok_183_give_bread_pair |
| PairBlessing (+ Partner) | one kneels and is blessed, gets up | grok_184_blessing_pair |
| PairGateGuard (+ Partner) | a guard stops a traveller, who shows a paper | grok_185_gate_guard_pair |
| HangWashing | takes wet cloth from a basket, pegs it on a line 1.8 m, twice | omni_170_hang_washing |
| DrawWell | pulls a bucket up from a well (wall 80 cm), sets it down | omni_171_draw_well |
| YokeWalk (loop) | walks on the spot with a yoke and two buckets | omni_172_yoke_walk |
| GuardSpear (loop) | stands with a spear, looks about, shades the eyes | omni_173_guard_spear |
| PottersWheel (loop) | seated on a stool 45 cm at a wheel 50 cm | omni_174_potters_wheel |
| NightWatch (loop) | walks on the spot with a lantern in the right hand | omni_175_night_watch |
| GraveFlowers | steps up, kneels, lays flowers, touches the stone, stands | omni_176_grave_flowers |
| WaiterTray (loop) | walks on the spot with a tray on the right hand | omni_177_waiter_tray |
| WeighGoods (loop) | weighs goods on a table 85 cm | omni_178_weigh_goods |
| LeanRailing (loop) | both forearms on a railing 105 cm | msolo_G_railing |
| WarmHands (loop) | hands over a fire basket 75 cm, rubs them, blows on them | msolo_H_warming_hands |
| MarketSeller (loop) | calls out, holds up fruit, offers it (table 75 cm) | msolo_I_market_seller |
| DozeBench (loop) | arms crossed on a bench with a back 45 cm, head sinks, jerks awake | msolo_J_dozing |
| KneadDough (loop) | both hands on a table 85 cm | msolo_K_kneading |
| Lamplighter | walks up with a pole, lights a lamp at 3 m | msolo_L_lamplighter |
| PairHaggle (+ Partner) | over a table 90 cm: one points at the goods, the other refuses with a raised hand | muse_t_A_haggling |
| PairSealDeal (+ Partner) | over a table 90 cm: thinks, offers, handshake | muse_t_A_haggling |
| PairBarkeeper (+ Partner) | barkeeper wipes, serves over a bar 110 cm, the guest drinks | muse_t_B_barkeeper |
| PairLoadCart (+ Partner) | one hands boxes up to the other on a platform (the clip has both on the same floor: raise the Partner) | muse_t_C_loading_a_cart |
| PairServePot (+ Partner) | ladles from a pot 80 cm into the other's bowl | muse_t_D_serving_food |
| PairBegCoin (+ Partner) | a beggar sits on the ground, the other stops and gives a coin | muse_t_E_begging |
| PairPorters (+ Partner) | two lift a chest 1.2 m, carry it, set it down | muse_t_F_two_porters |

## People in cuffs, irons and ropes (2 Jan 2027, cut by rule from clips above)
`tools/captives/clips.py` makes them; who plays them when: `docs/design/captives.md`.

| Clip | What it shows |
|---|---|
| CaptiveStand (loop) | stands in cuffs, hands before the belly, head low |
| CaptiveRestless (loop) | stands in cuffs, looks about, shifts from foot to foot |
| CaptiveWalk (loop) | shuffles in leg irons, wrists cuffed before the belly |
| CaptiveWalkBehind (loop) | shuffles in leg irons, wrists behind the back |
| CaptiveStumble | catches a foot in the chain, goes down on one knee and gets up again |
| CaptiveKneelDown | from standing down on the knees, hands tied behind the back |
| CaptiveKneel (loop) | kneels, hands tied behind the back |
| CaptiveKneelUp | from the knees up on the feet, hands tied behind the back |
| CaptiveSit (loop) | sits on the ground in cuffs, knees up, head down |
| CaptiveSitBehind (loop) | sits cross-legged, hands tied behind the back |
| CaptiveHogtied (loop) | lies face down, wrists and ankles tied together behind the back, breathing |
| CaptiveHogtiedStruggle (loop) | hogtied: rocks, pulls at the rope, gives up |
| CaptiveHang (loop) | hangs by the wrists, arms and legs spread, chained to a wall or frame; head down, shifts the weight |
| CaptiveHangPull (loop) | hangs in the chains, pulls at them and lifts the head |
| CaptiveFreed | let go: rubs one wrist, then the other |
