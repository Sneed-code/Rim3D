#include "ProtagonistPawn.h"
#include "FrameCost.h"
#include "ExecutionSubsystem.h"
#include "GroundMarkerSubsystem.h"
#include "MartialSubsystem.h"
#include "AbilitySubsystem.h"
#include "AircraftSubsystem.h"

#include "Camera/CameraComponent.h"
#include "DrawDebugHelpers.h"
#include "Components/InputComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"
#include "Misc/ConfigCacheIni.h"
#include "RenderingThread.h"

#include "FightSubsystem.h"
#include "GunRangeSubsystem.h"
#include "FreeHandSubsystem.h"
#include "HandsOnSubsystem.h"
#include "KeyBindings.h"
#include "MakeHumanAnimInstance.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "PortalSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "QuestPanelSubsystem.h"
#include "RailwaySubsystem.h"
#include "ShooterFeelSubsystem.h"
#include "RideDraw.h"
#include "SimSubsystem.h"
#include "SlowTime.h"
#include "SpellSubsystem.h"
#include "StarshipSubsystem.h"
#include "WeaponDrawSubsystem.h"

#include "ColonySim/BodyMotion.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Gait.h"
#include "ColonySim/InsectLair.h"
#include "ColonySim/Map.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Water.h"

namespace
{
	/** How far off a leap can be aimed (m): as far as you can see (sneed 2026-12-07). */
	constexpr double ProtagonistJetAimRangeM = 1500.0;

	// Degrees per unit of the mouse axis (the engine has already scaled each count by the input's 0.07), so the
	// default turns about 0.08 degrees a count. 0.12 was 0.008 a count and much too slow (sneed's G2 playtest), and
	// 0.7 still too slow in the gun range; the Settings window has a slider (saved in GameUserSettings.ini).
	TAutoConsoleVariable<float> GProtagonistMouseTurn(TEXT("Protagonist.MouseTurn"), AProtagonistPawn::kDefaultMouseTurn,
		TEXT("How fast the mouse turns the view in direct control: degrees per unit of mouse axis (1.2 default, higher turns faster)."));
	const TCHAR* const ProtagonistControlsSection = TEXT("Rim3D.Controls");
	bool bProtagonistMouseTurnLoaded = false;

