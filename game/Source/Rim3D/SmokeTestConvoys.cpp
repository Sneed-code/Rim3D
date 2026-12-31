// Smoke test `convoys` (docs/design/convoys.md): goods wagons come through the colony's map; they are drawn with their load, the panel
// opens, they are taken on as a guard's job and waved down. Nothing here depends on the frame rate.
#include "SmokeTest.h"

#include "ConvoySubsystem.h"
#include "OverseerPawn.h"
#include "OverseerSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Convoys.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

#include <algorithm>

namespace
{
	const FVector ConvoysSmokeOrigin(-2900000.0, 1800000.0, 0.0);

	struct FConvoysSmokeState
	{
		int32 PanelBefore = 0;
	};
}

void USmokeTestSubsystem::BuildConvoysPhases()
{
	MaxPhaseStep = 0.1f;  // a frozen frame must not use up a short phase
	const TSharedRef<FConvoysSmokeState> State = MakeShared<FConvoysSmokeState>();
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
	const auto Convoys = [this]() { return GetWorld()->GetSubsystem<UConvoySubsystem>(); };
	const auto First = [=]() -> const colony::ConvoyView*
	{
		const colony::Snapshot& Now = Bridge()->GetCurrentSnapshot();
		return Now.convoys.empty() ? nullptr : &Now.convoys.front();
	};
	const auto Steps = [=](int32 Count)
	{
		for (int32 I = 0; I < Count; ++I)
		{
			Bridge()->StepOnce();
		}
	};

	AddPhase(TEXT("convoys_start"), [=, this]()
	{
		USimSubsystem* B = Bridge();
		UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>();
		if (!B || !Convoys() || !Overseer)
		{
			Fail(TEXT("USimSubsystem, UConvoySubsystem or UOverseerSubsystem did not start"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 256;
		Options.Scenario = TEXT("Crashlanded");
		Options.bWorld = true;  // goods are only on the road between the towns of a world
		B->SetWorldOrigin(ConvoysSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		colony::DevEventCommand Call;
		Call.key = "road:goods";
		B->Submit(std::move(Call));
		Steps(2);
		if (!First())
		{
			Fail(TEXT("convoys_start: no goods wagons came"));
			return;
		}
		// Onto the map: its animals walk behind the leader and come after him.
		const auto Carried = [=]()
		{
			const colony::ConvoyView* Seen = First();
			return Seen && std::any_of(Seen->carriers.begin(), Seen->carriers.end(), [](const colony::ConvoyCarrierView& Each) { return Each.kind != 255; });
		};
		for (int32 I = 0; I < 1200 && First() && !Carried(); ++I)
		{
			Steps(1);
		}
		if (!Carried())
		{
			Fail(TEXT("convoys_start: its leader came, but no animal, wagon or truck"));
			return;
		}
		Steps(100);  // a little further in
		if (!Overseer->EnterOverseerMode())
		{
			Fail(TEXT("convoys_start: the overseer camera did not start"));
			return;
		}
		if (AOverseerPawn* Eye = Overseer->GetOverseerPawn(); Eye && First())
		{
			Eye->FocusOn(B->SimToWorld(First()->x, First()->y, 0));
			Eye->SnapCamera();
		}
	}, 4.0f, 1.0f, [=, this]()
	{
		const FConvoyStats& Stats = Convoys()->GetStats();
		if (!Convoys()->Trailer() || !Convoys()->GoodsCar())
		{
			Fail(TEXT("convoys_start: the trailer or the goods car has no model"));
		}
		if (!Stats.Missing.IsEmpty())
		{
			Fail(FString::Printf(TEXT("convoys_start: models are missing: %s"), *FString::Join(Stats.Missing, TEXT(", "))));
		}
		if (Stats.Wagons + Stats.Packs + Stats.Trailers <= 0)
		{
			Fail(TEXT("convoys_start: no wagon and no pack is drawn"));
		}
	});
	Phases.Last().Ready = [=]() { return Convoys()->GetStats().Wagons + Convoys()->GetStats().Packs + Convoys()->GetStats().Trailers > 0; };

	AddPhase(TEXT("convoys_panel"), [=]()
	{
		State->PanelBefore = Convoys()->GetStats().PanelFrames;
		if (First())
		{
			Convoys()->Select(First()->visit);
		}
	}, 1.0f, 1.0f, [=, this]()
	{
		if (Convoys()->GetStats().PanelFrames <= State->PanelBefore)
		{
			Fail(TEXT("convoys_panel: the panel was not drawn"));
		}
		if (First() && !Convoys()->Order("attack", First()->visit))
		{
			Fail(TEXT("convoys_panel: nobody of the colony's could give the order"));
		}
	});
}
