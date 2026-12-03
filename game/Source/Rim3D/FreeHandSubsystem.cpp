#include "FreeHandSubsystem.h"

#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/PhysicsHandleComponent.h"
#include <imgui.h>

#include "ColonyHudStyle.h"
#include "ColonyHudSubsystem.h"
#include "HoldDraw.h"
#include "InventoryPanelSubsystem.h"
#include "KeyBindings.h"
#include "MakeHumanAnimInstance.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"
#include "SoftContactSubsystem.h"

#include "ColonySim/Snapshot.h"

namespace
{
	TAutoConsoleVariable<float> GFreeHandMaxGrabKg(TEXT("FreeHand.MaxGrabKg"), 40.0f,
		TEXT("Heaviest loose thing (or ragdoll part) the free hand takes hold of with physics, kg."), ECVF_Default);
	TAutoConsoleVariable<float> GFreeHandMouse(TEXT("FreeHand.MouseSpeed"), 1.0f, TEXT("How fast the mouse moves the free hand."), ECVF_Default);

	constexpr float FreeHandGrabRadius = 14.0f;   // cm round the palm a loose thing is taken from
	constexpr float FreeHandPalmAhead = 7.0f;     // cm from the wrist bone to the middle of the palm
	constexpr float FreeHandSurfaceGap = 2.5f;    // cm the palm stays off a surface it lands on
	constexpr float FreeHandEase = 5.0f;          // 1/s: how fast the hand comes onto its goal when the mode starts
	constexpr float FreeHandFollow = 16.0f;       // 1/s: how fast the goal follows the mouse
	constexpr float FreeHandMinReach = 0.35f;
	constexpr float FreeHandMaxReach = 1.0f;
	constexpr float FreeHandKneelBelow = 60.0f;   // cm over the ground: a point wanted lower than this, the body kneels
	constexpr float FreeHandStandAbove = 85.0f;   // and stands again once it is wanted higher than this
	constexpr float FreeHandLostCm = 70.0f;       // a held thing pulled this far from the palm is let go (stuck)

	const ERim3DAction FreeHandTakenKeys[] = {ERim3DAction::Attack, ERim3DAction::AimBlock, ERim3DAction::Thrust, ERim3DAction::HeavyAttack};

	const TCHAR* FreeHandBone(bool bRight, const TCHAR* Left, const TCHAR* Right) { return bRight ? Right : Left; }
}

void UFreeHandSubsystem::Deinitialize()
{
	TurnOff();
	Super::Deinitialize();
}

USkeletalMeshComponent* UFreeHandSubsystem::FindBodyMesh(FString* OutWhyNot) const
{
	const auto Refuse = [OutWhyNot](const FString& Why) -> USkeletalMeshComponent*
	{
		if (OutWhyNot)
		{
			*OutWhyNot = Why;
		}
		return nullptr;
	};
	UWorld* World = GetWorld();
	const UProtagonistSubsystem* Prot = World ? World->GetSubsystem<UProtagonistSubsystem>() : nullptr;
	const USimPawnSubsystem* Pawns = World ? World->GetSubsystem<USimPawnSubsystem>() : nullptr;
	if (!Prot || !Pawns || Prot->GetControlled() == colony::kNoEntity)
	{
		return Refuse(TEXT("nobody is under direct control"));
	}
	ASimPawnActor* Actor = Pawns->FindPawn(Prot->GetControlled());
	USkeletalMeshComponent* Mesh = Actor ? HoldDraw::VisibleMesh(*Actor) : nullptr;
	if (!Mesh)
	{
		return Refuse(TEXT("the controlled pawn has no drawn body"));
	}
	if (Mesh->GetBoneIndex(TEXT("hand_r")) == INDEX_NONE)
	{
		return Refuse(FString::Printf(TEXT("the body %s has no hand_r bone"), *GetNameSafe(Mesh->GetSkeletalMeshAsset())));
	}
	if (!Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance()))
	{
		return Refuse(FString::Printf(TEXT("the body's animation is %s, not the MakeHuman one"), *GetNameSafe(Mesh->GetAnimInstance())));
	}
	return Mesh;
}

