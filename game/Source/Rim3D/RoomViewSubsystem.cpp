#include "RoomViewSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

#include "LevelsSubsystem.h"
#include "OverseerSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"
#include "WetnessShared.h"

#include "ColonySim/Map.h"
#include "ColonySim/PitchedRoofs.h"
#include "ColonySim/RoomView.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

namespace
{
	TAutoConsoleVariable<int32> GRoomViewEnable(TEXT("RoomView.Enable"), 1,
		TEXT("1: the roof and the walls in the way go while somebody is inside, 0: they stay."), ECVF_Default);

	constexpr double RoomViewLookSeconds = 0.1;
	// The camera has to be this far over or under the ceiling for the building to open or close (cm).
	constexpr double RoomViewOpenCm = -25.0;
	constexpr double RoomViewCloseCm = -60.0;
	// A wall stays down this long after it was last in the way, and takes this long to sink or rise.
	constexpr double RoomViewHoldSeconds = 0.4;
	constexpr float RoomViewSinkSeconds = 0.18f;
	constexpr float RoomViewSillCm = 5.0f;
	constexpr float RoomViewFrameCm = 45.0f;
	constexpr float RoomViewCapCm = 4.0f;
	constexpr float RoomViewCapOverCm = 3.0f;
	// A wall built or broken shows in the low walls this much later: UBuildingSubsystem has read it by then.
	constexpr double RoomViewSettleSeconds = 0.2;

	const TCHAR* const RoomViewCapPath = TEXT("/Game/Rim3D/Generated/Surfaces/MI_Surface_roof_timber.MI_Surface_roof_timber");
}

bool URoomViewSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId URoomViewSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URoomViewSubsystem, STATGROUP_Tickables);
}

void URoomViewSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Bridge = Collection.InitializeDependency<USimSubsystem>();
}

void URoomViewSubsystem::Deinitialize()
{
	Teardown();
	Super::Deinitialize();
}

void URoomViewSubsystem::Teardown()
{
	if (Holder)
	{
		Holder->Destroy();
	}
	Holder = nullptr;
	// The walls we had sunk are drawn whole again: the next map's walls can have the same ids.
	if (UBuildingSubsystem* const Buildings = GetWorld() ? GetWorld()->GetSubsystem<UBuildingSubsystem>() : nullptr)
	{
		Buildings->SetCutThings(TSet<uint32>());
	}
	Kept.Reset();
	LowLayers.Reset();
	SunkLayers.Reset();
	Sunk.Reset();
	OpenFor.Reset();
	OpenSignature = 0;
	bOpen = false;
	LowLevel = -1;
	LowSeen = 0;
	LowDrawn = 0;
	LowWalls = 0;
	BuiltSim = nullptr;
	BuiltGeneration = -1;
}

