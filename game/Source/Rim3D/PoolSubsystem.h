#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "PoolSubsystem.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class UProceduralMeshComponent;
class USimSubsystem;
namespace colony { class Map; class Sim; struct Pool; }

/** What the pool subsystem draws now (smoke test `pool`). */
struct FPoolStats
{
	int32 Pools = 0;
	int32 Cells = 0;
	int32 Pieces = 0;         // edge stones, corners, steps, ladders, fittings
	int32 MissingMeshes = 0;  // pieces the codex-art step hasn't made
};

/**
 * Dug swimming pools (docs/design/pools.md "Models"): the tiled bottom and walls follow the sim's own floor (Map::poolFloor),
 * stones lie round the edge, steps and ladders stand where the sim has swimmers get in and out (Pool::fits). Drawn again only
 * when a pool changes shape. Plans and frames are UBuildingSubsystem's (visual.builtBy), the water USimWaterSubsystem's.
 * `Pool.Enable 0` hides it all.
 */
UCLASS()
class RIM3D_API UPoolSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	const FPoolStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	void Reset();
	bool Begin();
	void Rebuild();
	void BuildShell(const colony::Map& Map, const colony::Pool& Pool);
	void LayEdge(const colony::Map& Map, const colony::Pool& Pool);
	void LayFittings(const colony::Map& Map, const colony::Pool& Pool);

	TWeakObjectPtr<USimSubsystem> Bridge;
	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder = nullptr;
	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UInstancedStaticMeshComponent>> Pieces;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UProceduralMeshComponent>> Shells;

	const colony::Sim* BuiltSim = nullptr;
	int32 BuiltGeneration = -1;
	uint64 BuiltChanges = 0;
	FVector BuiltOrigin = FVector::ZeroVector;
	TMap<FString, TArray<FTransform>> Laid;
	TSet<FString> Missing;
	FPoolStats Stats;
};
