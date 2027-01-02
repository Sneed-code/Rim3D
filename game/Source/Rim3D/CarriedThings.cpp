#include "CarriedThings.h"

#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"

#include "ColonySim/Defs.h"
#include "ColonySim/HandHolds.h"
#include "ColonySim/PairFit.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/WorkMotions.h"

#include <algorithm>

#include "BuildingSubsystem.h"
#include "FaceHold.h"
#include "FrameCost.h"
#include "HoldDraw.h"
#include "MakeHumanAnimInstance.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"
#include "WorkToolSubsystem.h"

namespace
{
	TAutoConsoleVariable<int32> GCarriedThings(TEXT("Carried.Things"), 1, TEXT("1 shows what people carry and use at their chores; 0 off."));
	TAutoConsoleVariable<float> GCarriedLieSeconds(TEXT("Carried.LieSeconds"), 20.0f, TEXT("Seconds a dropped thing lies at least; then it goes once nobody looks at it."));

	constexpr double CarriedOutSeconds = 0.28;      // as the rule has it (Carried.cpp)
	constexpr double CarriedRunSpeed = 260.0;       // cm/s: nobody runs with a crate
	constexpr double CarriedNearCm = 300.0;         // litter this near is offered to the one who bends down
	constexpr int32 CarriedLitterMost = 80;

	colony::arm::V3 CarriedV(const FVector& P) { return colony::arm::V3{P.X, P.Y, P.Z}; }
	FVector CarriedF(const colony::arm::V3& P) { return FVector(P.x, P.y, P.z); }

	colony::holds::Placed CarriedPlaced(const FTransform& T)
	{
		colony::holds::Placed Out;
		Out.at = CarriedV(T.GetLocation());
		Out.x = CarriedV(T.GetUnitAxis(EAxis::X));
		Out.z = CarriedV(T.GetUnitAxis(EAxis::Z));
		return Out;
	}
	FTransform CarriedTransform(const colony::holds::Placed& P, double Scale)
	{
		return FTransform(FRotationMatrix::MakeFromXZ(CarriedF(P.x), CarriedF(P.z)).ToQuat(), CarriedF(P.at), FVector(Scale));
	}

	bool CarriedBearer(const ASimPawnActor& Actor, colony::holds::Bearer& Out)
	{
		colony::pairfit::Body Body;
		if (!Actor.GetFitBody(Body) || !FaceHold::HandOf(Actor, true, Out.right) || !FaceHold::HandOf(Actor, false, Out.left))
		{
			return false;
		}
		const double Size = Actor.GetBodyScale();
		const double Wide = 1.0 + 0.5 * FMath::Max(0.0, static_cast<double>(Actor.GetBodyGirth()));
		const FVector Neck = CarriedF(Body.neck);
		const FVector Skull = CarriedF(Body.head);
		const FVector Up = (Skull - Neck).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		const FVector Trunk = (Neck - CarriedF(Body.pelvis)).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		const FVector Side = (CarriedF(Body.hip[1]) - CarriedF(Body.hip[0])).GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector);
		Out.head = CarriedV(Skull + Up * (19.0 * Size));
		Out.shoulderR = CarriedV(CarriedF(Body.shoulder[1]) + Trunk * (6.5 * Size * Wide));
		Out.shoulderL = CarriedV(CarriedF(Body.shoulder[0]) + Trunk * (6.5 * Size * Wide));
		Out.hipR = CarriedV(CarriedF(Body.hip[1]) + Side * (7.0 * Size * Wide) + Trunk * (9.0 * Size));
		Out.hipL = CarriedV(CarriedF(Body.hip[0]) - Side * (7.0 * Size * Wide) + Trunk * (9.0 * Size));
		Out.ahead = Body.front;
		Out.up = colony::arm::V3{0.0, 0.0, 1.0};
		Out.size = Size;
		FVector Lips, Face;
		Out.mouth = Actor.GetLips(Lips, Face);
		if (Out.mouth)
		{
			Out.lips = CarriedV(Lips);
			Out.face = CarriedV(Face);
		}
		return true;
	}
	/** The hands as the clip has them: what hangs between two hands that are brought to it must not follow them. */
	void CarriedClipHands(const ASimPawnActor& Actor, colony::holds::Bearer& Body)
	{
		colony::holds::Hand Right, Left;
		if (Actor.GetClipHand(true, Right) && Actor.GetClipHand(false, Left))
		{
			Body.right = Right;
			Body.left = Left;
		}
	}

	/** At the right hip, or for a long thing across the back, its head over the right shoulder. */
	bool CarriedAway(const ASimPawnActor& Actor, bool bLong, FTransform& Out)
	{
		colony::pairfit::Body Body;
		if (!Actor.GetFitBody(Body))
		{
			return false;
		}
		const double Size = Actor.GetBodyScale();
		const FVector Ahead = CarriedF(Body.front).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		const FVector Hip = CarriedF(Body.hip[1]);
		const FVector Side = (Hip - CarriedF(Body.hip[0])).GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector);
		const FVector Trunk = (CarriedF(Body.neck) - CarriedF(Body.pelvis)).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		if (bLong)
		{
			const FVector Along = (Trunk + Side * 0.45).GetSafeNormal();
			Out = FTransform(FRotationMatrix::MakeFromXZ(Along, -Ahead).ToQuat(), CarriedF(Body.chest) - Ahead * (17.0 * Size));
			return true;
		}
		Out = FTransform(FRotationMatrix::MakeFromXZ(-Trunk, Ahead).ToQuat(), Hip + Side * (7.0 * Size) + Trunk * (9.0 * Size) - Ahead * (4.0 * Size));
		return true;
	}

	FTransform CarriedBlend(const FTransform& A, const FTransform& B, double Share)
	{
		const double S = FMath::SmoothStep(0.0, 1.0, Share);
		return FTransform(FQuat::Slerp(A.GetRotation(), B.GetRotation(), S), FMath::Lerp(A.GetLocation(), B.GetLocation(), S), FMath::Lerp(A.GetScale3D(), B.GetScale3D(), S));
	}

	/** What moves along with a body: its actor's turn about the middle of the hips. */
	bool CarriedHips(const ASimPawnActor& Actor, FTransform& Out)
	{
		const USkeletalMeshComponent* Mesh = HoldDraw::VisibleMesh(Actor);
		static const FName Pelvis(TEXT("pelvis"));
		if (!Mesh || Mesh->GetBoneIndex(Pelvis) == INDEX_NONE)
		{
			return false;
		}
		Out = FTransform(Actor.GetActorRotation(), Mesh->GetBoneLocation(Pelvis));
		return true;
	}
}

