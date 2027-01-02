#include "TerrainSubsystem.h"

#include "Async/ParallelFor.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/Texture.h"
#include "Engine/StaticMesh.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/ScopeLock.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "ProceduralMeshComponent.h"
#include "StaticMeshAttributes.h"

#include "FrameCost.h"
#include "OverseerSubsystem.h"
#include "SimSubsystem.h"
#include "TerrainDraw.h"
#include "VisualMesh.h"
#include "SimWaterSubsystem.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Farming.h"
#include "ColonySim/Floors.h"
#include "ColonySim/GlassHouses.h"
#include "ColonySim/InsectLair.h"
#include "ColonySim/Map.h"
#include "ColonySim/Oil.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/TerrainDress.h"
#include "ColonySim/World.h"

#include <array>
#include <limits>
#include <string>

DEFINE_LOG_CATEGORY_STATIC(LogSimTerrain, Log, All);

namespace
{
	TAutoConsoleVariable<int32> GTerrainEnable(
		TEXT("Terrain.Enable"), 1, TEXT("1 draws the sim's ground and plants, 0 draws nothing."), ECVF_Default);
	constexpr double TerrDugRecessCm = 35.0;  // a tunnel's plain wall goes back this far behind its scanned rock

	TAutoConsoleVariable<float> GTerrRockRecessCm(
		TEXT("Terrain.RockFaceRecessCm"), 85.0f, TEXT("How far a rock face the rock kit covers is set back into the rock, so the kit's relief stands in front of it (0: on the edge)."), ECVF_Default);
	TAutoConsoleVariable<int32> GTerrainRoofs(
		TEXT("Terrain.Roofs"), -1, TEXT("Roofs: -1 hidden in the overseer view and shown otherwise, 0 hidden, 1 shown."), ECVF_Default);
	TAutoConsoleVariable<int32> GTerrainPlantScan(
		TEXT("Terrain.PlantScan"), 24, TEXT("How many chunks a frame are checked for plants that grew, died or were built over."), ECVF_Default);

	TAutoConsoleVariable<float> GTerrainGroundCover(
		TEXT("Terrain.GroundCover"), 1.0f, TEXT("How thick the cosmetic ground cover is (data/look.json groundCover): 0 none, 1 as the file says. Read when the terrain is built."), ECVF_Default);
	TAutoConsoleVariable<int32> GTerrainGfxGroundCover(
		TEXT("Gfx.GroundCover"), 2,
		TEXT("Ground cover (grass tufts, weeds, dead leaves) in the graphics options: 0 Off, 1 Low (half), 2 High (all of it). The terrain is rebuilt when it changes."),
		ECVF_Default);

	/** Terrain.GroundCover times the graphics level's share. */
	float TerrCoverAmount()
	{
		static const float Shares[3] = {0.0f, 0.5f, 1.0f};
		return FMath::Max(GTerrainGroundCover.GetValueOnGameThread(), 0.0f) * Shares[FMath::Clamp(GTerrainGfxGroundCover.GetValueOnGameThread(), 0, 2)];
	}
	TAutoConsoleVariable<float> GTerrainWindDistance(
		TEXT("Terrain.WindDistance"), 1.0f, TEXT("Times each plant kind's wind distance (visual.windDistance): past it the leaves stop moving. 0 turns plant wind off. Read when the terrain is built."), ECVF_Default);

	TAutoConsoleVariable<float> GTerrainAheadMs(
		TEXT("Terrain.AheadMs"), 1.5f, TEXT("One connected world: how long the ground of the tiles round the player's own may take to draw each frame, in milliseconds."), ECVF_Default);

	TAutoConsoleVariable<int32> GTerrainPlantLibrary(
		TEXT("Terrain.PlantLibrary"), 1, TEXT("1 draws plants from the plant library by climate, soil and wetness (docs/design/plant-library.md), 0 each def's own few meshes. Read when the terrain is built."), ECVF_Default);

	TAutoConsoleVariable<int32> GTerrainTextured(
		TEXT("Terrain.Textured"), 1, TEXT("1 draws the ground with the terrain textures (made by the TerrainMaterials commandlet), 0 with flat vertex colours. Read when the terrain is built."), ECVF_Default);

	// The terrain material of A2 (docs/design/terrain.md), made by the TerrainMaterials commandlet; without it
	// (it is not in Git) the ground is drawn with flat vertex colours by the engine's debug material.
	const TCHAR* const TerrTexturedMaterialPath = TEXT("/Game/Rim3D/Generated/Terrain/MI_Terrain.MI_Terrain");
	const TCHAR* const TerrMaterialPath = TEXT("/Engine/EngineDebugMaterials/VertexColorMaterial.VertexColorMaterial");

	// A plant is drawn at one of this many sizes between a sprout and fully grown; a chunk's plants
	// are rebuilt only when one of them steps to another size.
	constexpr int32 TerrGrowthStages = 6;
	constexpr float TerrSproutScale = 0.2f;
	// Chunks made at a time when building everything (their mesh data is made on all cores).
	constexpr int32 TerrBuildBatch = 64;
	// The finer ground near the camera (docs/design/smooth-ground.md): how far the drawn ground may lie off its curve before a
	// chunk is split, how far down a chunk's border hangs (it hides the hair's gap to a coarser neighbour), and how far a
	// rock face goes on under the ground, whose curve may dip a little below the straight line between two corners.
	constexpr float TerrCurveSlackM = 0.008f;
	constexpr double TerrSkirtCm = 25.0;
	constexpr double TerrFaceFootCm = 40.0;
	constexpr float TerrFineM = 45.0f;    // four pieces to a metre this near
	constexpr float TerrMiddleM = 110.0f;  // two pieces

	TAutoConsoleVariable<int32> GTerrainSmoothGround(
		TEXT("Gfx.SmoothGround"), 2,
		TEXT("How finely the ground's curves are drawn near the camera: 0 Off (one step a metre), 1 Low (nearer only), 2 High. The ground's shape itself is the same."), ECVF_Default);

	const FColor TerrWaterColor(40, 90, 170);
	/** Whether the water surface (USimWaterSubsystem) is drawn over water cells; then their ground is the wet bed under it. Set on the game thread before a build. */
	bool GTerrWaterBed = false;
	const FColor TerrSandColor(210, 195, 140);
	const FColor TerrRoughStoneColor(150, 140, 125);
	const FColor TerrRockTopColor(122, 117, 112);
	const FColor TerrRockSideColor(92, 88, 84);
	const FColor TerrThickRoofUnderColor(62, 60, 58);

	uint64 TerrHash(uint64 Value)
	{
		Value += 0x9E3779B97F4A7C15ULL;
		Value = (Value ^ (Value >> 30)) * 0xBF58476D1CE4E5B9ULL;
		Value = (Value ^ (Value >> 27)) * 0x94D049BB133111EBULL;
		return Value ^ (Value >> 31);
	}

	FColor TerrShade(const FColor& Color, int32 Delta)
	{
		return FColor(
			static_cast<uint8>(FMath::Clamp(static_cast<int32>(Color.R) + Delta, 0, 255)),
			static_cast<uint8>(FMath::Clamp(static_cast<int32>(Color.G) + Delta, 0, 255)),
			static_cast<uint8>(FMath::Clamp(static_cast<int32>(Color.B) + Delta, 0, 255)));
	}

	/** The road surfaces map generation lays (docs/design/roads-bridges.md): which floor defs they are, and the floors. */
	struct FTerrRoads
	{
		const colony::Floors* Floors = nullptr;
		colony::DefId Dirt;
		colony::DefId Stone;
		colony::DefId Asphalt;

		/** 0 for no road, 1 packed dirt, 2 flagstone, 3 broken asphalt. */
		int32 At(colony::CellPos Cell) const
		{
			if (!Floors)
			{
				return 0;
			}
			const colony::DefId Floor = Floors->at(Cell);
			return !Floor.valid() ? 0 : Floor == Dirt ? 1 : Floor == Stone ? 2 : Floor == Asphalt ? 3 : 0;
		}
	};

	FTerrRoads TerrRoadsOf(const colony::Sim& Sim)
	{
		FTerrRoads Roads;
		Roads.Floors = &Sim.floors();
		Roads.Dirt = Sim.defs().idOf("Terrain", "PackedDirt");
		Roads.Stone = Sim.defs().idOf("Terrain", "Flagstone");
		Roads.Asphalt = Sim.defs().idOf("Terrain", "BrokenAsphalt");
		return Roads;
	}

	/** The colour of a cell's ground. Soil follows the fertility the plants use: gravel, soil, rich soil. */
	FColor TerrCellColor(const colony::Map& Map, const colony::Plants& Plants, const FTerrRoads& Roads, int32 X, int32 Y)
	{
		const colony::CellPos Cell{X, Y, 0};
		switch (Roads.At(Cell))
		{
			case 1: return FColor(176, 144, 100);
			case 2: return FColor(160, 156, 148);
			case 3: return FColor(58, 58, 60);
			default: break;
		}
		switch (Map.terrain(Cell))
		{
			case colony::Terrain::Water: return GTerrWaterBed ? FColor(70, 62, 48) : TerrWaterColor;
			case colony::Terrain::ShallowWater: return GTerrWaterBed ? FColor(120, 108, 84) : FColor(90, 150, 205);
			case colony::Terrain::Marsh: return FColor(70, 110, 80);
			case colony::Terrain::Mud: return FColor(105, 85, 55);
			case colony::Terrain::Sand: return TerrSandColor;
			case colony::Terrain::RoughStone: return TerrRoughStoneColor;
			case colony::Terrain::Rock: return TerrRockTopColor;
			case colony::Terrain::Soil:
			case colony::Terrain::Air:  // upper levels only (levels.md); this is the ground
			case colony::Terrain::UpperFloor: break;
		}
		const float Fertility = Plants.fertility(Cell);
		const FLinearColor Gravel(120.0f, 122.0f, 84.0f);
		const FLinearColor Soil(90.0f, 130.0f, 60.0f);
		const FLinearColor Rich(66.0f, 104.0f, 48.0f);
		const FLinearColor Mix = Fertility < 1.0f
			? FMath::Lerp(Gravel, Soil, FMath::Clamp((Fertility - 0.7f) / 0.3f, 0.0f, 1.0f))
			: FMath::Lerp(Soil, Rich, FMath::Clamp((Fertility - 1.0f) / 0.4f, 0.0f, 1.0f));
		return FColor(static_cast<uint8>(Mix.R), static_cast<uint8>(Mix.G), static_cast<uint8>(Mix.B));
	}

	/**
	 * How a vertex looks. Either one flat colour (an sRGB one, as you'd pick it in a paint program), or, with the
	 * terrain material, a mix of its texture layers (weights of sand, rock, gravel and water; the rest is grass)
	 * and a tint that multiplies them (1 is neutral). The material reads them from the vertex colour and UV 1 and 2.
	 */
	struct FTerrLook
	{
		FColor Solid;
		FLinearColor Tint = FLinearColor::White;
		float Sand = 0.0f;
		float Rock = 0.0f;
		float Gravel = 0.0f;
		float Water = 0.0f;
		float Lava = 0.0f;   // the volcano's own rock (VolcanoRock.ush) over all that; over 1: with sulphur
		float Glass = 0.0f;  // what kind: 1 obsidian, 0 rough lava rock, -1 cinder
		bool bSolid = true;

		FTerrLook(const FColor& InSolid) : Solid(InSolid) {}
		FTerrLook(const FLinearColor& InTint, float InSand, float InRock, float InGravel, float InWater)
			: Solid(FColor::White), Tint(InTint), Sand(InSand), Rock(InRock), Gravel(InGravel), Water(InWater), bSolid(false) {}
	};

	/** How a cell's ground looks with the terrain material. Soil follows the fertility the plants use: dry and gravelly, soil, rich and dark. */
	/**
	 * The terrain rules' ground cover (docs/design/terrain-rules.md, colony::CellCover) on a natural cell's look: bare rock
	 * and scree show the rock and gravel layers, moss and ferns darken and green the tint, wet ground darkens it. A map
	 * with no cover (small and test maps) gives zeros, which leave the look as it was.
	 */
	FTerrLook TerrCovered(FTerrLook Look, const colony::TerrainDress* Dress, const colony::CellPos& Cell)
	{
		if (!Dress || Look.bSolid)
		{
			return Look;
		}
		const colony::CellCover C = Dress->cover(Cell);
		const float Bare = static_cast<float>(C.bareRock) / 255.0f;
		const float Scree = static_cast<float>(C.scree) / 255.0f;
		const float Green = FMath::Max(static_cast<float>(C.moss), static_cast<float>(C.fern)) / 255.0f;
		const float Wet = static_cast<float>(C.wet) / 255.0f;
		Look.Rock = FMath::Clamp(Look.Rock + Bare, 0.0f, 1.0f);
		Look.Gravel = FMath::Clamp(Look.Gravel + Scree * (1.0f - Look.Rock), 0.0f, 1.0f);
		Look.Tint *= FMath::Lerp(FLinearColor::White, FLinearColor(0.72f, 0.84f, 0.6f), Green * 0.6f);
		Look.Tint *= FMath::Lerp(1.0f, 0.75f, Wet);
		return Look;
	}

	FTerrLook TerrCellLook(const colony::Map& Map, const colony::Plants& Plants, const FTerrRoads& Roads, int32 X, int32 Y, const colony::TerrainDress* Dress)
	{
		const colony::CellPos Cell{X, Y, 0};
		// Roads: packed dirt is the gravel and sand layers tinted brown, flagstone the rock layer, broken asphalt dark gravel.
		switch (Roads.At(Cell))
		{
			case 1: return FTerrLook(FLinearColor(0.95f, 0.8f, 0.6f), 0.35f, 0.0f, 0.65f, 0.0f);
			case 2: return FTerrLook(FLinearColor(1.05f, 1.0f, 0.95f), 0.0f, 1.0f, 0.0f, 0.0f);
			case 3: return FTerrLook(FLinearColor(0.32f, 0.32f, 0.34f), 0.0f, 0.0f, 1.0f, 0.0f);
			default: break;
		}
		switch (Map.terrain(Cell))
		{
			// Under the water surface the bed shows through: wet, dark mud and gravel in deep water, wet sand in the shallows.
			case colony::Terrain::Water: return GTerrWaterBed ? FTerrLook(FLinearColor(0.52f, 0.47f, 0.37f), 0.3f, 0.0f, 0.7f, 0.0f) : FTerrLook(FLinearColor::White, 0.0f, 0.0f, 0.0f, 1.0f);
			case colony::Terrain::ShallowWater: return GTerrWaterBed ? FTerrLook(FLinearColor(0.72f, 0.65f, 0.52f), 0.75f, 0.0f, 0.25f, 0.0f) : FTerrLook(FLinearColor(1.1f, 1.1f, 1.1f), 0.5f, 0.0f, 0.0f, 0.7f);
			case colony::Terrain::Marsh: return FTerrLook(FLinearColor(0.55f, 0.65f, 0.5f), 0.0f, 0.0f, 0.0f, 0.0f);
			case colony::Terrain::Mud: return FTerrLook(FLinearColor(0.5f, 0.38f, 0.25f), 0.0f, 0.0f, 0.5f, 0.0f);
			case colony::Terrain::Sand: return TerrCovered(FTerrLook(FLinearColor(1.15f, 1.0f, 0.75f), 1.0f, 0.0f, 0.0f, 0.0f), Dress, Cell);
			case colony::Terrain::RoughStone:
			{
				FTerrLook Look = TerrCovered(FTerrLook(FLinearColor::White, 0.0f, 0.0f, 1.0f, 0.0f), Dress, Cell);
				if (Map.volcano().on)
				{
					// Stone within the volcano's reach is the volcano's.
					const colony::VolcanoShape::Here Here = Map.volcano().at(static_cast<float>(X) + 0.5f, static_cast<float>(Y) + 0.5f);
					if (Here.own > 0.05f)
					{
						Look.Lava = 1.0f + Here.stain;
						Look.Glass = Here.glass - Here.cinder * (1.0f - Here.glass);
					}
				}
				return Look;
			}
			case colony::Terrain::Rock: return FTerrLook(FLinearColor::White, 0.0f, 1.0f, 0.0f, 0.0f);
			case colony::Terrain::Soil:
			case colony::Terrain::Air:  // upper levels only (levels.md); this is the ground
			case colony::Terrain::UpperFloor: break;
		}
		const float Fertility = Plants.fertility(Cell);
		// The mossy jungle-floor texture (L3, Megascans) has its own colour: dry ground is paler and yellower, rich ground darker.
		// The green now comes from the plants and the ground cover on top.
		const FLinearColor Dry(1.05f, 0.95f, 0.75f);
		const FLinearColor Soil(0.9f, 0.92f, 0.85f);
		const FLinearColor Rich(0.68f, 0.72f, 0.62f);
		const FLinearColor Tint = Fertility < 1.0f
			? FMath::Lerp(Dry, Soil, FMath::Clamp((Fertility - 0.7f) / 0.3f, 0.0f, 1.0f))
			: FMath::Lerp(Soil, Rich, FMath::Clamp((Fertility - 1.0f) / 0.4f, 0.0f, 1.0f));
		return TerrCovered(FTerrLook(Tint, 0.0f, 0.0f, FMath::Clamp((0.9f - Fertility) / 0.2f, 0.0f, 1.0f) * 0.7f, 0.0f), Dress, Cell);
	}

	/** Triangles with their own vertices (flat shaded), for a procedural mesh section. */
	struct FTerrMesh
	{
		TArray<FVector> Positions;
		TArray<FVector> Normals;
		TArray<FVector2D> UVs;
		TArray<FVector2D> Weights1;
		TArray<FVector2D> Weights2;
		TArray<FVector2D> Weights3;  // the volcano's rock: how much, what kind
		TArray<FColor> Colors;
		TArray<int32> Triangles;

		int32 Num() const { return Positions.Num(); }

		int32 AddVertex(const FVector& Position, const FVector& Normal, const FTerrLook& Look)
		{
			UVs.Add(FVector2D(Position.X * 0.01, Position.Y * 0.01));
			Normals.Add(Normal);
			if (Look.bSolid)
			{
				// The material reads vertex colours as linear. Alpha 1 says "use it as it is".
				Colors.Add(FLinearColor::FromSRGBColor(Look.Solid).ToFColor(false));
				Weights1.Add(FVector2D::ZeroVector);
				Weights2.Add(FVector2D::ZeroVector);
				Weights3.Add(FVector2D::ZeroVector);
			}
			else
			{
				// The tint is kept in half, so that it can go up to 2.
				FColor Tint = FLinearColor(Look.Tint.R * 0.5f, Look.Tint.G * 0.5f, Look.Tint.B * 0.5f, 0.0f).ToFColor(false);
				Tint.A = 0;
				Colors.Add(Tint);
				Weights1.Add(FVector2D(Look.Sand, Look.Rock));
				Weights2.Add(FVector2D(Look.Gravel, Look.Water));
				Weights3.Add(FVector2D(Look.Lava, Look.Glass));
			}
			return Positions.Add(Position);
		}

