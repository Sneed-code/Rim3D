#include "PawnCastNode.h"

#include "Animation/AnimNodeBase.h"
#include "BoneContainer.h"
#include "ReferenceSkeleton.h"

#include "BodyTubes.h"

#include <string>

bool FPawnCastNode::Setup(const FReferenceSkeleton& Skeleton)
{
	using colony::unclip::Frame;
	const int32 Count = Skeleton.GetNum();
	std::vector<std::string> Names;
	std::vector<Frame> Rest;
	TArray<FTransform> Whole;
	Parent.clear();
	RefLocal.clear();
	for (int32 I = 0; I < Count; ++I)
	{
		const int32 Above = Skeleton.GetParentIndex(I);
		const FTransform& Local = Skeleton.GetRefBonePose()[I];
		Whole.Add(Above == INDEX_NONE ? Local : Local * Whole[Above]);
		Names.emplace_back(TCHAR_TO_UTF8(*Skeleton.GetBoneName(I).ToString()));
		Rest.push_back(BodyTubes::FrameOf(Whole[I]));
		Parent.push_back(Above);
		RefLocal.push_back(BodyTubes::FrameOf(Local));
	}
	return Rig.build(Names, Parent, Rest);
}

bool FPawnCastNode::IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones)
{
	return Rig.ready() && (Pose.any() || Float.any() || KickShare > 0.001f) && static_cast<int32>(Parent.size()) == RequiredBones.GetReferenceSkeleton().GetNum();
}

void FPawnCastNode::EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms)
{
	using colony::unclip::Frame;
	const FBoneContainer& Container = Output.Pose.GetPose().GetBoneContainer();
	const int32 Count = static_cast<int32>(Parent.size());
	Bones.resize(Parent.size());
	for (int32 I = 0; I < Count; ++I)
	{
		const size_t At = static_cast<size_t>(I);
		const FCompactPoseBoneIndex Compact = Container.MakeCompactPoseIndex(FMeshPoseBoneIndex(I));
		if (Compact.IsValid())
		{
			Bones[At] = BodyTubes::FrameOf(Output.Pose.GetComponentSpaceTransform(Compact));
			continue;
		}
		const int32 Above = Parent[At];
		const Frame& Local = RefLocal[At];
		if (Above < 0)
		{
			Bones[At] = Local;
			continue;
		}
		const Frame& From = Bones[static_cast<size_t>(Above)];
		const auto Turned = [&From](const colony::arm::V3& P) { return colony::arm::sub(colony::unclip::toWorld(From, P), From.at); };
		Bones[At] = Frame{colony::unclip::toWorld(From, Local.at), Turned(Local.x), Turned(Local.y), Turned(Local.z)};
	}
	const std::vector<Frame> Was = Bones;
	const colony::arm::V3 Ahead = BodyTubes::V(Forward);
	const colony::arm::V3 Aside = BodyTubes::V(Right);
	const colony::arm::V3 Above = BodyTubes::V(Up);
	if (Float.any())
	{
		Rig.hang(Float, Ahead, Aside, Above, Bones);
	}
	if (KickShare > 0.001f)
	{
		Rig.kick(0, static_cast<double>(KickHigh), static_cast<double>(KickShare), Ahead, Aside, Above, Bones);
	}
	if (Pose.any())
	{
		Rig.apply(Pose, Ahead, Aside, Above, Bones);
	}
	for (int32 I = 0; I < Count; ++I)
	{
		const FCompactPoseBoneIndex Compact = Container.MakeCompactPoseIndex(FMeshPoseBoneIndex(I));
		if (!Compact.IsValid())
		{
			continue;
		}
		const Frame& A = Was[static_cast<size_t>(I)];
		const Frame& B = Bones[static_cast<size_t>(I)];
		const FQuat From = FMatrix(BodyTubes::F(A.x), BodyTubes::F(A.y), BodyTubes::F(A.z), FVector::ZeroVector).ToQuat();
		const FQuat To = FMatrix(BodyTubes::F(B.x), BodyTubes::F(B.y), BodyTubes::F(B.z), FVector::ZeroVector).ToQuat();
		const FVector By = BodyTubes::F(B.at) - BodyTubes::F(A.at);
		if (By.SizeSquared() < 1.0e-8 && From.AngularDistance(To) < 1.0e-4)
		{
			continue;
		}
		FTransform T = Output.Pose.GetComponentSpaceTransform(Compact);
		T.SetLocation(T.GetLocation() + By);
		T.SetRotation((To * From.Inverse() * T.GetRotation()).GetNormalized());
		OutBoneTransforms.Add(FBoneTransform(Compact, T));
	}
	OutBoneTransforms.Sort(FCompareBoneTransformIndex());
}
