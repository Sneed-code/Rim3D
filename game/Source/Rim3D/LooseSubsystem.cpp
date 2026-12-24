#include "LooseSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformProperties.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "ProceduralMeshComponent.h"
#include "StaticMeshResources.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/BodyMass.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Roads.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include "BuildingSubsystem.h"
#include "ClothSubsystem.h"
#include "IsmDiff.h"
#include "SeveredPieceActor.h"
#include "SimSubsystem.h"

#include <cmath>
#include <vector>

namespace
{
	TAutoConsoleVariable<int32> GLooseEnable(TEXT("Loose.Enable"), 1,
		TEXT("1: everything loose moves by one rule, by its weight and shape (docs/design/loose-things.md). 0: each kind by its own older sums."), ECVF_Default);
	TAutoConsoleVariable<int32> GLooseStats(TEXT("Loose.Stats"), 0,
		TEXT("1: logs once a second how many loose things there are, how many move and what it costs."), ECVF_Default);

	/** How much is measured in one frame: a plain mesh costs 1, a skinned piece of a body 4. */
	constexpr int32 LooseRoom = 8;
	constexpr int32 LooseSkinCost = 4;
	/** Only walkers and vehicles this near the camera push things about, metres. */
	constexpr float LooseStepMetres = 25.0f;
	constexpr float LooseSwingReachCm = 95.0f;

	uint32 LooseKey(colony::Entity Thing)
	{
		return static_cast<uint32>(entt::to_integral(Thing));
	}

	colony::loose::Quat LooseTurn(const FQuat& Q)
	{
		return {static_cast<float>(Q.X), static_cast<float>(Q.Y), static_cast<float>(Q.Z), static_cast<float>(Q.W)};
	}

	FQuat LooseTurn(const colony::loose::Quat& Q)
	{
		return FQuat(Q.x, Q.y, Q.z, Q.w).GetNormalized();
	}

	colony::loose::V3 LooseVector(const FVector& V)
	{
		return {static_cast<float>(V.X), static_cast<float>(V.Y), static_cast<float>(V.Z)};
	}

	/** A mesh's own points (cm, its space), from the coarsest level that still has its shape; its triangles where they fit. */
	void LooseMeshPoints(const UStaticMesh* Mesh, TArray<FVector>& Points, TArray<uint32>& Triangles)
	{
		const FStaticMeshRenderData* Data = Mesh ? Mesh->GetRenderData() : nullptr;
		if (Data && Data->LODResources.Num() > 0 && !FPlatformProperties::RequiresCookedData())
		{
			int32 Pick = 0;
			while (Pick + 1 < Data->LODResources.Num() && Data->LODResources[Pick].VertexBuffers.PositionVertexBuffer.GetNumVertices() > 8000 &&
				Data->LODResources[Pick + 1].VertexBuffers.PositionVertexBuffer.GetNumVertices() > 400)
			{
				++Pick;
			}
			const FStaticMeshLODResources& Lod = Data->LODResources[Pick];
			const FPositionVertexBuffer& Positions = Lod.VertexBuffers.PositionVertexBuffer;
			const uint32 Count = Positions.GetNumVertices();
			if (Count > 0 && Positions.GetVertexData())
			{
				// Too fine a mesh is thinned out, and then only its outline counts, not its triangles.
				const uint32 Every = FMath::Max<uint32>(1, Count / 20000);
				Points.Reserve(static_cast<int32>(Count / Every) + 1);
				for (uint32 V = 0; V < Count; V += Every)
				{
					Points.Add(FVector(Positions.VertexPosition(V)));
				}
				if (Every == 1)
				{
					Lod.IndexBuffer.GetCopy(Triangles);  // (empty when no copy was kept: the outline weighs it then)
				}
				return;
			}
		}
		if (Mesh)
		{
			// No copy of the vertices kept: the box of its bounds.
			const FBox Box = Mesh->GetBoundingBox();
			for (int32 Corner = 0; Corner < 8; ++Corner)
			{
				Points.Add(FVector((Corner & 1) ? Box.Max.X : Box.Min.X, (Corner & 2) ? Box.Max.Y : Box.Min.Y, (Corner & 4) ? Box.Max.Z : Box.Min.Z));
			}
		}
	}

	std::shared_ptr<const colony::loose::Shape> LooseMakeShape(const TArray<FVector>& PointsCm, const TArray<uint32>& Triangles)
	{
		if (PointsCm.IsEmpty())
		{
			return nullptr;
		}
		std::vector<colony::loose::V3> Metres;
		Metres.reserve(static_cast<size_t>(PointsCm.Num()));
		for (const FVector& P : PointsCm)
		{
			Metres.push_back(LooseVector(P * 0.01));
		}
		return std::make_shared<const colony::loose::Shape>(colony::loose::makeShape(Metres.data(), Metres.size(),
			Triangles.IsEmpty() ? nullptr : Triangles.GetData(), static_cast<size_t>(Triangles.Num())));
	}

