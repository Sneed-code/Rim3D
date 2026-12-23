#include "JoinedPictures.h"

#include "SimSubsystem.h"

#include "ColonySim/Sim.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"

namespace
{
	/** The fresh drawing is there by then; the same thing twice in the same place meanwhile shows nothing odd. */
	constexpr float JoinedPictureOverlapSeconds = 0.5f;
}

bool UJoinedPictureSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UJoinedPictureSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UJoinedPictureSubsystem, STATGROUP_Tickables);
}

void UJoinedPictureSubsystem::Leave(AActor* Actor, int32 BuiltGeneration)
{
	if (!IsValid(Actor))
	{
		return;
	}
	const USimSubsystem* const Sim = GetWorld()->GetSubsystem<USimSubsystem>();
	const bool bLeft = Sim && Sim->GetSim() && Sim->IsJoined() && Sim->GetLastCrossing().FromGeneration == BuiltGeneration &&
		Sim->GetLastCrossing().FromTile != Sim->GetViewedTile() && Sim->IsJoinedTile(Sim->GetLastCrossing().FromTile) && Sim->IsJoinedTile(Sim->GetViewedTile());
	if (!bLeft)
	{
		Actor->Destroy();
		return;
	}
	Actor->SetActorTickEnabled(false);
	FKept& One = Kept.AddDefaulted_GetRef();
	One.Actor = Actor;
	One.Tile = Sim->GetLastCrossing().FromTile;
	One.LandGeneration = Sim->GetLandGeneration();
}

bool UJoinedPictureSubsystem::HasPicture(int32 Tile) const
{
	return Kept.ContainsByPredicate([Tile](const FKept& One) { return One.Tile == Tile; });
}

void UJoinedPictureSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (Kept.IsEmpty())
	{
		return;
	}
	const USimSubsystem* const Sim = GetWorld()->GetSubsystem<USimSubsystem>();
	for (int32 I = Kept.Num() - 1; I >= 0; --I)
	{
		FKept& One = Kept[I];
		const bool bStands = Sim && Sim->GetSim() && One.LandGeneration == Sim->GetLandGeneration() && Sim->IsJoinedTile(One.Tile);
		One.Shown = bStands && One.Tile == Sim->GetViewedTile() ? One.Shown + DeltaTime : 0.0f;
		if (!bStands || One.Shown > JoinedPictureOverlapSeconds || !One.Actor.IsValid())
		{
			if (AActor* const Actor = One.Actor.Get())
			{
				Actor->Destroy();
			}
			Kept.RemoveAtSwap(I);
		}
	}
}

void JoinedPictures::Leave(AActor* Actor, int32 BuiltGeneration)
{
	UWorld* const World = IsValid(Actor) ? Actor->GetWorld() : nullptr;
	if (UJoinedPictureSubsystem* const Keeper = World && !World->bIsTearingDown ? World->GetSubsystem<UJoinedPictureSubsystem>() : nullptr)
	{
		Keeper->Leave(Actor, BuiltGeneration);
	}
	else if (IsValid(Actor))
	{
		Actor->Destroy();
	}
}
