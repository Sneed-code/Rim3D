#include "ExecutionSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "CollisionQueryParams.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "PhysicsEngine/PhysicsHandleComponent.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/PairFit.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

#include "BloodSubsystem.h"
#include "FightSubsystem.h"
#include "KeyBindings.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "ShooterFeelSubsystem.h"
#include "SimSubsystem.h"
#include "WeaponDrawSubsystem.h"

static TAutoConsoleVariable<int32> GExecutionCamera(TEXT("Execution.Camera"), 1,
	TEXT("1: the camera looks for a clear view of the player's own executions. 0: it stays where it is."), ECVF_Default);

namespace
{
	constexpr double ExecHoldSeconds = 0.30;      // X held this long: the long one
	constexpr float ExecCameraIn = 0.75f;         // seconds
	constexpr float ExecCameraOut = 0.45f;
	constexpr float ExecCameraFov = 60.0f;
	constexpr float ExecCameraDrift = 5.0f;       // degrees a second round the two, so that it isn't a still
	constexpr double ExecCameraRadius = 14.0;     // cm: room round the camera, so no wall is cut open
	constexpr float ExecBlockedSeconds = 0.35f;   // out of sight this long: another view is looked for
	constexpr int32 ExecViews = 16;
	constexpr double ExecLieMetres = 45.0;        // bodies this near the player tell the sim how they lie
	constexpr double ExecCrawlMetres = 6.0;       // a crawler moves on: told only this near, or once somebody comes for it
	constexpr float ExecStruggleSeconds = 0.22f;  // held down and awake, a limb moves this often...
	constexpr double ExecStruggle = 190.0;        // ...this fast (cm/s), less and less once it is run through
	constexpr float ExecLiftSeconds = 0.22f;      // the body comes up with the spear this long, then drops off it
	constexpr double ExecLift = 13.0;             // cm
	constexpr double ExecJolt = 260.0;            // cm/s, what the blade gives the body where it lands

	FVector ExecF(const colony::pairfit::V3& P) { return FVector(P.x, P.y, P.z); }
}

bool UExecutionSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UExecutionSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UExecutionSubsystem, STATGROUP_Tickables);
}

void UExecutionSubsystem::Initialize(FSubsystemCollectionBase& InCollection)
{
	Super::Initialize(InCollection);
	if (USimSubsystem* Source = InCollection.InitializeDependency<USimSubsystem>())
	{
		BridgeSource = Source;
		EventHandle = Source->OnSimEvent.AddUObject(this, &UExecutionSubsystem::OnSimEvent);
	}
	InCollection.InitializeDependency<USimPawnSubsystem>();
}

void UExecutionSubsystem::Deinitialize()
{
	if (USimSubsystem* Source = BridgeSource.Get())
	{
		Source->OnSimEvent.Remove(EventHandle);
	}
	Held = FHeldDown();
	Super::Deinitialize();
}

UExecutionSubsystem* UExecutionSubsystem::Get(const UWorld* World)
{
	return World ? World->GetSubsystem<UExecutionSubsystem>() : nullptr;
}

void UExecutionSubsystem::OnSimEvent(const colony::Event& Event)
{
	if (Event.type == colony::EventType::Execution)
	{
		Beat(Event);
	}
}

