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
	inline float CutEven(float Usual, float Owed, int MostSteps)
	{
		if (Owed < Usual * 0.5f || MostSteps <= 0)
		{
			return 0.0f;
		}
		int Parts = static_cast<int>(Owed / Usual + 0.749f);
		Parts = Parts < 1 ? 1 : Parts > MostSteps ? MostSteps : Parts;
		const float Each = Owed / static_cast<float>(Parts);
		return Each < 1.0f / 30.0f ? Each : 1.0f / 30.0f;
	}

	inline float StepFor(float T, float Owed, int MostSteps)
	{
		return CutEven(StepAt(T), Owed, MostSteps);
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

	/**
	 * A blast of icy wind instead of a burst (docs/design/abilities.md "Cone of cold"): one box from first to last, along the way it
	 * blows, and no fire in it.
	 */
	namespace Cold
	{
		inline constexpr float Lasts = 5.0f;
		inline constexpr float Blows = 0.45f;

		inline float CellOf(float Reach) { return 1.20f * Reach / static_cast<float>(Cells); }

		/** The low corner of the box along one axis, from the mouth's place there and which way it blows, -1 to 1; `bUp`: never below the ground. */
		inline float LowOf(float Mouth, float Way, float Reach, bool bUp)
		{
			const float Side = CellOf(Reach) * static_cast<float>(Cells);
			const float Low = Mouth + Way * Reach * 0.5f - 0.5f * Side;
			return bUp ? std::max(0.0f, Low) : Low;
		}

		/** How fast it comes out: there at once, a hard gust, and cut off quickly. */
		inline float SpeedAt(float T, float Speed)
		{
			return Speed * std::min(1.0f, T / 0.03f) * (1.0f - 0.30f * T / Blows) * std::clamp((Blows - T) / 0.07f, 0.0f, 1.0f);
		}

		inline float StepAt(float T) { return T < 0.60f ? 1.0f / 120.0f : 1.0f / 60.0f; }
		inline float StepFor(float T, float Owed, int MostSteps) { return CutEven(StepAt(T), Owed, MostSteps); }

		/** The finest curls, metres. */
		inline float GrainOf(float Reach) { return 0.0105f * Reach; }

		/** How far the wind has gone by then, for the grain that goes with it. */
		inline float GoneAt(float T) { return 12.0f * (1.0f - std::exp(-T / 0.35f)); }
		/** How much of a rush it still is, 1 to 0: streaks, later only mist. */
		inline float RushAt(float T) { return T < 0.35f ? 1.0f : std::exp(-(T - 0.35f) / 0.30f); }
	}

	/** Fire that is breathed out, or runs out in a ring (docs/design/abilities.md "Dragon's breath", "Blast wave"): one box from first to last. */
	namespace Flame
	{
		inline constexpr float Lasts = 4.5f;

		inline float CellOf(float Reach, bool bRing) { return (bRing ? 2.75f : 1.30f) * Reach / static_cast<float>(Cells); }

		/** The low corner of a breath's box along one axis, as Cold::LowOf. */
		inline float LowOf(float Mouth, float Way, float Reach, bool bUp)
		{
			const float Side = CellOf(Reach, false) * static_cast<float>(Cells);
			const float Low = Mouth + Way * Reach * 0.52f - 0.5f * Side;
			return bUp ? std::max(0.0f, Low) : Low;
		}

		/** How fast a breath comes out that lasts `Blows` seconds: at once, then less and less, and cut off. */
		inline float SpeedAt(float T, float Speed, float Blows)
		{
			return Speed * std::min(1.0f, T / 0.04f) * (1.0f - 0.35f * T / Blows) * std::clamp((Blows - T) / 0.10f, 0.0f, 1.0f);
		}

		/** How far out a ring's front is by then, and how fast it goes there: ColonySim/SurgeFront.h has the same for whom it burns. */
		inline float RingAt(float T, float Reach, float Speed, float Slows)
		{
			const float Loses = std::max(0.001f, 1.0f - Slows);
			return T <= 0.0f ? 0.0f : std::min(Reach, Reach / Loses * (1.0f - std::exp(-Speed * Loses * T / Reach)));
		}
		inline float RingSpeed(float Front, float Reach, float Speed, float Slows) { return Front < Reach - 0.01f ? Speed * (1.0f - (1.0f - Slows) * Front / Reach) : 0.0f; }

		/** How much flame there is by then, for its light: 1 at most. */
		inline float FlameAt(float T, float Blows, bool bRing)
		{
			return std::min(1.0f, T / 0.05f) * (T < Blows ? 1.0f : std::exp(-(T - Blows) / (bRing ? 0.38f : 0.30f)));
		}

		inline float StepAt(float T) { return T < 0.8f ? 1.0f / 120.0f : 1.0f / 60.0f; }
		inline float StepFor(float T, float Owed, int MostSteps) { return CutEven(StepAt(T), Owed, MostSteps); }
		inline float GrainOf(float Reach, bool bRing) { return (bRing ? 0.022f : 0.0125f) * Reach; }
	}

	/** Ink (docs/design/abilities.md "Starless maw"): one box round it from first to last, and it stands there as long as it is told to. */
	namespace Ink
	{
		/** Seconds it goes on being seen once the mouth has shut. */
		inline constexpr float Shuts = 1.6f;

		inline float CellOf(float Reach) { return 2.55f * Reach / static_cast<float>(Cells); }
		inline float StepAt(float T) { return T < 1.1f ? 1.0f / 90.0f : 1.0f / 40.0f; }
		inline float StepFor(float T, float Owed, int MostSteps) { return CutEven(StepAt(T), Owed, MostSteps); }
		/** The finest folds, metres. */
		inline float GrainOf(float Reach) { return 0.017f * Reach; }
		/**
		 * How wide it is by then: most of it in half a second. Black spreads from cell to cell, a cell a step and only square on; its rim
		 * must stay slower than that across the corners, or it comes out as a pyramid.
		 */
		inline float WideAt(float T, float Reach) { return Reach * (1.0f - 0.88f * std::exp(-T / 0.42f)); }
	}

	/**
	 * Miasma (docs/design/void-rift.md): a box as many cells as the others', but wide and low, its height counted from the ground. It lies
	 * there for as long as the rift is open and goes on for a while after.
	 */
	namespace Miasma
	{
		inline constexpr int CellsWide = 256;
		inline constexpr int CellsHigh = 32;
		static_assert(CellsWide * CellsWide * CellsHigh == Cells * Cells * Cells);
		/** Seconds it goes on being seen once the rift has shut. */
		inline constexpr float Shuts = 6.0f;
		/** Of its reach from the middle; the rest of the box is there to be empty. */
		inline float CellOf(float Reach) { return 2.30f * Reach / static_cast<float>(CellsWide); }
		inline float StepAt(float) { return 1.0f / 36.0f; }
		inline float StepFor(float T, float Owed, int MostSteps) { return CutEven(StepAt(T), Owed, MostSteps); }
		/** The finest curls, metres: they don't grow with it, a big rift's are as fine as a small one's. */
		inline constexpr float Grain = 0.050f;
	}

	/** Where a shadowbolt breaks (docs/design/abilities.md "Shadowbolt"): one box round it, gone in a breath. */
	namespace Gloom
	{
		inline constexpr float Lasts = 2.1f;
		inline float CellOf(float Reach) { return 2.70f * Reach / static_cast<float>(Cells); }
		/** The box's floor, from the ground under it: it hangs in the air round a bolt that broke high up. */
		inline float LowOf(float HeartUp, float Reach) { return HeartUp > 1.35f * Reach ? HeartUp - 1.35f * Reach : 0.0f; }
		inline float StepAt(float T) { return T < 0.30f ? 1.0f / 120.0f : 1.0f / 45.0f; }
		inline float StepFor(float T, float Owed, int MostSteps) { return CutEven(StepAt(T), Owed, MostSteps); }
	}

	/** A frost nova (docs/design/abilities.md "Frost nova"): a miasma's wide low box, over which a ring runs out as fast as the sim's. */
	namespace Nova
	{
		/** Seconds until the last of it has gone. */
		inline constexpr float Lasts = 4.2f;
		inline float CellOf(float Reach) { return 2.30f * Reach / static_cast<float>(Miasma::CellsWide); }
		inline float StepAt(float T) { return T < 0.9f ? 1.0f / 72.0f : 1.0f / 40.0f; }
		inline float StepFor(float T, float Owed, int MostSteps) { return CutEven(StepAt(T), Owed, MostSteps); }
		inline float FrontAt(float T, float Reach, float Speed) { return T * Speed < Reach ? T * Speed : Reach; }
		/** Metres a second it runs; 0 once it is as far as it goes. */
		inline float RunsAt(float T, float Reach, float Speed) { return T * Speed < Reach ? Speed : 0.0f; }
		/** 1 while it runs, then down to 0. */
		inline float RushAt(float T, float Reach, float Speed)
		{
			const float Past = T - Reach / (Speed > 0.1f ? Speed : 0.1f);
			return Past <= 0.0f ? 1.0f : std::exp(-Past / 0.35f);
		}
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
