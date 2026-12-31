#include "WreckSubsystem.h"

#include "JoinedPictures.h"
#include "Components/SceneComponent.h"
#include "Dom/JsonObject.h"
#include "GeometryCollection/GeometryCollection.h"
#include "GeometryCollection/GeometryCollectionComponent.h"
#include "GeometryCollection/GeometryCollectionObject.h"
#include "Engine/Texture.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "PhysicsEngine/BodySetup.h"

#include "ColonySim/Defs.h"
#include "PhysicsClock.h"

#include "ColonySim/Events.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

#include "BlastFxSubsystem.h"
#include "BuildingSubsystem.h"
#include "FinishShared.h"
#include "LooseSubsystem.h"
#include "SimSubsystem.h"
#include "TerrainDraw.h"
#include "VisualMesh.h"
#include "WetnessShared.h"

namespace
{
	TAutoConsoleVariable<int32> GWreckEnabled(
		TEXT("Wreck.Enabled"), 1, TEXT("1: a building the sim wrecks falls apart into pieces and dust; 0: it just goes."), ECVF_Default);
	TAutoConsoleVariable<int32> GWreckMaxPieces(
		TEXT("Wreck.MaxPieces"), 1500, TEXT("Most pieces of wrecked buildings lying about at once; the oldest wreck is cleared first."), ECVF_Default);

	TAutoConsoleVariable<int32> GWreckBreakable(
		TEXT("Wreck.Breakable"), 1, TEXT("1: buildings with a pre-broken model (art step breakables) break as it, by material; 0: always the old cubes."), ECVF_Default);

	const TCHAR* const WreckBreakFolder = TEXT("/Game/Rim3D/Generated/Breakable");
	// Seconds after a wreck a blast or a hit still counts as what broke it.
	constexpr double WreckBlastMemorySeconds = 3.0;
	// Most dust, spark and arc effects one wreck's breaks throw (the rest break quietly), and in one frame.
	constexpr int32 WreckFxPerWreck = 16;
	constexpr int32 WreckFxPerFrame = 5;

	FLinearColor WreckBrkHexColour(const FString& Hex)
	{
		const FColor Srgb = FColor::FromHex(Hex);
		return FLinearColor::FromSRGBColor(Srgb);
	}

	FString WreckBrkMeshName(const std::string& Path)
	{
		// /Game/X/SM_Bed.SM_Bed -> SM_Bed
		FString Name = UTF8_TO_TCHAR(Path.c_str());
		int32 Slash = INDEX_NONE;
		if (Name.FindLastChar(TEXT('/'), Slash))
		{
			Name.RightChopInline(Slash + 1);
		}
		int32 Dot = INDEX_NONE;
		if (Name.FindChar(TEXT('.'), Dot))
		{
			Name.LeftInline(Dot);
		}
		return Name;
	}

	const TCHAR* const WreckSurfaceFolder = TEXT("/Game/Rim3D/Generated/Surfaces");
	// Seconds the pieces tumble under physics before they are frozen where they lie as rubble.
	constexpr float WreckSettleSeconds = 6.0f;
	// The invisible floor the pieces fall on (the ground is drawn from the sim and has no collision of its own), cm thick.
	constexpr float WreckFloorThicknessCm = 20.0f;

	// As UBuildingSubsystem turns a building's model.
	float WreckYawOf(colony::Rot4 Rot)
	{
		switch (Rot)
		{
			case colony::Rot4::East: return 90.0f;
			case colony::Rot4::South: return 180.0f;
			case colony::Rot4::West: return 270.0f;
			default: return 0.0f;
		}
	}
}

bool UWreckSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UWreckSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWreckSubsystem, STATGROUP_Tickables);
}

void UWreckSubsystem::Initialize(FSubsystemCollectionBase& InCollection)
{
	Super::Initialize(InCollection);
	if (USimSubsystem* Sim = InCollection.InitializeDependency<USimSubsystem>())
	{
		Bridge = Sim;
		EventHandle = Sim->OnSimEvent.AddUObject(this, &UWreckSubsystem::OnSimEvent);
	}
	InCollection.InitializeDependency<UBlastFxSubsystem>();
}

void UWreckSubsystem::Deinitialize()
{
	if (USimSubsystem* Sim = Bridge.Get())
	{
		Sim->OnSimEvent.Remove(EventHandle);
	}
	Teardown();
	Super::Deinitialize();
}

void UWreckSubsystem::EnsureScene()
{
	if (Holder || !GetWorld())
	{
		return;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("WreckRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
#if WITH_EDITOR
	Holder->SetActorLabel(TEXT("Wrecks"));
#endif
	SolidMaterial = WetnessShared::LoadSolidMaterial();
}

void UWreckSubsystem::Teardown()
{
	for (FWreck& Ruin : Wrecks)
	{
		ClearWreck(Ruin);
	}
	Wrecks.Reset();
	if (Holder)
	{
		JoinedPictures::Leave(Holder, BuiltGeneration);  // stays to be seen from a joined tile
		Holder = nullptr;
	}
}

void UWreckSubsystem::ClearWreck(FWreck& Ruin)
{
	for (const TWeakObjectPtr<UStaticMeshComponent>& Piece : Ruin.Pieces)
	{
		if (Piece.IsValid())
		{
			Piece->DestroyComponent();
			++PiecesCleared;
		}
	}
	Ruin.Pieces.Reset();
	if (Ruin.Broken.IsValid())
	{
		PiecesCleared += Ruin.Asset ? Ruin.Asset->Leaves : 1;
		Ruin.Broken->DestroyComponent();
	}
	Ruin.Broken = nullptr;
	if (Ruin.Floor.IsValid())
	{
		Ruin.Floor->DestroyComponent();
	}
}

int32 UWreckSubsystem::GetPiecesAlive() const
{
	int32 Count = 0;
	for (const FWreck& Ruin : Wrecks)
	{
		for (const TWeakObjectPtr<UStaticMeshComponent>& Piece : Ruin.Pieces)
		{
			Count += Piece.IsValid() ? 1 : 0;
		}
		Count += Ruin.Broken.IsValid() && Ruin.Asset ? Ruin.Asset->Leaves : 0;
	}
	return Count;
}

UStaticMesh* UWreckSubsystem::PieceMesh(colony::DefId Stuff)
{
	const int32 Key = Stuff.valid() ? static_cast<int32>(Stuff.value) : -1;
	if (const TObjectPtr<UStaticMesh>* Found = MeshByStuff.Find(Key))
	{
		return *Found;
	}
	const USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	// The stuff's own surface (the SurfaceMaterials commandlet's MI_Surface_<surface>, as the building was drawn with), so
	// a granite wall breaks into granite and a wooden one into wood; its plain colour where there is none; steel grey
	// for a building made of no stuff (a stove, a turret).
	UMaterialInterface* Surface = nullptr;
	FLinearColor Colour(0.32f, 0.33f, 0.34f);
	if (Sim && Stuff.valid())
	{
		const colony::Def& Def = Sim->defs().get(Stuff);
		Colour = VisualMesh::ReadColor(Def, "visual.color", Colour);
		const std::string Name = Def.text("visual.surface");
		if (!Name.empty())
		{
			const FString Asset = FString::Printf(TEXT("MI_Surface_%s"), UTF8_TO_TCHAR(Name.c_str()));
			Surface = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("%s/%s.%s"), WreckSurfaceFolder, *Asset, *Asset), nullptr, LOAD_NoWarn | LOAD_Quiet);
		}
	}
	VisualMesh::FPart Part;
	Part.Shape = VisualMesh::EShape::Box;
	Part.Size = FVector3f(10.0f, 10.0f, 10.0f);
	Part.Color = Surface ? FLinearColor(0.85f, 0.85f, 0.85f) : FLinearColor::White;
	Part.bStuff = true;
	TArray<VisualMesh::FPart> Parts;
	Parts.Add(Part);
	UStaticMesh* Mesh = VisualMesh::MakeMesh(this, SolidMaterial, Parts, VisualMesh::EPartSet::All, &Colour, false, Surface);
	if (Mesh)
	{
		// A mesh made at run time has no collision: give each piece a box to be a rigid body with (a 10 cm cube on z = 0).
		if (!Mesh->GetBodySetup())
		{
			Mesh->CreateBodySetup();
		}
		if (UBodySetup* Setup = Mesh->GetBodySetup())
		{
			Setup->RemoveSimpleCollision();
			FKBoxElem Cube(10.0f, 10.0f, 10.0f);
			Cube.Center = FVector(0.0, 0.0, 5.0);
			Setup->AggGeom.BoxElems.Add(Cube);
			Setup->CollisionTraceFlag = CTF_UseSimpleAsComplex;
			Setup->InvalidatePhysicsData();
			Setup->CreatePhysicsMeshes();
		}
		KeepMeshes.Add(Mesh);
	}
	MeshByStuff.Add(Key, Mesh);
	return Mesh;
}

