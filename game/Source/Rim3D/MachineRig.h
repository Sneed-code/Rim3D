#pragma once

#include "CoreMinimal.h"

#include "LegPlant.h"

class UPoseableMeshComponent;
class USkeletalMesh;
class FJsonObject;

/**
 * A war machine's procedural rig (docs/design/codex-models.md "Centroid and trooper"), from `rig` on its entry in
 * assets/animal_art.json `imports`. The model is rigid plates on bones (Codex Mech_Centroid, Mech_Militor); its clips
 * still play underneath (leg ripple, idle, death), and on top of them the game:
 * - lays the `segments` chain (front to back, each bone's head at the joint with the one in front) along the path the
 *   front segment took, so the body snakes round corners and each segment rides the ground it is over, never bending
 *   more than `bendYaw`/`bendPitch` degrees at a joint (the shells overlap that far);
 * - turns `yaw` (a turret, a waist) toward the fight target, up to `yawLimit` degrees each way (180: all the way round),
 *   at `yawRate` degrees a second, and tilts `pitch` (the gun) between `pitchMin` and `pitchMax`;
 * - spins `spin` (minigun barrels) as it fires, winding down after.
 */
struct FSimMachineRig
{
	TArray<FName> Segments;
	FName YawBone;
	FName PitchBone;
	FName SpinBone;
	FName MuzzleBone;
	float YawLimitDeg = 180.0f;
	float YawRateDeg = 90.0f;
	float PitchMinDeg = -10.0f;
	float PitchMaxDeg = 30.0f;
	float PitchRateDeg = 60.0f;
	float BendYawDeg = 18.0f;
	float BendPitchDeg = 10.0f;
	/** False: no Shoot clip over the body when it fires (the Centroid keeps crawling; its barrels spin instead). */
	bool bShootClip = true;
	/** `shed`: parts it loses as it is damaged (sneed 2026-11-30): below `below` of its whole health, these bones (and
	 *  everything on them) are gone, in a burst of sparks and smoke. Highest `below` first. */
	struct FShed
	{
		float Below = 0.0f;
		TArray<FName> Bones;
	};
	TArray<FShed> Shed;
	/** `sever`: limbs the sim says are gone (ThingView::severed, Health.h SeveredBits: a blade arm shot off, a leg),
	 *  by name ("leftArm", "rightForearm", "leftLeg"...), each hiding these bones (sneed 2026-12-01). */
	struct FSever
	{
		uint16 Bit = 0;
		TArray<FName> Bones;
	};
	TArray<FSever> Sever;
	/** `core`: the part of its wreck you haul (sneed 2026-12-04: a centroid's core is "the top head piece"). Everything
	 *  under a `keep` bone, minus everything under a `drop` bone, stays on the wreck when it is lifted; the rest comes off
	 *  and stays on the ground. Empty: whatever the limb finder calls the core. */
	TArray<FName> CoreKeep;
	TArray<FName> CoreDrop;

	/** `legs`: feet planted by rule (LegPlant.h, the hive insects). */
	TArray<FSimLegChain> Legs;
	/** `gait` and `carry`: how one that runs by its own rules holds itself (LegPlant.h). */
	FSimLegCarry LegCarry;
	/** `arms`, written the same way: striking arms and jaws, kept off the ground. */
	TArray<FSimLegChain> Arms;

	bool IsSet() const { return Legs.Num() > 0 || Segments.Num() >= 2 || !YawBone.IsNone() || !PitchBone.IsNone() || Shed.Num() > 0 || Sever.Num() > 0 || CoreKeep.Num() > 0; }
	/** Reads a `rig` object; false (and an empty rig) when there is none. */
	bool Read(const FJsonObject& Rig);
};

/** One machine's rig state: the trail its front segment left and where its turret and gun point now. */
class FSimMachineRigState
{
public:
	/** Finds the bones on the mesh; false (and a warning) when the rig names a bone the mesh lacks. */
	bool Init(const FSimMachineRig& InRig, const USkeletalMesh& Mesh);

	/**
	 * Poses `Posed` (already holding the clip's pose) for this frame. `ActorLocation` is the sim's place for it (on the
	 * ground under the body's middle), `AimAt` the point to aim at (null: turret back to the front), `bFired` true on the
	 * frame a shot goes, `GameDelta` seconds of game time since the last frame (0 when paused).
	 */
	void Apply(UPoseableMeshComponent& Posed, const FVector& ActorLocation, bool bTeleported, const FVector* AimAt, bool bFired, bool bAlive, float GameDelta);

	/** Hides the parts its whole health (0 to 1) has cost it; returns in OutNewlyLost where each part just lost was
	 *  (world), for the sparks. Call after Apply. */
	void ApplyShed(UPoseableMeshComponent& Posed, float WholeHealth, TArray<FVector>& OutNewlyLost, TArray<FName>* OutNewBones = nullptr);
	/** Hides the limbs the sim says are gone (`Severed`, SeveredBits); the newly lost ones' places go to OutNewlyLost. */
	void ApplySever(UPoseableMeshComponent& Posed, uint16 Severed, TArray<FVector>& OutNewlyLost, TArray<FName>* OutNewBones = nullptr);
	int32 GetPartsLost() const { return PartsLost; }
	/** Where the muzzle is now (world); false without a muzzle bone. */
	bool GetMuzzle(UPoseableMeshComponent& Posed, FVector& Out) const;

	bool IsReady() const { return bReady; }
	float GetTurretYawDeg() const { return TurretRelDeg; }
	float GetGunPitchDeg() const { return PitchRelDeg; }
	/** The largest bend between two neighbouring segments in the last pose, degrees. */
	float GetMaxBendDeg() const { return MaxBendDeg; }
	int32 GetTrailPoints() const { return Trail.Num(); }

private:
	/** The point `Back` cm behind the lead point along the trail (straight on past its end). */
	FVector TrailPoint(const FVector& Lead, float Back) const;
	void ResetTrail(const FVector& Lead, const FVector& BackDir, float Length);

	FSimMachineRig Rig;
	bool bReady = false;
	/** Rest pose, component space, by bone index. */
	TArray<FTransform> RestCS;
	TArray<int32> SegmentBones;
	/** Rest distance from each segment joint to the next, mesh cm (first entry 0). */
	TArray<float> Spacing;
	int32 YawIndex = INDEX_NONE;
	int32 PitchIndex = INDEX_NONE;
	int32 SpinIndex = INDEX_NONE;
	int32 MuzzleIndex = INDEX_NONE;
	/** Where the gun points at rest, component space (from the pitch bone to the muzzle). */
	FVector GunForwardRest = FVector::ForwardVector;
	/** World points the lead (front segment joint, on the ground) passed, oldest first. */
	TArray<FVector> Trail;
	float TurretRelDeg = 0.0f;
	float PitchRelDeg = 0.0f;
	float SpinDeg = 0.0f;
	float SpinRateDeg = 0.0f;
	float MaxBendDeg = 0.0f;
	/** Shed stages already gone, and parts (bones) lost. */
	int32 ShedStages = 0;
	int32 PartsLost = 0;
	/** The SeveredBits already hidden. */
	uint16 SeveredShown = 0;
};
