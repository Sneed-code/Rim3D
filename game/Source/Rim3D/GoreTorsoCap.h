#pragma once

// The cut faces of a burst torso's five chunks (GoreTorso.cpp; docs/design/body-health.md "Trunks burst"). sneed,
// 2026-12-02: "break it into 5 chunks with good gore interior that's realistic: pelvis, breasts / upper and three parts
// in the middle". Each chunk is a band of the body's own skin and clothes; every open edge of its skin (the torn cuts
// between bands, the neck, the arm and leg sockets) is closed by a cap drawn as a cross-section of a real trunk at that
// height: skin, the yellow fat under it, the muscle wall, the spine at the back with its cord, the aorta and vena cava in
// front of it, ribs and lung in the chest, coils of gut in the belly, all torn, wet and bulging a little out of the cut.
//
// Plain C++ with no Unreal types, like GoreOrganShapes.h, so the cloud can build and render it
// (tools/gore_organs_preview.cpp draws caps on a test torso). Sizes in cm of a grown man, scaled by `scale`. Triangles
// wind so that cross(p1 - p0, p2 - p0) points out of the chunk (GoreTorso.cpp swaps two corners for Unreal).

#include "GoreClothTear.h"
#include "GoreCutShapes.h"
#include "GoreOrganShapes.h"

#include <algorithm>
#include <array>
#include <map>
#include <vector>

namespace goreshape
{
	/** Which cross-section a cap shows. The four cuts between bands go from the pelvis up. */
	enum class CapKind
	{
		Pelvic,      // pelvis | lower belly: the hip bones' crests at the sides, coils of gut, psoas by the spine
		Belly,       // the navel: gut coils filling it, a thick fat apron in front
		UpperBelly,  // under the ribs: gut, the rib margin's ends at the sides, the bottom of the lungs at the back
		Chest,       // under the breasts: ribs all round, the sternum, lung either side, a dark hole where the heart was
		Neck,        // the neck's base: windpipe, gullet, the spine and its cord, the neck's muscles
		Limb,        // an arm or leg socket: muscle round a broken bone end
	};

	/** The trunk's frame at a cap. All world space; `normal` points out of the chunk, away from what is left. */
	struct CapFrame
	{
		V3 normal = V3(0, 0, 1);
		V3 front = V3(1, 0, 0);  // the way the belly faces
		V3 left = V3(0, 1, 0);   // the body's own left
		V3 spine = V3(0, 0, 0);  // where the spine's bone line crosses the cut (any point on it near the cap)
		float scale = 1.0f;
		C4 skin = C4(0.45f, 0.26f, 0.2f, 0.3f);  // the body's, for the outside of the torn flaps
		float detail = 1.0f;                       // 0 to 1: how much hangs out of it (many bursting at once: less)
	};

	/**
	 * The closed loops of a triangle set's open edges: each a list of vertex indices in order. Corners are indices into
	 * one welded vertex list (a seam's split corners already joined). Edges used by one triangle only are open; loops
	 * follow the triangles' own winding. Open chains that don't close are left out.
	 */
	inline std::vector<std::vector<int>> boundaryLoops(const std::vector<int>& tris)
	{
		std::map<std::pair<int, int>, int> uses;
		for (size_t t = 0; t + 2 < tris.size(); t += 3)
		{
			for (int k = 0; k < 3; ++k)
			{
				const int a = tris[t + k];
				const int b = tris[t + (k + 1) % 3];
				if (a != b)
				{
					uses[{std::min(a, b), std::max(a, b)}] += 1;
				}
			}
		}
		// Edges used an odd number of times always make up closed loops, however the triangles run and wherever three meet at one
		// edge (following the triangles' own direction lost whole hips to a single flipped sliver).
		std::multimap<int, int> next;  // both ways
		for (const auto& [edge, count] : uses)
		{
			if (count % 2 != 0)
			{
				next.emplace(edge.first, edge.second);
				next.emplace(edge.second, edge.first);
			}
		}
		const auto drop = [&next](int from, int to)
		{
			for (auto it = next.lower_bound(from); it != next.end() && it->first == from; ++it)
			{
				if (it->second == to)
				{
					next.erase(it);
					return;
				}
			}
		};
		std::vector<std::vector<int>> loops;
		while (!next.empty())
		{
			std::vector<int> path{next.begin()->first};
			std::map<int, size_t> on{{path[0], 0}};
			for (auto it = next.find(path.back()); it != next.end(); it = next.find(path.back()))
			{
				const int from = path.back();
				const int to = it->second;
				next.erase(it);
				drop(to, from);
				const auto seen = on.find(to);
				if (seen == on.end())
				{
					on.emplace(to, path.size());
					path.push_back(to);
					continue;
				}
				// Back on its own way: that much is a loop (two that only touch at a point come out as two).
				const size_t first = seen->second;
				if (path.size() - first >= 3)
				{
					loops.emplace_back(path.begin() + static_cast<std::ptrdiff_t>(first), path.end());
				}
				for (size_t i = first + 1; i < path.size(); ++i)
				{
					on.erase(path[i]);
				}
				path.resize(first + 1);
			}
		}
		return loops;
	}

	/** A loop's normal (Newell's), not normalised: its length is twice the area it closes. */
	inline V3 loopNormal(const std::vector<V3>& loop)
	{
		V3 n;
		for (size_t i = 0; i < loop.size(); ++i)
		{
			const V3& a = loop[i];
			const V3& b = loop[(i + 1) % loop.size()];
			n.x += (a.y - b.y) * (a.z + b.z);
			n.y += (a.z - b.z) * (a.x + b.x);
			n.z += (a.x - b.x) * (a.y + b.y);
		}
		return n;
	}

	inline float loopLength(const std::vector<V3>& loop)
	{
		float sum = 0.0f;
		for (size_t i = 0; i < loop.size(); ++i)
		{
			sum += length(loop[(i + 1) % loop.size()] - loop[i]);
		}
		return sum;
	}

	/** True if `p` (in the loop's plane, seen along `normal`) lies inside the loop. */
	inline bool loopContains(const std::vector<V3>& loop, const V3& normal, const V3& p)
	{
		const V3 n = normalize(normal);
		const V3 u = normalize(cross(std::fabs(n.z) < 0.9f ? V3(0, 0, 1) : V3(1, 0, 0), n));
		const V3 v = cross(n, u);
		bool inside = false;
		for (size_t i = 0, j = loop.size() - 1; i < loop.size(); j = i++)
		{
			const float xi = dot(loop[i] - p, u), yi = dot(loop[i] - p, v);
			const float xj = dot(loop[j] - p, u), yj = dot(loop[j] - p, v);
			if ((yi > 0.0f) != (yj > 0.0f) && 0.0f < (xj - xi) * (0.0f - yi) / (yj - yi) + xi)
			{
				inside = !inside;
			}
		}
		return inside;
	}

	namespace capdetail
	{
		inline const C4 kDermis(0.42f, 0.10f, 0.07f, 0.10f);
		inline const C4 kFascia(0.40f, 0.17f, 0.13f, 0.10f);
		inline const C4 kMuscleDark(0.17f, 0.012f, 0.009f, 0.03f);
		inline const C4 kSpongy(0.36f, 0.12f, 0.07f, 0.10f);
		inline const C4 kGutLumen(0.09f, 0.03f, 0.015f, 0.02f);

		/** Distance to the nearest of a jittered grid of points in the plane (cells `cell` wide), and the second nearest. */
		inline void worley(float x, float y, float cell, uint32_t seed, float& d1, float& d2, int& id)
		{
			const int cx = static_cast<int>(std::floor(x / cell));
			const int cy = static_cast<int>(std::floor(y / cell));
			d1 = 1e9f;
			d2 = 1e9f;
			id = 0;
			for (int i = -1; i <= 1; ++i)
			{
				for (int j = -1; j <= 1; ++j)
				{
					const float px = (cx + i + 0.15f + 0.7f * hash3(cx + i, cy + j, 1, seed)) * cell;
					const float py = (cy + j + 0.15f + 0.7f * hash3(cx + i, cy + j, 2, seed)) * cell;
					const float d = std::sqrt((x - px) * (x - px) + (y - py) * (y - py));
					if (d < d1)
					{
						d2 = d1;
						d1 = d;
						id = (cx + i) * 7919 + (cy + j);
					}
					else if (d < d2)
					{
						d2 = d;
					}
				}
			}
		}

