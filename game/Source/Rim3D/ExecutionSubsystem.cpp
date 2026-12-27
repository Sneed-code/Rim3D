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

#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Executions.h"
#include "ColonySim/Hold.h"
#include "ColonySim/PairFit.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

#include "BloodSubsystem.h"
#include "FightSubsystem.h"
#include "KeyBindings.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "SeveredPieceActor.h"
#include "ShooterFeelSubsystem.h"
#include "SimSubsystem.h"
#include "WeaponDrawSubsystem.h"

static TAutoConsoleVariable<int32> GExecutionCamera(TEXT("Execution.Camera"), 1,
	TEXT("1: the camera looks for a clear view of the player's own executions. 0: it stays where it is."), ECVF_Default);

namespace
{
	constexpr float ExecCameraIn = 0.75f;         // seconds
	constexpr float ExecCameraOut = 0.45f;
	constexpr float ExecCameraFov = 60.0f;
	constexpr float ExecCameraDrift = 5.0f;       // degrees a second round the two, so that it isn't a still
	constexpr double ExecCameraRadius = 14.0;     // cm: room round the camera, so no wall is cut open
	constexpr float ExecBlockedSeconds = 0.35f;   // out of sight this long: another view is looked for
	constexpr int32 ExecViews = 16;
	constexpr double ExecLieMetres = 45.0;        // bodies this near the player tell the sim how they lie
	constexpr double ExecCrawlMetres = 6.0;       // a crawler moves on: told only this near, or once somebody comes for it
	constexpr float ExecHeadInSeconds = 0.10f;    // a head just cut off comes this quickly into the hand that has it by the hair
	constexpr double ExecHeadToss = 330.0;        // cm/s, away from the killer
	constexpr double ExecHeadMost = 520.0;        // ...and no faster, whatever the hand did
	constexpr float ExecMissWindow = 0.12f;       // seconds round a blow in which the weapon is measured
	constexpr double ExecJolt = 260.0;            // cm/s, what the blade gives the body where it lands

	FVector ExecF(const colony::pairfit::V3& P) { return FVector(P.x, P.y, P.z); }
	colony::arm::V3 ExecV(const FVector& P) { return colony::arm::V3{P.X, P.Y, P.Z}; }

	/** What a moment of an execution does to the body it happens to. */
	struct FExecWound
	{
		const char* Cue;
		EBloodWound Kind;
		float Damage;
		float Force;
		float Pool;    // cm at once under it; 0: it only bleeds
		float Shake;
		bool bFx;      // the weapon's own burst (a plasma edge, a Zeus hammer)
	};
	constexpr FExecWound ExecWounds[] = {
		{"cut", EBloodWound::Cut, 26.0f, 1.3f, 24.0f, 0.15f, true},
		{"saw", EBloodWound::Cut, 14.0f, 0.8f, 0.0f, 0.0f, false},
		{"chop", EBloodWound::Cut, 32.0f, 1.6f, 22.0f, 0.4f, true},
		{"sever", EBloodWound::Cut, 45.0f, 2.0f, 45.0f, 0.5f, true},
		{"punch", EBloodWound::Blunt, 9.0f, 0.7f, 0.0f, 0.25f, false},
		{"bash", EBloodWound::Blunt, 20.0f, 1.2f, 14.0f, 0.4f, true},
		{"crush", EBloodWound::Blunt, 45.0f, 2.0f, 40.0f, 0.6f, true},
		{"stab", EBloodWound::Stab, 28.0f, 1.2f, 0.0f, 0.3f, true},
		{"drive", EBloodWound::Stab, 22.0f, 1.0f, 26.0f, 0.2f, false},
		{"pull", EBloodWound::Stab, 20.0f, 0.9f, 0.0f, 0.0f, false},
		{"out", EBloodWound::Stab, 40.0f, 1.8f, 42.0f, 0.25f, false},
	};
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
	Heads.Reset();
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

void UExecutionSubsystem::ReadContacts()
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	const colony::DefDatabase* Defs = Bridge ? Bridge->GetDefs().get() : nullptr;
	if (ContactsOf != Defs)
	{
		ContactsOf = Defs;
		Contacts = Defs ? colony::execfit::contactsFrom(*Defs) : std::vector<colony::execfit::Contacts>();
	}
}

