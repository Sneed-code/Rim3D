// Smoke test `firstperson` (docs/design/first-person.md): the player looks out of their own eyes with one gun of every kind of
// hold in hand. Each must be held before the eyes with both hands reaching it, be seen in the picture, come up to its sights,
// fire and reload; a melee weapon must not be hidden or drawn at the camera's place; Caps Lock's switch must go both ways.
// Nothing here depends on the frame rate. Pictures of each: Saved/Smoke/firstperson/.
#include "SmokeTest.h"

#include "FightSubsystem.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"
#include "SkySubsystem.h"
#include "WeaponDrawSubsystem.h"

#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include "Engine/World.h"

#include <string>

namespace
{
	const FVector FirstPersonSmokeOrigin(-2700000.0, 2100000.0, 0.0);

	struct FFirstPersonSmokeGun
	{
		const char* Def;
		const TCHAR* Name;
		bool bAims;  // comes up to its sights
	};
	/** One of each kind of hold. */
	const FFirstPersonSmokeGun FirstPersonSmokeGuns[] = {
		{"Gun_AssaultRifle", TEXT("rifle"), true},
		{"Gun_BoltActionRifle", TEXT("bolt"), true},
		{"Gun_Autopistol", TEXT("pistol"), true},
		{"Gun_PumpShotgun", TEXT("shotgun"), true},
		{"Gun_LMG", TEXT("lmg"), true},
		{"Gun_Minigun", TEXT("minigun"), false},
		{"Gun_GrenadeLauncher", TEXT("launcher"), false},
		{"Gun_RecurveBow", TEXT("bow"), false},
	};
	/** A hand may stay this far short of the gun (cm): small bodies, and a frame between two places. */
	constexpr float FirstPersonSmokeShortCm = 3.0f;

	struct FFirstPersonSmokeState
	{
		colony::Entity Me = colony::kNoEntity;
		int32 GunFrames = 0;
		int32 BodyFrames = 0;
		int32 Shots = 0;
		float WorstShort = 0.0f;
		bool bReloading = false;
		bool bAsked = false;
		float RunSpeed = 0.0f;
		float ShotSpeed = 0.0f;
		float BackSpeed = 0.0f;
	};
}