		/** An ellipse's "radius" of a point: 1 on its edge. */
		inline float ellipse(float x, float y, float cx, float cy, float rx, float ry)
		{
			const float dx = (x - cx) / rx;
			const float dy = (y - cy) / ry;
			return std::sqrt(dx * dx + dy * dy);
		}

		/** What lies at a point of the cut: its colour, and how far it stands out of the cut (cm, unscaled). */
		struct Tissue
		{
			C4 c;
			float bulge = 0.0f;
		};

		/**
		 * The cross-section at (x front, y left) cm from the cut's middle (unscaled), `depth` cm in from the skin, `rim`
		 * cm from the middle to the skin that way, `ax`/`ay` the spine's place.
		 */
		inline Tissue tissueAt(CapKind kind, float x, float y, float depth, float rim, float ax, float ay, uint32_t seed)
		{
			const V3 p(x, y, static_cast<float>(seed % 97u));
			const float facing = rim > 0.01f ? x / std::fmax(rim, 1.0f) : 0.0f;  // +1 front, -1 back
			const float wobble = noise(p * 0.45f, seed + 5u) - 0.5f;
			Tissue t;

			// The spine (every cut through the trunk and the neck): the vertebra's body, the canal with the cord behind
			// it, the arch round the canal and the spinous process standing back from it.
			if (kind != CapKind::Limb)
			{
				const float body = kind == CapKind::Neck ? 1.4f : (kind == CapKind::Chest ? 1.8f : 2.3f);
				const float vx = ax, vy = ay;
				const float rb = ellipse(x, y, vx, vy, body * 0.85f, body);
				const float cx = vx - body - 1.0f;
				const float rc = ellipse(x, y, cx, vy, 0.75f, 0.8f);
				const float arch = ellipse(x, y, cx, vy, 1.5f, 1.55f);
				const float process = ellipse(x, y, cx - 2.6f, vy, 1.6f, 0.45f);
				const float wings = ellipse(x, y, cx + 0.2f, vy, 0.5f, 3.2f);
				if (rc < 1.0f)
				{
					t.c = rc < 0.72f ? kCord : kHole;
					t.bulge = rc < 0.72f ? 0.6f : -0.4f;
					return t;
				}
				if (rb < 1.0f)
				{
					// Hard shell, red spongy bone inside, snapped jagged.
					t.c = rb > 0.82f ? kBone : mix(kMarrow, kSpongy, noise(p * 1.4f, seed + 8u));
					t.bulge = 1.3f + 0.9f * (noise(p * 0.9f, seed + 9u) - 0.5f);
					return t;
				}
				if ((arch < 1.0f || process < 1.0f || wings < 1.0f) && kind != CapKind::Neck)
				{
					t.c = bloodied(kBone, p, seed + 10u, 0.3f);
					t.bulge = 1.0f + 0.7f * wobble;
					return t;
				}
				if (arch < 1.0f)
				{
					t.c = kBone;
					t.bulge = 0.8f;
					return t;
				}
			}

			// The skin's raw underside, then the yellow fat: thicker on the belly and the breasts, thin over the spine.
			if (depth < 0.3f)
			{
				t.c = kDermis;
				t.bulge = -0.1f;
				return t;
			}
			float fat = 0.9f + 0.4f * wobble;
			if (kind == CapKind::Belly || kind == CapKind::Pelvic)
			{
				fat += 1.4f * smooth(facing * 1.4f);  // the belly's apron
			}
			if (kind == CapKind::Chest)
			{
				fat += 1.2f * smooth(facing * 1.6f - 0.2f);
			}
			if (kind == CapKind::Limb || kind == CapKind::Neck)
			{
				fat = 0.6f + 0.25f * wobble;
			}
			if (depth < 0.3f + fat)
			{
				t.c = mix(kFat, kBlood, depth < 0.5f ? 0.2f : 0.05f);
				t.bulge = 0.25f;
				return t;
			}
			const float inner = depth - 0.3f - fat;  // into the body from under the fat

			if (kind == CapKind::Limb)
			{
				// Muscle bundles with pale fascia lines between them, the bone end in the middle.
				const float r = std::sqrt(x * x + y * y);
				if (r < 1.7f)
				{
					t.c = r > 1.25f ? kBone : kMarrow;
					t.bulge = 1.6f + 0.8f * wobble;
					return t;
				}
				float d1, d2;
				int id;
				worley(x, y, 3.2f, seed + 21u, d1, d2, id);
				t.c = d2 - d1 < 0.18f ? kFascia : mix(kMuscle, kMuscleDark, hash3(id, 0, 0, seed));
				t.bulge = 0.5f + 0.5f * wobble;
				return t;
			}

			if (kind == CapKind::Neck)
			{
				// Windpipe in front (a cartilage ring round a dark hole), the gullet behind it, muscle round.
				const float front = rim * 0.55f;
				const float trach = ellipse(x, y, front, 0.0f, 1.0f, 1.2f);
				if (trach < 1.0f)
				{
					t.c = trach > 0.62f ? kCartilage : kHole;
					t.bulge = trach > 0.62f ? 1.1f : -0.8f;
					return t;
				}
				const float gullet = ellipse(x, y, front - 1.9f, 0.3f, 0.6f, 1.0f);
				if (gullet < 1.0f)
				{
					t.c = gullet > 0.5f ? kStomach : kHole;
					t.bulge = 0.4f;
					return t;
				}
				for (const float side : {-1.0f, 1.0f})
				{
					const float artery = ellipse(x, y, front - 1.2f, side * 2.3f, 0.55f, 0.55f);
					if (artery < 1.0f)
					{
						t.c = artery > 0.55f ? kVessel : kBlood;
						t.bulge = 0.3f;
						return t;
					}
				}
				float d1, d2;
				int id;
				worley(x, y, 2.6f, seed + 23u, d1, d2, id);
				t.c = d2 - d1 < 0.15f ? kFascia : mix(kMuscle, kMuscleDark, hash3(id, 0, 0, seed));
				t.bulge = 0.4f + 0.4f * wobble;
				return t;
			}

			// The trunk. The muscle wall: thick at the back (the long muscles either side of the spine), thinner round the
			// sides and the front (and a pectoral layer on the chest).
			const float back = smooth(-facing * 1.6f - 0.3f);
			float wall = 1.4f + 3.2f * back + 0.4f * wobble;
			if (kind == CapKind::Chest)
			{
				wall += 1.0f * smooth(facing * 1.5f);
			}
			const float sideOfSpine = std::fabs(y - ay);
			const bool bErector = x < ax + 1.5f && sideOfSpine < 6.5f;  // the long back muscles hug the spine
			if (inner < wall || bErector)
			{
				float d1, d2;
				int id;
				worley(x, y, bErector ? 2.6f : 2.0f, seed + 31u, d1, d2, id);
				t.c = d2 - d1 < 0.14f ? kFascia : mix(kMuscle, kMuscleDark, 0.3f + 0.6f * hash3(id, 1, 0, seed));
				t.bulge = 0.4f + 0.5f * wobble;
				// The ribs in the wall: ovals of bone a little in from the fat, every 20 degrees or so, none at the spine.
				if (kind == CapKind::Chest || (kind == CapKind::UpperBelly && std::fabs(facing) < 0.75f))
				{
					const float angle = std::atan2(y - ay * 0.3f, x);
					const float step = kPi / 9.0f;
					const float nearest = std::round(angle / step) * step;
					const bool bSternum = kind == CapKind::Chest && std::fabs(y) < 1.6f && facing > 0.6f;
					const float ribDepth = inner - wall * 0.45f;
					if (bSternum && std::fabs(ribDepth) < 0.7f)
					{
						t.c = mix(kBone, kMarrow, ribDepth > 0.0f ? 0.25f : 0.0f);
						t.bulge = 0.9f;
						return t;
					}
					const float along = (angle - nearest) * std::fmax(rim - depth, 1.0f);
					const bool bAway = std::fabs(nearest) < kPi * 0.82f;  // not right at the back
					if (bAway && std::fabs(along) < 0.9f && std::fabs(ribDepth) < 0.55f)
					{
						t.c = std::fabs(along) < 0.45f && std::fabs(ribDepth) < 0.25f ? kMarrow : kBone;
						t.bulge = 1.0f + 0.5f * wobble;
						return t;
					}
				}
				return t;
			}

			// The great vessels just in front of the spine: the aorta to the left, the vena cava to the right.
			if (kind != CapKind::Pelvic)
			{
				const float aorta = ellipse(x, y, ax + 2.3f + 1.0f, ay + 1.3f, 1.1f, 1.1f);
				if (aorta < 1.0f)
				{
					t.c = aorta > 0.7f ? kVessel : kBlood;
					t.bulge = aorta > 0.7f ? 0.9f : -0.6f;
					return t;
				}
				const float cava = ellipse(x, y, ax + 2.6f + 1.0f, ay - 1.8f, 0.9f, 1.3f);
				if (cava < 1.0f)
				{
					t.c = cava > 0.75f ? kVein : kBlood;
					t.bulge = -0.3f;
					return t;
				}
			}
			// The psoas muscles either side of the lower spine.
			if (kind == CapKind::Pelvic || kind == CapKind::Belly)
			{
				for (const float side : {-1.0f, 1.0f})
				{
					if (ellipse(x, y, ax + 0.8f, ay + side * 4.0f, 2.2f, 2.0f) < 1.0f)
					{
						t.c = mix(kMuscle, kMuscleDark, 0.4f + 0.3f * wobble);
						t.bulge = 0.6f;
						return t;
					}
				}
			}
			// The hip bones' crests at the sides of the lowest cut.
			if (kind == CapKind::Pelvic && std::fabs(facing) < 0.5f && inner < wall + 2.2f)
			{
				const float side = std::fabs(y) / std::fmax(rim, 1.0f);
				if (side > 0.55f)
				{
					t.c = inner < wall + 0.5f || inner > wall + 1.8f ? kBone : kSpongy;
					t.bulge = 1.2f + 0.6f * wobble;
					return t;
				}
			}

			if (kind == CapKind::Chest)
			{
				// Lung either side, back and middle, spongy and blotched; the middle front a dark torn hole where the
				// heart sat, pooled with blood.
				const float hole = ellipse(x, y, ax + 6.5f + 3.0f * facing, ay * 0.5f + 1.5f, 5.0f, 4.0f);
				if (hole < 1.0f)
				{
					t.c = mix(kBlood, kHole, smooth(1.0f - hole) * 0.8f);
					t.bulge = -1.6f * smooth(1.0f - hole) + 0.3f * wobble;
					return t;
				}
				const float blotch = noise(p * 0.7f, seed + 41u);
				t.c = bloodied(mix(kLung, kLungDark, blotch > 0.62f ? 0.8f : 0.15f * blotch), p, seed + 42u, 0.5f);
				t.bulge = 0.9f + 0.9f * wobble;
				return t;
			}

			// The belly: coils of gut, each a pink wall round its dark, wet middle, fat and blood between them; the big
			// gut's wider coils round the edge. They bulge and spill out of the cut.
			const bool bLarge = std::fabs(facing) < 0.55f && inner > wall + 0.3f && inner < wall + 4.8f;
			float d1, d2;
			int id;
			worley(x, y, bLarge ? 4.4f : 3.0f, seed + (bLarge ? 51u : 52u), d1, d2, id);
			const float tube = bLarge ? 2.0f : 1.3f;
			if (kind == CapKind::UpperBelly && ellipse(x, y, rim * 0.25f, -rim * 0.55f, rim * 0.55f + 1.2f * wobble, rim * 0.5f) < 1.0f)
			{
				// Under the ribs on the right, the liver's dark edge (one piece: the liver itself is thrown whole).
				t.c = bloodied(kLiver, p, seed + 61u, 0.3f);
				t.bulge = 0.7f + 0.5f * wobble;
				return t;
			}
			if (d1 < tube)
			{
				const float wallBand = bLarge ? 0.55f : 0.4f;
				if (d1 > tube - wallBand)
				{
					t.c = mix(bLarge ? kLargeGut : kSmallGut, kBlood, 0.15f + 0.25f * hash3(id, 3, 0, seed));
				}
				else
				{
					t.c = mix(kGutLumen, kBile, 0.15f * hash3(id, 4, 0, seed));
				}
				// Each coil stands out by its own amount, rounded like a tube.
				const float round = std::sqrt(std::fmax(0.0f, 1.0f - (d1 / tube) * (d1 / tube)));
				t.bulge = 0.8f + 1.4f * hash3(id, 5, 0, seed) + 1.2f * round - (d1 < tube - wallBand ? 0.6f : 0.0f);
				return t;
			}
			// Between coils: the mesentery's fat, streaked with blood.
			t.c = bloodied(mix(kFat, kBlood, 0.35f), p, seed + 71u, 0.55f);
			t.bulge = 0.4f + 0.5f * wobble;
			return t;
		}
	}