	void ProtagonistLoadMouseTurn()
	{
		if (bProtagonistMouseTurnLoaded || !GConfig)
		{
			return;
		}
		bProtagonistMouseTurnLoaded = true;
		float Saved = 0.0f;
		if (GConfig->GetFloat(ProtagonistControlsSection, TEXT("MouseTurn"), Saved, GGameUserSettingsIni) && Saved > 0.0f)
		{
			GProtagonistMouseTurn->Set(Saved, ECVF_SetByGameSetting);
		}
	}
	TAutoConsoleVariable<int32> GProtagonistFirstPerson(TEXT("FirstPerson.On"), 0,
		TEXT("1: the view is from the eyes of the colonist you play (Caps Lock, docs/design/first-person.md); 0 from behind."));
	TAutoConsoleVariable<float> GProtagonistFirstPersonFov(TEXT("FirstPerson.Fov"), AProtagonistPawn::kDefaultFirstPersonFov,
		TEXT("First person's field of view, degrees across (70 to 110)."));
	TAutoConsoleVariable<float> GProtagonistFirstPersonMotion(TEXT("FirstPerson.Motion"), 1.0f,
		TEXT("How much the gun and the view move with the body in first person: 0 still, 1 as made, up to 1.5."));
	bool bProtagonistFirstPersonLoaded = false;
	void ProtagonistLoadFirstPerson()
	{
		if (bProtagonistFirstPersonLoaded || !GConfig)
		{
			return;
		}
		bProtagonistFirstPersonLoaded = true;
		bool bOn = false;
		if (GConfig->GetBool(ProtagonistControlsSection, TEXT("FirstPerson"), bOn, GGameUserSettingsIni))
		{
			GProtagonistFirstPerson->Set(bOn ? 1 : 0, ECVF_SetByGameSetting);
		}
		float Saved = 0.0f;
		if (GConfig->GetFloat(ProtagonistControlsSection, TEXT("FirstPersonFov"), Saved, GGameUserSettingsIni) && Saved > 0.0f)
		{
			GProtagonistFirstPersonFov->Set(Saved, ECVF_SetByGameSetting);
		}
		if (GConfig->GetFloat(ProtagonistControlsSection, TEXT("FirstPersonMotion"), Saved, GGameUserSettingsIni))
		{
			GProtagonistFirstPersonMotion->Set(Saved, ECVF_SetByGameSetting);
		}
	}
	void ProtagonistSaveFirstPerson(const TCHAR* Key, float Value)
	{
		if (GConfig)
		{
			GConfig->SetFloat(ProtagonistControlsSection, Key, Value, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
	}
	// First person draws what is nearer than the engine's usual 10 cm: a gun's rear sight, a sleeve.
	constexpr float ProtagonistNearClipCm = 2.0f;
	float GProtagonistNearClipWas = -1.0f;
	void ProtagonistNearClip(bool bClose)
	{
		if (bClose == (GProtagonistNearClipWas > 0.0f))
		{
			return;
		}
		FlushRenderingCommands();
		if (bClose)
		{
			GProtagonistNearClipWas = GNearClippingPlane;
			GNearClippingPlane = FMath::Min(GNearClippingPlane, ProtagonistNearClipCm);
		}
		else
		{
			GNearClippingPlane = GProtagonistNearClipWas;
			GProtagonistNearClipWas = -1.0f;
		}
	}
	// The eyes over the joint under the neck, and ahead of it (cm at height 1): as colony::fp::step hangs the body under them.
	constexpr double ProtagonistEyeOverNeck = 17.0;
	constexpr double ProtagonistEyeBeforeNeck = 10.5;
	// The view takes this long to follow the animated head up and down, and to the sides (seconds).
	constexpr float ProtagonistEyeRiseSeconds = 0.11f;
	constexpr float ProtagonistEyeSideSeconds = 0.16f;
	// The eyes never lean out further than this from over the feet (cm), so a wall is never looked into; and stay this far off one.
	constexpr double ProtagonistEyeLeanMost = 24.0;
	constexpr double ProtagonistEyeWallGap = 9.0;
	// Back into first person this long after what took the view out of it is over (seconds).
	constexpr float ProtagonistFirstPersonWait = 0.35f;
	// Aimed in first person the view narrows further than over the shoulder: the sight fills the middle.
	constexpr float ProtagonistFirstPersonAimShare = 52.0f / 60.0f;
	TAutoConsoleVariable<float> GProtagonistDepthOfField(TEXT("Look.DepthOfField"), 0.0f,
		TEXT("The third person camera's cinematic depth of field: the lens f-stop, focused on the colonist (lower blurs the distance more; 0 turns it off). Fades out while aiming and in first person."));
	// The sprint and walk toggles belong to the player, not the body: they carry over to the next colonist taken over.
	bool bProtagonistSprintToggle = false;
	bool bProtagonistWalkToggle = false;
	constexpr float ProtagonistMaxPitch = 80.0f;
	// One wheel notch scales the third person distance by this much.
	constexpr float ProtagonistZoomPerNotch = 0.85f;
	// How quickly the body gets up to speed and stops, per second (higher is snappier).
	constexpr float ProtagonistAcceleration = 12.0f;
	// A sprint interrupted by shooting has this long to be taken up by the sim again before a breather turns the key off (s).
	constexpr float ProtagonistShotSprintBack = 0.5f;
	/** The local walk is swept in pieces no longer than this (metres): a slow frame's long step goes as far as fits, up to
	 *  the face, instead of standing still because the whole step would end inside it (PC smoke 2026-12-08: at 12 fps the
	 *  body stopped 0.5 m short of a wall, so its push never reached the face and it never climbed; after a 0.4 s hitch it
	 *  stood still, then lurched 50 cm to catch up). */
	constexpr double ProtagonistMovePieceM = 0.1;
	/** Stamina share counted as empty for the sprint toggle (a step's sprint drain is about 0.003). */
	constexpr float ProtagonistSprintEmptyShare = 0.01f;
	// The local position and the sim's may differ by this much (metres) before the sim wins.
	constexpr float ProtagonistReconcileDistance = 1.0f;
	// The camera never goes lower than this above the ground (cm).
	constexpr double ProtagonistMinCameraHeight = 30.0;
	// In a tunnel or cave it stays this far over the floor (cm): the ceiling's rock hangs down to 3.25 m (CaveRules "dug").
	constexpr double ProtagonistUnderRock = 305.0;
	constexpr float ProtagonistUnderRockEase = 12.0f;
	// Flying the 70 m starship: the usual 3.5 m behind the back becomes some 90 m behind the hull.
	constexpr float ProtagonistStarshipArm = 26.0f;
	/** On a train the camera is in the carriage with them, and no farther back than its walls let it (docs/design/railway.md "Inside a
	 *  carriage"); turned out farther than this it stands outside, over the carriages. */
	constexpr float ProtagonistTrainInsideArm = 460.0f;
	constexpr double ProtagonistTrainRoom = 14.0;    // between the camera and a wall
	constexpr double ProtagonistTrainAisle = 24.0;   // it keeps this near to the middle of the aisle
	constexpr double ProtagonistTrainEyeUp = 84.0;   // what it turns about: over the cushion they sit on
	constexpr float ProtagonistTrainArm = 1300.0f;
	constexpr double ProtagonistTrainLift = 180.0;
	constexpr float ProtagonistGliderArm = 2.1f;     // times the usual distance behind somebody under a glider
	constexpr double ProtagonistStarshipLift = 900.0;
	// First person: how far in front of the head the camera sits (cm).
	constexpr double ProtagonistEyeForward = 12.0;
	// Third person looks at a point this far above the feet (cm).
	constexpr double ProtagonistPivotHeight = 150.0;
	// Walking into stairs within about 45 degrees of their way up (or down) climbs them; the sim is given this long
	// (real seconds) to start the climb before the body asks again.
	constexpr double ProtagonistClimbDot = 0.7;
	constexpr float ProtagonistClimbWait = 0.5f;
	// Aiming (U21): how fast the view blends, the closest the over-the-shoulder camera comes and how far right of the body it sits (cm).
	constexpr float ProtagonistAimBlendPerSecond = 5.5f;
	constexpr float ProtagonistAimArm = 120.0f;
	// 45 right and 8 up: the colonist left of the crosshair, the rifle pointing into the middle of the screen. Earlier
	// pictures with the rifle hidden behind the head (2026-11-19/20) came from the body keeping its old facing while aimed
	// (fixed in PawnActor); at 55-68 right and 16-26 up the body sat in the bottom corner and the gun left the frame.
	constexpr float ProtagonistAimShoulder = 45.0f;
	constexpr float ProtagonistAimLift = 8.0f;
	constexpr float ProtagonistAimCameraEase = 6.0f;
	constexpr float ProtagonistNormalFov = 80.0f;
	// A scoped gun's aim goes to the scope only once this far aimed in (so the view never passes through the head).
	constexpr float ProtagonistScopeAt = 0.97f;
	// Locked on (docs/design/focus.md): how fast the view turns to keep the focus ahead, degrees a second.
	constexpr float ProtagonistFocusTurnThird = 360.0f;
	constexpr float ProtagonistFocusTurnFirst = 100.0f;
	// The locked-on view closes its gap with this time constant (s): it eases on, faster when further off,
	// never over the turn rates above (Elden Ring: no whip).
	constexpr float ProtagonistFocusEaseSeconds = 0.08f;
	// Through a roll the lock-on view follows the enemy just as it does walking (sneed 2026-12-04: the camera must never move
	// on its own apart from the movement; the body faces the enemy the whole roll, MeleeSystem::steerRoll, so the view has
	// nothing to catch up on after it). Kept as numbers so a softer roll view can be tried again.
	constexpr float ProtagonistFocusRollShare = 1.0f;
	constexpr float ProtagonistFocusRollEaseSeconds = ProtagonistFocusEaseSeconds;
	constexpr float ProtagonistFocusRecentreSeconds = 0.5f;
	// The third person camera follows the body softly (time constants, real seconds): barely while running, so it feels
	// as it did, and the same in a roll (sneed 2026-12-04: a roll's 0.2 s left the view up to a metre behind, and it went on
	// gliding by itself after the roll had stopped: "it should never move my center point"). Aiming follows a little more
	// tightly. It never trails more than the most below (cm), and jumps (a teleport, a new body) are not followed.
	constexpr float ProtagonistFollowRunSeconds = 0.05f;
	constexpr float ProtagonistFollowRollSeconds = ProtagonistFollowRunSeconds;
	constexpr float ProtagonistFollowAimSeconds = 0.04f;
	constexpr float ProtagonistRollFollowPerSecond = 3.0f;
	constexpr double ProtagonistFollowMaxTrail = 140.0;
	constexpr double ProtagonistFollowTeleport = 500.0;
	// The engine's default vignette, which the pulses add to.
	constexpr float ProtagonistBaseVignette = 0.4f;
	constexpr int32 ProtagonistBlurFps = 60;
	// Walking through one of its own sword swings the feet only shuffle (not a glide).
	constexpr float ProtagonistSwingShuffleSpeed = 0.9f;  // m/s: the feet through a sword attack (60% of the old 1.5 m/s walk)
	// Elden Ring's fight camera (sneed 2026-11-29: "the camera as I fight feels wrong, it's not like Elden Ring"), with
	// a melee weapon or fists in hand in third person:
	// - it glides after the body instead of riding every lurch of an attack's step, a warp or a stagger (the body's place
	//   eased over 0.14 s across, 0.22 s up and down, so a jump or a hop never bobs the view);
	// - locked on, it swings round behind you onto the enemy smoothly (0.2 s, at most 280 degrees a second), slower
	//   still when the enemy is right on top of you (no spinning when it walks past your shoulder), and it tilts by itself
	//   so the enemy's chest sits ahead (the mouse no longer tilts it, as in Elden Ring);
	// - none of the gun's camera kicks, dips and blur: hits only nudge it a little, and there is almost no motion blur.
	constexpr float ProtagonistMeleeFollowSeconds = 0.14f;
	constexpr float ProtagonistMeleeFollowUpSeconds = 0.22f;
	constexpr float ProtagonistMeleeLockEaseSeconds = 0.2f;
	constexpr float ProtagonistMeleeLockTurn = 280.0f;
	constexpr float ProtagonistMeleeLockNear = 2.0f;
	constexpr float ProtagonistMeleeLockPitchBase = -6.0f;
	constexpr float ProtagonistMeleeLockPitchShare = 0.35f;
	constexpr float ProtagonistMeleeLockPitchMin = -20.0f;
	constexpr float ProtagonistMeleeLockPitchMax = 4.0f;
	constexpr float ProtagonistMeleeLockPitchSeconds = 0.35f;
	constexpr float ProtagonistMeleeFeelShare = 0.3f;
	constexpr float ProtagonistMeleeBlurMax = 0.12f;
	constexpr float ProtagonistMeleeLockShoulder = 65.0f;
	constexpr float ProtagonistMeleeLockSideYaw = 16.0f;
	constexpr float ProtagonistMeleeLockShoulderEase = 3.0f;
	// An execution (sneed 2026-12-01: "the camera pivots slightly to capture it", Space Marine style): the view swings
	// round to the side, a little lower and closer, while the attack lasts, then eases back.
	constexpr float ProtagonistExecuteYaw = -34.0f;       // degrees: the camera comes round to the right of the attacker
	constexpr float ProtagonistExecutePitch = -9.0f;      // degrees: looked at from a little above, not from overhead
	constexpr float ProtagonistExecutePitchShare = 0.6f;  // how far the pitch goes to that
	constexpr float ProtagonistExecuteArmShare = 0.72f;   // the arm comes in to this share of its length
	constexpr float ProtagonistExecuteInSeconds = 0.12f;
	constexpr float ProtagonistExecuteOutSeconds = 0.5f;

	float ProtagonistSmooth(float Value)
	{
		const float T = FMath::Clamp(Value, 0.0f, 1.0f);
		return T * T * (3.0f - 2.0f * T);
	}
}

AProtagonistPawn::AProtagonistPawn()
{
	PrimaryActorTick.bCanEverTick = true;
	bUseControllerRotationYaw = false;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Root);
	Camera->SetFieldOfView(80.0f);
	Camera->bUsePawnControlRotation = false;
}

bool AProtagonistPawn::IsSprintToggleOn()
{
	return bProtagonistSprintToggle;
}

void AProtagonistPawn::SetSprintToggle(bool bOn)
{
	bProtagonistSprintToggle = bOn;
	if (bOn)
	{
		bProtagonistWalkToggle = false;  // sprinting ends a walk
	}
}

bool AProtagonistPawn::IsWalkToggleOn()
{
	return bProtagonistWalkToggle;
}

void AProtagonistPawn::SetWalkToggle(bool bOn)
{
	bProtagonistWalkToggle = bOn;
	if (bOn)
	{
		bProtagonistSprintToggle = false;  // walking ends a sprint
	}
}

colony::Gait AProtagonistPawn::GetGait() const
{
	return bSprinting ? colony::Gait::Sprint : (bWalking ? colony::Gait::Walk : colony::Gait::Run);
}

void AProtagonistPawn::NoteOwnShot()
{
	if (!bScriptedShotSlow && !Rim3DKeys::IsShotSlowEnabled())
	{
		return;
	}
	ShotSlowPace = 1.0f - (bScriptedShotSlow ? 0.75f : Rim3DKeys::GetShotSlowShare());
	ShotSlowSeconds = bScriptedShotSlow ? 0.4f : Rim3DKeys::GetShotSlowSeconds();
	ShotSlowLeft = ShotSlowSeconds;
}

void AProtagonistPawn::KeepShotSlow()
{
	if (ShotSlowLeft <= 0.0f)
	{
		return;
	}
	const USimSubsystem* Bridge = GetBridge();
	const colony::ThingView* View = Bridge ? Bridge->GetCurrentSnapshot().find(Thing) : nullptr;
	if (View && !View->reloading && View->ammoLeft != 0 && HasGunDrawn())
	{
		ShotSlowLeft = ShotSlowSeconds;
	}
}

float AProtagonistPawn::GetMouseTurn()
{
	ProtagonistLoadMouseTurn();
	return GProtagonistMouseTurn.GetValueOnGameThread();
}

void AProtagonistPawn::SetMouseTurn(float Value)
{
	ProtagonistLoadMouseTurn();
	const float Clamped = FMath::Clamp(Value, 0.1f, 5.0f);
	GProtagonistMouseTurn->Set(Clamped, ECVF_SetByGameSetting);
	if (GConfig)
	{
		GConfig->SetFloat(ProtagonistControlsSection, TEXT("MouseTurn"), Clamped, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}

USimSubsystem* AProtagonistPawn::GetBridge() const
{
	UWorld* World = GetWorld();
	return World ? World->GetSubsystem<USimSubsystem>() : nullptr;
}

APlayerController* AProtagonistPawn::GetPlayerController() const
{
	return Cast<APlayerController>(GetController());
}

void AProtagonistPawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	// The mouse wheel zooms; the other keys are rebindable (KeyBindings.h) and read in Tick.
	PlayerInputComponent->BindKey(EKeys::MouseScrollUp, IE_Pressed, this, &AProtagonistPawn::OnZoomIn);
	PlayerInputComponent->BindKey(EKeys::MouseScrollDown, IE_Pressed, this, &AProtagonistPawn::OnZoomOut);
}

bool AProtagonistPawn::Jump()
{
	const USimSubsystem* Bridge = GetBridge();
	const USimPawnSubsystem* Pawns = GetWorld() ? GetWorld()->GetSubsystem<USimPawnSubsystem>() : nullptr;
	ASimPawnActor* Actor = Pawns && Thing != colony::kNoEntity ? Pawns->FindPawn(Thing) : nullptr;
	if (!Actor || !Bridge || Bridge->GetSpeed() == 0 || bClimbing)
	{
		return false;
	}
	// Jumping costs stamina (docs/design/parkour.md): with an empty bar (Elden Ring style melee on) there is no jump, and
	// none in the middle of a vault or a climb. The sim spends it when the JumpCommand this sets up reaches it.
	if (const colony::ThingView* View = Bridge->GetCurrentSnapshot().find(Thing))
	{
		// Just off the edge it was running over: the sim turns the fall into the jump (parkour.md "The late jump").
		if (View->traverse.lateJump && (!Bridge->GetCurrentSnapshot().souls || View->stamina > 0.0f))
		{
			bJumpWanted = true;
			return true;
		}
		if (View->traverse.kind != colony::TraverseKind::None || View->gliding.on || View->levitation.on || (Bridge->GetCurrentSnapshot().souls && View->stamina <= 0.0f))
		{
			return false;
		}
	}
	// The jump key at a wall, a rock face or a roof's edge climbs it instead (sneed 2026-12-07: "can't climb walls with T"):
	// the face the walk heads at, or the one the view looks at standing still. The sim's ClimbCommand starts the climb.
	{
		const double YawRad = FMath::DegreesToRadians(static_cast<double>(Yaw));
		const FVector2D Facing = Velocity.SizeSquared() > 0.04 ? Velocity.GetSafeNormal() : FVector2D(FMath::Cos(YawRad), FMath::Sin(YawRad));
		if (Bridge->GetSim()->parkour().canClimbAhead(Thing, static_cast<float>(Facing.X), static_cast<float>(Facing.Y)))
		{
			bClimbWanted = true;
			ClimbDirection = Facing;
			ClimbWait = ProtagonistClimbWait;
			Velocity = FVector2D::ZeroVector;
			return true;
		}
	}
	for (const colony::FrozenFeet& Held : Bridge->GetCurrentSnapshot().frozenFeet)
	{
		if (Held.thing == Thing)
		{
			return false;  // fast in the ice of a frost nova
		}
	}
	if (!Actor->StartJump())
	{
		return false;
	}
	bJumpWanted = true;
	return true;
}

FVector2D AProtagonistPawn::TakePushIntent()
{
	const FVector2D Out = PushIntent;
	PushIntent = FVector2D::ZeroVector;
	return Out;
}

bool AProtagonistPawn::JetAimPoint(FVector2D& OutSim, FVector& OutWorld) const
{
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim())
	{
		return false;
	}
	const colony::ThingView* View = Bridge->GetCurrentSnapshot().find(Thing);
	const FVector Direction = GetViewDirection().GetSafeNormal();
	const FVector Start = GetViewLocation() + Direction * GetEffectiveArmLength();
	const FVector A = (Start - Bridge->GetWorldOrigin()) / 100.0;
	const FVector B = A + Direction * ProtagonistJetAimRangeM;
	const colony::CellPos OwnCell{FMath::FloorToInt32(View ? View->x : 0.0f), FMath::FloorToInt32(View ? View->y : 0.0f), 0};
	const colony::TraceHit Hit = Bridge->GetSim()->combat().trace(static_cast<float>(A.X), static_cast<float>(A.Y), static_cast<float>(A.Z),
		static_cast<float>(B.X), static_cast<float>(B.Y), static_cast<float>(B.Z), 0, Thing, OwnCell, false);
	if (Hit.kind == colony::ProjectileHitKind::None)
	{
		return false;  // the sky: nowhere to land
	}
	OutSim = FVector2D(Hit.x, Hit.y);
	OutWorld = Bridge->GetWorldOrigin() + FVector(Hit.x, Hit.y, Hit.z) * 100.0;
	return true;
}

bool AProtagonistPawn::TryJet()
{
	if (bJetAiming)
	{
		StopJetAim();
		return true;
	}
	const USimSubsystem* Bridge = GetBridge();
	const USimPawnSubsystem* Pawns = GetWorld() ? GetWorld()->GetSubsystem<USimPawnSubsystem>() : nullptr;
	const ASimPawnActor* Actor = Pawns && Thing != colony::kNoEntity ? Pawns->FindPawn(Thing) : nullptr;
	const colony::ThingView* View = Bridge && Bridge->GetSim() ? Bridge->GetCurrentSnapshot().find(Thing) : nullptr;
	if (!Actor || !View || View->jumpPackFuel <= 0.0f || RideDraw::Rides(*View) || Bridge->GetSpeed() == 0)
	{
		return false;
	}
	bJetAiming = true;
	Rim3DKeys::SetSuppressed(ERim3DAction::Attack, true);
	Rim3DKeys::SetSuppressed(ERim3DAction::AimBlock, true);
	return true;
}

void AProtagonistPawn::StopJetAim()
{
	if (bJetAiming)
	{
		Rim3DKeys::SetSuppressed(ERim3DAction::Attack, false);
		Rim3DKeys::SetSuppressed(ERim3DAction::AimBlock, false);
	}
	bJetAiming = false;
}

void AProtagonistPawn::TickJetAim()
{
	if (!bJetAiming)
	{
		return;
	}
	const USimSubsystem* Bridge = GetBridge();
	const colony::ThingView* View = Bridge && Bridge->GetSim() ? Bridge->GetCurrentSnapshot().find(Thing) : nullptr;
	APlayerController* PC = GetPlayerController();
	if (!View || !PC || View->jumpPackFuel <= 0.0f || RideDraw::Rides(*View) || View->downed || View->dead)
	{
		StopJetAim();
		return;
	}
	if (PC->WasInputKeyJustPressed(EKeys::RightMouseButton) || PC->WasInputKeyJustPressed(EKeys::Escape))
	{
		StopJetAim();
		return;
	}
	FVector2D Target;
	FVector World;
	const bool bPoint = JetAimPoint(Target, World);
	if (bPoint)
	{
		// WoW's heroic leap: a glowing green target circle on the ground where it lands (docs/design/ground-markers.md).
		if (UGroundMarkerSubsystem* Markers = GetWorld()->GetSubsystem<UGroundMarkerSubsystem>())
		{
			Markers->Draw(TEXT("HeroicLeap"), World, 150.0f, EGroundMarkerStyle::Target);
		}
	}
	if (bPoint && PC->WasInputKeyJustPressed(EKeys::LeftMouseButton) && FVector2D::Distance(Target, FVector2D(View->x, View->y)) >= 1.5)
	{
		JetTarget = Target;
		bJetWanted = true;
		StopJetAim();
	}
}

bool AProtagonistPawn::TakeJetRequest(FVector2D& OutTarget)
{
	const bool bOut = bJetWanted;
	OutTarget = JetTarget;
	bJetWanted = false;
	return bOut;
}

namespace
{
	/** Held shorter than this the jump key is a tap (the usual jump); the charge is full this much later (real seconds). */
	constexpr float ProtagonistJumpTap = 0.16f;
	constexpr float ProtagonistJumpFull = 0.45f;
}

float AProtagonistPawn::GetJumpCharge() const
{
	return JumpHeld < ProtagonistJumpTap ? -1.0f : FMath::Clamp((JumpHeld - ProtagonistJumpTap) / ProtagonistJumpFull, 0.0f, 1.0f);
}

void AProtagonistPawn::TickJumpKey(const APlayerController* PC, float DeltaTime)
{
	const USimSubsystem* Bridge = GetBridge();
	if (!PC || !Bridge || !Bridge->GetSim() || Rim3DKeys::AreGameKeysBlocked() || Bridge->GetSpeed() == 0)
	{
		JumpHeld = -1.0f;
		return;
	}
	if (JumpHeld < 0.0f)
	{
		if (!Rim3DKeys::WasPressed(PC, ERim3DAction::Jump))
		{
			return;
		}
		bool bCanCharge = false;
		for (const colony::TalentView& Talents : Bridge->GetCurrentSnapshot().talents)
		{
			bCanCharge = bCanCharge || (Talents.pawn == Thing && Talents.chargedJump > 1.0f);
		}
		const colony::ThingView* Faller = Bridge->GetCurrentSnapshot().find(Thing);
		if (!bCanCharge || (Faller && Faller->traverse.lateJump))
		{
			Jump();  // nothing to charge, or no time to: up at the press, as ever
			return;
		}
		JumpHeld = 0.0f;
	}
	if (Rim3DKeys::IsDown(PC, ERim3DAction::Jump))
	{
		JumpHeld += DeltaTime;
		return;
	}
	const float Charge = GetJumpCharge();
	JumpHeld = -1.0f;
	if (Charge < 0.0f)
	{
		Jump();
		return;
	}
	const colony::ThingView* View = Bridge->GetCurrentSnapshot().find(Thing);
	if (!View || View->traverse.kind != colony::TraverseKind::None || View->gliding.on || View->levitation.on || bClimbing || bSimLed)
	{
		return;
	}
	const double YawRad = FMath::DegreesToRadians(static_cast<double>(Yaw));
	const bool bOnTheMove = Velocity.SizeSquared() > 0.25;
	bLeapWanted = true;
	LeapCharge = FMath::Max(0.05f, Charge);
	LeapWay = bOnTheMove ? Velocity.GetSafeNormal() : FVector2D(FMath::Cos(YawRad), FMath::Sin(YawRad));
	LeapSpeed = bOnTheMove ? static_cast<float>(Velocity.Size()) : 0.0f;
}

bool AProtagonistPawn::TakeLeapRequest(float& OutCharge, FVector2D& OutWay, float& OutSpeed)
{
	const bool bOut = bLeapWanted;
	OutCharge = LeapCharge;
	OutWay = LeapWay;
	OutSpeed = LeapSpeed;
	bLeapWanted = false;
	return bOut;
}

bool AProtagonistPawn::TakeJumpRequest()
{
	const bool bOut = bJumpWanted;
	bJumpWanted = false;
	return bOut;
}

void AProtagonistPawn::OnSwitchModePressed()
{
	if (UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>())
	{
		Protagonist->ToggleMode();
	}
}

void AProtagonistPawn::Begin(colony::Entity InThing, const FVector2D& SimPosition, float InCruiseSpeed, float InYaw, int32 InLevel)
{
	Thing = InThing;
	Yaw = FRotator::NormalizeAxis(InYaw);
	Position = SimPosition;
	Level = InLevel;
	bClimbing = false;
	bClimbWanted = false;
	ClimbWait = 0.0f;
	bPerched = false;
	bJumpWanted = false;
	bLeapWanted = false;
	JumpHeld = -1.0f;
	PushIntent = FVector2D::ZeroVector;
	Velocity = FVector2D::ZeroVector;
	CruiseSpeed = InCruiseSpeed > 0.1f ? InCruiseSpeed : 4.6f;
	SnapCamera();
}

void AProtagonistPawn::CarryOver(colony::Entity NewThing, const FVector2D& ShiftM)
{
	Thing = NewThing;
	Position += ShiftM;
	JetTarget += ShiftM;
	SteerStairs = colony::kNoEntity;
}

void AProtagonistPawn::SetScriptedInput(double Right, double Forward, bool bWalk, bool bSprint)
{
	bScripted = true;
	ScriptRight = Right;
	ScriptForward = Forward;
	bScriptWalk = bWalk;
	bScriptSprint = bSprint;
}

void AProtagonistPawn::Tick(float DeltaTime)
{
	RIM_FRAME_PART("player pawn");
	Super::Tick(DeltaTime);
	DeltaTime = Rim3DSlowTime::PlayerSeconds(GetWorld(), DeltaTime);

	double Right = 0.0;
	double Forward = 0.0;
	bool bWalk = false;
	bSprinting = false;
	bWalking = false;
	if (const USimSubsystem* ShotBridge = GetBridge(); ShotBridge && ShotBridge->GetSpeed() != 0)
	{
		ShotSlowLeft = FMath::Max(-10.0f, ShotSlowLeft - DeltaTime);
	}
	if (bScripted)
	{
		Right = ScriptRight;
		Forward = ScriptForward;
		bWalk = bScriptWalk;
		bSprinting = bScriptSprint && !bWalk;
	}
	else if (APlayerController* PC = GetPlayerController())
	{
		using Rim3DKeys::IsDown;
		using Rim3DKeys::WasPressed;
		UProtagonistSubsystem* Unstuck = GetWorld() ? GetWorld()->GetSubsystem<UProtagonistSubsystem>() : nullptr;
		if (Unstuck && WasPressed(PC, ERim3DAction::Unstuck))
		{
			Unstuck->StartUnstuck();
		}
		// F12 Unstuck: standing still, no actions, until the sim moves the colonist (docs/design/earthworks.md).
		const bool bUnstucking = Unstuck && Unstuck->IsUnstucking();
		Right = bUnstucking ? 0.0 : (IsDown(PC, ERim3DAction::MoveRight) ? 1.0 : 0.0) - (IsDown(PC, ERim3DAction::MoveLeft) ? 1.0 : 0.0);
		Forward = bUnstucking ? 0.0 : (IsDown(PC, ERim3DAction::MoveForward) ? 1.0 : 0.0) - (IsDown(PC, ERim3DAction::MoveBack) ? 1.0 : 0.0);
		// The ` key walks or runs (sneed 2026-11-29, docs/design/gait.md): a toggle, kept across colonists taken over.
		if (WasPressed(PC, ERim3DAction::WalkSlow) && !Rim3DKeys::AreGameKeysBlocked())
		{
			SetWalkToggle(!IsWalkToggleOn());
		}
		// Out of stamina the sprint key turns off (the sim has already turned the sprint into a run) and stays off until
		// pressed again (sneed 2026-11-30: "make sure the toggle-to run turns off when stamina reaches 0 so it doesn't perma
		// drain it"). Shooting only interrupts a sprint: it goes on once the slowing is over, unless the stamina is gone. Within one step's drain of empty counts as empty, and so does the sim already running us out of breath
		// while the key still says sprint: either way the key no longer asks the sim to sprint on a sliver of stamina.
		if (IsSprintToggleOn())
		{
			if (const USimSubsystem* StaminaBridge = GetBridge(); StaminaBridge && StaminaBridge->GetSim() && Thing != colony::kNoEntity)
			{
				const colony::ThingView* StaminaMe = StaminaBridge->GetCurrentSnapshot().find(Thing);
				if (StaminaMe && StaminaBridge->GetCurrentSnapshot().souls &&
					(StaminaMe->stamina <= ProtagonistSprintEmptyShare || (StaminaMe->breathing && StaminaMe->gait != colony::Gait::Sprint && ShotSlowLeft < -ProtagonistShotSprintBack)))
				{
					SetSprintToggle(false);
				}
			}
		}
		// Caps Lock (sneed 2026-12-27): first person or third, whatever is in the hands.
		if (WasPressed(PC, ERim3DAction::ToggleView) && !Rim3DKeys::AreGameKeysBlocked())
		{
			ToggleFirstPerson();
		}
		bWalk = IsWalkToggleOn();
		// Sprint is a toggle (sneed 2026-11-17): on until pressed again, and it stays on when you take over another colonist.
		// It doesn't sprint while walking slowly or aiming.
		// Sprint switches when the key comes up (the heavy attack is now holding the attack button, souls-combat.md).
		// Locked on with a melee weapon or bare hands (sneed 2026-11-28: "when I focus with a melee weapon, strafing etc, I
		// should keep facing my target"): the sprint toggle stays off, so every walk and run faces the enemy and circles it;
		// holding the sprint key down sprints off, Elden Ring style (the run turns the body), and its release doesn't flip
		// the toggle.
		bool bLockedMelee = false;
		if (const USimSubsystem* LockBridge = GetBridge(); LockBridge && LockBridge->GetSim() && Thing != colony::kNoEntity && !HasGunDrawn())
		{
			const colony::ThingView* LockMe = LockBridge->GetCurrentSnapshot().find(Thing);
			bLockedMelee = LockMe && LockMe->focusTarget != colony::kNoEntity;
		}
		if (bLockedMelee && IsDown(PC, ERim3DAction::Sprint))
		{
			bSprintKeyChorded = true;
		}
		if (Rim3DKeys::WasReleased(PC, ERim3DAction::Sprint) && !Rim3DKeys::AreGameKeysBlocked())
		{
			if (!bSprintKeyChorded)
			{
				SetSprintToggle(!IsSprintToggleOn());
			}
			bSprintKeyChorded = false;
		}
		bSprinting = (bLockedMelee ? IsDown(PC, ERim3DAction::Sprint) && !Rim3DKeys::AreGameKeysBlocked() : IsSprintToggleOn()) && !bWalk && !bAimHeld;
		// Crouched (C): a sprint stands you up first; otherwise the crouch keeps a walking pace (UpdateMove).
		bCrouched = false;
		if (USimSubsystem* CrouchBridge = GetBridge(); CrouchBridge && CrouchBridge->GetSim() && Thing != colony::kNoEntity)
		{
			const colony::ThingView* CrouchMe = CrouchBridge->GetCurrentSnapshot().find(Thing);
			bCrouched = CrouchMe && CrouchMe->stance == colony::Stance::Crouching;
			if (bCrouched && bSprinting)
			{
				CrouchBridge->Submit(colony::SetStanceCommand{Thing, colony::Stance::Standing});
				bCrouched = false;
			}
		}
		TickJumpKey(bUnstucking ? nullptr : PC, DeltaTime);
		// K (sneed 2026-12-03: "I can't get my jet pack to work, T just makes me roll"): a jump pack burst to the crosshair,
		// from the ground or in the air. Shift+K is the gun range's kestrel, not a burst.
		if (!bUnstucking && WasPressed(PC, ERim3DAction::JetPack) && !PC->IsInputKeyDown(EKeys::LeftShift) && !PC->IsInputKeyDown(EKeys::RightShift))
		{
			TryJet();
		}
		if (!bUnstucking)
		{
			TickJetAim();
		}
		if (WasPressed(PC, ERim3DAction::SwitchMode))
		{
			OnSwitchModePressed();
		}
		float MouseX = 0.0f;
		float MouseY = 0.0f;
		PC->GetInputMouseDelta(MouseX, MouseY);
		// The build screen (B) has the mouse for its cursor: the view holds still under it.
		// Free hand mode moves the hand with the mouse; the view turns only while right mouse is held.
		const UFreeHandSubsystem* FreeHand = GetWorld() ? GetWorld()->GetSubsystem<UFreeHandSubsystem>() : nullptr;
		if ((MouseX != 0.0f || MouseY != 0.0f) && !Rim3DKeys::AreGameKeysBlocked() && !(FreeHand && FreeHand->TakesMouseLook()))
		{
			const float Turn = FMath::Max(0.01f, GetMouseTurn());
			// Locked on in third person the camera keeps the enemy ahead: the mouse only tilts it (Dark Souls).
			// With a melee weapon the lock tilts the view too (Elden Ring): the mouse leaves it alone.
			const bool bMeleeLock = bFocusLocked && !bFirstPerson && IsMeleeCamera();
			Look(bFocusLocked && !bFirstPerson ? 0.0f : MouseX * Turn, bMeleeLock ? 0.0f : MouseY * Turn);
		}
	}
	bool bShotWalk = false;
	if (IsShotSlowed())
	{
		// Shooting slows you down: no sprint, and the walk's legs where that pace is nearer to a walk than to a run.
		bSprinting = false;
		if (const USimSubsystem* PaceBridge = GetBridge(); PaceBridge && PaceBridge->GetSim())
		{
			const colony::GaitRules& Paces = PaceBridge->GetSim()->gaitRules();
			const float RunShare = Paces.factor(colony::Gait::Run);
			bShotWalk = ShotSlowPace * RunShare < 0.5f * (RunShare + Paces.factor(colony::Gait::Walk));
		}
	}
	bWalking = (bWalk || bShotWalk) && !bSprinting;
	if (Thing != colony::kNoEntity)
	{
		FollowFocus(DeltaTime);
		Move(Right, Forward, bWalk, DeltaTime);
	}

	// Holding aim: the right mouse button with a gun in hand (a melee weapon or a shield blocks instead).
	bool bWantAim = false;
	if (bScriptedAim)
	{
		bWantAim = bScriptAimHeld;
	}
	else if (const APlayerController* PC = GetPlayerController(); PC && Thing != colony::kNoEntity)
	{
		bWantAim = Rim3DKeys::IsDown(PC, ERim3DAction::AimBlock);
	}
	if (bWantAim)
	{
		const USimSubsystem* Bridge = GetBridge();
		const colony::ThingView* View = Bridge && Bridge->GetSim() ? Bridge->GetCurrentSnapshot().find(Thing) : nullptr;
		// With a shield on the arm the right mouse button holds it up instead (UWeaponDrawSubsystem, docs/design/shields.md).
		bWantAim = View && !View->downed && !View->dead && View->weapon.valid() && Bridge->GetDefs() && Bridge->GetDefs()->get(View->weapon).has("verbs")
			&& !(View->shield.valid() && !View->shieldSlung);
	}
	bAimHeld = bWantAim;
	PassDoors();
	// The view and the gun coming up keep up with the hand however slow the world is (focus).
	const float OwnDelta = Rim3DSlowTime::OwnSeconds(GetWorld(), DeltaTime);
	AimBlend = FMath::FInterpConstantTo(AimBlend, bAimHeld ? 1.0f : 0.0f, OwnDelta, ProtagonistAimBlendPerSecond);
	RollFollow = FMath::FInterpConstantTo(RollFollow, bRollingNow ? 1.0f : 0.0f, DeltaTime, ProtagonistRollFollowPerSecond);
	CameraDelta = OwnDelta;
	UpdateFirstPerson(OwnDelta);
	UpdateCamera();
	CameraDelta = 0.0f;
}

bool AProtagonistPawn::IsMeleeCamera() const
{
	// Third person with no gun in hand (a melee weapon, fists, a shield): Elden Ring's fight camera.
	return !bFirstPerson && !bScopeView && AimBlend < 0.01f && Thing != colony::kNoEntity && !HasGunDrawn();
}

bool AProtagonistPawn::HasGunDrawn() const
{
	const USimSubsystem* Bridge = GetBridge();
	const colony::ThingView* View = Bridge && Bridge->GetSim() ? Bridge->GetCurrentSnapshot().find(Thing) : nullptr;
	return View && View->weapon.valid() && Bridge->GetDefs() && Bridge->GetDefs()->get(View->weapon).has("verbs");
}

void AProtagonistPawn::FollowFocus(float DeltaTime)
{
	// The sim turns the body to face the focus (MeleeSystem::faceFocus); the view turns after it so WASD strafes round the
	// enemy: quickly in third person, gently in first. Not while aiming a gun (the aim leads) or rolling.
	bFocusLocked = false;
	const USimSubsystem* Bridge = GetBridge();
	const colony::ThingView* Me = Bridge && Bridge->GetSim() ? Bridge->GetCurrentSnapshot().find(Thing) : nullptr;
	// The roll's clock: the camera follows softly while it lasts, and the lock-on eases back in after it.
	const bool bRolling = Me && Me->rollPhase > 0;
	if (bRolling)
	{
		SinceRoll = 0.0f;
	}
	else if (Me && Bridge->GetSpeed() != 0)
	{
		SinceRoll = FMath::Min(SinceRoll + DeltaTime, 100.0f);
	}
	bRollingNow = bRolling;
	// sneed 2026-11-29: with melee or fists the camera stays locked on the focus however you move, sprinting too. With a
	// gun in hand it stays free (free aim, docs/design/lock-on.md) unless Settings > Controls locks it for guns as well;
	// holding aim always frees it.
	if (!Me || Me->focusTarget == colony::kNoEntity || bAimHeld || (HasGunDrawn() && !Rim3DKeys::IsRangedFocusCameraEnabled()))
	{
		return;
	}
	const colony::ThingView* Target = Bridge->GetCurrentSnapshot().find(Me->focusTarget);
	if (!Target || Target->level != Level)
	{
		return;
	}
	const FVector2D To(Target->x - Position.X, Target->y - Position.Y);
	if (To.SizeSquared() < 0.09)
	{
		return;
	}
	bFocusLocked = true;
	if (!bFirstPerson && IsMeleeCamera())
	{
		// Elden Ring's lock: from where the camera's pivot is (the eased body), a soft swing round onto the enemy, gentler
		// up close, and the tilt follows the enemy's chest.
		FVector MeFeet;
		FVector TargetFeet;
		if (Bridge->GetBlendedLocation(Thing, MeFeet) && Bridge->GetBlendedLocation(Me->focusTarget, TargetFeet))
		{
			const FVector From = bSmoothFeetValid ? SmoothFeet : MeFeet;
			const FVector2D Across(TargetFeet.X - From.X, TargetFeet.Y - From.Y);
			const float Metres = static_cast<float>(Across.Size() / 100.0);
			if (Metres > 0.3f)
			{
				// From a little to the right of the line through you to the enemy (Elden Ring's lock sits off to the side): the
				// view straight down that line hid the enemy behind your back (PC recordings 2026-11-29, enemy 1 m off).
				const float WantYaw = FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(Across.Y), static_cast<float>(Across.X))) - ProtagonistMeleeLockSideYaw;
				const float Near = FMath::Clamp(Metres / ProtagonistMeleeLockNear, 0.25f, 1.0f);
				const float YawShare = 1.0f - FMath::Exp(-DeltaTime / ProtagonistMeleeLockEaseSeconds);
				const float YawCap = ProtagonistMeleeLockTurn * Near * DeltaTime;
				Yaw = FRotator::NormalizeAxis(Yaw + FMath::Clamp(FMath::FindDeltaAngleDegrees(Yaw, WantYaw) * YawShare * Near, -YawCap, YawCap));
				// Its chest: a body on the ground has it a hand's breadth up (the view tips down to the finisher, which it
				// looked straight past before: PC recording 2026-11-29).
				const colony::ThingView* FocusView = Bridge->GetCurrentSnapshot().find(Me->focusTarget);
				const double ChestUp = FocusView && (FocusView->downed || FocusView->dead) ? 25.0 : 110.0;
				const double Rise = (TargetFeet.Z + ChestUp) - (From.Z + ProtagonistPivotHeight);
				const float Slope = FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(Rise), FMath::Max(150.0f, static_cast<float>(Across.Size()))));
				const float WantPitch = FMath::Clamp(ProtagonistMeleeLockPitchBase + Slope * ProtagonistMeleeLockPitchShare,
					ProtagonistMeleeLockPitchMin, ProtagonistMeleeLockPitchMax);
				Pitch = FMath::Lerp(Pitch, WantPitch, 1.0f - FMath::Exp(-DeltaTime / ProtagonistMeleeLockPitchSeconds));
			}
		}
		return;
	}
	const float Wanted = FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(To.Y), static_cast<float>(To.X)));
	// Eased, not a fixed spin (sneed 2026-11-19: after a roll the view whipped back to the enemy): it closes a share of
	// the gap each frame, capped at the turn rate; in a roll softer and slower, easing back to full after it, so the view
	// glides along with the roll and never has a gap to swing across at its end.
	const float Recentre = bRolling ? 0.0f : ProtagonistSmooth(SinceRoll / ProtagonistFocusRecentreSeconds);
	const float Cap = (bFirstPerson ? ProtagonistFocusTurnFirst : ProtagonistFocusTurnThird)
		* FMath::Lerp(ProtagonistFocusRollShare, 1.0f, Recentre);
	const float Gap = FMath::FindDeltaAngleDegrees(Yaw, Wanted);
	const float Share = 1.0f - FMath::Exp(-DeltaTime / FMath::Lerp(ProtagonistFocusRollEaseSeconds, ProtagonistFocusEaseSeconds, Recentre));
	const float Step = FMath::Clamp(Gap * Share, -Cap * DeltaTime, Cap * DeltaTime);
	Yaw = FRotator::NormalizeAxis(Yaw + Step);
}

