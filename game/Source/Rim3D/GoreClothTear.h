#pragma once

// How clothes tear (sneed 2026-12-24: "the edges of clothes are sharp can you make it more frayed torn etc or less square cut
// like (materials vary) ... for all pawns of all types"; docs/design/body-health.md "Torn clothes"). One rule for every garment on
// every body, by what it is made of: woven cloth frays into loose threads, a knit stretches, rolls and runs, leather tears
// thick and ragged with a pale raw edge, a plate cracks into teeth and bends outwards. Used where a trunk bursts
// (GoreTorsoCap.h BandClip gives the torn edge) and round a cut limb (makeTornCuff), on the body and on the piece.
//
// Plain C++ with no Unreal types, like GoreCutShapes.h, so the cloud can build and render it. cm. Every point carries what
// M_ClothFray (GoreFrayShader.h) reads: which part and how far (Mesh::Part, Share), and a place in the cloth in cm (U, V).

#include "GoreOrganShapes.h"

#include <algorithm>
#include <functional>
#include <map>
#include <vector>

namespace goreshape
{
	enum class TearKind
	{
		Skin,     // (not cloth: the body itself)
		Woven,    // cloth
		Knit,     // T-shirts, wool hats
		Leather,  // leather and hide
		Plate,    // armour of metal, composite or wood
	};