	/** What capSpill needs to know about its cap (unscaled cm; x front, y, z out of the cut). */
	struct CapSpill
	{
		std::vector<V3> rim;                       // the skin's edge, turning anticlockwise
		std::function<float(float, float)> over;  // the cap's height at a spot
		float radius = 12.0f;
		float spineX = 0.0f, spineY = 0.0f;
		C4 skin;
		float detail = 1.0f;
	};

	/**
	 * What stands and hangs out of a burst trunk's cut (sneed 2026-12-24: the chunks looked like sliced meat loaf): loops of
	 * gut slipping out of the belly, the ribs' snapped ends round the chest, the broken spine with its cord, torn vessels,
	 * strips of muscle, tendons and sheets of tissue, and the skin torn into flaps all round the edge.
	 */
	inline void capSpill(Mesh& m, const CapSpill& cap, CapKind kind, uint32_t seed)
	{
		Rand rand(seed * 7u + 3u);
		for (int i = 0; i < 4; ++i)
		{
			rand.next();
		}
		const int cols = static_cast<int>(cap.rim.size());
		const float R = cap.radius;
		const auto many = [&](int full) { return std::max(1, static_cast<int>(full * cap.detail + 0.5f)); };
		const auto rimAt = [&](float a)
		{
			int best = 0;
			float least = 1e9f;
			for (int k = 0; k < cols; ++k)
			{
				const float d = std::fabs(std::remainder(std::atan2(cap.rim[static_cast<size_t>(k)].y, cap.rim[static_cast<size_t>(k)].x) - a, 2.0f * kPi));
				if (d < least)
				{
					least = d;
					best = k;
				}
			}
			return best;
		};
		// The spine: snapped through a vertebra, its wings and process broken, the cord trailing out.
		if (kind != CapKind::Limb)
		{
			const float body = kind == CapKind::Neck ? 1.25f : (kind == CapKind::Chest ? 1.6f : 2.1f);
			const float z = cap.over(cap.spineX, cap.spineY);
			addSnappedBone(m, rand, cap.spineX, cap.spineY, body, 0.85f, z - 2.5f, z + rand.range(-0.2f, 0.8f), rand.range(0.5f, 1.6f));
			for (const float side : {-1.0f, 1.0f})
			{
				addSnappedBone(m, rand, cap.spineX - body - 0.9f, cap.spineY + side * (body * 0.6f + 0.9f), 0.5f, 1.3f, z - 1.8f, z + rand.range(-0.3f, 0.5f), 0.6f);
			}
			addSnappedBone(m, rand, cap.spineX - body - 3.0f, cap.spineY, 0.42f, 2.0f, z - 1.8f, z + rand.range(-0.4f, 0.5f), 0.5f);
			addStrand(m, rand, V3(cap.spineX - body - 0.9f, cap.spineY, z), V3(0, 0, 1), V3(-0.6f, rand.range(-1.0f, 1.0f), 0.0f), rand.range(3.0f, 7.0f), 0.42f, 1.0f);
			if (kind != CapKind::Neck)
			{
				const float ax = cap.spineX + body + 1.2f, az = cap.over(ax, cap.spineY + 1.3f);
				addOpenTube(m, rand, ax, cap.spineY + 1.3f, 1.05f, 1.0f, 0.22f, az - 1.2f, az + rand.range(0.4f, 1.8f), kVessel);
				addOpenTube(m, rand, ax + 0.2f, cap.spineY - 1.7f, 0.9f, 1.2f, 0.12f, az - 1.2f, az + rand.range(0.0f, 0.6f), kVein);
			}
		}
		else
		{
			// An arm's or a leg's socket: the bone snapped off in it.
			const float z = cap.over(0.0f, 0.0f);
			addSnappedBone(m, rand, 0.2f, 0.0f, std::clamp(0.24f * R, 1.2f, 1.9f), 0.92f, z - 1.5f, z + rand.range(0.2f, 1.2f), rand.range(0.8f, 2.0f));
		}
		if (kind == CapKind::Neck)
		{
			const float x = 0.5f * R, z = cap.over(x, 0.0f);
			addOpenTube(m, rand, x, 0.0f, 1.0f, 1.2f, 0.24f, z - 1.5f, z + rand.range(0.4f, 1.2f), kCartilage);
		}
		// The ribs: their snapped ends stand out of the wall at every height, none at the back.
		if (kind == CapKind::Chest || kind == CapKind::UpperBelly)
		{
			for (int i = 0; i < 18; ++i)
			{
				const float a = 2.0f * kPi * i / 18.0f;
				if (std::fabs(std::remainder(a, 2.0f * kPi)) > kPi * 0.82f || rand.next() < (kind == CapKind::Chest ? 0.25f : 0.62f))
				{
					continue;
				}
				const V3& edge = cap.rim[static_cast<size_t>(rimAt(a))];
				const float in = 1.0f - (kind == CapKind::Chest ? 2.9f : 2.4f) / std::fmax(std::sqrt(edge.x * edge.x + edge.y * edge.y), 4.0f);
				const float x = edge.x * in, y = edge.y * in, z = cap.over(x, y);
				Mesh rib;
				addSnappedBone(rib, rand, 0.0f, 0.0f, rand.range(0.5f, 0.68f), 0.6f, -1.5f, rand.range(0.2f, 1.9f), rand.range(0.2f, 0.9f));
				const float lean = rand.range(-0.5f, 0.2f), ca = std::cos(a), sa = std::sin(a);
				rib.transform([&](const V3& p) { return V3(x + ca * (p.x + lean * p.z) - sa * p.y, y + sa * (p.x + lean * p.z) + ca * p.y, z + p.z); });
				m.append(rib);
			}
		}
		// Loops of gut slipping out, most of them forward where the belly wall is gone, a few right over the edge.
		if (kind == CapKind::Pelvic || kind == CapKind::Belly || kind == CapKind::UpperBelly)
		{
			const int loops = many(kind == CapKind::UpperBelly ? 3 : 6);
			for (int i = 0; i < loops; ++i)
			{
				const bool large = i == 1;
				const float a = rand.range(-1.9f, 1.9f), d = rand.range(0.15f, 0.55f) * R;
				const float cx = d * std::cos(a) + 0.1f * R, cy = d * std::sin(a);
				const float turn = rand.range(0.0f, 2.0f * kPi), wide = rand.range(2.2f, 4.2f) * (large ? 1.35f : 1.0f), tall = rand.range(1.6f, 4.6f) * (large ? 1.2f : 1.0f);
				const float reach = rand.range(0.0f, 0.5f) * R;  // leaning out over the edge
				std::vector<V3> nodes;
				for (int k = 0; k <= 8; ++k)
				{
					const float w = -1.15f + 2.3f * k / 8.0f;  // the ends sunk under the cut
					const float up = std::cos(w * 1.35f), side = std::sin(w * 1.25f) * wide;
					const float x = cx + side * std::cos(turn) + std::cos(a) * reach * std::fmax(up, 0.0f) + 0.8f * std::sin(k * 1.9f + turn);
					const float y = cy + side * std::sin(turn) + std::sin(a) * reach * std::fmax(up, 0.0f) + 0.8f * std::cos(k * 1.7f + turn);
					nodes.push_back(V3(x, y, cap.over(cx, cy) + (up > 0.0f ? up * tall : up * 4.0f)));
				}
				Mesh gut = makeGut(nodes, large, 1.0f, seed * 11u + static_cast<uint32_t>(i), 12, 3);
				// (The shader's plane along the tube, in cm.)
				for (size_t k = 0; k < gut.P.size(); ++k)
				{
					gut.U[k] = gut.U[k] * 8.0f + 13.0f * i;
					gut.V[k] *= 10.0f;
				}
				m.append(gut);
			}
			// The apron of fat torn loose from the gut.
			for (int i = 0; i < many(3); ++i)
			{
				const float a = rand.range(-1.6f, 1.6f), d = rand.range(0.3f, 0.7f) * R;
				Mesh lump = makeFatLump(seed * 5u + static_cast<uint32_t>(i), rand.range(3.5f, 6.5f));
				const V3 at(d * std::cos(a), d * std::sin(a), cap.over(d * std::cos(a), d * std::sin(a)) + 0.3f);
				for (size_t k = 0; k < lump.P.size(); ++k)
				{
					lump.U[k] = lump.P[k].x + 7.0f * i;
					lump.V[k] = lump.P[k].y + lump.P[k].z;
				}
				lump.transform([&](const V3& p) { return V3(at.x + p.x, at.y + p.y, at.z + 0.6f * p.z); });
				m.append(lump);
			}
		}
		// Torn muscle and tendons hanging out of the wall, all round.
		for (int i = 0; i < many(kind == CapKind::Limb || kind == CapKind::Neck ? 6 : 16); ++i)
		{
			const float a = rand.range(-kPi, kPi);
			const V3& edge = cap.rim[static_cast<size_t>(rimAt(a))];
			const float in = rand.range(0.55f, 0.88f);
			const float x = edge.x * in, y = edge.y * in;
			const bool tendon = rand.next() < 0.4f;
			addStrand(m, rand, V3(x, y, cap.over(x, y) - 0.2f), V3(0, 0, 1), V3(std::cos(a), std::sin(a), rand.range(-0.4f, 0.4f)), rand.range(2.0f, tendon ? 8.5f : 6.0f),
				tendon ? rand.range(0.10f, 0.22f) : rand.range(0.35f, 0.95f), tendon ? rand.range(0.7f, 1.0f) : rand.range(0.0f, 0.15f));
		}
		// The skin, torn into flaps with fat under them.
		const int flaps = many(kind == CapKind::Limb || kind == CapKind::Neck ? 6 : 13);
		float at = rand.range(-kPi, kPi);
		for (int i = 0; i < flaps; ++i)
		{
			at += 2.0f * kPi / flaps * rand.range(0.7f, 1.3f);
			const int middle = rimAt(std::remainder(at, 2.0f * kPi));
			const int half = std::max(3, static_cast<int>(rand.range(0.018f, 0.05f) * cols));
			std::vector<V3> foot, away;
			for (int k = -9; k <= 9; ++k)
			{
				const V3 p = cap.rim[static_cast<size_t>((middle + k * half / 9 + cols * 2) % cols)];
				foot.push_back(p + V3(0, 0, -0.1f));
				away.push_back(normalize(V3(p.x, p.y, 0.0f), V3(1, 0, 0)));
			}
			const float wide = length(foot.back() - foot.front());
			addFlap(m, rand, foot, away, V3(0, 0, 1), std::fmin(rand.range(1.2f, 4.5f), wide * 0.75f), rand.next() < 0.3f ? rand.range(-1.5f, -0.5f) : rand.range(0.8f, 2.4f), cap.skin);
		}
	}

