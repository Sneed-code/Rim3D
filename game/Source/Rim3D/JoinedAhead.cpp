#include "JoinedAhead.h"

#include "JoinedPictures.h"
#include "SimSubsystem.h"

#include "ColonySim/Sim.h"

#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

namespace
{
	TAutoConsoleVariable<int32> GJoinedAheadOn(
		TEXT("World.DrawAhead"), 1, TEXT("1 draws the towns, roads and stops of the next joined tile before you walk onto it (docs/design/joined-world.md)."));

	constexpr float JoinedAheadFirstSeconds = 0.3f;  // after a tile came in sight
	constexpr float JoinedAheadTurnSeconds = 0.25f;  // from one kind to the next
	constexpr float JoinedAheadDrawSeconds = 1.0f;   // a kind goes on that long: what it draws in several goes is done by then
}

void FJoinedAheadTurn::Finish(TFunctionRef<void()> LetGo)
{
	const JoinedPictures::FAheadOf Picture(Tile);
	LetGo();
	bDrawing = false;
}

void FJoinedAheadTurn::Run(USimSubsystem& Sim, float DeltaTime, int32 Order, TFunctionRef<void()> Draw, TFunctionRef<void()> LetGo)
{
	Run(Sim, DeltaTime, Order, Draw, LetGo, []() { return false; });
}

void FJoinedAheadTurn::Run(USimSubsystem& Sim, float DeltaTime, int32 Order, TFunctionRef<void()> Draw, TFunctionRef<void()> LetGo, TFunctionRef<bool()> Busy)
{
	if (LandGeneration != Sim.GetLandGeneration())
	{
		if (bDrawing)
		{
			Finish(LetGo);
		}
		LandGeneration = Sim.GetLandGeneration();
		Seen.Reset();
	}
	const bool bOn = GJoinedAheadOn.GetValueOnGameThread() != 0 && Sim.GetSim() && Sim.IsJoined();
	const colony::Sim* const Colony = Sim.GetColonySim();
	const auto MapOf = [Colony](int32 Of) { return Of < 0 ? Colony : Colony->otherMap(Of); };
	if (bDrawing && (!bOn || !Sim.IsBeyondTile(Tile) || Tile == Sim.GetViewedTile() || (Age > JoinedAheadDrawSeconds && !bBusy)))
	{
		if (FSeen* const Half = bBusy ? Seen.Find(Tile) : nullptr)
		{
			*Half = FSeen();  // out of sight before all of it stood: again next time
		}
		Finish(LetGo);  // done, or walked on already: the picture stands until the real drawing does
	}
	if (!bOn)
	{
		Seen.Reset();
		return;
	}
	for (auto It = Seen.CreateIterator(); It; ++It)
	{
		// Walked on, let go, or made again since.
		if (It.Key() == Sim.GetViewedTile() || !Sim.IsJoinedTile(It.Key()) || (It.Value().Made && It.Value().Made != MapOf(It.Key())))
		{
			It.RemoveCurrent();
		}
	}
	const UJoinedPictureSubsystem* const Stills = Sim.GetWorld() ? Sim.GetWorld()->GetSubsystem<UJoinedPictureSubsystem>() : nullptr;
	for (const int32 Next : Sim.GetBeyondTiles())
	{
		FSeen& One = Seen.FindOrAdd(Next);
		One.Seconds += DeltaTime;
		if (!bDrawing && !One.Made && One.Seconds > JoinedAheadFirstSeconds + JoinedAheadTurnSeconds * static_cast<float>(Order) && !(Stills && Stills->HasPicture(Next)))
		{
			bDrawing = true;
			Tile = Next;
			Age = 0.0f;
			bBusy = false;
			One.Made = MapOf(Next);
		}
	}
	if (bDrawing)
	{
		const FSimBeyondLook Look(Sim, Tile);
		if (Look.IsOpen())
		{
			Draw();
			bBusy = Busy();
		}
		Age += DeltaTime;
	}
}

void UBuildingAheadSubsystem::Tick(float DeltaTime)
{
	if (USimSubsystem* const Sim = GetWorld() ? GetWorld()->GetSubsystem<USimSubsystem>() : nullptr)
	{
		Turn.Run(*Sim, DeltaTime, 0, [this, DeltaTime]() { UBuildingSubsystem::Tick(DeltaTime); }, [this]() { Teardown(); });
	}
}

void ULevelsAheadSubsystem::Tick(float DeltaTime)
{
	if (USimSubsystem* const Sim = GetWorld() ? GetWorld()->GetSubsystem<USimSubsystem>() : nullptr)
	{
		Turn.Run(*Sim, DeltaTime, 1, [this, DeltaTime]() { ULevelsSubsystem::Tick(DeltaTime); }, [this]() { Teardown(); });
	}
}

void UPitchedRoofAheadSubsystem::Tick(float DeltaTime)
{
	if (USimSubsystem* const Sim = GetWorld() ? GetWorld()->GetSubsystem<USimSubsystem>() : nullptr)
	{
		Turn.Run(*Sim, DeltaTime, 2, [this, DeltaTime]() { UPitchedRoofSubsystem::Tick(DeltaTime); }, [this]() { Teardown(); });
	}
}

void UGlassHouseAheadSubsystem::Tick(float DeltaTime)
{
	if (USimSubsystem* const Sim = GetWorld() ? GetWorld()->GetSubsystem<USimSubsystem>() : nullptr)
	{
		Turn.Run(*Sim, DeltaTime, 3, [this, DeltaTime]() { UGlassHouseSubsystem::Tick(DeltaTime); }, [this]() { Teardown(); });
	}
}

void URoadAheadSubsystem::Tick(float DeltaTime)
{
	if (USimSubsystem* const Sim = GetWorld() ? GetWorld()->GetSubsystem<USimSubsystem>() : nullptr)
	{
		Turn.Run(*Sim, DeltaTime, 4, [this, DeltaTime]() { URoadSubsystem::Tick(DeltaTime); }, [this]() { Teardown(); });
	}
}

void UDistrictAheadSubsystem::Tick(float DeltaTime)
{
	if (USimSubsystem* const Sim = GetWorld() ? GetWorld()->GetSubsystem<USimSubsystem>() : nullptr)
	{
		Turn.Run(*Sim, DeltaTime, 5, [this, DeltaTime]() { UDistrictSubsystem::Tick(DeltaTime); }, [this]() { Hide(); });
	}
}

void URailwayAheadSubsystem::Tick(float DeltaTime)
{
	if (USimSubsystem* const Sim = GetWorld() ? GetWorld()->GetSubsystem<USimSubsystem>() : nullptr)
	{
		Turn.Run(*Sim, DeltaTime, 6, [this, DeltaTime]() { URailwaySubsystem::Tick(DeltaTime); }, [this]() { Hide(); });
	}
}

void UProcDressAheadSubsystem::Tick(float DeltaTime)
{
	if (USimSubsystem* const Sim = GetWorld() ? GetWorld()->GetSubsystem<USimSubsystem>() : nullptr)
	{
		Turn.Run(*Sim, DeltaTime, 7, [this, DeltaTime]() { UProcDressSubsystem::Tick(DeltaTime); }, [this]() { Reset(); }, [this]() { return IsCatchingUp(); });
	}
}
