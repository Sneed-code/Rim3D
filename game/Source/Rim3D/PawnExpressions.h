#pragma once

#include "CoreMinimal.h"

#include "ColonySim/BodyLife.h"

// Made faces (sneed, docs/design/focus.md "Faces", docs/design/faces-mocap.md "The face shapes"): the pain and angry fight
// faces, the dead and sleeping faces, and the creator's made expressions, written as Apple ARKit's face curves (0..1, the
// curves the facial capture is recorded in). On a body with the ARKit face shapes (`Face_AK_<curve>`, sneed 2026-12-01)
// each curve drives its own shape; on an older body the capture's map (assets/face_mocap/arkit_map.json) lays them on
// MakeHuman's expression units (FPawnFaceMocapLibrary::CurvesToMorphs). A body with neither (a MetaHuman) ignores them.

struct FPawnArkitWeight
{
	const TCHAR* Curve;
	float Weight;
};

/** Pain (FACS 4+6+7+9+10+43): brows drawn down and in with the inner ends up, eyes squeezed half shut, cheeks raised, the
 *  nose wrinkled, the upper lip lifted and the corners stretched back over clenched teeth, the jaw just open. */
inline const FPawnArkitWeight PawnExpressionPain[] = {
	{TEXT("browDownLeft"), 0.70f}, {TEXT("browDownRight"), 0.70f}, {TEXT("browInnerUp"), 0.35f},
	{TEXT("eyeSquintLeft"), 0.60f}, {TEXT("eyeSquintRight"), 0.60f}, {TEXT("eyeBlinkLeft"), 0.12f}, {TEXT("eyeBlinkRight"), 0.12f},
	{TEXT("cheekSquintLeft"), 0.60f}, {TEXT("cheekSquintRight"), 0.60f}, {TEXT("noseSneerLeft"), 0.55f}, {TEXT("noseSneerRight"), 0.55f},
	{TEXT("mouthUpperUpLeft"), 0.45f}, {TEXT("mouthUpperUpRight"), 0.45f}, {TEXT("mouthStretchLeft"), 0.50f}, {TEXT("mouthStretchRight"), 0.50f},
	{TEXT("mouthLowerDownLeft"), 0.25f}, {TEXT("mouthLowerDownRight"), 0.25f}, {TEXT("mouthFrownLeft"), 0.20f}, {TEXT("mouthFrownRight"), 0.20f},
	{TEXT("jawOpen"), 0.12f}};

/** Angry (FACS 4+5+7+10+23): brows lowered and drawn in, a hard stare (upper lids up, lower lids tight), the nostrils
 *  flared, the lips pressed thin with the upper lip lifted a touch at the sides. Toned down 2026-12-03 (sneed: "makes
 *  her look like a cave man"): the brows were pulled fully down (a heavy ridge over the eyes once the gain is on), and
 *  the lips rolled in with the jaw pushed forward stuck the mouth and chin out. */
inline const FPawnArkitWeight PawnExpressionAngry[] = {
	{TEXT("browDownLeft"), 0.60f}, {TEXT("browDownRight"), 0.60f},
	{TEXT("eyeWideLeft"), 0.30f}, {TEXT("eyeWideRight"), 0.30f}, {TEXT("eyeSquintLeft"), 0.22f}, {TEXT("eyeSquintRight"), 0.22f},
	{TEXT("cheekSquintLeft"), 0.10f}, {TEXT("cheekSquintRight"), 0.10f}, {TEXT("noseSneerLeft"), 0.30f}, {TEXT("noseSneerRight"), 0.30f},
	{TEXT("mouthPressLeft"), 0.40f}, {TEXT("mouthPressRight"), 0.40f}, {TEXT("mouthFrownLeft"), 0.25f}, {TEXT("mouthFrownRight"), 0.25f},
	{TEXT("mouthUpperUpLeft"), 0.22f}, {TEXT("mouthUpperUpRight"), 0.22f}, {TEXT("mouthStretchLeft"), 0.12f}, {TEXT("mouthStretchRight"), 0.12f}};

