#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"

#include "ColonySim/BodyLife.h"

#include "PawnAnimInstance.generated.h"

class UAnimSequence;
class UPoseSearchDatabase;

/** How much animation a pawn gets, picked by its distance to the camera (USimPawnSubsystem). */
UENUM()
enum class ESimPawnDetail : uint8
{
	/** Motion matching on the sample's databases, every frame. */
	Full,
	/** An idle, walk or run loop picked by speed, played faster or slower to match it. */
	Simple,
};

/** The body zones the picture knows (docs/design/body-health.md part E): where a hit lands, what limps, what is patched. */
enum class ESimPawnZone : uint8
{
	Head,
	Torso,
	ArmLeft,
	ArmRight,
	LegLeft,
	LegRight,
	Count,
};

/** A blow or a bullet landing on a zone: the struck part is knocked along `Direction` and springs back. */
struct FSimPawnKick
{
	ESimPawnZone Zone = ESimPawnZone::Torso;
	/** The way the blow travels, in the mesh's own space (the mannequin faces +Y there), unit length. */
	FVector Direction = FVector::YAxisVector;
	/** 0 to 1. */
	float Strength = 0.5f;
};

/** What a pawn actor tells its animation before each update (game thread). World units (cm). */
struct FSimPawnAnimInputs
{
	FVector Location = FVector::ZeroVector;
	/** The actor's yaw, degrees. The mesh faces the same way. */
	float Yaw = 0.0f;
	/** Ground velocity in cm per second at 1x (the animation runs faster at 2x and 3x). */
	FVector Velocity = FVector::ZeroVector;
	/** How fast the pawn walks on flat open ground, cm per second at 1x. */
	float CruiseSpeed = 400.0f;
	/** Walk (0), run (1), sprint (2) or crouch (3) (docs/design/gait.md): motion matching picks only that gait's clips.
	 *  Crouch is the sim's crouching stance (C) at a walking pace: the sample's crouched walks and the crouched idle. */
	uint8 Gait = 1;
	/** The sim's route still ahead, nearest point first. */
	TArray<FVector, TInlineAllocator<8>> Route;
	ESimPawnDetail Detail = ESimPawnDetail::Full;
	/** Set for one update when the pawn jumped (spawned, loaded): forgets the trajectory. */
	bool bTeleported = true;
	/** The body keeps a facing of its own (a clip, a lock-on): the walk steps sideways or backwards under it rather than
	 *  predicting a turn towards where it goes. */
	bool bHoldFacing = false;
	/** A shove or alignment step already has a velocity, independent of the pawn's route. */
	bool bCarriedStep = false;
	/** Directional recoil in mesh space, additive over the current spine pose. */
	FQuat HitLean = FQuat::Identity;
	/** Standing, a turn twists the upper body over planted feet (docs/design/pawns.md "Standing still"); off while a
	 *  whole-body clip, a roll, a jump or a crawl has the body. */
	bool bStandTwist = true;
	/** The feet turn with the body at once, no held feet and no twist at the waist: through a melee swing, so the body
	 *  turns the weapon with it instead of twisting under it (sneed 2026-11-22: a mace swing while turning). */
	bool bTurnFeet = false;
	/** A whole-body clip still shows (blending out after the sim's clip ended, or a crouching action): the legs are
	 *  the clip's, so neither the feet holds nor the hips' pull to the sim's position may act on them. */
	bool bLegsFromClip = false;
	/** A fighter's whole-body clip on the ground (a blow, a stagger, a dodge): each foot that is down stays where it came
	 *  down and steps after the body when the sim carries it further than the clip does (colony::FootPlant,
	 *  docs/design/melee-feet.md). */
	bool bPlantFeet = false;
	/** Frozen to the ground (docs/design/abilities.md "Frost nova"): neither foot moves or turns at all, whatever plays; the hips
	 *  stay near enough for the legs to reach them and the body above twists as far as it can. */
	bool bFeetStuck = false;
	/** How far its arms may go out for balance when that begins: 0 with something in the hands. */
	float StuckArms = 0.0f;
	// --- The hit layer (docs/design/body-health.md part E), on top of whatever animation plays. ---
	/** Hits since the animation last took them: it empties the list when it has. */
	TArray<FSimPawnKick, TInlineAllocator<4>> Kicks;
	/** How badly each leg is hurt, 0 (whole) to 1: the body lurches over a hurt leg while that foot is down. */
	float LimpLeft = 0.0f;
	float LimpRight = 0.0f;
	/** 0 to 1: bent over a wound it is patching, and the zone. */
	float Patch = 0.0f;
	ESimPawnZone PatchZone = ESimPawnZone::Torso;
	/** Off for a ragdoll and for far pawns: the layer does nothing and forgets its springs. */
	bool bHitLayer = true;
	/** 0 to 1: how much a montage in the upper-body slot leaves the arms as they are beneath it (a hit react or a
	 *  stagger: the chest, neck and head reel, the arms keep holding the gun or hanging; sneed 2026-11-27: "when I
	 *  shoot a pawn sometimes they raise their right arm then lower it"). */
	float UpperArmsKept = 0.0f;
	/** Easing out of a ragdoll (a downed crawler a blast punted, sneed 2026-12-09): the pose the physics body lay in
	 *  (local bone transforms by the mesh's bone index, ASimPawnActor::PuntDowned) laid over the animation at this
	 *  weight, 1 to 0, so the body moves from where it landed back into the crawl with no snap. */
	float RecoverBlend = 0.0f;
	TArray<FTransform> RecoverPose;
	/** The look, the breath and the lean laid over it all (docs/design/body-life.md), from UBodyLifeSubsystem. */
	colony::BodyLifePose Life;
	/** The settle layer (PawnSettle.h): a new number asks for a settle now, over SettleSeconds (the actor's RequestSettle). */
	int32 SettleAsked = 0;
	float SettleSeconds = 0.4f;
	/** The body is placed from its own pose after each frame (a fall's landing, a parkour move's warp: the actor's
	 *  RefreshTraverseSetBack): the settle layer's gap carry leaves its place alone then, or the two would fight. */
	bool bPlacedFromPose = false;
	/** A whole-body clip (or one fading out) has its travel taken out of the body's place, and that is made exact only after
	 *  the pose (RefreshMotionSetBack): until then the mesh stands where the estimate put it, so a hips' jump measured
	 *  from it is the estimate's miss, not a jump. The settle layer measures no jump of the place while it is so. */
	bool bPlaceEstimated = false;
};

