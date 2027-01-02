#include "BuildingSubsystem.h"
#include "JoinedPictures.h"
#include "WallKitSubsystem.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "PhysicsEngine/BodySetup.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformProperties.h"
#include "StaticMeshResources.h"
#include "UObject/ObjectKey.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

#include "BuildLookShared.h"
#include "FinishShared.h"
#include "IsmDiff.h"
#include "LampShared.h"
#include "LevelsSubsystem.h"
#include "LooseSubsystem.h"
#include "PropAnims.h"
#include "FrameCost.h"
#include "SimSubsystem.h"
#include "TerrainDraw.h"

#include "ColonySim/BuildStages.h"
#include "ColonySim/Roads.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/DrawBudget.h"
#include "ColonySim/Lights.h"
#include "ColonySim/Grid.h"
#include "ColonySim/Map.h"
#include "ColonySim/Needs.h"
#include "ColonySim/PitchedRoofs.h"
#include "ColonySim/Power.h"
#include "ColonySim/RestPose.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Solids.h"
#include "ColonySim/StorePose.h"
#include "ColonySim/Things.h"
#include "ColonySim/Weather.h"
#include "ColonySim/Windows.h"

#include "WetnessShared.h"

#include <array>
#include <string>
#include <utility>
#include <vector>

DEFINE_LOG_CATEGORY_STATIC(LogSimBuildings, Log, All);

namespace
{
	TAutoConsoleVariable<int32> GBuildingsEnable(
		TEXT("Buildings.Enable"), 1, TEXT("1 draws the sim's buildings, blueprints and items, 0 draws nothing."), ECVF_Default);

	TAutoConsoleVariable<int32> GBldSmoothDetail(TEXT("Bases.SmoothDetail"), 1,
		TEXT("Furniture and machine models thin out smoothly with distance (Nanite, docs/design/big-bases.md); 0 draws them whole, for measuring (a new or loaded game picks it up)."), ECVF_Default);

	// The same flat-colour material as the terrain, and the see-through one the BuildingMaterials commandlet makes for the ghosts.
	const TCHAR* const BldGhostMaterialPath = TEXT("/Game/Rim3D/Generated/Buildings/M_BuildingGhost.M_BuildingGhost");
	const TCHAR* const BldGlassMaterialPath = TEXT("/Game/Rim3D/Generated/Buildings/M_WindowGlass.M_WindowGlass");
	// Half as opaque as before (sneed 2026-12-07: "50% more transparent", 0.38 was too solid).
	const FLinearColor BldGhostColor(0.18f, 0.42f, 0.95f, 0.19f);

	// What a component draws: the fixed parts of a finished building, a door's leaf, a frame (all parts, solid), a ghost (all parts, see-through).
	constexpr int32 BldFixed = 0;
	constexpr int32 BldSliding = 1;
	constexpr int32 BldAll = 2;
	constexpr int32 BldGhost = 3;
	constexpr int32 BldGlass = 4;  // a window's pane (docs/design/windows.md)
	constexpr int32 BldRotor = 5;  // a turning part (visual.rotor: wind turbine blades)
	constexpr int32 BldCableArm = 6;  // a modelled cable's run to a side (visual.cableArt)
	constexpr int32 BldCableHub = 7;  // and its coupling in the middle
	constexpr int32 BldFrameArt = 8;  // a kit piece's bare frame while it is built (visual.frameMesh)
	constexpr int32 BldCover = 9;     // the finished model closing over the frame (BuildLookShared.h)
	constexpr int32 BldFoot = 10;     // a wall's band under the floor (visual.footMesh)
	constexpr int32 BldVariants = 11;  // batch and component keys are Look * BldVariants + variant
	// Moving parts (visual.moving) have keys of their own, past every look's: base + def * 16 + part.
	constexpr int32 BldMovingKeyBase = 1 << 29;
	constexpr int32 BldMaxMovingParts = 16;

	// A frame is drawn this fraction of its height with nothing delivered, and a full height when it is done.
	constexpr float BldFrameMinScale = 0.1f;
	// What stands beside what is worked out again after this many refreshes even if nothing seems to have changed.
	constexpr int32 BldLinksAnyway = 120;
	// Items are not drawn beyond this (cm), starting to vanish at 80% of it.
	constexpr float BldItemCullCm = 15000.0f;

	uint64 BldMix(uint64 Value)
	{
		Value += 0x9E3779B97F4A7C15ULL;
		Value = (Value ^ (Value >> 30)) * 0xBF58476D1CE4E5B9ULL;
		Value = (Value ^ (Value >> 27)) * 0x94D049BB133111EBULL;
		return Value ^ (Value >> 31);
	}

	uint64 BldCombine(uint64 Seed, uint64 Value)
	{
		return BldMix(Seed * 0x100000001B3ULL ^ Value);
	}

	/** bTurnEastWest (visual.turnEastWest): its front is where the sim's facing says, east and west too. */
	float BldYawOf(colony::Rot4 Rot, bool bTurnEastWest = false)
	{
		if (bTurnEastWest && (Rot == colony::Rot4::East || Rot == colony::Rot4::West))
		{
			return Rot == colony::Rot4::East ? 270.0f : 90.0f;
		}
		switch (Rot)
		{
			case colony::Rot4::East: return 90.0f;
			case colony::Rot4::South: return 180.0f;
			case colony::Rot4::West: return 270.0f;
			default: return 0.0f;
		}
	}

	int32 BldChunkOf(float Metres)
	{
		return FMath::FloorToInt32(Metres / static_cast<float>(TerrainDraw::ChunkCells));
	}

	/** How many pieces of an item's pile a stack of `Count` is drawn as: one for the smallest, all of them for a full stack. */
	int32 BldPieces(int32 MaxPieces, int32 StackLimit, int32 Count)
	{
		if (MaxPieces <= 1 || StackLimit <= 1)
		{
			return 1;
		}
		const float Fill = FMath::Clamp(static_cast<float>(Count) / static_cast<float>(StackLimit), 0.0f, 1.0f);
		return FMath::Clamp(FMath::CeilToInt32(Fill * static_cast<float>(MaxPieces)), 1, MaxPieces);
	}

	/** A building being taken apart: drawn as the site it was, going backwards (docs/design/build-stages.md). */
	bool BldTakingDown(const colony::ThingView& View)
	{
		return View.stage == colony::ConstructionStage::Built && View.takenDown > 0.0f && !View.toppled;
	}

	/** How a building site looks now, in steps, so its chunk is not drawn again for every second of work. */
	colony::stages::Look BldSiteLook(const colony::ThingView& View)
	{
		if (BldTakingDown(View))
		{
			return colony::stages::takenDownLook(View.takenDown);
		}
		const float Materials = View.materialsNeeded > 0 ? static_cast<float>(View.materialsHave) / static_cast<float>(View.materialsNeeded) : 1.0f;
		return colony::stages::lookOf(Materials, FMath::Min(View.buildProgress, 0.999f));
	}

	/** Whether a door's leaf runs along y: the walls it sits in are to its north and south. Otherwise the door's facing says. */
	bool BldDoorAlongY(const colony::Map& Map, const colony::ThingView& View)
	{
		const int32 X = FMath::FloorToInt32(View.x);
		const int32 Y = FMath::FloorToInt32(View.y);
		const auto Wall = [&Map, &View](int32 CX, int32 CY)
		{
			const colony::CellPos Cell{CX, CY, View.level};
			return Map.inBounds(Cell) && Map.passage(Cell) == colony::Passage::Blocked;
		};
		const bool bWallsEastWest = Wall(X - 1, Y) || Wall(X + 1, Y);
		const bool bWallsNorthSouth = Wall(X, Y - 1) || Wall(X, Y + 1);
		if (bWallsEastWest != bWallsNorthSouth)
		{
			return bWallsNorthSouth;
		}
		return View.rotation == colony::Rot4::East || View.rotation == colony::Rot4::West;
	}

	/** Whether a wall stands on the storey over a door, for its shutter to go up behind. */
	bool BldWallOver(const colony::Map& Map, const colony::CellPos& Door)
	{
		const colony::CellPos Over{Door.x, Door.y, Door.level + 1};
		return Over.level < colony::Map::kLevels && Map.inBounds(Over) && Map.passage(Over) == colony::Passage::Blocked;
	}

	/**
	 * A plan or frame standing over a finished building it will replace (a door planned over a wall, RimWorld's
	 * canPlaceOverWall; docs/design/construction.md "Doors over walls"). The sim lets a site share a cell with a building
	 * only then. Its ghost is drawn a little larger than the wall, turned along the wall like a built door, so it shows
	 * over it instead of hiding inside it.
	 */
	bool BldOverBuilding(const colony::Map& Map, const colony::ThingView& View)
	{
		if (View.category != colony::ThingCategory::Building || View.stage == colony::ConstructionStage::Built)
		{
			return false;
		}
		const colony::CellPos Cell{FMath::FloorToInt32(View.x), FMath::FloorToInt32(View.y), View.level};
		return Map.inBounds(Cell) && Map.buildingAt(Cell) != colony::kNoEntity;
	}
	constexpr float BldOverBuildingGrow = 1.14f;  // the ghost's width and depth over a wall
	constexpr float BldOverBuildingLift = 1.03f;  // and its height
	constexpr float BldFrameGhostGrow = 1.03f;  // a part-built building's ghost: width and depth over the frame
	constexpr float BldFrameGhostLift = 1.01f;  // and its height
	constexpr int32 BldFloorPlanSort = -1;  // see-through draw order: zone tiles -2, floor plans -1, building plans 0, the cursor's 1
	constexpr int32 BldGhostSort = 0;

	// A linked wall's base course and cap (L4): this much wider than the wall on each side, this high, and this shade of it.
	constexpr float BldBaseLedgeCm = 4.0f;
	constexpr float BldBaseHeightCm = 35.0f;
	constexpr float BldCapLedgeCm = 2.5f;
	constexpr float BldCapHeightCm = 8.0f;
	const FLinearColor BldBaseShade(0.72f, 0.72f, 0.72f);
	const FLinearColor BldCapShade(0.85f, 0.85f, 0.85f);
	const TCHAR* const BldSurfaceFolder = TEXT("/Game/Rim3D/Generated/Surfaces");

	uint64 BldCellKey(int32 X, int32 Y, int32 Level)
	{
		return (static_cast<uint64>(static_cast<uint32>(Level)) << 48) | (static_cast<uint64>(static_cast<uint16>(Y)) << 24) | static_cast<uint64>(static_cast<uint16>(X));
	}

	/** The diagonal arms of a linked building (BldLinkParts): north-east, south-east, south-west, north-west. */
	constexpr int32 BldLinkNE = 16, BldLinkSE = 32, BldLinkSW = 64, BldLinkNW = 128;
	constexpr int32 BldLinkStraight = 1 | 2 | 4 | 8;
	constexpr int32 BldLinkDiagonal = BldLinkNE | BldLinkSE | BldLinkSW | BldLinkNW;

	/**
	 * A linked building (a wall) as boxes in a 1 x 1 cell facing north: a post in the middle and an arm out to each side in
	 * `Link` (1 north, 2 east, 4 south, 8 west), with a wider base course and a cap, all made of the stuff.
	 * Diagonal walls (sneed 2026-11-30, "true diagonal, not jagged"): an arm to a corner (16 north-east, 32 south-east,
	 * 64 south-west, 128 north-west) is a slab turned 45 degrees from the middle to the cell's corner, where the next wall's
	 * slab starts, so a row of walls corner to corner is one straight smooth diagonal wall. A cell with only corner arms
	 * has its post turned 45 degrees too, inside the slab, so no square corners stick out of it.
	 */
	void BldLinkParts(int32 Link, float Thickness, float Height, TArray<VisualMesh::FPart>& Out)
	{
		const float Body = FMath::Max(Height - BldCapHeightCm, BldBaseHeightCm + 1.0f);
		const auto Add = [&Out](float SizeX, float SizeY, float SizeZ, float AtX, float AtY, float AtZ, const FLinearColor& Shade)
		{
			VisualMesh::FPart Part;
			Part.Shape = VisualMesh::EShape::Box;
			Part.Size = FVector3f(SizeX, SizeY, SizeZ);
			Part.At = FVector3f(AtX, AtY, AtZ);
			Part.Color = Shade;
			Part.bStuff = true;
			Out.Add(Part);
		};
		const bool bOnlyDiagonal = (Link & BldLinkStraight) == 0 && (Link & BldLinkDiagonal) != 0;
		// Each layer (base course, wall, cap) is the post and its arms at one width.
		const auto Layer = [&](float Width, float SizeZ, float AtZ, const FLinearColor& Shade)
		{
			Add(Width, Width, SizeZ, 0.0f, 0.0f, AtZ, Shade);
			if (bOnlyDiagonal)
			{
				// Turned along the diagonal (the first corner arm's way), so it lies inside the slab.
				Out.Last().Rotation = FRotator3f(0.0f, (Link & (BldLinkNE | BldLinkSW)) ? 45.0f : -45.0f, 0.0f);
			}
			// Corner arms: from the middle to the corner, 70.7 cm, turned 45 degrees (yaw turns +x towards +y).
			const float Diagonal = 50.0f * UE_SQRT_2;
			const auto Corner = [&](int32 Bit, float DirX, float DirY)
			{
				if (!(Link & Bit))
				{
					return;
				}
				Add(Diagonal, Width, SizeZ, DirX * Diagonal * 0.5f * UE_INV_SQRT_2, DirY * Diagonal * 0.5f * UE_INV_SQRT_2, AtZ, Shade);
				Out.Last().Rotation = FRotator3f(0.0f, FMath::RadiansToDegrees(FMath::Atan2(DirY, DirX)), 0.0f);
			};
			Corner(BldLinkNE, 1.0f, 1.0f);
			Corner(BldLinkSE, 1.0f, -1.0f);
			Corner(BldLinkSW, -1.0f, -1.0f);
			Corner(BldLinkNW, -1.0f, 1.0f);
			const float Length = 50.0f - Width * 0.5f;
			if (Length <= 0.0f)
			{
				return;
			}
			const float Middle = Width * 0.5f + Length * 0.5f;
			if (Link & 1) { Add(Width, Length, SizeZ, 0.0f, Middle, AtZ, Shade); }
			if (Link & 2) { Add(Length, Width, SizeZ, Middle, 0.0f, AtZ, Shade); }
			if (Link & 4) { Add(Width, Length, SizeZ, 0.0f, -Middle, AtZ, Shade); }
			if (Link & 8) { Add(Length, Width, SizeZ, -Middle, 0.0f, AtZ, Shade); }
		};
		Layer(Thickness + 2.0f * BldBaseLedgeCm, BldBaseHeightCm, 0.0f, BldBaseShade);
		Layer(Thickness, Body, 0.0f, FLinearColor::White);
		Layer(Thickness + 2.0f * BldCapLedgeCm, Height - Body, Body, BldCapShade);
	}

	/**
	 * A power cable (visual.cable) in a 1 x 1 cell facing north: a small junction in the middle and a low arm out to each
	 * side in `Link` (1 north, 2 east, 4 south, 8 west), all in the cable's own colour (not the stuff's).
	 */
	void BldCableParts(int32 Link, float Thickness, float Height, const FLinearColor& Color, TArray<VisualMesh::FPart>& Out)
	{
		const auto Add = [&Out, &Color](float SizeX, float SizeY, float SizeZ, float AtX, float AtY)
		{
			VisualMesh::FPart Part;
			Part.Shape = VisualMesh::EShape::Box;
			Part.Size = FVector3f(SizeX, SizeY, SizeZ);
			Part.At = FVector3f(AtX, AtY, 0.0f);
			Part.Color = Color;
			Out.Add(Part);
		};
		const float Junction = Thickness * 2.0f;
		Add(Junction, Junction, Height * 1.2f, 0.0f, 0.0f);
		const float Length = 50.0f;
		const float Middle = Length * 0.5f;
		if (Link & 1) { Add(Thickness, Length, Height, 0.0f, Middle); }
		if (Link & 2) { Add(Length, Thickness, Height, Middle, 0.0f); }
		if (Link & 4) { Add(Thickness, Length, Height, 0.0f, -Middle); }
		if (Link & 8) { Add(Length, Thickness, Height, -Middle, 0.0f); }
	}

	// A window's frame and the gap round the glass (docs/design/windows.md).
	constexpr float BldWindowJambCm = 10.0f;    // wall left at a cell's edge beside the opening
	constexpr float BldWindowFrameCm = 5.0f;    // the frame's width round the pane
	constexpr float BldWindowFrameDepthCm = 7.0f;
	constexpr float BldWindowPaneCm = 1.5f;     // the glass's thickness
	const FLinearColor BldWindowFrameColor(0.16f, 0.15f, 0.14f);
	// A wall fitting's opening (cooler, vent; sneed 2026-12-15): from two thirds of the wall's height to this far under its top.
	// The Neon models (tools/neon_assets/Cooler.md, Vent.md) are made to fill it: 2.00 to 2.85 m on a 3 m wall.
	constexpr float BldFittingSillShare = 2.0f / 3.0f;
	constexpr float BldFittingTopCm = 15.0f;

	/**
	 * A linked wall with a window in it (docs/design/windows.md): the wall below the sill and above the lintel as BldLinkParts
	 * makes it, and between the two the opening along the wall's line with a frame round it. `Glass` (if not null) gets the
	 * pane, one box per opening, drawn by its own see-through mesh. A corner or a T keeps its post whole and opens only the
	 * arms along the line. Heights in centimetres.
	 */
	void BldWindowParts(int32 Link, float Thickness, float Height, float SillCm, float LintelCm, TArray<VisualMesh::FPart>& Out,
		TArray<VisualMesh::FPart>* Glass)
	{
		const float Body = FMath::Max(Height - BldCapHeightCm, BldBaseHeightCm + 1.0f);
		SillCm = FMath::Clamp(SillCm, BldBaseHeightCm, Body - 20.0f);
		LintelCm = FMath::Clamp(LintelCm, SillCm + 20.0f, Body - 5.0f);
		const float Band = LintelCm - SillCm;
		// The line the wall runs along: east-west if it joins anything that way (or nothing at all), else north-south.
		const bool bAlongX = (Link & (2 | 8)) != 0 || (Link & (1 | 4)) == 0;
		const int32 PosBit = bAlongX ? 2 : 1;
		const int32 NegBit = bAlongX ? 8 : 4;
		const int32 PerpBits = bAlongX ? (1 | 4) : (2 | 8);
		// Boxes are given along the line (u) and across it (v), and turned into x and y here.
		const auto Add = [&](TArray<VisualMesh::FPart>& To, float SizeU, float SizeV, float SizeZ, float AtU, float AtV, float AtZ,
			const FLinearColor& Color, bool bStuff)
		{
			VisualMesh::FPart Part;
			Part.Shape = VisualMesh::EShape::Box;
			Part.Size = bAlongX ? FVector3f(SizeU, SizeV, SizeZ) : FVector3f(SizeV, SizeU, SizeZ);
			Part.At = bAlongX ? FVector3f(AtU, AtV, AtZ) : FVector3f(AtV, AtU, AtZ);
			Part.Color = Color;
			Part.bStuff = bStuff;
			To.Add(Part);
		};
		// Below the sill and above the lintel: the plain wall, cut short. BldLinkParts gives base course, body and cap; the
		// lower part keeps the base course and the body up to the sill, the upper part the body from the lintel and the cap.
		{
			TArray<VisualMesh::FPart> Whole;
			BldLinkParts(Link, Thickness, Height, Whole);
			for (const VisualMesh::FPart& Part : Whole)
			{
				const float Bottom = Part.At.Z;
				const float Top = Part.At.Z + Part.Size.Z;
				if (Top <= SillCm || Bottom >= LintelCm)
				{
					Out.Add(Part);  // the base course, the cap
					continue;
				}
				if (Bottom < SillCm)
				{
					VisualMesh::FPart Low = Part;
					Low.Size.Z = SillCm - Bottom;
					Out.Add(Low);
				}
				if (Top > LintelCm)
				{
					VisualMesh::FPart High = Part;
					High.At.Z = LintelCm;
					High.Size.Z = Top - LintelCm;
					Out.Add(High);
				}
			}
		}
		// Between them: the arms across the line stay whole, and so does the post if there are any.
		const float Half = Thickness * 0.5f;
		const float ArmLength = 50.0f - Half;
		const bool bPerp = (Link & PerpBits) != 0;
		if (ArmLength > 0.0f)
		{
			const int32 PerpPos = bAlongX ? 1 : 2;  // north for an east-west wall, east for a north-south one
			const int32 PerpNeg = bAlongX ? 4 : 8;
			if (Link & PerpPos) { Add(Out, Thickness, ArmLength, Band, 0.0f, Half + ArmLength * 0.5f, SillCm, FLinearColor::White, true); }
			if (Link & PerpNeg) { Add(Out, Thickness, ArmLength, Band, 0.0f, -Half - ArmLength * 0.5f, SillCm, FLinearColor::White, true); }
		}
		if (bPerp)
		{
			Add(Out, Thickness, Thickness, Band, 0.0f, 0.0f, SillCm, FLinearColor::White, true);
		}
		// The openings along the line, with a jamb of wall where one meets the cell's edge.
		const float PosEnd = (Link & PosBit) ? 50.0f : Half;
		const float NegEnd = (Link & NegBit) ? -50.0f : -Half;
		struct FSpan { float From; float To; };
		TArray<FSpan, TInlineAllocator<2>> Openings;
		if (bPerp)
		{
			if (Link & PosBit) { Openings.Add({Half, PosEnd - BldWindowJambCm}); }
			if (Link & NegBit) { Openings.Add({NegEnd + BldWindowJambCm, -Half}); }
		}
		else
		{
			Openings.Add({NegEnd + BldWindowJambCm, PosEnd - BldWindowJambCm});
		}
		if (Link & PosBit || !bPerp)
		{
			Add(Out, BldWindowJambCm, Thickness, Band, PosEnd - BldWindowJambCm * 0.5f, 0.0f, SillCm, FLinearColor::White, true);
		}
		if (Link & NegBit || !bPerp)
		{
			Add(Out, BldWindowJambCm, Thickness, Band, NegEnd + BldWindowJambCm * 0.5f, 0.0f, SillCm, FLinearColor::White, true);
		}
		for (const FSpan& Span : Openings)
		{
			const float Length = Span.To - Span.From;
			if (Length < 2.0f * BldWindowFrameCm + 5.0f)
			{
				// Too short to open: wall.
				Add(Out, FMath::Max(Length, 0.0f), Thickness, Band, (Span.From + Span.To) * 0.5f, 0.0f, SillCm, FLinearColor::White, true);
				continue;
			}
			const float Mid = (Span.From + Span.To) * 0.5f;
			// A stone sill a little proud of the wall, then the frame: bottom, top and two sides, at the middle of the wall's depth.
			Add(Out, Length, Thickness + 6.0f, 3.0f, Mid, 0.0f, SillCm - 3.0f, BldCapShade, true);
			Add(Out, Length, BldWindowFrameDepthCm, BldWindowFrameCm, Mid, 0.0f, SillCm, BldWindowFrameColor, false);
			Add(Out, Length, BldWindowFrameDepthCm, BldWindowFrameCm, Mid, 0.0f, LintelCm - BldWindowFrameCm, BldWindowFrameColor, false);
			Add(Out, BldWindowFrameCm, BldWindowFrameDepthCm, Band, Span.From + BldWindowFrameCm * 0.5f, 0.0f, SillCm, BldWindowFrameColor, false);
			Add(Out, BldWindowFrameCm, BldWindowFrameDepthCm, Band, Span.To - BldWindowFrameCm * 0.5f, 0.0f, SillCm, BldWindowFrameColor, false);
			// The reveal: the opening's top and bottom faces are the wall cut back, which the parts above already are.
			if (Glass)
			{
				Add(*Glass, Length - 2.0f * BldWindowFrameCm, BldWindowPaneCm, Band - 2.0f * BldWindowFrameCm, Mid, 0.0f,
					SillCm + BldWindowFrameCm, FLinearColor(0.85f, 0.92f, 0.96f), false);
			}
		}
	}

