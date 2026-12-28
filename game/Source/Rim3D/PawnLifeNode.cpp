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
	// Licking a hand (tools/kin/tongue_film.py draws the same without Unreal: change both). The place before the lips, from
	// the head's bone (cm, forward and up); how far along to the knuckles and out of its back the hand is licked.
	constexpr double PawnLifeLipsAhead = 15.5;
	constexpr double PawnLifeLipsUp = -4.7;
	constexpr double PawnLifeBackShare = 0.75;
	constexpr double PawnLifeBackOut = 2.2;

	FTransform PawnLifeInMesh(const FCompactPose& Pose, FCompactPoseBoneIndex Bone)
	{
		FTransform At = Pose[Bone];
		for (FCompactPoseBoneIndex Up = Pose.GetParentBoneIndex(Bone); Up.GetInt() != INDEX_NONE; Up = Pose.GetParentBoneIndex(Up))
		{
			At = At * Pose[Up];
		}
		return At;
	}

	FTransform PawnLifeRefInMesh(const FReferenceSkeleton& Ref, int32 Bone)
	{
		FTransform At = FTransform::Identity;
		for (; Bone != INDEX_NONE; Bone = Ref.GetParentIndex(Bone))
		{
			At = At * Ref.GetRefBonePose()[Bone];
		}
		return At;
	}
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
	UpperArm = Find(TEXT("upperarm_l"));
	LowerArm = Find(TEXT("lowerarm_l"));
	Hand = Find(TEXT("hand_l"));
	const FReferenceSkeleton& Ref = Bones.GetReferenceSkeleton();
	const int32 HeadBone = Ref.FindBoneIndex(TEXT("head"));
	const int32 HandBone = Ref.FindBoneIndex(TEXT("hand_l"));
	const int32 Middle = Ref.FindBoneIndex(TEXT("middle_01_l"));
	const int32 Index = Ref.FindBoneIndex(TEXT("index_01_l"));
	const int32 Pinky = Ref.FindBoneIndex(TEXT("pinky_01_l"));
	if (HeadBone == INDEX_NONE || HandBone == INDEX_NONE || Middle == INDEX_NONE || Index == INDEX_NONE || Pinky == INDEX_NONE)
	{
		Hand = FCompactPoseBoneIndex(INDEX_NONE);
		return;
	}
	const FTransform HeadAt = PawnLifeRefInMesh(Ref, HeadBone);
	LipsAt = HeadAt.InverseTransformPosition(HeadAt.GetLocation() + FVector(0.0, PawnLifeLipsAhead, PawnLifeLipsUp));
	const FTransform HandAt = PawnLifeRefInMesh(Ref, HandBone);
	const FVector Along = PawnLifeRefInMesh(Ref, Middle).GetLocation() - HandAt.GetLocation();
	FVector Out = FVector::CrossProduct(Along, PawnLifeRefInMesh(Ref, Pinky).GetLocation() - PawnLifeRefInMesh(Ref, Index).GetLocation()).GetSafeNormal();
	Out *= Out.Z < 0.0 ? -1.0 : 1.0;  // the palm looks down in the reference pose
	BackAt = HandAt.InverseTransformPosition(HandAt.GetLocation() + Along * PawnLifeBackShare + Out * PawnLifeBackOut);
	FingersWay = HandAt.InverseTransformVectorNoScale(Along.GetSafeNormal());
	BackWay = HandAt.InverseTransformVectorNoScale(Out);
}

