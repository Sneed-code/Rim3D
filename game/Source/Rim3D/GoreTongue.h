#pragma once

#include "GoreOrganShapes.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

/**
 * A tongue for a severed head whose model has none (people have only teeth; most animals too). It lies over the lower teeth and
 * out between the lips, and comes with what it does as it hangs and lolls: how far each point goes when either is fully on, which
 * the rule for loose things (colony::loose, "hangs") then puts on by gravity. Plain C++, centimetres; nothing of a race in it: the
 * bed is measured from the head's own lower jaw. Docs: docs/design/loose-things.md, "What hangs".
 */
namespace goreshape
{
	/** Where a tongue lies, measured on the shut mouth. */
	struct TongueBed
	{
		V3 lip;                // the top of the lower lip, in the middle
		V3 ahead{0, -1, 0};    // out of the mouth
		V3 up{0, 0, 1};
		float half = 2.0f;     // half the width of the mouth there
		float deep = 7.0f;     // from the lip back to where the tongue is rooted
		bool good = false;
	};

	/** The bed from the points that go with the lower jaw (its skin and teeth). */
	inline TongueBed measureTongueBed(const std::vector<V3>& jaw, const V3& ahead, const V3& up)
	{
		TongueBed bed;
		bed.ahead = normalize(ahead);
		bed.up = normalize(up - bed.ahead * dot(up, bed.ahead));
		if (jaw.size() < 12)
		{
			return bed;
		}
		const V3 across = cross(bed.ahead, bed.up);
		float back = 1e9f, front = -1e9f, left = 1e9f, right = -1e9f;
		for (const V3& p : jaw)
		{
			back = std::min(back, dot(p, bed.ahead));
			front = std::max(front, dot(p, bed.ahead));
			left = std::min(left, dot(p, across));
			right = std::max(right, dot(p, across));
		}
		const float length = std::max(front - back, 0.5f);
		const float middle = 0.5f * (left + right);
		// The front of it, in the middle: its highest point there is the lip's (or the front teeth's) edge.
		const float zone = front - 0.35f * length;
		const float slice = 0.16f * (right - left);
		float top = -1e9f;
		for (const V3& p : jaw)
		{
			if (dot(p, bed.ahead) > zone && std::fabs(dot(p, across) - middle) < slice)
			{
				top = std::max(top, dot(p, bed.up));
			}
		}
		if (top < -1e8f)
		{
			return bed;
		}
		const float edge = 0.12f * (right - left);
		float lip = -1e9f, wide = 0.0f;
		for (const V3& p : jaw)
		{
			const float off = std::fabs(dot(p, across) - middle);
			if (dot(p, bed.up) > top - edge && off < slice)
			{
				lip = std::max(lip, dot(p, bed.ahead));
			}
		}
		for (const V3& p : jaw)
		{
			if (dot(p, bed.up) > top - 1.6f * edge && dot(p, bed.ahead) > lip - 0.12f * (right - left))
			{
				wide = std::max(wide, std::fabs(dot(p, across) - middle));
			}
		}
		bed.lip = bed.ahead * lip + bed.up * top + across * middle;
		bed.half = std::min(std::max(wide, 0.13f * (right - left)), 0.26f * (right - left));
		bed.deep = std::min(std::max(3.4f * bed.half, 2.0f), 0.85f * length + 1.5f * bed.half);
		bed.good = true;
		return bed;
	}

	struct Tongue
	{
		Mesh mesh;
		std::vector<V3> hang;     // where each point goes when it hangs right down over the lip
		std::vector<V3> loll;     // and when it falls right over to the side (cross(ahead, up))
		std::vector<float> rides; // how much of the jaw's own movement it takes
		V3 tip, tipHangs, tipLolls;
	};