void USmokeTestSubsystem::BuildFirstPersonPhases()
{
	MaxPhaseStep = 0.1f;  // a frozen frame must not use up a short phase
	const TSharedRef<FFirstPersonSmokeState> State = MakeShared<FFirstPersonSmokeState>();
	const auto AddPhase = [this](const FString& Name, TFunction<void()> Setup, float Warm, float Measure, TFunction<void()> Check)
	{
		FPhase Phase;
		Phase.Name = Name;
		Phase.Setup = MoveTemp(Setup);
		Phase.WarmupSeconds = Warm;
		Phase.MeasureSeconds = Measure;
		Phase.Verify = MoveTemp(Check);
		Phase.PopGuardOff = TEXT("the test puts another weapon in their hands");
		Phases.Add(MoveTemp(Phase));
	};
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Prot = [this]() { return GetWorld()->GetSubsystem<UProtagonistSubsystem>(); };
	const auto Fight = [this]() { return GetWorld()->GetSubsystem<UFightSubsystem>(); };
	const auto Draw = [this]() { return GetWorld()->GetSubsystem<UWeaponDrawSubsystem>(); };
	const auto ViewOf = [=]() { return Bridge()->GetCurrentSnapshot().find(State->Me); };
	const auto Give = [=, this](const char* Def)
	{
		colony::Sim* const Sim = const_cast<colony::Sim*>(Bridge()->GetSim());
		if (!Sim || !Sim->combat().equip(State->Me, Sim->things().make(Sim->defs().idOf("Things", Def))))
		{
			Fail(FString::Printf(TEXT("%s can't be put in the player's hands"), UTF8_TO_TCHAR(Def)));
		}
	};

	AddPhase(TEXT("firstperson_start"), [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !Prot() || !Fight() || !Draw())
		{
			Fail(TEXT("USimSubsystem, UProtagonistSubsystem, UFightSubsystem or UWeaponDrawSubsystem did not start"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 128;
		Options.bFlatMap = true;
		Options.Scenario = TEXT("Crashlanded");
		B->SetWorldOrigin(FirstPersonSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetSpeed(1);
		if (USkySubsystem* Sky = GetWorld()->GetSubsystem<USkySubsystem>())
		{
			Sky->SetHourOverride(11.0f);
		}
	}, 2.0f, 0.5f, [=]() {});

	AddPhase(TEXT("firstperson_on"), [=, this]()
	{
		State->Me = Prot()->FindProtagonist();
		if (!Prot()->EnterDirectMode(State->Me))
		{
			Fail(TEXT("could not take control of the protagonist"));
			return;
		}
		Prot()->GetBody()->SetFirstPerson(true);
	}, 1.0f, 1.0f, [=, this]()
	{
		if (!Prot()->GetBody() || !Prot()->GetBody()->IsFirstPerson())
		{
			Fail(TEXT("first person did not come on"));
		}
	});
	Phases.Last().Ready = [=]() { return Prot()->GetBody() && Prot()->GetBody()->IsFirstPerson(); };

	for (const FFirstPersonSmokeGun& Gun : FirstPersonSmokeGuns)
	{
		const FString Name = FString(TEXT("firstperson_")) + Gun.Name;
		const bool bAims = Gun.bAims;
		const char* const Def = Gun.Def;
		const auto Watch = [=]() { State->WorstShort = FMath::Max(State->WorstShort, Draw()->GetViewGunShort()); };
		const auto InHands = [=]()
		{
			const colony::ThingView* Me = ViewOf();
			return Me && Me->weapon == Bridge()->GetDefs()->idOf("Things", Def) && Draw()->GetViewGunFrames() > State->GunFrames + 5;
		};
		const auto Checked = [=, this](const TCHAR* What)
		{
			const FVector At = Draw()->GetViewGunPlace().GetLocation();
			Notes.Add(FString::Printf(TEXT("%s %s: %.1f ahead, %.1f right, %.1f up, a hand at most %.1f cm short"), *Name, What, At.X, At.Y, At.Z, State->WorstShort));
			if (Draw()->GetViewGunFrames() <= State->GunFrames)
			{
				Fail(FString::Printf(TEXT("%s %s: the gun was not held before the eyes"), *Name, What));
			}
			if (Draw()->GetViewBodyFrames() <= State->BodyFrames)
			{
				Fail(FString::Printf(TEXT("%s %s: the body was not looked out of"), *Name, What));
			}
			if (State->WorstShort > FirstPersonSmokeShortCm)
			{
				Fail(FString::Printf(TEXT("%s %s: a hand stays %.1f cm short of the gun"), *Name, What, State->WorstShort));
			}
			if (At.X < 2.0 || At.X > 95.0 || FMath::Abs(At.Y) > 45.0 || At.Z < -60.0 || At.Z > 25.0)
			{
				Fail(FString::Printf(TEXT("%s %s: the gun is out of the picture"), *Name, What));
			}
		};
		const auto Begin = [=]()
		{
			State->GunFrames = Draw()->GetViewGunFrames();
			State->BodyFrames = Draw()->GetViewBodyFrames();
			State->WorstShort = 0.0f;
		};

		// From the hip.
		AddPhase(Name + TEXT("_hip"), [=]()
		{
			Begin();
			Prot()->GetBody()->SetScriptedAim(false);
			Fight()->SetScriptedBowDraw(false);
			Give(Def);
		}, 2.5f, 1.0f, [=]() { Checked(TEXT("hip")); });
		Phases.Last().Ready = InHands;
		Phases.Last().OnFrame = [=, this]()
		{
			// Measured once it is up: on the way the other hand comes later.
			if (PhaseTime < Phases[PhaseIndex].WarmupSeconds)
			{
				State->WorstShort = 0.0f;
			}
			Watch();
		};

		// Aimed: the gun comes up to the eye.
		AddPhase(Name + TEXT("_aim"), [=]()
		{
			Begin();
			Prot()->GetBody()->SetScriptedAim(true);
			Fight()->SetScriptedBowDraw(true);
		}, 1.5f, 1.0f, [=, this]()
		{
			Checked(TEXT("aim"));
			if (Prot()->GetBody()->GetAimBlend() < 0.95f)
			{
				Fail(FString::Printf(TEXT("%s: the aim did not come up"), *Name));
			}
			if (bAims && FMath::Abs(Draw()->GetViewGunPlace().GetLocation().Y) > 9.0)
			{
				Fail(FString::Printf(TEXT("%s: aimed, the gun is not before the eye"), *Name));
			}
		});
		Phases.Last().OnFrame = Watch;

		// Fired, then reloaded.
		AddPhase(Name + TEXT("_reload"), [=]()
		{
			Begin();
			Prot()->GetBody()->SetScriptedAim(false);
			Fight()->SetScriptedBowDraw(false);
			State->Shots = Fight()->GetShotsSeen();
			State->bAsked = State->bReloading = false;
		}, 1.0f, 1.2f, [=, this]()
		{
			Checked(TEXT("reload"));
			const int32 Fired = Fight()->GetShotsSeen() - State->Shots;
			Notes.Add(FString::Printf(TEXT("%s: %d shots, %s"), *Name, Fired, State->bReloading ? TEXT("reloads") : TEXT("no reload")));
			if (Fired < 1)
			{
				Fail(FString::Printf(TEXT("%s: no shot in first person"), *Name));
			}
			const colony::ThingView* Me = ViewOf();
			if (Me && Me->magazineSize > 0 && !State->bReloading)
			{
				Fail(FString::Printf(TEXT("%s: no reload in first person"), *Name));
			}
		});
		Phases.Last().Ready = [=]()
		{
			const colony::ThingView* Me = ViewOf();
			return Fight()->GetShotsSeen() > State->Shots && Me && (Me->magazineSize <= 0 || State->bReloading);
		};
		Phases.Last().OnFrame = [=]()
		{
			Watch();
			if (Fight()->GetShotsSeen() == State->Shots)
			{
				Fight()->Fire(1.0f);
			}
			else if (!State->bReloading)
			{
				Fight()->Reload();
				const colony::ThingView* Me = ViewOf();
				// A magazine shows `reloading`; refillLeft belongs to the guns with a store of bursts (Snapshot.h).
				State->bReloading = Me && (Me->reloading || Me->refillLeft > 0);
			}
		};
	}

	// A melee weapon: the body's own arms hold it, and the player sees them.
	AddPhase(TEXT("firstperson_melee"), [=]()
	{
		State->GunFrames = Draw()->GetViewGunFrames();
		State->BodyFrames = Draw()->GetViewBodyFrames();
		Give("Melee_Longsword");
	}, 2.0f, 1.0f, [=, this]()
	{
		const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
		const ASimPawnActor* Actor = Pawns ? Pawns->FindPawn(State->Me) : nullptr;
		if (!Prot()->GetBody()->IsFirstPerson() || !Actor || Actor->IsBodyHidden())
		{
			Fail(TEXT("firstperson_melee: a sword in hand, first person ends or the body is hidden"));
		}
		if (Draw()->GetViewBodyFrames() <= State->BodyFrames)
		{
			Fail(TEXT("firstperson_melee: the body was not looked out of"));
		}
	});

	// Back behind the body.
	AddPhase(TEXT("firstperson_off"), [=]()
	{
		Give("Gun_AssaultRifle");
		Prot()->GetBody()->SetFirstPerson(false);
	}, 1.5f, 1.0f, [=, this]()
	{
		const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
		const ASimPawnActor* Actor = Pawns ? Pawns->FindPawn(State->Me) : nullptr;
		if (Prot()->GetBody()->IsFirstPerson() || !Actor || Actor->IsBodyHidden() ||
			FVector::Dist2D(Prot()->GetBody()->GetViewLocation(), Actor->GetActorLocation()) < 100.0)
		{
			Fail(TEXT("firstperson_off: the camera did not go back behind the body"));
		}
	});

	// "Shooting slows you down" (gait.md): running, a shot, and the running pace again. Only writes its numbers down so far.
	AddPhase(TEXT("firstperson_shotslow"), [=]()
	{
		State->Shots = Fight()->GetShotsSeen();
		State->RunSpeed = State->ShotSpeed = State->BackSpeed = 0.0f;
		Prot()->GetBody()->ScriptShotSlow(true);
		Prot()->GetBody()->SetScriptedInput(0.0, 1.0, false);
	}, 1.0f, 1.5f, [=, this]()
	{
		Notes.Add(FString::Printf(TEXT("SHOT SLOW CHECK (advisory): running %.2f m/s, shooting %.2f, after it %.2f (a quarter, then all of it)"),
			State->RunSpeed, State->ShotSpeed, State->BackSpeed));
		Prot()->GetBody()->ScriptShotSlow(false);
		Prot()->GetBody()->SetScriptedInput(0.0, 0.0, false);
	});
	Phases.Last().OnFrame = [=, this]()
	{
		const AProtagonistPawn* const Runner = Prot()->GetBody();
		if (Fight()->GetShotsSeen() == State->Shots)
		{
			State->RunSpeed = Runner->GetTargetSpeed();
			if (PhaseTime > 0.5f)
			{
				Fight()->Fire(1.0f);
			}
		}
		else if (Runner->IsShotSlowed())
		{
			State->ShotSpeed = Runner->GetTargetSpeed();
		}
		else
		{
			State->BackSpeed = Runner->GetTargetSpeed();
		}
	};
}
