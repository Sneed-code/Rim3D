#include "BirdSubsystem.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformProperties.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "StaticMeshResources.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Map.h"
#include "ColonySim/PitchedRoofs.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Weather.h"

#include "FrameCost.h"
#include "SimSubsystem.h"
#include "TerrainDraw.h"
#include "TerrainSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogBirds, Log, All);

namespace
{
	TAutoConsoleVariable<int32> GBirdsMax(TEXT("Birds.Max"), 8, TEXT("Most background birds about at once; 0: none."), ECVF_Default);

	constexpr float BirdsBlockM = 8.0f;
	constexpr float BirdsBlockSeconds = 20.0f;   // a block's trees are looked up again after this
	constexpr float BirdsSmallestTreeM = 3.0f;   // they don't sit on saplings
	constexpr float BirdsTreeSinkM = 0.06f;      // the feet between the topmost leaves, not on their tips
	constexpr float BirdsFarthestCm = 25000.0f;  // a crow is a dot there
	constexpr float BirdsHiddenScale = 0.0001f;

	/** The model's highest point: the middle of the top of its box when it keeps no copy of its points. */
	FVector BirdsCrownOf(const UStaticMesh& Mesh)
	{
		const FBox Box = Mesh.GetBoundingBox();
		FVector Best(Box.GetCenter().X, Box.GetCenter().Y, Box.Max.Z);
		const FStaticMeshRenderData* Data = Mesh.GetRenderData();
		if (Data && Data->LODResources.Num() > 0 && !FPlatformProperties::RequiresCookedData())
		{
			const FPositionVertexBuffer& Positions = Data->LODResources[0].VertexBuffers.PositionVertexBuffer;
			const uint32 Count = Positions.GetNumVertices();
			if (Count > 0 && Positions.GetVertexData())
			{
				Best = FVector(Positions.VertexPosition(0));
				for (uint32 V = 1; V < Count; ++V)
				{
					const FVector3f Point = Positions.VertexPosition(V);
					if (Point.Z > Best.Z)
					{
						Best = FVector(Point);
					}
				}
			}
		}
		return Best;
	}
}

/** The map as the birds see it: tree tops, wall tops and roofs. */
struct FBirdMapView final : public colony::BirdWorld
{
	FBirdMapView(UBirdSubsystem& InOwner, const colony::Sim& InSim, const UTerrainSubsystem& InTerrain, const FVector& InOrigin)
		: Owner(InOwner), Sim(InSim), Terrain(InTerrain), Origin(InOrigin), bRoofs(InTerrain.AreRoofsShown())
	{
	}

	/** Where a bird sits on the cell's tree, in the sim's metres. */
	bool TreeTop(const colony::CellPos& Cell, colony::BirdSpot& Out) const
	{
		const colony::Plants& Plants = Sim.plants();
		FTerrainPlantLook Look;
		if (!Plants.isTree(Cell) || !Terrain.GetPlantLook(Cell, Plants.defAt(Cell), Plants.growthPpm(Cell), Look) || !Look.Mesh)
		{
			return false;
		}
		const FVector* Crown = Owner.Crowns.Find(Look.Mesh);
		if (!Crown)
		{
			Crown = &Owner.Crowns.Add(Look.Mesh, BirdsCrownOf(*Look.Mesh));
		}
		const FVector Top = (Look.Transform.TransformPosition(*Crown) - Origin) / 100.0;
		Out = colony::BirdSpot{static_cast<float>(Top.X), static_cast<float>(Top.Y), static_cast<float>(Top.Z) - BirdsTreeSinkM};
		return Out.z > Sim.map().heightAt(Cell.x + 0.5f, Cell.y + 0.5f) + BirdsSmallestTreeM;
	}

