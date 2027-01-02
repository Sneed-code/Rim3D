#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNodeSpaceConversions.h"
#include "AnimNodes/AnimNode_RetargetPoseFromMesh.h"
#include "FirstPersonBody.h"
#include "BoneControllers/AnimNode_AnimDynamics.h"
#include "BoneControllers/AnimNode_TwoBoneIK.h"
#include "ColonySim/HairStrands.h"

#include "ColonySim/ArmPose.h"
#include "ColonySim/BodyBuild.h"
#include "ColonySim/FlightPose.h"
#include "ColonySim/Looks.h"
#include "ColonySim/RestPose.h"
#include "ColonySim/SoftSwing.h"
#include "PawnCastNode.h"
#include "UnclipNode.h"

#include "PawnFlightNode.h"

#include "MakeHumanAnimInstance.generated.h"

class UIKRetargeter;

/** A push on a body's soft parts (docs/design/soft-body.md): a hit (a velocity at a point, fading out over Radius) or a
 *  blast (bRadial: Speed away from At, fading over Radius). Parts nearer the point get more of it. */
struct FMakeHumanKick
{
	FVector At = FVector::ZeroVector;        // world
	FVector Velocity = FVector::ZeroVector;  // cm/s, a hit's
	float Speed = 0.0f;                      // cm/s, a blast's (away from At)
	float Radius = 40.0f;                    // cm
	bool bRadial = false;
};

/**
 * Soft tissue (breasts, buttocks, belly, thighs, upper arms): each listed bone's point follows where the animation puts it through a damped
 * spring in world space, so it lags behind starts, stops, steps and turns and bounces back, within MaxOffset.
 */
USTRUCT()
struct FMakeHumanJiggleNode : public FAnimNode_SkeletalControlBase
{
	GENERATED_BODY()

	struct FBody
	{
		FBoneReference Bone;
		float Stiffness = 160.0f;  // 1/s^2
		float Damping = 7.0f;      // 1/s
		float MaxOffset = 2.5f;    // cm
		// As set for the part (and the breast slider); Stiffness and MaxOffset are these scaled by the body's softness.
		float BaseStiffness = 160.0f;
		float BaseMaxOffset = 2.5f;
		bool bBodySoft = false;    // scaled by the body's softness (belly, thighs, arms, buttocks; not breasts or genitals)
		// Squash and stretch: pushed in, the part flattens along the line out from its parent bone and spreads sideways;
		// pulled out, it stretches and narrows (volume kept roughly). 0 none; the share of the scale change at full room.
		float Squash = 0.0f;
		// Rides its bone (thighs, upper arms): the damping works on the flesh's speed against the bone's, so a limb moving
		// steadily carries its flesh with it and only a sudden start, stop or hit shakes it (sneed 2026-12-02: the bicep
		// trailed every arm swing and the whole upper arm wobbled like a boneless noodle). Off: damped against the world.
		bool bRidesBone = false;
		FVector Position = FVector::ZeroVector;  // world, simulated
		FVector Velocity = FVector::ZeroVector;
		FVector LastGoal = FVector::ZeroVector;  // world, the bone's spot last evaluation
		bool bStarted = false;
		// Hangs from the chest (the breasts): the sim's SoftSwing.h moves it, by the middle of the part, and it turns about
		// its bone's start as much as it shifts. The body's directions and that middle are in the bone's own frame.
		bool bHangs = false;
		FVector HangAhead = FVector::ZeroVector;
		FVector HangUp = FVector::ZeroVector;
		FVector HangSide = FVector::ZeroVector;  // to the part's own side
		FVector HangMiddle = FVector::ZeroVector;
		float HangShoulders = 0.0f;  // cm between the shoulder joints, for HangMiddle
		colony::soft::Swing Hang;
	};
	TArray<FBody> Bodies;
	/** Kicks waiting for the next evaluation (a hit, a blast), handed over from the game thread in PreUpdate. */
	TArray<FMakeHumanKick> Kicks;
	float DeltaTime = 0.0f;
	float LargestOffset = 0.0f;  // cm, since the last read (tests)
	bool bEnabled = true;        // off: the soft parts stay as animated (the creator's "keep still")
	float Fade = 1.0f;           // 1 near the camera .. 0 beyond Pawns.SoftBodyFar (off: as animated)

	virtual void UpdateInternal(const FAnimationUpdateContext& Context) override;
	virtual void EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms) override;
	virtual bool IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones) override;
	virtual void InitializeBoneReferences(const FBoneContainer& RequiredBones) override;
};

/** What a tail needs to know to lie out of its owner's way (docs/design/wings-tails-rest.md); ASimPawnActor::UpdateRestPose fills it. */
struct FTailRestInput
{
	bool bOn = false;           // there is a tail long enough for the rule
	bool bRests = false;        // its owner sits, lies, or stands at a seat
	bool bHangs = false;        // on its owner's feet: it hangs down behind them and sways with the steps
	bool bMay = false;          // may rest by the look of its bones alone (squatting, sitting on the ground)
	bool bAsleep = false;
	bool bFixed = false;        // Frame stands still in the world (a chair, a bed); else it goes with the body or its mount
	FTransform Frame;           // world, no scale: x the way a sitter faces, z up from the floor
	colony::RestSeat Seat;      // in that frame
	colony::TailShape Shape;    // metres, as drawn
	FVector End = FVector::ZeroVector;  // the tail's end in its last bone's space
	colony::TailGround Ground;  // under and behind its owner, in that frame
	float Room[2] = {9.0f, 9.0f};       // metres free to the left and right
	uint32 Seed = 0;
	colony::RestPoseRules Rules;
};

/**
 * A tail's motion (the tail_01 ... chain): an idle swish from side to side, quicker and wider when moving, and a swing
 * the other way when the body turns, bent a little more at each bone towards the tip. No physics: a tail is muscle.
 */
USTRUCT()
struct FMakeHumanTailNode : public FAnimNode_SkeletalControlBase
{
	GENERATED_BODY()

	TArray<FBoneReference> Bones;
	float DeltaTime = 0.0f;
	float Time = 0.0f;
	float TurnSwing = 0.0f;          // degrees, smoothed
	float Speed = 0.0f;              // cm/s, smoothed
	FTransform LastComponent;
	bool bStarted = false;
	float LargestAngle = 0.0f;       // degrees at the tip since the last read (tests)
	/** How much tail is drawn (the creator's tail slider: 0 none .. 1 full). The bones only move with a tail on show: a
	 *  hidden tail is its tube folded into its root by a morph but still skinned along the bones, so swinging them pulled
	 *  a thin skin-coloured spike out of the lower back on every turn (sneed 2026-11-25, "a chopstick out of the pelvis"). */
	float Amount = 0.0f;
	/** An animal's mood in its tail, 0 to 1 (colony::BodyLifePose): wagging quick and wide, and hanging down between the legs. */
	float Wag = 0.0f;
	float Low = 0.0f;
	/** In the air (colony::FlightTail): which way each bone points, component space, and how far that has the tail. */
	FVector FlightWay[colony::kFlightTailLinks];
	float Flight = 0.0f;
	/** Out of the way when its owner rests, over that swish. */
	FTailRestInput Rest;
	/** The tail bones as the mesh that shows the tail was bound to them (a kin's parts: evenly along its own tail), from the first one
	 *  as this body has it. Empty: this body's own. */
	TArray<FTransform> Bind;
	const FUnclipInput* Bodies = nullptr;  // its owner's own tubes and whatever else is close, component space (null: far off)
	bool bLaid = false;  // the rule had it in the last frame (tests)

