#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Abilities.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"

#include "AbilitySubsystem.generated.h"

class AProtagonistPawn;
class ASimPawnActor;
class APlayerController;
class UCameraComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPrimitiveComponent;
class USimSubsystem;
class UStaticMesh;
class UStaticMeshComponent;
struct ImGuiViewport;

namespace colony
{
	struct AbilityView;
	struct FlungView;
	struct MindGripView;
	struct Snapshot;
	struct ThingView;
}

/** One tile of the bar at the foot of the screen: an ability, a talent move, whatever comes next. */
struct FAbilityTile
{
	FString Thing;               // "ability:Fireball", "talent:Overclock": its slot and key (Rim3DBar)
	FString Icon;
	FString Cost;                // small, in the corner: "20"
	float CooldownLeft = 0.0f;   // real seconds
	float CooldownFor = 0.0f;
	float ActiveLeft = 0.0f;
	float ActiveFor = 0.0f;
	FLinearColor Color = FLinearColor(0.72f, 0.45f, 1.0f);
	bool bSelected = false;
	bool bCanPay = true;
	int32 Uses = 0;              // of something with more than one before it has to wait: how many are left
	int32 UsesMost = 0;
	float Charge = -1.0f;        // something switched on and off: how full it is, 0 to 1; below 0 for none
};

/** What it drew and did (smoke test `profile`). */
struct FAbilityStats
{
	int32 BarFrames = 0;
	int32 TilesDrawn = 0;
	int32 AimFrames = 0;
	int32 Candidates = 0;      // marked in the last look round
	int32 GripFrames = 0;      // frames something held was drawn
	int32 FieldFrames = 0;     // frames the bent air round it was drawn, whatever the caster does meanwhile
	int32 FlungDrawn = 0;      // frames x things in the air
	int32 Grabs = 0;
	int32 Throws = 0;
	int32 Drags = 0;
	int32 Impacts = 0;
	int32 CommandsSent = 0;
};

/**
 * Abilities on screen (docs/design/abilities.md). The sim decides everything (colony::AbilitySystem, FlungSystem); this reads
 * the keys and the mouse, sends the commands and draws:
 *
 * - The bar at the foot of the screen while you walk your character: abilities and the talent moves, each in its slot (Rim3DBar)
 *   (UTalentMovesSubsystem gives its tiles), with cost, cooldown and mana. Nothing shows until something is known.
 * - Telekinesis: its key (0) takes aim. What could be lifted gets a thin outline and its weight; a click lifts what the
 *   crosshair is on and the view steers it, the wheel brings it nearer or sends it off. The jump key drags it instead: the keys
 *   that walk and the wheel move it slowly any way, the jump key again leaves it there. The left button hurls it where the crosshair
 *   is, the right one at whom you are locked on to, the ability's key sets it down. The curved path, where it strikes and what
 *   that does are the sim's own (AbilitySystem::path).
 * - Things in the air (Snapshot::flung), the bent air round what is held, pebbles and dust, the caster's arm, blows and sounds.
 *
 * Console: Abilities.Bar 0|1, Abilities.Field (how strongly the air bends).
 */
