// Smoke test `freehand` (sneed 2026-12-03, docs/design/free-hand.md): free hand mode on the protagonist. The hand
// reaches for points round the body (the hand bone must get to each reachable goal), then closes on a loose box lying in
// front with physics, lifts it, carries it to the side and lets it go (the box must rise with the hand and fall when let
// go). Pictures of the reach, the hold and the drop. sneed 2026-12-04: the view is first person while the mode is on (the
// camera in the eyes, the head folded away), the hand takes a sim item (steel) off the ground, holds it up and puts it
// down, and a third-person close-up of the reaching arm shows the twist bones spreading the forearm's turn.
#include "SmokeTest.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"

#include "CreatorPeople.h"
#include "FreeHandSubsystem.h"
#include "HoldDraw.h"
#include "MakeHumanAnimInstance.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "SimPicking.h"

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
		colony::Entity Item = colony::kNoEntity;
		colony::CellPos ItemCell;
		float ArmLengthBefore = 0.0f;
		float ReachFrom = -1.0f;  // phase time the hand began to reach for the steel (after stepping up to it)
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
	const auto Drawn = [=]() -> USkeletalMeshComponent* { ASimPawnActor* A = Pawns() ? Pawns()->FindPawn(State->Me) : nullptr; return A ? HoldDraw::VisibleMesh(*A) : nullptr; };
	// The first-person view and the twist bones, noted for a phase.
	const auto NoteView = [=, this](const TCHAR* Name, bool bWantFirst)
	{
		const AProtagonistPawn* Cam = Prot() ? Prot()->GetBody() : nullptr;
		USkeletalMeshComponent* Mesh = Drawn();
		UMakeHumanAnimInstance* Anim = Mesh ? Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance()) : nullptr;
		const bool bFirst = Cam && Cam->IsFreeHandView();
		const double FromHead = Cam && Mesh && Mesh->GetBoneIndex(TEXT("head")) != INDEX_NONE ? FVector::Dist(Cam->GetActorLocation(), Mesh->GetBoneLocation(TEXT("head"))) : -1.0;
		const float Roll = Anim ? Anim->TakeLargestTwistRoll() : -1.0f;
		Notes.Add(FString::Printf(TEXT("%s: first person %s, camera %.0f cm from the head bone, head hidden %s, largest limb roll the twist bones shared %.0f deg%s"), Name,
			bFirst ? TEXT("yes") : TEXT("no"), FromHead, Anim && Anim->IsHeadHidden() ? TEXT("yes") : TEXT("no"), Roll, Roll < 0.0f ? TEXT(" (this body has no twist bones: rebuild the bodies)") : TEXT("")));
		if (bWantFirst && (!bFirst || FromHead < 0.0 || FromHead > 30.0 || !Anim || !Anim->IsHeadHidden()))
		{
			Fail(FString::Printf(TEXT("%s: free hand mode is not looking through the eyes (first person %d, %.0f cm from the head, head hidden %d)"), Name,
				bFirst ? 1 : 0, FromHead, Anim && Anim->IsHeadHidden() ? 1 : 0));
		}
		if (!bWantFirst && (bFirst || (Anim && Anim->IsHeadHidden())))
		{
			Fail(FString::Printf(TEXT("%s: the view should be third person with the head shown"), Name));
		}
	};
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
	// In first person the camera is the eyes: tilt it to look at a point (pitch only, so a goal that moves with the body
	// can't chase the view round), or turn it to face a fixed point (the body turns with the view).
	const auto LookAtPoint = [=](const FVector& Target, bool bTurn)
	{
		AProtagonistPawn* Cam = Prot() ? Prot()->GetBody() : nullptr;
		if (!Cam || Target.IsZero())
		{
			return;
		}
		const FRotator Want = (Target - Cam->GetActorLocation()).Rotation();
		Cam->Look(bTurn ? FRotator::NormalizeAxis(static_cast<float>(Want.Yaw) - Cam->GetYaw()) : 0.0f, static_cast<float>(Want.Pitch) - Cam->GetPitch());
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
		Phase.OnFrame = [=]()
		{
			const FVector Goal = InFront(Copy.Forward, Copy.Side, Copy.Up);
			Hand()->SetScriptedReach(Goal, false);
			LookAtPoint(Goal, false);
		};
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
			NoteView(Copy.Name, true);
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
			LookAtPoint(Box->GetActorLocation(), false);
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
	Lift.OnFrame = [=]()
	{
		Hand()->SetScriptedReach(InFront(35.0f, 40.0f, 115.0f), true);
		LookAtPoint(InFront(35.0f, 40.0f, 115.0f), false);
	};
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
	};
	Phases.Add(MoveTemp(Drop));

	// 6. A stack of steel the sim owns on the ground in front: the hand goes to it and closes; the sim's pick-up puts it
	// in the hands and it is drawn in the palm.
	const auto ItemBox = [=](FBox& Out) -> bool
	{
		const USimSubsystem* B = Bridge();
		if (!B || State->Item == colony::kNoEntity)
		{
			return false;
		}
		const colony::ThingView* View = B->GetCurrentSnapshot().find(State->Item);
		if (!View)
		{
			// The stack laid down can merge into another or change its id as the sim steps: take the item nearest the
			// cell it was laid on (within a cell and a half).
			double BestD = 1.5;
			for (const colony::ThingView& T : B->GetCurrentSnapshot().things)
			{
				const double D = FVector2D::Distance(FVector2D(T.x, T.y), FVector2D(State->ItemCell.x + 0.5, State->ItemCell.y + 0.5));
				if (T.category == colony::ThingCategory::Item && T.level == State->ItemCell.level && D < BestD)
				{
					BestD = D;
					View = &T;
				}
			}
			State->Item = View ? View->id : State->Item;
		}
		return View && UFreeHandSubsystem::GetItemGripBox(*B, *View, Out);
	};
	FPhase Take;
	Take.Name = TEXT("freehand_item_take");
	Take.WarmupSeconds = 6.5f;
	Take.MeasureSeconds = 0.5f;
	Take.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		const colony::ThingView* Me = B ? B->GetCurrentSnapshot().find(State->Me) : nullptr;
		if (!B || !Me)
		{
			Fail(TEXT("freehand_item_take: no protagonist"));
			return;
		}
		// A neighbouring cell whose middle is within an arm's reach of where the body stands (cells are 1 m, so the
		// nearest middle not under the feet); the body then turns to face it.
		const colony::CellPos Own{FMath::FloorToInt32(Me->x), FMath::FloorToInt32(Me->y), Me->level};
		colony::CellPos Best = Own;
		double BestD = 1e9;
		for (int32 Dy = -1; Dy <= 1; ++Dy)
		{
			for (int32 Dx = -1; Dx <= 1; ++Dx)
			{
				const colony::CellPos C{Own.x + Dx, Own.y + Dy, Own.level};
				const double D = FVector2D::Distance(FVector2D(C.x + 0.5, C.y + 0.5), FVector2D(Me->x, Me->y));
				bool bTaken = false;  // a cell with other items (the landing's meals) would give the hand those instead
				for (const colony::ThingView& T : B->GetCurrentSnapshot().things)
				{
					bTaken = bTaken || (T.category == colony::ThingCategory::Item && FMath::FloorToInt32(T.x) == C.x && FMath::FloorToInt32(T.y) == C.y);
				}
				if (!bTaken && D >= 0.35 && D < BestD && B->GetSim()->map().inBounds(C))
				{
					BestD = D;
					Best = C;
				}
			}
		}
		// The box from the drop lies about where the steel goes: put it away so the hand closes on the steel.
		if (AActor* OldBox = State->Box.Get())
		{
			OldBox->Destroy();
		}
		State->ItemCell = Best;
		B->Submit(colony::SpawnThingCommand{"Steel", Best, 10});
		B->StepOnce();
		for (const colony::ThingView& T : B->GetCurrentSnapshot().things)
		{
			if (T.category == colony::ThingCategory::Item && FMath::FloorToInt32(T.x) == Best.x && FMath::FloorToInt32(T.y) == Best.y)
			{
				State->Item = T.id;
			}
		}
		if (State->Item == colony::kNoEntity)
		{
			Fail(TEXT("freehand_item_take: could not lay down the steel"));
		}
	};
	Take.OnFrame = [=, this]()
	{
		FBox Box;
		if (Hand()->IsHoldingItem())
		{
			Hand()->SetScriptedReach(InFront(35.0f, 25.0f, 60.0f), true);
		}
		else if (ItemBox(Box))
		{
			// Face it and look down at it, step up to it as a player would (cells are 1 m, so a free cell's stack can
			// lie beyond a kneeling arm), then reach down onto its near side and close the hand.
			LookAtPoint(Box.GetCenter(), true);
			ASimPawnActor* A = Pawns() ? Pawns()->FindPawn(State->Me) : nullptr;
			AProtagonistPawn* Walker = Prot() ? Prot()->GetBody() : nullptr;
			const FVector From = A ? A->GetActorLocation() : Box.GetCenter();
			const FBox Inner = Box.ExpandBy(FVector(-8.0, -8.0, 0.0));
			const FVector Near = Inner.GetClosestPointTo(FVector(From.X, From.Y, Box.Max.Z));
			const double Away = FVector2D::Distance(FVector2D(From), FVector2D(Near));
			if (State->ReachFrom < 0.0f)
			{
				const bool bClose = Away < 38.0 || PhaseTime > 4.0f;
				if (Walker)
				{
					if (bClose || PhaseTime < 0.6f)
					{
						Walker->ClearScriptedInput();
					}
					else
					{
						Walker->SetScriptedInput(0.0, 1.0, true);
					}
				}
				State->ReachFrom = bClose && PhaseTime >= 0.6f ? PhaseTime : -1.0f;
			}
			if (State->ReachFrom >= 0.0f)
			{
				Hand()->SetScriptedReach(FVector(Near.X, Near.Y, Box.Max.Z + 2.0), PhaseTime > State->ReachFrom + 2.0f);
			}
		}
	};
	Take.Verify = [=, this]()
	{
		if (AProtagonistPawn* Walker = Prot() ? Prot()->GetBody() : nullptr)
		{
			Walker->ClearScriptedInput();
		}
		const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Me);
		Notes.Add(FString::Printf(TEXT("freehand_item_take: the steel 10 at cell %d,%d; holding it %s, carried %d, refusal '%s', the hand bone %.0f cm from its goal"),
			State->ItemCell.x, State->ItemCell.y, Hand()->IsHoldingItem() ? TEXT("yes") : TEXT("no"), Me ? Me->carriedCount : -1, *Hand()->GetItemRefusal(),
			FVector::Dist(Hand()->GetHandBone(), Hand()->GetHandGoal())));
		FBox Box;
		const bool bBox = ItemBox(Box);
		Notes.Add(FString::Printf(TEXT("freehand_item_take: item box %s, the hand bone %.0f cm from it, the goal %.0f cm from it, grip closed %s, kneeling %s"),
			bBox ? TEXT("found") : TEXT("missing"), bBox ? FMath::Sqrt(Box.ComputeSquaredDistanceToPoint(Hand()->GetHandBone())) : -1.0,
			bBox ? FMath::Sqrt(Box.ComputeSquaredDistanceToPoint(Hand()->GetHandGoal())) : -1.0, Hand()->IsGripping() ? TEXT("yes") : TEXT("no"),
			Hand()->IsKneeling() ? TEXT("yes") : TEXT("no")));
		NoteView(TEXT("freehand_item_take"), true);
		if (!Hand()->IsHoldingItem() || !Me || Me->carriedCount <= 0)
		{
			Fail(FString::Printf(TEXT("freehand_item_take: the hand did not take the steel (%s)"), *Hand()->GetItemRefusal()));
		}
	};
	Phases.Add(MoveTemp(Take));

	// 7. Held up in front of the eyes.
	FPhase HoldUp;
	HoldUp.Name = TEXT("freehand_item_hold");
	HoldUp.WarmupSeconds = 1.5f;
	HoldUp.MeasureSeconds = 0.5f;
	HoldUp.OnFrame = [=]()
	{
		Hand()->SetScriptedReach(InFront(40.0f, 18.0f, 135.0f), true);
		LookAtPoint(InFront(40.0f, 18.0f, 135.0f), false);
	};
	HoldUp.Verify = [=, this]()
	{
		NoteView(TEXT("freehand_item_hold"), true);
		if (!Hand()->IsHoldingItem())
		{
			Fail(TEXT("freehand_item_hold: the steel was not kept in the hand"));
		}
	};
	Phases.Add(MoveTemp(HoldUp));

	// 8. Let go: it is put down on the cell under the hand.
	FPhase Put;
	Put.Name = TEXT("freehand_item_put");
	Put.WarmupSeconds = 1.5f;
	Put.MeasureSeconds = 0.5f;
	Put.OnFrame = [=]() { Hand()->SetScriptedReach(InFront(40.0f, 18.0f, 135.0f), false); };
	Put.Verify = [=, this]()
	{
		const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Me);
		int32 Lying = 0;
		for (const colony::ThingView& T : Bridge()->GetCurrentSnapshot().things)
		{
			Lying += T.category == colony::ThingCategory::Item && T.stackCount == 10 ? 1 : 0;
		}
		Notes.Add(FString::Printf(TEXT("freehand_item_put: carried %d, stacks of 10 on the ground %d"), Me ? Me->carriedCount : -1, Lying));
		if (Hand()->IsHoldingItem() || !Me || Me->carriedCount > 0)
		{
			Fail(TEXT("freehand_item_put: the steel was not put down when the hand opened"));
		}
	};
	Phases.Add(MoveTemp(Put));

	// 9. The reaching arm from close by in third person, the palm turned up (the forearm's turn shared by its twist bones):
	// the picture to check the arm bends as one, with no jointed pieces at the wrist, elbow or shoulder.
	FPhase Arm;
	Arm.Name = TEXT("freehand_arm_third");
	Arm.WarmupSeconds = 2.0f;
	Arm.MeasureSeconds = 0.5f;
	Arm.Setup = [=, this]()
	{
		if (IConsoleVariable* First = IConsoleManager::Get().FindConsoleVariable(TEXT("FreeHand.FirstPerson")))
		{
			First->Set(0, ECVF_SetByCode);
		}
		// From the front right of the body, close (the body faced the view in first person, so the camera's own yaw says
		// nothing about where the body faces).
		AProtagonistPawn* Cam = Prot() ? Prot()->GetBody() : nullptr;
		ASimPawnActor* A = Pawns() ? Pawns()->FindPawn(State->Me) : nullptr;
		if (Cam && A)
		{
			State->ArmLengthBefore = Cam->GetArmLength();
			Cam->SetArmLength(170.0f);
			Cam->Look(FRotator::NormalizeAxis(static_cast<float>(A->GetActorRotation().Yaw) - 140.0f - Cam->GetYaw()), -8.0f - Cam->GetPitch());
			Cam->SnapCamera();
		}
	};
	Arm.OnFrame = [=]() { Hand()->SetScriptedReach(InFront(42.0f, 30.0f, 118.0f), false); };
	Arm.Verify = [=, this]()
	{
		NoteView(TEXT("freehand_arm_third"), false);
		if (AProtagonistPawn* Cam = Prot() ? Prot()->GetBody() : nullptr; Cam && State->ArmLengthBefore > 0.0f)
		{
			Cam->SetArmLength(State->ArmLengthBefore);
		}
		if (IConsoleVariable* First = IConsoleManager::Get().FindConsoleVariable(TEXT("FreeHand.FirstPerson")))
		{
			First->Set(1, ECVF_SetByCode);
		}
		Hand()->ClearScriptedReach();
		Hand()->SetOn(false);
	};
	Phases.Add(MoveTemp(Arm));
}
