#include "MakeHumanAnimInstance.h"

#include "GoreCut.h"

#include "AnimationRuntime.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Retargeter/IKRetargeter.h"

#include "ColonySim/ArmPose.h"
#include "ColonySim/CarryPose.h"
#include "ColonySim/ShoulderHang.h"
#include "ColonySim/SoftSwing.h"

#include <vector>

namespace
{
	TAutoConsoleVariable<int32> GMakeHumanPhysics(TEXT("Pawns.MakeHumanPhysics"), 1,
		TEXT("1 runs jiggle (soft-tissue bones) and long hair on MakeHuman characters; read when a character's animation starts."), ECVF_Default);
	TAutoConsoleVariable<int32> GMakeHumanHair(TEXT("Pawns.HairPhysics"), 2,
		TEXT("Long hair on MakeHuman characters: 2 hangs, swings and rests on the body; 1 only pushed out of the body; 0 as animated (stiff)."), ECVF_Default);
	TAutoConsoleVariable<float> GMakeHumanHairSimFar(TEXT("Pawns.HairSimFar"), 2500.0f,
		TEXT("Long hair simulates fully within this many cm of the camera; further off it is only pushed out of the body."), ECVF_Default);
	TAutoConsoleVariable<float> GMakeHumanHairCollideFar(TEXT("Pawns.HairCollideFar"), 5000.0f,
		TEXT("Beyond this many cm from the camera long hair stays as animated (not even pushed out of the body)."), ECVF_Default);
	TAutoConsoleVariable<int32> GMakeHumanHairDebug(TEXT("Pawns.HairDebug"), 0,
		TEXT("1 draws the body's hair collision capsules (green) and the hair strands (yellow) on MakeHuman characters."), ECVF_Default);
	TAutoConsoleVariable<int32> GMakeHumanHandIK(TEXT("Pawns.MakeHumanHandIK"), 1,
		TEXT("1 lets the creator's weapons put the left hand on a two-handed hilt (two-bone IK, off until asked for); read when a character's animation starts."), ECVF_Default);
	TAutoConsoleVariable<int32> GMakeHumanBodyClear(TEXT("Pawns.BodyClear"), 1,
		TEXT("1: every arm is kept out of its own body (torso, head, hips, thighs, breasts, a worn pack) after its animation (sneed 2026-12-10). 0 off."));
	TAutoConsoleVariable<int32> GMakeHumanShouldersHang(TEXT("Pawns.ShouldersHang"), 1,
		TEXT("1: a shoulder rises only as far as its own arm is raised, whatever the recording does (sneed 2026-12-27); 0 as recorded."), ECVF_Default);
	TAutoConsoleVariable<int32> GMakeHumanArmLimits(TEXT("Pawns.ArmLimits"), 1,
		TEXT("1 keeps every solved arm inside human joint limits (forearm twist, wrist bend); 0 lets the hand take any turn its goal asks."), ECVF_Default);
	TAutoConsoleVariable<int32> GMakeHumanUnclip(TEXT("Pawns.Unclip"), 1,
		TEXT("1 eases arms, legs and heads out of their own body and the one they are with (docs/design/no-clipping.md); 0 as animated."), ECVF_Default);
	TAutoConsoleVariable<float> GMakeHumanUnclipNear(TEXT("Pawns.UnclipNear"), 1500.0f,
		TEXT("Within this many cm of the camera a body is kept out of others too; further off only out of itself."), ECVF_Default);
	TAutoConsoleVariable<float> GMakeHumanUnclipFar(TEXT("Pawns.UnclipFar"), 3000.0f,
		TEXT("Beyond this many cm from the camera bodies stay as animated."), ECVF_Default);
	TAutoConsoleVariable<float> GMakeHumanSoftNear(TEXT("Pawns.SoftBodyNear"), 1300.0f,
		TEXT("Soft-body springs run fully on MakeHuman characters within this many cm of the camera, fading out to Pawns.SoftBodyFar."), ECVF_Default);
	TAutoConsoleVariable<float> GMakeHumanSoftFar(TEXT("Pawns.SoftBodyFar"), 1500.0f,
		TEXT("Beyond this many cm from the camera a MakeHuman character's soft parts stay as animated (no springs)."), ECVF_Default);
	TAutoConsoleVariable<float> GMakeHumanDentScale(TEXT("Pawns.SkinDentScale"), 1.0f,
		TEXT("How deep hits dent the skin of MakeHuman characters (1 as tuned, 0 no dents)."), ECVF_Default);
	TAutoConsoleVariable<float> GMakeHumanSoftScale(TEXT("Pawns.SoftBodyScale"), 1.0f,
		TEXT("How hard hits and blasts kick the soft parts (1 as tuned, 0 none)."), ECVF_Default);

	// One soft part's spring (docs/design/soft-body.md): stiffness 1/s^2, damping 1/s, the farthest it lags (cm), and
	// whether the body's softness (weight, muscle, age) scales it.
	struct FMhSoftPart
	{
		const TCHAR* Bone;
		float Stiffness;
		float Damping;
		float MaxOffset;
		bool bBodySoft;
		float Squash;
		bool bRidesBone = false;
	};
	// Breasts: what they do is in the sim's SoftSwing.h (BreastSpringFor; these three numbers are not used); buttocks softer and bouncier (about 1.7 Hz, a quarter of
	// critical damping) so walking shows it; male genitals loose (they hang and swing the most); the belly a slow heavy
	// wobble; thighs and upper arms quicker and small, so the limbs' flesh shivers on a landing or a hit, not swings.
	// Rooms and kicks were first a third of these: measured up to 6 cm, but nothing showed on screen (2026-11-16 clips).
	// Thighs and upper arms ride their bone (no lag while the limb swings) with about a centimetre of room (sneed
	// 2026-12-02: the arm's flesh lagged up to 4.5 cm behind every swing, so the whole upper arm bent like a noodle).
	const FMhSoftPart MhSoftParts[] = {
		{TEXT("breast_l"), 150.0f, 5.5f, 4.0f, false, 0.0f},
		{TEXT("breast_r"), 150.0f, 5.5f, 4.0f, false, 0.0f},
		{TEXT("butt_l"), 110.0f, 5.0f, 5.0f, true, 0.35f},
		{TEXT("butt_r"), 110.0f, 5.0f, 5.0f, true, 0.35f},
		{TEXT("genital"), 70.0f, 3.5f, 3.5f, false, 0.0f},
		// A woman's outer lips (mh_common.add_labia_bones, sneed 2026-12-03): a quick, small wobble.
		{TEXT("labia_l"), 180.0f, 6.0f, 0.8f, true, 0.0f},
		{TEXT("labia_r"), 180.0f, 6.0f, 0.8f, true, 0.0f},
		{TEXT("belly"), 110.0f, 4.5f, 6.0f, true, 0.45f},
		{TEXT("thigh_soft_l"), 260.0f, 9.0f, 1.5f, true, 0.0f, true},
		{TEXT("thigh_soft_r"), 260.0f, 9.0f, 1.5f, true, 0.0f, true},
		{TEXT("arm_soft_l"), 320.0f, 10.0f, 0.8f, true, 0.0f, true},
		{TEXT("arm_soft_r"), 320.0f, 10.0f, 0.8f, true, 0.0f, true},
	};
}

namespace
{
	colony::arm::V3 MhV(const FVector& V)
	{
		return {V.X, V.Y, V.Z};
	}

	/** A part that hangs from the chest (FBody::bHangs): the body's directions in its bone's frame, from the resting skeleton. */
	void MhHangFromChest(const FReferenceSkeleton& Ref, const TCHAR* Bone, FMakeHumanJiggleNode::FBody& Body)
	{
		const int32 Own = Ref.FindBoneIndex(FName(Bone));
		const int32 Left = Ref.FindBoneIndex(TEXT("upperarm_l"));
		const int32 Right = Ref.FindBoneIndex(TEXT("upperarm_r"));
		const int32 Low = Ref.FindBoneIndex(TEXT("spine_01"));
		const int32 Neck = Ref.FindBoneIndex(TEXT("neck_01"));
		if (Own == INDEX_NONE || Left == INDEX_NONE || Right == INDEX_NONE || Low == INDEX_NONE || Neck == INDEX_NONE)
		{
			return;
		}
		const auto At = [&Ref](int32 Index) { return FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, Index).GetLocation(); };
		const FVector Across = At(Right) - At(Left);
		const FVector ToRight = Across.GetSafeNormal();
		const FVector Ahead = FVector::CrossProduct(ToRight, At(Neck) - At(Low)).GetSafeNormal();
		const FQuat Turn = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, Own).GetRotation();
		Body.bHangs = !Ahead.IsNearlyZero();
		Body.HangShoulders = static_cast<float>(Across.Size());
		Body.HangAhead = Turn.UnrotateVector(Ahead);
		Body.HangUp = Turn.UnrotateVector(FVector::CrossProduct(Ahead, ToRight));
		Body.HangSide = Turn.UnrotateVector(FString(Bone).EndsWith(TEXT("_l")) ? -ToRight : ToRight);
	}

	FVector MhHangMiddle(const FMakeHumanJiggleNode::FBody& Body, float Mass)
	{
		const colony::arm::V3 M = colony::soft::breastMiddle(Body.HangShoulders, Mass);
		return Body.HangSide * M.x + Body.HangAhead * M.y + Body.HangUp * M.z;
	}
}

void FMakeHumanJiggleNode::UpdateInternal(const FAnimationUpdateContext& Context)
{
	FAnimNode_SkeletalControlBase::UpdateInternal(Context);
	DeltaTime = Context.GetDeltaTime();
}

bool FMakeHumanJiggleNode::IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones)
{
	for (const FBody& Body : Bodies)
	{
		if (Body.Bone.IsValidToEvaluate(RequiredBones))
		{
			return true;
		}
	}
	return false;
}

void FMakeHumanJiggleNode::InitializeBoneReferences(const FBoneContainer& RequiredBones)
{
	for (FBody& Body : Bodies)
	{
		Body.Bone.Initialize(RequiredBones);
	}
}

void FMakeHumanJiggleNode::EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms)
{
	const FTransform Component = Output.AnimInstanceProxy->GetComponentTransform();
	const FBoneContainer& Bones = Output.Pose.GetPose().GetBoneContainer();
	// Small steps keep the spring steady at low frame rates.
	if (!bEnabled || Fade <= 0.0f)
	{
		for (FBody& Body : Bodies)
		{
			Body.bStarted = false;  // starts again at rest when turned back on (or back within reach of the camera)
			Body.Hang.started = false;
		}
		Kicks.Reset();
		return;
	}
	const float Step = FMath::Clamp(DeltaTime, 0.0f, 0.1f);
	const int32 Steps = FMath::Max(1, FMath::CeilToInt32(Step / (1.0f / 120.0f)));
	const float Dt = Step / Steps;
	TArray<FBoneTransform> Out;
	for (FBody& Body : Bodies)
	{
		if (!Body.Bone.IsValidToEvaluate(Bones))
		{
			continue;
		}
		const FCompactPoseBoneIndex Index = Body.Bone.GetCompactPoseIndex(Bones);
		FTransform Pose = Output.Pose.GetComponentSpaceTransform(Index);
		if (Body.bHangs)
		{
			const FQuat Turn = Pose.GetRotation();
			const FVector Middle = Turn.RotateVector(Body.HangMiddle);
			const FVector Place = Component.TransformPosition(Pose.GetLocation() + Middle);
			const FVector Ahead = Component.TransformVectorNoScale(Turn.RotateVector(Body.HangAhead)).GetSafeNormal();
			const FVector Up = Component.TransformVectorNoScale(Turn.RotateVector(Body.HangUp)).GetSafeNormal();
			for (const FMakeHumanKick& Kick : Kicks)
			{
				const float Away = static_cast<float>(FVector::Dist(Kick.At, Place));
				if (Away < Kick.Radius)
				{
					const float Close = 1.0f - Away / FMath::Max(Kick.Radius, 1.0f);
					const FVector Push = Kick.bRadial ? (Place - Kick.At).GetSafeNormal() * Kick.Speed * Close * Close : Kick.Velocity * Close;
					Body.Hang.velocity = colony::arm::add(Body.Hang.velocity, MhV(Push));
				}
			}
			const colony::soft::Spring Spring{Body.Stiffness, Body.Damping, Body.MaxOffset};
			const colony::arm::V3 Moved = colony::soft::swing(Body.Hang, Spring, MhV(Place), MhV(Ahead), MhV(Up), DeltaTime);
			const FVector Shown = FVector(Moved.x, Moved.y, Moved.z) * Fade;
			Body.bStarted = true;
			LargestOffset = FMath::Max(LargestOffset, static_cast<float>(Shown.Size()));
			// Half of it by turning about the breastbone, half by shifting: the far end moves most, the root hardly.
			const FVector Half = Component.InverseTransformVector(Shown) * 0.5;
			Pose.SetRotation((FQuat::FindBetweenVectors(Middle, Middle + Half) * Turn).GetNormalized());
			Pose.SetLocation(Pose.GetLocation() + Half);
			Out.Add(FBoneTransform(Index, Pose));
			continue;
		}
		const FVector Goal = Component.TransformPosition(Pose.GetLocation());
		if (!Body.bStarted || FVector::DistSquared(Goal, Body.Position) > 50.0 * 50.0)
		{
			Body.Position = Goal;  // first frame, or a teleport
			Body.Velocity = FVector::ZeroVector;
			Body.LastGoal = Goal;
			Body.bStarted = true;
		}
		// A part that rides its bone follows the bone's path through the substeps and is damped against its speed.
		const FVector From = Body.bRidesBone ? Body.LastGoal : Goal;
		const FVector GoalVelocity = Body.bRidesBone && Step > 0.0f ? (Goal - From) / Step : FVector::ZeroVector;
		Body.LastGoal = Goal;
		// Hits and blasts: a kick to the part's velocity, more the nearer it is (a blast's falls off with the square).
		for (const FMakeHumanKick& Kick : Kicks)
		{
			const float Distance = static_cast<float>(FVector::Dist(Kick.At, Goal));
			if (Distance >= Kick.Radius)
			{
				continue;
			}
			const float Near = 1.0f - Distance / FMath::Max(Kick.Radius, 1.0f);
			Body.Velocity += Kick.bRadial ? (Goal - Kick.At).GetSafeNormal() * Kick.Speed * Near * Near : Kick.Velocity * Near;
		}
		for (int32 i = 0; i < Steps; ++i)
		{
			const FVector At = From + GoalVelocity * (Dt * (i + 1));
			const FVector Accel = (At - Body.Position) * Body.Stiffness - (Body.Velocity - GoalVelocity) * Body.Damping;
			Body.Velocity += Accel * Dt;
			Body.Position += Body.Velocity * Dt;
		}
		FVector Offset = Body.Position - Goal;
		if (Offset.Size() > Body.MaxOffset)
		{
			Offset = Offset.GetSafeNormal() * Body.MaxOffset;
			Body.Position = Goal + Offset;
			Body.Velocity *= 0.5f;
		}
		LargestOffset = FMath::Max(LargestOffset, static_cast<float>(Offset.Size()));
		// Fading out towards Pawns.SoftBodyFar, so a pawn walking away never visibly switches off.
		Pose.SetLocation(Component.InverseTransformPosition(Goal + Offset * Fade));
		// Squash and stretch along the line out from the parent bone (the belly's points forwards, a buttock's back):
		// scaled on whichever of the bone's own axes lies closest to it.
		if (Body.Squash > 0.0f)
		{
			const FCompactPoseBoneIndex ParentIndex = Bones.GetParentBoneIndex(Index);
			if (ParentIndex.IsValid())
			{
				const FVector OutDir = (Pose.GetLocation() - Output.Pose.GetComponentSpaceTransform(ParentIndex).GetLocation()).GetSafeNormal();
				const FVector OffsetC = Component.InverseTransformVectorNoScale(Offset);
				const float Along = FMath::Clamp(static_cast<float>(FVector::DotProduct(OffsetC, OutDir)) / FMath::Max(Body.MaxOffset, 0.1f), -1.0f, 1.0f) * Fade;
				const FVector Local = Pose.GetRotation().UnrotateVector(OutDir).GetAbs();
				const int32 Axis = Local.X >= Local.Y && Local.X >= Local.Z ? 0 : (Local.Y >= Local.Z ? 1 : 2);
				FVector Scale(static_cast<double>(1.0f - 0.5f * Body.Squash * Along));
				Scale[Axis] = 1.0f + Body.Squash * Along;
				Pose.SetScale3D(Pose.GetScale3D() * Scale);
			}
		}
		Out.Add(FBoneTransform(Index, Pose));
	}
	Kicks.Reset();
	Out.Sort(FCompareBoneTransformIndex());
	OutBoneTransforms.Append(Out);
}

void FMakeHumanTailNode::UpdateInternal(const FAnimationUpdateContext& Context)
{
	FAnimNode_SkeletalControlBase::UpdateInternal(Context);
	DeltaTime = Context.GetDeltaTime();
}

bool FMakeHumanTailNode::IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones)
{
	// No tail on show: the bones stay as animated (a folded-away tail skinned to swinging bones stretches into a spike).
	return Amount > 0.02f && !Bones.IsEmpty() && Bones[0].IsValidToEvaluate(RequiredBones);
}

void FMakeHumanTailNode::InitializeBoneReferences(const FBoneContainer& RequiredBones)
{
	for (FBoneReference& Bone : Bones)
	{
		Bone.Initialize(RequiredBones);
	}
}

void FMakeHumanTailNode::EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms)
{
	const FTransform Component = Output.AnimInstanceProxy->GetComponentTransform();
	const FBoneContainer& Container = Output.Pose.GetPose().GetBoneContainer();
	const float Dt = FMath::Clamp(DeltaTime, 0.0f, 0.1f);
	// How the body moves: ground speed and turn rate (degrees a second, about up), from frame to frame.
	float TurnRate = 0.0f;
	if (bStarted && Dt > 0.0f)
	{
		const float Moved = static_cast<float>(FVector::Dist2D(Component.GetLocation(), LastComponent.GetLocation())) / Dt;
		if (Moved < 3000.0f)  // not a teleport
		{
			Speed = FMath::FInterpTo(Speed, Moved, Dt, 4.0f);
			const float YawNow = Component.GetRotation().Rotator().Yaw;
			const float YawBefore = LastComponent.GetRotation().Rotator().Yaw;
			TurnRate = FMath::FindDeltaAngleDegrees(YawBefore, YawNow) / Dt;
		}
	}
	LastComponent = Component;
	bStarted = true;
	// Swings out against a turn and settles back.
	TurnSwing = FMath::FInterpTo(TurnSwing, FMath::Clamp(-TurnRate * 0.12f, -35.0f, 35.0f), Dt, 3.0f);
	const float Pace = FMath::Clamp(Speed / 450.0f, 0.0f, 1.5f);
	Time += Dt * (0.7f + 1.1f * Pace + 1.7f * Wag);  // swish cycles per second

	const int32 Count = Bones.Num();
	TArray<FCompactPoseBoneIndex, TInlineAllocator<16>> Index;
	TArray<FTransform, TInlineAllocator<16>> Original;
	for (const FBoneReference& Bone : Bones)
	{
		if (!Bone.IsValidToEvaluate(Container))
		{
			break;
		}
		Index.Add(Bone.GetCompactPoseIndex(Container));
		Original.Add(Output.Pose.GetComponentSpaceTransform(Index.Last()));
	}
	if (Bind.Num() == Original.Num())
	{
		// A kin's tail is longer than this body's bones reach: they go where its own mesh has them.
		const FTransform First = Original[0];
		for (int32 i = 0; i < Original.Num(); ++i)
		{
			Original[i] = Bind[i] * First;
		}
	}
	// Each joint turns about the component's up axis: a wave running down the tail, plus the turn's swing.
	FQuat Total = FQuat::Identity;
	FVector Joint = Original.IsEmpty() ? FVector::ZeroVector : Original[0].GetLocation();
	float TipAngle = 0.0f;
	for (int32 i = 0; i < Index.Num(); ++i)
	{
		if (i > 0)
		{
			Joint += Total.RotateVector(Original[i].GetLocation() - Original[i - 1].GetLocation());
		}
		const float Along = (i + 1.0f) / FMath::Max(Count, 1);
		const float Wave = (5.0f + 4.0f * Pace + 7.0f * Wag) * FMath::Sin(2.0f * PI * Time - (0.9f - 0.45f * Wag) * i);
		// A short (part-grown) tail swings less: its tube is partly folded towards the root.
		const float Angle = (Wave + TurnSwing / FMath::Max(Count, 1) * 2.0f * Along) * (0.5f + Along) * FMath::Square(FMath::Clamp(Amount, 0.0f, 1.0f));
		TipAngle += Angle;
		// Down behind the legs when it is low or afraid, held higher while it wags; most in the first half.
		const float Down = (Low * 13.0f - Wag * 3.0f) * FMath::Clamp(1.5f - Along, 0.0f, 1.0f) * FMath::Clamp(Amount, 0.0f, 1.0f);
		Total = FQuat(FVector::UpVector, FMath::DegreesToRadians(Angle)) * Total * FQuat(FVector::XAxisVector, FMath::DegreesToRadians(Down));
		if (Flight > 0.0f && i < colony::kFlightTailLinks && Index.Num() > 1)
		{
			// The way this bone lies in the clip, turned onto the way it streams.
			const int32 From = FMath::Min(i, Index.Num() - 2);
			const FVector Lies = (Original[From + 1].GetLocation() - Original[From].GetLocation()).GetSafeNormal();
			Total = FQuat::Slerp(Total, FQuat::FindBetweenNormals(Lies, FlightWay[i]), Flight).GetNormalized();
		}
		FTransform Moved = Original[i];
		Moved.SetLocation(Joint);
		Moved.SetRotation((Total * Original[i].GetRotation()).GetNormalized());
		OutBoneTransforms.Add(FBoneTransform(Index[i], Moved));
	}
	LargestAngle = FMath::Max(LargestAngle, FMath::Abs(TipAngle));
	LayDown(Output, Component, Dt, OutBoneTransforms);
}

void FMakeHumanTailNode::LayDown(FComponentSpacePoseContext& Output, const FTransform& Component, float Dt, TArray<FBoneTransform>& Tail)
{
	bLaid = false;
	const FBoneContainer& Container = Output.Pose.GetPose().GetBoneContainer();
	const FReferenceSkeleton& Ref = Container.GetReferenceSkeleton();
	const auto Joint = [&](const TCHAR* Name, FVector& Out)
	{
		const int32 Bone = Ref.FindBoneIndex(FName(Name));
		const FCompactPoseBoneIndex Compact = Bone == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Container.MakeCompactPoseIndex(FMeshPoseBoneIndex(Bone));
		if (!Compact.IsValid())
		{
			return false;
		}
		Out = Output.Pose.GetComponentSpaceTransform(Compact).GetLocation();
		return true;
	};
	FVector Pelvis, Chest, Hip[2], Knee[2], Ankle[2];
	if (!Rest.bOn || Tail.Num() != colony::kTailBones || !Joint(TEXT("pelvis"), Pelvis) || !Joint(TEXT("spine_03"), Chest) || !Joint(TEXT("thigh_l"), Hip[0]) ||
		!Joint(TEXT("thigh_r"), Hip[1]) || !Joint(TEXT("calf_l"), Knee[0]) || !Joint(TEXT("calf_r"), Knee[1]) || !Joint(TEXT("foot_l"), Ankle[0]) || !Joint(TEXT("foot_r"), Ankle[1]))
	{
		bLaidStarted = false;
		return;
	}
	// The rule's frame (RestPose.h): x to a sitter's left, y behind, z up, metres.
	const auto Into = [&](const FVector& P)
	{
		const FVector L = Rest.Frame.InverseTransformPositionNoScale(Component.TransformPosition(P));
		return colony::PoseVec{static_cast<float>(-L.Y * 0.01), static_cast<float>(-L.X * 0.01), static_cast<float>(L.Z * 0.01)};
	};
	const auto Back = [&](const colony::PoseVec& P)
	{
		return Component.InverseTransformPosition(Rest.Frame.TransformPositionNoScale(FVector(-P.y, -P.x, P.z) * 100.0));
	};
	if (!bLaidStarted)
	{
		Laid.start(Rest.Seed);
		Sway.start(Rest.Seed);
		bLaidStarted = true;
	}
	else if (!Rest.Frame.Equals(LastFrame, 0.01))
	{
		// The tail stays where it is in the world: what lies on the ground as its owner walks and turns, all of it with another chair, or
		// none any more.
		const FVector Left = Rest.Frame.InverseTransformVectorNoScale(LastFrame.TransformVectorNoScale(FVector(0.0, -1.0, 0.0)));
		const float Half = 0.5f * static_cast<float>(FMath::Atan2(-Left.X, -Left.Y));
		const FVector Was = Rest.Frame.InverseTransformPositionNoScale(LastFrame.GetLocation()) * 0.01;
		const colony::PoseTurn Turned{0.0f, 0.0f, FMath::Sin(Half), FMath::Cos(Half)};
		const colony::PoseVec Moved{static_cast<float>(-Was.Y), static_cast<float>(-Was.X), static_cast<float>(Was.Z)};
		Sway.carry(Turned, Moved);
		if (Rest.bFixed || bLastFixed)
		{
			Laid.carry(Turned, Moved);
		}
	}
	LastFrame = Rest.Frame;
	bLastFixed = Rest.bFixed;
	colony::TailBody Body;
	Body.pelvis = Into(Pelvis);
	Body.chest = Into(Chest);
	for (size_t Side = 0; Side < 2; ++Side)
	{
		Body.hip[Side] = Into(Hip[Side]);
		Body.knee[Side] = Into(Knee[Side]);
		Body.ankle[Side] = Into(Ankle[Side]);
	}
	std::array<FVector, colony::kTailPoints> Before;
	for (int32 I = 0; I < colony::kTailPoints; ++I)
	{
		const auto Slot = static_cast<size_t>(I);
		Before[Slot] = I < colony::kTailBones ? Tail[I].Transform.GetLocation() : Tail.Last().Transform.TransformPosition(Rest.End);
		Body.tail[Slot] = Into(Before[Slot]);
	}
	Body.ground = Rest.Ground;
	// On its owner's feet it hangs and sways with the steps; from there it goes to a seat, and comes back.
	colony::TailGait Gait;
	Gait.hangs = Rest.bHangs;
	Gait.speed = Speed * 0.01f;
	Gait.wag = Wag;
	Gait.low = Low;
	Sway.step(Gait, Rest.Shape, Rest.Rules, Dt, Body);
	const bool bRests = Rest.bRests || (Rest.bMay && colony::TailRest::resting(Body));
	const BodyTubes::FBody* Own = Bodies ? Bodies->Body : nullptr;
	if (Own && (bRests || Laid.weight() > 0.0f) && static_cast<int32>(Own->Parent.size()) == Ref.GetNum())
	{
		const double Metres = 0.01 * Component.GetScale3D().GetAbsMax();
		const auto Add = [&](const FVector& A, const FVector& B, double Ra, double Rb, bool bRoot)
		{
			const colony::PoseVec P = Into(A);
			const colony::PoseVec Q = Into(B);
			colony::TailBody::Part Part;
			Part.tube = colony::unclip::Tube{{P.x, P.y, P.z}, {Q.x, Q.y, Q.z}, Ra * Metres, Rb * Metres};
			Part.root = bRoot;
			Body.parts.push_back(Part);
		};
		const std::vector<colony::unclip::BoneTube>& Tubes = Own->Rig.tubes();
		for (size_t I = 0; I < Tubes.size(); ++I)
		{
			const FCompactPoseBoneIndex Compact = Container.MakeCompactPoseIndex(FMeshPoseBoneIndex(Tubes[I].bone));
			if (!Compact.IsValid())
			{
				continue;  // left out at this level of detail: a finger
			}
			const FString Name = Ref.GetBoneName(Tubes[I].bone).ToString();
			const colony::unclip::Frame Bone = BodyTubes::FrameOf(Output.Pose.GetComponentSpaceTransform(Compact));
			Add(BodyTubes::F(colony::unclip::toWorld(Bone, Tubes[I].tube.a)), BodyTubes::F(colony::unclip::toWorld(Bone, Tubes[I].tube.b)), Tubes[I].tube.ra * Bone.size, Tubes[I].tube.rb * Bone.size,
				Name == TEXT("pelvis") || Name == TEXT("spine_01") || Name == TEXT("spine_02"));
		}
		for (const FUnclipInput::FOther& One : Bodies->Others)
		{
			for (const colony::unclip::Tube& Tube : One.Tubes)
			{
				Add(BodyTubes::F(Tube.a), BodyTubes::F(Tube.b), Tube.ra, Tube.rb, false);
			}
		}
	}
	std::array<colony::PoseVec, colony::kTailPoints> At;
	bLaid = Laid.step(Body, Rest.Shape, Rest.Seat, bRests, Rest.bAsleep, {Rest.Room[0], Rest.Room[1]}, Rest.Rules, Dt, At);
	if (!bLaid)
	{
		if (!Sway.hanging())
		{
			return;
		}
		At = Body.tail;
	}
	FQuat Turn = FQuat::Identity;
	FVector From = Before[0];
	for (int32 I = 0; I < colony::kTailBones; ++I)
	{
		const auto Slot = static_cast<size_t>(I);
		const FVector Next = Back(At[Slot + 1]);
		const FVector Was = Turn.RotateVector(Before[Slot + 1] - Before[Slot]);
		Turn = (FQuat::FindBetweenVectors(Was, Next - From) * Turn).GetNormalized();
		Tail[I].Transform.SetLocation(From);
		Tail[I].Transform.SetRotation((Turn * Tail[I].Transform.GetRotation()).GetNormalized());
		From = Next;
	}
}

void FMakeHumanHairNode::UpdateInternal(const FAnimationUpdateContext& Context)
{
	FAnimNode_SkeletalControlBase::UpdateInternal(Context);
	DeltaTime = Context.GetDeltaTime();
}

bool FMakeHumanHairNode::IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones)
{
	return !Chains.IsEmpty() && Mode > 0;
}