	struct FBldBatch
	{
		UStaticMesh* Mesh = nullptr;
		bool bGhost = false;
		bool bItem = false;
		bool bShadow = true;
		TArray<UMaterialInterface*> SiteMaterials;  // slot by slot, null leaves the mesh's own (a building site)
		UMaterialInterface* Override = nullptr;  // over every slot (a door's leaf in its stuff), null for the mesh's own
		TArray<FTransform> Transforms;
		TArray<float> Damage;  // per instance, 0 whole .. 1 nearly gone (custom data WetnessShared::DamageDataIndex)
		TArray<float> Lamp;  // per instance, what its lamps are doing (LampShared.h, custom data LampShared::InstanceDataIndex)
	};

	/** How long a knocked-over thing takes to fall (real seconds) and the turn it has made after `Seconds`: eased in, as a
	 * drop speeds up under gravity, then still. */
	constexpr float BldFallSeconds = 0.7f;
	float BldFallShare(float Seconds)
	{
		const float T = FMath::Clamp(Seconds / BldFallSeconds, 0.0f, 1.0f);
		return T * T;
	}

	/** The turn of a knocked-over building's model (docs/design/solids.md): a turn by `Angle` radians about the floor line
	 * through `Pivot` square to `Way`, its top going towards `Way`, as colony::solidToppleTurn moves the sim's shape. Built from
	 * the turn's effect on each axis, so it holds whichever way the world's axes are handed. */
	FTransform BldFallTurn(const FVector& Pivot, const FVector2D& Way, float Angle)
	{
		const double C = FMath::Cos(Angle);
		const double S = FMath::Sin(Angle);
		const FVector N(Way.X, Way.Y, 0.0);
		const FVector K(0.0, 0.0, 1.0);
		const FVector Bend = N * (C - 1.0) - K * S;  // what a unit along N gains
		const FVector X = FVector(1.0, 0.0, 0.0) + Bend * Way.X;
		const FVector Y = FVector(0.0, 1.0, 0.0) + Bend * Way.Y;
		const FVector Z = N * S + K * C;
		const FMatrix Turn(FPlane(X, 0.0), FPlane(Y, 0.0), FPlane(Z, 0.0), FPlane(0.0, 0.0, 0.0, 1.0));
		return FTransform(-Pivot) * FTransform(Turn) * FTransform(Pivot);
	}

	/** Unreal passes a moved instance on by itself; before (Bases.Incremental 0) the whole component was made again each frame. */
	void BldMovedOldWay(const TSet<UInstancedStaticMeshComponent*>& Touched)
	{
		if (FIsmDiff::IsOn())
		{
			return;
		}
		for (UInstancedStaticMeshComponent* Component : Touched)
		{
			Component->MarkRenderStateDirty();
		}
	}

	/** How broken a finished building looks (docs/design/destruction.md): its lost hit points, in eight steps so a chunk is not
	 * rebuilt for every bullet. */
	float BldDamageOf(const colony::ThingView& View)
	{
		if (View.maxHitPoints <= 0 || View.hitPoints >= View.maxHitPoints)
		{
			return 0.0f;
		}
		const float Lost = 1.0f - static_cast<float>(FMath::Max(View.hitPoints, 0)) / static_cast<float>(View.maxHitPoints);
		return FMath::CeilToFloat(FMath::Clamp(Lost, 0.0f, 1.0f) * 8.0f) / 8.0f;
	}
}

bool UBuildingSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UBuildingSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UBuildingSubsystem, STATGROUP_Tickables);
}

void UBuildingSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Bridge = Collection.InitializeDependency<USimSubsystem>();
}

void UBuildingSubsystem::Deinitialize()
{
	// The world is going away and takes the actor and its components with it.
	DrawActor = nullptr;
	Chunks.Reset();
	FloorComponents.Reset();
	FloorDiffs.Reset();
	FloorMeshes.Reset();
	DoorSlots.Reset();
	RotorSlots.Reset();
	MovingSlots.Reset();
	FallSlots.Reset();
	MoveStates.Reset();
	Super::Deinitialize();
}

void UBuildingSubsystem::Teardown()
{
	if (DrawActor)
	{
		JoinedPictures::Leave(DrawActor, BuiltGeneration);  // stays to be seen from a joined tile
	}
	DrawActor = nullptr;
	Chunks.Reset();
	FloorComponents.Reset();
	FloorDiffs.Reset();
	FloorMeshes.Reset();
	BuiltFloorChanges = ~0ULL;
	DoorSlots.Reset();
	RotorSlots.Reset();
	MovingSlots.Reset();
	MoveStates.Reset();
	PropAnims::Reset();
	Looks.Reset();
	LookIndex.Reset();
	DefLooks.Reset();
	KeepMeshes.Reset();
	bBuilt = false;
	BuiltSim = nullptr;
	BuiltGeneration = -1;
	LastSeconds = -1;
	ShownTop = -1;
	LinkSignature = 0;
	RefreshesSinceLinks = 0;
	KitWalls.Reset();
	SiteMaterials.Reset();
	KeepMaterials.Reset();
	const int32 FullBuilds = Stats.FullBuilds;
	Stats = FBuildingStats();
	Stats.FullBuilds = FullBuilds;
}

int32 UBuildingSubsystem::GetChunkInstances(int32 ChunkX, int32 ChunkY) const
{
	if (!bBuilt || ChunkX < 0 || ChunkY < 0 || ChunkX >= ChunksX || ChunkY >= ChunksY)
	{
		return 0;
	}
	int32 Count = 0;
	for (int32 Level = 0; Level < colony::Map::kAllLevels; ++Level)
	{
		Count += Chunks[ChunkIndex(Level, ChunkX, ChunkY)].Instances;
	}
	return Count;
}

int32 UBuildingSubsystem::GetLevelInstances(int32 Level, bool bVisibleOnly) const
{
	int32 Count = 0;
	if (!bBuilt || Level < 0 || Level >= colony::Map::kAllLevels)
	{
		return 0;
	}
	for (int32 CY = 0; CY < ChunksY; ++CY)
	{
		for (int32 CX = 0; CX < ChunksX; ++CX)
		{
			for (const TPair<int32, UInstancedStaticMeshComponent*>& Pair : Chunks[ChunkIndex(Level, CX, CY)].Components)
			{
				if (Pair.Value && (!bVisibleOnly || Pair.Value->IsVisible()))
				{
					Count += Pair.Value->GetInstanceCount();
				}
			}
		}
	}
	return Count;
}

bool UBuildingSubsystem::GetRotor(colony::Entity Thing, float& OutAngleDeg, float& OutRpm) const
{
	const FRotorSlot* Slot = RotorSlots.Find(static_cast<uint32>(Thing));
	if (!Slot)
	{
		return false;
	}
	OutAngleDeg = Slot->AngleDeg;
	OutRpm = Slot->Rpm;
	return true;
}

float UBuildingSubsystem::GetDoorShown(colony::Entity Door) const
{
	const FDoorSlot* Slot = DoorSlots.Find(static_cast<uint32>(Door));
	return Slot ? Slot->Shown : -1.0f;
}

float UBuildingSubsystem::GetDoorLeafOffsetCm(colony::Entity Door) const
{
	const FDoorSlot* Slot = DoorSlots.Find(static_cast<uint32>(Door));
	return Slot ? Slot->Shown * Slot->SlideCm : 0.0f;
}

float UBuildingSubsystem::WorkShown(const colony::ThingView& View)
{
	return BldTakingDown(View) ? FMath::Clamp(1.0f - View.takenDown, 0.01f, 0.999f)
		: (View.stage == colony::ConstructionStage::Built ? 1.0f : FMath::Clamp(View.buildProgress, 0.0f, 0.999f));
}

bool UBuildingSubsystem::GetSiteLook(const colony::ThingView& View, float& OutFootCm, float& OutTopCm, bool& bOutOwnFrame) const
{
	const FDefLook* Look = LookOfDef(View.def);
	if (!Look)
	{
		return false;
	}
	OutFootCm = 0.0f;
	OutTopCm = FMath::Max(Look->HeightCm, 1.0f);
	if (Look->ArtMesh && (!Look->bDoor || Look->LeafMesh))
	{
		const FBox Bounds = Look->ArtMesh->GetBoundingBox();
		OutFootCm = static_cast<float>(Bounds.Min.Z * Look->ArtScale + Look->ArtAtCm.Z);
		OutTopCm = static_cast<float>(Bounds.Max.Z * Look->ArtScale + Look->ArtAtCm.Z);
	}
	// A model whose own frame is only its skids or feet gets the site's posts and rails too.
	const bool bRealFrame = Look->FrameMesh && Look->FrameMesh->GetBoundingBox().Max.Z * Look->ArtScale + Look->ArtAtCm.Z - OutFootCm > 0.45 * (OutTopCm - OutFootCm);
	bOutOwnFrame = bRealFrame || KitWalls.Contains(static_cast<uint32>(entt::to_integral(View.id)));
	return true;
}

