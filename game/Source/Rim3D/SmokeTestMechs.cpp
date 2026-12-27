// Smoke test `mechs` (sneed 2026-12-04, docs/design/monsters.md "Wrecks", "Strikes"): the remnant war machines' strikes timed
// to the sim's hit, and their wrecks falling as ragdolls that come to rest on the ground. Offscreen; frames of each strike
// and of the falls go to Saved/Smoke/mechs/.
#include "SmokeTest.h"

#include "Components/PoseableMeshComponent.h"
#include "PhysicsEngine/BodyInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "UnrealClient.h"

#include "AnimalActor.h"
#include "AnimalSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <string>

namespace
{
	const FVector MechSmokeOrigin(-900000.0, 300000.0, 0.0);
	// Every remnant drawn on its own model.
	const TCHAR* const MechSmokeDefs[] = {TEXT("Mech_Scyther"), TEXT("Mech_Tunneler"), TEXT("Mech_Lancer"), TEXT("Mech_Pikeman"), TEXT("Mech_Militor"),
		TEXT("Mech_Centipede"), TEXT("Mech_Termite"), TEXT("Mech_Scorcher"), TEXT("Mech_HunterDrone"),
		TEXT("Mech_Juggernaut"), TEXT("Mech_Legionary"), TEXT("Mech_Centurion"), TEXT("Mech_Disruptor"),
		TEXT("Mech_Searer"), TEXT("Mech_Gazer"), TEXT("Mech_Spiker"), TEXT("Mech_Regent"), TEXT("Mech_Furnace"), TEXT("Mech_Matriarch")};
	constexpr int32 MechSmokeSpacing = 7;
	constexpr int32 MechSmokeMaxFrames = 80;

	struct FMechSmokeState
	{
		colony::Entity Prey = colony::kNoEntity;
		colony::Entity Mech = colony::kNoEntity;
		TArray<colony::Entity> Row;
		// Strikes: the clip time the last frame before each sim hit, against where the blow lands in the clip.
		bool bWasWindup = false;
		float LastClipTime = -1.0f;
		float LastStrikeAt = -1.0f;
		float LastHitIn = 0.0f;  // s to the sim's hit at that moment
		int32 SwingFrames = 0;   // frames this wind-up was seen in, and the sim's step its hit comes on
		int64 LastHitStep = 0;
		float LastFrame = 0.0f;  // s the frame of that view took
		float FirstHitIn = 0.0f; // s to the hit when this wind-up was first seen
		TArray<float> HitErrors;
		float LongestFrame = 0.0f;
		int32 Windups = 0;
		int32 Frames = 0;
		int32 Recorded = 0;
		float NextFrameAt = 0.0f;
		bool bKilled = false;
		float KilledAt = 0.0f;
		// Standing height of each machine's drawn body when it died (cm over the ground), and the ground there.
		TMap<uint32, float> StandTop;
		TMap<uint32, float> Ground;
		FString Prefix;

		void Reset(const FString& InPrefix)
		{
			Prey = Mech = colony::kNoEntity;
			Row.Reset();
			bWasWindup = false;
			LastClipTime = LastStrikeAt = -1.0f;
			LastHitIn = 0.0f;
			SwingFrames = 0;
			LastHitStep = 0;
			HitErrors.Reset();
			LongestFrame = 0.0f;
			Windups = Frames = Recorded = 0;
			NextFrameAt = 0.0f;
			bKilled = false;
			KilledAt = 0.0f;
			StandTop.Reset();
			Ground.Reset();
			Prefix = InPrefix;
		}
	};

	void MechSmokeSet(const TCHAR* Name, float Value)
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			Var->Set(Value, ECVF_SetByCode);
		}
	}

	void MechSmokeFrame(FMechSmokeState& State)
	{
		if (State.Recorded >= MechSmokeMaxFrames)
		{
			return;
		}
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Smoke/mechs") / FString::Printf(TEXT("%s_%03d.png"), *State.Prefix, State.Recorded++), false, false);
	}
}

