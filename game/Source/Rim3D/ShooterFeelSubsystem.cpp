#include "ShooterFeelSubsystem.h"
#include "BlastFxSubsystem.h"
#include "FrameCost.h"
#include "KeyBindings.h"
#include "LooseSubsystem.h"
#include "MartialSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Misc/ConfigCacheIni.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/BodySetup.h"
#include "PhysicsEngine/BoxElem.h"
#include "PhysicsEngine/SphereElem.h"
#include "SlowTime.h"
#include "StaticMeshAttributes.h"

#include <imgui.h>

#include "ProtagonistPawn.h"
#include "RocketShape.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"
#include "VisualMesh.h"

#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

DEFINE_LOG_CATEGORY_STATIC(LogShooterFeel, Log, All);

namespace
{
	TAutoConsoleVariable<float> GFeelShake(
		TEXT("Feel.Shake"), 1.0f, TEXT("How much the camera shakes from shots, hits and blasts: 0 none, 1 normal, 2 double."), ECVF_Default);
	TAutoConsoleVariable<float> GFeelBlur(
		TEXT("Feel.Blur"), 1.0f, TEXT("How much motion blur there is, with the extra pulses near blasts and in rolls: 0 none, 1 normal."), ECVF_Default);
	TAutoConsoleVariable<int32> GFeelMoveBlur(
		TEXT("Feel.MoveBlur"), 1, TEXT("Speed blur in the very fast moves (dash, leap, whirlwind, steel wind strike): 0 off, 1 on."), ECVF_Default);
	TAutoConsoleVariable<float> GFeelKick(
		TEXT("Feel.Kick"), 1.0f, TEXT("How far the gun's kick lifts the view: 0 not at all, 1 as far as the sim's kick, 2 double. The shots go where the crosshair was."), ECVF_Default);
	TAutoConsoleVariable<int32> GFeelAimView(
		TEXT("Feel.AimView"), 0, TEXT("Holding aim (right mouse button with a gun): 0 over the shoulder, 1 first person."), ECVF_Default);
	TAutoConsoleVariable<float> GFeelAimFov(
		TEXT("Feel.AimFov"), 62.0f, TEXT("The field of view of the aimed view (the normal one is 80)."), ECVF_Default);
	TAutoConsoleVariable<int32> GFeelDebris(
		TEXT("Feel.Debris"), 1, TEXT("1 throws debris from blasts (Chaos rigid bodies, for a few seconds), 0 none."), ECVF_Default);

	const TCHAR* const FeelSolidMaterialPath = TEXT("/Engine/EngineDebugMaterials/VertexColorMaterial.VertexColorMaterial");
	const TCHAR* const FeelCubePath = TEXT("/Engine/BasicShapes/Cube.Cube");
	const TCHAR* const FeelConfigSection = TEXT("Rim3DFeel");

	// The settings file keeps the sliders.
	constexpr int32 FeelMaxParticles = 1200;
	constexpr int32 FeelMaxDebris = 140;
	constexpr float FeelDebrisSeconds = 5.0f;
	// How long a blast's invisible floor stays (a little after its last piece).
	constexpr float FeelFloorSeconds = FeelDebrisSeconds + 0.5f;
	constexpr float FeelFloorSize = 30.0f;
	constexpr float FeelFloorThickness = 0.5f;
	constexpr int32 FeelFlashLights = 3;

	// A shot's shake in degrees, and more for a heavier kick.
	constexpr float FeelShotShake = 0.22f;
	constexpr float FeelShotShakePerKick = 0.07f;
	constexpr float FeelHitShake = 1.1f;
	constexpr float FeelKnockShake = 3.5f;
	// A blast of radius 1 m shakes this much at its edge, falling off to nothing at this many radii plus 30 m.
	constexpr float FeelBlastShake = 5.5f;
	constexpr float FeelBlastReachMetres = 30.0f;

	float FeelSmooth(float Value)
	{
		const float T = FMath::Clamp(Value, 0.0f, 1.0f);
		return T * T * (3.0f - 2.0f * T);
	}

	FVector FeelSimToWorld(const USimSubsystem& Source, float X, float Y, float Z)
	{
		return Source.GetWorldOrigin() + FVector(X * 100.0, Y * 100.0, Z * 100.0);
	}
}

float UShooterFeelSubsystem::GetShakeScale() { return FMath::Clamp(GFeelShake.GetValueOnGameThread(), 0.0f, 3.0f); }
bool UShooterFeelSubsystem::IsMoveBlurOn() { return GFeelMoveBlur.GetValueOnGameThread() != 0; }
float UShooterFeelSubsystem::GetBlurScale() { return FMath::Clamp(GFeelBlur.GetValueOnGameThread(), 0.0f, 2.0f); }
float UShooterFeelSubsystem::GetKickScale() { return FMath::Clamp(GFeelKick.GetValueOnGameThread(), 0.0f, 3.0f); }
// Third person only (sneed 2026-11-22): aiming never goes to first person, whatever an old Feel.AimView setting says.
bool UShooterFeelSubsystem::IsAimFirstPerson() { return false; }
float UShooterFeelSubsystem::GetAimFov() { return FMath::Clamp(GFeelAimFov.GetValueOnGameThread(), 30.0f, 90.0f); }

bool UShooterFeelSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UShooterFeelSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UShooterFeelSubsystem, STATGROUP_Tickables);
}

void UShooterFeelSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USimSubsystem* Source = Collection.InitializeDependency<USimSubsystem>())
	{
		Bridge = Source;
		EventHandle = Source->OnSimEvent.AddUObject(this, &UShooterFeelSubsystem::OnSimEvent);
	}
	Collection.InitializeDependency<UProtagonistSubsystem>();
	// The sliders as they were left.
	struct FSetting { const TCHAR* Key; TAutoConsoleVariable<float>* Var; };
	for (const FSetting& Setting : {FSetting{TEXT("Shake"), &GFeelShake}, FSetting{TEXT("Blur"), &GFeelBlur}, FSetting{TEXT("Kick"), &GFeelKick}, FSetting{TEXT("AimFov"), &GFeelAimFov}})
	{
		float Value = 0.0f;
		if (GConfig && GConfig->GetFloat(FeelConfigSection, Setting.Key, Value, GGameUserSettingsIni))
		{
			Setting.Var->AsVariable()->Set(Value, ECVF_SetByCode);
		}
	}
	int32 SavedMoveBlur = 1;
	if (GConfig && GConfig->GetInt(FeelConfigSection, TEXT("MoveBlur"), SavedMoveBlur, GGameUserSettingsIni))
	{
		GFeelMoveBlur.AsVariable()->Set(SavedMoveBlur, ECVF_SetByCode);
	}
	int32 AimView = 0;
	if (GConfig && GConfig->GetInt(FeelConfigSection, TEXT("AimView"), AimView, GGameUserSettingsIni))
	{
		GFeelAimView.AsVariable()->Set(AimView, ECVF_SetByCode);
	}
}

void UShooterFeelSubsystem::Deinitialize()
{
	if (USimSubsystem* Source = Bridge.Get())
	{
		Source->OnSimEvent.Remove(EventHandle);
	}
	Teardown();
	Super::Deinitialize();
}

