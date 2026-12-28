// Smoke test `jump` (sneed 2026-11-28: "whenever I jump the landing is messed up, I float then it glitches; make the jump
// 100% fluid, a natural landing"): the protagonist jumps standing, walking and running, in third person; every frame the
// feet are measured against the ground and the hips' height is followed, so a float (the body down, the feet still up)
// and a glitch (the hips jumping in one frame) show as numbers, with pictures of each landing.
// sneed 2026-12-14 ("landing is janky ... the landing roll is really bad ... all variations, falls etc"): falls too, every
// landing the sim has: light, crouched, a roll at a run and at a sprint, flat from high; and on all of them the no-pop rule.
#include "SmokeTest.h"

#include "Components/SkeletalMeshComponent.h"
#include "HAL/IConsoleManager.h"

#include "PawnActor.h"
#include "PawnAnimInstance.h"
#include "PawnSubsystem.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"
#include "SmokePopMeter.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

namespace
{
	const FVector JumpSmokeOrigin(-1750000.0, 0.0, 0.0);

	/** The fastest the hips may go up or down after a landing (cm/s). They reach the ground at 290 cm/s (a 45 cm jump) and
	 *  the knees take that up over the next 0.1 to 0.2 s; the sample's own landings peak at 330 to 360. */
	constexpr double JumpSmokeHipsFastest = 450.0;
	/** The knees must have taken up half of the landing's sink this soon after the touchdown (s, plus one frame): the
	 *  sample's do in 0.06 s. A landing clip played from the wrong moment stands on straight legs for 0.1 s and then drops
	 *  (PC 2026-12-19: 0.12 s, then 20 cm in three frames). */
	constexpr double JumpSmokeHalfSunkBy = 0.08;

	struct FJumpSmokeState
	{
		colony::Entity Me = colony::kNoEntity;
		bool bJumped = false;
		bool bWasJumping = false;
		bool bLanded = false;
		float Age = 0.0f;
		float JumpAt = -1.0f;
		float LandedAt = -1.0f;
		double GroundZ = 0.0;      // the lower foot standing (cm, world)
		bool bHaveGround = false;
		double StandGroundZ = 0.0;  // the same from the standing jump's phase (the map is flat: it holds for the others too)
		bool bHaveStandGround = false;
		float SlowestBefore = 0.0f;  // the longest frame while the ground was measured (s)
		double FootAtTouchdown = 0.0;   // the lower foot above the ground the frame the jump's arc ends (cm)
		double MaxFootLastTenth = 0.0;  // the most it is above the ground in the last 0.1 s before that
		double MinFootInAir = 1.0e9;    // below nought: the feet went into the ground
		double MaxPelvisSpeedAfter = 0.0;  // the hips' fastest up or down in the 0.6 s after the touchdown (cm/s)
		double MaxPelvisStepAfter = 0.0;   // their biggest one-frame move up or down then (cm)
		FSmokePopMeter Pops;               // hips, head and feet from the jump to a second after the touchdown
		float LastDelta = 0.0f;            // the frame before's length (s)
		// Seconds after the touchdown, the hips over the ground (cm), the length of the frame that moved them there (s), for 0.6 s.
		TArray<FVector> HipsAfter;
		double MaxHeight = 0.0;
		double LastPelvisZ = 0.0;
		bool bHavePelvis = false;
		// The hips after the touchdown, for a second landing (sneed 2026-12-04: "the land is ok but then I do like a 2nd
		// landing on the spot"): the lowest they went, the highest after that, and the deepest dip after that.
		double LowAfter = 1.0e9;
		double HighAfterLow = -1.0e9;
		double SecondDip = 0.0;
		TArray<double> FootTrail;  // the lower foot over the last frames before the touchdown
		// Hips, head and feet from the take-off to 1 s after the touchdown, for pops (the settle layer, body-motion.md).
		FSmokePopMeter Pops;
		double PopAfter = 0.0;  // the biggest in the 1 s after the touchdown
		double PopAfterShare = 0.0;  // the same against what its frame allowed (FSmokePopMeter::Allowed; over 1: a pop)