	virtual void UpdateInternal(const FAnimationUpdateContext& Context) override;
	virtual void EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms) override;
	virtual bool IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones) override;
	virtual void InitializeBoneReferences(const FBoneContainer& RequiredBones) override;

private:
	void LayDown(FComponentSpacePoseContext& Output, const FTransform& Component, float Dt, TArray<FBoneTransform>& Tail);
	colony::TailRest Laid;
	colony::TailSway Sway;
	bool bLaidStarted = false;
	FTransform LastFrame;
	bool bLastFixed = false;
	std::vector<colony::unclip::Frame> BodyPose;
};

/**
 * Long hair (docs/design/hair-physics.md): the long, bob and braid styles' chains (mh_common.add_hair_bones: hair_c1_1 ...
 * under the head) and a ponytail's (ponytail1 ...), as strands of colony::HairStrands. Each point falls under gravity,
 * keeps its length, lags behind the head and is pulled softly back towards the style's shape; capsules round the skull,
 * neck, chest and upper back, shoulders and upper arms (fitted to each skeleton so the hair at rest just touches them)
 * push it out of the body, so it rests on the back and shoulders instead of passing through them. Full simulation near
 * the camera (Pawns.HairSimFar), only pushed out of the body further off (Pawns.HairCollideFar), as animated beyond.
 */
USTRUCT()
struct FMakeHumanHairNode : public FAnimNode_SkeletalControlBase
{
	GENERATED_BODY()

	/** A collision shape riding on a bone: a capsule between two points in the bone's space. */
	struct FShape
	{
		FBoneReference Bone;
		FVector A = FVector::ZeroVector;
		FVector B = FVector::ZeroVector;
		float Radius = 0.0f;  // cm, component space
	};

	TArray<TArray<FBoneReference>> Chains;  // the hair_c chains (one sheet) first, then a ponytail's
	TArray<FShape> Shapes;
	float DeltaTime = 0.0f;
	int32 Mode = 2;                         // 2 full simulation, 1 pushed out of the body only, 0 as animated
	colony::HairStrands Strands;
	colony::HairSettings Settings;
	std::vector<std::vector<colony::HairVec>> Goals;  // this frame's animated points, world
	std::vector<colony::HairCapsule> Capsules;        // this frame's body, world (also drawn by Pawns.HairDebug)
	float LargestPenetration = 0.0f;                  // cm into the body, since the last read (tests)
	float LargestAnimatedPenetration = 0.0f;          // cm the animated hair alone would have gone in (tests)

	virtual void UpdateInternal(const FAnimationUpdateContext& Context) override;
	virtual void EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms) override;
	virtual bool IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones) override;
	virtual void InitializeBoneReferences(const FBoneContainer& RequiredBones) override;
	/** Chains and shapes for a skeleton (game thread, when the animation starts). */
	void Setup(const FReferenceSkeleton& Ref);
};

/**
 * Severed limbs (a corpse cut apart): each listed bone, and with it all below it, shrinks to a point at its joint, so
 * the limb is gone and the skin closes there. (HideBone is not used on this mesh: it drops the bones from the pose,
 * and the nodes above that still use them then read bone -1.)
 */
USTRUCT()
struct FMakeHumanSeverNode : public FAnimNode_SkeletalControlBase
{
	GENERATED_BODY()

	TArray<FName> Names;
	/** The head (and all on it: eyes, hair, headgear) folded to a point at its joint while the player's own camera sits
	 *  in it (free hand mode's first-person view), so the view is not from inside the skull. */
	bool bHideHead = false;

	virtual void EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms) override;
	virtual bool IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones) override;
	virtual void InitializeBoneReferences(const FBoneContainer& RequiredBones) override {}
};

/**
 * Twist bones (mh_common.add_twist_bones, sneed 2026-12-04 "the arms look jointed"): each turned by its share of its
 * limb's roll, after all animation, IK and seats, so a turned wrist or rolled upper arm twists the skin evenly along the
 * limb instead of at one ring. Forearm twist bones follow the hand's roll about the forearm (0.5, 1.0); the upper arm's
 * holds half of the upper arm's roll back at the shoulder. Bodies exported before the twist bones skip it.
 */
USTRUCT()
struct FMakeHumanTwistNode : public FAnimNode_SkeletalControlBase
{
	GENERATED_BODY()

	struct FTwist
	{
		FBoneReference Twist;    // the twist bone (a child of Limb's parent for a follower, of Driver for a counter)
		FBoneReference Driver;   // the bone whose roll it shares (the hand, or the upper arm)
		FBoneReference Along;    // the bone at the limb's far end: its rest offset is the limb's line (hand, or forearm)
		float Share = 0.5f;      // share of the roll
		bool bCounter = false;   // true: the twist bone sits on the driver and takes back Share of its roll
	};
	TArray<FTwist> Twists;
	float LargestRoll = 0.0f;    // degrees, the largest limb roll shared since the last read (tests)

	void Setup(const FReferenceSkeleton& Ref);
	virtual void EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms) override;
	virtual bool IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones) override;
	virtual void InitializeBoneReferences(const FBoneContainer& RequiredBones) override;
};

/**
 * A broken artificial arm (docs/design/artificial-limbs.md: it snaps at the top and hangs): the upper arm swings down
 * from the shoulder on a damped spring, the forearm straight below it, so it sways and lags as the body moves.
 * Alpha 0..1 per side (0 left, 1 right).
 */
USTRUCT()
struct FMakeHumanLimpArmNode : public FAnimNode_SkeletalControlBase
{
	GENERATED_BODY()

	float Alpha[2] = {0.0f, 0.0f};
	float DeltaTime = 0.0f;
	FVector Swing[2] = {FVector::ZeroVector, FVector::ZeroVector};      // the hanging upper arm's direction, component space
	FVector SwingSpeed[2] = {FVector::ZeroVector, FVector::ZeroVector};

	virtual void EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms) override;
	virtual bool IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones) override;
	virtual void InitializeBoneReferences(const FBoneContainer& RequiredBones) override {}
};

/** Tips the neck and head towards or clear of someone (docs/design/pair-motions.md), half at each joint; before the arms. */
USTRUCT()
struct FMakeHumanNeckNode : public FAnimNode_SkeletalControlBase
{
	GENERATED_BODY()

	FBoneReference Neck, Head;
	float Nod = 0.0f;    // degrees down
	float Aside = 0.0f;  // degrees to the body's own right
	FVector Up = FVector::UpVector;  // the body's axes in component space
	FVector Forward = FVector(0.0, 1.0, 0.0);
	FVector Right = FVector(-1.0, 0.0, 0.0);

	virtual void EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms) override;
	virtual bool IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones) override;
	virtual void InitializeBoneReferences(const FBoneContainer& RequiredBones) override;
};
/** The component tag that makes a worn rigid thing (a jump pack) something the arms keep out of. */
inline FName MakeHumanBodySolidTag()
{
	static const FName Tag(TEXT("BodySolid"));
	return Tag;
}

/** Where a hand's goal is given (FMakeHumanHandGoal). */
enum class EMakeHumanGoalSpace : uint8
{
	Component,  // the mesh component's space
	Anchor,     // offset from a bone's place in component space this very pose (no lag behind the body), rotation in component space
	OtherHand,  // in the other hand's bone space after that hand is solved (a second hand on the same weapon)
	AnchorFull, // in a bone's whole transform this very pose (turns with it too: a weapon riding a rolling body)
	Animated,   // the hand's own animated place this pose (Target ignored): with bClearTorso, kept out of the body
	Shifted,    // the hand's animated place, moved by Target's location: turned as animated, the elbow goes along by half
};