void UShooterFeelSubsystem::SaveSettings()
{
	if (!GConfig)
	{
		return;
	}
	GConfig->SetFloat(FeelConfigSection, TEXT("Shake"), GFeelShake.GetValueOnGameThread(), GGameUserSettingsIni);
	GConfig->SetFloat(FeelConfigSection, TEXT("Blur"), GFeelBlur.GetValueOnGameThread(), GGameUserSettingsIni);
	GConfig->SetFloat(FeelConfigSection, TEXT("Kick"), GFeelKick.GetValueOnGameThread(), GGameUserSettingsIni);
	GConfig->SetFloat(FeelConfigSection, TEXT("AimFov"), GFeelAimFov.GetValueOnGameThread(), GGameUserSettingsIni);
	GConfig->SetInt(FeelConfigSection, TEXT("MoveBlur"), GFeelMoveBlur.GetValueOnGameThread(), GGameUserSettingsIni);
	GConfig->SetInt(FeelConfigSection, TEXT("AimView"), GFeelAimView.GetValueOnGameThread(), GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void UShooterFeelSubsystem::Teardown()
{
	for (FFeelDebris& Piece : Debris)
	{
		if (Piece.Piece.IsValid())
		{
			Piece.Piece->DestroyComponent();
		}
	}
	Debris.Reset();
	for (UStaticMeshComponent* Floor : Floors)
	{
		if (Floor)
		{
			Floor->DestroyComponent();
		}
	}
	Floors.Reset();
	FloorAges.Reset();
	if (Holder)
	{
		Holder->Destroy();
		Holder = nullptr;
	}
	ParticleInstances.Reset();
	RocketInstances = nullptr;
	ModelInstances.Reset();
	FlashLights.Reset();
	KeepMeshes.Reset();
	ChunkMeshes.Reset();
	BlastsThisStep.Reset();
	Particles.Reset();
}

colony::Entity UShooterFeelSubsystem::ControlledPawn() const
{
	const UProtagonistSubsystem* Protagonist = GetWorld() ? GetWorld()->GetSubsystem<UProtagonistSubsystem>() : nullptr;
	return Protagonist && Protagonist->IsDirectMode() ? Protagonist->GetControlled() : colony::kNoEntity;
}

// ---------------------------------------------------------------------------
// The scene (made when it is first needed).

UStaticMesh* UShooterFeelSubsystem::MakeSolid(int32 Shape, float X, float Y, float Z, const FLinearColor& Color)
{
	VisualMesh::FPart Part;
	Part.Shape = static_cast<VisualMesh::EShape>(Shape);
	Part.Size = FVector3f(X, Y, Z);
	Part.Color = Color;
	TArray<VisualMesh::FPart> Parts;
	Parts.Add(Part);
	UStaticMesh* Mesh = VisualMesh::MakeMesh(this, SolidMaterial, Parts, VisualMesh::EPartSet::All, nullptr, false);
	if (Mesh)
	{
		KeepMeshes.Add(Mesh);
	}
	return Mesh;
}

UStaticMesh* UShooterFeelSubsystem::MakeClod(int32 Seed, const FLinearColor& Color, float Lumpiness)
{
	// An icosahedron split twice (320 triangles), pushed in and out by noise and squashed a little, smooth shaded. sneed
	// 2026-11-22: the old 10 cm cubes read as "basic ultra low poly".
	const float Golden = (1.0f + FMath::Sqrt(5.0f)) * 0.5f;
	TArray<FVector3f> Points = {
		{-1, Golden, 0}, {1, Golden, 0}, {-1, -Golden, 0}, {1, -Golden, 0}, {0, -1, Golden}, {0, 1, Golden},
		{0, -1, -Golden}, {0, 1, -Golden}, {Golden, 0, -1}, {Golden, 0, 1}, {-Golden, 0, -1}, {-Golden, 0, 1}};
	for (FVector3f& Point : Points)
	{
		Point.Normalize();
	}
	TArray<FIntVector> Faces = {
		{0, 11, 5}, {0, 5, 1}, {0, 1, 7}, {0, 7, 10}, {0, 10, 11}, {1, 5, 9}, {5, 11, 4}, {11, 10, 2}, {10, 7, 6}, {7, 1, 8},
		{3, 9, 4}, {3, 4, 2}, {3, 2, 6}, {3, 6, 8}, {3, 8, 9}, {4, 9, 5}, {2, 4, 11}, {6, 2, 10}, {8, 6, 7}, {9, 8, 1}};
	for (int32 Split = 0; Split < 2; ++Split)
	{
		TMap<uint64, int32> Middles;
		const auto Middle = [&Points, &Middles](int32 A, int32 B)
		{
			const uint64 Key = (static_cast<uint64>(FMath::Min(A, B)) << 32) | static_cast<uint64>(FMath::Max(A, B));
			if (const int32* Found = Middles.Find(Key))
			{
				return *Found;
			}
			const int32 Index = Points.Add(((Points[A] + Points[B]) * 0.5f).GetSafeNormal());
			Middles.Add(Key, Index);
			return Index;
		};
		TArray<FIntVector> Finer;
		for (const FIntVector& Face : Faces)
		{
			const int32 AB = Middle(Face.X, Face.Y);
			const int32 BC = Middle(Face.Y, Face.Z);
			const int32 CA = Middle(Face.Z, Face.X);
			Finer.Add({Face.X, AB, CA});
			Finer.Add({Face.Y, BC, AB});
			Finer.Add({Face.Z, CA, BC});
			Finer.Add({AB, BC, CA});
		}
		Faces = MoveTemp(Finer);
	}
	// Lumps: two scales of noise, then squashed so it lies flatter than a ball; 5 cm radius before the pieces are scaled.
	const FVector3f Offset(Seed * 7.31f, Seed * 3.17f, Seed * 5.53f);
	TArray<float> Shade;
	Shade.SetNum(Points.Num());
	for (int32 I = 0; I < Points.Num(); ++I)
	{
		const FVector3f N = Points[I];
		const float Big = FMath::PerlinNoise3D(FVector(N * 1.3f + Offset));
		const float Small = FMath::PerlinNoise3D(FVector(N * 3.7f + Offset * 1.7f));
		const float Radius = 5.0f * (1.0f + Lumpiness * (0.45f * Big + 0.18f * Small));
		Points[I] = FVector3f(N.X * Radius * 1.1f, N.Y * Radius * 0.95f, N.Z * Radius * 0.75f);
		// Mottled: darker in the hollows, lighter grit here and there.
		Shade[I] = FMath::Clamp(0.85f + 0.35f * Big + 0.3f * FMath::PerlinNoise3D(FVector(N * 9.0f + Offset * 2.3f)), 0.45f, 1.35f);
	}
	TArray<FVector3f> Normals;
	Normals.SetNumZeroed(Points.Num());
	for (const FIntVector& Face : Faces)
	{
		const FVector3f Normal = FVector3f::CrossProduct(Points[Face.Z] - Points[Face.X], Points[Face.Y] - Points[Face.X]);
		Normals[Face.X] += Normal;
		Normals[Face.Y] += Normal;
		Normals[Face.Z] += Normal;
	}
	FMeshDescription Description;
	FStaticMeshAttributes Attributes(Description);
	Attributes.Register();
	const FPolygonGroupID Group = Description.CreatePolygonGroup();
	Attributes.GetPolygonGroupMaterialSlotNames()[Group] = FName(TEXT("Clod"));
	TArray<FVertexID> Vertices;
	for (const FVector3f& Point : Points)
	{
		const FVertexID Vertex = Description.CreateVertex();
		Attributes.GetVertexPositions()[Vertex] = Point;
		Vertices.Add(Vertex);
	}
	for (const FIntVector& Face : Faces)
	{
		TArray<FVertexInstanceID> Corners;
		for (const int32 Index : {Face.X, Face.Y, Face.Z})
		{
			const FVertexInstanceID Instance = Description.CreateVertexInstance(Vertices[Index]);
			const FVector3f Normal = Normals[Index].GetSafeNormal();
			Attributes.GetVertexInstanceNormals()[Instance] = Normal;
			Attributes.GetVertexInstanceTangents()[Instance] = FVector3f::CrossProduct(Normal, FVector3f::UpVector).GetSafeNormal(UE_SMALL_NUMBER, FVector3f::ForwardVector);
			Attributes.GetVertexInstanceBinormalSigns()[Instance] = 1.0f;
			Attributes.GetVertexInstanceColors()[Instance] = FVector4f(Color.R * Shade[Index], Color.G * Shade[Index], Color.B * Shade[Index], 1.0f);
			Attributes.GetVertexInstanceUVs().Set(Instance, 0, FVector2f(0.0f, 0.0f));
			Corners.Add(Instance);
		}
		Description.CreateTriangle(Group, Corners);
	}
	UStaticMesh* Mesh = NewObject<UStaticMesh>(this, NAME_None, RF_Transient);
	Mesh->GetStaticMaterials().Add(FStaticMaterial(SolidMaterial, FName(TEXT("Clod"))));
	UStaticMesh::FBuildMeshDescriptionsParams Params;
	Params.bBuildSimpleCollision = false;
	Params.bFastBuild = true;
	Params.bMarkPackageDirty = false;
	Params.bCommitMeshDescription = false;
	Mesh->BuildFromMeshDescriptions({&Description}, Params);
	// A mesh made at run time has no collision: a sphere to be a rigid body with (it rolls and settles like a clod).
	if (!Mesh->GetBodySetup())
	{
		Mesh->CreateBodySetup();
	}
	if (UBodySetup* Setup = Mesh->GetBodySetup())
	{
		Setup->RemoveSimpleCollision();
		Setup->AggGeom.SphereElems.Add(FKSphereElem(4.2f));
		Setup->CollisionTraceFlag = CTF_UseSimpleAsComplex;
		Setup->InvalidatePhysicsData();
		Setup->CreatePhysicsMeshes();
	}
	KeepMeshes.Add(Mesh);
	return Mesh;
}

UStaticMesh* UShooterFeelSubsystem::MakeRocket()
{
	const rocketshape::Shape Shape = rocketshape::makeRocket();
	// Smooth normals from the faces round each point (the seams in the shape keep the colour bands and the fins hard edged).
	TArray<FVector3f> Normals;
	Normals.SetNumZeroed(static_cast<int32>(Shape.points.size()));
	const auto Point = [&Shape](int32 I) { return FVector3f(Shape.points[I].x, Shape.points[I].y, Shape.points[I].z); };
	for (size_t T = 0; T + 2 < Shape.triangles.size(); T += 3)
	{
		const int32 A = Shape.triangles[T], B = Shape.triangles[T + 1], C = Shape.triangles[T + 2];
		const FVector3f Normal = FVector3f::CrossProduct(Point(C) - Point(A), Point(B) - Point(A));
		Normals[A] += Normal;
		Normals[B] += Normal;
		Normals[C] += Normal;
	}
	FMeshDescription Description;
	FStaticMeshAttributes Attributes(Description);
	Attributes.Register();
	const FPolygonGroupID Group = Description.CreatePolygonGroup();
	Attributes.GetPolygonGroupMaterialSlotNames()[Group] = FName(TEXT("Rocket"));
	TArray<FVertexID> Vertices;
	for (int32 I = 0; I < static_cast<int32>(Shape.points.size()); ++I)
	{
		const FVertexID Vertex = Description.CreateVertex();
		Attributes.GetVertexPositions()[Vertex] = Point(I);
		Vertices.Add(Vertex);
	}
	for (size_t T = 0; T + 2 < Shape.triangles.size(); T += 3)
	{
		TArray<FVertexInstanceID> Corners;
		for (int32 K = 0; K < 3; ++K)
		{
			const int32 Index = Shape.triangles[T + K];
			const FVertexInstanceID Instance = Description.CreateVertexInstance(Vertices[Index]);
			const FVector3f Normal = Normals[Index].GetSafeNormal(UE_SMALL_NUMBER, FVector3f::UpVector);
			Attributes.GetVertexInstanceNormals()[Instance] = Normal;
			Attributes.GetVertexInstanceTangents()[Instance] = FVector3f::CrossProduct(Normal, FVector3f::UpVector).GetSafeNormal(UE_SMALL_NUMBER, FVector3f::ForwardVector);
			Attributes.GetVertexInstanceBinormalSigns()[Instance] = 1.0f;
			const rocketshape::Col& Colour = Shape.colours[Index];
			Attributes.GetVertexInstanceColors()[Instance] = FVector4f(Colour.r, Colour.g, Colour.b, 1.0f);
			Attributes.GetVertexInstanceUVs().Set(Instance, 0, FVector2f(0.0f, 0.0f));
			Corners.Add(Instance);
		}
		Description.CreateTriangle(Group, Corners);
	}
	UStaticMesh* Mesh = NewObject<UStaticMesh>(this, NAME_None, RF_Transient);
	Mesh->GetStaticMaterials().Add(FStaticMaterial(SolidMaterial, FName(TEXT("Rocket"))));
	UStaticMesh::FBuildMeshDescriptionsParams Params;
	Params.bBuildSimpleCollision = false;
	Params.bFastBuild = true;
	Params.bMarkPackageDirty = false;
	Params.bCommitMeshDescription = false;
	Mesh->BuildFromMeshDescriptions({&Description}, Params);
	KeepMeshes.Add(Mesh);
	return Mesh;
}

UInstancedStaticMeshComponent* UShooterFeelSubsystem::FindProjectileModel(const std::string& Path)
{
	if (Path.empty() || !Holder)
	{
		return nullptr;
	}
	const FString Key(UTF8_TO_TCHAR(Path.c_str()));
	if (const TObjectPtr<UInstancedStaticMeshComponent>* Known = ModelInstances.Find(Key))
	{
		return Known->Get();
	}
	UInstancedStaticMeshComponent* Component = nullptr;
	if (UStaticMesh* Model = LoadObject<UStaticMesh>(nullptr, *Key, nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		Component = MakeInstanced(Model);
		Component->SetCastShadow(true);
	}
	else
	{
		UE_LOG(LogShooterFeel, Warning, TEXT("No projectile model %s (run the GunArt commandlet); the plain shape stands in"), *Key);
	}
	ModelInstances.Add(Key, Component);
	return Component;
}

UInstancedStaticMeshComponent* UShooterFeelSubsystem::MakeInstanced(UStaticMesh* Mesh)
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

void UShooterFeelSubsystem::EnsureScene()
{
	if (Holder || !GetWorld())
	{
		return;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("FeelRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
#if WITH_EDITOR
	Holder->SetActorLabel(TEXT("ShooterFeel"));
#endif
	SolidMaterial = LoadObject<UMaterialInterface>(nullptr, FeelSolidMaterialPath);
	CubeMesh = LoadObject<UStaticMesh>(nullptr, FeelCubePath);
	if (!SolidMaterial)
	{
		UE_LOG(LogShooterFeel, Error, TEXT("Could not load %s; blasts cannot be drawn"), FeelSolidMaterialPath);
		return;
	}
	const int32 Sphere = static_cast<int32>(VisualMesh::EShape::Sphere);
	const int32 Box = static_cast<int32>(VisualMesh::EShape::Box);
	ParticleInstances.Reset();
	ParticleInstances.Add(MakeInstanced(MakeSolid(Sphere, 10.0f, 10.0f, 20.0f, FLinearColor(1.0f, 0.7f, 0.2f))));    // FireCore
	ParticleInstances.Add(MakeInstanced(MakeSolid(Sphere, 10.0f, 10.0f, 20.0f, FLinearColor(0.9f, 0.25f, 0.03f))));  // FireOuter
	ParticleInstances.Add(MakeInstanced(MakeSolid(Sphere, 10.0f, 10.0f, 20.0f, FLinearColor(0.012f, 0.012f, 0.013f))));  // Smoke
	ParticleInstances.Add(MakeInstanced(MakeSolid(Box, 2.0f, 2.0f, 2.0f, FLinearColor(1.0f, 0.62f, 0.15f))));        // Spark
	ParticleInstances.Add(MakeInstanced(MakeSolid(Sphere, 10.0f, 10.0f, 20.0f, FLinearColor(0.16f, 0.12f, 0.08f))));  // Dust
	ParticleInstances.Add(MakeInstanced(MakeSolid(Sphere, 4.0f, 4.0f, 8.0f, FLinearColor(0.07f, 0.09f, 0.04f))));     // Grenade
	if (UStaticMesh* Rocket = MakeRocket())
	{
		RocketInstances = MakeInstanced(Rocket);
		RocketInstances->SetCastShadow(true);
	}
	// Debris: lumpy clods of dark and brown soil and a few grey stones (several shapes each).
	DebrisMeshes.Reset();
	int32 ClodSeed = 1;
	for (const FLinearColor& Colour : {FLinearColor(0.07f, 0.055f, 0.04f), FLinearColor(0.15f, 0.11f, 0.07f), FLinearColor(0.2f, 0.19f, 0.17f)})
	{
		const bool bStone = Colour.B > 0.16f;
		for (int32 Shape = 0; Shape < (bStone ? 2 : 4); ++Shape)
		{
			if (UStaticMesh* DebrisMesh = MakeClod(ClodSeed++, Colour, bStone ? 0.6f : 1.0f))
			{
				DebrisMeshes.Add(DebrisMesh);
			}
		}
	}

	FlashLights.Reset();
	for (int32 I = 0; I < FeelFlashLights; ++I)
	{
		UPointLightComponent* Light = NewObject<UPointLightComponent>(Holder);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetIntensity(0.0f);
		Light->SetLightColor(FLinearColor(1.0f, 0.75f, 0.42f));
		Light->SetAttenuationRadius(2500.0f);
		Light->SetSourceRadius(40.0f);
		Light->SetCastShadows(false);
		Light->SetupAttachment(Root);
		Light->RegisterComponent();
		Light->SetVisibility(false);
		FlashLights.Add(Light);
	}
}

// ---------------------------------------------------------------------------
// The sim's events.

void UShooterFeelSubsystem::AddShake(float Degrees, float Seconds, float Frequency)
{
	if (Degrees <= 0.0f || Seconds <= 0.0f)
	{
		return;
	}
	FShake Shake;
	Shake.Degrees = Degrees;
	Shake.Duration = Seconds;
	Shake.Frequency = Frequency;
	Shake.Seed = Random.FRand() * 100.0f;
	if (Shakes.Num() >= 24)
	{
		Shakes.RemoveAt(0);
	}
	Shakes.Add(Shake);
}

void UShooterFeelSubsystem::OnSimEvent(const colony::Event& Event)
{
	const colony::Entity Me = ControlledPawn();
	switch (Event.type)
	{
		case colony::EventType::ShotFired:
		{
			if (Me != colony::kNoEntity && Event.thing == Me)
			{
				++ShotsFelt;
				float FirstKick = 1.0f;
				if (const USimSubsystem* Source = Bridge.Get(); Source && Source->GetDefs() && Event.def.valid())
				{
					FirstKick = static_cast<float>(Source->GetDefs()->get(Event.def).number("recoilKicks.0.up", 1.0));
				}
				// Sustained fire (sneed 2026-12-08, the minigun's view flicking): each quick shot shakes less, down to a
				// third for a shot a twentieth of a second after the last, so the overlapping shakes rumble, not jolt.
				const float FeltNow = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
				const float FeltGap = LastShotFeltAt >= 0.0f ? FeltNow - LastShotFeltAt : 1.0f;
				LastShotFeltAt = FeltNow;
				const float FeltShare = FMath::Clamp(FeltGap / 0.25f, 0.33f, 1.0f);
				AddShake((FeelShotShake + FeelShotShakePerKick * FirstKick) * FeltShare, 0.13f, 31.0f);
			}
			break;
		}
		case colony::EventType::PawnInjured:
		case colony::EventType::PawnPartLost:
			if (Me != colony::kNoEntity && Event.thing == Me)
			{
				++HitsFelt;
				AddShake(FeelHitShake, 0.3f, 24.0f);
				VignettePulse = FMath::Max(VignettePulse, 0.45f);
			}
			break;
		case colony::EventType::PawnKnockedDown:
			if (Me != colony::kNoEntity && Event.thing == Me)
			{
				AddShake(FeelKnockShake, 0.9f, 15.0f);
				VignettePulse = FMath::Max(VignettePulse, 0.7f);
			}
			break;
		case colony::EventType::Explosion:
			OnExplosion(Event);
			break;
		case colony::EventType::ThingDespawned:
			OnBuildingGone(Event);
			break;
		default:
			break;
	}
}

void UShooterFeelSubsystem::OnExplosion(const colony::Event& Event)
{
	USimSubsystem* Source = Bridge.Get();
	if (!Source)
	{
		return;
	}
	++ExplosionsSeen;
	EnsureScene();
	const float RadiusM = FMath::Max(Event.amount, 0.5f);
	const FVector At = FeelSimToWorld(*Source, Event.x, Event.y, Event.z);
	// A smoke or tox shell only pops (docs/design/gas.md): a small thump if it is close, no debris.
	if (UBlastFxSubsystem::GasBurstKind(*Source, Event) != 0)
	{
		APlayerCameraManager* GasCamera = UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0);
		if (GasCamera && FVector::Dist(GasCamera->GetCameraLocation(), At) < 800.0)
		{
			AddShake(FeelBlastShake * 0.15f, 0.25f, 20.0f);
		}
		return;
	}
	BlastsThisStep.RemoveAll([Now = static_cast<uint64>(Source->GetSteps())](const FFeelBlastSeen& B) { return B.Step + 2 < Now; });
	BlastsThisStep.Add(FFeelBlastSeen{FVector2D(Event.x, Event.y), RadiusM, static_cast<uint64>(Source->GetSteps()), Event.cell.level});

	// The camera feels it by distance: the nearer the harder, none past the blast's reach.
	APlayerCameraManager* CameraManager = UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0);
	const double Distance = CameraManager ? FVector::Dist(CameraManager->GetCameraLocation(), At) * 0.01 : 100.0;
	const double Reach = RadiusM * 6.0 + FeelBlastReachMetres;
	if (Distance < Reach)
	{
		const float Closeness = static_cast<float>(1.0 - Distance / Reach);
		const float Strength = FMath::Clamp(0.45f + 0.55f * FMath::Sqrt(RadiusM), 0.5f, 2.5f);
		AddShake(FeelBlastShake * Strength * Closeness * Closeness, 0.5f + 0.6f * Closeness, 17.0f);
		BlurPulse = FMath::Max(BlurPulse, 0.9f * Closeness);
		VignettePulse = FMath::Max(VignettePulse, 0.6f * Closeness);
	}

	// A fire blast (a molotov, an incendiary shell; sneed 2026-11-19): a wide low splash of burning fuel and black smoke, a
	// soft flash and a small push on the camera, no fragments or debris. The sim lights the ground (FireSubsystem draws it).
	// With the blast art in (-run=BlastArt), UBlastFxSubsystem draws the fire, smoke, sparks and light; this keeps the
	// camera's feel and the debris.
	UBlastFxSubsystem* Fx = GetWorld() ? GetWorld()->GetSubsystem<UBlastFxSubsystem>() : nullptr;
	const bool bRealistic = Fx && Fx->IsReady();
	const colony::DefId Type = Event.def;
	if (Type.valid() && Source->GetDefs() && Source->GetDefs()->get(Type).text("mix.sub") == "Fire")
	{
		if (bRealistic)
		{
			return;
		}
		const float FireScale = FMath::Max(RadiusM / 1.1f, 0.6f);
		Burst(EBlastParticle::FireOuter, At + FVector(0.0, 0.0, 15.0), FMath::RoundToInt(14 * FireScale), 260.0f * FireScale, 0.25f, 60.0f * FireScale, 0.7f, 0.0f);
		Burst(EBlastParticle::FireCore, At + FVector(0.0, 0.0, 25.0), FMath::RoundToInt(8 * FireScale), 120.0f * FireScale, 0.9f, 50.0f * FireScale, 0.6f, -30.0f);
		Burst(EBlastParticle::Smoke, At + FVector(0.0, 0.0, 60.0), FMath::RoundToInt(10 * FireScale), 80.0f * FireScale, 1.0f, 60.0f * FireScale, 3.0f, -60.0f);
		Burst(EBlastParticle::Spark, At + FVector(0.0, 0.0, 10.0), FMath::RoundToInt(12 * FireScale), 350.0f * FireScale, 0.6f, 1.5f, 0.6f, 980.0f);
		FlashAt = At + FVector(0.0, 0.0, 80.0);
		FlashPeak = 4000.0f * FMath::Clamp(FireScale, 0.6f, 2.0f);
		FlashAge = 0.0f;
		for (UPointLightComponent* Light : FlashLights)
		{
			if (Light)
			{
				Light->SetWorldLocation(FlashAt);
			}
		}
		return;
	}

	// Fireball, smoke, sparks and dust.
	const float Scale = RadiusM / 1.9f;
	if (!bRealistic)
	{
		Burst(EBlastParticle::FireCore, At + FVector(0.0, 0.0, 30.0), FMath::RoundToInt(5 + 3 * Scale), 140.0f * Scale, 0.8f, 55.0f * Scale, 0.35f + 0.1f * Scale, 0.0f);
		Burst(EBlastParticle::FireOuter, At + FVector(0.0, 0.0, 30.0), FMath::RoundToInt(8 + 5 * Scale), 230.0f * Scale, 0.6f, 75.0f * Scale, 0.55f + 0.15f * Scale, 0.0f);
		Burst(EBlastParticle::Smoke, At + FVector(0.0, 0.0, 40.0), FMath::RoundToInt(12 + 6 * Scale), 150.0f * Scale, 1.0f, 55.0f * Scale, 2.6f + 0.6f * Scale, -40.0f);
		Burst(EBlastParticle::Spark, At + FVector(0.0, 0.0, 20.0), FMath::RoundToInt(24 + 12 * Scale), 700.0f * Scale, 0.5f, 1.8f, 0.9f, 980.0f);
		Burst(EBlastParticle::Dust, At + FVector(0.0, 0.0, 8.0), FMath::RoundToInt(10 + 6 * Scale), 260.0f * Scale, 0.15f, 45.0f * Scale, 1.6f, -10.0f);

		// A flash of light that dies in half a second.
		FlashAt = At + FVector(0.0, 0.0, 120.0);
		FlashPeak = 9000.0f * FMath::Clamp(Scale, 0.6f, 3.0f);
		FlashAge = 0.0f;
		for (UPointLightComponent* Light : FlashLights)
		{
			if (Light)
			{
				Light->SetWorldLocation(FlashAt);
			}
		}
	}

	if (GFeelDebris.GetValueOnGameThread() != 0 && CubeMesh && !DebrisMeshes.IsEmpty())
	{
		// The ground under the blast leans with the map there.
		const colony::Map& Map = Source->GetSim()->map();
		const float MX = Event.x;
		const float MY = Event.y;
		const FVector Normal = FVector((Map.heightAt(MX - 1.0f, MY) - Map.heightAt(MX + 1.0f, MY)) * 0.5f, (Map.heightAt(MX, MY - 1.0f) - Map.heightAt(MX, MY + 1.0f)) * 0.5f, 1.0f).GetSafeNormal();
		const FVector Ground = Source->SimToWorld(MX, MY, 0);
		SpawnDebris(Ground, RadiusM, Normal);
		if (!(Type.valid() && Source->GetDefs() && Source->GetDefs()->get(Type).text("mix.sub") == "Fire"))
		{
			SpawnWallChunks(Event, RadiusM);
		}
	}
}

const TArray<TObjectPtr<UStaticMesh>>& UShooterFeelSubsystem::GetClodMeshes()
{
	EnsureScene();
	return DebrisMeshes;
}

FLinearColor UShooterFeelSubsystem::ChunkColour(colony::Entity Thing, colony::DefId Def) const
{
	const USimSubsystem* Source = Bridge.Get();
	const colony::DefDatabase* Defs = Source ? Source->GetDefs().get() : nullptr;
	if (!Defs)
	{
		return FLinearColor(0.33f, 0.32f, 0.3f);
	}
	colony::DefId Stuff;
	if (const colony::ThingView* View = Thing != colony::kNoEntity ? Source->GetCurrentSnapshot().find(Thing) : nullptr)
	{
		Stuff = View->stuff;
		if (!Def.valid())
		{
			Def = View->def;
		}
	}
	const colony::DefId Use = Stuff.valid() ? Stuff : Def;
	if (!Use.valid())
	{
		return FLinearColor(0.33f, 0.32f, 0.3f);
	}
	const colony::Def& D = Defs->get(Use);
	const std::string Surface = D.text("visual.surface");
	if (D.has("visual.color"))
	{
		return FLinearColor(static_cast<float>(D.numberAt("visual.color", 0, 0.4)), static_cast<float>(D.numberAt("visual.color", 1, 0.4)),
				   static_cast<float>(D.numberAt("visual.color", 2, 0.4))) * 0.85f;
	}
	if (Surface == "wood")
	{
		return FLinearColor(0.34f, 0.23f, 0.12f);
	}
	if (Surface == "steel" || Surface == "plasteel" || Surface == "metal" || Surface == "uranium")
	{
		return FLinearColor(0.24f, 0.24f, 0.25f);
	}
	return FLinearColor(0.36f, 0.34f, 0.31f);
}

void UShooterFeelSubsystem::SpawnChunks(const FVector& From, const FVector& Away, const FLinearColor& Colour, int32 Count, float Speed, float Size)
{
	if (Count <= 0 || !SolidMaterial)
	{
		return;
	}
	// A few chunk shapes per colour, made once: lumpier and blockier than soil clods.
	const uint32 Key = (static_cast<uint32>(FMath::Clamp(Colour.R, 0.0f, 1.0f) * 31.0f) << 10) |
					   (static_cast<uint32>(FMath::Clamp(Colour.G, 0.0f, 1.0f) * 31.0f) << 5) | static_cast<uint32>(FMath::Clamp(Colour.B, 0.0f, 1.0f) * 31.0f);
	TArray<TObjectPtr<UStaticMesh>>& Shapes = ChunkMeshes.FindOrAdd(Key);
	if (Shapes.IsEmpty())
	{
		for (int32 Shape = 0; Shape < 3; ++Shape)
		{
			if (UStaticMesh* Mesh = MakeClod(500 + static_cast<int32>(Key % 97) * 3 + Shape, Colour, 1.7f))
			{
				Shapes.Add(Mesh);
			}
		}
		if (Shapes.IsEmpty())
		{
			return;
		}
	}
	const FVector Out = Away.GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector);
	for (int32 I = 0; I < Count && Debris.Num() < FeelMaxDebris; ++I)
	{
		UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(Holder);
		Piece->SetStaticMesh(Shapes[Random.RandRange(0, Shapes.Num() - 1)]);
		Piece->SetMobility(EComponentMobility::Movable);
		Piece->SetCollisionProfileName(TEXT("PhysicsActor"));
		Piece->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Ignore);
		Piece->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		Piece->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Ignore);
		Piece->SetCanEverAffectNavigation(false);
		Piece->SetCastShadow(true);
		// Broken masonry: blocky, a few big pieces among many fist-sized ones (a clod is 10 cm before scaling).
		const float Scale = Size * FMath::Lerp(0.8f, 2.6f, FMath::Square(Random.FRand()));
		Piece->SetWorldScale3D(FVector(Scale * Random.FRandRange(1.0f, 1.7f), Scale * Random.FRandRange(0.8f, 1.2f), Scale * Random.FRandRange(0.5f, 0.9f)));
		const FVector Start = From + FVector(Random.FRandRange(-35.0f, 35.0f), Random.FRandRange(-35.0f, 35.0f), Random.FRandRange(20.0f, 220.0f));
		Piece->SetWorldLocationAndRotation(Start, FRotator(Random.FRand() * 360.0f, Random.FRand() * 360.0f, Random.FRand() * 360.0f));
		Piece->RegisterComponent();
		Piece->SetSimulatePhysics(true);
		Piece->SetEnableGravity(true);
		Piece->SetLinearDamping(0.5f);
		Piece->SetAngularDamping(0.3f);
		Piece->SetMassOverrideInKg(NAME_None, Random.FRandRange(0.8f, 4.0f) * Scale, true);
		const FVector Spread = (Out + FVector(Random.FRandRange(-0.5f, 0.5f), Random.FRandRange(-0.5f, 0.5f), 0.0f)).GetSafeNormal();
		Piece->SetPhysicsLinearVelocity(Spread * Speed * Random.FRandRange(0.5f, 1.1f) + FVector(0.0, 0.0, Random.FRandRange(150.0f, 520.0f)));
		Piece->SetPhysicsAngularVelocityInDegrees(Random.VRand() * Random.FRandRange(200.0f, 800.0f));
		if (ULooseSubsystem* Loose = ULooseSubsystem::Get(GetWorld()))
		{
			Loose->TakePart(Piece, colony::loose::Kind::Stone);
		}
		FFeelDebris Entry;
		Entry.Piece = Piece;
		Entry.Start = From;
		Debris.Add(Entry);
		++DebrisMade;
		++WallChunksMade;
	}
}

