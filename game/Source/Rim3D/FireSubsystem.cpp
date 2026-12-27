#include "FireSubsystem.h"
#include "FrameCost.h"
#include "GreatTempleSubsystem.h"
#include "LampSubsystem.h"
#include "WindSubsystem.h"

#include "GameFireSubsystem.h"
#include "LiveFireSubsystem.h"

#include "BlastFxData.h"
#include "Components/SkeletalMeshComponent.h"
#include "PawnSubsystem.h"
#include "PawnActor.h"
#include "Components/InstancedStaticMeshComponent.h"

#include "BlastFxSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "LightView.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

#include "OilSubsystem.h"
#include "SimSubsystem.h"
#include "SkySubsystem.h"
#include "TerrainDraw.h"
#include "TerrainSubsystem.h"
#include "VisualMesh.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Lights.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Weather.h"

#include <vector>

DEFINE_LOG_CATEGORY_STATIC(LogFire, Log, All);

namespace
{
	TAutoConsoleVariable<int32> GFireEnable(
		TEXT("Fire.Enable"), 1, TEXT("1 draws the sim's lamps and fires as lights, flames, embers and smoke, and the burnt ground, 0 draws none."), ECVF_Default);
	TAutoConsoleVariable<int32> GFireMaxLights(
		TEXT("Fire.MaxLights"), 24, TEXT("How many of the nearest lamps, fires and burning pawns get a real light."), ECVF_Default);
	TAutoConsoleVariable<int32> GFireMaxParticles(
		TEXT("Fire.MaxParticles"), 3500, TEXT("Flames, embers and smoke drawn at most."), ECVF_Default);
	TAutoConsoleVariable<float> GFireLampIntensity(
		TEXT("Fire.LampIntensity"), 1.0f, TEXT("Scales the brightness of every light fire and lamps give."), ECVF_Default);
	TAutoConsoleVariable<int32> GFireSmoke(
		TEXT("Fire.Smoke"), 1, TEXT("1 draws smoke over fires, 0 draws none."), ECVF_Default);

	TAutoConsoleVariable<float> GFireTreeCharSeconds(
		TEXT("Fire.TreeCharSeconds"), 12.0f, TEXT("Seconds of burning that char a tree black (docs/design/live-fire.md \"Burning trees\")."), ECVF_Default);
	TAutoConsoleVariable<float> GFireTreeGlow(
		TEXT("Fire.TreeGlow"), 0.6f, TEXT("How bright the embers in a burning tree's bark glow (1: bright, whatever the exposure)."), ECVF_Default);

	const TCHAR* const FireTreeCharPath = TEXT("/Game/Rim3D/Generated/LiveFire/M_TreeChar.M_TreeChar");

	const TCHAR* const FireLitMaterialPath = TEXT("/Engine/EngineDebugMaterials/VertexColorMaterial.VertexColorMaterial");

	// Lights, in candelas (the engine's default exposure puts a clear noon at 10 lux): a lamp at full glow, and a fire.
	constexpr float FireLampCandelas = 40.0f;
	constexpr float FireCeilingLampDropCm = 45.0f;  // under the ceiling, clear of its beams
	constexpr float FireCellCandelas = 10.0f;
	constexpr float FireCandelasPerSize = 3.5f;
	constexpr float FireCandelasMax = 60.0f;
	constexpr float FirePawnCandelas = 14.0f;
	constexpr int32 FireShadowLights = 4;
	// Fires are blocked into this many metres for their lights.
	constexpr int32 FireLightBlockM = 4;
	// Nothing is made for what is farther than this from the camera, cm.
	constexpr double FireCullCm = 15000.0;

	// Per second, for a fire of size 1 (what a cell's fire starts at is 0.1, and the sim's biggest is 1.75).
	constexpr float FireFlamesPerSecond = 20.0f;
	constexpr float FireEmbersPerSecond = 2.4f;
	constexpr float FireSmokePerSecond = 1.5f;
	constexpr float FireFlameBaseCm = 58.0f;

	// How fast a drawn fire follows the sim's size: size per second.
	constexpr float FireSizeRate = 1.2f;

	// Burnt ground and ash on the ground: lifts in cm.
	constexpr float FireBurntLiftCm = 0.9f;
	constexpr float FireAshLiftCm = 1.2f;
	const FLinearColor FireBurntColor(0.035f, 0.031f, 0.028f);
	const FLinearColor FireAshColor(0.07f, 0.067f, 0.064f);

	int32 FireChunksFor(int32 Cells)
	{
		return (Cells + TerrainDraw::ChunkCells - 1) / TerrainDraw::ChunkCells;
	}

	uint32 FireHash(int32 X, int32 Y)
	{
		uint32 H = static_cast<uint32>(X) * 73856093u ^ static_cast<uint32>(Y) * 19349663u;
		H ^= H >> 13;
		H *= 0x5bd1e995u;
		H ^= H >> 15;
		return H;
	}

	// How bright a fire is just now: it swells and sinks without a beat, and gutters now and then.
	float FireNoise(float T, float Seed)
	{
		const float At = Seed * 311.0f;
		const float Slow = FMath::PerlinNoise1D(T * 1.7f + At);
		const float Quick = FMath::PerlinNoise1D(T * 6.3f + At * 1.7f);
		const float Lick = FMath::PerlinNoise1D(T * 15.0f + At * 2.3f);
		return FMath::Clamp(0.82f + 0.16f * Slow + 0.13f * Quick + 0.07f * Lick, 0.5f, 1.15f);
	}
}

bool UFireSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UFireSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFireSubsystem, STATGROUP_Tickables);
}

void UFireSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Bridge = Collection.InitializeDependency<USimSubsystem>();
}

void UFireSubsystem::Deinitialize()
{
	Teardown();
	Super::Deinitialize();
}

float UFireSubsystem::GetFireSizeSum() const
{
	float Sum = 0.0f;
	for (const TPair<int32, FFireCell>& Pair : FireCells)
	{
		Sum += Pair.Value.Shown;
	}
	return Sum;
}

void UFireSubsystem::Teardown()
{
	if (Holder)
	{
		Holder->Destroy();
		Holder = nullptr;
	}
	ParticleInstances.Reset();
	Lights.Reset();
	KeepMeshes.Reset();
	GroundChunks.Reset();
	ScorchMarks = nullptr;
	ScorchMarksHash = 0;
	ResetFire();
	BuiltSim = nullptr;
	BuiltGeneration = -1;
}

void UFireSubsystem::ClearTrees()
{
	UTerrainSubsystem* Terrain = GetWorld() ? GetWorld()->GetSubsystem<UTerrainSubsystem>() : nullptr;
	for (TPair<int32, FTreeBurn>& Pair : Trees)
	{
		if (UStaticMeshComponent* Copy = Pair.Value.Copy.Get())
		{
			Copy->DestroyComponent();
		}
		if (Terrain)
		{
			Terrain->SetPlantSuppressed(colony::CellPos{Pair.Value.CellX, Pair.Value.CellY, 0}, false);
		}
	}
	Trees.Reset();
}

int32 UFireSubsystem::GetBurningTrees() const
{
	int32 Count = 0;
	for (const TPair<int32, FTreeBurn>& Pair : Trees)
	{
		Count += Pair.Value.bOnFire ? 1 : 0;
	}
	return Count;
}

void UFireSubsystem::ResetFire()
{
	ClearTrees();
	FireCells.Reset();
	Lamps.Reset();
	Particles.Reset();
	LightSlots.Reset();
	BurntBuckets.Reset();
	AshBuckets.Reset();
	SeenLightRebuilds = ~0ULL;
	SeenFireChanges = ~0ULL;
	SeenBurntChanges = ~0ULL;
	SeenFilthChanges = ~0ULL;
	LampSources = 0;
	FlameLamps = 0;
	BurningPawns = 0;
	FMemory::Memzero(KindCounts);
	bGroundChecking = false;
	GroundCursor = 0;
	BurntDrawn = 0;
	AshDrawn = 0;
	GroundChunksBuilt = 0;
	SlowestChunkMs = 0.0;
}

// ---------------------------------------------------------------------------
// The scene.

UStaticMesh* UFireSubsystem::MakeMesh(UMaterialInterface* Material, int32 Shape, float X, float Y, float Z, const FLinearColor& Color)
{
	VisualMesh::FPart Part;
	Part.Shape = static_cast<VisualMesh::EShape>(Shape);
	Part.Size = FVector3f(X, Y, Z);
	Part.Color = Color;
	TArray<VisualMesh::FPart> Parts;
	Parts.Add(Part);
	UStaticMesh* Mesh = VisualMesh::MakeMesh(this, Material, Parts, VisualMesh::EPartSet::All, nullptr, false);
	if (Mesh)
	{
		KeepMeshes.Add(Mesh);
	}
	return Mesh;
}

