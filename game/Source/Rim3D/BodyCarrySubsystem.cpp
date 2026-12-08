#include "BodyCarrySubsystem.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/PhysicsConstraintComponent.h"

#include "HoldDraw.h"
#include "MakeHumanAnimInstance.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Snapshot.h"

static TAutoConsoleVariable<int32> GBodyCarry(TEXT("Pawns.CarryOnBack"), 1,
	TEXT("1: a carried downed pawn or corpse rides on its carrier's back, back to back (its ragdoll held there), 0: left where it lies."));

namespace
{
	const FName BodyCarryChest(TEXT("spine_03"));
	const FName BodyCarryNeck(TEXT("neck_01"));
	const FName BodyCarryPelvis(TEXT("pelvis"));
	/** Over the shoulder (sneed 2026-12-07, a fireman's carry): the carried belly lies on the carrier's right shoulder,
	 *  its pelvis there, its chest hanging behind the carrier's back, head down, its back to the camera. Offsets from the
	 *  carrier's chest bone (cm, 1.0 body): the carried chest this far behind the back (more behind a worn pack), up and
	 *  to the right; the carried pelvis up on the shoulder. */
	constexpr float BodyCarryBack = 24.0f;
	constexpr float BodyCarryUp = 6.0f;
	constexpr float BodyCarrySide = 13.0f;
	constexpr float BodyCarryPelvisUp = 36.0f;
	constexpr float BodyCarryPelvisAhead = 6.0f;
	/** A worn pack (a jump pack): the carried body rides on its outer side, this far off it (cm). */
	constexpr float BodyCarryPackGap = 6.0f;
	/** Real weight (sneed 2026-12-07: "like it has 0 weight"): limbs swing heavily and settle instead of flailing. */
	constexpr float BodyCarryLinearDamping = 0.8f;
	constexpr float BodyCarryAngularDamping = 5.0f;
	/** Further than this (cm) from where it should be, the carried body is moved there at once (a teleport, a load). */
	constexpr float BodyCarrySnap = 150.0f;
	/** A carry the sim gives no lift time for (a fighter dragging a friend, a corpse): this long to get it up (s). */
	constexpr float BodyCarryOwnLiftSeconds = 0.9f;
	/** How quickly the shown lift or lay follows the sim's share (it moves 30 times a second; this smooths the steps). */
	constexpr float BodyCarryFollowRate = 14.0f;
	/** How high the chest rises above the straight line over the lift and the lay (cm, 1.0 body). */
	constexpr float BodyCarryLiftRise = 26.0f;
	constexpr float BodyCarryLayRise = 8.0f;
	/** Laid on the ground: this far behind the carrier (cm) and the chest this high; in a bed this high. */
	constexpr float BodyCarryLayBehind = 75.0f;
	constexpr float BodyCarryLayGroundUp = 16.0f;
	constexpr float BodyCarryLayBedUp = 62.0f;

	float BodyCarryEase(float T)
	{
		T = FMath::Clamp(T, 0.0f, 1.0f);
		return T * T * (3.0f - 2.0f * T);
	}

	FVector BodyCarryArc(const FVector& From, const FVector& To, float T, float Rise)
	{
		FVector At = FMath::Lerp(From, To, T);
		At.Z += Rise * 4.0f * T * (1.0f - T);
		return At;
	}

	/** Moves every body of a ragdoll so the chest lands on To, the rest kept as it lies relative to it, all still. */
	void BodyCarryTeleport(USkeletalMeshComponent& Mesh, const FTransform& To)
	{
		const FBodyInstance* Chest = Mesh.GetBodyInstance(BodyCarryChest);
		if (!Chest || !Chest->IsValidBodyInstance())
		{
			return;
		}
		FTransform From = Chest->GetUnrealWorldTransform();
		From.SetScale3D(FVector::OneVector);
		FTransform Target = To;
		Target.SetScale3D(FVector::OneVector);
		const FTransform Delta = From.Inverse() * Target;
		for (FBodyInstance* Body : Mesh.Bodies)
		{
			if (!Body || !Body->IsValidBodyInstance())
			{
				continue;
			}
			const FTransform Old = Body->GetUnrealWorldTransform();
			FTransform New = FTransform(Old.GetRotation(), Old.GetLocation()) * Delta;
			New.SetScale3D(Old.GetScale3D());
			Body->SetBodyTransform(New, ETeleportType::TeleportPhysics);
			Body->SetLinearVelocity(FVector::ZeroVector, false);
			Body->SetAngularVelocityInRadians(FVector::ZeroVector, false);
		}
	}

