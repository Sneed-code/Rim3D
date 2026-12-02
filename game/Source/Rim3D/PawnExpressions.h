#pragma once

#include "CoreMinimal.h"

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

/** Angry (FACS 4+5+7+23+24): brows hard down, a hard stare (upper lids up, lower lids tight), nostrils flared up, lips
 *  pressed together and a little rolled in, the corners down, the jaw set forward. */
inline const FPawnArkitWeight PawnExpressionAngry[] = {
	{TEXT("browDownLeft"), 0.95f}, {TEXT("browDownRight"), 0.95f},
	{TEXT("eyeSquintLeft"), 0.28f}, {TEXT("eyeSquintRight"), 0.28f}, {TEXT("eyeWideLeft"), 0.15f}, {TEXT("eyeWideRight"), 0.15f},
	{TEXT("cheekSquintLeft"), 0.30f}, {TEXT("cheekSquintRight"), 0.30f}, {TEXT("noseSneerLeft"), 0.60f}, {TEXT("noseSneerRight"), 0.60f},
	{TEXT("mouthPressLeft"), 0.85f}, {TEXT("mouthPressRight"), 0.85f}, {TEXT("mouthRollLower"), 0.30f}, {TEXT("mouthRollUpper"), 0.15f},
	{TEXT("mouthFrownLeft"), 0.50f}, {TEXT("mouthFrownRight"), 0.50f}, {TEXT("mouthUpperUpLeft"), 0.20f}, {TEXT("mouthUpperUpRight"), 0.20f},
	{TEXT("jawForward"), 0.20f}};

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
		{"Angry", {{TEXT("browDownLeft"), 1.00f}, {TEXT("browDownRight"), 1.00f}, {TEXT("eyeSquintLeft"), 0.28f}, {TEXT("eyeSquintRight"), 0.28f},
			{TEXT("eyeWideLeft"), 0.20f}, {TEXT("eyeWideRight"), 0.20f}, {TEXT("cheekSquintLeft"), 0.30f}, {TEXT("cheekSquintRight"), 0.30f},
			{TEXT("noseSneerLeft"), 0.65f}, {TEXT("noseSneerRight"), 0.65f}, {TEXT("mouthPressLeft"), 0.85f}, {TEXT("mouthPressRight"), 0.85f},
			{TEXT("mouthRollLower"), 0.30f}, {TEXT("mouthRollUpper"), 0.15f}, {TEXT("mouthFrownLeft"), 0.55f}, {TEXT("mouthFrownRight"), 0.55f},
			{TEXT("mouthUpperUpLeft"), 0.25f}, {TEXT("mouthUpperUpRight"), 0.25f}, {TEXT("jawForward"), 0.20f}}},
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
		// Contempt (FACS R12A+R14A): one corner pulled up and back into a dimple, the lids a little heavy, the chin up.
		// Not on the creator's list; the living contempt face (PawnEmotionExpression) wears it.
		{"Contempt", {{TEXT("mouthSmileRight"), 0.40f}, {TEXT("mouthDimpleRight"), 0.50f}, {TEXT("mouthPressRight"), 0.15f},
			{TEXT("noseSneerRight"), 0.15f}, {TEXT("cheekSquintRight"), 0.15f}, {TEXT("eyeSquintLeft"), 0.15f}, {TEXT("eyeSquintRight"), 0.20f},
			{TEXT("eyeBlinkLeft"), 0.15f}, {TEXT("eyeBlinkRight"), 0.15f}, {TEXT("browDownLeft"), 0.15f}, {TEXT("mouthShrugLower"), 0.15f}}},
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

/** The made expression a sim emotion wears on a living face (sneed 2026-12-02: the captured actors "basically talk and
 *  distort the face ... find better ones that only convey the emotions"): the captured talk is kept only for talking;
 *  otherwise the face is this expression, alive with the actor's own blinks, glances and brow movements
 *  (FPawnFaceMocapLibrary::EmotionFrame). Neutral has none (a calm face). */
inline const char* PawnEmotionExpression(FName Emotion)
{
	static const FName Happiness(TEXT("happiness")), Anger(TEXT("anger")), Sadness(TEXT("sadness")), Fear(TEXT("fear")),
		Surprise(TEXT("surprise")), Disgust(TEXT("disgust")), Contempt(TEXT("contempt"));
	return Emotion == Happiness ? "Smile" : Emotion == Anger ? "Angry" : Emotion == Sadness ? "Sad" : Emotion == Fear ? "Afraid"
		: Emotion == Surprise ? "Surprised" : Emotion == Disgust ? "Disgusted" : Emotion == Contempt ? "Contempt" : nullptr;
}

/** How long the pain face holds after a hit (game seconds), and how fast the faces come and go. */
constexpr float PawnPainFaceSeconds = 0.6f;
constexpr float PawnPainFaceIn = 0.06f;
constexpr float PawnPainFaceOut = 0.2f;
constexpr float PawnAngryFaceIn = 0.3f;
constexpr float PawnAngryFaceOut = 0.8f;
/** The angry face stays this long after the last swing, block or lock-on, so it does not flicker between blows. */
constexpr float PawnAngryHoldSeconds = 4.0f;
