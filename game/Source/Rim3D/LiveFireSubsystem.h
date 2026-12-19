#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "LiveFireSubsystem.generated.h"

class AActor;
class USceneComponent;
class UNiagaraComponent;
class UNiagaraSystem;
class UStaticMesh;

/** Which detail a live fire runs at (docs/design/live-fire.md "Range rules"). */
enum class ELiveFireTier : uint8
{
	None,
	Near,
	Mid,
	Far,
};

/**
 * Live 3D fire (sneed 2026-12-10: "flipbooks look terrible i can tell even from a distance ... i really wanna see what
 * niagara can pull off"; docs/design/live-fire.md): every fire the player can see is a real 3D gas simulation on the GPU
 * (the Niagara Fluids fire templates, copied and tuned by the LiveFireArt commandlet), not a flipbook. Cosmetic only: the
 * sim decides what burns; UFireSubsystem and UBlastFxSubsystem say where, every frame, and draw their old flames only
 * where this answers false (beyond the range or the budget, or while a new simulation is still catching).
 *
 * - **Ground fire** (burning cells, lamps' flames, burning fuel pools): gathered into blocks of Fire.Live.BlockM; each
 *   block with fire is one simulation sized to the fire in it.
 * - **Burning bodies**: a moving-grid simulation that follows the body, the body's physics asset a solid the gas flows
 *   round, so flames lick up and around the limbs. Char on the skin is UGrimeSubsystem's.
 *
 * Range rules: within Fire.Live.NearM a fire runs at Fire.Live.NearRes cells across, to Fire.Live.MidM at MidRes, to
 * Fire.Live.FarM at FarRes. A budget (Fire.Live.MaxSims, Fire.Live.BudgetCells) drops the farthest a tier at a time when
 * a big blaze would cost too much. A fire that changes tier starts a new simulation and lets the old one burn out (its gas
 * fades naturally), so there is no pop.
 */
