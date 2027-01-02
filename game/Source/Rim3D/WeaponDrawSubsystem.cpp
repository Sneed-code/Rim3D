#include "WeaponDrawSubsystem.h"

#include "FrameCost.h"
#include "GameClock.h"

#include "FilmSubsystem.h"
#include "FreeHandSubsystem.h"

#include "BodyCarrySubsystem.h"
#include "WorkToolSubsystem.h"
#include "GunRangeSubsystem.h"
#include "KeyBindings.h"

#include "Animation/AnimSequence.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstance.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

#include "ExecutionSubsystem.h"
#include "FightSubsystem.h"
#include "GunRangeSubsystem.h"
#include "HoldDraw.h"
#include "MakeHumanAnimInstance.h"
#include "ColonyHudSubsystem.h"
#include "CrowdTiming.h"
#include "OrdersSubsystem.h"
#include "PawnActor.h"
#include "PawnAnimInstance.h"
#include "PawnSubsystem.h"
#include "ProtagonistPawn.h"
#include "RaceArt.h"
#include "ProtagonistSubsystem.h"
#include "RideDraw.h"
#include "SimSubsystem.h"
#include "SlowTime.h"
#include "VisualMesh.h"
#include "WeaponHolster.h"

#include "ColonySim/GearShown.h"

#include "ColonySim/BodyMotion.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Health.h"
#include "ColonySim/Hold.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/WeaponSlot.h"

DEFINE_LOG_CATEGORY_STATIC(LogWeaponDraw, Log, All);

namespace
{
	TAutoConsoleVariable<int32> GWeaponDraw(
		TEXT("Weapons.Draw"), 1, TEXT("1 draws the weapons pawns carry and their swings, 0 draws none."), ECVF_Default);

	TAutoConsoleVariable<int32> GWeaponHands(
		TEXT("Weapons.Hands"), 1, TEXT("1 puts held weapons in the hands by their grip points (docs/design/weapon-hold.md), 0 floats them as before."), ECVF_Default);
	TAutoConsoleVariable<int32> GWeaponStances(
		TEXT("Weapons.Stances"), 1, TEXT("1 plays the held weapon's upper-body stance, aim, block and reload clips, 0 none."), ECVF_Default);
	TAutoConsoleVariable<int32> GWeaponHolsterIdle(
		TEXT("Weapons.HolsterIdle"), 1, TEXT("1 holsters the weapon while a pawn is not drafted, fighting or the player's, 0 keeps it in the hands."), ECVF_Default);
	TAutoConsoleVariable<int32> GWeaponPlaces(
		TEXT("Weapons.Places"), 1, TEXT("1 holds weapons at their style's place (a gun's sight before the eye, its stock in the shoulder, a blade's guard) with both hands on the grips (docs/design/weapon-hold.md), 0 lets the weapon follow the clip's hand."), ECVF_Default);
	TAutoConsoleVariable<int32> GWeaponBoneHolsters(
		TEXT("Weapons.BoneHolsters"), 1, TEXT("1 places holstered weapons from the body's bones (long ones slung on the back, one-handers on the hips, off the body's surface), 0 the old fixed places."), ECVF_Default);
	TAutoConsoleVariable<int32> GWeaponBodyClear(TEXT("Weapons.BodyClear"), 1,
		TEXT("1 moves a long gun carried under the arm out of the body (ribcage and breasts measured from the bones), 0 leaves it at its place."));
	// The left elbow's point for a gun under the right arm, from the left shoulder joint (ahead, right, up; cm for 1.80 m).
	constexpr double WeaponTuckElbow[3] = {2.0, 5.0, -26.0};
	TAutoConsoleVariable<float> GWeaponRecoil(TEXT("Weapons.Recoil"), 1.0f,
		TEXT("How hard a gun visibly kicks when it fires (0 off, 1 as its recoilKicks say). Drawn only: aim is the sim's."));
	// The hardest kick (a recoilKicks up of 7, the tech shotgun): 11 cm back into the shoulder and 24 degrees up.
	constexpr double WeaponRecoilBackCm = 11.0;
	constexpr double WeaponRecoilRiseDeg = 24.0;
	constexpr double WeaponRecoilYawDeg = 3.0;
	TAutoConsoleVariable<int32> GWeaponArmClear(
		TEXT("Weapons.ArmClear"), 1, TEXT("1 gives the arm solver each held gun's shape so the elbows swing round it, never through it (docs/design/weapon-hold.md, \"Arms clear of the gun\"), 0 off (to compare)."), ECVF_Default);
	TAutoConsoleVariable<int32> GWeaponGunArt(
		TEXT("Weapons.GunModels"), 1, TEXT("1 draws guns with a real model (assets/guns.json) in third person too, 0 the defs' plain shapes."), ECVF_Default);

	TAutoConsoleVariable<float> GWeaponBladeGlow(
		TEXT("Weapons.BladeGlow"), 1.0f, TEXT("How bright a glowing blade's plasma sheath is (defs visual.glow, the monosword), 0 none."), ECVF_Default);
	TAutoConsoleVariable<float> GWeaponBladeLight(
		TEXT("Weapons.BladeLight"), 1.0f, TEXT("How bright a glowing blade's own light is (defs visual.glow candela times this), 0 none."), ECVF_Default);
	const TCHAR* const WeaponPlasmaSheathPath = TEXT("/Game/Rim3D/Generated/Fights/M_PlasmaSheath3.M_PlasmaSheath3");
	// A glowing blade lights over this long as it is drawn, and goes out as fast as it is put away (seconds).
	constexpr float WeaponGlowIgnite = 0.35f;

	// How fast a weapon comes out of its holster or goes back (per real second: about 0.4 s), and how far a body on the
	// back bends its carrier forward (degrees).
	constexpr float WeaponReadyRate = 2.5f;
	// A two-handed melee weapon at rest (sneed 2026-12-01): the other hand lets go after this many seconds with no attack,
	// block or clip, easing over to the rest place at WeaponRestRate a second; it is back on the grip at WeaponGripRate.
	constexpr float WeaponRestDelay = 0.6f;
	constexpr float WeaponRestRate = 2.0f;
	constexpr float WeaponGripRate = 12.0f;
	/** The hands going back onto a weapon's held place after a blow or the rest (per second; 0.6 s, as the clip settles). */
	constexpr float WeaponHandsBackRate = 1.7f;
	/** A shaft driven down with both hands: the point this far from the upper one (cm, a 1.80 m man), and how fast that slides there. */
	constexpr double WeaponShaftReach = 136.0;
	constexpr float WeaponShaftSlideRate = 110.0f;
	/** A two-handed weapon knocked back in the middle of its swing: how long it stays where the blow left it, then its way back to the guard (seconds). */
	constexpr float WeaponReelStay = 0.12f;
	constexpr float WeaponReelHome = 0.6f;
	// A long gun at the low ready: the grip hand at most this share of the arm's length from the shoulder joint (the
	// elbow a little bent), never at arm's length along the gun, and slid back at most WeaponReadySlideMax cm. (0.72 and
	// 30 cm, PC run 5: every long gun slid back into the chest and the grip hand vanished into the body.)
	constexpr double WeaponReadyReach = 0.9;
	/** A reload with the gun at its own place: how far it is drawn along its barrel for the loading hand at most, how much of
	 *  the reach is left to the chest's turn and the shoulder (cm), and how long the gun takes to get there (s). */
	constexpr double WeaponLoadPullMax = 30.0;
	constexpr double WeaponLoadNudgeMax = 6.0;
	constexpr double WeaponLoadNearCm = 14.0;
	constexpr double WeaponLoadFarCm = 25.0;
	constexpr double WeaponLoadSpanCm = 75.0;
	constexpr double WeaponLoadLetGoCm = 6.0;
	constexpr double WeaponLoadLeanCm = 1.5;
	constexpr float WeaponLoadPullSeconds = 0.35f;

	// How far the left hand still holds on to a place in the world for its wrist (or its grip, Palm cm before the wrist): all of
	// it within the arm's length, none from WeaponLoadLetGoCm past it. Without the bones it holds on.
	float WeaponOffHandShare(const USkeletalMeshComponent* Mesh, const FVector& Place, double Palm = 0.0)
	{
		if (!Mesh || Mesh->GetBoneIndex(TEXT("upperarm_l")) == INDEX_NONE || Mesh->GetBoneIndex(TEXT("lowerarm_l")) == INDEX_NONE || Mesh->GetBoneIndex(TEXT("hand_l")) == INDEX_NONE)
		{
			return 1.0f;
		}
		const FVector Shoulder = Mesh->GetSocketLocation(TEXT("upperarm_l"));
		const FVector Elbow = Mesh->GetSocketLocation(TEXT("lowerarm_l"));
		const double Arm = FVector::Dist(Shoulder, Elbow) + FVector::Dist(Elbow, Mesh->GetSocketLocation(TEXT("hand_l")));
		return 1.0f - static_cast<float>(FMath::SmoothStep(0.0, WeaponLoadLetGoCm, FVector::Dist(Place, Shoulder) - Arm - Palm));
	}
	constexpr double WeaponReadySlideMax = 12.0;
	constexpr double WeaponReadyNear = 0.8;
	constexpr double WeaponReadyFrontCm = 24.0;
	// Aimed anchors follow the joints at this rate (1/s): about a quarter second, slower than the walk cycle bob.
	constexpr float WeaponDrawSteadyRate = 4.0f;
	// ...but never further than this from the joints themselves (cm): the walk's bob is within it, and a body thrown back
	// by a hit takes its gun with it instead of reeling out from behind it (PC runs 2026-12-22: the shoulder 15 cm back,
	// the arm through the stock, the hands 5 to 19 cm off their grips).
	constexpr double WeaponDrawSteadyMost = 5.0;
	// How far an aimed gun leads the body round to the crosshair (degrees), until the body, which turns after the view, has
	// caught up. One hand reaches far round. A two-handed gun turned further to the left than this goes through the left
	// arm (every long gun does, 3 to 8 cm deep at 30 degrees; PC runs 2026-12-22, the view whipping round after someone at
	// arm's length), and further to the right takes the fore grip out of the left hand's reach.
	constexpr double WeaponAimLeadOneHand = 60.0;
	constexpr double WeaponAimLeadLeft = 12.0;
	constexpr double WeaponAimLeadRight = 28.0;
	/** A bow's lean with the aim: how quickly it follows (per second, exponential, so it never jerks) and how far (degrees). */
	constexpr float WeaponBowPitchRate = 9.0f;
	constexpr float WeaponBowPitchUpMost = 60.0f;
	constexpr float WeaponBowPitchDownMost = -50.0f;

	const TCHAR* const WeaponSolidMaterialPath = TEXT("/Engine/EngineDebugMaterials/VertexColorMaterial.VertexColorMaterial");

	// A sidearm is drawn at half the rifle-sized gun the defs share.
	constexpr float WeaponSidearmScale = 0.55f;
	// A gun shot from the hip stays up at the eye this long after the shot (real seconds).
	constexpr float WeaponHipShotSeconds = 1.0f;
	// The gun goes with the view's own aim once it is this near to it (after a reload it comes up to it first).
	constexpr float WeaponAimCaughtUp = 0.35f;
	// A held weapon whose grip is drawn further than this from its hand (cm, for a 1.80 m man) for this long (real
	// seconds) is floating: it goes back on the hand's own grip for WeaponForceHandSeconds.
	constexpr double WeaponFloatCm = 22.0;
	constexpr float WeaponFloatSeconds = 0.1f;
	constexpr float WeaponForceHandSeconds = 0.6f;
	// The colonist's view must be this close to the line to a pawn for a swing to pick it (cosine of 70 degrees).
	constexpr float WeaponSwingCone = 0.34f;
	// Swinging where you click: the crosshair is taken this far past the colonist (cm), a blow's length, so the camera
	// standing off to one side doesn't send the swing past what is under the crosshair.
	constexpr double WeaponClickReachCm = 200.0;
	// Faster than this (metres per step) with sprint on, a souls attack is a running attack.
	constexpr float WeaponSoulsRunSpeed = 2.5f;
	// A souls press kept this long (real seconds) without going (paused, busy) is dropped.
	constexpr double WeaponSoulsPressSeconds = 0.6;
	constexpr double WeaponParryPressSeconds = 0.1;  // a parry can't wait: later it would meet another moment
	// Held this long, the attack button gives a heavy instead of a light (Elden Ring's R1/R2 on one button, sneed 2026-11-27).
	TAutoConsoleVariable<float> GWeaponSoulsHeavyHold(TEXT("Melee.HeavyHoldSeconds"), 0.22f,
		TEXT("Seconds the attack button is held before the swing is a heavy attack (kept held, it charges)."), ECVF_Default);
	// Only the execution holds the picture. Ordinary impacts must not pause either fighter's animation.
	constexpr float WeaponHitStopExecute = 0.12f * 1.6f;
	// How fast the shield comes up and goes down, and goes to the back and to the arm (per real second).
	constexpr float WeaponShieldRaiseRate = 7.0f;
	constexpr float WeaponShieldSlingRate = 4.0f;
	// Room for a sleeve between the forearm's skin and the shield (cm).
	constexpr float WeaponShieldSleeveCm = 0.5f;
	// Someone with wings shows a weapon only once it is this far into the hands (0 to 1).
	constexpr float WeaponWingedShownFrom = 0.5f;
	// The right-mouse shield follows the camera: sent again when the view turns more than 15 degrees, at most 5 times a second.
	constexpr float WeaponShieldResendCosine = 0.966f;
	constexpr double WeaponShieldResendSeconds = 0.2;

	FVector WeaponSimToWorld(const USimSubsystem& Bridge, float X, float Y, float Z)
	{
		return Bridge.GetWorldOrigin() + FVector(X * 100.0, Y * 100.0, Z * 100.0);
	}
}

bool UWeaponDrawSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UWeaponDrawSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWeaponDrawSubsystem, STATGROUP_Tickables);
}

bool UWeaponDrawSubsystem::DrawOn() const
{
	return GWeaponDraw.GetValueOnGameThread() != 0;
}

void UWeaponDrawSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USimSubsystem* Bridge = Collection.InitializeDependency<USimSubsystem>())
	{
		BridgeSource = Bridge;
		EventHandle = Bridge->OnSimEvent.AddUObject(this, &UWeaponDrawSubsystem::OnSimEvent);
		CrossedHandle = Bridge->OnCrossed.AddUObject(this, &UWeaponDrawSubsystem::OnCrossed);
		PassedHandle = Bridge->OnPassed.AddUObject(this, &UWeaponDrawSubsystem::OnPassed);
	}
	Collection.InitializeDependency<USimPawnSubsystem>();
	Collection.InitializeDependency<UFightSubsystem>();
	Collection.InitializeDependency<UProtagonistSubsystem>();
}

void UWeaponDrawSubsystem::Deinitialize()
{
	if (USimSubsystem* Bridge = BridgeSource.Get())
	{
		Bridge->OnSimEvent.Remove(EventHandle);
		Bridge->OnCrossed.Remove(CrossedHandle);
		Bridge->OnPassed.Remove(PassedHandle);
	}
	Super::Deinitialize();
}

// ---------------------------------------------------------------------------
// Sim events.

void UWeaponDrawSubsystem::OnCrossed(const FSimCrossing& Crossing)
{
	// The bodies cross as they are (USimPawnSubsystem), so what hangs on them does too.
	const USimSubsystem* const Bridge = BridgeSource.Get();
	if (!Bridge || LastGeneration != Crossing.FromGeneration)
	{
		return;
	}
	BeyondWeapons.Cross(Weapons, Crossing);
	LastGeneration = Bridge->GetSimGeneration();
	ShieldPawn = Crossing.NowOf(ShieldPawn);
}

void UWeaponDrawSubsystem::OnPassed(const FSimPassing& Passing)
{
	if (const USimSubsystem* const Bridge = BridgeSource.Get(); Bridge && LastGeneration == Bridge->GetSimGeneration())
	{
		BeyondWeapons.Pass(Weapons, Bridge->GetViewedTile(), Passing);
	}
}

void UWeaponDrawSubsystem::OnSimEvent(const colony::Event& Event)
{
	if (const USimSubsystem* const Teller = BridgeSource.Get(); Teller && !Teller->IsEventOfViewedMap())
	{
		return;  // the colony's, while another map is drawn: its numbers are other people here
	}
	switch (Event.type)
	{
		case colony::EventType::MeleeSwing:
			OnMeleeSwing(Event);
			break;
		case colony::EventType::MeleeHit:
			OnMeleeHit(Event);
			break;
		case colony::EventType::MeleeParried:
			OnMeleeParried(Event);
			break;
		case colony::EventType::PawnAction:
			OnPawnAction(Event);
			break;
		case colony::EventType::ShieldBlocked:
			OnShieldBlocked(Event);
			break;
		case colony::EventType::ShotFired:
			if (const UWorld* World = GetWorld())
			{
				LastShotAt.Add(entt::to_integral(Event.thing), World->GetTimeSeconds());
			}
			if (FPawnWeapons* Shooter = Weapons.Find(entt::to_integral(Event.thing)))
			{
				++Shooter->RecoilShots;
				++Shooter->ShotsSeen;
			}
			break;
		case colony::EventType::WeaponSwitched:
			++SwitchesDone;
			if (FPawnWeapons* Found = Weapons.Find(entt::to_integral(Event.thing)))
			{
				Found->SwitchTotal = 0;
			}
			break;
		default:
			break;
	}
}

void UWeaponDrawSubsystem::OnMeleeSwing(const colony::Event& Event)
{
	++SwingsSeen;
	const USimSubsystem* Bridge = BridgeSource.Get();
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	ASimPawnActor* Actor = Pawns ? Pawns->FindPawn(Event.thing) : nullptr;
	if (!Bridge || !Bridge->GetDefs() || !Actor || !DrawOn())
	{
		return;
	}
	// A swing with the weapon in the hands (the event's def is the weapon) or with the body (fists, teeth).
	const colony::ThingView* View = Bridge->GetCurrentSnapshot().find(Event.thing);
	const bool bWeapon = View && View->weapon.valid() && View->weapon == Event.def && !IsGun(Event.def);
	EMeleeStyle Style = EMeleeStyle::Punch;
	if (bWeapon)
	{
		const std::string& Name = Bridge->GetDefs()->get(Event.def).defName();
		Style = (Name == "Melee_Spear" || Name == "Melee_Knife") ? EMeleeStyle::Thrust : EMeleeStyle::Chop;
	}
	Actor->BeginMeleeSwing(Style, Event.amount);
}

namespace
{
	/** Where a two-handed overhead slam meets the ground: the floor under a point WeaponSlamReachCm in front of the body. */
	constexpr float WeaponSlamReachCm = 135.0f;
	bool WeaponSlamGround(const ASimPawnActor& Attacker, FVector& Out)
	{
		const UWorld* World = Attacker.GetWorld();
		const FVector Ahead = Attacker.GetActorLocation() + Attacker.GetActorForwardVector().GetSafeNormal2D() * WeaponSlamReachCm;
		FHitResult Hit;
		FCollisionQueryParams Params(TEXT("WeaponSlam"), false, &Attacker);
		if (World && World->LineTraceSingleByChannel(Hit, Ahead + FVector(0.0, 0.0, 150.0), Ahead - FVector(0.0, 0.0, 250.0), ECC_WorldStatic, Params))
		{
			Out = Hit.ImpactPoint;
			return true;
		}
		Out = FVector(Ahead.X, Ahead.Y, Attacker.GetActorLocation().Z);
		return true;
	}
}

void UWeaponDrawSubsystem::OnMeleeHit(const colony::Event& Event)
{
	USimSubsystem* Bridge = BridgeSource.Get();
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	if (!Bridge)
	{
		return;
	}
	LastHitStep = Bridge->GetGameSeconds();
	const bool bHit = Event.message == "hit";
	const bool bDeflected = Event.message == "deflected";
	const bool bBlocked = Event.message == "blocked";
	MeleeHits += bHit ? 1 : 0;
	MeleeDeflected += bDeflected ? 1 : 0;
	MeleeBlocked += bBlocked ? 1 : 0;
	MeleeDodged += Event.message == "dodged" ? 1 : 0;
	MeleeMissed += Event.message == "missed" ? 1 : 0;
	if (!DrawOn())
	{
		return;
	}

	ASimPawnActor* Attacker = Pawns ? Pawns->FindPawn(Event.thing) : nullptr;
	ASimPawnActor* Victim = Pawns ? Pawns->FindPawn(Event.target) : nullptr;
	if (Attacker)
	{
		// The blow should have landed on screen about now: how far behind (in steps) is the picture?
		if (Attacker->GetSwing().IsWinding())
		{
			const float Behind = Attacker->GetSwing().StepsToHit();
			MaxStepsBehind = FMath::Max(MaxStepsBehind, Behind);
			(Behind <= 2.5f ? HitsOnTime : HitsLate) += 1;
		}
		else if (float ToHit = 0.0f, Rate = 1.0f; Attacker->GetMotionClipToHit(ToHit, Rate))
		{
			// An attack clip (body-motion.md): the sim times it so its blow falls on this step. What is left of the clip
			// before its blow, at the rate it plays, is how far behind the picture is.
			const float Behind = FMath::Max(0.0f, ToHit) / Rate * colony::kStepsPerRealSecondAt1x;
			MaxStepsBehind = FMath::Max(MaxStepsBehind, Behind);
			(Behind <= 2.5f ? HitsOnTime : HitsLate) += 1;
			if (Behind > 2.0f)
			{
				UE_LOG(LogWeaponDraw, Display, TEXT("Blow drawn %.2f steps behind: pawn %u, %.3f s before its blow at rate %.2f; %s; this frame %.0f ms"), Behind,
					static_cast<uint32>(Event.thing), ToHit, Rate, *Attacker->DescribeMotionClipTiming(), GetWorld()->GetDeltaSeconds() * 1000.0f);
			}
		}
		else
		{
			HitsUntimed += 1;  // the body shows no swing to time (pushed into a stagger mid-swing, say)
		}
		Attacker->MeleeHitMoment();
	}

	FVector At = WeaponSimToWorld(*Bridge, Event.x, Event.y, Event.z);
	// A body lying limp (the downed, a corpse): the blow lands on its drawn chest or head, wherever the ragdoll lies, not
	// at the sim's spot by its feet (sneed 2026-11-28: "the hit point seems to be where their feet were").
	if (FVector Strike; Victim && Victim->GetRagdollStrikePoint(Victim->IsHeadPart(*Bridge, Event.part), Strike))
	{
		At = Strike;
		++RagdollStrikes;
	}
	FVector Direction = Attacker ? At - Attacker->GetActorLocation() : FVector::ForwardVector;
	Direction.Z = 0.0;
	Direction = Direction.GetSafeNormal();
	if (Direction.IsNearlyZero())
	{
		Direction = Attacker ? Attacker->GetActorForwardVector() : FVector::ForwardVector;
	}

	UFightSubsystem* Fight = GetWorld()->GetSubsystem<UFightSubsystem>();
	float Stop = 0.0f;
	if (bHit)
	{
		if (Fight)
		{
			Fight->SpawnMeleeImpact(Event.hit == colony::ProjectileHitKind::None ? colony::ProjectileHitKind::Pawn : Event.hit, Event.thing, Event.target, At,
				Direction, Event.part, Event.amount);
		}
		if (Event.count == 3)
		{
			// An execution's blow (sneed 2026-12-01): the body and head fly along the swing, a bigger burst, a longer stop.
			if (Fight)
			{
				Fight->NoteExecution(Event.thing, Event.target, At, Direction);
			}
			Stop = WeaponHitStopExecute * FMath::Min(1.0f, Bridge->GetSim() ? Bridge->GetSim()->combat().hitStop() : 1.0f);  // (switched off with the hitstop)
		}
	}
	else if (bDeflected)
	{
		if (Fight)
		{
			Fight->SpawnMeleeImpact(colony::ProjectileHitKind::Armor, Event.thing, Event.target, At, Direction, Event.part, Event.amount, Event.stopped);
		}
	}
	else if (bBlocked)
	{
		// The blow rings off the blocker's weapon: sparks where it met, and the blocker staggers.
		if (Fight)
		{
			Fight->SpawnMeleeImpact(colony::ProjectileHitKind::Armor, Event.thing, Event.target, At, Direction, -1, Event.amount, Event.stopped);
		}
	}
	else if ((Event.hit == colony::ProjectileHitKind::Building || Event.hit == colony::ProjectileHitKind::Plant) && Fight)
	{
		Fight->SpawnMeleeImpact(Event.hit, Event.thing, Event.target, At, Direction, -1, Event.amount);
	}

	if (Stop > 0.0f && Bridge->GetSpeed() > 0)
	{
		if (Attacker)
		{
			Attacker->HitStop(Stop);
		}
		if (Victim && Victim != Attacker)
		{
			Victim->HitStop(Stop, true);
		}
		++HitStopsPlayed;
	}
}

void UWeaponDrawSubsystem::OnPawnAction(const colony::Event& Event)
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	switch (Event.action)
	{
		case colony::PawnAction::Dodge:
		{
			++DodgeActions;
			if (ASimPawnActor* Actor = Pawns && Bridge && DrawOn() ? Pawns->FindPawn(Event.thing) : nullptr)
			{
				Actor->PlayDodge(Bridge->SimToWorld(static_cast<float>(Event.cell.x) + 0.5f, static_cast<float>(Event.cell.y) + 0.5f, Event.cell.level));
			}
			break;
		}
		case colony::PawnAction::Block:
			++BlockActions;
			break;
		case colony::PawnAction::Switch:
		{
			++SwitchesStarted;
			Weapons.FindOrAdd(entt::to_integral(Event.thing)).SwitchTotal = FMath::Max(1, FMath::RoundToInt(Event.amount));
			break;
		}
		default:
			break;
	}
}

void UWeaponDrawSubsystem::OnShieldBlocked(const colony::Event& Event)
{
	++ShieldBlocksSeen;
	USimSubsystem* Bridge = BridgeSource.Get();
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	UFightSubsystem* Fight = GetWorld()->GetSubsystem<UFightSubsystem>();
	ASimPawnActor* Actor = Pawns ? Pawns->FindPawn(Event.thing) : nullptr;
	if (!Bridge || !Fight || !Actor || !DrawOn())
	{
		return;
	}
	// Sparks off the face of the shield, thrown back toward whoever hit it.
	const UStaticMeshComponent* Shield = GetShieldComponent(Event.thing);
	const FVector Forward = Actor->GetActorForwardVector();
	const FVector At = Shield && Shield->IsVisible() ? Shield->GetComponentLocation() + Forward * 4.0 : Actor->GetActorLocation() + Forward * 40.0 + FVector(0.0, 0.0, 110.0);
	Fight->SpawnMeleeImpact(colony::ProjectileHitKind::Armor, colony::kNoEntity, Event.thing, At, -Forward, -1, FMath::Max(2.0f, Event.amount));
}

// ---------------------------------------------------------------------------
// Meshes and poses.

bool UWeaponDrawSubsystem::LoadSolidMaterial()
{
	if (!SolidMaterial)
	{
		SolidMaterial = LoadObject<UMaterialInterface>(nullptr, WeaponSolidMaterialPath);
		if (!SolidMaterial)
		{
			UE_LOG(LogWeaponDraw, Error, TEXT("Could not load %s; weapons cannot be drawn"), WeaponSolidMaterialPath);
		}
	}
	return SolidMaterial != nullptr;
}

FString UWeaponDrawSubsystem::DescribeMaterials(const UStaticMesh* Mesh)
{
	if (!Mesh)
	{
		return TEXT("no mesh");
	}
	TArray<FString> Slots;
	const TArray<FStaticMaterial>& Materials = Mesh->GetStaticMaterials();
	for (int32 Index = 0; Index < Materials.Num(); ++Index)
	{
		const UMaterialInterface* Material = Materials[Index].MaterialInterface;
		if (!Material)
		{
			Slots.Add(FString::Printf(TEXT("[%d] none"), Index));
			continue;
		}
		const UMaterialInstance* Instance = Cast<UMaterialInstance>(Material);
		UTexture* Colour = nullptr;
		FLinearColor Factor = FLinearColor(-1.0f, -1.0f, -1.0f, -1.0f);
		float Metallic = -1.0f;
		float Roughness = -1.0f;
		Material->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("BaseColorTexture")), Colour);
		Material->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("BaseColorFactor")), Factor);
		Material->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("MetallicFactor")), Metallic);
		Material->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("RoughnessFactor")), Roughness);
		const UMaterial* Base = Material->GetMaterial();
		Slots.Add(FString::Printf(TEXT("[%d] %s (parent %s, base %s%s) colour map %s, colour %s, metallic %.2f, roughness %.2f"), Index, *Material->GetName(),
			Instance && Instance->Parent ? *Instance->Parent->GetName() : TEXT("none"), Base ? *Base->GetName() : TEXT("none"),
			Base && Base->IsTwoSided() ? TEXT(", two-sided") : TEXT(""), Colour ? *Colour->GetName() : TEXT("none"), *Factor.ToString(), Metallic, Roughness));
	}
	return FString::Join(Slots, TEXT("; "));
}

