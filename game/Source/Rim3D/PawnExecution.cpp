// The two bodies of an execution (docs/design/executions.md): what the killer's hands have hold of, and what the no-clipping
// rule is told about the two and the weapon between them. A part of ASimPawnActor.
#include "PawnActor.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"

#include "ColonySim/Executions.h"
#include "ColonySim/Snapshot.h"

#include "BodyTubes.h"
#include "ExecutionSubsystem.h"
#include "MakeHumanAnimInstance.h"
#include "SimSubsystem.h"
#include "UnclipNode.h"

namespace
{
	/** The two are drawn into and off one another quicker than people who chat (m/s; the previews use the same). */
	constexpr double PawnExecutionClearSpeed = 4.0;
	constexpr float PawnExecutionHandRate = 10.0f;  // a hand lets go or takes hold over a tenth of a second
}

bool ASimPawnActor::GetTubesWithoutArms(std::vector<colony::unclip::Tube>& Out) const
{
	const USkeletalMesh* Asset = MakeHumanMesh ? MakeHumanMesh->GetSkeletalMeshAsset() : nullptr;
	const BodyTubes::FBody* Mine = Asset ? BodyTubes::Of(*Asset, GetShapeSliders()) : nullptr;
	if (!Mine || !Mine->bPerson)
	{
		return false;
	}
	std::vector<colony::unclip::Tube> All;
	BodyTubes::PlaceDrawn(*MakeHumanMesh, *Mine, All);
	Out.clear();
	for (size_t I = 0; I < All.size(); ++I)
	{
		const int Limb = Mine->Rig.limbOf(static_cast<int>(I));
		if (Limb != 0 && Limb != 1)  // (arms 0 and 1: the fists are on it)
		{
			Out.push_back(All[I]);
		}
	}
	return !Out.empty();
}

bool ASimPawnActor::UpdateExecutionHands(const USimSubsystem& Bridge, const colony::ThingView& Now, float GameDelta)
{
	UMakeHumanAnimInstance* Anim = MakeHumanMesh ? Cast<UMakeHumanAnimInstance>(MakeHumanMesh->GetAnimInstance()) : nullptr;
	const bool bAtIt = Now.executing != colony::kNoEntity && UExecutionSubsystem::IsPlaying(Now) && !bRagdoll;
	if (!Anim || !Body || (!bAtIt && !bExecutionHands))
	{
		return false;
	}
	const UExecutionSubsystem* Executions = UExecutionSubsystem::Get(GetWorld());
	bExecutionHands = false;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		// The wrist's place on the victim as it is drawn (its hair, its shoulder, the wrist it is dragged by); the hand's own turn and
		// the elbow stay as the motion has them, from the hidden body that plays it.
		FVector Wrist = ExecutionWrist[Side];
		const float Want = bAtIt && Executions ? Executions->GetHand(*this, Now, Side, Wrist) : 0.0f;
		const float Rate = PawnExecutionHandRate * GameDelta;
		ExecutionHand[Side] = FMath::Clamp(FMath::Clamp(Want, ExecutionHand[Side] - Rate, ExecutionHand[Side] + Rate), 0.0f, 1.0f);
		if (Want > 0.0f)
		{
			ExecutionWrist[Side] = Wrist;
		}
		const TCHAR* S = Side == 1 ? TEXT("r") : TEXT("l");
		const auto At = [this, S](const TCHAR* Bone) { return Body->GetBoneLocation(FName(*FString::Printf(TEXT("%s_%s"), Bone, S))); };
		const FVector Hand = At(TEXT("hand"));
		const FVector Across = (At(TEXT("index_01")) - At(TEXT("pinky_01"))).GetSafeNormal();
		const FVector Fingers = (At(TEXT("middle_01")) - Hand).GetSafeNormal();
		FVector Palm = FVector::CrossProduct((Fingers - Across * FVector::DotProduct(Fingers, Across)).GetSafeNormal(), Across) * (Side == 1 ? 1.0 : -1.0);
		Palm = (Palm - Fingers * FVector::DotProduct(Palm, Fingers)).GetSafeNormal();
		const FVector Elbow = (At(TEXT("lowerarm")) - 0.5 * (At(TEXT("upperarm")) + Hand)).GetSafeNormal();
		if (Body->GetBoneIndex(FName(*FString::Printf(TEXT("hand_%s"), S))) == INDEX_NONE || ExecutionHand[Side] <= 0.0f)
		{
			Anim->SetPairHand(Side == 1, 0.0f);
			continue;
		}
		Anim->SetPairHand(Side == 1, FMath::SmoothStep(0.0f, 1.0f, ExecutionHand[Side]), ExecutionWrist[Side], Fingers, Palm, Elbow);
		bExecutionHands = true;
	}
	Anim->SetHeadTip(0.0f, 0.0f);
	return bAtIt;
}

void ASimPawnActor::AddExecutionInput(const colony::ThingView& Now, FUnclipInput& Input, bool bKiller) const
{
	const UExecutionSubsystem* Executions = UExecutionSubsystem::Get(GetWorld());
	if (!Executions)
	{
		return;
	}
	Input.Speed = PawnExecutionClearSpeed;
	Input.bMayShift = bKiller;
	if (!Input.Others.empty() && Now.executionDone)
	{
		Input.Others.front().Share = bKiller ? 1.0 : 0.0;  // the dead give no way
	}
	FUnclipInput::FOther Weapon;
	Executions->GetWeaponTubes(bKiller ? Now.id : Now.executedBy, bKiller, Weapon.Tubes);
	if (!Weapon.Tubes.empty())
	{
		Weapon.Trunk.assign(Weapon.Tubes.size(), 0);
		Weapon.Share = 1.0;
		Input.Others.push_back(MoveTemp(Weapon));
	}
	if (bKiller)
	{
		// The fist on the weapon and the hand that holds on stay where they are: only the joints between give way.
		Input.Fixed |= Now.weapon.valid() ? 2u : 0u;
		Input.Fixed |= (ExecutionHand[0] > 0.5f ? 1u : 0u) | (ExecutionHand[1] > 0.5f ? 2u : 0u);
	}
}
