#pragma once

// A real fire simulation for the flame and fireball flipbooks (sneed 2026-12-03: "the fire animation is awful. wheres the
// realistic liquid fire?"; docs/design/blast-draw.md "Simulated fire"). Plain C++ so the cloud can run and look at it
// (tools/fire_sim_preview.cpp) without Unreal; BlastArtCommandlet turns the result into T_BlastFlame and T_BlastFireball.
//
// It is the same kind of solver as Unreal's Niagara Fluids gas templates and EmberGen: a 3D grid of moving gas
// (Stam's stable fluids: semi-Lagrangian advection, a pressure projection that keeps the gas from piling up, vorticity
// confinement that keeps the small swirls), carrying fuel, temperature and soot. Fuel burns where the gas is hot enough,
// heating it and making soot; hot gas rises (buoyancy), soot sinks a little, the gas cools as it rises. Then each frame is
// drawn by marching rays through the grid, into the blast flipbooks' pixel format (BlastFlipbooks.h): R heat (the
// material colours it as a black body), G the smoke's light from above (self-shadowed), B front depth noise, A opacity.
// Running this live costs milliseconds of GPU per fire, so it is baked once: a burning field is hundreds of flames.

#include "BlastFlipbooks.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <thread>
#include <vector>

namespace firesim
{
	using blastfx::Clamp01;
	using blastfx::Image;
	using blastfx::Pixel;
	using blastfx::SmoothStep;

	enum class Scene
	{
		Flame,     // a steady fire burning off a patch of fuel: licking tongues breaking off into soot (loops of 64 frames)
		Fireball,  // a burst of fuel vapour going up: a churning ball of flame rolling up into a dark cloud
		Jet,       // a ship engine's exhaust, nozzle at the bottom edge: a white-hot core, ragged edges tearing off (loops)
	};

	struct Settings
	{
		int NX = 64, NY = 96, NZ = 64;  // grid cells (y up)
		int Warmup = 160;               // steps before the first frame (the flame gets going)
		int StepsPerFrame = 2;
		float Dt = 0.6f;                // grid cells the gas may move a step, roughly
		int PressureIters = 40;
		float Buoyancy = 0.11f;         // lift per unit of temperature
		float SootWeight = 0.03f;       // sink per unit of soot
		float Vorticity = 0.55f;        // confinement strength
		float IgniteAt = 0.18f;         // temperature fuel starts to burn at
		float BurnRate = 0.30f;         // share of the fuel burnt a step, at full heat
		float HeatRelease = 2.6f;       // temperature a unit of burnt fuel adds
		float SootYield = 0.12f;        // soot a unit of burnt fuel makes
		float Cooling = 0.026f;         // temperature lost a step, times the temperature squared
		float SootFade = 0.996f;        // soot left after a step
		uint32_t Seed = 1;
		bool bBurst = false;            // the fireball's burst instead of a steady flame
		float JetSpeed = 0.0f;          // cells a step out of the nozzle; above 0 it is an engine, not a fire
		float JetRadius = 0.0f;         // of the nozzle, in cells
	};

	inline Settings DefaultsFor(Scene What)
	{
		Settings S;
		if (What == Scene::Fireball)
		{
			S.NX = 80;
			S.NY = 96;
			S.NZ = 80;
			S.Warmup = 2;
			S.StepsPerFrame = 2;
			S.Buoyancy = 0.032f;
			S.Cooling = 0.010f;
			S.SootYield = 0.9f;
			S.HeatRelease = 1.5f;
			S.BurnRate = 0.22f;
			S.SootFade = 0.990f;
			S.Seed = 7;
			S.bBurst = true;
		}
		if (What == Scene::Jet)
		{
			S.NX = 72;
			S.NY = 208;
			S.NZ = 72;
			S.Warmup = 170;
			S.StepsPerFrame = 1;
			S.PressureIters = 24;
			S.Buoyancy = 0.0f;
			S.Vorticity = 1.0f;
			S.Cooling = 0.021f;
			S.Seed = 11;
			S.JetSpeed = 4.6f;
			S.JetRadius = 11.0f;
		}
		return S;
	}