void FMakeHumanHairNode::InitializeBoneReferences(const FBoneContainer& RequiredBones)
{
	for (TArray<FBoneReference>& Chain : Chains)
	{
		for (FBoneReference& Bone : Chain)
		{
			Bone.Initialize(RequiredBones);
		}
	}
	for (FShape& Shape : Shapes)
	{
		Shape.Bone.Initialize(RequiredBones);
	}
}

namespace
{
	colony::HairVec MhHairVec(const FVector& V) { return {static_cast<float>(V.X), static_cast<float>(V.Y), static_cast<float>(V.Z)}; }
	FVector MhHairFVector(const colony::HairVec& V) { return FVector(V.x, V.y, V.z); }
}

void FMakeHumanHairNode::Setup(const FReferenceSkeleton& Ref)
{
	Chains.Reset();
	Shapes.Reset();
	Strands.reset();
	// The reference pose in component space: the pose the hair was styled and weighted in, lying on the body.
	const TArray<FTransform>& Local = Ref.GetRefBonePose();
	TArray<FTransform> RefCS;
	RefCS.SetNum(Ref.GetNum());
	for (int32 i = 0; i < Ref.GetNum(); ++i)
	{
		const int32 Parent = Ref.GetParentIndex(i);
		RefCS[i] = Parent == INDEX_NONE ? Local[i] : Local[i] * RefCS[Parent];
	}
	const auto Find = [&Ref](const FString& Name) { return Ref.FindBoneIndex(FName(*Name)); };
	// Long scalp hair (mh_common.add_hair_bones: chains down the back, back corners and sides, shared by the long, bob and
	// braid styles), then MakeHuman's ponytail sub-rig (ponytail1 ... under the head). Two bones at least each.
	TArray<TArray<int32>> ChainBones;
	for (int32 c = 1; c < 10; ++c)
	{
		TArray<int32> Bones;
		for (int32 i = 1; i < 12 && Find(FString::Printf(TEXT("hair_c%d_%d"), c, i)) != INDEX_NONE; ++i)
		{
			Bones.Add(Find(FString::Printf(TEXT("hair_c%d_%d"), c, i)));
		}
		if (Bones.Num() >= 2)
		{
			ChainBones.Add(Bones);
		}
	}
	const int32 SheetChains = ChainBones.Num();
	{
		TArray<int32> Bones;
		for (int32 i = 1; i < 12 && Find(FString::Printf(TEXT("ponytail%d"), i)) != INDEX_NONE; ++i)
		{
			Bones.Add(Find(FString::Printf(TEXT("ponytail%d"), i)));
		}
		if (Bones.Num() >= 2)
		{
			ChainBones.Add(Bones);
		}
	}
	const int32 HeadIndex = Find(TEXT("head"));
	const int32 PelvisIndex = Find(TEXT("pelvis"));
	if (ChainBones.IsEmpty() || HeadIndex == INDEX_NONE || PelvisIndex == INDEX_NONE)
	{
		return;
	}
	// The rest shape of each strand: its joints and a tip past the last one (as long as the bone before it).
	std::vector<std::vector<colony::HairVec>> Rest;
	std::vector<colony::HairVec> Roots;
	for (const TArray<int32>& Bones : ChainBones)
	{
		TArray<FBoneReference>& Chain = Chains.AddDefaulted_GetRef();
		std::vector<colony::HairVec>& Points = Rest.emplace_back();
		for (const int32 Bone : Bones)
		{
			Chain.Emplace(Ref.GetBoneName(Bone));
			Points.push_back(MhHairVec(RefCS[Bone].GetLocation()));
		}
		const FVector Last = RefCS[Bones.Last()].GetLocation();
		Points.push_back(MhHairVec(Last + (Last - RefCS[Bones[Bones.Num() - 2]].GetLocation())));
		if (static_cast<int32>(Roots.size()) < SheetChains)
		{
			Roots.push_back(Points.front());
		}
	}
	// The body's bones in the reference pose, and the shapes fitted to them and to the hair lying on them.
	colony::HairBodyBones Body;
	Body.pelvis = MhHairVec(RefCS[PelvisIndex].GetLocation());
	Body.head = MhHairVec(RefCS[HeadIndex].GetLocation());
	const int32 NeckIndex = Find(TEXT("neck_01"));
	Body.hasNeck = NeckIndex != INDEX_NONE;
	if (Body.hasNeck)
	{
		Body.neck = MhHairVec(RefCS[NeckIndex].GetLocation());
	}
	TArray<int32> Spine;
	for (int32 i = 1; i <= 5; ++i)
	{
		const int32 Index = Find(FString::Printf(TEXT("spine_%02d"), i));
		if (Index != INDEX_NONE)
		{
			Spine.Add(Index);
			Body.spine.push_back(MhHairVec(RefCS[Index].GetLocation()));
		}
	}
	const TCHAR* const ArmNames[3][2] = {{TEXT("clavicle_l"), TEXT("clavicle_r")}, {TEXT("upperarm_l"), TEXT("upperarm_r")}, {TEXT("lowerarm_l"), TEXT("lowerarm_r")}};
	int32 Arm[3][2];
	Body.hasArms = true;
	for (int32 j = 0; j < 3; ++j)
	{
		for (int32 Side = 0; Side < 2; ++Side)
		{
			Arm[j][Side] = Find(ArmNames[j][Side]);
			Body.hasArms = Body.hasArms && Arm[j][Side] != INDEX_NONE;
		}
	}
	if (Body.hasArms)
	{
		for (int32 Side = 0; Side < 2; ++Side)
		{
			Body.clavicle[Side] = MhHairVec(RefCS[Arm[0][Side]].GetLocation());
			Body.upperArm[Side] = MhHairVec(RefCS[Arm[1][Side]].GetLocation());
			Body.lowerArm[Side] = MhHairVec(RefCS[Arm[2][Side]].GetLocation());
		}
	}
	const std::vector<colony::HairShape> Fitted = colony::buildHairShapes(Body, Rest);
	for (const colony::HairShape& Fit : Fitted)
	{
		int32 Bone = INDEX_NONE;
		switch (Fit.bone)
		{
		case colony::HairBone::Head: Bone = HeadIndex; break;
		case colony::HairBone::Neck: Bone = NeckIndex; break;
		case colony::HairBone::SpineTop: Bone = Spine.IsEmpty() ? INDEX_NONE : Spine.Last(); break;
		case colony::HairBone::SpineMid: Bone = Spine.IsValidIndex(Body.spineMid) ? Spine[Body.spineMid] : INDEX_NONE; break;
		case colony::HairBone::ClavicleL: Bone = Arm[0][0]; break;
		case colony::HairBone::ClavicleR: Bone = Arm[0][1]; break;
		case colony::HairBone::UpperArmL: Bone = Arm[1][0]; break;
		case colony::HairBone::UpperArmR: Bone = Arm[1][1]; break;
		case colony::HairBone::SpineLow: Bone = Spine.IsEmpty() ? INDEX_NONE : Spine[0]; break;
		case colony::HairBone::Pelvis: Bone = PelvisIndex; break;
		}
		if (Bone == INDEX_NONE)
		{
			continue;
		}
		FShape& Shape = Shapes.AddDefaulted_GetRef();
		Shape.Bone.BoneName = Ref.GetBoneName(Bone);
		Shape.A = RefCS[Bone].InverseTransformPosition(MhHairFVector(Fit.capsule.a));
		Shape.B = RefCS[Bone].InverseTransformPosition(MhHairFVector(Fit.capsule.b));
		Shape.Radius = Fit.capsule.radius;
	}
	Strands.setSheetNeighbours(colony::hairSheetNeighbours(Roots, Body.head, colony::HairVec{0.0f, 0.0f, 1.0f}));
}

void FMakeHumanHairNode::EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms)
{
	const FTransform Component = Output.AnimInstanceProxy->GetComponentTransform();
	const FBoneContainer& Container = Output.Pose.GetPose().GetBoneContainer();
	const float Scale = static_cast<float>(Component.GetMaximumAxisScale());
	// Where the animation puts each strand (component space and world), its bones' transforms kept to turn them after.
	TArray<TArray<FCompactPoseBoneIndex, TInlineAllocator<12>>, TInlineAllocator<8>> Index;
	TArray<TArray<FTransform, TInlineAllocator<12>>, TInlineAllocator<8>> Original;
	Index.SetNum(Chains.Num());
	Original.SetNum(Chains.Num());
	Goals.resize(static_cast<size_t>(Chains.Num()));
	for (int32 c = 0; c < Chains.Num(); ++c)
	{
		for (const FBoneReference& Bone : Chains[c])
		{
			if (!Bone.IsValidToEvaluate(Container))
			{
				break;
			}
			Index[c].Add(Bone.GetCompactPoseIndex(Container));
			Original[c].Add(Output.Pose.GetComponentSpaceTransform(Index[c].Last()));
		}
		if (Index[c].Num() < Chains[c].Num())
		{
			Strands.reset();  // a lower detail level without the hair bones: as animated
			return;
		}
		std::vector<colony::HairVec>& Points = Goals[static_cast<size_t>(c)];
		Points.clear();
		for (const FTransform& T : Original[c])
		{
			Points.push_back(MhHairVec(Component.TransformPosition(T.GetLocation())));
		}
		const int32 N = Original[c].Num();
		const FVector Tip = Original[c][N - 1].GetLocation() * 2.0 - Original[c][N - 2].GetLocation();
		Points.push_back(MhHairVec(Component.TransformPosition(Tip)));
	}
	// The body where it is drawn this frame.
	Capsules.clear();
	for (const FShape& Shape : Shapes)
	{
		if (!Shape.Bone.IsValidToEvaluate(Container))
		{
			continue;
		}
		const FTransform BoneCS = Output.Pose.GetComponentSpaceTransform(Shape.Bone.GetCompactPoseIndex(Container));
		Capsules.push_back({MhHairVec(Component.TransformPosition(BoneCS.TransformPosition(Shape.A))),
			MhHairVec(Component.TransformPosition(BoneCS.TransformPosition(Shape.B))), Shape.Radius * Scale});
	}
	if (Mode >= 2)
	{
		Strands.step(FMath::Max(DeltaTime, 0.0f), Goals, Capsules, Settings);
	}
	else
	{
		Strands.pose(Goals, Capsules, Settings);
	}
	const std::vector<std::vector<colony::HairVec>>& Solved = Strands.points();
	if (Solved.size() != Goals.size())
	{
		return;
	}
	LargestPenetration = FMath::Max(LargestPenetration, colony::hairDeepestPenetration(Solved, Capsules));
	LargestAnimatedPenetration = FMath::Max(LargestAnimatedPenetration, colony::hairDeepestPenetration(Goals, Capsules));
	// Each bone turned from where the animation points it to where its strand now runs, from the root down.
	for (int32 c = 0; c < Chains.Num(); ++c)
	{
		const int32 N = Original[c].Num();
		const std::vector<colony::HairVec>& Q = Solved[static_cast<size_t>(c)];
		FVector Joint = Original[c][0].GetLocation();
		for (int32 k = 0; k < N; ++k)
		{
			const FVector From = Original[c][k].GetLocation();
			const FVector To = k + 1 < N ? Original[c][k + 1].GetLocation() : From * 2.0 - Original[c][k - 1].GetLocation();
			const FVector Animated = To - From;
			const double Length = Animated.Size();
			const FVector Now = Component.InverseTransformPosition(MhHairFVector(Q[static_cast<size_t>(k) + 1])) -
				Component.InverseTransformPosition(MhHairFVector(Q[static_cast<size_t>(k)]));
			const FVector AnimatedDir = Animated.GetSafeNormal();
			const FVector NowDir = Now.GetSafeNormal();
			FTransform Moved = Original[c][k];
			Moved.SetLocation(Joint);
			if (!AnimatedDir.IsNearlyZero() && !NowDir.IsNearlyZero())
			{
				Moved.SetRotation((FQuat::FindBetweenNormals(AnimatedDir, NowDir) * Original[c][k].GetRotation()).GetNormalized());
				Joint += NowDir * Length;
			}
			else
			{
				Joint += Animated;
			}
			OutBoneTransforms.Add(FBoneTransform(Index[c][k], Moved));
		}
	}
	OutBoneTransforms.Sort(FCompareBoneTransformIndex());
}

void FMakeHumanTwistNode::Setup(const FReferenceSkeleton& Ref)
{
	Twists.Reset();
	const auto Has = [&Ref](const FString& Name) { return Ref.FindBoneIndex(FName(*Name)) != INDEX_NONE; };
	for (const TCHAR* S : {TEXT("l"), TEXT("r")})
	{
		const auto Add = [&](const FString& Twist, const FString& Driver, const FString& Along, float Share, bool bCounter)
		{
			if (!Has(Twist) || !Has(Driver) || !Has(Along))
			{
				return;
			}
			FTwist& T = Twists.AddDefaulted_GetRef();
			T.Twist.BoneName = FName(*Twist);
			T.Driver.BoneName = FName(*Driver);
			T.Along.BoneName = FName(*Along);
			T.Share = Share;
			T.bCounter = bCounter;
		};
		// Shares match the weight hats of mh_common.TWIST_BONES: the roll rises evenly from elbow to wrist and from the
		// shoulder (half) to the middle of the upper arm (all).
		Add(FString::Printf(TEXT("lowerarm_twist_01_%s"), S), FString::Printf(TEXT("hand_%s"), S), FString::Printf(TEXT("hand_%s"), S), 0.5f, false);
		Add(FString::Printf(TEXT("lowerarm_twist_02_%s"), S), FString::Printf(TEXT("hand_%s"), S), FString::Printf(TEXT("hand_%s"), S), 1.0f, false);
		Add(FString::Printf(TEXT("upperarm_twist_01_%s"), S), FString::Printf(TEXT("upperarm_%s"), S), FString::Printf(TEXT("lowerarm_%s"), S), 0.5f, true);
	}
}

bool FMakeHumanTwistNode::IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones)
{
	return !Twists.IsEmpty();
}

void FMakeHumanTwistNode::InitializeBoneReferences(const FBoneContainer& RequiredBones)
{
	for (FTwist& T : Twists)
	{
		T.Twist.Initialize(RequiredBones);
		T.Driver.Initialize(RequiredBones);
		T.Along.Initialize(RequiredBones);
	}
}

void FMakeHumanTwistNode::EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms)
{
	const FBoneContainer& Container = Output.Pose.GetPose().GetBoneContainer();
	for (const FTwist& T : Twists)
	{
		if (!T.Twist.IsValidToEvaluate(Container) || !T.Driver.IsValidToEvaluate(Container) || !T.Along.IsValidToEvaluate(Container))
		{
			continue;
		}
		const FCompactPoseBoneIndex TwistI = T.Twist.GetCompactPoseIndex(Container);
		const FCompactPoseBoneIndex DriverI = T.Driver.GetCompactPoseIndex(Container);
		const FCompactPoseBoneIndex AlongI = T.Along.GetCompactPoseIndex(Container);
		const FCompactPoseBoneIndex TwistParent = Container.GetParentBoneIndex(TwistI);
		if (!TwistParent.IsValid())
		{
			continue;
		}
		// The driver's turn since its rest pose, in its parent's frame; the roll is its twist about the limb's line there
		// (the forearm's for the hand, the upper arm's at rest for the upper arm). The rest is bend, left to the joint.
		const FQuat Rest = Container.GetRefPoseTransform(DriverI).GetRotation();
		const FQuat Now = Output.Pose.GetLocalSpaceTransform(DriverI).GetRotation();
		const FQuat Turn = (Now * Rest.Inverse()).GetNormalized();
		const FVector AlongLocal = Container.GetRefPoseTransform(AlongI).GetTranslation().GetSafeNormal();
		if (AlongLocal.IsNearlyZero())
		{
			continue;
		}
		// The line in the twist bone's parent frame: the forearm's own (a follower sits on the driver's parent) or the
		// upper arm's own (a counter sits on the driver itself).
		const FVector Axis = T.bCounter ? Rest.RotateVector(AlongLocal) : AlongLocal;
		float Roll = static_cast<float>(Turn.GetTwistAngle(Axis));
		Roll = FMath::Clamp(Roll, -FMath::DegreesToRadians(160.0f), FMath::DegreesToRadians(160.0f));
		LargestRoll = FMath::Max(LargestRoll, FMath::Abs(FMath::RadiansToDegrees(Roll)));
		const FQuat Share = T.bCounter ? FQuat(AlongLocal, -T.Share * Roll) : FQuat(AlongLocal, T.Share * Roll);
		FTransform Local = Output.Pose.GetLocalSpaceTransform(TwistI);
		Local.SetRotation((Share * Container.GetRefPoseTransform(TwistI).GetRotation()).GetNormalized());
		OutBoneTransforms.Add(FBoneTransform(TwistI, Local * Output.Pose.GetComponentSpaceTransform(TwistParent)));
	}
	OutBoneTransforms.Sort(FCompareBoneTransformIndex());
}

void FMakeHumanSuitNode::InitializeBoneReferences(const FBoneContainer& RequiredBones)
{
	Root.Initialize(RequiredBones);
	Neck.Initialize(RequiredBones);
	Head.Initialize(RequiredBones);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		Upper[Side].Initialize(RequiredBones);
		Lower[Side].Initialize(RequiredBones);
		Hand[Side].Initialize(RequiredBones);
		Thigh[Side].Initialize(RequiredBones);
		Calf[Side].Initialize(RequiredBones);
		Foot[Side].Initialize(RequiredBones);
		Ball[Side].Initialize(RequiredBones);
		for (FBoneReference(&Finger)[3] : Fingers[Side])
		{
			for (FBoneReference& Joint : Finger)
			{
				Joint.Initialize(RequiredBones);
			}
		}
	}
}

void FMakeHumanSuitNode::SetRest(const FReferenceSkeleton& Skeleton)
{
	int32 Found = 0;
	RestFootZ = RestBallZ = RestHipZ = 0.0;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const int32 FootBone = Skeleton.FindBoneIndex(Foot[Side].BoneName);
		const int32 BallBone = Skeleton.FindBoneIndex(Ball[Side].BoneName);
		const int32 ThighBone = Skeleton.FindBoneIndex(Thigh[Side].BoneName);
		if (FootBone == INDEX_NONE || BallBone == INDEX_NONE || ThighBone == INDEX_NONE)
		{
			continue;
		}
		const FTransform FootRest = FAnimationRuntime::GetComponentSpaceTransformRefPose(Skeleton, FootBone);
		const FTransform BallRest = FAnimationRuntime::GetComponentSpaceTransformRefPose(Skeleton, BallBone);
		const FTransform ThighRest = FAnimationRuntime::GetComponentSpaceTransformRefPose(Skeleton, ThighBone);
		RestFoot[Side] = FootRest.GetRotation();
		RestBall[Side] = BallRest.GetRotation();
		RestFootZ += 0.5 * FootRest.GetLocation().Z;
		RestBallZ += 0.5 * BallRest.GetLocation().Z;
		RestThigh[Side] = ThighRest.GetRotation();
		RestHipZ += 0.5 * ThighRest.GetLocation().Z;
		++Found;
	}
	bRest = Found == 2 && RestHipZ > 1.0;
}

namespace
{
	/** How far from the middle joint of the front toes their claws reach (cm; tools/harpy/legs.py). */
	constexpr double MakeHumanHarpyToesCm = 32.0;

	/** The turn that brings a foot's nose from its pitch now to `To` (radians, up is more), about its own side axis. */
	FQuat MakeHumanPitchTo(const FQuat& Turned, double To)
	{
		const double Now = FMath::Asin(FMath::Clamp(Turned.GetAxisY().Z, -1.0, 1.0));
		return FQuat(Turned.GetAxisX(), To - Now);
	}

	/** A bone made longer along `Along` (component space), which is one of its own axes, its thickness kept. */
	void MakeHumanStretchAlong(FTransform& Bone, const FVector& Along, double Times)
	{
		const FVector Local = Bone.GetRotation().UnrotateVector(Along).GetAbs();
		FVector Scale = Bone.GetScale3D();
		Scale[Local.X >= Local.Y && Local.X >= Local.Z ? 0 : (Local.Y >= Local.Z ? 1 : 2)] *= Times;
		Bone.SetScale3D(Scale);
	}

	/** The turn that keeps a limb hanging from a joint at least `ClearDegrees` out from the body: all of it for one hanging
	 *  straight down, none for one held out level or raised. */
	FQuat MakeHumanKeepClear(const FVector& Limb, const FVector& Outward, const FVector& Down, float ClearDegrees)
	{
		const FVector Along = Limb.GetSafeNormal();
		const double Hanging = FVector::DotProduct(Along, Down);
		if (ClearDegrees <= 0.0f || Hanging <= 0.0 || Along.IsNearlyZero())
		{
			return FQuat::Identity;
		}
		const double Now = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FVector::DotProduct(Along, Outward), -1.0, 1.0)));
		const double Turn = ClearDegrees * FMath::SmoothStep(0.0, 0.7, Hanging) - Now;
		const FVector Axis = FVector::CrossProduct(Along, Outward).GetSafeNormal();
		return Turn <= 0.0 || Axis.IsNearlyZero() ? FQuat::Identity : FQuat(Axis, FMath::DegreesToRadians(FMath::Min(Turn, 45.0)));
	}
}

bool FMakeHumanSuitNode::IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones)
{
	if ((!Suit.changes() && !HasLengths() && !Build.changes() && !bHarpyFeet && HeadSize == 1.0f && NeckSize == 1.0f) || !Root.IsValidToEvaluate(RequiredBones))
	{
		return false;
	}
	for (int32 Side = 0; Side < 2; ++Side)
	{
		if (!Upper[Side].IsValidToEvaluate(RequiredBones) || !Lower[Side].IsValidToEvaluate(RequiredBones) || !Hand[Side].IsValidToEvaluate(RequiredBones) ||
			!Thigh[Side].IsValidToEvaluate(RequiredBones) || !Calf[Side].IsValidToEvaluate(RequiredBones) || !Foot[Side].IsValidToEvaluate(RequiredBones))
		{
			return false;
		}
	}
	return true;
}

void FMakeHumanSuitNode::FitLegs(const FTransform& ClipFootL, const FTransform& ClipFootR, const FTransform& ClipBallL, const FTransform& ClipBallR,
								 FTransform (&LegT)[2][3], FTransform (&BallT)[2], FVector& Lift) const
{
	const FTransform* const ClipFoot[2] = {&ClipFootL, &ClipFootR};
	const FTransform* const ClipBall[2] = {&ClipBallL, &ClipBallR};
	const double Heel = bHarpyFeet ? 100.0 * Suit.sole : 0.0;
	const FVector Sole(0.0, 0.0, bHarpyFeet ? 0.0 : 100.0 * Suit.sole);  // a boot's sole is under the whole foot
	// Full while the body stands, walks or runs; gone by the time it sits or lies, where the hips rest on something.
	const double HipZ = 0.5 * (LegT[0][0].GetLocation().Z + LegT[1][0].GetLocation().Z);
	const double Standing = FMath::SmoothStep(0.62, 0.85, HipZ / RestHipZ) * (1.0 - Aloft);
	Lift.Z = Sole.Z + (Lift.Z - Sole.Z) * Standing;
	// The foot turned as the clip has it, but no steeper than its own claws let it; its goal is the clip's own ankle, the heel's
	// height above that, and behind the toes it rolls over.
	FQuat FootTurn[2];
	FVector Goal[2];
	double Drop = 0.0;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FVector Ankle = ClipFoot[Side]->GetLocation();
		FootTurn[Side] = ClipFoot[Side]->GetRotation() * RestFoot[Side].Inverse();
		if (bHarpyFeet)
		{
			const double Most = FMath::Asin(FMath::Clamp((Ankle.Z - RestFootZ) / ClawBehindCm, 0.0, 1.0));
			if (FMath::Asin(FMath::Clamp(FootTurn[Side].GetAxisY().Z, -1.0, 1.0)) > Most)
			{
				FootTurn[Side] = FQuat::Slerp(FootTurn[Side], MakeHumanPitchTo(FootTurn[Side], Most) * FootTurn[Side], Standing);
			}
		}
		const FVector Nose = FootTurn[Side].GetAxisY();
		Goal[Side] = Ankle + Sole + FootTurn[Side].GetAxisZ() * Heel;
		if (Nose.Z < 0.0)
		{
			Goal[Side] += (Nose.GetSafeNormal2D() - Nose) * static_cast<double>(ToesForwardCm);
		}
		const FVector Hip = LegT[Side][0].GetLocation() + Lift;
		const double Long = 0.998 * (FVector::Dist(LegT[Side][0].GetLocation(), LegT[Side][1].GetLocation()) + FVector::Dist(LegT[Side][1].GetLocation(), LegT[Side][2].GetLocation()));
		const double Down = FMath::Sqrt(FMath::Max(0.0, Long * Long - FVector::DistSquared2D(Hip, Goal[Side])));
		Drop = FMath::Max(Drop, Hip.Z - Goal[Side].Z - Down);
	}
	Lift.Z -= Drop * Standing;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FVector Hip = LegT[Side][0].GetLocation();
		const FVector Knee = LegT[Side][1].GetLocation();
		const FVector Ankle = LegT[Side][2].GetLocation();
		const double ThighCm = FVector::Dist(Hip, Knee);
		const double ShinCm = FVector::Dist(Knee, Ankle);
		// Everything here is before the lift, which the caller adds to every bone.
		const FVector To = FMath::Lerp(Ankle, Goal[Side] - Lift, Standing) - Hip;
		if (ThighCm > 1.0 && ShinCm > 1.0 && To.SizeSquared() > 1.0)
		{
			const FVector Dir = To.GetUnsafeNormal();
			const double Reach = FMath::Clamp(To.Size(), FMath::Abs(ThighCm - ShinCm) + 1.0, ThighCm + ShinCm - 0.05);
			// The knee keeps the side it bends to in the clip; a straight one bends the way the thigh faces.
			const FVector Line = (Ankle - Hip).GetSafeNormal(UE_SMALL_NUMBER, Dir);
			FVector Pole = Knee - Hip - Line * FVector::DotProduct(Knee - Hip, Line);
			Pole += (LegT[Side][0].GetRotation() * RestThigh[Side].Inverse()).GetAxisY() * 2.0;
			Pole = (Pole - Dir * FVector::DotProduct(Pole, Dir)).GetSafeNormal(UE_SMALL_NUMBER, FVector::YAxisVector);
			const double CosA = FMath::Clamp((ThighCm * ThighCm + Reach * Reach - ShinCm * ShinCm) / (2.0 * ThighCm * Reach), -1.0, 1.0);
			const FVector NewKnee = Hip + (Dir * CosA + Pole * FMath::Sqrt(1.0 - CosA * CosA)) * ThighCm;
			const FVector NewAnkle = Hip + Dir * Reach;
			const FQuat ThighTurn = FQuat::FindBetweenVectors(Knee - Hip, NewKnee - Hip);
			const FQuat CalfTurn = FQuat::FindBetweenVectors(Ankle - Knee, NewAnkle - NewKnee);
			LegT[Side][0].SetRotation((ThighTurn * LegT[Side][0].GetRotation()).GetNormalized());
			LegT[Side][1].SetRotation((CalfTurn * LegT[Side][1].GetRotation()).GetNormalized());
			LegT[Side][1].SetLocation(NewKnee);
			LegT[Side][2].SetLocation(NewAnkle);
		}
		// The toes turn as the clip has them round their own joint, which a raised foot carries lower and further ahead.
		const FQuat FootBefore = ClipFoot[Side]->GetRotation() * RestFoot[Side].Inverse();
		const FQuat Tilted = FootTurn[Side] * FootBefore.Inverse();
		const FVector Joint(0.0, -static_cast<double>(ToesForwardCm), Heel);
		LegT[Side][2].SetRotation((FootTurn[Side] * RestFoot[Side]).GetNormalized());
		const FVector ToBall = Tilted.RotateVector(ClipBall[Side]->GetLocation() - ClipFoot[Side]->GetLocation());
		FQuat BallTurn = Tilted * ClipBall[Side]->GetRotation() * RestBall[Side].Inverse();
		const FVector BallJoint = LegT[Side][2].GetLocation() + ToBall - FootTurn[Side].RotateVector(Joint);
		if (bHarpyFeet)
		{
			const double Least = -FMath::Asin(FMath::Clamp((BallJoint.Z + Lift.Z - RestBallZ) / MakeHumanHarpyToesCm, 0.0, 1.0));
			if (FMath::Asin(FMath::Clamp(BallTurn.GetAxisY().Z, -1.0, 1.0)) < Least)
			{
				BallTurn = FQuat::Slerp(BallTurn, MakeHumanPitchTo(BallTurn, Least) * BallTurn, Standing);
			}
		}
		BallT[Side] = *ClipBall[Side];
		BallT[Side].SetRotation((BallTurn * RestBall[Side]).GetNormalized());
		BallT[Side].SetLocation(BallJoint + BallTurn.RotateVector(Joint));
	}
}

