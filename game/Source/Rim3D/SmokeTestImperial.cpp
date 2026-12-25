// Smoke test `imperial` (docs/design/imperial-ship.md): the imperial cruiser from the camera of sneed's picture, close up, from
// behind with the engines lit, from far off, its guns firing at two fighters that shoot parts off it, and its rooms.
// The frame times are written down, not judged: this has no pass mark until the first run has shown where it stands.
#include "SmokeTest.h"

#include "ImperialShipSubsystem.h"
#include "SimSubsystem.h"
#include "SkySubsystem.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"

#include "ColonySim/ShipGuns.h"

namespace
{
	// 200 m over the middle of the test map: what is shot off has somewhere to land.
	const FVector ImperialSmokeOrigin(12500.0, 3500.0, 20000.0);
	const FVector ImperialSmokeRoom(12500.0, 12500.0, 90000.0);

	struct FImperialSmokeView
	{
		const TCHAR* Name;
		colony::ShipPoint Eye;
		colony::ShipPoint At;
		float Fov;
		float Hour;
	};
}

void USmokeTestSubsystem::BuildImperialPhases()
{
	const auto Ship = [this]() { return GetWorld()->GetSubsystem<UImperialShipSubsystem>(); };
	const auto Look = [this](const FVector& Eye, const FVector& At, float Fov, float Hour)
	{
		ViewFrom(Eye, (At - Eye).Rotation());
		Camera->GetCameraComponent()->SetFieldOfView(Fov);
		if (USkySubsystem* const Sky = GetWorld()->GetSubsystem<USkySubsystem>())
		{
			Sky->SetHourOverride(Hour);
		}
	};

	FPhase Setup;
	Setup.Name = TEXT("imperial_setup");
	Setup.WarmupSeconds = 4.0f;
	Setup.MeasureSeconds = 1.0f;
	Setup.Setup = [=, this]()
	{
		USimSubsystem* const Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
		if (!Bridge || !Ship())
		{
			Fail(TEXT("USimSubsystem or UImperialShipSubsystem did not start"));
			return;
		}
		Bridge->SetWorldOrigin(FVector::ZeroVector);
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 250;
		if (!Bridge->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		Bridge->SetSpeed(0);
		if (!Ship()->Show(ImperialSmokeOrigin))
		{
			Fail(TEXT("imperial_setup: the ship did not load"));
			return;
		}
		Look(Ship()->ToWorld({150.4, -105.8, 87.0}), Ship()->ToWorld({0.0, 72.0, 8.0}), 34.5f, 12.0f);
	};
	Setup.Verify = [=, this]()
	{
		const FImperialShipStats& S = Ship()->GetStats();
		if (S.Missing.Num() > 0)
		{
			Fail(FString::Printf(TEXT("imperial_setup: %d models or places are missing (art step imperial-art): %s"), S.Missing.Num(), *FString::Join(S.Missing, TEXT(", "))));
		}
	};
	Phases.Add(Setup);

	// The first is the camera of sneed's picture (tools/imperial/picture_camera.json), the others the preview pictures' own.
	static const FImperialSmokeView Views[] = {
		{TEXT("picture"), {150.4, -105.8, 87.0}, {0.0, 72.0, 8.0}, 34.5f, 12.0f},
		{TEXT("tower"), {52.0, 66.0, 40.0}, {2.0, 104.0, 27.0}, 42.0f, 15.0f},
		{TEXT("hangar"), {40.0, 40.0, 8.0}, {12.0, 55.0, 5.0}, 50.0f, 15.0f},
		{TEXT("engines"), {74.0, 205.0, 26.0}, {12.0, 172.0, 3.0}, 48.0f, 18.6f},
		{TEXT("night"), {190.0, 60.0, 40.0}, {0.0, 92.0, 4.0}, 52.0f, 21.0f},
		{TEXT("far"), {2600.0, -2100.0, -150.0}, {0.0, 90.0, 10.0}, 20.0f, 12.0f},
	};
	for (const FImperialSmokeView& View : Views)
	{
		FPhase Phase;
		Phase.Name = FString::Printf(TEXT("imperial_%s"), View.Name);
		Phase.WarmupSeconds = 5.0f;
		Phase.MeasureSeconds = 4.0f;
		Phase.Setup = [=, this]() { Look(Ship()->ToWorld(View.Eye), Ship()->ToWorld(View.At), View.Fov, View.Hour); };
		Phase.Verify = [=, this]()
		{
			const FImperialShipStats& S = Ship()->GetStats();
			PhaseNumbers.Add(TEXT("models"), S.Models);
			PhaseNumbers.Add(TEXT("instances"), S.Instances);
			PhaseNumbers.Add(TEXT("showMs"), S.ShowMs);
			if (S.bFar != (FCString::Strcmp(View.Name, TEXT("far")) == 0))
			{
				Fail(FString::Printf(TEXT("imperial_%s: the wrong one of the light and the full model is drawn"), View.Name));
			}
		};
		Phases.Add(Phase);
	}

	FPhase Fight;
	Fight.Name = TEXT("imperial_guns");
	Fight.WarmupSeconds = 8.0f;
	Fight.MeasureSeconds = 10.0f;
	Fight.Setup = [=, this]()
	{
		Look(Ship()->ToWorld({120.0, -70.0, 55.0}), Ship()->ToWorld({0.0, 80.0, 14.0}), 60.0f, 17.8f);
		Ship()->StartDrill(false);
	};
	Fight.Verify = [=, this]()
	{
		const FImperialShipStats& S = Ship()->GetStats();
		PhaseNumbers.Add(TEXT("shots"), S.Shots);
		PhaseNumbers.Add(TEXT("fighterHits"), S.FighterHits);
		PhaseNumbers.Add(TEXT("worstTipM"), S.WorstTipM);
		if (S.Shots == 0)
		{
			Fail(TEXT("imperial_guns: no gun fired"));
		}
		if (S.WorstTipM > 0.5)
		{
			Fail(FString::Printf(TEXT("imperial_guns: a shell left %.1f m from the drawn end of its barrel"), S.WorstTipM));
		}
	};
	Phases.Add(Fight);

	FPhase Hurt;
	Hurt.Name = TEXT("imperial_breaking");
	Hurt.WarmupSeconds = 10.0f;
	Hurt.MeasureSeconds = 30.0f;
	Hurt.ScreenshotAt = 20.0f;
	Hurt.Setup = [=, this]()
	{
		Look(Ship()->ToWorld({95.0, 10.0, 50.0}), Ship()->ToWorld({0.0, 75.0, 14.0}), 60.0f, 17.8f);
		Ship()->StartDrill(true);
	};
	Hurt.Verify = [=, this]()
	{
		const FImperialShipStats& S = Ship()->GetStats();
		PhaseNumbers.Add(TEXT("shipHits"), S.ShipHits);
		PhaseNumbers.Add(TEXT("partsBroken"), S.PartsBroken);
		PhaseNumbers.Add(TEXT("partsLanded"), S.PartsLanded);
		PhaseNumbers.Add(TEXT("fightersDown"), S.FightersDown);
		Notes.Add(FString::Printf(TEXT("%d shots from the ship, %d fighter hits, %d fighters down; %d hits on the ship, %d parts off, %d landed"), S.Shots, S.FighterHits,
			S.FightersDown, S.ShipHits, S.PartsBroken, S.PartsLanded));
		if (S.PartsBroken == 0)
		{
			Fail(TEXT("imperial_breaking: nothing came off the ship"));
		}
		Ship()->StopDrill();
	};
	Phases.Add(Hurt);

	// The rooms by themselves, from the preview pictures' own places at eye height.
	static const FImperialSmokeView Rooms[] = {
		{TEXT("corridor"), {0.35, 0.7, 1.68}, {-0.1, 9.0, 1.45}, 68.0f, 12.0f},
		{TEXT("hangar"), {9.6, -4.9, 1.7}, {-7.0, 1.4, 2.6}, 72.0f, 12.0f},
		{TEXT("bridge"), {3.1, 3.4, 1.72}, {-1.2, 13.5, 1.45}, 74.0f, 12.0f},
		{TEXT("engine"), {-5.6, 1.35, 5.1}, {0.9, 8.6, 2.7}, 78.0f, 12.0f},
		{TEXT("quarters"), {0.55, 1.25, 1.68}, {-0.35, 8.0, 1.15}, 74.0f, 12.0f},
		{TEXT("mess"), {3.0, 0.9, 1.68}, {-1.6, 7.6, 1.2}, 74.0f, 12.0f},
		{TEXT("armoury"), {1.0, 0.75, 1.68}, {-0.6, 7.2, 1.25}, 74.0f, 12.0f},
	};
	for (const FImperialSmokeView& View : Rooms)
	{
		FPhase Phase;
		Phase.Name = FString::Printf(TEXT("imperial_room_%s"), View.Name);
		Phase.WarmupSeconds = 5.0f;
		Phase.MeasureSeconds = 3.0f;
		Phase.Setup = [=, this]()
		{
			Ship()->Hide();
			if (!Ship()->ShowRoom(View.Name, ImperialSmokeRoom))
			{
				Fail(FString::Printf(TEXT("imperial_room_%s: the room did not load"), View.Name));
				return;
			}
			const auto In = [](const colony::ShipPoint& P) { return ImperialSmokeRoom + FVector(-P.x, P.y, P.z) * 100.0; };
			Look(In(View.Eye), In(View.At), View.Fov, View.Hour);
		};
		Phase.Verify = [=, this]() { PhaseNumbers.Add(TEXT("lamps"), Ship()->GetStats().Lamps); };
		Phases.Add(Phase);
	}
}
