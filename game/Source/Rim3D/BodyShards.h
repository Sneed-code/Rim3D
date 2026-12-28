#pragma once

// Bodies of stone, iron, clay, ice, glass, slag and staves come apart (docs/design/golems.md "Coming apart"): what goes when, and the drawn body's
// own skin cut into solid lumps, each closed where it broke. Plain C++, so that the cloud's previews and the tests show the same breaking as the
// game. Centimetres or metres, whichever the skin is in.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace bodyshards
{
	/** How a body of some stuff comes apart. Lengths in centimetres. */
	struct FFall
	{
		enum class EWhen : uint8_t
		{
			Loosens,  // it stands, and one piece after the other loses its hold
			Struck,   // it goes down in one piece and breaks where it strikes the ground
		};
		std::string_view Name;
		EWhen When = EWhen::Loosens;
		float Wait = 0.0f;    // seconds before anything goes
		float Over = 0.0f;    // from the first piece to the last
		bool bUpward = false; // from its feet up, not from its crown down
		float Lump = 40.0f;   // how wide a lump is, about; what was laid as one stone or one stave stays one
		int Most = 40;        // lumps of a whole body: as many as the rule for loose things works out in full
		float Slow = 0.0f, Fast = 0.0f, Up = 0.0f;  // thrown outward, and up, cm a second
		float Trunk = 1.0f;   // share of it that breaks at all, from its ends in: iron leaves its boiler whole
	};

	inline constexpr std::array<FFall, 8> Falls{{
		{"stone", FFall::EWhen::Loosens, 0.10f, 0.60f, false, 46.0f, 44, 15.0f, 80.0f, 0.0f, 1.0f},
		{"statue", FFall::EWhen::Struck, 0.0f, 0.0f, false, 30.0f, 44, 60.0f, 230.0f, 110.0f, 1.0f},
		{"iron", FFall::EWhen::Struck, 0.0f, 0.12f, false, 60.0f, 26, 80.0f, 260.0f, 120.0f, 0.62f},
		{"clay", FFall::EWhen::Loosens, 0.16f, 0.75f, false, 38.0f, 40, 8.0f, 55.0f, 0.0f, 1.0f},
		{"ice", FFall::EWhen::Loosens, 0.09f, 0.08f, false, 30.0f, 56, 110.0f, 430.0f, 190.0f, 1.0f},
		{"glass", FFall::EWhen::Loosens, 0.16f, 0.10f, true, 26.0f, 52, 110.0f, 420.0f, 170.0f, 1.0f},
		{"slag", FFall::EWhen::Loosens, 0.22f, 0.45f, true, 30.0f, 48, 6.0f, 60.0f, 0.0f, 1.0f},
		{"cask", FFall::EWhen::Struck, 0.0f, 0.18f, false, 70.0f, 52, 130.0f, 400.0f, 210.0f, 1.0f},
	}};

	inline const FFall* FindFall(std::string_view Name)
	{
		for (const FFall& One : Falls)
		{
			if (One.Name == Name)
			{
				return &One;
			}
		}
		return nullptr;
	}

	/**
	 * When each bone lets go, 0 (first) to 1 (last): by how high it is, but nothing before what hangs on it, or an arm would be left in the air.
	 * Parents come before their children. `Up`: the lowest first; then what stands on a bone that goes has nothing under it and goes with it.
	 */
	inline std::vector<float> Order(const std::vector<float>& Heights, const std::vector<int>& Parents, bool bUp)
	{
		std::vector<float> Out(Heights.size(), 0.0f);
		if (Heights.empty())
		{
			return Out;
		}
		const auto [Low, High] = std::minmax_element(Heights.begin(), Heights.end());
		const float Span = std::max(*High - *Low, 1.0e-4f);
		for (size_t I = 0; I < Heights.size(); ++I)
		{
			const float Share = (Heights[I] - *Low) / Span;
			Out[I] = bUp ? Share : 1.0f - Share;
			if (Parents[I] >= 0)
			{
				Out[I] = std::min(Out[I], Out[static_cast<size_t>(Parents[I])]);
			}
		}
		return Out;
	}

	struct FPoint
	{
		float X = 0.0f, Y = 0.0f, Z = 0.0f;
	};
	inline FPoint operator+(const FPoint& A, const FPoint& B) { return {A.X + B.X, A.Y + B.Y, A.Z + B.Z}; }
	inline FPoint operator-(const FPoint& A, const FPoint& B) { return {A.X - B.X, A.Y - B.Y, A.Z - B.Z}; }
	inline FPoint operator*(const FPoint& A, float S) { return {A.X * S, A.Y * S, A.Z * S}; }
	inline float Dot(const FPoint& A, const FPoint& B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
	inline FPoint Cross(const FPoint& A, const FPoint& B) { return {A.Y * B.Z - A.Z * B.Y, A.Z * B.X - A.X * B.Z, A.X * B.Y - A.Y * B.X}; }
	inline float Long(const FPoint& A) { return std::sqrt(Dot(A, A)); }

	/** The skin, as posed: three corners a triangle; `Paint` is each triangle's material. */
	struct FSkin
	{
		std::vector<FPoint> Places;
		std::vector<FPoint> Normals;
		std::vector<std::array<float, 2>> Uv;
		std::vector<uint32_t> Corners;
		std::vector<int> Paint;
	};
	/** One solid piece. The corners from `Raw` on are its broken faces, flat, in the paint of the skin round them. */
	struct FLump
	{
		FSkin Skin;
		size_t Raw = 0;
		FPoint Middle;
	};

	/** Points that lie on each other are one, whatever their normals and pictures: a number for each. */
	inline std::vector<uint32_t> Weld(const std::vector<FPoint>& Places, float Near)
	{
		struct FHash
		{
			size_t operator()(const std::array<int64_t, 3>& K) const { return static_cast<size_t>(K[0] * 73856093 ^ K[1] * 19349663 ^ K[2] * 83492791); }
		};
		std::unordered_map<std::array<int64_t, 3>, uint32_t, FHash> Known;
		Known.reserve(Places.size());
		std::vector<uint32_t> Out(Places.size());
		for (size_t I = 0; I < Places.size(); ++I)
		{
			const FPoint& P = Places[I];
			const std::array<int64_t, 3> Key{std::llround(P.X / Near), std::llround(P.Y / Near), std::llround(P.Z / Near)};
			Out[I] = Known.emplace(Key, static_cast<uint32_t>(I)).first->second;
		}
		return Out;
	}

	/**
	 * Cuts a skin into at most `Most` lumps about `Wide` across. What is not joined (stones laid on each other, plates, staves) is never cut unless
	 * it is far wider than that, and what is much smaller stays on what it lies against. `Dice`: another number, other cracks.
	 */
	inline std::vector<FLump> Split(const FSkin& Skin, float Wide, int Most, uint32_t Dice)
	{
		std::vector<FLump> Out;
		const size_t Count = Skin.Corners.size() / 3;
		if (Count == 0 || Most < 1 || Wide <= 0.0f)
		{
			return Out;
		}
		const auto Next = [&Dice]() { Dice ^= Dice << 13; Dice ^= Dice >> 17; Dice ^= Dice << 5; return static_cast<float>(Dice & 0xffffu) / 65535.0f; };
		Dice = Dice * 2654435761u + 0x9e3779b9u;
		Dice = Dice == 0u ? 1u : Dice;
		const std::vector<uint32_t> Same = Weld(Skin.Places, Wide * 0.0005f);
		// Its separate pieces.
		std::vector<uint32_t> Root(Skin.Places.size());
		for (size_t I = 0; I < Root.size(); ++I)
		{
			Root[I] = static_cast<uint32_t>(I);
		}
		const auto Top = [&Root](uint32_t I) { while (Root[I] != I) { Root[I] = Root[Root[I]]; I = Root[I]; } return I; };
		std::vector<FPoint> Mid(Count);
		for (size_t T = 0; T < Count; ++T)
		{
			const uint32_t A = Top(Same[Skin.Corners[T * 3]]);
			for (size_t C = 0; C < 3; ++C)
			{
				Mid[T] = Mid[T] + Skin.Places[Skin.Corners[T * 3 + C]] * (1.0f / 3.0f);
				Root[Top(Same[Skin.Corners[T * 3 + C]])] = A;
			}
		}
		struct FPart
		{
			std::vector<size_t> Triangles;
			FPoint Low{1.0e9f, 1.0e9f, 1.0e9f}, High{-1.0e9f, -1.0e9f, -1.0e9f};
			float Wide = 0.0f;
			std::vector<FPoint> Seeds;
		};
		std::map<uint32_t, size_t> Which;
		std::vector<FPart> Parts;
		for (size_t T = 0; T < Count; ++T)
		{
			const auto [At, bNew] = Which.emplace(Top(Same[Skin.Corners[T * 3]]), Parts.size());
			if (bNew)
			{
				Parts.emplace_back();
			}
			FPart& Part = Parts[At->second];
			Part.Triangles.push_back(T);
			Part.Low = {std::min(Part.Low.X, Mid[T].X), std::min(Part.Low.Y, Mid[T].Y), std::min(Part.Low.Z, Mid[T].Z)};
			Part.High = {std::max(Part.High.X, Mid[T].X), std::max(Part.High.Y, Mid[T].Y), std::max(Part.High.Z, Mid[T].Z)};
		}
		for (FPart& Part : Parts)
		{
			Part.Wide = Long(Part.High - Part.Low);
		}
		std::stable_sort(Parts.begin(), Parts.end(), [](const FPart& A, const FPart& B) { return A.Wide > B.Wide; });
		// Where each lump grows from. A small thing has no seed and goes with its neighbour.
		int Left = Most;
		for (size_t I = 0; I < Parts.size() && Left > 0; ++I)
		{
			FPart& Part = Parts[I];
			if (I > 0 && Part.Wide < 0.45f * Wide)
			{
				break;
			}
			int Cells = 1;
			if (Part.Wide > 1.9f * Wide)
			{
				const FPoint Size = Part.High - Part.Low;
				const auto Along = [Wide](float Side) { return std::max(1.0f, Side / Wide); };
				Cells = std::clamp(static_cast<int>(std::lround(Along(Size.X) * Along(Size.Y) * Along(Size.Z) * 0.7f)), 2, Left);
			}
			// The farthest from all there are so far, among some picked by chance: even, but not a pattern.
			for (int S = 0; S < Cells; ++S)
			{
				FPoint Best = Mid[Part.Triangles[static_cast<size_t>(Next() * 0.9999f * static_cast<float>(Part.Triangles.size()))]];
				float Far = -1.0f;
				for (int Try = 0; Try < 10 && S > 0; ++Try)
				{
					const FPoint P = Mid[Part.Triangles[static_cast<size_t>(Next() * 0.9999f * static_cast<float>(Part.Triangles.size()))]];
					float Close = 1.0e9f;
					for (const FPoint& Had : Part.Seeds)
					{
						Close = std::min(Close, Long(P - Had));
					}
					if (Close > Far)
					{
						Far = Close;
						Best = P;
					}
				}
				Part.Seeds.push_back(Best);
			}
			Left -= Cells;
		}
		struct FCell
		{
			std::vector<size_t> Triangles;
		};
		std::vector<FCell> Cells;
		std::vector<std::pair<FPoint, size_t>> Hosts;
		std::vector<size_t> Loose;
		for (size_t I = 0; I < Parts.size(); ++I)
		{
			const FPart& Part = Parts[I];
			if (Part.Seeds.empty())
			{
				Loose.push_back(I);
				continue;
			}
			const size_t First = Cells.size();
			Cells.resize(First + Part.Seeds.size());
			for (const size_t T : Part.Triangles)
			{
				size_t Best = 0;
				float Close = 1.0e9f;
				for (size_t S = 0; S < Part.Seeds.size(); ++S)
				{
					const float D = Long(Mid[T] - Part.Seeds[S]);
					if (D < Close)
					{
						Close = D;
						Best = S;
					}
				}
				Cells[First + Best].Triangles.push_back(T);
			}
			for (size_t S = 0; S < Part.Seeds.size(); ++S)
			{
				// A few of its places, to find whose neighbour a small thing is.
				const std::vector<size_t>& Own = Cells[First + S].Triangles;
				const size_t Step = std::max<size_t>(1, Own.size() / 24);
				for (size_t T = 0; T < Own.size(); T += Step)
				{
					Hosts.emplace_back(Mid[Own[T]], First + S);
				}
			}
		}
		for (const size_t I : Loose)
		{
			const FPoint At = (Parts[I].Low + Parts[I].High) * 0.5f;
			size_t Best = 0;
			float Close = 1.0e9f;
			for (const auto& [Place, Cell] : Hosts)
			{
				const float D = Long(Place - At);
				if (D < Close)
				{
					Close = D;
					Best = Cell;
				}
			}
			if (Close > 1.2f * Wide && !Cells[Best].Triangles.empty())
			{
				continue;  // it hung in the air by itself (a cinder that went round a fire): nothing of it is left to fall with
			}
			Cells[Best].Triangles.insert(Cells[Best].Triangles.end(), Parts[I].Triangles.begin(), Parts[I].Triangles.end());
		}
		for (const FCell& Cell : Cells)
		{
			if (Cell.Triangles.empty())
			{
				continue;
			}
			FLump& Lump = Out.emplace_back();
			std::map<uint32_t, uint32_t> Moved;
			// The edges gone over once, of each piece that was one before: their two corners and their paint.
			std::map<uint32_t, std::map<std::array<uint32_t, 2>, std::array<uint32_t, 3>>> Holes;
			for (const size_t T : Cell.Triangles)
			{
				auto& Open = Holes[Top(Same[Skin.Corners[T * 3]])];
				for (size_t C = 0; C < 3; ++C)
				{
					const uint32_t V = Skin.Corners[T * 3 + C];
					const auto [At, bNew] = Moved.emplace(V, static_cast<uint32_t>(Lump.Skin.Places.size()));
					if (bNew)
					{
						Lump.Skin.Places.push_back(Skin.Places[V]);
						Lump.Skin.Normals.push_back(Skin.Normals[V]);
						Lump.Skin.Uv.push_back(Skin.Uv[V]);
					}
					Lump.Skin.Corners.push_back(At->second);
					const uint32_t W = Skin.Corners[T * 3 + (C + 1) % 3];
					if (Same[V] == Same[W])
					{
						continue;
					}
					const std::array<uint32_t, 2> Key{std::min(Same[V], Same[W]), std::max(Same[V], Same[W])};
					if (const auto Met = Open.find(Key); Met != Open.end())
					{
						Open.erase(Met);
					}
					else
					{
						Open.emplace(Key, std::array<uint32_t, 3>{V, W, static_cast<uint32_t>(Skin.Paint[T])});
					}
				}
				Lump.Skin.Paint.push_back(Skin.Paint[T]);
			}
			FPoint Low = Lump.Skin.Places.front();
			FPoint High = Low;
			for (const FPoint& P : Lump.Skin.Places)
			{
				Low = {std::min(Low.X, P.X), std::min(Low.Y, P.Y), std::min(Low.Z, P.Z)};
				High = {std::max(High.X, P.X), std::max(High.Y, P.Y), std::max(High.Z, P.Z)};
			}
			Lump.Raw = Lump.Skin.Corners.size();
			for (const auto& [Piece, Open] : Holes)
			{
				if (Open.empty())
				{
					continue;
				}
				// Closed: from every open edge inward over a craggy ring to a heart, so a break is rough and never a plate.
				FPoint Heart;
				FPoint Lowest = Skin.Places[Open.begin()->second[0]];
				FPoint Highest = Lowest;
				for (const auto& [Key, Edge] : Open)
				{
					const FPoint& P = Skin.Places[Edge[0]];
					Heart = Heart + (P + Skin.Places[Edge[1]]) * (0.5f / static_cast<float>(Open.size()));
					Lowest = {std::min(Lowest.X, P.X), std::min(Lowest.Y, P.Y), std::min(Lowest.Z, P.Z)};
					Highest = {std::max(Highest.X, P.X), std::max(Highest.Y, P.Y), std::max(Highest.Z, P.Z)};
				}
				const float Size = std::max(Long(Highest - Lowest), 1.0e-4f);
				// A flat flake of a big body gets a thickness: the heart goes in under its skin.
				FPoint Facing;
				float Area = 0.0f;
				for (const size_t T : Cell.Triangles)
				{
					if (Top(Same[Skin.Corners[T * 3]]) == Piece)
					{
						const FPoint& P = Skin.Places[Skin.Corners[T * 3]];
						const FPoint N = Cross(Skin.Places[Skin.Corners[T * 3 + 1]] - P, Skin.Places[Skin.Corners[T * 3 + 2]] - P);
						Facing = Facing + N;
						Area += Long(N);
					}
				}
				Facing = Facing * (1.0f / std::max(Area, 1.0e-9f));
				Heart = Heart - Facing * (0.24f * Size);
				std::map<uint32_t, FPoint> Ring;
				const auto Inner = [&](uint32_t V)
				{
					const auto [At, bNew] = Ring.emplace(Same[V], FPoint{});
					if (bNew)
					{
						const FPoint& P = Skin.Places[V];
						const float In = 0.30f + 0.35f * Next();
						At->second = P + (Heart - P) * In - Facing * (0.10f * Size * Next()) + FPoint{Next() - 0.5f, Next() - 0.5f, Next() - 0.5f} * (0.09f * Size);
					}
					return At->second;
				};
				const auto Close3 = [&Lump](const std::array<FPoint, 3>& P, const std::array<std::array<float, 2>, 3>& U, int Paint)
				{
					const FPoint N = Cross(P[1] - P[0], P[2] - P[0]);
					const float L = std::max(Long(N), 1.0e-12f);
					for (size_t C = 0; C < 3; ++C)
					{
						Lump.Skin.Corners.push_back(static_cast<uint32_t>(Lump.Skin.Places.size()));
						Lump.Skin.Places.push_back(P[C]);
						Lump.Skin.Normals.push_back(N * (1.0f / L));
						Lump.Skin.Uv.push_back(U[C]);
					}
					Lump.Skin.Paint.push_back(Paint);
				};
				for (const auto& [Key, Edge] : Open)
				{
					const FPoint A = Skin.Places[Edge[1]];
					const FPoint B = Skin.Places[Edge[0]];
					const FPoint Ia = Inner(Edge[1]);
					const FPoint Ib = Inner(Edge[0]);
					// The picture goes on inward at about the size it has outside.
					const std::array<float, 2> Ua = Skin.Uv[Edge[1]];
					const std::array<float, 2> Ub = Skin.Uv[Edge[0]];
					const float Grain = std::hypot(Ub[0] - Ua[0], Ub[1] - Ua[1]) / std::max(Long(B - A), 1.0e-4f);
					const auto In = [Grain](const std::array<float, 2>& U, float Deep)
					{
						const float Step = std::min(Grain * Deep, 0.04f);
						return std::array<float, 2>{U[0] + 0.6f * Step, U[1] + 0.8f * Step};
					};
					const std::array<float, 2> Va = In(Ua, Long(Ia - A));
					const std::array<float, 2> Vb = In(Ub, Long(Ib - B));
					const int Paint = static_cast<int>(Edge[2]);
					Close3({A, B, Ib}, {Ua, Ub, Vb}, Paint);
					Close3({A, Ib, Ia}, {Ua, Vb, Va}, Paint);
					Close3({Ia, Ib, Heart}, {Va, Vb, In(Va, Long(Heart - Ia))}, Paint);
				}
			}
			Lump.Middle = (Low + High) * 0.5f;
		}
		return Out;
	}

	/** How it is thrown: outward from the body's middle (and a little by chance), cm a second. `Chance`: three numbers from -1 to 1. */
	inline FPoint Thrown(const FFall& Fall, const FPoint& Lump, const FPoint& Body, const FPoint& Chance)
	{
		FPoint Out = Lump - Body;
		const float L = Long(Out);
		Out = L > 1.0e-4f ? Out * (1.0f / L) : FPoint{0.0f, 0.0f, 1.0f};
		const float Speed = Fall.Slow + (Fall.Fast - Fall.Slow) * 0.5f * (Chance.X + 1.0f);
		return Out * Speed + Chance * (0.25f * Fall.Fast) + FPoint{0.0f, 0.0f, Fall.Up * 0.5f * (Chance.Z + 1.0f)};
	}
}