UStaticMesh* UWeaponDrawSubsystem::ShieldMesh(colony::DefId Shield, colony::DefId Stuff)
{
	const uint64 Key = (static_cast<uint64>(Shield.value) << 32) | static_cast<uint64>(Stuff.value);
	if (const TObjectPtr<UStaticMesh>* Found = ShieldMeshes.Find(Key))
	{
		return *Found;
	}
	const USimSubsystem* Bridge = BridgeSource.Get();
	if (!Bridge || !Bridge->GetDefs() || !LoadSolidMaterial())
	{
		return nullptr;
	}
	const colony::DefDatabase& Defs = *Bridge->GetDefs();
	// The real model for this material (visual.models, made by the ShieldArt commandlet), when it has been made.
	if (Stuff.valid() && Stuff.value < Defs.size())
	{
		const std::string ModelPath = Defs.get(Shield).text(("visual.models." + Defs.get(Stuff).defName()).c_str());
		if (!ModelPath.empty())
		{
			if (UStaticMesh* Model = LoadObject<UStaticMesh>(nullptr, UTF8_TO_TCHAR(ModelPath.c_str()), nullptr, LOAD_NoWarn | LOAD_Quiet))
			{
				ShieldMeshes.Add(Key, Model);
				UE_LOG(LogWeaponDraw, Display, TEXT("Shield model %s: %s"), *Model->GetName(), *DescribeMaterials(Model));
				return Model;
			}
			UE_LOG(LogWeaponDraw, Warning, TEXT("Shield model %s is not made (run the ShieldArt commandlet); drawing plain shapes"), UTF8_TO_TCHAR(ModelPath.c_str()));
		}
	}
	TArray<VisualMesh::FPart> Parts;
	VisualMesh::ReadParts(Defs.get(Shield), "visual", FVector2f(100.0f, 100.0f), Parts);
	if (Parts.IsEmpty())
	{
		VisualMesh::FPart Fallback;
		Fallback.Size = FVector3f(3.0f, 55.0f, 70.0f);
		Fallback.At = FVector3f(0.0f, 0.0f, -35.0f);
		Fallback.bStuff = true;
		Parts.Add(Fallback);
	}
	// The material's colour; plasteel has none in its def.
	FLinearColor Color(0.42f, 0.46f, 0.53f);
	if (Stuff.valid() && Stuff.value < Defs.size())
	{
		const colony::Def& Material = Defs.get(Stuff);
		const std::string& Name = Material.defName();
		const FLinearColor Fallback = Name == "Plasteel" ? FLinearColor(0.62f, 0.68f, 0.72f)
			: Name == "Uranium"                         ? FLinearColor(0.30f, 0.36f, 0.30f)
														: Color;
		Color = VisualMesh::ReadColor(Material, "visual.color", Fallback);
	}
	UStaticMesh* Mesh = VisualMesh::MakeMesh(this, SolidMaterial, Parts, VisualMesh::EPartSet::All, &Color, false);
	ShieldMeshes.Add(Key, Mesh);
	return Mesh;
}

float UWeaponDrawSubsystem::GetReady(colony::Entity Pawn) const
{
	const FPawnWeapons* Found = Weapons.Find(entt::to_integral(Pawn));
	return Found ? Found->Ready : 0.0f;
}

float UWeaponDrawSubsystem::GetWeaponAim(colony::Entity Pawn) const
{
	const FPawnWeapons* Found = Weapons.Find(entt::to_integral(Pawn));
	return Found ? Found->AimBlend : 0.0f;
}

UStaticMesh* UWeaponDrawSubsystem::GetWeaponMesh(colony::DefId Weapon)
{
	return Weapon.valid() ? WeaponMesh(Weapon) : nullptr;
}

UStaticMesh* UWeaponDrawSubsystem::GetShieldMesh(colony::DefId Shield, colony::DefId Stuff)
{
	return Shield.valid() ? ShieldMesh(Shield, Stuff) : nullptr;
}

bool UWeaponDrawSubsystem::IsGun(colony::DefId Weapon) const
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	return Weapon.valid() && Bridge && Bridge->GetDefs() && Bridge->GetDefs()->get(Weapon).has("verbs");
}

UStaticMesh* UWeaponDrawSubsystem::WeaponMesh(colony::DefId Weapon)
{
	if (const TObjectPtr<UStaticMesh>* Found = Meshes.Find(Weapon.value))
	{
		return *Found;
	}
	const USimSubsystem* Bridge = BridgeSource.Get();
	if (!Bridge || !Bridge->GetDefs())
	{
		return nullptr;
	}
	// A melee weapon with a real model (assets/guns.json "melee" art, GunArt commandlet): that, in the def's frame.
	if (!IsGun(Weapon) && GWeaponGunArt.GetValueOnGameThread() != 0)
	{
		if (UGunRangeSubsystem* Range = GetWorld()->GetSubsystem<UGunRangeSubsystem>())
		{
			if (UStaticMesh* Real = Range->FindMeleeMesh(UTF8_TO_TCHAR(Bridge->GetDefs()->get(Weapon).defName().c_str())))
			{
				Meshes.Add(Weapon.value, Real);
				return Real;
			}
		}
	}
	if (!LoadSolidMaterial())
	{
		return nullptr;
	}
	TArray<VisualMesh::FPart> Parts;
	VisualMesh::ReadParts(Bridge->GetDefs()->get(Weapon), "visual", FVector2f(100.0f, 100.0f), Parts);
	if (Parts.IsEmpty())
	{
		VisualMesh::FPart Fallback;
		Fallback.Size = FVector3f(60.0f, 6.0f, 10.0f);
		Fallback.Color = FLinearColor(0.12f, 0.12f, 0.14f);
		Parts.Add(Fallback);
	}
	UStaticMesh* Mesh = VisualMesh::MakeMesh(this, SolidMaterial, Parts, VisualMesh::EPartSet::All, nullptr, false);
	Meshes.Add(Weapon.value, Mesh);
	return Mesh;
}

float UWeaponDrawSubsystem::GetRecoilShare()
{
	return FMath::Clamp(GWeaponRecoil.GetValueOnGameThread(), 0.0f, 2.0f);
}

UStaticMeshComponent* UWeaponDrawSubsystem::MakeComponent(ASimPawnActor& Actor, UStaticMesh* Mesh)
{
	UStaticMeshComponent* Weapon = NewObject<UStaticMeshComponent>(&Actor);
	Weapon->SetStaticMesh(Mesh);
	Weapon->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Weapon->SetGenerateOverlapEvents(false);
	Weapon->SetCanEverAffectNavigation(false);
	Weapon->SetCastShadow(false);
	Weapon->bReceivesDecals = false;
	// A thin held plate or blade in the distance-field scene shades itself black under Lumen; it moves too fast to occlude anything anyway.
	Weapon->bAffectDistanceFieldLighting = false;
	Weapon->SetupAttachment(Actor.GetRootComponent());
	Weapon->RegisterComponent();
	return Weapon;
}

void UWeaponDrawSubsystem::DestroyDisplayed(FDisplayed& Shown)
{
	// A bow put away mid-draw lets go of the string hand's reach.
	if (Shown.bBowReachSet && Shown.Component.IsValid())
	{
		if (const ASimPawnActor* BowOwner = Cast<ASimPawnActor>(Shown.Component->GetOwner()))
		{
			if (UMakeHumanAnimInstance* BowAnim = Cast<UMakeHumanAnimInstance>(HoldDraw::VisibleMesh(*BowOwner) ? HoldDraw::VisibleMesh(*BowOwner)->GetAnimInstance() : nullptr))
			{
				BowAnim->SetRightHandReach(0.0f, FVector::ZeroVector, FVector::ZeroVector);
			}
		}
		Shown.bBowReachSet = false;
	}
	if (Shown.GlowLight.IsValid())
	{
		Shown.GlowLight->DestroyComponent();
	}
	if (Shown.GlowShell.IsValid())
	{
		Shown.GlowShell->DestroyComponent();
	}
	for (const TWeakObjectPtr<UStaticMeshComponent>& Part : Shown.Parts)
	{
		if (Part.IsValid())
		{
			Part->DestroyComponent();
		}
	}
	for (const TWeakObjectPtr<UStaticMeshComponent>& Spare : Shown.PilaBack)
	{
		if (Spare.IsValid())
		{
			Spare->DestroyComponent();
		}
	}
	if (Shown.Component.IsValid())
	{
		Shown.Component->DestroyComponent();
	}
	Shown = FDisplayed();
}

// The weapon's meshes: a real gun model's parts (assets/guns.json: the body, then its moving parts on it), else the
// def's own shapes.
bool UWeaponDrawSubsystem::MakeDisplayed(ASimPawnActor& Actor, FDisplayed& Shown, colony::DefId Def, const FGunRangeGun* Art)
{
	UGunRangeSubsystem* Range = GetWorld()->GetSubsystem<UGunRangeSubsystem>();
	UStaticMesh* Body = nullptr;
	if (Art && Range && !Art->Parts.IsEmpty())
	{
		Body = Range->FindMesh(Art->ArtName, Art->Parts[0].Match);
	}
	UStaticMesh* Mesh = Body ? Body : WeaponMesh(Def);
	if (!Mesh)
	{
		return false;
	}
	Shown.Component = MakeComponent(Actor, Mesh);
	Shown.Def = Def;
	Shown.bArt = Body != nullptr;
	if (Body)
	{
		const FTransform MeshFix(Art->MeshRotation, Art->MeshOffset);
		Shown.Component->SetCastShadow(true);
		for (int32 i = 1; i < Art->Parts.Num(); ++i)
		{
			if (UStaticMesh* PartMesh = Range->FindMesh(Art->ArtName, Art->Parts[i].Match))
			{
				UStaticMeshComponent* Part = MakeComponent(Actor, PartMesh);
				Part->SetCastShadow(true);
				Part->AttachToComponent(Shown.Component.Get(), FAttachmentTransformRules::KeepRelativeTransform);
				Part->SetRelativeTransform(FTransform::Identity);
				Shown.Parts.Add(Part);
				Shown.PartDefs.Add(i);
			}
		}
		// The model's own fix-up (zero for the guns so far): the body carries it, the parts ride on the body.
		(void)MeshFix;
		SetUpBow(Actor, Shown, *Art);
	}
	SetUpPila(Actor, Shown);
	return true;
}

// What worn clothes add over the skin where holstered weapons lie (cm): coats and vests on the torso, armour more; leg
// armour and long coats on the hips (WeaponHolster).
UWeaponDrawSubsystem::FWornBulk UWeaponDrawSubsystem::BulkOf(const colony::DefDatabase& Defs, colony::DefId Worn)
{
	const bool bKeep = CrowdTiming::SavingsOn();
	if (const FWornBulk* Known = bKeep ? WornBulks.Find(Worn.value) : nullptr)
	{
		return *Known;
	}
	const colony::Def& Def = Defs.get(Worn);
	FWornBulk Bulk;
	for (size_t G = 0; G < Def.count("apparel.bodyPartGroups"); ++G)
	{
		const std::string Group = Def.textAt("apparel.bodyPartGroups", G);
		Bulk.bTorso = Bulk.bTorso || Group == "Torso";
		Bulk.bLegs = Bulk.bLegs || Group == "Legs";
	}
	for (size_t L = 0; L < Def.count("apparel.layers"); ++L)
	{
		const std::string Layer = Def.textAt("apparel.layers", L);
		Bulk.bMiddle = Bulk.bMiddle || Layer == "Middle";
		Bulk.bShell = Bulk.bShell || Layer == "Shell";
	}
	// Plate, marine, recon and cataphract armour: thick plates all round.
	Bulk.bArmour = Bulk.bMiddle && Bulk.bShell && Def.defName().find("Armor") != std::string::npos;
	if (bKeep)
	{
		WornBulks.Add(Worn.value, Bulk);
	}
	return Bulk;
}

void UWeaponDrawSubsystem::HolsterBulk(const colony::DefDatabase& Defs, const colony::Snapshot& Snapshot, const colony::ThingView& View, float& OutTorso, float& OutHip)
{
	// Bare skin to start (sneed 2026-12-08: with no clothes it lies close); a shirt or trousers add half a centimetre.
	bool bTorsoCovered = false;
	bool bLegsCovered = false;
	float Middle = 0.0f;
	float Shell = 0.0f;
	float Legs = 0.0f;
	for (uint32 Index = 0; Index < View.apparelCount && View.firstApparel + Index < Snapshot.apparel.size(); ++Index)
	{
		const colony::DefId Def = Snapshot.apparel[View.firstApparel + Index].def;
		if (!Def.valid())
		{
			continue;
		}
		const FWornBulk Bulk = BulkOf(Defs, Def);
		bTorsoCovered = bTorsoCovered || Bulk.bTorso;
		bLegsCovered = bLegsCovered || Bulk.bLegs;
		if (Bulk.bTorso)
		{
			Middle = FMath::Max(Middle, Bulk.bMiddle ? (Bulk.bArmour ? 4.0f : 2.5f) : 0.0f);
			Shell = FMath::Max(Shell, Bulk.bShell ? (Bulk.bArmour ? 3.0f : 2.0f) : 0.0f);
		}
		if (Bulk.bLegs && (Bulk.bMiddle || Bulk.bShell))
		{
			Legs = FMath::Max(Legs, Bulk.bArmour ? 4.0f : 1.5f);
		}
	}
	OutTorso = (bTorsoCovered ? 0.5f : 0.0f) + Middle + Shell;
	OutHip = (bLegsCovered ? 0.5f : 0.0f) + Legs;
}

bool UWeaponDrawSubsystem::HoldOf(const colony::DefDatabase& Defs, colony::DefId Weapon, colony::WeaponHold& Out)
{
	if (!CrowdTiming::SavingsOn())
	{
		return colony::holdFor(Defs, Weapon, Out);
	}
	TUniquePtr<FHeldAs>& Kept = Holds.FindOrAdd(Weapon.value);
	if (!Kept.IsValid())
	{
		Kept = MakeUnique<FHeldAs>();
		Kept->bFound = colony::holdFor(Defs, Weapon, Kept->Hold);
	}
	Out = Kept->Hold;
	return Kept->bFound;
}

// Where a carried weapon rides on the body (actor space, cm). `Height` is 1 standing, less crouching and prone.
// The old fixed places, used only without the body's bones (Weapons.BoneHolsters 0, or a body without a spine).
void UWeaponDrawSubsystem::HolsterPose(int32 Slot, float Height, FVector& OutLocation, FRotator& OutRotation) const
{
	switch (Slot)
	{
		case static_cast<int32>(colony::WeaponSlot::Sidearm):
			OutLocation = FVector(4.0, 23.0, 80.0 * Height);
			OutRotation = FRotator(-82.0, 0.0, 0.0);
			break;
		case static_cast<int32>(colony::WeaponSlot::Melee):
			OutLocation = FVector(-2.0, -23.0, 86.0 * Height);
			OutRotation = FRotator(-62.0, 180.0, 0.0);
			break;
		default:
			// Slung across the back, muzzle up over the shoulder.
			OutLocation = FVector(-14.0, 6.0, 104.0 * Height);
			OutRotation = FRotator(62.0, 0.0, 0.0);
			break;
	}
}

// Where it is when it is in the hands. A gun floats at the chest pointing where the pawn faces, as U11 had it;
// a melee weapon follows the pawn's swing and block.
void UWeaponDrawSubsystem::HoldPose(int32 Slot, float Height, FVector& OutLocation, FRotator& OutRotation) const
{
	OutLocation = FVector(26.0, 14.0, 118.0 * Height);
	OutRotation = FRotator::ZeroRotator;
	(void)Slot;
}

// ---------------------------------------------------------------------------
// Per frame.

void UWeaponDrawSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("weapon draw");
	RIM_CROWD_SCOPE(Weapons);
	Super::Tick(DeltaTime);
	FrameDelta = DeltaTime;
	GlowingBladesShown = GlowingBlades;
	GlowingBlades = 0;
	PilaBackShownLast = PilaBackShownNow;
	PilaBackShownNow = 0;
	USimSubsystem* Bridge = BridgeSource.Get();
	if (!Bridge || !Bridge->GetSim())
	{
		return;
	}
	if (Bridge->GetSimGeneration() != LastGeneration)
	{
		LastGeneration = Bridge->GetSimGeneration();
		Weapons.Reset();
		BeyondWeapons.Maps.Reset();
		Holds.Reset();
		WornBulks.Reset();
		WingedLineages.Reset();
		for (auto It = FinalMeshes.CreateIterator(); It; ++It)
		{
			if (!It.Key().IsValid())
			{
				It.RemoveCurrent();
			}
		}
		LastOrderStep = -1;
		bShieldWanted = false;
		ShieldPawn = colony::kNoEntity;
	}
	UpdatePlayerInput();
	UpdateDroppedMagazines();

	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	if (!Pawns)
	{
		return;
	}
	DrawShown(*Bridge, *Pawns);
	FrameDelta = Rim3DSlowTime::PlayerSeconds(GetWorld(), DeltaTime);
	UpdateViewBody();
	FrameDelta = DeltaTime;
	// The people over the line (docs/design/joined-world.md "Who is over the line").
	BeyondWeapons.Trim(*Bridge, [](FPawnWeapons&) {});
	for (const int32 Tile : Bridge->GetBeyondTiles())
	{
		const FSimBeyondLook Look(*Bridge, Tile);
		if (Look.IsOpen())
		{
			Swap(Weapons, BeyondWeapons.Maps.FindOrAdd(Tile));
			DrawShown(*Bridge, *Pawns);
			Swap(Weapons, BeyondWeapons.Maps.FindOrAdd(Tile));
		}
	}
}

void UWeaponDrawSubsystem::DrawShown(USimSubsystem& Source, const USimPawnSubsystem& Pawns)
{
	TSet<uint32> Seen;
	const bool bDraw = DrawOn();
	const float WorldDelta = FrameDelta;
	for (const colony::ThingView& View : Source.GetCurrentSnapshot().things)
	{
		if (View.category != colony::ThingCategory::Pawn)
		{
			continue;
		}
		// What they hold keeps their time (in stopped time the free one's goes on).
		FrameDelta = Rim3DSlowTime::BodySeconds(GetWorld(), View.id, WorldDelta);
		ASimPawnActor* Actor = Pawns.FindPawn(View.id);
		if (!Actor)
		{
			continue;
		}
		Seen.Add(entt::to_integral(View.id));
		if (bDraw)
		{
			UpdatePawn(*Actor, View);
		}
		else if (FPawnWeapons* Found = Weapons.Find(entt::to_integral(View.id)))
		{
			for (FDisplayed& Slot : Found->Slots)
			{
				if (Slot.Component.IsValid())
				{
					Slot.Component->SetVisibility(false);
				}
				if (Slot.GlowLight.IsValid())
				{
					Slot.GlowLight->SetVisibility(false);
				}
				if (Slot.GlowShell.IsValid())
				{
					Slot.GlowShell->SetVisibility(false);
				}
			}
			if (Found->Shield.IsValid())
			{
				Found->Shield->SetVisibility(false);
			}
			DestroyDisplayed(Found->OffShown);
			Found->OffReady = 0.0f;
		}
	}
	FrameDelta = WorldDelta;
	for (auto It = Weapons.CreateIterator(); It; ++It)
	{
		if (!Seen.Contains(It.Key()))
		{
			It.RemoveCurrent();
		}
	}
}