void UShooterFeelSubsystem::SpawnWallChunks(const colony::Event& Event, float RadiusM)
{
	USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	if (!Sim)
	{
		return;
	}
	const colony::Map& Map = Sim->map();
	const int32 Reach = FMath::CeilToInt32(RadiusM);
	const int32 CX = FMath::FloorToInt32(Event.x);
	const int32 CY = FMath::FloorToInt32(Event.y);
	int32 Walls = 0;
	for (int32 DY = -Reach; DY <= Reach && Walls < 8; ++DY)
	{
		for (int32 DX = -Reach; DX <= Reach && Walls < 8; ++DX)
		{
			const colony::CellPos Cell{CX + DX, CY + DY, Event.cell.level};
			if (!Map.inBounds(Cell) || Map.passage(Cell) != colony::Passage::Blocked)
			{
				continue;
			}
			const colony::Entity Building = Map.buildingAt(Cell);
			if (Building == colony::kNoEntity)
			{
				continue;
			}
			const float CellX = static_cast<float>(Cell.x) + 0.5f;
			const float CellY = static_cast<float>(Cell.y) + 0.5f;
			const float Dist = FMath::Sqrt(FMath::Square(CellX - Event.x) + FMath::Square(CellY - Event.y));
			if (Dist > RadiusM)
			{
				continue;
			}
			++Walls;
			// The face toward the blast spalls off and flies back toward it and up.
			const FVector Face = Source->SimToWorld(CellX - (CellX - Event.x) / FMath::Max(Dist, 0.3f) * 0.5f, CellY - (CellY - Event.y) / FMath::Max(Dist, 0.3f) * 0.5f, Cell.level);
			const FVector Back = Source->SimToWorld(Event.x, Event.y, Cell.level) - Face;
			const float Near = 1.0f - Dist / FMath::Max(RadiusM, 0.5f);
			SpawnChunks(Face, Back, ChunkColour(Building, colony::DefId{}), FMath::RoundToInt(2.0f + 5.0f * Near), 250.0f + 300.0f * Near, 1.0f);
		}
	}
}

