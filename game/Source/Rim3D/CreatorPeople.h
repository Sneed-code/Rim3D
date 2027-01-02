#pragma once

#include "CoreMinimal.h"
#include "PawnSubsystem.h"

class ASimPawnActor;

/**
 * The character creator's seeded randomizer for use outside the creator (the gun range, docs/design/gun-range.md):
 * the same people the creator's Random person button makes (baseline humans, spread builds and ages, natural hair,
 * skin heavily weighted to fair with tans, never dark), on the CreatorFemale / CreatorMale bases.
 * Implemented in SmokeTestCreator.cpp, next to CreatorRandomize and CreatorApply.
 */
namespace CreatorPeople
{
	/** The looks to give a pawn (SetLooksOverride) for the random person Seed: From with the creator base and skin. */
	FSimPawnLooks RandomLooks(int32 Seed, bool bFemale, const FSimPawnLooks& From);
	/** Puts the random person's sliders (build, face, hair style and colour, skin) on the pawn's MakeHuman body.
	 *  False if its creator base is not on yet (call again next frame). */
	bool ApplyRandom(int32 Seed, bool bFemale, ASimPawnActor& Pawn);
	/** The creator's untouched base person (every slider at its default, the base's own hair and fair skin): the
	 *  generic woman or man. Looks and apply as for the random ones. */
	FSimPawnLooks DefaultLooks(bool bFemale, const FSimPawnLooks& From);
	bool ApplyDefault(bool bFemale, ASimPawnActor& Pawn);

	/**
	 * The character screen's look of a colonist (docs/design/new-game.md): the random person Seed (as RandomLooks makes),
	 * or for a negative Seed the creator's untouched base person (DefaultLooks, the gun range's woman: kDefaultSeed),
	 * with the player's changes on top, by name. It travels through the sim as text (PawnLooks::creator,
	 * "seed=12;female=1;height=1.02;"), so in-game pawns are drawn with exactly the same CreatorApply as the creator:
	 * hair, clothes and body updates show in both. Names: height (mesh scale), sex, older, weight, muscle, breasts (-1..1
	 * where they are signed), hairStyle (index, HairStyleLabel), hairR/G/B, skinR/G/B, irisR/G/B (sRGB 0..1),
	 * pubic (0 none, 1 natural, 2 trimmed, 3 shaved), legLength, armLength (times the body's own), harpy (1 on a woman:
	 * wings, bird legs and swept ears) with HarpyArt.h's HarpySliders and HarpyColours,
	 * kin (0 human, else KinArt.h's Kins) with its KinSliders and KinColours,
	 * race (0 human, else RaceArt.h's RaceKinds: its build goes on top of this person's, its colours in place of theirs), cat (1:
	 * a cat's ears and tail).
	 */
	constexpr int32 kDefaultSeed = -1;
	struct FLook
	{
		int32 Seed = 0;
		bool bFemale = true;
		TMap<FString, float> Values;