void UExecutionSubsystem::Beat(const colony::Event& Event)
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	if (!Bridge || !Bridge->GetDefs() || !Pawns)
	{
		return;
	}
	++Beats;
	const bool bLands = (Event.count & 4) != 0;
	const bool bPull = Event.message == "pull";
	const ASimPawnActor* Killer = Pawns->FindPawn(Event.thing);
	const ASimPawnActor* Victim = Pawns->FindPawn(Event.target);
	USkeletalMeshComponent* Mesh = Victim ? Victim->GetDecalMesh() : nullptr;
	if (!Killer || !Mesh)
	{
		return;
	}
	if (Event.message == "pin")
	{
		HoldDown(Event);
	}
	const bool bStab = Event.message == "stab";
	const bool bOutOfIt = Held.Victim == Event.target && Held.bSpearWanted;  // run through: what follows is the spear coming out
	FVector At = Mesh->GetBoneLocation(TEXT("neck_01"));
	// Playing its own part (a long one) the body has moved since the spear went in: where it comes out is looked for again.
	if (bStab || (bOutOfIt && !Victim->IsRagdoll()))
	{
		// Beside the spine at the lowest ribs, on the side the spear comes from.
		const FVector Ribs = Mesh->GetBoneLocation(TEXT("spine_02"));
		At = Ribs + (Killer->GetActorLocation() - Ribs).GetSafeNormal2D() * 13.0 * Victim->GetBodyScale() + FVector(0.0, 0.0, 8.0);
	}
	else if (bOutOfIt)
	{
		At = Held.SpearAt;
	}
	if (Event.message == "swing" || Event.message == "pin")
	{
		bMissRibs = Event.message == "pin";
		MissCm = 1000.0f;
		MissSeconds = bMissRibs ? 3.0f : 0.6f;
		MissBy = Event.thing;
		MissOf = Event.target;
		bMissSwept = false;
	}
	if (!bLands && !bPull && !bStab)
	{
		return;
	}
	// The blade comes down from the right to the left of whoever swings it, and leaves the same way.
	const FVector Ahead = Killer->GetActorForwardVector().GetSafeNormal2D();
	const FVector Left(Ahead.Y, -Ahead.X, 0.0);
	const FVector Way = bStab ? (Ahead * 0.5 - FVector::UpVector).GetSafeNormal() : bOutOfIt ? (FVector::UpVector - Ahead * 0.4).GetSafeNormal()
		: (Left * 0.75 + Ahead * 0.25 - FVector::UpVector * (bPull ? 0.1 : 0.6)).GetSafeNormal();
	const colony::Def* Weapon = Event.def.valid() ? &Bridge->GetDefs()->get(Event.def) : nullptr;
	const std::string Fx = Weapon ? Weapon->text("visual.hitFx.kind") : std::string();
	const bool bBurns = Fx == "burn";
	if (bStab)
	{
		FVector Point;
		MissAt = At;
		MissCm = GetPoint(Event.thing, Point) ? static_cast<float>(FVector::Dist(Point, At)) : MissCm;
		MissSeconds = 0.0f;
		MissOf = colony::kNoEntity;
		if (Held.Victim == Event.target)
		{
			Held.bSpearWanted = true;
			Held.SpearAt = At;
			Held.NextStruggle = 0.0f;  // it feels that
		}
		if (UFightSubsystem* Fight = GetWorld()->GetSubsystem<UFightSubsystem>(); Fight && !Fx.empty())
		{
			Fight->SpawnExecutionFx(Event.thing, Event.target, At, Way, bBurns);
		}
	}
	else if (bOutOfIt && bLands && Held.Lift < 0.0f)
	{
		Held.SpearAt = At;
		Held.Lift = 0.0f;
	}
	else if (bLands)
	{
		FLast& Last = LastBeat.FindOrAdd(entt::to_integral(Event.target));
		Last.Step = Bridge->GetSteps();
		Last.Along = Left;
		FJolt& Jolt = Pending.FindOrAdd(entt::to_integral(Event.target));
		Jolt = FJolt();
		Jolt.At = Mesh->GetBoneLocation(TEXT("spine_03"));
		Jolt.Push = (Left * 0.8 + Ahead * 0.2 + FVector::UpVector * 0.25) * ExecJolt;
		MissAt = At;
		MissOf = colony::kNoEntity;  // where the neck was as the blade landed: what is left of it falls away
		if (UFightSubsystem* Fight = GetWorld()->GetSubsystem<UFightSubsystem>(); Fight && !Fx.empty())
		{
			Fight->SpawnExecutionFx(Event.thing, Event.target, At, Way, bBurns);
		}
	}
	const bool bHard = bLands || bOutOfIt;
	if (UBloodSubsystem* Blood = GetWorld()->GetSubsystem<UBloodSubsystem>(); Blood && Blood->IsReady() && !bBurns)
	{
		FBloodHit Hit;
		Hit.At = At;
		Hit.Direction = Way;
		Hit.Victim = Event.target;
		Hit.Mesh = Mesh;
		Hit.Kind = bStab || bOutOfIt ? EBloodWound::Stab : EBloodWound::Cut;
		Hit.Damage = bHard ? 45.0f : bStab ? 25.0f : 12.0f;
		Hit.Force = bHard ? 2.0f : bStab ? 1.2f : 0.8f;
		Blood->AddHit(Hit);
		if (bHard)
		{
			Blood->AddBurstPool(At, Event.target, 45.0f * Victim->GetBodyScale(), Victim);
		}
	}
	if (UShooterFeelSubsystem* Feel = bLands || bStab ? GetWorld()->GetSubsystem<UShooterFeelSubsystem>() : nullptr)
	{
		const APlayerController* PC = GetWorld()->GetFirstPlayerController();
		const FVector Eye = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : At;
		const float Near = FMath::Clamp(1.0f - static_cast<float>(FVector::Dist(Eye, At)) / 900.0f, 0.0f, 1.0f);
		if (Near > 0.0f)
		{
			Feel->AddShake(0.5f * Near, 0.2f, 18.0f);
		}
	}
}