	/** The ragdoll bone a hand hooks by: the hand's body, else the forearm's (physics assets differ). */
	FName BodyCarryHandBone(const USkeletalMeshComponent& Ragdoll, bool bRight)
	{
		const FName Hand = bRight ? FName(TEXT("hand_r")) : FName(TEXT("hand_l"));
		const FName Fore = bRight ? FName(TEXT("lowerarm_r")) : FName(TEXT("lowerarm_l"));
		const FBodyInstance* HandBody = Ragdoll.GetBodyInstance(Hand);
		if (HandBody && HandBody->IsValidBodyInstance())
		{
			return Hand;
		}
		const FBodyInstance* ForeBody = Ragdoll.GetBodyInstance(Fore);
		return ForeBody && ForeBody->IsValidBodyInstance() ? Fore : NAME_None;
	}

	USphereComponent* BodyCarryPoint(AActor& Holder, const FTransform& At)
	{
		USphereComponent* Point = NewObject<USphereComponent>(&Holder);
		Point->SetSphereRadius(3.0f);
		Point->SetMobility(EComponentMobility::Movable);
		Point->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
		Point->SetCollisionResponseToAllChannels(ECR_Ignore);
		Point->SetHiddenInGame(true);
		Point->RegisterComponent();
		Point->SetWorldTransform(At);
		Point->SetSimulatePhysics(false);
		return Point;
	}
}

TStatId UBodyCarrySubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UBodyCarrySubsystem, STATGROUP_Tickables);
}

void UBodyCarrySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	BridgeSource = Collection.InitializeDependency<USimSubsystem>();
	Collection.InitializeDependency<USimPawnSubsystem>();
}

float UBodyCarrySubsystem::CarrierBend(const colony::ThingView& View)
{
	if (View.carryingPawn == colony::kNoEntity || View.downed || View.dead)
	{
		return 0.0f;
	}
	const float S = FMath::Clamp(View.carryShare, 0.0f, 1.0f);
	switch (View.carryPhase)
	{
	case 1:  // lifting: down to the body, then up with it on the back
		return S < 0.45f ? FMath::Lerp(12.0f, 62.0f, BodyCarryEase(S / 0.45f)) : FMath::Lerp(62.0f, 14.0f, BodyCarryEase((S - 0.45f) / 0.55f));
	case 3:  // laying: down with it, then straightening as it slides off
		return S < 0.6f ? FMath::Lerp(14.0f, 64.0f, BodyCarryEase(S / 0.6f)) : FMath::Lerp(64.0f, 24.0f, BodyCarryEase((S - 0.6f) / 0.4f));
	default:
		return 14.0f;  // a fireman's carry stands nearly straight, the weight over the shoulder
	}
}

FQuat UBodyCarrySubsystem::ChestRotation(const ASimPawnActor& Carried, const FVector& Front, const FVector& Up) const
{
	const USkeletalMeshComponent* Ragdoll = Carried.GetBody();
	const USkeletalMesh* Asset = Ragdoll ? Ragdoll->GetSkeletalMeshAsset() : nullptr;
	if (!Asset)
	{
		return FRotationMatrix::MakeFromXZ(Front, Up).ToQuat();
	}
	// The chest's own rest turn in the mesh, and the mesh's own front and up (a mannequin faces +Y in its mesh): the body
	// frame that sends the mesh's front to Front and its up to Up, times the chest's rest turn, is the chest's turn.
	const FQuat ChestRest = FTransform(Asset->GetComposedRefPoseMatrix(BodyCarryChest)).GetRotation();
	const FQuat MeshToActor = Ragdoll->GetRelativeRotation().Quaternion();
	const FVector LocalFront = MeshToActor.UnrotateVector(FVector::ForwardVector);
	const FVector LocalUp = MeshToActor.UnrotateVector(FVector::UpVector);
	const FQuat Want = FRotationMatrix::MakeFromXZ(Front, Up).ToQuat();
	const FQuat Local = FRotationMatrix::MakeFromXZ(LocalFront, LocalUp).ToQuat();
	return Want * Local.Inverse() * ChestRest;
}