void UWreckSubsystem::Wreck(colony::DefId Def, colony::DefId Stuff, float MapX, float MapY, float GroundM, int32 SizeX, int32 SizeY, int32 Level,
	colony::Entity Thing, colony::CellPos Footprint, float Yaw)
{
	USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	if (!Sim || GWreckEnabled.GetValueOnGameThread() == 0)
	{
		return;
	}
	EnsureScene();
	if (!Holder || !SolidMaterial)
	{
		return;
	}
	UStaticMesh* Mesh = PieceMesh(Stuff);
	if (!Mesh)
	{
		return;
	}
	const colony::Map& Map = Sim->map();
	if (Thing == colony::kNoEntity)
	{
		Footprint = colony::CellPos{FMath::FloorToInt32(MapX - 0.5f * static_cast<float>(FMath::Max(1, SizeX)) + 0.01f),
			FMath::FloorToInt32(MapY - 0.5f * static_cast<float>(FMath::Max(1, SizeY)) + 0.01f), Level};
	}
	SizeX = FMath::Max(1, SizeX);
	SizeY = FMath::Max(1, SizeY);
	// How tall it stood: a wall (fills its cell) up to the roof, other things by how much of the cell they fill.
	float Fill = 0.5f;
	if (Def.valid())
	{
		Fill = static_cast<float>(Sim->defs().get(Def).number("fillPercent", 0.5));
	}
	const float HeightCm = Fill >= 0.99f ? TerrainDraw::RoofHeightM * 100.0f : FMath::Clamp(Fill * 150.0f, 50.0f, 150.0f);

	const FVector Origin = Source->GetWorldOrigin();
	// Upstairs, on its level's floor (3 m a level).
	const FVector Centre = Origin + FVector(MapX * 100.0, MapY * 100.0, (Level == colony::Map::kSkyLevel ? Sim->map().heightAt(MapX, MapY, Level) : GroundM + static_cast<float>(FMath::Max(0, Level)) * colony::Map::kLevelHeightM) * 100.0);

	FWreck Ruin;
	Ruin.Level = Level;
	const int32 MinX = FMath::FloorToInt32(MapX - 0.5f * static_cast<float>(SizeX) + 0.01f);
	const int32 MinY = FMath::FloorToInt32(MapY - 0.5f * static_cast<float>(SizeY) + 0.01f);
	for (int32 DY = 0; DY < SizeY; ++DY)
	{
		for (int32 DX = 0; DX < SizeX; ++DX)
		{
			const colony::CellPos Cell{MinX + DX, MinY + DY, 0};
			if (Map.inBounds(Cell))
			{
				Ruin.Cells.Add(Map.index(Cell));
			}
		}
	}

	// The floor the pieces land on, a little wider than the footprint so pieces thrown out stay up.
	UStaticMeshComponent* Floor = NewObject<UStaticMeshComponent>(Holder);
	Floor->SetStaticMesh(Mesh);
	Floor->SetMobility(EComponentMobility::Movable);
	Floor->SetCollisionProfileName(TEXT("BlockAll"));
	Floor->SetCollisionObjectType(ECC_WorldStatic);
	Floor->SetCanEverAffectNavigation(false);
	Floor->SetCastShadow(false);
	Floor->SetVisibility(false);
	Floor->SetHiddenInGame(true);
	const float FloorSpanCm = (static_cast<float>(FMath::Max(SizeX, SizeY)) + 4.0f) * 100.0f;
	Floor->SetWorldScale3D(FVector(FloorSpanCm / 10.0f, FloorSpanCm / 10.0f, WreckFloorThicknessCm / 10.0f));
	Floor->RegisterComponent();
	Floor->SetWorldLocation(Centre - FVector(0.0, 0.0, WreckFloorThicknessCm));
	Ruin.Floor = Floor;
	// The floor holds up the falling pieces only, never pawns, bullets or the camera.
	Floor->SetCollisionResponseToAllChannels(ECR_Ignore);
	Floor->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
	Floor->SetCollisionResponseToChannel(ECC_Destructible, ECR_Block);

	// A kit piece with its own authored chunks (the Astra kits: workshop, star port) breaks into those.
	if (Def.valid() && WreckChunks(Sim->defs().get(Def), Centre, Yaw, Ruin))
	{
		if (UBlastFxSubsystem* ChunkFx = GetWorld()->GetSubsystem<UBlastFxSubsystem>(); ChunkFx && ChunkFx->IsReady())
		{
			for (int32 I = 0; I < FMath::Clamp(3 + SizeX * SizeY * 3, 4, 24); ++I)
			{
				ChunkFx->AddDebrisTrail(Centre + FVector(Random.FRandRange(-60.0f, 60.0f) * SizeX, Random.FRandRange(-60.0f, 60.0f) * SizeY, Random.FRandRange(20.0f, HeightCm * 0.8f)),
					Random.FRandRange(70.0f, 140.0f));
			}
		}
		Wrecks.Add(MoveTemp(Ruin));
		++WrecksMade;
		++ChunkWrecksMade;
		return;
	}
	UBlastFxSubsystem* Fx = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	const bool bDust = Fx && Fx->IsReady();
	const int32 Cells = SizeX * SizeY;
	if (WreckBreakable(Ruin, Def, Stuff, Thing, Footprint, Centre, SizeX, SizeY))
	{
		// Dust bursts out as it comes apart (each break adds its own, in the part's colour).
		if (bDust)
		{
			const int32 Puffs = FMath::Clamp(2 + Cells * 2, 3, 16);
			for (int32 I = 0; I < Puffs; ++I)
			{
				const FVector At = Centre + FVector(Random.FRandRange(-50.0f, 50.0f) * static_cast<float>(SizeX), Random.FRandRange(-50.0f, 50.0f) * static_cast<float>(SizeY),
					Random.FRandRange(20.0f, FMath::Max(40.0f, HeightCm * 0.7f)));
				Fx->AddDebrisTrail(At, Random.FRandRange(60.0f, 120.0f) * FMath::Clamp(HeightCm / 200.0f, 0.6f, 1.3f));
			}
		}
		Wrecks.Add(MoveTemp(Ruin));
		++WrecksMade;
		++BreakWrecksMade;
		const int32 BreakBudget = FMath::Max(100, GWreckMaxPieces.GetValueOnGameThread());
		while (Wrecks.Num() > 1 && GetPiecesAlive() > BreakBudget)
		{
			ClearWreck(Wrecks[0]);
			Wrecks.RemoveAt(0);
		}
		return;
	}

	// Pieces where the building stood, through its whole height, falling mostly straight down and a little outward.
	const float PerCell = FMath::Lerp(6.0f, 18.0f, FMath::Clamp(HeightCm / 300.0f, 0.0f, 1.0f));
	const int32 Want = FMath::Clamp(FMath::RoundToInt(PerCell * static_cast<float>(Cells)), 4, 120);
	for (int32 I = 0; I < Want; ++I)
	{
		UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(Holder);
		Piece->SetStaticMesh(Mesh);
		Piece->SetMobility(EComponentMobility::Movable);
		Piece->SetCollisionProfileName(TEXT("PhysicsActor"));
		// Pieces land on the floor and on each other, not on pawns.
		Piece->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		Piece->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Ignore);
		Piece->SetCanEverAffectNavigation(false);
		Piece->SetCastShadow(true);
		Piece->bReceivesDecals = true;
		// Broken blocks and slabs: mostly hand-sized, some as big as a brick course, a few big chunks.
		const float Size = FMath::Lerp(0.8f, 3.6f, FMath::Pow(Random.FRand(), 2.2f));
		Piece->SetWorldScale3D(FVector(Size * Random.FRandRange(0.6f, 1.6f), Size * Random.FRandRange(0.5f, 1.2f), Size * Random.FRandRange(0.3f, 0.9f)));
		const FVector Start = Centre + FVector(Random.FRandRange(-50.0f, 50.0f) * static_cast<float>(SizeX), Random.FRandRange(-50.0f, 50.0f) * static_cast<float>(SizeY),
			Random.FRandRange(10.0f, FMath::Max(20.0f, HeightCm - 20.0f)));
		Piece->SetWorldLocationAndRotation(Start, FRotator(Random.FRand() * 360.0f, Random.FRand() * 360.0f, Random.FRand() * 360.0f));
		Piece->RegisterComponent();
		Piece->SetSimulatePhysics(true);
		Piece->SetEnableGravity(true);
		Piece->SetLinearDamping(0.3f);
		Piece->SetAngularDamping(0.6f);
		Piece->SetMassOverrideInKg(NAME_None, 2.0f * Size * Size * Size, true);
		FVector Out = (Start - Centre).GetSafeNormal2D();
		if (Out.IsNearlyZero())
		{
			Out = Random.VRand().GetSafeNormal2D();
		}
		Piece->SetPhysicsLinearVelocity(Out * Random.FRandRange(30.0f, 180.0f) + FVector(0.0, 0.0, Random.FRandRange(-40.0f, 60.0f)));
		Piece->SetPhysicsAngularVelocityInDegrees(Random.VRand() * Random.FRandRange(30.0f, 240.0f));
		if (ULooseSubsystem* Loose = ULooseSubsystem::Get(GetWorld()))
		{
			// From here on it is one more loose thing: it lands, and can be shot, kicked and driven through for good.
			Loose->TakePart(Piece, Stuff.valid() ? colony::loose::kindOf(Sim->defs().get(Stuff)) : colony::loose::Kind::Stone);
		}
		Ruin.Pieces.Add(Piece);
	}
	// Dust bursts out of the falling building and rolls over the rubble (the blast art's smoke sprites).
	if (bDust)
	{
		const int32 Puffs = FMath::Clamp(3 + Cells * 3, 4, 24);
		for (int32 I = 0; I < Puffs; ++I)
		{
			const FVector At = Centre + FVector(Random.FRandRange(-60.0f, 60.0f) * static_cast<float>(SizeX), Random.FRandRange(-60.0f, 60.0f) * static_cast<float>(SizeY),
				Random.FRandRange(20.0f, HeightCm * 0.8f));
			Fx->AddDebrisTrail(At, Random.FRandRange(70.0f, 140.0f) * FMath::Clamp(HeightCm / 200.0f, 0.6f, 1.4f));
		}
	}
	Wrecks.Add(MoveTemp(Ruin));
	++WrecksMade;

	// Keep within the budget: the oldest wrecks go first.
	const int32 Budget = FMath::Max(100, GWreckMaxPieces.GetValueOnGameThread());
	while (Wrecks.Num() > 1 && GetPiecesAlive() > Budget)
	{
		ClearWreck(Wrecks[0]);
		Wrecks.RemoveAt(0);
	}
}