bool UExecutionSubsystem::GetPoint(colony::Entity Killer, FVector& Out) const
{
	const UWeaponDrawSubsystem* Weapons = GetWorld()->GetSubsystem<UWeaponDrawSubsystem>();
	const UStaticMeshComponent* Weapon = Weapons ? Weapons->GetHandsComponent(Killer) : nullptr;
	const UStaticMesh* Mesh = Weapon ? Weapon->GetStaticMesh() : nullptr;
	if (!Mesh)
	{
		return false;
	}
	const FBox Box = Mesh->GetBoundingBox();
	Out = Weapon->GetComponentTransform().TransformPosition(FVector(Box.Max.X, Box.GetCenter().Y, Box.GetCenter().Z));
	return true;
}

void UExecutionSubsystem::HoldDown(const colony::Event& Event)
{
	// Several at once in a battle: the player's own has the holds, or else the first.
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const USimSubsystem* Bridge = BridgeSource.Get();
	if (Held.Victim != colony::kNoEntity && !(Protagonist && Protagonist->GetControlled() == Event.thing))
	{
		return;
	}
	LetGo();
	const colony::ThingView* View = Bridge ? Bridge->GetCurrentSnapshot().find(Event.target) : nullptr;
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	const ASimPawnActor* Body = Pawns ? Pawns->FindPawn(Event.target) : nullptr;
	Held.Killer = Event.thing;
	Held.Victim = Event.target;
	// Drawn crawling until now, or still so for the sim: it is awake.
	Held.bAwake = (View && View->crawling) || (Body && !Body->IsRagdoll());
	++Pins;
	if (!Holder)
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.ObjectFlags |= RF_Transient;
		Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, SpawnParams);
		if (!Holder)
		{
			return;
		}
		USceneComponent* Root = NewObject<USceneComponent>(Holder);
		Holder->SetRootComponent(Root);
		Root->RegisterComponent();
		const auto Make = [this](float Stiffness)
		{
			UPhysicsHandleComponent* Hold = NewObject<UPhysicsHandleComponent>(Holder);
			Hold->SetLinearDamping(120.0f);
			Hold->SetLinearStiffness(Stiffness);
			Hold->SetInterpolationSpeed(30.0f);
			Hold->RegisterComponent();
			return Hold;
		};
		FootHold = Make(1100.0f);
		SpearHold = Make(700.0f);
	}
}

void UExecutionSubsystem::LetGo()
{
	if (FootHold && FootHold->GetGrabbedComponent())
	{
		FootHold->ReleaseComponent();
	}
	if (SpearHold && SpearHold->GetGrabbedComponent())
	{
		SpearHold->ReleaseComponent();
	}
	Held = FHeldDown();
}

