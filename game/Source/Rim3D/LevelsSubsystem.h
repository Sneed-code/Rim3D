#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Map.h"

#include "LevelsSubsystem.generated.h"

class AActor;
class UProceduralMeshComponent;
class UInstancedStaticMeshComponent;
class UStaticMesh;
class USimSubsystem;
namespace colony { class Sim; }

/** What the levels subsystem draws (smoke test `levels`, docs/design/levels-draw.md). */
struct FLevelsStats
{
	/** Upper floor cells and thin roof cells over upper-level rooms drawn, all levels. */
	int32 FloorCells = 0;
	int32 RoofCells = 0;
	/** Level chunks rebuilt since the sim last started, and full rebuilds. */
	int64 ChunkRebuilds = 0;
	int32 FullBuilds = 0;
	/** Times the shown levels changed (Page Up, Page Down, a switch of view). */
	int32 CutChanges = 0;
};

/**
 * The upper levels on screen (docs/design/levels-draw.md): which level the overseer looks at, and the upper floors
 * and the roofs of upper-level rooms. Buildings, items and pawns up there are drawn by their own subsystems, which
 * ask GetTopShownLevel what to cut away.
 *
 * - **The level looked at.** In the overseer view Page Up and Page Down choose a level (0, the ground, to 3); every
 *   level above it is cut away, so the rooms of the chosen one are seen from above. Clicks and the architect's tools
 *   work on that level. Direct mode and every other view show all levels.
 * - **Upper floors** are slabs 20 cm thick whose top is the floor a pawn stands on (the ground's height plus 3 m a
 *   level, as the sim has it): boards above and below, beams under them, and a board round every edge out to the outer
 *   face of the walls that carry them (buildRoofDeck, docs/design/roof-shell.md). Meshes per level and 32 m chunk,
 *   rebuilt when the floors, the roofs or the walls under their edges change.
 * - **The stairwell**: no floor is drawn over stairs or a ladder, though the sim may have one there.
 * - **Roofs** of enclosed rooms, on the ground too, are the same slab with metal sheet on top, 3 m over the room's floor,
 *   and hidden with the mountains' roofs in the overseer view (the terrain's Terrain.Roofs).
 * - **Opened**: over the building somebody is in, everything above their storey is hidden, but still shades it
 *   (SetOpened, URoomViewSubsystem).
 *
 * Console: Levels.Enable (0 draws no floors), Levels.View N (the overseer's level).
 */
UCLASS()
class RIM3D_API ULevelsSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** The level the overseer looks at, 0 (the ground) to the top storey, or the floating rocks' tops (colony::Map::kSkyLevel). */
	int32 GetViewLevel() const { return ViewLevel; }
	void SetViewLevel(int32 Level);
	/** Page Up (+1) and Page Down (-1). */
	void StepViewLevel(int32 Delta);
	/** The highest level drawn right now: the one looked at while the overseer view is in use, every level otherwise. */
	int32 GetTopShownLevel() const;
	/** The same for any world: every level when there is no levels subsystem. */
	static int32 TopShownLevel(const UWorld* World);
	/** What clicks and tools aim at: the floating rocks' tops while the overseer looks at them, else the highest storey shown. */
	static int32 LookedAtLevel(const UWorld* World);
	/** Whether what is on `Level` shows with `Top` the highest storey shown: the floating rocks' tops (colony::Map::kSkyLevel,
	 *  docs/design/sky-rocks.md) are no storey of a house and never cut away. */
	static bool IsLevelUnderCut(int32 Level, int32 Top);
	/** "Ground", "Level 1"... for the overseer's panel. */
	static FString DescribeLevel(int32 Level);

	/** Reads the sim's floors and roofs now and rebuilds what changed (the tick does this itself). */
	void Refresh();

	bool IsBuilt() const { return bBuilt; }
	const FLevelsStats& GetStats() const { return Stats; }
	/** Floor and roof cells drawn on a level. */
	int32 GetFloorCells(int32 Level) const;
	int32 GetRoofCells(int32 Level) const;
	/** The floors' or the room roofs' mesh in a level's chunk; null if nothing was ever drawn there. */
	UProceduralMeshComponent* GetChunkMesh(int32 Level, int32 ChunkX, int32 ChunkY, bool bRoofs = false) const;

	/** Hides everything over `Level` in these columns (y * the map's width + x); Level -1 closes the building again. */
	void SetOpened(int32 Level, const TSet<int32>& Columns);
	bool HasOpened() const { return OpenedLevel >= 0; }
	/** Goes up when what is opened changes. */
	uint32 GetOpenedSerial() const { return OpenedSerial; }
	/** Whether something standing on `Level` in this column is off to look inside. */
	bool IsOpened(int32 Column, int32 Level) const { return OpenedLevel >= 0 && Level > OpenedLevel && Level < colony::Map::kLevels && OpenedColumns.Contains(Column); }

	/** Low walls in the colony view (the storey bar): with roofs off, the walls of the storey looked at are cut to 0.9 m. */
	bool AreWallsLow() const { return bWallsLow; }
	void SetWallsLow(bool bLow) { bWallsLow = bLow; }
	/** The level whose walls are drawn low right now, or -1. */
	int32 GetLowWallsLevel() const;
	static int32 LowWallsLevel(const UWorld* World);
	/** How high a low wall stands, cm. */
	static constexpr float LowWallCm = 90.0f;
	/** Whether a level's floors are visible right now. */
	bool IsLevelShown(int32 Level) const { return IsLevelUnderCut(Level, ShownTop); }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** One kind of slab in a chunk: the floors, or the room roofs. The opened part has a component of its own. */
	struct FSlab
	{
		UProceduralMeshComponent* Body = nullptr;
		UProceduralMeshComponent* Trim = nullptr;
		UProceduralMeshComponent* Opened = nullptr;
		int32 Cells = 0;
	};
	struct FChunk
	{
		FSlab Floors;
		FSlab Roofs;
		uint64 Signature = 0;
		/** Floors with a look of their own (Map::upperFloorStyle: the workshop's grating, roof sheet) and their rails,
		 *  one instanced mesh per model and def (two defs may show one model in different materials: visual.finish). */
		TMap<TPair<UStaticMesh*, uint32>, UInstancedStaticMeshComponent*> Styled;
	};

	/** A floor look (a def with building.floorStyle): its tile model (visual.mesh, 1 x 1 m, top at z 0), the rail along
	 *  its open edges (visual.rail) and whether it is drawn at all (visual.hidden: the shim under upstairs walls). */
	struct FFloorStyle
	{
		UStaticMesh* Tile = nullptr;
		UStaticMesh* Rail = nullptr;
		bool bHidden = false;
		uint32 DefValue = 0;
	};
	const FFloorStyle* StyleOf(uint32 DefValue);

