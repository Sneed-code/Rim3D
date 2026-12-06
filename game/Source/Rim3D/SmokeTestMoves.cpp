// Smoke test `moves` (sneed 2026-11-29, docs/design/parkour.md "More moves", take-cover.md, pawns.md "Everyday motions"):
// every new clip is there (art step mixamo-motions); the protagonist sprints and slides into a wall (stopping short of
// it), takes cover at it, edges along it and leans out to aim, then climbs onto a wall and walks off its far edge into a
// hang. Every frame the hips are followed in the world, so a pop shows as a number, with a picture of each move.
#include "SmokeTest.h"

#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "HAL/IConsoleManager.h"

#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/TakeCover.h"

namespace
{
	const FVector MovesSmokeOrigin(-1950000.0, 0.0, 0.0);

	struct FMovesSmokeState
	{
		colony::Entity Me = colony::kNoEntity;
		FVector LastPelvis = FVector::ZeroVector;
		FVector LastActor = FVector::ZeroVector;
		FVector LastTraverseOffset = FVector::ZeroVector;
		FVector LastLoopOffset = FVector::ZeroVector;
		float HangBegan = -1.0f;
		bool bHavePelvis = false;
		double MaxPelvisStep = 0.0;
		FString MaxStepWhat;
		float Age = 0.0f;
		int32 Stage = 0;
		double WallX = 0.0;          // the wall's near face (sim metres) for the slide
		double MostX = -1.0e9;       // the furthest the body got toward it
		uint64 SlideCommandId = 0;
		double SlideAskedAtX = 0.0;
		FString SlideRefusal;
		double SlideFrom = 0.0;      // the sim's slide, start and end x
		double SlideTo = 0.0;
		uint64 SlidesAtStart = 0;
		uint64 HangsAtStart = 0;
		uint64 CoverAtStart = 0;
		uint64 PeeksAtStart = 0;
		TSet<FString> LoopsSeen;

		void Reset()
		{
			bHavePelvis = false;
			MaxPelvisStep = 0.0;
			MaxStepWhat.Reset();
			Age = 0.0f;
			Stage = 0;
			MostX = -1.0e9;
			LoopsSeen.Reset();
			SlideCommandId = 0;
			SlideRefusal.Reset();
			HangBegan = -1.0f;
		}
	};

	/** Every clip the new moves and everyday motions play (category, name), checked once. */
	const TCHAR* const MovesSmokeClips[][2] = {
		{TEXT("Traversal"), TEXT("DiagonalWallRun")}, {TEXT("Traversal"), TEXT("RunningSlide")}, {TEXT("Traversal"), TEXT("ChangeDirection")},
		{TEXT("Traversal"), TEXT("DropToFreehang")}, {TEXT("Traversal"), TEXT("BracedHangToCrouch")}, {TEXT("Traversal"), TEXT("FreehangClimb")},
		{TEXT("Traversal"), TEXT("ClimbingDownWall")}, {TEXT("Traversal"), TEXT("BracedHang")}, {TEXT("Traversal"), TEXT("HangingIdle")},
		{TEXT("Traversal"), TEXT("LeftShimmy")}, {TEXT("Traversal"), TEXT("RightShimmy")}, {TEXT("Traversal"), TEXT("ClimbingLadder")},
		{TEXT("Traversal"), TEXT("WalkingUpTheStairs")}, {TEXT("Traversal"), TEXT("RunningUpStairs")}, {TEXT("Traversal"), TEXT("DescendingStairs")},
		{TEXT("Social"), TEXT("SittingTalking")}, {TEXT("Social"), TEXT("Beckoning")}, {TEXT("Social"), TEXT("BlowAKiss")},
		{TEXT("Social"), TEXT("AngryGesture")}, {TEXT("Social"), TEXT("Kiss")}, {TEXT("Dance"), TEXT("BellyDance")},
		{TEXT("Dance"), TEXT("CatwalkWalkForward")}, {TEXT("Dance"), TEXT("ChickenDance")}, {TEXT("Sick"), TEXT("LayingSeizure")},
		{TEXT("Sick"), TEXT("LayingSevereCough")}, {TEXT("Idle"), TEXT("Yawn")}, {TEXT("Idle"), TEXT("SwattingBugs")},
		{TEXT("Farming"), TEXT("FarmingPlantAPlant")}, {TEXT("Farming"), TEXT("FarmingPullPlant")}, {TEXT("Farming"), TEXT("FarmingPickFruit")},
		{TEXT("Cover"), TEXT("CoverIdle")}, {TEXT("ActionAdventure"), TEXT("ActionAdventureStandToCover")},
		{TEXT("ActionAdventure"), TEXT("ActionAdventureRightCoverSneak")},
	};
}

