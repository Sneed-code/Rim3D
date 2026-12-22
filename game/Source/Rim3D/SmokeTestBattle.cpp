// Scene `battle` (sneed 2026-12-03, docs/design/battlefield.md), on the title's Debug page: two hostile factions of 30
// on a field with sandbag lines, barricades and ruined walls, from the overseer camera, to watch the combat AI. The
// sim's setUpBattlefield lays out the field and makes the fighters like a random raid (half naked, half in gear up to
// marine and cataphract armour, every fighter on a side with a different weapon), so every change to the game's
// fighting, gear or bodies shows here too. A new seed every time: End starts a new battle. F10 back to the title.
#include "SmokeTest.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"

#include "CreatorPeople.h"
#include "DebugScenes.h"
#include "GunRangeSubsystem.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "OverseerPawn.h"
#include "OverseerSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Apparel.h"
#include "ColonySim/Battlefield.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Explosives.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <string>

namespace
{
	const FVector BattleSceneOrigin(-2600000.0, 0.0, 0.0);
	constexpr int32 BattleSceneMessageKey = 0x4241544C;  // on-screen line for the score

	struct FBattleSceneState
	{
		colony::BattlefieldCounts Counts;
		uint64 Seed = 0;
		int32 Shots = 0;
		int32 Down[2] = {0, 0};
		int32 Dead[2] = {0, 0};
		double NextScore = 0.0;
		bool bListening = false;
		bool bRelaunching = false;
		// You in the battle (sneed 2026-12-03): the gun range's player, at the field's south edge; no fighter goes for you.
		colony::Entity Player = colony::kNoEntity;
		FString PlayerLook;
		TWeakObjectPtr<USkeletalMeshComponent> PlayerAppliedTo;
		TArray<FString> RackDefs;
		bool bRackSet = false;
		bool bControlled = false;
		bool bArmed = false;
		double ControlAfter = 0.0;
	};

	FString BattleSceneFactionLabel(const colony::Sim& Sim, const std::string& Faction)
	{
		const colony::Def* Def = Sim.defs().find("Factions", Faction);
		FString Label = Def ? UTF8_TO_TCHAR(Def->text("label", Faction).c_str()) : UTF8_TO_TCHAR(Faction.c_str());
		return Label.Left(1).ToUpper() + Label.Mid(1);
	}
}

