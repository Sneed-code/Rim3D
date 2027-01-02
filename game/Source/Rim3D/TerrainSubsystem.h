#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Grid.h"
#include "ColonySim/PlantLibrary.h"

#include "TerrainSubsystem.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class UTexture;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UProceduralMeshComponent;
class USimSubsystem;
class UStaticMesh;
namespace colony { class Map; class Plants; class Sim; }

/**
 * The wet muddy ground's inputs to the terrain material (UGroundSurfaceSubsystem, docs/design/ground-surface.md): the
 * per-cell state texture and where it lies, the graphics levels (0 Off, 1 Low, 2 High) and the rain for the rings.
 */
struct FTerrainGroundSurface
{
	UTexture* State = nullptr;
	/** World origin x, y in cm, then one over the texture's width and height in cells (one texel a metre). */
	FLinearColor Map = FLinearColor::Transparent;
	float Detail = 0.0f;
	float Puddles = 0.0f;
	float Tracks = 0.0f;
	float Rain = 0.0f;
};

/** What the terrain subsystem has built and how much work it did (smoke test `world`, docs/design/terrain.md). */
struct FTerrainStats
{
	int32 ChunksX = 0;
	int32 ChunksY = 0;
	int64 GroundVertices = 0;
	int64 RoofVertices = 0;
	int64 PlantInstances = 0;
	/** Cosmetic ground cover instances (L2), not counted in PlantInstances. */
	int64 CoverInstances = 0;
	/** Plant instance components that hold at least one instance. */
	int32 PlantComponents = 0;
	/** Plant kinds that have a mesh. */
	int32 PlantKinds = 0;
	/** Plant and rock materials drawn without their picture (white bark): any here fails every smoke test. */
	TArray<FString> PlainPlants;
	/** Chunk meshes and chunk plant sets rebuilt since the last full build. */
	int64 ChunkRebuilds = 0;
	int64 PlantRebuilds = 0;
	/** The last full build, and the slowest single chunk rebuild since, in milliseconds. */
	double FullBuildMs = 0.0;
	double SlowestChunkMs = 0.0;
	int32 FullBuilds = 0;
};

/** How a plant is drawn in a cell (UTerrainSubsystem::GetPlantLook): its mesh, materials and world transform. */
struct FTerrainPlantLook
{
	UStaticMesh* Mesh = nullptr;
	TArray<UMaterialInterface*> Materials;
	FTransform Transform;
	bool bCastShadow = true;
	float WindOffCm = 0.0f;
};

/** A plant, ground cover or rock kind as the terrain draws it, and how thick it grows along the map's edge: the horizon
 *  (UHorizonSubsystem, docs/design/outer-land.md) draws the same kinds past the edge. */
struct FTerrainEdgeKind
{
	UStaticMesh* Mesh = nullptr;
	TArray<UMaterialInterface*> Materials;
	float Scale = 1.0f;
	float Jitter = 0.15f;
	bool bCastShadow = true;
	float CullDistanceCm = 0.0f;
	float WindOffCm = 0.0f;
	bool bTree = false;
	bool bRock = false;
	/** Trees: this kind's share of the edge's trees. Everything else: instances per square metre along the edge. */
	float Amount = 0.0f;
};

/** A joined tile whose ground is drawn (docs/design/joined-world.md): the horizon leaves its own ground out there. Metres in the
 *  colony's frame. */
struct FTerrainPictureRect
{
	int32 Tile = -1;
	double X = 0.0;
	double Y = 0.0;
	double Size = 0.0;
	bool operator==(const FTerrainPictureRect& O) const { return Tile == O.Tile && X == O.X && Y == O.Y && Size == O.Size; }
};

struct FTerrainAhead;

