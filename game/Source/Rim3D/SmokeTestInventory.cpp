// Smoke test `inventory` (sneed 2026-11-30: "when I press I ... it should have boxes (10x10) with icons of each thing and my
// character's clothes fitout. I can move my mouse over it to manage it instead of making my character camera move"): the
// protagonist under direct control with things lying round it; they go into the bag, the window opens and must take the
// mouse (cursor shown, the walking keys blocked), make a picture of each thing, put a flak vest on from the bag and stow it
// again, then give the mouse back when it closes. Pictures of the open window.
#include "SmokeTest.h"

#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

#include "InventoryPanelSubsystem.h"
#include "KeyBindings.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

#include <algorithm>

namespace
{
	const FVector InvSmokeOrigin(-1850000.0, 0.0, 0.0);

	struct FInvSmokeState
	{
		colony::Entity Me = colony::kNoEntity;
		colony::Entity Vest = colony::kNoEntity;
		bool bCursorWhileOpen = false;
		bool bKeysBlockedWhileOpen = false;
		bool bWorn = false;
		bool bStowed = false;
		int32 BagAtOpen = 0;
	};
}

void USmokeTestSubsystem::BuildInventoryPhases()
{
	const TSharedRef<FInvSmokeState> State = MakeShared<FInvSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Prot = [this]() { return GetWorld()->GetSubsystem<UProtagonistSubsystem>(); };
	const auto Panel = [this]() { return GetWorld()->GetSubsystem<UInventoryPanelSubsystem>(); };
	const auto Wears = [=](colony::Entity Item) -> bool
	{
		const colony::Snapshot& Snap = Bridge()->GetCurrentSnapshot();
		const colony::ThingView* Me = Snap.find(State->Me);
		for (uint32 i = 0; Me && i < Me->apparelCount; ++i)
		{
			if (Snap.apparel[Me->firstApparel + i].item == Item)
			{
				return true;
			}
		}
		return false;
	};
	const auto InBag = [=](colony::Entity Item) -> bool
	{
		const colony::Snapshot& Snap = Bridge()->GetCurrentSnapshot();
		const colony::ThingView* Me = Snap.find(State->Me);
		for (uint32 i = 0; Me && i < Me->inventoryCount; ++i)
		{
			if (Snap.inventory[Me->firstInventory + i].item == Item)
			{
				return true;
			}
		}
		return false;
	};

	// 1. A flat map at noon, the protagonist steered in third person, a few things lying at its feet.
	FPhase Setup;
	Setup.Name = TEXT("inventory_setup");
	Setup.WarmupSeconds = 4.0f;
	Setup.MeasureSeconds = 0.5f;
	Setup.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		UProtagonistSubsystem* P = Prot();
		if (!B || !P || !Panel())
		{
			Fail(TEXT("USimSubsystem, UProtagonistSubsystem or UInventoryPanelSubsystem did not start"));
			return;
		}
		if (IConsoleVariable* Hour = IConsoleManager::Get().FindConsoleVariable(TEXT("Sky.Hour")))
		{
			Hour->Set(11.0f, ECVF_SetByCode);
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 128;
		Options.bFlatMap = true;
		Options.Scenario = TEXT("Crashlanded");
		B->SetWorldOrigin(InvSmokeOrigin);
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
		P->GetBody()->SetFirstPerson(false);
		const colony::ThingView* Me = B->GetCurrentSnapshot().find(State->Me);
		if (!Me)
		{
			Fail(TEXT("the protagonist is not in the snapshot"));
			return;
		}
		const colony::CellPos Here{FMath::FloorToInt32(Me->x), FMath::FloorToInt32(Me->y), Me->level};
		for (const char* Def : {"Steel", "MedicineIndustrial", "MealSimple", "Apparel_FlakVest", "Apparel_SimpleHelmet", "Gun_Revolver"})
		{
			B->Submit(colony::SpawnThingCommand{Def, Here, std::string(Def) == "Steel" ? 25 : (std::string(Def) == "MealSimple" ? 4 : 1)});
		}
		B->StepOnce();
	};
	Phases.Add(MoveTemp(Setup));

	// 2. Everything lying within reach into the bag, then the window opened: it takes the mouse and photographs each thing.
	FPhase Open;
	Open.Name = TEXT("inventory_open");
	Open.WarmupSeconds = 0.0f;
	Open.MeasureSeconds = 5.0f;
	Open.ScreenshotAt = 4.5f;
	Open.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		UInventoryPanelSubsystem* Inv = Panel();
		const colony::ThingView* Me = B ? B->GetCurrentSnapshot().find(State->Me) : nullptr;
		if (!Me || !Inv)
		{
			Fail(TEXT("inventory_open: no protagonist or window"));
			return;
		}
		for (const colony::ThingView& Thing : B->GetCurrentSnapshot().things)
		{
			if (Thing.category == colony::ThingCategory::Item && Thing.level == Me->level &&
				FMath::Square(Thing.x - Me->x) + FMath::Square(Thing.y - Me->y) < 4.0f)
			{
				if (B->GetSim() && B->GetSim()->defs().get(Thing.def).defName() == "Apparel_FlakVest")
				{
					State->Vest = Thing.id;
				}
				Inv->Take(Thing.id, 0);
			}
		}
		B->StepOnce();
		Inv->SetOpen(true);
	};
	Open.OnFrame = [=, this]()
	{
		const APlayerController* PC = GetWorld()->GetFirstPlayerController();
		if (Panel() && Panel()->IsOpen() && PhaseTime > 0.5f)
		{
			State->bCursorWhileOpen |= PC && PC->bShowMouseCursor && Panel()->HasCursor();
			State->bKeysBlockedWhileOpen |= Rim3DKeys::AreGameKeysBlocked();
		}
	};
	Open.Verify = [=, this]()
	{
		const UInventoryPanelSubsystem* Inv = Panel();
		const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Me);
		State->BagAtOpen = Me ? static_cast<int32>(Me->inventoryCount) : 0;
		PhaseNumbers.Add(TEXT("bag"), State->BagAtOpen);
		PhaseNumbers.Add(TEXT("windowFrames"), Inv ? Inv->GetStats().WindowFrames : 0);
		PhaseNumbers.Add(TEXT("bagCells"), Inv ? Inv->GetStats().BagCells : 0);
		PhaseNumbers.Add(TEXT("iconsMade"), Inv ? Inv->GetStats().IconsMade : 0);
		PhaseNumbers.Add(TEXT("cursorFrames"), Inv ? Inv->GetStats().CursorFrames : 0);
		if (State->BagAtOpen < 5)
		{
			Fail(FString::Printf(TEXT("inventory_open: %d things in the bag (6 lay within reach)"), State->BagAtOpen));
		}
		if (!Inv || Inv->GetStats().WindowFrames < 10 || Inv->GetStats().BagCells < State->BagAtOpen)
		{
			Fail(TEXT("inventory_open: the window was not drawn with the bag's things"));
		}
		if (!State->bCursorWhileOpen || !State->bKeysBlockedWhileOpen)
		{
			Fail(FString::Printf(TEXT("inventory_open: the window did not take the mouse (cursor %d, keys blocked %d)"), State->bCursorWhileOpen ? 1 : 0,
				State->bKeysBlockedWhileOpen ? 1 : 0));
		}
		if (Inv && Inv->GetStats().IconsMade < 3)
		{
			Fail(FString::Printf(TEXT("inventory_open: only %d item pictures made"), Inv->GetStats().IconsMade));
		}
	};
	Phases.Add(MoveTemp(Open));

	// 3. The flak vest put on from the bag, then stowed again, as the window's clicks do.
	FPhase Wear;
	Wear.Name = TEXT("inventory_wear");
	Wear.WarmupSeconds = 0.0f;
	Wear.MeasureSeconds = 3.0f;
	Wear.ScreenshotAt = 1.2f;
	Wear.Setup = [=, this]()
	{
		if (State->Vest == colony::kNoEntity || !Panel() || !Panel()->Wear(State->Vest))
		{
			Fail(TEXT("inventory_wear: no flak vest to put on"));
		}
	};
	Wear.OnFrame = [=, this]()
	{
		if (PhaseTime > 0.8f && PhaseTime < 1.6f)
		{
			State->bWorn |= Wears(State->Vest);
		}
		if (PhaseTime >= 1.6f && !State->bStowed && Panel())
		{
			if (Wears(State->Vest))
			{
				Panel()->Stow(State->Vest);
			}
			State->bStowed = true;
		}
	};
	Wear.Verify = [=, this]()
	{
		PhaseNumbers.Add(TEXT("worn"), State->bWorn ? 1 : 0);
		PhaseNumbers.Add(TEXT("backInBag"), InBag(State->Vest) ? 1 : 0);
		if (!State->bWorn || !InBag(State->Vest) || Wears(State->Vest))
		{
			Fail(FString::Printf(TEXT("inventory_wear: worn %d, back in the bag %d"), State->bWorn ? 1 : 0, InBag(State->Vest) ? 1 : 0));
		}
	};
	Phases.Add(MoveTemp(Wear));

	// 4. Closed: the mouse goes back to the walking view.
	FPhase Close;
	Close.Name = TEXT("inventory_close");
	Close.WarmupSeconds = 0.0f;
	Close.MeasureSeconds = 1.0f;
	Close.Setup = [=, this]()
	{
		if (Panel())
		{
			Panel()->SetOpen(false);
		}
	};
	Close.Verify = [=, this]()
	{
		const APlayerController* PC = GetWorld()->GetFirstPlayerController();
		if ((PC && PC->bShowMouseCursor) || Rim3DKeys::AreGameKeysBlocked() || (Panel() && Panel()->HasCursor()))
		{
			Fail(TEXT("inventory_close: the mouse or the walking keys were not given back"));
		}
	};
	Phases.Add(MoveTemp(Close));
}