const colony::execfit::Contacts* UExecutionSubsystem::GetContacts(const colony::ThingView& Killer) const
{
	return Killer.executing != colony::kNoEntity && Killer.executionMove >= 0 && static_cast<size_t>(Killer.executionMove) < Contacts.size()
		? &Contacts[static_cast<size_t>(Killer.executionMove)] : nullptr;
}

bool UExecutionSubsystem::DrivesShaft(const colony::ThingView& Killer) const
{
	const colony::execfit::Contacts* Move = GetContacts(Killer);
	return Move && Move->aim == colony::execfit::Mark::Ribs;
}

bool UExecutionSubsystem::GetHandShift(const colony::ThingView& Killer, const colony::pairfit::Body& Mine, colony::execfit::Shift& Out) const
{
	const colony::execfit::Contacts* Move = GetContacts(Killer);
	const USimPawnSubsystem* Pawns = Move ? GetWorld()->GetSubsystem<USimPawnSubsystem>() : nullptr;
	const ASimPawnActor* Victim = Pawns ? Pawns->FindPawn(Killer.executing) : nullptr;
	colony::pairfit::Body Theirs;
	if (!Victim || !Victim->GetFitBody(Theirs))
	{
		return false;
	}
	// Which way the weapon runs out of the hand: a shift of the hand doesn't turn it, so as it was drawn last will do.
	FVector Way = Killer.facingX != 0.0f || Killer.facingY != 0.0f ? FVector(Killer.facingX, Killer.facingY, 0.0) : FVector::ForwardVector;
	const UWeaponDrawSubsystem* Weapons = GetWorld()->GetSubsystem<UWeaponDrawSubsystem>();
	const UStaticMeshComponent* Weapon = Weapons ? Weapons->GetHandsComponent(Killer.id) : nullptr;
	colony::WeaponHold Hold;
	const USimSubsystem* Bridge = BridgeSource.Get();
	const bool bHeld = Weapon && Bridge && Bridge->GetDefs() && Killer.weapon.valid() && colony::holdFor(*Bridge->GetDefs(), Killer.weapon, Hold);
	Way = bHeld ? Weapon->GetForwardVector() : Way;
	Out = colony::execfit::shiftFor(*Move, Killer.executionSeconds, Mine, Theirs, ExecV(Way), (bHeld && Hold.hands == 2) || DrivesShaft(Killer), colony::arm::V3{0.0, 0.0, 1.0});
	return true;
}

