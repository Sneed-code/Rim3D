// Smoke test `fights` (task U11): shooting and fighting on screen, in the game, offscreen.
//
// The scene is held still so that nothing depends on who walks where: no trees, six drafted targets in a row 12 m east, one 12 m
// west, the colonists drafted out of the way. (Left to themselves the targets stroll up to the shooter and behind them.)
// Nothing is judged by the frame rate either: what must happen is waited for (Phase.Ready), and "limp" by how long it is wrong.
#include "SmokeTest.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"

#include "BloodSubsystem.h"
#include "FightSubsystem.h"
#include "GunFlashSubsystem.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Health.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <vector>

namespace
{
	const FVector FightSmokeOrigin(300000.0, 0.0, 0.0);
	constexpr int32 FightSmokeTargets = 6;      // in the row east; about three are used up before the ragdoll phase
	constexpr int32 FightSmokeRange = 12;       // metres to the row, and to the one behind
	constexpr int32 FightSmokeSide = 4;         // fighters a side in the firefight
	constexpr int32 FightSmokeEnoughShots = 12;
	constexpr int32 FightSmokeEnoughHeads = 5;
	constexpr float FightSmokeMaxOff = 75.0f;   // degrees between the drawn body and its shot (the game turns it to within 50 first)
	constexpr int64 FightSmokeLimpSteps = 45;   // a body may be drawn wrongly limp or standing this long (1.5 s), no longer

	// How high a component is above its actor's feet (cm), whatever it hangs from (a held gun hangs from the hand bone).
	double FightSmokeHeight(const USceneComponent& Component)
	{
		const AActor* Owner = Component.GetOwner();
		if (!Owner)
		{
			return Component.GetRelativeLocation().Z;
		}
		FTransform Frame = Owner->GetActorTransform();
		Frame.SetScale3D(FVector::OneVector);
		return Frame.InverseTransformPosition(Component.GetComponentLocation()).Z;
	}

	struct FFightSmokeState
	{
		colony::Entity Protagonist = colony::kNoEntity;
		TArray<colony::Entity> Dummies;  // the row east, from left to right
		colony::Entity Behind = colony::kNoEntity;
		colony::Entity Rifle = colony::kNoEntity;  // the one on the ground for E
		TSet<uint32> Known;
		colony::Entity Target = colony::kNoEntity;
		TArray<colony::Entity> Raiders;
		TArray<colony::Entity> Defenders;
		FVector2D Start = FVector2D::ZeroVector;

		// Phase bookkeeping.
		int32 EquipStage = 0;
		int64 StageStep = 0;
		bool bReloadSeen = false;
		bool bPaused = false;
		bool bFightSetUp = false;
		int64 HitStep = -1;  // the step at which a bullet was seen to hit
		float TracerDistanceAtPause = 0.0f;
		int32 PausedFrames = -1;  // frames drawn since the pause, until the shot was measured standing (-1: not counting)
		int32 TracersAtPause = 0;
		int32 ParticlesAtPause = 0;
		int32 BloodAtPause = 0;
		bool bLeanSeen = false;
		bool bFlashAtPause = false;
		int32 LastShots = 0;
		float WorstOff = 0.0f;  // the furthest the drawn body faced from a shot, degrees
		// Who is drawn limp and shouldn't be, or the other way round: since which step, and in how many frames.
		TMap<uint32, TPair<int64, int32>> WrongSince;
		FString LimpFault;
		int32 ShotsAtStart = 0;
		int32 HitsAtStart = 0;
		int32 PawnHitsAtStart = 0;
		int32 FlashesAtStart = 0;
		int32 TracersAtStart = 0;
		int32 ReactionsAtStart = 0;
		int32 BodyDecalsAtStart = 0;
		int32 GroundDecalsAtStart = 0;
		int32 RagdollsAtStart = 0;
		int32 ImpactsAtStart = 0;
		int32 HitLogAtStart = 0;
		int32 PawnImpactsAtStart = 0;
		int32 MarkersAtStart = 0;
		int32 FireOrdersAtStart = 0;
		int32 MaxTracers = 0;
		int32 MaxParticles = 0;
		float StartHeightCm = 0.0f;
		FVector DummyLocation = FVector::ZeroVector;
	};

	const colony::ThingView* FightSmokeFind(const USimSubsystem& Bridge, colony::Entity Thing)
	{
		return Thing == colony::kNoEntity ? nullptr : Bridge.GetCurrentSnapshot().find(Thing);
	}

	bool FightSmokeAlive(const USimSubsystem& Bridge, colony::Entity Thing)
	{
		const colony::ThingView* View = FightSmokeFind(Bridge, Thing);
		return View && !View->downed && !View->dead;
	}

	/** Whether a body should lie limp, by the game's own rule (UFightSubsystem::SyncPawns): a crawler doesn't, unless it is carried. */
	bool FightSmokeLimp(const colony::ThingView& View)
	{
		return View.dead || (View.downed && (!View.crawling || View.carriedBy != colony::kNoEntity));
	}

	/** Items on the map made from this def. */
	TArray<colony::Entity> FightSmokeItems(const USimSubsystem& Bridge, const char* DefName)
	{
		TArray<colony::Entity> Found;
		if (!Bridge.GetDefs())
		{
			return Found;
		}
		for (const colony::ThingView& View : Bridge.GetCurrentSnapshot().things)
		{
			if (View.category == colony::ThingCategory::Item && View.def.valid() && Bridge.GetDefs()->get(View.def).defName() == DefName)
			{
				Found.Add(View.id);
			}
		}
		return Found;
	}
}