/** Dead: slack, the lids half down, the jaw dropped a little. */
inline const FPawnArkitWeight PawnExpressionDead[] = {
	{TEXT("eyeBlinkLeft"), 0.55f}, {TEXT("eyeBlinkRight"), 0.55f}, {TEXT("eyeLookDownLeft"), 0.2f}, {TEXT("eyeLookDownRight"), 0.2f},
	{TEXT("jawOpen"), 0.14f}};

/** Asleep or knocked out: eyes shut, lips just apart. */
inline const FPawnArkitWeight PawnExpressionAsleep[] = {
	{TEXT("eyeBlinkLeft"), 1.0f}, {TEXT("eyeBlinkRight"), 1.0f}, {TEXT("jawOpen"), 0.04f}};

/** The creator's made expressions (SmokeTestCreator.cpp CreatorExpressions, by the same name) as ARKit curves, for bodies
 *  with the ARKit face shapes. An empty view: none by that name. */
inline TArrayView<const FPawnArkitWeight> PawnArkitExpression(const char* Name)
{
	struct FEntry
	{
		const char* Name;
		TArray<FPawnArkitWeight> Curves;
	};
	static const FEntry Entries[] = {
		// FACS 12 with a little 6: the corners up and back, the cheeks lifting, the eyes narrowing a touch.
		{"Smile", {{TEXT("mouthSmileLeft"), 0.55f}, {TEXT("mouthSmileRight"), 0.55f}, {TEXT("cheekSquintLeft"), 0.35f}, {TEXT("cheekSquintRight"), 0.35f},
			{TEXT("eyeSquintLeft"), 0.20f}, {TEXT("eyeSquintRight"), 0.20f}, {TEXT("mouthDimpleLeft"), 0.10f}, {TEXT("mouthDimpleRight"), 0.10f}}},
		{"Smile (teeth)", {{TEXT("mouthSmileLeft"), 0.60f}, {TEXT("mouthSmileRight"), 0.60f}, {TEXT("cheekSquintLeft"), 0.40f}, {TEXT("cheekSquintRight"), 0.40f},
			{TEXT("eyeSquintLeft"), 0.20f}, {TEXT("eyeSquintRight"), 0.20f}, {TEXT("mouthUpperUpLeft"), 0.45f}, {TEXT("mouthUpperUpRight"), 0.45f},
			{TEXT("mouthLowerDownLeft"), 0.35f}, {TEXT("mouthLowerDownRight"), 0.35f}, {TEXT("mouthStretchLeft"), 0.10f}, {TEXT("mouthStretchRight"), 0.10f},
			{TEXT("jawOpen"), 0.10f}}},
		{"Grin", {{TEXT("mouthSmileLeft"), 0.75f}, {TEXT("mouthSmileRight"), 0.75f}, {TEXT("cheekSquintLeft"), 0.60f}, {TEXT("cheekSquintRight"), 0.60f},
			{TEXT("eyeSquintLeft"), 0.35f}, {TEXT("eyeSquintRight"), 0.35f}, {TEXT("mouthUpperUpLeft"), 0.35f}, {TEXT("mouthUpperUpRight"), 0.35f},
			{TEXT("mouthLowerDownLeft"), 0.35f}, {TEXT("mouthLowerDownRight"), 0.35f}, {TEXT("mouthStretchLeft"), 0.20f}, {TEXT("mouthStretchRight"), 0.20f},
			{TEXT("mouthDimpleLeft"), 0.20f}, {TEXT("mouthDimpleRight"), 0.20f}, {TEXT("jawOpen"), 0.12f}}},
		{"Frown", {{TEXT("mouthFrownLeft"), 0.60f}, {TEXT("mouthFrownRight"), 0.60f}, {TEXT("browDownLeft"), 0.60f}, {TEXT("browDownRight"), 0.60f},
			{TEXT("mouthPressLeft"), 0.30f}, {TEXT("mouthPressRight"), 0.30f}, {TEXT("mouthShrugLower"), 0.30f}, {TEXT("noseSneerLeft"), 0.10f}, {TEXT("noseSneerRight"), 0.10f}}},
		// FACS 1+4+15: the inner brow ends up and drawn together, the corners down, the chin pushed up, eyes lowered.
		{"Sad", {{TEXT("browInnerUp"), 0.70f}, {TEXT("browDownLeft"), 0.20f}, {TEXT("browDownRight"), 0.20f}, {TEXT("mouthFrownLeft"), 0.55f}, {TEXT("mouthFrownRight"), 0.55f},
			{TEXT("mouthShrugLower"), 0.25f}, {TEXT("mouthPressLeft"), 0.10f}, {TEXT("mouthPressRight"), 0.10f}, {TEXT("eyeSquintLeft"), 0.15f}, {TEXT("eyeSquintRight"), 0.15f},
			{TEXT("eyeLookDownLeft"), 0.20f}, {TEXT("eyeLookDownRight"), 0.20f}}},
		{"Angry", TArray<FPawnArkitWeight>(PawnExpressionAngry, UE_ARRAY_COUNT(PawnExpressionAngry))},
		// FACS 1+2+5+26: brows high, eyes wide, the jaw dropped.
		{"Surprised", {{TEXT("browInnerUp"), 0.85f}, {TEXT("browOuterUpLeft"), 0.85f}, {TEXT("browOuterUpRight"), 0.85f},
			{TEXT("eyeWideLeft"), 0.60f}, {TEXT("eyeWideRight"), 0.60f}, {TEXT("jawOpen"), 0.40f}, {TEXT("mouthFunnel"), 0.15f}}},
		// FACS 1+2+4+5+20+26: brows up and drawn together, eyes wide, the lips stretched sideways, the jaw a little open.
		{"Afraid", {{TEXT("browInnerUp"), 0.90f}, {TEXT("browOuterUpLeft"), 0.40f}, {TEXT("browOuterUpRight"), 0.40f}, {TEXT("browDownLeft"), 0.25f}, {TEXT("browDownRight"), 0.25f},
			{TEXT("eyeWideLeft"), 0.85f}, {TEXT("eyeWideRight"), 0.85f}, {TEXT("mouthStretchLeft"), 0.60f}, {TEXT("mouthStretchRight"), 0.60f},
			{TEXT("mouthLowerDownLeft"), 0.20f}, {TEXT("mouthLowerDownRight"), 0.20f}, {TEXT("jawOpen"), 0.20f}}},
		// FACS 9+10+15: the nose wrinkled, the upper lip raised, the corners down, the brows lowered.
		{"Disgusted", {{TEXT("noseSneerLeft"), 0.80f}, {TEXT("noseSneerRight"), 0.80f}, {TEXT("mouthUpperUpLeft"), 0.65f}, {TEXT("mouthUpperUpRight"), 0.65f},
			{TEXT("mouthFrownLeft"), 0.50f}, {TEXT("mouthFrownRight"), 0.50f}, {TEXT("browDownLeft"), 0.60f}, {TEXT("browDownRight"), 0.60f},
			{TEXT("cheekSquintLeft"), 0.55f}, {TEXT("cheekSquintRight"), 0.55f}, {TEXT("eyeSquintLeft"), 0.40f}, {TEXT("eyeSquintRight"), 0.40f},
			{TEXT("mouthShrugUpper"), 0.35f}, {TEXT("mouthShrugLower"), 0.30f}, {TEXT("mouthLowerDownLeft"), 0.20f}, {TEXT("mouthLowerDownRight"), 0.20f}}},
		{"In pain", TArray<FPawnArkitWeight>(PawnExpressionPain, UE_ARRAY_COUNT(PawnExpressionPain))},
		{"Pout", {{TEXT("mouthShrugLower"), 0.60f}, {TEXT("mouthPucker"), 0.25f}, {TEXT("mouthFrownLeft"), 0.35f}, {TEXT("mouthFrownRight"), 0.35f}, {TEXT("browInnerUp"), 0.35f}}},
		{"Sip", {{TEXT("mouthPucker"), 0.80f}, {TEXT("mouthFunnel"), 0.40f}}},
		{"Asleep", TArray<FPawnArkitWeight>(PawnExpressionAsleep, UE_ARRAY_COUNT(PawnExpressionAsleep))},
		// Laugh: the corners pulled high, the jaw dropped, cheeks up and the eyes squeezed (FACS 6+12+25+26).
		{"Laugh", {{TEXT("mouthSmileLeft"), 0.85f}, {TEXT("mouthSmileRight"), 0.85f}, {TEXT("cheekSquintLeft"), 0.70f}, {TEXT("cheekSquintRight"), 0.70f}, {TEXT("eyeSquintLeft"), 0.45f}, {TEXT("eyeSquintRight"), 0.45f}, {TEXT("mouthUpperUpLeft"), 0.40f}, {TEXT("mouthUpperUpRight"), 0.40f}, {TEXT("mouthLowerDownLeft"), 0.45f}, {TEXT("mouthLowerDownRight"), 0.45f}, {TEXT("jawOpen"), 0.35f}, {TEXT("browInnerUp"), 0.20f}}},
		// Smirk: one corner up, a dimple, the other side pressed (FACS R12+R14).
		{"Smirk", {{TEXT("mouthSmileLeft"), 0.60f}, {TEXT("mouthDimpleLeft"), 0.30f}, {TEXT("cheekSquintLeft"), 0.30f}, {TEXT("eyeSquintLeft"), 0.15f}, {TEXT("mouthPressRight"), 0.20f}, {TEXT("browOuterUpRight"), 0.20f}}},
		// Contempt: one corner tightened and pulled in, a touch of sneer (FACS R14).
		{"Contempt", {{TEXT("mouthDimpleRight"), 0.55f}, {TEXT("mouthSmileRight"), 0.25f}, {TEXT("noseSneerRight"), 0.15f}, {TEXT("eyeSquintLeft"), 0.15f}, {TEXT("eyeSquintRight"), 0.15f}, {TEXT("browDownLeft"), 0.10f}, {TEXT("browDownRight"), 0.10f}, {TEXT("mouthRight"), 0.10f}}},
		// Wink: the left eye shut, a half smile.
		{"Wink", {{TEXT("eyeBlinkLeft"), 1.00f}, {TEXT("cheekSquintLeft"), 0.40f}, {TEXT("mouthSmileLeft"), 0.50f}, {TEXT("mouthSmileRight"), 0.30f}, {TEXT("browDownLeft"), 0.15f}}},
		// Kiss: the lips puckered forward, the eyes half closed.
		{"Kiss", {{TEXT("mouthPucker"), 0.90f}, {TEXT("mouthFunnel"), 0.20f}, {TEXT("eyeBlinkLeft"), 0.55f}, {TEXT("eyeBlinkRight"), 0.55f}, {TEXT("browInnerUp"), 0.15f}}},
		// Confused: one brow down, the other up, the lips pressed to one side (FACS 4+R2).
		{"Confused", {{TEXT("browDownLeft"), 0.50f}, {TEXT("browOuterUpRight"), 0.55f}, {TEXT("browInnerUp"), 0.30f}, {TEXT("mouthPressLeft"), 0.30f}, {TEXT("mouthLeft"), 0.20f}, {TEXT("eyeSquintLeft"), 0.20f}}},
		// Suspicious: narrowed eyes, the brows low, the lips pressed (FACS 4+7+24).
		{"Suspicious", {{TEXT("eyeSquintLeft"), 0.55f}, {TEXT("eyeSquintRight"), 0.55f}, {TEXT("browDownLeft"), 0.35f}, {TEXT("browDownRight"), 0.35f}, {TEXT("mouthPressLeft"), 0.30f}, {TEXT("mouthPressRight"), 0.30f}, {TEXT("mouthRollLower"), 0.10f}}},
		// Bored: heavy lids, eyes down, the mouth slack to one side.
		{"Bored", {{TEXT("eyeBlinkLeft"), 0.35f}, {TEXT("eyeBlinkRight"), 0.35f}, {TEXT("eyeLookDownLeft"), 0.15f}, {TEXT("eyeLookDownRight"), 0.15f}, {TEXT("mouthPressLeft"), 0.15f}, {TEXT("mouthPressRight"), 0.15f}, {TEXT("mouthShrugLower"), 0.15f}, {TEXT("mouthLeft"), 0.10f}}},
		// Tired: drooping lids, the inner brows up, the jaw loose.
		{"Tired", {{TEXT("eyeBlinkLeft"), 0.50f}, {TEXT("eyeBlinkRight"), 0.50f}, {TEXT("browInnerUp"), 0.35f}, {TEXT("mouthFrownLeft"), 0.15f}, {TEXT("mouthFrownRight"), 0.15f}, {TEXT("jawOpen"), 0.06f}}},
		// Determined: the brows set low, the eyes narrowed, the lips pressed firm (FACS 4+7+24).
		{"Determined", {{TEXT("browDownLeft"), 0.45f}, {TEXT("browDownRight"), 0.45f}, {TEXT("eyeSquintLeft"), 0.30f}, {TEXT("eyeSquintRight"), 0.30f}, {TEXT("mouthPressLeft"), 0.50f}, {TEXT("mouthPressRight"), 0.50f}, {TEXT("jawForward"), 0.10f}, {TEXT("noseSneerLeft"), 0.10f}, {TEXT("noseSneerRight"), 0.10f}}},
		// Shocked: everything up and open: brows, lids, jaw (FACS 1+2+5+27).
		{"Shocked", {{TEXT("browInnerUp"), 1.00f}, {TEXT("browOuterUpLeft"), 1.00f}, {TEXT("browOuterUpRight"), 1.00f}, {TEXT("eyeWideLeft"), 1.00f}, {TEXT("eyeWideRight"), 1.00f}, {TEXT("jawOpen"), 0.65f}, {TEXT("mouthFunnel"), 0.25f}, {TEXT("mouthStretchLeft"), 0.20f}, {TEXT("mouthStretchRight"), 0.20f}}},
		// Flirty: a soft smile, lids lowered, a glance down, the outer brows up.
		{"Flirty", {{TEXT("mouthSmileLeft"), 0.45f}, {TEXT("mouthSmileRight"), 0.45f}, {TEXT("eyeSquintLeft"), 0.30f}, {TEXT("eyeSquintRight"), 0.30f}, {TEXT("eyeBlinkLeft"), 0.20f}, {TEXT("eyeBlinkRight"), 0.20f}, {TEXT("browOuterUpLeft"), 0.25f}, {TEXT("browOuterUpRight"), 0.25f}, {TEXT("eyeLookDownLeft"), 0.15f}, {TEXT("eyeLookDownRight"), 0.15f}, {TEXT("mouthRollLower"), 0.15f}}},
		// Crying: the inner brows high, the corners pulled down and out, the chin trembling up, the eyes squeezed (FACS 1+4+6+15+17).
		{"Crying", {{TEXT("browInnerUp"), 0.90f}, {TEXT("browDownLeft"), 0.20f}, {TEXT("browDownRight"), 0.20f}, {TEXT("mouthFrownLeft"), 0.60f}, {TEXT("mouthFrownRight"), 0.60f}, {TEXT("mouthStretchLeft"), 0.40f}, {TEXT("mouthStretchRight"), 0.40f}, {TEXT("eyeSquintLeft"), 0.50f}, {TEXT("eyeSquintRight"), 0.50f}, {TEXT("mouthLowerDownLeft"), 0.30f}, {TEXT("mouthLowerDownRight"), 0.30f}, {TEXT("mouthShrugLower"), 0.40f}, {TEXT("jawOpen"), 0.15f}}},
	};
	for (const FEntry& Entry : Entries)
	{
		if (FCStringAnsi::Strcmp(Entry.Name, Name) == 0)
		{
			return Entry.Curves;
		}
	}
	return {};
}