void UWeaponDrawSubsystem::UpdatePawn(ASimPawnActor& Actor, const colony::ThingView& View)
{
	FPawnWeapons& Pawn = Weapons.FindOrAdd(entt::to_integral(View.id));
	Pawn.Notes = FPawnWeapons::FNotes();
	const bool bShow = !View.downed && !View.dead && !Actor.IsRagdoll() && !View.swimwear;  // left with the clothes at the pool
	const float Height = Actor.GetStanceHeight();
	// The body's own height (docs/design/gear-size.md): every place below was measured on the 1.80 m man, so it is
	// scaled to this body, and the gear itself grows or shrinks part of the way (LooksRules gearSizeFollow).
	const USimSubsystem* Bridge = BridgeSource.Get();
	const colony::DefDatabase* Defs = Bridge ? Bridge->GetDefs().get() : nullptr;
	if (const float BodyScale = Actor.GetBodyScale(); !CrowdTiming::SavingsOn() || Pawn.GearFor != BodyScale)
	{
		const bool bSim = Bridge && Bridge->GetSim();
		Pawn.Gear = bSim ? colony::gearSizeFor(Bridge->GetSim()->defs(), BodyScale) : colony::GearSize{};
		Pawn.GearFor = bSim ? BodyScale : 0.0f;
	}
	const colony::GearSize Gear = Pawn.Gear;
	const double Place = Gear.place;
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const bool bControlled = Protagonist && Protagonist->IsDirectMode() && Protagonist->GetControlled() == View.id;
	// You: the person you play (controlled now, walking or from the overseer view).
	const bool bYou = Protagonist && Protagonist->GetControlled() == View.id;
	const UColonyHudSubsystem* PregameHud = GetWorld()->GetSubsystem<UColonyHudSubsystem>();
	const bool bPregame = PregameHud && PregameHud->IsPregameColony();
	USkeletalMeshComponent* Mesh = HoldDraw::VisibleMesh(Actor);
	UGunRangeSubsystem* Range = GetWorld()->GetSubsystem<UGunRangeSubsystem>();

	// What sits in each display slot, and which one is in the hands.
	colony::DefId Wanted[GWeaponDisplaySlots];
	for (int32 Slot = 0; Slot < colony::kWeaponSlotCount; ++Slot)
	{
		Wanted[Slot] = View.carried[Slot];
	}
	int32 InHands = -1;
	if (View.weapon.valid())
	{
		for (int32 Slot = 0; Slot < colony::kWeaponSlotCount; ++Slot)
		{
			if (Wanted[Slot].valid() && Wanted[Slot] == View.weapon)
			{
				InHands = Slot;
			}
		}
		if (InHands < 0)
		{
			InHands = colony::kWeaponSlotCount;
			Wanted[InHands] = View.weapon;
		}
	}

	// A switch in progress: the weapon in the hands goes to its holster in the first half, the new one comes up in the second.
	int32 Incoming = -1;
	float Progress = 0.0f;
	if (View.switchSlot < colony::kWeaponSlotCount)
	{
		Incoming = View.switchSlot;
		const int32 Total = FMath::Max(Pawn.SwitchTotal, View.switchStepsLeft);
		Progress = Total > 0 ? 1.0f - static_cast<float>(View.switchStepsLeft) / static_cast<float>(Total) : 1.0f;
		Progress = FMath::Clamp(Progress, 0.0f, 1.0f);
	}

	// Ready (docs/design/weapon-hold.md): the weapon is in the hands while the pawn is drafted, fighting, blocking,
	// swinging, reloading or switching, or is the player's own; otherwise it rides in its holster, so a colonist
	// at work has free hands. Carrying a body on the back always holsters it.
	// Riding a drone, too: the hands are on its grips and its own gun fires (sneed 2026-12-03).
	// On a horse, or a seat it may shoot from, the gun comes out to fight (riding.md).
	// The free hand (J) holsters it too (sneed 2026-12-07: "when i use j i holster weapon so its not messing up the movement").
	const UFreeHandSubsystem* FreeHand = GetWorld()->GetSubsystem<UFreeHandSubsystem>();
	// Climbing (a wall's face, a ladder, a parkour climb or hang) puts it away too (sneed 2026-12-09: "when you climb you
	// holster whatever you're holding").
	// So does a scene in which something else is in the hand.
	const bool bClimbing = UFilmSubsystem::HandsFull(GetWorld(), View.id) || View.wallClimb || (View.climb > 0.0f && View.ladder) || View.onPole || View.hang.on || View.gliding.open > 0.0f ||
		View.traverse.kind == colony::TraverseKind::Climb || View.traverse.kind == colony::TraverseKind::Mantle ||
		View.traverse.kind == colony::TraverseKind::HangUp || View.traverse.kind == colony::TraverseKind::HangDown ||
		View.traverse.kind == colony::TraverseKind::DownFace;
	// Casting takes free hands (docs/design/abilities.md "Free hands"): put away as it begins, drawn again after by a switch.
	const bool bCarrying = View.hands != 0 || View.carryingPawn != colony::kNoEntity || (View.flying.arms && View.flying.prey != colony::kNoEntity) || View.climbing != 0 || (RideDraw::Rides(View) && !(Bridge && RideDraw::HasGunUp(*GetWorld(), *Bridge, View))) || (FreeHand && FreeHand->IsOnFor(&Actor)) || bClimbing;
	const bool bReady = !bCarrying && (GWeaponHolsterIdle.GetValueOnGameThread() == 0 || View.drafted || View.fighting || View.blocking ||
		View.shieldUp || bControlled || View.executing != colony::kNoEntity || View.reloading || Incoming >= 0 || Actor.IsInMotionClip() || Actor.GetSwing().IsActive());
	// At rest a two-handed melee weapon is held in the main hand only (sneed 2026-12-01: "2 hand weapons at idle are held
	// in the dominant hand, not both hands, until they are used in an attack the hand moves to hold and swing it"): its
	// style's `places.rest` and `restStance`, the other hand off the grip; any attack, block, finisher, clip or switch
	// brings the hand straight back. Guns keep both hands (their low ready).
	{
		colony::WeaponHold RestHold;
		const colony::DefId InHandsDef = InHands >= 0 ? Wanted[InHands] : colony::DefId{};
		const bool bRestStyle = Defs && InHandsDef.valid() && !IsGun(InHandsDef) && HoldOf(*Defs, InHandsDef, RestHold) &&
								RestHold.hands == 2 && RestHold.rest.set;
		const bool bActive = View.blocking || View.shieldUp || View.meleePhase != colony::MeleePhase::Ready || View.meleeFinisher != 0 || View.executing != colony::kNoEntity ||
							 Actor.IsInMotionClip() || Actor.GetSwing().IsActive() || Incoming >= 0;
		Pawn.RestSeconds = bRestStyle && !bActive ? Pawn.RestSeconds + FrameDelta : 0.0f;
		const bool bRest = Pawn.RestSeconds >= WeaponRestDelay;
		Pawn.RestBlend = FMath::FInterpConstantTo(Pawn.RestBlend, bRest ? 1.0f : 0.0f, FrameDelta, bRest ? WeaponRestRate : WeaponGripRate);
	}
	// Crouched or prone (C, Z) the weapon stays in the hand as the body's clip has it: it is only held at a place with
	// the hands pinned to it standing up. (It used to go to an old lowered spot in the air, sneed 2026-11-20: "I press Z
	// and the weapons float".)
	const bool bStanding = Height > 0.9f;
	// Felling, mining, building: the work clip has the hands. Any work at all (a tree punched with bare fists, a plant pulled,
	// a crop sown) keeps a slung or holstered weapon where it is, even on the body you play or one that was fighting a moment
	// ago (sneed 2026-12-05: a rifle came off the back into the fist while punching a tree). Only a real fight takes it out.
	const bool bWorkTask = !View.drafted && !View.fighting && !View.blocking && !View.shieldUp && !View.reloading && Incoming < 0 &&
		(View.atWork || View.felling || Actor.HasWorkLoop());
	const bool bWorkLoop = UWorkToolSubsystem::UsesWorkLoop(View) || bWorkTask;
	Pawn.Ready = FMath::FInterpConstantTo(Pawn.Ready, bReady && !bWorkLoop ? 1.0f : 0.0f, FrameDelta, WeaponReadyRate);
	const float ReadyEase = MeleePose::EaseInOut(Pawn.Ready);
	const bool bHands = GWeaponHands.GetValueOnGameThread() != 0 && Mesh && !View.swimming && !bWorkLoop;
	Pawn.ForceHandSeconds = FMath::Max(0.0f, Pawn.ForceHandSeconds - FrameDelta);

	// The frame the holsters ride in: the actor's, carried along with the hips (a lunge), and through a roll, stagger or
	// knockdown clip turned and moved with the pelvis as well (so holsters and a slung shield stay on the body), eased in
	// and out with the clip.
	FTransform BodyFrame = Actor.GetActorTransform();
	BodyFrame.SetScale3D(FVector::OneVector);
	if (Mesh && Mesh->GetBoneIndex(TEXT("pelvis")) != INDEX_NONE)
	{
		FTransform PelvisWorld = Mesh->GetSocketTransform(TEXT("pelvis"));
		PelvisWorld.SetScale3D(FVector::OneVector);
		const bool bClip = Actor.IsInMotionClip();
		if (!bClip)
		{
			Pawn.PelvisRest = PelvisWorld.GetRelativeTransform(BodyFrame);
			Pawn.bPelvisRest = true;
		}
		Pawn.PelvisFollow = FMath::FInterpConstantTo(Pawn.PelvisFollow, bClip && Pawn.bPelvisRest ? 1.0f : 0.0f, FrameDelta, 6.0f);
		const FVector Off = PelvisWorld.GetLocation() - BodyFrame.GetLocation();
		FTransform Flat = BodyFrame;
		if (Off.Size2D() < 120.0)
		{
			Flat.AddToTranslation(FVector(Off.X, Off.Y, 0.0));
		}
		BodyFrame = Flat;
		if (Pawn.PelvisFollow > 0.0f && Pawn.bPelvisRest)
		{
			const FTransform Follow = Pawn.PelvisRest.Inverse() * PelvisWorld;
			if (FVector::Dist(Follow.GetLocation(), Flat.GetLocation()) < 150.0)
			{
				const float A = MeleePose::EaseInOut(Pawn.PelvisFollow);
				BodyFrame.SetLocation(FMath::Lerp(Flat.GetLocation(), Follow.GetLocation(), static_cast<double>(A)));
				BodyFrame.SetRotation(FQuat::Slerp(Flat.GetRotation(), Follow.GetRotation(), A));
			}
		}
	}
	Pawn.BodyFrame = BodyFrame;

	// The holsters (WeaponHolster, sneed 2026-11-30): from the body's bones this frame, long weapons slung across the
	// back (a second one crossed over it), one-handers on the right hip, a second one on the left.
	WeaponHolster::FBody HolsterBody;
	bool bHolsterBody = false;
	if (Mesh && Defs && Bridge && GWeaponBoneHolsters.GetValueOnGameThread() != 0)
	{
		float TorsoBulk = 0.0f;
		float HipBulk = 0.0f;
		HolsterBulk(*Defs, Bridge->GetCurrentSnapshot(), View, TorsoBulk, HipBulk);
		if (Actor.IsSuitDrawn())
		{
			// A whole suit: over its back pack, and out past its hips' plates and skirts.
			TorsoBulk = FMath::Max(TorsoBulk, Actor.GetSuitBackCm());
			HipBulk = FMath::Max(HipBulk, 5.0f + 100.0f * Actor.GetSuitBody().leg);
		}
		const FVector2f RaceBulk = RaceBulkCm(Actor.GetRace(), Actor.GetLooks().bFemale);
		TorsoBulk += RaceBulk.X;
		HipBulk += RaceBulk.Y;
		bHolsterBody = WeaponHolster::MeasureBody(*Mesh, Actor.GetActorForwardVector(), Actor.GetBodyGirth(), TorsoBulk, HipBulk, HolsterBody);
	}
	// What is shown of the shield and of put-away weapons (docs/design/shields.md "Where it is drawn").
	colony::GearUse Use;
	Use.slung = View.shieldSlung ||
		(Incoming >= 0 && Progress >= 0.5f && Defs && Wanted[Incoming].valid() && Defs->get(Wanted[Incoming]).flag("twoHanded"));
	Use.noArm = (Actor.GetSeveredShown() & (colony::kSeveredLeftArm | colony::kSeveredLeftForearm)) != 0;
	Use.armBusy = View.swimming || bClimbing;
	Use.carrying = View.carryingPawn != colony::kNoEntity || (View.flying.arms && View.flying.prey != colony::kNoEntity);
	Use.carried = View.carriedBy != colony::kNoEntity;
	Use.asleep = View.asleep;
	if (Defs && View.looks >= 0)
	{
		const std::vector<colony::PawnLooksView>& AllLooks = Bridge->GetCurrentSnapshot().looks;
		Use.winged = static_cast<size_t>(View.looks) < AllLooks.size() && (AllLooks[static_cast<size_t>(View.looks)].wings || HasWings(*Defs, AllLooks[static_cast<size_t>(View.looks)].lineage));
	}
	const bool bBackShown = colony::backGearShown(Use);
	// A shield on the back lies there first: long weapons go over it.
	float HolsterShieldOut = 0.0f;
	if (bHolsterBody && Pawn.ShieldSlung > 0.0f && Pawn.Shield.IsValid())
	{
		HolsterShieldOut = WeaponHolster::ShieldOut(HoldDraw::ShieldFitFor(Pawn.Shield->GetStaticMesh()), Gear.size);
	}
	// A worn back pack (a jump pack, sneed 2026-12-08 "if a jetpack is worn it should be on that too"): long weapons
	// go over it, from its model's own box where it rides now.
	if (bHolsterBody)
	{
		TArray<const UStaticMeshComponent*> Packs;
		Actor.GetBackProps(Packs);
		for (const UStaticMeshComponent* Pack : Packs)
		{
			const FBox PackBox = Pack->GetStaticMesh()->GetBoundingBox();
			const FTransform PackWorld = Pack->GetComponentTransform();
			double Reach = -1.0e9;
			for (int32 Corner = 0; Corner < 8; ++Corner)
			{
				const FVector P((Corner & 1) ? PackBox.Max.X : PackBox.Min.X, (Corner & 2) ? PackBox.Max.Y : PackBox.Min.Y, (Corner & 4) ? PackBox.Max.Z : PackBox.Min.Z);
				Reach = FMath::Max(Reach, FVector::DotProduct(PackWorld.TransformPosition(P) - HolsterBody.ChestAt, -HolsterBody.Forward));
			}
			HolsterShieldOut = FMath::Max(HolsterShieldOut, static_cast<float>(Reach) - HolsterBody.BackOut);
		}
	}
	int32 HolsterBacks = 0;
	int32 HolsterHips = 0;
	float HolsterFirstBackThick = 0.0f;

	colony::WeaponHold HandsHold;
	bool bHandsHold = false;
	FTransform HandsWeapon;
	float HandsSize = Gear.size;
	bool bAnyPinned = false;
	if (Pawn.Reload.bOn && (InHands < 0 || Incoming >= 0))
	{
		StopReloadDraw(Pawn.Reload);
	}
	for (int32 Slot = 0; Slot < GWeaponDisplaySlots; ++Slot)
	{
		FDisplayed& Shown = Pawn.Slots[Slot];
		const colony::DefId Def = Wanted[Slot];
		if (!Def.valid())
		{
			DestroyDisplayed(Shown);
			continue;
		}
		const FString DefName = Defs ? FString(UTF8_TO_TCHAR(Defs->get(Def).defName().c_str())) : FString();
		const FGunRangeGun* Art = Range && IsGun(Def) && GWeaponGunArt.GetValueOnGameThread() != 0 ? Range->FindGunByDef(DefName) : nullptr;
		if (!Shown.Component.IsValid() || Shown.Def != Def || Shown.bArt != (Art != nullptr))
		{
			DestroyDisplayed(Shown);
			if (!MakeDisplayed(Actor, Shown, Def, Art))
			{
				continue;
			}
		}
		// How it is held: its hold style and grip points, or the gun model's own (assets/guns.json) for a real model.
		colony::WeaponHold Hold;
		const bool bHold = Defs && HoldOf(*Defs, Def, Hold);
		if (Art)
		{
			Hold.main = colony::HoldPoint{static_cast<float>(Art->Grip.X), static_cast<float>(Art->Grip.Y), static_cast<float>(Art->Grip.Z)};
			Hold.hasOff = Art->bOffHand;
			Hold.off = colony::HoldPoint{static_cast<float>(Art->OffHand.X), static_cast<float>(Art->OffHand.Y), static_cast<float>(Art->OffHand.Z)};
			Hold.rake = Art->Rake;
		}
		// One arm (sneed 2026-11-24: a pawn that lost an arm fights on one-handed, the sim drops two-handed weapons): no
		// second hand on the weapon, and with the right arm gone it goes in the left hand, held mirrored.
		{
			const uint16 Severed = Actor.GetSeveredShown();
			const bool bRightGone = (Severed & (colony::kSeveredRightArm | colony::kSeveredRightForearm)) != 0;
			const bool bLeftGone = (Severed & (colony::kSeveredLeftArm | colony::kSeveredLeftForearm)) != 0;
			if ((bRightGone || bLeftGone) && Hold.hand == colony::HoldHand::Right)
			{
				Hold.hasOff = Hold.hasSupport = Hold.hasBlockOff = false;
				if (bRightGone && !bLeftGone)
				{
					Hold.hand = colony::HoldHand::Left;
					for (colony::HoldPlace* P : {&Hold.ready, &Hold.aim, &Hold.block, &Hold.fpReady, &Hold.fpAim, &Hold.fpBlock})
					{
						P->at.y = -P->at.y;
						P->yaw = -P->yaw;
						P->roll = -P->roll;
					}
				}
			}
		}
		// The defs' guns share one shape, so a sidearm without a model of its own is drawn at half size.
		const float Size = Gear.size * (!Art && Slot == static_cast<int32>(colony::WeaponSlot::Sidearm) ? WeaponSidearmScale : 1.0f);

		// Its reload, or the bolt worked after a shot (WeaponDrawReload.cpp): the clock and the hands' places first.
		const bool bReloadSlot = Slot == InHands && Incoming < 0 && IsGun(Def) && Hold.grip == colony::HoldGrip::Gun;
		if (bReloadSlot)
		{
			if (!Pawn.Reload.bParts)
			{
				// Where the other hand holds it at rest, seated on the model as below: the reload starts and ends there.
				HoldDraw::FPoints GripPoints = HoldDraw::PointsOf(Hold, HasShieldOnArm(View));
				if (GripPoints.bOff && Hold.hasOff && GWeaponArmClear.GetValueOnGameThread() != 0)
				{
					HoldDraw::SeatOffOnShape(HoldDraw::WeaponShape(Shown.Component.Get()), GripPoints.Off);
				}
				Pawn.ReloadGripAt = GripPoints.bOff ? GripPoints.Off : GripPoints.Main;
			}
			UpdateReloadDraw(Actor, View, Pawn, Pawn.ReloadGripAt);
		}
		else if (Slot == InHands && Pawn.Reload.bOn)
		{
			StopReloadDraw(Pawn.Reload);
		}

		// 0 holstered to 1 in the hands.
		float InHand = Slot == InHands ? 1.0f : 0.0f;
		if (Incoming >= 0)
		{
			if (Slot == InHands)
			{
				InHand = Progress < 0.5f ? 1.0f - MeleePose::EaseInOut(Progress / 0.5f) : 0.0f;
			}
			else if (Slot == Incoming)
			{
				InHand = Progress < 0.5f ? 0.0f : MeleePose::EaseInOut((Progress - 0.5f) / 0.5f);
			}
		}
		// Work owns the hands immediately. Finish putting the previous weapon away without pinning the tool arm.
		if (bWorkLoop && (!Shown.bLastHeld || Slot >= colony::kWeaponSlotCount))
		{
			InHand = 0.0f;
		}
		// A weapon with no holster of its own (the fourth slot) stays in the hands.
		if (Slot < colony::kWeaponSlotCount)
		{
			InHand *= ReadyEase;
		}

		FTransform Holster;
		Shown.bBoneHolster = false;
		if (bHolsterBody && Slot < colony::kWeaponSlotCount && Shown.Component.IsValid() && Shown.Component->GetStaticMesh())
		{
			const FBox Local = Shown.Component->GetStaticMesh()->GetBoundingBox();
			WeaponHolster::EPlace Where = WeaponHolster::EPlace::HipRight;
			float Extra = 0.0f;
			// Nothing goes on a back with wings: long ones hang slanted from the hips instead (flight.md "Nothing on the back").
			if (!Actor.GetHarpy().bOn && WeaponHolster::IsBackWeapon(Hold, Local, Size))
			{
				Where = HolsterBacks == 0 ? WeaponHolster::EPlace::Back : WeaponHolster::EPlace::BackCross;
				Extra = HolsterShieldOut + (HolsterBacks == 0 ? 0.0f : HolsterFirstBackThick + 0.5f);
				if (HolsterBacks == 0)
				{
					HolsterFirstBackThick = WeaponHolster::Thickness(Local, Size);
				}
				++HolsterBacks;
			}
			else
			{
				Where = HolsterHips == 0 ? WeaponHolster::EPlace::HipRight : WeaponHolster::EPlace::HipLeft;
				++HolsterHips;
			}
			Holster = WeaponHolster::Place(HolsterBody, Where, Local, Size, Hold, IsGun(Def), Extra);
			Holster.SetScale3D(FVector::OneVector);
			Shown.bBoneHolster = true;
			Shown.HolsterPlace = static_cast<uint8>(Where);
			Shown.HolsterWorld = Holster;
		}
		else
		{
			FVector HolsterLocation;
			FRotator HolsterRotation;
			HolsterPose(Slot, Height, HolsterLocation, HolsterRotation);
			Holster = FTransform(HolsterRotation, HolsterLocation * Place) * BodyFrame;
		}

		WeaponHolster::FDrawPath DrawPath;
		DrawPath.Start = Holster;
		if (Shown.bBoneHolster && InHand > 0.0f && InHand < 1.0f)
		{
			const WeaponHolster::EPlace Where = static_cast<WeaponHolster::EPlace>(Shown.HolsterPlace);
			const bool bBack = Where == WeaponHolster::EPlace::Back || Where == WeaponHolster::EPlace::BackCross;
			const double Side = Where == WeaponHolster::EPlace::HipLeft || Where == WeaponHolster::EPlace::BackCross ? -1.0 : 1.0;
			const bool bSleeves = Hold.styleName == "Hold_Magnet";
			const bool bBulky = bSleeves || DefName == TEXT("Gun_Minigun") || DefName == TEXT("Gun_HeavyChargeBlaster");
			const double OutCm = bBack ? (bBulky ? 48.0 : 42.0) : 14.0;
			DrawPath.Arc = (Actor.GetActorRightVector() * (Side * OutCm) + Actor.GetActorUpVector() * (bBack ? 6.0 : 0.0)) * Place;
			if (Hold.grip == colony::HoldGrip::Blade && !Shown.bPila)
			{
				DrawPath.Via = Actor.GetActorQuat() * FRotator(0.0, bBack ? Side * 105.0 : 0.0, Side * (bBack ? -80.0 : -70.0)).Quaternion();
			}
			else if (Hold.grip == colony::HoldGrip::Pole || bBulky)
			{
				const double Pitch = bBulky ? (bSleeves ? -40.0 : 45.0) : 0.0;
				DrawPath.Via = Actor.GetActorQuat() * FRotator(Pitch, Side * 50.0, Side * (bBulky ? 100.0 : -30.0)).Quaternion();
			}
		}

		// In the hands: held at its place with both hands on its grips (weapon first, then the hands), else on the
		// hand's grip as the clip has it (HoldDraw), else floating where the old drawing put it.
		const bool bPinSlot = Incoming < 0 ? Slot == InHands : Slot == (Progress < 0.5f ? InHands : Incoming);
		bool bPinned = false;
		FTransform WeaponInHand;
		FTransform WeaponPlaced;
		// A finisher holds the weapon at its place whatever the stance clip or a recent float fix says: its own path
		// puts the weapon on the body with both hands on it.
		// (A finisher that plays a whole-body clip, sneed 2026-11-22, holds the weapon in the hand like any clip swing,
		// unless it draws its weapon: the impale, sneed 2026-11-28, drives the blade into the chest along its path.)
		const colony::Sim* FinisherSim = BridgeSource.Get() ? BridgeSource.Get()->GetSim() : nullptr;
		const bool bFinisherNow = View.meleeFinisher != 0 && !IsGun(Def) && FinisherSim && FinisherSim->melee().finisherDrawsWeapon(View.meleeFinisher);
		FPawnWeapons::FNotes& Notes = Pawn.Notes;
		if (bPinSlot)
		{
			// Kept as numbers and only put into words when a test asks (DescribePawn, GetPinDebug).
			Notes.bSlot = true;
			Notes.bShow = bShow;
			Notes.bHands = bHands;
			Notes.bStanding = bStanding;
			Notes.bHold = bHold;
			Notes.Height = Height;
			Notes.InHand = InHand;
			Notes.Ready = Pawn.Ready;
			Notes.Force = Pawn.ForceHandSeconds;
			Notes.Places = GWeaponPlaces.GetValueOnGameThread();
			Notes.FinisherIndex = static_cast<int32>(View.meleeFinisher);
			if (bControlled)
			{
				PinFailReason = TEXT("");
				PinNotes = Notes;
			}
		}
		// First person (docs/design/first-person.md): before the player's own eyes, by its own hold, whatever the stance.
		FTransform ViewWorld;
		const bool bViewGun = bShow && bHands && bHold && bPinSlot && InHand > 0.001f && IsGun(Def) && GWeaponPlaces.GetValueOnGameThread() != 0 &&
			IsFirstPersonBody(Actor, View) && UpdateViewGun(Actor, View, Pawn, Shown, Art, Hold, Size, InHand, ViewWorld);
		Shown.bInView = bViewGun;
		if (!bViewGun && bShow && bHands && (bStanding || bFinisherNow) && bHold && bPinSlot && InHand > 0.0f && GWeaponPlaces.GetValueOnGameThread() != 0 &&
			(Pawn.ForceHandSeconds <= 0.0f || bFinisherNow))
		{
			PinFailReason = TEXT("");
			HoldDraw::FPoints Points = HoldDraw::PointsOf(Hold, HasShieldOnArm(View));
			// A one-handed club or hammer held up to block takes the other hand on its haft (the style's `blockOff`),
			// eased in with the block (sneed 2026-11-24: the mace's and zeushammer's left hand stayed up in the air).
			if (!Points.bOff && Hold.hasBlockOff && !HasShieldOnArm(View) && !View.offhand.valid())
			{
				Points.Off = FVector(Hold.blockOff.x, Hold.blockOff.y, Hold.blockOff.z);
				Points.bOff = true;
			}
			const UStaticMeshComponent* Body = Shown.Component.Get();
			const FBox Bounds = Body && Body->GetStaticMesh() ? Body->GetStaticMesh()->GetBoundingBox() : FBox(ForceInit);
			if (Bounds.IsValid)
			{
				Points.Tip = FVector(Bounds.Max.X, Bounds.GetCenter().Y, Bounds.GetCenter().Z);  // the far end along the blade
				Pawn.bHeadAlongZ = Bounds.GetExtent().Z >= Bounds.GetExtent().Y;
			}
			if (Art)
			{
				Points.Sight = Art->Sight;
				Points.Stock = HoldDraw::StockFromBounds(Bounds, Art->Sight);
			}
			// A gun's shape goes to the arm solver, so both elbows swing round it, never through it (sneed 2026-11-30).
			// The paired gauntlets surround the arms. Keep body clearance, but never push a wrist out of its cuff.
			const bool bSolidGun = Hold.grip == colony::HoldGrip::Gun && Hold.styleName != "Hold_Magnet";
			const FMakeHumanShape* GunShape = bSolidGun && GWeaponArmClear.GetValueOnGameThread() != 0 ? &HoldDraw::WeaponShape(Body) : nullptr;
			// Reloading, the other hand goes where the reload has it (a one-armed pawn or a shield arm has none to spare).
			if (bReloadSlot && Pawn.Reload.bOn && Pawn.Reload.Gun && !HasShieldOnArm(View) && Actor.GetSeveredShown() == 0)
			{
				Points.Off = Pawn.Reload.Pose.HandAt;
				Points.bOff = Points.bOff || Pawn.Reload.Pose.GripShare < 1.0f;
			}
			// Its support hand on the model, not in the air beside it (a hand-set point that misses a fat drum or tube).
			else if (GunShape && Points.bOff && Hold.hasOff && Hold.offRollFree < 0.0f)
			{
				const float OffZ = Points.Off.Z;
				if (HoldDraw::SeatOffOnShape(*GunShape, Points.Off))
				{
					OffSeatCm = FMath::Max(OffSeatCm, FMath::Abs(Points.Off.Z - OffZ));
					++OffSeatFrames;
				}
			}
			bPinned = PinWeapon(Actor, View, Pawn, Hold, Points, Size, static_cast<float>(Place), bControlled, InHand, DrawPath, WeaponInHand, WeaponPlaced, GunShape);
			bAnyPinned = bAnyPinned || bPinned;
			Pawn.PinMain = Points.Main * Size;
			Pawn.PinTip = Points.Tip * Size;
			Notes.bPinTried = true;
			Notes.bPinned = bPinned;
			Notes.Why = PinFailReason;
			Notes.Block = Pawn.BlockBlend;
			Notes.Free = Pawn.HandFree;
			Notes.Ride = Pawn.ClipRide;
			Notes.Aim = Pawn.AimBlend;
			Notes.Finisher = Pawn.FinisherBlend;
			if (bControlled)
			{
				PinNotes = Notes;
			}
		}
		FTransform Frame;
		const bool bInHandFrame = bHands && bHold && (bPinned || HoldDraw::HandFrame(Mesh, Hold, Frame));
		FTransform Hands;
		if (bPinned)
		{
			FTransform HandWorld = Mesh->GetSocketTransform(HoldDraw::HandBone(Hold), RTS_World);
			HandWorld.SetScale3D(FVector::OneVector);
			// At its place while the hands hold it there (it never turns with a hand the wrist limits or the reach held
			// back); in the hand while a swing or a full-body clip moves the hand.
			FTransform InHandWorld = WeaponInHand * HandWorld;
			InHandWorld.SetScale3D(FVector::OneVector);
			// Riding a clip, in the hand too: the hands are solved on this frame's pose, the place was from the last one.
			const float Free = MeleePose::EaseInOut(FMath::Clamp(FMath::Max(Pawn.HandFree, Pawn.ClipRide), 0.0f, 1.0f));
			Hands = FTransform(FQuat::Slerp(WeaponPlaced.GetRotation(), InHandWorld.GetRotation(), Free),
				FMath::Lerp(WeaponPlaced.GetLocation(), InHandWorld.GetLocation(), static_cast<double>(Free)));
			// Driven down with both hands (docs/design/executions.md): the shaft runs through both fists, as steep as they have it.
			// The upper hand goes down the shaft for it: a long spear can't be driven down held by its butt.
			const UExecutionSubsystem* Executions = View.executing != colony::kNoEntity ? UExecutionSubsystem::Get(GetWorld()) : nullptr;
			const bool bDrives = Executions && Actor.IsInMotionClip() && Executions->DrivesShaft(View);
			Pawn.bShaftRide = bDrives || (Pawn.bShaftRide && Free > 0.0f);
			const double ShaftGoal = bDrives ? FMath::Clamp(Pawn.PinTip.X - Pawn.PinMain.X - WeaponShaftReach * Actor.GetBodyScale(), 0.0, 80.0) : 0.0;
			Pawn.ShaftSlide = FMath::FInterpConstantTo(Pawn.ShaftSlide, static_cast<float>(ShaftGoal), FrameDelta, WeaponShaftSlideRate);
			if (FTransform Shaft; Pawn.bShaftRide && HoldDraw::ShaftFrame(Mesh, Hold.hand == colony::HoldHand::Right, Shaft))
			{
				const FTransform Through = HoldDraw::WeaponWorld(Shaft, Hold, Size);
				const FVector Slid = Through.GetLocation() - Through.GetRotation().GetAxisX() * static_cast<double>(Pawn.ShaftSlide);
				Hands = FTransform(FQuat::Slerp(Hands.GetRotation(), Through.GetRotation(), Free), FMath::Lerp(Hands.GetLocation(), Slid, static_cast<double>(Free)));
			}
			Hands = ImpaleAim(View, Pawn, Hands);
			Hands = DrawParry(Actor, View, Pawn, Hold, WeaponPlaced, WeaponInHand, Free, Size, &HoldDraw::WeaponShape(Shown.Component.Get()), Hands);
		}
		else if (bInHandFrame)
		{
			Hands = HoldDraw::WeaponWorld(Frame, Hold, Size);
		}
		else
		{
			FVector HandsLocation;
			FRotator HandsRotation;
			if (IsGun(Def))
			{
				HoldPose(Slot, Height, HandsLocation, HandsRotation);
				if (bControlled && Protagonist->GetBody())
				{
					HandsRotation.Pitch = Protagonist->GetBody()->GetPitch();
				}
			}
			else
			{
				Actor.GetMeleeWeaponPose(HandsLocation, HandsRotation);
			}
			FTransform ActorFrame = Actor.GetActorTransform();
			ActorFrame.SetScale3D(FVector::OneVector);
			Hands = FTransform(HandsRotation, HandsLocation * Place) * ActorFrame;
		}
		if (bWorkLoop && Shown.bLastHeld)
		{
			Hands = Shown.LastHeld * Actor.GetActorTransform();
		}
		else if (bInHandFrame && InHand > 0.0f)
		{
			Shown.LastHeld = Hands.GetRelativeTransform(Actor.GetActorTransform());
			Shown.bLastHeld = true;
		}
		if (InHand <= 0.0f)
		{
			Shown.bLastHeld = false;
		}
		FTransform World = DrawPath.ToHands(Hands, InHand);
		World.SetScale3D(FVector(Size));
		if (bViewGun)
		{
			World = ViewWorld;
			World.SetScale3D(FVector(Size));
			Pawn.FloatSeconds = 0.0f;
		}

		// Never floating (sneed 2026-11-20: "the weapon floats but the hand animations still work", "swap weapons, go
		// unarmed and back and press Z and the weapons float"): a weapon fully in the hands whose grip has been drawn away
		// from its hand for a moment (a hand the arm solver couldn't bring to it, a place the body can't reach, a swing
		// path off the arm) goes back onto the hand's own grip at once and stays there a little while.
		if (!bViewGun && bShow && bHands && bHold && Slot == InHands && Incoming < 0 && InHand >= 0.999f && Mesh->GetBoneIndex(HoldDraw::HandBone(Hold)) != INDEX_NONE)
		{
			const FVector Grip = World.TransformPosition(FVector(Hold.main.x, Hold.main.y, Hold.main.z));
			const double Gap = FVector::Dist(Grip, Mesh->GetSocketLocation(HoldDraw::HandBone(Hold)));
			WorstGripGap = FMath::Max(WorstGripGap, static_cast<float>(Gap));
			const bool bAway = Gap > WeaponFloatCm * Place;
			Pawn.FloatSeconds = bAway ? Pawn.FloatSeconds + FrameDelta : 0.0f;
			if (bAway)
			{
				++FloatFrames;
			}
			FTransform Frame2;
			if (Pawn.FloatSeconds >= WeaponFloatSeconds && HoldDraw::HandFrame(Mesh, Hold, Frame2))
			{
				if (!Pawn.bFloatLogged)
				{
					Pawn.bFloatLogged = true;
					UE_LOG(LogTemp, Warning, TEXT("WEAPON FLOAT %s: grip %.0f cm off the hand (pinned %d, hand free %.2f, swing %.2f, clip %d, melee %d, finisher %d, height %.2f); put back in the hand"),
						*DefName, Gap, bPinned ? 1 : 0, Pawn.HandFree, Pawn.SwingBlend, Actor.IsInMotionClip() ? 1 : 0, static_cast<int32>(View.meleePhase),
						static_cast<int32>(View.meleeFinisher), Height);
				}
				World = HoldDraw::WeaponWorld(Frame2, Hold, Size);
				Pawn.ForceHandSeconds = WeaponForceHandSeconds;
				Pawn.FloatSeconds = 0.0f;
				++FloatFixes;
				if (bPinned)
				{
					HoldDraw::ReleaseHands(Mesh);
					bAnyPinned = false;
					Pawn.bOffHandSet = false;
				}
			}
		}

		// A thrown weapon (the pila): gone from the hand once thrown till the next is taken off the back, turned to the
		// aim through the wind-up, and its stock on the back (WeaponDrawPila.cpp).
		bool bPilaHidden = false;
		if (Shown.bPila && !bViewGun)
		{
			UpdatePila(Actor, View, Shown, Hold, bShow, bBackShown, Slot == InHands && InHand >= 0.999f && bInHandFrame, bControlled, Size, FrameDelta, World, bPilaHidden);
		}
		// Hung on the hand bone once fully in it (so it moves with the hand between our updates), else on the actor.
		UStaticMeshComponent* Component = Shown.Component.Get();
		// Fully holstered on the body's bones: hung on the bone it rides (the spine or the pelvis) so it stays put on the body.
		const bool bOnBone = InHand <= 0.001f && Shown.bBoneHolster && Mesh;
		USceneComponent* Parent = bViewGun || (InHand >= 0.999f && bInHandFrame) || bOnBone ? static_cast<USceneComponent*>(Mesh) : Actor.GetRootComponent();
		const FName Socket = Parent == Mesh ? (bOnBone ? WeaponHolster::RideBone(static_cast<WeaponHolster::EPlace>(Shown.HolsterPlace)) : HoldDraw::HandBone(Hold)) : NAME_None;
		if (Component->GetAttachParent() != Parent || Component->GetAttachSocketName() != Socket)
		{
			Component->AttachToComponent(Parent, FAttachmentTransformRules::KeepWorldTransform, Socket);
		}
		Component->SetWorldTransform(World);
		// Set against the last pose's bones: on the hand, which moves in the pose still to come, a gun being raised ran one
		// frame ahead of the arms. OnHandsFinal puts it where that pose holds it.
		if (bViewGun || (Slot == InHands && InHand >= 0.999f && Socket != NAME_None && !bOnBone))
		{
			Pawn.bFinalGunInView = bViewGun;
			Pawn.FinalGun = Component;
			Pawn.FinalGunInGoal = WeaponInHand;
			Pawn.bFinalGunPlaced = bPinned && bAnyPinned && Hold.grip == colony::HoldGrip::Gun && Pawn.HandFree <= 0.0f && Pawn.ClipRide <= 0.0f;
			Pawn.bFinalGunRight = Hold.hand != colony::HoldHand::Left;
			Pawn.FinalGunFrame = GFrameCounter;
			HookFinalBones(Mesh, View.id);
		}
		// Holstered weapons hidden (sneed 2026-12-08): never on the character screen's people (a portrait: the guns are
		// in their bags), and in play when Settings > Controls says so, yours and everyone else's apart.
		// A stowed weapon dual wielded in the left hand is drawn there (UpdateOffHandWeapon), not on its holster.
		const bool bInOffHand = Slot < colony::kWeaponSlotCount && View.offhandItem != colony::kNoEntity && View.carriedItem[Slot] == View.offhandItem &&
								Pawn.OffReady > 0.5f;
		// A body on the back (pawn-carry.md, sneed 2026-12-10 "no gaps") lies where a slung weapon would be, the carrier's or
		// its own, and wings leave no room there at all (sneed 2026-12-25): put away out of sight.
		const bool bOnBack = Shown.HolsterPlace == static_cast<uint8>(WeaponHolster::EPlace::Back) ||
							 Shown.HolsterPlace == static_cast<uint8>(WeaponHolster::EPlace::BackCross);
		const bool bNoPlace = (!colony::putAwayShown(Use) && InHand < WeaponWingedShownFrom) || (!bBackShown && bOnBack && (InHand < 0.999f || (Use.carrying && Pawn.Ready <= 0.0f)));
		const bool bHolsterHidden = (InHand <= 0.001f && (bPregame || (bYou ? Rim3DKeys::IsHideOwnHolsteredEnabled() : Rim3DKeys::IsHideOthersHolsteredEnabled()))) ||
									bInOffHand || bNoPlace;
		Component->SetVisibility(bShow && !bPilaHidden && !bHolsterHidden);
		// A glowing blade (the monosword's plasma) is lit while it is in the hands, out in the holster.
		UpdateBladeGlow(Shown, bShow && Slot == InHands ? InHand : 0.0f, Size);
		for (const TWeakObjectPtr<UStaticMeshComponent>& Part : Shown.Parts)
		{
			if (Part.IsValid())
			{
				Part->SetVisibility(bShow && !bHolsterHidden);
			}
		}
		if (bReloadSlot && Pawn.Reload.bOn)
		{
			DrawReloadParts(Actor, View, Pawn, Shown, Art, bShow && !bHolsterHidden);
		}
		// A minigun's barrels spin up while it fires and run down after (docs/design/neon-assets.md "Minigun").
		for (int32 P = 0; Art && bShow && P < Shown.Parts.Num() && P < Shown.PartDefs.Num(); ++P)
		{
			const FGunRangeGun::FPart* PartDef = Art->Parts.IsValidIndex(Shown.PartDefs[P]) ? &Art->Parts[Shown.PartDefs[P]] : nullptr;
			if (!PartDef || !PartDef->bSpin || !Shown.Parts[P].IsValid())
			{
				continue;
			}
			const float Now = GetWorld()->GetTimeSeconds();
			const float* Shot = LastShotAt.Find(entt::to_integral(View.id));
			const float Dt = FrameDelta;
			Shown.SpinSpeed = GunRangeSpinSpeed(*PartDef, Shown.SpinSpeed, Shot ? Now - *Shot : 99.0f, Dt);
			Shown.SpinAngle = FMath::Fmod(Shown.SpinAngle + Shown.SpinSpeed * 360.0f * Dt, 360.0f);
			Shown.SpinShare = FMath::Clamp(Shown.SpinSpeed / FMath::Max(PartDef->SpinRps, 0.01f), 0.0f, 1.0f);
			Shown.Parts[P]->SetRelativeTransform(GunRangeSpinTransform(*PartDef, Shown.SpinAngle));
		}
		// A bow: its string to the drawing hand, its arrow nocked, drawn back and loosed (docs/design/bows.md).
		if (Shown.bBow)
		{
			UpdateBow(Actor, View, Shown, bShow, Slot == InHands && InHand >= 0.999f && bInHandFrame, bControlled, FrameDelta);
		}
		if (Slot == InHands && InHand >= 0.999f && bInHandFrame)
		{
			HandsHold = Hold;
			bHandsHold = bHold;
			HandsWeapon = World;
			HandsSize = Size;
		}
	}

	// Hands let go once when the weapon is no longer held at a place (holstered, crouched, lying, downed).
	if (!bAnyPinned && Pawn.bPinned)
	{
		HoldDraw::ReleaseHands(Mesh);
		Pawn.bOffHandSet = false;
	}
	Pawn.bPinned = bAnyPinned;
	// The other hand on a two-handed grip, while the weapon is held up (not through a reload, which moves the hand
	// itself), when it isn't held at a place (that puts both hands on already).
	const bool bReloadHand = !bAnyPinned && bHandsHold && Pawn.Reload.bOn && Pawn.Reload.Gun && !HasShieldOnArm(View) && Actor.GetSeveredShown() == 0 &&
		HandsHold.hand == colony::HoldHand::Right;
	if (bReloadHand)
	{
		// Crouched or lying the reload moves the hand the same way.
		HandsHold.off = colony::HoldPoint{static_cast<float>(Pawn.Reload.Pose.HandAt.X), static_cast<float>(Pawn.Reload.Pose.HandAt.Y), static_cast<float>(Pawn.Reload.Pose.HandAt.Z)};
		HandsHold.hasOff = HandsHold.hasOff || Pawn.Reload.Pose.GripShare < 1.0f;
	}
	const bool bOff = !bAnyPinned && bShow && bHandsHold && HandsHold.hasOff && Pawn.RestBlend <= 0.5f &&
		(bReloadHand ? Pawn.Reload.Pose.HandOn > 0.5f : !View.reloading && Height > 0.9f);
	Pawn.OffHand = FMath::FInterpConstantTo(Pawn.OffHand, bOff ? 1.0f : 0.0f, FrameDelta, 5.0f);
	if (Mesh && !bAnyPinned && (Pawn.OffHand > 0.0f || Pawn.bOffHandSet))
	{
		const UStaticMeshComponent* HandsGun = HandsHold.grip == colony::HoldGrip::Gun && GWeaponArmClear.GetValueOnGameThread() != 0 ? GetHandsComponent(View.id) : nullptr;
		// The weapon goes where the main hand takes it (a gun back in the fist after floating, WeaponForceHandSeconds): what that
		// takes out of the other hand's reach it lets go of (the doomsday launcher hung 56 cm away, PC 2026-12-29).
		const float OffReach = HandsHold.grip == colony::HoldGrip::Gun && HandsHold.hand == colony::HoldHand::Right
			? WeaponOffHandShare(Mesh, HandsWeapon.TransformPosition(FVector(HandsHold.off.x, HandsHold.off.y, HandsHold.off.z)), 5.0) : 1.0f;
		HoldDraw::SetOffHand(Mesh, HandsWeapon, HandsHold, HandsSize, bHandsHold ? Pawn.OffHand * OffReach : 0.0f, FVector::ZeroVector,
			HandsGun ? &HoldDraw::WeaponShape(HandsGun) : nullptr);
		Pawn.bOffHandSet = Pawn.OffHand > 0.0f;
	}

	UpdateStance(Actor, View, Pawn, bShow && bHands && (bStanding || View.reloading), bControlled);
	UpdateShield(Actor, View, Pawn, bShow && !View.hideGear, Gear.size, Use, bHolsterBody ? &HolsterBody : nullptr);
	UpdateOffHandWeapon(Actor, View, Pawn, bShow && bHands && !bWorkLoop && InHands >= 0 && Pawn.Ready > 0.5f, Gear.size);
}