void UExecutionSubsystem::UpdateHeldDown(float DeltaTime)
{
	if (Held.Victim == colony::kNoEntity)
	{
		return;
	}
	const USimSubsystem* Bridge = BridgeSource.Get();
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	const colony::ThingView* Killer = Bridge ? Bridge->GetCurrentSnapshot().find(Held.Killer) : nullptr;
	const colony::ThingView* Victim = Bridge ? Bridge->GetCurrentSnapshot().find(Held.Victim) : nullptr;
	ASimPawnActor* Body = Pawns ? Pawns->FindPawn(Held.Victim) : nullptr;
	Held.Seconds += DeltaTime;
	if (!Killer || !Victim || !Body || Killer->executing != Held.Victim || Held.Lift > ExecLiftSeconds)
	{
		LetGo();
		return;
	}
	USkeletalMeshComponent* Limp = Body->GetBody();
	if (!Body->IsRagdoll() || !Limp || !Limp->IsSimulatingPhysics() || !FootHold || !SpearHold)
	{
		return;  // it goes limp a frame or two after the foot has landed
	}
	if (!Held.bFoot)
	{
		// The foot is between the shoulder blades. Held where it lies, whichever way it turns there: a foot is no nail.
		Held.bFoot = true;
		Limp->WakeAllRigidBodies();
		FootHold->GrabComponentAtLocation(Limp, TEXT("spine_03"), Limp->GetBoneLocation(TEXT("spine_03")));
	}
	if (Held.bSpearWanted && !Held.bSpear)
	{
		Held.bSpear = true;
		SpearHold->GrabComponentAtLocation(Limp, TEXT("spine_01"), Held.SpearAt);
	}
	if (Held.Lift >= 0.0f)
	{
		Held.Lift += DeltaTime;
		const double Up = ExecLift * FMath::SmoothStep(0.0f, 1.0f, FMath::Min(1.0f, Held.Lift / ExecLiftSeconds));
		SpearHold->SetTargetLocation(Held.SpearAt + FVector(0.0, 0.0, Up));
	}
	Held.NextStruggle -= DeltaTime;
	if (!Held.bAwake || Victim->dead || Held.NextStruggle > 0.0f)
	{
		return;
	}
	// Arms push at the ground, legs kick, the head comes up: one of them at a time, weaker once the spear is in. Looks only.
	static const FName Limbs[] = {TEXT("lowerarm_l"), TEXT("calf_r"), TEXT("head"), TEXT("lowerarm_r"), TEXT("calf_l"), TEXT("pelvis")};
	const FName Limb = Limbs[FMath::RandHelper(UE_ARRAY_COUNT(Limbs))];
	const double Force = ExecStruggle * (Held.bSpearWanted ? FMath::Max(0.25, 1.0 - 0.35 * Held.Seconds) : 1.0) * (Limb == FName(TEXT("pelvis")) ? 0.5 : 1.0);
	FVector Push = FMath::VRand();
	Push.Z = 0.35 + 0.5 * FMath::Abs(Push.Z);
	Limp->AddImpulse(Push.GetSafeNormal() * Force, Limb, true);
	Held.NextStruggle = ExecStruggleSeconds * FMath::FRandRange(0.6f, 1.5f) * (Held.bSpearWanted ? 1.0f + 0.4f * Held.Seconds : 1.0f);
	++Struggles;
}

void UExecutionSubsystem::MeasureMiss(float DeltaTime)
{
	// How near the sweep of the drawn blade came to the drawn neck, between one frame and the next too: a slow PC draws it far apart.
	if (MissSeconds <= 0.0f || bMissRibs)
	{
		return;
	}
	MissSeconds -= DeltaTime;
	const UWeaponDrawSubsystem* Weapons = GetWorld()->GetSubsystem<UWeaponDrawSubsystem>();
	const UStaticMeshComponent* Blade = Weapons ? Weapons->GetHandsComponent(MissBy) : nullptr;
	const UStaticMesh* Mesh = Blade ? Blade->GetStaticMesh() : nullptr;
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	const ASimPawnActor* Victim = Pawns && MissOf != colony::kNoEntity ? Pawns->FindPawn(MissOf) : nullptr;
	if (const USkeletalMeshComponent* Body = Victim ? Victim->GetDecalMesh() : nullptr)
	{
		MissAt = Body->GetBoneLocation(TEXT("neck_01"));
	}
	if (!Mesh)
	{
		return;
	}
	// The outer half of the weapon: from the far end of its longest side back to its middle.
	const FBox Box = Mesh->GetBoundingBox();
	const FVector Tip = Blade->GetComponentTransform().TransformPosition(FVector(Box.Max.X, Box.GetCenter().Y, Box.GetCenter().Z));
	const FVector Middle = Blade->GetComponentTransform().TransformPosition(FVector(Box.GetCenter().X, Box.GetCenter().Y, Box.GetCenter().Z));
	for (int32 i = bMissSwept ? 1 : 8; i <= 8; ++i)
	{
		const double Share = i / 8.0;
		MissCm = FMath::Min(MissCm, static_cast<float>(FMath::PointDistToSegment(MissAt, FMath::Lerp(MissMiddle, Middle, Share), FMath::Lerp(MissTip, Tip, Share))));
	}
	MissMiddle = Middle;
	MissTip = Tip;
	bMissSwept = true;
}