UCLASS()
class RIM3D_API UAbilitySubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Aiming or holding: the mouse buttons and the wheel are the ability's. */
	bool IsAiming() const { return bAiming; }
	/** A line under the crosshair for a moment: why something can't be done now. */
	void Tell(const FString& What) { Say(What); }
	/** Presses the ability's key: starts to aim, or stops; with something held sets it down. False: not known. */
	bool PressAbility(int32 Slot);
	/** The wheel while something is held or aimed for; true if it was used. */
	bool HandleWheel(float Notches);
	/** The way (world yaw, degrees) somebody working with their mind faces; false when they aren't. */
	bool GetFacing(colony::Entity Pawn, float& OutYaw) const;
	/** True when this key is that of something on the bar now, while walking: no other fixed key acts then (USimSubsystem::HandleKey). */
	bool TakesKey(const FKey& Key) const;
	/** How high the bar stands over the foot of the screen now, pixels with its margin; 0 when it isn't shown. */
	float GetBarRoom() const { return BarRoom; }

	/** For the smoke test: lift this, aim at a point (metres), hurl, as the mouse would. */
	bool GrabForTest(colony::Entity What);
	void AimForTest(const FVector& Hold, const FVector& At);
	void ThrowForTest();
	void DragForTest(bool bOn, const FVector& Way);
	const FAbilityStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	enum class EMindThrow : uint8
	{
		None,
		Cursor,
		Focus,
	};
	struct FCandidate
	{
		colony::Entity Thing = colony::kNoEntity;
		FVector At = FVector::ZeroVector;  // world
		float Kg = 0.0f;
		float Off = 0.0f;                  // from the crosshair, radians
		bool bCan = false;
		FString Why;
		FString Name;
	};
	/** A thing in the air. */
	struct FDrawnFlung
	{
		TWeakObjectPtr<UStaticMeshComponent> Mesh;
		uint64 Seen = 0;
	};
	struct FPebble
	{
		FVector At = FVector::ZeroVector;
		FVector Speed = FVector::ZeroVector;
		FRotator Turn = FRotator::ZeroRotator;
		float Size = 1.0f;
		float Around = 0.0f;
		float Out = 1.0f;
		float Rest = 0.0f;   // the ground's height under it
		float Lying = 0.0f;  // seconds back on the ground
		int32 Shape = 0;
	};
	/** What stands round one grip: the bent air, the loose grit it lifts, the caster's arm. */
	struct FGripLook
	{
		TWeakObjectPtr<UStaticMeshComponent> Field;
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
		TArray<FPebble> Pebbles;
		FVector Middle = FVector::ZeroVector;
		FVector Go = FVector::ZeroVector;     // cm/s
		float RadiusCm = 100.0f;
		float Strength = 0.0f;
		float DustDebt = 0.0f;
		bool bHeld = false;
	};
	struct FMark
	{
		bool bWas = false;
		int32 Stencil = 0;
		uint64 Seen = 0;
	};

	void OnSimEvent(const colony::Event& Event);
	void OnImpact(const colony::Event& Event, const USimSubsystem& Source);
	const colony::AbilityView* FindMine() const;
	const colony::MindGripView* FindMyGrip() const;
	AProtagonistPawn* GetWalker() const;
	void StopAiming();
	void Say(const FString& What);
	void ReadMouse(const APlayerController& PC, const colony::AbilityView& Mine);
	void LookRound(const colony::AbilityView& Mine);
	void Aim();
	void SendAim(bool bThrow);
	void SendDrag(bool bOn, const FVector& Way);
	void Drag(const APlayerController& PC, const colony::MindGripView& Grip, float Passed);
	void TakeKeys(bool bJump, bool bMove);
	void Send(colony::AbilityAction Action, colony::Entity Target);

	bool EnsureScene();
	void DrawFlung(const USimSubsystem& Source);
	void DrawGrips(const USimSubsystem& Source, float DeltaTime);
	void MoveBody(const FGripLook& Look, const colony::MindGripView& Grip) const;
	void MovePebbles(FGripLook& Look, float DeltaTime);
	void DrawPath(FName Key, const colony::ThrowPath& Way, float Strength);
	void DrawMarks();
	void MarkParts(const FCandidate& Candidate, int32 Stencil);
	void MarkPart(UPrimitiveComponent* Part, int32 Stencil);
	void ClearMarks(bool bAll);
	void SetOutline(bool bOn);
	/** The tiles of all she can use now that have a slot, in the slots' order. */
	void GatherTiles(const colony::AbilityView* Mine, TArray<FAbilityTile>& Out) const;
	void DrawBar(const colony::AbilityView* Mine);
	void DrawReadout(const colony::AbilityView& Mine);
	FVector ToWorld(float X, float Y, float Z) const;

	TWeakObjectPtr<USimSubsystem> Bridge;
	FDelegateHandle EventHandle;
	FAbilityStats Stats;

	bool bAiming = false;
	int32 AimSlot = 0;
	EMindThrow Throwing = EMindThrow::None;  // clicked; it goes as soon as it hangs free
	bool bDragging = false;       // the keys that walk and the wheel move it
	float Climb = 0.0f;           // metres the wheel still has to lift it
	bool bJumpTaken = false;
	bool bMoveTaken = false;
	bool bAsked = false;          // a lift was asked for; the sim hasn't answered yet
	float AskedFor = 0.0f;
	float HoldAt = 6.0f;          // metres off
	float Rise = 0.0f;            // metres over the chest it has been raised to
	int64 AimedStep = -1;
	TArray<FCandidate> Candidates;
	colony::Entity Chosen = colony::kNoEntity;
	float LookIn = 0.0f;
	FString Note;
	float NoteFor = 0.0f;
	colony::ThrowPath Path;
	bool bPath = false;
	colony::ThrowPath FocusPath;  // where the right button would send it
	bool bFocusPath = false;
	colony::Entity FocusLock = colony::kNoEntity;
	bool bFocusChosen = false;    // locked on to, not only near the crosshair
	FVector FocusPoint = FVector::ZeroVector;
	FVector HoldWant = FVector::ZeroVector;   // metres
	FVector AimPoint = FVector::ZeroVector;   // metres, or a direction when open
	bool bOpen = false;
	colony::Entity Lock = colony::kNoEntity;
	bool bScripted = false;
	bool bMouseTaken = false;     // attack and aim are kept quiet; given back when both buttons are up
	float BarRoom = 0.0f;

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> Sphere;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> FieldMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> OutlineMaterial;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> PebbleShapes;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Ghosts;  // stand-ins for instanced things, drawn into the outline only
	int32 GhostsUsed = 0;
	bool bArtTried = false;
	TWeakObjectPtr<UCameraComponent> OutlineOn;
	TMap<uint32, FDrawnFlung> Flung;
	TMap<uint32, FGripLook> Looks;  // by caster
	TMap<TWeakObjectPtr<UPrimitiveComponent>, FMark> Marks;
	FRandomStream Random;
};
