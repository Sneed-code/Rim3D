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
	FCompactPoseBoneIndex Spine[3] = {FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE)};
	FCompactPoseBoneIndex Clavicle[2] = {FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE)};
	FCompactPoseBoneIndex Neck = FCompactPoseBoneIndex(INDEX_NONE);
	FCompactPoseBoneIndex Head = FCompactPoseBoneIndex(INDEX_NONE);
};
