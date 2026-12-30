// The timed parry as the game draws it (sneed 2026-12-29, docs/design/parry.md "How it looks"). The sim says when two weapons
// are about to meet and when they did (Snapshot parryIn, parrySince); colony::ParryArm says where the arms go for it, from
// where both weapons are; the arm solver puts both hands there, over whatever clip plays. Nothing here names a weapon or a clip.

#include "WeaponDrawSubsystem.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"

#include "FightSubsystem.h"
#include "HoldDraw.h"
#include "MakeHumanAnimInstance.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Hold.h"
#include "ColonySim/Melee.h"
#include "ColonySim/ParryArm.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

namespace
{
	colony::arm::V3 ParryTo(const FVector& V) { return {V.X, V.Y, V.Z}; }
	FVector ParryFrom(const colony::arm::V3& V) { return FVector(V.x, V.y, V.z); }

	/** The whole weapon moved as the rule says. */
	FTransform ParryMoved(const FTransform& Weapon, const colony::ParryMove& Move)
	{
		FTransform Out = Weapon;
		Out.SetLocation(ParryFrom(Move.at(ParryTo(Weapon.GetLocation()))));
		Out.SetRotation((FQuat(ParryFrom(Move.axis), FMath::DegreesToRadians(Move.degrees)) * Weapon.GetRotation()).GetNormalized());
		return Out;
	}

	/** Both hands on a weapon placed at `Weapon`, and the arms behind them, as the arm solver would have them. */
	bool ParryHandsOn(const USkeletalMeshComponent& Mesh, const UMakeHumanAnimInstance& Anim, const colony::WeaponHold& Hold, const HoldDraw::FPoints& Points,
		float Size, const FTransform& Weapon, bool bFreeHand, colony::ParryHands& Out)
	{
		for (const TCHAR* Bone : {TEXT("upperarm_l"), TEXT("upperarm_r"), TEXT("lowerarm_l"), TEXT("lowerarm_r"), TEXT("hand_l"), TEXT("hand_r"), TEXT("spine_01"), TEXT("spine_03"), TEXT("head")})
		{
			if (Mesh.GetBoneIndex(Bone) == INDEX_NONE)
			{
				return false;
			}
		}
		const bool bRight = Hold.hand != colony::HoldHand::Left;
		HoldDraw::FPinned Pinned;
		FTransform Clip[2];
		FVector Fingers[2];
		FVector Palm[2];
		if (!HoldDraw::PinHands(&Mesh, Hold, Points, Size, Weapon, Pinned) || !Anim.GetAnimatedHand(bRight, Clip[0], Fingers[0], Palm[0]))
		{
			return false;
		}
		Out.right = bRight;
		Out.twoHands = Pinned.bOff && Anim.GetAnimatedHand(!bRight, Clip[1], Fingers[1], Palm[1]);
		const FTransform Hand[2] = {Pinned.MainHand, Pinned.OffInMain * Pinned.MainHand};
		const auto Carried = [&](int32 I, const FVector& V) { return ParryTo(Hand[I].TransformVectorNoScale(Clip[I].InverseTransformVectorNoScale(V))); };
		Out.wrist = ParryTo(Hand[0].GetLocation());
		Out.fingers = Carried(0, Fingers[0]);
		Out.palm = Carried(0, Palm[0]);
		if (Out.twoHands)
		{
			Out.offWrist = ParryTo(Hand[1].GetLocation());
			Out.offFingers = Carried(1, Fingers[1]);
			Out.offPalm = Carried(1, Palm[1]);
		}
		else if (bFreeHand && Anim.GetAnimatedHand(!bRight, Clip[1], Fingers[1], Palm[1]))
		{
			// Nothing in it: as its clip has it, and the parry puts it up as a guard.
			Out.offFree = true;
			Out.offWrist = ParryTo(Clip[1].GetLocation());
			Out.offFingers = ParryTo(Fingers[1]);
			Out.offPalm = ParryTo(Palm[1]);
		}
		Out.shoulder[0] = ParryTo(Mesh.GetSocketLocation(TEXT("upperarm_l")));
		Out.shoulder[1] = ParryTo(Mesh.GetSocketLocation(TEXT("upperarm_r")));
		const FVector Shoulder = Mesh.GetSocketLocation(bRight ? TEXT("upperarm_r") : TEXT("upperarm_l"));
		const FVector Elbow = Mesh.GetSocketLocation(bRight ? TEXT("lowerarm_r") : TEXT("lowerarm_l"));
		Out.upper = FVector::Dist(Shoulder, Elbow);
		Out.lower = FVector::Dist(Elbow, Mesh.GetSocketLocation(bRight ? TEXT("hand_r") : TEXT("hand_l")));
		return true;
	}

