#include "HorizonSubsystem.h"

#include "Async/ParallelFor.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

#include "FrameCost.h"
#include "CrashIntroSubsystem.h"
#include "FlyModeSubsystem.h"
#include "OverseerSubsystem.h"
#include "JoinedPictures.h"
#include "SimSubsystem.h"
#include "TerrainSubsystem.h"
#include "WorkPool.h"

#include "ColonySim/Areas.h"
#include "ColonySim/Map.h"
#include "ColonySim/OuterLand.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/World.h"

DEFINE_LOG_CATEGORY_STATIC(LogHorizon, Log, All);

namespace
{
	TAutoConsoleVariable<int32> GHorizonEnable(
		TEXT("Horizon.Enable"), 1, TEXT("1 draws the land past the map's edge out to the horizon, 0 leaves the void."), ECVF_Default);
	TAutoConsoleVariable<float> GHorizonDetail(
		TEXT("Horizon.Detail"), 2.5f, TEXT("How fine the land round the camera is: a tile is split while the camera is closer than this many tile widths."), ECVF_Default);
	TAutoConsoleVariable<float> GHorizonPlantRadius(
		TEXT("Horizon.PlantRadius"), 1500.0f, TEXT("Metres from the camera within which trees, bushes and rocks are drawn past the map's edge (0 none)."), ECVF_Default);
	TAutoConsoleVariable<float> GHorizonCurvature(
		TEXT("Horizon.Curvature"), 1.0f, TEXT("The planet's curvature as drawn: 1 real, more for a small-planet look. Read when the horizon is built."), ECVF_Default);
	TAutoConsoleVariable<float> GHorizonTileSpan(
		TEXT("Horizon.TileSpanKm"), 0.0f, TEXT("Kilometres between the middles of neighbouring world tiles as drawn; 0 as the sim has it (60, nearer round the home tile). Read when the horizon is built."), ECVF_Default);
	TAutoConsoleVariable<int32> GHorizonEdgeLine(
		TEXT("Horizon.EdgeLine"), -1, TEXT("The map's edge line: -1 in the overseer view only, 0 never, 1 always."), ECVF_Default);

	const TCHAR* const HorWaterMaterialPath = TEXT("/Game/Rim3D/Generated/Water/M_Water.M_Water");
	const TCHAR* const HorLineMaterialPath = TEXT("/Engine/EngineDebugMaterials/VertexColorMaterial.VertexColorMaterial");

	// Quads along a tile's side; a tile of level L has 2^L m between its vertices.
	constexpr int32 HorTileQuads = 32;
	constexpr int32 HorMaxLevel = 12;
	// How far out tiles are drawn (m): from 1.5 km up the horizon is past 140 km.
	constexpr double HorRadiusM = 220000.0;
	// Tiles crossing the map's edge are made of 1 m quads within this distance, so they meet the map's own mesh exactly.
	constexpr double HorEdgeExactM = 400.0;
	// Plant blocks.
	constexpr int32 HorBlockM = 256;
	constexpr double HorNearBlockM = 160.0;
	constexpr double HorTreeThinFromM = 400.0;
	constexpr double HorShadowM = 400.0;
	/** One connected world: the joined tiles are flat, so the land is too as far as anybody walks. */
	constexpr double HorJoinedFlatM = 40000.0;
	constexpr int32 HorMaxTilesInFlight = 96;
	constexpr int32 HorMaxBlocksInFlight = 12;
	constexpr int32 HorAppliesPerFrame = 32;
	// A camera faster than this (m/s) sees the land as from higher up: this many seconds of its way, at most this high.
	constexpr double HorFastFromMps = 100.0;
	constexpr double HorFastLiftSeconds = 0.2;
	constexpr double HorFastLiftMaxM = 10000.0;
	constexpr int32 HorLeftBehindTiles = 64;

	double HorTileSize(int32 Level) { return static_cast<double>(HorTileQuads) * static_cast<double>(1 << Level); }

	uint64 HorKey(int32 Level, int64 I, int64 J)
	{
		return (static_cast<uint64>(Level) << 58) | ((static_cast<uint64>(I + (1LL << 28)) & 0x1FFFFFFFULL) << 29) | (static_cast<uint64>(J + (1LL << 28)) & 0x1FFFFFFFULL);
	}
	void HorUnkey(uint64 Key, int32& Level, int64& I, int64& J)
	{
		Level = static_cast<int32>(Key >> 58);
		I = static_cast<int64>((Key >> 29) & 0x1FFFFFFFULL) - (1LL << 28);
		J = static_cast<int64>(Key & 0x1FFFFFFFULL) - (1LL << 28);
	}

	uint64 HorHash(uint64 V)
	{
		V += 0x9E3779B97F4A7C15ULL;
		V = (V ^ (V >> 30)) * 0xBF58476D1CE4E5B9ULL;
		V = (V ^ (V >> 27)) * 0x94D049BB133111EBULL;
		return V ^ (V >> 31);
	}
	float HorUnit(uint64 H, int32 Shift) { return static_cast<float>((H >> Shift) & 0xFFFF) / 65535.0f; }

	/** How a vertex looks, as the terrain's own (TerrainSubsystem.cpp FTerrLook): tint in half, layers in UV 1 and 2. */
	void HorLook(const colony::OuterLandPoint& P, bool bTextured, bool bWaterBed, FColor& OutColor, FVector2D& OutW1, FVector2D& OutW2)
	{
		const float Forest = FMath::Clamp(P.trees * 10.0f, 0.0f, 1.0f) * FMath::SmoothStep(150.0f, 700.0f, P.outside);
		if (!bTextured)
		{
			FLinearColor C = FMath::Lerp(FLinearColor(0.36f, 0.5f, 0.24f), FLinearColor(0.18f, 0.32f, 0.14f), Forest);
			C = FMath::Lerp(C, FLinearColor(0.78f, 0.72f, 0.52f), P.sand);
			C = FMath::Lerp(C, FLinearColor(0.45f, 0.43f, 0.41f), P.rock);
			C = FMath::Lerp(C, FLinearColor(0.92f, 0.93f, 0.96f), P.snow);
			if (P.hasWater() && !bWaterBed)
			{
				C = FLinearColor(0.12f, 0.3f, 0.55f);
			}
			OutColor = C.ToFColor(false);
			OutColor.A = 255;
			OutW1 = FVector2D::ZeroVector;
			OutW2 = FVector2D::ZeroVector;
			return;
		}
		const float Fert = P.fertility;
		const FLinearColor Dry(1.05f, 0.95f, 0.75f);
		const FLinearColor Soil(0.9f, 0.92f, 0.85f);
		const FLinearColor Rich(0.68f, 0.72f, 0.62f);
		FLinearColor Tint = Fert < 1.0f ? FMath::Lerp(Dry, Soil, FMath::Clamp((Fert - 0.7f) / 0.3f, 0.0f, 1.0f))
			: FMath::Lerp(Soil, Rich, FMath::Clamp((Fert - 1.0f) / 0.4f, 0.0f, 1.0f));
		// Woods seen from afar: the canopy's dark green over the ground.
		Tint = FMath::Lerp(Tint, FLinearColor(0.42f, 0.6f, 0.34f), Forest);
		float Rock = FMath::Max(P.rock, P.snow);
		Tint = FMath::Lerp(Tint, FLinearColor(1.9f, 1.9f, 1.95f), P.snow);
		float Water = 0.0f;
		float Sand = P.sand;
		float Gravel = P.gravel;
		if (P.hasWater())
		{
			if (bWaterBed)
			{
				// The wet bed under the water surface, as the map's.
				Tint = FLinearColor(0.52f, 0.47f, 0.37f);
				Sand = 0.3f;
				Gravel = 0.7f;
				Rock = 0.0f;
			}
			else
			{
				Water = 1.0f;
			}
		}
		FColor C = FLinearColor(Tint.R * 0.5f, Tint.G * 0.5f, Tint.B * 0.5f, 0.0f).ToFColor(false);
		C.A = 0;
		OutColor = C;
		OutW1 = FVector2D(Sand, Rock);
		OutW2 = FVector2D(Gravel, Water);
	}

