// Smoke test `mind` (docs/design/abilities.md; sneed 2026-12-24): the main character on a flat map is given telekinesis by the
// developer's tick, lifts a slab of steel and slams it into the ground, then lifts a person, drags them sideways and up
// for a moment and throws them at a heap of steel. Seen: the bar, the thing in the air, the bent air, the arm, and the blows. Each phase waits for what must have
// happened, never for a number of frames. Last, focus slows the world while a rifle is aimed.
#include "SmokeTest.h"

#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"

#include "AbilitySubsystem.h"
#include "FocusTimeSubsystem.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Abilities.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <string>

namespace
{
	const FVector MindSmokeOrigin(-2050000.0, 0.0, 0.0);

	struct FMindSmokeState
	{
		colony::Entity Me = colony::kNoEntity;
		colony::Entity Steel = colony::kNoEntity;
		colony::Entity Person = colony::kNoEntity;
		FVector Heap = FVector::ZeroVector;  // metres
		int64 AimedStep = -1;
		int32 ImpactsBefore = 0;
		int32 FlungBefore = 0;
		bool bThrown = false;
		bool bHung = false;
		bool bFlew = false;
		bool bDragging = false;
		bool bDragged = false;
		FVector DragFrom = FVector::ZeroVector;  // metres
		float DragWent = 0.0f;
		bool bFocusAsked = false;
		double FocusAt = 0.0;
		double FocusFor = 0.0;
		float SlowestPace = 1.0f;
	};

	const colony::MindGripView* MindSmokeGrip(const USimSubsystem& Bridge, colony::Entity Me)
	{
		for (const colony::MindGripView& Grip : Bridge.GetCurrentSnapshot().grips)
		{
			if (Grip.caster == Me)
			{
				return &Grip;
			}
		}
		return nullptr;
	}
}