// Dual wielding (sneed 2026-12-08, docs/design/souls-combat.md "Dual wielding"): the second one-handed weapon rides in the
// left fist, its grip in the curled fingers and the blade out of the thumb side (HoldDraw::BladeFrame of the left hand),
// whatever the hand does: the dual-wield clips swing it, the stance carries it. Out and away with the main weapon.
void UWeaponDrawSubsystem::UpdateOffHandWeapon(ASimPawnActor& Actor, const colony::ThingView& View, FPawnWeapons& Pawn, bool bShow, float Size)
{
	FDisplayed& Shown = Pawn.OffShown;
	const USimSubsystem* Bridge = BridgeSource.Get();
	const colony::DefDatabase* Defs = Bridge ? Bridge->GetDefs().get() : nullptr;
	USkeletalMeshComponent* Mesh = HoldDraw::VisibleMesh(Actor);
	const bool bWant = bShow && View.offhand.valid() && Defs && Mesh && HoldDraw::HasHand(Mesh, false);
	Pawn.OffReady = FMath::FInterpConstantTo(Pawn.OffReady, bWant ? 1.0f : 0.0f, FrameDelta, WeaponReadyRate * 2.0f);
	if (!bWant || Pawn.OffReady <= 0.5f)
	{
		DestroyDisplayed(Shown);
		return;
	}
	if (!Shown.Component.IsValid() || Shown.Def != View.offhand)
	{
		DestroyDisplayed(Shown);
		if (!MakeDisplayed(Actor, Shown, View.offhand, nullptr))
		{
			return;
		}
	}
	colony::WeaponHold Hold;
	FTransform Fist;
	if (!HoldOf(*Defs, View.offhand, Hold) || !HoldDraw::BladeFrame(Mesh, false, Fist))
	{
		Shown.Component->SetVisibility(false);
		return;
	}
	Hold.hand = colony::HoldHand::Left;
	const FTransform World = HoldDraw::WeaponWorld(Fist, Hold, Size);
	UStaticMeshComponent* Component = Shown.Component.Get();
	const FName Bone = HoldDraw::HandBone(Hold);
	if (Component->GetAttachParent() != Mesh || Component->GetAttachSocketName() != Bone)
	{
		Component->AttachToComponent(Mesh, FAttachmentTransformRules::KeepWorldTransform, Bone);
	}
	Component->SetWorldTransform(World);
	Component->SetVisibility(true);
	UpdateBladeGlow(Shown, 1.0f, Size);
}