	TSharedPtr<FHorizonTileData, ESPMode::ThreadSafe> HorBuildTile(const colony::OuterLand& Land, const FHorizonShape& Shape, int32 Level, int64 I, int64 J, bool bTextured, bool bWaterSurface)
	{
		const double Start = FPlatformTime::Seconds();
		TSharedPtr<FHorizonTileData, ESPMode::ThreadSafe> Out = MakeShared<FHorizonTileData, ESPMode::ThreadSafe>();
		FHorizonTileData& D = *Out;
		const int32 N = HorTileQuads;
		const double S = static_cast<double>(1 << Level);
		const double X0 = static_cast<double>(I) * HorTileSize(Level);
		const double Y0 = static_cast<double>(J) * HorTileSize(Level);
		const double MW = Land.mapWidth();
		const double MH = Land.mapHeight();
		const int32 Side = N + 3;  // a ring of extra samples round the tile, for the normals
		TArray<double> Heights;
		Heights.SetNumUninitialized(Side * Side);
		TArray<colony::OuterLandPoint> Points;
		Points.SetNum((N + 1) * (N + 1));
		for (int32 B = -1; B <= N + 1; ++B)
		{
			for (int32 A = -1; A <= N + 1; ++A)
			{
				const double X = X0 + A * S;
				const double Y = Y0 + B * S;
				colony::OuterLandPoint P = Land.at(X, Y);
				// Coarse tiles: a river narrower than the vertex spacing would fall between the samples (a dry line of bank
				// sand from afar), so a sample within about half a spacing of its water line takes the water.
				if (Level >= 2 && !P.hasWater() && P.shoreLevel == P.shoreLevel && P.shore < S * 0.6)
				{
					P.waterLevel = P.shoreLevel;
					P.ground = FMath::Min(P.ground, P.shoreLevel - 1.0f);
				}
				double Z = P.ground;
				if (P.hasWater() && !bWaterSurface)
				{
					Z = FMath::Max(Z, static_cast<double>(P.waterLevel));
				}
				Heights[(B + 1) * Side + (A + 1)] = (Z - Shape.Drop(Land, X, Y)) * 100.0;
				if (A >= 0 && B >= 0 && A <= N && B <= N)
				{
					Points[B * (N + 1) + A] = P;
				}
			}
		}
		const auto H = [&](int32 A, int32 B) { return Heights[(B + 1) * Side + (A + 1)]; };
		const auto Inside = [MW, MH](double X, double Y) { return X >= 0.0 && Y >= 0.0 && X <= MW && Y <= MH; };
		const double SCm = S * 100.0;
		D.Positions.Reserve((N + 1) * (N + 1) + 8 * (N + 1));
		for (int32 B = 0; B <= N; ++B)
		{
			for (int32 A = 0; A <= N; ++A)
			{
				const colony::OuterLandPoint& P = Points[B * (N + 1) + A];
				D.Positions.Add(FVector(A * SCm, B * SCm, H(A, B)));
				D.Normals.Add(FVector(H(A - 1, B) - H(A + 1, B), H(A, B - 1) - H(A, B + 1), 2.0 * SCm).GetSafeNormal());
				D.UVs.Add(FVector2D(X0 + A * S, Y0 + B * S));
				FColor C;
				FVector2D W1, W2;
				HorLook(P, bTextured, bWaterSurface, C, W1, W2);
				D.Colors.Add(C);
				D.Weights1.Add(W1);
				D.Weights2.Add(W2);
				D.Weights3.Add(bTextured ? FVector2D(P.lavaRock, P.glass) : FVector2D::ZeroVector);
			}
		}
		const int32 Row = N + 1;
		const auto QuadInside = [&](int32 A, int32 B)
		{
			return Inside(X0 + A * S, Y0 + B * S) && Inside(X0 + (A + 1) * S, Y0 + (B + 1) * S);
		};
		for (int32 B = 0; B < N; ++B)
		{
			for (int32 A = 0; A < N; ++A)
			{
				if (QuadInside(A, B))
				{
					continue;
				}
				const FHorizonShape::FHole* const Hole = Shape.HoleOf(X0 + A * S, Y0 + B * S, X0 + (A + 1) * S, Y0 + (B + 1) * S);
				if (Hole && Hole->bWater)
				{
					continue;
				}
				const int32 V = B * Row + A;
				if (!Hole)
				{
					D.Triangles.Append({V, V + Row, V + 1, V + 1, V + Row, V + Row + 1});
				}
				// Water over the quad where any corner is wet. A wet corner is at its own level, so a river coming down a
				// slope is a sloping surface (at one level per quad it was a stair of shelves, edge-on from below); a dry
				// corner (under the bank) takes the wet corners' mean.
				if (bWaterSurface)
				{
					float WetSum = 0.0f;
					int32 WetCount = 0;
					for (int32 K = 0; K < 4; ++K)
					{
						const colony::OuterLandPoint& P = Points[(B + K / 2) * Row + A + K % 2];
						if (P.hasWater())
						{
							WetSum += P.waterLevel;
							++WetCount;
						}
					}
					if (WetCount > 0)
					{
						const float Mean = WetSum / static_cast<float>(WetCount);
						const int32 First = D.WaterPositions.Num();
						for (int32 K = 0; K < 4; ++K)
						{
							const int32 QA = A + K % 2;
							const int32 QB = B + K / 2;
							const double X = X0 + QA * S;
							const double Y = Y0 + QB * S;
							const colony::OuterLandPoint& Q = Points[QB * Row + QA];
							const float Surface = Q.hasWater() ? Q.waterLevel : Mean;
							D.WaterPositions.Add(FVector(QA * SCm, QB * SCm, (Surface - Shape.Drop(Land, X, Y)) * 100.0));
							D.WaterUV0.Add(FVector2D(X, Y));
							D.WaterUV2.Add(FVector2D(Surface - Q.ground, 0.0));
						}
						// Corners 0 (A,B), 1 (A+1,B), 2 (A,B+1), 3 (A+1,B+1), wound as the ground.
						D.WaterTriangles.Append({First, First + 2, First + 1, First + 1, First + 2, First + 3});
					}
				}
			}
		}
		// Skirts down from the tile's sides, both ways round, so a coarser neighbour leaves no crack.
		const double Skirt = SCm * 1.5 + 300.0;
		const auto AddSkirt = [&](int32 VA, int32 VB, double XA, double YA, double XB, double YB)
		{
			if ((Inside(XA, YA) && Inside(XB, YB)) || Shape.HoleOf(FMath::Min(XA, XB), FMath::Min(YA, YB), FMath::Max(XA, XB), FMath::Max(YA, YB)))
			{
				return;
			}
			const int32 First = D.Positions.Num();
			for (const int32 V : {VA, VB})
			{
				// Copies first: Add may move the array an element is taken from.
				const FVector Pos = D.Positions[V] - FVector(0.0, 0.0, Skirt);
				const FVector Nrm = D.Normals[V];
				const FVector2D UV = D.UVs[V];
				const FColor Col = D.Colors[V];
				const FVector2D W1 = D.Weights1[V];
				const FVector2D W2 = D.Weights2[V];
				const FVector2D W3 = D.Weights3[V];
				D.Positions.Add(Pos);
				D.Normals.Add(Nrm);
				D.UVs.Add(UV);
				D.Colors.Add(Col);
				D.Weights1.Add(W1);
				D.Weights2.Add(W2);
				D.Weights3.Add(W3);
			}
			D.Triangles.Append({VA, First, VB, VB, First, First + 1});
			D.Triangles.Append({VA, VB, First, VB, First + 1, First});
		};
		for (int32 K = 0; K < N; ++K)
		{
			AddSkirt(K, K + 1, X0 + K * S, Y0, X0 + (K + 1) * S, Y0);
			AddSkirt(N * Row + K, N * Row + K + 1, X0 + K * S, Y0 + N * S, X0 + (K + 1) * S, Y0 + N * S);
			AddSkirt(K * Row, (K + 1) * Row, X0, Y0 + K * S, X0, Y0 + (K + 1) * S);
			AddSkirt(K * Row + N, (K + 1) * Row + N, X0 + N * S, Y0 + K * S, X0 + N * S, Y0 + (K + 1) * S);
		}
		D.BuildMs = (FPlatformTime::Seconds() - Start) * 1000.0;
		return Out;
	}