	/** Whether the instance at `Index` is still the one put at `Now`; finds it again if the instances changed places. */
	bool LooseLocate(const UInstancedStaticMeshComponent& Component, int32& Index, const FTransform& Now)
	{
		const auto IsIt = [&Component, &Now](int32 At)
		{
			FTransform Have;
			return Component.GetInstanceTransform(At, Have, false) && Have.GetLocation().Equals(Now.GetLocation(), 0.05) &&
				Have.GetRotation().AngularDistance(Now.GetRotation()) < 0.002;
		};
		if (Component.IsValidInstance(Index) && IsIt(Index))
		{
			return true;
		}
		for (int32 At = 0; At < Component.GetInstanceCount(); ++At)
		{
			if (IsIt(At))
			{
				Index = At;
				return true;
			}
		}
		return false;
	}
}

bool ULooseSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId ULooseSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULooseSubsystem, STATGROUP_Tickables);
}

void ULooseSubsystem::Initialize(FSubsystemCollectionBase& InCollection)
{
	Super::Initialize(InCollection);
	if (USimSubsystem* Sim = InCollection.InitializeDependency<USimSubsystem>())
	{
		Bridge = Sim;
		EventHandle = Sim->OnSimEvent.AddUObject(this, &ULooseSubsystem::OnSimEvent);
	}
	InCollection.InitializeDependency<UBuildingSubsystem>();  // it draws the items first, then this moves what it drew
}

void ULooseSubsystem::Deinitialize()
{
	if (USimSubsystem* Sim = Bridge.Get())
	{
		Sim->OnSimEvent.Remove(EventHandle);
	}
	Forget();
	Super::Deinitialize();
}

ULooseSubsystem* ULooseSubsystem::Get(const UWorld* World)
{
	if (!World || GLooseEnable.GetValueOnGameThread() == 0)
	{
		return nullptr;
	}
	ULooseSubsystem* Loose = World->GetSubsystem<ULooseSubsystem>();
	return Loose && Loose->IsCurrent() ? Loose : nullptr;
}

bool ULooseSubsystem::IsCurrent() const
{
	// Not between a load and the next frame: the rule still knows the old map.
	const USimSubsystem* Source = Bridge.Get();
	return Rule && Source && Source->GetSim() && BuiltGeneration == Source->GetSimGeneration() && BuiltMap == &Source->GetSim()->map();
}

void ULooseSubsystem::Forget()
{
	Rule.reset();
	BuiltMap = nullptr;
	Held.Reset();
	Items.Reset();
	Parts.Reset();
	SwingPhases.Reset();
	Bursts.Reset();
	Spawned.Reset();
}

void ULooseSubsystem::Rebuild()
{
	// A new game or a load: another map, everything drawn afresh.
	Forget();
	const USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	if (!Sim)
	{
		return;
	}
	Origin = Source->GetWorldOrigin();
	Rules = colony::loose::readRules(Sim->defs());
	Rule = std::make_unique<colony::loose::LooseWorld>(Rules);
	BuiltMap = &Sim->map();
	BodyKg.Reset();
	FloorChanges = Sim->map().upperFloorChanges();
	// The ground as it is drawn: a pavement stands a kerb over the land.
	const auto Raise = [Source, Sim](float X, float Y) -> float
	{
		return Sim->roads().any() ? static_cast<float>((Source->SimToWorld(X, Y, 0).Z - Source->GetWorldOrigin().Z) * 0.01) - Sim->map().landHeight(X, Y) : 0.0f;
	};
	const auto Thin = [Sim](colony::Entity Building) -> bool
	{
		const colony::Thing* Standing = Sim->things().exists(Building) ? Sim->things().registry().try_get<colony::Thing>(Building) : nullptr;
		return Standing && Sim->defs().get(Standing->def).has("visual.link");
	};
	Rule->setPlace(colony::loose::mapPlace(Sim->map(), Raise, Thin));
}

colony::loose::V3 ULooseSubsystem::ToRule(const FVector& World) const
{
	return LooseVector((World - Origin) * 0.01);
}

FVector ULooseSubsystem::ToWorld(const colony::loose::V3& Metres) const
{
	return Origin + FVector(Metres.x, Metres.y, Metres.z) * 100.0;
}

bool ULooseSubsystem::IsNear(const FVector& Metres, float Reach) const
{
	return FVector::DistSquared(Metres, EyeMetres) < FMath::Square(static_cast<double>(Reach));
}

// ---------------------------------------------------------------------------------------------------------------------
// Taking things up

std::shared_ptr<const colony::loose::Shape> ULooseSubsystem::ShapeOf(UStaticMesh* Mesh)
{
	if (!Mesh)
	{
		return nullptr;
	}
	if (const std::shared_ptr<const colony::loose::Shape>* Known = Shapes.Find(Mesh))
	{
		return *Known;
	}
	TArray<FVector> Points;
	TArray<uint32> Triangles;
	LooseMeshPoints(Mesh, Points, Triangles);
	--Room;
	return Shapes.Add(Mesh, LooseMakeShape(Points, Triangles));
}

