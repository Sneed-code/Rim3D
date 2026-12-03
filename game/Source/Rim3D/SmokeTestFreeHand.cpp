// Smoke test `freehand` (sneed 2026-12-03, docs/design/free-hand.md): free hand mode on the protagonist. The hand
// reaches for points round the body (the hand bone must get to each reachable goal), then closes on a loose box lying in
// front with physics, lifts it, carries it to the side and lets it go (the box must rise with the hand and fall when let
// go). Pictures of the reach, the hold and the drop.
#include "SmokeTest.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"

#include "CreatorPeople.h"
#include "FreeHandSubsystem.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Snapshot.h"

namespace
{
	const FVector FreeHandSmokeOrigin(-1850000.0, 0.0, 0.0);

	struct FFreeHandSmokeState
	{
		colony::Entity Me = colony::kNoEntity;
		TWeakObjectPtr<AActor> Box;
		FVector BoxStart = FVector::ZeroVector;
		double WorstMiss = 0.0;
		double BoxRise = 0.0;
		double BoxAfterDrop = 0.0;
		bool bHeld = false;
	};
}

void USmokeTestSubsystem::BuildFreeHandPhases()
{
	const TSharedRef<FFreeHandSmokeState> State = MakeShared<FFreeHandSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Prot = [this]() { return GetWorld()->GetSubsystem<UProtagonistSubsystem>(); };
	const auto Hand = [this]() { return GetWorld()->GetSubsystem<UFreeHandSubsystem>(); };
	const auto Pawns = [this]() { return GetWorld()->GetSubsystem<USimPawnSubsystem>(); };
	const auto Body = [=]() -> USkeletalMeshComponent* { ASimPawnActor* A = Pawns() ? Pawns()->FindPawn(State->Me) : nullptr; return A ? A->GetBody() : nullptr; };
	// A point in front of the body: Forward cm ahead, Side cm to its right, Up cm above the ground.
	const auto InFront = [=](float Forward, float Side, float Up) -> FVector
	{
		ASimPawnActor* A = Pawns() ? Pawns()->FindPawn(State->Me) : nullptr;
		if (!A)
		{
			return FVector::ZeroVector;
		}
		return A->GetActorLocation() + A->GetActorForwardVector() * Forward + A->GetActorRightVector() * Side + FVector(0.0, 0.0, Up);
	};

	// 1. The protagonist under direct control on a flat map, empty handed; free hand mode on.
	FPhase Setup;
	Setup.Name = TEXT("freehand_setup");
	Setup.WarmupSeconds = 4.0f;
	Setup.MeasureSeconds = 0.5f;
	Setup.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		UProtagonistSubsystem* P = Prot();
		if (!B || !P || !Pawns() || !Hand())
		{
			Fail(TEXT("USimSubsystem, UProtagonistSubsystem, USimPawnSubsystem or UFreeHandSubsystem did not start"));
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
		B->SetWorldOrigin(FreeHandSmokeOrigin);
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
		// The creator's woman, as in the gun range: a bare StartSim gives the protagonist no character-screen look, so it
		// would be drawn as the plain mannequin, which has no MakeHuman arms for the hand to move.
		{
			const colony::Snapshot& Snapshot = B->GetCurrentSnapshot();
			const colony::ThingView* View = Snapshot.find(State->Me);
			const FSimPawnLooks From = View && View->looks >= 0 ? USimPawnSubsystem::MakeLooks(Snapshot.looks[static_cast<size_t>(View->looks)], B->GetDefs().get()) : FSimPawnLooks();
			Pawns()->SetLooksOverride(State->Me, CreatorPeople::DefaultLooks(true, From));
		}
		// From the front right, so the reaching right arm shows (from the left a tree hid it).
		P->GetBody()->Look(FRotator::NormalizeAxis(-150.0f - P->GetBody()->GetYaw()), -12.0f - P->GetBody()->GetPitch());
		P->GetBody()->SnapCamera();
	};
	Setup.Verify = [=, this]()
	{
		if (!Hand()->SetOn(true))
		{
			Fail(FString::Printf(TEXT("freehand_setup: free hand mode would not come on (%s)"), *Hand()->GetLastRefusal()));
		}
	};
	Phases.Add(MoveTemp(Setup));

	// 2. Reaches: ahead at chest height, out to the side, low in front. The hand bone must get to each goal.
	struct FReach
	{
		const TCHAR* Name;
		float Forward, Side, Up;
	};
	const FReach Reaches[] = {
		{TEXT("freehand_reach_ahead"), 45.0f, 15.0f, 120.0f},
		{TEXT("freehand_reach_side"), 15.0f, 50.0f, 130.0f},
		{TEXT("freehand_reach_low"), 35.0f, 20.0f, 85.0f},
	};
	for (const FReach& R : Reaches)
	{
		FPhase Phase;
		Phase.Name = R.Name;
		Phase.WarmupSeconds = 1.2f;
		Phase.MeasureSeconds = 0.6f;
		const FReach Copy = R;
		Phase.Setup = [=]() { Hand()->SetScriptedReach(InFront(Copy.Forward, Copy.Side, Copy.Up), false); };
		Phase.OnFrame = [=]() { Hand()->SetScriptedReach(InFront(Copy.Forward, Copy.Side, Copy.Up), false); };
		Phase.Verify = [=, this]()
		{
			if (!Hand()->IsOn())
			{
				Fail(FString::Printf(TEXT("%s: free hand mode is off"), Copy.Name));
				return;
			}
			const double Miss = FVector::Dist(Hand()->GetHandBone(), Hand()->GetHandGoal());
			State->WorstMiss = FMath::Max(State->WorstMiss, Miss);
			Notes.Add(FString::Printf(TEXT("%s: the hand bone %.1f cm from its goal"), Copy.Name, Miss));
			if (Miss > 10.0)
			{
				Fail(FString::Printf(TEXT("%s: the hand stayed %.1f cm from where it reached"), Copy.Name, Miss));
			}
		};
		Phases.Add(MoveTemp(Phase));
	}

	// 3. A loose 20 cm box on the ground in front: the hand goes to it and closes.
	FPhase Grab;
	Grab.Name = TEXT("freehand_grab");
	Grab.WarmupSeconds = 2.6f;
	Grab.MeasureSeconds = 0.5f;
	Grab.Setup = [=, this]()
	{
		UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		FVector At = InFront(40.0f, 18.0f, 0.0f);
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		// The drawn ground has no physics collision (ragdolls and gibs bring their own floor), so the box gets one: a
		// thin slab on the height map's ground under it.
		if (const USimSubsystem* B = Bridge(); B && B->GetSim())
		{
			const FVector Here = (At - B->GetWorldOrigin()) / 100.0;
			At.Z = B->SimToWorld(static_cast<float>(Here.X), static_cast<float>(Here.Y), 0).Z;
		}
		if (Cube)
		{
			AActor* Floor = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform(At - FVector(0.0, 0.0, 5.0)), Params);
			UStaticMeshComponent* Slab = Floor ? NewObject<UStaticMeshComponent>(Floor) : nullptr;
			if (Slab)
			{
				Floor->SetRootComponent(Slab);
				Slab->SetStaticMesh(Cube);
				Slab->SetWorldScale3D(FVector(3.0, 3.0, 0.1));
				Slab->SetCollisionProfileName(TEXT("BlockAll"));
				Slab->SetVisibility(false);
				Slab->RegisterComponent();
				Floor->SetActorLocation(At - FVector(0.0, 0.0, 5.0));
			}
		}
		At.Z += 12.0;
		AActor* Box = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform(At), Params);
		if (!Cube || !Box)
		{
			Fail(TEXT("freehand_grab: could not make the box"));
			return;
		}
		UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Box);
		Box->SetRootComponent(Mesh);
		Mesh->SetStaticMesh(Cube);
		Mesh->SetWorldScale3D(FVector(0.2));
		Mesh->SetCollisionProfileName(TEXT("PhysicsActor"));
		Mesh->RegisterComponent();
		Box->SetActorLocation(At);
		Mesh->SetSimulatePhysics(true);
		Mesh->SetMassOverrideInKg(NAME_None, 2.0f, true);
		State->Box = Box;
		State->BoxStart = At;
		Hand()->SetScriptedReach(At + FVector(0.0, 0.0, 4.0), false);
	};
	Grab.OnFrame = [=, this]()
	{
		if (AActor* Box = State->Box.Get())
		{
			// Open hand down onto the box, then close it.
			Hand()->SetScriptedReach(Box->GetActorLocation() + FVector(0.0, 0.0, 4.0), PhaseTime > 2.0f);
		}
	};
	Grab.Verify = [=, this]()
	{
		Notes.Add(FString::Printf(TEXT("freehand_grab: %s, the hand bone %.0f cm from the box"), Hand()->IsKneeling() ? TEXT("kneeling") : TEXT("standing"),
			State->Box.IsValid() ? FVector::Dist(Hand()->GetHandBone(), State->Box->GetActorLocation()) : -1.0));
		State->bHeld = Hand()->IsHolding();
		Notes.Add(FString::Printf(TEXT("freehand_grab: holding %s"), State->bHeld ? *GetNameSafe(Hand()->GetHeld()) : TEXT("nothing")));
		if (!State->bHeld)
		{
			Fail(TEXT("freehand_grab: closing the hand on the box did not take hold of it"));
		}
	};
	Phases.Add(MoveTemp(Grab));

	// 4. Lift and carry it up to chest height and out to the side.
	FPhase Lift;
	Lift.Name = TEXT("freehand_lift");
	Lift.WarmupSeconds = 1.5f;
	Lift.MeasureSeconds = 0.5f;
	Lift.OnFrame = [=]() { Hand()->SetScriptedReach(InFront(35.0f, 40.0f, 115.0f), true); };
	Lift.Verify = [=, this]()
	{
		const AActor* Box = State->Box.Get();
		State->BoxRise = Box ? Box->GetActorLocation().Z - State->BoxStart.Z : 0.0;
		Notes.Add(FString::Printf(TEXT("freehand_lift: the box rose %.0f cm"), State->BoxRise));
		if (State->BoxRise < 40.0)
		{
			Fail(FString::Printf(TEXT("freehand_lift: the box only rose %.0f cm with the hand"), State->BoxRise));
		}
	};
	Phases.Add(MoveTemp(Lift));

	// 5. Let go: it falls.
	FPhase Drop;
	Drop.Name = TEXT("freehand_drop");
	Drop.WarmupSeconds = 1.5f;
	Drop.MeasureSeconds = 0.5f;
	Drop.OnFrame = [=]() { Hand()->SetScriptedReach(InFront(35.0f, 40.0f, 115.0f), false); };
	Drop.Verify = [=, this]()
	{
		const AActor* Box = State->Box.Get();
		State->BoxAfterDrop = Box ? Box->GetActorLocation().Z - State->BoxStart.Z : 0.0;
		Notes.Add(FString::Printf(TEXT("freehand_drop: holding %s, the box %.0f cm above where it started"), Hand()->IsHolding() ? TEXT("yes") : TEXT("no"),
			State->BoxAfterDrop));
		if (Hand()->IsHolding() || State->BoxAfterDrop > 25.0)
		{
			Fail(TEXT("freehand_drop: the box did not fall when the hand opened"));
		}
		Hand()->ClearScriptedReach();
		Hand()->SetOn(false);
	};
	Phases.Add(MoveTemp(Drop));
}
