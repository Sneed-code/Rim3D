// Thrown weapons, the pila (sneed 2026-12-04, docs/design/bows.md "The pila"). Cosmetic: the sim plays the throw clip,
// lets the pila go at its release (ShotFired) and plays the draw clip that takes the next one off the back; this shows it.
//
// - The stock on the back (defs `visual.backStock`, three): pilas fanned up over the right shoulder, the one nearest the
//   shoulder taken by each draw. Three show while none is in the hand, two while one is.
// - The wind-up: the pila in the hand is turned about its grip to point along the throw (at the crosshair, or the AI's
//   target), eased in, so the wrist's own turns in the clip never wave it about.
// - Thrown (the throw clip past its release): gone from the hand; the flying one is UFightSubsystem's tracer model,
//   starting at this one's point (GetThrownTip).
// - The draw: hidden till the hand reaches behind the neck (the draw clip's grab), then it is the back one, taken where it
//   was and brought round into the hand's hold by the clip's end.

#include "WeaponDrawSubsystem.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"

#include "FightSubsystem.h"
#include "HoldDraw.h"
#include "PawnActor.h"
#include "SimSubsystem.h"

#include "ColonySim/BodyMotion.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Hold.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

namespace
{
	/** The stock's middle: behind spine_03 and up (cm at body scale 1), its shafts up and out over the right shoulder. */
	constexpr float PilaBackOutCm = 15.0f;
	constexpr float PilaBackUpCm = 32.0f;  // the butts clear of the ground, the points well over the head
	constexpr float PilaBackLean = 0.42f;   // right per unit up
	constexpr float PilaBackTilt = 0.12f;   // back per unit up
	/** The fan: each next one this far further left and out (cm), and a little lower. */
	constexpr float PilaFanSideCm = 4.5f;
	constexpr float PilaFanOutCm = 2.0f;
	constexpr float PilaFanDownCm = 3.0f;
	/** Turning to the throw: eased in over this share of the time to the release; the point a little above the aim line. */
	constexpr float PilaAimRampSeconds = 0.3f;
	constexpr float PilaAimUpDegrees = 8.0f;
	/** Hidden this long after the release when no clip shows yet (the step between the throw clip and the draw clip). */
	constexpr float PilaGapSeconds = 0.3f;

	float PilaSmooth(float X)
	{
		const float C = FMath::Clamp(X, 0.0f, 1.0f);
		return C * C * (3.0f - 2.0f * C);
	}
}

void UWeaponDrawSubsystem::SetUpPila(ASimPawnActor& Actor, FDisplayed& Shown)
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
	UStaticMeshComponent* Body = Shown.Component.Get();
	if (!Sim || !Bridge->GetDefs() || !Body || !Body->GetStaticMesh() || !Shown.Def.valid())
	{
		return;
	}
	const colony::Def& Def = Bridge->GetDefs()->get(Shown.Def);
	const std::string ThrowName = Def.text("throw.clip");
	const std::string DrawName = Def.text("throw.drawClip");
	const colony::MotionClip* Throw = ThrowName.empty() ? nullptr : Sim->combat().motion().clip(ThrowName);
	if (!Throw)
	{
		return;
	}
	Shown.bPila = true;
	Shown.PilaThrowClip = Throw->def;
	Shown.PilaRelease = Throw->hitSeconds > 0.0f ? Throw->hitSeconds : Throw->seconds * 0.5f;
	if (const colony::MotionClip* Draw = DrawName.empty() ? nullptr : Sim->combat().motion().clip(DrawName))
	{
		Shown.PilaDrawClip = Draw->def;
		Shown.PilaGrab = Draw->hitSeconds > 0.0f ? Draw->hitSeconds : Draw->seconds * 0.5f;
		Shown.PilaDrawEnd = Draw->seconds;
	}
	const int32 Stock = FMath::Clamp(static_cast<int32>(Def.number("visual.backStock", 0.0)), 0, 6);
	for (int32 i = 0; i < Stock; ++i)
	{
		UStaticMeshComponent* Spare = MakeComponent(Actor, Body->GetStaticMesh());
		Spare->SetCastShadow(true);
		Spare->SetVisibility(false);
		Shown.PilaBack.Add(Spare);
	}
}

bool UWeaponDrawSubsystem::IsThrowClip(const colony::ThingView& View) const
{
	if (!View.motionClip.valid())
	{
		return false;
	}
	const FPawnWeapons* Found = Weapons.Find(entt::to_integral(View.id));
	if (!Found)
	{
		return false;
	}
	for (const FDisplayed& Shown : Found->Slots)
	{
		if (Shown.bPila && Shown.Def == View.weapon && (View.motionClip == Shown.PilaThrowClip || View.motionClip == Shown.PilaDrawClip))
		{
			return true;
		}
	}
	return false;
}