UCLASS()
class RIM3D_API ULiveFireSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Fire on the ground here (world cm), RadiusCm across its middle, Strength about 0 to 1.75 (the sim's fire size).
	 *  True: a live simulation burns here now; draw no flames or smoke of your own. */
	bool AddGroundFire(const FVector& Base, float RadiusCm, float Strength);

	/** A burning body (a pawn actor). Lying: a body on the ground. True: a live simulation burns on it now. */
	bool AddBodyFire(AActor* Body, USceneComponent* AttachTo, FName Socket, const FVector& Base, bool bLying);

	/** A burning tree (docs/design/live-fire.md "Burning trees"): flames rise off the tree's own mesh (its trunk, branches
	 *  and crown), in a simulation as tall as the tree. Key: the tree's cell. Tree: the drawn tree's world transform.
	 *  True: the tree burns live (draw no flames of your own). */
	bool AddTreeFire(uint64 Key, UStaticMesh* Mesh, const FTransform& Tree, float Strength);

	/** A simulation started elsewhere (BlastFluid.cpp's fireballs) whose brightness this keeps in step with the camera's
	 *  exposure, as its own. */
	void TrackBrightness(UNiagaraComponent& Component);

	/** The fire's emission (the volume material's FireGain, user parameter LiveFireGain) for the camera's exposure now:
	 *  a multiplier on each system's own FireGain: Fire.Live.Gain at EV Fire.Live.GainRefEV, times 2^(Fire.Live.GainFollow x (EV - ref)). */
	float GetBrightness() const;

	bool IsOn() const;

	/** Sets a live simulation's user parameters as this would (resolution, no bounds box, the sun lighting its smoke):
	 *  for the blast fireballs BlastFluid.cpp starts. */
	void ConfigureSim(UNiagaraComponent& Component, UNiagaraSystem& System, int32 Resolution)
	{
		SetUserParams(Component, System, Resolution, FVector::ZeroVector, nullptr);
		TrackBrightness(Component);
	}

	// --- For the smoke test (docs/design/smoke-tests.md "fire", "feel") ---
	/** Simulations burning a fire now (not the ones burning out). */
	int32 GetSims() const;
	int32 GetSimsAt(ELiveFireTier Tier) const;
	int64 GetCells() const { return CellsInUse; }
	int32 GetClaims() const { return ClaimsLastFrame; }
	int32 GetBodySims() const;
	int32 GetTreeSims() const;
	bool IsArtMissing() const { return bSystemsTried && !GroundSystem; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FBlockWant
	{
		FBox Box = FBox(ForceInit);
		float Strength = 0.0f;
		int32 Count = 0;
	};

	struct FBodyWant
	{
		TWeakObjectPtr<AActor> Body;
		TWeakObjectPtr<USceneComponent> AttachTo;
		FName Socket;
		FVector Base = FVector::ZeroVector;
		bool bLying = false;
	};

	struct FTreeWant
	{
		TWeakObjectPtr<UStaticMesh> Mesh;
		FTransform Tree;
		float Strength = 0.0f;
	};

	struct FSim
	{
		TWeakObjectPtr<UNiagaraComponent> Component;
		/** Ground blocks: the block's key; bodies: the actor's unique id. */
		uint64 Key = 0;
		bool bBody = false;
		bool bTree = false;
		ELiveFireTier Tier = ELiveFireTier::None;
		int32 Resolution = 0;
		FBox Domain = FBox(ForceInit);
		float Age = 0.0f;
		/** Set when the fire it shows went out, changed tier or outgrew it: it burns out and goes. */
		bool bDying = false;
		float DyingFor = 0.0f;
		/** How long its wanted tier has differed from Tier. */
		float TierChangeFor = 0.0f;
		bool bWantedThisTick = false;
	};

	bool EnsureSystems();
	UNiagaraSystem* LoadSystem(const TCHAR* Generated, const FString& Template) const;
	UNiagaraComponent* StartSim(UNiagaraSystem* System, const FVector& Location, float Scale, int32 Resolution, AActor* Body, USceneComponent* AttachTo, FName Socket, const FVector& WorldSize,
		const FTransform* Tree = nullptr, UStaticMesh* TreeMesh = nullptr);
	void SetUserParams(UNiagaraComponent& Component, UNiagaraSystem& System, int32 Resolution, const FVector& WorldSize, AActor* Body, UStaticMesh* SourceMesh = nullptr);
	ELiveFireTier TierFor(float DistanceCm) const;
	int32 ResolutionFor(ELiveFireTier Tier) const;
	static ELiveFireTier Coarser(ELiveFireTier Tier);
	FSim* FindLive(uint64 Key, bool bBody);
	uint64 BlockKey(const FVector& At) const;

	UPROPERTY()
	TObjectPtr<UNiagaraSystem> GroundSystem;
	UPROPERTY()
	TObjectPtr<UNiagaraSystem> BodySystem;
	bool bSystemsTried = false;
	/** The templates' own domain size (their User.WorldSpaceSize), cm: the size our scale is measured from. */
	FVector GroundBaseSize = FVector(200.0);
	FVector BodyBaseSize = FVector(200.0);

	TMap<uint64, FBlockWant> BlockWants;
	TMap<uint64, FBodyWant> BodyWants;
	TMap<uint64, FTreeWant> TreeWants;
	TArray<TWeakObjectPtr<UNiagaraComponent>> Tracked;
	/** Each system's own FireGain (User.LiveFireGain's default), read once. */
	TMap<TWeakObjectPtr<const UNiagaraSystem>, float> BaseGains;
	float BaseGainOf(const UNiagaraSystem* System);
	void ApplyBrightness(UNiagaraComponent& Component, float Multiplier);
	TArray<FSim> Sims;
	int64 CellsInUse = 0;
	int32 ClaimsThisFrame = 0;
	int32 ClaimsLastFrame = 0;
	bool bLoggedParams = false;
};