/**
 * Draws the sim's ground and plants (docs/design/terrain.md). One actor holds a mesh component per
 * 32 m chunk of the map: the ground (the sim's curve, one to four vertices to a metre by how near it is, rock cells as solid blocks, mined
 * rock as rough stone) and, in a second section, the roofs (the mountain's thick roof over mined-out
 * rock; ULevelsSubsystem draws the roofs of built rooms). Plants are instanced meshes, one component per chunk and
 * plant kind, read straight from `sim.plants()`.
 *
 * Mining a cell rebuilds that chunk (and a neighbour if the cell is on the edge); the sim's
 * CellMined, PlantRemoved and PlantHarvested events say when. Plants that change in any other way
 * (growing, dying, built over) are caught by a rotating scan of the chunks' plant stages, a few
 * chunks a frame. The whole thing is rebuilt when the sim is replaced (a new start, a load).
 *
 * One connected world (docs/design/joined-world.md): it keeps a picture for each live tile, not only the one the player is on. A
 * neighbour's is made ahead, its meshes on the thread that makes its map and the rest a little each frame, and shows when it is
 * whole; walking over the line only changes which picture is the current one (TakeOver). Console: Terrain.AheadMs.
 *
 * Roofs: while the overseer view is the one in use they are hidden, so the colony can be managed;
 * in any other view they are shown. Console: Terrain.Roofs (-1 automatic, 0 hide, 1 show),
 * Terrain.Enable (0 draws nothing), Terrain.PlantScan (chunks scanned a frame).
 */