bool URoomViewSubsystem::MakeHolder()
{
	if (Holder)
	{
		return true;
	}
	Box = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!CapMaterial)
	{
		if (UMaterialInterface* Timber = LoadObject<UMaterialInterface>(nullptr, RoomViewCapPath, nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			// Darker than any wall, so the cut line reads from above.
			UMaterialInstanceDynamic* Cap = UMaterialInstanceDynamic::Create(Timber, this);
			Cap->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.4f, 0.36f, 0.32f));
			CapMaterial = Cap;
		}
		else
		{
			CapMaterial = WetnessShared::LoadSolidMaterial();
		}
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Holder = Box ? GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), Bridge->GetWorldOrigin(), FRotator::ZeroRotator, Params) : nullptr;
	if (!Holder)
	{
		return false;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("RoomViewRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	Root->SetWorldLocation(Bridge->GetWorldOrigin());
	return true;
}

void URoomViewSubsystem::AddStub(const UBuildingSubsystem::FWallStub& Stub, float HeightCm, FBoxes& Boxes) const
{
	UMaterialInterface* const Side = Stub.Surface ? Stub.Surface : CapMaterial.Get();
	// One layer of the wall from `Low` to `High`: a straight run in one box, else a post with an arm to each side and corner.
	const auto Layer = [&](UMaterialInterface* Material, double Width, double Low, double High)
	{
		if (High - Low < 0.5)
		{
			return;
		}
		TArray<FTransform>& Into = Boxes.FindOrAdd(Material);
		const auto Add = [&](double X, double Y, double SizeX, double SizeY, double Yaw)
		{
			// The engine's cube is 1 m, its origin in its middle.
			Into.Add(FTransform(FRotator(0.0, Yaw, 0.0), Stub.Foot + FVector(X, Y, (Low + High) * 0.5), FVector(SizeX, SizeY, High - Low) * 0.01));
		};
		if (Stub.Link == 5)
		{
			Add(0.0, 0.0, Width, 100.0, 0.0);
			return;
		}
		if (Stub.Link == 10)
		{
			Add(0.0, 0.0, 100.0, Width, 0.0);
			return;
		}
		Add(0.0, 0.0, Width, Width, (Stub.Link & 15) == 0 && (Stub.Link & 240) != 0 ? 45.0 : 0.0);
		const double Arm = 50.0 - Width * 0.5;
		const double Middle = Width * 0.5 + Arm * 0.5;
		if (Stub.Link & 1) { Add(0.0, Middle, Width, Arm, 0.0); }
		if (Stub.Link & 2) { Add(Middle, 0.0, Arm, Width, 0.0); }
		if (Stub.Link & 4) { Add(0.0, -Middle, Width, Arm, 0.0); }
		if (Stub.Link & 8) { Add(-Middle, 0.0, Arm, Width, 0.0); }
		constexpr double Diagonal = 70.711;
		if (Stub.Link & 16) { Add(25.0, 25.0, Diagonal, Width, 45.0); }
		if (Stub.Link & 32) { Add(25.0, -25.0, Diagonal, Width, -45.0); }
		if (Stub.Link & 64) { Add(-25.0, -25.0, Diagonal, Width, 45.0); }
		if (Stub.Link & 128) { Add(-25.0, 25.0, Diagonal, Width, -45.0); }
	};
	const double Top = HeightCm;
	const double Width = Stub.ThicknessCm;
	if (!Stub.bBuilt)
	{
		Layer(Side, Width, 0.0, FMath::Min(Top, static_cast<double>(RoomViewFrameCm)));
		return;
	}
	const double Cap = FMath::Min(static_cast<double>(RoomViewCapCm), Top);
	Layer(Side, Width, 0.0, Top - Cap);
	Layer(CapMaterial, Width + RoomViewCapOverCm, Top - Cap, Top);
}

void URoomViewSubsystem::Draw(TMap<UMaterialInterface*, FLayer>& Layers, const FBoxes& Boxes)
{
	for (TPair<UMaterialInterface*, FLayer>& Pair : Layers)
	{
		if (Pair.Value.Component && !Boxes.Contains(Pair.Key))
		{
			Pair.Value.Diff.Apply(*Pair.Value.Component, TArray<FTransform>());
		}
	}
	for (const TPair<UMaterialInterface*, TArray<FTransform>>& Pair : Boxes)
	{
		FLayer& Layer = Layers.FindOrAdd(Pair.Key);
		if (!Layer.Component)
		{
			Kept.AddUnique(Pair.Key);
			UInstancedStaticMeshComponent* Made = NewObject<UInstancedStaticMeshComponent>(Holder);
			Made->SetStaticMesh(Box);
			Made->SetMaterial(0, Pair.Key);
			WetnessShared::MarkBasePiece(Made);
			Made->SetMobility(EComponentMobility::Movable);
			Made->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Made->SetCanEverAffectNavigation(false);
			Made->SetupAttachment(Holder->GetRootComponent());
			Made->RegisterComponent();
			Layer.Component = Made;
		}
		Layer.Diff.Apply(*Layer.Component, Pair.Value);
	}
}

void URoomViewSubsystem::OpenAround(const TArray<colony::CellPos>& Cells)
{
	ULevelsSubsystem* Levels = GetWorld()->GetSubsystem<ULevelsSubsystem>();
	if (!Levels)
	{
		return;
	}
	const colony::Map& Map = BuiltSim->map();
	const uint64 Signature = Cells.IsEmpty() ? 0 : 1 + Map.upperFloorChanges() * 1000003ULL + Map.buildingChanges() * 31ULL + Bridge->GetCurrentSnapshot().roofChanges * 7ULL;
	// ULevelsSubsystem closes the house by itself when a new game starts: then it is opened again.
	if (Signature == OpenSignature && Cells == OpenFor && Levels->GetOpenedSerial() == OpenedSerial)
	{
		return;
	}
	// Walking about in the same house changes nothing.
	const bool bSameHouse = Signature == OpenSignature && Cells.Num() == 1 && OpenFor.Num() == 1 && Cells[0].level == OpenFor[0].level &&
		Levels->IsOpened(Cells[0].y * Map.width() + Cells[0].x, Cells[0].level + 1);
	OpenSignature = Signature;
	OpenFor = Cells;
	if (bSameHouse)
	{
		return;
	}
	TSet<int32> Columns;
	for (const colony::CellPos& Cell : Cells)
	{
		// People in one house share its cells: once is enough.
		if (Cell.level != Cells[0].level || Columns.Contains(Cell.y * Map.width() + Cell.x))
		{
			continue;
		}
		for (const colony::CellPos& Each : colony::buildingAround(Map, BuiltSim->pitchedRoofs(), Cell))
		{
			Columns.Add(Each.y * Map.width() + Each.x);
		}
	}
	Levels->SetOpened(Cells.IsEmpty() ? -1 : Cells[0].level, Columns);
	OpenedSerial = Levels->GetOpenedSerial();
}

void URoomViewSubsystem::Look(double Now)
{
	UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	UBuildingSubsystem* Buildings = GetWorld()->GetSubsystem<UBuildingSubsystem>();
	const colony::Map& Map = BuiltSim->map();
	const colony::Snapshot& Snapshot = Bridge->GetCurrentSnapshot();
	TArray<colony::CellPos> Inside;
	if (GRoomViewEnable.GetValueOnGameThread() == 0)
	{
		bOpen = false;
	}
	else if (Overseer && Overseer->IsOverseerCamera())
	{
		bOpen = false;
		if (Overseer->AreRoofsShown())
		{
			// sneed 2026-12-06: "when a pawn is in a room you can see inside it".
			TArray<colony::Entity> Picked;
			Overseer->GetSelectedThings(Picked);
			for (const colony::Entity Thing : Picked)
			{
				const colony::ThingView* View = Snapshot.find(Thing);
				const colony::CellPos Cell = View ? colony::CellPos{FMath::FloorToInt32(View->x), FMath::FloorToInt32(View->y), View->level} : colony::CellPos{-1, -1, 0};
				if (View && View->category == colony::ThingCategory::Pawn && colony::coveredOver(Map, Cell))
				{
					Inside.AddUnique(Cell);
				}
			}
		}
	}
	else if (Protagonist && Protagonist->IsDirectMode())
	{
		const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0);
		const colony::ThingView* Me = Snapshot.find(Protagonist->GetControlled());
		FVector Feet;
		if (Camera && Me && Bridge->GetBlendedLocation(Me->id, Feet))
		{
			const FVector Origin = Bridge->GetWorldOrigin();
			const FVector Eye = Camera->GetCameraLocation();
			const colony::CellPos Cell{FMath::FloorToInt32(Me->x), FMath::FloorToInt32(Me->y), Me->level};
			if (colony::coveredOver(Map, Cell))
			{
				const double Over = Eye.Z - (Origin.Z + (Map.heightAt(Me->x, Me->y, Me->level) + colony::Map::kLevelHeightM) * 100.0);
				bOpen = Over > (bOpen ? RoomViewCloseCm : RoomViewOpenCm);
				if (bOpen)
				{
					Inside.Add(Cell);
				}
				// The walls in the way, roof or no roof.
				const auto Metres = [&Origin](const FVector& P)
				{
					const FVector M = (P - Origin) * 0.01;
					return colony::RoomEye{static_cast<float>(M.X), static_cast<float>(M.Y), static_cast<float>(M.Z)};
				};
				TSet<int32> Columns;
				for (const colony::CellPos& Wall : colony::wallsBetween(Map, BuiltSim->pitchedRoofs(), Metres(Eye), Metres(Feet), Me->level))
				{
					Columns.Add(Wall.y * Map.width() + Wall.x);
				}
				TArray<UBuildingSubsystem::FWallStub> Stubs;
				if (Buildings && !Columns.IsEmpty())
				{
					Buildings->GatherWallStubs(Me->level, &Columns, Stubs);
				}
				for (const UBuildingSubsystem::FWallStub& Stub : Stubs)
				{
					if (Stub.bBuilt)
					{
						const uint32 Id = static_cast<uint32>(entt::to_integral(Stub.Thing));
						const bool bNew = !Sunk.Contains(Id);
						FSunk& Down = Sunk.FindOrAdd(Id);
						Down.Stub = Stub;
						Down.HeightCm = bNew ? Stub.HeightCm : Down.HeightCm;
						Down.LastInWay = Now;
						Down.GoingFrames = 0;
					}
				}
			}
			else
			{
				bOpen = false;
			}
		}
	}
	else
	{
		bOpen = false;
	}
	OpenAround(Inside);
}