	/** A weapon this thick (cm) where two meet. */
	constexpr double ParryBladeCm = 1.0;
	constexpr double ParryLimbCm = 4.0;
}

FTransform UWeaponDrawSubsystem::DrawParry(ASimPawnActor& Actor, const colony::ThingView& View, FPawnWeapons& Pawn, const colony::WeaponHold& Hold,
	const FTransform& Placed, const FTransform& InHand, float Free, float Size, const FMakeHumanShape* Shape, const FTransform& Hands)
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
	USkeletalMeshComponent* Mesh = HoldDraw::VisibleMesh(Actor);
	const UMakeHumanAnimInstance* Anim = Mesh ? Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance()) : nullptr;
	const bool bRight = Hold.hand != colony::HoldHand::Left;
	// Where the weapon would be without any of this: at its place, or in the hand as the clip alone has it.
	FTransform HandAlone;
	FVector Fingers, Palm;
	if (!Sim || !Anim || Hold.grip == colony::HoldGrip::Gun || Hold.grip == colony::HoldGrip::Bow || !Anim->GetAnimatedHand(bRight, HandAlone, Fingers, Palm))
	{
		Pawn.Parry.reset();
		return Hands;
	}
	FTransform InClip = InHand * HandAlone;
	InClip.SetScale3D(FVector::OneVector);
	FTransform Alone(FQuat::Slerp(Placed.GetRotation(), InClip.GetRotation(), Free), FMath::Lerp(Placed.GetLocation(), InClip.GetLocation(), static_cast<double>(Free)));
	// Where it is on the neck, should a stagger cut this swing off (WeaponDrawSubsystem, "Knocked back in the middle of a swing").
	Pawn.bAloneInNeck = Mesh->GetBoneIndex(TEXT("neck_01")) != INDEX_NONE;
	if (Pawn.bAloneInNeck)
	{
		FTransform Neck = Mesh->GetSocketTransform(TEXT("neck_01"), RTS_World);
		Neck.SetScale3D(FVector::OneVector);
		Pawn.AloneInNeck = Alone.GetRelativeTransform(Neck);
		Pawn.AloneInNeck.SetScale3D(FVector::OneVector);
	}
	Pawn.ParryGrip = Alone.TransformPosition(Pawn.PinMain);
	Pawn.ParryTip = Alone.TransformPosition(Pawn.PinTip);
	if (!ParryHandsOn(*Mesh, *Anim, Hold, HoldDraw::PointsOf(Hold, HasShieldOnArm(View)), Size, Alone, !HasShieldOnArm(View), Pawn.ParryHands))
	{
		Pawn.Parry.reset();
		return Hands;
	}
	Pawn.ParryFrame = GFrameCounter;

	const double Dt = static_cast<double>(FrameDelta) * FMath::Max(0, Bridge->GetSpeed());
	const double Late = 1.0 - FMath::Clamp(static_cast<double>(Bridge->GetBlendAlpha()), 0.0, 1.0);  // the picture is this much of a step behind
	double StepsTo = View.parryIn >= 0 ? View.parryIn + Late : -1.0;
	double StepsSince = View.parrySince >= 0 ? View.parrySince - Late : -1.0;
	if (StepsSince < 0.0 && View.parrySince >= 0)
	{
		StepsTo = Late;  // it met in the step still being drawn
	}
	colony::ParryMove Move;
	colony::ParryMove GuardMove;
	bool bGuards = false;
	double Weight = 0.0;
	if (View.parryFoe != colony::kNoEntity)
	{
		Pawn.ParryFoe = View.parryFoe;
	}
	if ((StepsTo >= 0.0 || StepsSince >= 0.0 || Pawn.Parry.active()) && ParryPoints(Actor, Pawn, Hold, Mesh, Pawn.ParryIn))
	{
		const colony::ParryArmOut& Out = Pawn.Parry.step(Pawn.ParryIn, Dt, StepsTo, StepsSince, Sim->melee().parryRules().returnSteps);
		Weight = Out.weight;
		Move = Out.weapon;
		bGuards = Out.guards;
		GuardMove = Out.guard;
		if (Weight > 0.0)
		{
			ParriedBy.Add(entt::to_integral(Pawn.ParryFoe), {entt::to_integral(View.id), GFrameCounter});
			// The chest goes into it: from the front towards the blow, and a little forward.
			const FVector Up = Actor.GetActorUpVector();
			const FVector Ahead = ParryFrom(Pawn.ParryIn.forward);
			const FVector Side = ParryFrom(Pawn.ParryIn.side);
			Actor.SetParryLean(FQuat(FVector::CrossProduct(Ahead, Side).GetSafeNormal(), FMath::DegreesToRadians(Out.twist)) *
				FQuat(FVector::CrossProduct(Up, Ahead).GetSafeNormal(), FMath::DegreesToRadians(Out.bow)));
			if (Weight > 0.95)
			{
				++ParryFramesDrawn;
			}
		}
	}
	else if (const FParried* By = ParriedBy.Find(entt::to_integral(View.id)); By && By->Frame + 1 >= GFrameCounter)
	{
		// The one whose blow is met: its arm gives, so that its weapon stops on the other one.
		FPawnWeapons* Other = Weapons.Find(By->Pawn);
		if (Other && Other->Parry.active())
		{
			Weight = Other->Parry.out().foeWeight;
			Move = Other->Parry.out().foe;
		}
	}
	if (Weight <= 0.0)
	{
		Pawn.ParryIn = colony::ParryArmIn();
		return Hands;
	}
	// The rule gives the way there too, round the shoulder: a straight blend from the clip's hand would lead through it. So the
	// solver holds the hands to that way, and only its first and last moments are blended.
	const float W = static_cast<float>(Weight);
	const FTransform Drawn = ParryMoved(Alone, Move);
	const float Held = FMath::Clamp(5.0f * W, 0.0f, 1.0f);
	const HoldDraw::FPoints Points = HoldDraw::PointsOf(Hold, HasShieldOnArm(View));
	HoldDraw::FPinned Pinned;
	if (!HoldDraw::PinHands(Mesh, Hold, Points, Size, Drawn, Pinned))
	{
		return Hands;
	}
	HoldDraw::ApplyPinned(Mesh, Hold, Pinned, static_cast<uint8>(EMakeHumanGoalSpace::Component), NAME_None, FMath::Lerp(1.0f, Held, Free),
		Points.bOff ? 1.0f : 0.0f, Shape);
	if (bGuards)
	{
		FTransform Free0;
		FVector FreeFingers, FreePalm;
		if (UMakeHumanAnimInstance* Arms = Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance()); Arms && Arms->GetAnimatedHand(!bRight, Free0, FreeFingers, FreePalm))
		{
			FMakeHumanHandGoal Guard;
			Guard.Alpha = Held;
			Guard.Target = ParryMoved(Free0, GuardMove).GetRelativeTransform(Mesh->GetComponentTransform());
			Guard.Target.SetScale3D(FVector::OneVector);
			Guard.bRotation = true;
			Guard.bCurl = true;
			Arms->SetHandGoal(!bRight, Guard);
		}
	}
	return Drawn;
}