void FMakeHumanSuitNode::EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms)
{
	const FBoneContainer& Container = Output.Pose.GetPose().GetBoneContainer();
	const auto Pose = [&Output, &Container](const FBoneReference& Bone) { return Output.Pose.GetComponentSpaceTransform(Bone.GetCompactPoseIndex(Container)); };
	FVector Lift(0.0, 0.0, 100.0 * Suit.sole);
	const FVector HipsApart = Pose(Thigh[0]).GetLocation() - Pose(Thigh[1]).GetLocation();
	const FVector HipsOut = HipsApart.GetSafeNormal() * (100.0 * (Suit.leg + Build.leg));
	// Longer legs: each joint further along its bone, in whatever pose; the hips then go up until the lower foot is back at
	// its height (nothing for legs that lie flat).
	FTransform LegT[2][3];
	FTransform BallT[2];
	const bool bLegs = FitsLegs() || Build.changes();
	const bool bBalls = FitsLegs() && bRest && Ball[0].IsValidToEvaluate(Container) && Ball[1].IsValidToEvaluate(Container);
	if (bLegs)
	{
		double Before = TNumericLimits<double>::Max();
		double After = TNumericLimits<double>::Max();
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const FTransform T = Pose(Thigh[Side]);
			const FTransform C = Pose(Calf[Side]);
			const FTransform F = Pose(Foot[Side]);
			LegT[Side][0] = T;
			LegT[Side][1] = C;
			LegT[Side][2] = F;
			LegT[Side][1].SetLocation(T.GetLocation() + (C.GetLocation() - T.GetLocation()) * LegLength);
			LegT[Side][2].SetLocation(LegT[Side][1].GetLocation() + (F.GetLocation() - C.GetLocation()) * (LegLength * ShinLength));
			MakeHumanStretchAlong(LegT[Side][0], C.GetLocation() - T.GetLocation(), LegLength);
			MakeHumanStretchAlong(LegT[Side][1], F.GetLocation() - C.GetLocation(), LegLength * ShinLength);
			Before = FMath::Min(Before, F.GetLocation().Z);
			After = FMath::Min(After, LegT[Side][2].GetLocation().Z);
		}
		Lift.Z += Before - After;
	}
	if (bBalls)
	{
		FitLegs(Pose(Foot[0]), Pose(Foot[1]), Pose(Ball[0]), Pose(Ball[1]), LegT, BallT, Lift);
	}
	Lift *= 1.0 - Aloft;  // the flight pose has the hips as high as these legs and heels want them
	FTransform RootT = Pose(Root);
	RootT.AddToTranslation(Lift);
	OutBoneTransforms.Add(FBoneTransform(Root.GetCompactPoseIndex(Container), RootT));
	// A bigger head on a thicker neck: the head about its own joint, with all that hangs on it; the neck only across its length, so
	// that joint stays where it is and the throat widens into the head without a step.
	if ((HeadSize != 1.0f || NeckSize != 1.0f) && Neck.IsValidToEvaluate(Container) && Head.IsValidToEvaluate(Container))
	{
		FTransform NeckT = Pose(Neck);
		FTransform HeadT = Pose(Head);
		const FVector Along = HeadT.GetLocation() - NeckT.GetLocation();
		NeckT.SetScale3D(NeckT.GetScale3D() * NeckSize);
		MakeHumanStretchAlong(NeckT, Along, 1.0 / NeckSize);
		HeadT.SetScale3D(HeadT.GetScale3D() * HeadSize);
		NeckT.AddToTranslation(Lift);
		HeadT.AddToTranslation(Lift);
		OutBoneTransforms.Add(FBoneTransform(Neck.GetCompactPoseIndex(Container), NeckT));
		OutBoneTransforms.Add(FBoneTransform(Head.GetCompactPoseIndex(Container), HeadT));
	}
	// Outward is the line from the right joint to the left one, so it turns with the chest and the hips in any pose.
	const FVector ShouldersOut = (Pose(Upper[0]).GetLocation() - Pose(Upper[1]).GetLocation()).GetSafeNormal() * (100.0 * (Suit.arm + Build.arm));
	const FVector BodyDown = ((Pose(Thigh[0]).GetLocation() + Pose(Thigh[1]).GetLocation()) - (Pose(Upper[0]).GetLocation() + Pose(Upper[1]).GetLocation())).GetSafeNormal();
	const FVector ArmsApart = (Pose(Upper[0]).GetLocation() - Pose(Upper[1]).GetLocation()).GetSafeNormal();
	const FVector LegsApart = (Pose(Thigh[0]).GetLocation() - Pose(Thigh[1]).GetLocation()).GetSafeNormal();
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const double Sign = Side == 0 ? 1.0 : -1.0;
		const FTransform UpperNow = Pose(Upper[Side]);
		FTransform UpperT = UpperNow;
		UpperT.AddToTranslation(Lift + ShouldersOut * Sign);
		FTransform LowerT = Pose(Lower[Side]);
		const FVector UpperAlong = LowerT.GetLocation() - UpperNow.GetLocation();
		const FVector LowerAlong = Pose(Hand[Side]).GetLocation() - LowerT.GetLocation();
		LowerT.SetLocation(UpperT.GetLocation() + (LowerT.GetLocation() - UpperNow.GetLocation()) * (Suit.armLength * ArmLength));
		FTransform HandT = Pose(Hand[Side]);
		HandT.SetLocation(UpperT.GetLocation() + (HandT.GetLocation() - UpperNow.GetLocation()) * (Suit.armLength * ArmLength));
		if (ArmLength != 1.0f)
		{
			MakeHumanStretchAlong(UpperT, UpperAlong, ArmLength);
			MakeHumanStretchAlong(LowerT, LowerAlong, ArmLength);
		}
		HandT.SetScale3D(HandT.GetScale3D() * (Suit.hand * Build.hand));
		// A wide flank pushes a hanging arm out; the forearm comes most of the way back, so the hand stays near the hip. (A hand
		// that holds something is put back on its grip by the arm solver after this.)
		const FQuat ArmTurn = MakeHumanKeepClear(LowerT.GetLocation() - UpperT.GetLocation(), ArmsApart * Sign, BodyDown, Build.armClear);
		if (!ArmTurn.IsIdentity())
		{
			const FQuat Forearm = FQuat::Slerp(FQuat::Identity, ArmTurn, 0.35);
			const FVector Reach = HandT.GetLocation() - LowerT.GetLocation();
			LowerT.SetLocation(UpperT.GetLocation() + ArmTurn.RotateVector(LowerT.GetLocation() - UpperT.GetLocation()));
			HandT.SetLocation(LowerT.GetLocation() + Forearm.RotateVector(Reach));
			UpperT.SetRotation((ArmTurn * UpperT.GetRotation()).GetNormalized());
			LowerT.SetRotation((Forearm * LowerT.GetRotation()).GetNormalized());
			HandT.SetRotation((Forearm * HandT.GetRotation()).GetNormalized());
		}
		FTransform ThighT = bLegs ? LegT[Side][0] : Pose(Thigh[Side]);
		ThighT.AddToTranslation(Lift + HipsOut * Sign);
		OutBoneTransforms.Add(FBoneTransform(Upper[Side].GetCompactPoseIndex(Container), UpperT));
		OutBoneTransforms.Add(FBoneTransform(Lower[Side].GetCompactPoseIndex(Container), LowerT));
		OutBoneTransforms.Add(FBoneTransform(Hand[Side].GetCompactPoseIndex(Container), HandT));
		if (Build.finger != 1.0f)
		{
			for (const FBoneReference(&Finger)[3] : Fingers[Side])
			{
				if (!Finger[0].IsValidToEvaluate(Container) || !Finger[1].IsValidToEvaluate(Container) || !Finger[2].IsValidToEvaluate(Container))
				{
					continue;  // a far body has no fingers
				}
				FTransform Above = Pose(Hand[Side]);
				FTransform AboveNow = HandT;
				for (int32 Joint = 0; Joint < 3; ++Joint)
				{
					const FTransform Here = Pose(Finger[Joint]);
					FTransform Local = Here.GetRelativeTransform(Above);
					if (Joint > 0)
					{
						Local.ScaleTranslation(static_cast<double>(Build.finger));
					}
					AboveNow = Local * AboveNow;
					Above = Here;
					OutBoneTransforms.Add(FBoneTransform(Finger[Joint].GetCompactPoseIndex(Container), AboveNow));
				}
			}
		}
		if (bLegs)
		{
			LegT[Side][1].AddToTranslation(Lift + HipsOut * Sign);
			LegT[Side][2].AddToTranslation(Lift + HipsOut * Sign);
			const FVector ToBall = BallT[Side].GetLocation() + Lift + HipsOut * Sign - LegT[Side][2].GetLocation();
			LegT[Side][2].SetScale3D(LegT[Side][2].GetScale3D() * Build.foot);
			// Thick thighs stand a little apart: the whole leg turns out from the hip, the foot stays flat.
			const FQuat LegTurn = MakeHumanKeepClear(LegT[Side][1].GetLocation() - ThighT.GetLocation(), LegsApart * Sign, BodyDown, Build.legClear);
			if (!LegTurn.IsIdentity())
			{
				for (int32 Part = 1; Part < 3; ++Part)
				{
					LegT[Side][Part].SetLocation(ThighT.GetLocation() + LegTurn.RotateVector(LegT[Side][Part].GetLocation() - ThighT.GetLocation()));
				}
				LegT[Side][1].SetRotation((LegTurn * LegT[Side][1].GetRotation()).GetNormalized());
				ThighT.SetRotation((LegTurn * ThighT.GetRotation()).GetNormalized());
			}
			OutBoneTransforms.Add(FBoneTransform(Calf[Side].GetCompactPoseIndex(Container), LegT[Side][1]));
			OutBoneTransforms.Add(FBoneTransform(Foot[Side].GetCompactPoseIndex(Container), LegT[Side][2]));
			if (bBalls)
			{
				// The toes stay on their foot, wherever the hip's turn took it and whatever its size.
				BallT[Side].SetLocation(LegT[Side][2].GetLocation() + ToBall * static_cast<double>(Build.foot));
				BallT[Side].SetScale3D(BallT[Side].GetScale3D() * Build.foot);
				OutBoneTransforms.Add(FBoneTransform(Ball[Side].GetCompactPoseIndex(Container), BallT[Side]));
			}
		}
		OutBoneTransforms.Add(FBoneTransform(Thigh[Side].GetCompactPoseIndex(Container), ThighT));
	}
	OutBoneTransforms.Sort(FCompareBoneTransformIndex());
}

void FMakeHumanArmsAsideNode::InitializeBoneReferences(const FBoneContainer& RequiredBones)
{
	Rider.Initialize(RequiredBones);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		Upper[Side].Initialize(RequiredBones);
		Lower[Side].Initialize(RequiredBones);
		Hand[Side].Initialize(RequiredBones);
	}
}

bool FMakeHumanArmsAsideNode::IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones)
{
	if (Bars.Num() == 0 || !Rider.IsValidToEvaluate(RequiredBones))
	{
		return false;
	}
	for (int32 Side = 0; Side < 2; ++Side)
	{
		if (!Upper[Side].IsValidToEvaluate(RequiredBones) || !Lower[Side].IsValidToEvaluate(RequiredBones) || !Hand[Side].IsValidToEvaluate(RequiredBones))
		{
			return false;
		}
	}
	return true;
}

void FMakeHumanArmsAsideNode::EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms)
{
	const FBoneContainer& Container = Output.Pose.GetPose().GetBoneContainer();
	const auto Pose = [&Output, &Container](const FBoneReference& Bone) { return Output.Pose.GetComponentSpaceTransform(Bone.GetCompactPoseIndex(Container)); };
	const auto ToPlain = [](const FVector& V) { return colony::arm::V3{V.X, V.Y, V.Z}; };
	const auto FromPlain = [](const colony::arm::V3& V) { return FVector(V.x, V.y, V.z); };
	const FTransform Chest = Pose(Rider);
	std::vector<colony::carrypose::Limb> Limbs;
	Limbs.reserve(static_cast<size_t>(Bars.Num()));
	for (const FMakeHumanArmBar& Bar : Bars)
	{
		Limbs.push_back({ToPlain(Chest.TransformPosition(Bar.A)), ToPlain(Chest.TransformPosition(Bar.B)), Bar.Room});
	}
	const FTransform UpperNow[2] = {Pose(Upper[0]), Pose(Upper[1])};
	const FVector Across = (UpperNow[0].GetLocation() - UpperNow[1].GetLocation()).GetSafeNormal();
	const FVector Front = Chest.TransformVectorNoScale(Ahead).GetSafeNormal();
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FTransform LowerNow = Pose(Lower[Side]);
		const FTransform HandNow = Pose(Hand[Side]);
		const FVector Shoulder = UpperNow[Side].GetLocation();
		const FVector Aside = (Across * (Side == 0 ? 1.0 : -1.0) + Front * 0.6).GetSafeNormal();
		const colony::carrypose::ArmAside Moved = colony::carrypose::armAside(ToPlain(Shoulder), ToPlain(LowerNow.GetLocation()), ToPlain(HandNow.GetLocation()),
			ToPlain(Aside), Limbs);
		if (Moved.degrees < 0.01)
		{
			continue;
		}
		// The whole arm as one piece about the shoulder.
		const FQuat Turn = FQuat::FindBetweenNormals((LowerNow.GetLocation() - Shoulder).GetSafeNormal(), (FromPlain(Moved.elbow) - Shoulder).GetSafeNormal());
		const auto Turned = [&Turn, &Shoulder](const FTransform& Was)
		{
			FTransform Now = Was;
			Now.SetLocation(Shoulder + Turn.RotateVector(Was.GetLocation() - Shoulder));
			Now.SetRotation((Turn * Was.GetRotation()).GetNormalized());
			return Now;
		};
		OutBoneTransforms.Add(FBoneTransform(Upper[Side].GetCompactPoseIndex(Container), Turned(UpperNow[Side])));
		OutBoneTransforms.Add(FBoneTransform(Lower[Side].GetCompactPoseIndex(Container), Turned(LowerNow)));
		OutBoneTransforms.Add(FBoneTransform(Hand[Side].GetCompactPoseIndex(Container), Turned(HandNow)));
	}
	OutBoneTransforms.Sort(FCompareBoneTransformIndex());
}

void FMakeHumanNeckNode::InitializeBoneReferences(const FBoneContainer& RequiredBones)
{
	Neck.Initialize(RequiredBones);
	Head.Initialize(RequiredBones);
}

bool FMakeHumanNeckNode::IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones)
{
	return FMath::Abs(Nod) + FMath::Abs(Aside) > 0.05f && Neck.IsValidToEvaluate(RequiredBones) && Head.IsValidToEvaluate(RequiredBones);
}

void FMakeHumanNeckNode::EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms)
{
	const FBoneContainer& Container = Output.Pose.GetPose().GetBoneContainer();
	const FCompactPoseBoneIndex NeckAt = Neck.GetCompactPoseIndex(Container);
	const FCompactPoseBoneIndex HeadAt = Head.GetCompactPoseIndex(Container);
	const FTransform N = Output.Pose.GetComponentSpaceTransform(NeckAt);
	const FTransform H = Output.Pose.GetComponentSpaceTransform(HeadAt);
	// From up towards ahead, and from up towards the right: a turn about the two's cross product, whichever hand they are of.
	const FQuat Half = FQuat(FVector::CrossProduct(Up, Right).GetSafeNormal(), FMath::DegreesToRadians(Aside * 0.5f)) *
		FQuat(FVector::CrossProduct(Up, Forward).GetSafeNormal(), FMath::DegreesToRadians(Nod * 0.5f));
	FTransform NewNeck = N;
	NewNeck.SetRotation((Half * N.GetRotation()).GetNormalized());
	FTransform NewHead = H;
	NewHead.SetLocation(N.GetLocation() + Half.RotateVector(H.GetLocation() - N.GetLocation()));
	NewHead.SetRotation((Half * Half * H.GetRotation()).GetNormalized());
	OutBoneTransforms.Add(FBoneTransform(NeckAt, NewNeck));
	OutBoneTransforms.Add(FBoneTransform(HeadAt, NewHead));
}

bool FMakeHumanLimpArmNode::IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones)
{
	return Alpha[0] > 0.0f || Alpha[1] > 0.0f;
}

void FMakeHumanLimpArmNode::EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms)
{
	const FBoneContainer& Container = Output.Pose.GetPose().GetBoneContainer();
	const float Dt = FMath::Clamp(DeltaTime, 0.0f, 0.05f);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		if (Alpha[Side] <= 0.0f)
		{
			Swing[Side] = FVector::ZeroVector;
			continue;
		}
		const TCHAR* S = Side == 0 ? TEXT("l") : TEXT("r");
		FBoneReference Upper, Lower, Hand;
		Upper.BoneName = FName(*FString::Printf(TEXT("upperarm_%s"), S));
		Lower.BoneName = FName(*FString::Printf(TEXT("lowerarm_%s"), S));
		Hand.BoneName = FName(*FString::Printf(TEXT("hand_%s"), S));
		if (!Upper.Initialize(Container) || !Lower.Initialize(Container) || !Hand.Initialize(Container) || !Upper.IsValidToEvaluate(Container) ||
			!Lower.IsValidToEvaluate(Container) || !Hand.IsValidToEvaluate(Container))
		{
			continue;
		}
		const FCompactPoseBoneIndex Ui = Upper.GetCompactPoseIndex(Container);
		const FCompactPoseBoneIndex Li = Lower.GetCompactPoseIndex(Container);
		const FCompactPoseBoneIndex Hi = Hand.GetCompactPoseIndex(Container);
		const FTransform U = Output.Pose.GetComponentSpaceTransform(Ui);
		const FTransform L = Output.Pose.GetComponentSpaceTransform(Li);
		const FTransform H = Output.Pose.GetComponentSpaceTransform(Hi);
		const FVector Animated = (L.GetLocation() - U.GetLocation()).GetSafeNormal();
		if (Animated.IsNearlyZero())
		{
			continue;
		}
		// Down, a little out from the body and a little forward of the hip.
		FVector Out = FVector(U.GetLocation().X, U.GetLocation().Y, 0.0f).GetSafeNormal();
		const FVector Target = (FVector(0.0f, 0.0f, -1.0f) + Out * 0.12f).GetSafeNormal();
		if (Swing[Side].IsNearlyZero())
		{
			Swing[Side] = Animated;
			SwingSpeed[Side] = FVector::ZeroVector;
		}
		// A pendulum: pulled to hang, damped, so a turn or a stop swings it a little.
		const int32 Steps = FMath::Max(1, FMath::CeilToInt32(Dt / 0.008f));
		for (int32 I = 0; I < Steps; ++I)
		{
			const float H8 = Dt / Steps;
			SwingSpeed[Side] += ((Target - Swing[Side]) * 60.0f - SwingSpeed[Side] * 7.0f) * H8;
			Swing[Side] = (Swing[Side] + SwingSpeed[Side] * H8).GetSafeNormal();
		}
		const FVector Dir = FMath::Lerp(Animated, Swing[Side], Alpha[Side]).GetSafeNormal();
		const FQuat Turn = FQuat::FindBetweenNormals(Animated, Dir);
		const float UpperLength = FVector::Dist(U.GetLocation(), L.GetLocation());
		const float LowerLength = FVector::Dist(L.GetLocation(), H.GetLocation());
		FTransform NewU = U;
		NewU.SetRotation((Turn * U.GetRotation()).GetNormalized());
		// The forearm straightens onto the same line (a broken arm has no muscle to bend it).
		const FVector ForeNow = Turn.RotateVector((H.GetLocation() - L.GetLocation()).GetSafeNormal());
		const FQuat Straighten = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(ForeNow, Dir), Alpha[Side]);
		FTransform NewL = L;
		NewL.SetLocation(U.GetLocation() + Dir * UpperLength);
		NewL.SetRotation((Straighten * Turn * L.GetRotation()).GetNormalized());
		const FVector Fore = (Straighten * Turn).RotateVector((H.GetLocation() - L.GetLocation()).GetSafeNormal());
		FTransform NewH = H;
		NewH.SetLocation(NewL.GetLocation() + Fore * LowerLength);
		NewH.SetRotation((Straighten * Turn * H.GetRotation()).GetNormalized());
		OutBoneTransforms.Add(FBoneTransform(Ui, NewU));
		OutBoneTransforms.Add(FBoneTransform(Li, NewL));
		OutBoneTransforms.Add(FBoneTransform(Hi, NewH));
	}
	OutBoneTransforms.Sort(FCompareBoneTransformIndex());
}

bool FMakeHumanSeverNode::IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones)
{
	return !Names.IsEmpty() || bHideHead;
}

void FMakeHumanSeverNode::EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms)
{
	const FBoneContainer& Container = Output.Pose.GetPose().GetBoneContainer();
	TArray<FCompactPoseBoneIndex, TInlineAllocator<12>> Cut;
	for (const FName& Name : Names)
	{
		FBoneReference Bone;
		Bone.BoneName = Name;
		if (Bone.Initialize(Container) && Bone.IsValidToEvaluate(Container))
		{
			Cut.Add(Bone.GetCompactPoseIndex(Container));
		}
	}
	// The first-person head: folded to a point at the top of the neck (not a cut: no flat stump), with all on it.
	FBoneReference Head;
	Head.BoneName = TEXT("head");
	if (bHideHead && !Names.Contains(Head.BoneName) && Head.Initialize(Container) && Head.IsValidToEvaluate(Container))
	{
		const FCompactPoseBoneIndex HeadI = Head.GetCompactPoseIndex(Container);
		bool bUnderCut = false;
		for (const FCompactPoseBoneIndex Other : Cut)
		{
			bUnderCut = bUnderCut || Container.BoneIsChildOf(HeadI, Other);
		}
		const FTransform HeadPose = Output.Pose.GetComponentSpaceTransform(HeadI);
		const FTransform Folded(HeadPose.GetRotation(), HeadPose.GetTranslation(), FVector(GoreCut::Flat));
		for (FCompactPoseBoneIndex Below(HeadI.GetInt()); !bUnderCut && Below.GetInt() < Container.GetCompactPoseNumBones(); ++Below)
		{
			if (Below == HeadI || Container.BoneIsChildOf(Below, HeadI))
			{
				OutBoneTransforms.Add(FBoneTransform(Below, Folded));
			}
		}
	}
	for (const FCompactPoseBoneIndex Index : Cut)
	{
		// A bone under another cut is folded with it already.
		bool bUnderAnother = false;
		for (const FCompactPoseBoneIndex Other : Cut)
		{
			bUnderAnother = bUnderAnother || (Other != Index && Container.BoneIsChildOf(Index, Other));
		}
		if (bUnderAnother)
		{
			continue;
		}
		// A clean cut (GoreCut.h): the bone straightened onto its parent and flattened across the limb at the joint, so
		// the stump keeps its width and ends flat under its cap; everything below it folds into the middle of the cut.
		// Where that can't be done the bone folds to a point as before.
		const FCompactPoseBoneIndex Parent = Container.GetParentBoneIndex(Index);
		const FMeshPoseBoneIndex MeshIndex = Container.MakeMeshPoseIndex(Index);
		FTransform CutPose = Output.Pose.GetComponentSpaceTransform(Index);
		bool bFlat = false;
		if (Parent.IsValid() && MeshIndex.IsValid() && MeshIndex.GetInt() < Container.GetReferenceSkeleton().GetNum())
		{
			const FReferenceSkeleton& Ref = Container.GetReferenceSkeleton();
			bFlat = GoreCut::FlattenCut(Output.Pose.GetComponentSpaceTransform(Parent), Ref.GetRefBonePose()[MeshIndex.GetInt()],
				GoreCut::AxisLocal(Ref, MeshIndex.GetInt()), CutPose);
		}
		if (!bFlat)
		{
			CutPose.SetScale3D(FVector(GoreCut::Flat));
		}
		OutBoneTransforms.Add(FBoneTransform(Index, CutPose));
		const FTransform Gone(CutPose.GetRotation(), CutPose.GetTranslation(), FVector(GoreCut::Flat));
		for (FCompactPoseBoneIndex Below(Index.GetInt() + 1); Below.GetInt() < Container.GetCompactPoseNumBones(); ++Below)
		{
			if (Container.BoneIsChildOf(Below, Index))
			{
				OutBoneTransforms.Add(FBoneTransform(Below, Gone));
			}
		}
	}
	OutBoneTransforms.Sort(FCompareBoneTransformIndex());
}

namespace
{
	FVector MhF(const colony::arm::V3& V)
	{
		return FVector(V.x, V.y, V.z);
	}

	// The arm's flesh for keeping it out of a held weapon (shares of the bones' lengths, so any body size): an adult's
	// upper arm is about 10 cm through, the forearm 8. The forearm's end at the wrist rests on its grip (a pistol grip's
	// palm, the fore-end in the support hand), and the top of the upper arm is the shoulder's ball, where a butt in the
	// shoulder pocket sits; a cm of touching anywhere is an arm resting on the gun.
	constexpr double MhArmUpperThick = 0.16;
	constexpr double MhArmLowerThick = 0.14;
	constexpr double MhArmMainHandFree = 0.3;
	constexpr double MhArmOffHandFree = 0.3;
	constexpr double MhArmShoulderFree = 0.2;
	constexpr double MhArmSkin = 1.0;
	// Against its own body (sneed 2026-12-10): the hand as a ball at the wrist (a share of the forearm's length, about
	// 4 cm), and a clip only counts past this many cm (a touch is not a clip, and the fix never fights a resting arm).
	constexpr double MhBodyHandBall = 0.15;
	constexpr double MhBodyDeadband = 1.5;

	// A bone's rest-pose transform in component space (its local rest transforms up the chain).
	FTransform MhRefComponent(const FBoneContainer& Container, FCompactPoseBoneIndex Index)
	{
		FTransform T = Container.GetRefPoseTransform(Index);
		FCompactPoseBoneIndex Parent = Container.GetParentBoneIndex(Index);
		while (Parent.IsValid())
		{
			T = T * Container.GetRefPoseTransform(Parent);
			Parent = Container.GetParentBoneIndex(Parent);
		}
		return T;
	}

	// A hand's finger direction (wrist to the middle knuckle) and palm normal (out of the palm) from its knuckles: the
	// palm side from the knuckles alone (fingers x across: the same rule as HoldDraw::FistFrame).
	bool MhHandFrame(const FVector& Hand, const FVector& Index, const FVector& Pinky, const FVector& Middle, const FVector* IndexTip, bool bRight,
					 FVector& OutFingers, FVector& OutPalm)
	{
		const FVector Across = (Index - Pinky).GetSafeNormal();
		FVector Fingers = (Middle - Hand).GetSafeNormal();
		Fingers = (Fingers - Across * FVector::DotProduct(Fingers, Across)).GetSafeNormal();
		if (Across.IsNearlyZero() || Fingers.IsNearlyZero())
		{
			return false;
		}
		FVector Palm = FVector::CrossProduct(Fingers, Across).GetSafeNormal();
		// The palm's side from the knuckles alone (as HoldDraw::FistFrame): the index finger's curl turned an open hand's
		// palm inside out, and the wrist limits then spun the hand round.
		(void)IndexTip;
		const float Side = bRight ? 1.0f : -1.0f;
		OutFingers = (Middle - Hand).GetSafeNormal();
		OutPalm = Palm * Side;
		// Square to the fingers.
		OutPalm = (OutPalm - OutFingers * FVector::DotProduct(OutPalm, OutFingers)).GetSafeNormal();
		return !OutPalm.IsNearlyZero();
	}

	// Closes a pinned hand's fingers round its grip: each finger is carried rigidly with the solved hand, then each
	// joint gets only the curl the animation lacks (an open-handed clip held air beside the gun), towards the palm and
	// never past a natural fist (index 50/60 at its first two joints, the little finger 65/65), the last joint a third
	// as much. The thumb is left as animated.
	float MhCurlFingers(FComponentSpacePoseContext& Output, const FBoneContainer& Container, const FMakeHumanArmsNode::FArm& Arm,
					   const FTransform& HandAnimated, const FTransform& HandSolved, const FVector& Fingers0, const FVector& Palm0, float CurlAlpha, float CurlWrap, bool bFlat,
					   TArray<FBoneTransform>& OutBoneTransforms)
	{
		static const double MhCurlWant[4][2] = {{50.0, 60.0}, {55.0, 65.0}, {60.0, 65.0}, {65.0, 65.0}};
		const FQuat HandDelta = HandSolved.GetRotation() * HandAnimated.GetRotation().Inverse();
		const FVector FingersF = HandDelta.RotateVector(Fingers0).GetSafeNormal();
		const FVector PalmF = HandDelta.RotateVector(Palm0).GetSafeNormal();
		// A turn about this axis by a positive angle brings the fingers towards the palm.
		const FVector CurlAxis = FVector::CrossProduct(FingersF, PalmF).GetSafeNormal();
		if (CurlAxis.IsNearlyZero())
		{
			return -1.0f;
		}
		double AllAdded = 0.0;
		int32 Chains = 0;
		for (int32 F = 0; F < 4; ++F)
		{
			const FBoneReference (&Chain)[3] = Arm.Fingers[F];
			if (!Chain[0].IsValidToEvaluate(Container) || !Chain[1].IsValidToEvaluate(Container) || !Chain[2].IsValidToEvaluate(Container))
			{
				continue;
			}
			++Chains;
			FTransform Joint[3];
			FCompactPoseBoneIndex JointI[3] = {FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE)};
			for (int32 J = 0; J < 3; ++J)
			{
				JointI[J] = Chain[J].GetCompactPoseIndex(Container);
				Joint[J] = Output.Pose.GetComponentSpaceTransform(JointI[J]).GetRelativeTransform(HandAnimated) * HandSolved;
			}
			double Added = 0.0;
			for (int32 J = 0; J < 3; ++J)
			{
				double Turn = 0.0;
				if (J < 2)
				{
					const FVector From = J == 0 ? FingersF : (Joint[1].GetLocation() - Joint[0].GetLocation()).GetSafeNormal();
					const FVector Seg = (J == 0 ? Joint[1].GetLocation() - Joint[0].GetLocation() : Joint[2].GetLocation() - Joint[1].GetLocation()).GetSafeNormal();
					if (From.IsNearlyZero() || Seg.IsNearlyZero())
					{
						continue;
					}
					const double Now = FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(FVector::CrossProduct(From, Seg), CurlAxis), FVector::DotProduct(From, Seg)));
					// Flat: straight but for the little a relaxed finger bends, whichever way it was.
					Turn = bFlat ? (J == 0 ? 5.0 : 8.0) - Now : FMath::Max(0.0, FMath::Min(MhCurlWant[F][J] * CurlWrap, 85.0) - Now);
				}
				else
				{
					Turn = FMath::Clamp(Added / 3.0, -30.0, 30.0);
				}
				Turn *= CurlAlpha;
				if (FMath::Abs(Turn) <= 0.01)
				{
					continue;
				}
				Added += Turn;
				const FQuat Q(CurlAxis, FMath::DegreesToRadians(Turn));
				const FVector Pivot = Joint[J].GetLocation();
				for (int32 K = J; K < 3; ++K)
				{
					Joint[K].SetRotation((Q * Joint[K].GetRotation()).GetNormalized());
					Joint[K].SetLocation(Pivot + Q.RotateVector(Joint[K].GetLocation() - Pivot));
				}
			}
			AllAdded += Added;
			if (Added == 0.0)
			{
				continue;
			}
			for (int32 J = 0; J < 3; ++J)
			{
				OutBoneTransforms.Add(FBoneTransform(JointI[J], Joint[J]));
			}
		}
		// The mean curl added per finger (degrees), -2 if the fingers' bones weren't found.
		return Chains > 0 ? static_cast<float>(AllAdded / Chains) : -2.0f;
	}
}

