// Smoke test `executions` (docs/design/executions.md; sneed 2026-12-24): the main character on a flat map puts downed raiders
// to death, one weapon kind after the other, quick and long. Seen: both bodies in
// their captured motion, the weapon's path, the moments (blood, sparks), the head held up and tossed, the player's camera.
// Each phase waits for what the sim says has happened, never for a number of frames.
#include "SmokeTest.h"

#include "HAL/IConsoleManager.h"

#include "ExecutionSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Executions.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Random.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <string>
#include <vector>

namespace
{
	const FVector ExecSmokeOrigin(-2150000.0, 0.0, 0.0);
	constexpr colony::FactionId kExecSmokeFoes = 77;

	struct FExecSmokeState
	{
		colony::Entity Me = colony::kNoEntity;
		colony::Entity Foe = colony::kNoEntity;
		int32 Turn = 0;  // each victim lies on another side of the player
		int32 Beats = 0;
		int32 Held = 0;
		int32 Tossed = 0;
		int32 Camera = 0;
		int32 Weapon = 0;
		bool bOffered = false;
		bool bSent = false;
		bool bMotion = false;
		bool bLong = false;
		bool bDone = false;
		bool bDead = false;
	};

	struct FExecSmokeMove
	{
		const TCHAR* Phase;
		const char* Weapon;  // empty: bare hands
		bool bLong;
		bool bHead;    // the head comes off and is held up
	};

	const FExecSmokeMove ExecSmokeMoves[] = {
		{TEXT("exec_knife_quick"), "Melee_Knife", false, false},
		{TEXT("exec_knife_long"), "Melee_Knife", true, true},
		{TEXT("exec_longsword_quick"), "Melee_Longsword", false, false},
		{TEXT("exec_longsword_long"), "Melee_Longsword", true, false},
		{TEXT("exec_hammer_long"), "Melee_Zeushammer", true, false},
		{TEXT("exec_mace_quick"), "Melee_Mace", false, false},
		{TEXT("exec_spear_long"), "Melee_Spear", true, false},
		{TEXT("exec_axe_long"), "Melee_Axe", true, false},
		{TEXT("exec_fists_quick"), "", false, false},
		{TEXT("exec_pistol_long"), "Gun_Revolver", true, false},
	};

	/** A grown raider lying downed beside the player, hurt but alive. */
	colony::Entity ExecSmokeFoe(colony::Sim& Sim, const colony::CellPos& Cell)
	{
		const colony::Entity Pawn = Sim.things().spawn(std::string("Human"), Cell);
		if (Pawn == colony::kNoEntity)
		{
			return Pawn;
		}
		colony::Colonist Who;
		Who.age = 30;
		Sim.things().registry().emplace_or_replace<colony::Colonist>(Pawn, Who);
		std::string Why;
		Sim.fighters().setFaction(Pawn, kExecSmokeFoes, Why);
		colony::Rng Dice(5);
		const std::vector<std::string> Labels = Sim.health().partLabels(Sim.things().registry().get<colony::Thing>(Pawn).def);
		for (const char* Part : {"torso", "left leg", "right leg", "left arm"})
		{
			const auto It = std::find(Labels.begin(), Labels.end(), std::string(Part));
			if (It != Labels.end())
			{
				Sim.health().applyDamage(Pawn, Sim.health().damageTypeId("Blunt"), std::string(Part) == "left leg" ? 60.0f : 20.0f,
										 static_cast<int>(It - Labels.begin()), Dice);
			}
		}
		return Pawn;
	}
}