/** What a face says to whoever it looks at (colony::LookFeel, docs/design/looks-between-people.md), laid over the captured face.
 *  Kept small: the rules give each 0 to about 0.9 of these. */
inline const FPawnArkitWeight PawnFeelWarm[] = {  // A friend: the corners up, the cheeks and the lower lids with them (a smile that reaches the eyes).
	{TEXT("mouthSmileLeft"), 0.55f}, {TEXT("mouthSmileRight"), 0.55f}, {TEXT("cheekSquintLeft"), 0.40f}, {TEXT("cheekSquintRight"), 0.40f}, {TEXT("eyeSquintLeft"), 0.25f}, {TEXT("eyeSquintRight"), 0.25f}, {TEXT("mouthDimpleLeft"), 0.12f}, {TEXT("mouthDimpleRight"), 0.12f}, {TEXT("browInnerUp"), 0.12f}};
inline const FPawnArkitWeight PawnFeelLove[] = {  // Its partner: softer and wider, the lids a little heavy.
	{TEXT("mouthSmileLeft"), 0.60f}, {TEXT("mouthSmileRight"), 0.60f}, {TEXT("cheekSquintLeft"), 0.45f}, {TEXT("cheekSquintRight"), 0.45f}, {TEXT("eyeSquintLeft"), 0.35f}, {TEXT("eyeSquintRight"), 0.35f}, {TEXT("eyeBlinkLeft"), 0.08f}, {TEXT("eyeBlinkRight"), 0.08f}, {TEXT("mouthDimpleLeft"), 0.15f}, {TEXT("mouthDimpleRight"), 0.15f}, {TEXT("browInnerUp"), 0.25f}};
