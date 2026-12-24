// The weapon through an execution (docs/design/executions.md): along the path of the move, to the throat, the back or the skull as
// they are drawn at that moment (colony::execfit), with the fists on it. A part of UWeaponDrawSubsystem.
#include "WeaponDrawSubsystem.h"

#include "Components/SkeletalMeshComponent.h"

#include "ExecutionSubsystem.h"
#include "HoldDraw.h"
#include "PawnActor.h"
#include "SimSubsystem.h"

#include "ColonySim/ExecutionFit.h"
#include "ColonySim/Snapshot.h"

bool UWeaponDrawSubsystem::ExecutionPose(const ASimPawnActor& Actor, const colony::ThingView& View, const HoldDraw::FPoints& Points, float Size,
	FTransform& OutDrawn, FTransform& OutPinned, float& OutWeight)
{
	UExecutionSubsystem* Executions = UExecutionSubsystem::Get(GetWorld());
	const USkeletalMeshComponent* Body = Actor.GetBody();
	ExecutionTwo = 0.0f;
	if (!Executions || !Body || !UExecutionSubsystem::IsPlaying(View))
	{
		return false;
	}
	const bool bGun = IsGun(View.weapon);
	// From the grip to the far end, and what there is behind it (a spear's shaft; a gun's stock).
	const float Reach = FMath::Max(5.0f, static_cast<float>(Points.Tip.X - Points.Main.X) * Size);
	const float Behind = FMath::Max(0.0f, static_cast<float>(Points.Main.X - Points.Tail.X) * Size);
	colony::execfit::Weapon Weapon;
	float Slid = 0.0f;
	if (!Executions->GetWeapon(Actor, View, Reach, Behind, Weapon, Slid, OutWeight))
	{
		return false;
	}
	const FVector Way = FVector(Weapon.way.x, Weapon.way.y, Weapon.way.z).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	// A blade's edge looks the way the knuckles do, as the motion has the fist; a gun's sights are up.
	const FVector Knuckles = Body->GetBoneLocation(TEXT("middle_01_r")) - Body->GetBoneLocation(TEXT("hand_r"));
	const FVector Edge = bGun ? FVector::UpVector + Actor.GetActorForwardVector() * 0.2 : Knuckles.GetSafeNormal(UE_SMALL_NUMBER, Actor.GetActorForwardVector());
	const FQuat Turned = FRotationMatrix::MakeFromXZ(Way, Edge).ToQuat();
	OutDrawn = FTransform(Turned, FVector(Weapon.grip.x, Weapon.grip.y, Weapon.grip.z) - Turned.RotateVector(Points.Main * Size));
	OutPinned = OutDrawn;
	OutDrawn.AddToTranslation(Way * Slid);  // a long shaft is held further back than its usual grip
	ExecutionTwo = static_cast<float>(FMath::Clamp(Weapon.two, 0.0, 1.0));
	FinisherTip = OutDrawn.TransformPosition(Points.Tip * Size);
	FinisherGoal = FinisherTip;
	return true;
}
