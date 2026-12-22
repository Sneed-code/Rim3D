#include "SkyhullSubsystem.h"

#include "BlastFxSubsystem.h"
#include "BuildingSubsystem.h"
#include "ColonyHudStyle.h"
#include "GroundMarkerSubsystem.h"
#include "OrdersSubsystem.h"
#include "OverseerPawn.h"
#include "OverseerSubsystem.h"
#include "ShooterFeelSubsystem.h"
#include "ShuttleSubsystem.h"
#include "SimPicking.h"
#include "SimSubsystem.h"
#include "SoundSubsystem.h"
#include "WorldScreenSubsystem.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"

#include <imgui.h>

#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Grid.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <string>
#include <vector>

DEFINE_LOG_CATEGORY_STATIC(LogSkyhull, Log, All);

namespace
{
	TAutoConsoleVariable<int32> GSkyhullEnable(
		TEXT("Skyhull.Enable"), 1, TEXT("1 draws the skyhull in flight and its window, 0 draws neither."), ECVF_Default);

	const TCHAR* const SkyhullDeckMaterialPath = TEXT("/Game/Rim3D/Generated/Surfaces/MI_Surface_steel.MI_Surface_steel");

	// How long the climb is watched from the ground it left, how high it hovers, and where it comes in from.
	constexpr float SkyhullClimbSeconds = 14.0f;
	constexpr float SkyhullHoverCm = 4500.0f;
	constexpr float SkyhullArriveSeconds = 7.0f;
	constexpr float SkyhullArriveUpCm = 22000.0f;
	constexpr float SkyhullArriveBackCm = 45000.0f;
	// The jets, cm, for a thruster one cell wide.
	constexpr float SkyhullJetLengthCm = 420.0f;
	constexpr float SkyhullJetRadiusCm = 42.0f;
	constexpr int32 SkyhullMaxTrails = 6;
	constexpr float SkyhullDeckCm = 24.0f;  // how thick the deck looks from the side

	uint64 SkyhullLoopKey(int32 Flight)
	{
		return 0x534B594855000000ULL ^ static_cast<uint64>(static_cast<uint32>(Flight));
	}

	FString SkyhullText(const std::string& Text)
	{
		return FString(UTF8_TO_TCHAR(Text.c_str()));
	}

	FString SkyhullPawnName(const colony::Sim& Sim, colony::Entity Pawn)
	{
		const colony::Colonist* Who = Sim.colonistOf(Pawn);
		return Who ? SkyhullText(Who->nickName.empty() ? Who->firstName : Who->nickName) : FString(TEXT("Someone"));
	}

	void SkyhullLine(const ImVec4& Color, const FString& Line)
	{
		ImGui::PushTextWrapPos(0.0f);
		ColonyHud::TextColored(Color, Line);
		ImGui::PopTextWrapPos();
	}

	FString SkyhullSeconds(double Seconds)
	{
		const int32 Whole = FMath::Max(0, FMath::CeilToInt32(Seconds));
		return Whole >= 60 ? FString::Printf(TEXT("%d min %02d s"), Whole / 60, Whole % 60) : FString::Printf(TEXT("%d s"), Whole);
	}

	/** The deck's size in cells, from its corner. */
	FIntPoint SkyhullSize(const colony::SkyhullFlight& Flight)
	{
		FIntPoint Size(0, 0);
		for (const colony::CellPos& Cell : Flight.cells)
		{
			Size.X = FMath::Max(Size.X, Cell.x + 1);
			Size.Y = FMath::Max(Size.Y, Cell.y + 1);
		}
		return Size;
	}

	/** Seconds the stage has lasted, smooth between steps. */
	float SkyhullStageSeconds(const colony::SkyhullFlight& Flight, float Alpha)
	{
		return FMath::Max(0.0f, (static_cast<float>(Flight.stageSteps) - 1.0f + Alpha) / static_cast<float>(colony::kStepsPerRealSecondAt1x));
	}
}

// ---- Setup --------------------------------------------------------------------------------------

bool USkyhullSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId USkyhullSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USkyhullSubsystem, STATGROUP_Tickables);
}

void USkyhullSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USimSubsystem* Bridge = Collection.InitializeDependency<USimSubsystem>())
	{
		BridgeSource = Bridge;
		EventHandle = Bridge->OnSimEvent.AddUObject(this, &USkyhullSubsystem::OnSimEvent);
	}
}

void USkyhullSubsystem::Deinitialize()
{
	if (USimSubsystem* Bridge = GetBridge())
	{
		Bridge->OnSimEvent.Remove(EventHandle);
	}
	ClearStandIn();
	Super::Deinitialize();
}

bool USkyhullSubsystem::IsOverseerActive() const
{
	const UOverseerSubsystem* Overseer = GetWorld() ? GetWorld()->GetSubsystem<UOverseerSubsystem>() : nullptr;
	return Overseer && Overseer->IsOverseerActive();
}

void USkyhullSubsystem::ReadFilm(const USimSubsystem& Bridge)
{
	if (bFilmRead || !Bridge.GetDefs())
	{
		return;
	}
	bFilmRead = true;
	Film = FLandingFilm();
	if (const colony::Def* Def = Bridge.GetDefs()->find("Landings", "SkyhullSettles"))
	{
		Film.Read(*Def);
	}
}

void USkyhullSubsystem::Submit(colony::SkyhullCommand Command)
{
	USimSubsystem* Bridge = GetBridge();
	if (!Bridge)
	{
		return;
	}
	Bridge->Submit(std::move(Command));
	// Orders are carried out by the next step; while the game is paused, one step makes the change show at once.
	if (Bridge->GetSpeed() == 0)
	{
		Bridge->StepOnce();
	}
}

const colony::SkyhullReport* USkyhullSubsystem::HullOf(const USimSubsystem& Bridge, colony::Entity Building) const
{
	const colony::Sim* Sim = Bridge.GetSim();
	return Sim && Sim->things().exists(Building) ? Sim->skyhull().hullOf(Building) : nullptr;
}

