#include "GoreStump.h"

#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "HAL/IConsoleManager.h"
#include "Math/RandomStream.h"
#include "ProceduralMeshComponent.h"

namespace
{
	TAutoConsoleVariable<int32> GGoreSkinOutline(TEXT("Gore.SkinOutline"), 1,
		TEXT("1: a stump's face is fitted to the skin's own measured edge round the cut, flush with it (a seamless cover over the hole). ")
		TEXT("0: the old round disc sized from the thickness table."), ECVF_Default);

	TAutoConsoleVariable<float> GGoreClothLift(TEXT("Gore.ClothLift"), 0.25f,
		TEXT("On a clothed limb, how far (limb radii) the stump's face stands out past the cut, in front of the sleeve or trouser leg's own end, ")
		TEXT("with the soaked cloth hanging back over the gap. Only where the meshes' bulge past the cut could not be measured."), ECVF_Default);

	/** A smooth random wobble round a circle: a few waves with random phases (periodic in Theta). */
	struct FGoreWave
	{
		float Phase[4] = {0, 0, 0, 0};
		float Amp[4] = {0.5f, 0.3f, 0.2f, 0.12f};
		int32 Freq[4] = {2, 3, 5, 9};

		explicit FGoreWave(FRandomStream& Random)
		{
			for (int32 i = 0; i < 4; ++i)
			{
				Phase[i] = Random.FRandRange(0.0f, 2.0f * PI);
				Amp[i] *= Random.FRandRange(0.6f, 1.4f);
			}
		}

		/** About -1 to 1. */
		float At(float Theta) const
		{
			float Sum = 0.0f;
			for (int32 i = 0; i < 4; ++i)
			{
				Sum += Amp[i] * FMath::Sin(Freq[i] * Theta + Phase[i]);
			}
			return Sum;
		}
	};

	/** Vertices, triangles and colours built up in the stump's own frame (Z out of the cut, cm). */
	struct FGoreMesh
	{
		TArray<FVector> Positions;
		TArray<FVector> Normals;
		TArray<FColor> Colors;
		TArray<FVector2D> UVs;
		TArray<int32> Triangles;
		/** M_GoreCut's tissue per vertex (UV1, GoreCutShader.h): x the part, y how far out across the cut face. */
		TArray<FVector2D> Tissue;
		/** The part the next grids are (GoreCutShader.h), unless TissueOf says per point. */
		float Part = 0.0f;
		TFunction<FVector2D(int32, int32)> TissueOf;

		/**
		 * A grid of Rows x Cols points, closed round the columns (a ring). Faces point along cross(row step, column
		 * step), which the callers arrange to be outwards; normals are worked out the same way from the neighbours.
		 * `Wet` 0 is wet and glossy, 1 dry (the colour's alpha, which M_Gore reads).
		 */
		void AddRingGrid(int32 Rows, int32 Cols, TFunctionRef<FVector(int32, int32)> Position, TFunctionRef<FLinearColor(int32, int32)> Color)
		{
			const int32 Base = Positions.Num();
			for (int32 R = 0; R < Rows; ++R)
			{
				for (int32 C = 0; C < Cols; ++C)
				{
					Positions.Add(Position(R, C));
					Colors.Add(Color(R, C).ToFColor(false));
					UVs.Add(FVector2D(static_cast<float>(C) / Cols, static_cast<float>(R) / FMath::Max(Rows - 1, 1)));
					Tissue.Add(TissueOf ? TissueOf(R, C) : FVector2D(Part, 0.0f));
				}
			}
			for (int32 R = 0; R < Rows; ++R)
			{
				for (int32 C = 0; C < Cols; ++C)
				{
					const FVector& Up = Positions[Base + FMath::Min(R + 1, Rows - 1) * Cols + C];
					const FVector& Down = Positions[Base + FMath::Max(R - 1, 0) * Cols + C];
					const FVector& Next = Positions[Base + R * Cols + (C + 1) % Cols];
					const FVector& Prev = Positions[Base + R * Cols + (C + Cols - 1) % Cols];
					FVector N = FVector::CrossProduct(Up - Down, Next - Prev);
					if (N.SizeSquared() < 1e-8)
					{
						// The middle of a disc (a ring of radius 0): straight out.
						N = FVector::CrossProduct(Positions[Base + FMath::Min(R + 1, Rows - 1) * Cols + C] - Positions[Base + R * Cols + C],
							Positions[Base + FMath::Min(R + 1, Rows - 1) * Cols + (C + 1) % Cols] - Positions[Base + R * Cols + C]);
					}
					Normals.Add(N.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector));
				}
			}
			for (int32 R = 0; R + 1 < Rows; ++R)
			{
				for (int32 C = 0; C < Cols; ++C)
				{
					const int32 A = Base + R * Cols + C;
					const int32 B = Base + (R + 1) * Cols + C;
					const int32 D = Base + R * Cols + (C + 1) % Cols;
					const int32 E = Base + (R + 1) * Cols + (C + 1) % Cols;
					// Unreal draws a triangle's front where its corners run clockwise as seen: wound the other way, every
					// face showed its back (culled or black) and the meat was never seen, only the skirt's inside.
					Triangles.Append({A, D, B, B, D, E});
				}
			}
		}