/** A round-ended tube (cm): a held weapon's shape for the arm solver to keep the arms out of (FMakeHumanHandGoal::Obstacles). */
struct FMakeHumanCapsule
{
	FVector A = FVector::ZeroVector;
	FVector B = FVector::ZeroVector;
	float Radius = 0.0f;
};

/** A weapon's shape: many small tubes, in groups along the barrel, each group with a tube round all of its own (the arm
 *  solver skips a group whose bound the arm doesn't reach). */
struct FMakeHumanShape
{
	struct FGroup
	{
		FMakeHumanCapsule Bound;
		int32 First = 0;
		int32 Count = 0;
	};
	TArray<FMakeHumanCapsule> Tubes;
	TArray<FGroup> Groups;
	int32 Num() const { return Tubes.Num(); }
};

/** A hand's goal for the arm solver (FMakeHumanArmsNode). */
struct FMakeHumanHandGoal
{
	float Alpha = 0.0f;                 // 0 off .. 1 fully on the goal
	EMakeHumanGoalSpace Space = EMakeHumanGoalSpace::Component;
	FName Anchor;                       // Space Anchor: the bone
	FTransform Target;                  // the hand bone's goal (its location and, with bRotation, its rotation)
	bool bRotation = false;             // false: the hand keeps its animated rotation (still within the wrist's range)
	bool bCurl = false;                 // close the fingers round a grip (only adds curl the animation lacks)
	bool bFlatHand = false;             // the fingers straight, as they lie flat on somebody (bCurl closes them)
	float CurlWrap = 1.0f;              // how far round: 1 a pistol or hilt grip, more for a hand wrapped round a fore-end
	float RollFree = 0.0f;              // with bRotation: degrees the hand may turn about a round shaft either way to fit the wrist
	FVector RollAxis = FVector::ZeroVector;   // the shaft's axis in the hand goal's own space
	FVector RollPoint = FVector::ZeroVector;  // a point on the shaft in the hand goal's own space
	FVector Pole = FVector::ZeroVector; // component-space direction the elbow points; zero: naturally down and out
	bool bWeaponGrip = false;           // a hand pinned by HoldDraw, with continuous chest and elbow turns
	bool bGun = false;                  // that weapon is a gun: its butt sits in the shoulder, which then stays as the clip has it
	bool bFixedGrip = false;            // a cup or a side handle cannot slide along a fore-end
	float TuckWeight = 0.0f;           // blend the natural pole towards ElbowPoint, keeping wrist and obstacle checks
	bool bElbowPoint = false;           // instead, a component-space point the elbow bends towards
	FVector ElbowPoint = FVector::ZeroVector;
	/** The held weapon's shape in this goal's own frame (the hand bone's goal), so both arms' elbows swing round it
	 *  instead of through it (docs/design/weapon-hold.md, "Arms clear of the gun"). Set on the main hand's goal. */
	FMakeHumanShape Obstacles;
	bool bBow = false;                  // the torso may bow from the waist to bring the shoulder within reach (free hand)
	/** The hand (and both elbows) kept out of the torso: an animated reach behind the back for the next arrow sent the
	 *  right arm through the chest on the petite rig (sneed 2026-12-09). */
	bool bClearTorso = false;
};

/**
 * Both arms onto their hands' goals without a joint a person couldn't make (docs/design/weapon-hold.md, "Arms that
 * can't bend wrong"): the elbow is a hinge about the axis the animation gave it (the upper arm rolls to keep it so),
 * never past 145 degrees nor straighter than the arm's reach allows (no stretching), the forearm's twist and the
 * wrist's bend are clamped to human range (colony::arm, tested in the sim's ArmPoseTests). A goal the arm can't
 * reach leaves the hand short of it, never a stretched or snapped arm.
 */
USTRUCT()
struct FMakeHumanArmsNode : public FAnimNode_SkeletalControlBase
{
	GENERATED_BODY()

	struct FArm
	{
		FBoneReference Upper, Lower, Hand, Index, Pinky, Middle, IndexTip;
		FBoneReference Clavicle;                     // optional: the shoulder girdle, brought forward for a far grip
		FBoneReference Fingers[4][3];                // optional: index, middle, ring, pinky joints 01..03 (curled round a grip)
		FVector HingeInUpper = FVector::ZeroVector;  // the elbow's medial hinge in the upper arm's space, last seen bent
		bool bHinge = false;
		double NeutralFlex = 0.0;       // the rest pose's wrist readings (its knuckles off the forearm's line)
		double NeutralDeviation = 0.0;
		double LastSwivel = 0.0;        // last solve's elbow swing and turn round a shaft (degrees): kept unless clearly better
		float LastRoll = 0.0f;
		bool bHeldLastFrame = false;
		bool bValid = false;
	};
	FArm Arms[2];                        // 0 left, 1 right
	FBoneReference Spine, Neck;          // optional: the chest turns about the body's up axis to reach a long gun (the neck turns back)
	FBoneReference Waist;                // optional: with Spine, the torso the arms keep out of round a held gun
	FBoneReference BreastL, BreastR;     // optional: the breasts the arms keep out of too (sneed 2026-12-02)
	float BreastMass = 1.0f;             // the breasts' size against the default body's (UMakeHumanAnimInstance::SetBreastSize)
	FMakeHumanHandGoal Goals[2];
	/** Arms clear of their own body, every pose (sneed 2026-12-10, docs/design/weapon-hold.md "Arms clear of the body"):
	 *  the torso, neck, skull, hips, thighs, breasts and anything rigid worn on the body (BodyProps, a jump pack) are
	 *  obstacles to every arm, a gripping arm's elbow swings round them, and an arm with no goal that sinks into them has
	 *  its elbow swung (the hand where the clip put it) or, failing that, its hand moved out. Pawns.BodyClear. */
	bool bBodyClear = true;
	FBoneReference Head, ThighL, ThighR, CalfL, CalfR;
	struct FBodyProp
	{
		FName Bone;
		FMakeHumanCapsule Local;  // in the bone's space (cm, unscaled)
	};
	TArray<FBodyProp> BodyProps;
	float BodySwivel[2] = {0.0f, 0.0f};        // degrees a free arm's elbow was swung off its clip's (eased back over frames)
	float BodyClipAnimated[2] = {0.0f, 0.0f};  // cm each arm sank into the body as animated, before any fix (tests, smoke)
	float BodyClipFinal[2] = {0.0f, 0.0f};     // ...and as drawn after the solve and the fix
	float BodyPushed[2] = {0.0f, 0.0f};        // cm a free hand was moved out of the body
	/** The body's axes in component space (up, forward, right), from the owner each update unless overridden. */
	FVector Up = FVector::UpVector;
	FVector Forward = FVector(0.0, 1.0, 0.0);
	FVector Right = FVector(-1.0, 0.0, 0.0);
	bool bLimits = true;                 // Pawns.ArmLimits
	/** What each arm read after the last solve (tests): angles, and how far the goal was out of reach (cm). */
	colony::arm::ArmAngles Measured[2];
	colony::arm::ArmAngles Wanted[2];    // the goal's own hand turn read the same way, before the wrist's limits
	float Swivel[2] = {0.0f, 0.0f};      // degrees the elbow was swung round from its natural way so the wrist fits the grip
	float CurlAdded[2] = {0.0f, 0.0f};   // mean degrees of curl added per finger last solve (-1 no hand frame, -2 no finger bones)
	float ShortBy[2] = {0.0f, 0.0f};
	bool bSolved[2] = {false, false};
	/** How much of its goal each arm took in the pose now drawn (tests): 0 when it had none, so an old solve is never read
	 *  as this one. */
	float SolvedAlpha[2] = {0.0f, 0.0f};
	/** The goal each hand was solved to (component space) and how far the shoulder was brought forward for it (cm). */
	FTransform GoalCS[2];
	float ShoulderReach[2] = {0.0f, 0.0f};
	/** Each hand as the animation alone had it, before any goal (component space), and its frame (ArmPose.h HandFrame): what the
	 *  parry's own rule starts from (WeaponDrawParry.cpp), so it never builds on its own last frame. */
	FTransform AnimatedHand[2];
	FVector AnimatedFingers[2] = {FVector::ZeroVector, FVector::ZeroVector};
	FVector AnimatedPalm[2] = {FVector::ZeroVector, FVector::ZeroVector};
	bool bAnimated[2] = {false, false};
	float GripDelta = 0.0f;              // seconds since the last update
	float ChestTurn = 0.0f;              // degrees the chest turned for the last solve (+ brings the left shoulder forward)
	float BowAngle = 0.0f;               // degrees the torso bowed from the waist for the last solve (a goal with bBow)
	float Clip[2] = {0.0f, 0.0f};        // cm each arm still sank into the held weapon after the last solve (tests)
	float ClipNatural[2] = {0.0f, 0.0f}; // ...and would have with its elbow the natural way (tests: what the swing saved)
	int32 ClipTubes[2] = {0, 0};
	FVector ClipShoulder[2] = {FVector::ZeroVector, FVector::ZeroVector};
	FVector ClipFirstTube = FVector::ZeroVector;  // the weapon shape's first tube end where the solve put it (component space; notes)  // the shoulder joint each arm was solved from (component space)          // how many of the weapon's tubes each arm's solve kept clear of (notes)