bool UFreeHandSubsystem::SetOn(bool bWant)
{
	if (!bWant)
	{
		TurnOff();
		return true;
	}
	UWorld* World = GetWorld();
	const UProtagonistSubsystem* Prot = World ? World->GetSubsystem<UProtagonistSubsystem>() : nullptr;
	FString WhyNot;
	USkeletalMeshComponent* Mesh = FindBodyMesh(&WhyNot);
	if (!Prot || !Prot->IsDirectMode() || !Mesh)
	{
		LastRefusal = !Prot || !Prot->IsDirectMode() ? FString(TEXT("not under direct control")) : WhyNot;
		UE_LOG(LogTemp, Display, TEXT("Free hand can't come on: %s"), *LastRefusal);
		return false;
	}
	LastRefusal.Reset();
	// The right hand when both are empty, else the left (the weapon stays in the right).
	bRightHand = true;
	if (const USimSubsystem* Bridge = World->GetSubsystem<USimSubsystem>())
	{
		const colony::ThingView* View = Bridge->GetCurrentSnapshot().find(Prot->GetControlled());
		bRightHand = !(View && View->weapon.valid());
	}
	bOn = true;
	bGoalStarted = false;
	bGripping = false;
	Alpha = 0.0f;
	Cursor = FVector2D(bRightHand ? 0.62 : 0.38, 0.56);
	LastMesh = Mesh;
	for (const ERim3DAction Action : FreeHandTakenKeys)
	{
		Rim3DKeys::SetSuppressed(Action, true);
	}
	UE_LOG(LogTemp, Display, TEXT("Free hand on (%s hand)"), bRightHand ? TEXT("right") : TEXT("left"));
	return true;
}

void UFreeHandSubsystem::TurnOff()
{
	if (Handle && Handle->GetGrabbedComponent())
	{
		Handle->ReleaseComponent();
	}
	if (USkeletalMeshComponent* Mesh = LastMesh.Get())
	{
		ApplyGoal(*Mesh, true);
		if (ASimPawnActor* Actor = bKneeling ? Cast<ASimPawnActor>(Mesh->GetOwner()) : nullptr)
		{
			Actor->SetFreeHandKneel(false);
		}
	}
	bKneeling = false;
	if (UWorld* World = GetWorld())
	{
		if (USoftContactSubsystem* Soft = World->GetSubsystem<USoftContactSubsystem>(); Soft && bTouching)
		{
			Soft->SetProbe(FVector::ZeroVector, FVector::ZeroVector, 0.0f);
		}
	}
	if (bOn)
	{
		for (const ERim3DAction Action : FreeHandTakenKeys)
		{
			Rim3DKeys::SetSuppressed(Action, false);
		}
		UE_LOG(LogTemp, Display, TEXT("Free hand off"));
	}
	bOn = false;
	bGripping = false;
	bTouching = false;
	bLooking = false;
	Alpha = 0.0f;
}

bool UFreeHandSubsystem::HandleWheel(float Notches)
{
	if (!bOn)
	{
		return false;
	}
	Reach = FMath::Clamp(Reach + Notches * 0.06f, FreeHandMinReach, FreeHandMaxReach);
	return true;
}

bool UFreeHandSubsystem::IsHolding() const
{
	return Handle && Handle->GetGrabbedComponent() != nullptr;
}

UPrimitiveComponent* UFreeHandSubsystem::GetHeld() const
{
	return Handle ? Handle->GetGrabbedComponent() : nullptr;
}

FVector UFreeHandSubsystem::GetHandBone() const
{
	const USkeletalMeshComponent* Mesh = LastMesh.Get();
	return Mesh ? Mesh->GetSocketLocation(FreeHandBone(bRightHand, TEXT("hand_l"), TEXT("hand_r"))) : FVector::ZeroVector;
}

