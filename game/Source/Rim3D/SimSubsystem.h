#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

#include <functional>
#include <memory>
#include <vector>

#include "SimSubsystem.generated.h"

class FSimInputProcessor;

/** Called once per sim event, right after the step that produced it. */
DECLARE_MULTICAST_DELEGATE_OneParam(FSimEventSignature, const colony::Event&);

/** One connected world: a pawn went over the line between two joined tiles without the view going along. */
struct FSimPassing
{
	int32 FromTile = -1;
	int32 ToTile = -1;
	colony::Entity Was = colony::kNoEntity;
	colony::Entity Now = colony::kNoEntity;
};

/** Called before every sim step, right before the commands queued so far are applied by it. */
DECLARE_MULTICAST_DELEGATE(FSimBeforeStepSignature);
DECLARE_MULTICAST_DELEGATE_OneParam(FSimCommandSignature, const colony::Command&);

/** One connected world (docs/design/joined-world.md): the view went over the line between two tiles with the player's own
 *  colonist. Nothing moved in Unreal's world; the pawns that went along have new numbers on the new map. */
struct FSimCrossing
{
	int32 FromTile = -1;
	int32 ToTile = -1;
	/** USimSubsystem::GetSimGeneration before the crossing: what a drawing system built for the old map carries. */
	int32 FromGeneration = -1;
	/** Add to a place in the old map's metres to get the new map's. */
	FVector2D ShiftM = FVector2D::ZeroVector;
	/** Who each pawn was, and is now. */
	TArray<TPair<colony::Entity, colony::Entity>> Pawns;

	colony::Entity NowOf(colony::Entity Was) const
	{
		for (const TPair<colony::Entity, colony::Entity>& P : Pawns)
		{
			if (P.Key == Was)
			{
				return P.Value;
			}
		}
		return colony::kNoEntity;
	}
};
DECLARE_MULTICAST_DELEGATE_OneParam(FSimCrossedSignature, const FSimCrossing&);
DECLARE_MULTICAST_DELEGATE_OneParam(FSimPassedSignature, const FSimPassing&);

/** How a sim is started: which data folder, which seed, and the Stage 0 hauling test's size. */
struct FSimStartOptions
{
	/** Folder holding defs/ and tuning.json. Empty: <repo>/data, or -SimData=<folder>. */
	FString DataRoot;
	uint64 Seed = 42;
	int32 MapSize = 1024;
	int32 Pawns = 0;
	int32 Items = 0;
	bool bFlatMap = false;
	/** A volcano stands in the middle of the map (test scenes; docs/design/volcano.md). */
	bool bVolcano = false;
	/** A great insect lair under the map (docs/design/insect-lair.md). The game's own start has one; command line: -SimLair. */
	bool bInsectLair = false;
	/** A Scenarios def to start, e.g. "Crashlanded": the protagonist and colonists near the middle
	 *  of the map. Empty: none. Command line: -SimScenario=Crashlanded. */
	FString Scenario;
	/** A TownLayouts def to build a town of beside the start (towns plan, the Debug page's town scene). Empty: none.
	 *  Command line: -SimTown=modern_town_a. */
	FString Town;
	/** Wild animals when the map is made, in percent of the biome's animal density (0: none). The game's own
	 *  start has 100 (-SimWildAnimals=<percent> to change it); tests start without unless they ask. */
	int32 WildAnimals = 0;
	/** Play on a world map (docs/design/world-map.md): the colony's map is the start tile's. Command line:
	 *  -SimWorld, -SimWorldSeed=<n> (0: the sim's seed), -SimWorldTile=<n> (-1: picked by the scenario's biome). */
	bool bWorld = false;
	uint64 WorldSeed = 0;
	int32 WorldWidth = 0;
	int32 WorldHeight = 0;
	int32 WorldStartTile = -1;
	/** How the world is made (colony::World::kPlanetGenerator...). 0: the newest; a game begun before keeps its own. */
	int32 WorldGenerator = 0;
	/** Real minutes a game day lasts at 1x, 48 to 120 (docs/design/day-length.md). The game's own start takes the
	 *  player's setting (the Settings window); command line: -SimDayMinutes=<n>. */
	int32 DayMinutes = 48;
	/** The title screen's living backdrop (the TitleBackdrop scenario: a wild rainforest tile, no people), not a game:
	 *  the title offers no "Back to the game" for it and a new colony replaces it. */
	bool bTitle = false;
	/** One connected world (docs/design/joined-world.md): the tiles round the colony are walked onto with no loading. Needs
	 *  bWorld. Off until it has been tried on the PC; command line: -SimJoined, console: World.Joined 1 before a new game. */
	bool bJoined = false;
};

