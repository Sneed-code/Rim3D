#include "LevelsSubsystem.h"

#include "JoinedPictures.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "ProceduralMeshComponent.h"

#include "FinishShared.h"
#include "FrameCost.h"
#include "OverseerSubsystem.h"
#include "RoofLookSubsystem.h"
#include "SimSubsystem.h"
#include "TerrainDraw.h"
#include "TerrainSubsystem.h"
#include "WetnessShared.h"

#include "ColonySim/Defs.h"
#include "ColonySim/LairLife.h"
#include "ColonySim/GlassHouses.h"
#include "ColonySim/Map.h"
#include "ColonySim/PitchedRoofs.h"
#include "ColonySim/RoofShell.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

namespace
{
	TAutoConsoleVariable<int32> GLevelsEnable(
		TEXT("Levels.Enable"), 1, TEXT("1 draws the upper floors and the roofs of upper rooms, 0 draws none."), ECVF_Default);

	FAutoConsoleCommandWithWorldAndArgs GLevelsViewCommand(
		TEXT("Levels.View"), TEXT("Levels.View N: the level the overseer looks at (0 the ground to 3, 4 the floating rocks); the levels above it are cut away."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (ULevelsSubsystem* Levels = World ? World->GetSubsystem<ULevelsSubsystem>() : nullptr; Levels && Args.Num() > 0)
			{
				Levels->SetViewLevel(FCString::Atoi(*Args[0]));
			}
		}));


	// Every level that can have floors.
	constexpr int32 LvlLevels = colony::Map::kAllLevels;

	// The floor's top is a hair over the sim's floor height, so it covers the tops of the 3 m walls under it instead of
	// flickering with them; a room's roof lies a little higher and thinner, on the walls.
	constexpr double LvlFloorLiftCm = 2.0;
	constexpr float LvlFloorThicknessM = 0.2f;
	constexpr float LvlRoofThicknessM = 0.12f;

	// More bits of a cell, beside colony::RoofCell's.
	constexpr uint8 LvlOpened = 32;     // off, to look into the building under it
	constexpr uint8 LvlStairwell = 64;  // no floor over stairs
	constexpr uint8 LvlRoofCells = colony::RoofCell::kCovered | colony::RoofCell::kOther;

	// A wall built or broken somewhere is looked at this often at most, not every step of a battle.
	constexpr double LvlLookSeconds = 0.25;

	uint64 LvlMix(uint64 Value)
	{
		Value += 0x9E3779B97F4A7C15ULL;
		Value = (Value ^ (Value >> 30)) * 0xBF58476D1CE4E5B9ULL;
		Value = (Value ^ (Value >> 27)) * 0x94D049BB133111EBULL;
		return Value ^ (Value >> 31);
	}
}

bool ULevelsSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId ULevelsSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULevelsSubsystem, STATGROUP_Tickables);
}

void ULevelsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Bridge = Collection.InitializeDependency<USimSubsystem>();
}

void ULevelsSubsystem::Deinitialize()
{
	DrawActor = nullptr;
	Chunks.Reset();
	Super::Deinitialize();
}

void ULevelsSubsystem::SetViewLevel(int32 Level)
{
	// Under the ground there is the insect lair, once somebody has been down there; from it one step up is the ground again.
	const USimSubsystem* Source = GetWorld() ? GetWorld()->GetSubsystem<USimSubsystem>() : nullptr;
	const colony::Sim* Now = Source ? Source->GetSim() : nullptr;
	const bool bLair = Now && Now->map().hasDeepLevel() && Now->lair().state().entered;
	if (Level == colony::Map::kDeepLevel || (Level < 0 && ViewLevel == 0))
	{
		ViewLevel = bLair ? colony::Map::kDeepLevel : 0;
		return;
	}
	const bool bTops = Now && Now->map().hasSkyLevel();
	ViewLevel = FMath::Clamp(Level, 0, bTops ? colony::Map::kSkyLevel : colony::Map::kLevels - 1);
}

void ULevelsSubsystem::StepViewLevel(int32 Delta)
{
	SetViewLevel(ViewLevel == colony::Map::kDeepLevel ? (Delta > 0 ? 0 : colony::Map::kDeepLevel) : ViewLevel + Delta);
}

