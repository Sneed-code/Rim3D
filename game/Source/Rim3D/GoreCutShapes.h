#pragma once

// The shapes of a torn cut through a body (sneed 2026-12-24: "is that gore cut off as realistic as it can be ... i want
// realism and detail"; docs/design/body-health.md "Torn cuts"): the end of a limb or neck (GoreStump.cpp) and the ragged
// edge of a burst trunk's chunks (GoreTorsoCap.h). A cut is not a round disc of clean rings: the muscles in it stand at
// their own heights, drawn back or bulging, with gaps between them; the bone is snapped, one side longer than the other,
// with splinters; vessels gape, tendons and strips of muscle hang out; the skin is torn into flaps that curl back.
//
// Plain C++ with no Unreal types, like GoreOrganShapes.h, so the cloud can build and render it. Sizes in cm, Z out of the
// cut, X towards the body's front. Every point carries M_GoreCut's tissue (Mesh::Part, Share; GoreCutShader.h) and the cut's
// own plane (U, V). Triangles wind so that cross(p1 - p0, p2 - p0) points out (Unreal's side swaps two corners). The stump
// ends made with the bodies (tools/makehuman/mh_stumps.py) are built by the same rules, in Python.

#include "GoreOrganShapes.h"

#include <algorithm>
#include <functional>
#include <vector>

namespace goreshape
{
	/** GoreCutShader.h's parts. */
	namespace cutpart
	{
		inline constexpr float kCloth = -1.0f, kFace = 0.0f, kBone = 1.0f, kMarrow = 2.0f, kPale = 3.0f, kFibre = 4.0f, kHole = 5.0f, kTinted = 6.0f;
	}

	/** What stands out of the middle of a cut. */
	enum class CutKind
	{
		OneBone,   // the upper arm, the thigh
		TwoBones,  // the forearm, the lower leg
		Neck,      // the spine with its cord, the windpipe in front, the gullet, the great vessels
		None,      // only meat
	};

	namespace cutdetail
	{
		inline float fract(float v) { return v - std::floor(v); }

		/** GoreCutShader.h's Hash. */
		inline float shaderHash(float x, float y)
		{
			float a = fract(x * 0.1031f), b = fract(y * 0.1031f), c = fract(x * 0.1031f);
			const float d = a * (b + 33.33f) + b * (c + 33.33f) + c * (a + 33.33f);
			a += d;
			b += d;
			c += d;
			return fract((a + b) * c);
		}

		/** GoreCutShader.h's Muscle: which muscle of the cut (x, y) lies in: its random (`id`) and how far its edge is (cells). */
		inline void muscleAt(float x, float y, float& edge, float& id)
		{
			const float px = x * 0.34f + 0.22f * std::sin(y * 1.1f + 1.7f * std::sin(x * 0.6f));
			const float py = y * 0.34f + 0.22f * std::sin(x * 1.3f + 1.4f * std::sin(y * 0.7f));
			const float ix = std::floor(px), iy = std::floor(py);
			float best = 8.0f, second = 8.0f;
			id = 0.0f;
			for (int j = -1; j <= 1; ++j)
			{
				for (int i = -1; i <= 1; ++i)
				{
					const float cx = ix + i, cy = iy + j;
					const float dx = cx + shaderHash(cx, cy) * 0.85f + 0.075f - px;
					const float dy = cy + shaderHash(cy + 19.19f, cx - 7.31f) * 0.85f + 0.075f - py;
					const float d = dx * dx + dy * dy;
					if (d < best)
					{
						second = best;
						best = d;
						id = shaderHash(cx + 3.3f, cy + 1.1f);
					}
					else if (d < second)
					{
						second = d;
					}
				}
			}
			edge = std::sqrt(second) - std::sqrt(best);
		}

		/** A smooth random wobble round a circle, about -1 to 1. */
		struct Wave
		{
			float phase[4], amp[4];
			explicit Wave(Rand& r)
			{
				static const float base[4] = {0.5f, 0.3f, 0.2f, 0.12f};
				for (int i = 0; i < 4; ++i)
				{
					phase[i] = r.range(0.0f, 2.0f * kPi);
					amp[i] = base[i] * r.range(0.6f, 1.4f);
				}
			}
			float at(float theta) const
			{
				static const float freq[4] = {2.0f, 3.0f, 5.0f, 9.0f};
				float sum = 0.0f;
				for (int i = 0; i < 4; ++i)
				{
					sum += amp[i] * std::sin(freq[i] * theta + phase[i]);
				}
				return sum;
			}
		};
	}

	/** How far a cut's muscle stands out at (x, y) cm of its plane: each at its own height, rounded, a groove between two. About
	 *  -0.45 to 0.75 cm on a grown arm; `size` smaller on a thin limb. */
	inline float muscleHeight(float x, float y, float size)
	{
		float edge = 0.0f, id = 0.0f;
		cutdetail::muscleAt(x, y, edge, id);
		return size * ((id - 0.35f) * 0.95f * smooth(edge / 0.16f) + 0.16f * smooth(edge / 0.5f) - 0.30f * (1.0f - smooth(edge / 0.12f)));
	}

