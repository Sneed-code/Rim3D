#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Entity.h"

#include "CrashIntroSubsystem.generated.h"

class ACameraActor;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UNiagaraComponent;
class UNiagaraSystem;
class UPointLightComponent;
class UStaticMeshComponent;
class USimSubsystem;

namespace colony
{
	class Def;
}

/**
 * How a landing from the sky is filmed and drawn: the Unreal half of a `Landings` def (docs/design/landing-system.md,
 * sneed 2026-12-10: "set up a system for similar landings in the future (jump pods etc) so we can re-use the assets").
 * The sim's half (what comes down, where it scatters) is colony::SkyLanding.
 */
struct FLandingFilm
{
	FString Name;
	// The high shot: re-entry from HighTopCm down to HighEndCm, a shallow plunge (HighSlant across per down), the vehicles in
	// a formation HighSpread times wider than where they land.
	float HighSeconds = 5.0f;
	float HighTopCm = 4200000.0f;
	float HighEndCm = 1200000.0f;
	float HighSlant = 1.4f;
	float HighSpread = 14.0f;
	// How fast the high shot really moves in the world (0: the true plunge from HighTopCm to HighEndCm). The live plasma
	// grid needs its gas to stream through it, so a few tens of metres a second.
	float HighSpeedCm = 6000.0f;
	float DipSeconds = 0.35f;
	// The low shot: from LowHeightCm to the ground in FallSeconds; the debris from DebrisHeightCm.
	float LowHeightCm = 120000.0f;
	float FallSeconds = 6.5f;
	float DebrisHeightCm = 160000.0f;
	// Seconds between one touchdown and the next (random in the range), and how far through the order yours comes.
	float StaggerMin = 0.7f;
	float StaggerMax = 2.4f;
	float MineShare = 0.4f;
	// After the last touchdown: the camera holds this long, then glides into the overseer view over BlendSeconds.
	float WatchSeconds = 1.6f;
	float BlendSeconds = 3.0f;
	// Entry: a live Niagara system over the heat shield (the plasma sheath), its grid resolution and box (cm, x y across,
	// z along the flight), the shield's own glow, the trail left lower down, sparks shed, heat haze.
	FString PlasmaSystem;
	int32 PlasmaResolution = 96;
	FVector PlasmaBoxCm = FVector(900.0, 900.0, 3000.0);
	bool bShieldGlow = true;
	FString SmokeTrail = TEXT("missile");
	bool bSparks = true;
	bool bHaze = true;
	// Entry heating by the rules (UEntryFxSubsystem, docs/design/entry-fx.md): how fast the vehicles really fly through the
	// high shot (m/s, at its top and its end) and the debris in the low shot, and the debris already burning (K).
	bool bEntryRules = true;
	float EntrySpeedTopMps = 6500.0f;
	float EntrySpeedEndMps = 1200.0f;
	float DebrisSpeedMps = 3500.0f;
	float DebrisHullK = 1900.0f;
	// The braking burn: from this share of the low fall, this many jets, their trail.
	float BurnFrom = 0.55f;
	int32 Jets = 4;
	FString BurnTrail = TEXT("rocket");
	// Touchdown.
	float ImpactEarth = 1.4f;
	float ImpactDust = 2.0f;
	float ImpactShake = 1.6f;
	FString SoundEntry = TEXT("Pod_Reentry");
	FString SoundBoom = TEXT("Pod_SonicBoom");
	FString SoundFall = TEXT("Pod_Fall");
	FString SoundBurn = TEXT("Pod_Thrusters");
	FString SoundImpact = TEXT("Pod_Impact");
	FString SoundDebris = TEXT("Meteor_Roar");
	FString SoundDebrisImpact = TEXT("Meteor_Impact");

	/** Reads the def's film, entry, burn, impact and sounds; anything missing keeps the value above. */
	void Read(const colony::Def& Def);
};