/** What the animation did, copied back after each update. Read by the smoke test. */
struct FSimPawnAnimStats
{
	ESimPawnDetail Detail = ESimPawnDetail::Simple;
	/** The animation the blend stack plays now, and the database motion matching took it from. */
	FName PlayingAsset;
	FName Database;
	float PlayRate = 1.0f;
	/** Motion matching searches run and how many of them started a new animation. */
	int32 Searches = 0;
	int32 Jumps = 0;
	// The hit layer: kicks taken so far, how far the most bent zone is off its animation now (degrees), the largest it
	// has been, and how far the body leans over a hurt leg now (0 to 1).
	int32 Kicks = 0;
	/** Frames an arm's kick had its swing in toward the chest dropped (the body stops an arm knocked across it). */
	int32 ArmKicksStopped = 0;
	/** Frames a patching hand reached for its wound. */
	int32 PatchReaches = 0;
	/** Upper arms held pointing as they were in the body's frame under a hit react (the chest no longer carries them round). */
	int32 UpperArmsHeld = 0;
	float WobbleDegrees = 0.0f;
	float MaxWobbleDegrees = 0.0f;
	float LimpNow = 0.0f;
	float MaxLimp = 0.0f;
	/** Standing still: a standing idle plays and motion matching rests (it shuffled the feet). */
	bool bStandingIdle = false;
	/** Standing idles started (each stop picks one at random) and drifts from one to another while standing. */
	int32 IdlesStarted = 0;
	int32 IdleDrifts = 0;
	/** Seam blends (an idle blended into its own start before its end, so it never wraps on screen). */
	int32 IdleSeams = 0;
	/** Motion matching picks thrown away: a turn, pivot or reface clip, or a run clip at a walking pace. */
	int32 BannedPicks = 0;
	/** Walking feet: how much the walking foot lock shows (0 to 1) and how many feet it holds now. */
	float WalkLock = 0.0f;
	int32 WalkFeetHeld = 0;
	/** Which feet the walking lock holds fully now: bit 0 the left, bit 1 the right. */
	int32 WalkHeldMask = 0;
	/** Degrees the upper body is twisted over planted feet now (a standing turn), and the most it has been. */
	float StandTwistDegrees = 0.0f;
	float MaxStandTwistDegrees = 0.0f;
	/** Standing feet: how much the hold on them shows (0 to 1), whether a foot is stepping round now, steps so far. */
	float FootHold = 0.0f;
	bool bFootStepping = false;
	/** The fight's feet (colony::FootPlant): whether they are at work, which are held (bit 0 left, 1 right) and steps taken. */
	bool bFeetPlanted = false;
	int32 PlantHeldMask = 0;
	int32 PlantSteps = 0;
	int32 FootSteps = 0;
	/** The settle layer (docs/design/body-motion.md "Settling"): settles started by kind, the biggest jumps it caught, and
	 *  how much of a held pose shows now. */
	int32 SettlesEnded = 0;
	int32 SettlesStarted = 0;
	int32 SettlePosePops = 0;
	int32 SettlePlacePops = 0;
	int32 SettlesAsked = 0;
	float SettleMaxPopDegrees = 0.0f;
	float SettleMaxPopCm = 0.0f;
	float SettleWeight = 0.0f;
};