UCarriedThingsSubsystem* UCarriedThingsSubsystem::Get(const UWorld* World)
{
	return World ? World->GetSubsystem<UCarriedThingsSubsystem>() : nullptr;
}

bool UCarriedThingsSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UCarriedThingsSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UCarriedThingsSubsystem, STATGROUP_Tickables);
}

void UCarriedThingsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	BridgeSource = Collection.InitializeDependency<USimSubsystem>();
	Collection.InitializeDependency<USimPawnSubsystem>();
	Collection.InitializeDependency<UWorkToolSubsystem>();
}

void UCarriedThingsSubsystem::Deinitialize()
{
	Carrying.Reset();
	Litter.Reset();
	Going.Reset();
	Lifted.Reset();
	if (Holder)
	{
		Holder->Destroy();
		Holder = nullptr;
	}
	Super::Deinitialize();
}

void UCarriedThingsSubsystem::Remove(const TWeakObjectPtr<UStaticMeshComponent>& Drawn)
{
	if (Drawn.IsValid())
	{
		Drawn->DestroyComponent();
	}
}

UStaticMeshComponent* UCarriedThingsSubsystem::Draw(UStaticMesh* Mesh)
{
	if (!Mesh || !GetWorld())
	{
		return nullptr;
	}
	if (!Holder)
	{
		FActorSpawnParameters Spawn;
		Spawn.ObjectFlags |= RF_Transient;
		Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Spawn);
		if (!Holder)
		{
			return nullptr;
		}
		USceneComponent* Root = NewObject<USceneComponent>(Holder);
		Holder->SetRootComponent(Root);
		Root->RegisterComponent();
	}
	UStaticMeshComponent* Made = NewObject<UStaticMeshComponent>(Holder);
	Made->SetMobility(EComponentMobility::Movable);
	Made->SetStaticMesh(Mesh);
	Made->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Made->SetCanEverAffectNavigation(false);
	Made->SetCastShadow(true);
	Made->SetupAttachment(Holder->GetRootComponent());
	Made->RegisterComponent();
	return Made;
}

void UCarriedThingsSubsystem::Put(UStaticMeshComponent& Drawn, const colony::carried::Placed& At, double Scale)
{
	Drawn.SetWorldTransform(CarriedTransform(At, FMath::Max(0.01, Scale)));
}

