#include "PawnSettle.h"

#include "PawnAnimInstance.h"

#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimMontage.h"
#include "BonePose.h"
#include "HAL/IConsoleManager.h"

// The settle layer (docs/design/body-motion.md "Settling"). Numbers are ours: RimWorld has no animation.
namespace
{
	TAutoConsoleVariable<int32> GPawnSettleOn(TEXT("Pawns.Settle"), 1,
		TEXT("1: every change of animation eases on from the body's real pose (the settle layer); 0: off, to compare."));
	TAutoConsoleVariable<float> GPawnSettleEnd(TEXT("Pawns.SettleEnd"), 0.45f,
		TEXT("Seconds a clip that ends with nothing after it takes to settle into the stance."));
	TAutoConsoleVariable<float> GPawnSettleStart(TEXT("Pawns.SettleStart"), 0.0f,
		TEXT("Seconds a clip that starts takes to take the body over from its real pose (0: left to the montage's own blend in;\n"
		     "PC test 3 2026-12-12: on top of it the landing floated 18-22 cm)."));
	TAutoConsoleVariable<float> GPawnSettlePop(TEXT("Pawns.SettlePop"), 0.3f,
		TEXT("Seconds a jump in the pose (whatever caused it) is smoothed over."));
	TAutoConsoleVariable<float> GPawnSettleHalfLife(TEXT("Pawns.SettleHalfLife"), 0.08f,
		TEXT("Seconds in which the speed a settling body carries on with halves."));
	TAutoConsoleVariable<float> GPawnSettlePopDegrees(TEXT("Pawns.SettlePopDegrees"), 10.0f,
		TEXT("A joint turning this many degrees past where its own speed would take it in one frame is a jump (plus a share for slow frames)."));
	TAutoConsoleVariable<float> GPawnSettlePlaceCm(TEXT("Pawns.SettlePlaceCm"), 4.0f,
		TEXT("The hips landing this many cm (plus 3 m/s of the frame's time) off where their own speed would take them is a jump of the body's place."));
	TAutoConsoleVariable<float> GPawnSettlePlaceSeconds(TEXT("Pawns.SettlePlaceSeconds"), 0.35f,
		TEXT("Seconds the body eases over after a jump of its place."));
	TAutoConsoleVariable<int32> GPawnSettleGap(TEXT("Pawns.SettleGap"), 1,
		TEXT("1: a jump of the body's place in the world is taken out at once and eased away over Pawns.SettlePlaceSeconds (the\n"
		     "whole body glides over, no pop; sneed 2026-12-14); 0: off, to compare."));
	/** A place jump bigger than this is carried only this far (cm): the rest shows, as a teleport would. */
	constexpr double PawnSettleMostGapCm = 100.0;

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
	Gap = FVector::ZeroVector;
	GapAge = -1.0f;
	bHave = false;
	bHipsKnown = false;
	bHipsSpeedKnown = false;
	Age = -1.0f;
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
	if (ReadMontages)
	{
		ReadMontages(*Context.AnimInstanceProxy, Now);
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
		bHipsSpeedKnown = false;
		LastComponentToWorld = ComponentToWorld;
		bHave = true;
		Age = -1.0f;
		PendingEnd = 0;
		AskedSeen = Inputs ? Inputs->SettleAsked : 0;
		Stats.Weight = 0.0f;
		return;
	}

	LastComponentToWorld = ComponentToWorld;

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
	// While the actor places the body from its pose (a landing, a climb, a jump's feet) the pose is the clip's alone: a held
	// one under it was read as the clip's and moved the body with it (a foot 50 cm in the wall, a metre's snap on its top).
	const bool bPlaced = Inputs && Inputs->bPlacedFromPose;
	const bool bPosePop = bMeasure && !bPlaced && Pop > PopLimit;
	if (bPosePop)
	{
		++Stats.PosePops;
		Stats.MaxPopDegrees = FMath::Max(Stats.MaxPopDegrees, Pop);
	}

