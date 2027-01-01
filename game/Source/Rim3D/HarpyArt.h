#pragma once

#include "CoreMinimal.h"
#include "Engine/AssetUserData.h"

#include "HarpyArt.generated.h"

// The harpy (docs/design/harpies.md): a woman pawn, plus bird legs, wings and long ears. Names and numbers shared by the art step
// (Rim3DEditor's HarpyArt commandlet) and the game.

inline const TCHAR* const HarpyFolder = TEXT("/Game/Rim3D/Generated/Harpy");
inline const TCHAR* const HarpyWingsName = TEXT("SK_HarpyWings");
/** The other kind of wings: scaled leather on the same bones (docs/design/serpentrix.md). */
inline const TCHAR* const LeatherWingsName = TEXT("SK_LeatherWings");
inline const TCHAR* const HarpyFoldName = TEXT("A_HarpyWings_Fold");
inline const TCHAR* const HarpyScaleName = TEXT("M_HarpyScale");
inline const TCHAR* const HarpyTalonName = TEXT("M_HarpyTalon");
/** The leg goes through the artificial limbs' pipeline (assets/makehuman_limbs.json), so it is a garment of each body. */
inline const TCHAR* const HarpyLegGarment = TEXT("Limb_HarpyLeg_");  // + L or R
/** The option (0 the first flight exactly, 1 the soft one, 2 the fluid one; docs/design/flight.md), kept with the graphics options. */
inline const TCHAR* const SoftFlightVariable = TEXT("Pawns.SoftFlight");
/** How far a fully raised ankle lifts the pawn, on the toes alone and with the back claw under the heel, and how far ahead
 *  of it the toes then stand (cm; tools/harpy/legs.py RAISE, PROP_RAISE, FORWARD). */
inline constexpr float HarpyAnkleRaiseCm = 11.5f;
inline constexpr float HarpyClawHeelRaiseCm = 16.8f;
inline constexpr float HarpyAnkleForwardCm = 10.0f;
/** How far behind the ankle the back claw reaches the ground: a flat foot, a raised one, and the claw under the heel (cm). */
inline constexpr float HarpyBehindFlatCm = 23.5f;
inline constexpr float HarpyBehindRaisedCm = 19.0f;
inline constexpr float HarpyBehindClawHeelCm = 6.0f;
/** The bone the wings hang on. */
inline const TCHAR* const HarpyWingBone = TEXT("spine_03");
/** How long the wings' own clip is (seconds: spread, folded, pulled in tight), which the art step checks; the game poses them by rule. */
inline constexpr float HarpyWingsTight = 2.0f;

/** Custom primitive data on the body's skin: the scale line (cm up the body at rest; 0, never set, is no harpy) and the scales'
 *  colour. On anything worn, the line at another index. The one rule for clothes: nothing worn is drawn below the line. */
inline constexpr int32 HarpyBodyLineIndex = 14;
inline constexpr int32 HarpyBodyColourIndex = 26;
inline constexpr int32 HarpyWornLineIndex = 8;
/** On the legs: scale colour, talon colour (three numbers each) and the line at HarpyWornLineIndex. */
inline constexpr int32 HarpyLegScaleIndex = 0;
inline constexpr int32 HarpyLegTalonIndex = 3;
/** On the wings: three colours, then the numbers. 12 is the wetness, as on everything else a pawn wears. */
inline constexpr int32 HarpyWingMainIndex = 0;
inline constexpr int32 HarpyWingTipIndex = 3;
inline constexpr int32 HarpyWingMarkIndex = 6;
inline constexpr int32 HarpyWingBandsIndex = 9;
inline constexpr int32 HarpyWingSpotsIndex = 10;
inline constexpr int32 HarpyWingFadeIndex = 11;
inline constexpr int32 HarpyWingGlossIndex = 13;
inline constexpr int32 HarpyWingRaggedIndex = 14;
/** How hurt the wings are (0 whole to 1 broken: WingWoundShader.h), on the mesh's sides of x above and below 0, and the pawn's own
 *  number, so no two tear alike. */
inline constexpr int32 HarpyWingHurtIndex = 15;  // + 1 the other side
inline constexpr int32 HarpyWingHurtSeedIndex = 17;
/** The other markings, in the order of FHarpyLook: Chevrons, Edges, Mottle, Eyes, Shoulder. */
inline constexpr int32 HarpyWingMoreIndex = 18;
inline constexpr int32 HarpyWingMoreCount = 5;

/** Where the wings sit on one body: at rest, in its component space (cm), and how far each of the body's sliders moves the
 *  back there at full. Measured from the body's own morphs by the art step, so a changed slider moves the wings too. */
USTRUCT()
struct FHarpyWingSeat
{
	GENERATED_BODY()

	UPROPERTY()
	FName Body;  // the body mesh's name
	UPROPERTY()
	FVector Root = FVector::ZeroVector;
	UPROPERTY()
	TArray<FName> Sliders;
	UPROPERTY()
	TArray<FVector> Moves;
};

UCLASS()
class RIM3D_API UHarpyWingSeats : public UAssetUserData
{
	GENERATED_BODY()

public:
	UPROPERTY()
	TArray<FHarpyWingSeat> Seats;
};

