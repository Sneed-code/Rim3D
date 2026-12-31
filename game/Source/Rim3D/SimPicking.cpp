#include "SimPicking.h"

#include "BuildingSubsystem.h"
#include "Engine/World.h"
#include "LevelsSubsystem.h"
#include "SkyRocksSubsystem.h"
#include "SimSubsystem.h"
#include "TerrainDraw.h"

#include "ColonySim/InsectLair.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/SkyRocks.h"

namespace
{
	// Heights in cm of the click boxes. A building is as tall as it is drawn; this is for one that has no look.
	constexpr double SimPickPawnHeight = 190.0;
	constexpr double SimPickPawnHalfWidth = 45.0;
	constexpr double SimPickItemHeight = 40.0;
	constexpr double SimPickItemHalfWidth = 35.0;
	constexpr double SimPickBuildingHeight = 250.0;
	// The ground march never goes further than this along the ray (a 1 km map is 100,000 cm wide).
	constexpr double SimPickMaxDistance = 400000.0;

	// Slab test. The nearest entry distance along the ray (0 if the ray starts inside).
	bool SimPickRayBox(const FVector& Origin, const FVector& Direction, const FBox& Box, double& OutDistance)
	{
		double Near = 0.0;
		double Far = SimPickMaxDistance;
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			if (FMath::Abs(Direction[Axis]) < 1e-9)
			{
				if (Origin[Axis] < Box.Min[Axis] || Origin[Axis] > Box.Max[Axis])
				{
					return false;
				}
				continue;
			}
			double A = (Box.Min[Axis] - Origin[Axis]) / Direction[Axis];
			double B = (Box.Max[Axis] - Origin[Axis]) / Direction[Axis];
			if (A > B)
			{
				Swap(A, B);
			}
			Near = FMath::Max(Near, A);
			Far = FMath::Min(Far, B);
			if (Near > Far)
			{
				return false;
			}
		}
		OutDistance = Near;
		return true;
	}

	// How far above the surface a world point is (negative: below it), or false off the map. The surface is level `Level`'s
	// height, or (Level -1) the highest upper floor at most TopLevel over the point, else the ground; OutLevel says which.
	bool SimPickHeightAbove(const USimSubsystem& Bridge, const FVector& Point, double& OutAbove, int32 Level, int32 TopLevel, int32& OutLevel)
	{
		const colony::Map& Map = Bridge.GetSim()->map();
		const FVector Local = (Point - Bridge.GetWorldOrigin()) / 100.0;
		if (Local.X < 0.0 || Local.Y < 0.0 || Local.X >= Map.width() || Local.Y >= Map.height())
		{
			// The land past the edge (docs/design/outland.md): its ground, within the reach people may go.
			if (!Map.inOuterReach(static_cast<float>(Local.X), static_cast<float>(Local.Y)))
			{
				return false;
			}
			OutLevel = 0;
			OutAbove = Point.Z - Bridge.SimToWorld(static_cast<float>(Local.X), static_cast<float>(Local.Y), 0).Z;
			return true;
		}
		if (Level == colony::Map::kDeepLevel)
		{
			// The insect lair (docs/design/insect-lair.md): its floor where there is one; the earth between its rooms is a wall from
			// inside, and from above it lies at the height a floor dug there would have, so that a mining mark can be put on it.
			OutLevel = Level;
			const colony::InsectLair& Lair = Map.lair();
			const float X = static_cast<float>(Local.X);
			const float Y = static_cast<float>(Local.Y);
			const colony::CellRect Bounds = Lair.bounds();
			const bool bEarth = X >= Bounds.minX && Y >= Bounds.minY && X < Bounds.minX + Bounds.sizeX && Y < Bounds.minY + Bounds.sizeY;
			OutAbove = Lair.in(X, Y) > 0.0f ? Point.Z - Bridge.SimToWorld(X, Y, Level).Z
				: TopLevel != Level			? -1.0
				: bEarth					? Point.Z - Bridge.GetWorldOrigin().Z - Lair.floorAt(X, Y) * 100.0
											: 1.0e5;
			return true;
		}
		OutLevel = FMath::Max(Level, 0);
		if (Level < 0)
		{
			const ULevelsSubsystem* Levels = Bridge.GetWorld() ? Bridge.GetWorld()->GetSubsystem<ULevelsSubsystem>() : nullptr;
			const int32 Column = FMath::FloorToInt32(Local.Y) * Map.width() + FMath::FloorToInt32(Local.X);
			for (int32 Upper = FMath::Min(TopLevel, colony::Map::kLevels - 1); Upper > 0; --Upper)
			{
				if (Levels && Levels->IsOpened(Column, Upper))
				{
					continue;  // off to look inside
				}
				if (Map.upperFloor(colony::CellPos{FMath::FloorToInt32(Local.X), FMath::FloorToInt32(Local.Y), Upper}))
				{
					OutLevel = Upper;
					break;
				}
			}
		}
		// The ground has the rock block where the cell is rock (TerrainDraw.h); a level above it is 3 m a level over the ground.
		const double Bonus = OutLevel == 0 ? TerrainDraw::SurfaceBonusCm(Map, Local.X, Local.Y) : 0.0;
		OutAbove = Point.Z - Bridge.SimToWorld(static_cast<float>(Local.X), static_cast<float>(Local.Y), OutLevel).Z - Bonus;
		return true;
	}
}