int32 ULevelsSubsystem::GetTopShownLevel() const
{
	const UOverseerSubsystem* Overseer = GetWorld() ? GetWorld()->GetSubsystem<UOverseerSubsystem>() : nullptr;
	if (Overseer && Overseer->IsOverseerCamera() && ViewLevel == colony::Map::kDeepLevel)
	{
		return ViewLevel;  // the insect lair, roofs or not: the ground is taken away over it (IsLevelUnderCut)
	}
	// Roofs shown (the \ key) show the floors above too: the colony as it stands (sneed 2026-12-06).
	return Overseer && Overseer->IsOverseerCamera() && !Overseer->AreRoofsShown() && ViewLevel < colony::Map::kLevels ? ViewLevel : colony::Map::kLevels - 1;
}

int32 ULevelsSubsystem::GetLowWallsLevel() const
{
	const UOverseerSubsystem* Overseer = GetWorld() ? GetWorld()->GetSubsystem<UOverseerSubsystem>() : nullptr;
	return bWallsLow && Overseer && Overseer->IsOverseerCamera() && !Overseer->AreRoofsShown() ? ViewLevel : -1;
}

int32 ULevelsSubsystem::LowWallsLevel(const UWorld* World)
{
	const ULevelsSubsystem* Levels = World ? World->GetSubsystem<ULevelsSubsystem>() : nullptr;
	return Levels ? Levels->GetLowWallsLevel() : -1;
}

void ULevelsSubsystem::SetOpened(int32 Level, const TSet<int32>& Columns)
{
	const int32 Wanted = Columns.IsEmpty() ? -1 : Level;
	if (Wanted == OpenedLevel && (Wanted < 0 || (Columns.Num() == OpenedColumns.Num() && Columns.Includes(OpenedColumns))))
	{
		return;
	}
	OpenedLevel = Wanted;
	OpenedColumns = OpenedLevel >= 0 ? Columns : TSet<int32>();
	++OpenedSerial;
}

int32 ULevelsSubsystem::TopShownLevel(const UWorld* World)
{
	const ULevelsSubsystem* Levels = World ? World->GetSubsystem<ULevelsSubsystem>() : nullptr;
	return Levels ? Levels->GetTopShownLevel() : colony::Map::kLevels - 1;
}

int32 ULevelsSubsystem::LookedAtLevel(const UWorld* World)
{
	const ULevelsSubsystem* Levels = World ? World->GetSubsystem<ULevelsSubsystem>() : nullptr;
	const UOverseerSubsystem* Overseer = World ? World->GetSubsystem<UOverseerSubsystem>() : nullptr;
	return Levels && Levels->ViewLevel == colony::Map::kSkyLevel && Overseer && Overseer->IsOverseerCamera() ? colony::Map::kSkyLevel : TopShownLevel(World);
}

bool ULevelsSubsystem::IsLevelUnderCut(int32 Level, int32 Top)
{
	if (Top == colony::Map::kDeepLevel)
	{
		return Level == colony::Map::kDeepLevel;  // looking down into the insect lair, with the ground taken away
	}
	// What is down there is hidden by the ground itself while one looks at that.
	return Level <= Top || Level == colony::Map::kSkyLevel || Level == colony::Map::kDeepLevel;
}

FString ULevelsSubsystem::DescribeLevel(int32 Level)
{
	if (Level == colony::Map::kSkyLevel)
	{
		return FString(TEXT("Floating rock"));
	}
	if (Level == colony::Map::kDeepLevel)
	{
		return FString(TEXT("Insect nest"));
	}
	return Level <= 0 ? FString(TEXT("Ground")) : FString::Printf(TEXT("Level %d"), Level);
}

int32 ULevelsSubsystem::GetFloorCells(int32 Level) const
{
	int32 Count = 0;
	if (bBuilt && Level >= 0 && Level < colony::Map::kAllLevels)
	{
		for (int32 I = Level * ChunksX * ChunksY; I < (Level + 1) * ChunksX * ChunksY; ++I)
		{
			Count += Chunks[I].Floors.Cells;
		}
	}
	return Count;
}

int32 ULevelsSubsystem::GetRoofCells(int32 Level) const
{
	int32 Count = 0;
	if (bBuilt && Level >= 0 && Level < colony::Map::kAllLevels)
	{
		for (int32 I = Level * ChunksX * ChunksY; I < (Level + 1) * ChunksX * ChunksY; ++I)
		{
			Count += Chunks[I].Roofs.Cells;
		}
	}
	return Count;
}

