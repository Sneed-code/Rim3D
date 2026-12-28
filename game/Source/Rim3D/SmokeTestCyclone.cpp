// Smoke test `cyclone` (docs/design/cyclone.md): a twister sent over a wooden house takes its roof and walls, is drawn, throws boards
// about and leaves the stone house beside it standing; its size and wind are changed while it blows; a wide cyclone is drawn; the
// menu's sliders are there. Judged by the sim's steps, never by seconds, so a slow PC passes too.
#include "SmokeTest.h"

#include "ColonyHudSubsystem.h"
#include "CycloneSubsystem.h"
#include "SimSubsystem.h"

#include "Engine/World.h"

#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Cyclone.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <cmath>
#include <vector>

namespace
{
	const FVector CycloneSmokeOrigin(-2600000.0, 900000.0, 0.0);
	constexpr int32 CycloneSmokeHouse = 8;  // cells a side
	constexpr int32 CycloneSmokeY = 60;
	constexpr int32 CycloneSmokeWoodX = 52;
	constexpr int32 CycloneSmokeStoneX = 76;

	struct FCycloneSmokeState
	{
		std::vector<colony::Entity> Wood;
		std::vector<colony::Entity> Stone;
		int64 From = 0;  // the sim step this phase began at
		FCycloneStats Before;
	};

	void CycloneSmokeBuild(colony::Sim& Sim, const char* Stuff, int32 X0, std::vector<colony::Entity>& Out)
	{
		entt::registry& Registry = Sim.things().registry();
		const colony::DefId Of = Sim.defs().idOf("Things", Stuff);
		std::vector<colony::CellPos> Roof;
		for (int32 Y = 0; Y < CycloneSmokeHouse; ++Y)
		{
			for (int32 X = 0; X < CycloneSmokeHouse; ++X)
			{
				const colony::CellPos Cell{X0 + X, CycloneSmokeY + Y, 0};
				Roof.push_back(Cell);
				if (X != 0 && Y != 0 && X != CycloneSmokeHouse - 1 && Y != CycloneSmokeHouse - 1)
				{
					continue;
				}
				const colony::Entity Wall = Sim.things().spawn("Wall", Cell);
				if (Wall == colony::kNoEntity)
				{
					continue;
				}
				Registry.emplace_or_replace<colony::BuiltOf>(Wall, colony::BuiltOf{Of});
				colony::HitPoints& Hp = Registry.get<colony::HitPoints>(Wall);
				Hp.max = static_cast<int>(std::lround(static_cast<double>(Hp.max) * Sim.defs().get(Of).number("stuffProps.statFactors.maxHitPoints", 1.0)));
				Hp.current = Hp.max;
				Out.push_back(Wall);
			}
		}
		Sim.rooms().addThinRoofs(Roof);
	}

	int32 CycloneSmokeStanding(const colony::Sim& Sim, const std::vector<colony::Entity>& Walls)
	{
		int32 Count = 0;
		for (const colony::Entity E : Walls)
		{
			Count += Sim.things().exists(E) ? 1 : 0;
		}
		return Count;
	}
}

