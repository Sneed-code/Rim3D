#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/GearShown.h"
#include "ColonySim/GunRecoil.h"
#include "ColonySim/Hold.h"
#include "ColonySim/Looks.h"
#include "ColonySim/ParryArm.h"

#include "BeyondBodies.h"
#include "MeleePose.h"

#include "GunReloads.h"
#include "HoldDraw.h"
#include "WeaponHolster.h"

#include "ColonySim/FirstPersonView.h"
#include "FirstPersonBody.h"

#include "WeaponDrawSubsystem.generated.h"

class ASimPawnActor;
struct FGunRangeGun;
namespace WeaponHolster { struct FDrawPath; }
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class USimPawnSubsystem;
class USimSubsystem;
class UStaticMesh;
class UStaticMeshComponent;
class USkeletalMeshComponent;
namespace colony { struct Snapshot; struct ThingView; }

/** Where a weapon is drawn: the three slots of P1 and one more for a weapon in the hands that no slot holds. */
inline constexpr int32 GWeaponDisplaySlots = 4;

/**
 * Weapons and melee on screen (task U22, docs/design/melee-draw.md). Everything here is cosmetic: it draws
 * what the sim's MeleeSwing, MeleeHit and PawnAction events and the snapshot say, and the player's keys turn
 * into the same commands any pawn could be given.
 *
 * - Every weapon a pawn carries (`ThingView::carried`) is drawn: the one in the hands, the others holstered
 *   on the body (rifle on the back, sidearm on the right hip, melee weapon on the left hip).
 * - A weapon switch (`switchSlot`, `switchStepsLeft`) is shown as it happens: the weapon in the hands goes to
 *   its holster, then the new one comes up, over the steps the sim takes.
 * - A melee swing is a procedural pose track (MeleePose.h) timed to the sim: the wind-up draws the weapon
 *   back, the blow lands on the step of the MeleeHit event, then follow-through and recovery. Blocks hold the
 *   weapon across the chest while the snapshot says `blocking`; a sidestep dips and tips the body.
 * - A hit freezes both pawns for a moment (hit-stop), makes blood or sparks and a flinch (UFightSubsystem).
 * - The player's keys in direct mode: the left mouse button swings a melee weapon (or fists) at the pawn in
 *   front or straight ahead, the right mouse button holds the weapon up to block (or, with a shield on the arm,
 *   holds the shield up facing the camera), Q brings up the next carried weapon.
 * - A worn shield (docs/design/shields.md) is held on the left arm, comes up in front while `shieldUp`, isn't
 *   shown while `shieldSlung` (colony::shieldPlaceFor); a hit it takes (ShieldBlocked) throws sparks off it.
 *
 * Console: Weapons.Draw (0 draws no weapons).
 */
