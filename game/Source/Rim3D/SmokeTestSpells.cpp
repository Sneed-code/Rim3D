// Smoke test `spells` (docs/design/abilities.md; sneed 2026-12-24): the main character on a flat map is given Fireball and
// Thunderbolt by the developer's ticks, swells a ball of fire to its full size, lobs it, and calls lightning down on another
// spot. Seen: the fire in the hand and in the air, the burst and what burns after it, the arcs before the bolt, and the bolt.
// Each phase waits for what must have happened, never for a number of frames.
#include "SmokeTest.h"

#include "HAL/IConsoleManager.h"

#include "LightningBoltSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"
#include "SpellGasSubsystem.h"
#include "SpellSubsystem.h"

#include "ColonySim/Abilities.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

namespace
{
	const FVector SpellsSmokeOrigin(-2150000.0, 0.0, 0.0);

	struct FSpellsSmokeState
	{
		colony::Entity Me = colony::kNoEntity;
		FVector Fire = FVector::ZeroVector;  // metres
		FVector Bolt = FVector::ZeroVector;
		int32 BurstsBefore = 0;
		int32 BoltsBefore = 0;
		int32 FramesBefore = 0;
		bool bPutOut = false;
	};
}

void USmokeTestSubsystem::BuildSpellsPhases()
{
	MaxPhaseStep = 0.1f;
	const TSharedRef<FSpellsSmokeState> State = MakeShared<FSpellsSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Spells = [this]() { return GetWorld()->GetSubsystem<USpellSubsystem>(); };
	const auto Lightning = [this]() { return GetWorld()->GetSubsystem<ULightningBoltSubsystem>(); };
	const auto Gas = [this]() { return GetWorld()->GetSubsystem<USpellGasSubsystem>(); };

	FPhase Setup;
	Setup.Name = TEXT("spells_setup");
	Setup.WarmupSeconds = 4.0f;
	Setup.MeasureSeconds = 1.0f;
	Setup.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		UProtagonistSubsystem* P = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
		if (!B || !P || !Spells() || !Lightning() || !Gas())
		{
			Fail(TEXT("USimSubsystem, UProtagonistSubsystem, USpellSubsystem, ULightningBoltSubsystem or USpellGasSubsystem did not start"));
			return;
		}
		if (IConsoleVariable* Hour = IConsoleManager::Get().FindConsoleVariable(TEXT("Sky.Hour")))
		{
			Hour->Set(18.3f, ECVF_SetByCode);  // dusk: the fire and the lightning light the ground
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 128;
		Options.bFlatMap = true;
		Options.Scenario = TEXT("Crashlanded");
		B->SetWorldOrigin(SpellsSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetSpeed(1);
		State->Me = P->FindProtagonist();
		B->StepOnce();
		if (State->Me == colony::kNoEntity || !P->EnterDirectMode(State->Me))
		{
			Fail(TEXT("could not take control of the protagonist"));
			return;
		}
		const colony::ThingView* Me = B->GetCurrentSnapshot().find(State->Me);
		if (!Me)
		{
			Fail(TEXT("the protagonist is not in the snapshot"));
			return;
		}
		State->Fire = FVector(Me->x + 15.0, Me->y, Me->z);
		State->Bolt = FVector(Me->x + 14.0, Me->y + 5.0, Me->z);
		for (const char* Key : {"ability:Fireball", "ability:Thunderbolt"})
		{
			colony::AbilityCommand Tick;
			Tick.action = colony::AbilityAction::Grant;
			Tick.pawn = State->Me;
			Tick.key = Key;
			B->Submit(Tick);
		}
		colony::AbilityCommand Free;
		Free.action = colony::AbilityAction::Options;
		Free.x = 1.0f;
		Free.y = 1.0f;
		B->Submit(Free);
		B->StepOnce();
	};
	Setup.Verify = [=, this]()
	{
		const colony::AbilitySystem& Abilities = Bridge()->GetSim()->abilities();
		if (!Abilities.knows(State->Me, "Fireball") || !Abilities.knows(State->Me, "Thunderbolt"))
		{
			Fail(TEXT("spells_setup: the developer's ticks did not give both spells"));
		}
		if (!Lightning()->IsReady())
		{
			Fail(TEXT("spells_setup: the bolt's material is missing (art step spell-art)"));
		}
		if (!Gas()->IsReady())
		{
			Fail(TEXT("spells_setup: the simulated fire is missing (art step spell-art, assets/spells/*.gas)"));
		}
	};
	Phases.Add(MoveTemp(Setup));

	FPhase Swell;
	Swell.Name = TEXT("spells_fire_hand");
	Swell.WarmupSeconds = 0.1f;
	Swell.MeasureSeconds = 0.2f;
	Swell.ScreenshotAt = 0.0f;
	Swell.Setup = [=, this]()
	{
		State->BurstsBefore = Spells()->GetStats().Bursts;
		Spells()->CastForTest(8, State->Fire);
	};
	// Full, or already away if the machine hangs that long.
	Swell.Ready = [=]() { return Spells()->GetStats().HighestPower > 0.95f || Spells()->GetStats().Bursts > State->BurstsBefore; };
	Swell.Verify = [=, this]()
	{
		PhaseNumbers.Add(TEXT("castFrames"), Spells()->GetStats().CastFrames);
		PhaseNumbers.Add(TEXT("guideFrames"), Spells()->GetStats().GuideFrames);
		if (Spells()->GetStats().CastFrames == 0)
		{
			Fail(TEXT("spells_fire_hand: no fire was drawn in the hand"));
		}
	};
	Phases.Add(MoveTemp(Swell));

	FPhase Burst;
	Burst.Name = TEXT("spells_fire_burst");
	Burst.WarmupSeconds = 0.1f;
	Burst.MeasureSeconds = 2.0f;
	Burst.ScreenshotAt = 0.05f;
	Burst.Setup = [=]() { Spells()->ReleaseForTest(); };
	Burst.Ready = [=]() { return Spells()->GetStats().Bursts > State->BurstsBefore; };
	Burst.Verify = [=, this]()
	{
		const FSpellStats& Stats = Spells()->GetStats();
		const int32 Burning = static_cast<int32>(Bridge()->GetCurrentSnapshot().fires.size());
		PhaseNumbers.Add(TEXT("ballFrames"), Stats.BallFrames);
		PhaseNumbers.Add(TEXT("fires"), Burning);
		if (Stats.Bursts == State->BurstsBefore)
		{
			Fail(TEXT("spells_fire_burst: the ball never went off"));
		}
		const FSpellGasStats& Fire = Gas()->GetStats();
		PhaseNumbers.Add(TEXT("gasFlightFrames"), Fire.FlightFrames);
		PhaseNumbers.Add(TEXT("gasBurstFrames"), Fire.BurstFrames);
		PhaseNumbers.Add(TEXT("cinders"), Fire.Cinders);
		PhaseNumbers.Add(TEXT("liveFrames"), Fire.LiveFrames);
		PhaseNumbers.Add(TEXT("liveSteps"), Fire.LiveSteps);
		PhaseNumbers.Add(TEXT("liveSolids"), Fire.LiveSolids);
		if (Fire.LiveBursts == 0 || Fire.LiveSteps == 0 || Fire.LiveFrames == 0)
		{
			Fail(TEXT("spells_fire_burst: the burst was played, not worked out live (Plugins/LiveGas, M_SpellLive)"));
		}
		if (Fire.Bursts == 0 || Fire.BurstFrames == 0)
		{
			Fail(TEXT("spells_fire_burst: the burst of simulated fire was not drawn"));
		}
		else if (Fire.Cinders == 0)
		{
			Fail(TEXT("spells_fire_burst: no cinders flew"));
		}
	};
	Phases.Add(MoveTemp(Burst));

	FPhase Bolt;
	Bolt.Name = TEXT("spells_bolt");
	Bolt.WarmupSeconds = 0.1f;
	Bolt.MeasureSeconds = 1.5f;
	Bolt.ScreenshotAt = 0.0f;
	Bolt.Setup = [=]()
	{
		State->BoltsBefore = Lightning()->GetStats().Bolts;
		Spells()->CastForTest(9, State->Bolt);
	};
	Bolt.Ready = [=]() { return Lightning()->GetStats().Bolts > State->BoltsBefore; };
	Bolt.Verify = [=, this]()
	{
		const FLightningBoltStats& Stats = Lightning()->GetStats();
		PhaseNumbers.Add(TEXT("bolts"), Stats.Bolts);
		PhaseNumbers.Add(TEXT("litFrames"), Stats.LitFrames);
		PhaseNumbers.Add(TEXT("arcFrames"), Stats.ArcFrames);
		PhaseNumbers.Add(TEXT("feelers"), Stats.Feelers);
		if (Stats.Bolts == State->BoltsBefore)
		{
			Fail(TEXT("spells_bolt: the lightning never came down"));
		}
		else if (Stats.LitFrames == 0)
		{
			Fail(TEXT("spells_bolt: the channel was never lit"));
		}
		else if (Stats.Feelers == 0)
		{
			Fail(TEXT("spells_bolt: the cloud never flickered before the strike"));
		}
		if (Spells()->GetStats().BodyFrames == 0)
		{
			Fail(TEXT("spells_bolt: the body never moved for a cast"));
		}
	};
	Phases.Add(MoveTemp(Bolt));

	// Put out in the middle of it: the body lets go by itself, and nothing of the cast is left on it.
	FPhase Broken;
	Broken.Name = TEXT("spells_put_out");
	Broken.WarmupSeconds = 0.1f;
	Broken.MeasureSeconds = 0.2f;
	Broken.Setup = [=]()
	{
		Spells()->CastForTest(8, State->Fire);
		State->bPutOut = false;
		State->FramesBefore = Spells()->GetStats().BodyFrames;
	};
	Broken.Ready = [=]()
	{
		if (!State->bPutOut)
		{
			if (Spells()->IsBodyCasting(State->Me) && Spells()->GetStats().BodyFrames > State->FramesBefore + 10)
			{
				Spells()->PutOutForTest();
				State->bPutOut = true;
			}
			return false;
		}
		return !Spells()->IsBodyCasting(State->Me);
	};
	Broken.Verify = [=, this]()
	{
		PhaseNumbers.Add(TEXT("mostHandSpeed"), Spells()->GetStats().MostSwing);
		if (!State->bPutOut || Spells()->IsBodyCasting(State->Me))
		{
			Fail(TEXT("spells_put_out: the body never came back from a cast that was put out"));
		}
	};
	Phases.Add(MoveTemp(Broken));
}
