// Smoke test `gunflash` (docs/design/gun-flash.md): a colonist fires a rifle at midnight and every shot must show its picture
// and its light, drawn in at least two frames; then six kinds of gun flash in a row, held still for a picture, at midnight
// and at noon. Nothing here depends on the frame rate.
#include "SmokeTest.h"

#include "FightSubsystem.h"
#include "GunFlashSubsystem.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"
#include "SkySubsystem.h"

#include "ColonySim/Defs.h"
#include "ColonySim/GunFlash.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include "Engine/World.h"

namespace
{
	const FVector GunFlashSmokeOrigin(2900000.0, -1900000.0, 0.0);
	const char* const GunFlashSmokeGuns[] = {"Gun_Autopistol", "Gun_AssaultRifle", "Gun_PumpShotgun", "Gun_SniperRifle", "Gun_ChargeRifle", "Gun_PulseLaser"};
	constexpr int32 GunFlashSmokeCount = 6;

	struct FGunFlashSmokeState
	{
		colony::Entity Me = colony::kNoEntity;
		int32 Shots = 0;
		int32 Fired = 0;
		int32 Pictures = 0;
		int32 Lights = 0;
		float Night = 0.0f;
	};
}

void USmokeTestSubsystem::BuildGunFlashPhases()
{
	MaxPhaseStep = 0.1f;  // a frozen frame must not use up a short phase
	const TSharedRef<FGunFlashSmokeState> State = MakeShared<FGunFlashSmokeState>();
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
	const auto Prot = [this]() { return GetWorld()->GetSubsystem<UProtagonistSubsystem>(); };
	const auto Fight = [this]() { return GetWorld()->GetSubsystem<UFightSubsystem>(); };
	const auto Flash = [this]() { return GetWorld()->GetSubsystem<UGunFlashSubsystem>(); };
	const auto SetHour = [this](float Hour)
	{
		if (USkySubsystem* Sky = GetWorld()->GetSubsystem<USkySubsystem>())
		{
			Sky->SetHourOverride(Hour);
		}
	};

	AddPhase(TEXT("gunflash_start"), [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !Prot() || !Fight() || !Flash())
		{
			Fail(TEXT("USimSubsystem, UProtagonistSubsystem, UFightSubsystem or UGunFlashSubsystem did not start"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 128;
		Options.bFlatMap = true;
		Options.Scenario = TEXT("Crashlanded");
		B->SetWorldOrigin(GunFlashSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetSpeed(1);
		SetHour(0.5f);
	}, 2.0f, 0.5f, [=]() {});

	// Takes the protagonist over: they come out of the crash with a bolt-action rifle in their hands.
	AddPhase(TEXT("gunflash_rifle"), [=, this]()
	{
		State->Me = Prot()->FindProtagonist();
		if (!Prot()->EnterDirectMode(State->Me))
		{
			Fail(TEXT("gunflash_rifle: could not take control of the protagonist"));
			return;
		}
		Prot()->GetBody()->SetFirstPerson(false);
	}, 1.0f, 1.0f, [=, this]()
	{
		const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Me);
		if (!Me || !Me->weapon.valid())
		{
			Fail(TEXT("gunflash_rifle: the protagonist has no gun in their hands"));
		}
	});
	Phases.Last().Ready = [=]()
	{
		const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Me);
		return Me && Me->weapon.valid();
	};

	AddPhase(TEXT("gunflash_shots"), [=]()
	{
		State->Shots = Fight()->GetShotsSeen();
		State->Fired = Flash()->GetFired();
		State->Pictures = Flash()->GetPictures();
		State->Lights = Flash()->GetLightsGiven();
	}, 1.0f, 1.0f, [=, this]()
	{
		const int32 Shots = Fight()->GetShotsSeen() - State->Shots;
		const int32 Fired = Flash()->GetFired() - State->Fired;
		const int32 Pictures = Flash()->GetPictures() - State->Pictures;
		const int32 Given = Flash()->GetLightsGiven() - State->Lights;
		Notes.Add(FString::Printf(TEXT("gunflash_shots: %d shots, %d flashes, %d pictures, %d lights, each light in at least %d frames"), Shots, Fired, Pictures, Given, Flash()->GetFewestFrames()));
		if (Shots < 3)
		{
			Fail(FString::Printf(TEXT("gunflash_shots: only %d shots were fired"), Shots));
		}
		else if (Fired < Shots || Pictures < Shots || Given < Shots)
		{
			Fail(TEXT("gunflash_shots: a shot had no flash, no picture or no light"));
		}
		if (Flash()->GetFewestFrames() < colony::draw::kFlashFrames)
		{
			Fail(TEXT("gunflash_shots: a flash was over before it was drawn twice"));
		}
	});
	Phases.Last().OnFrame = [=]()
	{
		// The trigger is let go in time for the last flash to end.
		if (Fight()->GetShotsSeen() - State->Shots < 3)
		{
			Fight()->Fire();
		}
	};
	Phases.Last().Ready = [=]() { return Fight()->GetShotsSeen() - State->Shots >= 3; };

	// Six guns side by side, held at their brightest. The hour is set first, so the camera has got used to it.
	const auto Row = [=, this](const TCHAR* Name, float Hour, bool bNight)
	{
		AddPhase(*(FString(Name) + TEXT("_wait")), [=, this]()
		{
			SetHour(Hour);
			FVector Me = FVector::ZeroVector;
			Bridge()->GetBlendedLocation(State->Me, Me);
			const FVector Eye = Me + FVector(-700.0, 0.0, 230.0);
			ViewFrom(Eye, (Me + FVector(300.0, 0.0, 90.0) - Eye).Rotation());
		}, 4.0f, 0.5f, [=]() {});
		AddPhase(Name, [=]()
		{
			FVector Me = FVector::ZeroVector;
			Bridge()->GetBlendedLocation(State->Me, Me);
			Flash()->SetHold(true);
			for (int32 I = 0; I < GunFlashSmokeCount; ++I)
			{
				const colony::DefDatabase& Defs = *Bridge()->GetDefs();
				const colony::draw::GunFlashLook Look = colony::draw::gunFlashOf(Defs, Defs.idOf("Things", GunFlashSmokeGuns[I]), true);
				Flash()->Fire(1000000u + static_cast<uint32>(I), Me + FVector(150.0, (I - 2.5) * 200.0, 120.0), FVector(0.25, 1.0, 0.0), Look);
			}
		}, 0.5f, 1.0f, [=, this]()
		{
			const float Now = Flash()->GetBrightestCandelas();
			Notes.Add(FString::Printf(TEXT("%s: %d lights lit, the brightest %.0f cd"), bNight ? TEXT("night") : TEXT("noon"), Flash()->GetLitNow(), Now));
			if (const USkySubsystem* Sky = GetWorld()->GetSubsystem<USkySubsystem>())
			{
				Notes.Add(FString::Printf(TEXT("the light calls for %.2f EV, the camera is at %.2f EV, under trees %.2f"), Sky->GetExposure(), Sky->GetMeasuredExposure(), Sky->GetCanopyShare()));
				if (!bNight && Sky->GetCanopyShare() > 0.9f && Sky->GetOutdoorMinEV() > Sky->GetExposure() - 3.0f)
				{
					Fail(TEXT("under trees at noon the camera may not open up"));
				}
			}
			if (Flash()->GetLitNow() < GunFlashSmokeCount || Now <= 0.0f)
			{
				Fail(TEXT("a row of six guns did not light six lights"));
			}
			if (bNight)
			{
				State->Night = Now;
			}
			else if (Now <= State->Night)
			{
				Fail(TEXT("the light does not follow the camera from night to noon"));
			}
			Flash()->SetHold(false);
		});
	};
	Row(TEXT("gunflash_night"), 0.5f, true);
	Row(TEXT("gunflash_noon"), 12.0f, false);
}