bool FMakeHumanShoulderNode::Setup(const FReferenceSkeleton& Ref)
{
	const int32 First = Ref.FindBoneIndex(TEXT("clavicle_l"));
	const int32 ChestBone = First != INDEX_NONE ? Ref.GetParentIndex(First) : INDEX_NONE;
	if (ChestBone == INDEX_NONE)
	{
		return false;
	}
	Chest.BoneName = Ref.GetBoneName(ChestBone);
	UpInChest = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, ChestBone).GetRotation().UnrotateVector(FVector::UpVector);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const TCHAR* S = Side == 1 ? TEXT("r") : TEXT("l");
		Clavicle[Side].BoneName = FName(*FString::Printf(TEXT("clavicle_%s"), S));
		Upper[Side].BoneName = FName(*FString::Printf(TEXT("upperarm_%s"), S));
		Lower[Side].BoneName = FName(*FString::Printf(TEXT("lowerarm_%s"), S));
		Hand[Side].BoneName = FName(*FString::Printf(TEXT("hand_%s"), S));
		const int32 ClavicleBone = Ref.FindBoneIndex(Clavicle[Side].BoneName);
		const int32 UpperBone = Ref.FindBoneIndex(Upper[Side].BoneName);
		if (ClavicleBone == INDEX_NONE || UpperBone == INDEX_NONE || Ref.FindBoneIndex(Lower[Side].BoneName) == INDEX_NONE ||
			Ref.FindBoneIndex(Hand[Side].BoneName) == INDEX_NONE)
		{
			return false;
		}
		const FVector Way = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, UpperBone).GetLocation() -
			FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, ClavicleBone).GetLocation();
		Rest[Side] = colony::arm::hangRise(MhV(Way), colony::arm::V3{0.0, 0.0, 1.0});
	}
	return true;
}

void FMakeHumanShoulderNode::InitializeBoneReferences(const FBoneContainer& RequiredBones)
{
	Chest.Initialize(RequiredBones);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		Clavicle[Side].Initialize(RequiredBones);
		Upper[Side].Initialize(RequiredBones);
		Lower[Side].Initialize(RequiredBones);
		Hand[Side].Initialize(RequiredBones);
	}
}

bool FMakeHumanShoulderNode::IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones)
{
	bool bAll = Weight > 0.0f && Chest.IsValidToEvaluate(RequiredBones);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		bAll = bAll && Clavicle[Side].IsValidToEvaluate(RequiredBones) && Upper[Side].IsValidToEvaluate(RequiredBones) &&
			Lower[Side].IsValidToEvaluate(RequiredBones) && Hand[Side].IsValidToEvaluate(RequiredBones);
	}
	return bAll;
}

void FMakeHumanShoulderNode::EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms)
{
	const FBoneContainer& Container = Output.Pose.GetPose().GetBoneContainer();
	const FVector ChestUp = Output.Pose.GetComponentSpaceTransform(Chest.GetCompactPoseIndex(Container)).GetRotation().RotateVector(UpInChest);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FCompactPoseBoneIndex ClavicleI = Clavicle[Side].GetCompactPoseIndex(Container), UpperI = Upper[Side].GetCompactPoseIndex(Container);
		const FCompactPoseBoneIndex LowerI = Lower[Side].GetCompactPoseIndex(Container), HandI = Hand[Side].GetCompactPoseIndex(Container);
		FTransform ClavicleT = Output.Pose.GetComponentSpaceTransform(ClavicleI);
		FTransform UpperT = Output.Pose.GetComponentSpaceTransform(UpperI);
		FTransform LowerT = Output.Pose.GetComponentSpaceTransform(LowerI);
		FTransform HandT = Output.Pose.GetComponentSpaceTransform(HandI);
		colony::arm::HangInput In;
		In.clavicle = MhV(ClavicleT.GetLocation());
		In.shoulder = MhV(UpperT.GetLocation());
		In.elbow = MhV(LowerT.GetLocation());
		In.hand = MhV(HandT.GetLocation());
		In.up = MhV(ChestUp);
		In.rest = Rest[Side];
		In.weight = static_cast<double>(Weight);
		const colony::arm::HangResult Hang = colony::arm::letShoulderHang(In);
		if (Hang.lowered == 0.0)
		{
			continue;
		}
		const FVector Shoulder(Hang.shoulder.x, Hang.shoulder.y, Hang.shoulder.z), Elbow(Hang.elbow.x, Hang.elbow.y, Hang.elbow.z);
		const auto Turned = [](FTransform& Bone, const FVector& Was, const FVector& Is)
		{
			Bone.SetRotation((FQuat::FindBetweenNormals(Was.GetSafeNormal(), Is.GetSafeNormal()) * Bone.GetRotation()).GetNormalized());
		};
		const FVector ShoulderWas = UpperT.GetLocation(), ElbowWas = LowerT.GetLocation(), Wrist = HandT.GetLocation();
		Turned(ClavicleT, ShoulderWas - ClavicleT.GetLocation(), Shoulder - ClavicleT.GetLocation());
		Turned(UpperT, ElbowWas - ShoulderWas, Elbow - Shoulder);
		const FVector WristIs(Hang.hand.x, Hang.hand.y, Hang.hand.z);
		Turned(LowerT, Wrist - ElbowWas, WristIs - Elbow);
		HandT.SetLocation(WristIs);
		UpperT.SetLocation(Shoulder);
		LowerT.SetLocation(Elbow);
		OutBoneTransforms.Add(FBoneTransform(ClavicleI, ClavicleT));
		OutBoneTransforms.Add(FBoneTransform(UpperI, UpperT));
		OutBoneTransforms.Add(FBoneTransform(LowerI, LowerT));
		OutBoneTransforms.Add(FBoneTransform(HandI, HandT));  // as it was, but for an arm that just hangs from a lifted shoulder
	}
	OutBoneTransforms.Sort(FCompareBoneTransformIndex());
}

bool FMakeHumanSeatNode::IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones)
{
	return bOn && Pelvis.IsValidToEvaluate(RequiredBones) && Thigh[0].IsValidToEvaluate(RequiredBones) && Thigh[1].IsValidToEvaluate(RequiredBones) &&
		Calf[0].IsValidToEvaluate(RequiredBones) && Calf[1].IsValidToEvaluate(RequiredBones) && Foot[0].IsValidToEvaluate(RequiredBones) &&
		Foot[1].IsValidToEvaluate(RequiredBones);
}

void FMakeHumanSeatNode::InitializeBoneReferences(const FBoneContainer& RequiredBones)
{
	Pelvis.Initialize(RequiredBones);
	for (FBoneReference& Bone : Spine)
	{
		Bone.Initialize(RequiredBones);
	}
	for (int32 Side = 0; Side < 2; ++Side)
	{
		Thigh[Side].Initialize(RequiredBones);
		Calf[Side].Initialize(RequiredBones);
		Foot[Side].Initialize(RequiredBones);
	}
}

void FMakeHumanSeatNode::EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms)
{
	const FBoneContainer& Bones = Output.Pose.GetPose().GetBoneContainer();
	const FCompactPoseBoneIndex PelvisIndex = Pelvis.GetCompactPoseIndex(Bones);
	FCompactPoseBoneIndex ThighIndex[2] = {Thigh[0].GetCompactPoseIndex(Bones), Thigh[1].GetCompactPoseIndex(Bones)};
	FCompactPoseBoneIndex CalfIndex[2] = {Calf[0].GetCompactPoseIndex(Bones), Calf[1].GetCompactPoseIndex(Bones)};
	FCompactPoseBoneIndex FootIndex[2] = {Foot[0].GetCompactPoseIndex(Bones), Foot[1].GetCompactPoseIndex(Bones)};
	const FVector SeatUp = Up.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	FVector SeatForward = (Forward - SeatUp * FVector::DotProduct(Forward, SeatUp)).GetSafeNormal(UE_SMALL_NUMBER, FVector(0.0, 1.0, 0.0));
	FTransform ThighT[2];
	FTransform CalfT[2];
	FTransform FootT[2];
	for (int32 Side = 0; Side < 2; ++Side)
	{
		ThighT[Side] = Output.Pose.GetComponentSpaceTransform(ThighIndex[Side]);
		CalfT[Side] = Output.Pose.GetComponentSpaceTransform(CalfIndex[Side]);
		FootT[Side] = Output.Pose.GetComponentSpaceTransform(FootIndex[Side]);
	}
	// The hips onto the saddle: the whole body moves with the pelvis. Turned to shoot, the hips stay with the seat and the
	// back takes the turn, a share a joint, so the chest and arms above it only move.
	const FVector HipMid = (ThighT[0].GetLocation() + ThighT[1].GetLocation()) * 0.5;
	const FVector Delta = Hip + SeatUp * HipAboveCm - HipMid;
	FTransform PelvisT = Output.Pose.GetComponentSpaceTransform(PelvisIndex);
	const FVector ChestFlat = (Chest - SeatUp * FVector::DotProduct(Chest, SeatUp)).GetSafeNormal(UE_SMALL_NUMBER, SeatForward);
	const double HipTurn = FMath::Atan2(FVector::DotProduct(FVector::CrossProduct(ChestFlat, SeatForward), SeatUp), FVector::DotProduct(ChestFlat, SeatForward));
	const FQuat HipQuat(SeatUp, HipTurn);
	const FVector OldPelvis = PelvisT.GetLocation();
	PelvisT.SetLocation(HipMid + HipQuat.RotateVector(OldPelvis - HipMid) + Delta);
	PelvisT.SetRotation((HipQuat * PelvisT.GetRotation()).GetNormalized());
	OutBoneTransforms.Add(FBoneTransform(PelvisIndex, PelvisT));
	if (FMath::Abs(HipTurn) > 0.01)
	{
		int32 Joints = 0;
		for (const FBoneReference& Bone : Spine)
		{
			Joints += Bone.IsValidToEvaluate(Bones) ? 1 : 0;
		}
		FVector OldParent = OldPelvis;
		FVector NewParent = PelvisT.GetLocation();
		FQuat ParentQuat = HipQuat;
		int32 Joint = 0;
		for (const FBoneReference& Bone : Spine)
		{
			if (!Bone.IsValidToEvaluate(Bones))
			{
				continue;
			}
			++Joint;
			const FCompactPoseBoneIndex Index = Bone.GetCompactPoseIndex(Bones);
			FTransform T = Output.Pose.GetComponentSpaceTransform(Index);
			const FVector Old = T.GetLocation();
			const FQuat Turn(SeatUp, HipTurn * (1.0 - static_cast<double>(Joint) / static_cast<double>(Joints)));
			T.SetLocation(NewParent + ParentQuat.RotateVector(Old - OldParent));
			T.SetRotation((Turn * T.GetRotation()).GetNormalized());
			OutBoneTransforms.Add(FBoneTransform(Index, T));
			OldParent = Old;
			NewParent = T.GetLocation();
			ParentQuat = Turn;
		}
	}
	for (int32 Side = 0; Side < 2; ++Side)
	{
		// The legs turn with the hips (then bend onto the pads below).
		for (FTransform* T : {&ThighT[Side], &CalfT[Side], &FootT[Side]})
		{
			T->SetLocation(HipMid + HipQuat.RotateVector(T->GetLocation() - HipMid));
			T->SetRotation((HipQuat * T->GetRotation()).GetNormalized());
		}
	}
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FVector Root = ThighT[Side].GetLocation() + Delta;
		const FVector Joint = CalfT[Side].GetLocation() + Delta;
		const FVector End = FootT[Side].GetLocation() + Delta;
		const double Upper = FVector::Dist(Root, Joint);
		const double Lower = FVector::Dist(Joint, End);
		if (Upper < 1.0 || Lower < 1.0)
		{
			continue;
		}
		// The ankle over the pad; the knee bends forward and out to that side (astride, not knock-kneed).
		const FVector Goal = Feet[Side] + SeatUp * (AnkleCm + SoleCm);
		FVector ToGoal = Goal - Root;
		const double Want = ToGoal.Size();
		const FVector Dir = ToGoal.GetSafeNormal(UE_SMALL_NUMBER, -SeatUp);
		const double Reach = FMath::Clamp(Want, FMath::Abs(Upper - Lower) + 1.0, Upper + Lower - 0.5);
		ShortBy[Side] = static_cast<float>(FMath::Max(0.0, Want - Reach));
		FVector Outward = Root - HipMid - Delta;
		Outward = (Outward - SeatUp * FVector::DotProduct(Outward, SeatUp)).GetSafeNormal(UE_SMALL_NUMBER, FVector::ZeroVector);
		FVector Pole = SeatForward + Outward * 0.45 + SeatUp * 0.15;
		Pole = (Pole - Dir * FVector::DotProduct(Pole, Dir)).GetSafeNormal(UE_SMALL_NUMBER, SeatForward);
		const double CosA = FMath::Clamp((Upper * Upper + Reach * Reach - Lower * Lower) / (2.0 * Upper * Reach), -1.0, 1.0);
		const double SinA = FMath::Sqrt(FMath::Max(0.0, 1.0 - CosA * CosA));
		const FVector NewJoint = Root + Dir * (Upper * CosA) + Pole * (Upper * SinA);
		const FVector NewEnd = Root + Dir * Reach;
		// Thigh, then calf, turned onto the new line; the foot keeps its standing turn (flat on the pad).
		const FQuat ThighTurn = FQuat::FindBetweenNormals((Joint - Root).GetSafeNormal(), (NewJoint - Root).GetSafeNormal());
		FTransform NewThigh = ThighT[Side];
		NewThigh.SetLocation(Root);
		NewThigh.SetRotation((ThighTurn * ThighT[Side].GetRotation()).GetNormalized());
		const FVector CalfDirAfterThigh = ThighTurn.RotateVector((End - Joint).GetSafeNormal());
		const FQuat CalfTurn = FQuat::FindBetweenNormals(CalfDirAfterThigh, (NewEnd - NewJoint).GetSafeNormal());
		FTransform NewCalf = CalfT[Side];
		NewCalf.SetLocation(NewJoint);
		NewCalf.SetRotation((CalfTurn * ThighTurn * CalfT[Side].GetRotation()).GetNormalized());
		FTransform NewFoot = FootT[Side];
		NewFoot.SetLocation(NewEnd);
		OutBoneTransforms.Add(FBoneTransform(ThighIndex[Side], NewThigh));
		OutBoneTransforms.Add(FBoneTransform(CalfIndex[Side], NewCalf));
		OutBoneTransforms.Add(FBoneTransform(FootIndex[Side], NewFoot));
	}
	OutBoneTransforms.Sort(FCompareBoneTransformIndex());
}

bool FMakeHumanFeetNode::IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones)
{
	bool bAny = false;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		if (!Thigh[Side].IsValidToEvaluate(RequiredBones) || !Calf[Side].IsValidToEvaluate(RequiredBones) || !Foot[Side].IsValidToEvaluate(RequiredBones))
		{
			return false;
		}
		bAny = bAny || Weight[Side] > 0.0f;
	}
	return bAny;
}

void FMakeHumanFeetNode::InitializeBoneReferences(const FBoneContainer& RequiredBones)
{
	for (int32 Side = 0; Side < 2; ++Side)
	{
		Thigh[Side].Initialize(RequiredBones);
		Calf[Side].Initialize(RequiredBones);
		Foot[Side].Initialize(RequiredBones);
	}
}

void FMakeHumanFeetNode::EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms)
{
	const FBoneContainer& Bones = Output.Pose.GetPose().GetBoneContainer();
	for (int32 Side = 0; Side < 2; ++Side)
	{
		if (Weight[Side] <= 0.0f)
		{
			continue;
		}
		const FCompactPoseBoneIndex ThighIndex = Thigh[Side].GetCompactPoseIndex(Bones);
		const FCompactPoseBoneIndex CalfIndex = Calf[Side].GetCompactPoseIndex(Bones);
		const FCompactPoseBoneIndex FootIndex = Foot[Side].GetCompactPoseIndex(Bones);
		FTransform ThighT = Output.Pose.GetComponentSpaceTransform(ThighIndex);
		FTransform CalfT = Output.Pose.GetComponentSpaceTransform(CalfIndex);
		FTransform FootT = Output.Pose.GetComponentSpaceTransform(FootIndex);
		const FVector Root = ThighT.GetLocation();
		const FVector Joint = CalfT.GetLocation();
		const FVector End = FootT.GetLocation();
		const double Upper = FVector::Dist(Root, Joint);
		const double Lower = FVector::Dist(Joint, End);
		if (Upper < 1.0 || Lower < 1.0)
		{
			continue;
		}
		const FVector Goal = FMath::Lerp(End, Sole[Side] + FVector(0.0, 0.0, AnkleCm), static_cast<double>(FMath::Min(Weight[Side], 1.0f)));
		const FVector Dir = (Goal - Root).GetSafeNormal(UE_SMALL_NUMBER, -FVector::UpVector);
		const double Reach = FMath::Clamp(FVector::Dist(Goal, Root), FMath::Abs(Upper - Lower) + 1.0, (Upper + Lower) * 0.998);
		FVector Pole = Knee.IsNearlyZero() ? Joint - Root : Knee;
		Pole = Pole - Dir * FVector::DotProduct(Pole, Dir);
		// A straight leg has no side of its own: the way its foot points.
		Pole = Pole.GetSafeNormal(UE_SMALL_NUMBER, FVector(0.0, 1.0, 0.0));
		const double CosA = FMath::Clamp((Upper * Upper + Reach * Reach - Lower * Lower) / (2.0 * Upper * Reach), -1.0, 1.0);
		const FVector NewJoint = Root + Dir * (Upper * CosA) + Pole * (Upper * FMath::Sqrt(1.0 - CosA * CosA));
		const FVector NewEnd = Root + Dir * Reach;
		const FQuat ThighTurn = FQuat::FindBetweenNormals((Joint - Root).GetSafeNormal(), (NewJoint - Root).GetSafeNormal());
		const FQuat CalfTurn = FQuat::FindBetweenNormals(ThighTurn.RotateVector((End - Joint).GetSafeNormal()), (NewEnd - NewJoint).GetSafeNormal());
		ThighT.SetRotation((ThighTurn * ThighT.GetRotation()).GetNormalized());
		CalfT.SetLocation(NewJoint);
		CalfT.SetRotation((CalfTurn * ThighTurn * CalfT.GetRotation()).GetNormalized());
		FootT.SetLocation(NewEnd);
		OutBoneTransforms.Add(FBoneTransform(ThighIndex, ThighT));
		OutBoneTransforms.Add(FBoneTransform(CalfIndex, CalfT));
		OutBoneTransforms.Add(FBoneTransform(FootIndex, FootT));
	}
	OutBoneTransforms.Sort(FCompareBoneTransformIndex());
}

bool FMakeHumanArmsNode::IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones)
{
	bool bAny = false;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		bAny = bAny || (Arms[Side].bValid && (Goals[Side].Alpha > 0.0f || bBodyClear));
	}
	return bAny;
}

void FMakeHumanArmsNode::InitializeBoneReferences(const FBoneContainer& RequiredBones)
{
	Spine.Initialize(RequiredBones);
	Neck.Initialize(RequiredBones);
	Waist.Initialize(RequiredBones);
	Head.Initialize(RequiredBones);
	ThighL.Initialize(RequiredBones);
	ThighR.Initialize(RequiredBones);
	CalfL.Initialize(RequiredBones);
	CalfR.Initialize(RequiredBones);
	BreastL.Initialize(RequiredBones);
	BreastR.Initialize(RequiredBones);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		FArm& Arm = Arms[Side];
		Arm.bValid = Arm.Upper.Initialize(RequiredBones) && Arm.Lower.Initialize(RequiredBones) && Arm.Hand.Initialize(RequiredBones) &&
			Arm.Index.Initialize(RequiredBones) && Arm.Pinky.Initialize(RequiredBones) && Arm.Middle.Initialize(RequiredBones);
		Arm.IndexTip.Initialize(RequiredBones);
		Arm.Clavicle.Initialize(RequiredBones);
		for (FBoneReference (&Chain)[3] : Arm.Fingers)
		{
			for (FBoneReference& Joint : Chain)
			{
				Joint.Initialize(RequiredBones);
			}
		}
		Arm.bValid = Arm.bValid && Arm.Upper.IsValidToEvaluate(RequiredBones) && Arm.Lower.IsValidToEvaluate(RequiredBones) &&
			Arm.Hand.IsValidToEvaluate(RequiredBones) && Arm.Index.IsValidToEvaluate(RequiredBones) && Arm.Pinky.IsValidToEvaluate(RequiredBones) &&
			Arm.Middle.IsValidToEvaluate(RequiredBones);
		Arm.NeutralFlex = 0.0;
		Arm.NeutralDeviation = 0.0;
		if (!Arm.bValid)
		{
			continue;
		}
		// The rest pose's wrist readings: its knuckles are seldom exactly on the forearm's line.
		const auto Ref = [&RequiredBones](const FBoneReference& B) { return MhRefComponent(RequiredBones, B.GetCompactPoseIndex(RequiredBones)).GetLocation(); };
		const FVector Upper = Ref(Arm.Upper), Lower = Ref(Arm.Lower), Hand = Ref(Arm.Hand);
		FVector Fingers, Palm;
		if (MhHandFrame(Hand, Ref(Arm.Index), Ref(Arm.Pinky), Ref(Arm.Middle), nullptr, Side == 1, Fingers, Palm))
		{
			const colony::arm::ArmAngles A = colony::arm::measureArm(MhV(Upper), MhV(Lower), MhV(Hand), MhV(Fingers), MhV(Palm), colony::arm::V3{});
			// Only a small offset is the skeleton's own (a rest pose with a bent wrist would hide real bends).
			Arm.NeutralFlex = FMath::Clamp(A.wristFlex, -15.0, 15.0);
			Arm.NeutralDeviation = FMath::Clamp(A.wristDeviation, -15.0, 15.0);
		}
	}
}

