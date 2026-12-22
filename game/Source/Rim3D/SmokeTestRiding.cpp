// Smoke test `riding` (docs/design/riding.md): a colonist gallops on a horse, shoots off to its side with its legs still in the
// saddle, and gets off; then riders, a motorcycle and a buggy with passengers against fighters on foot. Pictures of each at
// noon; the numbers checked are the sim's and where the drawn hips are against the seat.
#include "SmokeTest.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

#include "AircraftSubsystem.h"
#include "AnimalActor.h"
#include "AnimalSubsystem.h"
#include "OverseerPawn.h"
#include "OverseerSubsystem.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "RideDraw.h"
#include "SimSubsystem.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <string>

namespace
{
	const FVector RidingSmokeOrigin(-860000.0, 0.0, 0.0);

	struct FRidingSmokeState
	{
		colony::Entity Rider = colony::kNoEntity;
		colony::Entity Horse = colony::kNoEntity;
		colony::Entity Lead = colony::kNoEntity;
		TArray<colony::Entity> Riders;
		float TopSpeed = 0.0f;
		double WorstGap = 0.0;
		int32 SeatsSeen = 0;
		int32 SeatsMissing = 0;
		float MostTwist = 0.0f;
		int32 GunUp = 0;
	};
}

void USmokeTestSubsystem::BuildRidingPhases()
{
	const TSharedRef<FRidingSmokeState> State = MakeShared<FRidingSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Aim = [this, Bridge](colony::Entity Who, float ZoomNotches)
	{
		const UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>();
		FVector Where;
		if (AOverseerPawn* Camera = Overseer ? Overseer->GetOverseerPawn() : nullptr; Camera && Bridge()->GetBlendedLocation(Who, Where))
		{
			Camera->ResetView();
			Camera->Zoom(ZoomNotches);
			Camera->FocusOn(Where);
			Camera->SnapCamera();
		}
	};
	// The drawn hips against the seat, for one rider this frame.
	const auto WatchSeat = [this, Bridge, State](colony::Entity Who)
	{
		const colony::ThingView* View = Bridge()->GetCurrentSnapshot().find(Who);
		const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
		const ASimPawnActor* Actor = Pawns ? Pawns->FindPawn(Who) : nullptr;
		if (!View || !Actor || !RideDraw::Rides(*View))
		{
			return;
		}
		UAircraftSubsystem::FRiderSeat Seat;
		if (!RideDraw::GetSeat(*GetWorld(), *Bridge(), *View, Seat))
		{
			++State->SeatsMissing;
			return;
		}
		++State->SeatsSeen;
		State->GunUp += RideDraw::HasGunUp(*GetWorld(), *Bridge(), *View) ? 1 : 0;
		State->MostTwist = FMath::Max(State->MostTwist, FMath::Abs(FMath::FindDeltaAngleDegrees(static_cast<float>(Seat.Frame.Rotator().Yaw), static_cast<float>(Actor->GetActorRotation().Yaw))));
		if (const USkeletalMeshComponent* Body = Actor->GetMakeHumanMesh(); Body && Body->GetBoneIndex(TEXT("pelvis")) != INDEX_NONE)
		{
			State->WorstGap = FMath::Max(State->WorstGap, FVector::Dist(Body->GetSocketLocation(TEXT("pelvis")), Seat.Hip));
		}
	};

	FPhase Setup;
	Setup.Name = TEXT("riding_gallop");
	Setup.WarmupSeconds = 6.0f;
	Setup.MeasureSeconds = 2.0f;
	Setup.ScreenshotAt = 1.0f;
	Setup.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>();
		if (!B || !Overseer)
		{
			Fail(TEXT("USimSubsystem or UOverseerSubsystem did not start"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 256;
		Options.bFlatMap = true;
		Options.Scenario = TEXT("Crashlanded");
		B->SetWorldOrigin(RidingSmokeOrigin);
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
		if (!Overseer->EnterOverseerMode())
		{
			Fail(TEXT("The overseer camera did not start"));
			return;
		}
		// Open ground right across the middle.
		colony::Sim* Sim = const_cast<colony::Sim*>(B->GetSim());
		for (int32 Y = 90; Y < 170; ++Y)
		{
			for (int32 X = 20; X < 236; ++X)
			{
				Sim->plants().remove(colony::CellPos{X, Y, 0});
			}
		}
		const colony::CellPos At{40, 110, 0};
		State->Rider = Sim->things().spawn("Human", At);
		State->Horse = Sim->things().spawn("Horse", At);
		Sim->combat().equip(State->Rider, Sim->things().make(Sim->defs().idOf("Things", "Gun_AssaultRifle")));
		B->Submit(colony::SetFactionCommand{State->Rider, 1});
		B->StepOnce();
		B->Submit(colony::ControlPawnCommand{State->Rider});
		B->StepOnce();
		std::string Error;
		if (!Sim->riding().mount(State->Rider, State->Horse, false, Error, true))
		{
			Fail(FString::Printf(TEXT("riding_gallop: could not get on: %hs"), Error.c_str()));
		}
		B->StepOnce();
		B->SetSpeed(1);
	};
	Setup.OnFrame = [=]()
	{
		const colony::ThingView* View = Bridge()->GetCurrentSnapshot().find(State->Rider);
		if (!View)
		{
			return;
		}
		colony::PilotCommand Reins;
		Reins.pawn = State->Rider;
		Reins.fx = 1.0f;
		Reins.boost = true;
		Bridge()->Submit(Reins);
		State->TopSpeed = FMath::Max(State->TopSpeed, FVector2D(View->vx, View->vy).Size() * static_cast<float>(colony::kStepsPerRealSecondAt1x));
		WatchSeat(State->Rider);
		Aim(State->Rider, 7.0f);
	};
	Setup.Verify = [=, this]()
	{
		const USimAnimalSubsystem* Beasts = GetWorld()->GetSubsystem<USimAnimalSubsystem>();
		if (!Beasts || !Beasts->FindAnimal(State->Horse))
		{
			Fail(TEXT("riding_gallop: the horse is not drawn"));
		}
		if (State->TopSpeed < 7.0f || State->SeatsSeen == 0)
		{
			Fail(FString::Printf(TEXT("riding_gallop: top speed %.1f m/s (wanted 7), %d frames in the saddle"), State->TopSpeed, State->SeatsSeen));
		}
		if (State->WorstGap > 35.0)
		{
			Fail(FString::Printf(TEXT("riding_gallop: the drawn hips were up to %.0f cm off the seat"), State->WorstGap));
		}
		Notes.Add(FString::Printf(TEXT("riding_gallop: top %.1f m/s, hips up to %.0f cm off the seat, %d frames seated, %d without a seat"), State->TopSpeed, State->WorstGap,
			State->SeatsSeen, State->SeatsMissing));
	};
	Phases.Add(MoveTemp(Setup));

	// Shooting out to the right of a walking horse: the chest turns, the legs stay.
	FPhase Shoot;
	Shoot.Name = TEXT("riding_shoot");
	Shoot.WarmupSeconds = 3.0f;
	Shoot.MeasureSeconds = 2.0f;
	Shoot.ScreenshotAt = 1.0f;
	Shoot.Setup = [=]()
	{
		State->MostTwist = 0.0f;
		State->GunUp = 0;
	};
	Shoot.OnFrame = [=]()
	{
		const colony::ThingView* View = Bridge()->GetCurrentSnapshot().find(State->Rider);
		if (!View)
		{
			return;
		}
		colony::PilotCommand Reins;
		Reins.pawn = State->Rider;
		Reins.fx = View->x < 225.0f ? 0.4f : 0.0f;
		Bridge()->Submit(Reins);
		if (Bridge()->GetSim()->combat().shotReadyIn(State->Rider) <= 0)
		{
			Bridge()->Submit(colony::ShootCommand{State->Rider, colony::kNoEntity, View->x, View->y + 25.0f, 1.0f, true});
		}
		WatchSeat(State->Rider);
		Aim(State->Rider, 8.0f);
	};
	Shoot.Verify = [=, this]()
	{
		if (State->GunUp == 0 || State->MostTwist < 30.0f)
		{
			Fail(FString::Printf(TEXT("riding_shoot: gun up %d frames, chest turned at most %.0f degrees (wanted 30)"), State->GunUp, State->MostTwist));
		}
		Notes.Add(FString::Printf(TEXT("riding_shoot: gun up %d frames, chest turned up to %.0f degrees"), State->GunUp, State->MostTwist));
		colony::RideCommand Off;
		Off.action = colony::RideAction::Dismount;
		Off.pawn = State->Rider;
		Bridge()->Submit(Off);
	};
	Phases.Add(MoveTemp(Shoot));

	FPhase Down;
	Down.Name = TEXT("riding_off");
	Down.WarmupSeconds = 3.0f;
	Down.MeasureSeconds = 0.5f;
	Down.OnFrame = [=]() { Aim(State->Rider, 7.0f); };
	Down.Verify = [=, this]()
	{
		const colony::ThingView* View = Bridge()->GetCurrentSnapshot().find(State->Rider);
		if (!View || RideDraw::Rides(*View))
		{
			Fail(TEXT("riding_off: still on the horse"));
		}
		Bridge()->Submit(colony::ControlPawnCommand{});
	};
	Phases.Add(MoveTemp(Down));

	// Everyone by themselves: four on horses, a motorcycle and a buggy with a passenger each, against eight on foot.
	FPhase Battle;
	Battle.Name = TEXT("riding_battle");
	Battle.WarmupSeconds = 8.0f;
	Battle.MeasureSeconds = 3.0f;
	Battle.ScreenshotAt = 1.0f;
	Battle.Setup = [=, this]()
	{
		State->WorstGap = 0.0;
		State->SeatsSeen = 0;
		State->SeatsMissing = 0;
		State->GunUp = 0;
		colony::Sim* Sim = const_cast<colony::Sim*>(Bridge()->GetSim());
		std::string Error;
		const auto Fighter = [&](int32 X, int32 Y, uint32 Side)
		{
			const colony::Entity Pawn = Sim->things().spawn("Human", colony::CellPos{X, Y, 0});
			Sim->combat().equip(Pawn, Sim->things().make(Sim->defs().idOf("Things", "Gun_AssaultRifle")));
			Bridge()->Submit(colony::SetFactionCommand{Pawn, Side});
			return Pawn;
		};
		for (int32 I = 0; I < 4; ++I)
		{
			const colony::Entity Pawn = Fighter(70, 118 + I * 4, 2);
			const colony::Entity Beast = Sim->things().spawn("Horse", colony::CellPos{70, 118 + I * 4, 0});
			if (!Sim->riding().mount(Pawn, Beast, false, Error, true))
			{
				Fail(FString::Printf(TEXT("riding_battle: could not get on: %hs"), Error.c_str()));
			}
			State->Riders.Add(Pawn);
		}
		for (int32 I = 0; I < 2; ++I)
		{
			uint32_t Craft = 0;
			const int32 Y = 138 + I * 6;
			Sim->aircraft().spawn(Sim->defs().idOf("Things", I == 0 ? "Vehicle_Motorcycle" : "Vehicle_Buggy"), 70.5f, static_cast<float>(Y) + 0.5f, 0.0f, 2, Craft, Error);
			for (int32 Seat = 0; Seat < 2; ++Seat)
			{
				const colony::Entity Pawn = Fighter(70, Y, 2);
				if (!Sim->riding().mountCraft(Pawn, Craft, 255, false, Error))
				{
					Fail(FString::Printf(TEXT("riding_battle: could not get in: %hs"), Error.c_str()));
				}
				State->Riders.Add(Pawn);
			}
		}
		for (int32 I = 0; I < 8; ++I)
		{
			Fighter(112, 118 + I * 4, 3);
		}
		State->Lead = State->Riders[0];
	};
	Battle.OnFrame = [=]()
	{
		for (const colony::Entity Who : State->Riders)
		{
			WatchSeat(Who);
			const colony::ThingView* View = Bridge()->GetCurrentSnapshot().find(Who);
			const colony::ThingView* Lead = Bridge()->GetCurrentSnapshot().find(State->Lead);
			if (View && RideDraw::Rides(*View) && (!Lead || !RideDraw::Rides(*Lead)))
			{
				State->Lead = Who;  // the picture follows one that is still up
			}
		}
		Aim(State->Lead, 4.0f);
	};
	Battle.Verify = [=, this]()
	{
		if (State->SeatsSeen == 0 || State->GunUp == 0 || State->WorstGap > 45.0)
		{
			Fail(FString::Printf(TEXT("riding_battle: %d seats drawn, gun up in %d, hips up to %.0f cm off"), State->SeatsSeen, State->GunUp, State->WorstGap));
		}
		Notes.Add(FString::Printf(TEXT("riding_battle: %d seats drawn (%d missing), gun up in %d, hips up to %.0f cm off the seat"), State->SeatsSeen, State->SeatsMissing, State->GunUp,
			State->WorstGap));
	};
	Phases.Add(MoveTemp(Battle));
}
