// Smoke test `riding` (docs/design/riding.md): a colonist gallops on a horse, shoots off to its side with its legs still in the
// saddle, and gets off; a utahraptor and a T-rex with somebody up; then riders, a motorcycle and a buggy with passengers against fighters on foot. Pictures of each at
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
#include "ColonySim/Animals.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/MountCalls.h"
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
		TMap<uint32, FVector> LastHip;  // each rider's seat a frame ago
		TArray<colony::Entity> Giants;  // a rider, its animal, a rider, its animal
		float TopSpeed = 0.0f;
		TMap<uint32, int32> FramesUp;
		double WorstGap = 0.0;
		FString WorstAt;
		int32 SeatsSeen = 0;
		int32 SeatsMissing = 0;
		float MostTwist = 0.0f;
		int32 GunUp = 0;
		int32 Climbs = 0;
		int32 TackSeen = 0;
		int32 ReinsSeen = 0;
		float CallFrom = 0.0f;  // metres
		float CallNow = 0.0f;
		float CallTop = 0.0f;
	};
}

void USmokeTestSubsystem::BuildRidingPhases()
{
	// No limit here: the big animals' phase must stay under the 3 s after which an idle rider gets off.
	MaxPhaseStep = 0.0f;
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
		if (!View || !Actor || !RideDraw::Rides(*View) || View->climbing != 0)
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
			// The body may have been drawn before this frame's step: then it sits where the seat was a frame ago. At a gallop that is
			// half a metre at 30 frames a second.
			const FVector Hips = Body->GetSocketLocation(TEXT("pelvis"));
			const uint32 Key = static_cast<uint32>(entt::to_integral(Who));
			const FVector* const Before = State->LastHip.Find(Key);
			const double Gap = FMath::Min(FVector::Dist(Hips, Seat.Hip), Before ? FVector::Dist(Hips, *Before) : UE_BIG_NUMBER);
			// Put into the saddle at once (no climb), a body shows its old pose until its bones are worked out again: from the fourth frame on.
			if (int32& Frames = State->FramesUp.FindOrAdd(Key); ++Frames > 3 && Gap > State->WorstGap)
			{
				State->WorstGap = Gap;
				State->WorstAt = FString::Printf(TEXT("frame %d of rider %u, %.1f s into the phase, %s off"), Frames, Key, PhaseTime, *(Hips - Seat.Hip).ToCompactString());
			}
			State->LastHip.Add(Key, Seat.Hip);
		}
	};

	// The saddle and the reins on the horse this frame.
	const auto WatchTack = [this, State]()
	{
		const USimAnimalSubsystem* Beasts = GetWorld()->GetSubsystem<USimAnimalSubsystem>();
		const ASimAnimalActor* Horse = Beasts ? Beasts->FindAnimal(State->Horse) : nullptr;
		State->TackSeen += Horse && Horse->GetTack() && Horse->GetTack()->IsVisible() ? 1 : 0;
		State->ReinsSeen += Horse && Horse->GetReins() && Horse->GetReins()->IsVisible() ? 1 : 0;
	};

	// The game first, the rider a phase later: a game that starts with somebody under control already is taken for a loaded
	// one, and the player's own view (UProtagonistSubsystem) then holds the reins with no key down (PR 730).
	FPhase Start;
	Start.Name = TEXT("riding_start");
	Start.WarmupSeconds = 0.5f;
	Start.MeasureSeconds = 0.5f;
	Start.Setup = [=, this]()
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
	};
	Phases.Add(MoveTemp(Start));

	FPhase Setup;
	Setup.Name = TEXT("riding_gallop");
	Setup.WarmupSeconds = 6.0f;
	Setup.MeasureSeconds = 2.0f;
	Setup.ScreenshotAt = 1.0f;
	Setup.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !B->GetSim())
		{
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
		// One of the scenario's own people: only a colonist can be controlled.
		for (const colony::Entity Pawn : Sim->things().registry().view<const colony::Colonist, const colony::Position>())
		{
			State->Rider = Pawn;
			colony::Position& Pos = Sim->things().registry().get<colony::Position>(Pawn);
			Pos.x = At.x + 0.5f;
			Pos.y = At.y + 0.5f;
			break;
		}
		if (State->Rider == colony::kNoEntity)
		{
			Fail(TEXT("riding_gallop: no colonist to ride"));
			return;
		}
		State->Horse = Sim->things().spawn("Horse", At);
		// The colony's own tame horse: a wild one can be sat on here, but never comes when called (riding_call).
		if (colony::Animal* Beast = Sim->things().registry().try_get<colony::Animal>(State->Horse))
		{
			Beast->wild = false;
		}
		Sim->combat().equip(State->Rider, Sim->things().make(Sim->defs().idOf("Things", "Gun_AssaultRifle")));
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
		WatchTack();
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
		if (State->TackSeen == 0 || State->ReinsSeen == 0)
		{
			Fail(FString::Printf(TEXT("riding_gallop: saddle drawn in %d frames, reins in %d (art steps animal-tack and animal-art)"), State->TackSeen, State->ReinsSeen));
		}
		if (State->WorstGap > 35.0)
		{
			Fail(FString::Printf(TEXT("riding_gallop: the drawn hips were up to %.0f cm off the seat (%s)"), State->WorstGap, *State->WorstAt));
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
	};
	Phases.Add(MoveTemp(Shoot));

	// Reined in first: from a horse still walking on, the rider jumps off without a clip.
	FPhase Halt;
	Halt.Name = TEXT("riding_halt");
	Halt.WarmupSeconds = 1.8f;
	Halt.MeasureSeconds = 0.4f;
	Halt.OnFrame = [=]()
	{
		colony::PilotCommand Reins;
		Reins.pawn = State->Rider;
		Bridge()->Submit(Reins);
		Aim(State->Rider, 9.0f);
	};
	Halt.Verify = [=]()
	{
		colony::RideCommand Off;
		Off.action = colony::RideAction::Dismount;
		Off.pawn = State->Rider;
		Bridge()->Submit(Off);
	};
	Phases.Add(MoveTemp(Halt));

	// Off the horse, and on again by itself: a clip each time (docs/design/riding.md "Getting on and off").
	const auto Climbs = [this, State]()
	{
		const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
		const ASimPawnActor* Actor = Pawns ? Pawns->FindPawn(State->Rider) : nullptr;
		return Actor ? Actor->GetRideClimbsPlayed() : 0;
	};
	FPhase Down;
	Down.Name = TEXT("riding_off");
	Down.WarmupSeconds = 1.6f;
	Down.MeasureSeconds = 7.0f;
	Down.ScreenshotAt = 0.1f;
	Down.OnFrame = [=]() { Aim(State->Rider, 9.0f); };
	Down.Verify = [=, this]()
	{
		const colony::ThingView* View = Bridge()->GetCurrentSnapshot().find(State->Rider);
		if (!View || RideDraw::Rides(*View) || View->climbing != 0)
		{
			Fail(TEXT("riding_off: still on the horse"));
		}
		State->Climbs = Climbs();
		if (State->Climbs == 0)
		{
			Fail(TEXT("riding_off: got off without a clip (MountHorse, DismountHorse in assets/animations.json)"));
		}
		std::string Error;
		if (!const_cast<colony::Sim*>(Bridge()->GetSim())->riding().mount(State->Rider, State->Horse, true, Error, true))
		{
			Fail(FString::Printf(TEXT("riding_on: could not get on: %hs"), Error.c_str()));
		}
	};
	Phases.Add(MoveTemp(Down));

	FPhase Up;
	Up.Name = TEXT("riding_on");
	Up.WarmupSeconds = 1.6f;
	Up.MeasureSeconds = 9.0f;
	Up.ScreenshotAt = 0.1f;
	Up.OnFrame = [=]() { Aim(State->Rider, 9.0f); };
	Up.Verify = [=, this]()
	{
		const colony::ThingView* View = Bridge()->GetCurrentSnapshot().find(State->Rider);
		if (!View || !RideDraw::Rides(*View) || View->climbing != 0 || Climbs() <= State->Climbs)
		{
			Fail(FString::Printf(TEXT("riding_on: %s, %d clips played"), View && RideDraw::Rides(*View) ? TEXT("on the horse") : TEXT("not on the horse"), Climbs() - State->Climbs));
		}
		Notes.Add(FString::Printf(TEXT("riding_on: %d clips played getting off and on"), Climbs()));
		Bridge()->Submit(colony::ControlPawnCommand{});
	};
	Phases.Add(MoveTemp(Up));

	// The player's own horse called from a way off (docs/design/mount-calls.md): it runs up by itself and stops beside them. New, so it
	// only notes what it saw (docs/setup/record-only-checks.md).
	FPhase Call;
	Call.Name = TEXT("riding_call");
	Call.WarmupSeconds = 1.0f;
	Call.MeasureSeconds = 9.0f;
	Call.ScreenshotAt = 3.0f;
	Call.Setup = [=, this]()
	{
		State->Climbs = 0;
		State->CallFrom = 0.0f;
		State->CallNow = 0.0f;
		State->CallTop = 0.0f;
		colony::Sim* Sim = const_cast<colony::Sim*>(Bridge()->GetSim());
		std::string Error;
		Sim->riding().dismount(State->Rider, Error);
		if (colony::Position* At = Sim->things().registry().try_get<colony::Position>(State->Horse))
		{
			const colony::Position Rider = Sim->things().registry().get<colony::Position>(State->Rider);
			At->x = Rider.x > 60.0f ? Rider.x - 45.0f : Rider.x + 45.0f;
			At->y = Rider.y;
		}
		Bridge()->Submit(colony::ControlPawnCommand{State->Rider});
	};
	Call.OnFrame = [=, this]()
	{
		const colony::ThingView* Horse = Bridge()->GetCurrentSnapshot().find(State->Horse);
		const colony::ThingView* Rider = Bridge()->GetCurrentSnapshot().find(State->Rider);
		if (!Horse || !Rider)
		{
			return;
		}
		State->CallNow = FMath::Sqrt(FMath::Square(Horse->x - Rider->x) + FMath::Square(Horse->y - Rider->y));
		State->CallTop = FMath::Max(State->CallTop, FMath::Sqrt(Horse->vx * Horse->vx + Horse->vy * Horse->vy));
		if (++State->Climbs == 10)  // a few frames on, when the player has the body in hand
		{
			State->CallFrom = State->CallNow;
			colony::MountCallCommand Command;
			Bridge()->Submit(Command);
		}
		Aim(State->Horse, 9.0f);
	};
	Call.Verify = [=, this]()
	{
		Notes.Add(FString::Printf(TEXT("riding_call: called from %.0f m, %.1f m off at the end, top speed %.2f"), State->CallFrom, State->CallNow, State->CallTop));
		Bridge()->Submit(colony::ControlPawnCommand{});
	};
	Phases.Add(MoveTemp(Call));

	// A utahraptor and a T-rex, saddled, each with somebody up. Shorter than the 3 s after which an idle rider gets off.
	FPhase Giants;
	Giants.Name = TEXT("riding_giants");
	Giants.WarmupSeconds = 1.5f;
	Giants.MeasureSeconds = 0.8f;
	Giants.ScreenshotAt = 0.3f;
	Giants.Setup = [=, this]()
	{
		State->WorstGap = 0.0;
		State->SeatsSeen = 0;
		State->TackSeen = 0;
		colony::Sim* Sim = const_cast<colony::Sim*>(Bridge()->GetSim());
		for (int32 I = 0; I < 2; ++I)
		{
			const colony::CellPos At{150 + I * 9, 120, 0};
			const colony::Entity Pawn = Sim->things().spawn("Human", At);
			const colony::Entity Beast = Sim->things().spawn(I == 0 ? "Utahraptor" : "TRex", At);
			Bridge()->Submit(colony::SetFactionCommand{Pawn, 1});
			std::string Error;
			if (!Sim->riding().mount(Pawn, Beast, false, Error, true))
			{
				Fail(FString::Printf(TEXT("riding_giants: could not get on: %hs"), Error.c_str()));
			}
			State->Giants.Add(Pawn);
			State->Giants.Add(Beast);
		}
	};
	Giants.OnFrame = [=, this]()
	{
		const USimAnimalSubsystem* Beasts = GetWorld()->GetSubsystem<USimAnimalSubsystem>();
		for (int32 I = 0; I + 1 < State->Giants.Num(); I += 2)
		{
			WatchSeat(State->Giants[I]);
			const ASimAnimalActor* Beast = Beasts ? Beasts->FindAnimal(State->Giants[I + 1]) : nullptr;
			State->TackSeen |= Beast && Beast->GetTack() && Beast->GetTack()->IsVisible() ? 1 << (I / 2) : 0;
		}
		if (State->Giants.Num() > 0)
		{
			Aim(State->Giants[0], 3.0f);
		}
	};
	Giants.Verify = [=, this]()
	{
		if (State->SeatsSeen == 0 || State->TackSeen != 3 || State->WorstGap > 45.0)
		{
			Fail(FString::Printf(TEXT("riding_giants: %d seats drawn, saddles %d (3 is both), hips up to %.0f cm off"), State->SeatsSeen, State->TackSeen, State->WorstGap));
		}
		Notes.Add(FString::Printf(TEXT("riding_giants: %d seats drawn, hips up to %.0f cm off the seat"), State->SeatsSeen, State->WorstGap));
		// Gone before the battle: they are not in it.
		colony::Sim* Sim = const_cast<colony::Sim*>(Bridge()->GetSim());
		for (const colony::Entity Gone : State->Giants)
		{
			Sim->things().destroy(Gone);
		}
	};
	Phases.Add(MoveTemp(Giants));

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
		for (const colony::Entity Who : State->Riders)
		{
			if (colony::Rider* const Up = Sim->things().registry().try_get<colony::Rider>(Who))
			{
				Up->stay = true;  // a mounted attack: the others get off to fight
			}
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