void FMakeHumanArmsNode::EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms)
{
	using namespace colony::arm;
	const FBoneContainer& Container = Output.Pose.GetPose().GetBoneContainer();
	const Limits Human;
	FTransform FinalHand[2];
	bool bFinal[2] = {false, false};
	bSolved[0] = bSolved[1] = false;
	SolvedAlpha[0] = SolvedAlpha[1] = 0.0f;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FArm& Arm = Arms[Side];
		bAnimated[Side] = false;
		if (Arm.bValid)
		{
			const auto Place = [&Output, &Container](const FBoneReference& Bone) { return Output.Pose.GetComponentSpaceTransform(Bone.GetCompactPoseIndex(Container)).GetLocation(); };
			AnimatedHand[Side] = Output.Pose.GetComponentSpaceTransform(Arm.Hand.GetCompactPoseIndex(Container));
			bAnimated[Side] = MhHandFrame(AnimatedHand[Side].GetLocation(), Place(Arm.Index), Place(Arm.Pinky), Place(Arm.Middle), nullptr, Side == 1,
				AnimatedFingers[Side], AnimatedPalm[Side]);
		}
	}
	// A hand given in the other hand's space goes after that one.
	int32 Order[2] = {1, 0};
	if (Goals[1].Space == EMakeHumanGoalSpace::OtherHand && Goals[0].Space != EMakeHumanGoalSpace::OtherHand)
	{
		Order[0] = 0;
		Order[1] = 1;
	}
	const V3 BodyUp = MhV(Up), BodyForward = MhV(Forward), BodyRight = MhV(Right);

	// The chest turns about the body's up axis (at most 40 degrees either way) when that brings grips into reach: a
	// long gun's fore-end is past the far arm's reach with the shoulders square, and a shooter blades the body (left
	// shoulder forward for a right-handed hold). The neck turns back so the head keeps looking where it did.
	// The torso a bClearTorso goal's hand is kept out of (set below, with the gun torso).
	FVector ClearBottom = FVector::ZeroVector, ClearTop = FVector::ZeroVector;
	double ClearRadius = 0.0;
	const auto GoalInComponent = [this, &Output, &Container, &ClearBottom, &ClearTop, &ClearRadius](const FMakeHumanHandGoal& G, FTransform& OutT)
	{
		OutT = G.Target;
		if (G.Space == EMakeHumanGoalSpace::Animated || G.Space == EMakeHumanGoalSpace::Shifted)
		{
			const int32 Side = &G == &Goals[0] ? 0 : 1;
			if (!Arms[Side].bValid || !Arms[Side].Hand.IsValidToEvaluate(Container))
			{
				return false;
			}
			OutT = Output.Pose.GetComponentSpaceTransform(Arms[Side].Hand.GetCompactPoseIndex(Container));
			if (G.Space == EMakeHumanGoalSpace::Shifted)
			{
				OutT.AddToTranslation(G.Target.GetLocation());
			}
		}
		if (G.bClearTorso && ClearRadius > 1.0)
		{
			// Out of the chest's round tube by the wrist's own thickness, straight out from the nearest point on its spine.
			const FVector P = OutT.GetLocation();
			const FVector Axis = ClearTop - ClearBottom;
			const double T = FMath::Clamp(FVector::DotProduct(P - ClearBottom, Axis) / FMath::Max(Axis.SizeSquared(), 1.0), 0.0, 1.0);
			const FVector Nearest = ClearBottom + Axis * T;
			const double Need = ClearRadius + 5.0;
			const FVector Away = P - Nearest;
			if (Away.Size() < Need)
			{
				const FVector Out = Away.Size() > 0.5 ? Away.GetSafeNormal() : (&G == &Goals[0] ? -Right : Right).GetSafeNormal();
				OutT.SetLocation(Nearest + Out * Need);
			}
		}
		if (G.Space == EMakeHumanGoalSpace::Anchor)
		{
			FBoneReference AnchorBone;
			AnchorBone.BoneName = G.Anchor;
			if (!AnchorBone.Initialize(Container) || !AnchorBone.IsValidToEvaluate(Container))
			{
				return false;
			}
			OutT.AddToTranslation(Output.Pose.GetComponentSpaceTransform(AnchorBone.GetCompactPoseIndex(Container)).GetLocation());
		}
		else if (G.Space == EMakeHumanGoalSpace::AnchorFull)
		{
			FBoneReference AnchorBone;
			AnchorBone.BoneName = G.Anchor;
			if (!AnchorBone.Initialize(Container) || !AnchorBone.IsValidToEvaluate(Container))
			{
				return false;
			}
			FTransform AnchorCS = Output.Pose.GetComponentSpaceTransform(AnchorBone.GetCompactPoseIndex(Container));
			AnchorCS.SetScale3D(FVector::OneVector);
			OutT = G.Target * AnchorCS;
		}
		return G.Space != EMakeHumanGoalSpace::OtherHand;
	};
	// The body's own tubes (torso, neck, skull, hips, thighs, breasts, worn packs) from this pose, for every arm
	// (docs/design/weapon-hold.md "Arms clear of the body"; sneed 2026-12-10): BodyTubes[0..1] are the chest's, the
	// breasts' come next to last, the packs' last.
	TArray<Capsule> BodyTubes;
	int32 BodyChestTubes = 0;
	int32 BodyBreastFirst = INDEX_NONE;
	BodyClipAnimated[0] = BodyClipAnimated[1] = 0.0f;
	BodyClipFinal[0] = BodyClipFinal[1] = 0.0f;
	BodyPushed[0] = BodyPushed[1] = 0.0f;
	// On the short chain spine_03 is the pivot near the waist. The ribcage still goes up to the shoulders.
	V3 ChestTop;
	if (Spine.IsValidToEvaluate(Container) && Arms[0].bValid && Arms[1].bValid)
	{
		ChestTop = MhV(Output.Pose.GetComponentSpaceTransform(Spine.GetCompactPoseIndex(Container)).GetLocation());
		if (Spine.BoneName == FName(TEXT("spine_03")))
		{
			ChestTop = mul(add(MhV(Output.Pose.GetComponentSpaceTransform(Arms[0].Upper.GetCompactPoseIndex(Container)).GetLocation()),
				MhV(Output.Pose.GetComponentSpaceTransform(Arms[1].Upper.GetCompactPoseIndex(Container)).GetLocation())), 0.5);
		}
	}
	if (bBodyClear && Arms[0].bValid && Arms[1].bValid && Spine.IsValidToEvaluate(Container) && Waist.IsValidToEvaluate(Container) &&
		Neck.IsValidToEvaluate(Container) && Head.IsValidToEvaluate(Container))
	{
		const auto At = [&Output, &Container](const FBoneReference& B) { return MhV(Output.Pose.GetComponentSpaceTransform(B.GetCompactPoseIndex(Container)).GetLocation()); };
		BodyBones Bones;
		Bones.waist = At(Waist);
		Bones.chest = ChestTop;
		Bones.neck = At(Neck);
		Bones.head = At(Head);
		Bones.headSize = ::BodyTubes::Thickness(Output.Pose.GetComponentSpaceTransform(Head.GetCompactPoseIndex(Container)).GetScale3D());
		Bones.shoulderL = At(Arms[0].Upper);
		Bones.shoulderR = At(Arms[1].Upper);
		Bones.bLegs = ThighL.IsValidToEvaluate(Container) && ThighR.IsValidToEvaluate(Container) && CalfL.IsValidToEvaluate(Container) &&
			CalfR.IsValidToEvaluate(Container);
		if (Bones.bLegs)
		{
			Bones.hipL = At(ThighL);
			Bones.hipR = At(ThighR);
			Bones.kneeL = At(CalfL);
			Bones.kneeR = At(CalfR);
		}
		const double Width = length(sub(Bones.shoulderR, Bones.shoulderL));
		const FVector Ahead = Forward.GetSafeNormal();
		if (BreastL.IsValidToEvaluate(Container) && BreastR.IsValidToEvaluate(Container) && !Ahead.IsNearlyZero())
		{
			// As the gun torso's breast balls (below): sized by the shoulder width and the breasts' size.
			const colony::soft::Ball BallL = colony::soft::breastBall(Bones.shoulderL, Bones.shoulderR, MhV(Ahead), BreastMass, false);
			const colony::soft::Ball BallR = colony::soft::breastBall(Bones.shoulderL, Bones.shoulderR, MhV(Ahead), BreastMass, true);
			Bones.breastRadius = BallL.radius;
			Bones.breastL = add(At(BreastL), BallL.middle);
			Bones.breastR = add(At(BreastR), BallR.middle);
		}
		Capsule Tubes[kBodyMaxCapsules];
		const int32 Count = bodyCapsules(Bones, Tubes, kBodyMaxCapsules);
		BodyTubes.Append(Tubes, Count);
		BodyChestTubes = FMath::Min(2, Count);
		if (Bones.breastRadius > 0.0 && Count >= 2)
		{
			BodyBreastFirst = Count - 2;
		}
		for (const FBodyProp& Prop : BodyProps)
		{
			FBoneReference PropBone;
			PropBone.BoneName = Prop.Bone;
			if (PropBone.Initialize(Container) && PropBone.IsValidToEvaluate(Container))
			{
				FTransform BoneCS = Output.Pose.GetComponentSpaceTransform(PropBone.GetCompactPoseIndex(Container));
				BoneCS.SetScale3D(FVector::OneVector);
				BodyTubes.Add(Capsule{MhV(BoneCS.TransformPosition(Prop.Local.A)), MhV(BoneCS.TransformPosition(Prop.Local.B)), static_cast<double>(Prop.Local.Radius)});
			}
		}
	}
	// The body's tubes against one arm (its own thickness from its bones' lengths, as against a weapon below).
	const auto BodyObstaclesFor = [&BodyTubes](double UpperLen, double LowerLen, bool bRight)
	{
		ArmObstacles Body;
		Body.items = BodyTubes.GetData();
		Body.count = BodyTubes.Num();
		Body.upperRadius = UpperLen * MhArmUpperThick;
		Body.lowerRadius = LowerLen * MhArmLowerThick;
		Body.handFree = LowerLen * (bRight ? MhArmMainHandFree : MhArmOffHandFree);
		Body.shoulderFree = UpperLen * MhArmShoulderFree;
		Body.skin = MhArmSkin;
		return Body;
	};
	const auto BodyHandBall = [](double LowerLen) { return LowerLen * MhBodyHandBall; };
	FVector BodyAnimS[2], BodyAnimE[2], BodyAnimW[2];
	for (int32 Side = 0; Side < 2 && BodyTubes.Num() > 0; ++Side)
	{
		const FArm& A = Arms[Side];
		BodyAnimS[Side] = Output.Pose.GetComponentSpaceTransform(A.Upper.GetCompactPoseIndex(Container)).GetLocation();
		BodyAnimE[Side] = Output.Pose.GetComponentSpaceTransform(A.Lower.GetCompactPoseIndex(Container)).GetLocation();
		BodyAnimW[Side] = Output.Pose.GetComponentSpaceTransform(A.Hand.GetCompactPoseIndex(Container)).GetLocation();
		const double U = FVector::Dist(BodyAnimS[Side], BodyAnimE[Side]), L = FVector::Dist(BodyAnimE[Side], BodyAnimW[Side]);
		BodyClipAnimated[Side] = static_cast<float>(bodyClip(MhV(BodyAnimS[Side]), MhV(BodyAnimE[Side]), MhV(BodyAnimW[Side]),
			BodyObstaclesFor(U, L, Side == 1), BodyHandBall(L)));
	}
	// The held weapon's shape in component space (from the goal that carries it, the main hand's), so both elbows swing
	// round it rather than through it (docs/design/weapon-hold.md, "Arms clear of the gun"; sneed 2026-11-30).
	TArray<Capsule> WeaponShape;
	TArray<ObstacleGroup> WeaponGroups;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		FTransform ShapeFrame;
		if (WeaponShape.Num() == 0 && Goals[Side].Alpha > 0.0f && Goals[Side].Obstacles.Num() > 0 && GoalInComponent(Goals[Side], ShapeFrame))
		{
			ShapeFrame.SetScale3D(FVector::OneVector);
			const auto Place = [&ShapeFrame](const FMakeHumanCapsule& C)
			{
				return Capsule{MhV(ShapeFrame.TransformPosition(C.A)), MhV(ShapeFrame.TransformPosition(C.B)), static_cast<double>(C.Radius)};
			};
			WeaponShape.Reserve(Goals[Side].Obstacles.Tubes.Num());
			for (const FMakeHumanCapsule& C : Goals[Side].Obstacles.Tubes)
			{
				WeaponShape.Add(Place(C));
			}
			for (const FMakeHumanShape::FGroup& G : Goals[Side].Obstacles.Groups)
			{
				WeaponGroups.Add(ObstacleGroup{Place(G.Bound), G.First, G.Count});
			}
		}
	}
	// The first of these are the gun's own tubes: an arm keeps out of them before its own body (armClipCost).
	int32 GunTubes = WeaponShape.Num();
	// A gun on the creator bodies (no spine_05): every hold was fitted there with the chest as the animation has it, the gun
	// where its place says and the elbows swung round the gun alone. Each of the three was off on these bodies by accident
	// until their ribcage was found, and with all of them on, three times as many forearms stood in guns (gun range, PC 2027-01-01).
	const bool bGunFitted = GunTubes > 0 && Spine.BoneName == FName(TEXT("spine_03"));
	// The torso too, while a gun's shape is given (PC run 7, 2026-11-30: swinging round a short gun's butt at the low
	// ready, the elbow went out and back and the forearm came forward through the chest): one round capsule from the
	// waist to the top of the chest, as wide as most of the way out to the shoulder joints. Its own group, so it is
	// always tested.
	const bool bClearAny = (Goals[0].bClearTorso && Goals[0].Alpha > 0.0f) || (Goals[1].bClearTorso && Goals[1].Alpha > 0.0f);
	if ((WeaponShape.Num() > 0 || bClearAny) && Spine.IsValidToEvaluate(Container) && Waist.IsValidToEvaluate(Container) && Arms[0].bValid && Arms[1].bValid)
	{
		const FVector Top = MhF(ChestTop);
		const FVector Bottom = Output.Pose.GetComponentSpaceTransform(Waist.GetCompactPoseIndex(Container)).GetLocation();
		const FVector ShoulderL = Output.Pose.GetComponentSpaceTransform(Arms[0].Upper.GetCompactPoseIndex(Container)).GetLocation();
		const FVector ShoulderR = Output.Pose.GetComponentSpaceTransform(Arms[1].Upper.GetCompactPoseIndex(Container)).GetLocation();
		const double TorsoRadius = 0.36 * FVector::Dist(ShoulderL, ShoulderR);
		if (TorsoRadius > 1.0 && !Top.Equals(Bottom, 1.0))
		{
			ClearBottom = Bottom;
			ClearTop = Top;
			ClearRadius = TorsoRadius;
			if (!bGunFitted)
			{
				const Capsule Torso{MhV(Bottom), MhV(Top), TorsoRadius};
				if (WeaponGroups.Num() > 0)
				{
					WeaponGroups.Add(ObstacleGroup{Torso, WeaponShape.Num(), 1});
				}
				WeaponShape.Add(Torso);
			}
		}
		// And the breasts (sneed 2026-12-02: "the AK makes the arm go through the body"): the capsule is the ribcage only,
		// so the forearm of a gun carried before the chest sank into a large bust. A ball on each breast bone, sized by the
		// shoulder width and the breasts' size (volume, so the radius grows as its cube root).
		const FVector Ahead = Forward.GetSafeNormal();
		for (const FBoneReference* Breast : {&BreastL, &BreastR})
		{
			if (!bGunFitted && FVector::Dist(ShoulderL, ShoulderR) > 5.0 && !Ahead.IsNearlyZero() && Breast->IsValidToEvaluate(Container))
			{
				const FVector At = Output.Pose.GetComponentSpaceTransform(Breast->GetCompactPoseIndex(Container)).GetLocation();
				const colony::soft::Ball Size = colony::soft::breastBall(MhV(ShoulderL), MhV(ShoulderR), MhV(Ahead), BreastMass, Breast == &BreastR);
				const V3 Middle = add(MhV(At), Size.middle);
				const Capsule Ball{Middle, Middle, Size.radius};
				if (WeaponGroups.Num() > 0)
				{
					WeaponGroups.Add(ObstacleGroup{Ball, WeaponShape.Num(), 1});
				}
				WeaponShape.Add(Ball);
			}
		}
	}
	Clip[0] = Clip[1] = 0.0f;
	ClipTubes[0] = ClipTubes[1] = 0;
	ClipNatural[0] = ClipNatural[1] = 0.0f;
	// A bow from the waist for a goal that allows it (free hand mode reaching for the ground, sneed 2026-12-03): the
	// torso tips about the body's right axis at the waist just far enough to bring the shoulder within the arm's reach.
	FQuat BowQuat = FQuat::Identity;
	FVector BowPivot = FVector::ZeroVector;
	BowAngle = 0.0f;
	const FVector BowAxis = Right.GetSafeNormal();
	if (Waist.IsValidToEvaluate(Container) && !BowAxis.IsNearlyZero())
	{
		const FCompactPoseBoneIndex WaistI = Waist.GetCompactPoseIndex(Container);
		const FTransform WaistT = Output.Pose.GetComponentSpaceTransform(WaistI);
		BowPivot = WaistT.GetLocation();
		int32 BowSide = INDEX_NONE;
		for (int32 Side = 0; Side < 2; ++Side)
		{
			FTransform GoalT;
			if (Arms[Side].bValid && Goals[Side].bBow && Goals[Side].Alpha > 0.0f && GoalInComponent(Goals[Side], GoalT))
			{
				BowSide = Side;
			}
		}
		if (BowSide != INDEX_NONE)
		{
			const FArm& A = Arms[BowSide];
			FTransform GoalT;
			GoalInComponent(Goals[BowSide], GoalT);
			const FVector Sh = Output.Pose.GetComponentSpaceTransform(A.Upper.GetCompactPoseIndex(Container)).GetLocation();
			const FVector El = Output.Pose.GetComponentSpaceTransform(A.Lower.GetCompactPoseIndex(Container)).GetLocation();
			const FVector Wr = Output.Pose.GetComponentSpaceTransform(A.Hand.GetCompactPoseIndex(Container)).GetLocation();
			const double Reach = (FVector::Dist(Sh, El) + FVector::Dist(El, Wr)) * Human.reachShare * 0.97;
			const auto BowCost = [&](double Radians)
			{
				const FVector Moved = BowPivot + FQuat(BowAxis, Radians).RotateVector(Sh - BowPivot);
				return FMath::Max(0.0, FVector::Dist(Moved, GoalT.GetLocation()) - Reach) + 0.05 * FMath::Abs(FMath::RadiansToDegrees(Radians));
			};
			double Best = 0.0;
			double BestCost = BowCost(0.0);
			for (int32 Step = -28; Step <= 28; ++Step)  // up to 70 degrees either way (which way is forward depends on the rig)
			{
				const double Radians = FMath::DegreesToRadians(2.5 * Step);
				const double Cost = BowCost(Radians);
				if (Cost < BestCost - 1e-6)
				{
					Best = Radians;
					BestCost = Cost;
				}
			}
			const float BowAlpha = FMath::Clamp(Goals[BowSide].Alpha, 0.0f, 1.0f);
			if (FMath::Abs(Best) > 1e-4)
			{
				BowQuat = FQuat(BowAxis, Best * BowAlpha);
				BowAngle = static_cast<float>(FMath::RadiansToDegrees(Best * BowAlpha));
				OutBoneTransforms.Add(FBoneTransform(WaistI, FTransform((BowQuat * WaistT.GetRotation()).GetNormalized(), BowPivot, WaistT.GetScale3D())));
			}
		}
	}
	// A bone above the waist, carried by the bow.
	const auto BowCarry = [&BowQuat, &BowPivot](FTransform& T)
	{
		T.SetLocation(BowPivot + BowQuat.RotateVector(T.GetLocation() - BowPivot));
		T.SetRotation((BowQuat * T.GetRotation()).GetNormalized());
	};
	FQuat ChestQuat = FQuat::Identity;
	FVector ChestPivot = FVector::ZeroVector;
	const float PreviousChest = ChestTurn;
	ChestTurn = 0.0f;
	const FVector UpAxis = Up.GetSafeNormal();
	if (Spine.IsValidToEvaluate(Container) && !UpAxis.IsNearlyZero())
	{
		const FCompactPoseBoneIndex SpineI = Spine.GetCompactPoseIndex(Container);
		FTransform SpineT = Output.Pose.GetComponentSpaceTransform(SpineI);
		BowCarry(SpineT);
		ChestPivot = SpineT.GetLocation();
		FVector ChestShoulder[2], ChestGoal[2];
		double ChestReach[2] = {0.0, 0.0}, ChestNear[2] = {0.0, 0.0};
		bool bChestUse[2] = {false, false};
		float ChestAlpha = 0.0f;
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const FArm& A = Arms[Side];
			FTransform GoalT;
			// A hand under somebody who is laid against this very chest (BodyCarryArms.cpp) never turns it: they turn along, the hand
			// is as far off as before, and the chest swung to and fro 25 degrees a frame with them (carrying in both arms, PC 2027-01-01).
			if (!A.bValid || Goals[Side].bFlatHand || Goals[Side].Alpha <= 0.0f || !GoalInComponent(Goals[Side], GoalT))
			{
				continue;
			}
			const FVector ShAnimated = Output.Pose.GetComponentSpaceTransform(A.Upper.GetCompactPoseIndex(Container)).GetLocation();
			const FVector El = Output.Pose.GetComponentSpaceTransform(A.Lower.GetCompactPoseIndex(Container)).GetLocation();
			const FVector Wr = Output.Pose.GetComponentSpaceTransform(A.Hand.GetCompactPoseIndex(Container)).GetLocation();
			const double Len = FVector::Dist(ShAnimated, El) + FVector::Dist(El, Wr);
			const FVector Sh = BowPivot + BowQuat.RotateVector(ShAnimated - BowPivot);  // where the bow put the shoulder
			ChestShoulder[Side] = Sh;
			ChestGoal[Side] = GoalT.GetLocation();
			ChestReach[Side] = Len * Human.reachShare;
			ChestNear[Side] = Len * 0.45;  // closer than this bunches the arm up
			bChestUse[Side] = Len > 1.0;
			ChestAlpha = FMath::Max(ChestAlpha, FMath::Clamp(Goals[Side].Alpha, 0.0f, 1.0f));
		}
		const auto ChestCost = [&](double Radians)
		{
			const FQuat Q(UpAxis, Radians);
			double Cost = 0.01 * FMath::Abs(FMath::RadiansToDegrees(Radians));
			for (int32 Side = 0; Side < 2; ++Side)
			{
				if (bChestUse[Side])
				{
					const double D = FVector::Dist(ChestPivot + Q.RotateVector(ChestShoulder[Side] - ChestPivot), ChestGoal[Side]);
					const double ReachWeight = Goals[Side].bWeaponGrip ? Goals[Side].Alpha : 1.0;
					Cost += ReachWeight * (FMath::Max(0.0, D - ChestReach[Side]) + FMath::Max(0.0, ChestNear[Side] - D));
				}
			}
			return Cost;
		};
		if (bChestUse[0] || bChestUse[1])
		{
			double Best = 0.0, BestCost = ChestCost(0.0);
			// Turned to bring the hands nearer, the shoulder of a fitted hold went 11 cm round the gun and the forearm through it.
			for (int32 Step = -16; Step <= 16 && !bGunFitted; ++Step)
			{
				const double Radians = FMath::DegreesToRadians(2.5 * Step);
				const double Cost = ChestCost(Radians);
				if (Cost < BestCost - 1e-6)
				{
					Best = Radians;
					BestCost = Cost;
				}
			}
			// A shallow minimum can switch sides while raising a pole. Turn towards it, even on the
			// way back to zero. A loose arm or an unrelated reach never inherits this turn.
			ChestTurn = static_cast<float>(FMath::RadiansToDegrees(Best * ChestAlpha));
			if ((Goals[0].bWeaponGrip && Goals[0].Alpha > 0.0f) || (Goals[1].bWeaponGrip && Goals[1].Alpha > 0.0f))
			{
				ChestTurn = FMath::FInterpConstantTo(PreviousChest, ChestTurn, GripDelta, 300.0f);
			}
			if (FMath::Abs(ChestTurn) > 0.001f)
			{
				ChestQuat = FQuat(UpAxis, FMath::DegreesToRadians(ChestTurn));
				OutBoneTransforms.Add(FBoneTransform(SpineI, FTransform((ChestQuat * SpineT.GetRotation()).GetNormalized(), ChestPivot, SpineT.GetScale3D())));
				if (Neck.IsValidToEvaluate(Container))
				{
					const FCompactPoseBoneIndex NeckI = Neck.GetCompactPoseIndex(Container);
					FTransform NeckT = Output.Pose.GetComponentSpaceTransform(NeckI);
					BowCarry(NeckT);
					OutBoneTransforms.Add(FBoneTransform(NeckI, FTransform(NeckT.GetRotation(), ChestPivot + ChestQuat.RotateVector(NeckT.GetLocation() - ChestPivot), NeckT.GetScale3D())));
				}
			}
		}
	}
	// A bone under the chest, carried by its turn.
	const auto ChestCarry = [&ChestQuat, &ChestPivot, &BowCarry](FTransform& T)
	{
		BowCarry(T);
		T.SetLocation(ChestPivot + ChestQuat.RotateVector(T.GetLocation() - ChestPivot));
		T.SetRotation((ChestQuat * T.GetRotation()).GetNormalized());
	};

	for (const int32 Side : Order)
	{
		const FMakeHumanHandGoal& Goal = Goals[Side];
		FArm& Arm = Arms[Side];
		const float GoalAlpha = FMath::Clamp(Goal.Alpha, 0.0f, 1.0f);
		const bool bContinueGrip = Arm.bHeldLastFrame && Goal.bWeaponGrip;
		Arm.bHeldLastFrame = Arm.bValid && GoalAlpha > 0.0f && Goal.bWeaponGrip;
		if (!Arm.bValid || GoalAlpha <= 0.0f)
		{
			continue;
		}
		const bool bRight = Side == 1;
		const FCompactPoseBoneIndex UpperI = Arm.Upper.GetCompactPoseIndex(Container);
		const FCompactPoseBoneIndex LowerI = Arm.Lower.GetCompactPoseIndex(Container);
		const FCompactPoseBoneIndex HandI = Arm.Hand.GetCompactPoseIndex(Container);
		// As animated (the hand's frame below is read from these: its knuckles move rigidly with the hand bone), then
		// carried by the chest's turn.
		const FTransform HandAnimated = Output.Pose.GetComponentSpaceTransform(HandI);
		FTransform UpperT = Output.Pose.GetComponentSpaceTransform(UpperI);
		FTransform LowerT = Output.Pose.GetComponentSpaceTransform(LowerI);
		FTransform HandT = HandAnimated;
		ChestCarry(UpperT);
		ChestCarry(LowerT);
		ChestCarry(HandT);
		const double UpperLen = FVector::Dist(UpperT.GetLocation(), LowerT.GetLocation());
		const double LowerLen = FVector::Dist(LowerT.GetLocation(), HandT.GetLocation());
		if (UpperLen < 1.0 || LowerLen < 1.0)
		{
			continue;
		}

		// The goal in component space.
		FTransform Target = Goal.Target;
		if (Goal.Space == EMakeHumanGoalSpace::Anchor)
		{
			FBoneReference AnchorBone;
			AnchorBone.BoneName = Goal.Anchor;
			if (AnchorBone.Initialize(Container) && AnchorBone.IsValidToEvaluate(Container))
			{
				Target.AddToTranslation(Output.Pose.GetComponentSpaceTransform(AnchorBone.GetCompactPoseIndex(Container)).GetLocation());
			}
		}
		else if (Goal.Space == EMakeHumanGoalSpace::AnchorFull)
		{
			FBoneReference AnchorBone;
			AnchorBone.BoneName = Goal.Anchor;
			if (AnchorBone.Initialize(Container) && AnchorBone.IsValidToEvaluate(Container))
			{
				FTransform AnchorCS = Output.Pose.GetComponentSpaceTransform(AnchorBone.GetCompactPoseIndex(Container));
				AnchorCS.SetScale3D(FVector::OneVector);
				Target = Goal.Target * AnchorCS;
			}
		}
		else if (Goal.Space == EMakeHumanGoalSpace::OtherHand)
		{
			const int32 Other = 1 - Side;
			FTransform OtherHand = bFinal[Other] ? FinalHand[Other] : FTransform::Identity;
			if (!bFinal[Other])
			{
				if (!Arms[Other].bValid)
				{
					continue;
				}
				OtherHand = Output.Pose.GetComponentSpaceTransform(Arms[Other].Hand.GetCompactPoseIndex(Container));
				ChestCarry(OtherHand);
			}
			OtherHand.SetScale3D(FVector::OneVector);
			Target = Goal.Target * OtherHand;
			// A weapon held on the other hand's grip (no place: the old two-handed hold) carries its shape in that hand's
			// space, so this arm keeps out of it too.
			if (WeaponShape.Num() == 0 && Goal.Obstacles.Num() > 0)
			{
				for (const FMakeHumanCapsule& C : Goal.Obstacles.Tubes)
				{
					WeaponShape.Add(Capsule{MhV(OtherHand.TransformPosition(C.A)), MhV(OtherHand.TransformPosition(C.B)), static_cast<double>(C.Radius)});
				}
				for (const FMakeHumanShape::FGroup& G : Goal.Obstacles.Groups)
				{
					WeaponGroups.Add(ObstacleGroup{Capsule{MhV(OtherHand.TransformPosition(G.Bound.A)), MhV(OtherHand.TransformPosition(G.Bound.B)),
						static_cast<double>(G.Bound.Radius)}, G.First, G.Count});
				}
				GunTubes = WeaponShape.Num();
			}
		}
		else if (Goal.Space == EMakeHumanGoalSpace::Shifted)
		{
			Target = HandT;
			Target.AddToTranslation(Goal.Target.GetLocation());
		}
		GoalCS[Side] = Target;

		// A grip past the arm's reach brings the shoulder girdle forward towards it (the clavicle turns, as a person
		// reaching out does), at most 25 degrees, before the arm is solved; the arm itself is never stretched.
		ShoulderReach[Side] = 0.0f;
		if (Arm.Clavicle.IsValidToEvaluate(Container))
		{
			const FCompactPoseBoneIndex ClavI = Arm.Clavicle.GetCompactPoseIndex(Container);
			FTransform ClavT = Output.Pose.GetComponentSpaceTransform(ClavI);
			ChestCarry(ClavT);
			const FVector Pivot = ClavT.GetLocation();
			const FVector Shoulder = UpperT.GetLocation();
			const double MaxReach = (UpperLen + LowerLen) * Human.reachShare;
			const double Over = FVector::Dist(Shoulder, Target.GetLocation()) - MaxReach;
			const FVector ToShoulder = Shoulder - Pivot;
			const FVector ToGoal = Target.GetLocation() - Pivot;
			const FVector Axis = FVector::CrossProduct(ToShoulder, ToGoal).GetSafeNormal();
			if (Over > 0.0 && ToShoulder.Size() > 2.0 && !Axis.IsNearlyZero())
			{
				// Turn by as much as closes the gap (found along the shoulder's arc), at most 25 degrees, and never past
				// the line to the goal.
				const double Between = FMath::Acos(FMath::Clamp(FVector::DotProduct(ToShoulder.GetSafeNormal(), ToGoal.GetSafeNormal()), -1.0, 1.0));
				double Lo = 0.0, Hi = FMath::Min(FMath::DegreesToRadians(25.0), Between);
				for (int32 Step = 0; Step < 14; ++Step)
				{
					const double Mid = (Lo + Hi) * 0.5;
					const FVector Moved = Pivot + FQuat(Axis, Mid).RotateVector(ToShoulder);
					(FVector::Dist(Moved, Target.GetLocation()) > MaxReach ? Lo : Hi) = Mid;
				}
				const double Angle = Hi * GoalAlpha;
				const FQuat Turn(Axis, Angle);
				const auto Swing = [&Turn, &Pivot](FTransform& T)
				{
					T.SetLocation(Pivot + Turn.RotateVector(T.GetLocation() - Pivot));
					T.SetRotation((Turn * T.GetRotation()).GetNormalized());
				};
				FTransform ClavNew = ClavT;
				ClavNew.SetRotation((Turn * ClavT.GetRotation()).GetNormalized());
				Swing(UpperT);
				Swing(LowerT);
				Swing(HandT);
				OutBoneTransforms.Add(FBoneTransform(ClavI, FTransform(ClavNew.GetRotation(), Pivot, ClavT.GetScale3D())));
				ShoulderReach[Side] = static_cast<float>(FVector::Dist(Shoulder, UpperT.GetLocation()));
			}
		}
		// Still out of reach with the other hand on the same weapon: the second hand (the support hand) slides back along the weapon towards
		// the other grip (a support hand further back on the fore-end), at most 20 cm.
		{
			const double MaxReach = (UpperLen + LowerLen) * Human.reachShare;
			const double Over = FVector::Dist(UpperT.GetLocation(), Target.GetLocation()) - MaxReach;
			FTransform OtherGoal;
			const int32 Other = 1 - Side;
			if (!Goal.bFixedGrip && Side == Order[1] && Over > 0.0 && Arms[Other].bValid && Goals[Other].Alpha > 0.0f && GoalInComponent(Goals[Other], OtherGoal))
			{
				const FVector Along = OtherGoal.GetLocation() - Target.GetLocation();
				const FVector Way = Along.GetSafeNormal();
				// As far back as brings the grip onto the arm's reach, which is more than the shortfall where the arm crosses the weapon
				// at a slant (a small body with a carbine stayed 4 cm short, PR 730); where no point of the weapon is in reach, the nearest.
				const FVector Out = Target.GetLocation() - UpperT.GetLocation();
				const double Toward = -FVector::DotProduct(Out, Way);
				const double Root = Toward * Toward - (Out.SizeSquared() - MaxReach * MaxReach);
				const double Slide = FMath::Min3(Root > 0.0 ? Toward - FMath::Sqrt(Root) : Toward, 20.0, FMath::Max(Along.Size() * 0.6, Along.Size() - 10.0));
				if (Slide > 0.0)
				{
					Target.AddToTranslation(Way * Slide);
					GoalCS[Side] = Target;
				}
			}
		}
		const FVector S = UpperT.GetLocation(), E0 = LowerT.GetLocation(), W0 = HandT.GetLocation();
		FQuat WantRot = Goal.bRotation ? Target.GetRotation() : HandT.GetRotation();

		// The hand's frame as animated (finger direction and palm normal from its knuckles), carried to the goal's turn by
		// the hand bone's own rotation (as animated too).
		const auto Loc = [&Output, &Container](const FBoneReference& B) { return Output.Pose.GetComponentSpaceTransform(B.GetCompactPoseIndex(Container)).GetLocation(); };
		FVector Tip = FVector::ZeroVector;
		const bool bTip = Arm.IndexTip.IsValidToEvaluate(Container);
		if (bTip)
		{
			Tip = Loc(Arm.IndexTip);
		}
		FVector Fingers0, Palm0;
		const bool bHandFrame = MhHandFrame(HandAnimated.GetLocation(), Loc(Arm.Index), Loc(Arm.Pinky), Loc(Arm.Middle), bTip ? &Tip : nullptr, bRight, Fingers0, Palm0);
		FVector FingersWant = FVector::ZeroVector, PalmWant = FVector::ZeroVector;
		if (bHandFrame)
		{
			const FQuat AnimatedInv = HandAnimated.GetRotation().Inverse();
			FingersWant = WantRot.RotateVector(AnimatedInv.RotateVector(Fingers0));
			PalmWant = WantRot.RotateVector(AnimatedInv.RotateVector(Palm0));
		}

		// The arm's flesh against the weapon: the upper arm's and forearm's thickness from their lengths; the forearm's
		// end at the wrist rests on the grip it holds, and the top of the upper arm is the shoulder's ball, which a butt
		// in the shoulder pocket touches.
		// With the body's own tubes (each its own group when the weapon's come in groups): the chest and breasts only where
		// the gun torso isn't there already (its round tube is tuned for the holds).
		TArray<Capsule> ArmTubes = WeaponShape;
		TArray<ObstacleGroup> ArmGroups = WeaponGroups;
		{
			const bool bGunTorso = ClearRadius > 1.0 && WeaponShape.Num() > 0;
			for (int32 i = 0; i < BodyTubes.Num() && !bGunFitted; ++i)
			{
				const bool bChestOrBreast = i < BodyChestTubes || (BodyBreastFirst != INDEX_NONE && i >= BodyBreastFirst && i < BodyBreastFirst + 2);
				if (bGunTorso && bChestOrBreast)
				{
					continue;
				}
				if (ArmGroups.Num() > 0)
				{
					ArmGroups.Add(ObstacleGroup{BodyTubes[i], ArmTubes.Num(), 1});
				}
				ArmTubes.Add(BodyTubes[i]);
			}
		}
		ArmObstacles Shape;
		Shape.items = ArmTubes.GetData();
		Shape.count = ArmTubes.Num();
		Shape.groups = ArmGroups.GetData();
		Shape.groupCount = ArmGroups.Num();
		Shape.bodyFirst = GunTubes > 0 ? GunTubes : -1;
		ClipTubes[Side] = Shape.count;
		if (WeaponShape.Num() > 0)
		{
			ClipFirstTube = MhF(WeaponShape[0].a);
		}
		Shape.upperRadius = UpperLen * MhArmUpperThick;
		Shape.lowerRadius = LowerLen * MhArmLowerThick;
		Shape.handFree = LowerLen * (bRight ? MhArmMainHandFree : MhArmOffHandFree);
		Shape.shoulderFree = UpperLen * MhArmShoulderFree;
		Shape.skin = MhArmSkin;

		// The elbow's pole, then the hinge solve (no stretching, never folded past the limit).
		Swivel[Side] = 0.0f;
		V3 Pole;
		if (Goal.Space == EMakeHumanGoalSpace::Shifted)
		{
			// The elbow where the clip has it, gone half the way with the hand.
			Pole = MhV(E0 + (Target.GetLocation() - W0) * 0.5 - (S + Target.GetLocation()) * 0.5);
		}
		else if (Goal.bElbowPoint)
		{
			Pole = MhV(Goal.ElbowPoint - (S + Target.GetLocation()) * 0.5);
		}
		else if (!Goal.Pole.IsNearlyZero())
		{
			Pole = MhV(Goal.Pole);
		}
		else
		{
			const auto GripPole = [&](const FVector& Wrist)
			{
				const V3 Natural = naturalPole(MhV(S), MhV(Wrist), BodyUp, BodyForward, BodyRight, bRight);
				if (Goal.TuckWeight <= 0.0f)
				{
					return Natural;
				}
				const V3 Tucked = normal(MhV(Goal.ElbowPoint - (S + Wrist) * 0.5));
				return normal(add(mul(Natural, 1.0 - Goal.TuckWeight), mul(Tucked, Goal.TuckWeight)));
			};
			Pole = GripPole(Target.GetLocation());
			// A grip that sets the hand's turn swings the elbow round to where the wrist can take it (a rifle's grip
			// hand lifts its elbow out to the side) rather than bending the wrist past its range.
			// A hand round a round shaft (a support hand under a fore-end, on a spear's shaft) may also turn about it, up
			// to RollFree degrees either way: the turn and the elbow's swing are chosen together.
			if (Goal.bRotation && bHandFrame && bLimits)
			{
				const FQuat AnimatedInv = HandAnimated.GetRotation().Inverse();
				const FVector RollAxis = Target.TransformVectorNoScale(Goal.RollAxis).GetSafeNormal();
				const FVector RollPoint = Target.TransformPosition(Goal.RollPoint);
				const float RollSpan = RollAxis.IsNearlyZero() ? 0.0f : FMath::Clamp(Goal.RollFree, 0.0f, 180.0f);
				const int32 RollSteps = FMath::CeilToInt(RollSpan / 22.5f);
				double BestCost = 1e18;
				FTransform BestTarget = Target;
				float BestRoll = 0.0f;
				SwivelChoice Best;
				Best.pole = Pole;
				for (int32 Step = -RollSteps; Step <= RollSteps; ++Step)
				{
					const float Roll = RollSteps > 0 ? RollSpan * static_cast<float>(Step) / static_cast<float>(RollSteps) : 0.0f;
					FTransform Rolled = Target;
					if (FMath::Abs(Roll) > KINDA_SMALL_NUMBER)
					{
						const FQuat RollQ(RollAxis, FMath::DegreesToRadians(Roll));
						Rolled.SetRotation((RollQ * Target.GetRotation()).GetNormalized());
						Rolled.SetLocation(RollPoint + RollQ.RotateVector(Target.GetLocation() - RollPoint));
					}
					const FQuat RolledRot = Rolled.GetRotation();
					const SwivelChoice Swing = chooseSwivel(MhV(S), UpperLen, LowerLen, MhV(Rolled.GetLocation()),
						GripPole(Rolled.GetLocation()),
						HandFrame{MhV(RolledRot.RotateVector(AnimatedInv.RotateVector(Fingers0))), MhV(RolledRot.RotateVector(AnimatedInv.RotateVector(Palm0)))},
						BodyUp, BodyForward, BodyRight, bRight, Human, Arm.NeutralFlex, Arm.NeutralDeviation, 100.0, Arm.LastSwivel, Shape);
					const double Cost = Swing.excess * 4.0 + Swing.clipCost + FMath::Abs(Swing.swivel) * 0.1 +
						FMath::Abs(Swing.swivel - Arm.LastSwivel) * 0.06 + FMath::Abs(Roll) * 0.05 + FMath::Abs(Roll - Arm.LastRoll) * 0.04;
					if (Cost < BestCost - 1e-9)
					{
						BestCost = Cost;
						BestTarget = Rolled;
						BestRoll = Roll;
						Best = Swing;
					}
				}
				if (!BestTarget.Equals(Target, 1e-4))
				{
					Target = BestTarget;
					WantRot = Target.GetRotation();
					FingersWant = WantRot.RotateVector(AnimatedInv.RotateVector(Fingers0));
					PalmWant = WantRot.RotateVector(AnimatedInv.RotateVector(Palm0));
					GoalCS[Side] = Target;
				}
				// Two clear bend planes can trade places in a single frame. Travel around the
				// shoulder-wrist line to the new one, so the wrist stays on the moving grip.
				if (bContinueGrip)
				{
					// It goes round quicker while the way there leads through the gun.
					const V3 GripAxis = normal(sub(MhV(Target.GetLocation()), MhV(S)));
					const double SwingTo = Best.swivel;
					for (int32 Pace = 1; Pace <= 3; ++Pace)
					{
						const double TurnStep = 600.0 * Pace * GripDelta;
						Best.swivel = FMath::Clamp(SwingTo, Arm.LastSwivel - TurnStep, Arm.LastSwivel + TurnStep);
						const ArmSolve Passing = solveArm(MhV(S), UpperLen, LowerLen, MhV(Target.GetLocation()),
							rotate(GripPole(Target.GetLocation()), GripAxis, Best.swivel), Human);
						if (Best.swivel == SwingTo || armClip(MhV(S), Passing.elbow, Passing.wrist, Shape) <= Best.clip + 1.0)
						{
							break;
						}
						// The whole way is through the gun: across at once. Held halfway, both sides were as near, it changed its
						// mind every frame and the arm stayed in the gun (EMP launcher, tech shotgun, PC 2027-01-01).
						if (Pace == 3)
						{
							Best.swivel = SwingTo;
						}
					}
					Best.pole = rotate(GripPole(Target.GetLocation()), GripAxis, Best.swivel);
				}
				Pole = Best.pole;
				Swivel[Side] = static_cast<float>(Best.swivel);
				Arm.LastSwivel = Best.swivel;
				Arm.LastRoll = BestRoll;
			}
		}
		// Any other elbow aim (a given pole or elbow point, a goal with no hand turn) still swings round a held weapon when
		// its own way would put the arm through it: the least swing that clears it (sneed 2026-11-30, PC run 3: the old
		// two-handed hold's off arm aimed its elbow out to the left, so the forearm crossed through the grenade launcher).
		if (Shape.count > 0 && Swivel[Side] == 0.0f && !(Goal.bRotation && bHandFrame && bLimits && Goal.Pole.IsNearlyZero() && !Goal.bElbowPoint))
		{
			const V3 Axis = normal(sub(MhV(Target.GetLocation()), MhV(S)));
			const auto SwingCost = [&](double Degrees, double& OutClip)
			{
				const ArmSolve Try = solveArm(MhV(S), UpperLen, LowerLen, MhV(Target.GetLocation()), rotate(Pole, Axis, Degrees), Human);
				const double ClipCost = armClipCost(MhV(S), Try.elbow, Try.wrist, Shape, nullptr);
				OutClip = ClipCost;
				return ClipCost + FMath::Abs(Degrees) * 0.1 + FMath::Abs(Degrees - Arm.LastSwivel) * 0.06;
			};
			double ClipHere = 0.0;
			double BestCost = SwingCost(0.0, ClipHere);
			double Best = 0.0;
			if (ClipHere > 0.0 || FMath::Abs(Arm.LastSwivel) > 0.5)
			{
				for (int32 Step = -10; Step <= 10; ++Step)
				{
					double ClipTry = 0.0;
					const double Cost = SwingCost(10.0 * Step, ClipTry);
					if (Cost < BestCost - 1e-9)
					{
						BestCost = Cost;
						Best = 10.0 * Step;
					}
				}
				const double Coarse = Best;
				for (int32 Step = -4; Step <= 4; ++Step)
				{
					double ClipTry = 0.0;
					const double Degrees = Coarse + 2.0 * Step;
					const double Cost = FMath::Abs(Degrees) <= 100.0 ? SwingCost(Degrees, ClipTry) : 1e18;
					if (Cost < BestCost - 1e-9)
					{
						BestCost = Cost;
						Best = Degrees;
					}
				}
			}
			if (length(Axis) > 0.5)
			{
				Pole = rotate(Pole, Axis, Best);
			}
			Swivel[Side] = static_cast<float>(Best);
			Arm.LastSwivel = Best;
		}
		const ArmSolve Solve = solveArm(MhV(S), UpperLen, LowerLen, MhV(Target.GetLocation()), Pole, Human);
		ClipShoulder[Side] = S;
		if (Shape.count > 0)
		{
			Clip[Side] = static_cast<float>(armClip(MhV(S), Solve.elbow, Solve.wrist, Shape));
			const ArmSolve Natural = solveArm(MhV(S), UpperLen, LowerLen, MhV(Target.GetLocation()),
				naturalPole(MhV(S), MhV(Target.GetLocation()), BodyUp, BodyForward, BodyRight, bRight), Human);
			ClipNatural[Side] = static_cast<float>(armClip(MhV(S), Natural.elbow, Natural.wrist, Shape));
		}
		const FVector E1 = MhF(Solve.elbow), W1 = MhF(Solve.wrist);
		const FVector U0 = (E0 - S).GetSafeNormal(), L0 = (W0 - E0).GetSafeNormal();
		const FVector U1 = (E1 - S).GetSafeNormal(), L1 = (W1 - E1).GetSafeNormal();

		// The elbow's hinge as the animation has it (kept from the last bent pose when the clip's arm is straight).
		const V3 Seen = medialHinge(MhV(U0), MhV(L0), BodyUp, BodyForward, BodyRight, bRight);
		if (length(Seen) > 0.5)
		{
			Arm.HingeInUpper = UpperT.GetRotation().UnrotateVector(MhF(Seen));
			Arm.bHinge = true;
		}
		FVector HingeNow;
		if (Arm.bHinge)
		{
			HingeNow = UpperT.GetRotation().RotateVector(Arm.HingeInUpper);
		}
		else
		{
			// Never seen bent: as if the forearm swung forward from the upper arm.
			const FVector Ahead = (Forward - U0 * FVector::DotProduct(Forward, U0)).GetSafeNormal();
			HingeNow = MhF(medialHinge(MhV(U0), MhV(Ahead.IsNearlyZero() ? Up : Ahead), BodyUp, BodyForward, BodyRight, bRight));
		}

		// Upper arm: turned onto its new line, then rolled so its hinge is the new bend's (the elbow bends only as a hinge).
		const FQuat R1 = FQuat::FindBetweenNormals(U0, U1);
		FQuat UpperRot = R1 * UpperT.GetRotation();
		const FVector HingeWant = MhF(medialHinge(MhV(U1), MhV(L1), BodyUp, BodyForward, BodyRight, bRight));
		if (!HingeWant.IsNearlyZero() && !HingeNow.IsNearlyZero())
		{
			const FVector H1 = R1.RotateVector(HingeNow);
			const FVector A = (H1 - U1 * FVector::DotProduct(H1, U1)).GetSafeNormal();
			const FVector B = (HingeWant - U1 * FVector::DotProduct(HingeWant, U1)).GetSafeNormal();
			if (!A.IsNearlyZero() && !B.IsNearlyZero())
			{
				const double Roll = FMath::Atan2(FVector::DotProduct(FVector::CrossProduct(A, B), U1), FVector::DotProduct(A, B));
				UpperRot = FQuat(U1, Roll) * UpperRot;
			}
		}
		// Forearm: carried by the upper arm, then turned about the hinge onto its new line.
		const FQuat UpperDelta = UpperRot * UpperT.GetRotation().Inverse();
		const FQuat LowerCarried = UpperDelta * LowerT.GetRotation();
		const FVector LCarried = UpperDelta.RotateVector(L0).GetSafeNormal();
		const FQuat LowerRot = FQuat::FindBetweenNormals(LCarried, L1) * LowerCarried;

		// Hand: the goal's turn, brought inside the forearm's twist and the wrist's bend.
		FQuat HandRot = WantRot;
		if (bHandFrame)
		{
			const FQuat HandInv = HandAnimated.GetRotation().Inverse();
			Wanted[Side] = measureArm(MhV(S), MhV(E1), MhV(W1), MhV(FingersWant), MhV(PalmWant), MhV(HingeWant), Arm.NeutralFlex, Arm.NeutralDeviation);
			if (bLimits && !HingeWant.IsNearlyZero())
			{
				const HandFrame Got = clampHand(MhV(L1), MhV(HingeWant), HandFrame{MhV(FingersWant), MhV(PalmWant)}, Human, Arm.NeutralFlex,
					Arm.NeutralDeviation);
				const FVector FingersGot = MhF(Got.fingers), PalmGot = MhF(Got.palm);
				if (!FingersGot.Equals(FingersWant, 1e-5) || !PalmGot.Equals(PalmWant, 1e-5))
				{
					const FQuat From = FRotationMatrix::MakeFromXY(FingersWant, PalmWant).ToQuat();
					const FQuat To = FRotationMatrix::MakeFromXY(FingersGot, PalmGot).ToQuat();
					HandRot = (To * From.Inverse()) * WantRot;
				}
			}
			Measured[Side] = measureArm(MhV(S), MhV(E1), MhV(W1), MhV(HandRot.RotateVector(HandInv.RotateVector(Fingers0))),
				MhV(HandRot.RotateVector(HandInv.RotateVector(Palm0))), MhV(HingeWant), Arm.NeutralFlex, Arm.NeutralDeviation);
		}
		HandRot.Normalize();

		// Blended in by the goal's alpha, the bones rebuilt down the chain so they keep their lengths.
		const FQuat UpperB = FQuat::Slerp(UpperT.GetRotation(), UpperRot, GoalAlpha).GetNormalized();
		const FQuat LowerB = FQuat::Slerp(LowerT.GetRotation(), LowerRot, GoalAlpha).GetNormalized();
		const FQuat HandB = FQuat::Slerp(HandT.GetRotation(), HandRot, GoalAlpha).GetNormalized();
		const FVector EB = S + UpperB.RotateVector(UpperT.GetRotation().UnrotateVector(E0 - S));
		const FVector WB = EB + LowerB.RotateVector(LowerT.GetRotation().UnrotateVector(W0 - E0));
		OutBoneTransforms.Add(FBoneTransform(UpperI, FTransform(UpperB, S, UpperT.GetScale3D())));
		OutBoneTransforms.Add(FBoneTransform(LowerI, FTransform(LowerB, EB, LowerT.GetScale3D())));
		OutBoneTransforms.Add(FBoneTransform(HandI, FTransform(HandB, WB, HandT.GetScale3D())));
		FinalHand[Side] = FTransform(HandB, WB);
		CurlAdded[Side] = 0.0f;
		if ((Goal.bCurl || Goal.bFlatHand) && bHandFrame)
		{
			CurlAdded[Side] = MhCurlFingers(Output, Container, Arm, HandAnimated, FTransform(HandB, WB, HandT.GetScale3D()), Fingers0, Palm0, GoalAlpha, Goal.CurlWrap, Goal.bFlatHand, OutBoneTransforms);
		}
		bFinal[Side] = true;
		ShortBy[Side] = static_cast<float>(Solve.shortBy);
		bSolved[Side] = true;
		SolvedAlpha[Side] = GoalAlpha;
		if (BodyTubes.Num() > 0)
		{
			BodyClipFinal[Side] = static_cast<float>(bodyClip(MhV(S), MhV(EB), MhV(WB), BodyObstaclesFor(UpperLen, LowerLen, bRight), BodyHandBall(LowerLen)));
		}
	}
	// Arms with no goal this pose (most clips' arms): kept out of the body as animated (docs/design/weapon-hold.md "Arms
	// clear of the body"). Left exactly as the clip has them unless they sink in past the deadband; then the elbow swings
	// round the shoulder-wrist line (the hand, and anything in it, stays where the clip put it), or failing that the hand
	// comes out. The swing eases back over frames once the clip clears.
	for (int32 Side = 0; Side < 2; ++Side)
	{
		FArm& Arm = Arms[Side];
		if (bSolved[Side] || !Arm.bValid || BodyTubes.Num() == 0)
		{
			if (!bSolved[Side])
			{
				BodySwivel[Side] = 0.0f;
			}
			continue;
		}
		const bool bRight = Side == 1;
		const FCompactPoseBoneIndex UpperI = Arm.Upper.GetCompactPoseIndex(Container);
		const FCompactPoseBoneIndex LowerI = Arm.Lower.GetCompactPoseIndex(Container);
		const FCompactPoseBoneIndex HandI = Arm.Hand.GetCompactPoseIndex(Container);
		FTransform UpperT = Output.Pose.GetComponentSpaceTransform(UpperI);
		FTransform LowerT = Output.Pose.GetComponentSpaceTransform(LowerI);
		FTransform HandT = Output.Pose.GetComponentSpaceTransform(HandI);
		ChestCarry(UpperT);
		ChestCarry(LowerT);
		ChestCarry(HandT);
		const FVector S = UpperT.GetLocation(), E0 = LowerT.GetLocation(), W0 = HandT.GetLocation();
		const double UpperLen = FVector::Dist(S, E0), LowerLen = FVector::Dist(E0, W0);
		if (UpperLen < 1.0 || LowerLen < 1.0)
		{
			continue;
		}
		const BodyClear Fix = clearArmOfBody(MhV(S), MhV(E0), MhV(W0), BodyObstaclesFor(UpperLen, LowerLen, bRight), BodySwivel[Side],
			BodyHandBall(LowerLen), MhBodyDeadband);
		BodySwivel[Side] = static_cast<float>(Fix.swivel);
		BodyClipFinal[Side] = static_cast<float>(Fix.clipAfter);
		BodyPushed[Side] = static_cast<float>(Fix.pushed);
		if (!Fix.changed)
		{
			continue;
		}
		const FVector E1 = MhF(Fix.elbow), W1 = MhF(Fix.wrist);
		FQuat UpperRot, LowerRot;
		if (Fix.pushed <= 1e-3)
		{
			// A pure swing: the whole arm turns rigidly about the shoulder-wrist line (the forearm's twist unchanged).
			const FVector Axis = (W0 - S).GetSafeNormal();
			const FVector From = (E0 - S) - Axis * FVector::DotProduct(E0 - S, Axis);
			const FVector To = (E1 - S) - Axis * FVector::DotProduct(E1 - S, Axis);
			if (Axis.IsNearlyZero() || From.IsNearlyZero() || To.IsNearlyZero())
			{
				continue;
			}
			const double Angle = FMath::Atan2(FVector::DotProduct(FVector::CrossProduct(From, To), Axis), FVector::DotProduct(From, To));
			const FQuat Q(Axis, Angle);
			UpperRot = (Q * UpperT.GetRotation()).GetNormalized();
			LowerRot = (Q * LowerT.GetRotation()).GetNormalized();
		}
		else
		{
			const FVector U0 = (E0 - S).GetSafeNormal(), L0 = (W0 - E0).GetSafeNormal();
			const FVector U1 = (E1 - S).GetSafeNormal(), L1 = (W1 - E1).GetSafeNormal();
			const FQuat R1 = FQuat::FindBetweenNormals(U0, U1);
			UpperRot = (R1 * UpperT.GetRotation()).GetNormalized();
			LowerRot = (FQuat::FindBetweenNormals(R1.RotateVector(L0).GetSafeNormal(), L1) * R1 * LowerT.GetRotation()).GetNormalized();
		}
		// Rebuilt down the chain so the bones keep their lengths; the hand keeps its turn (a weapon in it doesn't swing).
		const FVector EB = S + UpperRot.RotateVector(UpperT.GetRotation().UnrotateVector(E0 - S));
		const FVector WB = EB + LowerRot.RotateVector(LowerT.GetRotation().UnrotateVector(W0 - E0));
		OutBoneTransforms.Add(FBoneTransform(UpperI, FTransform(UpperRot, S, UpperT.GetScale3D())));
		OutBoneTransforms.Add(FBoneTransform(LowerI, FTransform(LowerRot, EB, LowerT.GetScale3D())));
		OutBoneTransforms.Add(FBoneTransform(HandI, FTransform(HandT.GetRotation(), WB, HandT.GetScale3D())));
	}
	OutBoneTransforms.Sort(FCompareBoneTransformIndex());
}

