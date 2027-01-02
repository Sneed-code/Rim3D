// Smoke test `rest` (docs/design/wings-tails-rest.md): a harpy, a lizard-kin and a panther-kin sit down to a meal and go to bed. Their
// wings pack and their tails come round the chair and lie on the bed: no part of them jumps, and none stays in the seat. Then the harpy and
// the lizard-kin lay an egg each (docs/design/egg-laying.md).
#include "SmokeTest.h"

#include "CreatorPeople.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"
#include "SkinStretchSubsystem.h"

#include "Components/SkeletalMeshComponent.h"

#include "ColonySim/Clock.h"
#include "ColonySim/EggLaying.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

namespace
{
	constexpr int32 RestSmokeTable = 70;  // x and y of the table's corner
	/** Kin of KinArt.h's Kins by number; 0 is the harpy here. */
	constexpr int32 RestSmokeKins[] = {0, 1, 4};

	struct FRestSmokeState
	{
		TArray<colony::Entity> People;
		TMap<int32, TArray<FVector>> Last;  // the tail's joints from the hips, a frame ago
		TMap<int32, double> Yaw;            // and which way its owner looked
		int32 Sat = 0;       // person-frames sat down or in bed
		int32 Packed = 0;    // the most wings packed at once
		int32 Laid = 0;      // the most tails laid at once
		float Fastest = 0.0f;  // cm a second, a tail's end against its owner
		float Deepest = 0.0f;  // cm into the seat or bed, once settled
		TMap<int32, float> Settled;  // seconds at rest
		bool bReady = false;
		float LastSeconds = 0.0f;  // the pose seen now was made in the frame before, over that frame's length
		// The eggs
		TMap<int32, FVector> Hips;  // against the actor, a frame ago
		float EggFastest = 0.0f;    // cm a second
		float EggSwell = 0.0f;      // cm, the most her belly's skin was lifted (EggBelly.h) ...
		float EggSwellLate = 0.0f;  // ... and what was left of it once she stands again
		int32 EggFrames = 0;        // squatting, drawn so
		int32 EggOnBed = 0;         // of them up on her own bed's mattress
		int32 EggBare = 0;          // of them with the sim's word that the trousers are off
		int32 Eggs = 0;
	};
}

