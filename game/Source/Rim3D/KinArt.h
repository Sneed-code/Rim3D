#pragma once

#include "CoreMinimal.h"

// The animal kin (docs/design/kin.md): the pawn's own body, woman or man, with an animal's head, paws, coat, ears and tail. Names
// and settings shared by the art step (Rim3DEditor's KinArt commandlet), the skin material and the game. A new kin is a line in
// Kins, its files from tools/kin and its colourings.

inline const TCHAR* const KinFolder = TEXT("/Game/Rim3D/Generated/Kin");
inline const TCHAR* const KinSolidName = TEXT("M_KinSolid");
inline const TCHAR* const KinFurName = TEXT("M_KinFur");
inline const TCHAR* const KinHairsName = TEXT("T_KinHairs");
inline const TCHAR* const KinStrandsName = TEXT("T_KinStrands");
inline const TCHAR* const KinScaleTileName = TEXT("T_KinScales");
inline const TCHAR* const KinWebName = TEXT("T_KinWeb");  // a frill's thin skin: R veins, G height, B how thick (tools/kin/frill.py)

/** The kinds there are; the number is what a pawn's look text holds ("kin=1"), so the order never changes. */
struct FKinKind
{
	const TCHAR* Name;   // in asset and morph names: Kin<Name>Head
	const TCHAR* File;   // in the art files' names
	const TCHAR* Label;
	bool bGuardHairs;    // the coat's first mask is how many hairs end dark (a wolf), not drawn spots (a cat)
	float PupilHeight;   // half of it, in parts of the iris
	float PupilWidth;    // by day; the same as the height is round, narrower a slit (a fox)
	float PupilNight;    // its width in the dark
	bool bScales;        // scales instead of fur: a sheet of its own for each body (KinScalesName), no hairs
	int32 Like = 0;      // another face of this earlier kin: it has that one's colourings, hands and feet. 0 a kind of its own
	bool bPersonFace = false;  // the pawn's own face reshaped: no muzzle, some white in the eyes
};
inline constexpr FKinKind Kins[] = {
	{TEXT(""), TEXT(""), TEXT("Human"), false, 0.34f, 0.34f, 0.60f, false},
	{TEXT("Panther"), TEXT("panther"), TEXT("Panther-kin"), false, 0.34f, 0.32f, 0.62f, false},
	{TEXT("Wolf"), TEXT("wolf"), TEXT("Wolf-kin"), true, 0.33f, 0.31f, 0.58f, false},
	{TEXT("Fox"), TEXT("fox"), TEXT("Fox-kin"), true, 0.66f, 0.16f, 0.55f, false},
	{TEXT("Lizard"), TEXT("lizard"), TEXT("Lizard-kin"), true, 0.74f, 0.13f, 0.50f, true},
	{TEXT("Snake"), TEXT("snake"), TEXT("Serpentrix"), true, 0.80f, 0.10f, 0.50f, true},
	{TEXT("Skink"), TEXT("skink"), TEXT("Lizard-kin, human-like face"), true, 0.74f, 0.13f, 0.50f, true, 4, true},
};
inline constexpr int32 KinSerpentrix = 5;  // the one with leather wings
inline constexpr int32 KinLizardFolk = 4;
inline constexpr int32 KinCount = UE_ARRAY_COUNT(Kins);

/** The kin whose colourings, hands and feet this one has. */
inline constexpr int32 KinLike(int32 Kin) { return Kins[Kin].Like > 0 ? Kins[Kin].Like : Kin; }

inline FString KinPartsName(int32 Kin, const FString& Base) { return FString::Printf(TEXT("SK_Kin%s_%s"), Kins[Kin].Name, *Base); }
inline FString KinCoatName(int32 Kin) { return FString::Printf(TEXT("T_Kin%sCoat"), Kins[Kin].Name); }
inline FString KinFurMapName(int32 Kin, const FString& Base) { return FString::Printf(TEXT("T_Kin%sFur_%s"), Kins[Kin].Name, *Base); }
/** The body's shape for a kin's hands or feet ("Hands", "Feet"): one pair for all furred kin, their own for those with scales. */
inline FString KinPawMorph(int32 Kin, const TCHAR* Part) { return Kins[Kin].bScales ? FString::Printf(TEXT("Kin%s%s"), Kins[KinLike(Kin)].Name, Part) : FString::Printf(TEXT("Kin%s"), Part); }
/** Every scale of one body (R its own number, G its height, B its light), for a kin with scales. */
inline FString KinScalesName(int32 Kin, const FString& Base) { return FString::Printf(TEXT("T_Kin%sScales_%s"), Kins[Kin].Name, *Base); }