inline const FPawnArkitWeight PawnFeelCurious[] = {  // A stranger: the brows lift, the lips close.
	{TEXT("browInnerUp"), 0.40f}, {TEXT("browOuterUpLeft"), 0.35f}, {TEXT("browOuterUpRight"), 0.35f}, {TEXT("eyeWideLeft"), 0.15f}, {TEXT("eyeWideRight"), 0.15f}, {TEXT("mouthPressLeft"), 0.10f}, {TEXT("mouthPressRight"), 0.10f}};
inline const FPawnArkitWeight PawnFeelUneasy[] = {  // Stared at: the inner ends of the brows up and drawn together, the lips pressed and pulled to one side.
	{TEXT("browInnerUp"), 0.45f}, {TEXT("browDownLeft"), 0.25f}, {TEXT("browDownRight"), 0.25f}, {TEXT("eyeSquintLeft"), 0.15f}, {TEXT("eyeSquintRight"), 0.15f}, {TEXT("mouthPressLeft"), 0.40f}, {TEXT("mouthPressRight"), 0.40f}, {TEXT("mouthStretchLeft"), 0.20f}, {TEXT("mouthStretchRight"), 0.20f}, {TEXT("mouthFrownLeft"), 0.20f}, {TEXT("mouthFrownRight"), 0.20f}, {TEXT("mouthRollLower"), 0.20f}, {TEXT("mouthLeft"), 0.10f}};