	inline Tongue makeTongue(const TongueBed& bed, uint32_t seed)
	{
		constexpr int kRings = 26, kRound = 18;
		constexpr float kLip = 0.5f;  // the share of it that is behind the lip
		Tongue t;
		const V3 across = cross(bed.ahead, bed.up);
		const float half = 0.64f * bed.half;
		const float thick = 0.46f * half;
		// Its middle line, ahead and up from the lip: a slack one just over the lip, and one that hangs.
		const auto line = [&](float droop, std::vector<V3>& out)
		{
			out.resize(kRings);
			const float beyond = half * lerpf(0.95f, 2.0f, droop);
			float x = 0.0f, z = 0.55f * thick;
			const int first = static_cast<int>(kLip * (kRings - 1));
			for (int i = 0; i < kRings; ++i)
			{
				const float s = static_cast<float>(i) / (kRings - 1);
				if (i <= first)
				{
					// From its root up over the lower teeth.
					const float k = s / kLip;
					out[i] = V3(-bed.deep * (1.0f - k), 0.0f, 0.55f * thick - (0.9f * half) * std::pow(1.0f - k, 1.6f) + 0.35f * thick * std::sin(kPi * k));
					continue;
				}
				const float k = (s - kLip) / (1.0f - kLip);
				const float angle = lerpf(lerpf(0.05f, 0.75f, smooth(k * 1.5f)), lerpf(0.35f, 1.62f, smooth(k * 2.2f)), droop);
				const float step = beyond / static_cast<float>(kRings - 1 - first);
				x += std::cos(angle) * step;
				z -= std::sin(angle) * step;
				out[i] = V3(x, 0.0f, z);
			}
		};
		std::vector<V3> slack, down;
		line(0.0f, slack);
		line(1.0f, down);
		const auto skin = [&](const std::vector<V3>& path, int i, int j, float& flat, float& over)
		{
			const V3 way = normalize(path[std::min(i + 1, kRings - 1)] - path[std::max(i - 1, 0)], V3(1, 0, 0));
			const V3 out(-way.z, 0.0f, way.x);
			const float s = static_cast<float>(i) / (kRings - 1);
			const float a = 2.0f * kPi * static_cast<float>(j) / kRound;
			const float round = clamp01((s - 0.80f) / 0.20f);
			const float tip = std::sqrt(std::max(0.0f, 1.0f - std::pow(round, 2.4f)));
			const float w = std::max(half * lerpf(0.86f, 1.0f, std::sin(kPi * clamp01(s * 1.05f))) * tip, 0.02f);
			const float c = std::cos(a), q = std::sin(a);
			flat = (c < 0.0f ? -1.0f : 1.0f) * std::pow(std::fabs(c), 0.85f);
			over = q;
			float h = thick * lerpf(1.0f, 0.62f, s) * std::max(tip, 0.10f) * (q > 0.0f ? 0.55f : 0.45f) * (q < 0.0f ? -1.0f : 1.0f) * std::pow(std::fabs(q), 0.8f);
			h -= (q > 0.0f ? 0.20f : 0.06f) * thick * std::exp(-(flat * flat) / 0.03f) * smooth(s * 8.0f) * smooth((1.0f - s) * 6.0f);  // its groove
			h += 0.10f * flat * flat * w * (1.0f - s);
			V3 p = path[i] + out * h;
			p.y = flat * w;
			// Dead flesh is never even.
			const V3 grain(p.x * 1.1f + 7.0f * s, p.y * 1.1f, static_cast<float>(j) * 0.2f);
			p += out * (0.05f * thick * fbm(grain, seed, 2));
			return p;
		};
		const auto place = [&](const V3& p) { return bed.lip + bed.ahead * p.x + across * p.y + bed.up * p.z; };
		const auto turned = [&](const V3& p) { return bed.ahead * p.x + across * p.y + bed.up * p.z; };
		for (int i = 0; i < kRings; ++i)
		{
			const float s = static_cast<float>(i) / (kRings - 1);
			const float past = clamp01((s - 0.72f * kLip) / (1.0f - 0.72f * kLip));
			for (int j = 0; j < kRound; ++j)
			{
				float flat = 0.0f, over = 0.0f;
				const V3 a = skin(slack, i, j, flat, over);
				const V3 b = skin(down, i, j, flat, over);
				// Deep red at its root, paler and wet towards the tip, darker beneath, its groove in shadow, mottled as it dries.
				C4 c = mix(C4(0.30f, 0.060f, 0.052f, 0.03f), C4(0.44f, 0.135f, 0.120f, 0.06f), smooth(s * 1.3f));
				c = scaled(c, over > 0.0f ? 1.0f : 0.78f);
				c = scaled(c, 1.0f - 0.45f * std::exp(-(flat * flat) / 0.012f) * clamp01(over));
				const float spots = fbm(V3(a.x * 3.4f, a.y * 3.4f, over * 2.0f), seed + 5u, 3);
				c = mix(c, C4(0.24f, 0.05f, 0.075f, 0.04f), 0.45f * clamp01(spots * 1.8f));
				c = bloodied(c, a, seed + 9u, 0.30f);
				t.mesh.add(place(a), c, s, static_cast<float>(j) / kRound);
				t.hang.push_back(turned(b - a));
				const float loll = std::pow(past, 1.35f) * half;
				t.loll.push_back(across * (0.95f * loll) + bed.up * (-0.22f * loll * flat));
				t.rides.push_back(smooth(0.25f + s * 1.6f));
			}
		}
		for (int i = 0; i + 1 < kRings; ++i)
		{
			for (int j = 0; j < kRound; ++j)
			{
				const int k = (j + 1) % kRound;
				const int a = i * kRound + j, b = i * kRound + k, c = (i + 1) * kRound + j, d = (i + 1) * kRound + k;
				t.mesh.tri(a, c, b);
				t.mesh.tri(b, c, d);
			}
		}
		const int last = (kRings - 1) * kRound;
		for (int j = 1; j + 1 < kRound; ++j)
		{
			t.mesh.tri(0, j, j + 1);
			t.mesh.tri(last, last + j + 1, last + j);
		}
		t.mesh.computeNormals();
		// Wound outwards whichever hand its frame has.
		const V3 test = t.mesh.N[static_cast<size_t>(kRound * 8 + kRound / 4)];
		if (dot(test, bed.up) < 0.0f)
		{
			for (size_t i = 0; i + 2 < t.mesh.T.size(); i += 3)
			{
				std::swap(t.mesh.T[i + 1], t.mesh.T[i + 2]);
			}
			t.mesh.computeNormals();
		}
		const auto middle = [&](const std::vector<V3>& of)
		{
			V3 sum;
			for (int j = 0; j < kRound; ++j)
			{
				sum += of[static_cast<size_t>(last + j)] * (1.0f / kRound);
			}
			return sum;
		};
		t.tip = middle(t.mesh.P);
		t.tipHangs = middle(t.hang);
		t.tipLolls = middle(t.loll);
		return t;
	}
}
