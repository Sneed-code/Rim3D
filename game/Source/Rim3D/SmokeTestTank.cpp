// Smoke test `tank` (docs/design/tank.md): three Bulwark tanks side by side on a flat map at mid morning (each its own
// colour scheme and plate variants), one driven by the player through a wall and a row of trees, its turret turned and
// the main gun fired (flash, recoil, the blast dust), a smoke salvo, another tank shot up until plates come off, and then
// knocked out: the crew out, the ammunition cooking off and the turret thrown. Pictures of each.
#include "SmokeTest.h"

#include "HAL/PlatformTime.h"

#include "AircraftSubsystem.h"
#include "OverseerSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

namespace
{
	const FVector TankSmokeOrigin(-760000.0, 760000.0, 0.0);

	struct FTankSmokeState
	{
		uint32 Tanks[3] = {0, 0, 0};
		colony::Entity Driver = colony::kNoEntity;
		float StartX = 0.0f;
		float MaxX = 0.0f;
		int32 WallsBefore = 0;
		int32 WallsLeft = 0;
		int32 AmmoBefore = 0;
		float MaxRecoil = 0.0f;
		int32 SmokeBefore = 0;
		int32 PlatesOff = 0;
		bool bCookedOff = false;
		bool bCrewOut = false;
		double FireAt = 0.0;
	};
}