		/** A triangle whose front faces the `Facing` side, whichever way round the corners were given. */
		void AddFlatTriangle(const FVector& A, FVector B, FVector C, const FVector& Facing, const FTerrLook& Color)
		{
			FVector Normal = FVector::CrossProduct(C - A, B - A);
			if (Normal.IsNearlyZero(1.0e-6))
			{
				return;
			}
			if (FVector::DotProduct(Normal, Facing) < 0.0)
			{
				Swap(B, C);
				Normal = -Normal;
			}
			Normal.Normalize();
			const int32 First = AddVertex(A, Normal, Color);
			AddVertex(B, Normal, Color);
			AddVertex(C, Normal, Color);
			Triangles.Append({First, First + 1, First + 2});
		}

		/** A quad given around its edge. */
		void AddFlatQuad(const FVector& A, const FVector& B, const FVector& C, const FVector& D, const FVector& Facing, const FTerrLook& Color)
		{
			AddFlatTriangle(A, B, C, Facing, Color);
			AddFlatTriangle(A, C, D, Facing, Color);
		}
	};

	struct FTerrChunkBuild
	{
		FTerrMesh Ground;
		FTerrMesh Roof;
		TArray<TArray<FTransform>> Plants;
		uint64 PlantSignature = 0;
	};

	int32 TerrChunksFor(int32 Cells)
	{
		return (Cells + TerrainDraw::ChunkCells - 1) / TerrainDraw::ChunkCells;
	}

	/** The look between a cell's four corners (at X, Y; X + 1, Y; X, Y + 1; X + 1, Y + 1), which are all solid or none. */
	FTerrLook TerrMixLook(const FTerrLook& A, const FTerrLook& B, const FTerrLook& C, const FTerrLook& D, float FX, float FY)
	{
		const float WA = (1.0f - FX) * (1.0f - FY);
		const float WB = FX * (1.0f - FY);
		const float WC = (1.0f - FX) * FY;
		const float WD = FX * FY;
		if (A.bSolid)
		{
			const auto Mix = [&](uint8 P, uint8 Q, uint8 R, uint8 S) { return static_cast<uint8>(FMath::RoundToInt32(P * WA + Q * WB + R * WC + S * WD)); };
			return FTerrLook(FColor(Mix(A.Solid.R, B.Solid.R, C.Solid.R, D.Solid.R), Mix(A.Solid.G, B.Solid.G, C.Solid.G, D.Solid.G), Mix(A.Solid.B, B.Solid.B, C.Solid.B, D.Solid.B)));
		}
		FTerrLook Mixed(A.Tint * WA + B.Tint * WB + C.Tint * WC + D.Tint * WD, A.Sand * WA + B.Sand * WB + C.Sand * WC + D.Sand * WD, A.Rock * WA + B.Rock * WB + C.Rock * WC + D.Rock * WD,
			A.Gravel * WA + B.Gravel * WB + C.Gravel * WC + D.Gravel * WD, A.Water * WA + B.Water * WB + C.Water * WC + D.Water * WD);
		Mixed.Lava = A.Lava * WA + B.Lava * WB + C.Lava * WC + D.Lava * WD;
		Mixed.Glass = A.Glass * WA + B.Glass * WB + C.Glass * WC + D.Glass * WD;
		return Mixed;
	}

	/** How finely a chunk's ground has to be split near the camera so that its curve shows: 1 (it is as good as flat between
	 *  the corners), 2 or 4 pieces to a metre. */
	int32 TerrNeededSplit(const colony::Map& Map, int32 ChunkX, int32 ChunkY)
	{
		int32 Need = 1;
		for (int32 Y = ChunkY * TerrainDraw::ChunkCells; Y < FMath::Min((ChunkY + 1) * TerrainDraw::ChunkCells, Map.height()); ++Y)
		{
			for (int32 X = ChunkX * TerrainDraw::ChunkCells; X < FMath::Min((ChunkX + 1) * TerrainDraw::ChunkCells, Map.width()); ++X)
			{
				const colony::CellPos Cell{X, Y, 0};
				// A split in two leaves a quarter of the error.
				if (Map.terrain(Cell) == colony::Terrain::Rock || !Map.plainGround(Cell, TerrCurveSlackM * 4.0f))
				{
					return 4;
				}
				if (Need == 1 && !Map.plainGround(Cell, TerrCurveSlackM))
				{
					Need = 2;
				}
			}
		}
		return Need;
	}

	/** The ground of a chunk (section 0) and its roofs (section 1), as vertices in cm from the map's corner. The ground and the
	 *  rock's tops are the sim's curves (docs/design/smooth-ground.md), drawn with Split pieces to a metre each way. */
	void TerrBuildChunkMeshes(const colony::Map& Map, const colony::Plants& Plants, const FTerrRoads& Roads, bool bTextured,
		int32 ChunkX, int32 ChunkY, FTerrMesh& Ground, FTerrMesh& Roof, const colony::TerrainDress* Dress, int32 Split)
	{
		const int32 MapW = Map.width();
		const int32 MapH = Map.height();
		const int32 X0 = ChunkX * TerrainDraw::ChunkCells;
		const int32 Y0 = ChunkY * TerrainDraw::ChunkCells;
		const int32 X1 = FMath::Min(X0 + TerrainDraw::ChunkCells, MapW);
		const int32 Y1 = FMath::Min(Y0 + TerrainDraw::ChunkCells, MapH);
		const int32 Nx = X1 - X0;
		const int32 Ny = Y1 - Y0;
		// Faces the rock kit covers (UTerrainDressSubsystem) are drawn set back; maps with no dressing keep them on the edge.
		const bool bDressed = Dress && Dress->dressed() && GTerrRockRecessCm.GetValueOnAnyThread() > 0.0f;
		const double RecessCm = GTerrRockRecessCm.GetValueOnAnyThread();
		const double RockCm = TerrainDraw::RockHeightM * 100.0;

		// Ground height of a cell corner in cm (the map's last corner reuses the last cell's).
		const auto Height = [&Map, MapW, MapH](int32 X, int32 Y)
		{
			return static_cast<double>(Map.groundHeight(FMath::Clamp(X, 0, MapW - 1), FMath::Clamp(Y, 0, MapH - 1))) * 100.0;
		};
		const auto Corner = [&Height](int32 X, int32 Y, double Up)
		{
			return FVector(X * 100.0, Y * 100.0, Height(X, Y) + Up);
		};
		const auto IsRock = [&Map](int32 X, int32 Y)
		{
			return Map.terrain(X, Y) == colony::Terrain::Rock;
		};

		// The ground's look at each cell corner, from the cells around it.
		TArray<FTerrLook> Looks;
		Looks.Reserve((Nx + 1) * (Ny + 1));
		for (int32 VY = 0; VY <= Ny; ++VY)
		{
			for (int32 VX = 0; VX <= Nx; ++VX)
			{
				const int32 MX = X0 + VX;
				const int32 MY = Y0 + VY;
				int32 R = 0, G = 0, B = 0, Count = 0;
				FLinearColor Tint(0.0f, 0.0f, 0.0f);
				float Sand = 0.0f, Rock = 0.0f, Gravel = 0.0f, Water = 0.0f, Lava = 0.0f, Glass = 0.0f;
				for (int32 DY = -1; DY <= 0; ++DY)
				{
					for (int32 DX = -1; DX <= 0; ++DX)
					{
						const int32 CX = MX + DX;
						const int32 CY = MY + DY;
						if (CX >= 0 && CY >= 0 && CX < MapW && CY < MapH && !IsRock(CX, CY))
						{
							if (bTextured)
							{
								const FTerrLook Look = TerrCellLook(Map, Plants, Roads, CX, CY, Dress);
								Tint += Look.Tint;
								Sand += Look.Sand;
								Rock += Look.Rock;
								Gravel += Look.Gravel;
								Water += Look.Water;
								Lava += Look.Lava;
								Glass += Look.Glass;
							}
							else
							{
								const FColor Color = TerrCellColor(Map, Plants, Roads, CX, CY);
								R += Color.R;
								G += Color.G;
								B += Color.B;
							}
							++Count;
						}
					}
				}
				if (bTextured)
				{
					const float Scale = Count ? 1.0f / Count : 0.0f;
					Looks.Add(Count ? FTerrLook(FLinearColor(Tint.R * Scale, Tint.G * Scale, Tint.B * Scale), Sand * Scale, Rock * Scale, Gravel * Scale, Water * Scale)
						: FTerrLook(FLinearColor::White, 0.0f, 1.0f, 0.0f, 0.0f));
					Looks.Last().Lava = Lava * Scale;
					Looks.Last().Glass = Glass * Scale;
				}
				else
				{
					Looks.Add(FTerrLook(Count ? FColor(static_cast<uint8>(R / Count), static_cast<uint8>(G / Count), static_cast<uint8>(B / Count)) : TerrRockTopColor));
				}
			}
		}
		// Its surface: Split shared vertices to a metre on the sim's curve (Map::landHeight), with a ring round the chunk for the
		// slopes. Rock cells get no ground.
		const int32 FineX = Nx * Split;
		const int32 FineY = Ny * Split;
		const int32 Side = FineX + 1;
		const int32 Pitch = FineX + 3;
		const double Step = 1.0 / Split;
		TArray<double> Fine;
		Fine.SetNumUninitialized(Pitch * (FineY + 3));
		ParallelFor(FineY + 3, [&](int32 Row)
		{
			for (int32 Col = 0; Col < Pitch; ++Col)
			{
				Fine[Row * Pitch + Col] = static_cast<double>(Map.landHeight(static_cast<float>(X0 + (Col - 1) * Step), static_cast<float>(Y0 + (Row - 1) * Step))) * 100.0;
			}
		}, Split == 1);
		const auto FineAt = [&Fine, Pitch](int32 VX, int32 VY) { return Fine[(VY + 1) * Pitch + VX + 1]; };
		Ground.Positions.Reserve(Side * (FineY + 1));
		for (int32 VY = 0; VY <= FineY; ++VY)
		{
			for (int32 VX = 0; VX <= FineX; ++VX)
			{
				const int32 CX = FMath::Min(VX / Split, Nx - 1);
				const int32 CY = FMath::Min(VY / Split, Ny - 1);
				const int32 L = CY * (Nx + 1) + CX;
				const FVector Normal = FVector(FineAt(VX - 1, VY) - FineAt(VX + 1, VY), FineAt(VX, VY - 1) - FineAt(VX, VY + 1), 200.0 * Step).GetSafeNormal();
				Ground.AddVertex(FVector((X0 + VX * Step) * 100.0, (Y0 + VY * Step) * 100.0, FineAt(VX, VY)), Normal,
					TerrMixLook(Looks[L], Looks[L + 1], Looks[L + Nx + 1], Looks[L + Nx + 2], static_cast<float>(VX * Step - CX), static_cast<float>(VY * Step - CY)));
			}
		}
		// The mouth of the insect lair (docs/design/insect-lair.md): past its line the floor, the walls and the roof are the
		// lair's own (UInsectLairSubsystem), and so is the earth over it, so the ground stops there.
		const auto LairInner = [&Map](int32 X, int32 Y)
		{
			return Map.hasDeepLevel() && (Map.lair().mouthRock(X, Y)
				|| (Map.lair().onSeam(X, Y) && Map.lair().pastSeam(static_cast<float>(X) + 0.5f, static_cast<float>(Y) + 0.5f) > 0.0f));
		};
		// Where a swimming pool is dug, its own tiled bottom is drawn (UPoolSubsystem).
		const auto HasGround = [&](int32 X, int32 Y) { return !IsRock(X, Y) && !LairInner(X, Y) && !Map.hasPool(colony::CellPos{X, Y, 0}); };
		for (int32 VY = 0; VY < FineY; ++VY)
		{
			for (int32 VX = 0; VX < FineX; ++VX)
			{
				if (HasGround(X0 + VX / Split, Y0 + VY / Split))
				{
					const int32 I = VY * Side + VX;
					Ground.Triangles.Append({I, I + Side, I + 1, I + 1, I + Side, I + Side + 1});
				}
			}
		}
		// A chunk's border hangs down a little, so that nothing shows through where the next chunk is drawn coarser or finer.
		// Each piece faces away from the chunk.
		const auto Skirt = [&](int32 IA, int32 IB)
		{
			const int32 First = Ground.Num();
			for (const int32 I : {IA, IB})
			{
				const FVector At = Ground.Positions[I];
				const FVector Normal = Ground.Normals[I];
				const FVector2D UV = Ground.UVs[I];
				const FVector2D W1 = Ground.Weights1[I];
				const FVector2D W2 = Ground.Weights2[I];
				const FVector2D W3 = Ground.Weights3[I];
				const FColor Tint = Ground.Colors[I];
				for (const double Down : {0.0, TerrSkirtCm})
				{
					Ground.Positions.Add(At - FVector(0.0, 0.0, Down));
					Ground.Normals.Add(Normal);
					Ground.UVs.Add(UV);
					Ground.Weights1.Add(W1);
					Ground.Weights2.Add(W2);
					Ground.Weights3.Add(W3);
					Ground.Colors.Add(Tint);
				}
			}
			Ground.Triangles.Append({First, First + 2, First + 1, First + 1, First + 2, First + 3});
		};
		for (int32 V = 0; V < FineX; ++V)
		{
			if (Y0 > 0 && HasGround(X0 + V / Split, Y0))
			{
				Skirt(V, V + 1);
			}
			if (Y1 < MapH && HasGround(X0 + V / Split, Y1 - 1))
			{
				Skirt(FineY * Side + V + 1, FineY * Side + V);
			}
		}
		for (int32 V = 0; V < FineY; ++V)
		{
			if (X0 > 0 && HasGround(X0, Y0 + V / Split))
			{
				Skirt((V + 1) * Side, V * Side);
			}
			if (X1 < MapW && HasGround(X1 - 1, Y0 + V / Split))
			{
				Skirt(V * Side + FineX, (V + 1) * Side + FineX);
			}
		}

		// Rock (docs/design/mountains.md): each rock cell stands Map::rockHeight over its ground, a 4 m block alone or on a
		// hilltop, up to 100 m and more in a mountain range. Its top is one smooth surface over the cells (each corner
		// the mean of the rock round it), its sides drop to the ground where the neighbour is open: a cliff where the
		// rock rises straight up. Mined-out cells under the mountain (thick roof) keep the mountain over them.
		const FVector Up(0.0, 0.0, 1.0);
		const auto IsMass = [&Map](int32 X, int32 Y)
		{
			const colony::CellPos C{X, Y, 0};
			return Map.terrain(C) == colony::Terrain::Rock || Map.roof(C) == colony::Roof::Thick;
		};
		// Natural cliffs (docs/design/natural-cliffs.md): the sim's rock skin climbs from each natural wall's foot as a steep
		// slope, and the scanned cliffs stand in front of it (UTerrainDressSubsystem).
		const bool bNatural = Dress && Dress->dressed() && Dress->naturalCliffs();
		const std::array<float, 4> RockLook = bNatural ? Dress->rockLook() : std::array<float, 4>{0.3f, 0.3f, 0.3f, 0.0f};
		const float WaterM = Map.waterTable();
		static const colony::TerrainDress Undressed;
		const colony::TerrainDress& Tops = Dress ? *Dress : Undressed;
		const auto TopCorner = [&](int32 X, int32 Y)
		{
			return FVector(X * 100.0, Y * 100.0, static_cast<double>(Tops.rockCorner(Map, X, Y)) * 100.0);
		};
		const auto LandCorner = [&Map](int32 X, int32 Y)
		{
			return FVector(X * 100.0, Y * 100.0, static_cast<double>(Map.landHeight(static_cast<float>(X), static_cast<float>(Y))) * 100.0);
		};
		// The rock's drawn top, Split pieces to a metre like the ground, on the sim's curve (TerrainDress::rockTop) with the
		// same ring; no height (NaN) away from rock.
		TArray<double> FineTop;
		bool bAnyMass = false;
		for (int32 Y = FMath::Max(Y0 - 1, 0); Y < FMath::Min(Y1 + 1, MapH) && !bAnyMass; ++Y)
		{
			for (int32 X = FMath::Max(X0 - 1, 0); X < FMath::Min(X1 + 1, MapW) && !bAnyMass; ++X)
			{
				bAnyMass = IsMass(X, Y);
			}
		}
		if (bAnyMass)
		{
			FineTop.Init(std::numeric_limits<double>::quiet_NaN(), Pitch * (FineY + 3));
			ParallelFor(FineY + 3, [&](int32 Row)
			{
				for (int32 Col = 0; Col < Pitch; ++Col)
				{
					// Where cells meet, any rock cell that touches the point will do: they agree there.
					const int32 VX = Col - 1 + X0 * Split;
					const int32 VY = Row - 1 + Y0 * Split;
					const int32 CX = FMath::FloorToInt32(static_cast<double>(VX) / Split);
					const int32 CY = FMath::FloorToInt32(static_cast<double>(VY) / Split);
					bool bMass = false;
					for (int32 DY = VY == CY * Split ? -1 : 0; DY <= 0; ++DY)
					{
						for (int32 DX = VX == CX * Split ? -1 : 0; DX <= 0; ++DX)
						{
							bMass = bMass || (CX + DX >= 0 && CY + DY >= 0 && CX + DX < MapW && CY + DY < MapH && IsMass(CX + DX, CY + DY));
						}
					}
					if (bMass)
					{
						FineTop[Row * Pitch + Col] = static_cast<double>(Tops.rockTop(Map, static_cast<float>(VX * Step), static_cast<float>(VY * Step))) * 100.0;
					}
				}
			}, Split == 1);
		}
		const auto FineTopAt = [&FineTop, Pitch](int32 VX, int32 VY) { return FineTop[(VY + 1) * Pitch + VX + 1]; };
		// The slope at a fine vertex: from both sides, or from one at the rock's edge.
		const auto FineTopNormal = [&](int32 VX, int32 VY)
		{
			const double Here = FineTopAt(VX, VY);
			const auto Fall = [Here](double Before, double After)
			{
				const bool bBefore = FMath::IsFinite(Before);
				const bool bAfter = FMath::IsFinite(After);
				return bBefore && bAfter ? Before - After : bBefore ? (Before - Here) * 2.0 : bAfter ? (Here - After) * 2.0 : 0.0;
			};
			return FVector(Fall(FineTopAt(VX - 1, VY), FineTopAt(VX + 1, VY)), Fall(FineTopAt(VX, VY - 1), FineTopAt(VX, VY + 1)), 200.0 * Step).GetSafeNormal();
		};
		for (int32 Y = Y0; Y < Y1; ++Y)
		{
			for (int32 X = X0; X < X1; ++X)
			{
				if (LairInner(X, Y))
				{
					continue;
				}
				const bool bRock = IsRock(X, Y);
				const bool bHollow = !bRock && Map.roof(colony::CellPos{X, Y, 0}) == colony::Roof::Thick;
				if (!bRock && !bHollow)
				{
					continue;
				}
				// A lone block is a little lighter or darker than the next; a range's rock is one surface (no checkerboard).
				const bool bRange = Map.rockHeight(colony::CellPos{X, Y, 0}) > TerrainDraw::RockHeightM + 0.5f;
				const int32 Variation = bRange ? 0 : static_cast<int32>(TerrHash(static_cast<uint64>(Y) * 65536ULL + static_cast<uint64>(X)) % 15ULL) - 7;
				const FVector Low00 = LandCorner(X, Y);
				const FVector Low01 = LandCorner(X, Y + 1);
				const FVector Low10 = LandCorner(X + 1, Y);
				const FVector Low11 = LandCorner(X + 1, Y + 1);
				const FVector Top00 = TopCorner(X, Y);
				const FVector Top01 = TopCorner(X, Y + 1);
				const FVector Top10 = TopCorner(X + 1, Y);
				const FVector Top11 = TopCorner(X + 1, Y + 1);
				// Rock is the texture's rock layer; its sides are in shade.
				const float Shade = Variation * 0.01f;
				const FTerrLook TopLook = bTextured ? FTerrLook(FLinearColor(1.0f + Shade, 1.0f + Shade, 1.0f + Shade), 0.0f, 1.0f, 0.0f, 0.0f) : FTerrLook(TerrShade(TerrRockTopColor, Variation));
				const FTerrLook SideColor = bTextured ? FTerrLook(FLinearColor(0.8f + Shade, 0.8f + Shade, 0.8f + Shade), 0.0f, 1.0f, 0.0f, 0.0f) : FTerrLook(TerrShade(TerrRockSideColor, Variation));
				// The top: smooth normals, so a range's slopes read as one mountain. Over a tunnel it is part of the roof.
				FTerrMesh& TopMesh = bRock ? Ground : Roof;
				// On a natural range, rock that lies easy carries soil and litter, as on any hill; the steep parts are the map's
				// one rock, in its colour. By the sea it stays bare.
				const auto SkinLook = [&](const FVector& At, const FVector& Normal)
				{
					if (!bNatural || !bTextured)
					{
						return TopLook;
					}
					const float Salt = FMath::IsFinite(WaterM) ? FMath::Clamp((static_cast<float>(At.Z) * 0.01f - WaterM - 1.0f) / 3.0f, 0.0f, 1.0f) : 1.0f;
					const float Easy = FMath::SmoothStep(0.68f, 0.86f, static_cast<float>(Normal.Z)) * Salt;
					const auto Pulled = [&](int32 I) { return FMath::Clamp(FMath::Lerp(1.0f, RockLook[I] / 0.2f, RockLook[3]), 0.3f, 2.0f); };
					const FLinearColor Stone(Pulled(0), Pulled(1), Pulled(2));
					return FTerrLook(FMath::Lerp(Stone, FLinearColor(0.8f, 0.86f, 0.72f), Easy), 0.0f, 1.0f - Easy, 0.0f, 0.0f);
				};
				const int32 First = TopMesh.Num();
				for (int32 VY = (Y - Y0) * Split; VY <= (Y - Y0 + 1) * Split; ++VY)
				{
					for (int32 VX = (X - X0) * Split; VX <= (X - X0 + 1) * Split; ++VX)
					{
						const FVector At((X0 + VX * Step) * 100.0, (Y0 + VY * Step) * 100.0, FineTopAt(VX, VY));
						const FVector Normal = FineTopNormal(VX, VY);
						TopMesh.AddVertex(At, Normal, SkinLook(At, Normal));
					}
				}
				for (int32 VY = 0; VY < Split; ++VY)
				{
					for (int32 VX = 0; VX < Split; ++VX)
					{
						const int32 I = First + VY * (Split + 1) + VX;
						TopMesh.Triangles.Append({I, I + Split + 1, I + 1, I + 1, I + Split + 1, I + Split + 2});
					}
				}
				const FVector Ceiling(0.0, 0.0, RockCm);
				const auto Face = [&](int32 NX, int32 NY, const FVector& LowA, const FVector& LowB, const FVector& TopB, const FVector& TopA, const FVector& Out)
				{
					if (NX < 0 || NY < 0 || NX >= MapW || NY >= MapH)
					{
						return;
					}
					const bool bOpen = !IsMass(NX, NY);
					const FVector Foot(0.0, 0.0, -TerrFaceFootCm);
					if (bRock && bOpen && bNatural && TopA.Z < LowA.Z + 100.0 && TopB.Z < LowB.Z + 100.0)
					{
						// The skin already comes down to the ground here (it may stand a hand over it).
						Ground.AddFlatQuad(LowA + Foot, LowB + Foot, TopB, TopA, Out, SideColor);
					}
					else if (bRock && bOpen && bDressed)
					{
						// The terrain rules lay the rock kit along this face (docs/design/terrain-rules.md "Drawing"); its relief
						// reaches up to a metre into the rock, so the plain face goes back behind it, with a strip of top over the gap.
						const FVector In = -Out * RecessCm;
						Ground.AddFlatQuad(LowA + In + Foot, LowB + In + Foot, TopB + In, TopA + In, Out, SideColor);
						Ground.AddFlatQuad(TopA, TopB, TopB + In, TopA + In, FVector::UpVector, TopLook);
					}
					else if (bRock && bOpen)
					{
						Ground.AddFlatQuad(LowA + Foot, LowB + Foot, TopB, TopA, Out, SideColor);  // the rock's face, a cliff where it is tall
					}
					else if (bRock && !IsRock(NX, NY) && bNatural && bDressed)
					{
						// A tunnel's wall behind the scanned rock pressed against it (docs/design/natural-cliffs.md), with the floor
						// and the ceiling carried on over the gap.
						const FVector In = -Out * TerrDugRecessCm;
						const FVector Up = Ceiling - FVector(0.0, 0.0, 4.0);
						Ground.AddFlatQuad(LowA + In + Foot, LowB + In + Foot, LowB + In + Ceiling, LowA + In + Ceiling, Out, SideColor);
						Ground.AddFlatQuad(LowA, LowB, LowB + In, LowA + In, FVector::UpVector, SideColor);
						Ground.AddFlatQuad(LowA + Up, LowB + Up, LowB + In + Up, LowA + In + Up, -FVector::UpVector, SideColor);
					}
					else if (bRock && !IsRock(NX, NY))
					{
						Ground.AddFlatQuad(LowA + Foot, LowB + Foot, LowB + Ceiling, LowA + Ceiling, Out, SideColor);  // a tunnel's wall
					}
					else if (bHollow && bOpen && TopA.Z > LowA.Z + Ceiling.Z + 1.0)
					{
						Roof.AddFlatQuad(LowA + Ceiling, LowB + Ceiling, TopB, TopA, Out, SideColor);  // the mountain over a tunnel's mouth
					}
				};
				Face(X - 1, Y, Low00, Low01, Top01, Top00, FVector(-1.0, 0.0, 0.0));
				Face(X + 1, Y, Low10, Low11, Top11, Top10, FVector(1.0, 0.0, 0.0));
				Face(X, Y - 1, Low00, Low10, Top10, Top00, FVector(0.0, -1.0, 0.0));
				Face(X, Y + 1, Low01, Low11, Top11, Top01, FVector(0.0, 1.0, 0.0));
				if (bHollow)
				{
					// The tunnel's ceiling, seen from below.
					const FVector UnderRock(0.0, 0.0, RockCm - 4.0);
					const FTerrLook ThickUnder = bTextured ? FTerrLook(FLinearColor(0.45f, 0.45f, 0.45f), 0.0f, 1.0f, 0.0f, 0.0f) : FTerrLook(TerrThickRoofUnderColor);
					const FVector Below(0.0, 0.0, -1.0);
					Roof.AddFlatQuad(Low00 + UnderRock, Low01 + UnderRock, Low11 + UnderRock, Low10 + UnderRock, Below, ThickUnder);
				}
			}
		}
	}
}