	// 2. A jump of the body's place: the hips drawn far off where their own speed would take them (a set-back dropped, a
	//    snap to the sim's place, a landing pop). It starts a settle: the held pose stays where it was in the world (0.),
	//    so the body moves over from there instead of jumping. After a jump the speed is measured afresh next frame (a
	//    clip that starts fast is one catch, never a run of them).
	bool bPlacePop = false;
	if (Hips.IsValid())
	{
		const FVector Hip = ComponentToWorld.TransformPosition(PawnSettleComponent(Pose, Hips).GetTranslation());
		// (A clip's travel taken out of the place is only estimated here too: at a roll's end the estimate missed by 17 cm,
		// that was taken for a jump and carried, and with the place then made exact the body stood 18 cm off.)
		const bool bPlaceUnknown = bPlaced || (Inputs && Inputs->bPlaceEstimated);
		if (bPlaceUnknown)
		{
			// The actor moves the mesh after this: where the hips are drawn isn't known here, nor in the frame after it.
			bHipsKnown = false;
			bHipsSpeedKnown = false;
		}
		if (bHipsKnown && bMeasure)
		{
			const FVector Miss = Hip - (HipsWorldLast + (bHipsSpeedKnown ? HipsWorldSpeed * Dt : FVector::ZeroVector));
			const double Limit = GPawnSettlePlaceCm.GetValueOnAnyThread() + (bHipsSpeedKnown ? 300.0 : 2000.0) * Dt;
			const double Size = Miss.Size();
			if (Size > Limit && Size < PawnSettleMostPlaceCm)
			{
				bPlacePop = true;
				bHipsSpeedKnown = false;
				++Stats.PlacePops;
				Stats.MaxPopCm = FMath::Max(Stats.MaxPopCm, static_cast<float>(Size));
				// The gap carry: what is left of the last gap, plus this jump taken back out (at most PawnSettleMostGapCm).
				// Not while the actor places the body from its own pose (a landing, a parkour warp): it would undo this.
				if (GPawnSettleGap.GetValueOnAnyThread() != 0 && !(Inputs && Inputs->bPlacedFromPose))
				{
					const FVector Left = GapAge >= 0.0f ? Gap * (1.0f - PawnSettleSmoother(GapAge / GapLength)) : FVector::ZeroVector;
					Gap = PawnSettleClamp(Left - Miss, static_cast<float>(PawnSettleMostGapCm));
					GapAge = 0.0f;
					GapLength = FMath::Max(0.05f, GPawnSettlePlaceSeconds.GetValueOnAnyThread());
				}
			}
			else
			{
				HipsWorldSpeed = PawnSettleClamp((Hip - HipsWorldLast) / Dt, 2000.0f);
				bHipsSpeedKnown = true;
			}
		}
		HipsWorldLast = Hip;
		bHipsKnown = !bPlaceUnknown;
	}

	// 3. What starts a settle: asked for by the actor, a montage ending with nothing after it, one starting, a jump.
	const int32 Asked = Inputs ? Inputs->SettleAsked : AskedSeen;
	if (Asked != AskedSeen)
	{
		AskedSeen = Asked;
		++Stats.Asked;
		Start(Inputs->SettleSeconds);
	}
	else if (bPlaced)
	{
		// The montages' own blends.
	}
	else if (PendingEnd == 1)
	{
		++Stats.Ended;
		Start(GPawnSettleEnd.GetValueOnAnyThread());
	}
	else if (PendingEnd == 2 && GPawnSettleStart.GetValueOnAnyThread() > 0.0f)
	{
		++Stats.Started;
		Start(GPawnSettleStart.GetValueOnAnyThread());
	}
	else if (bPosePop || bPlacePop)
	{
		Start(bPlacePop ? GPawnSettlePlaceSeconds.GetValueOnAnyThread() : GPawnSettlePop.GetValueOnAnyThread());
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
				if (i == 0 || Index == Hips)
				{
					// The body's travel over the ground stays the clip's: the actor places the mesh from the clip's own
					// hips travel (ASimPawnActor::MotionSetBack), so a held travel was laid on top of the new place (PC
					// tests 2 and 3: a roll's end threw the body 1.5-2 m on). Only the height and the turn are eased.
					const FVector Want = Pose[Index].GetTranslation();
					const FVector Have = Blended.GetTranslation();
					// While the actor places the body from the pose, the height is its to set too.
					Blended.SetTranslation(FVector(Want.X, Want.Y, bPlaced ? Want.Z : Have.Z));
				}
				Pose[Index] = Blended;
			}
		}
	}

	// 5. The gap carry: the body drawn where it was in the world, eased over to where it is now (the root moves, so the
	//    whole body goes together). Measured above on the pose underneath, so it never feeds on itself.
	if (GapAge >= 0.0f)
	{
		GapAge += Dt;
		if (GapAge >= GapLength || !Pose.IsValidIndex(FCompactPoseBoneIndex(0)) || (Inputs && Inputs->bPlacedFromPose))
		{
			GapAge = -1.0f;
			Gap = FVector::ZeroVector;
		}
		else
		{
			const FVector Shift = ComponentToWorld.InverseTransformVector(Gap * (1.0f - PawnSettleSmoother(GapAge / GapLength)));
			const FCompactPoseBoneIndex Root(0);
			Pose[Root].AddToTranslation(Shift);
			Stats.Weight = FMath::Max(Stats.Weight, 1.0f - PawnSettleSmoother(GapAge / GapLength));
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
