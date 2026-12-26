// Where a creature's drool hangs from as it is drawn (docs/design/drool.md): the places of its art table's `drool`, each on its bone.
#include "AnimalActor.h"

#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "ReferenceSkeleton.h"

#include "DroolSubsystem.h"

#include "ColonySim/Snapshot.h"

void ASimAnimalActor::FeedDrool(const colony::ThingView& Now) const
{
	UDroolSubsystem* Drools = GetWorld()->GetSubsystem<UDroolSubsystem>();
	if (!Drools || !Model.Mesh || !Drools->Wants(GetActorLocation()))
	{
		return;
	}
	const FReferenceSkeleton& Ref = Model.Mesh->GetRefSkeleton();
	const bool bPosed = Posed && RigState.IsReady();
	const bool bEased = !bPosed && Eased && Eased->IsVisible();
	const FQuat Faces = FRotator(0.0, Model.YawOffset, 0.0).Quaternion().Inverse();
	TArray<FVector> At;
	TArray<FVector> Out;
	for (const FSimDroolPlace& Place : Model.Drool)
	{
		const int32 Bone = Ref.FindBoneIndex(Place.Bone);
		if (Bone == INDEX_NONE)
		{
			return;
		}
		FQuat Rest = FQuat::Identity;
		for (int32 I = Bone; I != INDEX_NONE; I = Ref.GetParentIndex(I))
		{
			Rest = Ref.GetRefBonePose()[I].GetRotation() * Rest;
		}
		const FTransform BoneNow = bPosed ? Posed->GetBoneTransformByName(Place.Bone, EBoneSpaces::WorldSpace)
			: bEased ? Eased->GetBoneTransformByName(Place.Bone, EBoneSpaces::WorldSpace)
			: Body->GetSocketTransform(Place.Bone);
		// Ahead, right and up as the creature rests, turned as that bone has turned since.
		const FQuat Turned = (BoneNow.GetRotation() * Rest.Inverse() * Faces).GetNormalized();
		At.Add(BoneNow.GetLocation() + Turned.RotateVector(Place.FromBoneM) * (100.0 * DrawScale));
		Out.Add(Turned.RotateVector(Place.Out).GetSafeNormal());
	}
	Drools->Feed(static_cast<uint32>(Now.id), *this, Model.Drool, DrawScale, At, Out, Now.fightTarget != colony::kNoEntity ? 1.0f : Model.DroolRest);
}