	/** A grid of points closed round its columns; `at(row, col)` adds one point to `m` and gives its index. Faces out along
	 *  cross(row step, column step). */
	inline void cutRings(Mesh& m, int rows, int cols, const std::function<int(int, int)>& at)
	{
		std::vector<int> id(static_cast<size_t>(rows * cols));
		for (int r = 0; r < rows; ++r)
		{
			for (int c = 0; c < cols; ++c)
			{
				id[static_cast<size_t>(r * cols + c)] = at(r, c);
			}
		}
		for (int r = 0; r + 1 < rows; ++r)
		{
			for (int c = 0; c < cols; ++c)
			{
				const int a = id[static_cast<size_t>(r * cols + c)], b = id[static_cast<size_t>((r + 1) * cols + c)];
				const int d = id[static_cast<size_t>(r * cols + (c + 1) % cols)], e = id[static_cast<size_t>((r + 1) * cols + (c + 1) % cols)];
				m.tri(a, b, d);
				m.tri(b, e, d);
			}
		}
	}

	/**
	 * A snapped bone standing out along +Z round (cx, cy): its wall from `bottom` up, broken slantwise (one side stands `slant`
	 * higher), with splinters and a nicked edge; a thick ring of hard bone, the marrow sunk inside. `squash` its depth against
	 * its width.
	 */
	inline void addSnappedBone(Mesh& m, Rand& rand, float cx, float cy, float radius, float squash, float bottom, float top, float slant)
	{
		constexpr int cols = 40;
		const cutdetail::Wave wave(rand);
		const float lean = rand.range(0.0f, 2.0f * kPi);
		float tops[cols];
		float splinter[3], tall[3], wide[3];
		for (int k = 0; k < 3; ++k)
		{
			splinter[k] = lean + rand.range(-1.1f, 1.1f);
			tall[k] = rand.range(0.25f, 0.8f) * radius;
			wide[k] = rand.range(0.14f, 0.32f);
		}
		for (int c = 0; c < cols; ++c)
		{
			const float a = 2.0f * kPi * c / cols;
			float z = top + slant * (0.5f + 0.5f * std::cos(a - lean)) + 0.10f * radius * wave.at(a * 2.0f) + 0.07f * radius * rand.range(-1.0f, 1.0f);
			for (int k = 0; k < 3; ++k)
			{
				const float d = std::fabs(std::remainder(a - splinter[k], 2.0f * kPi)) / wide[k];
				z += tall[k] * std::fmax(0.0f, 1.0f - d);
			}
			tops[c] = z;
		}
		// Rows from the marrow's middle out, over the broken edge and down the wall to its foot.
		const float inner = 0.66f;
		cutRings(m, 9, cols, [&](int r, int c)
		{
			const float a = 2.0f * kPi * c / cols;
			const float ripple = 1.0f + 0.05f * wave.at(a);
			float rr = 1.0f, z = tops[c];
			m.part = cutpart::kBone;
			switch (r)
			{
			case 8: z = bottom; rr = 1.12f; break;
			case 7: z = lerpf(bottom, tops[c], 0.35f); rr = 1.05f; break;
			case 6: z = lerpf(bottom, tops[c], 0.7f); break;
			case 5: z = tops[c] - 0.06f * radius; break;
			case 4: rr = 0.94f; break;
			case 3: rr = inner + 0.03f; z = tops[c] - 0.10f * radius * (1.0f + wave.at(a * 3.0f)); break;
			case 2: rr = inner; z = tops[c] - 0.28f * radius; break;
			case 1: rr = inner * 0.55f; z = lerpf(tops[c], top, 0.45f) - 0.38f * radius + 0.08f * radius * wave.at(a * 2.0f + 1.0f); m.part = cutpart::kMarrow; break;
			default: rr = 0.0f; z = top + 0.45f * slant - 0.38f * radius; m.part = cutpart::kMarrow; break;
			}
			if (r == 2)
			{
				m.part = cutpart::kMarrow;
			}
			const float x = rr * radius * ripple * squash * std::cos(a), y = rr * radius * ripple * std::sin(a);
			const bool wall = r >= 5;
			const int id = m.add(V3(cx + x, cy + y, z), m.part == cutpart::kBone ? kBone : kMarrow, wall ? a * radius : cx + x, wall ? z : cy + y);
			return id;
		});
	}

