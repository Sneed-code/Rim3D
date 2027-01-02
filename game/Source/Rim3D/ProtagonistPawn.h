#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"

#include "ColonySim/Entity.h"
#include "ColonySim/Gait.h"

#include "ProtagonistPawn.generated.h"

class UCameraComponent;
class USimSubsystem;

/**
 * What the player drives in direct mode: the camera body, in first or third person, and the
 * position of the colonist it controls. The colonist itself is drawn by USimPawnSubsystem like
 * every pawn, from the sim; this pawn only holds a local copy of its position (in sim metres),
 * moves it each frame against the sim's walls, and UProtagonistSubsystem sends it to the sim once
 * per step. The sim has the last word: every step the local copy is pulled back to the sim's if it
 * drifted (docs/design/protagonist.md).
 *
 * Keys (defaults; all rebindable, KeyBindings.h and docs/design/controls.md): W A S D walk (Ctrl slower, Shift
 * toggles sprint), the mouse looks, the wheel zooms in third person, V toggles first and third person, Y takes over the
 * colonist under the crosshair, O goes back to the overseer view. The methods below are what the keys call, so tests can drive it without a keyboard.
 *
 * Stairs and ladders (U17, docs/design/levels-draw.md): walking into the stairs from the cell at their foot, or back
 * towards them from the cell at their head, asks the sim to climb (ClimbCommand). The sim moves the colonist up or
 * down; the body stands still meanwhile and takes the sim's place and level when the climb is over.
 */
UCLASS()
class RIM3D_API AProtagonistPawn : public APawn
{
	GENERATED_BODY()

public:
	AProtagonistPawn();

	/** Mouse speed in direct control (Settings window): the Protagonist.MouseTurn value, saved in GameUserSettings.ini. */
	static float GetMouseTurn();
	static void SetMouseTurn(float Value);
	static constexpr float kDefaultMouseTurn = 1.2f;

	virtual void Tick(float DeltaTime) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	/** Starts controlling a colonist standing at `SimPosition` (sim metres). `CruiseSpeed` is how
	 *  fast it runs on flat ground, metres per second at 1x. The view looks along `InYaw`. */
	void Begin(colony::Entity InThing, const FVector2D& SimPosition, float InCruiseSpeed, float InYaw, int32 InLevel = 0);

	/** Walks the body. Right and Forward are -1 to 1 relative to where the camera looks. Moves nothing
	 *  while the sim is paused. */
	void Move(double Right, double Forward, bool bWalk, float DeltaTime);
	/** Turns the view by degrees; positive pitch looks up. */
	void Look(float YawDegrees, float PitchDegrees);
	/** Zooms the third person camera by wheel notches (positive: closer). */
	void Zoom(float Notches);
	/** First person (Caps Lock, docs/design/first-person.md): the player's wish, for whichever body they play. This one
	 *  isn't saved; ToggleFirstPerson is the key's, and is. */
	void SetFirstPerson(bool bFirst);
	void ToggleFirstPerson();
	static bool IsFirstPersonWanted();
	/** Whether the view is from the eyes now: wanted, and the body is on its feet and its own master (else, riding,
	 *  swimming, gliding, down or in a finisher, it is third person until that is over). */
	bool IsFirstPerson() const { return bFirstPerson; }
	/** First person's own field of view, degrees across (Settings; saved). */
	static float GetFirstPersonFov();
	static void SetFirstPersonFov(float Degrees);
	static constexpr float kDefaultFirstPersonFov = 85.0f;
	/** How much the gun and the view move with the body in first person: 0 still, 1 as made (Settings; saved). */
	static float GetFirstPersonMotion();
	static void SetFirstPersonMotion(float Share);
	/** Holding aim with a scoped gun (the bolt-action rifle), fully aimed: the camera is at the eyes, the body hidden and
	 *  the view the scope's (UGunRangeSubsystem::GetScopeFov). */
	bool IsScopeView() const { return bScopeView; }
	/** Free hand mode's first-person view (J): the camera in the colonist's own eyes (sneed 2026-12-04). */
	bool IsFreeHandView() const { return bFreeHandView; }
	/** For smoke tests' outside cameras: false keeps the over-the-shoulder aim even with a scope. */
	void SetScopeAllowed(bool bAllowed) { bScopeAllowed = bAllowed; }
	/** Puts the camera where it is heading right now (after switching bodies or views), with no soft follow. */
	void SnapCamera();
	/** Over the line onto a joined tile (FSimCrossing): the same body under another number, its place in the new map's metres.
	 *  The speed, the view and the camera go on untouched. */
	void CarryOver(colony::Entity NewThing, const FVector2D& ShiftM);
	/** The death screen: no walking, jumping, aiming or mode keys; the mouse still turns the camera and the wheel zooms. */
	void SetFrozen(bool bFreeze) { bFrozen = bFreeze; }
	bool IsFrozen() const { return bFrozen; }