bool AProtagonistPawn::IsBodyHiddenInView() const
{
	return bScopeView || (bFirstPerson && bRollingNow);
}

float AProtagonistPawn::GetFieldOfView() const
{
	return Camera ? Camera->FieldOfView : 80.0f;
}

FRotator AProtagonistPawn::GetFeelRotation() const
{
	return Camera ? Camera->GetRelativeRotation() : FRotator::ZeroRotator;
}

float AProtagonistPawn::GetMotionBlurAmount() const
{
	return Camera ? Camera->PostProcessSettings.MotionBlurAmount : 0.0f;
}

void AProtagonistPawn::Move(double Right, double Forward, bool bWalk, float DeltaTime)
{
	WantedStep = FVector2D::ZeroVector;
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim())
	{
		return;
	}
	// A paused game freezes the body; the view still turns. So does a climb: the sim moves the colonist.
	ClimbWait = FMath::Max(0.0f, ClimbWait - DeltaTime);
	if (Bridge->GetSpeed() == 0 || bClimbing)
	{
		Velocity = FVector2D::ZeroVector;
		return;
	}
	// Lifting a downed person onto the back or setting them down (pawn-carry.md): the body stands still, as the sim has it.
	if (const colony::ThingView* Lugger = Bridge->GetCurrentSnapshot().find(Thing); Lugger && (Lugger->carryPhase == 1 || Lugger->carryPhase == 3))
	{
		Velocity = FVector2D::ZeroVector;
		TargetSpeed = 0.0f;
		return;
	}
	// Held for an instant by a blow (docs/design/hitstop.md): the pace it had goes on afterwards.
	if (const colony::ThingView* Struck = Bridge->GetCurrentSnapshot().find(Thing); Struck && Struck->struckStill)
	{
		return;
	}
	const colony::Map& Map = Bridge->GetSim()->map();
	const colony::BodyMotionSystem& Bodies = Bridge->GetSim()->combat().motion();

	// Locked on with a blade the view sits off to the side of the line to the enemy: the keys stay on that line (W walks
	// at the enemy, A and D circle it).
	const float MoveYaw = Yaw + (bFocusLocked && IsMeleeCamera() ? ProtagonistMeleeLockSideYaw : 0.0f);
	const double YawRadians = FMath::DegreesToRadians(static_cast<double>(MoveYaw));
	const FVector2D Ahead(FMath::Cos(YawRadians), FMath::Sin(YawRadians));
	const FVector2D Side(-Ahead.Y, Ahead.X);
	const FVector2D Wanted = (Ahead * Forward + Side * Right).GetSafeNormal();
	FVector2D Target = FVector2D::ZeroVector;
	if (!Wanted.IsNearlyZero())
	{
		// Ground and slope slow the walk the way they slow every pawn (the sim's own numbers).
		const float Factor = colony::walkSpeedFactor(Map, static_cast<float>(Position.X), static_cast<float>(Position.Y),
			static_cast<float>(Wanted.X), static_cast<float>(Wanted.Y)) *
			colony::footingSpeedFactor(Map, static_cast<float>(Position.X), static_cast<float>(Position.Y), static_cast<float>(Wanted.X), static_cast<float>(Wanted.Y));
		// ... and so do load, worn weight and hunger (a starving colonist walks at 75%): the sim's own factor.
		const colony::ThingView* Self = Bridge->GetCurrentSnapshot().find(Thing);
		const float SimFactor = Self ? (Self->moveFactor <= 0.0f ? 0.0f : FMath::Clamp(Self->moveFactor, 0.05f, 2.0f)) : 1.0f;  // (0: feet that are held)
		// Walk, run or sprint (sneed 2026-11-29, docs/design/gait.md): the sim's GaitRules share of the colonist's pace
		// (40%, 140%, 210%).
		const colony::GaitRules& Gaits = Bridge->GetSim()->gaitRules();
		float Speed = CruiseSpeed * Gaits.factor(bSprinting ? colony::Gait::Sprint : (bWalk || bCrouched ? colony::Gait::Walk : colony::Gait::Run));
		// Shooting slows you down (sneed 2026-12-28): walking, running and sprinting all come down to one pace.
		if (IsShotSlowed())
		{
			Speed = FMath::Min(Speed, CruiseSpeed * Gaits.factor(colony::Gait::Run) * ShotSlowPace);
		}
		// Through one of its own sword attacks the feet only shuffle (PC recording 2026-11-29: a heavy started from a sprint
		// slid on at 5.5 m/s right past the enemy, the swing playing over a glide). A running attack's own clip carries it.
		if (Self && Self->meleeKind != 255 && Self->meleePhase != colony::MeleePhase::Ready)
		{
			// "Move while attacking" (sneed 2026-12-27): asked for in full, the sim lets through what the attack allows.
			Speed = Self->meleeWalks ? FMath::Min(Speed, CruiseSpeed * Gaits.factor(colony::Gait::Run)) : FMath::Min(Speed, ProtagonistSwingShuffleSpeed);
		}
		// Whirling, at the share of a run that the move allows (docs/design/martial-arts.md).
		if (const colony::MartialView* Whirl = UMartialSubsystem::Find(Bridge->GetCurrentSnapshot(), Thing); Whirl && Whirl->pace > 0.0f)
		{
			// (Under a flurry in full: the sim lets its share of it through.)
			Speed = CruiseSpeed * Gaits.factor(colony::Gait::Run) * (UMartialSubsystem::IsBareHanded(Whirl->kind) ? 1.0f : Whirl->pace);
		}
		else if (Whirl && UMartialSubsystem::IsBareHanded(Whirl->kind))
		{
			Speed = 0.0f;  // behind a guard
		}
		Target = Wanted * Speed * Factor * SimFactor;
	}
	TargetSpeed = static_cast<float>(Target.Size());
	WantedStep = Target / colony::kStepsPerRealSecondAt1x;
	if (bSimLed)
	{
		// Hanging or in cover: the sim moves the body; the keys are sent as the way to go.
		Velocity = FVector2D::ZeroVector;
		if (!Wanted.IsNearlyZero() && TargetSpeed > 0.1f)
		{
			PushIntent = Wanted * (static_cast<double>(TargetSpeed) / colony::kStepsPerRealSecondAt1x);
		}
		return;
	}
	Velocity = FMath::Vector2DInterpTo(Velocity, Target, DeltaTime, ProtagonistAcceleration);
	if (Velocity.SizeSquared() < 1.0e-6f)
	{
		Velocity = FVector2D::ZeroVector;
		return;
	}
	// Walking at stairs or a ladder from beside their foot (or head): the walk is steered onto the cell they are climbed
	// from, and climbs on from there (sneed 2026-12-07: "I can't traverse stairs"; the climb only starts on that cell).
	if (!Wanted.IsNearlyZero() && ClimbWait <= 0.0f)
	{
		const colony::CellPos Here{FMath::FloorToInt32(Position.X), FMath::FloorToInt32(Position.Y), Level};
		const FVector2D Probe = Position + Wanted * (colony::kPawnRadius + 0.4);
		const colony::CellPos Into{FMath::FloorToInt32(Probe.X), FMath::FloorToInt32(Probe.Y), Level};
		const colony::CellPos Under{Into.x, Into.y, Level - 1};
		for (const colony::LevelLink& Link : Map.levelLinks())
		{
			if (Link.wall || Link.low == Here || Link.high == Here)
			{
				continue;
			}
			const bool bAtStairs = (Map.inBounds(Into) && Map.buildingAt(Into) == Link.building) || (Map.inBounds(Under) && Map.buildingAt(Under) == Link.building);
			if (!bAtStairs)
			{
				continue;
			}
			for (const colony::CellPos& End : {Link.low, Link.high})
			{
				if (End.level != Level || FMath::Abs(End.x - Here.x) > 1 || FMath::Abs(End.y - Here.y) > 1 || !Map.walkable(End))
				{
					continue;
				}
				const FVector2D ToEnd = FVector2D(End.x + 0.5, End.y + 0.5) - Position;
				if (FVector2D::DotProduct(ToEnd.GetSafeNormal(), Wanted) > -0.3)
				{
					Velocity = ToEnd.GetSafeNormal() * Velocity.Size();
					SteerStairs = Link.building;
					SteerStairsSeconds = 1.5f;
				}
			}
		}
	}
	SteerStairsSeconds = FMath::Max(0.0f, SteerStairsSeconds - DeltaTime);
	if (Wanted.IsNearlyZero() || SteerStairsSeconds <= 0.0f)
	{
		SteerStairs = colony::kNoEntity;
	}

	// The whole move, or sliding along one axis (a wall), or no move: the sim does the same.
	const FVector2D Delta = Velocity * DeltaTime;
	const auto Fits = [&](const FVector2D& Try)
	{
		// The player may swim: deep water counts as open (docs/design/water.md), as the sim's DirectMove does. Other
		// standing bodies stop the walk the same way (sneed 2026-11-18: no running through people).
		const float ToX = static_cast<float>(Position.X + Try.X);
		const float ToY = static_cast<float>(Position.Y + Try.Y);
		if (bPerched)
		{
			// On a wall's top, a roof or a rock top (docs/design/parkour.md): along it, up onto a higher top or off its
			// edge, all as the sim's parkour sees the map; only a block (a tree, a wall too high) stops the walk.
			const colony::ParkourColumn Column = Bridge->GetSim()->parkour().column(FMath::FloorToInt32(ToX), FMath::FloorToInt32(ToY), Level);
			return Map.inBounds(colony::CellPos{FMath::FloorToInt32(ToX), FMath::FloorToInt32(ToY), 0}) && Column.kind != colony::ParkourColumn::Kind::Blocked;
		}
		// ... nor into the fighting room of someone it is fighting (SoulsRules fightRoom; PC recording 2026-11-29: the hips
		// went inside each other and the lock-on view swung round as they crossed).
		// Furniture and every other solid thing by its real shape (docs/design/solids.md), as the sim's DirectMove: running into
		// one leaves the body stopped, and the push sent to the sim may knock it over.
		return colony::swimmerFitsAt(Map, ToX, ToY, colony::kPawnRadius, Level) &&
			colony::solidsClearFrom(Map, static_cast<float>(Position.X), static_cast<float>(Position.Y), ToX, ToY, colony::kPawnRadius, Level) &&
			Bodies.bodiesClear(Thing, static_cast<float>(Position.X), static_cast<float>(Position.Y), ToX, ToY, Level) &&
			Bridge->GetSim()->melee().fightRoomClear(Thing, static_cast<float>(Position.X), static_cast<float>(Position.Y), ToX, ToY, Level);
	};
	// Pushing into stairs or a ladder (or back towards them from their head, into the stairwell over them, which may
	// have a floor laid) climbs them. A climbable wall is the same (docs/design/climbing.md): walking into it climbs it,
	// walking off its top edge climbs back down.
	if (!Wanted.IsNearlyZero() && !Delta.IsNearlyZero(1.0e-7) && ClimbWait <= 0.0f)
	{
		const colony::CellPos Here{FMath::FloorToInt32(Position.X), FMath::FloorToInt32(Position.Y), Level};
		const FVector2D Lead = Position + Delta + Wanted * (colony::kPawnRadius + 0.05);
		const bool bBlocked = !Fits(Delta);
		for (const colony::LevelLink& Link : Map.levelLinks())
		{
			if (Link.low != Here && Link.high != Here)
			{
				continue;
			}
			const colony::CellPos Into{FMath::FloorToInt32(Lead.X), FMath::FloorToInt32(Lead.Y), Level};
			const colony::CellPos Under{Into.x, Into.y, Level - 1};
			const bool bIntoStairs = (Map.inBounds(Into) && Map.buildingAt(Into) == Link.building) || (Map.inBounds(Under) && Map.buildingAt(Under) == Link.building);
			const colony::CellPos Other = Link.low == Here ? Link.high : Link.low;
			const FVector2D Towards = FVector2D(Other.x - Here.x, Other.y - Here.y).GetSafeNormal();
			// Steered onto the foot (above): climbs on whichever way the keys point, as long as it isn't away.
			const bool bSteered = SteerStairs == Link.building && FVector2D::DotProduct(Towards, Wanted) > -0.3;
			if (((bBlocked || bIntoStairs) && FVector2D::DotProduct(Towards, Wanted) > ProtagonistClimbDot) || bSteered ||
				(bIntoStairs && FVector2D::DotProduct(Towards, Wanted) > 0.2))
			{
				bClimbWanted = true;
				ClimbDirection = bSteered ? Towards : Wanted;
				SteerStairs = colony::kNoEntity;
				ClimbWait = ProtagonistClimbWait;
				Velocity = FVector2D::ZeroVector;
				return;
			}
		}
	}
	// Swept in short pieces, each the whole piece or sliding along one axis, until one won't go (ProtagonistMovePieceM).
	const int32 Pieces = FMath::Clamp(FMath::CeilToInt32(Delta.Size() / ProtagonistMovePieceM), 1, 64);
	bool bStopped = false;
	for (int32 Index = 0; Index < Pieces && !bStopped; ++Index)
	{
		const FVector2D Piece = Delta / static_cast<double>(Pieces);
		bool bPieceMoved = false;
		for (const FVector2D& Try : {Piece, FVector2D(Piece.X, 0.0), FVector2D(0.0, Piece.Y)})
		{
			if (!Try.IsNearlyZero(1.0e-7) && Fits(Try))
			{
				Position += Try;
				bPieceMoved = true;
				break;
			}
		}
		bStopped = !bPieceMoved;
	}
	if (bStopped)
	{
		// Pushed into something the body can't walk into (a wall, a rock face, an upper floor's edge): the sim is sent
		// the place pushed for, a step's walk beyond, so it sees the push and climbs, mantles or drops (parkour.md).
		if (!Wanted.IsNearlyZero() && TargetSpeed > 0.1f)
		{
			PushIntent = Wanted * (static_cast<double>(TargetSpeed) / colony::kStepsPerRealSecondAt1x);
		}
		Velocity = FVector2D::ZeroVector;
	}
}