	/** A torn vessel (or the windpipe, the gullet): a pale open tube standing out of the cut, dark inside. */
	inline void addOpenTube(Mesh& m, Rand& rand, float cx, float cy, float rx, float ry, float wall, float bottom, float top, const C4& colour)
	{
		constexpr int cols = 20;
		const cutdetail::Wave wave(rand);
		const float lx = rand.range(-0.35f, 0.35f) * (top - bottom), ly = rand.range(-0.35f, 0.35f) * (top - bottom);
		cutRings(m, 6, cols, [&](int row, int c)
		{
			const int r = 5 - row;  // (from the dark inside out over the rim and down)
			const float a = 2.0f * kPi * c / cols;
			const float torn = top + 0.25f * std::fmin(rx, ry) * wave.at(a * 1.5f);
			const float z[6] = {bottom, lerpf(bottom, torn, 0.6f), torn, torn - 0.03f, torn - 0.5f * rx, torn - 0.9f * rx - 0.2f};
			const float s[6] = {1.1f, 1.0f, 1.05f, 1.0f - wall, 1.0f - wall * 1.1f, 0.0f};
			const float up = clamp01((z[r] - bottom) / std::fmax(top - bottom, 0.1f));
			m.part = r < 4 ? cutpart::kPale : cutpart::kHole;
			const float x = cx + lx * up * up + rx * s[r] * std::cos(a), y = cy + ly * up * up + ry * s[r] * std::sin(a) * (1.0f + 0.12f * wave.at(a));
			return m.add(V3(x, y, z[r]), r < 4 ? colour : kHole, a * rx, z[r]);
		});
	}

	/** A strand hanging out of a cut from `root`: a strip of torn muscle (`pale` 0) or a tendon (1), going out along `out` and
	 *  then over towards `fall`, frayed thin at its end. */
	inline void addStrand(Mesh& m, Rand& rand, const V3& root, const V3& out, const V3& fall, float length, float radius, float pale)
	{
		constexpr int rows = 11, cols = 8;
		const float before = m.share;
		const float turn = rand.range(0.0f, 2.0f * kPi), flat = lerpf(0.45f, 0.75f, rand.next()), bend = rand.range(1.0f, 2.6f);
		const V3 sideways = normalize(cross(out, fall), V3(1, 0, 0)) * rand.range(-0.5f, 0.5f);
		std::vector<V3> path;
		V3 p = root - out * (0.4f * radius + 0.15f);
		for (int r = 0; r < rows; ++r)
		{
			path.push_back(p);
			const float t = static_cast<float>(r) / (rows - 1);
			p += normalize(out * std::cos(bend * t) + (fall + sideways) * std::sin(bend * t)) * (r >= rows - 3 ? 0.35f * radius : length / (rows - 3));
		}
		std::vector<V3> tan, side, up;
		pathFrames(path, tan, side, up);
		m.part = cutpart::kFibre;
		m.share = pale;
		cutRings(m, rows, cols, [&](int r, int c)
		{
			const float t = static_cast<float>(r) / (rows - 1);
			const float a = 2.0f * kPi * c / cols;
			const float fray = r == rows - 1 ? 0.05f : (r == rows - 2 ? 0.42f : 1.0f - 0.45f * t) * (1.0f + 0.22f * std::sin(9.0f * t + turn) * t);
			const float x = std::cos(a) * radius * fray, y = std::sin(a) * radius * flat * fray;
			return m.add(path[static_cast<size_t>(r)] + side[static_cast<size_t>(r)] * (x * std::cos(turn) - y * std::sin(turn)) +
					up[static_cast<size_t>(r)] * (x * std::sin(turn) + y * std::cos(turn)),
				pale > 0.5f ? kCord : kMuscle, a * radius, t * length + turn);
		});
		m.part = cutpart::kTinted;
		m.share = before;
	}