const TArray<UMaterialInterface*>& UBuildingSubsystem::SiteMaterialsOf(UStaticMesh* Mesh)
{
	if (const TArray<UMaterialInterface*>* Found = SiteMaterials.Find(Mesh))
	{
		return *Found;
	}
	TArray<UMaterialInterface*> Twins;
	bool bAny = false;
	for (const FStaticMaterial& Slot : Mesh->GetStaticMaterials())
	{
		UMaterialInterface* Twin = Slot.MaterialInterface
			? LoadObject<UMaterialInterface>(nullptr, *BuildLookShared::TwinPath(*Slot.MaterialInterface), nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr;
		Twins.Add(Twin);
		bAny |= Twin != nullptr;
	}
	if (!bAny)
	{
		Twins.Reset();
	}
	for (UMaterialInterface* Twin : Twins)
	{
		if (Twin)
		{
			KeepMaterials.Add(Twin);
		}
	}
	return SiteMaterials.Add(Mesh, MoveTemp(Twins));
}

float UBuildingSubsystem::GetDrawnHeightCm(colony::DefId Def) const
{
	const FDefLook* Look = LookOfDef(Def);
	return Look ? Look->HeightCm : 0.0f;
}

int32 UBuildingSubsystem::GetGhostInstances() const
{
	int32 Count = 0;
	for (const FChunk& Chunk : Chunks)
	{
		for (const TPair<int32, UInstancedStaticMeshComponent*>& Pair : Chunk.Components)
		{
			// Keys are Look * BldVariants + variant (moving parts have keys of their own past BldMovingKeyBase).
			if (Pair.Key < BldMovingKeyBase && Pair.Key % BldVariants == BldGhost && Pair.Value)
			{
				Count += Pair.Value->GetInstanceCount();
			}
		}
	}
	return Count;
}

UStaticMesh* UBuildingSubsystem::GetWholeMesh(colony::DefId Def, colony::DefId Stuff)
{
	const int32 LookId = bBuilt ? GetLook(Def, Stuff) : -1;
	return LookId >= 0 ? Looks[LookId].All : nullptr;
}

UStaticMesh* UBuildingSubsystem::GetDrawnMesh(colony::DefId Def, colony::DefId Stuff)
{
	const int32 LookId = bBuilt ? GetLook(Def, Stuff) : -1;
	if (LookId < 0)
	{
		return nullptr;
	}
	return Looks[LookId].bArt && Looks[LookId].Fixed ? Looks[LookId].Fixed : Looks[LookId].All;
}

void UBuildingSubsystem::SetHiddenThings(const TArray<colony::Entity>& Things)
{
	TSet<uint32> Wanted;
	for (const colony::Entity Thing : Things)
	{
		Wanted.Add(static_cast<uint32>(entt::to_integral(Thing)));
	}
	if (Wanted.Num() != HiddenThings.Num() || !Wanted.Includes(HiddenThings))
	{
		HiddenThings = MoveTemp(Wanted);
		bHiddenChanged = true;
	}
}

void UBuildingSubsystem::SetLiftedThings(const TSet<uint32>& Ids)
{
	if (Ids.Num() != LiftedThings.Num() || !Ids.Includes(LiftedThings))
	{
		LiftedThings = Ids;
		bHiddenChanged = true;
	}
}

void UBuildingSubsystem::SetCutThings(const TSet<uint32>& Ids)
{
	if (Ids.Num() != CutThings.Num() || !Ids.Includes(CutThings))
	{
		CutThings = Ids;
		++CutSerial;
	}
}

uint32 UBuildingSubsystem::GetCutSerial() const
{
	const ULevelsSubsystem* Levels = GetWorld() ? GetWorld()->GetSubsystem<ULevelsSubsystem>() : nullptr;
	// Both only go up, so their sum changes whenever either does.
	return CutSerial + (Levels ? Levels->GetOpenedSerial() : 0U);
}

bool UBuildingSubsystem::IsCut(colony::Entity Thing, float X, float Y, int32 Level) const
{
	if (!FollowsLooks())
	{
		return false;
	}
	if (!CutThings.IsEmpty() && CutThings.Contains(static_cast<uint32>(entt::to_integral(Thing))))
	{
		return true;
	}
	const ULevelsSubsystem* Levels = GetWorld() ? GetWorld()->GetSubsystem<ULevelsSubsystem>() : nullptr;
	return Levels && Levels->HasOpened() && BuiltSimIsShown() &&
		Levels->IsOpened(FMath::FloorToInt32(Y) * BuiltSim->map().width() + FMath::FloorToInt32(X), Level);
}

bool UBuildingSubsystem::IsLowWithWalls(colony::DefId Def) const
{
	const FDefLook* Look = LookOfDef(Def);
	// Fences, sandbags and barricades join up like walls (visual.link) but are low already.
	return Look && (((Look->bLink || Look->bOwnWallLow) && Look->HeightCm > ULevelsSubsystem::LowWallCm * 1.5f) || Look->bWallFitting || Look->bHung);
}

bool UBuildingSubsystem::IsHungOnWall(colony::DefId Def) const
{
	const FDefLook* Look = LookOfDef(Def);
	return Look && Look->bHung;
}

void UBuildingSubsystem::GatherWallStubs(int32 Level, const TSet<int32>* Only, TArray<FWallStub>& Out)
{
	const USimSubsystem* Sim = Bridge.Get();
	if (!bBuilt || !Sim || !BuiltSimIsShown())
	{
		return;
	}
	const colony::Snapshot& Snapshot = Sim->GetCurrentSnapshot();
	const colony::Map& Map = BuiltSim->map();
	const bool bLinks = ScanLinks.Num() == static_cast<int32>(Snapshot.things.size());
	for (int32 I = 0; I < static_cast<int32>(Snapshot.things.size()); ++I)
	{
		const colony::ThingView& View = Snapshot.things[static_cast<size_t>(I)];
		if (View.category != colony::ThingCategory::Building || View.level != Level || View.stage == colony::ConstructionStage::Blueprint || View.toppled)
		{
			continue;
		}
		const int32 X = FMath::FloorToInt32(View.x);
		const int32 Y = FMath::FloorToInt32(View.y);
		if (Only && !Only->Contains(Y * Map.width() + X))
		{
			continue;
		}
		const FDefLook* Look = LookOfDef(View.def);
		const bool bDoor = Only && Look && Look->bDoor;
		if (!Look || Look->bHung || (!bDoor && !IsLowWithWalls(View.def)) || (!bDoor && (!bLinks || ScanLinks[I] < 0)))
		{
			continue;
		}
		colony::DefId Def = View.def;
		colony::DefId Stuff = View.stuff;
		if (Look->bWallFitting)
		{
			FittingWallOf(Snapshot, View, Def, Stuff);
			const FDefLook* Beside = LookOfDef(Def);
			Look = Beside ? Beside : Look;
		}
		FWallStub Stub;
		Stub.Thing = View.id;
		Stub.Cell = colony::CellPos{X, Y, Level};
		Stub.bDoor = bDoor;
		Stub.bBuilt = View.stage == colony::ConstructionStage::Built;
		Stub.Link = bDoor ? (BldDoorAlongY(Map, View) ? 5 : 10) : ScanLinks[I];
		Stub.ThicknessCm = Look->bLink || Look->bOwnWall ? Look->LinkThicknessCm : 25.0f;
		Stub.HeightCm = Look->HeightCm;
		// At the lowest of the cell's corners, as the wall itself.
		float Base = View.z;
		for (int32 K = 0; K < 4; ++K)
		{
			Base = FMath::Min(Base, Map.groundHeight(colony::CellPos{FMath::Clamp(X + K % 2, 0, Map.width() - 1), FMath::Clamp(Y + K / 2, 0, Map.height() - 1), Level}));
		}
		Stub.Foot = FVector(View.x * 100.0, View.y * 100.0, Base * 100.0);
		Stub.Surface = GetWallSurface(Def, Stuff);
		Out.Add(Stub);
	}
}

bool UBuildingSubsystem::HasModel(colony::DefId Def) const
{
	const FDefLook* Look = LookOfDef(Def);
	return Look && (Look->ArtMesh || Look->bLink || Look->bCable || Look->bDrawnElsewhere || Look->bFloorPlan);
}

UStaticMesh* UBuildingSubsystem::GetItemMesh(colony::DefId Def)
{
	const FDefLook* DefLook = bBuilt ? LookOfDef(Def) : nullptr;
	if (!DefLook || !DefLook->bItem)
	{
		return nullptr;
	}
	const int32 LookId = GetLook(Def, colony::DefId());
	if (LookId < 0)
	{
		return nullptr;
	}
	return Looks[LookId].Fixed ? Looks[LookId].Fixed : Looks[LookId].All;
}

const colony::SeatShape& UBuildingSubsystem::GetShapeFromAbove(colony::DefId Def, colony::DefId Stuff)
{
	static TMap<FObjectKey, colony::SeatShape> Known;
	static const colony::SeatShape Nothing;
	const UStaticMesh* Mesh = GetDrawnMesh(Def, Stuff);
	const FStaticMeshRenderData* Data = Mesh ? Mesh->GetRenderData() : nullptr;
	if (!Data || Data->LODResources.Num() == 0 || FPlatformProperties::RequiresCookedData())
	{
		return Nothing;
	}
	if (const colony::SeatShape* Found = Known.Find(FObjectKey(Mesh)))
	{
		return *Found;
	}
	colony::SeatShape& Made = Known.Add(FObjectKey(Mesh));
	const FStaticMeshLODResources& Lod = Data->LODResources[0];
	const FPositionVertexBuffer& Positions = Lod.VertexBuffers.PositionVertexBuffer;
	if (!Positions.GetVertexData() || Positions.GetNumVertices() == 0)
	{
		return Made;
	}
	const FTransform Art = GetArtOffset(Def);
	const double Scale = GetArtScale(Def);
	const auto At = [&](uint32 V)
	{
		const FVector P = Art.TransformPosition(FVector(Positions.VertexPosition(V)) * Scale) * 0.01;
		return colony::PoseVec{static_cast<float>(P.X), static_cast<float>(P.Y), static_cast<float>(P.Z)};
	};
	FBox Bounds(ForceInit);
	for (uint32 V = 0; V < Positions.GetNumVertices(); ++V)
	{
		const colony::PoseVec P = At(V);
		Bounds += FVector(P.x, P.y, P.z);
	}
	Made.start(static_cast<float>(Bounds.Min.X), static_cast<float>(Bounds.Min.Y), static_cast<float>(Bounds.Max.X), static_cast<float>(Bounds.Max.Y));
	const FIndexArrayView Corners = Lod.IndexBuffer.GetArrayView();
	for (int32 I = 0; I + 2 < Corners.Num(); I += 3)
	{
		Made.triangle(At(Corners[I]), At(Corners[I + 1]), At(Corners[I + 2]));
	}
	return Made;
}

bool UBuildingSubsystem::GetBedding(colony::Entity Building, float X, float Y, float RadiusM, float& OutTopM, float& OutRoofM)
{
	OutTopM = 0.0f;
	OutRoofM = 0.0f;
	const entt::registry* Things = BuiltSim ? &BuiltSim->things().registry() : nullptr;
	if (!Things || Building == colony::kNoEntity || !Things->valid(Building) || !Things->all_of<colony::Bed, colony::Footprint, colony::Thing>(Building) ||
		Things->all_of<colony::Toppled>(Building))
	{
		return false;
	}
	const colony::DefId Def = Things->get<colony::Thing>(Building).def;
	const colony::Footprint& Foot = Things->get<colony::Footprint>(Building);
	const colony::BuiltOf* Of = Things->try_get<colony::BuiltOf>(Building);
	OutTopM = colony::mattressTop(BuiltSim->defs().get(Def));
	const colony::SeatShape& Shape = GetShapeFromAbove(Def, Of ? Of->stuff : colony::DefId());
	if (Shape.empty())
	{
		return true;
	}
	// Its own frame: x and y from the middle of its place, unturned.
	float Lx = 0.0f;
	float Ly = 0.0f;
	colony::footprintLocal(Foot.rect(), Foot.sizeX, Foot.sizeY, Foot.rotation, X, Y, Lx, Ly);
	Lx -= 0.5f * static_cast<float>(Foot.sizeX);
	Ly -= 0.5f * static_cast<float>(Foot.sizeY);
	if (const float Top = Shape.lyingAt(Lx, Ly, RadiusM); Top > 0.0f)
	{
		OutTopM = Top;
	}
	OutRoofM = Shape.roofAt(Lx, Ly, 0.25f);
	return true;
}

UStaticMesh* UBuildingSubsystem::LayItem(const colony::ThingView& View, TArray<FTransform>& Out)
{
	Out.Reset();
	const FDefLook* DefLook = LookOfDef(View.def);
	const int32 LookId = DefLook && DefLook->bItem && View.storeOn == colony::kNoEntity ? GetLook(View.def, colony::DefId()) : -1;
	if (LookId < 0 || !Looks[LookId].Fixed || !BuiltSimIsShown())
	{
		return nullptr;
	}
	const ULooseSubsystem* Loose = GetWorld()->GetSubsystem<ULooseSubsystem>();
	const colony::Map& Map = BuiltSim->map();
	const auto GroundAt = [&Map, &View](float Xm, float Ym) { return Map.heightAt(Xm, Ym, View.level); };
	const float Under = GroundAt(View.x, View.y);
	const colony::CellPos InCell{FMath::FloorToInt32(View.x), FMath::FloorToInt32(View.y), View.level};
	const colony::Entity OnBed = Map.inBounds(InCell) ? Map.buildingAt(InCell) : colony::kNoEntity;
	const int32 Pieces = BldPieces(DefLook->MaxPieces, DefLook->StackLimit, View.stackCount);
	const uint64 Seed = BldMix(static_cast<uint64>(static_cast<uint32>(View.id)) + 0x51ED27ULL);
	for (int32 P = 0; P < Pieces; ++P)
	{
		// Shot, kicked or blown about: it lies as it came to rest (docs/design/loose-things.md).
		if (FTransform Lies; Loose && Loose->GetItemPose(View.id, P, View.x, View.y, Lies))
		{
			Out.Add(Lies);
			continue;
		}
		const uint64 H = BldMix(Seed + static_cast<uint64>(P) * 7919ULL);
		const float J1 = (static_cast<float>(H & 0xFFFF) / 65535.0f - 0.5f) * 10.0f;
		const float J2 = (static_cast<float>((H >> 16) & 0xFFFF) / 65535.0f - 0.5f) * 10.0f;
		const float Yaw = static_cast<float>((H >> 32) & 0xFFFF) / 65535.0f * 360.0f;
		// Pieces sit in a 2 x 2 square, then pile on top of it.
		const int32 Slot = P % 4;
		const float OffsetX = Pieces > 1 ? ((Slot & 1) ? 17.0f : -17.0f) : 0.0f;
		const float OffsetY = Pieces > 1 ? ((Slot & 2) ? 15.0f : -15.0f) : 0.0f;
		const float Lift = static_cast<float>(P / 4) * DefLook->LayerCm;
		FVector Location(View.x * 100.0f + OffsetX + J1, View.y * 100.0f + OffsetY + J2, View.z * 100.0f + Lift);
		if (float Top = 0.0f, Roof = 0.0f; OnBed != colony::kNoEntity &&
			GetBedding(OnBed, static_cast<float>(Location.X) * 0.01f, static_cast<float>(Location.Y) * 0.01f, 0.06f, Top, Roof))
		{
			Location.Z = (Under + Top) * 100.0f + Lift;  // on the bedding as it is drawn
			Out.Add(FTransform(FQuat(FVector::UpVector, FMath::DegreesToRadians(static_cast<double>(Yaw))), Location));
			continue;
		}
		FQuat Turned(FVector::UpVector, FMath::DegreesToRadians(static_cast<double>(Yaw)));
		// On a slope it lies along the slope, on the ground under its own place, not level in the air. (A step or an edge is
		// no slope.)
		const float Xm = static_cast<float>(Location.X) * 0.01f;
		const float Ym = static_cast<float>(Location.Y) * 0.01f;
		const float Here = GroundAt(Xm, Ym) - Under;
		const float SlopeX = (GroundAt(Xm + 0.15f, Ym) - GroundAt(Xm - 0.15f, Ym)) / 0.3f;
		const float SlopeY = (GroundAt(Xm, Ym + 0.15f) - GroundAt(Xm, Ym - 0.15f)) / 0.3f;
		if (FMath::IsFinite(Here) && FMath::Abs(Here) < 0.35f && FMath::Abs(SlopeX) < 0.9f && FMath::Abs(SlopeY) < 0.9f)
		{
			Location.Z += Here * 100.0f;
			Turned = FQuat::FindBetweenNormals(FVector::UpVector, FVector(-SlopeX, -SlopeY, 1.0).GetSafeNormal()) * Turned;
		}
		Out.Add(FTransform(Turned, Location));
	}
	return Looks[LookId].Fixed;
}

UInstancedStaticMeshComponent* UBuildingSubsystem::GetItemComponent(const colony::ThingView& View)
{
	const int32 LookId = bBuilt && LookOfDef(View.def) && !IsHiddenThing(View.id) ? GetLook(View.def, colony::DefId()) : -1;
	const int32 ChunkX = BldChunkOf(View.x);
	const int32 ChunkY = BldChunkOf(View.y);
	if (LookId < 0 || ChunkX < 0 || ChunkY < 0 || ChunkX >= ChunksX || ChunkY >= ChunksY || !Chunks.IsValidIndex(ChunkIndex(View.level, ChunkX, ChunkY)))
	{
		return nullptr;
	}
	UInstancedStaticMeshComponent* const* Found = Chunks[ChunkIndex(View.level, ChunkX, ChunkY)].Components.Find(LookId * BldVariants + BldFixed);
	return Found ? *Found : nullptr;
}

void UBuildingSubsystem::FindDrawn(const colony::ThingView& View, TArray<TPair<UInstancedStaticMeshComponent*, int32>>& Out)
{
	Out.Reset();
	const FDefLook* DefLook = bBuilt ? LookOfDef(View.def) : nullptr;
	const bool bItem = View.category == colony::ThingCategory::Item;
	if (!DefLook || IsHiddenThing(View.id))
	{
		return;
	}
	if (bItem ? View.storeOn != colony::kNoEntity
			  : (View.stage != colony::ConstructionStage::Built || View.toppled || BldTakingDown(View) || DefLook->bLink || DefLook->bDoor || DefLook->bDeck ||
					DefLook->bFloorPlan || DefLook->bCable || DefLook->bWallFitting || DefLook->bDrawnElsewhere || DefLook->bBuiltElsewhere || DefLook->RotorMesh || !DefLook->MovingParts.IsEmpty()))
	{
		return;
	}
	const int32 ChunkX = BldChunkOf(View.x);
	const int32 ChunkY = BldChunkOf(View.y);
	const int32 LookId = GetLook(View.def, bItem ? colony::DefId() : View.stuff, -1, 0);
	if (LookId < 0 || ChunkX < 0 || ChunkY < 0 || ChunkX >= ChunksX || ChunkY >= ChunksY || !Chunks.IsValidIndex(ChunkIndex(View.level, ChunkX, ChunkY)))
	{
		return;
	}
	const FChunk& Chunk = Chunks[ChunkIndex(View.level, ChunkX, ChunkY)];
	// Where it is drawn: its own place, or its model's (visual.meshAt, turned with it). An item's pieces lie round its place.
	const FVector2D Place(View.x * 100.0, View.y * 100.0);
	const FVector Moved = FRotator(0.0, BldYawOf(View.rotation, DefLook->bTurnEastWest), 0.0).RotateVector(DefLook->ArtAtCm);
	const FVector2D ArtPlace = Place + FVector2D(Moved.X, Moved.Y);
	const double Within = FMath::Square(bItem ? 40.0 : 3.0);
	for (const int32 Variant : {BldFixed, BldGlass})
	{
		UInstancedStaticMeshComponent* const* Found = Chunk.Components.Find(LookId * BldVariants + Variant);
		if (!Found || !*Found)
		{
			continue;
		}
		for (int32 Index = 0; Index < (*Found)->GetInstanceCount(); ++Index)
		{
			FTransform At;
			if (!(*Found)->GetInstanceTransform(Index, At, false))
			{
				continue;
			}
			const FVector2D Here(At.GetLocation().X, At.GetLocation().Y);
			if (FVector2D::DistSquared(Here, Place) <= Within || FVector2D::DistSquared(Here, ArtPlace) <= Within)
			{
				Out.Emplace(*Found, Index);
			}
		}
	}
}

FTransform UBuildingSubsystem::GetArtOffset(colony::DefId Def) const
{
	const FDefLook* Look = bBuilt ? LookOfDef(Def) : nullptr;
	return Look ? FTransform(FRotator(0.0, Look->ArtYaw, 0.0), Look->ArtAtCm) : FTransform::Identity;
}

float UBuildingSubsystem::GetArtScale(colony::DefId Def) const
{
	const FDefLook* Look = bBuilt ? LookOfDef(Def) : nullptr;
	return Look && Look->ArtMesh ? Look->ArtScale : 1.0f;
}

bool UBuildingSubsystem::BuiltSimIsShown() const
{
	const USimSubsystem* const Now = Bridge.Get();
	return BuiltSim && Now && Now->GetSim() == BuiltSim;
}

bool UBuildingSubsystem::GetPlacedTransform(colony::DefId Def, colony::CellPos Cell, colony::Rot4 Rot, FTransform& OutWorld) const
{
	const FDefLook* Look = bBuilt ? LookOfDef(Def) : nullptr;
	if (!Look || Look->bItem || !BuiltSimIsShown())
	{
		return false;
	}
	const colony::Map& Map = BuiltSim->map();
	const colony::CellRect Rect = colony::footprintRect(Cell, FMath::RoundToInt32(Look->FootprintCm.X / 100.0f), FMath::RoundToInt32(Look->FootprintCm.Y / 100.0f), Rot);
	// The lowest ground under the footprint, as the built building stands (an upper floor runs 3 m a level above it).
	const int32 Level = FMath::Clamp(Cell.level, 0, Map.levels() - 1);
	float Base = 1.0e9f;
	for (int32 Y = Rect.minY; Y <= Rect.minY + Rect.sizeY; ++Y)
	{
		for (int32 X = Rect.minX; X <= Rect.minX + Rect.sizeX; ++X)
		{
			Base = FMath::Min(Base, Map.groundHeight(colony::CellPos{FMath::Clamp(X, 0, Map.width() - 1), FMath::Clamp(Y, 0, Map.height() - 1), Level}));
		}
	}
	FVector Local((static_cast<float>(Rect.minX) + static_cast<float>(Rect.sizeX) * 0.5f) * 100.0f, (static_cast<float>(Rect.minY) + static_cast<float>(Rect.sizeY) * 0.5f) * 100.0f, Base * 100.0f);
	if (Look->bFloorPlan)
	{
		// A floor's ghost under the cursor lies where its plan will: just over the highest corner. At the lowest one its thin
		// slab sat in uneven ground and flickered against it (sneed 2026-12-08; the plans themselves were fixed 2026-12-03).
		float Top = Base;
		for (int32 Y = Rect.minY; Y <= Rect.minY + Rect.sizeY; ++Y)
		{
			for (int32 X = Rect.minX; X <= Rect.minX + Rect.sizeX; ++X)
			{
				Top = FMath::Max(Top, Map.groundHeight(colony::CellPos{FMath::Clamp(X, 0, Map.width() - 1), FMath::Clamp(Y, 0, Map.height() - 1), Level}));
			}
		}
		Local.Z = Top * 100.0f + 2.5f + 3.0f;
	}
	OutWorld = FTransform(FRotator(0.0, BldYawOf(Rot, Look->bTurnEastWest), 0.0), BuiltOrigin + Local);
	return true;
}

const UBuildingSubsystem::FDefLook* UBuildingSubsystem::LookOfDef(colony::DefId Def) const
{
	return Def.valid() && Def.value < static_cast<uint32>(DefLooks.Num()) && DefLooks[Def.value].bRead ? &DefLooks[Def.value] : nullptr;
}

void UBuildingSubsystem::FittingWallOf(const colony::Snapshot& Shot, const colony::ThingView& Fitting, colony::DefId& OutDef,
	colony::DefId& OutStuff) const
{
	OutDef = colony::DefId();
	OutStuff = colony::DefId();
	if (!BuiltSimIsShown())
	{
		return;
	}
	const colony::Map& FitMap = BuiltSim->map();
	const int32 CellX = FMath::FloorToInt32(Fitting.x);
	const int32 CellY = FMath::FloorToInt32(Fitting.y);
	const bool bFacesY = Fitting.rotation == colony::Rot4::North || Fitting.rotation == colony::Rot4::South;
	const int32 Steps[4][2] = {{bFacesY ? 1 : 0, bFacesY ? 0 : 1}, {bFacesY ? -1 : 0, bFacesY ? 0 : -1}, {0, 1}, {1, 0}};
	for (int32 S = 0; S < 4 && !OutDef.valid(); ++S)
	{
		const colony::CellPos Beside{CellX + Steps[S][0], CellY + Steps[S][1], Fitting.level};
		const colony::ThingView* Wall = FitMap.inBounds(Beside) ? Shot.find(FitMap.buildingAt(Beside)) : nullptr;
		const FDefLook* WallLook = Wall ? LookOfDef(Wall->def) : nullptr;
		if (WallLook && WallLook->bLink && Wall->stage == colony::ConstructionStage::Built)
		{
			OutDef = Wall->def;
			OutStuff = Wall->stuff;
		}
	}
	if (!OutDef.valid())
	{
		OutDef = BuiltSim->defs().idOf("Things", "Wall");
		OutStuff = BuiltSim->defs().idOf("Things", "BlocksGranite");
	}
}

void UBuildingSubsystem::ReadDefs(const colony::Sim& Sim)
{
	const colony::DefDatabase& Defs = Sim.defs();
	DefLooks.Reset();
	DefLooks.SetNum(static_cast<int32>(Defs.size()));
	for (const colony::DefId Id : Defs.idsOfKind("Things"))
	{
		const colony::Def& Def = Defs.get(Id);
		const std::string Category = Def.text("category");
		if (Category != "Building" && Category != "Item")
		{
			continue;
		}
		FDefLook& Look = DefLooks[static_cast<int32>(Id.value)];
		Look.bRead = true;
		Look.bItem = Category == "Item";
		Look.bDoor = Def.text("thingClass") == "Building_Door";
		Look.bConform = Category == "Building" && colony::groundFitOf(Def) == colony::GroundFit::Conform && !Def.flag("visual.upright");
		Look.bDeck = Category == "Building" && colony::bridgeKindOf(Def) != colony::BridgeKind::None;
		Look.bDrawnElsewhere = !Def.text("visual.drawnBy").empty();
		Look.bBuiltElsewhere = !Def.text("visual.builtBy").empty();
		Look.bRoofFitting = Def.has("building.pitchedRoofOf");
		Look.bRoofUpright = Def.flag("visual.roofUpright");
		Look.bNoOutline = Def.flag("mapFeature");
		Look.bFloorPlan = Def.flag("building.floorPlan");
		Look.bJoinsWalls = Def.flag("visual.joinsWalls");
		Look.bWallFitting = Def.flag("visual.wallFitting");
		Look.bHung = Def.flag("building.wallMounted");
		Look.bPowered = Category == "Building" && Def.has("power");
		Look.bLamp = Category == "Building" && Def.has("glower");
		if (Def.has("visual.cable"))
		{
			Look.bCable = true;
			Look.CableThicknessCm = FMath::Clamp(static_cast<float>(Def.number("visual.cable.thickness", 0.07)) * 100.0f, 1.0f, 30.0f);
			Look.CableHeightCm = FMath::Clamp(static_cast<float>(Def.number("visual.cable.height", 0.05)) * 100.0f, 1.0f, 30.0f);
			Look.CableColor = VisualMesh::ReadColor(Def, "visual.cable.color", Look.CableColor);
			for (const auto& [Field, Mesh] : {std::pair<const char*, UStaticMesh**>{"visual.cableArt.arm", &Look.CableArmMesh},
					 std::pair<const char*, UStaticMesh**>{"visual.cableArt.hub", &Look.CableHubMesh}})
			{
				const std::string Path = Def.text(Field);
				*Mesh = Path.empty() ? nullptr : LoadObject<UStaticMesh>(nullptr, UTF8_TO_TCHAR(Path.c_str()));
				if (*Mesh)
				{
					KeepMeshes.Add(*Mesh);
				}
			}
			if (!Look.CableArmMesh || !Look.CableHubMesh)
			{
				Look.CableArmMesh = nullptr;  // both or neither: without the models the plain runs are drawn
				Look.CableHubMesh = nullptr;
			}
		}
		if (Def.has("visual.link"))
		{
			// A pre-made building's wall (visual.ownMesh) is a wall to the sim and to what stands beside it, but each cell is
			// drawn with its own model, turned the way it faces. In the low-wall view it goes like any wall, unless it can be
			// looked through (visual.staysWhole: a veranda's rail, a lattice, a fence).
			Look.bOwnWall = Def.flag("visual.ownMesh");
			Look.bOwnWallLow = Look.bOwnWall && !Def.flag("visual.staysWhole");
			Look.bJoinsWalls = Look.bJoinsWalls || Look.bOwnWall;
			Look.bLink = !Look.bOwnWall;
			Look.LinkThicknessCm = FMath::Clamp(static_cast<float>(Def.number("visual.link.thickness", 0.5)) * 100.0f, 10.0f, 100.0f);
		}
		if (!Look.bItem)
		{
			Look.FootprintCm = FVector2f(static_cast<float>(Def.numberAt("size", 0, 1.0)) * 100.0f, static_cast<float>(Def.numberAt("size", 1, 1.0)) * 100.0f);
		}
		VisualMesh::ReadParts(Def, "visual", Look.FootprintCm, Look.Parts);
		if (Look.Parts.IsEmpty())
		{
			// A def with no look yet still shows: a grey block, a metre high for a building and a handful for an item.
			VisualMesh::FPart Block;
			Block.Shape = VisualMesh::EShape::Box;
			Block.Size = Look.bItem ? FVector3f(25.0f, 25.0f, 25.0f) : FVector3f(Look.FootprintCm.X, Look.FootprintCm.Y, 100.0f);
			Block.Color = FLinearColor(0.35f, 0.35f, 0.35f);
			Look.Parts.Add(Block);
		}
		for (const VisualMesh::FPart& Part : Look.Parts)
		{
			if (Part.Slide > 0.0f)
			{
				Look.bHasSliding = true;
				Look.SlideCm = FMath::Max(Look.SlideCm, Part.Slide);
			}
		}
		if (Look.bDoor && Look.bHasSliding && Def.text("visual.doorMotion") != "slide")
		{
			Look.bHingedDoor = true;
			for (const VisualMesh::FPart& Part : Look.Parts)
			{
				if (Part.Slide > 0.0f)
				{
					Look.HingeCm = Part.At.X - FMath::Abs(Part.Size.X) * 0.5f;  // the leaf's west edge
				}
			}
		}
		Look.MaxPieces = FMath::Max(1, static_cast<int32>(Def.integer("visual.pieces", 1)));
		Look.LayerCm = static_cast<float>(Def.number("visual.layer", 0.1)) * 100.0f;
		Look.StackLimit = FMath::Max(1, static_cast<int32>(Def.integer("stackLimit", 1)));
		Look.HeightCm = VisualMesh::HeightOf(Look.Parts);

		// A mesh of the def's own (A1 makes them, tools/placeholder_art.py); without it the shapes above are drawn.
		const std::string MeshPath = Def.text("visual.mesh");
		if (!MeshPath.empty())
		{
			Look.ArtMesh = LoadObject<UStaticMesh>(nullptr, UTF8_TO_TCHAR(MeshPath.c_str()));
			if (Look.ArtMesh)
			{
				KeepMeshes.Add(Look.ArtMesh);
				Look.ArtScale = FMath::Clamp(static_cast<float>(Def.number("visual.scale", 1.0)), 0.1f, 10.0f);
				Look.ArtAtCm = FVector(Def.numberAt("visual.meshAt", 0, 0.0), Def.numberAt("visual.meshAt", 1, 0.0), Def.numberAt("visual.meshAt", 2, 0.0)) * 100.0;
				Look.ArtYaw = static_cast<float>(Def.number("visual.meshYaw", 0.0));
				for (const std::string& StuffName : Def.keys("visual.stuffMesh"))
				{
					const std::string StuffPath = Def.text(("visual.stuffMesh." + StuffName).c_str());
					if (UStaticMesh* StuffMesh = StuffPath.empty() ? nullptr : LoadObject<UStaticMesh>(nullptr, UTF8_TO_TCHAR(StuffPath.c_str())))
					{
						KeepMeshes.Add(StuffMesh);
						Look.StuffMeshes.Add(UTF8_TO_TCHAR(StuffName.c_str()), StuffMesh);
					}
				}
				if (!Look.bDoor)
				{
					Look.HeightCm = Look.ArtMesh->GetBounds().BoxExtent.Z * 2.0f * Look.ArtScale;
				}
				else if (Look.bHingedDoor)
				{
					const FBoxSphereBounds Leaf = Look.ArtMesh->GetBounds();
					Look.HingeCm = static_cast<float>(Leaf.Origin.X - Leaf.BoxExtent.X);  // the model leaf's own edge
				}
			}
			else
			{
				UE_LOG(LogSimBuildings, Warning, TEXT("%s: mesh %s not found, drawing its shapes instead (python tools/placeholder_art.py, then the PlaceholderArt commandlet)"), UTF8_TO_TCHAR(Def.defName().c_str()), UTF8_TO_TCHAR(MeshPath.c_str()));
			}
		}
		Look.bTurnEastWest = Def.flag("visual.turnEastWest");
		// A kit piece's half-built frame and its glass (docs/design/star-port.md).
		if (Look.ArtMesh)
		{
			const std::string FramePath = Def.text("visual.frameMesh");
			if (!FramePath.empty())
			{
				Look.FrameMesh = LoadObject<UStaticMesh>(nullptr, UTF8_TO_TCHAR(FramePath.c_str()));
				if (Look.FrameMesh)
				{
					KeepMeshes.Add(Look.FrameMesh);
				}
			}
			const std::string FootPath = Def.text("visual.footMesh");
			if (!FootPath.empty())
			{
				Look.FootMesh = LoadObject<UStaticMesh>(nullptr, UTF8_TO_TCHAR(FootPath.c_str()));
				if (Look.FootMesh)
				{
					KeepMeshes.Add(Look.FootMesh);
				}
			}
			const std::string GlassPath = Def.text("visual.glassMesh");
			if (!GlassPath.empty())
			{
				Look.GlassPartMesh = LoadObject<UStaticMesh>(nullptr, UTF8_TO_TCHAR(GlassPath.c_str()));
				if (Look.GlassPartMesh)
				{
					KeepMeshes.Add(Look.GlassPartMesh);
				}
				Look.bOwnGlass = Def.flag("visual.glassOwn");
			}
		}
		// A door model in two: the frame (visual.mesh) and its leaf (visual.doorLeaf, docs/design/vehicle-workshop.md).
		const std::string LeafPath = Def.text("visual.doorLeaf.mesh");
		Look.bDoorHead = Def.flag("building.doorHead");
		if ((Look.bDoor || Look.bDoorHead) && Look.ArtMesh && !LeafPath.empty())
		{
			Look.LeafMesh = LoadObject<UStaticMesh>(nullptr, UTF8_TO_TCHAR(LeafPath.c_str()));
			if (Look.LeafMesh)
			{
				KeepMeshes.Add(Look.LeafMesh);
				const std::string Motion = Def.text("visual.doorLeaf.motion");
				Look.bLiftDoor = Motion == "lift";
				Look.GatherCm = static_cast<float>(Def.number("visual.doorLeaf.gatherZ", 0.0)) * 100.0f;
				Look.bHingedDoor = Motion == "hinge";
				// Up and in under the roof like a garage door (the robotics facility's 6 m opening).
				Look.TiltCm = Motion == "tilt" ? static_cast<float>(Def.number("visual.doorLeaf.hingeZ", 2.8)) * 100.0f : 0.0f;
				Look.bHasSliding = false;
				Look.SlideCm = static_cast<float>(Def.number("visual.doorLeaf.distance", 1.0)) * 100.0f;
				Look.HingeCm = static_cast<float>(Def.number("visual.doorLeaf.hingeX", -0.45)) * 100.0f;
				Look.HingeYCm = static_cast<float>(Def.number("visual.doorLeaf.hingeY", 0.0)) * 100.0f;
				Look.HeightCm = Look.ArtMesh->GetBounds().BoxExtent.Z * 2.0f;
			}
		}
		// Its turning part (docs/design/building-draw.md "Downloaded models with a moving part"): only with the def's own
		// mesh, since the shapes drawn without one already have their blades.
		const std::string RotorPath = Def.text("visual.rotor.mesh");
		if (Look.ArtMesh && !RotorPath.empty())
		{
			Look.RotorMesh = LoadObject<UStaticMesh>(nullptr, UTF8_TO_TCHAR(RotorPath.c_str()));
			if (Look.RotorMesh)
			{
				KeepMeshes.Add(Look.RotorMesh);
				Look.RotorAtCm = FVector(Def.numberAt("visual.rotor.at", 0, 0.0), Def.numberAt("visual.rotor.at", 1, 0.0), Def.numberAt("visual.rotor.at", 2, 0.0)) * 100.0;
				Look.RotorAxis = FVector(Def.numberAt("visual.rotor.axis", 0, 0.0), Def.numberAt("visual.rotor.axis", 1, 1.0), Def.numberAt("visual.rotor.axis", 2, 0.0)).GetSafeNormal(UE_SMALL_NUMBER, FVector::YAxisVector);
				Look.RotorRpm = static_cast<float>(Def.number("visual.rotor.rpm", 20.0));
				Look.RotorFullWatts = static_cast<float>(Def.number("power.output", 0.0));
			}
			else
			{
				UE_LOG(LogSimBuildings, Warning, TEXT("%s: rotor mesh %s not found; drawn without it"), UTF8_TO_TCHAR(Def.defName().c_str()), UTF8_TO_TCHAR(RotorPath.c_str()));
			}
		}

		// Moving parts (docs/design/neon-assets.md): only with the model itself, whose frame they share.
		const size_t PartCount = Def.count("visual.moving.parts");
		if (Look.ArtMesh && PartCount > 0 && !Look.bDoor)
		{
			Look.AnimSet = UTF8_TO_TCHAR(Def.text("visual.moving.anims").c_str());
			for (size_t P = 0; P < PartCount && Look.MovingParts.Num() < BldMaxMovingParts; ++P)
			{
				const std::string Base = "visual.moving.parts." + std::to_string(P);
				FMovingPart Part;
				Part.Part = UTF8_TO_TCHAR(Def.text((Base + ".part").c_str()).c_str());
				Part.Mesh = LoadObject<UStaticMesh>(nullptr, UTF8_TO_TCHAR(Def.text((Base + ".mesh").c_str()).c_str()));
				if (!Part.Mesh)
				{
					UE_LOG(LogSimBuildings, Warning, TEXT("%s: moving part %s has no mesh (the codex-art step makes it); not drawn"), UTF8_TO_TCHAR(Def.defName().c_str()), *Part.Part);
					continue;
				}
				KeepMeshes.Add(Part.Mesh);
				Look.MovingParts.Add(Part);
			}
			const size_t RuleCount = Def.count("visual.moving.play");
			for (size_t R = 0; R < RuleCount; ++R)
			{
				const std::string Base = "visual.moving.play." + std::to_string(R);
				FMoveRule Rule;
				Rule.Clip = UTF8_TO_TCHAR(Def.text((Base + ".clip").c_str()).c_str());
				const std::string When = Def.text((Base + ".when").c_str(), "always");
				Rule.When = When == "running" ? EMoveWhen::Running : When == "on" ? EMoveWhen::On : When == "off" ? EMoveWhen::Off
					: When == "working" ? EMoveWhen::Working : When == "fueled" ? EMoveWhen::Fueled : When == "opened" ? EMoveWhen::Opened : When == "flow" ? EMoveWhen::Flow : EMoveWhen::Always;
				Rule.bLoop = Def.flag((Base + ".loop").c_str());
				Rule.bHold = Def.flag((Base + ".hold").c_str());
				Look.MoveRules.Add(Rule);
			}
		}
		// A preset kit piece's loose parts (visual.kitParts: a rack's bar, a vat's liquid, a fan): drawn where they rest.
		// Nothing moves them yet (docs/design/preset-buildings.md).
		if (Look.ArtMesh && Look.MovingParts.IsEmpty() && !Look.bDoor)
		{
			const size_t KitCount = Def.count("visual.kitParts");
			for (size_t P = 0; P < KitCount && Look.MovingParts.Num() < BldMaxMovingParts; ++P)
			{
				const std::string Base = "visual.kitParts." + std::to_string(P);
				FMovingPart Part;
				Part.Part = UTF8_TO_TCHAR(Def.text((Base + ".part").c_str()).c_str());
				Part.Mesh = LoadObject<UStaticMesh>(nullptr, UTF8_TO_TCHAR(Def.text((Base + ".mesh").c_str()).c_str()));
				if (!Part.Mesh)
				{
					UE_LOG(LogSimBuildings, Warning, TEXT("%s: kit part %s has no mesh (the codex-art step makes it); not drawn"), UTF8_TO_TCHAR(Def.defName().c_str()), *Part.Part);
					continue;
				}
				KeepMeshes.Add(Part.Mesh);
				Look.MovingParts.Add(Part);
			}
		}
	}
}

UMaterialInterface* UBuildingSubsystem::SurfaceOf(colony::DefId Stuff)
{
	if (!Stuff.valid() || !BuiltSimIsShown())
	{
		return nullptr;
	}
	if (const TObjectPtr<UMaterialInterface>* Found = Surfaces.Find(static_cast<int32>(Stuff.value)))
	{
		return *Found;
	}
	UMaterialInterface* Material = nullptr;
	const std::string Surface = BuiltSim->defs().get(Stuff).text("visual.surface");
	if (!Surface.empty())
	{
		const FString Name = FString::Printf(TEXT("MI_Surface_%s"), UTF8_TO_TCHAR(Surface.c_str()));
		Material = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("%s/%s.%s"), BldSurfaceFolder, *Name, *Name));
		if (!Material)
		{
			// Made by the SurfaceMaterials commandlet (assets/manifest.json); without it the stuff's plain colour is drawn.
			UE_LOG(LogSimBuildings, Warning, TEXT("%s/%s not found: %s is drawn in its plain colour. Run tools/stuff_textures.py and the SurfaceMaterials commandlet."),
				BldSurfaceFolder, *Name, UTF8_TO_TCHAR(BuiltSim->defs().get(Stuff).defName().c_str()));
		}
	}
	Surfaces.Add(static_cast<int32>(Stuff.value), Material);
	return Material;
}

