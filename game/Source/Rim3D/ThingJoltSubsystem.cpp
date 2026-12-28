#include "ThingJoltSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Power.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Topple.h"

#include "BlastFxSubsystem.h"
#include "BuildingSubsystem.h"
#include "FrameCost.h"
#include "IsmDiff.h"
#include "LooseSubsystem.h"
#include "SimSubsystem.h"

namespace
{
	TAutoConsoleVariable<int32> GThingJoltEnable(
		TEXT("ThingJolt.Enable"), 1, TEXT("1: things rock, swing and hop when hit or blasted, and fall into place."), ECVF_Default);
	TAutoConsoleVariable<float> GThingJoltMetres(
		TEXT("ThingJolt.Metres"), 45.0f, TEXT("How near the camera things answer."), ECVF_Default);
	TAutoConsoleVariable<int32> GThingJoltMax(
		TEXT("ThingJolt.Max"), 64, TEXT("Most things moving at once; more hold still."), ECVF_Default);
	TAutoConsoleVariable<int32> GThingJoltExhaust(
		TEXT("ThingJolt.Exhaust"), 1, TEXT("1: running generators that burn fuel smoke."), ECVF_Default);

	/** Puffs a second from one running generator. */
	constexpr float ThingJoltPuffRate = 3.0f;

	uint32 ThingJoltId(colony::Entity Thing)
	{
		return static_cast<uint32>(entt::to_integral(Thing));
	}
}

bool UThingJoltSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UThingJoltSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UThingJoltSubsystem, STATGROUP_Tickables);
}

void UThingJoltSubsystem::Initialize(FSubsystemCollectionBase& InCollection)
{
	Super::Initialize(InCollection);
	if (USimSubsystem* Sim = InCollection.InitializeDependency<USimSubsystem>())
	{
		Bridge = Sim;
		EventHandle = Sim->OnSimEvent.AddUObject(this, &UThingJoltSubsystem::OnSimEvent);
	}
	InCollection.InitializeDependency<UBuildingSubsystem>();  // it redraws first, then this moves what it drew
	InCollection.InitializeDependency<UBlastFxSubsystem>();
}

void UThingJoltSubsystem::Deinitialize()
{
	if (USimSubsystem* Sim = Bridge.Get())
	{
		Sim->OnSimEvent.Remove(EventHandle);
	}
	Jolts.Reset();
	Super::Deinitialize();
}

bool UThingJoltSubsystem::IsNear(float X, float Y, float Z) const
{
	const USimSubsystem* Source = Bridge.Get();
	const double Reach = static_cast<double>(FMath::Max(1.0f, GThingJoltMetres.GetValueOnGameThread())) * 100.0;
	return Source && FVector::DistSquared(Source->GetWorldOrigin() + FVector(X, Y, Z) * 100.0, Eye) < Reach * Reach;
}

bool UThingJoltSubsystem::Locate(FPiece& Piece)
{
	UInstancedStaticMeshComponent* Component = Piece.Component.Get();
	if (!Component)
	{
		return false;
	}
	const auto IsIt = [Component, &Piece](int32 Index)
	{
		FTransform At;
		return Component->GetInstanceTransform(Index, At, false) && At.GetLocation().Equals(Piece.Last.GetLocation(), 0.05) &&
			At.GetRotation().AngularDistance(Piece.Last.GetRotation()) < 0.002;
	};
	if (Component->IsValidInstance(Piece.Index) && IsIt(Piece.Index))
	{
		return true;
	}
	for (int32 Index = 0; Index < Component->GetInstanceCount(); ++Index)
	{
		if (IsIt(Index))
		{
			Piece.Index = Index;
			return true;
		}
	}
	return false;
}

void UThingJoltSubsystem::Put(FPiece& Piece, const FTransform& To) const
{
	if (UInstancedStaticMeshComponent* Component = Piece.Component.Get())
	{
		Component->UpdateInstanceTransform(Piece.Index, To, false, !FIsmDiff::IsOn(), true);
		Piece.Last = To;
	}
}

void UThingJoltSubsystem::Restore(FJolt& Jolt) const
{
	for (FPiece& Piece : Jolt.Pieces)
	{
		if (Locate(Piece))
		{
			Put(Piece, Piece.Base);
		}
	}
}