bool UBodyCarrySubsystem::CarrierFrame(const ASimPawnActor& Carrier, FVector& Chest, FVector& Up, FVector& Front, FVector& Right) const
{
	const USkeletalMeshComponent* Mesh = Carrier.GetBody();
	if (!Mesh || Mesh->GetBoneIndex(BodyCarryChest) == INDEX_NONE)
	{
		return false;
	}
	Chest = Mesh->GetSocketLocation(BodyCarryChest);
	Up = FVector::UpVector;
	if (Mesh->GetBoneIndex(BodyCarryNeck) != INDEX_NONE && Mesh->GetBoneIndex(BodyCarryPelvis) != INDEX_NONE)
	{
		const FVector Spine = Mesh->GetSocketLocation(BodyCarryNeck) - Mesh->GetSocketLocation(BodyCarryPelvis);
		if (!Spine.IsNearlyZero())
		{
			Up = Spine.GetSafeNormal();
		}
	}
	const FVector Forward = Carrier.GetActorForwardVector();
	Front = Forward - Up * FVector::DotProduct(Forward, Up);
	Front = Front.IsNearlyZero() ? Forward : Front.GetSafeNormal();
	Right = FVector::CrossProduct(Up, Front).GetSafeNormal();
	return true;
}

float UBodyCarrySubsystem::PackDepth(const ASimPawnActor& Carrier, const FVector& Chest, const FVector& Front)
{
	// How far a worn back pack (its model, a jump pack) stands out behind the chest bone, past the plain back.
	float Furthest = 0.0f;
	const TArray<TObjectPtr<UMeshComponent>>& Meshes = Carrier.GetWornMeshes();
	const TArray<uint32>& Items = Carrier.GetWornMeshItems();
	for (int32 I = 0; I < Meshes.Num() && I < Items.Num(); ++I)
	{
		const FString* Cut = Carrier.GetGarmentCuts().Find(Items[I]);
		const UMeshComponent* Pack = Meshes[I].Get();
		if (!Cut || *Cut != TEXT("BackProp") || !Pack || !Pack->IsVisible())
		{
			continue;
		}
		const FBox Box = Pack->Bounds.GetBox();
		for (int32 K = 0; K < 8; ++K)
		{
			const FVector Corner(K & 1 ? Box.Max.X : Box.Min.X, K & 2 ? Box.Max.Y : Box.Min.Y, K & 4 ? Box.Max.Z : Box.Min.Z);
			Furthest = FMath::Max(Furthest, static_cast<float>(FVector::DotProduct(Chest - Corner, Front)));
		}
	}
	return Furthest;
}

bool UBodyCarrySubsystem::BackFrame(const ASimPawnActor& Carrier, const ASimPawnActor& Carried, FTransform& Out, FVector* OutPelvis) const
{
	FVector Chest, Up, Front, Right;
	if (!CarrierFrame(Carrier, Chest, Up, Front, Right))
	{
		return false;
	}
	const float Scale = Carrier.GetBodyScale();
	// Behind a worn pack the body lies on the pack's outer side ("attached to the back of that"), else on the back.
	const float Back = FMath::Max(BodyCarryBack * Scale, PackDepth(Carrier, Chest, Front) + BodyCarryPackGap * Scale);
	const FVector Pelvis = Chest + (Up * BodyCarryPelvisUp + Right * BodyCarrySide + Front * BodyCarryPelvisAhead) * Scale;
	const FVector ChestAt = Chest - Front * Back + (Up * BodyCarryUp + Right * BodyCarrySide) * Scale;
	// Head down the carrier's back: the carried body's "up" (pelvis to head) runs from the shoulder down behind; its front
	// (belly) faces the carrier, so its back faces whoever stands behind.
	const FVector HeadWay = (ChestAt - Pelvis).GetSafeNormal(UE_SMALL_NUMBER, -Up);
	FVector Belly = Front - HeadWay * FVector::DotProduct(Front, HeadWay);
	Belly = Belly.IsNearlyZero() ? Front : Belly.GetSafeNormal();
	Out = FTransform(ChestRotation(Carried, Belly, HeadWay), ChestAt);
	if (OutPelvis)
	{
		*OutPelvis = Pelvis;
	}
	return true;
}

