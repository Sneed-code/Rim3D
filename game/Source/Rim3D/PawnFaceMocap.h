#pragma once

#include "CoreMinimal.h"

/**
 * Live faces from facial motion capture (sneed 2026-11-26: "add all the motion capture facial expressions i want
 * realism"; docs/design/faces-mocap.md). Cosmetic, Unreal side only.
 *
 * The clips are real actors' faces captured as Apple ARKit's 52 blendshape curves (the BEAT dataset: speakers telling
 * stories in eight emotions, recorded with an iPhone's face tracking), cut and packed by tools/face_mocap.py into
 * assets/face_mocap/clips.json. A body built with ARKit's own 52 face shapes (`Face_AK_<curve>`, MakeHuman's faceunits01
 * pack, sneed 2026-12-01: "meta-human level of emotions") plays each curve on its own shape, one to one; on an older body
 * assets/face_mocap/arkit_map.json's "map" says how much of each MakeHuman morph (the 34 expression units `Face_<Unit>`,
 * left and right halves of the mouth units, cheek puff) each curve drives. A person's face plays clips of the emotion the sim gives them (mood, talking, a mental break, fighting, pain,
 * sleep, death) one after another, eased between. Talking, the face is the actor's as captured; otherwise (sneed
 * 2026-12-02: the actors "basically talk and distort the face ... only convey the emotions") it is a living face: the
 * emotion's made expression with the actor's blinks, glances and brow movements, and no lips moving.
 */
class FPawnFaceMocapLibrary
{
public:
	static constexpr int32 Channels = 52;

	struct FClip
	{
		FString Name;
		FName Emotion;
		int32 Frames = 0;
		TArray<uint8> Data;  // Frames x Channels, 0..255 = 0..1
		float Mean[Channels] = {};  // each curve's average over the take (its brows' resting height)
	};
	struct FDrive
	{
		int32 Morph = 0;  // into Morphs
		float Weight = 0.0f;
	};
	/** The morph a curve's own ARKit face shape has on the creator bases: "Face_AK_jawOpen". */
	static FName DirectMorph(const FString& Curve) { return FName(*(TEXT("Face_AK_") + Curve)); }
	/** Whether a body carries the ARKit face shapes (then the curves drive them one to one). */
	static bool HasDirectShapes(const class USkeletalMesh* Mesh);

	/** The library, read once from assets/face_mocap (empty if the files are missing). */
	static const FPawnFaceMocapLibrary& Get();

	bool IsLoaded() const { return Clips.Num() > 0 && Morphs.Num() > 0; }
	/** Whether the curves can be laid on a face (the curve names and the map were read), clips or not. */
	bool CanDrive() const { return ChannelNames.Num() == Channels; }
	float Fps = 30.0f;
	TArray<FString> ChannelNames;
	TArray<FClip> Clips;
	TMap<FName, TArray<int32>> ByEmotion;
	TArray<FName> Morphs;                // every morph the curves drive
	TArray<FDrive> Drives[Channels];     // per ARKit curve, onto MakeHuman's units (older bodies)
	FName Direct[Channels];              // per ARKit curve, its own shape (Face_AK_<curve>)
	float Gain[Channels];                // per ARKit curve on its own shape: "gainAll" times its "gain" in the map
	float CaptureGain = 1.0f;            // the capture's curves are first scaled by this ("captureGain")
	float MaxDirect = 1.6f;              // the most an ARKit shape is pushed ("maxWeight"; MakeHuman's units stop at 1)
	TSet<FName> DirectSet;
	/** The most a morph may be set to: MaxDirect for an ARKit shape, 1 for anything else. */
	float Ceiling(FName Morph) const { return DirectSet.Contains(Morph) ? MaxDirect : 1.0f; }
	/** A curve's gain on its own shape, by name (1 if unknown). */
	float GainOf(const TCHAR* Curve) const { const int32 c = ChannelNames.IndexOfByKey(FString(Curve)); return c == INDEX_NONE ? 1.0f : Gain[c]; }
	TMap<FName, TArray<float>> EmotionCurves;  // per emotion, its made expression as Channels curves (PawnEmotionExpression)
	bool FromCapture[Channels] = {};     // the curves a living face takes straight from the capture: blinks and glances
	bool BrowMotion[Channels] = {};      // the brow curves, whose movement about their resting height a living face keeps
	static constexpr float BrowMotionShare = 0.5f;
	static constexpr float LivingSway = 0.1f;        // a living face's expression breathes this much either way ...
	static constexpr float LivingSwaySeconds = 4.3f; // ... over this long
	int32 ChannelIndex(const TCHAR* Name) const { return ChannelNames.IndexOfByKey(FString(Name)); }