bool UExecutionSubsystem::GetMark(const colony::ThingView& Killer, FVector& Out) const
{
	const colony::execfit::Contacts* Move = GetContacts(Killer);
	const USimPawnSubsystem* Pawns = Move ? GetWorld()->GetSubsystem<USimPawnSubsystem>() : nullptr;
	const ASimPawnActor* Victim = Pawns ? Pawns->FindPawn(Killer.executing) : nullptr;
	const ASimPawnActor* Actor = Pawns ? Pawns->FindPawn(Killer.id) : nullptr;
	colony::pairfit::Body Theirs;
	colony::arm::V3 At;
	if (!Victim || !Actor || !Victim->GetFitBody(Theirs) ||
		!colony::execfit::markOn(Theirs, Move->aim, ExecV(Actor->GetActorLocation()), colony::arm::V3{0.0, 0.0, 1.0}, At))
	{
		return false;
	}
	Out = ExecF(At);
	return true;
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
	const FExecWound* Wound = nullptr;
	for (const FExecWound& One : ExecWounds)
	{
		Wound = Event.message == One.Cue ? &One : Wound;
	}
	const ASimPawnActor* Killer = Pawns->FindPawn(Event.thing);
	const ASimPawnActor* Victim = Pawns->FindPawn(Event.target);
	USkeletalMeshComponent* Mesh = Victim ? Victim->GetDecalMesh() : nullptr;
	if (!Wound || !Killer || !Mesh)
	{
		return;
	}
	const bool bKills = (Event.count & 4) != 0;
	const colony::ThingView* View = Bridge->GetCurrentSnapshot().find(Event.thing);
	FVector At = Mesh->GetBoneLocation(TEXT("neck_01"));
	if (View)
	{
		ReadContacts();
		GetMark(*View, At);
	}
	// A swung blade comes down from the right to the left of whoever swings it and leaves the same way; a drawn one goes along; a spear goes in
	// ahead and comes out toward the killer.
	const FVector Ahead = Killer->GetActorForwardVector().GetSafeNormal2D();
	const FVector Left(Ahead.Y, -Ahead.X, 0.0);
	const bool bIn = Event.message == "stab" || Event.message == "drive";
	const bool bOut = Event.message == "pull" || Event.message == "out";
	const FVector Way = bIn ? (Ahead * 0.5 - FVector::UpVector).GetSafeNormal() : bOut ? (FVector::UpVector - Ahead * 0.4).GetSafeNormal()
		: Wound->Kind == EBloodWound::Blunt ? (Ahead * 0.4 - FVector::UpVector).GetSafeNormal()
		: (Left * 0.75 + Ahead * 0.25 - FVector::UpVector * (Event.message == "saw" ? 0.1 : 0.6)).GetSafeNormal();
	const colony::Def* Weapon = Event.def.valid() ? &Bridge->GetDefs()->get(Event.def) : nullptr;
	const std::string Fx = Weapon ? Weapon->text("visual.hitFx.kind") : std::string();
	const bool bBurns = Fx == "burn";
	if (UFightSubsystem* Fight = GetWorld()->GetSubsystem<UFightSubsystem>(); Fight && Wound->bFx && !Fx.empty())
	{
		Fight->SpawnExecutionFx(Event.thing, Event.target, At, Way, bBurns);
	}
	if (bKills)
	{
		// The body feels it as soon as physics has it. Whoever dies on hands and knees topples to the side.
		FLast& Last = LastBeat.FindOrAdd(entt::to_integral(Event.target));
		Last.Step = Bridge->GetSteps();
		Last.Along = Left;
		FJolt& Jolt = Pending.FindOrAdd(entt::to_integral(Event.target));
		Jolt = FJolt();
		Jolt.At = Mesh->GetBoneLocation(TEXT("spine_03"));
		Jolt.Push = bOut ? FVector::UpVector * (0.35 * ExecJolt)
			: Wound->Kind == EBloodWound::Blunt ? (Ahead * 0.3 - FVector::UpVector * 0.2) * ExecJolt
			: (Left * 0.8 + Ahead * 0.2 + FVector::UpVector * 0.25) * ExecJolt;
	}
	if (UBloodSubsystem* Blood = GetWorld()->GetSubsystem<UBloodSubsystem>(); Blood && Blood->IsReady() && !bBurns)
	{
		FBloodHit Hit;
		Hit.At = At;
		Hit.Direction = Way;
		Hit.Victim = Event.target;
		Hit.Mesh = Mesh;
		Hit.Kind = Wound->Kind;
		Hit.Damage = Wound->Damage;
		Hit.Force = Wound->Force;
		Blood->AddHit(Hit);
		if (Wound->Pool > 0.0f)
		{
			Blood->AddBurstPool(At, Event.target, Wound->Pool * Victim->GetBodyScale(), Victim);
		}
	}
	if (UShooterFeelSubsystem* Feel = Wound->Shake > 0.0f ? GetWorld()->GetSubsystem<UShooterFeelSubsystem>() : nullptr)
	{
		const APlayerController* PC = GetWorld()->GetFirstPlayerController();
		const FVector Eye = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : At;
		const float Near = FMath::Clamp(1.0f - static_cast<float>(FVector::Dist(Eye, At)) / 900.0f, 0.0f, 1.0f);
		if (Near > 0.0f)
		{
			Feel->AddShake(Wound->Shake * Near, 0.2f, 18.0f);
		}
	}
}

