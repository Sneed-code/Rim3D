// Smoke test `allies` (docs/design/allies.md): a friendly faction's fighters come while pirates are about; each has its blue mark on
// screen, the Factions window shows them, and sent home they stop fighting. Nothing here depends on the frame rate.
#include "SmokeTest.h"

#include "FightSubsystem.h"
#include "OverseerSubsystem.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"
#include "TradePanelSubsystem.h"

#include "ColonySim/Allies.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	const FVector AlliesSmokeOrigin(-2700000.0, 1800000.0, 0.0);

	struct FAlliesSmokeState
	{
		int32 MarksBefore = 0;
	};
}

void USmokeTestSubsystem::BuildAlliesPhases()
{
	MaxPhaseStep = 0.1f;  // a frozen frame must not use up a short phase
	const TSharedRef<FAlliesSmokeState> State = MakeShared<FAlliesSmokeState>();
	const auto AddPhase = [this](const TCHAR* Name, TFunction<void()> Setup, float Warm, float Measure, TFunction<void()> Check)
	{
		FPhase Phase;
		Phase.Name = Name;
		Phase.Setup = MoveTemp(Setup);
		Phase.WarmupSeconds = Warm;
		Phase.MeasureSeconds = Measure;
		Phase.Verify = MoveTemp(Check);
		Phases.Add(MoveTemp(Phase));
	};
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Prot = [this]() { return GetWorld()->GetSubsystem<UProtagonistSubsystem>(); };
	const auto Fight = [this]() { return GetWorld()->GetSubsystem<UFightSubsystem>(); };
	const auto Trade = [this]() { return GetWorld()->GetSubsystem<UTradePanelSubsystem>(); };

	AddPhase(TEXT("allies_start"), [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !Prot() || !Fight() || !Trade())
		{
			Fail(TEXT("USimSubsystem, UProtagonistSubsystem, UFightSubsystem or UTradePanelSubsystem did not start"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 96;
		Options.Scenario = TEXT("Crashlanded");
		B->SetWorldOrigin(AlliesSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->Submit(colony::AdjustGoodwillCommand{"FrayCompact", 200.0f});
		B->StepOnce();
		B->Submit(colony::StartRaidCommand{"Pirate", 200.0f, 1});
		B->Submit(colony::StartRaidCommand{"FrayCompact", 600.0f, 3});
		for (int32 I = 0; I < 5; ++I)
		{
			B->StepOnce();
		}
		Prot()->EnterDirectMode();
	}, 3.0f, 0.5f, [=, this]()
	{
		if (Bridge()->GetColonySim()->allies().state().contingents.empty())
		{
			Fail(TEXT("allies_start: the friendly faction's people are not taken for friends"));
		}
	});

	AddPhase(TEXT("allies_marks"), [=, this]()
	{
		State->MarksBefore = Fight()->GetAllyMarksDrawn();
		APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0);
		for (const colony::ThingView& View : Bridge()->GetCurrentSnapshot().things)
		{
			if (View.ally && PC && Prot()->GetBody())
			{
				const FVector To = Bridge()->SimToWorld(View.x, View.y, 0) - Prot()->GetBody()->GetActorLocation();
				PC->SetControlRotation(FRotator(-5.0, To.Rotation().Yaw, 0.0));
				return;
			}
		}
		Fail(TEXT("allies_marks: nobody in the view is marked as a friend"));
	}, 1.0f, 1.0f, [=, this]()
	{
		if (Fight()->GetAllyMarksDrawn() <= State->MarksBefore)
		{
			Fail(TEXT("allies_marks: no blue mark was drawn over the friends"));
		}
	});
	Phases.Last().Ready = [=]() { return Fight()->GetAllyMarksDrawn() > State->MarksBefore; };

	// The window belongs to the view from above: walking about shows none of the colony's windows.
	AddPhase(TEXT("allies_window"), [=, this]()
	{
		UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>();
		if (!Overseer || !Overseer->EnterOverseerMode())
		{
			Fail(TEXT("allies_window: the overseer camera did not start"));
			return;
		}
		Trade()->SetFactionsOpen(true);
	}, 1.0f, 1.0f, [=, this]()
	{
		if (Trade()->GetStats().FactionFrames <= 0)
		{
			Fail(TEXT("allies_window: the Factions window was not drawn"));
		}
		Trade()->SetFactionsOpen(false);
	});

	AddPhase(TEXT("allies_home"), [=]()
	{
		Trade()->SendHelpHome(TEXT("FrayCompact"), -1);
		for (int32 I = 0; I < 5; ++I)
		{
			Bridge()->StepOnce();
		}
	}, 1.0f, 1.0f, [=, this]()
	{
		for (const colony::Contingent& Group : Bridge()->GetColonySim()->allies().state().contingents)
		{
			if (Group.phase == colony::AllyPhase::Fighting)
			{
				Fail(TEXT("allies_home: sent home, they stay"));
			}
		}
	});
}
