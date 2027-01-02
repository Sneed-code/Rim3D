// Smoke test `captives` (docs/design/captives.md): people for sale at a market, a slave caravan chained neck to neck and captives tied up
// as in an enemy's base, on a flat map. Everybody held is drawn in something, chains hold, and being let go, hit, put down or killed
// never makes a body jump. What is new here is only written down (docs/setup/record-only-checks.md).
#include "SmokeTest.h"

#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "RestraintSubsystem.h"
#include "SimSubsystem.h"
#include "SkySubsystem.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Errands.h"
#include "ColonySim/Health.h"
#include "ColonySim/Random.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"

#include <algorithm>
#include <string>
#include <vector>

namespace
{
	const FVector CaptivesSmokeOrigin(-3900000.0, 2700000.0, 0.0);
	constexpr int32 CaptivesSmokeMap = 128;
	constexpr double CaptivesSmokeJumpCm = 45.0;  // a joint against the hips in one frame at 8 fps, falling bodies left out
	constexpr double CaptivesSmokeWideCm = 12.0;  // over the chain's own length

	struct FCaptivesSmokeState
	{
		std::vector<colony::Entity> Taken;
		uint32 Market = 0;
		uint32 Caravan = 0;
		colony::Entity Watched = colony::kNoEntity;
		TMap<uint32, FVector> Was[4];
		double Jump = 0.0;
		double Wide = 0.0;
		int32 Held = 0;
		int32 Lines = 0;
		int32 Lying = 0;
		TSet<int32> Motions;
	};
}