FString USkyhullSubsystem::PlaceName(const USimSubsystem& Bridge, int32 Tile) const
{
	const colony::Sim* Colony = Bridge.GetColonySim();
	const colony::World* World = Colony ? Colony->world() : nullptr;
	if (Tile == colony::kSkyhullOffWorld)
	{
		return TEXT("beyond the world");
	}
	if (!World || Tile < 0 || Tile >= World->tileCount())
	{
		return TEXT("nowhere");
	}
	if (Tile == World->startTile())
	{
		return TEXT("home");
	}
	const colony::WorldTile& Place = World->tile(Tile);
	if (Place.settlement != colony::kNoSettlement)
	{
		return SkyhullText(World->settlements()[static_cast<size_t>(Place.settlement)].name);
	}
	return FString::Printf(TEXT("tile %d"), Tile);
}

// ---- Choosing where to go -----------------------------------------------------------------------

void USkyhullSubsystem::BeginPlanning(colony::Entity Building)
{
	UWorldScreenSubsystem* Screen = GetWorld() ? GetWorld()->GetSubsystem<UWorldScreenSubsystem>() : nullptr;
	if (!Screen)
	{
		return;
	}
	bPlanning = true;
	bPlanningSeenOpen = false;
	PlanBuilding = Building;
	Screen->SetOpen(true);
}

bool USkyhullSubsystem::FlyTo(int32 Tile, FString& OutWhy)
{
	const USimSubsystem* Bridge = GetBridge();
	const colony::Sim* Colony = Bridge ? Bridge->GetColonySim() : nullptr;
	const colony::SkyhullReport* Hull = Bridge ? HullOf(*Bridge, PlanBuilding) : nullptr;
	if (!Colony || !Hull)
	{
		OutWhy = TEXT("The skyhull isn't here any more.");
		return false;
	}
	if (!Hull->problems.empty())
	{
		OutWhy = SkyhullText(Hull->problems.front());
		return false;
	}
	std::string Error;
	const int32 Map = Bridge->GetSim() != Colony ? Bridge->GetViewedTile() : -1;
	if (!Colony->skyhullCanGo(*Hull, Map, Tile, Error))
	{
		OutWhy = SkyhullText(Error);
		return false;
	}
	colony::SkyhullCommand Command;
	Command.action = "launch";
	Command.thing = Hull->engine;
	Command.tile = Tile;
	Command.pawn = PlanPilot;
	Submit(std::move(Command));
	bPlanning = false;
	return true;
}

void USkyhullSubsystem::DrawBuilding(USimSubsystem& Bridge, colony::Entity Building, float Scale)
{
	const colony::Sim* Sim = Bridge.GetSim();
	const colony::Sim* Colony = Bridge.GetColonySim();
	if (!Sim || !Colony || !Sim->things().exists(Building))
	{
		return;
	}
	const colony::SkyhullPart Part = Sim->skyhull().partOf(Building);
	const colony::SkyhullReport* Hull = Sim->skyhull().hullOf(Building);
	if (!Hull)
	{
		if (Part == colony::SkyhullPart::Engine || Part == colony::SkyhullPart::Console || Part == colony::SkyhullPart::Thruster ||
			Part == colony::SkyhullPart::Extender || Part == colony::SkyhullPart::Jammer)
		{
			SkyhullLine(ColonyHud::Warn(), TEXT("Not on a skyhull: it has to stand on lift deck joined to a lift engine."));
		}
		return;
	}
	if (Part == colony::SkyhullPart::None && std::find(Hull->tanks.begin(), Hull->tanks.end(), Building) == Hull->tanks.end())
	{
		return;  // a bed or a wall aboard: its box stays its own
	}
	ImGui::Separator();
	ColonyHud::Heading(TEXT("Skyhull"));
	SkyhullLine(ColonyHud::TextMain(), FString::Printf(TEXT("Deck: %d of %d cells"), static_cast<int32>(Hull->cells.size()), Hull->limit));
	SkyhullLine(ColonyHud::TextMain(), FString::Printf(TEXT("Fuel: %.0f of %.0f chemfuel"), Hull->fuel, Hull->fuelCapacity));
	SkyhullLine(ColonyHud::TextMain(), FString::Printf(TEXT("Range: %d tiles (the thrusters reach %d)"), Hull->range, Hull->thrustRange));
	SkyhullLine(ColonyHud::TextMain(), FString::Printf(TEXT("Aboard: %d people, %d others. Ashore: %d"), static_cast<int32>(Hull->aboard.size()),
		Hull->others, static_cast<int32>(Hull->ashore.size())));
	if (Hull->leftOut > 0)
	{
		SkyhullLine(ColonyHud::Warn(), FString::Printf(TEXT("%d deck cells are out of the engine's reach and would stay behind."), Hull->leftOut));
	}
	for (const std::string& Problem : Hull->problems)
	{
		SkyhullLine(ColonyHud::Bad(), SkyhullText(Problem));
	}
	const int32 Map = Sim != Colony ? Bridge.GetViewedTile() : -1;
	for (const colony::SkyhullFlight& Flight : Colony->skyhullFlights())
	{
		if (Flight.engine == Hull->engine && Flight.fromMap == Map && Flight.cargo.empty())
		{
			SkyhullLine(ColonyHud::Accent(), TEXT("Getting ready to fly."));
			return;
		}
	}
	// Who flies it: anyone aboard or near enough to come; nobody chosen means the best.
	std::vector<colony::Entity> Crew = Hull->aboard;
	Crew.insert(Crew.end(), Hull->ashore.begin(), Hull->ashore.end());
	if (std::find(Crew.begin(), Crew.end(), PlanPilot) == Crew.end())
	{
		PlanPilot = colony::kNoEntity;
	}
	const ImVec2 Size(0.0f, ImGui::GetFrameHeight() * 1.15f);
	const FString Pilot = PlanPilot == colony::kNoEntity ? FString(TEXT("Pilot: the best"))
		: FString::Printf(TEXT("Pilot: %s"), *SkyhullPawnName(*Sim, PlanPilot));
	if (ColonyHud::Button(Pilot + TEXT("##SkyPilot"), false, Size))
	{
		ImGui::OpenPopup("##SkyPilots");
	}
	ColonyHud::Tip(TEXT("A better pilot makes a rough landing less likely and lets the engine cool down sooner."));
	if (ImGui::BeginPopup("##SkyPilots"))
	{
		if (ImGui::Selectable("The best"))
		{
			PlanPilot = colony::kNoEntity;
		}
		for (const colony::Entity Pawn : Crew)
		{
			const FString Label = FString::Printf(TEXT("%s, launch quality %.0f%%##SkyPawn%u"), *SkyhullPawnName(*Sim, Pawn),
				Sim->skyhull().launchQuality(*Hull, Pawn) * 100.0f, static_cast<uint32>(entt::to_integral(Pawn)));
			if (ImGui::Selectable(TCHAR_TO_UTF8(*Label), Pawn == PlanPilot))
			{
				PlanPilot = Pawn;
			}
		}
		ImGui::EndPopup();
	}
	ImGui::SameLine(0.0f, 6.0f * Scale);
	const bool bBlocked = !Hull->problems.empty();
	ImGui::BeginDisabled(bBlocked);
	if (ColonyHud::Button(TEXT("Choose where to fly##SkyFly"), true, Size))
	{
		BeginPlanning(Building);
	}
	if (Colony->skyhullWayOut())
	{
		if (ColonyHud::Button(TEXT("Leave this world##SkyOut"), false, Size))
		{
			PlanBuilding = Building;
			FString Why;
			FlyTo(colony::kSkyhullOffWorld, Why);
		}
	}
	ImGui::EndDisabled();
}