void UShooterFeelSubsystem::OnBuildingGone(const colony::Event& Event)
{
	USimSubsystem* Source = Bridge.Get();
	if (!Source || BlastsThisStep.IsEmpty() || !Event.def.valid() || !Source->GetDefs() || GFeelDebris.GetValueOnGameThread() == 0)
	{
		return;
	}
	const colony::Def& Def = Source->GetDefs()->get(Event.def);
	if (Def.text("category") != "Building" || Def.text("passability") != "Impassable")
	{
		return;
	}
	const FVector2D Cell(Event.cell.x + 0.5f, Event.cell.y + 0.5f);
	for (const FFeelBlastSeen& Blast : BlastsThisStep)
	{
		if (Blast.Step + 1 < static_cast<uint64>(Source->GetSteps()) || Blast.Level != Event.cell.level || FVector2D::Distance(Blast.At, Cell) > Blast.RadiusM + 2.0f)
		{
			continue;
		}
		// Brought down by the blast: the whole wall bursts outward, away from it, in chunks.
		const FVector From = Source->SimToWorld(Cell.X, Cell.Y, Event.cell.level);
		const FVector Away = From - Source->SimToWorld(Blast.At.X, Blast.At.Y, Event.cell.level);
		SpawnChunks(From, Away, ChunkColour(Event.thing, Event.def), 12, 650.0f, 1.3f);
		break;
	}
}

