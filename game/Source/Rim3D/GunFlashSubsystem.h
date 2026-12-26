#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/GunFlash.h"

#include "GunFlashSubsystem.generated.h"

class UPointLightComponent;
class USimSubsystem;

/**
 * Every gun's muzzle flash and its light (docs/design/gun-flash.md; sneed 2026-12-25: "fire arms dont create muzzle flash /
 * light in dark area"): hands, turrets, robots, aircraft and ships all call Fire. What it looks like and how bright it is
 * comes from one rule, ColonySim/GunFlash.h; the picture is UBlastFxSubsystem::SpawnGunFlash's.
 *
 * The light follows the camera's exposure, and both light and picture are drawn in at least two frames however slow the
 * game runs. A handful of real lights serve any number of guns: one a gun, the nearest to the camera first.
 *
 * Console: GunFlash.Enable, GunFlash.Light (times the light), GunFlash.Shadows (how many of the lights cast shadows).
 */
UCLASS()
class RIM3D_API UGunFlashSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** A gun fires: `Shooter` is its entity number (0 for nobody known), `Direction` the way the shot goes. */
	void Fire(uint32 Shooter, const FVector& Muzzle, const FVector& Direction, const colony::draw::GunFlashLook& Look);
	/** Only the light, for a spark or a short circuit: `Share` of a rifle flash's. */
	void Glint(const FVector& At, const FLinearColor& Color, float Share);
	/** Turns a brightness set for a rifle flash of 2,500 cd (the lights that ride bullets) into one for the camera as it is. */
	float GetLightScale() const;

	// --- For the smoke test ---
	/** Holds every flash fired from now on as it is at its brightest, for a still picture; false lets them go. */
	void SetHold(bool bInHold);
	int32 GetFired() const { return Fired; }
	int32 GetPictures() const { return Pictures; }
	int32 GetLightsGiven() const { return LightsGiven; }
	int32 GetLitNow() const;
	/** The fewest frames any finished light was seen in; 0 before one has finished. */
	int32 GetFewestFrames() const { return FewestFrames; }
	/** The brightest light now, candelas. */
	float GetBrightestCandelas() const;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FLit
	{
		uint32 Shooter = 0;
		float Peak = 0.0f;
		float Age = 0.0f;
		int32 Drawn = 0;
		uint64 LastFrame = 0;
		bool bOn = false;
	};

	void EnsureLights();
	void Light(uint32 Shooter, const FVector& At, const colony::draw::GunFlashLook& Look);
	float CameraEV() const;

	TWeakObjectPtr<USimSubsystem> Bridge;
	UPROPERTY()
	TObjectPtr<AActor> Holder;
	UPROPERTY()
	TArray<TObjectPtr<UPointLightComponent>> Lights;
	TArray<FLit> Lit;
	bool bHold = false;
	int32 Fired = 0;
	int32 Pictures = 0;
	int32 LightsGiven = 0;
	int32 FewestFrames = 0;
};