	virtual void EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms) override;
	virtual bool IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones) override;
	virtual void InitializeBoneReferences(const FBoneContainer& RequiredBones) override;
};

/**
 * The body inside a worn suit (docs/design/suit-body.md, colony::SuitBody): the whole pose stands on the suit's soles, the
 * shoulder and hip joints go outward, the elbows and wrists go further out along the same arms and the hands grow to fill
 * the gauntlets. First after the retarget, so the seat, the arm solver and everything after them work on the suited body's
 * own joints: a hand still ends on its grip. With no suit the pose passes through untouched.
 */
USTRUCT()
struct FMakeHumanSuitNode : public FAnimNode_SkeletalControlBase
{
	GENERATED_BODY()

	FBoneReference Root;
	FBoneReference Upper[2], Lower[2], Hand[2], Thigh[2];  // 0 left, 1 right
	colony::SuitBody Suit;
	// The body's own proportions (the creator's sliders), times its base's: the legs and arms stretched along their bones, the
	// feet and hands kept their size and the hips raised by as much as the lower foot went down.
	FBoneReference Calf[2], Foot[2];
	float LegLength = 1.0f;
	float ShinLength = 1.0f;  // the shins again, on top (a harpy's)
	float ArmLength = 1.0f;
	// The build's own part (colony::BodyPose, docs/design/body-builds.md): the shoulders and hips further apart, the hands' and
	// feet's size, and how far a hanging arm and a standing leg keep clear of a wide body.
	colony::BodyPose Build;
	// A race whose head is drawn bigger than its art (KinHeadSize in KinHead.h): the head, and how much thicker the neck under it.
	FBoneReference Neck, Head;
	float HeadSize = 1.0f;
	float NeckSize = 1.0f;
	// The legs keep the clip's footfalls whatever their length: the feet stay where the motion puts them, the hips go as high
	// as both legs allow and the knees take up the rest. A harpy's foot (docs/design/harpies.md) stands on its toes, the heel
	// Suit.sole up; its toes and back claw are longer than a human foot, so they are kept from dipping into the ground.
	FBoneReference Ball[2];
	// A race's longer fingers (colony::BodyPose::finger): each joint past the knuckle further along its bone. By side, finger and joint.
	FBoneReference Fingers[2][4][3];
	bool bHarpyFeet = false;
	float ToesForwardCm = 0.0f;  // how much further ahead of the ankle than a human's the raised foot's toes stand
	float ClawBehindCm = 1.0f;   // how far behind the ankle the back claw meets the ground
	float Aloft = 0.0f;          // in the air on its own wings (FPawnFlightNode): that pose says where the hips and feet are
	bool bRest = false;          // the rest pose below is known
	FQuat RestFoot[2] = {FQuat::Identity, FQuat::Identity};  // component space, standing
	FQuat RestThigh[2] = {FQuat::Identity, FQuat::Identity};
	FQuat RestBall[2] = {FQuat::Identity, FQuat::Identity};
	double RestFootZ = 0.0;
	double RestBallZ = 0.0;
	double RestHipZ = 0.0;
	/** The standing pose of the mesh, for the rule above (game thread, once). */
	void SetRest(const FReferenceSkeleton& Skeleton);
	/** The legs (thigh, calf, foot; already stretched) bent so the feet land as the clip's do, and the hips' lift that goes with it. */
	void FitLegs(const FTransform& ClipFootL, const FTransform& ClipFootR, const FTransform& ClipBallL, const FTransform& ClipBallR,
				 FTransform (&LegT)[2][3], FTransform (&BallT)[2], FVector& Lift) const;
	bool FitsLegs() const { return bHarpyFeet || LegLength != 1.0f || ShinLength != 1.0f; }
	bool HasLengths() const { return LegLength != 1.0f || ShinLength != 1.0f || ArmLength != 1.0f; }

	virtual void EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms) override;
	virtual bool IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones) override;
	virtual void InitializeBoneReferences(const FBoneContainer& RequiredBones) override;
};

/** Something beside a body its swinging arms keep out of: a line in a bone's space and how near an arm's own line may come. */
struct FMakeHumanArmBar
{
	FVector A = FVector::ZeroVector;
	FVector B = FVector::ZeroVector;
	double Room = 0.0;
};

/**
 * Nobody hunches (docs/design/weapon-hold.md "Shoulders hang", colony::arm::letShoulderHang): a shoulder a recording pulls
 * up higher than its own arm asks for is let down, and the arm reaches the same place from there, so the hands and what they
 * hold never move. Straight after the retarget, before suits, seats and the arm solver. Pawns.ShouldersHang 0: as recorded.
 */
USTRUCT()
struct FMakeHumanShoulderNode : public FAnimNode_SkeletalControlBase
{
	GENERATED_BODY()

	FBoneReference Chest;                                      // the bone the collarbones hang from
	FBoneReference Clavicle[2], Upper[2], Lower[2], Hand[2];   // 0 left, 1 right
	float Weight = 1.0f;                                       // 0 with a gun in the hands

	/** The bones by name, and how the collarbones stand at rest. False where this skeleton lacks one. */
	bool Setup(const FReferenceSkeleton& Ref);

	virtual void EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms) override;
	virtual bool IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones) override;
	virtual void InitializeBoneReferences(const FBoneContainer& RequiredBones) override;

private:
	FVector UpInChest = FVector::UpVector;  // the body's up at rest, in the chest bone's space
	double Rest[2] = {0.0, 0.0};            // degrees each collarbone points up at rest
};