void UExecutionSubsystem::UpdateJolts(float DeltaTime)
{
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	for (auto It = Pending.CreateIterator(); It; ++It)
	{
		FJolt& Jolt = It.Value();
		ASimPawnActor* Body = Pawns ? Pawns->FindPawn(static_cast<colony::Entity>(It.Key())) : nullptr;
		Jolt.Left -= DeltaTime;
		if (Body && Body->IsRagdoll())
		{
			Body->PushRagdollAt(Jolt.At, Jolt.Push);
			++Jolts;
			It.RemoveCurrent();
		}
		else if (!Body || Jolt.Left <= 0.0f)
		{
			It.RemoveCurrent();
		}
	}
}

bool UExecutionSubsystem::GetFling(colony::Entity Victim, FVector& Out) const
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	const FLast* Last = LastBeat.Find(entt::to_integral(Victim));
	if (!Last || !Bridge || Bridge->GetSteps() - Last->Step > 20)
	{
		return false;
	}
	// It drops and rolls off a little to the side the blade went: nobody hit it off like a ball.
	Out = Last->Along * 90.0 + FVector(0.0, 0.0, 60.0);
	return true;
}

void UExecutionSubsystem::TellHowBodiesLie(const USimSubsystem& Bridge)
{
	// The sim lays the downed where they fell; the drawn body fell by Unreal's physics, or crawls its own way. The sim is told where its
	// neck really is, so that the killer stands where the blow lands on it.
	USimSubsystem* Source = BridgeSource.Get();
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!Source || !Pawns || !PC || !PC->PlayerCameraManager)
	{
		return;
	}
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
	TSet<uint32> Down;
	for (const colony::ThingView& View : Bridge.GetCurrentSnapshot().things)
	{
		if (View.category != colony::ThingCategory::Pawn || (!View.downed && !View.knockedDown) || View.dead || View.carriedBy != colony::kNoEntity)
		{
			continue;
		}
		Down.Add(entt::to_integral(View.id));
		const ASimPawnActor* Actor = Pawns->FindPawn(View.id);
		if (!Actor)
		{
			continue;
		}
		const double Away = FVector::Dist(Actor->GetActorLocation(), Eye) / 100.0;
		const bool bStill = Actor->IsRagdollAsleep() || (Actor->IsRagdoll() && View.executedBy != colony::kNoEntity);
		colony::pairfit::Body Fit;
		if (Away > ExecLieMetres || (!bStill && (Actor->IsRagdoll() || (Away > ExecCrawlMetres && View.executedBy == colony::kNoEntity))) || !Actor->GetFitBody(Fit))
		{
			continue;
		}
		// Seen the way the sim takes its heading: a crawler's is the way it goes.
		const FVector Head = View.crawling ? FVector(View.facingX, View.facingY, 0.0).GetSafeNormal2D() : (ExecF(Fit.neck) - ExecF(Fit.pelvis)).GetSafeNormal2D();
		if (Head.IsNearlyZero())
		{
			continue;
		}
		const FVector From = (ExecF(Fit.neck) - Bridge.SimToWorld(View.x, View.y, View.level)) / 100.0;
		FTold Now;
		Now.Head = FVector2D(Head.X, Head.Y);
		Now.Neck = FVector(FVector::DotProduct(From, Head), From.X * -Head.Y + From.Y * Head.X, FMath::Max(0.05, From.Z));
		Now.bOnBack = Fit.front.z > 0.0;
		const FTold* Before = Told.Find(entt::to_integral(View.id));
		if (Now.Neck.Size() > 2.0 || (Before && (View.crawling || FVector2D::DotProduct(Before->Head, Now.Head) > 0.998) && FVector::Dist(Before->Neck, Now.Neck) < 0.03))
		{
			continue;
		}
		Told.Add(entt::to_integral(View.id), Now);
		colony::BodyLiesCommand Lies;
		Lies.pawn = View.id;
		Lies.headX = static_cast<float>(Head.X);
		Lies.headY = static_cast<float>(Head.Y);
		Lies.onBack = Now.bOnBack;
		Lies.ahead = static_cast<float>(Now.Neck.X);
		Lies.right = static_cast<float>(Now.Neck.Y);
		Lies.height = static_cast<float>(Now.Neck.Z);
		Source->Submit(Lies);
	}
	for (auto It = Told.CreateIterator(); It; ++It)
	{
		if (!Down.Contains(It.Key()))
		{
			It.RemoveCurrent();
		}
	}
}

