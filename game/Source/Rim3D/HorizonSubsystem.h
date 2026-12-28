#pragma once

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "Subsystems/WorldSubsystem.h"

#include "HorizonSubsystem.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UProceduralMeshComponent;
class UStaticMesh;
class USimSubsystem;
namespace colony { class OuterLand; }

/** What the horizon has drawn (smoke test `horizon`). */
struct FHorizonStats
{
	int32 Tiles = 0;
	int64 Vertices = 0;
	int32 FinestLevel = 99;
	int32 CoarsestLevel = 0;
	int32 PlantBlocks = 0;
	int64 PlantInstances = 0;
	int64 TreeInstances = 0;
	int32 WaterTiles = 0;
	double SetupMs = 0.0;
	double FirstBuildMs = 0.0;
	double SlowestTileMs = 0.0;
	int32 TilesBuilt = 0;
	int32 Builds = 0;
};

/** One horizon tile's mesh, made off the game thread: positions in cm from the tile's origin. */
struct FHorizonTileData
{
	TArray<FVector> Positions;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	TArray<FVector2D> Weights1;
	TArray<FVector2D> Weights2;
	TArray<FColor> Colors;
	TArray<int32> Triangles;
	TArray<FVector> WaterPositions;
	/** The water's UVs as the map's water mesh has them (SimWaterSubsystem): map metres, and the true depth (M_Water's
	 *  shore, colour and opacity come from it; without it the surface is see-through). */
	TArray<FVector2D> WaterUV0;
	TArray<FVector2D> WaterUV2;
	TArray<int32> WaterTriangles;
	double BuildMs = 0.0;
};

/** One block of horizon plants: instance transforms (cm from the block's origin) by kind. */
struct FHorizonBlockData
{
	TArray<TArray<FTransform>> Instances;
	int32 Trees = 0;
};

/** A plant, cover or rock kind the horizon draws, copied from the terrain's (FTerrainEdgeKind). */
struct FHorizonKind
{
	TObjectPtr<UStaticMesh> Mesh = nullptr;
	TArray<TObjectPtr<UMaterialInterface>> Materials;
	float Scale = 1.0f;
	float Jitter = 0.15f;
	bool bCastShadow = true;
	float CullDistanceCm = 0.0f;
	float WindOffCm = 0.0f;
	bool bTree = false;
	bool bRock = false;
	float Amount = 0.0f;
};

/**
 * The land past the map's edge out to the horizon (docs/design/outer-land.md): the planet goes on instead of a grey void.
 * Only a picture: the sim's colony stays on its map. The ground comes from colony::OuterLand (made from the map's edge,
 * the world tile and its neighbours and the seed), drawn as a quadtree of tiles round the camera: 1 m between vertices
 * next to it and at the map's edge, coarser with distance, out to about 200 km, each tile lowered for the planet's
 * curvature, with skirts hiding the steps between sizes. Tiles are made off the game thread as the camera moves, so it
 * follows the camera anywhere (walking, driving or flying out). Trees (OuterLand::treeAt, the rule the sim's walkers
 * outside will use), bushes, grass and rocks like those at the map's edge are drawn within about 1.5 km of the camera.
 *
 * Console: Horizon.Enable, Horizon.Detail, Horizon.PlantRadius, Horizon.Curvature, Horizon.TileSpanKm, Horizon.EdgeLine.
 */
UCLASS()
class RIM3D_API UHorizonSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** The land the tiles are drawn from (null before the first build): sample it for anything that must agree with the picture. */
	const colony::OuterLand* GetOuterLand() const { return Land.Get(); }
	/** What the land beyond the map is drawn with (hidden aboard the imperial ship); null while nothing is drawn. */
	AActor* GetHorizonActor() const { return HorizonActor; }
	const FHorizonStats& GetStats() const { return Stats; }
	bool IsBuilt() const { return bBuilt; }
	/** True while tiles or plant blocks are still being made for where the camera is. */
	bool IsBusy() const { return !PendingTiles.IsEmpty() || !PendingBlocks.IsEmpty() || bWantRefresh; }
	/** The drawn ground height (world cm, curvature included) at a world point, or false if outside every tile. */
	bool GetDrawnHeight(const FVector& World, double& OutZ) const;
	/** Makes everything again (a new map, changed console values). */
	void RebuildAll();
	/** The edge line (shown in the overseer view, never while a landing film plays). */
	bool IsEdgeLineShown() const;
	/**
	 * Builds round this world point instead of the camera (a landing film readies the ground under the low shot while the
	 * camera is still kilometres up, docs/design/landing-system.md); null goes back to the camera. With `bNow` the tiles
	 * and plants wanted there are made at once (blocking, as at the first build).
	 */
	void SetFocus(const FVector* World, bool bNow);
	bool HasFocus() const { return bHasFocus; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FTile
	{
		UProceduralMeshComponent* Mesh = nullptr;
		int32 Level = 0;
		int32 Vertices = 0;
		bool bWater = false;
	};
	struct FBlock
	{
		TArray<UInstancedStaticMeshComponent*> Components;
		int32 Instances = 0;
		int32 Trees = 0;
	};

	void Teardown();
	void Setup();
	FVector CameraSim() const;
	void CollectTiles(const FVector& Camera, TArray<uint64>& Out) const;
	void CollectBlocks(const FVector& Camera, TArray<uint64>& Out) const;
	void Refresh(bool bBlocking);
	void UpdateSpeedLift(const FVector& Camera, float DeltaTime);
	void DropLeftBehind(const FVector& Camera);
	void ApplyTile(uint64 Key, FHorizonTileData& Data);
	void ApplyBlock(uint64 Key, FHorizonBlockData& Data);
	void RemoveTile(uint64 Key);
	void RemoveBlock(uint64 Key);
	void BuildEdgeLine();
	/** The work square's line on the ground (docs/design/areas.md), made again when the player moves it. */
	void BuildWorkLine();
	void UpdateEdgeLine();
	FVector TileOrigin(uint64 Key) const;

	UPROPERTY()
	TObjectPtr<AActor> HorizonActor;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> GroundMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> WaterMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> LineMaterial;
	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> EdgeLine;
	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> WorkLine;

	bool bHasFocus = false;
	FVector FocusWorld = FVector::ZeroVector;
	TSharedPtr<colony::OuterLand, ESPMode::ThreadSafe> Land;
	TSharedPtr<TArray<FHorizonKind>, ESPMode::ThreadSafe> Kinds;
	TMap<uint64, FTile> Tiles;
	TMap<uint64, FBlock> Blocks;
	TMap<uint64, TFuture<TSharedPtr<FHorizonTileData, ESPMode::ThreadSafe>>> PendingTiles;
	TMap<uint64, TFuture<TSharedPtr<FHorizonBlockData, ESPMode::ThreadSafe>>> PendingBlocks;
	TArray<uint64> WantedTiles;
	TArray<uint64> WantedBlocks;
	TWeakObjectPtr<USimSubsystem> Bridge;
	FVector BuiltOrigin = FVector::ZeroVector;
	FVector LastRefreshCamera = FVector(1.0e12);
	FVector LastTickCamera = FVector(1.0e12);
	double SpeedLift = 0.0;        // metres the land is drawn as from higher up while the camera flies fast
	double LastRefreshLift = 0.0;
	int32 BuiltGeneration = -1;
	float RefreshTimer = 0.0f;
	bool bBuilt = false;
	bool bTextured = false;
	bool bWantRefresh = false;
	bool bEdgeLineShown = false;
	int32 WorkLineHalf = 0;
	FHorizonStats Stats;
};
