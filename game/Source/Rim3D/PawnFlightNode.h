#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "BoneControllers/AnimNode_SkeletalControlBase.h"

#include "ColonySim/FlightPose.h"

#include "PawnFlightNode.generated.h"

/**
 * A body in the air on its own wings (docs/design/flight.md "The pose"): every main bone where colony::FlightPoser puts it, over
 * whatever the animation has, as much as Alpha says. First after the retarget: the legs' and arms' own lengths, the weapon in
 * the hand, the hair and the soft parts come after it as they always do.
 */
USTRUCT()
struct FPawnFlightNode : public FAnimNode_SkeletalControlBase
{
	GENERATED_BODY()

	FBoneReference Bones[colony::kPoseBones];
	FQuat RestTurn[colony::kPoseBones];  // component space, standing
	FVector RestAt[colony::kPoseBones];
	double Size = 1.0;  // this body's hips against the rig's the pose was made on
	bool bRest = false;
	colony::FlightPose Pose;

	/** The bones and the standing pose of the mesh (game thread, when the animation starts). */
	void Setup(const FReferenceSkeleton& Ref);
	virtual void EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms) override;
	virtual bool IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones) override;
	virtual void InitializeBoneReferences(const FBoneContainer& RequiredBones) override;
};

/** The wings' own bones, set outright: on the back or in the air, there is no clip (the harpy's SK_HarpyWings). */
USTRUCT()
struct FHarpyWingAnimProxy : public FAnimInstanceProxy
{
	GENERATED_BODY()

	FHarpyWingAnimProxy() = default;
	explicit FHarpyWingAnimProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	colony::WingPose Wings[2];  // left, right, both as a left one
	bool bLost[2] = {false, false};
	colony::WingKind Kind = colony::WingKind::Feather;
	virtual void PreUpdate(UAnimInstance* Instance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;
};

UCLASS(Transient, NotBlueprintable)
class UHarpyWingAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	colony::WingPose Wings[2];
	bool bLost[2] = {false, false};  // torn off: folded away into the shoulder
	colony::WingKind Kind = colony::WingKind::Feather;  // which of the two meshes it moves

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) override;
};
