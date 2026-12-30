// Smoke test `executions` (docs/design/executions.md; sneed 2026-12-24, 12-25): the main character puts downed raiders to death on a flat
// map, once with every kind of weapon and with bare hands: in turn one who is out cold (limp, Unreal's physics) and one awake who crawls
// off. Every frame from the walk up to two seconds after the end is saved at a steady 30 a second
// (executions/rec_sword2_out_0000.png ...), so that sneed can watch it as a film:
// `ffmpeg -framerate 30 -i rec_spear_crawl_%04d.png -pix_fmt yuv420p out.mp4`.
// Each phase waits for what the sim says has happened, never for a number of frames.
#include "SmokeTest.h"

#include "Components/SkeletalMeshComponent.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

#include "ExecutionSubsystem.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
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
	constexpr float ExecSmokeMostJumpCm = 14.0f;  // in 1/30 s, over 4 m a second: no clip here is that quick at the hips
	constexpr int64 ExecSmokeAfterSteps = 60;  // the film goes on this long after the blow has swung out

	struct FExecSmokeKind
	{
		const TCHAR* Name;
		const char* Weapon;   // empty: bare hands
		bool bCrawls;
		bool bHead;           // the head comes off
		bool bHolds;          // ...into the other hand, and is tossed
		float MostMissCm;     // of the weapon from its place on the drawn body
	};
	const FExecSmokeKind ExecSmokeKinds[] = {
		{TEXT("sword2_out"), "Melee_Longsword", false, true, false, 20.0f},
		{TEXT("axe2_crawl"), "Melee_BreachAxe", true, true, false, 20.0f},
		{TEXT("hammer2_out"), "Melee_Zeushammer", false, false, false, 25.0f},
		{TEXT("blade1_crawl"), "Melee_Gladius", true, true, true, 20.0f},
		{TEXT("axe1_out"), "Melee_Axe", false, true, false, 20.0f},
		{TEXT("club1_crawl"), "Melee_Mace", true, false, false, 25.0f},
		{TEXT("fists_out"), "", false, false, false, 25.0f},
		{TEXT("spear_crawl"), "Melee_Spear", true, false, false, 20.0f},
		{TEXT("spear_out"), "Melee_Spear", false, false, false, 20.0f},
	};

	struct FExecSmokeState
	{
		colony::Entity Me = colony::kNoEntity;
		colony::Entity Foe = colony::kNoEntity;
		int32 Blows = 0;
		int32 Beats = 0;
		int32 Jolts = 0;
		int32 HeadsHeld = 0;
		int32 HeadsTossed = 0;
		int32 Camera = 0;
		int32 Recorded = 0;
		int64 LastBlow = 0;
		int64 EndedAt = -1;
		bool bLies = false;     // out cold and limp, or crawling, as it should be
		bool bSent = false;
		bool bStruck = false;   // the recorded blow plays on the killer
		bool bCrawled = false;  // it was still crawling while the killer came
		bool bDead = false;
		bool bPerformed = false;  // awake, playing its own part, not limp
		bool bLimpAlive = false;  // ...or gone limp in the middle of it
		bool bHeadOff = false;
		float JumpCm = 0.0f;      // the most either body's hips went in one frame while the scene played
		FVector Hips[2] = {FVector::ZeroVector, FVector::ZeroVector};
		bool bHips = false;
		bool bLimp = false;     // and Unreal's physics has the body
		bool bLostStep = false;
	};

	int32 ExecSmokePart(const colony::Sim& Sim, colony::Entity Pawn, const char* Name)
	{
		const std::vector<std::string> Labels = Sim.health().partLabels(Sim.things().registry().get<colony::Thing>(Pawn).def);
		const auto It = std::find(Labels.begin(), Labels.end(), std::string(Name));
		return It != Labels.end() ? static_cast<int32>(It - Labels.begin()) : 0;
	}

	colony::Entity ExecSmokeFoe(colony::Sim& Sim, const colony::CellPos& Cell)
	{
		const colony::Entity Pawn = Sim.things().spawn(std::string("Human"), Cell);
		if (Pawn != colony::kNoEntity)
		{
			colony::Colonist Who;
			Who.age = 30;
			Sim.things().registry().emplace_or_replace<colony::Colonist>(Pawn, Who);
			std::string Why;
			Sim.fighters().setFaction(Pawn, kExecSmokeFoes, Why);
		}
		return Pawn;
	}

	void ExecSmokeSteady(bool bOn)
	{
		FApp::SetUseFixedTimeStep(bOn == true);  // (a bare name in there reads as a declaration to tools/simcheck)
		FApp::SetFixedDeltaTime(1.0 / 30.0);
	}
}

