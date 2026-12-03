// Scene `battle` (sneed 2026-12-03, docs/design/battlefield.md), on the title's Debug page: two hostile factions of 30
// on a field with sandbag lines, barricades and ruined walls, from the overseer camera, to watch the combat AI. The
// sim's setUpBattlefield lays out the field and makes the fighters like a random raid (half naked, half in gear up to
// marine and cataphract armour, every fighter on a side with a different weapon), so every change to the game's
// fighting, gear or bodies shows here too. A new seed every time: Home starts a new battle. F10 back to the title.
#include "SmokeTest.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"

#include "DebugScenes.h"
#include "OverseerPawn.h"
#include "OverseerSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Battlefield.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <string>

namespace
{
	const FVector BattleSceneOrigin(-2600000.0, 0.0, 0.0);
	constexpr int32 BattleSceneMessageKey = 0x4241544C;  // on-screen line for the score

	struct FBattleSceneState
	{
		colony::BattlefieldCounts Counts;
		uint64 Seed = 0;
		int32 Shots = 0;
		int32 Down[2] = {0, 0};
		int32 Dead[2] = {0, 0};
		double NextScore = 0.0;
		bool bListening = false;
		bool bRelaunching = false;
	};

	FString BattleSceneFactionLabel(const colony::Sim& Sim, const std::string& Faction)
	{
		const colony::Def* Def = Sim.defs().find("Factions", Faction);
		FString Label = Def ? UTF8_TO_TCHAR(Def->text("label", Faction).c_str()) : UTF8_TO_TCHAR(Faction.c_str());
		return Label.Left(1).ToUpper() + Label.Mid(1);
	}
}

