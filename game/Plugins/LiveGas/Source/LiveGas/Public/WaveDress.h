#pragma once

// What the eye needs of a crushing wave beyond its water (docs/design/abilities.md "Crushing wave"): the sim's square of water made ready for the
// two small pictures the shader reads (WaveLook.ush), and the drops torn off the crest and thrown up where it strikes something. Plain C++:
// UWaveSubsystem and the films (tools/wave) both use it. Metres and seconds; places are metres from the square's corner, z above the sea.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace WaveDress
{
	// The square of ColonySim/WaveWater.h, by pointer so that this file needs nothing of the sim's.
	struct FWater
	{
		const float* H = nullptr;
		const float* MX = nullptr;
		const float* MY = nullptr;
		const float* Bed = nullptr;
		const float* Foam = nullptr;
		const uint8_t* Ground = nullptr;  // 1: a wall
		int Side = 72;
		float Cell = 0.5f;
	};

	struct FTexel
	{
		float X = 0.0f, Y = 0.0f, Z = 0.0f, W = 0.0f;
	};

	// Water: depth, speed x, speed y, foam. Air: the ground's height, spray, how near something that stops it, how fast it was at most.
	struct FPictures
	{
		int Side = 0;
		std::vector<FTexel> Water, Air;
	};

	inline float Ease(float A, float B, float V)
	{
		const float T = std::clamp((V - A) / (B - A), 0.0f, 1.0f);
		return T * T * (3.0f - 2.0f * T);
	}

	// Walls take the water of the cells before them, so that its surface runs up to them instead of bending down. Before: the step before this
	// one; a wall that broke is let go of over half a second, or the whole crest would leap out through the gap at once.
	inline void Paint(const FWater& W, FPictures& Out, const FPictures* Before = nullptr)
	{
		const int N = W.Side;
		std::vector<float> Stood;
		if (Before != nullptr && Before->Air.size() == static_cast<size_t>(N) * static_cast<size_t>(N))
		{
			Stood.reserve(Before->Air.size());
			for (const FTexel& T : Before->Air)
			{
				Stood.push_back(T.Z - 0.06f);
			}
		}
		Out.Side = N;
		Out.Water.assign(static_cast<size_t>(N) * static_cast<size_t>(N), FTexel());
		Out.Air.assign(Out.Water.size(), FTexel());
		const auto At = [N](int X, int Y) { return static_cast<size_t>(Y) * static_cast<size_t>(N) + static_cast<size_t>(X); };
		const auto In = [N](int X, int Y) { return X >= 0 && Y >= 0 && X < N && Y < N; };
		// A wall, or the dry top of something the water could go over.
		const auto Raised = [&](int X, int Y, size_t I) {
			for (int K = 0; K < 4; ++K)
			{
				const int JX = X + (K == 0 ? 1 : K == 1 ? -1 : 0), JY = Y + (K == 2 ? 1 : K == 3 ? -1 : 0);
				for (int Far = 1; Far < 3; ++Far)
				{
					const int FX = X + (JX - X) * Far, FY = Y + (JY - Y) * Far;
					if (In(FX, FY) && W.Bed[I] - W.Bed[At(FX, FY)] > 0.5f) return true;
				}
			}
			return false;
		};
		std::vector<uint8_t> Stands(Out.Water.size(), 0);
		for (int Y = 0; Y < N; ++Y)
		{
			for (int X = 0; X < N; ++X)
			{
				const size_t I = At(X, Y);
				Stands[I] = W.Ground[I] == 1 || (W.H[I] < 0.05f && Raised(X, Y, I)) ? 1 : 0;
			}
		}
		for (int Y = 0; Y < N; ++Y)
		{
			for (int X = 0; X < N; ++X)
			{
				const size_t I = At(X, Y);
				if (Stands[I] == 1)
				{
					continue;
				}
				FTexel& T = Out.Water[I];
				T.X = W.H[I];
				T.Y = W.H[I] > 0.004f ? W.MX[I] / W.H[I] : 0.0f;
				T.Z = W.H[I] > 0.004f ? W.MY[I] / W.H[I] : 0.0f;
				T.W = W.Foam[I];
				Out.Air[I].X = W.Bed[I];
			}
		}
		for (int Y = 0; Y < N; ++Y)
		{
			for (int X = 0; X < N; ++X)
			{
				const size_t I = At(X, Y);
				if (Stands[I] != 1)
				{
					continue;
				}
				Out.Air[I].Z = 1.0f;
				FTexel T;
				float Bed = 0.0f, Many = 0.0f;
				for (int K = 0; K < 8; ++K)
				{
					const int JX = X + (K < 3 ? 1 : K < 5 ? 0 : -1), JY = Y + (K < 3 ? K - 1 : K < 5 ? 2 * (K - 3) - 1 : K - 6);
					if (In(JX, JY) && Stands[At(JX, JY)] != 1)
					{
						const FTexel& S = Out.Water[At(JX, JY)];
						T.X += S.X;
						T.W += S.W;
						Bed += W.Bed[At(JX, JY)];
						Many += 1.0f;
					}
				}
				Out.Air[I].X = Many > 0.0f ? Bed / Many : W.Bed[I];
				if (Many > 0.0f)
				{
					T.X /= Many;
					T.W /= Many;
				}
				Out.Water[I] = T;
			}
		}
		// Spray: where fast water stands steep before thin air or piles up against something.
		std::vector<float> Raw(Out.Water.size(), 0.0f);
		for (int Y = 1; Y < N - 1; ++Y)
		{
			for (int X = 1; X < N - 1; ++X)
			{
				const size_t I = At(X, Y);
				const FTexel& T = Out.Water[I];
				if (Stands[I] == 1 || T.X < 0.12f)
				{
					continue;
				}
				const float V = std::sqrt(T.Y * T.Y + T.Z * T.Z);
				const float SX = Out.Water[At(X + 1, Y)].X - Out.Water[At(X - 1, Y)].X, SY = Out.Water[At(X, Y + 1)].X - Out.Water[At(X, Y - 1)].X;
				const float Falls = V > 0.5f ? -(SX * T.Y + SY * T.Z) / V / (2.0f * W.Cell) : 0.0f;
				float Stops = 0.0f, Near = 0.0f;
				for (int K = 0; K < 4; ++K)
				{
					const int OX = K == 0 ? 1 : K == 1 ? -1 : 0, OY = K == 2 ? 1 : K == 3 ? -1 : 0;
					const int JX = X - OX, JY = Y - OY;
					if (Stands[At(X + OX, Y + OY)] == 1)
					{
						const FTexel& S = Out.Water[At(JX, JY)];
						Stops = std::max(Stops, S.Y * static_cast<float>(OX) + S.Z * static_cast<float>(OY));
						Near = 1.0f;
					}
					else if (std::fabs(W.Bed[At(X + OX, Y + OY)] - W.Bed[I]) > 0.5f)
					{
						Near = 1.0f;
					}
				}
				Out.Air[I].Z = Near;
				Raw[I] = std::min(1.0f, 0.55f * std::max(0.0f, Falls - 0.25f) * Ease(3.0f, 9.0f, V) + 0.16f * std::max(0.0f, Stops - 2.0f)) * Ease(0.12f, 0.8f, T.X);
				Out.Air[I].W = V;
			}
		}
		for (int Y = 1; Y < N - 1; ++Y)
		{
			for (int X = 1; X < N - 1; ++X)
			{
				float Sum = 0.0f;
				for (int K = 0; K < 9; ++K)
				{
					Sum += Raw[At(X + K % 3 - 1, Y + K / 3 - 1)] * (K == 4 ? 0.28f : 0.09f);
				}
				Out.Air[At(X, Y)].Y = Sum;
			}
		}
		for (size_t I = 0; I < Stood.size(); ++I)
		{
			Out.Air[I].Z = std::max(Out.Air[I].Z, Stood[I]);
		}
	}

	struct FDrop
	{
		float X = 0.0f, Y = 0.0f, Z = 0.0f;
		float VX = 0.0f, VY = 0.0f, VZ = 0.0f;
		float Size = 0.0f;  // metres across
		float Age = 0.0f, Life = 1.0f;
	};

	// Drops in the air. They only fall and are slowed by it, the small ones most; what comes down is gone.
	class FDrops
	{
	public:
		explicit FDrops(int InMost = 4200) : Most(static_cast<size_t>(InMost)) {}
		const std::vector<FDrop>& All() const { return Drops; }
		void Clear() { Drops.clear(); }

		void Step(const FPictures& P, float Cell, float High, float Dt)
		{
			for (size_t I = 0; I < Drops.size();)
			{
				FDrop& D = Drops[I];
				D.Age += Dt;
				const float Slow = 1.0f / (1.0f + Dt * 0.010f / std::max(0.004f, D.Size) * 1.6f);
				D.VX *= Slow;
				D.VY *= Slow;
				D.VZ = (D.VZ - 9.81f * Dt) * Slow;
				D.X += D.VX * Dt;
				D.Y += D.VY * Dt;
				D.Z += D.VZ * Dt;
				float Surface = -1.0e9f;
				const int X = static_cast<int>(D.X / Cell), Y = static_cast<int>(D.Y / Cell);
				const bool In = D.X >= 0.0f && D.Y >= 0.0f && X < P.Side && Y < P.Side;
				if (In)
				{
					const size_t J = static_cast<size_t>(Y) * static_cast<size_t>(P.Side) + static_cast<size_t>(X);
					Surface = P.Air[J].X + P.Water[J].X;
				}
				if (!In || D.Age > D.Life || (D.VZ < 0.0f && D.Z < Surface))
				{
					D = Drops.back();
					Drops.pop_back();
					continue;
				}
				++I;
			}
			const int N = P.Side;
			for (int Y = 1; Y < N - 1 && !P.Water.empty(); ++Y)
			{
				for (int X = 1; X < N - 1; ++X)
				{
					const size_t I = static_cast<size_t>(Y) * static_cast<size_t>(N) + static_cast<size_t>(X);
					const FTexel& W = P.Water[I];
					const FTexel& A = P.Air[I];
					float Due = A.Y * Dt * 330.0f;
					while (Due > 0.0f && Drops.size() < Most && Unit() < Due)
					{
						Due -= 1.0f;
						FDrop D;
						D.X = (static_cast<float>(X) + Unit()) * Cell;
						D.Y = (static_cast<float>(Y) + Unit()) * Cell;
						D.Z = A.X + W.X * (0.86f + 0.2f * Unit());
						const float Up = A.Z > 0.5f ? 2.5f + 5.5f * Unit() * Unit() : 0.4f + 2.6f * Unit() * Unit();
						const float Goes = A.Z > 0.5f ? -0.25f : 0.80f + 0.42f * Unit();
						// The lip leans out over the front: they start from there.
						const float R = std::min(1.2f, W.X / std::max(0.5f, High));
						D.X += W.Y * 0.09f * R * R;
						D.Y += W.Z * 0.09f * R * R;
						D.VX = W.Y * Goes + 2.2f * (Unit() - 0.5f);
						D.VY = W.Z * Goes + 2.2f * (Unit() - 0.5f);
						D.VZ = Up;
						const float S = Unit();
						// Mostly fine rain, some drops, now and then a torn rag of water that breaks up into drops of its own.
						D.Size = 0.005f + 0.026f * S * S * S * S;
						D.Life = 0.5f + 1.6f * Unit();
						if (Unit() < 0.05f)
						{
							D.Size = 0.035f + 0.075f * Unit() * Unit();
							D.Life = 0.35f + 0.45f * Unit();
							for (int K = 0; K < 5 && Drops.size() + 1 < Most; ++K)
							{
								FDrop E = D;
								E.X += 0.35f * (Unit() - 0.5f);
								E.Y += 0.35f * (Unit() - 0.5f);
								E.Z += 0.30f * (Unit() - 0.5f);
								E.VX += 0.9f * (Unit() - 0.5f);
								E.VY += 0.9f * (Unit() - 0.5f);
								E.VZ += 0.9f * (Unit() - 0.5f);
								E.Size = D.Size * (0.12f + 0.35f * Unit());
								E.Life = D.Life + 0.9f * Unit();
								Drops.push_back(E);
							}
						}
						Drops.push_back(D);
					}
				}
			}
		}

	private:
		float Unit()
		{
			Seed = Seed * 1664525u + 1013904223u;
			return static_cast<float>(Seed >> 8) / 16777216.0f;
		}
		size_t Most;
		uint32_t Seed = 77u;
		std::vector<FDrop> Drops;
	};
}