	/**
	 * A cap over one loop of open skin edge: a disc of rings from the loop to its middle, every vertex coloured by what a
	 * real trunk has there and pushed out of the cut by how much it bulges. The loop's own points are its rim, so it
	 * meets the skin with no gap. False (nothing added) if the loop is not one disc seen from its middle (a fold or a
	 * figure eight), or too small.
	 */
	inline bool makeCap(const std::vector<V3>& loopIn, const CapFrame& frame, CapKind kind, uint32_t seed, Mesh& out)
	{
		if (loopIn.size() < 6)
		{
			return false;
		}
		const float s = std::fmax(frame.scale, 0.3f);
		const V3 n = normalize(frame.normal);
		// The loop's middle: the average of its points, weighted by the edge length either side.
		V3 mid;
		float total = 0.0f;
		for (size_t i = 0; i < loopIn.size(); ++i)
		{
			const float w = length(loopIn[(i + 1) % loopIn.size()] - loopIn[i]) + length(loopIn[i] - loopIn[(i + loopIn.size() - 1) % loopIn.size()]);
			mid += loopIn[i] * w;
			total += w;
		}
		if (total < 1e-3f)
		{
			return false;
		}
		mid = mid * (1.0f / total);
		// Front and left in the cut's plane; u (front) and v = n x u turn the right way round n.
		V3 u = frame.front - n * dot(frame.front, n);
		u = normalize(u, normalize(cross(n, V3(0, 0, 1)), V3(1, 0, 0)));
		const V3 v = cross(n, u);
		const float leftSign = dot(v, frame.left) >= 0.0f ? 1.0f : -1.0f;

		// The loop resampled evenly (so a long edge is not one wedge), turning anticlockwise about n.
		std::vector<V3> loop = loopIn;
		{
			float area = 0.0f;
			for (size_t i = 0; i < loop.size(); ++i)
			{
				const V3 a = loop[i] - mid;
				const V3 b = loop[(i + 1) % loop.size()] - mid;
				area += dot(a, u) * dot(b, v) - dot(b, u) * dot(a, v);
			}
			if (area < 0.0f)
			{
				std::reverse(loop.begin(), loop.end());
			}
		}
		const float perimeter = loopLength(loop);
		if (perimeter < 8.0f * s)
		{
			return false;
		}
		const int count = std::clamp(static_cast<int>(perimeter / (0.75f * s)), 24, 200);
		std::vector<V3> rim;
		{
			const float step = perimeter / count;
			size_t seg = 0;
			float segStart = 0.0f;
			for (int k = 0; k < count; ++k)
			{
				const float want = k * step;
				while (seg + 1 < loop.size() && segStart + length(loop[(seg + 1) % loop.size()] - loop[seg]) < want)
				{
					segStart += length(loop[(seg + 1) % loop.size()] - loop[seg]);
					++seg;
				}
				const V3 a = loop[seg];
				const V3 b = loop[(seg + 1) % loop.size()];
				const float len = std::fmax(length(b - a), 1e-4f);
				rim.push_back(a + (b - a) * clamp01((want - segStart) / len));
			}
		}
		// Seen from the middle, the rim must turn steadily (a disc). Small back-steps of a jagged edge are smoothed over.
		std::vector<float> angle(rim.size());
		std::vector<float> radius(rim.size());
		std::vector<float> height(rim.size());
		float turned = 0.0f;
		float back = 0.0f;
		for (size_t i = 0; i < rim.size(); ++i)
		{
			const V3 d = rim[i] - mid;
			angle[i] = std::atan2(dot(d, v), dot(d, u));
			radius[i] = std::sqrt(dot(d, u) * dot(d, u) + dot(d, v) * dot(d, v));
			height[i] = dot(d, n);
			if (i > 0)
			{
				float step = angle[i] - angle[i - 1];
				step = step > kPi ? step - 2.0f * kPi : (step < -kPi ? step + 2.0f * kPi : step);
				turned += step;
				back += step < 0.0f ? -step : 0.0f;
			}
		}
		{
			float step = angle[0] - angle.back();
			step = step > kPi ? step - 2.0f * kPi : (step < -kPi ? step + 2.0f * kPi : step);
			turned += step;
			back += step < 0.0f ? -step : 0.0f;
		}
		if (std::fabs(turned - 2.0f * kPi) > 0.5f || back > 4.0f)
		{
			return false;
		}
				{
			// (A torn edge doubles back on itself in places: inside it the columns keep turning steadily, halfway between the
			// furthest turned so far and the least still to come.)
			const size_t count2 = rim.size();
			std::vector<float> run(count2), most(count2), least(count2);
			run[0] = angle[0];
			for (size_t i = 1; i < count2; ++i)
			{
				run[i] = run[i - 1] + std::remainder(angle[i] - angle[i - 1], 2.0f * kPi);
			}
			for (size_t i = 0; i < count2; ++i)
			{
				most[i] = i > 0 ? std::fmax(most[i - 1], run[i]) : run[i];
			}
			for (size_t i = count2; i-- > 0;)
			{
				least[i] = i + 1 < count2 ? std::fmin(least[i + 1], run[i]) : run[i];
				angle[i] = 0.5f * (most[i] + least[i]);
			}
		}
		float meanHeight = 0.0f;
		float meanRadius = 0.0f;
		for (size_t i = 0; i < rim.size(); ++i)
		{
			meanHeight += height[i];
			meanRadius += radius[i];
		}
		meanHeight /= static_cast<float>(rim.size());
		meanRadius /= static_cast<float>(rim.size());
		if (meanRadius < 2.0f * s)
		{
			return false;
		}
		// The spine's place in the cut (unscaled cm), kept at least a little in from the back's skin.
		const V3 sd = frame.spine - mid;
		float ax = dot(sd, u) / s;
		float ay = dot(sd, v) * leftSign / s;
		if (kind != CapKind::Limb)
		{
			float backRim = meanRadius / s;
			for (size_t i = 0; i < rim.size(); ++i)
			{
				if (std::cos(angle[i]) < -0.95f)
				{
					backRim = std::fmin(backRim, radius[i] / s);
				}
			}
			const float spineBody = kind == CapKind::Neck ? 1.4f : 2.0f;
			const float least = -backRim + spineBody + 6.0f;  // the arch and the process behind the body, then skin
			ax = std::clamp(ax, -backRim * 0.95f + 0.1f, -1.0f);
			ax = std::fmax(ax, least);
			ay = std::clamp(ay, -2.0f, 2.0f);
		}

		// The tear's own ragged height is the edge's: a little way in the flesh lies by the edge's general run, or every tooth of
		// it would run on as a pleat to the middle.
		std::vector<float> calm = height;
		{
			const int n2 = static_cast<int>(calm.size());
			const int wide = std::max(2, n2 / 14);
			for (int pass = 0; pass < 3; ++pass)
			{
				std::vector<float> soft(calm.size());
				float sum = 0.0f;
				for (int k = -wide; k <= wide; ++k)
				{
					sum += calm[static_cast<size_t>((k + n2) % n2)];
				}
				for (int c = 0; c < n2; ++c)
				{
					soft[static_cast<size_t>(c)] = sum / static_cast<float>(2 * wide + 1);
					sum += calm[static_cast<size_t>((c + wide + 1) % n2)] - calm[static_cast<size_t>((c - wide + n2) % n2)];
				}
				calm.swap(soft);
			}
		}

		// Rings from the rim in: fine near the skin (the layers there are thin), wider in the middle. What lies at each
		// point first, then how far it stands out, smoothed a little so tissues meet in slopes, not spikes.
		const int rings = std::clamp(static_cast<int>(meanRadius / (0.45f * s)), 12, 44);
		const int base = static_cast<int>(out.P.size());
		const int cols = static_cast<int>(rim.size());
		std::vector<C4> colour(static_cast<size_t>(rings * cols));
		std::vector<float> bulge(static_cast<size_t>(rings * cols));
		std::vector<float> share(static_cast<size_t>(rings));
		for (int r = 0; r < rings; ++r)
		{
			const float k = static_cast<float>(r) / rings;
			share[static_cast<size_t>(r)] = 1.0f - std::pow(k, 1.15f);  // share of the way from the middle to the rim
			for (int c = 0; c < cols; ++c)
			{
				const float rr = radius[c] * share[static_cast<size_t>(r)];
				const float x = rr * std::cos(angle[c]) / s;
				const float y = rr * std::sin(angle[c]) * leftSign / s;
				const float depth = (radius[c] - rr) / s;
				const capdetail::Tissue t = capdetail::tissueAt(kind, x, y, depth, radius[c] / s, ax, ay, seed);
				// Nothing stands out at the rim itself (it is the skin's edge); the bulge grows over the first 2 cm in.
				// (Torn, so it heaves up and down by a few cm all over; in the meat each muscle at its own height, as in a limb's cut.)
				const float meat = 1.0f - smooth((t.c.g / std::fmax(t.c.r, 0.01f) - 0.13f) / 0.1f);
				const float torn = (noise(V3(x, y, 3.0f) * 0.6f, seed + 91u) - 0.5f) * 0.9f + (noise(V3(x, y, 7.0f) * 0.19f, seed + 92u) - 0.5f) * 4.5f + 0.9f * meat * muscleHeight(x, y, 1.0f);
				colour[static_cast<size_t>(r * cols + c)] = r == 0 ? mix(t.c, capdetail::kDermis, 0.5f) : t.c;
				bulge[static_cast<size_t>(r * cols + c)] = (t.bulge + torn) * smooth(depth / 2.0f);
			}
		}
		for (int pass = 0; pass < 2; ++pass)
		{
			std::vector<float> soft = bulge;
			for (int r = 1; r < rings; ++r)
			{
				for (int c = 0; c < cols; ++c)
				{
					const float sum = bulge[static_cast<size_t>((r - 1) * cols + c)] + bulge[static_cast<size_t>(std::min(r + 1, rings - 1) * cols + c)] +
						bulge[static_cast<size_t>(r * cols + (c + 1) % cols)] + bulge[static_cast<size_t>(r * cols + (c + cols - 1) % cols)];
					soft[static_cast<size_t>(r * cols + c)] = 0.5f * bulge[static_cast<size_t>(r * cols + c)] + 0.125f * sum;
				}
			}
			bulge.swap(soft);
		}
		// Near the middle the columns run close together: smoothed round the ring over about 1 cm, or they pinch into creases.
		for (int r = 1; r < rings; ++r)
		{
			const float arc = 2.0f * kPi * meanRadius * share[static_cast<size_t>(r)] / cols;
			const int wide = std::min(cols / 2 - 1, static_cast<int>(0.5f * s / std::fmax(arc, 1e-3f)));
			if (wide < 1)
			{
				continue;
			}
			std::vector<float> ring(static_cast<size_t>(cols));
			float sum = 0.0f;
			for (int k = -wide; k <= wide; ++k)
			{
				sum += bulge[static_cast<size_t>(r * cols + (k + cols) % cols)];
			}
			for (int c = 0; c < cols; ++c)
			{
				ring[static_cast<size_t>(c)] = sum / static_cast<float>(2 * wide + 1);
				sum += bulge[static_cast<size_t>(r * cols + (c + wide + 1) % cols)] - bulge[static_cast<size_t>(r * cols + (c - wide + cols) % cols)];
			}
			std::copy(ring.begin(), ring.end(), bulge.begin() + r * cols);
		}
		const auto capHeight = [&](int r, int c)
		{
			const float f = share[static_cast<size_t>(r)];
			const float in = (1.0f - f) * radius[static_cast<size_t>(c)] / s;  // cm in from the edge
			const float edge = lerpf(calm[static_cast<size_t>(c)], height[static_cast<size_t>(c)], std::pow(clamp01(1.0f - in / 2.2f), 1.5f));
			return lerpf(meanHeight, edge, f * f * (3.0f - 2.0f * f)) + bulge[static_cast<size_t>(r * cols + c)] * s;
		};
		for (int r = 0; r < rings; ++r)
		{
			const float f = share[static_cast<size_t>(r)];
			for (int c = 0; c < cols; ++c)
			{
				const float rr = radius[c] * f;
				const float h = capHeight(r, c);
				const V3 p = r == 0 ? rim[static_cast<size_t>(c)] : mid + u * (rr * std::cos(angle[c])) + v * (rr * std::sin(angle[c])) + n * h;
				out.add(p, colour[static_cast<size_t>(r * cols + c)], rr * std::cos(angle[c]) / s, rr * std::sin(angle[c]) * leftSign / s);
			}
		}
		// The middle point.
		{
			const capdetail::Tissue t = capdetail::tissueAt(kind, 0.0f, 0.0f, meanRadius / s, meanRadius / s, ax, ay, seed);
			out.add(mid + n * (meanHeight + bulge[static_cast<size_t>((rings - 1) * cols)] * s), t.c, 0.0f, 0.0f);
		}
		const int centre = static_cast<int>(out.P.size()) - 1;
		for (int r = 0; r + 1 < rings; ++r)
		{
			for (int c = 0; c < cols; ++c)
			{
				const int a = base + r * cols + c;
				const int b = base + r * cols + (c + 1) % cols;
				const int d = base + (r + 1) * cols + c;
				const int e = base + (r + 1) * cols + (c + 1) % cols;
				// Anticlockwise about n seen from outside: rim a -> b, then in.
				out.tri(a, b, e);
				out.tri(a, e, d);
			}
		}
		for (int c = 0; c < cols; ++c)
		{
			out.tri(base + (rings - 1) * cols + c, base + (rings - 1) * cols + (c + 1) % cols, centre);
		}
		// What hangs and stands out of it, in the cut's own frame (x front, y = n x front, z out, unscaled cm).
		CapSpill spill;
		spill.rim.reserve(static_cast<size_t>(cols));
		for (int c = 0; c < cols; ++c)
		{
			spill.rim.push_back(V3(radius[static_cast<size_t>(c)] * std::cos(angle[static_cast<size_t>(c)]), radius[static_cast<size_t>(c)] * std::sin(angle[static_cast<size_t>(c)]),
				height[static_cast<size_t>(c)]) * (1.0f / s));
		}
		spill.radius = meanRadius / s;
		spill.spineX = ax;
		spill.spineY = ay * leftSign;
		spill.skin = frame.skin;
		spill.detail = frame.detail;
		spill.over = [&](float x, float y)
		{
			// The cap's height over a spot: the nearest column, then the ring.
			const float a = std::atan2(y, x);
			int c = 0;
			float least = 1e9f;
			for (int k = 0; k < cols; ++k)
			{
				const float d = std::fabs(std::remainder(angle[static_cast<size_t>(k)] - a, 2.0f * kPi));
				if (d < least)
				{
					least = d;
					c = k;
				}
			}
			const float f = std::sqrt(x * x + y * y) * s / std::fmax(radius[static_cast<size_t>(c)], 0.1f);
			int r = 0;
			while (r + 1 < rings && share[static_cast<size_t>(r)] > f)
			{
				++r;
			}
			return capHeight(r, c) / s;
		};
		Mesh hung;
		capSpill(hung, spill, kind, seed);
		hung.transform([&](const V3& q) { return mid + (u * q.x + v * q.y + n * q.z) * s; });
		out.append(hung);
		return true;
	}