bool UThingJoltSubsystem::Find(const colony::ThingView& View, FJolt& Jolt) const
{
	UBuildingSubsystem* Buildings = GetWorld()->GetSubsystem<UBuildingSubsystem>();
	if (!Buildings)
	{
		return false;
	}
	TArray<TPair<UInstancedStaticMeshComponent*, int32>> Drawn;
	Buildings->FindDrawn(View, Drawn);
	Jolt.Pieces.Reset();
	for (const TPair<UInstancedStaticMeshComponent*, int32>& One : Drawn)
	{
		FPiece Piece;
		Piece.Component = One.Key;
		Piece.Index = One.Value;
		if (!One.Key->GetInstanceTransform(One.Value, Piece.Base, false) || !One.Key->GetStaticMesh())
		{
			continue;
		}
		// Not one another thing is moving just now: where that stands isn't its place.
		bool bTaken = false;
		for (const TPair<uint32, FJolt>& Other : Jolts)
		{
			for (const FPiece& Theirs : Other.Value.Pieces)
			{
				bTaken |= &Other.Value != &Jolt && Theirs.Component.Get() == One.Key && Theirs.Last.GetLocation().Equals(Piece.Base.GetLocation(), 0.05);
			}
		}
		if (bTaken)
		{
			continue;
		}
		Piece.Last = Piece.Base;
		const FBox Bounds = One.Key->GetStaticMesh()->GetBoundingBox().TransformBy(Piece.Base);
		Piece.Middle = Bounds.GetCenter();
		Piece.Top = FVector(Piece.Base.GetLocation().X, Piece.Base.GetLocation().Y, Bounds.Max.Z);
		Piece.DownCm = static_cast<float>(Bounds.GetExtent().Z);
		Jolt.Pieces.Add(Piece);
	}
	return !Jolt.Pieces.IsEmpty();
}

UThingJoltSubsystem::FJolt* UThingJoltSubsystem::Touch(const colony::ThingView& View)
{
	const uint32 Id = ThingJoltId(View.id);
	if (FJolt* Have = Jolts.Find(Id))
	{
		return Have;
	}
	const colony::Sim* Sim = Bridge.IsValid() ? Bridge->GetSim() : nullptr;
	if (!Sim || Jolts.Num() >= GThingJoltMax.GetValueOnGameThread() || !IsNear(View.x, View.y, View.z))
	{
		return nullptr;
	}
	const colony::Def& Def = Sim->defs().get(View.def);
	FJolt Jolt;
	if (View.category == colony::ThingCategory::Item)
	{
		if (ULooseSubsystem::Get(GetWorld()))
		{
			return nullptr;  // what lies loose moves by the one rule for loose things (docs/design/loose-things.md)
		}
		Jolt.Thing.kind = colony::JoltKind::Loose;
		Jolt.Thing.massKg = FMath::Clamp(static_cast<float>(Sim->jobs().massOf(View.def)), 0.2f, 400.0f);
	}
	else if (Def.flag("building.hangsFromCeiling"))
	{
		Jolt.Thing.kind = colony::JoltKind::Hangs;
		Jolt.Thing.massKg = 6.0f;
	}
	else if (Sim->topple().toppleable(View.id))
	{
		Jolt.Thing.kind = colony::JoltKind::Stands;
		Jolt.Thing.massKg = FMath::Max(2.0f, Sim->topple().massKg(View.id));
	}
	else
	{
		return nullptr;  // built into the ground, a wall, a turret: it stands firm
	}
	if (!Find(View, Jolt))
	{
		return nullptr;
	}
	Jolt.Thing.width = static_cast<float>(FMath::Max(1, FMath::Min(View.sizeX, View.sizeY)));
	Jolt.Thing.height = FMath::Max(0.1f, Jolt.Pieces[0].DownCm * 0.02f);
	++Started;
	return &Jolts.Add(Id, MoveTemp(Jolt));
}

void UThingJoltSubsystem::Push(const colony::ThingView& View, const FVector2f& Way, float Impulse)
{
	if (FJolt* Jolt = Touch(View))
	{
		const FVector2f Dir = Way.IsNearlyZero() ? FVector2f(1.0f, 0.0f) : Way;
		Jolt->Motion.push(Jolt->Thing, Dir.X, Dir.Y, Impulse, ThingJoltId(View.id) * 2654435761u);
		if (Jolt->Motion.still())
		{
			Jolts.Remove(ThingJoltId(View.id));  // too light a touch to show
		}
	}
}