bool UCarriedThingsSubsystem::Loses(const ASimPawnActor& Actor, const colony::ThingView& Now)
{
	return Actor.IsRagdoll() || Actor.IsHitReacting() || Now.downed || Now.dead || Now.knockedDown || Now.thrown || Now.fighting || Now.stunnedFor > 0 || Now.motionPush ||
		Now.heldBy != colony::kNoEntity || (Now.drafted && !Now.sheltering);
}

FTransform UCarriedThingsSubsystem::TakeOut(const ASimPawnActor& Actor, const FTransform& InHand, double Since, bool bLong)
{
	FTransform From;
	if (Since >= CarriedOutSeconds || Since < 0.0 || !CarriedAway(Actor, bLong, From))
	{
		return InHand;
	}
	From.SetScale3D(FVector(bLong ? 0.6 : 0.3));
	return CarriedBlend(From, InHand, Since / CarriedOutSeconds);
}

const colony::ThingView* UCarriedThingsSubsystem::ViewOf(const ASimPawnActor& Actor) const
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	if (Bridge)
	{
		for (const colony::ThingView& One : Bridge->GetCurrentSnapshot().things)
		{
			if (One.id == Actor.GetThing())
			{
				return &One;
			}
		}
	}
	return nullptr;
}

void UCarriedThingsSubsystem::LetGo(ASimPawnActor& Actor, UStaticMesh* Mesh, const FTransform& World, bool bLong, bool bLies)
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	const colony::ThingView* Now = Bridge ? ViewOf(Actor) : nullptr;
	FTransform Hips;
	if (!Mesh || !Now || GCarriedThings.GetValueOnGameThread() == 0 || Actor.IsHidden() || !CarriedHips(Actor, Hips))
	{
		return;
	}
	UStaticMeshComponent* Drawn = Draw(Mesh);
	if (!Drawn)
	{
		return;
	}
	Drawn->SetWorldTransform(World);
	if (bLies || Loses(Actor, *Now))
	{
		// Flat on the side it is thinnest on.
		const FBox Box = Mesh->GetBoundingBox();
		colony::carried::Kind Kind;
		Kind.name = "tool";
		const FVector Half = Box.GetExtent();
		Kind.liesUp = Half.X <= Half.Y && Half.X <= Half.Z ? 0 : (Half.Y <= Half.Z ? 1 : 2);
		Kind.lies = Kind.liesUp == 0 ? Half.X : (Kind.liesUp == 1 ? Half.Y : Half.Z);
		Kind.tip = FMath::Max(0.0, static_cast<double>(Box.Max.X));
		Kind.tail = FMath::Max(0.0, static_cast<double>(-Box.Min.X));
		FLitter& Falls = Litter.AddDefaulted_GetRef();
		Falls.Thing = colony::carried::Loose(Kind, CarriedPlaced(World), CarriedV(Actor.GetActorForwardVector() * (0.5 * Actor.GetGroundSpeed())), bLies);
		if (bLies)
		{
			Falls.Thing.rest();
		}
		Falls.Floor = Bridge->SimToWorld(Now->x, Now->y, Now->level).Z;
		Falls.Drawn = Drawn;
		return;
	}
	FGoing& Goes = Going.AddDefaulted_GetRef();
	Goes.Actor = &Actor;
	Goes.Drawn = Drawn;
	Goes.From = World.GetRelativeTransform(Hips);
	Goes.bLong = bLong;
}

const colony::ThingView* UCarriedThingsSubsystem::LiftedBuilding(const USimSubsystem& Bridge, const colony::WorkMotion& Motion, const FVector& Middle) const
{
	const colony::DefDatabase* Defs = Bridge.GetDefs().get();
	const std::string Name = Defs ? Defs->get(Motion.def).text("lifts") : std::string();
	const colony::DefId Wanted = Name.empty() ? colony::DefId() : Defs->idOf("Things", Name);
	const colony::ThingView* Best = nullptr;
	double Near = 150.0;
	if (Wanted.valid())
	{
		for (const colony::ThingView& Thing : Bridge.GetCurrentSnapshot().things)
		{
			const double Far = Thing.def == Wanted ? FVector::Dist2D(Bridge.SimToWorld(Thing.x, Thing.y, Thing.level), Middle) : Near;
			if (Far < Near)
			{
				Near = Far;
				Best = &Thing;
			}
		}
	}
	return Best;
}

