// Smoke test `flight` (docs/design/flight.md): a jungle colony under floating rocks; a harpies' nest on one of them, then a raid
// of theirs in the air (bodies in the flight pose, wings open), their attack from it, and a Serpentrix carrying somebody in its arms.
#include "SmokeTest.h"

#include "BodyCarrySubsystem.h"
#include "BodyTubes.h"
#include "Components/SkeletalMeshComponent.h"
#include "HoldDraw.h"
#include "KinArt.h"
#include "KinHead.h"
#include "NestSubsystem.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"
#include "SkyRocksSubsystem.h"
#include "SkySubsystem.h"

#include "ColonySim/ArmsHold.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Flight.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Map.h"
#include "ColonySim/Nests.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/SkyRocks.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

namespace
{
	struct FFlightSmokeState
	{
		colony::Entity Flyer = colony::kNoEntity;
		int32 Flying = 0;       // the most in the air at once
		int32 Posed = 0;        // of the flyers drawn near, the most in the flight pose
		float Highest = 0.0f;
		int32 Blows = 0;
		int32 Held = 0;
		TSet<uint32> Winged;
		TSet<uint32> Drawn;
	};

	/** Phase 4: somebody carried off in both arms. */
	struct FFlightArmsState
	{
		colony::Entity Carrier = colony::kNoEntity;
		colony::Entity Prey = colony::kNoEntity;
		int32 Stage = 0;        // 0 on its way to them, 1 has them and is on the ground or in the air, 2 laying them down, 3 done
		float Clock = 0.0f;     // in the stage
		float NextBlow = 0.0f;
		int32 HeldFrames = 0;
		int32 AloftFrames = 0;
		float Highest = 0.0f;
		float WorstJump = 0.0f; // cm over what the frame's time allows, of the held hips against the carrier's
		float Farthest = 0.0f;  // held hips from the carrier's chest while in the air, cm
		FVector LastApart = FVector::ZeroVector;
		float LastPassed = 0.0f;  // the frame before: a pose seen now was made with its length
		float BeforePassed = 0.0f;  // and the one before that: whoever is carried goes after the chest as drawn then, a frame later
		bool bLast = false;
		double HeadSize = 0.0;  // the carrier's head as drawn, times its art
		FString WorstAt;  // the frame of the worst jump and the one before it, in numbers
		FString LastAt;
		float LastSeatYaw = 0.0f;   // the carrying chest, and how far it turned in the frame before
		float LastSeatTurn = 0.0f;
		int32 Shakes = 0;           // frames in which it turned back what it had just turned, both more than 8 degrees
	};

	/** Somebody put on the map as a bare thing has no looks: no body of its own is drawn, and it can't become another people. */
	void FlightSmokeGiveLooks(colony::Sim& Sim, colony::Entity Who)
	{
		colony::PawnLooks Looks;
		std::string Error;
		colony::generateLooks(Sim.defs(), 7, false, "Baseline", Looks, Error);
		Sim.things().registry().emplace_or_replace<colony::PawnLooks>(Who, std::move(Looks));
	}
}