void USmokeTestSubsystem::BuildCaptivesPhases()
{
	MaxPhaseStep = 0.1f;
	const TSharedRef<FCaptivesSmokeState> State = MakeShared<FCaptivesSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Pawns = [this]() { return GetWorld()->GetSubsystem<USimPawnSubsystem>(); };
	const auto Irons = [this]() { return GetWorld()->GetSubsystem<URestraintSubsystem>(); };
	const auto Look = [=, this](double Away)
	{
		const ASimPawnActor* Actor = State->Watched != colony::kNoEntity ? Pawns()->FindPawn(State->Watched) : nullptr;
		const FVector At = Actor ? Actor->GetActorLocation() : Bridge()->SimToWorld(60.0f, 62.0f, 0);
		const FVector Eye = At + FVector(Away * 0.7, Away, 130.0);
		ViewFrom(Eye, (At + FVector(0.0, 0.0, 80.0) - Eye).Rotation());
	};
	const auto Watch = [=]()
	{
		static const FName Joints[] = {TEXT("hand_l"), TEXT("hand_r"), TEXT("foot_l"), TEXT("head")};
		for (const colony::ThingView& View : Bridge()->GetCurrentSnapshot().things)
		{
			const ASimPawnActor* Actor = View.category == colony::ThingCategory::Pawn && (View.bound.any() || View.visitor) ? Pawns()->FindPawn(View.id) : nullptr;
			const USkeletalMeshComponent* Mesh = Actor ? Actor->GetDecalMesh() : nullptr;
			if (!Mesh)
			{
				continue;
			}
			const uint32 Id = static_cast<uint32>(entt::to_integral(View.id));
			if (View.bound.any() && View.motion >= 0)
			{
				State->Motions.Add(View.motion);
			}
			for (int32 I = 0; I < 4; ++I)
			{
				const FVector Now = Mesh->GetBoneLocation(Joints[I]) - Mesh->GetBoneLocation(TEXT("pelvis"));
				const FVector* const Last = State->Was[I].Find(Id);
				if (Last && !Actor->IsRagdoll())
				{
					State->Jump = FMath::Max(State->Jump, FVector::Dist(*Last, Now));
				}
				State->Was[I].Add(Id, Now);
			}
		}
		const URestraintSubsystem::FStats& Seen = Irons()->GetStats();
		State->Held = FMath::Max(State->Held, Seen.Held);
		State->Lines = FMath::Max(State->Lines, Seen.Lines);
		State->Lying = FMath::Max(State->Lying, Seen.Lying);
		State->Wide = FMath::Max(State->Wide, Seen.Widest);
	};
	const auto Judge = [=, this]()
	{
		PhaseNumbers.Add(TEXT("captivesHeld"), State->Held);
		PhaseNumbers.Add(TEXT("captivesLines"), State->Lines);
		PhaseNumbers.Add(TEXT("captivesIronsLying"), State->Lying);
		PhaseNumbers.Add(TEXT("captivesMotions"), State->Motions.Num());
		PhaseNumbers.Add(TEXT("captivesJumpCm"), State->Jump);
		PhaseNumbers.Add(TEXT("captivesChainOverCm"), State->Wide);
		if (!Irons()->GetStats().bArt)
		{
			Notes.Add(TEXT("CAPTIVES CHECK (advisory): the restraints' models aren't there (art step captives-art made?)"));
		}
		if (State->Jump > CaptivesSmokeJumpCm)
		{
			Notes.Add(FString::Printf(TEXT("CAPTIVES CHECK (advisory): a hand, foot or head went %.0f cm in one frame"), State->Jump));
		}
		if (State->Wide > CaptivesSmokeWideCm)
		{
			Notes.Add(FString::Printf(TEXT("CAPTIVES CHECK (advisory): chained hands or feet were %.0f cm further apart than their chain"), State->Wide));
		}
	};

	FPhase Start;
	Start.Name = TEXT("captives_start");
	Start.WarmupSeconds = 6.0f;
	Start.MeasureSeconds = 1.0f;
	Start.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !Pawns() || !Irons())
		{
			Fail(TEXT("USimSubsystem, USimPawnSubsystem or URestraintSubsystem did not start"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 17;
		Options.MapSize = CaptivesSmokeMap;
		Options.bFlatMap = true;
		B->SetWorldOrigin(CaptivesSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetSpeed(1);
		if (USkySubsystem* Sky = GetWorld()->GetSubsystem<USkySubsystem>())
		{
			Sky->SetHourOverride(10.0f);
		}
		colony::Sim* Sim = const_cast<colony::Sim*>(B->GetSim());
		colony::SlaveMarketSpots Spots;
		Spots.dealer = colony::CellPos{60, 58, 0};
		Spots.guards = {colony::CellPos{56, 58, 0}};
		for (int32 I = 0; I < 6; ++I)
		{
			Spots.stalls.push_back(colony::CellPos{55 + 2 * I, 62, 0});
		}
		Sim->trade().setMarketSpots(Spots);
		std::string Error;
		if (!Sim->trade().startSlaveMarket("Concord", State->Market, Error))
		{
			Notes.Add(FString::Printf(TEXT("CAPTIVES CHECK (advisory): no market: %s"), UTF8_TO_TCHAR(Error.c_str())));
		}
		Error.clear();
		if (!Sim->trade().startVisit("Concord", colony::VisitKind::Caravan, "PassingSlaver", 0, State->Caravan, Error))
		{
			Notes.Add(FString::Printf(TEXT("CAPTIVES CHECK (advisory): no slave caravan: %s"), UTF8_TO_TCHAR(Error.c_str())));
		}
		// As an enemy's base has them (Sites.h).
		for (int32 I = 0; I < 8; ++I)
		{
			const colony::Entity Pawn = Sim->things().spawn("Human", colony::CellPos{53 + 2 * I, 66, 0});
			Sim->things().registry().emplace<colony::QuestGuest>(Pawn);
			Sim->things().registry().emplace<colony::Visitor>(Pawn);
			State->Taken.push_back(Pawn);
		}
	};
	Start.OnFrame = [=]() { Look(650.0); };
	Start.Verify = []() {};
	Phases.Add(MoveTemp(Start));

	FPhase Stand;
	Stand.Name = TEXT("captives_held");
	Stand.WarmupSeconds = 3.0f;
	Stand.MeasureSeconds = 20.0f;
	Stand.ScreenshotAt = 8.0f;
	Stand.Setup = []() {};
	Stand.OnFrame = [=]()
	{
		Look(650.0);
		Watch();
	};
	Stand.Verify = [=, this]()
	{
		Judge();
		if (State->Held < 10)
		{
			Notes.Add(FString::Printf(TEXT("CAPTIVES CHECK (advisory): only %d people drawn in irons or ropes"), State->Held));
		}
	};
	Phases.Add(MoveTemp(Stand));

	FPhase Walk;
	Walk.Name = TEXT("captives_caravan");
	Walk.WarmupSeconds = 1.0f;
	Walk.MeasureSeconds = 14.0f;
	Walk.ScreenshotAt = 7.0f;
	Walk.Setup = [=]()
	{
		for (const colony::ThingView& View : Bridge()->GetCurrentSnapshot().things)
		{
			State->Watched = View.bound.ahead != colony::kNoEntity ? View.id : State->Watched;
		}
	};
	Walk.OnFrame = [=]()
	{
		Look(420.0);
		Watch();
	};
	Walk.Verify = [=, this]() { Judge(); };
	Phases.Add(MoveTemp(Walk));

	// One is hit, one put down, one killed and one let go, out of whatever pose each is in.
	FPhase Hit;
	Hit.Name = TEXT("captives_struck");
	Hit.WarmupSeconds = 0.0f;
	Hit.MeasureSeconds = 9.0f;
	Hit.ScreenshotAt = 2.0f;
	Hit.Setup = [=]()
	{
		State->Watched = State->Taken.size() > 3 ? State->Taken[3] : colony::kNoEntity;
		colony::Sim* Sim = const_cast<colony::Sim*>(Bridge()->GetSim());
		colony::Rng Dice(9);
		const auto Blow = [&](size_t Who, const char* Part, float Much)
		{
			if (Who >= State->Taken.size() || !Sim->things().registry().valid(State->Taken[Who]))
			{
				return;
			}
			const std::vector<std::string> Labels = Sim->health().partLabels(Sim->things().registry().get<colony::Thing>(State->Taken[Who]).def);
			const auto At = std::find(Labels.begin(), Labels.end(), std::string(Part));
			Sim->health().applyDamage(State->Taken[Who], Sim->health().damageTypeId("Blunt"), Much, At != Labels.end() ? static_cast<int32>(At - Labels.begin()) : 0, Dice);
		};
		Blow(1, "torso", 4.0f);
		Blow(3, "left leg", 60.0f);
		Blow(3, "right leg", 60.0f);
		Blow(5, "torso", 400.0f);
		for (const size_t Who : {size_t{2}, size_t{4}, size_t{6}})
		{
			if (Who < State->Taken.size() && Sim->things().registry().valid(State->Taken[Who]))
			{
				Sim->things().registry().remove<colony::Visitor>(State->Taken[Who]);
			}
		}
	};
	Hit.OnFrame = [=]()
	{
		Look(500.0);
		Watch();
	};
	Hit.Verify = [=, this]()
	{
		Judge();
		if (State->Lying < 1)
		{
			Notes.Add(TEXT("CAPTIVES CHECK (advisory): nothing fell from those who were let go"));
		}
	};
	Phases.Add(MoveTemp(Hit));
}