UInstancedStaticMeshComponent* UFireSubsystem::MakeInstanced(UStaticMesh* Mesh)
{
	UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(Holder);
	Component->SetStaticMesh(Mesh);
	Component->SetMobility(EComponentMobility::Movable);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetGenerateOverlapEvents(false);
	Component->SetCanEverAffectNavigation(false);
	Component->SetCastShadow(false);
	Component->bReceivesDecals = false;
	Component->bUseAsOccluder = false;
	Component->SetupAttachment(Holder->GetRootComponent());
	Component->RegisterComponent();
	return Component;
}

void UFireSubsystem::EnsureScene()
{
	if (Holder || !GetWorld())
	{
		return;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("FireRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
#if WITH_EDITOR
	Holder->SetActorLabel(TEXT("Fire"));
#endif
	LitMaterial = LoadObject<UMaterialInterface>(nullptr, FireLitMaterialPath);
	UnlitMaterial = LitMaterial;
	ScorchMarks = nullptr;
	ScorchMarksHash = 0;
	// Burnt ground: the soft burnt patch (no blast streaks), else the blast's scorch.
	UMaterialInterface* Scorch = LoadObject<UMaterialInterface>(nullptr, BlastFxData::BurntGroundMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Scorch)
	{
		Scorch = LoadObject<UMaterialInterface>(nullptr, BlastFxData::ScorchMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	if (Scorch)
	{
		if (UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")))
		{
			ScorchMarks = NewObject<UInstancedStaticMeshComponent>(Holder);
			ScorchMarks->SetStaticMesh(Plane);
			ScorchMarks->SetMaterial(0, Scorch);
			ScorchMarks->SetMobility(EComponentMobility::Movable);
			ScorchMarks->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			ScorchMarks->SetGenerateOverlapEvents(false);
			ScorchMarks->SetCanEverAffectNavigation(false);
			ScorchMarks->SetCastShadow(false);
			ScorchMarks->bReceivesDecals = false;
			ScorchMarks->bUseAsOccluder = false;
			ScorchMarks->TranslucencySortPriority = -2;
			ScorchMarks->NumCustomDataFloats = 2;  // fade, age (old: no embers)
			ScorchMarks->SetupAttachment(Root);
			ScorchMarks->RegisterComponent();
		}
	}
	if (!LitMaterial)
	{
		UE_LOG(LogFire, Error, TEXT("Could not load %s; fire and smoke cannot be drawn"), FireLitMaterialPath);
		return;
	}

	// Cone: 12 cm wide at the base and 20 tall, scaled per flame. Colours are linear.
	const int32 Cone = static_cast<int32>(VisualMesh::EShape::Cone);
	const int32 Box = static_cast<int32>(VisualMesh::EShape::Box);
	const int32 Sphere = static_cast<int32>(VisualMesh::EShape::Sphere);
	ParticleInstances.Reset();
	ParticleInstances.Add(MakeInstanced(MakeMesh(UnlitMaterial, Cone, 6.0f, 6.0f, 20.0f, FLinearColor(0.85f, 0.42f, 0.05f))));
	ParticleInstances.Add(MakeInstanced(MakeMesh(UnlitMaterial, Cone, 6.0f, 6.0f, 20.0f, FLinearColor(0.8f, 0.17f, 0.015f))));
	ParticleInstances.Add(MakeInstanced(MakeMesh(UnlitMaterial, Cone, 6.0f, 6.0f, 20.0f, FLinearColor(0.45f, 0.04f, 0.008f))));
	ParticleInstances.Add(MakeInstanced(MakeMesh(UnlitMaterial, Box, 2.0f, 2.0f, 2.0f, FLinearColor(1.0f, 0.55f, 0.12f))));
	ParticleInstances.Add(MakeInstanced(MakeMesh(LitMaterial, Sphere, 10.0f, 10.0f, 20.0f, FLinearColor(0.006f, 0.006f, 0.007f))));

	Lights.Reset();
	for (int32 I = 0; I < 48; ++I)
	{
		UPointLightComponent* Light = NewObject<UPointLightComponent>(Holder);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetIntensity(0.0f);
		Light->SetAttenuationRadius(500.0f);
		Light->SetSourceRadius(25.0f);
		Light->SetCastShadows(false);
		Light->SetupAttachment(Root);
		Light->RegisterComponent();
		Light->SetVisibility(false);
		Lights.Add(Light);
	}
}

// ---------------------------------------------------------------------------
// What the sim has.

void UFireSubsystem::ReadLamps(const colony::Sim& Sim, const USimSubsystem& Source)
{
	Lamps.Reset();
	FlameLamps = 0;
	const colony::DefDatabase& Defs = Sim.defs();
	const entt::registry& Registry = Sim.things().registry();
	for (const colony::LightSource& Light : Sim.lights().sources())
	{
		FLamp Lamp;
		Lamp.Key = static_cast<uint64>(static_cast<uint32>(entt::to_integral(Light.building)));
		Lamp.Glow = Light.glow;
		Lamp.RadiusCm = Light.radius * 100.0f;
		Lamp.Seed = static_cast<float>(FireHash(Light.cell.x, Light.cell.y) & 1023u) / 1023.0f;
		float LiftM = 1.0f;
		FVector2D BackCells = FVector2D::ZeroVector;  // a wall-mounted lamp's light and flame sit at its wall, not mid-cell
		if (Light.building == colony::kNoEntity)
		{
			ReadCeilingLamp(Sim, Source, Light);
			continue;
		}
		if (Registry.valid(Light.building))
		{
			if (const colony::Thing* Thing = Registry.try_get<colony::Thing>(Light.building); Thing && Thing->def.valid() && Thing->def.value < Defs.size())
			{
				const colony::Def& Def = Defs.get(Thing->def);
				Lamp.Color = VisualMesh::ReadColor(Def, "glower.color", FLinearColor(1.0f, 0.75f, 0.45f));
				LiftM = static_cast<float>(Def.number("glower.lift", 1.0));
				// Fuel lamps (campfire, torch) flicker; with a `visual.flame` they have flames.
				Lamp.bFlicker = Def.has("fuel");
				// `glower.back` (batch 22): metres from the cell's middle towards the building's back (its wall), turned with it.
				const float BackM = static_cast<float>(Def.number("glower.back", 0.0));
				if (BackM != 0.0f)
				{
					if (const colony::Footprint* Foot = Registry.try_get<colony::Footprint>(Light.building))
					{
						switch (Foot->rotation)
						{
							case colony::Rot4::North: BackCells = FVector2D(0.0, -BackM); break;
							case colony::Rot4::South: BackCells = FVector2D(0.0, BackM); break;
							case colony::Rot4::East: BackCells = FVector2D(-BackM, 0.0); break;
							case colony::Rot4::West: BackCells = FVector2D(BackM, 0.0); break;
						}
					}
				}
				if (Def.has("visual.flame"))
				{
					Lamp.FlameLiftCm = static_cast<float>(Def.number("visual.flame.lift", 0.2)) * 100.0f;
					Lamp.FlameSize = static_cast<float>(Def.number("visual.flame.size", 0.3));
					Lamp.FlameScale = FMath::Clamp(Lamp.FlameSize * 1.4f, 0.2f, 1.0f);
					++FlameLamps;
				}
			}
		}
		const FVector Ground = Source.SimToWorld(Light.cell.x + 0.5f + static_cast<float>(BackCells.X), Light.cell.y + 0.5f + static_cast<float>(BackCells.Y), Light.cell.level);
		Lamp.bDuskOnly = !Lamp.bFlicker && Sim.map().inBounds(Light.cell) && Sim.map().roof(Light.cell) == colony::Roof::None;
		Lamp.bUnderRoof = Sim.map().inBounds(Light.cell) && Sim.map().roof(colony::CellPos{Light.cell.x, Light.cell.y, 0}) != colony::Roof::None;
		Lamp.Position = Ground + FVector(0.0, 0.0, LiftM * 100.0);
		Lamp.FlamePosition = Ground + FVector(0.0, 0.0, Lamp.FlameLiftCm);
		Lamps.Add(Lamp);
	}
	LampSources = Lamps.Num();
}

void UFireSubsystem::ReadCeilingLamp(const colony::Sim& Sim, const USimSubsystem& Source, const colony::LightSource& Light)
{
	// Lamps built into the ceiling's own tiles (a premade hall's): one light for the tiles side by side, hung just under them,
	// reaching the floor however high the hall is.
	const colony::Def& Def = Sim.defs().get(Light.def);
	const colony::Map& Map = Sim.map();
	int32 Storeys = 1;
	for (int32 Level = Light.cell.level; Level > 0 && !Map.upperFloor(colony::CellPos{Light.cell.x, Light.cell.y, Level}); --Level)
	{
		++Storeys;
	}
	const float HeightCm = static_cast<float>(Storeys) * colony::Map::kLevelHeightM * 100.0f;
	FLamp Lamp;
	Lamp.Key = (3ULL << 60) | (static_cast<uint64>(Light.cell.level) << 48) | (static_cast<uint64>(static_cast<uint32>(Light.cell.y)) << 24) |
		static_cast<uint64>(static_cast<uint32>(Light.cell.x));
	Lamp.Color = VisualMesh::ReadColor(Def, "glower.color", FLinearColor(1.0f, 0.93f, 0.8f));
	Lamp.RadiusCm = FMath::Max(Light.radius * 100.0f, HeightCm + 500.0f);
	Lamp.Glow = Light.glow * FMath::Max(1.0f, 0.6f * FMath::Square(static_cast<float>(Storeys)));
	Lamp.Seed = static_cast<float>(FireHash(Light.cell.x, Light.cell.y) & 1023u) / 1023.0f;
	Lamp.bUnderRoof = true;
	// The span's middle: `cell` is it, rounded down.
	const FVector Under = Source.SimToWorld(static_cast<float>(Light.cell.x) + (Light.spanX % 2 == 0 ? 1.0f : 0.5f),
		static_cast<float>(Light.cell.y) + (Light.spanY % 2 == 0 ? 1.0f : 0.5f), Light.cell.level);
	Lamp.Position = Under + FVector(0.0, 0.0, colony::Map::kLevelHeightM * 100.0 - FireCeilingLampDropCm);
	Lamp.FlamePosition = Lamp.Position;
	Lamps.Add(Lamp);
}

void UFireSubsystem::SyncFires(const USimSubsystem& Source)
{
	const colony::Snapshot& Snapshot = Source.GetCurrentSnapshot();
	if (Snapshot.fireChanges == SeenFireChanges)
	{
		return;
	}
	SeenFireChanges = Snapshot.fireChanges;
	for (TPair<int32, FFireCell>& Pair : FireCells)
	{
		Pair.Value.Target = 0.0f;
	}
	const colony::Sim* Sim = Source.GetSim();
	for (const colony::FireView& Fire : Snapshot.fires)
	{
		const int32 Key = Sim->map().index(Fire.cell);
		FFireCell& Cell = FireCells.FindOrAdd(Key);
		if (Cell.Position.IsZero())
		{
			Cell.Position = Source.SimToWorld(Fire.cell.x + 0.5f, Fire.cell.y + 0.5f, Fire.cell.level) + FVector(0.0, 0.0, 3.0);
			Cell.Shown = FMath::Min(0.12f, Fire.size);
		}
		Cell.Target = Fire.size;
	}
}

void UFireSubsystem::GatherEmitters(const USimSubsystem& Source, TArray<FEmitter>& Out)
{
	for (const TPair<int32, FFireCell>& Pair : FireCells)
	{
		if (Pair.Value.Shown < 0.03f)
		{
			continue;
		}
		FEmitter Emitter;
		Emitter.Position = Pair.Value.Position;
		Emitter.Size = Pair.Value.Shown;
		Emitter.SpreadCm = 42.0f;
		Emitter.CellIndex = Pair.Key;
		Out.Add(Emitter);
	}
	for (const FLamp& Lamp : Lamps)
	{
		if (Lamp.FlameSize <= 0.0f)
		{
			continue;
		}
		FEmitter Emitter;
		Emitter.Position = Lamp.FlamePosition;
		Emitter.Size = Lamp.FlameSize;
		Emitter.Scale = Lamp.FlameScale;
		Emitter.SpreadCm = FMath::Max(2.5f, Lamp.FlameSize * 22.0f);
		Emitter.bSmoke = Lamp.FlameSize > 0.3f;
		Emitter.FlameKey = static_cast<int64>(Lamp.Key);
		Out.Add(Emitter);
	}
	// Burning oil and gas out of broken pipes, and the refinery's flare up on its mast (docs/design/oil.md).
	if (const UOilSubsystem* Oil = GetWorld()->GetSubsystem<UOilSubsystem>())
	{
		int64 OilKey = 1LL << 62;
		for (const FOilFlame& Flame : Oil->GetFlames())
		{
			FEmitter Emitter;
			Emitter.Position = Flame.Position;
			Emitter.Size = Flame.Size;
			Emitter.Scale = Flame.Scale;
			Emitter.SpreadCm = Flame.SpreadCm;
			Emitter.bSmoke = Flame.bSmoke;
			Emitter.FlameKey = OilKey++;
			Out.Add(Emitter);
		}
	}
	// The bronze bowls of the great temple near the camera (docs/design/great-temple.md).
	if (const UGreatTempleSubsystem* Temple = GetWorld()->GetSubsystem<UGreatTempleSubsystem>())
	{
		for (const FTempleFlame& Flame : Temple->GetFlames())
		{
			FEmitter Emitter;
			Emitter.FlameKey = (1LL << 61) + Flame.Bowl;
			Emitter.Position = Flame.Position;
			Emitter.Size = Flame.Size;
			Emitter.Scale = 0.8f;
			Emitter.SpreadCm = Flame.SpreadCm;
			Emitter.bSmoke = false;  // a clean flame: seventy bowls would fill the hall with smoke
			// One number per bowl, told from its place: which bowls burn changes as the camera goes through the hall.
			Emitter.FlameKey = (3LL << 60) + static_cast<int64>(GetTypeHash(FIntVector(FMath::RoundToInt32(Flame.Position.X), FMath::RoundToInt32(Flame.Position.Y), FMath::RoundToInt32(Flame.Position.Z))));
			Out.Add(Emitter);
		}
	}
	BurningPawns = 0;
	for (const colony::ThingView& View : Source.GetCurrentSnapshot().things)
	{
		if (!View.onFire || View.category != colony::ThingCategory::Pawn)
		{
			continue;
		}
		FVector Location;
		if (!Source.GetBlendedLocation(View.id, Location))
		{
			continue;
		}
		++BurningPawns;
		FEmitter Emitter;
		Emitter.Position = Location;
		Emitter.Thing = static_cast<uint32>(View.id);
		Emitter.Size = 0.6f;
		Emitter.Scale = 0.8f;
		Emitter.SpreadCm = 22.0f;
		Emitter.HeightSpreadCm = 140.0f;
		// A body lying down (downed, dead, a ragdoll) burns along the ground where it is drawn, not in a standing column
		// over its sim spot (sneed 2026-12-07: flames floated in the air over a burning corpse).
		const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
		const ASimPawnActor* Actor = Pawns ? Pawns->FindPawn(View.id) : nullptr;
		Emitter.Body = const_cast<ASimPawnActor*>(Actor);
		USkeletalMeshComponent* Skeleton = Actor ? (Actor->GetMakeHumanMesh() ? Actor->GetMakeHumanMesh() : Actor->GetBody()) : nullptr;
		if (Skeleton && Skeleton->GetBoneIndex(TEXT("pelvis")) != INDEX_NONE)
		{
			Emitter.AttachTo = Skeleton;
			Emitter.Socket = TEXT("pelvis");
		}
		if (View.downed || View.dead || (Actor && Actor->IsRagdoll()))
		{
			const USkeletalMeshComponent* Body = Actor ? Actor->GetBody() : nullptr;
			if (Body && Body->GetBoneIndex(TEXT("spine_02")) != INDEX_NONE)
			{
				Emitter.Position = Body->GetSocketLocation(TEXT("spine_02")) - FVector(0.0, 0.0, 12.0);
			}
			Emitter.SpreadCm = 55.0f;
			Emitter.HeightSpreadCm = 10.0f;
			Emitter.bLying = true;
		}
		Out.Add(Emitter);
	}
}

// ---------------------------------------------------------------------------
// Burning trees (docs/design/live-fire.md "Burning trees").

bool UFireSubsystem::BurnTree(const USimSubsystem& Source, FEmitter& Emitter)
{
	const colony::Sim* Sim = Source.GetSim();
	if (Emitter.CellIndex < 0 || !Sim)
	{
		return false;
	}
	const colony::CellPos Cell = Sim->map().cellAt(Emitter.CellIndex);
	const colony::Plants& Plants = Sim->plants();
	if (!Sim->map().inBounds(Cell) || !Plants.has(Cell) || !Plants.isTree(Cell))
	{
		return false;
	}
	const UTerrainSubsystem* Terrain = GetWorld()->GetSubsystem<UTerrainSubsystem>();
	FTerrainPlantLook Look;
	if (!Terrain || !Terrain->GetPlantLook(Cell, Plants.defAt(Cell), Plants.growthPpm(Cell), Look) || !Look.Mesh)
	{
		return false;
	}
	FTreeBurn& Burn = Trees.FindOrAdd(Emitter.CellIndex);
	Burn.CellX = Cell.x;
	Burn.CellY = Cell.y;
	Burn.bOnFire = true;
	if (!Burn.Copy.IsValid() && Holder)
	{
		// The tree's own copy takes its place (the terrain leaves it out of its chunk), so it can wear the char.
		UStaticMeshComponent* Copy = NewObject<UStaticMeshComponent>(Holder);
		Copy->SetStaticMesh(Look.Mesh);
		for (int32 I = 0; I < Look.Materials.Num(); ++I)
		{
			if (Look.Materials[I])
			{
				Copy->SetMaterial(I, Look.Materials[I]);
			}
		}
		Copy->SetMobility(EComponentMobility::Movable);
		Copy->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Copy->SetGenerateOverlapEvents(false);
		Copy->SetCastShadow(Look.bCastShadow);
		Copy->SetWorldTransform(Look.Transform);
		Copy->RegisterComponent();
		if (!bTreeCharTried)
		{
			bTreeCharTried = true;
			TreeCharMaterial = LoadObject<UMaterialInterface>(nullptr, FireTreeCharPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (!TreeCharMaterial)
			{
				UE_LOG(LogFire, Warning, TEXT("No %s (art step live-fire): burning trees do not char"), FireTreeCharPath);
			}
		}
		if (TreeCharMaterial)
		{
			UMaterialInstanceDynamic* Char = UMaterialInstanceDynamic::Create(TreeCharMaterial, Copy);
			Copy->SetOverlayMaterial(Char);
			Burn.Char = Char;
		}
		Burn.Copy = Copy;
		Burn.Seed = Random.FRand();
		if (UTerrainSubsystem* Drawn = GetWorld()->GetSubsystem<UTerrainSubsystem>())
		{
			Drawn->SetPlantSuppressed(Cell, true);
		}
	}
	// Embers off the whole tree, not just its foot.
	const FBox Bounds = Look.Mesh->GetBoundingBox().TransformBy(Look.Transform);
	const FVector Size = Bounds.GetSize();
	Emitter.Position = FVector(Look.Transform.GetLocation().X, Look.Transform.GetLocation().Y, Bounds.Min.Z + 30.0);
	Emitter.SpreadCm = static_cast<float>(FMath::Max(Size.X, Size.Y) * 0.35);
	Emitter.HeightSpreadCm = static_cast<float>(Size.Z * 0.85);
	Emitter.Size = FMath::Max(Emitter.Size, 0.8f);
	Emitter.Scale = 1.5f;
	if (UGameFireSubsystem* Wild = GetWorld()->GetSubsystem<UGameFireSubsystem>(); Wild && Wild->IsOn())
	{
		float TrunkX = 0.0f;
		float TrunkY = 0.0f;
		float TrunkWide = 0.15f;
		float TrunkHigh = 0.0f;
		Plants.trunkOf(Cell, TrunkX, TrunkY, TrunkWide, TrunkHigh);
		// About its trunk, not the middle of its branches.
		const FVector Stem = Look.Transform.GetLocation();
		const double Round = FMath::Max(Size.X, Size.Y) * 0.5;
		Wild->AddTree(Emitter.CellIndex, FBox(FVector(Stem.X - Round, Stem.Y - Round, Bounds.Min.Z), FVector(Stem.X + Round, Stem.Y + Round, Bounds.Max.Z)), 100.0f * TrunkWide, Emitter.Size, Burn.Burned);
		Emitter.bLive = true;
		return true;
	}
	ULiveFireSubsystem* Live = GetWorld()->GetSubsystem<ULiveFireSubsystem>();
	Emitter.bLive = Live && Live->AddTreeFire(static_cast<uint64>(Emitter.CellIndex), Look.Mesh, Look.Transform, FMath::Min(1.75f, Emitter.Size));
	return true;
}

void UFireSubsystem::BurnWild(UGameFireSubsystem& Wild, const USimSubsystem& Source, const FEmitter& Emitter, bool bTree) const
{
	if (Emitter.CellIndex < 0)
	{
		// About as high as the cones it had: a torch a forearm, a campfire to the hip, a pyre over a man's head.
		const float Tall = 100.0f * FMath::Clamp(0.15f + 1.75f * Emitter.Size * FMath::Sqrt(Emitter.Scale), 0.25f, 3.5f);
		Wild.AddFlame(Emitter.FlameKey, Emitter.Position, Tall, FMath::Max(2.0f * Emitter.SpreadCm, 0.3f * Tall));
		return;
	}
	const colony::Sim& Sim = *Source.GetSim();
	const colony::CellPos Cell = Sim.map().cellAt(Emitter.CellIndex);
	// Grass flares up and is gone, a line of fire going over the ground; wood, goods and walls burn on for as long as the sim says.
	const bool bPlant = Cell.level == 0 && Sim.map().inBounds(Cell) && Sim.plants().has(Cell);
	const float Lasts = bTree || !bPlant || Sim.map().buildingAt(Cell) != colony::kNoEntity ? 1.0f : 0.3f;
	// A wall burns up to its top.
	const float Stands = Sim.map().inBounds(Cell) && Sim.map().buildingAt(Cell) != colony::kNoEntity && Sim.map().obstacleDm(Cell) == colony::kObstacleTallDm ? colony::Map::kLevelHeightM : 0.0f;
	// Under a tree only what lies round it burns here, its own fire is higher up.
	Wild.AddCell(Emitter.Position, bTree ? 0.5f * Emitter.Size : Emitter.Size, Lasts, Cell.level != 0, Stands);
}

void UFireSubsystem::UpdateTrees(const USimSubsystem& Source, float Delta)
{
	const colony::Sim* Sim = Source.GetSim();
	UTerrainSubsystem* Terrain = GetWorld()->GetSubsystem<UTerrainSubsystem>();
	const float CharSeconds = FMath::Max(1.0f, GFireTreeCharSeconds.GetValueOnGameThread());
	const float GlowMax = FMath::Max(0.0f, GFireTreeGlow.GetValueOnGameThread());
	const double Time = GetWorld()->GetTimeSeconds();
	for (auto It = Trees.CreateIterator(); It; ++It)
	{
		FTreeBurn& Burn = It.Value();
		const colony::CellPos Cell{Burn.CellX, Burn.CellY, 0};
		UStaticMeshComponent* Copy = Burn.Copy.Get();
		// Gone (burnt down, felled, cut): the copy goes with it (a falling tree is UTreeFallSubsystem's own copy).
		if (!Sim || !Copy || !Sim->plants().has(Cell) || !Sim->plants().isTree(Cell))
		{
			if (Copy)
			{
				Copy->DestroyComponent();
			}
			if (Terrain)
			{
				Terrain->SetPlantSuppressed(Cell, false);
			}
			It.RemoveCurrent();
			continue;
		}
		if (Burn.bOnFire)
		{
			Burn.Burned += Delta;
		}
		// Char creeps over the bark as it burns and stays; the embers glow while it burns and die down over about 20 s.
		Burn.CharShown = FMath::Min(0.95f, Burn.Burned / CharSeconds);
		const float GlowWant = Burn.bOnFire ? GlowMax * FMath::Min(1.0f, Burn.Burned / 4.0f) : 0.0f;
		Burn.GlowShown = Burn.bOnFire ? GlowWant : FMath::Max(0.0f, Burn.GlowShown - Delta * GlowMax / 20.0f);
		if (UMaterialInstanceDynamic* Char = Burn.Char.Get())
		{
			Char->SetScalarParameterValue(TEXT("Char"), Burn.CharShown);
			Char->SetScalarParameterValue(TEXT("Glow"), Burn.GlowShown * FireNoise(static_cast<float>(Time) * 0.9f, Burn.Seed));
		}
	}
}

// ---------------------------------------------------------------------------
// Particles.

void UFireSubsystem::Emit(const TArray<FEmitter>& Emitters, float Delta, const FVector& Camera)
{
	if (Delta <= 0.0f)
	{
		return;
	}
	const int32 Max = FMath::Max(0, GFireMaxParticles.GetValueOnGameThread());
	const bool bSmoke = GFireSmoke.GetValueOnGameThread() != 0;
	const USimSubsystem* Source = Bridge.Get();
	const UWindSubsystem* WindSource = GetWorld() ? GetWorld()->GetSubsystem<UWindSubsystem>() : nullptr;
	const float Wind = WindSource ? WindSource->GetStrength() : (Source && Source->GetSim() ? static_cast<float>(Source->GetSim()->weather().wind()) : 1.0f);
	const FVector WindDir = WindSource ? WindSource->GetDirection() : FVector(0.0, 1.0, 0.0);
	// How many to make this frame from a rate per second: the whole part, and the rest by chance.
	const auto Count = [this, Delta](float PerSecond)
	{
		const float Wanted = PerSecond * Delta;
		int32 Whole = FMath::FloorToInt32(Wanted);
		Whole += Random.FRand() < Wanted - Whole ? 1 : 0;
		return Whole;
	};
	// With the blast art in, every fire's flames and smoke are the photographed fire flipbook (sneed 2026-11-23: photoreal
	// fire, and the same everywhere in the game); the embers stay here. Without it, the simple cones and balls.
	UBlastFxSubsystem* Flipbook = GetWorld() ? GetWorld()->GetSubsystem<UBlastFxSubsystem>() : nullptr;
	if (Flipbook && !Flipbook->IsReady())
	{
		Flipbook = nullptr;
	}
	for (const FEmitter& Emitter : Emitters)
	{
		if (Particles.Num() >= Max)
		{
			break;
		}
		if (FVector::DistSquared(Emitter.Position, Camera) > FMath::Square(FireCullCm))
		{
			continue;
		}
		const float Size = Emitter.Size;
		const auto Start = [&]()
		{
			const float Angle = Random.FRand() * 2.0f * PI;
			const float Radius = FMath::Sqrt(Random.FRand()) * Emitter.SpreadCm;
			return Emitter.Position + FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, Random.FRand() * Emitter.HeightSpreadCm);
		};
		// A live 3D simulation burns here: its own flames and smoke; only the embers are ours.
		const bool bFlipbook = Emitter.bLive || (Flipbook && Flipbook->AddFlames(Emitter.Position, Emitter.SpreadCm, Emitter.HeightSpreadCm, Size, Emitter.Scale, bSmoke && Emitter.bSmoke, Delta));
		for (int32 I = bFlipbook ? 0 : Count(FireFlamesPerSecond * FMath::Pow(Size, 0.7f)); I > 0; --I)
		{
			FParticle Flame;
			Flame.Kind = EFireParticle::FlameCore;
			Flame.Position = Start();
			Flame.Velocity = FVector(Random.FRandRange(-12.0f, 12.0f), Random.FRandRange(-12.0f, 12.0f), Random.FRandRange(80.0f, 140.0f) * (0.6f + 0.4f * Emitter.Scale));
			Flame.Life = Random.FRandRange(0.42f, 0.8f);
			Flame.SizeCm = FireFlameBaseCm * Emitter.Scale * (0.55f + 0.5f * FMath::Sqrt(FMath::Min(Size, 1.75f))) * Random.FRandRange(0.8f, 1.2f);
			Flame.Seed = Random.FRand();
			Particles.Add(Flame);
		}
		for (int32 I = Count(FireEmbersPerSecond * Size * (0.4f + Emitter.Scale)); I > 0; --I)
		{
			FParticle Ember;
			Ember.Kind = EFireParticle::Ember;
			Ember.Position = Start() + FVector(0.0, 0.0, 20.0 * Emitter.Scale);
			Ember.Velocity = FVector(Random.FRandRange(-40.0f, 40.0f), Random.FRandRange(-40.0f, 40.0f), Random.FRandRange(90.0f, 210.0f)) + WindDir * (Wind * 35.0f);
			Ember.Life = Random.FRandRange(1.1f, 2.4f);
			Ember.SizeCm = Random.FRandRange(0.8f, 1.6f);
			Ember.Seed = Random.FRand();
			Particles.Add(Ember);
		}
		if (bSmoke && Emitter.bSmoke && !bFlipbook)
		{
			for (int32 I = Count(FireSmokePerSecond * Size); I > 0; --I)
			{
				FParticle Smoke;
				Smoke.Kind = EFireParticle::Smoke;
				Smoke.Position = Start() + FVector(0.0, 0.0, 40.0 * Emitter.Scale);
				Smoke.Velocity = FVector(Random.FRandRange(-10.0f, 10.0f), Random.FRandRange(-10.0f, 10.0f), Random.FRandRange(65.0f, 110.0f)) + WindDir * (Wind * 30.0f);
				Smoke.Life = Random.FRandRange(3.0f, 4.8f);
				Smoke.SizeCm = Random.FRandRange(7.0f, 11.0f) * (0.6f + 0.4f * FMath::Min(Size, 1.75f));
				Smoke.Seed = Random.FRand();
				Particles.Add(Smoke);
			}
		}
	}
}

void UFireSubsystem::MoveParticles(float Delta)
{
	const UWindSubsystem* WindSource = GetWorld() ? GetWorld()->GetSubsystem<UWindSubsystem>() : nullptr;
	const float Wind = WindSource ? WindSource->GetStrength() : (Bridge.IsValid() && Bridge->GetSim() ? static_cast<float>(Bridge->GetSim()->weather().wind()) : 1.0f);
	const FVector WindDir = WindSource ? WindSource->GetDirection() : FVector(0.0, 1.0, 0.0);
	for (int32 Index = Particles.Num() - 1; Index >= 0; --Index)
	{
		FParticle& P = Particles[Index];
		P.Age += Delta;
		if (P.Age >= P.Life)
		{
			Particles.RemoveAtSwap(Index);
			continue;
		}
		P.Position += P.Velocity * Delta;
		switch (P.Kind)
		{
			case EFireParticle::Smoke:
			{
				// Carried downwind, easing in (the gust passing it pushes harder).
				const float Gust = WindSource ? 1.0f + 0.8f * WindSource->GetGustAt(P.Position) : 1.0f;
				const FVector Flat(P.Velocity.X, P.Velocity.Y, 0.0);
				const FVector Push = (WindDir * (Wind * 55.0f * Gust) - Flat) * FMath::Min(1.0f, 0.5f * Delta);
				P.Velocity.X += Push.X;
				P.Velocity.Y += Push.Y;
			}
				break;
			case EFireParticle::Ember:
				P.Velocity.X += FMath::Sin((P.Age + P.Seed * 7.0f) * 6.0f) * 90.0f * Delta;
				P.Velocity.Z *= FMath::Max(0.0f, 1.0f - 0.35f * Delta);
				break;
			default:
				// A flame flickers sideways as it climbs.
				P.Position.X += FMath::Sin((P.Age + P.Seed * 5.0f) * 11.0f) * 14.0f * Delta;
				P.Position.Y += FMath::Cos((P.Age + P.Seed * 3.0f) * 9.0f) * 14.0f * Delta;
				break;
		}
	}
}

void UFireSubsystem::DrawParticles()
{
	TArray<TArray<FTransform>> ByKind;
	ByKind.SetNum(static_cast<int32>(EFireParticle::Count));
	FMemory::Memzero(KindCounts);
	for (const FParticle& P : Particles)
	{
		const float T = P.Age / P.Life;
		EFireParticle Kind = P.Kind;
		FTransform Transform;
		switch (P.Kind)
		{
			case EFireParticle::Smoke:
			{
				// Grows as it climbs, thins away (shrinks) over the last third.
				const float Scale = P.SizeCm / 10.0f * (0.6f + 1.4f * T) * (T > 0.65f ? (1.0f - T) / 0.35f : 1.0f);
				Transform = FTransform(FRotator::ZeroRotator, P.Position, FVector(FMath::Max(Scale, 0.01f)));
				break;
			}
			case EFireParticle::Ember:
			{
				// Winks out: flickers and shrinks.
				const float Flicker = 0.6f + 0.4f * FMath::Sin((P.Age * 25.0f) + P.Seed * 40.0f);
				const float Scale = P.SizeCm / 2.0f * Flicker * (1.0f - T * T);
				Transform = FTransform(FRotator(P.Age * 300.0f, P.Age * 450.0f, 0.0f), P.Position, FVector(FMath::Max(Scale, 0.01f)));
				break;
			}
			default:
			{
				// Yellow at the base, orange, then red at the tip; narrower and shorter as it rises.
				Kind = T < 0.28f ? EFireParticle::FlameCore : (T < 0.62f ? EFireParticle::FlameMid : EFireParticle::FlameTip);
				const float Scale = P.SizeCm / 20.0f * FMath::Pow(1.0f - T, 0.75f);
				Transform = FTransform(FRotator(0.0f, P.Seed * 360.0f, 0.0f), P.Position, FVector(FMath::Max(Scale, 0.01f)));
				break;
			}
		}
		ByKind[static_cast<int32>(Kind)].Add(Transform);
		++KindCounts[static_cast<int32>(Kind)];
	}
	for (int32 Kind = 0; Kind < ByKind.Num(); ++Kind)
	{
		if (UInstancedStaticMeshComponent* Component = ParticleInstances.IsValidIndex(Kind) ? ParticleInstances[Kind].Get() : nullptr)
		{
			if (Component->GetInstanceCount() > 0 || !ByKind[Kind].IsEmpty())
			{
				Component->ClearInstances();
				if (!ByKind[Kind].IsEmpty())
				{
					Component->AddInstances(ByKind[Kind], false, true);
				}
			}
		}
	}
}

// ---------------------------------------------------------------------------
// Lights.

void UFireSubsystem::UpdateLights(const colony::Sim& Sim, const USimSubsystem& Source, float Delta)
{
	(void)Sim;
	struct FCandidate
	{
		uint64 Key = 0;  // the same lamp, fire or pawn every frame
		FFireLightSlot Slot;
		double Distance = 0.0;
	};
	TArray<FCandidate> Candidates;
	const double Time = GetWorld()->GetTimeSeconds();
	const float Scale = GFireLampIntensity.GetValueOnGameThread();
	APlayerCameraManager* CameraManager = UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0);
	const FVector Camera = CameraManager ? CameraManager->GetCameraLocation() : FVector::ZeroVector;

	const ULampSubsystem* LampSystem = GetWorld()->GetSubsystem<ULampSubsystem>();
	const float Dusk = LampSystem ? LampSystem->GetNight() : 1.0f;
	const USkySubsystem* SkyNow = GetWorld()->GetSubsystem<USkySubsystem>();
	const float RoofBoost = SkyNow ? SkyNow->GetLampBoost() : 1.0f;
	for (const FLamp& Lamp : Lamps)
	{
		const float Burns = Lamp.bDuskOnly ? Dusk : 1.0f;
		if (Burns < 0.02f)
		{
			continue;  // by day it would only light what the sun lights
		}
		FCandidate Candidate;
		Candidate.Key = Lamp.Key;
		Candidate.Slot.Kind = EFireLightKind::Lamp;
		Candidate.Slot.Position = Lamp.Position;
		Candidate.Slot.Color = Lamp.Color;
		Candidate.Slot.RadiusCm = Lamp.RadiusCm;
		Candidate.Slot.Intensity = FireLampCandelas * Lamp.Glow * Scale * Burns * (Lamp.bUnderRoof ? RoofBoost : 1.0f) * (Lamp.bFlicker ? FireNoise(static_cast<float>(Time), Lamp.Seed) : 1.0f);
		Candidate.Distance = FVector::Dist(Lamp.Position, Camera);
		Candidates.Add(Candidate);
	}

	// Fires: one light for each block of FireLightBlockM metres, at the middle of its flames.
	struct FBlock
	{
		FVector Sum = FVector::ZeroVector;
		float Size = 0.0f;
	};
	TMap<int64, FBlock> Blocks;
	for (const TPair<int32, FFireCell>& Pair : FireCells)
	{
		if (Pair.Value.Shown < 0.03f)
		{
			continue;
		}
		const int64 BX = FMath::FloorToInt64(Pair.Value.Position.X / (FireLightBlockM * 100.0));
		const int64 BY = FMath::FloorToInt64(Pair.Value.Position.Y / (FireLightBlockM * 100.0));
		FBlock& Block = Blocks.FindOrAdd(BX * 1000003LL + BY);
		Block.Sum += Pair.Value.Position * Pair.Value.Shown;
		Block.Size += Pair.Value.Shown;
	}
	for (const TPair<int64, FBlock>& Pair : Blocks)
	{
		FCandidate Candidate;
		Candidate.Key = (1ULL << 60) | (static_cast<uint64>(Pair.Key) & 0x0FFFFFFFFFFFFFFFULL);
		Candidate.Slot.Kind = EFireLightKind::Fire;
		Candidate.Slot.Position = Pair.Value.Sum / Pair.Value.Size + FVector(0.0, 0.0, 60.0);
		Candidate.Slot.Color = FLinearColor(1.0f, 0.45f, 0.12f);
		Candidate.Slot.RadiusCm = FMath::Clamp(550.0f + 160.0f * FMath::Sqrt(Pair.Value.Size), 550.0f, 1500.0f);
		const float Flicker = FireNoise(static_cast<float>(Time) * 1.3f, static_cast<float>(Pair.Key & 255) / 255.0f);
		Candidate.Slot.Intensity = FMath::Min(FireCellCandelas + FireCandelasPerSize * Pair.Value.Size, FireCandelasMax) * Scale * Flicker;
		Candidate.Distance = FVector::Dist(Candidate.Slot.Position, Camera);
		Candidates.Add(Candidate);
	}
	for (const colony::ThingView& View : Source.GetCurrentSnapshot().things)
	{
		FVector Location;
		if (View.onFire && View.category == colony::ThingCategory::Pawn && Source.GetBlendedLocation(View.id, Location))
		{
			FCandidate Candidate;
			Candidate.Key = (2ULL << 60) | static_cast<uint64>(entt::to_integral(View.id));
			Candidate.Slot.Kind = EFireLightKind::Pawn;
			Candidate.Slot.Position = Location + FVector(0.0, 0.0, 100.0);
			Candidate.Slot.Color = FLinearColor(1.0f, 0.48f, 0.15f);
			Candidate.Slot.RadiusCm = 450.0f;
			Candidate.Slot.Intensity = FirePawnCandelas * Scale * FireNoise(static_cast<float>(Time) * 1.7f, static_cast<float>(entt::to_integral(View.id) & 255) / 255.0f);
			Candidate.Distance = FVector::Dist(Candidate.Slot.Position, Camera);
			Candidates.Add(Candidate);
		}
	}

	// Which of them get the real lights: each keeps its light while it has one, and they fade in and out instead of popping
	// (docs/design/big-bases.md). A light that jumped from lamp to lamp as the camera moved also made its shadows afresh.
	std::vector<colony::draw::LightWant> Wants;
	Wants.reserve(static_cast<size_t>(Candidates.Num()));
	const FLightView Seen(CameraManager);
	for (const FCandidate& Candidate : Candidates)
	{
		Wants.push_back({Candidate.Key, static_cast<float>(Candidate.Distance * 0.01), Seen.CanSee(Candidate.Slot.Position, Candidate.Slot.RadiusCm), Candidate.Slot.Kind != EFireLightKind::Pawn});
	}
	if (static_cast<int32>(LightBudget.slots().size()) != Lights.Num())
	{
		LightBudget.reset(Lights.Num());
	}
	LightBudget.update(Wants, GFireMaxLights.GetValueOnGameThread(), FireShadowLights, Delta);
	LightSlots.Reset();
	for (int32 I = 0; I < Lights.Num(); ++I)
	{
		UPointLightComponent* Light = Lights[I];
		if (!Light)
		{
			continue;
		}
		const colony::draw::LightSlot& Held = LightBudget.slots()[static_cast<size_t>(I)];
		if (Held.want < 0)
		{
			if (Light->IsVisible())
			{
				Light->SetVisibility(false);
			}
			continue;
		}
		FFireLightSlot Slot = Candidates[Held.want].Slot;
		Slot.bShadows = Held.shadows;
		Slot.bLeaving = Held.leaving;
		// Each of these does nothing when the value is the one it has.
		Light->SetWorldLocation(Slot.Position);
		Light->SetLightColor(Slot.Color);
		Light->SetIntensity(Slot.Intensity * Held.shown * Held.shown);
		Light->SetAttenuationRadius(Slot.RadiusCm);
		Light->SetCastShadows(Slot.bShadows);
		if (!Light->IsVisible())
		{
			Light->SetVisibility(true);
		}
		LightSlots.Add(Slot);
	}
}

// ---------------------------------------------------------------------------
// Burnt ground and ash: skins over the ground, chunk by chunk.

void UFireSubsystem::StartGroundCheck(const USimSubsystem& Source)
{
	const colony::Sim& Sim = *Source.GetSim();
	const colony::Snapshot& Snapshot = Source.GetCurrentSnapshot();
	const colony::Map& Map = Sim.map();
	GroundChunksX = FireChunksFor(Map.width());
	GroundChunksY = FireChunksFor(Map.height());
	if (GroundChunks.Num() != GroundChunksX * GroundChunksY)
	{
		for (FGroundChunk& Chunk : GroundChunks)
		{
			if (Chunk.Mesh)
			{
				Chunk.Mesh->DestroyComponent();
			}
		}
		GroundChunks.Reset();
		GroundChunks.SetNum(GroundChunksX * GroundChunksY);
	}
	BurntBuckets.Reset();
	BurntBuckets.SetNum(GroundChunks.Num());
	AshBuckets.Reset();
	AshBuckets.SetNum(GroundChunks.Num());
	const auto ChunkOf = [this](const colony::CellPos& Cell)
	{
		return (Cell.y / TerrainDraw::ChunkCells) * GroundChunksX + Cell.x / TerrainDraw::ChunkCells;
	};
	for (const colony::CellPos& Cell : Snapshot.burnt)
	{
		if (Map.inBounds(Cell))
		{
			BurntBuckets[ChunkOf(Cell)].Add(Cell.y * 65536 + Cell.x);
		}
	}
	const colony::DefId Ash = Sim.defs().idOf("Filth", "Ash");
	for (const colony::FilthView& Filth : Snapshot.filth)
	{
		if (Filth.def == Ash && Map.inBounds(Filth.cell))
		{
			AshBuckets[ChunkOf(Filth.cell)].Add(Filth.cell.y * 65536 + Filth.cell.x);
		}
	}
	GroundCursor = 0;
	bGroundChecking = true;
	RebuildScorchMarks(Source);
}

void UFireSubsystem::RebuildScorchMarks(const USimSubsystem& Source)
{
	if (!ScorchMarks)
	{
		return;
	}
	const colony::Snapshot& Snapshot = Source.GetCurrentSnapshot();
	const colony::Map& Map = Source.GetSim()->map();
	uint64 Hash = Snapshot.burnt.empty() ? 0 : 1469598103934665603ULL;
	for (const colony::CellPos& Cell : Snapshot.burnt)
	{
		Hash = (Hash ^ static_cast<uint64>(static_cast<uint32>(Cell.y * 65536 + Cell.x))) * 1099511628211ULL;
	}
	if (Hash == ScorchMarksHash)
	{
		return;
	}
	ScorchMarksHash = Hash;
	ScorchMarks->ClearInstances();
	TArray<FTransform> Marks;
	TArray<float> Fades;
	Marks.Reserve(static_cast<int32>(Snapshot.burnt.size()));
	for (const colony::CellPos& Cell : Snapshot.burnt)
	{
		if (!Map.inBounds(Cell) || Map.terrain(Cell.x, Cell.y) == colony::Terrain::Rock || Map.terrain(Cell.x, Cell.y) == colony::Terrain::Water)
		{
			continue;
		}
		// One soft charred mark a cell, a little off its middle, turned and sized by the cell, overlapping its
		// neighbours so a burnt patch has a ragged, natural edge and no squares.
		const uint32 H = FireHash(Cell.x * 7 + 3, Cell.y * 13 + 5);
		const float Turn = static_cast<float>(H & 1023u) / 1023.0f * 2.0f * PI;
		const float OffX = (static_cast<float>((H >> 10) & 255u) / 255.0f - 0.5f) * 0.5f;
		const float OffY = (static_cast<float>((H >> 18) & 255u) / 255.0f - 0.5f) * 0.5f;
		const float Size = 1.5f + 0.9f * static_cast<float>((H >> 26) & 63u) / 63.0f;
		const FVector At = Source.SimToWorld(Cell.x + 0.5f + OffX, Cell.y + 0.5f + OffY, Cell.level) + FVector(0.0, 0.0, 3.0 + 0.02 * ((H >> 4) & 63u));
		Marks.Add(FTransform(FRotator(0.0, FMath::RadiansToDegrees(Turn), 0.0), At, FVector(Size, Size, 1.0f)));
		Fades.Add(0.55f + 0.3f * static_cast<float>((H >> 7) & 63u) / 63.0f);
	}
	if (Marks.IsEmpty())
	{
		return;
	}
	ScorchMarks->AddInstances(Marks, false, true);
	for (int32 I = 0; I < Fades.Num(); ++I)
	{
		ScorchMarks->SetCustomDataValue(I, 0, Fades[I], false);
		ScorchMarks->SetCustomDataValue(I, 1, 1000.0f, false);
	}
	ScorchMarks->MarkRenderStateDirty();
}

bool UFireSubsystem::BuildGroundChunk(const USimSubsystem& Source, int32 ChunkX, int32 ChunkY)
{
	const int32 Index = ChunkY * GroundChunksX + ChunkX;
	FGroundChunk& Chunk = GroundChunks[Index];
	const TArray<int32>& Burnt = BurntBuckets[Index];
	const TArray<int32>& Ash = AshBuckets[Index];
	const auto Signature = [](const TArray<int32>& Cells)
	{
		uint64 Hash = Cells.IsEmpty() ? 0 : 1469598103934665603ULL;
		for (const int32 Cell : Cells)
		{
			Hash = (Hash ^ static_cast<uint64>(static_cast<uint32>(Cell))) * 1099511628211ULL;
		}
		return Hash;
	};
	const uint64 BurntHash = Signature(Burnt);
	const uint64 AshHash = Signature(Ash);
	if (BurntHash == Chunk.BurntHash && AshHash == Chunk.AshHash)
	{
		return false;
	}
	const double Start = FPlatformTime::Seconds();
	Chunk.BurntHash = BurntHash;
	Chunk.AshHash = AshHash;
	BurntDrawn += Burnt.Num() - Chunk.Burnt;
	AshDrawn += Ash.Num() - Chunk.Ash;
	Chunk.Burnt = Burnt.Num();
	Chunk.Ash = Ash.Num();

	const colony::Map& Map = Source.GetSim()->map();
	// A point on the ground as it is drawn.
	const auto OnGround = [&Map](double PX, double PY, double Lift)
	{
		return FVector(PX * 100.0, PY * 100.0, Map.landHeight(static_cast<float>(PX), static_cast<float>(PY)) * 100.0 + Lift);
	};
	TArray<FVector> Positions;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	TArray<FColor> Colors;
	TArray<int32> Triangles;
	const auto AddTriangle3 = [&](const FVector& P, const FVector& Q, const FVector& R, const FColor& CP, const FColor& CQ, const FColor& CR)
	{
		FVector Normal = FVector::CrossProduct(R - P, Q - P).GetSafeNormal();
		if (Normal.Z < 0.0)
		{
			Normal = -Normal;
		}
		const int32 First = Positions.Num();
		Positions.Add(P);
		Positions.Add(Q);
		Positions.Add(R);
		for (int32 I = 0; I < 3; ++I)
		{
			Normals.Add(Normal);
		}
		Colors.Add(CP);
		Colors.Add(CQ);
		Colors.Add(CR);
		UVs.Add(FVector2D(P.X * 0.01, P.Y * 0.01));
		UVs.Add(FVector2D(Q.X * 0.01, Q.Y * 0.01));
		UVs.Add(FVector2D(R.X * 0.01, R.Y * 0.01));
		Triangles.Append({First, First + 1, First + 2});
	};
	const auto AddTriangle = [&](const FVector& P, const FVector& Q, const FVector& R, const FColor& Color) { AddTriangle3(P, Q, R, Color, Color, Color); };
	// The charcoal is a little lighter or darker at each corner, so the patches have no cell edges.
	const auto Shade = [](int32 CX, int32 CY)
	{
		return 0.8f + 0.45f * static_cast<float>(FireHash(CX, CY) & 255u) / 255.0f;
	};
	for (const int32 Packed : ScorchMarks ? TArray<int32>() : Burnt)
	{
		const int32 X = Packed & 0xFFFF;
		const int32 Y = Packed >> 16;
		if (Map.terrain(X, Y) == colony::Terrain::Rock || Map.terrain(X, Y) == colony::Terrain::Water)
		{
			continue;
		}
		// Split as finely as the ground ever is (docs/design/smooth-ground.md), along the same diagonals.
		constexpr int32 Pieces = 4;
		const auto Tone = [&](int32 VX, int32 VY)
		{
			const float FX = static_cast<float>(VX) / Pieces;
			const float FY = static_cast<float>(VY) / Pieces;
			return (FireBurntColor * FMath::Lerp(FMath::Lerp(Shade(X, Y), Shade(X + 1, Y), FX), FMath::Lerp(Shade(X, Y + 1), Shade(X + 1, Y + 1), FX), FY)).ToFColor(false);
		};
		for (int32 VY = 0; VY < Pieces; ++VY)
		{
			for (int32 VX = 0; VX < Pieces; ++VX)
			{
				const auto Point = [&](int32 PX, int32 PY) { return OnGround(X + static_cast<double>(PX) / Pieces, Y + static_cast<double>(PY) / Pieces, FireBurntLiftCm); };
				const FVector A = Point(VX, VY);
				const FVector B = Point(VX + 1, VY);
				const FVector C = Point(VX + 1, VY + 1);
				const FVector E = Point(VX, VY + 1);
				AddTriangle3(A, E, B, Tone(VX, VY), Tone(VX, VY + 1), Tone(VX + 1, VY));
				AddTriangle3(B, E, C, Tone(VX + 1, VY), Tone(VX, VY + 1), Tone(VX + 1, VY + 1));
			}
		}
	}
	for (const int32 Packed : Ash)
	{
		const int32 X = Packed & 0xFFFF;
		const int32 Y = Packed >> 16;
		if (Map.terrain(X, Y) == colony::Terrain::Rock || Map.terrain(X, Y) == colony::Terrain::Water)
		{
			continue;
		}
		// A grey patch a little smaller than the cell, turned and moved a little by the cell.
		const uint32 H = FireHash(X + 17, Y + 91);
		const float Yaw = static_cast<float>(H & 1023u) / 1023.0f * 2.0f * PI;
		const FVector Centre = OnGround(X + 0.5 + (static_cast<float>((H >> 10) & 255u) / 255.0f - 0.5f) * 0.2, Y + 0.5 + (static_cast<float>((H >> 18) & 255u) / 255.0f - 0.5f) * 0.2, FireAshLiftCm);
		const double Half = 20.0;
		// Lying to the slope.
		const FVector Slope = TerrainDraw::LandNormal(Map, Centre.X * 0.01, Centre.Y * 0.01);
		const FVector Axis1 = FVector::VectorPlaneProject(FVector(FMath::Cos(Yaw), FMath::Sin(Yaw), 0.0), Slope).GetSafeNormal() * Half;
		const FVector Axis2 = FVector::CrossProduct(Slope, Axis1);
		const float Variation = static_cast<float>((H >> 26) & 63u) / 63.0f;
		const FColor Color = (FireAshColor * (0.8f + 0.4f * Variation)).ToFColor(false);
		AddTriangle(Centre - Axis1 - Axis2, Centre - Axis1 + Axis2, Centre + Axis1 - Axis2, Color);
		AddTriangle(Centre + Axis1 - Axis2, Centre - Axis1 + Axis2, Centre + Axis1 + Axis2, Color);
	}

	if (!Chunk.Mesh)
	{
		Chunk.Mesh = NewObject<UProceduralMeshComponent>(Holder);
		Chunk.Mesh->bUseAsyncCooking = false;
		Chunk.Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Chunk.Mesh->SetCanEverAffectNavigation(false);
		Chunk.Mesh->SetCastShadow(false);
		Chunk.Mesh->bReceivesDecals = false;
		Chunk.Mesh->SetupAttachment(Holder->GetRootComponent());
		Chunk.Mesh->RegisterComponent();
		Chunk.Mesh->SetWorldLocation(BuiltOrigin);
	}
	if (Positions.IsEmpty())
	{
		Chunk.Mesh->ClearMeshSection(0);
	}
	else
	{
		Chunk.Mesh->CreateMeshSection(0, Positions, Triangles, Normals, UVs, Colors, TArray<FProcMeshTangent>(), false);
		if (LitMaterial)
		{
			Chunk.Mesh->SetMaterial(0, LitMaterial);
		}
	}
	++GroundChunksBuilt;
	SlowestChunkMs = FMath::Max(SlowestChunkMs, (FPlatformTime::Seconds() - Start) * 1000.0);
	return true;
}

void UFireSubsystem::CheckGround(const USimSubsystem& Source, int32 Budget)
{
	const int32 Total = GroundChunksX * GroundChunksY;
	int32 Done = 0;
	while (GroundCursor < Total && Done < Budget)
	{
		BuildGroundChunk(Source, GroundCursor % GroundChunksX, GroundCursor / GroundChunksX);
		++GroundCursor;
		++Done;
	}
	if (GroundCursor >= Total)
	{
		bGroundChecking = false;
	}
}

void UFireSubsystem::SyncGround()
{
	USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim() || !Holder)
	{
		return;
	}
	StartGroundCheck(*Source);
	CheckGround(*Source, GroundChunksX * GroundChunksY);
	const colony::Snapshot& Snapshot = Source->GetCurrentSnapshot();
	SeenBurntChanges = Snapshot.burntChanges;
	SeenFilthChanges = Snapshot.filthChanges;
}

// ---------------------------------------------------------------------------

void UFireSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("fire");
	Super::Tick(DeltaTime);
	USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim() || GFireEnable.GetValueOnGameThread() == 0)
	{
		if (Holder)
		{
			Teardown();
		}
		return;
	}
	const colony::Sim& Sim = *Source->GetSim();
	if (!Holder || BuiltGeneration != Source->GetSimGeneration() || BuiltSim != &Sim)
	{
		Teardown();
		EnsureScene();
		if (!Holder)
		{
			return;
		}
		BuiltSim = &Sim;
		BuiltGeneration = Source->GetSimGeneration();
		BuiltOrigin = Source->GetWorldOrigin();
	}
	if (Source->GetWorldOrigin() != BuiltOrigin)
	{
		BuiltOrigin = Source->GetWorldOrigin();
		for (FGroundChunk& Chunk : GroundChunks)
		{
			if (Chunk.Mesh)
			{
				Chunk.Mesh->SetWorldLocation(BuiltOrigin);
			}
		}
		// Everything else is in world coordinates and is remade from the sim.
		ResetFire();
	}

	// The lamps the sim has lit: read again when its light layer was rebuilt.
	if (Sim.lights().rebuilds() != SeenLightRebuilds)
	{
		SeenLightRebuilds = Sim.lights().rebuilds();
		ReadLamps(Sim, *Source);
	}
	SyncFires(*Source);
	const float Delta = Source->GetSpeed() > 0 ? FMath::Min(DeltaTime, 0.1f) : 0.0f;
	for (auto It = FireCells.CreateIterator(); It; ++It)
	{
		FFireCell& Cell = It.Value();
		Cell.Shown = FMath::FInterpConstantTo(Cell.Shown, Cell.Target, Delta, FireSizeRate);
		if (Cell.Shown <= 0.0f && Cell.Target <= 0.0f)
		{
			It.RemoveCurrent();
		}
	}

	APlayerCameraManager* CameraManager = UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0);
	const FVector Camera = CameraManager ? CameraManager->GetCameraLocation() : FVector::ZeroVector;
	TArray<FEmitter> Emitters;
	GatherEmitters(*Source, Emitters);
	for (TPair<int32, FTreeBurn>& Pair : Trees)
	{
		Pair.Value.bOnFire = false;
	}
	// Every fire is offered to the live 3D fire first (docs/design/live-fire.md); it takes what is in range and budget. A
	// burning tree burns as a whole tree, its flames off its own trunk and crown (sneed 2026-12-14: a burning tree was only
	// an orange glow on its bark).
	ULiveFireSubsystem* Live = GetWorld()->GetSubsystem<ULiveFireSubsystem>();
	UGameFireSubsystem* Wild = GetWorld()->GetSubsystem<UGameFireSubsystem>();
	Wild = Wild && Wild->IsOn() ? Wild : nullptr;
	if (Wild)
	{
		Wild->ShowBurnt();
	}
	if (ScorchMarks && ScorchMarks->IsVisible() == (Wild != nullptr))
	{
		ScorchMarks->SetVisibility(!Wild);
	}
	for (FEmitter& Emitter : Emitters)
	{
		const FEmitter Said = Emitter;
		const bool bTree = BurnTree(*Source, Emitter);
		if (Wild && Emitter.Thing != 0)
		{
			// Whoever burns: the kit's flames cling to them; a few embers fly from here.
			Wild->AddBody(Emitter.Thing, Emitter.Size);
			Emitter.bLive = true;
			continue;
		}
		if (Wild)
		{
			BurnWild(*Wild, *Source, Said, bTree);
			if (!bTree)
			{
				// Its flames, smoke and embers are the kit's; a lamp keeps its few embers from here.
				Emitter.bLive = true;
				Emitter.Size = Emitter.CellIndex >= 0 ? 0.0f : Emitter.Size;
				continue;
			}
		}
		if (bTree)
		{
			continue;
		}
		if (Live && Live->IsOn())
		{
			AActor* Body = Emitter.Body.Get();
			Emitter.bLive = Body ? Live->AddBodyFire(Body, Emitter.AttachTo.Get(), Emitter.Socket, Emitter.Position, Emitter.bLying)
				: Live->AddGroundFire(Emitter.Position, Emitter.SpreadCm, Emitter.Size * Emitter.Scale);
		}
	}
	UpdateTrees(*Source, Delta);
	Emit(Emitters, Delta, Camera);
	MoveParticles(Delta);
	DrawParticles();
	UpdateLights(Sim, *Source, Delta);

	// The burnt ground and ash: looked at again, a few chunks a frame, when the sim's lists changed.
	const colony::Snapshot& Snapshot = Source->GetCurrentSnapshot();
	if (Snapshot.burntChanges != SeenBurntChanges || Snapshot.filthChanges != SeenFilthChanges)
	{
		SeenBurntChanges = Snapshot.burntChanges;
		SeenFilthChanges = Snapshot.filthChanges;
		StartGroundCheck(*Source);
	}
	if (bGroundChecking)
	{
		CheckGround(*Source, 12);
	}
}