	/**
	 * How far up the spine a point counts as lying for the cuts (`along`, cm from the pelvis bone along the spine's line, plus the
	 * tear's wander): the trunk is torn apart, not sliced, so a cut runs up to 6 cm up and down round the body, ragged. The wander
	 * hardly changes up the body: it then never overtakes the way up itself, which would leave islands and holes beside the cut.
	 */
	inline float tornAlong(float along, const V3& at, float scale, uint32_t seed)
	{
		V3 p = at * (1.0f / std::fmax(scale, 0.3f));
		p.z *= 0.15f;
		return along + scale * ((noise(p * 0.085f, seed + 301u) - 0.5f) * 9.0f + (noise(p * 0.27f, seed + 302u) - 0.5f) * 4.5f + (noise(p * 0.8f, seed + 303u) - 0.5f) * 1.8f);
	}

	/** The same for the lowest cut, which hardly dips into the hips: a burst leaves the pelvis as one heavy piece (sneed 2026-12-24). */
	inline float tornAcross(float along, const V3& at, float scale, uint32_t seed, bool hips)
	{
		const float torn = tornAlong(along, at, scale, seed) - along;
		return along + (hips && torn > 0.0f ? 0.3f * torn : torn);
	}

	/** How far from its ripped edge the cloth is soaked through with blood (cm). */
	inline float clothSoaked(const V3& at, float scale, uint32_t seed)
	{
		const V3 p = at * (1.0f / std::fmax(scale, 0.3f));
		return scale * (0.4f + 7.0f * noise(p * 0.2f, seed + 313u) * noise(p * 0.55f, seed + 314u) + 1.2f * noise(p * 1.6f, seed + 315u));
	}