void UShooterFeelSubsystem::Burst(EBlastParticle Kind, const FVector& At, int32 Count, float Speed, float UpBias, float SizeCm, float Life, float Gravity)
{
	for (int32 I = 0; I < Count && Particles.Num() < FeelMaxParticles; ++I)
	{
		FParticle P;
		P.Kind = Kind;
		FVector Direction = Random.VRand();
		Direction.Z = FMath::Abs(Direction.Z) * UpBias + (UpBias > 0.7f ? 0.2f : 0.0f);
		Direction.Normalize();
		P.Position = At + Direction * Random.FRandRange(0.0f, 12.0f);
		P.Velocity = Direction * Speed * Random.FRandRange(0.5f, 1.0f);
		P.Age = 0.0f;
		P.Life = Life * Random.FRandRange(0.8f, 1.2f);
		P.SizeCm = SizeCm * Random.FRandRange(0.7f, 1.2f);
		P.Gravity = Gravity;
		P.Seed = Random.FRand();
		Particles.Add(P);
	}
}

void UShooterFeelSubsystem::SpawnDebris(const FVector& Centre, float RadiusM, const FVector& GroundNormal)
{
	// An invisible floor under the blast: the ground is drawn from the sim and has no collision of its own.
	UStaticMeshComponent* Floor = NewObject<UStaticMeshComponent>(Holder);
	Floor->SetStaticMesh(CubeMesh);
	Floor->SetMobility(EComponentMobility::Movable);
	Floor->SetCollisionProfileName(TEXT("BlockAll"));
	Floor->SetCollisionObjectType(ECC_WorldStatic);
	Floor->SetCanEverAffectNavigation(false);
	Floor->SetCastShadow(false);
	Floor->SetVisibility(false);
	Floor->SetHiddenInGame(true);
	Floor->SetWorldScale3D(FVector(FeelFloorSize, FeelFloorSize, FeelFloorThickness));
	Floor->RegisterComponent();
	Floor->SetWorldLocationAndRotation(Centre - GroundNormal * (FeelFloorThickness * 50.0f), FRotationMatrix::MakeFromZ(GroundNormal).ToQuat());
	Floors.Add(Floor);
	FloorAges.Add(0.0f);

	const int32 Want = FMath::Clamp(FMath::RoundToInt(10.0f + 8.0f * RadiusM), 8, 60);
	for (int32 I = 0; I < Want && Debris.Num() < FeelMaxDebris; ++I)
	{
		UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(Holder);
		Piece->SetStaticMesh(DebrisMeshes[Random.RandRange(0, DebrisMeshes.Num() - 1)]);
		Piece->SetMobility(EComponentMobility::Movable);
		Piece->SetCollisionProfileName(TEXT("PhysicsActor"));
		// Pieces fall on the floor and nothing else: not on each other, not on pawns.
		Piece->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Ignore);
		Piece->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		Piece->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Ignore);
		Piece->SetCanEverAffectNavigation(false);
		Piece->SetCastShadow(true);
		// Mostly small clods, a few fist-sized lumps.
		const float Size = FMath::Lerp(0.3f, 1.4f, FMath::Square(Random.FRand()));
		Piece->SetWorldScale3D(FVector(Size, Size * Random.FRandRange(0.7f, 1.3f), Size * Random.FRandRange(0.5f, 1.1f)));
		const FVector Start = Centre + FVector(Random.FRandRange(-25.0f, 25.0f), Random.FRandRange(-25.0f, 25.0f), Random.FRandRange(10.0f, 40.0f));
		Piece->SetWorldLocationAndRotation(Start, FRotator(Random.FRand() * 360.0f, Random.FRand() * 360.0f, Random.FRand() * 360.0f));
		Piece->RegisterComponent();
		Piece->SetSimulatePhysics(true);
		Piece->SetEnableGravity(true);
		Piece->SetLinearDamping(0.9f);
		Piece->SetAngularDamping(0.4f);
		Piece->SetMassOverrideInKg(NAME_None, Random.FRandRange(0.3f, 2.0f), true);
		// Outward and upward, harder the bigger the blast.
		FVector Out = (Start - Centre).GetSafeNormal2D();
		if (Out.IsNearlyZero())
		{
			Out = Random.VRand().GetSafeNormal2D();
		}
		const float Speed = Random.FRandRange(250.0f, 650.0f) * FMath::Clamp(0.6f + 0.25f * RadiusM, 0.7f, 2.0f);
		const FVector Velocity = Out * Speed + FVector(0.0, 0.0, Random.FRandRange(300.0f, 750.0f));
		Piece->SetPhysicsLinearVelocity(Velocity);
		Piece->SetPhysicsAngularVelocityInDegrees(Random.VRand() * Random.FRandRange(200.0f, 900.0f));
		if (ULooseSubsystem* Loose = ULooseSubsystem::Get(GetWorld()))
		{
			Loose->TakePart(Piece, colony::loose::Kind::Stone);
		}
		FFeelDebris Entry;
		Entry.Piece = Piece;
		Entry.Start = Centre;
		Debris.Add(Entry);
		++DebrisMade;
	}
}