// Weapon first, then the hands (docs/design/weapon-hold.md): the weapon goes to its style's place on the body for what
// the pawn is doing (ready, aimed, blocking), blended as it changes, in the body's facing from between the shoulders or
// from the head (aimed: turned by the aim's pitch); the hands' goals ride on the neck bone so the arm solver reads them
// against this very pose. Both hands then close on its grips through the solver, within human joint limits. Through a melee
// swing or a full-body clip (a roll) the main hand follows its clip instead, the weapon still in it and the other hand
// still on its grip.
bool UWeaponDrawSubsystem::PinWeapon(ASimPawnActor& Actor, const colony::ThingView& View, FPawnWeapons& Pawn, const colony::WeaponHold& Hold,
									 const HoldDraw::FPoints& Points, float Size, float BodyPlace, bool bControlled, float Alpha, const WeaponHolster::FDrawPath& DrawPath, FTransform& OutWeaponInHand, FTransform& OutWeaponWorld,
									 const FMakeHumanShape* Shape)
{
	USkeletalMeshComponent* Mesh = HoldDraw::VisibleMesh(Actor);
	if (!Mesh || !Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance()) || !HoldDraw::HasHand(Mesh, true) || !HoldDraw::HasHand(Mesh, false) ||
		Mesh->GetBoneIndex(TEXT("neck_01")) == INDEX_NONE || Mesh->GetBoneIndex(TEXT("head")) == INDEX_NONE ||
		Mesh->GetBoneIndex(TEXT("upperarm_l")) == INDEX_NONE || Mesh->GetBoneIndex(TEXT("upperarm_r")) == INDEX_NONE)
	{
		PinFailReason = !Mesh ? TEXT("no mesh") : !Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance()) ? TEXT("not a MakeHuman body") : TEXT("missing hand/arm bones");
		return false;
	}
	// A shield on the other arm has the blade held beside it (and up behind its edge in a guard), not across it.
	const bool bShieldArm = HasShieldOnArm(View);
	const colony::HoldPlace* Ready = colony::holdPlaceFor(Hold, false, false, false, bShieldArm);
	if (!Ready || Hold.grip == colony::HoldGrip::None || Hold.grip == colony::HoldGrip::Shield || Hold.grip == colony::HoldGrip::Bow)
	{
		PinFailReason = TEXT("no ready place for this grip");
		return false;
	}
	const colony::HoldPlace* Aim = colony::holdPlaceFor(Hold, false, true, false);
	const colony::HoldPlace* Block = colony::holdPlaceFor(Hold, false, false, true, bShieldArm);
	const bool bGun = Hold.grip == colony::HoldGrip::Gun;
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const AProtagonistPawn* Body = bControlled && Protagonist ? Protagonist->GetBody() : nullptr;

	// Aimed (guns) and blocking (melee), eased.
	float AimWant = 0.0f;
	float AimPitch = 0.0f;
	if (bGun && Body)
	{
		// Shooting from the hip raises the gun to the eye too (the cooldown starts at the first shot), so the arms
		// always follow the shots instead of the gun staying at the ready.
		const float* HipShot = LastShotAt.Find(entt::to_integral(View.id));
		const bool bJustShot = HipShot && GetWorld()->GetTimeSeconds() - *HipShot < WeaponHipShotSeconds;
		AimWant = FMath::Max(Body->GetAimBlend(), View.refillLeft > 0 || bJustShot ? 1.0f : 0.0f);
		AimPitch = Body->GetPitch();
	}
	else if (bGun && View.flying.on)
	{
		AimWant = View.flying.aims ? 1.0f : 0.0f;  // which way: the flight's own aim (FlightFrame)
	}
	else if (bGun && View.fightTarget != colony::kNoEntity)
	{
		AimWant = 1.0f;
		const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
		if (const ASimPawnActor* Target = Pawns ? Pawns->FindPawn(View.fightTarget) : nullptr)
		{
			// At the target's chest, from the eye.
			const FVector From = Mesh->GetSocketLocation(TEXT("head"));
			const FVector To = Target->GetActorLocation() + FVector(0.0, 0.0, 40.0 * Target->GetBodyScale());
			const FVector D = To - From;
			AimPitch = FMath::Clamp(static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(D.Z, D.Size2D()))), -60.0f, 60.0f);
		}
	}
	// A pistol comes up a little slower (sneed 2026-12-07: "pistols still twitch when I move to aim them"): the one hand
	// swings from the chest to the eye over about a fifth of a second, not an eighth.
	const float AimDelta = Body ? Rim3DSlowTime::OwnSeconds(GetWorld(), FrameDelta) : FrameDelta;  // yours keeps up with your hand (focus)
	const float AimRate = Body ? (bGun && Hold.hands == 1 ? 5.0f : 8.0f) : 4.0f;
	// The gun comes down off the eye to be reloaded, and back up after.
	if (bGun && View.reloading)
	{
		AimWant = 0.0f;
	}
	const bool bWithView = Body && AimWant <= Body->GetAimBlend() && !View.reloading && FMath::Abs(Pawn.AimBlend - AimWant) < WeaponAimCaughtUp;
	Pawn.AimBlend = bWithView ? AimWant : FMath::FInterpConstantTo(Pawn.AimBlend, AimWant, AimDelta, AimRate);
	Pawn.BlockBlend = FMath::FInterpConstantTo(Pawn.BlockBlend, !bGun && (View.blocking || View.shieldUp) ? 1.0f : 0.0f, FrameDelta, 6.0f);
	// A swing whose clip moves the arm frees the main hand (the weapon stays in it). A swing with no clip on the body
	// (no measured clip for it, or a body that can't play one) moves the weapon itself along the procedural swing
	// path, with both hands kept on it, so a weapon always swings and never hangs still in the air.
	// A finisher (docs/design/lock-on.md "Finishers") drives the weapon along its own path with both hands kept on it.
	FTransform FinisherDrawn;
	FTransform FinisherPinned;
	float FinisherWeight = 0.0f;
	const bool bFinisher = !bGun && FinisherPose(Actor, View, Points, Size, FinisherDrawn, FinisherPinned, FinisherWeight);
	Pawn.FinisherBlend = bFinisher ? FinisherWeight : 0.0f;
	Pawn.FinisherShort = bFinisher ? FinisherShort : 0.0f;
	// Short of the body: bend further over it until the blade reaches, eased so it never snaps; only while the spot is
	// still ahead of the shoulder (over it already, more bend only folds the body down into the one on the ground: the
	// club and knife in round 11, 2026-11-21), and back up again once it is not.
	{
		const bool bBendHelps = bFinisher && Pawn.FinisherShort > 0.0f && FinisherAhead > 15.0f;
		const float BendGoal = !bFinisher ? 0.0f
			: bBendHelps ? FMath::Clamp(Pawn.FinisherReachBend + Pawn.FinisherShort * 0.5f, 0.0f, 30.0f)
			: FinisherAhead < 5.0f ? FMath::Max(0.0f, Pawn.FinisherReachBend - 10.0f) : Pawn.FinisherReachBend;
		Pawn.FinisherReachBend = FMath::FInterpTo(Pawn.FinisherReachBend, BendGoal, FrameDelta, 4.0f);
	}
	// A pila's throw and the draw of the next off the back (sneed 2026-12-04) move the hand like a swing: the pila stays in it.
	const bool bClipSwing = !bFinisher && Actor.IsInMotionClip() &&
		((!bGun && (View.meleePhase != colony::MeleePhase::Ready || Actor.GetSwing().IsActive())) || View.executing != colony::kNoEntity || IsThrowClip(View));
	const bool bWeaponSwing = !bFinisher && !bGun && !Actor.IsInMotionClip() && Actor.GetSwing().IsActive();
	const bool bFullBodyClip = Actor.IsInMotionClip() && !Actor.IsMotionClipUpper();
	// A full-body clip that is no swing (a roll, a stagger, a knockdown): the weapon rides with the upper body and both
	// hands stay on it (they used to let go: the main hand followed the clip and the other arm reached across the
	// tumbling body to the weapon, then snapped back as the clip ended, sneed 2026-11-24).
	const bool bRideClip = bFullBodyClip && !bClipSwing && !bFinisher && Mesh->GetBoneIndex(TEXT("neck_01")) != INDEX_NONE;
	// After a blow the hands go back onto the weapon's held place as slowly as the clip settles out (PawnActor's
	// PawnMotionAttackSettle; sneed 2026-12-03: no snap back to a reset pose after the third blow). At rest a two-handed
	// weapon stays in the hand that holds it, as the rest stance's own fist has it (sneed 2026-12-03: "I'm not actually
	// holding the zeushammer").
	const bool bRestFist = !bGun && Hold.hands == 2 && Hold.rest.set && Pawn.RestBlend > 0.5f;
	// Knocked back in the middle of a swing (a parry, sneed 2026-12-30: "when someones parried their arm shouldn't fly off
	// their weapon"), both hands stay on a two-handed weapon from the first frame: it rides on from where the swing had it and
	// comes back to the guard. Going back slowly, the main hand followed the reeling arm, out of the other hand's reach.
	if (bRideClip && !bGun && Hold.hands == 2 && Pawn.HandFree > 0.0f && Pawn.bWeaponInNeck && Pawn.bAloneInNeck && !bRestFist)
	{
		Pawn.RideFrom = Pawn.AloneInNeck;
		Pawn.bRideFrom = true;
		Pawn.RideSeconds = 0.0f;
		Pawn.ClipRide = 1.0f;
		Pawn.HandFree = 0.0f;
	}
	Pawn.ClipRide = FMath::FInterpConstantTo(Pawn.ClipRide, bRideClip && Pawn.bWeaponInNeck ? 1.0f : 0.0f, FrameDelta, 8.0f);
	Pawn.RideSeconds += FrameDelta;
	Pawn.bRideFrom = Pawn.bRideFrom && Pawn.ClipRide > 0.0f && !bClipSwing;
	// Through a reload the gun rides in the hand of the captured motion (docs/design/reloading.md), unless this body's other
	// hand turns out not to reach the gun from there: then the gun goes to its own place, now and in its later reloads.
	if (bGun && Pawn.Reload.bOn && Pawn.Reload.bRide && Pawn.HandFree >= 1.0f && Pawn.Reload.Pose.HandOn >= 0.99f)
	{
		const UMakeHumanAnimInstance* RideAnim = Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance());
		colony::arm::ArmAngles RideArm;
		float RideShort = 0.0f;
		if (RideAnim && RideAnim->GetSolvedAlpha(false) >= 0.99f && RideAnim->GetSolvedArm(false, RideArm, RideShort) && RideShort > 2.0f)
		{
			Pawn.Reload.bRide = false;
			Pawn.Reload.NoRide = View.weapon.value;
		}
	}
	const bool bReloadRide = bGun && Pawn.Reload.bOn && !Pawn.Reload.bCycle && Pawn.Reload.bRide && Pawn.Reload.BodyClip.IsValid();
	const bool bHandsFree = bReloadRide || bClipSwing || (bFullBodyClip && !bRideClip && !bFinisher) || bRestFist;
	Pawn.HandFree = FMath::FInterpConstantTo(Pawn.HandFree, bHandsFree ? 1.0f : 0.0f, FrameDelta, bHandsFree || View.blocking || View.shieldUp || (bGun && Pawn.Reload.bOn) ? 8.0f : WeaponHandsBackRate);
	Pawn.SwingBlend = FMath::FInterpConstantTo(Pawn.SwingBlend, bWeaponSwing ? 1.0f : 0.0f, FrameDelta, 10.0f);

	// The anchors in the world from this frame's pose: between the shoulder joints, or the head; the body's facing.
	const FVector Chest = (Mesh->GetSocketLocation(TEXT("upperarm_l")) + Mesh->GetSocketLocation(TEXT("upperarm_r"))) * 0.5;
	FVector Head = Mesh->GetSocketLocation(TEXT("head"));
	FVector ShoulderR = Mesh->GetSocketLocation(TEXT("upperarm_r"));
	if (bGun && Body)
	{
		// Aimed, the gun hangs off steadied anchors: the joints' places in the actor's frame, low-passed (about a quarter
		// second), so the walk's bob and sway stay in the legs and body and out of the sight line. Blended in with the aim.
		const FTransform ActorFrame = Actor.GetActorTransform();
		const FVector HeadLocal = ActorFrame.InverseTransformPosition(Head);
		const FVector ShoulderLocal = ActorFrame.InverseTransformPosition(ShoulderR);
		const float Follow = Pawn.bSteadyValid && Pawn.AimBlend > 0.01f ? 1.0f - FMath::Exp(-WeaponDrawSteadyRate * AimDelta) : 1.0f;
		Pawn.SteadyHead = FMath::Lerp(Pawn.SteadyHead, HeadLocal, static_cast<double>(Follow));
		Pawn.SteadyShoulder = FMath::Lerp(Pawn.SteadyShoulder, ShoulderLocal, static_cast<double>(Follow));
		const double SteadyMost = WeaponDrawSteadyMost * Actor.GetBodyScale();
		Pawn.SteadyHead = HeadLocal + (Pawn.SteadyHead - HeadLocal).GetClampedToMaxSize(SteadyMost);
		Pawn.SteadyShoulder = ShoulderLocal + (Pawn.SteadyShoulder - ShoulderLocal).GetClampedToMaxSize(SteadyMost);
		Pawn.bSteadyValid = true;
		const double Steady = MeleePose::EaseInOut(FMath::Clamp(Pawn.AimBlend, 0.0f, 1.0f));
		Head = FMath::Lerp(Head, ActorFrame.TransformPosition(Pawn.SteadyHead), Steady);
		ShoulderR = FMath::Lerp(ShoulderR, ActorFrame.TransformPosition(Pawn.SteadyShoulder), Steady);
	}
	else
	{
		Pawn.bSteadyValid = false;
	}
	const FQuat Facing = FRotationMatrix::MakeFromXZ(Actor.GetActorForwardVector(), Actor.GetActorUpVector()).ToQuat();
	// Third person, aiming (sneed 2026-11-20: "the weapon doesn't move with my cursor to aim, and arms"): an aimed place on
	// the head is turned to look straight at what the crosshair is on (yaw and pitch, at most WeaponAimLead* degrees round
	// from the body, which turns after the view), so the gun's sight line and both arms follow the cursor.
	FVector CrosshairPoint = FVector::ZeroVector;
	bool bCrosshair = false;
	if (bGun && Body && !Body->IsFirstPerson() && Pawn.AimBlend > 0.01f)
	{
		if (const UFightSubsystem* Fight = GetWorld()->GetSubsystem<UFightSubsystem>())
		{
			bCrosshair = Fight->ComputeAimPoint(CrosshairPoint) && FVector::DistSquared(CrosshairPoint, Head) > FMath::Square(60.0);
		}
	}
	// On the wing the whole body lies some way or other, and its aim is the flight pose's (docs/design/flight.md, "Aiming on the wing").
	FQuat FlightFrame = FQuat::Identity;
	const bool bFlightAim = bGun && !bCrosshair && Actor.GetFlightAim(FlightFrame) > 0.0f;
	const FVector HeadUp = bFlightAim ? FlightFrame.GetAxisZ() : Actor.GetActorUpVector();
	const auto AimAt = [&](const FVector& From)
	{
		FVector Dir = (CrosshairPoint - From).GetSafeNormal();
		const FVector Forward = Actor.GetActorForwardVector().GetSafeNormal2D();
		const FVector Flat = Dir.GetSafeNormal2D();
		const double Yaw = FMath::Atan2(FVector::CrossProduct(Forward, Flat).Z, FVector::DotProduct(Forward, Flat));
		const double MostLeft = FMath::DegreesToRadians(Hold.hands == 2 ? WeaponAimLeadLeft : WeaponAimLeadOneHand);
		const double MostRight = FMath::DegreesToRadians(Hold.hands == 2 ? WeaponAimLeadRight : WeaponAimLeadOneHand);
		if (Yaw < -MostLeft || Yaw > MostRight)
		{
			const FVector Turned = Forward.RotateAngleAxisRad(Yaw < 0.0 ? -MostLeft : MostRight, FVector::UpVector);
			Dir = (Turned * Dir.Size2D() + FVector(0.0, 0.0, Dir.Z)).GetSafeNormal();
		}
		Dir.Z = FMath::Clamp(Dir.Z, -0.94, 0.94);
		return FRotationMatrix::MakeFromXZ(Dir, FVector::UpVector).ToQuat();
	};
	// The right shoulder joint (HoldAnchor::Shoulder): a long gun's butt goes in its pocket when aimed (sneed 2026-11-23).
	const auto Placed = [&](const colony::HoldPlace& P)
	{
		if (P.anchor == colony::HoldAnchor::Underarm)
		{
			// Carried under the right arm (sneed 2026-12-02): the grip before the belly, the butt tucked under the armpit,
			// in the body's facing (it stays low whichever way the view looks).
			const FVector UnderGrip = ShoulderR + Facing.RotateVector(FVector(P.at.x, P.at.y, P.at.z) * BodyPlace);
			const FVector UnderArmpit = ShoulderR + Facing.RotateVector(FVector(P.under.x, P.under.y, P.under.z) * BodyPlace);
			FTransform Under = HoldDraw::PlaceUnderarm(P, Points, Size, UnderGrip, UnderArmpit, Actor.GetActorUpVector());
			// Never in the body (sneed 2026-12-03, "fix this once and for all for all rifles"): whatever the gun's shape and
			// the body's build, it moves out to the right (and a little forward) until no part of it is inside the ribcage
			// or the breasts, 1.5 cm to spare, so the butt sits between the arm and the ribs.
			if (Shape && GWeaponBodyClear.GetValueOnGameThread() != 0)
			{
				const FVector UnderOut = Facing.RotateVector(FVector(0.3, 1.0, 0.0));
				double Deepest = 0.0;
				const double Push = HoldDraw::BodyClearance(Mesh, Under, *Shape, Size, UnderOut, 1.5 * BodyPlace, &Deepest);
				Under.AddToTranslation(UnderOut.GetSafeNormal() * Push);
				UnderarmPushCm = FMath::Max(UnderarmPushCm, static_cast<float>(Push));
				UnderarmDeepestCm = FMath::Max(UnderarmDeepestCm, static_cast<float>(Deepest));
			}
			return Under;
		}
		const bool bHead = P.anchor == colony::HoldAnchor::Head;
		const bool bShoulder = P.anchor == colony::HoldAnchor::Shoulder;
		const FVector AnchorAt = bHead ? Head : bShoulder ? ShoulderR : Chest;
		// The view's pitch turns an aimed place (and anything on the head); a long gun's low ready in the shoulder stays
		// low whichever way the view looks.
		FQuat Frame = bHead || (bShoulder && &P == Aim) ? Facing * FRotator(AimPitch, 0.0f, 0.0f).Quaternion() : Facing;
		if ((bHead || bShoulder) && bCrosshair && &P == Aim)
		{
			// Twice: the second time from where the first put the sight, so the sight line itself meets the crosshair.
			Frame = AimAt(AnchorAt);
			const FTransform First = HoldDraw::PlaceInAnchor(P, Points, Size, BodyPlace) * FTransform(Frame, AnchorAt);
			Frame = AimAt(First.TransformPosition(Points.Sight * Size));
		}
		if (bFlightAim && &P == Aim)
		{
			Frame = FlightFrame;
		}
		return HoldDraw::PlaceInAnchor(P, Points, Size, BodyPlace) * FTransform(Frame, AnchorAt);
	};
	const auto Blend = [](const FTransform& A, const FTransform& B, float T)
	{
		const float E = MeleePose::EaseInOut(FMath::Clamp(T, 0.0f, 1.0f));
		return FTransform(FQuat::Slerp(A.GetRotation(), B.GetRotation(), E), FMath::Lerp(A.GetLocation(), B.GetLocation(), static_cast<double>(E)));
	};
	FTransform Weapon = Placed(*Ready);
	if (Hold.rest.set && Pawn.RestBlend > 0.0f)
	{
		Weapon = Blend(Weapon, Placed(Hold.rest), Pawn.RestBlend);
	}
	if (Aim && Pawn.AimBlend > 0.0f)
	{
		Weapon = Blend(Weapon, Placed(*Aim), Pawn.AimBlend);
	}
	if (Block && Pawn.BlockBlend > 0.0f)
	{
		Weapon = Blend(Weapon, Placed(*Block), Pawn.BlockBlend);
	}
	// Only a low ready with its butt in the shoulder pocket slides; a rocket launcher's own ready (the tube up on the
	// shoulder, sneed 2026-12-01: "the rocket launcher was perfect, on top of the shoulder") stays where its def puts it.
	if (bGun && Hold.hands == 2 && Ready->anchor == colony::HoldAnchor::Shoulder && Pawn.AimBlend < 1.0f && Pawn.BlockBlend <= 0.0f && Mesh->GetBoneIndex(TEXT("lowerarm_r")) != INDEX_NONE &&
		Mesh->GetBoneIndex(TEXT("hand_r")) != INDEX_NONE)
	{
		// At the low ready the grip hand is never at arm's length (sneed 2026-11-30, PC run 2): a launcher's butt sits high
		// above its grip, so with the butt in the shoulder pocket the grip hung so far down and forward that the arm lay
		// straight along the tube, through it. Slid back along its own barrel (the rear then rests up past the shoulder,
		// as a tube is carried) until the grip is nearly an arm's reach from the shoulder joint, at most 12 cm, eased out
		// as the gun is raised to aim.
		// Its grip stays 18 cm in front of the shoulder joint, out of the chest.
		const FVector ReadyShoulder = Mesh->GetSocketLocation(TEXT("upperarm_r"));
		const FVector ReadyElbow = Mesh->GetSocketLocation(TEXT("lowerarm_r"));
		const double ArmLength = FVector::Dist(ReadyShoulder, ReadyElbow) + FVector::Dist(ReadyElbow, Mesh->GetSocketLocation(TEXT("hand_r")));
		const double Comfy = ArmLength * WeaponReadyReach;
		const FVector ReadyBarrel = Weapon.GetRotation().GetAxisX();
		const FVector ReadyGrip = Weapon.TransformPosition(Points.Main * Size) - ReadyShoulder;
		// |ReadyGrip - s * ReadyBarrel| = Comfy: s^2 - 2 s (ReadyGrip . ReadyBarrel) + |ReadyGrip|^2 - Comfy^2 = 0, the smaller root that is >= 0.
		const double ReadyB = FVector::DotProduct(ReadyGrip, ReadyBarrel);
		const double ReadyC = ReadyGrip.SizeSquared() - Comfy * Comfy;
		double ReadyBack = 0.0;
		if (ReadyC > 0.0)
		{
			const double ReadyDisc = ReadyB * ReadyB - ReadyC;
			ReadyBack = ReadyDisc >= 0.0 ? ReadyB - FMath::Sqrt(ReadyDisc) : ReadyB;  // no root: as near as sliding gets
			ReadyBack = FMath::Clamp(ReadyBack, 0.0, WeaponReadySlideMax);
			const FVector ReadyFront = Actor.GetActorForwardVector().GetSafeNormal2D();
			const double ReadyBackward = FVector::DotProduct(ReadyBarrel, ReadyFront);
			if (ReadyBackward > 0.05)
			{
				ReadyBack = FMath::Clamp((FVector::DotProduct(ReadyGrip, ReadyFront) - 18.0) / ReadyBackward, 0.0, ReadyBack);
			}
		}
		else
		{
			// A short gun (a pistol grip close behind its butt: the assault rifle, the charge lance, the grenade launcher)
			// held its grip hand folded against the chest (PC run 7): slid forward along its barrel (the butt comes off the
			// shoulder pocket, as a low ready is carried) until the grip is at least WeaponReadyNear of the arm's length
			// from the shoulder joint and WeaponReadyFrontCm in front of it, at most WeaponReadySlideMax.
			const double ReadyNearLen = ArmLength * WeaponReadyNear;
			const double ReadyNearC = ReadyGrip.SizeSquared() - ReadyNearLen * ReadyNearLen;
			double ReadyForward = 0.0;
			if (ReadyNearC < 0.0)
			{
				ReadyForward = -ReadyB + FMath::Sqrt(FMath::Max(0.0, ReadyB * ReadyB - ReadyNearC));
			}
			const FVector ReadyAhead = Actor.GetActorForwardVector().GetSafeNormal2D();
			const double ReadyAlong = FVector::DotProduct(ReadyBarrel, ReadyAhead);
			const double ReadyInFront = FVector::DotProduct(ReadyGrip, ReadyAhead);
			if (ReadyAlong > 0.2 && ReadyInFront < WeaponReadyFrontCm)
			{
				ReadyForward = FMath::Max(ReadyForward, (WeaponReadyFrontCm - ReadyInFront) / ReadyAlong);
			}
			ReadyBack = -FMath::Clamp(ReadyForward, 0.0, WeaponReadySlideMax);
		}
		ReadyBack *= 1.0 - MeleePose::EaseInOut(FMath::Clamp(Pawn.AimBlend, 0.0f, 1.0f));
		if (ReadyBack != 0.0)
		{
			Weapon.AddToTranslation(-ReadyBarrel * ReadyBack);
			ReadySlideCm = FMath::Max(ReadySlideCm, static_cast<float>(ReadyBack));
			ReadyForwardCm = FMath::Max(ReadyForwardCm, static_cast<float>(-ReadyBack));
		}
	}
	if (bGun && Hold.hands == 2)
	{
		// The stock never goes through the head (sneed 2026-11-22: "shotgun positioning bad, it goes through head"): a
		// long gun whose sight sits far forward on it (the shotgun's bead rib over the grip) put its butt 20 cm behind the
		// head bone when aimed. Slid forward along its own barrel until the stock, butt to grip, is out of the skull (so the
		// aim line doesn't change), at most 12 cm; the hands follow. The skull is small (7.5 cm round its centre): the
		// cheek rests on the stock, so an 11.5 cm skull slid every aimed rifle 28 cm forward, out of the hands (PC, #437).
		const float BodyScale = Actor.GetBodyScale();
		const FVector Skull = Head + HeadUp * (9.0 * BodyScale);
		const double Clear = 7.5 * BodyScale;
		const FVector Barrel = Weapon.GetRotation().GetAxisX();
		const FVector Butt = Weapon.TransformPosition(Points.Stock * Size);
		const FVector Grip = Weapon.TransformPosition(Points.Main * Size);
		double Slide = 0.0;
		while (Slide < 12.0 && FMath::PointDistToSegment(Skull, Butt + Barrel * Slide, Grip + Barrel * Slide) < Clear)
		{
			Slide += 0.25;  // fine steps: whole centimetres made the aimed gun tick back and forth as the head bobbed
		}
		const double SkullSlide = Slide;
		// Aimed, the butt sits in the shoulder, never out behind it (sneed 2026-11-22, PC round 1: the shotgun's and the
		// bolt-action's stocks ran 20 cm back past the cheek and the shoulder, through the side of the head; the assault
		// rifle's short stock already ended at the shoulder). Along the barrel, the butt goes no further back than 7 cm
		// behind the right shoulder joint; at most 25 cm in all.
		if (Pawn.AimBlend > 0.0f && Mesh->GetBoneIndex(TEXT("upperarm_r")) != INDEX_NONE)
		{
			const FVector Shoulder = ShoulderR;
			const double Behind = -FVector::DotProduct(Butt + Barrel * Slide - Shoulder, Barrel) - 7.0 * BodyScale;
			if (Behind > 0.0)
			{
				Slide = FMath::Min(25.0, Slide + Behind * MeleePose::EaseInOut(FMath::Clamp(Pawn.AimBlend, 0.0f, 1.0f)));
			}
			// ...but not so far that the off hand can't reach its grip (PC round 2: the shotgun's pump hand fell 26 cm
			// short): back again as far as needed, never into the skull.
			if (Points.bOff && Mesh->GetBoneIndex(TEXT("upperarm_l")) != INDEX_NONE)
			{
				const FVector ShoulderL = Mesh->GetSocketLocation(TEXT("upperarm_l"));
				const double ArmReach = 0.97 * (FVector::Dist(ShoulderL, Mesh->GetSocketLocation(TEXT("lowerarm_l"))) +
					FVector::Dist(Mesh->GetSocketLocation(TEXT("lowerarm_l")), Mesh->GetSocketLocation(TEXT("hand_l"))));
				const FVector Off = Weapon.TransformPosition(Points.Off * Size);
				for (int32 Pass = 0; Pass < 3 && Slide > SkullSlide; ++Pass)
				{
					const double Short = FVector::Dist(Off + Barrel * Slide, ShoulderL) - ArmReach;
					if (Short <= 0.5)
					{
						break;
					}
					Slide = FMath::Max(SkullSlide, Slide - Short);
				}
			}
		}
		if (Slide > 0.0)
		{
			Weapon.AddToTranslation(Barrel * Slide);
			StockSlideCm = static_cast<float>(FMath::Max(static_cast<double>(StockSlideCm), Slide));
		}
	}
	float LoadLetGo = 1.0f;
	if (bGun && Points.bOff && !bReloadRide && Pawn.Reload.bOn && !Pawn.Reload.bCycle && Pawn.Reload.Places.Num() > 0 &&
		Mesh->GetBoneIndex(TEXT("upperarm_l")) != INDEX_NONE && Mesh->GetBoneIndex(TEXT("lowerarm_l")) != INDEX_NONE && Mesh->GetBoneIndex(TEXT("hand_l")) != INDEX_NONE)
	{
		// Held at its place through a reload, the gun is drawn back along its own barrel as far as brings every place the other
		// hand goes to within its reach, for the whole of the reload, in and out over its first and last third of a second. The
		// shoulder gives the last cm or two.
		const FVector LoadShoulder = Mesh->GetSocketLocation(TEXT("upperarm_l"));
		const FVector LoadElbow = Mesh->GetSocketLocation(TEXT("lowerarm_l"));
		const double LoadReach = 0.97 * (FVector::Dist(LoadShoulder, LoadElbow) + FVector::Dist(LoadElbow, Mesh->GetSocketLocation(TEXT("hand_l")))) +
			WeaponLoadLeanCm * Actor.GetBodyScale();
		const FVector LoadBarrel = Weapon.GetRotation().GetAxisX();
		// Places further off than any two-armed hold spans (a tube's cover swung away behind) are not reached for.
		TArray<FVector> LoadPlaces;
		for (const FVector& LoadPlace : Pawn.Reload.Places)
		{
			if (FVector::Dist(LoadPlace, Points.Main) < WeaponLoadSpanCm)
			{
				LoadPlaces.Add(LoadPlace * Size);
			}
		}
		// Back along the barrel first.
		double Least = 0.0;
		double Most = WeaponLoadPullMax;
		for (const FVector& LoadPlace : LoadPlaces)
		{
			// |Rel - s * LoadBarrel| <= LoadReach: between the two roots, or as near as sliding gets.
			const FVector Rel = Weapon.TransformPosition(LoadPlace) - LoadShoulder;
			const double Along = FVector::DotProduct(Rel, LoadBarrel);
			const double Root = FMath::Sqrt(FMath::Max(0.0, Along * Along - Rel.SizeSquared() + LoadReach * LoadReach));
			Least = FMath::Max(Least, Along - Root);
			Most = FMath::Min(Most, Along + Root);
		}
		FVector LoadShift = LoadBarrel * -FMath::Clamp(Least <= Most ? FMath::Clamp(0.0, Least, Most) : (Least + Most) * 0.5, 0.0, WeaponLoadPullMax);
		// Then what is still missing, straight towards the loading shoulder, or away from it where the arm would have to fold up.
		FVector LoadNudge = FVector::ZeroVector;
		for (int32 Pass = 0; Pass < 12; ++Pass)
		{
			for (const FVector& LoadPlace : LoadPlaces)
			{
				const FVector Rel = Weapon.TransformPosition(LoadPlace) + LoadShift + LoadNudge - LoadShoulder;
				const double Dist = Rel.Size();
				LoadNudge += Rel.GetSafeNormal() * (FMath::Clamp(Dist, FMath::Min(WeaponLoadNearCm, LoadReach), LoadReach) - Dist);
			}
		}
		LoadShift += LoadNudge.GetClampedToMaxSize(WeaponLoadNudgeMax);
		// A gun that can't be brought within reach of all its places stays where it is held: moved half way it only drove the
		// arm that carries it through its own tube (the rocket launcher, PC 2026-12-29).
		// So does one whose places all lie close before the grip (a break-open launcher): only the captured motion's turning chest
		// takes them out of reach for a moment, and drawn back for that, the elbow behind it went through the stock.
		bool bFarPlace = false;
		for (const FVector& LoadPlace : LoadPlaces)
		{
			bFarPlace |= FVector::Dist(LoadPlace, Points.Main * Size) > WeaponLoadFarCm * Size;
			if (FVector::Dist(Weapon.TransformPosition(LoadPlace) + LoadShift, LoadShoulder) > LoadReach + 1.0)
			{
				bFarPlace = false;
				break;
			}
		}
		if (!bFarPlace)
		{
			LoadShift = FVector::ZeroVector;
		}
		const float LoadTime = FMath::Max(Pawn.Reload.Time, 0.0f);
		const float LoadEase = FMath::SmoothStep(0.0f, WeaponLoadPullSeconds, LoadTime) *
			(1.0f - FMath::SmoothStep(Pawn.Reload.Seconds - WeaponLoadPullSeconds, Pawn.Reload.Seconds, LoadTime));
		Weapon.AddToTranslation(LoadShift * LoadEase);
		// Whatever even so is past the arm's end is let go of: the hand goes on with the captured motion instead of
		// pointing after it with a straight arm.
		const double LoadPast = FVector::Dist(Weapon.TransformPosition(Points.Off * Size), LoadShoulder) - LoadReach;
		LoadLetGo = 1.0f - static_cast<float>(FMath::SmoothStep(0.0, WeaponLoadLetGoCm, LoadPast));
	}
	if (bGun && GWeaponRecoil.GetValueOnGameThread() > 0.0f)
	{
		// The gun kicks when it fires (sneed 2026-12-03: "the tech shotgun has extreme kick back / recoil when fired,
		// accuracy unaffected but you see it"): drawn only, the shot's direction is the sim's. Back along the barrel into
		// the shoulder, the muzzle up about the grip and a touch aside; the hands are pinned to the gun, so the arms and
		// shoulders take it too. How hard from the gun's first recoil kick (recoilKicks: a pistol about 1, rifles 2 to 4,
		// the tech shotgun 7). Each shot is an impulse into a damped spring, braced against under sustained fire
		// (colony::GunRecoilState; sneed 2026-12-08: the minigun "just flicks up and down rapidly rather than being more
		// realistic with resisted moving as it fires ... when you stop it naturally moves back").
		const UWorld* KickWorld = GetWorld();
		const float KickNow = KickWorld ? KickWorld->GetTimeSeconds() : 0.0f;
		const uint32 KickSeed = static_cast<uint32>(entt::to_integral(View.id)) * 2654435761u ^ View.weapon.value;
		if (Pawn.RecoilSteppedAt < 0.0f || KickNow - Pawn.RecoilSteppedAt > 0.25f)
		{
			// Not drawn a while (holstered, off screen): start still, without the shots fired meanwhile.
			Pawn.Recoil = colony::GunRecoilState();
			Pawn.RecoilShots = 0;
			Pawn.RecoilSteppedAt = KickNow;
		}
		const float KickDt = FMath::Clamp(KickNow - Pawn.RecoilSteppedAt, 0.0f, 0.1f);
		if (KickDt > 0.0f || Pawn.RecoilShots > 0)
		{
			colony::stepGunRecoil(Pawn.Recoil, KickDt, Pawn.RecoilShots, KickSeed);
			RecoilKicksDrawn += Pawn.RecoilShots;
			Pawn.RecoilShots = 0;
		}
		Pawn.RecoilSteppedAt = KickNow;
		const USimSubsystem* KickBridge = BridgeSource.Get();
		if (KickBridge && KickBridge->GetDefs() && View.weapon.valid())
		{
			const double KickUp = KickBridge->GetDefs()->get(View.weapon).number("recoilKicks.0.up", 0.0);
			const float KickScale = static_cast<float>(FMath::Clamp(KickUp / 7.0, 0.12, 1.0));
			const colony::GunRecoilPose Kick = colony::gunRecoilPose(Pawn.Recoil, KickUp > 0.0 ? static_cast<float>(WeaponRecoilRiseDeg) * KickScale : 0.0f,
				static_cast<float>(WeaponRecoilBackCm) * KickScale, static_cast<float>(WeaponRecoilYawDeg) * KickScale, KickSeed);
			const double KickStrength = GWeaponRecoil.GetValueOnGameThread();
			if (FMath::Abs(Kick.riseDeg) + FMath::Abs(Kick.yawDeg) + Kick.backCm > 0.001f)
			{
				const FVector KickBarrel = Weapon.GetRotation().GetAxisX();
				const FVector KickSide = Weapon.GetRotation().GetAxisY();
				const FVector KickPivot = Weapon.TransformPosition(Points.Main * Size);
				// Muzzle up (a turn about the gun's own right axis, the way that lifts its front) and aside.
				const FQuat KickTurn = FQuat(KickSide, -FMath::DegreesToRadians(Kick.riseDeg * KickStrength)) *
					FQuat(Actor.GetActorUpVector(), FMath::DegreesToRadians(Kick.yawDeg * KickStrength));
				FTransform Kicked = Weapon;
				Kicked.SetRotation((KickTurn * Weapon.GetRotation()).GetNormalized());
				Kicked.SetLocation(KickPivot + KickTurn.RotateVector(Weapon.GetLocation() - KickPivot) - KickBarrel * (Kick.backCm * KickStrength));
				Weapon = Kicked;
			}
		}
	}
	if (Pawn.SwingBlend > 0.0f)
	{
		// The procedural swing's weapon pose (the old drawing's, which swings the weapon round the body), with the
		// main grip where that pose put the hand.
		FVector SwingLocation;
		FRotator SwingRotation;
		Actor.GetMeleeWeaponPose(SwingLocation, SwingRotation);
		FTransform ActorFrame = Actor.GetActorTransform();
		ActorFrame.SetScale3D(FVector::OneVector);
		const FTransform SwingWeapon = FTransform(SwingRotation, SwingLocation * BodyPlace) * ActorFrame;
		Weapon = Blend(Weapon, SwingWeapon, Pawn.SwingBlend);
	}

	FTransform NeckWorld = FTransform::Identity;
	if (Mesh->GetBoneIndex(TEXT("neck_01")) != INDEX_NONE)
	{
		NeckWorld = Mesh->GetSocketTransform(TEXT("neck_01"), RTS_World);
		NeckWorld.SetScale3D(FVector::OneVector);
		if (!Actor.IsInMotionClip() && Pawn.ClipRide <= 0.0f)
		{
			Pawn.WeaponInNeck = Weapon.GetRelativeTransform(NeckWorld);
			Pawn.WeaponInNeck.SetScale3D(FVector::OneVector);
			Pawn.bWeaponInNeck = true;
		}
		if (Pawn.ClipRide > 0.0f && Pawn.bWeaponInNeck)
		{
			const FTransform Ride = Pawn.bRideFrom ? Blend(Pawn.RideFrom, Pawn.WeaponInNeck, (Pawn.RideSeconds - WeaponReelStay) / WeaponReelHome) : Pawn.WeaponInNeck;
			Weapon = Blend(Weapon, Ride * NeckWorld, Pawn.ClipRide);
		}
	}

	FTransform PinAt = Weapon;
	if (bFinisher && Pawn.FinisherBlend > 0.0f)
	{
		PinAt = Blend(Weapon, FinisherPinned, Pawn.FinisherBlend);
		Weapon = Blend(Weapon, FinisherDrawn, Pawn.FinisherBlend);
		++FinisherFrames;
	}

	// While drawing, reach for the moving grip. Leave the hands free until the weapon comes round
	// the side, then close them before it settles. Alpha is already eased by the switch and ready clocks.
	float GripAlpha = Alpha;
	if (Alpha < 1.0f && !bFinisher && !bHandsFree && !bRideClip)
	{
		PinAt = DrawPath.ToHands(Weapon, Alpha);
		GripAlpha = MeleePose::EaseInOut(FMath::Clamp((Alpha - 0.12f) / 0.7f, 0.0f, 1.0f));
	}
	HoldDraw::FPinned Pinned;
	if (!HoldDraw::PinHands(Mesh, Hold, Points, Size, PinAt, Pinned))
	{
		PinFailReason = TEXT("the hands could not be pinned");
		return false;
	}
	// The hand that holds the gun goes to the bolt and back; the gun stays where it is, on the other.
	if (bGun && Pawn.Reload.bOn && Pawn.Reload.Gun && Pawn.Reload.Pose.BoltHand > 0.0f)
	{
		FTransform Gun = PinAt;
		Gun.SetScale3D(FVector(Size));
		const FTransform OffWorld = Pinned.OffInMain * Pinned.MainHand;
		Pinned.MainHand.AddToTranslation(Gun.TransformVector(Pawn.Reload.Pose.BoltAt - Points.Main) * Pawn.Reload.Pose.BoltHand);
		Pinned.WeaponInHand = Gun.GetRelativeTransform(Pinned.MainHand);
		Pinned.OffInMain = OffWorld.GetRelativeTransform(Pinned.MainHand);
	}
	// The block's second hand (blockOff) only as far as the block is up.
	const bool bBlockOffGrip = !Hold.hasOff && Hold.hasBlockOff && Points.bOff && !bGun;
	// In a hand that a whole-body motion swings about (blown over by one's own doomsday rocket), the gun can be far out of the
	// other hand's reach: that hand lets go instead of pointing after it, straight as a pole (PC 2026-12-29).
	const float FreeLetGo = bGun && Points.bOff && !bReloadRide && Pawn.HandFree >= 1.0f
		? WeaponOffHandShare(Mesh, (Pinned.OffInMain * Mesh->GetSocketTransform(TEXT("hand_r"))).GetLocation()) : 1.0f;
	const float ReloadHandOn = bGun && Pawn.Reload.bOn && Pawn.Reload.Gun ? Pawn.Reload.Pose.HandOn * LoadLetGo : 1.0f;
	// Release before the rest clip takes the main hand, and reverse the same path on the way back.
	const float RestGrip = !bGun && Hold.rest.set ? 1.0f - MeleePose::EaseInOut(FMath::Min(2.0f * Pawn.RestBlend, 1.0f)) : 1.0f;
	// The far grip comes within reach later than the main one on a back draw.
	const float SupportAlpha = Alpha < 1.0f && !bHandsFree ? MeleePose::EaseInOut(FMath::Clamp((Alpha - 0.4f) / 0.6f, 0.0f, 1.0f)) : GripAlpha;
	const float OffAlpha = SupportAlpha * ReloadHandOn * FreeLetGo * (bBlockOffGrip ? MeleePose::EaseInOut(Pawn.BlockBlend) : RestGrip);
	// Riding a clip, the goals turn with the neck in the very pose the arms are solved in (no frame behind a roll).
	const EMakeHumanGoalSpace GoalSpace = Pawn.ClipRide > 0.0f ? EMakeHumanGoalSpace::AnchorFull : EMakeHumanGoalSpace::Anchor;
	// Carried under the right arm, the left elbow comes in against the body's side, a little back (sneed 2026-12-03:
	// "the left arm (elbow in) a bit more to the left"), until the gun is raised to aim or block.
	FVector OffElbow = FVector::ZeroVector;
	const bool bTuckElbow = bGun && Hold.hands == 2 && Ready->anchor == colony::HoldAnchor::Underarm && Pawn.AimBlend < 1.0f &&
		Pawn.BlockBlend <= 0.0f && Pawn.SwingBlend <= 0.0f && Mesh->GetBoneIndex(TEXT("upperarm_l")) != INDEX_NONE;
	if (bTuckElbow)
	{
		OffElbow = Mesh->GetSocketLocation(TEXT("upperarm_l")) + Facing.RotateVector(FVector(WeaponTuckElbow[0], WeaponTuckElbow[1], WeaponTuckElbow[2]) * BodyPlace);
	}
	HoldDraw::ApplyPinned(Mesh, Hold, Pinned, static_cast<uint8>(GoalSpace), TEXT("neck_01"), GripAlpha * (1.0f - Pawn.HandFree), OffAlpha, Shape,
		bTuckElbow ? &OffElbow : nullptr, 1.0f - MeleePose::EaseInOut(Pawn.AimBlend));
	OutWeaponInHand = Pinned.WeaponInHand;
	OutWeaponWorld = Weapon;
	OutWeaponWorld.SetScale3D(FVector::OneVector);
	return true;
}

namespace
{
	// Finishers (sneed 2026-11-20, docs/design/lock-on.md "Finishers"): where the weapon's point is and which way the
	// weapon points through each one, keyed by the finisher's share of its time. Point: cm from the spot on the body it is
	// driven at, along the attacker's line to it (F), to its right (R) and up (U). Direction: grip to point, (F, R, U).
	// Drawing numbers, ours; the hit key is at the finisher's hitSeconds share (MeleeRules finishers).
	struct FWeaponFinisherKey
	{
		float T;
		FVector Point;
		FVector Dir;
	};
	struct FWeaponFinisherMove
	{
		const TCHAR* Name;
		bool bReverse;      // held point-down under the fist (a knife slammed down, a sword driven in)
		const TCHAR* Bone;  // where on the body on the ground it goes
		float SurfaceCm;    // the spot is this far above that bone (the body's top)
		TArray<FWeaponFinisherKey> Keys;
	};
	const TArray<FWeaponFinisherMove>& WeaponFinisherMoves()
	{
		static const TArray<FWeaponFinisherMove> Moves = {
			// The spear rammed down two-handed into the back (or belly), the shaft slanting back over the shoulder.
			{TEXT("Spear"), false, TEXT("spine_02"), 10.0f,
				{{0.00f, FVector(-5, 0, 30), FVector(0.6, 0, -0.8)}, {0.45f, FVector(-12, 0, 45), FVector(0.55, 0, -0.83)},
					{0.55f, FVector(-12, 0, 48), FVector(0.55, 0, -0.83)}, {0.611f, FVector(2, 0, -14), FVector(0.5, 0, -0.86)},
					{0.78f, FVector(2, 0, -14), FVector(0.5, 0, -0.86)}, {0.92f, FVector(-5, 0, 30), FVector(0.55, 0, -0.83)},
					{1.00f, FVector(-5, 0, 35), FVector(0.6, 0, -0.8)}}},
			// The club raised over the head, cocked back, and smashed down on the head; it bounces off.
			{TEXT("Club"), false, TEXT("head"), 16.0f,
				// On one knee (round 12, 2026-11-21: standing, the floor was out of reach and the body folded onto him), so
				// the raise is lower than a standing one.
				{{0.00f, FVector(-30, 15, 105), FVector(0.5, 0, 0.85)}, {0.25f, FVector(-60, 12, 140), FVector(-0.1, 0, 1)},
					{0.50f, FVector(-85, 8, 140), FVector(-0.6, 0, 0.8)}, {0.56f, FVector(-85, 8, 140), FVector(-0.6, 0, 0.8)},
					{0.59f, FVector(-35, 6, 145), FVector(0.3, 0, 0.95)}, {0.618f, FVector(0, 0, 4), FVector(0.6, 0, -0.8)},
					{0.70f, FVector(0, 0, 6), FVector(0.6, 0, -0.8)}, {0.85f, FVector(-19, 10, 75), FVector(0.6, 0, 0.3)},
					{1.00f, FVector(-30, 15, 105), FVector(0.5, 0, 0.85)}}},
			// The sword raised point-down and driven into the chest, held, pulled out.
			{TEXT("Sword"), true, TEXT("spine_03"), 10.0f,
				{{0.00f, FVector(-25, 12, 20), FVector(0.4, 0, -1)}, {0.20f, FVector(-15, 8, 45), FVector(0.2, 0, -1)},
					{0.50f, FVector(-8, 4, 60), FVector(0.1, 0, -1)}, {0.56f, FVector(-6, 4, 62), FVector(0.1, 0, -1)},
					{0.605f, FVector(0, 0, -15), FVector(0.05, 0, -1)}, {0.76f, FVector(0, 0, -15), FVector(0.05, 0, -1)},
					{0.90f, FVector(-8, 4, 35), FVector(0.15, 0, -1)}, {1.00f, FVector(-20, 10, 25), FVector(0.35, 0, -1)}}},
			// The knife raised high in a fist and slammed straight down, like into a table; held, pulled out.
			{TEXT("Knife"), true, TEXT("spine_03"), 10.0f,
				{{0.00f, FVector(-30, 12, 35), FVector(0.2, 0, -1)}, {0.18f, FVector(-25, 10, 55), FVector(0.25, 0, -1)},
					{0.50f, FVector(-22, 8, 78), FVector(0.3, 0, -1)}, {0.56f, FVector(-20, 8, 80), FVector(0.3, 0, -1)},
					{0.625f, FVector(0, 0, -6), FVector(0.1, 0, -1)}, {0.74f, FVector(0, 0, -6), FVector(0.1, 0, -1)},
					{0.90f, FVector(-12, 6, 30), FVector(0.2, 0, -1)}, {1.00f, FVector(-20, 10, 40), FVector(0.2, 0, -1)}}},
		};
		return Moves;
	}