UProceduralMeshComponent* ULevelsSubsystem::GetChunkMesh(int32 Level, int32 ChunkX, int32 ChunkY, bool bRoofs) const
{
	if (!bBuilt || Level < 0 || Level >= colony::Map::kAllLevels || ChunkX < 0 || ChunkY < 0 || ChunkX >= ChunksX || ChunkY >= ChunksY)
	{
		return nullptr;
	}
	const FChunk& Chunk = Chunks[ChunkIndex(Level, ChunkX, ChunkY)];
	return bRoofs ? Chunk.Roofs.Body : Chunk.Floors.Body;
}

void ULevelsSubsystem::Teardown()
{
	if (DrawActor)
	{
		JoinedPictures::Leave(DrawActor, BuiltGeneration);  // stays to be seen from a joined tile
	}
	DrawActor = nullptr;
	Chunks.Reset();
	Styles.Reset();
	StyleMeshes.Reset();
	bBuilt = false;
	BuiltSim = nullptr;
	BuiltGeneration = -1;
	LastFloorChanges = ~0ULL;
	LastLevelled = ~0ULL;
	LastRoofChanges = ~0ULL;
	LastCollapses = ~0ULL;
	LastLinks = ~0ULL;
	LastGlass = ~0ULL;
	LastBuildings = ~0ULL;
	Marks.Reset();
	Marked.Reset();
	OpenedLevel = -1;
	OpenedColumns.Reset();
	++OpenedSerial;
	ShownTop = -1;
	const int32 FullBuilds = Stats.FullBuilds;
	const int32 CutChanges = Stats.CutChanges;
	Stats = FLevelsStats();
	Stats.FullBuilds = FullBuilds;
	Stats.CutChanges = CutChanges;
}

void ULevelsSubsystem::RebuildAll()
{
	USimSubsystem* Sim = Bridge.Get();
	Teardown();
	if (!Sim || !Sim->GetSim() || !GetWorld())
	{
		return;
	}
	const colony::Sim& Core = *Sim->GetSim();
	BuiltSim = &Core;
	BuiltGeneration = Sim->GetSimGeneration();
	BuiltOrigin = Sim->GetWorldOrigin();
	ChunksX = (Core.map().width() + TerrainDraw::ChunkCells - 1) / TerrainDraw::ChunkCells;
	ChunksY = (Core.map().height() + TerrainDraw::ChunkCells - 1) / TerrainDraw::ChunkCells;

	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	DrawActor = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), BuiltOrigin, FRotator::ZeroRotator, Params);
	USceneComponent* Root = NewObject<USceneComponent>(DrawActor, TEXT("LevelsRoot"));
	DrawActor->SetRootComponent(Root);
	Root->RegisterComponent();
	Root->SetWorldLocation(BuiltOrigin);
#if WITH_EDITOR
	DrawActor->SetActorLabel(TEXT("UpperLevels"));
#endif
	MapWidth = Core.map().width();
	MapHeight = Core.map().height();
	Marks.Init(0, MapWidth * MapHeight * LvlLevels * 2);
	Chunks.SetNum(LvlLevels * ChunksX * ChunksY);
	bBuilt = true;
	++Stats.FullBuilds;
	Refresh();
}

void ULevelsSubsystem::Mark(int32 Layer, int32 X, int32 Y, uint8 Bits)
{
	if (X < 0 || Y < 0 || X >= MapWidth || Y >= MapHeight)
	{
		return;
	}
	const int32 Index = Layer * MapWidth * MapHeight + Y * MapWidth + X;
	if (Marks[Index] == 0)
	{
		Marked.Add(Index);
	}
	Marks[Index] |= Bits;
}

uint8 ULevelsSubsystem::MarkAt(int32 Layer, int32 X, int32 Y) const
{
	return X < 0 || Y < 0 || X >= MapWidth || Y >= MapHeight ? 0 : Marks[Layer * MapWidth * MapHeight + Y * MapWidth + X];
}