void UExecutionSubsystem::UpdateHeads(float DeltaTime)
{
	// A head cut off with a hand in its hair stays in that hand, and is tossed when the clip opens it.
	const USimSubsystem* Bridge = BridgeSource.Get();
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	const UFightSubsystem* Fight = GetWorld()->GetSubsystem<UFightSubsystem>();
	if (!Bridge || !Pawns || !Fight || DeltaTime <= 0.0f)
	{
		return;
	}
	for (const colony::ThingView& View : Bridge->GetCurrentSnapshot().things)
	{
		const colony::execfit::Contacts* Move = View.executing != colony::kNoEntity ? GetContacts(View) : nullptr;
		if (!Move || Move->headTo <= Move->headFrom || View.executionSeconds < Move->headFrom || View.executionSeconds >= Move->headTo ||
			Heads.Contains(entt::to_integral(View.id)))
		{
			continue;
		}
		const ASimPawnActor* Killer = Pawns->FindPawn(View.id);
		const USkeletalMeshComponent* Mesh = Killer ? Killer->GetDecalMesh() : nullptr;
		ASeveredPieceActor* Head = Mesh ? Fight->FindHeadOf(View.executing) : nullptr;
		if (!Head || Mesh->GetBoneIndex(TEXT("hand_l")) == INDEX_NONE || Head->IsHeld() || FVector::Dist(Head->GetActorLocation(), Mesh->GetBoneLocation(TEXT("hand_l"))) > 120.0)
		{
			continue;
		}
		FHeadHeld& Held = Heads.Add(entt::to_integral(View.id));
		Head->Hold();
		Held.Head = Head;
		Held.InHand = Head->GetActorTransform().GetRelativeTransform(FTransform(Mesh->GetBoneQuaternion(TEXT("hand_l")), Mesh->GetBoneLocation(TEXT("hand_l"))));
		Held.Last = Head->GetActorLocation();
		++HeadsHeld;
	}
	for (auto It = Heads.CreateIterator(); It; ++It)
	{
		FHeadHeld& Held = It.Value();
		ASeveredPieceActor* Head = Held.Head.Get();
		if (!Head)
		{
			It.RemoveCurrent();
			continue;
		}
		const colony::Entity Who = static_cast<colony::Entity>(It.Key());
		const colony::ThingView* View = Bridge->GetCurrentSnapshot().find(Who);
		const colony::execfit::Contacts* Move = View ? GetContacts(*View) : nullptr;
		const ASimPawnActor* Killer = Pawns->FindPawn(Who);
		const USkeletalMeshComponent* Mesh = Killer ? Killer->GetDecalMesh() : nullptr;
		if (!Move || !Mesh || Killer->IsRagdoll() || View->executionSeconds >= Move->headTo)
		{
			// Tossed ahead with the hand's own swing; broken off, it just drops.
			const bool bToss = Move && Mesh && !Killer->IsRagdoll();
			const FVector Way = bToss ? (Killer->GetActorForwardVector().GetSafeNormal2D() * 0.85 + FVector::UpVector * 0.55) * ExecHeadToss : FVector::ZeroVector;
			Head->Release((Held.Speed * 0.5 + Way).GetClampedToMaxSize(ExecHeadMost), bToss ? FRotator(-210.0, 60.0, 90.0) : FRotator::ZeroRotator);
			HeadsTossed += bToss ? 1 : 0;
			It.RemoveCurrent();
			continue;
		}
		// By the hair: it hangs straight down from the fist, turned as it was cut off, so it swings with the arm but never sticks out of the hand.
		Held.In = FMath::Min(1.0f, Held.In + DeltaTime / ExecHeadInSeconds);
		const FTransform Hand(Mesh->GetBoneQuaternion(TEXT("hand_l")), Mesh->GetBoneLocation(TEXT("hand_l")));
		const FTransform Rigid = Held.InHand * Hand;
		const FVector Fist = Mesh->GetBoneLocation(TEXT("middle_01_l"));
		const FVector Hangs = Fist - FVector::UpVector * Head->GetReachCm() * 0.55;
		const double Share = FMath::SmoothStep(0.0, 1.0, static_cast<double>(Held.In));
		const FVector At = FMath::Lerp(Rigid.GetLocation(), Hangs, Share);
		Held.Speed = FMath::Lerp(Held.Speed, (At - Held.Last) / DeltaTime, 0.5);
		Held.Last = At;
		Head->SetActorLocation(At);
	}
}