/** A kin's own settings, on top of the pawn's (colours as seen, sRGB). */
struct FKinLook
{
	int32 Kin = 0;             // 0 a human; else Kins
	float Muzzle = 1.0f;       // how much of the animal's head: 1 as made, less nearer the pawn's own
	float Markings = 1.0f;     // the spots or dark hairs: 0 a plain coat .. 1
	float Pale = 1.0f;         // the pale throat, belly and cheeks
	float Dark = 1.0f;         // the dark marks of the face and back
	float Tufts = 1.0f;        // how uneven the coat is
	FLinearColor Base = FLinearColor(0.68f, 0.52f, 0.32f);
	FLinearColor Spot = FLinearColor(0.13f, 0.11f, 0.09f);
	FLinearColor Fill = FLinearColor(0.56f, 0.40f, 0.23f);  // inside a cat's rosettes, a wolf's or fox's lighter patches
	FLinearColor Light = FLinearColor(0.83f, 0.78f, 0.71f);
	FLinearColor Mark = FLinearColor(0.13f, 0.11f, 0.09f);
	FLinearColor Skin = FLinearColor(0.35f, 0.26f, 0.22f);  // the kin's own skin, wherever it is bare
	FLinearColor Nose = FLinearColor(0.58f, 0.38f, 0.35f);
	FLinearColor Eyes = FLinearColor(0.80f, 0.70f, 0.20f);       // the iris towards its rim
	FLinearColor EyesInner = FLinearColor(0.71f, 0.58f, 0.24f);  // and next to the pupil
	FLinearColor Tip = FLinearColor(0.88f, 0.85f, 0.79f);        // the end of a fox's tail
	// What tells two of one kin apart, -1 to 1 each, 0 the head as made (KinSliders' Shape).
	float EyeSize = 0.0f;
	float EyeSpacing = 0.0f;
	float EyeTilt = 0.0f;
	float Brow = 0.0f;
	float BrowRidge = 0.0f;
	float MuzzleLength = 0.0f;
	float MuzzleWidth = 0.0f;
	float MuzzleDepth = 0.0f;
	float Bridge = 0.0f;
	float NoseSize = 0.0f;
	float Cheeks = 0.0f;
	float Jaw = 0.0f;
	float Chin = 0.0f;
	float MouthCorners = 0.0f;
	float EarSize = 0.0f;
	float EarSpread = 0.0f;

	bool operator==(const FKinLook&) const = default;
};