namespace
{
	/** The tile's yearly climate, as the plant library asks for it; a map without a world is the usual tropical one. */
	struct FTerrClimate
	{
		float TempC = 26.0f;
		float RainMm = 2200.0f;
		bool bCoast = false;
		uint64 Seed = 1;
	};

	FTerrClimate TerrClimateOf(const colony::Sim& Sim)
	{
		FTerrClimate Out;
		if (const colony::WorldSite* Site = Sim.site())
		{
			Out.TempC = Site->temperature;
			Out.RainMm = Site->rainfall;
			Out.Seed = Site->mapSeed;
			const colony::World* World = Sim.world();
			for (int32 Dir = 0; World && Dir < 8; ++Dir)
			{
				const int Next = World->neighbour(Site->tile, Dir);
				Out.bCoast = Out.bCoast || (Next >= 0 && World->tile(Next).water);
			}
		}
		return Out;
	}

	/** Which species of the library a row of cells grows, and one def that draws each. */
	void TerrSpeciesInRow(const colony::Map& Map, const colony::Plants& Plants, const colony::PlantLibrary& Library, const colony::PlantSites& Sites, uint64 Seed,
		const TArray<int32>& DrawOfDef, const TArray<float>& FitHeightOfDef, int32 Y, TArray<int32>& Row)
	{
		for (int32 X = 0; X < Map.width(); ++X)
		{
			const colony::CellPos Cell{X, Y, 0};
			if (!Plants.has(Cell))
			{
				continue;
			}
			const uint32 DefValue = Plants.defAt(Cell).value;
			const int32 Draw = DrawOfDef[static_cast<int32>(DefValue)];
			if (Draw < 0)
			{
				continue;
			}
			const float PX = static_cast<float>(X) + 0.5f;
			const float PY = static_cast<float>(Y) + 0.5f;
			const colony::PlantPick Pick = Library.pick(Draw, Sites.at(PX, PY, Plants.fertility(Cell)), PX, PY, colony::PlantAge::Grown, Seed,
				FitHeightOfDef[static_cast<int32>(DefValue)] * 0.01f);
			if (Pick.valid())
			{
				Row[Pick.species] = static_cast<int32>(DefValue);
			}
		}
	}

	/** A joined tile's ground, made on the thread that made its map, before the game has it. */
	struct FTerrReady
	{
		const colony::Sim* Of = nullptr;
		TArray<FTerrMesh> Ground;
		TArray<FTerrMesh> Roof;
		size_t Levelled = 0;
		bool bSites = false;
		colony::PlantSites Sites;
		TArray<int32> Species;
	};
}

/** What passes between the threads that make tiles ahead and the terrain. Only `Ready` changes once it is handed out. */
struct FTerrainAhead
{
	colony::PlantLibrary Library;
	TArray<int32> DrawOfDef;
	TArray<float> FitHeightOfDef;
	bool bTextured = false;
	bool bLibrary = false;
	FCriticalSection Lock;
	TMap<int32, TSharedPtr<FTerrReady, ESPMode::ThreadSafe>> Ready;
};

namespace
{
	/** On the worker thread: nobody else touches `Sim` until this returns. No Unreal objects here. */
	void TerrGetReady(FTerrainAhead& Ahead, int32 Tile, const colony::Sim& Sim)
	{
		const TSharedPtr<FTerrReady, ESPMode::ThreadSafe> Out = MakeShared<FTerrReady, ESPMode::ThreadSafe>();
		Out->Of = &Sim;
		Out->Levelled = Sim.map().levelledCorners().size();
		const colony::Map& Map = Sim.map();
		const int32 Wide = TerrChunksFor(Map.width());
		const int32 High = TerrChunksFor(Map.height());
		Out->Ground.SetNum(Wide * High);
		Out->Roof.SetNum(Wide * High);
		const FTerrRoads Roads = TerrRoadsOf(Sim);
		for (int32 K = 0; K < Wide * High; ++K)
		{
			TerrBuildChunkMeshes(Map, Sim.plants(), Roads, Ahead.bTextured, K % Wide, K / Wide, Out->Ground[K], Out->Roof[K], &Sim.terrainDress(), 1);
		}
		if (Ahead.bLibrary)
		{
			const FTerrClimate Climate = TerrClimateOf(Sim);
			Out->Sites = colony::PlantSites::from(Map, Sim.plants(), Climate.TempC, Climate.RainMm, Climate.bCoast);
			Out->bSites = true;
			Out->Species.Init(-1, static_cast<int32>(Ahead.Library.species().size()));
			for (int32 Y = 0; Y < Map.height(); ++Y)
			{
				TerrSpeciesInRow(Map, Sim.plants(), Ahead.Library, Out->Sites, Climate.Seed, Ahead.DrawOfDef, Ahead.FitHeightOfDef, Y, Out->Species);
			}
		}
		FScopeLock Guard(&Ahead.Lock);
		Ahead.Ready.Add(Tile, Out);
	}
}

bool UTerrainSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UTerrainSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTerrainSubsystem, STATGROUP_Tickables);
}

void UTerrainSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USimSubsystem* Sim = Collection.InitializeDependency<USimSubsystem>())
	{
		EventHandle = Sim->OnSimEvent.AddUObject(this, &UTerrainSubsystem::OnSimEvent);
		Bridge = Sim;
	}
}

void UTerrainSubsystem::Deinitialize()
{
	if (USimSubsystem* Sim = Bridge.Get())
	{
		Sim->OnSimEvent.Remove(EventHandle);
	}
	// The world is going away and takes the actor and its components with it.
	TerrainActor = nullptr;
	Chunks.Reset();
	Pictures.Reset();
	// Whoever closes after this one (the fire's burnt trees) may still ask for a chunk: there are none.
	bBuilt = false;
	BuiltSim = nullptr;
	SuppressedPlants.Reset();
	Super::Deinitialize();
}

void UTerrainSubsystem::Teardown()
{
	if (TerrainActor)
	{
		TerrainActor->Destroy();
	}
	TerrainActor = nullptr;
	Chunks.Reset();
	ThinRoof.Reset();
	ThinRoofCells.Reset();
	bBuilt = false;
	BuiltSim = nullptr;
	SuppressedPlants.Reset();
	BuiltGeneration = -1;
	BuiltTile = -1;
	BuiltLand = -1;
	WorkOrder.Reset();
	NextWork = 0;
	RecheckLeft = 0;
	for (const FPicture& Picture : Pictures)
	{
		if (IsValid(Picture.TerrainActor))
		{
			Picture.TerrainActor->Destroy();
		}
	}
	Pictures.Reset();
	Stats = FTerrainStats();
}

void UTerrainSubsystem::ChunkOfCell(colony::CellPos Cell, int32& OutX, int32& OutY)
{
	OutX = FMath::FloorToInt32(static_cast<float>(Cell.x) / TerrainDraw::ChunkCells);
	OutY = FMath::FloorToInt32(static_cast<float>(Cell.y) / TerrainDraw::ChunkCells);
}

bool UTerrainSubsystem::HasChunk(int32 ChunkX, int32 ChunkY) const
{
	return bBuilt && ChunkX >= 0 && ChunkY >= 0 && ChunkX < ChunksX && ChunkY < ChunksY;
}

int32 UTerrainSubsystem::GetChunkGroundVertices(int32 ChunkX, int32 ChunkY) const
{
	return HasChunk(ChunkX, ChunkY) ? Chunks[ChunkIndex(ChunkX, ChunkY)].GroundVertices : 0;
}

int32 UTerrainSubsystem::GetChunkRoofVertices(int32 ChunkX, int32 ChunkY) const
{
	return HasChunk(ChunkX, ChunkY) ? Chunks[ChunkIndex(ChunkX, ChunkY)].RoofVertices : 0;
}

int32 UTerrainSubsystem::GetChunkPlantInstances(int32 ChunkX, int32 ChunkY) const
{
	return HasChunk(ChunkX, ChunkY) ? Chunks[ChunkIndex(ChunkX, ChunkY)].PlantCount : 0;
}

UProceduralMeshComponent* UTerrainSubsystem::GetChunkMesh(int32 ChunkX, int32 ChunkY) const
{
	return HasChunk(ChunkX, ChunkY) ? Chunks[ChunkIndex(ChunkX, ChunkY)].Mesh : nullptr;
}

void UTerrainSubsystem::MarkCellDirty(colony::CellPos Cell)
{
	if (!bBuilt)
	{
		return;
	}
	// The cell's own chunk, and the chunks of its four neighbours: rock beside a mined cell grows a side there.
	static const int32 Offsets[5][2] = {{0, 0}, {-1, 0}, {1, 0}, {0, -1}, {0, 1}};
	for (const int32(&Offset)[2] : Offsets)
	{
		int32 CX, CY;
		ChunkOfCell(colony::CellPos{Cell.x + Offset[0], Cell.y + Offset[1], 0}, CX, CY);
		if (Cell.x + Offset[0] >= 0 && Cell.y + Offset[1] >= 0 && HasChunk(CX, CY))
		{
			Chunks[ChunkIndex(CX, CY)].bGroundDirty = true;
			Chunks[ChunkIndex(CX, CY)].NeedSplit = 0;
		}
	}
}

void UTerrainSubsystem::ReadLevelledCorners(const colony::Map& Map)
{
	// Ground the sim dug flat or filled under a structure: a corner is shared by the four cells round it, and the plants on them
	// stand at the new height too.
	// Ground that became firm (built on) or open again changes too. The curve reaches two cells from a corner.
	const std::vector<uint32>& Corners = Map.reshapedCorners();
	const int64 Count = static_cast<int64>(Corners.size());
	if (Count < LevelledSeen)
	{
		LevelledSeen = 0;
	}
	for (int64 K = LevelledSeen; K < Count; ++K)
	{
		const colony::CellPos Corner = Map.cellAt(static_cast<int>(Corners[static_cast<size_t>(K)]));
		for (int32 DY = -2; DY <= 1; ++DY)
		{
			for (int32 DX = -2; DX <= 1; ++DX)
			{
				const colony::CellPos Cell{Corner.x + DX, Corner.y + DY, 0};
				if (Map.inBounds(Cell))
				{
					MarkCellDirty(Cell);
					MarkPlantDirty(Cell);
				}
			}
		}
	}
	LevelledSeen = Count;
}