void UExecutionSubsystem::MeasureMiss(float DeltaTime)
{
	// How near the drawn weapon comes to its place on the drawn body as a blow lands, between one frame and the next too: a slow PC draws it far
	// apart. The player's own only.
	const USimSubsystem* Bridge = BridgeSource.Get();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const colony::ThingView* Me = Bridge && Protagonist ? Bridge->GetCurrentSnapshot().find(Protagonist->GetControlled()) : nullptr;
	if (!Me || Me->executing == colony::kNoEntity)
	{
		MissBlow = -1;
		return;
	}
	const colony::execfit::Contacts* Move = GetContacts(*Me);
	if (!Move)
	{
		MissWorst = -1.0f;  // on its way to one
		MissBlow = -1;
		return;
	}
	int32 Blow = -1;
	for (size_t I = 0; I < Move->lands.size(); ++I)
	{
		Blow = FMath::Abs(Me->executionSeconds - Move->lands[I]) <= ExecMissWindow ? static_cast<int32>(I) : Blow;
	}
	const auto Close = [this]()
	{
		MissWorst = MissBlow >= 0 && MissCm < 900.0f ? FMath::Max(MissWorst, MissCm) : MissWorst;
	};
	if (Blow != MissBlow)
	{
		Close();
		MissBlow = Blow;
		MissCm = 1000.0f;
		bMissSwept = false;
	}
	FVector Mark;
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	const ASimPawnActor* Killer = Pawns ? Pawns->FindPawn(Me->id) : nullptr;
	const USkeletalMeshComponent* Hand = Killer ? Killer->GetDecalMesh() : nullptr;
	const ASimPawnActor* Victim = Pawns ? Pawns->FindPawn(Me->executing) : nullptr;
	if (Blow < 0 || !Hand || !Victim || Victim->IsRagdoll() || !GetMark(*Me, Mark))
	{
		return;
	}
	const UWeaponDrawSubsystem* Weapons = GetWorld()->GetSubsystem<UWeaponDrawSubsystem>();
	const UStaticMeshComponent* Blade = Weapons ? Weapons->GetHandsComponent(Me->id) : nullptr;
	const UStaticMesh* Mesh = Blade ? Blade->GetStaticMesh() : nullptr;
	FVector Tip = Hand->GetBoneLocation(TEXT("middle_01_r"));
	FVector Middle = Hand->GetBoneLocation(TEXT("hand_r"));
	if (Mesh)
	{
		// The outer half of the weapon: from the far end of its longest side back to its middle.
		const FBox Box = Mesh->GetBoundingBox();
		Tip = Blade->GetComponentTransform().TransformPosition(FVector(Box.Max.X, Box.GetCenter().Y, Box.GetCenter().Z));
		Middle = Blade->GetComponentTransform().TransformPosition(FVector(Box.GetCenter().X, Box.GetCenter().Y, Box.GetCenter().Z));
	}
	for (int32 i = bMissSwept ? 1 : 8; i <= 8; ++i)
	{
		const double Share = i / 8.0;
		MissCm = FMath::Min(MissCm, static_cast<float>(FMath::PointDistToSegment(Mark, FMath::Lerp(MissMiddle, Middle, Share), FMath::Lerp(MissTip, Tip, Share))));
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
	const colony::ThingView* View = Bridge && Bridge->GetSim() && Protagonist && Protagonist->IsDirectMode()
		? Bridge->GetCurrentSnapshot().find(Protagonist->GetControlled()) : nullptr;
	const bool bPressed = Rim3DKeys::WasPressed(&PC, ERim3DAction::PutDown);
	bKeyTaken = bKeyTaken && Rim3DKeys::IsDown(&PC, ERim3DAction::PutDown);
	if (!View)
	{
		return false;
	}
	if (View->executing != colony::kNoEntity)
	{
		// At it: another press ends it. Before the kill the victim is let be, after it the rest is cut short.
		if (bPressed)
		{
			Bridge->Submit(colony::ExecuteCommand{View->id, View->executing, colony::ExecuteMode::Stop});
			bCameraSkipped = true;
			bKeyTaken = true;
		}
		return true;
	}
	if (bPressed && View->executable != colony::kNoEntity && View->carryingPawn == colony::kNoEntity)
	{
		Bridge->Submit(colony::ExecuteCommand{View->id, View->executable, colony::ExecuteMode::Long});
		bKeyTaken = true;
	}
	return bKeyTaken;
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
		const double Near = ViewDistance - FMath::Min(25.0, 5.0 * CameraSeconds);  // a slow push in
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
		Heads.Reset();
		ContactsOf = nullptr;
		Contacts.clear();
		return;
	}
	ReadContacts();
	const float Game = DeltaTime * static_cast<float>(Bridge->GetSpeed());
	UpdateJolts(Game);
	UpdateHeads(Game);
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
