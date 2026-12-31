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
	Arms.Reset();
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

bool FSimLegPlant::Init(const TArray<FSimLegChain>& InLegs, const TArray<FSimLegChain>& InArms, const USkeletalMesh& Mesh, const FTransform& Relative, const FSimLegCarry& InCarry)
{
	Legs.Reset();
	bFollows = false;
	Look = InCarry;
	ActorInMesh = Relative.GetRotation().Inverse();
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
	// Finds a limb's bones and its tip; `Joints` from its root to the tip at rest.
	const auto Resolve = [&](const FSimLegChain& In, FLeg& Out, std::vector<colony::LegVec>& Joints)
	{
		FTransform Last;
		FVector Hip = FVector::ZeroVector;
		for (const FName& Name : In.Bones)
		{
			const int32 Index = Ref.FindBoneIndex(Name);
			if (Index == INDEX_NONE)
			{
				UE_LOG(LogSimLegPlant, Warning, TEXT("%s has no bone %s for its limbs (assets/animal_art.json): it isn't moved by rule"), *Mesh.GetName(), *Name.ToString());
				return false;
			}
			Last = Rest[Index];
			if (Out.Bones.IsEmpty())
			{
				Hip = Last.GetLocation();
			}
			Out.Bones.Add(Name);
			Joints.push_back(LegPlantToSolver(Last.GetLocation()));
		}
		const FVector Outward = (Last.GetLocation() - Hip).GetSafeNormal2D();
		const FVector Way = In.bTipBody ? FVector(In.TipBody.X, -In.TipBody.Y, In.TipBody.Z) : Outward * In.Tip.X + FVector::UpVector * In.Tip.Y;
		const FVector Tip = Last.GetLocation() + Way * 100.0 * DrawnScale;
		Out.OnGround = Last;
		Out.OnGround.AddToTranslation(-Tip);
		for (const TPair<FName, FName>& Finger : In.Fingers)
		{
			const int32 Near = Ref.FindBoneIndex(Finger.Key);
			const int32 Far = Ref.FindBoneIndex(Finger.Value);
			if (Near != INDEX_NONE && Far != INDEX_NONE)
			{
				FLeg::FFinger One;
				One.Near = Finger.Key;
				One.Far = Finger.Value;
				One.Axis = FVector::CrossProduct(Rest[Far].GetLocation() - Rest[Near].GetLocation(), FVector::UpVector).GetSafeNormal();
				Out.Fingers.Add(One);
			}
		}
		Out.Tip = Last.InverseTransformPosition(Tip);
		Joints.push_back(LegPlantToSolver(Tip));
		return Out.Bones.Num() > 0;
	};
	std::vector<colony::LegChain> Chains;
	int32 PairsLeft = 0;
	int32 PairsRight = 0;
	for (const FSimLegChain& In : InLegs)
	{
		FLeg Leg;
		colony::LegChain Chain;
		if (!Resolve(In, Leg, Chain.rest))
		{
			Legs.Reset();
			Gait = colony::LegGait();
			return false;
		}
		Chain.leftSide = Chain.rest.back().y > 0.0f;
		Chain.pair = Chain.leftSide ? PairsLeft++ : PairsRight++;
		Leg.bFront = Chain.pair == 0;
		Chains.push_back(MoveTemp(Chain));
		Legs.Add(MoveTemp(Leg));
	}
	Arms.Reset();
	for (const FSimLegChain& In : InArms)
	{
		FLeg Arm;
		std::vector<colony::LegVec> Unused;
		if (Resolve(In, Arm, Unused))
		{
			Arms.Add(MoveTemp(Arm));
		}
	}
	colony::LegGaitRules Rules;
	for (const TPair<FName, float>& Rule : Look.Gait)
	{
		if (!colony::setLegRule(Rules, TCHAR_TO_UTF8(*Rule.Key.ToString()), Rule.Value))
		{
			UE_LOG(LogSimLegPlant, Warning, TEXT("%s: there is no gait rule %s (assets/animal_art.json)"), *Mesh.GetName(), *Rule.Key.ToString());
		}
	}
	// Recorded steps are kept as they are, laid on the ground: no hand is placed, no back bowed by rule over them.
	bFollows = Look.bOwnSteps;
	bHands = Rules.flatFoot && !bFollows;
	RootBone = NAME_None;
	const auto Turning = [&](const TArray<TPair<FName, float>>& In, TArray<FTurnBone>& Out)
	{
		Out.Reset();
		for (const TPair<FName, float>& One : In)
		{
			const int32 Index = Ref.FindBoneIndex(One.Key);
			const int32 Parent = Index == INDEX_NONE ? INDEX_NONE : Ref.GetParentIndex(Index);
			if (Parent == INDEX_NONE)
			{
				UE_LOG(LogSimLegPlant, Warning, TEXT("%s has no bone %s to carry itself with (assets/animal_art.json)"), *Mesh.GetName(), *One.Key.ToString());
				continue;
			}
			FTurnBone Bone;
			Bone.Bone = One.Key;
			Bone.Parent = Ref.GetBoneName(Parent);
			Bone.ParentRest = (ActorInMesh * Rest[Parent].GetRotation()).Inverse();
			Bone.Share = One.Value;
			Out.Add(Bone);
		}
	};
	Turning(Look.Bow, BowBones);
	Turning(Look.Throw, ThrowBones);
	// The body itself is the first bone a leg hangs from that isn't at the ground: how high it is at rest.
	if (Legs.Num() > 0)
	{
		int32 Index = Ref.FindBoneIndex(Legs[0].Bones[0]);
		while (Index != INDEX_NONE && Ref.GetParentIndex(Index) != INDEX_NONE && Rest[Ref.GetParentIndex(Index)].GetLocation().Z > 10.0 * DrawnScale)
		{
			Index = Ref.GetParentIndex(Index);
		}
		RootBone = Index == INDEX_NONE ? NAME_None : Ref.GetBoneName(Index);
		RootRestCm = Index == INDEX_NONE ? 0.0 : Rest[Index].GetLocation().Z;
	}
	Gait.init(MoveTemp(Chains), Rules);
	return Gait.ready() && Gait.count() == static_cast<size_t>(Legs.Num());
}