	/** Where a bird sits on what is built there: a pitched roof, or the top wall. Nothing while roofs are cut away. */
	bool BuildingTop(float X, float Y, colony::BirdSpot& Out) const
	{
		const colony::Map& Map = Sim.map();
		if (!bRoofs)
		{
			return false;
		}
		int Level = 0;
		float Z = 0.0f;
		if (Sim.pitchedRoofs().coverAt(X, Y, 1, Level, Z))
		{
			Out = colony::BirdSpot{X, Y, Z};
			return true;
		}
		for (int32 L = Map.levels() - 1; L >= 0; --L)
		{
			const colony::CellPos Cell{FMath::FloorToInt32(X), FMath::FloorToInt32(Y), L};
			if (Map.inBounds(Cell) && Map.buildingAt(Cell) != colony::kNoEntity && Map.obstacleDm(Cell) >= 30)
			{
				Out = colony::BirdSpot{X, Y, Map.heightAt(X, Y, L) + TerrainDraw::RoofHeightM + static_cast<float>(TerrainDraw::RoofSitCm / 100.0)};
				return true;
			}
		}
		return false;
	}

	float BlockTop(int32 BlockX, int32 BlockY) const
	{
		const int32 Key = BlockY * 4096 + BlockX;
		if (const FVector2f* Known = Owner.Canopy.Find(Key); Known && Owner.Clock - Known->Y < BirdsBlockSeconds)
		{
			return Known->X;
		}
		const colony::Map& Map = Sim.map();
		const int32 Size = static_cast<int32>(BirdsBlockM);
		float Top = -1000.0f;
		for (int32 Y = BlockY * Size; Y < (BlockY + 1) * Size; ++Y)
		{
			for (int32 X = BlockX * Size; X < (BlockX + 1) * Size; ++X)
			{
				const colony::CellPos Cell{X, Y, 0};
				colony::BirdSpot Spot;
				if (Map.inBounds(Cell) && TreeTop(Cell, Spot))
				{
					Top = FMath::Max(Top, Spot.z);
				}
			}
		}
		Owner.Canopy.Add(Key, FVector2f(Top, static_cast<float>(Owner.Clock)));
		return Top;
	}

	virtual float top(float X, float Y) const override
	{
		const colony::Map& Map = Sim.map();
		const colony::CellPos Cell{FMath::FloorToInt32(X), FMath::FloorToInt32(Y), 0};
		float Top = Map.heightAt(X, Y) + static_cast<float>(TerrainDraw::MountainTopCm(Map, Cell) / 100.0);
		if (!Map.inBounds(Cell))
		{
			return Top + 12.0f;  // the land past the edge has trees the sim doesn't know
		}
		colony::BirdSpot Spot;
		if (BuildingTop(X, Y, Spot))
		{
			Top = FMath::Max(Top, Spot.z);
		}
		return FMath::Max(Top, BlockTop(FMath::FloorToInt32(X / BirdsBlockM), FMath::FloorToInt32(Y / BirdsBlockM)));
	}

	virtual bool findPerch(colony::Rng& Rng, float X, float Y, float Nearest, float Farthest, colony::BirdSpot& Out) const override
	{
		const colony::Map& Map = Sim.map();
		for (int32 Try = 0; Try < 10; ++Try)
		{
			const float Angle = Rng.range(0.0f, UE_TWO_PI);
			const float Far = Rng.range(Nearest, Farthest);
			const int32 MiddleX = FMath::FloorToInt32(X + FMath::Cos(Angle) * Far);
			const int32 MiddleY = FMath::FloorToInt32(Y + FMath::Sin(Angle) * Far);
			for (int32 I = 0; I < 9; ++I)
			{
				const colony::CellPos Cell{MiddleX + I % 3 - 1, MiddleY + I / 3 - 1, 0};
				if (Map.inBounds(Cell) && (TreeTop(Cell, Out) || BuildingTop(Cell.x + 0.5f, Cell.y + 0.5f, Out)))
				{
					return true;
				}
			}
		}
		return false;
	}

	virtual bool holds(const colony::BirdSpot& Spot) const override
	{
		colony::BirdSpot Now;
		if (BuildingTop(Spot.x, Spot.y, Now) && FMath::Abs(Now.z - Spot.z) < 0.3f)
		{
			return true;
		}
		// A tree's top may lean out over the cells beside its trunk.
		for (int32 Y = -3; Y <= 3; ++Y)
		{
			for (int32 X = -3; X <= 3; ++X)
			{
				const colony::CellPos Cell{FMath::FloorToInt32(Spot.x) + X, FMath::FloorToInt32(Spot.y) + Y, 0};
				if (Sim.map().inBounds(Cell) && TreeTop(Cell, Now) && FMath::Abs(Now.x - Spot.x) + FMath::Abs(Now.y - Spot.y) + FMath::Abs(Now.z - Spot.z) < 0.3f)
				{
					return true;
				}
			}
		}
		return false;
	}