UMaterialInterface* UBuildingSubsystem::GetWallSurface(colony::DefId Def, colony::DefId Stuff)
{
	// An old wall of a place to explore has a face of its own (visual.surface on the wall); any other wall its stuff's.
	const bool bOwn = Def.valid() && BuiltSimIsShown() && BuiltSim->defs().get(Def).has("visual.link") && BuiltSim->defs().get(Def).has("visual.surface");
	return SurfaceOf(bOwn ? Def : Stuff);
}

int32 UBuildingSubsystem::GetLook(colony::DefId Def, colony::DefId Stuff, int32 Link, int32 Window, bool bKit)
{
	const FDefLook* DefLook = LookOfDef(Def);
	if (!DefLook || !BuiltSimIsShown())
	{
		return -1;
	}
	Link = DefLook->bLink || DefLook->bCable ? Link : -1;
	Window = Link >= 0 && DefLook->bLink ? FMath::Clamp(Window, 0, 3) : 0;
	// Def, window, neighbour set (up to 255 with the corners) and stuff each in their own bits.
	bKit = bKit && Link >= 0 && DefLook->bLink;
	const uint64 Key = (static_cast<uint64>(Def.value) << 40) | (static_cast<uint64>(Window) << 38) | (bKit ? (1ULL << 37) : 0ULL) |
		(static_cast<uint64>(Link + 1) << 28) | (Stuff.valid() ? (static_cast<uint64>(Stuff.value) + 1) & 0x0FFFFFFFULL : 0);
	if (const int32* Found = LookIndex.Find(Key))
	{
		return *Found;
	}
	FLinearColor StuffColor(0.35f, 0.35f, 0.35f);
	if (Stuff.valid())
	{
		StuffColor = VisualMesh::ReadColor(BuiltSim->defs().get(Stuff), "visual.color", StuffColor);
	}
	UMaterialInterface* Surface = GetWallSurface(Def, Stuff);
	TArray<VisualMesh::FPart> LinkParts;
	TArray<VisualMesh::FPart> GlassParts;
	if (Link >= 0 && DefLook->bCable)
	{
		BldCableParts(Link, DefLook->CableThicknessCm, DefLook->CableHeightCm, DefLook->CableColor, LinkParts);
	}
	else if (Link >= 0 && Window == 3)
	{
		// A wall fitting's opening (a cooler or a vent, sneed 2026-12-15): the wall's top third, open, framed, no glass.
		BldWindowParts(Link, DefLook->LinkThicknessCm, DefLook->HeightCm, DefLook->HeightCm * BldFittingSillShare,
			DefLook->HeightCm - BldFittingTopCm, LinkParts, nullptr);
	}
	else if (Link >= 0 && Window > 0)
	{
		const colony::WindowNumbers& Numbers = BuiltSim->windows().numbers();
		BldWindowParts(Link, DefLook->LinkThicknessCm, DefLook->HeightCm, static_cast<float>(Numbers.sillDm) * 10.0f,
			static_cast<float>(Numbers.lintelDm) * 10.0f, LinkParts, Window == 1 && GlassMaterial ? &GlassParts : nullptr);
	}
	else if (Link >= 0)
	{
		BldLinkParts(Link, DefLook->LinkThicknessCm, DefLook->HeightCm, LinkParts);
	}
	if (bKit)
	{
		// A kit wall (docs/design/wall-kits.md): its stuff is laid piece by piece by UWallKitSubsystem.
		LinkParts.RemoveAll([](const VisualMesh::FPart& Part) { return Part.bStuff; });
	}
	const TArray<VisualMesh::FPart>& Parts = Link >= 0 ? LinkParts : DefLook->Parts;
	FLook Look;
	Look.DefValue = static_cast<int32>(Def.value);
	const auto Make = [&](VisualMesh::EPartSet Set) -> UStaticMesh*
	{
		UStaticMesh* Mesh = VisualMesh::MakeMesh(this, SolidMaterial, Parts, Set, &StuffColor, false, Surface);
		if (Mesh)
		{
			KeepMeshes.Add(Mesh);
			++Stats.Meshes;
		}
		return Mesh;
	};
	Look.Fixed = Make(DefLook->bHasSliding ? VisualMesh::EPartSet::Fixed : VisualMesh::EPartSet::All);
	if (DefLook->LeafMesh)
	{
		// Frame and leaf both the model's; frames and ghosts keep the plain shapes.
		Look.All = Look.Fixed;
		Look.Fixed = DefLook->ArtMesh;
		Look.Sliding = DefLook->LeafMesh;
		Look.bArt = true;
	}
	else if (DefLook->bHasSliding)
	{
		// A door's leaf is its own model in the stuff's surface (wood, stone, steel); a stuff with no surface (silver,
		// gold) gets the plain leaf in its colour, so the door always matches what it is made of (sneed 2026-12-07).
		if (DefLook->bDoor && DefLook->ArtMesh && Surface)
		{
			Look.Sliding = DefLook->ArtMesh;
			Look.SlidingMaterial = Surface;
		}
		else if (DefLook->bDoor && DefLook->ArtMesh && Stuff.valid())
		{
			Look.Sliding = Make(VisualMesh::EPartSet::Sliding);
		}
		else
		{
			Look.Sliding = DefLook->bDoor && DefLook->ArtMesh ? DefLook->ArtMesh : Make(VisualMesh::EPartSet::Sliding);
		}
		Look.All = Make(VisualMesh::EPartSet::All);
	}
	else if (DefLook->ArtMesh)
	{
		// Frames and ghosts keep the plain shapes: the ghost material replaces only the first material of a mesh.
		Look.All = Make(VisualMesh::EPartSet::All);
		Look.Fixed = DefLook->ArtMesh;
		if (Stuff.valid())
		{
			if (UStaticMesh* const* ForStuff = DefLook->StuffMeshes.Find(UTF8_TO_TCHAR(BuiltSim->defs().get(Stuff).defName().c_str())))
			{
				Look.Fixed = *ForStuff;
			}
		}
		Look.bArt = true;
	}
	else
	{
		Look.All = Look.Fixed;
	}
	if (!GlassParts.IsEmpty())
	{
		Look.Glass = VisualMesh::MakeMesh(this, GlassMaterial, GlassParts, VisualMesh::EPartSet::All, nullptr, false);
		if (Look.Glass)
		{
			KeepMeshes.Add(Look.Glass);
			++Stats.Meshes;
		}
	}
	const int32 Index = Looks.Add(Look);
	LookIndex.Add(Key, Index);
	return Index;
}

UInstancedStaticMeshComponent* UBuildingSubsystem::GetComponent(FChunk& Chunk, int32 Key, UStaticMesh* Mesh, bool bGhost, bool bItem, bool bCastShadow, UMaterialInterface* Override)
{
	if (UInstancedStaticMeshComponent** Found = Chunk.Components.Find(Key))
	{
		return *Found;
	}
	UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(DrawActor);
	Component->SetStaticMesh(Mesh);
	Component->SetMobility(EComponentMobility::Movable);
	if (!bGhost && !bItem)
	{
		WetnessShared::MarkBasePiece(Component);
	}
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// A model with its measured shape (the SolidShapes art step, docs/design/solids.md): solid to loose things in the world's
	// physics (ragdolls, wrecks, thrown and dropped things), as the sim's solid layer is to walkers. Nothing else: traces for
	// picking, the camera and the bodies the sim moves go through as before.
	if (!bGhost && !bItem && Mesh && Mesh->GetBodySetup() && Mesh->GetBodySetup()->AggGeom.ConvexElems.Num() > 0)
	{
		Component->SetCollisionObjectType(ECC_WorldStatic);
		Component->SetCollisionResponseToAllChannels(ECR_Ignore);
		Component->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
		Component->SetCollisionResponseToChannel(ECC_Destructible, ECR_Block);
		Component->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Block);
		Component->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	}
	Component->SetCanEverAffectNavigation(false);
	Component->SetCastShadow(bCastShadow && !bGhost);
	Component->bAffectDistanceFieldLighting = false;
	if (bGhost && GhostMaterial)
	{
		for (int32 Slot = 0; Slot < FMath::Max(1, Mesh ? Mesh->GetStaticMaterials().Num() : 1); ++Slot)
		{
			Component->SetMaterial(Slot, GhostMaterial);
		}
	}
	if (Override && !bGhost)
	{
		for (int32 Slot = 0; Slot < FMath::Max(1, Mesh ? Mesh->GetStaticMaterials().Num() : 1); ++Slot)
		{
			Component->SetMaterial(Slot, Override);
		}
	}
	if (Mesh && Mesh->IsNaniteEnabled())
	{
		// Smooth detail (the BuildingDetail art step) needs every material marked for it: a game run draws an unmarked one in
		// the grey default material, so such a model is drawn the plain way instead. Bases.SmoothDetail 0 does that to all.
		bool bPlain = GBldSmoothDetail.GetValueOnGameThread() == 0;
		for (int32 Slot = 0; Slot < Component->GetNumMaterials() && !bPlain; ++Slot)
		{
			const UMaterialInterface* Material = Component->GetMaterial(Slot);
			bPlain = !Material || !Material->GetUsageByFlag(MATUSAGE_Nanite);
		}
		if (bPlain)
		{
			Component->SetForceDisableNanite(true);
		}
	}
	if (!bGhost && !bItem)
	{
		// Room for the damage look's value (docs/design/destruction.md) and what its lamps are doing (docs/design/lamps.md).
		Component->NumCustomDataFloats = LampShared::InstanceDataIndex + 1;
	}
	if (bItem)
	{
		Component->SetCullDistances(static_cast<int32>(BldItemCullCm * 0.8f), static_cast<int32>(BldItemCullCm));
	}
	Component->SetupAttachment(DrawActor->GetRootComponent());
	Component->RegisterComponent();
	Chunk.Components.Add(Key, Component);
	return Component;
}

void UBuildingSubsystem::RebuildAll()
{
	USimSubsystem* Sim = Bridge.Get();
	Teardown();
	if (!Sim || !Sim->GetSim() || !GetWorld())
	{
		return;
	}
	const colony::Sim& Core = *Sim->GetSim();
	BuiltSim = &Core;
	BuiltGeneration = Sim->GetSimGeneration();
	BuiltOrigin = Sim->GetWorldOrigin();
	ChunksX = (Core.map().width() + TerrainDraw::ChunkCells - 1) / TerrainDraw::ChunkCells;
	ChunksY = (Core.map().height() + TerrainDraw::ChunkCells - 1) / TerrainDraw::ChunkCells;

	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	DrawActor = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), BuiltOrigin, FRotator::ZeroRotator, Params);
	USceneComponent* Root = NewObject<USceneComponent>(DrawActor, TEXT("BuildingsRoot"));
	DrawActor->SetRootComponent(Root);
	Root->RegisterComponent();
	Root->SetWorldLocation(BuiltOrigin);
#if WITH_EDITOR
	DrawActor->SetActorLabel(TEXT("Buildings"));
#endif

	SolidMaterial = WetnessShared::LoadSolidMaterial();
	if (UMaterialInterface* Parent = LoadObject<UMaterialInterface>(nullptr, BldGhostMaterialPath))
	{
		UMaterialInstanceDynamic* Ghost = UMaterialInstanceDynamic::Create(Parent, this);
		Ghost->SetVectorParameterValue(TEXT("Color"), BldGhostColor);
		Ghost->SetScalarParameterValue(TEXT("Opacity"), bBlueprintOutlines ? 0.0f : BldGhostColor.A);
		GhostMaterial = Ghost;
	}
	else
	{
		// Made by the BuildingMaterials commandlet (docs/design/building-draw.md); without it plans are drawn solid.
		UE_LOG(LogSimBuildings, Warning, TEXT("%s not found: blueprints are drawn solid. Run the BuildingMaterials commandlet (assets/manifest.json)."), BldGhostMaterialPath);
		GhostMaterial = nullptr;
	}
	GlassMaterial = LoadObject<UMaterialInterface>(nullptr, BldGlassMaterialPath);
	if (!GlassMaterial)
	{
		UE_LOG(LogSimBuildings, Warning, TEXT("%s not found: windows are drawn without glass. Run the BuildingMaterials commandlet (assets/manifest.json)."), BldGlassMaterialPath);
	}
	ReadDefs(Core);

	Chunks.SetNum(colony::Map::kAllLevels * ChunksX * ChunksY);
	ScanLists.SetNum(colony::Map::kAllLevels * ChunksX * ChunksY);
	bBuilt = true;
	++Stats.FullBuilds;
	Refresh();
}

