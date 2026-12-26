#pragma once

#include "CoreMinimal.h"
#include "PawnFaceMocap.h"

#include "ColonySim/FaceLooks.h"
#include "ColonySim/LivingFace.h"
#include "ColonySim/RealFaces.h"

class UTexture;

/**
 * Lifelike people (sneed 2026-12-26: "photo real living things notably people is a key thing id love a universal rule
 * for"; docs/design/photoreal-people.md): faces of real people, a face that is alive at rest, real brow hairs, pores and no
 * bare scalp, for everybody by the same rules. One tick box, live: off is exactly the look before it, on the same people.
 */
inline const TCHAR* const LifelikeVariable = TEXT("Pawns.Lifelike");
/** What the skin material reads (MPC_MH_SkinDetail); the SkinRules commandlet makes it, USkinDetailSubsystem sets it. */
inline const FName LifelikeOnParam(TEXT("LifelikeOn"));
/** The skin's own parameter: how much of the painted hair roots shows (0 on a bald head). */
inline const FName LifelikeScalpParam(TEXT("SkinScalp"));
/** And how much of a shaved beard's shadow (men; the look value "stubble"). */
inline const FName LifelikeStubbleParam(TEXT("SkinStubble"));
/** Lips and makeup (colony::FaceMakeup): two colours with how much of each in the alpha, and three amounts. */
inline const FName LifelikeShadowParam(TEXT("SkinEyeShadow"));
inline const FName LifelikeLipParam(TEXT("SkinLipColour"));
inline const FName LifelikeLinerParam(TEXT("SkinLiner"));
inline const FName LifelikeBlushParam(TEXT("SkinBlush"));
inline const FName LifelikeGlossParam(TEXT("SkinLipGloss"));
/** The 4K skin of another scanned person (the SkinRules commandlet; assets/scan_skin.json "skins"): MI_MH_<Base>_Skin4K_<Name>. */
inline FString LifelikeSkinSuffix(const FString& Scan) { return TEXT("4K_") + Scan; }
/** A hairstyle's lifelike version (tools/makehuman/hair_life.py): GA_<Base>_<Style>Life. */
inline const TCHAR* const LifelikeHairSuffix = TEXT("Life");
/** Brow textures the SkinRules commandlet makes per base, thin to full: T_MH_Brow_<Base>_<0..2>. */
constexpr int32 LifelikeBrowSheets = 3;
inline FString LifelikeBrowName(const FString& Base, int32 Index) { return FString::Printf(TEXT("T_MH_Brow_%s_%d"), *Base, Index); }

bool IsLifelikeOn();
void SetLifelikeOn(bool bOn);

namespace LifelikePeople
{
	/** The rules, read once from the running game's defs; the same as in the code until there is a game. */
	const colony::RealFaceRules& Faces();
	const colony::LivingFaceRules& Rest();
	const colony::FaceLookRules& Looks();
	/** RealFaces.h's realFaceSlider and scalpUnderHair on the running game's defs (0 without one). */
	float Slider(bool bFemale, const TCHAR* Key);
	float Scalp(const char* HairStyle);

	/** The base's brow texture for a person (their own number), or null while it isn't made. */
	UTexture* Brows(const FString& Base, uint32 Person);
	/** The morph of one way real faces differ: Real00. */
	FName RealMorph(int32 Way);

	using FCurves = float[FPawnFaceMocapLibrary::Channels];
	/** One side stronger than the other in whatever the face does. */
	void Uneven(const FPawnFaceMocapLibrary& Library, const colony::LivingFace& Face, FCurves& Curves);
	/** The face's own rest, added under what it does; less of it the more the face does. */
	void AddRest(const FPawnFaceMocapLibrary& Library, const colony::LivingFace& Face, float Amount, FCurves& Curves);
}
