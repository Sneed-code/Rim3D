// Carrying somebody in both arms across the chest (docs/design/flight.md "In its arms"): how whoever has wings carries, since
// the back is not free, and whoever rescues a friend with no enemy near. One rule for the air and for the ground, for small to huge bodies: colony::armsHold.
#include "BodyCarrySubsystem.h"

#include "Animation/PoseSnapshot.h"
#include "AnimationRuntime.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/SkeletalMesh.h"
#include "PhysicsEngine/PhysicsConstraintComponent.h"

#include "HoldDraw.h"
#include "MakeHumanAnimInstance.h"
#include "PawnActor.h"
#include "SimSubsystem.h"

#include "ColonySim/ArmsHold.h"
#include "ColonySim/Snapshot.h"

#include <array>

namespace
{
	const FName CarryArmsChest(TEXT("spine_03"));
	/** A carry with no timing of its own is taken up in this long (s), and how fast the shown share goes after the sim's. */
	constexpr float CarryArmsLiftSeconds = 0.9f;
	constexpr float CarryArmsFollowRate = 14.0f;
	/** Metres the carrier may go between two frames; more is no walk but a jump, and swings nobody's arms. */
	constexpr float CarryArmsFarthest = 1.5f;
	/** How far up (0 to 1) somebody hangs on the carrier's chest. */
	constexpr float CarryArmsHangs = 0.999f;
	/** Metres a bed's mattress is over the floor. */
	constexpr float CarryArmsBedUp = 0.5f;

	/** The pose's frame (x to the body's left, y behind it, z up, metres) to a mesh's component space (cm, facing +y), and back. */
	FQuat CarryArmsTurn(const colony::PoseTurn& T)
	{
		return FQuat(-T.x, T.y, -T.z, T.w).GetNormalized();
	}

	colony::PoseTurn CarryArmsPoseTurn(const FQuat& Q)
	{
		return colony::PoseTurn{static_cast<float>(-Q.X), static_cast<float>(Q.Y), static_cast<float>(-Q.Z), static_cast<float>(Q.W)};
	}

	FVector CarryArmsWay(const colony::PoseVec& V)
	{
		return FVector(V.x, -V.y, V.z);
	}

	colony::PoseVec CarryArmsPoseVec(const FVector& V)
	{
		return colony::PoseVec{static_cast<float>(V.X), static_cast<float>(-V.Y), static_cast<float>(V.Z)};
	}
}

const colony::HoldFrom* UBodyCarrySubsystem::FindArms(uint32 CarriedId, float& OutHeld) const
{
	const FCarry* Carry = Carries.Find(CarriedId);
	if (!Carry || !Carry->bArms || !Carry->LayFrame.on)
	{
		return nullptr;
	}
	OutHeld = Carry->Held;
	return &Carry->LayFrame;
}

void UBodyCarrySubsystem::LetGoHands(FCarry& Carry)
{
	const ASimPawnActor* Carrier = Carry.Carrier.Get();
	USkeletalMeshComponent* Mesh = Carrier ? HoldDraw::VisibleMesh(*Carrier) : nullptr;
	if (UMakeHumanAnimInstance* Anim = Mesh ? Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance()) : nullptr)
	{
		Anim->SetPairHand(false, 0.0f);
		Anim->SetPairHand(true, 0.0f);
	}
}