float UMakeHumanAnimInstance::TakeLargestTwistRoll()
{
	FMakeHumanTwistNode& Node = GetProxyOnGameThread<FMakeHumanAnimProxy>().Twist;
	if (Node.Twists.IsEmpty())
	{
		return -1.0f;
	}
	const float Largest = Node.LargestRoll;
	Node.LargestRoll = 0.0f;
	return Largest;
}

bool FMakeHumanViewNode::Setup(const FReferenceSkeleton& Ref)
{
	Spine.Reset();
	for (int32 Joint = 1; Joint <= 5; ++Joint)
	{
		const FName Name(*FString::Printf(TEXT("spine_%02d"), Joint));
		if (Ref.FindBoneIndex(Name) != INDEX_NONE)
		{
			Spine.Emplace_GetRef().BoneName = Name;
		}
	}
	Neck.BoneName = TEXT("neck_01");
	bool bWhole = !Spine.IsEmpty() && Ref.FindBoneIndex(Neck.BoneName) != INDEX_NONE;
	static const TCHAR* const ViewFingers[4] = {TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky")};
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const TCHAR* S = Side == 1 ? TEXT("r") : TEXT("l");
		Clavicle[Side].BoneName = FName(*FString::Printf(TEXT("clavicle_%s"), S));
		Upper[Side].BoneName = FName(*FString::Printf(TEXT("upperarm_%s"), S));
		Lower[Side].BoneName = FName(*FString::Printf(TEXT("lowerarm_%s"), S));
		Hand[Side].BoneName = FName(*FString::Printf(TEXT("hand_%s"), S));
		for (int32 J = 0; J < 3; ++J)
		{
			for (int32 F = 0; F < 4; ++F)
			{
				Finger[Side][F][J].BoneName = FName(*FString::Printf(TEXT("%s_%02d_%s"), ViewFingers[F], J + 1, S));
			}
			Thumb[Side][J].BoneName = FName(*FString::Printf(TEXT("thumb_%02d_%s"), J + 1, S));
		}
		for (const FBoneReference* Bone : {&Clavicle[Side], &Upper[Side], &Lower[Side], &Hand[Side]})
		{
			bWhole = bWhole && Ref.FindBoneIndex(Bone->BoneName) != INDEX_NONE;
		}
	}
	return bWhole;
}

void FMakeHumanViewNode::InitializeBoneReferences(const FBoneContainer& RequiredBones)
{
	for (FBoneReference& Bone : Spine)
	{
		Bone.Initialize(RequiredBones);
	}
	Neck.Initialize(RequiredBones);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		for (FBoneReference* Bone : {&Clavicle[Side], &Upper[Side], &Lower[Side], &Hand[Side]})
		{
			Bone->Initialize(RequiredBones);
		}
		for (int32 J = 0; J < 3; ++J)
		{
			for (int32 F = 0; F < 4; ++F)
			{
				Finger[Side][F][J].Initialize(RequiredBones);
			}
			Thumb[Side][J].Initialize(RequiredBones);
		}
	}
}

bool FMakeHumanViewNode::IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones)
{
	if (!bOn || !Neck.IsValidToEvaluate(RequiredBones) || Spine.IsEmpty())
	{
		return false;
	}
	for (const FBoneReference& Bone : Spine)
	{
		if (!Bone.IsValidToEvaluate(RequiredBones))
		{
			return false;
		}
	}
	for (int32 Side = 0; Side < 2; ++Side)
	{
		for (const FBoneReference* Bone : {&Clavicle[Side], &Upper[Side], &Lower[Side], &Hand[Side]})
		{
			if (!Bone->IsValidToEvaluate(RequiredBones))
			{
				return false;
			}
		}
	}
	return true;
}

void FMakeHumanViewNode::EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms)
{
	const FBoneContainer& Container = Output.Pose.GetPose().GetBoneContainer();
	const auto At = [&Output, &Container](const FBoneReference& Bone) { return Output.Pose.GetComponentSpaceTransform(Bone.GetCompactPoseIndex(Container)); };
	// The body as it is animated now: the camera rides its neck, and the arms are worked out for its own lengths.
	const FTransform NeckNow = At(Neck);
	Read.Neck = NeckNow.GetLocation();
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FVector C = At(Clavicle[Side]).GetLocation();
		const FVector U = At(Upper[Side]).GetLocation();
		const FVector L = At(Lower[Side]).GetLocation();
		const FVector H = At(Hand[Side]).GetLocation();
		Read.Length[Side][0] = FVector::Dist(C, U);
		Read.Length[Side][1] = FVector::Dist(U, L);
		Read.Length[Side][2] = FVector::Dist(L, H);
		Read.Length[Side][3] = Finger[Side][0][0].IsValidToEvaluate(Container) ? FVector::Dist(H, At(Finger[Side][0][0]).GetLocation()) : 0.0;
	}
	Read.bValid = true;
	const float Share = FMath::Clamp(Arms.Alpha, 0.0f, 1.0f);
	if (Share <= 0.0f)
	{
		return;
	}
	const auto InComponent = [this](const FVector& V) { return View.GetLocation() + View.GetRotation().RotateVector(V / Unit); };
	// A turn from the rest pose, as a bone's place in component space has it.
	const auto Turned = [this, &Container](const FBoneReference& Bone, const FQuat& FromRest)
	{
		const FQuat Rest = MhRefComponent(Container, Bone.GetCompactPoseIndex(Container)).GetRotation();
		return (View.GetRotation() * FromRest * BodyToRest * Rest).GetNormalized();
	};
	const auto Mixed = [](const FTransform& From, const FQuat& Turn, const FVector& Place, float By)
	{
		return FTransform(FQuat::Slerp(From.GetRotation(), Turn, By).GetNormalized(), FMath::Lerp(From.GetLocation(), Place, static_cast<double>(By)), From.GetScale3D());
	};
	const auto Put = [&OutBoneTransforms, &Container](const FBoneReference& Bone, const FTransform& T) { OutBoneTransforms.Add(FBoneTransform(Bone.GetCompactPoseIndex(Container), T)); };

	// The back: bent bit by bit from the hips, which stay where the legs have them, up to the chest, which goes with the arms.
	TArray<FTransform, TInlineAllocator<5>> Was, Now;
	for (const FBoneReference& Bone : Spine)
	{
		Was.Add(At(Bone));
	}
	const int32 Last = Spine.Num() - 1;
	for (int32 I = 0; I <= Last; ++I)
	{
		const float Up = Share * FMath::Pow(static_cast<float>(I + 1) / static_cast<float>(Last + 1), 1.3f);
		const FVector Place = I == 0 ? Was[0].GetLocation() : Now[I - 1].TransformPosition(Was[I - 1].InverseTransformPosition(Was[I].GetLocation()));
		Now.Add(FTransform(FQuat::Slerp(Was[I].GetRotation(), Turned(Spine[I], Arms.Chest), Up).GetNormalized(), Place, Was[I].GetScale3D()));
	}
	const FVector NeckWant = FMath::Lerp(NeckNow.GetLocation(), InComponent(Arms.Neck), static_cast<double>(Share));
	const FVector Miss = NeckWant - Now[Last].TransformPosition(Was[Last].InverseTransformPosition(NeckNow.GetLocation()));
	for (int32 I = 0; I <= Last; ++I)
	{
		Now[I].AddToTranslation(Miss * (static_cast<double>(I + 1) / static_cast<double>(Last + 1)));
		Put(Spine[I], Now[I]);
	}
	Put(Neck, Mixed(NeckNow, Turned(Neck, Arms.Chest), NeckWant, Share));

	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FFirstPersonArms::FArm& Arm = Arms.Arm[Side];
		const float By = Share * FMath::Clamp(Arm.Alpha, 0.0f, 1.0f);
		const FTransform ClavicleWas = At(Clavicle[Side]);
		// An arm left to its animation still hangs on the chest that moved.
		const FTransform Carried = ClavicleWas.GetRelativeTransform(Was[Last]) * Now[Last];
		if (By <= 0.0f)
		{
			Put(Clavicle[Side], Carried);
			continue;
		}
		const auto Rides = [&](const FBoneReference& Bone) { return At(Bone).GetRelativeTransform(Was[Last]) * Now[Last]; };
		Put(Clavicle[Side], Mixed(Carried, Turned(Clavicle[Side], Arm.Clavicle), Carried.GetLocation(), By));
		Put(Upper[Side], Mixed(Rides(Upper[Side]), Turned(Upper[Side], Arm.Upper), InComponent(Arm.Shoulder), By));
		Put(Lower[Side], Mixed(Rides(Lower[Side]), Turned(Lower[Side], Arm.Lower), InComponent(Arm.Elbow), By));
		const FTransform HandWas = At(Hand[Side]);
		const FTransform HandNow = Mixed(Rides(Hand[Side]), Turned(Hand[Side], Arm.Hand), InComponent(Arm.Wrist), By);
		Put(Hand[Side], HandNow);
		for (int32 F = 0; F < 5; ++F)
		{
			FTransform ParentWas = HandWas;
			FTransform ParentNow = HandNow;
			for (int32 J = 0; J < 3; ++J)
			{
				const FBoneReference& Bone = F < 4 ? Finger[Side][F][J] : Thumb[Side][J];
				if (!Bone.IsValidToEvaluate(Container))
				{
					break;
				}
				const FTransform JointWas = At(Bone);
				const FTransform Follows = JointWas.GetRelativeTransform(ParentWas) * ParentNow;
				const FTransform JointNow = Mixed(Follows, Turned(Bone, F < 4 ? Arm.Finger[F][J] : Arm.Thumb[J]), Follows.GetLocation(), By);
				Put(Bone, JointNow);
				ParentWas = JointWas;
				ParentNow = JointNow;
			}
		}
	}
	OutBoneTransforms.Sort(FCompareBoneTransformIndex());
}

void UMakeHumanAnimInstance::SetLeftHandGrip(float Alpha, const FVector& InRightHandOffset, const FVector& InElbowWorld)
{
	FMakeHumanHandGoal Goal;
	Goal.Alpha = Alpha;
	Goal.Space = EMakeHumanGoalSpace::OtherHand;
	Goal.Target = FTransform(InRightHandOffset);
	if (const USkeletalMeshComponent* Mesh = GetSkelMeshComponent(); Mesh && Alpha > 0.0f)
	{
		Goal.bElbowPoint = true;
		Goal.ElbowPoint = Mesh->GetComponentTransform().InverseTransformPosition(InElbowWorld);
	}
	HandGoals[0] = Goal;
}