bool UExecutionSubsystem::HandleKey(APlayerController& PC)
{
	USimSubsystem* Bridge = BridgeSource.Get();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	if (!Bridge || !Bridge->GetSim() || !Protagonist || !Protagonist->IsDirectMode())
	{
		KeyDownAt = -1.0;
		return false;
	}
	const colony::Entity Me = Protagonist->GetControlled();
	const colony::ThingView* View = Bridge->GetCurrentSnapshot().find(Me);
	if (!View)
	{
		KeyDownAt = -1.0;
		return false;
	}
	const bool bPressed = Rim3DKeys::WasPressed(&PC, ERim3DAction::PutDown);
	const bool bDown = Rim3DKeys::IsDown(&PC, ERim3DAction::PutDown);
	const double Now = GetWorld()->GetRealTimeSeconds();
	if (View->executing != colony::kNoEntity)
	{
		// At it: another press ends it. Before the kill the victim is let be, after it the rest is cut short.
		if (bPressed && !bKeyTaken)
		{
			Bridge->Submit(colony::ExecuteCommand{Me, View->executing, colony::ExecuteMode::Stop});
			bCameraSkipped = true;
		}
		KeyDownAt = -1.0;
		bKeyTaken = bKeyTaken && bDown;
		return true;
	}
	bKeyTaken = bKeyTaken && bDown;
	if (bPressed && View->executable != colony::kNoEntity && View->carryingPawn == colony::kNoEntity)
	{
		KeyDownAt = Now;
		KeyOver = View->executable;
	}
	if (KeyDownAt < 0.0)
	{
		return bKeyTaken;
	}
	const bool bLong = Now - KeyDownAt >= ExecHoldSeconds;
	if (bLong || !bDown)
	{
		Bridge->Submit(colony::ExecuteCommand{Me, KeyOver, bLong ? colony::ExecuteMode::Long : colony::ExecuteMode::Quick});
		KeyDownAt = -1.0;
		bKeyTaken = bDown;
	}
	return true;
}

FString UExecutionSubsystem::GetPrompt() const
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const colony::ThingView* View = Bridge && Protagonist && Protagonist->IsDirectMode() ? Bridge->GetCurrentSnapshot().find(Protagonist->GetControlled()) : nullptr;
	if (!View || View->executable == colony::kNoEntity || View->executing != colony::kNoEntity)
	{
		return FString();
	}
	const FString Key = Rim3DKeys::GetKeyLabel(ERim3DAction::PutDown);
	return FString::Printf(TEXT("%s   Execute"), *Key);
}

float UExecutionSubsystem::GetHoldShare() const
{
	return KeyDownAt < 0.0 ? 0.0f : FMath::Clamp(static_cast<float>((GetWorld()->GetRealTimeSeconds() - KeyDownAt) / ExecHoldSeconds), 0.0f, 1.0f);
}

float UExecutionSubsystem::ViewClear(const FVector& Eye, const ASimPawnActor& Killer, const ASimPawnActor& Victim) const
{
	// What of the two can be seen from here: heads and middles, nothing between; and room for the camera itself.
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ExecutionView), false);
	Params.AddIgnoredActor(&Killer);
	Params.AddIgnoredActor(&Victim);
	if (GetWorld()->OverlapBlockingTestByChannel(Eye, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(ExecCameraRadius), Params))
	{
		return 0.0f;
	}
	FVector Points[4] = {Killer.GetActorLocation(), Killer.GetActorLocation() + FVector(0.0, 0.0, 110.0), Victim.GetActorLocation(), Victim.GetActorLocation() + FVector(0.0, 0.0, 30.0)};
	Killer.GetDrawnHeadCentre(Points[1]);
	Victim.GetDrawnHeadCentre(Points[3]);
	Points[0].Z += 60.0;
	Points[2].Z += 25.0;
	float Seen = 0.0f;
	for (const FVector& Point : Points)
	{
		FHitResult Hit;
		const bool bSight = GetWorld()->LineTraceSingleByChannel(Hit, Eye, Point, ECC_Visibility, Params);
		const bool bRoom = GetWorld()->LineTraceTestByChannel(Eye, Point, ECC_Camera, Params);
		Seen += !bRoom && (!bSight || FVector::DistSquared(Hit.ImpactPoint, Point) < FMath::Square(20.0)) ? 0.25f : 0.0f;
	}
	return Seen;
}

