// Smoke test `hud` (docs/design/ui-layout.md): the overseer's bottom tab bar opens every tab in turn on a Crashlanded colony,
// then Build with its Structure tiles, the info window, the Outfits, Areas, Medical and Prisoners windows,
// Factions (with the Fray Compact made an ally), the learning helper, the main menu and Settings > Controls; one screenshot each, in the game, offscreen.
#include "SmokeTest.h"

#include "Engine/Engine.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Paths.h"

#include "ColonyHudStyle.h"
#include "ColonyHudSubsystem.h"
#include "OrdersSubsystem.h"
#include "OverseerPawn.h"
#include "OverseerSubsystem.h"
#include "PanelsSubsystem.h"
#include "SimSubsystem.h"
#include "TradePanelSubsystem.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Husbandry.h"
#include "ColonySim/Map.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <string>

namespace
{
	const FVector HudSmokeOrigin(-780000.0, 0.0, 0.0);

	struct FHudSmokeState
	{
		TArray<colony::Entity> Colonists;
		int32 TabFramesBefore = 0;
		/** The tame cow, prisoner and slave the bar phase made (3 when all went in). */
		int32 SmokeExtras = 0;
	};

	/** A tame cow, a prisoner and a slave near the stockpile, so the Animals tab and the Prisoners screen show real rows
	 *  (the same steps as the sim test "Slaves: the overseer screens' smoke colony"). Returns how many of the three it made. */
	int32 HudSmokeAddAnimalsAndPrisoners(colony::Sim& Sim)
	{
		const colony::CellPos Home = Sim.stockpileCell() ? *Sim.stockpileCell() : colony::CellPos{128, 128, 0};
		entt::registry& Reg = Sim.things().registry();
		colony::Entity Handler = colony::kNoEntity;
		for (const colony::Entity Found : Reg.view<colony::Colonist>())
		{
			Handler = Found;
			break;
		}
		if (Handler == colony::kNoEntity)
		{
			return 0;
		}
		int32 Made = 0;
		std::string Error;
		const colony::Entity Cow = Sim.things().spawn("Cow", colony::CellPos{Home.x + 4, Home.y + 3, 0});
		if (Cow != colony::kNoEntity && Sim.husbandry().markTame(Cow, true, Error))
		{
			for (int32 Try = 0; Try < 200 && !Sim.husbandry().isTame(Cow); ++Try)
			{
				Sim.husbandry().finishTame(Handler, Cow, 20);
			}
			Made += Sim.husbandry().isTame(Cow) ? 1 : 0;
		}
		for (int32 Index = 0; Index < 2; ++Index)
		{
			const colony::Entity Bed = Sim.things().spawn("Bed", colony::CellPos{Home.x - 6 + Index * 2, Home.y + 4, 0});
			const colony::Entity Pawn = Sim.things().spawn("Human", colony::CellPos{Home.x - 6 + Index * 2, Home.y + 7, 0});
			if (Bed == colony::kNoEntity || Pawn == colony::kNoEntity || !Sim.prisoners().setPrisonBed(Bed, true, Error) ||
				!Sim.fighters().setFaction(Pawn, 2, Error))
			{
				continue;
			}
			// Only a downed enemy can be captured: it counts as down for the capture, then stands up on the next health pass.
			colony::Health& PawnHealth = Reg.get<colony::Health>(Pawn);
			PawnHealth.downed = true;
			const bool bCaptured = Sim.prisoners().imprison(Pawn, Bed, Handler, Error);
			PawnHealth.dirty = true;
			if (!bCaptured)
			{
				continue;
			}
			Made += Index == 0 || Sim.prisoners().enslave(Pawn, Handler) ? 1 : 0;
		}
		return Made;
	}
}