namespace SimPicking
{
	bool ThingBox(const USimSubsystem& Bridge, const colony::ThingView& View, FBox& OutBox)
	{
		if (View.inPod)
		{
			return false;  // still in its landing pod (crash-landing.md): not clickable until it has stepped out
		}
		const ULevelsSubsystem* OpenLevels = Bridge.GetWorld() ? Bridge.GetWorld()->GetSubsystem<ULevelsSubsystem>() : nullptr;
		if (OpenLevels && OpenLevels->HasOpened() && Bridge.GetSim() &&
			OpenLevels->IsOpened(FMath::FloorToInt32(View.y) * Bridge.GetSim()->map().width() + FMath::FloorToInt32(View.x), View.level))
		{
			return false;  // over the building that is open to look into
		}
		FVector Location;
		if (!Bridge.GetBlendedLocation(View.id, Location))
		{
			return false;
		}
		double HalfX = SimPickItemHalfWidth;
		double HalfY = SimPickItemHalfWidth;
		double Height = SimPickItemHeight;
		switch (View.category)
		{
			case colony::ThingCategory::Pawn:
				HalfX = HalfY = SimPickPawnHalfWidth;
				Height = SimPickPawnHeight;
				break;
			case colony::ThingCategory::Building:
				HalfX = View.sizeX * 50.0;
				HalfY = View.sizeY * 50.0;
				// As tall as it is drawn (BuildingSubsystem), else a default.
				Height = SimPickBuildingHeight;
				if (const UWorld* World = Bridge.GetWorld())
				{
					if (const UBuildingSubsystem* Drawn = World->GetSubsystem<UBuildingSubsystem>())
					{
						const float DrawnHeight = Drawn->GetDrawnHeightCm(View.def);
						Height = DrawnHeight > 0.0f ? DrawnHeight : Height;
						if (View.level == ULevelsSubsystem::LowWallsLevel(World) && View.stage == colony::ConstructionStage::Built && Drawn->IsLowWithWalls(View.def))
						{
							if (Drawn->IsHungOnWall(View.def))
							{
								return false;  // put away with the wall it hangs on
							}
							Height = FMath::Min(Height, static_cast<double>(ULevelsSubsystem::LowWallCm));
						}
					}
				}
				break;
			case colony::ThingCategory::Item:
				break;
		}
		OutBox = FBox(Location - FVector(HalfX, HalfY, 0.0), Location + FVector(HalfX, HalfY, Height));
		return true;
	}

