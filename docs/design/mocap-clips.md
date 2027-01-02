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

## Where the clips play (planned hook-up)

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
Right hand holds the thing. Seats 45 cm. Ready only when also in `assets/animations.json`.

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