void URoomViewSubsystem::StepSunk(double Now, float DeltaTime)
{
	UBuildingSubsystem* Buildings = GetWorld()->GetSubsystem<UBuildingSubsystem>();
	if (!Buildings || (Sunk.IsEmpty() && SunkLayers.IsEmpty()))
	{
		return;
	}
	const colony::Snapshot& Snapshot = Bridge->GetCurrentSnapshot();
	TSet<uint32> CutIds;
	TSet<FIntPoint> CutCells;
	FBoxes Boxes;
	int32 Level = 0;
	for (auto It = Sunk.CreateIterator(); It; ++It)
	{
		FSunk& Down = It.Value();
		if (!Snapshot.find(Down.Stub.Thing) || Down.GoingFrames > 2)
		{
			It.RemoveCurrent();  // broken, or whole again for a moment already
			continue;
		}
		const float Low = Down.Stub.bDoor ? RoomViewSillCm : ULevelsSubsystem::LowWallCm;
		const bool bInWay = Now - Down.LastInWay < RoomViewHoldSeconds;
		const float Speed = (Down.Stub.HeightCm - Low) / RoomViewSinkSeconds;
		Down.HeightCm = FMath::FInterpConstantTo(Down.HeightCm, bInWay ? Low : Down.Stub.HeightCm, DeltaTime, Speed);
		if (!bInWay && Down.HeightCm >= Down.Stub.HeightCm - 0.5f)
		{
			++Down.GoingFrames;
		}
		else
		{
			CutIds.Add(It.Key());
			CutCells.Add(FIntPoint(Down.Stub.Cell.x, Down.Stub.Cell.y));
			Level = Down.Stub.Cell.level;
		}
		AddStub(Down.Stub, Down.HeightCm, Boxes);
	}
	if (!CutCells.IsEmpty())
	{
		// What hangs on those walls goes with them.
		for (const colony::ThingView& View : Snapshot.things)
		{
			if (View.category != colony::ThingCategory::Building || View.level != Level || !Buildings->IsHungOnWall(View.def))
			{
				continue;
			}
			const FIntPoint Cell(FMath::FloorToInt32(View.x), FMath::FloorToInt32(View.y));
			if (CutCells.Contains(Cell + FIntPoint(1, 0)) || CutCells.Contains(Cell + FIntPoint(-1, 0)) || CutCells.Contains(Cell + FIntPoint(0, 1)) ||
				CutCells.Contains(Cell + FIntPoint(0, -1)))
			{
				CutIds.Add(static_cast<uint32>(entt::to_integral(View.id)));
			}
		}
	}
	Buildings->SetCutThings(CutIds);
	Draw(SunkLayers, Boxes);
}

