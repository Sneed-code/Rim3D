// Smoke test `water` (docs/design/water.md, W1): the water surface on a seed-42 512 m rainforest map, seen low from a river
// bank and from a lake shore, with the old flat water colour (Water.Enable 0) for comparison and the frame cost of both.
#include "SmokeTest.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/TextureRenderTarget2D.h"
#include "HAL/IConsoleManager.h"
#include "TextureResource.h"

#include "OverseerSubsystem.h"
#include "SimSubsystem.h"
#include "SkySubsystem.h"
#include "SimWaterSubsystem.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <cmath>

namespace
{
	const FVector WaterSmokeOrigin(-1300000.0, 0.0, 0.0);

	void WaterSmokeSet(const TCHAR* Name, float Value)
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			Var->Set(Value, ECVF_SetByCode);
		}
	}

	bool WaterSmokeOpen(const colony::Map& Map, int32 X, int32 Y)
	{
		const colony::CellPos C{X, Y, 0};
		if (!Map.inBounds(C))
		{
			return false;
		}
		const colony::Terrain T = Map.terrain(C);
		return (T == colony::Terrain::Water || T == colony::Terrain::ShallowWater) && !std::isnan(Map.waterSurface(C));
	}

	float WaterSmokeSpeed(const colony::Map& Map, int32 X, int32 Y)
	{
		float Vx = 0.0f, Vy = 0.0f;
		Map.flowAt(colony::CellPos{X, Y, 0}, Vx, Vy);
		return std::sqrt(Vx * Vx + Vy * Vy);
	}

	/** A shot: where the camera stands (metres, on dry ground) and the water point it looks at. */
	struct FWaterSmokeShot
	{
		bool bFound = false;
		double Score = 0.0;  // the river's width in metres, less for high banks
		FVector2D Eye = FVector2D::ZeroVector;
		FVector2D Look = FVector2D::ZeroVector;
	};

	/** Walks from a water cell along a direction until dry ground; the camera stands two cells onto it. */
	bool WaterSmokeWalkToBank(const colony::Map& Map, FVector2D From, FVector2D Dir, FVector2D& OutEye)
	{
		Dir.Normalize();
		for (int32 Step = 1; Step < 60; ++Step)
		{
			const FVector2D P = From + Dir * Step;
			if (!Map.inBounds(colony::CellPos{FMath::FloorToInt32(P.X), FMath::FloorToInt32(P.Y), 0}))
			{
				return false;
			}
			if (!WaterSmokeOpen(Map, FMath::FloorToInt32(P.X), FMath::FloorToInt32(P.Y)))
			{
				const FVector2D Eye = P + Dir * 5.0;
				const colony::CellPos E{FMath::FloorToInt32(Eye.X), FMath::FloorToInt32(Eye.Y), 0};
				if (!Map.inBounds(E) || Map.terrain(E) == colony::Terrain::Rock)
				{
					return false;
				}
				OutEye = Eye;
				return true;
			}
		}
		return false;
	}

	/** How many open water cells lie along a line from a point (the river's width across its flow). */
	int32 WaterSmokeWidth(const colony::Map& Map, FVector2D From, FVector2D Dir)
	{
		int32 Count = 0;
		for (int32 Sign = -1; Sign <= 1; Sign += 2)
		{
			for (int32 Step = Sign < 0 ? 1 : 0; Step < 40; ++Step)
			{
				const FVector2D P = From + Dir * (Step * Sign);
				if (!WaterSmokeOpen(Map, FMath::FloorToInt32(P.X), FMath::FloorToInt32(P.Y)))
				{
					break;
				}
				++Count;
			}
		}
		return Count;
	}

	/** The river shot: fast mid-channel water on a wide reach with low banks both sides (no gorge), the camera on a bank. */
	FWaterSmokeShot WaterSmokeFindRiver(const colony::Map& Map)
	{
		FWaterSmokeShot Shot;
		double Best = -1.0e30;
		for (int32 Y = 12; Y < Map.height() - 12; ++Y)
		{
			for (int32 X = 12; X < Map.width() - 12; ++X)
			{
				if (!WaterSmokeOpen(Map, X, Y) || WaterSmokeSpeed(Map, X, Y) < 0.8f)
				{
					continue;
				}
				float Vx = 0.0f, Vy = 0.0f;
				Map.flowAt(colony::CellPos{X, Y, 0}, Vx, Vy);
				const FVector2D Water(X + 0.5, Y + 0.5);
				const FVector2D Across = FVector2D(-Vy, Vx).GetSafeNormal();
				const float Surface = Map.waterSurface(colony::CellPos{X, Y, 0});
				for (int32 Side = -1; Side <= 1; Side += 2)
				{
					FVector2D Eye;
					if (!WaterSmokeWalkToBank(Map, Water, Across * Side, Eye))
					{
						continue;
					}
					// The ground at the eye and 12 m past the far bank, over the surface: low both sides.
					const FVector2D Far = Water - Across * Side * (WaterSmokeWidth(Map, Water, Across) + 12.0);
					const colony::CellPos E{FMath::FloorToInt32(Eye.X), FMath::FloorToInt32(Eye.Y), 0};
					const colony::CellPos F{FMath::FloorToInt32(Far.X), FMath::FloorToInt32(Far.Y), 0};
					if (!Map.inBounds(F) || Map.terrain(F) == colony::Terrain::Rock)
					{
						continue;
					}
					const double Rise = FMath::Max(Map.groundHeight(E) - Surface, Map.groundHeight(F) - Surface);
					const double Score = WaterSmokeWidth(Map, Water, Across) - 3.0 * FMath::Max(0.0, Rise - 0.5);
					if (Score > Best)
					{
						Best = Score;
						Shot.Score = Score;
						Shot.bFound = true;
						Shot.Eye = Eye;
						// Look across and a little downstream.
						Shot.Look = Water + FVector2D(Vx, Vy).GetSafeNormal() * 8.0;
					}
				}
			}
		}
		return Shot;
	}

	/** The lake shot: still water with still water all round (3 cells), nearest the middle, the camera on its shore. */
	FWaterSmokeShot WaterSmokeFindLake(const colony::Map& Map)
	{
		FWaterSmokeShot Shot;
		const FVector2D Mid(Map.width() * 0.5, Map.height() * 0.5);
		double Best = 1.0e30;
		for (int32 Y = 10; Y < Map.height() - 10; Y += 2)
		{
			for (int32 X = 10; X < Map.width() - 10; X += 2)
			{
				if (!WaterSmokeOpen(Map, X, Y) || WaterSmokeSpeed(Map, X, Y) > 0.01f)
				{
					continue;
				}
				const double D = FVector2D::DistSquared(FVector2D(X, Y), Mid);
				if (D >= Best)
				{
					continue;
				}
				bool bDeep = true;
				for (int32 DY = -3; DY <= 3 && bDeep; DY += 3)
				{
					for (int32 DX = -3; DX <= 3 && bDeep; DX += 3)
					{
						bDeep = WaterSmokeOpen(Map, X + DX, Y + DY) && WaterSmokeSpeed(Map, X + DX, Y + DY) < 0.01f;
					}
				}
				FVector2D Eye;
				if (bDeep && WaterSmokeWalkToBank(Map, FVector2D(X + 0.5, Y + 0.5), FVector2D(1.0, 0.3), Eye))
				{
					Best = D;
					Shot.bFound = true;
					Shot.Eye = Eye;
					Shot.Look = FVector2D(X + 0.5, Y + 0.5);
				}
			}
		}
		return Shot;
	}

	struct FWaterSmokeState
	{
		FWaterSmokeShot River;
		FWaterSmokeShot Lake;
		// W2: a wader goes back and forth between two waist-deep cells, a swimmer (the controlled colonist) swims in deep water.
		FIntPoint WadeA = FIntPoint(-1, -1);
		FIntPoint WadeB = FIntPoint(-1, -1);
		FVector2D Deep = FVector2D(-1.0, -1.0);
		colony::Entity Wader = colony::kNoEntity;
		colony::Entity Swimmer = colony::kNoEntity;
		int32 MaxPushes = 0;
		int64 StepsAtStart = 0;
		bool bWaderInWater = false;
		bool bSwimmerSwam = false;
	};

	float WaterSmokeDepth(const colony::Map& Map, int32 X, int32 Y)
	{
		const colony::CellPos C{X, Y, 0};
		return WaterSmokeOpen(Map, X, Y) ? Map.waterSurface(C) - Map.groundHeight(C) : 0.0f;
	}

	/** The open water cell nearest a point whose depth lies in [Lo, Hi], within 30 m; (-1, -1) if none. */
	FIntPoint WaterSmokeCellWithDepth(const colony::Map& Map, FVector2D Near, float Lo, float Hi, FIntPoint Avoid, float AvoidM)
	{
		FIntPoint Best(-1, -1);
		double BestD = 1.0e30;
		for (int32 DY = -30; DY <= 30; ++DY)
		{
			for (int32 DX = -30; DX <= 30; ++DX)
			{
				const int32 X = FMath::FloorToInt32(Near.X) + DX;
				const int32 Y = FMath::FloorToInt32(Near.Y) + DY;
				const float D = WaterSmokeDepth(Map, X, Y);
				if (D < Lo || D > Hi)
				{
					continue;
				}
				if (Avoid.X >= 0)
				{
					const double FromAvoid = FVector2D::Distance(FVector2D(X, Y), FVector2D(Avoid));
					if (FromAvoid < AvoidM || FromAvoid > AvoidM + 6.0)
					{
						continue;
					}
				}
				const double Dist = FVector2D::DistSquared(FVector2D(X + 0.5, Y + 0.5), Near);
				if (Dist < BestD)
				{
					BestD = Dist;
					Best = FIntPoint(X, Y);
				}
			}
		}
		return Best;
	}

	/** Whether this map serves the whole test: a river at least ten metres wide between low banks, with waist-deep and deep water by
	 *  it. */
	bool WaterSmokeServes(const colony::Map& Map, const FWaterSmokeShot& River)
	{
		if (!River.bFound || River.Score < 10.0)
		{
			return false;
		}
		const FIntPoint Wade = WaterSmokeCellWithDepth(Map, River.Look, 0.6f, 1.0f, FIntPoint(-1, -1), 0.0f);
		return Wade.X >= 0 && WaterSmokeCellWithDepth(Map, River.Look, 2.0f, 10.0f, FIntPoint(-1, -1), 0.0f).X >= 0;
	}
}

