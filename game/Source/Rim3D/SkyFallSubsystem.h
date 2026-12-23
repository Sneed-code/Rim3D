#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Defs.h"

#include "SkyFallSubsystem.generated.h"

class AActor;
class UMeshComponent;
class USimSubsystem;
namespace colony
{
	struct Event;
	struct Snapshot;
}

/**
 * Whatever the sim drops out of the sky, drawn on its way down (docs/design/mech-clusters.md "The fall"; sneed 2026-12-23:
 * "mech clusters ... have atmospheric entry etc so thats gotta look good"): the pieces of a Remnant cluster, the machines a
 * beacon calls, a raid that drops on the colony. One rule for all: the thing's own model flies the path of SkyFallPath.h and
 * UEntryFxSubsystem heats it by its own shape and size, white-hot and streaming high up, dull red and smoking lower down; a
 * machine brakes with a burst at the end, a building just hits. The blow throws up earth and dust as big as the thing is.
 * Driven by the sim's steps, so it stands still while the game is paused and carries on after a load.
 *
 * And what a standing cluster shows: the domes of its shields, the plume of a smoke or toxic spewer, arcs over the rest
 * (the def's `warCluster.fx`), sparks from a power cell about to go up. All cosmetic.
 */
UCLASS()
class RIM3D_API USkyFallSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** For the smoke test. */
	int32 GetFalling() const { return Bodies.Num(); }
	int32 GetLandings() const { return Landings; }
	int32 GetHeated() const { return Heated; }
	int32 GetDomesDrawn() const { return DomesDrawn; }

private:
	struct FBody
	{
		uint32 Id = 0;
		TWeakObjectPtr<AActor> Actor;
		TWeakObjectPtr<UMeshComponent> Mesh;
		int32 EntryHandle = 0;
		float SizeM = 1.0f;
		float SmokeDebt = 0.0f;
		bool bMachine = false;
		bool bBoomed = false;
		bool bSeen = false;
	};

	/** A piece of a cluster that shows something while it stands. */
	struct FGlow
	{
		float DomeDebt = 0.0f;
		float PlumeDebt = 0.0f;
		float ArcDebt = 0.0f;
	};

	/** The way over the ground the last piece drawn was flying: a landing throws its dust on along it. */
	FVector FallWay = FVector::ZeroVector;

	void OnSimEvent(const colony::Event& Event);
	void DrawFalls(USimSubsystem& Bridge, const colony::Snapshot& Now, float DeltaTime);
	void DrawClusters(USimSubsystem& Bridge, const colony::Snapshot& Now, float DeltaTime);
	bool MakeBody(USimSubsystem& Bridge, FBody& Body, colony::DefId Def, colony::DefId Stuff);
	void DropBody(FBody& Body);
	void Clear();

	TWeakObjectPtr<USimSubsystem> BridgeSource;
	FDelegateHandle EventHandle;
	TArray<FBody> Bodies;
	TMap<uint32, FGlow> Glows;
	const void* LastSim = nullptr;
	int32 Landings = 0;
	int32 Heated = 0;
	int32 DomesDrawn = 0;
	FRandomStream Random = FRandomStream(0x5CF);
};
