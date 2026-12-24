// Smoke test `walls` (sneed 2026-12-14, docs/design/wall-kits.md): the photoreal wall kits. On a flat map at mid
// morning, every kit gets the same little set of walls: a 4 m run, a 3 m run off its east end (an L corner), a 2 m
// T off the middle of the long run (going north, away from the camera) and a lone 1 m wall in front. Pictures of each
// from the front, three-quarter above and close on the lone wall's toothed end; then shots and a blast into the long
// runs of sandstone, planks, logs and steel, and close pictures of the holes (the struck pieces drawn broken, the
// rest staying the kit's pieces). Frames go to Saved/Smoke/walls/.
#include "SmokeTest.h"

#include "HAL/IConsoleManager.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

#include "SimSubsystem.h"
#include "WallHoleSubsystem.h"
#include "WallKitSubsystem.h"
#include "WreckSubsystem.h"

#include "ColonySim/Combat.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

namespace
{
	const FVector WallSmokeOrigin(-760000.0, -560000.0, 0.0);
	constexpr int32 WallSmokeRow = 50;
	constexpr int32 WallSmokeShots = 20;

	struct FWallSmokeKit
	{
		const TCHAR* Name;  // for the pictures
		const TCHAR* Def;
		const TCHAR* Stuff;
		bool bShoot;
	};

	const FWallSmokeKit WallSmokeKits[] = {
		{TEXT("sandstone"), TEXT("Wall"), TEXT("BlocksSandstone"), true},
		{TEXT("granite"), TEXT("Wall"), TEXT("BlocksGranite"), false},
		{TEXT("limestone"), TEXT("Wall"), TEXT("BlocksLimestone"), false},
		{TEXT("marble"), TEXT("Wall"), TEXT("BlocksMarble"), false},
		{TEXT("slate"), TEXT("Wall"), TEXT("BlocksSlate"), false},
		{TEXT("planks"), TEXT("Wall"), TEXT("WoodLog"), true},
		{TEXT("logs"), TEXT("LogWall"), TEXT("WoodLog"), true},
		{TEXT("steel"), TEXT("Wall"), TEXT("Steel"), true},
	};
	constexpr int32 WallSmokeCount = static_cast<int32>(UE_ARRAY_COUNT(WallSmokeKits));

	/** The west end of kit I's long run. */
	int32 WallSmokeX(int32 I)
	{
		return 4 + I * 11;
	}

	struct FWallSmokeState
	{
		TArray<colony::Entity> Middles;  // per kit that is shot: the second cell of its long run
		int32 ShotsFired = 0;
		int32 HiddenAfterShots = 0;
	};

	void WallSmokeSet(const TCHAR* Name, float Value)
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			Var->Set(Value, ECVF_SetByCode);
		}
	}
}