int32 UShooterFeelSubsystem::GetDebrisAlive() const
{
	int32 Count = 0;
	for (const FFeelDebris& Piece : Debris)
	{
		Count += Piece.Piece.IsValid() ? 1 : 0;
	}
	return Count;
}

// ---------------------------------------------------------------------------
// Per frame.

void UShooterFeelSubsystem::UpdateKick(float DeltaTime, const colony::Sim& Sim, const USimSubsystem& Source)
{
	(void)Sim;
	const colony::Entity Me = ControlledPawn();
	const colony::ThingView* View = Me != colony::kNoEntity ? Source.GetCurrentSnapshot().find(Me) : nullptr;
	const float Scale = GetKickScale();
	// Combat's lateral basis is (dy, -dx). World XY is unchanged, so this is negative Unreal yaw.
	const float WantPitch = View ? View->kickUp * Scale : 0.0f;
	const float WantYaw = View ? -View->kickSide * Scale : 0.0f;
	// Up at once with the shot; back down to the aim eased (sneed 2026-12-08: "when you stop it naturally moves back").
	KickPitch = FMath::FInterpTo(KickPitch, WantPitch, DeltaTime, FMath::Abs(WantPitch) >= FMath::Abs(KickPitch) ? 40.0f : 9.0f);
	KickYaw = FMath::FInterpTo(KickYaw, WantYaw, DeltaTime, FMath::Abs(WantYaw) >= FMath::Abs(KickYaw) ? 40.0f : 9.0f);

	// A dodge roll kicks the blur (and in first person widens the view): from where the sim has the roll (27 steps in all).
	float Dip = 0.0f;
	float RollBlur = 0.0f;
	float Dash = 0.0f;
	if (View && View->rollPhase > 0)
	{
		const float Progress = FMath::Clamp(1.0f - static_cast<float>(View->rollStepsLeft) / 27.0f, 0.0f, 1.0f);
		// In first person the same move is a dash (sneed 2026-11-17): the view stays level, blurs hard and widens a little.
		const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
		const AProtagonistPawn* Body = Protagonist ? Protagonist->GetBody() : nullptr;
		if (Body && Body->IsFirstPerson())
		{
			Dash = FMath::Sin(PI * Progress);
			RollBlur = View->rollPhase == 2 ? 1.0f : 0.5f;
		}
		else
		{
			// Third person: no duck (sneed 2026-11-19, Elden Ring): the camera keeps its height and distance and glides
			// after the body (AProtagonistPawn's soft follow); only a light blur.
			RollBlur = View->rollPhase == 2 ? 0.4f : 0.15f;
		}
	}
	RollDip = FMath::FInterpTo(RollDip, Dip, DeltaTime, 18.0f);
	DashKick = FMath::FInterpTo(DashKick, Dash, DeltaTime, 14.0f);
	BlurPulse = FMath::Max(BlurPulse - DeltaTime * 1.4f, RollBlur);
	// A martial art's fast part (docs/design/martial-arts.md): in at once, out over a fifth of a second.
	const colony::MartialView* Move = View ? UMartialSubsystem::Find(Source.GetCurrentSnapshot(), View->id) : nullptr;
	const float Fast = Move ? Move->fast : 0.0f;
	MoveFast = FMath::FInterpTo(MoveFast, Fast, DeltaTime, Fast > MoveFast ? 40.0f : 12.0f);
	VignettePulse = FMath::Max(0.0f, VignettePulse - DeltaTime * 1.1f);
}

void UShooterFeelSubsystem::Advance(float DeltaTime)
{
	USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim())
	{
		return;
	}
	UpdateKick(DeltaTime, *Source->GetSim(), *Source);

	// Shake: the sum of the live shakes, each a few sines at its own pitch that die away over its time.
	FRotator Shake = FRotator::ZeroRotator;
	FVector ShakeMove = FVector::ZeroVector;
	float Strength = 0.0f;
	for (int32 I = Shakes.Num() - 1; I >= 0; --I)
	{
		FShake& S = Shakes[I];
		// A new shake is seen from near its start, however long the frame it came in took (a shot's whole shake is 0.13 s), and
		// one frozen frame (a blast's first use of its effects) no longer swallows a whole blast's jolt.
		S.Age += FMath::Min(DeltaTime, S.Age <= 0.0f ? 1.0f / 60.0f : 0.1f);
		if (S.Age >= S.Duration)
		{
			Shakes.RemoveAtSwap(I);
			continue;
		}
		const float Envelope = FMath::Square(1.0f - S.Age / S.Duration);
		const float T = S.Age * S.Frequency + S.Seed;
		const float Amount = S.Degrees * Envelope;
		Strength += Amount;
		Shake.Pitch += Amount * (0.65f * FMath::Sin(T) + 0.35f * FMath::Sin(T * 2.3f + 1.7f));
		Shake.Yaw += Amount * (0.65f * FMath::Sin(T * 0.83f + 2.1f) + 0.35f * FMath::Sin(T * 1.9f));
		Shake.Roll += Amount * 0.5f * FMath::Sin(T * 1.27f + 0.6f);
		ShakeMove += FVector(0.0, Amount * 0.9f * FMath::Sin(T * 1.1f + 0.3f), Amount * 0.9f * FMath::Sin(T * 0.9f + 1.1f));
	}
	const float ShakeScale = GetShakeScale();
	Shake *= ShakeScale;
	ShakeMove *= ShakeScale;
	ShakeNow = FMath::Max3(FMath::Abs(Shake.Pitch), FMath::Abs(Shake.Yaw), FMath::Abs(Shake.Roll));
	LargestShake = FMath::Max(LargestShake, ShakeNow);
	ShakeStrength = Strength * ShakeScale;

	Feel.Rotation = FRotator(KickPitch + Shake.Pitch - RollDip * 9.0f, KickYaw + Shake.Yaw, Shake.Roll);
	Feel.Location = ShakeMove + FVector(0.0, 0.0, -RollDip * 55.0f);
	const float Blur = GetBlurScale();
	Feel.FovAdd = DashKick * 9.0f + MoveFast * 7.0f;
	Feel.MoveBlur = IsMoveBlurOn() ? MoveFast : 0.0f;
	Feel.MotionBlur = Blur <= 0.0f ? 0.0f : FMath::Clamp(0.5f * Blur + BlurPulse * 0.8f * Blur, 0.0f, 1.0f);
	Feel.Vignette = VignettePulse * FMath::Min(Blur, 1.0f);
	Feel.Fringe = FMath::Min(1.5f, BlurPulse * 1.2f + VignettePulse) * FMath::Min(Blur, 1.0f);
}

