// The flight pose on a pawn's bones and on its wings (docs/design/flight.md).
#include "PawnFlightNode.h"

#include "Animation/AnimNodeBase.h"
#include "AnimationRuntime.h"
#include "BoneContainer.h"
#include "BonePose.h"

namespace
{
	/** The pose's frame (x to the body's left, y behind it, z up, metres) to a mesh's component space (cm, facing +y). */
	FQuat PawnFlightTurn(const colony::PoseTurn& T)
	{
		return FQuat(-T.x, T.y, -T.z, T.w).GetNormalized();
	}

	FVector PawnFlightAt(const colony::PoseVec& V)
	{
		return FVector(V.x, -V.y, V.z) * 100.0;
	}

	/** The same for the right wing, which is given as a left one. */
	FQuat PawnFlightMirrored(const FQuat& T)
	{
		return FQuat(T.X, -T.Y, -T.Z, T.W);
	}
}

void FPawnFlightNode::Setup(const FReferenceSkeleton& Ref)
{
	bRest = true;
	for (int32 I = 0; I < colony::kPoseBones; ++I)
	{
		Bones[I].BoneName = FName(colony::poseBoneName(I));
		const int32 Bone = Ref.FindBoneIndex(Bones[I].BoneName);
		if (Bone == INDEX_NONE)
		{
			bRest = false;
			return;
		}
		const FTransform Rest = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, Bone);
		RestTurn[I] = Rest.GetRotation();
		RestAt[I] = Rest.GetLocation();
	}
	const double RigHips = 100.0 * static_cast<double>(colony::FlightPoser::jointAtRest(0).z);
	Size = RigHips > 1.0 ? RestAt[0].Z / RigHips : 1.0;
}

void FPawnFlightNode::InitializeBoneReferences(const FBoneContainer& RequiredBones)
{
	for (FBoneReference& Bone : Bones)
	{
		Bone.Initialize(RequiredBones);
	}
}

bool FPawnFlightNode::IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones)
{
	return bRest && Bones[0].IsValidToEvaluate(RequiredBones);
}

void FPawnFlightNode::EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms)
{
	const FBoneContainer& Container = Output.Pose.GetPose().GetBoneContainer();
	FQuat Turn[colony::kPoseBones];
	FVector At[colony::kPoseBones];
	for (int32 I = 0; I < colony::kPoseBones; ++I)
	{
		const int32 Parent = colony::poseBoneParent(I);
		Turn[I] = PawnFlightTurn(Pose.bone[static_cast<size_t>(I)]);
		At[I] = Parent < 0 ? PawnFlightAt(Pose.hips) * Size : At[Parent] + Turn[Parent].RotateVector(RestAt[I] - RestAt[Parent]);
		if (!Bones[I].IsValidToEvaluate(Container))
		{
			continue;  // a far level of detail without it
		}
		const FCompactPoseBoneIndex Index = Bones[I].GetCompactPoseIndex(Container);
		FTransform Bone = Output.Pose.GetComponentSpaceTransform(Index);
		Bone.SetRotation((Turn[I] * RestTurn[I]).GetNormalized());
		Bone.SetLocation(At[I]);
		OutBoneTransforms.Add(FBoneTransform(Index, Bone));
	}
	OutBoneTransforms.Sort(FCompareBoneTransformIndex());
}

void FHarpyWingAnimProxy::PreUpdate(UAnimInstance* Instance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(Instance, DeltaSeconds);
	if (const UHarpyWingAnimInstance* Owner = Cast<UHarpyWingAnimInstance>(Instance))
	{
		Wings[0] = Owner->Wings[0];
		Wings[1] = Owner->Wings[1];
		bLost[0] = Owner->bLost[0];
		bLost[1] = Owner->bLost[1];
		Kind = Owner->Kind;
	}
}

bool FHarpyWingAnimProxy::Evaluate(FPoseContext& Output)
{
	Output.ResetToRefPose();
	const FBoneContainer& Container = Output.Pose.GetBoneContainer();
	const colony::WingPose& Rest = colony::FlightPoser::wingAtRest(Kind);
	FCSPose<FCompactPose> Posed;
	Posed.InitPose(Output.Pose);
	TArray<FBoneTransform> Moved;
	Moved.Reserve(2 * colony::kWingBones);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		FVector Shoulder = FVector::ZeroVector;
		for (int32 I = 0; I < colony::kWingBones; ++I)
		{
			const FName Name(*FString::Printf(TEXT("%s%s"), UTF8_TO_TCHAR(colony::wingBoneName(I)), Side == 0 ? TEXT("_l") : TEXT("_r")));
			const int32 MeshBone = Container.GetPoseBoneIndexForBoneName(Name);
			if (MeshBone == INDEX_NONE)
			{
				continue;
			}
			const FCompactPoseBoneIndex Index = Container.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshBone));
			if (!Index.IsValid())
			{
				continue;
			}
			// How far it is from where it was built, spread flat; so the bone's own axes don't matter.
			const auto Slot = static_cast<size_t>(I);
			FQuat Turn = PawnFlightTurn(Wings[Side].turn[Slot] * Rest.turn[Slot].back());
			FVector Move = PawnFlightAt(Wings[Side].at[Slot]) - PawnFlightAt(Rest.at[Slot]);
			if (Side == 1)
			{
				Turn = PawnFlightMirrored(Turn);
				Move.X = -Move.X;
			}
			FTransform Bone = Posed.GetComponentSpaceTransform(Index);
			Bone.SetRotation((Turn * Bone.GetRotation()).GetNormalized());
			Bone.AddToTranslation(Move);
			if (const float Drawn = Wings[Side].drawn[Slot], Thin = Wings[Side].thin[Slot]; Drawn > 0.001f || Thin > 0.001f)
			{
				// Feathers slid in under each other and an arm drawn in (colony::FlightPoser::packWing): shorter along the bone, whichever
				// of its axes that is, and thinner across it.
				FVector Along = Posed.GetComponentSpaceTransform(Index).GetRotation().UnrotateVector(PawnFlightAt(Rest.turn[Slot].turn(colony::PoseVec{0.0f, 1.0f, 0.0f}))).GetAbs();
				const int32 Axis = Along.X > Along.Y && Along.X > Along.Z ? 0 : Along.Y > Along.Z ? 1 : 2;
				FVector Size(static_cast<double>(FMath::Clamp(1.0f - Thin, 0.05f, 1.2f)));
				Size[Axis] = FMath::Clamp(1.0f - Drawn, 0.05f, 1.2f);
				Bone.SetScale3D(Size);
			}
			if (bLost[Side])
			{
				// All of it into the joint: bone 0 is the shoulder's, and comes first.
				Shoulder = I == 0 ? Bone.GetLocation() : Shoulder;
				Bone.SetLocation(Shoulder);
				Bone.SetScale3D(FVector(0.0005));
			}
			Moved.Add(FBoneTransform(Index, Bone));
		}
	}
	if (!Moved.IsEmpty())
	{
		Moved.Sort(FCompareBoneTransformIndex());
		Posed.SafeSetCSBoneTransforms(Moved);
	}
	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(Posed), Output.Pose);
	return true;
}

FAnimInstanceProxy* UHarpyWingAnimInstance::CreateAnimInstanceProxy()
{
	return new FHarpyWingAnimProxy(this);
}

void UHarpyWingAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy)
{
	delete static_cast<FHarpyWingAnimProxy*>(Proxy);
}
