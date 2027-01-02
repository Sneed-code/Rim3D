// Smoke test `smoking` (docs/design/smoking.md): three colonists are told to take a joint, a beer and some flake. Each goes to a place
// for it, plays a movement with the thing in the hand, the thing meets the lips when the film says so, breath comes out of the smoker
// and hangs in the air. What is new here is only written down (docs/setup/record-only-checks.md).
#include "SmokeTest.h"

#include "FaceHold.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"
#include "SkySubsystem.h"
#include "SmokingSubsystem.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Exhale.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/WorkMotions.h"

#include "Engine/World.h"

namespace
{
	const FVector SmokingSmokeOrigin(3100000.0, -1900000.0, 0.0);
	const char* const SmokingSmokeDrugs[] = {"SmokeleafJoint", "Beer", "Flake"};
	constexpr int32 SmokingSmokeCount = 3;
	constexpr double SmokingSmokeReachCm = 2.0;  // the thing may be this far off the lips at the draw

	struct FSmokingSmokeState
	{
		colony::Entity People[SmokingSmokeCount] = {colony::kNoEntity, colony::kNoEntity, colony::kNoEntity};
		bool bMoved[SmokingSmokeCount] = {false, false, false};    // played a movement with the thing in the hand
		double Nearest[SmokingSmokeCount] = {1.0e6, 1.0e6, 1.0e6};  // the thing's end from where it should meet the face (cm)
		int32 Puffs = 0;
		int32 Embers = 0;
		float Oldest = 0.0f;
	};
}

