#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Grid.h"
#include "IsmDiff.h"

#include "FeastDressSubsystem.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class UPointLightComponent;
class UStaticMesh;
class USimSubsystem;

/** What a smoke test asks about. */
struct FFeastDressStats
{
	int32 Poles = 0;
	int32 Lines = 0;
	int32 Lanterns = 0;
	int32 Plates = 0;
	int32 Missing = 0;  // models that are not imported on this PC
};

/**
 * What stands round a feast, a wedding or a holiday (docs/design/gatherings.md): the poles the colonists have put up, bunting
 * and lanterns between them, the meals on the table and the day's own thing (the pod plate, the buckets). All of it comes from
 * Snapshot::gathering and is laid again only when that changed. Cosmetic, nobody bumps into it.
 *
 * Console: Feast.Dress 0 draws none of it.
 */
UCLASS()
class RIM3D_API UFeastDressSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	const FFeastDressStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FLayer
	{
		UInstancedStaticMeshComponent* Component = nullptr;
		FIsmDiff Diff;
	};

	void Clear();
	bool MakeHolder();
	UStaticMesh* Model(const FString& Name);
	void Lay(const USimSubsystem& Bridge);
	void PlacePlates(const USimSubsystem& Bridge, TMap<UStaticMesh*, TArray<FTransform>>& Batches);

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UStaticMesh>> Models;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UPointLightComponent>> Lights;

	TMap<UStaticMesh*, FLayer> Layers;
	FFeastDressStats Stats;
	const void* DrawnSim = nullptr;
	uint64 Signature = 0;
};