	class Grid
	{
	public:
		explicit Grid(const Settings& InS)
			: S(InS)
		{
			const size_t N = static_cast<size_t>(S.NX) * S.NY * S.NZ;
			for (std::vector<float>* F : {&U, &V, &W, &T, &D, &Fuel, &P, &Div, &Tmp, &Tmp2, &Tmp3})
			{
				F->assign(N, 0.0f);
			}
		}

		const Settings S;
		std::vector<float> U, V, W;  // velocity, cells a step
		std::vector<float> T;        // temperature (0 cold air, about 1 a flame's body, 2 white hot)
		std::vector<float> D;        // soot density
		std::vector<float> Fuel;     // unburnt fuel vapour
		std::vector<float> P, Div, Tmp, Tmp2, Tmp3;
		int StepCount = 0;

		size_t Idx(int X, int Y, int Z) const { return (static_cast<size_t>(Z) * S.NY + Y) * S.NX + X; }

		/** Trilinear sample of field F at grid point (x, y, z), cell centres at integers; outside is 0. */
		float Sample(const std::vector<float>& F, float X, float Y, float Z) const
		{
			if (X < 0.0f || Y < 0.0f || Z < 0.0f || X > S.NX - 1.001f || Y > S.NY - 1.001f || Z > S.NZ - 1.001f)
			{
				return 0.0f;
			}
			const int X0 = static_cast<int>(X), Y0 = static_cast<int>(Y), Z0 = static_cast<int>(Z);
			const float Fx = X - X0, Fy = Y - Y0, Fz = Z - Z0;
			const size_t I = Idx(X0, Y0, Z0);
			const size_t SY = static_cast<size_t>(S.NX), SZ = static_cast<size_t>(S.NX) * S.NY;
			const float C00 = F[I] + (F[I + 1] - F[I]) * Fx;
			const float C10 = F[I + SY] + (F[I + SY + 1] - F[I + SY]) * Fx;
			const float C01 = F[I + SZ] + (F[I + SZ + 1] - F[I + SZ]) * Fx;
			const float C11 = F[I + SZ + SY] + (F[I + SZ + SY + 1] - F[I + SZ + SY]) * Fx;
			const float C0 = C00 + (C10 - C00) * Fy;
			const float C1 = C01 + (C11 - C01) * Fy;
			return C0 + (C1 - C0) * Fz;
		}

		/** Runs Body(z) for every z slice on all cores. */
		static void ForSlices(int NZ, const std::function<void(int)>& Body)
		{
			const int Threads = std::max(1, std::min(static_cast<int>(std::thread::hardware_concurrency()), 32));
			std::vector<std::thread> Pool;
			for (int Th = 0; Th < Threads; ++Th)
			{
				Pool.emplace_back([&, Th] {
					for (int Z = Th; Z < NZ; Z += Threads)
					{
						Body(Z);
					}
				});
			}
			for (std::thread& One : Pool)
			{
				One.join();
			}
		}

		void Advect(const std::vector<float>& Src, std::vector<float>& Dst) const
		{
			ForSlices(S.NZ, [&](int Z) {
				for (int Y = 0; Y < S.NY; ++Y)
				{
					for (int X = 0; X < S.NX; ++X)
					{
						const size_t I = Idx(X, Y, Z);
						Dst[I] = Sample(Src, X - U[I] * S.Dt, Y - V[I] * S.Dt, Z - W[I] * S.Dt);
					}
				}
			});
		}