	/**
	 * A flap of torn skin on the edge of a cut: from the edge's points `foot` (its foot runs along them), out along `out` and
	 * curling over away from the cut (`curl` radians in all; below 0 it falls in over it), its outside skin, its underside
	 * dermis with fat on it. `away(k)`: the way out of the wound's middle at foot point k.
	 */
	inline void addFlap(Mesh& m, Rand& rand, const std::vector<V3>& foot, const std::vector<V3>& away, const V3& out, float length, float curl, const C4& skin,
		float outer = cutpart::kFace)
	{
		constexpr int rows = 9;
		const int half = static_cast<int>(foot.size());
		const int cols = half * 2;
		const float thick = std::fmin(0.38f, 0.16f * length + 0.08f);
		const float ragged = rand.range(0.0f, 9.0f), lop = rand.range(-0.35f, 0.35f);
		const float start = curl > 0.0f ? 0.35f : -0.1f;
		const float wide = 0.5f * goreshape::length(foot.back() - foot.front());
		// A torn edge's zigzag must not run on through the whole flap, or it stands in pleats like a fan: gone a little way out.
		std::vector<V3> line = foot, side = away;
		for (int pass = 0; pass < 2 * half; ++pass)
		{
			const std::vector<V3> l = line, a = side;
			for (size_t i = 1; i + 1 < line.size(); ++i)
			{
				line[i] = l[i - 1] * 0.25f + l[i] * 0.5f + l[i + 1] * 0.25f;
				side[i] = normalize(a[i - 1] * 0.25f + a[i] * 0.5f + a[i + 1] * 0.25f);
			}
		}
		cutRings(m, rows, cols, [&](int r, int c)
		{
			const bool top = c < half;
			const int k = top ? half - 1 - c : c - half;
			const float u = 2.0f * k / std::max(half - 1, 1) - 1.0f;  // -1 to 1 across
			const float t = static_cast<float>(r) / (rows - 1);
			// Narrower and torn towards its tip, the tip off to one side.
			const float own = std::pow(clamp01(1.0f - std::pow(std::fabs(u - lop * (1.0f - std::fabs(u))), 3.0f)), 0.6f) *
				(0.68f + 0.20f * std::sin(u * 3.0f + ragged) + 0.12f * std::sin(u * 7.0f + 2.0f * ragged)) *
				(0.70f + 0.30f * noise(V3(u * wide * 1.6f + 20.0f * ragged, 0.0f, 0.0f), 91u) + 0.25f * noise(V3(u * wide * 4.5f, 20.0f * ragged, 0.0f), 92u));
			const float reach = t * length * std::fmax(own, 0.03f);
			const int mid = half / 2;
			const float smooth = clamp01(t * 4.0f);
			const V3 a = normalize(away[static_cast<size_t>(k)] * (1.0f - smooth) + side[static_cast<size_t>(k)] * smooth);
			// Walked along the curl.
			V3 p = foot[static_cast<size_t>(k)] * (1.0f - smooth) + line[static_cast<size_t>(k)] * smooth;
			V3 dir = out;
			for (int s = 0; s < 5; ++s)
			{
				const float f = start + curl * (reach / std::fmax(length, 0.1f)) * ((s + 0.5f) / 5.0f);
				dir = out * std::cos(f) + a * std::sin(f);
				p += dir * (reach / 5.0f);
			}
			p += (foot[static_cast<size_t>(mid)] - foot[static_cast<size_t>(k)]) * (0.10f * t * t);
			const V3 under = normalize(a * std::cos(start + curl * t) - out * std::sin(start + curl * t));
			const float th = thick * (1.0f - 0.6f * t);
			if (!top)
			{
				p = p - under * th;
			}
			m.part = outer;
			m.share = top ? 1.02f : lerpf(0.90f, 0.95f, t);
			return m.add(p, skin, u * wide + ragged, reach);  // (its own size in cm, the same on both sides: no squeezed or jumping pattern)
		});
		m.part = cutpart::kTinted;
		m.share = 0.0f;
	}

	/** One cut across a limb or the neck. */
	struct CutFace
	{
		/** The skin's edge at an angle from the front (radians): how far out, how high along Z (cm). */
		std::function<void(float, float&, float&)> edge;
		/** What the face must stay over, where that was measured (a joint under it, a lean): height at a share of the way out (0 to 1) and
		 *  an angle. Unset: a face from the middle's height to the edge's. */
		std::function<float(float, float)> floor;
		float radius = 5.0f;      // its mean radius
		float height = 0.0f;      // its mean height
		float lift = 0.0f;        // the whole face this far out (cm)
		bool fitted = true;       // the edge is the skin's own, measured: no lip, nothing past it but flaps
		float clothOuter = 1.0f;  // over 1: a clothed limb; the soaked cloth reaches out to this many radii
		C4 skin;
		CutKind kind = CutKind::OneBone;
		uint32_t seed = 1;
	};

