#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "WaterfallSubsystem.generated.h"

class AActor;
class UMaterialInterface;
class UProceduralMeshComponent;
class USimSubsystem;
namespace colony { class Sim; struct Waterfall; }

/** How a fall comes down, where it is not a mountain's into its pool. */
struct FWaterfallShape
{
	double LipSpeed = 1.3;   // m/s the water leaves the lip at, outwards (ours, by eye)
	double StreamWidthM = 1.3;
	bool bToMist = false;    // blows away before it reaches the ground: no foot, a cloud where it goes
};

/** What the waterfall subsystem has built (smoke test `mountains`). */
struct FWaterfallStats
{
	int32 Falls = 0;      // off the mountains
	int32 SkyFalls = 0;   // off the floating rocks (docs/design/sky-rocks.md)
	int32 Sheets = 0;     // falling sheets drawn with M_Waterfall
	int32 Streams = 0;    // streams over the rock drawn with M_Water
	int32 Mists = 0;      // spray clouds drawn with M_WaterfallMist
	int64 Triangles = 0;
	int32 HeldSounds = 0; // waterfalls heard last frame
};

/**
 * The waterfalls off the mountain ranges (docs/design/mountains.md "Waterfalls"). The sim makes them with the map
 * (`Map::waterfalls`): a stream down the rock to a lip, a drop, and a plunge pool of real water (drawn and foamed by the
 * water subsystem from the pool's flow). This draws the rest, all cosmetic:
 * - the stream over the rock: a ribbon of M_Water along the sim's path, flowing down it;
 * - the falling sheet: two layers of M_Waterfall (translucent, streaks running down) along the free-fall curve from
 *   the lip to the pool, a little wider at the bottom;
 * - the spray at the foot: crossed soft quads of M_WaterfallMist;
 * - the sound: the Amb_Waterfall loop at the foot while the camera is within its range.
 * The floating rocks' falls (`SkyRocks::falls`) are drawn the same way, but fade into mist in the air.
 * M_Waterfall and M_WaterfallMist are made by the WaterArt commandlet; without them only the stream is drawn.
 * `Waterfalls.Enable 0` hides them all.
 */
UCLASS()
class RIM3D_API UWaterfallSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	bool IsBuilt() const { return Holder != nullptr; }
	const FWaterfallStats& GetStats() const { return Stats; }
	/** Builds every waterfall again from the sim now. */
	void RebuildAll();

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	void Reset();
	void BuildFall(const colony::Waterfall& Fall, int32 Index, const FWaterfallShape& Shape, UMaterialInterface* WaterMat, UMaterialInterface* SheetMat, UMaterialInterface* MistMat);
	UProceduralMeshComponent* NewMesh(const FString& Name);

	TWeakObjectPtr<USimSubsystem> Bridge;
	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder = nullptr;
	const colony::Sim* BuiltSim = nullptr;
	int32 BuiltGeneration = -1;
	FVector BuiltOrigin = FVector::ZeroVector;
	/** The foot of each fall in map cm (for the sound). */
	TArray<FVector> Feet;
	FWaterfallStats Stats;
};
