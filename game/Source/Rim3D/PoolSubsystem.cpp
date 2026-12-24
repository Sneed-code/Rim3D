#include "PoolSubsystem.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

#include "SimSubsystem.h"

#include "ColonySim/Map.h"
#include "ColonySim/Pools.h"
#include "ColonySim/Sim.h"

DEFINE_LOG_CATEGORY_STATIC(LogPools, Log, All);

namespace
{
	TAutoConsoleVariable<int32> GPoolEnable(TEXT("Pool.Enable"), 1, TEXT("Draw dug swimming pools (docs/design/pools.md)."));

	const TCHAR* const PoolTilePath = TEXT("/Game/Rim3D/Generated/Pools/Materials/MI_PL_Tile.MI_PL_Tile");
	const TCHAR* const PoolMosaicPath = TEXT("/Game/Rim3D/Generated/Pools/Materials/MI_PL_Mosaic.MI_PL_Mosaic");

	constexpr double PoolBandM = 0.30;       // the dark band under the edge
	constexpr double PoolSheetM = 2.0;       // the tiles' picture is this wide
	constexpr double PoolLaneHalfM = 0.10;
	constexpr double PoolLaneUpM = 0.004;    // the lane line over the floor's tiles
	constexpr int32 PoolLaneLeast = 8;       // a pool this long and PoolLaneLeastWide wide has lane lines
	constexpr int32 PoolLaneLeastWide = 3;
	constexpr double PoolLaneWidthM = 2.5;
	constexpr int32 PoolWaysX[4] = {1, 0, -1, 0};
	constexpr int32 PoolWaysY[4] = {0, 1, 0, -1};

	/** One part of a shell: quads facing the way they are told, in map metres. */
	struct FPoolSkin
	{
		TArray<FVector> Points;
		TArray<FVector> Normals;
		TArray<FVector2D> UVs;
		TArray<FProcMeshTangent> Tangents;
		TArray<int32> Triangles;

		/** A, B, C, D go round the quad; U runs along Along, V down the wall or along the floor's other way. */
		void Quad(const FVector& A, const FVector& B, const FVector& C, const FVector& D, const FVector& Facing, const FVector& Along)
		{
			const int32 First = Points.Num();
			const FVector Down = FVector::CrossProduct(Facing, Along);
			for (const FVector& P : {A, B, C, D})
			{
				Points.Add(P * 100.0);
				Normals.Add(Facing);
				UVs.Add(FVector2D(FVector::DotProduct(P, Along) / PoolSheetM, FVector::DotProduct(P, Down) / PoolSheetM));
				Tangents.Add(FProcMeshTangent(Along, false));
			}
			// Unreal shows the side a triangle turns clockwise on.
			if (FVector::DotProduct(FVector::CrossProduct(B - A, C - A), Facing) < 0.0)
			{
				Triangles.Append({First, First + 1, First + 2, First, First + 2, First + 3});
			}
			else
			{
				Triangles.Append({First, First + 2, First + 1, First, First + 3, First + 2});
			}
		}
	};

	/** The bottom at a cell corner, metres: the mean of the pool's cells that meet there, so the tiles never gap. */
	double PoolCorner(const colony::Map& Map, int32 X, int32 Y)
	{
		double Sum = 0.0;
		int32 Count = 0;
		for (int32 DY = -1; DY <= 0; ++DY)
		{
			for (int32 DX = -1; DX <= 0; ++DX)
			{
				const colony::CellPos C{X + DX, Y + DY, 0};
				if (Map.inBounds(C) && Map.hasPool(C))
				{
					const colony::Map::PoolFloor& F = Map.poolFloor(C);
					Sum += F.floor + F.slopeX * (DX < 0 ? 0.5f : -0.5f) + F.slopeY * (DY < 0 ? 0.5f : -0.5f);
					++Count;
				}
			}
		}
		return Count ? Sum / Count : 0.0;
	}

	bool PoolIs(const colony::Map& Map, int32 X, int32 Y)
	{
		const colony::CellPos C{X, Y, 0};
		return Map.inBounds(C) && Map.hasPool(C);
	}