void UCarriedThingsSubsystem::HideLifted()
{
	TSet<uint32> Now;
	for (const TPair<TWeakObjectPtr<ASimPawnActor>, TSharedPtr<FCarrying>>& Pair : Carrying)
	{
		if (Pair.Value->Lifts != 0)
		{
			Now.Add(Pair.Value->Lifts);
		}
	}
	for (const FLitter& One : Litter)
	{
		if (One.Stands != 0)
		{
			Now.Add(One.Stands);
		}
	}
	if (Now.Num() == Lifted.Num() && Now.Includes(Lifted))
	{
		return;
	}
	Lifted = MoveTemp(Now);
	if (UBuildingSubsystem* Buildings = GetWorld()->GetSubsystem<UBuildingSubsystem>())
	{
		Buildings->SetLiftedThings(Lifted);
	}
}

void UCarriedThingsSubsystem::Grip(ASimPawnActor& Actor, FCarrying& Has) const
{
	UMakeHumanAnimInstance* Anim = Actor.GetMakeHumanAnim();
	if (!Anim)
	{
		return;
	}
	bool bHolds[2] = {false, false};
	for (const colony::carried::Shown& One : Has.Carrier.shown())
	{
		const auto Kind = std::find_if(Kinds.begin(), Kinds.end(), [&One](const colony::carried::Kind& K) { return K.name == One.thing; });
		if (Kind == Kinds.end() || One.scale < 0.95)
		{
			continue;
		}
		// Round it only where the hand really is at it.
		const colony::holds::Hold Hold = Kind->hold;
		const bool bFist = Hold == colony::holds::Hold::Fist || Hold == colony::holds::Hold::Hang || Hold == colony::holds::Hold::Staff || Hold == colony::holds::Hold::Sheet;
		for (int32 Side = 0; bFist && Side < 2; ++Side)
		{
			colony::holds::Hand Hand;
			if (FaceHold::HandOf(Actor, Side == 1, Hand))
			{
				const FVector Palm = CarriedF(Hand.middle1);
				const FVector At = CarriedF(One.at.at);
				const FVector Along = CarriedF(One.at.x) * (Hold == colony::holds::Hold::Staff ? 80.0 : 12.0);
				const double Far = Hold == colony::holds::Hold::Sheet ? 0.0 : FMath::PointDistToSegment(Palm, At - Along, At + Along);
				bHolds[Side] = bHolds[Side] || Far < 9.0 + Kind->thick;
			}
		}
	}
	for (int32 Side = 0; Side < 2; ++Side)
	{
		if (bHolds[Side] || Has.bGripped[Side])
		{
			Anim->SetPairGrip(Side == 1, bHolds[Side]);
			Has.bGripped[Side] = bHolds[Side];
		}
	}
}