		/**
		 * M_GoreCut's mapping (UV0, cm): across the cut (X, Y) where a face looks out of it, round and along the limb on a
		 * wall (a bone's side, the windpipe's inside), so its detail is the same size everywhere; tangents to match.
		 */
		void CutMapping(TArray<FVector2D>& OutUV, TArray<FProcMeshTangent>& OutTangents) const
		{
			OutUV.SetNum(Positions.Num());
			OutTangents.SetNum(Positions.Num());
			for (int32 i = 0; i < Positions.Num(); ++i)
			{
				const FVector& P = Positions[i];
				const FVector& N = Normals[i];
				FVector Along;
				if (FMath::Abs(N.Z) > 0.5)
				{
					OutUV[i] = FVector2D(P.X, P.Y);
					Along = FVector::XAxisVector;
				}
				else
				{
					OutUV[i] = FVector2D((P.X + P.Y) * UE_INV_SQRT_2, P.Z);
					Along = FVector(UE_INV_SQRT_2, UE_INV_SQRT_2, 0.0);
				}
				FVector T = Along - N * FVector::DotProduct(Along, N);
				if (T.SizeSquared() < 1e-6)
				{
					T = FVector::CrossProduct(N, FVector::ZAxisVector);
				}
				OutTangents[i] = FProcMeshTangent(T.GetSafeNormal(UE_SMALL_NUMBER, FVector::XAxisVector), false);
			}
		}
	};

	FLinearColor GoreWet(const FLinearColor& Color, float Wet)
	{
		return FLinearColor(Color.R, Color.G, Color.B, Wet);
	}

	// The tissue colours (linear).
	const FLinearColor GoreMuscleDark(0.12f, 0.007f, 0.005f);
	const FLinearColor GoreMuscleLight(0.32f, 0.026f, 0.018f);
	const FLinearColor GoreFat(0.72f, 0.52f, 0.21f);
	const FLinearColor GoreCloth(0.26f, 0.05f, 0.035f);
	const FLinearColor GoreDermis(0.40f, 0.07f, 0.05f);
	const FLinearColor GoreBlood(0.18f, 0.008f, 0.006f);
	const FLinearColor GoreBone(0.45f, 0.40f, 0.32f);  // 0.66 still read bright white in daylight (PC round 17)
	const FLinearColor GoreMarrow(0.30f, 0.06f, 0.035f);
	const FLinearColor GoreCord(0.82f, 0.76f, 0.66f);
	const FLinearColor GoreCartilage(0.80f, 0.62f, 0.56f);
	const FLinearColor GoreHole(0.03f, 0.006f, 0.005f);

	/** A broken bone standing out of the cut: its jagged wall, the ring of hard bone on top and the marrow inside. */
	void GoreAddBone(FGoreMesh& Mesh, FRandomStream& Random, const FVector2D& Centre, float Radius, float Base, float Top, float Jag)
	{
		constexpr int32 Cols = 36;
		const FGoreWave Wave(Random);
		const float Marrow = Radius * 0.55f;
		TArray<float> Tops;
		for (int32 C = 0; C < Cols; ++C)
		{
			const float Theta = 2.0f * PI * C / Cols;
			Tops.Add(Top + Jag * (Wave.At(Theta) + Random.FRandRange(-0.3f, 0.3f)));
		}
		const auto Round = [&](float R, int32 C, float Z)
		{
			const float Theta = 2.0f * PI * C / Cols;
			return FVector(Centre.X + R * FMath::Cos(Theta), Centre.Y + R * FMath::Sin(Theta), Z);
		};
		// The wall, top to bottom (faces outward), streaked with blood lower down.
		const float PartBefore = Mesh.Part;
		Mesh.Part = 1.0f;
		Mesh.AddRingGrid(3, Cols,
			[&](int32 R, int32 C) { return Round(Radius, C, FMath::Lerp(Tops[C], Base, R * 0.5f)); },
			[&](int32 R, int32 C) { return GoreWet(FMath::Lerp(GoreBone, GoreBlood, R * 0.45f + 0.1f * Random.FRand()), R == 0 ? 0.75f : 0.2f); });
		// The ring of hard bone across the top, marrow edge out to the wall.
		Mesh.AddRingGrid(2, Cols,
			[&](int32 R, int32 C) { return Round(R == 0 ? Marrow : Radius, C, Tops[C] - (R == 0 ? 0.08f * Radius : 0.0f)); },
			[&](int32 R, int32 C) { return GoreWet(FMath::Lerp(FMath::Lerp(GoreBone, GoreMarrow, R == 0 ? 0.25f : 0.0f), GoreBlood, 0.25f + 0.3f * Random.FRand()), 0.5f); });
		// The marrow, sunk a little.
		Mesh.Part = 2.0f;
		Mesh.AddRingGrid(2, Cols,
			[&](int32 R, int32 C) { return Round(R == 0 ? 0.0f : Marrow, C, (R == 0 ? Top - 0.35f * Radius : Tops[C] - 0.08f * Radius)); },
			[&](int32 R, int32 C) { return GoreWet(GoreMarrow * (0.8f + 0.4f * Random.FRand()), 0.05f); });
		Mesh.Part = PartBefore;
	}

	/** The windpipe at the neck: a pale ring of cartilage round a dark hole. */
	void GoreAddWindpipe(FGoreMesh& Mesh, const FVector2D& Centre, float Outer, float Inner, float Base, float Top)
	{
		constexpr int32 Cols = 28;
		const float PartBefore = Mesh.Part;
		Mesh.Part = 3.0f;
		const auto Round = [&](float R, int32 C, float Z)
		{
			const float Theta = 2.0f * PI * C / Cols;
			return FVector(Centre.X + R * FMath::Cos(Theta), Centre.Y + R * FMath::Sin(Theta), Z);
		};
		Mesh.AddRingGrid(2, Cols, [&](int32 R, int32 C) { return Round(Outer, C, R == 0 ? Top : Base); },
			[&](int32 R, int32 C) { return GoreWet(GoreCartilage, 0.3f); });
		Mesh.AddRingGrid(2, Cols, [&](int32 R, int32 C) { return Round(R == 0 ? Inner : Outer, C, Top); },
			[&](int32 R, int32 C) { return GoreWet(GoreCartilage, 0.3f); });
		// Inside, bottom to top (faces inward), going dark.
		Mesh.AddRingGrid(2, Cols, [&](int32 R, int32 C) { return Round(Inner, C, R == 0 ? Base - 1.5f : Top); },
			[&](int32 R, int32 C) { return GoreWet(R == 0 ? GoreHole : GoreCartilage * 0.6f, 0.1f); });
		Mesh.Part = 5.0f;
		Mesh.AddRingGrid(2, Cols, [&](int32 R, int32 C) { return Round(R == 0 ? 0.0f : Inner, C, Base - 1.5f); },
			[&](int32 R, int32 C) { return GoreWet(GoreHole, 0.1f); });
		Mesh.Part = PartBefore;
	}
}