	// The point at T: a smooth curve through the keys (Hermite, tangents from the neighbours; none at a held key, so a
	// hold holds), the direction eased between keys.
	void WeaponFinisherAt(const FWeaponFinisherMove& Move, float T, FVector& OutPoint, FVector& OutDir)
	{
		const TArray<FWeaponFinisherKey>& K = Move.Keys;
		int32 I = 0;
		while (I + 2 < K.Num() && T > K[I + 1].T)
		{
			++I;
		}
		const FWeaponFinisherKey& A = K[I];
		const FWeaponFinisherKey& B = K[I + 1];
		const float Span = FMath::Max(0.001f, B.T - A.T);
		const float S = FMath::Clamp((T - A.T) / Span, 0.0f, 1.0f);
		const auto Tangent = [&](int32 J)
		{
			if (J <= 0 || J >= K.Num() - 1 || K[J].Point.Equals(K[J - 1].Point, 0.5) || K[J].Point.Equals(K[J + 1].Point, 0.5))
			{
				return FVector::ZeroVector;
			}
			return (K[J + 1].Point - K[J - 1].Point) / FMath::Max(0.001f, K[J + 1].T - K[J - 1].T);
		};
		const FVector M0 = Tangent(I) * Span;
		const FVector M1 = Tangent(I + 1) * Span;
		const float S2 = S * S;
		const float S3 = S2 * S;
		OutPoint = A.Point * (2 * S3 - 3 * S2 + 1) + M0 * (S3 - 2 * S2 + S) + B.Point * (-2 * S3 + 3 * S2) + M1 * (S3 - S2);
		const float E = MeleePose::EaseInOut(S);
		OutDir = FMath::Lerp(A.Dir.GetSafeNormal(), B.Dir.GetSafeNormal(), static_cast<double>(E)).GetSafeNormal();
	}
}

bool UWeaponDrawSubsystem::FinisherPose(const ASimPawnActor& Actor, const colony::ThingView& View, const HoldDraw::FPoints& Points, float Size,
										FTransform& OutDrawn, FTransform& OutPinned, float& OutWeight)
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	if (View.meleeFinisher == 0 || View.meleeFinisherTarget == colony::kNoEntity || !Bridge || !Bridge->GetSim())
	{
		if (View.meleeFinisher != 0)
		{
			PinFailReason = TEXT("finisher with no target");
		}
		return false;
	}
	const std::vector<colony::MeleeFinisher>& Finishers = Bridge->GetSim()->melee().rules().finishers;
	const size_t Index = static_cast<size_t>(View.meleeFinisher) - 1;
	if (Index >= Finishers.size() || !Bridge->GetSim()->melee().finisherDrawsWeapon(View.meleeFinisher))
	{
		return false;  // a whole-body clip plays it (sneed 2026-11-22): the weapon follows the hand, nothing drawn by hand
	}
	// An impale (sneed 2026-11-28) plays its whole-body clip and draws the blade along the move's path: the path's own
	// blow (its first key reaching the body) is laid on the clip's, and only the move's bone (the chest) is struck.
	const bool bImpale = Finishers[Index].impale;
	float HitShare = -1.0f;
	if (Bridge->GetSim()->melee().finisherPlaysClip(View.meleeFinisher))
	{
		const colony::MotionClip* FinisherClip = Bridge->GetSim()->combat().motion().clip(Finishers[Index].clip);
		HitShare = FinisherClip && FinisherClip->seconds > 0.0f
			? FMath::Clamp(Bridge->GetSim()->melee().finisherClipHit(View.meleeFinisher) / FinisherClip->seconds, 0.05f, 0.95f) : -1.0f;
	}
	const FString MoveName = UTF8_TO_TCHAR(Finishers[Index].move.c_str());
	const FWeaponFinisherMove* Move = WeaponFinisherMoves().FindByPredicate([&](const FWeaponFinisherMove& M) { return MoveName == M.Name; });
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	const ASimPawnActor* Target = Pawns ? Pawns->FindPawn(View.meleeFinisherTarget) : nullptr;
	const colony::ThingView* TargetView = Bridge->GetCurrentSnapshot().find(View.meleeFinisherTarget);
	if (!Move || (!Target && !TargetView))
	{
		PinFailReason = !Move ? TEXT("finisher move not in the table") : TEXT("finisher target not drawn");
		return false;
	}
	// The spot on the body: its bone as drawn now (lying, crawling or a ragdoll), lifted to the body's top; of the move's
	// bone, the spine's, the hips' and the thighs', the one nearest the attacker's shoulder (a ragdoll lies any way round
	// and slides: the chest may be the far end, and the attacker never slides over to it, round 10 2026-11-21).
	// With no pawn actor (a corpse drawn otherwise), the sim's place of the body, on the ground.
	const USkeletalMeshComponent* TargetMesh = Target ? HoldDraw::VisibleMesh(*Target) : nullptr;
	const float TargetScale = Target ? Target->GetBodyScale() : 1.0f;
	FVector Spot = Target ? Target->GetActorLocation() + FVector(0.0, 0.0, 20.0)
						  : Bridge->SimToWorld(TargetView->x, TargetView->y, TargetView->level) + FVector(0.0, 0.0, 20.0);
	if (TargetMesh)
	{
		const USkeletalMeshComponent* OwnMesh = HoldDraw::VisibleMesh(Actor);
		const FVector From = OwnMesh && OwnMesh->GetBoneIndex(TEXT("upperarm_r")) != INDEX_NONE ? OwnMesh->GetSocketLocation(TEXT("upperarm_r"))
																								: Actor.GetActorLocation();
		const FName Own(Move->Bone);
		double Best = TNumericLimits<double>::Max();
		for (const FName Bone : {Own, FName(TEXT("spine_03")), FName(TEXT("spine_02")), FName(TEXT("spine_01")), FName(TEXT("pelvis")),
				 FName(TEXT("thigh_l")), FName(TEXT("thigh_r"))})
		{
			if (TargetMesh->GetBoneIndex(Bone) == INDEX_NONE)
			{
				continue;
			}
			const FVector At = TargetMesh->GetSocketLocation(Bone);
			// The move's own bone wins unless another is 15 cm nearer; an impale strikes only its own (the chest's centre).
			if (bImpale && Bone != Own)
			{
				continue;
			}
			const double Distance = FVector::Dist(At, From) + (Bone == Own ? -15.0 : 0.0);
			if (Distance < Best)
			{
				Best = Distance;
				Spot = At;
			}
		}
	}
	// Never above the body's middle: a downed body still getting up, kneeling or crawling is struck low, where the
	// attacker's arms reach (a standing one put the spot 1.3 m up and the weapon off the hands).
	if (Target)
	{
		Spot.Z = FMath::Min(Spot.Z, Target->GetActorLocation().Z);
	}
	Spot.Z += Move->SurfaceCm * TargetScale;
	FVector F = (Spot - Actor.GetActorLocation()).GetSafeNormal2D();
	if (F.IsNearlyZero())
	{
		F = Actor.GetActorForwardVector().GetSafeNormal2D();
	}
	const FVector U = FVector::UpVector;
	const FVector R = FVector::CrossProduct(U, F);
	float T = FMath::Clamp(View.meleeFinisherT, 0.0f, 1.0f);
	if (HitShare > 0.0f)
	{
		// The path's blow key (the first that puts the point into the body) lands when the clip's blow does.
		float PathHit = 0.6f;
		for (const FWeaponFinisherKey& Key : Move->Keys)
		{
			if (Key.Point.Z < 0.0f)
			{
				PathHit = Key.T;
				break;
			}
		}
		T = T < HitShare ? T / HitShare * PathHit : PathHit + (T - HitShare) / FMath::Max(0.05f, 1.0f - HitShare) * (1.0f - PathHit);
	}
	FVector Point;
	FVector Dir;
	WeaponFinisherAt(*Move, T, Point, Dir);
	const FVector PointWorld = Spot + F * Point.X + R * Point.Y + U * Point.Z;
	const FVector DirWorld = (F * Dir.X + R * Dir.Y + U * Dir.Z).GetSafeNormal();
	const FQuat Drawn = FRotationMatrix::MakeFromXZ(DirWorld, F).ToQuat();
	OutDrawn = FTransform(Drawn, PointWorld - Drawn.RotateVector(Points.Tip * Size));
	OutPinned = OutDrawn;
	if (Move->bReverse)
	{
		// The hands close on the weapon as if its blade stood up out of the thumb side; drawn, it comes out under the
		// little finger, point down: the same grip turned half round about the fingers' line.
		const FQuat Up = FRotationMatrix::MakeFromXZ(-DirWorld, F).ToQuat();
		const FVector Grip = OutDrawn.TransformPosition(Points.Main * Size);
		OutPinned = FTransform(Up, Grip - Up.RotateVector(Points.Main * Size));
	}
	// Within the arms' reach: where the body (its ragdoll slid, a long blade, a standing attacker over a low body) puts
	// the grip beyond what the arm can reach from the shoulder, the weapon comes back along that line until the hand
	// holds it, and strikes short of the body instead of hanging off the hands.
	if (const USkeletalMeshComponent* Mesh = HoldDraw::VisibleMesh(Actor); Mesh && Mesh->GetBoneIndex(TEXT("upperarm_r")) != INDEX_NONE &&
		Mesh->GetBoneIndex(TEXT("lowerarm_r")) != INDEX_NONE && Mesh->GetBoneIndex(TEXT("hand_r")) != INDEX_NONE)
	{
		const FVector Shoulder = Mesh->GetSocketLocation(TEXT("upperarm_r"));
		const double Arm = FVector::Dist(Mesh->GetSocketLocation(TEXT("upperarm_r")), Mesh->GetSocketLocation(TEXT("lowerarm_r"))) +
			FVector::Dist(Mesh->GetSocketLocation(TEXT("lowerarm_r")), Mesh->GetSocketLocation(TEXT("hand_r")));
		const double Reach = Arm * 0.97;  // nearly straight: a finisher reaches all the way down
		// First the weapon tips back about its point toward the shoulder (up to 50 degrees), so the point stays on the
		// body and the grip comes into the hands (a longsword's grip a metre above the body, round 12 2026-11-21).
		{
			const FVector TipNow = OutDrawn.TransformPosition(Points.Tip * Size);
			const FVector GripNow = OutPinned.TransformPosition(Points.Main * Size);
			const FVector FromTip = GripNow - TipNow;
			const FVector ToShoulder = (Shoulder - TipNow).GetSafeNormal();
			if (Arm > 10.0 && FVector::Dist(GripNow, Shoulder) > Reach && !FromTip.IsNearlyZero() && !ToShoulder.IsNearlyZero())
			{
				const FQuat Full = FQuat::FindBetweenNormals(FromTip.GetSafeNormal(), ToShoulder);
				const double FullDegrees = FMath::RadiansToDegrees(Full.GetAngle());
				FQuat Tilt = FQuat::Identity;
				for (double Degrees = 5.0; Degrees <= FMath::Min(50.0, FullDegrees) + 0.01; Degrees += 5.0)
				{
					Tilt = FQuat::Slerp(FQuat::Identity, Full, static_cast<float>(Degrees / FMath::Max(FullDegrees, 1.0)));
					if (FVector::Dist(TipNow + Tilt.RotateVector(FromTip), Shoulder) <= Reach)
					{
						break;
					}
				}
				const FTransform AboutTip = FTransform(-TipNow) * FTransform(Tilt) * FTransform(TipNow);
				OutDrawn = OutDrawn * AboutTip;
				OutPinned = OutPinned * AboutTip;
			}
		}
		const FVector Grip = OutPinned.TransformPosition(Points.Main * Size);
		const FVector Out = Grip - Shoulder;
		if (Arm > 10.0 && Out.Size() > Reach)
		{
			const FVector Back = Out.GetSafeNormal() * (Out.Size() - Reach);
			OutDrawn.AddToTranslation(-Back);
			OutPinned.AddToTranslation(-Back);
			FinisherShort = static_cast<float>(Back.Size());
		}
		else
		{
			FinisherShort = 0.0f;
		}
		// How far ahead of the shoulder the grip wants to be: bending further over only helps while it is ahead.
		FinisherAhead = static_cast<float>(FVector::DotProduct(Out, Actor.GetActorForwardVector().GetSafeNormal2D()));
	}
	// In over the first seventh, out over the last.
	OutWeight = MeleePose::EaseInOut(FMath::Clamp(T / 0.14f, 0.0f, 1.0f)) * (1.0f - MeleePose::EaseInOut(FMath::Clamp((T - 0.86f) / 0.14f, 0.0f, 1.0f)));
	FinisherTip = OutDrawn.TransformPosition(Points.Tip * Size);
	FinisherGoal = Spot;
	return true;
}

// The upper body's stance for what is in the hands (docs/design/weapon-hold.md): the hold style's stance clip while
// ready, its aim clip while a gun is on a target, its block clip while blocking (the shield's with a shield on the arm),
// its reload while reloading; none while working, lying, swimming or carrying.
void UWeaponDrawSubsystem::UpdateStance(ASimPawnActor& Actor, const colony::ThingView& View, FPawnWeapons& Pawn, bool bShow, bool bControlled)
{
	USimPawnAnimInstance* Anim = Actor.GetAnim();
	const USimSubsystem* Bridge = BridgeSource.Get();
	if (!Anim || !Bridge || !Bridge->GetDefs())
	{
		return;
	}
	const colony::DefDatabase& Defs = *Bridge->GetDefs();
	UAnimSequence* Clip = nullptr;
	float Weight = 0.0f;
	float HoldAt = -1.0f;
	float ReloadAt = -1.0f;
	float Upright = -1.0f;
	colony::WeaponHold Hold;
	if (bShow && GWeaponStances.GetValueOnGameThread() != 0 && !Actor.IsJumping() && View.climbing == 0 && (!RideDraw::Rides(View) || RideDraw::HasGunUp(*GetWorld(), *Bridge, View)) && HoldOf(Defs, View.weapon, Hold))
	{
		const bool bShieldArm = HasShieldOnArm(View);
		const bool bGun = IsGun(View.weapon);
		bool bAiming = bGun && View.fightTarget != colony::kNoEntity;
		if (bControlled)
		{
			const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
			bAiming = bGun && Protagonist && Protagonist->GetBody() && Protagonist->GetBody()->GetAimBlend() > 0.3f;
		}
		// A bow is drawn while aimed or while the trigger is held to draw it (docs/design/bows.md).
		if (bGun && Hold.grip == colony::HoldGrip::Bow)
		{
			bAiming = IsBowDrawing(View, bControlled);
		}
		if (View.reloading)
		{
			// The captured reload for this kind of gun, timed to the gun's own (docs/design/reloading.md).
			Clip = Pawn.Reload.bOn ? Pawn.Reload.BodyClip.Get() : nullptr;
			ReloadAt = Clip ? Pawn.Reload.BodyClipTime : -1.0f;
			Clip = Clip ? Clip : HoldDraw::StyleClip(Defs, Hold, "reload", "stance");
		}
		else if (View.blocking || View.shieldUp)
		{
			Clip = bShieldArm ? HoldDraw::StyleClip(Defs, Hold, "shieldBlock", "block") : HoldDraw::StyleClip(Defs, Hold, "block", "blockAlt");
			// Raised once and held there, not looped (the style's `blockHold`, seconds into the clip); let go, the layer's
			// weight fades and the arms come back down by themselves.
			if (Hold.style.valid() && Hold.style.value < Defs.size())
			{
				HoldAt = static_cast<float>(Defs.get(Hold.style).number("blockHold", 0.35));
				// The style's `blockUpright` (degrees forward of the walk's chest): a guard clip that leans back is stood up
				// (sneed 2026-11-25, the fists' block). Not with a shield's clip.
				Upright = bShieldArm ? -1.0f : static_cast<float>(Defs.get(Hold.style).number("blockUpright", -1.0));
			}
			if (!Clip && View.shieldUp)
			{
				colony::WeaponHold Shield;
				if (colony::shieldHoldFor(Defs, View.shield, Shield))
				{
					Clip = HoldDraw::StyleClip(Defs, Shield, "block");
				}
			}
		}
		else if (bAiming)
		{
			Clip = HoldDraw::StyleClip(Defs, Hold, "aim", "stance");
		}
		else if (Pawn.RestBlend > 0.5f && !bShieldArm)
		{
			Clip = HoldDraw::StyleClip(Defs, Hold, "restStance", "stance");  // the main hand alone (sneed 2026-12-01)
		}
		else
		{
			Clip = bShieldArm ? HoldDraw::StyleClip(Defs, Hold, "shieldStance", "stance") : HoldDraw::StyleClip(Defs, Hold, "stance");
		}
		// Fists show a guard only while blocking; the rest only while ready, held up fully once ready.
		Weight = Hold.hands == 0 && !(View.blocking || View.shieldUp) ? 0.0f : MeleePose::EaseInOut(Pawn.Ready);
		if (View.switchSlot < colony::kWeaponSlotCount)
		{
			Weight *= 0.5f;
		}
		if (Actor.GetStanceHeight() < 0.9f && ReloadAt < 0.0f)
		{
			Weight *= 0.6f;  // crouched: the arms only
		}
		// A pila's throw and the draw off the back are the clip's own arms (PC 2026-12-04: the gun stance held the pila
		// level at the hip through the whole wind-up).
		if (IsThrowClip(View))
		{
			Weight = 0.0f;
		}
	}
	// A bow up follows the aim up and down (sneed 2026-12-04: "when I aim up or down the bow and my body holding it should
	// too, like any ranged weapon ... seamless, not jarring"): the whole upper body leans about the waist to the line from
	// the shoulders to what the crosshair is on (an AI: its target's chest), eased in and out with the bow.
	{
		const bool bBowUp = BowStanceUp(Actor, View, Hold, bControlled, bShow && Clip != nullptr);
		Pawn.BowUp = FMath::FInterpConstantTo(Pawn.BowUp, bBowUp ? 1.0f : 0.0f, FrameDelta, 4.0f);
		if (bBowUp)
		{
			Pawn.BowPitch = FMath::FInterpTo(Pawn.BowPitch, BowAimPitch(Actor, View, bControlled), bControlled ? Rim3DSlowTime::OwnSeconds(GetWorld(), FrameDelta) : FrameDelta, WeaponBowPitchRate);
		}
	}
	Anim->SetUpperUpright(Upright);
	Anim->SetUpperStance(Clip, Clip ? Weight : 0.0f, 0.2f, HoldAt >= 0.0f ? 3.5f : 5.0f, HoldAt);
	Anim->SetUpperTime(ReloadAt);
	Pawn.Notes.bStance = true;
	Pawn.Notes.Stance = Clip ? Clip->GetFName() : FName();
	Pawn.Notes.StanceWant = Weight;
	Pawn.Notes.StanceShown = Anim->GetUpperStance() ? Anim->GetUpperStance()->GetFName() : FName();
	Pawn.Notes.StanceWeight = Anim->GetUpperWeight();
	// A body on the back: bent forward under it (docs/design/weapon-hold.md, "Carrying a body").
	// Deep over the lift and the lay, a steady lean between (pawn-carry.md).
	// In the arms before the chest instead, nobody leans under it.
	float Bend = Actor.GetHarpy().bOn || View.carryFront ? 0.0f : UBodyCarrySubsystem::CarrierBend(View);
	if (View.carryingPawn != colony::kNoEntity && View.motion >= 0 && Actor.GetMotionTrack().atMain())
	{
		// The captured lift bends the body itself: only the lean under the weight goes on top, more the higher the load is.
		const float Up = View.carryPhase == 1 ? View.carryShare : 1.0f - View.carryShare;
		Bend *= FMath::SmoothStep(0.55f, 1.0f, Up);
	}
	// Through a finisher: bent over the body on the ground, most at the blow (sneed 2026-11-20).
	const std::vector<colony::MeleeFinisher>& Finishers = Bridge->GetSim() ? Bridge->GetSim()->melee().rules().finishers : std::vector<colony::MeleeFinisher>{};
	if (View.meleeFinisher != 0 && static_cast<size_t>(View.meleeFinisher) <= Finishers.size() && !View.downed && Bridge->GetSim() &&
		Bridge->GetSim()->melee().finisherPlaysClip(View.meleeFinisher) && Bridge->GetSim()->melee().finisherDrawsWeapon(View.meleeFinisher))
	{
		// An impale's clip bends the body itself; only the reach's own bend over the chest goes on top.
		const float T = View.meleeFinisherT;
		const float In = MeleePose::EaseInOut(FMath::Clamp(T / 0.2f, 0.0f, 1.0f)) * (1.0f - MeleePose::EaseInOut(FMath::Clamp((T - 0.86f) / 0.14f, 0.0f, 1.0f)));
		Bend = FMath::Max(Bend, Pawn.FinisherReachBend * In);
	}
	else if (View.meleeFinisher != 0 && static_cast<size_t>(View.meleeFinisher) <= Finishers.size() && !View.downed &&
		!(Bridge->GetSim() && Bridge->GetSim()->melee().finisherPlaysClip(View.meleeFinisher)))
	{
		const colony::MeleeFinisher& F = Finishers[static_cast<size_t>(View.meleeFinisher) - 1];
		const float T = View.meleeFinisherT;
		const float Hit = F.hitSeconds / FMath::Max(0.1f, F.seconds);
		const float In = MeleePose::EaseInOut(FMath::Clamp(T / 0.2f, 0.0f, 1.0f)) * (1.0f - MeleePose::EaseInOut(FMath::Clamp((T - 0.86f) / 0.14f, 0.0f, 1.0f)));
		const float AtBlow = 1.0f - FMath::Clamp(FMath::Abs(T - Hit) / 0.12f, 0.0f, 1.0f);
		Bend = FMath::Max(Bend, F.bend * In * (0.75f + 0.35f * AtBlow) + Pawn.FinisherReachBend * In);
	}
	// A bow up: leaning back to shoot up, forward to shoot down (forward is a positive bend).
	if (Pawn.BowUp > 0.0f)
	{
		Bend += -Pawn.BowPitch * MeleePose::EaseInOut(Pawn.BowUp);
	}
	// Kissing: leaning in to meet the partner's height (docs/design/lovin.md "Kisses").
	if (FMath::Abs(Actor.GetKissBend()) > 0.05f)
	{
		Bend = FMath::Abs(Bend) > 0.05f ? FMath::Max(Bend, Actor.GetKissBend()) : Actor.GetKissBend();
	}
	Anim->SetSpineBend(Bend);
}

bool UWeaponDrawSubsystem::BowStanceUp(const ASimPawnActor& Actor, const colony::ThingView& View, const colony::WeaponHold& Hold, bool bControlled, bool bStance) const
{
	return bStance && Hold.grip == colony::HoldGrip::Bow && IsGun(View.weapon) && !View.reloading && !Actor.IsInWholeBodyClip() && IsBowDrawing(View, bControlled);
}

float UWeaponDrawSubsystem::BowAimPitch(const ASimPawnActor& Actor, const colony::ThingView& View, bool bControlled) const
{
	const USkeletalMeshComponent* Mesh = HoldDraw::VisibleMesh(Actor);
	if (!Mesh || Mesh->GetBoneIndex(TEXT("upperarm_l")) == INDEX_NONE || Mesh->GetBoneIndex(TEXT("upperarm_r")) == INDEX_NONE)
	{
		return 0.0f;
	}
	// From between the shoulders, with the bend this frame taken back out, so the lean doesn't chase itself.
	const FVector Shoulders = (Mesh->GetSocketLocation(TEXT("upperarm_l")) + Mesh->GetSocketLocation(TEXT("upperarm_r"))) * 0.5;
	FVector To = FVector::ZeroVector;
	bool bTo = false;
	if (bControlled)
	{
		const UFightSubsystem* Fight = GetWorld()->GetSubsystem<UFightSubsystem>();
		bTo = Fight && Fight->ComputeAimPoint(To);
	}
	else if (View.fightTarget != colony::kNoEntity)
	{
		const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
		if (const ASimPawnActor* Target = Pawns ? Pawns->FindPawn(View.fightTarget) : nullptr)
		{
			To = Target->GetActorLocation() + FVector(0.0, 0.0, 120.0 * Target->GetBodyScale());
			bTo = true;
		}
	}
	if (!bTo)
	{
		return 0.0f;
	}
	// The shoulders' height without this frame's lean: the waist (pelvis) stays put, the chest swings about it.
	FVector From = Shoulders;
	if (Mesh->GetBoneIndex(TEXT("spine_01")) != INDEX_NONE)
	{
		const FVector Waist = Mesh->GetSocketLocation(TEXT("spine_01"));
		const double Up = FVector::Dist(Waist, Shoulders);
		From = FVector(Waist.X, Waist.Y, Waist.Z + Up);
	}
	const FVector D = To - From;
	if (D.Size2D() < 30.0)
	{
		return 0.0f;
	}
	return FMath::Clamp(static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(D.Z, D.Size2D()))), WeaponBowPitchDownMost, WeaponBowPitchUpMost);
}

void UWeaponDrawSubsystem::UpdateShield(ASimPawnActor& Actor, const colony::ThingView& View, FPawnWeapons& Pawn, bool bShow, float Size,
										const colony::GearUse& Use, const WeaponHolster::FBody* Body)
{
	if (!View.shield.valid())
	{
		if (Pawn.Shield.IsValid())
		{
			Pawn.Shield->DestroyComponent();
		}
		Pawn.Shield = nullptr;
		Pawn.ShieldKey = 0;
		Pawn.ShieldSlung = 0.0f;
		return;
	}
	const colony::ShieldPlace Where = colony::shieldPlaceFor(Use);
	const float SlungWant = Where == colony::ShieldPlace::Back ? 1.0f : 0.0f;
	const uint64 Key = (static_cast<uint64>(View.shield.value) << 32) | static_cast<uint64>(View.shieldStuff.value);
	if (!Pawn.Shield.IsValid() || Pawn.ShieldKey != Key)
	{
		if (Pawn.Shield.IsValid())
		{
			Pawn.Shield->DestroyComponent();
		}
		Pawn.Shield = nullptr;
		UStaticMesh* Mesh = ShieldMesh(View.shield, View.shieldStuff);
		if (!Mesh)
		{
			return;
		}
		Pawn.Shield = MakeComponent(Actor, Mesh);
		Pawn.ShieldKey = Key;
		// A new shield starts where it should be, not swinging in from the arm.
		Pawn.ShieldRaise = View.shieldUp ? 1.0f : 0.0f;
		Pawn.ShieldSlung = SlungWant;
	}
	Pawn.ShieldRaise = FMath::FInterpConstantTo(Pawn.ShieldRaise, View.shieldUp ? 1.0f : 0.0f, FrameDelta, WeaponShieldRaiseRate);
	UStaticMeshComponent* Shield = Pawn.Shield.Get();
	if (Where == colony::ShieldPlace::Hidden || !Shield->IsVisible())
	{
		Pawn.ShieldSlung = SlungWant;  // it shows again where it belongs, not on its way there
	}
	Pawn.ShieldSlung = FMath::FInterpConstantTo(Pawn.ShieldSlung, SlungWant, FrameDelta, WeaponShieldSlingRate);

	// Strapped to the forearm with its bar in the fist (docs/design/weapon-hold.md), so it goes wherever the arm goes: the
	// block clip lifts the arm, and the shield with it. On the back it lies against the measured body. Never anywhere else:
	// a body without the bones for its place shows no shield.
	USkeletalMeshComponent* Mesh = HoldDraw::VisibleMesh(Actor);
	const float Slung = MeleePose::EaseInOut(Pawn.ShieldSlung);
	FTransform OnArm;
	const bool bArm = Mesh && Slung < 1.0f && HoldDraw::ShieldOnArm(Mesh, Shield->GetStaticMesh(), Size, WeaponShieldSleeveCm, OnArm);
	const bool bBack = Mesh && Body && Slung > 0.0f;
	if (!bShow || Where == colony::ShieldPlace::Hidden || (!bArm && !bBack))
	{
		Shield->SetVisibility(false);
		return;
	}
	FTransform World = OnArm;
	if (bBack)
	{
		World = WeaponHolster::PlaceShield(*Body, HoldDraw::ShieldFitFor(Shield->GetStaticMesh()), Size);
		if (bArm)
		{
			World.SetLocation(FMath::Lerp(OnArm.GetLocation(), World.GetLocation(), static_cast<double>(Slung)));
			World.SetRotation(FQuat::Slerp(OnArm.GetRotation(), World.GetRotation(), Slung));
			World.SetScale3D(OnArm.GetScale3D());
		}
	}
	const FName Socket = Slung >= 0.5f ? WeaponHolster::RideBone(WeaponHolster::EPlace::Back) : FName(TEXT("lowerarm_l"));
	if (Shield->GetAttachParent() != Mesh || Shield->GetAttachSocketName() != Socket)
	{
		Shield->AttachToComponent(Mesh, FAttachmentTransformRules::KeepWorldTransform, Socket);
	}
	Shield->SetWorldTransform(World);
	Shield->SetVisibility(true);
	if (Slung <= 0.0f)
	{
		// This was the last pose's arm: put on the fist again once this frame's bones are final (OnHandsFinal).
		Pawn.FinalShieldFrame = GFrameCounter;
		Pawn.FinalShieldSize = Size;
		HookFinalBones(Mesh, View.id);
	}
}