void UTerrainSubsystem::MarkPlantDirty(colony::CellPos Cell)
{
	int32 CX, CY;
	ChunkOfCell(Cell, CX, CY);
	if (Cell.x >= 0 && Cell.y >= 0 && HasChunk(CX, CY))
	{
		Chunks[ChunkIndex(CX, CY)].bPlantsDirty = true;
	}
}

bool UTerrainSubsystem::BuiltSimIsShown() const
{
	const USimSubsystem* const Now = Bridge.Get();
	return BuiltSim && Now && Now->GetSim() == BuiltSim && Now->GetSimGeneration() == BuiltGeneration;
}

void UTerrainSubsystem::SetPlantSuppressed(colony::CellPos Cell, bool bSuppressed)
{
	if (!BuiltSimIsShown())
	{
		return;
	}
	const int32 Index = BuiltSim->map().index(Cell);
	const bool bChanged = bSuppressed ? !SuppressedPlants.Contains(Index) : SuppressedPlants.Contains(Index);
	if (!bChanged)
	{
		return;
	}
	if (bSuppressed)
	{
		SuppressedPlants.Add(Index);
	}
	else
	{
		SuppressedPlants.Remove(Index);
	}
	MarkPlantDirty(Cell);
}

void UTerrainSubsystem::SetPlantClearings(const TArray<FVector4f>& InClearings)
{
	if (InClearings == PlantClearings)
	{
		return;
	}
	// Both the old and the new clearings' chunks are drawn again.
	const auto MarkAround = [this](const TArray<FVector4f>& List)
	{
		for (const FVector4f& C : List)
		{
			for (int32 Y = FMath::FloorToInt32(C.Y - C.Z); Y <= FMath::FloorToInt32(C.Y + C.Z); ++Y)
			{
				for (int32 X = FMath::FloorToInt32(C.X - C.Z); X <= FMath::FloorToInt32(C.X + C.Z); ++X)
				{
					MarkPlantDirty(colony::CellPos{X, Y, 0});
				}
			}
		}
	};
	MarkAround(PlantClearings);
	PlantClearings = InClearings;
	MarkAround(PlantClearings);
}

void UTerrainSubsystem::OnSimEvent(const colony::Event& Event)
{
	const USimSubsystem* const Sim = Bridge.Get();
	if (!Sim || Sim->IsEventOfViewedMap())
	{
		MarkForEvent(Event);
		return;
	}
	// The colony's own, while another tile is drawn: its picture is one of the others.
	for (FPicture& Picture : Pictures)
	{
		if (Picture.BuiltTile < 0)
		{
			Exchange(Picture);
			MarkForEvent(Event);
			Exchange(Picture);
		}
	}
}

void UTerrainSubsystem::MarkForEvent(const colony::Event& Event)
{
	if (Event.cell.level == colony::Map::kSkyLevel)
	{
		return;  // on a floating rock: not this ground (USkyRocksSubsystem)
	}
	switch (Event.type)
	{
		case colony::EventType::CellMined:
			if (Event.cell.level != colony::Map::kDeepLevel)  // down there it is UInsectLairSubsystem's
			{
				MarkCellDirty(Event.cell);
			}
			break;
		case colony::EventType::PlantRemoved:
		case colony::EventType::PlantHarvested: MarkPlantDirty(Event.cell); break;
		case colony::EventType::PlantSown: MarkPlantDirty(Event.cell); break;
		default: break;
	}
}

void UTerrainSubsystem::LoadPlantVisuals(const colony::Sim& Sim)
{
	PlantVisuals.Reset();
	PlantMeshes.Reset();
	FoliageMaterials.Reset();
	const colony::DefDatabase& Defs = Sim.defs();
	VisualOfDef.Init(-1, static_cast<int32>(Defs.size()));
	VariantsOfDef.Init(0, static_cast<int32>(Defs.size()));
	if (!PlantMaterial)
	{
		PlantMaterial = LoadObject<UMaterialInterface>(nullptr, TerrMaterialPath);
	}
	const float WindScale = FMath::Max(GTerrainWindDistance.GetValueOnGameThread(), 0.0f);
	for (const colony::DefId Id : Defs.idsOfKind("Things"))
	{
		const colony::Def& Def = Defs.get(Id);
		if (Def.text("category") != "Plant")
		{
			continue;
		}
		FPlantVisual Visual;
		Visual.DefValue = static_cast<int32>(Id.value);
		Visual.CullDistanceCm = static_cast<float>(Def.number("visual.cullDistance", 0.0) * 100.0);
		Visual.Scale = static_cast<float>(Def.number("visual.scale", 1.0));
		Visual.Jitter = static_cast<float>(Def.number("visual.jitter", 0.15));
		Visual.WindOffCm = static_cast<float>(Def.number("visual.windDistance", 0.0) * 100.0) * WindScale;

		// Real plant meshes (L2): visual.meshes lists several, one picked per cell by its hash. Each is scaled so it stands
		// visual.fitHeight metres tall when fully grown (times visual.scale and the matching entry of visual.meshScales).
		const int32 First = PlantVisuals.Num();
		const float FitHeightCm = static_cast<float>(Def.number("visual.fitHeight", 0.0) * 100.0);
		const size_t MeshCount = FMath::Min<size_t>(Def.count("visual.meshes"), 32);
		for (size_t Index = 0; Index < MeshCount; ++Index)
		{
			const std::string Path = Def.textAt("visual.meshes", Index);
			UStaticMesh* Mesh = Path.empty() ? nullptr : LoadObject<UStaticMesh>(nullptr, UTF8_TO_TCHAR(Path.c_str()));
			if (!Mesh)
			{
				UE_LOG(LogSimTerrain, Warning, TEXT("%s: mesh %s not found"), UTF8_TO_TCHAR(Def.defName().c_str()), UTF8_TO_TCHAR(Path.c_str()));
				continue;
			}
			FPlantVisual Variant = Visual;
			Variant.Mesh = Mesh;
			Variant.Materials = FoliageFor(Mesh);
			Variant.Scale *= static_cast<float>(Def.numberAt("visual.meshScales", Index, 1.0));
			const float HeightCm = Mesh->GetBounds().GetBox().Max.Z;
			if (FitHeightCm > 0.0f && HeightCm > 1.0f)
			{
				float Fit = FMath::Clamp(FitHeightCm / HeightCm, 0.3f, 4.0f);
				// visual.maxWidth (metres): a low flat scan made tall enough would have flowers as wide as plates (sneed
				// 2026-12-25: white blobs among the plants), so it stops growing at this width.
				if (const float MostCm = static_cast<float>(Def.number("visual.maxWidth", 0.0) * 100.0); MostCm > 0.0f)
				{
					const FVector Extent = Mesh->GetBounds().BoxExtent;
					Fit = FMath::Min(Fit, MostCm / FMath::Max(2.0f * static_cast<float>(FMath::Max(Extent.X, Extent.Y)), 1.0f));
				}
				Variant.Scale *= Fit;
			}
			Variant.bCastShadow = HeightCm * Variant.Scale >= 150.0f;
			PlantMeshes.Add(Mesh);
			PlantVisuals.Add(Variant);
		}
		if (PlantVisuals.Num() > First)
		{
			VisualOfDef[static_cast<int32>(Id.value)] = First;
			VariantsOfDef[static_cast<int32>(Id.value)] = static_cast<uint8>(PlantVisuals.Num() - First);
			continue;
		}

		// A mesh of the def's own (A1 sets visual.mesh), else one made from its stem and crown shapes.
		const std::string MeshPath = Def.text("visual.mesh");
		if (!MeshPath.empty())
		{
			Visual.Mesh = LoadObject<UStaticMesh>(nullptr, UTF8_TO_TCHAR(MeshPath.c_str()));
			if (!Visual.Mesh)
			{
				UE_LOG(LogSimTerrain, Warning, TEXT("%s: mesh %s not found, drawing its shapes instead"), UTF8_TO_TCHAR(Def.defName().c_str()), UTF8_TO_TCHAR(MeshPath.c_str()));
			}
		}
		if (!Visual.Mesh)
		{
			TArray<VisualMesh::FPart> Parts;
			VisualMesh::FPart Stem;
			VisualMesh::FPart Crown;
			if (VisualMesh::ReadPlantPart(Def, "visual.stem", Stem))
			{
				Parts.Add(Stem);
			}
			if (VisualMesh::ReadPlantPart(Def, "visual.crown", Crown))
			{
				Parts.Add(Crown);
			}
			if (Parts.IsEmpty())
			{
				// A plant with no look yet: a small green cone, so it still shows.
				VisualMesh::FPart Cone;
				Cone.Shape = VisualMesh::EShape::Cone;
				Cone.Size = FVector3f(30.0f, 30.0f, 50.0f);
				Cone.Color = FLinearColor(0.25f, 0.45f, 0.15f);
				Parts.Add(Cone);
			}
			Visual.Mesh = VisualMesh::MakeMesh(this, PlantMaterial, Parts, VisualMesh::EPartSet::All, nullptr, true);
			Visual.bShapes = true;
		}
		if (!Visual.Mesh)
		{
			continue;
		}
		// Plants made from shapes (pine, cactus, agave) sway too: M_PlantShapes draws the vertex colours and bends with the
		// wind (docs/design/weather.md "Wind"), told how tall this one is. Without it, the plain vertex colour, still.
		// Never on a model: it has no vertex colours, and its bark (the first material) came out plain white (12-25).
		if (Visual.bShapes)
		{
			static const TCHAR* const ShapesPath = TEXT("/Game/Rim3D/Generated/Foliage/M_PlantShapes.M_PlantShapes");
			if (UMaterialInterface* Shapes = LoadObject<UMaterialInterface>(nullptr, ShapesPath, nullptr, LOAD_NoWarn | LOAD_Quiet))
			{
				UMaterialInstanceDynamic* Mine = UMaterialInstanceDynamic::Create(Shapes, this);
				const float HeightCm = FMath::Max(static_cast<float>(Visual.Mesh->GetBounds().GetBox().Max.Z), 10.0f);
				const bool bTree = HeightCm >= 300.0f;
				Mine->SetScalarParameterValue(TEXT("Plant Height"), HeightCm);
				Mine->SetScalarParameterValue(TEXT("Flex"), bTree ? 0.03f : 0.12f);
				Mine->SetScalarParameterValue(TEXT("Branch"), bTree ? 1.0f : 0.3f);
				Mine->SetScalarParameterValue(TEXT("Leaf"), 0.5f);
				FoliageMaterials.Add(Mine);
				Visual.Materials.Add(Mine);
			}
		}
		PlantMeshes.Add(Visual.Mesh);
		// Anything shorter than a metre and a half casts no shadow worth the cost.
		Visual.bCastShadow = Visual.Mesh->GetBounds().BoxExtent.Z * 2.0f * Visual.Scale >= 150.0f;
		VisualOfDef[static_cast<int32>(Id.value)] = PlantVisuals.Add(Visual);
		VariantsOfDef[static_cast<int32>(Id.value)] = 1;
	}
	LoadPlantLibrary(Sim);
	const USimSubsystem* Source = Bridge.Get();
	LoadGroundCover(Source ? Source->GetDataRoot() / TEXT("look.json") : FString());
	LoadRockScatter(Source ? Source->GetDataRoot() / TEXT("look.json") : FString());
	Stats.PlantKinds = PlantVisuals.Num();
	CheckPlantPictures();
}

void UTerrainSubsystem::CheckPlantPictures()
{
	// The colour picture's name in each family of plant and rock materials (FoliageMaterials and PlantArt; PlaceholderArt).
	static const TCHAR* const PictureNames[] = {TEXT("Albedo"), TEXT("BaseColorTexture")};
	const auto HasPicture = [](const UMaterialInterface* Material)
	{
		for (const TCHAR* Name : PictureNames)
		{
			// The engine's own pictures are the plain stand-ins a master starts with.
			UTexture* Picture = nullptr;
			if (Material->GetTextureParameterValue(FHashedMaterialParameterInfo(Name), Picture) && Picture && !Picture->GetPathName().StartsWith(TEXT("/Engine/")))
			{
				return true;
			}
		}
		return false;
	};
	Stats.PlainPlants.Reset();
	for (const FPlantVisual& Visual : PlantVisuals)
	{
		if (Visual.bShapes || !Visual.Mesh)
		{
			continue;  // drawn in its vertex colours
		}
		for (int32 Slot = 0; Slot < Visual.Mesh->GetStaticMaterials().Num(); ++Slot)
		{
			const UMaterialInterface* Mine = Visual.Materials.IsValidIndex(Slot) ? Visual.Materials[Slot] : nullptr;
			const UMaterialInterface* Drawn = Mine ? Mine : Visual.Mesh->GetMaterial(Slot);
			if (Drawn && HasPicture(Drawn))
			{
				continue;
			}
			const FString What = FString::Printf(TEXT("%s, material %d (%s)"), *Visual.Mesh->GetName(), Slot, Drawn ? *Drawn->GetPathName() : TEXT("none"));
			if (Drawn && !Mine && !Drawn->GetPathName().StartsWith(TEXT("/Game/Rim3D/")))
			{
				// A bought plant's own material, whose picture may go by another name.
				UE_LOG(LogSimTerrain, Warning, TEXT("Plant picture not known: %s"), *What);
				continue;
			}
			UE_LOG(LogSimTerrain, Error, TEXT("Plant drawn plain, without its picture: %s"), *What);
			Stats.PlainPlants.AddUnique(What);
		}
	}
}

void UTerrainSubsystem::LoadPlantLibrary(const colony::Sim& Sim)
{
	const double Start = FPlatformTime::Seconds();
	const colony::DefDatabase& Defs = Sim.defs();
	const colony::Map& Map = Sim.map();
	const colony::Plants& Plants = Sim.plants();
	LibraryFirst = PlantVisuals.Num();
	LibraryKinds = 0;
	KindOfModel.Reset();
	LibraryCellKey.Reset();
	LibraryCellKind.Reset();
	DrawOfDef.Init(-1, static_cast<int32>(Defs.size()));
	FitHeightOfDef.Init(0.0f, static_cast<int32>(Defs.size()));
	PlantLib = colony::PlantLibrary();
	PlantLibSites = colony::PlantSites();
	if (GTerrainPlantLibrary.GetValueOnGameThread() == 0)
	{
		return;
	}
	PlantLib = colony::PlantLibrary::from(Defs);
	if (PlantLib.empty())
	{
		return;
	}
	const FTerrClimate Climate = TerrClimateOf(Sim);
	PlantLibSeed = Climate.Seed;
	PlantLibSites = colony::PlantSites::from(Map, Plants, Climate.TempC, Climate.RainMm, Climate.bCoast);
	SpeciesLoaded.Init(0, static_cast<int32>(PlantLib.species().size()));
	for (const colony::DefId Id : Defs.idsOfKind("Things"))
	{
		const colony::Def& Def = Defs.get(Id);
		if (Def.text("category") == "Plant")
		{
			DrawOfDef[static_cast<int32>(Id.value)] = PlantLib.drawIndex(Def.defName());
			FitHeightOfDef[static_cast<int32>(Id.value)] = static_cast<float>(Def.number("visual.fitHeight", 0.0) * Def.number("visual.scale", 1.0) * 100.0);
		}
	}
	const int32 Cells = Map.width() * Map.height();
	KindOfModel.Init(-1, static_cast<int32>(PlantLib.models().size()));

	// Which species this map grows, and one def that draws each (its view and wind distances serve for the model).
	TArray<TArray<int32>> RowSpecies;
	RowSpecies.SetNum(Map.height());
	ParallelFor(Map.height(), [this, &Map, &Plants, &RowSpecies](int32 Y)
	{
		RowSpecies[Y].Init(-1, static_cast<int32>(PlantLib.species().size()));
		TerrSpeciesInRow(Map, Plants, PlantLib, PlantLibSites, PlantLibSeed, DrawOfDef, FitHeightOfDef, Y, RowSpecies[Y]);
	});
	int32 Species = 0;
	int32 Missing = 0;
	for (int32 S = 0; S < static_cast<int32>(PlantLib.species().size()); ++S)
	{
		int32 DefValue = -1;
		for (const TArray<int32>& Row : RowSpecies)
		{
			DefValue = FMath::Max(DefValue, Row[S]);
		}
		if (DefValue < 0)
		{
			continue;
		}
		++Species;
		LoadSpecies(Defs, S, DefValue, Missing);
	}
	LibraryKinds = PlantVisuals.Num() - LibraryFirst;
	if (LibraryKinds > 0)
	{
		LibraryCellKey.Init(0, Cells);
		LibraryCellKind.Init(-1, Cells);
	}
	UE_LOG(LogSimTerrain, Display, TEXT("Plant library: %d kinds of plant suit this land (%.0f C, %.0f mm a year%s), %d models loaded, %d missing%s, %.0f ms"), Species, Climate.TempC, Climate.RainMm,
		Climate.bCoast ? TEXT(", coast") : TEXT(""), LibraryKinds, Missing, Missing > 0 ? TEXT(" (run the PlantArt commandlet)") : TEXT(""), (FPlatformTime::Seconds() - Start) * 1000.0);
}

void UTerrainSubsystem::LoadSpecies(const colony::DefDatabase& Defs, int32 Species, int32 DefValue, int32& Missing)
{
	if (!SpeciesLoaded.IsValidIndex(Species) || SpeciesLoaded[Species] != 0)
	{
		return;
	}
	SpeciesLoaded[Species] = 1;
	const float WindScale = FMath::Max(GTerrainWindDistance.GetValueOnGameThread(), 0.0f);
	const colony::Def& Def = Defs.get(colony::DefId{static_cast<uint32>(DefValue)});
	for (const std::vector<uint32_t>& Models : PlantLib.species()[static_cast<size_t>(Species)].models)
	{
		for (const uint32_t Model : Models)
		{
			const FString Name = UTF8_TO_TCHAR(PlantLib.models()[Model].mesh.c_str());
			UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Rim3D/Generated/Plants/%s.%s"), *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (!Mesh)
			{
				++Missing;
				continue;
			}
			FPlantVisual Visual;
			Visual.DefValue = DefValue;
			Visual.Mesh = Mesh;
			Visual.HeightCm = FMath::Max(PlantLib.models()[Model].heightM * 100.0f, 2.0f);
			Visual.CullDistanceCm = static_cast<float>(Def.number("visual.cullDistance", 0.0) * 100.0);
			Visual.Jitter = static_cast<float>(Def.number("visual.jitter", 0.15));
			Visual.WindOffCm = static_cast<float>(Def.number("visual.windDistance", 0.0) * 100.0) * WindScale;
			Visual.bCastShadow = Visual.HeightCm >= 150.0f;
			PlantMeshes.Add(Mesh);
			KindOfModel[static_cast<int32>(Model)] = PlantVisuals.Add(Visual);
		}
	}
}

