#include "WildFireSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/HitResult.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/TextureRenderTargetVolume.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/UnrealMemory.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/Float16.h"
#include "PhysicsEngine/BodySetup.h"
#include "Tasks/Task.h"

#include "WildFireArtPaths.h"
#include "WildFireGpu.h"
#include "WildFirePlan.h"

#include <atomic>

DEFINE_LOG_CATEGORY_STATIC(LogWildFire, Log, All);

namespace
{
	TAutoConsoleVariable<int32> GWildFireEnable(TEXT("WildFire.Enable"), 1, TEXT("1 draws wild fire, 0 none."), ECVF_Default);
	TAutoConsoleVariable<int32> GWildFireNear(TEXT("WildFire.Near"), 1, TEXT("1 works the fire close to the eye out by itself, round walls and people; 0 draws it as the distant ones."), ECVF_Default);
	TAutoConsoleVariable<float> GWildFireSteps(TEXT("WildFire.Steps"), 160.0f, TEXT("Steps the eye takes through the fire at most (80 rough, 160 as made, 320 fine)."), ECVF_Default);
	TAutoConsoleVariable<float> GWildFireBright(TEXT("WildFire.Bright"), 2.2f, TEXT("How bright the flames are next to what the screen shows as white."), ECVF_Default);
	TAutoConsoleVariable<float> GWildFireSmoke(TEXT("WildFire.Smoke"), 1.0f, TEXT("How much of the smoke is seen (0 none)."), ECVF_Default);
	TAutoConsoleVariable<float> GWildFireEmbers(TEXT("WildFire.Embers"), 1.0f, TEXT("How many embers fly, times the usual (0 none)."), ECVF_Default);

	constexpr int32 WildFireAcross = WildFirePlan::CellsAcross;       // metres the map covers each way
	constexpr float WildFireNearStarts = 17.0f;    // metres from the eye to a fire that is worked out by itself
	constexpr float WildFireNearEnds = 21.0f;
	constexpr int32 WildFireFlamesDie = 9;         // seconds till the last tongue is gone once nothing burns
	constexpr float WildFireSmokeDrifts = 70.0f;   // and the smoke
	constexpr int32 WildFireMostEmbers = 500;
	constexpr int32 WildFireMostFlames = 96;       // single ones drawn at once, the nearest
	constexpr int32 WildFireShapeFlames = 6;       // that stand for one burning shape at most
	constexpr int32 WildFireMostShapes = 14;       // burning shapes among the near fire's bodies
	constexpr int32 WildFireWarmSteps = 100;       // till the stock's four fires stand and all its moments are filled
	constexpr float WildFireLightBlock = 6.0f;     // metres
	constexpr float WildFireStrongestWind = 7.0f;  // metres a second: past that flames would only lie flat
	const TCHAR* const WildFireCubePath = TEXT("/Engine/BasicShapes/Cube.Cube");

	/** A piece of the level's collision, as the planes it lies behind; or a capsule (no planes). World cm. */
	struct FWildFireSolid
	{
		TArray<FPlane, TInlineAllocator<8>> Planes;
		FBox Around = FBox(ForceInit);
		FVector A = FVector::ZeroVector;
		FVector B = FVector::ZeroVector;
		double Fat = 0.0;

		bool Holds(const FVector& P, double Slack) const
		{
			if (Planes.IsEmpty())
			{
				return FMath::PointDistToSegmentSquared(P, A, B) < FMath::Square(Fat + Slack);
			}
			for (const FPlane& Plane : Planes)
			{
				if (Plane.PlaneDot(P) > Slack)
				{
					return false;
				}
			}
			return true;
		}
	};

	uint32 WildFireByte(float Share)
	{
		return static_cast<uint32>(FMath::Clamp(FMath::RoundToInt32(Share * 255.0f), 0, 255));
	}
}

struct UWildFireSubsystem::FGpu
{
	FWildFireGpu Runs;
};

/** Solid cells on their way: asked for on the game thread, filled in on a worker, fetched when they are done. */
struct UWildFireSubsystem::FNearSolids
{
	TArray<uint8> Solid;
	FIntVector Low = FIntVector::ZeroValue;
	std::atomic<bool> bDone{false};
};

UWildFireSubsystem::UWildFireSubsystem() = default;

bool UWildFireSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UWildFireSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWildFireSubsystem, STATGROUP_Tickables);
}

void UWildFireSubsystem::Deinitialize()
{
	Clear();
	Teardown();
	Gpu.Reset();
	NearLook = nullptr;
	StockLook = nullptr;
	SmokeLook = nullptr;
	MapLook = nullptr;
	ReachLook = nullptr;
	GroundLook = nullptr;
	Ground.Reset();
	Solids.Reset();
	SolidsKey.Reset();
	Bodies.Reset();
	Super::Deinitialize();
}

void UWildFireSubsystem::Teardown()
{
	if (Holder)
	{
		Holder->Destroy();
	}
	Holder = nullptr;
	FireMesh = nullptr;
	FireOwn = nullptr;
	EmberMesh = nullptr;
	Lights.Reset();
	LightHolds.Reset();
	bShown = false;
	bEmbersUp = false;
}

bool UWildFireSubsystem::IsReady()
{
	if (!bArtTried)
	{
		bArtTried = true;
		Cube = LoadObject<UStaticMesh>(nullptr, WildFireCubePath);
		FireMaterial = LoadObject<UMaterialInterface>(nullptr, WildFireArtPaths::Fire, nullptr, LOAD_NoWarn | LOAD_Quiet);
		FlameMaterial = LoadObject<UMaterialInterface>(nullptr, WildFireArtPaths::Flame, nullptr, LOAD_NoWarn | LOAD_Quiet);
		EmberMaterial = LoadObject<UMaterialInterface>(nullptr, WildFireArtPaths::Ember, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!FireMaterial || !FlameMaterial || !EmberMaterial)
		{
			UE_LOG(LogWildFire, Warning, TEXT("No %s: run the commandlet WildFireArt once (README.md of the plugin). There is no wild fire till then."), WildFireArtPaths::Fire);
		}
	}
	return Cube && FireMaterial && FlameMaterial && EmberMaterial && GWildFireEnable.GetValueOnGameThread() != 0 && FWildFireGpu::IsSupported();
}

// ---------------------------------------------------------------------------
// What is said to it.

void UWildFireSubsystem::SetFires(const UObject* Owner, const TArray<FWildFireSpot>& Spots)
{
	if (Spots.IsEmpty() && !Owned.Contains(Owner))
	{
		return;
	}
	Owned.FindOrAdd(Owner).Burning = Spots;
	bCellsNew = true;
}

void UWildFireSubsystem::SetBurnt(const UObject* Owner, const TArray<FWildFireSpot>& Spots)
{
	if (Spots.IsEmpty() && !Owned.Contains(Owner))
	{
		return;
	}
	Owned.FindOrAdd(Owner).Burnt = Spots;
	bCellsNew = true;
}

void UWildFireSubsystem::SetFlame(const UObject* Owner, int64 Key, const FVector& Foot, float TallCm, float WideCm)
{
	const TPair<TWeakObjectPtr<const UObject>, int64> Name(Owner, Key);
	if (TallCm <= 0.0f)
	{
		if (FFlame* Out = Flames.Find(Name))
		{
			Out->TallCm = 0.0f;
		}
		return;
	}
	const bool bNew = !Flames.Contains(Name);
	FFlame& Flame = Flames.FindOrAdd(Name);
	if (bNew)
	{
		Flame.Turn = Random.FRand();
	}
	Flame.Foot = Foot;
	Flame.TallCm = TallCm;
	Flame.WideCm = WideCm;
}

void UWildFireSubsystem::SetShape(const UObject* Owner, int64 Key, const FWildFireShape& Shape)
{
	const TPair<TWeakObjectPtr<const UObject>, int64> Name(Owner, Key);
	FShape* Mine = Shapes.Find(Name);
	if (!Mine)
	{
		if (Shape.Burn <= 0.0f)
		{
			return;
		}
		Mine = &Shapes.Add(Name);
		Mine->Number = ++LastShape;
		Mine->Trail = Shape.Body.Speed;
	}
	Mine->Said = Shape;
}

void UWildFireSubsystem::Forget(const UObject* Owner)
{
	for (TPair<TPair<TWeakObjectPtr<const UObject>, int64>, FShape>& Pair : Shapes)
	{
		if (Pair.Key.Key == Owner)
		{
			Pair.Value.Said.Burn = 0.0f;
		}
	}
	bCellsNew |= Owned.Remove(Owner) > 0;
	for (TPair<TPair<TWeakObjectPtr<const UObject>, int64>, FFlame>& Pair : Flames)
	{
		if (Pair.Key.Key == Owner)
		{
			Pair.Value.TallCm = 0.0f;
		}
	}
}

void UWildFireSubsystem::Clear()
{
	Owned.Reset();
	for (TPair<TPair<TWeakObjectPtr<const UObject>, int64>, FFlame>& Pair : Flames)
	{
		if (UStaticMeshComponent* Mesh = Pair.Value.Mesh.Get())
		{
			Mesh->DestroyComponent();
		}
	}
	Flames.Reset();
	Shapes.Reset();
	ShapesNear = 0;
	Embers.Reset();
	Burning.Reset();
	Asked.Reset();
	BurntBox = FBox2f(ForceInit);
	FireBox = FBox2f(ForceInit);
	BurningCells = 0;
	bPlaced = false;
	bFreshMap = true;
	bGroundKnown = false;
	bNearRuns = false;
	bSmokeRuns = false;
	bSolidsKnown = false;
	NearOn = 0.0f;
	SinceFire = 1000.0f;
	bCellsNew = true;
}