/** Sim cost, averaged over about a second of real time. */
struct FSimTimings
{
	double StepsPerFrame = 0.0;
	/** Time the sim took per frame (steps, snapshots, events): the number the 5 ms budget is about. */
	double AvgFrameMs = 0.0;
	double MaxFrameMs = 0.0;
	/** One sim step on its own. */
	double AvgStepMs = 0.0;
	double MaxStepMs = 0.0;
	/** Writing the snapshots, per frame. */
	double AvgSnapshotMs = 0.0;
};

/**
 * The bridge between Unreal and the colony sim (docs/design/bridge.md). Owns the sim for a game
 * world and steps it one game second at a time, 30 steps per real second at 1x. Unreal changes the
 * sim only through Submit (commands), hears what happened through OnSimEvent, and reads state from
 * the two newest snapshots, blending them by how far the frame is into the next step.
 * This is the only place that converts sim units (metres, Z up from the ground) to Unreal's.
 *
 * Keys (also work in the smoke tests): Space pauses and resumes, 1 / 2 / 3 set the speed,
 * . (period) steps once while paused, F7 saves a replay of the session to Saved/Replays/,
 * F5 quicksaves and F9 quickloads (Saved/Saves/, docs/design/saves.md), F8 writes a bug report
 * (a replay, a save and a readable dump in one folder under Saved/BugReports/). The game also
 * autosaves every 15 real minutes of unpaused play (not on the title backdrop or in a debug scene), rotating through
 * five files autosave-1 to autosave-5 (always the oldest is written next).
 * Console: Sim.Speed, Sim.Spawn, Sim.SaveReplay, Sim.Save, Sim.Load, Sim.BugReport,
 * Sim.ShowTimings, Sim.DebugDraw.
 */