const TArray<UStaticMesh*>& UWreckSubsystem::ChunksOf(const colony::Def& Def)
{
	if (const TArray<UStaticMesh*>* Found = ChunkMeshes.Find(Def.id().value))
	{
		return *Found;
	}
	TArray<UStaticMesh*>& Meshes = ChunkMeshes.Add(Def.id().value);
	const size_t Count = Def.count("visual.chunkMeshes");
	for (size_t I = 0; I < Count; ++I)
	{
		const std::string Path = Def.textAt("visual.chunkMeshes", I);
		UStaticMesh* Mesh = Path.empty() ? nullptr : LoadObject<UStaticMesh>(nullptr, UTF8_TO_TCHAR(Path.c_str()), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (Mesh)
		{
			KeepMeshes.Add(Mesh);
		}
		Meshes.Add(Mesh);
	}
	return Meshes;
}

bool UWreckSubsystem::WreckChunks(const colony::Def& Def, const FVector& Centre, float Yaw, FWreck& Ruin)
{
	const TArray<UStaticMesh*>& Meshes = ChunksOf(Def);
	if (Meshes.IsEmpty())
	{
		return false;
	}
	const FQuat Turn(FVector::UpVector, FMath::DegreesToRadians(Yaw));
	int32 Made = 0;
	for (int32 I = 0; I < Meshes.Num(); ++I)
	{
		if (!Meshes[I])
		{
			continue;
		}
		// Each piece where it was in the whole model (its origin is its own middle), then let go with a small push out.
		const FVector Local(Def.numberAt("visual.chunkAt", static_cast<size_t>(I) * 3, 0.0) * 100.0, Def.numberAt("visual.chunkAt", static_cast<size_t>(I) * 3 + 1, 0.0) * 100.0,
			Def.numberAt("visual.chunkAt", static_cast<size_t>(I) * 3 + 2, 0.0) * 100.0);
		const FVector Start = Centre + Turn.RotateVector(Local);
		UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(Holder);
		Piece->SetStaticMesh(Meshes[I]);
		FinishShared::Lay(*Piece, Def);
		Piece->SetMobility(EComponentMobility::Movable);
		Piece->SetCollisionProfileName(TEXT("PhysicsActor"));
		Piece->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		Piece->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Ignore);
		Piece->SetCanEverAffectNavigation(false);
		Piece->SetCastShadow(true);
		Piece->bReceivesDecals = true;
		Piece->SetWorldLocationAndRotation(Start, Turn);
		Piece->RegisterComponent();
		Piece->SetSimulatePhysics(true);
		Piece->SetEnableGravity(true);
		Piece->SetLinearDamping(0.2f);
		Piece->SetAngularDamping(0.4f);
		const float Mass = static_cast<float>(Def.numberAt("visual.chunkMass", static_cast<size_t>(I), 20.0));
		Piece->SetMassOverrideInKg(NAME_None, FMath::Clamp(Mass, 0.5f, 2000.0f), true);
		FVector Out = (Start - Centre).GetSafeNormal2D();
		if (Out.IsNearlyZero())
		{
			Out = Random.VRand().GetSafeNormal2D();
		}
		Piece->SetPhysicsLinearVelocity(Out * Random.FRandRange(20.0f, 120.0f) + FVector(0.0, 0.0, Random.FRandRange(-30.0f, 40.0f)));
		Piece->SetPhysicsAngularVelocityInDegrees(Random.VRand() * Random.FRandRange(10.0f, 90.0f));
		if (ULooseSubsystem* Loose = ULooseSubsystem::Get(GetWorld()))
		{
			Loose->TakePart(Piece, colony::loose::kindOf(Def));
		}
		Ruin.Pieces.Add(Piece);
		++Made;
	}
	return Made > 0;
}