void ULevelsSubsystem::Refresh()
{
	USimSubsystem* Sim = Bridge.Get();
	if (!bBuilt || !Sim || !Sim->GetSim() || Sim->GetSim() != BuiltSim)
	{
		return;
	}
	const colony::Map& Map = BuiltSim->map();
	const colony::Snapshot& Snapshot = Sim->GetCurrentSnapshot();
	const colony::GlassHouses& Glass = BuiltSim->glassHouses();
	uint64 Links = Map.levelLinks().size();
	for (const colony::LevelLink& Link : Map.levelLinks())
	{
		Links = LvlMix(Links ^ static_cast<uint64>(static_cast<uint32>(Link.building)));
	}
	const double Now = FPlatformTime::Seconds();
	const bool bWallsMoved = Map.buildingChanges() != LastBuildings && Now - LastLook >= LvlLookSeconds;
	if (!bWallsMoved && Map.upperFloorChanges() == LastFloorChanges && static_cast<uint64>(Map.levelledCorners().size()) == LastLevelled && Snapshot.roofChanges == LastRoofChanges &&
		Snapshot.roofCollapses == LastCollapses && Links == LastLinks && Glass.changes() == LastGlass && OpenedSerial == LastOpened)
	{
		return;
	}
	LastLook = Now;
	LastBuildings = Map.buildingChanges();
	LastFloorChanges = Map.upperFloorChanges();
	LastLevelled = static_cast<uint64>(Map.levelledCorners().size());
	LastRoofChanges = Snapshot.roofChanges;
	LastCollapses = Snapshot.roofCollapses;
	LastLinks = Links;
	LastGlass = Glass.changes();
	LastOpened = OpenedSerial;

	for (const int32 Index : Marked)
	{
		Marks[Index] = 0;
	}
	Marked.Reset();
	// The stairwell: the cells over each staircase and ladder, one level up.
	for (const colony::LevelLink& Link : Map.levelLinks())
	{
		const colony::ThingView* Stairs = Snapshot.find(Link.building);
		if (!Stairs || Stairs->level + 1 >= colony::Map::kLevels)
		{
			continue;
		}
		const int32 X0 = FMath::RoundToInt32(Stairs->x - Stairs->sizeX * 0.5f);
		const int32 Y0 = FMath::RoundToInt32(Stairs->y - Stairs->sizeY * 0.5f);
		for (int32 Y = Y0; Y < Y0 + Stairs->sizeY; ++Y)
		{
			for (int32 X = X0; X < X0 + Stairs->sizeX; ++X)
			{
				Mark(LayerOf(Stairs->level + 1, false), X, Y, LvlStairwell);
			}
		}
	}
	for (const colony::CellPos& Cell : Map.upperFloorCells())
	{
		// A raised street of the city (docs/design/city-layers.md) is drawn by the city's own pieces, not as a slab.
		if (Map.inBounds(Cell) && !Map.isRaised(Cell) && (MarkAt(LayerOf(Cell.level, false), Cell.x, Cell.y) & LvlStairwell) == 0)
		{
			const FFloorStyle* Style = StyleOf(Map.upperFloorStyle(Cell).value);
			Mark(LayerOf(Cell.level, false), Cell.x, Cell.y, Style && (Style->bHidden || Style->Tile) ? colony::RoofCell::kOther : colony::RoofCell::kCovered);
		}
	}
	for (const colony::CellPos& Cell : Snapshot.roofCells)
	{
		// Glass houses draw their own glass roofs (glass-houses.md), and a staircase goes up through the ceiling.
		if (!Map.inBounds(Cell) || Cell.level >= Map.levels() || (Cell.level == 0 && Glass.houseOfWallOrFloor(Cell) != nullptr) ||
			(Cell.level + 1 < colony::Map::kLevels && (MarkAt(LayerOf(Cell.level + 1, false), Cell.x, Cell.y) & LvlStairwell) != 0))
		{
			continue;
		}
		// Under an upper floor, the floor's own slab is the roof; under a mountain, the rock is.
		const bool bElsewhere = (Cell.level + 1 < colony::Map::kLevels && Map.upperFloor(colony::CellPos{Cell.x, Cell.y, Cell.level + 1})) ||
			(Cell.level == 0 && Map.roof(Cell) == colony::Roof::Thick);
		Mark(LayerOf(Cell.level, true), Cell.x, Cell.y, bElsewhere ? colony::RoofCell::kOther : colony::RoofCell::kCovered);
	}
	// The walls under every edge: a slab reaches out to their outer faces.
	const colony::PitchedRoofs& Walls = BuiltSim->pitchedRoofs();
	const int32 LayerCells = MapWidth * MapHeight;
	const int32 SlabCells = Marked.Num();
	for (int32 I = 0; I < SlabCells; ++I)
	{
		const int32 Layer = Marked[I] / LayerCells;
		const int32 X = Marked[I] % LayerCells % MapWidth;
		const int32 Y = Marked[I] % LayerCells / MapWidth;
		if ((Marks[Marked[I]] & LvlRoofCells) == 0)
		{
			continue;
		}
		const int32 WallLevel = (Layer & 1) != 0 ? Layer / 2 : Layer / 2 - 1;
		if (HasOpened() && IsOpened(Y * MapWidth + X, WallLevel + 1))
		{
			Marks[Marked[I]] |= LvlOpened;
		}
		bool bEdge = false;
		for (int32 K = 0; K < 9 && !bEdge; ++K)
		{
			bEdge = (MarkAt(Layer, X + K % 3 - 1, Y + K / 3 - 1) & LvlRoofCells) == 0;
		}
		for (int32 K = 0; K < 9 && bEdge; ++K)
		{
			const colony::CellPos Under{X + K % 3 - 1, Y + K / 3 - 1, WallLevel};
			if ((MarkAt(Layer, Under.x, Under.y) & colony::RoofCell::kWallBelow) == 0 && Walls.wallAt(Under))
			{
				Mark(Layer, Under.x, Under.y, colony::RoofCell::kWallBelow);
			}
		}
	}

	// Each chunk's signature: what is in it and one cell round it, with the ground's height under the slabs, so one over
	// levelled ground is drawn again.
	TArray<uint64> Signatures;
	Signatures.Init(0, Chunks.Num());
	for (const int32 Index : Marked)
	{
		const int32 Layer = Index / LayerCells;
		const int32 X = Index % LayerCells % MapWidth;
		const int32 Y = Index % LayerCells / MapWidth;
		const int32 Level = Layer / 2;
		uint64 Value = LvlMix((static_cast<uint64>(Index) << 8) + Marks[Index]);
		if ((Marks[Index] & LvlRoofCells) != 0)
		{
			int64 Cm = 0;
			for (int32 K = 0; K < 4; ++K)
			{
				Cm = Cm * 31 + FMath::RoundToInt32(Map.groundHeight(FMath::Min(X + K % 2, MapWidth - 1), FMath::Min(Y + K / 2, MapHeight - 1)) * 100.0f);
			}
			const colony::DefId Style = (Layer & 1) == 0 ? Map.upperFloorStyle(colony::CellPos{X, Y, Level}) : colony::DefId{};
			Value = LvlMix(Value + static_cast<uint64>(Cm) * 8ULL + (Style.valid() ? (static_cast<uint64>(Style.value) + 1ULL) << 40 : 0ULL));
		}
		int32 LastChunk = -1;
		for (int32 K = 0; K < 9; ++K)
		{
			const int32 CX = (X + K % 3 - 1 + TerrainDraw::ChunkCells) / TerrainDraw::ChunkCells - 1;
			const int32 CY = (Y + K / 3 - 1 + TerrainDraw::ChunkCells) / TerrainDraw::ChunkCells - 1;
			if (CX < 0 || CY < 0 || CX >= ChunksX || CY >= ChunksY)
			{
				continue;
			}
			// A cell by a corner is in up to four chunks: in each once is enough, twice does no harm.
			const int32 Chunk = ChunkIndex(Level, CX, CY);
			if (Chunk != LastChunk)
			{
				Signatures[Chunk] += Value;
				LastChunk = Chunk;
			}
		}
	}
	for (int32 Level = 0; Level < LvlLevels; ++Level)
	{
		for (int32 CY = 0; CY < ChunksY; ++CY)
		{
			for (int32 CX = 0; CX < ChunksX; ++CX)
			{
				FChunk& Chunk = Chunks[ChunkIndex(Level, CX, CY)];
				const uint64 Signature = Signatures[ChunkIndex(Level, CX, CY)];
				if (Signature != Chunk.Signature)
				{
					RebuildChunk(Level, CX, CY);
					Chunk.Signature = Signature;
				}
			}
		}
	}
	ApplyVisibility(true);
}