void AProtagonistPawn::Look(float YawDegrees, float PitchDegrees)
{
	Yaw = FRotator::NormalizeAxis(Yaw + YawDegrees);
	Pitch = FMath::Clamp(Pitch + PitchDegrees, -ProtagonistMaxPitch, ProtagonistMaxPitch);
}

void AProtagonistPawn::Zoom(float Notches)
{
	// With a building in hand the wheel picks the building instead (U10).
	if (const UWorld* World = GetWorld())
	{
		if (UHandsOnSubsystem* Hands = World->GetSubsystem<UHandsOnSubsystem>(); Hands && Hands->HandleWheel(Notches))
		{
			return;
		}
		// Somebody of the story asks something: the wheel goes through the answers (docs/design/story.md "In the city").
		if (UQuestPanelSubsystem* Quests = World->GetSubsystem<UQuestPanelSubsystem>(); Quests && Quests->IsAsked())
		{
			Quests->PickAnswer(Notches > 0.0f ? -1 : 1);
			return;
		}
		// Free hand mode: the wheel reaches further or closer (docs/design/free-hand.md).
		if (UFreeHandSubsystem* FreeHand = World->GetSubsystem<UFreeHandSubsystem>(); FreeHand && FreeHand->HandleWheel(Notches))
		{
			return;
		}
		// Something held with the mind: the wheel brings it nearer or sends it off (docs/design/abilities.md).
		if (UAbilitySubsystem* Abilities = World->GetSubsystem<UAbilitySubsystem>(); Abilities && Abilities->HandleWheel(Notches))
		{
			return;
		}
		// A dimensional door is being aimed: nearer or farther.
		if (USpellSubsystem* Spells = World->GetSubsystem<USpellSubsystem>(); Spells && Spells->HandleWheel(Notches))
		{
			return;
		}
	}
	ArmLength = FMath::Clamp(ArmLength * FMath::Pow(ProtagonistZoomPerNotch, Notches), kMinArm, kMaxArm);
}

