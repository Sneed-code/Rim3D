// Smoke test `gaze` (docs/design/looks-between-people.md): the player stands by three colonists and watches one. It looks back with
// eyes and head, its face goes by what it thinks of the player, and it lets go when the player turns away.
#include "SmokeTest.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

#include "BodyLifeSubsystem.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/BodyLife.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Filth.h"
#include "ColonySim/Grime.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Social.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <string>
#include <vector>

namespace
{
	const FVector GazeSmokeOrigin(-700.0, 900.0, 200.0);

	struct FGazeSmokeState
	{
		colony::CellPos Home{48, 48, 0};
		colony::Entity Me = colony::kNoEntity;
		TArray<colony::Entity> Others;  // the first is the one the player watches
		TArray<TPair<FString, colony::Entity>> Races;  // one of every lineage in the data
		int32 Frames = 0;
		int32 Looking = 0;
		int32 LiveFaces = 0;
		float Head = 0.0f;
		float Feel[colony::kLookFeels] = {};

		void Begin()
		{
			Frames = Looking = LiveFaces = 0;
			Head = 0.0f;
			for (float& One : Feel)
			{
				One = 0.0f;
			}
		}
	};
}

void USmokeTestSubsystem::BuildGazePhases()
{
	MaxPhaseStep = 0.1f;  // a frozen frame must not use up a short phase
	const TSharedRef<FGazeSmokeState> State = MakeShared<FGazeSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto SimOf = [Bridge]() { return const_cast<colony::Sim*>(Bridge()->GetSim()); };
	const auto ActorOf = [this](colony::Entity Pawn) { return GetWorld()->GetSubsystem<USimPawnSubsystem>()->FindPawn(Pawn); };
	// From the player's eyes, a hand's breadth to the side: the camera's direction is where the player looks.
	const auto WatchFrom = [=, this](double Degrees)
	{
		const colony::ThingView* const Me = Bridge()->GetCurrentSnapshot().find(State->Me);
		const colony::ThingView* const Them = State->Others.Num() > 0 ? Bridge()->GetCurrentSnapshot().find(State->Others[0]) : nullptr;
		if (Me && Them)
		{
			const FVector Eye = Bridge()->SimToWorld(Me->x, Me->y, 0) + FVector(0.0, 0.0, 162.0);
			const FVector Face = Bridge()->SimToWorld(Them->x, Them->y, 0) + FVector(0.0, 0.0, 158.0);
			FRotator Ahead = (Face - Eye).Rotation();
			const FVector Side = FRotationMatrix(Ahead).GetUnitAxis(EAxis::Y) * 35.0;
			Ahead = (Face - (Eye + Side)).Rotation();
			Ahead.Yaw += Degrees;
			ViewFrom(Eye + Side, Ahead);
		}
	};
	const auto Count = [=, this]()
	{
		const UBodyLifeSubsystem* const Lively = GetWorld()->GetSubsystem<UBodyLifeSubsystem>();
		if (!Lively || State->Others.Num() == 0)
		{
			return;
		}
		const colony::Entity Who = State->Others[0];
		const colony::BodyLifePose* const Pose = Lively->GetLife().poseOf(Who);
		const ASimPawnActor* const Actor = ActorOf(Who);
		if (!Pose || !Actor)
		{
			return;
		}
		++State->Frames;
		State->Looking += Lively->GetLife().lookingAt(Who) == State->Me ? 1 : 0;
		State->LiveFaces += Actor->IsLiveFaceActive() ? 1 : 0;
		State->Head = FMath::Max(State->Head, FMath::Abs(Pose->headYaw));
		for (int32 I = 0; I < colony::kLookFeels; ++I)
		{
			State->Feel[I] = FMath::Max(State->Feel[I], Pose->feel[I]);
		}
	};
	const auto Write = [=, this](const TCHAR* Name, float WantLooking, int32 WantFeel)
	{
		const float Share = State->Frames > 0 ? static_cast<float>(State->Looking) / static_cast<float>(State->Frames) : 0.0f;
		PhaseNumbers.Add(TEXT("gazeFrames"), State->Frames);
		PhaseNumbers.Add(TEXT("gazeShare"), Share);
		PhaseNumbers.Add(TEXT("gazeHead"), State->Head);
		PhaseNumbers.Add(TEXT("gazeLiveFaces"), State->LiveFaces);
		for (int32 I = 0; I < colony::kLookFeels; ++I)
		{
			PhaseNumbers.Add(FString::Printf(TEXT("feel_%s"), UTF8_TO_TCHAR(colony::lookFeelName(static_cast<colony::LookFeel>(I)))), State->Feel[I]);
		}
		if (State->Frames == 0 || State->LiveFaces == 0 || Share < WantLooking || (WantFeel >= 0 && State->Feel[WantFeel] < 0.15f))
		{
			Notes.Add(FString::Printf(TEXT("GAZE CHECK (advisory): %s: %d frames, %d with a live face, %.0f%% looking back, feeling %.2f"), Name, State->Frames, State->LiveFaces, Share * 100.0f,
				WantFeel >= 0 ? State->Feel[WantFeel] : 0.0f));
		}
	};

	FPhase Start;
	Start.Name = TEXT("gaze_start");
	Start.WarmupSeconds = 6.0f;
	Start.MeasureSeconds = 1.0f;
	Start.Setup = [=, this]()
	{
		USimSubsystem* const B = Bridge();
		if (!B || !GetWorld()->GetSubsystem<UBodyLifeSubsystem>())
		{
			Fail(TEXT("USimSubsystem or UBodyLifeSubsystem did not start"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 96;
		Options.bFlatMap = true;
		Options.Scenario = TEXT("Crashlanded");
		B->SetWorldOrigin(GazeSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetSpeed(1);
		if (IConsoleVariable* const Hour = IConsoleManager::Get().FindConsoleVariable(TEXT("Sky.Hour")))
		{
			Hour->Set(10.0f, ECVF_SetByCode);
		}
		colony::Sim* const Sim = SimOf();
		entt::registry& Reg = Sim->things().registry();
		const colony::CellPos H = State->Home;
		for (int32 Y = H.y - 10; Y <= H.y + 10; ++Y)
		{
			for (int32 X = H.x - 10; X <= H.x + 10; ++X)
			{
				Sim->plants().remove(colony::CellPos{X, Y, 0});
			}
		}
		std::vector<colony::Entity> People;
		for (const colony::Entity Found : Reg.view<colony::Colonist>())
		{
			if (Reg.get<colony::Colonist>(Found).protagonist)
			{
				State->Me = Found;
			}
			else
			{
				People.push_back(Found);
			}
		}
		std::sort(People.begin(), People.end());
		// A pawn that has not walked faces +x: the watched one stands so that the player is before it, 35 degrees round.
		const auto Put = [&Reg](colony::Entity Pawn, float X, float Y)
		{
			colony::Position& At = Reg.get<colony::Position>(Pawn);
			At.x = X;
			At.y = Y;
			Reg.emplace_or_replace<colony::Stunned>(Pawn, colony::Stunned{1000000});  // they stand where they are
		};
		const float X0 = static_cast<float>(H.x) + 0.5f;
		const float Y0 = static_cast<float>(H.y) + 0.5f;
		for (size_t I = 0; I < 3 && I < People.size(); ++I)
		{
			Put(People[I], X0 + (I == 0 ? 0.0f : -0.6f), Y0 + (I == 0 ? 0.0f : I == 1 ? 1.8f : -1.8f));
			State->Others.Add(People[I]);
		}
		if (State->Me == colony::kNoEntity || State->Others.Num() == 0)
		{
			Fail(TEXT("gaze_start: no protagonist, or nobody to look at"));
			return;
		}
		Put(State->Me, X0 + 1.5f, Y0 + 1.0f);
		const FVector Eye = B->SimToWorld(X0 + 3.5f, Y0 + 2.6f, 0) + FVector(0.0, 0.0, 190.0);
		ViewFrom(Eye, (B->SimToWorld(X0, Y0, 0) + FVector(0.0, 0.0, 130.0) - Eye).Rotation());
	};
	Phases.Add(MoveTemp(Start));

	FPhase Watch;
	Watch.Name = TEXT("gaze_watch");
	Watch.PopGuardOff = TEXT("the test put everybody where they stand");
	Watch.WarmupSeconds = 1.0f;
	Watch.MeasureSeconds = 7.0f;
	Watch.ScreenshotAt = 2.5f;
	Watch.Setup = [=, this]()
	{
		UProtagonistSubsystem* const P = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
		if (!P || !P->EnterDirectMode(State->Me))
		{
			Fail(TEXT("gaze_watch: could not take control of the protagonist"));
			return;
		}
		// Only now: nobody remembers anything before the game's first second.
		SimOf()->social().remember(State->Others[0], State->Me, "gaze smoke", 60.0f, 5.0f);
		State->Begin();
		WatchFrom(0.0);
	};
	Watch.OnFrame = [=]()
	{
		WatchFrom(0.0);
		Count();
	};
	Watch.Verify = [=]() { Write(TEXT("a friend watched"), 0.3f, static_cast<int32>(colony::LookFeel::Warm)); };
	Phases.Add(MoveTemp(Watch));

	FPhase Away;
	Away.Name = TEXT("gaze_away");
	Away.PopGuardOff = TEXT("the test put everybody where they stand");
	Away.WarmupSeconds = 2.0f;
	Away.MeasureSeconds = 5.0f;
	Away.Setup = [=]() { WatchFrom(120.0); };
	Away.OnFrame = [=, this]()
	{
		WatchFrom(120.0);
		if (PhaseTime < 2.0f)
		{
			State->Begin();
		}
		Count();
	};
	Away.Verify = [=, this]()
	{
		Write(TEXT("turned away"), 0.0f, -1);
		if (State->Frames > 0 && State->Looking > State->Frames * 7 / 10)
		{
			Notes.Add(FString::Printf(TEXT("GAZE CHECK (advisory): turned away, and it still stares %d of %d frames"), State->Looking, State->Frames));
		}
	};
	Phases.Add(MoveTemp(Away));

	FPhase Bloody;
	Bloody.Name = TEXT("gaze_bloody");
	Bloody.PopGuardOff = TEXT("the test put everybody where they stand");
	Bloody.WarmupSeconds = 1.0f;
	Bloody.MeasureSeconds = 9.0f;
	Bloody.ScreenshotAt = 3.0f;
	Bloody.Setup = [=, this]()
	{
		colony::Sim* const Sim = SimOf();
		Sim->grime().set(State->Me, 0.0f, 0.0f, 1.0f, Sim->filth().kindIndex("Blood"), Sim->time().seconds);
		if (State->Others.Num() > 1)
		{
			State->Others.RemoveAt(0);  // the next one, who is no friend yet
		}
		State->Begin();
		WatchFrom(0.0);
	};
	Bloody.OnFrame = [=]()
	{
		WatchFrom(0.0);
		Count();
	};
	Bloody.Verify = [=]() { Write(TEXT("covered in blood"), 0.3f, static_cast<int32>(colony::LookFeel::Disgust)); };
	Phases.Add(MoveTemp(Bloody));

	// Everybody who can be a person: one woman and one man of every lineage in the data, so a race added later is looked at too.
	FPhase Races;
	Races.Name = TEXT("gaze_races");
	Races.PopGuardOff = TEXT("the test put everybody where they stand");
	Races.WarmupSeconds = 6.0f;
	Races.MeasureSeconds = 2.0f;
	Races.ScreenshotAt = 1.0f;
	Races.Setup = [=, this]()
	{
		colony::Sim* const Sim = SimOf();
		entt::registry& Reg = Sim->things().registry();
		int32 Place = 0;
		for (const colony::DefId Id : Sim->defs().idsOfKind("Lineages"))
		{
			const std::string Lineage = Sim->defs().get(Id).defName();
			for (const bool bFemale : {true, false})
			{
				if (!bFemale && Sim->defs().get(Id).flag("womenOnly"))
				{
					continue;
				}
				const colony::CellPos At{State->Home.x - 8 + Place % 12, State->Home.y + 4 + Place / 12 * 2, 0};
				++Place;
				colony::PawnLooks Looks;
				std::string Error;
				const colony::Entity Who = Sim->things().spawn("Human", At);
				if (Who == colony::kNoEntity || !colony::generateLooks(Sim->defs(), 7, bFemale, Lineage, Looks, Error))
				{
					Notes.Add(FString::Printf(TEXT("GAZE CHECK (advisory): no %s could be made: %s"), UTF8_TO_TCHAR(Lineage.c_str()), UTF8_TO_TCHAR(Error.c_str())));
					continue;
				}
				Reg.emplace_or_replace<colony::PawnLooks>(Who, std::move(Looks));
				Reg.emplace_or_replace<colony::Stunned>(Who, colony::Stunned{1000000});
				Bridge()->Submit(colony::SetLineageCommand{Who, Lineage});
				State->Races.Emplace(FString(UTF8_TO_TCHAR(Lineage.c_str())) + (bFemale ? TEXT(" woman") : TEXT(" man")), Who);
			}
		}
		const FVector Middle = Bridge()->SimToWorld(static_cast<float>(State->Home.x) - 2.0f, static_cast<float>(State->Home.y) + 6.0f, 0) + FVector(0.0, 0.0, 140.0);
		const FVector Eye = Bridge()->SimToWorld(static_cast<float>(State->Home.x) + 7.0f, static_cast<float>(State->Home.y) + 6.0f, 0) + FVector(0.0, 0.0, 240.0);
		ViewFrom(Eye, (Middle - Eye).Rotation());
	};
	Races.Ready = [=]()
	{
		for (const TPair<FString, colony::Entity>& One : State->Races)
		{
			const ASimPawnActor* const Actor = ActorOf(One.Value);
			if (!Actor || !Actor->GetMakeHumanMesh() || !Actor->GetMakeHumanMesh()->GetSkeletalMeshAsset())
			{
				return false;
			}
		}
		return true;
	};
	Races.Verify = [=, this]()
	{
		int32 Whole = 0;
		for (const TPair<FString, colony::Entity>& One : State->Races)
		{
			const ASimPawnActor* const Actor = ActorOf(One.Value);
			const TArray<FString> Missing = Actor ? Actor->MissingFeelings() : TArray<FString>{TEXT("a body")};
			Whole += Missing.Num() == 0 ? 1 : 0;
			if (Missing.Num() > 0)
			{
				Notes.Add(FString::Printf(TEXT("GAZE CHECK (advisory): the face of a %s can't show: %s"), *One.Key, *FString::Join(Missing, TEXT(", "))));
			}
		}
		PhaseNumbers.Add(TEXT("gazeRaces"), State->Races.Num());
		PhaseNumbers.Add(TEXT("gazeRacesWhole"), Whole);
		if (State->Races.Num() == 0)
		{
			Notes.Add(TEXT("GAZE CHECK (advisory): nobody of any race stood there"));
		}
	};
	Phases.Add(MoveTemp(Races));
}