const FCameraFeel& UShooterFeelSubsystem::GetCameraFeel()
{
	if (FeelFrame != GFrameCounter)
	{
		FeelFrame = GFrameCounter;
		Advance(GetWorld() ? Rim3DSlowTime::PlayerSeconds(GetWorld(), GetWorld()->GetDeltaSeconds()) : 0.016f);  // the player's own head and hands
	}
	return Feel;
}

void UShooterFeelSubsystem::UpdateFlash(float DeltaTime)
{
	FlashAge += Rim3DSlowTime::EffectSeconds(GetWorld(), FlashAge, DeltaTime);
	const float Life = 0.55f;
	FlashIntensity = FlashAge < Life ? FlashPeak * FMath::Pow(1.0f - FlashAge / Life, 3.0f) : 0.0f;
	for (int32 I = 0; I < FlashLights.Num(); ++I)
	{
		UPointLightComponent* Light = FlashLights[I];
		if (!Light)
		{
			continue;
		}
		const bool bOn = I == 0 && FlashIntensity > 5.0f;
		if (Light->IsVisible() != bOn)
		{
			Light->SetVisibility(bOn);
		}
		if (bOn)
		{
			Light->SetIntensity(FlashIntensity);
		}
	}
}

void UShooterFeelSubsystem::UpdateParticles(float DeltaTime, const USimSubsystem& Source)
{
	TArray<TArray<FTransform>> ByKind;
	ByKind.SetNum(static_cast<int32>(EBlastParticle::Count));
	for (int32 Index = Particles.Num() - 1; Index >= 0; --Index)
	{
		FParticle& P = Particles[Index];
		const float PieceDelta = Rim3DSlowTime::EffectSeconds(GetWorld(), P.Age, DeltaTime);
		P.Age += PieceDelta;
		if (P.Age >= P.Life)
		{
			Particles.RemoveAtSwap(Index);
			continue;
		}
		P.Velocity.Z -= P.Gravity * PieceDelta;
		P.Velocity *= FMath::Max(0.0f, 1.0f - (P.Kind == EBlastParticle::Spark ? 0.8f : 1.6f) * PieceDelta);
		P.Position += P.Velocity * PieceDelta;
		const float T = P.Age / P.Life;
		float Scale = P.SizeCm / 10.0f;
		switch (P.Kind)
		{
			case EBlastParticle::FireCore:
			case EBlastParticle::FireOuter:
				Scale *= (0.4f + 1.1f * FMath::Sqrt(T)) * (1.0f - FMath::Square(T));
				break;
			case EBlastParticle::Smoke:
				Scale *= (0.5f + 1.7f * T) * (T > 0.7f ? (1.0f - T) / 0.3f : 1.0f);
				break;
			case EBlastParticle::Dust:
				Scale *= (0.5f + 1.2f * T) * (1.0f - T);
				break;
			default:
				Scale = P.SizeCm / 2.0f * (1.0f - T);
				break;
		}
		ByKind[static_cast<int32>(P.Kind)].Add(FTransform(FRotator(P.Age * 400.0f, P.Age * 700.0f, 0.0f), P.Position, FVector(FMath::Max(Scale, 0.01f))));
	}

	// Grenades the sim has in the air or lying with their fuse lit (a Projectiles def that explodes); rockets as the rocket.
	GrenadesDrawn = 0;
	RocketsDrawn = 0;
	ModelsDrawn = 0;
	TArray<FTransform> Rockets;
	TMap<UInstancedStaticMeshComponent*, TArray<FTransform>> ByModel;
	const colony::Snapshot& Now = Source.GetCurrentSnapshot();
	const colony::Snapshot& Before = Source.GetPreviousSnapshot();
	const float Alpha = Source.GetSpeed() > 0 ? Source.GetBlendAlpha() : 1.0f;
	for (const colony::ProjectileView& View : Now.projectiles)
	{
		if (!View.def.valid() || !Source.GetDefs() || !Source.GetDefs()->get(View.def).has("explosion"))
		{
			continue;
		}
		FVector At = FeelSimToWorld(Source, View.x, View.y, View.z);
		bool bMoves = true;
		for (const colony::ProjectileView& Old : Before.projectiles)
		{
			if (Old.id == View.id)
			{
				bMoves = Old.x != View.x || Old.y != View.y || Old.z != View.z;
				At = FMath::Lerp(FeelSimToWorld(Source, Old.x, Old.y, Old.z), At, Alpha);
				break;
			}
		}
		// In flight, what it trails (the Projectiles def's visual.trail, sneed 2026-11-19): a rocket's smoke and flame, a
		// molotov's burning rag, a launcher shell's thin puff. About one puff per 60th of a second whatever the frame rate.
		// (in stopped time only what the free one threw or fired still moves)
		const float TrailDelta = !Rim3DSlowTime::IsStopped(GetWorld()) ? DeltaTime : bMoves ? Rim3DSlowTime::OwnSeconds(GetWorld(), DeltaTime) : 0.0f;
		if (View.fuse < 0 && TrailDelta > 0.0f && Source.GetSpeed() > 0)
		{
			const std::string Trail = Source.GetDefs()->get(View.def).text("visual.trail");
			const int32 Puffs = FMath::Clamp(FMath::FloorToInt32(TrailDelta * 60.0f + Random.FRand()), 0, 4);
			const FVector Back = -FVector(View.vx, View.vy, View.vz).GetSafeNormal() * 25.0;
			// With the blast art in, the trail is soft flipbook smoke and a flame at the nozzle (sneed 2026-11-22: the solid
			// balls read as ultra low poly puffs).
			UBlastFxSubsystem* TrailFx = GetWorld() ? GetWorld()->GetSubsystem<UBlastFxSubsystem>() : nullptr;
			if (TrailFx && TrailFx->IsReady() && !Trail.empty())
			{
				TrailFx->AddTrail(At, Back.GetSafeNormal(), FString(UTF8_TO_TCHAR(Trail.c_str())), TrailDelta);
			}
			else if (Trail == "rocket" && Puffs > 0)
			{
				Burst(EBlastParticle::Smoke, At + Back, Puffs * 2, 25.0f, 0.3f, 22.0f, 1.8f, -15.0f);
				Burst(EBlastParticle::FireCore, At + Back * 0.6, Puffs, 15.0f, 0.2f, 14.0f, 0.12f, 0.0f);
			}
			else if (Trail == "flame" && Puffs > 0)
			{
				Burst(EBlastParticle::FireCore, At + FVector(0.0, 0.0, 6.0), Puffs, 10.0f, 0.8f, 7.0f, 0.18f, -60.0f);
			}
			else if (Trail == "puff" && Puffs > 0)
			{
				Burst(EBlastParticle::Smoke, At + Back, Puffs, 10.0f, 0.3f, 8.0f, 0.6f, -10.0f);
			}
		}
		// Its own model (visual.mesh: the Codex rockets, the mortar shell, the hand grenades), at its real size: nose along
		// its flight, a finned rocket spinning slowly about its length, anything else tumbling while it flies and lying
		// still once it has landed with its fuse lit.
		if (UInstancedStaticMeshComponent* Model = FindProjectileModel(Source.GetDefs()->get(View.def).text("visual.mesh")))
		{
			const FVector Flight(View.vx, View.vy, View.vz);
			const bool bFlying = Flight.SizeSquared() > 1.0e-8;
			const float Seconds = static_cast<float>(Now.gameSeconds);
			FQuat Turn = FQuat::Identity;
			if (Source.GetDefs()->get(View.def).text("visual.trail") == "rocket")
			{
				Turn = (bFlying ? FRotationMatrix::MakeFromX(Flight.GetSafeNormal()).ToQuat() : FQuat::Identity) * FQuat(FVector::ForwardVector, Seconds * 6.0f);
			}
			else if (Source.GetDefs()->get(View.def).flag("visual.noseUp"))
			{
				// A model built standing on its tail (the cruise missile, nose up +Z): its nose turned along the flight.
				Turn = (bFlying ? FRotationMatrix::MakeFromX(Flight.GetSafeNormal()).ToQuat() : FQuat::Identity) *
					FQuat::FindBetweenNormals(FVector::UpVector, FVector::ForwardVector);
			}
			else if (!Source.GetDefs()->get(View.def).has("thrown") && bFlying)
			{
				Turn = FRotationMatrix::MakeFromX(Flight.GetSafeNormal()).ToQuat();  // a shell flies nose first
			}
			else if (bFlying)
			{
				Turn = FRotator(Seconds * 200.0f, Seconds * 350.0f, 0.0f).Quaternion();
			}
			ByModel.FindOrAdd(Model).Add(FTransform(Turn, At, FVector::OneVector));
			++ModelsDrawn;
			++(Source.GetDefs()->get(View.def).text("visual.trail") == "rocket" ? RocketsDrawn : GrenadesDrawn);
			continue;
		}
		// A rocket (visual.trail "rocket") is the rocket model, nose along its flight, its length from the def's part (0.45 m
		// for a plain rocket, a doomsday rocket's 0.5 a little bigger).
		if (Source.GetDefs()->get(View.def).text("visual.trail") == "rocket")
		{
			const FVector Velocity(View.vx, View.vy, View.vz);
			const double Length = Source.GetDefs()->get(View.def).number("visual.parts.0.size.0", 0.45);
			const float Scale = FMath::Clamp(static_cast<float>(Length / 0.45), 0.6f, 2.0f);
			const FQuat Facing = Velocity.SizeSquared() > 1.0e-10 ? FRotationMatrix::MakeFromX(Velocity.GetSafeNormal()).ToQuat() : FQuat::Identity;
			// Spinning slowly about its length, as a finned rocket does.
			const FQuat Spin(FVector::ForwardVector, static_cast<float>(Now.gameSeconds) * 6.0f);
			Rockets.Add(FTransform(Facing * Spin, At, FVector(Scale)));
			++RocketsDrawn;
			continue;
		}
		// A lit fuse blinks quicker as it runs out.
		const float Blink = View.fuse >= 0 ? 1.0f + 0.35f * FMath::Sin(static_cast<float>(View.fuse) * (0.6f + 6.0f / (1.0f + View.fuse))) : 1.0f;
		ByKind[static_cast<int32>(EBlastParticle::Grenade)].Add(FTransform(FRotator(static_cast<float>(Now.gameSeconds) * 20.0f, static_cast<float>(Now.gameSeconds) * 35.0f, 0.0f), At + FVector(0.0, 0.0, 4.0), FVector(Blink)));
		++GrenadesDrawn;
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
	for (const TPair<FString, TObjectPtr<UInstancedStaticMeshComponent>>& Entry : ModelInstances)
	{
		UInstancedStaticMeshComponent* Model = Entry.Value.Get();
		const TArray<FTransform>* Placed = Model ? ByModel.Find(Model) : nullptr;
		if (Model && (Model->GetInstanceCount() > 0 || Placed))
		{
			Model->ClearInstances();
			if (Placed)
			{
				Model->AddInstances(*Placed, false, true);
			}
		}
	}
	if (RocketInstances && (RocketInstances->GetInstanceCount() > 0 || !Rockets.IsEmpty()))
	{
		RocketInstances->ClearInstances();
		if (!Rockets.IsEmpty())
		{
			RocketInstances->AddInstances(Rockets, false, true);
		}
	}
}

void UShooterFeelSubsystem::UpdateDebris(float DeltaTime)
{
	UBlastFxSubsystem* Fx = GetWorld() ? GetWorld()->GetSubsystem<UBlastFxSubsystem>() : nullptr;
	if (Fx && !Fx->IsReady())
	{
		Fx = nullptr;
	}
	const ULooseSubsystem* Loose = ULooseSubsystem::Get(GetWorld());
	for (int32 Index = Debris.Num() - 1; Index >= 0; --Index)
	{
		FFeelDebris& Piece = Debris[Index];
		if (!Piece.Piece.IsValid())
		{
			Debris.RemoveAtSwap(Index);
			continue;
		}
		Piece.Age += DeltaTime;
		const FVector Where = Piece.Piece->GetComponentLocation();
		// Fast pieces trail dust for their first second (about 12 puffs a second each).
		if (Fx && Piece.Age < 1.0f && Random.FRand() < DeltaTime * 12.0f &&
			(Loose ? Loose->GetVelocity(Piece.Piece.Get()) : Piece.Piece->GetPhysicsLinearVelocity()).SizeSquared() > 300.0 * 300.0)
		{
			Fx->AddDebrisTrail(Where, 25.0f);
		}
		DebrisLowestCm = FMath::Min(DebrisLowestCm, static_cast<float>(Where.Z - Piece.Start.Z));
		DebrisHighestCm = FMath::Max(DebrisHighestCm, static_cast<float>(Where.Z - Piece.Start.Z));
		DebrisFarthestCm = FMath::Max(DebrisFarthestCm, static_cast<float>(FVector::Dist2D(Where, Piece.Start)));
		if (Piece.Age > FeelDebrisSeconds || Where.Z < Piece.Start.Z - 400.0)
		{
			Piece.Piece->DestroyComponent();
			Debris.RemoveAtSwap(Index);
		}
	}
	for (int32 Index = Floors.Num() - 1; Index >= 0; --Index)
	{
		FloorAges[Index] += DeltaTime;
		if (FloorAges[Index] > FeelFloorSeconds)
		{
			if (Floors[Index])
			{
				Floors[Index]->DestroyComponent();
			}
			Floors.RemoveAt(Index);
			FloorAges.RemoveAt(Index);
		}
	}
}

void UShooterFeelSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("shooter feel");
	Super::Tick(DeltaTime);
	USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim())
	{
		return;
	}
	if (Source->GetSimGeneration() != LastGeneration)
	{
		LastGeneration = Source->GetSimGeneration();
		Teardown();
		Shakes.Reset();
		KickPitch = KickYaw = RollDip = DashKick = BlurPulse = MoveFast = VignettePulse = 0.0f;
	}
	GetCameraFeel();
	if (Holder)
	{
		UpdateParticles(DeltaTime, *Source);
		UpdateFlash(DeltaTime);
		UpdateDebris(DeltaTime);
	}
	else if (!Source->GetCurrentSnapshot().projectiles.empty())
	{
		EnsureScene();
	}
}

