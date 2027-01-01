// The animal kin drawn on a pawn (docs/design/kin.md): ASimPawnActor::SetKin. The pawn stays the pawn; this turns on the shapes
// its body has for that animal, puts the coat in its own skin's material, and hangs one mesh (ears, teeth, claws, whiskers, tail
// and locks of fur) on its pose.
#include "PawnActor.h"

#include "AnimationRuntime.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

#include "ColonySim/BodyLife.h"
#include "KinArt.h"
#include "KinHead.h"
#include "MakeHumanAnimInstance.h"
#include "PawnExpressions.h"
#include "PawnFaceMocap.h"
#include "MakeHumanArt.h"

namespace
{
	/** A worn mesh reaching this far down (cm above the floor at rest) is a shoe; trousers end above it. */
	constexpr double PawnKinShoeCm = 1.0;

	struct FPawnKinColours
	{
		int32 Kin;
		const TCHAR* Label;
		float Markings;
		FLinearColor Base, Spot, Fill, Light, Mark, Skin, Nose, Eyes, EyesInner, Tip;
	};
	// Natural coats (sRGB, as tools/kin/body.py's COATS): the black panther's spots are there, only just seen, as on a real one.
	const FPawnKinColours PawnKinSets[] = {
		{1, TEXT("Black panther"), 1.0f, {0.139f, 0.117f, 0.099f}, {0.078f, 0.070f, 0.065f}, {0.113f, 0.096f, 0.083f}, {0.160f, 0.145f, 0.129f}, {0.078f, 0.070f, 0.065f}, {0.20f, 0.18f, 0.17f}, {0.25f, 0.20f, 0.19f}, {0.694f, 0.687f, 0.349f}, {0.708f, 0.584f, 0.235f}, {0.160f, 0.143f, 0.128f}},
		{1, TEXT("Leopard"), 1.0f, {0.682f, 0.522f, 0.323f}, {0.134f, 0.106f, 0.089f}, {0.557f, 0.404f, 0.235f}, {0.832f, 0.785f, 0.714f}, {0.134f, 0.106f, 0.089f}, {0.40f, 0.29f, 0.25f}, {0.584f, 0.381f, 0.349f}, {0.735f, 0.665f, 0.349f}, {0.680f, 0.610f, 0.293f}, {0.832f, 0.786f, 0.715f}},
		{1, TEXT("Snow leopard"), 1.0f, {0.682f, 0.660f, 0.620f}, {0.235f, 0.221f, 0.212f}, {0.566f, 0.537f, 0.495f}, {0.866f, 0.849f, 0.822f}, {0.235f, 0.221f, 0.212f}, {0.42f, 0.36f, 0.34f}, {0.506f, 0.381f, 0.366f}, {0.618f, 0.680f, 0.650f}, {0.610f, 0.634f, 0.527f}, {0.865f, 0.849f, 0.821f}},
		{1, TEXT("Cougar"), 0.0f, {0.636f, 0.485f, 0.341f}, {0.584f, 0.437f, 0.293f}, {0.584f, 0.437f, 0.293f}, {0.809f, 0.749f, 0.665f}, {0.248f, 0.190f, 0.151f}, {0.38f, 0.29f, 0.26f}, {0.602f, 0.410f, 0.381f}, {0.680f, 0.610f, 0.366f}, {0.665f, 0.547f, 0.293f}, {0.809f, 0.748f, 0.665f}},
		{2, TEXT("Grey wolf"), 1.0f, {0.404f, 0.375f, 0.336f}, {0.190f, 0.178f, 0.172f}, {0.485f, 0.374f, 0.271f}, {0.709f, 0.681f, 0.631f}, {0.235f, 0.215f, 0.203f}, {0.21f, 0.19f, 0.18f}, {0.12f, 0.12f, 0.12f}, {0.694f, 0.485f, 0.190f}, {0.809f, 0.665f, 0.349f}, {0.708f, 0.680f, 0.630f}},
		{2, TEXT("Black wolf"), 1.0f, {0.160f, 0.145f, 0.137f}, {0.082f, 0.079f, 0.075f}, {0.221f, 0.182f, 0.151f}, {0.304f, 0.285f, 0.266f}, {0.089f, 0.082f, 0.082f}, {0.18f, 0.16f, 0.16f}, {0.10f, 0.10f, 0.10f}, {0.735f, 0.547f, 0.206f}, {0.821f, 0.694f, 0.349f}, {0.304f, 0.285f, 0.267f}},
		{2, TEXT("White wolf"), 0.6f, {0.832f, 0.809f, 0.760f}, {0.665f, 0.628f, 0.566f}, {0.797f, 0.735f, 0.643f}, {0.906f, 0.896f, 0.871f}, {0.681f, 0.636f, 0.576f}, {0.45f, 0.38f, 0.36f}, {0.19f, 0.17f, 0.17f}, {0.680f, 0.537f, 0.272f}, {0.767f, 0.680f, 0.437f}, {0.906f, 0.896f, 0.870f}},
		{2, TEXT("Red wolf"), 1.0f, {0.611f, 0.450f, 0.304f}, {0.248f, 0.198f, 0.160f}, {0.665f, 0.474f, 0.304f}, {0.832f, 0.773f, 0.694f}, {0.293f, 0.221f, 0.184f}, {0.31f, 0.23f, 0.21f}, {0.22f, 0.15f, 0.14f}, {0.665f, 0.443f, 0.168f}, {0.774f, 0.610f, 0.293f}, {0.832f, 0.774f, 0.694f}},
		{3, TEXT("Red fox"), 1.0f, {0.642f, 0.369f, 0.152f}, {0.118f, 0.097f, 0.086f}, {0.701f, 0.443f, 0.215f}, {0.876f, 0.843f, 0.786f}, {0.349f, 0.206f, 0.123f}, {0.218f, 0.185f, 0.176f}, {0.112f, 0.100f, 0.100f}, {0.694f, 0.430f, 0.143f}, {0.786f, 0.584f, 0.235f}, {0.876f, 0.843f, 0.786f}},
		{3, TEXT("Silver fox"), 1.0f, {0.190f, 0.183f, 0.183f}, {0.086f, 0.082f, 0.082f}, {0.424f, 0.420f, 0.420f}, {0.260f, 0.255f, 0.255f}, {0.086f, 0.082f, 0.082f}, {0.185f, 0.171f, 0.171f}, {0.100f, 0.093f, 0.093f}, {0.722f, 0.485f, 0.168f}, {0.798f, 0.634f, 0.272f}, {0.865f, 0.860f, 0.854f}},
		{3, TEXT("Arctic fox"), 0.6f, {0.886f, 0.876f, 0.854f}, {0.809f, 0.786f, 0.755f}, {0.832f, 0.809f, 0.774f}, {0.936f, 0.931f, 0.921f}, {0.735f, 0.701f, 0.658f}, {0.296f, 0.262f, 0.253f}, {0.123f, 0.112f, 0.112f}, {0.584f, 0.396f, 0.183f}, {0.680f, 0.537f, 0.293f}, {0.936f, 0.931f, 0.921f}},
		{3, TEXT("Sand fox"), 1.0f, {0.798f, 0.661f, 0.490f}, {0.618f, 0.473f, 0.323f}, {0.832f, 0.715f, 0.556f}, {0.916f, 0.881f, 0.827f}, {0.556f, 0.410f, 0.272f}, {0.431f, 0.334f, 0.288f}, {0.143f, 0.118f, 0.112f}, {0.537f, 0.332f, 0.143f}, {0.665f, 0.473f, 0.235f}, {0.916f, 0.881f, 0.827f}},
		{4, TEXT("Green lizard"), 1.0f, {0.317f, 0.424f, 0.183f}, {0.123f, 0.176f, 0.093f}, {0.501f, 0.490f, 0.190f}, {0.665f, 0.634f, 0.430f}, {0.123f, 0.143f, 0.106f}, {0.260f, 0.276f, 0.206f}, {0.248f, 0.235f, 0.190f}, {0.774f, 0.537f, 0.183f}, {0.906f, 0.774f, 0.323f}, {0.665f, 0.634f, 0.430f}},
		{4, TEXT("Sand lizard"), 1.0f, {0.646f, 0.522f, 0.373f}, {0.357f, 0.248f, 0.176f}, {0.722f, 0.522f, 0.323f}, {0.832f, 0.767f, 0.658f}, {0.260f, 0.183f, 0.138f}, {0.437f, 0.341f, 0.260f}, {0.381f, 0.293f, 0.235f}, {0.735f, 0.566f, 0.248f}, {0.876f, 0.767f, 0.437f}, {0.832f, 0.767f, 0.658f}},
		{4, TEXT("Black lizard"), 1.0f, {0.115f, 0.120f, 0.138f}, {0.061f, 0.063f, 0.070f}, {0.160f, 0.186f, 0.209f}, {0.293f, 0.285f, 0.276f}, {0.070f, 0.070f, 0.078f}, {0.160f, 0.160f, 0.168f}, {0.152f, 0.143f, 0.143f}, {0.767f, 0.323f, 0.112f}, {0.916f, 0.584f, 0.206f}, {0.293f, 0.285f, 0.276f}},
		{4, TEXT("Rainbow agama"), 1.0f, {0.272f, 0.346f, 0.424f}, {0.123f, 0.156f, 0.227f}, {0.665f, 0.328f, 0.123f}, {0.665f, 0.547f, 0.396f}, {0.112f, 0.133f, 0.183f}, {0.349f, 0.235f, 0.183f}, {0.293f, 0.221f, 0.190f}, {0.680f, 0.610f, 0.349f}, {0.854f, 0.798f, 0.527f}, {0.665f, 0.547f, 0.396f}},
		{4, TEXT("Golden lizard"), 1.0f, {0.556f, 0.396f, 0.196f}, {0.323f, 0.215f, 0.106f}, {0.687f, 0.501f, 0.227f}, {0.735f, 0.614f, 0.403f}, {0.293f, 0.203f, 0.112f}, {0.437f, 0.349f, 0.272f}, {0.349f, 0.272f, 0.206f}, {0.735f, 0.517f, 0.160f}, {0.906f, 0.735f, 0.272f}, {0.735f, 0.614f, 0.403f}},
		{5, TEXT("Emerald python"), 1.0f, {0.138f, 0.328f, 0.152f}, {0.056f, 0.143f, 0.086f}, {0.357f, 0.490f, 0.176f}, {0.556f, 0.618f, 0.349f}, {0.078f, 0.123f, 0.086f}, {0.190f, 0.235f, 0.176f}, {0.152f, 0.176f, 0.143f}, {0.854f, 0.349f, 0.100f}, {0.977f, 0.854f, 0.349f}, {0.556f, 0.618f, 0.349f}},
		{5, TEXT("Copper python"), 1.0f, {0.537f, 0.357f, 0.206f}, {0.272f, 0.152f, 0.093f}, {0.708f, 0.537f, 0.313f}, {0.798f, 0.694f, 0.556f}, {0.206f, 0.118f, 0.078f}, {0.349f, 0.260f, 0.190f}, {0.272f, 0.203f, 0.152f}, {0.708f, 0.449f, 0.152f}, {0.906f, 0.708f, 0.313f}, {0.798f, 0.694f, 0.556f}},
		{5, TEXT("Black mamba"), 1.0f, {0.136f, 0.141f, 0.152f}, {0.070f, 0.072f, 0.080f}, {0.221f, 0.229f, 0.237f}, {0.373f, 0.362f, 0.346f}, {0.061f, 0.061f, 0.070f}, {0.143f, 0.143f, 0.152f}, {0.123f, 0.118f, 0.118f}, {0.584f, 0.593f, 0.527f}, {0.809f, 0.809f, 0.735f}, {0.373f, 0.362f, 0.346f}},
		{5, TEXT("Ivory python"), 1.0f, {0.832f, 0.774f, 0.650f}, {0.809f, 0.610f, 0.304f}, {0.896f, 0.854f, 0.748f}, {0.926f, 0.906f, 0.854f}, {0.748f, 0.547f, 0.293f}, {0.748f, 0.584f, 0.527f}, {0.665f, 0.485f, 0.437f}, {0.767f, 0.313f, 0.221f}, {0.916f, 0.584f, 0.437f}, {0.926f, 0.906f, 0.854f}},
		{5, TEXT("Coral snake"), 1.0f, {0.584f, 0.176f, 0.123f}, {0.112f, 0.100f, 0.106f}, {0.809f, 0.680f, 0.349f}, {0.798f, 0.665f, 0.527f}, {0.100f, 0.086f, 0.086f}, {0.272f, 0.152f, 0.133f}, {0.190f, 0.123f, 0.112f}, {0.798f, 0.547f, 0.152f}, {0.931f, 0.774f, 0.313f}, {0.798f, 0.665f, 0.527f}},
		{5, TEXT("Blue viper"), 1.0f, {0.160f, 0.357f, 0.443f}, {0.070f, 0.143f, 0.227f}, {0.304f, 0.522f, 0.522f}, {0.650f, 0.694f, 0.665f}, {0.070f, 0.112f, 0.176f}, {0.160f, 0.221f, 0.253f}, {0.133f, 0.160f, 0.183f}, {0.798f, 0.634f, 0.221f}, {0.945f, 0.865f, 0.485f}, {0.650f, 0.694f, 0.665f}},
		{4, TEXT("Bronze lizard"), 1.0f, {0.512f, 0.389f, 0.221f}, {0.341f, 0.243f, 0.133f}, {0.610f, 0.467f, 0.253f}, {0.735f, 0.614f, 0.403f}, {0.293f, 0.203f, 0.112f}, {0.437f, 0.349f, 0.272f}, {0.349f, 0.272f, 0.206f}, {0.735f, 0.517f, 0.160f}, {0.906f, 0.735f, 0.272f}, {0.735f, 0.614f, 0.403f}},
	};
	// Skin of the kin's own, whatever the coat over it: dark grey, black, brown, pinkish (sRGB).
	const FLinearColor PawnKinSkins[] = {{0.25f, 0.24f, 0.24f}, {0.13f, 0.12f, 0.12f}, {0.38f, 0.27f, 0.22f}, {0.66f, 0.49f, 0.46f}};

