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
	inline constexpr int Stages = 6;
	inline constexpr float StageAt[Stages] = {0.0f, 0.075f, 0.80f, 1.2f, 1.7f, 2.3f};
	/** Of the reach. Little by little: each step a tenth, or the fire would go soft where the cells grow. */
	inline constexpr float StageCell[Stages] = {0.0165f, 0.0250f, 0.0280f, 0.0315f, 0.0350f, 0.0385f};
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

	/** The low corner of the box then, x or y, seen from the burst's place: it goes a little with the wind. Its foot is at 0. */
	inline float LowAt(float T, float Reach, float Wind)
	{
		return -0.5f * static_cast<float>(Cells) * CellAt(T, Reach) + 0.5f * Wind * StageAt[StageOf(T)];
	}

	/** How long after the box grew the eye is let into the new room, seconds: never at once, or old smoke and dust jump into sight. */
	inline constexpr float StageOpens[Stages] = {0.0f, 0.12f, 0.35f, 0.45f, 0.55f, 0.8f};

	/** What may be seen of it then: round a middle that goes with the wind, metres out and up. It only ever grows smoothly. */
	struct FVeil
	{
		float MidX = 0.0f, MidY = 0.0f;
		float Rim = 0.0f, Top = 0.0f;
	};
	inline FVeil VeilAt(float T, float Reach, float WindX, float WindY)
	{
		const int S = StageOf(T);
		const int Was = S > 0 ? S - 1 : 0;
		const float U = S > 0 ? std::clamp((T - StageAt[S]) / StageOpens[S], 0.0f, 1.0f) : 1.0f;
		const float In = U * U * (3.0f - 2.0f * U);
		const float Wide = static_cast<float>(Cells) * Reach * (StageCell[Was] + (StageCell[S] - StageCell[Was]) * In);
		const float Drift = 0.5f * (StageAt[Was] + (StageAt[S] - StageAt[Was]) * In);
		return {WindX * Drift, WindY * Drift, 0.495f * Wide, Wide};
	}

	/** The size of the curls too small for the cells, metres. The same from first to last: tied to the cells they'd all change places
	 *  when the box grows, and the whole fire would jump (sneed 12-24). */
	inline float GrainOf(float Reach)
	{
		return 0.0270f * Reach;
	}

	/** Never longer than a frame at 60 a second, or it would be seen to move in steps. */
	inline float StepAt(float T)
	{
		return T < 0.045f ? 1.0f / 240.0f : T < 0.25f ? 1.0f / 120.0f : 1.0f / 60.0f;
	}

	/**
	 * The next step when that many seconds are still owed to what is on the screen; 0: wait for the next frame. A frame's time is cut into
	 * even parts, none left over: steps of a fixed length give two in one frame and three in the next, which is seen as a stutter.
	 */
	inline float StepFor(float T, float Owed, int MostSteps)
	{
		const float Usual = StepAt(T);
		if (Owed < Usual * 0.5f || MostSteps <= 0)
		{
			return 0.0f;
		}
		int Parts = static_cast<int>(Owed / Usual + 0.749f);
		Parts = Parts < 1 ? 1 : Parts > MostSteps ? MostSteps : Parts;
		const float Each = Owed / static_cast<float>(Parts);
		return Each < 1.0f / 30.0f ? Each : 1.0f / 30.0f;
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

	/** How bright the whole of it is, 0 to 1: about what its flames gave off when it was worked out in the open. */
	inline float FlameAt(float T)
	{
		return std::min(1.0f, T / 0.06f) * std::exp(-T / 0.72f) * std::clamp((3.2f - T) / 0.8f, 0.0f, 1.0f);
	}

	/** A burning piece in flight, metres seen from the burst's place: thrown like a stone, dragged by the air. */
	struct FPiece
	{
		float X = 0.0f, Y = 0.0f, Z = 0.0f;
		float WasX = 0.0f, WasY = 0.0f, WasZ = 0.0f;
		float VX = 0.0f, VY = 0.0f, VZ = 0.0f;
		float Heat = 0.0f, Fat = 0.0f;
	};
	inline constexpr int Pieces = 12;

	inline void Throw(FPiece* Out, float HeartUp, float Reach, unsigned Seed)
	{
		unsigned S = Seed * 2654435761u + 12345u;
		const auto Next = [&S]() { S ^= S << 13; S ^= S >> 17; S ^= S << 5; return static_cast<float>(S & 0xffffffu) / 16777215.0f; };
		for (int I = 0; I < Pieces; ++I)
		{
			const float Turn = 6.2832f * (static_cast<float>(I) + Next()) / static_cast<float>(Pieces);
			const float Up = 0.15f + 0.85f * Next();
			const float Pace = (9.0f + 9.0f * Next()) * std::sqrt(Reach / 4.5f);
			FPiece P;
			P.Z = P.WasZ = HeartUp;
			P.VX = std::cos(Turn) * std::cos(Up) * Pace;
			P.VY = std::sin(Turn) * std::cos(Up) * Pace;
			P.VZ = std::sin(Up) * Pace;
			P.Heat = 1.5f + 0.5f * Next();
			P.Fat = (0.05f + 0.07f * Next()) * Reach / 4.5f;
			Out[I] = P;
		}
	}

	/** SolidAt(x, y, z): something stands there. A piece comes back off it with little left. */
	template <typename TSolid>
	void Step(FPiece& P, float Dt, TSolid&& SolidAt)
	{
		const float Drag = std::exp(-0.35f * Dt);
		P.WasX = P.X;
		P.WasY = P.Y;
		P.WasZ = P.Z;
		P.VX *= Drag;
		P.VY *= Drag;
		P.VZ = P.VZ * Drag - 9.81f * Dt;
		P.Heat *= std::exp(-0.55f * Dt);
		// One way at a time, so that it comes off the side it met.
		if (SolidAt(P.X + P.VX * Dt, P.Y, P.Z)) { P.VX *= -0.3f; P.VY *= 0.6f; } else { P.X += P.VX * Dt; }
		if (SolidAt(P.X, P.Y + P.VY * Dt, P.Z)) { P.VY *= -0.3f; P.VX *= 0.6f; } else { P.Y += P.VY * Dt; }
		if (SolidAt(P.X, P.Y, P.Z + P.VZ * Dt)) { P.VZ *= -0.25f; P.VX *= 0.45f; P.VY *= 0.45f; } else { P.Z += P.VZ * Dt; }
	}
}