/**
 * The animation of one sim pawn, all in C++ (no Animation Blueprint): a hit layer (struck parts wobble and spring
 * back, a limp, the patching bend; body-health.md part E) over an upper-body montage slot over a montage slot over a
 * locomotion node that either motion matches (ESimPawnDetail::Full) or plays loops by speed
 * (Simple), through Epic's blend stack. The trajectory for motion matching is the pawn's real
 * history plus a prediction along the sim's route. See docs/design/pawns.md.
 */
UCLASS(Transient, NotBlueprintable)
class RIM3D_API USimPawnAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	USimPawnAnimInstance();

	/** The databases to search, the standing idles (with the footprint each stands on: USimPawnSubsystem::GetIdleFeet)
	 *  and the loops for simple detail. Call once, before the first update. */
	void SetAssets(const TArray<TObjectPtr<const UPoseSearchDatabase>>& InDatabases, const TArray<TObjectPtr<UAnimSequence>>& InIdles,
		const TArray<int32>& InIdleFeet, UAnimSequence* InWalk, float InWalkSpeed, UAnimSequence* InRun, float InRunSpeed);

	/** The idle a crouching pawn stands in (USimPawnSubsystem's crouch loop); null keeps the standing idles. */
	void SetCrouchIdle(UAnimSequence* InCrouchIdle) { CrouchIdle = InCrouchIdle; }

	/** Set every frame by the pawn actor before the mesh ticks. */
	FSimPawnAnimInputs Inputs;

	/** The montage slot drawn on the chest, arms and head only, over whatever the legs do (walking, the default slot):
	 *  staggers, flinches and the player's swings (docs/design/body-motion.md "Upper-body clips"). */
	static const FName UpperBodySlot;

	// --- The hold layer (docs/design/weapon-hold.md): the held weapon's stance on the spine and arms, over the walk. ---

	/** The upper body plays Clip (looping) over the locomotion, cross-fading from the clip before over BlendSeconds; null
	 *  for none. Weight is how much it shows (0 to 1), eased towards at WeightRate per second. */
	/** HoldAt >= 0: the clip plays once up to that moment (s) and holds there (a block raised and held, sneed 2026-11-23:
	 *  "it loops, it's supposed to be a natural hold"); below 0 it loops. */
	void SetUpperStance(UAnimSequence* Clip, float Weight, float BlendSeconds = 0.2f, float WeightRate = 5.0f, float HoldAt = -1.0f);
	/** The clip the next SetUpperStance gives is stood up (sneed 2026-11-25: "the animation to block with fists is bad
	 *  because you lean back"): where its chest leans back of the walk's own, the chest is turned forward about spine_01 to
	 *  this many degrees forward of the walk's; below 0 the clip keeps its own lean. Each frame, before SetUpperStance; it
	 *  stays with the clip as it fades out. */
	void SetUpperUpright(float ForwardDegrees) { UpperUprightNext = ForwardDegrees; }
	/** The upper body's clip is at this moment (s) now, whatever its own pace: a reload keeps time with the gun's. Each
	 *  frame, after SetUpperStance; below 0 it plays by itself. */
	void SetUpperTime(float Seconds) { UpperTimeGiven = Seconds; }
	/** Bends the body forward at the waist by this many degrees (a load on the back), eased in and out. */
	void SetSpineBend(float Degrees) { SpineBendTarget = Degrees; }
	UAnimSequence* GetUpperStance() const { return UpperClip; }
	float GetUpperWeight() const { return UpperWeight; }
	float GetSpineBend() const { return SpineBend; }
	/** Advances the layer's clocks and weights (game thread, from the proxy's PreUpdate). */
	void AdvanceUpper(float DeltaSeconds);

	const FSimPawnAnimStats& GetStats() const { return Stats; }
	/** Eases the body on from the pose it is in now over `Seconds`, whatever plays next (the settle layer). */
	void RequestSettle(float Seconds)
	{
		++Inputs.SettleAsked;
		Inputs.SettleSeconds = Seconds;
	}