	UBirdSubsystem& Owner;
	const colony::Sim& Sim;
	const UTerrainSubsystem& Terrain;
	FVector Origin;
	bool bRoofs = false;
};

bool UBirdSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UBirdSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UBirdSubsystem, STATGROUP_Tickables);
}

void UBirdSubsystem::Initialize(FSubsystemCollectionBase& InCollection)
{
	Super::Initialize(InCollection);
	if (USimSubsystem* Sim = InCollection.InitializeDependency<USimSubsystem>())
	{
		Bridge = Sim;
		EventHandle = Sim->OnSimEvent.AddUObject(this, &UBirdSubsystem::OnSimEvent);
	}
	InCollection.InitializeDependency<UTerrainSubsystem>();
}

void UBirdSubsystem::Deinitialize()
{
	if (USimSubsystem* Sim = Bridge.Get())
	{
		Sim->OnSimEvent.Remove(EventHandle);
	}
	Teardown();
	Super::Deinitialize();
}

int32 UBirdSubsystem::GetBirds() const
{
	int32 Count = 0;
	for (const FKind& Kind : Kinds)
	{
		Count += Kind.Flock ? static_cast<int32>(Kind.Flock->birds().size()) : 0;
	}
	return Count;
}

int32 UBirdSubsystem::GetSitting() const
{
	int32 Count = 0;
	for (const FKind& Kind : Kinds)
	{
		if (Kind.Flock)
		{
			for (const colony::Bird& Bird : Kind.Flock->birds())
			{
				Count += Bird.mode == colony::BirdMode::Sit ? 1 : 0;
			}
		}
	}
	return Count;
}

void UBirdSubsystem::ReadKinds()
{
	bKindsRead = true;
	const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../assets/bird_art.json"));
	FString Text;
	TSharedPtr<FJsonObject> Root;
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid() ||
		!Root->TryGetArrayField(TEXT("birds"), List))
	{
		UE_LOG(LogBirds, Warning, TEXT("%s could not be read: no birds"), *File);
		return;
	}
	for (const TSharedPtr<FJsonValue>& Value : *List)
	{
		const TSharedPtr<FJsonObject> Json = Value->AsObject();
		if (!Json.IsValid())
		{
			continue;
		}
		FKind Kind;
		Json->TryGetStringField(TEXT("name"), Kind.Name);
		Json->TryGetNumberField(TEXT("cruise"), Kind.Numbers.cruise);
		Json->TryGetNumberField(TEXT("beatSeconds"), Kind.Numbers.beatSeconds);
		Json->TryGetNumberField(TEXT("flyPoses"), Kind.Numbers.flyPoses);
		Json->TryGetNumberField(TEXT("glidePose"), Kind.Numbers.glidePose);
		Json->TryGetNumberField(TEXT("share"), Kind.Share);
		const TArray<TSharedPtr<FJsonValue>>* Sits = nullptr;
		Kind.Numbers.sitPoses = Json->TryGetArrayField(TEXT("sitFrames"), Sits) ? Sits->Num() : 1;
		Kinds.Add(MoveTemp(Kind));
	}
}