bool UWeaponDrawSubsystem::ParryPoints(const ASimPawnActor& Actor, const FPawnWeapons& Pawn, const colony::WeaponHold& Hold,
	const USkeletalMeshComponent* Mesh, colony::ParryArmIn& Out) const
{
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	const ASimPawnActor* Foe = Pawns && Pawn.ParryFoe != colony::kNoEntity ? Pawns->FindPawn(Pawn.ParryFoe) : nullptr;
	if (!Foe)
	{
		return Out.upper > 0.0;  // gone meanwhile: the arms go back from where it was
	}
	const auto Joint = [Mesh](const TCHAR* Bone) { return Mesh->GetSocketLocation(Bone); };
	const FVector Along = Pawn.ParryTip - Pawn.ParryGrip;
	const double Length = Along.Size();
	if (Length < 5.0)
	{
		return false;
	}
	Out.grip = ParryTo(Pawn.ParryGrip);
	Out.way = ParryTo(Along / Length);
	Out.above = Length;
	Out.below = Hold.hands == 2 ? 0.25 * Length : 10.0;
	Out.radius = ParryBladeCm;
	static_cast<colony::ParryHands&>(Out) = Pawn.ParryHands;
	Out.waist = ParryTo(Joint(TEXT("spine_01")));
	Out.chest = ParryTo(Joint(TEXT("spine_03")));
	Out.head = ParryTo(Joint(TEXT("head")));
	Out.up = ParryTo(Actor.GetActorUpVector());
	FVector Ahead = (Foe->GetActorLocation() - Actor.GetActorLocation()).GetSafeNormal2D();
	if (Ahead.IsNearlyZero())
	{
		Ahead = Actor.GetActorForwardVector().GetSafeNormal2D();
	}
	Out.forward = ParryTo(Ahead);
	Out.side = ParryTo(FVector::CrossProduct(FVector::UpVector, Ahead));  // (Unreal's right)

	// What comes: the weapon in its hands where its own clip has it, else the nearer fist, else its head.
	Out.foeHands = colony::ParryHands();
	const FPawnWeapons* Theirs = Weapons.Find(entt::to_integral(Pawn.ParryFoe));
	const USkeletalMeshComponent* FoeMesh = HoldDraw::VisibleMesh(*Foe);
	const FVector Chest = Joint(TEXT("spine_03"));
	if (Theirs && Theirs->ParryFrame + 2 >= GFrameCounter && FVector::Dist(Theirs->ParryGrip, Theirs->ParryTip) > 5.0)
	{
		Out.foeFrom = ParryTo(Theirs->ParryGrip);
		Out.foeTo = ParryTo(Theirs->ParryTip);
		Out.foeRadius = ParryBladeCm;
		Out.foeShoulder = Theirs->ParryHands.shoulder[Theirs->ParryHands.right ? 1 : 0];
		if (FoeMesh && FoeMesh->GetBoneIndex(TEXT("spine_01")) != INDEX_NONE && FoeMesh->GetBoneIndex(TEXT("spine_03")) != INDEX_NONE && FoeMesh->GetBoneIndex(TEXT("head")) != INDEX_NONE)
		{
			Out.foeHands = Theirs->ParryHands;
			Out.foeWaist = ParryTo(FoeMesh->GetSocketLocation(TEXT("spine_01")));
			Out.foeChest = ParryTo(FoeMesh->GetSocketLocation(TEXT("spine_03")));
			Out.foeHead = ParryTo(FoeMesh->GetSocketLocation(TEXT("head")));
		}
		return true;
	}
	Out.foeRadius = ParryLimbCm;
	const FVector Middle = Foe->GetActorLocation() + FVector(0.0, 0.0, Chest.Z - Actor.GetActorLocation().Z);
	FVector From = Middle;
	FVector To = FMath::Lerp(Chest, Middle, 0.35);
	double Nearest = 1.0e9;
	for (const auto& Limb : {TPair<const TCHAR*, const TCHAR*>(TEXT("lowerarm_r"), TEXT("hand_r")), TPair<const TCHAR*, const TCHAR*>(TEXT("lowerarm_l"), TEXT("hand_l")),
							 TPair<const TCHAR*, const TCHAR*>(TEXT("neck_01"), TEXT("head"))})
	{
		if (!FoeMesh || FoeMesh->GetBoneIndex(Limb.Key) == INDEX_NONE || FoeMesh->GetBoneIndex(Limb.Value) == INDEX_NONE)
		{
			continue;
		}
		const FVector End = FoeMesh->GetSocketLocation(Limb.Value);
		if (const double Dist = FVector::Dist(End, Chest); Dist < Nearest)
		{
			Nearest = Dist;
			From = FoeMesh->GetSocketLocation(Limb.Key);
			To = End;
		}
	}
	Out.foeFrom = ParryTo(From);
	Out.foeTo = ParryTo(To);
	Out.foeShoulder = ParryTo(Middle);
	return true;
}

