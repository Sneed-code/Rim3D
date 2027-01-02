#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "PhysicsClock.h"

#include "SmokeTest.generated.h"

class ACameraActor;
class ACharacter;
class FJsonObject;
class FJsonValue;
namespace colony { class Map; }

/**
 * Smoke tests that need the graphics card. Does nothing unless the game is
 * started with -SmokeTest=<name>. Each test places its own camera, measures
 * frame times, takes screenshots into Saved/Smoke/<name>/, writes
 * Saved/Smoke/<name>.json and quits with exit code 0 (pass) or 1 (fail).
 *
 * Tests: load (the level opens and the sim runs), crowd, terrain, sim (the bridge: defs, commands,
 * events, snapshots and blending, speed keys, replay file), overseer (the camera, picking, selection
 * and the ImGui panels), pawns (pawn actors, animation detail by distance, actions, MetaHumans),
 * saves (autosave, F5 quicksave, F9 quickload, F8 bug report), protagonist (direct control of a
 * colonist: Tab, first and third person, taking over another colonist, walls, pause, saves), looks
 * (seeded pawn looks on MetaHumans: body shapes, skin colour, height, Emberkin horns), world (the ground,
 * rock, roofs and plants drawn from the sim, rebuilt when rock is mined or a tree felled), buildings
 * (blueprints, frames, finished buildings, doors that slide open, and items drawn from the sim), orders (the architect
 * menu, the marks overlay, draft, move and attack orders and the alarm, driven as the mouse does), orders_world (building from the overseer view with real
 * Slate mouse and key events on the playtest's rainforest world start; smoke.ps1 adds its arguments), panels (the work and
 * schedule tabs, the colonist and bills panels and the message log, driven by their click handlers), fights (the
 * protagonist's gun, muzzle flashes, tracers, impacts, hit reactions, ragdolls, wound decals and the hitbox view),
 * handson (the controlled colonist mines, chops, picks up, delivers and builds by hand, and plans a building with the build ghost),
 * animals (animal actors on their A4 models: poses, scale by life stage, animation detail by distance),
 * mechs (the war machines' strikes timed to the sim's hit, their wrecks falling as ragdolls and coming to rest),
 * sky (sun and moon from the sim's clock, the season's sun height, rain, snow in the air and on the ground, wet ground, fog,
 * thunderstorm flashes and the date readout).
 * melee (carried and holstered weapons, the weapon switch key, melee swings timed to the sim, blocks, dodges and hit-stop),
 * finishers (a finisher per melee weapon at a downed enemy, Tab lock-on while sprinting by real keys, 3rd person aim, no floating weapons),
 * hurt (body-health.md part E: a hit zone wobbles and settles, a hurt leg limps, patching bends over the wound, a torso-downed pawn crawls),
 * motion (the sim's motion clips drawn: the hips stay on the sim's position through a roll, staggers, a sidestep and a knockdown),
 * clothes (worn apparel drawn on MetaHumans over a skin layer: stuff tint, torn look, hats and hair, taking off and stripping),
 * fire (the sim's lamps and fires as lights, flames, embers and smoke; burning pawns; burnt ground and ash),
 * levels (upper floors, stairs and ladders drawn, the overseer's Page Up / Page Down cutaway and picking, climbing stairs in direct mode),
 * perf (G3: the 1 km performance colony at 3x with rain, a fire and a 40-pirate raid; frame, GPU and sim cost).
 * sound (V20: the cues and their files, the voice budget, walls muffling, footsteps, loops, ambience, weather, music, the mixer).
 * aircraft (aircraft.md: the gunship lifting off, patrolling and landing, riding the skyrider, a jump pack burst with flames).
 * riding (riding.md: galloping, shooting to the side from the saddle, getting off, horses and vehicles in a battle).
 * shuttle (the landing zone tool and overlay, a visitors' shuttle flying in, swinging its engines down, landing with flames, dust and leaning grass, door opening).
 * look (L1, the look bench: the same shots of seed 42 every run for the before and after sheets; tools/look_sheet.ps1).
 * holsters (sneed 2026-11-30: carried weapons slung on the back and holstered on the hips of eight body types, clear of the head; pictures from behind and both sides).
 * district (one realistic city district from the concept art's viewpoint at Low, Medium, High and Ultra; pictures and frame times).
 * wires (power-wires.md: a line of poles planned by clicks, in a storm, close up, strung by a builder, torn and live; pictures).
 * suits (suit-body.md: the Concord's suits worn with their own weapons: size, hands on the grips, through a door, and back to normal when taken off; pictures).
 * horizon (the land past the map's edge to the horizon: from the edge, the overseer's height, high up, 5 km out; its GPU cost).
 * carry (sneed 2026-12-10: a carried body glued back to back on its carrier, with and without a jump pack; pictures).
 * jump (sneed 2026-11-28: the protagonist's jump standing, walking, running and sprinting; feet on the ground at the touchdown, no float or snap).
 * colonyview (sneed 2026-12-25: the colony view with a premade building against a pawn's view; where the frame time goes, within a budget).
 * bigbase (sneed 2026-12-22: 100 furnished rooms drawn the old way and the new way; frame, GPU and wall-change cost).
 * boats (2026-12-24: three boats on a lake, every button of the boat panel while paused, one sails, a line and a net with F).
 * feasts (2026-12-24: every button of the Feasts page while paused, then a feast with poles, bunting, lanterns and plates).
 * scenes (2026-12-24: the story scenes' player, whatever scene there is: it starts, waits under the menu, is skipped, ends).
 * insectlair (2026-12-24: the great lair drawn whole, looked into from above, dug and broken, and the ground back).
 * rest (2026-12-24: a harpy, a lizard-kin and a panther-kin on a chair, an armchair and a stool, then in bed).
 * townlife (2027-01-02: a small town at its chores: things in hands, nothing jumps, a blow makes one drop them; records only).
 * smoking (2027-01-01: a joint, a beer and flake taken: the thing meets the lips, breath comes out and hangs; records only).
 * Optional: -SteadyClock (docs/setup/steady-clock.md): a slow PC plays the test slower instead of in big jumps.
 * Optional: -SmokeTimeout=<seconds> (default 300) fails a run that hangs.
 * To add a test: write a Build<Name>Phases() and add a branch in OnWorldBeginPlay.
 * Run it with tools/smoke.ps1.
 */
