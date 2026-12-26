#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "DarkSightSubsystem.generated.h"

class AActor;
class UPointLightComponent;
class UPostProcessComponent;
class USimSubsystem;

/**
 * Dark sight (sneed 2026-12-09: "in pitch black rooms i want some light, as a setting i can toggle"): a soft, shadowless
 * fill light over the pawn you play, faded in only while it stands in a roofed cell the sim says is dark (no lamp, no
 * window light). Settings > Graphics "Light in pitch-black rooms" (Look.DarkSight, on by default). Cosmetic only: the
 * sim's own light (work speed, mood) is unchanged.
 *
 * With the dark vision talent (talents.md) the fill is stronger, reaches further and works outdoors at night too, whatever
 * that setting says, and a key (on the action bar, ] at first) turns night vision on: a brightened, green, slightly grainy picture.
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
	/** Night vision, for the body you play while it has the dark vision talent; switched off by itself without it. */
	void ToggleNightVision() { bNightVision = !bNightVision; }
	bool IsNightVisionOn() const { return bNightVision; }
	/** How far night vision has faded in, 0 to 1 (smoke tests). */
	float GetNightVisionStrength() const { return NightStrength; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	void MakeParts();
	/** Night vision's picture, faded by NightStrength; Dark (0 to 1) is how dark it is where you stand. */
	void ShowNightVision(float Dark);

	TWeakObjectPtr<USimSubsystem> BridgeSource;
	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	UPROPERTY(Transient)
	TObjectPtr<UPointLightComponent> Light;
	UPROPERTY(Transient)
	TObjectPtr<UPostProcessComponent> NightPicture;
	float Strength = 0.0f;
	/** 0 the plain fill, 1 the talent's. */
	float TalentShare = 0.0f;
	bool bNightVision = false;
	float NightStrength = 0.0f;
	/** The darkness as last seen, eased, so that a doorway doesn't flash. */
	float NightDark = 1.0f;
};
