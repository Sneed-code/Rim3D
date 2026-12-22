#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/EntryHeat.h"

#include "EntryFxSubsystem.generated.h"

class AActor;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMeshComponent;
class UPointLightComponent;
class UProceduralMeshComponent;

/**
 * Atmospheric entry heating drawn on anything that plunges into the air (docs/design/entry-fx.md; sneed 2026-12-21: "the
 * atmosphere entry is just a basic low poly fire thing ... trailing fumes are the same ... this has to be a rule too -
 * that can be applied to other stuff of all shapes and sizes").
 *
 * One rule for every shape and size: a caller hands over any static or skeletal mesh (a landing pod, a ship chunk, a drop
 * pod, a mech, a whole ship) and, each frame, how fast it really flies and how high it is. The physics (colony::entry,
 * EntryHeat.h, numbers in data/defs/Rules/EntryRules.json) turns that into how hot its air and hull are, and the drawing
 * follows the body's own shape:
 * - the plasma sheath: the body's own mesh drawn three more times with M_EntrySheath, pushed off its surface by the bow
 *   shock's standoff, its back streamed out into the wake (a hot inner sheath, the faint outer shock opening to its cone,
 *   the long glowing wake), white-hot at the nose, orange over the shoulders, red to violet down the wake, ragged streaks
 *   rushing back. No sphere or box stand-in: a pod gets a pod-shaped sheath, a mech a mech-shaped one;
 * - the hull's own glow: an overlay (M_EntryHullHeat) of blackbody colour on the windward skin at the skin's temperature,
 *   heating over a second or so and cooling slowly, so it still glows dull red after the plasma has gone;
 * - the ionised trail left in the sky: a camera-facing ribbon along the path it flew (M_EntryTrail), widening and fading;
 * - smoke: while the skin is hot it smokes (the game's photographed smoke, UBlastFxSubsystem::AddEntrySmoke), puffs laid
 *   by distance flown so a fast body leaves a line, not beads, swelling and thinning and drifting on the wind;
 * - burning flakes shed off it and the light it throws, by the size of its front.
 *
 * All cosmetic. Without the art (art step fight-materials) Begin returns 0 and the caller draws its own fallback.
 * Console: Entry.Fx 0 turns it off; Entry.Bright scales all of it; Entry.Log 1 logs each body's numbers once a second.
 */
UCLASS()
class RIM3D_API UEntryFxSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual void Deinitialize() override;
	/** The bodies' parts and materials: plain structs, so the garbage collector is told of them here. */
	static void AddReferencedObjects(UObject* InThis, FReferenceCollector& Collector);

	/** True when the materials are there and Entry.Fx is on. */
	bool IsReady();
	/**
	 * Starts drawing entry heating on `Body` (any static or skeletal mesh component). `Bluntness` 1 for a blunt nose (a
	 * heat shield, a rock), below 1 for a pointed one. Returns a handle above 0, or 0 when it can't (no art, off, full).
	 */
	int32 Begin(UMeshComponent* Body, float Bluntness = 1.0f);
	/**
	 * The flight this frame as the air sees it: the way it flies (world), its true speed (m/s) and its height above sea
	 * level (m). A film may move a body slowly while it is "really" doing 6 km/s at 40 km. Not called in a frame, the
	 * body's own world motion and height (plus Entry.AltitudeM) are used.
	 */
	void SetFlight(int32 Handle, const FVector& Way, float SpeedMps, float AltitudeM);
	/** Holds the hull at least this hot (K) for now: a chunk already burning when it comes into view. */
	void SetHullAtLeast(int32 Handle, float Kelvin);
	/** Stops it: the sheath, glow and light go at once; the trail and the smoke fade out where they are. */
	void End(int32 Handle);
	void EndAll();

	/** For the smoke test: bodies drawn, this body's plasma (0 to 1) and hull temperature (K), smoke puffs made. */
	int32 GetActive() const;
	float GetPlasma(int32 Handle) const;
	float GetHullK(int32 Handle) const;
	int32 GetSmokePuffs() const { return SmokePuffs; }
	int32 GetSheathFrames() const { return SheathFrames; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FTrailPoint
	{
		FVector At = FVector::ZeroVector;
		float Age = 0.0f;
		float Glow = 0.0f;  // the plasma when it was laid
	};

	struct FBody
	{
		int32 Handle = 0;
		TWeakObjectPtr<UMeshComponent> Body;
		float Bluntness = 1.0f;
		/** The model's own box (cm, unscaled) and the scale it is drawn at. */
		FBox LocalBox = FBox(ForceInit);
		/** The three sheath layers (the body's mesh again) and their materials: inner sheath, outer shock, wake. */
		TArray<TObjectPtr<UMeshComponent>> Layers;
		TArray<TObjectPtr<UMaterialInstanceDynamic>> LayerMids;
		TObjectPtr<UMaterialInstanceDynamic> HullMid;
		TObjectPtr<UMaterialInterface> OldOverlay;
		TObjectPtr<UPointLightComponent> Light;
		TObjectPtr<UProceduralMeshComponent> Trail;
		TObjectPtr<UMaterialInstanceDynamic> TrailMid;
		TArray<FTrailPoint> Points;
		bool bFlightSet = false;
		FVector Way = FVector::DownVector;
		float SpeedMps = 0.0f;
		float AltitudeM = 0.0f;
		FVector LastAt = FVector::ZeroVector;
		bool bHasLast = false;
		float HullK = colony::entry::kAmbientK;
		float HullFloorK = 0.0f;
		float SmokeDebtCm = 0.0f;
		float SparkDebt = 0.0f;
		float LogDebt = 0.0f;
		colony::entry::EntryLook Look;
		bool bEnding = false;
		float EndAge = 0.0f;
		bool bSheathShown = false;
	};

	bool LoadArt();
	void ReadRules();
	void MakeLayers(FBody& Entry, UMeshComponent& Body);
	void DropBodyParts(FBody& Entry);
	FBody* Find(int32 Handle);
	const FBody* Find(int32 Handle) const;
	void StepBody(FBody& Entry, float DeltaTime, const FVector& Eye);
	void DrawTrail(FBody& Entry, const FVector& Eye, float Across);

	UPROPERTY()
	TObjectPtr<AActor> Holder;
	TArray<FBody> Bodies;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> SheathMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> HullMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> TrailMaterial;
	bool bArtTried = false;
	bool bRulesRead = false;
	colony::entry::EntryRules Rules;
	/** The look half of EntryRules (colours, brightness, limits). */
	FLinearColor SheathCore = FLinearColor(1.0f, 0.85f, 0.6f);
	FLinearColor SheathHot = FLinearColor(1.0f, 0.42f, 0.08f);
	FLinearColor SheathEdge = FLinearColor(1.0f, 0.18f, 0.035f);
	FLinearColor WakeTail = FLinearColor(0.7f, 0.12f, 0.3f);
	FLinearColor SmokeTint = FLinearColor(0.33f, 0.31f, 0.29f);
	float SheathBright = 5.0f;
	float ShockBright = 1.2f;
	float WakeBright = 1.8f;
	float TrailBright = 1.2f;
	float HullBright = 6.0f;
	float SmokeOpacity = 0.75f;
	int32 MaxBodies = 24;
	int32 TrailPoints = 64;
	int32 NextHandle = 1;
	int32 SmokePuffs = 0;
	int32 SheathFrames = 0;
	float Clock = 0.0f;
	FRandomStream Random = FRandomStream(0xE17);
};