void UBuildingSubsystem::Refresh()
{
	USimSubsystem* Sim = Bridge.Get();
	if (!bBuilt || !Sim || !Sim->GetSim() || Sim->GetSim() != BuiltSim)
	{
		return;
	}
	const double RefreshStart = FPlatformTime::Seconds();
	const colony::Snapshot& Snapshot = Sim->GetCurrentSnapshot();
	LastSeconds = Snapshot.gameSeconds;
	const colony::Map& Map = BuiltSim->map();

	for (TArray<int32>& List : ScanLists)
	{
		List.Reset();
	}
	ScanSignatures.Init(0, Chunks.Num());

	// Linked buildings (walls) join the walls, doors and rock beside them: first where those stand, then each one's neighbours.
	const int32 ThingCount = static_cast<int32>(Snapshot.things.size());
	// Working that out for a big base every step costs more than all the rest here, and it only changes when something is
	// built, broken, dug or roofed: one number for all of that says whether last time's still holds. Now and then it is
	// worked out anyway, so nothing this number misses could stay wrong for long.
	uint64 NewLinks = BldCombine(static_cast<uint64>(ThingCount) + (UWallKitSubsystem::IsOn() ? 0x10000000ULL : 0ULL), Snapshot.roofChanges);
	NewLinks = BldCombine(NewLinks, Snapshot.roofAreaChanges);
	NewLinks = BldCombine(NewLinks, Map.earthChanges() * 31ULL + Map.rockChanges());
	NewLinks = BldCombine(NewLinks, Map.upperFloorChanges());
	for (int32 I = 0; I < ThingCount; ++I)
	{
		const colony::ThingView& View = Snapshot.things[static_cast<size_t>(I)];
		const FDefLook* Look = View.category == colony::ThingCategory::Building ? LookOfDef(View.def) : nullptr;
		if (Look && (Look->bLink || Look->bDoor || Look->bJoinsWalls || Look->bWallFitting || Look->bPowered || Look->bCable))
		{
			NewLinks = BldCombine(NewLinks, (static_cast<uint64>(I) << 32) | static_cast<uint64>(static_cast<uint32>(entt::to_integral(View.id))));
			NewLinks = BldCombine(NewLinks, (static_cast<uint64>(View.def.value) << 32) | static_cast<uint64>(View.stuff.valid() ? View.stuff.value + 1U : 0U));
			NewLinks = BldCombine(NewLinks, static_cast<uint64>(FMath::RoundToInt32(View.x * 4.0f)) * 100003ULL + static_cast<uint64>(FMath::RoundToInt32(View.y * 4.0f)));
			NewLinks = BldCombine(NewLinks, static_cast<uint64>(static_cast<int64>(FMath::RoundToInt32(View.z * 100.0f))) * 64ULL + static_cast<uint64>(View.level) * 8ULL +
				static_cast<uint64>(View.rotation));
			NewLinks = BldCombine(NewLinks, static_cast<uint64>(View.stage) * 16ULL + static_cast<uint64>(View.window) * 2ULL + (View.toppled ? 1ULL : 0ULL));
		}
	}
	if (FIsmDiff::IsOn() && NewLinks == LinkSignature && ScanLinks.Num() == ThingCount && ++RefreshesSinceLinks < BldLinksAnyway)
	{
		ScanThings(Snapshot, RefreshStart);
		return;
	}
	LinkSignature = NewLinks;
	RefreshesSinceLinks = 0;
	++Stats.LinkScans;
	ScanLinks.Init(-1, ThingCount);
	TSet<uint64> LinkCells;
	TSet<uint64> PowerCells;  // every cell of a built building with a power part: cables run up to them
	for (const colony::ThingView& View : Snapshot.things)
	{
		const FDefLook* Look = View.category == colony::ThingCategory::Building ? LookOfDef(View.def) : nullptr;
		if (Look && (Look->bLink || Look->bDoor || Look->bJoinsWalls))
		{
			LinkCells.Add(BldCellKey(FMath::FloorToInt32(View.x), FMath::FloorToInt32(View.y), View.level));
		}
		if (Look && Look->bPowered && View.stage == colony::ConstructionStage::Built)
		{
			const int32 MinX = FMath::RoundToInt32(View.x - static_cast<float>(View.sizeX) * 0.5f);
			const int32 MinY = FMath::RoundToInt32(View.y - static_cast<float>(View.sizeY) * 0.5f);
			for (int32 CellY = MinY; CellY < MinY + View.sizeY; ++CellY)
			{
				for (int32 CellX = MinX; CellX < MinX + View.sizeX; ++CellX)
				{
					PowerCells.Add(BldCellKey(CellX, CellY, View.level));
				}
			}
		}
	}
	const auto Joins = [&Map, &LinkCells](int32 X, int32 Y, int32 Level)
	{
		const colony::CellPos Cell{X, Y, Level};
		return Map.inBounds(Cell) && (LinkCells.Contains(BldCellKey(X, Y, Level)) || Map.terrain(Cell) == colony::Terrain::Rock);
	};
	for (int32 I = 0; I < ThingCount; ++I)
	{
		const colony::ThingView& View = Snapshot.things[static_cast<size_t>(I)];
		const FDefLook* Look = View.category == colony::ThingCategory::Building ? LookOfDef(View.def) : nullptr;
		if (Look && (Look->bLink || Look->bWallFitting || Look->bOwnWall))
		{
			const int32 X = FMath::FloorToInt32(View.x);
			const int32 Y = FMath::FloorToInt32(View.y);
			int32 Bits = (Joins(X, Y + 1, View.level) ? 1 : 0) | (Joins(X + 1, Y, View.level) ? 2 : 0) |
				(Joins(X, Y - 1, View.level) ? 4 : 0) | (Joins(X - 1, Y, View.level) ? 8 : 0);
			// A wall corner to corner with another (and neither side between them a wall): a diagonal arm to it, so a
			// diagonal row of walls is drawn as one smooth slanted wall instead of steps.
			const auto Corner = [&](int32 DX, int32 DY, int32 Bit, int32 SideX, int32 SideY)
			{
				if (!(Bits & SideX) && !(Bits & SideY) && LinkCells.Contains(BldCellKey(X + DX, Y + DY, View.level)))
				{
					Bits |= Bit;
				}
			};
			Corner(1, 1, BldLinkNE, 2, 1);
			Corner(1, -1, BldLinkSE, 2, 4);
			Corner(-1, -1, BldLinkSW, 8, 4);
			Corner(-1, 1, BldLinkNW, 8, 1);
			ScanLinks[I] = static_cast<int16>(Bits);
		}
		else if (Look && Look->bCable && View.stage == colony::ConstructionStage::Built)
		{
			// A cable runs to the powered buildings (and other cables) on its four sides, as the sim's nets join them.
			const int32 X = FMath::FloorToInt32(View.x);
			const int32 Y = FMath::FloorToInt32(View.y);
			const auto Wired = [&PowerCells, &View](int32 CellX, int32 CellY) { return PowerCells.Contains(BldCellKey(CellX, CellY, View.level)); };
			ScanLinks[I] = static_cast<int16>((Wired(X, Y + 1) ? 1 : 0) | (Wired(X + 1, Y) ? 2 : 0) | (Wired(X, Y - 1) ? 4 : 0) | (Wired(X - 1, Y) ? 8 : 0));
		}
	}
	// Finished walls drawn from a photoreal kit (docs/design/wall-kits.md): which cells they stand in, then what is beside
	// each (another kit wall it runs on into, or something else it stops against).
	{
		UWallKitSubsystem* KitSub = GetWorld() ? GetWorld()->GetSubsystem<UWallKitSubsystem>() : nullptr;
		TMap<uint32, FKitWall> Kits;
		TMap<uint64, uint32> KitCells;
		for (int32 I = 0; KitSub && I < ThingCount; ++I)
		{
			const colony::ThingView& View = Snapshot.things[static_cast<size_t>(I)];
			const FDefLook* Look = View.category == colony::ThingCategory::Building ? LookOfDef(View.def) : nullptr;
			// A wall being built is laid from its kit too, as far as the work has got (Grown, ScanThings).
			const bool bLaid = View.stage == colony::ConstructionStage::Built || (View.stage == colony::ConstructionStage::Frame && Look && Look->bLink);
			if (!Look || !(Look->bLink || Look->bWallFitting) || !bLaid || ScanLinks[I] < 0 ||
				(ScanLinks[I] & BldLinkDiagonal) != 0 || View.toppled)
			{
				continue;
			}
			// A cooler or vent is laid as the wall beside it with its opening (sill 2/3 up, lintel 15 cm under the top).
			colony::DefId KitDef = View.def;
			colony::DefId KitStuff = View.stuff;
			if (Look->bWallFitting)
			{
				FittingWallOf(Snapshot, View, KitDef, KitStuff);
			}
			const int32 Kit = KitSub->KitFor(KitDef, KitStuff);
			if (Kit < 0)
			{
				continue;
			}
			FKitWall Wall;
			Wall.Thing = View.id;
			Wall.Kit = Kit;
			Wall.X = FMath::FloorToInt32(View.x);
			Wall.Y = FMath::FloorToInt32(View.y);
			Wall.Level = View.level;
			Wall.Def = KitDef;
			Wall.Stuff = KitStuff;
			if (Look->bWallFitting)
			{
				const FDefLook* KitLook = LookOfDef(KitDef);
				const float WallHeightM = (KitLook ? KitLook->HeightCm : 300.0f) * 0.01f;
				Wall.Sides.window.on = true;
				Wall.Sides.window.sill = WallHeightM * BldFittingSillShare;
				Wall.Sides.window.lintel = WallHeightM - BldFittingTopCm * 0.01f;
				Wall.Sides.window.halfWidth = 0.4f;
			}
			else if (View.window != colony::WindowState::None)
			{
				const colony::WindowNumbers& Numbers = BuiltSim->windows().numbers();
				Wall.Sides.window.on = true;
				Wall.Sides.window.sill = static_cast<float>(Numbers.sillDm) * 0.1f;
				Wall.Sides.window.lintel = static_cast<float>(Numbers.lintelDm) * 0.1f;
				Wall.Sides.window.halfWidth = 0.5f - BldWindowJambCm * 0.01f;
			}
			float Base = View.z;
			for (int32 Y = Wall.Y; Y <= Wall.Y + 1; ++Y)
			{
				for (int32 X = Wall.X; X <= Wall.X + 1; ++X)
				{
					Base = FMath::Min(Base, Map.groundHeight(colony::CellPos{FMath::Clamp(X, 0, Map.width() - 1), FMath::Clamp(Y, 0, Map.height() - 1), View.level}));
				}
			}
			Wall.Placed = FTransform(FVector(View.x * 100.0f, View.y * 100.0f, Base * 100.0f));
			KitCells.Add(BldCellKey(Wall.X, Wall.Y, Wall.Level), static_cast<uint32>(entt::to_integral(View.id)));
			Kits.Add(static_cast<uint32>(entt::to_integral(View.id)), Wall);
		}
		uint64 Signature = 0x6B175ULL;
		static const int32 SideDX[4] = {0, 1, 0, -1};
		static const int32 SideDY[4] = {1, 0, -1, 0};
		const auto Roofed = [&Map](int32 X, int32 Y, int32 Level) {
			const colony::CellPos Cell{X, Y, Level};
			return Map.inBounds(Cell) && Map.roof(Cell) != colony::Roof::None;
		};
		for (TPair<uint32, FKitWall>& Pair : Kits)
		{
			FKitWall& Wall = Pair.Value;
			Wall.Sides.kit = true;
			for (int32 D = 0; D < 4; ++D)
			{
				const int32 NX = Wall.X + SideDX[D];
				const int32 NY = Wall.Y + SideDY[D];
				Wall.Sides.side[D] = KitCells.Contains(BldCellKey(NX, NY, Wall.Level)) ? colony::wallkit::Side::Kit
					: (Joins(NX, NY, Wall.Level) ? colony::wallkit::Side::Other : colony::wallkit::Side::Open);
			}
			// A steel wall's sheet faces outdoors: away from the roofed side; with a roof on neither side or both, south
			// and west (towards where the overseer camera usually looks from).
			Wall.OutsideX = Roofed(Wall.X, Wall.Y - 1, Wall.Level) && !Roofed(Wall.X, Wall.Y + 1, Wall.Level) ? 1 : -1;
			Wall.OutsideY = Roofed(Wall.X - 1, Wall.Y, Wall.Level) && !Roofed(Wall.X + 1, Wall.Y, Wall.Level) ? 1 : -1;
			uint64 H = BldCombine(static_cast<uint64>(Pair.Key), static_cast<uint64>(Wall.Kit) * 977ULL + static_cast<uint64>(Wall.Level));
			H = BldCombine(H, static_cast<uint64>(Wall.X) * 100003ULL + static_cast<uint64>(Wall.Y));
			for (int32 D = 0; D < 4; ++D)
			{
				H = BldCombine(H, static_cast<uint64>(Wall.Sides.side[D]) + 7ULL * static_cast<uint64>(D));
			}
			H = BldCombine(H, (Wall.Sides.window.on ? 1ULL : 0ULL) + (Wall.OutsideX > 0 ? 2ULL : 0ULL) + (Wall.OutsideY > 0 ? 4ULL : 0ULL));
			H = BldCombine(H, static_cast<uint64>(FMath::RoundToInt32(static_cast<float>(Wall.Placed.GetLocation().Z))));
			H = BldCombine(H, static_cast<uint64>(FMath::RoundToInt32(Wall.Sides.window.sill * 100.0f)) * 1009ULL + Wall.Stuff.value);
			const FKitWall* Before = KitWalls.Find(Pair.Key);
			Wall.Grown = Before ? Before->Grown : 1.0f;  // ScanThings brings it up to date
			Wall.PlaceSignature = H;
			Wall.Signature = BldCombine(H, static_cast<uint64>(FMath::RoundToInt32(Wall.Grown * 1000.0f)));
			Signature += Wall.Signature;
		}
		KitWalls = MoveTemp(Kits);
		KitWallsSignature = Signature;
	}
	ScanThings(Snapshot, RefreshStart);
}

float UBuildingSubsystem::LampOf(const colony::ThingView& View) const
{
	const FDefLook* Look = LookOfDef(View.def);
	if (!Look || !BuiltSimIsShown())
	{
		return LampShared::Auto;
	}
	if (!Look->bLamp)
	{
		// Shot to pieces, a machine's lamps are too.
		return Look->bPowered && View.maxHitPoints > 0 && View.hitPoints * 4 < View.maxHitPoints ? LampShared::Broken : LampShared::Auto;
	}
	const colony::Map& Map = BuiltSim->map();
	const colony::CellPos Cell{FMath::FloorToInt32(View.x), FMath::FloorToInt32(View.y), View.level};
	const bool bRoofed = Map.inBounds(Cell) && Map.roof(Cell) != colony::Roof::None;
	return LampShared::StateOf(LitLamps.Contains(static_cast<uint32>(entt::to_integral(View.id))), bRoofed, BldDamageOf(View));
}

void UBuildingSubsystem::ScanThings(const colony::Snapshot& Snapshot, double RefreshStart)
{
	const colony::Map& Map = BuiltSim->map();
	int32 Built = 0, Frames = 0, Blueprints = 0, Items = 0, Doors = 0;
	HoledWalls.Reset();
	LitLamps.Reset();
	for (const colony::LightSource& Light : BuiltSim->lights().sources())
	{
		if (Light.building != colony::kNoEntity)  // a lamp in a ceiling tile is no building
		{
			LitLamps.Add(static_cast<uint32>(entt::to_integral(Light.building)));
		}
	}
	for (int32 I = 0; I < static_cast<int32>(Snapshot.things.size()); ++I)
	{
		const colony::ThingView& View = Snapshot.things[static_cast<size_t>(I)];
		if (View.category == colony::ThingCategory::Pawn)
		{
			continue;
		}
		if (IsHiddenThing(View.id))
		{
			continue;
		}
		const bool bCut = IsCut(View.id, View.x, View.y, View.level);
		const FDefLook* Look = LookOfDef(View.def);
		const int32 CX = BldChunkOf(View.x);
		const int32 CY = BldChunkOf(View.y);
		if (!Look || Look->bDrawnElsewhere || (Look->bBuiltElsewhere && View.stage == colony::ConstructionStage::Built) || CX < 0 || CY < 0 || CX >= ChunksX || CY >= ChunksY || View.level < 0 || View.level >= colony::Map::kAllLevels)
		{
			continue;
		}
		uint64 H = BldCombine(static_cast<uint64>(static_cast<uint32>(View.id)), View.def.value);
		H = BldCombine(H, static_cast<uint64>(FMath::RoundToInt32(View.x * 4.0f)) * 100003ULL + static_cast<uint64>(FMath::RoundToInt32(View.y * 4.0f)));
		// Its height too: levelled ground (docs/design/levelling.md) moves what stands on it.
		H = BldCombine(H, static_cast<uint64>(static_cast<int64>(FMath::RoundToInt32(View.z * 100.0f))));
		if (View.category == colony::ThingCategory::Item)
		{
			H = BldCombine(H, static_cast<uint64>(BldPieces(Look->MaxPieces, Look->StackLimit, View.stackCount)));
			++Items;
		}
		else
		{
			H = BldCombine(H, static_cast<uint64>(View.stage) * 16ULL + static_cast<uint64>(View.rotation));
			H = BldCombine(H, View.stuff.valid() ? View.stuff.value + 1ULL : 0ULL);
			switch (View.stage)
			{
				case colony::ConstructionStage::Built:
					++Built;
					H = BldCombine(H, 0xDA3AULL + static_cast<uint64>(BldDamageOf(View) * 8.0f));
					H = BldCombine(H, static_cast<uint64>(LampOf(View)));
					if (View.toppled)
					{
						H = BldCombine(H, 0x70991EULL + View.toppledAt);  // knocked over (solids.md)
					}
					break;
				case colony::ConstructionStage::Frame:
					++Frames;
					break;
				case colony::ConstructionStage::Blueprint:
					++Blueprints;
					break;
			}
			if (View.stage == colony::ConstructionStage::Frame || View.takenDown > 0.0f)
			{
				const colony::stages::Look Site = BldSiteLook(View);
				if (!KitWalls.Contains(static_cast<uint32>(entt::to_integral(View.id))))
				{
					H = BldCombine(H, 0x5173ULL + static_cast<uint64>(FMath::RoundToInt32(Site.frame * 100.0f)) * 1000ULL + static_cast<uint64>(FMath::RoundToInt32(Site.cover * 100.0f)));
				}
				H = BldCombine(H, static_cast<uint64>(Site.stage) + (BldTakingDown(View) ? 8ULL : 0ULL));
			}
			if (Look->bLink)
			{
				// A kit wall is laid as far as its work has got, and whole again when it is done (or left standing after all).
				if (FKitWall* Kit = KitWalls.Find(static_cast<uint32>(entt::to_integral(View.id))))
				{
					const float Grown = View.stage == colony::ConstructionStage::Frame || BldTakingDown(View) ? colony::stages::stepped(WorkShown(View)) : 1.0f;
					if (Grown != Kit->Grown)
					{
						KitWallsSignature -= Kit->Signature;
						Kit->Grown = Grown;
						Kit->Signature = BldCombine(Kit->PlaceSignature, static_cast<uint64>(FMath::RoundToInt32(Grown * 1000.0f)));
						KitWallsSignature += Kit->Signature;
					}
				}
			}
			if (Look->bDoor && View.stage == colony::ConstructionStage::Built)
			{
				++Doors;
				H = BldCombine(H, BldDoorAlongY(Map, View) ? 1ULL : 2ULL);
			}
			else if (BldOverBuilding(Map, View))
			{
				H = BldCombine(H, BldDoorAlongY(Map, View) ? 0x0E51ULL : 0x0E52ULL);
			}
			if (ScanLinks[I] >= 0)
			{
				H = BldCombine(H, 0x11C0ULL + static_cast<uint64>(ScanLinks[I]));
				if (View.stage == colony::ConstructionStage::Built && Look->bLink && View.holeCount > 0 && View.window == colony::WindowState::None)
				{
					// Hits showing in it (docs/design/wall-holes.md): UWallHoleSubsystem draws it from its pieces.
					FHoleWall Wall;
					Wall.Thing = View.id;
					Wall.Index = I;
					Wall.Link = ScanLinks[I];
					Wall.Window = static_cast<int32>(View.window);
					Wall.Def = View.def;
					Wall.Stuff = View.stuff;
					Wall.Level = View.level;
					const int32 CellX = FMath::FloorToInt32(View.x);
					const int32 CellY = FMath::FloorToInt32(View.y);
					float Base = View.z;
					for (int32 Y = CellY; Y <= CellY + 1; ++Y)
					{
						for (int32 X = CellX; X <= CellX + 1; ++X)
						{
							Base = FMath::Min(Base, Map.groundHeight(colony::CellPos{FMath::Clamp(X, 0, Map.width() - 1), FMath::Clamp(Y, 0, Map.height() - 1), View.level}));
						}
					}
					Wall.Placed = FTransform(FVector(View.x * 100.0f, View.y * 100.0f, Base * 100.0f));
					HoledWalls.Add(static_cast<uint32>(entt::to_integral(View.id)), Wall);
				}
				if (HoleDrawn.Contains(static_cast<uint32>(entt::to_integral(View.id))))
				{
					H = BldCombine(H, 0x401EULL);
				}
			}
			if (View.window != colony::WindowState::None)
			{
				H = BldCombine(H, 0x3D1AULL + static_cast<uint64>(View.window));
			}
			if (Look->bWallFitting && View.hitPoints <= 0 && View.maxHitPoints > 0)
			{
				H = BldCombine(H, 0x401EULL);  // beaten to a hole
			}
		}
		if (bCut)
		{
			continue;  // off to look inside; its holes and its kit are still known
		}
		const int32 Chunk = ChunkIndex(View.level, CX, CY);
		ScanSignatures[Chunk] += H;
		ScanLists[Chunk].Add(I);
	}
	Stats.Built = Built;
	Stats.Frames = Frames;
	Stats.Blueprints = Blueprints;
	Stats.Items = Items;
	Stats.Doors = Doors;

	bool bRebuilt = false;
	for (int32 Level = 0; Level < colony::Map::kAllLevels; ++Level)
	{
		for (int32 CY = 0; CY < ChunksY; ++CY)
		{
			for (int32 CX = 0; CX < ChunksX; ++CX)
			{
				const int32 Chunk = ChunkIndex(Level, CX, CY);
				if (ScanSignatures[Chunk] != Chunks[Chunk].Signature)
				{
					RebuildChunk(Level, CX, CY, ScanLists[Chunk], Snapshot);
					Chunks[Chunk].Signature = ScanSignatures[Chunk];
					bRebuilt = true;
				}
			}
		}
	}
	// A rebuilt chunk may have new components, which start shown.
	ApplyCut(bRebuilt);
	const double Ms = (FPlatformTime::Seconds() - RefreshStart) * 1000.0;
	++Stats.Refreshes;
	Stats.RefreshMs += Ms;
	Stats.SlowestRefreshMs = FMath::Max(Stats.SlowestRefreshMs, Ms);
}

void UBuildingSubsystem::ApplyCut(bool bForce)
{
	const int32 Top = ULevelsSubsystem::TopShownLevel(GetWorld());
	const int32 Low = !FollowsLooks() ? -1 : ULevelsSubsystem::LowWallsLevel(GetWorld());
	if (!bForce && Top == ShownTop && Low == ShownLow)
	{
		return;
	}
	ShownTop = Top;
	ShownLow = Low;
	for (int32 Index = 0; Index < Chunks.Num(); ++Index)
	{
		const bool bLowLevel = LevelOfChunk(Index) == Low;
		for (TPair<int32, UInstancedStaticMeshComponent*>& Pair : Chunks[Index].Components)
		{
			// The low storey's walls are drawn by URoomViewSubsystem; their blueprints (see-through) stay.
			const bool bMoving = Pair.Key >= BldMovingKeyBase;
			const bool bGhost = !bMoving && Pair.Key % BldVariants == BldGhost;
			const int32 KeyDef = bMoving ? (Pair.Key - BldMovingKeyBase) / BldMaxMovingParts
				: (Looks.IsValidIndex(Pair.Key / BldVariants) ? Looks[Pair.Key / BldVariants].DefValue : -1);
			const bool bLowWall = bLowLevel && !bGhost && KeyDef >= 0 && IsLowWithWalls(colony::DefId{static_cast<uint32>(KeyDef)});
			const bool bShow = ULevelsSubsystem::IsLevelUnderCut(LevelOfChunk(Index), Top) && !bLowWall;
			if (Pair.Value && Pair.Value->IsVisible() != bShow)
			{
				Pair.Value->SetVisibility(bShow);
			}
		}
	}
}