void UFreeHandSubsystem::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const UProtagonistSubsystem* Prot = World ? World->GetSubsystem<UProtagonistSubsystem>() : nullptr;
	if (!PC || !Prot)
	{
		return;
	}
	const UInventoryPanelSubsystem* Inventory = World->GetSubsystem<UInventoryPanelSubsystem>();
	const UColonyHudSubsystem* Hud = World->GetSubsystem<UColonyHudSubsystem>();
	const bool bCanUse = Prot->IsDirectMode() && !Prot->IsBuildUiOpen() && !(Inventory && Inventory->IsOpen()) && !(Hud && Hud->IsMainMenuOpen());
	if (bCanUse && Rim3DKeys::WasPressed(PC, ERim3DAction::FreeHandToggle))
	{
		SetOn(!bOn);
	}
	if (!bOn)
	{
		return;
	}
	USkeletalMeshComponent* Mesh = FindBodyMesh();
	if (!bCanUse || !Mesh)
	{
		TurnOff();
		return;
	}
	if (LastMesh.Get() != Mesh)
	{
		if (USkeletalMeshComponent* Old = LastMesh.Get())
		{
			ApplyGoal(*Old, true);
		}
		LastMesh = Mesh;
	}
	bLooking = !bScripted && Rim3DKeys::IsDown(PC, ERim3DAction::FreeHandLook);
	if (!bLooking && !bScripted)
	{
		float DX = 0.0f;
		float DY = 0.0f;
		PC->GetInputMouseDelta(DX, DY);
		const float Speed = 0.004f * FMath::Max(0.1f, GFreeHandMouse.GetValueOnGameThread());
		Cursor.X = FMath::Clamp(Cursor.X + DX * Speed, 0.04, 0.96);
		Cursor.Y = FMath::Clamp(Cursor.Y - DY * Speed * 1.6f, 0.04, 0.96);
	}
	Alpha = FMath::Min(1.0f, Alpha + DeltaTime * FreeHandEase);
	UpdateGoal(DeltaTime, *Mesh);
	const bool bGrip = bScripted ? bScriptedGrip : Rim3DKeys::IsDown(PC, ERim3DAction::FreeHandGrip);
	UpdateGrip(bGrip, *Mesh);
	ApplyGoal(*Mesh, false);
	if (!bScripted)
	{
		DrawMarker();
	}
}

void UFreeHandSubsystem::UpdateKneel(USkeletalMeshComponent& Mesh, const FVector& Shoulder, float ArmLength, bool bWanted, const FVector& Wanted)
{
	ASimPawnActor* Actor = Cast<ASimPawnActor>(Mesh.GetOwner());
	if (!Actor)
	{
		return;
	}
	// The ground under the feet, and how far out the wanted point is from the shoulder on the flat.
	const double Ground = FMath::Min(Mesh.GetSocketLocation(TEXT("foot_l")).Z, Mesh.GetSocketLocation(TEXT("foot_r")).Z) - 8.0;
	const double Out = FVector::Dist2D(Wanted, Shoulder);
	const double Above = Wanted.Z - Ground;
	bool bKneel = bKneeling;
	if (!bWanted || Out > ArmLength + 70.0f)
	{
		bKneel = false;
	}
	else if (!bKneeling && Above < FreeHandKneelBelow)
	{
		bKneel = true;
	}
	else if (bKneeling && Above > FreeHandStandAbove)
	{
		bKneel = false;
	}
	if (bKneel != bKneeling)
	{
		bKneeling = bKneel;
		Actor->SetFreeHandKneel(bKneel);
	}
}