void USmokeTestSubsystem::BuildCyclonePhases()
{
	MaxPhaseStep = 0.1f;  // a frozen frame must not use up a short phase
	const TSharedRef<FCycloneSmokeState> State = MakeShared<FCycloneSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Storms = [this]() { return GetWorld()->GetSubsystem<UCycloneSubsystem>(); };
	const auto Hud = [this]() { return GetWorld()->GetSubsystem<UColonyHudSubsystem>(); };
	const auto Steps = [=]() { return static_cast<int64>(Bridge()->GetSim()->time().steps); };

	FPhase Setup;
	Setup.Name = TEXT("cyclone_setup");
	Setup.WarmupSeconds = 4.0f;
	Setup.MeasureSeconds = 0.5f;
	Setup.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !Storms() || !Hud())
		{
			Fail(TEXT("USimSubsystem, UCycloneSubsystem or UColonyHudSubsystem did not start"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 160;
		Options.bFlatMap = true;
		Options.Scenario = TEXT("Crashlanded");
		B->SetWorldOrigin(CycloneSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetSpeed(1);
		colony::Sim* const Sim = const_cast<colony::Sim*>(B->GetSim());
		for (int32 Y = 30; Y < 100; ++Y)
		{
			for (int32 X = 30; X < 100; ++X)
			{
				const colony::CellPos Cell{X, Y, 0};
				if (Sim->plants().has(Cell) && X >= CycloneSmokeWoodX - 2 && X < CycloneSmokeStoneX + CycloneSmokeHouse + 2 && Y >= CycloneSmokeY - 2 && Y < CycloneSmokeY + CycloneSmokeHouse + 2)
				{
					Sim->plants().remove(Cell);
				}
			}
		}
		CycloneSmokeBuild(*Sim, "WoodLog", CycloneSmokeWoodX, State->Wood);
		CycloneSmokeBuild(*Sim, "BlocksGranite", CycloneSmokeStoneX, State->Stone);
		B->StepOnce();
		// From the south, both houses and the way the twister comes in view.
		const float High = Sim->map().heightAt(66.0f, 98.0f, 0);
		ViewFrom(B->SimToWorld(66.0f, 98.0f, 0) + FVector(0.0, 0.0, 500.0), FRotator(4.0, -92.0, 0.0));
		Notes.Add(FString::Printf(TEXT("cyclone_setup: %d wooden and %d stone walls, ground at %.1f m"), static_cast<int32>(State->Wood.size()), static_cast<int32>(State->Stone.size()), High));
	};
	Setup.Verify = [=, this]()
	{
		if (!Storms()->IsReady())
		{
			Fail(TEXT("cyclone_setup: the storm's material is missing (art step cyclone-art)"));
		}
		if (State->Wood.size() < 20 || State->Stone.size() < 20)
		{
			Fail(TEXT("cyclone_setup: the two houses could not be built"));
		}
	};
	Phases.Add(MoveTemp(Setup));

	FPhase Twister;
	Twister.Name = TEXT("cyclone_twister");
	Twister.WarmupSeconds = 1.0f;
	Twister.MeasureSeconds = 0.5f;
	Twister.ScreenshotAt = 0.0f;
	Twister.Setup = [=]()
	{
		State->From = Steps();
		State->Before = Storms()->GetStats();
		colony::CycloneCommand Make;
		Make.x = static_cast<float>(CycloneSmokeWoodX) + 4.0f;
		Make.y = 35.0f;
		Make.dirY = 1.0f;
		Make.core = 7.0f;
		Make.peak = 66.0f;
		Make.travel = 4.0f;
		Make.seconds = 40.0f;
		Bridge()->Submit(Make);
	};
	// It stands over the wooden house after 6 to 8 seconds of the game's own time.
	Twister.Ready = [=]() { return Steps() - State->From > 200; };
	Twister.Verify = [=, this]()
	{
		const FCycloneStats& Now = Storms()->GetStats();
		if (Now.StormFrames == State->Before.StormFrames)
		{
			Fail(TEXT("cyclone_twister: no storm was drawn"));
		}
	};
	Phases.Add(MoveTemp(Twister));

	FPhase Wrecked;
	Wrecked.Name = TEXT("cyclone_wrecked");
	Wrecked.WarmupSeconds = 1.0f;
	Wrecked.MeasureSeconds = 0.5f;
	Wrecked.Ready = [=]() { return Steps() - State->From > 480; };
	Wrecked.Verify = [=, this]()
	{
		const FCycloneStats& Now = Storms()->GetStats();
		const int32 Wood = CycloneSmokeStanding(*Bridge()->GetSim(), State->Wood);
		const int32 Stone = CycloneSmokeStanding(*Bridge()->GetSim(), State->Stone);
		PhaseNumbers.Add(TEXT("woodWalls"), Wood);
		PhaseNumbers.Add(TEXT("stoneWalls"), Stone);
		PhaseNumbers.Add(TEXT("roofCells"), Now.RoofCells);
		PhaseNumbers.Add(TEXT("mostPieces"), Now.MostPieces);
		PhaseNumbers.Add(TEXT("worstMs"), Now.WorstMs);
		if (Wood > static_cast<int32>(State->Wood.size()) - 4)
		{
			Fail(FString::Printf(TEXT("cyclone_wrecked: %d of %d wooden walls still stand"), Wood, static_cast<int32>(State->Wood.size())));
		}
		if (Stone < static_cast<int32>(State->Stone.size()) - 2)
		{
			Fail(FString::Printf(TEXT("cyclone_wrecked: only %d of %d stone walls still stand"), Stone, static_cast<int32>(State->Stone.size())));
		}
		if (Now.RoofCells == 0 || Now.PiecesThrown == 0 || Now.MostPieces == 0)
		{
			Fail(TEXT("cyclone_wrecked: nothing was seen flying off the house"));
		}
	};
	Phases.Add(MoveTemp(Wrecked));

	FPhase Wide;
	Wide.Name = TEXT("cyclone_wide");
	Wide.WarmupSeconds = 1.0f;
	Wide.MeasureSeconds = 1.0f;
	Wide.Setup = [=]()
	{
		State->From = Steps();
		State->Before = Storms()->GetStats();
		colony::CycloneCommand End;
		End.action = colony::CycloneAction::End;
		Bridge()->Submit(End);
		colony::CycloneCommand Make;
		Make.kind = static_cast<int>(colony::CycloneKind::Cyclone);
		Make.x = 66.0f;
		Make.y = 10.0f;
		Make.dirY = 1.0f;
		Make.peak = 40.0f;
		Make.travel = 1.0f;
		Bridge()->Submit(Make);
	};
	Wide.Ready = [=]() { return Steps() - State->From > 240; };
	Wide.Verify = [=, this]()
	{
		if (Storms()->GetStats().StormFrames == State->Before.StormFrames)
		{
			Fail(TEXT("cyclone_wide: the cyclone was not drawn"));
		}
	};
	Phases.Add(MoveTemp(Wide));

	// Made and changed from the menu, with the panel open: the picture shows its sliders.
	FPhase Menu;
	Menu.Name = TEXT("cyclone_menu");
	Menu.WarmupSeconds = 1.0f;
	Menu.MeasureSeconds = 0.5f;
	Menu.Setup = [=, this]()
	{
		Hud()->OpenDevEvents();
		Hud()->PickDevEvent(TEXT("incident:Twister"));
		Hud()->SetDevStormForTest(4.0f, 40.0f, 0.0f);
		if (!Hud()->MakeDevStorm(false))
		{
			Fail(FString::Printf(TEXT("cyclone_menu: %s"), *Hud()->GetDevEventSaid()));
		}
	};
	Menu.Verify = [=, this]()
	{
		FBox2D Rect;
		if (!Hud()->GetButtonRect(TEXT("Make this twister"), Rect) || !Hud()->GetButtonRect(TEXT("Let it die down"), Rect))
		{
			Fail(TEXT("cyclone_menu: the page has no \"Make this twister\" or \"Let it die down\" button"));
		}
		Hud()->SetGameMenuOpen(false);
		bool bThere = false;
		for (const colony::CycloneStorm& Storm : Bridge()->GetSim()->cyclones().storms())
		{
			bThere = bThere || (Storm.kind == colony::CycloneKind::Twister && Storm.fade == 0 && FMath::IsNearlyEqual(Storm.core, 4.0f, 0.1f));
		}
		if (!bThere)
		{
			Fail(TEXT("cyclone_menu: the twister with the menu's numbers is not there"));
		}
	};
	Phases.Add(MoveTemp(Menu));
}