void UBuildingSubsystem::RebuildChunk(int32 Level, int32 ChunkX, int32 ChunkY, const TArray<int32>& ThingIndexes, const colony::Snapshot& Snapshot)
{
	const double Start = FPlatformTime::Seconds();
	FChunk& Chunk = Chunks[ChunkIndex(Level, ChunkX, ChunkY)];
	const colony::Map& Map = BuiltSim->map();

	TMap<int32, FBldBatch> Batches;
	struct FPendingDoor
	{
		uint32 Id;
		int32 Key;
		int32 Index;
		FTransform Base;
		FVector Direction;
		float SlideCm;
		bool bHinged;
		float HingeCm;
		float HingeYCm = 0.0f;
		float TiltCm = 0.0f;
		bool bLift = false;
		float GatherCm = 0.0f;
		colony::CellPos Cell;
	};
	TArray<FPendingDoor> Pending;
	struct FPendingRotor
	{
		uint32 Id;
		int32 Key;
		int32 Index;
		FTransform Base;
		FVector Axis;
		float MaxRpm;
		float FullWatts;
	};
	TArray<FPendingRotor> PendingRotors;
	struct FPendingFall
	{
		uint32 Id;
		int32 Key;
		int32 Index;
		FTransform Base;
		FVector Pivot;
		FVector2D Way;
		float Angle;
		uint64 FellAt;
	};
	TArray<FPendingFall> PendingFalls;
	struct FPendingMoving
	{
		colony::Entity Thing;
		int32 DefValue;
		int32 Part;
		int32 Key;
		int32 Index;
		FTransform Base;
	};
	TArray<FPendingMoving> PendingMoving;
	int32 KitLaidHere = 0;  // finished walls this chunk leaves to the photoreal kit layer

	const auto Add = [&Batches](int32 Look, int32 Variant, UStaticMesh* Mesh, bool bGhost, bool bItem, bool bShadow, const FTransform& Transform, float Damage = 0.0f, float Lamp = LampShared::Auto) -> int32
	{
		FBldBatch& Batch = Batches.FindOrAdd(Look * BldVariants + Variant);
		Batch.Mesh = Mesh;
		Batch.bGhost = bGhost;
		Batch.bItem = bItem;
		Batch.bShadow = bShadow;
		Batch.Damage.Add(Damage);
		Batch.Lamp.Add(Lamp);
		return Batch.Transforms.Add(Transform);
	};

	for (const int32 ThingIndex : ThingIndexes)
	{
		const colony::ThingView& View = Snapshot.things[static_cast<size_t>(ThingIndex)];
		const FDefLook* DefLook = LookOfDef(View.def);
		if (!DefLook)
		{
			continue;
		}
		if (View.category == colony::ThingCategory::Item)
		{
			const int32 ItemLook = GetLook(View.def, colony::DefId());
			if (ItemLook < 0 || !Looks[ItemLook].Fixed)
			{
				continue;
			}
			UStaticMesh* Mesh = Looks[ItemLook].Fixed;
			// On a shelf, rack or fridge slot (docs/design/storage-buildings.md): one model of the stack at the building's
			// Slot socket, scaled down to fit the slot's box, turned with the building.
			if (View.storeOn != colony::kNoEntity)
			{
				const colony::ThingView* Store = Snapshot.find(View.storeOn);
				const colony::Def* StoreDef = Store ? &BuiltSim->defs().get(Store->def) : nullptr;
				if (StoreDef && StoreDef->count("visual.storeSlots") > View.storeSlot)
				{
					const std::string SlotPath = "visual.storeSlots." + std::to_string(View.storeSlot);
					const FVector At(StoreDef->number((SlotPath + ".at.0").c_str(), 0.0) * 100.0, StoreDef->number((SlotPath + ".at.1").c_str(), 0.0) * 100.0,
						StoreDef->number((SlotPath + ".at.2").c_str(), 0.0) * 100.0);
					const FVector Box(StoreDef->number((SlotPath + ".size.0").c_str(), 0.4) * 100.0, StoreDef->number((SlotPath + ".size.1").c_str(), 0.4) * 100.0,
						StoreDef->number((SlotPath + ".size.2").c_str(), 0.4) * 100.0);
					// A slot with a pose (racks) turns the thing by its own box: rifles stand, blades hang.
					const colony::StorePose Pose = colony::storePoseOf(StoreDef->text((SlotPath + ".pose").c_str()));
					if (Pose != colony::StorePose::None)
					{
						const FBox MeshBox = Mesh->GetBoundingBox();
						const colony::StorePlace Held = colony::storePlace(Pose,
							{static_cast<float>(MeshBox.Min.X), static_cast<float>(MeshBox.Min.Y), static_cast<float>(MeshBox.Min.Z)},
							{static_cast<float>(MeshBox.Max.X), static_cast<float>(MeshBox.Max.Y), static_cast<float>(MeshBox.Max.Z)},
							{static_cast<float>(Box.X), static_cast<float>(Box.Y), static_cast<float>(Box.Z)});
						const auto AxisOf = [](const std::array<float, 3>& A) { return FVector(A[0], A[1], A[2]); };
						const FMatrix Turn(AxisOf(Held.axes[0]), AxisOf(Held.axes[1]), AxisOf(Held.axes[2]), FVector::ZeroVector);
						const FTransform InStore(Turn.ToQuat(), At + AxisOf(Held.at), FVector(Held.scale));
						const FTransform StoreTurn(FRotator(0.0, BldYawOf(Store->rotation), 0.0), FVector(Store->x * 100.0f, Store->y * 100.0f, Store->z * 100.0f));
						Add(ItemLook, BldFixed, Mesh, false, true, false, InStore * StoreTurn);
						continue;
					}
					const FVector MeshSize = Mesh->GetBoundingBox().GetSize();
					float Fit = 1.0f;
					for (int32 Axis = 0; Axis < 3; ++Axis)
					{
						if (MeshSize[Axis] > 1.0)
						{
							Fit = FMath::Min(Fit, static_cast<float>(Box[Axis] / MeshSize[Axis]));
						}
					}
					const FTransform StoreAt(FRotator(0.0, BldYawOf(Store->rotation), 0.0), FVector(Store->x * 100.0f, Store->y * 100.0f, Store->z * 100.0f));
					const FVector Location = StoreAt.TransformPosition(At);
					Add(ItemLook, BldFixed, Mesh, false, true, false,
						FTransform(FRotator(0.0, BldYawOf(Store->rotation), 0.0), Location, FVector(FMath::Max(Fit, 0.05f))));
					continue;
				}
			}
			TArray<FTransform> Laid;
			LayItem(View, Laid);
			for (const FTransform& At : Laid)
			{
				Add(ItemLook, BldFixed, Mesh, false, true, false, At);
			}
			continue;
		}

		// A building, a blueprint or a frame: standing on the lowest ground under its footprint, so a slope never leaves a gap
		// (upstairs, on the floor 3 m a level above that ground).
		const int32 OriginX = FMath::RoundToInt32(View.x - static_cast<float>(View.sizeX) * 0.5f);
		const int32 OriginY = FMath::RoundToInt32(View.y - static_cast<float>(View.sizeY) * 0.5f);
		float Base = View.z;
		for (int32 Y = OriginY; Y <= OriginY + View.sizeY && !DefLook->bDeck; ++Y)
		{
			for (int32 X = OriginX; X <= OriginX + View.sizeX; ++X)
			{
				Base = FMath::Min(Base, Map.groundHeight(colony::CellPos{FMath::Clamp(X, 0, Map.width() - 1), FMath::Clamp(Y, 0, Map.height() - 1), Level}));
			}
		}
		if (Level == 0 && !DefLook->bDeck)
		{
			// On a finished pavement (docs/design/roads.md): stands on its top, a kerb over the ground.
			Base += BuiltSim->roads().raiseAt(colony::CellPos{FMath::FloorToInt32(View.x), FMath::FloorToInt32(View.y), 0});
		}
		const bool bDoorBuilt = DefLook->bDoor && View.stage == colony::ConstructionStage::Built;
		const bool bOverBuilding = BldOverBuilding(Map, View);
		const int32 ScanLink = ScanLinks.IsValidIndex(ThingIndex) ? ScanLinks[ThingIndex] : -1;
		// A wall fitting keeps its own facing; its neighbour bits are for the wall drawn through its cell.
		const int32 Link = DefLook->bWallFitting || DefLook->bOwnWall ? -1 : ScanLink;
		// A linked building's arms point at its neighbours on the map, so it is never turned. A door's plan over a wall
		// lines up with the wall as the finished door will.
		// (A kit door with an outside that faces where the sim says, visual.turnEastWest, keeps it.)
		const bool bDoorKeepsSide = DefLook->bDoor && DefLook->LeafMesh && DefLook->bTurnEastWest;
		const float Yaw = !bDoorKeepsSide && (bDoorBuilt || (DefLook->bDoor && bOverBuilding)) ? (BldDoorAlongY(Map, View) ? 90.0f : 0.0f)
																		  : (Link >= 0 ? 0.0f : BldYawOf(View.rotation, DefLook->bTurnEastWest));
		FVector Location(View.x * 100.0f, View.y * 100.0f, Base * 100.0f);
		// A finished wall's window (docs/design/windows.md); plans and frames are drawn whole.
		const int32 Window = View.stage == colony::ConstructionStage::Built ? static_cast<int32>(View.window) : 0;
		const bool bKitWall = View.stage != colony::ConstructionStage::Blueprint && Link >= 0 && KitWalls.Contains(static_cast<uint32>(entt::to_integral(View.id)));
		if (bKitWall && Window == 0)
		{
			++KitLaidHere;  // all of it is laid by UWallKitSubsystem (counted as drawn: one instance in the stats)
			if (View.stage == colony::ConstructionStage::Frame)
			{
				const int32 WholeId = GetLook(View.def, View.stuff, Link, 0, false);
				if (WholeId >= 0 && Looks[WholeId].All)
				{
					Add(WholeId, BldGhost, Looks[WholeId].All, true, false, false,
						FTransform(FRotator(0.0, Yaw, 0.0), Location, FVector(BldFrameGhostGrow, BldFrameGhostGrow, BldFrameGhostLift)));
				}
			}
			continue;
		}
		const int32 LookId = GetLook(View.def, View.stuff, Link, Window, bKitWall);
		if (LookId < 0)
		{
			continue;
		}
		const FLook Look = Looks[LookId];
		FTransform Placed(FRotator(0.0, Yaw, 0.0), Location);
		if (DefLook->bConform && (Level == 0 || Level == colony::Map::kSkyLevel))
		{
			// Sandbags and the like lean with the slope (docs/design/earthworks.md): the plane through the footprint's four
			// outer corners, centred at their mean height.
			const auto H = [&Map, Level](int32 X, int32 Y) {
				return Map.groundHeight(colony::CellPos{FMath::Clamp(X, 0, Map.width() - 1), FMath::Clamp(Y, 0, Map.height() - 1), Level});
			};
			const int32 X0 = OriginX;
			const int32 X1 = OriginX + View.sizeX;
			const int32 Y0 = OriginY;
			const int32 Y1 = OriginY + View.sizeY;
			const float H00 = H(X0, Y0);
			const float H10 = H(X1, Y0);
			const float H01 = H(X0, Y1);
			const float H11 = H(X1, Y1);
			const float SlopeX = ((H10 + H11) - (H00 + H01)) * 0.5f / FMath::Max(static_cast<float>(View.sizeX), 1.0f);
			const float SlopeY = ((H01 + H11) - (H00 + H10)) * 0.5f / FMath::Max(static_cast<float>(View.sizeY), 1.0f);
			const FVector Up = FVector(-SlopeX, -SlopeY, 1.0).GetSafeNormal();
			const FVector Forward = FRotator(0.0, Yaw, 0.0).RotateVector(FVector::XAxisVector);
			Location.Z = (H00 + H10 + H01 + H11) * 25.0f;
			Placed = FTransform(FRotationMatrix::MakeFromZX(Up, Forward).Rotator(), Location);
		}
		if (DefLook->bCable && DefLook->CableArmMesh && !DefLook->ArtMesh && View.stage == colony::ConstructionStage::Built)
		{
			// It lies on the ground, also where that falls away beside a raised building.
			const FQuat Lie = Placed.GetRotation() * FRotator(0.0, Yaw, 0.0).Quaternion().Inverse();
			// The ribbed conduit (sneed 2026-12-15): a modelled run to each side it joins (both ways along x when it joins
			// nothing), and the coupling in the middle. One look for every pattern, so a chunk keeps two batches.
			const int32 ArtLook = GetLook(View.def, View.stuff, -1, 0);
			const int32 Bits = Link > 0 ? (Link & 15) : (2 | 8);
			const float Yaws[4] = {90.0f, 0.0f, -90.0f, 180.0f};  // bits 1 north (+y), 2 east (+x), 4 south, 8 west
			for (int32 B = 0; B < 4 && ArtLook >= 0; ++B)
			{
				if (Bits & (1 << B))
				{
					Add(ArtLook, BldCableArm, DefLook->CableArmMesh, false, false, false, FTransform(Lie * FRotator(0.0, Yaws[B], 0.0).Quaternion(), Location), BldDamageOf(View));
				}
			}
			if (ArtLook >= 0)
			{
				Add(ArtLook, BldCableHub, DefLook->CableHubMesh, false, false, false, Placed, BldDamageOf(View));
			}
			continue;
		}
		if (DefLook->bWallFitting && View.stage != colony::ConstructionStage::Blueprint)
		{
			// The wall through a cooler's or vent's cell, with the opening it fills (sneed 2026-12-15: "it should work like a
			// window"), in the material of the wall beside it. Beaten to a hole, only the wall with its opening is left until a
			// builder repairs it.
			colony::DefId WallDef;
			colony::DefId WallStuff;
			FittingWallOf(Snapshot, View, WallDef, WallStuff);
			const int32 WallLookId = KitWalls.Contains(static_cast<uint32>(entt::to_integral(View.id))) ? -1  // the wall kit lays it
				: GetLook(WallDef, WallStuff, FMath::Max(ScanLink, 0), 3);
			if (WallLookId >= 0 && Looks[WallLookId].Fixed)
			{
				Add(WallLookId, BldFixed, Looks[WallLookId].Fixed, false, false, true, FTransform(Location), BldDamageOf(View));
			}
			if (View.stage == colony::ConstructionStage::Built && View.hitPoints <= 0 && View.maxHitPoints > 0)
			{
				continue;
			}
		}
		if (DefLook->bRoofFitting)
		{
			// On a pitched roof (a solar panel, a tank, an aerial): it stands on the slope over its middle, and what lies on
			// the sheet leans with it (docs/design/preset-buildings.md).
			const colony::PitchedRoofs& Roofs = BuiltSim->pitchedRoofs();
			const float Over = Roofs.surfaceAt(View.x, View.y, Level);
			Location.Z += Over * 100.0f;
			Placed.SetLocation(Location);
			if (!DefLook->bRoofUpright)
			{
				const float Reach = 0.3f;
				const float LeanX = (Roofs.surfaceAt(View.x + Reach, View.y, Level) - Roofs.surfaceAt(View.x - Reach, View.y, Level)) / (2.0f * Reach);
				const float LeanY = (Roofs.surfaceAt(View.x, View.y + Reach, Level) - Roofs.surfaceAt(View.x, View.y - Reach, Level)) / (2.0f * Reach);
				const FQuat Lean = FQuat::FindBetweenNormals(FVector::UpVector, FVector(-LeanX, -LeanY, 1.0).GetSafeNormal());
				Placed.SetRotation(Lean * Placed.GetRotation());
			}
		}
		if (View.stage != colony::ConstructionStage::Built && (Level == 0 || Level == colony::Map::kSkyLevel) && BuiltSim->defs().get(View.def).flag("building.floorPlan"))
		{
			// A floor's plan lies just over the highest corner of its cell: drawn at the lowest one, its thin slab sat in the
			// ground and flickered against it, cell by cell (sneed 2026-12-03, floors planned on levelled earth). The slab's
			// top is 2.5 cm under its origin.
			float Top = Base;
			for (int32 Y = OriginY; Y <= OriginY + View.sizeY; ++Y)
			{
				for (int32 X = OriginX; X <= OriginX + View.sizeX; ++X)
				{
					Top = FMath::Max(Top, Map.groundHeight(colony::CellPos{FMath::Clamp(X, 0, Map.width() - 1), FMath::Clamp(Y, 0, Map.height() - 1), Level}));
				}
			}
			Placed.SetLocation(FVector(Location.X, Location.Y, Top * 100.0f + 2.5f + 3.0f));
		}
		// Being taken apart: drawn as a site again (a kit wall's window keeps its frame till the end).
		const colony::ConstructionStage DrawnStage = BldTakingDown(View) && !bKitWall ? colony::ConstructionStage::Frame : View.stage;
		switch (DrawnStage)
		{
			case colony::ConstructionStage::Built:
			{
				// Knocked over (docs/design/solids.md): every piece of it turned about the ground edge it fell over, falling for a
				// moment after it went (AnimateFalls), then lying as the sim has its shape.
				FTransform Standing = FTransform::Identity;
				FVector FallPivot = FVector::ZeroVector;
				float FallAngle = 0.0f;
				float FallShare = 1.0f;
				if (View.toppled)
				{
					FallPivot = FVector((View.x + View.toppleNx * View.toppleEdge) * 100.0f, (View.y + View.toppleNy * View.toppleEdge) * 100.0f, Base * 100.0f);
					FallAngle = FMath::Atan2(View.toppleS, View.toppleC);
					const uint64 StepNow = static_cast<uint64>(FMath::Max<int64>(Snapshot.steps, 0));
					const float Since = static_cast<float>(StepNow >= View.toppledAt ? StepNow - View.toppledAt : 0) /
						static_cast<float>(colony::kStepsPerRealSecondAt1x);
					FallShare = BldFallShare(Since);
					Standing = Placed;
					Placed = Placed * BldFallTurn(FallPivot, FVector2D(View.toppleNx, View.toppleNy), FallAngle * FallShare);
				}
				// A model drawn bigger than its footprint (defs visual.scale: the war-cluster buildings, briefed at 2 m).
				FTransform ArtPlaced = Placed;
				if (Look.Fixed && Look.Fixed == DefLook->ArtMesh && DefLook->ArtScale != 1.0f)
				{
					ArtPlaced.SetScale3D(Placed.GetScale3D() * DefLook->ArtScale);
				}
				if (Look.bArt && (DefLook->ArtYaw != 0.0f || !DefLook->ArtAtCm.IsNearlyZero()))
				{
					ArtPlaced = FTransform(FRotator(0.0, DefLook->ArtYaw, 0.0), DefLook->ArtAtCm) * ArtPlaced;
				}
				if (Look.Fixed && !(Link >= 0 && HoleDrawn.Contains(static_cast<uint32>(entt::to_integral(View.id)))))
				{
					// Cracked and grimy as it loses hit points (the materials' damage look, -run=WetLook).
					const int32 FixedIndex = Add(LookId, BldFixed, Look.Fixed, false, false, true, ArtPlaced, BldDamageOf(View), LampOf(View));
					if (View.toppled && FallShare < 1.0f)
					{
						// Still falling: its standing transform, for AnimateFalls to turn.
						FTransform StandArt = Standing;
						if (Look.Fixed == DefLook->ArtMesh && DefLook->ArtScale != 1.0f)
						{
							StandArt.SetScale3D(Standing.GetScale3D() * DefLook->ArtScale);
						}
						if (Look.bArt && (DefLook->ArtYaw != 0.0f || !DefLook->ArtAtCm.IsNearlyZero()))
						{
							StandArt = FTransform(FRotator(0.0, DefLook->ArtYaw, 0.0), DefLook->ArtAtCm) * StandArt;
						}
						PendingFalls.Add({static_cast<uint32>(View.id), LookId * BldVariants + BldFixed, FixedIndex, StandArt, FallPivot,
							FVector2D(View.toppleNx, View.toppleNy), FallAngle, View.toppledAt});
					}
				}
				if (DefLook->bCable && DefLook->ArtMesh && Look.All && Look.All != Look.Fixed)
				{
					// A cable building with a model of its own (the power switch): the model stands on its cable runs.
					Add(LookId, BldAll, Look.All, false, false, true, Placed);
				}
				if (Look.Glass)
				{
					// No shadow, so the sun comes in through it.
					Add(LookId, BldGlass, Look.Glass, false, false, false, Placed);
				}
				else if (DefLook->GlassPartMesh && Look.Fixed == DefLook->ArtMesh && (GlassMaterial || DefLook->bOwnGlass))
				{
					// A kit piece's own glass (visual.glassMesh), in the windows' see-through glass unless it brings its own
					// (visual.glassOwn: a vat's, stained by what is in it).
					Add(LookId, BldGlass, DefLook->GlassPartMesh, false, false, false, ArtPlaced);
					if (!DefLook->bOwnGlass)
					{
						Batches.FindOrAdd(LookId * BldVariants + BldGlass).Override = GlassMaterial;
					}
				}
				if (DefLook->FootMesh && Look.Fixed == DefLook->ArtMesh && (Level == 0 || Level == colony::Map::kSkyLevel))
				{
					Add(LookId, BldFoot, DefLook->FootMesh, false, false, true, ArtPlaced, BldDamageOf(View));
				}
				if (Look.Fixed && Look.Fixed == DefLook->ArtMesh)
				{
					// The model's moving parts, each its own instance so it can move (AnimateMoving); drawn at rest until then.
					const PropAnims::FSet* Set = DefLook->AnimSet.IsEmpty() ? nullptr : PropAnims::Find(DefLook->AnimSet);
					for (int32 P = 0; P < DefLook->MovingParts.Num(); ++P)
					{
						const FMovingPart& Part = DefLook->MovingParts[P];
						const int32 Key = BldMovingKeyBase + Look.DefValue * BldMaxMovingParts + P;
						const FTransform Rest = (Set ? PropAnims::RestOf(*Set, Part.Part) : FTransform::Identity) * ArtPlaced;
						FBldBatch& Batch = Batches.FindOrAdd(Key);
						Batch.Mesh = Part.Mesh;
						Batch.bShadow = true;
						Batch.Damage.Add(0.0f);
						Batch.Lamp.Add(LampOf(View));
						const int32 Index = Batch.Transforms.Add(Rest);
						PendingMoving.Add({View.id, Look.DefValue, P, Key, Index, ArtPlaced});
					}
				}
				if (Look.Sliding)
				{
					const int32 Index = Add(LookId, BldSliding, Look.Sliding, false, false, true, Placed, BldDamageOf(View));
					Batches.FindOrAdd(LookId * BldVariants + BldSliding).Override = Look.SlidingMaterial;
					Pending.Add({static_cast<uint32>(View.id), LookId * BldVariants + BldSliding, Index, Placed,
						DefLook->bLiftDoor ? FVector::UpVector : FRotator(0.0, Yaw, 0.0).RotateVector(FVector::XAxisVector), DefLook->SlideCm,
						DefLook->bHingedDoor, DefLook->HingeCm, DefLook->HingeYCm, DefLook->TiltCm, DefLook->bLiftDoor, DefLook->GatherCm,
						colony::CellPos{FMath::FloorToInt32(View.x), FMath::FloorToInt32(View.y), View.level}});
				}
				if (DefLook->RotorMesh && Look.Fixed == DefLook->ArtMesh)
				{
					const FTransform Hub = FTransform(FQuat::Identity, DefLook->RotorAtCm) * ArtPlaced;
					const int32 Index = Add(LookId, BldRotor, DefLook->RotorMesh, false, false, true, Hub, BldDamageOf(View));
					PendingRotors.Add({static_cast<uint32>(View.id), LookId * BldVariants + BldRotor, Index, Hub,
						Placed.TransformVectorNoScale(DefLook->RotorAxis).GetSafeNormal(), DefLook->RotorRpm, DefLook->RotorFullWatts});
				}
				break;
			}
			case colony::ConstructionStage::Frame:
			{
				// The bare frame, then the finished building closing over it from the bottom up (a floor or roof across), inside
				// the ghost of the whole (docs/design/build-stages.md). The ghost stands a hair outside it: drawn on the same
				// faces, it z-fought the part-built walls and flickered (sneed 2026-12-08).
				const colony::stages::Look Site = BldSiteLook(View);
				// A door with a model of its whole frame shows that (its leaf comes last); any other door its plain shapes.
				const bool bWholeModel = !DefLook->bDoor || DefLook->LeafMesh != nullptr;
				const bool bOwnModel = bWholeModel && Look.Fixed && Look.Fixed == DefLook->ArtMesh;
				UStaticMesh* Cover = Look.bArt && Look.Fixed && bWholeModel ? Look.Fixed : Look.All;
				if (!Cover)
				{
					break;
				}
				FTransform CoverPlaced = Placed;
				if (Cover == Look.Fixed && Look.bArt)
				{
					if (bOwnModel && DefLook->ArtScale != 1.0f)
					{
						CoverPlaced.SetScale3D(Placed.GetScale3D() * DefLook->ArtScale);
					}
					if (DefLook->ArtYaw != 0.0f || !DefLook->ArtAtCm.IsNearlyZero())
					{
						CoverPlaced = FTransform(FRotator(0.0, DefLook->ArtYaw, 0.0), DefLook->ArtAtCm) * CoverPlaced;
					}
				}
				if (DefLook->FrameMesh && bOwnModel && Site.frame >= 0.4f)
				{
					Add(LookId, BldFrameArt, DefLook->FrameMesh, false, false, true, CoverPlaced);
				}
				if (Site.cover > 0.0f)
				{
					const TArray<UMaterialInterface*>& Twins = SiteMaterialsOf(Cover);
					if (Twins.IsEmpty())
					{
						// No twins of its materials here (-run=BuildLook): it rises squashed, as it always did.
						FTransform Part = CoverPlaced;
						Part.SetScale3D(CoverPlaced.GetScale3D() * FVector(1.0, 1.0, FMath::Max(BldFrameMinScale, Site.cover)));
						Add(LookId, BldAll, Cover, false, false, true, Part);
					}
					else
					{
						const FBox Bounds = Cover->GetBoundingBox().TransformBy(CoverPlaced);
						const float OriginZ = static_cast<float>(BuiltOrigin.Z);
						const bool bSlab = Bounds.GetSize().Z < 45.0 || BuiltSim->defs().get(View.def).flag("building.upperFloor");
						const float Shown = bSlab ? BuildLookShared::Across(Site.cover)
							: BuildLookShared::Up(OriginZ + static_cast<float>(Bounds.Min.Z), OriginZ + static_cast<float>(Bounds.Max.Z), Site.cover);
						Add(LookId, BldCover, Cover, false, false, true, CoverPlaced, Shown);
						Batches.FindOrAdd(LookId * BldVariants + BldCover).SiteMaterials = Twins;
					}
				}
				if (View.stage == colony::ConstructionStage::Frame)
				{
					FTransform Ghost = CoverPlaced;
					Ghost.SetScale3D(CoverPlaced.GetScale3D() * FVector(BldFrameGhostGrow, BldFrameGhostGrow, BldFrameGhostLift));
					Add(LookId, BldGhost, Cover, true, false, false, Ghost);
				}
				break;
			}
			case colony::ConstructionStage::Blueprint:
				if (Look.All)
				{
					FTransform Ghost = Placed;
					if (bOverBuilding)
					{
						Ghost.SetScale3D(FVector(BldOverBuildingGrow, BldOverBuildingGrow, BldOverBuildingLift));
					}
					Add(LookId, BldGhost, Look.All, true, false, false, Ghost);
				}
				break;
		}
	}

	// Put the new instances in the chunk's components, making components for kinds the chunk has not had yet.
	// A door keeps how far it stands open when its leaf stays as it is.
	TMap<uint32, float> OldDoors;
	for (const colony::Entity Door : Chunk.Doors)
	{
		FDoorSlot Old;
		if (DoorSlots.RemoveAndCopyValue(static_cast<uint32>(Door), Old))
		{
			OldDoors.Add(static_cast<uint32>(Door), Old.Shown);
		}
	}
	Chunk.Doors.Reset();
	for (const colony::Entity Falling : Chunk.Falling)
	{
		FallSlots.Remove(static_cast<uint32>(Falling));
	}
	Chunk.Falling.Reset();
	// A rotor keeps its angle and speed through a rebuild of its chunk, so it does not jump back.
	TMap<uint32, FRotorSlot> OldRotors;
	for (const colony::Entity Rotor : Chunk.Rotors)
	{
		FRotorSlot Old;
		if (RotorSlots.RemoveAndCopyValue(static_cast<uint32>(Rotor), Old))
		{
			OldRotors.Add(static_cast<uint32>(Rotor), Old);
		}
	}
	Chunk.Rotors.Reset();
	for (const uint64 Moving : Chunk.Moving)
	{
		MovingSlots.Remove(Moving);
	}
	Chunk.Moving.Reset();
	Stats.Instances -= Chunk.Instances;
	int32 Total = KitLaidHere;
	const bool bDiff = FIsmDiff::IsOn();
	for (TPair<int32, UInstancedStaticMeshComponent*>& Pair : Chunk.Components)
	{
		if (Pair.Value && Pair.Value->GetInstanceCount() > 0)
		{
			--Stats.Components;
			if (!bDiff || !Batches.Contains(Pair.Key))
			{
				Stats.InstancesRemoved += Pair.Value->GetInstanceCount();
				Pair.Value->ClearInstances();
				Chunk.Diffs.Remove(Pair.Key);
				Chunk.IndexedHashes.Remove(Pair.Key);
			}
		}
	}
	// Batches with a part that moves (a door's leaf, blades, a falling building): their slots know them by their place in the
	// list, so they are kept whole or filled again whole. The others change only where something changed.
	TSet<int32> Indexed;
	for (const FPendingDoor& Door : Pending)
	{
		Indexed.Add(Door.Key);
	}
	for (const FPendingRotor& Rotor : PendingRotors)
	{
		Indexed.Add(Rotor.Key);
	}
	for (const FPendingFall& Fall : PendingFalls)
	{
		Indexed.Add(Fall.Key);
	}
	for (const FPendingMoving& Moving : PendingMoving)
	{
		Indexed.Add(Moving.Key);
	}
	TSet<int32> KeptWhole;
	for (TPair<int32, FBldBatch>& Pair : Batches)
	{
		FBldBatch& Batch = Pair.Value;
		UInstancedStaticMeshComponent* Component = GetComponent(Chunk, Pair.Key, Batch.Mesh, Batch.bGhost, Batch.bItem, Batch.bShadow, Batch.Override);
		for (int32 Slot = 0; Slot < Batch.SiteMaterials.Num(); ++Slot)
		{
			if (Batch.SiteMaterials[Slot] && Component->GetMaterial(Slot) != Batch.SiteMaterials[Slot])
			{
				Component->SetMaterial(Slot, Batch.SiteMaterials[Slot]);
			}
		}
		{
			const int32 BatchDef = Pair.Key >= BldMovingKeyBase ? (Pair.Key - BldMovingKeyBase) / BldMaxMovingParts
				: (Looks.IsValidIndex(Pair.Key / BldVariants) ? Looks[Pair.Key / BldVariants].DefValue : -1);
			if (DefLooks.IsValidIndex(BatchDef) && DefLooks[BatchDef].bNoOutline)
			{
				Component->ComponentTags.AddUnique(TEXT("NoSeeThrough"));
				Component->SetRenderCustomDepth(false);
			}
			if (!Batch.bGhost && !Batch.bItem && !Batch.Override && DefLooks.IsValidIndex(BatchDef))
			{
				FinishShared::Lay(*Component, BuiltSim->defs().get(colony::DefId{static_cast<uint32>(BatchDef)}), !Batch.SiteMaterials.IsEmpty());
			}
			// See-through ghosts draw in a fixed order: floor plans under building plans (sneed 2026-12-08: a plan with
			// anything inside it flickered; overlapping see-through meshes were sorted by their bounds' distance, which
			// swapped as the camera moved). Zone tiles are under both (UOrdersSubsystem).
			if (Batch.bGhost)
			{
				Component->SetTranslucentSortPriority(DefLooks.IsValidIndex(BatchDef) && DefLooks[BatchDef].bFloorPlan ? BldFloorPlanSort : BldGhostSort);
			}
		}
		const bool bDamage = Component->NumCustomDataFloats > WetnessShared::DamageDataIndex;
		if (bDiff && !Indexed.Contains(Pair.Key))
		{
			Chunk.IndexedHashes.Remove(Pair.Key);
			const FIsmDiff::FResult Did = Chunk.Diffs.FindOrAdd(Pair.Key).Apply(*Component, Batch.Transforms, bDamage ? &Batch.Damage : nullptr, WetnessShared::DamageDataIndex,
				bDamage ? &Batch.Lamp : nullptr, LampShared::InstanceDataIndex);
			Stats.InstancesKept += Did.Kept;
			Stats.InstancesAdded += Did.Added;
			Stats.InstancesRemoved += Did.Removed;
		}
		else
		{
			const uint64 Hash = FIsmDiff::HashOf(Batch.Transforms, &Batch.Damage, &Batch.Lamp);
			const uint64* Before = Chunk.IndexedHashes.Find(Pair.Key);
			if (bDiff && Before && *Before == Hash && Component->GetInstanceCount() == Batch.Transforms.Num())
			{
				KeptWhole.Add(Pair.Key);
				Stats.InstancesKept += Batch.Transforms.Num();
			}
			else
			{
				Stats.InstancesRemoved += Component->GetInstanceCount();
				Component->ClearInstances();
				Component->AddInstances(Batch.Transforms, false, false, false);
				Stats.InstancesAdded += Batch.Transforms.Num();
				for (int32 I = 0; bDamage && I < Batch.Damage.Num(); ++I)
				{
					if (Batch.Damage[I] > 0.0f)
					{
						Component->SetCustomDataValue(I, WetnessShared::DamageDataIndex, Batch.Damage[I], false);
					}
					if (Batch.Lamp.IsValidIndex(I) && Batch.Lamp[I] != LampShared::Auto)
					{
						Component->SetCustomDataValue(I, LampShared::InstanceDataIndex, Batch.Lamp[I], false);
					}
				}
				if (bDamage && !bDiff)
				{
					Component->MarkRenderStateDirty();
				}
			}
			Chunk.Diffs.Remove(Pair.Key);
			Chunk.IndexedHashes.Add(Pair.Key, Hash);
		}
		++Stats.Components;
		Total += Batch.Transforms.Num();
	}
	for (const FPendingDoor& Door : Pending)
	{
		FDoorSlot Slot;
		Slot.Component = Chunk.Components.FindRef(Door.Key);
		Slot.Index = Door.Index;
		Slot.Base = Door.Base;
		Slot.Direction = Door.Direction;
		Slot.SlideCm = Door.SlideCm;
		Slot.bHinged = Door.bHinged;
		Slot.HingeCm = Door.HingeCm;
		Slot.HingeYCm = Door.HingeYCm;
		Slot.TiltCm = Door.TiltCm;
		Slot.bLift = Door.bLift;
		Slot.GatherCm = Door.GatherCm;
		Slot.Cell = Door.Cell;
		if (Slot.Component && Slot.Component->GetStaticMesh())
		{
			Slot.TopCm = static_cast<float>(Slot.Component->GetStaticMesh()->GetBounds().GetBox().Max.Z);
		}
		const float* Stood = KeptWhole.Contains(Door.Key) ? OldDoors.Find(Door.Id) : nullptr;
		Slot.Shown = Stood ? *Stood : 0.0f;
		DoorSlots.Add(Door.Id, Slot);
		Chunk.Doors.Add(static_cast<colony::Entity>(Door.Id));
	}
	for (const FPendingFall& Fall : PendingFalls)
	{
		FFallSlot Slot;
		Slot.Component = Chunk.Components.FindRef(Fall.Key);
		Slot.Index = Fall.Index;
		Slot.Base = Fall.Base;
		Slot.Pivot = Fall.Pivot;
		Slot.Way = Fall.Way;
		Slot.AngleRad = Fall.Angle;
		Slot.FellAt = Fall.FellAt;
		FallSlots.Add(Fall.Id, Slot);
		Chunk.Falling.Add(static_cast<colony::Entity>(Fall.Id));
	}
	for (const FPendingRotor& Rotor : PendingRotors)
	{
		FRotorSlot Slot;
		if (const FRotorSlot* Old = OldRotors.Find(Rotor.Id))
		{
			Slot.Rpm = Old->Rpm;
			Slot.AngleDeg = Old->AngleDeg;
		}
		Slot.Component = Chunk.Components.FindRef(Rotor.Key);
		Slot.Index = Rotor.Index;
		Slot.Base = Rotor.Base;
		Slot.Axis = Rotor.Axis;
		Slot.MaxRpm = Rotor.MaxRpm;
		Slot.FullWatts = Rotor.FullWatts;
		if (Slot.Component && Slot.AngleDeg != 0.0f)
		{
			FTransform Turned = Slot.Base;
			Turned.SetRotation(FQuat(Slot.Axis, FMath::DegreesToRadians(Slot.AngleDeg)) * Slot.Base.GetRotation());
			Slot.Component->UpdateInstanceTransform(Slot.Index, Turned, false, !FIsmDiff::IsOn(), true);
		}
		RotorSlots.Add(Rotor.Id, Slot);
		Chunk.Rotors.Add(static_cast<colony::Entity>(Rotor.Id));
	}
	for (const FPendingMoving& Moving : PendingMoving)
	{
		FMovingSlot Slot;
		Slot.Component = Chunk.Components.FindRef(Moving.Key);
		Slot.Index = Moving.Index;
		Slot.Base = Moving.Base;
		Slot.Thing = Moving.Thing;
		Slot.DefValue = Moving.DefValue;
		Slot.Part = Moving.Part;
		const uint64 SlotKey = (static_cast<uint64>(static_cast<uint32>(Moving.Thing)) << 8) | static_cast<uint64>(Moving.Part);
		MovingSlots.Add(SlotKey, Slot);
		Chunk.Moving.Add(SlotKey);
	}
	Chunk.Instances = Total;
	Stats.Instances += Total;
	++Stats.ChunkRebuilds;
	Stats.SlowestChunkMs = FMath::Max(Stats.SlowestChunkMs, (FPlatformTime::Seconds() - Start) * 1000.0);
}