bool UExecutionSubsystem::PickView(const ASimPawnActor& Killer, const ASimPawnActor& Victim, const FVector& Usual, const FVector& Middle)
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	if (!Bridge)
	{
		return false;
	}
	// A low three-quarter view that shows both faces best, not far from where the player looks from now. The first distance has all of one
	// who stands and one who lies in the picture; the others are for small rooms.
	const FVector Line = (Killer.GetActorLocation() - Victim.GetActorLocation()).GetSafeNormal2D();
	const double Now = (Usual - Middle).GetSafeNormal2D().Rotation().Yaw;
	double Best = 0.0;
	bool bFound = false;
	for (int32 Turn = 0; Turn < ExecViews; ++Turn)
	{
		for (const FVector2D Way : {FVector2D(420.0, 40.0), FVector2D(330.0, 85.0), FVector2D(240.0, 150.0)})
		{
			const double Yaw = Now + 360.0 * Turn / ExecViews;
			const FVector Out = FRotator(0.0, Yaw, 0.0).Vector();
			FVector Eye = Middle + Out * Way.X + FVector(0.0, 0.0, Way.Y);
			const FVector Local = (Eye - Bridge->GetWorldOrigin()) / 100.0;
			Eye.Z = FMath::Max(Eye.Z, Bridge->SimToWorld(static_cast<float>(Local.X), static_cast<float>(Local.Y), 0).Z + 30.0);
			const float Clear = ViewClear(Eye, Killer, Victim);
			if (Clear < 0.7f)
			{
				continue;
			}
			// Square on to the line between them, and the killer's front rather than the back.
			const double Side = 1.0 - FMath::Abs(FVector::DotProduct(Out, Line));
			const double Front = FVector::DotProduct(Out, Killer.GetActorForwardVector().GetSafeNormal2D());
			const double Far = FMath::Abs(FMath::FindDeltaAngleDegrees(Now, Yaw)) / 180.0;
			const double Score = 1.0 + Clear + 0.6 * Side + 0.35 * Front - 0.7 * Far + (Way.X > 400.0 ? 0.25 : Way.X > 300.0 ? 0.1 : 0.0);
			if (Score > Best)
			{
				Best = Score;
				bFound = true;
				ViewYaw = Yaw;
				ViewDistance = Way.X;
				ViewLift = Way.Y;
			}
		}
	}
	return bFound;
}