/**
 * Arms that give way to what rides on the back (docs/design/pawn-carry.md, colony::carrypose::armAside): the arms swing as
 * their clip has them, and where an elbow would go through a carried body's leg the whole arm turns at the shoulder, outward
 * and a little ahead, by just enough. After the arm solver. Off without bars.
 */
USTRUCT()
struct FMakeHumanArmsAsideNode : public FAnimNode_SkeletalControlBase
{
	GENERATED_BODY()

	FBoneReference Upper[2], Lower[2], Hand[2];  // 0 left, 1 right
	FBoneReference Rider;                        // the bone the bars are held on
	TArray<FMakeHumanArmBar> Bars;               // in its space
	FVector Ahead = FVector::ForwardVector;      // the chest's front, in its space

	virtual void EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms) override;
	virtual bool IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones) override;
	virtual void InitializeBoneReferences(const FBoneContainer& RequiredBones) override;
};

/**
 * Sitting astride a seat (sneed 2026-12-03, docs/design/aircraft.md "The seat"): a drone's saddle, a bike's, anything a
 * rider straddles. The pelvis comes to the hip spot over the saddle (the thighs' middle `HipAboveCm` over it, from this
 * skeleton's own size), then each leg is solved as two bones so its ankle lands over its foot pad with the knee bent
 * forward and out; a leg too short reaches as far as it can, a long one bends more. The feet keep their standing turn.
 * The hands go to the grips through the arm solver after it (FMakeHumanAnimProxy::PreUpdate), which bows the torso
 * forward to reach them.
 */
USTRUCT()
struct FMakeHumanSeatNode : public FAnimNode_SkeletalControlBase
{
	GENERATED_BODY()

	FBoneReference Pelvis;
	FBoneReference Thigh[2], Calf[2], Foot[2];  // 0 left, 1 right
	/** The back, bottom up: turned round over hips that stay in the seat when the body is turned to shoot (riding.md). */
	TArray<FBoneReference> Spine;
	FVector Chest = FVector(0.0, 1.0, 0.0);     // the way the body (its chest) faces in component space
	bool bOn = false;
	FVector Hip = FVector::ZeroVector;          // component space: the saddle's top under the hips
	FVector Feet[2] = {FVector::ZeroVector, FVector::ZeroVector};  // the foot pads' tops
	FVector Forward = FVector(0.0, 1.0, 0.0);   // the seat's forward and up in component space
	FVector Up = FVector::UpVector;
	float AnkleCm = 8.0f;                       // the ankle bone over the sole (this skeleton's rest pose)
	float SoleCm = 0.0f;                        // a worn suit's sole under that
	float HipAboveCm = 9.0f;                    // the hip joints over the saddle (the buttocks under them)
	float ShortBy[2] = {0.0f, 0.0f};            // cm each foot fell short of its pad last solve (tests)

	virtual void EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms) override;
	virtual bool IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones) override;
	virtual void InitializeBoneReferences(const FBoneContainer& RequiredBones) override;
};

/**
 * Feet that belong somewhere (a pool ladder's treads, the stones round it: docs/design/pools.md "In and out"): each leg is
 * bent as two bones so that its ankle comes there, by its own weight. The foot keeps the way it points; the knee goes to
 * the side asked for, or stays on the one it is on.
 */
USTRUCT()
struct FMakeHumanFeetNode : public FAnimNode_SkeletalControlBase
{
	GENERATED_BODY()

	FBoneReference Thigh[2], Calf[2], Foot[2];  // 0 left, 1 right
	float Weight[2] = {0.0f, 0.0f};
	FVector Sole[2] = {FVector::ZeroVector, FVector::ZeroVector};  // component space: under the ankle, where the foot stands
	FVector Knee = FVector::ZeroVector;         // component space, zero to keep the knee's own side
	float AnkleCm = 8.0f;                       // the ankle bone over the sole (this skeleton's rest pose)

	virtual void EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms) override;
	virtual bool IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones) override;
	virtual void InitializeBoneReferences(const FBoneContainer& RequiredBones) override;
};

/**
 * First person (docs/design/first-person.md): the body whose eyes the player looks through. The gun was placed before the
 * eye and both arms closed on it (colony::fp::step); this puts the back, the collarbones, arms and fingers there, over
 * whatever they were doing, relative to the camera. The hips and legs stay as animated. After the arm solver, which rests.
 */
USTRUCT()
struct FMakeHumanViewNode : public FAnimNode_SkeletalControlBase
{
	GENERATED_BODY()

	bool bOn = false;                 // the view is this body's: read it, and move it by Arms.Alpha
	FFirstPersonArms Arms;
	FTransform View;                  // the camera in component space
	FQuat BodyToRest = FQuat::Identity;  // component space into the rest frame (x ahead, y right)
	double Unit = 1.0;                // cm in one component unit
	FFirstPersonBodyRead Read;
	TArray<FBoneReference> Spine;     // bottom up, the chest last
	FBoneReference Neck;
	FBoneReference Clavicle[2], Upper[2], Lower[2], Hand[2];
	FBoneReference Finger[2][4][3], Thumb[2][3];

	/** The bones by name; false where this skeleton lacks an arm. */
	bool Setup(const FReferenceSkeleton& Ref);

	virtual void EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms) override;
	virtual bool IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones) override;
	virtual void InitializeBoneReferences(const FBoneContainer& RequiredBones) override;
};

/**
 * The pose of the mesh this one is attached to (the pawn's hidden mannequin), retargeted; then, where the skeleton
 * has them, soft-body jiggle on the soft-tissue bones, a tail's swish and long hair's strands.
 */
USTRUCT()
struct FMakeHumanAnimProxy : public FAnimInstanceProxy
{
	GENERATED_BODY()

	FMakeHumanAnimProxy() = default;
	explicit FMakeHumanAnimProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	FAnimNode_RetargetPoseFromMesh Retarget;
	FAnimNode_ConvertLocalToComponentSpace ToComponent;
	FMakeHumanJiggleNode Jiggle;
	FMakeHumanTailNode Tail;
	FMakeHumanHairNode Hair;
	FMakeHumanLimpArmNode LimpArms;  // a broken artificial arm hangs (before the sever node)
	FMakeHumanSeverNode Sever;       // last: what was cut off folds away after everything else has moved
	FAnimNode_ConvertComponentToLocalSpace ToLocal;
	FPawnFlightNode Flight;          // flying on its own wings: the pose of the air over the animation (before the suit)
	FMakeHumanShoulderNode Shoulders;  // hunched recordings let down (straight after the retarget)
	FMakeHumanSuitNode Suit;         // a worn suit's larger joints (first after it: everything after solves on them)
	FMakeHumanSeatNode Seat;         // astride a seat: hips on the saddle, feet on the pads (before the arms, which take the grips)
	FMakeHumanFeetNode Feet;         // feet on a ladder's treads or the stones by a pool (never while in a seat)
	FMakeHumanNeckNode NeckTip;      // the head towards the other one of a pair, and clear of theirs
	FMakeHumanArmsNode ArmsIK;       // both hands on weapons and reaches, within human joint limits (Pawns.MakeHumanHandIK)
	FPawnCastNode Casting;                 // casting: arms, back, hips and head over all of that (docs/design/abilities.md "The body in it")
	FUnclipNode Unclip;              // limbs out of this body and the one it is with (after the arms, docs/design/no-clipping.md)
	FMakeHumanViewNode ViewArms;     // the player's own body in first person (after the arms' solver)
	FMakeHumanArmsAsideNode ArmsAside;  // elbows out of the legs of somebody carried on the back
	FMakeHumanTwistNode Twist;       // twist bones share their limb's roll (after the arms, so IK turns spread too)
	bool bPhysics = false;