bool UBodyCarrySubsystem::Begin(FCarry& Carry)
{
	ASimPawnActor* Carried = Carry.Carried.Get();
	ASimPawnActor* Carrier = Carry.Carrier.Get();
	USkeletalMeshComponent* Ragdoll = Carried ? Carried->GetBody() : nullptr;
	const FBodyInstance* Chest = Ragdoll ? Ragdoll->GetBodyInstance(BodyCarryChest) : nullptr;
	if (!Carrier || !Ragdoll || !Carried->IsRagdoll() || !Chest || !Chest->IsValidBodyInstance())
	{
		return false;
	}
	if (!Holder)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
		USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("BodyCarryRoot"));
		Holder->SetRootComponent(Root);
		Root->RegisterComponent();
	}
	// Nothing moves at once: the joint takes the chest where it lies, and its point then travels up onto the back.
	Carry.Start = Chest->GetUnrealWorldTransform();
	Carry.Start.SetScale3D(FVector::OneVector);
	Carried->ResetRagdollFloor(false);
	Ragdoll->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);

	USphereComponent* Anchor = BodyCarryPoint(*Holder, Carry.Start);
	UPhysicsConstraintComponent* Joint = NewObject<UPhysicsConstraintComponent>(Holder);
	Joint->SetMobility(EComponentMobility::Movable);
	Joint->RegisterComponent();
	Joint->SetWorldTransform(Carry.Start);
	Joint->SetDisableCollision(true);
	Joint->SetLinearXLimit(ELinearConstraintMotion::LCM_Locked, 0.0f);
	Joint->SetLinearYLimit(ELinearConstraintMotion::LCM_Locked, 0.0f);
	Joint->SetLinearZLimit(ELinearConstraintMotion::LCM_Locked, 0.0f);
	// The chest may sway a little; the arms, head and legs hang free from it by the ragdoll's own joints.
	// The back holds still on the shoulder (sneed 2026-12-07: "they shouldn't have their back moving"); arms, head and legs
	// hang from it by the ragdoll's own joints, heavily (damped) like a real body.
	Joint->SetAngularSwing1Limit(EAngularConstraintMotion::ACM_Limited, 4.0f);
	Joint->SetAngularSwing2Limit(EAngularConstraintMotion::ACM_Limited, 4.0f);
	Joint->SetAngularTwistLimit(EAngularConstraintMotion::ACM_Limited, 3.0f);
	for (FBodyInstance* Body : Ragdoll->Bodies)
	{
		if (Body && Body->IsValidBodyInstance())
		{
			Carry.Damping.Add(FVector2f(Body->LinearDamping, Body->AngularDamping));
			Body->LinearDamping = BodyCarryLinearDamping;
			Body->AngularDamping = BodyCarryAngularDamping;
			Body->UpdateDampingProperties();
		}
		else
		{
			Carry.Damping.Add(FVector2f(-1.0f, -1.0f));
		}
	}
	Joint->SetConstrainedComponents(Anchor, NAME_None, Ragdoll, BodyCarryChest);

	Carry.Anchor = Anchor;
	Carry.Joint = Joint;
	Carry.Lift = 0.0f;
	Carry.Lay = 0.0f;
	Carry.bLaying = false;
	Ragdoll->WakeAllRigidBodies();
	++PickUps;
	return true;
}

