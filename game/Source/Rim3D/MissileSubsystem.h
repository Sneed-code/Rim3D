#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "MissileSubsystem.generated.h"

class UStaticMesh;
class UStaticMeshComponent;
class USimSubsystem;
namespace colony { struct Event; }

/**
 * Cruise missiles on their launchers and burrowing creatures underground, all cosmetic (docs/design/artillery.md "Cruise
 * missile", docs/design/monsters.md "Burrowers"). A launcher whose def has visual.missile and fuel in it shows the missile
 * standing on it; when it fires (MissileLaunched) the missile is hidden and the pad blasts smoke and fire out of its trench.
 * The flight itself is the overhead shell drawn by the shooter feel (visual.noseUp) with its "missile" trail.
 * A burrowed creature (Snapshot::burrows) pushes a ridge of churned earth along the ground; its dive and emergence
 * (BurrowDived, BurrowEmerged) throw up a burst of soil.
 *
 * Console: Missile.Enable (0 draws none of it).
 */
UCLASS()
class RIM3D_API UMissileSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	// --- For the smoke test ---
	int32 GetMissilesShown() const { return Shown.Num(); }
	int32 GetTrailsDrawn() const { return TrailsDrawn; }

private:
	void OnSimEvent(const colony::Event& Event);
	UStaticMesh* FindMesh(const FString& Path);

	UPROPERTY(Transient)
	TObjectPtr<USimSubsystem> Bridge;

	UPROPERTY(Transient)
	TMap<uint32, TObjectPtr<UStaticMeshComponent>> Shown;

	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UStaticMesh>> Meshes;

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;

	/** Launchers that just fired, by sim id, and the real seconds left before they may show a missile again. */
	TMap<uint32, float> Fired;
	FDelegateHandle EventHandle;
	int32 TrailsDrawn = 0;
	int32 Generation = -1;
};