void ULevelsSubsystem::RebuildSlab(FSlab& Slab, int32 Level, int32 ChunkX, int32 ChunkY, bool bRoofs)
{
	URoofLookSubsystem* Look = GetWorld()->GetSubsystem<URoofLookSubsystem>();
	if (!Look)
	{
		return;
	}
	const colony::Map& Map = BuiltSim->map();
	const int32 Layer = LayerOf(Level, bRoofs);
	colony::RoofDeck Deck;
	Deck.thickness = bRoofs ? LvlRoofThicknessM : LvlFloorThicknessM;
	Deck.top = bRoofs ? colony::RoofSlot::Sheet : colony::RoofSlot::Boards;
	Deck.onlyX = ChunkX * TerrainDraw::ChunkCells;
	Deck.onlyY = ChunkY * TerrainDraw::ChunkCells;
	Deck.onlySizeX = TerrainDraw::ChunkCells;
	Deck.onlySizeY = TerrainDraw::ChunkCells;
	// The slab follows the ground under it (the sim's heightAt), 3 m a level up.
	const float Lift = static_cast<float>((bRoofs ? TerrainDraw::RoofSitCm : LvlFloorLiftCm) * 0.01);
	const colony::RoofGround Top = [&Map, Level, bRoofs, Lift](float X, float Y)
	{
		// A room's roof on the ground counts from the ground itself, not from a bridge's deck over it.
		return bRoofs && Level == 0 ? Map.heightAt(X, Y, 1) + Lift : Map.heightAt(X, Y, Level) + (bRoofs ? colony::Map::kLevelHeightM : 0.0f) + Lift;
	};
	// The slab as it stands, and the part that is off to look inside: each leaves no edge towards the other.
	for (int32 Part = 0; Part < 2; ++Part)
	{
		colony::RoofGrid Grid;
		Grid.reset(Deck.onlyX - 2, Deck.onlyY - 2, TerrainDraw::ChunkCells + 4, TerrainDraw::ChunkCells + 4);
		bool bAny = false;
		for (int32 Y = Deck.onlyY - 1; Y <= Deck.onlyY + TerrainDraw::ChunkCells; ++Y)
		{
			for (int32 X = Deck.onlyX - 1; X <= Deck.onlyX + TerrainDraw::ChunkCells; ++X)
			{
				uint8 Bits = MarkAt(Layer, X, Y);
				if ((Bits & LvlRoofCells) != 0 && ((Bits & LvlOpened) != 0) != (Part == 1))
				{
					Bits = static_cast<uint8>((Bits & ~colony::RoofCell::kCovered) | colony::RoofCell::kOther);
				}
				bAny = bAny || (Bits & colony::RoofCell::kCovered) != 0;
				Grid.add(X, Y, static_cast<uint8>(Bits & (LvlRoofCells | colony::RoofCell::kWallBelow)));
			}
		}
		UProceduralMeshComponent*& Body = Part == 0 ? Slab.Body : Slab.Opened;
		if (!bAny)
		{
			for (UProceduralMeshComponent* Old : {Body, Part == 0 ? Slab.Trim : nullptr})
			{
				if (Old)
				{
					Old->ClearAllMeshSections();
				}
			}
			continue;
		}
		if (!Body)
		{
			Body = URoofLookSubsystem::MakeMesh(DrawActor, false);
			if (bRoofs || Part == 1)
			{
				// Hidden, it still casts its shadow and shades the light under it.
				Body->bCastHiddenShadow = true;
				Body->bAffectIndirectLightingWhileHidden = true;
			}
		}
		colony::RoofMesh Shape;
		colony::buildRoofDeck(Grid, Deck, Top, Shape);
		Look->Apply(Body, Shape.body, nullptr);
		if (Part == 0)
		{
			if (!Slab.Trim)
			{
				Slab.Trim = URoofLookSubsystem::MakeMesh(DrawActor, true);
			}
			Look->Apply(Slab.Trim, Shape.trim, nullptr);
		}
	}
}

