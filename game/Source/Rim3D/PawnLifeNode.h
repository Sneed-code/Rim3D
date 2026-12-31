#pragma once

#include "Animation/AnimNodeBase.h"
#include "BonePose.h"
#include "CoreMinimal.h"

#include "ColonySim/BodyLife.h"

/**
 * The life layer, over everything else a pawn's animation does (docs/design/body-life.md): turns the head to what the pawn
 * looks at, ducks, breathes, and leans into slopes, wind and loads. The angles come from colony::BodyLife; this only
 * lays them on the bones, a share to each, so any clip underneath keeps playing. Runs on animation worker threads.
 */
struct FSimPawnLifeNode : public FAnimNode_Base
{
	FAnimNode_Base* Source = nullptr;
	/** The proxy's copy of the pawn's angles (degrees). */
	const colony::BodyLifePose* Life = nullptr;

	virtual void Initialize_AnyThread(const FAnimationInitializeContext& Context) override;
	virtual void CacheBones_AnyThread(const FAnimationCacheBonesContext& Context) override;
	virtual void Update_AnyThread(const FAnimationUpdateContext& Context) override;
	virtual void Evaluate_AnyThread(FPoseContext& Output) override;

private:
	/** Lifts the left hand to the mouth, its back to the tongue (an animal's kin licking it), by Share of the way. */
	void RaiseHand(FCompactPose& Pose, float Share) const;

	FCompactPoseBoneIndex Spine[3] = {FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE)};
	FCompactPoseBoneIndex Clavicle[2] = {FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE)};
	FCompactPoseBoneIndex Neck = FCompactPoseBoneIndex(INDEX_NONE);
	FCompactPoseBoneIndex Head = FCompactPoseBoneIndex(INDEX_NONE);
	FCompactPoseBoneIndex UpperArm = FCompactPoseBoneIndex(INDEX_NONE);
	FCompactPoseBoneIndex LowerArm = FCompactPoseBoneIndex(INDEX_NONE);
	FCompactPoseBoneIndex Hand = FCompactPoseBoneIndex(INDEX_NONE);
	/** The place before the lips in the head bone's frame, and in the hand's: the middle of its back, the way the fingers and
	 *  the back point. From the reference pose. */
	FVector LipsAt = FVector::ZeroVector;
	FVector BackAt = FVector::ZeroVector;
	FVector FingersWay = FVector::ForwardVector;
	FVector BackWay = FVector::UpVector;
};