void USkyhullSubsystem::DrawDestination(USimSubsystem& Bridge, int32 Tile, float Scale)
{
	const colony::Sim* Colony = Bridge.GetColonySim();
	const colony::SkyhullReport* Hull = HullOf(Bridge, PlanBuilding);
	if (!Colony || !Hull)
	{
		SkyhullLine(ColonyHud::Bad(), TEXT("The skyhull isn't here any more."));
		return;
	}
	const colony::SkyhullRules& Rules = Colony->skyhull().rules();
	const int32 Map = Bridge.GetSim() != Colony ? Bridge.GetViewedTile() : -1;
	const int32 Far = Colony->skyhullDistance(Map, Tile);
	const float Need = FMath::Max(Rules.fuelMin, Rules.fuelPerTile * static_cast<float>(Far));
	ColonyHud::Heading(TEXT("Fly the skyhull"));
	SkyhullLine(ColonyHud::TextMain(), FString::Printf(TEXT("%d tiles away, %s in the air at normal speed."), Far,
		*SkyhullSeconds(FMath::Max(static_cast<double>(Rules.climbSeconds), Rules.secondsPerTile * Far / colony::kStepsPerRealSecondAt1x))));
	SkyhullLine(Hull->fuel + 0.01f >= Need ? ColonyHud::TextMain() : ColonyHud::Bad(),
		FString::Printf(TEXT("Takes %.0f chemfuel, the tanks hold %.0f."), Need, Hull->fuel));
	if (!Hull->ashore.empty())
	{
		SkyhullLine(ColonyHud::TextDim(), FString::Printf(TEXT("%d people will be called aboard first."), static_cast<int32>(Hull->ashore.size())));
	}
	std::string Error;
	const bool bCan = Hull->problems.empty() && Colony->skyhullCanGo(*Hull, Map, Tile, Error);
	if (!Hull->problems.empty())
	{
		Error = Hull->problems.front();
	}
	if (!bCan)
	{
		SkyhullLine(ColonyHud::Bad(), SkyhullText(Error));
	}
	ImGui::BeginDisabled(!bCan);
	if (ColonyHud::Button(TEXT("Fly here##SkyGo"), true))
	{
		FString Why;
		if (FlyTo(Tile, Why))
		{
			if (UWorldScreenSubsystem* Screen = GetWorld()->GetSubsystem<UWorldScreenSubsystem>())
			{
				Screen->SetOpen(false);
			}
		}
	}
	ImGui::EndDisabled();
	ImGui::SameLine(0.0f, 6.0f * Scale);
	if (ColonyHud::Button(TEXT("Not now##SkyNo")))
	{
		bPlanning = false;
	}
}

// ---- What happens ------------------------------------------------------------------------------------------

void USkyhullSubsystem::OnSimEvent(const colony::Event& Event)
{
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge)
	{
		return;
	}
	if (Event.type == colony::EventType::SkyhullStageChanged && Event.part == static_cast<int32>(colony::SkyhullStage::Gone))
	{
		bGone = true;
		GoneAboard = 0;
		return;
	}
	if (Event.type != colony::EventType::SkyhullLanded)
	{
		return;
	}
	++Touchdowns;
	bPickingSpot = false;
	bHoverPlaced = false;
	const FSeen* Before = Seen.Find(static_cast<int32>(Event.count));
	if (!Before || LastGround.IsZero())
	{
		return;
	}
	// The touchdown: earth thrown up round the edge of the deck, the crash landing's thump and shake.
	ReadFilm(*Bridge);
	UBlastFxSubsystem* Fx = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	if (Fx && Fx->IsReady())
	{
		for (int32 I = 0; I < 6; ++I)
		{
			const float Angle = static_cast<float>(I) * UE_TWO_PI / 6.0f;
			const FVector Side(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f);
			const FVector Edge = LastGround + Side * LastRadiusCm;
			const FVector Flat = Edge - Bridge->GetWorldOrigin();
			const FVector Ground = Bridge->SimToWorld(static_cast<float>(Flat.X / 100.0), static_cast<float>(Flat.Y / 100.0), 0);
			Fx->SpawnBurrowBurst(Ground, Film.ImpactEarth);
			Fx->AddSlamImpact(Ground, Side, Film.ImpactDust, EImpactDust::Soil);
		}
	}
	if (USoundSubsystem* Sound = GetWorld()->GetSubsystem<USoundSubsystem>())
	{
		Sound->PlayCue(Film.SoundImpact, LastGround);
	}
	if (UShooterFeelSubsystem* Feel = GetWorld()->GetSubsystem<UShooterFeelSubsystem>())
	{
		Feel->AddShake(Film.ImpactShake * (Event.x > 0.5f ? 1.5f : 1.0f), 0.8f);
	}
}

void USkyhullSubsystem::ShowLanding(USimSubsystem& Bridge, const colony::SkyhullFlight& Flight)
{
	if (!Bridge.ViewMap(Flight.atMap < 0 ? -1 : Flight.atMap))
	{
		return;
	}
	bHoverPlaced = false;
	const UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>();
	if (AOverseerPawn* Camera = Overseer ? Overseer->GetOverseerPawn() : nullptr; Camera && Bridge.GetSim())
	{
		const FIntPoint Size = SkyhullSize(Flight);
		const colony::Map& Map = Bridge.GetSim()->map();
		const float X = Flight.haveSpot ? Flight.landX + Size.X * 0.5f : Map.width() * 0.5f;
		const float Y = Flight.haveSpot ? Flight.landY + Size.Y * 0.5f : Map.height() * 0.5f;
		Camera->FocusOn(Bridge.SimToWorld(X, Y, 0));
	}
}

