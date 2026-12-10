#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Entity.h"

#include "CrashIntroSubsystem.generated.h"

class ACameraActor;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UStaticMeshComponent;
class USimSubsystem;

/**
 * The crash landing's opening shot (docs/design/crash-landing.md, sneed 2026-12-09, redone 2026-12-10): when a new colony
 * lands and its people start inside landing pods (the sim's InPod), the sim waits while the film plays in two shots. High
 * up (42 km down to 12 km, about 6 km/s) the pods plunge into the atmosphere heat shield first in a formation, each wrapped
 * in a glowing plasma shock layer with a long ionised wake (meshes in M_ReentryPlasma, lit by their own light), the camera
 * riding beside yours. A short dip to black, then lower down (1.2 km) without fire: they drop like stones, the ship chunks
 * streak in ahead of them, the four braking jets light, and all the pods hit the ground together. The screen goes black
 * for a second, then fades in slowly on the overseer view over the pods and the sim starts: the hatches fall open and
 * everyone walks down their ramps 1 to 3 s apart (the sim does that part).
 *
 * All cosmetic: the real pods and chunks already stand where they land (hidden while their stand-ins fall). Esc, Space or
 * a click skips it. Console: Intro.Play replays it over the current pods (if the sim is still at its first second).
 */
UCLASS()
class RIM3D_API UCrashIntroSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Starts the shot if the colony has people in pods and has not run a step yet; false means land straight away. */
	bool Begin();
	bool IsPlaying() const { return bPlaying; }
	/** For the smoke test: how far in (seconds), pods and meteors drawn, impacts so far. */
	float GetSeconds() const { return Seconds; }
	int32 GetFallers() const { return Fallers.Num(); }
	int32 GetImpacts() const { return Impacts; }
	bool HasFinished() const { return bFinished; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FFaller
	{
		colony::Entity Thing = colony::kNoEntity;
		bool bMeteor = false;
		bool bMine = false;      // the protagonist's pod: the camera rides with it
		float Start = 0.0f;      // seconds into the shot it appears
		float Duration = 5.0f;   // seconds to the ground
		FTransform Landed;       // where it stands when down (world)
		FVector From = FVector::ZeroVector;  // where it starts the low shot, 1.2 km up (meteors 1.6 km)
		FVector Spread = FVector::ZeroVector;  // a pod's place in the formation: from your pod's landing spot to its own
		float SwayPhase = 0.0f;
		bool bDown = false;
		UStaticMeshComponent* Mesh = nullptr;
		/** Re-entry: the glowing shock layer over the heat shield, the wake streaming behind, and the light they give. */
		UStaticMeshComponent* Cap = nullptr;
		UStaticMeshComponent* Wake = nullptr;
		UStaticMeshComponent* WakeOuter = nullptr;
		UPointLightComponent* Glow = nullptr;
		float RadiusCm = 100.0f;  // the model's half width
	};

	void Finish();
	/** Where a pod is in the high shot (U 0 to 1 through it) and in the low one (T 0 to 1 to the ground). */
	FVector HighLocation(const FFaller& Faller, float U) const;
	FVector FallerLocation(const FFaller& Faller, float T) const;
	void UpdateCamera(float DeltaTime);
	void MakePlasma(FFaller& Faller);
	/** The plasma round a faller this frame: `Heat` 0 (none) to 1, the way it flies `Way`, its heat shield's middle `Front`. */
	void UpdatePlasma(FFaller& Faller, float Heat, const FVector& Front, const FVector& Way, float Scale);
	bool InHighShot() const;

	TWeakObjectPtr<USimSubsystem> BridgeSource;
	TObjectPtr<AActor> Holder;
	TObjectPtr<ACameraActor> Camera;
	TArray<FFaller> Fallers;
	bool bPlaying = false;
	bool bFinished = false;
	float Seconds = 0.0f;
	/** When the protagonist's pod hits (the fade to black starts), and when the black ends. */
	float MineImpactAt = -1.0f;
	bool bCutDone = false;
	bool bCutFading = false;
	TObjectPtr<UMaterialInterface> PlasmaMaterial;
	bool bPlasmaTried = false;
	int32 Impacts = 0;
	FVector CameraAt = FVector::ZeroVector;
	bool bCameraPlaced = false;
};
