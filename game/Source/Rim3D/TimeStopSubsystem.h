#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Things.h"

#include "TimeStopSubsystem.generated.h"

class AActor;
class UMaterialInstanceDynamic;
class UPostProcessComponent;
class UPrimitiveComponent;
class USimSubsystem;

/** What it did (smoke test `spells`, phase spells_time_stop). */
struct FTimeStopStats
{
	int32 Stops = 0;
	int32 Runs = 0;
	int32 StillFrames = 0;
	int32 MarkedMost = 0;    // parts of the caster kept in their colours
	float SlowestPace = 1.0f;
};

/**
 * Time stop (sneed 2026-12-28, docs/design/abilities.md "Time stop"). The sim says when time stands still and for whom; this holds the
 * world's clock (Rim3DSlowTime::SetStop, so water, leaves, flames, physics and every body stop by themselves), lets its caster's body run
 * on in real seconds, and shows it: space bends round whoever calls it, and all colour is gone at once as it stops, except from the caster, what they wear
 * and what they hold (option Look.TimeStopGrey). USoundSubsystem runs every other sound down and holds it; the spell's own are played here.
 */
UCLASS()
class RIM3D_API UTimeStopSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	bool IsOn() const { return bOn; }
	const FTimeStopStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	bool EnsureScene();
	void MarkFree();
	void ClearMarks(bool bAll);
	void Show();

	struct FWas
	{
		bool bDrawn = false;
		int32 Stencil = 0;
		uint64 Seen = 0;
	};

	TWeakObjectPtr<USimSubsystem> Bridge;
	TMap<TWeakObjectPtr<UPrimitiveComponent>, FWas> Marks;
	TWeakObjectPtr<AActor> FreeActor;
	FTimeStopStats Stats;
	colony::Entity Free = colony::kNoEntity;
	FVector Middle = FVector::ZeroVector;  // the middle of the bent space
	float StoppedFor = 0.0f;               // real seconds
	float RunsFor = 100.0f;                // real seconds since it runs again
	float Field = 0.0f;                    // metres of bent space round them,
	float Bend = 0.0f;                     // 0 to 1 how hard
	float Clock = 0.0f;
	bool bOn = false;
	bool bLastTold = false;                // the sound that says it is nearly over
	bool bArtTried = false;

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	UPROPERTY(Transient)
	TObjectPtr<UPostProcessComponent> Picture;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Look;
};
