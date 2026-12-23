// Smoke test `parkour` (sneed 2026-11-28, docs/design/parkour.md: "running into a surface as high as you or higher climbs
// it, a bench or a table you slide over, medium falls roll forward with the momentum; fluid, natural, no clipping or
// jarring"): the protagonist runs at sandbags (a vault), then at a wall (a climb onto its top), runs on over it and drops
// off the far side (a roll). Every frame the hips are followed in the world, so a pop (the body jumping in one frame)
// shows as a number, with a picture of each move.
#include "SmokeTest.h"

#include "Components/SkeletalMeshComponent.h"
#include "HAL/IConsoleManager.h"

#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

namespace
{
	const FVector ParkourSmokeOrigin(-1850000.0, 0.0, 0.0);

	/** The most the hips may move in one frame of Seconds before it counts as a pop (cm): 30 cm at 40 frames a second or
	 *  faster (a run at 5 m/s goes about 17 cm a frame at 30), else as far as a 12 m/s body goes in the frame (the end of a
	 *  3 m drop off a run: 7.7 m/s down and 7 on). PC smoke 2026-12-08 on a busy PC (8 fps): a vault's honest 2 m in a 0.3 s
	 *  frame failed the flat 30 cm; at 12 fps the drop's last frame went 87 cm in 84 ms. */
	double ParkourSmokeAllowedStep(double Seconds)
	{
		return FMath::Max(30.0, 1200.0 * Seconds);
	}

	/** Frames a second for the slow run (parkour_slow): one slow frame finishes a 0.06 s blend in one go, the way a busy PC
	 *  does (PC smoke 2026-12-08: the landing roll popped 8.9 m only at 17 fps). */
	constexpr float ParkourSmokeSlowFps = 12.0f;

	struct FParkourSmokeState
	{
		colony::Entity Me = colony::kNoEntity;
		FVector LastPelvis = FVector::ZeroVector;
		double LastSeconds = 0.0;       // the frame before's length
		bool bHavePelvis = false;
		double MaxPelvisStep = 0.0;     // the hips' biggest move in one frame (cm)
		double MaxPelvisStepAt = 0.0;
		double MaxPelvisAllowed = 30.0; // what that frame's length allowed (PawnSmokeParkourAllowedStep)
		double WorstShare = 0.0;        // the worst frame's move against what its length allowed (over 1: a pop)
		double WorstStep = 0.0;
		double WorstAllowed = 30.0;
		double WorstAt = 0.0;
		double WorstSeconds = 0.0;
		FString WorstWhat;
		TArray<FString> Trail;          // the last frames in short (time, sim step, blend, hips, actor), oldest first
		FString WorstTrail;             // the frames before the worst one, and (filled in as they come) the ones after
		int32 AfterWorst = 0;           // frames after the worst one still to add to WorstTrail
		FVector2D StartSim = FVector2D::ZeroVector;
		int32 ObstacleX = 0;
		FString MaxStepWhat;            // what the body was doing the frame of the biggest step, and the frame before
		FString LastWhat;
		FVector LastActor = FVector::ZeroVector;
		double MaxOffset = 0.0;         // the biggest warp drawn (cm)
		double MaxRise = 0.0;           // the highest the feet got over where they started (cm)
		double StartZ = 0.0;
		float Age = 0.0f;
		int32 TraversesAtStart = 0;
		uint64 VaultsAtStart = 0;
		uint64 ClimbsAtStart = 0;
		uint64 RollsAtStart = 0;
		bool bPerchedSeen = false;
		int32 Dir = 1;                  // the way run: +1 along +X, -1 along -X
		double MaxInside = -1000.0;     // cm: the deepest a hand or foot was drawn inside the wall's face while climbing
		FString MaxInsideWhat;
		double ClosestHand = 1000.0;    // cm: the nearest a hand came to the face on the way up (it should hold on)
		int32 ClimbFrames = 0;