void USmokeTestSubsystem::BuildRestPhases()
{
	MaxPhaseStep = 0.1f;
	const TSharedRef<FRestSmokeState> State = MakeShared<FRestSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto SimOf = [=]() { return const_cast<colony::Sim*>(Bridge()->GetSim()); };
	const auto Watch = [=, this](colony::PawnPosture Wanted)
	{
		const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
		const float Now = GetWorld()->GetDeltaSeconds();
		const float Seconds = FMath::Max(Now, State->LastSeconds);
		State->LastSeconds = Now;
		int32 Packed = 0;
		int32 Laid = 0;
		for (int32 I = 0; Pawns && State->bReady && I < State->People.Num(); ++I)
		{
			const colony::ThingView* View = Bridge()->GetCurrentSnapshot().find(State->People[I]);
			const ASimPawnActor* Actor = View ? Pawns->FindPawn(View->id) : nullptr;
			if (!Actor)
			{
				continue;
			}
			const bool bRests = View->posture == Wanted;
			State->Sat += bRests ? 1 : 0;
			float& Settled = State->Settled.FindOrAdd(I);
			Settled = bRests ? Settled + Seconds : 0.0f;
			Packed += bRests && Actor->GetWingsPacked() > 0.95f ? 1 : 0;
			TArray<FVector> Joints;
			float Into = 0.0f;
			if (!Actor->GetTailAtRest(Joints, Into))
			{
				State->Last.Remove(I);
				continue;
			}
			Laid += bRests ? 1 : 0;
			// Into bed takes the clip 6.2 s, from standing beside it on.
			if (Settled > (Wanted == colony::PawnPosture::Lie ? 7.5f : 3.0f))
			{
				State->Deepest = FMath::Max(State->Deepest, Into);
			}
			if (const TArray<FVector>* Before = State->Last.Find(I); Before && Before->Num() == Joints.Num() && Seconds > 0.004f && Seconds < 0.1f)
			{
				// Turning round, somebody takes the tail along (720 degrees a second: 10 m/s at its end). A jump is one that is a jump in
				// the world and for its owner as well.
				const FRotator Was(0.0, State->Yaw.FindRef(I), 0.0);
				const double World = FVector::Dist(Before->Last(), Joints.Last());
				const double Own = FVector::Dist(Was.UnrotateVector(Before->Last()), Actor->GetActorRotation().UnrotateVector(Joints.Last()));
				State->Fastest = FMath::Max(State->Fastest, static_cast<float>(FMath::Min(World, Own)) / Seconds);
			}
			State->Last.Add(I, Joints);
			State->Yaw.Add(I, Actor->GetActorRotation().Yaw);
		}
		State->Packed = FMath::Max(State->Packed, Packed);
		State->Laid = FMath::Max(State->Laid, Laid);
	};
	const auto Judge = [=, this](const TCHAR* Name)
	{
		PhaseNumbers.Add(TEXT("restFrames"), State->Sat);
		PhaseNumbers.Add(TEXT("wingsPacked"), State->Packed);
		PhaseNumbers.Add(TEXT("tailsLaid"), State->Laid);
		PhaseNumbers.Add(TEXT("tailFastestCmS"), State->Fastest);
		PhaseNumbers.Add(TEXT("tailDeepestCm"), State->Deepest);
		if (!State->bReady)
		{
			return;
		}
		if (State->Sat == 0 || State->Packed == 0 || State->Laid == 0)
		{
			Fail(FString::Printf(TEXT("%s: seen at rest in %d frames, %d wings packed and %d tails laid"), Name, State->Sat, State->Packed, State->Laid));
		}
		if (State->Fastest > 420.0f)
		{
			Fail(FString::Printf(TEXT("%s: a tail's end jumps, %.0f cm a second"), Name, State->Fastest));
		}
		if (State->Deepest > 3.0f)
		{
			Fail(FString::Printf(TEXT("%s: a tail lies %.1f cm in the seat or the bed"), Name, State->Deepest));
		}
		State->Sat = State->Packed = State->Laid = 0;
		State->Fastest = State->Deepest = 0.0f;
		State->Last.Reset();
		State->Settled.Reset();
	};
	/** Hurried on until somebody is at rest, in sim steps, however slow the PC draws. */
	const auto Hurry = [=](colony::PawnPosture Wanted)
	{
		const auto Rests = [&]()
		{
			for (const colony::Entity One : State->People)
			{
				const colony::ThingView* View = Bridge()->GetCurrentSnapshot().find(One);
				if (View && View->posture == Wanted)
				{
					return true;
				}
			}
			return false;
		};
		for (int32 Step = 0; Step < 6 && State->bReady && State->Sat == 0 && !Rests(); ++Step)
		{
			Bridge()->StepOnce();
		}
	};

	// 1. Three hungry people, a table, three kinds of seat and a meal each.
	FPhase Sit;
	Sit.Name = TEXT("rest_sit");
	Sit.WarmupSeconds = 6.0f;
	Sit.MeasureSeconds = 8.0f;
	Sit.PopGuardOff = TEXT("nobody is controlled");
	Sit.Setup = [=, this]()
	{
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 128;
		Options.bFlatMap = true;
		Options.Scenario = TEXT("Crashlanded");
		if (!Bridge())
		{
			Fail(TEXT("rest_sit: USimSubsystem did not start"));
			return;
		}
		Bridge()->SetWorldOrigin(FVector(-1400000.0, 300000.0, 0.0));
		if (!Bridge()->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		colony::Sim* Sim = SimOf();
		constexpr int32 T = RestSmokeTable;
		for (int32 Y = T - 14; Y <= T + 14; ++Y)
		{
			for (int32 X = T - 14; X <= T + 14; ++X)
			{
				Sim->plants().remove(colony::CellPos{X, Y, 0});
			}
		}
		Sim->setOutdoorOverride(20.0f);
		Sim->things().spawn("Table2x2", colony::CellPos{T, T, 0});
		Sim->things().spawn("DiningChair", colony::CellPos{T - 1, T, 0});
		Sim->things().spawn("Armchair", colony::CellPos{T + 2, T, 0});
		Sim->things().spawn("Stool", colony::CellPos{T, T - 1, 0});
		Sim->things().spawn("MealFine", colony::CellPos{T + 1, T + 4, 0}, 10);
		for (int32 I = 0; I < 3; ++I)
		{
			Sim->things().spawn("Bed", colony::CellPos{T - 3 + 3 * I, T + 8, 0});
		}
		entt::registry& Reg = Sim->things().registry();
		int32 Found = 0;
		for (const colony::ThingView& View : Bridge()->GetCurrentSnapshot().things)
		{
			colony::PawnLooks* Looks = Reg.try_get<colony::PawnLooks>(View.id);
			colony::Needs* Needs = Reg.try_get<colony::Needs>(View.id);
			colony::Position* At = Reg.try_get<colony::Position>(View.id);
			if (!Looks || !Needs || !At || Found >= UE_ARRAY_COUNT(RestSmokeKins))
			{
				continue;
			}
			if (const colony::Colonist* Who = Reg.try_get<colony::Colonist>(View.id); Who && Who->protagonist)
			{
				continue;  // the main character never tires: it would sit, but never go to bed
			}
			CreatorPeople::FLook Look;
			Look.Seed = 12 + Found;
			Look.bFemale = true;
			Look.Values.Add(RestSmokeKins[Found] == 0 ? TEXT("harpy") : TEXT("kin"), RestSmokeKins[Found] == 0 ? 1.0f : static_cast<float>(RestSmokeKins[Found]));
			Looks->creator = TCHAR_TO_UTF8(*CreatorPeople::Encode(Look));
			// For the sim as well: only a woman can be a harpy, and only a woman lays an egg. The three of seed 42 are men.
			Looks->female = true;
			if (colony::Colonist* Record = Reg.try_get<colony::Colonist>(View.id))
			{
				Record->female = true;
			}
			Needs->food = 0.12f;
			Needs->rest = 0.9f;
			At->x = static_cast<float>(T - 2 + 2 * Found) + 0.5f;
			At->y = static_cast<float>(T + 5) + 0.5f;
			State->People.Add(View.id);
			++Found;
		}
		Bridge()->StepOnce();
		State->bReady = Found == UE_ARRAY_COUNT(RestSmokeKins);
		if (!State->bReady)
		{
			Fail(FString::Printf(TEXT("rest_sit: only %d people to try it on"), Found));
		}
		Bridge()->SetSpeed(1);
		const FVector Middle = Bridge()->SimToWorld(T + 1.0f, T + 1.0f, 0) + FVector(0.0, 0.0, 60.0);
		const FVector Eye = Middle + FVector(-420.0, -380.0, 150.0);
		ViewFrom(Eye, (Middle - Eye).Rotation());
	};
	Sit.OnFrame = [=]()
	{
		Hurry(colony::PawnPosture::Sit);
		Watch(colony::PawnPosture::Sit);
	};
	Sit.Ready = [=]() { return !State->bReady || (State->Packed > 0 && State->Laid > 0); };
	Sit.Verify = [=]() { Judge(TEXT("rest_sit")); };
	Phases.Add(Sit);

	// 2. Tired: to bed.
	FPhase Sleep;
	Sleep.Name = TEXT("rest_sleep");
	Sleep.WarmupSeconds = 6.0f;
	Sleep.MeasureSeconds = 8.0f;
	Sleep.PopGuardOff = TEXT("nobody is controlled");
	Sleep.Setup = [=, this]()
	{
		if (!State->bReady)
		{
			return;
		}
		for (const colony::Entity One : State->People)
		{
			if (colony::Needs* Needs = SimOf()->things().registry().try_get<colony::Needs>(One))
			{
				Needs->food = 0.9f;
				Needs->rest = 0.05f;
			}
		}
		const FVector Middle = Bridge()->SimToWorld(RestSmokeTable + 0.5f, RestSmokeTable + 9.0f, 0) + FVector(0.0, 0.0, 50.0);
		const FVector Eye = Middle + FVector(-330.0, -430.0, 230.0);
		ViewFrom(Eye, (Middle - Eye).Rotation());
	};
	Sleep.OnFrame = [=]()
	{
		Hurry(colony::PawnPosture::Lie);
		Watch(colony::PawnPosture::Lie);
	};
	Sleep.Ready = [=]() { return !State->bReady || (State->Packed > 0 && State->Laid > 0); };
	Sleep.Verify = [=]() { Judge(TEXT("rest_sleep")); };
	Phases.Add(Sleep);

	// 3. An egg is due: both squat, lay it and stand up again, with no jump anywhere.
	FPhase Egg;
	Egg.Name = TEXT("rest_egg");
	Egg.WarmupSeconds = 2.0f;
	Egg.MeasureSeconds = 26.0f;
	Egg.PopGuardOff = TEXT("nobody is controlled");
	Egg.Setup = [=, this]()
	{
		if (!State->bReady)
		{
			return;
		}
		colony::Sim* Sim = SimOf();
		entt::registry& Reg = Sim->things().registry();
		const char* Lineages[] = {"Harpy", "LizardKin"};
		const int32 Who[] = {0, 1};
		for (int32 I = 0; I < 2; ++I)
		{
			const colony::Entity One = State->People[Who[I]];
			Sim->submit(colony::SetLineageCommand{One, Lineages[I]});
			if (colony::Needs* Needs = Reg.try_get<colony::Needs>(One))
			{
				Needs->food = 0.9f;
				Needs->rest = 1.0f;
			}
			colony::EggClock Clock;
			Clock.laidAt = Sim->time().seconds - 6 * colony::kSecondsPerDay;
			Clock.wokeAt = Sim->time().seconds + 60;
			Reg.emplace_or_replace<colony::EggClock>(One, Clock);
		}
		const FVector Middle = Bridge()->SimToWorld(RestSmokeTable + 0.5f, RestSmokeTable + 9.0f, 0) + FVector(0.0, 0.0, 50.0);
		const FVector Eye = Middle + FVector(-560.0, -330.0, 260.0);
		ViewFrom(Eye, (Middle - Eye).Rotation());
	};
	Egg.OnFrame = [=, this]()
	{
		const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
		const float Now = GetWorld()->GetDeltaSeconds();
		const float Seconds = FMath::Max(Now, State->LastSeconds);
		State->LastSeconds = Now;
		State->Eggs = 0;
		for (const colony::ThingView& View : Bridge()->GetCurrentSnapshot().things)
		{
			const std::string& Name = Bridge()->GetDefs()->get(View.def).defName();
			State->Eggs += Name == "EggHarpy" || Name == "EggLizardKin" ? 1 : 0;
		}
		for (int32 I = 0; Pawns && State->bReady && I < 2; ++I)
		{
			const colony::ThingView* View = Bridge()->GetCurrentSnapshot().find(State->People[I]);
			const ASimPawnActor* Actor = View ? Pawns->FindPawn(View->id) : nullptr;
			const USkeletalMeshComponent* Body = Actor ? Actor->GetMakeHumanMesh() : nullptr;
			if (!Body || Actor->GetEggWeight() <= 0.0f)
			{
				State->Hips.Remove(I);
				continue;
			}
			State->EggFrames += Actor->GetEggWeight() > 0.95f ? 1 : 0;
			State->EggBare += View->eggBare ? 1 : 0;
			const USkinStretchSubsystem* Stretch = GetWorld()->GetSubsystem<USkinStretchSubsystem>();
			const float Swell = Stretch ? Stretch->GetSwellCm(Body) : 0.0f;
			State->EggSwell = FMath::Max(State->EggSwell, Swell);
			if (View->eggPhase == static_cast<uint8>(colony::EggPhase::Dress))
			{
				State->EggSwellLate = FMath::Max(State->EggSwellLate, Swell);
			}
			State->EggOnBed += Actor->GetEggWeight() > 0.95f && View->eggBed != colony::kNoEntity && Actor->GetEggLift() > 30.0f ? 1 : 0;
			const FVector Hips = Body->GetBoneLocation(TEXT("pelvis")) - Actor->GetActorLocation();
			if (const FVector* Last = State->Hips.Find(I); Last && Seconds > 0.004f && Seconds < 0.1f)
			{
				State->EggFastest = FMath::Max(State->EggFastest, static_cast<float>(FVector::Dist(*Last, Hips)) / Seconds);
			}
			State->Hips.Add(I, Hips);
		}
	};
	Egg.Ready = [=]() { return !State->bReady || State->Eggs >= 2; };
	Egg.Verify = [=, this]()
	{
		PhaseNumbers.Add(TEXT("eggFrames"), State->EggFrames);
		PhaseNumbers.Add(TEXT("eggs"), State->Eggs);
		PhaseNumbers.Add(TEXT("eggOnBedFrames"), State->EggOnBed);
		PhaseNumbers.Add(TEXT("hipsFastestCmS"), State->EggFastest);
		if (State->bReady && (State->EggFrames == 0 || State->EggBare == 0 || State->Eggs < 2))
		{
			Fail(FString::Printf(TEXT("rest_egg: seen squatting in %d frames, undressed in %d, %d eggs"), State->EggFrames, State->EggBare, State->Eggs));
		}
		PhaseNumbers.Add(TEXT("bellySwellCm"), State->EggSwell);
		if (State->bReady && (State->EggSwell < 2.0f || State->EggSwell > 9.0f || State->EggSwellLate > 0.1f))
		{
			Fail(FString::Printf(TEXT("rest_egg: the belly swelled %.1f cm (2 to 9 wanted) and %.1f once the egg was out"), State->EggSwell, State->EggSwellLate));
		}
		if (State->bReady && State->EggFrames > 0 && State->EggOnBed == 0)
		{
			Fail(TEXT("rest_egg: nobody squatted up on her bed"));
		}
		if (State->EggFastest > 260.0f)
		{
			Fail(FString::Printf(TEXT("rest_egg: the hips jump, %.0f cm a second"), State->EggFastest));
		}
	};
	Phases.Add(Egg);
}