protected:
	/** After the pose is worked out: the pawn makes its clip set-back exact (ASimPawnActor::RefreshMotionSetBack). */
	virtual void NativePostEvaluateAnimation() override;
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;

private:
	friend struct FSimPawnAnimInstanceProxy;

	UPROPERTY(Transient)
	TArray<TObjectPtr<const UPoseSearchDatabase>> Databases;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> IdleLoop;  // the first of IdleLoops

	UPROPERTY(Transient)
	TArray<TObjectPtr<UAnimSequence>> IdleLoops;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> CrouchIdle;
	TArray<int32> IdleFeet;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> WalkLoop;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> RunLoop;

	float WalkLoopSpeed = 150.0f;
	float RunLoopSpeed = 400.0f;

	FSimPawnAnimStats Stats;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> UpperClip;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> UpperOldClip;
	float UpperTime = 0.0f;
	float UpperOldTime = 0.0f;
	float UpperHoldAt = -1.0f;     // the clip holds at this moment (s); below 0 it loops
	float UpperOldHoldAt = -1.0f;
	float UpperTimeGiven = -1.0f;  // SetUpperTime
	float UpperBlend = 1.0f;       // the new clip's share against the old one
	float UpperBlendRate = 5.0f;
	float UpperWeight = 0.0f;      // how much the layer shows now
	float UpperWeightTarget = 0.0f;
	float UpperWeightRate = 5.0f;
	float SpineBend = 0.0f;        // degrees now
	float SpineBendTarget = 0.0f;
	float UpperUprightNext = -1.0f;  // SetUpperUpright, for the next SetUpperStance
	float UpperUpright = -1.0f;      // the clip's (degrees forward of the walk's chest; below 0 its own lean)
	float UpperOldUpright = -1.0f;   // the clip it fades from
};
