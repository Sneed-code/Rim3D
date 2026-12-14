#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNodeBase.h"

struct FSimPawnAnimInputs;
struct FAnimInstanceProxy;

/** What the settle layer did, for the smoke tests (USimPawnAnimInstance::GetStats). */
struct FSimPawnSettleStats
{
	/** Settles started: a montage ended with nothing after it, one started, a jump in the pose or the body's place. */
	int32 Ended = 0;
	int32 Started = 0;
	int32 PosePops = 0;
	int32 PlacePops = 0;
	int32 Asked = 0;
	/** The biggest jump caught (degrees on a joint, cm of the hips in the world), and how much of the held pose shows now. */
	float MaxPopDegrees = 0.0f;
	float MaxPopCm = 0.0f;
	float Weight = 0.0f;
};

/**
 * The settle layer (docs/design/body-motion.md "Settling", sneed 2026-12-10: "no matter what happens a pawn's animation
 * never resets, it just has a default return to stance, natural, fluid"). One rule for every body, every clip: whenever
 * what plays underneath changes (a clip ends with nothing after it, another starts, the pose or the body's place jumps
 * for any reason), the body goes on from the pose it is really in, moving as it was moving, and eases into what plays
 * now: dead blending (the last pose carried on by its own speed, dying away, faded out under the new animation).
 * Nothing ever pops; nothing stops either, because the pose underneath is never held back, only faded in.
 */
struct FSimPawnSettleNode : public FAnimNode_Base
{
	FAnimNode_Base* Source = nullptr;
	/** The pawn's inputs as the proxy copied them this update (bHitLayer off = ragdoll or far: passes through). */
	const FSimPawnAnimInputs* Inputs = nullptr;
	/** Lists the montages active this update (any slot): given by the proxy, which alone may read its montage data. */
	void (*ReadMontages)(const FAnimInstanceProxy& Proxy, TArray<TWeakObjectPtr<const UObject>, TInlineAllocator<4>>& Out) = nullptr;
	FSimPawnSettleStats Stats;

	virtual void Initialize_AnyThread(const FAnimationInitializeContext& Context) override;
	virtual void CacheBones_AnyThread(const FAnimationCacheBonesContext& Context) override;
	virtual void Update_AnyThread(const FAnimationUpdateContext& Context) override;
	virtual void Evaluate_AnyThread(FPoseContext& Output) override;

private:
	void Forget();
	void Start(float Seconds);

	// The pose this layer put out last frame and the frame before's speed (local, by compact bone index).
	TArray<FTransform> Last;
	TArray<FVector> LastLinear;   // cm/s
	TArray<FVector> LastAngular;  // rad/s, a rotation vector in the parent's space
	// What the animation underneath gave last frame (to see a jump in it) and how fast it moved.
	TArray<FQuat> SourceLast;
	TArray<FVector> SourceAngular;
	// The pose the settle goes on from, and its speed then.
	TArray<FTransform> Held;
	TArray<FVector> HeldLinear;
	TArray<FVector> HeldAngular;
	float Age = -1.0f;       // seconds into the settle; below 0 none
	float Length = 0.4f;
	float Delta = 0.0f;      // this update's seconds
	int32 AskedSeen = 0;
	bool bHave = false;
	bool bOn = true;
	bool bTeleported = false;
	// Montages that showed last update (any slot), to see one end or start.
	TArray<TWeakObjectPtr<const UObject>, TInlineAllocator<4>> MontagesBefore;
	int32 PendingEnd = 0;     // 1 a montage ended with nothing new, 2 one started
	// The hips in the world: where the animation underneath put them last frame and how fast they went; the gap left by a
	// jump of the body's place, faded out over the settle (component space, cm).
	FVector HipsWorldLast = FVector::ZeroVector;
	FVector HipsWorldSpeed = FVector::ZeroVector;
	bool bHipsKnown = false;
	bool bHipsSpeedKnown = false;
	/** The gap carry (body-motion.md "The no-pop rule"): a jump of the body's place in the world (the mesh moved under a
	 *  set-back that dropped, a snap to the sim's spot) is taken out at once and eased away over the settle, so the whole
	 *  body glides over instead of jumping. World cm; GapAge below 0: none. */
	FVector Gap = FVector::ZeroVector;
	float GapAge = -1.0f;
	float GapLength = 0.35f;
	FTransform ComponentToWorld = FTransform::Identity;
	FTransform LastComponentToWorld = FTransform::Identity;
	FCompactPoseBoneIndex Hips = FCompactPoseBoneIndex(INDEX_NONE);
	/** Bones a jump is looked for on (the trunk, the limbs' first joints and the head). */
	TArray<FCompactPoseBoneIndex, TInlineAllocator<16>> Watched;
};
