#include "PitchedRoofSubsystem.h"

#include "JoinedPictures.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

#include "FrameCost.h"
#include "BuildingSubsystem.h"
#include "LevelsSubsystem.h"
#include "OverseerSubsystem.h"
#include "RoofLookSubsystem.h"
#include "SimSubsystem.h"
#include "TerrainSubsystem.h"

#include "ColonySim/Construction.h"
#include "ColonySim/Map.h"
#include "ColonySim/PitchedRoofs.h"
#include "ColonySim/RoofShell.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

namespace
{
	TAutoConsoleVariable<int32> GPitchedRoofsEnable(
		TEXT("PitchedRoofs.Enable"), 1, TEXT("1 draws slanted roofs (wood shingles, terracotta tiles), 0 draws none."), ECVF_Default);

	// The roof stands this far over the sim's ceiling height: on the ceiling as it is drawn (ULevelsSubsystem).
	constexpr float PrLiftM = 0.02f;
	// A wall built or broken somewhere is looked at this often at most, not every step of a battle.
	constexpr double PrLookSeconds = 0.25;

	uint64 PrMix(uint64 Seed, uint64 Value)
	{
		Value += 0x9E3779B97F4A7C15ULL + (Seed << 6) + (Seed >> 2);
		Value = (Value ^ (Value >> 30)) * 0xBF58476D1CE4E5B9ULL;
		Value = (Value ^ (Value >> 27)) * 0x94D049BB133111EBULL;
		return Seed ^ Value ^ (Value >> 31);
	}
}

bool UPitchedRoofSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UPitchedRoofSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPitchedRoofSubsystem, STATGROUP_Tickables);
}

void UPitchedRoofSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Bridge = Collection.InitializeDependency<USimSubsystem>();
}

void UPitchedRoofSubsystem::Deinitialize()
{
	Teardown();
	Super::Deinitialize();
}

void UPitchedRoofSubsystem::Teardown()
{
	if (DrawActor)
	{
		JoinedPictures::Leave(DrawActor, BuiltGeneration);  // stays to be seen from a joined tile
	}
	DrawActor = nullptr;
	Roofs.Reset();
	BuiltSim = nullptr;
	BuiltGeneration = -1;
	RoofChanges = ~0ULL;
	OtherChanges = ~0ULL;
	ShownTop = -2;
	TilesDrawn = 0;
}

bool UPitchedRoofSubsystem::WantRoofs() const
{
	if (const UTerrainSubsystem* Terrain = GetWorld() ? GetWorld()->GetSubsystem<UTerrainSubsystem>() : nullptr; Terrain && Terrain->IsBuilt())
	{
		return Terrain->AreRoofsShown();
	}
	const UOverseerSubsystem* Overseer = GetWorld() ? GetWorld()->GetSubsystem<UOverseerSubsystem>() : nullptr;
	return !(Overseer && Overseer->IsOverseerCamera()) || Overseer->AreRoofsShown();
}

UMaterialInterface* UPitchedRoofSubsystem::SideOf(const colony::PitchedRoof& Roof, FString& OutSheet, double& OutMetres) const
{
	UBuildingSubsystem* Buildings = GetWorld()->GetSubsystem<UBuildingSubsystem>();
	const colony::Map& Map = BuiltSim->map();
	const entt::registry& Reg = BuiltSim->things().registry();
	const colony::CellRect& R = Roof.rect;
	for (int32 Y = R.minY - 1; Buildings && Y <= R.minY + R.sizeY; ++Y)
	{
		for (int32 X = R.minX - 1; X <= R.minX + R.sizeX; ++X)
		{
			const colony::CellPos Under{X, Y, R.level - 1};
			if (!BuiltSim->pitchedRoofs().wallAt(Under))
			{
				continue;
			}
			const colony::Entity WallThing = Map.buildingAt(Under);
			const colony::Thing& Wall = Reg.get<colony::Thing>(WallThing);
			if (!BuiltSim->defs().get(Wall.def).has("visual.link"))
			{
				continue;  // a door or a column
			}
			const colony::BuiltOf* const Made = Reg.try_get<colony::BuiltOf>(WallThing);
			if (UMaterialInterface* Surface = Buildings->GetWallSurface(Wall.def, Made ? Made->stuff : colony::DefId{}))
			{
				const colony::Def& Look = BuiltSim->defs().get(Wall.def);
				OutSheet = UTF8_TO_TCHAR(Look.text("visual.roofSheet").c_str());
				// A wall in another finish: its gable is the same brick or board, whose picture spans 4 m (tools/presets/finishes.py).
				const std::string Finish = Look.text("visual.finish.FT_Render");
				if (UMaterialInterface* Own = Finish.empty() ? nullptr : LoadObject<UMaterialInterface>(nullptr, UTF8_TO_TCHAR(Finish.c_str()), nullptr, LOAD_NoWarn | LOAD_Quiet))
				{
					OutMetres = 4.0;
					return Own;
				}
				return Surface;
			}
		}
	}
	return nullptr;
}

