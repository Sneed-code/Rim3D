#include "PawnSettle.h"

#include "PawnAnimInstance.h"

#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimMontageEvaluationState.h"
#include "BonePose.h"
#include "HAL/IConsoleManager.h"

// The settle layer (docs/design/body-motion.md "Settling"). Numbers are ours: RimWorld has no animation.
namespace
{
	TAutoConsoleVariable<int32> GPawnSettleOn(TEXT("Pawns.Settle"), 1,
		TEXT("1: every change of animation eases on from the body's real pose (the settle layer); 0: off, to compare."));
	TAutoConsoleVariable<float> GPawnSettleEnd(TEXT("Pawns.SettleEnd"), 0.45f,
		TEXT("Seconds a clip that ends with nothing after it takes to settle into the stance."));
	TAutoConsoleVariable<float> GPawnSettleStart(TEXT("Pawns.SettleStart"), 0.2f,
		TEXT("Seconds a clip that starts (from walking, or from another clip) takes to take the body over from its real pose."));
	TAutoConsoleVariable<float> GPawnSettlePop(TEXT("Pawns.SettlePop"), 0.3f,
		TEXT("Seconds a jump in the pose (whatever caused it) is smoothed over."));
	TAutoConsoleVariable<float> GPawnSettleHalfLife(TEXT("Pawns.SettleHalfLife"), 0.08f,
		TEXT("Seconds in which the speed a settling body carries on with halves."));
	TAutoConsoleVariable<float> GPawnSettlePopDegrees(TEXT("Pawns.SettlePopDegrees"), 10.0f,
		TEXT("A joint turning this many degrees past where its own speed would take it in one frame is a jump (plus a share for slow frames)."));
	TAutoConsoleVariable<float> GPawnSettlePlaceCm(TEXT("Pawns.SettlePlaceCm"), 4.0f,
		TEXT("The hips landing this many cm (plus 3 m/s of the frame's time) off where their own speed would take them is a jump of the body's place."));
	TAutoConsoleVariable<float> GPawnSettlePlaceSeconds(TEXT("Pawns.SettlePlaceSeconds"), 0.35f,
		TEXT("Seconds a jump of the body's place is faded out over."));

	/** Faster than this the carried-on speed is not believed (a teleport, a broken frame). */
	constexpr float PawnSettleMostLinear = 400.0f;  // cm/s
	constexpr float PawnSettleMostAngular = 14.0f;  // rad/s
	/** A place jump bigger than this is a teleport, not a pop: left as it is. */
	constexpr double PawnSettleMostPlaceCm = 250.0;
	/** A frame longer than this (a hitch) measures no speed. */
	constexpr float PawnSettleLongFrame = 0.1f;

	float PawnSettleSmoother(float X)
	{
		const float T = FMath::Clamp(X, 0.0f, 1.0f);
		return T * T * T * (T * (T * 6.0f - 15.0f) + 10.0f);
	}

	FVector PawnSettleClamp(const FVector& V, float Most)
	{
		const double Size = V.Size();
		return Size > Most ? V * (Most / Size) : V;
	}

	/** The turn from A to B as a rotation vector (radians), the short way round. */
	FVector PawnSettleTurn(const FQuat& From, const FQuat& To)
	{
		FQuat Q = To * From.Inverse();
		if (Q.W < 0.0)
		{
			Q = FQuat(-Q.X, -Q.Y, -Q.Z, -Q.W);
		}
		return Q.ToRotationVector();
	}

	FTransform PawnSettleComponent(const FCompactPose& Pose, FCompactPoseBoneIndex Bone)
	{
		FTransform Out = Pose[Bone];
		for (FCompactPoseBoneIndex At = Pose.GetParentBoneIndex(Bone); At.IsValid(); At = Pose.GetParentBoneIndex(At))
		{
			Out = Out * Pose[At];
		}
		return Out;
	}
}