void FSimLegPlant::Carry(UPoseableMeshComponent& Posed) const
{
	// Spine and neck, root first: each turns about an axis of the body as its parent now has it.
	const auto TurnBone = [&](const FTurnBone& Bone, const FVector& ActorAxis, double Degrees)
	{
		const FQuat Parent = Posed.GetBoneTransformByName(Bone.Parent, EBoneSpaces::ComponentSpace).GetRotation() * Bone.ParentRest;
		FTransform Now = Posed.GetBoneTransformByName(Bone.Bone, EBoneSpaces::ComponentSpace);
		const FVector Axis = Parent.RotateVector(ActorInMesh.RotateVector(ActorAxis));
		Now.SetRotation(FQuat(Axis.GetSafeNormal(), FMath::DegreesToRadians(Degrees)) * Now.GetRotation());
		Posed.SetBoneTransformByName(Bone.Bone, Now, EBoneSpaces::ComponentSpace);
	};
	const double Bow = FMath::RadiansToDegrees(static_cast<double>(Gait.bow()));
	const double Whip = FMath::Clamp(static_cast<double>(Gait.throwAhead()), -1.4, 1.4);
	for (const FTurnBone& Bone : BowBones)
	{
		TurnBone(Bone, FVector::UpVector, -Bow * Bone.Share);  // the solver's left is Unreal's minus
	}
	for (const FTurnBone& Bone : ThrowBones)
	{
		TurnBone(Bone, FVector::RightVector, Whip * Bone.Share);  // nose down
	}
}