int32 UTerrainSubsystem::LibraryKind(const colony::Plants& Plants, uint32 DefValue, colony::CellPos Cell, int32 Index, colony::PlantAge Age) const
{
	// Some keep the look they had before the library: more variety, and nothing the game had is lost.
	const float Roll = static_cast<float>(TerrHash(static_cast<uint64>(Index) * 13ULL + 0x3C6EF372ULL) & 0xFFFF) / 65536.0f;
	if (Roll < PlantLib.keepOld())
	{
		return -1;
	}
	const float PX = static_cast<float>(Cell.x) + 0.5f;
	const float PY = static_cast<float>(Cell.y) + 0.5f;
	const colony::PlantPick Pick = PlantLib.pick(DrawOfDef[static_cast<int32>(DefValue)], PlantLibSites.at(PX, PY, Plants.fertility(Cell)), PX, PY, Age, PlantLibSeed,
		FitHeightOfDef[static_cast<int32>(DefValue)] * 0.01f);
	return Pick.valid() ? KindOfModel[Pick.model] : -1;
}

int32 UTerrainSubsystem::PlantKind(const colony::Map& Map, const colony::Plants& Plants, int32 Kind, uint32 DefValue, colony::CellPos Cell) const
{
	const int32 Index = Map.index(Cell);
	if (LibraryKinds > 0 && DrawOfDef[static_cast<int32>(DefValue)] >= 0)
	{
		const float Life = static_cast<float>(Plants.ageHours(Cell)) / static_cast<float>(FMath::Max(Plants.lifespanHours(colony::DefId{DefValue}), 1u));
		const float Health = static_cast<float>(Plants.hitPoints(Cell)) / static_cast<float>(FMath::Max(Plants.maxHitPoints(Cell), 1));
		const colony::PlantAge Age = colony::plantAgeOf(Plants.growth(Cell), Life, Health, false);
		const uint32 Key = DefValue * 8u + static_cast<uint32>(Age) + 1u;
		if (LibraryCellKey[Index] != Key)
		{
			LibraryCellKind[Index] = LibraryKind(Plants, DefValue, Cell, Index, Age);
			LibraryCellKey[Index] = Key;
		}
		if (LibraryCellKind[Index] >= 0)
		{
			return LibraryCellKind[Index];
		}
	}
	return PlantVariant(Kind, DefValue, Index);
}

TArray<UMaterialInterface*> UTerrainSubsystem::FoliageFor(UStaticMesh* Mesh)
{
	// The Electric Dreams plant materials were saved with Substrate on and draw black here; the FoliageMaterials commandlet
	// makes a plain copy of each (MI_<name>_R3D), which replaces it on the instances.
	TArray<UMaterialInterface*> Out;
	bool bAny = false;
	for (int32 Slot = 0; Mesh && Slot < Mesh->GetStaticMaterials().Num(); ++Slot)
	{
		UMaterialInterface* Original = Mesh->GetMaterial(Slot);
		UMaterialInterface* Mine = nullptr;
		if (Original)
		{
			const FString Name = Original->GetName() + TEXT("_R3D");
			Mine = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Rim3D/Generated/Foliage/%s.%s"), *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
		}
		if (Mine)
		{
			FoliageMaterials.AddUnique(Mine);
			bAny = true;
		}
		Out.Add(Mine);
	}
	if (!bAny)
	{
		Out.Reset();
	}
	return Out;
}

void UTerrainSubsystem::LoadGroundCover(const FString& LookPath)
{
	Cover = FGroundCover();
	const float Amount = TerrCoverAmount();
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (Amount <= 0.0f || LookPath.IsEmpty() || !FFileHelper::LoadFileToString(Text, *LookPath)
		|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		return;
	}
	const TSharedPtr<FJsonObject>* CoverJson = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* Meshes = nullptr;
	if (!Root->TryGetObjectField(TEXT("groundCover"), CoverJson) || !(*CoverJson)->TryGetArrayField(TEXT("meshes"), Meshes))
	{
		return;
	}
	const TSharedPtr<FJsonObject>& Json = *CoverJson;
	double FitHeight = 0.25, Cull = 45.0, Jitter = 0.25, WindDistance = 25.0;
	Json->TryGetNumberField(TEXT("fitHeight"), FitHeight);
	Json->TryGetNumberField(TEXT("cullDistance"), Cull);
	Json->TryGetNumberField(TEXT("jitter"), Jitter);
	Json->TryGetNumberField(TEXT("windDistance"), WindDistance);
	Json->TryGetNumberField(TEXT("minFertility"), Cover.MinFertility);
	Json->TryGetNumberField(TEXT("chancePoor"), Cover.ChancePoor);
	Json->TryGetNumberField(TEXT("chanceRich"), Cover.ChanceRich);
	Json->TryGetNumberField(TEXT("perCell"), Cover.PerCell);
	Json->TryGetNumberField(TEXT("underPlants"), Cover.UnderPlants);
	Cover.ChancePoor *= Amount;
	Cover.ChanceRich *= Amount;
	Cover.PerCell = FMath::Clamp(Cover.PerCell, 1, 6);
	const float WindScale = FMath::Max(GTerrainWindDistance.GetValueOnGameThread(), 0.0f);
	const int32 First = PlantVisuals.Num();
	for (const TSharedPtr<FJsonValue>& Value : *Meshes)
	{
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Value->AsString());
		if (!Mesh)
		{
			UE_LOG(LogSimTerrain, Warning, TEXT("groundCover: mesh %s not found"), *Value->AsString());
			continue;
		}
		FPlantVisual Visual;
		Visual.Mesh = Mesh;
		Visual.Materials = FoliageFor(Mesh);
		Visual.CullDistanceCm = static_cast<float>(Cull * 100.0);
		Visual.Jitter = static_cast<float>(Jitter);
		Visual.WindOffCm = static_cast<float>(WindDistance * 100.0) * WindScale;
		const float HeightCm = Mesh->GetBounds().GetBox().Max.Z;
		// Megascans meshes are real size already; the fit only nudges them (flat ones, dead leaves, would blow up).
		Visual.Scale = HeightCm > 1.0f ? FMath::Clamp(static_cast<float>(FitHeight * 100.0) / HeightCm, 0.6f, 2.5f) : 1.0f;
		Visual.bCastShadow = false;
		PlantMeshes.Add(Mesh);
		PlantVisuals.Add(Visual);
	}
	Cover.Listed = PlantVisuals.Num() - First;
	double LibraryShare = 0.0, EdgeChance = 0.0;
	Json->TryGetNumberField(TEXT("libraryShare"), LibraryShare);
	Json->TryGetNumberField(TEXT("edgeChance"), EdgeChance);
	Cover.LibraryShare = static_cast<float>(LibraryShare);
	Cover.EdgeChance = static_cast<float>(EdgeChance) * Amount;
	LoadLibraryCover(static_cast<float>(Cull * 100.0), static_cast<float>(WindDistance * 100.0) * WindScale);
	if (PlantVisuals.Num() > First)
	{
		Cover.First = First;
		Cover.Count = PlantVisuals.Num() - First;
	}
	UE_LOG(LogSimTerrain, Display, TEXT("Ground cover: %d meshes, chance %.2f to %.2f a try, %d tries a cell"), Cover.Count, Cover.ChancePoor, Cover.ChanceRich, Cover.PerCell);
}

void UTerrainSubsystem::LoadLibraryCover(float FadeCm, float WindCm)
{
	if (PlantLib.empty() || PlantLibSites.empty() || !Bridge.IsValid() || !Bridge->GetSim())
	{
		return;
	}
	const colony::Map& Map = Bridge->GetSim()->map();
	const colony::Plants& Plants = Bridge->GetSim()->plants();
	Cover.Draws[0] = PlantLib.drawIndex("GroundCoverOpen");
	Cover.Draws[1] = PlantLib.drawIndex("GroundCoverShade");
	Cover.Draws[2] = PlantLib.drawIndex("GroundCoverEdge");
	Cover.KindOfModel.Init(-1, static_cast<int32>(PlantLib.models().size()));
	// Which kinds this land's soil grows, from every fourth cell: patches are metres wide, so none is missed for long.
	const int32 KindCount = static_cast<int32>(PlantLib.species().size());
	TArray<TArray<bool>> RowSeen;
	RowSeen.SetNum((Map.height() + 3) / 4);
	ParallelFor(RowSeen.Num(), [this, &Map, &Plants, &RowSeen, KindCount](int32 Row)
	{
		TArray<bool>& Seen = RowSeen[Row];
		Seen.Init(false, KindCount * 3);
		for (int32 X = 0; X < Map.width(); X += 4)
		{
			const colony::CellPos Cell{X, Row * 4, 0};
			if (Map.terrain(Cell) != colony::Terrain::Soil)
			{
				continue;
			}
			const float PX = static_cast<float>(X) + 0.5f;
			const float PY = static_cast<float>(Cell.y) + 0.5f;
			const colony::PlantSite Site = PlantLibSites.at(PX, PY, Plants.fertility(Cell));
			for (int32 Sort = 0; Sort < 3; ++Sort)
			{
				const colony::PlantPick Pick = PlantLib.pick(Cover.Draws[Sort], Site, PX, PY, Sort == 2 ? colony::PlantAge::Young : colony::PlantAge::Grown, PlantLibSeed);
				if (Pick.valid())
				{
					Seen[Sort * KindCount + Pick.species] = true;
				}
			}
		}
	});
	int32 Loaded = 0;
	int32 Absent = 0;
	for (int32 Slot = 0; Slot < KindCount * 3; ++Slot)
	{
		if (!RowSeen.ContainsByPredicate([Slot](const TArray<bool>& Seen) { return Seen[Slot]; }))
		{
			continue;
		}
		const colony::PlantSpecies& Kind = PlantLib.species()[static_cast<size_t>(Slot % KindCount)];
		const bool bEdge = Slot / KindCount == 2;
		// Litter and other scans have no young or grown models of their own: every age they do have will serve.
		for (const std::vector<uint32_t>& Models : Kind.models)
		{
			for (const uint32_t Model : Models)
			{
				const colony::PlantModel& Made = PlantLib.models()[Model];
				if (Cover.KindOfModel[static_cast<int32>(Model)] >= 0 || Made.heightM > (bEdge ? 1.3f : 0.6f))
				{
					continue;  // cover is walked through and hides nobody
				}
				const FString Name = UTF8_TO_TCHAR(Made.mesh.c_str());
				UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Rim3D/Generated/Plants/%s.%s"), *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
				if (!Mesh)
				{
					++Absent;
					continue;
				}
				FPlantVisual Visual;
				Visual.Mesh = Mesh;
				Visual.CullDistanceCm = FadeCm * (bEdge ? 1.6f : 1.0f);
				Visual.Jitter = 0.2f;
				Visual.WindOffCm = WindCm;
				Visual.HeightCm = Made.heightM * 100.0f;
				Visual.bCastShadow = Made.heightM > 0.5f;
				PlantMeshes.Add(Mesh);
				Cover.KindOfModel[static_cast<int32>(Model)] = PlantVisuals.Add(Visual);
				++Loaded;
			}
		}
	}
	UE_LOG(LogSimTerrain, Display, TEXT("Plant library ground cover: %d models loaded, %d missing"), Loaded, Absent);
}

int32 UTerrainSubsystem::LibraryCover(int32 Sort, const colony::PlantSite& Site, float PX, float PY, uint64 Hash) const
{
	const colony::PlantPick Pick = PlantLib.pick(Cover.Draws[Sort], Site, PX, PY, Sort == 2 ? colony::PlantAge::Young : colony::PlantAge::Grown, PlantLibSeed);
	if (!Pick.valid())
	{
		return -1;
	}
	if (Cover.KindOfModel[Pick.model] >= 0)
	{
		return Cover.KindOfModel[Pick.model];
	}
	// The picked one is too tall or not made: another of its kind.
	const colony::PlantSpecies& Kind = PlantLib.species()[static_cast<size_t>(Pick.species)];
	for (const std::vector<uint32_t>& Models : Kind.models)
	{
		if (!Models.empty())
		{
			const int32 Found = Cover.KindOfModel[static_cast<int32>(Models[static_cast<size_t>(Hash % Models.size())])];
			if (Found >= 0)
			{
				return Found;
			}
		}
	}
	return -1;
}

void UTerrainSubsystem::ReadThinRoof(bool& bOutChanged)
{
	bOutChanged = false;
	USimSubsystem* Sim = Bridge.Get();
	if (!Sim || !Sim->GetSim())
	{
		return;
	}
	const colony::Snapshot& Snapshot = Sim->GetCurrentSnapshot();
	const colony::Map& Map = Sim->GetSim()->map();
	// Which ground is under a room's roof, for the plants (the roofs themselves are drawn by ULevelsSubsystem). Not under a
	// glass house (glass-houses.md): its plants grow.
	const colony::GlassHouses& Glass = Sim->GetSim()->glassHouses();
	if (bBuilt && Snapshot.roofChanges == LastRoofChanges && Glass.changes() == LastRoofGlassChanges)
	{
		return;
	}
	LastRoofChanges = Snapshot.roofChanges;
	LastRoofGlassChanges = Glass.changes();
	TArray<uint8> Flags;
	Flags.Init(0, Map.width() * Map.height());
	TArray<int32> Cells;
	Cells.Reserve(static_cast<int32>(Snapshot.roofCells.size()));
	for (const colony::CellPos& Cell : Snapshot.roofCells)
	{
		if (Map.onGround(Cell) && Glass.houseOfWallOrFloor(Cell) == nullptr)
		{
			const int32 Index = Map.index(Cell);
			Flags[Index] = 1;
			Cells.Add(Index);
		}
	}
	if (bBuilt && ThinRoof.Num() == Flags.Num())
	{
		const auto Dirty = [this, &Map](int32 Index)
		{
			int32 CX, CY;
			ChunkOfCell(Map.cellAt(Index), CX, CY);
			if (HasChunk(CX, CY))
			{
				Chunks[ChunkIndex(CX, CY)].bGroundDirty = true;
			}
		};
		for (const int32 Index : Cells)
		{
			if (!ThinRoof[Index])
			{
				Dirty(Index);
			}
		}
		for (const int32 Index : ThinRoofCells)
		{
			if (!Flags[Index])
			{
				Dirty(Index);
			}
		}
	}
	ThinRoof = MoveTemp(Flags);
	ThinRoofCells = MoveTemp(Cells);
	bOutChanged = true;
}

void UTerrainSubsystem::SetGroundSurface(const FTerrainGroundSurface& Surface)
{
	const bool bSame = Surface.State == GroundSurface.State && Surface.Map.Equals(GroundSurface.Map) && Surface.Detail == GroundSurface.Detail &&
		Surface.Puddles == GroundSurface.Puddles && Surface.Tracks == GroundSurface.Tracks && FMath::IsNearlyEqual(Surface.Rain, GroundSurface.Rain, 0.005f);
	if (bSame)
	{
		return;
	}
	GroundSurface = Surface;
	GroundSurfaceTexture = Surface.State;
	ApplyGroundSurface();
}

void UTerrainSubsystem::ApplyGroundSurface()
{
	if (!GroundDynamic)
	{
		return;
	}
	// Without a state texture the puddles and tracks are off; the detail (mud layer, parallax) works on its own.
	const bool bState = GroundSurface.State != nullptr;
	if (bState)
	{
		GroundDynamic->SetTextureParameterValue(TEXT("GroundState"), GroundSurface.State);
	}
	GroundDynamic->SetScalarParameterValue(TEXT("GroundMapX"), GroundSurface.Map.R);
	GroundDynamic->SetScalarParameterValue(TEXT("GroundMapY"), GroundSurface.Map.G);
	GroundDynamic->SetScalarParameterValue(TEXT("GroundInvW"), GroundSurface.Map.B);
	GroundDynamic->SetScalarParameterValue(TEXT("GroundInvH"), GroundSurface.Map.A);
	GroundDynamic->SetScalarParameterValue(TEXT("GroundDetail"), GroundSurface.Detail);
	GroundDynamic->SetScalarParameterValue(TEXT("GroundPuddles"), bState ? GroundSurface.Puddles : 0.0f);
	GroundDynamic->SetScalarParameterValue(TEXT("GroundTracks"), bState ? GroundSurface.Tracks : 0.0f);
	GroundDynamic->SetScalarParameterValue(TEXT("GroundRain"), GroundSurface.Rain);
}

void UTerrainSubsystem::SetGroundWetness(float Wetness)
{
	GroundWetness = FMath::Clamp(Wetness, 0.0f, 1.0f);
	if (GroundDynamic)
	{
		GroundDynamic->SetScalarParameterValue(TEXT("Wetness"), GroundWetness);
	}
}

bool UTerrainSubsystem::WantRoofs() const
{
	const int32 Mode = GTerrainRoofs.GetValueOnGameThread();
	if (Mode >= 0)
	{
		return Mode != 0;
	}
	const UOverseerSubsystem* Overseer = GetWorld() ? GetWorld()->GetSubsystem<UOverseerSubsystem>() : nullptr;
	return !(Overseer && Overseer->IsOverseerCamera()) || Overseer->AreRoofsShown();
}

void UTerrainSubsystem::UpdateRoofVisibility(bool bForce)
{
	const bool bWant = WantRoofs();
	if (!bForce && bWant == bRoofsShown)
	{
		return;
	}
	bRoofsShown = bWant;
	for (FChunk& Chunk : Chunks)
	{
		if (Chunk.RoofMesh)
		{
			Chunk.RoofMesh->SetHiddenInGame(!bRoofsShown);
		}
	}
}

void UTerrainSubsystem::CreateChunk(int32 ChunkX, int32 ChunkY)
{
	FChunk& Chunk = Chunks[ChunkIndex(ChunkX, ChunkY)];
	Chunk.Mesh = NewObject<UProceduralMeshComponent>(TerrainActor);
	Chunk.Mesh->bUseAsyncCooking = false;
	Chunk.Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Chunk.Mesh->SetCanEverAffectNavigation(false);
	Chunk.Mesh->SetupAttachment(TerrainActor->GetRootComponent());
	Chunk.Mesh->RegisterComponent();
	// Roofs on their own component: hidden in game, they still cast their shadow and shade the light under them.
	Chunk.RoofMesh = NewObject<UProceduralMeshComponent>(TerrainActor);
	Chunk.RoofMesh->bUseAsyncCooking = false;
	Chunk.RoofMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Chunk.RoofMesh->SetCanEverAffectNavigation(false);
	Chunk.RoofMesh->bCastHiddenShadow = true;
	Chunk.RoofMesh->bAffectIndirectLightingWhileHidden = true;
	Chunk.RoofMesh->SetHiddenInGame(!bRoofsShown);
	Chunk.RoofMesh->SetupAttachment(TerrainActor->GetRootComponent());
	Chunk.RoofMesh->RegisterComponent();
	Chunk.Plants.Init(nullptr, PlantVisuals.Num());
}

