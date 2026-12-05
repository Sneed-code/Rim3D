#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "AnimalSubsystem.h"
#include "MachineWreck.h"

#include "ColonySim/Entity.h"

#include "AnimalActor.generated.h"

class USimAnimalSubsystem;
class USimSubsystem;
class USkeletalMeshComponent;
class UPoseableMeshComponent;
class UAnimSequence;
namespace colony { struct ThingView; }

/** What an animal is doing, from the snapshot (the sim has no pose of its own). */
enum class ESimAnimalPose : uint8
{
	Idle,
	Walk,
	Gallop,
	Eat,
	Sleep,
	Dead,
	Attack,  // a melee strike (models with an Attack clip), played once
	Shoot    // a shot (models with a Shoot clip), played once
};

/**
 * One sim animal on screen. Like ASimPawnActor it has no movement or collision: USimAnimalSubsystem
 * puts it where the sim says every frame. The body is a skeletal mesh playing one of the model's
 * clips (idle, walk, gallop, eat, death) as a single-node animation, so it needs no animation
 * blueprint. See docs/design/animal-life.md and assets/animal_art.json.
 */
UCLASS(NotBlueprintable)
class RIM3D_API ASimAnimalActor : public AActor
{
	GENERATED_BODY()

public:
	ASimAnimalActor();

	void Setup(const FSimAnimalModel& InModel, float InArtScale, colony::Entity InThing);

	/** Moves, turns, picks the pose and scales the animal to the sim's blended state. */
	void UpdateFromSim(const USimSubsystem& Bridge, const colony::ThingView& Now, const colony::ThingView* Before, float DeltaTime, int32 Speed);

	void SetDetail(ESimAnimalDetail InDetail);

	colony::Entity GetThing() const { return Thing; }
	ESimAnimalDetail GetDetail() const { return Detail; }
	ESimAnimalPose GetPose() const { return Pose; }
	USkeletalMeshComponent* GetBody() const { return Body; }
	/** The clip playing now (null before the first update). */
	/** About how long the drawn body is, nose to tail, in cm (for the tests). */
	float GetDrawLengthCm() const;
	const UAnimSequence* GetClip() const;
	/** A war machine with a procedural rig (MachineRig.h): the drawn body (the skeletal one then only runs the clips,
	 *  hidden), and its rig state; null and unready for the rest. */
	UPoseableMeshComponent* GetPosed() const { return Posed; }
	const FSimMachineRigState& GetRigState() const { return RigState; }
	/** A rigged war machine's muzzle now (world), where its shots start; false for the rest. */
	bool GetMuzzleLocation(FVector& Out) const;
	/** The scale the body is drawn at (model scale from the art table, life stage, body size). */
	float GetDrawScale() const { return DrawScale; }

	/** A war machine knocked by a blow or a shot (sneed 2026-12-03): its body rocks away from the hit and settles. */
	void Jolt(const FVector& Direction, float Strength);
	/** Machine breakdowns drawn (for the smokes). */
	int32 GetBreakdowns() const { return Breakdowns; }

	/** The Quaternius meshes' forward axis is this many degrees off the actor's (+X); other models set their own. */
	static constexpr float kMeshYawOffset = -90.0f;

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USkeletalMeshComponent> Body;

	UPROPERTY()
	TObjectPtr<UPoseableMeshComponent> Posed;

	FSimMachineRigState RigState;

	void SetPose(ESimAnimalPose NewPose, float PlayRate);
	/** Turns the mesh to face forward, or onto its side for a dead model with no death clip. */
	void PlaceBody(bool bOnSide);
	/** For a `"fit": "pose"` model: sets ArtScale from the skeleton's reach in the idle pose. */
	void FitToPose(float InArtScale);