void UWreckSubsystem::OnSimEvent(const colony::Event& Event)
{
	const USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	if (!Sim || !GetWorld())
	{
		return;
	}
	const FVector At = Source->GetWorldOrigin() + FVector(Event.x * 100.0, Event.y * 100.0, Event.z * 100.0);
	if (Event.type == colony::EventType::Explosion)
	{
		NoteBlast(At, Event.amount);
		return;
	}
	if ((Event.type == colony::EventType::ProjectileHit || Event.type == colony::EventType::MeleeHit) && Event.target != colony::kNoEntity)
	{
		// Where the last bullet or blow struck each building: a building shot or battered down breaks from there.
		LastHitOn.Add(static_cast<uint32>(entt::to_integral(Event.target)), TPair<FVector, double>(At, GetWorld()->GetTimeSeconds()));
		if (LastHitOn.Num() > 512)
		{
			LastHitOn.Reset();
		}
		return;
	}
	if (Event.type != colony::EventType::BuildingWrecked)
	{
		return;
	}
	const colony::DefId Stuff = Event.message.empty() ? colony::DefId{} : Sim->defs().idOf("Things", Event.message);
	// Which way it faced: the building is gone from the newest snapshot, not from the one before.
	float Yaw = 0.0f;
	const colony::ThingView* Was = Source->GetPreviousSnapshot().find(Event.thing);
	if (!Was)
	{
		Was = Source->GetCurrentSnapshot().find(Event.thing);
	}
	if (Was)
	{
		Yaw = WreckYawOf(Was->rotation);
	}
	Wreck(Event.def, Stuff, Event.x, Event.y, Event.z, Event.count, Event.part, Event.cell.level, Event.thing, Event.cell, Yaw);
}

void UWreckSubsystem::NoteBlast(const FVector& CentreCm, float RadiusM)
{
	LastBlastCm = CentreCm;
	LastBlastRadiusM = FMath::Max(0.5f, RadiusM);
	LastBlastAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
}

void UWreckSubsystem::ClearCleanedRubble()
{
	const USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	if (!Sim)
	{
		return;
	}
	const colony::Snapshot& Snapshot = Source->GetCurrentSnapshot();
	if (Snapshot.filthChanges == SeenFilthChanges)
	{
		return;
	}
	SeenFilthChanges = Snapshot.filthChanges;
	const colony::DefId Rubble = Sim->defs().idOf("Filth", "Rubble");
	TSet<int32> RubbleCells;
	for (const colony::FilthView& Filth : Snapshot.filth)
	{
		if (Filth.def == Rubble && Sim->map().inBounds(Filth.cell))
		{
			RubbleCells.Add(Sim->map().index(Filth.cell));
		}
	}
	// A settled wreck whose rubble is all cleaned away goes with it. (Upper floors keep no filth: their pieces stay.)
	for (int32 Index = Wrecks.Num() - 1; Index >= 0; --Index)
	{
		FWreck& Ruin = Wrecks[Index];
		if (!Ruin.bSettled || Ruin.Level != 0 || Ruin.Cells.IsEmpty())
		{
			continue;
		}
		bool bAny = false;
		for (const int32 Cell : Ruin.Cells)
		{
			bAny = bAny || RubbleCells.Contains(Cell);
		}
		if (!bAny)
		{
			ClearWreck(Ruin);
			Wrecks.RemoveAt(Index);
		}
	}
}

void UWreckSubsystem::Tick(float DeltaTime)
{
	USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim())
	{
		return;
	}
	if (BuiltGeneration != Source->GetSimGeneration())
	{
		// A new game or a load: the old wrecks belong to another map.
		BuiltGeneration = Source->GetSimGeneration();
		Teardown();
		SeenFilthChanges = ~0ULL;
	}
	// Physics runs in real time; once the pieces have had time to fall they are frozen where they lie, and the floor goes.
	for (FWreck& Ruin : Wrecks)
	{
		Ruin.Age += RimPhysics::FrameSeconds(DeltaTime);  // the time its pieces have had to fall
		Ruin.FxThisFrame = 0;
		if (Ruin.Broken.IsValid())
		{
			// A pre-broken model keeps its pieces under physics (Chaos puts them to sleep where they lie) and its floor.
			StepBreaking(Ruin);
			if (!Ruin.bSettled && Ruin.Age >= WreckSettleSeconds)
			{
				Ruin.bSettled = true;
				PiecesSettled += Ruin.Asset ? Ruin.Asset->Leaves : 1;
			}
			continue;
		}
		if (Ruin.bSettled || Ruin.Age < WreckSettleSeconds)
		{
			continue;
		}
		Ruin.bSettled = true;
		for (const TWeakObjectPtr<UStaticMeshComponent>& Piece : Ruin.Pieces)
		{
			if (Piece.IsValid())
			{
				Piece->SetSimulatePhysics(false);
				Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				++PiecesSettled;
			}
		}
		if (Ruin.Floor.IsValid())
		{
			Ruin.Floor->DestroyComponent();
		}
	}
	ClearCleanedRubble();
}