UCLASS()
class RIM3D_API UTerrainSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Builds everything again from the sim as it is now. */
	void RebuildAll();

	/** Does the work waiting (dirty chunks) now instead of at the next tick. */
	void FlushDirty();

	/** Says a cell's ground changed (the sim's CellMined event does this). */
	void MarkCellDirty(colony::CellPos Cell);
	/** Says the plant in a cell changed (PlantRemoved, PlantHarvested). */
	void MarkPlantDirty(colony::CellPos Cell);
	/** Leaves the plant in a cell out of its chunk while something else draws it (a burning tree's own copy). */
	void SetPlantSuppressed(colony::CellPos Cell, bool bSuppressed);
	/**
	 * Cosmetic clearings: sim plants whose stem stands within a clearing are not drawn (the character screen keeps trees off
	 * the people on show, the title camera's circle is kept free of trunks). Each is X, Y (sim metres), a radius in metres,
	 * and W > 0.5 to hide only trees there; an empty list draws every plant again.
	 */
	void SetPlantClearings(const TArray<FVector4f>& InClearings);
	int32 GetPlantClearingCount() const { return PlantClearings.Num(); }

	bool IsBuilt() const { return bBuilt; }
	/** The sim generation (USimSubsystem::GetSimGeneration) the terrain was built for. */
	int32 GetBuiltGeneration() const { return BuiltGeneration; }
	bool IsTextured() const { return bTextured; }

	/** How wet the ground looks, 0 dry to 1 soaked (darker and shinier; only the terrain material has it, and only once the
	 *  TerrainMaterials commandlet has been run again since U13). The sky subsystem sets it from the rain. */
	void SetGroundWetness(float Wetness);
	float GetGroundWetness() const { return GroundWetness; }
	/** The wet muddy ground's state texture and levels; kept and set again on every rebuild (only the terrain material
	 *  made since docs/design/ground-surface.md reads them; older ones ignore them). */
	void SetGroundSurface(const FTerrainGroundSurface& Surface);
	/** The ground cover share in use (Terrain.GroundCover times the Gfx.GroundCover level), as the terrain was built. */
	float GetGroundCoverAmount() const { return BuiltCoverAmount; }
	const FTerrainStats& GetStats() const { return Stats; }
	/** The ground's material as the chunks use it (wetness included); null before a build. */
	UMaterialInterface* GetGroundMaterial() const { return GroundMaterial; }
	/** Every plant, cover and rock kind with how much of it grows within a few tens of metres of the map's edge. */
	void GetEdgeKinds(TArray<FTerrainEdgeKind>& Out) const;

	/** Chunk numbers of a cell. */
	static void ChunkOfCell(colony::CellPos Cell, int32& OutX, int32& OutY);
	bool HasChunk(int32 ChunkX, int32 ChunkY) const;
	/** Vertices in a chunk's ground and roof sections; 0 if there is no such chunk. */
	int32 GetChunkGroundVertices(int32 ChunkX, int32 ChunkY) const;
	int32 GetChunkRoofVertices(int32 ChunkX, int32 ChunkY) const;
	/** Pieces to a metre a chunk's ground is drawn with now: what lies on the ground (snow) is split the same way. */
	int32 GetChunkSplit(int32 ChunkX, int32 ChunkY) const;
	/** Plant instances in a chunk, all kinds. */
	int32 GetChunkPlantInstances(int32 ChunkX, int32 ChunkY) const;
	/** Whether the roof sections are visible right now. */
	bool AreRoofsShown() const { return bRoofsShown; }
	/** The chunk meshes (for tests: bounds, material, visibility). Null if there is no such chunk. */
	UProceduralMeshComponent* GetChunkMesh(int32 ChunkX, int32 ChunkY) const;
	AActor* GetTerrainActor() const { return TerrainActor; }
	/** The joined neighbours whose ground is drawn whole, the current map among them; not the colony's own. */
	void GetJoinedPictures(TArray<FTerrainPictureRect>& Out) const;
	/** Pictures of other tiles than the current one, and whether the current one still misses some of its ground. */
	int32 GetPictureCount() const { return Pictures.Num(); }
	bool IsFillingIn() const { return bBuilt && NextWork < WorkOrder.Num(); }
	/** Crossings that only changed which picture is the current one, and the longest one took. */
	int32 GetTakeOvers() const { return TakeOvers; }
	double GetSlowestTakeOverMs() const { return SlowestTakeOverMs; }
	double GetSlowestAheadMs() const { return SlowestAheadMs; }
	/** How a plant of this def and growth (millionths) is drawn in a ground cell, in world space, exactly as its chunk draws
	 *  it; works after the sim removed it (the tree-fall subsystem copies a felled tree with it). False if it has no mesh. */
	/** The plant library as this map uses it (empty when off), what its spots are like and the seed it picks by: the forest's vines and logs use it too. */
	const colony::PlantLibrary& GetPlantLibrary() const { return PlantLib; }
	const colony::PlantSites& GetPlantSites() const { return PlantLibSites; }
	uint64 GetPlantLibrarySeed() const { return PlantLibSeed; }
	/** The same of this map, also of a joined tile drawn ahead or left behind; null while it isn't drawn here. Good until the next tick. */
	const colony::PlantSites* FindPlantSites(const colony::Sim* Of, uint64& OutSeed) const;
	bool GetPlantLook(colony::CellPos Cell, colony::DefId Def, uint32 GrowthPpm, FTerrainPlantLook& Out) const;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FPlantVisual { int32 DefValue = -1; UStaticMesh* Mesh = nullptr; float CullDistanceCm = 0.0f; float Scale = 1.0f; float Jitter = 0.15f; bool bCastShadow = true; float WindOffCm = 0.0f; float HeightCm = 0.0f; TArray<UMaterialInterface*> Materials; bool bShapes = false; };
	/** The cosmetic ground cover (data/look.json "groundCover", L2): kinds at the end of PlantVisuals, never sim plants. */
	struct FGroundCover
	{
		int32 First = -1;
		int32 Count = 0;
		float MinFertility = 0.7f;
		/** Share of cells that get a tuft, at the lowest fertility and at rich soil (1.4); times Terrain.GroundCover. */
		float ChancePoor = 0.25f;
		float ChanceRich = 0.9f;
		/** Tufts in one cell at most (the chance is tried this many times). */
		int32 PerCell = 2;
		/** Share of the chance left in a cell where a sim plant grows. */
		float UnderPlants = 0.5f;
		/** The Megascans tufts look.json lists come first; the plant library's own cover (PlantLibrary draws GroundCoverOpen, GroundCoverShade
		 *  and GroundCoverEdge) after them: by the library's model index an index into PlantVisuals, -1 if not loaded. */
		int32 Listed = 0;
		TArray<int32> KindOfModel;
		int32 Draws[3] = {-1, -1, -1};
		/** Share of the tufts the library picks, and the chance of a young shrub, fern or sapling in a cell half in shade: a forest's edge. */
		float LibraryShare = 0.0f;
		float EdgeChance = 0.0f;
	};
	struct FChunk
	{
		UProceduralMeshComponent* Mesh = nullptr;
		/** The chunk's mountain roofs: hidden in the overseer view unless roofs are shown (the \ key), but its
		 *  shadow and its shade on the light stay (sneed 2026-12-06: "lighting, shading etc is still seen"). */
		UProceduralMeshComponent* RoofMesh = nullptr;
		/** Plant instances by plant kind (an index into PlantVisuals); null until the chunk has one. */
		TArray<UInstancedStaticMeshComponent*> Plants;
		int32 GroundVertices = 0;
		int32 RoofVertices = 0;
		int32 PlantCount = 0;
		int32 CoverCount = 0;
		uint64 PlantSignature = 0;
		/** Pieces to a metre its ground is drawn with now (1, 2 or 4), and the most its curves need (0: not worked out). */
		int32 Split = 1;
		int32 NeedSplit = 0;
		bool bGroundDirty = false;
		bool bPlantsDirty = false;
	};

	/** Everything drawn for one map: swapped with the members of the same names, so all of the class works on the one swapped in. */
	struct FPicture
	{
		AActor* TerrainActor = nullptr;
		TArray<FChunk> Chunks;
		TArray<uint8> ThinRoof;
		TArray<int32> ThinRoofCells;
		uint64 LastRoofChanges = 0;
		uint64 LastRoofGlassChanges = 0;
		TSet<int32> SuppressedPlants;
		TArray<FVector4f> PlantClearings;
		TArray<int32> LibraryCellKind;
		TArray<uint32> LibraryCellKey;
		colony::PlantSites PlantLibSites;
		uint64 PlantLibSeed = 0;
		int64 LevelledSeen = 0;
		const colony::Sim* BuiltSim = nullptr;
		FVector BuiltOrigin = FVector::ZeroVector;
		int32 BuiltTile = -1;
		int32 ChunksX = 0;
		int32 ChunksY = 0;
		int32 ScanCursor = 0;
		bool bBuilt = false;
		TArray<int32> WorkOrder;
		int32 NextWork = 0;
		int32 RecheckLeft = 0;
		FTerrainStats Stats;
	};
	void Exchange(FPicture& Other);
	void OnSimEvent(const colony::Event& Event);
	void MarkForEvent(const colony::Event& Event);
	void Teardown();
	void MakeActor();
	/** Begins an empty picture of the sim's map in the members (its ground comes with WorkOn). */
	void BeginPicture(const colony::Sim& Core, int32 Tile);
	/** Draws the next chunks of the picture in the members, nearest first, for about this long. */
	void WorkOn(double BudgetMs);
	void TickPictures(USimSubsystem& Sim);
	/** The view is on another joined tile: its picture becomes the current one. False if it can't (build everything instead). */
	bool TakeOver(USimSubsystem& Sim);
	void OfferAhead(USimSubsystem& Sim);
	/** Which of a def's meshes a cell draws (by its index), its growth stage, and its transform relative to the terrain actor. */
	int32 PlantVariant(int32 Kind, uint32 DefValue, int32 Index) const;
	/** The kind a plant is drawn as: from the plant library by its spot, age and health (docs/design/plant-library.md), else one of its def's own meshes. */
	int32 PlantKind(const colony::Map& Map, const colony::Plants& Plants, int32 Kind, uint32 DefValue, colony::CellPos Cell) const;
	int32 LibraryKind(const colony::Plants& Plants, uint32 DefValue, colony::CellPos Cell, int32 Index, colony::PlantAge Age) const;
	void LoadPlantLibrary(const colony::Sim& Sim);
	void LoadSpecies(const colony::DefDatabase& Defs, int32 Species, int32 DefValue, int32& Missing);
	static int32 PlantStage(uint32 GrowthPpm);
	FTransform PlantTransform(const colony::Map& Map, int32 Kind, uint32 DefValue, colony::CellPos Cell, int32 Stage) const;
	void LoadPlantVisuals(const colony::Sim& Sim);
	void ReadThinRoof(bool& bOutChanged);
	void CreateChunk(int32 ChunkX, int32 ChunkY);
	void RebuildChunkGround(int32 ChunkX, int32 ChunkY);
	void RebuildChunkPlants(int32 ChunkX, int32 ChunkY);
	void ApplyChunkPlants(FChunk& Chunk, TArray<TArray<FTransform>>& Transforms);
	/** The plants of a chunk by kind as instance transforms (null: only work out the signature); the signature changes when a plant appears, goes or steps to another size. */
	uint64 GatherChunkPlants(int32 ChunkX, int32 ChunkY, TArray<TArray<FTransform>>* Out) const;
	/** Adds a cell's cosmetic ground cover (Cover) to the kinds' transforms. */
	void GatherCover(const colony::Map& Map, const colony::Plants& Plants, colony::CellPos Cell, bool bHasPlant, TArray<TArray<FTransform>>& Out) const;
	void GatherRocks(const colony::Map& Map, colony::CellPos Cell, TArray<TArray<FTransform>>& Out) const;
	void ScanPlants();
	/** Draws the ground near the camera finer, so its curves show (docs/design/smooth-ground.md): at most one chunk a frame. */
	void UpdateGroundDetail();
	void UpdateRoofVisibility(bool bForce);
	bool WantRoofs() const;
	int32 ChunkIndex(int32 ChunkX, int32 ChunkY) const { return ChunkY * ChunksX + ChunkX; }

	UPROPERTY()
	TObjectPtr<AActor> TerrainActor;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMesh>> PlantMeshes;
	TArray<FVector4f> PlantClearings;
	TSet<int32> SuppressedPlants;

	/** Rim3D's own materials for the Megascans plants (FoliageMaterials commandlet), by mesh slot; kept alive here. */
	UPROPERTY()
	TArray<TObjectPtr<UMaterialInterface>> FoliageMaterials;
	TArray<UMaterialInterface*> FoliageFor(UStaticMesh* Mesh);
	/** Lists every plant material that would be drawn without its picture in Stats.PlainPlants, and logs it. */
	void CheckPlantPictures();

	UPROPERTY()
	TObjectPtr<UMaterialInterface> GroundMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> PlantMaterial;

	/** The terrain material as an instance of its own (null without the terrain material); GroundMaterial points at it. */
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> GroundDynamic;

	float GroundWetness = 0.0f;
	FTerrainGroundSurface GroundSurface;
	UPROPERTY()
	TObjectPtr<UTexture> GroundSurfaceTexture;
	void ApplyGroundSurface();
	float BuiltCoverAmount = -1.0f;

	TArray<FChunk> Chunks;
	TArray<FPlantVisual> PlantVisuals;
	/** By DefId value: an index into PlantVisuals, or -1 for a def that isn't drawn; a def with several meshes
	 *  (visual.meshes) has that many kinds in a row from there, VariantsOfDef of them, one picked by the cell's hash. */
	TArray<int32> VisualOfDef;
	TArray<uint8> VariantsOfDef;
	/** The plant library: its models sit in PlantVisuals from LibraryFirst, LibraryKinds of them; KindOfModel by the library's model index, -1 if not loaded. */
	colony::PlantLibrary PlantLib;
	colony::PlantSites PlantLibSites;
	uint64 PlantLibSeed = 0;
	int32 LibraryFirst = 0;
	int32 LibraryKinds = 0;
	TArray<int32> KindOfModel;
	/** By species of the library: its models are loaded (or were looked for). */
	TArray<uint8> SpeciesLoaded;
	/** By DefId value: what the def draws from the library (-1: nothing) and how tall it stands full grown (0: as the model is). */
	TArray<int32> DrawOfDef;
	TArray<float> FitHeightOfDef;
	/** By cell: what the plant there was last drawn as, and for which def and age (def value times 8 plus age, plus 1). Each
	 *  chunk's job writes only its own cells. A felled tree's copy reads it after the sim's plant is gone. */
	mutable TArray<int32> LibraryCellKind;
	mutable TArray<uint32> LibraryCellKey;
	FGroundCover Cover;
	void LoadGroundCover(const FString& LookPath);
	/** Loads the plant library's ground cover this map can grow, after the listed tufts. */
	void LoadLibraryCover(float FadeCm, float WindCm);
	/** The library's cover of one sort (0 open ground, 1 shade, 2 the forest's edge) at a spot: an index into PlantVisuals, or -1. */
	int32 LibraryCover(int32 Sort, const colony::PlantSite& Site, float PX, float PY, uint64 Hash) const;
	/** Cosmetic boulders and mossy rocks on open ground next to rock (data/look.json "rockScatter", L6): kinds after the cover. */
	struct FRockScatter { int32 First = -1; int32 Count = 0; float Chance = 0.25f; };
	FRockScatter Rocks;
	void LoadRockScatter(const FString& LookPath);
	bool IsCosmeticKind(int32 Kind) const { return (Cover.Count > 0 && Kind >= Cover.First && Kind < Cover.First + Cover.Count) || (Rocks.Count > 0 && Kind >= Rocks.First && Kind < Rocks.First + Rocks.Count); }
	/** One byte per map cell: 1 under a room's roof (the snapshot's roofCells): no wild plants drawn. */
	TArray<uint8> ThinRoof;
	TArray<int32> ThinRoofCells;
	uint64 LastRoofChanges = 0;
	/** The glass houses seen (they are not under a roof here). */
	uint64 LastRoofGlassChanges = ~0ULL;
	int32 ChunksX = 0;
	int32 ChunksY = 0;
	int32 BuiltGeneration = -1;
	// How many of the map's levelled corners (docs/design/levelling.md) the mesh already shows.
	int64 LevelledSeen = 0;
	void ReadLevelledCorners(const colony::Map& Map);
	const colony::Sim* BuiltSim = nullptr;
	/** Whether what BuiltSim points at is still the map the game shows: another part of the game may ask before this one's
	 *  own tick has seen that the sim was replaced, and then BuiltSim is freed memory. */
	bool BuiltSimIsShown() const;
	FVector BuiltOrigin = FVector::ZeroVector;
	int32 ScanCursor = 0;
	bool bBuilt = false;
	/** Whether the ground is drawn with the terrain material (made by the TerrainMaterials commandlet) and not flat colours. */
	bool bTextured = false;
	bool bRoofsShown = true;
	FTerrainStats Stats;

	// One connected world: the pictures of the other live tiles, and the work left on the current one.
	TArray<FPicture> Pictures;
	int32 BuiltTile = -1;
	int32 BuiltLand = -1;
	/** Chunks still to be drawn, nearest first, from NextWork on; empty when everything was made at once (RebuildAll). */
	TArray<int32> WorkOrder;
	int32 NextWork = 0;
	/** Chunks whose ground is still to be looked at again after coming back to a map that lived on meanwhile. */
	int32 RecheckLeft = 0;
	int32 TakeOvers = 0;
	double SlowestTakeOverMs = 0.0;
	double SlowestAheadMs = 0.0;
	/** What the threads that make maps ahead get ready for here. */
	TSharedPtr<FTerrainAhead, ESPMode::ThreadSafe> Ahead;

	FDelegateHandle EventHandle;
	TWeakObjectPtr<USimSubsystem> Bridge;
};
