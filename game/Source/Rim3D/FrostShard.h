#pragma once

// The splinter of a frostbolt (docs/design/abilities.md "Frostbolt"): one long crystal and a few that grew aslant out of its foot, each with
// flat faces of uneven width, points along +X. Plain C++, so that the cloud's previews show the same ice. Half its length is 1.

#include <cmath>
#include <vector>

namespace frostshard
{
	struct FPoint
	{
		float X = 0.0f, Y = 0.0f, Z = 0.0f;
	};

	/** Three corners each, not shared: the faces are flat. */
	struct FShard
	{
		std::vector<FPoint> Places;
		std::vector<FPoint> Normals;
		std::vector<float> White;
		std::vector<float> Deep;  // share of its half length of ice behind it
	};

	inline FPoint Off(const FPoint& A, const FPoint& B) { return {A.X - B.X, A.Y - B.Y, A.Z - B.Z}; }

	/** A corner order whose front looks away from Heart. */
	inline void Face(FShard& Out, const FPoint& A, FPoint B, FPoint C, const FPoint& Heart, float White, float Deep)
	{
		FPoint U = Off(B, A);
		FPoint V = Off(C, A);
		FPoint N{U.Y * V.Z - U.Z * V.Y, U.Z * V.X - U.X * V.Z, U.X * V.Y - U.Y * V.X};
		const FPoint Away = Off(A, Heart);
		if (N.X * Away.X + N.Y * Away.Y + N.Z * Away.Z < 0.0f)
		{
			const FPoint Kept = B;
			B = C;
			C = Kept;
			N = {-N.X, -N.Y, -N.Z};
		}
		const float L = std::sqrt(N.X * N.X + N.Y * N.Y + N.Z * N.Z);
		if (L < 1.0e-8f)
		{
			return;
		}
		N = {N.X / L, N.Y / L, N.Z / L};
		for (const FPoint& P : {A, B, C})
		{
			Out.Places.push_back(P);
			Out.Normals.push_back(N);
			Out.White.push_back(White);
			Out.Deep.push_back(Deep);
		}
	}

	/** One crystal from Foot along Way (one long): `Long` from end to end, `Fat` half as thick at its thickest. */
	inline void Crystal(FShard& Out, const FPoint& Foot, const FPoint& Way, float Long, float Fat, unsigned& Dice)
	{
		const auto Next = [&Dice]() { Dice ^= Dice << 13; Dice ^= Dice >> 17; Dice ^= Dice << 5; return static_cast<float>(Dice & 0xffffu) / 65535.0f; };
		const FPoint Side = std::fabs(Way.Z) < 0.9f ? FPoint{Way.Y, -Way.X, 0.0f} : FPoint{0.0f, Way.Z, -Way.Y};
		const float S = 1.0f / std::sqrt(Side.X * Side.X + Side.Y * Side.Y + Side.Z * Side.Z);
		const FPoint A{Side.X * S, Side.Y * S, Side.Z * S};
		const FPoint B{Way.Y * A.Z - Way.Z * A.Y, Way.Z * A.X - Way.X * A.Z, Way.X * A.Y - Way.Y * A.X};
		constexpr int Sides = 6;
		float Turn[Sides], Wide[Sides], Lean[Sides];
		for (int I = 0; I < Sides; ++I)
		{
			Turn[I] = 6.2832f * (static_cast<float>(I) + 0.55f * (Next() - 0.5f)) / static_cast<float>(Sides);
			Wide[I] = Fat * (0.72f + 0.5f * Next());
			Lean[I] = Next();
		}
		const auto At = [&](float Along, float Out1, int I) {
			const float X = Out1 * std::cos(Turn[I]);
			const float Y = Out1 * std::sin(Turn[I]);
			return FPoint{Foot.X + Way.X * Along + A.X * X + B.X * Y, Foot.Y + Way.Y * Along + A.Y * X + B.Y * Y, Foot.Z + Way.Z * Along + A.Z * X + B.Z * Y};
		};
		const FPoint Heart{Foot.X + Way.X * Long * 0.4f, Foot.Y + Way.Y * Long * 0.4f, Foot.Z + Way.Z * Long * 0.4f};
		const FPoint Tip{Foot.X + Way.X * Long + A.X * Fat * 0.12f, Foot.Y + Way.Y * Long + A.Y * Fat * 0.12f, Foot.Z + Way.Z * Long + A.Z * Fat * 0.12f};
		for (int I = 0; I < Sides; ++I)
		{
			const int J = (I + 1) % Sides;
			// A blunt foot, its thickest a quarter up, long flat faces that thin a little, and a point cut aslant.
			const FPoint F0 = At(Long * 0.02f, Wide[I] * 0.42f, I), F1 = At(Long * 0.02f, Wide[J] * 0.42f, J);
			const FPoint M0 = At(Long * (0.20f + 0.10f * Lean[I]), Wide[I], I), M1 = At(Long * (0.20f + 0.10f * Lean[J]), Wide[J], J);
			const FPoint U0 = At(Long * (0.60f + 0.20f * Lean[I]), Wide[I] * 0.74f, I), U1 = At(Long * (0.60f + 0.20f * Lean[J]), Wide[J] * 0.74f, J);
			Face(Out, Foot, F0, F1, Heart, 0.95f, Fat);
			Face(Out, F0, M0, M1, Heart, 0.80f, Fat * 1.5f);
			Face(Out, F0, M1, F1, Heart, 0.80f, Fat * 1.5f);
			Face(Out, M0, U0, U1, Heart, 0.34f, Fat * 1.6f);
			Face(Out, M0, U1, M1, Heart, 0.34f, Fat * 1.6f);
			Face(Out, U0, Tip, U1, Heart, 0.12f, Fat * 0.8f);
		}
	}

	inline FShard Make(unsigned Seed)
	{
		FShard Out;
		unsigned Dice = Seed * 2654435761u + 977u;
		Crystal(Out, {-0.82f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, 1.82f, 0.205f, Dice);
		for (int I = 0; I < 7; ++I)
		{
			Dice ^= Dice << 13;
			Dice ^= Dice >> 17;
			Dice ^= Dice << 5;
			const float R = static_cast<float>(Dice & 0xffffu) / 65535.0f;
			const float Turn = 6.2832f * (static_cast<float>(I) + 0.6f * R) / 7.0f;
			// Swept: the wind of its flight laid them back from the point.
			const float Slant = 0.30f + 0.35f * R;
			const FPoint Way{std::cos(Slant), std::sin(Slant) * std::cos(Turn), std::sin(Slant) * std::sin(Turn)};
			Crystal(Out, {-0.86f + 0.12f * R, 0.05f * std::cos(Turn), 0.05f * std::sin(Turn)}, Way, 0.55f + 0.55f * R, 0.055f + 0.045f * R, Dice);
		}
		return Out;
	}
}