/** The settings by name: one table for the look text (CreatorPeople::FLook), both character screens and the randomizer. */
struct FKinSlider
{
	const TCHAR* Key;
	const TCHAR* Label;
	float Min;
	float Max;
	float FKinLook::* Value;
	const TCHAR* Shape = nullptr;  // a slider of the face: the body's shape Kin<Name>Look<Shape> (tools/makehuman/mh_kin_faces.py)
	bool bEars = false;            // of the furred kin's ears: the parts' own shape Kin<Shape> (tools/kin/build_parts.py)
};
struct FKinColour
{
	const TCHAR* Key;        // + R, G, B in the look text
	const TCHAR* Label;
	const TCHAR* Parameter;  // of the skin's and the parts' materials
	FLinearColor FKinLook::* Value;
};
inline constexpr FKinSlider KinSliders[] = {
	{TEXT("kinMuzzle"), TEXT("Head: softer to full animal"), 0.7f, 1.0f, &FKinLook::Muzzle},
	{TEXT("kinMarkings"), TEXT("Markings"), 0.0f, 1.0f, &FKinLook::Markings},
	{TEXT("kinPale"), TEXT("Pale throat and belly"), 0.0f, 1.0f, &FKinLook::Pale},
	{TEXT("kinDark"), TEXT("Dark face marks"), 0.0f, 1.0f, &FKinLook::Dark},
	{TEXT("kinTufts"), TEXT("Sleek to tufted"), 0.0f, 1.5f, &FKinLook::Tufts},
	{TEXT("kinEyeSize"), TEXT("Eyes: small to large"), -1.0f, 1.0f, &FKinLook::EyeSize, TEXT("EyeSize")},
	{TEXT("kinEyeSpacing"), TEXT("Eyes: close to wide set"), -1.0f, 1.0f, &FKinLook::EyeSpacing, TEXT("EyeSpacing")},
	{TEXT("kinEyeTilt"), TEXT("Eyes: outer corners down to up"), -1.0f, 1.0f, &FKinLook::EyeTilt, TEXT("EyeTilt")},
	{TEXT("kinBrow"), TEXT("Brows: low to high"), -1.0f, 1.0f, &FKinLook::Brow, TEXT("Brow")},
	{TEXT("kinBrowRidge"), TEXT("Brow ridge: smooth to heavy"), -1.0f, 1.0f, &FKinLook::BrowRidge, TEXT("BrowRidge")},
	{TEXT("kinMuzzleLength"), TEXT("Muzzle: short to long"), -1.0f, 1.0f, &FKinLook::MuzzleLength, TEXT("MuzzleLength")},
	{TEXT("kinMuzzleWidth"), TEXT("Muzzle: narrow to broad"), -1.0f, 1.0f, &FKinLook::MuzzleWidth, TEXT("MuzzleWidth")},
	{TEXT("kinMuzzleDepth"), TEXT("Muzzle: slim to deep"), -1.0f, 1.0f, &FKinLook::MuzzleDepth, TEXT("MuzzleDepth")},
	{TEXT("kinBridge"), TEXT("Bridge of the nose: dished to arched"), -1.0f, 1.0f, &FKinLook::Bridge, TEXT("Bridge")},
	{TEXT("kinNoseSize"), TEXT("Nose: small to large"), -1.0f, 1.0f, &FKinLook::NoseSize, TEXT("Nose")},
	{TEXT("kinCheeks"), TEXT("Cheeks: hollow to full"), -1.0f, 1.0f, &FKinLook::Cheeks, TEXT("Cheeks")},
	{TEXT("kinJaw"), TEXT("Jaw: narrow to broad"), -1.0f, 1.0f, &FKinLook::Jaw, TEXT("Jaw")},
	{TEXT("kinChin"), TEXT("Chin: weak to strong"), -1.0f, 1.0f, &FKinLook::Chin, TEXT("Chin")},
	{TEXT("kinMouthCorners"), TEXT("Corners of the mouth: down to up"), -1.0f, 1.0f, &FKinLook::MouthCorners, TEXT("MouthCorners")},
	{TEXT("kinEarSize"), TEXT("Ears: small to large"), -1.0f, 1.0f, &FKinLook::EarSize, TEXT("EarSize"), true},
	{TEXT("kinEarSpread"), TEXT("Ears: upright to spread"), -1.0f, 1.0f, &FKinLook::EarSpread, TEXT("EarSpread"), true},
};
/** Whether a kin has what this slider changes: scaled kin have no ears. */
inline constexpr bool KinSliderShows(int32 Kin, const FKinSlider& Slider) { return !Slider.bEars || !Kins[Kin].bScales; }
inline constexpr FKinColour KinColours[] = {
	{TEXT("kinBase"), TEXT("Coat"), TEXT("KinBase"), &FKinLook::Base},
	{TEXT("kinSpot"), TEXT("Spots or dark hairs"), TEXT("KinSpot"), &FKinLook::Spot},
	{TEXT("kinFill"), TEXT("Second colour"), TEXT("KinFill"), &FKinLook::Fill},
	{TEXT("kinLight"), TEXT("Throat and belly"), TEXT("KinLight"), &FKinLook::Light},
	{TEXT("kinMark"), TEXT("Face marks"), TEXT("KinMark"), &FKinLook::Mark},
	{TEXT("kinSkin"), TEXT("Bare skin"), TEXT("KinSkin"), &FKinLook::Skin},
	{TEXT("kinNose"), TEXT("Nose"), TEXT("KinNose"), &FKinLook::Nose},
	{TEXT("kinEyes"), TEXT("Eyes"), TEXT("KinEyes"), &FKinLook::Eyes},
	{TEXT("kinEyesInner"), TEXT("Eyes next to the pupil"), TEXT("KinEyesInner"), &FKinLook::EyesInner},
	{TEXT("kinTip"), TEXT("Tail tip (fox)"), TEXT("KinTip"), &FKinLook::Tip},
};

/** The natural colourings of a kin, by number (wraps round), and what they are called. */
RIM3D_API FKinLook KinColouring(int32 Kin, int32 Index);
RIM3D_API int32 KinColouringCount(int32 Kin);
RIM3D_API const TCHAR* KinColouringLabel(int32 Kin, int32 Index);
/** The same coat on this face: a colouring picked for somebody changes no slider of the head. */
RIM3D_API FKinLook KinWithFace(FKinLook Coat, const FKinLook& Face);
/** Another face: every slider of the head rolled, most of them near the middle. */
RIM3D_API void KinRollFace(FKinLook& Look, int32 Seed);
/** A coat and a face of a person's own for its seed: one of the natural colourings, varied. */
RIM3D_API FKinLook KinRandomLook(int32 Kin, int32 Seed);