// ---- The hull in the air -----------------------------------------------------------------------------------

USkyhullSubsystem::FPose USkyhullSubsystem::PoseOf(const colony::SkyhullFlight& Flight, const colony::SkyhullRules& Rules, float Alpha) const
{
	FPose Pose;
	const float T = SkyhullStageSeconds(Flight, Alpha);
	const float Bob = FMath::Sin(T * 1.3f) * 12.0f;
	switch (Flight.stage)
	{
		case colony::SkyhullStage::Cruising:
		{
			// Straight up off the ground, slowly at first, then away the way its thrusters push.
			Pose.bShown = T < SkyhullClimbSeconds;
			const float Away = FMath::Max(0.0f, T - 5.0f);
			Pose.OffsetCm = StandIn.Way * (450.0f * Away * Away) + FVector(0.0, 0.0, 90.0f * T * T);
			Pose.Tilt = FRotationMatrix::MakeFromZ(FVector::UpVector + StandIn.Way * (0.10f * FMath::Min(Away / 3.0f, 1.0f))).Rotator();
			Pose.Push = FMath::Clamp(0.45f + T * 0.08f, 0.0f, 1.0f);
			Pose.Lift = FMath::Clamp(1.0f - Pose.OffsetCm.Z / 3000.0f, 0.0f, 1.0f);
			break;
		}
		case colony::SkyhullStage::Hovering:
		{
			Pose.bShown = Flight.haveSpot;
			const float In = 1.0f - FMath::Clamp(T / SkyhullArriveSeconds, 0.0f, 1.0f);
			const float Ease = In * In;
			Pose.OffsetCm = -StandIn.Way * (SkyhullArriveBackCm * Ease) + FVector(0.0, 0.0, SkyhullHoverCm + SkyhullArriveUpCm * Ease + Bob);
			Pose.Push = 0.2f + 0.6f * In;
			Pose.Lift = 0.25f * (1.0f - In);
			break;
		}
		case colony::SkyhullStage::Descending:
		{
			Pose.bShown = true;
			const float Down = FMath::Clamp(T / static_cast<float>(FMath::Max(Rules.descendSeconds, 1)), 0.0f, 1.0f);
			const float Left = 1.0f - Down * Down * (3.0f - 2.0f * Down);
			Pose.OffsetCm = FVector(0.0, 0.0, (SkyhullHoverCm + Bob) * Left);
			Pose.Push = 0.35f;
			Pose.Lift = 0.25f + 0.75f * Down;
			break;
		}
		default:
			break;
	}
	return Pose;
}

void USkyhullSubsystem::ClearStandIn()
{
	if (StandIn.Actor)
	{
		StandIn.Actor->Destroy();
	}
	StandIn = FStandIn();
	Keep.Reset();
}