void ULevelsSubsystem::RebuildChunk(int32 Level, int32 ChunkX, int32 ChunkY)
{
	const colony::Map& Map = BuiltSim->map();
	FChunk& Chunk = Chunks[ChunkIndex(Level, ChunkX, ChunkY)];
	const int32 X0 = ChunkX * TerrainDraw::ChunkCells;
	const int32 Y0 = ChunkY * TerrainDraw::ChunkCells;
	const int32 X1 = FMath::Min(X0 + TerrainDraw::ChunkCells, Map.width());
	const int32 Y1 = FMath::Min(Y0 + TerrainDraw::ChunkCells, Map.height());
	int32 FloorCells = 0;
	int32 RoofCells = 0;
	for (TPair<TPair<UStaticMesh*, uint32>, UInstancedStaticMeshComponent*>& Pair : Chunk.Styled)
	{
		Pair.Value->ClearInstances();
	}
	const auto AddStyled = [this, &Chunk](const FFloorStyle& Of, UStaticMesh* Mesh, const FTransform& Where)
	{
		UInstancedStaticMeshComponent*& Component = Chunk.Styled.FindOrAdd(TPair<UStaticMesh*, uint32>(Mesh, Of.DefValue));
		if (!Component)
		{
			Component = NewObject<UInstancedStaticMeshComponent>(DrawActor);
			Component->SetStaticMesh(Mesh);
			WetnessShared::MarkBasePiece(Component);
			Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Component->SetCanEverAffectNavigation(false);
			Component->SetMobility(EComponentMobility::Movable);
			Component->SetupAttachment(DrawActor->GetRootComponent());
			FinishShared::Lay(*Component, BuiltSim->defs().get(colony::DefId{Of.DefValue}));
			Component->RegisterComponent();
		}
		Component->AddInstance(Where, false);
	};
	const int32 FloorLayer = LayerOf(Level, false);
	for (int32 Y = Y0; Y < Y1; ++Y)
	{
		for (int32 X = X0; X < X1; ++X)
		{
			RoofCells += (MarkAt(LayerOf(Level, true), X, Y) & colony::RoofCell::kCovered) != 0 ? 1 : 0;
			const uint8 Bits = MarkAt(FloorLayer, X, Y);
			FloorCells += (Bits & LvlRoofCells) != 0 ? 1 : 0;
			const FFloorStyle* Style = (Bits & colony::RoofCell::kOther) != 0 && (Bits & LvlOpened) == 0 ? StyleOf(Map.upperFloorStyle(colony::CellPos{X, Y, Level}).value) : nullptr;
			if (!Style)
			{
				continue;
			}
			// Straight under the ground's corner, 3 m a level up.
			const float Foot = Map.groundHeight(colony::CellPos{X, Y, Level});
			const FVector At(X * 100.0 + 50.0, Y * 100.0 + 50.0, Foot * 100.0 + LvlFloorLiftCm);
			if (Style->Tile)
			{
				AddStyled(*Style, Style->Tile, FTransform(At));
			}
			if (Style->Rail)
			{
				// Along each open edge (no floor beside it, not the stairwell): the rail model runs along x, its middle at
				// the edge's middle.
				const auto Open = [&](int32 NX, int32 NY)
				{
					const colony::CellPos Next{NX, NY, Level};
					return Map.inBounds(Next) && !Map.upperFloor(Next) && (MarkAt(FloorLayer, NX, NY) & LvlStairwell) == 0;
				};
				if (Open(X, Y - 1)) { AddStyled(*Style, Style->Rail, FTransform(FRotator(0.0, 0.0, 0.0), At + FVector(0.0, -50.0, 0.0))); }
				if (Open(X, Y + 1)) { AddStyled(*Style, Style->Rail, FTransform(FRotator(0.0, 180.0, 0.0), At + FVector(0.0, 50.0, 0.0))); }
				if (Open(X - 1, Y)) { AddStyled(*Style, Style->Rail, FTransform(FRotator(0.0, 90.0, 0.0), At + FVector(-50.0, 0.0, 0.0))); }
				if (Open(X + 1, Y)) { AddStyled(*Style, Style->Rail, FTransform(FRotator(0.0, -90.0, 0.0), At + FVector(50.0, 0.0, 0.0))); }
			}
		}
	}
	RebuildSlab(Chunk.Floors, Level, ChunkX, ChunkY, false);
	RebuildSlab(Chunk.Roofs, Level, ChunkX, ChunkY, true);
	Stats.FloorCells += FloorCells - Chunk.Floors.Cells;
	Stats.RoofCells += RoofCells - Chunk.Roofs.Cells;
	Chunk.Floors.Cells = FloorCells;
	Chunk.Roofs.Cells = RoofCells;
	++Stats.ChunkRebuilds;
}