void USmokeTestSubsystem::BuildTankPhases()
{
	const TSharedRef<FTankSmokeState> State = MakeShared<FTankSmokeState>();
	const auto AddPhase = [this](const TCHAR* Name, TFunction<void()> Setup, float Warm, float Measure, float ShotAt, TFunction<void()> EveryFrame, TFunction<void()> Check)
	{
		FPhase Phase;
		Phase.Name = Name;
		Phase.Setup = MoveTemp(Setup);
		Phase.WarmupSeconds = Warm;
		Phase.MeasureSeconds = Measure;
		Phase.ScreenshotAt = ShotAt;
		Phase.OnFrame = MoveTemp(EveryFrame);
		Phase.Verify = MoveTemp(Check);
		Phases.Add(MoveTemp(Phase));
	};
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Air = [this]() { return GetWorld()->GetSubsystem<UAircraftSubsystem>(); };
	const auto Sim = [=]() { return const_cast<colony::Sim*>(Bridge()->GetSim()); };
	const auto Find = [=](uint32 Id) -> const colony::AircraftView*
	{
		for (const colony::AircraftView& V : Bridge()->GetCurrentSnapshot().aircraft)
		{
			if (V.id == Id)
			{
				return &V;
			}
		}
		return nullptr;
	};
	// The camera `Metres` from a tank, round from its nose by `Yaw`, looking down by `Pitch`.
	const auto LookAt = [=, this](uint32 Id, double Yaw, double Metres, double Pitch)
	{
		const colony::AircraftView* V = Find(Id);
		FVector Target;
		if (!Air() || !Air()->GetLocation(Id, Target))
		{
			if (!V)
			{
				return;
			}
			Target = Bridge()->SimToWorld(V->x, V->y, 0);
		}
		Target.Z += 150.0;
		const FRotator Look(-Pitch, (V ? FMath::RadiansToDegrees(V->yaw) : 0.0) + 180.0 + Yaw, 0.0);
		ViewFrom(Target - Look.Vector() * Metres * 100.0, Look);
	};
	const auto Drive = [=](uint32 Id, float Fx, float Fy, float AimYaw, bool bFire, bool bSmoke)
	{
		const colony::AircraftView* V = Find(Id);
		if (!V || V->rider == colony::kNoEntity)
		{
			return;
		}
		colony::PilotCommand Pilot;
		Pilot.pawn = V->rider;
		Pilot.fx = Fx;
		Pilot.fy = Fy;
		Pilot.steerYaw = V->yaw + AimYaw;
		Pilot.fire = bFire;
		Pilot.smoke = bSmoke;
		Bridge()->Submit(Pilot);
	};
	const auto Look = [=](uint32 Id, int32& Scheme, int32& Plates, int32& Off, int32& Links, float& Recoil)
	{
		return Air() && Air()->GetTankLook(Id, Scheme, Plates, Off, Links, Recoil);
	};

	// 1. A flat map at mid morning, three tanks side by side facing east, a wall and trees in the first one's way.
	AddPhase(TEXT("tank_parked"), [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !Air() || !GetWorld()->GetSubsystem<UProtagonistSubsystem>())
		{
			Fail(TEXT("tank_parked: a subsystem did not start (sim, aircraft or protagonist)"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 160;
		Options.bFlatMap = true;
		Options.Scenario = TEXT("Crashlanded");
		B->SetWorldOrigin(TankSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("tank_parked: the game's data did not load"));
			return;
		}
		B->SetSpeed(0);
		const double Start = FPlatformTime::Seconds();
		while (B->GetSim()->time().hourOfDay() < 10 && FPlatformTime::Seconds() - Start < 20.0)
		{
			B->StepOnce();
		}
		colony::Sim* S = Sim();
		// The ground clear from x 40 to 140 over y 60 to 100; a stone wall across the first tank's way and trees beyond.
		for (int32 Y = 60; Y <= 100; ++Y)
		{
			for (int32 X = 40; X <= 140; ++X)
			{
				S->plants().remove(colony::CellPos{X, Y, 0});
			}
		}
		for (int32 Y = 64; Y <= 72; ++Y)
		{
			if (S->things().spawn("Wall", colony::CellPos{78, Y, 0}) != colony::kNoEntity)
			{
				++State->WallsBefore;
			}
		}
		const colony::DefId Tree = S->defs().idOf("Plants", "Plant_TreeOak");
		for (int32 Y = 64; Y <= 72; Y += 2)
		{
			if (Tree.valid())
			{
				S->plants().place(colony::CellPos{86, Y, 0}, Tree, 1.0f);
			}
		}
		for (int32 I = 0; I < 3; ++I)
		{
			colony::AircraftCommand Spawn;
			Spawn.action = colony::AircraftAction::Spawn;
			Spawn.def = "Vehicle_TankBulwark";
			Spawn.x = 60.5f;
			Spawn.y = 68.5f + 8.0f * static_cast<float>(I);
			B->Submit(Spawn);
			B->StepOnce();
			State->Tanks[I] = B->GetCurrentSnapshot().aircraft.empty() ? 0 : B->GetCurrentSnapshot().aircraft.back().id;
		}
		B->SetSpeed(1);
	}, 6.0f, 1.0f, 0.5f, [=]() { LookAt(State->Tanks[1], 35.0, 26.0, 18.0); }, [=, this]()
	{
		int32 Schemes = 0;
		int32 LastScheme = -2;
		for (int32 I = 0; I < 3; ++I)
		{
			if (!Find(State->Tanks[I]))
			{
				Fail(FString::Printf(TEXT("tank_parked: tank %d not there"), I));
				return;
			}
			int32 Scheme = -1, Plates = 0, Off = 0, Links = 0;
			float Recoil = 0.0f;
			if (Look(State->Tanks[I], Scheme, Plates, Off, Links, Recoil))
			{
				Schemes += Scheme != LastScheme ? 1 : 0;
				LastScheme = Scheme;
				Notes.Add(FString::Printf(TEXT("tank_parked: tank %d scheme %d, %d plates, %d track links"), I, Scheme, Plates, Links));
				if (Links == 0)
				{
					Fail(FString::Printf(TEXT("tank_parked: tank %d has no track links drawn (assets/tank rig)"), I));
				}
			}
			else
			{
				Fail(FString::Printf(TEXT("tank_parked: tank %d has no model (codex-art art step)"), I));
			}
		}
	});

	// 2. The player's colonist climbs into the first and drives it east through the wall and the trees.
	AddPhase(TEXT("tank_drive"), [=, this]()
	{
		UProtagonistSubsystem* Prot = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
		State->Driver = Prot ? Prot->GetControlled() : colony::kNoEntity;
		if (State->Driver == colony::kNoEntity)
		{
			for (const colony::Entity E : Sim()->things().registry().view<const colony::Colonist>())
			{
				State->Driver = E;
				break;
			}
		}
		if (State->Driver == colony::kNoEntity)
		{
			Fail(TEXT("tank_drive: no colonist to drive it"));
			return;
		}
		const colony::AircraftView* V = Find(State->Tanks[0]);
		if (!V)
		{
			return;
		}
		State->StartX = State->MaxX = V->x;
		colony::AircraftCommand Mount;
		Mount.action = colony::AircraftAction::Mount;
		Mount.id = State->Tanks[0];
		Mount.pawn = State->Driver;
		Bridge()->Submit(Mount);
	}, 2.0f, 9.0f, 5.0f, [=]()
	{
		Drive(State->Tanks[0], 1.0f, 0.0f, 0.0f, false, false);
		if (const colony::AircraftView* V = Find(State->Tanks[0]))
		{
			State->MaxX = FMath::Max(State->MaxX, V->x);
		}
		LookAt(State->Tanks[0], 120.0, 22.0, 20.0);
	}, [=, this]()
	{
		const colony::AircraftView* V = Find(State->Tanks[0]);
		if (!V || V->rider != State->Driver)
		{
			Fail(TEXT("tank_drive: the colonist is not in the tank"));
			return;
		}
		State->WallsLeft = 0;
		const colony::Map& Map = Sim()->map();
		for (int32 Y = 64; Y <= 72; ++Y)
		{
			State->WallsLeft += Map.buildingAt(colony::CellPos{78, Y, 0}) != colony::kNoEntity ? 1 : 0;
		}
		Notes.Add(FString::Printf(TEXT("tank_drive: %.1f m east, walls %d of %d left, tracks %.1f / %.1f m"), State->MaxX - State->StartX,
			State->WallsLeft, State->WallsBefore, V->trackL, V->trackR));
		if (State->MaxX - State->StartX < 25.0f || State->WallsLeft >= State->WallsBefore)
		{
			Fail(FString::Printf(TEXT("tank_drive: only %.1f m east, walls %d of %d left"), State->MaxX - State->StartX, State->WallsLeft, State->WallsBefore));
		}
	});

	// 3. Stopped, the turret turned 40 degrees left and the main gun fired once: flash, recoil, blast dust.
	AddPhase(TEXT("tank_fire"), [=]()
	{
		if (const colony::AircraftView* V = Find(State->Tanks[0]))
		{
			State->AmmoBefore = V->ammo;
		}
		State->FireAt = FPlatformTime::Seconds() + 3.0;
	}, 3.0f, 2.0f, 0.08f, [=]()
	{
		const bool bFire = FPlatformTime::Seconds() >= State->FireAt && FPlatformTime::Seconds() < State->FireAt + 0.3;
		Drive(State->Tanks[0], 0.0f, 0.0f, FMath::DegreesToRadians(40.0f), bFire, false);
		int32 Scheme = 0, Plates = 0, Off = 0, Links = 0;
		float Recoil = 0.0f;
		if (Look(State->Tanks[0], Scheme, Plates, Off, Links, Recoil))
		{
			State->MaxRecoil = FMath::Max(State->MaxRecoil, Recoil);
		}
		LookAt(State->Tanks[0], -70.0, 20.0, 12.0);
	}, [=, this]()
	{
		const colony::AircraftView* V = Find(State->Tanks[0]);
		Notes.Add(FString::Printf(TEXT("tank_fire: rounds %d -> %d, recoil %.0f cm, loaded %.2f, turret %.0f degrees"), State->AmmoBefore, V ? V->ammo : -1,
			State->MaxRecoil, V ? V->loaded : 0.0f, V ? FMath::RadiansToDegrees(V->turretYaw) : 0.0f));
		if (!V || V->ammo != State->AmmoBefore - 1)
		{
			Fail(FString::Printf(TEXT("tank_fire: rounds %d -> %d (one shot wanted)"), State->AmmoBefore, V ? V->ammo : -1));
		}
		if (Air()->HasArt(State->Tanks[0]) && State->MaxRecoil < 10.0f)
		{
			Fail(FString::Printf(TEXT("tank_fire: the barrel recoiled only %.0f cm"), State->MaxRecoil));
		}
	});

	// 4. A smoke salvo.
	AddPhase(TEXT("tank_smoke"), [=]()
	{
		if (const colony::AircraftView* V = Find(State->Tanks[0]))
		{
			State->SmokeBefore = V->smokeLeft;
		}
	}, 0.5f, 4.0f, 3.5f, [=]()
	{
		Drive(State->Tanks[0], 0.0f, 0.0f, FMath::DegreesToRadians(40.0f), false, true);
		LookAt(State->Tanks[0], -40.0, 34.0, 22.0);
	}, [=, this]()
	{
		const colony::AircraftView* V = Find(State->Tanks[0]);
		if (!V || V->smokeLeft >= State->SmokeBefore)
		{
			Fail(FString::Printf(TEXT("tank_smoke: salvos %d -> %d"), State->SmokeBefore, V ? V->smokeLeft : -1));
		}
	});

	// 5. The third tank shot up to a third of its health: plates knocked off, the engine deck smoking and burning.
	AddPhase(TEXT("tank_damaged"), [=]()
	{
		if (colony::Sim* S = Sim())
		{
			const colony::AircraftSpec* Spec = nullptr;
			if (const colony::Aircraft* A = S->aircraft().find(State->Tanks[2]))
			{
				Spec = S->aircraft().spec(A->def);
			}
			const float MaxHp = Spec ? Spec->maxHp : 3200.0f;
			for (int32 I = 0; I < 20; ++I)
			{
				S->aircraft().damage(State->Tanks[2], MaxHp * 0.034f / FMath::Max(0.05f, 1.0f - (Spec ? Spec->armor : 0.4f)), colony::kNoEntity);
			}
		}
	}, 3.0f, 2.0f, 1.0f, [=]() { LookAt(State->Tanks[2], 60.0, 18.0, 16.0); }, [=, this]()
	{
		const colony::AircraftView* V = Find(State->Tanks[2]);
		int32 Scheme = 0, Plates = 0, Off = 0, Links = 0;
		float Recoil = 0.0f;
		Look(State->Tanks[2], Scheme, Plates, Off, Links, Recoil);
		State->PlatesOff = Off;
		Notes.Add(FString::Printf(TEXT("tank_damaged: health %.2f, %d plates off, %d left on"), V ? V->health : -1.0f, Off, Plates));
		if (!V || V->health > 0.5f || V->health <= 0.0f)
		{
			Fail(FString::Printf(TEXT("tank_damaged: health %.2f (wanted about a third)"), V ? V->health : -1.0f));
		}
		if (Air()->HasArt(State->Tanks[2]) && Off == 0)
		{
			Fail(TEXT("tank_damaged: no plate came off"));
		}
	});

	// 6. The first tank knocked out: the crew bails out, the ammunition cooks off, the turret is thrown, it burns.
	AddPhase(TEXT("tank_wreck"), [=]()
	{
		if (colony::Sim* S = Sim())
		{
			S->aircraft().damage(State->Tanks[0], 1.0e6f, colony::kNoEntity);
		}
	}, 6.0f, 3.0f, 1.5f, [=]()
	{
		if (const colony::AircraftView* V = Find(State->Tanks[0]))
		{
			State->bCookedOff = State->bCookedOff || V->cookedOff;
			State->bCrewOut = State->bCrewOut || V->rider == colony::kNoEntity;
		}
		LookAt(State->Tanks[0], 50.0, 30.0, 20.0);
	}, [=, this]()
	{
		const colony::AircraftView* V = Find(State->Tanks[0]);
		Notes.Add(FString::Printf(TEXT("tank_wreck: phase %s, cooked off %d, crew out %d"),
			V ? UTF8_TO_TCHAR(colony::aircraftPhaseName(static_cast<colony::AircraftPhase>(V->phase))) : TEXT("gone"), State->bCookedOff ? 1 : 0, State->bCrewOut ? 1 : 0));
		if (!V || V->phase != static_cast<uint8>(colony::AircraftPhase::Wreck) || !State->bCookedOff || !State->bCrewOut)
		{
			Fail(TEXT("tank_wreck: not a cooked-off wreck with its crew out"));
		}
	});
}