void UBodyCarrySubsystem::UpdateHooks(FCarry& Carry, float Grip, const FVector& PelvisAt)
{
	ASimPawnActor* Carrier = Carry.Carrier.Get();
	ASimPawnActor* Carried = Carry.Carried.Get();
	USkeletalMeshComponent* Ragdoll = Carried ? Carried->GetBody() : nullptr;
	FVector Chest, Up, Front, Right;
	if (!Carrier || !Ragdoll || !Holder || !CarrierFrame(*Carrier, Chest, Up, Front, Right))
	{
		return;
	}
	const float Scale = Carrier->GetBodyScale();

	// The carrier's right arm wraps the carried legs just in front of its shoulder (a fireman's carry); the left hand is free.
	USkeletalMeshComponent* Mesh = HoldDraw::VisibleMesh(*Carrier);
	UMakeHumanAnimInstance* Anim = Mesh ? Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance()) : nullptr;
	const FVector HandAt = Chest + (Up * 8.0f + Right * 17.0f + Front * 20.0f) * Scale;
	if (Anim)
	{
		const FVector Elbow = Chest + (Front * 14.0f + Right * 32.0f - Up * 16.0f) * Scale;
		const FTransform MeshWorld = Mesh->GetComponentTransform();
		Anim->SetRightHandReach(Grip, MeshWorld.InverseTransformPosition(HandAt), MeshWorld.InverseTransformPosition(Elbow));
		Anim->SetLeftHandReach(0.0f, FVector::ZeroVector, FVector::ZeroVector);
		Carry.bHands = true;
	}

	// The knees in the crook of that arm, the pelvis on the shoulder. Each held by a soft joint made where the bone is now
	// and drawn to its place as the grip closes: no jump.
	const FName Bones[BodyCarryHooks] = {FName(TEXT("calf_l")), FName(TEXT("calf_r")), BodyCarryPelvis};
	const FVector Targets[BodyCarryHooks] = {HandAt - Right * (5.0f * Scale) + Up * (4.0f * Scale), HandAt + Right * (5.0f * Scale) + Up * (4.0f * Scale), PelvisAt};
	for (int32 Side = 0; Side < BodyCarryHooks; ++Side)
	{
		USphereComponent* Hook = Carry.Hook[Side].Get();
		UPhysicsConstraintComponent* HookJoint = Carry.HookJoint[Side].Get();
		if (Grip > 0.5f && !HookJoint)
		{
			FName Bone = Bones[Side];
			const FBodyInstance* Body = Ragdoll->GetBodyInstance(Bone);
			if ((!Body || !Body->IsValidBodyInstance()) && Side < 2)
			{
				Bone = Side == 0 ? FName(TEXT("thigh_l")) : FName(TEXT("thigh_r"));  // physics assets differ
				Body = Ragdoll->GetBodyInstance(Bone);
			}
			if (!Body || !Body->IsValidBodyInstance())
			{
				continue;
			}
			const FTransform BoneNow(FQuat::Identity, Ragdoll->GetSocketLocation(Bone));
			Hook = BodyCarryPoint(*Holder, BoneNow);
			HookJoint = NewObject<UPhysicsConstraintComponent>(Holder);
			HookJoint->SetMobility(EComponentMobility::Movable);
			HookJoint->RegisterComponent();
			HookJoint->SetWorldTransform(BoneNow);
			HookJoint->SetDisableCollision(true);
			FConstraintProfileProperties& Profile = HookJoint->ConstraintInstance.ProfileInstance;
			Profile.LinearLimit.bSoftConstraint = true;
			Profile.LinearLimit.Stiffness = Side == 2 ? 2000.0f : 700.0f;
			Profile.LinearLimit.Damping = Side == 2 ? 200.0f : 80.0f;
			const float Slack = Side == 2 ? 2.0f : 4.0f;
			HookJoint->SetLinearXLimit(ELinearConstraintMotion::LCM_Limited, Slack);
			HookJoint->SetLinearYLimit(ELinearConstraintMotion::LCM_Limited, Slack);
			HookJoint->SetLinearZLimit(ELinearConstraintMotion::LCM_Limited, Slack);
			HookJoint->SetAngularSwing1Limit(EAngularConstraintMotion::ACM_Free, 0.0f);
			HookJoint->SetAngularSwing2Limit(EAngularConstraintMotion::ACM_Free, 0.0f);
			HookJoint->SetAngularTwistLimit(EAngularConstraintMotion::ACM_Free, 0.0f);
			HookJoint->SetConstrainedComponents(Hook, NAME_None, Ragdoll, Bone);
			Carry.Hook[Side] = Hook;
			Carry.HookJoint[Side] = HookJoint;
		}
		else if (Grip < 0.3f && HookJoint)
		{
			HookJoint->BreakConstraint();
			HookJoint->DestroyComponent();
			if (Hook)
			{
				Hook->DestroyComponent();
			}
			Carry.Hook[Side] = nullptr;
			Carry.HookJoint[Side] = nullptr;
			continue;
		}
		if (Hook && HookJoint)
		{
			const FVector From = Hook->GetComponentLocation();
			Hook->SetWorldLocation(FMath::Lerp(From, Targets[Side], FMath::Clamp(Grip, 0.25f, 1.0f)));
		}
	}
}