void USmokeTestSubsystem::BuildBattlePhases()
{
	const TSharedRef<FBattleSceneState> State = MakeShared<FBattleSceneState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Overseer = [this]() { return GetWorld()->GetSubsystem<UOverseerSubsystem>(); };
	const auto SimOf = [=, this]() -> colony::Sim* { USimSubsystem* B = Bridge(); return B ? const_cast<colony::Sim*>(B->GetSim()) : nullptr; };

	FPhase Play;
	Play.Name = TEXT("battle");
	Play.WarmupSeconds = 6.0f;
	// The Debug page plays it for hours (it passes a long -SmokeTimeout); as a test it runs 1 minute unless told otherwise,
	// so PR tests (10 minute cap) can finish it.
	float SmokeCap = 0.0f;
	FParse::Value(FCommandLine::Get(), TEXT("SmokeTimeout="), SmokeCap);
	float Minutes = SmokeCap >= 3600.0f ? 240.0f : 1.0f;
	FParse::Value(FCommandLine::Get(), TEXT("BattleMinutes="), Minutes);
	Play.MeasureSeconds = Minutes * 60.0f;
	Play.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !Overseer())
		{
			Fail(TEXT("USimSubsystem or UOverseerSubsystem did not start"));
			return;
		}
		int64 Seed = 0;
		State->Seed = FParse::Value(FCommandLine::Get(), TEXT("BattleSeed="), Seed) && Seed > 0 ? static_cast<uint64>(Seed)
			: static_cast<uint64>(FMath::RandRange(1, 2000000000));
		FSimStartOptions Options;
		Options.Seed = State->Seed;
		Options.bFlatMap = true;
		Options.WildAnimals = 0;
		Options.Scenario = UTF8_TO_TCHAR(colony::kBattlefieldScenario);
		B->SetWorldOrigin(BattleSceneOrigin);
		{
			// The map size the rules ask for: a tiny start reads the defs, then the real start.
			Options.MapSize = 64;
			if (!B->StartSim(Options) || !B->GetSim())
			{
				Fail(TEXT("The game's data did not load"));
				return;
			}
			Options.MapSize = colony::battlefieldMapSize(B->GetSim()->defs());
			if (!B->StartSim(Options))
			{
				Fail(TEXT("The battlefield did not start"));
				return;
			}
		}
		// -BattleCvars="A.B=0+C.D=1": console variables for a measuring run (docs/design/crowd-fps.md), so one build can time
		// the same fight (-BattleSeed) with a part switched off.
		FString Cvars;
		if (FParse::Value(FCommandLine::Get(), TEXT("BattleCvars="), Cvars))
		{
			TArray<FString> Settings;
			Cvars.ParseIntoArray(Settings, TEXT("+"));
			for (const FString& Setting : Settings)
			{
				FString Name, Value;
				IConsoleVariable* Found = Setting.Split(TEXT("="), &Name, &Value) ? IConsoleManager::Get().FindConsoleVariable(*Name) : nullptr;
				if (!Found)
				{
					Fail(FString::Printf(TEXT("battle: no console variable in '%s'"), *Setting));
					return;
				}
				Found->Set(*Value, ECVF_SetByCode);
				Notes.Add(FString::Printf(TEXT("battle: %s set to %s"), *Name, *Found->GetString()));
			}
		}
		B->SetSpeed(0);
		const std::string Error = colony::setUpBattlefield(*SimOf(), State->Seed, State->Counts);
		if (!Error.empty())
		{
			Fail(FString::Printf(TEXT("battle: %s"), UTF8_TO_TCHAR(Error.c_str())));
			return;
		}
		Notes.Add(FString::Printf(TEXT("battle: seed %llu, %d vs %d fighters (%d and %d naked, %d and %d in heavy armour), %d sandbags, %d barricades, %d ruin walls"),
			static_cast<unsigned long long>(State->Seed), State->Counts.fighters[0], State->Counts.fighters[1], State->Counts.naked[0], State->Counts.naked[1],
			State->Counts.armoured[0], State->Counts.armoured[1], State->Counts.sandbags, State->Counts.barricades, State->Counts.ruinWalls));
		// You: the gun range's player (the creator's woman, or -GunRangePlayerLook=<file>'s saved character), with the
		// range's rack of every gun and melee weapon at your feet (number keys pick, as on the range), a jump pack, 300
		// chemfuel and five frag grenades. Nobody aims at you; strays still hit.
		State->Player = colony::addBattlefieldPlayer(*SimOf(), State->Seed, State->Counts);
		if (State->Player == colony::kNoEntity)
		{
			Notes.Add(TEXT("battle: NO PLAYER: the protagonist could not be set down"));
		}
		else if (USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>())
		{
			colony::Sim& Sim = *SimOf();
			const colony::Snapshot& Snapshot = B->GetCurrentSnapshot();
			const colony::ThingView* Me = Snapshot.find(State->Player);
			const FSimPawnLooks From = Me && Me->looks >= 0 && static_cast<size_t>(Me->looks) < Snapshot.looks.size()
				? USimPawnSubsystem::MakeLooks(Snapshot.looks[static_cast<size_t>(Me->looks)], B->GetDefs().get()) : FSimPawnLooks();
			FString LookFile, LookText;
			CreatorPeople::FLook Look;
			if (FParse::Value(FCommandLine::Get(), TEXT("GunRangePlayerLook="), LookFile) && FFileHelper::LoadFileToString(LookText, *LookFile) &&
				CreatorPeople::Decode(LookText.TrimStartAndEnd(), Look))
			{
				State->PlayerLook = LookText.TrimStartAndEnd();
				Pawns->SetLooksOverride(State->Player, CreatorPeople::LooksFor(Look, From));
			}
			else
			{
				Pawns->SetLooksOverride(State->Player, CreatorPeople::DefaultLooks(true, From));
			}
			const colony::Position* Pos = Sim.things().registry().try_get<colony::Position>(State->Player);
			const colony::CellPos Feet = Pos ? colony::CellPos{FMath::FloorToInt32(Pos->x), FMath::FloorToInt32(Pos->y), Pos->level} : State->Counts.middle;
			for (const colony::Entity Item : Sim.apparel().worn(State->Player))
			{
				std::string Ignored;
				Sim.apparel().takeOff(State->Player, Item, Ignored);
				B->Submit(colony::DestroyThingCommand{Item});
			}
			if (const colony::DefId PackDef = B->GetDefs()->idOf("Things", "Apparel_PackJump"); PackDef.valid())
			{
				const colony::Entity Pack = Sim.apparel().make(PackDef, colony::DefId{}, -1, Feet);
				std::string PackError;
				if (Pack != colony::kNoEntity)
				{
					Sim.apparel().putOn(State->Player, Pack, PackError);
				}
			}
			entt::registry& Reg = Sim.things().registry();
			const colony::Entity Fuel = Sim.things().spawn("Chemfuel", Feet);
			if (Fuel != colony::kNoEntity && Reg.all_of<colony::Gear>(State->Player))
			{
				if (colony::StackCount* Stack = Reg.try_get<colony::StackCount>(Fuel))
				{
					Stack->count = 300;
				}
				Sim.things().despawn(Fuel);
				Reg.get<colony::Gear>(State->Player).inventory.push_back(Fuel);
				Reg.emplace_or_replace<colony::EquippedBy>(Fuel, colony::EquippedBy{State->Player});
			}
			if (const colony::DefId Frag = B->GetDefs()->idOf("Things", "Grenade_Frag"); Frag.valid())
			{
				Sim.explosives().give(State->Player, Frag, 5);
			}
			if (UGunRangeSubsystem* G = GetWorld()->GetSubsystem<UGunRangeSubsystem>())
			{
				G->SetEnabled(true);
				State->RackDefs.Reset();
				for (const FGunRangeGun& Gun : G->GetGuns())
				{
					State->RackDefs.Add(Gun.Def);
				}
				for (const FGunRangeMelee& Weapon : G->GetMelee())
				{
					State->RackDefs.Add(Weapon.Def);
				}
				const colony::CellPos RackCell{Feet.x - 1, Feet.y + 2, Feet.level};
				for (const FString& Def : State->RackDefs)
				{
					B->Submit(colony::SpawnThingCommand{TCHAR_TO_UTF8(*Def), RackCell, 1});
				}
			}
			State->ControlAfter = FPlatformTime::Seconds() + 1.5;
			Notes.Add(FString::Printf(TEXT("battle: you are pawn %u at (%d, %d), nobody's target"), entt::to_integral(State->Player), Feet.x, Feet.y));
		}
		if (AOverseerPawn* Pawn = Overseer()->EnterOverseerMode())
		{
			Pawn->ResetView();
			Pawn->Zoom(-3.0f);
			const colony::CellPos Mid = State->Counts.middle;
			Pawn->FocusOn(B->SimToWorld(Mid.x + 0.5f, Mid.y + 0.5f, 0));
			Pawn->SnapCamera();
		}
		else
		{
			Fail(TEXT("The overseer camera did not start"));
			return;
		}
		if (!State->bListening)
		{
			State->bListening = true;
			B->OnSimEvent.AddLambda([State, SimOf](const colony::Event& E)
			{
				const colony::Sim* Sim = SimOf();
				if (!Sim)
				{
					return;
				}
				const auto SideOf = [&](colony::Entity Pawn) -> int32
				{
					const colony::Raider* R = Sim->things().registry().valid(Pawn) ? Sim->things().registry().try_get<colony::Raider>(Pawn) : nullptr;
					return !R ? -1 : (R->squad == State->Counts.squads[0] ? 0 : (R->squad == State->Counts.squads[1] ? 1 : -1));
				};
				switch (E.type)
				{
				case colony::EventType::ShotFired: ++State->Shots; break;
				case colony::EventType::PawnDowned: if (const int32 S = SideOf(E.thing); S >= 0) { ++State->Down[S]; } break;
				case colony::EventType::PawnDied: if (const int32 S = SideOf(E.thing); S >= 0) { ++State->Dead[S]; } break;
				default: break;
				}
			});
		}
		B->SetSpeed(1);
		if (GEngine && FParse::Param(FCommandLine::Get(), TEXT("BattleCsv")))
		{
			GEngine->Exec(GetWorld(), TEXT("csvprofile start"));
		}
	};
	Play.OnFrame = [=, this]()
	{
		USimSubsystem* B = Bridge();
		const colony::Sim* Sim = B ? B->GetSim() : nullptr;
		if (!Sim)
		{
			return;
		}
		// End: a new battle (the scene loads again with a new seed). (K was, until K became the jump pack, sneed 2026-12-03.)
		APlayerController* PC = GetWorld()->GetFirstPlayerController();
		if (!State->bRelaunching && PC && PC->WasInputKeyJustPressed(EKeys::End))
		{
			for (const DebugScenes::FScene& Scene : DebugScenes::All())
			{
				if (FCString::Strcmp(Scene.Id, TEXT("battle")) == 0)
				{
					State->bRelaunching = DebugScenes::Launch(GetWorld(), Scene);
				}
			}
		}
		// You: the rack once its weapons are on the ground, then control of your body (third person), the assault rifle in
		// hand; your creator look goes on once the body's creator base is there (again if it is rebuilt).
		if (State->Player != colony::kNoEntity)
		{
			UGunRangeSubsystem* G = GetWorld()->GetSubsystem<UGunRangeSubsystem>();
			UProtagonistSubsystem* P = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
			const colony::Snapshot& Snapshot = B->GetCurrentSnapshot();
			const colony::ThingView* Me = Snapshot.find(State->Player);
			if (G && !State->bRackSet && Me)
			{
				TArray<colony::Entity> Rack;
				int32 Found = 0;
				for (const FString& Def : State->RackDefs)
				{
					colony::Entity Item = colony::kNoEntity;
					for (const colony::ThingView& View : Snapshot.things)
					{
						if (View.category == colony::ThingCategory::Item && View.def.valid() && B->GetDefs()->get(View.def).defName() == TCHAR_TO_UTF8(*Def) &&
							FMath::Abs(View.x - Me->x) < 6.0f && FMath::Abs(View.y - Me->y) < 6.0f && !Rack.Contains(View.id))
						{
							Item = View.id;
						}
					}
					Found += Item != colony::kNoEntity ? 1 : 0;
					Rack.Add(Item);
				}
				if (Found > 0)
				{
					G->SetRack(Rack);
					State->bRackSet = true;
					Notes.Add(FString::Printf(TEXT("battle: your rack has %d of %d weapons"), Found, State->RackDefs.Num()));
				}
			}
			if (P && !State->bControlled && Me && !Me->dead && FPlatformTime::Seconds() >= State->ControlAfter && P->EnterDirectMode(State->Player))
			{
				State->bControlled = true;
				if (AProtagonistPawn* Body = P->GetBody())
				{
					Body->SetFirstPerson(false);  // third person only
					// Facing the middle of the field (north).
					Body->Look(FRotator::NormalizeAxis(-90.0f - Body->GetYaw()), -4.0f - Body->GetPitch());
					Body->SnapCamera();
				}
			}
			if (G && State->bControlled && State->bRackSet && !State->bArmed)
			{
				int32 Rifle = 0;
				for (int32 i = 0; i < G->GetGuns().Num(); ++i)
				{
					Rifle = G->GetGuns()[i].Def == TEXT("Gun_AssaultRifle") ? i : Rifle;
				}
				State->bArmed = G->SelectGun(Rifle);
			}
			if (USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>())
			{
				if (ASimPawnActor* Actor = Pawns->FindPawn(State->Player); Actor && Actor->GetMakeHumanMesh() && State->PlayerAppliedTo.Get() != Actor->GetMakeHumanMesh())
				{
					if (!State->PlayerLook.IsEmpty())
					{
						Actor->ApplyCreatorLook(State->PlayerLook);
						State->PlayerAppliedTo = Actor->GetMakeHumanMesh();
					}
					else if (CreatorPeople::ApplyDefault(true, *Actor))
					{
						State->PlayerAppliedTo = Actor->GetMakeHumanMesh();
					}
				}
			}
		}
		// The score, once a second: who still stands on each side.
		const double Now = FPlatformTime::Seconds();
		if (Now < State->NextScore || !GEngine)
		{
			return;
		}
		State->NextScore = Now + 1.0;
		int32 Standing[2] = {0, 0};
		int32 Fleeing[2] = {0, 0};
		const entt::registry& Reg = Sim->things().registry();
		for (const auto [Pawn, Raider] : Reg.view<const colony::Raider>().each())
		{
			const int32 S = Raider.squad == State->Counts.squads[0] ? 0 : (Raider.squad == State->Counts.squads[1] ? 1 : -1);
			if (S < 0 || !Sim->things().spawned(Pawn) || Sim->health().incapacitated(Pawn))
			{
				continue;
			}
			++Standing[S];
			const colony::Fighter* F = Reg.try_get<colony::Fighter>(Pawn);
			Fleeing[S] += F && F->mode == colony::FightMode::Flee ? 1 : 0;
		}
		const FString Line = FString::Printf(TEXT("%s %d standing (%d down, %d dead, %d fleeing)   vs   %s %d standing (%d down, %d dead, %d fleeing)      %d shots      End new battle, F10 back"),
			*BattleSceneFactionLabel(*Sim, State->Counts.factions[0]), Standing[0], State->Down[0], State->Dead[0], Fleeing[0],
			*BattleSceneFactionLabel(*Sim, State->Counts.factions[1]), Standing[1], State->Down[1], State->Dead[1], Fleeing[1], State->Shots);
		GEngine->AddOnScreenDebugMessage(BattleSceneMessageKey, 1.5f, FColor(235, 225, 200), Line);
	};
	// -BattleCsv: a frame profile in Saved/Profiling/CSV with where the crowd's time goes (tools/crowd_fps.py reads it).
	if (FParse::Param(FCommandLine::Get(), TEXT("BattleCsv")))
	{
		Play.Verify = [this]()
		{
			if (GEngine)
			{
				GEngine->Exec(GetWorld(), TEXT("csvprofile stop"));
			}
		};
	}
	Phases.Add(MoveTemp(Play));
}