	/** The whole end of a cut limb or neck. */
	inline Mesh makeCutFace(const CutFace& cut)
	{
		Mesh m;
		Rand rand(cut.seed);
		for (int i = 0; i < 4; ++i)
		{
			rand.next();
		}
		const float R = cut.radius;
		const float size = std::fmin(1.0f, R / 4.5f);
		const bool clothed = cut.clothOuter > 1.01f;
		const cutdetail::Wave bulge(rand), torn(rand);
		// (Which muscles it shows: the plane moved, not the shapes on it.)
		const float su = rand.range(-40.0f, 40.0f), sv = rand.range(-40.0f, 40.0f);
		const float tilt = rand.range(0.0f, 2.0f * kPi);
		// The skin did not part in one line: it is torn off down the limb in places, the fat and meat bare there (cm).
		float tearAt[5], tearWide[5], tearDeep[5];
		for (int i = 0; i < 5; ++i)
		{
			tearAt[i] = 2.0f * kPi * (i + rand.range(0.1f, 0.9f)) / 5.0f;
			tearWide[i] = rand.range(0.18f, 0.55f);
			tearDeep[i] = rand.range(0.1f, 0.34f) * R;
		}
		const auto notch = [&](float theta)
		{
			float deep = 0.05f * R * std::fmax(0.0f, torn.at(theta * 3.0f));
			for (int i = 0; i < 5; ++i)
			{
				const float d = std::fabs(std::remainder(theta - tearAt[i], 2.0f * kPi)) / tearWide[i];
				deep = std::fmax(deep, tearDeep[i] * std::pow(std::fmax(0.0f, 1.0f - d), 0.7f));
			}
			return deep;
		};
		const auto faceZ = [&](float f, float theta, float x, float y)
		{
			float er = R, ez = 0.0f;
			cut.edge(theta, er, ez);
			const float fc = std::fmin(f, 1.0f);
			float z = (cut.floor ? cut.floor(fc, theta) : lerpf(cut.height, ez, fc * fc)) + cut.lift + (cut.fitted ? 0.45f * size : 0.10f * R * (1.0f - fc * fc));
			if (f <= 1.0f)
			{
				const float meat = 1.0f - smooth((f - 0.60f) / 0.18f);
				z += meat * (muscleHeight(x + su, y + sv, size) + 0.05f * R * std::cos(theta - tilt) * f + 0.03f * R * bulge.at(theta * 1.3f + f * 2.0f));
				z += 0.10f * size * smooth((f - 0.70f) / 0.08f) * (1.0f + 0.8f * bulge.at(theta * 3.0f)) * (1.0f - smooth((f - 0.9f) / 0.1f));
				z -= cut.fitted ? 0.25f * size * smooth((f - 0.88f) / 0.12f) : 0.0f;
				z -= cut.fitted ? 0.0f : notch(theta) * smooth((f - 0.74f) / 0.26f);
				return z;
			}
			return z - (cut.fitted ? 0.70f * size + 0.5f * notch(theta) : notch(theta)) - (clothed ? 0.0f : std::fmin((f - 1.0f) / 0.05f, 1.0f) * 0.25f);
		};
		static const float rings[] = {0.0f, 0.05f, 0.10f, 0.15f, 0.20f, 0.25f, 0.30f, 0.35f, 0.40f, 0.45f, 0.50f, 0.55f, 0.60f, 0.65f, 0.69f, 0.73f, 0.77f,
			0.81f, 0.85f, 0.88f, 0.91f, 0.935f, 0.955f, 0.975f, 0.99f, 1.0f, 1.02f, 1.05f};
		constexpr int ringCount = static_cast<int>(sizeof(rings) / sizeof(rings[0]));
		constexpr int cols = 96;
		const float skirt = 0.12f * R + 0.6f;
		const C4 cloth(0.26f, 0.05f, 0.035f, 0.45f);
		cutRings(m, ringCount + 1, cols, [&](int row, int c)
		{
			const float theta = 2.0f * kPi * c / cols;
			const bool hang = row == ringCount;  // the edge hanging back over the limb
			const float f = rings[std::min(row, ringCount - 1)];
			float er = R, ez = 0.0f;
			cut.edge(theta, er, ez);
			// The edge is torn, not round. (On a measured edge only a little: it covers the skin's own hole.)
			const float rag = f >= 0.9f ? 1.0f + (cut.fitted ? 0.018f : 0.06f) * torn.at(theta) * smooth((f - 0.9f) / 0.1f) : 1.0f;
			const float spread = clothed && f > 1.0f ? 1.0f + (f - 1.0f) / 0.05f * (cut.clothOuter - 1.0f) : (cut.fitted ? std::fmin(f, 1.02f) : f);
			const float rr = er * 1.015f * rag * (hang ? (clothed ? cut.clothOuter * 0.97f : (cut.fitted ? (notch(theta) > 0.04f * R ? 1.015f : 0.96f) : 0.88f)) : spread);
			const float x = rr * std::cos(theta), y = rr * std::sin(theta);
			const float z = hang ? ez - notch(theta) - (skirt + cut.lift) * (0.75f + 0.25f * torn.at(theta * 1.7f + 1.0f)) : faceZ(f, theta, x, y);
			m.part = clothed && f > 1.0f ? cutpart::kCloth : cutpart::kFace;
			m.share = clothed && f > 1.0f ? 1.05f : std::fmin(f, 1.0f) - 0.55f * smooth((f - 0.7f) / 0.2f) * std::fmin(notch(theta) / R, 0.30f);
			if (hang && !clothed)
			{
				m.share = 0.95f;  // raw underneath, wet: clean skin there stood out against the soaked skin round it
			}
			// (What hangs is laid out on past the edge, or its pattern would run down it in stripes.)
			const float on = hang ? std::fmax(0.0f, faceZ(1.05f, theta, x, y) - z) / std::fmax(rr, 0.1f) : 0.0f;
			return m.add(V3(x, y, z), clothed && f > 1.0f ? cloth : cut.skin, x * (1.0f + on) + su, y * (1.0f + on) + sv);
		});
		m.share = 0.0f;
		// The highest of the face round a spot.
		const auto over = [&](float x, float y, float r)
		{
			float most = -1e9f;
			for (int i = 0; i < 8; ++i)
			{
				const float a = 2.0f * kPi * i / 8.0f;
				const float px = x + r * std::cos(a), py = y + r * std::sin(a);
				const float theta = std::atan2(py, px);
				float er = R, ez = 0.0f;
				cut.edge(theta, er, ez);
				most = std::fmax(most, faceZ(std::sqrt(px * px + py * py) / std::fmax(er, 0.1f), theta, px, py));
			}
			return most;
		};
		std::vector<V3> taken;  // x, y and how wide: vessels and strands keep off the bones
		const auto bone = [&](float x, float y, float r, float squash, float rise, float slant)
		{
			addSnappedBone(m, rand, x * R, y * R, r * R, squash, (cut.floor ? cut.floor(0.0f, 0.0f) : cut.height) + cut.lift - 0.8f, over(x * R, y * R, r * R) - 0.1f + rise * R, slant * R);
			taken.push_back(V3(x * R, y * R, r * R));
		};
		switch (cut.kind)
		{
		case CutKind::OneBone:
			bone(0.05f + rand.range(-0.05f, 0.05f), rand.range(-0.06f, 0.06f), 0.25f, rand.range(0.85f, 1.0f), 0.05f + rand.range(0.0f, 0.12f), rand.range(0.18f, 0.42f));
			break;
		case CutKind::TwoBones:
			bone(-0.30f + rand.range(-0.04f, 0.04f), 0.08f, 0.21f, rand.range(0.7f, 0.95f), rand.range(0.02f, 0.2f), rand.range(0.12f, 0.35f));
			bone(0.32f, -0.12f + rand.range(-0.04f, 0.04f), 0.155f, rand.range(0.8f, 1.0f), rand.range(0.0f, 0.22f), rand.range(0.08f, 0.3f));
			break;
		case CutKind::Neck:
		{
			// The spine a little behind the middle: the vertebra's body, two wings and the spinous process, the cord in its canal.
			bone(-0.14f, 0.0f, 0.21f, 0.8f, 0.0f, 0.05f);
			for (const float side : {-1.0f, 1.0f})
			{
				bone(-0.34f, side * 0.25f, 0.075f, 1.5f, -0.01f, 0.05f);
			}
			bone(-0.62f, 0.03f, 0.06f, 1.7f, -0.02f, 0.04f);
			const float cz = over(-0.40f * R, 0.0f, 0.08f * R);
			addOpenTube(m, rand, -0.40f * R, 0.0f, 0.12f * R, 0.14f * R, 0.3f, cz - 0.9f, cz + 0.02f * R, kBone);
			addStrand(m, rand, V3(-0.40f * R, 0.0f, cz), V3(0, 0, 1), V3(-0.3f, rand.range(-1.0f, 1.0f), 0), 0.22f * R + 0.5f, 0.075f * R, 1.0f);
			// In front the windpipe, fallen in at the back; the gullet behind it; the great vessels either side.
			const float wz = over(0.47f * R, 0.0f, 0.18f * R);
			addOpenTube(m, rand, 0.47f * R, 0.0f, 0.155f * R, 0.19f * R, 0.26f, wz - 1.2f, wz + 0.09f * R, kCartilage);
			const float gz = over(0.22f * R, 0.03f * R, 0.12f * R);
			addOpenTube(m, rand, 0.20f * R, 0.03f * R, 0.06f * R, 0.15f * R, 0.5f, gz - 0.8f, gz + 0.03f * R, C4(0.45f, 0.17f, 0.14f, 0.1f));
			taken.push_back(V3(0.47f * R, 0.0f, 0.2f * R));
			taken.push_back(V3(-0.40f * R, 0.0f, 0.16f * R));
			for (const float side : {-1.0f, 1.0f})
			{
				const float ax = rand.range(0.18f, 0.28f) * R, ay = side * rand.range(0.36f, 0.44f) * R, az = over(ax, ay, 0.06f * R);
				addOpenTube(m, rand, ax, ay, 0.055f * R, 0.055f * R, 0.4f, az - 0.8f, az + rand.range(0.02f, 0.12f) * R, kVessel);
				addOpenTube(m, rand, ax + 0.03f * R, ay + side * 0.12f * R, 0.07f * R, 0.045f * R, 0.25f, az - 0.8f, az + rand.range(0.0f, 0.05f) * R, kVein);
				taken.push_back(V3(ax, ay, 0.1f * R));
			}
			break;
		}
		case CutKind::None:
			break;
		}
		const auto spot = [&](float least, float most, float& x, float& y)
		{
			for (int tries = 0; tries < 24; ++tries)
			{
				const float a = rand.range(0.0f, 2.0f * kPi), d = std::sqrt(rand.range(least * least, most * most)) * R;
				x = d * std::cos(a);
				y = d * std::sin(a);
				bool free = true;
				for (const V3& t : taken)
				{
					free = free && (x - t.x) * (x - t.x) + (y - t.y) * (y - t.y) > 1.7f * t.z * t.z;
				}
				if (free)
				{
					return;
				}
			}
		};
		if (cut.kind == CutKind::OneBone || cut.kind == CutKind::TwoBones)
		{
			// The limb's artery and vein side by side, and a small one.
			float x = 0.0f, y = 0.0f;
			spot(0.35f, 0.5f, x, y);
			const float z = over(x, y, 0.07f * R);
			const float r = std::clamp(0.055f * R, 0.2f, 0.42f);
			addOpenTube(m, rand, x, y, r, r, 0.4f, z - 0.8f, z + rand.range(0.05f, 0.5f) * size, kVessel);
			addOpenTube(m, rand, x + r * 1.9f, y + r * 0.6f, r * 1.2f, r * 0.8f, 0.25f, z - 0.8f, z + rand.range(0.0f, 0.25f) * size, kVein);
			taken.push_back(V3(x + r, y, r * 2.0f));
		}
		// What tore instead of being cut: tendons and nerves, strips of muscle.
		const int strands = 3 + static_cast<int>(rand.next() * 4.0f);
		for (int i = 0; i < strands; ++i)
		{
			float x = 0.0f, y = 0.0f;
			spot(0.2f, 0.62f, x, y);
			const bool tendon = i % 2 == 0;
			const float z = over(x, y, 0.1f) - 0.15f;
			const float a = std::atan2(y, x) + rand.range(-0.8f, 0.8f);
			addStrand(m, rand, V3(x, y, z), V3(0, 0, 1), V3(std::cos(a), std::sin(a), -0.25f), (tendon ? rand.range(0.45f, 1.15f) : rand.range(0.22f, 0.55f)) * R + 0.4f,
				(tendon ? rand.range(0.020f, 0.042f) : rand.range(0.06f, 0.11f)) * R, tendon ? rand.range(0.75f, 1.0f) : rand.range(0.0f, 0.12f));
		}
		// Flaps of torn skin (or, on a clothed limb, tatters of the soaked cloth) round the edge.
		const int flaps = 5 + static_cast<int>(rand.next() * 3.0f);
		float at = rand.range(0.0f, 2.0f * kPi);
		for (int i = 0; i < flaps; ++i)
		{
			at += 2.0f * kPi / flaps * rand.range(0.75f, 1.25f);
			const float wide = rand.range(0.24f, 0.62f);
			std::vector<V3> foot, away;
			for (int k = 0; k < 11; ++k)
			{
				const float theta = at + wide * (k / 5.0f - 1.0f);
				float er = R, ez = 0.0f;
				cut.edge(theta, er, ez);
				er *= 1.02f * (clothed ? cut.clothOuter : 1.0f);
				foot.push_back(V3(er * std::cos(theta), er * std::sin(theta), ez + cut.lift - (clothed ? 0.1f : 0.35f) - (cut.fitted ? 0.0f : notch(theta))));
				away.push_back(V3(std::cos(theta), std::sin(theta), 0.0f));
			}
			addFlap(m, rand, foot, away, V3(0, 0, 1), rand.range(0.22f, 0.55f) * R, rand.next() < 0.25f ? rand.range(-1.4f, -0.6f) : rand.range(1.2f, 2.6f), clothed ? cloth : cut.skin,
				clothed ? cutpart::kCloth : cutpart::kFace);
		}
		m.computeNormals();
		return m;
	}