bool AProtagonistPawn::IsFirstPersonWanted()
{
	ProtagonistLoadFirstPerson();
	return GProtagonistFirstPerson.GetValueOnGameThread() != 0;
}

void AProtagonistPawn::SetFirstPerson(bool bFirst)
{
	ProtagonistLoadFirstPerson();
	GProtagonistFirstPerson->Set(bFirst ? 1 : 0, ECVF_SetByGameSetting);
	FirstPersonOutFor = ProtagonistFirstPersonWait;
	UpdateFirstPerson(0.0f);
	SnapCamera();
}

void AProtagonistPawn::ToggleFirstPerson()
{
	const bool bFirst = !IsFirstPersonWanted();
	SetFirstPerson(bFirst);
	if (GConfig)
	{
		GConfig->SetBool(ProtagonistControlsSection, TEXT("FirstPerson"), bFirst, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}

float AProtagonistPawn::GetFirstPersonFov()
{
	ProtagonistLoadFirstPerson();
	return FMath::Clamp(GProtagonistFirstPersonFov.GetValueOnGameThread(), 60.0f, 120.0f);
}

void AProtagonistPawn::SetFirstPersonFov(float Degrees)
{
	ProtagonistLoadFirstPerson();
	GProtagonistFirstPersonFov->Set(FMath::Clamp(Degrees, 60.0f, 120.0f), ECVF_SetByGameSetting);
	ProtagonistSaveFirstPerson(TEXT("FirstPersonFov"), GetFirstPersonFov());
}

float AProtagonistPawn::GetFirstPersonMotion()
{
	ProtagonistLoadFirstPerson();
	return FMath::Clamp(GProtagonistFirstPersonMotion.GetValueOnGameThread(), 0.0f, 1.5f);
}

void AProtagonistPawn::SetFirstPersonMotion(float Share)
{
	ProtagonistLoadFirstPerson();
	GProtagonistFirstPersonMotion->Set(FMath::Clamp(Share, 0.0f, 1.5f), ECVF_SetByGameSetting);
	ProtagonistSaveFirstPerson(TEXT("FirstPersonMotion"), GetFirstPersonMotion());
}

bool AProtagonistPawn::CanFirstPerson() const
{
	const UWorld* World = GetWorld();
	const USimSubsystem* Bridge = GetBridge();
	const UProtagonistSubsystem* Protagonist = World ? World->GetSubsystem<UProtagonistSubsystem>() : nullptr;
	if (!Bridge || !Bridge->GetSim() || Thing == colony::kNoEntity || bFrozen || !Protagonist || !Protagonist->IsDirectMode())
	{
		return false;
	}
	const colony::ThingView* Me = Bridge->GetCurrentSnapshot().find(Thing);
	if (!Me || Me->dead || Me->downed || Me->asleep || Me->knockedDown || Me->swimming || (Me->riding != 0 && !colony::rideOnTrain(Me->riding)) || Me->flying.on ||
		Me->gliding.open > 0.0f || Me->levitation.on || Me->hang.on || Me->carriedBy != colony::kNoEntity || Me->meleeFinisher != 0 ||
		Me->executing != colony::kNoEntity || Me->executedBy != colony::kNoEntity)
	{
		return false;
	}
	const colony::Sim* Sim = Bridge->GetSim();
	if (Sim->things().registry().valid(Thing) && Sim->melee().executing(Thing))
	{
		return false;
	}
	// The free hand has its own view from the eyes (J).
	if (const UFreeHandSubsystem* FreeHand = World->GetSubsystem<UFreeHandSubsystem>(); FreeHand && FreeHand->IsOn())
	{
		return false;
	}
	const USimPawnSubsystem* Pawns = World->GetSubsystem<USimPawnSubsystem>();
	const ASimPawnActor* Drawn = Pawns ? Pawns->FindPawn(Thing) : nullptr;
	// A body that can be looked out of: its head folds away and its arms take the gun.
	const USkeletalMeshComponent* Mesh = Drawn ? Drawn->GetMakeHumanMesh() : nullptr;
	return Mesh && !Drawn->IsRagdoll() && Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance()) != nullptr;
}

void AProtagonistPawn::UpdateFirstPerson(float DeltaTime)
{
	const bool bWas = bFirstPerson;
	if (!IsFirstPersonWanted() || !CanFirstPerson())
	{
		bFirstPerson = false;
		FirstPersonOutFor = 0.0f;
	}
	else if (!bFirstPerson)
	{
		FirstPersonOutFor += DeltaTime;
		bFirstPerson = FirstPersonOutFor >= ProtagonistFirstPersonWait || !bFirstPersonBefore;
	}
	if (bFirstPerson != bWas)
	{
		bFirstPersonBefore = true;
		bEyeValid = false;
		bSmoothFeetValid = false;
	}
	ProtagonistNearClip(bFirstPerson);
}

void AProtagonistPawn::EndPlay(const EEndPlayReason::Type Reason)
{
	ProtagonistNearClip(false);
	Super::EndPlay(Reason);
}

FVector AProtagonistPawn::FirstPersonEye(const FVector& Feet, double BodyScale)
{
	// Where the neck is over the feet as the body was last animated, before first person moved it: standing, crouched, lying,
	// stepping up. Smoothed, so a step is felt and not shaken; turned with the look, so it never trails a turn.
	FVector Want(0.0, 0.0, kEyeHeight * BodyScale);
	bool bLow = false;
	const USimPawnSubsystem* Pawns = GetWorld() ? GetWorld()->GetSubsystem<USimPawnSubsystem>() : nullptr;
	const ASimPawnActor* Drawn = Pawns && Thing != colony::kNoEntity ? Pawns->FindPawn(Thing) : nullptr;
	const USkeletalMeshComponent* Mesh = Drawn ? Drawn->GetMakeHumanMesh() : nullptr;
	const FRotator Facing(0.0, Yaw, 0.0);
	if (const UMakeHumanAnimInstance* Anim = Mesh ? Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance()) : nullptr)
	{
		FFirstPersonBodyRead Read;
		FVector Neck = FVector::ZeroVector;
		if (Anim->GetFirstPersonRead(Read))
		{
			Neck = Mesh->GetComponentTransform().TransformPosition(Read.Neck);
		}
		else
		{
			Neck = Mesh->GetSocketLocation(TEXT("neck_01"));
		}
		const FVector Off = Facing.UnrotateVector(Neck - Drawn->GetActorLocation());
		if (Off.Size() < 260.0)
		{
			Want = Off + FVector(ProtagonistEyeBeforeNeck, 0.0, ProtagonistEyeOverNeck) * BodyScale;
			bLow = Want.Z < 80.0 * BodyScale;  // lying: the head is far ahead of the middle of the body
		}
	}
	if (!bLow)
	{
		const FVector2D Lean = FVector2D(Want.X, Want.Y).GetClampedToMaxSize(ProtagonistEyeLeanMost * BodyScale);
		Want.X = Lean.X;
		Want.Y = Lean.Y;
	}
	if (!bEyeValid)
	{
		EyeOffset = Want;
		bEyeValid = true;
	}
	else if (CameraDelta > 0.0f)
	{
		const double Rise = 1.0 - FMath::Exp(-CameraDelta / ProtagonistEyeRiseSeconds);
		const double Side = 1.0 - FMath::Exp(-CameraDelta / ProtagonistEyeSideSeconds);
		EyeOffset = FVector(FMath::Lerp(EyeOffset.X, Want.X, Side), FMath::Lerp(EyeOffset.Y, Want.Y, Side), FMath::Lerp(EyeOffset.Z, Want.Z, Rise));
	}
	FVector Eye = Feet + Facing.RotateVector(EyeOffset);
	// Close to a wall the eyes stay on this side of it.
	const USimSubsystem* Bridge = GetBridge();
	const colony::ThingView* Me = Bridge && Bridge->GetSim() ? Bridge->GetCurrentSnapshot().find(Thing) : nullptr;
	if (Me)
	{
		const FVector From(Feet.X, Feet.Y, Eye.Z);
		const FVector Way = (Eye - From).GetSafeNormal2D();
		if (!Way.IsNearlyZero())
		{
			const FVector Origin = Bridge->GetWorldOrigin();
			const FVector A = (From - Origin) / 100.0;
			const FVector B = (Eye + Way * ProtagonistEyeWallGap - Origin) / 100.0;
			const colony::TraceHit Hit = Bridge->GetSim()->combat().trace(static_cast<float>(A.X), static_cast<float>(A.Y), static_cast<float>(A.Z),
				static_cast<float>(B.X), static_cast<float>(B.Y), static_cast<float>(B.Z), Me->level, Thing,
				colony::CellPos{FMath::FloorToInt32(Me->x), FMath::FloorToInt32(Me->y), Me->level}, false);
			if (Hit.kind != colony::ProjectileHitKind::None)
			{
				const double Free = FMath::Max(0.0, FVector::Dist2D(Origin + FVector(Hit.x, Hit.y, Hit.z) * 100.0, From) - ProtagonistEyeWallGap);
				Eye = From + Way * FMath::Min(Free, FVector::Dist2D(Eye, From));
			}
		}
	}
	return Eye;
}