	/** Holding aim (right mouse button with a gun in hand): the view blends to the aimed one over about a fifth of a second
	 *  (over the shoulder and zoomed; a scoped gun goes to its scope once fully aimed) and back when it is let go (docs/design/shooter-feel-draw.md).
	 *  Test input: `SetScriptedAim` is used instead of the mouse button until ClearScriptedAim. */
	void SetScriptedAim(bool bHeld) { bScriptedAim = true; bScriptAimHeld = bHeld; }
	void ClearScriptedAim() { bScriptedAim = false; }
	bool IsAimHeld() const { return bAimHeld; }
	/** Locked on to an enemy (docs/design/focus.md): the view turns to keep it ahead; in third person the mouse only tilts. */
	bool IsFocusLocked() const { return bFocusLocked; }
	/** 0 not aiming to 1 fully aimed (eased). */
	float GetAimBlend() const { return AimBlend; }
	/** Centimetres the third person camera's pivot trails the drawn body on the ground (its soft follow). */
	double GetCameraTrail() const { return CameraTrail; }
	/** The third person distance now, cm: the zoomed one, closer while aiming. Shots start this far along the view. */
	float GetEffectiveArmLength() const { return EffectiveArm; }
	/** Whether the body is hidden because the view is at its eyes: looking through a scope, or rolling in first person. */
	bool IsBodyHiddenInView() const;
	/** The field of view now (80 degrees, narrowing while aimed). */
	float GetFieldOfView() const;
	/** What the camera is nudged by now (kick, shake, roll dip) on top of the aim, and its motion blur. */
	FRotator GetFeelRotation() const;
	float GetMotionBlurAmount() const;

	/** Test input: used instead of the keyboard until ClearScriptedInput. */
	void SetScriptedInput(double Right, double Forward, bool bWalk, bool bSprint = false);
	void ClearScriptedInput() { bScripted = false; }

	/** Where the body wants to be, sim metres: what is sent to the sim each step. */
	const FVector2D& GetSimPosition() const { return Position; }
	/** Pulls the local position to the sim's if they are more than a metre apart. Returns true if it did. */
	bool Reconcile(const FVector2D& SimPosition);
	/** Sets the local position without checks (a new body, a loaded game). */
	void SetSimPosition(const FVector2D& SimPosition);
	/** Blinked (docs/design/abilities.md): at once there, eyes and all, and running on as before. */
	void BlinkTo(const FVector2D& SimPosition, int32 InLevel);
	/** Went through a dimensional door (docs/design/abilities.md): the local body goes on at the other end; the camera follows them in. */
	void PassDoors();
	/** The level the body is on. */
	int32 GetSimLevel() const { return Level; }
	/** Follows the sim's colonist while it climbs (the body stands still) and takes its place and level when it gets
	 *  to another level. Called every frame with the newest snapshot's colonist. */
	void FollowSim(const FVector2D& SimPosition, int32 SimLevel, bool bSimClimbing, bool bSimLed = false);
	bool IsClimbing() const { return bClimbing; }
	/** True once, with the direction pushed, when the body walked into stairs or a ladder: the subsystem sends the climb. */
	bool TakeClimbRequest(FVector2D& OutDirection);
	/** Parkour (docs/design/parkour.md): where the body pushed this step beyond where it could go (into a wall face, off
	 *  an upper floor's edge), sim metres from its position; taken once by the subsystem, which sends the sim the place
	 *  pushed for so the sim sees the push and starts a climb, a mantle or a drop. Zero if it walked freely. */
	FVector2D TakePushIntent();
	/** The walk the keys ask for in one sim step (metres), whoever moves the body. */
	FVector2D GetWantedStep() const { return WantedStep; }
	/** True once after Space was pressed and the jump played: the subsystem sends the sim's JumpCommand (its stamina). */
	bool TakeJumpRequest();
	/** True once after the jump key was held and let go with the high jump talent: how full the charge was (0 to 1), the way
	 *  and the pace (metres a second, 0 standing) for the sim's leap (docs/design/talents.md "High jump"). */
	bool TakeLeapRequest(float& OutCharge, FVector2D& OutWay, float& OutSpeed);
	/** The jump key's charge while it is held, 0 to 1; below 0 when it isn't charging. */
	float GetJumpCharge() const;
	/** K with a jump pack on (docs/design/aircraft.md), on the ground or in the air: a burst to the crosshair's point (sim metres);
	 *  true once, with the point. */
	bool TakeJetRequest(FVector2D& OutTarget);
	/** Aiming a leap with K: left click leaps instead of shooting. */
	bool IsJetAiming() const { return bJetAiming; }
	/** Standing on a top surface (a wall's top, a roof, a rock top): walking follows the sim's parkour columns. */
	void SetPerched(bool bOn) { bPerched = bOn; }