void USmokeTestSubsystem::BuildFlightPhases()
{
	const TSharedRef<FFlightSmokeState> State = MakeShared<FFlightSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Nests = [this]() { return GetWorld()->GetSubsystem<UNestSubsystem>(); };
	const auto Look = [](const FVector& From, const FVector& To) { return (To - From).Rotation(); };

	// 1. The nest on a floating rock.
	FPhase Nest;
	Nest.Name = TEXT("flight_nest");
	Nest.WarmupSeconds = 6.0f;
	Nest.MeasureSeconds = 2.0f;
	Nest.Ready = [=]() { return Nests() && Nests()->GetDrawn() > 0; };
	Nest.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !Nests())
		{
			Fail(TEXT("USimSubsystem or UNestSubsystem did not start"));
			return;
		}
		B->SetWorldOrigin(FVector::ZeroVector);
		for (const uint64 Seed : {5ull, 8ull, 21ull, 42ull, 7ull, 3ull})
		{
			FSimStartOptions Options;
			Options.Seed = Seed;
			Options.MapSize = 400;
			Options.Scenario = TEXT("CrashlandedRainforest");  // the rocks hang over tropical land only
			Options.bWorld = true;
			Options.WorldSeed = Seed;
			if (!B->StartSim(Options))
			{
				Fail(TEXT("The game's data did not load"));
				return;
			}
			if (!B->GetSim()->map().skyRocks().nests().empty())
			{
				break;
			}
		}
		if (B->GetSim()->map().skyRocks().nests().empty())
		{
			Fail(TEXT("flight_nest: none of the seeds tried has a place for a nest"));
			return;
		}
		B->SetSpeed(1);
		if (USkySubsystem* Light = GetWorld()->GetSubsystem<USkySubsystem>())
		{
			Light->SetHourOverride(9.0f);
		}
		const colony::SkyNest& At = B->GetSim()->map().skyRocks().nests().front();
		const FVector Middle(At.x * 100.0, At.y * 100.0, At.z * 100.0);
		const FVector Eye = Middle + FVector(620.0, -520.0, 330.0);
		ViewFrom(Eye, Look(Eye, Middle));
	};
	Nest.Verify = [=, this]()
	{
		PhaseNumbers.Add(TEXT("nests"), Nests()->GetDrawn());
		if (!Nests()->HasModel())
		{
			Fail(TEXT("flight_nest: the nest has no model (run the harpy-nest and harpy-nest-art steps)"));
		}
		if (Nests()->GetDrawn() != static_cast<int32>(Bridge()->GetCurrentSnapshot().nests.size()))
		{
			Fail(TEXT("flight_nest: not every nest is drawn"));
		}
	};
	Phases.Add(Nest);

	// Follows a flyer from beside and a little over it, and counts what is seen.
	const auto Follow = [=, this]()
	{
		const colony::Snapshot& Now = Bridge()->GetCurrentSnapshot();
		const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
		const colony::ThingView* Best = Now.find(State->Flyer);
		int32 Flying = 0;
		int32 Posed = 0;
		for (const colony::ThingView& View : Now.things)
		{
			State->Held += View.heldBy != colony::kNoEntity ? 1 : 0;
			if (!View.flying.on)
			{
				continue;
			}
			++Flying;
			State->Highest = FMath::Max(State->Highest, View.flying.lift);
			State->Blows += View.flying.sinceBlow >= 0 ? 1 : 0;  // frames with a blow just struck: one frame may be many steps
			if (!Best || !Best->flying.on || (View.flying.strikeIn > 0 && Best->flying.strikeIn <= 0 && Best->flying.sinceBlow < 0))
			{
				Best = &View;
			}
			if (const ASimPawnActor* Actor = Pawns ? Pawns->FindPawn(View.id) : nullptr)
			{
				State->Drawn.Add(static_cast<uint32>(entt::to_integral(View.id)));
				Posed += Actor->GetFlightWeight() > 0.9f ? 1 : 0;
				if (Actor->GetHarpyWings())
				{
					State->Winged.Add(static_cast<uint32>(entt::to_integral(View.id)));
				}
			}
		}
		State->Flying = FMath::Max(State->Flying, Flying);
		State->Posed = FMath::Max(State->Posed, Posed);
		FVector At;
		if (Best && Best->flying.on && Bridge()->GetBlendedLocation(Best->id, At))
		{
			State->Flyer = Best->id;
			const FVector Ahead(FMath::Cos(Best->flying.yaw), FMath::Sin(Best->flying.yaw), 0.0);
			const FVector Eye = At + FVector(-Ahead.Y, Ahead.X, 0.0) * 620.0 + Ahead * 260.0 + FVector(0.0, 0.0, 220.0);
			ViewFrom(Eye, Look(Eye, At + FVector(0.0, 0.0, 90.0)));
		}
	};

	// 2. A raid of theirs, on the way from the nest.
	FPhase Raid;
	Raid.Name = TEXT("flight_raid");
	Raid.WarmupSeconds = 8.0f;
	Raid.MeasureSeconds = 4.0f;
	Raid.Ready = [=]() { return State->Posed > 0; };
	Raid.OnFrame = Follow;
	Raid.Setup = [=]()
	{
		Bridge()->Submit(colony::StartStrategyRaidCommand{"HarpyFeral", 300.0f, -1, "Assault", -1.0f});
	};
	Raid.Verify = [=, this]()
	{
		PhaseNumbers.Add(TEXT("flying"), State->Flying);
		PhaseNumbers.Add(TEXT("posed"), State->Posed);
		PhaseNumbers.Add(TEXT("highestM"), State->Highest);
		if (State->Flying == 0 || State->Posed == 0)
		{
			Fail(FString::Printf(TEXT("flight_raid: %d harpies in the air, %d of them in the flight pose"), State->Flying, State->Posed));
		}
	};
	Phases.Add(Raid);

	// 3. Among the colonists: they come down on them, and somebody may be lifted.
	FPhase Attack;
	Attack.Name = TEXT("flight_attack");
	Attack.WarmupSeconds = 10.0f;
	Attack.MeasureSeconds = 10.0f;
	Attack.Ready = [=]() { return State->Blows > 0; };
	// The first blow lands two to three and a half minutes of the game after they set out: hurried on until then, however
	// slow the PC draws (a blow stays to be seen for 60 steps).
	Attack.OnFrame = [=]()
	{
		Follow();
		for (int32 Step = 0; Step < 10 && State->Blows == 0; ++Step)
		{
			Bridge()->StepOnce();
		}
	};
	Attack.Verify = [=, this]()
	{
		PhaseNumbers.Add(TEXT("blows"), State->Blows);
		PhaseNumbers.Add(TEXT("heldFrames"), State->Held);
		PhaseNumbers.Add(TEXT("winged"), State->Winged.Num());
		if (State->Blows == 0)
		{
			Fail(TEXT("flight_attack: not one blow from the air"));
		}
		if (State->Winged.Num() < State->Drawn.Num())
		{
			Fail(FString::Printf(TEXT("flight_attack: %d of %d flyers were drawn without wings"), State->Drawn.Num() - State->Winged.Num(), State->Drawn.Num()));
		}
	};
	Phases.Add(Attack);

	// 4. A Serpentrix gathers somebody up in both arms, flies off with them, lands and lays them down (docs/design/flight.md
	// "In its arms"): the held body stays before the chest and never jumps (the no-pop rule).
	const TSharedRef<FFlightArmsState> Arms = MakeShared<FFlightArmsState>();
	const auto SimOf = [=]() -> colony::Sim* { return Bridge() ? const_cast<colony::Sim*>(Bridge()->GetSim()) : nullptr; };
	FPhase Carry;
	Carry.Name = TEXT("flight_arms");
	Carry.WarmupSeconds = 4.0f;
	Carry.MeasureSeconds = 22.0f;
	Carry.ScreenshotAt = 4.0f;
	Carry.Ready = [=]() { return Arms->HeldFrames > 0; };
	Carry.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 128;
		Options.bFlatMap = true;
		Options.Scenario = TEXT("Crashlanded");
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetSpeed(1);
		colony::Sim* Sim = SimOf();
		for (int32 X = 0; X < Options.MapSize; ++X)
		{
			for (int32 Y = 0; Y < Options.MapSize; ++Y)
			{
				Sim->plants().remove(colony::CellPos{X, Y, 0});
			}
		}
		Arms->Carrier = Sim->things().spawn("Human", colony::CellPos{44, 64, 0});
		Arms->Prey = Sim->things().spawn("Human", colony::CellPos{70, 64, 0});
		if (Arms->Carrier == colony::kNoEntity || Arms->Prey == colony::kNoEntity)
		{
			Fail(TEXT("flight_arms: nobody to carry or be carried"));
			return;
		}
		FlightSmokeGiveLooks(*Sim, Arms->Carrier);
		FlightSmokeGiveLooks(*Sim, Arms->Prey);
		B->Submit(colony::SetLineageCommand{Arms->Carrier, "Serpentrix"});
	};
	Carry.OnFrame = [=, this]()
	{
		colony::Sim* Sim = SimOf();
		if (!Sim || !Sim->things().spawned(Arms->Carrier) || !Sim->things().spawned(Arms->Prey))
		{
			return;
		}
		const float Passed = GetWorld()->GetDeltaSeconds();
		Arms->Clock += Passed;
		colony::FlightSystem& Air = Sim->flight();
		const colony::ThingView* Prey = Bridge()->GetCurrentSnapshot().find(Arms->Prey);
		const bool bHas = Air.carries(Arms->Carrier, Arms->Prey);
		const auto Next = [Arms](int32 Stage)
		{
			Arms->Stage = Stage;
			Arms->Clock = 0.0f;
		};
		if (Arms->Stage == 0)
		{
			if (bHas)
			{
				// Long enough in its arms for the whole flight: by itself it lets go after 13 s, or higher than 7 m.
				Sim->things().registry().get<colony::Flight>(Arms->Carrier).dropAt = Sim->time().steps + 100000;
				Next(1);
			}
			else if (Prey && !Prey->downed && !Prey->dead && Arms->Clock > Arms->NextBlow)
			{
				Bridge()->Submit(colony::DamagePawnCommand{Arms->Prey, "Blunt", 7.0f, -1});
				Arms->NextBlow = Arms->Clock + 0.2f;
			}
			else if (Prey && Prey->downed)
			{
				// Up first, then down beside them; asked again until it is on its way.
				if (Air.aloft(Arms->Carrier))
				{
					Air.fetch(Arms->Carrier, Arms->Prey);
				}
				else
				{
					Air.takeOff(Arms->Carrier, 70.0f, 64.0f);
				}
			}
		}
		else if (Arms->Stage == 1)
		{
			if (Air.aloft(Arms->Carrier))
			{
				if (Arms->Clock < 9.0f)
				{
					Air.flyTo(Arms->Carrier, 95.0f, 64.0f, 4.0f);
				}
				else
				{
					Air.land(Arms->Carrier, 90.0f, 70.0f);
				}
			}
			else if (!Air.gripping(Arms->Carrier))
			{
				if (Arms->Clock < 6.0f)
				{
					Air.takeOff(Arms->Carrier, 95.0f, 64.0f);
				}
				else
				{
					Air.putDown(Arms->Carrier);
					Next(2);
				}
			}
		}
		else if (Arms->Stage == 2 && !bHas)
		{
			Next(3);
		}

		// What is seen of it: from ahead and beside.
		const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
		const ASimPawnActor* Bearer = Pawns ? Pawns->FindPawn(Arms->Carrier) : nullptr;
		const ASimPawnActor* Borne = Pawns ? Pawns->FindPawn(Arms->Prey) : nullptr;
		if (!Bearer || !Borne || !Bearer->GetBody() || !Borne->GetBody())
		{
			return;
		}
		const FVector Chest = Bearer->GetBody()->GetSocketLocation(TEXT("spine_03"));
		const FVector Hips = Borne->GetBody()->GetSocketLocation(TEXT("pelvis"));
		const FVector Ahead = Bearer->GetActorForwardVector().GetSafeNormal2D();
		const FVector Eye = Chest + Ahead * 330.0 + FVector(-Ahead.Y, Ahead.X, 0.0) * 260.0 + FVector(0.0, 0.0, 60.0);
		ViewFrom(Eye, Look(Eye, Chest - FVector(0.0, 0.0, 25.0)));
		const FVector Apart = Hips - Bearer->GetBody()->GetSocketLocation(TEXT("pelvis"));
		if (!bHas)
		{
			Arms->bLast = false;
			return;
		}
		++Arms->HeldFrames;
		if (const USkeletalMeshComponent* Drawn = Bearer->GetMakeHumanMesh())
		{
			Arms->HeadSize = BodyTubes::Thickness(*Drawn, TEXT("head"));
		}
		if (Arms->bLast)
		{
			// They are gathered up in under a second, and swing round with the carrier as it turns.
			const float Allowed = 12.0f + 450.0f * FMath::Max(Passed, Arms->LastPassed);
			Arms->WorstJump = FMath::Max(Arms->WorstJump, static_cast<float>(FVector::Dist(Apart, Arms->LastApart)) - Allowed);
		}
		Arms->LastApart = Apart;
		Arms->LastPassed = Passed;
		Arms->bLast = true;
		if (Air.aloft(Arms->Carrier))
		{
			++Arms->AloftFrames;
			Arms->Highest = FMath::Max(Arms->Highest, Air.of(Arms->Carrier)->lift);
			Arms->Farthest = FMath::Max(Arms->Farthest, static_cast<float>(FVector::Dist(Hips, Chest)));
		}
	};
	Carry.Verify = [=, this]()
	{
		PhaseNumbers.Add(TEXT("armsFrames"), Arms->HeldFrames);
		PhaseNumbers.Add(TEXT("armsAloft"), Arms->AloftFrames);
		PhaseNumbers.Add(TEXT("armsHighestM"), Arms->Highest);
		PhaseNumbers.Add(TEXT("armsFarthestCm"), Arms->Farthest);
		PhaseNumbers.Add(TEXT("armsWorstJumpCm"), Arms->WorstJump);
		PhaseNumbers.Add(TEXT("armsHeadSize"), static_cast<float>(Arms->HeadSize));
		// In flight as on the ground a Serpentrix's head is as big as its kin's (KinArt.h; a softer head a little less).
		if (Arms->HeldFrames > 0 && (Arms->HeadSize < 1.0 + 0.6 * (KinHeadSize(KinSerpentrix) - 1.0) || Arms->HeadSize > KinHeadSize(KinSerpentrix) + 0.02))
		{
			Fail(FString::Printf(TEXT("flight_arms: the Serpentrix's head is drawn at %.2f times its size, not %.2f"), Arms->HeadSize, KinHeadSize(KinSerpentrix)));
		}
		if (Arms->HeldFrames == 0 || Arms->AloftFrames == 0)
		{
			Fail(FString::Printf(TEXT("flight_arms: held for %d frames, %d of them in the air"), Arms->HeldFrames, Arms->AloftFrames));
		}
		if (Arms->Farthest > 75.0f)
		{
			Fail(FString::Printf(TEXT("flight_arms: whom it carries was %.0f cm from its chest"), Arms->Farthest));
		}
		if (Arms->WorstJump > 0.0f)
		{
			Fail(FString::Printf(TEXT("flight_arms: whom it carries jumped %.0f cm more in a frame than it may"), Arms->WorstJump));
		}
	};
	Phases.Add(Carry);

	// 5. The same hold by somebody without wings: a friend lies downed, nobody near to fight, and a colonist takes them to bed in
	// both arms (docs/design/pawn-carry.md "In both arms"). From the first touch to the bed the body never jumps.
	const TSharedRef<FFlightArmsState> Front = MakeShared<FFlightArmsState>();
	FPhase Rescue;
	Rescue.Name = TEXT("flight_front");
	Rescue.WarmupSeconds = 4.0f;
	Rescue.MeasureSeconds = 16.0f;
	Rescue.ScreenshotAt = 2.0f;
	Rescue.Ready = [=]() { return Front->HeldFrames > 0; };
	Rescue.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 128;
		Options.bFlatMap = true;
		Options.Scenario = TEXT("Crashlanded");
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetSpeed(1);
		colony::Sim* Sim = SimOf();
		Sim->things().spawn("HospitalBed", colony::CellPos{78, 64, 0});
		Front->Carrier = Sim->things().spawn("Human", colony::CellPos{64, 64, 0});
		Front->Prey = Sim->things().spawn("Human", colony::CellPos{68, 64, 0});
		if (Front->Carrier == colony::kNoEntity || Front->Prey == colony::kNoEntity)
		{
			Fail(TEXT("flight_front: nobody to carry or be carried"));
			return;
		}
		std::string Error;
		for (const colony::Entity Who : {Front->Carrier, Front->Prey})
		{
			FlightSmokeGiveLooks(*Sim, Who);
			Sim->fighters().setFaction(Who, colony::kPlayerFaction, Error);
			Sim->jobs().addWorker(Who);
		}
		for (int32 Hour = 0; Hour < 24; ++Hour)
		{
			B->Submit(colony::SetScheduleCommand{Front->Carrier, Hour, colony::ScheduleKind::Work});
		}
	};
	Rescue.OnFrame = [=, this]()
	{
		const float Passed = GetWorld()->GetDeltaSeconds();
		Front->Clock += Passed;
		const colony::ThingView* Prey = Bridge()->GetCurrentSnapshot().find(Front->Prey);
		if (Prey && !Prey->downed && !Prey->dead && Front->Clock > Front->NextBlow && Front->HeldFrames == 0)
		{
			Bridge()->Submit(colony::DamagePawnCommand{Front->Prey, "Blunt", 7.0f, -1});
			Front->NextBlow = Front->Clock + 0.2f;
		}
		const colony::ThingView* By = Prey && Prey->carriedBy != colony::kNoEntity ? Bridge()->GetCurrentSnapshot().find(Prey->carriedBy) : nullptr;
		const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
		const ASimPawnActor* Bearer = Pawns && By ? Pawns->FindPawn(By->id) : nullptr;
		const ASimPawnActor* Borne = Pawns ? Pawns->FindPawn(Front->Prey) : nullptr;
		if (!By || !By->carryFront || !Bearer || !Borne || !Bearer->GetBody() || !Borne->GetBody() || !Borne->IsRagdollGlued())
		{
			Front->bLast = false;
			return;
		}
		const FVector Chest = Bearer->GetBody()->GetSocketLocation(TEXT("spine_03"));
		const FVector Hips = Borne->GetBody()->GetSocketLocation(TEXT("pelvis"));
		const FVector Ahead = Bearer->GetActorForwardVector().GetSafeNormal2D();
		const FVector Eye = Chest + Ahead * 300.0 + FVector(-Ahead.Y, Ahead.X, 0.0) * 240.0 + FVector(0.0, 0.0, 40.0);
		ViewFrom(Eye, Look(Eye, Chest - FVector(0.0, 0.0, 40.0)));
		++Front->HeldFrames;
		// Where everything is, frame by frame: a jump without these numbers could not be told from a slow frame (2027-01-01).
		float HeldShare = 0.0f;
		const UBodyCarrySubsystem* Carries = GetWorld()->GetSubsystem<UBodyCarrySubsystem>();
		const colony::HoldFrom* Lay = Carries ? Carries->FindArms(entt::to_integral(Prey->id), HeldShare) : nullptr;
		const USkeletalMeshComponent* Shown = HoldDraw::VisibleMesh(*Bearer);
		const FTransform Seat = Shown ? Shown->GetSocketTransform(TEXT("spine_03")) : FTransform::Identity;
		const FVector Stands = Bearer->GetActorLocation();
		const FString At = FString::Printf(TEXT("frame %d, %.0f ms, step %lld, phase %d share %.2f shown %.2f eased %d, hips %.0f %.0f %.0f, seat %.0f %.0f %.0f turned %.0f %.0f %.0f, bearer %.0f %.0f %.0f yaw %.0f, off its spot %.0f"),
			Front->HeldFrames, Passed * 1000.0f, static_cast<long long>(Bridge()->GetSteps()), static_cast<int32>(By->carryPhase), By->carryShare, HeldShare, Lay && Lay->eased ? 1 : 0, Hips.X, Hips.Y, Hips.Z,
			Seat.GetLocation().X, Seat.GetLocation().Y, Seat.GetLocation().Z, Seat.Rotator().Pitch, Seat.Rotator().Yaw, Seat.Rotator().Roll, Stands.X, Stands.Y, Stands.Z, Bearer->GetActorRotation().Yaw, Borne->GetRagdollOffSpot());
		UE_LOG(LogTemp, Display, TEXT("flight_front %s"), *At);
		if (Front->bLast)
		{
			// Over the ground: as fast as a walk and a lift together, no faster.
			const float Over = static_cast<float>(FVector::Dist(Hips, Front->LastApart)) - (12.0f + 900.0f * FMath::Max3(Passed, Front->LastPassed, Front->BeforePassed));
			if (Over > Front->WorstJump)
			{
				Front->WorstJump = Over;
				Front->WorstAt = Front->LastAt + TEXT(" | ") + At;
			}
		}
		const float SeatYaw = static_cast<float>(Seat.Rotator().Yaw);
		const float SeatTurn = Front->bLast ? static_cast<float>(FMath::FindDeltaAngleDegrees(Front->LastSeatYaw, SeatYaw)) : 0.0f;
		Front->Shakes += FMath::Abs(SeatTurn) > 8.0f && FMath::Abs(Front->LastSeatTurn) > 8.0f && SeatTurn * Front->LastSeatTurn < 0.0f ? 1 : 0;
		Front->LastSeatYaw = SeatYaw;
		Front->LastSeatTurn = SeatTurn;
		Front->LastAt = At;
		Front->LastApart = Hips;
		Front->BeforePassed = Front->LastPassed;
		Front->LastPassed = Passed;
		Front->bLast = true;
		if (By->carryPhase == 2)
		{
			++Front->AloftFrames;
			Front->Farthest = FMath::Max(Front->Farthest, static_cast<float>(FVector::Dist(Hips, Chest)));
		}
	};
	Rescue.Verify = [=, this]()
	{
		PhaseNumbers.Add(TEXT("frontFrames"), Front->HeldFrames);
		PhaseNumbers.Add(TEXT("frontWalking"), Front->AloftFrames);
		PhaseNumbers.Add(TEXT("frontFarthestCm"), Front->Farthest);
		PhaseNumbers.Add(TEXT("frontWorstJumpCm"), Front->WorstJump);
		PhaseNumbers.Add(TEXT("frontShakes"), Front->Shakes);
		if (Front->HeldFrames == 0 || Front->AloftFrames == 0)
		{
			Fail(FString::Printf(TEXT("flight_front: in both arms for %d frames, %d of them walking"), Front->HeldFrames, Front->AloftFrames));
		}
		if (Front->Farthest > 75.0f)
		{
			Fail(FString::Printf(TEXT("flight_front: whom they carry was %.0f cm from their chest"), Front->Farthest));
		}
		if (Front->WorstJump > 0.0f)
		{
			Fail(FString::Printf(TEXT("flight_front: whom they carry jumped %.0f cm more in a frame than it may (%s)"), Front->WorstJump, *Front->WorstAt));
		}
	};
	Phases.Add(Rescue);
}