		float Get(const TCHAR* Name, float Default) const
		{
			const float* Found = Values.Find(Name);
			return Found ? *Found : Default;
		}
	};
	FString Encode(const FLook& Look);
	/** False for text that is not a look (no seed). */
	bool Decode(const FString& Text, FLook& Out);
	/** The look's values as the random person has them before any change (for the sliders' starting points). */
	FLook Expanded(const FLook& Look);
	FSimPawnLooks LooksFor(const FLook& Look, const FSimPawnLooks& From);
	/** Puts the look on the pawn's MakeHuman body; false if its creator base is not on yet (call again next frame). */
	bool Apply(const FLook& Look, ASimPawnActor& Pawn);
	/** The tick box "new body builds" (console variable Pawns.BodyBuilds, kept with the graphics options; sneed 2026-12-23: "so I
	 *  can see before after"): off draws everyone with the old body shapes, clothes fit and skeleton, live. */
	bool BuildsOn();
	void SetBuildsOn(bool bOn);
	/** The tick box "new race looks" (console variable Pawns.RaceLooks, kept with the graphics options; sneed 2026-12-23): off draws
	 *  drow, orcoids and impids as they were, and the races that had no look of their own as people. Live. */
	bool RaceLooksOn();
	void SetRaceLooksOn(bool bOn);
	/** Face shape sliders (face variety, sneed 2026-11-25): the look's value Key (-1 .. 1, 0 the base's face) and the label
	 *  to show. Every random person has a face of their own; RandomFace gives the look a new random one. */
	int32 FaceShapeCount();
	FString FaceShapeLabel(int32 Index);
	FString FaceShapeKey(int32 Index);
	void RandomFace(FLook& Look);
	/** Faces of real people (docs/design/photoreal-people.md): named presets per sex, two of them blended (0 the first, 1 the second),
	 *  and how strongly they show (0 the base's face, 1 as they are, up to 1.5). -1: none picked, the person's own (faceNumber). The
	 *  face sliders go on top. */
	inline const TCHAR* const FaceNumberKey = TEXT("faceNumber");
	inline const TCHAR* const FacePresetKey = TEXT("facePreset");
	inline const TCHAR* const FacePreset2Key = TEXT("facePreset2");
	/** Makeup (colony::FaceLookRules::looks, 0 none), how much of it, how shiny the lips are, and whose scanned skin they wear. */
	inline const TCHAR* const MakeupKey = TEXT("makeup");
	inline const TCHAR* const RaceFeaturesKey = TEXT("raceFeatures");
	/** How fiendish, 0 to 1, for a race that has such faces (colony::raceFiend); without it what its people's own number says. */
	inline const TCHAR* const FiendishKey = TEXT("fiendish");
	inline const TCHAR* const MakeupAmountKey = TEXT("makeupAmount");
	inline const TCHAR* const LipGlossKey = TEXT("lipGloss");
	inline const TCHAR* const SkinScanKey = TEXT("skinScan");
	/** Eyebrows (colony::BrowStyle): the shape, then the sliders. Their colour is browR, browG, browB; without them the hair's. */
	inline const TCHAR* const BrowShapeKey = TEXT("browShape");
	inline const TCHAR* const BrowThicknessKey = TEXT("browThickness");
	inline const TCHAR* const BrowFullnessKey = TEXT("browFullness");
	inline const TCHAR* const BrowArchKey = TEXT("browArch");
	/** Names for the creator's lists. */
	TArray<FString> BrowShapeLabels();
	TArray<FString> MakeupLabels();
	TArray<FString> SkinScanLabels(bool bFemale);
	inline const TCHAR* const FaceBlendKey = TEXT("faceBlend");
	inline const TCHAR* const FaceStrengthKey = TEXT("faceStrength");
	/** The faces to choose from: people's, or the race's own where it has some (RaceFaces.json). */
	int32 FacePresetCount(bool bFemale, int32 Race);
	FString FacePresetLabel(bool bFemale, int32 Race, int32 Index);
	/** Whether a shape slider is a body one (shown under Build) rather than a face one. */
	bool FaceShapeIsBody(int32 Index);
	/** Random body shape sliders round the look's ethnicity's average (RandomFace does the face ones). */
	void RandomBuild(FLook& Look);
	/** Ethnicities (sneed 2026-11-26): presets the player picks (EthnicityCount() is "Mixed": two of them, half each),
	 *  then fine-tunes with the sliders. ApplyEthnicity sets the look's ethnic base shape (ethAfrican, ethAsian: the
	 *  EthnicFeatureKey sliders), skin, hair and eye colours and a face and build round the preset's average; height,
	 *  weight, hair style and the rest stay. The look keeps the pick as "ethnicity". */
	int32 EthnicityCount();
	FString EthnicityLabel(int32 Index);
	int32 EthnicityOf(const FLook& Look);
	void ApplyEthnicity(FLook& Look, int32 Index);
	/** The fine ethnic sliders: 0 African features, 1 East Asian features (European is what is left). */
	FString EthnicFeatureKey(int32 Index);
	FString EthnicFeatureLabel(int32 Index);
	int32 HairStyleCount();
	FString HairStyleLabel(int32 Index);
	/** Whether the pawn's base has this hair style (bald always). */
	bool HasHairStyle(int32 Index, const ASimPawnActor& Pawn);

	/**
	 * Chosen cosmetics (never generated; docs/design/new-game.md): genital (-1 smaller .. 1 larger), pigment (0 .. 1, how
	 * much darker the nipples and genitals are than the skin), chinShadow (0 .. 1, the dark crease under the lower lip), freckles, moles, veins, bodyHair (forearms and shins),
	 * rosy (0 .. 1 each; these are generated, docs/design/skin-rules.md), jewel<j> (the piece's metal + 1; 0 or absent: not worn),
	 * and up to four marks mark<m>Design (index into the designs, -1 none), mark<m>Area (index into MarkAreas),
	 * mark<m>Size (cm), mark<m>Angle (degrees), mark<m>Opacity, mark<m>R/G/B (ink or paint, sRGB).
	 */
	int32 JewelCount();
	FString JewelLabel(int32 Index);
	int32 MetalCount();
	FString MetalLabel(int32 Index);
	int32 MarkDesignCount();
	FString MarkDesignLabel(int32 Index);
	/** Ink and paint take a colour; scars and brands are the skin's own. */
	bool MarkDesignTakesColour(int32 Index);
	/** The body areas a mark can go on for this look's base (sorted names, e.g. UpperArmL). */
	TArray<FString> MarkAreas(const FLook& Look);

	/** The facial expressions for the character screen's viewer (sneed 2026-11-30): the creator's made expressions
	 *  (smile, frown, angry, in pain...); the talking captured emotions were taken out (sneed 2026-12-03). ShowExpression loops one on the pawn's face
	 *  (ASimPawnActor::ShowFacePreview); a negative index stops it.
	 *  With "MetaHuman expressions" ticked (bMetaHuman) MetaHuman's own emotion loops come first in the list; unticked they
	 *  are left out, so the tick box changes what the viewer plays (sneed 2026-12-08: "the toggle doesn't change anything"). */
	int32 ExpressionCount(bool bMetaHuman = true);
	FString ExpressionLabel(int32 Index, bool bMetaHuman = true);
	void ShowExpression(int32 Index, ASimPawnActor& Pawn, bool bMetaHuman = true);
}