	/** One corner of a clipped triangle: its shares of the triangle's three corners. */
	struct Shares
	{
		float s[3] = {0.0f, 0.0f, 0.0f};
	};

	/** The body as the tears see it: which way is round it and which along it, and the middles its limbs come off round. World cm. */
	struct TearFrame
	{
		V3 left = V3(0, 1, 0), front = V3(1, 0, 0), up = V3(0, 0, 1);
		V3 hips;   // the pelvis bone
		V3 chest;  // the spine between the shoulders
		float scale = 1.0f;
		uint32_t seed = 0;

		/** A place with x and y across the trunk and z up it. */
		V3 across(const V3& p) const
		{
			const V3 d = p - hips;
			return V3(dot(d, left), dot(d, front), dot(d, up));
		}
		/** A place round the opening a limb (or the neck) leaves: the same all along the way out from the trunk's middle. */
		V3 round(const V3& p) const
		{
			const V3 low = p - hips, high = p - chest;
			const V3 d = normalize(dot(low, low) < dot(high, high) ? low : high, V3(0, 0, 1));
			return V3(dot(d, left) + 0.7f * dot(d, up), dot(d, front) - 0.7f * dot(d, up), 0.0f) * (13.0f * scale);
		}
	};

	/**
	 * Cuts triangles exactly along a chunk's two torn cuts and round where the arms, the legs and the neck came off it, so its edges
	 * are fine ragged lines and not the saw teeth of whole triangles, nor straight from one side of a triangle to the other: near a
	 * cut the triangles are split first, down to `cell` cm, and the tear worked out at every new point. A point of the result is a
	 * mix of three of the mesh's own; points on an edge two triangles share are shared.
	 */
	struct BandClip
	{
		struct Corner
		{
			int v = 0;
			V3 p;
			float along = 0.0f;  // cm up the spine's line from the pelvis bone (far below 0: it hangs there and goes with it)
			float torso = 1.0f;  // the share of its weight on the trunk's bones
		};
		struct Point
		{
			int v[3] = {0, 0, 0};
			float s[3] = {1.0f, 0.0f, 0.0f};
			float inside = 1e4f;  // cm in from the nearest torn edge
			float lift = 0.0f;    // cm the cloth stands off its place there
		};
		struct Torn
		{
			int a = 0, b = 0;  // points
			V3 inward;
		};
		float low = -1e9f, high = 1e9f;  // the band's cuts (tornAcross)
		bool lowHips = false, highHips = false;  // which of them is the lowest cut
		TearKind kind = TearKind::Skin;
		TearFrame frame;
		float cell = 0.8f;
		std::vector<Point> points;
		std::vector<int> triangles;
		std::vector<Torn> torn;  // the edges along the cuts