	colony::Entity GetThing() const { return Thing; }
	float GetYaw() const { return Yaw; }
	float GetPitch() const { return Pitch; }
	float GetArmLength() const { return ArmLength; }
	/** The third-person camera distance, set directly (smoke tests framing a close-up). */
	void SetArmLength(float Cm) { ArmLength = FMath::Clamp(Cm, kMinArm, kMaxArm); }
	const FVector2D& GetLocalVelocity() const { return Velocity; }
	/** Where the camera looks from and along (world units), for aiming: the aim itself, without the gun's kick, the shake or a
	 *  roll's dip, so the crosshair is where the bullet goes. */
	FVector GetViewLocation() const;
	FVector GetViewDirection() const;
	/** The view camera (the gun range hangs its first-person arms on it). */
	UCameraComponent* GetCamera() const { return Camera; }

	static constexpr float kEyeHeight = 165.0f;
	static constexpr float kMinArm = 150.0f;
	static constexpr float kMaxArm = 800.0f;
	/** Walk, run and sprint (docs/design/gait.md): the speeds are the sim's GaitRules shares of the colonist's pace. */
	bool IsSprinting() const { return bSprinting; }
	bool IsWalking() const { return bWalking; }
	/** The gait the keys ask for now: what the subsystem sends the sim (SetGaitCommand) and the legs play. */
	colony::Gait GetGait() const;
	/** A gun in hand (the sim's weapon has verbs): lock-on keeps the target but not the facing or the view (lock-on.md). */
	bool IsMeleeCamera() const;
	bool HasGunDrawn() const;
	/** The sprint key is a toggle (sneed 2026-11-17): on until pressed again, kept across colonists you take over. */
	static bool IsSprintToggleOn();
	static void SetSprintToggle(bool bOn);
	/** The ` key (sneed 2026-11-29): walking on until pressed again; sprinting turns it off and it turns sprinting off. */
	static bool IsWalkToggleOn();
	static void SetWalkToggle(bool bOn);
	/** The speed the keys ask for now (walk, run or sprint, slowed by the ground), metres per second; 0 with none held. */
	float GetTargetSpeed() const { return TargetSpeed; }
	/** Its own gun or bow went off: with "Shooting slows you down" on, the pace drops until a moment after the last shot
	 *  (docs/design/gait.md). */
	void NoteOwnShot();
	/** The trigger is still held on a gun that goes on by itself: the pause between two bursts isn't the end of shooting. */
	void KeepShotSlow();
	bool IsShotSlowed() const { return ShotSlowLeft > 0.0f; }
	/** Tests: the setting on with its usual numbers, whatever is saved. */
	void ScriptShotSlow(bool bOn) { bScriptedShotSlow = bOn; }
	/** Space: the body jumps (an arc and the jump animations on the pawn actor; the sim keeps it on the ground). */
	bool Jump();

private:
	void OnSwitchModePressed();
	void OnZoomIn() { Zoom(1.0f); }
	void OnZoomOut() { Zoom(-1.0f); }
	void OnJumpPressed() { Jump(); }

	USimSubsystem* GetBridge() const;
	APlayerController* GetPlayerController() const;
	void UpdateCamera();
	/** Goes in and out of first person as the body allows (bFirstPerson). */
	void UpdateFirstPerson(float DeltaTime);
	bool CanFirstPerson() const;
	/** The eyes of the body as it is animated, a little smoothed (first person). */
	FVector FirstPersonEye(const FVector& Feet, double BodyScale);
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	UPROPERTY(VisibleAnywhere, Category = "Protagonist")
	TObjectPtr<UCameraComponent> Camera;

