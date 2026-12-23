#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "TerrainDressSubsystem.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class USimSubsystem;
class UStaticMesh;
namespace colony { class Sim; class TerrainDress; }

/** What the terrain dressing has drawn (smoke test `mountains`). */
struct FTerrainDressStats
{
	int32 Kinds = 0;          // kit pieces the sim names
	int32 KindsWithMesh = 0;  // of those, the ones whose mesh was found
	int64 Instances = 0;      // pieces drawn now
	int64 Skipped = 0;        // pieces not drawn because their mesh is missing
	int32 Regions = 0;        // regions holding at least one piece
	int64 RegionRebuilds = 0; // regions rebuilt after a chunk changed (mining)
	double FullBuildMs = 0.0;
};

/**
 * The rock kit laid on the land by the sim's terrain rules (docs/design/terrain-rules.md). The sim decides every piece
 * (`colony::TerrainDress`: which kit mesh, where, turned and scaled how, by rules and the map's seed); this only draws
 * them, instanced, all cosmetic (no collision: the sim's rock cells are what blocks). The map is cut into regions of
 * 4 x 4 sim chunks (128 m); a region holds one instanced component per kit mesh and is rebuilt whole when the sim
 * rebuilds one of its chunks (a rock cell mined out). Kit meshes are /Game/Rim3D/Generated/Buildings/<Name>/SM_<Name>
 * (art step `rock-kit`); a missing one is skipped. `TerrainDress.Enable 0` hides it all.
 */
UCLASS()
class RIM3D_API UTerrainDressSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	bool IsBuilt() const { return Holder != nullptr; }
	/** What it is drawn with (hidden aboard the imperial ship); null before the first build. */
	AActor* GetHolder() const { return Holder; }
	const FTerrainDressStats& GetStats() const { return Stats; }
	/** Builds every region again from the sim now. */
	void RebuildAll();

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FDressRegion
	{
		/** One component per kit kind (index), null where the region has none of it. */
		TArray<UInstancedStaticMeshComponent*> Components;  // owned by Holder
		/** The sim chunk versions this region was built from, row by row over its chunks. */
		TArray<uint32> Versions;
		int64 Instances = 0;
	};

	void Reset();
	void LoadMeshes(const colony::TerrainDress& Dress);
	void BuildRegion(const colony::TerrainDress& Dress, int32 RX, int32 RY);
	bool RegionChanged(const colony::TerrainDress& Dress, int32 RX, int32 RY) const;

	TWeakObjectPtr<USimSubsystem> Bridge;
	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder = nullptr;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMesh>> Meshes;
	TArray<float> MeshScales;  // brings a reused mesh to its listed height
	TArray<uint8> MeshPlants;  // 1: a plant that isn't from the rock kit (no Y flip)
	TArray<FDressRegion> Regions;
	int32 RegionsX = 0;
	int32 RegionsY = 0;
	const colony::Sim* BuiltSim = nullptr;
	int32 BuiltGeneration = -1;
	int32 BuiltEnable = -1;
	FVector BuiltOrigin = FVector::ZeroVector;
	FTerrainDressStats Stats;
};