void UWildFireSubsystem::SetDaylight(const FVector& InToSun, const FLinearColor& InSunLight, const FLinearColor& InSkyLight)
{
	bDaylightSaid = true;
	ToSun = FVector3f(InToSun.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector));
	SunLight = InSunLight;
	SkyLight = InSkyLight;
}

FVector UWildFireSubsystem::GetNearMiddle() const
{
	const FVector3f Half(0.5f * static_cast<float>(WildFirePlan::Near.X), 0.5f * static_cast<float>(WildFirePlan::Near.Y), 0.0f);
	return ToWorld((FVector3f(NearLow) + Half) * WildFirePlan::Near.Cell);
}

// ---------------------------------------------------------------------------
// The scene.

UStaticMeshComponent* UWildFireSubsystem::MakeCube(UMaterialInterface* Material, TObjectPtr<UMaterialInstanceDynamic>& Own)
{
	UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Holder);
	Mesh->SetStaticMesh(Cube);
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetCastShadow(false);
	Mesh->bReceivesDecals = false;
	Mesh->bVisibleInRayTracing = false;
	Mesh->bAffectDistanceFieldLighting = false;
	Mesh->TranslucencySortPriority = 1;
	Own = UMaterialInstanceDynamic::Create(Material, Mesh);
	Mesh->SetMaterial(0, Own);
	Mesh->SetupAttachment(Holder->GetRootComponent());
	Mesh->SetVisibility(false);  // until its first frame is set
	Mesh->RegisterComponent();
	Own->SetTextureParameterValue(TEXT("StockCells"), StockLook);
	return Mesh;
}

