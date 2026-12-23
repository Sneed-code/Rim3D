#include "LegPlant.h"

#include "Components/PoseableMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "ReferenceSkeleton.h"

#include <vector>

DEFINE_LOG_CATEGORY_STATIC(LogSimLegPlant, Log, All);

namespace
{
	// The solver's axes are right-handed (x ahead, y to the left, z up) and Unreal's are left-handed: y changes sign.
	colony::LegVec LegPlantToSolver(const FVector& V)
	{
		return colony::LegVec{static_cast<float>(V.X), static_cast<float>(-V.Y), static_cast<float>(V.Z)};
	}

	FVector LegPlantFromSolver(const colony::LegVec& V)
	{
		return FVector(V.x, -V.y, V.z);
	}

	colony::LegFrame LegPlantFrame(const FTransform& Actor, const FVector& Origin)
	{
		colony::LegFrame Frame;
		Frame.at = LegPlantToSolver(Actor.GetLocation() - Origin);
		const FVector Forward = Actor.GetRotation().GetForwardVector().GetSafeNormal2D();
		Frame.forward = LegPlantToSolver(Forward);
		Frame.left = LegPlantToSolver(FVector::CrossProduct(Forward, FVector::UpVector));  // Unreal: ahead x up is left
		Frame.up = colony::LegVec{0.0f, 0.0f, 1.0f};
		return Frame;
	}
}

bool FSimLegPlant::InitFound(const USkeletalMesh& Mesh, const FTransform& Relative)
{
	Legs.Reset();
	Gait = colony::LegGait();
	bFollows = true;
	DrawnScale = Relative.GetScale3D().GetAbsMax();
	const FReferenceSkeleton& Ref = Mesh.GetRefSkeleton();
	const TArray<FTransform>& Local = Ref.GetRefBonePose();
	TArray<FTransform> Rest;
	Rest.SetNum(Local.Num());
	std::vector<colony::LegBone> Bones;
	for (int32 Bone = 0; Bone < Local.Num(); ++Bone)
	{
		const int32 Parent = Ref.GetParentIndex(Bone);
		Rest[Bone] = Parent == INDEX_NONE ? Local[Bone] * Relative : Local[Bone] * Rest[Parent];
		Bones.push_back(colony::LegBone{Parent, LegPlantToSolver(Rest[Bone].GetLocation())});
	}
	std::vector<colony::LegChain> Chains;
	for (const colony::LegFound& Found : colony::findLegs(Bones))
	{
		FLeg Leg;
		colony::LegChain Chain;
		for (const int Bone : Found.bones)
		{
			Leg.Bones.Add(Ref.GetBoneName(Bone));
			Chain.rest.push_back(Bones[static_cast<size_t>(Bone)].at);
		}
		Leg.Tip = Rest[Found.bones.back()].InverseTransformPosition(LegPlantFromSolver(Found.tip));
		Chain.rest.push_back(Found.tip);
		Chain.leftSide = Found.leftSide;
		Chain.pair = Found.pair;
		if (Chain.rest.size() < 3)
		{
			Legs.Reset();
			return false;
		}
		Chains.push_back(MoveTemp(Chain));
		Legs.Add(MoveTemp(Leg));
	}
	Gait.init(MoveTemp(Chains), colony::LegGaitRules{});
	UE_LOG(LogSimLegPlant, Log, TEXT("%s: %d legs found"), *Mesh.GetName(), Legs.Num());
	return Gait.ready() && Gait.count() == static_cast<size_t>(Legs.Num());
}

