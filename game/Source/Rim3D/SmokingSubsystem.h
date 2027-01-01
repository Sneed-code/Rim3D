#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Exhale.h"
#include "ColonySim/Things.h"

#include <string>

#include "SmokingSubsystem.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class USimSubsystem;

/** What smoking draws now (smoke test `smoking`). */
struct FSmokingStats
{
	int32 Smokers = 0;
	int32 Breaths = 0;     // breathed out since the world began
	int32 Puffs = 0;       // in the air
	float Oldest = 0.0f;   // seconds the oldest of them has hung there
	int32 Embers = 0;
	int32 Flames = 0;      // most lighters that burned at once
};

/**
 * The smoke people draw in and breathe out (docs/design/smoking.md). The clip says when the thing is at the lips, colony::exhale
 * what comes of it: the ember glows, the breath is held, goes out ahead, up, through the nose or in rings, spreads, hangs in a still
 * room and is carried off by the wind. Here it only gets the mouth, the hand and the air, and is drawn. `Smoking.Enable 0` hides it.
 */
UCLASS()
class RIM3D_API USmokingSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** How far somebody's lips are open to let a breath out, 0 to 1. */
	float GetBreathing(colony::Entity Who) const;
	const FSmokingStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FSmokerDrawn
	{
		colony::exhale::Smoker Rule;
		FVector Mouth = FVector::ZeroVector;  // world cm, for a breath that goes on after it has stopped
		FVector Ahead = FVector::ForwardVector;
		FVector Ember = FVector::ZeroVector;
		float FeetZ = 0.0f;
		bool bEmber = false;
		FVector Flame = FVector::ZeroVector;  // of the lighter in the other hand
		float Burns = 0.0f;                   // how high, 0 when it is out
		bool bBreathed = false;
		uint64 Seen = 0;
	};

	bool EnsureScene();
	void ReadPeople(const USimSubsystem& Source, float DeltaTime, const FVector& Camera);
	void Draw(const FVector& Camera);
	/** The hose from a water pipe to what somebody holds of it (WorkTools.json `link`, `from`). */
	void ReadHose(const USimSubsystem& Source, const std::string& Tool, const FVector& Tail, const FVector& Into, float FloorZ);

	TMap<uint32, FSmokerDrawn> Smokers;
	colony::exhale::Cloud Cloud;
	colony::exhale::Rules Rules;
	FSmokingStats Stats;
	int32 BuiltGeneration = -1;
	bool bNoArt = false;
	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder = nullptr;
	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> Smoke = nullptr;
	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> Embers = nullptr;
	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> Hoses = nullptr;
	TArray<FTransform> HoseLinks;
	bool bNoHose = false;
};