void UCarriedThingsSubsystem::StepPawn(USimSubsystem& Bridge, UWorkToolSubsystem& Tools, ASimPawnActor& Actor, const colony::ThingView& Now, FCarrying& Has, double Seconds)
{
	USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	const colony::MotionBook& Book = Pawns->GetMotionBook();
	const std::vector<colony::MotionView>& Motions = Bridge.GetCurrentSnapshot().motions;
	const colony::MotionView* View = Now.motion >= 0 && static_cast<size_t>(Now.motion) < Motions.size() ? &Motions[static_cast<size_t>(Now.motion)] : nullptr;
	colony::carried::Carrier::Ask Ask;
	Has.Spans = nullptr;
	Has.bShares = false;
	if (!CarriedBearer(Actor, Ask.body))
	{
		return;
	}
	const bool bLoses = Loses(Actor, Now);
	Has.bLoses = bLoses;
	// The clip on show: a load over the walk, or the motion itself.
	bool bOver = false;
	for (const bool bLoad : {true, false})
	{
		const colony::MotionTrack& Track = bLoad ? Actor.GetLoadTrack() : Actor.GetMotionTrack();
		const colony::WorkMotion* Motion = Track.atMain() ? Book.find(Track.playing()) : nullptr;
		const int32 Take = Track.now().take;
		if (!Motion || Take < 0 || static_cast<size_t>(Take) >= Book.takes.size())
		{
			continue;
		}
		const bool bPartner = Take == Motion->partner && View && View->side == static_cast<uint8>(colony::MotionSide::Partner);
		const std::vector<colony::carried::Span>& Spans = bPartner ? Motion->partnerThings : Motion->things;
		// (One whose partner has the thing holds the other end of it: the rule asks where those hands are.)
		const bool bShares = bPartner && Spans.empty() && std::any_of(Motion->things.begin(), Motion->things.end(), [this](const colony::carried::Span& One) { return Gripped(One.thing); });
		if (Spans.empty() && Has.Carrier.empty() && !bShares)
		{
			continue;
		}
		Has.bShares = bShares;
		Has.Spans = bLoses ? nullptr : &Spans;
		Has.Time = Track.now().time;
		Ask.spans = &Spans;
		Ask.time = Track.now().time;
		Ask.length = Book.takes[static_cast<size_t>(Take)].seconds;
		Ask.serial = Track.now().serial * 2 + (bLoad ? 1 : 0);
		bOver = true;
		// What two lift is a piece of the town's own furniture: from where it stands, and back there.
		if (!Motion->things.empty() && !bPartner && Has.Lifts == 0 && Ask.time >= Motion->things[0].from && Has.Carrier.empty())
		{
			if (const colony::ThingView* Stands = View ? LiftedBuilding(Bridge, *Motion, (Actor.GetActorLocation() + CarriedF(Ask.body.ahead) * 110.0)) : nullptr)
			{
				const auto Kind = std::find_if(Kinds.begin(), Kinds.end(), [&](const colony::carried::Kind& K) { return K.name == Motion->things[0].thing; });
				FTransform At;
				UBuildingSubsystem* Buildings = GetWorld()->GetSubsystem<UBuildingSubsystem>();
				if (Kind != Kinds.end() && Buildings && Ask.time < Motion->things[0].to && 
					Buildings->GetPlacedTransform(Stands->def, colony::CellPos{FMath::FloorToInt32(Stands->x), FMath::FloorToInt32(Stands->y), Stands->level}, Stands->rotation, At))
				{
					At.AddToTranslation(FVector(0.0, 0.0, Kind->lies));
					FLitter& Here = Litter.AddDefaulted_GetRef();
					Here.Thing = colony::carried::Loose(*Kind, CarriedPlaced(At), colony::arm::V3{}, true);
					Here.Thing.rest();
					Here.Floor = At.GetLocation().Z - Kind->lies;
					Has.Lifts = static_cast<uint32>(entt::to_integral(Stands->id));
					Has.LiftedFrom = At;
				}
			}
		}
		break;
	}
	if (!bOver && Has.Carrier.empty())
	{
		Grip(Actor, Has);
		return;
	}
	const std::vector<colony::carried::Shown>& Held = Has.Carrier.shown();
	if (Has.bShares || (Ask.spans && std::any_of(Ask.spans->begin(), Ask.spans->end(), [this](const colony::carried::Span& One) { return Gripped(One.thing); })) ||
		std::any_of(Held.begin(), Held.end(), [this](const colony::carried::Shown& One) { return Gripped(One.thing); }))
	{
		CarriedClipHands(Actor, Ask.body);
	}
	using colony::carried::Leaves;
	Ask.leaves = bLoses ? Leaves::Loses : (Actor.GetGroundSpeed() > CarriedRunSpeed ? Leaves::Runs : Leaves::Calm);
	if (bLoses)
	{
		Ask.spans = nullptr;
	}
	Ask.floor = Bridge.SimToWorld(Now.x, Now.y, Now.level).Z;
	Ask.dt = Seconds;
	if (const ASimPawnActor* Other = View && View->with != colony::kNoEntity ? Pawns->FindPawn(View->with) : nullptr)
	{
		const TSharedPtr<FCarrying>* Theirs = Carrying.Find(const_cast<ASimPawnActor*>(Other));
		Ask.partner = Theirs ? &(*Theirs)->Carrier : nullptr;
	}
	// What lies about near, in the rule's own terms; what it takes from there is gone from here, what it lets go of comes here.
	std::vector<colony::carried::Loose> Near;
	TArray<int32> NearAt;
	for (int32 I = 0; I < Litter.Num(); ++I)
	{
		if (FVector::DistSquared(CarriedF(Litter[I].Thing.at().at), Actor.GetActorLocation()) < CarriedNearCm * CarriedNearCm)
		{
			Near.push_back(Litter[I].Thing);
			NearAt.Add(I);
		}
	}
	Ask.lying = &Near;
	Has.Carrier.step(Kinds, Ask);
	size_t Left = 0;
	for (int32 I = 0; I < NearAt.Num(); ++I)
	{
		FLitter& Was = Litter[NearAt[I]];
		const FVector Lay = CarriedF(Was.Thing.at().at);
		if (Left < Near.size() && Near[Left].thing() == Was.Thing.thing() && CarriedF(Near[Left].at().at).Equals(Lay, 0.001))
		{
			++Left;
			continue;
		}
		Remove(Was.Drawn);
		Was.Lay = -1.0;  // taken up
	}
	for (; Left < Near.size(); ++Left)
	{
		FLitter& Falls = Litter.AddDefaulted_GetRef();
		Falls.Thing = Near[Left];
		Falls.Floor = Ask.floor;
		Falls.Drawn = Draw(Tools.GetMotionMesh(Near[Left].thing()));
		Falls.Stands = Has.Lifts;
		Falls.Place = Has.LiftedFrom;
		Has.Lifts = 0;
		if (Falls.Drawn.IsValid())
		{
			Put(*Falls.Drawn, Falls.Thing.at(), 1.0);
		}
	}
	Litter.RemoveAll([](const FLitter& One) { return One.Lay < 0.0; });
	if (Has.Carrier.empty())
	{
		Has.Lifts = 0;
	}
	// The models.
	FTransform Hips;
	const bool bHips = CarriedHips(Actor, Hips);
	TMap<int32, TWeakObjectPtr<UStaticMeshComponent>> Drawn;
	TMap<int32, FVector> Last;
	for (const colony::carried::Shown& One : Has.Carrier.shown())
	{
		TWeakObjectPtr<UStaticMeshComponent> Model = Has.Drawn.FindRef(One.id);
		Has.Drawn.Remove(One.id);
		if (!Model.IsValid())
		{
			Model = Draw(Tools.GetMotionMesh(One.thing));
		}
		if (Model.IsValid())
		{
			Put(*Model, One.at, One.scale);
			Model->SetVisibility(!Actor.IsHidden());
		}
		Drawn.Add(One.id, Model);
		if (bHips)
		{
			const FVector Here = Hips.InverseTransformPosition(CarriedF(One.at.at));
			if (const FVector* Was = Has.Last.Find(One.id))
			{
				FurthestJump = FMath::Max(FurthestJump, FVector::Dist(*Was, Here));
			}
			Last.Add(One.id, Here);
		}
	}
	for (const TPair<int32, TWeakObjectPtr<UStaticMeshComponent>>& Gone : Has.Drawn)
	{
		Remove(Gone.Value);
	}
	Has.Drawn = MoveTemp(Drawn);
	Has.Last = MoveTemp(Last);
	Grip(Actor, Has);
}

