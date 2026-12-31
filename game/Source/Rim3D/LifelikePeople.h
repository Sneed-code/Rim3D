#pragma once

#include "CoreMinimal.h"

/**
 * PICTURES ONLY (docs/status/h25p5u-pictures.md): the few names the skin and eye rules need from "Lifelike people", which comes with a later
 * pack. Off by default, so everybody looks as before; the smoke test newgame's phases newgame_close_* switch it. Never merge this file.
 */
inline const FName LifelikeOnParam(TEXT("LifelikeOn"));
inline const FName LifelikeScalpParam(TEXT("SkinScalp"));
inline const FName LifelikeStubbleParam(TEXT("SkinStubble"));
inline const FName LifelikeShadowParam(TEXT("SkinEyeShadow"));
inline const FName LifelikeLipParam(TEXT("SkinLipColour"));
inline const FName LifelikeLinerParam(TEXT("SkinLiner"));
inline const FName LifelikeBlushParam(TEXT("SkinBlush"));
inline const FName LifelikeGlossParam(TEXT("SkinLipGloss"));
inline FString LifelikeSkinSuffix(const FString& Scan) { return TEXT("4K_") + Scan; }

/** The new eyes, lashes, lids, pores and skin rules (cvar Pawns.LifelikeClose, 0 by default). */
bool IsLifelikeCloseOn();
void SetLifelikeCloseOn(bool bOn);
/** Livelier skin on top of that (docs/design/skin-rules.md "Livelier skin"; Pawns.SkinLively, 0 until sneed has judged it in the game). */
bool IsSkinLivelyOn();
inline bool IsLifelikeOn() { return IsLifelikeCloseOn(); }

namespace LifelikePeople
{
	/** A real woman's face (Talia in RealFaces.json) on every plain woman, with the old skin and with the new, while a test asks for it. */
	bool IsTestFaceOn();
	void SetTestFaceOn(bool bOn);
	inline constexpr int32 TestFaceWays = 24;
	extern const float TestFace[TestFaceWays];
	/** Bare lips on skin of this colour (both linear), the amount in the alpha: ownLips in the later pack's FaceLooks.cpp. */
	FLinearColor BareLips(const FLinearColor& Skin);
}