void USmokeTestSubsystem::BuildMindPhases()
{
	MaxPhaseStep = 0.1f;
	const TSharedRef<FMindSmokeState> State = MakeShared<FMindSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Mind = [this]() { return GetWorld()->GetSubsystem<UAbilitySubsystem>(); };

	FPhase Setup;
	Setup.Name = TEXT("mind_setup");
	Setup.WarmupSeconds = 4.0f;
	Setup.MeasureSeconds = 1.0f;
	Setup.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		UProtagonistSubsystem* P = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
		if (!B || !P || !Mind())
		{
			Fail(TEXT("USimSubsystem, UProtagonistSubsystem or UAbilitySubsystem did not start"));
			return;
		}
		if (IConsoleVariable* Hour = IConsoleManager::Get().FindConsoleVariable(TEXT("Sky.Hour")))
		{
			Hour->Set(16.0f, ECVF_SetByCode);
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 128;
		Options.bFlatMap = true;
		Options.Scenario = TEXT("Crashlanded");
		B->SetWorldOrigin(MindSmokeOrigin);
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
		const colony::CellPos Here{FMath::FloorToInt32(Me->x) + 6, FMath::FloorToInt32(Me->y), Me->level};
		B->Submit(colony::SpawnThingCommand{"Steel", Here, 60});
		State->Heap = FVector(Here.x + 0.5, Here.y + 0.5, Me->z + 0.4);
		colony::AbilityCommand Tick;
		Tick.action = colony::AbilityAction::Grant;
		Tick.pawn = State->Me;
		Tick.key = "ability:Telekinesis";
		B->Submit(Tick);
		colony::AbilityCommand Free;
		Free.action = colony::AbilityAction::Options;
		Free.x = 1.0f;
		Free.y = 1.0f;
		B->Submit(Free);
		B->StepOnce();
	};
	Setup.Verify = [=, this]()
	{
		const USimSubsystem* B = Bridge();
		const colony::AbilitySystem& Abilities = B->GetSim()->abilities();
		if (!Abilities.knows(State->Me, "Telekinesis"))
		{
			Fail(TEXT("mind_setup: the developer's tick did not give telekinesis"));
		}
		if (Mind()->GetStats().TilesDrawn == 0)
		{
			Fail(TEXT("mind_setup: the ability bar was not drawn"));
		}
		// The nearest steel and the nearest other person that can be lifted from here.
		const colony::AbilityDef* Def = Abilities.find("Telekinesis");
		float SteelFar = 1.0e9f, PersonFar = 1.0e9f;
		const colony::ThingView* Me = B->GetCurrentSnapshot().find(State->Me);
		for (const colony::ThingView& View : B->GetCurrentSnapshot().things)
		{
			float Kg = 0.0f;
			std::string Why;
			if (!Def || !Me || View.id == State->Me || !Abilities.canGrab(State->Me, *Def, View.id, Kg, Why))
			{
				continue;
			}
			const float Far = FMath::Square(View.x - Me->x) + FMath::Square(View.y - Me->y);
			if (View.category == colony::ThingCategory::Pawn && Far < PersonFar)
			{
				PersonFar = Far;
				State->Person = View.id;
			}
			else if (View.category == colony::ThingCategory::Item && View.def == B->GetSim()->defs().idOf("Things", "Steel") && Far < SteelFar)
			{
				SteelFar = Far;
				State->Steel = View.id;
			}
		}
		if (State->Steel == colony::kNoEntity)
		{
			Fail(TEXT("mind_setup: no steel that can be lifted"));
		}
	};
	Phases.Add(MoveTemp(Setup));

	const auto AddThrow = [=, this](const TCHAR* Name, bool bPerson)
	{
		FPhase Phase;
		Phase.Name = Name;
		Phase.WarmupSeconds = 1.0f;
		Phase.MeasureSeconds = 2.5f;
		Phase.ScreenshotAt = 0.05f;
		Phase.Setup = [=, this]()
		{
			State->AimedStep = -1;
			State->bThrown = State->bHung = State->bFlew = false;
			State->ImpactsBefore = Mind()->GetStats().Impacts;
			State->FlungBefore = Mind()->GetStats().FlungDrawn;
			const colony::Entity What = bPerson ? State->Person : State->Steel;
			if (What != colony::kNoEntity)
			{
				Mind()->GrabForTest(What);
			}
		};
		Phase.OnFrame = [=, this]()
		{
			const USimSubsystem* B = Bridge();
			const colony::Entity What = bPerson ? State->Person : State->Steel;
			const colony::ThingView* Me = B->GetCurrentSnapshot().find(State->Me);
			const colony::MindGripView* Grip = MindSmokeGrip(*B, State->Me);
			if (const colony::ThingView* View = State->bThrown && bPerson ? B->GetCurrentSnapshot().find(What) : nullptr)
			{
				State->bFlew = State->bFlew || View->thrown;
			}
			if (!Me || !Grip || State->bThrown || B->GetSteps() == State->AimedStep)
			{
				return;
			}
			State->AimedStep = B->GetSteps();
			// Held high to one side, then into the ground (the steel) or into the heap (the person).
			const FVector Hold(Me->x + 5.0, Me->y + 4.0, Me->z + 3.2);
			const FVector At = bPerson ? State->Heap : FVector(Me->x + 7.0, Me->y - 3.0, Me->z);
			Mind()->AimForTest(Hold, At);
			if (bPerson && State->bHung && !State->bDragged)
			{
				// A moment of dragging in the middle of the hold.
				const float Left = Grip->holdLeft / FMath::Max(0.01f, Grip->holdMost);
				const bool bOn = Left > 0.6f;
				if (bOn && !State->bDragging)
				{
					State->DragFrom = FVector(Grip->x, Grip->y, Grip->z);
				}
				if (bOn)
				{
					State->DragWent = FMath::Max(State->DragWent, static_cast<float>(FVector::Dist(State->DragFrom, FVector(Grip->x, Grip->y, Grip->z))));
				}
				if (bOn || State->bDragging)
				{
					Mind()->DragForTest(bOn, FVector(0.0, -0.8, 0.4));
				}
				State->bDragged = State->bDragging && !bOn;
				State->bDragging = bOn;
			}
			State->bHung = State->bHung || Grip->phase == static_cast<uint8>(colony::GripPhase::Hold);
			if (State->bHung && Grip->holdLeft < Grip->holdMost * 0.45f)
			{
				Mind()->ThrowForTest();
				State->bThrown = true;
			}
		};
		// The picture is of the thing hanging there.
		Phase.Ready = [=]() { return State->bHung || (bPerson && State->Person == colony::kNoEntity); };
		Phase.Verify = [=, this]()
		{
			if (bPerson && State->Person == colony::kNoEntity)
			{
				return;  // nobody else on this map
			}
			const FAbilityStats& Stats = Mind()->GetStats();
			PhaseNumbers.Add(TEXT("gripFrames"), Stats.GripFrames);
			PhaseNumbers.Add(TEXT("fieldFrames"), Stats.FieldFrames);
			PhaseNumbers.Add(TEXT("dragged"), State->DragWent);
			PhaseNumbers.Add(TEXT("impacts"), Stats.Impacts - State->ImpactsBefore);
			if (!State->bHung)
			{
				Fail(FString::Printf(TEXT("%s: it was never lifted"), bPerson ? TEXT("mind_person") : TEXT("mind_slam")));
			}
			else if (!State->bThrown)
			{
				Fail(FString::Printf(TEXT("%s: it was never thrown"), bPerson ? TEXT("mind_person") : TEXT("mind_slam")));
			}
			else if (Stats.FieldFrames * 10 < Stats.GripFrames * 9)
			{
				Fail(FString::Printf(TEXT("mind: the bent air was drawn in %d of the %d frames something was held"), Stats.FieldFrames, Stats.GripFrames));
			}
			else if (bPerson && State->DragWent < 0.5f)
			{
				Fail(FString::Printf(TEXT("mind_person: dragged through the air it went %.2f m, wanted 0.5 m or more"), State->DragWent));
			}
			else if (bPerson && !State->bFlew)
			{
				Fail(TEXT("mind_person: the person did not fly"));
			}
			else if (!bPerson && (Stats.Impacts == State->ImpactsBefore || Stats.FlungDrawn == State->FlungBefore))
			{
				Fail(FString::Printf(TEXT("mind_slam: %d blows, drawn in the air in %d frames"), Stats.Impacts - State->ImpactsBefore, Stats.FlungDrawn - State->FlungBefore));
			}
		};
		Phases.Add(MoveTemp(Phase));
	};
	AddThrow(TEXT("mind_slam"), false);
	AddThrow(TEXT("mind_person"), true);

	// Focus (talents.md): a rifle in hand and aimed, the world goes at a fifth till the charge is gone, then on as before.
	FPhase Focus;
	Focus.Name = TEXT("mind_focus");
	Focus.WarmupSeconds = 1.0f;
	Focus.MeasureSeconds = 3.0f;
	Focus.ScreenshotAt = 0.4f;
	Focus.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		const colony::ThingView* Me = B->GetCurrentSnapshot().find(State->Me);
		if (!Me)
		{
			Fail(TEXT("mind_focus: the protagonist is gone"));
			return;
		}
		colony::AbilityCommand Tick;
		Tick.action = colony::AbilityAction::Grant;
		Tick.pawn = State->Me;
		Tick.key = "talent:FocusedAim";
		B->Submit(Tick);
		B->Submit(colony::SpawnThingCommand{"Gun_AssaultRifle", colony::CellPos{FMath::FloorToInt32(Me->x) - 1, FMath::FloorToInt32(Me->y), Me->level}, 1});
		B->StepOnce();
		const colony::DefId Rifle = B->GetSim()->defs().idOf("Things", "Gun_AssaultRifle");
		for (const colony::ThingView& View : B->GetCurrentSnapshot().things)
		{
			if (View.def == Rifle)
			{
				B->Submit(colony::EquipCommand{State->Me, View.id});
				break;
			}
		}
		GetWorld()->GetSubsystem<UProtagonistSubsystem>()->GetBody()->SetScriptedAim(true);
	};
	Focus.OnFrame = [=, this]()
	{
		const UProtagonistSubsystem* P = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
		UFocusTimeSubsystem* Slow = GetWorld()->GetSubsystem<UFocusTimeSubsystem>();
		if (!Slow || !P->GetBody())
		{
			return;
		}
		if (!State->bFocusAsked && P->GetBody()->IsAimHeld() && P->GetBody()->GetAimBlend() > 0.95f)
		{
			State->bFocusAsked = Slow->Toggle();
			State->FocusAt = FPlatformTime::Seconds();
		}
		if (Slow->IsOn())
		{
			State->SlowestPace = FMath::Min(State->SlowestPace, UGameplayStatics::GetGlobalTimeDilation(GetWorld()));
			State->FocusFor = FPlatformTime::Seconds() - State->FocusAt;
		}
	};
	// The charge has run out by itself, however long the frames were.
	Focus.Ready = [=, this]() { return GetWorld()->GetSubsystem<UFocusTimeSubsystem>()->GetStats().Started > 0; };
	Focus.Verify = [=, this]()
	{
		const UFocusTimeSubsystem* Slow = GetWorld()->GetSubsystem<UFocusTimeSubsystem>();
		const FFocusTimeStats& Stats = Slow->GetStats();
		PhaseNumbers.Add(TEXT("focusSeconds"), State->FocusFor);
		PhaseNumbers.Add(TEXT("slowestPace"), State->SlowestPace);
		if (!State->bFocusAsked || Stats.Started != 1 || Stats.Ended != 1 || Slow->IsOn())
		{
			Fail(FString::Printf(TEXT("mind_focus: asked %d, started %d times, ended %d times"), State->bFocusAsked ? 1 : 0, Stats.Started, Stats.Ended));
		}
		else if (!FMath::IsNearlyEqual(State->SlowestPace, 0.2f, 0.01f) || !FMath::IsNearlyEqual(UGameplayStatics::GetGlobalTimeDilation(GetWorld()), 1.0f, 0.01f))
		{
			Fail(FString::Printf(TEXT("mind_focus: the world went at %.2f of its pace, wanted 0.20, and goes at %.2f now"), State->SlowestPace, UGameplayStatics::GetGlobalTimeDilation(GetWorld())));
		}
		GetWorld()->GetSubsystem<UProtagonistSubsystem>()->GetBody()->ClearScriptedAim();
	};
	Phases.Add(MoveTemp(Focus));
}