	FSimAnimalModel Model;
	colony::Entity Thing = colony::kNoEntity;
	ESimAnimalDetail Detail = ESimAnimalDetail::Near;
	ESimAnimalPose Pose = ESimAnimalPose::Idle;
	bool bPlaced = false;
	bool bPoseSet = false;
	float ArtScale = 1.0f;
	float DrawScale = 1.0f;
	/** For a `"recentre"` model: the middle of its skeleton across the ground in the idle pose (mesh space, cm), which
	 *  the body is moved back by so it stands over the actor; zero for the rest. */
	FVector PoseCentre = FVector::ZeroVector;
	/** True while the body lies on its side (PlaceBody). */
	bool bBodyOnSide = false;
	/** The body's place under the actor: zero, or back by PoseCentre at the drawn scale. */
	FVector BodyOffset(const FQuat& Facing) const;
	float Yaw = 0.0f;
	/** A flying machine's height above the ground now (cm), easing to its def's `flight.height`. */
	float HoverCm = 0.0f;
	bool bArmedSeen = false;
	float SwimLiftCm = 0.0f;
	/** Game time a one-shot fight clip (Attack, Shoot) began, and how long it lasts; -1 for none under way. */
	float OneShotStart = -1.0f;
	float OneShotLength = 0.0f;
	/** The strike or leap clip SetPose plays for the Attack pose this time (one of several), and strikes so far. */
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> OneShotClip;
	int32 StrikeCount = 0;
	/** Half the posed skeleton's size at scale 1 (a pose-fitted model), else zero: the mesh's bounds are used. */
	FVector PoseHalfSize = FVector::ZeroVector;
	/** The rock from blows (degrees pitch and roll) and how fast it swings back (Jolt). */
	FVector2D JoltAngle = FVector2D::ZeroVector;
	FVector2D JoltSpeed = FVector2D::ZeroVector;
	/** A rigged machine's pose cross-fade (sneed 2026-12-03: "they don't move properly"): the posed bones (component
	 *  space) when its clip last changed, faded out over MachinePoseBlendSeconds so a walk never snaps to a stand. */
	TArray<FTransform> BlendFrom;
	float BlendLeft = 0.0f;
	bool bPoseChanged = false;
	/** Seconds to the next spit of sparks and smoke from a badly hurt machine; whether its breakdown was drawn. */
	float DamageFxIn = 0.0f;
	bool bBrokenDown = false;
	int32 Breakdowns = 0;
	/** The machine's limp time (a stutter in its walk when badly hurt). */
	float LimpClock = 0.0f;
	void UpdateMachine(const colony::ThingView& Now, const FVector& Location, float DeltaTime, bool bTeleported);
	/**
	 * A dead war machine is a wreck (sneed 2026-12-03, MachineWreck.h): it blows apart (random limbs and big parts thrown
	 * off with sparks), its pose freezes and it topples and drops until what is left lies on the ground, solid; carried
	 * (X), the chassis rides on the carrier's back and the last limbs fall off. False while it is not a wreck.
	 */
	bool UpdateWreck(const USimSubsystem& Bridge, const colony::ThingView& Now, const FVector& Location, float GameDelta, bool bTeleported);
	FSimMachineWreck Wreck;
	bool bWrecked = false;
	bool bWreckCarried = false;
	/** The wreck's turn as it falls: about this axis (world, level), from its standing rotation, Angle degrees of Target. */
	FQuat WreckBase = FQuat::Identity;
	FVector WreckAxis = FVector::ForwardVector;
	float WreckAngle = 0.0f;
	float WreckTarget = 0.0f;
	float WreckSpin = 0.0f;
	/** How far below (minus) or above the sim's place its origin is drawn (cm), and how fast it is falling. */
	float WreckDrop = 0.0f;
	float WreckFall = 0.0f;
	/** Carried: the chassis's middle in actor space, and the actor's transform when the lift began. */
	FVector WreckCoreLocal = FVector::ZeroVector;
	/** What is carried, in the actor's space as it lay when lifted (MachineWreck RestBox). */
	FBox WreckCoreBox = FBox(ForceInit);
	/** How far behind the carrier's middle the front of a carried wreck rides, cm (the back of a torso is about 15). */
	static constexpr double WreckBackGapCm = 20.0;
	FTransform WreckCarryFrom;
	int32 LimbsThrown = 0;
	/** A hive insect (defs race.chitinid, sneed 2026-12-04): -1 not looked at yet, 0 no, 1 yes. Its death throws off limbs
	 *  and wings in yellow ichor (the wreck path without sparks), and its chitin is tinted its hive's colour once. */
	int8 InsectState = -1;
	bool bChitinTinted = false;
	/** The hive colour its chitin slots were given (for the smoke test), and seconds of the field bubble owed. */
	FLinearColor ChitinColour = FLinearColor::White;
	float FieldDebt = 0.0f;
	void TintChitin(const USimSubsystem& Bridge, const colony::ThingView& Now);
public:
	FLinearColor GetChitinColour() const { return ChitinColour; }
	bool IsChitinTinted() const { return bChitinTinted; }
	/** Limbs a wreck has thrown off (for the smokes), and whether it is a wreck now. */
	int32 GetLimbsThrown() const { return LimbsThrown; }
	bool IsWreck() const { return bWrecked; }
	/** Carried on someone's back now, and how big what is carried is (its longest side, cm; 0 before a lift). */
	bool IsWreckCarried() const { return bWreckCarried; }
	float GetWreckCarriedSizeCm() const { return WreckCoreBox.IsValid ? static_cast<float>(WreckCoreBox.GetSize().GetMax()) : 0.0f; }
	/** Where a wreck and its core are drawn now (for the smokes' notes). */
	FString GetWreckDebug() const;
private:
	float MachineLimpRate(const colony::ThingView& Now, float DeltaTime);
};
