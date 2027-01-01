#include "SimSubsystem.h"

#include "AbilitySubsystem.h"
#include "FrameCost.h"
#include "OrdersSubsystem.h"

#include "ScreenNotices.h"

#include "Camera/PlayerCameraManager.h"
#include "DrawDebugHelpers.h"
#include "Engine/Console.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/App.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "DebugScenes.h"
#include "ImperialDeckSubsystem.h"
#include "KeyBindings.h"
#include "ProtagonistSubsystem.h"
#include "SlowTime.h"
#include "TitleStage.h"
#include "UiSounds.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Aircraft.h"
#include "ColonySim/Map.h"
#include "ColonySim/Roads.h"
#include "ColonySim/Things.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/OuterLand.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/Version.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

DEFINE_LOG_CATEGORY_STATIC(LogColonySim, Log, All);

namespace
{
	FAutoConsoleCommandWithWorldAndArgs GSimViewMapCommand(
		TEXT("Sim.ViewMap"), TEXT("Sim.ViewMap TILE: draw the map of that world tile (colonists went there); -1 the colony's own."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (USimSubsystem* Bridge = World ? World->GetSubsystem<USimSubsystem>() : nullptr; Bridge && Args.Num() > 0)
			{
				Bridge->SetFollowProtagonist(false);
				Bridge->ViewMap(FCString::Atoi(*Args[0]));
			}
		}));

	// Sim.GoTo TILE: the main character is on that world tile at once, -1 home (docs/design/dev-travel.md).
	FAutoConsoleCommandWithWorldAndArgs GSimGoToCommand(
		TEXT("Sim.GoTo"), TEXT("Sim.GoTo TILE: your main character is on that world tile at once; -1 brings it home (developer)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (USimSubsystem* Bridge = World ? World->GetSubsystem<USimSubsystem>() : nullptr; Bridge && Args.Num() > 0)
			{
				Bridge->DevTravel(FCString::Atoi(*Args[0]));
			}
		}));

	// Sim.FlyTo TILE: the machine a colonist rides on the viewed map flies to that world tile, nearby colonists aboard
	// (docs/design/outland.md step 3, part 2).
	FAutoConsoleCommandWithWorldAndArgs GSimFlyToCommand(
		TEXT("Sim.FlyTo"), TEXT("Sim.FlyTo TILE: the shuttle a colonist flies here takes off for that world tile, colonists within 8 m aboard."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			USimSubsystem* Bridge = World ? World->GetSubsystem<USimSubsystem>() : nullptr;
			const colony::Sim* Map = Bridge ? Bridge->GetSim() : nullptr;
			if (!Map || Args.Num() == 0)
			{
				return;
			}
			for (const colony::Aircraft& A : Map->aircraft().all())
			{
				if (A.rider != colony::kNoEntity)
				{
					colony::AircraftCommand Travel;
					Travel.action = colony::AircraftAction::Travel;
					Travel.id = A.id;
					Travel.tile = FCString::Atoi(*Args[0]);
					Bridge->Submit(Travel);
					return;
				}
			}
			UE_LOG(LogTemp, Warning, TEXT("Sim.FlyTo: nobody is flying a machine on this map"));
		}));

	// After a long hitch the sim catches up by at most this many steps, so one slow frame can't stall the next.
	constexpr double SimBridgeMaxCatchUpSteps = static_cast<double>(colony::kStepsPerRealSecondAt1x) * 3.0;
	// What the whole sim may cost in one frame at 3x (Stage 1 target).
	constexpr double SimBridgeFrameBudgetMs = 5.0;
	// Levels stack about 3 m apart.
	constexpr float SimBridgeLevelHeightM = 3.0f;
	// Keys for on-screen messages that are replaced every frame.
	constexpr uint64 SimBridgeMessageKey = 0x51317100;
	// People and animals on the next joined tile are drawn this near the camera.
	constexpr double SimBridgeBeyondM = 260.0;

	TAutoConsoleVariable<int32> GSimBridgeJoined(
		TEXT("World.Joined"), 0, TEXT("One connected world for games begun from now on: walk onto the next tile with no loading (docs/design/joined-world.md)."));
	TAutoConsoleVariable<int32> GSimBridgeSeeBeyond(
		TEXT("World.SeeBeyond"), 1, TEXT("1 draws the people, animals and vehicles on the joined tiles beside the one you are on."));
	TAutoConsoleVariable<int32> GSimBridgeShowTimings(
		TEXT("Sim.ShowTimings"), 0, TEXT("1 shows the sim's speed and cost on screen, 0 hides it (the default since L1)."), ECVF_Default);
	TAutoConsoleVariable<int32> GSimBridgeKeyHelp(
		TEXT("UI.KeyHelp"), 0, TEXT("1 shows the list of keys in the bottom right corner, 0 folds it to an \"F1  keys\" box (F1 switches)."), ECVF_Default);
	TAutoConsoleVariable<int32> GSimBridgeDebugDraw(
		TEXT("Sim.DebugDraw"), 0, TEXT("1 draws every thing in the snapshot as a coloured shape, at its blended position."), ECVF_Default);

	std::string SimBridgeUtf8(const FString& Text)
	{
		return std::string(TCHAR_TO_UTF8(*Text));
	}

	// Ground height in metres at a point: the sim's own curve (docs/design/smooth-ground.md), which the terrain mesh is drawn
	// from, so things stand on the mesh.
	float SimBridgeGroundHeight(const colony::Map& Map, float X, float Y)
	{
		// Off the map: the land past the edge (docs/design/outland.md), the same ground the horizon draws and the sim walks.
		if (Map.outerLand() && (X < 0.0f || Y < 0.0f || X >= static_cast<float>(Map.width()) || Y >= static_cast<float>(Map.height())))
		{
			return Map.heightAt(X, Y);
		}
		return Map.landHeight(X, Y);
	}

	// How far a finished pavement stands over the ground at a point (docs/design/roads.md), between the cell middles so a
	// walker steps up a kerb over half a metre rather than popping.
	float SimBridgeRoadRaise(const colony::Sim& Core, float X, float Y)
	{
		const colony::Roads& Roads = Core.roads();
		if (!Roads.any())
		{
			return 0.0f;
		}
		const float SX = X - 0.5f;
		const float SY = Y - 0.5f;
		const int32 X0 = FMath::FloorToInt32(SX);
		const int32 Y0 = FMath::FloorToInt32(SY);
		const float FX = SX - static_cast<float>(X0);
		const float FY = SY - static_cast<float>(Y0);
		const auto R = [&Roads](int32 CX, int32 CY) { return Roads.raiseAt(colony::CellPos{CX, CY, 0}); };
		const float R00 = R(X0, Y0);
		const float R10 = R(X0 + 1, Y0);
		const float R01 = R(X0, Y0 + 1);
		const float R11 = R(X0 + 1, Y0 + 1);
		if (R00 == 0.0f && R10 == 0.0f && R01 == 0.0f && R11 == 0.0f)
		{
			return 0.0f;
		}
		// Sharpened towards the nearer cell, so the step is over the kerb, not spread across two cells.
		const auto Sharp = [](float T) { return FMath::Clamp((T - 0.5f) * 2.0f + 0.5f, 0.0f, 1.0f); };
		return FMath::Lerp(FMath::Lerp(R00, R10, Sharp(FX)), FMath::Lerp(R01, R11, Sharp(FX)), Sharp(FY));
	}

	FString SimBridgeDefaultDataRoot()
	{
		FString Root;
		if (FParse::Value(FCommandLine::Get(), TEXT("SimData="), Root) && !Root.IsEmpty())
		{
			return FPaths::ConvertRelativePathToFull(Root);
		}
		FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../data"));
		FPaths::CollapseRelativeDirectories(Path);
		return Path;
	}

	// The title screen's backdrop map: off the sample level (like the playtest launchers' -SimOriginX=300000), small so
	// the game opens quickly.
	constexpr double SimBridgeTitleOriginX = 300000.0;
	constexpr int32 SimBridgeTitleMapSize = 256;

	FSimStartOptions SimBridgeOptionsFromCommandLine()
	{
		FSimStartOptions Options;
		const TCHAR* Line = FCommandLine::Get();
		int64 Seed = 0;
		if (FParse::Value(Line, TEXT("SimSeed="), Seed))
		{
			Options.Seed = static_cast<uint64>(Seed);
		}
		FParse::Value(Line, TEXT("SimMapSize="), Options.MapSize);
		FParse::Value(Line, TEXT("SimPawns="), Options.Pawns);
		FParse::Value(Line, TEXT("SimItems="), Options.Items);
		Options.bFlatMap = FParse::Param(Line, TEXT("SimFlat"));
		Options.bInsectLair = FParse::Param(Line, TEXT("SimLair"));
		FParse::Value(Line, TEXT("SimScenario="), Options.Scenario);
		FParse::Value(Line, TEXT("SimTown="), Options.Town);
		Options.WildAnimals = Options.bFlatMap ? 0 : 100;
		FParse::Value(Line, TEXT("SimWildAnimals="), Options.WildAnimals);
		Options.bWorld = FParse::Param(Line, TEXT("SimWorld"));
		Options.bJoined = FParse::Param(Line, TEXT("SimJoined"));
		int64 WorldSeed = 0;
		if (FParse::Value(Line, TEXT("SimWorldSeed="), WorldSeed))
		{
			Options.WorldSeed = static_cast<uint64>(WorldSeed);
		}
		FParse::Value(Line, TEXT("SimWorldTile="), Options.WorldStartTile);
		Options.DayMinutes = USimSubsystem::GetSavedDayMinutes();
		FParse::Value(Line, TEXT("SimDayMinutes="), Options.DayMinutes);
		return Options;
	}

	void SimBridgeScreenMessage(int32 Slot, float Seconds, const FColor& Color, const FString& Text)
	{
		// Drawn by the HUD above the bottom right corner, big enough to read (ScreenNotices), not Unreal's small debug text.
		ScreenNotices::Add(Text, Color, Seconds, static_cast<int32>(SimBridgeMessageKey + Slot));
	}

	USimSubsystem* SimBridgeForWorld(UWorld* World)
	{
		return World ? World->GetSubsystem<USimSubsystem>() : nullptr;
	}

	FAutoConsoleCommandWithWorldAndArgs GSimBridgeSpeedCommand(
		TEXT("Sim.Speed"), TEXT("Sim.Speed <0-3>: 0 pauses, 1 to 3 are the normal speeds."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (USimSubsystem* Bridge = SimBridgeForWorld(World); Bridge && Args.Num() == 1)
			{
				Bridge->SetSpeed(FCString::Atoi(*Args[0]));
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GSimBridgeSpawnCommand(
		TEXT("Sim.Spawn"), TEXT("Sim.Spawn <Def> <x> <y> [count]: dev command, spawns a thing at a cell of level 0."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			USimSubsystem* Bridge = SimBridgeForWorld(World);
			if (!Bridge || Args.Num() < 3)
			{
				UE_LOG(LogColonySim, Warning, TEXT("Usage: Sim.Spawn <Def> <x> <y> [count]"));
				return;
			}
			colony::SpawnThingCommand Command;
			Command.def = SimBridgeUtf8(Args[0]);
			Command.cell = colony::CellPos{FCString::Atoi(*Args[1]), FCString::Atoi(*Args[2]), 0};
			Command.count = Args.Num() > 3 ? FCString::Atoi(*Args[3]) : 1;
			Bridge->Submit(Command);
		}));

	// Slot names become file names: letters, digits, '-' and '_' only.
	constexpr const TCHAR* SimBridgeCheckpoint = TEXT("checkpoint-");

	FString SimBridgeCleanSlot(const FString& Slot)
	{
		FString Clean;
		for (const TCHAR Letter : Slot)
		{
			if (FChar::IsAlnum(Letter) || Letter == TEXT('-') || Letter == TEXT('_'))
			{
				Clean.AppendChar(Letter);
			}
		}
		return Clean;
	}

	FAutoConsoleCommandWithWorldAndArgs GSimBridgeSaveCommand(
		TEXT("Sim.Save"), TEXT("Sim.Save [slot]: saves the game to Saved/Saves/<slot>.save (default quicksave)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (USimSubsystem* Bridge = SimBridgeForWorld(World))
			{
				Bridge->SaveGame(Args.Num() > 0 ? Args[0] : TEXT("quicksave"));
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GSimBridgeLoadCommand(
		TEXT("Sim.Load"), TEXT("Sim.Load [slot]: loads Saved/Saves/<slot>.save (default quicksave)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (USimSubsystem* Bridge = SimBridgeForWorld(World))
			{
				Bridge->LoadGame(Args.Num() > 0 ? Args[0] : TEXT("quicksave"));
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GSimBridgeBugReportCommand(
		TEXT("Sim.BugReport"), TEXT("Writes a bug report folder (replay, save, readable dump) in Saved/BugReports/."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (USimSubsystem* Bridge = SimBridgeForWorld(World))
			{
				Bridge->WriteBugReport();
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GSimBridgeReplayCommand(
		TEXT("Sim.SaveReplay"), TEXT("Writes the session so far as a replay file in Saved/Replays/."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (USimSubsystem* Bridge = SimBridgeForWorld(World))
			{
				Bridge->SaveReplay();
			}
		}));
}

// Passes the speed and dev keys to the subsystem without needing a player controller, so they
// work in any level and in the smoke tests. Never swallows the key.
class FSimInputProcessor : public IInputProcessor
{
public:
	explicit FSimInputProcessor(USimSubsystem* InOwner) : Owner(InOwner) {}

	virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}

	virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& KeyEvent) override
	{
		if (KeyEvent.IsRepeat())
		{
			return false;
		}
		// Typing into the console (a "1" in a Sim.Spawn count) must not change the speed.
		if (GEngine && GEngine->GameViewport && GEngine->GameViewport->ViewportConsole && GEngine->GameViewport->ViewportConsole->ConsoleActive())
		{
			return false;
		}
		if (USimSubsystem* Bridge = Owner.Get())
		{
			Bridge->HandleKey(KeyEvent.GetKey());
		}
		return false;
	}

	virtual const TCHAR* GetDebugName() const override { return TEXT("SimInputProcessor"); }

private:
	TWeakObjectPtr<USimSubsystem> Owner;
};

void USimSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	// -SimOriginX=<cm> moves the colony's map off the sample level the default map is made from (the playtest
	// launcher, tools/play-rainforest.bat, uses 300000 like the smoke tests).
	FSimStartOptions Options = SimBridgeOptionsFromCommandLine();
	const TCHAR* Line = FCommandLine::Get();
	// A plain launch opens on the title screen (UColonyHudSubsystem): behind it, a wild rainforest tile in the morning
	// (the TitleBackdrop scenario), not the sample level the default map is made from. -SimNoTitleScene keeps the old
	// empty default sim.
	const bool bTitle = Options.Scenario.IsEmpty() && !FParse::Param(Line, TEXT("NoMenu")) && !FString(Line).Contains(TEXT("-SmokeTest="))
		&& !FParse::Param(Line, TEXT("SimNoTitleScene"));
	double OriginX = bTitle ? SimBridgeTitleOriginX : 0.0;
	if (FParse::Value(Line, TEXT("SimOriginX="), OriginX) || bTitle)
	{
		HomeOrigin = FVector(OriginX, 0.0, 0.0);
		WorldOrigin = HomeOrigin;
	}
	if (bTitle)
	{
		Options.Scenario = TEXT("TitleBackdrop");
		Options.bWorld = true;
		Options.MapSize = SimBridgeTitleMapSize;
		Options.Pawns = 0;
		Options.Items = 0;
		Options.bFlatMap = false;
		Options.WildAnimals = 100;
		Options.bTitle = true;
	}
	StartSim(Options);

	if (FSlateApplication::IsInitialized())
	{
		InputProcessor = MakeShared<FSimInputProcessor>(this);
		FSlateApplication::Get().RegisterInputPreProcessor(InputProcessor);
	}
}

void USimSubsystem::Deinitialize()
{
	if (InputProcessor.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(InputProcessor);
	}
	InputProcessor.Reset();
	Retired.clear();
	Sim.reset();
	Defs.reset();
	Super::Deinitialize();
}

bool USimSubsystem::StartSim(const FSimStartOptions& Options)
{
	StartOptions = Options;
	bTitleRunning = Options.bTitle;
	DataRoot = Options.DataRoot.IsEmpty() ? SimBridgeDefaultDataRoot() : Options.DataRoot;

	// A broken data folder is an error and the sim starts without defs; a missing one is a warning.
	bool bDefsOk = true;
	Defs.reset();
	if (IFileManager::Get().DirectoryExists(*(DataRoot / TEXT("defs"))))
	{
		auto Loaded = std::make_shared<colony::DefDatabase>();
		std::vector<std::string> Errors;
		if (colony::DefDatabase::loadDirectory(SimBridgeUtf8(DataRoot), *Loaded, Errors))
		{
			Defs = std::move(Loaded);
		}
		else
		{
			bDefsOk = false;
			for (const std::string& Error : Errors)
			{
				UE_LOG(LogColonySim, Error, TEXT("Defs: %s"), UTF8_TO_TCHAR(Error.c_str()));
			}
		}
	}
	else
	{
		UE_LOG(LogColonySim, Warning, TEXT("No defs folder in %s; the sim has no things"), *DataRoot);
	}

	colony::SimSettings Settings;
	Settings.seed = Options.Seed;
	Settings.mapSize = Options.MapSize;
	Settings.pawns = Options.Pawns;
	Settings.items = Options.Items;
	Settings.flatMap = Options.bFlatMap;
	Settings.volcano = Options.bVolcano;
	Settings.insectLair = Options.bInsectLair;
	Settings.scenario = SimBridgeUtf8(Options.Scenario);
	Settings.town = SimBridgeUtf8(Options.Town);
	Settings.wildAnimals = Options.WildAnimals;
	Settings.world.enabled = Options.bWorld;
	Settings.world.joined = Options.bWorld && !Options.bTitle && (Options.bJoined || GSimBridgeJoined.GetValueOnGameThread() != 0);
	Settings.world.seed = Options.WorldSeed;
	Settings.world.width = Options.WorldWidth;
	Settings.world.height = Options.WorldHeight;
	Settings.world.startTile = Options.WorldStartTile;
	Settings.world.generator = Options.WorldGenerator;
	Settings.dayMinutes = FMath::Clamp(Options.DayMinutes, colony::kBaseDayMinutes, colony::kMaxDayMinutes);
	// No hash of the whole game each game hour: it took one step of 35 ms or more for every map (docs/design/joined-world.md).
	// A saved replay still carries its final hash.
	Settings.checkpointEvery = 0;
	RetireSim();
	Sim = Defs ? std::make_unique<colony::Sim>(Settings, Defs) : std::make_unique<colony::Sim>(Settings);
	for (const std::string& Problem : Sim->setupErrors())
	{
		UE_LOG(LogColonySim, Warning, TEXT("Sim setup: %s"), UTF8_TO_TCHAR(Problem.c_str()));
	}

	ResetAfterSimChange();

	UE_LOG(LogColonySim, Log, TEXT("Colony sim started: seed %llu, %d m map, %d defs from %s"),
		static_cast<unsigned long long>(Settings.seed), Settings.mapSize, GetDefCount(), *DataRoot);
	return bDefsOk;
}

void USimSubsystem::RetireSim()
{
	if (Sim)
	{
		Retired.push_back(FRetiredSim{std::move(Sim), GFrameCounter});
	}
}

const colony::Sim* USimSubsystem::ViewedSim() const
{
	if (Sim && ViewedTile >= 0)
	{
		if (const colony::Sim* Other = Sim->otherMap(ViewedTile))
		{
			return Other;
		}
	}
	return Sim.get();
}

colony::Sim* USimSubsystem::ViewedSimMutable()
{
	return const_cast<colony::Sim*>(ViewedSim());
}

bool USimSubsystem::ViewMap(int32 Tile)
{
	if (!Sim || (Tile >= 0 && Sim->otherMap(Tile) == nullptr))
	{
		return false;
	}
	if (Tile == ViewedTile)
	{
		return true;
	}
	if (UImperialDeckSubsystem* const Deck = Tile >= 0 && GetWorld() ? GetWorld()->GetSubsystem<UImperialDeckSubsystem>() : nullptr)
	{
		Deck->RememberOutside(*Sim->otherMap(Tile));  // while what stands round the ship is still drawn
	}
	const bool bSameLand = IsJoined() && IsJoinedTile(ViewedTile) && IsJoinedTile(Tile);
	FSimCrossing Crossing;
	Crossing.FromTile = ViewedTile;
	Crossing.ToTile = Tile;
	Crossing.FromGeneration = SimGeneration;
	const FVector OldOrigin = WorldOrigin;
	ViewedTile = Tile;
	WorldOrigin = HomeOrigin + GetTileOffset(Tile);
	const FVector ShiftCm = OldOrigin - WorldOrigin;
	Crossing.ShiftM = FVector2D(ShiftCm.X, ShiftCm.Y) / 100.0;
	++SimGeneration;
	LandGeneration += bSameLand ? 0 : 1;
	if (bSameLand)
	{
		for (const colony::Event& Event : Sim->events())
		{
			if (Event.type == colony::EventType::TileCrossed && static_cast<int32>(Event.count) == Crossing.FromTile && static_cast<int32>(Event.amount) == Tile)
			{
				Crossing.Pawns.Emplace(Event.target, Event.thing);
			}
		}
	}
	// Where the ones who went over were last drawn, for the blend: they walk on instead of standing still for a step.
	TArray<colony::ThingView> Was;
	for (const TPair<colony::Entity, colony::Entity>& P : Crossing.Pawns)
	{
		const colony::ThingView* const Last = Current.find(P.Key) ? Current.find(P.Key) : Previous.find(P.Key);
		Was.Add(Last ? *Last : colony::ThingView());
	}
	// The two maps change places: what was drawn is seen over the line now, and the other way round.
	colony::Snapshot Seen;
	bool bSeen = false;
	if (bSameLand)
	{
		for (size_t I = 0; I < Beyond.size(); ++I)
		{
			if (Beyond[I].Tile == Tile)
			{
				bSeen = !Beyond[I].bFresh;
				std::swap(Seen, Beyond[I].Current);
				Beyond.erase(Beyond.begin() + static_cast<std::ptrdiff_t>(I));
				break;
			}
		}
		if (GSimBridgeSeeBeyond.GetValueOnGameThread() != 0)
		{
			FBeyondMap& Left = Beyond.emplace_back();
			Left.Tile = Crossing.FromTile;
			Left.bFresh = false;
			std::swap(Left.Previous, Previous);
			std::swap(Left.Current, Current);
		}
	}
	else
	{
		Beyond.clear();
	}
	WriteViewedSnapshot(Current);
	if (bSeen)
	{
		// Who was already seen over there walks on from where it was drawn.
		for (colony::ThingView& View : Current.things)
		{
			const colony::ThingView* const Last = View.category == colony::ThingCategory::Pawn ? Seen.find(View.id) : nullptr;
			if (Last && Last->level == View.level && FMath::Abs(View.x - Last->x) < 3.0f && FMath::Abs(View.y - Last->y) < 3.0f)
			{
				View.x = Last->x;
				View.y = Last->y;
			}
		}
	}
	for (int32 I = 0; I < Was.Num(); ++I)
	{
		for (colony::ThingView& View : Current.things)
		{
			const float X = Was[I].x + static_cast<float>(Crossing.ShiftM.X);
			const float Y = Was[I].y + static_cast<float>(Crossing.ShiftM.Y);
			if (View.id == Crossing.Pawns[I].Value && FMath::Abs(View.x - X) < 3.0f && FMath::Abs(View.y - Y) < 3.0f)
			{
				View.x = X;
				View.y = Y;
			}
		}
	}
	Previous = Current;
	LastCrossing = Crossing;
	BlendAlpha = 0.0f;
	UE_LOG(LogColonySim, Display, TEXT("Viewing %s"), Tile < 0 ? TEXT("the colony's map") : *FString::Printf(TEXT("the map of tile %d"), Tile));
	if (bSameLand)
	{
		OnCrossed.Broadcast(LastCrossing);
	}
	return true;
}

bool USimSubsystem::IsJoined() const
{
	return Sim && Sim->settings().world.joined && Sim->outerLand() != nullptr;
}

bool USimSubsystem::IsJoinedTile(int32 Tile) const
{
	if (!IsJoined())
	{
		return false;
	}
	const colony::Sim* const Other = Tile >= 0 ? Sim->otherMap(Tile) : nullptr;
	return Tile < 0 || (Other && Other->settings().world.joined);
}

FVector USimSubsystem::GetTileOffset(int32 Tile) const
{
	int X = 0;
	int Y = 0;
	int Size = 0;
	if (Tile < 0 || !IsJoinedTile(Tile) || !Sim->tilePlace(Tile, X, Y, Size))
	{
		return FVector::ZeroVector;
	}
	return FVector(X * 100.0, Y * 100.0, Sim->tileRise(Tile) * 100.0);
}

void USimSubsystem::ChooseBeyond()
{
	const APlayerController* const Player = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!Player || !Player->PlayerCameraManager || !IsJoined() || !IsJoinedTile(ViewedTile) || GSimBridgeSeeBeyond.GetValueOnGameThread() == 0)
	{
		Beyond.clear();
		return;
	}
	BeyondEye = Player->PlayerCameraManager->GetCameraLocation();
	std::vector<int32> Wanted;
	const auto Look = [&](int32 Tile, const colony::Sim& Map)
	{
		if (Tile == ViewedTile)
		{
			return;
		}
		const FVector Low = HomeOrigin + GetTileOffset(Tile);
		const double OutX = FMath::Max3(Low.X - BeyondEye.X, BeyondEye.X - (Low.X + Map.map().width() * 100.0), 0.0);
		const double OutY = FMath::Max3(Low.Y - BeyondEye.Y, BeyondEye.Y - (Low.Y + Map.map().height() * 100.0), 0.0);
		if (OutX * OutX + OutY * OutY < FMath::Square(SimBridgeBeyondM * 100.0))
		{
			Wanted.push_back(Tile);
		}
	};
	Look(-1, *Sim);
	for (const colony::OtherMap& Other : Sim->otherMaps())
	{
		if (Other.sim && IsJoinedTile(Other.tile))
		{
			Look(Other.tile, *Other.sim);
		}
	}
	std::erase_if(Beyond, [&Wanted](const FBeyondMap& One) { return std::find(Wanted.begin(), Wanted.end(), One.Tile) == Wanted.end(); });
	for (const int32 Tile : Wanted)
	{
		if (std::none_of(Beyond.begin(), Beyond.end(), [Tile](const FBeyondMap& One) { return One.Tile == Tile; }))
		{
			Beyond.emplace_back().Tile = Tile;
		}
	}
}

void USimSubsystem::WriteBeyond(bool bSwap, bool bCurrent)
{
	// A map can go in any step.
	std::erase_if(Beyond, [this](const FBeyondMap& One) { return !IsJoinedTile(One.Tile) || One.Tile == ViewedTile; });
	for (FBeyondMap& One : Beyond)
	{
		const colony::Sim& Map = One.Tile < 0 ? *Sim : *Sim->otherMap(One.Tile);
		if (bSwap)
		{
			std::swap(One.Previous, One.Current);
		}
		Map.writeSnapshot(bCurrent ? One.Current : One.Previous);
		if (One.bFresh)
		{
			(bCurrent ? One.Previous : One.Current) = bCurrent ? One.Current : One.Previous;
			One.bFresh = false;
		}
	}
}

TArray<int32> USimSubsystem::GetBeyondTiles() const
{
	TArray<int32> Tiles;
	for (const FBeyondMap& One : Beyond)
	{
		if (!One.bFresh && IsJoinedTile(One.Tile))
		{
			Tiles.Add(One.Tile);
		}
	}
	return Tiles;
}

bool USimSubsystem::IsBeyondTile(int32 Tile) const
{
	return IsJoinedTile(Tile) && std::any_of(Beyond.begin(), Beyond.end(), [Tile](const FBeyondMap& One) { return One.Tile == Tile; });
}

bool USimSubsystem::IsInBeyondSight(const colony::ThingView& View) const
{
	const FVector At = WorldOrigin + FVector(View.x * 100.0, View.y * 100.0, 0.0);
	return FVector::DistSquared2D(At, BeyondEye) < FMath::Square(SimBridgeBeyondM * 100.0);
}

void USimSubsystem::SwapLook()
{
	FBeyondMap& One = Beyond[static_cast<size_t>(LookIndex)];
	std::swap(One.Previous, Previous);
	std::swap(One.Current, Current);
}

bool USimSubsystem::LookBeyond(int32 Tile)
{
	if (!ensure(!bLookingBeyond) || !IsJoinedTile(Tile))
	{
		return false;
	}
	for (size_t I = 0; I < Beyond.size(); ++I)
	{
		if (Beyond[I].Tile == Tile && !Beyond[I].bFresh)
		{
			LookIndex = static_cast<int32>(I);
			LookedFromTile = ViewedTile;
			SwapLook();
			ViewedTile = Tile;
			WorldOrigin = HomeOrigin + GetTileOffset(Tile);
			bLookingBeyond = true;
			return true;
		}
	}
	return false;
}

void USimSubsystem::LookBack()
{
	SwapLook();
	ViewedTile = LookedFromTile;
	WorldOrigin = HomeOrigin + GetTileOffset(ViewedTile);
	bLookingBeyond = false;
}

void USimSubsystem::TellPassings(bool bFollowed)
{
	if (!IsJoined())
	{
		return;
	}
	for (const colony::Event& Event : Sim->events())
	{
		if (Event.type != colony::EventType::TileCrossed)
		{
			continue;
		}
		FSimPassing Passing;
		Passing.FromTile = static_cast<int32>(Event.count);
		Passing.ToTile = static_cast<int32>(Event.amount);
		Passing.Was = Event.target;
		Passing.Now = Event.thing;
		if (!bFollowed || Passing.FromTile != LastCrossing.FromTile || Passing.ToTile != LastCrossing.ToTile)
		{
			OnPassed.Broadcast(Passing);
		}
	}
}

void USimSubsystem::SetMadeAhead(std::function<void(int, const colony::Sim&)> Hook)
{
	MadeAhead = std::move(Hook);
	if (Sim)
	{
		Sim->setMadeAhead(MadeAhead);
	}
}

bool USimSubsystem::FollowCrossing()
{
	if (!bFollowProtagonist || !IsJoined())
	{
		return false;
	}
	for (const colony::Event& Event : Sim->events())
	{
		if (Event.type != colony::EventType::TileCrossed || static_cast<int32>(Event.count) != ViewedTile)
		{
			continue;
		}
		const int32 To = static_cast<int32>(Event.amount);
		const colony::Sim* const There = To < 0 ? Sim.get() : Sim->otherMap(To);
		const colony::Colonist* const Who = There ? There->colonistOf(Event.thing) : nullptr;
		// The one in the player's hand; with nobody in hand, the main character.
		if (Who && (There->controlledPawn() == Event.thing || (Who->protagonist && ViewedSim()->controlledPawn() == colony::kNoEntity)))
		{
			return ViewMap(To);
		}
	}
	return false;
}

void USimSubsystem::FollowProtagonist()
{
	if (!Sim || !bFollowProtagonist || (IsJoined() && ViewedSim()->controlledPawn() != colony::kNoEntity))
	{
		return;
	}
	// The player's own colonist: on the colony's map, or away on another tile's (its AwayPawn names the tile).
	const auto IsProtagonistOn = [](const colony::Sim& OnSim)
	{
		for (const auto [E, C] : OnSim.things().registry().view<const colony::Colonist>().each())
		{
			if (C.protagonist && OnSim.things().spawned(E))
			{
				return true;
			}
		}
		return false;
	};
	if (IsProtagonistOn(*ViewedSim()))
	{
		return;
	}
	if (ViewedTile >= 0 && IsProtagonistOn(*Sim))
	{
		ViewMap(-1);
		return;
	}
	for (const colony::OtherMap& Other : Sim->otherMaps())
	{
		if (Other.tile != ViewedTile && Other.sim && IsProtagonistOn(*Other.sim))
		{
			ViewMap(Other.tile);
			return;
		}
	}
}

void USimSubsystem::ResetAfterSimChange()
{
	++SimGeneration;
	++LandGeneration;
	ViewedTile = -1;
	WorldOrigin = HomeOrigin;
	LastCrossing = FSimCrossing();
	if (MadeAhead)
	{
		Sim->setMadeAhead(MadeAhead);
	}
	Sim->setSaveKeeper([this](const colony::Sim&, const std::string& Text) { KeepCheckpoint(UTF8_TO_TCHAR(Text.c_str())); });
	LastCheckpoint.Reset();
	// Both snapshots start as the current state, so nothing blends from an empty map.
	Sim->writeSnapshot(Current);
	Previous = Current;
	BlendAlpha = 0.0f;
	Beyond.clear();
	StepAccumulator = 0.0;
	LastLoggedHour = -1;
	EventCount = 0;
	AutosaveCount = 0;
	LastAutosaveBucket = AutosaveInterval > 0 ? Sim->time().seconds / AutosaveInterval : 0;
	AutosaveRealClock = 0.0;
	bSavingBlocked = false;
	Timings = FSimTimings();
	WindowSeconds = 0.0;
	WindowFrames = WindowSteps = 0;
	WindowFrameMs = WindowMaxFrameMs = WindowSnapshotMs = WindowMaxStepMs = WindowStepMs = 0.0;
}

void USimSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("sim");
	Super::Tick(DeltaTime);
	if (!Sim)
	{
		return;
	}

	AdvanceFrame(DeltaTime);

	if (GSimBridgeShowTimings.GetValueOnGameThread() != 0)
	{
		ShowTimings();
	}
	if (GSimBridgeDebugDraw.GetValueOnGameThread() != 0)
	{
		DrawDebug();
	}
}

void USimSubsystem::AdvanceFrame(float DeltaTime)
{
	if (!Sim || AdvancedFrame == GFrameCounter || bLookingBeyond)
	{
		return;
	}
	AdvancedFrame = GFrameCounter;
	DeltaTime = Rim3DSlowTime::PlayerSeconds(GetWorld(), DeltaTime);  // stopped time: the sim goes on for the one who stopped it
	std::erase_if(Retired, [](const FRetiredSim& Old) { return GFrameCounter >= Old.Frame + 2; });
	if (Speed > 0)
	{
		// The autosave clock is real time (not the sped-up or slowed sim): unpaused play of a normal game only.
		if (!bTitleRunning && !DebugScenes::IsDebugScene())
		{
			AutosaveRealClock += FMath::Min(static_cast<double>(FApp::GetDeltaTime()), 1.0);
		}
		StepAccumulator += static_cast<double>(DeltaTime) * colony::kStepsPerRealSecondAt1x * Speed;
		StepAccumulator = FMath::Min(StepAccumulator, SimBridgeMaxCatchUpSteps);
		const int64 Steps = static_cast<int64>(StepAccumulator);
		StepAccumulator -= static_cast<double>(Steps);
		RunSteps(Steps);
		// Fixed timestep as in Gaffer on Games: show the blend between the last two steps by how far
		// the leftover time is into the next one. The picture lags the sim by less than one step.
		BlendAlpha = static_cast<float>(StepAccumulator);
		AdvanceTimingWindow(DeltaTime);
	}
}

TStatId USimSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USimSubsystem, STATGROUP_Tickables);
}

void USimSubsystem::RunSteps(int64 Steps)
{
	if (!Sim || Steps <= 0)
	{
		return;
	}
	// The player's combat setting (Settings > Controls) goes to the sim as a command, so replays keep it; a loaded save
	// starts with the default and gets it again here.
	const bool bTurnLock = Rim3DKeys::IsRecoveryTurnLockEnabled();
	const colony::SwingMove SwingMove = static_cast<colony::SwingMove>(ScriptedSwingMove >= 0 ? ScriptedSwingMove : Rim3DKeys::GetSwingMove());
	const bool bParry = Rim3DKeys::IsParryEnabled();
	const float HitStop = Rim3DKeys::IsHitStopEnabled() ? Rim3DKeys::GetHitStopStrength() : 0.0f;
	const bool bLateJump = Rim3DKeys::IsLateJumpEnabled();
	if (Sim->combat().recoveryTurnLock() != bTurnLock || Sim->combat().swingMove() != SwingMove || Sim->combat().parryAllowed() != bParry ||
		Sim->combat().hitStop() != HitStop || Sim->parkour().lateJump() != bLateJump)
	{
		Sim->submit(colony::SetCombatOptionsCommand{bTurnLock, SwingMove, bParry, HitStop, bLateJump});
	}
	const double FrameStart = FPlatformTime::Seconds();
	ChooseBeyond();
	double StepMsTotal = 0.0;
	double SnapshotMs = 0.0;
	for (int64 Index = 0; Index < Steps; ++Index)
	{
		OnBeforeStep.Broadcast();
		const double StepStart = FPlatformTime::Seconds();
		{
			RIM_FRAME_PART("sim steps");
			Sim->step();
		}
		const double StepMs = (FPlatformTime::Seconds() - StepStart) * 1000.0;
		StepMsTotal += StepMs;
		WindowMaxStepMs = FMath::Max(WindowMaxStepMs, StepMs);
		// A map only developer travel made goes a while after it was left: if it is the one looked at, look home again.
		if (ViewedTile >= 0 && Sim->otherMap(ViewedTile) == nullptr)
		{
			ViewMap(-1);
		}

		TellPassings(FollowCrossing());
		HandleEvents();

		// Only the last two steps of a frame are ever shown, so only they are copied.
		if (Index >= Steps - 2)
		{
			RIM_FRAME_PART("sim snapshots");
			const double SnapshotStart = FPlatformTime::Seconds();
			if (Steps == 1)
			{
				Swap(Previous, Current);  // the old newest becomes the one before it
			}
			WriteViewedSnapshot(Index == Steps - 1 ? Current : Previous);
			WriteBeyond(Steps == 1, Index == Steps - 1);
			SnapshotMs += (FPlatformTime::Seconds() - SnapshotStart) * 1000.0;
		}
	}

	// Whoever went through a dimensional door is drawn from where they were seen from its other side, never gliding over the way between.
	for (const colony::PortalPass& Pass : Current.portalPasses)
	{
		const colony::ThingView* const Seen = Pass.step > Previous.steps ? Previous.find(Pass.what) : nullptr;
		const colony::ThingView* const Now = Seen ? Current.find(Pass.what) : nullptr;
		if (Now)
		{
			colony::ThingView& Was = Previous.things[static_cast<size_t>(Seen - Previous.things.data())];
			Was.x += Pass.dx;
			Was.y += Pass.dy;
			Was.z += Pass.dz;
			Was.level = Now->level;
		}
	}

	FollowProtagonist();
	const double FrameMs = (FPlatformTime::Seconds() - FrameStart) * 1000.0;
	WindowSteps += Steps;
	WindowStepMs += StepMsTotal;
	WindowSnapshotMs += SnapshotMs;
	WindowFrameMs += FrameMs;
	WindowMaxFrameMs = FMath::Max(WindowMaxFrameMs, FrameMs);

	const int64 Hour = Sim->time().seconds / colony::kSecondsPerHour;
	if (Hour != LastLoggedHour)
	{
		LastLoggedHour = Hour;
		UE_LOG(LogColonySim, Log, TEXT("Day %lld, %02d:00"), static_cast<long long>(Sim->time().day()), Sim->time().hourOfDay());
	}
	MaybeAutosave();
}

void USimSubsystem::WriteViewedSnapshot(colony::Snapshot& Out) const
{
	ViewedSim()->writeSnapshot(Out);
	if (ViewedSim() != Sim.get())
	{
		Sim->writeQuests(Out);  // the quests and the story are the colony's, wherever you are
		Sim->writeStarship(Out.starship);
	}
}

void USimSubsystem::HandleEvents()
{
	RIM_FRAME_PART("sim events");
	// The colony's events, then the viewed map's own when it is another (its sounds, failures and deaths).
	std::vector<const colony::Event*> All;
	for (const colony::Event& Event : Sim->events())
	{
		All.push_back(&Event);
	}
	if (ViewedSim() != Sim.get())
	{
		const colony::DefId Record = Defs ? Defs->idOf("Things", "SiteRecord") : colony::DefId{};
		for (const colony::Event& Event : ViewedSim()->events())
		{
			// What happens at a place to explore comes with the colony's events too (Sites.h): once is enough.
			const bool bTold = Event.type == colony::EventType::SiteEntered || Event.type == colony::EventType::SiteClueRead ||
				Event.type == colony::EventType::SiteItemTaken || Event.type == colony::EventType::SiteThingUsed || Event.type == colony::EventType::SiteGateOpened || Event.type == colony::EventType::SiteCleared || Event.type == colony::EventType::SiteClaimed ||
				(Event.type == colony::EventType::Letter && Record.valid() && Event.def == Record);
			if (!bTold)
			{
				All.push_back(&Event);
			}
		}
	}
	const int64 OfColony = static_cast<int64>(Sim->events().size());
	const bool bAway = ViewedSim() != Sim.get();
	int64 At = 0;
	for (const colony::Event* EventPtr : All)
	{
		bEventOfViewed = !bAway || At >= OfColony;
		++At;
		const colony::Event& Event = *EventPtr;
		++EventCount;
		if (Event.type == colony::EventType::CommandFailed)
		{
			UE_LOG(LogColonySim, Warning, TEXT("Command %llu failed: %s"), static_cast<unsigned long long>(Event.command), UTF8_TO_TCHAR(Event.message.c_str()));
			// The reason, in plain words, above the bottom right of the screen (sneed 2026-12-03: errors big, by the menus).
			FString Why = UTF8_TO_TCHAR(Event.message.c_str());
			if (!Why.IsEmpty())
			{
				Why[0] = FChar::ToUpper(Why[0]);
			}
			// A growing zone dragged over ground already zoned, built on or not soil just leaves those cells out: no big red
			// error for it (sneed 2026-12-07).
			if (!USimSubsystem::IsQuietFailure(Event.message))
			{
				ScreenNotices::Add(Why, FColor(255, 89, 77), 6.0f);
			}
		}
		OnSimEvent.Broadcast(Event);
	}
	bEventOfViewed = true;
}

void USimSubsystem::AdvanceTimingWindow(double DeltaTime)
{
	++WindowFrames;
	WindowSeconds += DeltaTime;
	if (WindowSeconds < 1.0)
	{
		return;
	}
	const double Frames = static_cast<double>(WindowFrames);
	Timings.StepsPerFrame = static_cast<double>(WindowSteps) / Frames;
	Timings.AvgFrameMs = WindowFrameMs / Frames;
	Timings.MaxFrameMs = WindowMaxFrameMs;
	Timings.AvgStepMs = WindowSteps > 0 ? WindowStepMs / static_cast<double>(WindowSteps) : 0.0;
	Timings.MaxStepMs = WindowMaxStepMs;
	Timings.AvgSnapshotMs = WindowSnapshotMs / Frames;
	WindowSeconds = 0.0;
	WindowFrames = WindowSteps = 0;
	WindowFrameMs = WindowMaxFrameMs = WindowSnapshotMs = WindowMaxStepMs = WindowStepMs = 0.0;
}

void USimSubsystem::ShowTimings() const
{
	if (!Sim)
	{
		return;
	}
	const colony::GameTime& Time = Sim->time();
	const FString SpeedText = Speed > 0 ? FString::Printf(TEXT("%dx"), Speed) : FString(TEXT("PAUSED"));
	// Unreal lists messages with the highest key on top, so the first line gets the highest slot.
	SimBridgeScreenMessage(2, 0.25f, FColor::Cyan,
		FString::Printf(TEXT("Sim: day %lld %02d:%02d   %s   %d things on the map   %lld events"),
			static_cast<long long>(Time.day() + 1), Time.hourOfDay(), static_cast<int32>((Time.seconds % colony::kSecondsPerHour) / colony::kSecondsPerMinute),
			*SpeedText, static_cast<int32>(Current.things.size()), static_cast<long long>(EventCount)));
	const bool bOverBudget = Timings.AvgFrameMs > SimBridgeFrameBudgetMs;
	SimBridgeScreenMessage(1, 0.25f, bOverBudget ? FColor::Red : FColor::Cyan,
		FString::Printf(TEXT("Sim cost per frame: avg %.2f ms, max %.2f ms (budget %.0f ms), %.1f steps per frame"),
			Timings.AvgFrameMs, Timings.MaxFrameMs, SimBridgeFrameBudgetMs, Timings.StepsPerFrame));
	SimBridgeScreenMessage(0, 0.25f, FColor::Cyan,
		FString::Printf(TEXT("Per step: avg %.3f ms, max %.3f ms; snapshots %.3f ms per frame"),
			Timings.AvgStepMs, Timings.MaxStepMs, Timings.AvgSnapshotMs));
}

void USimSubsystem::DrawDebug() const
{
	UWorld* World = GetWorld();
	if (!Sim || !World)
	{
		return;
	}
	for (const colony::ThingView& View : Current.things)
	{
		FVector Location;
		if (!GetBlendedLocation(View.id, Location))
		{
			continue;
		}
		switch (View.category)
		{
			case colony::ThingCategory::Pawn:
				DrawDebugCapsule(World, Location + FVector(0.0, 0.0, 90.0), 90.0f, 30.0f, FQuat::Identity, FColor::Green);
				break;
			case colony::ThingCategory::Item:
				DrawDebugBox(World, Location + FVector(0.0, 0.0, 15.0), FVector(20.0, 20.0, 15.0), FColor::Yellow);
				break;
			case colony::ThingCategory::Building:
				DrawDebugBox(World, Location + FVector(0.0, 0.0, 150.0), FVector(View.sizeX * 50.0, View.sizeY * 50.0, 150.0), FColor(150, 150, 160));
				break;
		}
	}
}

void USimSubsystem::SetMaxSpeed(int32 NewMax)
{
	MaxSpeed = FMath::Clamp(NewMax, 1, 3);
	SpeedBeforePause = FMath::Min(SpeedBeforePause, MaxSpeed);
	if (Speed > MaxSpeed)
	{
		SetSpeed(MaxSpeed);
	}
}

void USimSubsystem::SetSpeed(int32 NewSpeed)
{
	Speed = FMath::Clamp(NewSpeed, 0, MaxSpeed);
	if (Speed > 0)
	{
		SpeedBeforePause = Speed;
	}
	else
	{
		BlendAlpha = 1.0f;  // paused: show the newest state exactly
	}
}

void USimSubsystem::TogglePause()
{
	SetSpeed(Speed > 0 ? 0 : SpeedBeforePause);
}

void USimSubsystem::StepOnce()
{
	if (Sim)
	{
		RunSteps(1);
		BlendAlpha = 1.0f;
	}
}

FString USimSubsystem::DevEvent(colony::DevEventCommand Command, bool bOnColony)
{
	if (!Sim || Sim->time().steps == 0)
	{
		return TEXT("There is no game running.");
	}
	const bool bHere = bOnColony || ViewedTile < 0 || ViewedSim() == Sim.get();
	const uint64 Id = bHere ? Sim->submit(std::move(Command)) : Sim->submit(colony::MapCommand{ViewedTile, colony::commandToText(Command)});
	for (int32 Step = 0; Step < (bHere ? 1 : 2); ++Step)  // another map takes its orders a step later
	{
		StepOnce();
		const colony::Sim* There = bHere ? Sim.get() : ViewedSim();
		for (const colony::Event& Event : There->events())
		{
			if (Event.type == colony::EventType::CommandFailed && (!bHere || Event.command == Id))
			{
				const FString Why = UTF8_TO_TCHAR(Event.message.c_str());
				return Why.IsEmpty() ? FString(TEXT("That didn't work.")) : Why.Left(1).ToUpper() + Why.Mid(1) + TEXT(".");
			}
		}
	}
	return FString();
}

FString USimSubsystem::DevTravel(int32 Tile)
{
	if (!Sim || !Sim->world() || Sim->time().steps == 0)
	{
		return TEXT("There is no game with a world map running.");
	}
	colony::GodModeCommand Travel;
	Travel.action = colony::GodModeAction::Travel;
	Travel.recipe = std::to_string(Tile < 0 ? Sim->world()->startTile() : Tile);
	return TravelNow(std::move(Travel));
}

FString USimSubsystem::FastTravel(uint32 Point)
{
	return Sim ? TravelNow(colony::TravelToPointCommand{Point}) : FString(TEXT("There is no game running."));
}

FString USimSubsystem::TravelNow(colony::Command Travel)
{
	const uint64 Id = Submit(std::move(Travel));
	SetFollowProtagonist(true);  // the view goes along, whatever was looked at before
	StepOnce();                  // at once, paused or not
	for (const colony::Event& Event : Sim->events())
	{
		if (Event.type == colony::EventType::CommandFailed && Event.command == Id)
		{
			FString Why = UTF8_TO_TCHAR(Event.message.c_str());
			return Why.IsEmpty() ? FString(TEXT("That didn't work.")) : Why.Left(1).ToUpper() + Why.Mid(1) + TEXT(".");
		}
	}
	return FString();
}

int64 USimSubsystem::GetGameSeconds() const
{
	return Sim ? Sim->time().seconds : 0;
}

int64 USimSubsystem::GetSteps() const
{
	return Sim ? Sim->time().steps : 0;
}

int32 USimSubsystem::GetDayMinutes() const
{
	return Sim ? Sim->dayMinutes() : colony::kBaseDayMinutes;
}

namespace
{
	const TCHAR* const SimBridgeGameSection = TEXT("Rim3D.Game");
}

int32 USimSubsystem::GetSavedDayMinutes()
{
	int32 Minutes = colony::kBaseDayMinutes;
	if (GConfig)
	{
		GConfig->GetInt(SimBridgeGameSection, TEXT("DayMinutes"), Minutes, GGameUserSettingsIni);
	}
	return FMath::Clamp(Minutes, colony::kBaseDayMinutes, colony::kMaxDayMinutes);
}

void USimSubsystem::SetDayMinutes(int32 Minutes)
{
	Minutes = FMath::Clamp(Minutes, colony::kBaseDayMinutes, colony::kMaxDayMinutes);
	StartOptions.DayMinutes = Minutes;  // a restart (world screen) keeps it
	if (Sim && Sim->dayMinutes() != Minutes)
	{
		Submit(colony::SetDayLengthCommand{Minutes});
	}
	if (GConfig)
	{
		GConfig->SetInt(SimBridgeGameSection, TEXT("DayMinutes"), Minutes, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}

FString USimSubsystem::SaveReplay()
{
	if (!Sim)
	{
		return FString();
	}
	const colony::Replay Replay = colony::recordReplay(*Sim);
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Replays"));
	IFileManager::Get().MakeDirectory(*Directory, true);
	const FString Path = Directory / FString::Printf(TEXT("replay-%s-day%lld.json"), *FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S")), static_cast<long long>(Sim->time().day() + 1));
	std::string Error;
	if (!colony::saveReplayFile(SimBridgeUtf8(Path), Replay, Error))
	{
		UE_LOG(LogColonySim, Error, TEXT("Could not save the replay: %s"), UTF8_TO_TCHAR(Error.c_str()));
		SimBridgeScreenMessage(10, 6.0f, FColor::Red, TEXT("Replay not saved, see the log"));
		return FString();
	}
	UE_LOG(LogColonySim, Display, TEXT("Replay saved: %s (%d commands, step %lld)"), *Path, static_cast<int32>(Replay.commands.size()), static_cast<long long>(Replay.endStep));
	SimBridgeScreenMessage(10, 6.0f, FColor::Green, FString::Printf(TEXT("Replay saved: %s"), *Path));
	return Path;
}

FString USimSubsystem::GetSaveDirectory()
{
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Saves"));
}

FString USimSubsystem::SaveGame(const FString& Slot)
{
	const FString Clean = SimBridgeCleanSlot(Slot);
	if (!Sim || Clean.IsEmpty())
	{
		return FString();
	}
	const FString Directory = GetSaveDirectory();
	IFileManager::Get().MakeDirectory(*Directory, true);
	const FString Path = Directory / (Clean + TEXT(".save"));
	// Write beside the old file and swap, so a crash or full disk never leaves half a save.
	const FString TempPath = Path + TEXT(".tmp");
	const bool bCheckpoint = Clean.StartsWith(SimBridgeCheckpoint);
	if (!bCheckpoint && !Clean.StartsWith(TEXT("autosave")))
	{
		UiSounds::Say(TEXT("Ui_Save"));
	}
	const double Start = FPlatformTime::Seconds();
	const std::vector<uint8_t> Bytes = colony::saveSim(*Sim);
	std::string Error;
	if (!colony::writeSaveFile(SimBridgeUtf8(TempPath), Bytes, Error) || !IFileManager::Get().Move(*Path, *TempPath, true))
	{
		IFileManager::Get().Delete(*TempPath);
		UE_LOG(LogColonySim, Error, TEXT("Could not save %s: %s"), *Path, UTF8_TO_TCHAR(Error.c_str()));
		SimBridgeScreenMessage(11, 6.0f, FColor::Red, FString::Printf(TEXT("Save failed (%s), see the log"), *Clean));
		return FString();
	}
	UE_LOG(LogColonySim, Display, TEXT("Saved %s (%d KB, %.1f ms, day %lld)"), *Path, static_cast<int32>(Bytes.size() / 1024),
		(FPlatformTime::Seconds() - Start) * 1000.0, static_cast<long long>(Sim->time().day() + 1));
	SimBridgeScreenMessage(11, 3.0f, FColor::Green, bCheckpoint ? GetSlotTitle(Clean) : FString::Printf(TEXT("Saved: %s"), *Clean));
	TitleStage::RememberCharacter(*Sim);  // the title screen shows this game's character
	return Path;
}

bool USimSubsystem::LoadGame(const FString& Slot)
{
	const FString Clean = SimBridgeCleanSlot(Slot);
	const FString Path = GetSaveDirectory() / (Clean + TEXT(".save"));
	const auto Refuse = [&](const FString& Why)
	{
		UE_LOG(LogColonySim, Warning, TEXT("Could not load %s: %s"), *Path, *Why);
		SimBridgeScreenMessage(11, 6.0f, FColor::Red, FString::Printf(TEXT("Load failed (%s): %s"), *Clean, *Why));
		return false;
	};
	if (Clean.IsEmpty() || !IFileManager::Get().FileExists(*Path))
	{
		return Refuse(TEXT("there is no such save"));
	}
	if (!Defs)
	{
		return Refuse(TEXT("the game has no defs loaded"));
	}
	std::vector<uint8_t> Bytes;
	std::string Error;
	if (!colony::readSaveFile(SimBridgeUtf8(Path), Bytes, Error))
	{
		return Refuse(UTF8_TO_TCHAR(Error.c_str()));
	}
	colony::SaveLoadResult Result = colony::loadSim(Bytes, Defs);
	if (!Result.sim)
	{
		return Refuse(UTF8_TO_TCHAR(Result.error.c_str()));
	}
	for (const std::string& Warning : Result.warnings)
	{
		UE_LOG(LogColonySim, Warning, TEXT("Load %s: %s"), *Clean, UTF8_TO_TCHAR(Warning.c_str()));
	}

	// The old sim goes only after the new one exists. The new one lives at another address, which
	// is how the pawn actors notice the sim changed and rebuild themselves from the snapshot.
	RetireSim();
	Sim = std::move(Result.sim);
	const colony::SimSettings& Settings = Sim->settings();
	StartOptions.Seed = Settings.seed;
	StartOptions.MapSize = Settings.mapSize;
	StartOptions.Pawns = Settings.pawns;
	StartOptions.Items = Settings.items;
	StartOptions.bFlatMap = Settings.flatMap;
	StartOptions.bVolcano = Settings.volcano;
	StartOptions.bInsectLair = Settings.insectLair;
	StartOptions.bWorld = Settings.world.enabled;
	StartOptions.bJoined = Settings.world.joined;
	StartOptions.WorldSeed = Settings.world.seed;
	StartOptions.WorldWidth = Settings.world.width;
	StartOptions.WorldHeight = Settings.world.height;
	StartOptions.WorldStartTile = Settings.world.startTile;
	StartOptions.WorldGenerator = Settings.world.generator;
	StartOptions.DayMinutes = Sim->dayMinutes();  // the save's day length
	StartOptions.Scenario = UTF8_TO_TCHAR(Settings.scenario.c_str());
	StartOptions.bTitle = false;  // a loaded game is a game, not the title's backdrop
	bTitleRunning = false;
	ResetAfterSimChange();
	LastCheckpoint = Clean.StartsWith(SimBridgeCheckpoint) ? Clean : FindNewestCheckpoint(IFileManager::Get().GetTimeStamp(*Path));
	UE_LOG(LogColonySim, Display, TEXT("Loaded %s: day %lld, %d things"), *Path, static_cast<long long>(Sim->time().day() + 1), static_cast<int32>(Current.things.size()));
	SimBridgeScreenMessage(11, 3.0f, FColor::Green, FString::Printf(TEXT("Loaded: %s"), *GetSlotTitle(Clean)));
	TitleStage::RememberCharacter(*Sim);
	return true;
}

void USimSubsystem::SetAutosaveInterval(int64 GameSeconds)
{
	AutosaveInterval = FMath::Max<int64>(GameSeconds, 0);
	LastAutosaveBucket = (Sim && AutosaveInterval > 0) ? Sim->time().seconds / AutosaveInterval : 0;
}

void USimSubsystem::SetAutosaveRealSeconds(double Seconds)
{
	AutosaveRealSeconds = FMath::Max(Seconds, 0.0);
	AutosaveRealClock = 0.0;
}

FString USimSubsystem::GetSlotTitle(const FString& Slot)
{
	if (!Slot.StartsWith(SimBridgeCheckpoint))
	{
		return Slot;
	}
	return TEXT("Checkpoint: ") + Slot.Mid(FCString::Strlen(SimBridgeCheckpoint) + 2).Replace(TEXT("-"), TEXT(" "));  // (after its number and a dash)
}

// The sim asks for it, between two steps, just before something that can't be taken back. The file's name says what that is, so
// every list of saves does too. A few files in turn, the oldest goes.
void USimSubsystem::KeepCheckpoint(const FString& Text)
{
	static const bool bSmoke = FString(FCommandLine::Get()).Contains(TEXT("-SmokeTest="));
	if (!Sim || bSavingBlocked || bTitleRunning || DebugScenes::IsDebugScene() || (bSmoke && !bCheckpointsInSmokes) || Sim->timeStop().life > 0)
	{
		return;
	}
	FString Name;
	for (const TCHAR Letter : Text.Left(70))
	{
		if (FChar::IsAlnum(Letter))
		{
			Name.AppendChar(Letter);
		}
		else if (Letter != TEXT('\'') && Letter != TEXT('"') && !Name.IsEmpty() && !Name.EndsWith(TEXT("-")))
		{
			Name.AppendChar(TEXT('-'));
		}
	}
	Name.RemoveFromEnd(TEXT("-"));
	int32 Number = 1;
	FString Old;
	FDateTime OldestTime = FDateTime::MaxValue();
	for (int32 Index = 1; Index <= kCheckpointSlots; ++Index)
	{
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(GetSaveDirectory() / FString::Printf(TEXT("%s%d-*.save"), SimBridgeCheckpoint, Index)), true, false);
		const FString Path = Files.IsEmpty() ? FString() : GetSaveDirectory() / Files[0];
		const FDateTime Time = Path.IsEmpty() ? FDateTime::MinValue() : IFileManager::Get().GetTimeStamp(*Path);
		if (Time < OldestTime)
		{
			OldestTime = Time;
			Number = Index;
			Old = Path;
		}
	}
	const FString Path = SaveGame(FString::Printf(TEXT("%s%d-%s"), SimBridgeCheckpoint, Number, *Name));
	if (Path.IsEmpty())
	{
		return;
	}
	LastCheckpoint = FPaths::GetBaseFilename(Path);
	if (!Old.IsEmpty() && FPaths::GetBaseFilename(Old) != LastCheckpoint)
	{
		IFileManager::Get().Delete(*Old);
	}
}

FString USimSubsystem::FindNewestCheckpoint(const FDateTime& NotAfter)
{
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(GetSaveDirectory() / FString::Printf(TEXT("%s*.save"), SimBridgeCheckpoint)), true, false);
	FString Newest;
	FDateTime NewestTime = FDateTime::MinValue();
	for (const FString& File : Files)
	{
		const FDateTime Time = IFileManager::Get().GetTimeStamp(*(GetSaveDirectory() / File));
		if (Time <= NotAfter && Time > NewestTime)
		{
			NewestTime = Time;
			Newest = FPaths::GetBaseFilename(File);
		}
	}
	return Newest;
}

FString USimSubsystem::FindNewestSaveSlot()
{
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(GetSaveDirectory() / TEXT("*.save")), true, false);
	FString Newest;
	FDateTime NewestTime = FDateTime::MinValue();
	for (const FString& File : Files)
	{
		const FDateTime Time = IFileManager::Get().GetTimeStamp(*(GetSaveDirectory() / File));
		if (Newest.IsEmpty() || Time > NewestTime)
		{
			NewestTime = Time;
			Newest = FPaths::GetBaseFilename(File);
		}
	}
	return Newest;
}

void USimSubsystem::MaybeAutosave()
{
	if (!Sim || bSavingBlocked || Sim->timeStop().life > 0)
	{
		return;  // (what is under way in stopped time isn't in a save: it waits the few seconds)
	}
	if (AutosaveInterval > 0)
	{
		// Test override: by game seconds.
		const int64 Bucket = Sim->time().seconds / AutosaveInterval;
		if (Bucket == LastAutosaveBucket)
		{
			return;
		}
		LastAutosaveBucket = Bucket;
	}
	else if (AutosaveRealSeconds <= 0.0 || AutosaveRealClock < AutosaveRealSeconds)
	{
		return;
	}
	AutosaveRealClock = 0.0;
	// Five files in turn: the one never written, else the oldest, so a bad autosave never costs the four before it
	// (and a game loaded from autosave-3 does not start over at autosave-1).
	int32 Slot = 1;
	FDateTime OldestTime = FDateTime::MaxValue();
	for (int32 Index = 1; Index <= kAutosaveSlots; ++Index)
	{
		const FString Path = GetSaveDirectory() / FString::Printf(TEXT("autosave-%d.save"), Index);
		if (!IFileManager::Get().FileExists(*Path))
		{
			Slot = Index;
			break;
		}
		const FDateTime Time = IFileManager::Get().GetTimeStamp(*Path);
		if (Time < OldestTime)
		{
			OldestTime = Time;
			Slot = Index;
		}
	}
	if (!SaveGame(FString::Printf(TEXT("autosave-%d"), Slot)).IsEmpty())
	{
		++AutosaveCount;
	}
}

FString USimSubsystem::WriteBugReport()
{
	if (!Sim)
	{
		return FString();
	}
	const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("BugReports")
		/ FString::Printf(TEXT("%s-day%lld"), *FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S")), static_cast<long long>(Sim->time().day() + 1)));
	IFileManager::Get().MakeDirectory(*Folder, true);

	std::string Error;
	const colony::Replay Replay = colony::recordReplay(*Sim);
	bool bOk = colony::saveReplayFile(SimBridgeUtf8(Folder / TEXT("replay.json")), Replay, Error);
	bOk = bOk && colony::writeSaveFile(SimBridgeUtf8(Folder / TEXT("state.save")), colony::saveSim(*Sim), Error);
	bOk = bOk && FFileHelper::SaveStringToFile(UTF8_TO_TCHAR(colony::saveToJson(*Sim).c_str()), *(Folder / TEXT("state.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	if (!bOk)
	{
		UE_LOG(LogColonySim, Error, TEXT("Could not write the bug report in %s: %s"), *Folder, UTF8_TO_TCHAR(Error.c_str()));
		SimBridgeScreenMessage(12, 6.0f, FColor::Red, TEXT("Bug report not written, see the log"));
		return FString();
	}

	const FString Note = FString::Printf(TEXT("Rim3D bug report\nWritten: %s\nSim version: %s\nSeed: %llu, map %d m, scenario '%s'\nGame second: %lld (day %lld)\nState hash: %llu\nCommands so far: %d\n\n")
		TEXT("Run it in the cloud:  simrun --replay replay.json\nOr continue from the save:  simrun --load state.save --days 1\nstate.json is the same save in readable form; unreal.log is the game's log if it could be copied.\n"),
		*FDateTime::Now().ToString(), UTF8_TO_TCHAR(colony::kSimVersion), static_cast<unsigned long long>(Sim->seed()), Sim->settings().mapSize,
		UTF8_TO_TCHAR(Sim->settings().scenario.c_str()), static_cast<long long>(Sim->time().seconds), static_cast<long long>(Sim->time().day() + 1),
		static_cast<unsigned long long>(Sim->stateHash()), static_cast<int32>(Sim->commandLog().size()));
	FFileHelper::SaveStringToFile(Note, *(Folder / TEXT("notes.txt")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	// Best effort: the log may be locked or missing.
	IFileManager::Get().Copy(*(Folder / TEXT("unreal.log")), *(FPaths::ProjectLogDir() / (FString(FApp::GetProjectName()) + TEXT(".log"))));

	UE_LOG(LogColonySim, Display, TEXT("Bug report written: %s"), *Folder);
	SimBridgeScreenMessage(12, 10.0f, FColor::Green, FString::Printf(TEXT("Bug report written: %s"), *Folder));
	return Folder;
}

bool USimSubsystem::IsKeyHelpShown()
{
	return GSimBridgeKeyHelp.GetValueOnGameThread() != 0;
}

// With a wall in hand, 1, 2 and 3 set how many storeys it goes up instead of the speed (sneed 2026-12-13).
static bool SimBridgeWallStoreys(UWorld* World, int32 Storeys)
{
	UOrdersSubsystem* Orders = World ? World->GetSubsystem<UOrdersSubsystem>() : nullptr;
	return Orders && Orders->HandleWallStoreyKey(Storeys);
}

bool USimSubsystem::HandleKey(const FKey& Key)
{
	// On foot the key of something on the action bar is that thing's alone (controls.md); without it the key sets the speed as ever.
	const UAbilitySubsystem* Bar = GetWorld() ? GetWorld()->GetSubsystem<UAbilitySubsystem>() : nullptr;
	if (Bar && Bar->TakesKey(Key))
	{
		return false;
	}
	// F2 pauses everywhere; Space pauses in the overseer view, but in direct control it is the body's jump (ProtagonistPawn).
	if (Key == EKeys::F2)
	{
		TogglePause();
	}
	else if (Key == EKeys::SpaceBar)
	{
		const UProtagonistSubsystem* Protagonist = GetWorld() ? GetWorld()->GetSubsystem<UProtagonistSubsystem>() : nullptr;
		if (!Protagonist || !Protagonist->IsDirectMode())
		{
			TogglePause();
		}
	}
	else if (Key == EKeys::One || Key == EKeys::NumPadOne)
	{
		if (!SimBridgeWallStoreys(GetWorld(), 1))
		{
			SetSpeed(1);
		}
	}
	else if (Key == EKeys::Two || Key == EKeys::NumPadTwo)
	{
		if (!SimBridgeWallStoreys(GetWorld(), 2))
		{
			SetSpeed(2);
		}
	}
	else if (Key == EKeys::Three || Key == EKeys::NumPadThree)
	{
		if (!SimBridgeWallStoreys(GetWorld(), 3))
		{
			SetSpeed(3);
		}
	}
	else if (Key == EKeys::F3)
	{
		// One key that steps through the speeds: 1x, 2x, 3x and round again (a paused game starts at 1x).
		SetSpeed(Speed <= 0 || Speed >= MaxSpeed ? 1 : Speed + 1);
	}
	else if (Key == EKeys::Period)
	{
		if (Speed == 0)
		{
			StepOnce();
		}
	}
	else if (Key == EKeys::F7)
	{
		SaveReplay();
	}
	else if (Key == EKeys::F1)
	{
		// While you are locked on with F1 bound to the lock-on key (rebound by hand), F1 is that instead (docs/design/focus.md).
		const UProtagonistSubsystem* Protagonist = GetWorld() ? GetWorld()->GetSubsystem<UProtagonistSubsystem>() : nullptr;
		if (!Protagonist || Protagonist->GetFocusTarget() == colony::kNoEntity || Rim3DKeys::Get(ERim3DAction::EndFocus) != EKeys::F1)
		{
			GSimBridgeKeyHelp->Set(IsKeyHelpShown() ? 0 : 1, ECVF_SetByCode);
		}
	}
	else if (Key == EKeys::F5)
	{
		// Works in any normal game (and the debug scenes), not on the title's backdrop map and not on the death screen.
		if (!bSavingBlocked && !bTitleRunning)
		{
			QuickSave();
		}
	}
	else if (Key == EKeys::F9)
	{
		QuickLoad();
	}
	else if (Key == EKeys::F8)
	{
		WriteBugReport();
	}
	else
	{
		return false;
	}
	return true;
}

uint64 USimSubsystem::Submit(colony::Command Command)
{
	if (!Sim)
	{
		return 0;
	}
	OnCommandGiven.Broadcast(Command);
	// Viewing another map: map orders go there inside a MapCommand; colony-wide ones (caravans, time, research,
	// the narrator) stay with the colony.
	const bool bColonyWide = std::holds_alternative<colony::CaravanCommand>(Command) ||
		std::holds_alternative<colony::SkipNightCommand>(Command) || std::holds_alternative<colony::FastTravelCommand>(Command) ||
		std::holds_alternative<colony::CancelSkipCommand>(Command) || std::holds_alternative<colony::SetDayLengthCommand>(Command) ||
		std::holds_alternative<colony::SetNarratorCommand>(Command) || std::holds_alternative<colony::SetResearchCommand>(Command) ||
		std::holds_alternative<colony::UnlockResearchCommand>(Command) || std::holds_alternative<colony::TradeCommand>(Command) ||
		std::holds_alternative<colony::GiftCommand>(Command) || std::holds_alternative<colony::TradePersonCommand>(Command) ||
		std::holds_alternative<colony::CommsCommand>(Command) ||
		std::holds_alternative<colony::QuestCommand>(Command) || std::holds_alternative<colony::MapCommand>(Command) ||
		std::holds_alternative<colony::ClaimPlaceCommand>(Command) || std::holds_alternative<colony::QuestTuningCommand>(Command) ||
		std::holds_alternative<colony::StarshipCommand>(Command) || std::holds_alternative<colony::TravelToPointCommand>(Command) ||
		std::holds_alternative<colony::MountCallCommand>(Command) ||
		std::holds_alternative<colony::AssaultCommand>(Command);  // names its map itself (docs/design/assault.md)
	// A deal in a town is struck on the viewed map, so it carries that map's tile with it.
	if (ViewedTile >= 0 && ViewedSim() != Sim.get())
	{
		if (colony::TradeCommand* Deal = std::get_if<colony::TradeCommand>(&Command); Deal && Deal->map < 0)
		{
			Deal->map = ViewedTile;
		}
		if (colony::GiftCommand* Present = std::get_if<colony::GiftCommand>(&Command); Present && Present->map < 0)
		{
			Present->map = ViewedTile;
		}
		if (colony::TradePersonCommand* Person = std::get_if<colony::TradePersonCommand>(&Command); Person && Person->map < 0)
		{
			Person->map = ViewedTile;
		}
	}
	// A shuttle trip starts from the viewed map but is the colony's to run: it carries that map's tile with it.
	if (colony::AircraftCommand* Air = std::get_if<colony::AircraftCommand>(&Command);
		Air && Air->action == colony::AircraftAction::Travel)
	{
		Air->map = (ViewedTile >= 0 && ViewedSim() != Sim.get()) ? ViewedTile : -1;
		return Sim->submit(std::move(Command));
	}
	// The party is the colony's (docs/design/party.md): the command names the map its people are on.
	if (colony::PartyCommand* Party = std::get_if<colony::PartyCommand>(&Command))
	{
		if (Party->map == -1 && !Party->pawns.empty() && ViewedTile >= 0 && ViewedSim() != Sim.get())
		{
			Party->map = ViewedTile;
		}
		return Sim->submit(std::move(Command));
	}
	// Developer travel and its two switches (docs/design/dev-travel.md) are the colony's to run, whichever map is viewed.
	if (const colony::GodModeCommand* God = std::get_if<colony::GodModeCommand>(&Command);
		God && God->action >= colony::GodModeAction::SafeOn && God->action <= colony::GodModeAction::Travel)
	{
		return Sim->submit(std::move(Command));
	}
	if (ViewedTile >= 0 && ViewedSim() != Sim.get() && !bColonyWide)
	{
		return Sim->submit(colony::MapCommand{ViewedTile, colony::commandToText(Command)});
	}
	return Sim->submit(std::move(Command));
}

bool USimSubsystem::ApplyPregameCommands()
{
	if (!Sim || !Sim->applyPregameCommands())
	{
		return false;
	}
	Sim->writeSnapshot(Current);
	Previous = Current;
	return true;
}

bool USimSubsystem::GetBlendedLocation(colony::Entity Thing, FVector& OutLocation) const
{
	const colony::ThingView* Newest = Current.find(Thing);
	if (!Newest)
	{
		return false;
	}
	float X = Newest->x;
	float Y = Newest->y;
	// A thing that appeared this step has no earlier position to blend from.
	const colony::ThingView* Older = Previous.find(Thing);
	// A parkour move or a perch on a top surface (docs/design/parkour.md) has heights of its own: drawn from the sim's.
	const auto Parkour = [](const colony::ThingView& V) { return V.traverse.kind != colony::TraverseKind::None || V.perched || V.hang.on || V.flying.on || V.gliding.on || V.levitation.on || V.wall.move != 0 || V.riding != 0 || V.mount != colony::kNoEntity; };
	if (Older && (Older->level != Newest->level || Older->climb > 0.0f || Newest->climb > 0.0f || Parkour(*Older) || Parkour(*Newest)))
	{
		// On stairs or a ladder, or just off them: between the two places drawn.
		OutLocation = FMath::Lerp(GetViewLocation(*Older), GetViewLocation(*Newest), static_cast<double>(BlendAlpha));
		return true;
	}
	if (Older)
	{
		X = FMath::Lerp(Older->x, Newest->x, BlendAlpha);
		Y = FMath::Lerp(Older->y, Newest->y, BlendAlpha);
	}
	OutLocation = Parkour(*Newest) ? GetViewLocation(*Newest) : SimToWorld(X, Y, Newest->level);
	// On a landing pod's floor or walking down its ramp (crash-landing.md): drawn that high over the ground.
	if (Newest->podLift > 0.0f || (Older && Older->podLift > 0.0f))
	{
		OutLocation.Z += (Older ? FMath::Lerp(Older->podLift, Newest->podLift, BlendAlpha) : Newest->podLift) * 100.0f;
	}
	// On a power pole, or a ladder leant on one (power-wires.md): the feet that high over the ground.
	if (Newest->poleLift > 0.0f || (Older && Older->poleLift > 0.0f))
	{
		OutLocation.Z += (Older ? FMath::Lerp(Older->poleLift, Newest->poleLift, BlendAlpha) : Newest->poleLift) * 100.0f;
	}
	// In a beast's jaws or flung through the air (thrown-bodies.md): the middle of the body, that high over the ground.
	if (Newest->thrownLift > 0.0f || (Older && Older->thrownLift > 0.0f))
	{
		OutLocation.Z += (Older ? FMath::Lerp(Older->thrownLift, Newest->thrownLift, BlendAlpha) : Newest->thrownLift) * 100.0f;
	}
	return true;
}

FVector USimSubsystem::GetViewLocation(const colony::ThingView& View) const
{
	if ((View.traverse.kind != colony::TraverseKind::None || View.perched || View.hang.on || View.flying.on || View.gliding.on || View.levitation.on || View.wall.move != 0 || View.riding != 0 || View.mount != colony::kNoEntity) && Sim)
	{
		// On its own wings (flight.md), held up by a spell (Levitate.h), running on a wall (wall-running.md), riding a drone (its seat, aircraft.md), mid-vault, -climb, -fall or -roll, standing on a wall's top or a roof, or hanging from an edge (its feet hangM
		// under it, though its level is the top's): the sim's own height for the feet,
		// kept relative to its ground as a wall climb's is.
		const float GroundSimM = ViewedSim()->map().heightAt(View.x, View.y, 0);
		return SimToWorld(View.x, View.y, 0) + FVector(0.0, 0.0, (View.z - GroundSimM) * 100.0);
	}
	if (View.climb <= 0.0f || !Sim)
	{
		return SimToWorld(View.x, View.y, View.level);
	}
	if (View.wallClimb)
	{
		// Up a wall the sim gives the height itself (on the face, then over the top: docs/design/climbing.md), measured
		// from its own ground; kept relative to that so the body sits on the drawn terrain the same way.
		const float GroundSimM = ViewedSim()->map().heightAt(View.x, View.y, 0);
		return SimToWorld(View.x, View.y, 0) + FVector(0.0, 0.0, (View.z - GroundSimM) * 100.0);
	}
	// The link the pawn is on: one end on its level, and the pawn on the line between the two ends' middles.
	const FVector2D At(View.x, View.y);
	const colony::LevelLink* Best = nullptr;
	double BestDistance = 0.75;
	for (const colony::LevelLink& Link : ViewedSim()->map().levelLinks())
	{
		if (Link.low.level != View.level && Link.high.level != View.level)
		{
			continue;
		}
		const FVector2D Low(Link.low.x + 0.5, Link.low.y + 0.5);
		const FVector2D High(Link.high.x + 0.5, Link.high.y + 0.5);
		const FVector2D Closest = FMath::ClosestPointOnSegment2D(At, Low, High);
		const double Distance = FVector2D::Distance(Closest, At);
		if (Distance < BestDistance)
		{
			Best = &Link;
			BestDistance = Distance;
		}
	}
	if (!Best)
	{
		return SimToWorld(View.x, View.y, View.level);
	}
	// How far along from the foot: the climb rises over the building between the two end cells, flat for the half
	// metre in each end cell (a ladder, one cell long, is a steep one).
	const FVector2D Low(Best->low.x + 0.5, Best->low.y + 0.5);
	const double Length = FVector2D::Distance(Low, FVector2D(Best->high.x + 0.5, Best->high.y + 0.5));
	const double FromLow = FMath::Clamp(FVector2D::Distance(Low, At), 0.0, Length);
	const double Rise = Length > 1.0 ? FMath::Clamp((FromLow - 0.5) / (Length - 1.0), 0.0, 1.0) : FromLow / FMath::Max(Length, 0.01);
	return SimToWorld(View.x, View.y, Best->low.level) + FVector(0.0, 0.0, Rise * SimBridgeLevelHeightM * 100.0 * (Best->high.level - Best->low.level));
}

FVector USimSubsystem::SimToWorld(float X, float Y, int32 Level) const
{
	if ((Level == colony::Map::kSkyLevel || Level == colony::Map::kDeepLevel) && Sim)
	{
		// On a floating rock (docs/design/sky-rocks.md) or in the insect lair (insect-lair.md): its own ground.
		const float Top = ViewedSim()->map().heightAt(X, Y, Level);
		if (FMath::IsFinite(Top))
		{
			return WorldOrigin + FVector(X * 100.0, Y * 100.0, Top * 100.0);
		}
		Level = 0;
	}
	if (Sim && ViewedSim()->map().standsRaised(X, Y, Level))
	{
		return WorldOrigin + FVector(X * 100.0, Y * 100.0, ViewedSim()->map().heightAt(X, Y, Level) * 100.0);  // a raised street of the city, or its stairs (city-layers.md)
	}
	const float GroundM = Sim ? SimBridgeGroundHeight(ViewedSim()->map(), X, Y) + (Level == 0 ? SimBridgeRoadRaise(*ViewedSim(), X, Y) : 0.0f) : 0.0f;
	return WorldOrigin + FVector(X * 100.0, Y * 100.0, (GroundM + Level * SimBridgeLevelHeightM) * 100.0);
}

bool USimSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}
