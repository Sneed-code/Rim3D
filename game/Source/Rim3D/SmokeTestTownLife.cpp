// Smoke test `townlife` (docs/design/town-ai.md "A town you can watch", docs/design/body-motion.md "What is in the hand"): a small clan
// town on a flat map goes about its morning. People take things in the hand for what they do, nothing in a hand jumps, and somebody who is
// hit drops what they hold. What is new here is only written down (docs/setup/record-only-checks.md).
#include "SmokeTest.h"

#include "CarriedThings.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"
#include "SkySubsystem.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Health.h"
#include "ColonySim/JobType.h"
#include "ColonySim/Random.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/TownGen.h"
#include "ColonySim/Towns.h"
#include "ColonySim/WorkMotions.h"

#include "Engine/World.h"

#include <algorithm>
#include <string>

namespace
{
	const FVector TownLifeSmokeOrigin(3300000.0, -2100000.0, 0.0);
	constexpr int32 TownLifeSmokeMap = 320;
	constexpr int64 TownLifeSmokeHours = 10;     // the map begins at midnight: by ten in the morning all are about
	constexpr double TownLifeSmokeJumpCm = 60.0;  // in one frame, against the hips: a juggled ball goes 50 at 8 fps

	struct FTownLifeSmokeState
	{
		uint32 Town = 0;
		colony::Entity Watched = colony::kNoEntity;
		double Since = 0.0;
		TSet<FName> Things;
		TSet<int32> Motions;
		double Jump = 0.0;
		double Gap = 0.0;  // cm from a hand to what it should hold
		int32 Hands = 0;
		bool bHeld = false;
		int32 Before = 0;
		int32 Fell = 0;
		bool bHit = false;
	};
}