bool FSimLegPlant::Init(const TArray<FSimLegChain>& InLegs, const USkeletalMesh& Mesh, const FTransform& Relative)
{
	Legs.Reset();
	bFollows = false;
	DrawnScale = Relative.GetScale3D().GetAbsMax();
	const FReferenceSkeleton& Ref = Mesh.GetRefSkeleton();
	const TArray<FTransform>& Local = Ref.GetRefBonePose();
	TArray<FTransform> Rest;  // in the actor's space
	Rest.SetNum(Local.Num());
	for (int32 Bone = 0; Bone < Local.Num(); ++Bone)
	{
		const int32 Parent = Ref.GetParentIndex(Bone);
		Rest[Bone] = Parent == INDEX_NONE ? Local[Bone] * Relative : Local[Bone] * Rest[Parent];
	}
	std::vector<colony::LegChain> Chains;
	int32 PairsLeft = 0;
	int32 PairsRight = 0;
	for (const FSimLegChain& In : InLegs)
	{
		FLeg Leg;
		colony::LegChain Chain;
		FTransform Last;
		FVector Hip = FVector::ZeroVector;
		for (const FName& Name : In.Bones)
		{
			const int32 Index = Ref.FindBoneIndex(Name);
			if (Index == INDEX_NONE)
			{
				UE_LOG(LogSimLegPlant, Warning, TEXT("%s has no bone %s for its legs (assets/animal_art.json): its feet aren't planted"), *Mesh.GetName(), *Name.ToString());
				Legs.Reset();
				Gait = colony::LegGait();
				return false;
			}
			Last = Rest[Index];
			if (Leg.Bones.IsEmpty())
			{
				Hip = Last.GetLocation();
			}
			Leg.Bones.Add(Name);
			Chain.rest.push_back(LegPlantToSolver(Last.GetLocation()));
		}
		const FVector Out = (Last.GetLocation() - Hip).GetSafeNormal2D();
		const FVector Tip = Last.GetLocation() + (Out * In.Tip.X + FVector::UpVector * In.Tip.Y) * 100.0 * DrawnScale;
		Leg.Tip = Last.InverseTransformPosition(Tip);
		Chain.rest.push_back(LegPlantToSolver(Tip));
		Chain.leftSide = Chain.rest.back().y > 0.0f;
		Chain.pair = Chain.leftSide ? PairsLeft++ : PairsRight++;
		Chains.push_back(MoveTemp(Chain));
		Legs.Add(MoveTemp(Leg));
	}
	Gait.init(MoveTemp(Chains), colony::LegGaitRules{});
	return Gait.ready() && Gait.count() == static_cast<size_t>(Legs.Num());
}

