// Smoke test `belts` (docs/design/shield-belts.md, field-bubble.md): the three belts worn by three colonists with their bubbles
// up, shot at, one broken, the player's own charge bar, and a Centurion's dome of the same kind.
#include "SmokeTest.h"

#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

#include "FieldBubbleSubsystem.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"
#include "WornBeltSubsystem.h"

#include "ColonySim/Apparel.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Random.h"
#include "ColonySim/ShieldBelt.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <string>
#include <vector>

namespace
{
	const FVector BeltsSmokeOrigin(500.0, -300.0, 200.0);

	struct FBeltsSmokeState
	{
		colony::CellPos Home{48, 48, 0};
		TArray<colony::Entity> Wearers;
		colony::Entity Foe = colony::kNoEntity;
		colony::Entity Machine = colony::kNoEntity;
		int64 NextShot = 0;
		int32 Shots = 0;
		bool bBroke = false;
		bool bSeenHit = false;
		bool bSeenBar = false;
		int32 BarsBefore = 0;
	};
}

void USmokeTestSubsystem::BuildBeltsPhases()
{
	MaxPhaseStep = 0.1f;  // a frozen frame must not use up a short phase
	const TSharedRef<FBeltsSmokeState> State = MakeShared<FBeltsSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto SimOf = [Bridge]() { return const_cast<colony::Sim*>(Bridge()->GetSim()); };
	const auto Bubbles = [this]() { return GetWorld()->GetSubsystem<UFieldBubbleSubsystem>(); };
	const auto Belts = [this]() { return GetWorld()->GetSubsystem<UWornBeltSubsystem>(); };
	const auto ActorOf = [this](colony::Entity Pawn) { return GetWorld()->GetSubsystem<USimPawnSubsystem>()->FindPawn(Pawn); };
	const auto LookAt = [=, this](float X, float Y, double Metres, double HeadingDegrees, double RaiseM, double AtM)
	{
		const FVector Foot = Bridge()->SimToWorld(X, Y, 0);
		const FVector Eye = Foot - FRotator(0.0, HeadingDegrees, 0.0).Vector() * Metres * 100.0 + FVector(0.0, 0.0, RaiseM * 100.0);
		ViewFrom(Eye, (Foot + FVector(0.0, 0.0, AtM * 100.0) - Eye).Rotation());
	};
	const auto IsShown = [Bubbles](colony::Entity Owner)
	{
		UFieldBubbleSubsystem::FStats Stats;
		return Bubbles()->GetStats(Owner, Stats) && Stats.bShown;
	};

	FPhase Worn;
	Worn.Name = TEXT("belts_worn");
	Worn.WarmupSeconds = 5.0f;
	Worn.MeasureSeconds = 3.0f;
	Worn.Setup = [=, this]()
	{
		USimSubsystem* const B = Bridge();
		if (!B || !Bubbles() || !Belts())
		{
			Fail(TEXT("USimSubsystem, UFieldBubbleSubsystem or UWornBeltSubsystem did not start"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 96;
		Options.bFlatMap = true;
		Options.Scenario = TEXT("Crashlanded");
		B->SetWorldOrigin(BeltsSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetSpeed(1);
		if (IConsoleVariable* const Hour = IConsoleManager::Get().FindConsoleVariable(TEXT("Sky.Hour")))
		{
			Hour->Set(10.0f, ECVF_SetByCode);
		}
		colony::Sim* const Sim = SimOf();
		entt::registry& Reg = Sim->things().registry();
		const colony::CellPos H = State->Home;
		for (int32 Y = H.y - 14; Y <= H.y + 14; ++Y)
		{
			for (int32 X = H.x - 14; X <= H.x + 14; ++X)
			{
				Sim->plants().remove(colony::CellPos{X, Y, 0});
			}
		}
		std::vector<colony::Entity> People;
		for (const colony::Entity Found : Reg.view<colony::Colonist>())
		{
			People.push_back(Found);
		}
		std::sort(People.begin(), People.end());
		const char* const Kinds[] = {"Apparel_ShieldBeltLight", "Apparel_ShieldBelt", "Apparel_ShieldBeltHeavy"};
		for (size_t I = 0; I < 3 && I < People.size(); ++I)
		{
			const colony::Entity Pawn = People[I];
			B->Submit(colony::DraftCommand{Pawn, true});
			colony::Position& At = Reg.get<colony::Position>(Pawn);
			At.x = static_cast<float>(H.x) + 0.5f + 3.2f * (static_cast<float>(I) - 1.0f);
			At.y = static_cast<float>(H.y) + 0.5f;
			const colony::Entity Belt = Sim->apparel().make(Sim->defs().idOf("Things", Kinds[I]), colony::DefId{}, 3, H);
			std::string Why;
			if (!Sim->apparel().putOn(Pawn, Belt, Why) || !Sim->combat().equip(Pawn, Sim->things().make(Sim->defs().idOf("Things", "Melee_Longsword"))))
			{
				Fail(FString::Printf(TEXT("belts_worn: %s can't be put on (%s)"), UTF8_TO_TCHAR(Kinds[I]), UTF8_TO_TCHAR(Why.c_str())));
			}
			Reg.emplace_or_replace<colony::Stunned>(Pawn, colony::Stunned{1000000});  // they stand where they are
			State->Wearers.Add(Pawn);
		}
		State->Foe = Sim->things().spawn("Human", colony::CellPos{H.x, H.y - 12, 0});
		Reg.emplace_or_replace<colony::Faction>(State->Foe, colony::Faction{3});
		Reg.emplace_or_replace<colony::Stunned>(State->Foe, colony::Stunned{1000000});
		Sim->combat().equip(State->Foe, Sim->things().make(Sim->defs().idOf("Things", "Gun_AssaultRifle")));
		LookAt(static_cast<float>(H.x) + 0.5f, static_cast<float>(H.y) + 0.5f, 6.0, 62.0, 1.7, 0.9);
	};
	Worn.Ready = [=]()
	{
		for (const colony::Entity Pawn : State->Wearers)
		{
			UWornBeltSubsystem::FStats Stats;
			const ASimPawnActor* const Actor = ActorOf(Pawn);
			if (!Actor || !Belts()->GetStats(*Actor, Stats) || !Stats.bShown || !IsShown(Pawn))
			{
				return false;
			}
		}
		return true;
	};
	Worn.Verify = [=, this]()
	{
		for (int32 I = 0; I < State->Wearers.Num(); ++I)
		{
			const colony::Entity Pawn = State->Wearers[I];
			const ASimPawnActor* const Actor = ActorOf(Pawn);
			UWornBeltSubsystem::FStats Stats;
			if (!Actor || !Belts()->GetStats(*Actor, Stats) || !Stats.bWorn || !Stats.bShown || Stats.Units < 1)
			{
				Fail(FString::Printf(TEXT("belts_worn: belt %d isn't drawn on its wearer (%d points of the body, %d units; art steps codex-art, belt-art)"), I, Stats.Points, Stats.Units));
				continue;
			}
			UFieldBubbleSubsystem::FStats Field;
			const colony::BeltBubble Ball = SimOf()->beltBubble(Pawn);
			if (!Bubbles()->GetStats(Pawn, Field) || !Field.bShown || FMath::Abs(Field.RadiusM - Ball.radius) > 0.01f ||
				FVector::Dist(Field.Centre, Bridge()->GetWorldOrigin() + FVector(Ball.x, Ball.y, Ball.z) * 100.0) > 30.0)
			{
				Fail(FString::Printf(TEXT("belts_worn: the bubble round wearer %d isn't drawn where the sim has it"), I));
			}
			PhaseNumbers.Add(FString::Printf(TEXT("strapCm%d"), I), Stats.StrapCm);
			PhaseNumbers.Add(FString::Printf(TEXT("inUnitCm%d"), I), Stats.DeepestCm);
			PhaseNumbers.Add(FString::Printf(TEXT("bubbleM%d"), I), Field.RadiusM);
		}
		if (State->Wearers.Num() < 3)
		{
			Fail(TEXT("belts_worn: fewer than three colonists to wear one"));
		}
	};
	Phases.Add(MoveTemp(Worn));

	// Shots of an enemy at the heavy one: each is stopped on the bubble.
	FPhase Shot;
	Shot.Name = TEXT("belts_shot");
	Shot.WarmupSeconds = 0.5f;
	Shot.MeasureSeconds = 5.0f;
	Shot.ScreenshotAt = 1.0f;
	Shot.Setup = [=]()
	{
		const colony::CellPos H = State->Home;
		LookAt(static_cast<float>(H.x) + 3.7f, static_cast<float>(H.y) + 0.5f, 4.2, 55.0, 1.5, 0.9);
	};
	Shot.OnFrame = [=]()
	{
		if (State->Wearers.Num() < 3)
		{
			return;
		}
		colony::Sim* const Sim = SimOf();
		const colony::Entity Target = State->Wearers[2];
		const int64 Steps = Bridge()->GetCurrentSnapshot().steps;
		if (Steps >= State->NextShot && State->Shots < 4)
		{
			State->NextShot = Steps + 20;
			++State->Shots;
			const colony::BeltBubble Ball = Sim->beltBubble(Target);
			colony::Rng Rng(static_cast<uint64_t>(State->Shots));
			Sim->combat().fire(State->Foe, Ball.x + 0.2f * static_cast<float>(State->Shots - 2), Ball.y, Ball.z + 0.15f * static_cast<float>(State->Shots - 2), 0.0f, Rng);
		}
		UFieldBubbleSubsystem::FStats Field;
		State->bSeenHit |= Bubbles()->GetStats(Target, Field) && Field.bShown && Field.Hits > 0;
	};
	Shot.Verify = [=, this]()
	{
		if (!State->bSeenHit)
		{
			Fail(FString::Printf(TEXT("belts_shot: %d shots at a wearer and its bubble never lit up"), State->Shots));
		}
	};
	Phases.Add(MoveTemp(Shot));

	// One blow too many: it falls apart, and stays down.
	FPhase Break;
	Break.Name = TEXT("belts_break");
	Break.WarmupSeconds = 0.3f;
	Break.MeasureSeconds = 3.5f;
	Break.ScreenshotAt = 0.5f;
	Break.OnFrame = [=]()
	{
		if (!State->bBroke && State->Wearers.Num() >= 3)
		{
			State->bBroke = true;
			colony::Sim* const Sim = SimOf();
			// Nearly empty, and shot at once more (an event the drawing sees must come from a step of the sim).
			if (colony::BeltCharge* const Charge = Sim->things().registry().try_get<colony::BeltCharge>(Sim->beltWorn(State->Wearers[2])))
			{
				Charge->fill = 0.01f;
			}
			const colony::BeltBubble Ball = Sim->beltBubble(State->Wearers[2]);
			colony::Rng Rng(7);
			Sim->combat().fire(State->Foe, Ball.x, Ball.y, Ball.z + 0.3f, 0.0f, Rng);
		}
	};
	Break.Verify = [=, this]()
	{
		UFieldBubbleSubsystem::FStats Field;
		if (State->Wearers.Num() < 3 || !Bubbles()->GetStats(State->Wearers[2], Field) || Field.Breaks < 1 || Field.bShown)
		{
			Fail(TEXT("belts_break: the bubble didn't break and go"));
		}
	};
	Phases.Add(MoveTemp(Break));

	// The player's own: the charge bar under health and stamina.
	FPhase Bar;
	Bar.Name = TEXT("belts_bar");
	Bar.WarmupSeconds = 2.0f;
	Bar.MeasureSeconds = 2.0f;
	Bar.PopGuardOff = TEXT("the stun that held them still ends here");
	Bar.Setup = [=, this]()
	{
		UProtagonistSubsystem* const Player = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
		if (State->Wearers.Num() < 3 || !Player)
		{
			return;
		}
		SimOf()->things().registry().remove<colony::Stunned>(State->Wearers[1]);
		State->BarsBefore = Player->GetBeltBarFramesDrawn();
		if (!Player->EnterDirectMode(State->Wearers[1]))
		{
			Fail(TEXT("belts_bar: a wearer can't be controlled"));
		}
	};
	Bar.OnFrame = [=, this]()
	{
		State->bSeenBar |= GetWorld()->GetSubsystem<UProtagonistSubsystem>()->GetBeltBarFramesDrawn() > State->BarsBefore;
	};
	Bar.Verify = [=, this]()
	{
		if (!State->bSeenBar)
		{
			Fail(TEXT("belts_bar: the shield's charge isn't shown to the player"));
		}
		GetWorld()->GetSubsystem<UProtagonistSubsystem>()->ExitDirectMode();
	};
	Phases.Add(MoveTemp(Bar));

	// A Centurion: the same bubble, as big as its dome.
	FPhase Dome;
	Dome.Name = TEXT("belts_centurion");
	Dome.WarmupSeconds = 4.0f;
	Dome.MeasureSeconds = 2.0f;
	Dome.Setup = [=]()
	{
		colony::Sim* const Sim = SimOf();
		const colony::CellPos At{State->Home.x + 8, State->Home.y + 9, 0};
		State->Machine = Sim->things().spawn("Mech_Centurion", At);
		Sim->things().registry().emplace_or_replace<colony::Faction>(State->Machine, colony::Faction{colony::kPlayerFaction});
		LookAt(static_cast<float>(At.x) + 0.5f, static_cast<float>(At.y) + 0.5f, 11.0, 50.0, 2.6, 1.0);
	};
	Dome.Ready = [=]() { return IsShown(State->Machine); };
	Dome.Verify = [=, this]()
	{
		if (!IsShown(State->Machine))
		{
			Fail(TEXT("belts_centurion: no dome is drawn round the Centurion"));
		}
	};
	Phases.Add(MoveTemp(Dome));
}
