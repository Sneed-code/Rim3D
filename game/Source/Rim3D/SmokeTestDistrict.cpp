// Smoke test `district` (docs/design/city-district-rules.md): the Harbourside square of Thalassa from the concept picture's
// own viewpoint, once per graphics setting, with what each costs. The frame times are written down, not judged: this has no
// pass mark until the first run has shown where it stands.
#include "SmokeTest.h"


#include "DistrictSubsystem.h"
#include "SimSubsystem.h"
#include "SkySubsystem.h"

namespace
{
	// Well over the test map, so that its ground and plants are out of the picture.
	const FVector DistrictSmokeOrigin(12500.0, 12500.0, 40000.0);
	constexpr double DistrictSmokeReach = 272.0; // as on the city's own map of 384 m: half its diagonal
}

void USmokeTestSubsystem::BuildDistrictPhases()
{
	const auto District = [this]() { return GetWorld()->GetSubsystem<UDistrictSubsystem>(); };
	const TSharedRef<int32> Last = MakeShared<int32>(0);

	FPhase Setup;
	Setup.Name = TEXT("district_setup");
	Setup.WarmupSeconds = 4.0f;
	Setup.MeasureSeconds = 1.0f;
	Setup.Setup = [=, this]()
	{
		USimSubsystem* const Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
		if (!Bridge || !District())
		{
			Fail(TEXT("USimSubsystem or UDistrictSubsystem did not start"));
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
		if (USkySubsystem* const Sky = GetWorld()->GetSubsystem<USkySubsystem>())
		{
			Sky->SetHourOverride(18.6f);
		}
		if (!District()->Show(TEXT("harbourside"), DistrictSmokeOrigin, 3, DistrictSmokeReach))
		{
			Fail(TEXT("district_setup: the scene did not load"));
		}
	};
	Setup.Verify = [=, this]()
	{
		const FDistrictStats& S = District()->GetStats();
		if (!S.bHasCommons)
		{
			Fail(TEXT("district_setup: the square under the highway is missing"));
		}
		if (S.Missing.Num() > 0)
		{
			Fail(FString::Printf(TEXT("district_setup: %d models are missing (art step district-art, plant-art): %s"), S.Missing.Num(), *FString::Join(S.Missing, TEXT(" "))));
		}
	};
	Phases.Add(Setup);

	const TCHAR* const Settings[] = {TEXT("low"), TEXT("medium"), TEXT("high"), TEXT("ultra")};
	for (int32 Setting = 0; Setting < 4; ++Setting)
	{
		FPhase Look;
		Look.Name = FString::Printf(TEXT("district_%s"), Settings[Setting]);
		Look.WarmupSeconds = 10.0f;
		Look.MeasureSeconds = 5.0f;
		Look.Setup = [=, this]()
		{
			if (!District()->Show(TEXT("harbourside"), DistrictSmokeOrigin, Setting, DistrictSmokeReach))
			{
				Fail(TEXT("district: the scene did not load"));
				return;
			}
			const FDistrictStats& S = District()->GetStats();
			ViewFrom(S.Eye, (S.Target - S.Eye).Rotation());
		};
		Look.Verify = [=, this]()
		{
			const FDistrictStats& S = District()->GetStats();
			PhaseNumbers.Add(TEXT("pieces"), S.Instances);
			PhaseNumbers.Add(TEXT("kinds"), S.Kinds);
			PhaseNumbers.Add(TEXT("cables"), S.Cables);
			PhaseNumbers.Add(TEXT("lamps"), S.Lamps);
			PhaseNumbers.Add(TEXT("litLamps"), S.LitLamps);
			PhaseNumbers.Add(TEXT("rulesMs"), S.RulesMs);
			PhaseNumbers.Add(TEXT("drawMs"), S.DrawMs);
			Notes.Add(FString::Printf(TEXT("%s: %d pieces of %d kinds, %d of %d lamps lit, rules %.0f ms, drawing %.0f ms"), Settings[Setting], S.Instances, S.Kinds,
				S.LitLamps, S.Lamps, S.RulesMs, S.DrawMs));
			if (S.Instances < *Last)
			{
				Fail(FString::Printf(TEXT("district_%s: fewer pieces than the setting below it"), Settings[Setting]));
			}
			*Last = S.Instances;
		};
		Phases.Add(Look);
	}
}