	virtual void Initialize(UAnimInstance* Instance) override;
	virtual FAnimNode_Base* GetCustomRootNode() override { return bPhysics ? static_cast<FAnimNode_Base*>(&ToLocal) : static_cast<FAnimNode_Base*>(&Retarget); }
	virtual void PreUpdate(UAnimInstance* Instance, float DeltaSeconds) override;
};

/**
 * The animation of a MakeHuman character (docs/design/makehuman.md): the game's mannequin animation, retargeted
 * with the character's own retargeter (the Game Animation Sample's generic retarget animation picks retargeters by
 * its own list and ignored ours), plus jiggle and hair physics (Pawns.MakeHumanPhysics, on by default).
 */
UCLASS(Transient, NotBlueprintable)
class UMakeHumanAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	void SetRetargeter(UIKRetargeter* InRetargeter);
	UIKRetargeter* GetRetargeter() const { return Retargeter; }
	/** How many soft bodies run (jiggle bones, hair strands and a tail), for the tests. */
	int32 GetPhysicsChains() const;
	/** The largest jiggle offset (cm) since the last call, for the tests. */
	float TakeLargestJiggle();
	/** The largest tail swing at the tip (degrees) since the last call, for the tests; 0 without a tail. */
	float TakeLargestTailSwing();
	/** How many hair strands simulate (0 without long hair or a ponytail), for the tests. */
	int32 GetHairStrands() const;
	/** The deepest any hair went into the body (cm) since the last call, for the tests; OutAnimated: how deep the hair
	 *  as animated (no physics) would have gone in the same frames. */
	float TakeLargestHairPenetration(float* OutAnimated = nullptr);
	/** Soft-tissue jiggle on or off (on by default). Off, breasts, buttocks and genitals stay as animated. */
	void SetSoftTissueEnabled(bool bEnabled);
	/** Whether the soft parts run (the creator's "Jiggle" box); skin squish on contact follows it too. */
	bool IsSoftTissueEnabled() const { return GetProxyOnGameThread<FMakeHumanAnimProxy>().Jiggle.bEnabled; }
	/** Breast jiggle, 0 (the default: firm, a small lag) to 1 (softer, looser and bouncier, still damped). */
	void SetBreastJiggle(float Amount);
	/** How big the breasts are (the creator's breast slider, -1 small .. 1 large, with the body's weight -1 .. 1 adding a
	 *  little): bigger breasts are heavier, so they swing lower, slower and further (sneed 2026-11-26: "larger breasts need
	 *  to jiggle more proportionate to size"); small ones hardly move. On top of SetBreastJiggle's looseness. */
	void SetBreastSize(float Size, float Weight = 0.0f);
	/** The breasts' spring now (for the tests): stiffness (1/s^2) and the farthest they lag (cm). */
	FVector2f GetBreastSpring() const;
	/** The breast spring for a looseness (0 .. 1) and mass (1 the default body's). */
	static void BreastSpringFor(float Looseness, float Mass, float& OutStiffness, float& OutDamping, float& OutRoom);
	float GetBreastLooseness() const { return BreastLooseness; }
	float GetBreastMass() const { return BreastMass; }
	/** How full the buttocks are (the creator's "Buttocks" slider, bodyButt -1 flat .. 1 full): fuller ones are heavier, so
	 *  they jiggle lower, slower and further (sneed 2026-11-30: "increase jiggle as size increases"); 0 is the body as it was. */
	void SetButtSize(float Size);
	float GetButtMass() const { return ButtMass; }
	/** The buttock spring's base stiffness and room for its mass (1 the default body's), before the body's softness. */
	static void ButtSpringFor(float Mass, float BaseStiffness, float BaseRoom, float& OutStiffness, float& OutRoom);
	/** How much tail the body shows (0 none, the default: the tail bones stay still .. 1 a full tail that swishes). */
	void SetTailAmount(float Amount);
	float GetTailAmount() const;
	/** An animal's tail by its mood, 0 to 1 each (colony::BodyLifePose): wagging, and hanging down. */
	void SetTailMood(float Wag, float Low);
	/** In the air: how far (0 to 1) the tail goes by colony::FlightTail instead of its own swish. */
	void SetTailFlight(float Weight, const colony::FlightTail& Way);
	int32 GetTailBones() const;
	/** Where a tail goes while its owner rests (docs/design/wings-tails-rest.md). */
	void SetTailRest(const FTailRestInput& InRest);
	/** Where a mesh of its own has the tail's bones, each from the first bone of this body (FMakeHumanTailNode::Bind). */
	void SetTailBind(const TArray<FTransform>& InBind);
	/** The tail's joints as drawn last, world space, and whether the rule has it (tests). */
	bool GetTailRest(TArray<FVector>& OutJoints) const;
	/** How soft the body's flesh is, from the creator's sliders (Weight -1 thin .. 1 heavy, Muscle -1 soft .. 1
	 *  muscular; older is a little looser): a heavy soft body's belly, thighs, arms and buttocks wobble more and
	 *  slower, a lean muscular one's hardly at all. */
	void SetBodySoftness(float Weight, float Muscle, float Age = 0.0f);
	/** A hit on this body: the soft parts near At get Velocity (cm/s), fading out over Radius (cm); the whole body
	 *  gets a tenth of it. */
	void AddHitKick(const FVector& At, const FVector& Velocity, float Radius = 40.0f);
	/** A blast at At: every soft part is pushed away from it, Speed (cm/s) at the centre fading to 0 at Radius (cm). */
	void AddBlastKick(const FVector& At, float Speed, float Radius = 800.0f);
	/** The softness last set (0 firm .. 1 very soft), for the tests and the creator's readout. */
	float GetBodySoftness() const { return BodySoftness; }
	/** Bones cut off (each with all below it): folded to a point from the next animation update on. */
	void SetSeveredBones(const TArray<FName>& Bones) { SeveredBones = Bones; }
	/** The head folded away for a first-person view from it (free hand mode), from the next animation update on. */
	void SetHeadHidden(bool bHide) { bHeadHidden = bHide; }
	bool IsHeadHidden() const { return bHeadHidden; }
	/** The largest limb roll the twist bones shared since the last call (degrees), for the tests; -1 without them. */
	float TakeLargestTwistRoll();
	/** A broken artificial arm hangs limp (docs/design/artificial-limbs.md): 0 left, 1 right; 0 off .. 1 fully. */
	void SetArmLimp(bool bRight, float Alpha) { LimpArm[bRight ? 1 : 0] = FMath::Clamp(Alpha, 0.0f, 1.0f); }
	float GetArmLimp(bool bRight) const { return LimpArm[bRight ? 1 : 0]; }
	const TArray<FName>& GetSeveredBones() const { return SeveredBones; }
	/** Kicks queued since the last animation update (moved to the spring node in PreUpdate). */
	TArray<FMakeHumanKick> PendingKicks;
	/** The deepest skin dent (cm) since the last call, for the tests. */
	float TakeDeepestDent();
	/** The left hand's wrist pulled to a point given in the right hand bone's space (a two-handed grip), the elbow bent
	 *  towards ElbowWorld; Alpha 0 is off. Its rotation stays as animated (within the wrist's range). */
	void SetLeftHandGrip(float Alpha, const FVector& InRightHandOffset, const FVector& InElbowWorld);
	/** The right hand's wrist moved to a point in this component's space (its rotation kept as animated), the elbow
	 *  bent towards a point in the same space; Alpha 0 is off. */
	void SetRightHandReach(float Alpha, const FVector& InTargetComponent, const FVector& InElbowComponent);
	/** The right hand stays where its animation puts it, but never inside the torso, and the elbows swing round the
	 *  chest (a reach behind the back for the next arrow, sneed 2026-12-09); Alpha 0 is off. */
	void SetRightHandClear(float Alpha);
	/** The left hand's wrist moved to a point in this component's space instead (a guard, a shield raised, hands under a
	 *  carried body's legs), the elbow bent towards a point in the same space; Alpha 0 is off. Replaces the grip. */
	void SetLeftHandReach(float Alpha, const FVector& InTargetComponent, const FVector& InElbowComponent);
	/** A hand's full goal (location and rotation, in any space): a weapon's grip (docs/design/weapon-hold.md). Replaces
	 *  whatever the hand was given before; Alpha 0 lets it go. */
	void SetHandGoal(bool bRight, const FMakeHumanHandGoal& Goal) { HandGoals[bRight ? 1 : 0] = Goal; }
	const FMakeHumanHandGoal& GetHandGoal(bool bRight) const { return HandGoals[bRight ? 1 : 0]; }
	/** Free hand mode's goal for a hand (UFreeHandSubsystem, docs/design/free-hand.md): while its Alpha is above 0 it is
	 *  used instead of whatever else that hand was given (a weapon's off-hand grip, a carry), so the mouse always wins. */
	void SetFreeHandGoal(bool bRight, const FMakeHumanHandGoal& Goal) { FreeHandGoals[bRight ? 1 : 0] = Goal; }
	FMakeHumanHandGoal FreeHandGoals[2];  // 0 left, 1 right
	/** A hand on the other one of a pair (docs/design/pair-motions.md), all in world space: the wrist's place, the way the
	 *  fingers and the palm look and the way the elbow points. Used instead of the hand's own goal, but free hand mode
	 *  wins; Alpha 0 lets it go. */
	void SetPairHand(bool bRight, float Alpha, const FVector& Wrist = FVector::ZeroVector, const FVector& Fingers = FVector::ZeroVector,
					 const FVector& Palm = FVector::ZeroVector, const FVector& Elbow = FVector::ZeroVector, bool bFlatHand = false);
	/** The same slot, for a hand that a clip already has nearly where it belongs: moved by `Shift` (world, cm), turned as animated
	 *  (docs/design/executions.md). Alpha 0 lets it go. */
	void SetPairShift(bool bRight, float Alpha, const FVector& Shift = FVector::ZeroVector);
	/** The fingers of that hand closed round what it holds while a clip moves it, whatever goal of a pair or a face it has besides. */
	void SetPairGrip(bool bRight, bool bClosed);
	/** Degrees the head tips down and to its own right (FMakeHumanNeckNode). */
	void SetHeadTip(float InNod, float InAside)
	{
		HeadNod = InNod;
		HeadAside = InAside;
	}
	FMakeHumanHandGoal PairHandGoals[2];  // 0 left, 1 right
	float HeadNod = 0.0f;
	float HeadAside = 0.0f;
	/** What to keep out of from now on (docs/design/no-clipping.md), world space; an empty one lets the rule go. */
	/** How the body casts right now (USpellSubsystem, for every ability); an empty pose lets it go. */
	void SetCastPose(const colony::cast::Pose& InPose) { CastPose = InPose; }
	colony::cast::Pose CastPose;
	/** A flurry's last kick (UMartialSubsystem): how high over the ground the left ankle goes, cm of this mesh, and its share, 0 to 1. */
	void SetKick(float High, float Share)
	{
		KickHigh = High;
		KickShare = Share;
	}
	float KickHigh = 0.0f;
	float KickShare = 0.0f;
	/** How it hangs in the air while the flight spell holds it up (ULevitateSubsystem), under the casting; an empty pose lets it go. */
	void SetFloatPose(const colony::cast::FloatPose& InPose) { FloatPose = InPose; }
	colony::cast::FloatPose FloatPose;
	void SetUnclip(FUnclipInput&& InInput) { UnclipInput = MoveTemp(InInput); }
	const FUnclipInput& GetUnclip() const { return UnclipInput; }
	/** Whether a body there is near enough to the camera for the rule. */
	static bool UnclipReaches(const UWorld& World, const FVector& Where);
	/** The deepest touch as animated and as drawn (cm) and what the rule cost (ms), last frame, for the tests; false while it doesn't run. */
	bool GetUnclipReport(double& OutBefore, double& OutAfter, double& OutMs) const;
	FUnclipInput UnclipInput;
	/** The body's up, forward and right in world space, used instead of the owner actor's (the first-person arms face
	 *  the view, not their holder); off with bOn false. */
	void SetBodyAxesOverride(bool bOn, const FVector& InUp = FVector::UpVector, const FVector& InForward = FVector::ForwardVector,
							 const FVector& InRight = FVector::RightVector)
	{
		bAxesOverride = bOn;
		AxesUp = InUp;
		AxesForward = InForward;
		AxesRight = InRight;
	}
	/** What an arm read after the solver's last pass (degrees; tests), false if it was not solved. */
	bool GetSolvedArm(bool bRight, colony::arm::ArmAngles& Out, float& OutShortBy) const;
	/** What the goal's hand turn asked of the arm before the wrist's limits (degrees; tests' notes), and the fingers' added curl. */
	bool GetWantedArm(bool bRight, colony::arm::ArmAngles& Out, float& OutCurl, float& OutSwivel) const;
	/** How much of its goal an arm took in the pose now drawn (0 none, 1 all of it): the goal set this frame is only solved
	 *  with the next pose. */
	float GetSolvedAlpha(bool bRight) const;
	/** The goal the arm was last solved to, in world space (tests: compared with where the hand is drawn), and how far
	 *  the shoulder came forward for it (cm, component units). */
	bool GetSolvedGoal(bool bRight, FTransform& OutGoalWorld, float& OutShoulderReach) const;
	/** The hand as the animation alone had it in the last pose, before the arms' goals (world space), and the way its fingers and
	 *  palm point; false before a pose. */
	bool GetAnimatedHand(bool bRight, FTransform& OutWorld, FVector& OutFingers, FVector& OutPalm) const;
	/** How deep (cm) an arm sank into its own body (torso, head, hips, thighs, breasts, pack) as animated and as drawn
	 *  after the body-clear fix, the elbow's swing (degrees) and how far the hand was moved (cm); false before a solve. */
	bool GetBodyClip(bool bRight, float& OutAnimated, float& OutFinal, float& OutSwivel, float& OutPushed) const;
	/** Rigid things worn on the body (a jump pack): tubes in a bone's space the arms keep out of (FMakeHumanArmsNode::BodyProps). */
	void SetBodyProps(const TArray<FMakeHumanArmsNode::FBodyProp>& Props) { BodyProps = Props; }
	TArray<FMakeHumanArmsNode::FBodyProp> BodyProps;
	/** How deep (cm) an arm still went into its held weapon after the last solve, and with its elbow the natural way. */
	bool GetArmClip(bool bRight, float& OutClip, float& OutNatural, int32& OutTubes, FVector& OutShoulder, FVector& OutFirstTube) const;
	/** What the swinging arms keep out of and the chest's front, both held on the upper chest bone (spine_05, else spine_03, in
	 *  its space); Alpha 0 lets the arms swing freely again (FMakeHumanArmsAsideNode). */
	void SetArmsAside(float Alpha, const FVector& Ahead = FVector::ForwardVector, const TArray<FMakeHumanArmBar>& Bars = TArray<FMakeHumanArmBar>());
	float ArmsAsideAlpha = 0.0f;
	FVector ArmsAsideAhead = FVector::ForwardVector;
	TArray<FMakeHumanArmBar> ArmsAsideBars;
	/** The worn suit's body (FMakeHumanSuitNode), from the next animation update on; a default SuitBody is no suit. */
	void SetSuitBody(const colony::SuitBody& InSuit) { SuitBody = InSuit; }
	const colony::SuitBody& GetSuitBody() const { return SuitBody; }
	colony::SuitBody SuitBody;
	/** The body's own leg, shin and arm lengths (FMakeHumanSuitNode), times its base's. */
	void SetLimbLengths(float Leg, float Shin, float Arm)
	{
		LegLength = FMath::Clamp(Leg, 0.8f, 1.35f);
		ShinLength = FMath::Clamp(Shin, 0.8f, 1.35f);
		ArmLength = FMath::Clamp(Arm, 0.8f, 1.25f);
	}
	/** The build's joints, hands and feet (FMakeHumanSuitNode). */
	void SetBodyPose(const colony::BodyPose& InPose) { BodyPose = InPose; }
	colony::BodyPose BodyPose;
	/** The head's size, and the neck's thickness, times what the body was made with (FMakeHumanSuitNode). */
	void SetHeadSize(float InHead, float InNeck)
	{
		HeadSize = FMath::Clamp(InHead, 0.7f, 1.6f);
		NeckSize = FMath::Clamp(InNeck, 0.7f, 1.6f);
	}
	float HeadSize = 1.0f;
	float NeckSize = 1.0f;
	float LegLength = 1.0f;
	float ShinLength = 1.0f;
	float ArmLength = 1.0f;
	/** A harpy's feet (FMakeHumanSuitNode): the toes this far ahead of a raised heel, the back claw this far behind it. */
	void SetHarpyFeet(bool bOn, float ForwardCm, float BehindCm)
	{
		bHarpyFeet = bOn;
		ToesForwardCm = ForwardCm;
		ClawBehindCm = FMath::Max(BehindCm, 1.0f);
	}
	bool bHarpyFeet = false;
	float ToesForwardCm = 0.0f;
	float ClawBehindCm = 1.0f;
	/** Flying on its own wings (FPawnFlightNode): how much of the body the flight pose has, 0 none .. 1 all of it. */
	void SetFlight(float Weight, const colony::FlightPose& Pose, float Aim = 0.0f)
	{
		FlightWeight = Weight;
		FlightPose = Pose;
		FlightAim = Aim;
	}
	float FlightAim = 0.0f;  // ...and how far its hands are on a weapon it aims meanwhile
	float FlightWeight = 0.0f;
	colony::FlightPose FlightPose;
	/** Astride a seat (FMakeHumanSeatNode), all in world space: the saddle's top, the foot pads, the hand grips and the
	 *  seat's forward and up; off with bOn false. Set every frame while riding (ASimPawnActor). */
	void SetSeat(bool bOn, const FVector& InHip = FVector::ZeroVector, const FVector& InFootL = FVector::ZeroVector, const FVector& InFootR = FVector::ZeroVector,
				 const FVector& InHandL = FVector::ZeroVector, const FVector& InHandR = FVector::ZeroVector, const FVector& InForward = FVector::ForwardVector,
				 const FVector& InUp = FVector::UpVector, bool bInHands = true, float InWeight = 1.0f)
	{
		bSeat = bOn;
		SeatHip = InHip;
		SeatFoot[0] = InFootL;
		SeatFoot[1] = InFootR;
		SeatHand[0] = InHandL;
		SeatHand[1] = InHandR;
		SeatForward = InForward;
		SeatUp = InUp;
		bSeatHands = bInHands;
		SeatWeight = InWeight;
	}
	bool IsSeated() const { return bSeat; }
	/** Where a foot stands (FMakeHumanFeetNode), world space: the spot under its ankle, and the way the knees go (zero: their
	 *  own). Weight 0 lets it go. */
	void SetFootGoal(bool bRight, float InWeight, const FVector& InSole = FVector::ZeroVector, const FVector& InKnee = FVector::ZeroVector)
	{
		FootGoalWeight[bRight ? 1 : 0] = InWeight;
		FootGoalSole[bRight ? 1 : 0] = InSole;
		FootGoalKnee = InKnee;
	}
	float FootGoalWeight[2] = {0.0f, 0.0f};  // 0 left, 1 right
	FVector FootGoalSole[2] = {FVector::ZeroVector, FVector::ZeroVector};
	FVector FootGoalKnee = FVector::ZeroVector;
	bool bSeat = false;
	bool bSeatHands = true;  // both hands on the grips or the reins; false: they stay on the gun it shoots
	float SeatWeight = 1.0f;  // how far into the seat it is: part of the way while climbing on or off (its clip shows the rest)
	FVector SeatHip = FVector::ZeroVector;
	FVector SeatFoot[2] = {FVector::ZeroVector, FVector::ZeroVector};
	FVector SeatHand[2] = {FVector::ZeroVector, FVector::ZeroVector};
	FVector SeatForward = FVector::ForwardVector;
	FVector SeatUp = FVector::UpVector;
	/** First person (docs/design/first-person.md): this body's eyes are the camera. Set every frame while they are. */
	void SetFirstPerson(bool bOn, const FFirstPersonArms& InArms = FFirstPersonArms())
	{
		bFirstPerson = bOn;
		FirstPersonArms = InArms;
	}
	bool IsFirstPersonBody() const { return bFirstPerson; }
	const FFirstPersonArms& GetFirstPersonArms() const { return FirstPersonArms; }
	/** The body as its last pose animated it, before first person moved it; false until one was made. */
	bool GetFirstPersonRead(FFirstPersonBodyRead& Out) const;
	bool bFirstPerson = false;
	FFirstPersonArms FirstPersonArms;
	FMakeHumanHandGoal HandGoals[2];  // 0 left, 1 right
	bool bAxesOverride = false;
	FVector AxesUp = FVector::UpVector;
	FVector AxesForward = FVector::ForwardVector;
	FVector AxesRight = FVector::RightVector;