bool UBirdSubsystem::EnsureScene()
{
	if (Holder)
	{
		return true;
	}
	if (bNoArt || !GetWorld())
	{
		return false;
	}
	if (!bKindsRead)
	{
		ReadKinds();
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Holder)
	{
		return false;
	}
	USceneComponent* HolderRoot = NewObject<USceneComponent>(Holder, TEXT("BirdsRoot"));
	Holder->SetRootComponent(HolderRoot);
	HolderRoot->RegisterComponent();
#if WITH_EDITOR
	Holder->SetActorLabel(TEXT("Birds"));
#endif
	for (int32 K = Kinds.Num() - 1; K >= 0; --K)
	{
		FKind& Kind = Kinds[K];
		TArray<UStaticMesh*> Meshes;
		const int32 Poses = Kind.Numbers.flyPoses + Kind.Numbers.sitPoses;
		for (int32 Pose = 0; Pose < Poses; ++Pose)
		{
			const FString Id = Pose < Kind.Numbers.flyPoses ? FString::Printf(TEXT("SM_Bird_%s_Fly%02d"), *Kind.Name, Pose)
															: FString::Printf(TEXT("SM_Bird_%s_Sit%d"), *Kind.Name, Pose - Kind.Numbers.flyPoses);
			UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Rim3D/Generated/Birds/%s/%s.%s"), *Kind.Name, *Id, *Id));
			if (Mesh)
			{
				Meshes.Add(Mesh);
			}
		}
		if (Meshes.Num() != Poses || Poses == 0)
		{
			UE_LOG(LogBirds, Warning, TEXT("%s: %d of %d poses found (tools/animals/bird_prep.py, commandlet BirdArt): not drawn"), *Kind.Name, Meshes.Num(), Poses);
			Kinds.RemoveAt(K);
			continue;
		}
		Kind.FirstDraw = Draws.Num();
		Kind.Drawn.Reset();
		Kind.Flock = MakeUnique<colony::BirdFlock>(Kind.Numbers, 0x42495244ull + static_cast<uint64>(K));
		for (UStaticMesh* Mesh : Meshes)
		{
			UInstancedStaticMeshComponent* PoseMesh = NewObject<UInstancedStaticMeshComponent>(Holder);
			PoseMesh->SetStaticMesh(Mesh);
			PoseMesh->SetMobility(EComponentMobility::Movable);
			PoseMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			PoseMesh->SetCanEverAffectNavigation(false);
			PoseMesh->SetCastShadow(false);
			PoseMesh->bAffectDistanceFieldLighting = false;
			PoseMesh->SetVisibleInRayTracing(false);
			PoseMesh->SetCullDistances(0, static_cast<int32>(BirdsFarthestCm));
			PoseMesh->SetupAttachment(HolderRoot);
			PoseMesh->RegisterComponent();
			Draws.Add(PoseMesh);
		}
	}
	if (Kinds.IsEmpty())
	{
		bNoArt = true;
		Teardown();
		return false;
	}
	return true;
}

void UBirdSubsystem::Teardown()
{
	for (FKind& Kind : Kinds)
	{
		Kind.Flock.Reset();
		Kind.Drawn.Reset();
	}
	Draws.Reset();
	Canopy.Reset();
	if (Holder)
	{
		Holder->Destroy();
		Holder = nullptr;
	}
}

void UBirdSubsystem::OnSimEvent(const colony::Event& Event)
{
	const USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	if (!Sim || !Holder)
	{
		return;
	}
	// The same noises, and as far, as those the animals look up at (AnimalRules).
	const colony::AnimalRules& Rules = Sim->animals().rules();
	FVector2f At(Event.x, Event.y);
	float Range = 0.0f;
	if (Event.type == colony::EventType::ShotFired)
	{
		const float Own = Event.def.valid() ? static_cast<float>(Sim->defs().get(Event.def).number("noiseRadius", 0.0)) : 0.0f;
		Range = Own > 0.0f ? FMath::Min(Own, Rules.hearShot) : Rules.hearShot;
	}
	else if (Event.type == colony::EventType::Explosion)
	{
		Range = 2.0f * Rules.hearShot;
	}
	else if (Event.type == colony::EventType::PlantRemoved && (Event.message == "felled" || Event.message == "broken"))
	{
		At = FVector2f(Event.cell.x + 0.5f, Event.cell.y + 0.5f);
		Range = Rules.scareRadius;
	}
	if (Range > 0.0f)
	{
		for (FKind& Kind : Kinds)
		{
			if (Kind.Flock)
			{
				Kind.Flock->scare(At.X, At.Y, Range);
			}
		}
	}
}

void UBirdSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("bird");
	USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	const UTerrainSubsystem* Terrain = GetWorld() ? GetWorld()->GetSubsystem<UTerrainSubsystem>() : nullptr;
	const int32 Most = GBirdsMax.GetValueOnGameThread();
	// No birds on a map without a plant: a ship, a cave, space.
	if (!Sim || !Terrain || !Terrain->IsBuilt() || Most <= 0 || Sim->plants().count() == 0)
	{
		if (Holder)
		{
			Teardown();
		}
		return;
	}
	if (BuiltGeneration != Source->GetSimGeneration())
	{
		// A new game or a load: another map.
		BuiltGeneration = Source->GetSimGeneration();
		Teardown();
	}
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (Source->GetSpeed() <= 0 || !PC || !EnsureScene())
	{
		return;
	}
	FVector Eye = FVector::ZeroVector;
	FRotator EyeWay = FRotator::ZeroRotator;
	PC->GetPlayerViewPoint(Eye, EyeWay);
	const FVector EyeM = (Eye - Source->GetWorldOrigin()) / 100.0;
	const int32 Hour = Sim->time().hourOfDay();
	const bool bRest = Hour < 6 || Hour >= 19 || Sim->weather().windLevel() == colony::WindLevel::Storm;
	Clock += DeltaTime;
	const FBirdMapView View(*this, *Sim, *Terrain, Source->GetWorldOrigin());
	float Shares = 0.0f;
	for (const FKind& Kind : Kinds)
	{
		Shares += Kind.Share;
	}
	for (FKind& Kind : Kinds)
	{
		const int32 Count = FMath::RoundToInt32(static_cast<float>(Most) * Kind.Share / FMath::Max(Shares, 0.01f));
		Kind.Flock->step(DeltaTime, static_cast<float>(EyeM.X), static_cast<float>(EyeM.Y), Count, bRest, View);
		Draw(Kind);
	}
}

void UBirdSubsystem::Draw(FKind& Kind)
{
	const std::vector<colony::Bird>& Birds = Kind.Flock->birds();
	const FVector Origin = Bridge->GetWorldOrigin();
	const FTransform Hidden(FQuat::Identity, Origin, FVector(BirdsHiddenScale));
	const int32 Poses = Kind.Numbers.flyPoses + Kind.Numbers.sitPoses;
	const int32 Count = static_cast<int32>(Birds.size());
	// One place per bird in every pose; the ones it isn't in are shrunk to nothing.
	while (Kind.Drawn.Num() < Count)
	{
		for (int32 Pose = 0; Pose < Poses; ++Pose)
		{
			UInstancedStaticMeshComponent* Mesh = Draws[Kind.FirstDraw + Pose];
			if (Mesh->GetInstanceCount() <= Kind.Drawn.Num())
			{
				Mesh->AddInstance(Hidden, true);
			}
		}
		Kind.Drawn.Add(INDEX_NONE);
	}
	for (int32 I = 0; I < Kind.Drawn.Num(); ++I)
	{
		int32 Now = INDEX_NONE;
		bool bStill = false;
		if (I < Count)
		{
			const colony::Bird& Bird = Birds[static_cast<size_t>(I)];
			const bool bSits = Bird.mode == colony::BirdMode::Sit;
			Now = Kind.FirstDraw + (bSits ? Kind.Numbers.flyPoses : 0) + Bird.pose;
			bStill = bSits && Now == Kind.Drawn[I] && FMath::Abs(Bird.pitch) + FMath::Abs(Bird.bank) < 0.002f;
		}
		const int32 Before = Kind.Drawn[I];
		if (Before != INDEX_NONE && Before != Now)
		{
			Draws[Before]->UpdateInstanceTransform(I, Hidden, true, true, true);
		}
		if (Now != INDEX_NONE && !bStill)
		{
			const colony::Bird& Bird = Birds[static_cast<size_t>(I)];
			// The models look along +Y (glTF's front), a heading of 0 is +X.
			const FQuat Way = FRotator(FMath::RadiansToDegrees(Bird.pitch), FMath::RadiansToDegrees(Bird.heading), FMath::RadiansToDegrees(Bird.bank)).Quaternion() *
				FRotator(0.0, -90.0, 0.0).Quaternion();
			const FVector At = Origin + FVector(Bird.at.x, Bird.at.y, Bird.at.z) * 100.0;
			Draws[Now]->UpdateInstanceTransform(I, FTransform(Way, At), true, true, Before != Now);
		}
		Kind.Drawn[I] = Now;
	}
}
