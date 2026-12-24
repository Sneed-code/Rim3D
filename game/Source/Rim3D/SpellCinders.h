#pragma once

// Cinders: burning crumbs a fire throws out, glowing, bouncing and going out one by one (docs/design/abilities.md "Cinders").
// Plain C++, so tools/spellfx/cinders.cpp shows the same flight in the cloud. Metres, seconds, z up. All of them are one small
// loop and one mesh: a few hundred cost a fraction of what a single person's skeleton does.

#include <cmath>
#include <cstdint>
#include <vector>

namespace spellcinders
{
	struct Cinder
	{
		float X = 0.0f, Y = 0.0f, Z = 0.0f;
		float VX = 0.0f, VY = 0.0f, VZ = 0.0f;
		float Heat = 1.0f;    // 1 white-hot, 0 out
		float Size = 0.012f;  // half as wide as it glows
		float Cools = 0.5f;   // of its heat a second
		float Drag = 0.5f;    // a second: a crumb flies on, a flake is stopped by the air and carried up
		float Phase = 0.0f;
		float Age = 0.0f;
		bool bLies = false;
	};

	/** How much of it is seen: still inside the fire that throws it out, nothing. */
	inline float Shows(const Cinder& C)
	{
		return C.Age <= 0.03f ? 0.0f : C.Age >= 0.16f ? 1.0f : (C.Age - 0.03f) / 0.13f;
	}

	/** A cloud of fire in the way of the eye: its middle, half its width, half its height. */
	struct Veil
	{
		float X = 0.0f, Y = 0.0f, Z = 0.0f;
		float Half = 0.0f, Tall = 0.0f;
	};

	/** How much of one is left to see past a cloud: nothing of those inside or behind it, all of those before or beside it. */
	inline float Past(const Cinder& C, const Veil& V, float EyeX, float EyeY, float EyeZ)
	{
		if (V.Half <= 0.01f || V.Tall <= 0.01f)
		{
			return 1.0f;
		}
		// Squeezed so that the cloud is a ball of one metre round the origin: the nearest the line of sight comes to its middle.
		const float AX = (EyeX - V.X) / V.Half, AY = (EyeY - V.Y) / V.Half, AZ = (EyeZ - V.Z) / V.Tall;
		const float BX = (C.X - V.X) / V.Half - AX, BY = (C.Y - V.Y) / V.Half - AY, BZ = (C.Z - V.Z) / V.Tall - AZ;
		const float Way = BX * BX + BY * BY + BZ * BZ;
		const float U = std::fmin(1.0f, std::fmax(0.0f, -(AX * BX + AY * BY + AZ * BZ) / std::fmax(Way, 1.0e-6f)));
		const float PX = AX + BX * U, PY = AY + BY * U, PZ = AZ + BZ * U;
		const float Near = std::sqrt(PX * PX + PY * PY + PZ * PZ);
		return std::fmin(1.0f, std::fmax(0.0f, (Near - 0.75f) / 0.25f));
	}

	struct Dice
	{
		uint32_t State;
		float Next()
		{
			State ^= State << 13;
			State ^= State >> 17;
			State ^= State << 5;
			return static_cast<float>(State & 0xffffffu) / 16777216.0f;
		}
		float Between(float A, float B) { return A + (B - A) * Next(); }
	};

	/** What a burst that reaches `Radius` metres flings out: crumbs in long arcs, a skirt of sparks low over the ground, flakes that ride the heat up. */
	inline void Fling(std::vector<Cinder>& Out, float X, float Y, float Z, float Radius, int Count, Dice& Luck)
	{
		const float Root = std::sqrt(Radius / 4.5f);
		for (int I = 0; I < Count; ++I)
		{
			Cinder C;
			const float Kind = Luck.Next();
			const float Turn = Luck.Between(0.0f, 6.2831853f);
			const float Fast = Luck.Next();
			float Up;
			float Speed;
			if (Kind < 0.45f)
			{
				Up = Luck.Between(0.45f, 1.35f);
				Speed = (7.0f + 13.0f * Fast * Fast) * Root;
				C.Drag = 0.35f;
				C.Size = Luck.Between(0.010f, 0.024f);
				C.Cools = Luck.Between(0.22f, 0.50f);
			}
			else if (Kind < 0.75f)
			{
				Up = Luck.Between(0.04f, 0.40f);
				Speed = (10.0f + 16.0f * Fast) * Root;
				C.Drag = 1.1f;
				C.Size = Luck.Between(0.006f, 0.013f);
				C.Cools = Luck.Between(0.6f, 1.6f);
			}
			else
			{
				Up = Luck.Between(0.6f, 1.5f);
				Speed = (4.0f + 7.0f * Fast) * Root;
				C.Drag = 2.6f;
				C.Size = Luck.Between(0.006f, 0.014f);
				C.Cools = Luck.Between(0.20f, 0.42f);
			}
			C.VX = std::cos(Turn) * std::cos(Up) * Speed;
			C.VY = std::sin(Turn) * std::cos(Up) * Speed;
			C.VZ = std::sin(Up) * Speed;
			const float Off = 0.25f * Radius * Luck.Next();
			C.X = X + std::cos(Turn) * Off;
			C.Y = Y + std::sin(Turn) * Off;
			C.Z = Z + 0.15f + 0.4f * Luck.Next();
			C.Heat = Luck.Between(0.75f, 1.0f);
			C.Phase = Luck.Between(0.0f, 100.0f);
			Out.push_back(C);
		}
	}