	/**
	 * How far out a garment lies round a limb, by angle (the middle of each of `bins` equal steps from the front, x and y): the
	 * line drawn tight round its `points`. Leaves a direction as it is where the points don't go round the middle.
	 */
	inline void clothOutline(std::vector<V3> points, int bins, float* radius)
	{
		const auto turn = [](const V3& o, const V3& a, const V3& b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); };
		std::sort(points.begin(), points.end(), [](const V3& a, const V3& b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
		std::vector<V3> hull;
		for (int side = 0; side < 2; ++side)
		{
			const size_t start = hull.size();
			for (const V3& p : points)
			{
				while (hull.size() >= start + 2 && turn(hull[hull.size() - 2], hull.back(), p) <= 0.0f)
				{
					hull.pop_back();
				}
				hull.push_back(p);
			}
			if (!hull.empty())
			{
				hull.pop_back();
			}
			std::reverse(points.begin(), points.end());
		}
		for (int b = 0; b < bins && hull.size() > 2; ++b)
		{
			const float theta = 2.0f * kPi * (static_cast<float>(b) + 0.5f) / static_cast<float>(bins);
			const float dx = std::cos(theta), dy = std::sin(theta);
			for (size_t i = 0; i < hull.size(); ++i)
			{
				const V3& p = hull[i];
				const V3& q = hull[(i + 1) % hull.size()];
				const float from = dx * p.y - dy * p.x, to = dx * q.y - dy * q.x;
				if (from > 0.0f || to <= 0.0f)
				{
					continue;
				}
				const float f = from / (from - to);
				const float out = (p.x + (q.x - p.x) * f) * dx + (p.y + (q.y - p.y) * f) * dy;
				if (out > 0.0f)
				{
					radius[b] = out;
				}
			}
		}
	}

	/** GoreFrayShader.h's parts; each plus the material (0 woven, 1 knit, 2 leather, 3 plate). */
	namespace fraypart
	{
		inline constexpr float kFringe = 0.0f;  // a strip of loose threads along an edge; U along it, V out from it, share how long
		inline constexpr float kSheet = 10.0f;  // the cloth itself (a torn cuff); share how bloody
		inline constexpr float kSoak = 20.0f;   // blood soaked into cloth, drawn over it; share how far in from the stain's border (cm)
		inline constexpr float kRaw = 30.0f;    // the torn thickness of leather or a plate; share across it
		inline constexpr float kThread = 40.0f; // one loose thread; U along it
	}

	inline float tearMaterial(TearKind kind)
	{
		return kind == TearKind::Knit ? 1.0f : (kind == TearKind::Leather ? 2.0f : (kind == TearKind::Plate ? 3.0f : 0.0f));
	}

	/** Nearest and second nearest of one random point a cell, 3D. */
	inline void tearCells(const V3& p, uint32_t seed, float& first, float& second)
	{
		const int ix = static_cast<int>(std::floor(p.x)), iy = static_cast<int>(std::floor(p.y)), iz = static_cast<int>(std::floor(p.z));
		first = second = 9.0f;
		for (int x = ix - 1; x <= ix + 1; ++x)
		{
			for (int y = iy - 1; y <= iy + 1; ++y)
			{
				for (int z = iz - 1; z <= iz + 1; ++z)
				{
					const V3 at(x + hash3(x, y, z, seed), y + hash3(x, y, z, seed + 1u), z + hash3(x, y, z, seed + 2u));
					const float d = length(at - p);
					if (d < first)
					{
						second = first;
						first = d;
					}
					else if (d < second)
					{
						second = d;
					}
				}
			}
		}
	}

	/**
	 * How far back from a cut the cloth over it is torn away (cm): each material in its own shapes. `at`: the place, x and y round
	 * the body and z along the way the cut runs across; along z it hardly changes, or bits of cloth would float loose beside the edge.
	 */
	inline float clothRipped(const V3& at, float scale, uint32_t seed, TearKind kind)
	{
		if (kind == TearKind::Skin)
		{
			return 0.0f;
		}
		const float s = std::fmax(scale, 0.3f);
		const V3 p = V3(at.x, at.y, 0.1f * at.z) * (1.0f / s);
		const float wide = std::fmax(0.0f, noise(p * 0.16f, seed + 311u) - 0.42f);
		const float hand = noise(p * 0.6f, seed + 312u), finger = noise(p * 1.7f, seed + 316u), fine = noise(p * 3.6f, seed + 317u);
		switch (kind)
		{
		case TearKind::Knit:
		{
			// Soft scallops, and runs: narrow ladders up from the edge.
			const float ladder = std::fabs(noise(p * 0.45f, seed + 318u) - 0.5f);
			return scale * (0.3f + 5.0f * wide + 1.8f * hand + 5.5f * smooth(1.0f - ladder / 0.045f));
		}
		case TearKind::Leather:
			return scale * (0.3f + 6.0f * wide + 2.6f * std::fmax(0.0f, hand - 0.35f) + 1.3f * finger + 0.5f * fine);
		case TearKind::Plate:
		{
			// Bitten out between the points where cracks met: long teeth.
			float first = 0.0f, second = 0.0f;
			tearCells(p * 0.23f, seed + 319u, first, second);
			return scale * (0.2f + 3.0f * wide + 4.2f * std::fmin(1.0f, (second - first) * 1.9f) + 0.35f * fine);
		}
		default:
			// Tongues and nicks down to a few millimetres; the threads hang from those.
			return scale * (0.2f + 7.0f * wide + 2.4f * std::fmax(0.0f, hand - 0.38f) + 1.5f * std::fmax(0.0f, finger - 0.35f) + 0.7f * fine);
		}
	}

	/** How far cloth stands off its own place near a torn edge (cm along its normal), `back` cm behind the edge. */
	inline float tornLift(const V3& at, float back, float scale, uint32_t seed, TearKind kind)
	{
		const float s = std::fmax(scale, 0.3f);
		const V3 p = at * (1.0f / s);
		const float b = std::fmax(back, 0.0f) / s, own = noise(p * 0.3f, seed + 331u);
		switch (kind)
		{
		case TearKind::Woven: return scale * (0.12f + 1.1f * std::fmax(0.0f, own - 0.45f) + 0.25f * noise(p * 1.1f, seed + 332u)) * std::exp(-b / 1.4f);
		case TearKind::Knit: return scale * (0.25f + 0.55f * own) * std::exp(-b * b / 0.8f);
		case TearKind::Leather: return scale * (0.2f + 1.7f * std::fmax(0.0f, own - 0.35f)) * std::exp(-b / 2.2f);
		case TearKind::Plate: return scale * (0.35f + 2.6f * std::fmax(0.0f, own - 0.35f)) * std::exp(-b / 2.4f);
		default: return 0.0f;
		}
	}

	/** One stretch of a torn edge: its two points (numbers in the caller's list) in order round the piece. */
	struct TearEdge
	{
		int a = 0, b = 0;
		V3 inward;  // from the edge into the cloth (its triangle's third corner)
	};

	/** The torn edges of clothes as points: where, the cloth's normal. */
	struct TearLine
	{
		std::vector<V3> at;
		std::vector<V3> normal;
		std::vector<TearEdge> edges;
	};

	/**
	 * What stands on the torn edges of a garment, added to `m`: threads, loops or a raw thickness, all in M_ClothFray. `cloth` the
	 * garment's colour; `detail` 0 to 1, how much (many bodies bursting at once: less).
	 */
	inline void addTearTrim(Mesh& m, const TearLine& line, TearKind kind, const C4& cloth, float scale, uint32_t seed, float detail)
	{
		if (kind == TearKind::Skin || line.edges.empty())
		{
			return;
		}
		Rand rand(seed * 7u + 5u);
		for (int i = 0; i < 4; ++i)
		{
			rand.next();
		}
		const float own = tearMaterial(kind);
		const C4 red(0.15f, 0.012f, 0.010f, 0.3f);
		// Each point's way out of the cloth, smoothed over its two edges.
		std::vector<V3> out(line.at.size());
		for (const TearEdge& e : line.edges)
		{
			const V3 along = normalize(line.at[static_cast<size_t>(e.b)] - line.at[static_cast<size_t>(e.a)]);
			for (const int i : {e.a, e.b})
			{
				const V3& n = line.normal[static_cast<size_t>(i)];
				V3 away = cross(along, n);
				away = dot(away, e.inward) > 0.0f ? -away : away;
				out[static_cast<size_t>(i)] += normalize(away);
			}
		}
		// How far along the edge each point lies (walked edge to edge, so the pattern runs on).
		std::vector<float> run(line.at.size(), -1.0f);
		{
			std::multimap<int, int> next;
			for (size_t k = 0; k < line.edges.size(); ++k)
			{
				next.emplace(line.edges[k].a, static_cast<int>(k));
				next.emplace(line.edges[k].b, static_cast<int>(k));
			}
			float start = 0.0f;
			for (const TearEdge& first : line.edges)
			{
				if (run[static_cast<size_t>(first.a)] >= 0.0f)
				{
					continue;
				}
				start += 3.7f;
				int here = first.a;
				run[static_cast<size_t>(here)] = start;
				for (bool more = true; more;)
				{
					more = false;
					for (auto it = next.lower_bound(here); it != next.end() && it->first == here; ++it)
					{
						const TearEdge& e = line.edges[static_cast<size_t>(it->second)];
						const int there = e.a == here ? e.b : e.a;
						if (run[static_cast<size_t>(there)] < 0.0f)
						{
							run[static_cast<size_t>(there)] = run[static_cast<size_t>(here)] + length(line.at[static_cast<size_t>(there)] - line.at[static_cast<size_t>(here)]);
							start = run[static_cast<size_t>(there)];
							here = there;
							more = true;
							break;
						}
					}
				}
			}
		}
		const auto tint = [&](const V3& p) { return mix(cloth, red, 0.25f + 1.1f * noise(p * 0.35f, seed + 341u)); };
		// A point of a strip `far` cm out from edge point i, `up` cm off the cloth.
		const auto put = [&](int i, float far, float up, float along, float v, float part, float share)
		{
			const V3& p = line.at[static_cast<size_t>(i)];
			m.part = part;
			m.share = share;
			return m.add(p + normalize(out[static_cast<size_t>(i)]) * far + line.normal[static_cast<size_t>(i)] * up, tint(p), along, v);
		};
		const bool hard = kind == TearKind::Leather || kind == TearKind::Plate;
		const float thick = scale * (kind == TearKind::Plate ? 0.32f : 0.26f);
		for (const TearEdge& e : line.edges)
		{
			const float ra = run[static_cast<size_t>(e.a)];
			const float step = length(line.at[static_cast<size_t>(e.b)] - line.at[static_cast<size_t>(e.a)]);
			float rb = run[static_cast<size_t>(e.b)];
			rb = std::fabs(rb - ra) > 1.5f * step + 0.01f ? ra + step : rb;  // (where a loop closes)
			if (hard)
			{
				// The torn thickness: over the edge, bulging a little, and back under.
				static const float far[4] = {-0.06f, 0.10f, 0.05f, -0.9f}, deep[4] = {0.03f, -0.3f, -0.85f, -1.0f}, share[4] = {0.0f, 0.4f, 0.85f, 1.0f};
				int before[2] = {0, 0};
				for (int r = 0; r < 4; ++r)
				{
					const int a = put(e.a, far[r] * scale, deep[r] * thick, ra, share[r] * thick * 1.6f, fraypart::kRaw + own, share[r]);
					const int b = put(e.b, far[r] * scale, deep[r] * thick, rb, share[r] * thick * 1.6f, fraypart::kRaw + own, share[r]);
					if (r > 0)
					{
						m.tri(before[0], a, before[1]);
						m.tri(before[1], a, b);
					}
					before[0] = a;
					before[1] = b;
				}
			}
			if (kind != TearKind::Plate)
			{
				// The fringe: a strip whose threads the shader cuts out; it droops a little.
				const float reach = scale * (kind == TearKind::Woven ? 1.7f : (kind == TearKind::Knit ? 0.8f : 0.35f));
				int before[2] = {0, 0};
				for (int r = 0; r < 3; ++r)
				{
					const float f = 0.5f * r;
					const auto sag = [&](int i) { return reach * f * f * 1.2f * (noise(line.at[static_cast<size_t>(i)] * 0.8f, seed + 343u) - 0.5f); };
					const int a = put(e.a, reach * f - 0.12f, sag(e.a), ra, reach * f, fraypart::kFringe + own, reach);
					const int b = put(e.b, reach * f - 0.12f, sag(e.b), rb, reach * f, fraypart::kFringe + own, reach);
					if (r > 0)
					{
						m.tri(before[0], a, before[1]);
						m.tri(before[1], a, b);
					}
					before[0] = a;
					before[1] = b;
				}
			}
			// Single threads pulled out long, a hand's breadth apart in leather's stitching, thick in cloth.
			const float every = kind == TearKind::Woven ? 0.9f : (kind == TearKind::Knit ? 2.2f : 9.0f);
			if (kind == TearKind::Plate || rand.next() > detail * step / (every * scale))
			{
				continue;
			}
			const V3 n = line.normal[static_cast<size_t>(e.a)];
			V3 dir = normalize(normalize(out[static_cast<size_t>(e.a)]) + n * rand.range(-0.1f, 0.5f));
			const V3 turn = normalize(V3(rand.range(-1.0f, 1.0f), rand.range(-1.0f, 1.0f), rand.range(-1.3f, 0.6f)));
			const float longest = scale * (rand.next() < 0.12f ? rand.range(4.0f, 7.5f) : rand.range(0.9f, 3.2f));
			const float half = scale * rand.range(0.022f, 0.040f), wiggle = rand.range(1.5f, 4.0f), phase = rand.range(0.0f, 6.0f);
			const C4 colour = tint(line.at[static_cast<size_t>(e.a)] + V3(3.0f * rand.next(), 0.0f, 0.0f));
			V3 p = line.at[static_cast<size_t>(e.a)] - dir * 0.2f;
			constexpr int links = 6;
			int before[3] = {0, 0, 0};
			m.part = fraypart::kThread + own;
			for (int r = 0; r <= links; ++r)
			{
				const float t = static_cast<float>(r) / links;
				const V3 side = normalize(cross(dir, turn), V3(1, 0, 0)), up = cross(side, dir);
				const float w = half * (r == links ? 0.3f : 1.0f);
				m.share = t;
				int ring[3];
				for (int c = 0; c < 3; ++c)
				{
					const float a = 2.0f * kPi * c / 3.0f;
					ring[c] = m.add(p + side * (w * std::cos(a)) + up * (w * std::sin(a)), colour, t * longest, 0.1f * c);
				}
				if (r > 0)
				{
					for (int c = 0; c < 3; ++c)
					{
						const int d = (c + 1) % 3;
						m.tri(before[c], before[d], ring[c]);
						m.tri(before[d], ring[d], ring[c]);
					}
				}
				std::copy(ring, ring + 3, before);
				dir = normalize(dir + turn * 0.22f + side * (0.45f * std::sin(wiggle * r + phase)));
				p += dir * (longest / links);
			}
		}
		m.part = 0.0f;
		m.share = 0.0f;
	}

	/**
	 * A sleeve or trouser leg torn off with the limb under it: a short tube of the cloth, from `under` cm behind the cut to a ragged
	 * edge past it, with what hangs on that edge. `edge(theta)`: how far out and how high the cloth lies there (Z out of the cut).
	 */
	inline Mesh makeTornCuff(const std::function<void(float, float&, float&)>& edge, TearKind kind, const C4& cloth, float scale, uint32_t seed, float under = 3.5f, float detail = 1.0f)
	{
		Mesh m;
		constexpr int cols = 112, rows = 10;
		const float own = tearMaterial(kind);
		const C4 red(0.15f, 0.012f, 0.010f, 0.3f);
		TearLine line;
		std::vector<int> grid(static_cast<size_t>(rows * cols));
		std::vector<V3> above(static_cast<size_t>(cols));
		for (int c = 0; c < cols; ++c)
		{
			const float theta = 2.0f * kPi * c / cols;
			float r = 5.0f, z = 0.0f;
			edge(theta, r, z);
			const V3 round(std::cos(theta), std::sin(theta), 0.0f);
			const V3 place = V3(round.x * r, round.y * r, z);
			// Hanging up to 2.6 cm past the cut and torn back from there, never to the cut itself: the garment under it ends in a straight line.
			const float torn = clothRipped(V3(place.x, place.y, 370.0f), scale, seed, kind) / scale;
			const float top = z + scale * (2.6f - 2.3f * (1.0f - std::exp(-0.6f * torn)));
			for (int k = 0; k < rows; ++k)
			{
				const float f = static_cast<float>(k) / (rows - 1);
				const float h = lerpf(z - under * scale, top, 1.0f - (1.0f - f) * (1.0f - f));
				const float back = top - h;
				const float lift = tornLift(V3(place.x, place.y, 37.0f), back, scale, seed, kind);
				const float crease = 0.10f * scale * (noise(V3(place.x * 0.7f, place.y * 0.7f, h * 0.4f), seed + 351u) - 0.5f);
				// Above the cut it goes in under the garment, sooner in some places than in others: no cuff standing round the limb.
				const float above0 = z - 0.3f * scale - h;
				const float tuck = above0 > 0.0f ? above0 * (0.18f + 0.55f * noise(V3(place.x * 0.9f, place.y * 0.9f, 11.0f), seed + 353u)) : 0.0f;
				const V3 p = round * (r + crease + lift - tuck) + V3(0.0f, 0.0f, h);
				m.part = fraypart::kSheet + own;
				m.share = clamp01(1.15f - back / (scale * (4.0f + 5.0f * noise(V3(place.x * 0.4f, place.y * 0.4f, 5.0f), seed + 352u))));
				grid[static_cast<size_t>(k * cols + c)] = m.add(p, mix(cloth, red, 0.75f * m.share), theta * r, h);
				if (k == rows - 1)
				{
					line.at.push_back(p);
					line.normal.push_back(round);
				}
				if (k == rows - 2)
				{
					above[static_cast<size_t>(c)] = p;
				}
			}
		}
		for (int k = 0; k + 1 < rows; ++k)
		{
			for (int c = 0; c < cols; ++c)
			{
				const int d = (c + 1) % cols;
				const int a = grid[static_cast<size_t>(k * cols + c)], b = grid[static_cast<size_t>(k * cols + d)];
				const int e = grid[static_cast<size_t>((k + 1) * cols + c)], f = grid[static_cast<size_t>((k + 1) * cols + d)];
				m.tri(a, b, e);
				m.tri(b, f, e);
			}
		}
		for (int c = 0; c < cols; ++c)
		{
			TearEdge e;
			e.a = c;
			e.b = (c + 1) % cols;
			e.inward = V3(0.0f, 0.0f, -1.0f);
			line.edges.push_back(e);
		}
		addTearTrim(m, line, kind, cloth, scale, seed, detail);
		m.computeNormals();
		return m;
	}
}