void USmokeTestSubsystem::BuildFightsPhases()
{
	const TSharedRef<FFightSmokeState> State = MakeShared<FFightSmokeState>();

	const auto AddPhase = [this](const TCHAR* Name, TFunction<void()> Setup, float Warm, float Measure, TFunction<void()> EveryFrame, TFunction<void()> Check)
	{
		FPhase Phase;
		Phase.Name = Name;
		Phase.Setup = MoveTemp(Setup);
		Phase.WarmupSeconds = Warm;
		Phase.MeasureSeconds = Measure;
		Phase.OnFrame = MoveTemp(EveryFrame);
		Phase.Verify = MoveTemp(Check);
		Phases.Add(MoveTemp(Phase));
	};

	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Prot = [this]() { return GetWorld()->GetSubsystem<UProtagonistSubsystem>(); };
	const auto Fight = [this]() { return GetWorld()->GetSubsystem<UFightSubsystem>(); };
	const auto Pawns = [this]() { return GetWorld()->GetSubsystem<USimPawnSubsystem>(); };

	// Turns the player's view so the crosshair is on a pawn's chest.
	const auto AimAt = [=](colony::Entity Target) -> bool
	{
		USimSubsystem* B = Bridge();
		UProtagonistSubsystem* P = Prot();
		FVector Where;
		if (!B || !P || !P->IsDirectMode() || !B->GetBlendedLocation(Target, Where))
		{
			return false;
		}
		AProtagonistPawn* Body = P->GetBody();
		const FRotator Wanted = (Where + FVector(0.0, 0.0, 125.0) - Body->GetViewLocation()).Rotation();
		Body->Look(FRotator::NormalizeAxis(Wanted.Yaw - Body->GetYaw()), Wanted.Pitch - Body->GetPitch());
		Body->SnapCamera();
		return true;
	};

	// The first of the row still standing.
	const auto PickTarget = [=]() -> colony::Entity
	{
		for (const colony::Entity Dummy : State->Dummies)
		{
			if (FightSmokeAlive(*Bridge(), Dummy))
			{
				return Dummy;
			}
		}
		return colony::kNoEntity;
	};

	// A camera to the side of the line between the protagonist and a point, looking at the point between.
	const auto SideCamera = [=, this](const FVector& A, const FVector& B, double Side, double Height)
	{
		const FVector Middle = (A + B) * 0.5;
		const FVector Along = (B - A).GetSafeNormal2D();
		const FVector Out = FVector::CrossProduct(FVector::UpVector, Along);
		const FVector Eye = Middle + Out * Side + FVector(0.0, 0.0, Height);
		ViewFrom(Eye, (Middle + FVector(0.0, 0.0, 110.0) - Eye).Rotation());
	};

	const auto Snapshot = [=](colony::Entity Thing) { return FightSmokeFind(*Bridge(), Thing); };

	// Every frame of a shooting phase: when a shot has gone, how far the drawn body faces from the one it was aimed at.
	const auto WatchFacing = [=]()
	{
		const int32 Shots = Fight()->GetShotsSeen();
		if (Shots == State->LastShots)
		{
			return;
		}
		State->LastShots = Shots;
		const ASimPawnActor* Actor = Pawns()->FindPawn(State->Protagonist);
		FVector Them;
		if (Actor && Bridge()->GetBlendedLocation(State->Target, Them))
		{
			const double Way = (Them - Actor->GetActorLocation()).Rotation().Yaw;
			State->WorstOff = FMath::Max(State->WorstOff, static_cast<float>(FMath::Abs(FRotator::NormalizeAxis(Actor->GetActorRotation().Yaw - Way))));
		}
	};

	// Every frame of a phase where people go down. One frame wrong is no fault (the smoke looks before the fight's own tick), and
	// somebody thrown or punted is limp for a moment though the sim has them up; what stays wrong is one.
	const auto WatchLimp = [=]()
	{
		const int64 Now = Bridge()->GetSteps();
		for (const colony::ThingView& Each : Bridge()->GetCurrentSnapshot().things)
		{
			const ASimPawnActor* Other = Each.category == colony::ThingCategory::Pawn ? Pawns()->FindPawn(Each.id) : nullptr;
			if (!Other)
			{
				continue;
			}
			const uint32 Id = static_cast<uint32>(entt::to_integral(Each.id));
			if (Other->IsRagdoll() == FightSmokeLimp(Each) || Other->IsPunted())
			{
				State->WrongSince.Remove(Id);
				continue;
			}
			TPair<int64, int32>& Since = State->WrongSince.FindOrAdd(Id, TPair<int64, int32>(Now, 0));
			++Since.Value;
			if (State->LimpFault.IsEmpty() && Now - Since.Key > FightSmokeLimpSteps && Since.Value >= 4)
			{
				State->LimpFault = FString::Printf(TEXT("pawn #%u is %s%s%s in the sim but drawn %s for %lld steps"), Id, Each.dead ? TEXT("dead") : Each.downed ? TEXT("down") : TEXT("up"),
					Each.crawling ? TEXT(", crawling") : TEXT(""), Each.knockedDown ? TEXT(", knocked over") : TEXT(""), Other->IsRagdoll() ? TEXT("limp") : TEXT("not limp"), Now - Since.Key);
			}
		}
	};

	const auto MarkBaselines = [=]()
	{
		UFightSubsystem* F = Fight();
		State->ShotsAtStart = F->GetShotsSeen();
		State->HitsAtStart = F->GetHitsSeen();
		State->PawnHitsAtStart = F->GetPawnHitsSeen();
		State->FlashesAtStart = F->GetFlashes();
		State->TracersAtStart = F->GetTracersSpawned();
		State->ReactionsAtStart = F->GetHitReactions();
		State->BodyDecalsAtStart = F->GetBodyDecals();
		State->GroundDecalsAtStart = F->GetGroundDecals();
		State->RagdollsAtStart = F->GetRagdollsStarted();
		State->ImpactsAtStart = F->GetImpacts();
		State->PawnImpactsAtStart = F->GetImpactsOfKind(colony::ProjectileHitKind::Pawn);
		State->MarkersAtStart = F->GetHitMarkers();
		State->FireOrdersAtStart = F->GetFireOrders();
		State->MaxTracers = 0;
		State->MaxParticles = 0;
		State->LastShots = State->ShotsAtStart;
		State->WorstOff = 0.0f;
	};

	// 1. A sim with the Crashlanded start, the trees out of the way, and the people and the rifle put where they are needed.
	AddPhase(TEXT("start"), [=, this]()
	{
		USimSubsystem* B = Bridge();
		UProtagonistSubsystem* P = Prot();
		if (!B || !P || !Fight() || !Pawns())
		{
			Fail(TEXT("setup: USimSubsystem, UProtagonistSubsystem, UFightSubsystem or USimPawnSubsystem did not start"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 128;
		Options.bFlatMap = true;
		Options.Scenario = TEXT("Crashlanded");
		B->SetWorldOrigin(FightSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("setup: the game's data did not load"));
			return;
		}
		for (const std::string& Problem : B->GetSim()->setupErrors())
		{
			Fail(FString::Printf(TEXT("setup: sim setup: %s"), UTF8_TO_TCHAR(Problem.c_str())));
		}
		B->SetSpeed(1);
		State->Protagonist = P->FindProtagonist();
		const colony::ThingView* Me = Snapshot(State->Protagonist);
		if (!Me)
		{
			Fail(TEXT("setup: no protagonist"));
			return;
		}
		State->Start = FVector2D(Me->x, Me->y);
		if (colony::Sim* Sim = const_cast<colony::Sim*>(B->GetSim()))
		{
			for (int32 Y = 0; Y < Options.MapSize; ++Y)
			{
				for (int32 X = 0; X < Options.MapSize; ++X)
				{
					const colony::CellPos C{X, Y, 0};
					if (Sim->plants().has(C) && Sim->defs().get(Sim->plants().defAt(C)).defName() != "Plant_Grass")
					{
						Sim->plants().remove(C);
					}
				}
			}
		}
		for (const colony::ThingView& View : B->GetCurrentSnapshot().things)
		{
			State->Known.Add(static_cast<uint32>(entt::to_integral(View.id)));
		}
		const colony::CellPos Here{FMath::FloorToInt32(Me->x), FMath::FloorToInt32(Me->y), 0};
		for (int32 I = 0; I < FightSmokeTargets; ++I)
		{
			B->Submit(colony::SpawnThingCommand{"Human", colony::CellPos{Here.x + FightSmokeRange, Here.y - FightSmokeTargets + 1 + I * 2, 0}});
		}
		B->Submit(colony::SpawnThingCommand{"Human", colony::CellPos{Here.x - FightSmokeRange, Here.y, 0}});
		B->Submit(colony::SpawnThingCommand{"Gun_BoltActionRifle", colony::CellPos{Here.x + 1, Here.y, 0}, 1});
		B->StepOnce();
		// Drafted at once, before anyone has walked off: they stand where they are.
		int32 Parked = 0;
		for (const colony::ThingView& View : B->GetCurrentSnapshot().things)
		{
			const bool bNew = !State->Known.Contains(static_cast<uint32>(entt::to_integral(View.id)));
			// (`Me` points into the snapshot of before the step.)
			if (View.category == colony::ThingCategory::Pawn && bNew && View.def.valid() && B->GetDefs()->get(View.def).defName() == "Human")
			{
				if (View.x < State->Start.X)
				{
					State->Behind = View.id;
				}
				else
				{
					State->Dummies.Add(View.id);
				}
				B->Submit(colony::DraftCommand{View.id, true});
			}
			else if (View.category == colony::ThingCategory::Pawn && View.id != State->Protagonist && B->GetSim()->colonistOf(View.id))
			{
				State->Defenders.Add(View.id);
				B->Submit(colony::DraftCommand{View.id, true});
				B->Submit(colony::MoveOrderCommand{View.id, colony::CellPos{Here.x - 4, Here.y + 10 + 2 * Parked++, 0}});
			}
			else if (View.category == colony::ThingCategory::Item && bNew && View.def.valid() && B->GetDefs()->get(View.def).defName() == "Gun_BoltActionRifle")
			{
				State->Rifle = View.id;
			}
		}
		State->Dummies.Sort([&](colony::Entity L, colony::Entity R) { return Snapshot(L)->y < Snapshot(R)->y; });
		Fight()->SetShowHitboxes(false);
	}, 1.0f, 0.5f, nullptr, [=, this]()
	{
		if (State->Dummies.Num() != FightSmokeTargets || State->Behind == colony::kNoEntity || State->Rifle == colony::kNoEntity || State->Defenders.Num() < FightSmokeSide)
		{
			Fail(FString::Printf(TEXT("start: %d of %d targets in the row, %s behind, %s on the ground, %d colonists beside the protagonist"), State->Dummies.Num(), FightSmokeTargets,
				State->Behind == colony::kNoEntity ? TEXT("nobody") : TEXT("one"), State->Rifle == colony::kNoEntity ? TEXT("no rifle") : TEXT("a rifle"), State->Defenders.Num()));
		}
	});

	// 1b. The protagonist is taken over in third person, looking east.
	AddPhase(TEXT("setup"), [=, this]()
	{
		UProtagonistSubsystem* P = Prot();
		if (!P->EnterDirectMode(State->Protagonist))
		{
			Fail(TEXT("setup: could not take control of the protagonist"));
			return;
		}
		P->GetBody()->SetFirstPerson(false);
		P->GetBody()->Look(FRotator::NormalizeAxis(-P->GetBody()->GetYaw()), -5.0f - P->GetBody()->GetPitch());
		P->GetBody()->SnapCamera();
	}, 2.0f, 0.5f, nullptr, [=, this]()
	{
		USimSubsystem* B = Bridge();
		const colony::ThingView* Me = Snapshot(State->Protagonist);
		if (!Me || B->GetSim()->controlledPawn() != State->Protagonist || !Prot()->IsDirectMode())
		{
			Fail(TEXT("setup: the protagonist is not under direct control"));
			return;
		}
		for (const colony::Entity Dummy : State->Dummies)
		{
			const colony::ThingView* View = Snapshot(Dummy);
			if (!View || !Pawns()->FindPawn(Dummy))
			{
				Fail(TEXT("setup: a target has no pawn actor"));
			}
			else if (FMath::Abs(View->x - Me->x - FightSmokeRange) > 2.0f)
			{
				Fail(FString::Printf(TEXT("setup: a target stands %.1f m east of the protagonist, not %d: it walked off though drafted"), View->x - Me->x, FightSmokeRange));
			}
		}
		if (!Me->weapon.valid())
		{
			Fail(TEXT("setup: the protagonist did not come out of the crash with a gun in hand"));
		}
		if (Fight()->GetShotsSeen() != 0 || Fight()->GetActiveTracers() != 0)
		{
			Fail(TEXT("setup: shots or tracers before anything was fired"));
		}
	});

	// 2. E picks up the rifle on the ground in place of the one in hand, the crosshair finds a pawn, C crouches and stands up again.
	AddPhase(TEXT("equip_and_aim"), [=, this]()
	{
		if (!Fight()->EquipNearest())
		{
			Fail(TEXT("equip_and_aim: E found no gun though a rifle lies a metre away"));
		}
		State->Target = State->Dummies.IsValidIndex(FightSmokeTargets / 2) ? State->Dummies[FightSmokeTargets / 2] : colony::kNoEntity;
		State->EquipStage = 0;
		State->StageStep = Bridge()->GetSteps();
	}, 2.0f, 1.5f, [=, this]()
	{
		AimAt(State->Target);
		const colony::ThingView* Me = Snapshot(State->Protagonist);
		if (!Me || !Me->weapon.valid())
		{
			return;
		}
		UFightSubsystem* F = Fight();
		const int64 Waited = Bridge()->GetSteps() - State->StageStep;
		if (State->EquipStage == 0 && Waited >= 45)
		{
			State->EquipStage = 1;
			State->StageStep = Bridge()->GetSteps();
			if (!F->ToggleCrouch())
			{
				Fail(TEXT("equip_and_aim: C (crouch) did nothing"));
			}
		}
		else if (State->EquipStage == 1 && Waited >= 45)
		{
			State->EquipStage = 2;
			State->StageStep = Bridge()->GetSteps();
			if (Me->stance != colony::Stance::Crouching)
			{
				Fail(TEXT("equip_and_aim: the sim does not have the protagonist crouching a second and a half after C"));
			}
			if (const UStaticMeshComponent* Gun = F->GetHeldGun(State->Protagonist); !Gun || FightSmokeHeight(*Gun) > 100.0)
			{
				Fail(TEXT("equip_and_aim: the held gun did not come down with the crouch"));
			}
			F->ToggleCrouch();
		}
		else if (State->EquipStage == 2 && Waited >= 45)
		{
			State->EquipStage = 3;
		}
	}, [=, this]()
	{
		USimSubsystem* B = Bridge();
		UFightSubsystem* F = Fight();
		const colony::ThingView* Me = Snapshot(State->Protagonist);
		if (!Me || !Me->weapon.valid())
		{
			Fail(TEXT("equip_and_aim: the protagonist holds no gun after E"));
			return;
		}
		if (FightSmokeItems(*B, "Gun_BoltActionRifle").Contains(State->Rifle))
		{
			Fail(TEXT("equip_and_aim: the rifle still lies on the ground after E"));
		}
		if (Me->stance != colony::Stance::Standing)
		{
			Fail(TEXT("equip_and_aim: the protagonist did not stand up again"));
		}
		const UStaticMeshComponent* Gun = F->GetHeldGun(State->Protagonist);
		if (!Gun || !Gun->IsVisible() || FightSmokeHeight(*Gun) < 100.0)
		{
			Fail(TEXT("equip_and_aim: no placeholder gun at the protagonist's chest"));
		}
		if (F->GetHeldGuns() < 1)
		{
			Fail(TEXT("equip_and_aim: no held guns drawn"));
		}
		FVector Point;
		colony::Entity Looked = colony::kNoEntity;
		if (!F->ComputeAimPoint(Point, &Looked))
		{
			Fail(TEXT("equip_and_aim: the crosshair gave no aim point"));
			return;
		}
		// The crosshair must be on the body of the pawn it was turned to.
		FVector Chest;
		const bool bFound = Looked != colony::kNoEntity && B->GetBlendedLocation(Looked, Chest);
		const double Gap = bFound ? FVector::Dist(Point, Chest + FVector(0.0, 0.0, 100.0)) : 1.0e9;
		if (Looked != State->Target || Gap > 130.0)
		{
			Fail(FString::Printf(TEXT("equip_and_aim: the crosshair found %s (%.0f cm from the middle of that pawn)"), Looked == State->Target ? TEXT("its pawn") : bFound ? TEXT("another pawn") : TEXT("no pawn"), Gap));
		}
		Notes.Add(FString::Printf(TEXT("equip_and_aim: E picked up the rifle; crosshair %.0f cm from the middle of its pawn"), Gap));
	});
	Phases.Last().Ready = [=]() { return State->EquipStage == 3; };

	// 3. Hold the trigger on the row, one pawn after the other: orders go to the sim, shots, flashes, tracers, impacts, wounds.
	AddPhase(TEXT("fire_at_pawn"), [=, this]()
	{
		MarkBaselines();
		State->Target = PickTarget();
		State->bReloadSeen = false;
	}, 10.0f, 4.0f, [=, this]()
	{
		USimSubsystem* B = Bridge();
		UFightSubsystem* F = Fight();
		WatchFacing();
		State->Target = FightSmokeAlive(*B, State->Target) ? State->Target : PickTarget();
		if (State->Target == colony::kNoEntity)
		{
			return;
		}
		AimAt(State->Target);
		if (F->GetShotsSeen() - State->ShotsAtStart >= FightSmokeEnoughShots)
		{
			return;  // enough, however long a slow PC makes this phase: the later ones need somebody standing
		}
		// Every frame is the trigger (a gun that runs dry reloads by itself, docs/design/reloading.md).
		F->Fire();
		State->MaxTracers = FMath::Max(State->MaxTracers, F->GetActiveTracers());
		State->MaxParticles = FMath::Max(State->MaxParticles, F->GetActiveParticles());
		const colony::ThingView* Me = Snapshot(State->Protagonist);
		State->bReloadSeen = State->bReloadSeen || (Me && ((Me->refillSteps > 0 && Me->refillLeft > 0) || Me->reloading));
	}, [=, this]()
	{
		UFightSubsystem* F = Fight();
		const int32 Shots = F->GetShotsSeen() - State->ShotsAtStart;
		const int32 PawnHits = F->GetPawnHitsSeen() - State->PawnHitsAtStart;
		if (Shots < 3)
		{
			Fail(FString::Printf(TEXT("fire_at_pawn: only %d shots in 14 s of holding the trigger"), Shots));
		}
		if (F->GetFireOrders() - State->FireOrdersAtStart < Shots)
		{
			Fail(TEXT("fire_at_pawn: fewer fire orders than shots"));
		}
		if (F->GetFlashes() - State->FlashesAtStart != Shots)
		{
			Fail(FString::Printf(TEXT("fire_at_pawn: %d muzzle flashes for %d shots"), F->GetFlashes() - State->FlashesAtStart, Shots));
		}
		if (F->GetTracersSpawned() - State->TracersAtStart != Shots)
		{
			Fail(FString::Printf(TEXT("fire_at_pawn: %d tracers for %d shots"), F->GetTracersSpawned() - State->TracersAtStart, Shots));
		}
		if (F->GetTracersDropped() > 0)
		{
			Fail(FString::Printf(TEXT("fire_at_pawn: %d tracers were given up on"), F->GetTracersDropped()));
		}
		if (F->GetImpacts() - State->ImpactsAtStart < 1)
		{
			Fail(TEXT("fire_at_pawn: no bullet made an impact"));
		}
		if (PawnHits < 1)
		{
			Fail(TEXT("fire_at_pawn: no shot hit a pawn that was aimed at from 12 m"));
		}
		else
		{
			if (F->GetHitReactions() - State->ReactionsAtStart < 1)
			{
				Fail(TEXT("fire_at_pawn: a pawn was hit and nobody flinched"));
			}
			if (F->GetHitMarkers() - State->MarkersAtStart < 1)
			{
				Fail(TEXT("fire_at_pawn: the player hit a pawn and got no hit marker"));
			}
			UBloodSubsystem* Blood = F->GetWorld()->GetSubsystem<UBloodSubsystem>();
			if (Blood && Blood->IsReady())
			{
				// The full blood draws the wounds (docs/design/blood.md): it must have seen the hits and marked the bodies.
				if (Blood->GetHits() < 1 || Blood->GetWoundMarks() < 1 || Blood->GetDropsSpawned() < 1)
				{
					Fail(FString::Printf(TEXT("fire_at_pawn: blood saw %d hits, made %d wound marks and %d drops for %d pawn hits"), Blood->GetHits(), Blood->GetWoundMarks(),
						Blood->GetDropsSpawned(), PawnHits));
				}
				Notes.Add(FString::Printf(TEXT("blood: %d hits (%d gunshot), %d drops, %d mist, %d splats (%d merged, %d on walls), %d body stains, %d exits, %d drips, %d pools"),
					Blood->GetHits(), Blood->GetHitsOfKind(EBloodWound::Gunshot), Blood->GetDropsSpawned(), Blood->GetMistSpawned(), Blood->GetSplatsMade(), Blood->GetSplatsMerged(),
					Blood->GetWallSplats(), Blood->GetBodyStainsMade(), Blood->GetExitWounds(), Blood->GetDrips(), Blood->GetPools()));
			}
			else if (F->IsDecalMaterialMissing())
			{
				Fail(TEXT("fire_at_pawn: game/Content/Rim3D/Generated/Fights/M_WoundDecal is missing (run the FightMaterials commandlet, docs/design/smoke-tests.md)"));
			}
			else if (F->GetBodyDecals() - State->BodyDecalsAtStart < 1 || F->GetGroundDecals() - State->GroundDecalsAtStart < 1)
			{
				Fail(FString::Printf(TEXT("fire_at_pawn: %d wound decals and %d blood decals for %d pawn hits"), F->GetBodyDecals() - State->BodyDecalsAtStart,
					F->GetGroundDecals() - State->GroundDecalsAtStart, PawnHits));
			}
		}
		if (!State->bReloadSeen)
		{
			Fail(TEXT("fire_at_pawn: the gun's shot store never showed refilling in the snapshot (the yellow bar)"));
		}
		if (F->GetHitboxChecks() < 1)
		{
			Fail(TEXT("fire_at_pawn: no hit was checked against the hitboxes"));
		}
		Notes.Add(F->DescribeWorstHit());
		if (F->GetMaxHitboxMissCm() > 5.0f)
		{
			Fail(FString::Printf(TEXT("fire_at_pawn: a hit was %.1f cm from the pawn's hitboxes and drawn body; %s"), F->GetMaxHitboxMissCm(), *F->DescribeWorstHit()));
		}
		// The shooter faces what it shoots at, judged at each shot against the pawn it was aimed at (not "east": the target moves on).
		if (State->WorstOff > FightSmokeMaxOff)
		{
			Fail(FString::Printf(TEXT("fire_at_pawn: the drawn body faced %.0f degrees away from the pawn it shot at"), State->WorstOff));
		}
		Notes.Add(FString::Printf(TEXT("fire_at_pawn: the drawn body faced at most %.0f degrees off its shots"), State->WorstOff));
		Notes.Add(FString::Printf(TEXT("fire_at_pawn: %d shots, %d hits on pawns, %d impacts, %d flinches, %d wound decals, %d blood decals, hits within %.1f cm of the hitboxes, at most %d tracers and %d particles at once"),
			Shots, PawnHits, F->GetImpacts() - State->ImpactsAtStart, F->GetHitReactions() - State->ReactionsAtStart, F->GetBodyDecals() - State->BodyDecalsAtStart,
			F->GetGroundDecals() - State->GroundDecalsAtStart, F->GetMaxHitboxMissCm(), State->MaxTracers, State->MaxParticles));
	});
	Phases.Last().Ready = [=]() { return State->bReloadSeen && Fight()->GetShotsSeen() - State->ShotsAtStart >= 4 && Fight()->GetPawnHitsSeen() > State->PawnHitsAtStart; };

	// 3b. Aim at the drawn head (docs/design/aiming.md "Shots go where the crosshair is"): the hits land on the head.
	AddPhase(TEXT("head_shots"), [=, this]()
	{
		MarkBaselines();
		State->HitLogAtStart = Fight()->GetHitLog().Num();
		State->Target = PickTarget();
	}, 6.0f, 1.0f, [=, this]()
	{
		UFightSubsystem* F = Fight();
		UProtagonistSubsystem* P = Prot();
		State->Target = FightSmokeAlive(*Bridge(), State->Target) ? State->Target : PickTarget();
		const ASimPawnActor* Actor = State->Target != colony::kNoEntity ? Pawns()->FindPawn(State->Target) : nullptr;
		FVector Head;
		if (!Actor || !P || !P->IsDirectMode() || !Actor->GetDrawnHeadCentre(Head))
		{
			return;
		}
		AProtagonistPawn* Body = P->GetBody();
		const FRotator Wanted = (Head - Body->GetViewLocation()).Rotation();
		Body->Look(FRotator::NormalizeAxis(Wanted.Yaw - Body->GetYaw()), Wanted.Pitch - Body->GetPitch());
		Body->SnapCamera();
		if (F->GetHitLog().Num() - State->HitLogAtStart < FightSmokeEnoughHeads)
		{
			F->Fire();
		}
	}, [=, this]()
	{
		USimSubsystem* B = Bridge();
		const TArray<FFightHitRecord>& Log = Fight()->GetHitLog();
		int32 Hits = 0;
		int32 Heads = 0;
		FString Parts;
		for (int32 i = State->HitLogAtStart; i < Log.Num(); ++i)
		{
			const FFightHitRecord& Record = Log[i];
			const colony::ThingView* Hit = FightSmokeFind(*B, Record.Pawn);
			if (!Hit || Record.Part < 0)
			{
				continue;
			}
			const std::vector<colony::BodyPartInfo> BodyParts = B->GetSim()->health().bodyParts(Hit->def);
			bool bHead = false;
			for (int32 Part = Record.Part; Part >= 0 && Part < static_cast<int32>(BodyParts.size()); Part = BodyParts[static_cast<size_t>(Part)].parent)
			{
				bHead |= BodyParts[static_cast<size_t>(Part)].label == "head";
			}
			if (Record.Part < static_cast<int32>(BodyParts.size()))
			{
				Parts += FString::Printf(TEXT("%s%s"), Parts.IsEmpty() ? TEXT("") : TEXT(", "), UTF8_TO_TCHAR(BodyParts[static_cast<size_t>(Record.Part)].label.c_str()));
			}
			++Hits;
			Heads += bHead ? 1 : 0;
		}
		Notes.Add(FString::Printf(TEXT("head_shots: %d of %d hits on the head (%s)"), Heads, Hits, *Parts));
		if (Hits < 2)
		{
			Fail(FString::Printf(TEXT("head_shots: only %d hits aimed at a head from 12 m"), Hits));
		}
		else if (Heads * 10 < Hits * 7)
		{
			Fail(FString::Printf(TEXT("head_shots: only %d of %d hits aimed at the drawn head landed on the head (%s)"), Heads, Hits, *Parts));
		}
	});

	Phases.Last().Ready = [=]() { return Fight()->GetHitLog().Num() - State->HitLogAtStart >= 3; };

	// 3c. A shot at somebody right behind: the body turns round first, then shoots (sneed 2026-12-03). Only noted, not judged,
	// until it has passed once on the PC.
	AddPhase(TEXT("turn_and_shoot"), [=, this]()
	{
		MarkBaselines();
		State->Target = State->Behind;
	}, 1.0f, 0.5f, [=, this]()
	{
		WatchFacing();
		if (FightSmokeAlive(*Bridge(), State->Target) && State->LastShots == State->ShotsAtStart)
		{
			AimAt(State->Target);
			Fight()->Fire();
		}
	}, [=, this]()
	{
		const ASimPawnActor* Actor = Pawns()->FindPawn(State->Protagonist);
		Notes.Add(FString::Printf(TEXT("turn_and_shoot (noted only): %d shot(s) at the pawn behind, the drawn body %.0f degrees off at the shot, its yaw %.0f now"),
			State->LastShots - State->ShotsAtStart, State->WorstOff, Actor ? Actor->GetActorRotation().Yaw : 0.0));
	});
	Phases.Last().Ready = [=]() { return State->LastShots > State->ShotsAtStart; };

	// 4. One shot, frozen while its tracer is in the air: the screenshot shows the muzzle flash, the light and the streak. It goes
	// up over the row, so it flies for a third of a second (12 m take a bullet less than one slow frame), and the flash is held.
	AddPhase(TEXT("frozen_shot"), [=, this]()
	{
		State->bPaused = false;
		State->bFlashAtPause = false;
		State->ShotsAtStart = Fight()->GetShotsSeen();
		if (UGunFlashSubsystem* Flash = GetWorld()->GetSubsystem<UGunFlashSubsystem>())
		{
			Flash->SetHold(true);
		}
		FVector Me;
		Bridge()->GetBlendedLocation(State->Protagonist, Me);
		// Over the shooter's right shoulder, looking along the shot.
		const FVector Along = FVector::ForwardVector;
		const FVector Eye = Me - Along * 220.0 + FVector::CrossProduct(FVector::UpVector, Along) * 130.0 + FVector(0.0, 0.0, 170.0);
		ViewFrom(Eye, (Me + Along * 700.0 + FVector(0.0, 0.0, 300.0) - Eye).Rotation());
	}, 2.0f, 1.5f, [=, this]()
	{
		USimSubsystem* B = Bridge();
		UFightSubsystem* F = Fight();
		const TArray<FFightTracer>& Tracers = F->GetTracers();
		if (State->bPaused && State->PausedFrames >= 0 && ++State->PausedFrames == 2)
		{
			// A pause draws everything at the newest step (USimSubsystem::SetSpeed), so a shot goes its last part of a step on
			// with the first paused frame, like the bodies. From here on it must stand still.
			State->TracersAtPause = F->GetActiveTracers();
			State->TracerDistanceAtPause = Tracers.Num() > 0 ? Tracers[0].Distance : 0.0f;
			State->PausedFrames = -1;
		}
		if (State->bPaused || !Prot()->IsDirectMode())
		{
			return;
		}
		if (F->GetShotsSeen() > State->ShotsAtStart && F->GetActiveTracers() > 0 && Tracers.Num() > 0 && Tracers[0].Distance > 60.0f)
		{
			const UGunFlashSubsystem* Flash = GetWorld()->GetSubsystem<UGunFlashSubsystem>();
			State->bPaused = true;
			State->bFlashAtPause = Flash && Flash->GetLitNow() > 0;
			State->TracersAtPause = F->GetActiveTracers();
			State->ParticlesAtPause = F->GetActiveParticles();
			State->TracerDistanceAtPause = Tracers[0].Distance;
			State->PausedFrames = 0;
			B->SetSpeed(0);
			return;
		}
		AProtagonistPawn* Body = Prot()->GetBody();
		Body->Look(FRotator::NormalizeAxis(-Body->GetYaw()), 25.0f - Body->GetPitch());
		Body->SnapCamera();
		F->Fire();  // again when the gun is ready, should a frozen frame have swallowed the streak
	}, [=, this]()
	{
		UFightSubsystem* F = Fight();
		if (F->GetShotsSeen() == State->ShotsAtStart)
		{
			Fail(TEXT("frozen_shot: the shot was never fired"));
		}
		else if (!State->bPaused)
		{
			Fail(TEXT("frozen_shot: no moment with a tracer in the air"));
		}
		else
		{
			if (F->GetActiveTracers() != State->TracersAtPause || F->GetTracers().Num() < 1 || F->GetTracers()[0].Distance != State->TracerDistanceAtPause)
			{
				Fail(FString::Printf(TEXT("frozen_shot: the tracer moved while the game was paused (%d tracers then, %d now; %.1f cm out then, %.1f now)"), State->TracersAtPause,
					F->GetActiveTracers(), State->TracerDistanceAtPause, F->GetTracers().Num() > 0 ? F->GetTracers()[0].Distance : 0.0f));
			}
			if (!State->bFlashAtPause)
			{
				Fail(TEXT("frozen_shot: a shot in the air and no muzzle flash lit, though flashes are held"));
			}
			Notes.Add(FString::Printf(TEXT("frozen_shot: paused with %d tracer(s) and %d particles up, the first tracer %.0f cm out"), State->TracersAtPause, State->ParticlesAtPause, State->TracerDistanceAtPause));
		}
		if (UGunFlashSubsystem* Flash = GetWorld()->GetSubsystem<UGunFlashSubsystem>())
		{
			Flash->SetHold(false);
		}
		Bridge()->SetSpeed(1);
	});
	Phases.Last().Ready = [=]() { return State->bPaused; };

	// 5. Shoot until a bullet hits a pawn, frozen a moment later: blood, the flinch, the wound.
	AddPhase(TEXT("frozen_hit"), [=, this]()
	{
		State->Target = PickTarget();
		State->bPaused = false;
		State->bLeanSeen = false;
		State->HitStep = -1;
		State->PawnImpactsAtStart = Fight()->GetImpactsOfKind(colony::ProjectileHitKind::Pawn);
		if (State->Target == colony::kNoEntity)
		{
			Fail(TEXT("frozen_hit: every target is down already"));
			return;
		}
		FVector Me, Them;
		Bridge()->GetBlendedLocation(State->Protagonist, Me);
		Bridge()->GetBlendedLocation(State->Target, Them);
		// Close to the target, a little to the side and in front of the shooter's line.
		const FVector Along = (Them - Me).GetSafeNormal2D();
		const FVector Eye = Them - Along * 260.0 + FVector::CrossProduct(FVector::UpVector, Along) * 190.0 + FVector(0.0, 0.0, 150.0);
		ViewFrom(Eye, (Them + FVector(0.0, 0.0, 105.0) - Eye).Rotation());
	}, 2.0f, 1.5f, [=, this]()
	{
		USimSubsystem* B = Bridge();
		UFightSubsystem* F = Fight();
		if (State->Target == colony::kNoEntity || State->bPaused)
		{
			return;
		}
		State->Target = FightSmokeAlive(*B, State->Target) ? State->Target : PickTarget();
		if (State->Target == colony::kNoEntity)
		{
			return;
		}
		AimAt(State->Target);
		if (F->GetImpactsOfKind(colony::ProjectileHitKind::Pawn) > State->PawnImpactsAtStart && State->HitStep < 0)
		{
			State->HitStep = B->GetSteps();  // the moment of the hit; stopped a tenth of a second later
		}
		if (State->HitStep >= 0)
		{
			// The pawn that was hit flinches: seen in any frame since the hit.
			for (const TPair<uint32, TObjectPtr<ASimPawnActor>>& Pair : Pawns()->GetPawns())
			{
				State->bLeanSeen = State->bLeanSeen || (Pair.Value && Pair.Value->IsReacting());
			}
		}
		// Blood in the air: the old simple particles, or the new blood's drops and mist when its assets are there.
		UBloodSubsystem* NewBlood = F->GetWorld()->GetSubsystem<UBloodSubsystem>();
		const int32 BloodInAir = F->GetParticlesOfKind(EFightParticle::Blood) +
			(NewBlood && NewBlood->IsReady() ? NewBlood->GetActiveDrops() + NewBlood->GetActiveMist() : 0);
		if (State->HitStep >= 0 && B->GetSteps() >= State->HitStep + 3 && BloodInAir > 0)
		{
			State->bPaused = true;
			State->BloodAtPause = BloodInAir;
			B->SetSpeed(0);
			return;
		}
		F->Fire();
	}, [=, this]()
	{
		if (State->Target == colony::kNoEntity)
		{
			return;
		}
		if (!State->bPaused)
		{
			Fail(TEXT("frozen_hit: no moment with a pawn hit and blood in the air"));
		}
		else
		{
			if (!State->bLeanSeen)
			{
				Fail(TEXT("frozen_hit: the pawn that was hit never flinched"));
			}
			Notes.Add(FString::Printf(TEXT("frozen_hit: paused %d blood particles in the air, a pawn flinching"), State->BloodAtPause));
		}
		Bridge()->SetSpeed(1);
	});
	Phases.Last().Ready = [=]() { return State->bPaused || State->Target == colony::kNoEntity; };

	// 5b. What the wounds look like: from the shooter's side, close to the pawn that was hit last.
	AddPhase(TEXT("wounds"), [=, this]()
	{
		UFightSubsystem* F = Fight();
		colony::Entity Hit = colony::kNoEntity;
		for (int32 I = F->GetHitLog().Num() - 1; I >= 0 && Hit == colony::kNoEntity; --I)
		{
			Hit = F->GetHitLog()[I].Pawn;
		}
		FVector Me, Them;
		if (Hit == colony::kNoEntity || !Bridge()->GetBlendedLocation(Hit, Them) || !Bridge()->GetBlendedLocation(State->Protagonist, Me))
		{
			Fail(TEXT("wounds: nobody has been hit yet"));
			return;
		}
		const FVector Along = (Them - Me).GetSafeNormal2D();
		const FVector Eye = Them - Along * 230.0 + FVector::CrossProduct(FVector::UpVector, Along) * 60.0 + FVector(0.0, 0.0, 135.0);
		ViewFrom(Eye, (Them + FVector(0.0, 0.0, 80.0) - Eye).Rotation());
	}, 1.0f, 1.5f, nullptr, [=, this]()
	{
		// The new blood (when its assets are there) draws the stains instead of the fight's old decals.
		UBloodSubsystem* NewBlood = Fight()->GetWorld()->GetSubsystem<UBloodSubsystem>();
		const bool bNewBlood = NewBlood && NewBlood->IsReady();
		const int32 Alive = bNewBlood ? NewBlood->GetLiveStains() + NewBlood->GetLiveBodyStains() : Fight()->GetLiveDecals();
		if (Alive < 2)
		{
			Fail(FString::Printf(TEXT("wounds: only %d decals alive after a pawn was hit"), Alive));
		}
		if (bNewBlood)
		{
			Notes.Add(FString::Printf(TEXT("wounds: %d blood stains alive (%d on bodies, %d on the world)"), Alive, NewBlood->GetLiveBodyStains(), NewBlood->GetLiveStains()));
		}
		else
		{
			Notes.Add(FString::Printf(TEXT("wounds: %d decals alive (%d on bodies, %d on the ground so far)"), Fight()->GetLiveDecals(), Fight()->GetBodyDecals(), Fight()->GetGroundDecals()));
		}
	});

	// 6. The hitbox debug view over the pawns, from the side.
	AddPhase(TEXT("hitbox_view"), [=, this]()
	{
		State->Target = PickTarget();
		if (State->Target == colony::kNoEntity)
		{
			Fail(TEXT("hitbox_view: every target is down already"));
			return;
		}
		Fight()->SetShowHitboxes(true);
		FVector Them;
		Bridge()->GetBlendedLocation(State->Target, Them);
		const FVector Eye = Them + FVector(0.0, 380.0, 140.0);
		ViewFrom(Eye, (Them + FVector(0.0, 0.0, 100.0) - Eye).Rotation());
	}, 1.5f, 2.0f, nullptr, [=, this]()
	{
		USimSubsystem* B = Bridge();
		UFightSubsystem* F = Fight();
		if (State->Target == colony::kNoEntity)
		{
			return;
		}
		if (F->GetHitboxesDrawn() < 12)
		{
			Fail(FString::Printf(TEXT("hitbox_view: only %d hitbox shapes drawn"), F->GetHitboxesDrawn()));
		}
		// What is drawn matches what the sim hits: the target's drawn body and its hitboxes cover the same place.
		std::vector<colony::HitboxView> Boxes;
		const ASimPawnActor* Actor = Pawns()->FindPawn(State->Target);
		if (!Actor || !B->GetSim()->combat().hitboxesOf(State->Target, Boxes) || Boxes.empty())
		{
			Fail(TEXT("hitbox_view: the target has no hitboxes or no drawn body"));
		}
		else
		{
			FBox Hit(ForceInit);
			for (const colony::HitboxView& H : Boxes)
			{
				const FVector A = B->GetWorldOrigin() + FVector(H.ax, H.ay, H.az) * 100.0;
				const double Reach = H.box ? FMath::Max3(H.bx, H.by, H.bz) * 100.0 : H.radius * 100.0;
				Hit += A + FVector(Reach);
				Hit += A - FVector(Reach);
				if (!H.box)
				{
					const FVector C = B->GetWorldOrigin() + FVector(H.bx, H.by, H.bz) * 100.0;
					Hit += C + FVector(Reach);
					Hit += C - FVector(Reach);
				}
			}
			const FBox Drawn = Actor->GetDecalMesh()->Bounds.GetBox();
			const double TopGap = FMath::Abs(Hit.Max.Z - Drawn.Max.Z);
			const double CentreGap = FVector::Dist2D(Hit.GetCenter(), Drawn.GetCenter());
			Notes.Add(FString::Printf(TEXT("hitbox_view: %d shapes drawn; hitboxes %.0f cm tall, drawn body bounds %.0f cm tall, tops %.0f cm apart, centres %.0f cm apart"), F->GetHitboxesDrawn(),
				Hit.GetSize().Z, Drawn.GetSize().Z, TopGap, CentreGap));
			if (CentreGap > 60.0)
			{
				Fail(FString::Printf(TEXT("hitbox_view: the hitboxes and the drawn body are %.0f cm apart"), CentreGap));
			}
			if (TopGap > 60.0)
			{
				Fail(FString::Printf(TEXT("hitbox_view: the top of the hitboxes and the top of the drawn body are %.0f cm apart"), TopGap));
			}
		}
		F->SetShowHitboxes(false);
	});

	// 7. A pawn goes down: it goes limp and falls to the ground.
	AddPhase(TEXT("ragdoll"), [=, this]()
	{
		State->Target = PickTarget();
		if (State->Target == colony::kNoEntity)
		{
			Fail(TEXT("ragdoll: every target is down already"));
			return;
		}
		State->RagdollsAtStart = Fight()->GetRagdollsStarted();
		Bridge()->GetBlendedLocation(State->Target, State->DummyLocation);
		State->StartHeightCm = static_cast<float>(State->DummyLocation.Z);
		// Enough to kill, never enough to burst the trunk (400 left no body to look at, PC 2026-12-28). Healed first: on a torso
		// already shot in the phases before, 110 bursts it too.
		colony::Sim& Sim = *const_cast<colony::Sim*>(Bridge()->GetSim());
		Sim.things().registry().replace<colony::Health>(State->Target, colony::Health{});
		Sim.health().refresh(State->Target);
		Bridge()->Submit(colony::DamagePawnCommand{State->Target, "Bullet", 110.0f, 0});
		const FVector Eye = State->DummyLocation + FVector(0.0, 320.0, 110.0);
		ViewFrom(Eye, (State->DummyLocation + FVector(0.0, 0.0, 40.0) - Eye).Rotation());
		State->WrongSince.Reset();
		State->LimpFault.Empty();
	}, 4.0f, 2.0f, WatchLimp, [=, this]()
	{
		UFightSubsystem* F = Fight();
		if (State->Target == colony::kNoEntity)
		{
			return;
		}
		const colony::ThingView* View = Snapshot(State->Target);
		ASimPawnActor* Actor = Pawns()->FindPawn(State->Target);
		if (!View || !Actor || (!View->downed && !View->dead))
		{
			Fail(TEXT("ragdoll: the sim does not have the pawn down after 110 damage to the torso"));
			return;
		}
		FVector Pelvis;
		if (!Actor->IsRagdoll() || !Actor->GetRagdollPelvis(Pelvis))
		{
			Fail(TEXT("ragdoll: a downed pawn is not a ragdoll"));
			return;
		}
		const double HeightAboveGround = Pelvis.Z - State->StartHeightCm;
		if (HeightAboveGround > 70.0 || HeightAboveGround < -30.0)
		{
			Fail(FString::Printf(TEXT("ragdoll: the pelvis is %.0f cm above the ground after falling for 6 s (standing it is about 95)"), HeightAboveGround));
		}
		if (FVector::Dist2D(Pelvis, State->DummyLocation) > 400.0)
		{
			Fail(FString::Printf(TEXT("ragdoll: the body slid %.0f cm from where the pawn fell"), FVector::Dist2D(Pelvis, State->DummyLocation)));
		}
		if (F->GetRagdollsStarted() - State->RagdollsAtStart < 1)
		{
			Fail(TEXT("ragdoll: no ragdoll counted"));
		}
		// Everybody dead or out cold is limp, everybody up or crawling is not.
		if (!State->LimpFault.IsEmpty())
		{
			Fail(TEXT("ragdoll: ") + State->LimpFault);
		}
		Notes.Add(FString::Printf(TEXT("ragdoll: pelvis %.0f cm above the ground after 6 s, slid %.0f cm"), HeightAboveGround, FVector::Dist2D(Pelvis, State->DummyLocation)));
	});

	// 8. A firefight: four colonists against four raiders, in the open, from the side.
	AddPhase(TEXT("firefight"), [=, this]()
	{
		USimSubsystem* B = Bridge();
		// The protagonist stays under direct control (the view stays on the test camera) and takes no part.
		MarkBaselines();
		State->bFightSetUp = false;
		B->SetSpeed(1);
		State->WrongSince.Reset();
		State->LimpFault.Empty();
		// The targets still about would stand in the line of fire.
		State->Dummies.Add(State->Behind);
		for (const colony::Entity Dummy : State->Dummies)
		{
			if (const colony::ThingView* View = Snapshot(Dummy); View && !View->dead)
			{
				B->Submit(colony::DestroyThingCommand{Dummy});
			}
		}
		for (const colony::ThingView& View : B->GetCurrentSnapshot().things)
		{
			State->Known.Add(static_cast<uint32>(entt::to_integral(View.id)));
		}
		// Rifles for everyone, and raiders 30 m east of the colonists, who have stood drafted beside the range all along.
		const colony::CellPos Here{FMath::FloorToInt32(State->Start.X), FMath::FloorToInt32(State->Start.Y) + 8, 0};
		for (int32 I = 0; I < FightSmokeSide * 2; ++I)
		{
			B->Submit(colony::SpawnThingCommand{"Gun_AssaultRifle", colony::CellPos{Here.x - 3 + I, Here.y, 0}, 1});
		}
		for (int32 I = 0; I < FightSmokeSide; ++I)
		{
			B->Submit(colony::SpawnThingCommand{"Human", colony::CellPos{Here.x + 26, Here.y + I * 4, 0}});
		}
		const FVector From = B->SimToWorld(static_cast<float>(Here.x) - 4.0f, static_cast<float>(Here.y) + 6.0f, 0);
		const FVector To = B->SimToWorld(static_cast<float>(Here.x) + 26.0f, static_cast<float>(Here.y) + 6.0f, 0);
		SideCamera(From, To, 2600.0, 700.0);
	}, 1.0f, 16.0f, [=, this]()
	{
		USimSubsystem* B = Bridge();
		UFightSubsystem* F = Fight();
		State->MaxTracers = FMath::Max(State->MaxTracers, F->GetActiveTracers());
		State->MaxParticles = FMath::Max(State->MaxParticles, F->GetActiveParticles());
		WatchLimp();
		if (State->bFightSetUp)
		{
			return;
		}
		// Who is who: the people who weren't there before are the raiders.
		TArray<colony::Entity> Rifles = FightSmokeItems(*B, "Gun_AssaultRifle");
		TArray<colony::Entity> Raiders;
		for (const colony::ThingView& View : B->GetCurrentSnapshot().things)
		{
			if (View.category == colony::ThingCategory::Pawn && !State->Known.Contains(static_cast<uint32>(entt::to_integral(View.id))) && View.def.valid() &&
				B->GetDefs()->get(View.def).defName() == "Human")
			{
				Raiders.Add(View.id);
			}
		}
		if (Raiders.Num() < FightSmokeSide || Rifles.Num() < FightSmokeSide * 2 || State->Defenders.Num() < FightSmokeSide)
		{
			return;  // not there yet: Ready waits, and the check below says so
		}
		State->bFightSetUp = true;
		State->Raiders = Raiders;
		State->Defenders.SetNum(FightSmokeSide);
		for (int32 I = 0; I < FightSmokeSide; ++I)
		{
			B->Submit(colony::EquipCommand{Raiders[I], Rifles[I]});
			B->Submit(colony::SetFactionCommand{Raiders[I], 2});
			B->Submit(colony::EquipCommand{State->Defenders[I], Rifles[FightSmokeSide + I]});
		}
	}, [=, this]()
	{
		USimSubsystem* B = Bridge();
		UFightSubsystem* F = Fight();
		const int32 Shots = F->GetShotsSeen() - State->ShotsAtStart;
		const int32 Hits = F->GetHitsSeen() - State->HitsAtStart;
		const int32 PawnHits = F->GetPawnHitsSeen() - State->PawnHitsAtStart;
		if (!State->bFightSetUp)
		{
			Fail(TEXT("firefight: the raiders or their rifles never appeared"));
			return;
		}
		if (Shots < 12)
		{
			Fail(FString::Printf(TEXT("firefight: only %d shots in a firefight of 4 against 4"), Shots));
		}
		if (F->GetFlashes() - State->FlashesAtStart != Shots || F->GetTracersSpawned() - State->TracersAtStart > Shots)
		{
			Fail(FString::Printf(TEXT("firefight: %d shots, %d flashes, %d tracers"), Shots, F->GetFlashes() - State->FlashesAtStart, F->GetTracersSpawned() - State->TracersAtStart));
		}
		if (F->GetTracersDropped() > 2)
		{
			Fail(FString::Printf(TEXT("firefight: %d tracers were given up on"), F->GetTracersDropped()));
		}
		if (State->MaxTracers >= 400)
		{
			Fail(TEXT("firefight: the tracer limit was reached"));
		}
		if (PawnHits < 1)
		{
			Fail(TEXT("firefight: nobody was hit"));
		}
		Notes.Add(F->DescribeWorstHit());
		if (F->GetMaxHitboxMissCm() > 5.0f)
		{
			Fail(FString::Printf(TEXT("firefight: a hit was %.1f cm from the pawn's hitboxes and drawn body; %s"), F->GetMaxHitboxMissCm(), *F->DescribeWorstHit()));
		}
		if (F->GetImpacts() - State->ImpactsAtStart < 1)
		{
			Fail(TEXT("firefight: no impacts drawn"));
		}
		if (!State->LimpFault.IsEmpty())
		{
			Fail(TEXT("firefight: ") + State->LimpFault);
		}
		int32 Down = 0;
		for (const colony::Entity Fighter : State->Raiders)
		{
			Down += FightSmokeAlive(*B, Fighter) ? 0 : 1;
		}
		for (const colony::Entity Fighter : State->Defenders)
		{
			Down += FightSmokeAlive(*B, Fighter) ? 0 : 1;
		}
		Notes.Add(FString::Printf(TEXT("firefight: %d shots, %d bullets stopped (%d on pawns, %d reactions), %d went down, %d ragdolls, %d wound decals, %d blood decals (%d live), at most %d tracers and %d particles at once, %d lights, hits within %.1f cm of the hitboxes"),
			Shots, Hits, PawnHits, F->GetHitReactions() - State->ReactionsAtStart, Down, F->GetRagdollsStarted() - State->RagdollsAtStart, F->GetBodyDecals() - State->BodyDecalsAtStart,
			F->GetGroundDecals() - State->GroundDecalsAtStart, F->GetLiveDecals(), State->MaxTracers, State->MaxParticles, 6, F->GetMaxHitboxMissCm()));
		Notes.Add(FString::Printf(TEXT("hud frames drawn: %d (direct mode only)"), F->GetHudFramesDrawn()));
	});
	Phases.Last().Ready = [=]() { return State->bFightSetUp; };
}