void USmokeTestSubsystem::BuildExecutionsPhases()
{
	MaxPhaseStep = 0.1f;
	const TSharedRef<FExecSmokeState> State = MakeShared<FExecSmokeState>();
	const bool bWasSteady = FApp::UseFixedTimeStep();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Exec = [this]() { return GetWorld()->GetSubsystem<UExecutionSubsystem>(); };
	const auto Actor = [this](colony::Entity Who)
	{
		const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
		return Pawns ? Pawns->FindPawn(Who) : nullptr;
	};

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
		colony::Sim* Sim = const_cast<colony::Sim*>(B->GetSim());
		std::string Why;
		if (State->Me == colony::kNoEntity || !P->EnterDirectMode(State->Me))
		{
			Fail(TEXT("could not take control of the protagonist"));
		}
		else if (!Sim || !Sim->combat().equip(State->Me, Sim->things().make(Sim->defs().idOf("Things", "Melee_Longsword")), &Why))
		{
			Fail(FString::Printf(TEXT("could not take the longsword: %s"), UTF8_TO_TCHAR(Why.c_str())));
		}
	};
	Phases.Add(MoveTemp(Setup));

	for (const FExecSmokeKind& One : ExecSmokeKinds)
	{
		const FExecSmokeKind* Wants = &One;
		const bool bCrawls = One.bCrawls;
		const FString Kind = One.Name;

		// One raider is struck down beside the player, until it is out cold (blows to the head) or can only crawl (to the body).
		FPhase Down;
		Down.Name = TEXT("exec_down_") + Kind;
		Down.WarmupSeconds = 1.0f;
		Down.MeasureSeconds = 0.5f;
		Down.Setup = [=, this]()
		{
			USimSubsystem* B = Bridge();
			colony::Sim* Sim = B ? const_cast<colony::Sim*>(B->GetSim()) : nullptr;
			const colony::ThingView* Me = B ? B->GetCurrentSnapshot().find(State->Me) : nullptr;
			const colony::Entity Player = State->Me;
			*State = FExecSmokeState();
			State->Me = Player;
			if (!Sim || !Me || !Exec())
			{
				Fail(TEXT("no player to do it"));
				return;
			}
			std::string Why;
			const colony::Entity Weapon = Wants->Weapon[0] != 0 ? Sim->things().make(Sim->defs().idOf("Things", Wants->Weapon)) : colony::kNoEntity;
			if (Weapon != colony::kNoEntity)
			{
				if (!Sim->combat().equip(Player, Weapon, &Why))
				{
					Fail(FString::Printf(TEXT("could not take the %s: %s"), UTF8_TO_TCHAR(Wants->Weapon), UTF8_TO_TCHAR(Why.c_str())));
					return;
				}
			}
			else if (Wants->Weapon[0] != 0)
			{
				Fail(FString::Printf(TEXT("there is no %s"), UTF8_TO_TCHAR(Wants->Weapon)));
				return;
			}
			else if (const colony::Gear* Gear = Sim->things().registry().try_get<colony::Gear>(Player); Gear && Gear->weapon != colony::kNoEntity)
			{
				Sim->combat().unequip(Player, Gear->weapon);
			}
			const colony::CellPos Here{FMath::FloorToInt32(Me->x), FMath::FloorToInt32(Me->y), Me->level};
			State->Foe = ExecSmokeFoe(*Sim, colony::CellPos{Here.x + (bCrawls ? 0 : 1), Here.y + (bCrawls ? 1 : 0), Here.level});
			State->Beats = Exec()->GetBeats();
			State->Jolts = Exec()->GetJolts();
			State->HeadsHeld = Exec()->GetHeadsHeld();
			State->HeadsTossed = Exec()->GetHeadsTossed();
			State->Camera = Exec()->GetCameraFrames();
		};
		Down.OnFrame = [=]()
		{
			USimSubsystem* B = Bridge();
			colony::Sim* Sim = B ? const_cast<colony::Sim*>(B->GetSim()) : nullptr;
			const colony::ThingView* Foe = B ? B->GetCurrentSnapshot().find(State->Foe) : nullptr;
			const ASimPawnActor* Body = Actor(State->Foe);
			if (!Sim || !Foe || !Body)
			{
				return;
			}
			State->bLies = Foe->downed && !Foe->dead && (bCrawls ? Foe->crawling && !Body->IsRagdoll() : !Foe->crawling && Body->IsRagdollAsleep());
			if (!Foe->dead && !(Foe->downed && Foe->crawling == bCrawls) && State->Blows < 40 && B->GetSteps() - State->LastBlow >= 6)
			{
				State->LastBlow = B->GetSteps();
				Sim->things().registry().emplace_or_replace<colony::Stunned>(State->Foe, colony::Stunned{12});  // it stays where it is meanwhile
				++State->Blows;
				colony::Rng Dice(static_cast<uint64>(State->Blows));
				Sim->health().applyDamage(State->Foe, Sim->health().damageTypeId("Blunt"), bCrawls ? 12.0f : 2.0f, ExecSmokePart(*Sim, State->Foe, bCrawls ? "torso" : "head"), Dice);
			}
		};
		Down.Ready = [=]() { return State->bLies; };
		Down.Verify = [=, this]()
		{
			PhaseNumbers.Add(TEXT("blows"), State->Blows);
			if (!State->bLies)
			{
				Fail(FString::Printf(TEXT("the raider never lay there %s"), bCrawls ? TEXT("crawling") : TEXT("out cold and limp")));
			}
		};
		Phases.Add(MoveTemp(Down));

		// The order, the walk to the spot, the blow, and what the body does then: all of it saved as pictures.
		FPhase Walk;
		Walk.Name = TEXT("exec_walk_") + Kind;
		Walk.WarmupSeconds = 0.1f;
		Walk.MeasureSeconds = 0.05f;
		const auto Watch = [=, this]()
		{
			USimSubsystem* B = Bridge();
			const colony::ThingView* Me = B ? B->GetCurrentSnapshot().find(State->Me) : nullptr;
			const colony::ThingView* Foe = B ? B->GetCurrentSnapshot().find(State->Foe) : nullptr;
			if (!Me || !Exec())
			{
				return;
			}
			if (!State->bSent && Me->executable == State->Foe)
			{
				State->bSent = true;
				colony::ExecuteCommand Order;
				Order.pawn = State->Me;
				Order.target = State->Foe;
				Order.mode = colony::ExecuteMode::Long;
				B->Submit(Order);
				return;
			}
			const ASimPawnActor* Body = Actor(State->Foe);
			const bool bAtIt = Me->executing != colony::kNoEntity;
			State->bStruck = State->bStruck || (bAtIt && Me->motionClip.valid());
			State->bCrawled = State->bCrawled || (bAtIt && Foe && Foe->crawling && !Foe->dead && Body && !Body->IsRagdoll());
			State->bDead = State->bDead || (Foe && Foe->dead);
			const bool bScene = bAtIt && Me->executionMove >= 0;
			State->bPerformed = State->bPerformed || (bScene && Foe && !Foe->dead && Foe->motionClip.valid() && Body && !Body->IsRagdoll() && Body->IsInMotionClip());
			// (A frame or two to come out of being limp.)
			State->bLimpAlive = State->bLimpAlive || (bScene && Me->executionSeconds > 0.3f && Foe && !Foe->dead && Body && Body->IsRagdoll());
			State->bHeadOff = State->bHeadOff || (Foe && (Foe->severed & colony::kSeveredHead) != 0);
			// No pop: neither body's hips jump while the scene plays and both are drawn from their clips.
			const ASimPawnActor* Mine = Actor(State->Me);
			if (bScene && Me->executionSeconds > 0.3f && Mine && Body && !Body->IsRagdoll() && Mine->GetDecalMesh() && Body->GetDecalMesh())
			{
				const FVector Now[2] = {Mine->GetDecalMesh()->GetBoneLocation(TEXT("pelvis")), Body->GetDecalMesh()->GetBoneLocation(TEXT("pelvis"))};
				for (int32 Who = 0; Who < 2 && State->bHips; ++Who)
				{
					State->JumpCm = FMath::Max(State->JumpCm, static_cast<float>(FVector::Dist(Now[Who], State->Hips[Who])));
				}
				State->Hips[0] = Now[0];
				State->Hips[1] = Now[1];
				State->bHips = true;
			}
			else
			{
				State->bHips = false;
			}
			State->bLimp = State->bLimp || (State->bDead && Body && Body->IsRagdoll());
			State->bLostStep = State->bLostStep || (State->bSent && !State->bStruck && State->EndedAt < 0 && Foe && Foe->dead);
			if (State->bStruck && !bAtIt && State->EndedAt < 0)
			{
				State->EndedAt = B->GetSteps();
			}
			if (State->bSent)
			{
				FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Smoke/executions") / FString::Printf(TEXT("rec_%s_%04d.png"), *Kind, State->Recorded++), false, false);
			}
		};
		Walk.Setup = []() { ExecSmokeSteady(true); };
		Walk.OnFrame = Watch;
		Walk.Ready = [=]() { return State->bStruck; };
		Walk.Verify = [=, this]()
		{
			if (!State->bSent || !State->bStruck)
			{
				Fail(State->bSent ? TEXT("the killer never came to the blow") : TEXT("the downed raider was never offered"));
			}
			if (bCrawls && !State->bCrawled)
			{
				Fail(TEXT("the raider stopped crawling when the killer came"));
			}
		};
		Phases.Add(MoveTemp(Walk));

		FPhase Blow;
		Blow.Name = TEXT("exec_blow_") + Kind;
		Blow.WarmupSeconds = 0.1f;
		Blow.MeasureSeconds = 0.05f;
		Blow.OnFrame = Watch;
		Blow.Ready = [=]() { return State->EndedAt >= 0 && Bridge() && Bridge()->GetSteps() - State->EndedAt >= ExecSmokeAfterSteps; };
		Blow.Verify = [=, this]()
		{
			ExecSmokeSteady(bWasSteady);
			if (!Exec())
			{
				return;
			}
			PhaseNumbers.Add(TEXT("pictures"), State->Recorded);
			PhaseNumbers.Add(TEXT("missCm"), Exec()->GetMissCm());
			PhaseNumbers.Add(TEXT("jolts"), Exec()->GetJolts() - State->Jolts);
			PhaseNumbers.Add(TEXT("headsHeld"), Exec()->GetHeadsHeld() - State->HeadsHeld);
			PhaseNumbers.Add(TEXT("jumpCm"), State->JumpCm);
			PhaseNumbers.Add(TEXT("cameraFrames"), Exec()->GetCameraFrames() - State->Camera);
			if (State->EndedAt < 0 || !State->bDead || State->bLostStep)
			{
				Fail(FString::Printf(TEXT("%s: ended %d, dead %d, dead before the blow %d"), *Kind, State->EndedAt >= 0 ? 1 : 0, State->bDead ? 1 : 0, State->bLostStep ? 1 : 0));
			}
			else if (!State->bPerformed || State->bLimpAlive)
			{
				Fail(FString::Printf(TEXT("%s: the victim played its part %d, went limp alive %d"), *Kind, State->bPerformed ? 1 : 0, State->bLimpAlive ? 1 : 0));
			}
			else if (!State->bLimp || Exec()->GetJolts() == State->Jolts)
			{
				Fail(FString::Printf(TEXT("%s: the dead body went limp %d, felt the blow %d times"), *Kind, State->bLimp ? 1 : 0, Exec()->GetJolts() - State->Jolts));
			}
			else if (State->bHeadOff != Wants->bHead)
			{
				Fail(FString::Printf(TEXT("%s: the head came off %d"), *Kind, State->bHeadOff ? 1 : 0));
			}
			else if (Wants->bHolds && (Exec()->GetHeadsHeld() == State->HeadsHeld || Exec()->GetHeadsTossed() == State->HeadsTossed))
			{
				Fail(FString::Printf(TEXT("%s: the head was held %d times, tossed %d"), *Kind, Exec()->GetHeadsHeld() - State->HeadsHeld, Exec()->GetHeadsTossed() - State->HeadsTossed));
			}
			else if (Exec()->GetMissCm() < 0.0f || Exec()->GetMissCm() > Wants->MostMissCm)
			{
				Fail(FString::Printf(TEXT("%s: the weapon landed %.0f cm from where it should on the drawn body"), *Kind, Exec()->GetMissCm()));
			}
			else if (State->JumpCm > ExecSmokeMostJumpCm)
			{
				Fail(FString::Printf(TEXT("%s: a body jumped %.0f cm in one frame"), *Kind, State->JumpCm));
			}
			else if (Exec()->GetCameraFrames() == State->Camera)
			{
				Fail(FString::Printf(TEXT("%s: the camera never looked"), *Kind));
			}
		};
		Phases.Add(MoveTemp(Blow));
	}
}
