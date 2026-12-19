// Smoke test `holes` (sneed 2026-12-14, docs/design/wall-holes.md): holes and chunks shot and blown out of walls. Four short
// walls on a flat noon map, one of each way a wall is built (granite blocks, wooden planks on studs, steel plates on studs,
// an ancient concrete wall with steel bars); a burst of shots into the middle of each, then a blast in front of each,
// pictures from the front, close up and from behind, then each mended half way (the newest holes close first). Frames
// go to Saved/Smoke/holes/.
#include "SmokeTest.h"

#include "HAL/IConsoleManager.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

#include "BlastFxSubsystem.h"
#include "SimSubsystem.h"
#include "WallHoleSubsystem.h"
#include "WreckSubsystem.h"

#include "ColonySim/Combat.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Holes.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

namespace
{
	const FVector HoleSmokeOrigin(-720000.0, -520000.0, 0.0);
	constexpr int32 HoleSmokeShots = 24;
	constexpr int32 HoleSmokeRow = 40;

	struct FHoleSmokeWall
	{
		const TCHAR* Def;
		const TCHAR* Stuff;
		int32 X;  // the first of its three cells
	};

	const FHoleSmokeWall HoleSmokeWalls[] = {
		{TEXT("Wall"), TEXT("BlocksGranite"), 10},
		{TEXT("Wall"), TEXT("WoodLog"), 17},
		{TEXT("Wall"), TEXT("Steel"), 24},
		{TEXT("AncientWall"), TEXT(""), 31},
	};

	struct FHoleSmokeState
	{
		TArray<colony::Entity> Middles;
		int32 ShotsFired = 0;
		int32 Frame = 0;
		float Age = 0.0f;
		int64 ChunksBefore = 0;
		int32 GoneAfterHits = 0;
	};

	void HoleSmokeSet(const TCHAR* Name, float Value)
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			Var->Set(Value, ECVF_SetByCode);
		}
	}
}