void UBuildingSubsystem::AnimateDoors()
{
	USimSubsystem* Sim = Bridge.Get();
	if (!Sim || !Sim->GetSim() || DoorSlots.IsEmpty())
	{
		return;
	}
	const colony::Snapshot& Current = Sim->GetCurrentSnapshot();
	const colony::Snapshot& Previous = Sim->GetPreviousSnapshot();
	const float Alpha = Sim->GetBlendAlpha();
	TSet<UInstancedStaticMeshComponent*> Touched;
	for (TPair<uint32, FDoorSlot>& Pair : DoorSlots)
	{
		FDoorSlot& Slot = Pair.Value;
		const colony::Entity Id = static_cast<colony::Entity>(Pair.Key);
		const colony::ThingView* Now = Current.find(Id);
		if (!Now || !Slot.Component)
		{
			continue;
		}
		const colony::ThingView* Before = Previous.find(Id);
		const float Open = FMath::Clamp(Before ? FMath::Lerp(Before->doorOpen, Now->doorOpen, Alpha) : Now->doorOpen, 0.0f, 1.0f);
		// A shutter goes up behind the wall of the storey over it while that is drawn; else it rolls up under its own top edge.
		// A tall door always draws together under the top of its uppermost storey, or its own top while the storeys over it are cut away.
		const bool bCut = Slot.Cell.level + 1 > ShownTop;
		const float GatherCm = Slot.GatherCm > 0.0f && !bCut ? Slot.GatherCm : Slot.TopCm;
		const bool bRolls = Slot.bLift && Slot.TopCm > 1.0f && (Slot.GatherCm > 0.0f || Slot.Cell.level + 1 > ShownTop || !BldWallOver(Sim->GetSim()->map(), Slot.Cell));
		if (FMath::Abs(Open - Slot.Shown) < 0.002f && (bRolls == Slot.bRolls || Open < 0.002f))
		{
			continue;
		}
		Slot.Shown = Open;
		Slot.bRolls = bRolls;
		FTransform Moved = Slot.Base;
		if (Slot.bHinged)
		{
			// Swung on its hinge, a quarter turn when wide open (an ease in and out, as a hand pushes a door).
			const float Eased = Open * Open * (3.0f - 2.0f * Open);
			const FQuat Swing(FVector::UpVector, FMath::DegreesToRadians(-90.0f * Eased));
			const FVector Hinge(Slot.HingeCm, Slot.HingeYCm, 0.0);
			Moved = FTransform(Swing, Hinge - Swing.RotateVector(Hinge)) * Slot.Base;
		}
		else if (Slot.TiltCm > 0.0f)
		{
			// Tilted about its top edge: the foot goes in (the model's front is +y) and up until the leaf lies flat.
			const float Eased = Open * Open * (3.0f - 2.0f * Open);
			const FQuat Tilt(FVector::ForwardVector, FMath::DegreesToRadians(-90.0f * Eased));
			const FVector Hinge(0.0, Slot.HingeYCm, Slot.TiltCm);
			Moved = FTransform(Tilt, Hinge - Tilt.RotateVector(Hinge)) * Slot.Base;
		}
		else if (bRolls)
		{
			// Going up it would stand out over a one-storey hangar's roof, or in the air where the storey over it is cut away.
			// The slats draw together towards the box until only the roll is left.
			const double Left = FMath::Lerp(1.0, 0.08, static_cast<double>(Open));
			Moved = FTransform(FQuat::Identity, FVector(0.0, 0.0, GatherCm * (1.0 - Left)), FVector(1.0, 1.0, Left)) * Slot.Base;
		}
		else
		{
			Moved.AddToTranslation(Slot.Direction * (Open * Slot.SlideCm));
		}
		Slot.Component->UpdateInstanceTransform(Slot.Index, Moved, false, false, true);
		Touched.Add(Slot.Component);
	}
	BldMovedOldWay(Touched);
}

void UBuildingSubsystem::AnimateFalls()
{
	USimSubsystem* Sim = Bridge.Get();
	if (!Sim || FallSlots.IsEmpty())
	{
		return;
	}
	// The sim's game seconds drawn between steps, so the fall is smooth at any frame rate.
	const colony::Snapshot& Current = Sim->GetCurrentSnapshot();
	const double Now = static_cast<double>(Current.steps) - 1.0 + static_cast<double>(Sim->GetBlendAlpha());
	TSet<UInstancedStaticMeshComponent*> Touched;
	TArray<uint32> Landed;
	for (TPair<uint32, FFallSlot>& Pair : FallSlots)
	{
		FFallSlot& Slot = Pair.Value;
		if (!Slot.Component || !Slot.Component->IsValidInstance(Slot.Index))
		{
			Landed.Add(Pair.Key);
			continue;
		}
		const float Since = static_cast<float>(FMath::Max(0.0, Now - static_cast<double>(Slot.FellAt)) / colony::kStepsPerRealSecondAt1x);
		const float Share = BldFallShare(Since);
		if (FMath::Abs(Share - Slot.Shown) < 0.001f)
		{
			continue;
		}
		Slot.Shown = Share;
		Slot.Component->UpdateInstanceTransform(Slot.Index, Slot.Base * BldFallTurn(Slot.Pivot, Slot.Way, Slot.AngleRad * Share), false, false, true);
		Touched.Add(Slot.Component);
		if (Share >= 1.0f)
		{
			Landed.Add(Pair.Key);
		}
	}
	for (const uint32 Id : Landed)
	{
		FallSlots.Remove(Id);
	}
	BldMovedOldWay(Touched);
}