void UWeaponDrawSubsystem::UpdatePila(ASimPawnActor& Actor, const colony::ThingView& View, FDisplayed& Shown, const colony::WeaponHold& Hold, bool bShow,
									  bool bBackShown, bool bInHands, bool bControlled, float Size, float PilaDelta, FTransform& World, bool& bOutHideHand)
{
	bOutHideHand = false;
	const USkeletalMeshComponent* Mesh = HoldDraw::VisibleMesh(Actor);
	const UStaticMeshComponent* Body = Shown.Component.Get();
	if (!Mesh || !Body || !Body->GetStaticMesh())
	{
		for (const TWeakObjectPtr<UStaticMeshComponent>& Spare : Shown.PilaBack)
		{
			if (Spare.IsValid())
			{
				Spare->SetVisibility(false);
			}
		}
		return;
	}
	const bool bCurrent = View.weapon == Shown.Def;
	const bool bInThrow = bCurrent && View.motionClip.valid() && View.motionClip == Shown.PilaThrowClip;
	const bool bInDraw = bCurrent && View.motionClip.valid() && View.motionClip == Shown.PilaDrawClip;
	const float T = View.motionTime;
	const bool bWindUp = bInThrow && T < Shown.PilaRelease;
	const bool bThrown = bInThrow && T >= Shown.PilaRelease;
	if (bThrown)
	{
		Shown.PilaGap = PilaGapSeconds;
	}
	else if (bInDraw)
	{
		Shown.PilaGap = 0.0f;
	}
	else
	{
		Shown.PilaGap = FMath::Max(0.0f, Shown.PilaGap - PilaDelta);
	}
	const bool bBeforeGrab = bInDraw && T < Shown.PilaGrab;
	const bool bHidden = bCurrent && (bThrown || bBeforeGrab || (Shown.PilaGap > 0.0f && !bInThrow));
	bOutHideHand = bInHands && bHidden;
	if (bOutHideHand)
	{
		++PilaHiddenFrames;
	}

	// The body's frame from its bones (the stock leans with the back), and its scale.
	const FVector Spine3 = Mesh->GetSocketLocation(TEXT("spine_03"));
	const FVector Spine1 = Mesh->GetBoneIndex(TEXT("spine_01")) != INDEX_NONE ? Mesh->GetSocketLocation(TEXT("spine_01")) : Spine3 - FVector(0.0, 0.0, 20.0);
	const FVector Neck = Mesh->GetBoneIndex(TEXT("neck_01")) != INDEX_NONE ? Mesh->GetSocketLocation(TEXT("neck_01")) : Spine3 + FVector(0.0, 0.0, 20.0);
	const FVector ArmL = Mesh->GetSocketLocation(TEXT("upperarm_l"));
	const FVector ArmR = Mesh->GetSocketLocation(TEXT("upperarm_r"));
	const FVector Up = (Neck - Spine1).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	const FVector Right = (ArmR - ArmL - Up * FVector::DotProduct(ArmR - ArmL, Up)).GetSafeNormal(UE_SMALL_NUMBER, Actor.GetActorRightVector());
	const FVector Fwd = FVector::CrossProduct(Right, Up).GetSafeNormal(UE_SMALL_NUMBER, Actor.GetActorForwardVector());
	const float BodyScale = FMath::Clamp(static_cast<float>(FVector::Dist(ArmL, ArmR)) / 34.0f, 0.6f, 1.6f);
	const FBox Bounds = Body->GetStaticMesh()->GetBoundingBox();
	const FVector Middle = Bounds.GetCenter();
	const FVector Shaft = (Up + Right * PilaBackLean - Fwd * PilaBackTilt).GetSafeNormal();
	const FQuat BackTurn = FRotationMatrix::MakeFromXZ(Shaft, -Fwd).ToQuat();
	auto BackSlot = [&](int32 Index) {
		const FVector At = Spine3 + (-Fwd * (PilaBackOutCm + PilaFanOutCm * Index) + Up * (PilaBackUpCm - PilaFanDownCm * Index) -
									 Right * (PilaFanSideCm * Index)) * BodyScale;
		return FTransform(BackTurn, At - BackTurn.RotateVector(Middle * Size), FVector(Size));
	};

	// The stock: one fewer while the pawn has one in its hand (taken off the back by the draw).
	const bool bHandHasOne = bCurrent && bInHands && !bHidden;
	const int32 Stock = Shown.PilaBack.Num();
	const int32 Showing = !bShow || !bBackShown ? 0 : FMath::Max(0, Stock - (bHandHasOne || !bCurrent ? 1 : 0));
	Shown.PilaBackShown = Showing;
	PilaBackShownNow += Showing;
	for (int32 i = 0; i < Stock; ++i)
	{
		UStaticMeshComponent* Spare = Shown.PilaBack[i].Get();
		if (!Spare)
		{
			continue;
		}
		// The first (nearest the right shoulder) is the one the draw takes.
		const bool bVisible = i >= Stock - Showing;
		Spare->SetVisibility(bVisible);
		if (bVisible)
		{
			Spare->SetWorldTransform(BackSlot(i));
		}
	}

	if (!bInHands || !bCurrent)
	{
		Shown.PilaAim = 0.0f;
		Shown.bPilaGrabbed = false;
		return;
	}
	const FVector GripLocal(Hold.main.x, Hold.main.y, Hold.main.z);
	const FName HandBone = HoldDraw::HandBone(Hold);
	FTransform HandWorld = Mesh->GetSocketTransform(HandBone, RTS_World);
	HandWorld.SetScale3D(FVector::OneVector);

	// The draw: from the grab it is the back one, carried by the hand from where it lay, and turned into the hold.
	if (bInDraw && !bBeforeGrab)
	{
		if (!Shown.bPilaGrabbed)
		{
			Shown.bPilaGrabbed = true;
			FTransform Taken = BackSlot(0);
			Taken.SetScale3D(FVector::OneVector);
			Shown.PilaGrabInHand = Taken.GetRelativeTransform(HandWorld);
			++PilaGrabs;
		}
		FTransform Carried = Shown.PilaGrabInHand * HandWorld;
		const float Share = PilaSmooth((T - Shown.PilaGrab) / FMath::Max(0.1f, (Shown.PilaDrawEnd - Shown.PilaGrab) * 0.8f));
		World.SetRotation(FQuat::Slerp(Carried.GetRotation(), World.GetRotation(), Share));
		World.SetLocation(FMath::Lerp(Carried.GetLocation(), World.GetLocation(), static_cast<double>(Share)));
	}
	else if (!bInDraw)
	{
		Shown.bPilaGrabbed = false;
	}

	// The wind-up: point it along the throw, turned about the grip in the hand.
	Shown.PilaAim = bWindUp ? PilaSmooth(T / FMath::Max(0.05f, FMath::Min(PilaAimRampSeconds, Shown.PilaRelease))) : FMath::FInterpConstantTo(Shown.PilaAim, 0.0f, PilaDelta, 6.0f);
	if (Shown.PilaAim > 0.001f)
	{
		const FVector Grip = World.TransformPosition(GripLocal);
		FVector Target = Grip + Actor.GetActorForwardVector() * 1000.0;
		const UFightSubsystem* Fight = GetWorld()->GetSubsystem<UFightSubsystem>();
		const USimSubsystem* Bridge = BridgeSource.Get();
		FVector Aimed;
		if (bControlled && Fight && Fight->ComputeAimPoint(Aimed))
		{
			Target = Aimed;
		}
		else if (View.fightTarget != colony::kNoEntity && Bridge && Bridge->GetBlendedLocation(View.fightTarget, Aimed))
		{
			Target = Aimed + FVector(0.0, 0.0, 110.0);
		}
		FVector Way = (Target - Grip).GetSafeNormal(UE_SMALL_NUMBER, Actor.GetActorForwardVector());
		// Never pointed back over the shoulder at a target behind: no more than square to the facing.
		if (FVector::DotProduct(Way, Actor.GetActorForwardVector()) < 0.0)
		{
			Way = (Way - Actor.GetActorForwardVector() * FVector::DotProduct(Way, Actor.GetActorForwardVector())).GetSafeNormal(UE_SMALL_NUMBER, Actor.GetActorForwardVector());
		}
		const FVector Side = FVector::CrossProduct(FVector::UpVector, Way).GetSafeNormal(UE_SMALL_NUMBER, Actor.GetActorRightVector());
		Way = Way.RotateAngleAxis(-PilaAimUpDegrees, Side);
		const FQuat Pointed = FRotationMatrix::MakeFromXZ(Way, FVector::UpVector).ToQuat();
		const FQuat Turn = FQuat::Slerp(World.GetRotation(), Pointed, Shown.PilaAim);
		World.SetRotation(Turn);
		World.SetLocation(Grip - Turn.RotateVector(GripLocal * Size));
		if (Shown.PilaAim > 0.9f)
		{
			++PilaAimFrames;
		}
	}
	if (!bOutHideHand && bShow)
	{
		Shown.PilaTip = World.TransformPosition(FVector(Bounds.Max.X, Middle.Y, Middle.Z));
		Shown.PilaTipAge = 0.0f;
	}
	else
	{
		Shown.PilaTipAge += PilaDelta;
	}
}

bool UWeaponDrawSubsystem::GetThrownTip(colony::Entity Pawn, FVector& OutTip) const
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	const colony::ThingView* View = Bridge ? Bridge->GetCurrentSnapshot().find(Pawn) : nullptr;
	const FPawnWeapons* Found = Weapons.Find(entt::to_integral(Pawn));
	if (!View || !Found)
	{
		return false;
	}
	for (const FDisplayed& Shown : Found->Slots)
	{
		if (Shown.bPila && Shown.Def == View->weapon && Shown.PilaTipAge < 0.5f)
		{
			OutTip = Shown.PilaTip;
			return true;
		}
	}
	return false;
}