	TSharedPtr<FHorizonBlockData, ESPMode::ThreadSafe> HorBuildBlock(const colony::OuterLand& Land, const FHorizonShape& Shape, const TArray<FHorizonKind>& Kinds, int64 BX, int64 BY,
		bool bNear, double CamX, double CamY)
	{
		TSharedPtr<FHorizonBlockData, ESPMode::ThreadSafe> Out = MakeShared<FHorizonBlockData, ESPMode::ThreadSafe>();
		FHorizonBlockData& D = *Out;
		D.Instances.SetNum(Kinds.Num());
		const int32 X0 = static_cast<int32>(BX * HorBlockM);
		const int32 Y0 = static_cast<int32>(BY * HorBlockM);
		const auto Place = [&](int32 Kind, double X, double Y, uint64 Hash)
		{
			if (Shape.InHole(X, Y, false))
			{
				return;
			}
			const FHorizonKind& K = Kinds[Kind];
			const double Z = Land.at(X, Y).ground - Shape.Drop(Land, X, Y);
			const float Size = K.Scale * (1.0f + (HorUnit(Hash, 16) - 0.5f) * 2.0f * K.Jitter);
			D.Instances[Kind].Add(FTransform(FRotator(0.0, HorUnit(Hash, 32) * 360.0f, 0.0), FVector((X - X0) * 100.0, (Y - Y0) * 100.0, Z * 100.0), FVector(Size)));
		};

		// Trees: exactly where OuterLand::treeAt says, thinned past a few hundred metres from the camera.
		float TreeTotal = 0.0f;
		for (const FHorizonKind& K : Kinds)
		{
			TreeTotal += K.bTree ? K.Amount : 0.0f;
		}
		if (TreeTotal > 0.0f)
		{
			const int32 Block = colony::OuterLand::kTreeBlock;
			const auto FirstMid = [Block](int32 V)
			{
				const int32 B = V >= 0 ? V / Block : -((-V + Block - 1) / Block);
				int32 Mid = B * Block + Block / 2;
				return Mid < V ? Mid + Block : Mid;
			};
			for (int32 CY = FirstMid(Y0); CY < Y0 + HorBlockM; CY += Block)
			{
				for (int32 CX = FirstMid(X0); CX < X0 + HorBlockM; CX += Block)
				{
					uint32 Variant = 0;
					if (!Land.treeAt(CX, CY, &Variant))
					{
						continue;
					}
					const uint64 Hash = HorHash((static_cast<uint64>(Variant) << 20) ^ static_cast<uint64>(CX * 73856093LL) ^ static_cast<uint64>(CY * 19349663LL));
					const double Dist = FMath::Sqrt(FMath::Square(CX - CamX) + FMath::Square(CY - CamY));
					if (Dist > HorTreeThinFromM && HorUnit(Hash, 0) > FMath::Square(HorTreeThinFromM / Dist))
					{
						continue;
					}
					float Pick = static_cast<float>(Variant & 0xFFFF) / 65536.0f * TreeTotal;
					int32 Chosen = -1;
					for (int32 Kind = 0; Kind < Kinds.Num() && Chosen < 0; ++Kind)
					{
						if (Kinds[Kind].bTree)
						{
							Pick -= Kinds[Kind].Amount;
							Chosen = Pick <= 0.0f ? Kind : -1;
						}
					}
					if (Chosen < 0)
					{
						continue;
					}
					// Where in the cell, as the sim's plants: up to 0.35 m off the middle.
					Place(Chosen, CX + 0.5 + (HorUnit(Hash, 48) - 0.5) * 0.7, CY + 0.5 + (HorUnit(Hash, 8) - 0.5) * 0.7, Hash);
					++D.Trees;
				}
			}
		}

		// Bushes, ground cover and rocks: scattered as thick as along the map's edge, where the ground suits them.
		const double Area = static_cast<double>(HorBlockM) * HorBlockM;
		for (int32 Kind = 0; Kind < Kinds.Num(); ++Kind)
		{
			const FHorizonKind& K = Kinds[Kind];
			if (K.bTree || K.Amount <= 0.0f || !K.Mesh)
			{
				continue;
			}
			// Far blocks get only what stands tall; the small stuff only near the camera.
			if (!bNear && (!K.bCastShadow || (K.CullDistanceCm > 0.0f && K.CullDistanceCm < 30000.0f)))
			{
				continue;
			}
			uint64 Seed = HorHash(static_cast<uint64>(BX * 92821LL) ^ static_cast<uint64>(BY * 68917LL) ^ (static_cast<uint64>(Kind) << 40));
			const double Expected = K.Amount * Area;
			const int32 Count = FMath::Min(static_cast<int32>(Expected + HorUnit(Seed, 0)), 60000);
			for (int32 T = 0; T < Count; ++T)
			{
				Seed = HorHash(Seed + static_cast<uint64>(T));
				const double X = X0 + HorUnit(Seed, 0) * HorBlockM;
				const double Y = Y0 + HorUnit(Seed, 16) * HorBlockM;
				const colony::OuterLandPoint P = Land.at(X, Y);
				if (P.outside <= 0.0f || P.hasWater())
				{
					continue;
				}
				const float Suit = K.bRock ? FMath::Clamp(0.25f + P.rock * 2.5f, 0.0f, 1.0f)
					: (1.0f - P.rock) * (1.0f - P.snow) * (1.0f - 0.8f * P.sand) * FMath::Clamp(P.fertility, 0.3f, 1.2f);
				if (HorUnit(Seed, 48) > Suit)
				{
					continue;
				}
				Place(Kind, X, Y, HorHash(Seed ^ 0xABCDEFULL));
			}
		}
		return Out;
	}
}

double FHorizonShape::Drop(const colony::OuterLand& Land, double X, double Y) const
{
	if (FlatM <= 0.0)
	{
		return Land.curvatureDrop(X, Y);
	}
	const double DX = FMath::Max3(-X, 0.0, X - Land.mapWidth());
	const double DY = FMath::Max3(-Y, 0.0, Y - Land.mapHeight());
	const double Past = FMath::Max(0.0, FMath::Sqrt(DX * DX + DY * DY) - FlatM);
	return Past * Past / (2.0 * Land.settings().planetRadiusM) * Land.settings().curvatureScale;
}

bool UHorizonSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UHorizonSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UHorizonSubsystem, STATGROUP_Tickables);
}

void UHorizonSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Bridge = Collection.InitializeDependency<USimSubsystem>();
	Collection.InitializeDependency<UTerrainSubsystem>();
}

void UHorizonSubsystem::Deinitialize()
{
	HorizonActor = nullptr;
	EdgeLine = nullptr;
	WorkLine = nullptr;
	WorkLineHalf = 0;
	Tiles.Reset();
	Blocks.Reset();
	PendingTiles.Reset();
	PendingBlocks.Reset();
	bBuilt = false;
	BuiltGeneration = -1;
	Super::Deinitialize();
}

void UHorizonSubsystem::Teardown()
{
	if (HorizonActor)
	{
		HorizonActor->Destroy();
	}
	HorizonActor = nullptr;
	EdgeLine = nullptr;
	WorkLine = nullptr;
	WorkLineHalf = 0;
	Tiles.Reset();
	Blocks.Reset();
	PendingTiles.Reset();
	PendingBlocks.Reset();
	WantedTiles.Reset();
	WantedBlocks.Reset();
	Land.Reset();
	Shape.Reset();
	StaleTiles.Reset();
	StaleBlocks.Reset();
	Kinds.Reset();
	bBuilt = false;
	BuiltGeneration = -1;
	LastRefreshCamera = FVector(1.0e12);
	LastTickCamera = FVector(1.0e12);
	SpeedLift = 0.0;
	LastRefreshLift = 0.0;
	Stats = FHorizonStats();
}