void AProtagonistPawn::SnapCamera()
{
	bSmoothFeetValid = false;
	UpdateCamera();
}

bool AProtagonistPawn::Reconcile(const FVector2D& SimPosition)
{
	if (FVector2D::Distance(Position, SimPosition) > ProtagonistReconcileDistance)
	{
		Position = SimPosition;
		Velocity = FVector2D::ZeroVector;
		return true;
	}
	return false;
}

void AProtagonistPawn::SetSimPosition(const FVector2D& SimPosition)
{
	Position = SimPosition;
	Velocity = FVector2D::ZeroVector;
}

void AProtagonistPawn::BlinkTo(const FVector2D& SimPosition, int32 InLevel)
{
	Position = SimPosition;
	Level = InLevel;
	bClimbing = false;
	SnapCamera();
}

void AProtagonistPawn::PassDoors()
{
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim())
	{
		return;
	}
	const colony::Snapshot& Now = Bridge->GetCurrentSnapshot();
	if (DoorStep > Now.steps)
	{
		DoorStep = -1;  // another game
		DoorShift = FVector::ZeroVector;
	}
	const colony::ThingView* Me = nullptr;
	for (const colony::PortalPass& Pass : Now.portalPasses)
	{
		if (Pass.what != Thing || Pass.step <= DoorStep)
		{
			continue;
		}
		DoorStep = Pass.step;
		const FVector Shift(Pass.dx, Pass.dy, Pass.dz);
		Me = Me ? Me : Now.find(Thing);
		// Only if the local body isn't there already (set by the sim meanwhile).
		if (Me && FVector2D::Distance(Position + FVector2D(Shift), FVector2D(Me->x, Me->y)) < FVector2D::Distance(Position, FVector2D(Me->x, Me->y)))
		{
			Position += FVector2D(Shift);
			Level = Me->level;
		}
		SmoothFeet += Shift * 100.0;
		// Straight back through while the camera had not followed yet: it is where it belongs again.
		DoorShift = (DoorShift + Shift * 100.0).IsNearlyZero(5.0) ? FVector::ZeroVector : Shift * 100.0;
	}
}