inline const FPawnArkitWeight PawnFeelDislike[] = {  // A rival: hard eyes, the lip tight on one side.
	{TEXT("browDownLeft"), 0.35f}, {TEXT("browDownRight"), 0.35f}, {TEXT("eyeSquintLeft"), 0.35f}, {TEXT("eyeSquintRight"), 0.35f}, {TEXT("mouthDimpleRight"), 0.45f}, {TEXT("noseSneerRight"), 0.25f}, {TEXT("mouthPressLeft"), 0.25f}, {TEXT("mouthPressRight"), 0.25f}, {TEXT("mouthFrownLeft"), 0.15f}, {TEXT("mouthFrownRight"), 0.15f}};
inline const FPawnArkitWeight PawnFeelAfraid[] = {  // Brows up and together, the eyes wide, the lips drawn back.
	{TEXT("browInnerUp"), 0.80f}, {TEXT("browOuterUpLeft"), 0.35f}, {TEXT("browOuterUpRight"), 0.35f}, {TEXT("browDownLeft"), 0.20f}, {TEXT("browDownRight"), 0.20f}, {TEXT("eyeWideLeft"), 0.70f}, {TEXT("eyeWideRight"), 0.70f}, {TEXT("mouthStretchLeft"), 0.45f}, {TEXT("mouthStretchRight"), 0.45f}, {TEXT("mouthLowerDownLeft"), 0.15f}, {TEXT("mouthLowerDownRight"), 0.15f}, {TEXT("jawOpen"), 0.12f}};
