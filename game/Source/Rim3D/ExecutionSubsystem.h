#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Entity.h"
#include "ColonySim/ExecutionFit.h"
#include "ColonySim/Unclip.h"

#include <vector>

#include "ExecutionSubsystem.generated.h"

class APlayerController;
class ASeveredPieceActor;
class ASimPawnActor;
class USimSubsystem;
namespace colony { struct Event; struct MotionView; struct ThingView; }

/** Where one of the two is at this frame, between the sim's last two steps. */
struct FExecutionPlace
{
	bool bKiller = false;
	colony::Entity With = colony::kNoEntity;
	const colony::MotionView* Motion = nullptr;
	float Seconds = 0.0f;  // into the motion
	float Yaw = 0.0f;
};

/**
 * Executions on screen (sneed 2026-12-24, docs/design/executions.md): the sim says who kills whom, where both stand and how far
 * the move is (colony::Executions); the bodies play the captured pair of motions (ASimPawnActor), and this has what is between
 * them: the weapon's path through the victim (colony::execfit, the code the previews run), the blood, sparks and glow of each
 * moment, the head held up and tossed, the player's X key (a tap or a hold) and the camera that looks for a clear view.
 *
 * Console: Execution.Camera 0 keeps the usual camera.
 */
UCLASS()
class RIM3D_API UExecutionSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	static UExecutionSubsystem* Get(const UWorld* World);
	/** The two are held together and their motion plays: from the moment the killer takes hold. */
	static bool IsPlaying(const colony::ThingView& View);
	static bool GetPlace(const USimSubsystem& Bridge, const colony::ThingView& View, FExecutionPlace& Out);

	/** The weapon in the killer's fist: `ReachCm` from the grip to its far end, `BehindCm` behind the grip. `OutSlid`: how far back along
	 *  it the fists hold it, `OutWeight` its way into and out of the move. False: this motion moves none. */
	bool GetWeapon(const ASimPawnActor& Killer, const colony::ThingView& View, float ReachCm, float BehindCm, colony::execfit::Weapon& Out, float& OutSlid, float& OutWeight);
	/** Both hands are on the victim (dragged clear, or no weapon in the move): what it holds is put away meanwhile. */
	bool HandsFull(const colony::ThingView& View) const;
	/** What the other hand holds the victim by (side 0 left, 1 right): the wrist's place and how much; 0: nothing. */
	float GetHand(const ASimPawnActor& Killer, const colony::ThingView& View, int32 Side, FVector& OutWrist) const;
	/** The weapon as drawn last, as solids for the no-clipping rule of the killer (`bKiller`) or of the victim. */
	void GetWeaponTubes(colony::Entity Killer, bool bKiller, std::vector<colony::unclip::Tube>& Out) const;

	/** The X key beside someone who can be executed: true while it is this one's (a tap is quick, a hold is long). */
	bool HandleKey(APlayerController& PC);
	/** What the key would do now, for the label over the body; empty: nothing. */
	FString GetPrompt() const;
	/** The hold so far, 0 to 1. */
	float GetHoldShare() const;
	/** The camera of the player's own execution, laid over the usual one: false when it has nothing to say. */
	bool BlendCamera(FVector& Location, FRotator& Rotation, float& Fov, float DeltaTime);

	/** A piece that just came off: the head is taken in the fist, or is no more. True if this one has it. */
	bool TakePiece(ASeveredPieceActor& Piece, ASimPawnActor& From, colony::Entity Victim, uint16 Bit);
	/** How a head that is not held is let fall; false: not from an execution. */
	bool GetFling(colony::Entity Victim, FVector& Out) const;

	// For the smoke test.
	int32 GetBeats() const { return Beats; }
	int32 GetHeadsHeld() const { return HeadsHeld; }
	int32 GetHeadsTossed() const { return HeadsTossed; }
	int32 GetCameraFrames() const { return CameraFrames; }
	int32 GetBlockedFrames() const { return BlockedFrames; }
	int32 GetWeaponFrames() const { return WeaponFrames; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FWeaponShown
	{
		FVector Grip = FVector::ZeroVector;
		FVector Way = FVector::ForwardVector;
		float Reach = 0.0f;
		float Behind = 0.0f;
		float Off = 0.0f;       // from the right fist to the left, along it; 0: one hand
		bool bHeavyHead = false;
		float Touching = 0.0f;
		int64 Step = -1;
	};
	struct FHeldHead
	{
		TWeakObjectPtr<ASeveredPieceActor> Piece;
		FVector Up = FVector::UpVector;       // in the piece's own space
		FVector Face = FVector::ForwardVector;
		float CrownCm = 12.0f;                // from its middle to where the fist has the hair
		float Seconds = 0.0f;
		float Scale = 1.0f;
	};
	struct FLast
	{
		FString Cue;
		int64 Step = -1;
		FVector Along = FVector::ForwardVector;  // the way the blow went, level
		colony::Entity Killer = colony::kNoEntity;
	};

	void OnSimEvent(const colony::Event& Event);
	void Beat(const colony::Event& Event);
	void TellHowBodiesLie(const USimSubsystem& Bridge);
	void UpdateHeads(float DeltaTime);
	void DropHead(colony::Entity Killer, bool bToss);
	const colony::execfit::Book& GetBook() const;
	bool FrameOf(const ASimPawnActor& Killer, const colony::ThingView& View, FExecutionPlace& Place, const colony::execfit::Track*& Track,
		colony::execfit::Frame& Out, std::vector<colony::execfit::V3>& Joints) const;
	bool PickView(const ASimPawnActor& Killer, const ASimPawnActor& Victim, const FVector& Usual, const FVector& Middle);
	float ViewClear(const FVector& Eye, const ASimPawnActor& Killer, const ASimPawnActor& Victim) const;

	TWeakObjectPtr<USimSubsystem> BridgeSource;
	FDelegateHandle EventHandle;
	mutable colony::execfit::Book Book;
	mutable const void* BookFor = nullptr;

	TMap<uint32, FWeaponShown> Shown;   // by killer
	TMap<uint32, FHeldHead> Heads;      // by killer
	TMap<uint32, FLast> LastBeat;       // by victim
	TMap<uint32, FVector> Told;         // how a body was last said to lie: head x, y; z 1 on its back

	double KeyDownAt = -1.0;
	bool bKeyTaken = false;
	colony::Entity KeyOver = colony::kNoEntity;

	bool bCameraWanted = false;
	bool bCameraSkipped = false;
	bool bViewPicked = false;
	colony::Entity CameraFor = colony::kNoEntity;
	float CameraBlend = 0.0f;
	float CameraSeconds = 0.0f;
	float BlockedSeconds = 0.0f;
	float LieSeconds = 0.0f;
	double ViewYaw = 0.0;               // degrees round the middle
	double ViewDistance = 230.0;
	double ViewLift = 60.0;
	FVector CameraAt = FVector::ZeroVector;
	FVector CameraMiddle = FVector::ZeroVector;

	int32 Beats = 0;
	int32 HeadsHeld = 0;
	int32 HeadsTossed = 0;
	int32 CameraFrames = 0;
	int32 BlockedFrames = 0;
	int32 WeaponFrames = 0;
};