	bool RayHitGround(const USimSubsystem& Bridge, const FVector& Origin, const FVector& Direction, double& OutDistance, int32 Level, int32 TopLevel, int32* OutLevel)
	{
		if (!Bridge.GetSim())
		{
			return false;
		}
		// Down in the insect lair, or looking into it with the ground taken away: its floors and walls count, not the ground over it.
		if (Level < 0 && Bridge.GetSim()->map().hasDeepLevel())
		{
			const colony::InsectLair& Lair = Bridge.GetSim()->map().lair();
			const FVector From = (Origin - Bridge.GetWorldOrigin()) / 100.0;
			const float X = static_cast<float>(From.X);
			const float Y = static_cast<float>(From.Y);
			if (TopLevel == colony::Map::kDeepLevel || (Lair.in(X, Y) > 0.0f && Lair.pastSeam(X, Y) > 0.0f && From.Z < Lair.ceilingAt(X, Y) + 0.5f))
			{
				Level = colony::Map::kDeepLevel;
			}
		}
		// A floating rock in the way (docs/design/sky-rocks.md), unless one floor is asked for by its level or the rocks are
		// out of the overseer's sight.
		double RockT = SimPickMaxDistance;
		const colony::Map& RockMap = Bridge.GetSim()->map();
		if (Level < 0 && RockMap.hasSkyLevel())
		{
			const FVector From = (Origin - Bridge.GetWorldOrigin()) / 100.0;
			const double LongM = SimPickMaxDistance / 100.0;
			const FVector To = From + Direction * LongM;
			// Through the ones hidden from the overseer, to the first that is seen.
			double StartM = 0.0;
			for (int32 Try = 0; Try < 8 && StartM < LongM; ++Try)
			{
				const FVector Here = From + Direction * StartM;
				float Share = 1.0f;
				if (!RockMap.skyRocks().hit(static_cast<float>(Here.X), static_cast<float>(Here.Y), static_cast<float>(Here.Z), static_cast<float>(To.X),
						static_cast<float>(To.Y), static_cast<float>(To.Z), &Share))
				{
					break;
				}
				StartM += (LongM - StartM) * Share;
				const auto Point = [&](double M) { return From + Direction * M; };
				if (USkyRocksSubsystem::IsShownAt(Bridge.GetWorld(), Point(StartM)))
				{
					RockT = StartM * 100.0;
					break;
				}
				do
				{
					StartM += 3.0;
				} while (StartM < LongM && RockMap.skyRocks().solidAt(static_cast<float>(Point(StartM).X), static_cast<float>(Point(StartM).Y), static_cast<float>(Point(StartM).Z)));
			}
		}
		const auto HitRock = [&]()
		{
			OutDistance = RockT;
			if (OutLevel)
			{
				*OutLevel = colony::Map::kSkyLevel;
			}
			return true;
		};
		double PreviousT = 0.0;
		double PreviousAbove = 0.0;
		bool bHavePrevious = false;
		int32 HitLevel = 0;
		for (double T = 0.0; T <= SimPickMaxDistance;)
		{
			if (T >= RockT)
			{
				return HitRock();
			}
			double Above = 0.0;
			if (SimPickHeightAbove(Bridge, Origin + Direction * T, Above, Level, TopLevel, HitLevel))
			{
				if (bHavePrevious && PreviousAbove > 0.0 && Above <= 0.0)
				{
					// Crossed the surface between the last two samples: narrow it down.
					double Low = PreviousT;
					double High = T;
					for (int32 Iteration = 0; Iteration < 16; ++Iteration)
					{
						const double Mid = 0.5 * (Low + High);
						double MidAbove = 0.0;
						int32 MidLevel = 0;
						if (SimPickHeightAbove(Bridge, Origin + Direction * Mid, MidAbove, Level, TopLevel, MidLevel) && MidAbove <= 0.0)
						{
							High = Mid;
						}
						else
						{
							Low = Mid;
						}
					}
					OutDistance = High;
					if (OutLevel)
					{
						double Unused = 0.0;
						SimPickHeightAbove(Bridge, Origin + Direction * High, Unused, Level, TopLevel, *OutLevel);
					}
					return true;
				}
				PreviousT = T;
				PreviousAbove = Above;
				bHavePrevious = true;
			}
			else
			{
				bHavePrevious = false;
			}
			// Fine steps close up, coarser far away: about half a cell per step at 100 m.
			T += FMath::Clamp(T * 0.005, 20.0, 300.0);
		}
		return false;
	}

	FSimPick PickGroundFromRay(const USimSubsystem& Bridge, const FVector& Origin, const FVector& InDirection, int32 Level)
	{
		FSimPick Result;
		FVector Direction = InDirection;
		double GroundT = 0.0;
		const colony::Sim* Now = Bridge.GetSim();
		const int32 Top = Now && Now->map().hasSkyLevel() ? colony::Map::kSkyLevel : colony::Map::kLevels - 1;
		Level = Level == colony::Map::kDeepLevel && Now && Now->map().hasDeepLevel() ? Level : FMath::Clamp(Level, 0, Top);
		if (!Bridge.GetSim() || !Direction.Normalize() || !RayHitGround(Bridge, Origin, Direction, GroundT, Level, Level))
		{
			return Result;
		}
		Result.Location = Origin + Direction * GroundT;
		const FVector Local = (Result.Location - Bridge.GetWorldOrigin()) / 100.0;
		Result.Cell = colony::CellPos{FMath::FloorToInt32(Local.X), FMath::FloorToInt32(Local.Y), Level};
		Result.Kind = Bridge.GetSim()->map().inBounds(Result.Cell) ? ESimPickKind::Cell : ESimPickKind::None;
		return Result;
	}

