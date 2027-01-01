// Tears a dressed preview body as the game does (GoreTorso.cpp, with its own GoreTorsoCap.h and GoreClothTear.h) and writes the pieces, so
// `cloth --torn` can settle their clothes and tools/cloth/torn_film.py can draw them (docs/design/cloth.md "Torn cloth").
//
//   g++ -std=c++20 -O2 -I game/Source/Rim3D tools/cloth/torn_piece.cpp -o torn_piece
//   torn_piece <in> <out> <seed>
//
// In: floats: the pelvis's height, the neck's height, the body's size; then twice (skin, clothes): how many corners, how many triangles,
// a corner's x y z, normal, share on the trunk, u v (cm, z up, front -y, the body's left +x), then the triangles' corners.
// Out, for each of the five pieces and each of its five meshes (skin, clothes, flesh, soaked cloth, threads): corners, triangles, a
// corner's x y z, colour, u v, part, share; then the triangles; last the clothes' torn edge: corners, x y z.
#include "GoreTorsoCap.h"

#include <cstdio>
#include <fstream>
#include <iterator>

using namespace goreshape;

namespace
{
	struct Read
	{
		std::vector<V3> p, n;
		std::vector<float> torso, u, v;
		std::vector<int> t;
	};

	float gHips = 0.0f, gNeck = 0.0f, gScale = 1.0f;

	Read readMesh(const std::vector<float>& all, size_t& at)
	{
		Read m;
		const size_t corners = static_cast<size_t>(all[at]), triangles = static_cast<size_t>(all[at + 1]);
		at += 2;
		for (size_t k = 0; k < corners; ++k, at += 9)
		{
			const float* f = &all[at];
			m.p.push_back(V3(f[0], f[1], f[2]));
			m.n.push_back(V3(f[3], f[4], f[5]));
			m.torso.push_back(f[6]);
			m.u.push_back(f[7]);
			m.v.push_back(f[8]);
		}
		for (size_t k = 0; k < triangles * 3; ++k)
		{
			m.t.push_back(static_cast<int>(all[at++]));
		}
		return m;
	}

	void write(std::ofstream& out, const Mesh& m)
	{
		std::vector<float> f = {static_cast<float>(m.P.size()), static_cast<float>(m.T.size() / 3)};
		for (size_t k = 0; k < m.P.size(); ++k)
		{
			f.insert(f.end(), {m.P[k].x, m.P[k].y, m.P[k].z, m.C[k].r, m.C[k].g, m.C[k].b, m.U[k], m.V[k], m.Part[k], m.Share[k]});
		}
		f.insert(f.end(), m.T.begin(), m.T.end());
		out.write(reinterpret_cast<const char*>(f.data()), static_cast<std::streamsize>(f.size() * sizeof(float)));
	}

	int capSkin(const Mesh& skin, const float cuts[4], uint32_t seed, Mesh& out)
	{
		std::map<std::array<int, 3>, int> welded;
		std::vector<V3> at;
		std::vector<int> corner;
		V3 middle;
		for (const int v : skin.T)
		{
			const V3& p = skin.P[static_cast<size_t>(v)];
			const std::array<int, 3> key = {static_cast<int>(std::lround(p.x * 20.0f)), static_cast<int>(std::lround(p.y * 20.0f)), static_cast<int>(std::lround(p.z * 20.0f))};
			const auto [found, fresh] = welded.emplace(key, static_cast<int>(at.size()));
			if (fresh)
			{
				at.push_back(p);
				middle += p;
			}
			corner.push_back(found->second);
		}
		middle = middle * (1.0f / std::max<size_t>(at.size(), 1));
		int caps = 0;
		for (const std::vector<int>& loop : boundaryLoops(corner))
		{
			std::vector<V3> points;
			V3 mid;
			for (const int v : loop)
			{
				points.push_back(at[static_cast<size_t>(v)]);
				mid += points.back();
			}
			if (loopLength(points) < 12.0f * gScale || loop.size() < 8)
			{
				continue;
			}
			mid = mid * (1.0f / loop.size());
			CapFrame frame;
			frame.normal = normalize(loopNormal(points));
			frame.normal = dot(frame.normal, mid - middle) < 0.0f ? -frame.normal : frame.normal;
			frame.front = V3(0, -1, 0);
			frame.left = V3(1, 0, 0);
			frame.spine = V3(0, 3.0f * gScale, mid.z);
			frame.scale = gScale;
			CapKind kind = CapKind::Limb;
			if (loopContains(points, frame.normal, frame.spine))
			{
				static const CapKind byCut[4] = {CapKind::Pelvic, CapKind::Belly, CapKind::UpperBelly, CapKind::Chest};
				int nearest = 0;
				for (int k = 1; k < 4; ++k)
				{
					nearest = std::fabs(mid.z - gHips - cuts[k]) < std::fabs(mid.z - gHips - cuts[nearest]) ? k : nearest;
				}
				kind = loopLength(points) < 55.0f * gScale ? CapKind::Neck : byCut[nearest];
			}
			Mesh cap;
			if (!makeCap(points, frame, kind, seed * 13u + static_cast<uint32_t>(caps) * 101u + static_cast<uint32_t>(loop.size()), cap))
			{
				continue;
			}
			++caps;
			const int base = static_cast<int>(out.P.size());
			for (size_t k = 0; k < cap.P.size(); ++k)
			{
				out.part = cap.Part[k];
				out.share = cap.Share[k];
				out.add(cap.P[k], cap.C[k], cap.U[k], cap.V[k]);
			}
			for (const int v : cap.T)
			{
				out.T.push_back(base + v);
			}
		}
		return caps;
	}
}