void URoomViewSubsystem::DrawLowWalls(double Now)
{
	const ULevelsSubsystem* Levels = GetWorld()->GetSubsystem<ULevelsSubsystem>();
	UBuildingSubsystem* Buildings = GetWorld()->GetSubsystem<UBuildingSubsystem>();
	const int32 Level = Levels && Buildings && Buildings->IsBuilt() ? Levels->GetLowWallsLevel() : -1;
	if (Level != LowLevel)
	{
		LowLevel = Level;
		LowDrawn = 0;
		LowSeenAt = 0.0;  // at once
		if (Level < 0)
		{
			LowWalls = 0;
			Draw(LowLayers, FBoxes());
		}
	}
	if (Level < 0)
	{
		return;
	}
	const colony::Map& Map = BuiltSim->map();
	const uint64 Seen = 1 + Map.buildingChanges() * 31ULL + Map.levelledCorners().size() + (static_cast<uint64>(Buildings->GetStats().Frames) << 40);
	if (Seen != LowSeen)
	{
		LowSeen = Seen;
		LowSeenAt = LowDrawn == 0 ? 0.0 : Now;
	}
	if (LowSeen == LowDrawn || Now - LowSeenAt < RoomViewSettleSeconds)
	{
		return;
	}
	LowDrawn = LowSeen;
	TArray<UBuildingSubsystem::FWallStub> Stubs;
	Buildings->GatherWallStubs(Level, nullptr, Stubs);
	FBoxes Boxes;
	for (const UBuildingSubsystem::FWallStub& Stub : Stubs)
	{
		AddStub(Stub, ULevelsSubsystem::LowWallCm, Boxes);
	}
	LowWalls = Stubs.Num();
	Draw(LowLayers, Boxes);
}

void URoomViewSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	USimSubsystem* Sim = Bridge.Get();
	if (!Sim || !Sim->GetSim() || !GetWorld())
	{
		if (BuiltSim)
		{
			Teardown();
		}
		return;
	}
	if (BuiltSim != Sim->GetSim() || BuiltGeneration != Sim->GetSimGeneration())
	{
		Teardown();
		BuiltSim = Sim->GetSim();
		BuiltGeneration = Sim->GetSimGeneration();
	}
	if (!MakeHolder())
	{
		return;
	}
	if (!Holder->GetActorLocation().Equals(Sim->GetWorldOrigin(), 0.01))
	{
		Holder->SetActorLocation(Sim->GetWorldOrigin());
	}
	const double Now = FPlatformTime::Seconds();
	if (Now - LastLook >= RoomViewLookSeconds)
	{
		LastLook = Now;
		Look(Now);
	}
	StepSunk(Now, DeltaTime);
	DrawLowWalls(Now);
}
