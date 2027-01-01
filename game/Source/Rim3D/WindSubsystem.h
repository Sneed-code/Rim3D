#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/BlastAir.h"

#include "WindSubsystem.generated.h"

class UMaterialParameterCollection;
class USimSubsystem;

/**
 * The wind everything is drawn with (docs/design/weather.md "Wind"): one direction, strength and travelling gust waves for
 * the whole map, from the sim's weather (Weather::windStrength and windDirection), eased so it never jumps.
 *
 * - Plants: written every frame into MPC_Wind (made by the FoliageMaterials commandlet), which every plant material reads
 *   in its world position offset: grass and bushes bend from the foot, trees lean at the trunk, bob at the branches and
 *   flutter at the leaves, and gust waves roll across fields downwind. Costs nothing per plant on the CPU.
 * - Smoke, embers, blast clouds, rain and snow drift along GetVelocity / GetVelocityAt; strand hair outdoors is pushed by it.
 *
 * Console: Wind.Enable, Wind.Force (a strength to show instead of the weather's, -1 off), Wind.ForceDir (degrees, -1 off),
 * Wind.Plants, Wind.Hair, Wind.MetresPerSecond, Wind.GustWave.
 */
UCLASS()
class RIM3D_API UWindSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** The way it blows now (unit, on the ground plane). */
	FVector GetDirection() const { return FVector(Direction.X, Direction.Y, 0.0); }
	/** Its strength as the weather has it (0 still, 1 a fresh breeze, 2.6 a storm's top gust), eased. */
	float GetStrength() const { return Strength; }
	/** The wind's velocity in cm/s, with no gust. */
	FVector GetVelocity() const;
	/** The wind's velocity in cm/s at a world point, with the gust passing there; zero under a roof. */
	FVector GetVelocityAt(const FVector& World) const;
	/** The air's velocity strand hair feels at a world point (Wind.Hair's share of GetVelocityAt), cm/s. */
	FVector GetHairWindAt(const FVector& World) const;
	/** 0 to 1: how much of a gust is passing a world point now (the same waves the plants show). */
	float GetGustAt(const FVector& World) const;
	/** A blast there: the air it shoves outward is felt by all that feels the wind, for a moment (ColonySim/BlastAir.h). */
	void Blow(const FVector& World, float RadiusM, bool bFire);
	const colony::BlastAirs& GetBlasts() const { return Blasts; }
	/** "calm", "breezy", "windy" or "storm winds", as the HUD says it. */
	FString GetLevelName() const;
	/** True once MPC_Wind was found (plants follow the weather's wind). */
	bool HasPlantWind() const { return WindCollection != nullptr; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	bool IsUnderRoof(const FVector& World) const;

	TWeakObjectPtr<USimSubsystem> Bridge;
	colony::BlastAirs Blasts;  // world metres
	UPROPERTY()
	TObjectPtr<UMaterialParameterCollection> WindCollection;
	bool bLookedForCollection = false;
	bool bStarted = false;
	FVector2D Direction = FVector2D(0.0, 1.0);
	float Strength = 0.6f;
	/** Radians, wrapped: how far the gust waves have travelled (integrated, so a change of speed never jumps them). */
	float GustPhase = 0.0f;
	float WaveLengthCm = 2600.0f;
};