void FSimPawnSettleNode::Initialize_AnyThread(const FAnimationInitializeContext& Context)
{
	FAnimNode_Base::Initialize_AnyThread(Context);
	Source->Initialize_AnyThread(Context);
	Forget();
}

void FSimPawnSettleNode::CacheBones_AnyThread(const FAnimationCacheBonesContext& Context)
{
	Source->CacheBones_AnyThread(Context);
	const FBoneContainer& Bones = Context.AnimInstanceProxy->GetRequiredBones();
	const auto Find = [&Bones](const TCHAR* Name)
	{
		const int32 MeshBone = Bones.GetPoseBoneIndexForBoneName(FName(Name));
		return MeshBone == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshBone));
	};
	Hips = Find(TEXT("pelvis"));
	Watched.Reset();
	for (const TCHAR* Name : {TEXT("pelvis"), TEXT("spine_01"), TEXT("spine_03"), TEXT("neck_01"), TEXT("head"), TEXT("upperarm_l"), TEXT("upperarm_r"),
			 TEXT("lowerarm_l"), TEXT("lowerarm_r"), TEXT("thigh_l"), TEXT("thigh_r"), TEXT("calf_l"), TEXT("calf_r")})
	{
		const FCompactPoseBoneIndex Index = Find(Name);
		if (Index.IsValid())
		{
			Watched.Add(Index);
		}
	}
	Forget();
}

void FSimPawnSettleNode::Forget()
{
	bHave = false;
	bHipsKnown = false;
	Age = -1.0f;
	PlaceAge = -1.0f;
	PlaceGap = FVector::ZeroVector;
	PendingEnd = 0;
	Stats.Weight = 0.0f;
}

void FSimPawnSettleNode::Start(float Seconds)
{
	Held = Last;
	HeldLinear = LastLinear;
	HeldAngular = LastAngular;
	Age = 0.0f;
	Length = FMath::Max(0.05f, Seconds);
}

void FSimPawnSettleNode::Update_AnyThread(const FAnimationUpdateContext& Context)
{
	Source->Update_AnyThread(Context);
	Delta = Context.GetDeltaTime();
	bOn = Inputs && Inputs->bHitLayer && GPawnSettleOn.GetValueOnAnyThread() != 0;
	bTeleported = !Inputs || Inputs->bTeleported;
	ComponentToWorld = Context.AnimInstanceProxy->GetComponentTransform();
	// A montage that ends, or one that starts (any slot: the whole body's clips, the upper body's swings and reacts).
	TArray<TWeakObjectPtr<const UObject>, TInlineAllocator<4>> Now;
	for (const FMontageEvaluationState& State : Context.AnimInstanceProxy->GetMontageEvaluationData())
	{
		if (State.bIsActive && State.Montage.IsValid())
		{
			Now.AddUnique(State.Montage.Get());
		}
	}
	bool bStarted = false;
	bool bEnded = false;
	for (const TWeakObjectPtr<const UObject>& Montage : Now)
	{
		bStarted |= !MontagesBefore.Contains(Montage);
	}
	for (const TWeakObjectPtr<const UObject>& Montage : MontagesBefore)
	{
		bEnded |= !Now.Contains(Montage);
	}
	MontagesBefore = Now;
	if (bStarted)
	{
		PendingEnd = 2;
	}
	else if (bEnded && PendingEnd == 0)
	{
		PendingEnd = 1;
	}
}

