// The ground marker's pictures (docs/design/ground-markers.md): a World of Warcraft style target circle drawn from
// shapes, fine lines with a soft glow. Plain C++ (no Unreal), so tools can draw it for a look without the editor.
// Two layers, both grey masks (0 nothing, 255 full line) the decal tints:
// - the rim, which stands still: a bright double ring with a glow, fine tick marks, four chevrons pointing in, a faint
//   fill that brightens towards the edge;
// - the runes, which turn slowly: a band of rune glyphs between two thin rings, an eight-pointed figure, a dashed inner ring
//   and a small ring in the middle.
// The FightMaterials commandlet makes T_GroundMarkerRim / T_GroundMarkerRunes from these. Change a picture: bump
// GroundMarkerArtVersion so the art step makes new ones.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace GroundMarkerPattern
{
	inline constexpr int kVersion = 1;
	inline constexpr double kPi = 3.14159265358979323846;

	struct FV2
	{
		double X = 0.0;
		double Y = 0.0;
	};

	/** Distance from P to the segment A-B. */
	inline double SegmentDistance(FV2 P, FV2 A, FV2 B)
	{
		const double Dx = B.X - A.X;
		const double Dy = B.Y - A.Y;
		const double Len2 = Dx * Dx + Dy * Dy;
		const double T = Len2 > 0.0 ? std::clamp(((P.X - A.X) * Dx + (P.Y - A.Y) * Dy) / Len2, 0.0, 1.0) : 0.0;
		const double Ex = P.X - (A.X + Dx * T);
		const double Ey = P.Y - (A.Y + Dy * T);
		return std::sqrt(Ex * Ex + Ey * Ey);
	}

	/** Coverage of a line `Width` wide at distance D from its middle, smoothed over one pixel `Px`. */
	inline double Line(double D, double Width, double Px)
	{
		return std::clamp((Width * 0.5 - std::abs(D)) / Px + 0.5, 0.0, 1.0);
	}

	inline double Glow(double D, double Spread)
	{
		const double K = D / Spread;
		return std::exp(-K * K);
	}

	/** The smallest angle between two angles (radians). */
	inline double AngleGap(double A, double B)
	{
		double D = std::fmod(std::abs(A - B), 2.0 * kPi);
		return D > kPi ? 2.0 * kPi - D : D;
	}

	inline uint32_t Hash(uint32_t X)
	{
		X ^= X >> 16;
		X *= 0x7feb352dU;
		X ^= X >> 15;
		X *= 0x846ca68bU;
		X ^= X >> 16;
		return X;
	}

	/** The still rim at P (in -1..1, the circle's edge at radius 1). */
	inline double Rim(FV2 P, double Px)
	{
		const double R = std::sqrt(P.X * P.X + P.Y * P.Y);
		if (R > 1.0)
		{
			return 0.0;
		}
		const double Angle = std::atan2(P.Y, P.X);
		double V = 0.0;
		// A faint fill, brighter towards the edge (the circle reads as an area, not only a line).
		V = std::max(V, R < 0.955 ? 0.07 + 0.16 * std::pow(std::clamp((R - 0.25) / 0.7, 0.0, 1.0), 2.0) : 0.0);
		// The main ring and its glow, a thin ring either side.
		V = std::max(V, Line(R - 0.955, 0.020, Px));
		V = std::max(V, 0.55 * Glow(R - 0.955, 0.035));
		V = std::max(V, 0.85 * Line(R - 0.985, 0.0045, Px));
		V = std::max(V, 0.95 * Line(R - 0.915, 0.0055, Px));
		V = std::max(V, 0.75 * Line(R - 0.862, 0.0040, Px));
		// Tick marks between the inner rings: 96, every 8th longer and bolder.
		const int Ticks = 96;
		const double Step = 2.0 * kPi / Ticks;
		const int Tick = static_cast<int>(std::lround(Angle / Step));
		const double Across = R * AngleGap(Angle, Tick * Step);
		const bool bMajor = ((Tick % 8) + 8) % 8 == 0;
		const double Inner = bMajor ? 0.835 : 0.872;
		if (R > Inner && R < 0.912)
		{
			V = std::max(V, (bMajor ? 1.0 : 0.7) * Line(Across, bMajor ? 0.0075 : 0.0035, Px));
		}
		// Four chevrons pointing in (at the diagonals), each with a smaller echo inside it.
		for (int K = 0; K < 4; ++K)
		{
			const double A = kPi * 0.25 + K * kPi * 0.5;
			const double C = std::cos(A);
			const double S = std::sin(A);
			const FV2 L{P.X * C + P.Y * S, -P.X * S + P.Y * C};  // x out from the middle, y along the rim
			const double Big = std::min(SegmentDistance(L, FV2{0.715, 0.075}, FV2{0.645, 0.0}), SegmentDistance(L, FV2{0.715, -0.075}, FV2{0.645, 0.0}));
			const double Small = std::min(SegmentDistance(L, FV2{0.655, 0.045}, FV2{0.615, 0.0}), SegmentDistance(L, FV2{0.655, -0.045}, FV2{0.615, 0.0}));
			V = std::max(V, Line(Big, 0.010, Px));
			V = std::max(V, 0.35 * Glow(Big, 0.018));
			V = std::max(V, 0.65 * Line(Small, 0.006, Px));
		}
		// The very edge fades out so the glow never ends in a hard line.
		return std::clamp(V, 0.0, 1.0) * std::clamp((1.0 - R) / 0.008, 0.0, 1.0);
	}

	/** One rune glyph: strokes picked by Seed in a box `W` wide and `H` high around (0, 0), x along the band. */
	inline double Glyph(FV2 L, uint32_t Seed, double W, double H, double Px)
	{
		const double Hw = W * 0.5;
		const double Hh = H * 0.5;
		const double Stroke = 0.0048;
		double D = 1.0e9;
		const auto Add = [&](FV2 A, FV2 B) { D = std::min(D, SegmentDistance(L, A, B)); };
		uint32_t Bits = Hash(Seed * 2654435761U + 0x9e37U);
		if ((Bits & 0x3FU) == 0U)
		{
			Bits |= 0x5U;
		}
		if (Bits & 0x1U) Add(FV2{0.0, -Hh}, FV2{0.0, Hh});                // the stem
		if (Bits & 0x2U) Add(FV2{-Hw, Hh}, FV2{Hw, Hh});                  // a top bar
		if (Bits & 0x4U) Add(FV2{-Hw, -Hh}, FV2{Hw, Hh});                 // a slash
		if (Bits & 0x8U) Add(FV2{-Hw, -Hh}, FV2{Hw, -Hh});                // a foot
		if (Bits & 0x10U) Add(FV2{-Hw, Hh}, FV2{0.0, 0.0});               // a half slash down to the middle
		if (Bits & 0x20U) Add(FV2{Hw, Hh * 0.2}, FV2{Hw, -Hh});           // a side post
		if (Bits & 0x40U) Add(FV2{-Hw, 0.0}, FV2{0.0, -Hh});              // a hook
		if (Bits & 0x80U)
		{
			const double Ring = std::sqrt(L.X * L.X + (L.Y - Hh * 0.35) * (L.Y - Hh * 0.35));
			D = std::min(D, std::abs(Ring - W * 0.18));                    // a small ring
		}
		return Line(D, Stroke, Px);
	}

	/** The turning runes at P. */
	inline double Runes(FV2 P, double Px)
	{
		const double R = std::sqrt(P.X * P.X + P.Y * P.Y);
		if (R > 0.9)
		{
			return 0.0;
		}
		const double Angle = std::atan2(P.Y, P.X);
		double V = 0.0;
		// The rune band: two thin rings and glyphs between them.
		const double BandIn = 0.765;
		const double BandOut = 0.840;
		V = std::max(V, 0.8 * Line(R - BandOut, 0.0035, Px));
		V = std::max(V, 0.8 * Line(R - BandIn, 0.0035, Px));
		const int Cells = 40;
		const double Step = 2.0 * kPi / Cells;
		const int Cell = static_cast<int>(std::floor((Angle + kPi) / Step));
		const double Centre = -kPi + (Cell + 0.5) * Step;
		const double Mid = (BandIn + BandOut) * 0.5;
		const FV2 Local{(Angle - Centre) * Mid, R - Mid};
		if (R > BandIn && R < BandOut)
		{
			if (Cell % 10 == 0)
			{
				// A diamond between groups of glyphs.
				const double Dm = std::abs(Local.X) + std::abs(Local.Y);
				V = std::max(V, Line(Dm - 0.022, 0.0045, Px));
				V = std::max(V, 0.9 * Line(Dm, 0.012, Px));
			}
			else
			{
				V = std::max(V, 0.95 * Glyph(Local, static_cast<uint32_t>(Cell), Mid * Step * 0.55, (BandOut - BandIn) * 0.6, Px));
			}
		}
		// Two squares turned 45 degrees from each other (an eight-pointed figure) in a thin ring.
		const double StarR = 0.56;
		V = std::max(V, 0.7 * Line(R - StarR, 0.0040, Px));
		double Star = 1.0e9;
		for (int K = 0; K < 8; ++K)
		{
			const double A0 = K * kPi * 0.25;
			const double A1 = A0 + kPi * 0.5;
			Star = std::min(Star, SegmentDistance(P, FV2{StarR * std::cos(A0), StarR * std::sin(A0)}, FV2{StarR * std::cos(A1), StarR * std::sin(A1)}));
		}
		V = std::max(V, 0.62 * Line(Star, 0.0042, Px));
		V = std::max(V, 0.18 * Glow(Star, 0.012));
		// A dashed ring inside the star, and a small ring with a soft dot in the middle.
		const double Dash = std::fmod((Angle + kPi) / (2.0 * kPi) * 48.0, 1.0);
		if (Dash < 0.55)
		{
			V = std::max(V, 0.6 * Line(R - 0.26, 0.0045, Px));
		}
		V = std::max(V, 0.9 * Line(R - 0.075, 0.0070, Px));
		V = std::max(V, 0.5 * Glow(R, 0.035));
		return std::clamp(V, 0.0, 1.0);
	}

	/** A layer as Size x Size grey bytes, 2 x 2 samples a pixel. bRunes: the turning layer, else the rim. */
	inline std::vector<uint8_t> Draw(int Size, bool bRunes)
	{
		std::vector<uint8_t> Out(static_cast<size_t>(Size) * static_cast<size_t>(Size));
		const double Px = 2.0 / Size;
		for (int Y = 0; Y < Size; ++Y)
		{
			for (int X = 0; X < Size; ++X)
			{
				double Sum = 0.0;
				for (int S = 0; S < 4; ++S)
				{
					const FV2 P{((X + 0.25 + 0.5 * (S & 1)) / Size) * 2.0 - 1.0, ((Y + 0.25 + 0.5 * (S >> 1)) / Size) * 2.0 - 1.0};
					Sum += bRunes ? Runes(P, Px) : Rim(P, Px);
				}
				Out[static_cast<size_t>(Y) * Size + X] = static_cast<uint8_t>(std::lround(std::clamp(Sum * 0.25, 0.0, 1.0) * 255.0));
			}
		}
		return Out;
	}
}