void FSimPawnLifeNode::RaiseHand(FCompactPose& Pose, float Share) const
{
	for (const FCompactPoseBoneIndex Bone : {Head, UpperArm, LowerArm, Hand})
	{
		if (Bone.GetInt() == INDEX_NONE || !Pose.IsValidIndex(Bone))
		{
			return;
		}
	}
	const FTransform HeadNow = PawnLifeInMesh(Pose, Head);
	const FTransform HandNow = PawnLifeInMesh(Pose, Hand);
	const FVector Shoulder = PawnLifeInMesh(Pose, UpperArm).GetLocation();
	const FVector Elbow = PawnLifeInMesh(Pose, LowerArm).GetLocation();
	const FVector Wrist = HandNow.GetLocation();
	const FVector Lips = HeadNow.TransformPosition(LipsAt);
	// The hand under the mouth like a cat's paw: fingers to the other side and ahead, its back up and to the face.
	const FQuat Held = FRotationMatrix::MakeFromXZ(FingersWay, BackWay).ToQuat();
	const FVector Face = HeadNow.TransformVectorNoScale(LipsAt.GetSafeNormal());
	const FVector Ahead = FVector(Face.X, Face.Y, 0.0).GetSafeNormal();
	const FVector ItsLeft = FVector::CrossProduct(Ahead, FVector::UpVector);  // the mesh faces +Y, its left is +X
	const FQuat Want = FRotationMatrix::MakeFromXZ(-0.80 * ItsLeft + 0.42 * Ahead + 0.20 * FVector::UpVector, FVector::UpVector - 0.55 * Ahead).ToQuat() * Held.Inverse();
	const FQuat Turned = FQuat::Slerp(HandNow.GetRotation(), Want, Share).GetNormalized();
	const FVector Goal = Lips - Want.RotateVector(BackAt);
	// Out round the chest on its way up.
	const double Round = FMath::Sin(Share * UE_DOUBLE_PI);
	FVector To = FMath::Lerp(Wrist, Goal, static_cast<double>(Share)) + (6.0 * ItsLeft + 9.0 * Ahead) * Round;
	// Two bones to it, the elbow down and out.
	const double Upper = (Elbow - Shoulder).Size();
	const double Fore = (Wrist - Elbow).Size();
	const double Far = FMath::Clamp((To - Shoulder).Size(), FMath::Abs(Upper - Fore) + 1.0, (Upper + Fore) * 0.995);
	const FVector Line = (To - Shoulder).GetSafeNormal();
	To = Shoulder + Line * Far;
	const FVector Aside = FMath::Lerp((Elbow - Shoulder).GetSafeNormal(), (0.55 * ItsLeft - FVector::UpVector).GetSafeNormal(), static_cast<double>(Share));
	const FVector Pole = (Aside - Line * FVector::DotProduct(Aside, Line)).GetSafeNormal();
	const double Along = (Upper * Upper + Far * Far - Fore * Fore) / (2.0 * Far);
	const FVector Bend = Shoulder + Line * Along + Pole * FMath::Sqrt(FMath::Max(0.0, Upper * Upper - Along * Along));
	PawnLifeApply(Pose, UpperArm, FQuat::FindBetweenVectors(Elbow - Shoulder, Bend - Shoulder));
	const FVector ElbowNow = PawnLifeInMesh(Pose, LowerArm).GetLocation();
	PawnLifeApply(Pose, LowerArm, FQuat::FindBetweenVectors(PawnLifeInMesh(Pose, Hand).GetLocation() - ElbowNow, To - ElbowNow));
	// The hand's turn, over half of what goes round the forearm taken by the forearm itself.
	const FVector Axis = (To - ElbowNow).GetSafeNormal();
	FQuat Swing;
	FQuat Twist;
	(Turned * PawnLifeInMesh(Pose, Hand).GetRotation().Inverse()).ToSwingTwist(Axis, Swing, Twist);
	PawnLifeApply(Pose, LowerArm, FQuat::Slerp(FQuat::Identity, Twist, 0.6f));
	PawnLifeApply(Pose, Hand, Turned * PawnLifeInMesh(Pose, Hand).GetRotation().Inverse());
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
		FMath::Max(FMath::Abs(Now.breath) + FMath::Abs(Now.shoulders) + FMath::Abs(Now.shiver), Now.groom * 10.0f));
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
	if (Now.groom > 0.001f)
	{
		RaiseHand(Output.Pose, Now.groom);
	}
}