/** A harpy's own settings, on top of the pawn's (colours as seen, sRGB). */
struct FHarpyLook
{
	bool bOn = false;
	bool bBirdLegs = true;       // a bird's shins and feet with talons; else the person's own (women and men)
	bool bLeather = false;       // scaled leather wings instead of feathered ones
	float ScaleLine = 0.62f;     // where the scales start: 0 the ankle, 1 the knee
	float Shin = 1.12f;          // the shins' length, times the pawn's own
	float Foot = 0.0f;           // -1 small .. 1 big
	float Ankle = 0.0f;          // 0 flat on the ground .. 1 the heel raised, standing on the toes
	float ClawHeel = 0.0f;       // with a raised heel: 0 the back claw behind it .. 1 the claw under it, holding it up
	float Talon = 0.0f;          // -1 short .. 1 long
	float WingSize = 1.0f;
	float FeatherLength = 0.0f;  // -1 .. 1
	float FeatherWidth = 0.0f;   // -1 .. 1
	float Bands = 0.0f;          // bars across each feather
	float Spots = 0.0f;
	float Fade = 0.0f;           // the feathers' ends in the markings' colour
	float Chevrons = 0.0f;       // the same bars, bent to a point
	float Edges = 0.0f;          // each feather rimmed in the tips' colour, like scales
	float Mottle = 0.0f;         // fine flecks along the feather
	float Eyes = 0.0f;           // one round mark near each feather's end
	float Shoulder = 0.0f;       // the small feathers of the arm in the markings' colour
	float Gloss = 0.35f;
	float Ragged = 0.24f;
	float Toes = 0.0f;           // at rest: -1 flat and spread .. 1 curled
	float Ears = 1.0f;           // 0 a normal ear .. 1 the harpy's, longer than an elf's and swept back
	FLinearColor Main = FLinearColor(0.79f, 0.37f, 0.42f);
	FLinearColor Tip = FLinearColor(0.92f, 0.62f, 0.62f);
	FLinearColor Mark = FLinearColor(0.38f, 0.13f, 0.15f);
	FLinearColor Scales = FLinearColor(0.37f, 0.25f, 0.20f);
	FLinearColor Talons = FLinearColor(0.14f, 0.12f, 0.11f);

	/** The scaled shins and the talons are there, and everything worn ends above them. */
	bool HasBirdLegs() const { return bOn && bBirdLegs; }
	float HeelCm() const { return !HasBirdLegs() ? 0.0f : Ankle * FMath::Lerp(HarpyAnkleRaiseCm, HarpyClawHeelRaiseCm, ClawHeel); }
	float ForwardCm() const { return HasBirdLegs() ? Ankle * HarpyAnkleForwardCm : 0.0f; }
	float BehindCm() const { return FMath::Lerp(HarpyBehindFlatCm, FMath::Lerp(HarpyBehindRaisedCm, HarpyBehindClawHeelCm, ClawHeel), Ankle); }

	bool operator==(const FHarpyLook&) const = default;
};

/** What a setting belongs to: the screens show it only on who has that. */
enum class EHarpyPart : uint8 { Any, BirdLegs, Feathers };
inline bool HarpyShows(const FHarpyLook& Look, EHarpyPart Part)
{
	return Part == EHarpyPart::Any || (Part == EHarpyPart::BirdLegs ? Look.bBirdLegs : !Look.bLeather);
}

