#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "AircraftSubsystem.h"
#include "AnimalSubsystem.h"
#include "IceHold.h"
#include "MachineWreck.h"

#include "ColonySim/Entity.h"

#include "AnimalActor.generated.h"

class USimAnimalSubsystem;
class USimSubsystem;
class USkeletalMeshComponent;
class UPoseableMeshComponent;
class UPointLightComponent;
class UMaterialInstanceDynamic;
class UAnimSequence;
namespace colony { struct AnimalLook; struct ThingView; }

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
	Shoot,   // a shot (models with a Shoot clip), played once
	Hit,     // a flinch as a blow or shot lands (models with a Hit clip), played once
	Stunned, // shut down by an EMP or a hack (the Astra machines' Stunned loop, else the idle)
	Alert,   // standing to fight, or an animal with its head up (the Idle_Alert loop, else the idle)
	Work,    // a worker machine at its job (its Work, Work_High, Work_Sow or Mine loop; AnimalActorWork.cpp)
	Rest,    // an animal lying about (its Rest clip, else the idle)
	Trot,    // between a walk and a gallop (models with a Trot clip)
	LieDown, // an animal lying down to sleep or rest (models with a LieDown clip), played once
	WakeUp,  // and getting up again (WakeUp), played once
	Roar,    // roaring at what it is about to charge (Roar), played once
	Look,    // standing about: sniffing the ground, calling (Sniff, Call), played once
	Drink,   // at the water (its Drink clip, else the eating one)
	Sit,     // a tame dog or cat sitting (its Sit clip, else the idle)
	Petted   // enjoying a stroke (its Petted clip, else the idle)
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
	/** How far the camera is (cm), for how finely its saddle is drawn. */
	void SetTackDistance(double DistanceCm) { TackDistance = DistanceCm; }
	/** Its saddle and its reins now, null while it wears none (docs/design/riding.md "Tack"). */
	USkeletalMeshComponent* GetTack() const { return TackPart; }
	USkeletalMeshComponent* GetReins() const { return ReinsPart; }

	colony::Entity GetThing() const { return Thing; }
	/** The same animal under its number on the next tile (docs/design/joined-world.md). */
	void Renumber(colony::Entity NewThing) { Thing = NewThing; }
	ESimAnimalDetail GetDetail() const { return Detail; }
	ESimAnimalPose GetPose() const { return Pose; }
	USkeletalMeshComponent* GetBody() const { return Body; }
	/** Where its rider sits this frame (docs/design/riding.md): at the sim's place and heading for it, moved with its back as
	 *  its clip moves that. The same frame a machine's rider gets. False before it is drawn, or for one nobody rides. */
	bool GetRideSeat(const USimSubsystem& Bridge, UAircraftSubsystem::FRiderSeat& Out) const;
	/** Goods packed on it, or the harness it draws a wagon in (docs/design/convoys.md): drawn on its own pose, as its saddle is.
	 *  Null takes them off. */
	void SetGoods(USkeletalMesh* Piece);
	/** Those pieces made for its model (tools/wagon/fit_packs.py), null for a model that has none. */
	USkeletalMesh* GetGoodsMesh(bool bHarness) const;
	/** Its mouth as it is drawn (world), for whoever it holds: at the hinge of its jaw, x along the snout, y to the right across
	 *  it, z up from the jaw to the snout, all turning with its head. OutLips: how far (cm) the gap between the lips is to
	 *  each side and over the hinge. False for a model with no `mouth` in the art table. */
	bool GetMouth(FTransform& OutMouth, FVector2D& OutLips) const;
	/** The clip playing now (null before the first update). */
	/** About how long the drawn body is, nose to tail, in cm (for the tests). */
	float GetDrawLengthCm() const;
	const UAnimSequence* GetClip() const;
	/** A war machine with a procedural rig (MachineRig.h): the drawn body (the skeletal one then only runs the clips,
	 *  hidden), and its rig state; null and unready for the rest. */
	UPoseableMeshComponent* GetPosed() const { return Posed; }
	/** Its own build, colour and marks out of its kind's `vary` (docs/design/monster-making.md "No two alike"), always the same for the same `Id`. */
	void SetVary(const FSimVary& Vary, uint32 Id);
	const FSimMachineRigState& GetRigState() const { return RigState; }
	const FSimLegPlant& GetFeet() const { return Feet; }
	/** A rigged war machine's muzzle now (world), where its shots start; false for the rest. */
	bool GetMuzzleLocation(FVector& Out) const;
	/** Where one of its eyes that hurt shines from (world), and how big it is; false for a creature without. */
	bool GetGazeEye(int32 Eye, FVector& Out, float& OutSizeCm) const;
	/** The scale the body is drawn at (model scale from the art table, life stage, body size). */
	float GetDrawScale() const { return DrawScale; }

	/** A war machine knocked by a blow or a shot (sneed 2026-12-03): its body rocks away from the hit and settles. */
	void Jolt(const FVector& Direction, float Strength);
	/** Its own blow struck something: the clip nearly stops for a moment (StrikeDrive.h). */
	void LandBlow() { SinceStruck = 0.0f; }
	/** The Astra machines' extra clips and the clips with sounds keyed to them (for the smokes). */
	int32 GetExtraClipCount() const { return Model.Extra.Num(); }
	int32 GetClipSoundRoleCount() const { return Model.Sounds.ByRole.Num(); }
	/** Machine breakdowns drawn (for the smokes). */
	int32 GetBreakdowns() const { return Breakdowns; }
	/** The Astra machines' state loops wanted now, bits of EMechLoop (UpdateMechLoops; for the smokes). */
	uint32 GetMechLoopsWanted() const { return MechLoopsWanted; }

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
	/** Its feet, planted by rule (docs/design/insect-motion.md); unready for a model without `rig.legs`. */
	FSimLegPlant Feet;
	bool bFeetTried = false;
	bool bFeetPlaced = false;

	void SetPose(ESimAnimalPose NewPose, float PlayRate);
	/** Turns the mesh to face forward, or onto its side for a dead model with no death clip. */
	void PlaceBody(bool bOnSide);
	/** For a `"fit": "pose"` model: sets ArtScale from the skeleton's reach in the idle pose. */
	void FitToPose(float InArtScale);

	FSimAnimalModel Model;
	colony::Entity Thing = colony::kNoEntity;
	TSharedPtr<colony::ThingView> DrawnView;  // the sim's view of it as last drawn: what began since then is seen from this
	void DrawFromSim(const USimSubsystem& Bridge, const colony::ThingView& Now, const colony::ThingView* Before, float DeltaTime, int32 Speed);
	/** On its way out of a rift (docs/design/void-rift.md): sets Climb, Yaw, RisingFoot and RisingLean, and where its body is. False when it isn't. */
	bool PlaceRising(const USimSubsystem& Bridge, const colony::ThingView& Now, const colony::ThingView* Before, FVector& Location);
	FSimClimbOut Climb;
	FTransform RisingFoot;                    // where it will stand
	FRotator RisingLean = FRotator::ZeroRotator;
	int64 DrawnHitStep = 0;                   // the sim's step its blow was to land on then
	/** A wreck's share of a push sized for a 240 kg machine (240 / its weight), set when it goes limp. */
	float WreckMassShare = 1.0f;
	ESimAnimalDetail Detail = ESimAnimalDetail::Near;
	ESimAnimalPose Pose = ESimAnimalPose::Idle;
	bool bPlaced = false;
	FIceHold IceHold;  // shut in ice
	/** Its back's move from where the skeleton rests (actor space), a little smoothed so a change of clip doesn't jolt its
	 *  rider. */
	FTransform RideBack = FTransform::Identity;
	bool bRideBackSet = false;
	/** Its saddle and bridle, and its reins: made when it is first saddled. */
	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> TackPart;
	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> GoodsPart;
	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> ReinsPart;
	double TackDistance = 0.0;
	int32 TackLevel = 0;
	/** Saddles and unsaddles it as the sim says, with the reins in its rider's hands or on its neck. */
	void UpdateTack(const USimSubsystem& Bridge, const colony::ThingView& Now);
	/** Draws a piece of tack on the body's pose (none: takes it off). */
	void WearTack(TObjectPtr<USkeletalMeshComponent>& Part, const TCHAR* PartName, USkeletalMesh* Piece);
	void UpdateRideBack(float GameDelta);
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
	float YoungStride = 1.0f;  // times the speeds at which it trots and runs: below 1 for the young
	float HeavyTurnRate = 0.0f;  // degrees a second a heavy animal is turning at
	/** A flying machine's height above the ground now (cm), easing to its def's `flight.height`. */
	float HoverCm = 0.0f;
	bool bArmedSeen = false;
	float SwimLiftCm = 0.0f;
	/** The strike or leap clip SetPose plays for the Attack pose this time (one of several), and strikes so far. */
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> OneShotClip;
	int32 StrikeCount = 0;
	/** A war machine's own moves (docs/design/mech-moves.md): clips played, the clip that follows a long charge, and the wait
	 *  until the next flash of a move that glows while it builds. */
	int32 MechMovesPlayed = 0;
	FString MechMoveFollow;
	float MoveFxIn = 0.0f;
	/** A strike under way: where in its clip (seconds) the blow lands, timed to the sim's hit step (sneed 2026-12-04:
	 *  "the reaper ... just stares then I take damage"); negative for none. */
	float StrikeAtClip = -1.0f;
	float StrikeHitIn = -1.0f;  // game seconds to the hit when the strike was last drawn, < 0 not yet
	/** Whether a one-shot clip (strike, shot, leap, flinch) is playing out over the usual pose. */
	bool bOneShot = false;
	/** Picks the strike clip for the sim's tool and when in it the blow lands. */
	UAnimSequence* PickStrike(const colony::ThingView& Now, float& OutStrikeAt);
	/** Plays a one-shot clip over the usual pose. */
	void PlayOneShot(UAnimSequence* Clip, ESimAnimalPose As);
	/** A living animal's own moments: lying down and getting up, its roar, a sniff or a call as it stands about. */
	void UpdateAnimalMoments(const colony::ThingView& Now, const colony::ThingView* Since, float Moving, float GameDelta);
	/** How fast the leap's clip plays so that it comes down as the sim's spring does. */
	float PounceClipRate(const USimSubsystem& Bridge, const colony::ThingView& Now) const;
	float PounceRate = 1.0f;
	UPROPERTY()
	TObjectPtr<UPointLightComponent> Lamp;
	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> LampSkins;
	float LampLevel = 1.0f;
	float LampGape = 0.0f;
	float LampRest = 0.0f;
	float LampClock = 0.0f;
	float LampShown = -1.0f;
	bool bGrabbing = false;  // its AttackGrab clip is on, kept to the sim's steps
	/** A grab is drawn on a poseable copy of the body: the jaws open as wide as whoever is between them is thick, and when the
	 *  grab ends, on time or cut short, the copy eases from the pose it was in into whatever it does next. */
	UPROPERTY()
	TObjectPtr<UPoseableMeshComponent> Eased;
	TArray<FTransform> EaseFrom;
	float EaseLeft = 0.0f;
	float GapeAge = -1.0f;     // seconds since it let go of someone before the fling, negative: it didn't
	float JawFitDeg = 0.0f;    // opened this much wider (or, for someone small, closed further) than its clip has it
	bool bPreyInJaws = false;
	void DrawGrab(const USimSubsystem& Bridge, const colony::ThingView& Now, bool bGrabNow, float GameDelta);
	void HideEased();
	FString LastStrikeRole;
	/** Seconds until it next sniffs about or calls. */
	float LookIn = 0.0f;
	/** The Astra machines (docs/design/mech-warfare.md): a clip by role (null when the model has none), playing one
	 *  once (false: none), a cue by its state key (aggro, reboot ...) at a bone or the body. */
	UAnimSequence* ExtraClip(const TCHAR* ClipRole) const;
	/** Whether a dog or cat standing idle is sitting just now: it stands a while, sits longer, and gets up again. */
	bool PetSits(float Seconds);
	float PetSitLeft = 0.0f;
	bool bPetSitting = false;
	bool PlayRole(const TCHAR* ClipRole, ESimAnimalPose As);
	void PlayMechCue(const TCHAR* State, FName Bone = NAME_None);
	/** Worker machines (docs/design/worker-mechs.md, AnimalActorWork.cpp): the clip role for the job in hand (none when it
	 *  isn't working or has no such clip), the role it stands, walks or runs in while loaded, the load on a hauler's
	 *  forks, and the sparks, dust and light of the work, timed by the clip's own sound events. */
	FName WorkRole(const colony::ThingView& Now, float Moving) const;
	FName CarryRole(const colony::ThingView& Now, const TCHAR* ClipRole) const;
	float GallopFrom() const;
	void UpdateWorker(const colony::ThingView& Now, const colony::ThingView* Since, float Moving, float DeltaTime);
	void UpdateLoad(const colony::ThingView& Now);
	/** Broken down or destroyed: no load, no weld light. */
	void EndWork();
	void UpdateWorkFx(float DeltaTime);
	/** The clip role SetPose shows in place of the pose's usual clip (none: the usual one), and the one it shows now. */
	FName BodyRole;
	FName ShownRole;
	bool bLifting = false;
	float WorkFxIn = 0.0f;
	UPROPERTY(Transient)
	TObjectPtr<class UStaticMeshComponent> LoadMesh;
	UPROPERTY(Transient)
	TObjectPtr<class UPointLightComponent> WeldLight;
	void PlayCueAt(const FString& Cue, FName Bone);
	/** Sounds keyed to the frames of whatever clip plays now (assets/mech_sounds.json `events`): footsteps, servos,
	 *  shots, impacts, each from its bone. */
	void UpdateClipSounds();
	/** The dome, the hack beam, the EMP pulse clip, stun and its recovery, alert, aggro (MechWarfare.h). */
	void UpdateMechWarfare(const USimSubsystem& Bridge, const colony::ThingView& Now, const colony::ThingView* Since,
		const FVector& Location, float DeltaTime);
	/**
	 * The Astra machines' looping sounds (sneed 2026-12-20, "the mechs' hum and spark sounds still don't play"): the hum
	 * while it is awake, the stunned buzz while an EMP or a hack holds it, the dome's hum while it is up, sparks, then
	 * a leak, then fire as its health falls (as the damage effects), the disruptor's hack warble and the static on what
	 * it hacks. Each is held every frame it is wanted (USoundSubsystem::HoldLoop) and fades when it is not.
	 */
	void UpdateMechLoops(const USimSubsystem& Bridge, const colony::ThingView& Now, const FVector& Location);
	uint32 MechLoopsWanted = 0;
	/** The clip's role by asset, for its sounds (Setup). */
	TMap<const UAnimSequence*, FName> RoleOfClip;
	const UAnimSequence* SoundClip = nullptr;
	float SoundClipTime = 0.0f;
	float HackFxIn = 0.0f;
	/** Half the posed skeleton's size at scale 1 (a pose-fitted model), else zero: the mesh's bounds are used. */
	FVector PoseHalfSize = FVector::ZeroVector;
	/** The rock from blows (degrees pitch and roll) and how fast it swings back (Jolt). */
	FVector2D JoltAngle = FVector2D::ZeroVector;
	FVector2D JoltSpeed = FVector2D::ZeroVector;
	/** Real seconds since its blow struck something (negative: none lately). */
	float SinceStruck = -1.0f;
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
	 * A creature of flesh killed (the Guess; docs/design/monsters.md "Dying"): what the killing blow struck is torn off,
	 * cut open or burst, as the sim says (ThingView::severed). Raw ends are shapes of the shared gore (GoreStump), the
	 * lost part flies as a real piece of it. Loaded already dead, it has its wounds and nothing flies.
	 */
	void TearFlesh(const colony::ThingView& Now, bool bTeleported);
	/** The SeveredBits already drawn on it. */
	uint16 FleshTorn = 0;
	/**
	 * Then it falls limp, as heavy as it is, every joint loose, from the pose it died in and at the speed it had, by the rule for
	 * loose things (ULooseSubsystem::TakePosed), and lies as it came to rest. China falls to pieces instead (BreakHard).
	 */
	void FallDead(const colony::ThingView& Now, const FVector& Away);
	bool bFallen = false;
	int32 DeadFrames = 0;
	bool bFoundDead = false;
	uint32 LimpId = 0;
	/** How many of its bones were gone when it was last taken up: more now, and it lies differently. */
	int32 LimpGone = 0;
	FVector GoingCm = FVector::ZeroVector;
	/** How high a tree's crown was as it died (over its own foot). */
	float CrownStoodCm = 0.0f;
	/** One made of china or wood comes apart (monsters.md "China and wood"), piece by piece as it goes down. */
	void BreakHard(const colony::ThingView& Now, bool bTeleported, float GameDelta);
	/** Throws the piece of it on `Bone` (and what still hangs on that) off, its bits flying. False: it is gone already. */
	bool BreakHardBone(FName Bone, const FVector& Velocity, int32 Bits);
	float HardAge = -1.0f;  // game seconds since it died, -1 while it lives
	int32 HardStage = 0;
	float HardFrom = -1.0f;     // the HardAge its first piece goes at, -1 while it has not struck the ground yet
	float HardStoodCm = 0.0f;   // how high its topmost bone stood
	FString BreakCue;           // what it sounds like as it comes apart (the def's `break` sound)
	TArray<float> HardOrder;    // when each bone lets go, 0 to 1 (BodyShards.h)
	/** Bodies that come apart in lumps of themselves (HardBreak::FallOf): one step of it. */
	void BreakToLumps(const bodyshards::FFall& Fall, bool bBurst);
	/** Where it is on a wall (docs/design/wall-running.md): its place and turn in the world, eased from the sim's steps. */
	bool PlaceOnWall(const colony::ThingView& Now, const colony::ThingView* Before, const FVector& Location, float Alpha, float GameDelta, bool bTeleported);
	bool bOnWall = false;
	/** One that flies (a def's `flight` block) and has a Fly clip: placed and leaned as the sim flies it. False: on its feet. */
	bool PlaceFlying(const colony::ThingView& Now, const colony::ThingView* Before, const FVector& Location, float Alpha, float GameDelta, bool bTeleported);
	/** Which of Fly, Glide, Hover and Dive it is in, and where in it. */
	void PoseFlying(const colony::ThingView& Now, float Alpha, float GameDelta);
	float FlyMiddleCm() const;
	/** Where its landing's clip is now, its feet this close to the ground; -1 while it is still further up than that. */
	float LandingAt(const colony::ThingView& Now, float GameDelta) const;
	bool bFlies = false;
	bool bTouched = false;       // down on its feet this frame: the rest of its landing plays out
	float LandingClipAt = -1.0f;
	FVector2D FlyLean = FVector2D::ZeroVector;  // nose up and right wing down, degrees
	bool bWallLeap = false;
	FTransform WallPlace = FTransform::Identity;
	/** The same place in a flat space of its own, where its feet are planted: as far on as it has run, turned as it has turned. */
	FTransform WallFlat = FTransform::Identity;
	float WallSpeedCm = 0.0f;
	/**
	 * A dead war machine is a wreck (sneed 2026-12-03, MachineWreck.h): it blows apart (random limbs and big parts thrown
	 * off with sparks), its pose freezes and it topples and drops until what is left lies on the ground, solid; carried
	 * (X), the chassis rides on the carrier's back and the last limbs fall off. False while it is not a wreck.
	 */
	bool UpdateWreck(const USimSubsystem& Bridge, const colony::ThingView& Now, const FVector& Location, float GameDelta, bool bTeleported);
	/**
	 * A wreck's fall as a ragdoll (sneed 2026-12-04: "it needs a rag doll corpse ... and it's solid"): the skeletal body,
	 * on the physics asset its import made, goes limp and falls onto an unseen slab laid on the ground under it (the
	 * drawn ground has no collision), then sleeps once it is still. False when the model has no physics bodies (the
	 * old topple is used then).
	 */
	bool StartWreckRagdoll(const USimSubsystem& Bridge, const FVector& Push);
	void PlaceWreckFloor(const USimSubsystem& Bridge, const FVector& Over);
	/** Ends the ragdoll for a lift (X): the pose it lies in moves onto the poseable copy, which the carry moves. */
	void EndWreckRagdoll();
	/** Keeps the slab under a ragdoll that moves (a blast), and puts it to sleep once it lies still. */
	void UpdateWreckRagdoll(const USimSubsystem& Bridge, float GameDelta);
	FTransform WreckBodyRelative;
	/** Diagnostics: where the actor stood when the ragdoll began; logs (once, with a stack) whatever moves it after. */
	FVector WreckActorAt = FVector::ZeroVector;
	bool bWreckMoveLogged = false;
	void OnWreckRootMoved(USceneComponent* Moved, EUpdateTransformFlags Flags, ETeleportType Teleport);
	FVector WreckFloorAnchor = FVector::ZeroVector;
	UPROPERTY()
	TObjectPtr<class UStaticMeshComponent> WreckFloor;
	// While a wreck is helped down its slab has no grip, so feet held by a heavy machine's weight slide out (CollapseWreck).
	UPROPERTY()
	TObjectPtr<class UPhysicalMaterial> WreckSlip;
	bool bWreckSlipping = false;
	bool bWreckRagdoll = false;
	float WreckRagdollSeconds = 0.0f;
	float WreckStillSeconds = 0.0f;
	bool bWreckAsleep = false;
	// How it stood when it died (bodies box top over the slab, cm) and which way was up in its heaviest part's own frame: a wreck that
	// still stands is helped down (CollapseWreck) a few times before it may sleep.
	float WreckStandHeight = 0.0f;
	FVector WreckChassisLocalUp = FVector::UpVector;
	FName WreckChassisBone;
	float WreckChassisHeight = 0.0f;  // its heaviest part over the slab when it died (cm): a belly-down wreck has sunk
	FVector WreckFallWay = FVector::ForwardVector;
	int32 WreckCollapseSteps = 0;
	float WreckGroundZ() const;
	bool IsWreckStillStanding() const;
	void PowerDownWreckJoints();
	void TipWreck(const FVector& Way, float TopSpeed);
	void CollapseWreck();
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
	/** The hive colour its chitin slots were given (for the smoke test). */
	FLinearColor ChitinColour = FLinearColor::White;
	/** One of a creature's eyes that look about by themselves (AnimalActorGaze.cpp): the ball, the end of the stalk it sits in (none for
	 *  the great one), which way ahead is in the ball's own space, and where it looks now (the mesh's space). */
	struct FGazeAim
	{
		FName Ball;
		FName Neck;
		FVector Ahead = FVector::ForwardVector;
		FVector Way = FVector::ZeroVector;
		FQuat Roam = FQuat::Identity;
		float RoamIn = 0.0f;
		bool bAtFoe = false;
	};
	TArray<FGazeAim> GazeAims;  // by Model.GazeEyes, the great one last
	void AimEyes(const USimSubsystem& Bridge, const colony::ThingView& Now, float GameDelta);
	/** Its own fire and lightning, where its limbs are now (AnimalActorLive.cpp, docs/design/elementals.md). */
	void FeedLive(const colony::ThingView& Now) const;
	/** Tells UDroolSubsystem where its mouth is now and how wet (AnimalActorDrool.cpp, docs/design/drool.md). */
	void FeedDrool(const colony::ThingView& Now) const;
	/** The lamp some creatures carry (FSimAnimalModel::LampBone): its light and whatever of its skin shines. */
	void DrawLamp(const colony::ThingView& Now, float GameDelta);
	void TintChitin(const USimSubsystem& Bridge, const colony::ThingView& Now);
	/** Its own coat (docs/design/animal-ways.md "Looks"): the sim's tint multiplied into the coat materials' colour, once
	 *  (again as it greys). Eyes, mouths, horns and hooves keep theirs. */
	void TintCoat(const colony::AnimalLook& Look);
	/** What makes it itself among others of its kind (AnimalActorVary.cpp): how big each part is, by index of the bone. */
	TArray<TPair<int32, float>> OwnBuild;
	void ApplyBuild();
	float OwnGlow = 1.0f;  // how hot its fire burns
	FLinearColor CoatTint = FLinearColor(-1.0f, -1.0f, -1.0f);
	/** Material slots tinted, with the colour each had. */
	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> CoatMaterials;
	TArray<FLinearColor> CoatHad;
	TArray<FName> CoatParams;
	bool bCoatTried = false;
	int32 Flinches = 0;
	/**
	 * A dead animal falls limp (sneed 2026-12-10: "animals ragdoll when died but have weight"): the wreck's ragdoll on its
	 * physics asset (art step animal-ragdolls), weighed as the sim says (race.massKg), with no sparks and no parts thrown.
	 * Lifted (a carry), it stops and the old dead pose draws it. False when it is no carcass or has no physics bodies.
	 */
	bool UpdateCarcass(const USimSubsystem& Bridge, const colony::ThingView& Now, float GameDelta, bool bTeleported);
	void StopCarcassRagdoll();
	/** Tried once per death: a carcass without physics bodies isn't tried again every frame. */
	bool bCarcassTried = false;
	/** The ragdoll is a limp animal, not steel: no 240 kg push share, softer damping. */
	bool bCarcass = false;
	/**
	 * Settled (sneed 2026-12-10: "ragdolls seem to vibrate and move"): once it lies still (asleep), or at the latest
	 * CarcassFreezeAtLatest seconds after it fell, physics is switched off and the pose it lies in is kept (no skeleton
	 * update), so a carcass can never twitch or creep. Bones' box when it froze, for the smoke test.
	 */
	void FreezeCarcass();
	bool bCarcassFrozen = false;
	/** Its ragdoll fell through the slab (seen 2026-12-11 for the deer and donkey models): it lies in its dead pose instead. */
	bool bCarcassNoRagdoll = false;
	double CarcassStartSpan = 0.0;    // how long its bones were when it went limp (cm)
	bool bMeshInOtherUnits = false;   // its clips blow the mesh up from another unit (fitted on its pose): its joints can't hold
	FBox CarcassFrozenBox = FBox(ForceInit);