namespace
{
	void TerrApplySection(UProceduralMeshComponent* Mesh, int32 Section, FTerrMesh& Data, UMaterialInterface* Material)
	{
		if (Data.Num() == 0)
		{
			Mesh->ClearMeshSection(Section);
			return;
		}
		Mesh->CreateMeshSection(Section, Data.Positions, Data.Triangles, Data.Normals, Data.UVs, Data.Weights1, Data.Weights2, Data.Weights3, Data.Colors, TArray<FProcMeshTangent>(), false);
		if (Material)
		{
			Mesh->SetMaterial(Section, Material);
		}
	}
}

void UTerrainSubsystem::RebuildChunkGround(int32 ChunkX, int32 ChunkY)
{
	const double Start = FPlatformTime::Seconds();
	const colony::Sim& Sim = *BuiltSim;
	FChunk& Chunk = Chunks[ChunkIndex(ChunkX, ChunkY)];
	FTerrMesh Ground;
	FTerrMesh Roof;
	TerrBuildChunkMeshes(Sim.map(), Sim.plants(), TerrRoadsOf(Sim), bTextured, ChunkX, ChunkY, Ground, Roof, &Sim.terrainDress(), Chunk.Split);
	Stats.GroundVertices += Ground.Num() - Chunk.GroundVertices;
	Stats.RoofVertices += Roof.Num() - Chunk.RoofVertices;
	Chunk.GroundVertices = Ground.Num();
	Chunk.RoofVertices = Roof.Num();
	TerrApplySection(Chunk.Mesh, 0, Ground, GroundMaterial);
	TerrApplySection(Chunk.RoofMesh, 0, Roof, GroundMaterial);
	Chunk.bGroundDirty = false;
	++Stats.ChunkRebuilds;
	Stats.SlowestChunkMs = FMath::Max(Stats.SlowestChunkMs, (FPlatformTime::Seconds() - Start) * 1000.0);
}

void UTerrainSubsystem::RebuildChunkPlants(int32 ChunkX, int32 ChunkY)
{
	const double Start = FPlatformTime::Seconds();
	FChunk& Chunk = Chunks[ChunkIndex(ChunkX, ChunkY)];
	TArray<TArray<FTransform>> Transforms;
	Transforms.SetNum(PlantVisuals.Num());
	Chunk.PlantSignature = GatherChunkPlants(ChunkX, ChunkY, &Transforms);
	ApplyChunkPlants(Chunk, Transforms);
	Chunk.bPlantsDirty = false;
	++Stats.PlantRebuilds;
	Stats.SlowestChunkMs = FMath::Max(Stats.SlowestChunkMs, (FPlatformTime::Seconds() - Start) * 1000.0);
}

void UTerrainSubsystem::ApplyChunkPlants(FChunk& Chunk, TArray<TArray<FTransform>>& Transforms)
{
	int32 Count = 0;
	int32 CoverCount = 0;
	// A joined tile may have brought kinds the chunk didn't know when it was made.
	while (Chunk.Plants.Num() < PlantVisuals.Num())
	{
		Chunk.Plants.Add(nullptr);
	}
	for (int32 Kind = 0; Kind < PlantVisuals.Num(); ++Kind)
	{
		const TArray<FTransform>& List = Transforms[Kind];
		UInstancedStaticMeshComponent*& Component = Chunk.Plants[Kind];
		if (List.IsEmpty())
		{
			if (Component)
			{
				Stats.PlantComponents -= Component->GetInstanceCount() > 0 ? 1 : 0;
				Component->ClearInstances();
			}
			continue;
		}
		if (!Component)
		{
			const FPlantVisual& Visual = PlantVisuals[Kind];
			Component = NewObject<UInstancedStaticMeshComponent>(TerrainActor);
			Component->SetStaticMesh(Visual.Mesh);
			for (int32 Slot = 0; Slot < Visual.Materials.Num(); ++Slot)
			{
				if (Visual.Materials[Slot])
				{
					Component->SetMaterial(Slot, Visual.Materials[Slot]);
				}
			}
			Component->SetMobility(EComponentMobility::Movable);
			Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Component->SetCanEverAffectNavigation(false);
			Component->SetCastShadow(Visual.bCastShadow);
			Component->bAffectDistanceFieldLighting = false;
			if (Visual.CullDistanceCm > 0.0f)
			{
				Component->SetCullDistances(static_cast<int32>(Visual.CullDistanceCm * 0.85f), static_cast<int32>(Visual.CullDistanceCm));
			}
			// Leaves move in the wind (the plant material's world position offset) only this close; past it they hold
			// still, which costs nothing. 0 leaves the material as it is.
			if (Visual.WindOffCm > 0.0f)
			{
				Component->SetWorldPositionOffsetDisableDistance(static_cast<int32>(Visual.WindOffCm));
			}
			Component->SetupAttachment(TerrainActor->GetRootComponent());
			Component->RegisterComponent();
		}
		else
		{
			Stats.PlantComponents -= Component->GetInstanceCount() > 0 ? 1 : 0;
			Component->ClearInstances();
		}
		Component->AddInstances(List, false, false, false);
		++Stats.PlantComponents;
		(IsCosmeticKind(Kind) ? CoverCount : Count) += List.Num();
	}
	Stats.PlantInstances += Count - Chunk.PlantCount;
	Chunk.PlantCount = Count;
	Stats.CoverInstances += CoverCount - Chunk.CoverCount;
	Chunk.CoverCount = CoverCount;
}

uint64 UTerrainSubsystem::GatherChunkPlants(int32 ChunkX, int32 ChunkY, TArray<TArray<FTransform>>* Out) const
{
	const colony::Sim& Sim = *BuiltSim;
	const colony::Map& Map = Sim.map();
	const colony::Plants& Plants = Sim.plants();
	const int32 X0 = ChunkX * TerrainDraw::ChunkCells;
	const int32 Y0 = ChunkY * TerrainDraw::ChunkCells;
	const int32 X1 = FMath::Min(X0 + TerrainDraw::ChunkCells, Map.width());
	const int32 Y1 = FMath::Min(Y0 + TerrainDraw::ChunkCells, Map.height());
	uint64 Signature = 1469598103934665603ULL;
	for (int32 Y = Y0; Y < Y1; ++Y)
	{
		for (int32 X = X0; X < X1; ++X)
		{
			const colony::CellPos Cell{X, Y, 0};
			const bool bHasPlant = Plants.has(Cell);
			if (Out && Cover.Count > 0)
			{
				GatherCover(Map, Plants, Cell, bHasPlant, *Out);
			}
			if (Out && Rocks.Count > 0)
			{
				GatherRocks(Map, Cell, *Out);
			}
			if (!bHasPlant)
			{
				continue;
			}
			const uint32 DefValue = Plants.defAt(Cell).value;
			int32 Kind = DefValue < static_cast<uint32>(VisualOfDef.Num()) ? VisualOfDef[static_cast<int32>(DefValue)] : -1;
			if (Kind < 0)
			{
				continue;
			}
			Kind = PlantKind(Map, Plants, Kind, DefValue, Cell);
			if (!PlantClearings.IsEmpty())
			{
				float SX = 0.0f;
				float SY = 0.0f;
				colony::Plants::stemPoint(Map.index(Cell), X, Y, SX, SY);
				bool bCleared = false;
				const bool bTree = Plants.isTree(Cell);
				for (const FVector4f& C : PlantClearings)
				{
					bCleared = bCleared || ((bTree || C.W < 0.5f) && FMath::Square(SX - C.X) + FMath::Square(SY - C.Y) < FMath::Square(C.Z));
				}
				if (bCleared)
				{
					continue;
				}
			}
			const int32 Stage = PlantStage(Plants.growthPpm(Cell));
			const int32 Index = Map.index(Cell);
			if (SuppressedPlants.Contains(Index))
			{
				// Drawn by someone else for now (a burning tree's own copy, UFireSubsystem).
				Signature = (Signature ^ (static_cast<uint64>(Index) * 0x9E3779B97F4A7C15ULL)) * 1099511628211ULL;
				continue;
			}
			Signature = (Signature ^ ((static_cast<uint64>(Index) << 20) | (static_cast<uint64>(Kind + 1) << 4) | static_cast<uint64>(Stage))) * 1099511628211ULL;
			if (!Out)
			{
				continue;
			}
			(*Out)[Kind].Add(PlantTransform(Map, Kind, DefValue, Cell, Stage));
		}
	}
	return Signature;
}

int32 UTerrainSubsystem::PlantVariant(int32 Kind, uint32 DefValue, int32 Index) const
{
	if (const int32 Variants = VariantsOfDef[static_cast<int32>(DefValue)]; Variants > 1)
	{
		Kind += static_cast<int32>(TerrHash(static_cast<uint64>(Index) * 31ULL + 0xA24BAED4ULL) % static_cast<uint64>(Variants));
	}
	return Kind;
}

int32 UTerrainSubsystem::PlantStage(uint32 GrowthPpm)
{
	return GrowthPpm >= colony::kPlantFullGrowth
		? TerrGrowthStages
		: static_cast<int32>(static_cast<uint64>(GrowthPpm) * TerrGrowthStages / colony::kPlantFullGrowth);
}

FTransform UTerrainSubsystem::PlantTransform(const colony::Map& Map, int32 Kind, uint32 DefValue, colony::CellPos Cell, int32 Stage) const
{
	// Where in the cell, which way round and how big: a look made from the cell, not from the sim.
	const int32 Index = Map.index(Cell);
	const FPlantVisual& Visual = PlantVisuals[Kind];
	const uint64 H = TerrHash(static_cast<uint64>(Index) + 0x517CC1B7ULL);
	const float R3 = static_cast<float>((H >> 32) & 0xFFFF) / 65535.0f;
	const float R4 = static_cast<float>((H >> 48) & 0xFFFF) / 65535.0f;
	// Where the sim's trunk stands too (colony::Plants::stemPoint: bullets, blows and walkers meet it there).
	float PX = 0.0f;
	float PY = 0.0f;
	colony::Plants::stemPoint(Index, Cell.x, Cell.y, PX, PY);
	const float Grown = TerrSproutScale + (1.0f - TerrSproutScale) * static_cast<float>(Stage) / static_cast<float>(TerrGrowthStages);
	float Size = Visual.Scale * Grown * (1.0f + (R4 - 0.5f) * 2.0f * Visual.Jitter);
	if (Kind >= LibraryFirst && Kind < LibraryFirst + LibraryKinds)
	{
		// A library model has its own natural size (a young palm is a small model): brought towards the def's height, not
		// all the way, so a banana stays taller than a fern though both are "bush" to the sim.
		const float FitCm = FitHeightOfDef[static_cast<int32>(DefValue)] * Grown;
		const bool bTall = Visual.HeightCm > 400.0f;
		const float Fit = FitCm > 0.0f ? FMath::Clamp(FitCm / Visual.HeightCm, bTall ? 0.6f : 0.75f, bTall ? 1.6f : 1.3f) : 1.0f;
		Size = Fit * (1.0f + (R4 - 0.5f) * 2.0f * Visual.Jitter);
	}
	return FTransform(FRotator(0.0, R3 * 360.0f, 0.0), FVector(PX * 100.0f, PY * 100.0f, Map.heightAt(PX, PY) * 100.0f), FVector(Size));
}

bool UTerrainSubsystem::GetPlantLook(colony::CellPos Cell, colony::DefId Def, uint32 GrowthPpm, FTerrainPlantLook& Out) const
{
	if (!BuiltSimIsShown() || !TerrainActor || !Def.valid() || Def.value >= static_cast<uint32>(VisualOfDef.Num()))
	{
		return false;
	}
	const colony::Map& Map = BuiltSim->map();
	if (!Map.onGround(Cell))
	{
		return false;
	}
	int32 Kind = VisualOfDef[static_cast<int32>(Def.value)];
	if (Kind < 0)
	{
		return false;
	}
	// What it was last drawn as; the sim's plant may be gone by now.
	const int32 CellIndex = Map.index(Cell);
	const bool bLibrary = LibraryCellKey.IsValidIndex(CellIndex) && LibraryCellKey[CellIndex] != 0 && (LibraryCellKey[CellIndex] - 1) / 8 == Def.value && LibraryCellKind[CellIndex] >= 0;
	Kind = bLibrary ? LibraryCellKind[CellIndex] : PlantVariant(Kind, Def.value, CellIndex);
	const FPlantVisual& Visual = PlantVisuals[Kind];
	if (!Visual.Mesh)
	{
		return false;
	}
	Out.Mesh = Visual.Mesh;
	Out.Materials = Visual.Materials;
	Out.Transform = PlantTransform(Map, Kind, Def.value, Cell, PlantStage(GrowthPpm)) * TerrainActor->GetActorTransform();
	Out.bCastShadow = Visual.bCastShadow;
	Out.WindOffCm = Visual.WindOffCm;
	return true;
}

namespace
{
	/** Ground cover and rocks lie flush with the slope (docs/design/earthworks.md): turned to the ground's normal at the point, then by `Yaw` round it. */
	FRotator TerrGroundRotation(const colony::Map& Map, float X, float Y, float Yaw)
	{
		constexpr float D = 0.25f;
		const float SlopeX = (Map.heightAt(X + D, Y) - Map.heightAt(X - D, Y)) / (2.0f * D);
		const float SlopeY = (Map.heightAt(X, Y + D) - Map.heightAt(X, Y - D)) / (2.0f * D);
		const FVector Up = FVector(-SlopeX, -SlopeY, 1.0).GetSafeNormal();
		const FVector Forward = FRotator(0.0, Yaw, 0.0).RotateVector(FVector::XAxisVector);
		return FRotationMatrix::MakeFromZX(Up, Forward).Rotator();
	}
}

void UTerrainSubsystem::LoadRockScatter(const FString& LookPath)
{
	Rocks = FRockScatter();
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (LookPath.IsEmpty() || !FFileHelper::LoadFileToString(Text, *LookPath) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		return;
	}
	const TSharedPtr<FJsonObject>* Json = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* Meshes = nullptr;
	if (!Root->TryGetObjectField(TEXT("rockScatter"), Json) || !(*Json)->TryGetArrayField(TEXT("meshes"), Meshes))
	{
		return;
	}
	double Size = 1.2, Cull = 250.0, Jitter = 0.45;
	(*Json)->TryGetNumberField(TEXT("size"), Size);
	(*Json)->TryGetNumberField(TEXT("cullDistance"), Cull);
	(*Json)->TryGetNumberField(TEXT("jitter"), Jitter);
	(*Json)->TryGetNumberField(TEXT("chance"), Rocks.Chance);
	const int32 First = PlantVisuals.Num();
	for (const TSharedPtr<FJsonValue>& Value : *Meshes)
	{
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Value->AsString());
		if (!Mesh)
		{
			UE_LOG(LogSimTerrain, Warning, TEXT("rockScatter: mesh %s not found (python tools/tree_art.py, TreeArt commandlet)"), *Value->AsString());
			continue;
		}
		FPlantVisual Visual;
		Visual.Mesh = Mesh;
		Visual.CullDistanceCm = static_cast<float>(Cull * 100.0);
		Visual.Jitter = static_cast<float>(Jitter);
		// `size` is the metres across the rock's widest side, whatever size the model came at.
		const FVector Extent = Mesh->GetBounds().BoxExtent;
		const float Across = 2.0f * FMath::Max(Extent.X, Extent.Y);
		Visual.Scale = Across > 1.0f ? static_cast<float>(Size * 100.0) / Across : 1.0f;
		Visual.bCastShadow = true;
		// The glTF import's own materials can't draw on instanced Nanite meshes (default material, grey boxes): the
		// FoliageMaterials commandlet's solid copies (MI_<name>_R3D on M_FoliageTex) replace them.
		Visual.Materials = FoliageFor(Mesh);
		PlantMeshes.Add(Mesh);
		PlantVisuals.Add(Visual);
	}
	if (PlantVisuals.Num() > First)
	{
		Rocks.First = First;
		Rocks.Count = PlantVisuals.Num() - First;
	}
}

void UTerrainSubsystem::GatherRocks(const colony::Map& Map, colony::CellPos Cell, TArray<TArray<FTransform>>& Out) const
{
	// Boulders and mossy stones on open ground beside rock, so a mountain's foot is not a clean cut between ground and
	// block. Never on built or levelled cells. Where, which and how big come from the cell's hash.
	const colony::Terrain Here = Map.terrain(Cell);
	if ((Here != colony::Terrain::Soil && Here != colony::Terrain::Sand && Here != colony::Terrain::RoughStone) || Map.levelled(Cell) || Map.buildingAt(Cell) != colony::kNoEntity ||
		(BuiltSim && BuiltSim->floors().at(Cell).valid()))
	{
		return;
	}
	int32 RockNear = 0;
	for (int32 DY = -1; DY <= 1; ++DY)
	{
		for (int32 DX = -1; DX <= 1; ++DX)
		{
			const colony::CellPos N{Cell.x + DX, Cell.y + DY, 0};
			RockNear += (DX != 0 || DY != 0) && Map.inBounds(N) && Map.terrain(N) == colony::Terrain::Rock ? 1 : 0;
		}
	}
	if (RockNear == 0)
	{
		return;
	}
	const int32 Index = Map.index(Cell);
	const uint64 H = TerrHash(static_cast<uint64>(Index) * 13ULL + 0x2F7A1B33ULL);
	const float Roll = static_cast<float>(H & 0xFFFF) / 65535.0f;
	if (Roll >= Rocks.Chance * FMath::Min(1.0f, 0.4f + 0.2f * static_cast<float>(RockNear)))
	{
		return;
	}
	const float R1 = static_cast<float>((H >> 16) & 0xFFFF) / 65535.0f;
	const float R2 = static_cast<float>((H >> 32) & 0xFFFF) / 65535.0f;
	const float R3 = static_cast<float>((H >> 48) & 0xFFFF) / 65535.0f;
	const int32 Kind = Rocks.First + static_cast<int32>((H >> 8) % static_cast<uint64>(Rocks.Count));
	const FPlantVisual& Visual = PlantVisuals[Kind];
	const float PX = static_cast<float>(Cell.x) + 0.2f + R1 * 0.6f;
	const float PY = static_cast<float>(Cell.y) + 0.2f + R2 * 0.6f;
	const float Size = Visual.Scale * (1.0f + (R3 - 0.5f) * 2.0f * Visual.Jitter);
	// Sunk a little so it sits in the ground rather than on it.
	Out[Kind].Add(FTransform(TerrGroundRotation(Map, PX, PY, R3 * 7919.0f), FVector(PX * 100.0f, PY * 100.0f, Map.heightAt(PX, PY) * 100.0f - 12.0f * Size), FVector(Size)));
}

