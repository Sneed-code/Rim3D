// Creatures of fire and of lightning (docs/design/elementals.md): the game's own live fire along their limbs and its small arcs between them,
// from the art table's `live`. All of it goes out the moment they die.
#include "AnimalActor.h"

#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "ReferenceSkeleton.h"

#include "GameFireSubsystem.h"
#include "LightningBoltSubsystem.h"

#include "ColonySim/Snapshot.h"

namespace
{
	/** 0 to 1, always the same for the same two numbers. */
	float LiveChance(uint32 A, uint32 B)
	{
		return static_cast<float>(HashCombineFast(GetTypeHash(A * 2654435761u), GetTypeHash(B * 40503u + 977u)) % 4096u) / 4096.0f;
	}
}

void ASimAnimalActor::FeedLive(const colony::ThingView& Now) const
{
	if (!Model.Mesh)
	{
		return;
	}
	const bool bPosed = Posed && RigState.IsReady();
	const bool bEased = !bPosed && Eased && Eased->IsVisible();
	const auto Joint = [this, bPosed, bEased](FName Bone)
	{
		return bPosed ? Posed->GetBoneTransformByName(Bone, EBoneSpaces::WorldSpace).GetLocation()
			: bEased ? Eased->GetBoneTransformByName(Bone, EBoneSpaces::WorldSpace).GetLocation()
			: Body->GetSocketLocation(Bone);
	};
	const FReferenceSkeleton& Ref = Model.Mesh->GetRefSkeleton();
	const uint32 Ident = static_cast<uint32>(Now.id);
	const bool bHunts = Now.fightTarget != colony::kNoEntity;
	UGameFireSubsystem* Fires = Model.LiveFlames.IsEmpty() ? nullptr : GetWorld()->GetSubsystem<UGameFireSubsystem>();
	if (Fires && Fires->IsOn())
	{
		// Low while it is after nobody, all ablaze when it is.
		const float Burn = bHunts ? 1.0f : 0.6f;
		for (int32 I = 0; I < Model.LiveFlames.Num(); ++I)
		{
			const FSimLiveFlame& Flame = Model.LiveFlames[I];
			if (Ref.FindBoneIndex(Flame.Bone) == INDEX_NONE || (!Flame.To.IsNone() && Ref.FindBoneIndex(Flame.To) == INDEX_NONE))
			{
				continue;
			}
			const FVector From = Joint(Flame.Bone);
			Fires->AddLimb(Ident, I, From, Flame.To.IsNone() ? From + FVector(0.0, 0.0, 20.0 * DrawScale) : Joint(Flame.To), Flame.FatCm * DrawScale, Burn);
		}
	}
	ULightningBoltSubsystem* Bolts = Model.LiveArcs.Num() < 2 || Detail != ESimAnimalDetail::Near ? nullptr : GetWorld()->GetSubsystem<ULightningBoltSubsystem>();
	if (Bolts && Bolts->IsReady())
	{
		// A few at a time, each its own short while: from one limb to another, now and then to the ground.
		constexpr int32 Ways = 4;
		constexpr float LastsShare = 0.55f;
		const float Each = (bHunts ? 1.6f : 1.0f) * Model.LiveArcsASecond / static_cast<float>(Ways);
		for (int32 Way = 0; Way < Ways; ++Way)
		{
			const float At = GetWorld()->GetTimeSeconds() * Each + 0.29f * static_cast<float>(Way) + LiveChance(Ident, static_cast<uint32>(Way));
			const uint32 Turn = static_cast<uint32>(FMath::FloorToInt32(At)) * static_cast<uint32>(Ways) + static_cast<uint32>(Way);
			const float Age = FMath::Frac(At) / LastsShare;
			if (Age >= 1.0f)
			{
				continue;
			}
			const uint32 Seed = Ident * 7919u + Turn;
			const int32 A = FMath::Min(static_cast<int32>(LiveChance(Seed, 1u) * static_cast<float>(Model.LiveArcs.Num())), Model.LiveArcs.Num() - 1);
			const int32 B = (A + 1 + FMath::Min(static_cast<int32>(LiveChance(Seed, 2u) * static_cast<float>(Model.LiveArcs.Num() - 1)), Model.LiveArcs.Num() - 2)) % Model.LiveArcs.Num();
			if (Ref.FindBoneIndex(Model.LiveArcs[A]) == INDEX_NONE || Ref.FindBoneIndex(Model.LiveArcs[B]) == INDEX_NONE)
			{
				continue;
			}
			const FVector From = Joint(Model.LiveArcs[A]);
			FVector To = Joint(Model.LiveArcs[B]);
			if (LiveChance(Seed, 3u) < 0.22f)
			{
				const float Angle = LiveChance(Seed, 4u) * UE_TWO_PI;
				To = FVector(From.X + 70.0 * FMath::Cos(Angle), From.Y + 70.0 * FMath::Sin(Angle), GetActorLocation().Z);
			}
			// It flickers as it dies, and takes another way each time.
			const float Bright = (1.0f - Age) * (LiveChance(Seed, 10u + static_cast<uint32>(Age * 5.0f)) < 0.25f ? 0.3f : 1.0f);
			Bolts->DrawArc(From, To, 2.6f * DrawScale, Bright, 0.26f, Seed * 5u + static_cast<uint32>(Age * 3.0f));
		}
	}
}