void UHorizonSubsystem::Setup()
{
	const double Start = FPlatformTime::Seconds();
	USimSubsystem* Sim = Bridge.Get();
	UTerrainSubsystem* Terrain = GetWorld()->GetSubsystem<UTerrainSubsystem>();
	// One connected world has one land, the colony's, whichever of its tiles is looked at.
	const bool bJoined = Sim->IsJoined() && Sim->IsJoinedTile(Sim->GetViewedTile());
	const colony::Sim& Core = bJoined ? *Sim->GetColonySim() : *Sim->GetSim();
	BuiltGeneration = Sim->GetLandGeneration();
	BuiltOrigin = bJoined ? Sim->GetHomeOrigin() : Sim->GetWorldOrigin();

	const int32 Tile = Core.site() ? Core.site()->tile : -1;
	colony::OuterLandSettings Settings = bJoined ? Core.outerLand()->settings() : colony::outerLandSettingsFor(Core.world(), Tile, Core.defs());
	Settings.curvatureScale = FMath::Max(GHorizonCurvature.GetValueOnGameThread(), 0.0f);
	if (GHorizonTileSpan.GetValueOnGameThread() > 0.0f && !bJoined)
	{
		Settings.tileSpanM = FMath::Max(GHorizonTileSpan.GetValueOnGameThread(), 1.0f) * 1000.0;
	}
	TSharedPtr<colony::OuterLand, ESPMode::ThreadSafe> NewLand = MakeShared<colony::OuterLand, ESPMode::ThreadSafe>();
	NewLand->setup(Core.map(), &Core.plants(), Core.world(), Tile, Core.site() ? Core.site()->mapSeed : Core.seed(), Settings);
	Land = NewLand;
	Shape = MakeShared<FHorizonShape, ESPMode::ThreadSafe>();
	Shape->FlatM = bJoined ? HorJoinedFlatM : 0.0;

	TSharedPtr<TArray<FHorizonKind>, ESPMode::ThreadSafe> NewKinds = MakeShared<TArray<FHorizonKind>, ESPMode::ThreadSafe>();
	if (Terrain)
	{
		TArray<FTerrainEdgeKind> Edge;
		Terrain->GetEdgeKinds(Edge);
		for (const FTerrainEdgeKind& E : Edge)
		{
			FHorizonKind& K = NewKinds->AddDefaulted_GetRef();
			K.Mesh = E.Mesh;
			for (UMaterialInterface* M : E.Materials)
			{
				K.Materials.Add(M);
			}
			K.Scale = E.Scale;
			K.Jitter = E.Jitter;
			K.bCastShadow = E.bCastShadow;
			K.CullDistanceCm = E.CullDistanceCm;
			K.WindOffCm = E.WindOffCm;
			K.bTree = E.bTree;
			K.bRock = E.bRock;
			K.Amount = E.Amount;
		}
		GroundMaterial = Terrain->GetGroundMaterial();
		bTextured = Terrain->IsTextured();
	}
	Kinds = NewKinds;
	if (!GroundMaterial)
	{
		GroundMaterial = LoadObject<UMaterialInterface>(nullptr, HorLineMaterialPath);
	}
	WaterMaterial = nullptr;
	if (UMaterialInterface* Water = LoadObject<UMaterialInterface>(nullptr, HorWaterMaterialPath, nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		WaterMaterial = UMaterialInstanceDynamic::Create(Water, this);
		WaterMaterial->SetScalarParameterValue(TEXT("WaveStrength"), 0.0f);
	}
	LineMaterial = LoadObject<UMaterialInterface>(nullptr, HorLineMaterialPath);

	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	HorizonActor = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), BuiltOrigin, FRotator::ZeroRotator, Params);
	USceneComponent* Root = NewObject<USceneComponent>(HorizonActor, TEXT("HorizonRoot"));
	HorizonActor->SetRootComponent(Root);
	Root->RegisterComponent();
	Root->SetWorldLocation(BuiltOrigin);
#if WITH_EDITOR
	HorizonActor->SetActorLabel(TEXT("Horizon"));
#endif
	Stats.SetupMs = (FPlatformTime::Seconds() - Start) * 1000.0;
	BuildEdgeLine();
	UE_LOG(LogHorizon, Display, TEXT("Horizon: outer land set up in %.0f ms (world tile %d, plain %.1f m, sea %s), %d plant kinds"), Stats.SetupMs, Tile,
		Land->plainHeight(), Land->seaLevel() == Land->seaLevel() ? *FString::Printf(TEXT("%.1f m"), Land->seaLevel()) : TEXT("none"), Kinds->Num());
}

void UHorizonSubsystem::RebuildAll()
{
	Teardown();
}

void UHorizonSubsystem::SetFocus(const FVector* World, bool bNow)
{
	bHasFocus = World != nullptr;
	if (World)
	{
		FocusWorld = *World;
	}
	if (bNow && bBuilt && Land)
	{
		Refresh(true);
	}
	else
	{
		bWantRefresh = true;
	}
}

FVector UHorizonSubsystem::CameraSim() const
{
	if (bHasFocus)
	{
		return (FocusWorld - BuiltOrigin) / 100.0;
	}
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (PC && PC->PlayerCameraManager)
	{
		const FVector Loc = PC->PlayerCameraManager->GetCameraLocation();
		return (Loc - BuiltOrigin) / 100.0;
	}
	const double W = Land ? Land->mapWidth() : 0.0;
	const double H = Land ? Land->mapHeight() : 0.0;
	return FVector(W * 0.5, H * 0.5, (Land ? Land->plainHeight() : 0.0) + 50.0);
}

void UHorizonSubsystem::CollectTiles(const FVector& Camera, TArray<uint64>& Out) const
{
	Out.Reset();
	const double MW = Land->mapWidth();
	const double MH = Land->mapHeight();
	const double Detail = FMath::Max(GHorizonDetail.GetValueOnGameThread(), 1.0f);
	const double Up = FMath::Max3(0.0, Camera.Z - Land->plainHeight(), SpeedLift);
	TFunction<void(int32, int64, int64)> Visit = [&](int32 Level, int64 I, int64 J)
	{
		const double T = HorTileSize(Level);
		const double X0 = I * T;
		const double Y0 = J * T;
		const double X1 = X0 + T;
		const double Y1 = Y0 + T;
		if (X0 >= 0.0 && Y0 >= 0.0 && X1 <= MW && Y1 <= MH)
		{
			return;  // the map's own
		}
		if (const FHorizonShape::FHole* const Hole = Shape->HoleOf(X0, Y0, X1, Y1); Hole && Hole->bWater)
		{
			return;  // a joined tile's own
		}
		const double DX = FMath::Max3(X0 - Camera.X, 0.0, Camera.X - X1);
		const double DY = FMath::Max3(Y0 - Camera.Y, 0.0, Camera.Y - Y1);
		const double Dist = FMath::Sqrt(DX * DX + DY * DY + Up * Up);
		if (Dist > HorRadiusM)
		{
			return;
		}
		const bool bOnEdge = X0 < MW && X1 > 0.0 && Y0 < MH && Y1 > 0.0;
		const bool bSplit = Level > 0 && (Dist < Detail * T || ((bOnEdge || Shape->OnHoleEdge(X0, Y0, X1, Y1)) && Dist < HorEdgeExactM));
		if (!bSplit)
		{
			Out.Add(HorKey(Level, I, J));
			return;
		}
		for (int32 K = 0; K < 4; ++K)
		{
			Visit(Level - 1, I * 2 + K % 2, J * 2 + K / 2);
		}
	};
	const double Root = HorTileSize(HorMaxLevel);
	const int64 I0 = static_cast<int64>(FMath::FloorToDouble((Camera.X - HorRadiusM) / Root));
	const int64 I1 = static_cast<int64>(FMath::FloorToDouble((Camera.X + HorRadiusM) / Root));
	const int64 J0 = static_cast<int64>(FMath::FloorToDouble((Camera.Y - HorRadiusM) / Root));
	const int64 J1 = static_cast<int64>(FMath::FloorToDouble((Camera.Y + HorRadiusM) / Root));
	for (int64 J = J0; J <= J1; ++J)
	{
		for (int64 I = I0; I <= I1; ++I)
		{
			Visit(HorMaxLevel, I, J);
		}
	}
}

