#pragma once

#include "CoreMinimal.h"

class UAnimSequence;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * How each gun reloads, as drawn (docs/design/reloading.md): `assets/gun_reloads.json`, which
 * tools/astra_guns/gun_reloads.py makes from the rigged guns. A gun's reload is a list of steps; each names where the
 * other hand is and the clip its loose parts (magazine, bolt, cylinder, cover) follow. The sim decides when a reload
 * starts, how long it takes and when the rounds are in; this only says what it looks like at a moment.
 *
 * Points and part transforms are in the gun's own frame: cm, +x along the barrel, +y right, +z up.
 */
namespace GunReloads
{
	/** One part's (or hand point's) motion through a clip. */
	struct FTrack
	{
		TArray<float> Times;
		TArray<FVector> Places;
		TArray<FQuat> Turns;  // empty: never turns
		TArray<bool> Shown;   // empty: always there
		FVector PlaceAt(float Time) const;
		FQuat TurnAt(float Time) const;
		bool ShownAt(float Time) const;
	};
	struct FSound
	{
		float At = 0.0f;
		FString Cue;
	};
	struct FClip
	{
		FString Name;
		float Seconds = 0.0f;
		TMap<int32, FTrack> Parts;  // by index in FGun::Parts
		TMap<FString, FTrack> Points;
		TArray<FSound> Sounds;
	};
	enum class EHand : uint8
	{
		Grip,   // the other hand on its own grip
		Point,  // on one of the gun's marked points
		Away,   // off the gun, at the pouch
	};
	struct FStep
	{
		float Seconds = 0.0f;
		int32 Clip = INDEX_NONE;
		EHand Hand = EHand::Grip;
		FString Point;
		bool bLoop = false;  // once for each round missing
		int32 Need = 0;      // only when this many are missing
		int32 Source = 0;    // its place in the written plan (a repeated step is written once)
	};
	/** Where the body's reload motion must be when: the gun's seconds and a mark of the body motion. */
	struct FBodyKey
	{
		float At = 0.0f;
		FString Mark;
	};
	struct FPlan
	{
		TArray<FStep> Steps;
		TArray<FBodyKey> Body;
		bool IsValid() const { return !Steps.IsEmpty(); }
	};
	struct FGun
	{
		TArray<FString> Parts;
		TArray<bool> PartsAtRest;  // shown before anything has moved (a stripper clip or spent cases are not)
		TMap<FString, FVector> Points;
		TArray<FClip> Clips;
		FPlan Tactical;
		FPlan Empty;
		FPlan Cycle;  // a pump or a bolt worked after each shot
		int32 LastShot = INDEX_NONE;  // the clip whose end is how the gun stands when it has run dry
		FString Drop;  // what its magazine sounds like on the ground (AG_MagDrop_<this>_<surface>); empty: none falls
		/** The part that lies along the bolt, for the hand that works it. */
		int32 BoltPart = INDEX_NONE;
	};
	/** A body's motion for a kind of gun: the clip and the seconds of its marks, or a stretch of it that repeats. */
	struct FBody
	{
		FString Clip;
		TMap<FString, float> Marks;
		bool bLoops = false;
		float LoopFrom = 0.0f;
		float LoopTo = 0.0f;
	};

	/** This gun's reload, or null if it has none of its own. The file is read once. */
	const FGun* Find(const FString& Def);
	const FBody* FindBody(const FString& Family);

	/** A plan's steps with the repeated ones written out for `Missing` rounds, and how long that takes. */
	void Expand(const FPlan& Plan, int32 Missing, TArray<FStep>& Out, float& OutSeconds);

	struct FPart
	{
		FTransform Pose = FTransform::Identity;
		bool bShown = true;
	};
	/** The gun and hands at a moment of a reload. */
	struct FPose
	{
		TArray<FPart> Parts;
		/** The other hand: how much it is on the gun (0 at the pouch) and where, and how much of that is its own grip (its
		 *  place is then HandAt measured from the grip's marked point). */
		float HandOn = 1.0f;
		FVector HandAt = FVector::ZeroVector;
		float GripShare = 1.0f;
		/** The hand that holds the gun goes to the bolt: how much, and where. */
		float BoltHand = 0.0f;
		FVector BoltAt = FVector::ZeroVector;
		int32 Step = INDEX_NONE;
		float StepShare = 0.0f;
	};
	/** `GripAt`: where the other hand holds this gun. */
	void Evaluate(const FGun& Gun, const TArray<FStep>& Steps, bool bRanDry, float Time, const FVector& GripAt, FPose& Out);

	/** Whether any step has the hand that holds the gun work the bolt. */
	bool UsesBoltHand(const FGun& Gun, const TArray<FStep>& Steps);
	/** Whether this one does. */
	bool IsBoltStep(const FGun& Gun, const FStep& Step);
	/** Every place on the gun the other hand goes to in these steps, its own grip left out. */
	void HandPlaces(const FGun& Gun, const TArray<FStep>& Steps, const FVector& GripAt, TArray<FVector>& Out);
	/** Seconds into the body's clip at `Time` seconds of a plan that takes `Seconds`. */
	float BodyTime(const FBody& Body, const FPlan& Plan, float Time, float Seconds);
	/** Whether a part leaves with the hand: a magazine, its rounds, a belt box, loose rounds. */
	bool IsCarried(const FString& Part);
}

/** What a pawn's reload looks like now (UWeaponDrawSubsystem, WeaponDrawReload.cpp). */
struct FReloadDraw
{
	const GunReloads::FGun* Gun = nullptr;
	const GunReloads::FPlan* Plan = nullptr;
	TArray<GunReloads::FStep> Steps;
	uint32 Weapon = 0;
	bool bOn = false;      // a reload, or the bolt worked after a shot, is being drawn
	bool bCycle = false;   // the latter
	bool bRanDry = false;
	bool bParts = false;   // the gun is drawn in pieces now
	bool bDropped = false;
	bool bRide = false;    // the gun rides in the hand of the body's motion
	uint32 NoRide = 0;     // the weapon this body's other hand could not reach while riding: held at its place from then on
	TArray<FVector> Places;  // where on the gun the other hand goes in this reload
	float Seconds = 0.0f;  // the gun's motion at its own pace
	float Share = 0.0f;    // of the sim's reload that is done, smoothed
	float Time = 0.0f;     // seconds into the gun's motion
	float CycleRate = 1.0f;
	int32 ShotsDrawn = 0;
	GunReloads::FPose Pose;
	TWeakObjectPtr<UStaticMeshComponent> Component;
	TWeakObjectPtr<UStaticMesh> WholeBody;
	TArray<TWeakObjectPtr<UStaticMeshComponent>> Parts;  // by index in Gun->Parts
	TWeakObjectPtr<UAnimSequence> BodyClip;
	float BodyClipTime = 0.0f;
};