UCLASS()
class RIM3D_API USimSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** A refused order that is shown nowhere but the log (a growing zone dragged where there is no free soil). */
	/** Refusals that get no red notice: zone drags over taken ground (sneed 2026-12-07) and pressing attack, block, fire
	 *  or throw before the last one is over ("Not ready to swing yet" spam, sneed 2026-12-10). */
	static bool IsQuietFailure(const std::string& Message)
	{
		return Message.find("no free soil") != std::string::npos || Message.rfind("not ready to ", 0) == 0;
	}

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Runs this frame's steps and sets the blend, once a frame, whichever asks first: the sim's own tick, or a
	 *  subsystem that draws the blend (the pawns), which may tick before it. Without it the pawns were drawn with the
	 *  last frame's blend on some frames: moved by the last frame's time, so their speed wavered frame to frame. */
	void AdvanceFrame(float DeltaTime);

	/** Starts a new sim, replacing the running one. Returns false if the data folder has broken defs
	 *  (the sim then starts with no defs, and the problems are in the log). */
	bool StartSim(const FSimStartOptions& Options);

	/** 0 pauses; 1, 2 and 3 are the normal speeds. */
	UFUNCTION(BlueprintCallable, Category = "Colony")
	void SetSpeed(int32 NewSpeed);

	UFUNCTION(BlueprintPure, Category = "Colony")
	int32 GetSpeed() const { return Speed; }

	/** The fastest speed the keys and buttons may set (3 normally; direct control holds it at 1,
	 *  because the player's body moves in real time). Lowering it lowers the current speed too. */
	void SetMaxSpeed(int32 NewMax);
	int32 GetMaxSpeed() const { return MaxSpeed; }

	/** Pauses, or resumes at the speed it had before. */
	UFUNCTION(BlueprintCallable, Category = "Colony")
	void TogglePause();

	/** Runs exactly one step now (useful while paused). */
	UFUNCTION(BlueprintCallable, Category = "Colony")
	void StepOnce();
	/** Developer travel (docs/design/dev-travel.md): the main character is on this world tile at once, under 0 home, and the
	 *  view with it. Runs one step, paused or not. Empty when it worked, else why not, in plain words. */
	FString DevTravel(int32 Tile);
	/** Fast travel (docs/design/fast-travel.md): the main character is at this TravelPoint at once (0: the colony), and the view
	 *  with it. Empty when it worked, else why not, in plain words. */
	FString FastTravel(uint32 Point);
	/** The developer menu's events (docs/design/dev-events.md) on the viewed map, or the colony's own. At once, paused or not.
	 *  Empty when it worked, else why not, in plain words. */
	FString DevEvent(colony::DevEventCommand Command, bool bOnColony);

	UFUNCTION(BlueprintPure, Category = "Colony")
	int64 GetGameSeconds() const;

	/** Steps run (real time). Use it, not GetGameSeconds, to tell whether a step has run: with a day longer
	 *  than 48 minutes the calendar stands still on some steps (docs/design/day-length.md). */
	int64 GetSteps() const;

	/** The day length now, in real minutes at 1x (48 to 120). */
	int32 GetDayMinutes() const;
	/** Changes the day length of the running game and keeps it as the player's setting for new games. */
	void SetDayMinutes(int32 Minutes);
	/** The player's day length setting (48 if never set). */
	static int32 GetSavedDayMinutes();

	/** Writes the session so far as a replay file in Saved/Replays/ and returns its path, or an
	 *  empty string if it could not be written. `simrun --replay FILE` plays it in the cloud. */
	UFUNCTION(BlueprintCallable, Category = "Colony")
	FString SaveReplay();

	/** Writes the whole game to Saved/Saves/<Slot>.save (a half-written file never replaces a good
	 *  one). Returns the path, or an empty string if it could not be written. */
	UFUNCTION(BlueprintCallable, Category = "Colony")
	FString SaveGame(const FString& Slot);

	/** Replaces the running sim with the one in Saved/Saves/<Slot>.save. On any problem the running
	 *  game is left alone, the reason goes to the log and the screen, and this returns false. */
	UFUNCTION(BlueprintCallable, Category = "Colony")
	bool LoadGame(const FString& Slot);

	UFUNCTION(BlueprintCallable, Category = "Colony")
	FString QuickSave() { return SaveGame(TEXT("quicksave")); }

	UFUNCTION(BlueprintCallable, Category = "Colony")
	bool QuickLoad() { return LoadGame(TEXT("quicksave")); }

	/** Writes a folder in Saved/BugReports/ with the session as a replay (`simrun --replay`), a save
	 *  (`simrun --load`), the save as readable JSON and a note about the build. Returns the folder,
	 *  or an empty string on failure. */
	UFUNCTION(BlueprintCallable, Category = "Colony")
	FString WriteBugReport();

	/** Folder the saves go in. */
	static FString GetSaveDirectory();
	/** Whether the HUDs show their list of keys (UI.KeyHelp, F1); folded by default. */
	static bool IsKeyHelpShown();

	/** Test override: autosave every this many GAME seconds instead of by the real-time clock. 0 (the default) goes back
	 *  to the real-time autosave (SetAutosaveRealSeconds). */
	void SetAutosaveInterval(int64 GameSeconds);
	int64 GetAutosaveInterval() const { return AutosaveInterval; }
	/** Real seconds of unpaused play between autosaves: 900 (15 minutes) by default, 0 turns it off. */
	void SetAutosaveRealSeconds(double Seconds);
	double GetAutosaveRealSeconds() const { return AutosaveRealSeconds; }
	/** The protagonist's death screen holds saving: no autosave and no F5 while set, so "load last save" never finds the
	 *  dead state. Cleared when a game starts or loads. */
	void SetSavingBlocked(bool bBlocked) { bSavingBlocked = bBlocked; }
	bool IsSavingBlocked() const { return bSavingBlocked; }
	/** The newest checkpoint of this game (docs/design/saves.md "Checkpoints"): the slot of its save, or empty if there is none. */
	const FString& GetLastCheckpoint() const { return LastCheckpoint; }
	/** What a save is called where the player picks one: "Checkpoint: before the bronze door", or the slot's own name. */
	static FString GetSlotTitle(const FString& Slot);
	/** Smokes keep no checkpoints (a save takes a moment) unless one asks for them. */
	void SetCheckpointsInSmokes(bool bOn) { bCheckpointsInSmokes = bOn; }
	static constexpr int32 kCheckpointSlots = 5;
	/** The slot of the newest .save file in the saves folder (quicksave, autosave-N or a manual one), or empty if none. */
	static FString FindNewestSaveSlot();
	/** Number of autosave files in the rotation. */
	static constexpr int32 kAutosaveSlots = 5;
	/** Number of autosaves written since the sim started or loaded. */
	int32 GetAutosaveCount() const { return AutosaveCount; }

	/** Handles one of the keys above. Returns true if it was one. */
	bool HandleKey(const FKey& Key);

	/** Queues a command for the start of the next step. Returns its id (a CommandFailed event names it). */
	uint64 Submit(colony::Command Command);
	/** Every command handed in, before the sim has said whether it can be done (UWorldSoundsSubsystem: the tack, the chalk). */
	FSimCommandSignature OnCommandGiven;
	/** Before the first step (the new-game character screen): applies the submitted commands at once without
	 *  stepping (colony::Sim::applyPregameCommands) and refreshes the snapshot. False once the game has stepped. */
	bool ApplyPregameCommands();

	/** Sim events, one call each, straight after the step. Failed commands also show on screen. */
	FSimEventSignature OnSimEvent;

	/** The view crossed from one joined tile to the next, straight after the step that did it (the snapshots are the new map's). */
	FSimCrossedSignature OnCrossed;
	/** Anybody else who went over a line in that step, on any of the joined maps. */
	FSimPassedSignature OnPassed;
	/** While OnSimEvent runs: the event is of the map being drawn (the colony's own come too while another map is drawn, and
	 *  their thing numbers mean nothing there). */
	bool IsEventOfViewedMap() const { return bEventOfViewed; }

	/** Called before each sim step, so a listener can Submit a command that step will apply
	 *  (the protagonist sends its position this way, once per step). */
	FSimBeforeStepSignature OnBeforeStep;

	/** The sim of the map being drawn: the colony's, or another tile's map that colonists are on (docs/design/outland.md
	 *  step 3). Everything that draws or picks reads this one. */
	const colony::Sim* GetSim() const { return ViewedSim(); }
	/** The colony's own sim (it owns the other maps, caravans, saves and the clock). */
	const colony::Sim* GetColonySim() const { return Sim.get(); }
	/** The tile of the map being drawn, -1 for the colony's own. */
	int32 GetViewedTile() const { return ViewedTile; }
	/** Draws another tile's map (one that exists: colonists went there) or, with -1, the colony's. Bumps SimGeneration so
	 *  every drawing system rebuilds for it; orders sent with Submit go to that map. False if there is no such map. */
	bool ViewMap(int32 Tile);
	/** Follow the player's own colonist from map to map (on by default). */
	void SetFollowProtagonist(bool bFollow) { bFollowProtagonist = bFollow; }
	std::shared_ptr<const colony::DefDatabase> GetDefs() const { return Defs; }
	/** Number of defs loaded from the data folder; 0 when it was missing or broken. */
	int32 GetDefCount() const { return Defs ? static_cast<int32>(Defs->size()) : 0; }
	const FString& GetDataRoot() const { return DataRoot; }
	const FSimStartOptions& GetStartOptions() const { return StartOptions; }
	/** True while the running sim is only the title screen's backdrop (it was started with FSimStartOptions::bTitle). Not
	 *  the pending options: New colony sets them for the landing (bTitle off) while the title's sim still runs behind the
	 *  world map, which made the sound play the rainforest's cicadas there (sneed 2026-11-30). */
	bool IsTitleBackdrop() const { return bTitleRunning; }
	/** Sets the options the next start reads (the world map's Start here takes them) without starting a sim. */
	void SetStartOptions(const FSimStartOptions& Options) { StartOptions = Options; }

	/** The state after the newest step, and the one before it. Blend positions between them. */
	const colony::Snapshot& GetCurrentSnapshot() const { return Current; }
	const colony::Snapshot& GetPreviousSnapshot() const { return Previous; }
	/** How far the frame is into the next step, 0 to 1: 0 shows the previous snapshot, 1 the current. */
	float GetBlendAlpha() const { return BlendAlpha; }

	/** Where a thing is now, blended between the last two snapshots, in Unreal world units (cm).
	 *  False if it is not on the map. A pawn on stairs or a ladder rides up their slope (GetViewLocation). */
	bool GetBlendedLocation(colony::Entity Thing, FVector& OutLocation) const;

	/** Where a thing of one snapshot is drawn: on its level, or a climbing pawn on the slope of its stairs or ladder
	 *  (flat at both ends, rising over the building itself; docs/design/levels-draw.md). */
	FVector GetViewLocation(const colony::ThingView& View) const;

	/** Sim metres on a level (x, y) to Unreal centimetres, with Z up from the ground. */
	FVector SimToWorld(float X, float Y, int32 Level) const;

	/** Where sim cell (0, 0) sits in the world. Smoke tests move it away from the sample level. */
	void SetWorldOrigin(const FVector& NewOrigin) { HomeOrigin = NewOrigin; WorldOrigin = HomeOrigin + GetTileOffset(ViewedTile); }
	FVector GetWorldOrigin() const { return WorldOrigin; }
	/** Where the colony's own cell (0, 0) sits: the same as GetWorldOrigin except while a joined neighbour is drawn. */
	FVector GetHomeOrigin() const { return HomeOrigin; }
	/** One connected world is on for the running game. */
	bool IsJoined() const;
	/** Where a joined tile's cell (0, 0) lies from the colony's, in cm; zero for the colony's own and for a map that isn't joined
	 *  on (a ship's deck). */
	FVector GetTileOffset(int32 Tile) const;
	/** Whether the tile's map lies in the colony's land (the colony's own, -1, does). */
	bool IsJoinedTile(int32 Tile) const;
	/** The joined maps beside the drawn one whose people and animals can be seen from here (docs/design/joined-world.md "Who is over
	 *  the line"). The bridge keeps their two newest snapshots as well; FSimBeyondLook shows them. */
	TArray<int32> GetBeyondTiles() const;
	bool IsBeyondTile(int32 Tile) const;
	/** An FSimBeyondLook is open: everything asked of the bridge is another map's now. */
	bool IsLookingBeyond() const { return bLookingBeyond; }
	/** Whether something of the map the bridge shows is near enough to the camera to be drawn over the line. */
	bool IsInBeyondSight(const colony::ThingView& View) const;
	/** Shows another joined map as if it were the drawn one, until LookBack: use FSimBeyondLook (below). */
	bool LookBeyond(int32 Tile);
	void LookBack();
	/** The last crossing; a drawing system whose build carries FromGeneration drew FromTile. */
	const FSimCrossing& GetLastCrossing() const { return LastCrossing; }
	/** Runs on a worker thread for every joined tile made ahead, before it is let in (colony::Sim::setMadeAhead). Set again for each
	 *  new or loaded game by the bridge. */
	void SetMadeAhead(std::function<void(int, const colony::Sim&)> Hook);

	/** Counts up every time the sim is replaced (a new start or a load), so a system that mirrors the sim can tell. */
	int32 GetSimGeneration() const { return SimGeneration; }
	/** As GetSimGeneration, but the same on every tile of one connected world: for what belongs to the land or the game as a
	 *  whole (the horizon, the weather, the music) and not to one map. */
	int32 GetLandGeneration() const { return LandGeneration; }

	const FSimTimings& GetTimings() const { return Timings; }
	int64 GetEventCount() const { return EventCount; }

	/** Test input: "Move while attacking" as given (0 off, 1 slow, 2 free) instead of the player's own setting; -1 gives it back. */
	void ScriptSwingMove(int32 Mode) { ScriptedSwingMove = Mode; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	void RunSteps(int64 Steps);
	void MaybeAutosave();
	void ResetAfterSimChange();
	const colony::Sim* ViewedSim() const;
	colony::Sim* ViewedSimMutable();
	void FollowProtagonist();
	/** Sends a command that moves the main character, runs one step and has the view follow. Why it failed, or empty. */
	FString TravelNow(colony::Command Travel);
	/** The player's own colonist walked over the line in the step just run: the view goes along in the same frame. */
	bool FollowCrossing();
	void HandleEvents();
	/** The viewed map's state, with the colony's quests. */
	void WriteViewedSnapshot(colony::Snapshot& Out) const;
	/** Which maps are seen over the line now. */
	void ChooseBeyond();
	int32 ScriptedSwingMove = -1;
	void WriteBeyond(bool bSwap, bool bCurrent);
	void SwapLook();
	/** Tells of the pawns that went over a line in the step just run; `bFollowed`: the view went too, and OnCrossed told of those. */
	void TellPassings(bool bFollowed);
	void AdvanceTimingWindow(double DeltaTime);
	void ShowTimings() const;
	void DrawDebug() const;

	std::unique_ptr<colony::Sim> Sim;
	/** Sims that were replaced (a new game, a loaded save), kept for two frames more: the terrain, the buildings and others
	 *  hold a pointer to the sim they were built from until their own next tick, and may be asked before it. */
	struct FRetiredSim
	{
		std::unique_ptr<colony::Sim> Sim;
		uint64 Frame = 0;
	};
	std::vector<FRetiredSim> Retired;
	/** Call before Sim gets another one. */
	void RetireSim();
	std::shared_ptr<const colony::DefDatabase> Defs;
	FSimStartOptions StartOptions;
	bool bTitleRunning = false;  // the running sim was started as the title's backdrop
	FString DataRoot;
	TSharedPtr<FSimInputProcessor> InputProcessor;

	colony::Snapshot Previous;
	colony::Snapshot Current;
	struct FBeyondMap
	{
		int32 Tile = -1;
		bool bFresh = true;  // no snapshot written yet
		colony::Snapshot Previous;
		colony::Snapshot Current;
	};
	std::vector<FBeyondMap> Beyond;
	FVector BeyondEye = FVector::ZeroVector;
	bool bLookingBeyond = false;
	int32 LookIndex = -1;
	int32 LookedFromTile = -1;
	float BlendAlpha = 0.0f;
	/** The frame (GFrameCounter) AdvanceFrame last ran on. */
	uint64 AdvancedFrame = MAX_uint64;

	double StepAccumulator = 0.0;
	int32 Speed = 1;
	int32 SpeedBeforePause = 1;
	int32 MaxSpeed = 3;
	int64 LastLoggedHour = -1;
	int64 AutosaveInterval = 0;  // game seconds, tests only; 0: the real-time clock below
	int64 LastAutosaveBucket = 0;
	int32 AutosaveCount = 0;
	double AutosaveRealSeconds = 900.0;
	double AutosaveRealClock = 0.0;
	bool bSavingBlocked = false;
	bool bCheckpointsInSmokes = false;
	FString LastCheckpoint;
	void KeepCheckpoint(const FString& Text);
	static FString FindNewestCheckpoint(const FDateTime& NotAfter);
	int64 EventCount = 0;
	int32 SimGeneration = 0;
	int32 LandGeneration = 0;
	FVector HomeOrigin = FVector::ZeroVector;
	FSimCrossing LastCrossing;
	bool bEventOfViewed = true;
	std::function<void(int, const colony::Sim&)> MadeAhead;
	int32 ViewedTile = -1;
	bool bFollowProtagonist = true;
	FVector WorldOrigin = FVector::ZeroVector;

	// Timing window (about one second of real time).
	FSimTimings Timings;
	double WindowSeconds = 0.0;
	int64 WindowFrames = 0;
	int64 WindowSteps = 0;
	double WindowFrameMs = 0.0;
	double WindowMaxFrameMs = 0.0;
	double WindowSnapshotMs = 0.0;
	double WindowMaxStepMs = 0.0;
	double WindowStepMs = 0.0;
};

/** While it lives the bridge is another joined map's: its sim, its snapshots, its place in the world. So what draws one pawn of the
 *  drawn map draws one over the line with the same code. Game thread, one at a time, never kept over a frame. */
struct FSimBeyondLook
{
	FSimBeyondLook(USimSubsystem& InBridge, int32 Tile) : Bridge(InBridge), bOpen(InBridge.LookBeyond(Tile)) {}
	~FSimBeyondLook()
	{
		if (bOpen)
		{
			Bridge.LookBack();
		}
	}
	FSimBeyondLook(const FSimBeyondLook&) = delete;
	FSimBeyondLook& operator=(const FSimBeyondLook&) = delete;
	bool IsOpen() const { return bOpen; }

private:
	USimSubsystem& Bridge;
	bool bOpen = false;
};