void UMakeHumanAnimInstance::SetRightHandReach(float Alpha, const FVector& InTargetComponent, const FVector& InElbowComponent)
{
	FMakeHumanHandGoal Goal;
	Goal.Alpha = Alpha;
	Goal.Target = FTransform(InTargetComponent);
	Goal.bElbowPoint = true;
	Goal.ElbowPoint = InElbowComponent;
	HandGoals[1] = Goal;
}

void UMakeHumanAnimInstance::SetArmsAside(float Alpha, const FVector& Ahead, const TArray<FMakeHumanArmBar>& Bars)
{
	ArmsAsideAlpha = FMath::Clamp(Alpha, 0.0f, 1.0f);
	ArmsAsideAhead = Ahead;
	ArmsAsideBars = Bars;
}

void UMakeHumanAnimInstance::SetPairHand(bool bRight, float Alpha, const FVector& Wrist, const FVector& Fingers, const FVector& Palm, const FVector& Elbow, bool bFlatHand)
{
	FMakeHumanHandGoal& Goal = PairHandGoals[bRight ? 1 : 0];
	Goal = FMakeHumanHandGoal();
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	if (Alpha <= 0.0f || !Mesh || Fingers.IsNearlyZero() || Palm.IsNearlyZero())
	{
		return;
	}
	// How the hand bone lies to its own knuckles never changes: as drawn now, turned to the way asked for.
	const TCHAR* S = bRight ? TEXT("r") : TEXT("l");
	const FName HandBone(*FString::Printf(TEXT("hand_%s"), S));
	const auto Loc = [Mesh, S](const TCHAR* Finger) { return Mesh->GetBoneLocation(FName(*FString::Printf(TEXT("%s_01_%s"), Finger, S))); };
	FVector FingersNow, PalmNow;
	if (Mesh->GetBoneIndex(HandBone) == INDEX_NONE ||
		!MhHandFrame(Mesh->GetBoneLocation(HandBone), Loc(TEXT("index")), Loc(TEXT("pinky")), Loc(TEXT("middle")), nullptr, bRight, FingersNow, PalmNow))
	{
		return;
	}
	const FQuat From = FRotationMatrix::MakeFromXY(FingersNow, PalmNow).ToQuat();
	const FQuat To = FRotationMatrix::MakeFromXY(Fingers, Palm).ToQuat();
	const FTransform& C = Mesh->GetComponentTransform();
	const FQuat Hand = (To * From.Inverse()) * Mesh->GetBoneQuaternion(HandBone);
	Goal.Alpha = FMath::Clamp(Alpha, 0.0f, 1.0f);
	Goal.Space = EMakeHumanGoalSpace::Component;
	Goal.Target = FTransform(C.InverseTransformRotation(Hand).GetNormalized(), C.InverseTransformPosition(Wrist));
	Goal.bRotation = true;
	Goal.Pole = C.InverseTransformVectorNoScale(Elbow).GetSafeNormal();
	Goal.bFlatHand = bFlatHand;
}

void UMakeHumanAnimInstance::SetPairShift(bool bRight, float Alpha, const FVector& Shift)
{
	FMakeHumanHandGoal& Goal = PairHandGoals[bRight ? 1 : 0];
	Goal = FMakeHumanHandGoal();
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	if (Alpha <= 0.0f || !Mesh)
	{
		return;
	}
	Goal.Alpha = FMath::Clamp(Alpha, 0.0f, 1.0f);
	Goal.Space = EMakeHumanGoalSpace::Shifted;
	Goal.Target = FTransform(Mesh->GetComponentTransform().InverseTransformVector(Shift));
}

void UMakeHumanAnimInstance::SetPairGrip(bool bRight, bool bClosed)
{
	FMakeHumanHandGoal& Goal = PairHandGoals[bRight ? 1 : 0];
	const bool bGripAlone = Goal.Space == EMakeHumanGoalSpace::Shifted && Goal.bCurl && Goal.Target.GetLocation().IsNearlyZero();
	if (Goal.Alpha <= 0.0f || bGripAlone)
	{
		// The clip's own hand where it is, only the fingers closed, and let go of as gently.
		const float Was = bGripAlone ? Goal.Alpha : 0.0f;
		const float Now = FMath::Clamp(Was + (bClosed ? 0.12f : -0.12f), 0.0f, 1.0f);
		SetPairShift(bRight, Now);
		Goal.bCurl = Now > 0.0f;
		return;
	}
	Goal.bCurl = bClosed;
}

void UMakeHumanAnimInstance::SetRightHandClear(float Alpha)
{
	FMakeHumanHandGoal Goal;
	Goal.Alpha = Alpha;
	Goal.Space = EMakeHumanGoalSpace::Animated;
	Goal.bClearTorso = true;
	HandGoals[1] = Goal;
}

void UMakeHumanAnimInstance::SetLeftHandReach(float Alpha, const FVector& InTargetComponent, const FVector& InElbowComponent)
{
	FMakeHumanHandGoal Goal;
	Goal.Alpha = Alpha;
	Goal.Target = FTransform(InTargetComponent);
	Goal.bElbowPoint = true;
	Goal.ElbowPoint = InElbowComponent;
	HandGoals[0] = Goal;
}

bool UMakeHumanAnimInstance::GetSolvedArm(bool bRight, colony::arm::ArmAngles& Out, float& OutShortBy) const
{
	const FMakeHumanArmsNode& Node = GetProxyOnGameThread<FMakeHumanAnimProxy>().ArmsIK;
	const int32 Side = bRight ? 1 : 0;
	Out = Node.Measured[Side];
	OutShortBy = Node.ShortBy[Side];
	return Node.bSolved[Side];
}

bool UMakeHumanAnimInstance::GetWantedArm(bool bRight, colony::arm::ArmAngles& Out, float& OutCurl, float& OutSwivel) const
{
	const FMakeHumanArmsNode& Node = GetProxyOnGameThread<FMakeHumanAnimProxy>().ArmsIK;
	const int32 Side = bRight ? 1 : 0;
	Out = Node.Wanted[Side];
	OutCurl = Node.CurlAdded[Side];
	OutSwivel = Node.Swivel[Side];
	return Node.bSolved[Side];
}

bool UMakeHumanAnimInstance::GetArmClip(bool bRight, float& OutClip, float& OutNatural, int32& OutTubes, FVector& OutShoulder, FVector& OutFirstTube) const
{
	const FMakeHumanArmsNode& Node = GetProxyOnGameThread<FMakeHumanAnimProxy>().ArmsIK;
	const int32 Side = bRight ? 1 : 0;
	if (!Node.bSolved[Side])
	{
		return false;
	}
	OutClip = Node.Clip[Side];
	OutNatural = Node.ClipNatural[Side];
	OutTubes = Node.ClipTubes[Side];
	OutShoulder = Node.ClipShoulder[Side];
	OutFirstTube = Node.ClipFirstTube;
	return true;
}

float UMakeHumanAnimInstance::GetSolvedAlpha(bool bRight) const
{
	return GetProxyOnGameThread<FMakeHumanAnimProxy>().ArmsIK.SolvedAlpha[bRight ? 1 : 0];
}

bool UMakeHumanAnimInstance::GetBodyClip(bool bRight, float& OutAnimated, float& OutFinal, float& OutSwivel, float& OutPushed) const
{
	const FMakeHumanArmsNode& Node = GetProxyOnGameThread<FMakeHumanAnimProxy>().ArmsIK;
	const int32 Side = bRight ? 1 : 0;
	OutAnimated = Node.BodyClipAnimated[Side];
	OutFinal = Node.BodyClipFinal[Side];
	OutSwivel = Node.BodySwivel[Side];
	OutPushed = Node.BodyPushed[Side];
	return Node.bBodyClear;
}

bool UMakeHumanAnimInstance::GetSolvedGoal(bool bRight, FTransform& OutGoalWorld, float& OutShoulderReach) const
{
	const FMakeHumanArmsNode& Node = GetProxyOnGameThread<FMakeHumanAnimProxy>().ArmsIK;
	const int32 Side = bRight ? 1 : 0;
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	if (!Node.bSolved[Side] || !Mesh)
	{
		return false;
	}
	OutGoalWorld = Node.GoalCS[Side] * Mesh->GetComponentTransform();
	OutGoalWorld.SetScale3D(FVector::OneVector);
	OutShoulderReach = Node.ShoulderReach[Side];
	return true;
}

bool UMakeHumanAnimInstance::GetAnimatedHand(bool bRight, FTransform& OutWorld, FVector& OutFingers, FVector& OutPalm) const
{
	const FMakeHumanArmsNode& Node = GetProxyOnGameThread<FMakeHumanAnimProxy>().ArmsIK;
	const int32 Side = bRight ? 1 : 0;
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	if (!Node.bAnimated[Side] || !Mesh)
	{
		return false;
	}
	OutWorld = Node.AnimatedHand[Side] * Mesh->GetComponentTransform();
	OutWorld.SetScale3D(FVector::OneVector);
	OutFingers = Mesh->GetComponentTransform().TransformVectorNoScale(Node.AnimatedFingers[Side]);
	OutPalm = Mesh->GetComponentTransform().TransformVectorNoScale(Node.AnimatedPalm[Side]);
	return true;
}

void FMakeHumanAnimProxy::Initialize(UAnimInstance* Instance)
{
	// The graph is linked up first: the engine's Initialize takes the root node (GetCustomRootNode) there and keeps it, so
	// linking afterwards left the jiggle and hair nodes out of the graph.
	Retarget.RetargetFrom = ERetargetSourceMode::ParentSkeletalMeshComponent;
	const USkeletalMeshComponent* Mesh = Instance ? Instance->GetSkelMeshComponent() : nullptr;
	const USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
	if (Asset && GMakeHumanPhysics.GetValueOnGameThread() != 0)
	{
		const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
		// Soft tissue: breasts (MPFB's breast bones) and buttocks (the bones mh_export.py adds), a little softer below.
		Jiggle.Bodies.Reset();
		Hair.Chains.Reset();
		// Belly, thighs and upper arms: mh_common.add_body_soft_bones (bodies exported before it have none).
		for (const FMhSoftPart& Part : MhSoftParts)
		{
			if (Ref.FindBoneIndex(Part.Bone) != INDEX_NONE)
			{
				FMakeHumanJiggleNode::FBody& Body = Jiggle.Bodies.AddDefaulted_GetRef();
				Body.Bone.BoneName = Part.Bone;
				Body.Stiffness = Body.BaseStiffness = Part.Stiffness;
				Body.Damping = Part.Damping;
				Body.MaxOffset = Body.BaseMaxOffset = Part.MaxOffset;
				Body.bBodySoft = Part.bBodySoft;
				Body.Squash = Part.Squash;
				Body.bRidesBone = Part.bRidesBone;
				// Breasts keep the size and looseness the looks gave them when the graph starts again.
				const UMakeHumanAnimInstance* Mh = Cast<UMakeHumanAnimInstance>(Instance);
				if (Mh && FString(Part.Bone).StartsWith(TEXT("breast")))
				{
					MhHangFromChest(Ref, Part.Bone, Body);
					Body.HangMiddle = MhHangMiddle(Body, Mh->GetBreastMass());
					UMakeHumanAnimInstance::BreastSpringFor(Mh->GetBreastLooseness(), Mh->GetBreastMass(), Body.Stiffness, Body.Damping, Body.MaxOffset);
					Body.BaseStiffness = Body.Stiffness;
					Body.BaseMaxOffset = Body.MaxOffset;
				}
				if (Mh && FString(Part.Bone).StartsWith(TEXT("butt")))
				{
					UMakeHumanAnimInstance::ButtSpringFor(Mh->GetButtMass(), Part.Stiffness, Part.MaxOffset, Body.Stiffness, Body.MaxOffset);
					Body.BaseStiffness = Body.Stiffness;
					Body.BaseMaxOffset = Body.MaxOffset;
				}
			}
		}
		// Long hair and a ponytail: strands with the body's collision shapes fitted to this skeleton.
		Hair.Setup(Ref);
		// A tail (mh_export.py's add_tail: tail_01 ... under the pelvis): its own swish (FMakeHumanTailNode).
		Tail.Bones.Reset();
		for (int32 i = 1; i < 30 && Ref.FindBoneIndex(FName(*FString::Printf(TEXT("tail_%02d"), i))) != INDEX_NONE; ++i)
		{
			Tail.Bones.Emplace(FName(*FString::Printf(TEXT("tail_%02d"), i)));
		}
	}
	// Both arms' solver (FMakeHumanArmsNode): weapons' grips, two-handed hilts, reaches; off until a hand gets a goal.
	const bool bHandIK = Asset && GMakeHumanHandIK.GetValueOnGameThread() != 0 && Asset->GetRefSkeleton().FindBoneIndex(TEXT("hand_l")) != INDEX_NONE &&
		Asset->GetRefSkeleton().FindBoneIndex(TEXT("hand_r")) != INDEX_NONE;
	if (bHandIK)
	{
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const TCHAR* S = Side == 1 ? TEXT("r") : TEXT("l");
			FMakeHumanArmsNode::FArm& Arm = ArmsIK.Arms[Side];
			Arm.Upper.BoneName = FName(*FString::Printf(TEXT("upperarm_%s"), S));
			Arm.Lower.BoneName = FName(*FString::Printf(TEXT("lowerarm_%s"), S));
			Arm.Hand.BoneName = FName(*FString::Printf(TEXT("hand_%s"), S));
			Arm.Index.BoneName = FName(*FString::Printf(TEXT("index_01_%s"), S));
			Arm.Pinky.BoneName = FName(*FString::Printf(TEXT("pinky_01_%s"), S));
			Arm.Middle.BoneName = FName(*FString::Printf(TEXT("middle_01_%s"), S));
			Arm.IndexTip.BoneName = FName(*FString::Printf(TEXT("index_03_%s"), S));
			Arm.Clavicle.BoneName = FName(*FString::Printf(TEXT("clavicle_%s"), S));
			static const TCHAR* const MhFingerNames[4] = {TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky")};
			for (int32 F = 0; F < 4; ++F)
			{
				for (int32 J = 0; J < 3; ++J)
				{
					Arm.Fingers[F][J].BoneName = FName(*FString::Printf(TEXT("%s_%02d_%s"), MhFingerNames[F], J + 1, S));
				}
			}
		}
		// The creator bodies end at spine_03. Without a chest, the reach turn and body obstacles both switch off.
		ArmsIK.Spine.BoneName = Asset->GetRefSkeleton().FindBoneIndex(TEXT("spine_05")) != INDEX_NONE ? FName(TEXT("spine_05")) : FName(TEXT("spine_03"));
		ArmsIK.Waist.BoneName = FName(TEXT("spine_01"));
		ArmsIK.Neck.BoneName = FName(TEXT("neck_01"));
		ArmsIK.Head.BoneName = FName(TEXT("head"));
		ArmsIK.ThighL.BoneName = FName(TEXT("thigh_l"));
		ArmsIK.ThighR.BoneName = FName(TEXT("thigh_r"));
		ArmsIK.CalfL.BoneName = FName(TEXT("calf_l"));
		ArmsIK.CalfR.BoneName = FName(TEXT("calf_r"));
		ArmsIK.BreastL.BoneName = FName(TEXT("breast_l"));
		ArmsIK.BreastR.BoneName = FName(TEXT("breast_r"));
		ArmsIK.Alpha = 1.0f;
	}
	// A worn suit's body (FMakeHumanSuitNode): off until a suit goes on.
	const bool bSuitBones = Asset && Asset->GetRefSkeleton().FindBoneIndex(TEXT("upperarm_l")) != INDEX_NONE && Asset->GetRefSkeleton().FindBoneIndex(TEXT("thigh_r")) != INDEX_NONE;
	if (bSuitBones)
	{
		Suit.Root.BoneName = Asset->GetRefSkeleton().GetBoneName(0);
		Suit.Neck.BoneName = TEXT("neck_01");
		Suit.Head.BoneName = TEXT("head");
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const TCHAR* S = Side == 1 ? TEXT("r") : TEXT("l");
			Suit.Upper[Side].BoneName = FName(*FString::Printf(TEXT("upperarm_%s"), S));
			Suit.Lower[Side].BoneName = FName(*FString::Printf(TEXT("lowerarm_%s"), S));
			Suit.Hand[Side].BoneName = FName(*FString::Printf(TEXT("hand_%s"), S));
			Suit.Thigh[Side].BoneName = FName(*FString::Printf(TEXT("thigh_%s"), S));
			Suit.Calf[Side].BoneName = FName(*FString::Printf(TEXT("calf_%s"), S));
			Suit.Foot[Side].BoneName = FName(*FString::Printf(TEXT("foot_%s"), S));
			Suit.Ball[Side].BoneName = FName(*FString::Printf(TEXT("ball_%s"), S));
			const TCHAR* const FingerNames[] = {TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky")};
			for (int32 Finger = 0; Finger < 4; ++Finger)
			{
				for (int32 Joint = 0; Joint < 3; ++Joint)
				{
					Suit.Fingers[Side][Finger][Joint].BoneName = FName(*FString::Printf(TEXT("%s_%02d_%s"), FingerNames[Finger], Joint + 1, S));
				}
			}
		}
		Suit.SetRest(Asset->GetRefSkeleton());
		Suit.Alpha = 1.0f;
	}
	// Elbows out of the legs of somebody on the back (FMakeHumanArmsAsideNode): off until somebody is carried.
	const bool bAsideBones = bSuitBones && Asset->GetRefSkeleton().FindBoneIndex(TEXT("hand_l")) != INDEX_NONE &&
		(Asset->GetRefSkeleton().FindBoneIndex(TEXT("spine_05")) != INDEX_NONE || Asset->GetRefSkeleton().FindBoneIndex(TEXT("spine_03")) != INDEX_NONE);
	if (bAsideBones)
	{
		ArmsAside.Rider.BoneName = Asset->GetRefSkeleton().FindBoneIndex(TEXT("spine_05")) != INDEX_NONE ? FName(TEXT("spine_05")) : FName(TEXT("spine_03"));
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const TCHAR* S = Side == 1 ? TEXT("r") : TEXT("l");
			ArmsAside.Upper[Side].BoneName = FName(*FString::Printf(TEXT("upperarm_%s"), S));
			ArmsAside.Lower[Side].BoneName = FName(*FString::Printf(TEXT("lowerarm_%s"), S));
			ArmsAside.Hand[Side].BoneName = FName(*FString::Printf(TEXT("hand_%s"), S));
		}
		ArmsAside.Alpha = 1.0f;
	}
	// Twist bones (mh_common.add_twist_bones; bodies exported before them have none and skip the node).
	if (Asset)
	{
		Twist.Setup(Asset->GetRefSkeleton());
		Twist.Alpha = 1.0f;
	}
	// Astride a seat (FMakeHumanSeatNode): the pelvis, legs and feet, with this skeleton's own ankle height and the hips'
	// height over a saddle from its rest pose (so a small body and a big one both sit on it and reach the pads).
	const bool bSeatBones = Asset && Asset->GetRefSkeleton().FindBoneIndex(TEXT("pelvis")) != INDEX_NONE &&
		Asset->GetRefSkeleton().FindBoneIndex(TEXT("thigh_l")) != INDEX_NONE && Asset->GetRefSkeleton().FindBoneIndex(TEXT("calf_r")) != INDEX_NONE &&
		Asset->GetRefSkeleton().FindBoneIndex(TEXT("foot_l")) != INDEX_NONE && Asset->GetRefSkeleton().FindBoneIndex(TEXT("foot_r")) != INDEX_NONE;
	if (bSeatBones)
	{
		const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
		Seat.Pelvis.BoneName = TEXT("pelvis");
		Seat.Spine.Reset();
		for (int32 Joint = 1; Joint <= 5; ++Joint)
		{
			const FName Name(*FString::Printf(TEXT("spine_%02d"), Joint));
			if (Ref.FindBoneIndex(Name) != INDEX_NONE)
			{
				Seat.Spine.Emplace_GetRef().BoneName = Name;
			}
		}
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const TCHAR* S = Side == 1 ? TEXT("r") : TEXT("l");
			Seat.Thigh[Side].BoneName = FName(*FString::Printf(TEXT("thigh_%s"), S));
			Seat.Calf[Side].BoneName = FName(*FString::Printf(TEXT("calf_%s"), S));
			Seat.Foot[Side].BoneName = FName(*FString::Printf(TEXT("foot_%s"), S));
			Feet.Thigh[Side].BoneName = Seat.Thigh[Side].BoneName;
			Feet.Calf[Side].BoneName = Seat.Calf[Side].BoneName;
			Feet.Foot[Side].BoneName = Seat.Foot[Side].BoneName;
		}
		const auto RefCS = [&Ref](FName Bone) -> FVector
		{
			FTransform T = FTransform::Identity;
			for (int32 I = Ref.FindBoneIndex(Bone); I != INDEX_NONE; I = Ref.GetParentIndex(I))
			{
				T = T * Ref.GetRefBonePose()[I];
			}
			return T.GetLocation();
		};
		const double Ankle = RefCS(TEXT("foot_l")).Z;
		const double HipZ = RefCS(TEXT("thigh_l")).Z;
		Seat.AnkleCm = static_cast<float>(FMath::Clamp(Ankle, 3.0, 20.0));
		Seat.HipAboveCm = static_cast<float>(FMath::Clamp((HipZ - Ankle) * 0.11, 5.0, 14.0));
		Seat.Alpha = 1.0f;
		Feet.AnkleCm = Seat.AnkleCm;
		Feet.Alpha = 1.0f;
	}
	// The head's tip towards a partner (FMakeHumanNeckNode): off until one is near.
	const bool bNeckBones = Asset && Asset->GetRefSkeleton().FindBoneIndex(TEXT("neck_01")) != INDEX_NONE && Asset->GetRefSkeleton().FindBoneIndex(TEXT("head")) != INDEX_NONE;
	if (bNeckBones)
	{
		NeckTip.Neck.BoneName = TEXT("neck_01");
		NeckTip.Head.BoneName = TEXT("head");
		NeckTip.Alpha = 1.0f;
	}
	// Always through component space: the sever node at the end must be in the graph before anything is cut off (the
	// engine keeps the root node it is given here).
	bPhysics = true;
	if (bPhysics)
	{
		ToComponent.LocalPose.SetLinkNode(&Retarget);
		FAnimNode_Base* Previous = &ToComponent;
		if (Asset && Shoulders.Setup(Asset->GetRefSkeleton()))
		{
			Shoulders.Alpha = 1.0f;
			Shoulders.ComponentPose.SetLinkNode(Previous);
			Previous = &Shoulders;
		}
		if (Asset)
		{
			Flight.Setup(Asset->GetRefSkeleton());
			Flight.Alpha = 0.0f;
			Flight.ComponentPose.SetLinkNode(Previous);
			Previous = &Flight;
		}
		if (bSuitBones)
		{
			Suit.ComponentPose.SetLinkNode(Previous);
			Previous = &Suit;
		}
		if (bSeatBones)
		{
			Seat.ComponentPose.SetLinkNode(Previous);
			Previous = &Seat;
			Feet.ComponentPose.SetLinkNode(Previous);
			Previous = &Feet;
		}
		if (bNeckBones)
		{
			NeckTip.ComponentPose.SetLinkNode(Previous);
			Previous = &NeckTip;
		}
		if (bHandIK)
		{
			ArmsIK.ComponentPose.SetLinkNode(Previous);
			Previous = &ArmsIK;
		}
		if (Asset && ViewArms.Setup(Asset->GetRefSkeleton()))
		{
			ViewArms.Alpha = 1.0f;
			ViewArms.ComponentPose.SetLinkNode(Previous);
			Previous = &ViewArms;
		}
		if (bAsideBones)
		{
			ArmsAside.ComponentPose.SetLinkNode(Previous);
			Previous = &ArmsAside;
		}
		if (Asset && Casting.Setup(Asset->GetRefSkeleton()))
		{
			Casting.Alpha = 1.0f;
			Casting.ComponentPose.SetLinkNode(Previous);
			Previous = &Casting;
		}
		if (bHandIK && bSeatBones)
		{
			Unclip.Alpha = 1.0f;
			Unclip.ComponentPose.SetLinkNode(Previous);
			Previous = &Unclip;
		}
		if (!Twist.Twists.IsEmpty())
		{
			Twist.ComponentPose.SetLinkNode(Previous);
			Previous = &Twist;
		}
		if (!Jiggle.Bodies.IsEmpty())
		{
			Jiggle.ComponentPose.SetLinkNode(Previous);
			Previous = &Jiggle;
		}
		if (!Tail.Bones.IsEmpty())
		{
			Tail.ComponentPose.SetLinkNode(Previous);
			Previous = &Tail;
		}
		if (!Hair.Chains.IsEmpty())
		{
			Hair.ComponentPose.SetLinkNode(Previous);
			Previous = &Hair;
		}
		LimpArms.ComponentPose.SetLinkNode(Previous);
		Previous = &LimpArms;
		Sever.ComponentPose.SetLinkNode(Previous);
		Previous = &Sever;
		ToLocal.ComponentPose.SetLinkNode(Previous);
	}
	FAnimInstanceProxy::Initialize(Instance);
}

bool UMakeHumanAnimInstance::UnclipReaches(const UWorld& World, const FVector& Where)
{
	if (GMakeHumanUnclip.GetValueOnGameThread() == 0)
	{
		return false;
	}
	bool bAny = World.ViewLocationsRenderedLastFrame.IsEmpty();
	for (const FVector& View : World.ViewLocationsRenderedLastFrame)
	{
		bAny = bAny || FVector::DistSquared(View, Where) < FMath::Square(static_cast<double>(GMakeHumanUnclipFar.GetValueOnGameThread()));
	}
	return bAny;
}

bool UMakeHumanAnimInstance::GetFirstPersonRead(FFirstPersonBodyRead& Out) const
{
	Out = GetProxyOnGameThread<FMakeHumanAnimProxy>().ViewArms.Read;
	return Out.bValid;
}

bool UMakeHumanAnimInstance::GetUnclipReport(double& OutBefore, double& OutAfter, double& OutMs) const
{
	const FMakeHumanAnimProxy& Proxy = GetProxyOnGameThread<FMakeHumanAnimProxy>();
	const double ToCm = 100.0 / FMath::Max(Proxy.Unclip.Unit, 1.0);
	OutBefore = Proxy.Unclip.LastBefore * ToCm;
	OutAfter = Proxy.Unclip.LastAfter * ToCm;
	OutMs = Proxy.Unclip.LastMs;
	return Proxy.Unclip.Input.Body != nullptr;
}

