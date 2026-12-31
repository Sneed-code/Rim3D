#pragma once

#include "CoreMinimal.h"

#include "BoneControllers/AnimNode_SkeletalControlBase.h"

#include "ColonySim/CastMotion.h"
#include "ColonySim/FloatMotion.h"
#include "ColonySim/Unclip.h"

#include <vector>

#include "PawnCastNode.generated.h"

struct FReferenceSkeleton;

/**
 * Casting laid over whatever a body does (docs/design/abilities.md "The body in it"): the arms, shoulders, back, hips and head
 * of colony::cast, the same code as the cloud's previews and clipping check. The feet stay where the animation has them, unless the flight
 * spell holds the body up. Runs after
 * the arms' own goals and before the no-clipping rule, and only while there is a pose.
 */
USTRUCT()
struct FPawnCastNode : public FAnimNode_SkeletalControlBase
{
	GENERATED_BODY()

	colony::cast::Pose Pose;
	colony::cast::FloatPose Float;  // held up in the air by the flight spell: laid on first, the casting over it
	float KickHigh = 0.0f;   // a flurry's last kick: how high over the ground the left ankle goes, cm in component space,
	float KickShare = 0.0f;  // and how far it is on its way there
	FVector Up = FVector::UpVector;  // the body's axes in component space
	FVector Forward = FVector(0.0, 1.0, 0.0);
	FVector Right = FVector(-1.0, 0.0, 0.0);

	/** False: not a body that casts with its arms. */
	bool Setup(const FReferenceSkeleton& Skeleton);
	bool IsReady() const { return Rig.ready(); }

	virtual void EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms) override;
	virtual bool IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones) override;
	virtual void InitializeBoneReferences(const FBoneContainer& RequiredBones) override {}

private:
	colony::cast::Rig Rig;
	std::vector<int> Parent;
	std::vector<colony::unclip::Frame> RefLocal;  // for bones a far level of detail drops
	std::vector<colony::unclip::Frame> Bones;
};