/** The tongue's shapes on the kin's parts (tools/kin/tongue.py), set on the body like the parts' other own shapes, and how far the
 *  jaw stands open in each (its JAW has the same numbers). Each is a whole pose from the tongue at rest; Side moves the tip. */
struct FKinTonguePose
{
	const TCHAR* Morph;
	float Jaw;
};
inline constexpr FKinTonguePose KinTongueReach = {TEXT("KinTongueReach"), 0.46f};
inline constexpr FKinTonguePose KinTongueHang = {TEXT("KinTongueHang"), 0.62f};
inline constexpr FKinTonguePose KinTongueUp = {TEXT("KinTongueUp"), 0.34f};
inline const TCHAR* const KinTongueSide = TEXT("KinTongueSide");
/** Each ear laid back (1) or pricked forward (under 0): shapes on the parts too, by the rule in colony::BodyLife. */
inline const TCHAR* const KinEarBackL = TEXT("KinEarBackL");
inline const TCHAR* const KinEarBackR = TEXT("KinEarBackR");
/** The frill of a lizard-kin woman, folded flat as made: half spread and right out, on her parts only (tools/kin/frill.py), by the
 *  rule in colony::BodyLife. Under a hat it lies pressed to the head (KinEarsFlat). */
inline const TCHAR* const KinFrillHalf = TEXT("KinFrillHalf");
inline const TCHAR* const KinFrillOpen = TEXT("KinFrillOpen");
inline float KinFrillHalfFor(float Spread) { return 1.0f - FMath::Abs(1.0f - 2.0f * FMath::Clamp(Spread, 0.0f, 1.0f)); }
inline float KinFrillOpenFor(float Spread) { return FMath::Max(0.0f, 2.0f * FMath::Clamp(Spread, 0.0f, 1.0f) - 1.0f); }
/** How much further a muzzle comes forward than the pawn's own nose (cm, measured on the raw heads: 2.3 to 2.7 and 4.0 to 5.2). */
inline constexpr float KinMuzzleCmWoman = 2.5f;
inline constexpr float KinMuzzleCmMan = 4.4f;
/** How far ahead of the head's joint a human's nose is (cm): what a bigger head brings forward with it. */
inline constexpr float KinNoseCm = 15.0f;
/** How big a kin's head is drawn, times its art, women and men alike (sneed 2026-12-26: "the snake lizard heads are kinda small ..
 *  mostly snake"): the skeleton's, so all on the head grows with it (docs/design/kin.md "The head's size"). A kin not named keeps 1. */
inline float KinHeadSize(int32 Kin) { return Kin == KinSerpentrix ? 1.30f : (Kin == KinLizardFolk ? 1.18f : 1.0f); }
/** And how much thicker the neck under it. */
inline float KinNeckSize(int32 Kin) { return Kin == KinSerpentrix ? 1.20f : (Kin == KinLizardFolk ? 1.10f : 1.0f); }
/** A cat's tail lashes when it is cross; a dog's wags when it is glad. */
RIM3D_API bool KinIsCat(int32 Kin);
/** The ears that go with a face made of ARKit's curves (0 to 1 each, FPawnFaceMocapLibrary's channels). */
RIM3D_API float KinEarsForFace(const float* Curves);
/** And the frill, 0 to 1. */
RIM3D_API float KinFrillForFace(const float* Curves);

/** The kin's share of a face: for each ARKit unit in Weights (Face_AK_<unit>), the same unit's own difference on that animal's
 *  head (Kin<Name>_<unit>), as far as the head is on. The two add up to the animal's own move, so both are held to the same most. */
RIM3D_API void KinAddFace(int32 Kin, float HeadWeight, TMap<FName, float>& Weights);
/** Lids on larger or smaller eyes go that much further or less far (EyeSize), so that they still just close: what a lid's unit is times
 *  when it is set, after its own limit; 1 for every other unit. */
RIM3D_API float KinLidReach(const FKinLook& Look, float HeadWeight, FName Morph);
/** One unit's name on a kin's head from its ARKit morph's, None for any other morph. */
RIM3D_API FName KinFaceUnit(int32 Kin, FName Morph);