bool UExecutionSubsystem::BlendCamera(FVector& Location, FRotator& Rotation, float& Fov, float DeltaTime)
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	const colony::ThingView* Me = Bridge && Protagonist ? Bridge->GetCurrentSnapshot().find(Protagonist->GetControlled()) : nullptr;
	const bool bOn = Me && Me->executing != colony::kNoEntity;
	const ASimPawnActor* Killer = bOn && Pawns ? Pawns->FindPawn(Me->id) : nullptr;
	const ASimPawnActor* Victim = bOn && Pawns ? Pawns->FindPawn(Me->executing) : nullptr;
	if (!bOn)
	{
		bCameraSkipped = false;
		CameraFor = colony::kNoEntity;
	}
	else if (CameraFor != Me->executing)
	{
		CameraFor = Me->executing;
		bCameraSkipped = false;
		bViewPicked = false;
		CameraSeconds = 0.0f;
		BlockedSeconds = 0.0f;
	}
	bCameraWanted = Killer && Victim && !bCameraSkipped && GExecutionCamera.GetValueOnGameThread() != 0;
	if (bCameraWanted)
	{
		const FVector Goal = 0.5 * (Killer->GetActorLocation() + Victim->GetActorLocation()) + FVector(0.0, 0.0, 86.0 * Killer->GetBodyScale());
		CameraMiddle = bViewPicked ? FMath::VInterpTo(CameraMiddle, Goal, DeltaTime, 3.0f) : Goal;
		if (!bViewPicked)
		{
			bViewPicked = PickView(*Killer, *Victim, Location, CameraMiddle);
			bCameraWanted = bViewPicked;  // walled in on every side: the usual camera stays
			bCameraSkipped = !bViewPicked;
		}
	}
	if (bCameraWanted)
	{
		CameraSeconds += DeltaTime;
		const double Turned = ViewYaw + ExecCameraDrift * CameraSeconds;
		const double Near = ViewDistance - (Me->executionLong ? FMath::Min(25.0, 5.0 * CameraSeconds) : 0.0);  // a slow push in on a long one
		const FVector Want = CameraMiddle + FRotator(0.0, Turned, 0.0).Vector() * Near + FVector(0.0, 0.0, ViewLift);
		const bool bClear = ViewClear(Want, *Killer, *Victim) >= 0.5f;
		BlockedFrames += bClear ? 0 : 1;
		BlockedSeconds = bClear ? 0.0f : BlockedSeconds + DeltaTime;
		if (bClear || CameraBlend <= 0.0f)
		{
			CameraAt = Want;
		}
		else if (BlockedSeconds > ExecBlockedSeconds)
		{
			// Cut to another view, as a film would, instead of swinging through whatever is in the way.
			CameraSeconds = 0.0f;
			BlockedSeconds = 0.0f;
			if (!PickView(*Killer, *Victim, CameraAt, CameraMiddle))
			{
				bCameraSkipped = true;
			}
		}
		++CameraFrames;
	}
	CameraBlend = FMath::Clamp(CameraBlend + DeltaTime * (bCameraWanted ? 1.0f / ExecCameraIn : -1.0f / ExecCameraOut), 0.0f, 1.0f);
	if (CameraBlend <= 0.0f)
	{
		return false;
	}
	const double Share = FMath::SmoothStep(0.0f, 1.0f, CameraBlend);
	// Round the two of them, never through them.
	const FVector FromMiddle = Location - CameraMiddle;
	const FVector ToMiddle = CameraAt - CameraMiddle;
	const double FromYaw = FromMiddle.GetSafeNormal2D().Rotation().Yaw;
	const double Round = FromYaw + Share * FMath::FindDeltaAngleDegrees(FromYaw, ToMiddle.GetSafeNormal2D().Rotation().Yaw);
	const FVector Swung = CameraMiddle + FRotator(0.0, Round, 0.0).Vector() * FMath::Lerp(FromMiddle.Size2D(), ToMiddle.Size2D(), Share) + FVector(0.0, 0.0, FMath::Lerp(FromMiddle.Z, ToMiddle.Z, Share));
	// The look leaves its own line quickly for the two in the middle, so that they stay in the picture on the way round.
	const FVector Look = Location + Rotation.Vector() * FromMiddle.Size();
	Location = Swung;
	Rotation = (FMath::Lerp(Look, CameraMiddle, FMath::Min(1.0, 2.0 * Share)) - Swung).Rotation();
	Rotation.Roll = 0.0;
	Fov = FMath::Lerp(Fov, ExecCameraFov, static_cast<float>(Share));
	return true;
}

void UExecutionSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const USimSubsystem* Bridge = BridgeSource.Get();
	if (!Bridge || !Bridge->GetSim())
	{
		Pending.Reset();
		LastBeat.Reset();
		Told.Reset();
		LetGo();
		return;
	}
	const float Game = DeltaTime * static_cast<float>(Bridge->GetSpeed());
	UpdateJolts(Game);
	UpdateHeldDown(Game);
	MeasureMiss(Game);
	LieSeconds += DeltaTime;
	if (LieSeconds > 0.25f)
	{
		LieSeconds = 0.0f;
		TellHowBodiesLie(*Bridge);
		const int64 Steps = Bridge->GetSteps();
		for (auto It = LastBeat.CreateIterator(); It; ++It)
		{
			if (Steps - It.Value().Step > 600 || It.Value().Step > Steps)
			{
				It.RemoveCurrent();
			}
		}
	}
}
