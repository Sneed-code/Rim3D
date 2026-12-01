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
	/** How far behind the carrier's chest (out from its back) the carried chest goes, and how far up its spine (cm, 1.0 body). */
	constexpr float BodyCarryBack = 23.0f;
	constexpr float BodyCarryUp = 3.0f;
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
		return S < 0.45f ? FMath::Lerp(12.0f, 62.0f, BodyCarryEase(S / 0.45f)) : FMath::Lerp(62.0f, 36.0f, BodyCarryEase((S - 0.45f) / 0.55f));
	case 3:  // laying: down with it, then straightening as it slides off
		return S < 0.6f ? FMath::Lerp(36.0f, 64.0f, BodyCarryEase(S / 0.6f)) : FMath::Lerp(64.0f, 24.0f, BodyCarryEase((S - 0.6f) / 0.4f));
	default:
		return 36.0f;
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

bool UBodyCarrySubsystem::BackFrame(const ASimPawnActor& Carrier, const ASimPawnActor& Carried, FTransform& Out) const
{
	// The carrier's own mannequin (it drives the MakeHuman body): the line of its bent spine and the way its back faces.
	const USkeletalMeshComponent* Mesh = Carrier.GetBody();
	if (!Mesh || Mesh->GetBoneIndex(BodyCarryChest) == INDEX_NONE)
	{
		return false;
	}
	const FVector Chest = Mesh->GetSocketLocation(BodyCarryChest);
	FVector Up = FVector::UpVector;
	if (Mesh->GetBoneIndex(BodyCarryNeck) != INDEX_NONE && Mesh->GetBoneIndex(BodyCarryPelvis) != INDEX_NONE)
	{
		const FVector Spine = Mesh->GetSocketLocation(BodyCarryNeck) - Mesh->GetSocketLocation(BodyCarryPelvis);
		if (!Spine.IsNearlyZero())
		{
			Up = Spine.GetSafeNormal();
		}
	}
	const FVector Forward = Carrier.GetActorForwardVector();
	FVector Back = -(Forward - Up * FVector::DotProduct(Forward, Up));
	Back = Back.IsNearlyZero() ? -Forward : Back.GetSafeNormal();
	const float Scale = Carrier.GetBodyScale();
	// Back to back: the carried chest against the carrier's back, its front facing away, its head up the same spine.
	Out = FTransform(ChestRotation(Carried, Back, Up), Chest + Back * (BodyCarryBack * Scale) + Up * (BodyCarryUp * Scale));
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
	Joint->SetAngularSwing1Limit(EAngularConstraintMotion::ACM_Limited, 18.0f);
	Joint->SetAngularSwing2Limit(EAngularConstraintMotion::ACM_Limited, 18.0f);
	Joint->SetAngularTwistLimit(EAngularConstraintMotion::ACM_Limited, 12.0f);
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

void UBodyCarrySubsystem::UpdateHooks(FCarry& Carry, float Grip)
{
	ASimPawnActor* Carrier = Carry.Carrier.Get();
	ASimPawnActor* Carried = Carry.Carried.Get();
	USkeletalMeshComponent* Ragdoll = Carried ? Carried->GetBody() : nullptr;
	const USkeletalMeshComponent* Frame = Carrier ? Carrier->GetBody() : nullptr;
	if (!Carrier || !Ragdoll || !Frame || Frame->GetBoneIndex(BodyCarryChest) == INDEX_NONE || !Holder)
	{
		return;
	}
	const float Scale = Carrier->GetBodyScale();
	const FVector Chest = Frame->GetSocketLocation(BodyCarryChest);
	FVector Up = FVector::UpVector;
	if (Frame->GetBoneIndex(BodyCarryNeck) != INDEX_NONE && Frame->GetBoneIndex(BodyCarryPelvis) != INDEX_NONE)
	{
		Up = (Frame->GetSocketLocation(BodyCarryNeck) - Frame->GetSocketLocation(BodyCarryPelvis)).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	}
	const FVector Right = Carrier->GetActorRightVector();
	FVector Front = Carrier->GetActorForwardVector() - Up * FVector::DotProduct(Carrier->GetActorForwardVector(), Up);
	Front = Front.GetSafeNormal(UE_SMALL_NUMBER, Carrier->GetActorForwardVector());

	// The carrier's hands just in front of its shoulders, elbows down and out: holding the wrists hooked over them.
	USkeletalMeshComponent* Mesh = HoldDraw::VisibleMesh(*Carrier);
	UMakeHumanAnimInstance* Anim = Mesh ? Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance()) : nullptr;
	FVector HandAt[2];
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const float Sign = Side == 1 ? 1.0f : -1.0f;
		HandAt[Side] = Chest + (Up * 15.0f + Right * (Sign * 16.0f) + Front * 11.0f) * Scale;
		const FVector Elbow = Chest + (Front * 30.0f + Right * (Sign * 30.0f) - Up * 14.0f) * Scale;
		if (Anim)
		{
			const FTransform MeshWorld = Mesh->GetComponentTransform();
			if (Side == 1)
			{
				Anim->SetRightHandReach(Grip, MeshWorld.InverseTransformPosition(HandAt[Side]), MeshWorld.InverseTransformPosition(Elbow));
			}
			else
			{
				Anim->SetLeftHandReach(Grip, MeshWorld.InverseTransformPosition(HandAt[Side]), MeshWorld.InverseTransformPosition(Elbow));
			}
			Carry.bHands = true;
		}
	}

	// The carried wrists over those hands. Back to back its left hand comes over the carrier's right shoulder.
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const bool bCarriedRight = Side == 0;  // the carrier's left hand holds the carried right wrist
		const FTransform At(FQuat::Identity, HandAt[Side] + Up * (3.0f * Scale));
		USphereComponent* Hook = Carry.Hook[Side].Get();
		UPhysicsConstraintComponent* HookJoint = Carry.HookJoint[Side].Get();
		if (Grip > 0.5f && !HookJoint)
		{
			const FName Bone = BodyCarryHandBone(*Ragdoll, bCarriedRight);
			if (Bone.IsNone())
			{
				continue;
			}
			// Made where the wrist is now, then drawn softly to the hand: no jump.
			const FTransform WristNow(FQuat::Identity, Ragdoll->GetSocketLocation(Bone));
			Hook = BodyCarryPoint(*Holder, WristNow);
			HookJoint = NewObject<UPhysicsConstraintComponent>(Holder);
			HookJoint->SetMobility(EComponentMobility::Movable);
			HookJoint->RegisterComponent();
			HookJoint->SetWorldTransform(WristNow);
			HookJoint->SetDisableCollision(true);
			FConstraintProfileProperties& Profile = HookJoint->ConstraintInstance.ProfileInstance;
			Profile.LinearLimit.bSoftConstraint = true;
			Profile.LinearLimit.Stiffness = 500.0f;
			Profile.LinearLimit.Damping = 60.0f;
			HookJoint->SetLinearXLimit(ELinearConstraintMotion::LCM_Limited, 4.0f);
			HookJoint->SetLinearYLimit(ELinearConstraintMotion::LCM_Limited, 4.0f);
			HookJoint->SetLinearZLimit(ELinearConstraintMotion::LCM_Limited, 4.0f);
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
			// Eased from where the wrist was taken towards the hand as the grip closes.
			const FVector From = Hook->GetComponentLocation();
			Hook->SetWorldLocation(FMath::Lerp(From, At.GetLocation(), FMath::Clamp(Grip, 0.25f, 1.0f)));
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
	if (!Carrier || !Anchor || !Ragdoll || !Bridge || !BackFrame(*Carrier, *Carried, Back))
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
	UpdateHooks(Carry, Grip);
}

void UBodyCarrySubsystem::End(FCarry& Carry)
{
	for (int32 Side = 0; Side < 2; ++Side)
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