void USmokeTestSubsystem::BuildWallsPhases()
{
	const TSharedRef<FWallSmokeState> State = MakeShared<FWallSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto SimOf = [=, this]() { USimSubsystem* B = Bridge(); return B ? const_cast<colony::Sim*>(B->GetSim()) : nullptr; };
	const auto KitLayer = [this]() { return GetWorld()->GetSubsystem<UWallKitSubsystem>(); };
	TimeoutSeconds = FMath::Max(TimeoutSeconds, 300.0);
	// Looking north at a point (sim metres) from `Back` cm south, `Height` cm up, `Side` cm east.
	const auto Look = [=, this](float AtX, float AtY, float AtZ, float Back, float Height, float Side)
	{
		USimSubsystem* B = Bridge();
		const FVector Mid = B->SimToWorld(AtX, AtY, 0) + FVector(0.0, 0.0, AtZ * 100.0f);
		const FVector From = Mid + FVector(Side, -Back, Height);
		ViewFrom(From, (Mid - From).Rotation());
	};

	FPhase Build;
	Build.Name = TEXT("walls_all");
	Build.WarmupSeconds = 10.0f;  // every kit chunk laid even at a few frames a second
	Build.MeasureSeconds = 0.5f;
	Build.ScreenshotAt = 0.1f;
	Build.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B)
		{
			Fail(TEXT("USimSubsystem did not start"));
			return;
		}
		if (UWreckSubsystem* W = GetWorld()->GetSubsystem<UWreckSubsystem>())
		{
			W->ClearForTest();
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 96;
		Options.bFlatMap = true;
		B->SetWorldOrigin(WallSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		WallSmokeSet(TEXT("Sky.Hour"), 9.5f);
		WallSmokeSet(TEXT("Sky.DayOfYear"), 22.5f);
		colony::Sim* Sim = SimOf();
		for (int32 Y = 0; Y < Options.MapSize; ++Y)
		{
			for (int32 X = 0; X < Options.MapSize; ++X)
			{
				const colony::CellPos C{X, Y, 0};
				if (Sim->plants().has(C))
				{
					Sim->plants().remove(C);
				}
			}
		}
		State->Middles.Reset();
		for (int32 I = 0; I < WallSmokeCount; ++I)
		{
			const FWallSmokeKit& Kit = WallSmokeKits[I];
			const colony::DefId Stuff = Sim->defs().idOf("Things", TCHAR_TO_UTF8(Kit.Stuff));
			const int32 X0 = WallSmokeX(I);
			TArray<FIntPoint> Cells;
			for (int32 K = 0; K < 4; ++K)
			{
				Cells.Add(FIntPoint(X0 + K, WallSmokeRow));          // the long run
			}
			for (int32 K = 1; K <= 2; ++K)
			{
				Cells.Add(FIntPoint(X0 + 3, WallSmokeRow + K));      // the L's short run, north off the east end
				Cells.Add(FIntPoint(X0 + 1, WallSmokeRow + K));      // the T, north off the middle
			}
			Cells.Add(FIntPoint(X0 + 6, WallSmokeRow - 3));          // the lone wall
			for (const FIntPoint& Cell : Cells)
			{
				const colony::Entity Thing = Sim->things().spawn(TCHAR_TO_UTF8(Kit.Def), colony::CellPos{Cell.X, Cell.Y, 0}, 1, colony::Rot4::South);
				if (Thing == colony::kNoEntity)
				{
					Notes.Add(FString::Printf(TEXT("walls: could not spawn %s at %d,%d"), Kit.Def, Cell.X, Cell.Y));
					continue;
				}
				if (Stuff.valid())
				{
					Sim->things().registry().emplace_or_replace<colony::BuiltOf>(Thing, colony::BuiltOf{Stuff});
					if (colony::HitPoints* Hp = Sim->things().registry().try_get<colony::HitPoints>(Thing))
					{
						const double Factor = Sim->defs().get(Stuff).number("stuffProps.statFactors.MaxHitPoints", 1.0);
						Hp->max = FMath::Max(1, FMath::RoundToInt32(static_cast<float>(Hp->max) * static_cast<float>(Factor)));
						Hp->current = Hp->max;
					}
				}
				if (Kit.bShoot && Cell == FIntPoint(X0 + 2, WallSmokeRow))
				{
					State->Middles.Add(Thing);
				}
			}
		}
		B->SetSpeed(1);
		Look(48.0f, static_cast<float>(WallSmokeRow), 1.5f, 5200.0f, 2600.0f, 0.0f);
	};
	Build.Verify = [=, this]()
	{
		const UWallKitSubsystem* K = KitLayer();
		if (!K)
		{
			Fail(TEXT("walls: no UWallKitSubsystem"));
			return;
		}
		const FWallKitStats& S = K->GetStats();
		Notes.Add(FString::Printf(TEXT("walls_all: %d kits on this PC, %d walls laid from kits, %d pieces, %d components"), S.Kits, S.Walls, S.Pieces, S.Components));
		PhaseNumbers.Add(TEXT("walls_kits"), S.Kits);
		PhaseNumbers.Add(TEXT("walls_laid"), S.Walls);
		PhaseNumbers.Add(TEXT("walls_pieces"), S.Pieces);
		if (S.Kits < WallSmokeCount)
		{
			Fail(FString::Printf(TEXT("walls: only %d of %d kits have their meshes imported"), S.Kits, WallSmokeCount));
		}
		if (S.Walls < S.Kits * 9)
		{
			Fail(FString::Printf(TEXT("walls: only %d walls laid from kits (want %d)"), S.Walls, S.Kits * 9));
		}
	};
	Phases.Add(MoveTemp(Build));

	// Each kit: front, three-quarter from above (the corner and the T from behind the run) and the lone wall's end.
	for (int32 I = 0; I < WallSmokeCount; ++I)
	{
		const float X0 = static_cast<float>(WallSmokeX(I));
		const float Row = static_cast<float>(WallSmokeRow);
		struct FView
		{
			const TCHAR* Suffix;
			float AtX, AtY, AtZ, Back, Height, Side;
		};
		const FView Views[] = {
			{TEXT("front"), X0 + 2.0f, Row + 0.5f, 1.5f, 750.0f, 40.0f, 0.0f},
			{TEXT("above"), X0 + 3.0f, Row + 1.5f, 1.2f, 900.0f, 650.0f, 650.0f},
			{TEXT("corner"), X0 + 4.0f, Row + 0.5f, 1.5f, 260.0f, 10.0f, 230.0f},
			{TEXT("lone"), X0 + 6.5f, Row - 2.5f, 1.4f, 230.0f, 20.0f, 180.0f},
			{TEXT("close"), X0 + 1.4f, Row + 0.4f, 1.3f, 95.0f, 0.0f, 25.0f},
		};
		for (const FView& V : Views)
		{
			FPhase P;
			P.Name = FString::Printf(TEXT("walls_%s_%s"), WallSmokeKits[I].Name, V.Suffix);
			P.WarmupSeconds = 0.6f;
			P.MeasureSeconds = 0.3f;
			P.ScreenshotAt = 0.1f;
			const FView Copy = V;
			P.Setup = [=, this]() { Look(Copy.AtX, Copy.AtY, Copy.AtZ, Copy.Back, Copy.Height, Copy.Side); };
			Phases.Add(MoveTemp(P));
		}
	}

	// Shots into the shot kits' long runs, four a frame, then a blast in front of each.
	FPhase Shots;
	Shots.Name = TEXT("walls_shots");
	Shots.WarmupSeconds = 0.0f;
	// Long enough at a few frames a second (a busy PC: 5 fps seen on 19 Dec) for every shot, the cut pieces built on
	// worker threads and the walls drawn; the checks are on what got drawn, not on time.
	Shots.MeasureSeconds = 14.0f;
	Shots.ScreenshotAt = 13.8f;
	Shots.Setup = [=, this]()
	{
		State->ShotsFired = 0;
		Look(40.0f, static_cast<float>(WallSmokeRow), 1.5f, 3600.0f, 1200.0f, 0.0f);
	};
	Shots.OnFrame = [=, this]()
	{
		colony::Sim* Sim = SimOf();
		if (!Sim || State->ShotsFired >= WallSmokeShots)
		{
			return;
		}
		for (int32 Burst = 0; Burst < 4 && State->ShotsFired < WallSmokeShots; ++Burst, ++State->ShotsFired)
		{
			FRandomStream Rand(2000 + State->ShotsFired);
			entt::registry& Reg = Sim->things().registry();
			for (const colony::Entity Wall : State->Middles)
			{
				const colony::HitPoints* Hp = Reg.valid(Wall) ? Reg.try_get<colony::HitPoints>(Wall) : nullptr;
				const colony::Position* At = Reg.valid(Wall) ? Reg.try_get<colony::Position>(Wall) : nullptr;
				if (!Hp || !At)
				{
					continue;
				}
				colony::TraceHit Hit;
				Hit.kind = colony::ProjectileHitKind::Building;
				Hit.thing = Wall;
				Hit.x = At->x + Rand.FRandRange(-0.3f, 0.25f);
				Hit.y = At->y - 0.125f;
				Hit.z = Sim->map().heightAt(At->x, At->y) + Rand.FRandRange(0.8f, 1.9f);
				Sim->combat().damageStruck(Hit, static_cast<float>(Hp->max) * 0.04f, false);
			}
		}
	};
	Shots.Verify = [=, this]()
	{
		const UWallKitSubsystem* K = KitLayer();
		const UWallHoleSubsystem* H = GetWorld()->GetSubsystem<UWallHoleSubsystem>();
		if (!K || !H)
		{
			return;
		}
		Notes.Add(FString::Printf(TEXT("walls_shots: %d kit pieces drawn broken, %d walls drawn from cut pieces, %d cut pieces gone, %d wall kits cut"), K->GetStats().Hidden,
			H->GetStats().Walls, H->GetStats().PiecesGone, H->GetStats().KitsMade));
		PhaseNumbers.Add(TEXT("walls_hidden"), K->GetStats().Hidden);
		State->HiddenAfterShots = K->GetStats().Hidden;
		if (K->GetStats().Hidden == 0)
		{
			Fail(TEXT("walls: the shots broke no kit pieces"));
		}
	};
	Phases.Add(MoveTemp(Shots));

	FPhase Blast;
	Blast.Name = TEXT("walls_blast");
	Blast.WarmupSeconds = 0.0f;
	Blast.MeasureSeconds = 8.0f;
	Blast.ScreenshotAt = 7.8f;
	Blast.Setup = [=, this]()
	{
		colony::Sim* Sim = SimOf();
		if (!Sim)
		{
			return;
		}
		entt::registry& Reg = Sim->things().registry();
		uint64 Seed = 11;
		for (const colony::Entity Wall : State->Middles)
		{
			const colony::Position* At = Reg.valid(Wall) ? Reg.try_get<colony::Position>(Wall) : nullptr;
			if (!At)
			{
				continue;
			}
			colony::Explosion Ex;
			Ex.x = At->x + 0.4f;
			Ex.y = At->y - 1.2f;
			Ex.z = Sim->map().heightAt(Ex.x, Ex.y) + 0.9f;
			Ex.radius = 2.5f;
			Ex.damage = 14.0f;
			Ex.damageType = Sim->defs().idOf("DamageTypes", "Bomb");
			Ex.seed = ++Seed;
			Sim->combat().explode(Ex);
		}
	};
	Blast.Verify = [=, this]()
	{
		const UWallKitSubsystem* K = KitLayer();
		if (K && K->GetStats().Hidden <= State->HiddenAfterShots)
		{
			Notes.Add(TEXT("walls_blast: the blasts broke no more kit pieces"));
		}
	};
	Phases.Add(MoveTemp(Blast));

	for (int32 I = 0; I < WallSmokeCount; ++I)
	{
		if (!WallSmokeKits[I].bShoot)
		{
			continue;
		}
		const float X = static_cast<float>(WallSmokeX(I)) + 2.5f;
		for (int32 Side = 0; Side < 2; ++Side)
		{
			FPhase P;
			P.Name = FString::Printf(TEXT("walls_holes_%s_%s"), WallSmokeKits[I].Name, Side == 0 ? TEXT("front") : TEXT("back"));
			P.WarmupSeconds = 0.6f;
			P.MeasureSeconds = 0.3f;
			P.ScreenshotAt = 0.1f;
			const float Back = Side == 0 ? 360.0f : -360.0f;
			P.Setup = [=, this]() { Look(X, static_cast<float>(WallSmokeRow) + 0.5f, 1.4f, Back, 40.0f, 0.0f); };
			Phases.Add(MoveTemp(P));
		}
	}
}