void UHorizonSubsystem::CollectBlocks(const FVector& Camera, TArray<uint64>& Out) const
{
	Out.Reset();
	const double Radius = GHorizonPlantRadius.GetValueOnGameThread();
	const double Up = FMath::Max3(0.0, Camera.Z - Land->plainHeight(), SpeedLift);
	if (Radius <= 0.0 || Up > Radius || !Kinds || Kinds->IsEmpty())
	{
		return;
	}
	const double MW = Land->mapWidth();
	const double MH = Land->mapHeight();
	const int64 I0 = static_cast<int64>(FMath::FloorToDouble((Camera.X - Radius) / HorBlockM));
	const int64 I1 = static_cast<int64>(FMath::FloorToDouble((Camera.X + Radius) / HorBlockM));
	const int64 J0 = static_cast<int64>(FMath::FloorToDouble((Camera.Y - Radius) / HorBlockM));
	const int64 J1 = static_cast<int64>(FMath::FloorToDouble((Camera.Y + Radius) / HorBlockM));
	for (int64 J = J0; J <= J1; ++J)
	{
		for (int64 I = I0; I <= I1; ++I)
		{
			const double X0 = static_cast<double>(I * HorBlockM);
			const double Y0 = static_cast<double>(J * HorBlockM);
			const double X1 = X0 + HorBlockM;
			const double Y1 = Y0 + HorBlockM;
			if ((X0 >= 0.0 && Y0 >= 0.0 && X1 <= MW && Y1 <= MH) || Shape->HoleOf(X0, Y0, X1, Y1))
			{
				continue;
			}
			const double DX = FMath::Max3(X0 - Camera.X, 0.0, Camera.X - X1);
			const double DY = FMath::Max3(Y0 - Camera.Y, 0.0, Camera.Y - Y1);
			const double Dist = FMath::Sqrt(DX * DX + DY * DY + Up * Up);
			if (Dist > Radius)
			{
				continue;
			}
			// The key carries whether the block is near (all kinds) or far (only what stands tall) and casts shadows.
			const uint64 Near = Dist < HorNearBlockM ? 1 : 0;
			const uint64 Shadow = Dist < HorShadowM ? 1 : 0;
			Out.Add(HorKey(static_cast<int32>(Near | (Shadow << 1)), I, J));
		}
	}
}

FVector UHorizonSubsystem::TileOrigin(uint64 Key) const
{
	int32 Level;
	int64 I, J;
	HorUnkey(Key, Level, I, J);
	const double T = HorTileSize(Level);
	return FVector(I * T * 100.0, J * T * 100.0, 0.0);
}

void UHorizonSubsystem::ApplyTile(uint64 Key, FHorizonTileData& Data)
{
	int32 Level;
	int64 I, J;
	HorUnkey(Key, Level, I, J);
	if (Data.Triangles.IsEmpty())
	{
		Tiles.Add(Key, FTile{nullptr, Level, 0, false});
		return;
	}
	UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(HorizonActor);
	Mesh->SetupAttachment(HorizonActor->GetRootComponent());
	Mesh->SetRelativeLocation(TileOrigin(Key));
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->bUseAsyncCooking = true;
	Mesh->bAffectDistanceFieldLighting = false;
	// Far tiles cast no shadow and stay out of the ray tracing scene: neither shows from that far.
	Mesh->SetCastShadow(Level <= 4);
	Mesh->bVisibleInRayTracing = Level <= 5;
	Mesh->RegisterComponent();
	Mesh->CreateMeshSection(0, Data.Positions, Data.Triangles, Data.Normals, Data.UVs, Data.Weights1, Data.Weights2, Data.Weights3, Data.Colors,
		TArray<FProcMeshTangent>(), false);
	Mesh->SetMaterial(0, GroundMaterial);
	const bool bWater = !Data.WaterTriangles.IsEmpty() && WaterMaterial;
	if (bWater)
	{
		TArray<FVector> Normals;
		Normals.Init(FVector::UpVector, Data.WaterPositions.Num());
		TArray<FVector2D> Still;
		Still.Init(FVector2D::ZeroVector, Data.WaterPositions.Num());
		Mesh->CreateMeshSection(1, Data.WaterPositions, Data.WaterTriangles, Normals, Data.WaterUV0, Still, Data.WaterUV2, TArray<FVector2D>(),
			TArray<FColor>(), TArray<FProcMeshTangent>(), false);
		Mesh->SetMaterial(1, WaterMaterial);
	}
	FTile Tile{Mesh, Level, Data.Positions.Num(), bWater};
	Stats.Vertices += Tile.Vertices;
	Stats.WaterTiles += bWater ? 1 : 0;
	Stats.SlowestTileMs = FMath::Max(Stats.SlowestTileMs, Data.BuildMs);
	++Stats.TilesBuilt;
	Tiles.Add(Key, Tile);
}

void UHorizonSubsystem::RemoveTile(uint64 Key)
{
	if (FTile* Tile = Tiles.Find(Key))
	{
		if (Tile->Mesh)
		{
			Stats.Vertices -= Tile->Vertices;
			Stats.WaterTiles -= Tile->bWater ? 1 : 0;
			Tile->Mesh->DestroyComponent();
		}
		Tiles.Remove(Key);
	}
}

void UHorizonSubsystem::ApplyBlock(uint64 Key, FHorizonBlockData& Data)
{
	int32 Flags;
	int64 I, J;
	HorUnkey(Key, Flags, I, J);
	const bool bShadow = (Flags & 2) != 0;
	FBlock Block;
	const FVector Origin(static_cast<double>(I * HorBlockM) * 100.0, static_cast<double>(J * HorBlockM) * 100.0, 0.0);
	for (int32 Kind = 0; Kind < Data.Instances.Num() && Kinds && Kind < Kinds->Num(); ++Kind)
	{
		const TArray<FTransform>& List = Data.Instances[Kind];
		if (List.IsEmpty())
		{
			continue;
		}
		const FHorizonKind& K = (*Kinds)[Kind];
		UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(HorizonActor);
		Component->SetStaticMesh(K.Mesh);
		for (int32 Slot = 0; Slot < K.Materials.Num(); ++Slot)
		{
			if (K.Materials[Slot])
			{
				Component->SetMaterial(Slot, K.Materials[Slot]);
			}
		}
		Component->SetMobility(EComponentMobility::Movable);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetCanEverAffectNavigation(false);
		Component->SetCastShadow(K.bCastShadow && bShadow);
		Component->bAffectDistanceFieldLighting = false;
		const float Cull = K.CullDistanceCm > 0.0f ? K.CullDistanceCm : (GHorizonPlantRadius.GetValueOnGameThread() + 150.0f) * 100.0f;
		Component->SetCullDistances(static_cast<int32>(Cull * 0.85f), static_cast<int32>(Cull));
		if (K.WindOffCm > 0.0f)
		{
			Component->SetWorldPositionOffsetDisableDistance(static_cast<int32>(K.WindOffCm));
		}
		Component->SetupAttachment(HorizonActor->GetRootComponent());
		Component->SetRelativeLocation(Origin);
		Component->RegisterComponent();
		Component->AddInstances(List, false, false, false);
		Block.Components.Add(Component);
		Block.Instances += List.Num();
	}
	Block.Trees = Data.Trees;
	Stats.PlantInstances += Block.Instances;
	Stats.TreeInstances += Block.Trees;
	Blocks.Add(Key, MoveTemp(Block));
}

void UHorizonSubsystem::RemoveBlock(uint64 Key)
{
	if (FBlock* Block = Blocks.Find(Key))
	{
		for (UInstancedStaticMeshComponent* C : Block->Components)
		{
			if (C)
			{
				C->DestroyComponent();
			}
		}
		Stats.PlantInstances -= Block->Instances;
		Stats.TreeInstances -= Block->Trees;
		Blocks.Remove(Key);
	}
}