public:
	/** Whether a dead animal fell as a ragdoll (still falling or frozen where it settled; smoke tests). */
	bool IsCarcassRagdoll() const { return bCarcass && (bWreckRagdoll || bCarcassFrozen); }
	bool IsCarcassFrozen() const { return bCarcassFrozen; }
	/** Its physics bodies on again in the pose it lies in, for the rule for loose things to move (a car comes); it freezes again
	 *  by itself once that lets go of it. */
	void ThawCarcass();
	/** A dead monster lying limp, and the call that lets the rule move it again (FallDead). */
	bool IsFallen() const { return bFallen; }
	bool GoLimp(const colony::ThingView& Now, const FVector& Velocity);
	bool IsCarcassFallback() const { return bCarcassNoRagdoll; }
	/** The box of its visible bones now (world), and as it was when it froze. */
	FBox GetCarcassBoneBox() const;
	FBox GetCarcassFrozenBox() const { return CarcassFrozenBox; }
	FLinearColor GetChitinColour() const { return ChitinColour; }
	bool IsChitinTinted() const { return bChitinTinted; }
	/** The coat tint it wears and how many of its materials took it (for the smoke test; 0: the model has no such colour). */
	FLinearColor GetCoatTint() const { return CoatTint; }
	int32 GetCoatMaterials() const { return CoatMaterials.Num(); }
	/** Limbs a wreck has thrown off (for the smokes), and whether it is a wreck now. */
	int32 GetLimbsThrown() const { return LimbsThrown; }
	bool IsWreck() const { return bWrecked; }
	/** Whether the wreck fell as a ragdoll, and whether it has come to rest. */
	bool IsWreckRagdoll() const { return bWreckRagdoll; }
	bool IsWreckAsleep() const { return bWreckAsleep; }
	/** A ragdoll wreck's physics bodies as they lie (world box; invalid when it is not a ragdoll), and a line about them for logs. */
	FBox GetWreckBodyBox() const;
	/** Degrees its heaviest physics body has turned away from how it stood when it died (0 = still upright). */
	float GetWreckChassisTilt() const;
	// How far its heaviest part sank since it died, as a share of how high it was (0 standing, 1 on the slab).
	float GetWreckChassisDrop() const;
	/** How far (cm) the lowest point of its heaviest part is over the slab it fell on; a large number if it can't be told. */
	float GetWreckChassisClearance() const;
	/** Its heaviest part lies on the ground: nothing holds it up any more. */
	bool IsWreckChassisDown() const;
	/** Times a still-standing wreck was helped down (its legs gave way). */
	int32 GetWreckCollapseSteps() const { return WreckCollapseSteps; }
	FString DescribeWreck() const;
	/** Strikes started, flinches played (for the smokes). */
	int32 GetStrikesPlayed() const { return StrikeCount; }
	int32 GetMechMovesPlayed() const { return MechMovesPlayed; }
	int32 GetFlinches() const { return Flinches; }
	/** Where in its clip the strike playing now is (seconds), and where its blow lands; -1 when none. */
	float GetStrikeClipTime() const;
	float GetStrikeAt() const { return StrikeAtClip; }
	/** Carried on someone's back now, and how big what is carried is (its longest side, cm; 0 before a lift). */
	bool IsWreckCarried() const { return bWreckCarried; }
	float GetWreckCarriedSizeCm() const { return WreckCoreBox.IsValid ? static_cast<float>(WreckCoreBox.GetSize().GetMax()) : 0.0f; }
	/** Where a wreck and its core are drawn now (for the smokes' notes). */
	FString GetWreckDebug() const;
private:
	float MachineLimpRate(const colony::ThingView& Now, float DeltaTime);
};