		/** Sources for this step (the fuel coming off the ground, or the burst at the start). */
		void AddSources()
		{
			const float CX = (S.NX - 1) * 0.5f, CZ = (S.NZ - 1) * 0.5f;
			const float Time = static_cast<float>(StepCount);
			if (S.JetSpeed > 0.0f)
			{
				// The nozzle: a hot disc of gas at full speed, pushed about a little so its edge rolls up into eddies.
				for (int Z = 0; Z < S.NZ; ++Z)
				{
					for (int X = 0; X < S.NX; ++X)
					{
						const float Dx = X - CX, Dz = Z - CZ;
						const float R = std::sqrt(Dx * Dx + Dz * Dz) / S.JetRadius;
						if (R > 1.0f)
						{
							continue;
						}
						const float Rough = blastfx::GNoise3({Dx * 0.25f, Dz * 0.25f, Time * 0.35f}, S.Seed);
						const float Side = blastfx::GNoise3({Dx * 0.2f + 40.0f, Dz * 0.2f, Time * 0.3f}, S.Seed + 3u);
						for (int Y = 0; Y <= 4; ++Y)
						{
							const size_t I = Idx(X, Y, Z);
							T[I] = 2.0f * (1.0f - 0.35f * R * R);
							V[I] = S.JetSpeed * (1.0f - 0.45f * R * R) * (1.0f + 0.3f * Rough);
							U[I] = S.JetSpeed * 0.10f * Side;
							W[I] = S.JetSpeed * 0.10f * Rough;
						}
					}
				}
			}
			else if (!S.bBurst)
			{
				// The flame: fuel boils off a patch of ground, unevenly and flickering, already alight.
				const float Radius = S.NX * 0.24f;
				for (int Z = 0; Z < S.NZ; ++Z)
				{
					for (int X = 0; X < S.NX; ++X)
					{
						const float Dx = X - CX, Dz = Z - CZ;
						const float Ang = std::atan2(Dz, Dx);
						const float Wobble = 1.0f + 0.25f * blastfx::GNoise3({std::cos(Ang) * 1.5f, std::sin(Ang) * 1.5f, Time * 0.05f}, S.Seed);
						const float R = std::sqrt(Dx * Dx + Dz * Dz) / (Radius * Wobble);
						if (R > 1.0f)
						{
							continue;
						}
						const float Patch = 0.55f + 0.9f * blastfx::Noise3({X * 0.22f, Z * 0.22f, Time * 0.11f}, S.Seed + 5u);
						for (int Y = 1; Y <= 3; ++Y)
						{
							const size_t I = Idx(X, Y, Z);
							Fuel[I] = std::max(Fuel[I], Patch * (1.0f - R * R));
							T[I] = std::max(T[I], 0.45f * (1.0f - R));
							V[I] = std::max(V[I], 0.55f * Patch);
						}
					}
				}
			}
			else if (StepCount < 6)
			{
				// The burst: a lumpy ball of fuel vapour and hot gas thrown out from low in the grid.
				const float CY = S.NY * 0.2f;
				const float Radius = S.NX * 0.14f;
				for (int Z = 0; Z < S.NZ; ++Z)
				{
					for (int Y = 0; Y < S.NY; ++Y)
					{
						for (int X = 0; X < S.NX; ++X)
						{
							const float Dx = X - CX, Dy = Y - CY, Dz = Z - CZ;
							const float Len = std::sqrt(Dx * Dx + Dy * Dy + Dz * Dz);
							const float Lump = 1.0f + 0.45f * blastfx::GNoise3({Dx * 0.12f, Dy * 0.12f, Dz * 0.12f}, S.Seed + 2u);
							const float R = Len / (Radius * Lump);
							if (R > 1.0f)
							{
								continue;
							}
							const size_t I = Idx(X, Y, Z);
							const float Out = 1.6f * (1.0f - 0.6f * R) * (StepCount == 0 ? 1.0f : 0.4f);
							const float Inv = Len > 0.01f ? 1.0f / Len : 0.0f;
							U[I] += Dx * Inv * Out;
							V[I] += Dy * Inv * Out + 0.35f;
							W[I] += Dz * Inv * Out;
							Fuel[I] = std::max(Fuel[I], 1.4f * (1.0f - R * 0.5f));
							T[I] = std::max(T[I], 1.2f * (1.0f - R * 0.3f));
						}
					}
				}
			}
		}

		void Combust()
		{
			ForSlices(S.NZ, [&](int Z) {
				for (int Y = 0; Y < S.NY; ++Y)
				{
					for (int X = 0; X < S.NX; ++X)
					{
						const size_t I = Idx(X, Y, Z);
						float& F = Fuel[I];
						float& Temp = T[I];
						if (F > 1.0e-4f && Temp > S.IgniteAt)
						{
							const float Burn = std::min(F, S.BurnRate * SmoothStep(S.IgniteAt, S.IgniteAt + 0.4f, Temp) * (0.5f + F));
							F -= Burn;
							Temp += Burn * S.HeatRelease;
							D[I] += Burn * S.SootYield;
						}
						Temp = std::max(0.0f, Temp - S.Cooling * Temp * Temp - 0.002f);
						D[I] *= S.SootFade;
						// Fuel that never lit just thins away.
						F *= 0.985f;
					}
				}
			});
		}

