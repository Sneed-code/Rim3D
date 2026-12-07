// Artificial limbs drawn on a pawn (docs/design/artificial-limbs.md): ASimPawnActor::ApplyLimbs.
#include "PawnActor.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"

#include "MakeHumanAnimInstance.h"
#include "MakeHumanArt.h"
#include "PawnSubsystem.h"

#include "ColonySim/Health.h"
#include "ColonySim/Snapshot.h"

namespace
{
	/** The garment a tier draws in a slot: Limb_<Def>_<L|R> (tools/makehuman/mh_limbs.py names), empty for none. */
	FString PawnLimbGarment(uint8 Tier, int32 Slot)
	{
		const bool bArm = Slot == colony::kLimbLeftArm || Slot == colony::kLimbRightArm;
		const TCHAR* Side = (Slot == colony::kLimbLeftArm || Slot == colony::kLimbLeftLeg) ? TEXT("L") : TEXT("R");
		const TCHAR* Def = nullptr;
		switch (static_cast<colony::LimbTier>(Tier))
		{
			case colony::LimbTier::Wooden: Def = bArm ? TEXT("WoodenArm") : TEXT("PegLeg"); break;
			case colony::LimbTier::Prosthetic: Def = bArm ? TEXT("ProstheticArm") : TEXT("ProstheticLeg"); break;
			case colony::LimbTier::Mechanical: Def = bArm ? TEXT("MechanicalArm") : TEXT("MechanicalLeg"); break;
			case colony::LimbTier::Bionic: Def = bArm ? TEXT("BionicArm") : TEXT("BionicLeg"); break;
			case colony::LimbTier::Archotech: Def = bArm ? TEXT("ArchotechArm") : TEXT("ArchotechLeg"); break;
			default: return FString();
		}
		return FString::Printf(TEXT("Limb_%s_%s"), Def, Side);
	}

	/** A wooden, prosthetic or mechanical limb replaces the natural one, whose skin is hidden under it; a bionic or
	 *  archotech limb looks like the natural one with plates and wires over it, so the skin stays. */
	bool PawnLimbHidesSkin(uint8 Tier)
	{
		const colony::LimbTier T = static_cast<colony::LimbTier>(Tier);
		return T == colony::LimbTier::Wooden || T == colony::LimbTier::Prosthetic || T == colony::LimbTier::Mechanical;
	}
}

void ASimPawnActor::ApplyLimbs(const colony::ThingView& Now)
{
	uint32 Key = 0;
	for (int32 Slot = 0; Slot < colony::kLimbSlots; ++Slot)
	{
		Key |= static_cast<uint32>(Now.limbTiers[Slot] & 7u) << (Slot * 3);
	}
	Key |= static_cast<uint32>(Now.limbsBroken) << 16;
	if (!MakeHumanMesh || Now.dead)
	{
		return;  // (a dead body keeps what it had: the sim takes the limbs off when it is stripped or torn)
	}
	// A broken arm hangs (it snapped at the top); a broken leg drags (LimpLeft/LimpRight in UpdateHurt). Every frame: the
	// body's animation can be made again (a new look).
	if (UMakeHumanAnimInstance* Anim = Cast<UMakeHumanAnimInstance>(MakeHumanMesh->GetAnimInstance()))
	{
		Anim->SetArmLimp(false, (Now.limbsBroken & (1u << colony::kLimbLeftArm)) != 0 ? 1.0f : 0.0f);
		Anim->SetArmLimp(true, (Now.limbsBroken & (1u << colony::kLimbRightArm)) != 0 ? 1.0f : 0.0f);
	}
	BrokenLegs = static_cast<uint8>(((Now.limbsBroken >> colony::kLimbLeftLeg) & 1u) | (((Now.limbsBroken >> colony::kLimbRightLeg) & 1u) << 1));
	// Limbs made for a body mesh that has since been made again follow nothing: made again too.
	for (int32 Slot = 0; Slot < LimbMeshes.Num(); ++Slot)
	{
		if (LimbMeshes[Slot] && LimbMeshes[Slot]->LeaderPoseComponent.Get() != MakeHumanMesh)
		{
			LimbMeshes[Slot]->DestroyComponent();
			LimbMeshes[Slot] = nullptr;
			LimbGarments[Slot].Reset();
			LimbKey = ~0u;
		}
	}
	if (Key == LimbKey)
	{
		return;
	}
	LimbKey = Key;
	USimPawnSubsystem* Pawns = GetWorld() ? GetWorld()->GetSubsystem<USimPawnSubsystem>() : nullptr;
	const FString Base = Looks.MakeHuman;
	LimbMeshes.SetNum(colony::kLimbSlots);
	LimbGarments.SetNum(colony::kLimbSlots);
	uint32 Cover = 0;
	for (int32 Slot = 0; Slot < colony::kLimbSlots; ++Slot)
	{
		const uint8 Tier = Now.limbTiers[Slot];
		const FString Wanted = PawnLimbGarment(Tier, Slot);
		if (Wanted != LimbGarments[Slot])
		{
			if (LimbMeshes[Slot])
			{
				LimbMeshes[Slot]->DestroyComponent();
				LimbMeshes[Slot] = nullptr;
			}
			LimbGarments[Slot] = Wanted;
			USkeletalMesh* Mesh = (!Wanted.IsEmpty() && Pawns && !Base.IsEmpty()) ? Pawns->GetGarmentMesh(Base, Wanted) : nullptr;
			if (Mesh)
			{
				USkeletalMeshComponent* Component = NewObject<USkeletalMeshComponent>(this);
				Component->SetSkeletalMeshAsset(Mesh);
				Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Component->SetCanEverAffectNavigation(false);
				Component->bReceivesDecals = false;  // no blood on it (BloodSubsystem skips artificial hits too)
				Component->SetupAttachment(MakeHumanMesh);
				Component->RegisterComponent();
				Component->SetLeaderPoseComponent(MakeHumanMesh);
				LimbMeshes[Slot] = Component;
			}
			else if (!Wanted.IsEmpty())
			{
				UE_LOG(LogTemp, Warning, TEXT("Limbs: %s on %s has no mesh %s (the makehuman-garments art step not run yet?)"), *GetName(), *Base, *Wanted);
			}
			UE_LOG(LogTemp, Display, TEXT("Limbs: %s slot %d now '%s'"), *GetName(), Slot, *Wanted);
		}
		// The natural skin goes only when there is something drawn in its place.
		if (PawnLimbHidesSkin(Tier) && LimbMeshes[Slot])
		{
			Cover |= 1u << (MakeHumanLimbCoverBit + Slot);
		}
	}
	if (Cover != LimbCoverBits)
	{
		LimbCoverBits = Cover;
		SetMakeHumanCoverBits(BodyCoverBits);
	}
	GarmentMorphHash = 0;  // the new limbs take the body's build
	SyncGarmentMorphs();
}
