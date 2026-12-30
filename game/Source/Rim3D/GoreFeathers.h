#pragma once

// Feathers knocked out of a wing (docs/design/blood.md "Feathers"): how many, how they fly, sink, lie, and their shape. Plain C++
// with no Unreal in it, so the cloud previews run the same rule (AFeatherSprayActor draws it in the game). Centimetres, seconds.

#include "GoreOrganShapes.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace gorefeather
{
	using goreshape::V3;

	/** A number from 0 to 1 that only depends on `n`. */
	inline float roll(std::uint32_t n)
	{
		n ^= n >> 16;
		n *= 0x7feb352dU;
		n ^= n >> 15;
		n *= 0x846ca68bU;
		n ^= n >> 16;
		return static_cast<float>(n & 0xffffffU) / 16777216.0f;
	}

	struct Feather
	{
		V3 at;
		V3 speed;
		float length = 7.0f;
		float width = 2.0f;
		float curl = 0.1f;   // how far its tip bends, of its length
		int cell = 5;        // on the wings' own feather sheet: 0 to 4 flight feathers, 5 and 6 the small ones
		float yaw = 0.0f;
		float turn = 0.0f;   // radians a second
		float phase = 0.0f;
		float beat = 5.0f;   // of its rocking, radians a second
		float rock = 0.7f;   // radians it rocks each way
		float sink = 80.0f;  // cm/s it falls once the throw is spent
		float spun = 0.0f;   // over its own shaft: tumbling while it is fast
		float own = 0.5f;    // its own shade
		float along = 0.5f;  // where on the wing it sat: the colour there
		float lies = 0.0f;   // 0 in the air to 1 flat on the ground
		bool bloody = false;
		bool down = false;
	};

	/** How many a hit knocks out: more the harder it was. A wing coming off sheds the most. */
	inline int countFor(float damage, bool wingOff)
	{
		return wingOff ? 54 : std::clamp(static_cast<int>(std::lround(1.0f + 0.5f * damage)), 2, 16);
	}

	/** Out of `at`, half with the blow and half all round. `reach`: how far from it they start (cm). `sharp`: cut and bloody. */
	inline void burst(std::vector<Feather>& out, const V3& at, const V3& dir, int count, float damage, float reach, bool wingOff, bool sharp, std::uint32_t seed)
	{
		for (int i = 0; i < count; ++i)
		{
			const std::uint32_t key = seed * 7919U + static_cast<std::uint32_t>(i) * 104729U;
			const auto r = [key](std::uint32_t n) { return roll(key + n * 15485863U); };
			Feather f;
			// Mostly the small ones that cover the wing; now and then, and more with a wing gone, a long one off its edge.
			const bool lng = r(1) < (wingOff ? 0.22f : 0.02f + 0.004f * std::min(damage, 30.0f));
			f.length = lng ? 20.0f + 18.0f * r(2) : 4.0f + 9.0f * r(2) * r(3);
			f.width = lng ? 4.2f + 1.6f * r(4) : f.length * (0.26f + 0.10f * r(4));
			f.cell = lng ? static_cast<int>(r(5) * 4.99f) : 5 + (r(5) < 0.4f ? 1 : 0);
			f.curl = (lng ? 0.05f : 0.14f) + 0.12f * r(6);
			const float a = 6.2831853f * r(7);
			const float z = 2.0f * r(8) - 1.0f;
			const float flat = std::sqrt(std::max(0.0f, 1.0f - z * z));
			const V3 round(std::cos(a) * flat, std::sin(a) * flat, z);
			const float share = i % 2 == 0 ? 0.9f : 0.25f;
			const float force = (90.0f + 9.0f * std::min(damage, 45.0f)) * (0.35f + 0.9f * r(9)) * (lng ? 0.7f : 1.0f);
			f.at = at + round * (reach * std::sqrt(r(10)));
			f.speed = (dir * share + round * 0.75f + V3(0.0f, 0.0f, 0.30f)) * force;
			f.yaw = 6.2831853f * r(11);
			f.turn = (r(12) - 0.5f) * 3.0f;
			f.phase = 6.2831853f * r(13);
			f.beat = lng ? 2.6f + 0.9f * r(14) : 3.6f + 2.4f * r(14);
			f.rock = 0.45f + 0.5f * r(15);
			f.sink = lng ? 105.0f + 35.0f * r(16) : 48.0f + 42.0f * r(16);
			f.spun = 6.2831853f * r(17);
			f.own = r(18);
			f.along = lng ? 0.4f + 0.5f * r(19) : 0.1f + 0.55f * r(19);
			f.bloody = r(20) < (wingOff ? 0.45f : sharp ? 0.35f : 0.10f);
			if (f.bloody)
			{
				f.sink *= 1.7f;  // wet, it drops
				f.rock *= 0.5f;
			}
			out.push_back(f);
		}
	}

	/** One step of its fall. `ground`: the height under a place. Returns whether any still moves. */
	template <class Ground>
	bool step(std::vector<Feather>& all, float seconds, const V3& wind, Ground&& ground)
	{
		bool moves = false;
		for (Feather& f : all)
		{
			if (f.down && f.lies >= 1.0f)
			{
				continue;
			}
			moves = true;
			if (f.down)
			{
				f.lies = std::min(1.0f, f.lies + seconds * 4.0f);
				continue;
			}
			f.phase += f.beat * seconds;
			// Next to no weight: the air has its throw within half a second, and then it sinks, sliding from side to side.
			const float side = f.rock * 85.0f * std::cos(f.phase);
			const V3 want(wind.x + std::cos(f.yaw) * side, wind.y + std::sin(f.yaw) * side, -f.sink * (0.65f + 0.7f * std::fabs(std::cos(f.phase))) + wind.z);
			const float hold = std::exp(-5.5f * seconds);
			f.speed = want + (f.speed - want) * hold;
			const float fast = std::min(1.0f, goreshape::length(f.speed - want) / 200.0f);
			f.spun += (14.0f * fast + 0.4f) * seconds;
			f.yaw += f.turn * seconds;
			f.at = f.at + f.speed * seconds;
			const float under = ground(f.at.x, f.at.y);
			if (f.at.z <= under + 0.5f)
			{
				f.at.z = under + 0.5f;
				f.down = true;
			}
		}
		return moves;
	}

	inline constexpr int kRows = 5;                  // of points down the shaft, three across
	inline constexpr int kPoints = (kRows + 1) * 3;
	inline constexpr int kTriangles = kRows * 4;

	/** Its points, normals and tangents now. `up`: the ground's own up where it lies. */
	inline void pose(const Feather& f, const V3& up, V3* points, V3* normals, V3* tangents)
	{
		using goreshape::cross;
		using goreshape::normalize;
		// In the air: the shaft rocks about level, the vane tumbles while it is still fast. Down: flat on the ground.
		const float air = 1.0f - f.lies;
		const V3 head(std::cos(f.yaw), std::sin(f.yaw), 0.0f);
		const float pitch = f.rock * std::sin(f.phase) * air;
		V3 shaft = normalize(head * std::cos(pitch) + V3(0.0f, 0.0f, std::sin(pitch)));
		V3 top = normalize(up + (V3(0.0f, 0.0f, 1.0f) - up) * air);
		V3 across = normalize(cross(shaft, top));
		top = cross(across, shaft);
		// Lying it keeps whichever face is nearer to up.
		const float whole = std::floor(f.spun / 3.14159265f + 0.5f) * 3.14159265f;
		const float over = whole + (f.spun - whole) * air;
		const V3 c2 = across * std::cos(over) + top * std::sin(over);
		const V3 n2 = top * std::cos(over) - across * std::sin(over);
		const float face = n2.z < 0.0f ? -1.0f : 1.0f;
		const float bend = f.curl * f.length;
		for (int i = 0; i <= kRows; ++i)
		{
			const float t = static_cast<float>(i) / static_cast<float>(kRows);
			for (int k = 0; k < 3; ++k)
			{
				const float x = (static_cast<float>(k) - 1.0f) * 0.5f;
				// Tip and quill stand off the ground, the belly of the bend lies on it.
				const float rise = bend * (2.0f * t - 1.0f) * (2.0f * t - 1.0f) * face + std::fabs(x) * f.width * 0.18f * face;
				points[i * 3 + k] = f.at + shaft * ((t - 0.45f) * f.length) + c2 * (x * f.width) + n2 * rise;
				normals[i * 3 + k] = normalize(n2 - shaft * (4.0f * (2.0f * t - 1.0f) * f.curl * face) - c2 * (x * 0.36f * face));
				tangents[i * 3 + k] = c2;
			}
		}
	}

	/** Where point `i` lies on the feather sheet (eight side by side, the quill at 0). */
	inline void uv(const Feather& f, int i, float& u, float& v)
	{
		u = (static_cast<float>(f.cell) + static_cast<float>(i % 3) * 0.5f) / 8.0f;
		v = static_cast<float>(i / 3) / static_cast<float>(kRows) * 0.985f + 0.005f;
	}

	inline void triangles(int first, std::vector<int>& out)
	{
		for (int i = 0; i < kRows; ++i)
		{
			for (int k = 0; k < 2; ++k)
			{
				const int a = first + i * 3 + k;
				for (const int v : {a, a + 1, a + 4, a, a + 4, a + 3})
				{
					out.push_back(v);
				}
			}
		}
	}
}