void USmokeTestSubsystem::BuildBattlePhases()
{
	const TSharedRef<FBattleSceneState> State = MakeShared<FBattleSceneState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Overseer = [this]() { return GetWorld()->GetSubsystem<UOverseerSubsystem>(); };
	const auto SimOf = [=, this]() -> colony::Sim* { USimSubsystem* B = Bridge(); return B ? const_cast<colony::Sim*>(B->GetSim()) : nullptr; };

	FPhase Play;
	Play.Name = TEXT("battle");
	Play.WarmupSeconds = 6.0f;
	float Minutes = 240.0f;
	FParse::Value(FCommandLine::Get(), TEXT("BattleMinutes="), Minutes);
	Play.MeasureSeconds = Minutes * 60.0f;
	Play.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !Overseer())
		{
			Fail(TEXT("USimSubsystem or UOverseerSubsystem did not start"));
			return;
		}
		int64 Seed = 0;
		State->Seed = FParse::Value(FCommandLine::Get(), TEXT("BattleSeed="), Seed) && Seed > 0 ? static_cast<uint64>(Seed)
			: static_cast<uint64>(FMath::RandRange(1, 2000000000));
		FSimStartOptions Options;
		Options.Seed = State->Seed;
		Options.bFlatMap = true;
		Options.WildAnimals = 0;
		Options.Scenario = UTF8_TO_TCHAR(colony::kBattlefieldScenario);
		B->SetWorldOrigin(BattleSceneOrigin);
		{
			// The map size the rules ask for: a tiny start reads the defs, then the real start.
			Options.MapSize = 64;
			if (!B->StartSim(Options) || !B->GetSim())
			{
				Fail(TEXT("The game's data did not load"));
				return;
			}
			Options.MapSize = colony::battlefieldMapSize(B->GetSim()->defs());
			if (!B->StartSim(Options))
			{
				Fail(TEXT("The battlefield did not start"));
				return;
			}
		}
		B->SetSpeed(0);
		const std::string Error = colony::setUpBattlefield(*SimOf(), State->Seed, State->Counts);
		if (!Error.empty())
		{
			Fail(FString::Printf(TEXT("battle: %s"), UTF8_TO_TCHAR(Error.c_str())));
			return;
		}
		Notes.Add(FString::Printf(TEXT("battle: seed %llu, %d vs %d fighters (%d and %d naked, %d and %d in heavy armour), %d sandbags, %d barricades, %d ruin walls"),
			static_cast<unsigned long long>(State->Seed), State->Counts.fighters[0], State->Counts.fighters[1], State->Counts.naked[0], State->Counts.naked[1],
			State->Counts.armoured[0], State->Counts.armoured[1], State->Counts.sandbags, State->Counts.barricades, State->Counts.ruinWalls));
		if (AOverseerPawn* Pawn = Overseer()->EnterOverseerMode())
		{
			Pawn->ResetView();
			Pawn->Zoom(-3.0f);
			const colony::CellPos Mid = State->Counts.middle;
			Pawn->FocusOn(B->SimToWorld(Mid.x + 0.5f, Mid.y + 0.5f, 0));
			Pawn->SnapCamera();
		}
		else
		{
			Fail(TEXT("The overseer camera did not start"));
			return;
		}
		if (!State->bListening)
		{
			State->bListening = true;
			B->OnSimEvent.AddLambda([State, SimOf](const colony::Event& E)
			{
				const colony::Sim* Sim = SimOf();
				if (!Sim)
				{
					return;
				}
				const auto SideOf = [&](colony::Entity Pawn) -> int32
				{
					const colony::Raider* R = Sim->things().registry().valid(Pawn) ? Sim->things().registry().try_get<colony::Raider>(Pawn) : nullptr;
					return !R ? -1 : (R->squad == State->Counts.squads[0] ? 0 : (R->squad == State->Counts.squads[1] ? 1 : -1));
				};
				switch (E.type)
				{
				case colony::EventType::ShotFired: ++State->Shots; break;
				case colony::EventType::PawnDowned: if (const int32 S = SideOf(E.thing); S >= 0) { ++State->Down[S]; } break;
				case colony::EventType::PawnDied: if (const int32 S = SideOf(E.thing); S >= 0) { ++State->Dead[S]; } break;
				default: break;
				}
			});
		}
		B->SetSpeed(1);
	};
	Play.OnFrame = [=, this]()
	{
		USimSubsystem* B = Bridge();
		const colony::Sim* Sim = B ? B->GetSim() : nullptr;
		if (!Sim)
		{
			return;
		}
		// Home: a new battle (the scene loads again with a new seed). (K was, until K became the jump pack, sneed 2026-12-03.)
		APlayerController* PC = GetWorld()->GetFirstPlayerController();
		if (!State->bRelaunching && PC && PC->WasInputKeyJustPressed(EKeys::Home))
		{
			for (const DebugScenes::FScene& Scene : DebugScenes::All())
			{
				if (FCString::Strcmp(Scene.Id, TEXT("battle")) == 0)
				{
					State->bRelaunching = DebugScenes::Launch(GetWorld(), Scene);
				}
			}
		}
		// The score, once a second: who still stands on each side.
		const double Now = FPlatformTime::Seconds();
		if (Now < State->NextScore || !GEngine)
		{
			return;
		}
		State->NextScore = Now + 1.0;
		int32 Standing[2] = {0, 0};
		int32 Fleeing[2] = {0, 0};
		const entt::registry& Reg = Sim->things().registry();
		for (const auto [Pawn, Raider] : Reg.view<const colony::Raider>().each())
		{
			const int32 S = Raider.squad == State->Counts.squads[0] ? 0 : (Raider.squad == State->Counts.squads[1] ? 1 : -1);
			if (S < 0 || !Sim->things().spawned(Pawn) || Sim->health().incapacitated(Pawn))
			{
				continue;
			}
			++Standing[S];
			const colony::Fighter* F = Reg.try_get<colony::Fighter>(Pawn);
			Fleeing[S] += F && F->mode == colony::FightMode::Flee ? 1 : 0;
		}
		const FString Line = FString::Printf(TEXT("%s %d standing (%d down, %d dead, %d fleeing)   vs   %s %d standing (%d down, %d dead, %d fleeing)      %d shots      Home new battle, F10 back"),
			*BattleSceneFactionLabel(*Sim, State->Counts.factions[0]), Standing[0], State->Down[0], State->Dead[0], Fleeing[0],
			*BattleSceneFactionLabel(*Sim, State->Counts.factions[1]), Standing[1], State->Down[1], State->Dead[1], Fleeing[1], State->Shots);
		GEngine->AddOnScreenDebugMessage(BattleSceneMessageKey, 1.5f, FColor(235, 225, 200), Line);
	};
	Phases.Add(MoveTemp(Play));
}