UCLASS()
class RIM3D_API UWeaponDrawSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	// --- The player's keys (direct mode). The keys call these; tests call them directly. ---

	/** Swings the weapon in the hands (or fists) at the pawn in front of the colonist, else straight ahead.
	 *  False (and nothing sent) if not in direct mode, the game is paused, an order went out this step, or the
	 *  pawn is not ready to swing. */
	bool Swing();
	/** Elden Ring style melee (snapshot souls, docs/design/souls-combat.md): one press is one attack, light or heavy, a
	 *  running or jump attack when sprinting or in the air. Not held back by the swing under way: the sim keeps the
	 *  press and plays it when the combo opens. bHold: the heavy button is still held (a charged heavy until released). */
	bool SoulsSwing(bool bHeavy, bool bHold, bool bThrust = false);
	/** The player's colonist holds a melee weapon that thrusts (sneed 2026-11-29: the mouse wheel click). */
	bool CanThrust() const;
	/** Lets go of a held (charging) heavy. */
	bool SoulsRelease();
	/** Holds the melee weapon up to block. False unless the colonist holds a melee weapon and is ready. */
	bool Block();
	/** Right mouse with a shield on the arm: raises the shield (facing where the camera looks) or lowers it. Sends a
	 *  ShieldCommand when the wish changes, and again when the camera turns more than 15 degrees. False if nothing went out. */
	bool HoldShield(bool bUp);
	/** Tests: hold the right mouse button from code (`bScripted` false gives it back to the mouse). */
	void ScriptRightMouse(bool bScripted, bool bHeld) { bScriptedRight = bScripted; bScriptRightHeld = bHeld; }
	/** First person, aimed along the gun's own sights: they show where it shoots, not the crosshair. */
	bool HidesCrosshair() const;
	/** ...and the lit dot in the glass of its sight, where there is one: the shot goes there. False: none to draw. */
	bool GetSightDot(FLinearColor& Out) const;
	/** What the scope of the gun held in first person shows across, degrees; 0 for a gun whose hold has no scope. */
	float GetViewScopeFov() const;
	/** How much of the usual narrowing of the view aiming brings with the weapon now held in first person (1: all of it). */
	float GetViewAimZoom() const;
	/** Tests: frames a gun was held before the eyes and the body was looked out of, where that gun is in the view (cm: ahead,
	 *  right, up), and how far short of it a hand stayed (cm). */
	int32 GetViewGunFrames() const { return ViewGunFrames; }
	int32 GetViewBodyFrames() const { return ViewBodyFrames; }
	const FTransform& GetViewGunPlace() const { return ViewGun.GunInView; }
	float GetViewGunShort() const { return ViewGun.WristShort; }
	/** Whether this pawn's view has a shield on its arm (worn, not slung behind a two-handed weapon). */
	static bool HasShieldOnArm(const colony::ThingView& View);
	/** Each material slot of a model: material, parent, base colour map and factor, metallic and roughness (for the logs and tests). */
	static FString DescribeMaterials(const UStaticMesh* Mesh);
	/** Q: starts bringing up the next carried weapon. False if there is nothing else to take. */
	bool SwitchNext();
	/** Starts switching to the weapon in this slot (0 rifle, 1 sidearm, 2 melee). */
	bool SwitchTo(int32 Slot);
	/** The pawn the swing would go at now: the nearest enemy in reach in front of the colonist, else none. */
	colony::Entity FindSwingTarget() const;
	/** Settings > Controls "Swing where you click": the way from the colonist to the crosshair, or to the spot under the
	 *  mouse pointer when it shows (unit, the sim's x and y). False with the setting off or while locked on. */
	bool GetClickWay(FVector2D& OutWay) const;
	/** Tests: as if "Swing where you click" were on, without touching the player's settings. */
	void ScriptSwingWhereClicked(bool bOn) { bScriptedClickWay = bOn; }

	// --- What is on screen ---

	/** The mesh drawn for the weapon in this display slot (0 rifle, 1 sidearm, 2 melee, 3 other), if any. */
	UStaticMeshComponent* GetSlotComponent(colony::Entity Pawn, int32 Slot) const;
	/** The component of the weapon in a pawn's hands (what the sim calls `weapon`), if it has one. */
	UStaticMeshComponent* GetHandsComponent(colony::Entity Pawn) const;
	/** The weapon in a pawn's hands and where it was drawn against the body in the last pose (world, carried along with the
	 *  body since): what a test measures an arm against, as a tick runs before this frame's pose is made. False without. */
	bool GetDrawnGun(colony::Entity Pawn, const UStaticMeshComponent*& OutGun, FTransform& OutWorld) const;
	/** The mesh drawn for the pawn's shield (on the arm, raised or slung), if it wears one. */
	UStaticMeshComponent* GetShieldComponent(colony::Entity Pawn) const;
	/** 0 shield lowered to 1 raised, as drawn now. */
	float GetShieldRaise(colony::Entity Pawn) const;
	/** Tests: how the weapon and stance were drawn on this pawn last frame (pinned, why not, the stance clip and weights). */
	FString DescribePawn(colony::Entity Pawn) const;
	/** Tests: frames an impale's blade was turned fully through a chest, and how far its line passed from the chest's centre (cm). */
	int32 GetImpaleFrames() const { return ImpaleFrames; }
	/** Presses parry for the person you play; false if this step already has an order or it can't. */
	bool ParryPress();
	/** The timed parry (smoke tests): presses sent, parries told by the sim, frames the weapon was drawn fully up. */
	int32 GetParryOrders() const { return ParryOrders; }
	int32 GetMeleeParries() const { return MeleeParries; }
	int32 GetParryFramesDrawn() const { return ParryFramesDrawn; }
	/** Zeushammer slams that burst the ground where the head landed. */
	int32 GetSlamBursts() const { return SlamBursts; }
	/** Glowing blades (defs `visual.glow`) lit last frame. */
	int32 GetGlowingBlades() const { return GlowingBladesShown; }
	float GetImpaleMiss() const { return ImpaleMiss; }
	/** Weapons drawn in the hands of pawns now. */
	int32 CountWeaponsInHands() const;
	/** How fast a shown spinning gun part (the minigun's barrels) turns, 0 to 1 of its top speed (the motor loop's pitch). */
	float GetSpinShare(colony::Entity Pawn) const;
	/** Weapons drawn on one pawn, in the hands and on the body. */
	int32 CountVisibleWeapons(colony::Entity Pawn) const;
	/** "Q switch:  [rifle]  revolver  club": what the pawn carries, the one in the hands in brackets. */
	FString DescribeCarried(const colony::ThingView& View) const;
	/** Whether the weapon def shoots (has a gun verb); melee weapons and nothing do not. */
	bool IsGun(colony::DefId Weapon) const;
	/** The mesh of a weapon def's own shapes (`visual.parts`, grip at the origin), and of a shield in a stuff; made once. */
	UStaticMesh* GetWeaponMesh(colony::DefId Weapon);
	UStaticMesh* GetShieldMesh(colony::DefId Shield, colony::DefId Stuff);
	/** Tests: where the weapon in this slot rides when holstered (world), and its place (WeaponHolster::EPlace). False
	 *  without a holster from the body's bones. */
	bool GetHolster(colony::Entity Pawn, int32 Slot, FTransform& OutWorld, int32& OutPlace) const;
	/** 0 holstered to 1 drawn: how ready the pawn holds its weapon now (docs/design/weapon-hold.md). */
	float GetReady(colony::Entity Pawn) const;
	/** Gun range smoke reads the weapon raise independently of the camera and cooldown. */
	float GetWeaponAim(colony::Entity Pawn) const;
	/** A bow in the pawn's hands (docs/design/bows.md): where its nocked arrow's point is (world), whether it is a bow at
	 *  all, and the draw now (cm the string is pulled back, how much the string hand holds it 0 to 1, the arrow shown:
	 *  0 none, 1 nocked, 2 in the hand). False without a bow in the hands. */
	bool GetBowArrowTip(colony::Entity Pawn, FVector& OutTip) const;
	bool GetBowState(colony::Entity Pawn, float& OutDrawCm, float& OutHook, int32& OutArrow) const;
	/** A thrown weapon in the pawn's hands (the pila): its point as drawn a moment ago (the flying one starts there). */
	bool GetThrownTip(colony::Entity Pawn, FVector& OutTip) const;
	/** Tests: pilas shown on backs last frame, frames a hand pila was turned to its aim, frames one was hidden (thrown,
	 *  not yet drawn), and draws seen taking one off a back. */
	int32 GetPilaBackShown() const { return PilaBackShownLast; }
	int32 GetPilaAimFrames() const { return PilaAimFrames; }
	int32 GetPilaHiddenFrames() const { return PilaHiddenFrames; }
	int32 GetPilaGrabs() const { return PilaGrabs; }
	/** How far a bow's archer leans with the aim now (degrees, up positive; 0 with no bow up). */
	float GetBowLean(colony::Entity Pawn) const;
	/** The drawn string pieces for the smokes: each one's length, middle in the bow's space and whether it shows. */
	FString DescribeBowString(colony::Entity Pawn) const;
	/** Whether the pawn's bow is up now (aimed, the trigger held, or an AI's aim at its target): the aim stance, the
	 *  string hand set on the string. */
	bool IsBowDrawing(const colony::ThingView& View, bool bControlled) const;
	/** Whether its string is being pulled back now: the player only while the trigger is held (sneed 2026-12-04: "it
	 *  draws automatically for me, it should be undrawn until I click to draw"), an AI while it aims at its target. */
	bool IsBowPulling(const colony::ThingView& View, bool bControlled) const;
	/** Tests: bows set up (a string and an arrow part found), shots seen loosed from one, frames a bow was held drawn, and
	 *  the longest draw seen (cm). */
	int32 GetBowsMade() const { return BowsMade; }
	int32 GetBowsLoosed() const { return BowsLoosed; }
	int32 GetBowAnchorFrames() const { return BowAnchorFrames; }
	int32 GetBowDrawFrames() const { return BowDrawFrames; }
	float GetBowMostDrawCm() const { return BowMostDrawCm; }

	// --- Counted for the smoke test ---

	int32 GetSwingOrders() const { return SwingOrders; }
	int32 GetBlockOrders() const { return BlockOrders; }
	int32 GetSwitchOrders() const { return SwitchOrders; }
	int32 GetShieldOrders() const { return ShieldOrders; }
	int32 GetShieldBlocksSeen() const { return ShieldBlocksSeen; }
	int32 GetSwingsSeen() const { return SwingsSeen; }
	int32 GetHitsSeen() const { return MeleeHits; }
	int32 GetDeflectedSeen() const { return MeleeDeflected; }
	int32 GetBlockedSeen() const { return MeleeBlocked; }
	int32 GetDodgedSeen() const { return MeleeDodged; }
	int32 GetMissedSeen() const { return MeleeMissed; }
	int32 GetDodgeActions() const { return DodgeActions; }
	int32 GetBlockActions() const { return BlockActions; }
	int32 GetSwitchesStarted() const { return SwitchesStarted; }
	int32 GetSwitchesDone() const { return SwitchesDone; }
	int32 GetHitStopsPlayed() const { return HitStopsPlayed; }
	/** The sim step the last MeleeHit arrived in. */
	int64 GetLastHitStep() const { return LastHitStep; }
	/** Hit moments that arrived with the blow on screen within 2.5 steps of landing, and those with the picture further
	 *  behind (it is then snapped to the blow), and the most steps it was behind. */
	int32 GetHitsOnTime() const { return HitsOnTime; }
	int32 GetHitsLate() const { return HitsLate; }
	/** Blows that landed while the attacker's body showed no swing to time them by (pushed into a stagger mid-swing). */
	int32 GetHitsUntimed() const { return HitsUntimed; }
	/** Frames a weapon in the hands was drawn away from its hand, and times the drawing put it back in the hand
	 *  (sneed 2026-11-20: "the weapon then floats but the hand animations still work"); finisher frames drawn. */
	int32 GetFloatFrames() const { return FloatFrames; }
	int32 GetFloatFixes() const { return FloatFixes; }
	int32 GetFinisherFrames() const { return FinisherFrames; }
	/** The most a long gun was slid forward so its stock cleared the head (cm, smoke tests and Weapons.Debug). */
	float GetStockSlideCm() const { return StockSlideCm; }
	/** The most a long gun at the low ready was slid back so its grip is a bent arm's reach from the shoulder (cm). */
	float GetReadySlideCm() const { return ReadySlideCm; }
	int32 GetRecoilKicksDrawn() const { return RecoilKicksDrawn; }
	float GetUnderarmPushCm() const { return UnderarmPushCm; }
	float GetUnderarmDeepestCm() const { return UnderarmDeepestCm; }
	void ResetUnderarmPush() { UnderarmPushCm = UnderarmDeepestCm = 0.0f; }
	float GetReadyForwardCm() const { return ReadyForwardCm; }
	/** Support-hand grips moved onto the gun's model (SeatOffOnShape): the farthest move, cm, and frames moved. */
	float GetOffSeatCm() const { return OffSeatCm; }
	int32 GetOffSeatFrames() const { return OffSeatFrames; }
	/** The worst gap seen between a held weapon's grip and its hand (cm) since the last call, and resets it. */
	float TakeWorstGripGap() { const float W = WorstGripGap; WorstGripGap = 0.0f; return W; }
	/** The last finisher frame: the weapon's point and the body point it is driven at (world cm). */
	FVector GetFinisherTip() const { return FinisherTip; }
	FVector GetFinisherGoal() const { return FinisherGoal; }
	/** For the player's colonist: why the weapon in its hands was or wasn't held at its place this frame (smoke tests). */
	FString GetPinDebug() const;
	float GetFinisherShort() const { return FinisherShort; }
	/** Reloads (docs/design/reloading.md) seen begin, those drawn with the gun in its moving pieces, their sounds, and
	 *  empty magazines let fall. */
	int32 GetReloadsDrawn() const { return ReloadsDrawn; }
	int32 GetReloadsInParts() const { return ReloadsInParts; }
	int32 GetReloadSoundsPlayed() const { return ReloadSoundsPlayed; }
	int32 GetMagazinesDropped() const { return MagazinesDropped; }
	float GetMaxStepsBehind() const { return MaxStepsBehind; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FDisplayed
	{
		TWeakObjectPtr<UStaticMeshComponent> Component;
		colony::DefId Def;
		/** A real gun model (assets/guns.json): its body is Component, its other parts ride on it. */
		bool bArt = false;
		// Keep the last held pose in actor space while a work tool takes ownership of both hands.
		FTransform LastHeld = FTransform::Identity;
		bool bLastHeld = false;
		TArray<TWeakObjectPtr<UStaticMeshComponent>> Parts;
		/** Each of Parts' index in the gun's assets/guns.json parts, and a spinning part's speed (turns a second) and angle. */
		TArray<int32> PartDefs;
		float SpinSpeed = 0.0f;
		float SpinAngle = 0.0f;
		float SpinShare = 0.0f;  // SpinSpeed over the part's top speed (0 to 1): the motor sound follows it
		/** Its holster this frame from the body's bones (WeaponHolster): whether there is one, the place (EPlace) and
		 *  the transform (world). */
		bool bBoneHolster = false;
		uint8 HolsterPlace = 0;
		FTransform HolsterWorld = FTransform::Identity;
		/** A glowing blade (defs `visual.glow`, the monosword's plasma, sneed 2026-11-30): its sheath (the overlay
		 *  material), its own light, and how lit it is (0 sheathed to 1 wielded). */
		TWeakObjectPtr<UMaterialInstanceDynamic> GlowSheath;
		TWeakObjectPtr<UPointLightComponent> GlowLight;
		TWeakObjectPtr<UStaticMeshComponent> GlowShell;
		float Glow = 0.0f;
		bool bGlowMade = false;
		/** A bow (docs/design/bows.md): its string drawn as two pieces from the limb tips to the nock (the model's own
		 *  straight string hidden), its nocked arrow (a part of the model), and the draw: how far the string hand has the
		 *  string (0 to 1), whether it holds it, the nock (body space), the last shot seen and the time since it was
		 *  loosed, and the longest wait for the next arrow (to turn steps left into progress). */
		bool bBow = false;
		int32 BowStringPart = INDEX_NONE;
		int32 BowArrowPart = INDEX_NONE;
		TWeakObjectPtr<UStaticMeshComponent> BowStrings[2];
		float BowHook = 0.0f;
		bool bBowHooked = false;
		FVector BowNock = FVector::ZeroVector;
		float BowDrawCm = 0.0f;
		float BowLastShot = -1.0f;
		float BowSinceShot = 99.0f;
		float BowReleaseCm = 0.0f;
		int32 BowWaitMax = 0;
		/** 0 none, 1 nocked on the string, 2 in the string hand (being nocked). */
		uint8 BowArrowShown = 0;
		float BowWait = 1.0f;        // how far along the wait for the next arrow is (1: none to wait for)
		bool bInView = false;        // held before the player's eyes (first person): the hands go to the string, not it to them
		float BowPull = 0.0f;        // the draw once the hand has the string, 0 to 1
		float BowHandBack = 0.0f;    // after a shot: the string hand, new arrow in it, held on its way back to the set point (0 to 1)
		bool bBowReachSet = false;   // the string hand's reach is on (to be let go)
		float BowClearW = 0.0f;      // fetching the next arrow: the string arm kept out of the chest (0 to 1, eased)
		/** A thrown weapon (defs `throw`, the pila; WeaponDrawPila.cpp): its throw and draw clips and their release and
		 *  grab moments (clip seconds), the stock on the back (defs `visual.backStock`), how far the hand pila is turned
		 *  to the aim through the wind-up (0 to 1), a short hold on hiding it between the throw clip and the draw clip,
		 *  where the drawn one was on the hand when it was taken off the back, and its point last frame (world). */
		bool bPila = false;
		colony::DefId PilaThrowClip;
		colony::DefId PilaDrawClip;
		float PilaRelease = 0.0f;
		float PilaGrab = 0.0f;
		float PilaDrawEnd = 0.0f;
		TArray<TWeakObjectPtr<UStaticMeshComponent>> PilaBack;
		float PilaAim = 0.0f;
		float PilaGap = 0.0f;
		bool bPilaGrabbed = false;
		FTransform PilaGrabInHand = FTransform::Identity;
		FVector PilaTip = FVector::ZeroVector;
		float PilaTipAge = 99.0f;
		int32 PilaBackShown = 0;
	};

	struct FPawnWeapons
	{
		FDisplayed Slots[GWeaponDisplaySlots];
		/** Dual wielding (sneed 2026-12-08): the off-hand weapon drawn in the left fist, and how far it is out (0 to 1). */
		FDisplayed OffShown;
		float OffReady = 0.0f;
		/** Steps the switch in progress takes (from the Switch action), to turn steps left into progress. */
		int32 SwitchTotal = 0;
		/** The shield: its component, the def and stuff it was made for, and how far it is raised and slung (0 to 1). */
		TWeakObjectPtr<UStaticMeshComponent> Shield;
		uint64 ShieldKey = 0;
		float ShieldRaise = 0.0f;
		float ShieldSlung = 0.0f;
		/** The frame that put the shield on the arm, and its size: set on the final pose too (OnHandsFinal). */
		uint64 FinalShieldFrame = 0;
		float FinalShieldSize = 1.0f;
		/** What the drawing did with this pawn's weapon last frame (smoke tests, DescribePawn). */
		struct FNotes
		{
			bool bSlot = false;  // a weapon was in (or on its way to) the hands
			bool bShow = false;
			bool bHands = false;
			bool bStanding = false;
			bool bHold = false;
			bool bPinTried = false;
			bool bPinned = false;
			bool bStance = false;
			float Height = 0.0f;
			float InHand = 0.0f;
			float Ready = 0.0f;
			float Force = 0.0f;
			float Block = 0.0f;
			float Free = 0.0f;
			float Ride = 0.0f;
			float Aim = 0.0f;
			float Finisher = 0.0f;
			int32 Places = 0;
			int32 FinisherIndex = 0;
			const TCHAR* Why = TEXT("");
			FName Stance;
			float StanceWant = 0.0f;
			FName StanceShown;
			float StanceWeight = 0.0f;
		};
		FNotes Notes;
		/** The gear's size on this body, kept until the body's height changes (0: not worked out). */
		float GearFor = 0.0f;
		colony::GearSize Gear;
		/** 0 holstered to 1 drawn (ready), the other hand's grip on a two-handed weapon (0 to 1), and whether this
		 *  drawing set that grip (so it lets it go once, and leaves other users of the hand IK alone). */
		float Ready = 0.0f;
		float OffHand = 0.0f;
		bool bOffHandSet = false;
		/** The pelvis in the actor's frame when no clip plays, how far the holsters follow it through a clip (0 to 1),
		 *  and the frame they ride in this frame (the slung shield uses it too). */
		FTransform PelvisRest = FTransform::Identity;
		bool bPelvisRest = false;
		float PelvisFollow = 0.0f;
		FTransform BodyFrame = FTransform::Identity;
		/** Weapon first, then the hands (docs/design/weapon-hold.md): how far it is aimed (guns) and raised to block
		 *  (melee), how free the main hand is of its place through a swing or a full-body clip (0 to 1), and whether
		 *  the hands have goals from this drawing (so it lets them go once). */
		float AimBlend = 0.0f;
		float BlockBlend = 0.0f;
		/** The gun's drawn recoil (colony::GunRecoilState: a spring each shot kicks, braced under sustained fire), the
		 *  world time it was last stepped, and the shots fired since. */
		colony::GunRecoilState Recoil;
		float RecoilSteppedAt = -1.0f;
		int32 RecoilShots = 0;
		/** Every shot seen from it (a pump or bolt is worked after each), and its reload as drawn (WeaponDrawReload.cpp). */
		int32 ShotsSeen = 0;
		FReloadDraw Reload;
		FVector ReloadGripAt = FVector::ZeroVector;
		/** A bow up (aimed or drawn), eased 0 to 1, and the pitch its upper body leans to (degrees, up positive). */
		float BowUp = 0.0f;
		float BowPitch = 0.0f;
		/** A two-handed melee weapon at rest in the main hand only (sneed 2026-12-01), 0 to 1, and how long it has been at rest. */
		float RestBlend = 0.0f;
		float RestSeconds = 0.0f;
		float HandFree = 0.0f;
		float SwingBlend = 0.0f;  // a swing with no clip: the weapon itself follows the procedural swing
		/** Through a full-body clip that is not a swing (a roll, a stagger), the weapon rides with the upper body: its
		 *  place in the neck's frame from before the clip (captured while no clip plays), how far it rides (0 to 1). Both
		 *  hands stay on it the whole time, so an arm never crosses the tumbling body and snaps back (sneed 2026-11-24). */
		FTransform WeaponInNeck = FTransform::Identity;
		bool bWeaponInNeck = false;
		float ClipRide = 0.0f;
		bool bShaftRide = false;   // the shaft runs through both fists of a recorded move (executions)...
		float ShaftSlide = 0.0f;   // ...the upper one this far down it from its usual grip, cm
		// A two-handed weapon whose swing a stagger cut off: where that swing had it on the neck, and for how long it has ridden from there.
		FTransform AloneInNeck = FTransform::Identity;
		bool bAloneInNeck = false;
		FTransform RideFrom = FTransform::Identity;
		bool bRideFrom = false;
		float RideSeconds = 0.0f;
		bool bPinned = false;
		/** A held weapon drawn away from its hand this long (real seconds), and how long it is kept on the hand's own
		 *  grip after that (no place, no pinned hands) so it never floats. */
		float FloatSeconds = 0.0f;
		float ForceHandSeconds = 0.0f;
		bool bFloatLogged = false;
		/** The finisher's share of the weapon's pose (0 to 1). */
		float FinisherBlend = 0.0f;
		/** The impale (a riposte, sneed 2026-11-28): how far the blade is turned to run through the victim's chest (0 to 1),
		 *  and the grip and point in the weapon's frame (cm) from the last placing. */
		float ImpaleBlend = 0.0f;
		/** This strong attack's slam has burst the ground already (ImpaleAim). */
		bool bSlamBurst = false;
		colony::Entity ImpaleTarget = colony::kNoEntity;  // the snapshot names the target only through the wind-up
		/** The chest the blade is turned through, eased after the drawn bone (a pinned ragdoll still twitches a
		 *  centimetre or two each frame; aimed at it raw the arm and blade jittered, sneed 2026-11-30), and whose. */
		FVector ImpaleChest = FVector::ZeroVector;
		colony::Entity ImpaleChestOf = colony::kNoEntity;
		/** The timed parry (WeaponDrawParry.cpp): its arms' rule and what that was last given, whom it is with, and this
		 *  weapon's grip and tip and the hands on it in the world without any parry, and the frame they are of. */
		colony::ParryArm Parry;
		colony::ParryArmIn ParryIn;
		colony::Entity ParryFoe = colony::kNoEntity;
		FVector ParryGrip = FVector::ZeroVector;
		FVector ParryTip = FVector::ZeroVector;
		colony::ParryHands ParryHands;
		uint64 ParryFrame = 0;
		FVector PinMain = FVector::ZeroVector;
		FVector PinTip = FVector::ZeroVector;
		/** The weapon's widest cross axis in its own frame (a hammer head's face to face): Z (true) or Y (false), from its box. */
		bool bHeadAlongZ = true;
		/** How far the finisher's weapon had to come back to stay in reach (cm), and the extra forward bend that answers it (degrees). */
		float FinisherShort = 0.0f;
		float FinisherReachBend = 0.0f;
		/** Aimed anchors held steady (sneed 2026-11-23: "whenever i move aiming my character vibrates and wobbles"): the
		 *  head and right shoulder in the actor's frame, smoothed so the step bob of the walk cycle doesn't shake the
		 *  aimed gun (the hands follow the gun, so the arms stay steady; the legs and body animate as before). */
		FVector SteadyHead = FVector::ZeroVector;
		FVector SteadyShoulder = FVector::ZeroVector;
		bool bSteadyValid = false;
		/** The weapon in the hands; a gun is put where this frame's pose holds it once the bones are final (OnHandsFinal). Its component,
		 *  its transform in the main hand's goal, whether it is at its place there (else it rides the hand's bone), the
		 *  frame that asked, and where it ended up in the mesh's space. */
		TWeakObjectPtr<UStaticMeshComponent> FinalGun;
		FTransform FinalGunInGoal = FTransform::Identity;
		bool bFinalGunPlaced = false;
		bool bFinalGunRight = true;
		uint64 FinalGunFrame = 0;
		FTransform FinalGunInMesh = FTransform::Identity;
		bool bFinalGunInView = false;  // it is put on the camera, not in the hand (first person)
		TWeakObjectPtr<USkeletalMeshComponent> FinalGunMesh;
		TWeakObjectPtr<UStaticMeshComponent> FinalGunDrawn;
	};
	/** First person (WeaponDrawFirstPerson.cpp, docs/design/first-person.md): the gun of the person you play before their
	 *  eyes, and the body looked out of. */
	struct FViewGun
	{
		colony::DefId Def;
		bool bFound = false;
		colony::fp::GunHold Hold;
		colony::fp::State State;
		std::vector<colony::fp::ReloadStep> Steps;
		FTransform GunInView = FTransform::Identity;
		FTransform Carry = FTransform::Identity;  // what the other hand has carried away from the gun: from its place there
		FFirstPersonArms Arms;
		float LastYaw = 0.0f;
		float LastPitch = 0.0f;
		double LastHeight = 0.0;
		double Fall = 0.0;
		bool bLook = false;     // those three are the last frame's
		bool bSights = true;
		float WristShort = 0.0f;  // cm a hand stayed short of the gun (tests)
		uint64 Frame = 0;       // the last frame a gun was held so
		TWeakObjectPtr<USkeletalMeshComponent> Mesh;
		TArray<TWeakObjectPtr<USceneComponent>> OnHead;  // hidden with the head
		TWeakObjectPtr<UStaticMeshComponent> HeadShadow;
		float HeadAge = 0.0f;
	};
	FViewGun ViewGun;
	int32 ViewGunFrames = 0;
	int32 ViewBodyFrames = 0;
	bool IsFirstPersonBody(const ASimPawnActor& Actor, const colony::ThingView& View) const;
	bool UpdateViewGun(ASimPawnActor& Actor, const colony::ThingView& View, FPawnWeapons& Pawn, FDisplayed& Shown, const FGunRangeGun* Art,
					   const colony::WeaponHold& Hold, float Size, float InHand, FTransform& OutWorld);
	static void ViewGunOwnSteps(FViewGun& Gun, float Share, colony::fp::Input& In);
	void UpdateViewBody();
	void PlaceViewHead(const USkeletalMeshComponent& Mesh);
	/** Where a bow's string is taken, at rest (the bow's space). */
	static FVector BowNockRest(const FDisplayed& Shown);
	/** How hard guns are drawn kicking (Weapons.Recoil). */
	static float GetRecoilShare();
	/** Whose bones each hooked mesh carries (a mesh is hooked once, for as long as it lives). */
	TMap<TWeakObjectPtr<USkeletalMeshComponent>, uint32> FinalMeshes;
	/** A pawn's bones are final for this frame: its gun goes exactly where the arms were solved to hold it. */
	void OnHandsFinal(TWeakObjectPtr<USkeletalMeshComponent> Mesh);
	int32 FloatFrames = 0;
	int32 FloatFixes = 0;
	int32 FinisherFrames = 0;
	float StockSlideCm = 0.0f;
	float ReadySlideCm = 0.0f;
	int32 RecoilKicksDrawn = 0;
	float UnderarmPushCm = 0.0f;     // the most a gun under the arm was moved out of the body (smoke tests)
	float UnderarmDeepestCm = 0.0f;  // how deep in the body it was before that  // shots whose gun was drawn kicking (smoke tests)
	float ReadyForwardCm = 0.0f;
	float OffSeatCm = 0.0f;
	int32 OffSeatFrames = 0;
	float WorstGripGap = 0.0f;
	FVector FinisherTip = FVector::ZeroVector;
	FVector FinisherGoal = FVector::ZeroVector;
	/** The same for the weapon of the person you play (GetPinDebug). */
	FPawnWeapons::FNotes PinNotes;
	/** How far the last finisher pose was pulled back to stay in the hands (cm). */
	float FinisherShort = 0.0f;
	/** How far ahead of the shoulder (cm, along the facing) the finisher's grip wants to be. */
	float FinisherAhead = 0.0f;
	/** Why PinWeapon or FinisherPose gave up, for PinDebug. */
	const TCHAR* PinFailReason = TEXT("");
	/** The finisher's weapon pose now (docs/design/lock-on.md "Finishers"): drawn, and the one the hands close on (they
	 *  differ for a reverse grip: the blade comes out under the fist), and how much of it shows. False if none. */
	/** Through an impale: the weapon in the hand turned about its grip so the blade runs through the victim's chest. */
	FTransform ImpaleAim(const colony::ThingView& View, FPawnWeapons& Pawn, const FTransform& Weapon);
	/** The timed parry (WeaponDrawParry.cpp, docs/design/parry.md): the weapon brought up across the blow that comes, or, for the
	 *  one who struck it, stopped on the other's. `Placed` is the weapon at its place, `InHand` in the main hand bone's space,
	 *  `Free` how far a clip has the hand; `Hands` where it is drawn without a parry. */
	FTransform DrawParry(ASimPawnActor& Actor, const colony::ThingView& View, FPawnWeapons& Pawn, const colony::WeaponHold& Hold, const FTransform& Placed,
						 const FTransform& InHand, float Free, float Size, const FMakeHumanShape* Shape, const FTransform& Hands);
	bool ParryPoints(const ASimPawnActor& Actor, const FPawnWeapons& Pawn, const colony::WeaponHold& Hold,
					 const USkeletalMeshComponent* Mesh, colony::ParryArmIn& Out) const;
	void OnMeleeParried(const colony::Event& Event);
	/** Who parries whom this frame: by the attacker, the defender and the frame it was drawn. */
	struct FParried
	{
		uint32 Pawn = 0;
		uint64 Frame = 0;
	};
	TMap<uint32, FParried> ParriedBy;
	double ParryPressedAt = -1.0;
	int32 ParryOrders = 0;
	int32 MeleeParries = 0;
	int32 ParryFramesDrawn = 0;
	/** Impales drawn into a chest (frames), and how far the last one's blade line passed from the chest's centre (cm). */
	int32 ImpaleFrames = 0;
	int32 SlamBursts = 0;
	int32 RagdollStrikes = 0;  // blows drawn on a lying ragdoll's chest instead of the sim spot
	float ImpaleMiss = -1.0f;
	bool FinisherPose(const ASimPawnActor& Actor, const colony::ThingView& View, const HoldDraw::FPoints& Points, float Size, FTransform& OutDrawn,
					  FTransform& OutPinned, float& OutWeight);

	void OnSimEvent(const colony::Event& Event);
	void OnMeleeSwing(const colony::Event& Event);
	void OnMeleeHit(const colony::Event& Event);
	void OnPawnAction(const colony::Event& Event);
	void OnShieldBlocked(const colony::Event& Event);
	void UpdateShield(ASimPawnActor& Actor, const colony::ThingView& View, FPawnWeapons& Pawn, bool bShow, float Size,
					  const colony::GearUse& Use, const WeaponHolster::FBody* Body);
	/** Whether a lineage has wings (colony::lineageHasWings), kept per lineage. */
	bool HasWings(const colony::DefDatabase& Defs, colony::DefId Lineage);
	/** OnHandsFinal is called for this pawn once each pose of its mesh is final. */
	void HookFinalBones(USkeletalMeshComponent* Mesh, colony::Entity Pawn);
	UStaticMesh* ShieldMesh(colony::DefId Shield, colony::DefId Stuff);
	bool LoadSolidMaterial();
	void UpdatePawn(ASimPawnActor& Actor, const colony::ThingView& View);
	void UpdatePlayerInput();
	UStaticMesh* WeaponMesh(colony::DefId Weapon);
	void DestroyDisplayed(FDisplayed& Shown);
	/** The blade's plasma glow and light (defs `visual.glow`): lit by `Wanted` (0 to 1, how far it is in the hands). */
	void UpdateBladeGlow(FDisplayed& Shown, float Wanted, float Size);
	/** The off-hand weapon of a dual wielder (View.offhand) in the left fist while the weapons are out. */
	void UpdateOffHandWeapon(ASimPawnActor& Actor, const colony::ThingView& View, FPawnWeapons& Pawn, bool bShow, float Size);
	/** A bow's string, nocked arrow and draw this frame (WeaponDrawBow.cpp, docs/design/bows.md). */
	void UpdateBow(ASimPawnActor& Actor, const colony::ThingView& View, FDisplayed& Shown, bool bShow, bool bInHands, bool bControlled, float FrameDelta);
	/** A thrown weapon (the pila): the stock on the back, the hand one hidden once thrown and till the next is taken off
	 *  the back, turned to the aim through the wind-up and brought from the back to the hand (WeaponDrawPila.cpp). May
	 *  change World (the hand one's place) and sets bOutHideHand. */
	void UpdatePila(ASimPawnActor& Actor, const colony::ThingView& View, FDisplayed& Shown, const colony::WeaponHold& Hold, bool bShow, bool bBackShown, bool bInHands,
					bool bControlled, float Size, float PilaDelta, FTransform& World, bool& bOutHideHand);
	/** Sets a displayed weapon up as a thrown one if its def has a `throw` block (MakeDisplayed). */
	void SetUpPila(ASimPawnActor& Actor, FDisplayed& Shown);
	/** Whether the pawn plays its weapon's throw or draw clip now (its hands then follow the clip). */
	bool IsThrowClip(const colony::ThingView& View) const;
	/** Sets a displayed weapon up as a bow if its model has a string and an arrow part (MakeDisplayed). */
	void SetUpBow(ASimPawnActor& Actor, FDisplayed& Shown, const FGunRangeGun& Art);
	/** The reload as drawn (WeaponDrawReload.cpp): its clock, the hands' places and its sounds, before the weapon is placed;
	 *  then the gun in its moving pieces, once it is. */
	void UpdateReloadDraw(ASimPawnActor& Actor, const colony::ThingView& View, FPawnWeapons& Pawn, const FVector& GripAt);
	void DrawReloadParts(ASimPawnActor& Actor, const colony::ThingView& View, FPawnWeapons& Pawn, FDisplayed& Shown, const FGunRangeGun* Art, bool bVisible);
	static void StopReloadDraw(FReloadDraw& Draw);
	/** An empty magazine let go of: it falls, clatters and lies there a while. Drawn only. */
	struct FDroppedMagazine
	{
		TWeakObjectPtr<UStaticMeshComponent> Component;
		FString Kind;
		int32 Level = 0;
		FVector Middle = FVector::ZeroVector;  // of the model, in its own frame
		FVector ThinAxis = FVector::RightVector;
		float HalfThick = 1.0f;
		double Scale = 1.0;
		FVector Position = FVector::ZeroVector;
		FVector Velocity = FVector::ZeroVector;
		FQuat Turn = FQuat::Identity;
		FVector Spin = FVector::ZeroVector;
		double Floor = 0.0;
		float Age = 0.0f;
		bool bLanded = false;
		bool bRest = false;
	};
	TArray<FDroppedMagazine> DroppedMagazines;
	void DropMagazine(ASimPawnActor& Actor, const colony::ThingView& View, const UStaticMeshComponent& From, const FString& Kind);
	void UpdateDroppedMagazines();
	int32 ReloadsDrawn = 0;
	int32 ReloadsInParts = 0;
	int32 ReloadSoundsPlayed = 0;
	int32 MagazinesDropped = 0;
	int32 PilaBackShownNow = 0;
	int32 PilaBackShownLast = 0;
	int32 PilaAimFrames = 0;
	int32 PilaHiddenFrames = 0;
	int32 PilaGrabs = 0;
	/** Blades glowing this frame (smoke tests). */
	int32 GlowingBlades = 0;
	int32 GlowingBladesShown = 0;
	bool MakeDisplayed(ASimPawnActor& Actor, FDisplayed& Shown, colony::DefId Def, const FGunRangeGun* Art);
	void UpdateStance(ASimPawnActor& Actor, const colony::ThingView& View, FPawnWeapons& Pawn, bool bShow, bool bControlled);
	/** A bow held up in its aim stance (bows.md "Aiming up and down"). */
	bool BowStanceUp(const ASimPawnActor& Actor, const colony::ThingView& View, const colony::WeaponHold& Hold, bool bControlled, bool bStance) const;
	/** The pitch (degrees, up positive) from the archer's shoulders to what it shoots at. */
	float BowAimPitch(const ASimPawnActor& Actor, const colony::ThingView& View, bool bControlled) const;
	/** Holds the weapon at its style's place on the body and puts both hands on its grips (the arm solver's goals);
	 *  OutWeaponInHand is the weapon in the main hand bone's space. False when the hold has no place or the body no
	 *  MakeHuman hands (the weapon then follows the hand as before). */
	bool PinWeapon(ASimPawnActor& Actor, const colony::ThingView& View, FPawnWeapons& Pawn, const colony::WeaponHold& Hold, const HoldDraw::FPoints& Points,
				   float Size, float BodyPlace, bool bControlled, float Alpha, const WeaponHolster::FDrawPath& DrawPath, FTransform& OutWeaponInHand, FTransform& OutWeaponWorld,
				   const FMakeHumanShape* Shape = nullptr);
	UStaticMeshComponent* MakeComponent(ASimPawnActor& Actor, UStaticMesh* Mesh);
	void HoldPose(int32 Slot, float Height, FVector& OutLocation, FRotator& OutRotation) const;
	void HolsterPose(int32 Slot, float Height, FVector& OutLocation, FRotator& OutRotation) const;
	bool DrawOn() const;
	/** The controlled colonist's view in direct mode, with the bridge; null if the player is not in direct mode. */
	const colony::ThingView* ControlledView(USimSubsystem*& OutBridge) const;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> SolidMaterial;

	UPROPERTY()
	TMap<uint32, TObjectPtr<UStaticMesh>> Meshes;

	UPROPERTY()
	TMap<uint64, TObjectPtr<UStaticMesh>> ShieldMeshes;

	TMap<uint32, FPawnWeapons> Weapons;
	/** The same for the people over the line (BeyondBodies.h); in Weapons while they are drawn. */
	TBeyondBodies<FPawnWeapons> BeyondWeapons;
	void OnCrossed(const FSimCrossing& Crossing);
	void OnPassed(const FSimPassing& Passing);
	/** The weapons of everybody on the map the bridge shows. */
	void DrawShown(USimSubsystem& Source, const USimPawnSubsystem& Pawns);
	FDelegateHandle CrossedHandle;
	FDelegateHandle PassedHandle;
	/** colony::holdFor by weapon def, and what a worn piece adds under a holster by its def: read from the defs once
	 *  (docs/design/crowd-fps.md). Both empty again with a new sim. */
	struct FHeldAs
	{
		bool bFound = false;
		colony::WeaponHold Hold;
	};
	TMap<uint32, TUniquePtr<FHeldAs>> Holds;
	bool HoldOf(const colony::DefDatabase& Defs, colony::DefId Weapon, colony::WeaponHold& Out);
	struct FWornBulk
	{
		bool bTorso = false;
		bool bLegs = false;
		bool bMiddle = false;
		bool bShell = false;
		bool bArmour = false;
	};
	TMap<uint32, FWornBulk> WornBulks;
	TMap<uint32, bool> WingedLineages;
	FWornBulk BulkOf(const colony::DefDatabase& Defs, colony::DefId Worn);
	void HolsterBulk(const colony::DefDatabase& Defs, const colony::Snapshot& Snapshot, const colony::ThingView& View, float& OutTorso, float& OutHip);
	int32 BowsMade = 0;
	int32 BowsLoosed = 0;
	int32 BowAnchorFrames = 0;
	int32 BowDrawFrames = 0;
	float BowMostDrawCm = 0.0f;
	/** World seconds each pawn last fired (ShotFired), for a minigun's spinning barrels. */
	TMap<uint32, float> LastShotAt;
	FDelegateHandle EventHandle;
	TWeakObjectPtr<USimSubsystem> BridgeSource;
	int32 LastGeneration = -1;
	int64 LastOrderStep = -1;
	/** A click during a swing is kept this long (real seconds) and swings the moment the last one lets it (sneed
	 *  2026-11-24: "make sure you can still punch immediately after so there's no delay between"). */
	double SwingBufferedUntil = 0.0;
	/** A souls press not sent yet (one order per step): kept until the next step, as heavy or light. */
	bool bSoulsPending = false;
	bool bThrustPending = false;
	double ThrustPendingAt = 0.0;
	bool bSoulsPendingHeavy = false;
	double SoulsPendingAt = 0.0;
	/** A heavy press is held: its release goes to the sim (the charge ends). */
	bool bSoulsHolding = false;
	/** The attack button went down at this real time and is still down: let go before WeaponSoulsHeavyHoldSeconds it is a
	 *  light attack, held past it a heavy that charges while held (sneed 2026-11-27: hold left click for the strong attack). */
	bool bSoulsButtonDown = false;
	bool bSoulsHeavyFired = false;
	double SoulsButtonAt = 0.0;
	bool bSoulsReleasePending = false;
	float FrameDelta = 0.0f;
	/** The right-mouse shield: whether the player wants it up, for which pawn, the way it was last sent and when (real seconds). */
	bool bShieldWanted = false;
	bool bScriptedClickWay = false;
	bool bScriptedRight = false;
	bool bScriptRightHeld = false;
	colony::Entity ShieldPawn = colony::kNoEntity;
	FVector2D ShieldDirSent = FVector2D::ZeroVector;
	double ShieldSentAt = -1.0;

	int32 SwingOrders = 0;
	int32 BlockOrders = 0;
	int32 SwitchOrders = 0;
	int32 ShieldOrders = 0;
	int32 ShieldBlocksSeen = 0;
	int32 SwingsSeen = 0;
	int32 MeleeHits = 0;
	int32 MeleeDeflected = 0;
	int32 MeleeBlocked = 0;
	int32 MeleeDodged = 0;
	int32 MeleeMissed = 0;
	int32 DodgeActions = 0;
	int32 BlockActions = 0;
	int32 SwitchesStarted = 0;
	int32 SwitchesDone = 0;
	int32 HitStopsPlayed = 0;
	int64 LastHitStep = -1;
	int32 HitsOnTime = 0;
	int32 HitsLate = 0;
	int32 HitsUntimed = 0;
	float MaxStepsBehind = 0.0f;
};