void FSimLegPlant::PlaceHand(UPoseableMeshComponent& Posed, int32 L, const FTransform& Component, const colony::LegGait::Ground& Height, bool bHold)
{
	const FLeg& Leg = Legs[L];
	const size_t Index = static_cast<size_t>(L);
	const colony::LegFrame Foot = Gait.footFrame(Index, Height);
	const FTransform Lies(FRotationMatrix::MakeFromXZ(LegPlantFromSolver(Foot.forward), LegPlantFromSolver(Foot.up)).ToQuat(), LegPlantFromSolver(Foot.at));
	FTransform Hand = Leg.OnGround * Lies;
	const FTransform Clip = Posed.GetBoneTransformByName(Leg.Bones.Last(), EBoneSpaces::ComponentSpace) * Component;
	double Close = Gait.toes(Index);
	if (bHold)
	{
		// The hand a blow has taken is the clip's while it is up, and comes back to its hold.
		colony::LegVec Below;
		const FVector Palm = Clip.TransformPosition(Leg.Tip);
		Height(LegPlantToSolver(Palm), Below);
		const double Free = FMath::SmoothStep(4.0, 22.0, (Palm.Z - static_cast<double>(Below.z)) / FMath::Max(DrawnScale, 0.01));
		Hand.SetLocation(FMath::Lerp(Hand.GetLocation(), Clip.GetLocation(), Free));
		Hand.SetRotation(FQuat::Slerp(Hand.GetRotation(), Clip.GetRotation(), Free));
		Close *= 1.0 - Free;
	}
	// The arm bends to the wrist, and round its own neck.
	std::vector<colony::LegVec> Joints;
	TArray<FTransform> Bones;
	for (const FName& Name : Leg.Bones)
	{
		Bones.Add(Posed.GetBoneTransformByName(Name, EBoneSpaces::ComponentSpace));
		Joints.push_back(LegPlantToSolver(Component.TransformPosition(Bones.Last().GetLocation())));
	}
	const std::vector<colony::LegVec> Had = Joints;
	Gait.bendTo(Joints, LegPlantToSolver(Hand.GetLocation()), &Height);
	if (Leg.bFront && Look.NeckRoom > 0.0f)
	{
		const FTransform From = Posed.GetBoneTransformByName(Look.NeckFrom, EBoneSpaces::ComponentSpace) * Component;
		const FTransform To = Posed.GetBoneTransformByName(Look.NeckTo, EBoneSpaces::ComponentSpace) * Component;
		colony::LegGait::turnClear(Joints, LegPlantToSolver(From.GetLocation()), LegPlantToSolver(To.GetLocation()), Look.NeckRoom * 100.0f * static_cast<float>(DrawnScale));
	}
	for (int32 J = 0; J + 1 < Bones.Num(); ++J)
	{
		const size_t I = static_cast<size_t>(J);
		const FVector Was = Component.InverseTransformVector(LegPlantFromSolver(Had[I + 1] - Had[I]));
		const FVector Is = Component.InverseTransformVector(LegPlantFromSolver(Joints[I + 1] - Joints[I]));
		Bones[J].SetRotation(FQuat::FindBetweenVectors(Was, Is) * Bones[J].GetRotation());
		Bones[J].SetLocation(Component.InverseTransformPosition(LegPlantFromSolver(Joints[I])));
		Posed.SetBoneTransformByName(Leg.Bones[J], Bones[J], EBoneSpaces::ComponentSpace);
	}
	WorstMissCm = bHold ? WorstMissCm : FMath::Max(WorstMissCm, static_cast<float>(FVector::Dist(LegPlantFromSolver(Joints.back()), Hand.GetLocation())));
	Hand.SetLocation(LegPlantFromSolver(Joints.back()));
	Posed.SetBoneTransformByName(Leg.Bones.Last(), Hand.GetRelativeTransform(Component), EBoneSpaces::ComponentSpace);
	// Fingers gather in as the hand leaves the ground and are thrown wide to land.
	const FQuat HandTurn = Component.GetRotation().Inverse() * Hand.GetRotation() * Leg.OnGround.GetRotation().Inverse();
	for (const FLeg::FFinger& Finger : Leg.Fingers)
	{
		FVector Axis = HandTurn.RotateVector(Finger.Axis);
		for (const bool bFar : {false, true})
		{
			const FName& Name = bFar ? Finger.Far : Finger.Near;
			const FQuat Turn(Axis.GetSafeNormal(), FMath::DegreesToRadians(-Close * (bFar ? Look.FingerDeg.Y : Look.FingerDeg.X)));
			FTransform Bone = Posed.GetBoneTransformByName(Name, EBoneSpaces::ComponentSpace);
			Bone.SetRotation(Turn * Bone.GetRotation());
			Posed.SetBoneTransformByName(Name, Bone, EBoneSpaces::ComponentSpace);
		}
	}
}