// ---------------------------------------------------------------------------------------------------------------------
// Realistic breaking (docs/design/breakage.md)

void UWreckSubsystem::LoadRules()
{
	if (bRulesLoaded)
	{
		return;
	}
	bRulesLoaded = true;
	const USimSubsystem* Source = Bridge.Get();
	const FString Repo = Source && !Source->GetDataRoot().IsEmpty() ? Source->GetDataRoot() / TEXT("..") : FPaths::ProjectDir() / TEXT("..");
	const FString File = FPaths::ConvertRelativePathToFull(Repo / TEXT("assets/breakage.json"));
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("Wreck: %s not read; buildings break into plain pieces"), *File);
		return;
	}
	static const TCHAR* const DustNames[] = {TEXT("Soil"), TEXT("Sand"), TEXT("Mud"), TEXT("Stone"), TEXT("Wood"), TEXT("Metal"), TEXT("Water"), TEXT("Snow")};
	const TSharedPtr<FJsonObject>* ClassObject = nullptr;
	if (Root->TryGetObjectField(TEXT("classes"), ClassObject))
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*ClassObject)->Values)
		{
			const TSharedPtr<FJsonObject> Each = Pair.Value->AsObject();
			if (!Each.IsValid())
			{
				continue;
			}
			FBreakClass Class;
			Class.Name = Pair.Key;
			Class.Strength = static_cast<float>(Each->GetNumberField(TEXT("strength")));
			Class.Fx = Each->GetStringField(TEXT("fx"));
			const FString Dust = Each->GetStringField(TEXT("dust"));
			for (int32 I = 0; I < static_cast<int32>(UE_ARRAY_COUNT(DustNames)); ++I)
			{
				Class.Dust = Dust == DustNames[I] ? static_cast<uint8>(I) : Class.Dust;
			}
			ClassIndex.Add(Class.Name, Classes.Num());
			Classes.Add(MoveTemp(Class));
		}
	}
	const auto ReadMap = [&Root](const TCHAR* Field, TMap<FString, FString>& Out)
	{
		const TSharedPtr<FJsonObject>* Object = nullptr;
		if (Root->TryGetObjectField(Field, Object))
		{
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*Object)->Values)
			{
				Out.Add(Pair.Key, Pair.Value->AsString());
			}
		}
	};
	ReadMap(TEXT("stuffInside"), StuffInside);
	ReadMap(TEXT("stuffCategories"), StuffCategoryClass);
	// The frame classes: a building made of a stuff breaks as that stuff where the model has them, and their cracks
	// show the stuff's inside (a wooden table splinters, a granite one shells).
	static const TCHAR* const FrameNames[] = {TEXT("wood"), TEXT("stone"), TEXT("brick"), TEXT("concrete"), TEXT("metal")};
	if (ClassObject)
	{
		for (const TCHAR* Name : FrameNames)
		{
			const TSharedPtr<FJsonObject>* Spec = nullptr;
			if ((*ClassObject)->TryGetObjectField(Name, Spec))
			{
				FrameClasses.Add(ClassIndex.FindRef(Name));
				static const TCHAR* const TableNames[] = {TEXT("inside"), TEXT("cross")};
				for (const TCHAR* Table : TableNames)
				{
					const TSharedPtr<FJsonObject>* Insides = nullptr;
					if ((*Spec)->TryGetObjectField(Table, Insides))
					{
						for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*Insides)->Values)
						{
							FrameInsides.Add(Pair.Value->AsString());
						}
					}
				}
			}
		}
	}
	ReadMap(TEXT("categoryInside"), CategoryInside);
	const auto ReadSize = [](const TSharedPtr<FJsonValue>& Value)
	{
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		FVector Size(100.0, 100.0, 100.0);
		if (Value.IsValid() && Value->TryGetArray(List) && List->Num() >= 3)
		{
			Size = FVector((*List)[0]->AsNumber(), (*List)[1]->AsNumber(), (*List)[2]->AsNumber()) * 100.0;
		}
		return Size;
	};
	const TSharedPtr<FJsonObject>* Kits = nullptr;
	if (Root->TryGetObjectField(TEXT("kits"), Kits))
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*Kits)->Values)
		{
			const TSharedPtr<FJsonObject> Each = Pair.Value->AsObject();
			if (Each.IsValid())
			{
				KitByCategory.Add(Each->GetStringField(TEXT("category")), Pair.Key);
				KitSize.Add(Pair.Key, ReadSize(Each->TryGetField(TEXT("size"))));
			}
		}
	}
	const TSharedPtr<FJsonObject>* KitDefs = nullptr;
	if (Root->TryGetObjectField(TEXT("kitDefs"), KitDefs))
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*KitDefs)->Values)
		{
			const TSharedPtr<FJsonObject> Each = Pair.Value->AsObject();
			if (Each.IsValid())
			{
				KitDefSize.Add(Pair.Key, ReadSize(Each->TryGetField(TEXT("size"))));
				KitDefCategory.Add(Pair.Key, Each->GetStringField(TEXT("category")));
			}
		}
	}
	if (Classes.IsEmpty())
	{
		Classes.AddDefaulted();
	}
}

UGeometryCollection* UWreckSubsystem::FindBreakable(colony::DefId Def, colony::DefId Stuff, FVector& OutKitScale)
{
	OutKitScale = FVector::ZeroVector;
	LoadRules();
	const USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	if (!Sim || !Def.valid() || ClassIndex.IsEmpty())
	{
		return nullptr;
	}
	const colony::Def& Building = Sim->defs().get(Def);
	FString Name;
	const FString DefName = UTF8_TO_TCHAR(Building.defName().c_str());
	if (const FVector* Size = KitDefSize.Find(DefName))
	{
		// Drawn from its stuff (a wall): the kit of its stuff's category, stretched to it.
		FString Category;
		if (Stuff.valid())
		{
			const colony::Def& StuffDef = Sim->defs().get(Stuff);
			Category = StuffDef.count("stuffProps.categories") > 0 ? UTF8_TO_TCHAR(StuffDef.textAt("stuffProps.categories", 0).c_str()) : FString();
		}
		if (Category.IsEmpty() || !KitByCategory.Contains(Category))
		{
			Category = KitDefCategory.FindRef(DefName);
		}
		Name = KitByCategory.FindRef(Category);
		const FVector* Made = KitSize.Find(Name);
		if (Name.IsEmpty() || !Made)
		{
			return nullptr;
		}
		OutKitScale = FVector(Size->X / FMath::Max(1.0, Made->X), Size->Y / FMath::Max(1.0, Made->Y), Size->Z / FMath::Max(1.0, Made->Z));
	}
	else
	{
		std::string Path;
		if (Stuff.valid())
		{
			Path = Building.text(("visual.stuffMesh." + Sim->defs().get(Stuff).defName()).c_str());
		}
		if (Path.empty())
		{
			Path = Building.text("visual.mesh");
		}
		if (Path.empty())
		{
			return nullptr;
		}
		Name = WreckBrkMeshName(Path);
	}
	if (MissingBreakables.Contains(Name))
	{
		return nullptr;
	}
	const FString Asset = FString::Printf(TEXT("%s/%s/GC_%s.GC_%s"), WreckBreakFolder, *Name, *Name, *Name);
	UGeometryCollection* Found = LoadObject<UGeometryCollection>(nullptr, *Asset, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Found)
	{
		MissingBreakables.Add(Name);
		return nullptr;
	}
	KeepAssets.AddUnique(Found);
	return Found;
}