bool UCarriedThingsSubsystem::Gripped(const std::string& Thing) const
{
	return std::any_of(Kinds.begin(), Kinds.end(), [&Thing](const colony::carried::Kind& One) { return One.grip.on && One.name == Thing; });
}

double UCarriedThingsSubsystem::TakeFurthestGap(int32& OutHands)
{
	const double Far = FurthestGap;
	OutHands = GapHands;
	FurthestGap = 0.0;
	GapHands = 0;
	return Far;
}

void UCarriedThingsSubsystem::StepHands(USimSubsystem& Bridge, ASimPawnActor& Actor, const colony::ThingView& Now, FCarrying& Has, double Seconds)
{
	UMakeHumanAnimInstance* Anim = Actor.GetMakeHumanAnim();
	colony::carried::Gripper::Ask Ask;
	const bool bOwn = Has.Spans && std::any_of(Has.Spans->begin(), Has.Spans->end(), [this](const colony::carried::Span& One) { return Gripped(One.thing); });
	if (!Anim || (!bOwn && !Has.bShares && Has.Gripper.idle() && !Has.bAtGrips) || !CarriedBearer(Actor, Ask.body))
	{
		return;
	}
	const colony::holds::Bearer Drawn = Ask.body;
	CarriedClipHands(Actor, Ask.body);
	Ask.spans = Has.Spans;
	Ask.time = Has.Time;
	Ask.holder = &Has.Carrier;
	Ask.loses = Has.bLoses;
	TSharedPtr<FCarrying> Theirs;
	if (Has.bShares)
	{
		const std::vector<colony::MotionView>& Motions = Bridge.GetCurrentSnapshot().motions;
		const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
		ASimPawnActor* Other = Now.motion >= 0 && static_cast<size_t>(Now.motion) < Motions.size() ? Pawns->FindPawn(Motions[static_cast<size_t>(Now.motion)].with) : nullptr;
		Theirs = Other ? Carrying.FindRef(Other) : nullptr;
		Ask.spans = Theirs.IsValid() ? Theirs->Spans : nullptr;
		Ask.holder = Theirs.IsValid() ? &Theirs->Carrier : nullptr;
		Ask.helps = true;
	}
	std::vector<colony::carried::Loose> Near;
	for (const FLitter& One : Litter)
	{
		if (FVector::DistSquared(CarriedF(One.Thing.at().at), Actor.GetActorLocation()) < CarriedNearCm * CarriedNearCm)
		{
			Near.push_back(One.Thing);
		}
	}
	Ask.lying = &Near;
	Ask.floor = Bridge.SimToWorld(Now.x, Now.y, Now.level).Z;
	Ask.dt = Seconds;
	Has.Gripper.step(Kinds, Ask);
	const bool bHas = !Has.Gripper.idle() && !Actor.IsRagdoll();
	if (!bHas && !Has.bAtGrips)
	{
		return;
	}
	Has.bAtGrips = bHas;
	Actor.SetHandsCarry(bHas);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const bool bRight = Side == 1;
		const colony::carried::Want& Want = Has.Gripper.hand(bRight);
		const float Weight = bHas ? static_cast<float>(Want.weight) : 0.0f;
		const FVector Wrist = CarriedF(Want.wrist);
		if (Want.turned)
		{
			Anim->SetPairHand(bRight, Weight, Wrist, CarriedF(Want.frame.fingers), CarriedF(Want.frame.palm));
			if (Weight > 0.5f && Has.Gripper.bar())
			{
				Anim->SetPairGrip(bRight, true);
			}
		}
		else
		{
			Anim->SetPairShift(bRight, Weight, Wrist - CarriedF((bRight ? Ask.body.right : Ask.body.left).wrist));
		}
		if (Weight > 0.99f)
		{
			FurthestGap = FMath::Max(FurthestGap, FVector::Dist(Wrist, CarriedF((bRight ? Drawn.right : Drawn.left).wrist)));
			++GapHands;
		}
	}
}

void UCarriedThingsSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("carried things");
	USimSubsystem* Bridge = BridgeSource.Get();
	USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	UWorkToolSubsystem* Tools = GetWorld()->GetSubsystem<UWorkToolSubsystem>();
	const bool bOn = Bridge && Bridge->GetSim() && Bridge->GetDefs() && Pawns && Tools && GCarriedThings.GetValueOnGameThread() != 0;
	if (bOn && KindsOf != Bridge->GetDefs().get())
	{
		KindsOf = Bridge->GetDefs().get();
		Kinds = colony::carried::readKinds(*Bridge->GetDefs());
	}
	// As fast as the game goes, and not at all while it is paused.
	const double Seconds = bOn ? static_cast<double>(DeltaTime) * FMath::Max(0, Bridge->GetSpeed()) : 0.0;
	for (TPair<TWeakObjectPtr<ASimPawnActor>, TSharedPtr<FCarrying>>& Pair : Carrying)
	{
		Pair.Value->bSeen = false;
	}
	if (bOn)
	{
		TArray<TPair<const colony::ThingView*, ASimPawnActor*>> Ask;
		const colony::MotionBook& Book = Pawns->GetMotionBook();
		for (const colony::ThingView& Now : Bridge->GetCurrentSnapshot().things)
		{
			if (Now.category != colony::ThingCategory::Pawn)
			{
				continue;
			}
			ASimPawnActor* Actor = Pawns->FindPawn(Now.id);
			if (!Actor)
			{
				continue;
			}
			TSharedPtr<FCarrying>* Has = Carrying.Find(Actor);
			if (!Has)
			{
				const colony::WorkMotion* Load = Book.find(Actor->GetLoadTrack().playing());
				const colony::WorkMotion* Motion = Book.find(Actor->GetMotionTrack().playing());
				if (!(Load && !Load->things.empty()) && !(Motion && (!Motion->things.empty() || !Motion->partnerThings.empty())))
				{
					continue;
				}
				Has = &Carrying.Add(Actor, MakeShared<FCarrying>());
			}
			(*Has)->bSeen = true;
			Ask.Add({&Now, Actor});
		}
		for (const TPair<const colony::ThingView*, ASimPawnActor*>& One : Ask)
		{
			StepPawn(*Bridge, *Tools, *One.Value, *One.Key, **Carrying.Find(One.Value), Seconds);
		}
		for (const TPair<const colony::ThingView*, ASimPawnActor*>& One : Ask)
		{
			StepHands(*Bridge, *One.Value, *One.Key, **Carrying.Find(One.Value), Seconds);
		}
	}
	for (auto It = Carrying.CreateIterator(); It; ++It)
	{
		FCarrying& Has = *It->Value;
		const bool bIdle = Has.Carrier.empty() && !Has.bGripped[0] && !Has.bGripped[1] && !Has.bShares && !Has.bAtGrips && Has.Gripper.idle();
		if (!Has.bSeen || bIdle)
		{
			if (ASimPawnActor* Actor = Has.bAtGrips ? It->Key.Get() : nullptr)
			{
				Actor->SetHandsCarry(false);
				if (UMakeHumanAnimInstance* Anim = Actor->GetMakeHumanAnim())
				{
					Anim->SetPairShift(true, 0.0f);
					Anim->SetPairShift(false, 0.0f);
				}
			}
			for (const TPair<int32, TWeakObjectPtr<UStaticMeshComponent>>& Gone : Has.Drawn)
			{
				Remove(Gone.Value);
			}
			It.RemoveCurrent();
		}
	}
	// On their way back to a belt.
	for (int32 I = Going.Num() - 1; I >= 0; --I)
	{
		FGoing& One = Going[I];
		One.Gone += Seconds;
		FTransform Hips, Away;
		if (!One.Actor.IsValid() || !One.Drawn.IsValid() || One.Gone >= CarriedOutSeconds || !CarriedHips(*One.Actor, Hips) || !CarriedAway(*One.Actor, One.bLong, Away))
		{
			Remove(One.Drawn);
			Going.RemoveAtSwap(I);
			continue;
		}
		Away.SetScale3D(FVector(One.bLong ? 0.6 : 0.3));
		One.Drawn->SetWorldTransform(CarriedBlend(One.From * Hips, Away, One.Gone / CarriedOutSeconds));
	}
	// What lies about: it stays as long as somebody may see it.
	for (int32 I = Litter.Num() - 1; I >= 0; --I)
	{
		FLitter& One = Litter[I];
		const bool bWas = One.Thing.still();
		// (In short steps: a frame that took long must not throw it through the ground.)
		for (double Rest = FMath::Min(Seconds, 1.0); Rest > 1.0e-5 && !One.Thing.still(); Rest -= 1.0 / 60.0)
		{
			One.Thing.step(FMath::Min(Rest, 1.0 / 60.0), One.Floor);
		}
		One.Lay += Seconds;
		if (!bWas && One.Drawn.IsValid())
		{
			Put(*One.Drawn, One.Thing.at(), 1.0);
		}
		if (One.Stands != 0 && One.Thing.still() && One.Drawn.IsValid())
		{
			// A piece of furniture goes the last finger's width to where it belongs, and then is that piece again.
			FTransform Here = One.Drawn->GetComponentTransform();
			const bool bFlip = FVector::DotProduct(Here.GetUnitAxis(EAxis::X), One.Place.GetUnitAxis(EAxis::X)) < 0.0;
			const FTransform There(bFlip ? FQuat(FVector::UpVector, UE_DOUBLE_PI) * One.Place.GetRotation() : One.Place.GetRotation(), One.Place.GetLocation());
			const double Share = FMath::Clamp(Seconds * 9.0, 0.0, 1.0);
			Here = FTransform(FQuat::Slerp(Here.GetRotation(), There.GetRotation(), Share), FMath::Lerp(Here.GetLocation(), There.GetLocation(), Share));
			One.Drawn->SetWorldTransform(Here);
			if (FVector::Dist(Here.GetLocation(), There.GetLocation()) < 0.3 || One.Lay > 6.0)
			{
				One.Stands = 0;
				One.Ends = 0.25;  // both for a moment: the building is drawn again with the next frames
			}
		}
		else if (One.Ends > 0.0)
		{
			One.Ends = FMath::Max(1.0e-6, One.Ends - static_cast<double>(DeltaTime));
		}
		const bool bStands = One.Ends > 0.0 && One.Ends < 1.0e-5;
		const bool bLong = One.Lay > GCarriedLieSeconds.GetValueOnGameThread() && One.Drawn.IsValid() && !One.Drawn->WasRecentlyRendered(1.0f);
		if (!bOn || bStands || bLong || !One.Drawn.IsValid() || I < Litter.Num() - CarriedLitterMost)
		{
			Remove(One.Drawn);
			Litter.RemoveAt(I);
		}
	}
	HideLifted();
}

void UCarriedThingsSubsystem::GetShown(const ASimPawnActor* Actor, TArray<FShownThing>& Out) const
{
	Out.Reset();
	const TSharedPtr<FCarrying>* Has = Carrying.Find(const_cast<ASimPawnActor*>(Actor));
	for (const colony::carried::Shown& One : Has ? (*Has)->Carrier.shown() : std::vector<colony::carried::Shown>())
	{
		Out.Add(FShownThing{FName(UTF8_TO_TCHAR(One.thing.c_str())), CarriedTransform(One.at, One.scale)});
	}
}

double UCarriedThingsSubsystem::TakeFurthestJump()
{
	const double Was = FurthestJump;
	FurthestJump = 0.0;
	return Was;
}
