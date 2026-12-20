// Smoke test `aircraft` (docs/design/aircraft.md): the kestrel gunship spooling up, lifting off with its fan rings level,
// tilting them forward into its patrol, then coming home and landing on its gear; a colonist getting on the skyrider drone,
// flying it and getting off; a jump pack burst with its flames; the quad bike driven and rolled over; the seraph and
// the hive insects. Pictures of each, from the overseer camera at noon.
#include "SmokeTest.h"

#include "Animation/AnimSequence.h"
#include "HAL/IConsoleManager.h"

#include "AircraftSubsystem.h"
#include "AnimalActor.h"
#include "AnimalSubsystem.h"
#include "OverseerPawn.h"
#include "OverseerSubsystem.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Apparel.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

namespace
{
	const FVector AircraftSmokeOrigin(-860000.0, 0.0, 0.0);

	struct FAircraftSmokeState
	{
		colony::CellPos Home{128, 128, 0};
		uint32 Gunship = 0;
		uint32 Drone = 0;
		colony::Entity Rider = colony::kNoEntity;
		float MaxUp = 0.0f;
		float MaxTilt = 0.0f;
		float MaxNacelle = 0.0f;
		float MaxRoll = 0.0f;
		float MaxDroneUp = 0.0f;
		float MaxJetBurn = 0.0f;
		int32 JetFlames = 0;
		bool bRode = false;
		double JetStart = 0.0;
		uint32 Quad = 0;
		bool bQuadRode = false;
		bool bWheelTurned = false;
		bool bOverturned = false;
		float QuadTopSpeed = 0.0f;
		colony::CellPos HiveAt{128, 140, 0};
		colony::CellPos GarageAt{128, 140, 0};
		uint32 Garage[3] = {0, 0, 0};
		// The Goliath piloted mech (sneed 2026-12-13).
		uint32 Goliath = 0;
		bool bGoliathRode = false;
		float GoliathX = 0.0f;
		float GoliathY = 0.0f;
		float GoliathMoved = 0.0f;
		FString GoliathClips;
		// The Vanguard warsuit (sneed 2026-12-15).
		uint32 Suit = 0;
		bool bSuitBoarded = false;
		bool bSuitPilotClip = false;
		FString SuitClips;
		colony::Entity SuitFoe = colony::kNoEntity;
		double SuitStart = 0.0;
		uint64 SuitBlows = 0;
	};
}

