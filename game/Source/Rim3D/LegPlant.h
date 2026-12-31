#pragma once

#include "CoreMinimal.h"

#include "ColonySim/LegGait.h"

#include "HardBreak.h"

class UPoseableMeshComponent;
class USkeletalMesh;

/** One leg of a creature whose feet are planted by rule: `rig.legs` on its entry in assets/animal_art.json. */
struct FSimLegChain
{
	/** Hip to foot. */
	TArray<FName> Bones;
	/** Where the foot's tip is from its last bone at rest: metres outward from the hip, and up (tools/insects/legs.py). */
	FVector2D Tip = FVector2D::ZeroVector;
	/** The same given with three numbers: metres ahead, to the left and up. For a foot that is a hand (`flatFoot`). */
	FVector TipBody = FVector::ZeroVector;
	bool bTipBody = false;
	/** The fingers of such a foot, two bones each. */
	TArray<TPair<FName, FName>> Fingers;
};

/** How such a creature carries itself, beside its legs: `rig.gait` and `rig.carry` (docs/design/party-line.md "How it moves"). */
struct FSimLegCarry
{
	/** The solver's rules by name (colony::setLegRule); none: the insects'. */
	TArray<TPair<FName, float>> Gait;
	/** Bones that bend into a turn (share of the heading's lag), and that whip when it starts or stops (degrees, nose down). */
	TArray<TPair<FName, float>> Bow;
	TArray<TPair<FName, float>> Throw;
	/** Front legs keep this far (metres) from the way between two joints: its neck. */
	FName NeckFrom;
	FName NeckTo;
	float NeckRoom = 0.0f;
	/** Degrees a finger's two bones close as its hand leaves the ground. */
	FVector2D FingerDeg = FVector2D::ZeroVector;
	/** It goes over what stands in its way: feet find the tops of low things, not only the ground. */
	bool bClimbs = false;
	/** Dead it runs out by its clip, as a slime does: nothing in it to fall limp. */
	bool bMelts = false;
	/** Flesh, not a machine: it falls limp and lies there, no sparks and no wreck. */
	bool bFlesh = false;
	/** The same, but it breaks instead of bleeding (`carry.madeOf`; HardBreak.h). */
	EHardStuff Stuff = EHardStuff::None;
	/** Its skin's colour round a wound (the rig's `carry.flesh`: red, green, blue as shares, linear). */
	FLinearColor Skin = FLinearColor(0.32f, 0.22f, 0.18f);
	/** Nothing about it is heavy: seconds its clips fade into one another and degrees a second it turns (0: like any other). */
	float BlendSeconds = 0.0f;
	float TurnDeg = 0.0f;
	/** Its walk and run were recorded: its feet keep the clip's own steps, laid on the ground (`steps`: "own"), instead of steps by rule. */
	bool bOwnSteps = false;
	/** Seconds into its `TakeOff` clip its feet leave the ground, and into `Land` they touch it (`leaves`, `touches`). */
	float LeavesAt = 0.0f;
	float TouchesAt = 0.0f;
	/** Dead it falls limp (docs/design/monsters.md "Dying"): what kind of joint each bone is, for the rule for loose things. Part of the
	 *  bone's name, then a word of LooseRules.json's `joints` ("helper": it never bends); the first that fits counts. */
	TArray<TPair<FString, FString>> Limp;
};

/**
 * A creature's feet (docs/design/insect-motion.md): the clip's pose goes in, the sim plugin's LegGait decides where each foot
 * stands or swings, lays the body to the ground and bends the legs. Any number of legs. Cosmetic.
 */
/** One on its way out of a hole in the ground (ColonySim/ClimbOut.h, docs/design/void-rift.md): `Actor` in Apply is then where it will stand. */
struct FSimClimbOut
{
	float Share = 0.0f;                     // 0 to 1 of the way
	FVector Hole = FVector::ZeroVector;     // its middle, on the ground, world cm
	float RadiusCm = 200.0f;
	float WayCm = 200.0f;                   // how far it hangs from where it will stand, level
	float DepthCm = 200.0f;                 // and how far below that
	float MiddleCm = 50.0f;                 // how high over its feet its body turns
};