void UTerrainSubsystem::GatherCover(const colony::Map& Map, const colony::Plants& Plants, colony::CellPos Cell, bool bHasPlant, TArray<TArray<FTransform>>& Out) const
{
	// Cosmetic ground cover (L2): low leafy tufts on open, fertile soil, thicker on rich ground. Never on built or levelled
	// cells, under walls or inside roofed rooms. Where and how much comes from a hash of the cell; none of it is sim state.
	// Ground only planned flat keeps its cover until the earthworks are done (docs/design/earthworks.md).
	if (Map.terrain(Cell) != colony::Terrain::Soil || (Map.levelled(Cell) && !Map.earthPending(Cell)) || Map.buildingAt(Cell) != colony::kNoEntity ||
		(BuiltSim && BuiltSim->floors().at(Cell).valid()))  // no tufts on a road or a floor
	{
		return;
	}
	// A sown cell of a growing zone is bare tilled soil round its sprout (sneed 2026-12-07: sowing clears the grass).
	if (bHasPlant && BuiltSim)
	{
		const colony::DefId Crop = BuiltSim->farming().cropAt(Cell);
		if (Crop.valid() && Plants.defAt(Cell) == Crop)
		{
			return;
		}
	}
	// Nothing green in a pool of tar (docs/design/oil.md) nor on its crusted rim.
	if (BuiltSim)
	{
		for (const colony::TarPatch& Patch : BuiltSim->oil().patches())
		{
			if (FMath::Square(Cell.x + 0.5f - Patch.x) + FMath::Square(Cell.y + 0.5f - Patch.y) < FMath::Square(Patch.radius * 1.35f + 0.4f))
			{
				return;
			}
		}
	}
	const int32 Index = Map.index(Cell);
	if (ThinRoof.IsValidIndex(Index) && ThinRoof[Index])
	{
		return;
	}
	const float Fertility = Plants.fertility(Cell);
	if (Fertility < Cover.MinFertility)
	{
		return;
	}
	const float Rich = FMath::Clamp((Fertility - Cover.MinFertility) / FMath::Max(1.4f - Cover.MinFertility, 0.01f), 0.0f, 1.0f);
	float Chance = FMath::Lerp(Cover.ChancePoor, Cover.ChanceRich, Rich) * (bHasPlant ? Cover.UnderPlants : 1.0f);
	if (BuiltSim)
	{
		// The terrain rules' cover (docs/design/terrain-rules.md): thin on bare rock and scree, thick in ferny, mossy and
		// grassy places. Zeros (no cover on this map) leave it as it was.
		const colony::CellCover C = BuiltSim->terrainDress().cover(Cell);
		const float Bare = FMath::Max(static_cast<float>(C.bareRock), static_cast<float>(C.scree)) / 255.0f;
		const float Lush = FMath::Max(FMath::Max(static_cast<float>(C.fern), static_cast<float>(C.grass)), static_cast<float>(C.moss)) / 255.0f;
		Chance = FMath::Clamp(Chance * FMath::Lerp(1.0f, 0.1f, Bare) * (1.0f + 0.8f * Lush), 0.0f, 1.0f);
	}
	const bool bLibrary = Cover.KindOfModel.Num() > 0 && BuiltSim;
	const colony::PlantSite Site = bLibrary ? PlantLibSites.at(static_cast<float>(Cell.x) + 0.5f, static_cast<float>(Cell.y) + 0.5f, Fertility) : colony::PlantSite();
	const auto Put = [this, &Map, &Out](int32 Kind, float PX, float PY, float Yaw, float Size)
	{
		Out[Kind].Add(FTransform(TerrGroundRotation(Map, PX, PY, Yaw), FVector(PX * 100.0f, PY * 100.0f, Map.heightAt(PX, PY) * 100.0f - 2.0f), FVector(Size)));
	};
	if (bLibrary && !bHasPlant && Site.shade > 0.04f && Site.shade < 0.96f)
	{
		// Light comes in from the side where a forest ends: young shrubs, ferns and saplings close the edge there. Looks only.
		const uint64 H = TerrHash(static_cast<uint64>(Index) * 8ULL + 7ULL + 0x3D91A7B5ULL);
		const float Edge = 4.0f * Site.shade * (1.0f - Site.shade);
		if (static_cast<float>(H & 0xFFFF) / 65535.0f < Cover.EdgeChance * Edge)
		{
			const float PX = static_cast<float>(Cell.x) + 0.1f + 0.8f * static_cast<float>((H >> 16) & 0xFFFF) / 65535.0f;
			const float PY = static_cast<float>(Cell.y) + 0.1f + 0.8f * static_cast<float>((H >> 32) & 0xFFFF) / 65535.0f;
			if (const int32 Kind = LibraryCover(2, Site, PX, PY, H >> 24); Kind >= 0)
			{
				const float Turn = static_cast<float>((H >> 48) & 0xFFFF) / 65535.0f;
				Put(Kind, PX, PY, Turn * 7919.0f, 0.8f + 0.45f * Turn);
			}
		}
	}
	for (int32 Try = 0; Try < Cover.PerCell; ++Try)
	{
		const uint64 H = TerrHash(static_cast<uint64>(Index) * 8ULL + static_cast<uint64>(Try) + 0x6C8E9CF5ULL);
		const float Roll = static_cast<float>(H & 0xFFFF) / 65535.0f;
		if (Roll >= Chance)
		{
			continue;
		}
		const float R1 = static_cast<float>((H >> 16) & 0xFFFF) / 65535.0f;
		const float R2 = static_cast<float>((H >> 32) & 0xFFFF) / 65535.0f;
		const float R3 = static_cast<float>((H >> 48) & 0xFFFF) / 65535.0f;
		const float PX = static_cast<float>(Cell.x) + 0.05f + R1 * 0.9f;
		const float PY = static_cast<float>(Cell.y) + 0.05f + R2 * 0.9f;
		if (bLibrary && (Cover.Listed == 0 || static_cast<float>((H >> 20) & 0xFFFF) / 65535.0f < Cover.LibraryShare))
		{
			const int32 Own = LibraryCover(Site.shade > 0.3f + 0.15f * R3 ? 1 : 0, Site, PX, PY, H >> 24);
			if (Own >= 0)
			{
				Put(Own, PX, PY, R3 * 7919.0f, (0.75f + 0.25f * Rich) * (0.8f + 0.4f * R3));
				continue;
			}
		}
		if (Cover.Listed == 0)
		{
			continue;
		}
		const int32 Kind = Cover.First + static_cast<int32>((H >> 8) % static_cast<uint64>(Cover.Listed));
		const FPlantVisual& Visual = PlantVisuals[Kind];
		const float Size = Visual.Scale * (0.75f + 0.25f * Rich) * (1.0f + (R3 - 0.5f) * 2.0f * Visual.Jitter);
		Put(Kind, PX, PY, R3 * 7919.0f, Size);
	}
}

void UTerrainSubsystem::GetEdgeKinds(TArray<FTerrainEdgeKind>& Out) const
{
	Out.Reset();
	if (!BuiltSimIsShown() || PlantVisuals.IsEmpty())
	{
		return;
	}
	const colony::Map& Map = BuiltSim->map();
	const colony::Plants& Plants = BuiltSim->plants();
	const int32 W = Map.width();
	const int32 H = Map.height();
	const int32 Depth = FMath::Min(24, FMath::Min(W, H) / 4);
	TArray<int32> Counts;
	Counts.Init(0, PlantVisuals.Num());
	TArray<uint8> IsTreeKind;
	IsTreeKind.Init(0, PlantVisuals.Num());
	TArray<TArray<FTransform>> Scratch;
	Scratch.SetNum(PlantVisuals.Num());
	int32 Trees = 0;
	int64 Cells = 0;
	for (int32 Y = 0; Y < H; ++Y)
	{
		const bool bEdgeRow = Y < Depth || Y >= H - Depth;
		for (int32 X = 0; X < W; ++X)
		{
			if (!bEdgeRow && X >= Depth && X < W - Depth)
			{
				X = W - Depth - 1;
				continue;
			}
			++Cells;
			const colony::CellPos Cell{X, Y, 0};
			const bool bHasPlant = Plants.has(Cell);
			if (Cover.Count > 0)
			{
				GatherCover(Map, Plants, Cell, bHasPlant, Scratch);
			}
			if (Rocks.Count > 0)
			{
				GatherRocks(Map, Cell, Scratch);
			}
			if (!bHasPlant)
			{
				continue;
			}
			const uint32 DefValue = Plants.defAt(Cell).value;
			int32 Kind = DefValue < static_cast<uint32>(VisualOfDef.Num()) ? VisualOfDef[static_cast<int32>(DefValue)] : -1;
			if (Kind < 0)
			{
				continue;
			}
			Kind = PlantKind(Map, Plants, Kind, DefValue, Cell);
			++Counts[Kind];
			if (Plants.isTree(Cell))
			{
				IsTreeKind[Kind] = 1;
				++Trees;
			}
		}
	}
	const float Area = static_cast<float>(FMath::Max<int64>(Cells, 1));
	for (int32 Kind = 0; Kind < PlantVisuals.Num(); ++Kind)
	{
		const FPlantVisual& Visual = PlantVisuals[Kind];
		FTerrainEdgeKind& K = Out.AddDefaulted_GetRef();
		K.Mesh = Visual.Mesh;
		K.Materials = Visual.Materials;
		K.Scale = Visual.Scale;
		K.Jitter = Visual.Jitter;
		K.bCastShadow = Visual.bCastShadow;
		K.CullDistanceCm = Visual.CullDistanceCm;
		K.WindOffCm = Visual.WindOffCm;
		K.bTree = IsTreeKind[Kind] != 0;
		K.bRock = Rocks.Count > 0 && Kind >= Rocks.First && Kind < Rocks.First + Rocks.Count;
		const int32 N = Counts[Kind] + Scratch[Kind].Num();
		K.Amount = K.bTree ? static_cast<float>(Counts[Kind]) / static_cast<float>(FMath::Max(Trees, 1)) : static_cast<float>(N) / Area;
	}
}

void UTerrainSubsystem::ScanPlants()
{
	const int32 Total = Chunks.Num();
	if (Total == 0)
	{
		return;
	}
	const int32 Budget = FMath::Min(FMath::Max(GTerrainPlantScan.GetValueOnGameThread(), 1), Total);
	for (int32 Step = 0; Step < Budget; ++Step)
	{
		const int32 Index = ScanCursor;
		ScanCursor = (ScanCursor + 1) % Total;
		FChunk& Chunk = Chunks[Index];
		if (Chunk.Mesh && !Chunk.bPlantsDirty && GatherChunkPlants(Index % ChunksX, Index / ChunksX, nullptr) != Chunk.PlantSignature)
		{
			Chunk.bPlantsDirty = true;
		}
	}
}

void UTerrainSubsystem::FlushDirty()
{
	if (!bBuilt)
	{
		return;
	}
	for (int32 CY = 0; CY < ChunksY; ++CY)
	{
		for (int32 CX = 0; CX < ChunksX; ++CX)
		{
			FChunk& Chunk = Chunks[ChunkIndex(CX, CY)];
			if (!Chunk.Mesh)
			{
				continue;  // comes with WorkOn
			}
			if (Chunk.bGroundDirty)
			{
				RebuildChunkGround(CX, CY);
				// The ground cover follows the ground (mined, levelled for a building, roofed over).
				if (Cover.Count > 0 || Rocks.Count > 0)
				{
					Chunk.bPlantsDirty = true;
				}
			}
			if (Chunk.bPlantsDirty)
			{
				RebuildChunkPlants(CX, CY);
			}
		}
	}
}

void UTerrainSubsystem::MakeActor()
{
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	TerrainActor = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), BuiltOrigin, FRotator::ZeroRotator, Params);
	USceneComponent* Root = NewObject<USceneComponent>(TerrainActor, TEXT("TerrainRoot"));
	TerrainActor->SetRootComponent(Root);
	Root->RegisterComponent();
	Root->SetWorldLocation(BuiltOrigin);
#if WITH_EDITOR
	TerrainActor->SetActorLabel(TEXT("Terrain"));
#endif
}

void UTerrainSubsystem::Exchange(FPicture& Other)
{
	AActor* const Mine = TerrainActor;
	TerrainActor = Other.TerrainActor;
	Other.TerrainActor = Mine;
	Swap(Chunks, Other.Chunks);
	Swap(ThinRoof, Other.ThinRoof);
	Swap(ThinRoofCells, Other.ThinRoofCells);
	Swap(LastRoofChanges, Other.LastRoofChanges);
	Swap(LastRoofGlassChanges, Other.LastRoofGlassChanges);
	Swap(SuppressedPlants, Other.SuppressedPlants);
	Swap(PlantClearings, Other.PlantClearings);
	Swap(LibraryCellKind, Other.LibraryCellKind);
	Swap(LibraryCellKey, Other.LibraryCellKey);
	std::swap(PlantLibSites, Other.PlantLibSites);
	Swap(PlantLibSeed, Other.PlantLibSeed);
	Swap(LevelledSeen, Other.LevelledSeen);
	Swap(BuiltSim, Other.BuiltSim);
	Swap(BuiltOrigin, Other.BuiltOrigin);
	Swap(BuiltTile, Other.BuiltTile);
	Swap(ChunksX, Other.ChunksX);
	Swap(ChunksY, Other.ChunksY);
	Swap(ScanCursor, Other.ScanCursor);
	Swap(bBuilt, Other.bBuilt);
	Swap(WorkOrder, Other.WorkOrder);
	Swap(NextWork, Other.NextWork);
	Swap(RecheckLeft, Other.RecheckLeft);
	Swap(Stats, Other.Stats);
}

void UTerrainSubsystem::OfferAhead(USimSubsystem& Sim)
{
	if (!Sim.IsJoined())
	{
		if (Ahead)
		{
			Ahead.Reset();
			Sim.SetMadeAhead(nullptr);
		}
		return;
	}
	// A new one each time: a thread still busy for the last one keeps that to itself.
	Ahead = MakeShared<FTerrainAhead, ESPMode::ThreadSafe>();
	Ahead->Library = PlantLib;
	Ahead->DrawOfDef = DrawOfDef;
	Ahead->FitHeightOfDef = FitHeightOfDef;
	Ahead->bTextured = bTextured;
	Ahead->bLibrary = LibraryKinds > 0;
	const TSharedPtr<FTerrainAhead, ESPMode::ThreadSafe> Mine = Ahead;
	Sim.SetMadeAhead([Mine](int Tile, const colony::Sim& Map) { TerrGetReady(*Mine, Tile, Map); });
}

void UTerrainSubsystem::BeginPicture(const colony::Sim& Core, int32 Tile)
{
	const USimSubsystem* const Sim = Bridge.Get();
	const colony::Map& Map = Core.map();
	TerrainActor = nullptr;
	BuiltSim = &Core;
	BuiltTile = Tile;
	BuiltOrigin = Sim->GetHomeOrigin() + Sim->GetTileOffset(Tile);
	LevelledSeen = static_cast<int64>(Map.levelledCorners().size());
	ChunksX = TerrChunksFor(Map.width());
	ChunksY = TerrChunksFor(Map.height());
	ThinRoof.Init(0, Map.width() * Map.height());
	ThinRoofCells.Reset();
	LastRoofChanges = ~0ULL;
	TSharedPtr<FTerrReady, ESPMode::ThreadSafe> Ready;
	if (Ahead)
	{
		FScopeLock Guard(&Ahead->Lock);
		if (const TSharedPtr<FTerrReady, ESPMode::ThreadSafe>* const Found = Ahead->Ready.Find(Tile); Found && (*Found)->Of == &Core)
		{
			Ready = *Found;
		}
	}
	const colony::WorldSite* const Site = Core.site();
	if (Ready && ((Site && Core.world() && Core.world()->tile(Site->tile).settlement != colony::kNoSettlement) || Ready->Levelled != Map.levelledCorners().size()))
	{
		// Built on since: a town or a place to explore goes up when its map is let in.
		Ready->Ground.Reset();
		Ready->Roof.Reset();
	}
	if (LibraryKinds > 0)
	{
		LibraryCellKey.Init(0, Map.width() * Map.height());
		LibraryCellKind.Init(-1, Map.width() * Map.height());
		const FTerrClimate Climate = TerrClimateOf(Core);
		PlantLibSeed = Climate.Seed;
		if (Ready && Ready->bSites)
		{
			PlantLibSites = Ready->Sites;
			int32 Missing = 0;
			for (int32 S = 0; S < Ready->Species.Num(); ++S)
			{
				if (Ready->Species[S] >= 0)
				{
					LoadSpecies(Core.defs(), S, Ready->Species[S], Missing);
				}
			}
		}
		else
		{
			PlantLibSites = colony::PlantSites::from(Map, Core.plants(), Climate.TempC, Climate.RainMm, Climate.bCoast);
		}
	}
	MakeActor();
	TerrainActor->SetActorHiddenInGame(true);
	Chunks.Reset();
	Chunks.SetNum(ChunksX * ChunksY);
	bBuilt = true;
	Stats = FTerrainStats();
	Stats.ChunksX = ChunksX;
	Stats.ChunksY = ChunksY;
	Stats.PlantKinds = PlantVisuals.Num();
	// Nearest to the camera first, in rings of chunks.
	const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
	const FVector Eye = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : BuiltOrigin;
	const double ChunkCm = TerrainDraw::ChunkCells * 100.0;
	const FVector2D At((Eye.X - BuiltOrigin.X) / ChunkCm - 0.5, (Eye.Y - BuiltOrigin.Y) / ChunkCm - 0.5);
	WorkOrder.Reset();
	for (int32 K = 0; K < Chunks.Num(); ++K)
	{
		WorkOrder.Add(K);
	}
	const int32 Wide = ChunksX;
	WorkOrder.Sort([Wide, At](int32 A, int32 B)
	{
		const double DA = FVector2D::DistSquared(FVector2D(A % Wide, A / Wide), At);
		const double DB = FVector2D::DistSquared(FVector2D(B % Wide, B / Wide), At);
		return DA != DB ? DA < DB : A < B;
	});
	NextWork = 0;
	RecheckLeft = 0;
	ScanCursor = 0;
}