void USmokeTestSubsystem::BuildAircraftPhases()
{
	const TSharedRef<FAircraftSmokeState> State = MakeShared<FAircraftSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Air = [this]() { return GetWorld()->GetSubsystem<UAircraftSubsystem>(); };
	const auto Overseer = [this]() { return GetWorld()->GetSubsystem<UOverseerSubsystem>(); };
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
	// The overseer camera keeps its focus on the ground, so a machine up in the air is centred by focusing on the ground
	// point behind it along the view (where the line from the camera through the machine meets the ground).
	const auto AimWorld = [=, this](const FVector& Where, float ZoomNotches)
	{
		if (AOverseerPawn* Pawn = Overseer() ? Overseer()->GetOverseerPawn() : nullptr)
		{
			Pawn->ResetView();
			Pawn->Zoom(ZoomNotches);
			const FVector Look = FRotator(-Pawn->GetTilt(), Pawn->GetYaw(), 0.0).Vector();
			const double GroundZ = Bridge()->SimToWorld(static_cast<float>((Where.X - AircraftSmokeOrigin.X) / 100.0), static_cast<float>((Where.Y - AircraftSmokeOrigin.Y) / 100.0), 0).Z;
			const double Up = FMath::Max(0.0, Where.Z - GroundZ);
			const double Along = Up / FMath::Max(0.2, -Look.Z);
			// Back off by as far as the focus moved, so the machine stays as far from the camera as a ground thing would.
			if (Along > 1.0)
			{
				const double Want = Pawn->GetTargetDistance() + Along;
				Pawn->Zoom(static_cast<float>(FMath::Loge(Want / Pawn->GetTargetDistance()) / FMath::Loge(0.85)));
			}
			Pawn->FocusOn(Where + Look * Along);
			Pawn->SnapCamera();
		}
	};
	const auto Aim = [=, this](float X, float Y, float UpM, float ZoomNotches)
	{
		AimWorld(Bridge()->SimToWorld(X, Y, 0) + FVector(0.0, 0.0, UpM * 100.0), ZoomNotches);
	};
	const auto AimAt = [=, this](uint32 Id, float ZoomNotches)
	{
		FVector Drawn;
		if (Air() && Air()->GetLocation(Id, Drawn))
		{
			AimWorld(Drawn, ZoomNotches);
		}
		else if (const colony::AircraftView* V = Find(Id))
		{
			Aim(V->x, V->y, V->z - V->ground, ZoomNotches);
		}
	};
	const auto Watch = [=, this]()
	{
		if (const colony::AircraftView* V = Find(State->Gunship))
		{
			State->MaxUp = FMath::Max(State->MaxUp, V->z - V->ground);
			State->MaxTilt = FMath::Max(State->MaxTilt, V->tilt);
			State->MaxRoll = FMath::Max(State->MaxRoll, FMath::Abs(V->roll));
			float Angle = 0.0f;
			if (Air()->GetPartAngle(State->Gunship, TEXT("NacelleL"), Angle))
			{
				State->MaxNacelle = FMath::Max(State->MaxNacelle, FMath::Abs(Angle));
			}
		}
	};

	// 1. A flat map at noon, the gunship on its pad.
	FPhase Setup;
	Setup.Name = TEXT("aircraft_parked");
	Setup.WarmupSeconds = 2.0f;
	Setup.MeasureSeconds = 0.5f;
	Setup.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !Air() || !Overseer())
		{
			Fail(TEXT("USimSubsystem, UAircraftSubsystem or UOverseerSubsystem did not start"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 256;
		Options.bFlatMap = true;
		Options.Scenario = TEXT("Crashlanded");
		B->SetWorldOrigin(AircraftSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetSpeed(0);
		if (IConsoleVariable* Hour = IConsoleManager::Get().FindConsoleVariable(TEXT("Sky.Hour")))
		{
			Hour->Set(12.0f, ECVF_SetByCode);
		}
		// Real bodies, so the jump pack is worn on a back (mannequins wear nothing).
		if (IConsoleVariable* Bodies = IConsoleManager::Get().FindConsoleVariable(TEXT("Pawns.MetaHumans")))
		{
			Bodies->Set(1, ECVF_SetByCode);
		}
		if (!Overseer()->EnterOverseerMode())
		{
			Fail(TEXT("The overseer camera did not start"));
			return;
		}
		colony::Sim* Sim = const_cast<colony::Sim*>(B->GetSim());
		State->Home = Sim && Sim->stockpileCell() ? *Sim->stockpileCell() : colony::CellPos{128, 128, 0};
		// A clearing for the pad and the colonists: no trees through the airframe.
		for (int32 Dy = -25; Dy <= 25; ++Dy)
		{
			for (int32 Dx = 35; Dx <= 85; ++Dx)
			{
				const colony::CellPos C{State->Home.x + Dx, State->Home.y + Dy, 0};
				if (Sim && C.x >= 0 && C.y >= 0 && C.x < Sim->map().width() && C.y < Sim->map().height())
				{
					Sim->plants().remove(C);
				}
			}
		}
		colony::AircraftCommand Spawn;
		Spawn.action = colony::AircraftAction::Spawn;
		Spawn.def = "Gunship_Kestrel";
		Spawn.x = State->Home.x + 60.0f;
		Spawn.y = State->Home.y;
		B->Submit(Spawn);
		B->StepOnce();
		B->StepOnce();
		if (!B->GetCurrentSnapshot().aircraft.empty())
		{
			State->Gunship = B->GetCurrentSnapshot().aircraft.back().id;
		}
		Aim(State->Home.x + 60.0f, State->Home.y, 1.0f, 4.0f);
	};
	Setup.Verify = [=, this]()
	{
		if (State->Gunship == 0 || Air()->GetDrawn() == 0)
		{
			Fail(TEXT("aircraft_parked: no gunship spawned or drawn"));
			return;
		}
		Notes.Add(FString::Printf(TEXT("aircraft_parked: gunship %u drawn, model %s"), State->Gunship, Air()->HasArt(State->Gunship) ? TEXT("yes") : TEXT("no (boxes)")));
		colony::AircraftCommand Patrol;
		Patrol.action = colony::AircraftAction::Patrol;
		Patrol.id = State->Gunship;
		Patrol.x = State->Home.x + 10.0f;
		Patrol.y = State->Home.y;
		Bridge()->Submit(Patrol);
		Bridge()->SetSpeed(1);
	};
	Phases.Add(MoveTemp(Setup));

	// 2. Lift-off: spooled up, straight up off the pad, rings level.
	FPhase Lift;
	Lift.Name = TEXT("aircraft_liftoff");
	Lift.WarmupSeconds = 6.0f;
	Lift.MeasureSeconds = 1.0f;
	Lift.OnFrame = [=]() { Watch(); AimAt(State->Gunship, 4.0f); };
	Lift.Setup = [=]() { AimAt(State->Gunship, 4.0f); };
	Lift.Verify = [=, this]()
	{
		const colony::AircraftView* V = Find(State->Gunship);
		if (!V || State->MaxUp < 2.0f)
		{
			Fail(FString::Printf(TEXT("aircraft_liftoff: up only %.1f m after 7 s"), State->MaxUp));
			return;
		}
		Notes.Add(FString::Printf(TEXT("aircraft_liftoff: %s, %.1f m up, gear %.2f, tilt %.2f"), UTF8_TO_TCHAR(colony::aircraftPhaseName(static_cast<colony::AircraftPhase>(V->phase))),
			V->z - V->ground, V->gear, V->tilt));
	};
	Phases.Add(MoveTemp(Lift));

	// 3. Patrol: rings forward, banking round the field.
	FPhase Patrol;
	Patrol.Name = TEXT("aircraft_patrol");
	Patrol.WarmupSeconds = 10.0f;
	Patrol.MeasureSeconds = 2.0f;
	Patrol.OnFrame = [=]() { Watch(); AimAt(State->Gunship, 2.0f); };
	Patrol.Setup = [=]() { AimAt(State->Gunship, 2.0f); };
	Patrol.Verify = [=, this]()
	{
		if (State->MaxUp < 15.0f || State->MaxTilt < 0.5f || State->MaxRoll < 5.0f)
		{
			Fail(FString::Printf(TEXT("aircraft_patrol: highest %.1f m, tilt %.2f, bank %.1f; wanted over 15 m, 0.5, 5 degrees"), State->MaxUp, State->MaxTilt, State->MaxRoll));
		}
		if (Air()->HasArt(State->Gunship) && State->MaxNacelle < 30.0f)
		{
			Fail(FString::Printf(TEXT("aircraft_patrol: the drawn rings turned only %.0f degrees"), State->MaxNacelle));
		}
		Notes.Add(FString::Printf(TEXT("aircraft_patrol: up to %.1f m, tilt %.2f (rings drawn %.0f deg), bank %.1f"), State->MaxUp, State->MaxTilt, State->MaxNacelle, State->MaxRoll));
		colony::AircraftCommand Home;
		Home.action = colony::AircraftAction::Return;
		Home.id = State->Gunship;
		Bridge()->Submit(Home);
		Bridge()->SetSpeed(3);
	};
	Phases.Add(MoveTemp(Patrol));

	// 4. Home and down on its gear.
	FPhase Land;
	Land.Name = TEXT("aircraft_landed");
	Land.WarmupSeconds = 20.0f;
	Land.MeasureSeconds = 1.0f;
	Land.OnFrame = [=]() { AimAt(State->Gunship, 4.0f); };
	Land.Setup = [=]() { AimAt(State->Gunship, 4.0f); };
	Land.Verify = [=, this]()
	{
		const colony::AircraftView* V = Find(State->Gunship);
		if (!V || (V->phase > static_cast<uint8>(colony::AircraftPhase::Spooling) && V->phase != static_cast<uint8>(colony::AircraftPhase::Settling)))
		{
			Fail(FString::Printf(TEXT("aircraft_landed: not down (phase %s, %.1f m up)"), V ? UTF8_TO_TCHAR(colony::aircraftPhaseName(static_cast<colony::AircraftPhase>(V->phase))) : TEXT("gone"), V ? V->z - V->ground : 0.0f));
			return;
		}
		Notes.Add(FString::Printf(TEXT("aircraft_landed: %.1f m from the pad, gear %.2f"), FMath::Sqrt(FMath::Square(V->x - State->Home.x - 60.0f) + FMath::Square(V->y - State->Home.y)), V->gear));
		Bridge()->SetSpeed(1);
		// A colonist under direct control with a jump pack, and a skyrider beside her.
		colony::Sim* Sim = const_cast<colony::Sim*>(Bridge()->GetSim());
		// The colonist furthest from the gunship, so the drone is not drawn over it.
		float Furthest = -1.0f;
		for (const colony::ThingView& T : Bridge()->GetCurrentSnapshot().things)
		{
			if (T.category == colony::ThingCategory::Pawn && Sim->things().registry().all_of<colony::Colonist>(T.id))
			{
				const float Off = FMath::Square(T.x - V->x) + FMath::Square(T.y - V->y);
				if (Off > Furthest)
				{
					Furthest = Off;
					State->Rider = T.id;
				}
			}
		}
		if (State->Rider == colony::kNoEntity)
		{
			Fail(TEXT("aircraft_landed: no colonist to ride"));
			return;
		}
		Bridge()->Submit(colony::ControlPawnCommand{State->Rider});
		// A MakeHuman body (the creator's kind, as the player has), the only kind a jump pack is worn on.
		if (USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>())
		{
			if (const ASimPawnActor* Actor = Pawns->FindPawn(State->Rider))
			{
				FSimPawnLooks Looks = Actor->GetLooks();
				Looks.MakeHuman = TEXT("Woman");
				Looks.Height = 1.0f;
				Pawns->SetLooksOverride(State->Rider, Looks);
			}
		}
		const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Rider);
		colony::AircraftCommand Spawn;
		Spawn.action = colony::AircraftAction::Spawn;
		Spawn.def = "Drone_Skyrider";
		// Beside her on the side away from the gunship, so the two don't overlap.
		const colony::AircraftView* Ship = Find(State->Gunship);
		Spawn.x = Me->x + (Ship && Ship->x > Me->x ? -1.5f : 1.5f);
		Spawn.y = Me->y;
		Bridge()->Submit(Spawn);
		Bridge()->StepOnce();
		Bridge()->StepOnce();
		State->Drone = Bridge()->GetCurrentSnapshot().aircraft.back().id;
		colony::AircraftCommand Mount;
		Mount.action = colony::AircraftAction::Mount;
		Mount.id = State->Drone;
		Mount.pawn = State->Rider;
		Bridge()->Submit(Mount);
	};
	Phases.Add(MoveTemp(Land));

	// 5. Riding: up and along, guns firing ahead.
	FPhase Ride;
	Ride.Name = TEXT("aircraft_ride");
	Ride.WarmupSeconds = 5.0f;
	Ride.MeasureSeconds = 2.0f;
	Ride.ScreenshotAt = 1.5f;
	Ride.Setup = [=]() { AimAt(State->Drone, 5.0f); };
	Ride.OnFrame = [=, this]()
	{
		const colony::AircraftView* V = Find(State->Drone);
		if (!V)
		{
			return;
		}
		State->bRode = State->bRode || V->rider == State->Rider;
		State->MaxDroneUp = FMath::Max(State->MaxDroneUp, V->z - V->ground);
		colony::PilotCommand Pilot;
		Pilot.pawn = State->Rider;
		Pilot.fx = 0.6f;
		Pilot.up = V->z - V->ground < 4.0f ? 1.0f : 0.0f;
		Pilot.hasAim = true;
		Pilot.aimX = V->x + 30.0f;
		Pilot.aimY = V->y;
		Pilot.aimZ = V->ground;
		Pilot.fire = V->z - V->ground > 3.0f;
		Bridge()->Submit(Pilot);
		Aim(V->x, V->y, V->z - V->ground, 5.0f);
	};
	Ride.Verify = [=, this]()
	{
		if (!State->bRode || State->MaxDroneUp < 2.0f)
		{
			Fail(FString::Printf(TEXT("aircraft_ride: rode %d, up to %.1f m"), State->bRode ? 1 : 0, State->MaxDroneUp));
		}
		Notes.Add(FString::Printf(TEXT("aircraft_ride: up to %.1f m, model %s"), State->MaxDroneUp, Air()->HasArt(State->Drone) ? TEXT("yes") : TEXT("no (boxes)")));
		colony::AircraftCommand Off;
		Off.action = colony::AircraftAction::Dismount;
		Off.pawn = State->Rider;
		Bridge()->Submit(Off);
	};
	Phases.Add(MoveTemp(Ride));

	// 6. Off, then a jump pack burst: flames under the pack.
	FPhase Jet;
	Jet.Name = TEXT("aircraft_jet");
	// The burst is timed so the screenshot (0.4 s into the measuring) catches it in the air: off the drone in the first
	// seconds, the burst 9.4 s in (0.5 s crouch), the shot at 10.4 s.
	Jet.WarmupSeconds = 10.0f;
	Jet.MeasureSeconds = 2.0f;
	Jet.ScreenshotAt = 0.4f;
	Jet.Setup = [=, this]()
	{
		State->JetStart = FPlatformTime::Seconds();
		colony::Sim* Sim = const_cast<colony::Sim*>(Bridge()->GetSim());
		const colony::DefId PackDef = Sim->defs().idOf("Things", "Apparel_PackJump");
		const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Rider);
		if (!Me || !PackDef.valid())
		{
			Fail(TEXT("aircraft_jet: no colonist or no jump pack def"));
			return;
		}
		const colony::Entity Pack = Sim->apparel().make(PackDef, colony::DefId{}, -1, colony::CellPos{static_cast<int32>(Me->x), static_cast<int32>(Me->y), 0});
		std::string Error;
		if (!Sim->apparel().putOn(State->Rider, Pack, Error))
		{
			Fail(FString::Printf(TEXT("aircraft_jet: could not put the pack on: %hs"), Error.c_str()));
		}
	};
	Jet.OnFrame = [=, this]()
	{
		const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Rider);
		if (!Me)
		{
			return;
		}
		// After a few seconds on the ground (off the drone, the pack's model built), one burst 18 m along +x.
		if (Me->riding == 0 && Me->traverse.kind == colony::TraverseKind::None && Me->jumpPackFuel >= 0.99f && FPlatformTime::Seconds() - State->JetStart >= 9.4)
		{
			Bridge()->Submit(colony::JetJumpCommand{State->Rider, Me->x + 18.0f, Me->y});
		}
		if (const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>())
		{
			if (const ASimPawnActor* Actor = Pawns->FindPawn(State->Rider))
			{
				State->MaxJetBurn = FMath::Max(State->MaxJetBurn, Actor->GetJetBurn());
				State->JetFlames = FMath::Max(State->JetFlames, Actor->GetJetFlameCount());
			}
		}
		Aim(Me->x, Me->y, 1.5f, 6.0f);
	};
	Jet.Verify = [=, this]()
	{
		const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Rider);
		// Fuel is air time since #586 (200 s a tank, sneed 2026-12-07): one 18 m burst uses about 1 s of it.
		if (!Me || Me->jumpPackFuel < 0.0f || Me->jumpPackFuel > 0.999f)
		{
			Fail(FString::Printf(TEXT("aircraft_jet: no burst (tank %.2f full)"), Me ? Me->jumpPackFuel : -1.0f));
		}
		if (State->JetFlames > 0 && State->MaxJetBurn < 0.5f)
		{
			Fail(FString::Printf(TEXT("aircraft_jet: the pack's flames burned only %.2f"), State->MaxJetBurn));
		}
		Notes.Add(FString::Printf(TEXT("aircraft_jet: tank %.2f full, %d flame meshes (0: no MakeHuman body to wear it), burn up to %.2f"), Me ? Me->jumpPackFuel : -1.0f, State->JetFlames, State->MaxJetBurn));
	};
	Phases.Add(MoveTemp(Jet));

	// 7. The quad bike (batch 19, docs/design/vehicles.md): on, flat out along -x, its wheels turning.
	FPhase Quad;
	Quad.Name = TEXT("aircraft_quad");
	Quad.WarmupSeconds = 5.0f;
	Quad.MeasureSeconds = 2.0f;
	Quad.ScreenshotAt = 1.0f;
	Quad.Setup = [=, this]()
	{
		const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Rider);
		if (!Me)
		{
			Fail(TEXT("aircraft_quad: no colonist"));
			return;
		}
		// A clear run west for it (trees stop a bike like walls), with room north of it to swerve into and roll.
		if (colony::Sim* QuadSim = const_cast<colony::Sim*>(Bridge()->GetSim()))
		{
			for (int32 Dy = -8; Dy <= 30; ++Dy)
			{
				for (int32 Dx = -110; Dx <= 4; ++Dx)
				{
					const colony::CellPos C{static_cast<int32>(Me->x) + Dx, static_cast<int32>(Me->y) + Dy, 0};
					if (C.x >= 0 && C.y >= 0 && C.x < QuadSim->map().width() && C.y < QuadSim->map().height())
					{
						QuadSim->plants().remove(C);
					}
				}
			}
		}
		colony::AircraftCommand Spawn;
		Spawn.action = colony::AircraftAction::Spawn;
		Spawn.def = "Vehicle_QuadBike";
		Spawn.x = Me->x - 1.2f;
		Spawn.y = Me->y;
		Bridge()->Submit(Spawn);
		Bridge()->StepOnce();
		Bridge()->StepOnce();
		State->Quad = Bridge()->GetCurrentSnapshot().aircraft.back().id;
		colony::AircraftCommand Mount;
		Mount.action = colony::AircraftAction::Mount;
		Mount.id = State->Quad;
		Mount.pawn = State->Rider;
		Bridge()->Submit(Mount);
	};
	Quad.OnFrame = [=, this]()
	{
		const colony::AircraftView* V = Find(State->Quad);
		if (!V)
		{
			return;
		}
		State->bQuadRode = State->bQuadRode || V->rider == State->Rider;
		if (V->rider != State->Rider)
		{
			// Still coming down from the jump pack's leap (the sim refuses a mount mid-flight): ask again.
			colony::AircraftCommand Mount;
			Mount.action = colony::AircraftAction::Mount;
			Mount.id = State->Quad;
			Mount.pawn = State->Rider;
			Bridge()->Submit(Mount);
		}
		State->QuadTopSpeed = FMath::Max(State->QuadTopSpeed, FMath::Sqrt(V->vx * V->vx + V->vy * V->vy));
		float Angle = 0.0f;
		if (Air()->GetPartAngle(State->Quad, TEXT("WheelBL"), Angle))
		{
			State->bWheelTurned = State->bWheelTurned || FMath::Abs(Angle) > 1.0f;
		}
		colony::PilotCommand Pilot;
		Pilot.pawn = State->Rider;
		// West, back across the map (the gunship ride and the jump ended east of home; the map's edge stops it).
		Pilot.fx = -1.0f;
		Pilot.boost = true;
		Bridge()->Submit(Pilot);
		Aim(V->x, V->y, 0.5f, 6.0f);
	};
	Quad.Verify = [=, this]()
	{
		if (!State->bQuadRode || State->QuadTopSpeed < 6.0f)
		{
			Fail(FString::Printf(TEXT("aircraft_quad: rode %d, top speed %.1f m/s"), State->bQuadRode ? 1 : 0, State->QuadTopSpeed));
		}
		if (Air()->HasArt(State->Quad) && !State->bWheelTurned)
		{
			Fail(TEXT("aircraft_quad: the wheels never turned"));
		}
		Notes.Add(FString::Printf(TEXT("aircraft_quad: top %.1f m/s, wheels turned %d, model %s"), State->QuadTopSpeed, State->bWheelTurned ? 1 : 0,
			Air()->HasArt(State->Quad) ? TEXT("yes") : TEXT("no (boxes)")));
	};
	Phases.Add(MoveTemp(Quad));

	// 8. Yanked hard round at speed: it rolls over and throws its rider; the picture shows it on its roof.
	FPhase Roll;
	Roll.Name = TEXT("aircraft_quad_roll");
	Roll.WarmupSeconds = 6.0f;
	Roll.MeasureSeconds = 1.0f;
	Roll.ScreenshotAt = 0.5f;
	Roll.OnFrame = [=, this]()
	{
		const colony::AircraftView* V = Find(State->Quad);
		if (!V)
		{
			return;
		}
		if (V->phase == static_cast<uint8>(colony::AircraftPhase::Overturned))
		{
			State->bOverturned = true;
		}
		else if (!State->bOverturned)
		{
			colony::PilotCommand Pilot;
			Pilot.pawn = State->Rider;
			Pilot.fy = 1.0f;
			Pilot.boost = true;
			Bridge()->Submit(Pilot);
		}
		Aim(V->x, V->y, 0.5f, 6.0f);
	};
	Roll.Verify = [=, this]()
	{
		const colony::AircraftView* V = Find(State->Quad);
		const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Rider);
		if (!State->bOverturned || !V || V->rider != colony::kNoEntity || (Me && Me->riding != 0))
		{
			Fail(FString::Printf(TEXT("aircraft_quad_roll: overturned %d, rider still on %d"), State->bOverturned ? 1 : 0, V && V->rider != colony::kNoEntity ? 1 : 0));
		}
		Notes.Add(FString::Printf(TEXT("aircraft_quad_roll: overturned %d, roll %.0f"), State->bOverturned ? 1 : 0, V ? V->roll : 0.0f));
	};
	Phases.Add(MoveTemp(Roll));

	// 9. Batch 21 (docs/design/vehicles.md): the motorcycle parked on its kickstand, leaning onto it, the buggy and the
	// technical beside it; one picture of all three.
	FPhase Garage;
	Garage.Name = TEXT("aircraft_batch21");
	Garage.WarmupSeconds = 4.0f;
	Garage.MeasureSeconds = 1.0f;
	Garage.ScreenshotAt = 0.5f;
	Garage.Setup = [=, this]()
	{
		const int32 X = State->Home.x + 6;
		const int32 Y = State->Home.y - 6;
		State->GarageAt = colony::CellPos{X, Y, 0};
		const char* const VehicleDefs[] = {"Vehicle_Motorcycle", "Vehicle_Buggy", "Vehicle_Technical"};
		for (int32 I = 0; I < 3; ++I)
		{
			colony::AircraftCommand Spawn;
			Spawn.action = colony::AircraftAction::Spawn;
			Spawn.def = VehicleDefs[I];
			// Side by side across their length (they face +x), well apart.
			Spawn.x = static_cast<float>(X) + 0.5f;
			Spawn.y = static_cast<float>(Y) + 0.5f + 4.5f * static_cast<float>(I);
			Bridge()->Submit(Spawn);
			Bridge()->StepOnce();
			State->Garage[I] = Bridge()->GetCurrentSnapshot().aircraft.back().id;
		}
	};
	Garage.OnFrame = [=, this]() { Aim(State->GarageAt.x + 0.5f, State->GarageAt.y + 5.0f, 0.8f, 5.0f); };
	Garage.Verify = [=, this]()
	{
		int32 Models = 0;
		for (int32 I = 0; I < 3; ++I)
		{
			if (!Find(State->Garage[I]))
			{
				Fail(FString::Printf(TEXT("aircraft_batch21: vehicle %d not there"), I));
				return;
			}
			Models += Air()->HasArt(State->Garage[I]) ? 1 : 0;
		}
		const colony::AircraftView* Bike = Find(State->Garage[0]);
		float Stand = 0.0f;
		const bool bStand = Air()->GetPartAngle(State->Garage[0], TEXT("Kickstand"), Stand);
		if (Bike && FMath::Abs(Bike->roll) < 4.0f)
		{
			Fail(FString::Printf(TEXT("aircraft_batch21: the parked motorcycle stands upright (roll %.1f)"), Bike->roll));
		}
		Notes.Add(FString::Printf(TEXT("aircraft_batch21: %d of 3 models, bike roll %.1f, kickstand %s %.0f"), Models, Bike ? Bike->roll : 0.0f,
			bStand ? TEXT("at") : TEXT("missing"), Stand));
	};
	Phases.Add(MoveTemp(Garage));

	// The motorcycle close up, to see the stand on the ground and the lean onto it.
	FPhase Bike;
	Bike.Name = TEXT("aircraft_batch21_bike");
	Bike.WarmupSeconds = 3.0f;
	Bike.MeasureSeconds = 1.0f;
	Bike.ScreenshotAt = 0.5f;
	Bike.OnFrame = [=, this]() { AimAt(State->Garage[0], 9.0f); };
	Phases.Add(MoveTemp(Bike));

	// The Goliath piloted mech (sneed 2026-12-13): the colonist climbs in (the hatch clip), walks it, then it is shot to pieces.
	FPhase GoliathIn;
	GoliathIn.Name = TEXT("aircraft_goliath");
	GoliathIn.WarmupSeconds = 6.0f;
	GoliathIn.MeasureSeconds = 1.0f;
	GoliathIn.ScreenshotAt = 0.5f;
	GoliathIn.Setup = [=, this]()
	{
		// Off whatever it rode last (the quad bike may still have it), beside home with a clear field east.
		colony::AircraftCommand Off;
		Off.action = colony::AircraftAction::Dismount;
		Off.pawn = State->Rider;
		Bridge()->Submit(Off);
		Bridge()->StepOnce();
		const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Rider);
		if (!Me)
		{
			Fail(TEXT("aircraft_goliath: no colonist"));
			return;
		}
		if (colony::Sim* GoliathSim = const_cast<colony::Sim*>(Bridge()->GetSim()))
		{
			for (int32 Dy = -6; Dy <= 6; ++Dy)
			{
				for (int32 Dx = -4; Dx <= 30; ++Dx)
				{
					const colony::CellPos C{static_cast<int32>(Me->x) + Dx, static_cast<int32>(Me->y) + Dy, 0};
					if (C.x >= 0 && C.y >= 0 && C.x < GoliathSim->map().width() && C.y < GoliathSim->map().height())
					{
						GoliathSim->plants().remove(C);
					}
				}
			}
		}
		colony::AircraftCommand Spawn;
		Spawn.action = colony::AircraftAction::Spawn;
		Spawn.def = "Mech_Goliath";
		Spawn.x = Me->x + 2.5f;
		Spawn.y = Me->y;
		Bridge()->Submit(Spawn);
		Bridge()->StepOnce();
		Bridge()->StepOnce();
		State->Goliath = Bridge()->GetCurrentSnapshot().aircraft.back().id;
		colony::AircraftCommand Mount;
		Mount.action = colony::AircraftAction::Mount;
		Mount.id = State->Goliath;
		Mount.pawn = State->Rider;
		Bridge()->Submit(Mount);
	};
	GoliathIn.OnFrame = [=, this]()
	{
		if (const colony::AircraftView* V = Find(State->Goliath))
		{
			State->bGoliathRode = State->bGoliathRode || V->rider == State->Rider;
			State->GoliathX = V->x;
			State->GoliathY = V->y;
			Aim(V->x, V->y, 3.0f, 3.0f);
		}
	};
	GoliathIn.Verify = [=, this]()
	{
		if (!State->bGoliathRode)
		{
			Fail(TEXT("aircraft_goliath: the colonist did not climb in"));
		}
		Notes.Add(FString::Printf(TEXT("aircraft_goliath: rode %d, model %s, clip %s"), State->bGoliathRode ? 1 : 0,
			Air()->HasArt(State->Goliath) ? TEXT("yes") : TEXT("no (box)"), *Air()->GetClip(State->Goliath)));
	};
	Phases.Add(MoveTemp(GoliathIn));

	FPhase GoliathWalk;
	GoliathWalk.Name = TEXT("aircraft_goliath_walk");
	GoliathWalk.WarmupSeconds = 6.0f;
	GoliathWalk.MeasureSeconds = 2.0f;
	GoliathWalk.ScreenshotAt = 1.0f;
	GoliathWalk.OnFrame = [=, this]()
	{
		const colony::AircraftView* V = Find(State->Goliath);
		if (!V)
		{
			return;
		}
		State->GoliathMoved = FMath::Max(State->GoliathMoved, FMath::Sqrt(FMath::Square(V->x - State->GoliathX) + FMath::Square(V->y - State->GoliathY)));
		const FString Clip = Air()->GetClip(State->Goliath);
		if (!Clip.IsEmpty() && !State->GoliathClips.Contains(Clip))
		{
			State->GoliathClips += (State->GoliathClips.IsEmpty() ? TEXT("") : TEXT(" ")) + Clip;
		}
		colony::PilotCommand Pilot;
		Pilot.pawn = State->Rider;
		Pilot.fx = 1.0f;
		Pilot.boost = true;
		Pilot.fire = true;
		Bridge()->Submit(Pilot);
		Aim(V->x, V->y, 3.0f, 3.0f);
	};
	GoliathWalk.Verify = [=, this]()
	{
		if (State->GoliathMoved < 4.0f)
		{
			Fail(FString::Printf(TEXT("aircraft_goliath_walk: walked only %.1f m"), State->GoliathMoved));
		}
		if (Air()->HasArt(State->Goliath) && !State->GoliathClips.Contains(TEXT("Walk")) && !State->GoliathClips.Contains(TEXT("Gallop")) &&
			!State->GoliathClips.Contains(TEXT("Sprint")))
		{
			Fail(FString::Printf(TEXT("aircraft_goliath_walk: no stride clip played (%s)"), *State->GoliathClips));
		}
		Notes.Add(FString::Printf(TEXT("aircraft_goliath_walk: %.1f m, clips %s"), State->GoliathMoved, *State->GoliathClips));
	};
	Phases.Add(MoveTemp(GoliathWalk));

	FPhase GoliathWreck;
	GoliathWreck.Name = TEXT("aircraft_goliath_wreck");
	GoliathWreck.WarmupSeconds = 4.0f;
	GoliathWreck.MeasureSeconds = 1.0f;
	GoliathWreck.ScreenshotAt = 0.5f;
	GoliathWreck.Setup = [=, this]()
	{
		if (colony::Sim* WreckSim = const_cast<colony::Sim*>(Bridge()->GetSim()))
		{
			WreckSim->aircraft().damage(State->Goliath, 1.0e6f, colony::kNoEntity);
		}
	};
	GoliathWreck.OnFrame = [=, this]()
	{
		if (const colony::AircraftView* V = Find(State->Goliath))
		{
			Aim(V->x, V->y, 1.0f, 3.0f);
		}
	};
	GoliathWreck.Verify = [=, this]()
	{
		const colony::AircraftView* V = Find(State->Goliath);
		const int32 Pieces = Air()->GetWreckPieces(State->Goliath);
		if (!V || V->phase < static_cast<uint8>(colony::AircraftPhase::Crashing))
		{
			Fail(TEXT("aircraft_goliath_wreck: not wrecked"));
		}
		if (Air()->HasArt(State->Goliath) && Pieces < 4)
		{
			Fail(FString::Printf(TEXT("aircraft_goliath_wreck: only %d wreck pieces"), Pieces));
		}
		Notes.Add(FString::Printf(TEXT("aircraft_goliath_wreck: %d pieces"), Pieces));
	};
	Phases.Add(MoveTemp(GoliathWreck));

	// The Vanguard warsuit (sneed 2026-12-15): the colonist climbs in through its back (its own clip), it draws its hammer,
	// swings a light string and a heavy ground slam at a raider, then it is broken and throws the colonist out of its back.
	const auto SuitClip = [=, this]()
	{
		const FString Clip = Air()->GetClip(State->Suit);
		if (!Clip.IsEmpty() && !State->SuitClips.Contains(Clip))
		{
			State->SuitClips += (State->SuitClips.IsEmpty() ? TEXT("") : TEXT(" ")) + Clip;
		}
	};
	FPhase SuitIn;
	SuitIn.Name = TEXT("aircraft_vanguard");
	SuitIn.WarmupSeconds = 12.0f;
	SuitIn.MeasureSeconds = 1.0f;
	SuitIn.ScreenshotAt = 0.5f;
	SuitIn.Setup = [=, this]()
	{
		const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Rider);
		if (!Me)
		{
			Fail(TEXT("aircraft_vanguard: no colonist"));
			return;
		}
		colony::AircraftCommand Spawn;
		Spawn.action = colony::AircraftAction::Spawn;
		Spawn.def = "Mech_Vanguard_Hammer";
		Spawn.x = Me->x + 2.0f;
		Spawn.y = Me->y;
		Spawn.yaw = 0.0f;
		Bridge()->Submit(Spawn);
		Bridge()->StepOnce();
		Bridge()->StepOnce();
		State->Suit = Bridge()->GetCurrentSnapshot().aircraft.back().id;
		colony::AircraftCommand Mount;
		Mount.action = colony::AircraftAction::Mount;
		Mount.id = State->Suit;
		Mount.pawn = State->Rider;
		Bridge()->Submit(Mount);
	};
	SuitIn.OnFrame = [=, this]()
	{
		if (const colony::AircraftView* V = Find(State->Suit))
		{
			State->bSuitBoarded = State->bSuitBoarded || V->board == static_cast<uint8>(colony::SuitBoard::Enter);
			UAnimSequence* PilotClip = nullptr;
			float At = 0.0f;
			FTransform Frame;
			State->bSuitPilotClip = State->bSuitPilotClip || Air()->GetRiderClip(State->Rider, PilotClip, At, Frame);
			SuitClip();
			Aim(V->x, V->y, 2.0f, 2.0f);
		}
	};
	SuitIn.Verify = [=, this]()
	{
		const colony::AircraftView* V = Find(State->Suit);
		if (!V || V->rider != State->Rider || !State->bSuitBoarded)
		{
			Fail(TEXT("aircraft_vanguard: the colonist did not climb into the warsuit"));
		}
		if (V && V->board != 0)
		{
			Fail(TEXT("aircraft_vanguard: still climbing in after 12 s"));
		}
		if (Air()->HasArt(State->Suit) && !Air()->IsSuitWeaponDrawn(State->Suit))
		{
			Fail(TEXT("aircraft_vanguard: the hammer is still on its back"));
		}
		Notes.Add(FString::Printf(TEXT("aircraft_vanguard: boarded %d, pilot clip %d, model %s, weapon in hand %d, clips %s"), State->bSuitBoarded ? 1 : 0,
			State->bSuitPilotClip ? 1 : 0, Air()->HasArt(State->Suit) ? TEXT("yes") : TEXT("no (box)"), Air()->IsSuitWeaponDrawn(State->Suit) ? 1 : 0,
			*State->SuitClips));
	};
	Phases.Add(MoveTemp(SuitIn));

	FPhase SuitFight;
	SuitFight.Name = TEXT("aircraft_vanguard_fight");
	SuitFight.WarmupSeconds = 7.0f;
	SuitFight.MeasureSeconds = 1.0f;
	SuitFight.ScreenshotAt = 0.5f;
	SuitFight.Setup = [=, this]()
	{
		const colony::AircraftView* V = Find(State->Suit);
		colony::Sim* FightSim = const_cast<colony::Sim*>(Bridge()->GetSim());
		if (!V || !FightSim)
		{
			return;
		}
		const colony::CellPos At{static_cast<int32>(V->x + FMath::Cos(V->yaw) * 2.2f), static_cast<int32>(V->y + FMath::Sin(V->yaw) * 2.2f), 0};
		State->SuitFoe = FightSim->things().spawn("Human", At);
		std::string Error;
		FightSim->fighters().setFaction(State->SuitFoe, 2, Error);
		State->SuitStart = GetWorld()->GetTimeSeconds();
		State->SuitBlows = V->blowsLanded;
	};
	SuitFight.OnFrame = [=, this]()
	{
		const colony::AircraftView* V = Find(State->Suit);
		if (!V)
		{
			return;
		}
		// Taps for the light string (a 0.2 s press every 1.4 s), then one 0.3 s press for the heavy slam: by game
		// time, not frames, so it plays the same at any frame rate (each press spans several sim steps).
		const double T = GetWorld()->GetTimeSeconds() - State->SuitStart;
		colony::PilotCommand Pilot;
		Pilot.pawn = State->Rider;
		Pilot.steer = true;
		Pilot.steerYaw = V->yaw;
		Pilot.fire = T < 4.2 && FMath::Fmod(T, 1.4) < 0.2;
		Pilot.heavy = T >= 4.6 && T < 4.9;
		Bridge()->Submit(Pilot);
		SuitClip();
		Aim(V->x, V->y, 2.0f, 2.0f);
	};
	SuitFight.Verify = [=, this]()
	{
		const colony::AircraftView* V = Find(State->Suit);
		const uint64 Blows = V ? V->blowsLanded - State->SuitBlows : 0;
		if (Blows == 0)
		{
			Fail(TEXT("aircraft_vanguard_fight: no blow landed on the raider"));
		}
		if (Air()->HasArt(State->Suit) && !State->SuitClips.Contains(TEXT("Hammer_Attack")))
		{
			Fail(FString::Printf(TEXT("aircraft_vanguard_fight: no hammer attack clip played (%s)"), *State->SuitClips));
		}
		Notes.Add(FString::Printf(TEXT("aircraft_vanguard_fight: %llu blows landed, clips %s"), static_cast<unsigned long long>(Blows), *State->SuitClips));
	};
	Phases.Add(MoveTemp(SuitFight));

	FPhase SuitWreck;
	SuitWreck.Name = TEXT("aircraft_vanguard_eject");
	SuitWreck.WarmupSeconds = 4.0f;
	SuitWreck.MeasureSeconds = 1.0f;
	SuitWreck.ScreenshotAt = 0.5f;
	SuitWreck.Setup = [=, this]()
	{
		if (colony::Sim* WreckSim = const_cast<colony::Sim*>(Bridge()->GetSim()))
		{
			// Two thirds, then a third: plates come off, it burns; then broken.
			WreckSim->aircraft().damage(State->Suit, 900.0f, colony::kNoEntity);
			Bridge()->StepOnce();
			WreckSim->aircraft().damage(State->Suit, 1.0e6f, colony::kNoEntity);
		}
	};
	SuitWreck.OnFrame = [=, this]()
	{
		if (const colony::AircraftView* V = Find(State->Suit))
		{
			Aim(V->x, V->y, 1.0f, 3.0f);
		}
	};
	SuitWreck.Verify = [=, this]()
	{
		const colony::AircraftView* V = Find(State->Suit);
		const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Rider);
		if (!V || V->phase < static_cast<uint8>(colony::AircraftPhase::Crashing))
		{
			Fail(TEXT("aircraft_vanguard_eject: not wrecked"));
		}
		if (Me && Me->riding != 0)
		{
			Fail(TEXT("aircraft_vanguard_eject: the colonist is still inside"));
		}
		float Behind = 0.0f;
		if (V && Me)
		{
			Behind = -((Me->x - V->x) * FMath::Cos(V->yaw) + (Me->y - V->y) * FMath::Sin(V->yaw));
			if (Behind < 1.0f)
			{
				Fail(FString::Printf(TEXT("aircraft_vanguard_eject: the colonist landed %.1f m behind it, not thrown out of its back"), Behind));
			}
		}
		Notes.Add(FString::Printf(TEXT("aircraft_vanguard_eject: %d pieces, colonist %.1f m behind, ejections %llu"), Air()->GetWreckPieces(State->Suit), Behind,
			static_cast<unsigned long long>(Bridge()->GetSim() ? Bridge()->GetSim()->aircraft().ejections() : 0)));
	};
	Phases.Add(MoveTemp(SuitWreck));

	// 10. The seraph and the two hive insects (pictures; the insects take a hive colour).
	FPhase Hive;
	Hive.Name = TEXT("aircraft_hive");
	Hive.WarmupSeconds = 5.0f;
	Hive.MeasureSeconds = 1.0f;
	Hive.ScreenshotAt = 0.5f;
	Hive.Setup = [=, this]()
	{
		// South of home, inside the map whatever the bike did (no hive building: a tree may stand on its cells; the insects
		// then take the first hive colour).
		const int32 X = State->Home.x;
		const int32 Y = State->Home.y - 14;
		State->HiveAt = colony::CellPos{X, Y, 0};
		Bridge()->Submit(colony::SpawnThingCommand{"Chitinid_Razorwing", colony::CellPos{X - 3, Y, 0}});
		Bridge()->Submit(colony::SpawnThingCommand{"Chitinid_Ravager", colony::CellPos{X, Y, 0}});
		Bridge()->Submit(colony::SpawnThingCommand{"Mech_Seraph", colony::CellPos{X + 4, Y, 0}});
		Bridge()->StepOnce();
	};
	Hive.OnFrame = [=, this]() { Aim(State->HiveAt.x + 0.5f, State->HiveAt.y + 0.5f, 1.0f, 5.0f); };
	Hive.Verify = [=, this]()
	{
		const USimAnimalSubsystem* Animals = GetWorld()->GetSubsystem<USimAnimalSubsystem>();
		const colony::DefDatabase& Defs = *Bridge()->GetDefs();
		int32 Found = 0;
		int32 Tinted = 0;
		for (const colony::ThingView& T : Bridge()->GetCurrentSnapshot().things)
		{
			if (!T.def.valid())
			{
				continue;
			}
			const std::string Name = Defs.get(T.def).defName();
			if (Name == "Chitinid_Razorwing" || Name == "Chitinid_Ravager" || Name == "Mech_Seraph")
			{
				++Found;
				const ASimAnimalActor* Actor = Animals ? Animals->FindAnimal(T.id) : nullptr;
				Tinted += Actor && Actor->IsChitinTinted() ? 1 : 0;
			}
		}
		if (Found != 3)
		{
			Fail(FString::Printf(TEXT("aircraft_hive: %d of the 3 creatures there"), Found));
		}
		Notes.Add(FString::Printf(TEXT("aircraft_hive: %d creatures, %d insects tinted"), Found, Tinted));
		if (IConsoleVariable* Hour = IConsoleManager::Get().FindConsoleVariable(TEXT("Sky.Hour")))
		{
			Hour->Set(-1.0f, ECVF_SetByCode);
		}
		if (IConsoleVariable* Bodies = IConsoleManager::Get().FindConsoleVariable(TEXT("Pawns.MetaHumans")))
		{
			Bodies->Set(0, ECVF_SetByCode);
		}
	};
	Phases.Add(MoveTemp(Hive));
}