std::shared_ptr<const colony::loose::Shape> ULooseSubsystem::MeasureActor(const AActor& Thing, int32& Cost) const
{
	// Everything drawn on it, in its own space.
	const FTransform ToOwn = Thing.GetActorTransform().Inverse();
	TArray<FVector> Points;
	TArray<uint32> Triangles;
	Cost = 1;
	if (const ASeveredPieceActor* Piece = Cast<ASeveredPieceActor>(&Thing))
	{
		TArray<FVector> Skin;
		Piece->GetSkinPoints(Skin, 3);
		for (const FVector& P : Skin)
		{
			Points.Add(ToOwn.TransformPosition(P));
		}
		Cost = LooseSkinCost;
	}
	TInlineComponentArray<UPrimitiveComponent*> Drawn;
	Thing.GetComponents(Drawn);
	for (const UPrimitiveComponent* Part : Drawn)
	{
		if (!Part || !Part->IsVisible())
		{
			continue;
		}
		const FTransform PartToOwn = Part->GetComponentTransform() * ToOwn;
		if (const UProceduralMeshComponent* Chunk = Cast<UProceduralMeshComponent>(Part))
		{
			UProceduralMeshComponent* Read = const_cast<UProceduralMeshComponent*>(Chunk);  // (its reader isn't const)
			for (int32 Section = 0; Section < Read->GetNumSections(); ++Section)
			{
				const FProcMeshSection* Mesh = Read->GetProcMeshSection(Section);
				if (!Mesh)
				{
					continue;
				}
				const uint32 First = static_cast<uint32>(Points.Num());
				for (const FProcMeshVertex& Vertex : Mesh->ProcVertexBuffer)
				{
					Points.Add(PartToOwn.TransformPosition(Vertex.Position));
				}
				for (const uint32 Index : Mesh->ProcIndexBuffer)
				{
					Triangles.Add(First + Index);
				}
			}
		}
		else if (const UStaticMeshComponent* Solid = Cast<UStaticMeshComponent>(Part))
		{
			TArray<FVector> Own;
			TArray<uint32> Sides;
			LooseMeshPoints(Solid->GetStaticMesh(), Own, Sides);
			const uint32 First = static_cast<uint32>(Points.Num());
			for (const FVector& P : Own)
			{
				Points.Add(PartToOwn.TransformPosition(P));
			}
			for (const uint32 Index : Sides)
			{
				Triangles.Add(First + Index);
			}
		}
	}
	// (A body's skin is one open surface with the rest: its outline alone weighs it.)
	return LooseMakeShape(Points, Cost == LooseSkinCost ? TArray<uint32>() : Triangles);
}

uint32 ULooseSubsystem::AddBody(const std::shared_ptr<const colony::loose::Shape>& Shape, colony::loose::Kind Kind, float Kg, const FTransform& World, USceneComponent* Moves)
{
	colony::loose::Lump Body;
	Body.shape = Shape;
	Body.kind = Kind;
	Body.kg = Kg > 0.0f ? Kg : FMath::Max(0.005f, Shape->solid * Rules.stuff[static_cast<size_t>(Kind)].density);
	Body.at = ToRule(World.GetLocation());
	Body.turned = LooseTurn(World.GetRotation());
	const uint32 Id = Rule->add(Body);
	if (Id != 0)
	{
		FHeld& One = Held.Add(Id);
		One.Moves = Moves;
		One.Scale = World.GetScale3D();
	}
	return Id;
}

uint32 ULooseSubsystem::Take(AActor* Thing, colony::loose::Kind Kind, float Kg, const FVector& Velocity, const FRotator& Spin)
{
	if (!Rule || !Thing || !Thing->GetRootComponent() || Room <= 0)
	{
		return 0;
	}
	int32 Cost = 1;
	const std::shared_ptr<const colony::loose::Shape> Shape = MeasureActor(*Thing, Cost);
	Room -= Cost;
	if (!Shape)
	{
		return 0;
	}
	const uint32 Id = AddBody(Shape, Kind, Kg, Thing->GetActorTransform(), Thing->GetRootComponent());
	if (Id != 0)
	{
		// The spin is in its own axes: a hundredth of a second of it, as a turn about one axis.
		const FVector Turn = (Spin * 0.01f).Quaternion().ToRotationVector() * 100.0;
		Rule->fling(Id, LooseVector(Velocity * 0.01), LooseVector(Thing->GetActorQuat().RotateVector(Turn)));
	}
	return Id;
}

bool ULooseSubsystem::TakePart(UStaticMeshComponent* Part, colony::loose::Kind Kind)
{
	UStaticMesh* Mesh = Part ? Part->GetStaticMesh() : nullptr;
	if (!Rule || !Mesh || (Room <= 0 && !Shapes.Contains(Mesh)))
	{
		return false;
	}
	const std::shared_ptr<const colony::loose::Shape> Plain = ShapeOf(Mesh);
	if (!Plain)
	{
		return false;
	}
	const FTransform At = Part->GetComponentTransform();
	const std::shared_ptr<const colony::loose::Shape> Shape =
		At.GetScale3D().Equals(FVector::OneVector, 0.001) ? Plain : std::make_shared<const colony::loose::Shape>(colony::loose::scaled(*Plain, LooseVector(At.GetScale3D())));
	const float Kg = Part->IsSimulatingPhysics() ? Part->GetMass() : 0.0f;
	const FVector Speed = Part->IsSimulatingPhysics() ? Part->GetPhysicsLinearVelocity() : FVector::ZeroVector;
	const FVector Spin = Part->IsSimulatingPhysics() ? Part->GetPhysicsAngularVelocityInRadians() : FVector::ZeroVector;
	const uint32 Id = AddBody(Shape, Kind, Kg, At, Part);
	if (Id == 0)
	{
		return false;
	}
	Part->SetSimulatePhysics(false);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Parts.Add(Part, Id);
	if (!Speed.IsNearlyZero(1.0) || !Spin.IsNearlyZero(0.01))
	{
		Rule->fling(Id, LooseVector(Speed * 0.01), LooseVector(Spin));
	}
	return true;
}

