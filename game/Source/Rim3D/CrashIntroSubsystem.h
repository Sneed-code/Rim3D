#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Entity.h"

#include "CrashIntroSubsystem.generated.h"

class ACameraActor;
class UStaticMeshComponent;
class USimSubsystem;

/**
 * The crash landing's opening shot (docs/design/crash-landing.md, sneed 2026-12-09): when a new colony lands and its people
 * start inside landing pods (the sim's InPod), the sim waits while the pods drop out of the sky with their thrusters
 * braking, the ship chunks come down as burning meteors ahead of them, and the camera rides beside your own pod. When it
 * smashes into the ground the screen goes black for a second, then fades in on the overseer view over the pods and the sim
 * starts: the hatches fall open and everyone steps out 1 to 3 s apart (the sim does that part).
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
		FVector From = FVector::ZeroVector;  // where it starts, high up
		bool bDown = false;
		UStaticMeshComponent* Mesh = nullptr;
	};

	void Finish();
	FVector FallerLocation(const FFaller& Faller, float T) const;
	void UpdateCamera(float DeltaTime);

	TWeakObjectPtr<USimSubsystem> BridgeSource;
	TObjectPtr<AActor> Holder;
	TObjectPtr<ACameraActor> Camera;
	TArray<FFaller> Fallers;
	bool bPlaying = false;
	bool bFinished = false;
	float Seconds = 0.0f;
	/** When the protagonist's pod hits (the fade to black starts), and when the black ends. */
	float MineImpactAt = -1.0f;
	int32 Impacts = 0;
	FVector CameraAt = FVector::ZeroVector;
	bool bCameraPlaced = false;
};