void USmokeTestSubsystem::BuildMovesPhases()
{
	const TSharedRef<FMovesSmokeState> State = MakeShared<FMovesSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Prot = [this]() { return GetWorld()->GetSubsystem<UProtagonistSubsystem>(); };
	const auto Pawns = [this]() { return GetWorld()->GetSubsystem<USimPawnSubsystem>(); };
	const auto Actor = [=]() -> ASimPawnActor* { return Pawns() ? Pawns()->FindPawn(State->Me) : nullptr; };
	const auto Me = [=]() -> const colony::ThingView* { return Bridge() ? Bridge()->GetCurrentSnapshot().find(State->Me) : nullptr; };

	// A wall Ahead cells along +X from the body, 2 * HalfWidth + 1 long; the body faces it.
	const auto Wall = [=](int32 Ahead, int32 HalfWidth) -> double
	{
		USimSubsystem* B = Bridge();
		AProtagonistPawn* Body = Prot() ? Prot()->GetBody() : nullptr;
		if (!B || !Body)
		{
			return 0.0;
		}
		const FVector2D At = Body->GetSimPosition();
		const int32 X = FMath::FloorToInt32(At.X) + Ahead;
		for (int32 Y = FMath::FloorToInt32(At.Y) - HalfWidth; Y <= FMath::FloorToInt32(At.Y) + HalfWidth; ++Y)
		{
			B->Submit(colony::SpawnThingCommand{std::string("Wall"), colony::CellPos{X, Y, 0}});
		}
		Body->Look(FRotator::NormalizeAxis(0.0f - Body->GetYaw()), -10.0f - Body->GetPitch());
		Body->SnapCamera();
		return static_cast<double>(X);
	};

	const auto Watch = [=, this]()
	{
		ASimPawnActor* A = Actor();
		const colony::ThingView* V = Me();
		if (!A || !A->GetBody() || !V)
		{
			return;
		}
		State->Age += GetWorld()->GetDeltaSeconds();
		State->MostX = FMath::Max(State->MostX, static_cast<double>(V->x));
		const FString Loop = A->GetMoveLoopName();
		if (!Loop.IsEmpty())
		{
			State->LoopsSeen.Add(Loop);
		}
		if (V->hang.on && State->HangBegan < 0.0f)
		{
			State->HangBegan = State->Age;
		}
		const FVector Pelvis = A->GetBody()->GetSocketLocation(TEXT("pelvis"));
		if (State->bHavePelvis)
		{
			const double Step = FVector::Dist(Pelvis, State->LastPelvis);
			if (Step > State->MaxPelvisStep)
			{
				State->MaxPelvisStep = Step;
				State->MaxStepWhat = FString::Printf(TEXT("%.2f s in: traverse %d, hang %d, cover %d (peek %d), loop '%s'; actor moved %s; ")
					TEXT("traverse offset %s (was %s), loop offset %s (was %s); sim z %.2f; hang began %.2f s"), State->Age,
					static_cast<int32>(V->traverse.kind), V->hang.on ? 1 : 0, V->cover.on ? 1 : 0, static_cast<int32>(V->cover.peek), *Loop,
					*(A->GetActorLocation() - State->LastActor).ToCompactString(), *A->GetTraverseOffset().ToCompactString(),
					*State->LastTraverseOffset.ToCompactString(), *A->GetMoveLoopOffset().ToCompactString(), *State->LastLoopOffset.ToCompactString(),
					V->z, State->HangBegan);
			}
		}
		State->LastPelvis = Pelvis;
		State->bHavePelvis = true;
		State->LastActor = A->GetActorLocation();
		State->LastTraverseOffset = A->GetTraverseOffset();
		State->LastLoopOffset = A->GetMoveLoopOffset();
	};

	const auto Report = [=, this](const TCHAR* Name)
	{
		Notes.Add(FString::Printf(TEXT("%s: hips' biggest frame %.1f cm (%s); loops shown: %s"), Name, State->MaxPelvisStep, *State->MaxStepWhat,
			*FString::Join(State->LoopsSeen.Array(), TEXT(", "))));
		if (State->MaxPelvisStep > 30.0)
		{
			Fail(FString::Printf(TEXT("%s: the hips jumped %.1f cm in one frame (a pop)"), Name, State->MaxPelvisStep));
		}
		if (AProtagonistPawn* Body = Prot() ? Prot()->GetBody() : nullptr)
		{
			Body->ClearScriptedInput();
		}
	};

	// 1. A flat map, the protagonist under direct control; every new clip is there.
	FPhase Setup;
	Setup.Name = TEXT("moves_setup");
	Setup.WarmupSeconds = 4.0f;
	Setup.MeasureSeconds = 0.5f;
	Setup.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		UProtagonistSubsystem* P = Prot();
		if (!B || !P || !Pawns())
		{
			Fail(TEXT("USimSubsystem, UProtagonistSubsystem or USimPawnSubsystem did not start"));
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
		B->SetWorldOrigin(MovesSmokeOrigin);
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
		// A clear field round the protagonist: no trees or bushes (a tree in the way rightly stops a slide short, and
		// keeps the body out of reach of the cover).
		if (colony::Sim* Sim = const_cast<colony::Sim*>(B->GetSim()))
		{
			if (const colony::ThingView* V = B->GetCurrentSnapshot().find(State->Me))
			{
				const int32 Cx = FMath::FloorToInt32(V->x);
				const int32 Cy = FMath::FloorToInt32(V->y);
				for (int32 X = Cx - 6; X <= Cx + 30; ++X)
				{
					for (int32 Y = Cy - 20; Y <= Cy + 20; ++Y)
					{
						const colony::CellPos Cell{X, Y, 0};
						if (Sim->map().inBounds(Cell))
						{
							Sim->plants().remove(Cell);
						}
					}
				}
			}
		}
		// ... and nobody else on it: the other colonists and any animal (one standing in the lane rightly stops a slide and
		// the walk, as round 2 on the PC showed: the body stood 2.9 m short of the wall).
		TArray<colony::Entity> Others;
		for (const colony::ThingView& Other : B->GetCurrentSnapshot().things)
		{
			if (Other.category == colony::ThingCategory::Pawn && Other.id != State->Me)
			{
				Others.Add(Other.id);
			}
		}
		for (const colony::Entity Other : Others)
		{
			B->Submit(colony::DestroyThingCommand{Other});
		}
		Notes.Add(FString::Printf(TEXT("moves_setup: %d other pawns taken off the field"), Others.Num()));
		B->StepOnce();
		TArray<FString> Missing;
		for (const auto& Clip : MovesSmokeClips)
		{
			const FString Path = FString::Printf(TEXT("/Game/Rim3D/Generated/Animations/Mixamo/%s/A_%s.A_%s"), Clip[0], Clip[1], Clip[1]);
			if (!LoadObject<UAnimSequence>(nullptr, *Path))
			{
				Missing.Add(Clip[1]);
			}
		}
		Notes.Add(FString::Printf(TEXT("moves_setup: %d of %d clips there"), static_cast<int32>(UE_ARRAY_COUNT(MovesSmokeClips)) - Missing.Num(),
			static_cast<int32>(UE_ARRAY_COUNT(MovesSmokeClips))));
		if (!Missing.IsEmpty())
		{
			Fail(FString::Printf(TEXT("moves_setup: clips missing (art step mixamo-motions): %s"), *FString::Join(Missing, TEXT(", "))));
		}
	};
	Phases.Add(MoveTemp(Setup));

	// 2. Sprint at a wall 7 m ahead and slide 3 m short of it: the slide stops at the wall, never through it.
	FPhase Slide;
	Slide.Name = TEXT("moves_slide");
	Slide.WarmupSeconds = 0.1f;
	Slide.MeasureSeconds = 3.5f;
	Slide.ScreenshotAt = 0.95f;
	Slide.Setup = [=]()
	{
		State->Reset();
		const colony::Sim* Sim = Bridge() ? Bridge()->GetSim() : nullptr;
		State->SlidesAtStart = Sim ? Sim->parkour().slides() : 0;
		State->WallX = Wall(7, 3);
		if (AProtagonistPawn* Body = Prot() ? Prot()->GetBody() : nullptr)
		{
			Body->SetScriptedInput(0.0, 1.0, false, true);
		}
	};
	Slide.OnFrame = [=]()
	{
		Watch();
		const colony::ThingView* V = Me();
		if (V && V->traverse.kind == colony::TraverseKind::Slide && State->SlideTo == 0.0)
		{
			State->SlideFrom = V->traverse.x0;
			State->SlideTo = V->traverse.x1;
			// Keys let go once it slides: still holding sprint into the wall rightly climbs it afterwards.
			if (AProtagonistPawn* Body = Prot() ? Prot()->GetBody() : nullptr)
			{
				Body->ClearScriptedInput();
			}
		}
		if (State->Stage == 0 && V && V->x > State->WallX - 3.6)
		{
			State->Stage = 1;
			State->SlideCommandId = Bridge()->Submit(colony::SlideCommand{State->Me});
			State->SlideAskedAtX = V->x;
		}
		// Why the sim said no, if it did (shown on screen in the game).
		if (const colony::Sim* Sim = State->SlideCommandId != 0 && State->SlideRefusal.IsEmpty() && Bridge() ? Bridge()->GetSim() : nullptr)
		{
			for (const colony::Event& SimEvent : Sim->events())
			{
				if (SimEvent.type == colony::EventType::CommandFailed && SimEvent.command == State->SlideCommandId)
				{
					State->SlideRefusal = UTF8_TO_TCHAR(SimEvent.message.c_str());
				}
			}
		}
	};
	Slide.Verify = [=, this]()
	{
		Report(TEXT("moves_slide"));
		const colony::Sim* Sim = Bridge() ? Bridge()->GetSim() : nullptr;
		Notes.Add(FString::Printf(TEXT("moves_slide: the body got to %.2f m short of the wall; slide drawn from x %.2f to %.2f"),
			State->WallX - State->MostX, State->SlideFrom, State->SlideTo));
		// Anything standing near where it stopped (what would have stopped it).
		if (const colony::ThingView* V = Me())
		{
			for (const colony::ThingView& Other : Bridge()->GetCurrentSnapshot().things)
			{
				if (Other.id != State->Me && Other.level == V->level && FMath::Abs(Other.x - V->x) < 2.0f && FMath::Abs(Other.y - V->y) < 2.0f)
				{
					const FString What = Bridge()->GetDefs() ? UTF8_TO_TCHAR(Bridge()->GetDefs()->get(Other.def).defName().c_str()) : TEXT("?");
					Notes.Add(FString::Printf(TEXT("moves_slide: near the stop: %s at (%.2f, %.2f), body at (%.2f, %.2f)"),
						*What, Other.x, Other.y, V->x, V->y));
				}
			}
		}
		if (Sim && Sim->parkour().slides() == State->SlidesAtStart)
		{
			Notes.Add(FString::Printf(TEXT("moves_slide: slide asked at x %.2f (wall %.0f), the sim said: '%s'"), State->SlideAskedAtX, State->WallX,
				*State->SlideRefusal));
			Fail(TEXT("moves_slide: the slide did not start"));
		}
		if (State->MostX > State->WallX - colony::kPawnRadius + 0.02)
		{
			Fail(TEXT("moves_slide: the body went into the wall"));
		}
	};
	Phases.Add(MoveTemp(Slide));

	// 3. At that wall: take cover, edge along it to its end, lean out to aim and back.
	FPhase Cover;
	Cover.Name = TEXT("moves_cover");
	Cover.WarmupSeconds = 0.5f;
	Cover.MeasureSeconds = 8.0f;
	Cover.ScreenshotAt = 3.0f;
	Cover.Setup = [=]()
	{
		State->Reset();
		const colony::Sim* Sim = Bridge() ? Bridge()->GetSim() : nullptr;
		State->CoverAtStart = Sim ? Sim->coverTaker().taken() : 0;
		State->PeeksAtStart = Sim ? Sim->coverTaker().peeks() : 0;
		State->Stage = -1;  // first up to the wall (wherever the slide ended), then Left Ctrl
	};
	Cover.OnFrame = [=]()
	{
		Watch();
		AProtagonistPawn* Body = Prot() ? Prot()->GetBody() : nullptr;
		if (!Body)
		{
			return;
		}
		const colony::ThingView* V = Me();
		if (State->Stage == -1)
		{
			if (V && V->x < State->WallX - 0.7 && State->Age < 4.0f)
			{
				Body->SetScriptedInput(0.0, 1.0, true, false);  // walking slowly up to it
				return;
			}
			Body->ClearScriptedInput();
			Bridge()->Submit(colony::CoverCommand{State->Me, true});
			State->Stage = 0;
			State->Age = 0.0f;
			return;
		}
		if (State->Stage == 0 && State->Age > 1.5f)
		{
			State->Stage = 1;
			Body->SetScriptedInput(1.0, 0.0, false, false);  // along the wall
		}
		else if (State->Stage == 1 && State->Age > 3.5f)
		{
			State->Stage = 2;
			Body->ClearScriptedInput();
			Bridge()->Submit(colony::CoverAimCommand{State->Me, true});
		}
		else if (State->Stage == 2 && State->Age > 4.8f)
		{
			State->Stage = 3;
			Bridge()->Submit(colony::CoverAimCommand{State->Me, false});
		}
	};
	Cover.Verify = [=, this]()
	{
		Report(TEXT("moves_cover"));
		const colony::Sim* Sim = Bridge() ? Bridge()->GetSim() : nullptr;
		if (Sim && Sim->coverTaker().taken() == State->CoverAtStart)
		{
			Fail(TEXT("moves_cover: Left Ctrl's cover command found no cover at the wall"));
		}
		if (Sim && Sim->coverTaker().peeks() == State->PeeksAtStart)
		{
			Notes.Add(TEXT("moves_cover: no lean out (not at the wall's end?)"));
		}
		Bridge()->Submit(colony::CoverCommand{State->Me, false});
	};
	Phases.Add(MoveTemp(Cover));

	// 4. Back off, run at a fresh wall, climb onto it and walk slowly off its far edge: a hang.
	FPhase Hang;
	Hang.Name = TEXT("moves_hang");
	Hang.WarmupSeconds = 0.5f;
	Hang.MeasureSeconds = 9.0f;
	Hang.ScreenshotAt = 7.5f;
	Hang.Setup = [=]()
	{
		State->Reset();
		const colony::Sim* Sim = Bridge() ? Bridge()->GetSim() : nullptr;
		State->HangsAtStart = Sim ? Sim->parkour().hangs() : 0;
		if (AProtagonistPawn* Body = Prot() ? Prot()->GetBody() : nullptr)
		{
			Body->Look(FRotator::NormalizeAxis(90.0f - Body->GetYaw()), 0.0f);
			Body->SetScriptedInput(0.0, 1.0, false, false);  // sideways out of the old wall's way first
		}
	};
	Hang.OnFrame = [=]()
	{
		Watch();
		AProtagonistPawn* Body = Prot() ? Prot()->GetBody() : nullptr;
		const colony::ThingView* V = Me();
		if (!Body || !V)
		{
			return;
		}
		if (State->Stage == 0 && State->Age > 1.6f)
		{
			State->Stage = 1;
			Wall(4, 2);
			Body->SetScriptedInput(0.0, 1.0, false, false);
		}
		else if (State->Stage == 1 && V->perched)
		{
			State->Stage = 2;
			Body->SetScriptedInput(0.0, 1.0, true, false);  // walking slowly off the far edge
		}
		else if (State->Stage == 2 && V->hang.on)
		{
			State->Stage = 3;
			Body->ClearScriptedInput();
		}
	};
	Hang.Verify = [=, this]()
	{
		Report(TEXT("moves_hang"));
		const colony::Sim* Sim = Bridge() ? Bridge()->GetSim() : nullptr;
		if (Sim && Sim->parkour().hangs() == State->HangsAtStart)
		{
			Fail(FString::Printf(TEXT("moves_hang: walking off the wall's top did not hang from it (stage %d)"), State->Stage));
		}
	};
	Phases.Add(MoveTemp(Hang));
}
