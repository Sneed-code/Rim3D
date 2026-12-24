#pragma once

#include "CoreMinimal.h"

#include "BoneControllers/AnimNode_SkeletalControlBase.h"
#include "BodyTubes.h"

#include "ColonySim/Unclip.h"

#include <vector>

#include "UnclipNode.generated.h"

/** What a body is kept out of this frame, besides itself (docs/design/no-clipping.md). Set by whoever draws it, every frame. */
struct FUnclipInput
{
	const BodyTubes::FBody* Body = nullptr;  // this body's own tubes; null: the rule doesn't run
	struct FOther
	{
		std::vector<colony::unclip::Tube> Tubes;  // world, cm
		std::vector<unsigned char> Trunk;
		double Share = 1.0;                       // how much of the way out is this body's (half each for a pair)
	};
	std::vector<FOther> Others;
	bool bMayShift = false;                      // it stands on its feet: the whole body may step back from another's
	bool bStruggle = false;                      // two who fight on the ground (colony::unclip::struggle), above `Ground`
	FVector Ground = FVector::ZeroVector;        // world, cm: a spot of the ground they are on
	unsigned Fixed = 0;                          // hands that hold on to something: bit 0 left, 1 right
};

/**
 * The one no-clipping rule on a drawn body: after every other move of the arms, legs and head, whatever is inside this body or
 * another is eased out of it. Same code as the checker in tools/clipping, so what passes there passes here.
 */
USTRUCT()
struct FUnclipNode : public FAnimNode_SkeletalControlBase
{
	GENERATED_BODY()

	FUnclipInput Input;      // the others in component space by then
	float Seconds = 0.0f;
	double Unit = 100.0;     // component units in a metre
	FVector Up = FVector::UpVector;
	double LastBefore = 0.0;  // cm, the deepest touch as animated and as drawn (tests)
	double LastAfter = 0.0;
	double LastMs = 0.0;

	virtual void EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms) override;
	virtual bool IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones) override;
	virtual void InitializeBoneReferences(const FBoneContainer& RequiredBones) override {}

	/** The solver's memory of last frame goes with the body it was for. */
	void Forget();

private:
	colony::unclip::Solver Solver;
	const BodyTubes::FBody* SolverFor = nullptr;
	std::vector<colony::unclip::Frame> Pose;
};