	const FPawnKinColours* PawnKinSet(int32 Kin, int32 Index)
	{
		const int32 Count = KinColouringCount(Kin);
		const int32 Own = Kin > 0 && Kin < KinCount ? KinLike(Kin) : Kin;
		int32 Left = Count > 0 ? ((Index % Count) + Count) % Count : 0;
		for (const FPawnKinColours& Set : PawnKinSets)
		{
			if (Set.Kin == Own && Left-- == 0)
			{
				return &Set;
			}
		}
		return nullptr;
	}

	/** The largest eyes are this much larger (mh_kin_faces.py: EyeSize, and each kin's share of it). */
	constexpr float PawnKinEyeGrowth = 0.16f;
	constexpr float PawnKinEyeShares[] = {0.0f, 1.0f, 1.0f, 1.0f, 0.7f, 1.0f, 0.6f};
	static_assert(UE_ARRAY_COUNT(PawnKinEyeShares) == KinCount);

	/** The body's shape for one slider of a kin's face, None for a slider that has none. */
	FName PawnKinShape(int32 Kin, int32 Slider)
	{
		constexpr int32 Sliders = static_cast<int32>(UE_ARRAY_COUNT(KinSliders));
		static const TArray<FName> Names = []
		{
			TArray<FName> Made;
			for (int32 K = 0; K < KinCount; ++K)
			{
				for (const FKinSlider& Part : KinSliders)
				{
					Made.Add(!Part.Shape || K == 0 ? FName() : Part.bEars ? FName(*FString::Printf(TEXT("Kin%s"), Part.Shape)) : FName(*FString::Printf(TEXT("Kin%sLook%s"), Kins[K].Name, Part.Shape)));
				}
			}
			return Made;
		}();
		return Names[Kin * Sliders + Slider];
	}