void UPitchedRoofSubsystem::Rebuild()
{
	USimSubsystem* Sim = Bridge.Get();
	URoofLookSubsystem* Look = GetWorld()->GetSubsystem<URoofLookSubsystem>();
	if (!Sim || !Look)
	{
		return;
	}
	const colony::Map& Map = BuiltSim->map();
	const colony::PitchedRoofs& All = BuiltSim->pitchedRoofs();
	if (!DrawActor)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		BuiltOrigin = Sim->GetWorldOrigin();
		DrawActor = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), BuiltOrigin, FRotator::ZeroRotator, Params);
		USceneComponent* Root = NewObject<USceneComponent>(DrawActor, TEXT("PitchedRoofsRoot"));
		DrawActor->SetRootComponent(Root);
		Root->RegisterComponent();
		Root->SetWorldLocation(BuiltOrigin);
#if WITH_EDITOR
		DrawActor->SetActorLabel(TEXT("PitchedRoofs"));
#endif
	}
	for (TPair<int32, FRoof>& Pair : Roofs)
	{
		Pair.Value.bSeen = false;
	}
	bool bChanged = false;
	for (const colony::PitchedRoof& Roof : All.roofs())
	{
		const colony::RoofPitchedInput In = All.shellOf(Roof);
		int32 Tiles = 0;
		uint64 Signature = PrMix(static_cast<uint64>(In.cover.slot) + 7, (static_cast<uint64>(Roof.rect.level) << 40) + (In.pitch.shed ? 100U : 0U) + static_cast<uint64>(In.pitch.shedUp));
		Signature = PrMix(Signature, (static_cast<uint64>(static_cast<uint32>(In.grid.minX)) << 32) + static_cast<uint32>(In.grid.minY));
		TArray<int32> Cells;
		for (int32 Y = In.grid.minY; Y < In.grid.minY + In.grid.sizeY; ++Y)
		{
			for (int32 X = In.grid.minX; X < In.grid.minX + In.grid.sizeX; ++X)
			{
				const uint8 Bits = In.grid.at(X, Y);
				const bool bHere = (Bits & colony::RoofCell::kCovered) != 0 && (Bits & colony::RoofCell::kMissing) == 0;
				if (bHere)
				{
					++Tiles;
					Cells.Add(Y * Map.width() + X);
				}
				const int32 Cm = bHere ? FMath::RoundToInt32(Map.groundHeight(FMath::Clamp(X, 0, Map.width() - 1), FMath::Clamp(Y, 0, Map.height() - 1)) * 100.0f) : 0;
				Signature = PrMix(Signature, (static_cast<uint64>(static_cast<uint32>(Cm)) << 8) + Bits);
			}
		}
		if (Tiles == 0)
		{
			continue;  // only planned so far
		}
		FString Sheet;
		double SideMetres = 0.0;
		UMaterialInterface* const Side = SideOf(Roof, Sheet, SideMetres);
		Signature = PrMix(Signature, static_cast<uint64>(reinterpret_cast<UPTRINT>(Side)));
		Signature = PrMix(Signature, static_cast<uint64>(GetTypeHash(Sheet)));
		FRoof& Drawn = Roofs.FindOrAdd(Roof.id);
		Drawn.bSeen = true;
		if (Drawn.Body && Drawn.Signature == Signature)
		{
			continue;
		}
		bChanged = true;
		++Rebuilds;
		Drawn.Signature = Signature;
		Drawn.Level = Roof.rect.level;
		Drawn.Tiles = Tiles;
		Drawn.Cells = MoveTemp(Cells);
		if (!Drawn.Body)
		{
			Drawn.Body = URoofLookSubsystem::MakeMesh(DrawActor, false);
			// Taken off to look inside, it still shades what is under it.
			Drawn.Body->bCastHiddenShadow = true;
			Drawn.Body->bAffectIndirectLightingWhileHidden = true;
			Drawn.Trim = URoofLookSubsystem::MakeMesh(DrawActor, true);
		}
		colony::RoofMesh Shape;
		const int32 Level = Roof.rect.level;
		colony::buildPitchedRoof(In, [&Map, Level](float X, float Y) { return Map.heightAt(X, Y, Level) + PrLiftM; }, Shape);
		Look->Apply(Drawn.Body, Shape.body, Side, Sheet, SideMetres);
		Look->Apply(Drawn.Trim, Shape.trim, Side, Sheet, SideMetres);
	}
	TilesDrawn = 0;
	for (auto It = Roofs.CreateIterator(); It; ++It)
	{
		if (!It.Value().bSeen)
		{
			for (UProceduralMeshComponent* Gone : {It.Value().Body, It.Value().Trim})
			{
				if (Gone)
				{
					Gone->DestroyComponent();
				}
			}
			It.RemoveCurrent();
			continue;
		}
		TilesDrawn += It.Value().Tiles;
	}
	if (bChanged)
	{
		ApplyVisibility(true);
	}
}