void UBuildingSubsystem::AnimateRotors(float DeltaTime)
{
	USimSubsystem* Sim = Bridge.Get();
	if (!Sim || RotorSlots.IsEmpty() || Sim->GetSpeed() <= 0)
	{
		return;
	}
	const colony::Snapshot& Current = Sim->GetCurrentSnapshot();
	// The wind itself, for a turbine on no grid: it makes no power then (the sim counts power only in a net), but its
	// blades still turn in the wind.
	const float Wind = Sim->GetSim() ? FMath::Clamp(static_cast<float>(Sim->GetSim()->weather().wind()), 0.0f, 1.0f) : 0.5f;
	// Real time, not game time: at 1x a game second passes in a thirtieth of a real one, and blades turning thirty
	// times too fast would blur. Speed eases over a few seconds, the way a rotor's weight spins up and down.
	const float Ease = FMath::Clamp(DeltaTime / 4.0f, 0.0f, 1.0f);
	TSet<UInstancedStaticMeshComponent*> Touched;
	for (TPair<uint32, FRotorSlot>& Pair : RotorSlots)
	{
		FRotorSlot& Slot = Pair.Value;
		const colony::ThingView* Now = Current.find(static_cast<colony::Entity>(Pair.Key));
		if (!Now || !Slot.Component)
		{
			continue;
		}
		// The share of full power it makes now (wind, and how open the ground round it is); on no grid, the wind. Below 2%
		// it stands still; above, a slow turn rising to full speed, so a light breeze still shows.
		// What only uses power (a ceiling fan, a cooler) turns while it is fed and stands still when it isn't.
		const bool bUser = Slot.FullWatts <= 0.0f && Now->power != colony::PowerState::None;
		const float Share = bUser ? (Now->power == colony::PowerState::Powered ? 1.0f : 0.0f) : Now->powerNet == 0 ? Wind : Slot.FullWatts > 0.0f ? FMath::Clamp(Now->powerWatts / Slot.FullWatts, 0.0f, 1.0f) : 1.0f;
		const float Target = Share > 0.02f ? Slot.MaxRpm * (0.3f + 0.7f * Share) : 0.0f;
		Slot.Rpm += (Target - Slot.Rpm) * Ease;
		if (Slot.Rpm < 0.01f)
		{
			continue;
		}
		Slot.AngleDeg = FMath::Fmod(Slot.AngleDeg + Slot.Rpm * 6.0f * DeltaTime, 360.0f);
		FTransform Turned = Slot.Base;
		Turned.SetRotation(FQuat(Slot.Axis, FMath::DegreesToRadians(Slot.AngleDeg)) * Slot.Base.GetRotation());
		Slot.Component->UpdateInstanceTransform(Slot.Index, Turned, false, false, true);
		Touched.Add(Slot.Component);
	}
	BldMovedOldWay(Touched);
}

void UBuildingSubsystem::AnimateMoving()
{
	USimSubsystem* Sim = Bridge.Get();
	UWorld* World = GetWorld();
	MovingAnimated = 0;
	if (!Sim || !World || MovingSlots.IsEmpty())
	{
		return;
	}
	const colony::Snapshot& Current = Sim->GetCurrentSnapshot();
	const float Now = World->GetTimeSeconds();
	++MoveFrame;
	// Buildings a pawn is working at right now (a bill or butchering, standing by it), for `working` rules.
	TSet<uint32> WorkedAt;
	for (const colony::ThingView& Worker : Current.things)
	{
		if (Worker.category != colony::ThingCategory::Pawn || Worker.jobTarget == colony::kNoEntity
			|| (Worker.job != colony::JobType::DoBill && Worker.job != colony::JobType::Butcher))
		{
			continue;
		}
		const colony::ThingView* Bench = Current.find(Worker.jobTarget);
		if (!Bench)
		{
			continue;
		}
		const float Reach = 0.5f * static_cast<float>(FMath::Max(Bench->sizeX, Bench->sizeY)) + 1.6f;
		if (FMath::Square(Worker.x - Bench->x) + FMath::Square(Worker.y - Bench->y) <= Reach * Reach)
		{
			WorkedAt.Add(static_cast<uint32>(Worker.jobTarget));
		}
	}
	TSet<UInstancedStaticMeshComponent*> Touched;
	for (TPair<uint64, FMovingSlot>& Pair : MovingSlots)
	{
		FMovingSlot& Slot = Pair.Value;
		const FDefLook* DefLook = DefLooks.IsValidIndex(Slot.DefValue) ? &DefLooks[Slot.DefValue] : nullptr;
		const colony::ThingView* View = Current.find(Slot.Thing);
		if (!DefLook || !View || !Slot.Component || !DefLook->MovingParts.IsValidIndex(Slot.Part))
		{
			continue;
		}
		const PropAnims::FSet* Set = DefLook->AnimSet.IsEmpty() ? nullptr : PropAnims::Find(DefLook->AnimSet);
		if (!Set)
		{
			continue;
		}
		// Each building's rules once a frame: since when each holds. A building first seen with a rule holding counts it
		// as long held, so a switch that was on before a load shows its lever down, with no spark.
		FMoveState& State = MoveStates.FindOrAdd(static_cast<uint32>(Slot.Thing));
		if (State.SeenFrame != MoveFrame)
		{
			const bool bFirst = State.Since.Num() != DefLook->MoveRules.Num();
			State.Since.SetNum(DefLook->MoveRules.Num());
			for (int32 R = 0; R < DefLook->MoveRules.Num(); ++R)
			{
				const colony::PowerState Power = View->power;
				bool bHolds = true;
				switch (DefLook->MoveRules[R].When)
				{
					case EMoveWhen::Running: bHolds = Power == colony::PowerState::None || Power == colony::PowerState::Powered; break;
					case EMoveWhen::On: bHolds = Power != colony::PowerState::Off; break;
					case EMoveWhen::Off: bHolds = Power == colony::PowerState::Off; break;
					case EMoveWhen::Working: bHolds = WorkedAt.Contains(static_cast<uint32>(Slot.Thing)); break;
					case EMoveWhen::Fueled: bHolds = View->fuel > 0.0f; break;
					case EMoveWhen::Opened: bHolds = View->opened; break;  // a landing pod's hatch has blown (crash-landing.md)
					default: break;
				}
				float& Since = State.Since[R];
				if (!bHolds)
				{
					Since = -1.0f;
				}
				else if (bFirst || Since < 0.0f)
				{
					Since = bFirst && !DefLook->MoveRules[R].bLoop ? Now - 1.0e4f : Now;
				}
			}
			const float Step = FMath::Min(World->GetDeltaSeconds(), 0.1f);
			State.FlowRate = bFirst ? View->oilFlow : FMath::FInterpTo(State.FlowRate, View->oilFlow, Step, 0.7f);
			State.FlowTime += Step * State.FlowRate;
			State.SeenFrame = MoveFrame;
		}
		const FMovingPart& Part = DefLook->MovingParts[Slot.Part];
		FTransform Pose = PropAnims::RestOf(*Set, Part.Part);
		for (int32 R = 0; R < DefLook->MoveRules.Num(); ++R)
		{
			const FMoveRule& Rule = DefLook->MoveRules[R];
			const float Since = State.Since[R];
			const PropAnims::FClip* Clip = Since < 0.0f ? nullptr : Set->Clips.Find(Rule.Clip);
			if (!Clip || !Clip->Parts.Contains(Part.Part))
			{
				continue;
			}
			// Two side by side don't nod in step: each starts elsewhere in its clip.
			const float T = Rule.When == EMoveWhen::Flow
				? State.FlowTime + Clip->Seconds * static_cast<float>(static_cast<uint32>(Slot.Thing) * 2654435761u >> 22) / 1024.0f : Now - Since;
			if (!Rule.bLoop && !Rule.bHold && T > Clip->Seconds)
			{
				continue;  // a one-shot that is over leaves the part to the next rule
			}
			PropAnims::Evaluate(*Set, Rule.Clip, Part.Part, T, Rule.bLoop, Pose);
			++MovingAnimated;
			break;
		}
		Slot.Component->UpdateInstanceTransform(Slot.Index, Pose * Slot.Base, false, false, true);
		Touched.Add(Slot.Component);
	}
	BldMovedOldWay(Touched);
	if (MoveStates.Num() > MovingSlots.Num() * 2 + 64)
	{
		for (auto It = MoveStates.CreateIterator(); It; ++It)
		{
			if (It.Value().SeenFrame != MoveFrame)
			{
				It.RemoveCurrent();
			}
		}
	}
}

UStaticMesh* UBuildingSubsystem::FloorMeshOf(colony::DefId Floor, colony::DefId Stuff)
{
	const int64 Key = (static_cast<int64>(Floor.value) << 32) | static_cast<int64>(Stuff.valid() ? Stuff.value + 1 : 0);
	if (UStaticMesh** Found = FloorMeshes.Find(Key))
	{
		return *Found;
	}
	UStaticMesh* Mesh = nullptr;
	const colony::Def& Def = BuiltSim->defs().get(Floor);
	if (!Def.flag("visual.noTile"))
	{
		// The floor's own surface (wood boards, square tiles, flagstones, carpet: assets/stuff_textures.json "floor_*"), tinted
		// by the stuff where the def says so (stone tiles take the stone's colour, carpet the fabric's); without the surface
		// material the tile is drawn in that plain colour, never as the soil under it.
		UMaterialInterface* Surface = nullptr;
		const std::string SurfaceName = Def.text("visual.floorSurface");
		if (!SurfaceName.empty())
		{
			const FString Name = FString::Printf(TEXT("MI_Surface_%s"), UTF8_TO_TCHAR(SurfaceName.c_str()));
			Surface = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("%s/%s.%s"), BldSurfaceFolder, *Name, *Name));
			if (!Surface)
			{
				UE_LOG(LogSimBuildings, Warning, TEXT("%s not found: %s is drawn in its plain colour. The update's stuff textures and SurfaceMaterials steps make it."),
					*Name, UTF8_TO_TCHAR(Def.defName().c_str()));
			}
		}
		FLinearColor Color = VisualMesh::ReadColor(Def, "visual.color", FLinearColor(0.55f, 0.5f, 0.45f));
		if (Stuff.valid() && Def.flag("visual.tintByStuff"))
		{
			Color = VisualMesh::ReadColor(BuiltSim->defs().get(Stuff), "visual.color", Color);
		}
		else if (Surface)
		{
			Color = FLinearColor::White;  // the surface's own colour
		}
		TArray<VisualMesh::FPart> Parts;
		VisualMesh::FPart& Part = Parts.AddDefaulted_GetRef();
		Part.Shape = VisualMesh::EShape::Box;
		Part.Size = FVector3f(100.0f, 100.0f, 4.0f);
		Part.At = FVector3f(0.0f, 0.0f, -3.0f);  // the top 1 cm over the cell's highest corner
		Part.Color = Color;
		Part.bStuff = Surface != nullptr;
		Mesh = VisualMesh::MakeMesh(this, SolidMaterial, Parts, VisualMesh::EPartSet::All, &Color, false, Surface);
		if (Mesh)
		{
			KeepMeshes.Add(Mesh);
			++Stats.Meshes;
		}
	}
	FloorMeshes.Add(Key, Mesh);
	return Mesh;
}

void UBuildingSubsystem::RebuildFloors(const colony::Snapshot& Snapshot)
{
	const double Start = FPlatformTime::Seconds();
	BuiltFloorChanges = Snapshot.floorChanges;
	++Stats.FloorBuilds;
	const colony::Map& Map = BuiltSim->map();
	// Cells of one floor at one height join into big rectangles (the surface is laid by where it is in the world, so a big
	// tile looks the same as many small ones): a hall is one box instead of hundreds.
	struct FFloorLook
	{
		int64 Key = 0;
		float TopM = 0.0f;
	};
	TMap<uint64, int32> LookAt;
	TArray<FFloorLook> FloorLooks;
	std::vector<colony::draw::Tile> Tiles;
	const int32 TopsAt = (Map.height() / 16 + 2) * 16;
	Tiles.reserve(Snapshot.floors.size());
	int32 Count = 0;
	// Finished roads are drawn whole by URoadSubsystem (kerbs, pavements, lines): their laid floors are not drawn again.
	static IConsoleVariable* const RoadsEnable = IConsoleManager::Get().FindConsoleVariable(TEXT("Roads.Enable"));
	const bool bRoadsDrawn = RoadsEnable && RoadsEnable->GetInt() != 0 && BuiltSim->roads().any();
	for (const colony::FloorView& Floor : Snapshot.floors)
	{
		if (bRoadsDrawn && Floor.cell.level == 0 && BuiltSim->roads().drawnAsRoad(Floor.cell))
		{
			continue;
		}
		UStaticMesh* Mesh = FloorMeshOf(Floor.def, Floor.stuff);
		if (!Mesh || !Map.inBounds(Floor.cell))
		{
			continue;
		}
		float Top = -1.0e9f;
		for (int32 Y = Floor.cell.y; Y <= Floor.cell.y + 1; ++Y)
		{
			for (int32 X = Floor.cell.x; X <= Floor.cell.x + 1; ++X)
			{
				Top = FMath::Max(Top, Map.groundHeight(colony::CellPos{FMath::Clamp(X, 0, Map.width() - 1), FMath::Clamp(Y, 0, Map.height() - 1), Floor.cell.level}));
			}
		}
		const int64 Key = (static_cast<int64>(Floor.def.value) << 32) | static_cast<int64>(Floor.stuff.valid() ? Floor.stuff.value + 1 : 0);
		const uint64 LookKey = BldCombine(static_cast<uint64>(Key), static_cast<uint64>(static_cast<int64>(FMath::RoundToInt32(Top * 1000.0f))));
		int32* Look = LookAt.Find(LookKey);
		if (!Look)
		{
			Look = &LookAt.Add(LookKey, FloorLooks.Add({Key, static_cast<float>(FMath::RoundToInt32(Top * 1000.0f)) * 0.001f}));
		}
		// One tile to a cell when they are merged: the floors on the floating tops are laid out past the map's end.
		Tiles.push_back({Floor.cell.x, Floor.cell.y + (Floor.cell.level == colony::Map::kSkyLevel ? TopsAt : 0), static_cast<uint64_t>(*Look)});
		++Count;
	}
	TMap<int64, TArray<FTransform>> Batches;
	const std::vector<colony::draw::TileRect> Rects = colony::draw::mergeTiles(MoveTemp(Tiles), FIsmDiff::IsOn() ? 16 : 1);
	for (const colony::draw::TileRect& Rect : Rects)
	{
		const FFloorLook& Look = FloorLooks[static_cast<int32>(Rect.look)];
		const FVector At((static_cast<double>(Rect.x) + Rect.w * 0.5) * 100.0, (static_cast<double>(Rect.y >= TopsAt ? Rect.y - TopsAt : Rect.y) + Rect.h * 0.5) * 100.0, Look.TopM * 100.0f);
		Batches.FindOrAdd(Look.Key).Add(FTransform(FQuat::Identity, At, FVector(Rect.w, Rect.h, 1.0)));
	}
	for (TPair<int64, TObjectPtr<UInstancedStaticMeshComponent>>& Pair : FloorComponents)
	{
		if (Pair.Value && !Batches.Contains(Pair.Key))
		{
			Pair.Value->ClearInstances();
			FloorDiffs.Remove(Pair.Key);
		}
	}
	for (TPair<int64, TArray<FTransform>>& Pair : Batches)
	{
		TObjectPtr<UInstancedStaticMeshComponent>& Component = FloorComponents.FindOrAdd(Pair.Key);
		if (!Component)
		{
			const int64 LookKey = Pair.Key;
			Component = NewObject<UInstancedStaticMeshComponent>(DrawActor);
			Component->SetStaticMesh(FloorMeshes.FindRef(LookKey));
			WetnessShared::MarkBasePiece(Component);
			Component->SetMobility(EComponentMobility::Movable);
			Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Component->SetCanEverAffectNavigation(false);
			Component->SetCastShadow(false);
			Component->bAffectDistanceFieldLighting = false;
			Component->SetupAttachment(DrawActor->GetRootComponent());
			Component->RegisterComponent();
		}
		FloorDiffs.FindOrAdd(Pair.Key).Apply(*Component, Pair.Value);
	}
	Stats.Floors = Count;
	Stats.FloorPieces = static_cast<int32>(Rects.size());
	Stats.SlowestFloorMs = FMath::Max(Stats.SlowestFloorMs, (FPlatformTime::Seconds() - Start) * 1000.0);
}

void UBuildingSubsystem::SetBlueprintOutlines(bool bOn)
{
	bBlueprintOutlines = bOn;
	OutlinesDrawn = 0;
	if (UMaterialInstanceDynamic* Ghost = Cast<UMaterialInstanceDynamic>(GhostMaterial.Get()))
	{
		// The ghosts stay where they are, only unseen: the outlines take their place.
		Ghost->SetScalarParameterValue(TEXT("Opacity"), bOn ? 0.0f : BldGhostColor.A);
	}
}

void UBuildingSubsystem::DrawBlueprintOutlines(const colony::Snapshot& Snapshot)
{
	UWorld* World = GetWorld();
	if (!World || !BuiltSimIsShown())
	{
		return;
	}
	const colony::Map& Map = BuiltSim->map();
	const FVector Origin = BuiltOrigin;
	int32 Count = 0;
	for (const colony::ThingView& View : Snapshot.things)
	{
		if (View.category != colony::ThingCategory::Building || View.stage == colony::ConstructionStage::Built || (ShownTop >= 0 && View.level > ShownTop))
		{
			continue;
		}
		const int32 MinX = FMath::RoundToInt32(View.x - static_cast<float>(View.sizeX) * 0.5f);
		const int32 MinY = FMath::RoundToInt32(View.y - static_cast<float>(View.sizeY) * 0.5f);
		const colony::CellPos Corner{FMath::Clamp(MinX, 0, Map.width() - 1), FMath::Clamp(MinY, 0, Map.height() - 1), View.level};
		float Base = Map.groundHeight(Corner);
		for (int32 Y = MinY; Y <= MinY + View.sizeY; ++Y)
		{
			for (int32 X = MinX; X <= MinX + View.sizeX; ++X)
			{
				Base = FMath::Max(Base, Map.groundHeight(colony::CellPos{FMath::Clamp(X, 0, Map.width() - 1), FMath::Clamp(Y, 0, Map.height() - 1), View.level}));
			}
		}
		const double Z0 = Origin.Z + Base * 100.0 + 3.0;
		// A floor's plan is a flat square; a building's a box as tall as it will stand (at least knee high).
		const double Height = View.floor.valid() ? 0.0 : FMath::Max(40.0, static_cast<double>(GetDrawnHeightCm(View.def)));
		const double X0 = Origin.X + MinX * 100.0 + 2.0;
		const double Y0 = Origin.Y + MinY * 100.0 + 2.0;
		const double X1 = Origin.X + (MinX + View.sizeX) * 100.0 - 2.0;
		const double Y1 = Origin.Y + (MinY + View.sizeY) * 100.0 - 2.0;
		const FVector P[4] = {FVector(X0, Y0, Z0), FVector(X1, Y0, Z0), FVector(X1, Y1, Z0), FVector(X0, Y1, Z0)};
		const FColor White(245, 245, 245, 255);
		for (int32 I = 0; I < 4; ++I)
		{
			const FVector& A = P[I];
			const FVector& B = P[(I + 1) % 4];
			DrawDebugLine(World, A, B, White, false, -1.0f, SDPG_World, 2.0f);
			if (Height > 0.0)
			{
				const FVector Up(0.0, 0.0, Height);
				DrawDebugLine(World, A + Up, B + Up, White, false, -1.0f, SDPG_World, 2.0f);
				DrawDebugLine(World, A, A + Up, White, false, -1.0f, SDPG_World, 2.0f);
			}
		}
		++Count;
	}
	OutlinesDrawn = Count;
}

void UBuildingSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("building");
	Super::Tick(DeltaTime);
	USimSubsystem* Sim = Bridge.Get();
	if (!Sim || !Sim->GetSim() || GBuildingsEnable.GetValueOnGameThread() == 0)
	{
		if (bBuilt || DrawActor)
		{
			Teardown();
		}
		return;
	}
	if (!bBuilt || BuiltGeneration != Sim->GetSimGeneration() || BuiltSim != Sim->GetSim())
	{
		RebuildAll();
	}
	else if (Sim->GetCurrentSnapshot().gameSeconds != LastSeconds || bHiddenChanged || GetCutSerial() != DrawnCutSerial)
	{
		bHiddenChanged = false;
		DrawnCutSerial = GetCutSerial();
		Refresh();
	}
	if (bBuilt && DrawActor && Sim->GetCurrentSnapshot().floorChanges != BuiltFloorChanges)
	{
		RebuildFloors(Sim->GetCurrentSnapshot());
	}
	if (Sim->GetWorldOrigin() != BuiltOrigin && DrawActor)
	{
		BuiltOrigin = Sim->GetWorldOrigin();
		DrawActor->SetActorLocation(BuiltOrigin);
	}
	if (bBlueprintOutlines && bBuilt)
	{
		DrawBlueprintOutlines(Sim->GetCurrentSnapshot());
	}
	ApplyCut(false);
	AnimateDoors();
	AnimateRotors(DeltaTime);
	AnimateMoving();
	AnimateFalls();
}

void UBuildingSubsystem::GetWallParts(const FHoleWall& Wall, TArray<VisualMesh::FPart>& OutParts)
{
	OutParts.Reset();
	const FDefLook* DefLook = LookOfDef(Wall.Def);
	if (!DefLook || !BuiltSimIsShown())
	{
		return;
	}
	if (Wall.Window > 0)
	{
		const colony::WindowNumbers& Numbers = BuiltSim->windows().numbers();
		BldWindowParts(Wall.Link, DefLook->LinkThicknessCm, DefLook->HeightCm, static_cast<float>(Numbers.sillDm) * 10.0f,
			static_cast<float>(Numbers.lintelDm) * 10.0f, OutParts, nullptr);
	}
	else
	{
		BldLinkParts(Wall.Link, DefLook->LinkThicknessCm, DefLook->HeightCm, OutParts);
	}
	// Only what is made of the stuff (a window's frame stays with the glass, drawn whole).
	OutParts.RemoveAll([](const VisualMesh::FPart& Part) { return !Part.bStuff || Part.Shape != VisualMesh::EShape::Box; });
}

FLinearColor UBuildingSubsystem::GetStuffColor(colony::DefId Stuff) const
{
	FLinearColor Color(0.35f, 0.35f, 0.35f);
	if (Stuff.valid() && BuiltSim)
	{
		Color = VisualMesh::ReadColor(BuiltSim->defs().get(Stuff), "visual.color", Color);
	}
	return Color;
}

void UBuildingSubsystem::SetHoleDrawn(const TSet<uint32>& Ids)
{
	if (Ids.Num() == HoleDrawn.Num() && Ids.Includes(HoleDrawn))
	{
		return;
	}
	HoleDrawn = Ids;
	bHiddenChanged = true;
}
