// Smoke test `volcano` (docs/design/volcano.md): a mountain with a crater erupts: its smoke, fountain, glowing rocks and light are
// drawn; obsidian and boulders stand on it; lava fills the crater and runs out; a crack opened in the ground is drawn from close by; the menu's sliders are there; at the
// end all lava turns to rock and the ground is higher. Judged by the sim's steps, never by seconds, so a slow PC passes too.
#include "SmokeTest.h"

#include "ColonyHudSubsystem.h"
#include "LavaSubsystem.h"
#include "SimSubsystem.h"
#include "VolcanoRockSubsystem.h"

#include "Engine/World.h"

#include "ColonySim/Commands.h"
#include "ColonySim/LavaField.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Mineables.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Volcano.h"

#include <algorithm>

namespace
{
	const FVector VolcanoSmokeOrigin(-2600000.0, 1300000.0, 0.0);
	constexpr int32 VolcanoSmokeSize = 200;
	// The crack: at the mountain's foot, on land.
	constexpr int32 VolcanoSmokeCrackX = 30;
	constexpr int32 VolcanoSmokeCrackY = 40;

	struct FVolcanoSmokeState
	{
		int64 From = 0;  // the sim step this phase began at
		float Ground = 0.0f;
		FLavaStats Before;
		FIntPoint Glass = FIntPoint(-1, -1);  // the obsidian looked at
	};

	int32 VolcanoSmokeHot(const colony::Sim& Sim, int32 X, int32 Y, int32 Reach)
	{
		int32 Count = 0;
		for (int32 V = std::max(0, Y - Reach); V < std::min(VolcanoSmokeSize, Y + Reach); ++V)
		{
			for (int32 U = std::max(0, X - Reach); U < std::min(VolcanoSmokeSize, X + Reach); ++U)
			{
				Count += Sim.volcano().hot(colony::CellPos{U, V, 0}) ? 1 : 0;
			}
		}
		return Count;
	}
}