	/** A small loose piece of a burst body. */
	enum class ScrapKind
	{
		Meat,  // a torn slab of muscle with skin and fat left on one side
		Bone,  // a splintered shard, meat clinging to it
		Rib,   // a snapped curved rib with the meat between two ribs on it
		Clot,  // a dark wet lump
	};

	/** One scrap about `size` cm long, its middle at the origin, lying flat (its thin way is Z). */
	inline Mesh makeScrap(ScrapKind kind, float size, const C4& skin, uint32_t seed)
	{
		Mesh m;
		Rand rand(seed * 3u + 11u);
		for (int i = 0; i < 4; ++i)
		{
			rand.next();
		}
		const float half = 0.5f * size;
		if (kind == ScrapKind::Meat || kind == ScrapKind::Clot)
		{
			// Longer than wide, thin, bent, its rim ragged with fibres; the skin side up or down.
			const V3 radii(half, half * rand.range(0.45f, 0.8f), half * (kind == ScrapKind::Clot ? 0.35f : rand.range(0.24f, 0.4f)));
			const float bend = rand.range(-0.5f, 0.5f), twist = rand.range(-0.5f, 0.5f);
			const bool skinned = kind == ScrapKind::Meat && rand.next() < 0.6f;
			const uint32_t s = seed;
			constexpr int rows = 14, cols = 26;
			cutRings(m, rows + 1, cols, [&](int r, int c)
			{
				const float phi = kPi * r / rows, a = 2.0f * kPi * c / cols;
				const V3 dir(std::sin(phi) * std::cos(a), std::sin(phi) * std::sin(a), std::cos(phi));
				// Flat faces and a torn rim: long teeth of fibres round the edge.
				const float rim = std::pow(std::sin(phi), 4.0f);
				const float rag = 1.0f + 0.30f * fbm(V3(std::cos(a) * 1.6f, std::sin(a) * 1.6f, 3.0f), s, 2) + rim * 0.34f * (noise(V3(std::cos(a) * 5.0f, std::sin(a) * 5.0f, 9.0f), s + 1u) - 0.4f);
				const float z = (dir.z > 0.0f ? 1.0f : -1.0f) * std::pow(std::fabs(dir.z), 0.55f);
				V3 p(dir.x * radii.x * rag, dir.y * radii.y * rag, z * radii.z * (0.8f + 0.45f * fbm(V3(dir.x, dir.y, z) * 2.2f, s + 2u, 2)));
				if (dir.z < 0.2f || !skinned)
				{
					p.z += muscleHeight(p.x + 9.0f * (s % 13u), p.y, std::fmin(0.8f, size * 0.05f)) * (dir.z > 0.0f ? 1.0f : -1.0f) * (1.0f - rim);
				}
				const float u = p.x / half;
				p.z += bend * half * u * u + twist * u * p.y;
				const bool top = skinned && dir.z > 0.0f;
				m.part = kind == ScrapKind::Clot ? cutpart::kTinted : (top ? cutpart::kFace : cutpart::kTinted);
				// On the skin side: skin in the middle, dermis and fat bared towards the rim.
				m.share = top ? 1.05f - 0.36f * smooth((std::sin(phi) - 0.55f) / 0.45f) : 0.0f;
				const C4 flesh = kind == ScrapKind::Clot ? C4(0.10f, 0.010f, 0.012f, 0.02f)
					: mix(kMuscle, kFat, smooth((noise(p * 0.45f, s + 5u) - 0.62f) * 6.0f) * 0.9f);
				// (One tissue on each side: no blending from the skin's part to the meat's across a face, which would pass through bone.)
				if (!top && skinned)
				{
					m.part = cutpart::kFace;
					m.share = 0.60f * std::fmin(1.0f, -dir.z * 2.0f) * 0.3f + 0.70f * (1.0f - std::fmin(1.0f, -dir.z * 2.0f));
				}
				return m.add(p, top ? skin : flesh, p.x + 9.0f * (s % 13u), p.y + (top ? 40.0f : 0.0f));
			});
			m.part = cutpart::kTinted;
			m.share = 0.0f;
			for (int i = 0; i < (kind == ScrapKind::Clot ? 0 : 4); ++i)
			{
				const float a = rand.range(0.0f, 2.0f * kPi);
				const V3 out(std::cos(a), std::sin(a), 0.0f);
				addStrand(m, rand, V3(out.x * radii.x, out.y * radii.y, 0.0f) * 0.7f, out, V3(0, 0, -1), rand.range(0.25f, 0.6f) * size, rand.range(0.02f, 0.05f) * size, rand.next() < 0.4f ? 0.9f : 0.05f);
			}
		}
		else
		{
			const bool rib = kind == ScrapKind::Rib;
			const float radius = rib ? size * 0.036f + 0.15f : size * rand.range(0.07f, 0.11f);
			Mesh shaft;
			addSnappedBone(shaft, rand, 0.0f, 0.0f, radius, rib ? 0.6f : rand.range(0.5f, 0.9f), 0.0f, half * 0.8f, half * rand.range(0.2f, 0.5f));
			Mesh other;
			addSnappedBone(other, rand, 0.0f, 0.0f, radius, rib ? 0.6f : 0.75f, 0.0f, half * 0.8f, half * rand.range(0.2f, 0.5f));
			other.transform([](const V3& p) { return V3(p.x, -p.y, -p.z); });
			m.append(shaft);
			m.append(other);
			const float bend = rib ? 0.32f * size : 0.03f * size;
			// Meat along it.
			for (int i = 0; i < (rib ? 7 : 4); ++i)
			{
				const float z = rand.range(-0.75f, 0.75f) * half;
				addStrand(m, rand, V3(0.0f, (rand.next() < 0.5f ? -0.5f : 0.5f) * radius, z), V3(0, rand.range(-1.0f, 1.0f), 0.3f), V3(rand.range(-0.4f, 0.4f), 0, rand.next() < 0.5f ? 1.0f : -1.0f),
					rand.range(0.2f, 0.5f) * size, radius * rand.range(0.35f, 0.9f), rand.next() < 0.3f ? 0.85f : 0.05f);
			}
			m.transform([](const V3& p) { return V3(p.z, p.y, -p.x); });
			// (Lying down: the bend in its own plane.)
			m.transform([&](const V3& p) { const float u = p.x / half; return V3(p.x, p.y + bend * (0.5f - u * u), p.z); });
		}
		m.computeNormals();
		return m;
	}
}