		void Forces()
		{
			// Buoyancy, then vorticity confinement (curl into Tmp/Tmp2/Tmp3, its size into Div).
			for (size_t I = 0; I < V.size(); ++I)
			{
				V[I] += (S.Buoyancy * T[I] - S.SootWeight * D[I]) * S.Dt;
			}
			ForSlices(S.NZ, [&](int Z) {
				for (int Y = 0; Y < S.NY; ++Y)
				{
					for (int X = 0; X < S.NX; ++X)
					{
						const size_t I = Idx(X, Y, Z);
						if (X == 0 || Y == 0 || Z == 0 || X == S.NX - 1 || Y == S.NY - 1 || Z == S.NZ - 1)
						{
							Tmp[I] = Tmp2[I] = Tmp3[I] = Div[I] = 0.0f;
							continue;
						}
						const size_t SY = static_cast<size_t>(S.NX), SZ = static_cast<size_t>(S.NX) * S.NY;
						const float Wx = 0.5f * ((W[I + SY] - W[I - SY]) - (V[I + SZ] - V[I - SZ]));
						const float Wy = 0.5f * ((U[I + SZ] - U[I - SZ]) - (W[I + 1] - W[I - 1]));
						const float Wz = 0.5f * ((V[I + 1] - V[I - 1]) - (U[I + SY] - U[I - SY]));
						Tmp[I] = Wx;
						Tmp2[I] = Wy;
						Tmp3[I] = Wz;
						Div[I] = std::sqrt(Wx * Wx + Wy * Wy + Wz * Wz);
					}
				}
			});
			ForSlices(S.NZ, [&](int Z) {
				if (Z == 0 || Z == S.NZ - 1)
				{
					return;
				}
				for (int Y = 1; Y < S.NY - 1; ++Y)
				{
					for (int X = 1; X < S.NX - 1; ++X)
					{
						const size_t I = Idx(X, Y, Z);
						const size_t SY = static_cast<size_t>(S.NX), SZ = static_cast<size_t>(S.NX) * S.NY;
						float Nx = 0.5f * (Div[I + 1] - Div[I - 1]);
						float Ny = 0.5f * (Div[I + SY] - Div[I - SY]);
						float Nz = 0.5f * (Div[I + SZ] - Div[I - SZ]);
						const float Len = std::sqrt(Nx * Nx + Ny * Ny + Nz * Nz) + 1.0e-5f;
						Nx /= Len;
						Ny /= Len;
						Nz /= Len;
						// Stronger where there is hot gas or soot to show it (calm clear air stays calm).
						const float E = S.Vorticity * S.Dt * (0.3f + std::min(1.0f, T[I] + D[I]));
						U[I] += E * (Ny * Tmp3[I] - Nz * Tmp2[I]);
						V[I] += E * (Nz * Tmp[I] - Nx * Tmp3[I]);
						W[I] += E * (Nx * Tmp2[I] - Ny * Tmp[I]);
					}
				}
			});
		}