void AProtagonistPawn::FollowSim(const FVector2D& SimPosition, int32 SimLevel, bool bSimClimbing, bool bInSimLed)
{
	if (bInSimLed && !bSimClimbing)
	{
		bSimLed = true;
		bClimbing = false;
		Level = SimLevel;
		Position = SimPosition;
		Velocity = FVector2D::ZeroVector;
		return;
	}
	bSimLed = false;
	if (bSimClimbing)
	{
		// Kept on the sim's place while it carries the body: the walk sent each step is this place, and one left where
		// the move began pulled the body back the moment the move ended (PC smoke 2026-12-08: 34 cm back, in the step
		// after a vault, before the local body was set to where it landed).
		bClimbing = true;
		Position = SimPosition;
		Velocity = FVector2D::ZeroVector;
		return;
	}
	if (bClimbing || SimLevel != Level)
	{
		// Off the stairs: on at the other end, on its level.
		bClimbing = false;
		Level = SimLevel;
		SetSimPosition(SimPosition);
	}
}

bool AProtagonistPawn::TakeClimbRequest(FVector2D& OutDirection)
{
	if (!bClimbWanted)
	{
		return false;
	}
	bClimbWanted = false;
	OutDirection = ClimbDirection;
	return true;
}

FVector AProtagonistPawn::GetViewLocation() const
{
	// The aim's own place: the camera component is nudged on top of it by the kick and the shake.
	return GetActorLocation();
}

FVector AProtagonistPawn::GetViewDirection() const
{
	return GetActorRotation().Vector();
}

