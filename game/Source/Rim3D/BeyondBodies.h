#pragma once

#include "CoreMinimal.h"

#include "SimSubsystem.h"

/**
 * One connected world (docs/design/joined-world.md "Who is over the line"): what a subsystem keeps for every pawn it draws, by
 * the sim's number, for the drawn map and for the joined maps seen over the line. The number of a pawn is its own map's, so each
 * map has its own list, and a pawn that walks over the line moves from one list to the other as it is: nothing is made again.
 */
template <typename ValueType>
struct TBeyondBodies
{
	using FMap = TMap<uint32, ValueType>;

	/** Of the joined maps beside the drawn one, by tile. */
	TMap<int32, FMap> Maps;

	static uint32 KeyOf(colony::Entity Thing) { return static_cast<uint32>(entt::to_integral(Thing)); }

	static void Move(FMap& From, FMap& To, colony::Entity Was, colony::Entity Now)
	{
		ValueType* const Found = From.Find(KeyOf(Was));
		if (!Found)
		{
			return;
		}
		ValueType Body = MoveTemp(*Found);
		From.Remove(KeyOf(Was));
		To.Remove(KeyOf(Now));
		To.Add(KeyOf(Now), MoveTemp(Body));
	}

	/** The view went over the line: the lists change places, and who went along goes from the one to the other. */
	void Cross(FMap& Shown, const FSimCrossing& Crossing)
	{
		FMap Next;
		if (FMap* const There = Maps.Find(Crossing.ToTile))
		{
			Next = MoveTemp(*There);
			Maps.Remove(Crossing.ToTile);
		}
		for (const TPair<colony::Entity, colony::Entity>& P : Crossing.Pawns)
		{
			Move(Shown, Next, P.Key, P.Value);
		}
		Maps.Remove(Crossing.FromTile);
		Maps.Add(Crossing.FromTile, MoveTemp(Shown));
		Shown = MoveTemp(Next);
	}

	/** Somebody else went over the line. */
	void Pass(FMap& Shown, int32 ShownTile, const FSimPassing& Passing)
	{
		if (Passing.FromTile == Passing.ToTile)
		{
			return;
		}
		// Both lists first: adding one may move the others.
		Maps.FindOrAdd(Passing.FromTile);
		Maps.FindOrAdd(Passing.ToTile);
		Move(Passing.FromTile == ShownTile ? Shown : Maps[Passing.FromTile], Passing.ToTile == ShownTile ? Shown : Maps[Passing.ToTile], Passing.Was, Passing.Now);
	}

	/** Lets go of the maps that aren't seen any more; `Drop` takes each of their bodies away. */
	template <typename DropType>
	void Trim(const USimSubsystem& Sim, DropType Drop)
	{
		for (auto It = Maps.CreateIterator(); It; ++It)
		{
			if (!Sim.IsBeyondTile(It.Key()))
			{
				for (TPair<uint32, ValueType>& Pair : It.Value())
				{
					Drop(Pair.Value);
				}
				It.RemoveCurrent();
			}
		}
	}

	template <typename DropType>
	void Clear(DropType Drop)
	{
		for (TPair<int32, FMap>& Map : Maps)
		{
			for (TPair<uint32, ValueType>& Pair : Map.Value)
			{
				Drop(Pair.Value);
			}
		}
		Maps.Reset();
	}
};
