// Smoke test `feasts` (docs/design/gatherings.md): the Feasts page's buttons pressed while the game is paused (each steps the sim
// from inside the drawing, over the list it is drawing), then a feast with its poles, bunting, lanterns and plates. The way to
// the feast is counted in sim steps, never in frames or seconds.
#include "SmokeTest.h"

#include "ColonyHudStyle.h"
#include "ColonyHudSubsystem.h"
#include "FeastDressSubsystem.h"
#include "OverseerSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "SimPicking.h"
#include "SimSubsystem.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Gatherings.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

namespace
{
	const FVector FeastsSmokeOrigin(-1280000.0, 300000.0, 0.0);
	constexpr int32 FeastsSmokeTable = 70;  // x and y of the table's corner

	struct FFeastsSmokeState
	{
		colony::Entity Table = colony::kNoEntity;
		int64 StartAt = 0;
		int32 Frames = 0;
		bool bReady = false;  // the scene stands: the phases after the first need it
	};

	const colony::Gathering* FeastsSmokeFirst(const colony::Sim& Sim)
	{
		const std::vector<colony::Gathering>& Book = Sim.gatherings().state().book;
		return Book.empty() ? nullptr : &Book.front();
	}
}

void USmokeTestSubsystem::BuildFeastsPhases()
{
	MaxPhaseStep = 0.1f;  // a frozen frame must not use up a short phase
	const TSharedRef<FFeastsSmokeState> State = MakeShared<FFeastsSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto SimOf = [=]() { return const_cast<colony::Sim*>(Bridge()->GetSim()); };
	const auto Hud = [this]() { return GetWorld()->GetSubsystem<UColonyHudSubsystem>(); };
	const auto Dress = [this]() { return GetWorld()->GetSubsystem<UFeastDressSubsystem>(); };
	const auto Overseer = [this]() { return GetWorld()->GetSubsystem<UOverseerSubsystem>(); };
	const auto Prot = [this]() { return GetWorld()->GetSubsystem<UProtagonistSubsystem>(); };
	const auto AddPhase = [=, this](const TCHAR* Name, TFunction<void()> Setup, TFunction<void()> Check, TFunction<bool()> Ready)
	{
		FPhase Phase;
		Phase.Name = Name;
		Phase.WarmupSeconds = 1.0f;
		Phase.MeasureSeconds = 1.0f;
		Phase.Setup = [=]()
		{
			if (State->bReady)
			{
				Setup();
			}
		};
		Phase.Verify = [=]()
		{
			if (State->bReady)
			{
				Check();
			}
		};
		Phase.Ready = [=]() { return !State->bReady || Ready(); };
		Phases.Add(MoveTemp(Phase));
	};
	/** One button of the Feasts page, pressed with the game paused. */
	const auto Press = [=, this](const TCHAR* Name, const TCHAR* Label, TFunction<void()> Before, TFunction<void()> Check)
	{
		AddPhase(Name, [=]()
		{
			Bridge()->SetSpeed(0);
			Before();
			ColonyHud::PressForTest() = Label;
		}, [=, this]()
		{
			if (!ColonyHud::PressForTest().IsEmpty())
			{
				ColonyHud::PressForTest().Reset();
				Fail(FString::Printf(TEXT("%s: the Feasts page has no button '%s' that can be pressed"), Name, Label));
				return;
			}
			Check();
		}, []() { return ColonyHud::PressForTest().IsEmpty(); });
	};
	const auto Is = [=, this](const TCHAR* Name, colony::GatherState Wanted) -> const colony::Gathering*
	{
		const colony::Gathering* Feast = FeastsSmokeFirst(*Bridge()->GetSim());
		if (!Feast || Feast->state != Wanted)
		{
			Fail(FString::Printf(TEXT("%s: the feast is '%s', not '%s'"), Name, UTF8_TO_TCHAR(Feast ? colony::gatherStateName(Feast->state) : "not in the book"),
				UTF8_TO_TCHAR(colony::gatherStateName(Wanted))));
			return nullptr;
		}
		return Feast;
	};

	// 1. A table laid for a camp of six, with enough to eat, and the Feasts page open over it.
	FPhase Camp;
	Camp.Name = TEXT("feasts_camp");
	Camp.WarmupSeconds = 4.0f;
	Camp.MeasureSeconds = 2.0f;
	Camp.Setup = [=, this]()
	{
		if (!Bridge() || !Hud() || !Dress() || !Overseer() || !Prot())
		{
			Fail(TEXT("feasts_camp: a subsystem did not start"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 128;
		Options.bFlatMap = true;
		Options.Scenario = TEXT("Crashlanded");
		Bridge()->SetWorldOrigin(FeastsSmokeOrigin);
		if (!Bridge()->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		Bridge()->SetSpeed(0);
		colony::Sim* Sim = SimOf();
		constexpr int32 T = FeastsSmokeTable;
		for (int32 Y = T - 20; Y <= T + 22; ++Y)
		{
			for (int32 X = T - 20; X <= T + 22; ++X)
			{
				Sim->plants().remove(colony::CellPos{X, Y, 0});
			}
		}
		Sim->setOutdoorOverride(20.0f);
		State->Table = Sim->things().spawn("Table2x2", colony::CellPos{T, T, 0});
		for (const colony::CellPos Chair : {colony::CellPos{T - 1, T, 0}, colony::CellPos{T - 1, T + 1, 0}, colony::CellPos{T + 2, T, 0}, colony::CellPos{T + 2, T + 1, 0}})
		{
			Sim->things().spawn("DiningChair", Chair);
		}
		for (int32 I = 0; I < 3; ++I)
		{
			Sim->things().spawn("MealFine", colony::CellPos{T - 4 + I, T + 6, 0}, 10);
		}
		Sim->things().spawn("Beer", colony::CellPos{T - 4, T + 8, 0}, 12);
		Bridge()->StepOnce();
		if (State->Table == colony::kNoEntity)
		{
			Fail(TEXT("feasts_camp: the table can't be put down"));
			return;
		}
		State->bReady = true;
		Overseer()->EnterOverseerMode();
		FSimPick Pick;
		Pick.Kind = ESimPickKind::Thing;
		Pick.Thing = State->Table;
		Pick.Cell = colony::CellPos{T, T, 0};
		Overseer()->Select(Pick);
		Overseer()->FocusOnSelection();
	};
	Phases.Add(MoveTemp(Camp));

	// The tab a phase later: in its first frame with a new game the hud closes every window of the old one.
	AddPhase(TEXT("feasts_page"), [=]()
	{
		State->Frames = Hud()->GetStats().TabWindowFrames;
		Hud()->OpenTab(EHudTab::Colony);
	}, [=, this]()
	{
		if (Hud()->GetStats().TabWindowFrames == State->Frames)
		{
			Fail(TEXT("feasts_page: the Colony tab was not drawn"));
		}
	}, [=]() { return Hud()->GetStats().TabWindowFrames > State->Frames; });

	// 2. Every order of the page, all while the game is paused.
	Press(TEXT("feasts_plan"), TEXT("Hold a feast"), []() {}, [=]()
	{
		if (const colony::Gathering* Feast = Is(TEXT("feasts_plan"), colony::GatherState::Planned))
		{
			State->StartAt = Feast->startAt;
		}
	});
	Press(TEXT("feasts_put_off"), TEXT("Put off a day"), []() {}, [=, this]()
	{
		const colony::Gathering* Feast = Is(TEXT("feasts_put_off"), colony::GatherState::Planned);
		if (Feast && Feast->startAt <= State->StartAt)
		{
			Fail(TEXT("feasts_put_off: the feast is still on the same day"));
		}
	});
	Press(TEXT("feasts_place"), TEXT("Hold it here"), []() {}, [=, this]()
	{
		const colony::Gathering* Feast = Is(TEXT("feasts_place"), colony::GatherState::Planned);
		if (Feast && Feast->site != State->Table)
		{
			Fail(TEXT("feasts_place: the feast is not at the selected table"));
		}
	});
	Press(TEXT("feasts_call_off"), TEXT("Call it off"), []() {}, [=, this]()
	{
		const colony::Gathering* Feast = FeastsSmokeFirst(*Bridge()->GetSim());
		if (Feast && Feast->state != colony::GatherState::Clearing)
		{
			Fail(TEXT("feasts_call_off: the feast is still on"));
		}
	});

	// 3. A feast at once: they lay the table, put the poles up and come. All of it is drawn.
	AddPhase(TEXT("feasts_underway"), [=, this]()
	{
		Bridge()->SetSpeed(0);
		colony::GatheringCommand Now;
		Now.action = colony::GatheringAction::Now;
		Now.text = "Feast";
		Bridge()->Submit(std::move(Now));
		Bridge()->StepOnce();
		const colony::Sim& Sim = *Bridge()->GetSim();
		int32 Steps = 0;
		for (; Steps < 4000; ++Steps)
		{
			const colony::Gathering* Feast = Sim.gatherings().current();
			if (!Feast || Feast->act >= 0)
			{
				break;
			}
			Bridge()->StepOnce();
		}
		// A little into the first act, for the plates to come out.
		for (int32 I = 0; I < 200; ++I)
		{
			Bridge()->StepOnce();
		}
		const colony::Gathering* Feast = Sim.gatherings().current();
		if (!Feast || Feast->state != colony::GatherState::Underway)
		{
			Fail(FString::Printf(TEXT("feasts_underway: no feast after %d seconds"), Steps));
		}
		Hud()->OpenTab(EHudTab::None);
		const FVector Middle = Bridge()->SimToWorld(FeastsSmokeTable + 1.0f, FeastsSmokeTable + 1.0f, 0);
		const FVector Eye = Middle + FVector(-750.0, -900.0, 420.0);
		ViewFrom(Eye, (Middle + FVector(0.0, 0.0, 60.0) - Eye).Rotation());
		Bridge()->SetSpeed(1);
	}, [=, this]()
	{
		Bridge()->SetSpeed(0);
		const FFeastDressStats& Drawn = Dress()->GetStats();
		const colony::GatheringView& Seen = Bridge()->GetCurrentSnapshot().gathering;
		if (Drawn.Missing > 0)
		{
			Fail(FString::Printf(TEXT("feasts_underway: %d of its things have no model (the codex-models and codex-art steps)"), Drawn.Missing));
		}
		if (Drawn.Poles == 0 || Drawn.Lines == 0 || Drawn.Lanterns == 0 || Drawn.Plates == 0)
		{
			Fail(FString::Printf(TEXT("feasts_underway: drawn %d poles, %d lines, %d lanterns, %d plates; the sim shows %d poles and %d plates"), Drawn.Poles, Drawn.Lines,
				Drawn.Lanterns, Drawn.Plates, static_cast<int32>(Seen.poles.size()), static_cast<int32>(Seen.plates.size())));
		}
		PhaseNumbers.Add(TEXT("feast_plates"), Drawn.Plates);
	}, [=]() { return Dress()->GetStats().Plates > 0; });

	// 4. The player raises a cup, from the page over their own view, and sends everybody home.
	Press(TEXT("feasts_toast"), TEXT("Raise a cup"), [=, this]()
	{
		const colony::Entity Me = Prot()->FindProtagonist();
		colony::Position* At = Me == colony::kNoEntity ? nullptr : SimOf()->things().registry().try_get<colony::Position>(Me);
		if (!At)
		{
			Fail(TEXT("feasts_toast: there is no main character"));
			return;
		}
		At->x = FeastsSmokeTable + 1.0f;  // beside the table
		At->y = FeastsSmokeTable - 0.5f;
		if (!Prot()->EnterDirectMode(Me) || !Prot()->OpenBuildUi())
		{
			Fail(TEXT("feasts_toast: the main character can't be taken in hand with the bar open"));
			return;
		}
		Hud()->OpenTab(EHudTab::Colony);
	}, [=, this]()
	{
		const colony::Gathering* Feast = Bridge()->GetSim()->gatherings().current();
		if (!Feast || !Feast->toasted)
		{
			Fail(TEXT("feasts_toast: nobody raised a cup"));
		}
	});
	Press(TEXT("feasts_home"), TEXT("Send everybody home"), []() {}, [=, this]()
	{
		const colony::Gathering* Feast = Bridge()->GetSim()->gatherings().current();
		if (Feast && Feast->state == colony::GatherState::Underway)
		{
			Fail(TEXT("feasts_home: the feast goes on"));
		}
	});
}
