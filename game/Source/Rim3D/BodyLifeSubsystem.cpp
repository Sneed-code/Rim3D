#include "BodyLifeSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"

#include "ColonySim/Events.h"
#include "ColonySim/Hold.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

#include "FilmSubsystem.h"
#include "KinArt.h"
#include "MakeHumanAnimInstance.h"
#include "PawnActor.h"
#include "PawnAnimInstance.h"
#include "PawnSubsystem.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"

namespace
{
	TAutoConsoleVariable<int32> GBodyLifeEnable(
		TEXT("BodyLife.Enable"), 1, TEXT("1: people look about, duck at bangs, breathe and lean. 0: only their clips move them."), ECVF_Default);
	TAutoConsoleVariable<float> GBodyLifeMetres(
		TEXT("BodyLife.Metres"), 45.0f, TEXT("How near the camera people get it."), ECVF_Default);
	TAutoConsoleVariable<int32> GBodyLifeMax(
		TEXT("BodyLife.Max"), 80, TEXT("Most people who get it at once, the nearest first."), ECVF_Default);

	/** The body is on the physics' own, or a clip or a hold has all of it: nothing may be laid over it. */
	bool BodyLifeOff(const ASimPawnActor& Actor, const colony::ThingView& View)
	{
		return Actor.IsRagdoll() || Actor.IsGibbed() || View.executing != colony::kNoEntity || View.executedBy != colony::kNoEntity || View.dead || View.downed || View.crawling || View.asleep || View.lovin || View.inPod || View.swimming ||
			View.carriedBy != colony::kNoEntity || View.posture == colony::PawnPosture::Lie || View.rollPhase != 0 || View.meleeFinisher != 0 ||
			View.traverse.kind != colony::TraverseKind::None || View.hang.on || View.gliding.on || View.levitation.on || View.wallClimb || View.climbing != 0 || Actor.IsInWholeBodyClip() ||
			Actor.IsWallClimbing() || Actor.IsTraversing() || Actor.IsJumping() || View.stance == colony::Stance::Prone;
	}

	/** Awake, with only a clip on its body (a swing, a stagger, a roll, a jump): the eyes still do as they like. */
	bool BodyLifeEyesFree(const ASimPawnActor& Actor, const colony::ThingView& View)
	{
		return !Actor.IsRagdoll() && !Actor.IsGibbed() && !View.dead && !View.downed && !View.asleep && !View.lovin && !View.inPod && !View.swimming &&
			View.carriedBy == colony::kNoEntity && View.posture != colony::PawnPosture::Lie;
	}

	/** An animal's tail follows its mood too; the tail's own swish does the moving (FMakeHumanTailNode). */
	void BodyLifeTail(const ASimPawnActor& Actor, const colony::BodyLifePose& Pose)
	{
		USkeletalMeshComponent* Mesh = Actor.GetKin().Kin > 0 ? Actor.GetMakeHumanMesh() : nullptr;
		if (UMakeHumanAnimInstance* Anim = Mesh ? Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance()) : nullptr)
		{
			Anim->SetTailMood(Pose.tailWag, Pose.tailLow);
		}
	}

	/** Its left hand holds nothing and does nothing: free to be licked (an animal's kin). A one-handed weapon is in the right. */
	bool BodyLifeHandFree(const ASimPawnActor& Actor, const colony::ThingView& View, const colony::DefDatabase* Defs)
	{
		if (View.shield.valid() || View.workTool != 0 || View.toolkitTool != 0 || View.carryingPawn != colony::kNoEntity || View.swimming ||
			Actor.IsActionPlaying() || Actor.IsInMotionClip() || Actor.HasWorkLoop())
		{
			return false;
		}
		colony::WeaponHold Hold;
		return !View.weapon.valid() || (Defs && colony::holdFor(*Defs, View.weapon, Hold) && (Hold.hands < 2 || Hold.rest.set));
	}

	/** How far the animation alone has the head turned (degrees, to its right and up) in the pose drawn last. */
	void BodyLifeClipHead(const USkeletalMeshComponent* Mesh, const colony::BodyLifePose& Life, colony::BodyLifeBody& Body)
	{
		const USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
		const int32 HeadBone = Asset ? Asset->GetRefSkeleton().FindBoneIndex(TEXT("head")) : INDEX_NONE;
		if (HeadBone == INDEX_NONE)
		{
			return;
		}
		const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
		FQuat Rest = FQuat::Identity;
		for (int32 Bone = HeadBone; Bone != INDEX_NONE; Bone = Ref.GetParentIndex(Bone))
		{
			Rest = Ref.GetRefBonePose()[Bone].GetRotation() * Rest;
		}
		// The mesh faces +Y, its right is -X.
		const FVector Ahead = (Mesh->GetSocketTransform(TEXT("head"), RTS_Component).GetRotation() * Rest.Inverse()).RotateVector(FVector::YAxisVector);
		Body.clipYaw = FMath::Clamp(static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(-Ahead.X, Ahead.Y))) - Life.headYaw, -60.0f, 60.0f);
		Body.clipPitch = FMath::Clamp(static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Ahead.Z, FMath::Max(Ahead.Size2D(), 0.01)))) - Life.headPitch, -50.0f, 50.0f);
	}

	/** The head stays with the sights or the blow. */
	bool BodyLifeAiming(const colony::ThingView& View)
	{
		return View.meleePhase != colony::MeleePhase::Ready || View.blocking || View.shieldUp || View.reloading ||
			(View.weapon.valid() && (View.shotReadyIn > 0 || (View.fighting && View.fightTarget != colony::kNoEntity)));
	}
}