const UWreckSubsystem::FBreakAsset* UWreckSubsystem::AssetInfo(UGeometryCollection* Asset)
{
	if (const TUniquePtr<FBreakAsset>* Known = Assets.Find(Asset))
	{
		return Known->Get();
	}
	TUniquePtr<FBreakAsset> Info = MakeUnique<FBreakAsset>();
	const TSharedPtr<FGeometryCollection, ESPMode::ThreadSafe> Collection = Asset->GetGeometryCollection();
	if (Collection.IsValid())
	{
		const int32 Count = Collection->NumElements(FGeometryCollection::TransformGroup);
		Info->Bones.SetNum(Count);
		TArray<FBox> Boxes;
		Boxes.Init(FBox(ForceInit), Count);
		TArray<int32> ClassCount;
		ClassCount.Init(0, Classes.Num());
		for (int32 T = 0; T < Count; ++T)
		{
			FBreakBone& Bone = Info->Bones[T];
			// P03_C01|wood|8c5c33 (a piece), P03|wood|8c5c33 (a part's cluster), Root.
			TArray<FString> Fields;
			Collection->BoneName[T].ParseIntoArray(Fields, TEXT("|"), false);
			if (Fields.Num() >= 3)
			{
				Bone.Class = ClassIndex.FindRef(Fields[1]);
				Bone.Colour = WreckBrkHexColour(Fields[2]);
				Bone.bPart = !Fields[0].Contains(TEXT("_"));
			}
			Bone.bLeaf = Collection->Children[T].Num() == 0;
			if (Collection->Parent[T] == INDEX_NONE)
			{
				Info->Root = T;
				Bone.bPart = false;
			}
			if (Bone.bLeaf)
			{
				++Info->Leaves;
				if (ClassCount.IsValidIndex(Bone.Class))
				{
					++ClassCount[Bone.Class];
				}
			}
		}
		const int32 Geometries = Collection->NumElements(FGeometryCollection::GeometryGroup);
		for (int32 G = 0; G < Geometries; ++G)
		{
			// The pieces were made in the model's own space and every bone sits at identity, so their boxes are model space.
			const int32 T = Collection->TransformIndex[G];
			if (Boxes.IsValidIndex(T))
			{
				Boxes[T] += Collection->BoundingBox[G];
				for (int32 Up = Collection->Parent[T]; Up != INDEX_NONE && Boxes.IsValidIndex(Up); Up = Collection->Parent[Up])
				{
					Boxes[Up] += Collection->BoundingBox[G];
				}
			}
		}
		for (int32 T = 0; T < Count; ++T)
		{
			Info->Bones[T].CentreCm = Boxes[T].IsValid ? Boxes[T].GetCenter() : FVector::ZeroVector;
		}
		int32 Best = 0;
		for (int32 C = 0; C < ClassCount.Num(); ++C)
		{
			Best = ClassCount[C] > ClassCount[Best] ? C : Best;
		}
		Info->MainClass = Best;
	}
	const FBreakAsset* Result = Info.Get();
	Assets.Add(Asset, MoveTemp(Info));
	return Result;
}

UMaterialInterface* UWreckSubsystem::KitOuter(colony::DefId Stuff)
{
	const int32 Key = Stuff.valid() ? static_cast<int32>(Stuff.value) : -1;
	if (const TObjectPtr<UMaterialInterface>* Found = KitOuterByStuff.Find(Key))
	{
		return *Found;
	}
	const USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("%s/Materials/MI_BreakOuterDefault.MI_BreakOuterDefault"), WreckBreakFolder), nullptr, LOAD_NoWarn | LOAD_Quiet);
	UMaterialInstanceDynamic* Made = Base ? UMaterialInstanceDynamic::Create(Base, this) : nullptr;
	if (Made && Sim && Stuff.valid())
	{
		// The stuff's own surface (its photo textures and numbers, as the wall was drawn with), else its plain colour.
		const colony::Def& Def = Sim->defs().get(Stuff);
		const std::string Surface = Def.text("visual.surface");
		UMaterialInterface* From = nullptr;
		if (!Surface.empty())
		{
			const FString Asset = FString::Printf(TEXT("MI_Surface_%s"), UTF8_TO_TCHAR(Surface.c_str()));
			From = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("%s/%s.%s"), WreckSurfaceFolder, *Asset, *Asset), nullptr, LOAD_NoWarn | LOAD_Quiet);
		}
		if (From)
		{
			static const TCHAR* const TextureNames[] = {TEXT("ColorMap"), TEXT("NormalMap"), TEXT("RoughMap")};
			for (const TCHAR* Name : TextureNames)
			{
				UTexture* Texture = nullptr;
				if (From->GetTextureParameterValue(FHashedMaterialParameterInfo(Name), Texture) && Texture)
				{
					Made->SetTextureParameterValue(Name, Texture);
				}
			}
			static const TCHAR* const ScalarNames[] = {TEXT("Tile"), TEXT("Saturation"), TEXT("RoughScale"), TEXT("Metallic")};
			for (const TCHAR* Name : ScalarNames)
			{
				float Value = 0.0f;
				if (From->GetScalarParameterValue(FHashedMaterialParameterInfo(Name), Value))
				{
					Made->SetScalarParameterValue(Name, Value);
				}
			}
			FLinearColor Tint;
			if (From->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Tint")), Tint))
			{
				Made->SetVectorParameterValue(TEXT("Tint"), Tint);
			}
		}
		else
		{
			Made->SetVectorParameterValue(TEXT("Tint"), VisualMesh::ReadColor(Def, "visual.color", FLinearColor(0.5f, 0.5f, 0.5f)));
		}
	}
	UMaterialInterface* Result = Made ? static_cast<UMaterialInterface*>(Made) : Base;
	KitOuterByStuff.Add(Key, Result);
	return Result;
}

