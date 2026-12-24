#pragma once

#include "CoreMinimal.h"

#include "ColonySim/Map.h"

/**
 * How the ground is drawn where the sim's height map isn't the whole story (docs/design/terrain.md).
 * The sim keeps one ground height per cell corner; rock stands on it as a solid block, and roofs
 * hang over it. Everything that has to agree with the picture (picking, the camera's floor) reads
 * the numbers here.
 */
namespace TerrainDraw
{
	/** Metres a lone rock cell stands above the ground height, and the height of a tunnel's ceiling under the mountain.
	 *  A mountain range's rock stands taller: Map::rockHeight (docs/design/mountains.md). */
	constexpr float RockHeightM = 4.0f;

	/** Metres above the ground at which a built (thin) roof is drawn. */
	constexpr float RoofHeightM = 3.0f;
	/** A flat roof's top is drawn this far over RoofHeightM (cm), its underside 4 cm lower, so it rests ON the 3 m walls
	 *  instead of sharing their top face (sneed 2026-12-09: tiles shook where walls came through the flat roof). */
	constexpr double RoofSitCm = 6.0;

	/** Cells along one side of a terrain chunk (one mesh, one set of plant instances). */
	constexpr int32 ChunkCells = 32;

	/** The land's slope at a point (metres) as a normal, as the ground is drawn there. */
	inline FVector LandNormal(const colony::Map& Map, double XMetres, double YMetres)
	{
		constexpr float Reach = 0.25f;
		const float X = static_cast<float>(XMetres);
		const float Y = static_cast<float>(YMetres);
		return FVector(Map.landHeight(X - Reach, Y) - Map.landHeight(X + Reach, Y), Map.landHeight(X, Y - Reach) - Map.landHeight(X, Y + Reach), 2.0f * Reach).GetSafeNormal();
	}

	/** Centimetres the drawn surface at a point (metres) stands above the sim's ground height there: the rock. */
	inline double SurfaceBonusCm(const colony::Map& Map, double XMetres, double YMetres)
	{
		const colony::CellPos Cell{FMath::FloorToInt32(XMetres), FMath::FloorToInt32(YMetres), 0};
		return Map.inBounds(Cell) && Map.terrain(Cell) == colony::Terrain::Rock ? Map.rockHeight(Cell) * 100.0 : 0.0;
	}

	/** Centimetres the mountain stands over a cell's ground: its rock, or the mountain over a mined-out tunnel; 0 else. */
	inline double MountainTopCm(const colony::Map& Map, const colony::CellPos& Cell)
	{
		return Map.inBounds(Cell) && (Map.terrain(Cell) == colony::Terrain::Rock || Map.roof(Cell) == colony::Roof::Thick)
			? Map.rockHeight(Cell) * 100.0 : 0.0;
	}
}