bool UBodyLifeSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UBodyLifeSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UBodyLifeSubsystem, STATGROUP_Tickables);
}

void UBodyLifeSubsystem::Initialize(FSubsystemCollectionBase& InCollection)
{
	Super::Initialize(InCollection);
	if (USimSubsystem* Sim = InCollection.InitializeDependency<USimSubsystem>())
	{
		Bridge = Sim;
		EventHandle = Sim->OnSimEvent.AddUObject(this, &UBodyLifeSubsystem::OnSimEvent);
	}
	InCollection.InitializeDependency<USimPawnSubsystem>();
}

void UBodyLifeSubsystem::Deinitialize()
{
	if (USimSubsystem* Sim = Bridge.Get())
	{
		Sim->OnSimEvent.Remove(EventHandle);
	}
	Super::Deinitialize();
}

void UBodyLifeSubsystem::OnSimEvent(const colony::Event& Event)
{
	const USimSubsystem* Source = Bridge.Get();
	if (Source && Source->GetSim() && GBodyLifeEnable.GetValueOnGameThread() != 0)
	{
		Life.hear(Event, Source->GetCurrentSnapshot());
	}
}

void UBodyLifeSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0);
	if (!Sim || !Pawns || !Camera)
	{
		return;
	}
	if (BuiltGeneration != Source->GetSimGeneration())
	{
		BuiltGeneration = Source->GetSimGeneration();
		Life = Source->GetDefs() ? colony::BodyLife(colony::BodyLifeRules::read(*Source->GetDefs())) : colony::BodyLife();
		Given.Reset();
	}

	const colony::Snapshot& Snapshot = Source->GetCurrentSnapshot();
	const FVector Origin = Source->GetWorldOrigin();
	const FVector Eye = Camera->GetCameraLocation();
	const double Reach = FMath::Square(static_cast<double>(FMath::Max(0.0f, GBodyLifeMetres.GetValueOnGameThread())) * 100.0);
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const colony::Entity Mine = Protagonist && Protagonist->IsDirectMode() ? Protagonist->GetControlled() : colony::kNoEntity;

	// The nearest of them.
	struct FNear
	{
		double Away;
		ASimPawnActor* Actor;
		const colony::ThingView* View;
	};
	TArray<FNear, TInlineAllocator<96>> List;
	if (GBodyLifeEnable.GetValueOnGameThread() != 0)
	{
		for (const TPair<uint32, TObjectPtr<ASimPawnActor>>& Pair : Pawns->GetPawns())
		{
			ASimPawnActor* Actor = Pair.Value;
			if (!Actor || !Actor->GetAnim())
			{
				continue;
			}
			const double Away = FVector::DistSquared(Actor->GetActorLocation(), Eye);
			const colony::ThingView* View = Away <= Reach ? Snapshot.find(static_cast<colony::Entity>(Pair.Key)) : nullptr;
			if (View)
			{
				List.Add({Away, Actor, View});
			}
		}
		const int32 Most = FMath::Max(1, GBodyLifeMax.GetValueOnGameThread());
		if (List.Num() > Most)
		{
			List.Sort([](const FNear& A, const FNear& B) { return A.Away < B.Away; });
			List.SetNum(Most);
		}
	}

	// The game stands still for a scene, its people don't.
	const float Speed = static_cast<float>(FMath::Max(Source->GetSpeed(), UFilmSubsystem::IsFilming(GetWorld()) ? 1 : 0));
	Bodies.clear();
	Bodies.reserve(static_cast<size_t>(List.Num()));
	for (const FNear& One : List)
	{
		const FVector Feet = (One.Actor->GetActorLocation() - Origin) / 100.0;
		colony::BodyLifeBody Body;
		Body.id = One.View->id;
		Body.x = static_cast<float>(Feet.X);
		Body.y = static_cast<float>(Feet.Y);
		Body.z = static_cast<float>(Feet.Z);
		Body.eyeM = 1.62f * One.Actor->GetBodyScale() * One.Actor->GetStanceHeight();
		if (One.View->posture == colony::PawnPosture::Sit)
		{
			Body.eyeM *= 0.72f;
		}
		Body.yaw = FMath::DegreesToRadians(FRotator::NormalizeAxis(One.Actor->GetActorRotation().Yaw));
		Body.vx = One.View->vx * static_cast<float>(colony::kStepsPerRealSecondAt1x);
		Body.vy = One.View->vy * static_cast<float>(colony::kStepsPerRealSecondAt1x);
		Body.off = BodyLifeOff(*One.Actor, *One.View);
		Body.eyesFree = Body.off && BodyLifeEyesFree(*One.Actor, *One.View);
		Body.aiming = BodyLifeAiming(*One.View);
		Body.sights = Body.aiming && One.View->meleePhase == colony::MeleePhase::Ready && !One.View->blocking && !One.View->shieldUp && !One.View->reloading &&
			One.View->weapon.valid() && Sim->combat().isGun(One.View->weapon);
		Body.tongue = One.Actor->GetKin().Kin > 0 && One.Actor->GetKinHeadWeight() > 0.0f;
		if (Body.tongue)
		{
			Body.cat = KinIsCat(One.Actor->GetKin().Kin);
			Body.angry = One.Actor->GetAngryFace();
			Body.hurt = One.Actor->GetPainFace();
		}
		Body.handFree = Body.tongue && BodyLifeHandFree(*One.Actor, *One.View, Source->GetDefs().get());
		if ((!Body.off || Body.eyesFree) && One.Actor->IsLiveFaceActive())
		{
			BodyLifeClipHead(One.Actor->GetAnim()->GetSkelMeshComponent(), One.Actor->GetAnim()->Inputs.Life, Body);
		}
		if (One.View->id == Mine)
		{
			Body.mine = true;
			const AProtagonistPawn* Player = Protagonist->GetBody();
			const bool bAlongGun = Player && Player->HasGunDrawn() && Player->GetAimBlend() > 0.05f;
			Body.aiming |= bAlongGun;
			Body.sights |= bAlongGun;
			const FRotator View = Camera->GetCameraRotation();
			Body.hasView = true;
			Body.viewYaw = FMath::DegreesToRadians(FRotator::NormalizeAxis(View.Yaw));
			Body.viewPitch = FMath::DegreesToRadians(FRotator::NormalizeAxis(View.Pitch));
		}
		Bodies.push_back(Body);
	}
	Life.update(*Sim, Snapshot, Bodies, FMath::Min(DeltaTime, 0.25f) * Speed);

	TSet<uint32> Now;
	for (const FNear& One : List)
	{
		const uint32 Id = static_cast<uint32>(One.View->id);
		if (const colony::BodyLifePose* Pose = Life.poseOf(One.View->id))
		{
			One.Actor->GetAnim()->Inputs.Life = *Pose;
			BodyLifeTail(*One.Actor, *Pose);
			Now.Add(Id);
		}
	}
	// Those who went out of reach (too far to see it) stand by their clips alone again.
	for (const uint32 Id : Given)
	{
		if (!Now.Contains(Id))
		{
			const TObjectPtr<ASimPawnActor>* Actor = Pawns->GetPawns().Find(Id);
			if (Actor && *Actor && (*Actor)->GetAnim())
			{
				(*Actor)->GetAnim()->Inputs.Life = colony::BodyLifePose();
				BodyLifeTail(**Actor, colony::BodyLifePose());
			}
		}
	}
	Given = MoveTemp(Now);
}