// The clash: sparks where the two weapons are drawn against one another, both bodies feel it. The sound is the sim's cue.
void UWeaponDrawSubsystem::OnMeleeParried(const colony::Event& Event)
{
	++MeleeParries;
	const USimSubsystem* Bridge = BridgeSource.Get();
	UFightSubsystem* Fight = GetWorld()->GetSubsystem<UFightSubsystem>();
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	if (!Bridge || !Fight || !DrawOn())
	{
		return;
	}
	FVector At = Bridge->GetWorldOrigin() + FVector(Event.x, Event.y, Event.z) * 100.0;
	if (const FPawnWeapons* Mine = Weapons.Find(entt::to_integral(Event.thing)); Mine && Mine->Parry.active())
	{
		At = ParryFrom(Mine->Parry.out().touch);
	}
	const ASimPawnActor* Attacker = Pawns ? Pawns->FindPawn(Event.target) : nullptr;
	const FVector Direction = Attacker ? (At - Attacker->GetActorLocation()).GetSafeNormal2D() : FVector::ForwardVector;
	Fight->SpawnMeleeImpact(colony::ProjectileHitKind::Armor, Event.target, Event.thing, At, Direction, -1, 0.0f, Event.stopped);
}

bool UWeaponDrawSubsystem::ParryPress()
{
	USimSubsystem* Bridge = nullptr;
	const colony::ThingView* Me = ControlledView(Bridge);
	const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
	if (!Me || !Sim || !Sim->combat().parryAllowed() || !Sim->melee().parryRules().enabled || !Me->weapon.valid() || IsGun(Me->weapon) ||
		Bridge->GetGameSeconds() <= LastOrderStep || Me->switchSlot < colony::kWeaponSlotCount || Me->downed)
	{
		return false;
	}
	Bridge->Submit(colony::MeleeCommand{Me->id, colony::kNoEntity, colony::MeleeMode::Parry});
	LastOrderStep = Bridge->GetGameSeconds();
	++ParryOrders;
	return true;
}
