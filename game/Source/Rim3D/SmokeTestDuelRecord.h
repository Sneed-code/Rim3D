#pragma once

// The duel recorder (smoke `duel -DuelRecord`, sneed 2026-11-29: "can you actually look at how it operates"): plays the
// duel the way sneed does, through real key and mouse-button presses into the player controller (lock on, walk in, a
// light combo, guard, a charged heavy, a tapped heavy, running and leaping attacks, jump attacks, a roll, the impale on a
// poise-broken opponent, the hack and the impale at the downed and a blow at the corpse), and keeps every frame as a JPEG
// plus one line of numbers per frame (where the hips, head, hand and feet of both fighters and the camera are, which clip
// plays, what the sim says) in Saved/Smoke/duel/rec. Run it with -BENCHMARK -FPS=30 so every frame is 1/30 s of game time.
//
// -DuelLunges (sneed 2026-12-10: the lunges "reset at the end"): another script, the thrust (wheel click) of every weapon
// kind (a one-handed sword, a mace, a two-handed sword, the zeushammer, two weapons dual wielded), each from standing and
// walking in (on through the recovery, which the walk cancels), with three seconds held still after it, so the frames and numbers show where the body ends up and whether
// anything jumps back. The opponent stands and takes it. Extra columns: both feet and the left hand.
//
// -DuelClips (sneed 2026-12-10: "the body never clips the body"): every weapon kind with a jump pack on, a light combo,
// a strong attack and a thrust each, the opponent standing; extra columns per arm: how deep it sank into its own body as
// animated, as drawn after the body-clear fix, the elbow's swing and how far the hand moved (MakeHumanAnimInstance::GetBodyClip).

#include "CoreMinimal.h"
#include "InputCoreTypes.h"

#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "UObject/WeakObjectPtr.h"

class UWorld;
class USimSubsystem;

class FDuelRecorder
{
public:
	explicit FDuelRecorder(const FString& InFolder, bool bInLunges = false, bool bInClips = false);
	~FDuelRecorder();

	/** One frame of the script and of the recording. True once the script has run out. */
	bool Tick(UWorld* World, USimSubsystem& Bridge, colony::Entity Me, colony::Entity Foe, TArray<FString>& Notes);

	int32 GetFrames() const { return Frames; }
	bool CheckPlants(TArray<FString>& Notes) const;

private:
	enum class EOp : uint8
	{
		Tap,         // press Key, let go after Arg seconds
		Down,        // press and hold Key
		Up,          // let go of Key
		Approach,    // hold W until within Arg metres of the opponent (at most 3 s)
		BreakPoise,  // the opponent's poise breaks now (it reels: the next press is the impale)
		DownFoe,     // blows to the opponent's head until it is downed
		WearTorso,   // cuts to the downed opponent's torso until the sword's impale would kill it
		HealFoe,     // the opponent back to full health
		Mark,        // a label in the log
		RunAt,       // hold sprint and W, and once within Arg metres of the opponent press attack for Hold seconds (at most 3 s)
		Arm,         // -DuelLunges: the weapons in Label ("A" or "A+B", Things defNames) in your hands, no shield, both set 5 m apart
		ThrustAt,    // -DuelLunges: walk in (W) until within Arg metres, press the thrust; Hold > 0 keeps walking that long after
	};
	struct FStep
	{
		float At = 0.0f;
		EOp Op = EOp::Mark;
		FKey Key;
		float Arg = 0.0f;
		FString Label;
		float Hold = 0.08f;
	};
	void Press(UWorld* World, const FKey& Key, bool bDown);
	void OnCaptured(int32 Width, int32 Height, const TArray<FColor>& Colors);
	void OnSimEvent(const colony::Event& Event);

	FString Folder;
	TArray<FStep> Steps;
	int32 Next = 0;
	float Clock = 0.0f;
	int32 Frames = 0;
	int32 CaptureIndex = -1;
	bool bOwnRequest = false;
	FDelegateHandle CaptureHandle;
	TArray<TPair<float, FKey>> Releases;
	TSet<FKey> Held;
	float ApproachUntil = -1.0f;
	float ApproachWithin = 0.0f;
	float RunUntil = -1.0f;
	float RunWithin = 0.0f;
	float RunHold = 0.08f;
	float DownUntil = -1.0f;
	float WearUntil = -1.0f;
	float LastBlowAt = -1.0f;
	int32 LegBlows = 0;
	FString Label;
	TArray<FString> Lines;
	int32 DamageSeen = 0;
	TWeakObjectPtr<USimSubsystem> Hooked;
	FDelegateHandle EventHandle;
	colony::Entity MeId = colony::kNoEntity;
	colony::Entity FoeId = colony::kNoEntity;
	FString SimNotes;  // what the sim said since the last frame: refused orders, swings, hits
	bool bLunges = false;
	bool bClips = false;  // -DuelClips: every weapon's light combo, strong attack and thrust with a jump pack on
	struct FPlant
	{
		FVector Ankle = FVector::ZeroVector;
		FVector Ball = FVector::ZeroVector;
		float Since = -1.0f;
	};
	FPlant Plants[2];
	FString PlantClip;
	float PlantTime = -1.0f;
	int32 PlantSamples = 0;
	double WorstSlide = 0.0;
	FString SlideWhere;
	bool bEnabledDual = false;
	bool bQueueThird = false;
	bool bSawDual = false;
	bool bSawThird = false;
	float ThrustUntil = -1.0f;
	float ThrustWithin = 0.0f;
	float ThrustWalkOn = 0.0f;
};