void USmokeTestSubsystem::BuildVolcanoPhases()
{
	MaxPhaseStep = 0.1f;  // a frozen frame must not use up a short phase
	const TSharedRef<FVolcanoSmokeState> State = MakeShared<FVolcanoSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Lava = [this]() { return GetWorld()->GetSubsystem<ULavaSubsystem>(); };
	const auto Hud = [this]() { return GetWorld()->GetSubsystem<UColonyHudSubsystem>(); };
	const auto Steps = [=]() { return static_cast<int64>(Bridge()->GetSim()->time().steps); };
	constexpr int32 Middle = VolcanoSmokeSize / 2;

	FPhase Setup;
	Setup.Name = TEXT("volcano_setup");
	Setup.WarmupSeconds = 4.0f;
	Setup.MeasureSeconds = 0.5f;
	Setup.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !Lava() || !Hud())
		{
			Fail(TEXT("USimSubsystem, ULavaSubsystem or UColonyHudSubsystem did not start"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = VolcanoSmokeSize;
		Options.bVolcano = true;
		Options.Scenario = TEXT("Crashlanded");
		B->SetWorldOrigin(VolcanoSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetSpeed(1);
		// From the side the crater's rim is broken on: the lava comes this way.
		const colony::VolcanoShape Shape = B->GetSim()->volcano().shape();
		const float X = Shape.x + 92.0f * FMath::Cos(Shape.breach);
		const float Y = Shape.y + 92.0f * FMath::Sin(Shape.breach);
		const FVector Eye = B->SimToWorld(X, Y, 0) + FVector(0.0, 0.0, 900.0);
		const FVector Top = B->SimToWorld(Shape.x, Shape.y, 0) + FVector(0.0, 0.0, 1500.0);
		ViewFrom(Eye, (Top - Eye).Rotation());
		State->Ground = B->GetSim()->map().groundHeight(Middle, Middle);
		Notes.Add(FString::Printf(TEXT("volcano_setup: the crater's floor is at %.1f m, the land beside the crack at %.1f m"), State->Ground,
			B->GetSim()->map().groundHeight(VolcanoSmokeCrackX, VolcanoSmokeCrackY)));
	};
	Setup.Verify = [=, this]()
	{
		if (!Lava()->IsReady())
		{
			Fail(TEXT("volcano_setup: a material of the lava is missing (art step lava-art)"));
		}
		if (!Bridge()->GetSim()->volcano().here())
		{
			Fail(TEXT("volcano_setup: no volcano stands on the map"));
		}
	};
	Phases.Add(MoveTemp(Setup));

	// Obsidian from as close as one stands to mine it.
	FPhase Glass;
	Glass.Name = TEXT("volcano_obsidian");
	Glass.WarmupSeconds = 2.0f;
	Glass.MeasureSeconds = 0.5f;
	Glass.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		const colony::Sim& Sim = *B->GetSim();
		const colony::DefId Def = Sim.defs().idOf("Things", "Ore_Obsidian");
		int32 Most = 0;
		for (int32 I = 0; I < VolcanoSmokeSize * VolcanoSmokeSize; ++I)
		{
			const colony::CellPos Cell{I % VolcanoSmokeSize, I / VolcanoSmokeSize, 0};
			if (Sim.mineables().defAt(Cell) != Def)
			{
				continue;
			}
			// Where most of it stands together.
			int32 Near = 0;
			for (int32 J = 0; J < 49; ++J)
			{
				Near += Sim.mineables().defAt(colony::CellPos{Cell.x + J % 7 - 3, Cell.y + J / 7 - 3, 0}) == Def ? 1 : 0;
			}
			if (Near > Most)
			{
				Most = Near;
				State->Glass = FIntPoint(Cell.x, Cell.y);
			}
		}
		if (Most == 0)
		{
			Fail(TEXT("volcano_obsidian: there is no obsidian on the mountain"));
			return;
		}
		const colony::VolcanoShape Shape = Sim.volcano().shape();
		const FVector At = B->SimToWorld(State->Glass.X + 0.5f, State->Glass.Y + 0.5f, 0);
		const FVector Down = FVector(State->Glass.X - Shape.x, State->Glass.Y - Shape.y, 0.0).GetSafeNormal();
		const FVector Stand = At + Down * 350.0;
		const FVector Foot = B->SimToWorld(static_cast<float>((Stand.X - VolcanoSmokeOrigin.X) / 100.0), static_cast<float>((Stand.Y - VolcanoSmokeOrigin.Y) / 100.0), 0);
		const FVector Eye = Foot + FVector(0.0, 0.0, 170.0);
		ViewFrom(Eye, (At + FVector(0.0, 0.0, 50.0) - Eye).Rotation());
	};
	Glass.Verify = [=, this]()
	{
		UVolcanoRockSubsystem* Rocks = GetWorld()->GetSubsystem<UVolcanoRockSubsystem>();
		if (!Rocks || !Rocks->IsReady())
		{
			Fail(TEXT("volcano_obsidian: a model of the volcano's rock is missing (art step lava-art)"));
			return;
		}
		const FVolcanoRockStats& Now = Rocks->GetStats();
		PhaseNumbers.Add(TEXT("obsidian"), Now.Obsidian);
		PhaseNumbers.Add(TEXT("boulders"), Now.Boulders);
		PhaseNumbers.Add(TEXT("loose"), Now.Loose);
		PhaseNumbers.Add(TEXT("worstMs"), Now.WorstMs);
		if (Now.Obsidian == 0 || Now.Boulders == 0)
		{
			Fail(FString::Printf(TEXT("volcano_obsidian: %d obsidian and %d boulders are drawn"), Now.Obsidian, Now.Boulders));
		}
		if (Now.Loose == 0)
		{
			Fail(TEXT("volcano_obsidian: no loose stones lie about"));
		}
	};
	Phases.Add(MoveTemp(Glass));

	FPhase Erupts;
	Erupts.Name = TEXT("volcano_erupts");
	Erupts.WarmupSeconds = 1.0f;
	Erupts.MeasureSeconds = 0.5f;
	Erupts.Setup = [=]()
	{
		State->From = Steps();
		State->Before = Lava()->GetStats();
		colony::VolcanoCommand Erupt;
		Erupt.power = 1.0f;
		Erupt.warn = 2.0f;
		Erupt.seconds = 600.0f;
		Erupt.bombs = 90.0f;
		Erupt.lava = 60.0f;
		Bridge()->Submit(Erupt);
	};
	Erupts.Ready = [=]() { return Steps() - State->From > 600; };
	Erupts.Verify = [=, this]()
	{
		const FLavaStats& Now = Lava()->GetStats();
		PhaseNumbers.Add(TEXT("chunks"), Now.Chunks);
		PhaseNumbers.Add(TEXT("triangles"), Now.Triangles);
		PhaseNumbers.Add(TEXT("clots"), Now.MostClots);
		PhaseNumbers.Add(TEXT("lights"), Now.Lights);
		PhaseNumbers.Add(TEXT("worstMs"), Now.WorstMs);
		if (Bridge()->GetSim()->volcano().state().phase != colony::VolcanoPhase::Erupting)
		{
			Fail(TEXT("volcano_erupts: it does not erupt"));
		}
		if (Now.PlumeFrames == State->Before.PlumeFrames)
		{
			Fail(TEXT("volcano_erupts: no smoke was drawn over the crater"));
		}
		if (Now.MostClots == 0)
		{
			Fail(TEXT("volcano_erupts: the fountain threw nothing"));
		}
		if (Now.Chunks == 0 || Now.Triangles == 0)
		{
			Fail(TEXT("volcano_erupts: no lava was drawn"));
		}
		if (Now.Lights == 0)
		{
			Fail(TEXT("volcano_erupts: the lava gives no light"));
		}
	};
	Phases.Add(MoveTemp(Erupts));

	FPhase Flows;
	Flows.Name = TEXT("volcano_flows");
	Flows.WarmupSeconds = 1.0f;
	Flows.MeasureSeconds = 0.5f;
	Flows.Ready = [=]() { return Steps() - State->From > 1500; };
	Flows.Verify = [=, this]()
	{
		const FLavaStats& Now = Lava()->GetStats();
		const int32 Hot = VolcanoSmokeHot(*Bridge()->GetSim(), Middle, Middle, Middle);
		PhaseNumbers.Add(TEXT("hotCells"), Hot);
		PhaseNumbers.Add(TEXT("chunks"), Now.Chunks);
		PhaseNumbers.Add(TEXT("waiting"), Lava()->GetWaiting());
		PhaseNumbers.Add(TEXT("worstMs"), Now.WorstMs);
		if (Hot < 400)
		{
			Fail(FString::Printf(TEXT("volcano_flows: only %d cells of lava"), Hot));
		}
		if (Now.BombFrames == State->Before.BombFrames)
		{
			Fail(TEXT("volcano_flows: no glowing rock was seen in the air"));
		}
		if (Now.Rebuilds <= State->Before.Rebuilds)
		{
			Fail(TEXT("volcano_flows: the picture of the lava does not follow it"));
		}
	};
	Phases.Add(MoveTemp(Flows));

	// From close by: the skin, the crust, the edge.
	FPhase Crack;
	Crack.Name = TEXT("volcano_crack");
	Crack.WarmupSeconds = 1.0f;
	Crack.MeasureSeconds = 0.5f;
	Crack.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		State->From = Steps();
		State->Ground = B->GetSim()->map().groundHeight(VolcanoSmokeCrackX, VolcanoSmokeCrackY);
		colony::VolcanoCommand Open;
		Open.action = colony::VolcanoAction::Fissure;
		Open.x = static_cast<float>(VolcanoSmokeCrackX) + 0.5f;
		Open.y = static_cast<float>(VolcanoSmokeCrackY) + 0.5f;
		Open.length = 8.0f;
		Open.lava = 5.0f;
		Open.seconds = 300.0f;
		B->Submit(Open);
		const FVector At = B->SimToWorld(Open.x, Open.y, 0);
		const FVector Eye = At + FVector(0.0, -1100.0, 450.0);
		ViewFrom(Eye, (At - Eye).Rotation());
	};
	Crack.Ready = [=]() { return Steps() - State->From > 600; };
	Crack.Verify = [=, this]()
	{
		const int32 Hot = VolcanoSmokeHot(*Bridge()->GetSim(), VolcanoSmokeCrackX, VolcanoSmokeCrackY, 12);
		PhaseNumbers.Add(TEXT("hotCells"), Hot);
		if (Hot < 30)
		{
			Fail(FString::Printf(TEXT("volcano_crack: only %d cells of lava round the crack"), Hot));
		}
	};
	Phases.Add(MoveTemp(Crack));

	// Changed from the menu with the panel open: the picture shows its sliders.
	FPhase Menu;
	Menu.Name = TEXT("volcano_menu");
	Menu.WarmupSeconds = 1.0f;
	Menu.MeasureSeconds = 0.5f;
	Menu.Setup = [=]()
	{
		Hud()->OpenDevEvents();
		Hud()->PickDevEvent(TEXT("incident:VolcanoErupts"));
	};
	Menu.Verify = [=, this]()
	{
		FBox2D Rect;
		if (!Hud()->GetButtonRect(TEXT("Let the volcano die down"), Rect) || !Hud()->GetButtonRect(TEXT("Turn all lava here to rock"), Rect))
		{
			Fail(TEXT("volcano_menu: the page has no \"Let the volcano die down\" or \"Turn all lava here to rock\" button"));
		}
	};
	Phases.Add(MoveTemp(Menu));

	FPhase CrackMenu;
	CrackMenu.Name = TEXT("volcano_crack_menu");
	CrackMenu.WarmupSeconds = 1.0f;
	CrackMenu.MeasureSeconds = 0.5f;
	CrackMenu.Setup = [=, this]()
	{
		Hud()->PickDevEvent(TEXT("incident:LavaFissure"));
		Hud()->SetDevLavaForTest(1.0f, 3.0f);
		if (!Hud()->MakeDevLava(true))
		{
			Fail(FString::Printf(TEXT("volcano_crack_menu: %s"), *Hud()->GetDevEventSaid()));
		}
	};
	CrackMenu.Verify = [=, this]()
	{
		FBox2D Rect;
		if (!Hud()->GetButtonRect(TEXT("Split the ground here"), Rect))
		{
			Fail(TEXT("volcano_crack_menu: the page has no \"Split the ground here\" button"));
		}
		Hud()->SetGameMenuOpen(false);
		if (Bridge()->GetSim()->volcano().vents().size() < 2)
		{
			Fail(TEXT("volcano_crack_menu: the menu's crack did not open"));
		}
	};
	Phases.Add(MoveTemp(CrackMenu));

	FPhase Rock;
	Rock.Name = TEXT("volcano_rock");
	Rock.WarmupSeconds = 1.0f;
	Rock.MeasureSeconds = 0.5f;
	Rock.Setup = [=]()
	{
		State->From = Steps();
		colony::VolcanoCommand End;
		End.action = colony::VolcanoAction::End;
		Bridge()->Submit(End);
		colony::VolcanoCommand Freeze;
		Freeze.action = colony::VolcanoAction::Freeze;
		Bridge()->Submit(Freeze);
	};
	Rock.Ready = [=]() { return Steps() - State->From > 240; };
	Rock.Verify = [=, this]()
	{
		const colony::Sim& Sim = *Bridge()->GetSim();
		const int32 Hot = VolcanoSmokeHot(Sim, VolcanoSmokeCrackX, VolcanoSmokeCrackY, 12);
		const float Rise = Sim.map().groundHeight(VolcanoSmokeCrackX, VolcanoSmokeCrackY) - State->Ground;
		PhaseNumbers.Add(TEXT("riseCm"), Rise * 100.0f);
		if (Hot > 0)
		{
			Fail(FString::Printf(TEXT("volcano_rock: %d cells round the crack still glow"), Hot));
		}
		if (Rise < 0.1f)
		{
			Fail(FString::Printf(TEXT("volcano_rock: the ground rose by %.2f m only"), Rise));
		}
	};
	Phases.Add(MoveTemp(Rock));
}
