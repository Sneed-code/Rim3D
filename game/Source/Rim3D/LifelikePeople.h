#pragma once

#include "CoreMinimal.h"
#include "PawnFaceMocap.h"

#include "ColonySim/BrowHairs.h"
#include "ColonySim/FaceLooks.h"
#include "ColonySim/LivingFace.h"
#include "ColonySim/RaceFaces.h"
#include "ColonySim/RealFaces.h"

class UTexture2D;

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

bool IsLifelikeOn();
void SetLifelikeOn(bool bOn);
/** The eyes, lashes, lids and pores up close: on with "Lifelike people" unless a test puts them back to compare (Pawns.LifelikeClose). */
bool IsLifelikeCloseOn();
void SetLifelikeCloseOn(bool bOn);
/** Livelier skin on top of that (docs/design/skin-rules.md "Livelier skin"; Pawns.SkinLively, 0 until sneed has judged it in the game). */
bool IsSkinLivelyOn();

namespace LifelikePeople
{
	/** The rules, read once from the running game's defs; the same as in the code until there is a game. */
	const colony::RealFaceRules& Faces();
	const colony::LivingFaceRules& Rest();
	const colony::FaceLookRules& Looks();
	const colony::BrowRules& BrowShapes();
	/** RealFaces.h's realFaceSlider and scalpUnderHair on the running game's defs (0 without one). */
	float Slider(bool bFemale, const TCHAR* Key);
	float Scalp(const char* HairStyle);
	/** How far a race (RaceArt.h's number, 0 a person) goes along with all this, and what its random ones get on a face slider. */
	const colony::RaceFace& Race(int32 Race);
	float RaceSlider(int32 Race, bool bFemale, const TCHAR* Key);

	/** Eyebrows of this style on the base's brow card, drawn hair by hair the first time (about a hundredth of a second) and shared by
	 *  everybody who has the same; null while there is no game. Hold it in what wears it. */
	UTexture2D* Brows(bool bFemale, const colony::BrowStyle& Style, uint32 Person);
	/** The morph of one way real faces differ: Real00. */
	FName RealMorph(int32 Way);
	/** The morph of one way the two sides of a face differ: UnevenBrow (RaceFaces.h kUnevenNames). */
	FName UnevenMorph(int32 Way);

	using FCurves = float[FPawnFaceMocapLibrary::Channels];
	/** One side stronger than the other in whatever the face does. */
	void Uneven(const FPawnFaceMocapLibrary& Library, const colony::LivingFace& Face, FCurves& Curves);
	/** The face's own rest, added under what it does; less of it the more the face does. */
	void AddRest(const FPawnFaceMocapLibrary& Library, const colony::LivingFace& Face, float Amount, FCurves& Curves);
}
