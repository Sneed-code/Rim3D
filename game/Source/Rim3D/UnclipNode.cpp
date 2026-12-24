#include "UnclipNode.h"

#include "Animation/AnimNodeBase.h"
#include "BoneContainer.h"
#include "HAL/PlatformTime.h"

void FUnclipNode::Forget()
{
	Solver.reset();
	SolverFor = nullptr;
	LastBefore = LastAfter = 0.0;
}

bool FUnclipNode::IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones)
{
	return Input.Body && Input.Body->bPerson && static_cast<int32>(Input.Body->Parent.size()) == RequiredBones.GetReferenceSkeleton().GetNum();
}

void FUnclipNode::EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms)
{
	using namespace colony::unclip;
	const double Began = FPlatformTime::Seconds();
	const BodyTubes::FBody& Body = *Input.Body;
	const FBoneContainer& Bones = Output.Pose.GetPose().GetBoneContainer();
	if (SolverFor != Input.Body)
	{
		Solver.reset();
		SolverFor = Input.Body;
	}
	const int32 Count = static_cast<int32>(Body.Parent.size());
	Pose.resize(Body.Parent.size());
	for (int32 I = 0; I < Count; ++I)
	{
		const FCompactPoseBoneIndex Compact = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(I));
		Frame& Now = Pose[static_cast<size_t>(I)];
		if (Compact.IsValid())
		{
			Now = BodyTubes::FrameOf(Output.Pose.GetComponentSpaceTransform(Compact));
			continue;
		}
		// A bone this level of detail leaves out: where it rests on the one above.
		const int32 Above = Body.Parent[static_cast<size_t>(I)];
		const Frame& Local = Body.RefLocal[static_cast<size_t>(I)];
		if (Above < 0)
		{
			Now = Local;
			continue;
		}
		const Frame& From = Pose[static_cast<size_t>(Above)];
		const auto Turned = [&From](const colony::arm::V3& P) { return colony::arm::sub(toWorld(From, P), From.at); };
		Now = Frame{toWorld(From, Local.at), Turned(Local.x), Turned(Local.y), Turned(Local.z)};
	}
	const std::vector<Frame> Was = Pose;
	std::vector<Other> Others;
	Others.reserve(Input.Others.size());
	for (const FUnclipInput::FOther& One : Input.Others)
	{
		Others.push_back(Other{One.Tubes.data(), static_cast<int>(One.Tubes.size()), One.Share, One.Trunk.empty() ? nullptr : One.Trunk.data()});
	}
	Tuning Tune;
	Tune.unit = Unit;
	Tune.up = BodyTubes::V(Up);
	Tune.fixed = Input.Fixed;
	Floor Ground;
	if (Input.bStruggle)
	{
		struggle(Tune);
		Ground = Floor{BodyTubes::V(Input.Ground), Tune.up};
	}
	Tune.shift = Input.bMayShift ? Tune.shift : 0.0;
	const Report Done = Solver.step(Body.Rig, Body.Parent, Pose, Others, Ground, FMath::Max(Seconds, 0.0f), Tune);
	LastBefore = Done.before;
	LastAfter = Done.after;
	for (int32 I = 0; I < Count && (Done.moved > 0.0 || colony::arm::dot(Done.shift, Done.shift) > 0.0); ++I)
	{
		const FCompactPoseBoneIndex Compact = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(I));
		if (!Compact.IsValid())
		{
			continue;
		}
		const Frame& A = Was[static_cast<size_t>(I)];
		const Frame& B = Pose[static_cast<size_t>(I)];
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
	LastMs = (FPlatformTime::Seconds() - Began) * 1000.0;
}