bool UWeaponDrawSubsystem::HasWings(const colony::DefDatabase& Defs, colony::DefId Lineage)
{
	if (!Lineage.valid())
	{
		return false;
	}
	if (const bool* Known = WingedLineages.Find(Lineage.value))
	{
		return *Known;
	}
	return WingedLineages.Add(Lineage.value, colony::lineageHasWings(Defs, Defs.get(Lineage)));
}

void UWeaponDrawSubsystem::HookFinalBones(USkeletalMeshComponent* Mesh, colony::Entity Pawn)
{
	if (!FinalMeshes.Contains(Mesh))
	{
		Mesh->RegisterOnBoneTransformsFinalizedDelegate(FOnBoneTransformsFinalizedMultiCast::FDelegate::CreateUObject(
			this, &UWeaponDrawSubsystem::OnHandsFinal, TWeakObjectPtr<USkeletalMeshComponent>(Mesh)));
	}
	FinalMeshes.Add(Mesh, entt::to_integral(Pawn));
}

// ---------------------------------------------------------------------------
// What is on screen, for the HUD and the tests.

bool UWeaponDrawSubsystem::GetHolster(colony::Entity Pawn, int32 Slot, FTransform& OutWorld, int32& OutPlace) const
{
	const FPawnWeapons* Found = Weapons.Find(entt::to_integral(Pawn));
	if (!Found || Slot < 0 || Slot >= GWeaponDisplaySlots || !Found->Slots[Slot].bBoneHolster)
	{
		return false;
	}
	OutWorld = Found->Slots[Slot].HolsterWorld;
	OutPlace = Found->Slots[Slot].HolsterPlace;
	return true;
}

UStaticMeshComponent* UWeaponDrawSubsystem::GetSlotComponent(colony::Entity Pawn, int32 Slot) const
{
	const FPawnWeapons* Found = Weapons.Find(entt::to_integral(Pawn));
	if (!Found || Slot < 0 || Slot >= GWeaponDisplaySlots)
	{
		return nullptr;
	}
	return Found->Slots[Slot].Component.IsValid() ? Found->Slots[Slot].Component.Get() : nullptr;
}

UStaticMeshComponent* UWeaponDrawSubsystem::GetHandsComponent(colony::Entity Pawn) const
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	const colony::ThingView* View = Bridge ? Bridge->GetCurrentSnapshot().find(Pawn) : nullptr;
	if (!View || !View->weapon.valid())
	{
		return nullptr;
	}
	for (int32 Slot = 0; Slot < GWeaponDisplaySlots; ++Slot)
	{
		if (UStaticMeshComponent* Component = GetSlotComponent(Pawn, Slot))
		{
			const FPawnWeapons* Found = Weapons.Find(entt::to_integral(Pawn));
			if (Found && Found->Slots[Slot].Def == View->weapon)
			{
				return Component;
			}
		}
	}
	return nullptr;
}

void UWeaponDrawSubsystem::OnHandsFinal(TWeakObjectPtr<USkeletalMeshComponent> Mesh)
{
	const uint32* Key = FinalMeshes.Find(Mesh);
	// The number is its own map's: the one whose gun or shield hangs on this very mesh, here or over the line.
	const auto HoldsHere = [&](TMap<uint32, FPawnWeapons>& Map) -> FPawnWeapons*
	{
		FPawnWeapons* const One = Key && Mesh.IsValid() ? Map.Find(*Key) : nullptr;
		const UStaticMeshComponent* const Held = One && One->FinalGunFrame == GFrameCounter ? One->FinalGun.Get() : nullptr;
		const UStaticMeshComponent* const Worn = One && One->FinalShieldFrame == GFrameCounter ? One->Shield.Get() : nullptr;
		return (Held && Held->GetAttachParent() == Mesh.Get()) || (Worn && Worn->GetAttachParent() == Mesh.Get()) ? One : nullptr;
	};
	FPawnWeapons* Found = HoldsHere(Weapons);
	for (auto It = BeyondWeapons.Maps.CreateIterator(); It && !Found; ++It)
	{
		Found = HoldsHere(It.Value());
	}
	UStaticMeshComponent* Shield = Found && Found->FinalShieldFrame == GFrameCounter ? Found->Shield.Get() : nullptr;
	FTransform OnArm;
	if (Shield && Shield->GetAttachParent() == Mesh.Get() &&
		HoldDraw::ShieldOnArm(Mesh.Get(), Shield->GetStaticMesh(), Found->FinalShieldSize, WeaponShieldSleeveCm, OnArm))
	{
		Shield->SetWorldTransform(OnArm);
	}
	if (Mesh.IsValid() && Mesh.Get() == ViewGun.Mesh.Get())
	{
		PlaceViewHead(*Mesh.Get());
	}
	UStaticMeshComponent* Gun = Found && Found->FinalGunFrame == GFrameCounter ? Found->FinalGun.Get() : nullptr;
	if (!Gun || Gun->GetAttachParent() != Mesh.Get())
	{
		return;
	}
	// On the hand's bone as this pose has it, or at the place the arms were solved to hold it.
	FTransform World = Gun->GetRelativeTransform() * Mesh->GetSocketTransform(Gun->GetAttachSocketName(), RTS_World);
	const UMakeHumanAnimInstance* Anim = Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance());
	FTransform Goal;
	float Reach = 0.0f;
	if (const USceneComponent* Eye = Found->bFinalGunInView ? ViewGun.Arms.View.Get() : nullptr)
	{
		// Where the camera has come to stand this frame, as the arms were put.
		FTransform View = Eye->GetComponentTransform();
		View.SetScale3D(FVector::OneVector);
		const FVector Scale = Gun->GetComponentScale();
		World = ViewGun.GunInView * View;
		World.SetScale3D(Scale);
		Gun->SetWorldTransform(World);
	}
	else if (Found->bFinalGunPlaced && Anim && Anim->GetSolvedAlpha(Found->bFinalGunRight) >= 0.999f && Anim->GetSolvedGoal(Found->bFinalGunRight, Goal, Reach))
	{
		World = Found->FinalGunInGoal * Goal;
		Gun->SetWorldTransform(World);
	}
	Found->FinalGunInMesh = World.GetRelativeTransform(Mesh->GetComponentTransform());
	Found->FinalGunMesh = Mesh;
	Found->FinalGunDrawn = Gun;
}

bool UWeaponDrawSubsystem::GetDrawnGun(colony::Entity Pawn, const UStaticMeshComponent*& OutGun, FTransform& OutWorld) const
{
	const FPawnWeapons* Found = Weapons.Find(entt::to_integral(Pawn));
	// The last pose's: this frame's, or the one before when this frame's pose isn't made yet.
	if (!Found || !Found->FinalGunDrawn.IsValid() || !Found->FinalGunMesh.IsValid() || Found->FinalGunFrame + 1 < GFrameCounter)
	{
		return false;
	}
	OutGun = Found->FinalGunDrawn.Get();
	OutWorld = Found->FinalGunInMesh * Found->FinalGunMesh->GetComponentTransform();
	return true;
}

UStaticMeshComponent* UWeaponDrawSubsystem::GetShieldComponent(colony::Entity Pawn) const
{
	const FPawnWeapons* Found = Weapons.Find(entt::to_integral(Pawn));
	return Found && Found->Shield.IsValid() ? Found->Shield.Get() : nullptr;
}

// The impale (souls-combat.md, sneed 2026-11-28: "make it look like a real impale through the chest"): through a riposte's
// thrust the blade in the hand turns about its grip so its line runs through the victim's chest (spine_03), in over the
// thrust's second half, held while the victim stands on it (criticalHold, impaleHold), out as it is pulled free. The hand
// keeps the clip's place; only the blade's angle changes, eased, never snapped.
FTransform UWeaponDrawSubsystem::ImpaleAim(const colony::ThingView& View, FPawnWeapons& Pawn, const FTransform& Weapon)
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
	float Want = 0.0f;
	FVector Chest = FVector::ZeroVector;
	// The impale, and (sneed 2026-11-28: "make the attacks actually strike the body, even a forward thrusting kneeling
	// strike") every blow at a body on the ground, kneeling or knocked down: a ground stab, a finisher, any swing whose
	// target lies. The blade is turned about the grip so its line runs through the drawn chest as the blow lands.
	const bool bRiposte = View.meleeKind == static_cast<uint8>(colony::SoulsAttack::Riposte);
	// (A finisher that draws the blade itself, the downed impale, has FinisherPose.)
	const bool bOwnFinisher = View.meleeFinisher != 0 && !(Sim && Sim->melee().finisherDrawsWeapon(View.meleeFinisher));
	bool bLowBlow = View.meleeKind == static_cast<uint8>(colony::SoulsAttack::GroundStab) || bOwnFinisher;
	if (!bLowBlow && Bridge && View.meleeTarget != colony::kNoEntity)
	{
		const colony::ThingView* Struck = Bridge->GetCurrentSnapshot().find(View.meleeTarget);
		bLowBlow = Struck && (Struck->downed || Struck->dead || Struck->knockedDown);
	}
	// A strong attack with a ground slam weapon (defs `visual.groundSlam`, the zeushammer) is always the sledgehammer slam,
	// a body lying in front or not (sneed 2026-12-04: "the strong attack ... hasn't changed at all": near any body on
	// the ground it was drawn as a low blow and never slammed).
	const colony::SoulsAttack Kind = static_cast<colony::SoulsAttack>(View.meleeKind);
	// The blunt two-hander's lunge (sneed 2026-12-08, Motion_Lunge_TwoHandBlunt) lands its head on the ground ahead too.
	const bool bSlamKind = Kind == colony::SoulsAttack::Heavy || Kind == colony::SoulsAttack::RunningHeavy ||
						   Kind == colony::SoulsAttack::JumpHeavy || Kind == colony::SoulsAttack::Charged || Kind == colony::SoulsAttack::Thrust;
	const bool bSlamHeavy = Sim && bSlamKind && View.meleeFinisher == 0 && View.weapon.valid() && Bridge->GetDefs() &&
							Bridge->GetDefs()->get(View.weapon).flag("visual.groundSlam", false);
	if (!bSlamHeavy || View.meleePhase == colony::MeleePhase::Ready)
	{
		Pawn.bSlamBurst = false;
	}
	const bool bImpale = !bSlamHeavy && (bRiposte || bLowBlow) && (View.meleePhase != colony::MeleePhase::Ready || bOwnFinisher) &&
		!(View.meleeFinisher != 0 && !bOwnFinisher);
	if (!bImpale)
	{
		Pawn.ImpaleTarget = colony::kNoEntity;
		Pawn.ImpaleChestOf = colony::kNoEntity;
	}
	else if (View.meleeFinisher != 0 && View.meleeFinisherTarget != colony::kNoEntity)
	{
		Pawn.ImpaleTarget = View.meleeFinisherTarget;
	}
	else if (View.meleeTarget != colony::kNoEntity)
	{
		Pawn.ImpaleTarget = View.meleeTarget;
	}
	if (Sim && bImpale && Pawn.ImpaleTarget != colony::kNoEntity && View.motionClip.valid() && !Pawn.PinTip.IsNearlyZero())
	{
		const colony::MotionClip* Clip = Sim->combat().motion().clip(View.motionClip);
		const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
		const ASimPawnActor* Victim = Pawns ? Pawns->FindPawn(Pawn.ImpaleTarget) : nullptr;
		const USkeletalMeshComponent* VictimMesh = Victim ? HoldDraw::VisibleMesh(*Victim) : nullptr;
		// A finisher aimed at a part (MeleeRules `aim`; sneed 2026-12-01: the zeushammer at the downed comes down on the
		// head) turns the weapon onto that part's bone instead of the chest.
		FName AimBone = TEXT("spine_03");
		if (const colony::MeleeFinisher* Aimed = View.meleeFinisher != 0 ? Sim->melee().finisherOf(View.id) : nullptr; Aimed && Aimed->aim == "head")
		{
			AimBone = TEXT("head");
		}
		if (Clip && Clip->hitSeconds > 0.05f && VictimMesh && VictimMesh->GetBoneIndex(AimBone) != INDEX_NONE)
		{
			// Eased after the bone, never aimed at it raw: caught at the start of each blow, then followed at a steady pace,
			// so the blade's line moves only as the body really moves (sneed 2026-11-30: "arm jitters ... it needs to be a
			// set thing that works").
			const FVector Bone = VictimMesh->GetSocketLocation(AimBone);
			if (Pawn.ImpaleChestOf != Pawn.ImpaleTarget || Pawn.ImpaleBlend <= 0.001f || FVector::Dist(Pawn.ImpaleChest, Bone) > 60.0)
			{
				Pawn.ImpaleChest = Bone;
				Pawn.ImpaleChestOf = Pawn.ImpaleTarget;
			}
			else
			{
				Pawn.ImpaleChest = FMath::VInterpTo(Pawn.ImpaleChest, Bone, FrameDelta, 5.0f);
			}
			Chest = Pawn.ImpaleChest;
			const float Hit = Clip->hitSeconds;
			const float T = View.motionTime;
			const float Rate = FMath::Max(0.05f, View.motionRate);
			const colony::SoulsRules& Rules = Sim->melee().souls();
			const float Held = bRiposte ? static_cast<float>(Rules.criticalHoldSteps + Rules.impaleHoldSteps) / static_cast<float>(colony::kStepsPerRealSecondAt1x) * Rate
										: 0.15f * Rate;  // a low blow: in, a moment in the body, out
			const float In = MeleePose::EaseInOut(FMath::Clamp((T - 0.45f * Hit) / (0.55f * Hit), 0.0f, 1.0f));
			const float Out = 1.0f - MeleePose::EaseInOut(FMath::Clamp((T - Hit - Held) / (0.3f * Rate), 0.0f, 1.0f));
			Want = In * Out;
		}
	}
	// A strong attack with a ground slam weapon (defs `visual.groundSlam`, the zeushammer) at nobody lying down: swung like
	// a sledgehammer, the head's flat face leads the whole way down and lands flat on the ground in front, the haft
	// sloping up to the hands (sneed 2026-12-03: "you make it hit the ground with the top of the hammer, not its smashing
	// face, like these guys working"). It used to turn the haft's line at the ground, so the head's top end struck.
	if (bSlamHeavy && View.motionClip.valid() && !Pawn.PinTip.IsNearlyZero())
	{
		const colony::MotionClip* Clip = Sim->combat().motion().clip(View.motionClip);
		const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
		const ASimPawnActor* Self = Pawns ? Pawns->FindPawn(View.id) : nullptr;
		FVector Ground;
		Pawn.ImpaleBlend = 0.0f;
		if (Clip && Clip->hitSeconds > 0.05f && Self && WeaponSlamGround(*Self, Ground))
		{
			const float Hit = Clip->hitSeconds;
			const float Rate = FMath::Max(0.05f, View.motionRate);
			const float T = View.motionTime;
			// The face onto the swing's line from the start of the wind-up, the head onto the ground round the blow.
			const float RollW = MeleePose::EaseInOut(FMath::Clamp(T / (0.35f * Hit), 0.0f, 1.0f)) *
								(1.0f - MeleePose::EaseInOut(FMath::Clamp((T - Hit - 0.3f * Rate) / (0.5f * Rate), 0.0f, 1.0f)));
			// sneed 2026-12-08 ("it slams the hammer in the ground stupidly and jankily"): the clips (tools/makehuman/
			// melee_clips.py) bring the head down onto the ground themselves, so the landing only settles it the last bit,
			// over the final stretch before the blow, and only once the haft already swings down ahead (below): it used to
			// pull the haft to the ground from 60% of the wind-up, the hammer still behind the head, and flipped it over.
			float LandW = MeleePose::EaseInOut(FMath::Clamp((T - 0.82f * Hit) / (0.18f * Hit), 0.0f, 1.0f)) *
								(1.0f - MeleePose::EaseInOut(FMath::Clamp((T - Hit - 0.3f * Rate) / (0.4f * Rate), 0.0f, 1.0f)));
			if (RollW <= 0.001f && LandW <= 0.001f)
			{
				return Weapon;
			}
			const FVector Grip = Weapon.TransformPosition(Pawn.PinMain);
			const FVector TipNow = Weapon.TransformPosition(Pawn.PinTip);
			const double Haft = FVector::Dist(Grip, TipNow);
			const FVector Fwd = Self->GetActorForwardVector().GetSafeNormal2D();
			const FVector Right = Self->GetActorRightVector().GetSafeNormal2D();
			if (Haft < 10.0 || Fwd.IsNearlyZero())
			{
				return Weapon;
			}
			const FQuat Now = Weapon.GetRotation();
			const FVector LocalFace = Pawn.bHeadAlongZ ? FVector::UpVector : FVector::RightVector;
			// 1. Rolled about the haft so the face lies along the swing (the swing turns about the body's right).
			FVector X = Now.GetAxisX();
			FVector FaceNow = Now.RotateVector(LocalFace);
			FVector Lead = FVector::CrossProduct(Right, X).GetSafeNormal();  // perpendicular to the haft, in the swing's plane
			if (FVector::DotProduct(Lead, FaceNow) < 0.0)
			{
				Lead = -Lead;  // a hammer has a face at each end: the nearer one leads
			}
			const FVector FaceFlat = (FaceNow - X * FVector::DotProduct(FaceNow, X)).GetSafeNormal();
			FQuat Rolled = Now;
			if (!FaceFlat.IsNearlyZero() && !Lead.IsNearlyZero())
			{
				Rolled = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(FaceFlat, Lead), RollW) * Now;
			}
			// 2. Landed: the haft slopes down from the hands to the head on the ground ahead, the face flat on it.
			FQuat Result = Rolled;
			if (LandW > 0.001f)
			{
				const double HeadHalf = 6.0 * Self->GetBodyScale();
				const double Drop = Grip.Z - Ground.Z - HeadHalf;
				const double Sin = FMath::Clamp(Drop / Haft, FMath::Sin(FMath::DegreesToRadians(8.0)), FMath::Sin(FMath::DegreesToRadians(70.0)));
				const double Cos = FMath::Sqrt(1.0 - Sin * Sin);
				// Along the swing's own line on the ground (the slash lands a little to the left of straight ahead), so the
				// arms are not wrenched across; straight ahead if the haft points nowhere near forward.
				FVector Line = Rolled.GetAxisX().GetSafeNormal2D();
				if (Line.IsNearlyZero() || FVector::DotProduct(Line, Fwd) < 0.4)
				{
					Line = Fwd;
				}
				const FVector HaftGoal = Line * Cos - FVector::UpVector * Sin;
				const FVector FaceGoal = -(FVector::UpVector * Cos + Line * Sin);  // straight down when the haft is level
				const bool bFlip = FVector::DotProduct(Rolled.RotateVector(LocalFace), FaceGoal) < 0.0;
				const FVector Wanted = bFlip ? -FaceGoal : FaceGoal;
				const FQuat Landed = Pawn.bHeadAlongZ ? FRotationMatrix::MakeFromXZ(HaftGoal, Wanted).ToQuat() : FRotationMatrix::MakeFromXY(HaftGoal, Wanted).ToQuat();
				// Only a haft already near its landing line is settled onto it (full within 25 degrees, none past 60).
				const float Off = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(static_cast<float>(FVector::DotProduct(Rolled.GetAxisX(), HaftGoal)), -1.0f, 1.0f)));
				const float LandTime = LandW;
				LandW *= 1.0f - FMath::Clamp((Off - 25.0f) / 35.0f, 0.0f, 1.0f);
				Result = FQuat::Slerp(Rolled, Landed, LandW);
				// The ground bursts where the head comes down, once a blow (dust in the ground's colour, the scorch, the
				// zeushammer's arcs, the thump): drawn here, where the head really lands, hit or miss.
				if (LandTime > 0.9f && !Pawn.bSlamBurst)
				{
					Pawn.bSlamBurst = true;
					++SlamBursts;
					if (UFightSubsystem* SlamFight = GetWorld()->GetSubsystem<UFightSubsystem>())
					{
						const FVector Head = Grip + Result.GetAxisX() * Haft;
						SlamFight->SpawnGroundSlam(View.id, FVector(Head.X, Head.Y, Ground.Z), Line);
					}
				}
				if (LandW > 0.95f)
				{
					++ImpaleFrames;
					ImpaleMiss = static_cast<float>(FMath::Abs((Grip + Result.GetAxisX() * Haft).Z - HeadHalf - Ground.Z));
				}
			}
			Result.Normalize();
			// Turned about the grip, which stays in the hands.
			FTransform Turned = Weapon;
			Turned.SetRotation(Result);
			Turned.SetLocation(Grip - Result.RotateVector(Weapon.GetRotation().UnrotateVector(Grip - Weapon.GetLocation())));
			return Turned;
		}
		return Weapon;
	}
	Pawn.ImpaleBlend = FMath::FInterpConstantTo(Pawn.ImpaleBlend, Want, FrameDelta, 8.0f);
	if (Pawn.ImpaleBlend <= 0.001f || Chest.IsZero())
	{
		return Weapon;
	}
	const FVector Grip = Weapon.TransformPosition(Pawn.PinMain);
	const FVector Tip = Weapon.TransformPosition(Pawn.PinTip);
	const FVector Now = (Tip - Grip).GetSafeNormal();
	const FVector Goal = (Chest - Grip).GetSafeNormal();
	if (Now.IsNearlyZero() || Goal.IsNearlyZero())
	{
		return Weapon;
	}
	// Only a weapon already swinging at the body is turned onto it. A two-hander still raised overhead points away from
	// a body at its feet: turned the whole way about the grip it went upside down mid swing, head at the hands and haft
	// in the air (sneed 2026-12-04, zeushammer at a corpse). The turn fades out past 80 degrees, none past 130, and is
	// never more than 70 degrees.
	const float Angle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(static_cast<float>(FVector::DotProduct(Now, Goal)), -1.0f, 1.0f)));
	const float Aligned = 1.0f - FMath::Clamp((Angle - 80.0f) / 50.0f, 0.0f, 1.0f);
	if (Aligned <= 0.001f)
	{
		return Weapon;
	}
	FQuat Full = FQuat::FindBetweenNormals(Now, Goal);
	if (Angle > 70.0f)
	{
		FVector Axis;
		float Radians = 0.0f;
		Full.ToAxisAndAngle(Axis, Radians);
		Full = FQuat(Axis, FMath::DegreesToRadians(70.0f));
	}
	const FQuat Turn = FQuat::Slerp(FQuat::Identity, Full, MeleePose::EaseInOut(FMath::Clamp(Pawn.ImpaleBlend, 0.0f, 1.0f)) * Aligned);
	const FTransform Turned = Weapon * (FTransform(-Grip) * FTransform(Turn) * FTransform(Grip));
	if (Pawn.ImpaleBlend > 0.95f)
	{
		++ImpaleFrames;
		const FVector TipNow = Turned.TransformPosition(Pawn.PinTip);
		ImpaleMiss = static_cast<float>(FMath::PointDistToSegment(Chest, Grip, TipNow));
	}
	return Turned;
}

