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

#include "GoreOrganShapes.h"

#include <algorithm>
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
		std::multimap<int, int> next;  // open edges a -> b as the triangles run
		for (size_t t = 0; t + 2 < tris.size(); t += 3)
		{
			for (int k = 0; k < 3; ++k)
			{
				const int a = tris[t + k];
				const int b = tris[t + (k + 1) % 3];
				if (a != b && uses[{std::min(a, b), std::max(a, b)}] == 1)
				{
					next.emplace(a, b);
				}
			}
		}
		std::vector<std::vector<int>> loops;
		while (!next.empty())
		{
			const int start = next.begin()->first;
			std::vector<int> loop{start};
			int at = start;
			bool closed = false;
			for (size_t guard = 0; guard < tris.size() + 8; ++guard)
			{
				auto it = next.find(at);
				if (it == next.end())
				{
					break;
				}
				const int to = it->second;
				next.erase(it);
				if (to == start)
				{
					closed = true;
					break;
				}
				loop.push_back(to);
				at = to;
			}
			if (closed && loop.size() >= 3)
			{
				loops.push_back(std::move(loop));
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
		if (std::fabs(turned - 2.0f * kPi) > 0.5f || back > 0.6f)
		{
			return false;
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
				const float torn = (noise(V3(x, y, 3.0f) * 0.6f, seed + 91u) - 0.5f) * 0.8f;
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
		for (int r = 0; r < rings; ++r)
		{
			const float f = share[static_cast<size_t>(r)];
			for (int c = 0; c < cols; ++c)
			{
				const float rr = radius[c] * f;
				const float h = lerpf(meanHeight, height[c], std::pow(f, 0.6f)) + bulge[static_cast<size_t>(r * cols + c)] * s;
				const V3 p = mid + u * (rr * std::cos(angle[c])) + v * (rr * std::sin(angle[c])) + n * h;
				out.add(p, colour[static_cast<size_t>(r * cols + c)], rr * std::cos(angle[c]) / s, rr * std::sin(angle[c]) * leftSign / s);
			}
		}
		// The middle point.
		{
			const capdetail::Tissue t = capdetail::tissueAt(kind, 0.0f, 0.0f, meanRadius / s, meanRadius / s, ax, ay, seed);
			out.add(mid + n * (meanHeight + t.bulge * s), t.c, 0.0f, 0.0f);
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
		return true;
	}

	/**
	 * Which of the five chunks a point of the torso goes to, from how far up the spine it lies (`along`, cm from the
	 * pelvis bone along the spine's line) and the four cut heights (rising). The cuts are torn, not straight: each wanders
	 * a couple of cm with the point's place. 0 pelvis, 1 to 3 the middle, 4 the chest.
	 */
	inline int bandOf(float along, const float cuts[4], const V3& at, float scale, uint32_t seed)
	{
		const float wander = (noise(at * 0.09f, seed + 301u) - 0.5f) * 4.5f * scale + (noise(at * 0.35f, seed + 302u) - 0.5f) * 1.6f * scale;
		const float a = along + wander;
		int band = 0;
		for (int k = 0; k < 4; ++k)
		{
			band += a >= cuts[k] ? 1 : 0;
		}
		return band;
	}
}