inline const FPawnArkitWeight PawnFeelDisgust[] = {  // The nose wrinkles, the upper lip goes up, the corners down.
	{TEXT("noseSneerLeft"), 0.70f}, {TEXT("noseSneerRight"), 0.70f}, {TEXT("mouthUpperUpLeft"), 0.50f}, {TEXT("mouthUpperUpRight"), 0.50f}, {TEXT("mouthFrownLeft"), 0.40f}, {TEXT("mouthFrownRight"), 0.40f}, {TEXT("browDownLeft"), 0.45f}, {TEXT("browDownRight"), 0.45f}, {TEXT("cheekSquintLeft"), 0.40f}, {TEXT("cheekSquintRight"), 0.40f}, {TEXT("eyeSquintLeft"), 0.35f}, {TEXT("eyeSquintRight"), 0.35f}, {TEXT("mouthShrugUpper"), 0.25f}, {TEXT("mouthShrugLower"), 0.20f}};
inline const FPawnArkitWeight PawnFeelConcern[] = {  // One of their own is hurt: the inner brows high, the mouth soft and down.
	{TEXT("browInnerUp"), 0.70f}, {TEXT("browDownLeft"), 0.15f}, {TEXT("browDownRight"), 0.15f}, {TEXT("eyeWideLeft"), 0.10f}, {TEXT("eyeWideRight"), 0.10f}, {TEXT("mouthFrownLeft"), 0.35f}, {TEXT("mouthFrownRight"), 0.35f}, {TEXT("mouthPressLeft"), 0.15f}, {TEXT("mouthPressRight"), 0.15f}, {TEXT("mouthShrugLower"), 0.15f}, {TEXT("jawOpen"), 0.03f}};
inline TArrayView<const FPawnArkitWeight> PawnFeelCurves(colony::LookFeel Feel)
{
	switch (Feel)
	{
	case colony::LookFeel::Warm: return PawnFeelWarm;
	case colony::LookFeel::Love: return PawnFeelLove;
	case colony::LookFeel::Curious: return PawnFeelCurious;
	case colony::LookFeel::Uneasy: return PawnFeelUneasy;
	case colony::LookFeel::Dislike: return PawnFeelDislike;
	case colony::LookFeel::Afraid: return PawnFeelAfraid;
	case colony::LookFeel::Disgust: return PawnFeelDisgust;
	case colony::LookFeel::Concern: return PawnFeelConcern;
	default: return {};
	}
}

/** How long the pain face holds after a hit (game seconds), and how fast the faces come and go. */
constexpr float PawnPainFaceSeconds = 0.6f;
constexpr float PawnPainFaceIn = 0.06f;
constexpr float PawnPainFaceOut = 0.2f;
constexpr float PawnAngryFaceIn = 0.3f;
constexpr float PawnAngryFaceOut = 0.8f;
/** The angry face stays this long after the last swing, block or lock-on, so it does not flicker between blows. */
constexpr float PawnAngryHoldSeconds = 4.0f;