void UBodyCarrySubsystem::HoldInArms(FCarry& Carry, const colony::ThingView& CarrierView, float DeltaTime, float RealDelta)
{
	ASimPawnActor* Carrier = Carry.Carrier.Get();
	ASimPawnActor* Carried = Carry.Carried.Get();
	USkeletalMeshComponent* Limp = Carried ? Carried->GetBody() : nullptr;
	USkeletalMeshComponent* Mesh = Carrier ? HoldDraw::VisibleMesh(*Carrier) : nullptr;
	const USkeletalMesh* LimpAsset = Limp ? Limp->GetSkeletalMeshAsset() : nullptr;
	const USkeletalMesh* MeshAsset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
	const USimSubsystem* Bridge = BridgeSource.Get();
	if (!LimpAsset || !MeshAsset || !Bridge)
	{
		return;
	}
	const FReferenceSkeleton& MeshRef = MeshAsset->GetRefSkeleton();
	const FReferenceSkeleton& LimpRef = LimpAsset->GetRefSkeleton();
	const int32 ChestBone = MeshRef.FindBoneIndex(CarryArmsChest);
	const int32 PelvisBone = LimpRef.FindBoneIndex(TEXT("pelvis"));
	if (ChestBone == INDEX_NONE || PelvisBone == INDEX_NONE)
	{
		return;
	}
	const FTransform PelvisRest = FAnimationRuntime::GetComponentSpaceTransformRefPose(LimpRef, PelvisBone);

	// ---- From the ground: exactly where and how it lies, off its physics from the first touch ----
	if (!Carry.bGlued)
	{
		FPoseSnapshot Lies;
		Limp->SnapshotPose(Lies);
		if (!Lies.bIsValid || Lies.LocalTransforms.Num() != LimpRef.GetNum())
		{
			return;
		}
		Carry.HipsFrom = Limp->GetSocketTransform(TEXT("pelvis"));
		if (UPhysicsConstraintComponent* Joint = Carry.Joint.Get())
		{
			Joint->BreakConstraint();
			Joint->DestroyComponent();
			Carry.Joint = nullptr;
		}
		if (!Carried->GlueRagdoll(Mesh, NAME_None))
		{
			return;
		}
		Carry.PoseFrom = MoveTemp(Lies.LocalTransforms);
		Carry.SeatMesh = Mesh;
		Carry.SeatBone = CarryArmsChest;
		Carry.Held = 0.0f;
		Carry.ArmsClock = 0.0f;
		Carry.LayFrame = colony::HoldFrom();
		Carry.Limbs.start();
		Carry.bGlued = true;
		Carry.Stats = FGlueStats();
		Carry.Stats.bGlued = true;
	}
	Carry.ArmsClock += DeltaTime;

	// ---- How far up it is: the sim's share, smoothed ----
	const bool bFlown = CarrierView.flying.arms && CarrierView.flying.prey != colony::kNoEntity;
	const float Follow = FMath::Clamp(DeltaTime * CarryArmsFollowRate, 0.0f, 1.0f);
	const float ShareNow = bFlown ? FMath::Clamp(CarrierView.flying.held, 0.0f, 1.0f) : CarrierView.carryPhase == 3 ? 0.0f : 1.0f;
	Carry.bLaying = Carry.bLaying || ShareNow < Carry.ShareWas;
	Carry.ShareWas = ShareNow;
	if (bFlown)
	{
		Carry.Held = FMath::Lerp(Carry.Held, FMath::Clamp(CarrierView.flying.held, 0.0f, 1.0f), Follow);
	}
	else if (CarrierView.carryPhase == 0)
	{
		Carry.Held = FMath::Min(1.0f, Carry.Held + DeltaTime / CarryArmsLiftSeconds);
	}
	else
	{
		const float Share = FMath::Clamp(CarrierView.carryShare, 0.0f, 1.0f);
		Carry.Held = FMath::Lerp(Carry.Held, CarrierView.carryPhase == 1 ? Share : CarrierView.carryPhase == 2 ? 1.0f : 1.0f - Share, Follow);
	}

	// ---- The chest that carries, as it is drawn, in the pose's frame (its own size taken out) ----
	const colony::HoldBody Mine = Carrier->GetHoldBody();
	const colony::HoldBody Theirs = Carried->GetHoldBody();
	const FTransform MeshWorld = Mesh->GetComponentTransform();
	const float Drawn = FMath::Max(0.01f, static_cast<float>(MeshWorld.GetScale3D().X));  // world cm per component unit
	const double Unit = 100.0 * Mine.size / Drawn;                                         // component units per metre of the pose
	const FTransform ChestNow = Mesh->GetSocketTransform(CarryArmsChest, RTS_Component);
	colony::HoldChest Chest;
	Chest.turn = CarryArmsPoseTurn((ChestNow.GetRotation() * FAnimationRuntime::GetComponentSpaceTransformRefPose(MeshRef, ChestBone).GetRotation().Inverse()).GetNormalized());
	Chest.at = CarryArmsPoseVec(ChestNow.GetLocation() / Unit);
	const bool bToBed = !bFlown && CarrierView.carryPhase == 3 && CarrierView.carryToBed;
	const float Ground = (bToBed ? CarryArmsBedUp : CarrierView.flying.on ? -CarrierView.flying.lift : 0.0f) / Mine.size;
	const float Limpness = CarrierView.flying.on ? 0.7f : 1.0f;

	// ---- How it lay, seen from the carrier: from there the rule eases it flat onto its back before it lifts it ----
	const FTransform Origin(MeshWorld.GetRotation(), MeshWorld.GetLocation());
	if (!Carry.LayFrame.on)
	{
		// Every bone's turn from rest as it lay, in the world.
		TArray<FTransform> Lay;
		Lay.SetNum(LimpRef.GetNum());
		Carry.LayTurns.Init(FQuat::Identity, colony::kPoseBones);
		const FQuat LayWorld = Carry.HipsFrom.GetRotation();
		for (int32 Bone = 0; Bone < Lay.Num() && Bone < Carry.PoseFrom.Num(); ++Bone)
		{
			const int32 Parent = LimpRef.GetParentIndex(Bone);
			Lay[Bone] = Parent >= 0 ? Carry.PoseFrom[Bone] * Lay[Parent] : Carry.PoseFrom[Bone];
		}
		const FQuat ToWorld = LayWorld * Lay[PelvisBone].GetRotation().Inverse();
		for (int32 I = 0; I < colony::kPoseBones; ++I)
		{
			if (const int32 Bone = LimpRef.FindBoneIndex(FName(colony::poseBoneName(I))); Bone != INDEX_NONE)
			{
				Carry.LayTurns[I] = (ToWorld * Lay[Bone].GetRotation() * FAnimationRuntime::GetComponentSpaceTransformRefPose(LimpRef, Bone).GetRotation().Inverse()).GetNormalized();
			}
		}
		Carry.CarrierWas = Origin;
	}
	{
		std::array<colony::PoseTurn, colony::kPoseBones> Turns;
		const FQuat Seen = MeshWorld.GetRotation().Inverse();
		for (int32 I = 0; I < colony::kPoseBones; ++I)
		{
			Turns[static_cast<size_t>(I)] = CarryArmsPoseTurn((Seen * Carry.LayTurns[I]).GetNormalized());
		}
		const bool bWas = Carry.LayFrame.on;
		const bool bMirrored = Carry.LayFrame.mirrored;
		const float Nearest = Carry.LayFrame.nearest;
		Carry.LayFrame.lay(Turns, CarryArmsPoseVec(MeshWorld.InverseTransformPosition(Carry.HipsFrom.GetLocation()) / Unit), Theirs.size / FMath::Max(0.2f, Mine.size));
		if (bWas)
		{
			// Which shoulder the head goes to and how far the carrier steps back were settled as it began.
			Carry.LayFrame.mirrored = bMirrored;
			Carry.LayFrame.nearest = Nearest;
		}
		Carry.LayFrame.eased = Carry.LayFrame.eased || Carry.bLaying || Carry.Held >= 0.9995f;
	}
	colony::ArmsHold Hold;
	colony::armsHold(Chest, Mine, Theirs, Carry.Held, Ground, Carry.ArmsClock, Limpness, &Carry.LayFrame, Hold);

	// ---- Its head, arms and shins hang loose and swing after whatever the carrier does ----
	const colony::PoseVec Went = CarryArmsPoseVec(Carry.CarrierWas.InverseTransformPosition(Origin.GetLocation()) / (100.0 * Mine.size));
	const float Turned = -FMath::DegreesToRadians(static_cast<float>(FRotator::NormalizeAxis((Origin.GetRotation() * Carry.CarrierWas.GetRotation().Inverse()).Rotator().Yaw)));
	Carry.CarrierWas = Origin;
	if (FMath::Square(Went.x) + FMath::Square(Went.y) + FMath::Square(Went.z) > FMath::Square(CarryArmsFarthest))
	{
		Carry.Limbs.start();
	}
	Carry.Limbs.step(Went, Turned, Ground, Limpness, DeltaTime, Hold);

	// ---- The carried body: its hips there, every bone turned as the rule has it ----
	const auto PoseWorld = [&MeshWorld, Unit](const colony::PoseVec& V) { return MeshWorld.TransformPosition(CarryArmsWay(V) * Unit); };
	const FQuat HipsTurn = CarryArmsTurn(Hold.bone[0]);
	FTransform Hips((MeshWorld.GetRotation() * HipsTurn * PelvisRest.GetRotation()).GetNormalized(), PoseWorld(Hold.hips), Limp->GetComponentScale());
	if (bToBed)
	{
		// Over onto the bed it is meant for as it goes down.
		const FVector Bed = Bridge->SimToWorld(CarrierView.carryToX, CarrierView.carryToY, CarrierView.level);
		const FVector Off = Bed - Hips.GetLocation();
		Hips.AddToTranslation(FVector(Off.X, Off.Y, 0.0) * FMath::SmoothStep(0.0f, 1.0f, 1.0f - Carry.Held));
	}
	const int32 Bones = LimpRef.GetNum();
	TArray<int32> RuleBone;
	RuleBone.Init(INDEX_NONE, Bones);
	for (int32 I = 0; I < colony::kPoseBones; ++I)
	{
		if (const int32 Bone = LimpRef.FindBoneIndex(FName(colony::poseBoneName(I))); Bone != INDEX_NONE)
		{
			RuleBone[Bone] = I;
		}
	}
	TArray<FTransform> Local = LimpRef.GetRefBonePose();
	TArray<FTransform> Whole;
	Whole.SetNum(Bones);
	const FQuat HipsBack = HipsTurn.Inverse();
	for (int32 Bone = 0; Bone < Bones; ++Bone)
	{
		const int32 Parent = LimpRef.GetParentIndex(Bone);
		const FQuat Above = Parent >= 0 ? Whole[Parent].GetRotation() : FQuat::Identity;
		if (RuleBone[Bone] != INDEX_NONE)
		{
			const FQuat Rest = FAnimationRuntime::GetComponentSpaceTransformRefPose(LimpRef, Bone).GetRotation();
			const FQuat Now = HipsBack * CarryArmsTurn(Hold.bone[static_cast<size_t>(RuleBone[Bone])]) * Rest;
			Local[Bone].SetRotation((Above.Inverse() * Now).GetNormalized());
		}
		else if (const FString Name = LimpRef.GetBoneName(Bone).ToString(); Carry.PoseFrom.IsValidIndex(Bone) &&
				 (Name.StartsWith(TEXT("thumb")) || Name.StartsWith(TEXT("index")) || Name.StartsWith(TEXT("middle")) || Name.StartsWith(TEXT("ring")) || Name.StartsWith(TEXT("pinky"))))
		{
			Local[Bone].SetRotation(Carry.PoseFrom[Bone].GetRotation());  // the fingers stay as limp as they were
		}
		Whole[Bone] = Parent >= 0 ? Local[Bone] * Whole[Parent] : Local[Bone];
	}
	// What the rule doesn't turn (twists, soft parts) goes from how it fell to rest while the hands come down to it.
	if (Carry.Held < colony::kHoldTouch && !Carry.LayFrame.eased)
	{
		const float E = FMath::SmoothStep(0.0f, colony::kHoldTouch, Carry.Held);
		for (int32 Bone = 1; Bone < Bones && Bone < Carry.PoseFrom.Num(); ++Bone)
		{
			if (Bone != PelvisBone && RuleBone[Bone] == INDEX_NONE)
			{
				FTransform Blended;
				Blended.Blend(Carry.PoseFrom[Bone], Local[Bone], E);
				Local[Bone] = Blended;
			}
		}
	}
	const FTransform BodyWorld = PelvisRest.Inverse() * Hips;
	const FTransform SeatWorld = Mesh->GetSocketTransform(CarryArmsChest);
	Carry.Rel = BodyWorld.GetRelativeTransform(SeatWorld);
	// Up in its arms they hang on the chest and move with it. On the way up and down their place is one over the ground, by where
	// the carrier stands: hung on the chest there, they were swung along with its next bend and put back a frame later, 40 cm and
	// more after a slow frame (flight_front, PC 2027-01-01).
	const bool bHangs = Carry.Held >= CarryArmsHangs;
	if (const FName On = bHangs ? CarryArmsChest : NAME_None; Limp->GetAttachSocketName() != On)
	{
		Limp->AttachToComponent(Mesh, FAttachmentTransformRules::KeepWorldTransform, On);
	}
	Carried->SetGluedRelative(bHangs ? Carry.Rel : BodyWorld.GetRelativeTransform(MeshWorld));
	Carried->SetGluedPose(Local);
	if (USphereComponent* Anchor = Carry.Anchor.Get())
	{
		Anchor->SetWorldLocation(Hips.GetLocation(), false, nullptr, ETeleportType::TeleportPhysics);
	}
	Carry.Stats.bSettled = Carry.Held >= 0.999f;
	const FTransform ChestInSeat = Limp->GetSocketTransform(CarryArmsChest).GetRelativeTransform(SeatWorld);
	Carry.Stats.ChestInSeat = ChestInSeat.GetLocation() * Drawn;
	Carry.Stats.TurnInSeat = ChestInSeat.Rotator();

	// ---- The hands: palms flat under the back and the knees, for any two sizes ----
	if (UMakeHumanAnimInstance* Anim = Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance()); Anim && RealDelta >= 0.0f)
	{
		const float Grip = FMath::SmoothStep(0.0f, colony::kHoldTouch, Carry.Held);
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const auto Slot = static_cast<size_t>(Side);
			const FVector Wrist = PoseWorld(Hold.wrist[Slot]);
			const FVector Pole = MeshWorld.TransformVectorNoScale(CarryArmsWay(Hold.elbow[Slot]));
			const FVector Fingers = MeshWorld.TransformVectorNoScale(CarryArmsWay(Hold.fingers[Slot]));
			const FVector Palm = MeshWorld.TransformVectorNoScale(CarryArmsWay(Hold.palm[Slot]));
			Anim->SetPairHand(Side == 1, Grip, Wrist, Fingers, Palm, Pole, true);
		}
	}
}