/** The settings by name: one table for the look text (CreatorPeople::FLook), both character screens and the randomizer. */
struct FHarpySlider
{
	const TCHAR* Key;
	const TCHAR* Label;
	float Min;
	float Max;
	float FHarpyLook::* Value;
	EHarpyPart Part = EHarpyPart::Any;
	bool bPattern = false;  // one of the feathers' markings (HarpyRollPattern)
};
struct FHarpyColour
{
	const TCHAR* Key;  // + R, G, B
	const TCHAR* Label;
	FLinearColor FHarpyLook::* Value;
	EHarpyPart Part = EHarpyPart::Any;
	const TCHAR* LeatherLabel = nullptr;  // what it colours on leather wings, when it is another thing
};
inline constexpr FHarpySlider HarpySliders[] = {
	{TEXT("harpyScaleLine"), TEXT("Scales up the shin"), 0.20f, 0.90f, &FHarpyLook::ScaleLine, EHarpyPart::BirdLegs},
	{TEXT("harpyShin"), TEXT("Shin length"), 0.95f, 1.30f, &FHarpyLook::Shin, EHarpyPart::BirdLegs},
	{TEXT("harpyFoot"), TEXT("Foot size"), -1.0f, 1.0f, &FHarpyLook::Foot, EHarpyPart::BirdLegs},
	{TEXT("harpyAnkle"), TEXT("Foot: flat to raised ankle"), 0.0f, 1.0f, &FHarpyLook::Ankle, EHarpyPart::BirdLegs},
	{TEXT("harpyClawHeel"), TEXT("Back claw: behind to holding up the heel"), 0.0f, 1.0f, &FHarpyLook::ClawHeel, EHarpyPart::BirdLegs},
	{TEXT("harpyTalon"), TEXT("Talon length"), -1.0f, 1.0f, &FHarpyLook::Talon, EHarpyPart::BirdLegs},
	{TEXT("harpyToes"), TEXT("Toes: spread to curled"), -1.0f, 1.0f, &FHarpyLook::Toes, EHarpyPart::BirdLegs},
	{TEXT("harpyWings"), TEXT("Wing size"), 0.75f, 1.25f, &FHarpyLook::WingSize},
	{TEXT("harpyFeatherLength"), TEXT("Feather length"), -1.0f, 1.0f, &FHarpyLook::FeatherLength, EHarpyPart::Feathers},
	{TEXT("harpyFeatherWidth"), TEXT("Slim to full feathers"), -1.0f, 1.0f, &FHarpyLook::FeatherWidth, EHarpyPart::Feathers},
	{TEXT("harpyBands"), TEXT("Bars on the feathers"), 0.0f, 12.0f, &FHarpyLook::Bands, EHarpyPart::Feathers, true},
	{TEXT("harpySpots"), TEXT("Spots on the feathers"), 0.0f, 14.0f, &FHarpyLook::Spots, EHarpyPart::Feathers, true},
	{TEXT("harpyFade"), TEXT("Dark feather ends"), 0.0f, 1.0f, &FHarpyLook::Fade, EHarpyPart::Feathers, true},
	{TEXT("harpyChevrons"), TEXT("Pointed bars"), 0.0f, 12.0f, &FHarpyLook::Chevrons, EHarpyPart::Feathers, true},
	{TEXT("harpyEdges"), TEXT("Pale feather edges"), 0.0f, 1.0f, &FHarpyLook::Edges, EHarpyPart::Feathers, true},
	{TEXT("harpyMottle"), TEXT("Mottled"), 0.0f, 1.0f, &FHarpyLook::Mottle, EHarpyPart::Feathers, true},
	{TEXT("harpyEyes"), TEXT("Eye marks"), 0.0f, 1.0f, &FHarpyLook::Eyes, EHarpyPart::Feathers, true},
	{TEXT("harpyShoulder"), TEXT("Dark shoulders"), 0.0f, 1.0f, &FHarpyLook::Shoulder, EHarpyPart::Feathers, true},
	{TEXT("harpyGloss"), TEXT("Wing gloss"), 0.0f, 1.0f, &FHarpyLook::Gloss},
	{TEXT("harpyRagged"), TEXT("Ragged feathers"), 0.0f, 0.6f, &FHarpyLook::Ragged, EHarpyPart::Feathers},
	{TEXT("harpyEars"), TEXT("Ears: normal to harpy"), 0.0f, 1.0f, &FHarpyLook::Ears},
};
inline constexpr FHarpyColour HarpyColours[] = {
	{TEXT("harpyMain"), TEXT("Feathers"), &FHarpyLook::Main, EHarpyPart::Any, TEXT("Wing arms and fingers")},
	{TEXT("harpyTip"), TEXT("Feather tips"), &FHarpyLook::Tip, EHarpyPart::Any, TEXT("Wing skin")},
	{TEXT("harpyMark"), TEXT("Feather markings"), &FHarpyLook::Mark, EHarpyPart::Any, TEXT("Light through the skin")},
	{TEXT("harpyScales"), TEXT("Scales"), &FHarpyLook::Scales, EHarpyPart::BirdLegs},
	{TEXT("harpyTalons"), TEXT("Talons"), &FHarpyLook::Talons, EHarpyPart::BirdLegs},
};

/** The look text's words for the two kinds of legs and of wings: 1 is a bird's legs (a harpy's, when it says nothing), 1 leather. */
inline const TCHAR* const HarpyLegsKey = TEXT("harpyLegs");
inline const TCHAR* const HarpyLeatherKey = TEXT("harpyLeather");

/** Feathers in the colours of this hair (as seen, sRGB), a little off it: their ends paler, their markings dark or, on dark hair,
 *  now and then pale. */
RIM3D_API void HarpyFeathersLikeHair(FHarpyLook& Look, const FLinearColor& Hair, int32 Seed);
/** Other markings on the feathers: one kind, sometimes a second lightly over it; a buzzard's (bBirdLegs off) are mostly barred and
 *  mottled. */
RIM3D_API void HarpyRollPattern(FHarpyLook& Look, int32 Seed);
/** A harpy of its own for a person's seed. Her feathers mostly go with her hair, now and then they are one of a few natural
 *  colourings instead. Not on until bOn is set. */
RIM3D_API FHarpyLook HarpyRandomLook(int32 Seed, const FLinearColor& Hair);
/** The same with a person's own feet and ears: the Buteos (docs/design/buteos.md), a buzzard's colours. */
RIM3D_API FHarpyLook ButeosRandomLook(int32 Seed, const FLinearColor& Hair);
struct FKinLook;
/** The leather wings that go with a kin's scales (the Serpentrix): its own colours, a person's feet and ears. */
RIM3D_API FHarpyLook LeatherWingsFor(const FKinLook& Kin, int32 Seed);