		void add(const Corner corner[3])
		{
			known3.clear();
			on = corner;
			Fine f[3];
			float longest = 0.0f;
			for (int k = 0; k < 3; ++k)
			{
				longest = std::fmax(longest, length(corner[k].p - corner[(k + 1) % 3].p));
			}
			// Far from every cut (no tear reaches further than 20 cm): whole, without working anything out.
			const float far = 20.0f * frame.scale;
			bool whole = true;
			for (int k = 0; k < 3; ++k)
			{
				f[k].s.s[k] = 1.0f;
				whole = whole && corner[k].along - low > far && high - corner[k].along > far && corner[k].torso > 0.995f;
			}
			if (whole)
			{
				leaf(f[0], f[1], f[2]);
				return;
			}
			for (int k = 0; k < 3; ++k)
			{
				measure(f[k]);
			}
			split(f[0], f[1], f[2], longest > 0.0f ? 5 : 0);
		}

		/** The torn edges as a line to hang threads on, at the points' own places (lifted), welded where a seam splits them. */
		TearLine line(const std::vector<V3>& place, const std::vector<V3>& normal) const
		{
			TearLine out;
			std::map<std::array<int, 3>, int> at;
			const auto weld = [&](int i)
			{
				const V3& p = place[static_cast<size_t>(i)];
				const std::array<int, 3> key = {static_cast<int>(std::lround(p.x * 25.0f)), static_cast<int>(std::lround(p.y * 25.0f)), static_cast<int>(std::lround(p.z * 25.0f))};
				const auto [found, fresh] = at.emplace(key, static_cast<int>(out.at.size()));
				if (fresh)
				{
					out.at.push_back(p);
					out.normal.push_back(normal[static_cast<size_t>(i)]);
				}
				return found->second;
			};
			for (const Torn& t : torn)
			{
				TearEdge e;
				e.a = weld(t.a);
				e.b = weld(t.b);
				e.inward = t.inward;
				if (e.a != e.b)
				{
					out.edges.push_back(e);
				}
			}
			return out;
		}

	private:
		struct Fine
		{
			Shares s;
			V3 p;
			float cut[3] = {1e4f, 1e4f, 1e4f};  // cm inside the lower cut, the upper cut, the limbs' openings
			unsigned edge = 0;                  // which of them it lies on
		};
		const Corner* on = nullptr;
		std::map<std::pair<long long, int>, int> known;
		std::map<std::pair<int, int>, int> known3;

		void measure(Fine& f) const
		{
			float along = 0.0f, torso = 0.0f;
			f.p = V3();
			for (int k = 0; k < 3; ++k)
			{
				f.p += on[k].p * f.s.s[k];
				along += on[k].along * f.s.s[k];
				torso += on[k].torso * f.s.s[k];
			}
			const float s = frame.scale, far = 20.0f * s;
			const V3 q = frame.across(f.p);
			const bool lower = low > -1e8f && along - low < far, upper = high < 1e8f && high - along < far;
			const float back = lower || upper ? clothRipped(q, s, frame.seed, kind) : 0.0f;
			f.cut[0] = lower ? tornAcross(along, q, s, frame.seed, lowHips) - low - back : (low > -1e8f ? along - low : 1e4f);
			f.cut[1] = upper ? high - tornAcross(along, q, s, frame.seed, highHips) - back : (high < 1e8f ? high - along : 1e4f);
			f.cut[2] = 1e4f;
			if (torso < 0.995f)
			{
				// (Weights change over from the trunk to a limb across a hand's breadth or so.)
				const V3 r = frame.round(f.p);
				const float wander = 3.2f * (noise(r * (0.22f / s), frame.seed + 305u) - 0.5f) + 1.6f * (noise(r * (0.7f / s), frame.seed + 306u) - 0.5f);
				f.cut[2] = 12.0f * s * (torso - 0.5f) + s * wander - 0.6f * clothRipped(r, s, frame.seed + 7u, kind);
			}
		}

		/** Whether an edge is to be split: longer than a cell, and a cut runs through it or close by. The same from both its sides. */
		bool splits(const Fine& a, const Fine& b) const
		{
			const float l = length(a.p - b.p), reach = 0.7f * l + 0.6f * frame.scale;
			if (l < cell * 1.4f)
			{
				return false;
			}
			bool near = false;
			for (int k = 0; k < 3; ++k)
			{
				if (a.cut[k] < -reach && b.cut[k] < -reach)
				{
					return false;
				}
				near = near || std::fmin(a.cut[k], b.cut[k]) < reach;
			}
			return near;
		}

		Fine middle(const Fine& a, const Fine& b) const
		{
			Fine m;
			for (int k = 0; k < 3; ++k)
			{
				m.s.s[k] = 0.5f * (a.s.s[k] + b.s.s[k]);
			}
			measure(m);
			return m;
		}

		void split(const Fine& a, const Fine& b, const Fine& c, int depth)
		{
			const Fine* f[3] = {&a, &b, &c};
			bool cuts[3] = {false, false, false};
			int count = 0;
			for (int k = 0; k < 3 && depth > 0; ++k)
			{
				cuts[k] = splits(*f[k], *f[(k + 1) % 3]);
				count += cuts[k] ? 1 : 0;
			}
			if (count == 0)
			{
				leaf(a, b, c);
				return;
			}
			if (count == 3)
			{
				const Fine ab = middle(a, b), bc = middle(b, c), ca = middle(c, a);
				split(a, ab, ca, depth - 1);
				split(ab, b, bc, depth - 1);
				split(ca, bc, c, depth - 1);
				split(ab, bc, ca, depth - 1);
				return;
			}
			// Turned so that the first side is split and, with two, the second as well.
			int first = cuts[0] ? 0 : (cuts[1] ? 1 : 2);
			if (count == 2 && !cuts[(first + 1) % 3])
			{
				first = (first + 2) % 3;
			}
			const Fine &p = *f[first], &q = *f[(first + 1) % 3], &r = *f[(first + 2) % 3];
			const Fine pq = middle(p, q);
			if (count == 1)
			{
				split(p, pq, r, depth - 1);
				split(pq, q, r, depth - 1);
				return;
			}
			const Fine qr = middle(q, r);
			split(pq, q, qr, depth - 1);
			split(p, pq, qr, depth - 1);
			split(p, qr, r, depth - 1);
		}

