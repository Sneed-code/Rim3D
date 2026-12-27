#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Entity.h"
#include "ColonySim/ExecutionFit.h"

#include <vector>

#include "ExecutionSubsystem.generated.h"

class APlayerController;
class ASeveredPieceActor;
class ASimPawnActor;
class USimSubsystem;
namespace colony { struct Event; struct ThingView; }

/**
 * Executions on screen (sneed 2026-12-24, docs/design/executions.md): the sim says who kills whom, puts the two of them together and
 * has them play one scene of two clips; from the moment it is dead the victim is physics'. This tells the sim how the drawn bodies lie,
 * leads the killer's hands the last few centimetres to this very body (colony::execfit), and has the blood and the jolt as the weapon
 * lands, a head that is cut off held up and tossed, the player's X key and the camera that looks for a clear view.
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

	/** The X key beside someone who can be executed: true while it is this one's. */
	bool HandleKey(APlayerController& PC);
	/** What the key would do now, for the label over the body; empty: nothing. */
	FString GetPrompt() const;
	/** What the killer's clip that plays now meets and holds; null: it plays none. */
	const colony::execfit::Contacts* GetContacts(const colony::ThingView& Killer) const;
	/** Its weapon is driven down with both fists round the shaft (a spear into a back), not swung. */
	bool DrivesShaft(const colony::ThingView& Killer) const;
	/** How far the killer's hands go from where the clip has them (`Mine`), world cm; false: nowhere. */
	bool GetHandShift(const colony::ThingView& Killer, const colony::pairfit::Body& Mine, colony::execfit::Shift& Out) const;
	/** The camera of the player's own execution, laid over the usual one: false when it has nothing to say. */
	bool BlendCamera(FVector& Location, FRotator& Rotation, float& Fov, float DeltaTime);

	/** How the head falls that an execution took off; false: not from an execution. */
	bool GetFling(colony::Entity Victim, FVector& Out) const;

	// For the smoke test.
	int32 GetBeats() const { return Beats; }
	int32 GetJolts() const { return Jolts; }
	/** How near the drawn weapon came to the place it is meant for on the drawn body, the worst of the blows of the player's last one, cm; -1: never. */
	float GetMissCm() const { return MissWorst; }
	/** How often a head was held up by the hand that had it, and tossed. */
	int32 GetHeadsHeld() const { return HeadsHeld; }
	int32 GetHeadsTossed() const { return HeadsTossed; }
	int32 GetCameraFrames() const { return CameraFrames; }
	int32 GetBlockedFrames() const { return BlockedFrames; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** A blow the body still has to feel: it goes limp a frame or two after it dies. */
	struct FJolt
	{
		FVector At = FVector::ZeroVector;
		FVector Push = FVector::ZeroVector;
		float Left = 0.4f;
	};
	/** How the sim was last told a body lies. */
	struct FTold
	{
		FVector2D Head = FVector2D::ZeroVector;
		FVector Neck = FVector::ZeroVector;
		bool bOnBack = false;
	};
	struct FLast
	{
		int64 Step = -1;
		FVector Along = FVector::ForwardVector;  // the way the blow went, level
	};

	void OnSimEvent(const colony::Event& Event);
	/** A head in somebody's hand. */
	struct FHeadHeld
	{
		TWeakObjectPtr<ASeveredPieceActor> Head;
		FTransform InHand = FTransform::Identity;
		FVector Last = FVector::ZeroVector;
		FVector Speed = FVector::ZeroVector;
		float In = 0.0f;  // 0 to 1: from where it was cut off into the hand
	};
	void UpdateHeads(float DeltaTime);
	void ReadContacts();
	/** The place on the drawn victim that this move's weapon is meant for. */
	bool GetMark(const colony::ThingView& Killer, FVector& Out) const;
	void Beat(const colony::Event& Event);
	void TellHowBodiesLie(const USimSubsystem& Bridge);
	void UpdateJolts(float DeltaTime);
	void MeasureMiss(float DeltaTime);
	bool PickView(const ASimPawnActor& Killer, const ASimPawnActor& Victim, const FVector& Usual, const FVector& Middle);
	float ViewClear(const FVector& Eye, const ASimPawnActor& Killer, const ASimPawnActor& Victim) const;

	TWeakObjectPtr<USimSubsystem> BridgeSource;
	FDelegateHandle EventHandle;

	TMap<uint32, FJolt> Pending;        // by victim
	TMap<uint32, FLast> LastBeat;       // by victim
	TMap<uint32, FTold> Told;

	TMap<uint32, FHeadHeld> Heads;      // by killer
	int32 HeadsHeld = 0;
	int32 HeadsTossed = 0;

	std::vector<colony::execfit::Contacts> Contacts;  // in the order of the sim's moves
	const void* ContactsOf = nullptr;                 // the defs they were read from

	bool bKeyTaken = false;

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
	int32 Jolts = 0;
	float MissCm = -1.0f;      // of the blow that is falling
	float MissWorst = -1.0f;
	int32 MissBlow = -1;
	FVector MissMiddle = FVector::ZeroVector;
	FVector MissTip = FVector::ZeroVector;
	bool bMissSwept = false;
	int32 CameraFrames = 0;
	int32 BlockedFrames = 0;
};