	FLinearColor PawnKinLinear(const FLinearColor& Seen)
	{
		return FLinearColor::FromSRGBColor(Seen.ToFColor(false));
	}

	template <typename T>
	T* PawnKinAsset(const FString& Name)
	{
		return LoadObject<T>(nullptr, *MakeHumanAssetPath(KinFolder, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
}

int32 KinColouringCount(int32 Kin)
{
	int32 Count = 0;
	const int32 Own = Kin > 0 && Kin < KinCount ? KinLike(Kin) : Kin;
	for (const FPawnKinColours& Set : PawnKinSets)
	{
		Count += Set.Kin == Own ? 1 : 0;
	}
	return Count;
}

const TCHAR* KinColouringLabel(int32 Kin, int32 Index)
{
	const FPawnKinColours* Set = PawnKinSet(Kin, Index);
	return Set ? Set->Label : TEXT("");
}

FKinLook KinColouring(int32 Kin, int32 Index)
{
	FKinLook Look;
	if (const FPawnKinColours* Set = PawnKinSet(Kin, Index))
	{
		Look.Kin = Kin;
		Look.Markings = Set->Markings;
		Look.Base = Set->Base;
		Look.Spot = Set->Spot;
		Look.Fill = Set->Fill;
		Look.Light = Set->Light;
		Look.Mark = Set->Mark;
		Look.Skin = Set->Skin;
		if (Kins[Kin].bPersonFace)
		{
			// Lips and lids like a person's: the coat's warm colour, redder and softer (tools/kin/body.py has the same rule).
			const FLinearColor Warm = PawnKinLinear(Set->Fill);
			const FColor Lips = FLinearColor(Warm.R * 0.82f, Warm.G * 0.68f, Warm.B * 1.35f).ToFColor(true);
			Look.Skin = FLinearColor(Lips.R / 255.0f, Lips.G / 255.0f, Lips.B / 255.0f);
		}
		Look.Nose = Set->Nose;
		Look.Eyes = Set->Eyes;
		Look.EyesInner = Set->EyesInner;
		Look.Tip = Set->Tip;
	}
	return Look;
}

FKinLook KinRandomLook(int32 Kin, int32 Seed)
{
	FRandomStream R(static_cast<int32>(HashCombine(GetTypeHash(Seed), 0x6b1eu)));
	FKinLook Look = KinColouring(Kin, R.RandRange(0, FMath::Max(KinColouringCount(Kin), 1) - 1));
	const float Shade = R.FRandRange(0.88f, 1.10f);
	const float Warm = R.FRandRange(-0.03f, 0.03f);
	const auto Vary = [Shade, Warm](FLinearColor& C)
	{
		C = FLinearColor(FMath::Clamp(C.R * Shade * (1.0f + Warm), 0.0f, 1.0f), FMath::Clamp(C.G * Shade, 0.0f, 1.0f), FMath::Clamp(C.B * Shade * (1.0f - Warm), 0.0f, 1.0f));
	};
	Vary(Look.Base);
	Vary(Look.Fill);
	Vary(Look.Light);
	if (!Kins[Look.Kin].bScales && R.FRand() < 0.5f)
	{
		Look.Skin = PawnKinSkins[R.RandRange(0, static_cast<int32>(UE_ARRAY_COUNT(PawnKinSkins)) - 1)];
	}
	Look.Markings *= R.FRandRange(0.8f, 1.0f);
	Look.Pale = R.FRandRange(0.7f, 1.0f);
	Look.Dark = R.FRandRange(0.6f, 1.0f);
	Look.Tufts = R.FRandRange(0.7f, 1.3f);
	KinRollFace(Look, Seed);
	return Look;
}

FKinLook KinWithFace(FKinLook Coat, const FKinLook& Face)
{
	for (const FKinSlider& Slider : KinSliders)
	{
		if (Slider.Shape)
		{
			Coat.*Slider.Value = Face.*Slider.Value;
		}
	}
	return Coat;
}

void KinRollFace(FKinLook& Look, int32 Seed)
{
	FRandomStream R(static_cast<int32>(HashCombine(GetTypeHash(Seed), 0x66616365u)));
	for (const FKinSlider& Slider : KinSliders)
	{
		if (Slider.Shape)
		{
			// Two dice, drawn out a little from the middle: under fur a small difference is not seen. It never leaves the slider.
			const float One = R.FRand();
			const float Both = One + R.FRand() - 1.0f;
			Look.*Slider.Value = FMath::Sign(Both) * FMath::Pow(FMath::Abs(Both), 0.7f);
		}
	}
}

FName KinFaceUnit(int32 Kin, FName Morph)
{
	if (Kin <= 0 || Kin >= KinCount)
	{
		return NAME_None;
	}
	static TMap<FName, FName> Units[KinCount];
	if (const FName* Found = Units[Kin].Find(Morph))
	{
		return *Found;
	}
	FString Unit = Morph.ToString();
	const FName Made = Unit.RemoveFromStart(TEXT("Face_AK_")) ? FName(*FString::Printf(TEXT("Kin%s_%s"), Kins[Kin].Name, *Unit)) : FName();
	return Units[Kin].Add(Morph, Made);
}

float KinLidReach(const FKinLook& Look, float HeadWeight, FName Morph)
{
	if (Look.Kin <= 0 || Look.Kin >= KinCount || Look.EyeSize == 0.0f)
	{
		return 1.0f;
	}
	static TMap<FName, bool> Lids;
	const bool* Known = Lids.Find(Morph);
	if (!Known)
	{
		const FString Name = Morph.ToString();
		Known = &Lids.Add(Morph, Name.Contains(TEXT("_eyeBlink")) || Name.Contains(TEXT("_eyeSquint")) || Name.Contains(TEXT("_eyeWide")));
	}
	return *Known ? 1.0f + PawnKinEyeGrowth * PawnKinEyeShares[Look.Kin] * Look.EyeSize * HeadWeight : 1.0f;
}

bool KinIsCat(int32 Kin)
{
	return Kin > 0 && Kin < KinCount && FCString::Stricmp(Kins[Kin].Name, TEXT("Panther")) == 0;
}

namespace
{
	/** One of BodyLife's rules for a made face, fed from the curves of both sides. */
	float PawnKinForFace(const float* Curves, float (*Rule)(float, float, float, float, float, float))
	{
		const FPawnFaceMocapLibrary& Library = FPawnFaceMocapLibrary::Get();
		const auto Both = [&Library, Curves](const TCHAR* Left, const TCHAR* Right)
		{
			const int32 L = Library.ChannelIndex(Left);
			const int32 R = Library.ChannelIndex(Right);
			return L == INDEX_NONE || R == INDEX_NONE ? 0.0f : FMath::Clamp(0.5f * (Curves[L] + Curves[R]), 0.0f, 1.0f);
		};
		return Rule(Both(TEXT("browDownLeft"), TEXT("browDownRight")), Both(TEXT("browOuterUpLeft"), TEXT("browOuterUpRight")),
			Both(TEXT("mouthFrownLeft"), TEXT("mouthFrownRight")), Both(TEXT("noseSneerLeft"), TEXT("noseSneerRight")), Both(TEXT("eyeWideLeft"), TEXT("eyeWideRight")),
			Both(TEXT("mouthStretchLeft"), TEXT("mouthStretchRight")));
	}
}

float KinEarsForFace(const float* Curves)
{
	return PawnKinForFace(Curves, &colony::animalEarsFor);
}

float KinFrillForFace(const float* Curves)
{
	return PawnKinForFace(Curves, &colony::animalFrillFor);
}

void KinAddFace(int32 Kin, float HeadWeight, TMap<FName, float>& Weights)
{
	if (Kin <= 0)
	{
		return;
	}
	TArray<TPair<FName, float>, TInlineAllocator<64>> More;
	for (const TPair<FName, float>& Weight : Weights)
	{
		if (const FName Unit = KinFaceUnit(Kin, Weight.Key); !Unit.IsNone())
		{
			// Held where the pawn's own shape is held: past it the head would get more of the one than of the other.
			More.Emplace(Unit, FMath::Clamp(Weight.Value, 0.0f, FPawnFaceMocapLibrary::Get().Ceiling(Weight.Key)) * HeadWeight);
		}
	}
	for (const TPair<FName, float>& Weight : More)
	{
		Weights.Add(Weight.Key, Weight.Value);
	}
}

TArray<FString> ASimPawnActor::MissingFeelings() const
{
	TArray<FString> Missing;
	const USkeletalMesh* const Shown = MakeHumanMesh ? MakeHumanMesh->GetSkeletalMeshAsset() : nullptr;
	if (!Shown)
	{
		Missing.Add(TEXT("a body with a face"));
		return Missing;
	}
	for (int32 I = 0; I < colony::kLookFeels; ++I)
	{
		const colony::LookFeel Feel = static_cast<colony::LookFeel>(I);
		const TArrayView<const FPawnArkitWeight> Curves = PawnFeelCurves(Feel);
		int32 Own = 0;
		for (const FPawnArkitWeight& Curve : Curves)
		{
			const FName Shape(*FString::Printf(TEXT("Face_AK_%s"), Curve.Curve));
			if (!Shown->FindMorphTarget(Shape))
			{
				Missing.AddUnique(Shape.ToString());
			}
			const FName Unit = Kin.Kin > 0 ? KinFaceUnit(Kin.Kin, Shape) : NAME_None;
			Own += !Unit.IsNone() && Shown->FindMorphTarget(Unit) ? 1 : 0;
		}
		// An animal's head leaves out what would hardly move it, so half of them will do.
		if (Curves.Num() == 0 || (Kin.Kin > 0 && Own * 2 < Curves.Num()))
		{
			Missing.Add(FString::Printf(TEXT("%s (%d of %d)"), UTF8_TO_TCHAR(colony::lookFeelName(Feel)), Own, Curves.Num()));
		}
	}
	return Missing;
}

float ASimPawnActor::GetMuzzleReach() const
{
	if (Kin.Kin <= 0 || Kins[Kin.Kin].bPersonFace)
	{
		return 0.0f;
	}
	const float Muzzle = (Looks.MakeHuman.Contains(TEXT("Female")) ? KinMuzzleCmWoman : KinMuzzleCmMan) * KinHeadWeight;
	return (Muzzle + (KinHeadSize(Kin.Kin) - 1.0f) * KinHeadWeight * (KinNoseCm + Muzzle)) * GetBodyScale();
}

void ASimPawnActor::DestroyKin()
{
	if (KinParts)
	{
		KinParts->DestroyComponent();
		KinParts = nullptr;
	}
	KinSkins.Reset();
}

void ASimPawnActor::SetKin(const FKinLook& Look, int32 EarCover)
{
	const USkeletalMesh* BodyMesh = MakeHumanMesh ? MakeHumanMesh->GetSkeletalMeshAsset() : nullptr;
	if (!BodyMesh)
	{
		return;
	}
	KinEarCover = EarCover;
	const FString Base = Looks.MakeHuman;
	// The skin's own instances: another skin (2K or 4K) has not got the coat yet.
	TArray<UMaterialInstanceDynamic*, TInlineAllocator<4>> Skins;
	for (int32 I = 0; I < MakeHumanMesh->GetNumMaterials(); ++I)
	{
		UMaterialInstanceDynamic* Dynamic = Cast<UMaterialInstanceDynamic>(MakeHumanMesh->GetMaterial(I));
		if (Dynamic && Dynamic->Parent && Dynamic->Parent->GetName().StartsWith(MakeHumanSkinName(Base)))
		{
			Skins.Add(Dynamic);
		}
	}
	bool bSameSkins = Skins.Num() == KinSkins.Num();
	for (int32 I = 0; I < Skins.Num() && bSameSkins; ++I)
	{
		bSameSkins = KinSkins[I].Get() == Skins[I];
	}
	if (Kin == Look && KinBody.Get() == BodyMesh && bSameSkins)
	{
		UpdateKinCover();
		return;
	}
	const bool bRemake = Look.Kin != Kin.Kin || KinBody.Get() != BodyMesh;
	const int32 Before = Kin.Kin;
	Kin = Look;
	Kin.Kin = FMath::Clamp(Kin.Kin, 0, KinCount - 1);
	KinBody = BodyMesh;
	if (bRemake)
	{
		DestroyKin();
		if (Before > 0)
		{
			MakeHumanMesh->SetMorphTarget(*FString::Printf(TEXT("Kin%sHead"), Kins[Before].Name), 0.0f, false);
			MakeHumanMesh->SetMorphTarget(*FString::Printf(TEXT("Kin%sBody"), Kins[Before].Name), 0.0f, false);
			MakeHumanMesh->SetMorphTarget(*KinPawMorph(Before, TEXT("Hands")), 0.0f, false);
			MakeHumanMesh->SetMorphTarget(*KinPawMorph(Before, TEXT("Feet")), 0.0f, false);
			for (int32 I = 0; I < static_cast<int32>(UE_ARRAY_COUNT(KinSliders)); ++I)
			{
				if (const FName Shape = PawnKinShape(Before, I); !Shape.IsNone())
				{
					MakeHumanMesh->SetMorphTarget(Shape, 0.0f, false);
				}
			}
		}
	}
	const FKinKind& Kind = Kins[Kin.Kin];
	if (Kin.Kin > 0 && bRemake)
	{
		USkeletalMesh* Mesh = PawnKinAsset<USkeletalMesh>(KinPartsName(Kin.Kin, Base));
		if (!Mesh)
		{
			UE_LOG(LogTemp, Warning, TEXT("Kin: no %s (the kin-parts and kin-art steps)"), *KinPartsName(Kin.Kin, Base));
		}
		else
		{
			KinParts = NewObject<USkeletalMeshComponent>(this);
			KinParts->SetSkeletalMeshAsset(Mesh);
			KinParts->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			KinParts->SetCanEverAffectNavigation(false);
			KinParts->bReceivesDecals = false;
			KinParts->SetupAttachment(MakeHumanMesh);
			KinParts->RegisterComponent();
			KinParts->SetLeaderPoseComponent(MakeHumanMesh);
			for (int32 I = 0; I < KinParts->GetNumMaterials(); ++I)
			{
				KinParts->CreateDynamicMaterialInstance(I);
			}
		}
	}
	// The colours, on the skin and on the parts alike.
	const auto Colour = [this, &Kind](UMaterialInstanceDynamic& Material)
	{
		Material.SetScalarParameterValue(TEXT("KinOn"), Kin.Kin > 0 ? 1.0f : 0.0f);
		if (Kin.Kin <= 0)
		{
			return;
		}
		Material.SetScalarParameterValue(TEXT("KinGuardHairs"), Kind.bGuardHairs ? 1.0f : 0.0f);
		Material.SetScalarParameterValue(TEXT("KinScales"), !Kind.bScales ? 0.0f : (Kin.Kin == KinSerpentrix ? 2.0f : 1.0f));
		Material.SetScalarParameterValue(TEXT("KinTufts"), Kin.Tufts);
		Material.SetVectorParameterValue(TEXT("KinAmount"), FLinearColor(Kin.Markings, Kin.Pale, Kin.Dark));
		for (const FKinColour& Part : KinColours)
		{
			Material.SetVectorParameterValue(Part.Parameter, PawnKinLinear(Kin.*Part.Value));
		}
	};
	KinSkins.Reset();
	for (UMaterialInstanceDynamic* Skin : Skins)
	{
		KinSkins.Add(Skin);
		Colour(*Skin);
		if (Kin.Kin > 0)
		{
			Skin->SetTextureParameterValue(TEXT("KinCoat"), PawnKinAsset<UTexture>(KinCoatName(Kin.Kin)));
			Skin->SetTextureParameterValue(TEXT("KinFur"), PawnKinAsset<UTexture>(KinFurMapName(Kin.Kin, Base)));
			Skin->SetTextureParameterValue(TEXT("KinHairs"), PawnKinAsset<UTexture>(Kind.bScales ? KinScalesName(Kin.Kin, Base) : FString(KinHairsName)));
		}
	}
	for (int32 I = 0; KinParts && I < KinParts->GetNumMaterials(); ++I)
	{
		if (UMaterialInstanceDynamic* Part = Cast<UMaterialInstanceDynamic>(KinParts->GetMaterial(I)))
		{
			Colour(*Part);
			if (UTexture* Tile = PawnKinAsset<UTexture>(Kind.bScales ? KinScaleTileName : KinHairsName))
			{
				Part->SetTextureParameterValue(TEXT("Hairs"), Tile);
			}
			// The locks under clothes go with the skin they grow from: the same sheet says which.
			UTexture* Worn = nullptr;
			if (!Skins.IsEmpty() && Skins[0]->GetTextureParameterValue(TEXT("GarmentCover"), Worn) && Worn)
			{
				Part->SetTextureParameterValue(TEXT("GarmentCover"), Worn);
			}
		}
	}
	UpdateKinCover();
	SetMakeHumanCoverBits(BodyCoverBits);  // the new parts take them too
	GarmentMorphHash = 0;                  // and the body's build
	SyncGarmentMorphs();
}

void ASimPawnActor::UpdateKinCover()
{
	const USkeletalMesh* BodyMesh = MakeHumanMesh ? MakeHumanMesh->GetSkeletalMeshAsset() : nullptr;
	if (!BodyMesh || (Kin.Kin <= 0 && !bKinShaped))
	{
		return;
	}
	// Gloves and shoes are made on the pawn's own hands and feet, so those stay the pawn's under them. What a piece covers is
	// measured from its mesh at rest: nothing to say in its def.
	bool bHands = bSuitDrawn;
	bool bFeet = bSuitDrawn;
	const FReferenceSkeleton& Ref = BodyMesh->GetRefSkeleton();
	const int32 Knuckle = Ref.FindBoneIndex(TEXT("middle_01_l"));
	const double Reach = Knuckle != INDEX_NONE ? FMath::Abs(FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, Knuckle).GetLocation().X) : 1.0e6;
	for (const TObjectPtr<UMeshComponent>& Worn : WornMeshes)
	{
		const USkeletalMeshComponent* Skinned = Cast<USkeletalMeshComponent>(Worn.Get());
		if (const USkeletalMesh* Mesh = Skinned ? Skinned->GetSkeletalMeshAsset() : nullptr)
		{
			const FBox Box = Mesh->GetImportedBounds().GetBox();
			bHands |= FMath::Max(Box.Max.X, -Box.Min.X) > Reach;
			bFeet |= Box.Min.Z < PawnKinShoeCm;
		}
	}
	const bool bOn = Kin.Kin > 0;
	// A closed helmet is made for the pawn's own head: under it the head is the pawn's.
	const bool bHead = KinEarCover < 2 && !(bSuitDrawn && bHeadwearDrawn);
	const float Head = bOn && bHead ? Kin.Muzzle : 0.0f;
	if (bOn)
	{
		MakeHumanMesh->SetMorphTarget(*FString::Printf(TEXT("Kin%sHead"), Kins[Kin.Kin].Name), Head, false);
		// Its own shoulders, chest, wrists and ankles; clothes follow it as they follow every shape of the body.
		MakeHumanMesh->SetMorphTarget(*FString::Printf(TEXT("Kin%sBody"), Kins[Kin.Kin].Name), bSuitDrawn ? 0.0f : 1.0f, false);
	}
	MakeHumanMesh->SetMorphTarget(*KinPawMorph(Kin.Kin, TEXT("Hands")), bOn && !bHands ? 1.0f : 0.0f, false);
	MakeHumanMesh->SetMorphTarget(*KinPawMorph(Kin.Kin, TEXT("Feet")), bOn && !bFeet ? 1.0f : 0.0f, false);
	// The parts' own shapes, which the body doesn't have: set on the body, whatever follows its shape copies them.
	MakeHumanMesh->SetMorphTarget(TEXT("KinSofter"), bOn ? 1.0f - Kin.Muzzle : 0.0f, false);
	MakeHumanMesh->SetMorphTarget(TEXT("KinEarsFlat"), bOn && (KinEarCover == 1 || bHeadwearDrawn) ? 1.0f : 0.0f, false);
	// The face of its own, as far as the animal's head is on. Ears laid flat under a hat are all alike: they have to fit under it.
	const bool bEarsFree = bHead && KinEarCover == 0 && !bHeadwearDrawn;
	for (int32 I = 0; bOn && I < static_cast<int32>(UE_ARRAY_COUNT(KinSliders)); ++I)
	{
		if (const FName Shape = PawnKinShape(Kin.Kin, I); !Shape.IsNone())
		{
			const FKinSlider& Slider = KinSliders[I];
			MakeHumanMesh->SetMorphTarget(Shape, Kin.*Slider.Value * (Slider.bEars ? (bEarsFree && KinSliderShows(Kin.Kin, Slider) ? 1.0f : 0.0f) : Head), false);
		}
	}
	bKinShaped = bOn;
	KinHeadWeight = Head;
	// As big as the head is the animal's: a softer one is nearer the pawn's own size, under a closed helmet it is that.
	if (UMakeHumanAnimInstance* Anim = Cast<UMakeHumanAnimInstance>(MakeHumanMesh->GetAnimInstance()))
	{
		Anim->SetHeadSize(1.0f + (KinHeadSize(Kin.Kin) - 1.0f) * Head, 1.0f + (KinNeckSize(Kin.Kin) - 1.0f) * Head);
	}
	for (int32 I = 0; KinParts && I < KinParts->GetNumMaterials(); ++I)
	{
		if (UMaterialInstanceDynamic* Part = Cast<UMaterialInstanceDynamic>(KinParts->GetMaterial(I)))
		{
			// Shown or not, by place: head, tail, hands, feet.
			Part->SetVectorParameterValue(TEXT("KinShow"), FLinearColor(bHead ? 1.0f : 0.0f, bSuitDrawn ? 0.0f : 1.0f, bHands ? 0.0f : 1.0f, bFeet ? 0.0f : 1.0f));
		}
	}
}