UMaterialInterface* UWreckSubsystem::InsideFor(colony::DefId Stuff, const FString& FallbackCategory)
{
	const int32 Key = Stuff.valid() ? static_cast<int32>(Stuff.value) : -1;
	if (const TObjectPtr<UMaterialInterface>* Found = Stuff.valid() ? InsideByStuff.Find(Key) : nullptr)
	{
		return *Found;
	}
	const USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	FString Id;
	if (Sim && Stuff.valid())
	{
		// A granite wall shows raw granite where it cracks; a stuff with no inside of its own its category's.
		const colony::Def& Def = Sim->defs().get(Stuff);
		Id = StuffInside.FindRef(UTF8_TO_TCHAR(Def.text("visual.surface").c_str()));
		if (Id.IsEmpty() && Def.count("stuffProps.categories") > 0)
		{
			Id = CategoryInside.FindRef(UTF8_TO_TCHAR(Def.textAt("stuffProps.categories", 0).c_str()));
		}
	}
	if (Id.IsEmpty())
	{
		// Made of no stuff (a cooler's steel housing): its kit's category's inside.
		Id = CategoryInside.FindRef(FallbackCategory);
	}
	UMaterialInterface* Result = nullptr;
	if (!Id.IsEmpty())
	{
		Result = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("%s/Materials/MI_Inside_%s.MI_Inside_%s"), WreckBreakFolder, *Id, *Id), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	if (Stuff.valid())
	{
		InsideByStuff.Add(Key, Result);
	}
	return Result;
}

bool UWreckSubsystem::WreckBreakable(FWreck& Ruin, colony::DefId Def, colony::DefId Stuff, colony::Entity Thing, colony::CellPos Origin, const FVector& CentreCm, int32 SizeX, int32 SizeY)
{
	USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	UWorld* World = GetWorld();
	if (!Sim || !World || !Holder || GWreckBreakable.GetValueOnGameThread() == 0)
	{
		return false;
	}
	FVector KitScale;
	UGeometryCollection* Asset = FindBreakable(Def, Stuff, KitScale);
	const FBreakAsset* Info = Asset ? AssetInfo(Asset) : nullptr;
	if (!Info || Info->Root == INDEX_NONE || Info->Leaves < 1)
	{
		return false;
	}
	FTransform Place;
	if (!KitScale.IsZero())
	{
		// A wall runs the way its neighbours do (the kit is made along x).
		const colony::Map& Map = Sim->map();
		const colony::Snapshot& Now = Source->GetCurrentSnapshot();
		const auto SameAt = [&](int32 DX, int32 DY)
		{
			const colony::CellPos Next{Origin.x + DX, Origin.y + DY, Origin.level};
			if (!Map.inBounds(Next))
			{
				return false;
			}
			const colony::ThingView* View = Now.find(Map.buildingAt(Next));
			return View && View->def == Def;
		};
		const bool bAlongX = SameAt(1, 0) || SameAt(-1, 0);
		const bool bAlongY = SameAt(0, 1) || SameAt(0, -1);
		Place = FTransform(FRotator(0.0, bAlongY && !bAlongX ? 90.0 : 0.0, 0.0), CentreCm, KitScale);
	}
	else
	{
		// Exactly where and how the building was drawn: its footprint and facing, the model's own offset and scale.
		UBuildingSubsystem* Buildings = World->GetSubsystem<UBuildingSubsystem>();
		colony::Rot4 Rot = colony::Rot4::North;
		if (const colony::ThingView* Was = Source->GetPreviousSnapshot().find(Thing))
		{
			Rot = Was->rotation;
		}
		else if (const colony::ThingView* Is = Source->GetCurrentSnapshot().find(Thing))
		{
			Rot = Is->rotation;
		}
		FTransform Placed;
		if (!Buildings || !Buildings->GetPlacedTransform(Def, Origin, Rot, Placed))
		{
			return false;
		}
		Placed.SetScale3D(Placed.GetScale3D() * Buildings->GetArtScale(Def));
		Place = Buildings->GetArtOffset(Def) * Placed;
	}

	UGeometryCollectionComponent* Broken = NewObject<UGeometryCollectionComponent>(Holder);
	Broken->SetRestCollection(Asset);
	Broken->SetMobility(EComponentMobility::Movable);
	Broken->SetCollisionProfileName(TEXT("PhysicsActor"));
	Broken->SetCollisionObjectType(ECC_Destructible);
	// The pieces land on the floor, the ground's buildings and each other, not on pawns or the camera.
	Broken->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	Broken->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Ignore);
	Broken->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Broken->SetCanEverAffectNavigation(false);
	Broken->SetCastShadow(true);
	Broken->bReceivesDecals = true;
	Broken->BodyInstance.bSimulatePhysics = true;
	Broken->SetNotifyBreaks(true);
	Broken->OnChaosBreakEvent.AddDynamic(this, &UWreckSubsystem::OnPieceBreak);
	if (!KitScale.IsZero())
	{
		// A kit: slot 0 its faces in the stuff's surface, slot 1 its cracks in the stuff's inside.
		if (UMaterialInterface* Outer = KitOuter(Stuff))
		{
			Broken->SetMaterial(0, Outer);
		}
		const FString DefName = UTF8_TO_TCHAR(Sim->defs().get(Def).defName().c_str());
		if (UMaterialInterface* Inside = InsideFor(Stuff, KitDefCategory.FindRef(DefName)))
		{
			Broken->SetMaterial(1, Inside);
		}
	}
	else if (Stuff.valid())
	{
		// Made of a stuff: the frame breaks as it, and its cracks show the stuff's own inside.
		const colony::Def& StuffDef = Sim->defs().get(Stuff);
		const FString Category = StuffDef.count("stuffProps.categories") > 0 ? FString(UTF8_TO_TCHAR(StuffDef.textAt("stuffProps.categories", 0).c_str())) : FString();
		const FString ClassName = StuffCategoryClass.FindRef(Category);
		Ruin.StuffClass = ClassName.IsEmpty() ? INDEX_NONE : ClassIndex.FindRef(ClassName);
		UMaterialInterface* StuffInsideMaterial = Ruin.StuffClass != INDEX_NONE ? InsideFor(Stuff, Category) : nullptr;
		if (StuffInsideMaterial)
		{
			for (int32 Slot = 0; Slot < Asset->Materials.Num(); ++Slot)
			{
				const UMaterialInterface* Used = Asset->Materials[Slot];
				FString Id = Used ? Used->GetName() : FString();
				if (Id.RemoveFromStart(TEXT("MI_Inside_")) && FrameInsides.Contains(Id))
				{
					Broken->SetMaterial(Slot, StuffInsideMaterial);
				}
			}
		}
	}
	Broken->SetWorldTransform(Place);
	Broken->RegisterComponent();

	// What broke it: the blast just now if it reached here, else the last bullet or blow on it, else it gave way where it stood.
	const double Now = World->GetTimeSeconds();
	const float Spread = 50.0f * static_cast<float>(FMath::Max(SizeX, SizeY));
	const TPair<FVector, double>* Hit = LastHitOn.Find(static_cast<uint32>(entt::to_integral(Thing)));
	if (Now - LastBlastAt <= WreckBlastMemorySeconds && FVector::Dist(LastBlastCm, CentreCm) <= LastBlastRadiusM * 200.0f + 300.0f + Spread)
	{
		Ruin.BlastCm = LastBlastCm;
		Ruin.BlastPower = 1.5f + 1.2f * LastBlastRadiusM;
		Ruin.BlastReachCm = LastBlastRadiusM * 200.0f + 150.0f + Spread;
		Ruin.PushCmPerS = FMath::Min(250.0f + 220.0f * LastBlastRadiusM, 1600.0f);
	}
	else if (Hit && Now - Hit->Value <= WreckBlastMemorySeconds)
	{
		Ruin.BlastCm = Hit->Key;
		Ruin.BlastPower = 1.4f;
		Ruin.BlastReachCm = 130.0f + Spread * 0.5f;
		Ruin.PushCmPerS = 150.0f;
	}
	else
	{
		Ruin.BlastCm = CentreCm + FVector(0.0, 0.0, 40.0);
		Ruin.BlastPower = 0.8f;
		Ruin.BlastReachCm = 150.0f + Spread;
		Ruin.PushCmPerS = 90.0f;
	}
	Ruin.Broken = Broken;
	Ruin.Asset = Info;
	Ruin.Stage = 0;
	Ruin.FxLeft = WreckFxPerWreck;
	return true;
}