	/** A piece as made (its -Y in Blender, +Y here, points into the water) turned so that it points along (IX, IY). */
	FRotator PoolTurn(int32 IX, int32 IY)
	{
		return FRotator(0.0, FMath::RadiansToDegrees(FMath::Atan2(static_cast<double>(IY), static_cast<double>(IX))) - 90.0, 0.0);
	}
}

void UPoolSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Bridge = Collection.InitializeDependency<USimSubsystem>();
}

void UPoolSubsystem::Deinitialize()
{
	Reset();
	Super::Deinitialize();
}

bool UPoolSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UPoolSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPoolSubsystem, STATGROUP_Tickables);
}

void UPoolSubsystem::Reset()
{
	if (Holder)
	{
		Holder->Destroy();
		Holder = nullptr;
	}
	Pieces.Reset();
	Shells.Reset();
	Laid.Reset();
	BuiltSim = nullptr;
	BuiltGeneration = -1;
	BuiltChanges = 0;
	Stats = FPoolStats();
}

bool UPoolSubsystem::Begin()
{
	USimSubsystem* Source = Bridge.Get();
	UWorld* World = GetWorld();
	if (!Source || !Source->GetSim() || !World)
	{
		return false;
	}
	Reset();
	BuiltSim = Source->GetSim();
	BuiltGeneration = Source->GetSimGeneration();
	BuiltOrigin = Source->GetWorldOrigin();
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Holder = World->SpawnActor<AActor>(AActor::StaticClass(), BuiltOrigin, FRotator::ZeroRotator, Params);
	if (!Holder)
	{
		return false;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("PoolRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	Root->SetWorldLocation(BuiltOrigin);
#if WITH_EDITOR
	Holder->SetActorLabel(TEXT("SwimmingPools"));
#endif
	return true;
}

void UPoolSubsystem::BuildShell(const colony::Map& Map, const colony::Pool& Pool)
{
	FPoolSkin Tile;
	FPoolSkin Mosaic;
	const FVector Up(0.0, 0.0, 1.0);
	for (const colony::CellPos& C : Pool.cells)
	{
		const FVector Floor[4] = {
			FVector(C.x, C.y, PoolCorner(Map, C.x, C.y)), FVector(C.x + 1, C.y, PoolCorner(Map, C.x + 1, C.y)),
			FVector(C.x + 1, C.y + 1, PoolCorner(Map, C.x + 1, C.y + 1)), FVector(C.x, C.y + 1, PoolCorner(Map, C.x, C.y + 1))};
		Tile.Quad(Floor[0], Floor[1], Floor[2], Floor[3], Up, FVector(1.0, 0.0, 0.0));
		for (int32 Way = 0; Way < 4; ++Way)
		{
			if (PoolIs(Map, C.x + PoolWaysX[Way], C.y + PoolWaysY[Way]))
			{
				continue;
			}
			// The wall on that side, looking back into the pool: sides 0 to 3 lie between corners 1-2, 2-3, 3-0 and 0-1.
			const FVector& A = Floor[(Way + 1) % 4];
			const FVector& B = Floor[(Way + 2) % 4];
			const FVector Facing(-PoolWaysX[Way], -PoolWaysY[Way], 0.0);
			const FVector Along = FVector::CrossProduct(Up, Facing);
			const FVector TopA(A.X, A.Y, Pool.rim);
			const FVector TopB(B.X, B.Y, Pool.rim);
			const FVector BandA(A.X, A.Y, FMath::Max(Pool.rim - PoolBandM, A.Z));
			const FVector BandB(B.X, B.Y, FMath::Max(Pool.rim - PoolBandM, B.Z));
			Mosaic.Quad(TopA, TopB, BandB, BandA, Facing, Along);
			Tile.Quad(BandA, BandB, B, A, Facing, Along);
		}
	}
	// Lane lines along the bottom of a pool long enough for them.
	const int32 MinX = Pool.box.minX;
	const int32 MinY = Pool.box.minY;
	const int32 Long = Pool.alongX ? Pool.box.sizeX : Pool.box.sizeY;
	const int32 Wide = Pool.alongX ? Pool.box.sizeY : Pool.box.sizeX;
	if (Long >= PoolLaneLeast && Wide >= PoolLaneLeastWide)
	{
		const int32 Lanes = FMath::Max(1, FMath::FloorToInt32(Wide / PoolLaneWidthM));
		for (int32 Lane = 0; Lane < Lanes; ++Lane)
		{
			const double Middle = (Lane + 0.5) * Wide / Lanes;
			for (int32 K = 1; K < Long - 1; ++K)
			{
				const auto At = [&](double AlongM, double AcrossM) { return Pool.alongX ? FVector2D(MinX + AlongM, MinY + AcrossM) : FVector2D(MinX + AcrossM, MinY + AlongM); };
				const FVector2D Low = At(K + 0.5, Middle - PoolLaneHalfM);
				const FVector2D High = At(K + 0.5, Middle + PoolLaneHalfM);
				if (!PoolIs(Map, FMath::FloorToInt32(Low.X), FMath::FloorToInt32(Low.Y)) || !PoolIs(Map, FMath::FloorToInt32(High.X), FMath::FloorToInt32(High.Y)))
				{
					continue;
				}
				// The floor leans along the pool only, so the corners beside the line give its height.
				const FVector2D Near = At(K, FMath::FloorToDouble(Middle - PoolLaneHalfM));
				const FVector2D Far = At(K + 1, FMath::FloorToDouble(Middle - PoolLaneHalfM));
				const double Z0 = PoolCorner(Map, FMath::RoundToInt32(Near.X), FMath::RoundToInt32(Near.Y)) + PoolLaneUpM;
				const double Z1 = PoolCorner(Map, FMath::RoundToInt32(Far.X), FMath::RoundToInt32(Far.Y)) + PoolLaneUpM;
				const FVector P0(At(K, Middle - PoolLaneHalfM), Z0);
				const FVector P1(At(K + 1, Middle - PoolLaneHalfM), Z1);
				const FVector P2(At(K + 1, Middle + PoolLaneHalfM), Z1);
				const FVector P3(At(K, Middle + PoolLaneHalfM), Z0);
				Mosaic.Quad(P0, P1, P2, P3, Up, FVector(1.0, 0.0, 0.0));
			}
		}
	}

	UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(Holder);
	Mesh->bUseAsyncCooking = false;
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetupAttachment(Holder->GetRootComponent());
	Mesh->RegisterComponent();
	const TPair<const FPoolSkin*, const TCHAR*> Parts[] = {{&Tile, PoolTilePath}, {&Mosaic, PoolMosaicPath}};
	int32 Section = 0;
	for (const TPair<const FPoolSkin*, const TCHAR*>& Part : Parts)
	{
		if (Part.Key->Triangles.IsEmpty())
		{
			continue;
		}
		Mesh->CreateMeshSection_LinearColor(Section, Part.Key->Points, Part.Key->Triangles, Part.Key->Normals, Part.Key->UVs, TArray<FLinearColor>(), Part.Key->Tangents, false);
		if (UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, Part.Value, nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			Mesh->SetMaterial(Section, Material);
		}
		++Section;
	}
	Shells.Add(Mesh);
}

void UPoolSubsystem::LayEdge(const colony::Map& Map, const colony::Pool& Pool)
{
	static const TCHAR* const Stones[3] = {TEXT("PL_Coping_A"), TEXT("PL_Coping_B"), TEXT("PL_Coping_C")};
	const double RimCm = Pool.rim * 100.0;
	for (const colony::CellPos& C : Pool.cells)
	{
		for (int32 Way = 0; Way < 4; ++Way)
		{
			const int32 OX = PoolWaysX[Way];
			const int32 OY = PoolWaysY[Way];
			if (PoolIs(Map, C.x + OX, C.y + OY))
			{
				continue;
			}
			// The stones lie on the cell outside. Where the ground sticks out into the pool, the corner stone takes an end.
			const int32 IX = -OX;
			const int32 IY = -OY;
			const int32 RX = IY;  // the piece's own +X
			const int32 RY = -IX;
			const bool bCutRight = PoolIs(Map, C.x + OX + RX, C.y + OY + RY);
			const bool bCutLeft = PoolIs(Map, C.x + OX - RX, C.y + OY - RY);
			const uint32 Pick = (static_cast<uint32>(C.x) * 73856093u) ^ (static_cast<uint32>(C.y) * 19349663u) ^ (static_cast<uint32>(Way) * 83492791u);
			const TCHAR* Name = bCutLeft && bCutRight ? TEXT("PL_Coping_CutBoth") : bCutLeft ? TEXT("PL_Coping_CutLeft")
				: bCutRight ? TEXT("PL_Coping_CutRight") : Stones[(Pick >> 7) % 3];
			Laid.FindOrAdd(Name).Add(FTransform(PoolTurn(IX, IY), FVector((C.x + 0.5 + 0.5 * OX) * 100.0, (C.y + 0.5 + 0.5 * OY) * 100.0, RimCm)));
		}
		// The pool's own corners: the square the two runs leave open. Looked at from the pool cell, so each is laid once.
		for (int32 SX = -1; SX <= 1; SX += 2)
		{
			for (int32 SY = -1; SY <= 1; SY += 2)
			{
				const FVector At((C.x + 0.5 + 0.5 * SX) * 100.0, (C.y + 0.5 + 0.5 * SY) * 100.0, RimCm);
				const bool bX = PoolIs(Map, C.x + SX, C.y);
				const bool bY = PoolIs(Map, C.x, C.y + SY);
				const bool bBoth = PoolIs(Map, C.x + SX, C.y + SY);
				// As made, a corner stone lies on its +X -Y side.
				const double Yaw = SX > 0 ? (SY < 0 ? 0.0 : 90.0) : (SY > 0 ? 180.0 : 270.0);
				if (!bX && !bY && !bBoth)
				{
					Laid.FindOrAdd(TEXT("PL_Corner_Out")).Add(FTransform(FRotator(0.0, Yaw, 0.0), At));
				}
				else if (bX && bY && !bBoth)
				{
					Laid.FindOrAdd(TEXT("PL_Corner_In")).Add(FTransform(FRotator(0.0, Yaw, 0.0), At));
				}
			}
		}
	}
}

void UPoolSubsystem::LayFittings(const colony::Map& Map, const colony::Pool& Pool)
{
	const double RimCm = Pool.rim * 100.0;
	const auto Side = [RimCm](const colony::CellPos& C, int32 IX, int32 IY)
	{
		return FTransform(PoolTurn(IX, IY), FVector((C.x + 0.5 - 0.5 * IX) * 100.0, (C.y + 0.5 - 0.5 * IY) * 100.0, RimCm));
	};
	for (const colony::PoolFit& Fit : Pool.fits)
	{
		Laid.FindOrAdd(Fit.kind == colony::PoolFitKind::Steps ? TEXT("PL_Steps") : TEXT("PL_Ladder")).Add(Side(Fit.cell, Fit.intoX, Fit.intoY));
	}
	// The skimmer in one long wall and the inlet in the other, each nearest to a third of the way along, clear of steps and ladders.
	for (int32 Wall = 0; Wall < 2; ++Wall)
	{
		const int32 IX = Pool.alongX ? 0 : (Wall == 0 ? 1 : -1);
		const int32 IY = Pool.alongX ? (Wall == 0 ? 1 : -1) : 0;
		const double Want = Pool.alongX ? Pool.box.minX + Pool.box.sizeX * (Wall == 0 ? 0.35 : 0.65) : Pool.box.minY + Pool.box.sizeY * (Wall == 0 ? 0.35 : 0.65);
		const colony::CellPos* Best = nullptr;
		double Least = 0.0;
		for (const colony::CellPos& C : Pool.cells)
		{
			if (PoolIs(Map, C.x - IX, C.y - IY))
			{
				continue;
			}
			bool bTaken = false;
			for (const colony::PoolFit& Fit : Pool.fits)
			{
				bTaken = bTaken || (Fit.cell.x == C.x && Fit.cell.y == C.y);
			}
			const double Off = FMath::Abs((Pool.alongX ? C.x : C.y) + 0.5 - Want);
			if (!bTaken && (!Best || Off < Least - 1e-6))
			{
				Best = &C;
				Least = Off;
			}
		}
		if (Best)
		{
			Laid.FindOrAdd(Wall == 0 ? TEXT("PL_Skimmer") : TEXT("PL_Inlet")).Add(Side(*Best, IX, IY));
		}
	}
	// The grate in the deepest cell, nearest the pool's middle line; it leans with the floor.
	const colony::CellPos* Deep = nullptr;
	double DeepScore = 0.0;
	const double Across = Pool.alongX ? Pool.box.minY + Pool.box.sizeY * 0.5 : Pool.box.minX + Pool.box.sizeX * 0.5;
	for (const colony::CellPos& C : Pool.cells)
	{
		const double Score = Map.poolFloor(C).floor + 0.01 * FMath::Abs((Pool.alongX ? C.y : C.x) + 0.5 - Across);
		if (!Deep || Score < DeepScore - 1e-6)
		{
			Deep = &C;
			DeepScore = Score;
		}
	}
	if (Deep)
	{
		const colony::Map::PoolFloor& F = Map.poolFloor(*Deep);
		const FVector Normal = FVector(-F.slopeX, -F.slopeY, 1.0).GetSafeNormal();
		Laid.FindOrAdd(TEXT("PL_Drain")).Add(FTransform(FQuat::FindBetweenNormals(FVector::UpVector, Normal), FVector((Deep->x + 0.5) * 100.0, (Deep->y + 0.5) * 100.0, F.floor * 100.0)));
	}
}

void UPoolSubsystem::Rebuild()
{
	for (UProceduralMeshComponent* Shell : Shells)
	{
		if (Shell)
		{
			Shell->DestroyComponent();
		}
	}
	Shells.Reset();
	for (TPair<FString, TObjectPtr<UInstancedStaticMeshComponent>>& Pair : Pieces)
	{
		if (Pair.Value)
		{
			Pair.Value->ClearInstances();
		}
	}
	Laid.Reset();
	Stats = FPoolStats();
	const colony::Map& Map = BuiltSim->map();
	for (const colony::Pool& Pool : BuiltSim->pools().all())
	{
		if (Pool.above || Pool.cells.empty())
		{
			continue;  // an above-ground pool is an ordinary building
		}
		++Stats.Pools;
		Stats.Cells += static_cast<int32>(Pool.cells.size());
		BuildShell(Map, Pool);
		LayEdge(Map, Pool);
		LayFittings(Map, Pool);
	}
	for (const TPair<FString, TArray<FTransform>>& Pair : Laid)
	{
		TObjectPtr<UInstancedStaticMeshComponent>& Component = Pieces.FindOrAdd(Pair.Key);
		if (!Component)
		{
			const FString Path = FString::Printf(TEXT("/Game/Rim3D/Generated/Buildings/%s/SM_%s.SM_%s"), *Pair.Key, *Pair.Key, *Pair.Key);
			UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (!Mesh)
			{
				if (!Missing.Contains(Pair.Key))
				{
					Missing.Add(Pair.Key);
					UE_LOG(LogPools, Warning, TEXT("%s is not made (the codex-art step makes it); that part of the pools isn't drawn"), *Path);
				}
				Stats.MissingMeshes += Pair.Value.Num();
				continue;
			}
			Component = NewObject<UInstancedStaticMeshComponent>(Holder);
			Component->SetStaticMesh(Mesh);
			Component->SetMobility(EComponentMobility::Movable);
			Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Component->SetGenerateOverlapEvents(false);
			Component->SetCanEverAffectNavigation(false);
			Component->SetupAttachment(Holder->GetRootComponent());
			Component->RegisterComponent();
		}
		Component->AddInstances(Pair.Value, false, false);
		Stats.Pieces += Pair.Value.Num();
	}
	Laid.Reset();
}

void UPoolSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim() || GPoolEnable.GetValueOnGameThread() == 0)
	{
		if (Holder)
		{
			Reset();
		}
		return;
	}
	const bool bNew = !Holder || BuiltGeneration != Source->GetSimGeneration() || BuiltSim != Source->GetSim();
	if (bNew && !Begin())
	{
		return;
	}
	if (Source->GetWorldOrigin() != BuiltOrigin)
	{
		BuiltOrigin = Source->GetWorldOrigin();
		Holder->SetActorLocation(BuiltOrigin);
	}
	if (bNew || BuiltChanges != BuiltSim->pools().changes())
	{
		BuiltChanges = BuiltSim->pools().changes();
		Rebuild();
	}
}