	colony::Entity Thing = colony::kNoEntity;
	bool bSprinting = false;
	bool bWalking = false;
	/** The sim has the body crouched (C): it moves at a walking pace. */
	bool bCrouched = false;
	/** The sprint key was held with a swing (a heavy attack): its release doesn't switch sprint. */
	bool bSprintKeyChorded = false;
	float TargetSpeed = 0.0f;
	/** Seconds of the slowing after a shot still to go; runs on below 0 (how long ago it ended). */
	float ShotSlowLeft = -10.0f;
	float ShotSlowSeconds = 0.4f;
	/** The most the feet do meanwhile, as a share of the running pace. */
	float ShotSlowPace = 1.0f;
	bool bScriptedShotSlow = false;
	FVector2D Position = FVector2D::ZeroVector;  // sim metres
	int32 Level = 0;
	bool bClimbing = false;
	/** Hanging from an edge or in cover (parkour.md, take-cover.md): the body is where the sim has it, and the keys only
	 *  say which way to go (shimmy, pull up, climb down; slide along the cover or break it), sent as a push. */
	bool bSimLed = false;
	bool bClimbWanted = false;
	bool bPerched = false;
	bool bJumpWanted = false;
	/** The jump key: a jump at once, or with the high jump talent on letting go (a tap the usual jump, held a leap). */
	void TickJumpKey(const APlayerController* PC, float DeltaTime);
	/** Real seconds the key has been held; below 0 when it isn't. */
	float JumpHeld = -1.0f;
	bool bLeapWanted = false;
	float LeapCharge = 0.0f;
	FVector2D LeapWay = FVector2D::ZeroVector;
	float LeapSpeed = 0.0f;
	bool bJetWanted = false;
	FVector2D JetTarget = FVector2D::ZeroVector;
	/** K (sneed 2026-12-07, a heroic leap): K shows a ring where the crosshair meets the ground, as far off as you can
	 *  see; left click leaps there, K again, right click or Esc puts it away. True if aiming began or ended. */
	bool TryJet();
	/** Where the crosshair meets the world for a leap (sim metres, and the world point for the ring); false at the sky. */
	bool JetAimPoint(FVector2D& OutSim, FVector& OutWorld) const;
	void TickJetAim();
	void StopJetAim();
	bool bJetAiming = false;
	FVector2D PushIntent = FVector2D::ZeroVector;
	FVector2D WantedStep = FVector2D::ZeroVector;
	FVector2D ClimbDirection = FVector2D::ZeroVector;
	/** Real seconds before another climb may be asked for (the sim has one on its way). */
	float ClimbWait = 0.0f;
	/** Stairs the walk is being steered onto the foot of (sneed 2026-12-07), and for how much longer. */
	colony::Entity SteerStairs = colony::kNoEntity;
	float SteerStairsSeconds = 0.0f;
	FVector2D Velocity = FVector2D::ZeroVector;  // sim metres per second at 1x
	float CruiseSpeed = 4.6f;
	float Yaw = 0.0f;
	float Pitch = -10.0f;
	float TrainArmShare = 1.0f;  // how much of the arm the carriage's walls leave (docs/design/railway.md "Inside a carriage")
	bool bInCarriage = false;
	float ArmLength = 350.0f;
	bool bFirstPerson = false;        // the view is from the eyes now (IsFirstPerson)
	bool bFirstPersonBefore = false;  // it has gone in or out once: from then on it waits a moment before it goes back in
	float FirstPersonOutFor = 0.0f;   // seconds it could have been back in
	/** The eyes over the feet, x along the look (cm), as smoothed. */
	FVector EyeOffset = FVector::ZeroVector;
	bool bEyeValid = false;
	bool bScopeView = false;
	bool bFreeHandView = false;
	FVector FreeHandEyeNow = FVector::ZeroVector;  // the first-person camera, eased after the head
	bool bScopeAllowed = true;
	/** The aim camera's shoulder (right) and lift offsets now, easing to the held gun's (cm; X < 0 before the first frame). */
	FVector2D AimCameraNow = FVector2D(-1.0, -1.0);
	float ExecutionCam = 0.0f;     // 0..1: the execution's camera swing (sneed 2026-12-01)
	int64 DoorStep = -1;           // the sim's step of the last dimensional door they went through
	FVector DoorShift = FVector::ZeroVector;  // cm that took them, while the camera still stands on the side they came from
	float RockOverDrop = 0.0f;     // cm the camera is held down under a tunnel's rock ceiling
	float LockShoulderNow = 0.0f;  // cm to the right: locked on with a blade, the view sits off the shoulder
	bool bAimHeld = false;
	bool bFocusLocked = false;
	void FollowFocus(float DeltaTime);
	/** Real seconds since the last roll ended (large when none): the lock-on view eases back in over this. */
	float SinceRoll = 100.0f;
	/** The third person camera's pivot, following the drawn body softly (Elden Ring: the camera glides after a roll,
	 *  it isn't bolted to the body). Cleared by SnapCamera. */
	FVector SmoothFeet = FVector::ZeroVector;
	bool bSmoothFeetValid = false;
	bool bRollingNow = false;
	/** 0 running to 1 rolling, eased: how softly the camera follows. */
	float RollFollow = 0.0f;
	float CameraDelta = 0.0f;
	double CameraTrail = 0.0;
	bool bScriptedAim = false;
	bool bScriptAimHeld = false;
	float AimBlend = 0.0f;
	float EffectiveArm = 350.0f;
	bool bFrozen = false;
	bool bScripted = false;
	double ScriptRight = 0.0;
	double ScriptForward = 0.0;
	bool bScriptWalk = false;
	bool bScriptSprint = false;
};