void UTerrainSubsystem::WorkOn(double BudgetMs)
{
	const double Start = FPlatformTime::Seconds();
	const auto Spent = [Start]() { return (FPlatformTime::Seconds() - Start) * 1000.0; };
	TSharedPtr<FTerrReady, ESPMode::ThreadSafe> Ready;
	if (Ahead && NextWork < WorkOrder.Num())
	{
		FScopeLock Guard(&Ahead->Lock);
		if (const TSharedPtr<FTerrReady, ESPMode::ThreadSafe>* const Found = Ahead->Ready.Find(BuiltTile); Found && (*Found)->Of == BuiltSim)
		{
			Ready = *Found;
		}
	}
	bool bWorked = false;
	while (NextWork < WorkOrder.Num() && (!bWorked || Spent() < BudgetMs))
	{
		bWorked = true;
		const int32 Index = WorkOrder[NextWork++];
		const int32 CX = Index % ChunksX;
		const int32 CY = Index / ChunksX;
		CreateChunk(CX, CY);
		if (Ready && Ready->Ground.IsValidIndex(Index) && Ready->Ground[Index].Num() > 0)
		{
			FChunk& Chunk = Chunks[Index];
			FTerrMesh& Ground = Ready->Ground[Index];
			FTerrMesh& Roof = Ready->Roof[Index];
			Chunk.GroundVertices = Ground.Num();
			Chunk.RoofVertices = Roof.Num();
			Stats.GroundVertices += Chunk.GroundVertices;
			Stats.RoofVertices += Chunk.RoofVertices;
			TerrApplySection(Chunk.Mesh, 0, Ground, GroundMaterial);
			TerrApplySection(Chunk.RoofMesh, 0, Roof, GroundMaterial);
			Ground = FTerrMesh();
			Roof = FTerrMesh();
		}
		else
		{
			RebuildChunkGround(CX, CY);
		}
		RebuildChunkPlants(CX, CY);
	}
	if (bWorked && NextWork >= WorkOrder.Num())
	{
		TerrainActor->SetActorHiddenInGame(false);
		if (Ahead)
		{
			FScopeLock Guard(&Ahead->Lock);
			Ahead->Ready.Remove(BuiltTile);
		}
		UE_LOG(LogSimTerrain, Display, TEXT("Terrain: the ground of tile %d is drawn (%d chunks, %lld plants)"), BuiltTile, Chunks.Num(), Stats.PlantInstances);
	}
	if (bWorked)
	{
		SlowestAheadMs = FMath::Max(SlowestAheadMs, Spent());
	}
}

void UTerrainSubsystem::TickPictures(USimSubsystem& Sim)
{
	const colony::Sim* const Colony = Sim.GetColonySim();
	const auto MapOf = [Colony](int32 Tile) { return Tile < 0 ? Colony : Colony->otherMap(Tile); };
	const bool bJoined = Sim.IsJoined() && Sim.IsJoinedTile(Sim.GetViewedTile());
	// Let go: a tile nobody is near any more, or made again since. Its sim may be gone, so nothing of it is read.
	for (int32 I = Pictures.Num() - 1; I >= 0; --I)
	{
		const FPicture& Picture = Pictures[I];
		if (!bJoined || !Sim.IsJoinedTile(Picture.BuiltTile) || MapOf(Picture.BuiltTile) != Picture.BuiltSim)
		{
			if (IsValid(Picture.TerrainActor))
			{
				Picture.TerrainActor->Destroy();
			}
			Pictures.RemoveAtSwap(I);
		}
	}
	if (!bJoined || !bBuilt)
	{
		return;
	}
	// A new one for a tile that came alive; one a frame.
	const auto Has = [this](int32 Tile) { return Tile == BuiltTile || Pictures.ContainsByPredicate([Tile](const FPicture& P) { return P.BuiltTile == Tile; }); };
	int32 Fresh = MIN_int32;
	if (!Has(-1))
	{
		Fresh = -1;
	}
	for (const colony::OtherMap& Other : Colony->otherMaps())
	{
		if (Fresh == MIN_int32 && Other.sim && Sim.IsJoinedTile(Other.tile) && !Has(Other.tile))
		{
			Fresh = Other.tile;
		}
	}
	if (Fresh != MIN_int32)
	{
		const double Start = FPlatformTime::Seconds();
		FPicture& Picture = Pictures.AddDefaulted_GetRef();
		Exchange(Picture);
		BeginPicture(*MapOf(Fresh), Fresh);
		Exchange(Picture);
		SlowestAheadMs = FMath::Max(SlowestAheadMs, (FPlatformTime::Seconds() - Start) * 1000.0);
		return;
	}
	// The current one's own holes first, then the others, one of them a frame.
	const double Budget = FMath::Max(GTerrainAheadMs.GetValueOnGameThread(), 0.1f);
	if (NextWork < WorkOrder.Num())
	{
		WorkOn(Budget * 3.0);
		return;
	}
	for (FPicture& Picture : Pictures)
	{
		if (Picture.NextWork < Picture.WorkOrder.Num())
		{
			Exchange(Picture);
			WorkOn(Budget);
			Exchange(Picture);
			return;
		}
	}
	// What was mined, felled or built on over there meanwhile: one chunk a frame.
	for (FPicture& Picture : Pictures)
	{
		const int32 Dirty = Picture.Chunks.IndexOfByPredicate([](const FChunk& C) { return C.bGroundDirty || C.bPlantsDirty; });
		if (Dirty != INDEX_NONE)
		{
			Exchange(Picture);
			if (Chunks[Dirty].bGroundDirty)
			{
				RebuildChunkGround(Dirty % ChunksX, Dirty / ChunksX);
			}
			RebuildChunkPlants(Dirty % ChunksX, Dirty / ChunksX);
			Exchange(Picture);
			return;
		}
	}
}

bool UTerrainSubsystem::TakeOver(USimSubsystem& Sim)
{
	const int32 Tile = Sim.GetViewedTile();
	if (!bBuilt || BuiltLand != Sim.GetLandGeneration() || !Sim.IsJoinedTile(Tile) || Tile == BuiltTile)
	{
		return false;
	}
	const double Start = FPlatformTime::Seconds();
	int32 At = Pictures.IndexOfByPredicate([Tile, &Sim](const FPicture& P) { return P.BuiltTile == Tile && P.BuiltSim == Sim.GetSim(); });
	const bool bNew = At == INDEX_NONE;
	if (bNew)
	{
		At = Pictures.AddDefaulted();
	}
	Exchange(Pictures[At]);  // the one left goes where this one was
	if (bNew)
	{
		BeginPicture(*Sim.GetSim(), Tile);
	}
	else
	{
		RecheckLeft = Chunks.Num();
	}
	TerrainActor->SetActorHiddenInGame(false);
	BuiltGeneration = Sim.GetSimGeneration();
	UpdateRoofVisibility(true);
	++TakeOvers;
	SlowestTakeOverMs = FMath::Max(SlowestTakeOverMs, (FPlatformTime::Seconds() - Start) * 1000.0);
	return true;
}

const colony::PlantSites* UTerrainSubsystem::FindPlantSites(const colony::Sim* Of, uint64& OutSeed) const
{
	if (Of && bBuilt && BuiltSim == Of)
	{
		OutSeed = PlantLibSeed;
		return &PlantLibSites;
	}
	for (const FPicture& Picture : Pictures)
	{
		if (Of && Picture.bBuilt && Picture.BuiltSim == Of)
		{
			OutSeed = Picture.PlantLibSeed;
			return &Picture.PlantLibSites;
		}
	}
	return nullptr;
}

void UTerrainSubsystem::GetJoinedPictures(TArray<FTerrainPictureRect>& Out) const
{
	Out.Reset();
	const auto Add = [&Out](int32 Tile, const FVector& Offset, int32 CellsWide)
	{
		FTerrainPictureRect& Rect = Out.AddDefaulted_GetRef();
		Rect.Tile = Tile;
		Rect.X = Offset.X / 100.0;
		Rect.Y = Offset.Y / 100.0;
		Rect.Size = CellsWide;
	};
	const USimSubsystem* const Sim = Bridge.Get();
	if (!Sim || !Sim->IsJoined())
	{
		return;
	}
	if (bBuilt && BuiltTile >= 0 && !IsFillingIn() && BuiltSim == Sim->GetSim())
	{
		Add(BuiltTile, Sim->GetTileOffset(BuiltTile), BuiltSim->map().width());
	}
	for (const FPicture& Picture : Pictures)
	{
		if (Picture.BuiltTile >= 0 && Picture.bBuilt && Picture.NextWork >= Picture.WorkOrder.Num() && Sim->GetColonySim()->otherMap(Picture.BuiltTile) == Picture.BuiltSim)
		{
			Add(Picture.BuiltTile, Sim->GetTileOffset(Picture.BuiltTile), Picture.BuiltSim->map().width());
		}
	}
	Out.Sort([](const FTerrainPictureRect& A, const FTerrainPictureRect& B) { return A.Tile < B.Tile; });
}

void UTerrainSubsystem::UpdateGroundDetail()
{
	const APlayerController* Player = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const APlayerCameraManager* Camera = Player ? Player->PlayerCameraManager.Get() : nullptr;
	if (!Camera || !BuiltSimIsShown())
	{
		return;
	}
	const colony::Map& Map = BuiltSim->map();
	const FVector Eye = (Camera->GetCameraLocation() - BuiltOrigin) * 0.01;
	// A scope brings the ground nearer.
	const double Zoom = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Camera->GetFOVAngle(), 5.0f, 120.0f) * 0.5f));
	static const float Reach[3] = {0.0f, 0.5f, 1.0f};
	const double Share = Reach[FMath::Clamp(GTerrainSmoothGround.GetValueOnGameThread(), 0, 2)];
	const double Up = Eye.Z - Map.landHeight(static_cast<float>(Eye.X), static_cast<float>(Eye.Y));
	// One chunk a frame, the one most in need: the nearest that is too coarse, else one that is finer than it has to be.
	int32 Best = INDEX_NONE;
	int32 BestSplit = 1;
	double BestScore = 0.0;
	for (int32 CY = 0; CY < ChunksY; ++CY)
	{
		for (int32 CX = 0; CX < ChunksX; ++CX)
		{
			FChunk& Chunk = Chunks[ChunkIndex(CX, CY)];
			const double X0 = CX * TerrainDraw::ChunkCells;
			const double Y0 = CY * TerrainDraw::ChunkCells;
			const double DX = FMath::Max3(X0 - Eye.X, 0.0, Eye.X - X0 - TerrainDraw::ChunkCells);
			const double DY = FMath::Max3(Y0 - Eye.Y, 0.0, Eye.Y - Y0 - TerrainDraw::ChunkCells);
			const double Away = FMath::Sqrt(DX * DX + DY * DY + Up * Up) * FMath::Min(Zoom, 1.0);
			if (Away > TerrMiddleM * 1.25 * Share && Chunk.Split == 1)
			{
				continue;
			}
			// A level is kept a little past where it starts, so that standing on the line doesn't switch it to and fro.
			const double Fine = TerrFineM * Share * (Chunk.Split >= 4 ? 1.25 : 1.0);
			const double Middle = TerrMiddleM * Share * (Chunk.Split >= 2 ? 1.25 : 1.0);
			int32 Wanted = Away < Fine ? 4 : Away < Middle ? 2 : 1;
			if (Wanted > 1)
			{
				if (Chunk.NeedSplit == 0)
				{
					Chunk.NeedSplit = TerrNeededSplit(Map, CX, CY);
				}
				Wanted = FMath::Min(Wanted, Chunk.NeedSplit);
			}
			if (Wanted == Chunk.Split)
			{
				continue;
			}
			const double Score = Wanted > Chunk.Split ? 2.0 + 1.0 / (1.0 + Away) : 1.0;
			if (Score > BestScore)
			{
				BestScore = Score;
				Best = ChunkIndex(CX, CY);
				BestSplit = Wanted;
			}
		}
	}
	if (Best != INDEX_NONE)
	{
		Chunks[Best].Split = BestSplit;
		RebuildChunkGround(Best % ChunksX, Best / ChunksX);
	}
}

int32 UTerrainSubsystem::GetChunkSplit(int32 ChunkX, int32 ChunkY) const
{
	return HasChunk(ChunkX, ChunkY) ? Chunks[ChunkIndex(ChunkX, ChunkY)].Split : 1;
}

void UTerrainSubsystem::RebuildAll()
{
	USimSubsystem* Sim = Bridge.Get();
	Teardown();
	GTerrWaterBed = USimWaterSubsystem::WantsSurface();
	BuiltCoverAmount = TerrCoverAmount();
	if (!Sim || !Sim->GetSim() || !GetWorld())
	{
		return;
	}
	const double Start = FPlatformTime::Seconds();
	const colony::Sim& Core = *Sim->GetSim();
	const colony::Map& Map = Core.map();
	BuiltSim = &Core;
	BuiltGeneration = Sim->GetSimGeneration();
	LevelledSeen = static_cast<int64>(Map.reshapedCorners().size());
	BuiltOrigin = Sim->GetWorldOrigin();
	ChunksX = TerrChunksFor(Map.width());
	ChunksY = TerrChunksFor(Map.height());

	BuiltTile = Sim->GetViewedTile();
	BuiltLand = Sim->GetLandGeneration();
	MakeActor();

	// The terrain material if it was made and wanted, else the flat vertex colours.
	GroundMaterial = GTerrainTextured.GetValueOnGameThread() != 0 ? LoadObject<UMaterialInterface>(nullptr, TerrTexturedMaterialPath) : nullptr;
	bTextured = GroundMaterial != nullptr;
	GroundDynamic = nullptr;
	if (!GroundMaterial)
	{
		GroundMaterial = LoadObject<UMaterialInterface>(nullptr, TerrMaterialPath);
	}
	else
	{
		// One instance for the whole ground, so the sky can make it wet (SetGroundWetness).
		GroundDynamic = UMaterialInstanceDynamic::Create(GroundMaterial, this);
		GroundDynamic->SetScalarParameterValue(TEXT("Wetness"), GroundWetness);
		GroundMaterial = GroundDynamic;
		ApplyGroundSurface();
	}
	LoadPlantVisuals(Core);
	OfferAhead(*Sim);
	bool bUnused = false;
	LastRoofChanges = 0;
	bBuilt = false;
	ReadThinRoof(bUnused);
	bRoofsShown = WantRoofs();

	Chunks.Reset();
	Chunks.SetNum(ChunksX * ChunksY);
	bBuilt = true;
	const int32 Total = ChunksX * ChunksY;
	for (int32 First = 0; First < Total; First += TerrBuildBatch)
	{
		const int32 Count = FMath::Min(TerrBuildBatch, Total - First);
		TArray<FTerrChunkBuild> Builds;
		Builds.SetNum(Count);
		const FTerrRoads Roads = TerrRoadsOf(Core);
		ParallelFor(Count, [this, &Builds, &Core, &Roads, First](int32 I)
		{
			const int32 CX = (First + I) % ChunksX;
			const int32 CY = (First + I) / ChunksX;
			FTerrChunkBuild& Build = Builds[I];
			TerrBuildChunkMeshes(Core.map(), Core.plants(), Roads, bTextured, CX, CY, Build.Ground, Build.Roof, &Core.terrainDress(), 1);
			Build.Plants.SetNum(PlantVisuals.Num());
			Build.PlantSignature = GatherChunkPlants(CX, CY, &Build.Plants);
		});
		for (int32 I = 0; I < Count; ++I)
		{
			const int32 CX = (First + I) % ChunksX;
			const int32 CY = (First + I) / ChunksX;
			CreateChunk(CX, CY);
			FChunk& Chunk = Chunks[ChunkIndex(CX, CY)];
			FTerrChunkBuild& Build = Builds[I];
			Chunk.GroundVertices = Build.Ground.Num();
			Chunk.RoofVertices = Build.Roof.Num();
			Stats.GroundVertices += Chunk.GroundVertices;
			Stats.RoofVertices += Chunk.RoofVertices;
			TerrApplySection(Chunk.Mesh, 0, Build.Ground, GroundMaterial);
			TerrApplySection(Chunk.RoofMesh, 0, Build.Roof, GroundMaterial);
			Chunk.PlantSignature = Build.PlantSignature;
			ApplyChunkPlants(Chunk, Build.Plants);
		}
	}

	Stats.ChunksX = ChunksX;
	Stats.ChunksY = ChunksY;
	Stats.PlantKinds = PlantVisuals.Num();
	Stats.FullBuildMs = (FPlatformTime::Seconds() - Start) * 1000.0;
	++Stats.FullBuilds;
	ScanCursor = 0;
	UE_LOG(LogSimTerrain, Display, TEXT("Terrain: %d x %d chunks, %lld ground vertices, %lld plants in %d kinds, built in %.0f ms"), ChunksX, ChunksY,
		Stats.GroundVertices, Stats.PlantInstances, Stats.PlantKinds, Stats.FullBuildMs);
}

void UTerrainSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("terrain");
	Super::Tick(DeltaTime);
	USimSubsystem* Sim = Bridge.Get();
	if (!Sim || !Sim->GetSim() || GTerrainEnable.GetValueOnGameThread() == 0)
	{
		if (bBuilt || TerrainActor)
		{
			Teardown();
		}
		return;
	}

	if (BuiltGeneration != Sim->GetSimGeneration())
	{
		TakeOver(*Sim);
	}
	// The ground cover's graphics level changed in the Settings window: build again with the new share.
	if (!bBuilt || BuiltGeneration != Sim->GetSimGeneration() || BuiltSim != Sim->GetSim() || GTerrWaterBed != USimWaterSubsystem::WantsSurface() ||
		!FMath::IsNearlyEqual(TerrCoverAmount(), BuiltCoverAmount))
	{
		GTerrWaterBed = USimWaterSubsystem::WantsSurface();
		RebuildAll();
		return;
	}
	if (Sim->GetWorldOrigin() != BuiltOrigin && TerrainActor)
	{
		BuiltOrigin = Sim->GetWorldOrigin();
		TerrainActor->SetActorLocation(BuiltOrigin);
	}

	TickPictures(*Sim);
	ReadLevelledCorners(Sim->GetSim()->map());
	bool bRoofChanged = false;
	ReadThinRoof(bRoofChanged);
	UpdateRoofVisibility(false);
	if (RecheckLeft > 0)
	{
		// Back on a map that lived on without being looked at: its ground is drawn again, a chunk a frame.
		--RecheckLeft;
		if (Chunks.IsValidIndex(RecheckLeft))
		{
			Chunks[RecheckLeft].bGroundDirty = true;
		}
	}
	ScanPlants();
	FlushDirty();
	UpdateGroundDetail();
}