bool ULevelsSubsystem::WantRoofs() const
{
	if (const UTerrainSubsystem* Terrain = GetWorld() ? GetWorld()->GetSubsystem<UTerrainSubsystem>() : nullptr; Terrain && Terrain->IsBuilt())
	{
		return Terrain->AreRoofsShown();
	}
	const UOverseerSubsystem* Overseer = GetWorld() ? GetWorld()->GetSubsystem<UOverseerSubsystem>() : nullptr;
	return !(Overseer && Overseer->IsOverseerCamera()) || Overseer->AreRoofsShown();
}

void ULevelsSubsystem::ApplyVisibility(bool bForce)
{
	const int32 Top = GetTopShownLevel();
	const bool bRoofs = WantRoofs();
	if (!bForce && Top == ShownTop && bRoofs == bRoofsShown)
	{
		return;
	}
	if (Top != ShownTop)
	{
		++Stats.CutChanges;
	}
	ShownTop = Top;
	bRoofsShown = bRoofs;
	for (int32 Level = 0; Level < LvlLevels; ++Level)
	{
		for (int32 I = Level * ChunksX * ChunksY; I < (Level + 1) * ChunksX * ChunksY; ++I)
		{
			const FChunk& Chunk = Chunks[I];
			for (const TPair<TPair<UStaticMesh*, uint32>, UInstancedStaticMeshComponent*>& Pair : Chunk.Styled)
			{
				Pair.Value->SetVisibility(IsLevelUnderCut(Level, Top));
			}
			for (const FSlab* Slab : {&Chunk.Floors, &Chunk.Roofs})
			{
				// A roof switched off still shades its room, as the mountains' roofs do; a storey cut away is gone.
				const bool bRoof = Slab == &Chunk.Roofs;
				const bool bOff = bRoof && !bRoofs;
				if (Slab->Body)
				{
					Slab->Body->SetVisibility(IsLevelUnderCut(Level, Top));
					Slab->Body->SetHiddenInGame(bOff);
				}
				if (Slab->Trim)
				{
					Slab->Trim->SetVisibility(IsLevelUnderCut(Level, Top) && !bOff);
				}
				if (Slab->Opened)
				{
					Slab->Opened->SetVisibility(IsLevelUnderCut(Level, Top));
					Slab->Opened->SetHiddenInGame(true);
				}
			}
		}
	}
}