	/** Curves (Channels of them, 0..1) times Amount as morph weights, added into Out: each on its own shape when bDirect,
	 *  else through the map onto MakeHuman's units. */
	void CurvesToMorphs(const float* Curves, bool bDirect, float Amount, TMap<FName, float>& Out) const;
	/** Adds made curves (by ARKit name) times Amount into Curves. */
	void AddNamedCurves(TArrayView<const struct FPawnArkitWeight> Named, float Amount, float* Curves) const;
	/** The skin's wrinkles from curves: forehead (brows up), brow furrow, smile, nose (custom primitive data 8 to 11). */
	FVector4f Wrinkles(const float* Curves) const;
	/** A living face (sneed 2026-12-02: no talking, only the emotion): the emotion's made expression, swaying a little
	 *  over Time (Phase sets where in the sway), with the take's blinks and glances and its brows' movement, as the
	 *  capture's own curves at frame At (written into Out, Channels of them, before captureGain like the capture). */
	void EmotionFrame(FName Emotion, const FClip& Clip, float At, float Time, float Phase, float* Out) const;

private:
	void Load();
};

/** One face's player: which clip of which emotion, where in it, the eased curves. */
struct FPawnFacePlayer
{
	FName Emotion;
	bool bTalking = false;
	int32 Clip = INDEX_NONE;
	float Time = 0.0f;
	float SinceChange = 99.0f;
	float Curves[FPawnFaceMocapLibrary::Channels] = {};
	bool bStarted = false;

	/** Moves on by Delta seconds playing Emotion (a clip of it; neutral if there is none) and eases the curves: talking,
	 *  the actor's whole face as captured (lips moving); otherwise a living face (EmotionFrame), no lips moving. */
	void Tick(float Delta, FName WantEmotion, bool bWantTalking, FRandomStream& Random);
	/** The curves now, times Amount, added into Out (Channels of them). */
	void AddCurves(float* Out, float Amount) const;
};

/**
 * The character screen's expression viewer (sneed 2026-11-30: "an option in character creator that shows all the facial
 * expressions we have ... the animation will be a loop until its de selected ... it will do the expression in full with
 * all variations, then naturally revert back to neutral then repeat a moment later"). One expression shown over and over:
 * eased in from a still face, held, eased back out, a rest, again. A creator expression (face units and weights) holds
 * at full with a blink in it; a captured emotion plays its next take each time round, so every take of it is seen.
 */
struct FPawnFacePreview
{
	static constexpr float InSeconds = 0.5f;
	static constexpr float HoldSeconds = 1.8f;      // a creator expression's hold
	static constexpr float TakeSeconds = 4.0f;      // the most of a captured take shown each time round
	static constexpr float OutSeconds = 0.8f;
	static constexpr float RestSeconds = 1.0f;

	/** Shows a creator expression (morph name, weight), or stops with an empty list. Same list again: carries on. */
	void ShowUnits(const TArray<TPair<FName, float>>& Units);
	/** Shows a captured emotion's takes one after another (assets/face_mocap). */
	void ShowCaptured(FName Emotion);
	void Stop();
	bool IsOn() const { return bOn; }
	/** Moves on by Delta real seconds and adds the face now: a creator expression's morphs into Out (by morph name), a
	 *  captured take's curves into Curves (Channels of them). */
	void Tick(float Delta, TMap<FName, float>& Out, float* Curves);
	/** Times round so far, and how far into the current one (0 still .. 1 full), for tests. */
	int32 GetLoops() const { return Loops; }
	float GetAmount() const { return Amount; }

private:
	float HoldFor() const;
	bool bOn = false;
	bool bCaptured = false;
	TArray<TPair<FName, float>> Units;
	FName Emotion;
	int32 Take = 0;
	int32 Loops = 0;
	float Time = 0.0f;
	float Amount = 0.0f;
};