// A blade wrapped in plasma (sneed 2026-11-30: "when the monomolecular sword is wielded it has an orange plasma glow
// around it, photorealistic but no lag; it also acts as a gentle red glow light source on its own"). Defs `visual.glow`:
// `blade` [from, to] cm along the model, `color` and `core` (the sheath's edge and its hot middle), `intensity`,
// `thickness` cm, `candela`, `lightColor`, `radius` m, `ownGlow` (the model's own emissive strength while it burns: the
// monosword's thin blue edge lines are put out, 0). The sheath is the blade's own mesh drawn again with M_PlasmaSheath
// as its overlay (one unlit additive pass); the light is a point light stretched along the blade, no shadows.
void UWeaponDrawSubsystem::UpdateBladeGlow(FDisplayed& Shown, float Wanted, float Size)
{
	UStaticMeshComponent* Body = Shown.Component.Get();
	const USimSubsystem* Bridge = BridgeSource.Get();
	if (!Body || !Bridge || !Bridge->GetDefs() || !Shown.Def.valid())
	{
		return;
	}
	const colony::Def& Def = Bridge->GetDefs()->get(Shown.Def);
	if (!Def.has("visual.glow"))
	{
		return;
	}
	const float From = static_cast<float>(Def.numberAt("visual.glow.blade", 0, 10.0));
	const float To = static_cast<float>(Def.numberAt("visual.glow.blade", 1, 80.0));
	if (!Shown.bGlowMade)
	{
		Shown.bGlowMade = true;
		if (UMaterialInterface* Parent = LoadObject<UMaterialInterface>(nullptr, WeaponPlasmaSheathPath, nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			UMaterialInstanceDynamic* Sheath = UMaterialInstanceDynamic::Create(Parent, Body);
			const FLinearColor Color = VisualMesh::ReadColor(Def, "visual.glow.color", FLinearColor(1.0f, 0.32f, 0.06f));
			const FLinearColor Core = VisualMesh::ReadColor(Def, "visual.glow.core", FLinearColor(1.0f, 0.75f, 0.35f));
			Sheath->SetVectorParameterValue(TEXT("Color"), Color);
			Sheath->SetVectorParameterValue(TEXT("Core"), Core);
			Sheath->SetScalarParameterValue(TEXT("Thickness"), static_cast<float>(Def.number("visual.glow.thickness", 0.8)));
			Sheath->SetScalarParameterValue(TEXT("BladeFrom"), From);
			Sheath->SetScalarParameterValue(TEXT("BladeTo"), To);
			Sheath->SetScalarParameterValue(TEXT("Glow"), 0.0f);
			// Its own component on the same mesh (an overlay material on the blade drew nothing in PC smoke 2026-11-30),
			// riding on the blade, every slot the sheath.
			UStaticMeshComponent* Shell = NewObject<UStaticMeshComponent>(Body->GetOwner());
			Shell->SetStaticMesh(Body->GetStaticMesh());
			Shell->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Shell->SetGenerateOverlapEvents(false);
			Shell->SetCanEverAffectNavigation(false);
			Shell->SetCastShadow(false);
			Shell->bReceivesDecals = false;
			Shell->bAffectDistanceFieldLighting = false;
			Shell->SetTranslucentSortPriority(10);
			for (int32 Slot = 0; Slot < FMath::Max(1, Shell->GetNumMaterials()); ++Slot)
			{
				Shell->SetMaterial(Slot, Sheath);
			}
			Shell->SetupAttachment(Body);
			Shell->SetVisibility(false);
			Shell->RegisterComponent();
			Shown.GlowShell = Shell;
			Shown.GlowSheath = Sheath;
			const FBox MeshBox = Body->GetStaticMesh() ? Body->GetStaticMesh()->GetBoundingBox() : FBox(ForceInit);
			UE_LOG(LogWeaponDraw, Display, TEXT("BLADE GLOW %s: sheath %s on %s (shell %s), blade %.1f..%.1f cm, mesh X %.1f..%.1f cm, scale %.2f"),
				UTF8_TO_TCHAR(Def.defName().c_str()), *Parent->GetName(), *Body->GetStaticMesh()->GetName(),
				Shell->GetMaterial(0) ? *Shell->GetMaterial(0)->GetName() : TEXT("none"), From, To, MeshBox.Min.X, MeshBox.Max.X, Size);
		}
		else
		{
			UE_LOG(LogWeaponDraw, Warning, TEXT("No %s (art step fight-materials): the blade has its light but no plasma sheath"), WeaponPlasmaSheathPath);
		}
		// The model's own glow (the monosword's thin blue edges) gives way to the plasma's.
		if (Def.has("visual.glow.ownGlow") && Body->GetNumMaterials() > 0)
		{
			if (UMaterialInstanceDynamic* Own = Body->CreateDynamicMaterialInstance(0))
			{
				Own->SetScalarParameterValue(TEXT("EmissiveStrength"), static_cast<float>(Def.number("visual.glow.ownGlow", 0.0)));
			}
		}
		UPointLightComponent* Light = NewObject<UPointLightComponent>(Body->GetOwner());
		Light->SetupAttachment(Body);
		// Along the blade: a point light's long shape lies along its own Z, so it is turned to lie along the model's X.
		Light->SetRelativeLocation(FVector((From + To) * 0.5f, 0.0, 0.0));
		Light->SetRelativeRotation(FRotator(90.0, 0.0, 0.0));
		Light->SetSourceLength((To - From) * Size);
		Light->SetSourceRadius(1.5f * Size);
		Light->SetSoftSourceRadius(4.0f * Size);
		Light->SetAttenuationRadius(static_cast<float>(Def.number("visual.glow.radius", 3.5)) * 100.0f);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetIntensity(0.0f);
		Light->SetLightColor(VisualMesh::ReadColor(Def, "visual.glow.lightColor", FLinearColor(1.0f, 0.3f, 0.1f)));
		Light->SetCastShadows(false);  // no lag: it lights, it casts nothing
		Light->bAffectTranslucentLighting = false;
		Light->SetVisibility(false);
		Light->RegisterComponent();
		Shown.GlowLight = Light;
	}
	// Lit as it comes out, out as it goes back.
	Shown.Glow = FMath::FInterpConstantTo(Shown.Glow, FMath::Clamp(Wanted, 0.0f, 1.0f), FrameDelta, 1.0f / WeaponGlowIgnite);
	const float Sheath = GWeaponBladeGlow.GetValueOnGameThread();
	const float LightShare = GWeaponBladeLight.GetValueOnGameThread();
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	// A plasma's restless burn: a few per cent, quick and uneven, the same as the sheath's shimmer.
	const float Flicker = 1.0f + 0.05f * FMath::Sin(Now * 17.3f) + 0.03f * FMath::Sin(Now * 41.7f + 1.3f);
	if (UMaterialInstanceDynamic* Mid = Shown.GlowSheath.Get())
	{
		Mid->SetScalarParameterValue(TEXT("Glow"), Shown.Glow * FMath::Max(0.0f, Sheath > 0.0f ? 1.0f : 0.0f));
		Mid->SetScalarParameterValue(TEXT("Intensity"), static_cast<float>(Def.number("visual.glow.intensity", 4.0)) * FMath::Max(0.0f, Sheath));
	}
	if (UStaticMeshComponent* Shell = Shown.GlowShell.Get())
	{
		Shell->SetVisibility(Shown.Glow > 0.01f && Sheath > 0.0f && Body->IsVisible());
	}
	if (UPointLightComponent* Light = Shown.GlowLight.Get())
	{
		const bool bLit = Shown.Glow > 0.01f && LightShare > 0.0f && Body->IsVisible();
		Light->SetVisibility(bLit);
		if (bLit)
		{
			Light->SetIntensity(static_cast<float>(Def.number("visual.glow.candela", 30.0)) * LightShare * Shown.Glow * Flicker);
		}
	}
	if (Shown.Glow > 0.01f)
	{
		++GlowingBlades;
	}
}

FString UWeaponDrawSubsystem::DescribePawn(colony::Entity Pawn) const
{
	const FPawnWeapons* Found = Weapons.Find(entt::to_integral(Pawn));
	if (!Found)
	{
		return FString(TEXT("not drawn"));
	}
	const FPawnWeapons::FNotes& N = Found->Notes;
	FString Text;
	if (N.bSlot)
	{
		Text += FString::Printf(TEXT("show %d hands %d standing %d (%.2f) hold %d inhand %.2f ready %.2f force %.2f"), N.bShow ? 1 : 0, N.bHands ? 1 : 0,
			N.bStanding ? 1 : 0, N.Height, N.bHold ? 1 : 0, N.InHand, N.Ready, N.Force);
	}
	if (N.bPinTried)
	{
		Text += FString::Printf(TEXT(", pinned %d %s, block %.2f, hand free %.2f, ride %.2f"), N.bPinned ? 1 : 0, N.Why, N.Block, N.Free, N.Ride);
	}
	if (N.bStance)
	{
		Text += FString::Printf(TEXT(", stance %s want %.2f shown %s %.2f"), N.Stance.IsNone() ? TEXT("none") : *N.Stance.ToString(), N.StanceWant,
			N.StanceShown.IsNone() ? TEXT("none") : *N.StanceShown.ToString(), N.StanceWeight);
	}
	return Text;
}

FString UWeaponDrawSubsystem::GetPinDebug() const
{
	const FPawnWeapons::FNotes& N = PinNotes;
	if (!N.bSlot)
	{
		return FString();
	}
	FString Text = FString::Printf(TEXT("show %d hands %d standing %d hold %d inhand %.2f places %d force %.2f finisher %d"), N.bShow ? 1 : 0, N.bHands ? 1 : 0,
		N.bStanding ? 1 : 0, N.bHold ? 1 : 0, N.InHand, N.Places, N.Force, N.FinisherIndex);
	if (N.bPinTried)
	{
		Text += FString::Printf(TEXT(", pinned %d%s%s, aim %.2f, hand free %.2f, finisher blend %.2f"), N.bPinned ? 1 : 0, N.Why[0] != 0 ? TEXT(" because ") : TEXT(""),
			N.Why, N.Aim, N.Free, N.Finisher);
	}
	return Text;
}

float UWeaponDrawSubsystem::GetShieldRaise(colony::Entity Pawn) const
{
	const FPawnWeapons* Found = Weapons.Find(entt::to_integral(Pawn));
	return Found ? Found->ShieldRaise : 0.0f;
}

float UWeaponDrawSubsystem::GetSpinShare(colony::Entity Pawn) const
{
	const FPawnWeapons* Found = Weapons.Find(entt::to_integral(Pawn));
	float Share = 0.0f;
	for (int32 Slot = 0; Found && Slot < GWeaponDisplaySlots; ++Slot)
	{
		const FDisplayed& Shown = Found->Slots[Slot];
		if (Shown.Component.IsValid() && Shown.Component->IsVisible())
		{
			Share = FMath::Max(Share, Shown.SpinShare);
		}
	}
	return Share;
}

int32 UWeaponDrawSubsystem::CountWeaponsInHands() const
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	int32 Count = 0;
	if (!Bridge)
	{
		return 0;
	}
	for (const colony::ThingView& View : Bridge->GetCurrentSnapshot().things)
	{
		if (View.category == colony::ThingCategory::Pawn)
		{
			const UStaticMeshComponent* Component = GetHandsComponent(View.id);
			Count += Component && Component->IsVisible() ? 1 : 0;
		}
	}
	return Count;
}

int32 UWeaponDrawSubsystem::CountVisibleWeapons(colony::Entity Pawn) const
{
	int32 Count = 0;
	for (int32 Slot = 0; Slot < GWeaponDisplaySlots; ++Slot)
	{
		const UStaticMeshComponent* Component = GetSlotComponent(Pawn, Slot);
		Count += Component && Component->IsVisible() ? 1 : 0;
	}
	return Count;
}

FString UWeaponDrawSubsystem::DescribeCarried(const colony::ThingView& View) const
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	if (!Bridge || !Bridge->GetDefs())
	{
		return FString();
	}
	int32 Carried = 0;
	FString Line;
	for (int32 Slot = 0; Slot < colony::kWeaponSlotCount; ++Slot)
	{
		if (!View.carried[Slot].valid())
		{
			continue;
		}
		++Carried;
		FString Label = UTF8_TO_TCHAR(Bridge->GetDefs()->get(View.carried[Slot]).label().c_str());
		if (View.carriedAmmo[Slot] >= 0)
		{
			Label += FString::Printf(TEXT(" (%d)"), View.carriedAmmo[Slot]);  // a launcher's ammo (docs/design/launcher-ammo.md)
		}
		const bool bHeld = View.weapon.valid() && View.weapon == View.carried[Slot];
		Line += bHeld ? FString::Printf(TEXT("  [%s]"), *Label) : FString::Printf(TEXT("  %s"), *Label);
	}
	if (Carried < 2)
	{
		return FString();
	}
	return FString(TEXT("Q switch:")) + Line;
}

// ---------------------------------------------------------------------------
// The player's keys.

const colony::ThingView* UWeaponDrawSubsystem::ControlledView(USimSubsystem*& OutBridge) const
{
	OutBridge = BridgeSource.Get();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	if (!OutBridge || !OutBridge->GetSim() || !Protagonist || !Protagonist->IsDirectMode() || OutBridge->GetSpeed() == 0)
	{
		return nullptr;
	}
	const colony::ThingView* View = OutBridge->GetCurrentSnapshot().find(Protagonist->GetControlled());
	return View && !View->downed && !View->dead ? View : nullptr;
}

colony::Entity UWeaponDrawSubsystem::FindSwingTarget() const
{
	USimSubsystem* Bridge = nullptr;
	const colony::ThingView* Me = ControlledView(Bridge);
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	if (!Me || !Protagonist || !Protagonist->GetBody())
	{
		return colony::kNoEntity;
	}
	FVector Look = Protagonist->GetBody()->GetViewDirection().GetSafeNormal2D();
	const colony::MeleeSystem& Melee = Bridge->GetSim()->melee();
	float Cone = WeaponSwingCone;
	if (FVector2D ClickWay; GetClickWay(ClickWay))
	{
		// Where you click: only somebody close to that way draws the swing.
		Look = FVector(ClickWay, 0.0);
		Cone = Melee.rules().aimAssistCos;
	}
	colony::Entity Best = colony::kNoEntity;
	float BestScore = Cone;
	// The combat range's targets are on your side (so they never shoot back); there anyone in front of you can be struck.
	const UGunRangeSubsystem* Range = GetWorld()->GetSubsystem<UGunRangeSubsystem>();
	const bool bAnySide = Range && Range->IsEnabled();
	// Aim assist (sneed 2026-11-20: "if I use a melee weapon near a non-friendly, even neutral, the attack aims at them
	// even if not focused"): anyone not on its side, or a prisoner, in the swing's reach (as far as the player walks on
	// under it) within 70 degrees of the view, the one nearest the middle of the view and nearest first. A body on the
	// ground the swing passes over is left to the sim, which drives the blow down at it (a finisher).
	float BestDistance = 0.0f;
	for (const colony::ThingView& Other : Bridge->GetCurrentSnapshot().things)
	{
		if (Other.category != colony::ThingCategory::Pawn || Other.id == Me->id || Other.dead || Other.prisoner || ((Other.faction == Me->faction || Other.ally) && !bAnySide) ||
			!Melee.inPlayerReach(Me->id, Other.id))
		{
			continue;
		}
		const FVector Off = FVector(Other.x - Me->x, Other.y - Me->y, 0.0);
		const FVector To = Off.GetSafeNormal();
		const float Cosine = static_cast<float>(FVector::DotProduct(To, Look));
		const float Distance = static_cast<float>(Off.Size2D());
		if (Cosine < Cone)
		{
			continue;
		}
		// Within 20 degrees of each other counts as the same direction: then the nearer one.
		if (Best == colony::kNoEntity || Cosine > BestScore + 0.06f || (Cosine > BestScore - 0.06f && Distance < BestDistance))
		{
			BestScore = Cosine;
			BestDistance = Distance;
			Best = Other.id;
		}
	}
	return Best;
}

bool UWeaponDrawSubsystem::GetClickWay(FVector2D& OutWay) const
{
	USimSubsystem* Bridge = nullptr;
	const colony::ThingView* Me = ControlledView(Bridge);
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const AProtagonistPawn* Player = Protagonist ? Protagonist->GetBody() : nullptr;
	if (!Me || !Player || Me->focusTarget != colony::kNoEntity || !(bScriptedClickWay || Rim3DKeys::IsSwingWhereClickedEnabled()))
	{
		return false;
	}
	const FVector Look = Player->GetViewDirection().GetSafeNormal();
	const FVector Middle = Player->GetViewLocation() + Look * Player->GetEffectiveArmLength();  // beside the colonist
	FVector2D Spot = FVector2D(Middle) + FVector2D(Look).GetSafeNormal() * WeaponClickReachCm;
	const APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0);
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	const ASimPawnActor* Actor = Pawns ? Pawns->FindPawn(Me->id) : nullptr;
	FVector RayStart, RayWay;
	if (PC && Actor && PC->bShowMouseCursor && PC->DeprojectMousePositionToWorld(RayStart, RayWay))
	{
		// The pointer shows: the spot on the ground under it, at the height the colonist stands.
		const double Down = RayStart.Z - Actor->GetActorLocation().Z;
		Spot = RayWay.Z < -0.02 && Down > 0.0 ? FVector2D(RayStart + RayWay * (Down / -RayWay.Z)) : FVector2D(Middle) + FVector2D(RayWay).GetSafeNormal() * WeaponClickReachCm;
	}
	const FVector Origin = Bridge->GetWorldOrigin();
	OutWay = (Spot - FVector2D(Origin.X + Me->x * 100.0, Origin.Y + Me->y * 100.0)).GetSafeNormal();
	return !OutWay.IsNearlyZero();
}

bool UWeaponDrawSubsystem::Swing()
{
	USimSubsystem* Bridge = nullptr;
	const colony::ThingView* Me = ControlledView(Bridge);
	if (!Me || Bridge->GetGameSeconds() <= LastOrderStep)
	{
		return false;
	}
	// Bare fists chain: the sim takes the next punch in the last MeleeRules playerFistChainSteps of a recovery (sneed 2026-11-25).
	const int32 FistChainSteps = Bridge->GetSim() ? Bridge->GetSim()->melee().rules().playerFistChainSteps : 0;
	const bool bChain = Me->meleePhase == colony::MeleePhase::Recovery && !Me->weapon.valid() && Me->meleeFinisher == 0 &&
		Me->meleeStepsLeft <= FistChainSteps;
	if ((Me->meleePhase != colony::MeleePhase::Ready && !bChain) || Me->switchSlot < colony::kWeaponSlotCount || Me->reloading)
	{
		return false;
	}
	// A gun in the hands shoots (UFightSubsystem); everything else swings.
	if (IsGun(Me->weapon))
	{
		return false;
	}
	colony::MeleeCommand Order{Me->id, FindSwingTarget(), colony::MeleeMode::Attack};
	if (FVector2D ClickWay; GetClickWay(ClickWay))
	{
		Order.aimX = static_cast<float>(ClickWay.X);
		Order.aimY = static_cast<float>(ClickWay.Y);
	}
	Bridge->Submit(Order);
	LastOrderStep = Bridge->GetGameSeconds();
	++SwingOrders;
	return true;
}

bool UWeaponDrawSubsystem::CanThrust() const
{
	USimSubsystem* Bridge = nullptr;
	const colony::ThingView* Me = ControlledView(Bridge);
	return Me && Bridge->GetSim() && Bridge->GetCurrentSnapshot().souls && Me->weapon.valid() && !IsGun(Me->weapon) &&
		Bridge->GetSim()->melee().hasThrust(Me->id);
}

bool UWeaponDrawSubsystem::SoulsSwing(bool bHeavy, bool bHold, bool bThrust)
{
	USimSubsystem* Bridge = nullptr;
	const colony::ThingView* Me = ControlledView(Bridge);
	if (!Me || Bridge->GetGameSeconds() <= LastOrderStep || Me->switchSlot < colony::kWeaponSlotCount || Me->reloading || IsGun(Me->weapon))
	{
		return false;
	}
	// The locked-on enemy first (Elden Ring swings through the focus point), else the one the view points at; with
	// nobody near the sim swings straight ahead at nothing.
	colony::Entity Target = colony::kNoEntity;
	if (Me->focusTarget != colony::kNoEntity)
	{
		const colony::ThingView* Focus = Bridge->GetCurrentSnapshot().find(Me->focusTarget);
		Target = Focus && !Focus->dead ? Focus->id : colony::kNoEntity;
	}
	if (Target == colony::kNoEntity)
	{
		Target = FindSwingTarget();
	}
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const AProtagonistPawn* Body = Protagonist ? Protagonist->GetBody() : nullptr;
	// How fast it is going, metres a second: the snapshot's pace is metres a step (it was compared as metres a second, so
	// the player's running attacks never came: PC recording 2026-11-29), and the body Unreal walks is the truer one.
	const float SimSpeed = FMath::Sqrt(Me->vx * Me->vx + Me->vy * Me->vy) * static_cast<float>(colony::kStepsPerRealSecondAt1x);
	const float Speed = FMath::Max(SimSpeed, Body ? static_cast<float>(Body->GetLocalVelocity().Size()) : 0.0f);
	colony::MeleeCommand Order{Me->id, Target, colony::MeleeMode::Attack};
	Order.heavy = bHeavy && !bThrust;
	Order.hold = bHeavy && bHold && !bThrust;
	Order.thrust = bThrust;
	if (FVector2D ClickWay; GetClickWay(ClickWay))
	{
		Order.aimX = static_cast<float>(ClickWay.X);
		Order.aimY = static_cast<float>(ClickWay.Y);
	}
	Order.running = !bThrust && Body && Body->IsSprinting() && Speed > WeaponSoulsRunSpeed;
	// A jump attack: the jump's own arc gives way to the attack's clip, which carries the body from here. The jump goes
	// on until that clip really starts (it took the jump down at the press before, and if the sim held the press back the
	// body dropped to the ground with nothing playing: sneed 2026-11-28, "the jumping attack isn't working, it's jarry").
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	ASimPawnActor* Actor = Pawns ? Pawns->FindPawn(Me->id) : nullptr;
	if (Actor && Actor->IsJumping() && !bThrust)
	{
		Order.jumping = true;
		Actor->MarkJumpAttack();
	}
	Bridge->Submit(Order);
	LastOrderStep = Bridge->GetGameSeconds();
	++SwingOrders;
	return true;
}

bool UWeaponDrawSubsystem::SoulsRelease()
{
	USimSubsystem* Bridge = nullptr;
	const colony::ThingView* Me = ControlledView(Bridge);
	if (!Me || Bridge->GetGameSeconds() <= LastOrderStep)
	{
		return false;
	}
	Bridge->Submit(colony::MeleeCommand{Me->id, colony::kNoEntity, colony::MeleeMode::Release});
	LastOrderStep = Bridge->GetGameSeconds();
	return true;
}

bool UWeaponDrawSubsystem::Block()
{
	USimSubsystem* Bridge = nullptr;
	const colony::ThingView* Me = ControlledView(Bridge);
	// A melee weapon or bare fists (sneed 2026-11-22); sent every step while the button is held, so the sim keeps the
	// block up for as long as it is held (MeleeSystem::block).
	if (!Me || Bridge->GetGameSeconds() <= LastOrderStep || (Me->weapon.valid() && IsGun(Me->weapon)))
	{
		return false;
	}
	if (Me->meleePhase != colony::MeleePhase::Ready || Me->switchSlot < colony::kWeaponSlotCount || Me->downed)
	{
		return false;
	}
	// A melee weapon that isn't held up to block (MeleeRules weaponGuard): don't ask, so no "isn't held up to block"
	// warning piles up while the button is held (sneed 2026-12-06: "don't show it if it won't block").
	if (Me->weapon.valid() && Bridge->GetSim() && !Bridge->GetSim()->melee().weaponGuards(Me->id))
	{
		return false;
	}
	Bridge->Submit(colony::MeleeCommand{Me->id, colony::kNoEntity, colony::MeleeMode::Block});
	LastOrderStep = Bridge->GetGameSeconds();
	++BlockOrders;
	return true;
}

bool UWeaponDrawSubsystem::HasShieldOnArm(const colony::ThingView& View)
{
	return View.shield.valid() && !View.shieldSlung;
}

bool UWeaponDrawSubsystem::HoldShield(bool bUp)
{
	USimSubsystem* Bridge = nullptr;
	const colony::ThingView* Me = ControlledView(Bridge);
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const double Now = GetWorld()->GetRealTimeSeconds();
	if (!bUp)
	{
		if (!bShieldWanted)
		{
			return false;
		}
		bShieldWanted = false;
		USimSubsystem* Sim = BridgeSource.Get();
		if (!Sim || !Sim->GetSim() || ShieldPawn == colony::kNoEntity)
		{
			return false;
		}
		Sim->Submit(colony::ShieldCommand{ShieldPawn, false, false, 0.0f, 0.0f});
		ShieldPawn = colony::kNoEntity;
		ShieldSentAt = Now;
		++ShieldOrders;
		return true;
	}
	if (!Me || !HasShieldOnArm(*Me) || !Protagonist || !Protagonist->GetBody())
	{
		return false;
	}
	const FVector Look = Protagonist->GetBody()->GetViewDirection().GetSafeNormal2D();
	const FVector2D Dir = Look.IsNearlyZero() ? FVector2D(Me->facingX, Me->facingY) : FVector2D(Look.X, Look.Y);
	// Sent when the wish changes, when the camera has turned, or now and then if the sim has not raised it (it was busy).
	const bool bChanged = !bShieldWanted || ShieldPawn != Me->id;
	const bool bTurned = FVector2D::DotProduct(Dir, ShieldDirSent) < WeaponShieldResendCosine;
	const bool bStale = !Me->shieldUp && Now - ShieldSentAt > 0.5;
	if (!bChanged && !bStale && !(bTurned && Now - ShieldSentAt >= WeaponShieldResendSeconds))
	{
		return false;
	}
	Bridge->Submit(colony::ShieldCommand{Me->id, true, true, static_cast<float>(Dir.X), static_cast<float>(Dir.Y)});
	bShieldWanted = true;
	ShieldPawn = Me->id;
	ShieldDirSent = Dir;
	ShieldSentAt = Now;
	++ShieldOrders;
	return true;
}

bool UWeaponDrawSubsystem::SwitchTo(int32 Slot)
{
	USimSubsystem* Bridge = nullptr;
	const colony::ThingView* Me = ControlledView(Bridge);
	if (!Me || Slot < 0 || Slot >= colony::kWeaponSlotCount || !Me->carried[Slot].valid() || Bridge->GetGameSeconds() <= LastOrderStep)
	{
		return false;
	}
	if (Me->switchSlot < colony::kWeaponSlotCount || Me->meleePhase != colony::MeleePhase::Ready || Me->reloading || (Me->weapon.valid() && Me->weapon == Me->carried[Slot]))
	{
		return false;
	}
	Bridge->Submit(colony::SwitchWeaponCommand{Me->id, static_cast<colony::WeaponSlot>(Slot)});
	LastOrderStep = Bridge->GetGameSeconds();
	++SwitchOrders;
	return true;
}

bool UWeaponDrawSubsystem::SwitchNext()
{
	USimSubsystem* Bridge = nullptr;
	const colony::ThingView* Me = ControlledView(Bridge);
	if (!Me)
	{
		return false;
	}
	int32 Current = -1;
	for (int32 Slot = 0; Slot < colony::kWeaponSlotCount; ++Slot)
	{
		if (Me->weapon.valid() && Me->carried[Slot] == Me->weapon)
		{
			Current = Slot;
		}
	}
	// The next carried weapon after the one in the hands: rifle, sidearm, melee weapon, rifle...
	for (int32 Step = 1; Step <= colony::kWeaponSlotCount; ++Step)
	{
		const int32 Slot = (Current + Step + colony::kWeaponSlotCount) % colony::kWeaponSlotCount;
		if (Me->carried[Slot].valid() && !(Me->weapon.valid() && Me->carried[Slot] == Me->weapon))
		{
			return SwitchTo(Slot);
		}
	}
	return false;
}

void UWeaponDrawSubsystem::UpdatePlayerInput()
{
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0);
	if (!Protagonist || !Protagonist->IsDirectMode() || !PC)
	{
		// Leaving direct mode with the shield held: put it down, so the colonist doesn't carry on behind it.
		HoldShield(false);
		return;
	}
	// The menu (Esc) is up: its clicks are not swings.
	if (const UColonyHudSubsystem* MenuHud = GetWorld()->GetSubsystem<UColonyHudSubsystem>(); MenuHud && MenuHud->IsMainMenuOpen())
	{
		HoldShield(false);
		bSoulsButtonDown = false;
		bSoulsPending = false;
		return;
	}
	// With a building in hand the mouse buttons plan it and cancel it (UHandsOnSubsystem).
	const UOrdersSubsystem* Orders = GetWorld()->GetSubsystem<UOrdersSubsystem>();
	if (Orders && Orders->IsDirectBuilding())
	{
		HoldShield(false);
		return;
	}
	const double RealNow = GameClock::Seconds();
	// Elden Ring style input for a weapon with a souls moveset (the gladius first); other weapons keep the old swing.
	USimSubsystem* SoulsBridge = nullptr;
	const colony::ThingView* SoulsMe = ControlledView(SoulsBridge);
	const bool bSoulsInput = SoulsMe && SoulsBridge->GetCurrentSnapshot().souls && SoulsBridge->GetSim()->melee().hasMoveset(SoulsMe->id);
	// The thrust (sneed 2026-11-29): the mouse wheel click with any melee weapon that has one; kept a moment if this step
	// already has an order. The sim refuses it while its hidden cooldown runs.
	if (Rim3DKeys::WasPressed(PC, ERim3DAction::Thrust) && CanThrust())
	{
		bThrustPending = true;
		ThrustPendingAt = RealNow;
	}
	if (bThrustPending && RealNow - ThrustPendingAt > WeaponSoulsPressSeconds)
	{
		bThrustPending = false;
	}
	if (bThrustPending && SoulsSwing(false, false, true))
	{
		bThrustPending = false;
	}
	if (bSoulsInput)
	{
		// Elden Ring style (docs/design/souls-combat.md): each press is one attack. A click is a light attack; held past
		// Melee.HeavyHoldSeconds it is a heavy with its own clip, and kept held it charges until let go (sneed
		// 2026-11-27). A press that can't go this step (one order a step) goes the next.
		const bool bAttackDown = Rim3DKeys::IsDown(PC, ERim3DAction::Attack);
		if (Rim3DKeys::WasPressed(PC, ERim3DAction::Attack))
		{
			bSoulsButtonDown = true;
			bSoulsHeavyFired = false;
			SoulsButtonAt = RealNow;
		}
		if (bSoulsButtonDown && !bSoulsHeavyFired && bAttackDown && RealNow - SoulsButtonAt >= GWeaponSoulsHeavyHold.GetValueOnGameThread())
		{
			bSoulsHeavyFired = true;
			bSoulsPending = true;
			SoulsPendingAt = RealNow;
			bSoulsPendingHeavy = true;
			bSoulsReleasePending = false;
		}
		if (bSoulsButtonDown && !bAttackDown)
		{
			bSoulsButtonDown = false;
			if (!bSoulsHeavyFired)
			{
				bSoulsPending = true;
				SoulsPendingAt = RealNow;
				bSoulsPendingHeavy = false;
				bSoulsReleasePending = false;
			}
		}
		if (bSoulsPending && RealNow - SoulsPendingAt > WeaponSoulsPressSeconds)
		{
			bSoulsPending = false;
		}
		if (bSoulsPending && SoulsSwing(bSoulsPendingHeavy, bAttackDown))
		{
			bSoulsPending = false;
			bSoulsHolding = bSoulsPendingHeavy && bAttackDown;
		}
		if (bSoulsHolding && !bAttackDown)
		{
			bSoulsHolding = false;
			bSoulsReleasePending = true;
		}
		if (bSoulsReleasePending && SoulsRelease())
		{
			bSoulsReleasePending = false;
		}
		SwingBufferedUntil = 0.0;
	}
	else if (Rim3DKeys::WasPressed(PC, ERim3DAction::Attack))
	{
		// A click during a swing is kept until that swing can be followed (its whole recovery), so no press is lost and the
		// next blow comes the moment it may (sneed 2026-11-25: "a tiny delay before I can swing after finishing first").
		SwingBufferedUntil = RealNow + 1.2;
	}
	if (!bSoulsInput && (Rim3DKeys::IsDown(PC, ERim3DAction::Attack) || RealNow < SwingBufferedUntil) && Swing())
	{
		SwingBufferedUntil = 0.0;
	}
	// The right mouse button holds up the shield when one is on the arm, else the weapon (a gun aims, ProtagonistPawn).
	USimSubsystem* Bridge = nullptr;
	const colony::ThingView* Me = ControlledView(Bridge);
	const bool bRight = bScriptedRight ? bScriptRightHeld : Rim3DKeys::IsDown(PC, ERim3DAction::AimBlock);
	// The timed parry (sneed 2026-12-29, docs/design/parry.md): one press of its own key, or of the right mouse button with a
	// melee weapon and no shield on the arm (that button did nothing there). Kept only for this step's order to clear.
	if (Rim3DKeys::WasPressed(PC, ERim3DAction::Parry) || (Rim3DKeys::WasPressed(PC, ERim3DAction::AimBlock) && Me && !HasShieldOnArm(*Me)))
	{
		ParryPressedAt = RealNow;
	}
	if (ParryPressedAt >= 0.0 && (ParryPress() || RealNow - ParryPressedAt > WeaponParryPressSeconds))
	{
		ParryPressedAt = -1.0;
	}
	if (!Me)
	{
		// Paused, downed or dead: leave the shield as it is (the sim lowers it for a downed pawn).
	}
	else if (HasShieldOnArm(*Me))
	{
		if (ShieldPawn != colony::kNoEntity && ShieldPawn != Me->id)
		{
			HoldShield(false); // the player took over another colonist with the old one's shield up
		}
		HoldShield(bRight);
	}
	else
	{
		HoldShield(false);
		if (bRight)
		{
			Block();
		}
	}
	if (Rim3DKeys::WasPressed(PC, ERim3DAction::SwitchWeapon))
	{
		SwitchNext();
	}
}