void FSimLegPlant::Apply(UPoseableMeshComponent& Posed, const FTransform& Actor, const FTransform& Lean, TFunctionRef<double(double, double)> Ground, bool bHold, bool bTeleported, float GameDelta, bool bCareful, const FTransform& Stand, const FSimClimbOut* Climb)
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
	if (Climb)
	{
		colony::LegGait::Hole Hole;
		Hole.at = LegPlantToSolver(Climb->Hole - Origin);
		Hole.radius = Climb->RadiusCm;
		Hole.way = Climb->WayCm;
		Hole.depth = Climb->DepthCm;
		Hole.middle = Climb->MiddleCm;
		Gait.climb(Climb->Share, Body, Hole, Height);
	}
	else if (bTeleported)
	{
		Gait.reset(Body, Height);
	}
	else if (!bFollows)
	{
		Gait.step(FMath::Min(GameDelta, 0.25f), Body, Height, bHold);
	}
	if (bFollows && !Climb)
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
	FTransform Relative = Posed.GetRelativeTransform();
	if (Gait.crouch() > 0.0f && !RootBone.IsNone())
	{
		// The clip runs crouched too (for far off, where nothing else moves it): once is enough.
		const double Low = RootRestCm - Relative.TransformPosition(Posed.GetBoneLocationByName(RootBone, EBoneSpaces::ComponentSpace)).Z;
		Relative.AddToTranslation(FVector(0.0, 0.0, FMath::Clamp(Low, 0.0, static_cast<double>(Gait.crouch()))));
	}
	const FTransform Component = Relative * Lean * DrawnActor;
	Posed.SetWorldTransform(Component * Stand);
	if (!bFollows && BowBones.Num() + ThrowBones.Num() > 0)
	{
		Carry(Posed);
	}

	WorstMissCm = 0.0f;
	std::vector<colony::LegVec> Joints;
	TArray<FTransform> Bones;
	// Reads a limb's joints as the clip has them, and turns its bones from there to where `Joints` are now.
	const auto Take = [&](const FLeg& Limb)
	{
		Joints.clear();
		Bones.Reset();
		for (const FName& Name : Limb.Bones)
		{
			Bones.Add(Posed.GetBoneTransformByName(Name, EBoneSpaces::ComponentSpace));
			Joints.push_back(LegPlantToSolver(Component.TransformPosition(Bones.Last().GetLocation()) - Origin));
		}
		Joints.push_back(LegPlantToSolver(Component.TransformPosition(Bones.Last().TransformPosition(Limb.Tip)) - Origin));
	};
	const auto Turn = [&](const FLeg& Limb, const std::vector<colony::LegVec>& Had)
	{
		for (int32 J = 0; J < Bones.Num(); ++J)
		{
			const size_t I = static_cast<size_t>(J);
			const FVector From = Component.InverseTransformVector(LegPlantFromSolver(Had[I + 1] - Had[I]));
			const FVector To = Component.InverseTransformVector(LegPlantFromSolver(Joints[I + 1] - Joints[I]));
			FTransform& Bone = Bones[J];
			Bone.SetRotation(FQuat::FindBetweenVectors(From, To) * Bone.GetRotation());
			Bone.SetLocation(Component.InverseTransformPosition(LegPlantFromSolver(Joints[I]) + Origin));
			Posed.SetBoneTransformByName(Limb.Bones[J], Bone, EBoneSpaces::ComponentSpace);  // hip first: the rest hangs from it
		}
	};
	for (const FLeg& Arm : Arms)
	{
		Take(Arm);
		const std::vector<colony::LegVec> Had = Joints;
		Gait.keepUp(Joints, Height);
		if (FVector::Dist(LegPlantFromSolver(Joints.back()), LegPlantFromSolver(Had.back())) > 0.1)
		{
			Turn(Arm, Had);
		}
	}
	for (int32 L = 0; L < Legs.Num(); ++L)
	{
		const FLeg& Leg = Legs[L];
		StepsTaken += Gait.foot(static_cast<size_t>(L)).landed ? 1 : 0;
		if (bHands)
		{
			PlaceHand(Posed, L, Component, Height, bHold);
			continue;
		}
		Take(Leg);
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
		Turn(Leg, Had);
		if (!bHold && Gait.foot(static_cast<size_t>(L)).swing < 0.0f)
		{
			WorstMissCm = FMath::Max(WorstMissCm, static_cast<float>(FVector::Dist(LegPlantFromSolver(Joints.back()), LegPlantFromSolver(Gait.foot(static_cast<size_t>(L)).at))));
		}
	}
}