void FMakeHumanAnimProxy::PreUpdate(UAnimInstance* Instance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(Instance, DeltaSeconds);
	if (const UMakeHumanAnimInstance* MakeHuman = Cast<UMakeHumanAnimInstance>(Instance))
	{
		Retarget.IKRetargeterAsset = MakeHuman->GetRetargeter();
		Sever.Names = MakeHuman->GetSeveredBones();
		Sever.bHideHead = MakeHuman->IsHeadHidden();
		LimpArms.Alpha[0] = MakeHuman->GetArmLimp(false);
		LimpArms.Alpha[1] = MakeHuman->GetArmLimp(true);
		LimpArms.DeltaTime = DeltaSeconds;
		Suit.Suit = MakeHuman->GetSuitBody();
		Suit.Build = MakeHuman->BodyPose;
		Suit.HeadSize = MakeHuman->HeadSize;
		Suit.NeckSize = MakeHuman->NeckSize;
		Suit.LegLength = MakeHuman->LegLength;
		Suit.ShinLength = MakeHuman->ShinLength;
		Suit.ArmLength = MakeHuman->ArmLength;
		Suit.bHarpyFeet = MakeHuman->bHarpyFeet;
		Suit.ToesForwardCm = MakeHuman->ToesForwardCm;
		Suit.ClawBehindCm = MakeHuman->ClawBehindCm;
		ArmsAside.Alpha = MakeHuman->ArmsAsideAlpha;
		ArmsAside.Ahead = MakeHuman->ArmsAsideAhead;
		ArmsAside.Bars = MakeHuman->ArmsAsideAlpha > 0.0f ? MakeHuman->ArmsAsideBars : TArray<FMakeHumanArmBar>();
		Seat.SoleCm = 100.0f * Suit.Suit.sole;
		ArmsIK.SolvedAlpha[0] = ArmsIK.SolvedAlpha[1] = 0.0f;  // the node isn't run at all without a goal
		ArmsIK.GripDelta = FMath::Clamp(DeltaSeconds, 0.0f, 0.05f);
		ArmsIK.Goals[0] = MakeHuman->HandGoals[0];
		ArmsIK.Goals[1] = MakeHuman->HandGoals[1];
		for (int32 Side = 0; Side < 2; ++Side)
		{
			if (MakeHuman->PairHandGoals[Side].Alpha > 0.0f)
			{
				ArmsIK.Goals[Side] = MakeHuman->PairHandGoals[Side];
			}
			if (MakeHuman->FreeHandGoals[Side].Alpha > 0.0f)
			{
				ArmsIK.Goals[Side] = MakeHuman->FreeHandGoals[Side];
			}
		}
		// In the air on its own wings the arms are the flight pose's, whatever they held on to on the ground.
		Flight.Alpha = MakeHuman->FlightWeight;
		Suit.Aloft = MakeHuman->FlightWeight;
		if (Flight.Alpha > 0.0f)
		{
			Flight.Pose = MakeHuman->FlightPose;
			// ...but for a gun it aims: the pose has brought the arms there, and the hands close on it as they do on the ground.
			const float OffGun = 1.0f - Flight.Alpha * (1.0f - FMath::Clamp(MakeHuman->FlightAim, 0.0f, 1.0f));
			ArmsIK.Goals[0].Alpha *= OffGun;
			ArmsIK.Goals[1].Alpha *= OffGun;
		}
		// Feet that belong somewhere: the spots into component space.
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const USkeletalMeshComponent* FeetBody = MakeHuman->bSeat ? nullptr : MakeHuman->GetSkelMeshComponent();
			Feet.Weight[Side] = FeetBody ? MakeHuman->FootGoalWeight[Side] : 0.0f;
			if (Feet.Weight[Side] > 0.0f)
			{
				Feet.Sole[Side] = FeetBody->GetComponentTransform().InverseTransformPosition(MakeHuman->FootGoalSole[Side]);
				Feet.Knee = FeetBody->GetComponentTransform().InverseTransformVectorNoScale(MakeHuman->FootGoalKnee).GetSafeNormal();
			}
		}
		// Hunched recordings: not with a gun in the hands (its butt sits in the shoulder), nor on the wing (the pose of the air).
		float GunHold = 0.0f;
		for (const FMakeHumanHandGoal& Goal : ArmsIK.Goals)
		{
			GunHold = FMath::Max(GunHold, Goal.bGun ? Goal.Alpha : 0.0f);
		}
		Shoulders.Weight = GMakeHumanShouldersHang.GetValueOnGameThread() != 0 ? (1.0f - FMath::Clamp(GunHold, 0.0f, 1.0f)) * (1.0f - Flight.Alpha) : 0.0f;
		// Astride a seat: the saddle and pads into component space, and both hands on the grips (the torso bows to reach).
		Seat.bOn = false;
		if (const USkeletalMeshComponent* SeatBody = MakeHuman->bSeat ? MakeHuman->GetSkelMeshComponent() : nullptr)
		{
			const FTransform& C = SeatBody->GetComponentTransform();
			Seat.bOn = true;
			Seat.Alpha = MakeHuman->SeatWeight;
			Seat.Hip = C.InverseTransformPosition(MakeHuman->SeatHip);
			Seat.Feet[0] = C.InverseTransformPosition(MakeHuman->SeatFoot[0]);
			Seat.Feet[1] = C.InverseTransformPosition(MakeHuman->SeatFoot[1]);
			Seat.Forward = C.InverseTransformVectorNoScale(MakeHuman->SeatForward).GetSafeNormal();
			Seat.Up = C.InverseTransformVectorNoScale(MakeHuman->SeatUp).GetSafeNormal();
			const AActor* SeatOwner = SeatBody->GetOwner();
			Seat.Chest = SeatOwner ? C.InverseTransformVectorNoScale(SeatOwner->GetActorForwardVector()).GetSafeNormal() : Seat.Forward;
			for (int32 Side = 0; Side < 2 && MakeHuman->bSeatHands; ++Side)
			{
				FMakeHumanHandGoal Grip;
				Grip.Alpha = MakeHuman->SeatWeight;
				Grip.Space = EMakeHumanGoalSpace::Component;
				// The wrist a palm's width behind the grip's middle, so the fingers close round it.
				const FVector Wrist = MakeHuman->SeatHand[Side] - MakeHuman->SeatForward.GetSafeNormal() * 6.0 * C.GetScale3D().X;
				Grip.Target = FTransform(C.InverseTransformPosition(Wrist));
				Grip.bCurl = true;
				Grip.CurlWrap = 1.1f;
				Grip.bBow = true;
				ArmsIK.Goals[Side] = Grip;
			}
		}
		// First person: the camera's place now (this mesh is posed after it was put), the arms' solver at rest for what it took.
		ViewArms.bOn = false;
		if (const USkeletalMeshComponent* ViewBody = MakeHuman->bFirstPerson ? MakeHuman->GetSkelMeshComponent() : nullptr)
		{
			ViewArms.bOn = true;
			ViewArms.Arms = MakeHuman->FirstPersonArms;
			const USceneComponent* Eye = ViewArms.Arms.View.Get();
			ViewArms.Arms.Alpha = Eye ? ViewArms.Arms.Alpha : 0.0f;
			const FTransform& C = ViewBody->GetComponentTransform();
			const AActor* ViewOwner = ViewBody->GetOwner();
			ViewArms.Unit = FMath::Max(C.GetScale3D().X, 0.01);
			ViewArms.BodyToRest = ViewOwner ? (ViewOwner->GetActorQuat().Inverse() * C.GetRotation()).GetNormalized() : C.GetRotation();
			if (Eye && ViewArms.Arms.Alpha > 0.0f)
			{
				ViewArms.View = FTransform((C.GetRotation().Inverse() * Eye->GetComponentQuat()).GetNormalized(), C.InverseTransformPosition(Eye->GetComponentLocation()));
				for (int32 Side = 0; Side < 2; ++Side)
				{
					ArmsIK.Goals[Side].Alpha *= 1.0f - ViewArms.Arms.Alpha * ViewArms.Arms.Arm[Side].Alpha;
				}
			}
		}
		else
		{
			ViewArms.Read.bValid = false;
		}
		ArmsIK.bLimits = GMakeHumanArmLimits.GetValueOnGameThread() != 0;
		ArmsIK.bBodyClear = GMakeHumanBodyClear.GetValueOnGameThread() != 0 && !MakeHuman->IsHeadHidden();
		ArmsIK.BodyProps = MakeHuman->BodyProps;
		ArmsIK.BreastMass = MakeHuman->GetBreastMass();
		Casting.Pose = MakeHuman->CastPose;
		Casting.KickHigh = MakeHuman->KickHigh;
		Casting.KickShare = MakeHuman->bSeat || Flight.Alpha > 0.0f ? 0.0f : MakeHuman->KickShare;
		if (MakeHuman->bSeat || Flight.Alpha > 0.0f)
		{
			Casting.Pose.sink = 0.0f;  // nothing to stand on
		}
		Casting.Float = MakeHuman->bSeat || Flight.Alpha > 0.0f ? colony::cast::FloatPose() : MakeHuman->FloatPose;
		const float Stands = 1.0f - Casting.Float.weight;
		Casting.Pose.sink *= Stands;
		Casting.Pose.push *= Stands;
		Casting.Pose.step *= Stands;
		Casting.Pose.lift *= Stands;
		Casting.Pose.stepRight *= Stands;
		Casting.Pose.liftRight *= Stands;
		Casting.Pose.heel *= Stands;
		for (colony::cast::ArmPose& Arm : Casting.Pose.arm)
		{
			Arm.weight *= 1.0f - Flight.Alpha;
		}
		NeckTip.Nod = MakeHuman->HeadNod;
		NeckTip.Aside = MakeHuman->HeadAside;
		// The body's axes in component space: the owner actor's (or the override's, the first-person arms' view).
		if (const USkeletalMeshComponent* Body = MakeHuman->GetSkelMeshComponent())
		{
			const AActor* Owner = Body->GetOwner();
			if (MakeHuman->bAxesOverride || Owner)
			{
				const FTransform& C = Body->GetComponentTransform();
				const FVector WUp = MakeHuman->bAxesOverride ? MakeHuman->AxesUp : Owner->GetActorUpVector();
				const FVector WForward = MakeHuman->bAxesOverride ? MakeHuman->AxesForward : Owner->GetActorForwardVector();
				const FVector WRight = MakeHuman->bAxesOverride ? MakeHuman->AxesRight : Owner->GetActorRightVector();
				ArmsIK.Up = C.InverseTransformVectorNoScale(WUp).GetSafeNormal();
				ArmsIK.Forward = C.InverseTransformVectorNoScale(WForward).GetSafeNormal();
				ArmsIK.Right = C.InverseTransformVectorNoScale(WRight).GetSafeNormal();
				if (Flight.Alpha > 0.5f && MakeHuman->FlightAim > 0.0f)
				{
					// Lying on the air: what an arm can do goes by the chest, not by which way the pawn stands.
					const colony::PoseTurn& Chest = Flight.Pose.bone[static_cast<size_t>(colony::PoseBone::Spine3)];
					const auto Axis = [&Chest](float X, float Y, float Z)
					{
						const colony::PoseVec V = Chest.turn(colony::PoseVec{X, Y, Z});
						return FVector(V.x, -V.y, V.z);  // as FPawnFlightNode has it
					};
					ArmsIK.Up = Axis(0.0f, 0.0f, 1.0f);
					ArmsIK.Forward = Axis(0.0f, -1.0f, 0.0f);
					ArmsIK.Right = Axis(-1.0f, 0.0f, 0.0f);
				}
				NeckTip.Up = ArmsIK.Up;
				NeckTip.Forward = ArmsIK.Forward;
				NeckTip.Right = ArmsIK.Right;
				Casting.Up = ArmsIK.Up;
				Casting.Forward = ArmsIK.Forward;
				Casting.Right = ArmsIK.Right;
			}
		}
		// Hits and blasts since the last update; the node uses them on its next evaluation.
		if (UMakeHumanAnimInstance* Kicked = Cast<UMakeHumanAnimInstance>(Instance))
		{
			Jiggle.Kicks = MoveTemp(Kicked->PendingKicks);
			Kicked->PendingKicks.Reset();
		}
		const float Scale = FMath::Max(0.0f, GMakeHumanSoftScale.GetValueOnGameThread());
		for (FMakeHumanKick& Kick : Jiggle.Kicks)
		{
			Kick.Velocity *= Scale;
			Kick.Speed *= Scale;
		}
	}
	// The soft parts fade out between Pawns.SoftBodyNear and Pawns.SoftBodyFar from the camera (the view last drawn).
	Jiggle.Fade = 1.0f;
	float HairDistance = 0.0f;  // no view drawn yet (a test without a camera): as if near
	const UWorld* World = Instance ? Instance->GetWorld() : nullptr;
	const USkeletalMeshComponent* Mesh = Instance ? Instance->GetSkelMeshComponent() : nullptr;
	if (World && Mesh && !World->ViewLocationsRenderedLastFrame.IsEmpty())
	{
		float Closest = TNumericLimits<float>::Max();
		for (const FVector& View : World->ViewLocationsRenderedLastFrame)
		{
			Closest = FMath::Min(Closest, static_cast<float>(FVector::Dist(View, Mesh->GetComponentLocation())));
		}
		const float Near = GMakeHumanSoftNear.GetValueOnGameThread();
		const float Far = FMath::Max(GMakeHumanSoftFar.GetValueOnGameThread(), Near + 1.0f);
		Jiggle.Fade = 1.0f - FMath::Clamp((Closest - Near) / (Far - Near), 0.0f, 1.0f);
		HairDistance = Closest;
	}
	// No clipping: others only near the camera, itself a little further, nothing in a crowd far off.
	Unclip.Input = FUnclipInput();
	const UMakeHumanAnimInstance* Wants = Cast<UMakeHumanAnimInstance>(Instance);
	// Seen from the player's own eyes the arms are on the gun by the first person rule: nothing may move them off it.
	const bool bEyes = Wants && Wants->IsFirstPersonBody() && Wants->GetFirstPersonArms().Alpha > 0.0f;
	if (Wants && !bEyes && Mesh && Wants->UnclipInput.Body && GMakeHumanUnclip.GetValueOnGameThread() != 0 && HairDistance < GMakeHumanUnclipFar.GetValueOnGameThread())
	{
		const FTransform& C = Mesh->GetComponentTransform();
		const double Scale = FMath::Max(C.GetScale3D().GetAbsMax(), 0.01);
		Unclip.Seconds = DeltaSeconds;
		Unclip.Unit = 100.0 / Scale;
		Unclip.Up = C.InverseTransformVectorNoScale(FVector::UpVector).GetSafeNormal();
		if (HairDistance < GMakeHumanUnclipNear.GetValueOnGameThread())
		{
			Unclip.Input = Wants->UnclipInput;
		}
		Unclip.Input.Body = Wants->UnclipInput.Body;
		for (FUnclipInput::FOther& Other : Unclip.Input.Others)
		{
			for (colony::unclip::Tube& One : Other.Tubes)
			{
				One.a = BodyTubes::V(C.InverseTransformPosition(BodyTubes::F(One.a)));
				One.b = BodyTubes::V(C.InverseTransformPosition(BodyTubes::F(One.b)));
				One.ra /= Scale;
				One.rb /= Scale;
			}
		}
		// An arm on a weapon, a rein or a tool stays as the arm solver left it, within what a joint can do; a hand laid on a
		// partner may slide.
		for (int32 Side = 0; Side < 2; ++Side)
		{
			// (A hand on a glider's bar, a pool's edge or a carried body is put there by the same goal, with no partner near.)
			const bool bOnPartner = Wants->PairHandGoals[Side].Alpha > 0.0f && Wants->FreeHandGoals[Side].Alpha <= 0.0f && !Wants->UnclipInput.Others.empty();
			const bool bCasts = Casting.Pose.arm[Side].weight > 0.5f || Casting.Float.arm[Side].weight > 0.5f;
			Unclip.Input.Still |= ArmsIK.Goals[Side].Alpha > 0.5f && !bOnPartner && !bCasts ? 1u << Side : 0u;
			// A foot put on a rung or a stone stays there too (limbs 2 and 3: the legs).
			Unclip.Input.Still |= Feet.Weight[Side] > 0.5f ? 1u << (2 + Side) : 0u;
		}
	}
	else
	{
		Unclip.Forget();
	}
	Tail.Bodies = Unclip.Input.Body ? &Unclip.Input : nullptr;
	// Long hair: fully simulated near the camera, only pushed out of the body further off, as animated beyond that.
	int32 HairMode = FMath::Clamp(GMakeHumanHair.GetValueOnGameThread(), 0, 2);
	if (HairMode == 2 && HairDistance > GMakeHumanHairSimFar.GetValueOnGameThread())
	{
		HairMode = 1;
	}
	if (HairDistance > GMakeHumanHairCollideFar.GetValueOnGameThread())
	{
		HairMode = 0;
	}
	if (HairMode == 0)
	{
		Hair.Strands.reset();  // starts again from the animated pose when it comes back
	}
	Hair.Mode = HairMode;
	// Pawns.HairDebug: the last frame's collision capsules and strands (the evaluation has finished by now).
	if (World && GMakeHumanHairDebug.GetValueOnGameThread() != 0 && HairMode > 0)
	{
		for (const colony::HairCapsule& Cap : Hair.Capsules)
		{
			const FVector A(Cap.a.x, Cap.a.y, Cap.a.z);
			const FVector B(Cap.b.x, Cap.b.y, Cap.b.z);
			const FVector Axis = B - A;
			const FQuat Turn = Axis.IsNearlyZero() ? FQuat::Identity : FRotationMatrix::MakeFromZ(Axis.GetSafeNormal()).ToQuat();
			DrawDebugCapsule(World, (A + B) * 0.5, static_cast<float>(Axis.Size()) * 0.5f + Cap.radius, Cap.radius, Turn, FColor::Green, false, -1.0f, 0, 0.3f);
		}
		for (const std::vector<colony::HairVec>& Points : Hair.Strands.points())
		{
			for (size_t k = 1; k < Points.size(); ++k)
			{
				DrawDebugLine(World, FVector(Points[k - 1].x, Points[k - 1].y, Points[k - 1].z), FVector(Points[k].x, Points[k].y, Points[k].z),
					FColor::Yellow, false, -1.0f, 1, 0.5f);
			}
		}
	}
	Retarget.RetargetFrom = ERetargetSourceMode::ParentSkeletalMeshComponent;
	Retarget.PreUpdate(Instance);
}

void UMakeHumanAnimInstance::SetRetargeter(UIKRetargeter* InRetargeter)
{
	Retargeter = InRetargeter;
}

int32 UMakeHumanAnimInstance::GetPhysicsChains() const
{
	const FMakeHumanAnimProxy& Proxy = GetProxyOnGameThread<FMakeHumanAnimProxy>();
	return Proxy.Hair.Chains.Num() + Proxy.Jiggle.Bodies.Num() + (Proxy.Tail.Bones.IsEmpty() ? 0 : 1);
}

void UMakeHumanAnimInstance::SetSoftTissueEnabled(bool bEnabled)
{
	GetProxyOnGameThread<FMakeHumanAnimProxy>().Jiggle.bEnabled = bEnabled;
}

void UMakeHumanAnimInstance::SetTailAmount(float Amount)
{
	GetProxyOnGameThread<FMakeHumanAnimProxy>().Tail.Amount = FMath::Clamp(Amount, 0.0f, 1.0f);
}

float UMakeHumanAnimInstance::GetTailAmount() const
{
	return GetProxyOnGameThread<FMakeHumanAnimProxy>().Tail.Amount;
}

void UMakeHumanAnimInstance::SetTailFlight(float Weight, const colony::FlightTail& Way)
{
	FMakeHumanTailNode& Tail = GetProxyOnGameThread<FMakeHumanAnimProxy>().Tail;
	Tail.Flight = FMath::Clamp(Weight, 0.0f, 1.0f);
	for (int32 I = 0; I < colony::kFlightTailLinks; ++I)
	{
		const colony::PoseVec& Part = Way.way(I);  // x to the left, y behind: this space faces +y (PawnFlightNode.cpp)
		Tail.FlightWay[I] = FVector(Part.x, -Part.y, Part.z).GetSafeNormal(UE_SMALL_NUMBER, FVector(0.0, -1.0, 0.0));
	}
}

int32 UMakeHumanAnimInstance::GetTailBones() const
{
	return GetProxyOnGameThread<FMakeHumanAnimProxy>().Tail.Bones.Num();
}

void UMakeHumanAnimInstance::SetTailMood(float Wag, float Low)
{
	FMakeHumanTailNode& Tail = GetProxyOnGameThread<FMakeHumanAnimProxy>().Tail;
	Tail.Wag = FMath::Clamp(Wag, 0.0f, 1.0f);
	Tail.Low = FMath::Clamp(Low, 0.0f, 1.0f);
}

void UMakeHumanAnimInstance::SetTailBind(const TArray<FTransform>& InBind)
{
	FMakeHumanTailNode& Tail = GetProxyOnGameThread<FMakeHumanAnimProxy>().Tail;
	if (Tail.Bind.Num() != InBind.Num() || (!InBind.IsEmpty() && !Tail.Bind.Last().Equals(InBind.Last())))
	{
		Tail.Bind = InBind;
	}
}

void UMakeHumanAnimInstance::SetTailRest(const FTailRestInput& InRest)
{
	GetProxyOnGameThread<FMakeHumanAnimProxy>().Tail.Rest = InRest;
}

bool UMakeHumanAnimInstance::GetTailRest(TArray<FVector>& OutJoints) const
{
	OutJoints.Reset();
	const FMakeHumanTailNode& Tail = GetProxyOnGameThread<FMakeHumanAnimProxy>().Tail;
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	for (const FBoneReference& Bone : Tail.Bones)
	{
		if (Mesh)
		{
			OutJoints.Add(Mesh->GetBoneLocation(Bone.BoneName, EBoneSpaces::WorldSpace));
		}
	}
	return Tail.bLaid;
}

void UMakeHumanAnimInstance::SetBreastJiggle(float Amount)
{
	BreastLooseness = FMath::Clamp(Amount, 0.0f, 1.0f);
	ApplyBreastSpring();
}

void UMakeHumanAnimInstance::SetBreastSize(float Size, float Weight)
{
	BreastMass = static_cast<float>(colony::soft::breastMass(Size, Weight));
	ApplyBreastSpring();
}

FVector2f UMakeHumanAnimInstance::GetBreastSpring() const
{
	for (const FMakeHumanJiggleNode::FBody& Body : GetProxyOnGameThread<FMakeHumanAnimProxy>().Jiggle.Bodies)
	{
		if (Body.Bone.BoneName.ToString().StartsWith(TEXT("breast")))
		{
			return FVector2f(Body.Stiffness, Body.MaxOffset);
		}
	}
	return FVector2f::ZeroVector;
}

void UMakeHumanAnimInstance::BreastSpringFor(float Looseness, float Mass, float& OutStiffness, float& OutDamping, float& OutRoom)
{
	const colony::soft::Spring Spring = colony::soft::breastSpring(Looseness, Mass);
	OutStiffness = static_cast<float>(Spring.stiffness);
	OutDamping = static_cast<float>(Spring.damping);
	OutRoom = static_cast<float>(Spring.room);
}

void UMakeHumanAnimInstance::ApplyBreastSpring()
{
	for (FMakeHumanJiggleNode::FBody& Body : GetProxyOnGameThread<FMakeHumanAnimProxy>().Jiggle.Bodies)
	{
		if (Body.Bone.BoneName.ToString().StartsWith(TEXT("breast")))
		{
			Body.HangMiddle = MhHangMiddle(Body, BreastMass);
			BreastSpringFor(BreastLooseness, BreastMass, Body.Stiffness, Body.Damping, Body.MaxOffset);
			Body.BaseStiffness = Body.Stiffness;
			Body.BaseMaxOffset = Body.MaxOffset;
		}
	}
}

void UMakeHumanAnimInstance::SetButtSize(float Size)
{
	// MakeHuman's fullest buttocks are about twice the default's volume, its flattest about half.
	ButtMass = FMath::Clamp(FMath::Pow(2.0f, FMath::Clamp(Size, -1.0f, 1.0f)), 0.5f, 2.0f);
	ApplyButtSpring();
}

void UMakeHumanAnimInstance::ButtSpringFor(float Mass, float BaseStiffness, float BaseRoom, float& OutStiffness, float& OutRoom)
{
	// The same flesh carrying more weight: the frequency falls as 1/sqrt(mass) and the sway it can reach grows with its
	// size (as the breasts, BreastSpringFor); the damping per mass stays, so it settles the same way, only slower.
	const float M = FMath::Clamp(Mass, 0.3f, 3.0f);
	OutStiffness = BaseStiffness / M;
	OutRoom = FMath::Min(BaseRoom * FMath::Pow(M, 0.6f), 10.0f);
}

void UMakeHumanAnimInstance::ApplyButtSpring()
{
	for (FMakeHumanJiggleNode::FBody& Body : GetProxyOnGameThread<FMakeHumanAnimProxy>().Jiggle.Bodies)
	{
		const FString Name = Body.Bone.BoneName.ToString();
		if (Name.StartsWith(TEXT("butt")))
		{
			for (const FMhSoftPart& Part : MhSoftParts)
			{
				if (Name == Part.Bone)
				{
					ButtSpringFor(ButtMass, Part.Stiffness, Part.MaxOffset, Body.BaseStiffness, Body.BaseMaxOffset);
				}
			}
		}
	}
	ApplySoftness();
}

void UMakeHumanAnimInstance::SetBodySoftness(float Weight, float Muscle, float Age)
{
	// 0.5 for the default body; heavy and soft towards 1, lean and muscular towards 0; age loosens a little.
	BodySoftness = FMath::Clamp(0.5f + 0.4f * Weight - 0.3f * Muscle + 0.1f * Age, 0.0f, 1.0f);
	ApplySoftness();
}

void UMakeHumanAnimInstance::ApplySoftness()
{
	// Softer: a lower, slower spring with more room (about 0.65 times the frequency and 1.8 times the room at 1); firmer:
	// quicker and tighter (1.2 times and 0.45 times at 0).
	const float S = BodySoftness;
	const float StiffnessScale = S < 0.5f ? FMath::Lerp(1.45f, 1.0f, S * 2.0f) : FMath::Lerp(1.0f, 0.42f, (S - 0.5f) * 2.0f);
	const float RoomScale = S < 0.5f ? FMath::Lerp(0.45f, 1.0f, S * 2.0f) : FMath::Lerp(1.0f, 1.8f, (S - 0.5f) * 2.0f);
	for (FMakeHumanJiggleNode::FBody& Body : GetProxyOnGameThread<FMakeHumanAnimProxy>().Jiggle.Bodies)
	{
		Body.Stiffness = Body.bBodySoft ? Body.BaseStiffness * StiffnessScale : Body.BaseStiffness;
		Body.MaxOffset = Body.bBodySoft ? Body.BaseMaxOffset * RoomScale : Body.BaseMaxOffset;
	}
}

void UMakeHumanAnimInstance::AddHitKick(const FVector& At, const FVector& Velocity, float Radius)
{
	if (PendingKicks.Num() > 32)
	{
		return;  // nobody is drawing this body: don't let kicks pile up
	}
	PendingKicks.Add({At, Velocity, 0.0f, Radius, false});
	PendingKicks.Add({At, Velocity * 0.1f, 0.0f, 250.0f, false});  // the whole body feels a tenth of it
	// A dent in the skin at the hit, riding on the nearest bone: deeper for a harder hit (up to 5 cm), about half as
	// wide as the kick's reach.
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	const float Depth = FMath::Min(static_cast<float>(Velocity.Size()) * 0.03f, 5.0f) * FMath::Max(0.0f, GMakeHumanDentScale.GetValueOnGameThread());
	if (Mesh && Depth > 0.2f)
	{
		const FName Bone = Mesh->FindClosestBone(At);
		if (Bone != NAME_None)
		{
			FDent& Dent = Dents[NextDent];
			NextDent = (NextDent + 1) % UE_ARRAY_COUNT(Dents);
			Dent.Bone = Bone;
			Dent.Local = Mesh->GetSocketTransform(Bone).InverseTransformPosition(At);
			Dent.Depth = Depth;
			Dent.Radius = FMath::Clamp(Radius * 0.45f, 8.0f, 18.0f);
			Dent.Age = 0.0f;
		}
	}
}

void UMakeHumanAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	// Skin dents: pushed in over 40 ms and held 0.3 s, then springing back past flat (a small bulge) and settling,
	// fading out with the soft body's distance fade. The skin material reads them from custom primitive data 16 to 25.
	USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	if (!Mesh)
	{
		return;
	}
	// Rigid things worn on the body (a jump pack, tagged BodySolid by ASimPawnActor::MakeBackProp): a tube from each
	// one's model box in its bone's space, for the arms to keep out of (FMakeHumanArmsNode::BodyProps).
	BodyProps.Reset();
	for (const USceneComponent* Child : Mesh->GetAttachChildren())
	{
		const UStaticMeshComponent* Solid = Cast<UStaticMeshComponent>(Child);
		if (!Solid || !Solid->ComponentHasTag(MakeHumanBodySolidTag()) || !Solid->GetStaticMesh() || !Solid->IsVisible())
		{
			continue;
		}
		const FBox Box = Solid->GetStaticMesh()->GetBoundingBox();
		const FVector Half = Box.GetExtent();
		const FVector Centre = Box.GetCenter();
		// Along the box's longest side, as thick as the mean of the other two (a little inside: the model's box is its outermost).
		const int32 Long = Half.X >= Half.Y && Half.X >= Half.Z ? 0 : (Half.Y >= Half.Z ? 1 : 2);
		const double Radius = 0.85 * 0.5 * (Half[(Long + 1) % 3] + Half[(Long + 2) % 3]);
		FVector Axis = FVector::ZeroVector;
		Axis[Long] = FMath::Max(0.0, Half[Long] - Radius);
		const FTransform Rel = Solid->GetRelativeTransform();
		FMakeHumanArmsNode::FBodyProp Prop;
		Prop.Bone = Solid->GetAttachSocketName();
		Prop.Local.A = Rel.TransformPosition(Centre - Axis);
		Prop.Local.B = Rel.TransformPosition(Centre + Axis);
		Prop.Local.Radius = static_cast<float>(Radius * Rel.GetScale3D().GetAbsMax());
		BodyProps.Add(Prop);
	}
	const float Fade = GetProxyOnGameThread<FMakeHumanAnimProxy>().Jiggle.Fade;
	bool bAny = false;
	for (int32 d = 0; d < static_cast<int32>(UE_ARRAY_COUNT(Dents)); ++d)
	{
		FDent& Dent = Dents[d];
		float Now = 0.0f;
		FVector At = FVector::ZeroVector;
		if (Dent.Depth > 0.0f)
		{
			Dent.Age += DeltaSeconds;
			const float T = Dent.Age;
			// Held 0.3 s before it springs back (it lasted a tenth of a second and read as a shadow flicker), then slower.
			const float Back = FMath::Max(T - 0.3f, 0.0f);
			Now = T < 0.04f ? Dent.Depth * T / 0.04f : Dent.Depth * FMath::Exp(-Back * 3.5f) * FMath::Cos(Back * 9.0f);
			Now *= Fade;
			if (T > 1.8f)
			{
				Dent.Depth = 0.0f;
				Now = 0.0f;
			}
			At = Mesh->GetSocketTransform(Dent.Bone).TransformPosition(Dent.Local);
			DeepestDent = FMath::Max(DeepestDent, Now);
		}
		bAny |= Now != 0.0f;
		const int32 First = 16 + d * 5;  // x, y, z, depth, radius
		if (Now != 0.0f || bDentsShown)
		{
			Mesh->SetCustomPrimitiveDataVector3(First, At);
			Mesh->SetCustomPrimitiveDataFloat(First + 3, Now);
			Mesh->SetCustomPrimitiveDataFloat(First + 4, Dent.Radius);
		}
	}
	bDentsShown = bAny;
}

float UMakeHumanAnimInstance::TakeDeepestDent()
{
	const float Deepest = DeepestDent;
	DeepestDent = 0.0f;
	return Deepest;
}

void UMakeHumanAnimInstance::AddBlastKick(const FVector& At, float Speed, float Radius)
{
	if (PendingKicks.Num() > 32)
	{
		return;
	}
	PendingKicks.Add({At, FVector::ZeroVector, Speed, Radius, true});
}

int32 UMakeHumanAnimInstance::GetHairStrands() const
{
	return GetProxyOnGameThread<FMakeHumanAnimProxy>().Hair.Chains.Num();
}

float UMakeHumanAnimInstance::TakeLargestHairPenetration(float* OutAnimated)
{
	FMakeHumanAnimProxy& Proxy = GetProxyOnGameThread<FMakeHumanAnimProxy>();
	const float Largest = Proxy.Hair.LargestPenetration;
	Proxy.Hair.LargestPenetration = 0.0f;
	if (OutAnimated)
	{
		*OutAnimated = Proxy.Hair.LargestAnimatedPenetration;
	}
	Proxy.Hair.LargestAnimatedPenetration = 0.0f;
	return Largest;
}

float UMakeHumanAnimInstance::TakeLargestTailSwing()
{
	FMakeHumanAnimProxy& Proxy = GetProxyOnGameThread<FMakeHumanAnimProxy>();
	const float Largest = Proxy.Tail.LargestAngle;
	Proxy.Tail.LargestAngle = 0.0f;
	return Largest;
}

float UMakeHumanAnimInstance::TakeLargestJiggle()
{
	FMakeHumanAnimProxy& Proxy = GetProxyOnGameThread<FMakeHumanAnimProxy>();
	const float Largest = Proxy.Jiggle.LargestOffset;
	Proxy.Jiggle.LargestOffset = 0.0f;
	return Largest;
}

FAnimInstanceProxy* UMakeHumanAnimInstance::CreateAnimInstanceProxy()
{
	return new FMakeHumanAnimProxy(this);
}

void UMakeHumanAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy)
{
	delete static_cast<FMakeHumanAnimProxy*>(Proxy);
}