void UThingJoltSubsystem::OnSimEvent(const colony::Event& Event)
{
	const USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim() || GThingJoltEnable.GetValueOnGameThread() == 0)
	{
		return;
	}
	const colony::Snapshot& Snapshot = Source->GetCurrentSnapshot();
	const FVector2f Cell(static_cast<float>(Event.cell.x) + 0.5f, static_cast<float>(Event.cell.y) + 0.5f);
	switch (Event.type)
	{
		case colony::EventType::Explosion:
		{
			const float Reach = FMath::Clamp(Event.amount * 3.0f, 4.0f, 30.0f);
			for (const colony::ThingView& View : Snapshot.things)
			{
				if (View.category == colony::ThingCategory::Pawn || View.level != Event.cell.level)
				{
					continue;
				}
				const FVector2f Way(View.x - Event.x, View.y - Event.y);
				const float Away = Way.Size();
				if (Away < Reach)
				{
					// The wave's push falls off with the distance, and a big thing catches more of it.
					const float Share = FMath::Square(1.0f - Away / Reach);
					const float Catch = View.category == colony::ThingCategory::Item ? 0.12f : static_cast<float>(View.sizeX * View.sizeY);
					Push(View, Way, 260.0f * Share * Catch * FMath::Clamp(Event.amount / 3.0f, 0.5f, 2.5f));
				}
			}
			break;
		}
		case colony::EventType::ProjectileHit:
		case colony::EventType::MeleeHit:
			if (Event.hit == colony::ProjectileHitKind::Building)
			{
				if (const colony::ThingView* View = Snapshot.find(Event.target))
				{
					const bool bBlow = Event.type == colony::EventType::MeleeHit;
					FVector2f Way(View->x - Event.x, View->y - Event.y);
					if (const colony::ThingView* From = bBlow ? Snapshot.find(Event.thing) : nullptr)
					{
						Way = FVector2f(View->x - From->x, View->y - From->y);
					}
					Push(*View, Way, bBlow ? 18.0f + Event.amount : 3.0f + 0.35f * Event.amount);
				}
			}
			break;
		case colony::EventType::CellMined:
			Bursts.Add({Cell, Event.cell.level, 1.1f, 1.8f});
			break;
		case colony::EventType::PlantRemoved:
			if (Event.message == "broken")
			{
				Bursts.Add({Cell, Event.cell.level, 0.7f, 1.8f});  // (a felled tree's logs wait for it to come down: UTreeFallSubsystem)
			}
			break;
		case colony::EventType::BuildingWrecked:
			Bursts.Add({FVector2f(Event.x, Event.y), Event.cell.level, 0.9f, 2.5f});
			break;
		case colony::EventType::PawnDied:
			if (const colony::ThingView* View = Snapshot.find(Event.thing))
			{
				Bursts.Add({FVector2f(View->x, View->y), View->level, 1.0f, 1.8f});
			}
			break;
		case colony::EventType::ThingSpawned:
			if (Spawned.Num() < 128)
			{
				Spawned.Add(Event.thing);
			}
			break;
		default:
			break;
	}
}

void UThingJoltSubsystem::DropSpawned(const colony::Snapshot& Snapshot)
{
	for (const colony::Entity Thing : Spawned)
	{
		const colony::ThingView* View = Bursts.IsEmpty() ? nullptr : Snapshot.find(Thing);
		if (!View || View->category != colony::ThingCategory::Item || View->storeOn != colony::kNoEntity)
		{
			continue;
		}
		for (const FBurst& Burst : Bursts)
		{
			const FVector2f From = Burst.At - FVector2f(View->x, View->y);
			if (Burst.Level != View->level || From.Size() > Burst.ReachM)
			{
				continue;
			}
			if (FJolt* Jolt = Touch(*View))
			{
				Jolt->Motion.drop(Jolt->Thing, Burst.HeightM * Random.FRandRange(0.8f, 1.1f), From.X * 0.8f, From.Y * 0.8f, ThingJoltId(Thing) * 2654435761u);
			}
			break;
		}
	}
	Spawned.Reset();
	Bursts.Reset();
}

void UThingJoltSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("thing jolt");
	Super::Tick(DeltaTime);
	const USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0);
	if (!Sim || !Camera)
	{
		return;
	}
	Eye = Camera->GetCameraLocation();
	if (BuiltGeneration != Source->GetSimGeneration())
	{
		// A new game or a load: everything is drawn afresh.
		BuiltGeneration = Source->GetSimGeneration();
		Jolts.Reset();
		Bursts.Reset();
		Spawned.Reset();
		Burners.Reset();
	}
	const colony::Snapshot& Snapshot = Source->GetCurrentSnapshot();
	DropSpawned(Snapshot);
	const float Seconds = FMath::Min(DeltaTime, 0.25f) * static_cast<float>(FMath::Max(Source->GetSpeed(), 0));
	if (Seconds <= 0.0f)
	{
		return;  // paused: everything waits where it is
	}
	Exhaust(*Sim, Snapshot, Seconds);

	TArray<uint32> Done;
	for (TPair<uint32, FJolt>& Pair : Jolts)
	{
		FJolt& Jolt = Pair.Value;
		bool bAll = true;
		for (FPiece& Piece : Jolt.Pieces)
		{
			bAll &= Locate(Piece);
		}
		if (!bAll)
		{
			// Its chunk was drawn again (it was damaged, moved, picked up): take the new instances up, or let it go.
			Restore(Jolt);
			const colony::ThingView* View = Snapshot.find(static_cast<colony::Entity>(Pair.Key));
			if (!View || !Find(*View, Jolt))
			{
				Done.Add(Pair.Key);
				continue;
			}
		}
		Jolt.Motion.step(Seconds);
		if (Jolt.Motion.still())
		{
			Restore(Jolt);
			Done.Add(Pair.Key);
			continue;
		}
		const colony::JoltPose Pose = Jolt.Motion.pose();
		const FVector Way(Pose.axisX, Pose.axisY, 0.0);
		const FVector Axis = FVector::CrossProduct(FVector::UpVector, Way).GetSafeNormal();
		const bool bHangs = Jolt.Thing.kind == colony::JoltKind::Hangs;
		// Hanging, its foot goes that way and its hook stays.
		const FQuat Lean = Axis.IsNearlyZero() ? FQuat::Identity : FQuat(Axis, bHangs ? -Pose.angle : Pose.angle);
		const FQuat Turn = Lean * FQuat(FVector::UpVector, Pose.turn);
		const FVector Off = FVector(Pose.alongX, Pose.alongY, Pose.up) * 100.0;
		for (FPiece& Piece : Jolt.Pieces)
		{
			FVector Pivot = Piece.Middle;
			if (bHangs)
			{
				Pivot = Piece.Top;
			}
			else if (Jolt.Thing.kind == colony::JoltKind::Stands)
			{
				// It rocks up on the edge it is pushed towards.
				Pivot = Jolt.Pieces[0].Base.GetLocation() + Way.GetSafeNormal() * (Jolt.Thing.width * 45.0);
			}
			FTransform To = Piece.Base;
			To.SetRotation((Turn * Piece.Base.GetRotation()).GetNormalized());
			To.SetLocation(Pivot + Turn.RotateVector(Piece.Base.GetLocation() - Pivot) + Off);
			Put(Piece, To);
		}
	}
	for (const uint32 Id : Done)
	{
		Jolts.Remove(Id);
	}
}

void UThingJoltSubsystem::Exhaust(const colony::Sim& Sim, const colony::Snapshot& Snapshot, float Seconds)
{
	UBlastFxSubsystem* Fx = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	const UBuildingSubsystem* Buildings = GetWorld()->GetSubsystem<UBuildingSubsystem>();
	ExhaustOwed += Seconds * ThingJoltPuffRate;
	if (ExhaustOwed < 1.0f)
	{
		return;
	}
	ExhaustOwed = 0.0f;  // at most one puff a frame each, however fast the game runs
	if (!Fx || !Fx->IsReady() || !Buildings || GThingJoltExhaust.GetValueOnGameThread() == 0)
	{
		return;
	}
	const FVector Origin = Bridge->GetWorldOrigin();
	for (const colony::ThingView& View : Snapshot.things)
	{
		if (View.category != colony::ThingCategory::Building || View.fuelCapacity <= 0.0f || View.fuel <= 0.0f || View.toppled ||
			View.stage != colony::ConstructionStage::Built || View.power != colony::PowerState::Powered || !IsNear(View.x, View.y, View.z))
		{
			continue;
		}
		const int32 Key = static_cast<int32>(View.def.value);
		const bool* Known = Burners.Find(Key);
		if (!Known)
		{
			Known = &Burners.Add(Key, Sim.defs().get(View.def).number("power.output", 0.0) > 0.0);
		}
		if (!*Known)
		{
			continue;
		}
		const FVector Top = Origin + FVector(View.x * 100.0, View.y * 100.0, View.z * 100.0 + Buildings->GetDrawnHeightCm(View.def));
		// Dark and quick off the pipe, then thin and carried off by the wind.
		Fx->AddEntrySmoke(Top, FVector(Random.FRandRange(-8.0f, 8.0f), Random.FRandRange(-8.0f, 8.0f), Random.FRandRange(70.0f, 110.0f)), 8.0f,
			Random.FRandRange(55.0f, 85.0f), Random.FRandRange(1.6f, 2.4f), 0.22f, FLinearColor(0.16f, 0.155f, 0.15f), 0.0f);
		++Puffs;
	}
}