		void Reset()
		{
			MaxInside = -1000.0;
			MaxInsideWhat.Reset();
			ClosestHand = 1000.0;
			ClimbFrames = 0;
			bHavePelvis = false;
			MaxPelvisStep = MaxPelvisStepAt = MaxOffset = MaxRise = WorstShare = WorstStep = WorstAt = WorstSeconds = 0.0;
			MaxPelvisAllowed = WorstAllowed = 30.0;
			LastSeconds = 0.0;
			MaxStepWhat.Reset();
			WorstWhat.Reset();
			Trail.Reset();
			WorstTrail.Reset();
			AfterWorst = 0;
			Age = 0.0f;
			bPerchedSeen = false;
		}
	};
}

void USmokeTestSubsystem::BuildParkourPhases()
{
	const TSharedRef<FParkourSmokeState> State = MakeShared<FParkourSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Prot = [this]() { return GetWorld()->GetSubsystem<UProtagonistSubsystem>(); };
	const auto Pawns = [this]() { return GetWorld()->GetSubsystem<USimPawnSubsystem>(); };
	const auto Actor = [=]() -> ASimPawnActor* { return Pawns() ? Pawns()->FindPawn(State->Me) : nullptr; };

	// Faces the body along +X (Yaw 0) or -X (180) and runs it forward; the obstacle goes Ahead cells in front of it.
	const auto Begin = [=, this](float Yaw, const TCHAR* Def, int32 Ahead, int32 HalfWidth)
	{
		State->Reset();
		USimSubsystem* B = Bridge();
		AProtagonistPawn* Body = Prot() ? Prot()->GetBody() : nullptr;
		const colony::Sim* Sim = B ? B->GetSim() : nullptr;
		if (!B || !Body || !Sim)
		{
			Fail(TEXT("parkour: no game or no protagonist"));
			return;
		}
		State->TraversesAtStart = Actor() ? Actor()->GetTraversesPlayed() : 0;
		State->VaultsAtStart = Sim->parkour().vaults();
		State->ClimbsAtStart = Sim->parkour().climbs();
		State->RollsAtStart = Sim->parkour().rolls();
		const FVector2D At = Body->GetSimPosition();
		const int32 Dir = Yaw < 90.0f ? 1 : -1;
		const int32 X = FMath::FloorToInt32(At.X) + Dir * Ahead;
		State->StartSim = At;
		State->ObstacleX = X;
		State->Dir = Dir;
		// The run line cleared first: a scattered map tree (or an earlier phase's wall) in the lane stopped the T climb's walk
		// 0.8 m short of its wall (PC smoke 2026-12-09). Everything but the protagonist from here to well past the obstacle.
		{
			const int32 FromX = FMath::Min(FMath::FloorToInt32(At.X), X + Dir * 10);
			const int32 ToX = FMath::Max(FMath::FloorToInt32(At.X), X + Dir * 10);
			const int32 FromY = FMath::FloorToInt32(At.Y) - HalfWidth - 1;
			const int32 ToY = FMath::FloorToInt32(At.Y) + HalfWidth + 1;
			for (const auto [E, Pos, Kind] : Sim->things().registry().view<const colony::Position, const colony::Thing>().each())
			{
				(void)Kind;
				const int32 CX = FMath::FloorToInt32(Pos.x);
				const int32 CY = FMath::FloorToInt32(Pos.y);
				if (E != State->Me && Pos.level == 0 && CX >= FromX && CX <= ToX && CY >= FromY && CY <= ToY && Sim->things().spawned(E))
				{
					B->Submit(colony::DestroyThingCommand{E});
				}
			}
			B->StepOnce();  // cleared before the obstacle goes in (the same step's spawn of the sandbags came to nothing)
		}
		for (int32 Y = FMath::FloorToInt32(At.Y) - HalfWidth; Y <= FMath::FloorToInt32(At.Y) + HalfWidth; ++Y)
		{
			B->Submit(colony::SpawnThingCommand{std::string(TCHAR_TO_UTF8(Def)), colony::CellPos{X, Y, 0}});
		}
		Body->Look(FRotator::NormalizeAxis(Yaw - Body->GetYaw()), -10.0f - Body->GetPitch());
		Body->SnapCamera();
		if (ASimPawnActor* A = Actor(); A && A->GetBody())
		{
			State->StartZ = A->GetActorLocation().Z;
		}
		Body->SetScriptedInput(0.0, 1.0, false, false);
	};

	const auto Watch = [=, this]()
	{
		ASimPawnActor* A = Actor();
		USimSubsystem* B = Bridge();
		if (!A || !A->GetBody() || !B)
		{
			return;
		}
		const double Seconds = GetWorld()->GetDeltaSeconds();
		State->Age += static_cast<float>(Seconds);
		const FVector Pelvis = A->GetBody()->GetSocketLocation(TEXT("pelvis"));
		const colony::ThingView* Seen = B->GetCurrentSnapshot().find(State->Me);
		const AProtagonistPawn* Player = Prot() ? Prot()->GetBody() : nullptr;
		const FString What = FString::Printf(TEXT("traverse %d (%.2f/%.2f s) perched %d level %d z %.2f, drawn move %d, offset %s, local climbing %d level %d, hips from actor %s"),
			Seen ? static_cast<int32>(Seen->traverse.kind) : -1, Seen ? Seen->traverse.time : 0.0f, Seen ? Seen->traverse.seconds : 0.0f,
			Seen && Seen->perched ? 1 : 0, Seen ? Seen->level : -1, Seen ? Seen->z : 0.0f, A->IsTraversing() ? 1 : 0, *A->GetTraverseOffset().ToCompactString(),
			Player && Player->IsClimbing() ? 1 : 0, Player ? Player->GetSimLevel() : -1, *A->GetActorTransform().InverseTransformPosition(Pelvis).ToCompactString());
		// Each frame in short, to see a pop's lead-up: whether the sim ran several steps in one frame, how the blend went.
		const colony::Sim* SimNow = B->GetSim();
		const FString Short = FString::Printf(TEXT("[%.0f ms, step %lld, blend %.2f, traverse %.2f, hips %s, actor %s, local x %.2f, sim x %.2f]"), Seconds * 1000.0,
			SimNow ? static_cast<long long>(SimNow->time().steps) : -1LL, B->GetBlendAlpha(), Seen ? Seen->traverse.time : 0.0f,
			*(Pelvis - ParkourSmokeOrigin).ToCompactString(), *(A->GetActorLocation() - ParkourSmokeOrigin).ToCompactString(),
			Player ? Player->GetSimPosition().X : 0.0, Seen ? Seen->x : 0.0f);
		if (State->AfterWorst > 0)
		{
			State->WorstTrail += TEXT(" ") + Short;
			--State->AfterWorst;
		}
		if (State->bHavePelvis)
		{
			const double Step = FVector::Dist(Pelvis, State->LastPelvis);
			// This tick may come before the pawns are moved for the frame, so a move is seen a frame late: judged by the
			// longer of the two frames (PC smoke 2026-12-08: a 113 ms hitch's 60 cm showed in the 11 ms frame after it, the
			// sim's step count going up by the hitch's 3 steps in that short frame).
			const double Allowed = ParkourSmokeAllowedStep(FMath::Max(Seconds, State->LastSeconds));
			const auto Describe = [&]()
			{
				return FString::Printf(TEXT("hips moved %s, actor moved %s in %.0f ms; now: %s; before: %s"), *(Pelvis - State->LastPelvis).ToCompactString(),
					*(A->GetActorLocation() - State->LastActor).ToCompactString(), Seconds * 1000.0, *What, *State->LastWhat);
			};
			if (Step > State->MaxPelvisStep)
			{
				State->MaxPelvisStep = Step;
				State->MaxPelvisStepAt = State->Age;
				State->MaxPelvisAllowed = Allowed;
				State->MaxStepWhat = Describe();
			}
			if (Step / Allowed > State->WorstShare)
			{
				State->WorstShare = Step / Allowed;
				State->WorstStep = Step;
				State->WorstAllowed = Allowed;
				State->WorstAt = State->Age;
				State->WorstSeconds = Seconds;
				State->WorstWhat = Describe();
				State->WorstTrail = FString::Join(State->Trail, TEXT(" ")) + TEXT(" WORST ") + Short + TEXT(" then");
				State->AfterWorst = 4;
			}
		}
		// Climbing a wall (sneed 2026-12-09: "I go inside the wall half way then slide to the top"): every hand and foot as
		// drawn, against the face it climbs (cm past it; the palm and the toes stand off the joints by a few cm).
		if (Seen && Seen->traverse.kind == colony::TraverseKind::Climb)
		{
			++State->ClimbFrames;
			const double FaceX = State->Dir > 0 ? static_cast<double>(State->ObstacleX) : static_cast<double>(State->ObstacleX + 1);
			const double TopZ = State->StartZ + 300.0;
			// Only the phase's own wall: the slow run goes on to the next wall and climbs it too (PC smoke 2026-12-09
			// measured that climb against the first face, 7 m off). 
			const bool bThisWall = FMath::Abs(static_cast<double>(Seen->x) - FaceX) < 1.5;
			// The run's pose blends out over the reach's blend-in (UpdateWallClimb: half the reach, 0.12 to 0.35 s); at 12 fps
			// a frame of it still swings a foot to the face (PC smoke 2026-12-09: 10 cm at 0.17 s, 4 cm at 85 fps).
			const float BlendIn = FMath::Clamp(Seen->traverse.catchSeconds * 0.5f, 0.12f, 0.35f);
			for (const TCHAR* Bone : {TEXT("hand_l"), TEXT("hand_r"), TEXT("foot_l"), TEXT("foot_r"), TEXT("head"), TEXT("spine_03")})
			{
				if (A->GetBody()->GetBoneIndex(FName(Bone)) == INDEX_NONE)
				{
					continue;
				}
				const FVector At = A->GetBody()->GetSocketLocation(FName(Bone));
				if (!bThisWall || Seen->traverse.time < BlendIn || At.Z > TopZ - 5.0)
				{
					continue;  // over the top: on it, not in it
				}
				const double SimX = (At.X - B->GetWorldOrigin().X) / 100.0;
				const double Inside = (State->Dir > 0 ? SimX - FaceX : FaceX - SimX) * 100.0;
				const bool bHand = FString(Bone).StartsWith(TEXT("hand"));
				const double Allowed = bHand ? -6.0 : (FString(Bone).StartsWith(TEXT("foot")) ? -10.0 : -12.0);  // joint off the skin
				if (Inside - Allowed > State->MaxInside)
				{
					State->MaxInside = Inside - Allowed;
					State->MaxInsideWhat = FString::Printf(TEXT("%s %.0f cm past the face at %.2f s (%s)"), Bone, Inside - Allowed, Seen->traverse.time, *What);
				}
				if (bHand && Seen->traverse.time > Seen->traverse.catchSeconds && Seen->traverse.time < Seen->traverse.catchSeconds + Seen->traverse.loopSeconds)
				{
					State->ClosestHand = FMath::Min(State->ClosestHand, -Inside);
				}
			}
		}
		State->Trail.Add(Short);
		if (State->Trail.Num() > 6)
		{
			State->Trail.RemoveAt(0);
		}
		State->LastSeconds = Seconds;
		State->LastWhat = What;
		State->LastActor = A->GetActorLocation();
		State->LastPelvis = Pelvis;
		State->bHavePelvis = true;
		State->MaxOffset = FMath::Max(State->MaxOffset, A->GetTraverseOffset().Size());
		State->MaxRise = FMath::Max(State->MaxRise, A->GetActorLocation().Z - State->StartZ);
		if (const colony::ThingView* View = B->GetCurrentSnapshot().find(State->Me); View && View->perched)
		{
			State->bPerchedSeen = true;
		}
	};

	const auto Report = [=, this](const TCHAR* Name)
	{
		const USimSubsystem* B = Bridge();
		const colony::Sim* Sim = B ? B->GetSim() : nullptr;
		const ASimPawnActor* A = Actor();
		if (!Sim || !A)
		{
			Fail(FString::Printf(TEXT("%s: no game"), Name));
			return;
		}
		Notes.Add(FString::Printf(TEXT("%s: %d moves drawn; sim vaults %llu, climbs %llu, rolls %llu; feet up to %.0f cm; perched %d; "
									   "biggest warp %.0f cm; hips' biggest frame %.1f cm (%.2f s in, %.0f cm allowed for its length)"),
			Name, A->GetTraversesPlayed() - State->TraversesAtStart, Sim->parkour().vaults() - State->VaultsAtStart,
			Sim->parkour().climbs() - State->ClimbsAtStart, Sim->parkour().rolls() - State->RollsAtStart, State->MaxRise,
			State->bPerchedSeen ? 1 : 0, State->MaxOffset, State->MaxPelvisStep, State->MaxPelvisStepAt, State->MaxPelvisAllowed));
		Notes.Add(FString::Printf(TEXT("%s: the biggest frame: %s"), Name, *State->MaxStepWhat));
		if (State->ClimbFrames > 0)
		{
			Notes.Add(FString::Printf(TEXT("%s: climbing %d frames (%d drawn by the Mixamo wall climb); deepest into the wall %.0f cm (%s); nearest hand to the face on the way up %.0f cm"),
				Name, State->ClimbFrames, A->GetWallClimbFrames(), State->MaxInside, *State->MaxInsideWhat, State->ClosestHand));
			if (State->MaxInside > 8.0)
			{
				Fail(FString::Printf(TEXT("%s: the climber went into the wall: %s"), Name, *State->MaxInsideWhat));
			}
			if (A->GetWallClimbFrames() == 0)
			{
				Fail(FString::Printf(TEXT("%s: the climb was drawn with the old ledge clip (no Mixamo climbing clips?)"), Name));
			}
		}
		if (State->WorstWhat != State->MaxStepWhat && !State->WorstWhat.IsEmpty())
		{
			Notes.Add(FString::Printf(TEXT("%s: the worst frame for its length (%.1f cm of %.0f allowed, %.2f s in): %s"), Name, State->WorstStep,
				State->WorstAllowed, State->WorstAt, *State->WorstWhat));
		}
		Notes.Add(FString::Printf(TEXT("%s: frames round the worst: %s"), Name, *State->WorstTrail));
		if (const AProtagonistPawn* Me = Prot() ? Prot()->GetBody() : nullptr)
		{
			const colony::ThingView* End = B->GetCurrentSnapshot().find(State->Me);
			Notes.Add(FString::Printf(TEXT("%s: started at sim (%.2f, %.2f), obstacle at x %d; ended local (%.2f, %.2f), sim (%.2f, %.2f) level %d"), Name,
				State->StartSim.X, State->StartSim.Y, State->ObstacleX, Me->GetSimPosition().X, Me->GetSimPosition().Y, End ? End->x : 0.0f,
				End ? End->y : 0.0f, End ? End->level : -1));
		}
		// Running at 5 m/s the hips go about 17 cm a frame at 30 frames a second, and a slow frame further: more is a pop.
		if (State->WorstShare > 1.0)
		{
			Fail(FString::Printf(TEXT("%s: the hips jumped %.1f cm in one %.0f ms frame (a pop; %.0f cm allowed)"), Name, State->WorstStep,
				State->WorstSeconds * 1000.0, State->WorstAllowed));
		}
		if (AProtagonistPawn* Body = Prot() ? Prot()->GetBody() : nullptr)
		{
			Body->ClearScriptedInput();
		}
	};

	// 1. A flat map, the protagonist under direct control in third person.
	FPhase Setup;
	Setup.Name = TEXT("parkour_setup");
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
		B->SetWorldOrigin(ParkourSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetSpeed(1);
		State->Me = P->FindProtagonist();
		// The other five colonists start in a ring 2 m round the protagonist, one on the run line: they stood in front of
		// the wall and stopped the run 0.9 m short of it (PC smoke 2026-12-09), so the test scene has the protagonist alone.
		if (const colony::Sim* Sim = B->GetSim())
		{
			for (const auto [E, C] : Sim->things().registry().view<const colony::Colonist>().each())
			{
				if (!C.protagonist && E != State->Me)
				{
					B->Submit(colony::DestroyThingCommand{E});
				}
			}
		}
		B->StepOnce();
		if (State->Me == colony::kNoEntity || !P->EnterDirectMode(State->Me))
		{
			Fail(TEXT("could not take control of the protagonist"));
			return;
		}
		P->GetBody()->SetFirstPerson(false);
	};
	Phases.Add(MoveTemp(Setup));

	// 2. A wall 4 m ahead: climbed in stride, run along over its top and dropped off the far side with a roll.
	FPhase Climb;
	Climb.Name = TEXT("parkour_climb");
	Climb.WarmupSeconds = 0.1f;
	Climb.MeasureSeconds = 7.0f;
	Climb.ScreenshotAt = 2.0f;
	Climb.Setup = [=]() { Begin(0.0f, TEXT("Wall"), 4, 3); };
	Climb.OnFrame = [=]() { Watch(); };
	Climb.Verify = [=, this]()
	{
		Report(TEXT("parkour_climb"));
		const colony::Sim* Sim = Bridge() ? Bridge()->GetSim() : nullptr;
		if (Sim && Sim->parkour().climbs() == State->ClimbsAtStart)
		{
			Fail(TEXT("parkour_climb: running at a wall did not climb it"));
		}
		if (State->MaxRise < 200.0)
		{
			Fail(FString::Printf(TEXT("parkour_climb: the body rose only %.0f cm (a wall is 300)"), State->MaxRise));
		}
	};
	Phases.Add(MoveTemp(Climb));
	// 2b. Standing at a wall and pressing the jump key (T): the climb from standing, hand over hand, over the top
	// (sneed 2026-12-09). Then a run over the top, off the far side, and a stop there.
	FPhase TClimb;
	TClimb.Name = TEXT("parkour_tclimb");
	TClimb.WarmupSeconds = 0.1f;
	TClimb.MeasureSeconds = 11.0f;  // up, over the top and off it, down on the ground before the vault phase starts
	TClimb.ScreenshotAt = 2.2f;
	const TSharedRef<int32> TClimbStage = MakeShared<int32>(0);
	const TSharedRef<float> TClimbStoodAt = MakeShared<float>(0.0f);
	TClimb.Setup = [=]()
	{
		*TClimbStage = 0;
		Begin(0.0f, TEXT("Wall"), 3, 3);
		if (AProtagonistPawn* Body = Prot() ? Prot()->GetBody() : nullptr)
		{
			Body->SetScriptedInput(0.0, 0.0, false, false);
		}
	};
	TClimb.OnFrame = [=]()
	{
		Watch();
		AProtagonistPawn* Body = Prot() ? Prot()->GetBody() : nullptr;
		if (!Body)
		{
			return;
		}
		// Walk up to the wall, stop in front of it, then T.
		const double Gap = static_cast<double>(State->ObstacleX) - Body->GetSimPosition().X;
		if (*TClimbStage == 0)
		{
			Body->SetScriptedInput(0.0, Gap > 0.9 ? 0.5 : 0.0, true, false);
			if (Gap <= 0.9)
			{
				*TClimbStage = 1;
				*TClimbStoodAt = State->Age;
			}
		}
		else if (*TClimbStage == 1)
		{
			// Stood still a third of a second (it was 20 frames, 2.5 s of the phase at 8 frames a second).
			if (State->Age - *TClimbStoodAt >= 0.33f)
			{
				Body->Jump();
				*TClimbStage = 2;
			}
		}
		else if (*TClimbStage == 2 && Bridge())
		{
			// Up on the top: run on over it and off the far side, down on the ground for the vault phase.
			const colony::ThingView* Seen = Bridge()->GetCurrentSnapshot().find(State->Me);
			if (Seen && Seen->perched && Seen->traverse.kind == colony::TraverseKind::None)
			{
				Body->SetScriptedInput(0.0, 1.0, false, false);
				*TClimbStage = 3;
			}
		}
		else if (*TClimbStage == 3 && Bridge())
		{
			// Down on the far side (the drop and its roll done): stop there. Running on for the rest of the phase covered 30
			// cells and ended at the map's east edge, with the next phase's sandbags on its last column (PC run 2026-12-22).
			const colony::ThingView* Seen = Bridge()->GetCurrentSnapshot().find(State->Me);
			if (Seen && !Seen->perched && Seen->level == 0 && Seen->traverse.kind == colony::TraverseKind::None &&
				Body->GetSimPosition().X > static_cast<double>(State->ObstacleX) + 2.0)
			{
				Body->SetScriptedInput(0.0, 0.0, false, false);
				*TClimbStage = 4;
			}
		}
	};
	TClimb.Verify = [=, this]()
	{
		Report(TEXT("parkour_tclimb"));
		const colony::Sim* Sim = Bridge() ? Bridge()->GetSim() : nullptr;
		if (Sim && Sim->parkour().climbs() == State->ClimbsAtStart)
		{
			Fail(TEXT("parkour_tclimb: T at the wall did not climb it"));
		}
		if (State->MaxRise < 200.0)
		{
			Fail(FString::Printf(TEXT("parkour_tclimb: the body rose only %.0f cm (a wall is 300)"), State->MaxRise));
		}
		if (AProtagonistPawn* Body = Prot() ? Prot()->GetBody() : nullptr)
		{
			Body->SetScriptedInput(0.0, 1.0, false, false);  // on the same way, as the next phase expects
		}
		if (*TClimbStage != 4)
		{
			Fail(FString::Printf(TEXT("parkour_tclimb: never came down off the far side of the wall (stage %d)"), *TClimbStage));
		}
	};
	Phases.Add(MoveTemp(TClimb));
	// 3. Then on the same way, sandbags 5 m ahead: vaulted in stride (the other colonists are behind).
	FPhase Vault;
	Vault.Name = TEXT("parkour_vault");
	Vault.WarmupSeconds = 0.1f;
	Vault.MeasureSeconds = 3.0f;
	Vault.ScreenshotAt = 1.0f;
	Vault.Setup = [=]() { Begin(0.0f, TEXT("Sandbags"), 5, 3); };
	Vault.OnFrame = [=]() { Watch(); };
	Vault.Verify = [=, this]()
	{
		Report(TEXT("parkour_vault"));
		const colony::Sim* Sim = Bridge() ? Bridge()->GetSim() : nullptr;
		if (Sim && Sim->parkour().vaults() == State->VaultsAtStart)
		{
			Fail(TEXT("parkour_vault: running at sandbags did not vault them"));
		}
	};
	Phases.Add(MoveTemp(Vault));

	// 4. The climb again, turned round, at 12 frames a second: a slow PC's frames (one frame finishes a clip's blend-in)
	// must not pop either. On the way back it meets the sandbags again, so a slow vault is checked too.
	const TSharedRef<float> OldMaxFps = MakeShared<float>(0.0f);
	FPhase Slow;
	Slow.Name = TEXT("parkour_slow");
	Slow.WarmupSeconds = 0.1f;
	// Climb, drop and roll take 4 s, the sandbags one more. At 8 s the run came to the T climb's old wall and the phase ended
	// halfway up it (the lane is shorter since that climb stops past its wall).
	Slow.MeasureSeconds = 6.0f;
	Slow.ScreenshotAt = 2.0f;
	Slow.Setup = [=]()
	{
		if (IConsoleVariable* MaxFps = IConsoleManager::Get().FindConsoleVariable(TEXT("t.MaxFPS")))
		{
			*OldMaxFps = MaxFps->GetFloat();
			MaxFps->Set(ParkourSmokeSlowFps, ECVF_SetByCode);
		}
		Begin(180.0f, TEXT("Wall"), 4, 3);
	};
	Slow.OnFrame = [=]() { Watch(); };
	Slow.Verify = [=, this]()
	{
		if (IConsoleVariable* MaxFps = IConsoleManager::Get().FindConsoleVariable(TEXT("t.MaxFPS")))
		{
			MaxFps->Set(*OldMaxFps, ECVF_SetByCode);
		}
		Report(TEXT("parkour_slow"));
		const colony::Sim* Sim = Bridge() ? Bridge()->GetSim() : nullptr;
		if (Sim && Sim->parkour().climbs() == State->ClimbsAtStart)
		{
			Fail(TEXT("parkour_slow: running at a wall did not climb it"));
		}
	};
	Phases.Add(MoveTemp(Slow));
}