void ULooseSubsystem::Release(uint32 Id)
{
	if (Rule && Id != 0)
	{
		Rule->remove(Id);
	}
	Held.Remove(Id);
}

ULooseSubsystem::FItem* ULooseSubsystem::TouchItem(const colony::ThingView& View)
{
	const USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	UBuildingSubsystem* Buildings = GetWorld()->GetSubsystem<UBuildingSubsystem>();
	if (!Sim || !Buildings || View.category != colony::ThingCategory::Item || View.storeOn != colony::kNoEntity ||
		!IsNear(FVector(View.x, View.y, View.z), Rules.nearMetres))
	{
		return nullptr;
	}
	const uint32 Key = LooseKey(View.id);
	FItem* Have = Items.Find(Key);
	if (Have && Have->Home.Equals(FVector2f(View.x, View.y), 0.01f))
	{
		bool bAll = true;
		for (const FItemPiece& Piece : Have->Pieces)
		{
			bAll &= Rule->has(Piece.Id);
		}
		if (bAll)
		{
			return Have;
		}
	}
	TArray<FTransform> Laid;
	UStaticMesh* Mesh = Buildings->LayItem(View, Laid);
	UInstancedStaticMeshComponent* Drawn = Buildings->GetItemComponent(View);
	if (!Mesh || !Drawn || Laid.IsEmpty() || (Room <= 0 && !Shapes.Contains(Mesh)))
	{
		return nullptr;
	}
	const std::shared_ptr<const colony::loose::Shape> Shape = ShapeOf(Mesh);
	if (!Shape)
	{
		return nullptr;
	}
	FItem Fresh;
	Fresh.Home = FVector2f(View.x, View.y);
	Fresh.Drawn = Drawn;
	for (const FTransform& At : Laid)
	{
		FItemPiece Piece;
		Piece.Now = At;
		if (!LooseLocate(*Drawn, Piece.Index, At))
		{
			return nullptr;  // not drawn like that yet (its chunk is drawn again in a moment)
		}
		Fresh.Pieces.Add(Piece);
	}
	if (Have)
	{
		for (const FItemPiece& Piece : Have->Pieces)
		{
			Release(Piece.Id);
		}
	}
	const float StackKg = static_cast<float>(Sim->jobs().massOf(View.def)) * static_cast<float>(FMath::Max(1, View.stackCount));
	const colony::loose::Kind Kind = colony::loose::kindOf(Sim->defs().get(View.def));
	for (int32 P = 0; P < Fresh.Pieces.Num(); ++P)
	{
		colony::loose::Lump Body;
		Body.shape = Shape;
		Body.kind = Kind;
		Body.kg = FMath::Clamp(StackKg / static_cast<float>(Fresh.Pieces.Num()), 0.02f, 2000.0f);
		Body.at = LooseVector(Fresh.Pieces[P].Now.GetLocation() * 0.01);
		Body.turned = LooseTurn(Fresh.Pieces[P].Now.GetRotation());
		Body.leashed = true;
		Body.homeX = View.x;
		Body.homeY = View.y;
		const uint32 Id = Rule->add(Body);
		Fresh.Pieces[P].Id = Id;
		if (Id != 0)
		{
			FHeld& One = Held.Add(Id);
			One.bIsItem = true;
			One.Item = Key;
			One.Piece = P;
			One.Scale = Fresh.Pieces[P].Now.GetScale3D();
		}
	}
	return &Items.Add(Key, MoveTemp(Fresh));
}

void ULooseSubsystem::TouchItemsIn(const colony::CellPos& Cell)
{
	const USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	if (!Sim || !Sim->map().inBounds(Cell))
	{
		return;
	}
	for (const colony::Entity Thing : Sim->things().itemsAt(Cell))
	{
		if (const colony::ThingView* View = Source->GetCurrentSnapshot().find(Thing))
		{
			TouchItem(*View);
		}
	}
}

void ULooseSubsystem::TouchItemsNear(const FVector& AtMetres, float Metres)
{
	const USimSubsystem* Source = Bridge.Get();
	if (!Source)
	{
		return;
	}
	for (const colony::ThingView& View : Source->GetCurrentSnapshot().things)
	{
		if (View.category == colony::ThingCategory::Item && FMath::Abs(View.x - AtMetres.X) < Metres && FMath::Abs(View.y - AtMetres.Y) < Metres &&
			FMath::Abs(View.z - AtMetres.Z) < Metres + 1.0)
		{
			TouchItem(View);
		}
	}
}