void UPitchedRoofSubsystem::ApplyVisibility(bool bForce)
{
	const ULevelsSubsystem* Levels = GetWorld()->GetSubsystem<ULevelsSubsystem>();
	const int32 Top = ULevelsSubsystem::TopShownLevel(GetWorld());
	const uint32 Opened = Levels ? Levels->GetOpenedSerial() : 0;
	const bool bRoofs = WantRoofs();
	if (!bForce && Top == ShownTop && bRoofs == bRoofsShown && Opened == ShownOpened)
	{
		return;
	}
	ShownTop = Top;
	bRoofsShown = bRoofs;
	ShownOpened = Opened;
	for (TPair<int32, FRoof>& Pair : Roofs)
	{
		FRoof& Roof = Pair.Value;
		if (!Roof.Body || !Roof.Trim)
		{
			continue;
		}
		// The roof stands on a ceiling of its level and rises into the one above: shown with that level's floors.
		const bool bShow = bRoofs && ULevelsSubsystem::IsLevelUnderCut(Roof.Level, Top);
		const bool bOff = bShow && Levels && Levels->HasOpened() && Roof.Cells.ContainsByPredicate([Levels, &Roof](int32 Cell) { return Levels->IsOpened(Cell, Roof.Level); });
		Roof.Body->SetVisibility(bShow);
		Roof.Body->SetHiddenInGame(bOff);
		Roof.Trim->SetVisibility(bShow && !bOff);
	}
}

void UPitchedRoofSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("pitched roof");
	Super::Tick(DeltaTime);
	USimSubsystem* Sim = Bridge.Get();
	if (!Sim || !Sim->GetSim() || GPitchedRoofsEnable.GetValueOnGameThread() == 0 || !GetWorld())
	{
		if (DrawActor)
		{
			Teardown();
		}
		return;
	}
	const colony::Sim& Core = *Sim->GetSim();
	if (BuiltSim != &Core || BuiltGeneration != Sim->GetSimGeneration())
	{
		Teardown();
		BuiltSim = &Core;
		BuiltGeneration = Sim->GetSimGeneration();
	}
	// The sides are in the walls' own surfaces: those come first.
	const UBuildingSubsystem* Buildings = GetWorld()->GetSubsystem<UBuildingSubsystem>();
	if (Buildings && !Buildings->IsBuilt() && Roofs.IsEmpty())
	{
		return;
	}
	const uint64 Own = Core.pitchedRoofs().changes();
	const uint64 Other = Core.map().buildingChanges() * 31ULL + Core.map().upperFloorChanges();
	if (Core.pitchedRoofs().roofs().empty() && Roofs.IsEmpty())
	{
		RoofChanges = Own;
		OtherChanges = Other;
		return;
	}
	const double Now = FPlatformTime::Seconds();
	if (Own != RoofChanges || (Other != OtherChanges && Now - LastLook >= PrLookSeconds))
	{
		RoofChanges = Own;
		OtherChanges = Other;
		LastLook = Now;
		Rebuild();
	}
	if (DrawActor && Sim->GetWorldOrigin() != BuiltOrigin)
	{
		BuiltOrigin = Sim->GetWorldOrigin();
		DrawActor->SetActorLocation(BuiltOrigin);
	}
	ApplyVisibility(false);
}
