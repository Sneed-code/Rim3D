#include "PawnLifeNode.h"

#include "Animation/AnimInstanceProxy.h"
#include "BoneContainer.h"

namespace
{
	// The mannequin's mesh space: it faces +Y, its right is -X, up is +Z.
	/** Turning about the sideways axis so that the top goes forward (degrees). */
	FQuat PawnLifeForward(float Degrees)
	{
		return FQuat(FVector::XAxisVector, FMath::DegreesToRadians(-Degrees));
	}

	/** So that the top goes to its right. */
	FQuat PawnLifeSide(float Degrees)
	{
		return FQuat(FVector::YAxisVector, FMath::DegreesToRadians(-Degrees));
	}

	/** Turning to its right about the upright. */
	FQuat PawnLifeTurn(float Degrees)
	{
		return FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(Degrees));
	}

	/** Turns a bone, and all that hangs on it, by `Delta` given in the mesh's space, about its own joint. */
	void PawnLifeApply(FCompactPose& Pose, FCompactPoseBoneIndex Bone, const FQuat& Delta)
	{
		if (Bone.GetInt() == INDEX_NONE || !Pose.IsValidIndex(Bone))
		{
			return;
		}
		FQuat Parent = FQuat::Identity;
		for (FCompactPoseBoneIndex Up = Pose.GetParentBoneIndex(Bone); Up.GetInt() != INDEX_NONE; Up = Pose.GetParentBoneIndex(Up))
		{
			Parent = Pose[Up].GetRotation() * Parent;
		}
		FTransform& Local = Pose[Bone];
		Local.SetRotation((Parent.Inverse() * Delta * Parent * Local.GetRotation()).GetNormalized());
	}

	// How the lean is shared up the back, and the look between the chest, the neck and the head.
	constexpr float PawnLifeSpineShare[3] = {0.4f, 0.35f, 0.25f};
	constexpr float PawnLifeChestLook = 0.15f;
	constexpr float PawnLifeNeckLook = 0.35f;
	constexpr float PawnLifeHeadLook = 0.5f;
	// How much of the body's lean the neck and head take back between them, so the eyes stay level.
	constexpr float PawnLifeLevel = 0.7f;
}

void FSimPawnLifeNode::Initialize_AnyThread(const FAnimationInitializeContext& Context)
{
	FAnimNode_Base::Initialize_AnyThread(Context);
	Source->Initialize_AnyThread(Context);
}

void FSimPawnLifeNode::CacheBones_AnyThread(const FAnimationCacheBonesContext& Context)
{
	Source->CacheBones_AnyThread(Context);
	const FBoneContainer& Bones = Context.AnimInstanceProxy->GetRequiredBones();
	const auto Find = [&Bones](const TCHAR* Name)
	{
		const int32 MeshBone = Bones.GetPoseBoneIndexForBoneName(FName(Name));
		return MeshBone == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshBone));
	};
	Spine[0] = Find(TEXT("spine_01"));
	Spine[1] = Find(TEXT("spine_02"));
	Spine[2] = Find(TEXT("spine_04"));
	Clavicle[0] = Find(TEXT("clavicle_l"));
	Clavicle[1] = Find(TEXT("clavicle_r"));
	Neck = Find(TEXT("neck_01"));
	Head = Find(TEXT("head"));
}

void FSimPawnLifeNode::Update_AnyThread(const FAnimationUpdateContext& Context)
{
	Source->Update_AnyThread(Context);
}

void FSimPawnLifeNode::Evaluate_AnyThread(FPoseContext& Output)
{
	Source->Evaluate_AnyThread(Output);
	if (!Life)
	{
		return;
	}
	const colony::BodyLifePose& Now = *Life;
	const float Most = FMath::Max3(FMath::Abs(Now.headYaw) + FMath::Abs(Now.headPitch), FMath::Abs(Now.lean) + FMath::Abs(Now.leanSide),
		FMath::Abs(Now.breath) + FMath::Abs(Now.shoulders) + FMath::Abs(Now.shiver));
	if (Most < 0.02f)
	{
		return;
	}
	const float Braced = FMath::Clamp(Now.braced, 0.0f, 1.0f);
	const float ChestLook = PawnLifeChestLook * (1.0f - Braced);
	// The back, from the bottom up: each bone carries those above it.
	for (int32 I = 0; I < 3; ++I)
	{
		// With somebody on it the back stays one piece and leans from its lowest joint.
		const float Share = FMath::Lerp(PawnLifeSpineShare[I], I == 0 ? 1.0f : 0.0f, Braced);
		FQuat Turn = PawnLifeForward(Now.lean * Share) * PawnLifeSide(Now.leanSide * Share);
		if (I == 2)
		{
			// The chest: opens as it breathes in, shivers, and gives a little of the look.
			Turn = PawnLifeTurn(Now.headYaw * ChestLook + Now.shiver) * PawnLifeForward(-Now.breath) * Turn;
		}
		PawnLifeApply(Output.Pose, Spine[I], Turn);
	}
	// Shoulders up: the left one lies along +X, the right one along -X.
	PawnLifeApply(Output.Pose, Clavicle[0], FQuat(FVector::YAxisVector, FMath::DegreesToRadians(-Now.shoulders)));
	PawnLifeApply(Output.Pose, Clavicle[1], FQuat(FVector::YAxisVector, FMath::DegreesToRadians(Now.shoulders)));
	// The neck and the head: level again under a lean (a duck keeps the head down), then the look.
	const float Level = -(Now.lean - Now.duck - Now.breath) * PawnLifeLevel;
	const float LevelSide = -Now.leanSide * PawnLifeLevel;
	const auto Look = [&Now, Level, LevelSide](float YawShare, float Share)
	{
		return PawnLifeTurn(Now.headYaw * YawShare) * PawnLifeForward(Level * Share - Now.headPitch * Share) * PawnLifeSide(LevelSide * Share);
	};
	PawnLifeApply(Output.Pose, Neck, Look(PawnLifeNeckLook + PawnLifeChestLook - ChestLook, 0.4f));
	PawnLifeApply(Output.Pose, Head, Look(PawnLifeHeadLook, 0.6f));
}