int32 UWreckSubsystem::ClassIn(const FWreck& Ruin, int32 BoneClass) const
{
	return Ruin.StuffClass != INDEX_NONE && FrameClasses.Contains(BoneClass) ? Ruin.StuffClass : BoneClass;
}

void UWreckSubsystem::StepBreaking(FWreck& Ruin)
{
	UGeometryCollectionComponent* Broken = Ruin.Broken.Get();
	const FBreakAsset* Info = Ruin.Asset;
	if (!Broken || !Info)
	{
		return;
	}
	if (Ruin.Stage == 0)
	{
		// First the joints give: the parts come off one another (a chair's legs, back and seat; a bed's frame and mattress).
		Broken->CrumbleCluster(Info->Root);
		Ruin.Stage = 1;
		return;
	}
	const FTransform& At = Broken->GetComponentTransform();
	if (Ruin.Stage == 1)
	{
		// Then each part close enough to what broke it cracks, if that was enough for its material: soft and glass parts
		// go easily, wood splinters, stone takes more, metal only right by a blast. Parts nearly hard enough to crack crack
		// a moment later, as they land.
		for (int32 T = 0; T < Info->Bones.Num(); ++T)
		{
			const FBreakBone& Bone = Info->Bones[T];
			if (!Bone.bPart)
			{
				continue;
			}
			const float Distance = FVector::Dist(At.TransformPosition(Bone.CentreCm), Ruin.BlastCm);
			const float Power = Ruin.BlastPower * FMath::Clamp(1.0f - Distance / FMath::Max(1.0f, Ruin.BlastReachCm), 0.0f, 1.0f);
			const int32 BreaksAs = ClassIn(Ruin, Bone.Class);
			const float Strength = Classes.IsValidIndex(BreaksAs) ? Classes[BreaksAs].Strength : 1.0f;
			if (Power >= Strength)
			{
				Broken->CrumbleCluster(T);
			}
			else if (Power >= 0.45f * Strength)
			{
				Ruin.LateCracks.Emplace(T, Ruin.Age + Random.FRandRange(0.25f, 1.0f));
			}
		}
		Broken->AddRadialImpulse(Ruin.BlastCm, Ruin.BlastReachCm, Ruin.PushCmPerS, ERadialImpulseFalloff::RIF_Linear, true);
		Ruin.Stage = 2;
		return;
	}
	for (int32 I = Ruin.LateCracks.Num() - 1; I >= 0; --I)
	{
		if (Ruin.Age >= Ruin.LateCracks[I].Value)
		{
			Broken->CrumbleCluster(Ruin.LateCracks[I].Key);
			Ruin.LateCracks.RemoveAtSwap(I);
		}
	}
}

void UWreckSubsystem::OnPieceBreak(const FChaosBreakEvent& BreakEvent)
{
	++BreaksSeen;
	FWreck* Ruin = Wrecks.FindByPredicate([&BreakEvent](const FWreck& Each) { return Each.Broken.IsValid() && static_cast<const UPrimitiveComponent*>(Each.Broken.Get()) == BreakEvent.Component.Get(); });
	UBlastFxSubsystem* Fx = GetWorld() ? GetWorld()->GetSubsystem<UBlastFxSubsystem>() : nullptr;
	if (!Ruin || !Ruin->Asset || Ruin->FxLeft <= 0 || Ruin->FxThisFrame >= WreckFxPerFrame || !Fx || !Fx->IsReady() || Classes.IsEmpty())
	{
		return;
	}
	const FBreakBone* Bone = Ruin->Asset->Bones.IsValidIndex(BreakEvent.Index) ? &Ruin->Asset->Bones[BreakEvent.Index] : nullptr;
	const int32 Raw = Bone ? Bone->Class : Ruin->Asset->MainClass;
	const int32 ClassId = Classes.IsValidIndex(ClassIn(*Ruin, Raw)) ? ClassIn(*Ruin, Raw) : 0;
	const FBreakClass& Class = Classes[ClassId];
	const FVector Back = BreakEvent.Velocity.IsNearlyZero() ? FVector::UpVector : -BreakEvent.Velocity.GetSafeNormal();
	const float Strength = FMath::Clamp(FMath::Sqrt(static_cast<float>(BreakEvent.Extents.Size()) / 40.0f), 0.4f, 1.5f);
	// Dust in the colour of what broke (wood light splinter dust, stone grey powder); metal and electronics a plain puff.
	const bool bTint = Class.Fx != TEXT("sparks") && Class.Fx != TEXT("arcs");
	const FLinearColor Colour = FLinearColor::LerpUsingHSV(Bone ? Bone->Colour : FLinearColor::Gray, FLinearColor::White, 0.2f);
	Fx->AddSurfaceImpact(BreakEvent.Location, FVector::UpVector, Back, Strength, static_cast<EImpactDust>(Class.Dust), bTint ? &Colour : nullptr);
	if (Class.Fx == TEXT("sparks") || Class.Fx == TEXT("arcs"))
	{
		Fx->SpawnFx(UBlastFxSubsystem::EFx::SparkShower, BreakEvent.Location, 70.0f * Strength, 0.6f, FLinearColor(1.0f, 0.78f, 0.5f));
	}
	if (Class.Fx == TEXT("arcs") && Random.FRand() < 0.6f)
	{
		Fx->SpawnFx(UBlastFxSubsystem::EFx::ElectricArc, BreakEvent.Location, 55.0f, 0.45f, FLinearColor(0.6f, 0.8f, 1.0f));
	}
	++BreakFxPlayed;
	--Ruin->FxLeft;
	++Ruin->FxThisFrame;
}
