#pragma once

#include "CoreMinimal.h"

#include "ColonySim/LegGait.h"

class UPoseableMeshComponent;
class USkeletalMesh;

/** One leg of a creature whose feet are planted by rule: `rig.legs` on its entry in assets/animal_art.json. */
struct FSimLegChain
{
	/** Hip to foot. */
	TArray<FName> Bones;
	/** Where the foot's tip is from its last bone at rest: metres outward from the hip, and up (tools/insects/legs.py). */
	FVector2D Tip = FVector2D::ZeroVector;
};

/**
 * A creature's feet (docs/design/insect-motion.md): the clip's pose goes in, the sim plugin's LegGait decides where each foot
 * stands or swings, lays the body to the ground and bends the legs. Any number of legs. Cosmetic.
 */
class FSimLegPlant
{
public:
	/** `Relative`: the drawn mesh in its actor's space, with its scale. False (and a warning) when a bone is missing. */
	bool Init(const TArray<FSimLegChain>& InLegs, const TArray<FSimLegChain>& InArms, const USkeletalMesh& Mesh, const FTransform& Relative);
	/**
	 * For any other creature or machine on legs: finds them by the skeleton's shape (colony::findLegs) and keeps the clip's own
	 * steps, laid on the ground (LegGait::follow). False when it has none. `YawOffset` is in `Relative` already.
	 */
	bool InitFound(const USkeletalMesh& Mesh, const FTransform& Relative);
	bool IsReady() const { return Gait.ready(); }
	bool IsFollowing() const { return bFollows; }
	/** How much faster a walk clip plays for its shorter steps on rough ground (1 on an even floor). */
	float GetStepRate() const { return bFollows && Gait.ready() ? 1.0f / Gait.stride() : 1.0f; }
	float GetRoughness() const { return Gait.roughness(); }

	/**
	 * Moves `Posed`, which holds the clip's pose, and bends its legs. `Actor`: where the creature stands, upright. `Lean`:
	 * how the body rocks and drives over its feet, on top. `Ground`: the height of the ground at a world place. `bHold`: a strike, the feet stay.
	 * `bCareful`: up close, feet look for a hold and may slip.
	 */
	void Apply(UPoseableMeshComponent& Posed, const FTransform& Actor, const FTransform& Lean, TFunctionRef<double(double, double)> Ground, bool bHold, bool bTeleported, float GameDelta, bool bCareful = true);

	/** The mean way from the body's middle to a foot, cm (LegGait::size). */
	float GetSizeCm() const { return Gait.size(); }
	int32 GetStepsTaken() const { return StepsTaken; }
	/** The furthest a foot's tip was drawn from where it should stand in the last frame, cm (for the smoke tests). */
	float GetWorstMissCm() const { return WorstMissCm; }

private:
	struct FLeg
	{
		TArray<FName> Bones;
		/** The tip in the last bone's own space. */
		FVector Tip = FVector::ZeroVector;
	};
	TArray<FLeg> Legs;
	/** Striking arms and jaws: no walking, only kept off the ground (LegGait::keepUp). */
	TArray<FLeg> Arms;
	colony::LegGait Gait;
	bool bFollows = false;
	int32 StepsTaken = 0;
	float WorstMissCm = 0.0f;
	double DrawnScale = 1.0;
};
