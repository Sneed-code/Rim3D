#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Entity.h"

#include "ExecutionSubsystem.generated.h"

class AActor;
class APlayerController;
class ASimPawnActor;
class UPhysicsHandleComponent;
class USimSubsystem;
namespace colony { struct Event; struct ThingView; }

/**
 * Executions on screen (sneed 2026-12-24, docs/design/executions.md): the sim says who kills whom and moves the killer to the spot
 * where a whole recorded blow lands by itself (colony::Executions). Both bodies are drawn as always: the killer plays the blow as in
 * any fight, the victim lies limp or crawls, and is physics' from the moment it dies or a foot holds it down. This tells the sim how the drawn bodies lie,
 * and has the blood and the jolt as the blade lands, the player's X key (a tap or a hold) and the camera that looks for a clear view.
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

	/** The X key beside someone who can be executed: true while it is this one's (a tap is quick, a hold is long). */
	bool HandleKey(APlayerController& PC);
	/** What the key would do now, for the label over the body; empty: nothing. */
	FString GetPrompt() const;
	/** The hold so far, 0 to 1. */
	float GetHoldShare() const;
	/** The camera of the player's own execution, laid over the usual one: false when it has nothing to say. */
	bool BlendCamera(FVector& Location, FRotator& Rotation, float& Fov, float DeltaTime);

	/** How the head falls that an execution took off; false: not from an execution. */
	bool GetFling(colony::Entity Victim, FVector& Out) const;

	// For the smoke test.
	int32 GetBeats() const { return Beats; }
	int32 GetJolts() const { return Jolts; }
	/** Bodies held down under a foot, and how often one of them struggled there. */
	int32 GetPins() const { return Pins; }
	int32 GetStruggles() const { return Struggles; }
	/** How near the outer half of the drawn blade came to the drawn neck (a spear's point: to the ribs) as it landed last, cm; -1: never. */
	float GetMissCm() const { return MissCm; }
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

	/** A living body held down: Unreal's physics has it from the moment the foot lands. One soft hold where the foot stands, another where
	 *  the spear is in it; between them it moves as it can. */
	struct FHeldDown
	{
		colony::Entity Killer = colony::kNoEntity;
		colony::Entity Victim = colony::kNoEntity;
		bool bAwake = false;
		bool bFoot = false;       // the holds are on
		bool bSpear = false;
		bool bSpearWanted = false;
		FVector SpearAt = FVector::ZeroVector;
		float Seconds = 0.0f;
		float NextStruggle = 0.0f;
		float Lift = -1.0f;       // seconds since the spear began to come out, which takes the body up with it a little; below 0: not yet
	};

	void OnSimEvent(const colony::Event& Event);
	void HoldDown(const colony::Event& Event);
	void UpdateHeldDown(float DeltaTime);
	void LetGo();
	/** Where the point of the weapon in its hands is drawn. */
	bool GetPoint(colony::Entity Killer, FVector& Out) const;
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

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	UPROPERTY(Transient)
	TObjectPtr<UPhysicsHandleComponent> FootHold;
	UPROPERTY(Transient)
	TObjectPtr<UPhysicsHandleComponent> SpearHold;
	FHeldDown Held;                     // one at a time: the one nearest the player's own
	int32 Pins = 0;
	int32 Struggles = 0;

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
	int32 Jolts = 0;
	float MissCm = -1.0f;
	float MissSeconds = 0.0f;
	colony::Entity MissBy = colony::kNoEntity;
	colony::Entity MissOf = colony::kNoEntity;
	FVector MissAt = FVector::ZeroVector;
	FVector MissMiddle = FVector::ZeroVector;
	FVector MissTip = FVector::ZeroVector;
	bool bMissSwept = false;
	bool bMissRibs = false;
	int32 CameraFrames = 0;
	int32 BlockedFrames = 0;
};
