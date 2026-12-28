#pragma once

#include "CoreMinimal.h"
#include "Containers/Queue.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Defs.h"
#include "ColonySim/WallFracture.h"

#include "WallHoleSubsystem.generated.h"

class AActor;
class UMaterialInterface;
class UProceduralMeshComponent;
class USimSubsystem;
class UBuildingSubsystem;

/** How many hole meshes and chunks there are (smoke test `holes`). */
struct FWallHoleStats
{
	int32 Walls = 0;          // walls drawn from their pieces now
	int32 PiecesGone = 0;     // pieces missing from them
	int32 ChunksFlying = 0;   // chunks in the air
	int32 ChunksLying = 0;    // chunks lying as rubble
	int64 ChunksMade = 0;     // since the start
	int64 IslandsFallen = 0;  // loose lumps that fell
	int32 KitsMade = 0;
	int32 BarRuns = 0;        // steel bars showing
};

/**
 * Holes and chunks knocked out of walls (sneed 2026-12-14, docs/design/wall-holes.md). Every finished wall the sim logged
 * hits on (Holes.h) is drawn from its kit (ColonySim/WallFracture.h: its own boxes cut the way its stuff is built, stone in
 * blocks, wood as planks on studs, metal as plates on studs, stuff-less walls as concrete with steel bars) instead of its
 * whole mesh, with the pieces the hits knocked out missing. Faces on the wall's own surface keep its stuff's surface;
 * broken faces show the stuff's inside material (breakage.md).
 *
 * When a hit knocks pieces out they fly as chunks (thrown back out of the face struck, or through and away from a blast),
 * tumble, bounce and settle on the ground or on the rubble already there (a rubble height grid, so chunks pile), with dust
 * in the stuff's colour. Parts of the wall nothing holds up any more fall as one lump. Repair (which shrinks the newest
 * hits first) puts the pieces back and takes their chunks away. Chunks are cosmetic and owned here, never by the sim.
 *
 * Detail by distance: past Holes.ChunkRange (70 m) no chunks fly (the hole still opens, with dust), past Holes.FullRange
 * (30 m) only big ones; at most Holes.MaxChunks lie about (the oldest go). Console: Holes.Enable (0: walls drawn whole).
 */
UCLASS()
class RIM3D_API UWallHoleSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	const FWallHoleStats& GetStats() const { return Stats; }
	/** True once every wall with hits in it is drawn from its pieces (the kits are made off the game thread). */
	bool IsSettled() const { return bSettled; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** A wall drawn from its pieces. */
	struct FHoled
	{
		uint64 KitKey = 0;
		uint64 Signature = 0;
		TSharedPtr<const colony::wallfx::Kit> Kit;
		TArray<uint8> State;  // PieceState per piece, as drawn
		UProceduralMeshComponent* Mesh = nullptr;
		int32 Level = 0;
		FTransform World;     // the wall's frame in the world (cm)
		colony::DefId Stuff;
		uint8 Dust = 3;       // EImpactDust
		bool bMetal = false;
		uint32 SeenFrame = 0;
		/** A kit wall (UWallKitSubsystem): its kit pieces are its laid pieces; only laid pieces with a gap are drawn here. */
		bool bKitWall = false;
		TArray<int32> KitPieceOf;   // laid box -> UWallKitSubsystem piece
		TArray<bool> KitAffected;   // per laid box: drawn here (some of it is gone)
		TArray<int32> KitHidden;    // UWallKitSubsystem pieces hidden there
	};

	/** A chunk in the air or lying as rubble. */
	struct FChunk
	{
		UProceduralMeshComponent* Mesh = nullptr;
		uint32 Wall = 0;
		TArray<int32> Pieces;
		FVector Velocity = FVector::ZeroVector;
		FVector Spin = FVector::ZeroVector;  // degrees a second about x, y, z
		float Radius = 5.0f;                // how far its middle rests over what it lands on, cm
		float FootCm = 5.0f;                // half its width, for the rubble grid
		float Volume = 0.0f;                // m3
		float Age = 0.0f;
		int32 Level = 0;
		uint8 Dust = 3;
		bool bResting = false;
		bool bLanded = false;
		bool bOrphan = false;  // its wall is gone: it goes after a while
		float OrphanAge = 0.0f;
	};

	void UpdateWalls();
	void DrawWall(uint32 Id, FHoled& Wall, const colony::wallfx::Carved& Carved, UMaterialInterface* Outer, UMaterialInterface* Inside, const FLinearColor& Color, bool bTinted);
	void ThrowPieces(uint32 Id, FHoled& Wall, const colony::wallfx::Carved& Carved, const TArray<int32>& Knocked, const TArray<int32>& Fell,
		UMaterialInterface* Outer, UMaterialInterface* Inside, const FLinearColor& Color, bool bTinted, const TArray<FVector>& HitsWorld);
	void SpawnChunk(uint32 Id, FHoled& Wall, const TArray<int32>& Pieces, const FVector& Velocity, UMaterialInterface* Outer, UMaterialInterface* Inside,
		const FLinearColor& Color, bool bTinted);
	void TakeBack(uint32 Id, const TArray<int32>& Pieces);
	void StepChunks(float DeltaTime);
	float FloorUnder(const FVector& At, int32 Level) const;
	void Clear();

	TWeakObjectPtr<USimSubsystem> Bridge;
	UPROPERTY()
	TObjectPtr<AActor> Holder;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> BarMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> ConcreteInside;
	TMap<uint32, FHoled> Walls;
	TArray<FChunk> Chunks;
	TMap<int64, float> RubbleTop;  // world cm, the top of the rubble on each 10 cm square
	TMap<uint64, TSharedPtr<const colony::wallfx::Kit>> Kits;
	TSet<uint64> KitsBuilding;
	/** Walls already holed when this game was first seen (a load): drawn without chunks. Any other wall's holes are live. */
	TSet<uint32> LoadedHoles;
	const void* PrimedFor = nullptr;
	using FKitQueue = TQueue<TPair<uint64, TSharedPtr<const colony::wallfx::Kit>>, EQueueMode::Mpsc>;
	/** Kits made off the game thread land here (shared, so a kit finished after the world is gone has somewhere to go). */
	TSharedPtr<FKitQueue, ESPMode::ThreadSafe> KitsDone;
	TSet<uint32> Drawn;
	FWallHoleStats Stats;
	double LastSeconds = -1.0;
	uint32 Frame = 0;
	bool bSettled = true;
	int32 ShownTop = -1;
	int32 ShownLow = -1;
	uint32 ShownCut = 0;
	FRandomStream Random;
};
