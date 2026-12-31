#include "LifelikePeople.h"

#include "HAL/IConsoleManager.h"

namespace
{
	TAutoConsoleVariable<int32> GPawnLifelikeClose(TEXT("Pawns.LifelikeClose"), 0,
		TEXT("1: plain women have the deep eyes, lashes of single hairs, folded lids and sharp pores (docs/design/eyes.md). Pictures only."), ECVF_Default);
	TAutoConsoleVariable<int32> GPawnSkinLively(TEXT("Pawns.SkinLively"), 0,
		TEXT("1: more shine, deeper pores, more blood and unevenness in the skin up close, shorter lashes (docs/design/skin-rules.md); 0: without. Needs Pawns.LifelikeClose."), ECVF_Default);
	bool bLifelikeTestFace = false;
}

const float LifelikePeople::TestFace[LifelikePeople::TestFaceWays] = {0.0046f, -0.0475f, 0.4331f, 0.7870f, -0.8653f, -0.1796f, 0.5377f, 0.4217f,
	-0.4771f, -0.0896f, 0.0984f, -1.5936f, -1.4385f, 0.1666f, -0.1555f, -0.4218f, 0.1623f, 0.2102f, 0.1697f, -0.0116f, 0.1349f, -0.2269f, -0.1035f, -0.2508f};

bool IsLifelikeCloseOn()
{
	return GPawnLifelikeClose.GetValueOnGameThread() != 0;
}

bool IsSkinLivelyOn()
{
	return IsLifelikeCloseOn() && GPawnSkinLively.GetValueOnGameThread() != 0;
}

void SetLifelikeCloseOn(bool bOn)
{
	GPawnLifelikeClose.AsVariable()->Set(bOn ? 1 : 0, ECVF_SetByCode);
}

bool LifelikePeople::IsTestFaceOn()
{
	return bLifelikeTestFace;
}

void LifelikePeople::SetTestFaceOn(bool bOn)
{
	bLifelikeTestFace = bOn;
}

FLinearColor LifelikePeople::BareLips(const FLinearColor& Skin)
{
	// lipLight and lipTint of FaceLooks.json.
	static const float Lights[5] = {0.03f, 0.09f, 0.22f, 0.42f, 0.62f};
	static const FLinearColor Tints[5] = {{0.94f, 0.68f, 0.90f}, {0.90f, 0.58f, 0.74f}, {0.81f, 0.46f, 0.56f}, {0.74f, 0.39f, 0.48f}, {0.70f, 0.35f, 0.46f}};
	const float Light = 0.3f * Skin.R + 0.59f * Skin.G + 0.11f * Skin.B;
	int32 At = 0;
	while (At < 3 && Lights[At + 1] < Light)
	{
		++At;
	}
	const float Part = FMath::Clamp((Light - Lights[At]) / (Lights[At + 1] - Lights[At]), 0.0f, 1.0f);
	const FLinearColor Tint = FMath::Lerp(Tints[At], Tints[At + 1], Part);
	return FLinearColor(Skin.R * Tint.R, Skin.G * Tint.G, Skin.B * Tint.B, 0.80f);
}