// ---------------------------------------------------------------------------
// The settings panel.

void UShooterFeelSubsystem::DrawSettingsBody(float Scale)
{
	ImGui::PushItemWidth(260.0f * Scale);
	bool bChanged = false;
	float Shake = GetShakeScale();
	float Blur = GetBlurScale();
	float Kick = GetKickScale();
	float Fov = GetAimFov();
	if (ImGui::SliderFloat("Camera shake", &Shake, 0.0f, 2.0f, "%.2f"))
	{
		GFeelShake.AsVariable()->Set(Shake, ECVF_SetByCode);
		bChanged = true;
	}
	if (ImGui::SliderFloat("Motion blur", &Blur, 0.0f, 1.5f, "%.2f"))
	{
		GFeelBlur.AsVariable()->Set(Blur, ECVF_SetByCode);
		bChanged = true;
	}
	bool bMoveBlur = IsMoveBlurOn();
	if (ImGui::Checkbox("Speed blur in fast moves (dash, leap, whirlwind, steel wind strike)", &bMoveBlur))
	{
		GFeelMoveBlur.AsVariable()->Set(bMoveBlur ? 1 : 0, ECVF_SetByCode);
		bChanged = true;
	}
	if (ImGui::SliderFloat("Gun kick, &Kick, 0.0f, 2.0f, "%.2f"))
	{
		GFeelKick.AsVariable()->Set(Kick, ECVF_SetByCode);
		bChanged = true;
	}
	if (ImGui::SliderFloat("Aim field of view", &Fov, 40.0f, 80.0f, "%.0f"))
	{
		GFeelAimFov.AsVariable()->Set(Fov, ECVF_SetByCode);
		bChanged = true;
	}
	ImGui::TextUnformatted("0 turns shake, blur or kick off. Hold the right mouse");
	ImGui::TextUnformatted(TCHAR_TO_UTF8(*FString::Printf(TEXT("button with a gun to aim (a scoped rifle looks through its scope); %s rolls; %s throws a grenade."),
		*Rim3DKeys::GetKeyLabel(ERim3DAction::RollDash), *Rim3DKeys::GetKeyLabel(ERim3DAction::Grenade))));
	ImGui::PopItemWidth();
	if (bChanged)
	{
		SaveSettings();
	}
}
