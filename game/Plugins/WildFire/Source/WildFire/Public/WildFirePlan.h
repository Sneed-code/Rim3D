#pragma once

/**
 * The sizes a wild fire is worked out with (docs/design/wild-fire.md). Plain C++, shared by the plugin, its shaders (WildFire.usf gets the
 * same numbers as parameters) and tools/wildfire/preview.cpp, which runs the very same fire in the cloud. Metres and seconds.
 */
namespace WildFirePlan
{
	/** Coarser and coarser grids for the pressure. Every box is a multiple of 2^(Levels - 1) cells each way. */
	inline constexpr int Levels = 5;

	/** What is being worked out: the shader's Mode. */
	enum class EBox : int
	{
		Near = 0,   // the fire the eye is close to, round walls and people
		Stock = 1,  // four flames of different size that burn all the time: every other flame on the map is one of them, a moment ago
		Smoke = 2,  // the smoke of all of it, coarse and tall
	};

	struct FBoxSize
	{
		int X, Y, Z;
		float Cell;
	};
	/** Each box's height is counted from the ground under it, so fire runs up a slope as it runs over a plain. */
	inline constexpr FBoxSize Near{192, 192, 64, 0.085f};
	inline constexpr FBoxSize Stock{96, 96, 96, 0.06f};
	inline constexpr FBoxSize Smoke{96, 96, 48, 2.6f};

	/** Steps a second. The near fire follows the frame rate, between these two. */
	inline constexpr float NearLongest = 1.0f / 30.0f;
	inline constexpr float NearShortest = 1.0f / 90.0f;
	inline constexpr float StockStep = 1.0f / 30.0f;
	inline constexpr float SmokeStep = 1.0f / 10.0f;

	/** The stock's four flames stand two by two. How much bigger each is than it is worked out (WildFireSolver.ush, StockScale). */
	inline constexpr int Kinds = 4;
	inline constexpr float KindScale[Kinds] = {0.36f, 0.80f, 1.70f, 3.60f};

	/** The last moments of the stock that are kept, side by side in one texture: AcrossX x AcrossY boxes. */
	inline constexpr int AcrossX = 8;
	inline constexpr int AcrossY = 5;
	inline constexpr int Moments = AcrossX * AcrossY;

	/** The map of what burns, seen from above: texels each way, and metres a texel. */
	inline constexpr int MapTexels = 1024;
	inline constexpr float MapTexel = 0.5f;
	/** What the game says of each square metre. */
	inline constexpr int CellsAcross = 512;
	/** How high the flames are thereabouts, for the eye's strides. */
	inline constexpr int ReachTexels = 256;
}