void UFreeHandSubsystem::UpdateGoal(float DeltaTime, USkeletalMeshComponent& Mesh)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World->GetFirstPlayerController();
	const FVector Shoulder = Mesh.GetSocketLocation(FreeHandBone(bRightHand, TEXT("upperarm_l"), TEXT("upperarm_r")));
	const FVector Elbow = Mesh.GetSocketLocation(FreeHandBone(bRightHand, TEXT("lowerarm_l"), TEXT("lowerarm_r")));
	const FVector Wrist = Mesh.GetSocketLocation(FreeHandBone(bRightHand, TEXT("hand_l"), TEXT("hand_r")));
	const float ArmLength = FMath::Max(30.0f, static_cast<float>(FVector::Dist(Shoulder, Elbow) + FVector::Dist(Elbow, Wrist)));

	FVector Desired = GoalWorld;
	// What the hand is after, before the arm's reach cuts it short: low enough and near enough, the body kneels for it.
	bool bWanted = false;
	FVector Wanted = FVector::ZeroVector;
	bool bTouch = false;
	FVector Normal = FVector::UpVector;
	if (bScripted)
	{
		Desired = ScriptedPoint;
		Wanted = ScriptedPoint;
		bWanted = true;
	}
	else
	{
		int32 SizeX = 0;
		int32 SizeY = 0;
		PC->GetViewportSize(SizeX, SizeY);
		FVector Origin;
		FVector Direction;
		if (SizeX > 0 && SizeY > 0 &&
			PC->DeprojectScreenPositionToWorld(static_cast<float>(Cursor.X * SizeX), static_cast<float>(Cursor.Y * SizeY), Origin, Direction))
		{
			// What the mouse points at within the arm's reach: the hand lands on it.
			const float Far = static_cast<float>(FVector::Dist(Origin, Shoulder)) + ArmLength * 1.3f;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(FreeHandReach), true);
			Params.AddIgnoredActor(Mesh.GetOwner());
			if (Holder)
			{
				Params.AddIgnoredActor(Holder);
			}
			if (UPrimitiveComponent* Held = GetHeld())
			{
				Params.AddIgnoredComponent(Held);
			}
			FCollisionObjectQueryParams Objects;
			Objects.AddObjectTypesToQuery(ECC_WorldStatic);
			Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
			Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
			Objects.AddObjectTypesToQuery(ECC_Pawn);
			FHitResult Hit;
			const bool bHit = World->LineTraceSingleByObjectType(Hit, Origin, Origin + Direction * Far, Objects, Params);
			if (bHit)
			{
				Wanted = Hit.ImpactPoint;
				bWanted = true;
			}
			if (bHit && FVector::Dist(Hit.ImpactPoint, Shoulder) <= ArmLength * 1.05f)
			{
				Normal = Hit.ImpactNormal.GetSafeNormal(UE_SMALL_NUMBER, -Direction);
				const FVector Along = (Hit.ImpactPoint - Shoulder).GetSafeNormal(UE_SMALL_NUMBER, Direction);
				Desired = Hit.ImpactPoint + Normal * FreeHandSurfaceGap - Along * FreeHandPalmAhead;
				bTouch = true;
			}
			else
			{
				// Nothing there: out along the mouse's ray as far as the wheel's reach, round the shoulder.
				const float Radius = ArmLength * Reach;
				const FVector ToOrigin = Origin - Shoulder;
				const double B = FVector::DotProduct(ToOrigin, Direction);
				const double C = ToOrigin.SizeSquared() - static_cast<double>(Radius) * Radius;
				const double Disc = B * B - C;
				if (Disc >= 0.0)
				{
					Desired = Origin + Direction * (-B + FMath::Sqrt(Disc));
				}
				else
				{
					const FVector Closest = Origin + Direction * (-B);
					Desired = Shoulder + (Closest - Shoulder).GetClampedToMaxSize(Radius);
				}
			}
		}
	}
	UpdateKneel(Mesh, Shoulder, ArmLength, bWanted, Wanted);
	// Never further than the arm reaches: from the shoulder, or below it from the waist, as the body bows from the
	// waist to bring the shoulder down to it (the arm solver's bow, FMakeHumanHandGoal::bBow).
	if (Desired.Z < Shoulder.Z && Mesh.GetBoneIndex(TEXT("spine_01")) != INDEX_NONE)
	{
		const FVector Waist = Mesh.GetSocketLocation(TEXT("spine_01"));
		Desired = Waist + (Desired - Waist).GetClampedToMaxSize(static_cast<float>(FVector::Dist(Waist, Shoulder)) + ArmLength * 0.95f);
	}
	else
	{
		Desired = Shoulder + (Desired - Shoulder).GetClampedToMaxSize(ArmLength * 0.98f);
	}
	if (!bGoalStarted)
	{
		GoalWorld = Wrist;
		bGoalStarted = true;
	}
	GoalWorld = FMath::Lerp(GoalWorld, Desired, 1.0f - FMath::Exp(-FreeHandFollow * DeltaTime));
	SurfaceNormal = Normal;

	// The palm on skin pushes it in (docs/design/soft-body.md): the contact probe sits on the palm while it touches.
	if (USoftContactSubsystem* Soft = World->GetSubsystem<USoftContactSubsystem>())
	{
		if (bTouch)
		{
			const FVector Palm = GoalWorld + (Desired - Shoulder).GetSafeNormal() * FreeHandPalmAhead;
			Soft->SetProbe(Palm - Normal * 1.5f, Palm + Normal * 1.5f, 4.5f);
		}
		else if (bTouching)
		{
			Soft->SetProbe(FVector::ZeroVector, FVector::ZeroVector, 0.0f);
		}
	}
	bTouching = bTouch;
}

