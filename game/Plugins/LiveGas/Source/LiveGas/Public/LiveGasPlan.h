#pragma once

#include <algorithm>
#include <cmath>

/**
 * How one burst is run, for a reach of 1 m and up (docs/design/abilities.md "Live fire"): how big the cells are when, how long a step
 * is, how hard it blows. Plain C++, so that tools/spellfx/live.cpp runs the very same plan in the cloud. Seconds, metres.
 */
namespace LiveGasPlan
{
	/** Cells each way, all worked out every step. */
	inline constexpr int Cells = 128;
	/** Coarser and coarser grids for the pressure: 128, 64, 32, 16, 8. */
	inline constexpr int Levels = 5;
	inline constexpr int Stages = 4;
	inline constexpr float StageAt[Stages] = {0.0f, 0.075f, 0.80f, 2.0f};
	/** Of the reach. */
	inline constexpr float StageCell[Stages] = {0.0165f, 0.0250f, 0.0310f, 0.0385f};
	inline constexpr float Lasts = 6.0f;

	inline int StageOf(float T)
	{
		int S = 0;
		while (S + 1 < Stages && T >= StageAt[S + 1])
		{
			++S;
		}
		return S;
	}

	inline float CellAt(float T, float Reach)
	{
		return StageCell[StageOf(T)] * Reach;
	}

	inline float StepAt(float T)
	{
		return T < 0.045f ? 1.0f / 240.0f : T < 0.25f ? 1.0f / 120.0f : (T < 1.5f ? 1.0f / 60.0f : 1.0f / 30.0f);
	}

	/** How often the pressure goes down through the grids and up again in one step. */
	inline int RoundsAt(float T)
	{
		return T < 0.12f ? 2 : 1;
	}

	/** How big the skin of burning stuff is when it breaks open, and what the blast alone makes of it. */
	inline float BallOf(float Reach)
	{
		return 0.085f * Reach;
	}

	/**
	 * How fast every part of it swells (a second), over the step from T: out to most of its size within a tenth of a second and then
	 * hard on the brakes, as the vapour of a burst tank goes. R(t) = Ball + (Far - Ball)(1 - e^(-t / Soon)); three times its growth.
	 */
	inline float BlowAt(float T, float Dt, float Reach)
	{
		const float Ball = BallOf(Reach);
		const float Far = 1.55f * Reach;
		const float Soon = 0.040f;
		const auto R = [&](float At) { return Ball + (Far - Ball) * (1.0f - std::exp(-At / Soon)); };
		return T > 0.22f ? 0.0f : 3.0f * std::log(R(T + Dt) / R(T)) / Dt;
	}

	/** The front of the blast over the ground: how far out it is, and how hard it still pulls at the dust, 0 to 1. */
	inline float FrontAt(float T, float Reach)
	{
		return Reach * (0.25f + 1.25f * (1.0f - std::exp(-T / 0.13f)));
	}

	inline float FrontPull(float T)
	{
		return T > 0.6f ? 0.0f : std::exp(-T / 0.16f) * std::min(1.0f, T / 0.02f);
	}
}