void USmokeTestSubsystem::BuildMechsPhases()
{
	MaxPhaseStep = 0.1f;  // a frozen frame must not use up a phase
	const TSharedRef<FMechSmokeState> State = MakeShared<FMechSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto AnimalsOf = [this]() { return GetWorld()->GetSubsystem<USimAnimalSubsystem>(); };
	const auto SimOf = [=]() { USimSubsystem* B = Bridge(); return B ? const_cast<colony::Sim*>(B->GetSim()) : nullptr; };
	const auto Middle = [=]() { return colony::CellPos{48, 48, 0}; };

	// A flat noon map with nothing growing in the camera's way.
	const auto StartMap = [=, this]() -> bool
	{
		USimSubsystem* B = Bridge();
		if (!B || !AnimalsOf())
		{
			Fail(TEXT("USimSubsystem or USimAnimalSubsystem did not start"));
			return false;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 96;
		Options.bFlatMap = true;
		Options.Scenario = TEXT("Crashlanded");
		B->SetWorldOrigin(MechSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return false;
		}
		MechSmokeSet(TEXT("Sky.Hour"), 12.0f);
		MechSmokeSet(TEXT("Sky.DayOfYear"), 22.5f);
		MechSmokeSet(TEXT("Animals.NearDistance"), 80.0f);
		MechSmokeSet(TEXT("Animals.MidDistance"), 160.0f);
		MechSmokeSet(TEXT("Animals.HideDistance"), 400.0f);
		if (colony::Sim* Sim = SimOf())
		{
			for (int32 Y = 0; Y < Options.MapSize; ++Y)
			{
				for (int32 X = 0; X < Options.MapSize; ++X)
				{
					const colony::CellPos C{X, Y, 0};
					if (Sim->plants().has(C))
					{
						Sim->plants().remove(C);
					}
				}
			}
			// The landing party would wander into the shots: away with them.
			for (const colony::ThingView& View : B->GetCurrentSnapshot().things)
			{
				if (View.category == colony::ThingCategory::Pawn)
				{
					Sim->things().despawn(View.id);
				}
			}
		}
		return true;
	};

	// 1, 2. A machine hunting a person who can't get away: each strike's blow must land in its clip as the sim's hit comes.
	const auto AddStrike = [=, this](const TCHAR* PhaseName, const TCHAR* Def, float Seconds)
	{
		FPhase Strike;
		Strike.Name = PhaseName;
		Strike.WarmupSeconds = 1.0f;
		Strike.MeasureSeconds = Seconds;
		Strike.ScreenshotAt = Seconds * 0.5f;
		Strike.Setup = [=, this]()
		{
			State->Reset(PhaseName);
			if (!StartMap())
			{
				return;
			}
			USimSubsystem* B = Bridge();
			colony::Sim* Sim = SimOf();
			const colony::CellPos M = Middle();
			State->Prey = Sim->things().spawn("Human", M);
			State->Mech = Sim->things().spawn(TCHAR_TO_UTF8(Def), colony::CellPos{M.x + 5, M.y, 0});
			if (State->Prey == colony::kNoEntity || State->Mech == colony::kNoEntity)
			{
				Fail(FString::Printf(TEXT("%s: could not spawn the prey or the %s"), PhaseName, Def));
				return;
			}
			(void)Sim->things().registry().get_or_emplace<colony::Colonist>(State->Prey);
			std::string Error;
			Sim->fighters().setFaction(State->Mech, 2, Error);
			Sim->fighters().enlist(State->Mech, "smoke: a machine hunting").advances = true;
			B->StepOnce();
			B->SetSpeed(1);
			const FVector Target = B->SimToWorld(M.x + 2.5f, M.y, 0) + FVector(0.0, 0.0, 110.0);
			const FVector From = Target + FVector(0.0, -900.0, 260.0);
			ViewFrom(From, (Target - From).Rotation());
		};
		Strike.OnFrame = [=, this]()
		{
			USimSubsystem* B = Bridge();
			colony::Sim* Sim = SimOf();
			USimAnimalSubsystem* Animals = AnimalsOf();
			if (!B || !Sim || !Animals || State->Mech == colony::kNoEntity)
			{
				return;
			}
			// The prey stands stunned: it neither runs nor fights back.
			if (Sim->things().registry().valid(State->Prey))
			{
				Sim->things().registry().emplace_or_replace<colony::Stunned>(State->Prey, colony::Stunned{5});
			}
			const colony::ThingView* View = B->GetCurrentSnapshot().find(State->Mech);
			const ASimAnimalActor* Actor = Animals->FindAnimal(State->Mech);
			if (!View || !Actor)
			{
				return;
			}
			++State->Frames;
			State->LongestFrame = FMath::Max(State->LongestFrame, static_cast<float>(FApp::GetDeltaTime()));
			const bool bWindup = View->meleePhase == colony::MeleePhase::Windup;
			if (bWindup && !State->bWasWindup)
			{
				++State->Windups;
			}
			if (State->bWasWindup && !bWindup && View->meleePhase == colony::MeleePhase::Recovery && State->LastStrikeAt >= 0.0f &&
				State->SwingFrames >= 2 && State->FirstHitIn >= State->LastStrikeAt && State->LastFrame <= 0.2f &&
				State->LastHitIn <= 0.4f * State->LastStrikeAt + 0.05f)
			{
				// Only a blow seen in two frames (in the first the body may still be drawn in the clip before) and last in its stroke
				// (the clip's last 40% before the blow, AnimalActor.cpp): the draw-back before it is stretched or squeezed to the
				// sim's time, so from there the two times say nothing of the hit. A long frame over the hit left such a view
				// (PR 730's fifth test, 2026-12-25). One first seen when its clip no longer fitted before the hit
				// can't be in time, and in a long frame's own view the clip may still be the one drawn before it.
				// The clip's time left to its blow against the sim's time left to the hit, as both were last seen before it: the
				// frame that has the hit itself may come several steps later.
				State->HitErrors.Add(State->LastClipTime - State->LastStrikeAt + State->LastHitIn);
			}
			State->bWasWindup = bWindup;
			if (bWindup)
			{
				const int64 HitStep = B->GetCurrentSnapshot().steps + View->meleeStepsLeft;  // the same all through one wind-up
				State->SwingFrames = HitStep != State->LastHitStep ? 1 : State->SwingFrames + 1;
				State->LastHitStep = HitStep;
				State->LastFrame = static_cast<float>(FApp::GetDeltaTime());
				State->LastClipTime = Actor->GetStrikeClipTime();
				State->LastStrikeAt = Actor->GetStrikeAt();
				State->LastHitIn = FMath::Max(static_cast<float>(View->meleeStepsLeft) - B->GetBlendAlpha(), 0.0f) / static_cast<float>(colony::kStepsPerRealSecondAt1x);
			}
			if (bWindup && State->SwingFrames == 1)
			{
				State->FirstHitIn = State->LastHitIn;
			}
			// Frames of the strike for a look: every other frame while one plays.
			if (Actor->GetStrikeClipTime() >= 0.0f && (State->Frames % 2) == 0)
			{
				MechSmokeFrame(*State);
			}
		};
		Strike.Verify = [=, this]()
		{
			USimAnimalSubsystem* Animals = AnimalsOf();
			const ASimAnimalActor* Actor = Animals ? Animals->FindAnimal(State->Mech) : nullptr;
			if (!Actor)
			{
				Fail(FString::Printf(TEXT("%s: the machine was not drawn"), PhaseName));
				return;
			}
			if (State->Windups == 0)
			{
				Fail(FString::Printf(TEXT("%s: the machine never swung at its prey"), PhaseName));
				return;
			}
			if (State->HitErrors.IsEmpty())
			{
				// Strike clips played but no frame caught one at its hit (a slow PC's frames, line test 12-21): nothing
				// to measure, not a fault. No clip at all is one.
				if (Actor->GetStrikesPlayed() > 0)
				{
					Notes.Add(FString::Printf(TEXT("%s: %d swings, %d strike clips, but no frame caught a blow at its hit: timing not measured"), PhaseName,
						State->Windups, Actor->GetStrikesPlayed()));
					return;
				}
				Fail(FString::Printf(TEXT("%s: %d swings, but no strike clip was playing as one landed"), PhaseName, State->Windups));
				return;
			}
			float Worst = 0.0f;
			FString List;
			for (const float E : State->HitErrors)
			{
				Worst = FMath::Max(Worst, FMath::Abs(E));
				List += FString::Printf(TEXT(" %+.3f"), E);
			}
			PhaseNumbers.Add(TEXT("worst_hit_error_s"), Worst);
			Notes.Add(FString::Printf(TEXT("%s: %d swings, %d strike clips, blow vs hit (s):%s; flinches %d"), PhaseName, State->Windups, Actor->GetStrikesPlayed(), *List, Actor->GetFlinches()));
			// The blend between sim steps and a frame: the blow within a tenth of a second of the hit, plus the longest frame
			// seen (the clip time is read once a frame, so a slow PC frame moves it; the test must not need a fast PC).
			const float Allowed = 0.1f + FMath::Min(State->LongestFrame, 0.1f);
			PhaseNumbers.Add(TEXT("longest_frame_s"), State->LongestFrame);
			if (Worst > Allowed)
			{
				Fail(FString::Printf(TEXT("%s: a strike's blow came %.3f s off the sim's hit (allowed %.3f)"), PhaseName, Worst, Allowed));
			}
		};
		Phases.Add(MoveTemp(Strike));
	};
	AddStrike(TEXT("mech_strike_reaper"), TEXT("Mech_Scyther"), 10.0f);
	AddStrike(TEXT("mech_strike_breacher"), TEXT("Mech_Tunneler"), 14.0f);
	// The re-rigged juggernaut (2026-12-12): its two blows must still land on the sim's hits.
	AddStrike(TEXT("mech_strike_juggernaut"), TEXT("Mech_Juggernaut"), 14.0f);

	// 3. Every machine in a row, killed: each falls as a ragdoll, lies on the ground (much lower than it stood), and sleeps.
	FPhase Deaths;
	Deaths.Name = TEXT("mech_deaths");
	Deaths.WarmupSeconds = 1.5f;
	Deaths.MeasureSeconds = 12.0f;  // a wreck sleeps 10 s after it died at the latest; the rest is slack for a slow frame
	Deaths.ScreenshotAt = 10.0f;
	Deaths.Setup = [=, this]()
	{
		State->Reset(TEXT("mech_deaths"));
		if (!StartMap())
		{
			return;
		}
		USimSubsystem* B = Bridge();
		colony::Sim* Sim = SimOf();
		const colony::CellPos M = Middle();
		// 12 machines 7 cells apart from x = 10 to 87 (from M.x - 28 the 12th landed past the 96-cell map's edge).
		// The rest stand in a second row behind them.
		constexpr int32 PerRow = 12;
		int32 I = 0;
		for (const TCHAR* Def : MechSmokeDefs)
		{
			const colony::Entity E = Sim->things().spawn(TCHAR_TO_UTF8(Def), colony::CellPos{M.x - 38 + (I % PerRow) * MechSmokeSpacing, M.y + (I / PerRow) * 12, 0});
			++I;
			if (E == colony::kNoEntity)
			{
				Fail(FString::Printf(TEXT("mech_deaths: could not spawn %s"), Def));
				continue;
			}
			State->Row.Add(E);
		}
		B->StepOnce();
		B->SetSpeed(1);
		const FVector Target = B->SimToWorld(static_cast<float>(M.x), static_cast<float>(M.y), 0) + FVector(0.0, 0.0, 80.0);
		const FVector From = Target + FVector(0.0, -3600.0, 900.0);
		ViewFrom(From, (Target - From).Rotation());
	};
	Deaths.OnFrame = [=, this]()
	{
		USimSubsystem* B = Bridge();
		colony::Sim* Sim = SimOf();
		USimAnimalSubsystem* Animals = AnimalsOf();
		if (!B || !Sim || !Animals)
		{
			return;
		}
		const float Measured = PhaseTime - 1.5f;
		if (!State->bKilled && Measured >= 0.5f)
		{
			State->bKilled = true;
			State->KilledAt = PhaseTime;
			for (const colony::Entity E : State->Row)
			{
				if (const ASimAnimalActor* Actor = Animals->FindAnimal(E))
				{
					const colony::ThingView* View = B->GetCurrentSnapshot().find(E);
					const FVector Ground = View ? B->SimToWorld(View->x, View->y, 0) : Actor->GetActorLocation();
					State->Ground.Add(static_cast<uint32>(entt::to_integral(E)), static_cast<float>(Ground.Z));
					const USkeletalMeshComponent* Body = Actor->GetBody();
					const FBoxSphereBounds Bounds = Actor->GetPosed() ? Actor->GetPosed()->Bounds : Body->Bounds;
					State->StandTop.Add(static_cast<uint32>(entt::to_integral(E)), static_cast<float>(Bounds.GetBox().Max.Z - Ground.Z));
				}
				Sim->health().kill(E, colony::DeathCause::VitalPartLost);
			}
		}
		if (State->bKilled && PhaseTime >= State->NextFrameAt)
		{
			State->NextFrameAt = PhaseTime + 0.2f;
			MechSmokeFrame(*State);
		}
	};
	Deaths.Verify = [=, this]()
	{
		USimSubsystem* B = Bridge();
		USimAnimalSubsystem* Animals = AnimalsOf();
		if (!B || !Animals)
		{
			return;
		}
		FString Report;
		for (const colony::Entity E : State->Row)
		{
			const colony::ThingView* View = B->GetCurrentSnapshot().find(E);
			const FString Def = View && View->def.valid() ? UTF8_TO_TCHAR(B->GetDefs()->get(View->def).defName().c_str()) : TEXT("?");
			const ASimAnimalActor* Actor = Animals->FindAnimal(E);
			if (!View || !View->dead)
			{
				Fail(FString::Printf(TEXT("mech_deaths: %s did not die in the sim"), *Def));
				continue;
			}
			if (!Actor || !Actor->IsWreck())
			{
				Fail(FString::Printf(TEXT("mech_deaths: %s is not drawn as a wreck"), *Def));
				continue;
			}
			const float Stand = State->StandTop.FindRef(static_cast<uint32>(entt::to_integral(E)));
			const float Ground = State->Ground.FindRef(static_cast<uint32>(entt::to_integral(E)));
			const USkeletalMeshComponent* Body = Actor->GetBody();
			// A ragdoll is measured by its physics bodies (their shapes stand out ~20 cm past the mesh even standing, so
			// a lying wreck reads about -20 at its lowest); a toppled one by its drawn copy.
			const FBox Box = Actor->IsWreckRagdoll() && Actor->GetWreckBodyBox().IsValid ? Actor->GetWreckBodyBox() : Actor->GetPosed() ? Actor->GetPosed()->Bounds.GetBox() : Body->Bounds.GetBox();
			const float Top = static_cast<float>(Box.Max.Z - Ground);
			const float Low = static_cast<float>(Box.Min.Z - Ground);
			const FBox Bodies = Actor->GetWreckBodyBox();
			Report += FString::Printf(TEXT(" %s %s stood %.0f lies %.0f..%.0f cm tilted %.0f deg, chassis %.0f cm up (bodies %.0f..%.0f)%s, %d limbs off, %d collapse steps;"), *Def, Actor->IsWreckRagdoll() ? TEXT("ragdoll") : TEXT("topple"),
				Stand, Low, Top, Actor->GetWreckChassisTilt(), Actor->GetWreckChassisClearance(), Bodies.IsValid ? Bodies.Min.Z - Ground : 0.0, Bodies.IsValid ? Bodies.Max.Z - Ground : 0.0, Actor->IsWreckAsleep() ? TEXT(" asleep") : TEXT(" moving"), Actor->GetLimbsThrown(), Actor->GetWreckCollapseSteps());
			UE_LOG(LogTemp, Display, TEXT("MechWreck %s ground %.0f stood %.0f: %s"), *Def, Ground, Stand, *Actor->DescribeWreck());
			if (FVector::Dist2D(Actor->GetActorLocation(), B->SimToWorld(View->x, View->y, 0)) > 300.0)
			{
				Fail(FString::Printf(TEXT("mech_deaths: %s's wreck actor wandered off to %s"), *Def, *Actor->GetActorLocation().ToCompactString()));
			}
			if (!Actor->IsWreckRagdoll())
			{
				Fail(FString::Printf(TEXT("mech_deaths: %s did not fall as a ragdoll (no physics bodies?)"), *Def));
			}
			else if (!Actor->IsWreckAsleep())
			{
				Fail(FString::Printf(TEXT("mech_deaths: %s's wreck is still moving 10 s after it died"), *Def));
			}
			// Sunk: a ragdoll's lowest body middle under the ground (a body's shape may poke a little way into the slab
			// it lies on: the centipede's leg capsules dip ~50 cm while it rests on its belly on top of the grass).
			float Sunk = Low;
			if (Actor->IsWreckRagdoll())
			{
				Sunk = TNumericLimits<float>::Max();
				for (const FBodyInstance* Instance : Body->Bodies)
				{
					if (Instance && Instance->IsValidBodyInstance() && Instance->IsInstanceSimulatingPhysics())
					{
						Sunk = FMath::Min(Sunk, static_cast<float>(Instance->GetUnrealWorldTransform().GetLocation().Z - Ground));
					}
				}
			}
			if (Sunk < -25.0f)
			{
				Fail(FString::Printf(TEXT("mech_deaths: %s's wreck sank %.0f cm into the ground"), *Def, -Sunk));
			}
			// Lying, not standing: a machine taller than it is wide ends well under its standing height (the drone, the
			// centroid and the low walkers are already near the ground).
			// (The centipede is a fat cylinder: it is about as tall lying as standing, but far longer than tall.)
			// A machine on its side may still reach high (the Centurion lies 270 of 320 cm tall): a chassis (its heaviest
			// part) turned 45 degrees or more from how it stood has fallen, however tall it lies.
			const float Span = static_cast<float>(FMath::Max(Box.GetSize().X, Box.GetSize().Y));
			const float Tilt = Actor->GetWreckChassisTilt();
			// A four-legged machine folded onto its belly lies level and still tall at its mast: its chassis sank a third.
			const float Drop = Actor->GetWreckChassisDrop();
			// (Or its chassis itself lies on the ground, by its own shape: nothing holds it up.)
			if (Stand > 150.0f && Top > Stand * 0.75f && Span < Top * 1.5f && Tilt < 45.0f && Drop < 0.35f && !Actor->IsWreckChassisDown())
			{
				Fail(FString::Printf(TEXT("mech_deaths: %s still stands (%.0f of %.0f cm, chassis tilted %.0f deg, sank %.0f%%, %.0f cm off the ground, %d collapse steps)"), *Def, Top, Stand, Tilt, Drop * 100.0f,
					Actor->GetWreckChassisClearance(), Actor->GetWreckCollapseSteps()));
			}
		}
		Notes.Add(FString::Printf(TEXT("mech_deaths:%s"), *Report));
		MechSmokeSet(TEXT("Sky.Hour"), -1.0f);
		MechSmokeSet(TEXT("Sky.DayOfYear"), -1.0f);
	};
	Phases.Add(MoveTemp(Deaths));

	// 4. A close look at each wreck where it lies.
	for (int32 Index = 0; Index < static_cast<int32>(UE_ARRAY_COUNT(MechSmokeDefs)); ++Index)
	{
		FPhase One;
		One.Name = FString::Printf(TEXT("mech_wreck_%s"), MechSmokeDefs[Index]);
		One.WarmupSeconds = Index == 0 ? 1.5f : 0.4f;  // the eye adjusts from the wide day shot
		One.MeasureSeconds = 0.4f;
		One.Setup = [=, this]()
		{
			USimSubsystem* B = Bridge();
			USimAnimalSubsystem* Animals = AnimalsOf();
			const ASimAnimalActor* Actor = Animals && State->Row.IsValidIndex(Index) ? Animals->FindAnimal(State->Row[Index]) : nullptr;
			if (!B || !Actor)
			{
				return;
			}
			const FVector Target = Actor->IsWreckRagdoll() && Actor->GetWreckBodyBox().IsValid ? Actor->GetWreckBodyBox().GetCenter() : Actor->GetActorLocation();
			const FVector From = Target + FVector(380.0, -520.0, 300.0);
			ViewFrom(From, (Target - From).Rotation());
		};
		Phases.Add(MoveTemp(One));
	}
}