void UHorizonSubsystem::Refresh(bool bBlocking)
{
	const FVector Camera = CameraSim();
	LastRefreshCamera = Camera;
	LastRefreshLift = SpeedLift;
	bWantRefresh = false;
	CollectTiles(Camera, WantedTiles);
	CollectBlocks(Camera, WantedBlocks);
	const bool bWater = WaterMaterial != nullptr;
	const bool bTex = bTextured;
	TSharedPtr<colony::OuterLand, ESPMode::ThreadSafe> L = Land;
	const TSharedPtr<FHorizonShape, ESPMode::ThreadSafe> S = Shape;
	TSharedPtr<TArray<FHorizonKind>, ESPMode::ThreadSafe> KindList = Kinds;

	TArray<uint64> NewTiles;
	for (const uint64 Key : WantedTiles)
	{
		if ((!Tiles.Contains(Key) || StaleTiles.Contains(Key)) && !PendingTiles.Contains(Key))
		{
			NewTiles.Add(Key);
		}
	}
	TArray<uint64> NewBlocks;
	for (const uint64 Key : WantedBlocks)
	{
		if ((!Blocks.Contains(Key) || StaleBlocks.Contains(Key)) && !PendingBlocks.Contains(Key))
		{
			NewBlocks.Add(Key);
		}
	}
	if (bBlocking)
	{
		// The first build: everything at once on all cores (a second or so), so the game opens with the horizon in place.
		TArray<TSharedPtr<FHorizonTileData, ESPMode::ThreadSafe>> TileData;
		TileData.SetNum(NewTiles.Num());
		ParallelFor(NewTiles.Num(), [&](int32 K)
		{
			int32 Level;
			int64 I, J;
			HorUnkey(NewTiles[K], Level, I, J);
			TileData[K] = HorBuildTile(*L, *S, Level, I, J, bTex, bWater);
		});
		for (int32 K = 0; K < NewTiles.Num(); ++K)
		{
			RemoveTile(NewTiles[K]);
			ApplyTile(NewTiles[K], *TileData[K]);
		}
		TArray<TSharedPtr<FHorizonBlockData, ESPMode::ThreadSafe>> BlockData;
		BlockData.SetNum(NewBlocks.Num());
		ParallelFor(NewBlocks.Num(), [&](int32 K)
		{
			int32 Flags;
			int64 I, J;
			HorUnkey(NewBlocks[K], Flags, I, J);
			BlockData[K] = HorBuildBlock(*L, *S, *KindList, I, J, (Flags & 1) != 0, Camera.X, Camera.Y);
		});
		for (int32 K = 0; K < NewBlocks.Num(); ++K)
		{
			RemoveBlock(NewBlocks[K]);
			ApplyBlock(NewBlocks[K], *BlockData[K]);
		}
		StaleTiles.Reset();
		StaleBlocks.Reset();
		return;
	}
	// Finest (nearest the camera) first.
	NewTiles.Sort([](uint64 A, uint64 B) { return (A >> 58) < (B >> 58); });
	for (const uint64 Key : NewTiles)
	{
		if (PendingTiles.Num() >= HorMaxTilesInFlight)
		{
			bWantRefresh = true;
			break;
		}
		int32 Level;
		int64 I, J;
		HorUnkey(Key, Level, I, J);
		StaleTiles.Remove(Key);
		PendingTiles.Add(Key, RimWork::Run([L, S, Level, I, J, bTex, bWater]() { return HorBuildTile(*L, *S, Level, I, J, bTex, bWater); }));
	}
	// Nearest the camera first, so a fast flight has what is under it before what is far off.
	const auto BlockAway = [&Camera](uint64 Key)
	{
		int32 Flags;
		int64 I, J;
		HorUnkey(Key, Flags, I, J);
		return FMath::Square((static_cast<double>(I) + 0.5) * HorBlockM - Camera.X) + FMath::Square((static_cast<double>(J) + 0.5) * HorBlockM - Camera.Y);
	};
	NewBlocks.Sort([&BlockAway](uint64 A, uint64 B) { return BlockAway(A) < BlockAway(B); });
	for (const uint64 Key : NewBlocks)
	{
		if (PendingBlocks.Num() >= HorMaxBlocksInFlight)
		{
			bWantRefresh = true;
			break;
		}
		int32 Flags;
		int64 I, J;
		HorUnkey(Key, Flags, I, J);
		const double CX = Camera.X;
		const double CY = Camera.Y;
		StaleBlocks.Remove(Key);
		PendingBlocks.Add(Key, RimWork::Run([L, S, KindList, Flags, I, J, CX, CY]() { return HorBuildBlock(*L, *S, *KindList, I, J, (Flags & 1) != 0, CX, CY); }));
	}
}

void UHorizonSubsystem::UpdateHoles()
{
	const USimSubsystem* const Sim = Bridge.Get();
	const UTerrainSubsystem* const Terrain = GetWorld()->GetSubsystem<UTerrainSubsystem>();
	const UJoinedPictureSubsystem* const Stills = GetWorld()->GetSubsystem<UJoinedPictureSubsystem>();
	if (!Sim || !Terrain || !Shape || Shape->FlatM <= 0.0)
	{
		return;
	}
	TArray<FTerrainPictureRect> Rects;
	Terrain->GetJoinedPictures(Rects);
	TArray<FHorizonShape::FHole> Holes;
	for (const FTerrainPictureRect& R : Rects)
	{
		FHorizonShape::FHole& H = Holes.AddDefaulted_GetRef();
		H.Tile = R.Tile;
		H.X0 = R.X;
		H.Y0 = R.Y;
		H.X1 = R.X + R.Size;
		H.Y1 = R.Y + R.Size;
		H.bWater = R.Tile == Sim->GetViewedTile() || (Stills && Stills->HasPicture(R.Tile));
	}
	if (Holes == Shape->Holes)
	{
		return;
	}
	// Whatever touches a hole that came, went or changed is made again; the threads at work keep the shape they started with.
	TArray<FHorizonShape::FHole> Changed;
	for (const FHorizonShape::FHole& H : Holes)
	{
		if (!Shape->Holes.Contains(H))
		{
			Changed.Add(H);
		}
	}
	for (const FHorizonShape::FHole& H : Shape->Holes)
	{
		if (!Holes.Contains(H))
		{
			Changed.Add(H);
		}
	}
	const TSharedPtr<FHorizonShape, ESPMode::ThreadSafe> Next = MakeShared<FHorizonShape, ESPMode::ThreadSafe>();
	Next->FlatM = Shape->FlatM;
	Next->Holes = MoveTemp(Holes);
	Shape = Next;
	const auto Touches = [&Changed](double X, double Y, double Size)
	{
		return Changed.ContainsByPredicate([=](const FHorizonShape::FHole& H) { return X < H.X1 + 1.0 && X + Size > H.X0 - 1.0 && Y < H.Y1 + 1.0 && Y + Size > H.Y0 - 1.0; });
	};
	const auto StaleTile = [&](uint64 Key)
	{
		const FVector At = TileOrigin(Key) / 100.0;
		if (Touches(At.X, At.Y, HorTileSize(static_cast<int32>(Key >> 58))))
		{
			StaleTiles.Add(Key);
		}
	};
	const auto StaleBlock = [&](uint64 Key)
	{
		int32 Flags;
		int64 I, J;
		HorUnkey(Key, Flags, I, J);
		if (Touches(static_cast<double>(I * HorBlockM), static_cast<double>(J * HorBlockM), static_cast<double>(HorBlockM)))
		{
			StaleBlocks.Add(Key);
		}
	};
	for (const TPair<uint64, FTile>& T : Tiles)
	{
		StaleTile(T.Key);
	}
	for (const auto& T : PendingTiles)
	{
		StaleTile(T.Key);
	}
	for (const TPair<uint64, FBlock>& B : Blocks)
	{
		StaleBlock(B.Key);
	}
	for (const auto& B : PendingBlocks)
	{
		StaleBlock(B.Key);
	}
	bWantRefresh = true;
}