bool USkyhullSubsystem::BuildStandIn(USimSubsystem& Bridge, const colony::SkyhullFlight& Flight, int32 Map, int32 CornerX, int32 CornerY)
{
	const int32 Generation = Bridge.GetSimGeneration();
	if (StandIn.Actor && StandIn.Flight == Flight.id && StandIn.Map == Map && StandIn.CornerX == CornerX && StandIn.CornerY == CornerY &&
		StandIn.Generation == Generation)
	{
		return true;
	}
	UBuildingSubsystem* Buildings = GetWorld()->GetSubsystem<UBuildingSubsystem>();
	const colony::Sim* Colony = Bridge.GetColonySim();
	const colony::Sim* Here = Bridge.GetSim();
	if (!Buildings || !Colony || !Here)
	{
		return false;
	}
	const std::vector<colony::SkyhullPiece> Pieces = Colony->skyhullPieces(Flight.id);
	if (Pieces.empty())
	{
		return false;
	}
	// The models are put together per kind and stuff, one instanced component each, all hanging from one actor that moves.
	// They stand as they would on the ground at this corner, so the first frame up and the last one down match the real ones.
	const FVector Corner = Bridge.SimToWorld(static_cast<float>(CornerX), static_cast<float>(CornerY), 0);
	struct FBatch
	{
		UStaticMesh* Mesh = nullptr;
		TArray<FTransform> At;
	};
	TMap<uint64, FBatch> Batches;
	TArray<FTransform> Deck;
	TArray<TPair<FVector, FVector>> Jets;
	FVector Push = FVector::ZeroVector;
	const colony::DefDatabase& Defs = Here->defs();
	int32 Count = 0;
	for (const colony::SkyhullPiece& Piece : Pieces)
	{
		if (Piece.floor)
		{
			const FVector Middle = Bridge.SimToWorld(static_cast<float>(CornerX) + Piece.x, static_cast<float>(CornerY) + Piece.y, Piece.level) - Corner;
			Deck.Add(FTransform(FQuat::Identity, Middle - FVector(0.0, 0.0, SkyhullDeckCm * 0.5f - 3.0f), FVector(1.0, 1.0, SkyhullDeckCm / 100.0f)));
			++Count;
			continue;
		}
		if (!Piece.def.valid())
		{
			continue;
		}
		const colony::Def& Def = Defs.get(Piece.def);
		int32 Wide = FMath::Max(1, static_cast<int32>(Def.numberAt("size", 0, 1.0)));
		int32 Long = FMath::Max(1, static_cast<int32>(Def.numberAt("size", 1, 1.0)));
		if (Piece.rotation == colony::Rot4::East || Piece.rotation == colony::Rot4::West)
		{
			Swap(Wide, Long);
		}
		const colony::CellPos Cell{CornerX + FMath::RoundToInt32(Piece.x - static_cast<float>(Wide) * 0.5f),
			CornerY + FMath::RoundToInt32(Piece.y - static_cast<float>(Long) * 0.5f), Piece.level};
		FTransform Placed;
		if (!Buildings->GetPlacedTransform(Piece.def, Cell, Piece.rotation, Placed))
		{
			continue;  // nothing to see (a conduit under the floor)
		}
		const FVector Foot = Placed.GetLocation() - Corner;
		UStaticMesh* Mesh = Buildings->GetDrawnMesh(Piece.def, Piece.stuff);
		if (Mesh)
		{
			FTransform At = Buildings->GetArtOffset(Piece.def) * Placed;
			At.SetLocation(At.GetLocation() - Corner);
			At.SetScale3D(At.GetScale3D() * Buildings->GetArtScale(Piece.def));
			FBatch& Batch = Batches.FindOrAdd((static_cast<uint64>(Piece.def.value) << 32) | static_cast<uint64>(Piece.stuff.value));
			Batch.Mesh = Mesh;
			Batch.At.Add(At);
			++Count;
		}
		if (Here->skyhull().partOf(Piece.def) == colony::SkyhullPart::Thruster)
		{
			// The nozzle is at the building's back.
			const FVector Back = Placed.GetRotation().RotateVector(FVector(0.0, -1.0, 0.0));
			const float HalfLong = static_cast<float>(Def.numberAt("size", 1, 1.0)) * 50.0f;
			Jets.Emplace(Foot + Back * HalfLong + FVector(0.0, 0.0, 90.0), Back);
			Push -= Back;
		}
	}

	ClearStandIn();
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Actor = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Corner), Params);
	if (!Actor)
	{
		return false;
	}
	Keep.Add(Actor);
	USceneComponent* Root = NewObject<USceneComponent>(Actor);
	Root->SetMobility(EComponentMobility::Movable);
	Actor->SetRootComponent(Root);
	Root->RegisterComponent();
	Actor->SetActorLocation(Corner);
	const auto AddPart = [this, Actor, Root](UStaticMesh* Mesh, const TArray<FTransform>& At) -> UInstancedStaticMeshComponent*
	{
		UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(Actor);
		Component->SetStaticMesh(Mesh);
		Component->SetMobility(EComponentMobility::Movable);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetGenerateOverlapEvents(false);
		Component->SetCanEverAffectNavigation(false);
		Component->SetupAttachment(Root);
		Component->RegisterComponent();
		Component->AddInstances(At, false, false);
		StandIn.Parts.Add(Component);
		return Component;
	};
	for (const TPair<uint64, FBatch>& Pair : Batches)
	{
		AddPart(Pair.Value.Mesh, Pair.Value.At);
	}
	if (UStaticMesh* Slab = Deck.IsEmpty() ? nullptr : LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
	{
		UInstancedStaticMeshComponent* Plates = AddPart(Slab, Deck);
		if (UMaterialInterface* Steel = LoadObject<UMaterialInterface>(nullptr, SkyhullDeckMaterialPath))
		{
			Plates->SetMaterial(0, Steel);  // scanned metal plates
		}
	}
	const FIntPoint Size = SkyhullSize(Flight);
	StandIn.Actor = Actor;
	StandIn.Jets = MoveTemp(Jets);
	StandIn.Flight = Flight.id;
	StandIn.Map = Map;
	StandIn.CornerX = CornerX;
	StandIn.CornerY = CornerY;
	StandIn.Generation = Generation;
	StandIn.Pieces = Count;
	StandIn.HalfCm = FVector(Size.X * 50.0, Size.Y * 50.0, 0.0);
	StandIn.Way = Push.IsNearlyZero() ? FVector(0.0, 1.0, 0.0) : Push.GetSafeNormal2D();
	UE_LOG(LogSkyhull, Log, TEXT("Skyhull %d drawn in the air: %d pieces in %d batches, %d thrusters"), Flight.id, Count, StandIn.Parts.Num(), StandIn.Jets.Num());
	return true;
}

void USkyhullSubsystem::DrawFlight(USimSubsystem& Bridge, const colony::SkyhullFlight& Flight, float DeltaTime)
{
	// Over the map it left while it climbs, over the one it comes to after that; unseen in between, or on a map not looked at.
	const bool bClimbing = Flight.stage == colony::SkyhullStage::Cruising;
	const int32 Map = bClimbing ? Flight.fromMap : Flight.atMap;
	const int32 Viewed = Bridge.GetSim() != Bridge.GetColonySim() ? Bridge.GetViewedTile() : -1;
	const float Alpha = Bridge.GetBlendAlpha();
	const bool bPlaced = bClimbing || Flight.haveSpot;
	if (Map != Viewed || !bPlaced || (bClimbing && SkyhullStageSeconds(Flight, Alpha) >= SkyhullClimbSeconds))
	{
		if (StandIn.Flight == Flight.id)
		{
			ClearStandIn();
		}
		return;
	}
	if (!BuildStandIn(Bridge, Flight, Map, bClimbing ? Flight.cornerX : Flight.landX, bClimbing ? Flight.cornerY : Flight.landY))
	{
		return;
	}
	const FPose Pose = PoseOf(Flight, Bridge.GetColonySim()->skyhull().rules(), Alpha);
	StandIn.HeightCm = static_cast<float>(Pose.OffsetCm.Z);
	const FVector Corner = Bridge.SimToWorld(static_cast<float>(StandIn.CornerX), static_cast<float>(StandIn.CornerY), 0);
	FVector Spot = Corner;
	if (Flight.stage == colony::SkyhullStage::Hovering)
	{
		// A new spot: it glides over.
		HoverAt = bHoverPlaced ? FMath::VInterpTo(HoverAt, Corner, DeltaTime, 1.6f) : Corner;
		bHoverPlaced = true;
		Spot = HoverAt;
	}
	else if (Flight.stage == colony::SkyhullStage::Descending && bHoverPlaced)
	{
		HoverAt = FMath::VInterpTo(HoverAt, Corner, DeltaTime, 3.0f);
		Spot = FMath::Lerp(Corner, HoverAt, FMath::Clamp(Pose.OffsetCm.Z / SkyhullHoverCm, 0.0, 1.0));
	}
	// It tilts about the middle of its deck, not its corner.
	const FQuat Tilt = Pose.Tilt.Quaternion();
	const FVector Middle = Spot + StandIn.HalfCm + Pose.OffsetCm;
	StandIn.Actor->SetActorLocationAndRotation(Middle - Tilt.RotateVector(StandIn.HalfCm), Tilt);
	StandIn.Actor->SetActorHiddenInGame(!Pose.bShown);
	LastGround = Corner + StandIn.HalfCm;
	LastRadiusCm = FMath::Max(300.0f, static_cast<float>(FMath::Max(StandIn.HalfCm.X, StandIn.HalfCm.Y)));
	if (!Pose.bShown)
	{
		return;
	}

	const FTransform Hull = StandIn.Actor->GetActorTransform();
	UShuttleSubsystem* Shuttles = GetWorld()->GetSubsystem<UShuttleSubsystem>();
	UBlastFxSubsystem* Fx = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	const bool bFx = Fx && Fx->IsReady() && Bridge.GetSpeed() > 0;
	int32 Trails = 0;
	for (const TPair<FVector, FVector>& Jet : StandIn.Jets)
	{
		const FVector Nozzle = Hull.TransformPosition(Jet.Key);
		const FVector Back = Hull.TransformVectorNoScale(Jet.Value);
		if (Shuttles)
		{
			Shuttles->HoldJet(Nozzle, Back, Pose.Push, SkyhullJetLengthCm, SkyhullJetRadiusCm);
		}
		if (bFx && Pose.Push > 0.4f && Trails++ < SkyhullMaxTrails)
		{
			Fx->AddTrail(Nozzle, Back, Film.BurnTrail, DeltaTime);
		}
	}
	if (Shuttles && Pose.Lift > 0.02f)
	{
		Shuttles->HoldDownwash(FVector(Middle.X, Middle.Y, Corner.Z), LastRadiusCm, Pose.Lift);
	}
	if (USoundSubsystem* Sound = GetWorld()->GetSubsystem<USoundSubsystem>(); Sound && Bridge.GetSpeed() > 0)
	{
		Sound->HoldLoop(Film.SoundBurn, SkyhullLoopKey(Flight.id), Middle, FMath::Max(Pose.Push, Pose.Lift));
	}
	if (UShooterFeelSubsystem* Feel = GetWorld()->GetSubsystem<UShooterFeelSubsystem>(); Feel && Pose.Lift > 0.3f && Bridge.GetSpeed() > 0)
	{
		Feel->AddShake(0.12f * Pose.Lift, 0.1f);
	}
}