		void Project()
		{
			// Divergence; a closed floor, open sides and top (pressure 0 outside).
			ForSlices(S.NZ, [&](int Z) {
				for (int Y = 0; Y < S.NY; ++Y)
				{
					for (int X = 0; X < S.NX; ++X)
					{
						const size_t I = Idx(X, Y, Z);
						auto Vel = [&](const std::vector<float>& F, int X2, int Y2, int Z2) {
							if (X2 < 0 || Z2 < 0 || X2 >= S.NX || Y2 >= S.NY || Z2 >= S.NZ)
							{
								return F[I];  // open: the gas flows straight out
							}
							if (Y2 < 0)
							{
								return 0.0f;  // the ground
							}
							return F[Idx(X2, Y2, Z2)];
						};
						Div[I] = 0.5f * (Vel(U, X + 1, Y, Z) - Vel(U, X - 1, Y, Z) + Vel(V, X, Y + 1, Z) - Vel(V, X, Y - 1, Z) +
											Vel(W, X, Y, Z + 1) - Vel(W, X, Y, Z - 1));
						P[I] = 0.0f;
					}
				}
			});
			for (int It = 0; It < S.PressureIters; ++It)
			{
				ForSlices(S.NZ, [&](int Z) {
					for (int Y = 0; Y < S.NY; ++Y)
					{
						for (int X = 0; X < S.NX; ++X)
						{
							const size_t I = Idx(X, Y, Z);
							auto Pr = [&](int X2, int Y2, int Z2) {
								if (Y2 < 0)
								{
									return P[I];  // the floor: no flow through it
								}
								if (X2 < 0 || Z2 < 0 || X2 >= S.NX || Y2 >= S.NY || Z2 >= S.NZ)
								{
									return 0.0f;
								}
								return P[Idx(X2, Y2, Z2)];
							};
							Tmp[I] = (Pr(X - 1, Y, Z) + Pr(X + 1, Y, Z) + Pr(X, Y - 1, Z) + Pr(X, Y + 1, Z) + Pr(X, Y, Z - 1) + Pr(X, Y, Z + 1) -
										 Div[I]) /
								6.0f;
						}
					}
				});
				P.swap(Tmp);
			}
			ForSlices(S.NZ, [&](int Z) {
				for (int Y = 0; Y < S.NY; ++Y)
				{
					for (int X = 0; X < S.NX; ++X)
					{
						const size_t I = Idx(X, Y, Z);
						auto Pr = [&](int X2, int Y2, int Z2) {
							if (Y2 < 0)
							{
								return P[I];
							}
							if (X2 < 0 || Z2 < 0 || X2 >= S.NX || Y2 >= S.NY || Z2 >= S.NZ)
							{
								return 0.0f;
							}
							return P[Idx(X2, Y2, Z2)];
						};
						U[I] -= 0.5f * (Pr(X + 1, Y, Z) - Pr(X - 1, Y, Z));
						V[I] -= 0.5f * (Pr(X, Y + 1, Z) - Pr(X, Y - 1, Z));
						W[I] -= 0.5f * (Pr(X, Y, Z + 1) - Pr(X, Y, Z - 1));
					}
				}
			});
		}

		void Step()
		{
			AddSources();
			Forces();
			Project();
			Advect(U, Tmp);
			Advect(V, Tmp2);
			Advect(W, Tmp3);
			U.swap(Tmp);
			V.swap(Tmp2);
			W.swap(Tmp3);
			Advect(T, Tmp);
			T.swap(Tmp);
			Advect(D, Tmp);
			D.swap(Tmp);
			Advect(Fuel, Tmp);
			Fuel.swap(Tmp);
			Combust();
			++StepCount;
		}
	};