void USmokeTestSubsystem::BuildWaterPhases()
{
	const TSharedRef<FWaterSmokeState> State = MakeShared<FWaterSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Water = [this]() { return GetWorld()->GetSubsystem<USimWaterSubsystem>(); };

	// A camera 1.7 m over the ground at the eye, looking at the water's surface at the look point.
	const auto Frame = [=, this](const FWaterSmokeShot& Shot)
	{
		USimSubsystem* B = Bridge();
		if (!B || !B->GetSim() || !Shot.bFound)
		{
			return;
		}
		const colony::Map& Map = B->GetSim()->map();
		const FVector Eye = B->SimToWorld(static_cast<float>(Shot.Eye.X), static_cast<float>(Shot.Eye.Y), 0) + FVector(0.0, 0.0, 250.0);
		// Looking past the water point at the surface's height, so the camera looks along the water and not down into it.
		const FVector2D Past = Shot.Look + (Shot.Look - Shot.Eye).GetSafeNormal() * 15.0;
		FVector Look = B->SimToWorld(static_cast<float>(Past.X), static_cast<float>(Past.Y), 0);
		const float Surface = Map.waterSurface(colony::CellPos{FMath::FloorToInt32(Shot.Look.X), FMath::FloorToInt32(Shot.Look.Y), 0});
		if (!std::isnan(Surface))
		{
			Look.Z = WaterSmokeOrigin.Z + Surface * 100.0;
		}
		ViewFrom(Eye, (Look - Eye).Rotation());
	};
	// Plants between the camera and the water (and right round the camera) are taken out, so the shot sees the water.
	const auto ClearView = [=, this](const FWaterSmokeShot& Shot)
	{
		USimSubsystem* B = Bridge();
		colony::Sim* Sim = B ? const_cast<colony::Sim*>(B->GetSim()) : nullptr;
		if (!Sim || !Shot.bFound)
		{
			return;
		}
		const FVector2D Dir = (Shot.Look - Shot.Eye).GetSafeNormal();
		const double Length = FVector2D::Distance(Shot.Look, Shot.Eye);
		for (double T = -6.0; T <= Length + 4.0; T += 0.5)
		{
			const FVector2D P = Shot.Eye + Dir * T;
			for (int32 DY = -5; DY <= 5; ++DY)
			{
				for (int32 DX = -5; DX <= 5; ++DX)
				{
					const colony::CellPos C{FMath::FloorToInt32(P.X) + DX, FMath::FloorToInt32(P.Y) + DY, 0};
					if (Sim->map().inBounds(C) && Sim->plants().has(C))
					{
						Sim->plants().remove(C);
					}
				}
			}
		}
	};
	const auto NoteStats = [=, this](const TCHAR* Shot)
	{
		if (USimWaterSubsystem* W = Water())
		{
			const FWaterStats& S = W->GetStats();
			Notes.Add(FString::Printf(TEXT("%s: water %d chunks, %lld triangles, %lld vertices, full build %.1f ms, slowest chunk %.2f ms"), Shot, S.Chunks, S.Triangles, S.Vertices,
				S.FullBuildMs, S.SlowestRebuildMs));
		}
	};

	FPhase Prepare;
	Prepare.Name = TEXT("_prepare");
	Prepare.WarmupSeconds = 8.0f;
	Prepare.MeasureSeconds = 0.5f;
	Prepare.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>();
		if (!B || !Water() || !Overseer)
		{
			Fail(TEXT("USimSubsystem, USimWaterSubsystem or UOverseerSubsystem did not start"));
			return;
		}
		if (!USimWaterSubsystem::WantsSurface())
		{
			Fail(TEXT("water: M_Water missing (run the WaterArt commandlet) or Water.Enable is 0"));
		}
		GEngine->Exec(GetWorld(), TEXT("r.SetRes 1920x1080w"));
		WaterSmokeSet(TEXT("Water.Enable"), 1.0f);
		B->SetWorldOrigin(WaterSmokeOrigin);
		// The first map with a river that serves: which seeds have one changes with the rules the land is made by (on 12-30: 18 before
		// the town pack, 14, 23 and 4 with it, 51 and 39 with the more pack). When none of those does any more, seeds 1 to 40 are tried.
		constexpr uint64 Known[] = {18, 14, 51, 39, 23, 4};
		constexpr int32 KnownCount = UE_ARRAY_COUNT(Known);
		uint64 Used = 0;
		for (int32 Try = 0; Try < KnownCount + 40; ++Try)
		{
			const uint64 Seed = Try < KnownCount ? Known[Try] : static_cast<uint64>(Try - KnownCount + 1);
			FSimStartOptions Options;
			Options.Seed = Seed;
			Options.MapSize = 512;
			Options.Scenario = TEXT("CrashlandedRainforest");
			Options.bWorld = true;
			if (!B->StartSim(Options))
			{
				Fail(TEXT("The game's data did not load"));
				return;
			}
			Used = Seed;
			if (WaterSmokeServes(B->GetSim()->map(), WaterSmokeFindRiver(B->GetSim()->map())))
			{
				break;
			}
		}
		Notes.Add(FString::Printf(TEXT("map seed %llu"), Used));
		B->SetSpeed(0);
		Overseer->EnterOverseerMode();
		B->Submit(colony::SetWeatherCommand{"Clear", 96.0f});
		B->StepOnce();
		WaterSmokeSet(TEXT("Sky.Hour"), 10.5f);
		const colony::Map& Map = B->GetSim()->map();
		State->River = WaterSmokeFindRiver(Map);
		State->Lake = WaterSmokeFindLake(Map);
		if (!State->River.bFound)
		{
			Fail(TEXT("water: no river bank found on any of the maps tried"));
		}
		else
		{
			Notes.Add(FString::Printf(TEXT("river: camera at (%.1f, %.1f) looking at (%.1f, %.1f)"), State->River.Eye.X, State->River.Eye.Y, State->River.Look.X, State->River.Look.Y));
			ClearView(State->River);
		}
		if (State->Lake.bFound)
		{
			Notes.Add(FString::Printf(TEXT("lake: camera at (%.1f, %.1f) looking at (%.1f, %.1f)"), State->Lake.Eye.X, State->Lake.Eye.Y, State->Lake.Look.X, State->Lake.Look.Y));
			ClearView(State->Lake);
		}
		else
		{
			int32 Still = 0, Open = 0;
			for (int32 Y = 0; Y < Map.height(); ++Y)
			{
				for (int32 X = 0; X < Map.width(); ++X)
				{
					Open += WaterSmokeOpen(Map, X, Y) ? 1 : 0;
					Still += WaterSmokeOpen(Map, X, Y) && WaterSmokeSpeed(Map, X, Y) < 0.01f ? 1 : 0;
				}
			}
			Notes.Add(FString::Printf(TEXT("lake: no still lake on this map (%d open water cells, %d of them still); the lake shots show the river"), Open, Still));
		}
		B->StepOnce();
	};
	Phases.Add(Prepare);

	// The old look first, for comparison and the cost without the surface.
	FPhase Before;
	Before.Name = TEXT("river_before");
	Before.WarmupSeconds = 4.0f;
	Before.MeasureSeconds = 5.0f;
	Before.Setup = [=]()
	{
		WaterSmokeSet(TEXT("Water.Enable"), 0.0f);
		Frame(State->River);
	};
	Before.Verify = [=, this]()
	{
		if (Water() && Water()->IsBuilt())
		{
			Fail(TEXT("water: the surface is still drawn with Water.Enable 0"));
		}
	};
	Phases.Add(Before);

	FPhase River;
	River.Name = TEXT("river");
	River.WarmupSeconds = 4.0f;
	River.MeasureSeconds = 5.0f;
	River.Setup = [=]()
	{
		WaterSmokeSet(TEXT("Water.Enable"), 1.0f);
		Frame(State->River);
	};
	River.Verify = [=, this]()
	{
		USimWaterSubsystem* W = Water();
		if (!W || !W->IsBuilt() || W->GetStats().Chunks <= 0 || W->GetStats().Triangles <= 0)
		{
			Fail(TEXT("water: the subsystem built no water chunks"));
		}
		NoteStats(TEXT("river"));
	};
	Phases.Add(River);

	{
		FPhase Lake;
		Lake.Name = TEXT("lake");
		Lake.WarmupSeconds = 3.0f;
		Lake.MeasureSeconds = 3.0f;
		Lake.Setup = [=]() { Frame(State->Lake.bFound ? State->Lake : State->River); };
		Phases.Add(Lake);

		FPhase LakeBefore;
		LakeBefore.Name = TEXT("lake_before");
		LakeBefore.WarmupSeconds = 4.0f;
		LakeBefore.MeasureSeconds = 2.0f;
		LakeBefore.Setup = [=]()
		{
			WaterSmokeSet(TEXT("Water.Enable"), 0.0f);
			Frame(State->Lake.bFound ? State->Lake : State->River);
		};
		Phases.Add(LakeBefore);

		// From above at the river, the surface's flow and shore seen whole.
		FPhase Above;
		Above.Name = TEXT("river_above");
		Above.WarmupSeconds = 4.0f;
		Above.MeasureSeconds = 2.0f;
		Above.Setup = [=, this]()
		{
			WaterSmokeSet(TEXT("Water.Enable"), 1.0f);
			USimSubsystem* B = Bridge();
			if (!B || !State->River.bFound)
			{
				return;
			}
			const FVector Look = B->SimToWorld(static_cast<float>(State->River.Look.X), static_cast<float>(State->River.Look.Y), 0);
			const FVector Eye = B->SimToWorld(static_cast<float>(State->River.Eye.X), static_cast<float>(State->River.Eye.Y), 0) + FVector(0.0, 0.0, 1000.0);
			ViewFrom(Eye, (Look - Eye).Rotation());
		};
		Phases.Add(Above);

		// Close over the shallows at the camera's bank, looking down at 45 degrees: the bed must show through the first
		// 30 to 50 cm and fade towards the channel; the shore line soft, no white outline.
		FPhase Shallows;
		Shallows.Name = TEXT("shallows");
		Shallows.WarmupSeconds = 3.0f;
		Shallows.MeasureSeconds = 2.0f;
		Shallows.Setup = [=, this]()
		{
			USimSubsystem* B = Bridge();
			if (!B || !B->GetSim() || !State->River.bFound)
			{
				return;
			}
			const colony::Map& Map = B->GetSim()->map();
			const FVector2D Dir = (State->River.Look - State->River.Eye).GetSafeNormal();
			FVector2D Edge = State->River.Eye;
			for (int32 Step = 0; Step < 80 && !WaterSmokeOpen(Map, FMath::FloorToInt32(Edge.X), FMath::FloorToInt32(Edge.Y)); ++Step)
			{
				Edge += Dir * 0.5;
			}
			const float Surface = Map.waterTable();
			const FVector2D LookAt = Edge + Dir * 2.0;
			const FVector2D EyeAt = Edge - Dir * 1.5;
			const FVector Look = WaterSmokeOrigin + FVector(LookAt.X * 100.0, LookAt.Y * 100.0, Surface * 100.0);
			const FVector Eye = WaterSmokeOrigin + FVector(EyeAt.X * 100.0, EyeAt.Y * 100.0, Surface * 100.0 + 300.0);
			ViewFrom(Eye, (Look - Eye).Rotation());
		};
		Phases.Add(Shallows);

		// The low river shot again with the ripple texture decoded the other way (RippleUnpack 0, flat: shows the texture needs the unpack), to compare.
		FPhase Strong;
		Strong.Name = TEXT("river_unpack");
		Strong.WarmupSeconds = 2.0f;
		Strong.MeasureSeconds = 1.0f;
		Strong.Setup = [=]()
		{
			if (USimWaterSubsystem* W = Water())
			{
				W->SetWaterParam(TEXT("RippleUnpack"), 0.0f);
			}
			Frame(State->River);
		};
		Strong.Verify = [=]()
		{
			if (USimWaterSubsystem* W = Water())
			{
				W->SetWaterParam(TEXT("RippleUnpack"), 1.0f);
			}
		};
		Phases.Add(Strong);
	}

	// W2: two colonists go to the river (drafted, moved by orders at 3x): one to a waist-deep cell, one to the edge of the
	// deep channel; then the second is taken over and swims, the first wades back and forth. Their pushes must reach the
	// wave simulation and its height field must be written.
	FPhase Walk;
	Walk.Name = TEXT("_walk");
	Walk.WarmupSeconds = 22.0f;
	Walk.MeasureSeconds = 0.5f;
	Walk.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !B->GetSim() || !State->River.bFound)
		{
			return;
		}
		const colony::Map& Map = B->GetSim()->map();
		State->WadeA = WaterSmokeCellWithDepth(Map, State->River.Look, 0.6f, 1.0f, FIntPoint(-1, -1), 0.0f);
		State->WadeB = State->WadeA.X >= 0 ? WaterSmokeCellWithDepth(Map, FVector2D(State->WadeA), 0.55f, 1.05f, State->WadeA, 6.0f) : FIntPoint(-1, -1);
		const FIntPoint DeepCell = WaterSmokeCellWithDepth(Map, State->River.Look, 2.0f, 10.0f, FIntPoint(-1, -1), 0.0f);
		const FIntPoint DeepEdge = DeepCell.X >= 0 ? WaterSmokeCellWithDepth(Map, FVector2D(DeepCell), 0.4f, 1.2f, FIntPoint(-1, -1), 0.0f) : FIntPoint(-1, -1);
		if (State->WadeA.X < 0 || State->WadeB.X < 0 || DeepCell.X < 0 || DeepEdge.X < 0)
		{
			Fail(TEXT("water: no waist-deep or deep cells near the river shot"));
			return;
		}
		State->Deep = FVector2D(DeepCell.X + 0.5, DeepCell.Y + 0.5);
		Notes.Add(FString::Printf(TEXT("wade (%d, %d) <-> (%d, %d), %.2f m deep; swim at (%.1f, %.1f), %.2f m deep"), State->WadeA.X, State->WadeA.Y, State->WadeB.X, State->WadeB.Y,
			WaterSmokeDepth(Map, State->WadeA.X, State->WadeA.Y), State->Deep.X, State->Deep.Y, WaterSmokeDepth(Map, DeepCell.X, DeepCell.Y)));
		for (const colony::ThingView& View : B->GetCurrentSnapshot().things)
		{
			if (View.category == colony::ThingCategory::Pawn && !View.dead && !View.downed)
			{
				if (State->Wader == colony::kNoEntity)
				{
					State->Wader = View.id;
				}
				else if (State->Swimmer == colony::kNoEntity)
				{
					State->Swimmer = View.id;
				}
			}
		}
		if (State->Swimmer == colony::kNoEntity)
		{
			Fail(TEXT("water: fewer than two colonists"));
			return;
		}
		// They start on the bank: how far from the landing the river runs is the map's business, not this test's.
		colony::Sim* const Sim = const_cast<colony::Sim*>(B->GetSim());
		const int32 BankX = FMath::FloorToInt32(State->River.Eye.X);
		const int32 BankY = FMath::FloorToInt32(State->River.Eye.Y);
		int32 Beside = 0;
		for (const colony::Entity Who : {State->Wader, State->Swimmer})
		{
			colony::Position* const At = Sim->things().registry().try_get<colony::Position>(Who);
			for (; At && Beside < 6; ++Beside)
			{
				if (Map.walkable(colony::CellPos{BankX + Beside, BankY, 0}))
				{
					At->x = BankX + Beside + 0.5f;
					At->y = BankY + 0.5f;
					++Beside;
					break;
				}
			}
		}
		B->Submit(colony::DraftCommand{State->Wader, true});
		B->Submit(colony::DraftCommand{State->Swimmer, true});
		B->Submit(colony::MoveOrderCommand{State->Wader, colony::CellPos{State->WadeA.X, State->WadeA.Y, 0}});
		B->Submit(colony::MoveOrderCommand{State->Swimmer, colony::CellPos{DeepEdge.X, DeepEdge.Y, 0}});
		B->SetSpeed(3);
	};
	Phases.Add(Walk);

	FPhase Wake;
	Wake.Name = TEXT("river_wake");
	Wake.WarmupSeconds = 9.0f;
	Wake.MeasureSeconds = 4.0f;
	Wake.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !B->GetSim() || State->Swimmer == colony::kNoEntity)
		{
			return;
		}
		B->SetSpeed(1);
		B->Submit(colony::ControlPawnCommand{State->Swimmer});
		B->Submit(colony::MoveOrderCommand{State->Wader, colony::CellPos{State->WadeB.X, State->WadeB.Y, 0}});
		State->StepsAtStart = Water() ? Water()->GetWaveSteps() : 0;
		const colony::ThingView* W = B->GetCurrentSnapshot().find(State->Wader);
		const FVector2D At = W ? FVector2D(W->x, W->y) : FVector2D(State->WadeA);
		const FVector2D Mid = (At + State->Deep) * 0.5;
		const FVector2D Back = (State->River.Eye - Mid).GetSafeNormal();
		const FVector Look = B->SimToWorld(static_cast<float>(Mid.X), static_cast<float>(Mid.Y), 0);
		const FVector Eye = B->SimToWorld(static_cast<float>(Mid.X + Back.X * 6.0), static_cast<float>(Mid.Y + Back.Y * 6.0), 0) + FVector(0.0, 0.0, 400.0);
		ViewFrom(Eye, (FVector(Look.X, Look.Y, WaterSmokeOrigin.Z + B->GetSim()->map().waterTable() * 100.0) - Eye).Rotation());
	};
	Wake.OnFrame = [=, this]()
	{
		USimSubsystem* B = Bridge();
		USimWaterSubsystem* Wt = Water();
		if (!B || !B->GetSim() || !Wt)
		{
			return;
		}
		State->MaxPushes = FMath::Max(State->MaxPushes, Wt->GetWavePushes());
		const colony::Snapshot& Snap = B->GetCurrentSnapshot();
		if (const colony::ThingView* S = Snap.find(State->Swimmer))
		{
			State->bSwimmerSwam |= S->swimming;
			// Swim a slow circle round the deep point.
			const double T = GetWorld()->GetTimeSeconds() * 0.35;
			const FVector2D Target = State->Deep + FVector2D(FMath::Cos(T), FMath::Sin(T)) * 2.5;
			B->Submit(colony::DirectMoveCommand{State->Swimmer, static_cast<float>(Target.X), static_cast<float>(Target.Y)});
		}
		if (const colony::ThingView* W = Snap.find(State->Wader))
		{
			State->bWaderInWater |= W->waterDepth > 0.3f;
			// Back and forth between the two cells.
			const FIntPoint Goal = FVector2D::Distance(FVector2D(W->x, W->y), FVector2D(State->WadeB) + 0.5) < 1.0 ? State->WadeA
				: (FVector2D::Distance(FVector2D(W->x, W->y), FVector2D(State->WadeA) + 0.5) < 1.0 ? State->WadeB : FIntPoint(-1, -1));
			if (Goal.X >= 0)
			{
				B->Submit(colony::MoveOrderCommand{State->Wader, colony::CellPos{Goal.X, Goal.Y, 0}});
			}
		}
	};
	Wake.Verify = [=, this]()
	{
		USimWaterSubsystem* Wt = Water();
		if (!Wt || !Wt->GetWaveTarget())
		{
			Fail(TEXT("water: no wave simulation running (Water.Ripples 1)"));
			return;
		}
		const int64 Steps = Wt->GetWaveSteps() - State->StepsAtStart;
		// Read the newest height field back: bodies must have made waves.
		float MaxAbs = 0.0f;
		TArray<FFloat16Color> Pixels;
		if (FTextureRenderTargetResource* Res = Wt->GetWaveTarget()->GameThread_GetRenderTargetResource(); Res && Res->ReadFloat16Pixels(Pixels))
		{
			for (const FFloat16Color& P : Pixels)
			{
				MaxAbs = FMath::Max(MaxAbs, FMath::Abs(P.R.GetFloat() - P.G.GetFloat()));
			}
		}
		Notes.Add(FString::Printf(TEXT("waves: %lld steps this phase, up to %d bodies pushing, %lld entries, height field max |h| %.4f (%d pixels read); wader in water %d, swimmer swam %d"), Steps,
			State->MaxPushes, Wt->GetWaveEntries(), MaxAbs, Pixels.Num(), State->bWaderInWater ? 1 : 0, State->bSwimmerSwam ? 1 : 0));
		if (Steps <= 0 || State->MaxPushes <= 0 || MaxAbs <= 1.0e-4f)
		{
			Fail(TEXT("water: bodies in the water made no waves"));
		}
		if (!State->bWaderInWater || !State->bSwimmerSwam)
		{
			Fail(TEXT("water: the wader did not wade or the swimmer did not swim"));
		}
	};
	Phases.Add(Wake);

	// The same with the open-water mask off (to tell a broken mask from no waves).
	FPhase NoMask;
	NoMask.Name = TEXT("_wake_nomask");
	NoMask.WarmupSeconds = 2.0f;
	NoMask.MeasureSeconds = 1.0f;
	NoMask.Setup = [=]() { WaterSmokeSet(TEXT("Water.RippleMask"), 0.0f); };
	NoMask.OnFrame = Wake.OnFrame;
	NoMask.Verify = [=, this]()
	{
		WaterSmokeSet(TEXT("Water.RippleMask"), 1.0f);
		USimWaterSubsystem* Wt = Water();
		float MaxAbs = 0.0f;
		TArray<FFloat16Color> Pixels;
		if (FTextureRenderTargetResource* Res = Wt && Wt->GetWaveTarget() ? Wt->GetWaveTarget()->GameThread_GetRenderTargetResource() : nullptr; Res && Res->ReadFloat16Pixels(Pixels))
		{
			for (const FFloat16Color& P : Pixels)
			{
				MaxAbs = FMath::Max(MaxAbs, FMath::Abs(P.R.GetFloat() - P.G.GetFloat()));
			}
		}
		Notes.Add(FString::Printf(TEXT("waves without the mask: max |h| %.4f (%d pixels read)"), MaxAbs, Pixels.Num()));
	};
	Phases.Add(NoMask);

	// The same moment with the wave simulation off, for the cost.
	FPhase NoWake;
	NoWake.Name = TEXT("river_wake_off");
	NoWake.WarmupSeconds = 2.0f;
	NoWake.MeasureSeconds = 3.0f;
	NoWake.Setup = [=]() { WaterSmokeSet(TEXT("Water.Ripples"), 0.0f); };
	NoWake.OnFrame = Wake.OnFrame;
	Phases.Add(NoWake);

	FPhase AllOff;
	AllOff.Name = TEXT("river_wake_nowater");
	AllOff.WarmupSeconds = 3.0f;
	AllOff.MeasureSeconds = 3.0f;
	AllOff.Setup = [=]() { WaterSmokeSet(TEXT("Water.Enable"), 0.0f); };
	AllOff.OnFrame = Wake.OnFrame;
	Phases.Add(AllOff);
}