void UHorizonSubsystem::BuildEdgeLine()
{
	if (!Land || !HorizonActor || !LineMaterial)
	{
		return;
	}
	// A strip 30 cm wide just outside the map, 3 cm over the ground: RimWorld's line round the map, seen from above.
	TArray<FVector> Positions;
	TArray<int32> Triangles;
	TArray<FVector> Normals;
	TArray<FColor> Colors;
	const double W = Land->mapWidth();
	const double H = Land->mapHeight();
	// Unlit, so a soft grey: the old near-white glowed at night.
	const FColor Color = FLinearColor(0.42f, 0.4f, 0.34f).ToFColor(false);
	const auto Add = [&](double X, double Y, double OX, double OY)
	{
		const double Z = (Land->at(X + OX * 0.01, Y + OY * 0.01).ground + 0.03) * 100.0;
		const int32 First = Positions.Num();
		Positions.Add(FVector(X * 100.0, Y * 100.0, Z));
		Positions.Add(FVector((X + OX * 0.3) * 100.0, (Y + OY * 0.3) * 100.0, Z));
		Normals.Add(FVector::UpVector);
		Normals.Add(FVector::UpVector);
		Colors.Add(Color);
		Colors.Add(Color);
		return First;
	};
	const auto Side = [&](double XA, double YA, double XB, double YB, double OX, double OY)
	{
		const int32 Steps = FMath::Max(1, FMath::RoundToInt(FMath::Max(FMath::Abs(XB - XA), FMath::Abs(YB - YA))));
		// No line where there is water on either side of the edge (sneed 2026-12-06, screenshot 9): under the water it was a
		// black seam through the lake, and out of it a glowing white strip.
		const auto Wet = [&](double X, double Y)
		{
			return Land->at(X + OX * 0.15, Y + OY * 0.15).hasWater() || Land->at(X - OX * 0.5, Y - OY * 0.5).hasWater() ||
				Land->at(X + OX * 2.0, Y + OY * 2.0).hasWater();
		};
		int32 Prev = Add(XA, YA, OX, OY);
		bool bPrevWet = Wet(XA, YA);
		for (int32 K = 1; K <= Steps; ++K)
		{
			const double T = static_cast<double>(K) / Steps;
			const double X = XA + (XB - XA) * T;
			const double Y = YA + (YB - YA) * T;
			const int32 Next = Add(X, Y, OX, OY);
			const bool bWet = Wet(X, Y);
			if (!bWet && !bPrevWet)
			{
				// Both windings: seen from above whichever way the side runs.
				Triangles.Append({Prev, Next, Prev + 1, Prev + 1, Next, Next + 1});
				Triangles.Append({Prev, Prev + 1, Next, Prev + 1, Next + 1, Next});
			}
			Prev = Next;
			bPrevWet = bWet;
		}
	};
	Side(0.0, 0.0, W, 0.0, 0.0, -1.0);
	Side(W, 0.0, W, H, 1.0, 0.0);
	Side(W, H, 0.0, H, 0.0, 1.0);
	Side(0.0, H, 0.0, 0.0, -1.0, 0.0);
	EdgeLine = NewObject<UProceduralMeshComponent>(HorizonActor);
	EdgeLine->SetupAttachment(HorizonActor->GetRootComponent());
	EdgeLine->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	EdgeLine->SetCanEverAffectNavigation(false);
	EdgeLine->SetCastShadow(false);
	EdgeLine->RegisterComponent();
	EdgeLine->CreateMeshSection(0, Positions, Triangles, Normals, TArray<FVector2D>(), Colors, TArray<FProcMeshTangent>(), false);
	EdgeLine->SetMaterial(0, LineMaterial);
	bEdgeLineShown = true;
	UpdateEdgeLine();
}

void UHorizonSubsystem::BuildWorkLine()
{
	const USimSubsystem* Sim = Bridge.Get();
	if (!Sim || !Sim->GetSim() || !HorizonActor || !LineMaterial)
	{
		return;
	}
	const colony::Map& Map = Sim->GetSim()->map();
	const int32 Half = Sim->GetSim()->areas().workHalf();
	if (Half == WorkLineHalf)
	{
		return;
	}
	WorkLineHalf = Half;
	if (WorkLine)
	{
		WorkLine->DestroyComponent();
		WorkLine = nullptr;
	}
	if (Half <= 0)
	{
		return;
	}
	// Dashes of a warm grey, 3 m on and 2 m off and 25 cm wide, over the ground or the rock's top.
	TArray<FVector> Positions;
	TArray<int32> Triangles;
	TArray<FVector> Normals;
	TArray<FColor> Colors;
	const FColor Color = FLinearColor(0.5f, 0.36f, 0.14f).ToFColor(false);
	const auto Add = [&](double X, double Y, double AcrossX, double AcrossY)
	{
		const float PX = static_cast<float>(FMath::Clamp(X, 0.5, Map.width() - 0.5));
		const float PY = static_cast<float>(FMath::Clamp(Y, 0.5, Map.height() - 0.5));
		const colony::CellPos Cell{static_cast<int>(PX), static_cast<int>(PY), 0};
		double Z = Map.heightAt(PX, PY);
		Z = Map.terrain(Cell) == colony::Terrain::Rock ? Z + Map.rockHeight(Cell) : Z;
		const float Water = Map.waterSurface(Cell);
		Z = (FMath::Max(Z, Water == Water ? static_cast<double>(Water) : Z) + 0.12) * 100.0;
		for (const double Side : {-0.125, 0.125})
		{
			Positions.Add(FVector((X + AcrossX * Side) * 100.0, (Y + AcrossY * Side) * 100.0, Z));
			Normals.Add(FVector::UpVector);
			Colors.Add(Color);
		}
		return Positions.Num() - 2;
	};
	const double X0 = Map.width() / 2 - Half;
	const double Y0 = Map.height() / 2 - Half;
	const auto Side = [&](double XA, double YA, double DX, double DY)
	{
		for (int32 K = 0; K < Half * 2; ++K)
		{
			if (K % 5 >= 3)
			{
				continue;
			}
			const int32 A = Add(XA + DX * K, YA + DY * K, DY, DX);
			const int32 B = Add(XA + DX * (K + 1), YA + DY * (K + 1), DY, DX);
			Triangles.Append({A, B, A + 1, A + 1, B, B + 1});
			Triangles.Append({A, A + 1, B, A + 1, B + 1, B});
		}
	};
	Side(X0, Y0, 1.0, 0.0);
	Side(X0, Y0 + Half * 2, 1.0, 0.0);
	Side(X0, Y0, 0.0, 1.0);
	Side(X0 + Half * 2, Y0, 0.0, 1.0);
	WorkLine = NewObject<UProceduralMeshComponent>(HorizonActor);
	WorkLine->SetupAttachment(HorizonActor->GetRootComponent());
	WorkLine->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WorkLine->SetCanEverAffectNavigation(false);
	WorkLine->SetCastShadow(false);
	WorkLine->RegisterComponent();
	WorkLine->CreateMeshSection(0, Positions, Triangles, Normals, TArray<FVector2D>(), Colors, TArray<FProcMeshTangent>(), false);
	WorkLine->SetMaterial(0, LineMaterial);
	WorkLine->SetVisibility(bEdgeLineShown);
}

bool UHorizonSubsystem::IsEdgeLineShown() const
{
	return EdgeLine && bEdgeLineShown;
}

void UHorizonSubsystem::UpdateEdgeLine()
{
	if (!EdgeLine)
	{
		return;
	}
	BuildWorkLine();
	const int32 Mode = GHorizonEdgeLine.GetValueOnGameThread();
	bool bWant = Mode > 0;
	if (Mode < 0)
	{
		const UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>();
		bWant = Overseer && Overseer->IsOverseerCamera();
	}
	// Never in a landing film (sneed 2026-12-10: "i also saw the boundary etc it should look seamless").
	if (const UCrashIntroSubsystem* Intro = GetWorld()->GetSubsystem<UCrashIntroSubsystem>(); Intro && Intro->IsPlaying())
	{
		bWant = false;
	}
	if (bWant != bEdgeLineShown)
	{
		bEdgeLineShown = bWant;
		EdgeLine->SetVisibility(bWant);
		if (WorkLine)
		{
			WorkLine->SetVisibility(bWant);
		}
	}
}

bool UHorizonSubsystem::GetDrawnHeight(const FVector& World, double& OutZ) const
{
	if (!Land)
	{
		return false;
	}
	const FVector P = (World - BuiltOrigin) / 100.0;
	const colony::OuterLandPoint Point = Land->at(P.X, P.Y);
	OutZ = BuiltOrigin.Z + (Point.ground - (Shape ? Shape->Drop(*Land, P.X, P.Y) : 0.0)) * 100.0;
	return true;
}