void UBodyCarrySubsystem::Hold(FCarry& Carry, const colony::ThingView& CarrierView, float DeltaTime)
{
	ASimPawnActor* Carrier = Carry.Carrier.Get();
	ASimPawnActor* Carried = Carry.Carried.Get();
	USphereComponent* Anchor = Carry.Anchor.Get();
	USkeletalMeshComponent* Ragdoll = Carried ? Carried->GetBody() : nullptr;
	USimSubsystem* Bridge = BridgeSource.Get();
	FTransform Back;
	FVector PelvisAt = FVector::ZeroVector;
	if (!Carrier || !Anchor || !Ragdoll || !Bridge || !BackFrame(*Carrier, *Carried, Back, &PelvisAt))
	{
		return;
	}
	const float Scale = Carrier->GetBodyScale();
	const float Follow = FMath::Clamp(DeltaTime * BodyCarryFollowRate, 0.0f, 1.0f);

	// How far up (or back down) the body is: the sim's share, smoothed; a carry with no timing of its own gets up by itself.
	switch (CarrierView.carryPhase)
	{
	case 0:
		Carry.Lift = FMath::Min(1.0f, Carry.Lift + DeltaTime / BodyCarryOwnLiftSeconds);
		break;
	case 1:
		Carry.Lift = FMath::Lerp(Carry.Lift, FMath::Clamp(CarrierView.carryShare, 0.0f, 1.0f), Follow);
		break;
	case 2:
		Carry.Lift = FMath::Lerp(Carry.Lift, 1.0f, Follow);
		break;
	default:
		if (!Carry.bLaying)
		{
			Carry.bLaying = true;
			Carry.LayFrom = Anchor->GetComponentTransform();
			Carry.Lay = 0.0f;
		}
		Carry.Lay = FMath::Lerp(Carry.Lay, FMath::Clamp(CarrierView.carryShare, 0.0f, 1.0f), Follow);
		break;
	}

	FTransform Want;
	if (!Carry.bLaying)
	{
		const float E = BodyCarryEase(Carry.Lift);
		Want = FTransform(FQuat::Slerp(Carry.Start.GetRotation(), Back.GetRotation(), E),
			BodyCarryArc(Carry.Start.GetLocation(), Back.GetLocation(), E, BodyCarryLiftRise * Scale));
	}
	else
	{
		// Down onto its back: behind the carrier on the ground, or onto the bed the sim lays it in, head away from the carrier.
		const FVector Forward = Carrier->GetActorForwardVector();
		FVector To;
		if (CarrierView.carryToBed)
		{
			To = Bridge->SimToWorld(CarrierView.carryToX, CarrierView.carryToY, CarrierView.level) + FVector::UpVector * BodyCarryLayBedUp;
		}
		else
		{
			const FVector Feet = Carrier->GetActorLocation();
			To = Feet - Forward.GetSafeNormal2D() * (BodyCarryLayBehind * Scale);
			To.Z = Bridge->SimToWorld(CarrierView.x, CarrierView.y, CarrierView.level).Z + BodyCarryLayGroundUp;
		}
		FVector Away = (To - Carrier->GetActorLocation()).GetSafeNormal2D();
		if (Away.IsNearlyZero())
		{
			Away = -Forward.GetSafeNormal2D();
		}
		const FQuat Lying = ChestRotation(*Carried, FVector::UpVector, Away);
		const float E = BodyCarryEase(Carry.Lay);
		Want = FTransform(FQuat::Slerp(Carry.LayFrom.GetRotation(), Lying, E),
			BodyCarryArc(Carry.LayFrom.GetLocation(), To, E, BodyCarryLayRise * Scale));
	}

	// A carrier that jumped (a teleport, a load) takes the body with it at once; otherwise the joint pulls it along.
	const FBodyInstance* Chest = Ragdoll->GetBodyInstance(BodyCarryChest);
	if (!Carry.bLaying && Carry.Lift > 0.98f && Chest && FVector::Dist(Chest->GetUnrealWorldTransform().GetLocation(), Want.GetLocation()) > BodyCarrySnap)
	{
		Anchor->SetWorldTransform(Want, false, nullptr, ETeleportType::TeleportPhysics);
		BodyCarryTeleport(*Ragdoll, Want);
	}
	else
	{
		Anchor->SetWorldTransform(Want);
	}

	// The grip closes near the top of the lift and opens early in the lay.
	const float Grip = FMath::Clamp((Carry.Lift - 0.7f) / 0.3f, 0.0f, 1.0f) * (1.0f - FMath::Clamp(Carry.Lay / 0.35f, 0.0f, 1.0f));
	UpdateHooks(Carry, Grip, PelvisAt);
}

