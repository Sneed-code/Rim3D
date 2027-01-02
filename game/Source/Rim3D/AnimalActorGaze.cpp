// A creature all eyes (docs/design/onlooker.md): every eye looks for itself, over whatever clip plays. One that aims looks where the
// sim says; the others dart about, more often at whoever it fights than anywhere else.
#include "AnimalActor.h"

#include "Components/PoseableMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "ReferenceSkeleton.h"

#include "SimSubsystem.h"

#include "ColonySim/Snapshot.h"

namespace
{
	constexpr float GazeNeckDeg = 58.0f;   // how far the end of a stalk turns from where its clip has it
	constexpr float GazeBallDeg = 34.0f;   // and the eye in it, on top
	constexpr float GazeGreatDeg = 24.0f;
	constexpr float GazeRoamDeg = 38.0f;

	/** Turns `From` towards `To` (both of length one), so far and no farther. */
	FQuat GazeTurnTo(const FVector& From, const FVector& To, float MostDeg)
	{
		const FQuat Whole = FQuat::FindBetweenNormals(From, To);
		const float Angle = FMath::RadiansToDegrees(static_cast<float>(Whole.GetAngle()));
		return Angle <= MostDeg ? Whole : FQuat::Slerp(FQuat::Identity, Whole, MostDeg / Angle);
	}
}

void ASimAnimalActor::AimEyes(const USimSubsystem& Bridge, const colony::ThingView& Now, float GameDelta)
{
	if (!Posed || !Model.Mesh || Model.GazeEyes.IsEmpty() || Model.bGazeHands)
	{
		return;
	}
	const FReferenceSkeleton& Ref = Model.Mesh->GetRefSkeleton();
	const FVector Front = Posed->GetRelativeTransform().InverseTransformVectorNoScale(FVector::ForwardVector);
	if (GazeAims.IsEmpty())
	{
		// Which way each looks in its own bone's space: straight ahead, as the skeleton rests.
		const TArray<FTransform>& Local = Ref.GetRefBonePose();
		TArray<FName> All = Model.GazeEyes;
		All.Add(Model.GazeGreat);
		for (const FName& Bone : All)
		{
			FGazeAim& Aim = GazeAims.AddDefaulted_GetRef();
			int32 Index = Ref.FindBoneIndex(Bone);
			if (Index == INDEX_NONE)
			{
				continue;
			}
			Aim.Ball = Bone;
			const int32 Parent = Ref.GetParentIndex(Index);
			Aim.Neck = Parent != INDEX_NONE && Bone != Model.GazeGreat ? Ref.GetBoneName(Parent) : NAME_None;
			FQuat Rest = FQuat::Identity;
			for (; Index != INDEX_NONE; Index = Ref.GetParentIndex(Index))
			{
				Rest = Local[Index].GetRotation() * Rest;
			}
			Aim.Ahead = Rest.UnrotateVector(Front);
			Aim.RoamIn = FMath::FRandRange(0.0f, 1.5f);
		}
	}
	const FTransform Place = Posed->GetComponentTransform();
	FVector Foe = FVector::ZeroVector;
	const bool bFoe = Now.fightTarget != colony::kNoEntity && Bridge.GetBlendedLocation(Now.fightTarget, Foe);
	Foe.Z += 130.0;
	for (int32 I = 0; I < GazeAims.Num(); ++I)
	{
		FGazeAim& Aim = GazeAims[I];
		if (Aim.Ball.IsNone())
		{
			continue;
		}
		const bool bGreat = Aim.Neck.IsNone();
		FTransform Ball = Posed->GetBoneTransformByName(Aim.Ball, EBoneSpaces::ComponentSpace);
		const FVector Clip = Ball.GetRotation().RotateVector(Aim.Ahead);
		Aim.RoamIn -= GameDelta;
		if (Aim.RoamIn <= 0.0f)
		{
			// It looks somewhere else, for as long as something holds it.
			Aim.RoamIn = FMath::FRandRange(0.35f, 2.6f);
			Aim.bAtFoe = bFoe && FMath::FRand() < (bGreat ? 0.9f : 0.55f);
			Aim.Roam = FQuat(FMath::VRand(), FMath::DegreesToRadians(GazeRoamDeg * FMath::Sqrt(FMath::FRand()) * (bGreat ? 0.4f : 1.0f)));
		}
		FVector Want = Aim.Roam.RotateVector(Clip);
		float Quick = 13.0f;
		if (Aim.bAtFoe && bFoe)
		{
			Want = (Place.InverseTransformPosition(Foe) - Ball.GetLocation()).GetSafeNormal(1e-4, Clip);
		}
		for (const colony::ThingView::Look& Look : Now.gazes)
		{
			if (static_cast<int32>(Look.eye) == I)
			{
				const FVector At = Bridge.GetWorldOrigin() + FVector(Look.x, Look.y, Look.z) * 100.0;
				Want = (Place.InverseTransformPosition(At) - Ball.GetLocation()).GetSafeNormal(1e-4, Clip);
				Quick = 24.0f;
			}
		}
		// An eye jumps from one thing to the next: fast, never at once.
		Aim.Way = Aim.Way.IsNearlyZero() ? Clip : FMath::Lerp(Aim.Way, Want, 1.0 - FMath::Exp(-Quick * GameDelta)).GetSafeNormal(1e-4, Clip);
		if (!bGreat)
		{
			FTransform Neck = Posed->GetBoneTransformByName(Aim.Neck, EBoneSpaces::ComponentSpace);
			Neck.SetRotation(GazeTurnTo(Clip, Aim.Way, GazeNeckDeg) * Neck.GetRotation());
			Posed->SetBoneTransformByName(Aim.Neck, Neck, EBoneSpaces::ComponentSpace);
			Ball = Posed->GetBoneTransformByName(Aim.Ball, EBoneSpaces::ComponentSpace);
		}
		Ball.SetRotation(GazeTurnTo(Ball.GetRotation().RotateVector(Aim.Ahead), Aim.Way, bGreat ? GazeGreatDeg : GazeBallDeg) * Ball.GetRotation());
		Posed->SetBoneTransformByName(Aim.Ball, Ball, EBoneSpaces::ComponentSpace);
	}
}

bool ASimAnimalActor::GetGazeEye(int32 Eye, FVector& Out, float& OutSizeCm) const
{
	if (!Posed || !Model.GazeEyes.IsValidIndex(Eye) || Posed->GetBoneIndex(Model.GazeEyes[Eye]) == INDEX_NONE)
	{
		return false;
	}
	// Its middle is the bone; what shines comes out of its front.
	const FTransform Ball = Posed->GetBoneTransformByName(Model.GazeEyes[Eye], EBoneSpaces::WorldSpace);
	OutSizeCm = 12.0f * DrawScale;
	Out = Ball.GetLocation();
	if (GazeAims.IsValidIndex(Eye))
	{
		Out += Ball.GetRotation().RotateVector(GazeAims[Eye].Ahead) * (4.0 * DrawScale);
	}
	return true;
}