bool UWildFireSubsystem::EnsureScene()
{
	if (Holder)
	{
		return true;
	}
	if (!IsReady())
	{
		return false;
	}
	if (!NearLook)
	{
		using namespace WildFirePlan;
		NearLook = FWildFireGpu::MakeVolume(this, FIntVector(Near.X, Near.Y, Near.Z));
		StockLook = FWildFireGpu::MakeVolume(this, FIntVector(Stock.X * AcrossX, Stock.Y * AcrossY, Stock.Z));
		SmokeLook = FWildFireGpu::MakeVolume(this, FIntVector(Smoke.X, Smoke.Y, Smoke.Z));
		MapLook = FWildFireGpu::MakeFlat(this, MapTexels);
		ReachLook = FWildFireGpu::MakeFlat(this, ReachTexels);
		GroundLook = UTexture2D::CreateTransient(WildFireAcross, WildFireAcross, PF_R16F);
		if (!NearLook || !StockLook || !SmokeLook || !MapLook || !ReachLook || !GroundLook)
		{
			return false;
		}
		GroundLook->SRGB = false;
		GroundLook->Filter = TF_Bilinear;
		GroundLook->AddressX = TA_Clamp;
		GroundLook->AddressY = TA_Clamp;
		GroundLook->UpdateResource();
	}
	if (!Gpu)
	{
		Gpu = MakePimpl<FGpu>();
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Holder)
	{
		return false;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("WildFireRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	FireMesh = MakeCube(FireMaterial, FireOwn);
	FireOwn->SetTextureParameterValue(TEXT("NearCells"), NearLook);
	FireOwn->SetTextureParameterValue(TEXT("SmokeCells"), SmokeLook);
	FireOwn->SetTextureParameterValue(TEXT("MapCells"), MapLook);
	FireOwn->SetTextureParameterValue(TEXT("ReachCells"), ReachLook);
	FireOwn->SetTextureParameterValue(TEXT("GroundCells"), GroundLook);
	EmberMesh = NewObject<UInstancedStaticMeshComponent>(Holder);
	EmberMesh->SetStaticMesh(Cube);
	EmberMesh->SetMaterial(0, EmberMaterial);
	EmberMesh->SetMobility(EComponentMobility::Movable);
	EmberMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	EmberMesh->SetGenerateOverlapEvents(false);
	EmberMesh->SetCanEverAffectNavigation(false);
	EmberMesh->SetCastShadow(false);
	EmberMesh->bReceivesDecals = false;
	EmberMesh->bVisibleInRayTracing = false;
	EmberMesh->TranslucencySortPriority = 2;
	EmberMesh->NumCustomDataFloats = 1;  // how hot
	EmberMesh->SetupAttachment(Root);
	EmberMesh->RegisterComponent();
	return true;
}

// ---------------------------------------------------------------------------
// The map: what burns, and how high the ground is.

void UWildFireSubsystem::FillCells()
{
	constexpr int32 Across = WildFireAcross;
	Cells.Init(0u, Across * Across);
	TArray<uint8> Told;
	Told.SetNumZeroed(Across * Across);
	Burning.Reset();
	BurntBox = FBox2f(ForceInit);
	FireBox = FBox2f(ForceInit);
	Tallest = 0.0f;
	BurningCells = 0;
	const auto Lay = [&](const FWildFireSpot& Spot, bool bBurns)
	{
		FVector3f At = ToField(Spot.Where);
		if (Spot.bOnGround && bGroundKnown)
		{
			At.Z = GroundCells[FMath::Clamp(FMath::FloorToInt32(At.Y) - MapLow.Y, 0, Across - 1) * Across + FMath::Clamp(FMath::FloorToInt32(At.X) - MapLow.X, 0, Across - 1)];
		}
		const float Half = FMath::Max(0.5f, Spot.WideCm * 0.005f);
		const FIntPoint From(FMath::CeilToInt32(At.X - Half - 0.501f) - MapLow.X, FMath::CeilToInt32(At.Y - Half - 0.501f) - MapLow.Y);
		const FIntPoint To(FMath::FloorToInt32(At.X + Half - 0.499f) - MapLow.X, FMath::FloorToInt32(At.Y + Half - 0.499f) - MapLow.Y);
		const uint32 Strength = bBurns ? FMath::Max(1u, WildFireByte(Spot.Strength)) : 0u;
		const uint32 Value = Strength | (255u << 8u) | (WildFireByte(Spot.FlamesCm / 1200.0f) << 16u) | (WildFireByte(Spot.Lasts) << 24u);
		for (int32 Y = FMath::Max(0, From.Y); Y <= FMath::Min(Across - 1, To.Y); ++Y)
		{
			for (int32 X = FMath::Max(0, From.X); X <= FMath::Min(Across - 1, To.X); ++X)
			{
				const int32 I = Y * Across + X;
				if (bBurns && (Cells[I] & 255u) >= Strength)
				{
					continue;
				}
				if (bBurns)
				{
					BurningCells += (Cells[I] & 255u) == 0u ? 1 : 0;
				}
				Cells[I] = Value;
				// Upstairs, or on a roof: not on the ground the map knows of.
				if (bGroundKnown && !Spot.bOnGround && FMath::Abs(GroundCells[I] - At.Z) > 1.2f)
				{
					Told[I] = 1;
					GroundCells[I] = At.Z;
				}
			}
		}
		FBox2f& Round = bBurns ? FireBox : BurntBox;
		Round += FVector2f(At.X - Half, At.Y - Half);
		Round += FVector2f(At.X + Half, At.Y + Half);
		if (bBurns)
		{
			Tallest = FMath::Max(Tallest, Spot.FlamesCm * 0.01f);
			Burning.Add(FVector4f(At, FMath::Clamp(Spot.Strength, 0.0f, 1.0f) * Spot.FlamesCm * 0.01f));
		}
	};
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		for (auto It = Owned.CreateIterator(); It; ++It)
		{
			if (!It.Key().IsValid())
			{
				It.RemoveCurrent();
				continue;
			}
			for (const FWildFireSpot& Spot : Pass == 0 ? It.Value().Burnt : It.Value().Burning)
			{
				Lay(Spot, Pass == 1);
			}
		}
	}
	GroundTold = MoveTemp(Told);
}

void UWildFireSubsystem::FollowEye(const FVector3f& Eye)
{
	constexpr int32 Across = WildFireAcross;
	constexpr int32 Stride = 64;
	const FVector2f Off(Eye.X - static_cast<float>(MapLow.X + Across / 2), Eye.Y - static_cast<float>(MapLow.Y + Across / 2));
	const auto Strides = [](float Away) { return FMath::Abs(Away) > 100.0f ? FMath::RoundToInt32(Away / static_cast<float>(Stride)) * Stride : 0; };
	const FIntPoint By(Strides(Off.X), Strides(Off.Y));
	if (By == FIntPoint::ZeroValue)
	{
		return;
	}
	MapLow += By;
	MapMoved += By;
	TArray<float> Moved;
	Moved.SetNumUninitialized(Across * Across);
	for (int32 Y = 0; Y < Across; ++Y)
	{
		for (int32 X = 0; X < Across; ++X)
		{
			Moved[Y * Across + X] = GroundCells[FMath::Clamp(Y + By.Y, 0, Across - 1) * Across + FMath::Clamp(X + By.X, 0, Across - 1)];
		}
	}
	GroundCells = MoveTemp(Moved);
	GroundRow = -1;  // all of it goes up at once
	bCellsNew = true;
}

double UWildFireSubsystem::GroundAt(double X, double Y) const
{
	if (Ground)
	{
		return Ground(X, Y);
	}
	const FCollisionObjectQueryParams Only(ECC_WorldStatic);
	FHitResult Hit;
	const FVector From(X, Y, Origin.Z + 20000.0);
	return GetWorld()->LineTraceSingleByObjectType(Hit, From, From - FVector(0.0, 0.0, 40000.0), Only) ? Hit.ImpactPoint.Z : Origin.Z;
}

void UWildFireSubsystem::RefreshGround()
{
	// A few rows a frame, round and round: ground is dug, blown up and built on. Traced ground costs more, so it is taken every four metres.
	constexpr int32 Across = WildFireAcross;
	const bool bAll = GroundRow < 0;
	const int32 First = bAll ? 0 : GroundRow;
	const int32 Rows = Ground ? 8 : 4;
	const int32 Every = Ground ? 1 : 4;
	for (int32 Y = First; Y < First + Rows; Y += Every)
	{
		for (int32 X = 0; X < Across; X += Every)
		{
			const FVector At = ToWorld(FVector3f(static_cast<float>(MapLow.X + X) + 0.5f * static_cast<float>(Every), static_cast<float>(MapLow.Y + Y) + 0.5f * static_cast<float>(Every), 0.0f));
			const float Height = static_cast<float>((GroundAt(At.X, At.Y) - Origin.Z) * 0.01);
			for (int32 I = 0; I < Every * Every; ++I)
			{
				const int32 Cell = (Y + I / Every) * Across + X + I % Every;
				GroundCells[Cell] = GroundTold[Cell] ? GroundCells[Cell] : Height;
			}
		}
	}
	// Up to the graphics card: those rows, or everything.
	const int32 Sent = bAll ? Across : Rows;
	uint8* const Halves = static_cast<uint8*>(FMemory::Malloc(static_cast<SIZE_T>(Across * Sent) * sizeof(FFloat16)));
	FFloat16* const Out = reinterpret_cast<FFloat16*>(Halves);
	for (int32 I = 0; I < Across * Sent; ++I)
	{
		Out[I] = FFloat16(GroundCells[(bAll ? 0 : First * Across) + I]);
	}
	FUpdateTextureRegion2D* const Region = new FUpdateTextureRegion2D(0, static_cast<uint32>(bAll ? 0 : First), 0, 0, static_cast<uint32>(Across), static_cast<uint32>(Sent));
	GroundLook->UpdateTextureRegions(0, 1, Region, static_cast<uint32>(Across * sizeof(FFloat16)), sizeof(FFloat16), Halves, [](uint8* Data, const FUpdateTextureRegion2D* Done)
	{
		FMemory::Free(Data);
		delete Done;
	});
	GroundRow = First + Rows;
	if (GroundRow >= Across)
	{
		GroundRow = 0;
		LowestGround = FMath::Min(GroundCells);
		HighestGround = FMath::Max(GroundCells);
		if (!bGroundKnown)
		{
			bGroundKnown = true;
			bCellsNew = true;
		}
	}
}

// ---------------------------------------------------------------------------
// The boxes.

void UWildFireSubsystem::TendNear(const FVector3f& Eye, const FVector3f& Look, float Delta, FWildFireFrame& Frame)
{
	constexpr WildFirePlan::FBoxSize Plan = WildFirePlan::Near;
	// The fire that fills most of what is right before the eye.
	FVector3f Best = FVector3f::ZeroVector;
	float Nearest = 1000.0f;
	const FVector2f Ahead = FVector2f(Eye.X, Eye.Y) + FVector2f(Look.X, Look.Y).GetSafeNormal() * 4.0f;
	for (const FVector4f& Fire : Burning)
	{
		const float Away = FVector3f::Dist(FVector3f(Ahead.X, Ahead.Y, Eye.Z), FVector3f(Fire.X, Fire.Y, FMath::Clamp(Eye.Z, Fire.Z, Fire.Z + 2.0f * Fire.W)));
		if (Away < Nearest)
		{
			Nearest = Away;
			Best = FVector3f(Fire.X, Fire.Y, Fire.Z);
		}
	}
	for (const TPair<TPair<TWeakObjectPtr<const UObject>, int64>, FShape>& Pair : Shapes)
	{
		const FVector3f A = ToField(Pair.Value.Said.Body.A);
		const FVector3f B = ToField(Pair.Value.Said.Body.B);
		const FVector3f Middle = (A + B) * 0.5f;
		// A crown high over the box has nothing in it.
		if (Pair.Value.High > 5.0f)
		{
			continue;
		}
		const float Away = FVector3f::Dist(FVector3f(Ahead.X, Ahead.Y, Eye.Z), FVector3f(Middle.X, Middle.Y, FMath::Clamp(Eye.Z, FMath::Min(A.Z, B.Z), FMath::Max(A.Z, B.Z) + 1.0f)));
		if (Away < Nearest)
		{
			Nearest = Away;
			Best = Middle;
		}
	}
	const bool bWanted = GWildFireNear.GetValueOnGameThread() != 0 && Nearest < (bNearRuns ? WildFireNearEnds : WildFireNearStarts);
	NearOn = FMath::Clamp(NearOn + (bWanted && NearRan > 0.7f ? Delta / 0.9f : bWanted ? 0.0f : -Delta / 0.6f), 0.0f, 1.0f);
	if (!bWanted && NearOn <= 0.0f)
	{
		bNearRuns = false;
		return;
	}
	const FIntVector Half(Plan.X / 2, Plan.Y / 2, 0);
	if (bWanted)
	{
		// Toward the eye from there, so that what it looks through is in it as well.
		const FVector2f Aim = FMath::Lerp(FVector2f(Best.X, Best.Y), Ahead, 0.45f);
		const FIntVector Goal(FMath::RoundToInt32(Aim.X / Plan.Cell) - Half.X, FMath::RoundToInt32(Aim.Y / Plan.Cell) - Half.Y, 0);
		if (!bNearRuns)
		{
			bNearRuns = true;
			NearRan = 0.0f;
			NearLow = Goal;
			Frame.Near.bFresh = true;
			bSolidsKnown = false;
			Asked.Reset();
		}
		else
		{
			// It follows when it is 1.5 m off, at a run at most: what comes in at its rim needs a moment to catch.
			const FIntVector Off = Goal - NearLow;
			const int32 Most = FMath::Max(1, FMath::CeilToInt32(9.0f * Delta / Plan.Cell));
			const int32 Slack = FMath::RoundToInt32(1.5f / Plan.Cell);
			const auto Go = [Most, Slack](int32 Far) { return FMath::Abs(Far) <= Slack ? 0 : FMath::Clamp(Far - FMath::Sign(Far) * Slack, -Most, Most); };
			const FIntVector By(Go(Off.X), Go(Off.Y), 0);
			if (FMath::Max(FMath::Abs(Off.X), FMath::Abs(Off.Y)) > Plan.X / 2)
			{
				// Somewhere else altogether.
				NearLow = Goal;
				NearRan = 0.0f;
				NearOn = 0.0f;
				Frame.Near.bFresh = true;
				bSolidsKnown = false;
				Asked.Reset();
			}
			else
			{
				NearLow += By;
				Frame.Near.Shift = By;
			}
		}
	}
	NearRan += Delta;
	Frame.Near.Low = FVector3f(NearLow) * Plan.Cell;
	// A slow frame is worked out in two steps, a very slow one goes a little slower.
	const float All = FMath::Clamp(Delta, WildFirePlan::NearShortest, 0.08f);
	const int32 Count = All > WildFirePlan::NearLongest * 1.3f ? 2 : 1;
	for (int32 I = 0; I < Count; ++I)
	{
		Frame.Near.Steps.Add(All / static_cast<float>(Count));
	}
	NearSteps += Count;
}

void UWildFireSubsystem::TendSmoke(const FVector3f& Eye, float Delta, FWildFireFrame& Frame)
{
	constexpr WildFirePlan::FBoxSize Plan = WildFirePlan::Smoke;
	if (SinceFire > WildFireSmokeDrifts)
	{
		bSmokeRuns = false;
		return;
	}
	SmokeOwed = FMath::Min(SmokeOwed + Delta, 2.0f * WildFirePlan::SmokeStep);
	// Over the middle of what burns near the eye, and as far downwind as leaves the fire in it.
	FVector2f Sum = FVector2f::ZeroVector;
	float Weight = 0.0f;
	for (const FVector4f& Fire : Burning)
	{
		const float Share = Fire.W / (1.0f + FVector2f::DistSquared(FVector2f(Fire.X, Fire.Y), FVector2f(Eye.X, Eye.Y)) * 0.0004f);
		Sum += FVector2f(Fire.X, Fire.Y) * Share;
		Weight += Share;
	}
	const FVector2f Blow(static_cast<float>(Wind.X) * 0.01f, static_cast<float>(Wind.Y) * 0.01f);
	const FIntPoint Half(Plan.X / 2, Plan.Y / 2);
	if (Weight > 0.0f)
	{
		const FVector2f Aim = Sum / Weight + Blow.GetSafeNormal() * FMath::Min(45.0f, Blow.Size() * 14.0f);
		const FIntPoint Goal(FMath::RoundToInt32(Aim.X / Plan.Cell) - Half.X, FMath::RoundToInt32(Aim.Y / Plan.Cell) - Half.Y);
		const FIntPoint Off = Goal - SmokeLow;
		if (!bSmokeRuns || FMath::Max(FMath::Abs(Off.X), FMath::Abs(Off.Y)) > Plan.X * 3 / 4)
		{
			SmokeLow = Goal;
			Frame.Smoke.bFresh = true;
			SmokeOwed = WildFirePlan::SmokeStep;
			bSmokeRuns = true;
		}
		else if (SmokeOwed >= WildFirePlan::SmokeStep && FMath::Max(FMath::Abs(Off.X), FMath::Abs(Off.Y)) > 9)
		{
			// One cell a step: slower than one sees it go.
			const FIntPoint By(FMath::Sign(Off.X), FMath::Sign(Off.Y));
			SmokeLow += By;
			Frame.Smoke.Shift = FIntVector(By.X, By.Y, 0);
		}
	}
	if (bSmokeRuns && SmokeOwed >= WildFirePlan::SmokeStep)
	{
		SmokeOwed -= WildFirePlan::SmokeStep;
		Frame.Smoke.Steps.Add(WildFirePlan::SmokeStep);
		++SmokeSteps;
	}
	Frame.Smoke.Low = FVector3f(static_cast<float>(SmokeLow.X), static_cast<float>(SmokeLow.Y), 0.0f) * Plan.Cell;
}

FWildFireFill UWildFireSubsystem::LevelSolids(const FWildFireSolidsBox& Box) const
{
	// The level's simple collision, copied so that a worker can look at it.
	const float WideCm = Box.CellCm * static_cast<float>(Box.Cells.X);
	const float HighCm = Box.CellCm * static_cast<float>(Box.Cells.Z);
	TArray<FOverlapResult> Found;
	FCollisionObjectQueryParams Kinds;
	Kinds.AddObjectTypesToQuery(ECC_WorldStatic);
	Kinds.AddObjectTypesToQuery(ECC_WorldDynamic);
	GetWorld()->OverlapMultiByObjectType(Found, Box.Middle() + FVector(0.0, 0.0, 0.5 * static_cast<double>(HighCm)), FQuat::Identity, Kinds,
		FCollisionShape::MakeBox(FVector3f(0.5f * WideCm, 0.5f * WideCm, HighCm)));
	TArray<FWildFireSolid> Pieces;
	TSet<const UPrimitiveComponent*> Seen;
	for (const FOverlapResult& Hit : Found)
	{
		UPrimitiveComponent* const Part = Hit.GetComponent();
		if (!Part || Seen.Contains(Part))
		{
			continue;
		}
		Seen.Add(Part);
		const UBodySetup* const Body = Part->GetBodySetup();
		if (!Body)
		{
			continue;
		}
		const FTransform Place = Part->GetComponentTransform();
		const FVector Scale = Place.GetScale3D();
		const FTransform Stiff(Place.GetRotation(), Place.GetLocation());
		const auto Add = [&Pieces](TArray<FPlane>&& Planes, const FTransform& Where, const FBox& Local)
		{
			FWildFireSolid& Piece = Pieces.AddDefaulted_GetRef();
			for (const FPlane& Plane : Planes)
			{
				Piece.Planes.Add(FPlane(Where.TransformPosition(Plane.GetNormal() * Plane.W), Where.TransformVectorNoScale(Plane.GetNormal())));
			}
			Piece.Around = Local.TransformBy(Where);
		};
		for (const FKBoxElem& Elem : Body->AggGeom.BoxElems)
		{
			const FVector Half = FVector(Elem.X, Elem.Y, Elem.Z) * 0.5 * Scale.GetAbs();
			const FTransform Where = FTransform(Elem.Rotation, Elem.Center * Scale) * Stiff;
			TArray<FPlane> Sides = {FPlane(FVector::ForwardVector, Half.X), FPlane(-FVector::ForwardVector, Half.X), FPlane(FVector::RightVector, Half.Y),
				FPlane(-FVector::RightVector, Half.Y), FPlane(FVector::UpVector, Half.Z), FPlane(-FVector::UpVector, Half.Z)};
			Add(MoveTemp(Sides), Where, FBox(-Half, Half));
		}
		for (const FKConvexElem& Elem : Body->AggGeom.ConvexElems)
		{
			TArray<FPlane> Sides;
			Elem.GetPlanes(Sides);
			if (Sides.IsEmpty() || !Scale.AllComponentsEqual(0.001))
			{
				continue;
			}
			for (FPlane& Side : Sides)
			{
				Side.W *= Scale.X;
			}
			Add(MoveTemp(Sides), Elem.GetTransform() * Stiff, FBox(Elem.ElemBox.Min * Scale, Elem.ElemBox.Max * Scale));
		}
		for (const FKSphylElem& Elem : Body->AggGeom.SphylElems)
		{
			const FTransform Where = FTransform(Elem.Rotation, Elem.Center * Scale) * Stiff;
			FWildFireSolid& Piece = Pieces.AddDefaulted_GetRef();
			Piece.A = Where.TransformPosition(FVector(0.0, 0.0, 0.5 * static_cast<double>(Elem.Length) * Scale.Z));
			Piece.B = Where.TransformPosition(FVector(0.0, 0.0, -0.5 * static_cast<double>(Elem.Length) * Scale.Z));
			Piece.Fat = static_cast<double>(Elem.Radius) * Scale.X;
			Piece.Around += Piece.A;
			Piece.Around += Piece.B;
			Piece.Around = Piece.Around.ExpandBy(Piece.Fat);
		}
	}
	// How high the ground is, every 16 cells.
	constexpr int32 Every = 16;
	const int32 NetX = Box.Cells.X / Every + 1;
	const int32 NetY = Box.Cells.Y / Every + 1;
	TArray<double> Net;
	Net.SetNumUninitialized(NetX * NetY);
	for (int32 I = 0; I < Net.Num(); ++I)
	{
		const FVector3f At = ToField(Box.Low + FVector(I % NetX, I / NetX, 0.0) * (static_cast<double>(Every) * static_cast<double>(Box.CellCm)));
		const int32 X = FMath::Clamp(FMath::FloorToInt32(At.X) - MapLow.X, 0, WildFireAcross - 1);
		const int32 Y = FMath::Clamp(FMath::FloorToInt32(At.Y) - MapLow.Y, 0, WildFireAcross - 1);
		Net[I] = Origin.Z + static_cast<double>(GroundCells[Y * WildFireAcross + X]) * 100.0;
	}
	return [Pieces = MoveTemp(Pieces), Net = MoveTemp(Net), NetX, Box](TArray<uint8>& Solid)
	{
		Solid.SetNumZeroed(Box.Cells.X * Box.Cells.Y * Box.Cells.Z);
		const double Cell = static_cast<double>(Box.CellCm);
		for (const FWildFireSolid& Piece : Pieces)
		{
			const int32 X0 = FMath::Max(0, FMath::FloorToInt32((Piece.Around.Min.X - Box.Low.X) / Cell) - 1);
			const int32 X1 = FMath::Min(Box.Cells.X - 1, FMath::FloorToInt32((Piece.Around.Max.X - Box.Low.X) / Cell) + 1);
			const int32 Y0 = FMath::Max(0, FMath::FloorToInt32((Piece.Around.Min.Y - Box.Low.Y) / Cell) - 1);
			const int32 Y1 = FMath::Min(Box.Cells.Y - 1, FMath::FloorToInt32((Piece.Around.Max.Y - Box.Low.Y) / Cell) + 1);
			for (int32 Y = Y0; Y <= Y1; ++Y)
			{
				for (int32 X = X0; X <= X1; ++X)
				{
					const double Foot = Net[(Y / Every) * NetX + X / Every];
					const int32 Z0 = FMath::Max(0, FMath::FloorToInt32((Piece.Around.Min.Z - Foot) / Cell));
					const int32 Z1 = FMath::Min(Box.Cells.Z - 1, FMath::FloorToInt32((Piece.Around.Max.Z - Foot) / Cell));
					// What only lies under the feet is the ground itself.
					if (Z1 < 1)
					{
						continue;
					}
					for (int32 Z = Z0; Z <= Z1; ++Z)
					{
						const FVector At(Box.Low.X + (static_cast<double>(X) + 0.5) * Cell, Box.Low.Y + (static_cast<double>(Y) + 0.5) * Cell, Foot + (static_cast<double>(Z) + 0.5) * Cell);
						// A thin wall is never thinner than a cell.
						if (Piece.Holds(At, 0.5 * Cell))
						{
							Solid[(Z * Box.Cells.Y + Y) * Box.Cells.X + X] = 255;
						}
					}
				}
			}
		}
	};
}

void UWildFireSubsystem::TendSolids(float Delta, FWildFireFrame& Frame)
{
	if (!bNearRuns)
	{
		return;
	}
	constexpr WildFirePlan::FBoxSize Plan = WildFirePlan::Near;
	if (Asked.IsValid() && Asked->bDone.load(std::memory_order_acquire))
	{
		const int32 Whole = Plan.X * Plan.Y * Plan.Z;
		if (ensureMsgf(Asked->Solid.Num() == Whole, TEXT("The near fire's box is %d cells, not %d"), Whole, Asked->Solid.Num()))
		{
			Frame.Solids.SetNumUninitialized(Whole / 4);
			FMemory::Memcpy(Frame.Solids.GetData(), Asked->Solid.GetData(), static_cast<SIZE_T>(Whole));
			SolidsLow = Asked->Low;
			bSolidsKnown = true;
		}
		Asked.Reset();
	}
	Frame.SolidsShift = NearLow - SolidsLow;
	SolidsAge += Delta;
	const FIntVector Off = NearLow - SolidsLow;
	const bool bFar = FMath::Max(FMath::Abs(Off.X), FMath::Abs(Off.Y)) > FMath::RoundToInt32(1.0f / Plan.Cell);
	if (Asked.IsValid() || (bSolidsKnown && !bFar && SolidsAge < 0.4f))
	{
		return;
	}
	FWildFireSolidsBox Box;
	Box.CellCm = Plan.Cell * 100.0f;
	Box.Cells = FIntVector(Plan.X, Plan.Y, Plan.Z);
	Box.Low = ToWorld(FVector3f(NearLow) * Plan.Cell);
	{
		const FVector3f Middle = ToField(Box.Middle());
		const int32 X = FMath::Clamp(FMath::FloorToInt32(Middle.X) - MapLow.X, 0, WildFireAcross - 1);
		const int32 Y = FMath::Clamp(FMath::FloorToInt32(Middle.Y) - MapLow.Y, 0, WildFireAcross - 1);
		Box.Low.Z = Origin.Z + static_cast<double>(GroundCells[Y * WildFireAcross + X]) * 100.0;
	}
	const uint64 Key = SolidsKey ? SolidsKey(Box) : 0;
	const bool bSame = SolidsKey ? Key == SolidsSeen : SolidsAge < 1.0f;
	if (bSolidsKnown && !bFar && bSame)
	{
		SolidsAge = SolidsKey ? 0.0f : SolidsAge;
		return;
	}
	SolidsSeen = Key;
	SolidsAge = 0.0f;
	Asked = MakeShared<FNearSolids, ESPMode::ThreadSafe>();
	Asked->Low = NearLow;
	UE::Tasks::Launch(TEXT("WildFireSolids"), [To = Asked, Fill = Solids ? Solids(Box) : LevelSolids(Box), Whole = Plan.X * Plan.Y * Plan.Z]()
	{
		if (Fill)
		{
			Fill(To->Solid);
		}
		if (To->Solid.Num() != Whole)
		{
			To->Solid.SetNumZeroed(Whole);
		}
		To->bDone.store(true, std::memory_order_release);
	}, UE::Tasks::ETaskPriority::BackgroundNormal);
}

float UWildFireSubsystem::GroundUnder(const FVector3f& Field) const
{
	if (GroundCells.Num() != WildFireAcross * WildFireAcross)
	{
		return Field.Z;
	}
	const int32 X = FMath::Clamp(FMath::FloorToInt32(Field.X) - MapLow.X, 0, WildFireAcross - 1);
	const int32 Y = FMath::Clamp(FMath::FloorToInt32(Field.Y) - MapLow.Y, 0, WildFireAcross - 1);
	return GroundCells[Y * WildFireAcross + X];
}

void UWildFireSubsystem::TendShapes(const FVector& Eye, float Delta)
{
	const auto NameOf = [this](const FShape& Shape, int32 I) { return TPair<TWeakObjectPtr<const UObject>, int64>(this, Shape.Number * (WildFireShapeFlames + 1) + I); };
	const FVector3f Low = FVector3f(NearLow) * WildFirePlan::Near.Cell;
	const float Wide = static_cast<float>(WildFirePlan::Near.X) * WildFirePlan::Near.Cell;
	for (auto It = Shapes.CreateIterator(); It; ++It)
	{
		FShape& Shape = It.Value();
		const FWildFireBody& Body = Shape.Said.Body;
		const float Burn = It.Key().Key.IsValid() ? FMath::Clamp(Shape.Said.Burn, 0.0f, 1.0f) : 0.0f;
		const FVector Middle = (Body.A + Body.B) * 0.5;
		const double Away = FVector::Dist(Eye, Middle);
		Shape.bFar = Away > (Shape.bFar ? 2600.0 : 3200.0);
		Shape.Trail += (Body.Speed - Shape.Trail) * (1.0 - FMath::Exp(-6.0 * static_cast<double>(Delta)));
		const FVector3f In = ToField(Middle);
		Shape.High = bPlaced ? In.Z - GroundUnder(In) : 0.0f;
		const double Fat = static_cast<double>(Body.FatCm);
		const double Upright = FMath::Abs(Body.B.Z - Body.A.Z);
		const double Span = FVector::Dist(Body.A, Body.B) + 2.0 * Fat;
		const int32 Count = Burn <= 0.0f ? 0 : Shape.bFar ? 1 : Shape.Said.bAir ? WildFireShapeFlames : FMath::Clamp(FMath::RoundToInt32(Span / 55.0), 2, WildFireShapeFlames);
		for (int32 I = 0; I <= WildFireShapeFlames; ++I)
		{
			// The last is the big one that stands for all of it from afar: another flame altogether, so that one fades into the other.
			if (Shape.bFar ? Count == 0 || I != WildFireShapeFlames : I >= Count)
			{
				if (FFlame* Out = Flames.Find(NameOf(Shape, I)))
				{
					Out->TallCm = 0.0f;
				}
				continue;
			}
			// Always at the same places of it, or they would jump about.
			FRandomStream Place(static_cast<int32>(Shape.Number * 97 + I * 7));
			const double Along = (static_cast<double>(I) + 0.5) / static_cast<double>(Count);
			const double Turn = 2.399963 * static_cast<double>(I) + static_cast<double>(Place.FRand());
			const FVector Side(FMath::Cos(Turn), FMath::Sin(Turn), 0.0);
			FVector Foot = FMath::Lerp(Body.A, Body.B, Along);
			double Tall;
			double Broad;
			if (Shape.bFar)
			{
				Foot = Middle - FVector(0.0, 0.0, 0.5 * Upright + 0.9 * Fat);
				Tall = FMath::Max(0.75 * (Upright + 2.0 * Fat), 1.6 * Fat);
				Broad = Shape.Said.bAir ? 1.5 * Fat : 2.4 * Fat;
			}
			else if (Shape.Said.bAir)
			{
				Foot += Side * (Fat * 0.72 * FMath::Sqrt(Along)) - FVector(0.0, 0.0, Fat * (0.15 + 0.5 * static_cast<double>(Place.FRand())));
				Tall = Fat * (0.9 + 0.5 * static_cast<double>(Place.FRand()));
				Broad = 0.75 * Fat;
			}
			else
			{
				Foot += Side * (Fat * 0.5) - FVector(0.0, 0.0, Fat * 0.4);
				Tall = FMath::Clamp(0.42 * Span, 35.0, 260.0) * (0.75 + 0.5 * static_cast<double>(Place.FRand()));
				Broad = FMath::Max(2.0 * Fat, 0.4 * Tall);
			}
			Tall = FMath::Max(Tall * FMath::Sqrt(static_cast<double>(Burn)), 10.0);
			const TPair<TWeakObjectPtr<const UObject>, int64> Name = NameOf(Shape, I);
			const bool bNew = !Flames.Contains(Name);
			FFlame& Flame = Flames.FindOrAdd(Name);
			Flame.Turn = bNew ? Place.FRand() : Flame.Turn;
			Flame.Foot = Foot;
			Flame.TallCm = static_cast<float>(Tall);
			Flame.WideCm = static_cast<float>(Broad);
			Flame.bLoose = true;
			// Hot gas climbs its own height in well under a second, and by then what it came from is somewhere else.
			Flame.Lean = (Shape.Trail * (-0.28 * FMath::Sqrt(Tall * 0.01))).GetClampedToMaxSize2D(1.5 * Tall);
			// Where the near fire is worked out round it, that is what is seen.
			const FVector3f At = ToField(Foot);
			const float Rim = FMath::Min(FMath::Min(At.X - Low.X, Low.X + Wide - At.X), FMath::Min(At.Y - Low.Y, Low.Y + Wide - At.Y));
			const float Over = bPlaced ? At.Z - GroundUnder(At) : 0.0f;
			// On somebody who runs a few stay: the wind of it tears the others off.
			const float Most = Shape.Said.bAir ? 1.0f : 1.0f - 0.6f * FMath::Clamp(static_cast<float>(Shape.Trail.Size2D()) / 250.0f, 0.0f, 1.0f);
			Flame.Hushed = bNearRuns ? Most * NearOn * FMath::SmoothStep(1.2f, 2.2f, Rim) * (1.0f - FMath::SmoothStep(2.8f, 3.8f, Over)) : 0.0f;
		}
		if (Burn <= 0.0f)
		{
			It.RemoveCurrent();
		}
	}
}

void UWildFireSubsystem::TendBodies(FWildFireFrame& Frame)
{
	ShapesNear = 0;
	if (!bNearRuns)
	{
		return;
	}
	constexpr WildFirePlan::FBoxSize Plan = WildFirePlan::Near;
	const FVector3f Low = FVector3f(NearLow) * Plan.Cell;
	const FVector Corner = ToWorld(Low);
	const FVector Size(static_cast<double>(Plan.X) * static_cast<double>(Plan.Cell) * 100.0, static_cast<double>(Plan.Y) * static_cast<double>(Plan.Cell) * 100.0, 0.0);
	const FBox Around(FVector(Corner.X, Corner.Y, Origin.Z + static_cast<double>(LowestGround) * 100.0 - 200.0), FVector(Corner.X, Corner.Y, Origin.Z + static_cast<double>(HighestGround) * 100.0 + 800.0) + Size);
	const FVector Middle = Around.GetCenter();
	const auto Tell = [this, &Frame](const FWildFireBody& Body, float Burn, bool bAir)
	{
		// Heights in the box count from the ground under each.
		const FVector3f A = ToField(Body.A);
		const FVector3f Down(0.0f, 0.0f, GroundUnder(A));
		Frame.Bodies.Add({A - Down, ToField(Body.B) - Down, Body.FatCm * 0.01f, FVector3f(Body.Speed * 0.01), Burn, bAir});
	};
	// What burns comes first, or it would go out in a crowd.
	TArray<const FShape*> Lit;
	for (const TPair<TPair<TWeakObjectPtr<const UObject>, int64>, FShape>& Pair : Shapes)
	{
		if (Pair.Value.Said.Burn > 0.0f && Around.ExpandBy(FVector(100.0, 100.0, 0.0)).IsInsideXY((Pair.Value.Said.Body.A + Pair.Value.Said.Body.B) * 0.5) && Pair.Value.High < 6.5f)
		{
			Lit.Add(&Pair.Value);
		}
	}
	Lit.Sort([&Middle](const FShape& Left, const FShape& Right) { return FVector::DistSquared2D(Left.Said.Body.A, Middle) < FVector::DistSquared2D(Right.Said.Body.A, Middle); });
	for (int32 I = 0; I < FMath::Min(Lit.Num(), WildFireMostShapes); ++I)
	{
		Tell(Lit[I]->Said.Body, FMath::Clamp(Lit[I]->Said.Burn, 0.0f, 1.0f), Lit[I]->Said.bAir);
		++ShapesNear;
	}
	TArray<FWildFireBody> Near;
	if (Bodies)
	{
		Bodies(Around, Near);
	}
	else
	{
		for (TActorIterator<APawn> It(GetWorld()); It; ++It)
		{
			if (!Around.IsInside(It->GetActorLocation()))
			{
				continue;
			}
			float Radius = 0.0f;
			float Half = 0.0f;
			It->GetSimpleCollisionCylinder(Radius, Half);
			FWildFireBody Body;
			Body.FatCm = FMath::Max(12.0f, Radius * 0.8f);
			const FVector Up(0.0, 0.0, static_cast<double>(FMath::Max(1.0f, Half - Body.FatCm)));
			Body.A = It->GetActorLocation() - Up;
			Body.B = It->GetActorLocation() + Up;
			Body.Speed = It->GetVelocity();
			Near.Add(Body);
		}
	}
	Near.Sort([&Middle](const FWildFireBody& Left, const FWildFireBody& Right) { return FVector::DistSquared2D(Left.A, Middle) < FVector::DistSquared2D(Right.A, Middle); });
	for (int32 I = 0; I < Near.Num() && Frame.Bodies.Num() < FWildFireGpu::MostBodies; ++I)
	{
		Tell(Near[I], 0.0f, false);
	}
}

// ---------------------------------------------------------------------------
// What is seen.

void UWildFireSubsystem::Draw(const FVector3f& Eye)
{
	FBox2f Round(ForceInit);
	const bool bFlames = SinceFire < static_cast<float>(WildFireFlamesDie) && (FireBox.bIsValid || ShapesNear > 0);
	if (ShapesNear > 0)
	{
		const FVector2f Corner(static_cast<float>(NearLow.X) * WildFirePlan::Near.Cell, static_cast<float>(NearLow.Y) * WildFirePlan::Near.Cell);
		Round += FBox2f(Corner, Corner + FVector2f(static_cast<float>(WildFirePlan::Near.X), static_cast<float>(WildFirePlan::Near.Y)) * WildFirePlan::Near.Cell);
	}
	const bool bSmoke = bSmokeRuns && GWildFireSmoke.GetValueOnGameThread() > 0.0f;
	if (FireBox.bIsValid)
	{
		Round += FireBox.ExpandBy(4.0f + 3.0f * Tallest);
	}
	if (BurntBox.bIsValid)
	{
		Round += BurntBox.ExpandBy(2.0f);
	}
	float High = HighestGround + 1.0f + (bFlames ? 3.4f * FMath::Max(Tallest, ShapesNear > 0 ? 2.4f : 0.0f) + 1.0f : 0.0f);
	if (bSmoke)
	{
		const FVector2f Low(static_cast<float>(SmokeLow.X) * WildFirePlan::Smoke.Cell, static_cast<float>(SmokeLow.Y) * WildFirePlan::Smoke.Cell);
		Round += FBox2f(Low, Low + FVector2f(static_cast<float>(WildFirePlan::Smoke.X), static_cast<float>(WildFirePlan::Smoke.Y)) * WildFirePlan::Smoke.Cell);
		High = FMath::Max(High, HighestGround + static_cast<float>(WildFirePlan::Smoke.Z) * WildFirePlan::Smoke.Cell);
	}
	const FVector2f Map(static_cast<float>(MapLow.X), static_cast<float>(MapLow.Y));
	if (Round.bIsValid)
	{
		// The map ends somewhere; past it there is nothing to see.
		Round = Round.Overlap(FBox2f(Map, Map + FVector2f(static_cast<float>(WildFireAcross), static_cast<float>(WildFireAcross))));
	}
	bShown = Round.bIsValid && Round.GetSize().GetMin() > 0.01f;
	FireMesh->SetVisibility(bShown);
	if (!bShown)
	{
		return;
	}
	const FVector3f Low(Round.Min.X, Round.Min.Y, LowestGround - 1.0f);
	const FVector3f Top(Round.Max.X, Round.Max.Y, High);
	FireMesh->SetWorldTransform(FTransform(FQuat::Identity, ToWorld((Low + Top) * 0.5f), FVector(Top - Low)));
	const auto Three = [this](const TCHAR* Name, const FVector3f& Value) { FireOwn->SetVectorParameterValue(Name, FLinearColor(Value.X, Value.Y, Value.Z)); };
	Three(TEXT("Low"), Low);
	Three(TEXT("High"), Top);
	Three(TEXT("NearLow"), FVector3f(static_cast<float>(NearLow.X), static_cast<float>(NearLow.Y), 0.0f) * WildFirePlan::Near.Cell);
	Three(TEXT("SmokeLow"), FVector3f(static_cast<float>(SmokeLow.X), static_cast<float>(SmokeLow.Y), 0.0f) * WildFirePlan::Smoke.Cell);
	Three(TEXT("MapLow"), FVector3f(Map.X, Map.Y, 0.0f));
	FireOwn->SetVectorParameterValue(TEXT("SunLight"), SunLight);
	FireOwn->SetVectorParameterValue(TEXT("SkyLight"), SkyLight);
	const auto One = [this](const TCHAR* Name, float Value) { FireOwn->SetScalarParameterValue(Name, Value); };
	One(TEXT("NearOn"), FMath::SmoothStep(0.0f, 1.0f, NearOn));
	One(TEXT("Moment"), static_cast<float>((Moment + WildFirePlan::Moments - 1) % WildFirePlan::Moments));
	One(TEXT("Windy"), FMath::Clamp(static_cast<float>(Wind.Size2D()) / 300.0f, 0.0f, 1.0f));
	One(TEXT("Clock"), Clock);
	// Only burnt ground: nothing to walk through.
	One(TEXT("Steps"), bFlames || bSmoke ? FMath::Clamp(GWildFireSteps.GetValueOnGameThread(), 24.0f, 400.0f) : 0.0f);
	One(TEXT("Bright"), GWildFireBright.GetValueOnGameThread());
	One(TEXT("Clear"), bSmoke ? FMath::Clamp(GWildFireSmoke.GetValueOnGameThread(), 0.0f, 3.0f) : 0.0f);
	One(TEXT("SunLow"), FMath::Clamp(ToSun.Z, 0.0f, 1.0f));
}

void UWildFireSubsystem::DrawFlames(const FVector& Eye, float Delta)
{
	FlamesShown = 0;
	TArray<TPair<double, FFlame*>> Seen;
	for (auto It = Flames.CreateIterator(); It; ++It)
	{
		FFlame& Flame = It.Value();
		const bool bLives = Flame.TallCm > 0.0f && It.Key().Key.IsValid();
		Flame.Shown = FMath::Clamp(Flame.Shown + (bLives ? Delta : -Delta) / 0.7f, 0.0f, 1.0f);
		UStaticMeshComponent* Mesh = Flame.Mesh.Get();
		if (!bLives && Flame.Shown <= 0.0f)
		{
			if (Mesh)
			{
				Mesh->DestroyComponent();
			}
			It.RemoveCurrent();
			continue;
		}
		// Farther than a hundred times its height it is a few points of light, which the lamp's own glow stands for.
		const double Away = FVector::Dist(Eye, Flame.Foot);
		if (Away < FMath::Clamp(static_cast<double>(Flame.TallCm) * 100.0, 12000.0, 40000.0) && Flame.Hushed < 0.99f)
		{
			Seen.Emplace(Away, &Flame);
		}
		else if (Mesh)
		{
			Mesh->SetVisibility(false);
		}
	}
	Seen.Sort([](const TPair<double, FFlame*>& Left, const TPair<double, FFlame*>& Right) { return Left.Key < Right.Key; });
	for (const TPair<double, FFlame*>& Pair : Seen)
	{
		FFlame& Flame = *Pair.Value;
		UStaticMeshComponent* Mesh = Flame.Mesh.Get();
		if (FlamesShown >= WildFireMostFlames)
		{
			if (Mesh)
			{
				Mesh->SetVisibility(false);
			}
			continue;
		}
		if (!Mesh)
		{
			TObjectPtr<UMaterialInstanceDynamic> Own;
			Mesh = MakeCube(FlameMaterial, Own);
			Flame.Mesh = Mesh;
			Flame.Material = Own.Get();
			const float Metres = Flame.TallCm * 0.01f / 2.3f;
			Own->SetScalarParameterValue(TEXT("Kind"), Metres < 0.54f ? 0.0f : Metres < 1.17f ? 1.0f : Metres < 2.5f ? 2.0f : 3.0f);
			Own->SetScalarParameterValue(TEXT("Back"), FMath::FloorToFloat(Flame.Turn * 36.0f));
		}
		if (Flame.TallCm > 0.0f)
		{
			// Room for it to leap: it fills less than half of it most of the time.
			const float Tall = Flame.TallCm * 0.01f * 2.4f;
			const float Stretch = FMath::Clamp(Flame.WideCm / FMath::Max(Flame.TallCm * 0.52f, 1.0f), 0.6f, 2.5f);
			const float Wide = 0.26f * Tall * FMath::Max(Stretch, 1.0f);
			// Its box has room for the way it leans.
			const FRotator Turned(0.0f, Flame.Turn * 360.0f, 0.0f);
			const FVector Lean = Turned.UnrotateVector(FVector(Flame.Lean.X, Flame.Lean.Y, 0.0) * 0.01);
			const FVector2f Off(static_cast<float>(Lean.X), static_cast<float>(Lean.Y));
			const FVector Middle = Flame.Foot + Turned.RotateVector(FVector(Lean.X * 50.0, Lean.Y * 50.0, static_cast<double>(Tall) * 50.0));
			Mesh->SetWorldTransform(FTransform(Turned, Middle, FVector(2.0f * Wide + FMath::Abs(Off.X), 2.0f * Wide + FMath::Abs(Off.Y), Tall)));
			if (UMaterialInstanceDynamic* Own = Flame.Material.Get())
			{
				Own->SetScalarParameterValue(TEXT("Wide"), Wide);
				Own->SetScalarParameterValue(TEXT("Tall"), Tall);
				Own->SetScalarParameterValue(TEXT("Stretch"), Stretch);
				Own->SetScalarParameterValue(TEXT("Loose"), Flame.bLoose ? 1.0f : 0.0f);
				Own->SetVectorParameterValue(TEXT("Lean"), FLinearColor(Off.X, Off.Y, 0.0f));
			}
		}
		if (UMaterialInstanceDynamic* Own = Flame.Material.Get())
		{
			Own->SetScalarParameterValue(TEXT("Moment"), static_cast<float>((Moment + WildFirePlan::Moments - 1) % WildFirePlan::Moments));
			Own->SetScalarParameterValue(TEXT("Clock"), Clock + Flame.Turn * 50.0f);
			Own->SetScalarParameterValue(TEXT("Bright"), GWildFireBright.GetValueOnGameThread());
			Own->SetScalarParameterValue(TEXT("There"), Flame.Shown * (1.0f - Flame.Hushed));
		}
		Mesh->SetVisibility(true);
		++FlamesShown;
	}
}

void UWildFireSubsystem::TendEmbers(const FVector3f& Eye, float Delta)
{
	const float Share = FMath::Clamp(GWildFireEmbers.GetValueOnGameThread(), 0.0f, 4.0f);
	const FVector3f Blow(static_cast<float>(Wind.X) * 0.01f, static_cast<float>(Wind.Y) * 0.01f, 0.0f);
	// Where they come from: any fire within sight, the big ones more often.
	float Rate = 0.0f;
	for (const FVector4f& Fire : Burning)
	{
		Rate += 0.35f * Fire.W;
	}
	EmbersOwed = FMath::Min(EmbersOwed + FMath::Min(Rate, 110.0f) * Share * Delta, 20.0f);
	for (int32 Tries = 0; EmbersOwed >= 1.0f && !Burning.IsEmpty() && Tries < 60; ++Tries)
	{
		const FVector4f& Fire = Burning[Random.RandHelper(Burning.Num())];
		if (Random.FRand() * FMath::Max(Tallest, 0.1f) > Fire.W || FVector3f::DistSquared(FVector3f(Fire.X, Fire.Y, Fire.Z), Eye) > FMath::Square(140.0f))
		{
			continue;
		}
		EmbersOwed -= 1.0f;
		if (Embers.Num() >= WildFireMostEmbers * FMath::Max(1.0f, Share))
		{
			break;
		}
		FEmber& Ember = Embers.AddDefaulted_GetRef();
		Ember.At = FVector3f(Fire.X + Random.FRandRange(-0.5f, 0.5f), Fire.Y + Random.FRandRange(-0.5f, 0.5f), Fire.Z + Fire.W * Random.FRandRange(0.2f, 0.8f));
		Ember.Speed = FVector3f(Random.FRandRange(-0.6f, 0.6f), Random.FRandRange(-0.6f, 0.6f), Random.FRandRange(1.2f, 3.8f) * FMath::Sqrt(FMath::Clamp(Fire.W, 0.4f, 4.0f)));
		Ember.Life = Random.FRandRange(0.9f, 4.5f);
		// Many specks, few flakes.
		Ember.Size = 0.004f + 0.014f * FMath::Pow(Random.FRand(), 3.0f);
		Ember.Seed = Random.FRand();
	}
	for (int32 I = Embers.Num() - 1; I >= 0; --I)
	{
		FEmber& Ember = Embers[I];
		Ember.Age += Delta;
		if (Ember.Age >= Ember.Life)
		{
			Embers.RemoveAtSwap(I);
			continue;
		}
		// Up with the hot air, slower as it cools, and round and round in it.
		const float T = Ember.Age * (2.5f + 3.0f * Ember.Seed) + Ember.Seed * 40.0f;
		const FVector3f Goal = Blow * 1.15f + FVector3f(1.5f * FMath::Sin(T), 1.5f * FMath::Cos(T * 0.83f), 2.6f * FMath::Exp(-0.55f * Ember.Age) + 0.5f * FMath::Sin(T * 1.7f));
		Ember.Speed += (Goal - Ember.Speed) * (1.0f - FMath::Exp(-1.9f * Delta));
		Ember.At += Ember.Speed * Delta;
	}
	if (Embers.IsEmpty() && !bEmbersUp)
	{
		return;
	}
	TArray<FTransform> Places;
	Places.Reserve(Embers.Num());
	for (const FEmber& Ember : Embers)
	{
		// Drawn out along its way as far as it goes while a shutter is open; never thinner than a screen can show.
		const float Away = FVector3f::Dist(Ember.At, Eye);
		const float Thick = FMath::Max(Ember.Size, Away * 0.0009f);
		const float Long = Thick + Ember.Speed.Size() * 0.012f;
		Places.Emplace(FRotationMatrix::MakeFromX(FVector(Ember.Speed)).ToQuat(), ToWorld(Ember.At), FVector(Long, Thick, Thick));
	}
	if (EmberMesh->GetInstanceCount() != Places.Num())
	{
		EmberMesh->ClearInstances();
		EmberMesh->AddInstances(Places, false, true);
	}
	else if (!Places.IsEmpty())
	{
		EmberMesh->BatchUpdateInstancesTransforms(0, Places, true, false, true);
	}
	for (int32 I = 0; I < Embers.Num(); ++I)
	{
		const FEmber& Ember = Embers[I];
		const float Away = FVector3f::Dist(Ember.At, Eye);
		// One too small to be drawn as small as it is, is dimmer instead.
		const float Thin = FMath::Square(FMath::Min(1.0f, Ember.Size / FMath::Max(Away * 0.0009f, 0.0001f)));
		const float Left = 1.0f - Ember.Age / Ember.Life;
		const float Heat = Left * (0.75f + 0.25f * FMath::Sin(Ember.Age * 21.0f + Ember.Seed * 90.0f)) * FMath::Lerp(0.35f, 1.0f, Thin);
		EmberMesh->SetCustomDataValue(I, 0, Heat, false);
	}
	EmberMesh->MarkRenderStateDirty();
	bEmbersUp = !Embers.IsEmpty();
}

void UWildFireSubsystem::TendLights(const FVector3f& Eye, float Delta)
{
	while (Lights.Num() < MostLights)
	{
		UPointLightComponent* Light = NewObject<UPointLightComponent>(Holder);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetIntensity(0.0f);
		Light->SetLightColor(FLinearColor(1.0f, 0.42f, 0.11f));
		Light->SetSourceRadius(60.0f);
		Light->SetCastShadows(Lights.Num() < 2);
		Light->SetupAttachment(Holder->GetRootComponent());
		Light->RegisterComponent();
		Light->SetVisibility(false);
		Lights.Add(Light);
	}
	LightHolds.SetNum(Lights.Num());
	if (Lights.IsEmpty())
	{
		return;
	}
	struct FBlock
	{
		FVector3f Sum = FVector3f::ZeroVector;
		float Weight = 0.0f;
		bool bTaken = false;
	};
	TMap<FIntPoint, FBlock> Blocks;
	for (const FVector4f& Fire : Burning)
	{
		FBlock& Block = Blocks.FindOrAdd(FIntPoint(FMath::FloorToInt32(Fire.X / WildFireLightBlock), FMath::FloorToInt32(Fire.Y / WildFireLightBlock)));
		Block.Sum += FVector3f(Fire.X, Fire.Y, Fire.Z + 0.6f * Fire.W) * Fire.W;
		Block.Weight += Fire.W;
	}
	for (int32 I = 0; I < Lights.Num(); ++I)
	{
		FLightHold& Hold = LightHolds[I];
		FBlock* Block = Hold.bHeld ? Blocks.Find(Hold.Block) : nullptr;
		if (Block)
		{
			Block->bTaken = true;
		}
		Hold.bHeld = Block != nullptr && I < MostLights;
	}
	for (int32 I = 0; I < Lights.Num(); ++I)
	{
		FLightHold& Hold = LightHolds[I];
		if (!Hold.bHeld && Hold.Shown <= 0.01f && I < MostLights)
		{
			// A free one goes to the biggest and nearest that has none.
			float Best = 0.0f;
			for (TPair<FIntPoint, FBlock>& Pair : Blocks)
			{
				const float Worth = Pair.Value.bTaken || Pair.Value.Weight <= 0.0f ? 0.0f : Pair.Value.Weight / (60.0f + FVector3f::DistSquared(Pair.Value.Sum / Pair.Value.Weight, Eye));
				if (Worth > Best)
				{
					Best = Worth;
					Hold.Block = Pair.Key;
					Hold.bHeld = true;
				}
			}
			if (Hold.bHeld)
			{
				Blocks[Hold.Block].bTaken = true;
			}
		}
		Hold.Shown = FMath::Clamp(Hold.Shown + (Hold.bHeld ? Delta : -Delta) / 0.6f, 0.0f, 1.0f);
		UPointLightComponent* const Light = Lights[I];
		const FBlock* const Block = Hold.bHeld ? Blocks.Find(Hold.Block) : nullptr;
		if (Block && Block->Weight > 0.0f)
		{
			// It wanders as the tongues do: what stands round it has shadows that never keep still.
			const float T = Clock + static_cast<float>(I) * 11.3f;
			const FVector3f Sway(0.35f * FMath::Sin(T * 7.1f) + 0.2f * FMath::Sin(T * 12.7f), 0.35f * FMath::Sin(T * 8.3f + 2.0f), 0.25f * FMath::Sin(T * 9.7f));
			const float Flicker = 1.0f + 0.13f * FMath::Sin(T * 9.1f) + 0.09f * FMath::Sin(T * 15.7f + 1.0f) + 0.06f * FMath::Sin(T * 27.1f + 2.0f);
			Light->SetWorldLocation(ToWorld(Block->Sum / Block->Weight + Sway));
			Light->SetAttenuationRadius(FMath::Clamp(700.0f + 220.0f * FMath::Sqrt(Block->Weight), 700.0f, 3000.0f));
			Light->SetIntensity(FMath::Min(14.0f + 5.0f * Block->Weight, 220.0f) * Flicker * Hold.Shown);
		}
		else
		{
			Light->SetIntensity(Light->Intensity * FMath::Max(0.0f, 1.0f - 4.0f * Delta));
		}
		Light->SetVisibility(Hold.Shown > 0.01f);
	}
}

void UWildFireSubsystem::LookForSun()
{
	for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
	{
		const UDirectionalLightComponent* Sun = Cast<UDirectionalLightComponent>(It->GetLightComponent());
		if (Sun && Sun->IsVisible())
		{
			ToSun = FVector3f(-Sun->GetForwardVector());
			const float Up = FMath::Clamp(ToSun.Z * 4.0f, 0.0f, 1.0f);
			SunLight = Sun->GetLightColor() * (1.6f * Up);
			SkyLight = FLinearColor(0.03f + 0.26f * Up, 0.034f + 0.30f * Up, 0.042f + 0.38f * Up);
			return;
		}
	}
	SunLight = FLinearColor::Black;
	SkyLight = FLinearColor(0.03f, 0.034f, 0.042f);
}

void UWildFireSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (GWildFireEnable.GetValueOnGameThread() == 0)
	{
		if (Holder)
		{
			Teardown();
			for (TPair<TPair<TWeakObjectPtr<const UObject>, int64>, FFlame>& Pair : Flames)
			{
				Pair.Value.Mesh.Reset();
				Pair.Value.Material.Reset();
			}
		}
		return;
	}
	if ((Owned.IsEmpty() && Flames.IsEmpty() && Shapes.IsEmpty() && Embers.IsEmpty() && !bShown && !bEmbersUp) || !EnsureScene())
	{
		return;
	}
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	const APlayerCameraManager* Camera = Player ? Player->PlayerCameraManager.Get() : nullptr;
	if (!Camera)
	{
		return;
	}
	const FVector EyeAt = Camera->GetCameraLocation();
	if (!bPlaced)
	{
		// The space it is worked out in begins at the first thing that burns, so that numbers stay small.
		const FWildFireSpot* First = nullptr;
		for (const TPair<TWeakObjectPtr<const UObject>, FOwned>& Pair : Owned)
		{
			First = !Pair.Value.Burning.IsEmpty() ? &Pair.Value.Burning[0] : !First && !Pair.Value.Burnt.IsEmpty() ? &Pair.Value.Burnt[0] : First;
		}
		FVector Start = First ? First->Where : FVector::ZeroVector;
		if (!First && !Shapes.IsEmpty())
		{
			const FWildFireBody& Body = Shapes.CreateConstIterator().Value().Said.Body;
			Start = Body.A.Z < Body.B.Z ? Body.A : Body.B;
		}
		if (First || !Shapes.IsEmpty())
		{
			// The middle of a square metre, if it is one: then each spot fills just its own.
			Origin = Start - FVector(50.0, 50.0, 0.0);
			const FVector3f Eye = ToField(EyeAt);
			MapLow = FIntPoint(FMath::RoundToInt32(Eye.X) - WildFireAcross / 2, FMath::RoundToInt32(Eye.Y) - WildFireAcross / 2);
			MapMoved = FIntPoint::ZeroValue;
			GroundCells.Init(0.0f, WildFireAcross * WildFireAcross);
			GroundTold.Init(0, WildFireAcross * WildFireAcross);
			GroundRow = -1;
			LowestGround = 0.0f;
			HighestGround = 0.0f;
			bPlaced = true;
			bFreshMap = true;
			bCellsNew = true;
		}
	}
	const float Delta = FMath::Min(DeltaTime, 0.1f) * Pace;
	if (!bDaylightSaid && FMath::FloorToInt32(Clock) != FMath::FloorToInt32(Clock + Delta))
	{
		LookForSun();
	}
	TendShapes(EyeAt, Delta);
	FWildFireFrame Frame;
	const FVector3f Eye = ToField(EyeAt);
	if (bPlaced)
	{
		FollowEye(Eye);
		RefreshGround();
		if (bCellsNew)
		{
			FillCells();
			Frame.Cells = Cells;
			bCellsNew = false;
		}
	}
	SinceFire = BurningCells > 0 || !Shapes.IsEmpty() ? 0.0f : SinceFire + Delta;
	const bool bIdle = SinceFire > WildFireSmokeDrifts && Flames.IsEmpty();
	Clock = bIdle && Clock > 600.0f ? 0.0f : Clock + Delta;
	if (Delta > 0.0f || !Frame.Cells.IsEmpty() || MapMoved != FIntPoint::ZeroValue || bFreshMap)
	{
		Frame.Clock = Clock;
		Frame.Wind = FVector2f(static_cast<float>(Wind.X), static_cast<float>(Wind.Y)) * 0.01f;
		Frame.Wind *= FMath::Min(1.0f, WildFireStrongestWind / FMath::Max(Frame.Wind.Size(), 0.01f));
		Frame.Sun = ToSun;
		// The front goes on thirty times a second; long after the last flame only the embers are left to go out.
		MapOwed += Delta;
		if (bPlaced && (bFreshMap || !Frame.Cells.IsEmpty() || MapMoved != FIntPoint::ZeroValue || (MapOwed >= 0.03f && SinceFire < WildFireSmokeDrifts)))
		{
			Frame.MapStep = FMath::Min(MapOwed, 0.1f);
			MapOwed = 0.0f;
			constexpr int32 PerMetre = WildFirePlan::MapTexels / WildFireAcross;
			Frame.MapShift = MapMoved * PerMetre;
			Frame.bFreshMap = bFreshMap;
			MapMoved = FIntPoint::ZeroValue;
			bFreshMap = false;
		}
		Frame.MapLow = FVector2f(static_cast<float>(MapLow.X), static_cast<float>(MapLow.Y));
		if (Delta > 0.0f && (SinceFire < static_cast<float>(WildFireFlamesDie) || !Flames.IsEmpty()))
		{
			// The very first time its fires have to grow before there is anything to take: faster, for a second.
			StockOwed = FMath::Min(StockOwed + Delta, 3.0f * WildFirePlan::StockStep);
			const int32 Most = StockSteps < WildFireWarmSteps ? 3 : 2;
			int32 Count = StockSteps < WildFireWarmSteps ? 3 : FMath::Min(Most, FMath::FloorToInt32(StockOwed / WildFirePlan::StockStep));
			Frame.Moment = Moment;
			Frame.Stock.bFresh = StockSteps == 0;
			for (; Count > 0; --Count)
			{
				Frame.Stock.Steps.Add(WildFirePlan::StockStep);
				StockOwed = FMath::Max(0.0f, StockOwed - WildFirePlan::StockStep);
				Moment = (Moment + 1) % WildFirePlan::Moments;
				++StockSteps;
			}
		}
		if (Delta > 0.0f && bPlaced)
		{
			const FVector3f Look(Camera->GetCameraRotation().Vector());
			TendNear(Eye, Look, Delta, Frame);
			TendSmoke(Eye, Delta, Frame);
			TendSolids(Delta, Frame);
			TendBodies(Frame);
		}
		// The stock needs a map to be there, even an empty one.
		if (!bPlaced && !bMapMade)
		{
			Frame.Cells.Init(0u, WildFireAcross * WildFireAcross);
			Frame.bFreshMap = true;
		}
		bMapMade = true;
		Gpu->Runs.Send(MoveTemp(Frame), {NearLook, StockLook, SmokeLook, MapLook, ReachLook});
	}
	if (bPlaced)
	{
		Draw(Eye);
		TendEmbers(Eye, Delta);
		TendLights(Eye, Delta);
	}
	DrawFlames(EyeAt, Delta);
}