void USmokeTestSubsystem::BuildTownLifePhases()
{
	MaxPhaseStep = 0.1f;  // a frozen frame must not use up a short phase
	const TSharedRef<FTownLifeSmokeState> State = MakeShared<FTownLifeSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Pawns = [this]() { return GetWorld()->GetSubsystem<USimPawnSubsystem>(); };
	const auto Carried = [this]() { return UCarriedThingsSubsystem::Get(GetWorld()); };
	// Somebody of the town with something in the hands; else anybody at a filmed motion.
	const auto Pick = [=]()
	{
		const colony::Snapshot& Shot = Bridge()->GetCurrentSnapshot();
		colony::Entity Other = colony::kNoEntity;
		for (const colony::ThingView& View : Shot.things)
		{
			if (View.category != colony::ThingCategory::Pawn || View.motion < 0 || View.id == State->Watched)
			{
				continue;
			}
			const ASimPawnActor* Actor = Pawns()->FindPawn(View.id);
			if (!Actor)
			{
				continue;
			}
			TArray<UCarriedThingsSubsystem::FShownThing> Has;
			Carried()->GetShown(Actor, Has);
			if (Has.Num() > 0)
			{
				return View.id;
			}
			Other = View.id;
		}
		return Other;
	};
	const auto Look = [=, this]()
	{
		if (const ASimPawnActor* Actor = Pawns()->FindPawn(State->Watched))
		{
			const FVector At = Actor->GetActorLocation();
			const FVector Eye = At + Actor->GetActorForwardVector() * 260.0 - Actor->GetActorRightVector() * 200.0 + FVector(0.0, 0.0, 190.0);
			ViewFrom(Eye, (At + FVector(0.0, 0.0, 110.0) - Eye).Rotation());
		}
		else
		{
			const FVector Middle = Bridge()->SimToWorld(TownLifeSmokeMap * 0.5f, TownLifeSmokeMap * 0.5f, 0);
			const FVector Eye = Middle + FVector(-3000.0, -3000.0, 2500.0);
			ViewFrom(Eye, (Middle - Eye).Rotation());
		}
	};
	const auto Watch = [=]()
	{
		const colony::Snapshot& Shot = Bridge()->GetCurrentSnapshot();
		for (const colony::ThingView& View : Shot.things)
		{
			const ASimPawnActor* Actor = View.category == colony::ThingCategory::Pawn && View.motion >= 0 ? Pawns()->FindPawn(View.id) : nullptr;
			if (!Actor)
			{
				continue;
			}
			State->Motions.Add(View.motion);
			TArray<UCarriedThingsSubsystem::FShownThing> Has;
			Carried()->GetShown(Actor, Has);
			for (const UCarriedThingsSubsystem::FShownThing& Thing : Has)
			{
				State->Things.Add(Thing.Name);
			}
		}
		State->Jump = FMath::Max(State->Jump, Carried()->TakeFurthestJump());
		int32 Hands = 0;
		State->Gap = FMath::Max(State->Gap, Carried()->TakeFurthestGap(Hands));
		State->Hands += Hands;
	};

	FPhase Start;
	Start.Name = TEXT("townlife_start");
	Start.WarmupSeconds = 6.0f;
	Start.MeasureSeconds = 1.0f;
	Start.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !Pawns() || !Carried())
		{
			Fail(TEXT("USimSubsystem, USimPawnSubsystem or UCarriedThingsSubsystem did not start"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 11;
		Options.MapSize = TownLifeSmokeMap;
		Options.bFlatMap = true;
		B->SetWorldOrigin(TownLifeSmokeOrigin);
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
		const colony::TownPlan Plan = colony::planTown(Sim->defs(), "ClanGentle", 1, 5);
		std::string Error;
		const int32 Edge = (TownLifeSmokeMap - Plan.size) / 2;
		if (Plan.size <= 0 || Edge < 4 || !Sim->stampTown(Plan.layout, "ClanGentle", colony::CellPos{Edge, Edge, 0}, 5, State->Town, Error))
		{
			Fail(FString::Printf(TEXT("townlife_start: no town (%d cells): %s"), Plan.size, UTF8_TO_TCHAR(Error.c_str())));
			return;
		}
		for (int64 Step = 0; Step < TownLifeSmokeHours * 3600; ++Step)
		{
			Sim->step();
		}
	};
	Start.OnFrame = [=]() { Look(); };
	Start.Verify = []() {};
	Phases.Add(MoveTemp(Start));

	FPhase Busy;
	Busy.Name = TEXT("townlife_busy");
	Busy.WarmupSeconds = 3.0f;
	Busy.MeasureSeconds = 24.0f;
	Busy.ScreenshotAt = 10.0f;
	Busy.Setup = [=]()
	{
		State->Watched = Pick();
		Carried()->TakeFurthestJump();
	};
	Busy.OnFrame = [=, this]()
	{
		const double Now = GetWorld()->GetTimeSeconds();
		if (Now - State->Since > 4.0)
		{
			State->Since = Now;
			if (const colony::Entity Next = Pick(); Next != colony::kNoEntity)
			{
				State->Watched = Next;
			}
		}
		Look();
		Watch();
	};
	Busy.Ready = [=]() { return State->Things.Num() >= 2; };
	Busy.Verify = [=, this]()
	{
		PhaseNumbers.Add(TEXT("townThingsInHand"), State->Things.Num());
		PhaseNumbers.Add(TEXT("townFurthestJumpCm"), State->Jump);
		PhaseNumbers.Add(TEXT("townHandToGripCm"), State->Gap);
		PhaseNumbers.Add(TEXT("townHandsAtGrips"), State->Hands);
		if (State->Gap > 12.0)
		{
			Notes.Add(FString::Printf(TEXT("TOWN LIFE CHECK (advisory): a hand was %.0f cm from the handle or edge it should hold"), State->Gap));
		}
		FString Names;
		for (const FName& Name : State->Things)
		{
			Names += Name.ToString() + TEXT(" ");
		}
		Notes.Add(FString::Printf(TEXT("townlife_busy: in people's hands: %s"), *Names));
		if (State->Things.Num() < 2)
		{
			Notes.Add(TEXT("TOWN LIFE CHECK (advisory): fewer than two kinds of things in anybody's hands (art step town-life-art made?)"));
		}
		if (State->Jump > TownLifeSmokeJumpCm)
		{
			Notes.Add(FString::Printf(TEXT("TOWN LIFE CHECK (advisory): something in a hand went %.0f cm in one frame"), State->Jump));
		}
	};
	Phases.Add(MoveTemp(Busy));

	FPhase Hit;
	Hit.Name = TEXT("townlife_hit");
	Hit.WarmupSeconds = 0.5f;
	Hit.MeasureSeconds = 5.0f;
	Hit.ScreenshotAt = 2.0f;
	Hit.Setup = [=]()
	{
		State->Jump = 0.0;
		State->bHit = false;
		Carried()->TakeFurthestJump();
	};
	Hit.OnFrame = [=]()
	{
		// The blow falls as soon as somebody in view holds something.
		if (!State->bHit)
		{
			const colony::Entity Who = Pick();
			TArray<UCarriedThingsSubsystem::FShownThing> Has;
			if (const ASimPawnActor* Actor = Who != colony::kNoEntity ? Pawns()->FindPawn(Who) : nullptr)
			{
				Carried()->GetShown(Actor, Has);
			}
			if (Has.Num() > 0)
			{
				colony::Sim* Sim = const_cast<colony::Sim*>(Bridge()->GetSim());
				const std::vector<std::string> Labels = Sim->health().partLabels(Sim->things().registry().get<colony::Thing>(Who).def);
				const auto Torso = std::find(Labels.begin(), Labels.end(), std::string("torso"));
				colony::Rng Dice(7);
				State->Watched = Who;
				State->Before = Carried()->GetLying();
				State->bHit = true;
				Sim->health().applyDamage(Who, Sim->health().damageTypeId("Blunt"), 4.0f, Torso != Labels.end() ? static_cast<int32>(Torso - Labels.begin()) : 0, Dice);
				Sim->towns()->startle(State->Town, Sim->time().seconds + 900);
			}
		}
		else
		{
			State->Fell = FMath::Max(State->Fell, Carried()->GetLying() - State->Before);
		}
		Look();
		State->Jump = FMath::Max(State->Jump, Carried()->TakeFurthestJump());
	};
	Hit.Ready = [=]() { return State->bHit && State->Fell > 0; };
	Hit.Verify = [=, this]()
	{
		PhaseNumbers.Add(TEXT("townDropped"), State->Fell);
		PhaseNumbers.Add(TEXT("townHitJumpCm"), State->Jump);
		if (!State->bHit || State->Fell < 1)
		{
			Notes.Add(State->bHit ? TEXT("TOWN LIFE CHECK (advisory): whoever was hit dropped nothing") : TEXT("TOWN LIFE CHECK (advisory): nobody with something in the hand to hit"));
		}
		if (State->Jump > TownLifeSmokeJumpCm)
		{
			Notes.Add(FString::Printf(TEXT("TOWN LIFE CHECK (advisory): something in a hand went %.0f cm in one frame after the blow"), State->Jump));
		}
	};
	Phases.Add(MoveTemp(Hit));
}