bool ULooseSubsystem::GetItemPose(colony::Entity Thing, int32 Piece, float X, float Y, FTransform& Out) const
{
	const FItem* Item = GLooseEnable.GetValueOnGameThread() != 0 ? Items.Find(LooseKey(Thing)) : nullptr;
	if (!Item || !Item->Pieces.IsValidIndex(Piece) || !Item->Home.Equals(FVector2f(X, Y), 0.01f))
	{
		return false;
	}
	Out = Item->Pieces[Piece].Now;
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// What happens to them

FVector ULooseSubsystem::GetVelocity(uint32 Id) const
{
	if (!Holds(Id))
	{
		return FVector::ZeroVector;
	}
	const colony::loose::V3 Speed = Rule->speed(Id);
	return FVector(Speed.x, Speed.y, Speed.z) * 100.0;
}

FVector ULooseSubsystem::GetVelocity(const UPrimitiveComponent* Part) const
{
	const uint32* Id = Part ? Parts.Find(Part) : nullptr;
	return Id ? GetVelocity(*Id) : Part ? Part->GetPhysicsLinearVelocity() : FVector::ZeroVector;
}

float ULooseSubsystem::TakeStrike(uint32 Id)
{
	return Holds(Id) ? Rule->takeStrike(Id) * 100.0f : 0.0f;
}

FVector ULooseSubsystem::GetFlop(uint32 Id) const
{
	colony::loose::Pose Pose;
	return Holds(Id) && Rule->pose(Id, Pose) ? FVector(Pose.flop.x, Pose.flop.y, Pose.flop.z) : FVector::ZeroVector;
}

void ULooseSubsystem::Knock(uint32 Id, const FVector& Delta, const FVector& At)
{
	if (Holds(Id))
	{
		Rule->knock(Id, LooseVector(Delta * 0.01 * Rule->kg(Id)), ToRule(At));
	}
}

bool ULooseSubsystem::FlingItem(const colony::ThingView& View, const FVector& Velocity, const FVector& Spin)
{
	const FItem* Item = IsCurrent() ? TouchItem(View) : nullptr;
	if (!Item)
	{
		return false;
	}
	for (const FItemPiece& Piece : Item->Pieces)
	{
		Rule->fling(Piece.Id, LooseVector(Velocity * 0.01), LooseVector(Spin));
	}
	return true;
}

bool ULooseSubsystem::Shot(const FVector& From, const FVector& To, float Damage)
{
	const USimSubsystem* Source = Bridge.Get();
	if (!Rule || !Source)
	{
		return false;
	}
	const FVector A = (From - Origin) * 0.01;
	const FVector B = (To - Origin) * 0.01;
	if (!IsNear(FMath::ClosestPointOnSegment(EyeMetres, A, B), Rules.nearMetres))
	{
		return false;
	}
	// The items beside its way are taken up first: only what the line really meets moves.
	for (const colony::ThingView& View : Source->GetCurrentSnapshot().things)
	{
		if (View.category == colony::ThingCategory::Item && FMath::PointDistToSegmentSquared(FVector(View.x, View.y, View.z + 0.2), A, B) < 0.6 * 0.6)
		{
			TouchItem(View);
		}
	}
	return Rule->shot(LooseVector(A), LooseVector(B), FMath::Min(FMath::Max(Damage, 1.0f) * Rules.shotNs, Rules.shotMaxNs)) != 0;
}

int32 ULooseSubsystem::Blast(const FVector& At, float RadiusM)
{
	if (!Rule)
	{
		return 0;
	}
	const FVector Metres = (At - Origin) * 0.01;
	const float Reach = RadiusM * 1.2f + 1.0f;
	if (!IsNear(Metres, Rules.nearMetres + Reach))
	{
		return 0;
	}
	TouchItemsNear(Metres, Reach);
	return Rule->blast(LooseVector(Metres), Reach);
}

int32 ULooseSubsystem::Blow(const FVector& At, float ReachCm, const FVector& Direction, float NewtonSeconds)
{
	if (!Rule)
	{
		return 0;
	}
	const FVector Metres = (At - Origin) * 0.01;
	if (!IsNear(Metres, Rules.nearMetres))
	{
		return 0;
	}
	TouchItemsNear(Metres, ReachCm * 0.01f + 0.4f);
	return Rule->blow(LooseVector(Metres), ReachCm * 0.01f, LooseVector(Direction.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector)), NewtonSeconds);
}