	/** One that comes off a burning ball in flight. */
	inline Cinder Shed(float X, float Y, float Z, float VX, float VY, float VZ, float Ball, Dice& Luck)
	{
		Cinder C;
		C.X = X + Luck.Between(-Ball, Ball);
		C.Y = Y + Luck.Between(-Ball, Ball);
		C.Z = Z + Luck.Between(-Ball, Ball);
		const float Keep = Luck.Between(0.25f, 0.75f);
		C.VX = VX * Keep + Luck.Between(-1.6f, 1.6f);
		C.VY = VY * Keep + Luck.Between(-1.6f, 1.6f);
		C.VZ = VZ * Keep + Luck.Between(-1.2f, 2.0f);
		C.Drag = Luck.Between(0.8f, 2.4f);
		C.Size = Luck.Between(0.005f, 0.012f);
		C.Cools = Luck.Between(0.6f, 1.5f);
		C.Heat = Luck.Between(0.7f, 1.0f);
		C.Phase = Luck.Between(0.0f, 100.0f);
		return C;
	}

	/** Moves them on; Ground(x, y) is how high the ground is there, Solid(x, y, z) whether something stands there that it bounces off. Those that have gone out are taken away. */
	template <typename TGround, typename TSolid>
	void Step(std::vector<Cinder>& All, float Dt, const TGround& Ground, const TSolid& Solid)
	{
		size_t Kept = 0;
		for (size_t I = 0; I < All.size(); ++I)
		{
			Cinder C = All[I];
			C.Age += Dt;
			C.Heat -= C.Cools * Dt * (C.bLies ? 0.75f : 1.0f);
			if (C.Heat <= 0.0f)
			{
				continue;
			}
			if (!C.bLies)
			{
				// Falling, slowed by the air, tossed about by it; what is light and hot is carried up.
				const float Slow = std::exp(-C.Drag * Dt);
				const float Light = C.Drag > 2.0f ? 1.0f : 0.0f;
				C.Phase += Dt;
				const float Toss = (0.8f + 2.6f * Light) * Dt;
				C.VX = C.VX * Slow + Toss * std::sin(C.Phase * 5.1f + C.Y * 1.7f);
				C.VY = C.VY * Slow + Toss * std::sin(C.Phase * 4.3f + C.X * 1.9f + 2.0f);
				C.VZ = C.VZ * Slow + ((Light > 0.0f ? -9.81f * 0.18f + 6.0f * C.Heat : -9.81f)) * Dt;
				// One way at a time, so that it comes back off the side it met; one that began inside something flies free.
				const bool bIn = Solid(C.X, C.Y, C.Z);
				if (!bIn && Solid(C.X + C.VX * Dt, C.Y, C.Z)) { C.VX *= -0.35f; } else { C.X += C.VX * Dt; }
				if (!bIn && Solid(C.X, C.Y + C.VY * Dt, C.Z)) { C.VY *= -0.35f; } else { C.Y += C.VY * Dt; }
				if (!bIn && Solid(C.X, C.Y, C.Z + C.VZ * Dt)) { C.VZ *= -0.35f; } else { C.Z += C.VZ * Dt; }
				const float Floor = Ground(C.X, C.Y) + 0.012f;
				if (C.Z < Floor)
				{
					// It hops once or twice, sheds heat doing it, then lies and glows.
					C.Z = Floor;
					C.VZ = -C.VZ * 0.34f;
					C.VX *= 0.55f;
					C.VY *= 0.55f;
					C.Heat -= 0.04f;
					C.bLies = C.VZ < 0.7f;
				}
			}
			All[Kept++] = C;
		}
		All.resize(Kept);
	}
}
