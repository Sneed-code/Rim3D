#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "GlassHouseSubsystem.generated.h"

class AActor;
class UMaterialInterface;
class UProceduralMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;
class USimSubsystem;
namespace colony { class Sim; struct Event; }

/**
 * Glass houses on screen (sneed 2026-12-14, docs/design/glass-houses.md). The sim's GlassHouses says which rooms are
 * glass houses, their roof shape and rise; this draws:
 *  - every glass house wall (drawnBy "glassHouse"): a steel kick panel, thin 5 cm posts and rails, and a 3 cm pane between
 *    them, run from the cell's middle to each wall it joins. A broken pane leaves toothed shards in the frame. While a
 *    wall is being built it shows its stages: the frame rises first (up to the def's frameShare of the work), then the
 *    glass goes in from the bottom up. Plans are drawn as blue ghosts.
 *  - each house's glass roof, wall centre to wall centre over the wall tops: gable, arch or dome as the player chose, on
 *    steel ribs every metre with a ridge beam and glass gable ends. While the roof isn't finished only the ribs show.
 *  - the hose from each running irrigation unit to the wall it feeds.
 *  - glass shards that fly with physics when a pane breaks (the event's point, away from the shooter), tinkle down and
 *    fade after a while. Codex Astra's shard models (GH_Shard_01..12) when they are imported, thin boxes otherwise.
 *
 * Upper storeys hide with their level. Console: GlassHouses.Enable (0 draws none), GlassHouses.Shards (0 no shards).
 */
UCLASS()
class RIM3D_API UGlassHouseSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Glass wall cells drawn now, roofs drawn, shards flying, rebuilds so far (smoke tests). */
	int32 GetWallsDrawn() const { return WallsDrawn; }
	int32 GetRoofsDrawn() const { return RoofsDrawn; }
	int32 GetShardsLive() const { return Shards.Num(); }
	int32 GetRebuilds() const { return Rebuilds; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FShard
	{
		TWeakObjectPtr<UStaticMeshComponent> Mesh;
		float Age = 0.0f;
		float Life = 20.0f;
		FVector Scale = FVector::OneVector;
	};

protected:
	void Teardown();

private:
	void EnsureActor();
	void Rebuild();
	void ApplyVisibility(bool bForce);
	void LoadMaterials();
	uint64 WallSignature() const;
	void OnSimEvent(const colony::Event& Event);
	void SpawnShards(const colony::Event& Event);
	void TickShards(float DeltaTime);
	UProceduralMeshComponent* NewMesh(bool bCollision);

	UPROPERTY()
	TObjectPtr<AActor> DrawActor;

	/** One mesh per level for the walls (frame, glass, ghost sections), then one per roof, then the hoses. */
	UPROPERTY()
	TArray<TObjectPtr<UProceduralMeshComponent>> LevelMeshes;
	UPROPERTY()
	TArray<TObjectPtr<UProceduralMeshComponent>> RoofMeshes;
	TArray<int32> RoofLevels;
	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> HoseMesh;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> FrameMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> GlassMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> GhostMaterial;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMesh>> ShardMeshes;
	bool bShardMeshesAstra = false;

	TArray<FShard> Shards;
	/** Wall cells (ground index * kLevels + level) whose pane runs along x; for the shards' plane. */
	TMap<int64, bool> PaneAlongX;
	/** Glass shards land a moment after the break: their tinkle then. */
	TArray<TPair<float, FVector>> PendingTinkles;

	const colony::Sim* BuiltSim = nullptr;
	int32 BuiltGeneration = -1;
	uint64 Signature = ~0ULL;
	float SinceCheck = 0.0f;
	int32 ShownTop = -2;
	int32 WallsDrawn = 0;
	int32 RoofsDrawn = 0;
	int32 Rebuilds = 0;
	FVector BuiltOrigin = FVector::ZeroVector;

	TWeakObjectPtr<USimSubsystem> Bridge;
	FDelegateHandle EventHandle;
};