UCLASS()
class RIM3D_API USmokeTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return !TestName.IsEmpty(); }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FPhase
	{
		FString Name;
		TFunction<void()> Setup;
		float WarmupSeconds = 5.0f;
		float MeasureSeconds = 15.0f;
		/** Runs when the phase ends, before the next one starts: checks results, calls Fail. */
		TFunction<void()> Verify;
		/** Runs every frame of the phase. */
		TFunction<void()> OnFrame;
		/** Take the screenshot half a second before the measuring starts, so its slow frame is not measured
		 *  (the perf test; at 1440p a screenshot frame takes about 400 ms). */
		bool bScreenshotInWarmup = false;
		/** Seconds into the measuring at which the screenshot is taken; under 0: a second in (or earlier in a short
		 *  phase). For a phase whose result only shows late (the dismember phase: after the pieces have landed). */
		float ScreenshotAt = -1.0f;
		/** Optional: the warmup lasts until this is true, for at most kReadyWait more real seconds (then Verify says what
		 *  is missing). For something made some frames later, such as a picture. */
		TFunction<bool()> Ready;
		/** The no-pop rule (docs/design/body-motion.md, sneed 2026-12-14: "fluid motion, no resets ... make a rule that
		 *  forces this"): every frame of the measuring, the controlled colonist's drawn hips, head and feet are checked
		 *  for a one-frame pop (FSmokePopMeter::Allowed), in every smoke test; a pop fails the phase. A phase that moves
		 *  the body on purpose (a test teleport, a ragdoll shot) turns it off with the reason in PopGuardOff. */
		FString PopGuardOff;
	};
	static constexpr double kReadyWait = 60.0;

	struct FFrameSample
	{
		float FrameMs;
		float GameMs;
		float RenderMs;
		float GpuMs;
	};

	void BuildLoadPhases();
	void BuildCrowdPhases();
	void BuildTerrainPhases();
	void BuildSimPhases();
	void BuildOverseerPhases();
	void BuildPawnsPhases();
	void BuildSavesPhases();
	void BuildProtagonistPhases();  // SmokeTestProtagonist.cpp
	void BuildSmokingPhases();      // SmokeTestSmoking.cpp (docs/design/smoking.md)
	void BuildTownLifePhases();     // SmokeTestTownLife.cpp (docs/design/town-ai.md)
	void BuildCaptivesPhases();     // SmokeTestCaptives.cpp (docs/design/captives.md)
	void BuildGunFlashPhases();     // SmokeTestGunFlash.cpp (docs/design/gun-flash.md)
	void BuildFirstPersonPhases();  // SmokeTestFirstPerson.cpp (docs/design/first-person.md)
	void BuildLooksPhases();        // SmokeTestLooks.cpp
	void BuildWorldPhases();        // SmokeTestWorld.cpp
	void BuildBuildingsPhases();    // SmokeTestBuildings.cpp
	void BuildOrdersPhases();       // SmokeTestOrders.cpp
	void BuildOrdersWorldPhases();  // SmokeTestOrdersWorld.cpp
	void BuildPanelsPhases();       // SmokeTestPanels.cpp
	void BuildHudPhases();          // SmokeTestHud.cpp
	void BuildNewGamePhases();      // SmokeTestNewGame.cpp
	void BuildTradePhases();        // SmokeTestTrade.cpp
	void BuildShuttlePhases();      // SmokeTestShuttle.cpp
	void BuildAircraftPhases();     // SmokeTestAircraft.cpp
	void BuildRidingPhases();       // SmokeTestRiding.cpp
	void BuildQuestsPhases();       // SmokeTestQuests.cpp
	void BuildPartyPhases();        // SmokeTestParty.cpp
	void BuildBindersPhases();      // SmokeTestBinders.cpp
	void BuildShipPhases();         // SmokeTestShip.cpp
	void BuildWorldMapPhases();     // SmokeTestWorldMap.cpp
	void BuildFightsPhases();       // SmokeTestFights.cpp
	void BuildHandsOnPhases();      // SmokeTestHandsOn.cpp
	void BuildAnimalsPhases();      // SmokeTestAnimals.cpp
	void BuildHolesPhases();        // SmokeTestHoles.cpp (holes and chunks shot and blown out of walls, docs/design/wall-holes.md)
	void BuildBigBasePhases();      // SmokeTestBigBase.cpp (a very big base measured before and after, docs/design/big-bases.md)
	void BuildColonyViewPhases();   // SmokeTestColonyView.cpp (what a frame of the colony view costs, docs/design/frame-cost.md)
	void BuildWallsPhases();        // SmokeTestWalls.cpp (the photoreal wall kits laid, corners, lone ends, holes, docs/design/wall-kits.md)
	void BuildBreakagePhases();     // SmokeTestBreakage.cpp (every pre-broken building model blown up, before and after pictures)
	void BuildMechsPhases();        // SmokeTestMechs.cpp (the war machines' strikes and ragdoll wrecks)
	void BuildSkyPhases();          // SmokeTestSky.cpp
	void BuildMeleePhases();        // SmokeTestMelee.cpp
	void BuildHolstersPhases();     // SmokeTestHolsters.cpp
	void BuildSuitsPhases();        // SmokeTestSuits.cpp
	void BuildFinishersPhases();    // SmokeTestFinishers.cpp
	void BuildMotionPhases();       // SmokeTestMotion.cpp
	void BuildIdlePhases();         // SmokeTestIdle.cpp
	void BuildHurtPhases();         // SmokeTestHurt.cpp
	void BuildGorePhases();         // SmokeTestGore.cpp
	void BuildClothesPhases();      // SmokeTestClothes.cpp
	void BuildLevelsPhases();       // SmokeTestLevels.cpp
	void BuildWorkshopPhases();     // SmokeTestWorkshop.cpp
	void BuildStarPortPhases();     // SmokeTestStarPort.cpp
	void BuildFeelPhases();         // SmokeTestFeel.cpp
	void BuildJumpPhases();         // SmokeTestJump.cpp
	void BuildCarryPhases();        // SmokeTestCarry.cpp (a downed body glued back to back, walking to sprinting, with a jump pack)
	void BuildImperialPhases();     // SmokeTestImperial.cpp (the imperial cruiser: looks, engines, guns, parts shot off, rooms)
	void BuildInventoryPhases();    // SmokeTestInventory.cpp
	void BuildProfilePhases();      // SmokeTestProfile.cpp
	void BuildMindPhases();         // SmokeTestMind.cpp
	void BuildExecutionsPhases();   // SmokeTestExecutions.cpp
	void BuildSpellsPhases();       // SmokeTestSpells.cpp
	void BuildParkourPhases();      // SmokeTestParkour.cpp
	void BuildMovesPhases();        // SmokeTestMoves.cpp
	void BuildFirePhases();         // SmokeTestFire.cpp
	void BuildPerfPhases();         // SmokeTestPerf.cpp
	void BuildOutlandPhases();      // SmokeTestOutland.cpp
	void BuildOtherMapPhases();     // SmokeTestOtherMap.cpp
	void BuildShuttleTripPhases();  // SmokeTestShuttleTrip.cpp
	void BuildScreensPhases();      // SmokeTestScreens.cpp (trip window, Defence window, mortar tiles)
	void BuildTemplePhases();       // SmokeTestTemple.cpp (the great temple's inside: arrival, every kind of room, a gate on its way, home)
	void BuildAboardPhases();       // SmokeTestAboard.cpp (the imperial cruiser's inside: hangar, every room, home again)
	void BuildStarshipPhases();     // SmokeTestStarship.cpp (the colony's own starship: dock, sections, flying, guns)
	void BuildFlyModePhases();      // SmokeTestFlyMode.cpp (docs/design/fly-mode.md)
	void BuildDevTravelPhases();    // SmokeTestDevTravel.cpp (docs/design/dev-travel.md)
	void BuildCyclonePhases();      // SmokeTestCyclone.cpp (docs/design/cyclone.md)
	void BuildVolcanoPhases();      // SmokeTestVolcano.cpp (docs/design/volcano.md)
	void BuildDevEventPhases();     // SmokeTestDevEvents.cpp (docs/design/dev-events.md)
	void BuildLandersPhases();      // SmokeTestLanders.cpp (docs/design/concord-shuttle.md)
	void BuildConvoysPhases();      // SmokeTestConvoys.cpp (docs/design/convoys.md)
	void BuildAlliesPhases();       // SmokeTestAllies.cpp (docs/design/allies.md)
	void BuildClustersPhases();     // SmokeTestClusters.cpp (docs/design/mech-clusters.md)
	void BuildFacesPhases();        // SmokeTestFaces.cpp
	void BuildBodiesPhases();       // SmokeTestBodies.cpp
	void BuildComparePhases();      // SmokeTestCompare.cpp
	void BuildDuelPhases();         // SmokeTestDuel.cpp (play; -DuelWatch: a check)
	void BuildShowcasePhases();     // SmokeTestCompare.cpp (play, not a check)
	void BuildCreatorPhases();      // SmokeTestCreator.cpp (the character creator to play with, not a check)
	void BuildGunRangePhases();     // SmokeTestGunRange.cpp (the first-person gun range to play, docs/design/gun-range.md)
	void BuildSoundPhases();        // SmokeTestSound.cpp
	void BuildLookPhases();         // SmokeTestLook.cpp
	void BuildWaterPhases();        // SmokeTestWater.cpp
	void BuildFloodPhases();        // SmokeTestFlood.cpp (moving water: a pool, a burst tank, a river let in)
	void BuildPowerPhases();        // SmokeTestPower.cpp
	void BuildGazePhases();         // SmokeTestGaze.cpp (people looking at each other, docs/design/looks-between-people.md)
	void BuildBeltsPhases();        // SmokeTestBelts.cpp (shield belts and force field bubbles, docs/design/field-bubble.md)
	void BuildWiresPhases();        // SmokeTestWires.cpp (hanging power wires, docs/design/power-wires.md)
	void BuildOilPhases();          // SmokeTestOil.cpp
	void BuildPoolPhases();         // SmokeTestPool.cpp
	void BuildBoatsPhases();        // SmokeTestBoats.cpp
	void BuildFeastsPhases();       // SmokeTestFeasts.cpp
	void BuildScenesPhases();       // SmokeTestScenes.cpp
	void BuildInsectLairPhases();   // SmokeTestInsectLair.cpp
	void BuildRoadsPhases();        // SmokeTestRoads.cpp (city roads and pavements, docs/design/roads.md)
	void BuildGlassHousePhases();   // SmokeTestGlassHouse.cpp
	void BuildFreeHandPhases();     // SmokeTestFreeHand.cpp (free hand mode: reach, grab with physics, lift, drop)
	void BuildBattlePhases();       // SmokeTestBattle.cpp (the Debug battle to watch, docs/design/battlefield.md)
	void BuildRestPhases();         // SmokeTestRest.cpp (wings and tails out of the way on seats and in beds, docs/design/wings-tails-rest.md)
	void BuildFlightPhases();       // SmokeTestFlight.cpp (harpies in the air and their nests, docs/design/flight.md)
	void BuildGliderPhases();       // SmokeTestGliders.cpp (gliders, parachutes and paratroopers, docs/design/gliders.md)
	void BuildSkyRocksPhases();     // SmokeTestSkyRocks.cpp (floating rocks over the tropics, docs/design/sky-rocks.md)
	void BuildMountainPhases();     // SmokeTestMountains.cpp (mountain ranges, cliffs and waterfalls, docs/design/mountains.md)
	void BuildDistrictPhases();     // SmokeTestDistrict.cpp (a realistic city district at every graphics setting, docs/design/city-district-rules.md)
	void BuildRailwayPhases();      // SmokeTestRailway.cpp (the port town's stop, quay and a train, then Thalassa's station, docs/design/railway.md)
	void BuildJoinedWalkPhases();    // SmokeTestJoinedWalk.cpp (over the line between two tiles of one connected world, docs/design/joined-world.md)
	void BuildHorizonPhases();      // SmokeTestHorizon.cpp (the land past the map's edge, docs/design/outer-land.md)
	void StartPhase(int32 Index);
	void FinishPhase();
	void WriteResultsAndQuit();
	void Fail(const FString& Message);
	/** A break of a rule about how fluid a body moves (the no-pop rule) that no run on the PC has passed yet: written down as
	 *  "NO-POP CHECK" with its numbers, and a fail only with Smoke.PopsFail 1. Turn that on once every smoke's numbers are
	 *  known and good. What never moved, landed or got up is Fail's. */
	void FailFluid(const FString& Message);

	/** Smoke switches (docs/setup/smoke-switches.md): on/off switches for the slow-frame allowances and the battle fps
	 *  compare, read once per run from %LOCALAPPDATA%\\Rim3D\\SmokeSwitches.json (every copy on the PC shares it). A
	 *  switch that is missing, or a missing file, is on; false turns that fix off and brings back the old strict check. */
	void LoadSmokeSwitches();
	bool SmokeSwitch(const TCHAR* Key) const;
	/** The longer of this frame and the one before (s): a sim hit or a pose change seen this frame may have come from
	 *  either, so the slow-frame allowances use the longer. */
	float RecentFrameSeconds() const { return FMath::Max(LastFrameSeconds, PrevFrameSeconds); }
	/** How busy the PC was in this phase so far: its mean frame length (the longest frame left out, a build's own hitch)
	 *  over ReferenceMs, at least 1. Timing checks of our own code (a chunk build, the horizon's first build) scale their
	 *  limits by it, so a PC running other work at a third of the frame rate gets three times the time. */
	float PhaseBusyFactor(float ReferenceMs) const;
	/** The steady clock (docs/setup/steady-clock.md): no frame counts for more than a set step of game time, so a busy PC
	 *  plays the test slower instead of in jumps. Off unless SmokeSwitches.json has "steadyClock": true or the command line
	 *  has -SteadyClock (-NoSteadyClock beats both). */
	void StartSteadyClock();
	/** Every few seconds: loosens the step when the test would run into its time limit, and says so in the notes. */
	void WatchSteadyClock();
	/** Real length of the frame just counted (s): with the steady clock on, DeltaTime no longer tells it. */
	float RealFrameSeconds(float DeltaTime);
	void SteadyClockReport(FJsonObject& Root);
	/** The battle smoke's frame rate against main's (SmokeTestBattle.cpp, switch battleFpsCompare): REPORT ONLY, never
	 *  fails. Every run is written to %LOCALAPPDATA%\\Rim3D\\SmokeFps\\battle.jsonl; a run from a PR's copy on a PC with no
	 *  builds, Blender or second Unreal running is compared with the newest such run of main, and a drop of over 10% is
	 *  written into the notes and the log as an FPS WARNING. */
	void BattleFpsCompare(double AvgFps);

	void ViewFrom(const FVector& Location, const FRotator& Rotation);
	void ClearSpawned();
	ACharacter* SpawnRunner(const FVector& Location, bool bMetaHuman, int32 Seed);
	void ApplySeededLook(AActor* MetaHuman, int32 Seed, FString& OutDescription);
	void BuildTerrain();
	void BuildTerrainMesh(const colony::Map& Map, double BuildStart);

	FString TestName;
	TArray<FPhase> Phases;
	int32 PhaseIndex = -1;
	float PhaseTime = 0.0f;
	/** The most phase time one frame may use up (s); 0 = all of it. A frame can freeze for seconds while the PC loads art
	 *  or builds shaders: without this it swallows a phase whole, before anything was drawn in it (a 9 s frame in the 10 s
	 *  of a mech's blows, 2026-12-25). The physics' own limit: a phase never runs ahead
	 *  of what is falling in it, however slow the PC. (It was half a second, more than the 0.4 s Unreal gives any frame, so it
	 *  held nothing back.) */
	float MaxPhaseStep = RimPhysics::MaxFrameSeconds;
	double ReadyWaitStart = 0.0;
	bool bPhaseReady = false;
	bool bScreenshotTaken = false;
	TArray<FFrameSample> Samples;
	TArray<TSharedPtr<FJsonValue>> Results;
	/** Extra numbers a phase's Verify reports; written into that phase's result, then cleared. */
	TMap<FString, double> PhaseNumbers;
	/** The no-pop rule's meter for the controlled colonist (FPhase::PopGuardOff), per phase. */
	TSharedPtr<struct FSmokePopMeter> PopGuard;
	TSharedPtr<struct FSmokeReactionMeter> ReactionMeter;
	FVector PopGuardActorLast = FVector::ZeroVector;
	/** The frame before's length: a smoke ticks before the frame's pose is made, so the step it reads was made in that one. */
	float PopGuardLastDelta = 0.0f;
	bool bPopGuardActorKnown = false;
	void PopGuardFrame(float DeltaTime);
	void PopGuardVerify();
	TArray<FString> Notes;
	TArray<FString> Errors;
	double StartSeconds = 0.0;
	double TimeoutSeconds = 300.0;
	bool bFinished = false;
	TMap<FString, bool> SmokeSwitches;
	float LastFrameSeconds = 0.0f;
	float PrevFrameSeconds = 0.0f;
	double PhaseFrameSum = 0.0;
	float PhaseFrameMax = 0.0f;
	int32 PhaseFrameCount = 0;
	/** The steady clock's step in use (s); nought: real time. */
	double SteadyStep = 0.0;
	double SteadyStepAtStart = 0.0;
	double SteadyNextLook = 0.0;
	double SteadyLastTick = 0.0;
	double SteadyGameSeconds = 0.0;
	double SteadyRealSeconds = 0.0;
	double SteadyLongestFrame = 0.0;
	int32 SteadyFrames = 0;
	int32 SteadyHeldFrames = 0;
	int32 SteadyMissedFrames = 0;
	/** The last real frame lengths (s), a ring. */
	TArray<float> SteadyRecent;

	UPROPERTY()
	TObjectPtr<ACameraActor> Camera;

	UPROPERTY()
	TArray<TObjectPtr<AActor>> Spawned;

	// Runners circle this point; each has its own radius and direction.
	FVector CrowdCentre = FVector::ZeroVector;
	TArray<float> RunnerRadius;
};
