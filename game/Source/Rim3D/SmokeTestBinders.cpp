// Smoke test `binders`: resonance and the colony's machines on screen (docs/design/resonance.md, binders.md): the Powers and
// machines window and what its buttons, keys and clicks do. The sim is stepped by hand while something is worked on, so the
// frame rate does not matter.
#include "SmokeTest.h"

#include "HAL/IConsoleManager.h"

#include "OrdersSubsystem.h"
#include "OverseerPawn.h"
#include "OverseerSubsystem.h"
#include "PanelsSubsystem.h"
#include "PowersPanelSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "SimPicking.h"
#include "SimSubsystem.h"

#include "ColonySim/Binders.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/Resonance.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <string>

namespace
{
	const FVector BindersSmokeOrigin(-790000.0, 60000.0, 0.0);

	struct FBindersSmokeState
	{
		colony::Entity Hero = colony::kNoEntity;
		colony::Entity Machine = colony::kNoEntity;
		colony::Entity Raider = colony::kNoEntity;
		colony::CellPos Home;
		colony::CellPos Post;
	};
}

void USmokeTestSubsystem::BuildBindersPhases()
{
	MaxPhaseStep = 0.1f;  // a frozen frame must not use up a short phase
	const TSharedRef<FBindersSmokeState> State = MakeShared<FBindersSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Panel = [this]() { return GetWorld()->GetSubsystem<UPowersPanelSubsystem>(); };
	const auto Overseer = [this]() { return GetWorld()->GetSubsystem<UOverseerSubsystem>(); };
	const auto SimOf = [=, this]() -> const colony::Sim* { USimSubsystem* B = Bridge(); return B ? B->GetSim() : nullptr; };
	// Puts a thing down and gives back which one it is.
	const auto Spawn = [=, this](const char* Def, colony::CellPos Cell) -> colony::Entity
	{
		TSet<uint32> Before;
		for (const colony::ThingView& View : Bridge()->GetCurrentSnapshot().things)
		{
			Before.Add(static_cast<uint32>(View.id));
		}
		Bridge()->Submit(colony::SpawnThingCommand{Def, Cell});
		Bridge()->StepOnce();
		for (const colony::ThingView& View : Bridge()->GetCurrentSnapshot().things)
		{
			if (!Before.Contains(static_cast<uint32>(View.id)) && SimOf()->defs().get(View.def).defName() == Def)
			{
				return View.id;
			}
		}
		return colony::kNoEntity;
	};
	const auto StepUntil = [=, this](int32 Steps, const TFunction<bool()>& Done) -> bool
	{
		for (int32 Step = 0; Step < Steps; ++Step)
		{
			if (Done())
			{
				return true;
			}
			Bridge()->StepOnce();
		}
		return Done();
	};

	// 1. A colonist uses a binder link and a resonant seed lying near them, by the window's buttons.
	FPhase Items;
	Items.Name = TEXT("binders_items");
	Items.WarmupSeconds = 3.0f;
	Items.MeasureSeconds = 1.0f;
	Items.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		UPanelsSubsystem* Panels = GetWorld()->GetSubsystem<UPanelsSubsystem>();
		if (!B || !Panel() || !Overseer() || !Panels)
		{
			Fail(TEXT("USimSubsystem, UPowersPanelSubsystem, UPanelsSubsystem or UOverseerSubsystem did not start"));
			return;
		}
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("Terrain.Roofs")))
		{
			Var->Set(0, ECVF_SetByCode);
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 256;
		Options.Scenario = TEXT("Crashlanded");
		B->SetWorldOrigin(BindersSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetSpeed(0);
		if (!Overseer()->EnterOverseerMode())
		{
			Fail(TEXT("The overseer camera did not start"));
			return;
		}
		B->StepOnce();
		TArray<colony::Entity> Colonists;
		Panels->GetColonists(Colonists);
		const colony::ThingView* Hero = Colonists.IsEmpty() ? nullptr : B->GetCurrentSnapshot().find(Colonists[0]);
		if (!Hero)
		{
			Fail(TEXT("binders_items: no colonist"));
			return;
		}
		State->Hero = Hero->id;
		State->Home = colony::CellPos{FMath::FloorToInt32(Hero->x), FMath::FloorToInt32(Hero->y), Hero->level};
		if (AOverseerPawn* Pawn = Overseer()->GetOverseerPawn())
		{
			Pawn->ResetView();
			Pawn->Zoom(2.0f);
			Pawn->FocusOn(B->SimToWorld(State->Home.x + 0.5f, State->Home.y + 0.5f, 0));
			Pawn->SnapCamera();
		}
		Overseer()->SelectThings({State->Hero});
		Panel()->SetOpen(true);
		if (Panel()->GetActor() != State->Hero)
		{
			Fail(TEXT("binders_items: the window is not about the selected colonist"));
			return;
		}
		const colony::Entity Link = Spawn("BinderLink", State->Home);
		const colony::Entity Seed = Spawn("ResonantSeed", State->Home);
		if (Link == colony::kNoEntity || Seed == colony::kNoEntity)
		{
			Fail(TEXT("binders_items: the link or the seed did not appear"));
			return;
		}
		Panel()->Order("use", Link);
		if (!StepUntil(1800, [=, this]() { return SimOf()->binders().isBinder(State->Hero); }))
		{
			Fail(TEXT("binders_items: using the binder link did not make a binder"));
		}
		Panel()->Order("use", Seed);
		if (!StepUntil(1800, [=, this]() { return SimOf()->resonance().attunement(State->Hero) != nullptr; }))
		{
			Fail(TEXT("binders_items: using the resonant seed did not attune"));
		}
	};
	Items.Verify = [=, this]()
	{
		const FPowersPanelStats& Stats = Panel()->GetStats();
		if (Stats.WindowFrames == 0 || Stats.PowerRows < 1)
		{
			Fail(FString::Printf(TEXT("binders_items: the window drew %d frames and %d powers, wanted at least one of each"), Stats.WindowFrames, Stats.PowerRows));
		}
	};
	Phases.Add(MoveTemp(Items));

	// 2. A dead Remnant machine is raised, shows up in the window, and takes a move order like a drafted colonist.
	FPhase Raise;
	Raise.Name = TEXT("binders_raise");
	Raise.WarmupSeconds = 2.0f;
	Raise.MeasureSeconds = 1.0f;
	Raise.Setup = [=, this]()
	{
		if (State->Hero == colony::kNoEntity)
		{
			return;
		}
		USimSubsystem* B = Bridge();
		const colony::Entity Wreck = Spawn("Mech_Militor", State->Home);
		if (Wreck == colony::kNoEntity)
		{
			Fail(TEXT("binders_raise: no Remnant machine appeared"));
			return;
		}
		const auto IsDead = [=, this]()
		{
			const colony::ThingView* View = Bridge()->GetCurrentSnapshot().find(Wreck);
			return View && View->dead;
		};
		for (int32 Hit = 0; Hit < 60 && !IsDead(); ++Hit)
		{
			B->Submit(colony::DamagePawnCommand{Wreck, "Cut", 40.0f});
			B->StepOnce();
		}
		if (!IsDead())
		{
			Fail(TEXT("binders_raise: the Remnant machine would not die"));
			return;
		}
		// Raising takes steel out of a storage zone: what lies loose on the ground does not count.
		const colony::CellPos Store{State->Home.x + 3, State->Home.y - 6, State->Home.level};
		B->Submit(colony::CreateStockpileCommand{colony::CellRect{Store.x, Store.y, 4, 4, Store.level}});
		B->Submit(colony::SpawnThingCommand{"Steel", Store, 75});
		B->Submit(colony::SpawnThingCommand{"Steel", colony::CellPos{Store.x + 2, Store.y + 2, Store.level}, 75});
		B->StepOnce();
		Panel()->Order("raise", Wreck);
		if (!StepUntil(9000, [=, this]() { return !SimOf()->facilities().machines().empty(); }))
		{
			Fail(TEXT("binders_raise: the dead machine was not raised"));
			return;
		}
		State->Machine = SimOf()->facilities().machines().front();
		B->StepOnce();
		if (!PowersPanel::IsColonyMachine(*SimOf(), State->Machine))
		{
			Fail(TEXT("binders_raise: the raised machine does not count as the colony's"));
		}
		Overseer()->SelectThings({State->Machine});
		State->Post = colony::CellPos{State->Home.x + 6, State->Home.y, State->Home.level};
		if (!GetWorld()->GetSubsystem<UOrdersSubsystem>()->OrderMoveSelected(State->Post))
		{
			Fail(TEXT("binders_raise: the selected machine took no move order"));
			return;
		}
		if (!StepUntil(1500, [=, this]()
			{
				const colony::ThingView* View = Bridge()->GetCurrentSnapshot().find(State->Machine);
				return View && FMath::Abs(View->x - State->Post.x - 0.5f) < 2.5f && FMath::Abs(View->y - State->Post.y - 0.5f) < 2.5f;
			}))
		{
			Fail(TEXT("binders_raise: the machine did not go where it was sent"));
		}
		Panel()->OrderMachine(TEXT("machine:follow"), State->Machine);
		Overseer()->SelectThings({State->Hero, State->Machine});
	};
	Raise.Verify = [=, this]()
	{
		if (State->Machine == colony::kNoEntity)
		{
			return;
		}
		if (Panel()->GetStats().MachineRows != 1)
		{
			Fail(FString::Printf(TEXT("binders_raise: the window lists %d machines, wanted 1"), Panel()->GetStats().MachineRows));
		}
	};
	Phases.Add(MoveTemp(Raise));

	// 3. A power used in the overseer view: pick it, then click the target.
	FPhase Aim;
	Aim.Name = TEXT("binders_aim");
	Aim.WarmupSeconds = 1.5f;
	Aim.MeasureSeconds = 1.0f;
	Aim.Setup = [=, this]()
	{
		if (State->Hero == colony::kNoEntity)
		{
			return;
		}
		USimSubsystem* B = Bridge();
		const colony::ThingView* Hero = B->GetCurrentSnapshot().find(State->Hero);
		if (!Hero)
		{
			Fail(TEXT("binders_aim: the colonist is gone"));
			return;
		}
		const colony::CellPos At{FMath::FloorToInt32(Hero->x), FMath::FloorToInt32(Hero->y), Hero->level};
		B->Submit(colony::AttuneCommand{State->Hero, 5});
		B->Submit(colony::LearnPowerCommand{State->Hero, "Frenzy"});
		State->Raider = Spawn("Human", colony::CellPos{At.x + 2, At.y, At.level});
		if (State->Raider == colony::kNoEntity)
		{
			Fail(TEXT("binders_aim: no raider appeared"));
			return;
		}
		B->Submit(colony::SetFactionCommand{State->Raider, 2});
		// A power this strong needs half of all focus, and a new attunement starts with just that and loses a little each second.
		const_cast<colony::Sim*>(SimOf())->things().registry().get<colony::Attunement>(State->Hero).focus = 1.0f;
		Overseer()->SelectThings({State->Hero});
		Panel()->BeginAim(SimOf()->defs().idOf("Powers", "Frenzy"));
		FSimPick Pick;
		Pick.Kind = ESimPickKind::Thing;
		Pick.Thing = State->Raider;
		if (!Panel()->IsAiming() || !Panel()->HandleAimClick(Pick) || Panel()->IsAiming())
		{
			Fail(TEXT("binders_aim: the click did not take the aim"));
		}
		if (!StepUntil(120, [=, this]() { return SimOf()->resonance().frenzied(SimOf()->things().registry(), State->Raider); }))
		{
			Fail(TEXT("binders_aim: the raider was not driven to frenzy"));
		}
		B->Submit(colony::DestroyThingCommand{State->Raider});
		B->StepOnce();
	};
	Phases.Add(MoveTemp(Aim));

	// 4. Walking: the hint box shows the chosen power, the window opens over the walking view and closes again.
	FPhase Walk;
	Walk.Name = TEXT("binders_walk");
	Walk.WarmupSeconds = 3.0f;
	Walk.MeasureSeconds = 1.0f;
	Walk.Setup = [=, this]()
	{
		if (State->Hero == colony::kNoEntity)
		{
			return;
		}
		Panel()->SetOpen(false);
		if (!GetWorld()->GetSubsystem<UProtagonistSubsystem>()->EnterDirectMode(State->Hero))
		{
			Fail(TEXT("binders_walk: could not walk the colonist"));
			return;
		}
		Panel()->NextPower();
	};
	Walk.Verify = [=, this]()
	{
		if (State->Hero == colony::kNoEntity)
		{
			return;
		}
		if (Panel()->GetActor() != State->Hero || Panel()->GetStats().HintFrames == 0)
		{
			Fail(TEXT("binders_walk: the power hint did not show while walking"));
		}
		if (Panel()->HasCursor())
		{
			Fail(TEXT("binders_walk: the closed window still holds the mouse"));
		}
		Notes.Add(FString::Printf(TEXT("binders_walk: %d commands sent by the window"), Panel()->GetStats().CommandsSent));
	};
	Phases.Add(MoveTemp(Walk));
}