// Flying fast (docs/design/fly-mode.md) the finest tiles would be behind the camera before they were made: the land is drawn
// as if from higher up, by how far the camera gets in a fifth of a second, and sharpens again as it slows.
void UHorizonSubsystem::UpdateSpeedLift(const FVector& Camera, float DeltaTime)
{
	// Only the free flight: films and craft keep the land as they were made with.
	const bool bFast = !bHasFocus && LastTickCamera.X < 1.0e11 && UFlyModeSubsystem::IsFlying(GetWorld());
	const double Moved = !bFast ? 0.0 : FVector::Dist(Camera, LastTickCamera);
	LastTickCamera = Camera;
	if (DeltaTime <= 0.0f)
	{
		return;
	}
	const double Speed = Moved / DeltaTime;
	const double Want = FMath::Clamp((Speed - HorFastFromMps) * HorFastLiftSeconds, 0.0, HorFastLiftMaxM);
	// Up at once, down over a moment, so a jerk of the frame rate doesn't make the land flicker between two sizes.
	SpeedLift = Want > SpeedLift ? Want : FMath::FInterpTo(SpeedLift, Want, static_cast<double>(DeltaTime), 4.0);
	if (SpeedLift < 1.0)
	{
		SpeedLift = 0.0;
	}
}

// While tiles and blocks keep being made (a long fast flight) nothing would ever be dropped: what is far behind goes, and a
// tile goes as soon as the coarser one that takes its place is drawn, so there is still never a hole.
void UHorizonSubsystem::DropLeftBehind(const FVector& Camera)
{
	if (!PendingTiles.IsEmpty() && Tiles.Num() > WantedTiles.Num() + HorLeftBehindTiles)
	{
		const TSet<uint64> Want(WantedTiles);
		TArray<uint64> Drop;
		for (const TPair<uint64, FTile>& T : Tiles)
		{
			if (Want.Contains(T.Key))
			{
				continue;
			}
			int32 Level;
			int64 I, J;
			HorUnkey(T.Key, Level, I, J);
			while (Level < HorMaxLevel)
			{
				++Level;
				I >>= 1;
				J >>= 1;
				const uint64 Above = HorKey(Level, I, J);
				if (Want.Contains(Above) && Tiles.Contains(Above))
				{
					Drop.Add(T.Key);
					break;
				}
			}
		}
		for (const uint64 Key : Drop)
		{
			RemoveTile(Key);
		}
	}
	if (!PendingBlocks.IsEmpty())
	{
		const double Far = GHorizonPlantRadius.GetValueOnGameThread() + 2.0 * HorBlockM;
		TArray<uint64> Drop;
		for (const TPair<uint64, FBlock>& B : Blocks)
		{
			int32 Flags;
			int64 I, J;
			HorUnkey(B.Key, Flags, I, J);
			if (FMath::Abs((static_cast<double>(I) + 0.5) * HorBlockM - Camera.X) > Far || FMath::Abs((static_cast<double>(J) + 0.5) * HorBlockM - Camera.Y) > Far)
			{
				Drop.Add(B.Key);
			}
		}
		for (const uint64 Key : Drop)
		{
			RemoveBlock(Key);
		}
	}
}

void UHorizonSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("horizon");
	Super::Tick(DeltaTime);
	USimSubsystem* Sim = Bridge.Get();
	UTerrainSubsystem* Terrain = GetWorld() ? GetWorld()->GetSubsystem<UTerrainSubsystem>() : nullptr;
	if (!Sim || !Sim->GetSim() || !Terrain || GHorizonEnable.GetValueOnGameThread() == 0)
	{
		if (bBuilt || HorizonActor)
		{
			Teardown();
		}
		return;
	}
	const bool bTerrainReady = Terrain->IsBuilt() && Terrain->GetBuiltGeneration() == Sim->GetSimGeneration();
	// Over the line in one connected world the land stays the same: only a new game, a load or another land starts over.
	if (bBuilt && (BuiltGeneration != Sim->GetLandGeneration() || !Terrain->IsBuilt()))
	{
		Teardown();
	}
	if (!bBuilt)
	{
		if (!bTerrainReady)
		{
			return;
		}
		const double Start = FPlatformTime::Seconds();
		Setup();
		Refresh(true);
		bBuilt = true;
		++Stats.Builds;
		Stats.FirstBuildMs = (FPlatformTime::Seconds() - Start) * 1000.0;
		UE_LOG(LogHorizon, Display, TEXT("Horizon: %d tiles (%lld vertices), %d plant blocks (%lld plants, %lld trees) in %.0f ms"), Tiles.Num(), Stats.Vertices,
			Blocks.Num(), Stats.PlantInstances, Stats.TreeInstances, Stats.FirstBuildMs);
	}
	const FVector LandOrigin = Shape && Shape->FlatM > 0.0 ? Sim->GetHomeOrigin() : Sim->GetWorldOrigin();
	if (LandOrigin != BuiltOrigin && HorizonActor)
	{
		BuiltOrigin = LandOrigin;
		HorizonActor->SetActorLocation(BuiltOrigin);
	}
	UpdateEdgeLine();
	UpdateHoles();

	// Finished tiles and blocks.
	int32 Applied = 0;
	for (auto It = PendingTiles.CreateIterator(); It && Applied < HorAppliesPerFrame; ++It)
	{
		if (It->Value.IsReady())
		{
			TSharedPtr<FHorizonTileData, ESPMode::ThreadSafe> Data = It->Value.Get();
			RemoveTile(It->Key);
			if (Data && WantedTiles.Contains(It->Key))  // (not one the camera has already left behind)
			{
				ApplyTile(It->Key, *Data);
			}
			It.RemoveCurrent();
			++Applied;
		}
	}
	for (auto It = PendingBlocks.CreateIterator(); It && Applied < HorAppliesPerFrame; ++It)
	{
		if (It->Value.IsReady())
		{
			TSharedPtr<FHorizonBlockData, ESPMode::ThreadSafe> Data = It->Value.Get();
			RemoveBlock(It->Key);
			if (Data && WantedBlocks.Contains(It->Key))
			{
				ApplyBlock(It->Key, *Data);
			}
			It.RemoveCurrent();
			Applied += 4;
		}
	}

	// Where the camera is now: what should be drawn.
	RefreshTimer += DeltaTime;
	const FVector Camera = CameraSim();
	UpdateSpeedLift(Camera, DeltaTime);
	const bool bLiftChanged = (SpeedLift <= 0.0 && LastRefreshLift > 0.0) || FMath::Abs(SpeedLift - LastRefreshLift) > FMath::Max(10.0, LastRefreshLift * 0.25);
	bWantRefresh = bWantRefresh || (PendingTiles.IsEmpty() && !StaleTiles.IsEmpty()) || (PendingBlocks.IsEmpty() && !StaleBlocks.IsEmpty());
	if (bWantRefresh || (RefreshTimer > 0.2f && (bLiftChanged || FVector::Dist(Camera, LastRefreshCamera) > 4.0)))
	{
		RefreshTimer = 0.0f;
		Refresh(false);
	}

	DropLeftBehind(Camera);
	// Once nothing is waiting, drop what is no longer wanted (kept till now so there is never a hole).
	if (PendingTiles.IsEmpty())
	{
		TSet<uint64> Want(WantedTiles);
		TArray<uint64> Drop;
		for (const TPair<uint64, FTile>& T : Tiles)
		{
			if (!Want.Contains(T.Key))
			{
				StaleTiles.Remove(T.Key);
				Drop.Add(T.Key);
			}
		}
		for (const uint64 Key : Drop)
		{
			RemoveTile(Key);
		}
	}
	if (PendingBlocks.IsEmpty())
	{
		TSet<uint64> Want(WantedBlocks);
		TArray<uint64> Drop;
		for (const TPair<uint64, FBlock>& B : Blocks)
		{
			if (!Want.Contains(B.Key))
			{
				StaleBlocks.Remove(B.Key);
				Drop.Add(B.Key);
			}
		}
		for (const uint64 Key : Drop)
		{
			RemoveBlock(Key);
		}
	}
	Stats.Tiles = Tiles.Num();
	Stats.PlantBlocks = Blocks.Num();
	Stats.FinestLevel = 99;
	Stats.CoarsestLevel = 0;
	for (const TPair<uint64, FTile>& T : Tiles)
	{
		Stats.FinestLevel = FMath::Min(Stats.FinestLevel, T.Value.Level);
		Stats.CoarsestLevel = FMath::Max(Stats.CoarsestLevel, T.Value.Level);
	}
}
