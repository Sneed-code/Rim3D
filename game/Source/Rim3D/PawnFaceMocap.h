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
 * sleep, death) one after another, eased between, with blinks, glances and every small movement the actor made. While
 * not talking, the mouth curves are turned down (the actors were talking) so a quiet face only breathes and blinks.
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
		bool bWhole = false; // played as made, mouth too, while not talking (MetaHuman's loops have no talking in them)
		TArray<int8> Rig;    // MetaHuman's takes: Frames x RigControls, what the curves lost (mh_rig_clips.json, /127)
	};
	struct FDrive
	{
		int32 Morph = 0;  // into Morphs
		float Weight = 0.0f;
	};
	/** The morph a curve's own ARKit face shape has on the creator bases: "Face_AK_jawOpen". */
	static FName DirectMorph(const FString& Curve) { return FName(*(TEXT("Face_AK_") + Curve)); }
	/** MetaHuman's version of an emotion ("mh_anger"), if mh_clips.json has it; else the emotion itself. */
	FName MetaHumanEmotion(FName Emotion) const
	{
		const FName Mh(*(TEXT("mh_") + Emotion.ToString()));
		const TArray<int32>* Takes = ByEmotion.Find(Mh);
		return Takes && !Takes->IsEmpty() ? Mh : Emotion;
	}
	/** Whether a body carries the ARKit face shapes (then the curves drive them one to one). */
	static bool HasDirectShapes(const class USkeletalMesh* Mesh);
	/** MetaHuman's version of a curve's shape (tools/makehuman/mh_faceshapes.py): "Face_MH_jawOpen". */
	static FName MetaHumanMorph(const FString& Curve) { return FName(*(TEXT("Face_MH_") + Curve)); }
	/** Whether a body carries MetaHuman's face shapes (the "MetaHuman face shapes" tick box, docs/design/faces-mocap.md). */
	static bool HasMetaHumanShapes(const class USkeletalMesh* Mesh);
	/** "MetaHuman face shapes" ticked: every ARKit shape in Weights (Face_AK_<curve>) moved onto MetaHuman's version where
	 *  the body has it, at MetaHuman's own strength ("mhGain" in arkit_map.json, 1 by default: the rig's full move at
	 *  curve 1) instead of the faceunits gain. Done last, so the capture, the made faces, the previews and the fight
	 *  faces all reach the new shapes the same way. */
	void ToMetaHumanShapes(const class USkeletalMesh* Mesh, TMap<FName, float>& Weights) const;

	/** MetaHuman's whole face rig on our head (tools/makehuman/mh_facerig.py, assets/face_mocap/mh_rig.json; the
	 *  "FULL METAHUMAN FACE RIG" tick box, docs/design/faces-mocap.md): a morph per MetaHuman face control
	 *  (Face_MR_<control>), a morph per corrective expression the controls make together (Face_MC_<n>), in-between
	 *  shapes for controls that swing in an arc (Face_MI_<control>) and cross shapes for pairs that turn the same joint
	 *  (Face_MX_<a>_<b>). */
	struct FRigControl
	{
		FName Morph;           // Face_MR_<control>, None if it moves our head too little to have one
		FName Between;         // Face_MI_<control>, None if it moves in a straight enough line
		bool bTurnsEye = false; // turns an eyeball: left alone, the eye material turns the iris instead (PawnEyes.h)
	};
	struct FRigPsd
	{
		FName Morph;           // Face_MC_<n>
		TArray<TPair<int32, float>> In;  // (control, weight): the corrective is the product of control times weight
	};
	TArray<FRigControl> RigControls;
	TArray<TPair<int32, float>> RigArkit[Channels];  // per ARKit curve, the controls it moves and how far (MetaHuman's mapping)
	TArray<FRigPsd> RigPsds;
	struct FRigCross
	{
		FName Morph;           // Face_MX_<a>_<b>: two controls turning the same joint, both at full, minus each alone
		int32 A = 0;
		int32 B = 0;
	};
	TArray<FRigCross> RigCross;
	bool HasRig() const { return RigControls.Num() > 0; }
	/** Whether a body carries the whole face rig's shapes. */
	static bool HasMetaHumanRig(const class USkeletalMesh* Mesh);
	/** "Full MetaHuman face rig" ticked: every ARKit shape in Weights (Face_AK_<curve>) turned into MetaHuman's face
	 *  controls, plus Extra (per control, what an expression take of MetaHuman's own adds that ARKit has no shape for;
	 *  may be null), and laid on as MetaHuman's rig does it: each control's shape, its in-between, and every corrective
	 *  expression the controls make together. Falls back to ToMetaHumanShapes on a body without the rig's shapes. */
	void ToMetaHumanRig(const class USkeletalMesh* Mesh, TMap<FName, float>& Weights, const TArray<float>* Extra) const;
	/** The rig's controls for Weights' ARKit shapes (as ToMetaHumanRig works them out), for tests. */
	void RigControlsFor(const TMap<FName, float>& Weights, const TArray<float>* Extra, TArray<float>& Out) const;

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
	FName DirectMh[Channels];            // per ARKit curve, MetaHuman's version of it (Face_MH_<curve>)
	float MhGain[Channels];              // per ARKit curve on MetaHuman's version ("mhGain" in the map, default 1)
	float Gain[Channels];                // per ARKit curve on its own shape: "gainAll" times its "gain" in the map
	float CaptureGain = 1.0f;            // the capture's curves are first scaled by this ("captureGain")
	float MaxDirect = 1.6f;              // the most an ARKit shape is pushed ("maxWeight"; MakeHuman's units stop at 1)
	TSet<FName> DirectSet;
	/** The most a morph may be set to: MaxDirect for an ARKit shape and an animal head's share of one, 1 for anything else. */
	float Ceiling(FName Morph) const { return DirectSet.Contains(Morph) ? MaxDirect : 1.0f; }
	/** A curve's gain on its own shape, by name (1 if unknown). */
	float GainOf(const TCHAR* Curve) const { const int32 c = ChannelNames.IndexOfByKey(FString(Curve)); return c == INDEX_NONE ? 1.0f : Gain[c]; }
	float Quiet[Channels];               // the curve's share while not talking (1 for the eyes and brows)
	int32 ChannelIndex(const TCHAR* Name) const { return ChannelNames.IndexOfByKey(FString(Name)); }

	/** Curves (Channels of them, 0..1) times Amount as morph weights, added into Out: each on its own shape when bDirect,
	 *  else through the map onto MakeHuman's units. */
	void CurvesToMorphs(const float* Curves, bool bDirect, float Amount, TMap<FName, float>& Out) const;
	/** Adds made curves (by ARKit name) times Amount into Curves. */
	void AddNamedCurves(TArrayView<const struct FPawnArkitWeight> Named, float Amount, float* Curves) const;
	/** The skin's wrinkles from curves: forehead (brows up), brow furrow, smile, nose (custom primitive data 8 to 11). */
	FVector4f Wrinkles(const float* Curves) const;

private:
	void Load();
	void LoadRig(const FString& Folder);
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

	/** Moves on by Delta seconds playing Emotion (a clip of it; neutral if there is none) and eases the curves. */
	void Tick(float Delta, FName WantEmotion, bool bWantTalking, FRandomStream& Random);
	/** The curves now, times Amount, added into Out (Channels of them). */
	void AddCurves(float* Out, float Amount) const;
	/** MetaHuman's take's own controls beyond the curves (FClip::Rig), eased the same, times Amount, added into Out
	 *  (sized to the rig's controls). */
	void AddRig(TArray<float>& Out, float Amount) const;
	TArray<float> Rig;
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
	 *  captured take's curves into Curves (Channels of them), and a MetaHuman take's controls beyond the curves into Rig
	 *  (if given; sized to the rig's controls). */
	void Tick(float Delta, TMap<FName, float>& Out, float* Curves, TArray<float>* Rig = nullptr);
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