void UBodyCarrySubsystem::End(FCarry& Carry)
{
	for (int32 Side = 0; Side < BodyCarryHooks; ++Side)
	{
		if (UPhysicsConstraintComponent* HookJoint = Carry.HookJoint[Side].Get())
		{
			HookJoint->BreakConstraint();
			HookJoint->DestroyComponent();
		}
		if (USphereComponent* Hook = Carry.Hook[Side].Get())
		{
			Hook->DestroyComponent();
		}
	}
	if (UPhysicsConstraintComponent* Joint = Carry.Joint.Get())
	{
		Joint->BreakConstraint();
		Joint->DestroyComponent();
	}
	if (USphereComponent* Anchor = Carry.Anchor.Get())
	{
		Anchor->DestroyComponent();
	}
	if (ASimPawnActor* Carried = Carry.Carried.Get())
	{
		if (USkeletalMeshComponent* Ragdoll = Carried->GetBody(); Ragdoll && Carried->IsRagdoll())
		{
			Ragdoll->SetCollisionProfileName(TEXT("Ragdoll"));
			for (int32 I = 0; I < Ragdoll->Bodies.Num() && I < Carry.Damping.Num(); ++I)
			{
				FBodyInstance* Body = Ragdoll->Bodies[I];
				if (Body && Body->IsValidBodyInstance() && Carry.Damping[I].X >= 0.0f)
				{
					Body->LinearDamping = Carry.Damping[I].X;
					Body->AngularDamping = Carry.Damping[I].Y;
					Body->UpdateDampingProperties();
				}
			}
			// It settles where it was laid: the floor under it there now.
			Carried->ResetRagdollFloor(true);
			Ragdoll->WakeAllRigidBodies();
		}
	}
	if (ASimPawnActor* Carrier = Carry.Carrier.Get(); Carrier && Carry.bHands)
	{
		USkeletalMeshComponent* Mesh = HoldDraw::VisibleMesh(*Carrier);
		if (UMakeHumanAnimInstance* Anim = Mesh ? Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance()) : nullptr)
		{
			Anim->SetRightHandReach(0.0f, FVector::ZeroVector, FVector::ZeroVector);
			Anim->SetLeftHandReach(0.0f, FVector::ZeroVector, FVector::ZeroVector);
		}
	}
	Carry = FCarry{};
}

void UBodyCarrySubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	USimSubsystem* Bridge = BridgeSource.Get();
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	TSet<uint32> Seen;
	if (Bridge && Pawns && Bridge->GetSim() && GBodyCarry.GetValueOnGameThread() != 0)
	{
		const colony::Snapshot& Snapshot = Bridge->GetCurrentSnapshot();
		// Paused, the shown lift and lay hold still too.
		const float GameDelta = DeltaTime * static_cast<float>(FMath::Max(0, Bridge->GetSpeed()));
		for (const colony::ThingView& View : Snapshot.things)
		{
			if (View.carriedBy == colony::kNoEntity)
			{
				continue;
			}
			const colony::ThingView* CarrierView = Snapshot.find(View.carriedBy);
			ASimPawnActor* Carried = Pawns->FindPawn(View.id);
			ASimPawnActor* Carrier = Pawns->FindPawn(View.carriedBy);
			if (!CarrierView || !Carried || !Carrier || !Carried->IsRagdoll())
			{
				continue;  // not limp yet (the ragdoll starts with the fight effects); tried again next frame
			}
			const uint32 Key = entt::to_integral(View.id);
			FCarry* Carry = Carries.Find(Key);
			if (Carry && Carry->Carrier.Get() != Carrier)
			{
				End(*Carry);  // handed to someone else
				Carries.Remove(Key);
				Carry = nullptr;
			}
			if (!Carry)
			{
				FCarry Made;
				Made.Carrier = Carrier;
				Made.Carried = Carried;
				if (!Begin(Made))
				{
					continue;
				}
				Carry = &Carries.Add(Key, Made);
			}
			Seen.Add(Key);
			Hold(*Carry, *CarrierView, GameDelta);
		}
	}
	for (auto It = Carries.CreateIterator(); It; ++It)
	{
		if (!Seen.Contains(It.Key()))
		{
			End(It.Value());
			It.RemoveCurrent();
		}
	}
}