void ULooseSubsystem::OnSimEvent(const colony::Event& Event)
{
	const USimSubsystem* Source = Bridge.Get();
	if (!IsCurrent() || GLooseEnable.GetValueOnGameThread() == 0)
	{
		return;
	}
	const FVector2f Cell(static_cast<float>(Event.cell.x) + 0.5f, static_cast<float>(Event.cell.y) + 0.5f);
	const auto Stir = [this, Source, &Event](const FVector2f& At, float Metres)
	{
		Rule->stir(ToRule(Source->SimToWorld(At.X, At.Y, Event.cell.level)), Metres);
	};
	switch (Event.type)
	{
		case colony::EventType::CellMined:
			Bursts.Add({Cell, Event.cell.level, 1.1f, 1.8f});
			Stir(Cell, 1.5f);
			break;
		case colony::EventType::PlantRemoved:
			if (Event.message == "broken")
			{
				Bursts.Add({Cell, Event.cell.level, 0.7f, 1.8f});  // (a felled tree's logs wait for it to come down: UTreeFallSubsystem)
			}
			break;
		case colony::EventType::BuildingWrecked:
			Bursts.Add({FVector2f(Event.x, Event.y), Event.cell.level, 0.9f, 2.5f});
			Stir(FVector2f(Event.x, Event.y), 3.0f);
			break;
		case colony::EventType::PawnDied:
			if (const colony::ThingView* View = Source->GetCurrentSnapshot().find(Event.thing))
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

void ULooseSubsystem::DropSpawned(const colony::Snapshot& Snapshot)
{
	for (const colony::Entity Thing : Spawned)
	{
		const colony::ThingView* View = Bursts.IsEmpty() ? nullptr : Snapshot.find(Thing);
		if (!View || View->category != colony::ThingCategory::Item)
		{
			continue;
		}
		for (const FLooseBurst& Burst : Bursts)
		{
			const FVector2f From = Burst.At - FVector2f(View->x, View->y);
			if (Burst.Level != View->level || From.Size() > Burst.ReachM)
			{
				continue;
			}
			if (FItem* Item = TouchItem(*View))
			{
				// Let go of from where it came loose, as near that as its place allows, turning a little as it falls.
				uint32 Roll = LooseKey(Thing) * 2654435761u;
				const auto Next = [&Roll]() { Roll = Roll * 1664525u + 1013904223u; return static_cast<float>(Roll >> 8) / 16777215.0f - 0.5f; };
				const FVector2f Side = From.GetSafeNormal() * FMath::Min(From.Size(), Rules.leash * 0.6f);
				for (const FItemPiece& Piece : Item->Pieces)
				{
					Rule->lift(Piece.Id, {Side.X, Side.Y, Burst.HeightM * (1.0f + 0.4f * Next())});
					Rule->fling(Piece.Id, {Next() * 0.8f, Next() * 0.8f, 0.0f}, {Next() * 6.0f, Next() * 6.0f, Next() * 6.0f});
				}
			}
			break;
		}
	}
	Spawned.Reset();
	Bursts.Reset();
}

void ULooseSubsystem::Walkers(const colony::Snapshot& Snapshot, std::vector<colony::loose::Pusher>& Out)
{
	const USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source->GetSim();
	for (const colony::ThingView& View : Snapshot.things)
	{
		if (View.category != colony::ThingCategory::Pawn || View.dead || View.downed || View.riding != 0 || View.mount != colony::kNoEntity ||
			!IsNear(FVector(View.x, View.y, View.z), LooseStepMetres))
		{
			continue;
		}
		const FVector2f Speed(View.vx * colony::kStepsPerRealSecondAt1x, View.vy * colony::kStepsPerRealSecondAt1x);
		FVector Here;
		if (Speed.Size() < 0.3f || !Source->GetBlendedLocation(View.id, Here))
		{
			continue;
		}
		const int32 DefKey = static_cast<int32>(View.def.value);
		const float* Known = BodyKg.Find(DefKey);
		const float Kg = Known ? *Known : BodyKg.Add(DefKey, colony::bodyMassKg(Sim->defs().get(View.def)));
		const float Size = FMath::Clamp(FMath::Pow(Kg / 70.0f, 1.0f / 3.0f), 0.3f, 4.0f);
		const FVector2f Way = Speed.GetSafeNormal();
		// What lies where its next step goes.
		const colony::CellPos Cell{FMath::FloorToInt32(View.x), FMath::FloorToInt32(View.y), View.level};
		const colony::CellPos Ahead{FMath::FloorToInt32(View.x + Way.X * 0.5f), FMath::FloorToInt32(View.y + Way.Y * 0.5f), View.level};
		TouchItemsIn(Cell);
		if (Ahead.x != Cell.x || Ahead.y != Cell.y)
		{
			TouchItemsIn(Ahead);
		}
		colony::loose::Pusher Legs;
		Legs.at = ToRule(Here);
		Legs.speed = {Speed.X, Speed.Y, 0.0f};
		Legs.facing = std::atan2(Way.Y, Way.X);
		Legs.half = Legs.wide = 0.14f * Size;
		Legs.high = 0.5f * Size;
		Legs.kg = FMath::Max(0.5f, Kg * 0.17f);
		Legs.force = Rules.footForce * FMath::Clamp(Kg / 70.0f, 0.05f, 40.0f);
		Out.push_back(Legs);
	}
}

void ULooseSubsystem::Vehicles(const colony::Snapshot& Snapshot, std::vector<colony::loose::Pusher>& Out)
{
	const colony::Sim* Sim = Bridge->GetSim();
	for (const colony::AircraftView& Craft : Snapshot.aircraft)
	{
		const colony::AircraftSpec* Spec = Sim->aircraft().spec(Craft.def);
		if (!Spec || !Spec->ground || Spec->hitSpheres.size() < 4 || !IsNear(FVector(Craft.x, Craft.y, Craft.z), LooseStepMetres + 10.0f) ||
			FMath::Square(Craft.vx) + FMath::Square(Craft.vy) < 0.04f)
		{
			continue;
		}
		// Its body as the balls bullets hit fill it, and a wheel at each corner that reaches the ground.
		float Front = -100.0f, Back = 100.0f, Side = 0.2f, Low = 100.0f, Top = 0.3f;
		for (size_t I = 0; I + 3 < Spec->hitSpheres.size(); I += 4)
		{
			const float R = Spec->hitSpheres[I + 3];
			Front = FMath::Max(Front, Spec->hitSpheres[I] + R);
			Back = FMath::Min(Back, Spec->hitSpheres[I] - R);
			Side = FMath::Max(Side, FMath::Abs(Spec->hitSpheres[I + 1]) + R);
			Low = FMath::Min(Low, Spec->hitSpheres[I + 2] - R);
			Top = FMath::Max(Top, Spec->hitSpheres[I + 2] + R);
		}
		Low = FMath::Clamp(Low, 0.2f, 0.6f);
		const float Kg = FMath::Max(150.0f, colony::bodyMassKg(Sim->defs().get(Craft.def)));
		const float CosYaw = FMath::Cos(Craft.yaw);
		const float SinYaw = FMath::Sin(Craft.yaw);
		const auto Push = [&](float Ahead, float Left, float Up, float Half, float Wide, float High)
		{
			colony::loose::Pusher One;
			One.at = {Craft.x + CosYaw * Ahead - SinYaw * Left, Craft.y + SinYaw * Ahead + CosYaw * Left, Craft.z + Up};
			One.speed = {Craft.vx, Craft.vy, Craft.vz};
			One.facing = Craft.yaw;
			One.half = Half;
			One.wide = Wide;
			One.high = High;
			One.kg = Kg;
			One.force = Kg * 9.8f;  // no more than its tyres grip
			Out.push_back(One);
		};
		Push((Front + Back) * 0.5f, 0.0f, Low, (Front - Back) * 0.5f, Side, FMath::Max(0.2f, Top - Low));
		const float Tyre = FMath::Clamp(Side * 0.16f, 0.08f, 0.2f);
		for (const float End : {0.5f, -0.5f})
		{
			for (const float Hand : {1.0f, -1.0f})
			{
				Push(Spec->wheelBase * End, Hand * (Side - Tyre), 0.0f, 0.28f, Tyre, Low + 0.1f);
			}
		}
		const float Reach = FMath::Max(Front, -Back) + 0.5f;
		for (int32 Y = FMath::FloorToInt32(Craft.y - Reach); Y <= FMath::FloorToInt32(Craft.y + Reach); ++Y)
		{
			for (int32 X = FMath::FloorToInt32(Craft.x - Reach); X <= FMath::FloorToInt32(Craft.x + Reach); ++X)
			{
				TouchItemsIn(colony::CellPos{X, Y, 0});
			}
		}
	}
}

void ULooseSubsystem::Swings(const colony::Snapshot& Snapshot)
{
	// A swing's blow (its wind-up just ended): what lies before the feet flies along it, whoever or whatever it was meant for.
	TMap<uint32, uint8> Phases;
	for (const colony::ThingView& View : Snapshot.things)
	{
		if (View.category != colony::ThingCategory::Pawn || View.dead || View.downed || View.meleePhase == colony::MeleePhase::Ready)
		{
			continue;
		}
		const uint32 Key = LooseKey(View.id);
		Phases.Add(Key, static_cast<uint8>(View.meleePhase));
		const uint8* Was = SwingPhases.Find(Key);
		if (Was && *Was == static_cast<uint8>(colony::MeleePhase::Windup) && View.meleePhase != colony::MeleePhase::Windup)
		{
			const FVector Facing = FVector(View.facingX, View.facingY, 0.0).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
			const FVector Before = Bridge->SimToWorld(View.x, View.y, View.level) + Facing * LooseSwingReachCm + FVector(0.0, 0.0, 25.0);
			Kicked += Blow(Before, LooseSwingReachCm * 0.8f, Facing + FVector(0.0, 0.0, 0.35), Rules.kickNs);
		}
	}
	SwingPhases = MoveTemp(Phases);
}

// ---------------------------------------------------------------------------------------------------------------------
// Each frame

void ULooseSubsystem::Follow(uint32 Id)
{
	FHeld* One = Held.Find(Id);
	colony::loose::Pose Pose;
	if (!One || !Rule->pose(Id, Pose))
	{
		return;
	}
	const FVector Swell(Pose.swell.x, Pose.swell.y, Pose.swell.z);
	const FQuat Turned = LooseTurn(Pose.turned);
	if (One->bIsItem)
	{
		FItem* Item = Items.Find(One->Item);
		UInstancedStaticMeshComponent* Drawn = Item ? Item->Drawn.Get() : nullptr;
		if (!Item || !Item->Pieces.IsValidIndex(One->Piece))
		{
			return;
		}
		FItemPiece& Piece = Item->Pieces[One->Piece];
		const FTransform To(Turned, FVector(Pose.at.x, Pose.at.y, Pose.at.z) * 100.0, One->Scale * (FVector::OneVector + Swell));
		const bool bFound = Drawn && LooseLocate(*Drawn, Piece.Index, Piece.Now);
		// (Drawn again in this moment without it: the new pose is what the next drawing asks for.)
		Piece.Now = To;
		if (bFound)
		{
			Drawn->UpdateInstanceTransform(Piece.Index, To, false, !FIsmDiff::IsOn(), true);
			++ItemsMoved;
		}
		return;
	}
	USceneComponent* Moves = One->Moves.Get();
	if (!Moves)
	{
		return;
	}
	Moves->SetWorldLocationAndRotation(ToWorld(Pose.at), Turned, false, nullptr, ETeleportType::TeleportPhysics);
	// Soft things give and quiver; the scale is only touched while they do.
	const bool bSwell = !Swell.IsNearlyZero(0.001);
	if (bSwell || One->bSwollen)
	{
		Moves->SetWorldScale3D(One->Scale * (FVector::OneVector + (bSwell ? Swell : FVector::ZeroVector)));
		One->bSwollen = bSwell;
	}
}

void ULooseSubsystem::Prune(const colony::Snapshot& Snapshot)
{
	for (auto It = Held.CreateIterator(); It; ++It)
	{
		const bool bGone = !Rule->has(It.Key()) || (!It.Value().bIsItem && !It.Value().Moves.IsValid());
		if (bGone)
		{
			Rule->remove(It.Key());
			It.RemoveCurrent();
		}
	}
	for (auto It = Parts.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid() || !Held.Contains(It.Value()))
		{
			It.RemoveCurrent();
		}
	}
	for (auto It = Items.CreateIterator(); It; ++It)
	{
		// Picked up, carried off, used up: its next place is laid afresh.
		const colony::ThingView* View = Snapshot.find(static_cast<colony::Entity>(It.Key()));
		if (!View || View->storeOn != colony::kNoEntity || !It.Value().Home.Equals(FVector2f(View->x, View->y), 0.01f))
		{
			for (const FItemPiece& Piece : It.Value().Pieces)
			{
				Rule->remove(Piece.Id);
				Held.Remove(Piece.Id);
			}
			It.RemoveCurrent();
		}
	}
	for (auto It = Shapes.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid())
		{
			It.RemoveCurrent();
		}
	}
}

