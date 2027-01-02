#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Abilities.h"
#include "ColonySim/CastMotion.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/PortalWay.h"
#include "ColonySim/Spells.h"

#include "KeyBindings.h"

#include "SpellSubsystem.generated.h"

class AActor;
class AProtagonistPawn;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class USimSubsystem;
class UStaticMesh;
class UStaticMeshComponent;
struct FAbilityTile;

namespace colony
{
	struct AbilityDef;
	struct AbilityView;
	struct SpellCastView;
	struct Snapshot;
}

/** What it drew and did (smoke test `spells`). */
struct FSpellStats
{
	int32 CastFrames = 0;     // frames a fire or a storm in a hand was drawn
	int32 BallFrames = 0;     // frames x fireballs in the air
	int32 GuideFrames = 0;
	int32 Bursts = 0;
	int32 Strikes = 0;
	int32 CommandsSent = 0;
	float HighestPower = 0.0f;
	int32 BodyFrames = 0;     // frames x bodies the casting motion was laid on
	float MostSwing = 0.0f;   // the farthest a casting hand moved in a sim second, metres
};

/**
 * The spells cast with the hands, on screen (docs/design/abilities.md, "Spells"). The sim decides everything (colony::SpellSystem);
 * this reads the keys and the mouse while you walk your character, sends the commands and draws:
 *
 * - Fireball (8): the key starts it at once and it swells in the open hand. The left button lobs it where the crosshair is, the
 *   right one at whoever you are locked on to, at whatever size it has; the key again puts it out. Full, it goes by itself after
 *   two seconds.
 * - Thunderbolt (9): the key marks a spot, the left button calls the lightning down there, the right one on whoever you are
 *   locked on to. The spot stays where it was; you can walk about.
 * - Cone of cold (7): the key is all there is to it. A breath later icy wind blasts out of both hands the way the crosshair points,
 *   with nothing on the screen before it (sneed 2026-12-25). UFrostSubsystem draws it and the ice.
 * - Blink (6): a tap goes as far ahead as feet could have gone. Held, it shows where that is, and goes there on release.
 * - Knell (-): a tap sends three pulses at the crosshair. Held, the world slows down and the left button marks whom each pulse is for;
 *   it goes on release, with the third mark, or after three seconds.
 * - Frostbolt (=): the key starts it, a splinter grows over the palm; the left button sends it straight ahead, the right one at whoever
 *   you are locked on to. Always full grown: thrown too early, it goes the moment it is.
 * - Starless maw ([): the key marks a spot, the left button opens it there.
 * - Dimensional door (Num .): the key shows where its far end would open and how far that is; the wheel's click takes it off the ground
 *   and the wheel sends it off or draws it nearer; the left button opens it. UPortalSubsystem draws the door.
 * - Chain lightning ('): the key is all there is to it, as with the cone; ULightningBoltSubsystem draws it.
 * - Flight (Backspace): the key, and they rise; the key again and they come down. ULevitateSubsystem has the rest of it.
 * UArcaneFxSubsystem draws blink, knell, frostbolt and maw.
 *
 * And for anybody who casts: the arm, the fire in the hand (M_SpellFire, art step spell-art), its light, the burst's
 * shock wave, the arcs round a hand that calls lightning and over the spot just before it strikes, and the sounds. The ball
 * in the air and its burst are USpellGasSubsystem's simulated gas. The bolt itself is ULightningBoltSubsystem's, the aim USpellGuideSubsystem's, the flames that stay UFireSubsystem's.
 */