int main(int argc, char** argv)
{
	std::ifstream in(argc > 1 ? argv[1] : "", std::ios::binary);
	const std::vector<char> bytes((std::istreambuf_iterator<char>(in)), {});
	if (argc < 4 || bytes.size() < 100)
	{
		std::printf("torn_piece <in> <out> <seed>\n");
		return 1;
	}
	std::vector<float> all(bytes.size() / sizeof(float));
	std::copy_n(bytes.data(), all.size() * sizeof(float), reinterpret_cast<char*>(all.data()));
	size_t at = 3;
	gHips = all[0];
	gNeck = all[1];
	gScale = all[2];
	const Read reads[2] = {readMesh(all, at), readMesh(all, at)};
	const uint32_t seed = static_cast<uint32_t>(std::atoi(argv[3]));
	const float tall = gNeck - gHips;
	float cuts[4];
	for (int k = 0; k < 4; ++k)
	{
		cuts[k] = tall * lerpf(0.25f, 0.58f, k / 3.0f);
	}
	TearFrame tears;
	tears.left = V3(1, 0, 0);
	tears.front = V3(0, -1, 0);
	tears.hips = V3(0, 0, gHips);
	tears.chest = V3(0, 0, gHips + 0.75f * tall);
	tears.scale = gScale;
	tears.seed = seed;
	std::ofstream out(argv[2], std::ios::binary);
	for (int band = 0; band < 5; ++band)
	{
		Mesh made[5];
		std::vector<V3> edge;
		for (int m = 0; m < 2; ++m)
		{
			const Read& read = reads[m];
			BandClip clip;
			clip.low = band > 0 ? cuts[band - 1] : -1e9f;
			clip.high = band < 4 ? cuts[band] : 1e9f;
			clip.lowHips = band == 1;
			clip.highHips = band == 0;
			clip.kind = m == 0 ? TearKind::Skin : TearKind::Woven;
			clip.frame = tears;
			clip.cell = (m == 0 ? 0.8f : 0.55f) * gScale;
			for (size_t t = 0; t + 2 < read.t.size(); t += 3)
			{
				BandClip::Corner corners[3];
				float most = 0.0f;
				for (int k = 0; k < 3; ++k)
				{
					const size_t v = static_cast<size_t>(read.t[t + static_cast<size_t>(k)]);
					corners[k].v = static_cast<int>(v);
					corners[k].p = read.p[v];
					corners[k].along = read.p[v].z - gHips;
					corners[k].torso = read.torso[v];
					most = std::fmax(most, read.torso[v]);
				}
				if (most >= 0.2f)
				{
					clip.add(corners);
				}
			}
			std::vector<V3> place, normal;
			std::vector<float> flat;
			const C4 cloth(0.02f, 0.10f, 0.32f, 0.7f);
			for (const BandClip::Point& point : clip.points)
			{
				V3 p, n;
				float u = 0.0f, v = 0.0f;
				for (int k = 0; k < 3; ++k)
				{
					const size_t from = static_cast<size_t>(point.v[k]);
					p += read.p[from] * point.s[k];
					n += read.n[from] * point.s[k];
					u += read.u[from] * point.s[k];
					v += read.v[from] * point.s[k];
				}
				n = normalize(n);
				p += n * point.lift;
				place.push_back(p);
				normal.push_back(n);
				flat.push_back(std::atan2(p.x, -p.y) * 14.0f);
				flat.push_back(p.z - gHips);
				made[m].share = point.inside;
				made[m].add(p, cloth, u, v);
			}
			made[m].T = clip.triangles;
			if (m == 1 && !clip.points.empty())
			{
				addSoak(made[3], clip, place, normal, flat, cloth);
				const TearLine line = clip.line(place, normal);
				edge = line.at;
				addTearTrim(made[4], line, clip.kind, cloth, gScale, seed + 31u + static_cast<uint32_t>(band), 1.0f);
			}
		}
		const int caps = capSkin(made[0], cuts, seed * 29u + static_cast<uint32_t>(band), made[2]);
		V3 middle;
		for (const V3& p : made[0].P)
		{
			middle += p * (1.0f / made[0].P.size());
		}
		const auto slump = [&](V3& p) { p = p + slumped(p, middle, V3(0, -1, 0), V3(0, 0, 1), gScale, seed + static_cast<uint32_t>(band)) - middle; };
		for (Mesh& m : made)
		{
			for (V3& p : m.P)
			{
				slump(p);
			}
			write(out, m);
		}
		std::vector<float> line = {static_cast<float>(edge.size())};
		for (V3& p : edge)
		{
			slump(p);
			line.insert(line.end(), {p.x, p.y, p.z});
		}
		out.write(reinterpret_cast<const char*>(line.data()), static_cast<std::streamsize>(line.size() * sizeof(float)));
		std::printf("piece %d: skin %zu, clothes %zu, flesh %zu (%d faces), threads %zu, edge %zu\n", band, made[0].P.size(), made[1].P.size(), made[2].P.size(), caps, made[4].P.size(), edge.size());
	}
	return 0;
}
