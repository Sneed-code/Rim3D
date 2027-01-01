// Smoke test `scenes` (docs/design/scenes.md): the player of story scenes, whatever scene there is. A thing that names a scene is
// used and the scene starts by itself; the game stands still, the camera is the scene's, a line is said; the menu makes it wait;
// Space held skips it; and it runs out at its end. Nothing here knows what the scene is about.
#include "SmokeTest.h"

#include "ColonyHudSubsystem.h"
#include "FilmSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Film.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"

#include <string>
#include <vector>

namespace
{
	const FVector ScenesSmokeOrigin(-1320000.0, 300000.0, 0.0);
	constexpr int32 ScenesSmokeRoom = 60;  // the corner of the room, 11 x 11 cells with its walls

	struct FScenesSmokeState
	{
		std::string Scene;
		std::string Prop;                // the thing that starts it; empty if no building names a scene
		colony::Entity Thing = colony::kNoEntity;
		colony::Film Film;
		float LineAt = -1.0f;            // when the first line is said
		int64 Clock = 0;
		int32 Finished = 0;
		float Seconds = 0.0f;
		bool bReady = false;
	};

	void ScenesSmokeSpace(UWorld* World, bool bDown)
	{
		APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0);
		if (PC && PC->IsInputKeyDown(EKeys::SpaceBar) != bDown)
		{
			PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::SpaceBar, bDown ? IE_Pressed : IE_Released, bDown ? 1.0f : 0.0f));
		}
	}
}