void UFreeHandSubsystem::UpdateGrip(bool bGrip, USkeletalMeshComponent& Mesh)
{
	UWorld* World = GetWorld();
	const FVector Wrist = Mesh.GetSocketLocation(FreeHandBone(bRightHand, TEXT("hand_l"), TEXT("hand_r")));
	const FVector Middle = Mesh.GetSocketLocation(FreeHandBone(bRightHand, TEXT("middle_01_l"), TEXT("middle_01_r")));
	const FVector Palm = Wrist + (Middle - Wrist).GetSafeNormal() * FreeHandPalmAhead;
	if (bGrip && !bGripping)
	{
		// Closing the hand next to something loose takes hold of it.
		if (!Holder)
		{
			FActorSpawnParameters SpawnParams;
			SpawnParams.ObjectFlags |= RF_Transient;
			Holder = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Palm), SpawnParams);
			if (Holder)
			{
				USceneComponent* Root = NewObject<USceneComponent>(Holder);
				Holder->SetRootComponent(Root);
				Root->RegisterComponent();
				Handle = NewObject<UPhysicsHandleComponent>(Holder);
				Handle->SetLinearDamping(120.0f);
				Handle->SetLinearStiffness(900.0f);
				Handle->SetAngularDamping(200.0f);
				Handle->SetAngularStiffness(600.0f);
				Handle->SetInterpolationSpeed(40.0f);
				Handle->RegisterComponent();
			}
		}
		TArray<FOverlapResult> Overlaps;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(FreeHandGrab), false);
		Params.AddIgnoredActor(Mesh.GetOwner());
		FCollisionObjectQueryParams Objects;
		Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
		Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
		Objects.AddObjectTypesToQuery(ECC_Pawn);
		World->OverlapMultiByObjectType(Overlaps, Palm, FQuat::Identity, Objects, FCollisionShape::MakeSphere(FreeHandGrabRadius), Params);
		UPrimitiveComponent* Best = nullptr;
		FName BestBone = NAME_None;
		double BestDist = TNumericLimits<double>::Max();
		const float MaxKg = GFreeHandMaxGrabKg.GetValueOnGameThread();
		for (const FOverlapResult& Overlap : Overlaps)
		{
			UPrimitiveComponent* Comp = Overlap.GetComponent();
			if (!Comp || Comp->GetOwner() == Mesh.GetOwner())
			{
				continue;
			}
			FName Bone = NAME_None;
			if (const USkeletalMeshComponent* Skel = Cast<USkeletalMeshComponent>(Comp))
			{
				Bone = Skel->FindClosestBone(Palm, nullptr, 0.0f, true);
			}
			if (!Comp->IsSimulatingPhysics(Bone))
			{
				continue;
			}
			const FBodyInstance* Body = Comp->GetBodyInstance(Bone);
			if (!Body || Body->GetBodyMass() > MaxKg)
			{
				continue;
			}
			FVector Closest = Palm;
			Comp->GetClosestPointOnCollision(Palm, Closest, Bone);
			const double Dist = FVector::DistSquared(Closest, Palm);
			if (Dist < BestDist)
			{
				BestDist = Dist;
				Best = Comp;
				BestBone = Bone;
			}
		}
		if (Best && Handle)
		{
			Best->WakeAllRigidBodies();
			HeldBone = BestBone;
			Handle->GrabComponentAtLocationWithRotation(Best, BestBone, Palm, Mesh.GetSocketRotation(FreeHandBone(bRightHand, TEXT("hand_l"), TEXT("hand_r"))));
			UE_LOG(LogTemp, Display, TEXT("Free hand took hold of %s (%s)"), *GetNameSafe(Best->GetOwner()), *BestBone.ToString());
		}
	}
	else if (!bGrip && bGripping && IsHolding())
	{
		// Letting go: it flies on with the hand's speed (a throw).
		Handle->ReleaseComponent();
	}
	bGripping = bGrip;
	if (IsHolding())
	{
		UPrimitiveComponent* Held = GetHeld();
		Handle->SetTargetLocationAndRotation(Palm, Mesh.GetSocketRotation(FreeHandBone(bRightHand, TEXT("hand_l"), TEXT("hand_r"))));
		FVector HeldAt = Palm;
		if (Held && Held->GetClosestPointOnCollision(Palm, HeldAt, HeldBone) >= 0.0f && FVector::Dist(HeldAt, Palm) > FreeHandLostCm)
		{
			Handle->ReleaseComponent();  // caught on something, or the thing was taken away
		}
	}
}

