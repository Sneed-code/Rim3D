#pragma once

#include "CoreMinimal.h"

// The races that are people with bodies of their own (docs/design/races.md "The looks"; sneed 2026-12-23): the pawn's own body, then
// a race's head, hands, feet, skin and what grows on it. Shapes, skins and pieces are rules (tools/makehuman/mh_races.py, tools/races);
// the numbers here are the game's half of them, and tools/tests/test_races.py compares the two. A new race is a line in each.

inline const TCHAR* const RaceFolder = TEXT("/Game/Rim3D/Generated/Races");
inline const TCHAR* const RaceSolidName = TEXT("M_RaceSolid");
/** A tone in the pieces' vertex colours goes up to this (tools/races/build_parts.py TONE). */
constexpr float RaceToneMost = 1.3f;

/** What the skeleton does of a race (mh_races.py reach()): the shoulder joints further out in metres, the rest times a human's. */
struct FRaceReach
{
	float Arm;
	float ArmLength;
	float Hand;
	float Finger;
	float Foot;
};

/** One race; pairs are {woman, man}. Colours as seen (sRGB). */
struct FRaceKind
{
	const TCHAR* Name;     // in shape and asset names: Race<Name>Head, SK_Race<Name>_<base>; a lineage's visual.race
	const TCHAR* File;     // in the art files' names
	const TCHAR* Label;
	float Height[2];       // the usual scale of the body (a human's is 0.94, 1.02)
	float Weight[2];       // added to a person's own build (ColonySim/BodyBuild.h)
	float Muscle[2];
	float Frame[2];
	FRaceReach Reach[2];
	FLinearColor Skin;     // the usual skin; every person's is a little their own
	FLinearColor Dark;     // the sheet's masks: its dark places,
	FLinearColor Pale;     // its pale ones,
	FLinearColor Blood;    // what blood near the surface multiplies the colour by,
	float Relief;          // how deep its folds and plates are (1 = 4 mm)
	float Rough;           // times the skin's own
	FLinearColor Hair;
	FLinearColor Iris;
	FLinearColor Claw;
	bool bTail;
	bool bFur;             // drawn as the animal kin's coats are (KinMaterials.h)
};
inline const FRaceKind RaceKinds[] = {
	{TEXT(""), TEXT(""), TEXT("Human"), {0.94f, 1.02f}, {0.0f, 0.0f}, {0.0f, 0.0f}, {0.0f, 0.0f},
		{{0.0f, 1.0f, 1.0f, 1.0f, 1.0f}, {0.0f, 1.0f, 1.0f, 1.0f, 1.0f}},
		{1.0f, 1.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, 0.0f, 1.0f,
		{1.0f, 1.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, false, false},
	{TEXT("Imp"), TEXT("imp"), TEXT("Impid"), {0.96f, 1.04f}, {0.0f, 0.0f}, {0.2f, 0.5f}, {0.0f, 0.0f},
		{{0.0f, 1.0809f, 1.0f, 1.0f, 1.0f}, {0.01f, 1.0644f, 1.0522f, 1.0f, 1.0225f}},
		{0.56f, 0.38f, 0.42f, 1.0f}, {0.28f, 0.17f, 0.21f, 1.0f}, {0.7f, 0.51f, 0.54f, 1.0f}, {1.22f, 0.72f, 0.74f, 1.0f}, 1.0f, 1.05f,
		{0.06f, 0.05f, 0.055f, 1.0f}, {0.66f, 0.4f, 0.14f, 1.0f}, {0.1f, 0.07f, 0.075f, 1.0f}, true, false},
	{TEXT("Orc"), TEXT("orc"), TEXT("Orcoid"), {1.02f, 1.1f}, {0.1f, 0.15f}, {0.87f, 1.38f}, {0.5f, 0.8f},
		{{0.0f, 0.97f, 1.1965f, 1.0f, 1.25f}, {0.05f, 1.1391f, 1.36f, 1.0f, 1.25f}},
		{0.48f, 0.455f, 0.215f, 1.0f}, {0.211f, 0.2f, 0.077f, 1.0f}, {0.684f, 0.647f, 0.35f, 1.0f}, {1.28f, 0.76f, 0.66f, 1.0f}, 1.0f, 1.22f,
		{0.1f, 0.085f, 0.075f, 1.0f}, {0.62f, 0.42f, 0.14f, 1.0f}, {0.115f, 0.1f, 0.075f, 1.0f}, false, false},
	{TEXT("Drow"), TEXT("drow"), TEXT("Drow"), {0.99f, 1.04f}, {-0.35f, -0.35f}, {0.25f, 0.4f}, {0.0f, 0.0f},
		{{0.0f, 0.9645f, 1.0f, 1.4378f, 1.0f}, {0.0f, 0.9702f, 1.0f, 1.3486f, 1.0f}},
		{0.31f, 0.29f, 0.325f, 1.0f}, {0.14f, 0.128f, 0.155f, 1.0f}, {0.44f, 0.425f, 0.46f, 1.0f}, {1.22f, 0.86f, 1.0f, 1.0f}, 0.6f, 1.1f,
		{0.9f, 0.885f, 0.86f, 1.0f}, {0.64f, 0.23f, 0.23f, 1.0f}, {0.17f, 0.13f, 0.18f, 1.0f}, false, false},
	{TEXT("Delver"), TEXT("delver"), TEXT("Delver"), {0.8f, 0.84f}, {0.2f, 0.25f}, {0.45f, 0.7f}, {0.7f, 0.9f},
		{{0.0118f, 1.0896f, 1.3321f, 0.9954f, 1.1037f}, {0.0118f, 1.0754f, 1.2627f, 1.0f, 1.0868f}},
		{0.62f, 0.59f, 0.575f, 1.0f}, {0.36f, 0.33f, 0.32f, 1.0f}, {0.7f, 0.68f, 0.66f, 1.0f}, {1.22f, 0.78f, 0.74f, 1.0f}, 0.8f, 1.05f,
		{0.55f, 0.52f, 0.5f, 1.0f}, {0.7f, 0.72f, 0.74f, 1.0f}, {0.34f, 0.29f, 0.22f, 1.0f}, false, false},
	{TEXT("Ash"), TEXT("ash"), TEXT("Ashborn"), {0.95f, 1.03f}, {-0.6f, -0.7f}, {0.2f, 0.35f}, {0.0f, 0.0f},
		{{0.0f, 1.0f, 1.0f, 1.2914f, 1.0f}, {0.0f, 1.0f, 1.0f, 1.2321f, 1.0f}},
		{0.44f, 0.45f, 0.465f, 1.0f}, {0.21f, 0.215f, 0.235f, 1.0f}, {0.6f, 0.6f, 0.6f, 1.0f}, {1.25f, 0.72f, 0.72f, 1.0f}, 0.8f, 1.12f,
		{0.45f, 0.45f, 0.46f, 1.0f}, {0.6f, 0.63f, 0.62f, 1.0f}, {0.22f, 0.21f, 0.2f, 1.0f}, false, false},
	{TEXT("War"), TEXT("war"), TEXT("Warbred"), {1.0f, 1.07f}, {0.0f, 0.0f}, {0.8f, 1.22f}, {0.25f, 0.5f},
		{{0.016f, 1.0f, 1.0873f, 1.0f, 1.0f}, {0.016f, 1.0f, 1.0691f, 1.0f, 1.0f}},
		{0.72f, 0.565f, 0.47f, 1.0f}, {0.45f, 0.33f, 0.28f, 1.0f}, {0.8f, 0.66f, 0.57f, 1.0f}, {1.16f, 0.8f, 0.74f, 1.0f}, 0.7f, 1.0f,
		{0.16f, 0.12f, 0.1f, 1.0f}, {0.4f, 0.48f, 0.52f, 1.0f}, {0.3f, 0.25f, 0.2f, 1.0f}, false, false},
	{TEXT("Frost"), TEXT("frost"), TEXT("Frostkin"), {1.0f, 1.08f}, {0.2f, 0.25f}, {0.5f, 0.9f}, {0.6f, 0.85f},
		{{0.0084f, 1.0f, 1.1397f, 1.0f, 1.1555f}, {0.0084f, 1.0f, 1.1105f, 1.0f, 1.1302f}},
		{0.72f, 0.6f, 0.53f, 1.0f}, {0.42f, 0.32f, 0.28f, 1.0f}, {0.8f, 0.71f, 0.66f, 1.0f}, {1.2f, 0.74f, 0.7f, 1.0f}, 0.8f, 1.02f,
		{0.62f, 0.55f, 0.47f, 1.0f}, {0.42f, 0.6f, 0.72f, 1.0f}, {0.2f, 0.16f, 0.13f, 1.0f}, true, true},
};
inline constexpr int32 RaceCount = UE_ARRAY_COUNT(RaceKinds);
/** The numbers are what a pawn's look text holds ("race=3"), so the order never changes. */
constexpr int32 RaceImp = 1;
constexpr int32 RaceOrc = 2;
constexpr int32 RaceDrow = 3;

inline const FLinearColor RaceHorn(0.16f, 0.13f, 0.115f);
inline const FLinearColor RaceTusk(0.78f, 0.7f, 0.55f);
/** A furred race's coat: FKinLook's colours of the same names. */
struct FRaceCoat
{
	const TCHAR* Parameter;
	FLinearColor Colour;
};
inline const FRaceCoat RaceCoat[] = {
	{TEXT("KinBase"), {0.44f, 0.385f, 0.33f, 1.0f}}, {TEXT("KinSpot"), {0.17f, 0.15f, 0.14f, 1.0f}}, {TEXT("KinFill"), {0.56f, 0.475f, 0.385f, 1.0f}},
	{TEXT("KinLight"), {0.74f, 0.70f, 0.64f, 1.0f}}, {TEXT("KinMark"), {0.20f, 0.175f, 0.16f, 1.0f}}, {TEXT("KinTip"), {0.20f, 0.175f, 0.16f, 1.0f}},
};

inline FString RacePartsName(int32 Race, const FString& Base) { return FString::Printf(TEXT("SK_Race%s_%s"), RaceKinds[Race].Name, *Base); }
/** The skin's masks: R dark, G blood, B pale, A height (tools/races/skin.py); and a furred race's own two (fur.py). */
/** Whether a race's skin was painted for its women and its men apart, with a relief of its own beside the masks (tools/races/orc/bake.py). */
inline bool RaceHasHide(int32 Race) { return Race == RaceOrc || Race == RaceImp; }
/** Whether its fiendish people have a hide of their own too: scales at the temples and down the neck (tools/races/tiefling/bake.py). */
inline bool RaceHasFiends(int32 Race) { return Race == RaceImp; }
/** How much further out than a human's its back (X) and its hips (Y) stand, cm: what is slung there lies on them, not in them. Measured
 *  off the bodies (tools/races/orc); only for a race whose build is far from a human's. */
inline FVector2f RaceBulkCm(int32 Race, bool bFemale)
{
	return Race != RaceOrc ? FVector2f::ZeroVector : bFemale ? FVector2f(1.4f, 2.3f) : FVector2f(6.3f, 4.3f);
}
/** The race's skin: the clear one of lifelike people, or with their box off the patchier one from before them. */
inline FString RaceSheetName(int32 Race, bool bLifelike = true, bool bFemale = false, bool bFiend = false)
{
	return FString::Printf(TEXT("T_Race%s%s%s"), RaceKinds[Race].Name, bFiend && bLifelike && RaceHasFiends(Race) ? TEXT("Fiend") : TEXT(""), !bLifelike ? TEXT("Before") : !RaceHasHide(Race) ? TEXT("") : bFemale ? TEXT("F") : TEXT("M"));
}
inline FString RaceReliefName(int32 Race, bool bFemale, bool bFiend = false) { return FString::Printf(TEXT("T_Race%s%s%sRelief"), RaceKinds[Race].Name, bFiend && RaceHasFiends(Race) ? TEXT("Fiend") : TEXT(""), bFemale ? TEXT("F") : TEXT("M")); }
inline FString RaceFurName(int32 Race) { return FString::Printf(TEXT("T_Race%sFur"), RaceKinds[Race].Name); }
inline FString RaceCoatName(int32 Race) { return FString::Printf(TEXT("T_Race%sCoat"), RaceKinds[Race].Name); }
/** Whether a race has pieces of its own on top of its shape (a Warbred has none). */
inline bool RaceHasParts(int32 Race) { return Race > 0 && FCString::Strcmp(RaceKinds[Race].Name, TEXT("War")) != 0; }

/** The race a lineage's visual.race names, 0 for none. */
inline int32 RaceByName(const FString& Name)
{
	for (int32 Race = 1; Race < RaceCount; ++Race)
	{
		if (Name == RaceKinds[Race].Name)
		{
			return Race;
		}
	}
	return 0;
}
