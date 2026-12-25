// Smoke test `profile` (docs/design/character-profile.md; sneed 2026-12-22): the main character steered on a flat map with
// things in the bag; the full-screen profile opens, pauses the game and takes the mouse; every page is drawn and
// photographed; a vest goes on and a talent is bought while paused; closing gives the speed and the mouse back. Nothing here
// depends on the frame rate: each check waits for what it needs to have happened once.
#include "SmokeTest.h"

#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

#include "CharacterProfileSubsystem.h"
#include "DarkSightSubsystem.h"
#include "ColonyHudSubsystem.h"
#include "KeyBindings.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"
#include "TalentMovesSubsystem.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Repair.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Talents.h"
#include "ColonySim/Things.h"

#include <string>

namespace
{
	const FVector CpSmokeOrigin(-1950000.0, 0.0, 0.0);

	struct FCpSmokeState
	{
		colony::Entity Me = colony::kNoEntity;
		colony::Entity Vest = colony::kNoEntity;
		colony::Entity Revolver = colony::kNoEntity;
		int64 SecondsAtOpen = 0;
		bool bCursor = false;
		bool bKeysHeld = false;
		bool bMovePending = false;
	};
}

void USmokeTestSubsystem::BuildProfilePhases()
{
	MaxPhaseStep = 0.1f;  // a frozen frame must not use up a short phase
	const TSharedRef<FCpSmokeState> State = MakeShared<FCpSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Profile = [this]() { return GetWorld()->GetSubsystem<UCharacterProfileSubsystem>(); };

	FPhase Setup;
	Setup.Name = TEXT("profile_setup");
	Setup.WarmupSeconds = 4.0f;
	Setup.MeasureSeconds = 0.5f;
	Setup.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		UProtagonistSubsystem* P = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
		if (!B || !P || !Profile())
		{
			Fail(TEXT("USimSubsystem, UProtagonistSubsystem or UCharacterProfileSubsystem did not start"));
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
		B->SetWorldOrigin(CpSmokeOrigin);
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
		const colony::CellPos Here{FMath::FloorToInt32(Me->x), FMath::FloorToInt32(Me->y), Me->level};
		for (const char* Def : {"Steel", "MedicineIndustrial", "MealSimple", "Apparel_FlakVest", "Apparel_SimpleHelmet", "Gun_Revolver", "WoodLog", "WeaponPart_LongBarrel"})
		{
			B->Submit(colony::SpawnThingCommand{Def, Here, std::string(Def) == "Steel" ? 25 : 1});
		}
		B->Submit(colony::AddTalentXpCommand{State->Me, 1000});  // ten levels
		B->StepOnce();
		// Learned nothing yet (sneed 2026-12-15): every skill at 0.
		if (const colony::Colonist* Colonist = B->GetSim()->colonistOf(State->Me))
		{
			for (const colony::SkillRecord& Skill : Colonist->skills)
			{
				if (Skill.level != 0)
				{
					Fail(FString::Printf(TEXT("profile_setup: the main character starts with %s %d, not 0"), UTF8_TO_TCHAR(Skill.def.c_str()), Skill.level));
				}
			}
		}
	};
	Phases.Add(MoveTemp(Setup));

	// Each page in turn. The first one opens the profile as the bar's Character tab does.
	for (int32 Index = 0; Index < static_cast<int32>(ECharacterPage::Count); ++Index)
	{
		const ECharacterPage Page = static_cast<ECharacterPage>(Index);
		const FString Name = FString(UCharacterProfileSubsystem::PageName(Page)).ToLower();
		FPhase Phase;
		Phase.Name = FString::Printf(TEXT("profile_%s"), *Name);
		Phase.WarmupSeconds = Index == 0 ? 14.0f : 2.0f;  // (the picture's body builds and settles)
		Phase.MeasureSeconds = 1.0f;
		Phase.ScreenshotAt = 0.5f;
		Phase.Setup = [=, this]()
		{
			USimSubsystem* B = Bridge();
			UCharacterProfileSubsystem* Screen = Profile();
			const colony::ThingView* Me = B ? B->GetCurrentSnapshot().find(State->Me) : nullptr;
			if (!Me || !Screen)
			{
				Fail(FString::Printf(TEXT("profile_%s: no protagonist or profile"), *Name));
				return;
			}
			if (Index == 0)
			{
				TArray<colony::Entity> Lying;
				for (const colony::ThingView& Thing : B->GetCurrentSnapshot().things)
				{
					if (Thing.category == colony::ThingCategory::Item && Thing.level == Me->level &&
						FMath::Square(Thing.x - Me->x) + FMath::Square(Thing.y - Me->y) < 4.0f)
					{
						const std::string& Def = B->GetSim()->defs().get(Thing.def).defName();
						if (Def == "Apparel_FlakVest")
						{
							State->Vest = Thing.id;
						}
						if (Def == "Gun_Revolver")
						{
							State->Revolver = Thing.id;
						}
						if (Def != "WoodLog" && Def != "WeaponPart_LongBarrel")
						{
							Lying.Add(Thing.id);  // (the wood stays, for Within reach, and the barrel for the bench)
						}
					}
				}
				for (const colony::Entity Item : Lying)
				{
					Screen->SendInventory("Take", Item);
				}
				GetWorld()->GetSubsystem<UColonyHudSubsystem>()->OpenTab(EHudTab::Character);
				State->SecondsAtOpen = B->GetSim()->time().seconds;
				Screen->SendInventory("Wear", State->Vest);
			}
			else if (Page == ECharacterPage::Talents)
			{
				for (const TCHAR* Talent : {TEXT("SteadyAim"), TEXT("SteadyAim"), TEXT("SteadyAim"), TEXT("Overclock"), TEXT("DarkVision")})
				{
					Screen->BuyTalent(Talent);
				}
			}
			else if (Page == ECharacterPage::Persona)
			{
				colony::QuestCommand Found;
				Found.action = "givePersona";
				Found.kind = "ShipPersona";
				B->Submit(Found);
				B->StepOnce();
				Screen->AskPersona(TEXT("what"));
			}
			Screen->OpenPage(Page);
			if (Page == ECharacterPage::Workshop)
			{
				// Out of the bag and onto the ground, with a longer barrel ordered for it (a scope fits rifles only), all while paused.
				Screen->ShowInWorkshop(State->Revolver);
				Screen->OrderFit(State->Revolver, TEXT("WeaponPart_LongBarrel"), true, true);
			}
		};
		Phase.OnFrame = [=, this]()
		{
			const APlayerController* PC = GetWorld()->GetFirstPlayerController();
			State->bCursor |= PC && PC->bShowMouseCursor;
			State->bKeysHeld |= Rim3DKeys::AreGameKeysBlocked();
		};
		Phase.Verify = [=, this]()
		{
			const UCharacterProfileSubsystem* Screen = Profile();
			USimSubsystem* B = Bridge();
			if (!Screen || !B || !B->GetSim())
			{
				return;
			}
			const FCharacterProfileStats& Seen = Screen->GetStats();
			PhaseNumbers.Add(TEXT("pageFrames"), Seen.PageFrames[Index]);
			if (!Screen->IsOpen() || Screen->GetPage() != Page || Seen.PageFrames[Index] == 0)
			{
				Fail(FString::Printf(TEXT("profile_%s: the page is not open or was never drawn"), *Name));
			}
			if (GetWorld()->GetSubsystem<UColonyHudSubsystem>()->GetOpenTab() != EHudTab::Character)
			{
				Fail(FString::Printf(TEXT("profile_%s: the bar's Character tab does not show as open"), *Name));
			}
			if (B->GetSpeed() != 0)
			{
				Fail(FString::Printf(TEXT("profile_%s: the game is not paused (speed %d)"), *Name, B->GetSpeed()));
			}
			if (Page == ECharacterPage::Gear)
			{
				PhaseNumbers.Add(TEXT("wornRows"), Seen.WornRows);
				PhaseNumbers.Add(TEXT("bagCells"), Seen.BagCells);
				PhaseNumbers.Add(TEXT("portraitFrames"), Seen.PortraitFrames);
				bool bVestOn = false;
				const colony::Snapshot& Snap = B->GetCurrentSnapshot();
				const colony::ThingView* Me = Snap.find(State->Me);
				for (uint32 Piece = 0; Me && Piece < Me->apparelCount; ++Piece)
				{
					bVestOn |= Snap.apparel[Me->firstApparel + Piece].item == State->Vest;
				}
				if (!bVestOn || Seen.WornRows == 0)
				{
					Fail(FString::Printf(TEXT("profile_gear: the vest was not put on while paused (on %d, %d worn rows)"), bVestOn ? 1 : 0, Seen.WornRows));
				}
				if (Seen.BagCells < 3)
				{
					Fail(FString::Printf(TEXT("profile_gear: only %d things drawn in the bag"), Seen.BagCells));
				}
				if (!Screen->HasPortrait())
				{
					Fail(TEXT("profile_gear: the picture of the character was never taken"));
				}
			}
			else if (Page == ECharacterPage::Workshop)
			{
				PhaseNumbers.Add(TEXT("workshopRows"), Seen.WorkshopRows);
				PhaseNumbers.Add(TEXT("partCards"), Seen.PartCards);
				if (Seen.WorkshopRows == 0 || Seen.PartCards == 0)
				{
					Fail(FString::Printf(TEXT("profile_workshop: %d pieces of gear and %d upgrade parts drawn"), Seen.WorkshopRows, Seen.PartCards));
				}
				const colony::Things& Things = B->GetSim()->things();
				if (!Things.exists(State->Revolver) || !Things.spawned(State->Revolver) || !Things.registry().all_of<colony::FitOrder>(State->Revolver))
				{
					Fail(TEXT("profile_workshop: the revolver was not put down with a long barrel ordered for it"));
				}
			}
			else if (Page == ECharacterPage::Health && Seen.ZoneCards != 6)
			{
				Fail(FString::Printf(TEXT("profile_health: %d body parts drawn, not 6"), Seen.ZoneCards));
			}
			else if (Page == ECharacterPage::Skills && Seen.SkillCards != 12)
			{
				Fail(FString::Printf(TEXT("profile_skills: %d skills drawn, not 12"), Seen.SkillCards));
			}
			else if (Page == ECharacterPage::Persona)
			{
				PhaseNumbers.Add(TEXT("personaTopics"), Seen.PersonaTopics);
				PhaseNumbers.Add(TEXT("personaLines"), Seen.PersonaLines);
				if (Seen.PersonaTopics < 4 || Seen.PersonaLines != 2)
				{
					Fail(FString::Printf(TEXT("profile_persona: %d things to ask and %d said, not its greeting and one answer"), Seen.PersonaTopics, Seen.PersonaLines));
				}
			}
			else if (Page == ECharacterPage::Talents)
			{
				const int32 Talents = static_cast<int32>(B->GetSim()->talents().talents().size());
				if (Seen.TalentCards != Talents)
				{
					Fail(FString::Printf(TEXT("profile_talents: %d talents drawn of %d"), Seen.TalentCards, Talents));
				}
				if (B->GetSim()->talents().rank(State->Me, "SteadyAim") != 3 || B->GetSim()->talents().rank(State->Me, "Overclock") != 1)
				{
					Fail(FString::Printf(TEXT("profile_talents: learned Steady Aim %d (3 bought) and Overclock %d (1 bought)"),
						B->GetSim()->talents().rank(State->Me, "SteadyAim"), B->GetSim()->talents().rank(State->Me, "Overclock")));
				}
			}
		};
		if (Page == ECharacterPage::Gear)
		{
			Phase.Ready = [=]() { return Profile()->HasPortrait(); };
		}
		Phases.Add(MoveTemp(Phase));
	}

	// Closed: the game runs on, and the mouse and keys go back to walking.
	FPhase Close;
	Close.Name = TEXT("profile_close");
	Close.WarmupSeconds = 0.0f;
	Close.MeasureSeconds = 3.0f;
	Close.Setup = [=, this]()
	{
		// Only the few single steps that applied the clicks may have passed while it was open.
		const int64 Passed = Bridge()->GetSim()->time().seconds - State->SecondsAtOpen;
		PhaseNumbers.Add(TEXT("secondsWhileOpen"), static_cast<double>(Passed));
		if (Passed > 15)
		{
			Fail(FString::Printf(TEXT("profile_close: %lld game seconds passed while the profile was open"), Passed));
		}
		if (!State->bCursor || !State->bKeysHeld)
		{
			Fail(FString::Printf(TEXT("profile_close: the profile did not take the mouse (cursor %d, keys held %d)"), State->bCursor ? 1 : 0, State->bKeysHeld ? 1 : 0));
		}
		GetWorld()->GetSubsystem<UColonyHudSubsystem>()->CloseTabs();
		State->bMovePending = true;
	};
	Close.OnFrame = [=, this]()
	{
		// Back on foot: the move learned on the page is used, once.
		UTalentMovesSubsystem* Moves = GetWorld()->GetSubsystem<UTalentMovesSubsystem>();
		if (State->bMovePending && Moves && !Rim3DKeys::AreGameKeysBlocked() && Moves->UseMove(0))
		{
			State->bMovePending = false;
			if (UDarkSightSubsystem* Sight = GetWorld()->GetSubsystem<UDarkSightSubsystem>(); Sight && !Sight->IsNightVisionOn())
			{
				Sight->ToggleNightVision();  // the dark vision bought on the page: it must still be on, and faded in, at the end
			}
		}
	};
	Close.Verify = [=, this]()
	{
		const APlayerController* PC = GetWorld()->GetFirstPlayerController();
		if (Profile()->IsOpen() || (PC && PC->bShowMouseCursor) || Rim3DKeys::AreGameKeysBlocked())
		{
			Fail(TEXT("profile_close: the mouse or the walking keys were not given back"));
		}
		const UTalentMovesSubsystem* Moves = GetWorld()->GetSubsystem<UTalentMovesSubsystem>();
		if (!Moves || Moves->GetStats().MovesSeen != 1 || Moves->GetStats().BarFrames == 0)
		{
			Fail(FString::Printf(TEXT("profile_close: Overclock went off %d times (1 wanted), the move bar was drawn in %d frames"),
				Moves ? Moves->GetStats().MovesSeen : 0, Moves ? Moves->GetStats().BarFrames : 0));
		}
		UDarkSightSubsystem* Sight = GetWorld()->GetSubsystem<UDarkSightSubsystem>();
		if (!Sight || !Sight->IsNightVisionOn() || Sight->GetNightVisionStrength() <= 0.0f)
		{
			Fail(FString::Printf(TEXT("profile_close: night vision is %s, faded in %.2f"), Sight && Sight->IsNightVisionOn() ? TEXT("on") : TEXT("off"), Sight ? Sight->GetNightVisionStrength() : 0.0f));
		}
		else
		{
			Sight->ToggleNightVision();
		}
		if (Bridge()->GetSpeed() != 1)
		{
			Fail(FString::Printf(TEXT("profile_close: the speed it had did not come back (%d)"), Bridge()->GetSpeed()));
		}
	};
	Phases.Add(MoveTemp(Close));
}
