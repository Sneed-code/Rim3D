#include "JoinedPictures.h"

#include "ProcDressSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Sim.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"

namespace
{
	/** The fresh drawing is there by then; the same thing twice in the same place meanwhile shows nothing odd. */
	constexpr float JoinedPictureOverlapSeconds = 0.5f;

	bool GJoinedPictureAhead = false;
	int32 GJoinedPictureAheadTile = -1;
}

bool UJoinedPictureSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UJoinedPictureSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UJoinedPictureSubsystem, STATGROUP_Tickables);
}

void UJoinedPictureSubsystem::Keep(AActor* Actor, int32 Tile, bool bAhead, int32 LandGeneration, JoinedPictures::EKind Kind)
{
	const bool bDress = Kind != JoinedPictures::EKind::Plain;
	for (int32 I = Kept.Num() - 1; bDress && I >= 0; --I)
	{
		if (!Kept[I].bDress || Kept[I].Tile != Tile || Kept[I].LandGeneration != LandGeneration || !Kept[I].Actor.IsValid())
		{
			continue;
		}
		if (Kind == JoinedPictures::EKind::DressHalfDone)
		{
			Actor->Destroy();  // the one from before shows more
			return;
		}
		Kept[I].Actor->Destroy();
		Kept.RemoveAtSwap(I);
	}
	Actor->SetActorTickEnabled(false);
	FKept& One = Kept.AddDefaulted_GetRef();
	One.Actor = Actor;
	One.Tile = Tile;
	One.bAhead = bAhead;
	One.bDress = bDress;
	One.LandGeneration = LandGeneration;
}

void UJoinedPictureSubsystem::Leave(AActor* Actor, int32 BuiltGeneration, JoinedPictures::EKind Kind)
{
	if (!IsValid(Actor))
	{
		return;
	}
	const USimSubsystem* const Sim = GetWorld()->GetSubsystem<USimSubsystem>();
	if (GJoinedPictureAhead)
	{
		if (!Sim || !Sim->GetSim() || !Sim->IsJoinedTile(GJoinedPictureAheadTile))
		{
			Actor->Destroy();
			return;
		}
		Keep(Actor, GJoinedPictureAheadTile, true, Sim->GetLandGeneration(), Kind);
		return;
	}
	const bool bLeft = Sim && Sim->GetSim() && Sim->IsJoined() && Sim->GetLastCrossing().FromGeneration == BuiltGeneration &&
		Sim->GetLastCrossing().FromTile != Sim->GetViewedTile() && Sim->IsJoinedTile(Sim->GetLastCrossing().FromTile) && Sim->IsJoinedTile(Sim->GetViewedTile());
	if (!bLeft)
	{
		Actor->Destroy();
		return;
	}
	Keep(Actor, Sim->GetLastCrossing().FromTile, false, Sim->GetLandGeneration(), Kind);
}

bool UJoinedPictureSubsystem::HasPicture(int32 Tile) const
{
	return Kept.ContainsByPredicate([Tile](const FKept& One) { return One.Tile == Tile && !One.bAhead; });
}

int32 UJoinedPictureSubsystem::GetAheadCount(int32 Tile) const
{
	int32 Count = 0;
	for (const FKept& One : Kept)
	{
		Count += One.bAhead && One.Tile == Tile && One.Actor.IsValid() ? 1 : 0;
	}
	return Count;
}

JoinedPictures::FAheadOf::FAheadOf(int32 Tile)
{
	GJoinedPictureAhead = true;
	GJoinedPictureAheadTile = Tile;
}

JoinedPictures::FAheadOf::~FAheadOf()
{
	GJoinedPictureAhead = false;
}

void UJoinedPictureSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (Kept.IsEmpty())
	{
		return;
	}
	const USimSubsystem* const Sim = GetWorld()->GetSubsystem<USimSubsystem>();
	const UProcDressSubsystem* const Dress = GetWorld()->GetSubsystem<UProcDressSubsystem>();
	const bool bDressComing = Dress && Dress->IsCatchingUp();
	for (int32 I = Kept.Num() - 1; I >= 0; --I)
	{
		FKept& One = Kept[I];
		const bool bStands = Sim && Sim->GetSim() && One.LandGeneration == Sim->GetLandGeneration() && Sim->IsJoinedTile(One.Tile);
		One.Shown = bStands && One.Tile == Sim->GetViewedTile() && !(One.bDress && bDressComing) ? One.Shown + DeltaTime : 0.0f;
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

void JoinedPictures::Leave(AActor* Actor, int32 BuiltGeneration, EKind Kind)
{
	UWorld* const World = IsValid(Actor) ? Actor->GetWorld() : nullptr;
	if (UJoinedPictureSubsystem* const Keeper = World && !World->bIsTearingDown ? World->GetSubsystem<UJoinedPictureSubsystem>() : nullptr)
	{
		Keeper->Leave(Actor, BuiltGeneration, Kind);
	}
	else if (IsValid(Actor))
	{
		Actor->Destroy();
	}
}