class FSimLegPlant
{
public:
	/** `Relative`: the drawn mesh in its actor's space, with its scale. False (and a warning) when a bone is missing. `InCarry.bOwnSteps`: the
	 *  clip's own steps on these legs, as for InitFound. */
	bool Init(const TArray<FSimLegChain>& InLegs, const TArray<FSimLegChain>& InArms, const USkeletalMesh& Mesh, const FTransform& Relative, const FSimLegCarry& InCarry = FSimLegCarry());
	/**
	 * For any other creature or machine on legs: finds them by the skeleton's shape (colony::findLegs) and keeps the clip's own
	 * steps, laid on the ground (LegGait::follow). False when it has none. `YawOffset` is in `Relative` already.
	 */
	bool InitFound(const USkeletalMesh& Mesh, const FTransform& Relative);
	bool IsReady() const { return Gait.ready(); }
	bool IsFollowing() const { return bFollows; }
	/** Its feet are hands: any act of the clip may take one off the ground and give it back. */
	bool HasHands() const { return bHands; }
	/** How much faster a walk clip plays for its shorter steps on rough ground (1 on an even floor). */
	float GetStepRate() const { return bFollows && Gait.ready() ? 1.0f / Gait.stride() : 1.0f; }
	float GetRoughness() const { return Gait.roughness(); }

	/**
	 * Moves `Posed`, which holds the clip's pose, and bends its legs. `Actor`: where the creature stands, upright. `Lean`:
	 * how the body rocks and drives over its feet, on top. `Ground`: the height of the ground at a world place. `bHold`: a strike, the feet stay.
	 * `bCareful`: up close, feet look for a hold and may slip. `Stand`: where all of that is in the world, for one that stands
	 * on a wall: `Actor` and `Ground` are then in a flat space of its own that this turns onto the wall.
	 */
	void Apply(UPoseableMeshComponent& Posed, const FTransform& Actor, const FTransform& Lean, TFunctionRef<double(double, double)> Ground, bool bHold, bool bTeleported, float GameDelta, bool bCareful = true, const FTransform& Stand = FTransform::Identity, const FSimClimbOut* Climb = nullptr);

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
		/** `flatFoot`: the last bone as it lies at rest from the foot's place on the ground (actor's axes, drawn size). */
		FTransform OnGround;
		struct FFinger
		{
			FName Near;
			FName Far;
			/** The axis it closes about, in the actor's axes at rest. */
			FVector Axis = FVector::RightVector;
		};
		TArray<FFinger> Fingers;
		bool bFront = false;
	};
	/** A bone the carriage turns: about an axis of the body, before its parent's own pose is on it. */
	struct FTurnBone
	{
		FName Bone;
		FName Parent;
		FQuat ParentRest = FQuat::Identity;
		float Share = 0.0f;
	};
	void Carry(UPoseableMeshComponent& Posed) const;
	void PlaceHand(UPoseableMeshComponent& Posed, int32 L, const FTransform& Component, const colony::LegGait::Ground& Height, bool bHold);
	TArray<FTurnBone> BowBones;
	TArray<FTurnBone> ThrowBones;
	FSimLegCarry Look;
	FQuat ActorInMesh = FQuat::Identity;
	double RootRestCm = 0.0;
	FName RootBone;
	bool bHands = false;
	TArray<FLeg> Legs;
	/** Striking arms and jaws: no walking, only kept off the ground (LegGait::keepUp). */
	TArray<FLeg> Arms;
	colony::LegGait Gait;
	bool bFollows = false;
	int32 StepsTaken = 0;
	float WorstMissCm = 0.0f;
	double DrawnScale = 1.0;
};