UCLASS()
class RIM3D_API USpellSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** The player is choosing a spot or has fire in the hand: the mouse buttons are the spell's. */
	bool IsAiming() const { return AimSlot >= 0; }
	/** The wheel turned: while a dimensional door is aimed it sends its far end off or draws it nearer. */
	bool HandleWheel(float Notches);
	/** The way (world yaw, degrees) somebody casting faces; false when they aren't. */
	bool GetFacing(colony::Entity Pawn, float& OutYaw) const;
	/** The bar's tile of a spell: its key, whether it is chosen, how long it can still be held. False: not a spell. */
	bool FillTile(int32 Slot, FAbilityTile& Tile) const;

	/** For the smoke test: cast that slot's spell at a point (metres), and let go of the fire, as the mouse would. */
	void CastForTest(int32 Slot, const FVector& At);
	void ReleaseForTest();
	void PutOutForTest();
	/** For the smoke test: the next pulse of the knell is for that one. */
	void MarkForTest(colony::Entity Whom);
	const FSpellStats& GetStats() const { return Stats; }

	/**
	 * This body casts now: call it every frame while it does, for any ability, and stop calling when it ends or breaks off. The
	 * motion eases in, follows and lets go by itself (colony::cast::Motion). In.speed is filled in here.
	 */
	void CastWith(colony::Entity Caster, const colony::cast::Input& In);
	/** Its body still moves for a cast, or for the end of one. */
	bool IsBodyCasting(colony::Entity Caster) const;
	/** How far a roar or a breath of fire has the mouth open, 0 to 1 (ASimPawnActor's face). */
	float GetOpenMouth(colony::Entity Caster) const;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** The arm of one caster and what is in the hand. */
	struct FHandLook
	{
		FVector Palm = FVector::ZeroVector;      // world: the middle of the fire
		FVector PalmSpeed = FVector::ZeroVector;
		FVector Toward = FVector::ForwardVector;  // where it is aimed
		float Power = 0.0f;
		float BallCm = 0.0f;
		uint8 Kind = 1;
		uint8 Phase = 0;
		float PhaseT = 0.0f;
		bool bCasting = false;
		bool bPlaced = false;                    // Palm holds last frame's
	};
	/** One body casting. */
	struct FCastBody
	{
		colony::cast::Motion Motion;
		colony::cast::Input In;
		FVector Before = FVector::ZeroVector;    // the body, for its speed
		FVector Hand = FVector::ZeroVector;      // the drawn right hand, from the body
		float Mouth = 0.0f;                      // how far it is open
		bool bFed = false;
		bool bSeen = false;
	};
	/** One ball of fire, in a hand or in the air. */
	struct FBallLook
	{
		TWeakObjectPtr<UStaticMeshComponent> Mesh;
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
		TWeakObjectPtr<UPointLightComponent> Light;
		FVector Before = FVector::ZeroVector;
		FVector Drift = FVector::UpVector;
		float Clock = 0.0f;
		uint64 Seen = 0;
	};

	void OnSimEvent(const colony::Event& Event);
	AProtagonistPawn* GetWalker() const;
	const colony::AbilityView* FindMine() const;
	const colony::SpellCastView* FindMyCast() const;
	const colony::AbilityDef* DefOf(int32 Slot) const;
	void PressSpell(int32 Slot);
	void StopAiming();
	/** The key of the action bar's slot this spell sits in. */
	ERim3DAction KeyOf(int32 Slot) const;
	void Say(const FString& What);
	/** Where the crosshair is, metres: a point, or with bOpen a direction. */
	void Aim(int32 Slot);
	void ReadMouse();
	void Send(colony::AbilityAction Action, int32 Slot, bool bAtFocus);
	/** The keys that are held to choose and act on release: blink and knell. */
	void ReadHeld(float DeltaTime);
	void SlowWorld(bool bSlow);
	/** The way somebody casts: what is aimed at, or simply that way. */
	FVector TowardOf(const colony::SpellCastView& Spell) const;
	void DrawGuide();
	void DrawReadout();
	void DrawDoorReadout(float Scale, const colony::AbilityDef& Def);

	bool EnsureScene();
	void DrawCasts(float DeltaTime);
	void PlaceHand(FHandLook& Look, colony::Entity Caster, float Delta);
	void MoveBodies(float DeltaTime);
	void DrawStormHand(const FHandLook& Look, const colony::SpellCastView& Spell, uint32 Caster);
	/** Arcs between the hands while chain lightning gathers, and off the one that let it go. */
	void DrawChainHands(const FHandLook& Look, colony::Entity Caster, const colony::SpellCastView& Spell);
	void DrawBall(uint32 Key, const FVector& At, float BallCm, float Power, const FVector& Going, bool bShadows, bool bLightOnly, float DeltaTime);
	void DrawBalls(float DeltaTime);
	FVector ToWorld(float X, float Y, float Z) const;

	TWeakObjectPtr<USimSubsystem> Bridge;
	FDelegateHandle EventHandle;
	FSpellStats Stats;

	int32 AimSlot = -1;          // whose aim is up: the slot, or -1
	bool bAsked = false;         // a cast was asked for; the sim hasn't answered yet
	float AskedFor = 0.0f;
	bool bScripted = false;
	bool bMouseTaken = false;    // attack and aim are kept quiet; given back when both buttons are up
	int64 AimedStep = -1;
	FVector AimPoint = FVector::ZeroVector;
	bool bOpen = false;
	colony::Entity Lock = colony::kNoEntity;
	bool bSpotOk = false;        // the lightning can come down there
	FString SpotWhy;
	colony::BlinkWay Blink;      // where it would go
	colony::PortalPair Door;     // both ends of the dimensional door that is aimed, as they would open
	bool bDoorAir = false;       // its far end hangs in the air, not on the ground (the wheel's click)
	float DoorFar = 30.0f;       // metres along the crosshair, then
	float HeldFor = 0.0f;        // real seconds the key of a blink or a knell is down
	bool bSlowed = false;        // the world is slow, by us
	TArray<colony::Entity> Marks;
	colony::ThrowPath Path;
	bool bPath = false;
	FString Note;
	float NoteFor = 0.0f;

	bool bArtTried = false;
	TMap<uint32, FHandLook> Hands;  // by caster
	TMap<uint32, FCastBody> Bodies;
	TMap<uint32, float> Blinkers;   // seconds since each of them blinked, while the body shows it
	TMap<uint32, FBallLook> Balls;  // the hands' (caster id) and the thrown (ball id, high bit set)

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> Sphere;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> FireMaterial;
	FRandomStream Random;
};