void USkyhullSubsystem::DrawSpooling(USimSubsystem& Bridge, const colony::SkyhullFlight& Flight, float DeltaTime)
{
	const colony::Sim* Here = Bridge.GetSim();
	const int32 Viewed = Here != Bridge.GetColonySim() ? Bridge.GetViewedTile() : -1;
	const colony::SkyhullReport* Hull = Flight.fromMap == Viewed ? HullOf(Bridge, Flight.engine) : nullptr;
	if (!Hull)
	{
		return;
	}
	const colony::SkyhullRules& Rules = Bridge.GetColonySim()->skyhull().rules();
	const float Wound = FMath::Clamp(SkyhullStageSeconds(Flight, Bridge.GetBlendAlpha()) / static_cast<float>(FMath::Max(Rules.spoolSeconds, 1)), 0.0f, 1.0f);
	UShuttleSubsystem* Shuttles = GetWorld()->GetSubsystem<UShuttleSubsystem>();
	const UBuildingSubsystem* Buildings = GetWorld()->GetSubsystem<UBuildingSubsystem>();
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	for (const colony::Entity Thruster : Hull->thrusters)
	{
		const colony::ThingView* View = Snapshot.find(Thruster);
		if (!View || !Shuttles || !Buildings)
		{
			continue;
		}
		const colony::CellPos Cell{FMath::RoundToInt32(View->x - static_cast<float>(View->sizeX) * 0.5f),
			FMath::RoundToInt32(View->y - static_cast<float>(View->sizeY) * 0.5f), View->level};
		FTransform Placed;
		if (Buildings->GetPlacedTransform(View->def, Cell, View->rotation, Placed))
		{
			const FVector Back = Placed.GetRotation().RotateVector(FVector(0.0, -1.0, 0.0));
			const float HalfLong = static_cast<float>(Here->defs().get(View->def).numberAt("size", 1, 1.0)) * 50.0f;
			Shuttles->HoldJet(Placed.GetLocation() + Back * HalfLong + FVector(0.0, 0.0, 90.0), Back, 0.45f * Wound, SkyhullJetLengthCm, SkyhullJetRadiusCm);
		}
	}
	const colony::ThingView* Engine = Snapshot.find(Flight.engine);
	if (!Engine)
	{
		return;
	}
	const FVector At = Bridge.SimToWorld(Engine->x, Engine->y, 0);
	const float Radius = FMath::Max(300.0f, FMath::Sqrt(static_cast<float>(Hull->cells.size())) * 50.0f);
	if (Shuttles)
	{
		Shuttles->HoldDownwash(At, Radius, Wound * Wound);
	}
	if (USoundSubsystem* Sound = GetWorld()->GetSubsystem<USoundSubsystem>(); Sound && Bridge.GetSpeed() > 0)
	{
		Sound->HoldLoop(Film.SoundBurn, SkyhullLoopKey(Flight.id), At, 0.2f + 0.6f * Wound);
	}
	if (UShooterFeelSubsystem* Feel = GetWorld()->GetSubsystem<UShooterFeelSubsystem>(); Feel && Bridge.GetSpeed() > 0)
	{
		Feel->AddShake(0.10f * Wound, 0.1f);
	}
}

// ---- The landing spot and the window ------------------------------------------------------------------