		void Reset()
		{
			bJumped = bWasJumping = bLanded = false;
			Age = 0.0f;
			JumpAt = LandedAt = -1.0f;
			SlowestBefore = 0.0f;
			FootAtTouchdown = MaxFootLastTenth = MaxPelvisSpeedAfter = MaxPelvisStepAfter = MaxHeight = 0.0;
			Pops.Reset();
			HipsAfter.Reset();
			MinFootInAir = 1.0e9;
			bHavePelvis = false;
			LowAfter = 1.0e9;
			HighAfterLow = -1.0e9;
			SecondDip = 0.0;
			FootTrail.Reset();
			Pops.Reset();
			PopAfter = 0.0;
			PopAfterShare = 0.0;
		}
	};
}

void USmokeTestSubsystem::BuildJumpPhases()
{
	const TSharedRef<FJumpSmokeState> State = MakeShared<FJumpSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Prot = [this]() { return GetWorld()->GetSubsystem<UProtagonistSubsystem>(); };
	const auto Pawns = [this]() { return GetWorld()->GetSubsystem<USimPawnSubsystem>(); };
	const auto Actor = [=]() -> ASimPawnActor* { return Pawns() ? Pawns()->FindPawn(State->Me) : nullptr; };

	const auto LowerFoot = [=](const ASimPawnActor& A) -> double
	{
		const USkeletalMeshComponent* Mesh = A.GetBody();
		if (!Mesh)
		{
			return 0.0;
		}
		return FMath::Min(Mesh->GetSocketLocation(TEXT("foot_l")).Z, Mesh->GetSocketLocation(TEXT("foot_r")).Z);
	};

	// Every frame: jumps once JumpAfter seconds into the phase and follows the feet and hips to well after the landing.
	const auto Watch = [=, this](float JumpAfter)
	{
		ASimPawnActor* A = Actor();
		AProtagonistPawn* Body = Prot() ? Prot()->GetBody() : nullptr;
		if (!A || !Body)
		{
			return;
		}
		const float Delta = GetWorld()->GetDeltaSeconds();
		// This runs before the pawns move for the frame: what shows now was moved by the frame before, over its length. (The
		// landing's picture makes a 90 ms frame; its move used to be held against the 9 ms frame after it, "37 cm in one
		// frame" of an honest walk, PC 2026-12-19.)
		const float Moved = State->LastDelta;
		State->LastDelta = Delta;
		State->Age += Delta;
		const double Foot = LowerFoot(*A);
		const double Pelvis = A->GetBody() ? A->GetBody()->GetSocketLocation(TEXT("pelvis")).Z : 0.0;
		if (!State->bJumped)
		{
			// Standing (or running) on the flat before the jump: where the lower foot is lowest is the ground.
			if (State->Age > JumpAfter - 0.5f)
			{
				State->GroundZ = State->bHaveGround ? FMath::Min(State->GroundZ, Foot) : Foot;
				State->bHaveGround = true;
				State->SlowestBefore = FMath::Max(State->SlowestBefore, Delta);
			}
			if (State->Age >= JumpAfter)
			{
				// Below 24 frames a second the half second holds a few frames of the stride, and the foot's lowest may fall
				// between them: the ground is no higher than the one stood on.
				if (State->bHaveStandGround && State->SlowestBefore > 1.0f / 24.0f)
				{
					State->GroundZ = FMath::Min(State->GroundZ, State->StandGroundZ);
				}
				State->bJumped = Body->Jump();
				State->JumpAt = State->Age;
				State->bWasJumping = State->bJumped;
				if (!State->bJumped)
				{
					Fail(TEXT("jump: the protagonist would not jump"));
				}
			}
			return;
		}
		const double Above = Foot - State->GroundZ;
		const bool bJumping = A->IsJumping();
		if (Moved > 0.05f || Moved <= 0.0f)
		{
			State->Pops.Break();
		}
		else if (!State->bLanded || State->Age - State->LandedAt <= 1.0f)
		{
			State->Pops.AddTimed(A->GetBody(), State->Age, Moved);
		}
		if (bJumping)
		{
			State->MaxHeight = FMath::Max(State->MaxHeight, static_cast<double>(A->GetJumpHeight()));
			State->MinFootInAir = FMath::Min(State->MinFootInAir, Above);
			State->FootTrail.Add(Above);
			// The air frames too (negative times are before the touch-down is known: seconds since the jump), so a pop on the
			// landing frame itself can be read against the frames that led to it.
			UE_LOG(LogTemp, Display, TEXT("JUMPTRACE air %.3f hips %.1f foot %.1f bodyZ %.1f"), State->Age - State->JumpAt, Pelvis - State->GroundZ, Above,
				A->GetBody() ? A->GetBody()->GetRelativeLocation().Z : 0.0);
			const int32 Keep = FMath::Max(1, FMath::RoundToInt32(0.1f / FMath::Max(0.004f, Delta)));
			while (State->FootTrail.Num() > Keep)
			{
				State->FootTrail.RemoveAt(0);
			}
		}
		if (State->bWasJumping && !bJumping && !State->bLanded)
		{
			State->bLanded = true;
			State->LandedAt = State->Age;
			State->FootAtTouchdown = Above;
			for (const double F : State->FootTrail)
			{
				State->MaxFootLastTenth = FMath::Max(State->MaxFootLastTenth, F);
			}
		}
		State->bWasJumping = bJumping;
		if (State->bLanded && State->Age - State->LandedAt <= 0.6f && State->bHavePelvis && Moved > 0.0f)
		{
			const double Step = FMath::Abs(Pelvis - State->LastPelvisZ);
			State->MaxPelvisStepAfter = FMath::Max(State->MaxPelvisStepAfter, Step);
			State->MaxPelvisSpeedAfter = FMath::Max(State->MaxPelvisSpeedAfter, Step / Moved);
			// The time is the drawn body's own: the sum of the frames that moved it. Age is one frame ahead, by the length of
			// the frame now beginning; one of 132 ms made an honest sink look as late as that (PC 2026-12-28, 22 fps).
			const double Since = State->HipsAfter.Num() > 0 ? State->HipsAfter.Last().X + Moved : 0.0;
			State->HipsAfter.Add(FVector(Since, Pelvis - State->GroundZ, Moved));
		}
		if (State->bLanded && State->Age - State->LandedAt <= 1.6f)
		{
			// Hips relative to the ground: a dip, a rise of more than 3 cm, then a dip again is a second landing.
			const double Up = Pelvis - State->GroundZ;
			if (State->HighAfterLow < State->LowAfter + 3.0)
			{
				State->LowAfter = FMath::Min(State->LowAfter, Up);
				State->HighAfterLow = FMath::Max(State->HighAfterLow, Up);
				if (Up <= State->LowAfter)
				{
					State->HighAfterLow = Up;
				}
			}
			else
			{
				State->HighAfterLow = FMath::Max(State->HighAfterLow, Up);
				State->SecondDip = FMath::Max(State->SecondDip, State->HighAfterLow - Up);
			}
			const USkeletalMeshComponent* Mesh = A->GetBody();
			UE_LOG(LogTemp, Display, TEXT("JUMPTRACE %.3f hips %.1f foot %.1f bodyZ %.1f"), State->Age - State->LandedAt, Up, Above,
				Mesh ? Mesh->GetRelativeLocation().Z : 0.0);
		}
		State->LastPelvisZ = Pelvis;
		State->bHavePelvis = true;
	};

	const auto Report = [=, this](const TCHAR* Name)
	{
		const ASimPawnActor* A = Actor();
		Notes.Add(FString::Printf(TEXT("%s: %s; height %.0f cm; lower foot %.1f cm off the ground at the touchdown, up to %.1f cm in the last 0.1 s, "
									   "lowest in the air %.1f cm; hips after: fastest %.0f cm/s, biggest frame %.1f cm, second dip %.1f cm"),
			Name, A ? *A->GetLastJumpTiming() : TEXT("?"), State->MaxHeight, State->FootAtTouchdown, State->MaxFootLastTenth, State->MinFootInAir,
			State->MaxPelvisSpeedAfter, State->MaxPelvisStepAfter, State->SecondDip));
		// When the knees had taken up half of the sink after the touchdown.
		double Lowest = State->HipsAfter.Num() > 0 ? State->HipsAfter[0].Y : 0.0;
		for (const FVector& At : State->HipsAfter)
		{
			Lowest = FMath::Min(Lowest, At.Y);
		}
		const double Sink = State->HipsAfter.Num() > 0 ? State->HipsAfter[0].Y - Lowest : 0.0;
		double HalfSunkAt = 0.0;
		double LongestFrame = 0.0;  // on the way there
		const double Half = Lowest + 0.5 * Sink;
		for (int32 I = 0; I < State->HipsAfter.Num(); ++I)
		{
			const FVector& At = State->HipsAfter[I];
			LongestFrame = FMath::Max(LongestFrame, At.Z);
			if (At.Y <= Half)
			{
				// Passed between two frames: at the moment the line between them says.
				const FVector& Before = State->HipsAfter[FMath::Max(0, I - 1)];
				HalfSunkAt = Before.Y > At.Y ? FMath::Lerp(Before.X, At.X, (Before.Y - Half) / (Before.Y - At.Y)) : At.X;
				break;
			}
		}
		Notes.Add(FString::Printf(TEXT("%s: the hips sink %.1f cm, half of it %.3f s after the touchdown (longest frame then %.0f ms); %s"), Name, Sink, HalfSunkAt,
			LongestFrame * 1000.0, *State->Pops.Describe()));
		if (const USimPawnAnimInstance* Anim = A ? A->GetAnim() : nullptr)
		{
			const FSimPawnAnimStats& St = Anim->GetStats();
			Notes.Add(FString::Printf(TEXT("%s: settle layer so far: %d ended, %d started, %d pose jumps caught (worst %.0f deg), %d place jumps caught (worst %.1f cm)"),
				Name, St.SettlesEnded, St.SettlesStarted, St.SettlePosePops, St.SettleMaxPopDegrees, St.SettlePlacePops, St.SettleMaxPopCm));
		}
		// Only standing: walking and running hips bob with every stride anyway.
		if (State->SecondDip > 3.0 && FCString::Strcmp(Name, TEXT("jump_stand")) == 0)
		{
			Fail(FString::Printf(TEXT("%s: the hips came up and dipped %.1f cm again after the landing (a second landing)"), Name, State->SecondDip));
		}
		if (!State->bLanded)
		{
			Fail(FString::Printf(TEXT("%s: the jump never landed"), Name));
			return;
		}
		// Feet on the ground the moment the body is (the float: the body came down with the falling pose's feet held up).
		if (State->FootAtTouchdown > 8.0)
		{
			Fail(FString::Printf(TEXT("%s: the feet were %.1f cm off the ground when the body landed (a float)"), Name, State->FootAtTouchdown));
		}
		// Not through the ground either.
		if (State->MinFootInAir < -6.0)
		{
			Fail(FString::Printf(TEXT("%s: a foot went %.1f cm into the ground in the jump"), Name, -State->MinFootInAir));
		}
		// The knees take the weight at once: a body that lands on straight legs and drops a moment later is the glitch.
		if (Sink > 6.0 && HalfSunkAt > JumpSmokeHalfSunkBy + LongestFrame)
		{
			Fail(FString::Printf(TEXT("%s: the body landed on straight legs and sank %.1f cm only %.2f s later (a second landing)"), Name, Sink, HalfSunkAt));
		}
		// No snap (the hips jumped, a foot jumped): nothing far off the line its own speed takes it, and no faster than a
		// landing is. A flat 6 cm a frame, the check until 2026-12-22, is the landing's own speed at 50 frames a second.
		if (State->Pops.Broken())
		{
			Fail(FString::Printf(TEXT("%s: %s jumped %.1f cm off its line in one frame at %.2f s (a glitch)"), Name, *State->Pops.WorstBone.ToString(),
				State->Pops.WorstMiss, State->Pops.WorstAt));
		}
		if (State->MaxPelvisSpeedAfter > JumpSmokeHipsFastest)
		{
			Fail(FString::Printf(TEXT("%s: the hips went %.0f cm/s after the landing (a glitch; %.0f allowed)"), Name, State->MaxPelvisSpeedAfter, JumpSmokeHipsFastest));
		}
	};

	// 1. A flat map, the protagonist under direct control in third person, empty handed, the camera beside it.
	FPhase Setup;
	Setup.Name = TEXT("jump_setup");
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
		B->SetWorldOrigin(JumpSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetSpeed(1);
		State->Me = P->FindProtagonist();
		// The other colonists start in a ring round the protagonist: one stood in the run line and stopped the run and the
		// sprint, which jumped standing (PC test 4 2026-12-12: both played the standing landing). The protagonist alone.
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
		// Side on, so the feet and the ground show in the pictures.
		P->GetBody()->Look(FRotator::NormalizeAxis(90.0f - P->GetBody()->GetYaw()), -8.0f - P->GetBody()->GetPitch());
		P->GetBody()->SnapCamera();
	};
	Phases.Add(MoveTemp(Setup));

	struct FJumpKind
	{
		const TCHAR* Name;
		double Forward;
		bool bWalk;
		bool bSprint;
	};
	const FJumpKind Kinds[] = {
		{TEXT("jump_stand"), 0.0, false, false},
		{TEXT("jump_walk"), 1.0, true, false},
		{TEXT("jump_run"), 1.0, false, false},
		{TEXT("jump_sprint"), 1.0, false, true},
	};
	for (const FJumpKind& Kind : Kinds)
	{
		FPhase Jump;
		Jump.Name = Kind.Name;
		Jump.WarmupSeconds = 0.1f;
		Jump.MeasureSeconds = 4.0f;
		// The picture once the landing is measured (the jump goes up 1.5 s in and lands 0.65 to 0.9 s later): taking it makes
		// one frame of 90 to 280 ms, which hid the landing it was in the middle of.
		Jump.ScreenshotAt = 3.1f;
		const FJumpKind K = Kind;
		Jump.Setup = [=, this]()
		{
			State->Reset();
			State->bHaveGround = false;
			if (AProtagonistPawn* Body = Prot() ? Prot()->GetBody() : nullptr)
			{
				if (K.Forward != 0.0)
				{
					Body->SetScriptedInput(0.0, K.Forward, K.bWalk, K.bSprint);
				}
				else
				{
					Body->ClearScriptedInput();
				}
			}
		};
		Jump.OnFrame = [=]() { Watch(1.5f); };
		Jump.Verify = [=, this]()
		{
			Report(K.Name);
			if (K.Forward == 0.0 && State->bHaveGround)
			{
				State->StandGroundZ = State->GroundZ;
				State->bHaveStandGround = true;
			}
			if (AProtagonistPawn* Body = Prot() ? Prot()->GetBody() : nullptr)
			{
				Body->ClearScriptedInput();
			}
		};
		Phases.Add(MoveTemp(Jump));
	}

	// Falls (sneed 2026-12-14): every landing the sim has, from a fall off a ledge (ParkourSystem::runOffFrom puts the body
	// up there and lets it go): light (under rollFromM), crouched (let go higher), a roll on at a run and at a sprint, and
	// flat from high (hardFromM: down, hurt, the get-up). The no-pop rule watches every frame (SmokeTest.cpp); here the
	// feet at the touchdown, the hips after it, and that the body ends standing on the ground.
	struct FFallKind
	{
		const TCHAR* Name;
		float Height;  // m
		float Mps;     // the run off the edge, m/s
		float Seconds; // to measure
	};
	const FFallKind Falls[] = {
		{TEXT("fall_light"), 1.0f, 0.0f, 3.0f},
		{TEXT("fall_crouch"), 3.0f, 0.0f, 3.5f},
		{TEXT("fall_roll_run"), 3.0f, 4.0f, 4.0f},
		{TEXT("fall_roll_sprint"), 3.0f, 6.5f, 4.0f},
		{TEXT("fall_hard"), 6.0f, 0.0f, 9.0f},
	};
	for (const FFallKind& Kind : Falls)
	{
		FPhase Fall;
		Fall.Name = Kind.Name;
		// Long enough for the body to be put up at the height before the measuring (and the no-pop rule) starts.
		Fall.WarmupSeconds = 0.25f;
		Fall.MeasureSeconds = Kind.Seconds;
		Fall.ScreenshotAt = Kind.Seconds - 0.5f;
		const FFallKind K = Kind;
		Fall.Setup = [=, this]()
		{
			State->Reset();
			USimSubsystem* B = Bridge();
			AProtagonistPawn* Body = Prot() ? Prot()->GetBody() : nullptr;
			if (Body)
			{
				Body->ClearScriptedInput();
			}
			colony::Sim* Sim = B ? const_cast<colony::Sim*>(B->GetSim()) : nullptr;
			if (!Sim || State->Me == colony::kNoEntity || !Sim->things().registry().all_of<colony::Position>(State->Me))
			{
				Fail(FString::Printf(TEXT("%s: no game or no protagonist"), K.Name));
				return;
			}
			const colony::Position At = Sim->things().registry().get<colony::Position>(State->Me);
			const float Ground = Sim->map().heightAt(At.x, At.y);
			// Back the way the jumps went (towards where it started: clear ground).
			if (!Sim->parkour().runOffFrom(State->Me, At.x, At.y, Ground + K.Height, -1.0f, 0.0f, K.Mps, Sim->time().steps))
			{
				Fail(FString::Printf(TEXT("%s: the sim would not start the fall"), K.Name));
			}
			State->bJumped = true;  // (the Watch below: the fall is the jump)
		};
		Fall.OnFrame = [=, this]()
		{
			ASimPawnActor* A = Actor();
			const USkeletalMeshComponent* Mesh = A ? A->GetBody() : nullptr;
			if (!Mesh)
			{
				return;
			}
			const float Delta = GetWorld()->GetDeltaSeconds();
			// The body seen now was posed with the frame before's length.
			const float Moved = State->LastDelta;
			State->LastDelta = Delta;
			State->Age += Delta;
			if (State->Age < 0.25f)
			{
				return;  // the body put up at the height
			}
			const double Foot = LowerFoot(*A);
			const double Pelvis = Mesh->GetSocketLocation(TEXT("pelvis")).Z;
			if (Delta > 0.05f || Moved > 0.05f || Moved <= 0.0f)
			{
				State->Pops.Break();
			}
			else
			{
				const double Pop = State->Pops.AddTimed(Mesh, State->Age, Moved);
				if (State->bLanded && State->Age - State->LandedAt <= 1.5f)
				{
					State->PopAfter = FMath::Max(State->PopAfter, Pop);
					State->PopAfterShare = FMath::Max(State->PopAfterShare, State->Pops.FrameShare);  // a foot may stop harder than the hips
				}
			}
			// Landed: the actor stopped coming down (its height the same two frames running, after falling).
			if (!State->bLanded)
			{
				if (State->bHavePelvis && A->GetActorLocation().Z >= State->LastPelvisZ - 0.5 && State->Age > 0.4f)
				{
					State->bLanded = true;
					State->LandedAt = State->Age;
					State->FootAtTouchdown = Foot;  // made relative to the ground (the lowest the feet go after) in Verify
					State->GroundZ = Foot;
				}
				State->LastPelvisZ = A->GetActorLocation().Z;
				State->bHavePelvis = true;
			}
			else if (State->Age - State->LandedAt <= 1.6f)
			{
				State->GroundZ = FMath::Min(State->GroundZ, Foot);
				State->LowAfter = FMath::Min(State->LowAfter, Pelvis);
			}
		};
		Fall.Verify = [=, this]()
		{
			const ASimPawnActor* A = Actor();
			if (State->bLanded)
			{
				State->FootAtTouchdown -= State->GroundZ;
				State->LowAfter -= State->GroundZ;
			}
			const colony::Sim* Sim = Bridge() ? Bridge()->GetSim() : nullptr;
			Notes.Add(FString::Printf(TEXT("%s: %s; feet %.1f cm off the ground at the touchdown (%.2f s in); %.1f cm biggest pop in the 1.5 s after "
										   "(%.0f%% of allowed); hips lowest %.0f cm over the feet"),
				K.Name, *State->Pops.Describe(), State->FootAtTouchdown, State->LandedAt, State->PopAfter, State->PopAfterShare * 100.0, State->LowAfter));
			if (const USimPawnAnimInstance* Anim = A ? A->GetAnim() : nullptr)
			{
				const FSimPawnAnimStats& St = Anim->GetStats();
				Notes.Add(FString::Printf(TEXT("%s: settle layer so far: %d ended, %d started, %d pose jumps caught (worst %.0f deg), %d place jumps caught (worst %.1f cm)"),
					K.Name, St.SettlesEnded, St.SettlesStarted, St.SettlePosePops, St.SettleMaxPopDegrees, St.SettlePlacePops, St.SettleMaxPopCm));
			}
			if (!State->bLanded)
			{
				Fail(FString::Printf(TEXT("%s: the fall never landed"), K.Name));
			}
			if (State->PopAfterShare > 1.0)
			{
				FailFluid(FString::Printf(TEXT("%s: the body popped %.1f cm in one frame after the landing (%s)"), K.Name, State->PopAfter, *State->Pops.MostBone.ToString()));
			}
			if (State->bLanded && FMath::Abs(State->FootAtTouchdown) > 12.0)
			{
				FailFluid(FString::Printf(TEXT("%s: the feet were %.1f cm off the ground when the body landed"), K.Name, State->FootAtTouchdown));
			}
			if (Sim && State->Me != colony::kNoEntity && Sim->things().registry().any_of<colony::Traverse>(State->Me))
			{
				Fail(FString::Printf(TEXT("%s: still in the fall or its landing at the end"), K.Name));
			}
		};
		Phases.Add(MoveTemp(Fall));
	}
}