colony::loose::Counts ULooseSubsystem::GetCounts() const
{
	return Rule ? Rule->counts() : colony::loose::Counts();
}

void ULooseSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0);
	if (!Sim || !Camera)
	{
		if (Rule)
		{
			Forget();  // the map it lies on is gone
			BuiltGeneration = -1;
		}
		return;
	}
	if (!IsCurrent() || Source->GetWorldOrigin() != Origin)
	{
		BuiltGeneration = Source->GetSimGeneration();
		Rebuild();
	}
	Room = LooseRoom;
	if (GLooseEnable.GetValueOnGameThread() == 0)
	{
		Bursts.Reset();
		Spawned.Reset();
		return;
	}
	const double Began = FPlatformTime::Seconds();
	EyeMetres = (Camera->GetCameraLocation() - Origin) * 0.01;
	Rule->setEye(LooseVector(EyeMetres));
	const colony::Snapshot& Snapshot = Source->GetCurrentSnapshot();
	DropSpawned(Snapshot);
	PruneIn -= DeltaTime;
	if (PruneIn <= 0.0f)
	{
		PruneIn = 0.5f;
		Prune(Snapshot);
	}
	if (FloorChanges != Sim->map().upperFloorChanges())
	{
		// A floor went: what lay on it falls.
		FloorChanges = Sim->map().upperFloorChanges();
		Rule->recheck();
	}
	const float Seconds = FMath::Min(DeltaTime, 0.1f) * static_cast<float>(FMath::Clamp(Source->GetSpeed(), 0, 4));
	if (Seconds <= 0.0f)
	{
		ExtraPushers.clear();
		return;  // paused: everything waits where it is
	}
	std::vector<colony::loose::Pusher> Pushers;
	Pushers.swap(ExtraPushers);
	Walkers(Snapshot, Pushers);
	const size_t OnFoot = Pushers.size();
	Vehicles(Snapshot, Pushers);
	// Flags, awnings and clothes feel them go by too.
	if (UClothSubsystem* const Cloth = GetWorld()->GetSubsystem<UClothSubsystem>())
	{
		for (size_t N = OnFoot; N < Pushers.size(); ++N)
		{
			const colony::loose::Pusher& Big = Pushers[N];
			Cloth->Passing(ToWorld(Big.at), FVector(Big.speed.x, Big.speed.y, Big.speed.z) * 100.0, Big.facing, Big.half * 100.0f, Big.wide * 100.0f, Big.high * 100.0f);
		}
	}
	Swings(Snapshot);
	Rule->step(Seconds, Pushers);
	Rule->moved([this](colony::loose::Id Id) { Follow(Id); });
	Milliseconds = static_cast<float>((FPlatformTime::Seconds() - Began) * 1000.0);
	WorstMilliseconds = FMath::Max(WorstMilliseconds, Milliseconds);
	if (GLooseStats.GetValueOnGameThread() != 0 && PruneIn + DeltaTime >= 0.5f)
	{
		const colony::loose::Counts Now = Rule->counts();
		UE_LOG(LogTemp, Display, TEXT("Loose: %d things, %d in full, %d plain, %d in the air by arcs, %d contacts, %.2f ms (worst %.2f)"), Now.things, Now.full, Now.plain,
			Now.arcs, Now.contacts, Milliseconds, WorstMilliseconds);
	}
}