void USmokeTestSubsystem::BuildExecutionsPhases()
{
	MaxPhaseStep = 0.1f;
	const TSharedRef<FExecSmokeState> State = MakeShared<FExecSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Exec = [this]() { return GetWorld()->GetSubsystem<UExecutionSubsystem>(); };

	FPhase Setup;
	Setup.Name = TEXT("exec_setup");
	Setup.WarmupSeconds = 4.0f;
	Setup.MeasureSeconds = 1.0f;
	Setup.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		UProtagonistSubsystem* P = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
		if (!B || !P || !Exec())
		{
			Fail(TEXT("USimSubsystem, UProtagonistSubsystem or UExecutionSubsystem did not start"));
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
		B->SetWorldOrigin(ExecSmokeOrigin);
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
		}
	};
	Phases.Add(MoveTemp(Setup));

	for (const FExecSmokeMove& Move : ExecSmokeMoves)
	{
		const std::string Weapon = Move.Weapon;
		const bool bLong = Move.bLong;
		const bool bHead = Move.bHead;
		const FString PhaseName = Move.Phase;
		FPhase Phase;
		Phase.Name = PhaseName;
		Phase.WarmupSeconds = 1.0f;
		Phase.MeasureSeconds = 1.5f;
		Phase.ScreenshotAt = 0.05f;
		// The weapon is put in the hand and the last victim's body taken away between two frames; the move itself is guarded.
		Phase.Setup = [=, this]()
		{
			USimSubsystem* B = Bridge();
			colony::Sim* Sim = B && B->GetSim() ? const_cast<colony::Sim*>(B->GetSim()) : nullptr;
			const colony::ThingView* Me = B ? B->GetCurrentSnapshot().find(State->Me) : nullptr;
			if (!Sim || !Me || !Exec())
			{
				Fail(FString::Printf(TEXT("%s: no player to do it"), *PhaseName));
				State->bDone = true;
				return;
			}
			const int32 Turn = State->Turn + 1;
			const colony::Entity Player = State->Me;
			*State = FExecSmokeState();
			State->Me = Player;
			State->Turn = Turn;
			State->bLong = bLong;
			const colony::CellPos Here{FMath::FloorToInt32(Me->x), FMath::FloorToInt32(Me->y), Me->level};
			std::string Why;
			if (Weapon.empty())
			{
				const colony::Gear* Held = Sim->things().registry().try_get<colony::Gear>(Player);
				const colony::Entity Old = Held ? Held->weapon : colony::kNoEntity;
				if (Old != colony::kNoEntity)
				{
					Sim->combat().unequip(Player, Old);
				}
			}
			else if (!Sim->combat().equip(Player, Sim->things().make(Sim->defs().idOf("Things", Weapon)), &Why))
			{
				Fail(FString::Printf(TEXT("%s: could not take the weapon: %s"), *PhaseName, UTF8_TO_TCHAR(Why.c_str())));
			}
			static const int32 AsideX[] = {1, 0, -1, 0};
			static const int32 AsideY[] = {0, 1, 0, -1};
			State->Foe = ExecSmokeFoe(*Sim, colony::CellPos{Here.x + AsideX[Turn % 4], Here.y + AsideY[Turn % 4], Here.level});
			State->Beats = Exec()->GetBeats();
			State->Held = Exec()->GetHeadsHeld();
			State->Tossed = Exec()->GetHeadsTossed();
			State->Camera = Exec()->GetCameraFrames();
			State->Weapon = Exec()->GetWeaponFrames();
		};
		Phase.OnFrame = [=, this]()
		{
			USimSubsystem* B = Bridge();
			const colony::ThingView* Me = B ? B->GetCurrentSnapshot().find(State->Me) : nullptr;
			if (!Me || State->bDone || State->Foe == colony::kNoEntity)
			{
				return;
			}
			if (!State->bSent && Me->executable == State->Foe)
			{
				State->bOffered = State->bSent = true;
				colony::ExecuteCommand Order;
				Order.pawn = State->Me;
				Order.target = State->Foe;
				Order.mode = bLong ? colony::ExecuteMode::Long : colony::ExecuteMode::Quick;
				B->Submit(Order);
				return;
			}
			const colony::ThingView* Foe = B->GetCurrentSnapshot().find(State->Foe);
			State->bDead = State->bDead || (Foe && Foe->dead);
			State->bMotion = State->bMotion || (UExecutionSubsystem::IsPlaying(*Me) && Foe && UExecutionSubsystem::IsPlaying(*Foe));
			State->bDone = State->bMotion && Me->executing == colony::kNoEntity;
		};
		Phase.Ready = [=]() { return State->bDone; };
		Phase.Verify = [=, this]()
		{
			if (!Exec())
			{
				return;
			}
			PhaseNumbers.Add(TEXT("beats"), Exec()->GetBeats() - State->Beats);
			PhaseNumbers.Add(TEXT("cameraFrames"), Exec()->GetCameraFrames() - State->Camera);
			PhaseNumbers.Add(TEXT("blockedFrames"), Exec()->GetBlockedFrames());
			PhaseNumbers.Add(TEXT("weaponFrames"), Exec()->GetWeaponFrames() - State->Weapon);
			if (!State->bOffered)
			{
				Fail(FString::Printf(TEXT("%s: the downed raider was never offered"), *PhaseName));
			}
			else if (!State->bMotion)
			{
				Fail(FString::Printf(TEXT("%s: the pair of motions never played"), *PhaseName));
			}
			else if (!State->bDone || !State->bDead)
			{
				Fail(FString::Printf(TEXT("%s: ended %d, dead %d"), *PhaseName, State->bDone ? 1 : 0, State->bDead ? 1 : 0));
			}
			else if (Exec()->GetBeats() == State->Beats)
			{
				Fail(FString::Printf(TEXT("%s: no moment of it was drawn"), *PhaseName));
			}
			else if (Exec()->GetCameraFrames() == State->Camera)
			{
				Fail(FString::Printf(TEXT("%s: the camera never looked"), *PhaseName));
			}
			else if (!Weapon.empty() && Exec()->GetWeaponFrames() == State->Weapon)
			{
				Fail(FString::Printf(TEXT("%s: the weapon never followed its path"), *PhaseName));
			}
			else if (bHead && (Exec()->GetHeadsHeld() == State->Held || Exec()->GetHeadsTossed() == State->Tossed))
			{
				Fail(FString::Printf(TEXT("%s: the head was held %d and tossed %d times"), *PhaseName, Exec()->GetHeadsHeld() - State->Held,
									 Exec()->GetHeadsTossed() - State->Tossed));
			}
		};
		Phases.Add(MoveTemp(Phase));
	}
}