protected:
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) override;

private:
	void ApplySoftness();

	UPROPERTY()
	TObjectPtr<UIKRetargeter> Retargeter;
	TArray<FName> SeveredBones;
	bool bHeadHidden = false;
	float LimpArm[2] = {0.0f, 0.0f};
	float BodySoftness = 0.5f;
	float BreastLooseness = 0.0f;  // SetBreastJiggle
	float BreastMass = 1.0f;       // SetBreastSize: the breasts' mass against the default body's (about 0.35 .. 6)
	float ButtMass = 1.0f;         // SetButtSize: the buttocks' mass against the default body's (about 0.5 .. 2)
	void ApplyButtSpring();
	void ApplyBreastSpring();

	/** A dent in the skin where a hit landed (M_MH_SkinDetail's SkinDent, custom primitive data 16 to 25): pushed in along
	 *  the skin's normal round a point that rides on the nearest bone, then springing back past flat and settling. */
	struct FDent
	{
		FName Bone;
		FVector Local = FVector::ZeroVector;  // the point in the bone's space
		float Depth = 0.0f;                   // cm at the deepest
		float Radius = 10.0f;                 // cm
		float Age = 0.0f;                     // s
	};
	FDent Dents[2];
	int32 NextDent = 0;
	float DeepestDent = 0.0f;
	bool bDentsShown = false;
};