protected:
	void Teardown();

private:
	void RebuildAll();
	void RebuildChunk(int32 Level, int32 ChunkX, int32 ChunkY);
	void RebuildSlab(FSlab& Slab, int32 Level, int32 ChunkX, int32 ChunkY, bool bRoofs);
	/** Marks a cell of a layer (LayerOf) for this refresh. */
	void Mark(int32 Layer, int32 X, int32 Y, uint8 Bits);
	/** What a cell of a layer holds: colony::RoofCell's bits, and the ones below. */
	uint8 MarkAt(int32 Layer, int32 X, int32 Y) const;
	/** Each level has a layer for its floors and one for its rooms' roofs. */
	static int32 LayerOf(int32 Level, bool bRoofs) { return Level * 2 + (bRoofs ? 1 : 0); }
	void ApplyVisibility(bool bForce);
	bool WantRoofs() const;
	int32 ChunkIndex(int32 Level, int32 ChunkX, int32 ChunkY) const { return (Level * ChunksY + ChunkY) * ChunksX + ChunkX; }

	UPROPERTY()
	TObjectPtr<AActor> DrawActor;

	TArray<FChunk> Chunks;
	TMap<uint32, FFloorStyle> Styles;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMesh>> StyleMeshes;
	int32 ChunksX = 0;
	int32 ChunksY = 0;
	int32 MapWidth = 0;
	int32 MapHeight = 0;
	/** Per layer and cell, filled by Refresh; only what is in Marked was written, so only that is wiped. */
	TArray<uint8> Marks;
	TArray<int32> Marked;
	int32 ViewLevel = 0;
	bool bWallsLow = true;
	int32 OpenedLevel = -1;
	TSet<int32> OpenedColumns;
	uint32 OpenedSerial = 0;
	uint32 LastOpened = 0;
	int32 ShownTop = -1;
	bool bRoofsShown = false;
	uint64 LastFloorChanges = ~0ULL;
	uint64 LastLevelled = ~0ULL;  // the map's levelled corners seen: an upper floor follows the ground under it
	uint64 LastRoofChanges = ~0ULL;
	uint64 LastCollapses = ~0ULL;
	uint64 LastLinks = ~0ULL;
	uint64 LastGlass = ~0ULL;
	uint64 LastBuildings = ~0ULL;
	double LastLook = 0.0;
	int32 BuiltGeneration = -1;
	const colony::Sim* BuiltSim = nullptr;
	FVector BuiltOrigin = FVector::ZeroVector;
	bool bBuilt = false;
	FLevelsStats Stats;

	TWeakObjectPtr<USimSubsystem> Bridge;
};