void USmokeTestSubsystem::BuildScenesPhases()
{
	MaxPhaseStep = 0.1f;  // a frozen frame must not use up a short phase
	const TSharedRef<FScenesSmokeState> State = MakeShared<FScenesSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto SimOf = [=]() { return const_cast<colony::Sim*>(Bridge()->GetSim()); };
	const auto Film = [this]() { return GetWorld()->GetSubsystem<UFilmSubsystem>(); };
	const auto Hud = [this]() { return GetWorld()->GetSubsystem<UColonyHudSubsystem>(); };
	const auto Prot = [this]() { return GetWorld()->GetSubsystem<UProtagonistSubsystem>(); };
	const auto AddPhase = [=, this](const TCHAR* Name, TFunction<void()> Setup, TFunction<void()> Check, TFunction<bool()> Ready)
	{
		FPhase Phase;
		Phase.Name = Name;
		Phase.WarmupSeconds = 1.0f;
		Phase.MeasureSeconds = 1.0f;
		Phase.Setup = [=]()
		{
			if (State->bReady)
			{
				Setup();
			}
		};
		Phase.Verify = [=]()
		{
			if (State->bReady)
			{
				Check();
			}
		};
		Phase.Ready = [=]() { return !State->bReady || Ready(); };
		Phases.Add(MoveTemp(Phase));
	};

	// 1. A walled room with the thing in it and the main character in front, in hand.
	FPhase Room;
	Room.Name = TEXT("scenes_room");
	Room.WarmupSeconds = 4.0f;
	Room.MeasureSeconds = 1.0f;
	Room.Setup = [=, this]()
	{
		if (!Bridge() || !Film() || !Hud() || !Prot())
		{
			Fail(TEXT("scenes_room: a subsystem did not start"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 128;
		Options.bFlatMap = true;
		Options.Scenario = TEXT("Crashlanded");
		Bridge()->SetWorldOrigin(ScenesSmokeOrigin);
		if (!Bridge()->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		Bridge()->SetSpeed(0);
		colony::Sim* Sim = SimOf();
		const colony::DefDatabase& Defs = Sim->defs();
		for (const colony::DefId Id : Defs.idsOfKind("Things"))
		{
			const colony::Def& One = Defs.get(Id);
			const std::string Scene = One.text("use.scene");
			if (!Scene.empty() && One.text("category") == "Building" && Defs.find("Scenes", Scene))
			{
				State->Scene = Scene;
				State->Prop = One.defName();
				break;
			}
		}
		if (State->Scene.empty())
		{
			if (const std::vector<colony::DefId> Scenes = Defs.idsOfKind("Scenes"); !Scenes.empty())
			{
				State->Scene = Defs.get(Scenes.front()).defName();
			}
			Notes.Add(TEXT("scenes: no building starts a scene, so a table stands in and the scene is started by name"));
		}
		if (State->Scene.empty())
		{
			Fail(TEXT("scenes_room: there is no scene to play (data/defs/Scenes)"));
			return;
		}
		constexpr int32 R = ScenesSmokeRoom;
		for (int32 Y = R - 2; Y <= R + 12; ++Y)
		{
			for (int32 X = R - 2; X <= R + 12; ++X)
			{
				Sim->plants().remove(colony::CellPos{X, Y, 0});
			}
		}
		for (int32 I = 0; I <= 10; ++I)
		{
			Sim->things().spawn("Wall", colony::CellPos{R + I, R, 0});
			Sim->things().spawn("Wall", colony::CellPos{R + I, R + 10, 0});
			if (I > 0 && I < 10)
			{
				Sim->things().spawn("Wall", colony::CellPos{R, R + I, 0});
				Sim->things().spawn("Wall", colony::CellPos{R + 10, R + I, 0});
			}
		}
		State->Thing = Sim->things().spawn(State->Prop.empty() ? std::string("Table2x2") : State->Prop, colony::CellPos{R + 4, R + 6, 0});
		const colony::Entity Me = Prot()->FindProtagonist();
		colony::Position* At = Me == colony::kNoEntity ? nullptr : Sim->things().registry().try_get<colony::Position>(Me);
		if (State->Thing == colony::kNoEntity || !At)
		{
			Fail(TEXT("scenes_room: the scene's thing or the main character is missing"));
			return;
		}
		At->x = R + 5.0f;
		At->y = R + 3.5f;
		Bridge()->StepOnce();
		State->Film = colony::readFilm(*Defs.find("Scenes", State->Scene));
		for (const colony::FilmShot& Shot : State->Film.shots)
		{
			if (State->LineAt < 0.0f && !Shot.lines.empty())
			{
				State->LineAt = Shot.start + Shot.lines.front().at;
			}
		}
		for (const std::string& Problem : colony::filmProblems(State->Film))
		{
			Fail(FString::Printf(TEXT("scenes_room: %s: %s"), UTF8_TO_TCHAR(State->Scene.c_str()), UTF8_TO_TCHAR(Problem.c_str())));
		}
		if (!Prot()->EnterDirectMode(Me))
		{
			Fail(TEXT("scenes_room: the main character can't be taken in hand"));
			return;
		}
		State->bReady = true;
	};
	Phases.Add(MoveTemp(Room));

	// 2. The thing is used: the scene comes up by itself, and the game stands still under it, though it ran before.
	AddPhase(TEXT("scenes_start"), [=, this]()
	{
		Bridge()->SetSpeed(1);
		if (State->Prop.empty())
		{
			Film()->Play(UTF8_TO_TCHAR(State->Scene.c_str()), State->Thing, Prot()->GetControlled());
			return;
		}
		colony::Event Used;
		Used.type = colony::EventType::SiteThingUsed;
		Used.thing = State->Thing;
		Used.target = Prot()->GetControlled();
		Bridge()->OnSimEvent.Broadcast(Used);
	}, [=, this]()
	{
		if (!Film()->IsPlaying() || !UFilmSubsystem::IsFilming(GetWorld()))
		{
			Fail(TEXT("scenes_start: using the thing did not start its scene"));
			State->bReady = false;  // nothing below can work
			return;
		}
		const APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0);
		if (!PC || PC->GetViewTarget() == PC->GetPawn())
		{
			Fail(TEXT("scenes_start: the picture is still the player's own, not the scene's camera"));
		}
		if (Bridge()->GetSpeed() != 0)
		{
			Fail(TEXT("scenes_start: the game runs on under the scene"));
		}
		int32 Models = 0;
		for (const colony::FilmPart& Part : State->Film.parts)
		{
			Models += LoadObject<UStaticMesh>(nullptr, UTF8_TO_TCHAR(Part.mesh.c_str()), nullptr, LOAD_NoWarn | LOAD_Quiet) ? 1 : 0;
		}
		const int32 Parts = static_cast<int32>(State->Film.parts.size());
		if (Models < Parts)
		{
			Notes.Add(FString::Printf(TEXT("scenes: %d of its %d moving parts have no model (the codex-art step), the thing itself stands in"), Parts - Models, Parts));
		}
		else if (Film()->GetPartsDrawn() != Parts)
		{
			Fail(FString::Printf(TEXT("scenes_start: %d of %d moving parts are drawn"), Film()->GetPartsDrawn(), Parts));
		}
	}, [=]() { return Film()->IsPlaying(); });

	// 3. On to the first line: it is said, and the game's clock hasn't moved.
	AddPhase(TEXT("scenes_line"), [=]()
	{
		State->Clock = Bridge()->GetSim()->time().seconds;
		if (State->LineAt >= 0.0f)
		{
			Film()->Seek(FMath::Max(0.0f, State->LineAt - 0.1f));
		}
	}, [=, this]()
	{
		if (State->LineAt >= 0.0f && Film()->GetLinesShown() == 0)
		{
			Fail(TEXT("scenes_line: its first line was not shown"));
		}
		if (Bridge()->GetSim()->time().seconds != State->Clock)
		{
			Fail(TEXT("scenes_line: the game's clock went on under the scene"));
		}
	}, [=]() { return State->LineAt < 0.0f || Film()->GetLinesShown() > 0; });

	// 4. The menu over it: the scene waits.
	AddPhase(TEXT("scenes_menu"), [=]()
	{
		Hud()->SetGameMenuOpen(true);
		State->Seconds = Film()->GetSeconds();
	}, [=, this]()
	{
		if (!Film()->IsPlaying() || Film()->GetSeconds() - State->Seconds > 0.25f)
		{
			Fail(TEXT("scenes_menu: the scene did not wait under the menu"));
		}
		Hud()->SetGameMenuOpen(false);
	}, []() { return true; });

	// 5. Space held skips it, and the view is the player's own again.
	AddPhase(TEXT("scenes_skip"), [=]() { State->Finished = Film()->GetFinished(); }, [=, this]()
	{
		ScenesSmokeSpace(GetWorld(), false);
		if (Film()->IsPlaying() || Film()->GetFinished() == State->Finished)
		{
			Fail(TEXT("scenes_skip: Space held does not skip the scene"));
			Film()->Skip();
			return;
		}
		if (!Prot()->IsDirectMode() || UFilmSubsystem::IsFilming(GetWorld()))
		{
			Fail(TEXT("scenes_skip: the main character is not in hand again after the scene"));
		}
	}, [=]() { return !Film()->IsPlaying(); });
	Phases.Last().OnFrame = [=, this]()
	{
		if (State->bReady)
		{
			ScenesSmokeSpace(GetWorld(), Film()->IsPlaying());
		}
	};

	// 6. Again, from a paused game, and this time to its end.
	AddPhase(TEXT("scenes_end"), [=, this]()
	{
		Bridge()->SetSpeed(0);
		State->Finished = Film()->GetFinished();
		if (!Film()->Play(UTF8_TO_TCHAR(State->Scene.c_str()), State->Thing, Prot()->GetControlled()))
		{
			Fail(TEXT("scenes_end: the scene does not play a second time"));
			return;
		}
		Film()->Seek(Film()->GetLength() - 0.6f);
	}, [=, this]()
	{
		if (Film()->IsPlaying() || Film()->GetFinished() == State->Finished)
		{
			Fail(TEXT("scenes_end: the scene does not end at its end"));
			return;
		}
		if (!Prot()->IsDirectMode() || Film()->GetPartsDrawn() != 0)
		{
			Fail(TEXT("scenes_end: something of the scene stayed behind"));
		}
	}, [=]() { return !Film()->IsPlaying(); });

	// 7. A scene that belongs to no thing: it plays where she stands, and what she holds in it hangs from her hand.
	AddPhase(TEXT("scenes_held"), [=, this]()
	{
		const colony::Def* Def = Bridge()->GetSim()->defs().find("Scenes", "TheChip");
		if (!Def)
		{
			Fail(TEXT("scenes_held: there is no scene TheChip"));
			State->bReady = false;
			return;
		}
		State->Film = colony::readFilm(*Def);
		State->Finished = Film()->GetFinished();
		if (!Film()->Play(TEXT("TheChip"), colony::kNoEntity, Prot()->GetControlled()))
		{
			Fail(TEXT("scenes_held: the scene does not play without a thing"));
			State->bReady = false;
		}
	}, [=, this]()
	{
		if (!Film()->IsPlaying() || !UFilmSubsystem::HandsFull(GetWorld(), Prot()->GetControlled()))
		{
			Fail(TEXT("scenes_held: the scene is not playing, or she still has her weapon in hand"));
		}
		int32 Models = 0;
		for (const colony::FilmPart& Part : State->Film.parts)
		{
			Models += LoadObject<UStaticMesh>(nullptr, UTF8_TO_TCHAR(Part.mesh.c_str()), nullptr, LOAD_NoWarn | LOAD_Quiet) ? 1 : 0;
		}
		if (Film()->GetPartsDrawn() != Models)
		{
			Fail(FString::Printf(TEXT("scenes_held: %d of %d things she holds are drawn"), Film()->GetPartsDrawn(), Models));
		}
		Film()->Skip();
		if (UFilmSubsystem::HandsFull(GetWorld(), Prot()->GetControlled()) || !Prot()->IsDirectMode())
		{
			Fail(TEXT("scenes_held: her hands are still full after the scene"));
		}
	}, [=]() { return Film()->IsPlaying(); });

	// 8. A talk films itself (docs/design/scenes.md "Talks"): the sim puts two of the colony face to face, she walks in, and every
	// shot shows the face it is for. New: it only writes down what it finds (docs/setup/record-only-checks.md).
	struct FScenesTalk
	{
		int32 Frames = 0;
		int32 Hidden = 0;
		double Walked = 0.0;
		FVector2D Last = FVector2D::ZeroVector;
		bool bAsked = false;
	};
	const TSharedRef<FScenesTalk> Talk = MakeShared<FScenesTalk>();
	AddPhase(TEXT("scenes_talk"), [=, this]()
	{
		colony::Sim* Sim = SimOf();
		const colony::Entity Me = Prot()->GetControlled();
		auto& Reg = Sim->things().registry();
		colony::Entity Other = colony::kNoEntity;
		for (const auto [Who, Person, At] : Reg.view<const colony::Colonist, colony::Position>().each())
		{
			if (Who != Me && Other == colony::kNoEntity)
			{
				Other = Who;
				At.x = ScenesSmokeRoom + 3.5f;
				At.y = ScenesSmokeRoom + 2.5f;
			}
		}
		if (Other == colony::kNoEntity)
		{
			Notes.Add(TEXT("TALK CHECK (advisory): there is nobody to talk to"));
			return;
		}
		colony::QuestCommand Command;
		Command.action = "talk";
		Command.quest = entt::to_integral(Other);
		Command.kind = "TalkTrial";
		Bridge()->Submit(Command);
		Bridge()->StepOnce();
		State->Finished = Film()->GetFinished();
		Talk->bAsked = true;
	}, [=, this]()
	{
		Notes.Add(FString::Printf(TEXT("TALK CHECK (advisory): %d people, planned in %.0f ms, %d shots without a clear view, %d of %d frames with the face hidden, walked %.2f m, %.1f of %.1f s"),
			Film()->GetCast(), Film()->GetPlanMs(), Film()->GetUnsure(), Talk->Hidden, Talk->Frames, Talk->Walked, Film()->GetSeconds(), Film()->GetLength()));
		if (Film()->IsPlaying())
		{
			Film()->Skip();
		}
		if (!Prot()->IsDirectMode() || Film()->HasBody())
		{
			Notes.Add(TEXT("TALK CHECK (advisory): the main character is not in hand again after the talk"));
		}
	}, [=]() { return !Talk->bAsked || Film()->GetFinished() > State->Finished; });
	Phases.Last().OnFrame = [=]()
	{
		if (!State->bReady || !Talk->bAsked || !Film()->IsPlaying() || !Film()->IsTalk())
		{
			return;
		}
		++Talk->Frames;
		Talk->Hidden += Film()->SeesItsFace() ? 0 : 1;
		if (const colony::Position* At = SimOf()->things().registry().try_get<colony::Position>(Prot()->GetControlled()))
		{
			const FVector2D Here(At->x, At->y);
			Talk->Walked += Talk->Last.IsZero() ? 0.0 : FVector2D::Distance(Here, Talk->Last);
			Talk->Last = Here;
		}
	};
}