	FSimPick PickFromRay(const USimSubsystem& Bridge, const FVector& Origin, const FVector& InDirection)
	{
		FSimPick Result;
		FVector Direction = InDirection;
		if (!Bridge.GetSim() || !Direction.Normalize())
		{
			return Result;
		}

		const int32 TopLevel = ULevelsSubsystem::TopShownLevel(Bridge.GetWorld());
		double BestThingT = SimPickMaxDistance;
		for (const colony::ThingView& View : Bridge.GetCurrentSnapshot().things)
		{
			FBox Box;
			double T = 0.0;
			if (ULevelsSubsystem::IsLevelUnderCut(View.level, TopLevel) && SimPicking::ThingBox(Bridge, View, Box) && SimPickRayBox(Origin, Direction, Box, T) && T < BestThingT)
			{
				BestThingT = T;
				Result.Kind = ESimPickKind::Thing;
				Result.Thing = View.id;
			}
		}

		double GroundT = 0.0;
		int32 GroundLevel = 0;
		const bool bGround = RayHitGround(Bridge, Origin, Direction, GroundT, -1, TopLevel, &GroundLevel);
		if (Result.Kind == ESimPickKind::Thing && (!bGround || BestThingT <= GroundT))
		{
			Result.Location = Origin + Direction * BestThingT;
			return Result;
		}

		Result = FSimPick();
		if (bGround)
		{
			Result.Location = Origin + Direction * GroundT;
			const FVector Local = (Result.Location - Bridge.GetWorldOrigin()) / 100.0;
			Result.Cell = colony::CellPos{FMath::FloorToInt32(Local.X), FMath::FloorToInt32(Local.Y), GroundLevel};
			if (Bridge.GetSim()->map().inBounds(Result.Cell))
			{
				Result.Kind = ESimPickKind::Cell;
			}
			else if (Bridge.GetSim()->map().inOuterReach(static_cast<float>(Local.X), static_cast<float>(Local.Y)))
			{
				Result.Kind = ESimPickKind::Outside;
			}
		}
		return Result;
	}

	void PickAllFromRay(const USimSubsystem& Bridge, const FVector& Origin, const FVector& InDirection, TArray<colony::Entity>& OutThings, FSimPick& OutCell)
	{
		OutThings.Reset();
		OutCell = FSimPick();
		FVector Direction = InDirection;
		if (!Bridge.GetSim() || !Direction.Normalize())
		{
			return;
		}
		const int32 TopLevel = ULevelsSubsystem::TopShownLevel(Bridge.GetWorld());
		double GroundT = SimPickMaxDistance;
		int32 GroundLevel = 0;
		const bool bGround = RayHitGround(Bridge, Origin, Direction, GroundT, -1, TopLevel, &GroundLevel);
		if (bGround)
		{
			OutCell.Location = Origin + Direction * GroundT;
			const FVector Local = (OutCell.Location - Bridge.GetWorldOrigin()) / 100.0;
			OutCell.Cell = colony::CellPos{FMath::FloorToInt32(Local.X), FMath::FloorToInt32(Local.Y), GroundLevel};
			if (Bridge.GetSim()->map().inBounds(OutCell.Cell))
			{
				OutCell.Kind = ESimPickKind::Cell;
			}
			else if (Bridge.GetSim()->map().inOuterReach(static_cast<float>(Local.X), static_cast<float>(Local.Y)))
			{
				OutCell.Kind = ESimPickKind::Outside;
			}
		}
		const double Limit = bGround ? GroundT : SimPickMaxDistance;
		TArray<TPair<double, colony::Entity>> Hits;
		for (const colony::ThingView& View : Bridge.GetCurrentSnapshot().things)
		{
			FBox Box;
			double T = 0.0;
			if (ULevelsSubsystem::IsLevelUnderCut(View.level, TopLevel) && SimPicking::ThingBox(Bridge, View, Box) && SimPickRayBox(Origin, Direction, Box, T) && T <= Limit)
			{
				Hits.Add({T, View.id});
			}
		}
		Hits.Sort([](const TPair<double, colony::Entity>& L, const TPair<double, colony::Entity>& R) { return L.Key < R.Key; });
		for (const TPair<double, colony::Entity>& Hit : Hits)
		{
			OutThings.Add(Hit.Value);
		}
	}
}