	/**
	 * Draws the grid's present state into frame `Frame` of `Out` (8 x 8 frames). The frame shows a square of the grid
	 * NY cells wide (the grid's x centred in it), floor at the bottom edge for a flame, a little above it for a fireball.
	 */
	inline void RenderFrame(const Grid& G, Image& Out, int Frame, Scene What)
	{
		const int Cell = Out.Size / blastfx::kFrames;
		const int CX = (Frame % blastfx::kFrames) * Cell;
		const int CY = (Frame / blastfx::kFrames) * Cell;
		const Settings& S = G.S;
		const float Span = static_cast<float>(std::max(S.NY, S.NX));
		const float X0 = (S.NX - 1) * 0.5f - Span * 0.5f;
		const float Y0 = What == Scene::Flame ? -1.5f : (S.NY - Span) * 0.5f;
		// Light from above, a little from the left and the front, through the soot (baked per cell first).
		std::vector<float> Lit(G.D.size(), 1.0f);
		Grid::ForSlices(S.NZ, [&](int Z) {
			for (int Y = 0; Y < S.NY; ++Y)
			{
				for (int X = 0; X < S.NX; ++X)
				{
					float Sum = 0.0f;
					float PX = static_cast<float>(X), PY = static_cast<float>(Y), PZ = static_cast<float>(Z);
					for (int K = 0; K < 24; ++K)
					{
						PX -= 0.35f;
						PY += 0.85f * 1.4f;
						PZ -= 0.35f;
						Sum += G.Sample(G.D, PX, PY, PZ);
					}
					Lit[G.Idx(X, Y, Z)] = std::exp(-Sum * 0.55f);
				}
			}
		});
		const float SmokeSigma = 0.9f;
		const float FireSigma = 0.55f;
		const float Step = 0.5f;
		Grid::ForSlices(Cell, [&](int Py) {
			for (int Px = 0; Px < Cell; ++Px)
			{
				const float FX = X0 + (Px + 0.5f) / Cell * Span;
				const float FY = Y0 + (1.0f - (Py + 0.5f) / Cell) * Span;
				const float Jitter = blastfx::Hash3(CX + Px, CY + Py, Frame, 77u);
				float Trans = 1.0f, Heat = 0.0f, Light = 0.0f, Depth = 0.0f;
				bool bFront = false;
				if (FX >= 0.0f && FY >= 0.0f && FX <= S.NX - 1 && FY <= S.NY - 1)
				{
					for (float Z = Jitter * Step; Z < S.NZ - 1 && Trans > 0.005f; Z += Step)
					{
						const float Soot = G.Sample(G.D, FX, FY, Z);
						const float Temp = G.Sample(G.T, FX, FY, Z);
						const float Glow = SmoothStep(0.25f, 0.9f, Temp);
						const float Sigma = SmokeSigma * Soot + FireSigma * Glow;
						if (Sigma < 1.0e-4f)
						{
							continue;
						}
						const float Absorb = 1.0f - std::exp(-Sigma * Step);
						const float L = G.Sample(Lit, FX, FY, Z);
						Light += Trans * Absorb * (0.2f + 0.8f * L);
						// Heat seen: the temperature where it glows, 2 white hot.
						Heat += Trans * Absorb * Clamp01(Temp / 2.0f) * (0.35f + 0.65f * Glow);
						if (!bFront && Absorb > 0.04f)
						{
							Depth = Clamp01(0.3f + 0.4f * Z / S.NZ + 0.3f * blastfx::Noise3({FX * 0.4f, FY * 0.4f, Z * 0.4f}, 3u));
							bFront = true;
						}
						Trans *= 1.0f - Absorb;
					}
				}
				const float Opacity = 1.0f - Trans;
				// A soft fade before the frame's edges (a square cut reads as cheap).
				const float Ex = std::abs((Px + 0.5f) / Cell * 2.0f - 1.0f);
				const float Ey = (Py + 0.5f) / Cell;
				const float Edge = (1.0f - SmoothStep(0.9f, 1.0f, Ex)) * SmoothStep(0.0f, 0.06f, Ey) * (1.0f - SmoothStep(0.86f, 1.0f, 1.0f - Ey));
				Pixel& Out1 = Out.At(CX + Px, CY + Py);
				Out1.Opacity = Clamp01(Opacity * Edge);
				Out1.Light = Opacity > 0.001f ? Clamp01(Light / Opacity) : 0.0f;
				Out1.Heat = Clamp01(Heat / std::max(Opacity, 0.25f));
				Out1.Depth = Depth;
			}
		});
	}