void USmokeTestSubsystem::BuildHolesPhases()
{
	const TSharedRef<FHoleSmokeState> State = MakeShared<FHoleSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto SimOf = [=, this]() { USimSubsystem* B = Bridge(); return B ? const_cast<colony::Sim*>(B->GetSim()) : nullptr; };
	const auto Holes = [this]() { return GetWorld()->GetSubsystem<UWallHoleSubsystem>(); };
	TimeoutSeconds = FMath::Max(TimeoutSeconds, 240.0);
	const auto Shot = [this](const FString& Name) {
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Smoke/holes") / (Name + TEXT(".png")), false, false);
	};
	// Looking at the walls' south faces from the south, a little above.
	const auto LookFront = [=, this](float Distance, float Height, float AtX)
	{
		USimSubsystem* B = Bridge();
		const FVector Mid = B->SimToWorld(AtX, static_cast<float>(HoleSmokeRow) + 0.5f, 0) + FVector(0.0, 0.0, 140.0);
		const FVector From = Mid + FVector(0.0, -Distance, Height);
		ViewFrom(From, (Mid - From).Rotation());
	};

	FPhase Before;
	Before.Name = TEXT("holes_before");
	Before.WarmupSeconds = 3.0f;
	Before.MeasureSeconds = 0.5f;
	Before.ScreenshotAt = 0.1f;
	Before.Setup = [=, this]()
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
		Options.MapSize = 64;
		Options.bFlatMap = true;
		B->SetWorldOrigin(HoleSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		HoleSmokeSet(TEXT("Sky.Hour"), 10.5f);
		HoleSmokeSet(TEXT("Sky.DayOfYear"), 22.5f);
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
		for (const FHoleSmokeWall& Wall : HoleSmokeWalls)
		{
			const colony::DefId Stuff = *Wall.Stuff ? Sim->defs().idOf("Things", TCHAR_TO_UTF8(Wall.Stuff)) : colony::DefId{};
			for (int32 K = 0; K < 3; ++K)
			{
				const colony::Entity Thing = Sim->things().spawn(TCHAR_TO_UTF8(Wall.Def), colony::CellPos{Wall.X + K, HoleSmokeRow, 0}, 1, colony::Rot4::South);
				if (Thing == colony::kNoEntity)
				{
					Notes.Add(FString::Printf(TEXT("holes: could not spawn %s"), Wall.Def));
					continue;
				}
				if (Stuff.valid())
				{
					Sim->things().registry().emplace_or_replace<colony::BuiltOf>(Thing, colony::BuiltOf{Stuff});
					// Its hit points as made of that stuff.
					if (colony::HitPoints* Hp = Sim->things().registry().try_get<colony::HitPoints>(Thing))
					{
						const double Factor = Sim->defs().get(Stuff).number("stuffProps.statFactors.MaxHitPoints", 1.0);
						Hp->max = FMath::Max(1, FMath::RoundToInt32(static_cast<float>(Hp->max) * static_cast<float>(Factor)));
						Hp->current = Hp->max;
					}
				}
				if (K == 1)
				{
					State->Middles.Add(Thing);
				}
			}
		}
		B->SetSpeed(1);
		LookFront(1700.0f, 520.0f, 23.0f);
	};
	Phases.Add(MoveTemp(Before));

	// A burst of shots into each middle wall, one a frame.
	FPhase Shots;
	Shots.Name = TEXT("holes_shots");
	Shots.WarmupSeconds = 0.0f;
	// Long enough at a few frames a second (the PC busy with a game: 5 fps on 19 Dec) for every shot, the kits built on
	// worker threads and the walls drawn; the checks are on what got drawn, not on time.
	Shots.MeasureSeconds = 14.0f;
	Shots.ScreenshotAt = 13.8f;
	Shots.Setup = [=, this]()
	{
		State->ShotsFired = 0;
		if (const UWallHoleSubsystem* H = Holes())
		{
			State->ChunksBefore = H->GetStats().ChunksMade;
		}
	};
	Shots.OnFrame = [=, this]()
	{
		colony::Sim* Sim = SimOf();
		if (!Sim || State->ShotsFired >= HoleSmokeShots)
		{
			return;
		}
		for (int32 Burst = 0; Burst < 4 && State->ShotsFired < HoleSmokeShots; ++Burst, ++State->ShotsFired)
		{
			FRandomStream Rand(1000 + State->ShotsFired);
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
				// A tight group a little left of the middle of the south face, chest high.
				Hit.x = At->x + Rand.FRandRange(-0.25f, 0.2f);
				Hit.y = At->y - 0.25f;
				Hit.z = Sim->map().heightAt(At->x, At->y) + Rand.FRandRange(0.9f, 1.8f);
				// Each takes about 2% of the wall's hit points (half of it, as a bullet does to buildings).
				Sim->combat().damageStruck(Hit, static_cast<float>(Hp->max) * 0.04f, false);
			}
		}
	};
	Shots.Verify = [=, this]()
	{
		const UWallHoleSubsystem* H = Holes();
		if (!H)
		{
			Fail(TEXT("holes: no UWallHoleSubsystem"));
			return;
		}
		const FWallHoleStats& S = H->GetStats();
		Notes.Add(FString::Printf(TEXT("holes_shots: %d walls drawn from pieces, %d pieces gone, %lld chunks thrown, %d kits made, %d bar runs"), S.Walls,
			S.PiecesGone, S.ChunksMade - State->ChunksBefore, S.KitsMade, S.BarRuns));
		PhaseNumbers.Add(TEXT("holes_walls"), S.Walls);
		PhaseNumbers.Add(TEXT("holes_pieces_gone"), S.PiecesGone);
		State->GoneAfterHits = S.PiecesGone;
		if (S.Walls < 3)
		{
			Fail(FString::Printf(TEXT("holes: only %d of 4 shot walls are drawn from their pieces"), S.Walls));
		}
		if (S.PiecesGone == 0)
		{
			Fail(TEXT("holes: the shots knocked nothing out"));
		}
		if (S.ChunksMade == State->ChunksBefore)
		{
			Fail(TEXT("holes: no chunks flew"));
		}
	};
	Phases.Add(MoveTemp(Shots));

	FPhase HolesBlast;
	HolesBlast.Name = TEXT("holes_blast");
	HolesBlast.WarmupSeconds = 0.0f;
	HolesBlast.MeasureSeconds = 6.0f;
	HolesBlast.ScreenshotAt = 5.8f;
	HolesBlast.Setup = [=, this]()
	{
		colony::Sim* Sim = SimOf();
		State->Frame = 0;
		State->Age = 0.0f;
		if (!Sim)
		{
			return;
		}
		entt::registry& Reg = Sim->things().registry();
		uint64 Seed = 7;
		for (const colony::Entity Wall : State->Middles)
		{
			const colony::Position* At = Reg.valid(Wall) ? Reg.try_get<colony::Position>(Wall) : nullptr;
			const colony::HitPoints* Hp = Reg.valid(Wall) ? Reg.try_get<colony::HitPoints>(Wall) : nullptr;
			if (!At || !Hp)
			{
				continue;
			}
			// A grenade bursting a metre in front of the right half, waist high.
			colony::Explosion Ex;
			Ex.x = At->x + 0.3f;
			Ex.y = At->y - 1.3f;
			Ex.z = Sim->map().heightAt(Ex.x, Ex.y) + 0.9f;
			Ex.radius = 2.5f;
			// Bombs hit walls 24x (building 2, impassable 2, wall 2, blast bonus 3): 14 would be 336 and wreck the wall
			// outright (PC test at a4104efb), so this one takes about a third of what it has left, and the repair phase
			// still has a holed wall to mend.
			Ex.damage = FMath::Clamp(static_cast<float>(Hp->current) * 0.35f / 24.0f, 1.0f, 14.0f);
			Ex.damageType = Sim->defs().idOf("DamageTypes", "Bomb");
			Ex.seed = ++Seed;
			Sim->combat().explode(Ex);
		}
	};
	HolesBlast.OnFrame = [=, this]()
	{
		State->Age += GetWorld()->GetDeltaSeconds();
		static const float FrameAt[] = {0.15f, 0.5f, 1.2f, 2.5f};
		if (State->Frame < static_cast<int32>(UE_ARRAY_COUNT(FrameAt)) && State->Age >= FrameAt[State->Frame])
		{
			Shot(FString::Printf(TEXT("holes_blast_t%d"), State->Frame));
			++State->Frame;
		}
	};
	HolesBlast.Verify = [=, this]()
	{
		const UWallHoleSubsystem* H = Holes();
		if (!H)
		{
			return;
		}
		const FWallHoleStats& S = H->GetStats();
		Notes.Add(FString::Printf(TEXT("holes_blast: %d walls, %d pieces gone, %d chunks lying, %lld loose lumps fell, %d bar runs"), S.Walls, S.PiecesGone,
			S.ChunksLying, S.IslandsFallen, S.BarRuns));
		if (S.PiecesGone <= State->GoneAfterHits)
		{
			Fail(TEXT("holes: the blasts knocked nothing more out"));
		}
		State->GoneAfterHits = S.PiecesGone;
	};
	Phases.Add(MoveTemp(HolesBlast));

	// Close up on each wall, and from behind (where the shots and the blast came out).
	const float Xs[] = {11.5f, 18.5f, 25.5f, 32.5f};
	const TCHAR* Names[] = {TEXT("granite"), TEXT("wood"), TEXT("steel"), TEXT("concrete")};
	for (int32 I = 0; I < 4; ++I)
	{
		FPhase Close;
		Close.Name = FString::Printf(TEXT("holes_close_%s"), Names[I]);
		Close.WarmupSeconds = 0.6f;
		Close.MeasureSeconds = 0.3f;
		Close.ScreenshotAt = 0.1f;
		const float X = Xs[I];
		Close.Setup = [=, this]() { LookFront(420.0f, 60.0f, X); };
		Phases.Add(MoveTemp(Close));
	}
	FPhase Behind;
	Behind.Name = TEXT("holes_behind");
	Behind.WarmupSeconds = 0.6f;
	Behind.MeasureSeconds = 0.3f;
	Behind.ScreenshotAt = 0.1f;
	Behind.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		const FVector Mid = B->SimToWorld(23.0f, static_cast<float>(HoleSmokeRow) + 0.5f, 0) + FVector(0.0, 0.0, 140.0);
		const FVector From = Mid + FVector(0.0, 1500.0, 450.0);
		ViewFrom(From, (Mid - From).Rotation());
	};
	Phases.Add(MoveTemp(Behind));

	// Mended half way: the newest holes (the blast's) close first, the chunks go back.
	FPhase Repair;
	Repair.Name = TEXT("holes_repair");
	Repair.WarmupSeconds = 1.5f;
	Repair.MeasureSeconds = 0.5f;
	Repair.ScreenshotAt = 0.2f;
	Repair.Setup = [=, this]()
	{
		colony::Sim* Sim = SimOf();
		LookFront(1700.0f, 520.0f, 23.0f);
		if (!Sim)
		{
			return;
		}
		if (const UWallHoleSubsystem* H = Holes())
		{
			State->GoneAfterHits = H->GetStats().PiecesGone;
		}
		entt::registry& Reg = Sim->things().registry();
		for (const colony::Entity Wall : State->Middles)
		{
			colony::HitPoints* Hp = Reg.valid(Wall) ? Reg.try_get<colony::HitPoints>(Wall) : nullptr;
			if (Hp)
			{
				Hp->current += (Hp->max - Hp->current) / 2;
				colony::Holes::trim(Reg, Wall, Hp->current, Hp->max);
			}
		}
	};
	Repair.Verify = [=, this]()
	{
		const UWallHoleSubsystem* H = Holes();
		if (!H)
		{
			return;
		}
		const FWallHoleStats& S = H->GetStats();
		Notes.Add(FString::Printf(TEXT("holes_repair: %d pieces gone after mending half way (was %d)"), S.PiecesGone, State->GoneAfterHits));
		if (S.PiecesGone >= State->GoneAfterHits)
		{
			Fail(TEXT("holes: mending put no pieces back"));
		}
	};
	Phases.Add(MoveTemp(Repair));
}
