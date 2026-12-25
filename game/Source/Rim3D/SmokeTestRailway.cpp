// Smoke test `railway` (docs/design/railway.md): the main character is put in the port town; its stop, quay and track are drawn, a
// train comes in and stands at the platform; then the station in Thalassa. Nothing here depends on the frame rate.
#include "SmokeTest.h"

#include "ColonyHudSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "RailwaySubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/CityGround.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Railway.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Trains.h"
#include "ColonySim/World.h"

namespace
{
	const FVector RailwaySmokeOrigin(-1500000.0, 2600000.0, 0.0);
}

void USmokeTestSubsystem::BuildRailwayPhases()
{
	MaxPhaseStep = 0.1f;  // a frozen frame must not use up a short phase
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
	const auto Hud = [this]() { return GetWorld()->GetSubsystem<UColonyHudSubsystem>(); };
	const auto Rails = [this]() { return GetWorld()->GetSubsystem<URailwaySubsystem>(); };
	// From beside the line, `Off` metres to its side and `Up` over the rails, at a point `Along` past the stop's middle.
	const auto LookAtStop = [=, this](float Along, float Off, float Up, float Ahead)
	{
		const colony::RailLayout* const Layout = Bridge()->GetSim()->railway();
		if (!Layout || !Layout->any())
		{
			Fail(TEXT("railway: the map has no line"));
			return;
		}
		const colony::RailRoute& Line = Layout->routes.front();
		const float Stop = Line.stopAt >= 0.0f ? Line.stopAt : Line.length() * 0.5f;
		const colony::RailPose From = Line.at(Stop + Along, Off);
		const colony::RailPose To = Line.at(Stop + Along + Ahead);
		const FVector Eye = Bridge()->GetWorldOrigin() + FVector(From.x, From.y, From.z + Up) * 100.0;
		const FVector Target = Bridge()->GetWorldOrigin() + FVector(To.x, To.y, To.z + 1.8f) * 100.0;
		ViewFrom(Eye, (Target - Eye).Rotation());
	};

	AddPhase(TEXT("railway_port"), [=, this]()
	{
		USimSubsystem* const B = Bridge();
		UProtagonistSubsystem* const Prot = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
		if (!B || !Hud() || !Prot || !Rails())
		{
			Fail(TEXT("USimSubsystem, UColonyHudSubsystem, UProtagonistSubsystem or URailwaySubsystem did not start"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 128;
		Options.Scenario = TEXT("Crashlanded");
		Options.bWorld = true;
		B->SetWorldOrigin(RailwaySmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		for (int32 I = 0; I < 5; ++I)
		{
			B->StepOnce();
		}
		Prot->EnterDirectMode();
		Hud()->ToggleDevOption(true);
		Hud()->ToggleDevOption(false);
		const int32 Port = B->GetColonySim()->world()->portTile();
		if (Port < 0 || !Hud()->DevTravelTo(Port))
		{
			Fail(TEXT("railway_port: the world has no port, or the travel was refused"));
			return;
		}
		// On to shortly before the next train, so that it comes in while the test looks.
		B->StepOnce();
		if (const colony::TrainSystem* const Trains = B->GetSim()->trains())
		{
			const std::int64_t Wait = Trains->timetable().nextAt(Port, B->GetSim()->time().steps);
			for (std::int64_t I = 0; I < FMath::Min<std::int64_t>(Wait - 8 * colony::kStepsPerRealSecondAt1x, 12000); ++I)
			{
				B->StepOnce();
			}
		}
		LookAtStop(-46.0f, 9.0f, 2.6f, 40.0f);
	}, 10.0f, 4.0f, [=, this]()
	{
		const FRailwayStats& S = Rails()->GetStats();
		if (S.Missing.Num() > 0)
		{
			Fail(FString::Printf(TEXT("railway_port: %d models are missing (art step district-art): %s"), S.Missing.Num(), *FString::Join(S.Missing, TEXT(" "))));
		}
		if (S.Pieces < 100 || S.Trains < 1 || S.Cars < 3)
		{
			Fail(FString::Printf(TEXT("railway_port: %d pieces, %d trains, %d cars are drawn"), S.Pieces, S.Trains, S.Cars));
		}
		PhaseNumbers.Add(TEXT("pieces"), S.Pieces);
		PhaseNumbers.Add(TEXT("drawMs"), S.DrawMs);
		Notes.Add(FString::Printf(TEXT("railway_port: %d pieces of %d kinds, %d lamps, %d trains with %d cars, %.0f ms"), S.Pieces, S.Kinds, S.Lamps, S.Trains, S.Cars, S.DrawMs));
	});

	AddPhase(TEXT("railway_quay"), [=, this]()
	{
		const colony::RailLayout* const Layout = Bridge()->GetSim()->railway();
		if (!Layout || !Layout->harbour.any())
		{
			Fail(TEXT("railway_quay: the port has no quay"));
			return;
		}
		const colony::RailHarbour& Q = Layout->harbour;
		const auto Spot = [&Q, B = Bridge()](float Along, float Inland, float Up)
		{ return B->GetWorldOrigin() + FVector(Q.x + Q.dirX * Along - Q.dirY * Inland, Q.y + Q.dirY * Along + Q.dirX * Inland, Q.z + Up) * 100.0; };
		const FVector Eye = Spot(-Q.lengthM * 0.5f - 6.0f, 14.0f, 4.0f);
		ViewFrom(Eye, (Spot(0.0f, 2.0f, 5.0f) - Eye).Rotation());
	}, 6.0f, 2.0f, []() {});

	AddPhase(TEXT("railway_city"), [=, this]()
	{
		const colony::Sim* const Colony = Bridge()->GetColonySim();
		const int32 City = colony::cityTile(*Colony->world(), Colony->defs());
		if (City < 0 || !Hud()->DevTravelTo(City))
		{
			Fail(TEXT("railway_city: no city, or the travel was refused"));
			return;
		}
		Bridge()->StepOnce();
		LookAtStop(-50.0f, 7.0f, 2.2f, 60.0f);
	}, 15.0f, 3.0f, [=, this]()
	{
		const colony::RailLayout* const Layout = Bridge()->GetSim()->railway();
		if (!Layout || !Layout->city || !Layout->station)
		{
			Fail(TEXT("railway_city: Thalassa has no station"));
		}
	});
}