void FSimLegPlant::Apply(UPoseableMeshComponent& Posed, const FTransform& Actor, const FTransform& Lean, TFunctionRef<double(double, double)> Ground, bool bHold, bool bTeleported, float GameDelta, bool bCareful)
{
	Gait.setCareful(bCareful);
	// The solver works in floats, in the world's cm: from the world's origin that is fine to a few hundredths of a mm per km.
	const FVector Origin = FVector::ZeroVector;
	const colony::LegGait::Ground Height = [&Ground](colony::LegVec Near, colony::LegVec& Out)
	{
		Out = Near;
		Out.z = static_cast<float>(Ground(static_cast<double>(Near.x), static_cast<double>(-Near.y)));
		return true;
	};
	const colony::LegFrame Body = LegPlantFrame(Actor, Origin);
	if (bTeleported)
	{
		Gait.reset(Body, Height);
	}
	else if (!bFollows)
	{
		Gait.step(FMath::Min(GameDelta, 0.25f), Body, Height, bHold);
	}
	if (bFollows)
	{
		// Where the clip has the feet now, in the body's own space.
		const FTransform Even = Posed.GetRelativeTransform() * Actor;
		std::vector<colony::LegVec> ClipFeet;
		for (const FLeg& Leg : Legs)
		{
			const FTransform Foot = Posed.GetBoneTransformByName(Leg.Bones.Last(), EBoneSpaces::ComponentSpace);
			ClipFeet.push_back(Body.toBody(LegPlantToSolver(Even.TransformPosition(Foot.TransformPosition(Leg.Tip)) - Origin)));
		}
		Gait.follow(FMath::Min(GameDelta, 0.25f), Body, Height, ClipFeet);
	}
	const colony::LegFrame& Drawn = Gait.frame();
	const FVector Forward = LegPlantFromSolver(Drawn.forward);
	const FVector Up = LegPlantFromSolver(Drawn.up);
	const FTransform DrawnActor(FRotationMatrix::MakeFromXZ(Forward, Up).ToQuat(), LegPlantFromSolver(Drawn.at) + Origin);
	Posed.SetWorldTransform(Posed.GetRelativeTransform() * Lean * DrawnActor);

	const FTransform Component = Posed.GetComponentTransform();
	WorstMissCm = 0.0f;
	std::vector<colony::LegVec> Joints;
	TArray<FTransform> Bones;
	for (int32 L = 0; L < Legs.Num(); ++L)
	{
		const FLeg& Leg = Legs[L];
		StepsTaken += Gait.foot(static_cast<size_t>(L)).landed ? 1 : 0;
		Joints.clear();
		Bones.Reset();
		for (const FName& Name : Leg.Bones)
		{
			Bones.Add(Posed.GetBoneTransformByName(Name, EBoneSpaces::ComponentSpace));
			Joints.push_back(LegPlantToSolver(Component.TransformPosition(Bones.Last().GetLocation()) - Origin));
		}
		Joints.push_back(LegPlantToSolver(Component.TransformPosition(Bones.Last().TransformPosition(Leg.Tip)) - Origin));
		const std::vector<colony::LegVec> Had = Joints;
		Gait.bend(static_cast<size_t>(L), Joints, bCareful ? &Height : nullptr);
		if (bHold)
		{
			// A leg the strike lifts well off the ground is the clip's own while it is up (the front pair of a spider): its
			// foot isn't pulled back down.
			const FVector Tip = LegPlantFromSolver(Had.back());
			const double Lift = (Tip.Z - Ground(Tip.X, Tip.Y)) / FMath::Max(DrawnScale, 0.01);
			const float Free = static_cast<float>(FMath::SmoothStep(8.0, 22.0, Lift));
			if (Free > 0.0f)
			{
				const std::vector<colony::LegVec> Bent = Joints;
				for (size_t I = 0; I + 1 < Joints.size(); ++I)
				{
					const FVector Down = LegPlantFromSolver(Bent[I + 1] - Bent[I]);
					const FVector Clip = LegPlantFromSolver(Had[I + 1] - Had[I]);
					const FVector Way = FMath::Lerp(Down, Clip, static_cast<double>(Free)).GetSafeNormal() * Clip.Size();
					Joints[I + 1] = LegPlantToSolver(LegPlantFromSolver(Joints[I]) + Way);
				}
			}
		}
		for (int32 J = 0; J < Bones.Num(); ++J)
		{
			const size_t I = static_cast<size_t>(J);
			const FVector From = Component.InverseTransformVector(LegPlantFromSolver(Had[I + 1] - Had[I]));
			const FVector To = Component.InverseTransformVector(LegPlantFromSolver(Joints[I + 1] - Joints[I]));
			FTransform& Bone = Bones[J];
			Bone.SetRotation(FQuat::FindBetweenVectors(From, To) * Bone.GetRotation());
			Bone.SetLocation(Component.InverseTransformPosition(LegPlantFromSolver(Joints[I]) + Origin));
			Posed.SetBoneTransformByName(Leg.Bones[J], Bone, EBoneSpaces::ComponentSpace);  // hip first: the rest hangs from it
		}
		if (!bHold && Gait.foot(static_cast<size_t>(L)).swing < 0.0f)
		{
			WorstMissCm = FMath::Max(WorstMissCm, static_cast<float>(FVector::Dist(LegPlantFromSolver(Joints.back()), LegPlantFromSolver(Gait.foot(static_cast<size_t>(L)).at))));
		}
	}
}