void FSimPawnSettleNode::Evaluate_AnyThread(FPoseContext& Output)
{
	Source->Evaluate_AnyThread(Output);
	FCompactPose& Pose = Output.Pose;
	const int32 Count = Pose.GetNumBones();
	if (!bOn || Count <= 0)
	{
		Forget();
		return;
	}
	const float Dt = FMath::Max(Delta, 1.0e-3f);
	const bool bMeasure = Delta > 0.0f && Delta < PawnSettleLongFrame;
	if (!bHave || bTeleported || Last.Num() != Count || SourceLast.Num() != Watched.Num())
	{
		// The first frame (or a jump of the body somewhere else): taken as it is.
		Last.SetNum(Count);
		LastLinear.Init(FVector::ZeroVector, Count);
		LastAngular.Init(FVector::ZeroVector, Count);
		for (const FCompactPoseBoneIndex Index : Pose.ForEachBoneIndex())
		{
			Last[Index.GetInt()] = Pose[Index];
		}
		SourceLast.SetNum(Watched.Num());
		SourceAngular.Init(FVector::ZeroVector, Watched.Num());
		for (int32 i = 0; i < Watched.Num(); ++i)
		{
			SourceLast[i] = Pose[Watched[i]].GetRotation();
		}
		bHipsKnown = false;
		if (Hips.IsValid())
		{
			HipsWorldLast = ComponentToWorld.TransformPosition(PawnSettleComponent(Pose, Hips).GetTranslation());
			HipsWorldSpeed = FVector::ZeroVector;
			bHipsKnown = true;
		}
		bHave = true;
		Age = -1.0f;
		PlaceAge = -1.0f;
		PendingEnd = 0;
		AskedSeen = Inputs ? Inputs->SettleAsked : 0;
		Stats.Weight = 0.0f;
		return;
	}

	// 1. A jump in what plays underneath: a joint turning far past where its own speed takes it in one frame.
	const float PopLimit = GPawnSettlePopDegrees.GetValueOnAnyThread() + 20000.0f * Dt * Dt;
	float Pop = 0.0f;
	for (int32 i = 0; i < Watched.Num(); ++i)
	{
		const FQuat Now = Pose[Watched[i]].GetRotation();
		const FQuat Expected = FQuat::MakeFromRotationVector(SourceAngular[i] * Dt) * SourceLast[i];
		const float Off = FMath::RadiansToDegrees(static_cast<float>(Expected.AngularDistance(Now)));
		Pop = FMath::Max(Pop, Off);
		if (bMeasure && Off <= PopLimit)
		{
			SourceAngular[i] = PawnSettleClamp(PawnSettleTurn(SourceLast[i], Now) / Dt, PawnSettleMostAngular);
		}
		else if (!bMeasure)
		{
			SourceAngular[i] = FVector::ZeroVector;
		}
		SourceLast[i] = Now;
	}
	const bool bPosePop = bMeasure && Pop > PopLimit;
	if (bPosePop)
	{
		++Stats.PosePops;
		Stats.MaxPopDegrees = FMath::Max(Stats.MaxPopDegrees, Pop);
	}

	// 2. A jump of the body's place: the hips drawn far off where their own speed would take them (a set-back dropped, a
	//    snap to the sim's place, a landing pop). The gap is kept and faded out, so the body moves over instead.
	if (Hips.IsValid())
	{
		const FVector Hip = ComponentToWorld.TransformPosition(PawnSettleComponent(Pose, Hips).GetTranslation());
		if (bHipsKnown)
		{
			const FVector Miss = Hip - (HipsWorldLast + HipsWorldSpeed * Dt);
			const double Limit = GPawnSettlePlaceCm.GetValueOnAnyThread() + 300.0 * Dt;
			const double Size = Miss.Size();
			if (bMeasure && Size > Limit && Size < PawnSettleMostPlaceCm)
			{
				const float Left = PlaceAge >= 0.0f ? 1.0f - PawnSettleSmoother(PlaceAge / GPawnSettlePlaceSeconds.GetValueOnAnyThread()) : 0.0f;
				PlaceGap = PlaceGap * Left + ComponentToWorld.InverseTransformVector(-Miss);
				PlaceAge = 0.0f;
				++Stats.PlacePops;
				Stats.MaxPopCm = FMath::Max(Stats.MaxPopCm, static_cast<float>(Size));
			}
			else if (bMeasure)
			{
				HipsWorldSpeed = PawnSettleClamp((Hip - HipsWorldLast) / Dt, 2000.0f);
			}
		}
		HipsWorldLast = Hip;
		bHipsKnown = true;
	}

	// 3. What starts a settle: asked for by the actor, a montage ending with nothing after it, one starting, a jump.
	const int32 Asked = Inputs ? Inputs->SettleAsked : AskedSeen;
	if (Asked != AskedSeen)
	{
		AskedSeen = Asked;
		++Stats.Asked;
		Start(Inputs->SettleSeconds);
	}
	else if (PendingEnd == 1)
	{
		++Stats.Ended;
		Start(GPawnSettleEnd.GetValueOnAnyThread());
	}
	else if (PendingEnd == 2)
	{
		++Stats.Started;
		Start(GPawnSettleStart.GetValueOnAnyThread());
	}
	else if (bPosePop)
	{
		Start(GPawnSettlePop.GetValueOnAnyThread());
	}
	PendingEnd = 0;

	// 4. The settle: the pose it went on from, carried on by its own speed (dying away), faded out under what plays now.
	Stats.Weight = 0.0f;
	if (Age >= 0.0f && Held.Num() == Count)
	{
		Age += Dt;
		if (Age >= Length)
		{
			Age = -1.0f;
		}
		else
		{
			const float HalfLife = FMath::Max(0.01f, GPawnSettleHalfLife.GetValueOnAnyThread());
			const float Carried = HalfLife / 0.69314718f * (1.0f - FMath::Exp(-0.69314718f * Age / HalfLife));
			const float Alpha = PawnSettleSmoother(Age / Length);
			Stats.Weight = 1.0f - Alpha;
			for (const FCompactPoseBoneIndex Index : Pose.ForEachBoneIndex())
			{
				const int32 i = Index.GetInt();
				const FTransform& From = Held[i];
				FTransform Going(FQuat::MakeFromRotationVector(PawnSettleClamp(HeldAngular[i], PawnSettleMostAngular) * Carried) * From.GetRotation(),
					From.GetTranslation() + PawnSettleClamp(HeldLinear[i], PawnSettleMostLinear) * Carried, From.GetScale3D());
				Going.NormalizeRotation();
				FTransform Blended;
				Blended.Blend(Going, Pose[Index], Alpha);
				Blended.NormalizeRotation();
				Pose[Index] = Blended;
			}
		}
	}

	// 5. The place's gap, fading: the whole body moved by it (the root), so the feet move with the hips.
	if (PlaceAge >= 0.0f)
	{
		PlaceAge += Dt;
		const float Seconds = FMath::Max(0.05f, GPawnSettlePlaceSeconds.GetValueOnAnyThread());
		if (PlaceAge >= Seconds)
		{
			PlaceAge = -1.0f;
			PlaceGap = FVector::ZeroVector;
		}
		else
		{
			const FCompactPoseBoneIndex Root(0);
			Pose[Root].AddToTranslation(PlaceGap * (1.0f - PawnSettleSmoother(PlaceAge / Seconds)));
			Stats.Weight = FMath::Max(Stats.Weight, 1.0f - PlaceAge / Seconds);
		}
	}

	// 6. What was put out, and how fast it moves: what the next settle goes on from.
	for (const FCompactPoseBoneIndex Index : Pose.ForEachBoneIndex())
	{
		const int32 i = Index.GetInt();
		const FTransform& Now = Pose[Index];
		if (bMeasure)
		{
			LastLinear[i] = PawnSettleClamp((Now.GetTranslation() - Last[i].GetTranslation()) / Dt, PawnSettleMostLinear);
			LastAngular[i] = PawnSettleClamp(PawnSettleTurn(Last[i].GetRotation(), Now.GetRotation()) / Dt, PawnSettleMostAngular);
		}
		else
		{
			LastLinear[i] = FVector::ZeroVector;
			LastAngular[i] = FVector::ZeroVector;
		}
		Last[i] = Now;
	}
}