void USmokeTestSubsystem::BuildHudPhases()
{
	const TSharedRef<FHudSmokeState> State = MakeShared<FHudSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Hud = [this]() { return GetWorld()->GetSubsystem<UColonyHudSubsystem>(); };
	const auto Orders = [this]() { return GetWorld()->GetSubsystem<UOrdersSubsystem>(); };
	const auto Panels = [this]() { return GetWorld()->GetSubsystem<UPanelsSubsystem>(); };
	const auto Overseer = [this]() { return GetWorld()->GetSubsystem<UOverseerSubsystem>(); };

	// 1. A new sim with the Crashlanded colonists in the overseer view: the bar draws, nothing open.
	FPhase Setup;
	Setup.Name = TEXT("hud_bar");
	Setup.WarmupSeconds = 4.0f;
	Setup.MeasureSeconds = 1.0f;
	Setup.Setup = [=, this]()
	{
		// Full HD even offscreen, so the pictures show the layout as a real screen does.
		GEngine->Exec(GetWorld(), TEXT("r.SetRes 1920x1080w"));
		USimSubsystem* B = Bridge();
		if (!B || !Hud() || !Orders() || !Panels() || !Overseer())
		{
			Fail(TEXT("USimSubsystem, UColonyHudSubsystem, UOrdersSubsystem, UPanelsSubsystem or UOverseerSubsystem did not start"));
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
		B->SetWorldOrigin(HudSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetSpeed(0);
		// The learning helper stays off for the other pictures; its own phase turns it on.
		Hud()->SetLessonsForTest(false, true);
		if (colony::Sim* MutableSim = const_cast<colony::Sim*>(B->GetSim()))
		{
			State->SmokeExtras = HudSmokeAddAnimalsAndPrisoners(*MutableSim);
			B->StepOnce();
		}
		if (!Overseer()->EnterOverseerMode())
		{
			Fail(TEXT("The overseer camera did not start"));
			return;
		}
		if (AOverseerPawn* Pawn = Overseer()->GetOverseerPawn())
		{
			const colony::Sim* Sim = B->GetSim();
			const colony::CellPos Home = Sim && Sim->stockpileCell() ? *Sim->stockpileCell() : colony::CellPos{128, 128, 0};
			Pawn->ResetView();
			Pawn->Zoom(2.0f);
			Pawn->FocusOn(B->SimToWorld(Home.x + 0.5f, Home.y + 0.5f, 0));
			Pawn->SnapCamera();
		}
		Hud()->CloseTabs();
	};
	Setup.Verify = [=, this]()
	{
		Panels()->GetColonists(State->Colonists);
		if (Hud()->GetStats().BarFrames == 0)
		{
			Fail(TEXT("hud_bar: the bottom bar was never drawn"));
		}
		if (State->SmokeExtras != 3)
		{
			Fail(FString::Printf(TEXT("hud_bar: made %d of the tame cow, prisoner and slave, wanted 3"), State->SmokeExtras));
		}
		Notes.Add(FString::Printf(TEXT("hud_bar: %d colonists, bar drawn %d frames"), State->Colonists.Num(), Hud()->GetStats().BarFrames));
	};
	Phases.Add(MoveTemp(Setup));

	// 1b. Mugshots (sneed 2026-12-11): every colonist gets a front-on picture of its photo double, with the game running
	// (colonists walking, working, sleeping), and none is taken again while nothing about their looks or clothes changes.
	const auto SaveShots = [=, this](const TCHAR* Folder)
	{
		return Hud()->SaveMugshots(FPaths::ProjectSavedDir() / TEXT("Smoke") / TEXT("hud") / Folder);
	};
	FPhase Mugs;
	Mugs.Name = TEXT("hud_mugshots");
	Mugs.WarmupSeconds = 30.0f;
	Mugs.MeasureSeconds = 1.0f;
	Mugs.Setup = [=, this]()
	{
		Bridge()->SetSpeed(1);
		Hud()->RetakeMugshots();
	};
	Mugs.Verify = [=, this]()
	{
		Panels()->GetColonists(State->Colonists);
		const int32 Saved = SaveShots(TEXT("mugshots_a"));
		if (Hud()->GetMugshotCount() < State->Colonists.Num())
		{
			Fail(FString::Printf(TEXT("hud_mugshots: %d pictures for %d colonists"), Hud()->GetMugshotCount(), State->Colonists.Num()));
		}
		State->TabFramesBefore = Hud()->GetStats().MugshotsMade;
		Notes.Add(FString::Printf(TEXT("hud_mugshots: %d pictures, %d saved, %d taken so far"), Hud()->GetMugshotCount(), Saved, Hud()->GetStats().MugshotsMade));
	};
	Phases.Add(MoveTemp(Mugs));

	FPhase Steady;
	Steady.Name = TEXT("hud_mugshots_steady");
	Steady.WarmupSeconds = 25.0f;
	Steady.MeasureSeconds = 1.0f;
	Steady.Setup = [=, this]() { Bridge()->SetSpeed(3); };
	Steady.Verify = [=, this]()
	{
		SaveShots(TEXT("mugshots_b"));
		const int32 Retaken = Hud()->GetStats().MugshotsMade - State->TabFramesBefore;
		// Clothes put on in the first minute are a real change (a picture each); more than that is a picture that flickers.
		if (Retaken > State->Colonists.Num())
		{
			Fail(FString::Printf(TEXT("hud_mugshots_steady: %d pictures were taken again with no change of looks or clothes"), Retaken));
		}
		Notes.Add(FString::Printf(TEXT("hud_mugshots_steady: %d retaken in 25 s at 3x"), Retaken));
	};
	Phases.Add(MoveTemp(Steady));

	// The studio's light at half and twice the strength, to pick the look (pictures only).
	for (const float Light : {0.5f, 2.0f})
	{
		FPhase LitMug;
		LitMug.Name = FString::Printf(TEXT("hud_mugshots_light%.0f"), Light * 10.0f);
		LitMug.WarmupSeconds = 25.0f;
		LitMug.MeasureSeconds = 1.0f;
		LitMug.Setup = [=, this]()
		{
			if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("Hud.MugshotLight")))
			{
				Var->Set(Light, ECVF_SetByCode);
			}
			Hud()->RetakeMugshots();
		};
		LitMug.Verify = [=, this]()
		{
			SaveShots(*FString::Printf(TEXT("mugshots_light%.0f"), Light * 10.0f));
			if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("Hud.MugshotLight")))
			{
				Var->Set(1.0f, ECVF_SetByCode);
			}
		};
		Phases.Add(MoveTemp(LitMug));
	}

	// 1c. Item labels (hold Alt; Overseer.ItemLabels 1 here) and a door being deconstructed, losing its hit points.
	FPhase Labels;
	Labels.Name = TEXT("hud_item_labels");
	Labels.WarmupSeconds = 2.0f;
	Labels.MeasureSeconds = 1.0f;
	Labels.Setup = [=, this]()
	{
		Bridge()->SetSpeed(0);
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("Overseer.ItemLabels")))
		{
			Var->Set(1, ECVF_SetByCode);
		}
	};
	Labels.Verify = [=, this]()
	{
		const int32 Drawn = Overseer()->GetItemLabelsDrawn();
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("Overseer.ItemLabels")))
		{
			Var->Set(0, ECVF_SetByCode);
		}
		if (Drawn == 0)
		{
			Fail(TEXT("hud_item_labels: no item label was drawn"));
		}
		Notes.Add(FString::Printf(TEXT("hud_item_labels: %d labels"), Drawn));
	};
	Phases.Add(MoveTemp(Labels));

	FPhase Down;
	Down.Name = TEXT("hud_deconstruct");
	Down.WarmupSeconds = 14.0f;
	Down.MeasureSeconds = 2.0f;
	Down.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		const colony::Sim* Sim = B->GetSim();
		const colony::CellPos Home = Sim && Sim->stockpileCell() ? *Sim->stockpileCell() : colony::CellPos{128, 128, 0};
		const colony::CellPos Spot{Home.x + 3, Home.y - 3, 0};
		B->Submit(colony::SpawnThingCommand{"Door", Spot, 1});
		B->StepOnce();
		const colony::Entity Door = Sim && Sim->map().inBounds(Spot) ? Sim->map().buildingAt(Spot) : colony::kNoEntity;
		if (Door == colony::kNoEntity)
		{
			Fail(TEXT("hud_deconstruct: could not put a door down"));
			return;
		}
		B->Submit(colony::DeconstructCommand{Door});
		B->SetSpeed(2);
		if (AOverseerPawn* Pawn = Overseer()->GetOverseerPawn())
		{
			Pawn->FocusOn(B->SimToWorld(Home.x + 3.5f, Home.y - 2.5f, 0));
			Pawn->SnapCamera();
		}
	};
	Down.Verify = [=, this]()
	{
		Bridge()->SetSpeed(0);
		if (Overseer()->GetTakenDownNumbersShown() == 0)
		{
			Fail(TEXT("hud_deconstruct: the door being taken down showed no damage numbers"));
		}
		Notes.Add(FString::Printf(TEXT("hud_deconstruct: %d damage numbers"), Overseer()->GetTakenDownNumbersShown()));
	};
	Phases.Add(MoveTemp(Down));

	// 2. Every tab of the bar, one at a time.
	for (int32 Index = static_cast<int32>(EHudTab::Build); Index < static_cast<int32>(EHudTab::Count); ++Index)
	{
		const EHudTab Tab = static_cast<EHudTab>(Index);
		const FString Label = UColonyHudSubsystem::TabLabel(Tab);
		FPhase Phase;
		Phase.Name = FString::Printf(TEXT("hud_tab_%s"), *Label.ToLower());
		Phase.WarmupSeconds = 1.5f;
		Phase.MeasureSeconds = 0.5f;
		Phase.Setup = [=, this]()
		{
			State->TabFramesBefore = Hud()->GetStats().TabWindowFrames;
			Hud()->OpenTab(Tab);
			if (Tab == EHudTab::Build)
			{
				Orders()->SetOpenCategory(TEXT("Orders"));
			}
		};
		Phase.Verify = [=, this]()
		{
			if (Hud()->GetOpenTab() != Tab)
			{
				Fail(FString::Printf(TEXT("hud_tab_%s: the tab did not stay open"), *Label.ToLower()));
			}
			// Build, Work, Schedule, Quests and World are drawn by their own subsystems; the rest count here.
			const bool bOwn = Tab == EHudTab::Assign || Tab == EHudTab::Animals || Tab == EHudTab::Mechs || Tab == EHudTab::Wildlife ||
				Tab == EHudTab::Research || Tab == EHudTab::Inventory;
			if (bOwn && Hud()->GetStats().TabWindowFrames == State->TabFramesBefore)
			{
				Fail(FString::Printf(TEXT("hud_tab_%s: the tab's window was never drawn"), *Label.ToLower()));
			}
			if (bOwn && ColonyHud::CanopyBarsDrawn() == 0)
			{
				Fail(FString::Printf(TEXT("hud_tab_%s: no box got its Canopy jade bar (the ImGui end-of-frame hook did not run)"), *Label.ToLower()));
			}
			if (Tab == EHudTab::Build && !Orders()->IsBuildMenuOpen())
			{
				Fail(TEXT("hud_tab_build: the Build menu did not open"));
			}
			Hud()->CloseTabs();
		};
		Phases.Add(MoveTemp(Phase));
	}

	// 3. Build > Structure: the wall tiles and the earthworks tools, with Wall in hand (the strip with material and cost).
	FPhase Structure;
	Structure.Name = TEXT("hud_build_structure");
	Structure.WarmupSeconds = 1.5f;
	Structure.MeasureSeconds = 0.5f;
	Structure.Setup = [=, this]()
	{
		Hud()->OpenTab(EHudTab::Build);
		Orders()->SetOpenCategory(TEXT("Structure"));
		Orders()->SelectBuilding(TEXT("Wall"));
	};
	Structure.Verify = [=, this]()
	{
		FBox2D Unused;
		if (!Orders()->GetButtonRect(TEXT("Level earth"), Unused))
		{
			Fail(TEXT("hud_build_structure: no Level earth tile in Structure"));
		}
		if (Orders()->GetStats().TileIconsMade == 0)
		{
			Fail(TEXT("hud_build_structure: no tile picture was made from a building mesh"));
		}
		Notes.Add(FString::Printf(TEXT("hud_build_structure: %d tile pictures made"), Orders()->GetStats().TileIconsMade));
		Orders()->CancelTool();
		Hud()->CloseTabs();
	};
	Phases.Add(MoveTemp(Structure));

	// 3b. Build > Production with the tile pictures lit by the world (Orders.TileIconsLit 1), to compare with the unlit ones.
	FPhase Lit;
	Lit.Name = TEXT("hud_build_lit");
	Lit.WarmupSeconds = 3.0f;
	Lit.MeasureSeconds = 0.5f;
	Lit.Setup = [=, this]()
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("Orders.TileIconsLit")))
		{
			Var->Set(1, ECVF_SetByCode);
		}
		Hud()->OpenTab(EHudTab::Build);
		Orders()->SetOpenCategory(TEXT("Production"));
	};
	Lit.Verify = [=, this]()
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("Orders.TileIconsLit")))
		{
			Var->Set(0, ECVF_SetByCode);
		}
		Hud()->CloseTabs();
	};
	Phases.Add(MoveTemp(Lit));

	// 4. The info window of the first colonist ("i" on the selected panel).
	FPhase Info;
	Info.Name = TEXT("hud_info");
	Info.WarmupSeconds = 1.5f;
	Info.MeasureSeconds = 0.5f;
	Info.Setup = [=, this]()
	{
		if (State->Colonists.Num() == 0)
		{
			Fail(TEXT("hud_info: no colonist to show"));
			return;
		}
		FSimPick Pick;
		Pick.Kind = ESimPickKind::Thing;
		Pick.Thing = State->Colonists[0];
		Overseer()->Select(Pick);
		Hud()->OpenInfo(State->Colonists[0]);
	};
	Info.Verify = [=, this]()
	{
		if (Hud()->GetStats().InfoFrames == 0)
		{
			Fail(TEXT("hud_info: the info window was never drawn"));
		}
		Hud()->CloseInfo();
	};
	Phases.Add(MoveTemp(Info));

	// 5. The manager windows from the Assign tab: Outfits, Areas (with one area made and painted), Medical, Prisoners.
	const struct
	{
		const TCHAR* Name;
		EHudScreen Screen;
	} Screens[] = {
		{TEXT("hud_outfits"), EHudScreen::Outfits},
		{TEXT("hud_areas"), EHudScreen::Areas},
		{TEXT("hud_medical"), EHudScreen::Medical},
		{TEXT("hud_prisoners"), EHudScreen::Prisoners},
	};
	for (const auto& Entry : Screens)
	{
		const FString Name = Entry.Name;
		const EHudScreen Screen = Entry.Screen;
		FPhase Phase;
		Phase.Name = Name;
		Phase.WarmupSeconds = 1.5f;
		Phase.MeasureSeconds = 0.5f;
		Phase.Setup = [=, this]()
		{
			State->TabFramesBefore = Hud()->GetStats().ScreenFrames;
			if (Screen == EHudScreen::Areas)
			{
				// One area, painted 12 x 8 round the stockpile, with the Paint tool in hand so its cells show.
				USimSubsystem* B = Bridge();
				const colony::Sim* Sim = B->GetSim();
				const colony::CellPos Home = Sim && Sim->stockpileCell() ? *Sim->stockpileCell() : colony::CellPos{128, 128, 0};
				// A fresh sim's first area is number 1 (docs/design/areas.md); both commands go in the same step.
				B->Submit(colony::CreateAreaCommand{"Home base"});
				const uint32 Area = 1;
				colony::CellRect Rect;
				Rect.minX = Home.x - 6;
				Rect.minY = Home.y - 4;
				Rect.sizeX = 12;
				Rect.sizeY = 8;
				B->Submit(colony::PaintAreaCommand{Area, Rect, true});
				B->StepOnce();
				Orders()->SetAreaTool(Area, true);
			}
			Hud()->OpenScreen(Screen);
		};
		Phase.Verify = [=, this]()
		{
			if (Hud()->GetStats().ScreenFrames == State->TabFramesBefore)
			{
				Fail(FString::Printf(TEXT("%s: the window was never drawn"), *Name));
			}
			if (Screen == EHudScreen::Areas)
			{
				const std::vector<colony::AreaView>& Areas = Bridge()->GetCurrentSnapshot().areas;
				if (Areas.empty() || Areas.back().cellCount != 96)
				{
					Fail(FString::Printf(TEXT("hud_areas: the painted area has %u cells, wanted 96"), Areas.empty() ? 0u : Areas.back().cellCount));
				}
				Orders()->SetAreaTool(0, true);
			}
			Hud()->OpenScreen(EHudScreen::None);
			Hud()->CloseTabs();
		};
		Phases.Add(MoveTemp(Phase));
	}

	// 6. Factions, with the Fray Compact pushed to ally so its caravan call shows (greyed: there is no comms console).
	FPhase Factions;
	Factions.Name = TEXT("hud_factions");
	Factions.WarmupSeconds = 1.5f;
	Factions.MeasureSeconds = 0.5f;
	Factions.Setup = [=, this]()
	{
		UTradePanelSubsystem* Trade = GetWorld()->GetSubsystem<UTradePanelSubsystem>();
		if (!Trade)
		{
			Fail(TEXT("hud_factions: UTradePanelSubsystem did not start"));
			return;
		}
		State->TabFramesBefore = Trade->GetStats().FactionFrames;
		Bridge()->Submit(colony::AdjustGoodwillCommand{"FrayCompact", 100.0f});
		Bridge()->StepOnce();
		Trade->SetFactionsOpen(true);
	};
	Factions.Verify = [=, this]()
	{
		UTradePanelSubsystem* Trade = GetWorld()->GetSubsystem<UTradePanelSubsystem>();
		if (!Trade || Trade->GetStats().FactionFrames == State->TabFramesBefore)
		{
			Fail(TEXT("hud_factions: the Factions window was never drawn"));
		}
		bool bAlly = false;
		for (const colony::GoodwillView& Line : Bridge()->GetCurrentSnapshot().goodwill)
		{
			bAlly = bAlly || (Line.faction == "FrayCompact" && Line.relation == 2);
		}
		if (!bAlly)
		{
			Fail(TEXT("hud_factions: the Fray Compact did not become an ally"));
		}
		if (Trade)
		{
			Trade->SetFactionsOpen(false);
		}
	};
	Phases.Add(MoveTemp(Factions));

	// 6b. The learning helper with nothing learned: its first lesson (the camera) shows at the top right.
	FPhase Lessons;
	Lessons.Name = TEXT("hud_lessons");
	Lessons.WarmupSeconds = 1.5f;
	Lessons.MeasureSeconds = 0.5f;
	Lessons.Setup = [=, this]()
	{
		State->TabFramesBefore = Hud()->GetStats().LessonFrames;
		Hud()->SetLessonsForTest(true, true);
	};
	Lessons.Verify = [=, this]()
	{
		if (Hud()->GetStats().LessonFrames == State->TabFramesBefore)
		{
			Fail(TEXT("hud_lessons: the learning helper was never drawn"));
		}
		Notes.Add(FString::Printf(TEXT("hud_lessons: %d lessons, drawn %d frames"), UColonyHudSubsystem::CountLessons(),
			Hud()->GetStats().LessonFrames - State->TabFramesBefore));
		Hud()->SetLessonsForTest(false, false);
	};
	Phases.Add(MoveTemp(Lessons));

	// 7. The main menu's New colony page (over the running colony; nothing is started).
	FPhase Menu;
	Menu.Name = TEXT("hud_main_menu");
	Menu.WarmupSeconds = 1.5f;
	Menu.MeasureSeconds = 0.5f;
	Menu.Setup = [=, this]()
	{
		State->TabFramesBefore = Hud()->GetStats().MainMenuFrames;
		Hud()->SetMainMenuOpen(true);
	};
	Menu.Verify = [=, this]()
	{
		if (Hud()->GetStats().MainMenuFrames == State->TabFramesBefore)
		{
			Fail(TEXT("hud_main_menu: the main menu was never drawn"));
		}
		Hud()->SetMainMenuOpen(false);
	};
	Phases.Add(MoveTemp(Menu));

	// 8. Settings, the Controls page with the key rebind list.
	FPhase Settings;
	Settings.Name = TEXT("hud_settings_controls");
	Settings.WarmupSeconds = 1.5f;
	Settings.MeasureSeconds = 0.5f;
	Settings.Setup = [=, this]() { Hud()->OpenSettingsPage(TEXT("Controls")); };
	Settings.Verify = [=, this]()
	{
		if (Hud()->GetStats().SettingsFrames == 0)
		{
			Fail(TEXT("hud_settings_controls: Settings was never drawn"));
		}
		Hud()->SetSettingsOpen(false);
	};
	Phases.Add(MoveTemp(Settings));
}