UProceduralMeshComponent* GoreMakeStump(AActor* Owner, USceneComponent* Parent, FName Socket, const FVector& At, const FVector& Outward,
	const FVector& Front, float RadiusCm, EGoreStumpKind Kind, const FLinearColor& Skin, int32 Seed, float ClothOuter, float DomeCm,
	const FGoreOutline* Outline)
{
	const bool bClothed = ClothOuter > 1.01f;
	if (!Owner || !Parent || RadiusCm <= 0.0f)
	{
		return nullptr;
	}
	// Fitted to the skin's own edge (FGoreOutline): flush with it, no lift, no lip, nothing reaching out past the skin.
	const bool bOutline = Outline && Outline->bValid && GGoreSkinOutline.GetValueOnGameThread() != 0;
	float OutlineMeanRadius = 0.0f;
	float OutlineMeanHeight = 0.0f;
	if (bOutline)
	{
		for (int32 b = 0; b < FGoreOutline::Bins; ++b)
		{
			OutlineMeanRadius += Outline->Radius[b] / FGoreOutline::Bins;
			OutlineMeanHeight += Outline->Height[b] / FGoreOutline::Bins;
		}
	}
	FRandomStream Random(Seed);
	const float R = bOutline && OutlineMeanRadius > 0.5f ? OutlineMeanRadius : RadiusCm;
	const FGoreWave Bulge(Random);
	const FGoreWave Edge(Random);
	const FGoreWave Fibres(Random);
	FGoreMesh Mesh;

	// The cut face: rings out from the middle (fractions of the radius), then the torn rim and the skin hanging back.
	// (Dense, sneed 2026-11-30: the cut is drawn per pixel by M_GoreCut; the shape itself must not show facets either.)
	static const float Rings[] = {0.0f, 0.07f, 0.14f, 0.21f, 0.28f, 0.35f, 0.42f, 0.49f, 0.55f, 0.61f, 0.66f, 0.70f, 0.74f, 0.78f, 0.81f, 0.83f, 0.85f,
		0.87f, 0.89f, 0.905f, 0.92f, 0.935f, 0.95f, 0.963f, 0.975f, 0.988f, 1.0f, 1.02f, 1.04f, 1.05f};
	constexpr int32 RingCount = UE_ARRAY_COUNT(Rings);
	constexpr int32 Cols = 96;
	const float Skirt = 0.12f * R + 0.6f;
	// Clothed: a sleeve or trouser leg is thicker than the skin and ends a little past the cut in a closed, rounded end of
	// its own, which hid the meat. The face stands in front of it (and is as wide as the cloth), the soaked cloth hanging
	// back over the gap.
	const float Lift = bOutline ? 0.0f : (DomeCm >= 0.0f ? FMath::Min(DomeCm, R) : (bClothed ? FMath::Max(GGoreClothLift.GetValueOnGameThread(), 0.0f) * R : 0.0f));
	// Height of the face (cm) at a fraction of the radius: the muscle bulges out unevenly, the fat lies lower, the skin
	// curls up in a lip at the edge and then hangs back over the limb.
	const auto FaceZ = [&](float F, float Theta) -> float
	{
		if (bOutline)
		{
			// From the middle (the edge's mean height) out to the skin's edge at its own height, gently domed: the muscle
			// a little proud in the middle, the fat and the skin flush with the edge, then curling back just under it.
			float EdgeR = 0.0f;
			float EdgeZ = 0.0f;
			Outline->At(Theta, EdgeR, EdgeZ);
			const float Fc = FMath::Min(F, 1.0f);
			// (Just over the skin's own flattened face, so the two never flicker through each other.)
			const float Base = FMath::Lerp(OutlineMeanHeight, EdgeZ, Fc * Fc) + 0.3f;
			if (F < 0.70f)
			{
				return Base + 0.04f * R * (1.0f - F * F) * (0.65f + 0.35f * Bulge.At(Theta * 1.3f + F * 2.0f)) + 0.012f * R * Fibres.At(Theta * 2.0f + F * 7.0f) * F;
			}
			if (F < 0.89f)
			{
				return Base + 0.015f * R;
			}
			if (F <= 1.0f)
			{
				return Base + 0.004f * R;
			}
			return Base - (bClothed ? 0.0f : FMath::Min((F - 1.0f) / 0.05f, 1.0f) * 0.25f);
		}
		if (F < 0.70f)
		{
			return 0.13f * R * (1.0f - F * F) * (0.65f + 0.35f * Bulge.At(Theta * 1.3f + F * 2.0f)) + 0.06f * R * Fibres.At(Theta * 2.0f + F * 7.0f) * F;
		}
		if (F < 0.89f)
		{
			// The fat stands a little proud of the muscle's edge, so it catches the light instead of lying in shadow.
			return 0.08f * R * (0.85f + 0.15f * Edge.At(Theta * 3.0f));
		}
		if (F < 1.0f)
		{
			return 0.04f * R + 0.03f * R * FMath::Sin((F - 0.91f) / 0.09f * PI) * (0.7f + 0.3f * Edge.At(Theta));
		}
		return bClothed ? 0.02f * R : FMath::Lerp(0.0f, -0.06f * R, (F - 1.0f) / 0.06f);
	};
	const FLinearColor SkinBloodied = FMath::Lerp(Skin, GoreBlood, 0.4f);
	// M_GoreCut: how far out across the face each ring is (the shader lays muscle, fat, dermis and skin by it, with its own
	// ragged edges); the torn cloth of a clothed limb past the skin.
	Mesh.TissueOf = [&](int32 Row, int32 C) -> FVector2D
	{
		const float F = Row == RingCount ? 1.05f : Rings[FMath::Min(Row, RingCount - 1)];
		return FVector2D(bClothed && F > 1.0f ? -1.0f : 0.0f, F);
	};
	Mesh.AddRingGrid(RingCount + 1, Cols,
		[&](int32 Row, int32 C)
		{
			const float Theta = 2.0f * PI * C / Cols;
			const bool bSkirt = Row == RingCount;
			const float F = Rings[FMath::Min(Row, RingCount - 1)];
			// The edge is torn, not round: the outer rings wander in and out.
			const float Torn = F >= 0.94f ? 1.0f + 0.05f * Edge.At(Theta) + (bSkirt ? 0.03f * Random.FRandRange(-1.0f, 1.0f) : 0.0f) : 1.0f;
			// Clothed, the outer rings are torn, soaked cloth reaching out to the sleeve's own measured width (ClothOuter),
			// covering the white inside of the open sleeve round the meat.
			const float Spread = bClothed && F > 1.0f ? 1.0f + (F - 1.0f) / 0.05f * (ClothOuter - 1.0f) : F;
			// The skirt hangs back onto the limb: bare skin just inside its own edge, soaked cloth folded back down onto
			// the sleeve rather than standing off it as a wide hollow collar.
			// Tucked in a little and short, so it reads as an edge curling back onto the limb, never a hoop standing off a
			// thinner sleeve.
			const float SkirtSpread = bClothed ? ClothOuter * 0.97f : 0.88f;
			if (bOutline)
			{
				// The skin's own edge, a hair outside it so no seam shows; the skirt tucks back just inside the skin.
				float EdgeR = 0.0f;
				float EdgeZ = 0.0f;
				Outline->At(Theta, EdgeR, EdgeZ);
				EdgeR *= 1.015f;
				const float SpreadO = bClothed ? Spread : FMath::Min(Spread, 1.02f);
				const float TornO = 1.0f + (Torn - 1.0f) * 0.3f;
				const float RadiusO = EdgeR * (bSkirt ? (bClothed ? SkirtSpread : 0.95f) : SpreadO) * TornO;
				const float ZO = bSkirt ? EdgeZ - Skirt * (0.75f + 0.25f * Edge.At(Theta * 1.7f + 1.0f)) : FaceZ(F, Theta);
				return FVector(RadiusO * FMath::Cos(Theta), RadiusO * FMath::Sin(Theta), ZO);
			}
			const float Radius = R * (bSkirt ? SkirtSpread : Spread) * Torn;
			const float Z = bSkirt ? -(Skirt + Lift) * (0.75f + 0.25f * Edge.At(Theta * 1.7f + 1.0f)) : FaceZ(F, Theta);
			return FVector(Radius * FMath::Cos(Theta), Radius * FMath::Sin(Theta), Z);
		},
		[&](int32 Row, int32 C)
		{
			// Rough, wet and smeared rather than clean rings ("cartoon salami" on the PC): the layer edges wander a lot,
			// and blood lies in patches across everything.
			const FLinearColor Tissue = [&]() -> FLinearColor
			{
				const float Theta = 2.0f * PI * C / Cols;
				const float F = Rings[FMath::Min(Row, RingCount - 1)];
				const float Wobble = 0.07f * Edge.At(Theta * 2.0f) + 0.04f * Fibres.At(Theta * 5.0f + F * 3.0f) + 0.03f * Random.FRandRange(-1.0f, 1.0f);
				const float G = F + Wobble;
				if (bClothed && (Row == RingCount || F > 1.0f))
				{
					return GoreWet(FMath::Lerp(GoreCloth, GoreBlood, 0.1f + 0.3f * Random.FRand()), 0.45f);
				}
				if (Row == RingCount)
				{
					return GoreWet(FMath::Lerp(Skin, GoreBlood, 0.35f + 0.3f * Random.FRand()), 0.35f);
				}
				if (G < 0.71f)
				{
					// Muscle in bundles: darker and lighter streaks across the cut, wet.
					const float Streak = 0.5f + 0.5f * Fibres.At(Theta * 3.0f + F * 11.0f);
					return GoreWet(FMath::Lerp(GoreMuscleDark, GoreMuscleLight, Streak * 0.8f + 0.2f * Random.FRand()), 0.0f);
				}
				if (G < 0.89f)
				{
					return GoreWet(FMath::Lerp(GoreFat, GoreBlood, 0.1f + 0.25f * Random.FRand()), 0.15f);
				}
				if (G < 0.975f)
				{
					return GoreWet(GoreDermis, 0.05f);
				}
				return GoreWet(FMath::Lerp(SkinBloodied, GoreBlood, 0.3f + 0.4f * Random.FRand()), 0.3f);
			}();
			// Blood lies in smeared patches (smooth noise round and across the cut, so they read as smears, not as speckle),
			// out over the skin rim too.
			const float SmearTheta = 2.0f * PI * C / Cols;
			const float SmearF = Rings[FMath::Min(Row, RingCount - 1)];
			const float Smear = 0.6f * Bulge.At(SmearTheta * 2.0f + SmearF * 4.0f + 1.3f) + 0.4f * Edge.At(SmearTheta * 3.0f - SmearF * 6.0f);
			if (Smear > 0.15f)
			{
				return GoreWet(FMath::Lerp(Tissue, GoreBlood, FMath::Clamp(0.35f + Smear, 0.35f, 0.8f)), 0.0f);
			}
			return Tissue;
		});

	Mesh.TissueOf = nullptr;
	// Clothed: a sleeve or trouser leg often runs on past the cut as an open tube. A ragged, blood-soaked lining just
	// inside it, facing in, so looking down the tube shows wet red cloth instead of a hollow white sleeve.
	if (bClothed)
	{
		const float Lining = 0.45f * R;
		Mesh.Part = -1.0f;
		Mesh.AddRingGrid(2, Cols,
			[&](int32 Row, int32 C)
			{
				const float Theta = 2.0f * PI * C / Cols;
				float EdgeR = R;
				float EdgeZ = 0.0f;
				if (bOutline)
				{
					Outline->At(Theta, EdgeR, EdgeZ);
				}
				const float Rr = EdgeR * ClothOuter * (0.99f + 0.02f * Edge.At(Theta));
				const float Z = Row == 0 ? FaceZ(1.0f, Theta) - 0.02f * R : EdgeZ + Lining * (0.55f + 0.45f * (0.5f + 0.5f * Fibres.At(Theta * 2.3f + 0.7f)));
				return FVector(Rr * FMath::Cos(Theta), Rr * FMath::Sin(Theta), Z);
			},
			[&](int32 Row, int32 C) { return GoreWet(FMath::Lerp(GoreCloth, GoreBlood, Row == 0 ? 0.6f : 0.25f + 0.3f * Random.FRand()), 0.4f); });
		Mesh.Part = 0.0f;
	}

	// What stands out of the middle.
	const auto TopOver = [&](const FVector2D& Centre, float Radius)
	{
		// The face's highest point round the bone, so the bone always stands proud of the muscle.
		float Highest = 0.0f;
		for (int32 i = 0; i < 8; ++i)
		{
			const float Theta = 2.0f * PI * i / 8;
			const FVector2D P = Centre + FVector2D(FMath::Cos(Theta), FMath::Sin(Theta)) * Radius;
			Highest = FMath::Max(Highest, FaceZ(static_cast<float>(P.Size()) / R, FMath::Atan2(P.Y, P.X)) + 0.06f * R);
		}
		return Highest;
	};
	switch (Kind)
	{
	case EGoreStumpKind::OneBone:
	{
		const FVector2D Centre(0.05f * R, 0.02f * R);
		const float Radius = 0.32f * R;
		GoreAddBone(Mesh, Random, Centre, Radius, -1.0f, TopOver(Centre, Radius) + 1.2f + 0.3f * R, 0.15f * R);
		break;
	}
	case EGoreStumpKind::TwoBones:
	{
		const FVector2D A(-0.30f * R, 0.06f * R);
		const FVector2D B(0.32f * R, -0.12f * R);
		GoreAddBone(Mesh, Random, A, 0.24f * R, -1.0f, TopOver(A, 0.24f * R) + 1.0f + 0.25f * R, 0.12f * R);
		GoreAddBone(Mesh, Random, B, 0.17f * R, -1.0f, TopOver(B, 0.17f * R) + 0.7f + 0.18f * R, 0.1f * R);
		break;
	}
	case EGoreStumpKind::Neck:
	{
		// +X is the front: the windpipe there, the spine behind with the cord at its back.
		const FVector2D Spine(-0.36f * R, 0.0f);
		GoreAddBone(Mesh, Random, Spine, 0.27f * R, -1.0f, TopOver(Spine, 0.27f * R) + 0.3f, 0.06f * R);
		const FVector2D Cord(-0.66f * R, 0.0f);
		Mesh.Part = 3.0f;
		Mesh.AddRingGrid(2, 20,
			[&](int32 Row, int32 C)
			{
				const float Theta = 2.0f * PI * C / 20;
				const float Rr = Row == 0 ? 0.0f : 0.09f * R;
				return FVector(Cord.X + Rr * FMath::Cos(Theta), Cord.Y + Rr * FMath::Sin(Theta), TopOver(Cord, 0.09f * R) + (Row == 0 ? 0.25f : 0.1f));
			},
			[&](int32 Row, int32 C) { return GoreWet(GoreCord, 0.2f); });
		Mesh.Part = 0.0f;
		const FVector2D Pipe(0.46f * R, 0.0f);
		GoreAddWindpipe(Mesh, Pipe, 0.2f * R, 0.13f * R, -1.0f, TopOver(Pipe, 0.2f * R) + 0.35f);
		break;
	}
	}

	UProceduralMeshComponent* Stump = NewObject<UProceduralMeshComponent>(Owner);
	Stump->bUseAsyncCooking = false;
	Stump->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Stump->SetCanEverAffectNavigation(false);
	Stump->bReceivesDecals = false;
	Stump->SetCastShadow(true);
	// M_GoreCut's inputs: the cut's own plane in cm (UV0) with tangents to match, the tissue (UV1), the skin's colour
	// (UV2 red and green, UV3 blue).
	TArray<FVector2D> CutUV;
	TArray<FProcMeshTangent> Tangents;
	Mesh.CutMapping(CutUV, Tangents);
	TArray<FVector2D> SkinRG;
	TArray<FVector2D> SkinB;
	SkinRG.Init(FVector2D(Skin.R, Skin.G), Mesh.Positions.Num());
	SkinB.Init(FVector2D(Skin.B, 0.0f), Mesh.Positions.Num());
	Stump->CreateMeshSection(0, Mesh.Positions, Mesh.Triangles, Mesh.Normals, CutUV, Mesh.Tissue, SkinRG, SkinB, Mesh.Colors, Tangents, false);
	UMaterialInterface* Flesh = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Rim3D/Generated/Blood/M_GoreCut.M_GoreCut"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Flesh)
	{
		Flesh = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Rim3D/Generated/Blood/M_Gore.M_Gore"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	if (!Flesh)
	{
		Flesh = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Rim3D/Generated/Blood/M_BloodDrop.M_BloodDrop"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	if (Flesh)
	{
		Stump->SetMaterial(0, Flesh);
	}
	Stump->SetupAttachment(Parent, Socket);
	Stump->RegisterComponent();
	const FVector Out = Outward.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	FVector Ahead = Front - Out * FVector::DotProduct(Front, Out);
	if (Ahead.SizeSquared() < 1e-4)
	{
		Ahead = FVector::CrossProduct(Out, FMath::Abs(Out.Z) < 0.9 ? FVector::UpVector : FVector::ForwardVector);
	}
	Stump->SetWorldLocationAndRotation(At + Out * Lift, FRotationMatrix::MakeFromZX(Out, Ahead).ToQuat());
	Stump->SetWorldScale3D(FVector::OneVector);
	return Stump;
}

UProceduralMeshComponent* GoreMakeGibChunk(AActor* Owner, USceneComponent* Parent, EGoreGibKind Kind, float SizeCm, const FLinearColor& Skin, int32 Seed)
{
	if (!Owner || !Parent || SizeCm <= 0.0f)
	{
		return nullptr;
	}
	FRandomStream Random(Seed);
	FGoreMesh Mesh;
	const FGoreWave Lumps(Random);
	const FGoreWave Lumps2(Random);
	const float LumpPhase = Random.FRandRange(0.0f, 2.0f * PI);
	// The way the skin faced, for a meat chunk (a patch of the chunk's surface is skin, fat under it).
	const FVector SkinSide = Random.GetUnitVector();
	const float Half = SizeCm * 0.5f;
	switch (Kind)
	{
	case EGoreGibKind::Meat:
	case EGoreGibKind::Offal:
	{
		// A squashed, lumpy ball: rows from the top pole down (faces out: row step down, column step round, as the
		// stump's grid wants).
		constexpr int32 Rows = 9;
		constexpr int32 Cols = 14;
		const FVector Radii(Half * Random.FRandRange(0.8f, 1.2f), Half * Random.FRandRange(0.6f, 1.0f), Half * Random.FRandRange(0.45f, 0.8f));
		const bool bOffal = Kind == EGoreGibKind::Offal;
		Mesh.AddRingGrid(Rows, Cols,
			[&](int32 R, int32 C)
			{
				const float Phi = PI * R / (Rows - 1);
				const float Theta = 2.0f * PI * C / Cols;
				const float Bump = 1.0f + 0.22f * Lumps.At(Theta) * FMath::Sin(Phi) + 0.12f * FMath::Sin(3.0f * Phi + LumpPhase) * Lumps2.At(Theta + 1.0f);
				return FVector(FMath::Sin(Phi) * FMath::Cos(Theta) * Radii.X, FMath::Sin(Phi) * FMath::Sin(Theta) * Radii.Y, FMath::Cos(Phi) * Radii.Z) * Bump;
			},
			[&](int32 R, int32 C)
			{
				const float Phi = PI * R / (Rows - 1);
				const float Theta = 2.0f * PI * C / Cols;
				const FVector Dir(FMath::Sin(Phi) * FMath::Cos(Theta), FMath::Sin(Phi) * FMath::Sin(Theta), FMath::Cos(Phi));
				const float Noise = Random.FRand();
				if (bOffal)
				{
					return GoreWet(FMath::Lerp(GoreMuscleDark, GoreBlood, 0.4f + 0.4f * Noise), 0.02f);
				}
				// (PC round 3: dark muscle all over vanished into the blood pool; more skin and fat, brighter meat.)
				const float Facing = FVector::DotProduct(Dir, SkinSide);
				if (Facing > 0.3f)
				{
					return GoreWet(FMath::Lerp(Skin, GoreBlood, 0.1f + 0.3f * Noise), 0.6f);  // skin, smeared
				}
				if (Facing > 0.05f)
				{
					return GoreWet(FMath::Lerp(GoreFat, GoreBlood, 0.15f + 0.25f * Noise), 0.35f);  // the fat under it
				}
				return GoreWet(FMath::Lerp(GoreMuscleLight, FLinearColor(0.5f, 0.07f, 0.05f), Noise), 0.25f);  // torn muscle
			});
		break;
	}
	case EGoreGibKind::Bone:
	case EGoreGibKind::Rib:
	{
		// A tube along Z with closed, jagged ends; a rib bends and keeps some meat on it.
		const bool bRib = Kind == EGoreGibKind::Rib;
		constexpr int32 Rows = 10;
		constexpr int32 Cols = 8;
		const float Length = SizeCm;
		const float Radius = bRib ? SizeCm * 0.055f : SizeCm * Random.FRandRange(0.09f, 0.14f);
		const float Bend = bRib ? SizeCm * 0.35f : SizeCm * 0.04f;
		const float JagTop = Random.FRandRange(0.0f, 0.15f) * Length;
		const float JagBottom = Random.FRandRange(0.0f, 0.15f) * Length;
		Mesh.AddRingGrid(Rows, Cols,
			[&](int32 R, int32 C)
			{
				const float Theta = 2.0f * PI * C / Cols;
				// Rows 0 and Rows-1 close the ends to a point (jagged: pushed out unevenly).
				const float T = static_cast<float>(R - 1) / (Rows - 3);  // 0 to 1 over the shaft
				float Z;
				float Rr = Radius * (bRib ? (0.8f + 0.4f * FMath::Abs(FMath::Cos(Theta))) : 1.0f) * (1.0f + 0.15f * Lumps.At(Theta + 3.0f * T));
				if (R == 0)
				{
					Z = Length * 0.5f + JagTop * (0.5f + 0.5f * Lumps2.At(Theta));
					Rr = 0.0f;
				}
				else if (R == Rows - 1)
				{
					Z = -Length * 0.5f - JagBottom * (0.5f + 0.5f * Lumps.At(Theta));
					Rr = 0.0f;
				}
				else
				{
					Z = FMath::Lerp(Length * 0.5f, -Length * 0.5f, T);
				}
				const float U = Z / FMath::Max(Length * 0.5f, 0.1f);
				const float X = Bend * (1.0f - U * U);
				return FVector(X + Rr * FMath::Cos(Theta), Rr * FMath::Sin(Theta), Z);
			},
			[&](int32 R, int32 C)
			{
				const float Noise = Random.FRand();
				if (R == 0 || R == Rows - 1)
				{
					return GoreWet(GoreMarrow, 0.1f);
				}
				if (bRib && (C <= 1 || C >= Cols - 1) && Noise > 0.3f)
				{
					return GoreWet(FMath::Lerp(GoreMuscleDark, GoreMuscleLight, Noise), 0.08f);  // meat left on the rib
				}
				return GoreWet(FMath::Lerp(GoreBone, GoreBlood, 0.15f + 0.45f * Noise * Noise), 0.45f);
			});
		break;
	}
	}

	UProceduralMeshComponent* Chunk = NewObject<UProceduralMeshComponent>(Owner);
	Chunk->bUseAsyncCooking = false;
	Chunk->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Chunk->SetCanEverAffectNavigation(false);
	Chunk->bReceivesDecals = false;
	Chunk->SetCastShadow(true);
	Chunk->CreateMeshSection(0, Mesh.Positions, Mesh.Triangles, Mesh.Normals, Mesh.UVs, Mesh.Colors, TArray<FProcMeshTangent>(), false);
	UMaterialInterface* Flesh = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Rim3D/Generated/Blood/M_Gore.M_Gore"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Flesh)
	{
		Flesh = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Rim3D/Generated/Blood/M_BloodDrop.M_BloodDrop"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	if (Flesh)
	{
		Chunk->SetMaterial(0, Flesh);
	}
	Chunk->SetupAttachment(Parent);
	Chunk->RegisterComponent();
	Chunk->SetRelativeRotation(Random.GetUnitVector().Rotation());
	return Chunk;
}
