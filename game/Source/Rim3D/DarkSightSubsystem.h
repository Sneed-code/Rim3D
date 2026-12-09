#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "DarkSightSubsystem.generated.h"

class AActor;
class UPointLightComponent;
class USimSubsystem;

/**
 * Dark sight (sneed 2026-12-09: "in pitch black rooms i want some light, as a setting i can toggle"): a soft, shadowless
 * fill light over the pawn you play, faded in only while it stands in a roofed cell the sim says is dark (no lamp, no
 * window light). Settings > Graphics "Light in pitch-black rooms" (Look.DarkSight, on by default). Cosmetic only: the
 * sim's own light (work speed, mood) is unchanged.
 */
UCLASS()
class RIM3D_API UDarkSightSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** How strong the fill light is now, 0 to 1 (smoke tests). */
	float GetStrength() const { return Strength; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	TWeakObjectPtr<USimSubsystem> BridgeSource;
	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	UPROPERTY(Transient)
	TObjectPtr<UPointLightComponent> Light;
	float Strength = 0.0f;
};