const ULevelsSubsystem::FFloorStyle* ULevelsSubsystem::StyleOf(uint32 DefValue)
{
	if (DefValue == UINT32_MAX || !Bridge.IsValid() || Bridge->GetSim() != BuiltSim || BuiltSim == nullptr)
	{
		return nullptr;
	}
	if (const FFloorStyle* Found = Styles.Find(DefValue))
	{
		return Found;
	}
	FFloorStyle& Style = Styles.Add(DefValue);
	const colony::Def& Def = BuiltSim->defs().get(colony::DefId{DefValue});
	Style.bHidden = Def.flag("visual.hidden");
	Style.DefValue = DefValue;
	const auto Load = [this](const std::string& Path) -> UStaticMesh*
	{
		UStaticMesh* Mesh = Path.empty() ? nullptr : LoadObject<UStaticMesh>(nullptr, UTF8_TO_TCHAR(Path.c_str()));
		if (Mesh)
		{
			StyleMeshes.Add(Mesh);
		}
		return Mesh;
	};
	if (!Style.bHidden)
	{
		Style.Tile = Load(Def.text("visual.mesh"));
		Style.Rail = Load(Def.text("visual.rail"));
	}
	return &Style;
}

void ULevelsSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("levels");
	Super::Tick(DeltaTime);
	USimSubsystem* Sim = Bridge.Get();
	if (!Sim || !Sim->GetSim() || GLevelsEnable.GetValueOnGameThread() == 0)
	{
		if (bBuilt || DrawActor)
		{
			Teardown();
		}
		return;
	}
	if (!bBuilt || BuiltGeneration != Sim->GetSimGeneration() || BuiltSim != Sim->GetSim())
	{
		RebuildAll();
	}
	else
	{
		Refresh();
	}
	if (Sim->GetWorldOrigin() != BuiltOrigin && DrawActor)
	{
		BuiltOrigin = Sim->GetWorldOrigin();
		DrawActor->SetActorLocation(BuiltOrigin);
	}
	ApplyVisibility(false);
}