void USmokeTestSubsystem::BuildSmokingPhases()
{
	MaxPhaseStep = 0.1f;  // a frozen frame must not use up a short phase
	const TSharedRef<FSmokingSmokeState> State = MakeShared<FSmokingSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Pawns = [this]() { return GetWorld()->GetSubsystem<USimPawnSubsystem>(); };
	const auto Smoking = [this]() { return GetWorld()->GetSubsystem<USmokingSubsystem>(); };
	const auto Look = [=, this](int32 Who, double Away)
	{
		if (const ASimPawnActor* Actor = Pawns()->FindPawn(State->People[Who]))
		{
			const FVector At = Actor->GetActorLocation();
			const FVector Eye = At + Actor->GetActorForwardVector() * Away + Actor->GetActorRightVector() * (-0.7 * Away) + FVector(0.0, 0.0, 165.0);
			ViewFrom(Eye, (At + FVector(0.0, 0.0, 130.0) - Eye).Rotation());
		}
	};
	const auto Watch = [=]()
	{
		const FSmokingStats& Now = Smoking()->GetStats();
		State->Puffs = FMath::Max(State->Puffs, Now.Puffs);
		State->Embers = FMath::Max(State->Embers, Now.Embers);
		State->Oldest = FMath::Max(State->Oldest, Now.Oldest);
		const colony::MotionBook& Book = Pawns()->GetMotionBook();
		for (int32 I = 0; I < SmokingSmokeCount; ++I)
		{
			const ASimPawnActor* Actor = Pawns()->FindPawn(State->People[I]);
			if (!Actor)
			{
				continue;
			}
			const colony::MotionTrack::Frame& Frame = Actor->GetMotionTrack().now();
			const colony::ThingView* View = Bridge()->GetCurrentSnapshot().find(State->People[I]);
			if (!View || View->motion < 0 || !View->motionTool || Frame.take < 0 || static_cast<size_t>(Frame.take) >= Book.takes.size())
			{
				continue;
			}
			State->bMoved[I] = true;
			const colony::MotionTake& Take = Book.takes[static_cast<size_t>(Frame.take)];
			const colony::WorkMotion* Row = Book.find(Bridge()->GetCurrentSnapshot().motions[static_cast<size_t>(View->motion)].def);
			FaceHold::FThing Small;
			FaceHold::FPlaced Placed;
			const float Near = colony::exhale::atLips(Take.draws, Frame.time, Take.seconds, Take.loop, colony::exhale::kToLipsSeconds);
			if (Row && Take.lights.to <= 0.0f && Near >= 1.0f && FaceHold::Of(Bridge()->GetDefs().get(), FaceHold::RowFor(Bridge()->GetDefs().get(), FaceHold::ToolOf(*Row, Take), static_cast<uint32>(entt::to_integral(State->People[I]))), Small) && FaceHold::Place(*Actor, Small, Near, Placed))
			{
				State->Nearest[I] = FMath::Min(State->Nearest[I], FVector::Dist(Placed.Meets, Placed.Goal));
			}
		}
	};

	FPhase Start;
	Start.Name = TEXT("smoking_start");
	Start.WarmupSeconds = 2.0f;
	Start.MeasureSeconds = 0.5f;
	Start.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !Pawns() || !Smoking())
		{
			Fail(TEXT("USimSubsystem, USimPawnSubsystem or USmokingSubsystem did not start"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 128;
		Options.bFlatMap = true;
		Options.Scenario = TEXT("Crashlanded");
		B->SetWorldOrigin(SmokingSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetSpeed(1);
		if (USkySubsystem* Sky = GetWorld()->GetSubsystem<USkySubsystem>())
		{
			Sky->SetHourOverride(16.0f);
		}
		int32 Found = 0;
		for (const colony::ThingView& Thing : B->GetCurrentSnapshot().things)
		{
			if (Found < SmokingSmokeCount && Thing.category == colony::ThingCategory::Pawn && B->GetSim()->colonistOf(Thing.id))
			{
				State->People[Found++] = Thing.id;
			}
		}
		if (Found < SmokingSmokeCount)
		{
			Fail(TEXT("smoking_start: fewer than three colonists"));
			return;
		}
		colony::Things& Things = const_cast<colony::Sim*>(B->GetSim())->things();
		for (int32 I = 0; I < SmokingSmokeCount; ++I)
		{
			const colony::CellPos At = colony::cellOf(Things.registry().get<colony::Position>(State->People[I]));
			B->Submit(colony::TakeDrugCommand{State->People[I], Things.spawn(SmokingSmokeDrugs[I], colony::CellPos{At.x + 1, At.y, At.level})});
		}
	};
	Start.Verify = []() {};
	Phases.Add(MoveTemp(Start));

	for (int32 Who = 0; Who < SmokingSmokeCount; ++Who)
	{
		static const TCHAR* const Names[] = {TEXT("smoking_joint"), TEXT("smoking_beer"), TEXT("smoking_flake")};
		FPhase Phase;
		Phase.Name = Names[Who];
		Phase.WarmupSeconds = Who == 0 ? 4.0f : 1.0f;
		Phase.MeasureSeconds = Who == 0 ? 18.0f : 5.0f;
		Phase.ScreenshotAt = Who == 0 ? 9.5f : 2.0f;
		Phase.Setup = [=]()
		{
			if (Who > 0)
			{
				// Once more: the first one may be long gone.
				colony::Things& Things = const_cast<colony::Sim*>(Bridge()->GetSim())->things();
				const colony::CellPos At = colony::cellOf(Things.registry().get<colony::Position>(State->People[Who]));
				Bridge()->Submit(colony::TakeDrugCommand{State->People[Who], Things.spawn(SmokingSmokeDrugs[Who], colony::CellPos{At.x + 1, At.y, At.level})});
			}
			State->bMoved[Who] = false;
		};
		Phase.OnFrame = [=]()
		{
			Watch();
			Look(Who, 190.0);
		};
		Phase.Ready = [=]() { return State->bMoved[Who]; };
		Phase.Verify = [=, this]()
		{
			const double Off = State->Nearest[Who];
			if (Off < 1.0e5)
			{
				PhaseNumbers.Add(TEXT("smokingOffLipsCm"), Off);
			}
			if (!State->bMoved[Who])
			{
				Notes.Add(FString::Printf(TEXT("SMOKING CHECK (advisory): %s: no movement with the thing in the hand"), Names[Who]));
			}
			else if (Off > SmokingSmokeReachCm && Off < 1.0e5)
			{
				Notes.Add(FString::Printf(TEXT("SMOKING CHECK (advisory): %s: %.1f cm off the face at the draw"), Names[Who], Off));
			}
			if (Who > 0)
			{
				return;
			}
			const int32 Breaths = Smoking()->GetStats().Breaths;
			PhaseNumbers.Add(TEXT("smokingBreaths"), Breaths);
			PhaseNumbers.Add(TEXT("smokingPuffs"), State->Puffs);
			PhaseNumbers.Add(TEXT("smokingEmbers"), State->Embers);
			PhaseNumbers.Add(TEXT("smokingHungSeconds"), State->Oldest);
			if (Breaths < 1 || State->Puffs < 10 || State->Embers < 1 || State->Oldest < 2.0f)
			{
				Notes.Add(FString::Printf(TEXT("SMOKING CHECK (advisory): %d breaths, %d puffs, %d embers, the oldest hung %.1f s (art step breath-art made?)"), Breaths, State->Puffs, State->Embers, State->Oldest));
			}
		};
		Phases.Add(MoveTemp(Phase));
	}
}