void UFreeHandSubsystem::ApplyGoal(USkeletalMeshComponent& Mesh, bool bClear)
{
	UMakeHumanAnimInstance* Anim = Cast<UMakeHumanAnimInstance>(Mesh.GetAnimInstance());
	if (!Anim)
	{
		return;
	}
	FMakeHumanHandGoal Goal;
	if (!bClear)
	{
		const FTransform C = Mesh.GetComponentTransform();
		const FVector Shoulder = Mesh.GetSocketLocation(FreeHandBone(bRightHand, TEXT("upperarm_l"), TEXT("upperarm_r")));
		const AActor* Owner = Mesh.GetOwner();
		const FVector Up = Owner ? Owner->GetActorUpVector() : FVector::UpVector;
		const FVector Side = Owner ? Owner->GetActorRightVector() * (bRightHand ? 1.0f : -1.0f) : FVector::ZeroVector;
		// The elbow down and a little out, as a reaching arm hangs.
		const FVector ElbowAt = FMath::Lerp(Shoulder, GoalWorld, 0.5f) - Up * 22.0f + Side * 12.0f;
		Goal.Alpha = FMath::SmoothStep(0.0f, 1.0f, Alpha);
		Goal.Space = EMakeHumanGoalSpace::Component;
		Goal.Target = FTransform(C.InverseTransformPosition(GoalWorld));
		Goal.bElbowPoint = true;
		Goal.ElbowPoint = C.InverseTransformPosition(ElbowAt);
		Goal.bCurl = bGripping;
		Goal.CurlWrap = IsHolding() ? 1.0f : 1.5f;  // round what it holds, else a closed fist
		Goal.bBow = true;                            // bow from the waist for what the arm alone can't reach
	}
	Anim->SetFreeHandGoal(bRightHand, Goal);
	if (bClear)
	{
		Anim->SetFreeHandGoal(!bRightHand, FMakeHumanHandGoal());
	}
}

void UFreeHandSubsystem::DrawMarker() const
{
	const ImGui::FScopedContext ScopedContext;
	if (!ScopedContext)
	{
		return;
	}
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	if (Viewport->Size.x <= 0.0f || Viewport->Size.y <= 0.0f)
	{
		return;
	}
	const float Scale = FMath::Clamp(Viewport->Size.y / 1080.0f, 1.0f, 2.0f);
	ImDrawList* Draw = ImGui::GetForegroundDrawList();
	const ImVec2 At(Viewport->Pos.x + static_cast<float>(Cursor.X) * Viewport->Size.x, Viewport->Pos.y + static_cast<float>(Cursor.Y) * Viewport->Size.y);
	const ImU32 Ring = bGripping ? IM_COL32(255, 210, 120, 230) : (bTouching ? IM_COL32(170, 230, 170, 220) : IM_COL32(235, 235, 235, 170));
	Draw->AddCircle(At, (bGripping ? 5.0f : 8.0f) * Scale, Ring, 24, 2.0f * Scale);
	const char* Hint = "Free hand   left mouse grip   right mouse look   wheel reach   J done";
	const ImVec2 Size = ImGui::CalcTextSize(Hint);
	const ImVec2 TextAt(Viewport->Pos.x + (Viewport->Size.x - Size.x) * 0.5f, Viewport->Pos.y + Viewport->Size.y - Size.y - 64.0f * Scale);
	Draw->AddRectFilled(ImVec2(TextAt.x - 10.0f * Scale, TextAt.y - 5.0f * Scale), ImVec2(TextAt.x + Size.x + 10.0f * Scale, TextAt.y + Size.y + 5.0f * Scale),
		IM_COL32(12, 14, 16, 150), 4.0f * Scale);
	Draw->AddText(TextAt, IM_COL32(235, 230, 215, 235), Hint);
}