// The camera follows where the colonist is drawn (the sim's blended position), so it moves as
// smoothly as the body does; the feet fall back to the local position before the first snapshot.
void AProtagonistPawn::UpdateCamera()
{
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim())
	{
		return;
	}
	FVector Feet;
	if (Thing == colony::kNoEntity || !Bridge->GetBlendedLocation(Thing, Feet))
	{
		Feet = Bridge->SimToWorld(static_cast<float>(Position.X), static_cast<float>(Position.Y), 0);
	}
	// The execution's camera swing (ProtagonistExecute*): eased in fast, out slowly.
	{
		const colony::Sim* ExecSim = Bridge->GetSim();
		const bool bExecuting = Thing != colony::kNoEntity && ExecSim->things().registry().valid(Thing) && ExecSim->melee().executing(Thing);
		const float ExecSeconds = bExecuting ? ProtagonistExecuteInSeconds : ProtagonistExecuteOutSeconds;
		const float ExecShare = CameraDelta > 0.0f ? 1.0f - FMath::Exp(-CameraDelta / ExecSeconds) : 0.0f;
		ExecutionCam = FMath::Lerp(ExecutionCam, bExecuting ? 1.0f : 0.0f, ExecShare);
	}
	const float ExecBlend = ProtagonistSmooth(ExecutionCam);
	const FRotator Look(FMath::Lerp(static_cast<float>(Pitch), ProtagonistExecutePitch, ProtagonistExecutePitchShare * ExecBlend),
		Yaw + ProtagonistExecuteYaw * ExecBlend, 0.0);
	const float Blend = ProtagonistSmooth(AimBlend);
	// The eyes and the camera's pivot were set for the 1.80 m man: they follow this colonist's own height, so a short
	// colonist sees the world from lower down (docs/design/gear-size.md).
	double BodyScale = 1.0;
	if (const USimPawnSubsystem* Pawns = GetWorld() ? GetWorld()->GetSubsystem<USimPawnSubsystem>() : nullptr)
	{
		if (const ASimPawnActor* Drawn = Thing != colony::kNoEntity ? Pawns->FindPawn(Thing) : nullptr)
		{
			BodyScale = FMath::Clamp(Drawn->GetBodyScale(), 0.5f, 1.5f);
			// A swimming body floats up from the bottom; the eyes and the camera go with it (docs/design/water.md, W4).
			Feet.Z += Drawn->GetSwimLiftCm();
		}
	}
	// The soft follow (third person only): the pivot glides after the drawn body, more in a roll, not at all while aimed.
	const double Trail = FVector::Dist(SmoothFeet, Feet);
	if (!bSmoothFeetValid || bFirstPerson || Trail > ProtagonistFollowTeleport)
	{
		SmoothFeet = Feet;
		bSmoothFeetValid = true;
	}
	else if (CameraDelta > 0.0f)
	{
		// Aimed it still follows softly, just less (sneed 2026-11-23: the view shook while walking and aiming; locked to
		// the body it took every hitch of the drawn position).
		const bool bMelee = IsMeleeCamera();
		const float Seconds = FMath::Lerp(FMath::Lerp(bMelee ? ProtagonistMeleeFollowSeconds : ProtagonistFollowRunSeconds, ProtagonistFollowRollSeconds, ProtagonistSmooth(RollFollow)),
			ProtagonistFollowAimSeconds, Blend);
		const double Share = Seconds > 1.0e-3f ? 1.0 - FMath::Exp(-CameraDelta / Seconds) : 1.0;
		const double ShareUp = bMelee ? 1.0 - FMath::Exp(-CameraDelta / ProtagonistMeleeFollowUpSeconds) : Share;
		SmoothFeet = FVector(FMath::Lerp(SmoothFeet.X, Feet.X, Share), FMath::Lerp(SmoothFeet.Y, Feet.Y, Share), FMath::Lerp(SmoothFeet.Z, Feet.Z, ShareUp));
		const FVector Behind = SmoothFeet - Feet;
		if (Behind.Size() > ProtagonistFollowMaxTrail)
		{
			SmoothFeet = Feet + Behind.GetSafeNormal() * ProtagonistFollowMaxTrail;
		}
	}
	CameraTrail = FVector::Dist2D(SmoothFeet, Feet);
	const FVector Eye = Feet + FVector(0.0, 0.0, kEyeHeight * BodyScale) + FRotator(0.0, Yaw, 0.0).Vector() * ProtagonistEyeForward;
	FVector Location;
	EffectiveArm = ArmLength;
	if (bFirstPerson)
	{
		Location = FirstPersonEye(Feet, BodyScale);
		EffectiveArm = 0.0f;
	}
	else
	{
		// Aimed (over the shoulder): the camera comes in close behind and to the right of the colonist.
		const FVector Pivot = SmoothFeet + FVector(0.0, 0.0, ProtagonistPivotHeight * BodyScale);
		EffectiveArm = FMath::Lerp(ArmLength, FMath::Min(ArmLength, ProtagonistAimArm), Blend) * FMath::Lerp(1.0f, ProtagonistExecuteArmShare, ExecBlend);
		// Under a glider (docs/design/gliders.md): further back, so the wing overhead is in the view.
		const USimPawnSubsystem* GlidePawns = GetWorld() ? GetWorld()->GetSubsystem<USimPawnSubsystem>() : nullptr;
		const ASimPawnActor* GlideActor = GlidePawns && Thing != colony::kNoEntity ? GlidePawns->FindPawn(Thing) : nullptr;
		EffectiveArm *= FMath::Lerp(1.0f, ProtagonistGliderArm, FMath::SmoothStep(0.0f, 1.0f, GlideActor ? GlideActor->GetGliderWeight() : 0.0f));
		const FVector Right = FRotator(0.0, Yaw, 0.0).RotateVector(FVector::RightVector);
		// A gun may ask for its own shoulder offset (guns.json "aimCamera": the rocket launcher sits in front of the
		// usual one); it eases over when the gun changes.
		FVector2D WantCamera(ProtagonistAimShoulder, ProtagonistAimLift);
		if (const UWorld* CamWorld = GetWorld())
		{
			if (const UGunRangeSubsystem* CamRange = CamWorld->GetSubsystem<UGunRangeSubsystem>())
			{
				const FVector2D GunCamera = CamRange->GetAimCamera();
				WantCamera = FVector2D(GunCamera.X >= 0.0 ? GunCamera.X : WantCamera.X, GunCamera.Y >= 0.0 ? GunCamera.Y : WantCamera.Y);
			}
		}
		if (AimCameraNow.X < 0.0)
		{
			AimCameraNow = WantCamera;
		}
		AimCameraNow = FMath::Vector2DInterpTo(AimCameraNow, WantCamera, CameraDelta, ProtagonistAimCameraEase);
		// Locked on with a blade (Elden Ring): the view sits a little off the right shoulder, so the enemy straight ahead
		// is seen beside you, not hidden behind your back (PC recording 2026-11-29: you, the camera and the enemy in one
		// line, the enemy out of sight through a running attack).
		const float WantShoulder = bFocusLocked && IsMeleeCamera() ? ProtagonistMeleeLockShoulder : 0.0f;
		LockShoulderNow = FMath::FInterpTo(LockShoulderNow, WantShoulder, CameraDelta, ProtagonistMeleeLockShoulderEase);
		Location = Pivot - Look.Vector() * EffectiveArm + Right * (AimCameraNow.X * Blend + LockShoulderNow * (1.0f - Blend)) +
			FVector(0.0, 0.0, AimCameraNow.Y * BodyScale * Blend);
		// Flying the starship: behind and above the whole hull, the wheel's zoom as it is (docs/design/starship.md).
		FVector ShipMiddle;
		if (const UStarshipSubsystem* Starship = GetWorld() ? GetWorld()->GetSubsystem<UStarshipSubsystem>() : nullptr;
			Starship && Starship->GetPilotView(Thing, ShipMiddle))
		{
			EffectiveArm = ArmLength * ProtagonistStarshipArm;
			Location = ShipMiddle + FVector(0.0, 0.0, ProtagonistStarshipLift) - Look.Vector() * EffectiveArm;
		}
		if (const colony::ThingView* const Passenger = Bridge->GetCurrentSnapshot().find(Thing); Passenger && colony::rideOnTrain(Passenger->riding))
		{
			FTransform Carriage;
			UAircraftSubsystem::FRiderSeat Seat;
			const UAircraftSubsystem* const Seats = GetWorld() ? GetWorld()->GetSubsystem<UAircraftSubsystem>() : nullptr;
			if (ArmLength <= ProtagonistTrainInsideArm && Seats && Seats->GetRiderSeat(Thing, Seat) &&
				URailwaySubsystem::GetCarriage(*Bridge, Passenger->riding, Passenger->rideSeat, Carriage))
			{
				// From the seat itself, not from the body's softened place: that would trail behind at the train's speed.
				FVector From = Carriage.InverseTransformPosition(Seat.Hip + FVector(0.0, 0.0, ProtagonistTrainEyeUp));
				From.Y = FMath::Clamp(From.Y, -70.0, 70.0);  // a little towards the aisle
				const FVector To = Carriage.InverseTransformPosition(Carriage.TransformPosition(From) - Look.Vector() * EffectiveArm);
				// It backs out over the aisle, past the other seats and whoever sits in them.
				const double ArmCm = EffectiveArm;
				const auto Along = [&From, &To, ArmCm](double Share)
				{
					FVector P = FMath::Lerp(From, To, Share);
					P.Y = FMath::Lerp(P.Y, FMath::Clamp(P.Y, -ProtagonistTrainAisle, ProtagonistTrainAisle), FMath::SmoothStep(30.0, 110.0, Share * ArmCm));
					return P;
				};
				double Free = 0.0;
				for (int32 Step = 1; Step <= 32; ++Step)
				{
					const double Share = Step / 32.0;
					if (!URailwaySubsystem::IsInCarriage(Along(Share), ProtagonistTrainRoom))
					{
						break;
					}
					Free = Share;
				}
				TrainArmShare = bInCarriage ? FMath::FInterpTo(TrainArmShare, static_cast<float>(Free), CameraDelta, 12.0f) : static_cast<float>(Free);
				TrainArmShare = FMath::Min(TrainArmShare, static_cast<float>(Free) + 1.0f / 32.0f);  // never through the wall while it eases
				bInCarriage = true;
				EffectiveArm *= TrainArmShare;
				Location = Carriage.TransformPosition(Along(TrainArmShare));
			}
			else
			{
				bInCarriage = false;
				EffectiveArm = FMath::Max(ArmLength * 2.0f, ProtagonistTrainArm);
				Location = Pivot + FVector(0.0, 0.0, ProtagonistTrainLift) - Look.Vector() * EffectiveArm;
			}
		}
		else
		{
			bInCarriage = false;
		}
		// Never under the ground on a hillside.
		const FVector Local = (Location - Bridge->GetWorldOrigin()) / 100.0;
		const colony::Map& Map = Bridge->GetSim()->map();
		// In the insect lair (docs/design/insect-lair.md) the camera comes in as far as the walls and the ceiling leave it room.
		const FVector PivotM = (Pivot - Bridge->GetWorldOrigin()) / 100.0;
		const auto InLair = [&Map](const FVector& P)
		{
			const float X = static_cast<float>(P.X);
			const float Y = static_cast<float>(P.Y);
			const colony::InsectLair& Lair = Map.lair();
			return Lair.in(X, Y) > 0.3f && Lair.pastSeam(X, Y) > -0.5f && P.Z < Lair.ceilingAt(X, Y) - 0.2f && P.Z > Lair.floorAt(X, Y) - 0.5f;
		};
		if (Map.hasDeepLevel() && InLair(PivotM))
		{
			FVector Free = Pivot;
			for (int32 Step = 1; Step <= 24; ++Step)
			{
				const FVector At = FMath::Lerp(Pivot, Location, Step / 24.0);
				const FVector AtM = (At - Bridge->GetWorldOrigin()) / 100.0;
				if (Map.lair().pastSeam(static_cast<float>(AtM.X), static_cast<float>(AtM.Y)) > -0.5f && !InLair(AtM))
				{
					break;
				}
				Free = At;
			}
			Location = Free;
			const float X = static_cast<float>((Location.X - Bridge->GetWorldOrigin().X) / 100.0);
			const float Y = static_cast<float>((Location.Y - Bridge->GetWorldOrigin().Y) / 100.0);
			Location.Z = FMath::Max(Location.Z, Bridge->GetWorldOrigin().Z + Map.lair().floorAt(X, Y) * 100.0 + ProtagonistMinCameraHeight);
		}
		else if ((Local.X >= 0.0 && Local.Y >= 0.0 && Local.X < Map.width() && Local.Y < Map.height()) ||
			Map.inOuterReach(static_cast<float>(Local.X), static_cast<float>(Local.Y)))  // the land past the edge (outland.md)
		{
			const double GroundZ = Bridge->SimToWorld(static_cast<float>(Local.X), static_cast<float>(Local.Y), 0).Z;
			// Under a mountain: not up in the ceiling's rock, nor lower than what it looks at. Eased, so nothing jumps at a mouth.
			const auto UnderRock = [&Map](const FVector& P)
			{
				const colony::CellPos Cell{FMath::FloorToInt32(P.X), FMath::FloorToInt32(P.Y), 0};
				return Map.onGround(Cell) && Map.roof(Cell) == colony::Roof::Thick && Map.terrain(Cell) != colony::Terrain::Rock;
			};
			float WantDrop = 0.0f;
			if (UnderRock(Local) && UnderRock(PivotM) && Pivot.Z < GroundZ + colony::Map::kRockBlockM * 100.0)  // and not over the mountain
			{
				WantDrop = static_cast<float>(FMath::Max(0.0, Location.Z - FMath::Max(GroundZ + ProtagonistUnderRock, Pivot.Z)));
			}
			RockOverDrop = FMath::FInterpTo(RockOverDrop, WantDrop, CameraDelta, ProtagonistUnderRockEase);
			Location.Z = FMath::Max(Location.Z - RockOverDrop, GroundZ + ProtagonistMinCameraHeight);
		}
	}
	// A scoped gun (the bolt-action rifle) fully aimed: straight to the scope, never a first-person view of the arms or
	// gun (sneed 2026-11-22). The camera goes to the eyes with the body hidden, the scope's field of view and its ring
	// drawn over the view (UGunRangeSubsystem). Any other gun keeps the over-the-shoulder aim.
	float ScopeFov = 0.0f;
	if (const UWorld* World = GetWorld())
	{
		if (const UGunRangeSubsystem* Range = World->GetSubsystem<UGunRangeSubsystem>())
		{
			ScopeFov = Range->GetScopeFov();
		}
	}
	bScopeView = bScopeAllowed && ScopeFov > 0.0f && bAimHeld && AimBlend >= ProtagonistScopeAt;
	if (bScopeView && !bFirstPerson)
	{
		Location = Eye;
		EffectiveArm = 0.0f;
	}
	// Free hand mode (J) looks through the colonist's own eyes (sneed 2026-12-04, an exception to third person only):
	// the camera rides the head as it bows and kneels, eased a little so the walk's bob doesn't shake the view; the head
	// itself is folded away (UFreeHandSubsystem) so the view is never from inside it.
	FVector HeadEye = FVector::ZeroVector;
	const UFreeHandSubsystem* FreeHandView = GetWorld() ? GetWorld()->GetSubsystem<UFreeHandSubsystem>() : nullptr;
	const bool bWasFreeHandView = bFreeHandView;
	bFreeHandView = !bScopeView && FreeHandView && FreeHandView->GetFirstPersonEye(Yaw, HeadEye);
	if (bFreeHandView)
	{
		const double Share = !bWasFreeHandView || CameraDelta <= 0.0f ? 1.0 : 1.0 - FMath::Exp(-CameraDelta * 25.0);
		FreeHandEyeNow = FMath::Lerp(FreeHandEyeNow, HeadEye, Share);
		Location = FreeHandEyeNow;
		EffectiveArm = 0.0f;
	}
	// The player's own execution is seen from where it shows best (docs/design/executions.md).
	FRotator View = Look;
	const float RestFov = bFirstPerson ? GetFirstPersonFov() : ProtagonistNormalFov;
	float AimFov = UShooterFeelSubsystem::GetAimFov() * (bFirstPerson ? ProtagonistFirstPersonAimShare : 1.0f);
	if (const UWeaponDrawSubsystem* ViewWeapons = bFirstPerson && GetWorld() ? GetWorld()->GetSubsystem<UWeaponDrawSubsystem>() : nullptr)
	{
		AimFov = FMath::Lerp(RestFov, AimFov, ViewWeapons->GetViewAimZoom());
	}
	float ViewFov = FMath::Lerp(RestFov, AimFov, Blend);
	if (UExecutionSubsystem* Executions = UExecutionSubsystem::Get(GetWorld()); Executions && !bScopeView && !bFreeHandView)
	{
		Executions->BlendCamera(Location, View, ViewFov, CameraDelta);
	}
	SetActorLocationAndRotation(Location, View);
	// Gone through a dimensional door ahead of the camera: it goes on looking in from the other side till it is in as well. The actor itself, and
	// with it every aim, is on the side they are on; only the camera component stands back.
	FVector DoorBack = FVector::ZeroVector;
	if (!DoorShift.IsNearlyZero())
	{
		UPortalSubsystem* Doors = GetWorld() ? GetWorld()->GetSubsystem<UPortalSubsystem>() : nullptr;
		DoorBack = Doors && !bFirstPerson && !bScopeView && !bFreeHandView ? Doors->CameraBack(Location, Feet + FVector(0.0, 0.0, 100.0), DoorShift) : FVector::ZeroVector;
		if (DoorBack.IsZero())
		{
			DoorShift = FVector::ZeroVector;
		}
		else
		{
			// Not in the ground of the side it still stands on.
			const FVector Stands = (Location + DoorBack - Bridge->GetWorldOrigin()) / 100.0;
			const double Low = Bridge->SimToWorld(static_cast<float>(Stands.X), static_cast<float>(Stands.Y), 0).Z + ProtagonistMinCameraHeight;
			DoorBack.Z += FMath::Max(0.0, Low - (Location.Z + DoorBack.Z));
		}
		DoorBack = View.UnrotateVector(DoorBack);
	}
	Camera->SetRelativeLocation(DoorBack);

	// The field of view narrows while aiming, and the camera is nudged by the gun's kick, the shake and a roll (the aim
	// above is not: the crosshair stays where the bullet goes).
	Camera->SetFieldOfView(bScopeView ? ScopeFov : ViewFov);
	if (UWorld* World = GetWorld())
	{
		if (UShooterFeelSubsystem* Feel = World->GetSubsystem<UShooterFeelSubsystem>())
		{
			const FCameraFeel& Nudge = Feel->GetCameraFeel();
			// A sword fight: only a little of the gun's kicks and dips, and almost no blur (the body smeared in every swing).
			const float FeelShare = IsMeleeCamera() ? ProtagonistMeleeFeelShare : 1.0f;
			Camera->SetFieldOfView(bScopeView ? ScopeFov : FMath::Lerp(RestFov, AimFov, Blend) + Nudge.FovAdd * FeelShare);
			Camera->SetRelativeRotation(Nudge.Rotation * FeelShare);
			Camera->SetRelativeLocation(DoorBack + Nudge.Location * FeelShare);
			FPostProcessSettings& PostProcess = Camera->PostProcessSettings;
			PostProcess.bOverride_MotionBlurAmount = true;
			PostProcess.MotionBlurAmount = IsMeleeCamera() ? FMath::Min(Nudge.MotionBlur, ProtagonistMeleeBlurMax) : Nudge.MotionBlur;
			// A dash or a whirl smears by its own switch, in a sword fight's camera too (Feel.MoveBlur).
			PostProcess.MotionBlurAmount = FMath::Max(PostProcess.MotionBlurAmount, 0.85f * Nudge.MoveBlur);
			PostProcess.bOverride_MotionBlurMax = true;
			PostProcess.MotionBlurMax = 5.0f + 7.0f * Nudge.MoveBlur;
			// Unreal blurs as if a frame lasted 1/30 s, whatever the real frame rate; this is half of that.
			PostProcess.bOverride_MotionBlurTargetFPS = true;
			PostProcess.MotionBlurTargetFPS = Nudge.MoveBlur > 0.3f ? ProtagonistBlurFps / 2 : ProtagonistBlurFps;
			PostProcess.bOverride_VignetteIntensity = true;
			PostProcess.VignetteIntensity = ProtagonistBaseVignette + Nudge.Vignette;
			PostProcess.bOverride_SceneFringeIntensity = true;
			PostProcess.SceneFringeIntensity = Nudge.Fringe;
			// Cinematic depth of field on the colonist, like a film camera. Off by default (sneed 2026-11-29: the distance
			// went blurry while moving about); Look.DepthOfField 2 brings it back. Never in first person or while aiming.
			const float FStop = GProtagonistDepthOfField.GetValueOnGameThread();
			const bool bFocus = FStop > 0.0f && !bScopeView && Blend < 0.99f && EffectiveArm > 1.0f;
			PostProcess.bOverride_DepthOfFieldFocalDistance = bFocus;
			PostProcess.bOverride_DepthOfFieldFstop = bFocus;
			PostProcess.bOverride_DepthOfFieldSensorWidth = bFocus;
			if (bFocus)
			{
				PostProcess.DepthOfFieldFocalDistance = static_cast<float>(EffectiveArm);
				// A wider aperture number while the aim blends in, so the blur fades out smoothly.
				PostProcess.DepthOfFieldFstop = FStop / FMath::Max(1.0f - Blend, 0.05f);
				PostProcess.DepthOfFieldSensorWidth = 36.0f;  // full frame
			}
			Camera->PostProcessBlendWeight = 1.0f;
		}
	}
}