void USkyhullSubsystem::DrawSpot(USimSubsystem& Bridge, const colony::SkyhullFlight& Flight)
{
	UGroundMarkerSubsystem* Markers = GetWorld()->GetSubsystem<UGroundMarkerSubsystem>();
	const FIntPoint Size = SkyhullSize(Flight);
	const float Radius = 50.0f * FMath::Sqrt(static_cast<float>(Size.X * Size.X + Size.Y * Size.Y));
	if (Markers && Flight.haveSpot)
	{
		Markers->Draw(TEXT("SkyhullSpot"), Bridge.SimToWorld(Flight.landX + Size.X * 0.5f, Flight.landY + Size.Y * 0.5f, 0), Radius, EGroundMarkerStyle::Friendly);
	}
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	FVector Eye;
	FVector Look;
	if (!bPickingSpot || bMouseOverUi || !PC || !PC->DeprojectMousePositionToWorld(Eye, Look))
	{
		return;
	}
	const FSimPick Pick = SimPicking::PickGroundFromRay(Bridge, Eye, Look, 0);
	if (Pick.Kind != ESimPickKind::Cell)
	{
		return;
	}
	const colony::CellPos Corner{Pick.Cell.x - Size.X / 2, Pick.Cell.y - Size.Y / 2, 0};
	const bool bFits = Bridge.GetSim()->skyhull().canLand(Flight.cells, Corner.x, Corner.y);
	if (Markers)
	{
		Markers->Draw(TEXT("SkyhullCursor"), Bridge.SimToWorld(Corner.x + Size.X * 0.5f, Corner.y + Size.Y * 0.5f, 0), Radius,
			bFits ? EGroundMarkerStyle::Friendly : EGroundMarkerStyle::Danger);
	}
	if (PC->WasInputKeyJustPressed(EKeys::LeftMouseButton))
	{
		// A spot that doesn't fit is refused by the sim, which says why.
		colony::SkyhullCommand Command;
		Command.action = "spot";
		Command.flight = Flight.id;
		Command.x = Pick.Cell.x;
		Command.y = Pick.Cell.y;
		Submit(std::move(Command));
		bPickingSpot = !bFits;
	}
	else if (PC->WasInputKeyJustPressed(EKeys::RightMouseButton) || PC->WasInputKeyJustPressed(EKeys::Escape))
	{
		bPickingSpot = false;
	}
}

void USkyhullSubsystem::DrawWindow(USimSubsystem& Bridge)
{
	const colony::Sim& Colony = *Bridge.GetColonySim();
	if (Colony.skyhullFlights().empty() && !bGone)
	{
		return;
	}
	const ImGui::FScopedContext ScopedContext;
	const ImGuiViewport* Viewport = ScopedContext ? ImGui::GetMainViewport() : nullptr;
	if (!Viewport || Viewport->Size.x <= 0.0f || Viewport->Size.y <= 0.0f)
	{
		return;
	}
	const float Scale = ColonyHud::ViewScale(Viewport);
	ColonyHud::ApplyFrameStyle(Scale);
	bMouseOverUi = ImGui::GetIO().WantCaptureMouse;
	const bool bOrders = IsOverseerActive();  // only the overseer view has a cursor to press buttons with
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x * 0.5f, Viewport->Pos.y + 84.0f * Scale), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
	ImGui::SetNextWindowSizeConstraints(ImVec2(380.0f * Scale, 0.0f), ImVec2(520.0f * Scale, Viewport->Size.y * 0.5f));
	if (ImGui::Begin("##SkyhullFlight", nullptr, ColonyHud::BoxFlags() | ImGuiWindowFlags_AlwaysAutoResize))
	{
		const colony::SkyhullRules& Rules = Colony.skyhull().rules();
		constexpr double PerSecond = static_cast<double>(colony::kStepsPerRealSecondAt1x);
		// The list may change under an order (Submit steps a paused game), so orders wait until it has been drawn.
		TArray<colony::SkyhullCommand> Orders;
		for (const colony::SkyhullFlight& Flight : Colony.skyhullFlights())
		{
			const FString Place = PlaceName(Bridge, Flight.to);
			const double In = static_cast<double>(Flight.stageSteps) / PerSecond;
			colony::SkyhullCommand Order;
			Order.flight = Flight.id;
			const FString Id = FString::Printf(TEXT("##Sky%d"), Flight.id);
			switch (Flight.stage)
			{
				case colony::SkyhullStage::Boarding:
				{
					const colony::Sim* From = Flight.fromMap < 0 ? &Colony : Colony.otherMap(Flight.fromMap);
					const colony::SkyhullReport* Hull = From ? From->skyhull().hullOf(Flight.engine) : nullptr;
					int32 Aboard = 0;
					for (const colony::Entity Pawn : Flight.boarding)
					{
						Aboard += Hull && std::find(Hull->aboard.begin(), Hull->aboard.end(), Pawn) != Hull->aboard.end() ? 1 : 0;
					}
					ColonyHud::Heading(FString::Printf(TEXT("Skyhull leaving for %s"), *Place));
					SkyhullLine(ColonyHud::TextMain(), FString::Printf(TEXT("Aboard: %d of %d. Waiting %s more at most."), Aboard,
						static_cast<int32>(Flight.boarding.size()), *SkyhullSeconds(Rules.boardSeconds - In)));
					if (bOrders)
					{
						if (ColonyHud::Button(TEXT("Leave without the rest") + Id))
						{
							Order.action = "goNow";
							Orders.Add(Order);
						}
						ImGui::SameLine();
						if (ColonyHud::Button(TEXT("Call it off") + Id))
						{
							Order.action = "cancel";
							Orders.Add(Order);
						}
					}
					break;
				}
				case colony::SkyhullStage::Spooling:
					ColonyHud::Heading(TEXT("The lift engine winds up"));
					SkyhullLine(ColonyHud::TextMain(), FString::Printf(TEXT("Lift-off in %s."), *SkyhullSeconds(Rules.spoolSeconds - In)));
					if (bOrders && ColonyHud::Button(TEXT("Call it off") + Id))
					{
						Order.action = "cancel";
						Orders.Add(Order);
					}
					break;
				case colony::SkyhullStage::Cruising:
				{
					ColonyHud::Heading(FString::Printf(TEXT("Skyhull on its way to %s"), *Place));
					const float Share = Flight.cruiseSteps > 0.0 ? FMath::Clamp(static_cast<float>(Flight.stageSteps / Flight.cruiseSteps), 0.0f, 1.0f) : 1.0f;
					ImGui::ProgressBar(Share, ImVec2(-1.0f, 0.0f), TCHAR_TO_UTF8(*SkyhullSeconds(Flight.cruiseSteps / PerSecond - In)));
					if (Flight.turnedBack)
					{
						SkyhullLine(ColonyHud::Warn(), TEXT("There was nowhere to land: it is flying back."));
					}
					break;
				}
				case colony::SkyhullStage::Hovering:
					ColonyHud::Heading(FString::Printf(TEXT("Skyhull over %s"), *Place));
					if (Flight.haveSpot)
					{
						SkyhullLine(ColonyHud::TextMain(), FString::Printf(TEXT("It lands on the marked spot in %s."), *SkyhullSeconds(Rules.hoverSeconds - In)));
					}
					else
					{
						SkyhullLine(ColonyHud::Warn(), TEXT("There is no room for it here. It keeps looking."));
					}
					if (bPickingSpot)
					{
						SkyhullLine(ColonyHud::Accent(), TEXT("Click the ground where the middle of the hull should come down. Red: it doesn't fit."));
					}
					if (bOrders)
					{
						ImGui::BeginDisabled(!Flight.haveSpot);
						if (ColonyHud::Button(TEXT("Land here") + Id, true))
						{
							Order.action = "land";
							Orders.Add(Order);
						}
						ImGui::EndDisabled();
						ImGui::SameLine();
						if (ColonyHud::Button(TEXT("Pick another spot") + Id, bPickingSpot))
						{
							bPickingSpot = !bPickingSpot;
							if (UOrdersSubsystem* Tools = bPickingSpot ? GetWorld()->GetSubsystem<UOrdersSubsystem>() : nullptr)
							{
								Tools->SetTool(EOrderTool::None);
							}
							ShowLanding(Bridge, Flight);
						}
					}
					break;
				case colony::SkyhullStage::Descending:
					ColonyHud::Heading(TEXT("The skyhull is coming down"));
					SkyhullLine(ColonyHud::TextMain(), SkyhullSeconds(Rules.descendSeconds - In));
					break;
				case colony::SkyhullStage::Gone:
					break;
			}
		}
		if (bGone)
		{
			ColonyHud::Heading(TEXT("The skyhull has left the world"));
			SkyhullLine(ColonyHud::TextMain(), TEXT("Everyone aboard is gone for good. The colony they left behind goes on."));
			if (bOrders && ColonyHud::Button(TEXT("Keep playing##SkyGone")))
			{
				bGone = false;
			}
		}
		for (const colony::SkyhullCommand& Order : Orders)
		{
			Submit(Order);
		}
	}
	ImGui::End();
}

void USkyhullSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	USimSubsystem* Bridge = GetBridge();
	const colony::Sim* Colony = Bridge ? Bridge->GetColonySim() : nullptr;
	Trips.Reset();
	if (!Colony || GSkyhullEnable.GetValueOnGameThread() == 0)
	{
		ClearStandIn();
		return;
	}
	if (SeenSim != Colony)
	{
		// A new game or a load. A flight already over its landing place is shown there at once.
		SeenSim = Colony;
		Seen.Reset();
		ClearStandIn();
		bPlanning = bPickingSpot = bHoverPlaced = bGone = false;
		PlanBuilding = PlanPilot = colony::kNoEntity;
		LastGround = FVector::ZeroVector;
	}
	ReadFilm(*Bridge);
	if (bPlanning)
	{
		// Closing the world map any other way ends the choosing.
		const UWorldScreenSubsystem* Screen = GetWorld()->GetSubsystem<UWorldScreenSubsystem>();
		const bool bOpen = Screen && Screen->IsOpen();
		bPlanningSeenOpen = bPlanningSeenOpen || bOpen;
		bPlanning = bOpen || !bPlanningSeenOpen;
	}
	const int32 Home = Colony->world() ? Colony->world()->startTile() : -1;
	bool bDrawn = false;
	bool bHovering = false;
	TArray<int32> Alive;
	// Copied: showing another map or an order may change the list.
	TArray<int32> Ids;
	for (const colony::SkyhullFlight& Flight : Colony->skyhullFlights())
	{
		Ids.Add(Flight.id);
	}
	for (const int32 Id : Ids)
	{
		const std::vector<colony::SkyhullFlight>& Flights = Colony->skyhullFlights();
		const auto Found = std::find_if(Flights.begin(), Flights.end(), [Id](const colony::SkyhullFlight& One) { return One.id == Id; });
		if (Found == Flights.end())
		{
			continue;
		}
		const colony::SkyhullFlight& Flight = *Found;
		Alive.Add(Id);
		const FSeen* Before = Seen.Find(Id);
		const bool bNewStage = !Before || Before->Stage != Flight.stage;
		Seen.FindOrAdd(Id).Stage = Flight.stage;
		if (bNewStage && (Flight.stage == colony::SkyhullStage::Hovering || (!Before && Flight.stage == colony::SkyhullStage::Descending)))
		{
			ShowLanding(*Bridge, Flight);
		}
		if (Flight.stage == colony::SkyhullStage::Cruising)
		{
			FWorldTrip& Trip = Trips.AddDefaulted_GetRef();
			Trip.FromTile = Flight.fromMap < 0 ? Home : Flight.fromMap;
			Trip.ToTile = Flight.to;
			Trip.Share = Flight.cruiseSteps > 0.0 ? FMath::Clamp(static_cast<float>(Flight.stageSteps / Flight.cruiseSteps), 0.0f, 1.0f) : 1.0f;
		}
		if (Flight.stage == colony::SkyhullStage::Spooling)
		{
			DrawSpooling(*Bridge, Flight, DeltaTime);
		}
		else if (!bDrawn && Flight.stage != colony::SkyhullStage::Boarding && Flight.stage != colony::SkyhullStage::Gone)
		{
			DrawFlight(*Bridge, Flight, DeltaTime);  // one stand-in at a time: a second hull in the same sky waits
			bDrawn = StandIn.Actor != nullptr;
		}
		if (Flight.stage == colony::SkyhullStage::Hovering)
		{
			bHovering = true;
			const int32 Viewed = Bridge->GetSim() != Colony ? Bridge->GetViewedTile() : -1;
			if (IsOverseerActive() && Viewed == Flight.atMap)
			{
				DrawSpot(*Bridge, Flight);
			}
		}
	}
	bPickingSpot = bPickingSpot && bHovering;
	for (auto It = Seen.CreateIterator(); It; ++It)
	{
		if (!Alive.Contains(It.Key()))
		{
			It.RemoveCurrent();
		}
	}
	if (StandIn.Actor && !Alive.Contains(StandIn.Flight))
	{
		ClearStandIn();  // it is down: the real buildings stand there now
	}
	const IConsoleVariable* ShowUi = IConsoleManager::Get().FindConsoleVariable(TEXT("Overseer.UI"));
	if (!Bridge->IsTitleBackdrop() && (!ShowUi || ShowUi->GetInt() != 0))
	{
		DrawWindow(*Bridge);
	}
}