		static Fine between(const Fine& a, const Fine& b, int cut)
		{
			// (Always worked out the same way round, so that both triangles on an edge get the same point.)
			const bool turn = b.s.s[0] < a.s.s[0] || (b.s.s[0] == a.s.s[0] && b.s.s[1] < a.s.s[1]);
			const Fine &x = turn ? b : a, &y = turn ? a : b;
			const float k = x.cut[cut] / (x.cut[cut] - y.cut[cut]);
			Fine m;
			for (int j = 0; j < 3; ++j)
			{
				m.s.s[j] = x.s.s[j] + (y.s.s[j] - x.s.s[j]) * k;
				m.cut[j] = x.cut[j] + (y.cut[j] - x.cut[j]) * k;
			}
			m.p = x.p + (y.p - x.p) * k;
			m.cut[cut] = 0.0f;
			m.edge = (a.edge & b.edge) | (1u << cut);
			return m;
		}

		void leaf(const Fine& a, const Fine& b, const Fine& c)
		{
			std::vector<Fine> poly{a, b, c};
			for (int cut = 0; cut < 3; ++cut)
			{
				std::vector<Fine> kept;
				for (size_t i = 0; i < poly.size(); ++i)
				{
					const Fine& p = poly[i];
					const Fine& q = poly[(i + 1) % poly.size()];
					const bool in = p.cut[cut] >= 0.0f;
					if (in)
					{
						kept.push_back(p);
					}
					if (in != (q.cut[cut] >= 0.0f))
					{
						kept.push_back(between(p, q, cut));
					}
				}
				poly.swap(kept);
			}
			if (poly.size() < 3)
			{
				return;
			}
			std::vector<int> ids;
			std::vector<unsigned> edge;
			std::vector<V3> spot;
			V3 mid;
			for (const Fine& p : poly)
			{
				mid += p.p * (1.0f / static_cast<float>(poly.size()));
				const int id = idOf(p);
				if (!ids.empty() && ids.back() == id)
				{
					edge.back() |= p.edge;
				}
				else
				{
					ids.push_back(id);
					edge.push_back(p.edge);
					spot.push_back(p.p);
				}
			}
			while (ids.size() > 1 && ids.front() == ids.back())
			{
				edge.front() |= edge.back();
				ids.pop_back();
				edge.pop_back();
				spot.pop_back();
			}
			if (ids.size() < 3)
			{
				return;
			}
			for (size_t k = 0; k < ids.size(); ++k)
			{
				const size_t n = (k + 1) % ids.size();
				if ((edge[k] & edge[n]) != 0)
				{
					Torn t;
					t.a = ids[k];
					t.b = ids[n];
					t.inward = mid - (spot[k] + spot[n]) * 0.5f;
					torn.push_back(t);
				}
			}
			for (size_t k = 1; k + 1 < ids.size(); ++k)
			{
				triangles.push_back(ids[0]);
				triangles.push_back(ids[k]);
				triangles.push_back(ids[k + 1]);
			}
		}

		int idOf(const Fine& f)
		{
			int with[3], count = 0;
			for (int k = 0; k < 3; ++k)
			{
				if (f.s.s[k] > 1e-4f)
				{
					with[count++] = k;
				}
			}
			Point made;
			for (int k = 0; k < 3; ++k)
			{
				made.v[k] = on[k].v;
				made.s[k] = f.s.s[k];
			}
			made.inside = std::fmax(0.0f, std::fmin(f.cut[0], std::fmin(f.cut[1], f.cut[2])));
			if (kind != TearKind::Skin && made.inside < 9.0f * frame.scale)
			{
				made.lift = tornLift(frame.across(f.p), made.inside, frame.scale, frame.seed, kind);
			}
			if (count == 3)
			{
				// Inside the triangle: known by its place in it.
				const int x = static_cast<int>(f.s.s[0] * 3000.0f + 0.5f), y = static_cast<int>(f.s.s[1] * 3000.0f + 0.5f);
				for (int i = -1; i <= 1; ++i)
				{
					for (int j = -1; j <= 1; ++j)
					{
						if (const auto found = known3.find({x + i, y + j}); found != known3.end())
						{
							return found->second;
						}
					}
				}
				points.push_back(made);
				known3[{x, y}] = static_cast<int>(points.size()) - 1;
				return static_cast<int>(points.size()) - 1;
			}
			// A corner, or a point along an edge: known by its corners and how far along it lies.
			int a = on[with[0]].v, b = count > 1 ? on[with[1]].v : a;
			float share = count > 1 ? f.s.s[with[1]] : 0.0f;
			if (a > b)
			{
				std::swap(a, b);
				share = 1.0f - share;
			}
			const auto key = std::make_pair((static_cast<long long>(a) << 32) | static_cast<long long>(b), static_cast<int>(share * 2000.0f + 0.5f));
			for (int near = -1; near <= 1; ++near)
			{
				const auto found = known.find({key.first, key.second + near});
				if (found != known.end())
				{
					return found->second;
				}
			}
			points.push_back(made);
			const int id = static_cast<int>(points.size()) - 1;
			known[key] = id;
			return id;
		}
	};

	/** The strip of blood soaked into a chunk's cloth along its torn edges, as M_ClothFray draws it: the cloth again, a hair over
	 *  itself. `place`, `normal`: each point's (lifted); `flat`: its place in the cloth in cm, two numbers a point. */
	inline void addSoak(Mesh& m, const BandClip& clip, const std::vector<V3>& place, const std::vector<V3>& normal, const std::vector<float>& flat, const C4& cloth)
	{
		std::vector<float> share(clip.points.size());
		for (size_t i = 0; i < share.size(); ++i)
		{
			const float in = clip.points[i].inside;
			share[i] = in > 12.0f * clip.frame.scale ? -9.0f : clothSoaked(clip.frame.across(place[i]), clip.frame.scale, clip.frame.seed) - in;
		}
		std::vector<int> made(share.size(), -1);
		m.part = fraypart::kSoak + tearMaterial(clip.kind);
		for (size_t t = 0; t + 2 < clip.triangles.size(); t += 3)
		{
			const int v[3] = {clip.triangles[t], clip.triangles[t + 1], clip.triangles[t + 2]};
			if (std::fmax(share[static_cast<size_t>(v[0])], std::fmax(share[static_cast<size_t>(v[1])], share[static_cast<size_t>(v[2])])) < -0.8f)
			{
				continue;
			}
			for (const int i : v)
			{
				const size_t k = static_cast<size_t>(i);
				if (made[k] < 0)
				{
					m.share = share[k];
					made[k] = m.add(place[k] + normal[k] * 0.08f, cloth, flat[2 * k], flat[2 * k + 1]);
				}
			}
			m.tri(made[static_cast<size_t>(v[0])], made[static_cast<size_t>(v[1])], made[static_cast<size_t>(v[2])]);
		}
		m.part = 0.0f;
		m.share = 0.0f;
	}

	/**
	 * A chunk no longer keeps the trunk's neat round shape: torn loose it is wrung and slumps, flatter from front to back. How far
	 * a point of it moves (cm), the same for the skin, the cloth and the flesh there. `middle` the chunk's own middle.
	 */
	inline V3 slumped(const V3& p, const V3& middle, const V3& front, const V3& up, float scale, uint32_t seed)
	{
		const V3 d = p - middle;
		const V3 q = p * (0.065f / std::fmax(scale, 0.3f));
		V3 move = V3(noise(q, seed + 321u) - 0.5f, noise(q, seed + 322u) - 0.5f, noise(q, seed + 323u) - 0.5f) * (8.0f * scale);
		const float ahead = dot(d, front);
		const V3 side = cross(up, front);
		move += front * (-0.16f * ahead) + side * (0.10f * dot(d, side));
		// Wrung a little about the spine, one end against the other.
		const float twist = (hash3(1, 2, 3, seed) - 0.5f) * 0.05f / std::fmax(scale, 0.3f) * dot(d, up);
		move += side * (ahead * twist) + front * (-dot(d, side) * twist);
		return move;
	}

	/**
	 * Which of the five chunks a point of the torso goes to, from how far up the spine it lies (`along`, cm from the
	 * pelvis bone along the spine's line) and the four cut heights (rising), torn as tornAlong says. 0 pelvis, 1 to 3 the middle, 4 the chest.
	 */
	inline int bandOf(float along, const float cuts[4], const V3& at, float scale, uint32_t seed)
	{
		int band = 0;
		for (int k = 0; k < 4; ++k)
		{
			band += tornAcross(along, at, scale, seed, k == 0) >= cuts[k] ? 1 : 0;
		}
		return band;
	}
}