/**
 * Landings from the sky, filmed (docs/design/landing-system.md, crash-landing.md). The crash landing's opening shot is the
 * first user: when a new colony lands and its people start inside landing pods (the sim's InPod), the sim waits while the
 * film plays. High up the pods plunge into the atmosphere heat shield first in a loose formation, each wrapped in a live
 * Niagara plasma sheath over its glowing shield, shedding sparks; a short dip to black; then lower down they drop like
 * stones with smoke trails, the ship chunks streaking in ahead, braking jets lighting, and they hit the ground one after
 * another (sneed 2026-12-10: "stagger the landings, locations and orientations"). Each stand-in hands over to the real pod
 * the moment it lands (the same model in the same place: nothing vanishes), the camera pulls up to watch the rest come
 * down, then glides into the overseer view as the clock starts (no cut to black).
 *
 * The ground below is made ready before the low shot (the horizon's tiles round the landing site, textures streamed for
 * the camera's path), and the map's edge line stays hidden while the film runs.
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
	/** Touchdown times of the pods (seconds into the film), in landing order: the smoke test checks they are staggered. */
	const TArray<float>& GetTouchdowns() const { return Touchdowns; }
	/** Live Niagara plasma sheaths started this film (0 means the material fallback drew it). */
	int32 GetPlasmaSims() const { return PlasmaSims; }
	const FLandingFilm& GetFilm() const { return Film; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FFaller
	{
		colony::Entity Thing = colony::kNoEntity;
		bool bMeteor = false;
		bool bMine = false;      // the protagonist's pod: the camera rides with it
		float Start = 0.0f;      // seconds into the film its low fall starts
		float Duration = 5.0f;   // seconds to the ground
		float Lag = 0.0f;        // seconds behind your pod (negative: ahead), its place in the high formation
		FTransform Landed;       // where it stands when down (world)
		FVector From = FVector::ZeroVector;  // where it starts the low shot
		FVector Spread = FVector::ZeroVector;  // its place in the formation: from your pod's landing spot to its own
		float SwayPhase = 0.0f;
		bool bDown = false;
		float HandedAt = -1.0f;  // when the real one was shown (the stand-in goes a moment later)
		UStaticMeshComponent* Mesh = nullptr;
		/** Re-entry: the glow over the heat shield, the wake (only without the Niagara sheath), the light they give. */
		UStaticMeshComponent* Cap = nullptr;
		UStaticMeshComponent* Wake = nullptr;
		UStaticMeshComponent* WakeOuter = nullptr;
		UPointLightComponent* Glow = nullptr;
		UNiagaraComponent* Plasma = nullptr;
		/** Its entry heating drawn by UEntryFxSubsystem (0: the old shells above draw it). */
		int32 EntryHandle = 0;
		float SparkDebt = 0.0f;
		float RadiusCm = 100.0f;  // the model's half width
	};

	void ReadFilm();
	void Finish(bool bSkipped);
	/** Where a pod is in the high shot (U 0 to 1 through it) and in the low one (T 0 to 1 to the ground). */
	FVector HighLocation(const FFaller& Faller, float U) const;
	FVector FallerLocation(const FFaller& Faller, float T) const;
	void UpdateCamera(float DeltaTime);
	/** Where the camera starts the low shot (the ground is made ready for it while the high shot plays). */
	FVector LowShotCamera() const;
	void MakePlasma(FFaller& Faller);
	/** The plasma round a faller this frame: `Heat` 0 (none) to 1, the way it flies `Way`, its heat shield's middle `Front`. */
	void UpdatePlasma(FFaller& Faller, float Heat, const FVector& Front, const FVector& Way, float Scale, float DeltaTime);
	bool InHighShot() const;
	/** The real pod or chunk shows where the stand-in landed (nothing is hidden any more once all are down). */
	void HandOver(FFaller& Faller);
	void PrepareGround(bool bBlocking);

	TWeakObjectPtr<USimSubsystem> BridgeSource;
	TObjectPtr<AActor> Holder;
	TObjectPtr<ACameraActor> Camera;
	TArray<FFaller> Fallers;
	TArray<colony::Entity> StillHidden;
	TArray<float> Touchdowns;
	FLandingFilm Film;
	bool bPlaying = false;
	bool bFinished = false;
	float Seconds = 0.0f;
	/** When your pod hit, when the last one hit, and whether the dip between the shots has run. */
	float MineImpactAt = -1.0f;
	float LastImpactAt = -1.0f;
	float SkippedAt = -1.0f;
	bool bCutDone = false;
	bool bCutFading = false;
	bool bLowGroundReady = false;
	TObjectPtr<UMaterialInterface> PlasmaMaterial;
	bool bPlasmaTried = false;
	TObjectPtr<UNiagaraSystem> PlasmaSystemAsset;
	bool bPlasmaSystemTried = false;
	int32 PlasmaSims = 0;
	int32 Impacts = 0;
	FVector CameraAt = FVector::ZeroVector;
	FVector WatchFrom = FVector::ZeroVector;
	FVector WatchAt = FVector::ZeroVector;
	bool bCameraPlaced = false;
};