	/**
	 * Draws a jet: glowing gas only, seen through. The frame shows the whole grid, stretched to a square cell (the engine
	 * draws it on a long card). Heat is how much light comes from that line of sight, Opacity the same without the core's
	 * extra, Light how much of it is cooler gas at the rim (the material tints it), Depth unused.
	 */
	inline void RenderJet(const Grid& G, std::vector<Pixel>& Out, int Cell)
	{
		const Settings& S = G.S;
		Grid::ForSlices(Cell, [&](int Py) {
			for (int Px = 0; Px < Cell; ++Px)
			{
				const float FX = (Px + 0.5f) / Cell * (S.NX - 1);
				const float FY = (1.0f - (Py + 0.5f) / Cell) * (S.NY - 1);
				float Hot = 0.0f, Cool = 0.0f;
				for (float Z = 0.25f; Z < S.NZ - 1; Z += 0.5f)
				{
					const float Temp = G.Sample(G.T, FX, FY, Z);
					const float Bright = SmoothStep(0.55f, 1.75f, Temp);
					Hot += Bright * Bright;
					const float Rim = SmoothStep(0.24f, 0.95f, Temp);
					Cool += Rim * Rim * (1.0f - Bright);
				}
				const float Across = 0.5f / S.JetRadius;  // light per cell, so a finer grid looks the same
				const float Ex = std::abs((Px + 0.5f) / Cell * 2.0f - 1.0f);
				const float Up = 1.0f - (Py + 0.5f) / Cell;
				const float Edge = (1.0f - SmoothStep(0.8f, 1.0f, Ex)) * (1.0f - SmoothStep(0.72f, 0.98f, Up));
				Pixel& P = Out[static_cast<size_t>(Py) * Cell + Px];
				P.Heat = (1.0f - std::exp(-Hot * Across * 1.5f)) * Edge;
				P.Light = (1.0f - std::exp(-Cool * Across * 0.55f)) * Edge;
				P.Opacity = Clamp01(P.Heat + P.Light * 0.6f);
				P.Depth = 0.0f;
			}
		});
	}

	/** The jet's flipbook. Its last frames melt into the ones before the first, so it loops without a jump. */
	inline Image MakeJetFlipbook(int Size, const std::function<void(int)>& Progress = nullptr)
	{
		constexpr int Frames = blastfx::kFrames * blastfx::kFrames;
		constexpr int Melt = 12;
		const int Cell = Size / blastfx::kFrames;
		Grid G(DefaultsFor(Scene::Jet));
		for (int I = 0; I < G.S.Warmup; ++I)
		{
			G.Step();
		}
		Image Out;
		Out.Size = Size;
		Out.Pixels.assign(static_cast<size_t>(Size) * Size, Pixel{});
		std::vector<Pixel> One(static_cast<size_t>(Cell) * Cell);
		for (int K = 0; K < Frames + Melt; ++K)
		{
			RenderJet(G, One, Cell);
			// The first Melt drawings fade in over the end of the loop, so frame 0 follows on from the last one.
			const int F = (K + Frames - Melt) % Frames;
			const float New = K < Melt ? 1.0f : (K >= Frames ? 1.0f - static_cast<float>(K - Frames + 1) / (Melt + 1) : 1.0f);
			for (int Py = 0; Py < Cell; ++Py)
			{
				for (int Px = 0; Px < Cell; ++Px)
				{
					const Pixel& A = One[static_cast<size_t>(Py) * Cell + Px];
					Pixel& B = Out.At((F % blastfx::kFrames) * Cell + Px, (F / blastfx::kFrames) * Cell + Py);
					const float Old = 1.0f - New;
					B = {A.Heat * New + B.Heat * Old, A.Light * New + B.Light * Old, 0.0f, A.Opacity * New + B.Opacity * Old};
				}
			}
			if (Progress && K < Frames)
			{
				Progress(K);
			}
			for (int I = 0; I < G.S.StepsPerFrame; ++I)
			{
				G.Step();
			}
		}
		return Out;
	}

	/** The whole 8 x 8 flipbook of a scene, `Size` px square. `Progress` (may be null) is told each frame done. */
	inline Image MakeFlipbook(int Size, Scene What, const std::function<void(int)>& Progress = nullptr)
	{
		if (What == Scene::Jet)
		{
			return MakeJetFlipbook(Size, Progress);
		}
		Grid G(DefaultsFor(What));
		for (int I = 0; I < G.S.Warmup; ++I)
		{
			G.Step();
		}
		Image Out;
		Out.Size = Size;
		Out.Pixels.assign(static_cast<size_t>(Size) * Size, Pixel{});
		for (int F = 0; F < blastfx::kFrames * blastfx::kFrames; ++F)
		{
			RenderFrame(G, Out, F, What);
			if (Progress)
			{
				Progress(F);
			}
			for (int I = 0; I < G.S.StepsPerFrame; ++I)
			{
				G.Step();
			}
		}
		return Out;
	}
}
