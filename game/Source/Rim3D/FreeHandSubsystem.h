#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"

#include "FreeHandSubsystem.generated.h"

class AActor;
class UPhysicsHandleComponent;
class UPrimitiveComponent;
class USceneComponent;
class USkeletalMeshComponent;
class UStaticMeshComponent;
class USimSubsystem;
namespace colony { struct ThingView; }

/**
 * Free hand mode (sneed 2026-11-17 and 2026-12-03, docs/design/free-hand.md): J in third person puts one of your hands
 * on the mouse. The hand reaches where the mouse points (the arm solver bends the arm within human joint limits, never
 * further than the arm reaches), lands on whatever it touches there (skin squishes under it), the wheel reaches further
 * or closer, left mouse closes the grip and right mouse held looks around. Gripping next to something loose (a severed
 * limb, a gib, an organ, a ragdolled body's arm or leg, a spent case) takes hold of it with physics: it hangs from the
 * hand, swings, drags and is thrown on letting go. The hand is the right one when the hands are empty, else the left.
 * sneed 2026-12-04: the view is first person while it is on (the camera in the eyes, the head folded away), left mouse
 * toggles the grip (click to take hold, click again to let go) and it takes loose items the sim owns too (steel, a
 * meal, a dropped rifle part): the sim's own pick-up puts it in the hands (carried), it is drawn in the palm, and
 * letting go puts it down on the cell under the hand. J again, a mode change or a menu lets go of physics things.
 */
UCLASS()
class RIM3D_API UFreeHandSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UFreeHandSubsystem, STATGROUP_Tickables); }
	virtual bool IsTickableInEditor() const override { return false; }
	virtual void Deinitialize() override;

	/** The part of a sim item's pick box the hand closes on (its lowest FreeHandItemTop cm), for the grip and the tests. */
	static bool GetItemGripBox(const USimSubsystem& Bridge, const colony::ThingView& Thing, FBox& Out);

	bool IsOn() const { return bOn; }
	/** On for this pawn's body: its weapon rides in the holster meanwhile (sneed 2026-12-07). */
	bool IsOnFor(const AActor* Actor) const { return bOn && Actor && LastMesh.IsValid() && LastMesh->GetOwner() == Actor; }
	/** Free hand mode on (and the camera not being turned with right mouse): the mouse moves the hand, not the view. */
	bool TakesMouseLook() const { return bOn && !bLooking; }
	/** The wheel in free hand mode sets the reach; true if it was used. */
	bool HandleWheel(float Notches);
	/** Turns free hand mode on or off (J). False if it can't come on now (not walking in third person). */
	bool SetOn(bool bWant);
	/** Why the last SetOn(true) failed (empty when it worked), for the tests and the log. */
	const FString& GetLastRefusal() const { return LastRefusal; }

	/** Test input: the hand reaches for this world point and grips or not, instead of the mouse, until cleared. */
	void SetScriptedReach(const FVector& WorldPoint, bool bGrip)
	{
		bScripted = true;
		ScriptedPoint = WorldPoint;
		bScriptedGrip = bGrip;
	}
	void ClearScriptedReach() { bScripted = false; }

	/** What the hand did, for the tests: where its goal is (world), whether it touches a surface, whether it holds
	 *  something with physics and what. */
	FVector GetHandGoal() const { return GoalWorld; }
	bool IsTouching() const { return bTouching; }
	bool IsKneeling() const { return bKneeling; }
	bool IsGripping() const { return bGripping; }
	bool IsHolding() const;
	UPrimitiveComponent* GetHeld() const;
	bool IsRightHand() const { return bRightHand; }
	/** The hand bone's place now (world), or zero without a body. */
	FVector GetHandBone() const;
	/** Where the first-person camera goes (the eyes, ahead of the head bone, facing Yaw); false when the view is not
	 *  first person (the mode off, or FreeHand.FirstPerson 0). */
	bool GetFirstPersonEye(float Yaw, FVector& OutEye) const;
	/** The head of a body the player looks out of: folded away with what is on it (those kept in `Hidden`), or back again.
	 *  Asked again while hidden it takes what was put on since. */
	static void HideHead(USkeletalMeshComponent* Mesh, bool bHide, TArray<TWeakObjectPtr<USceneComponent>>& Hidden);
	/** Whether a sim item taken by the free hand is in it (carried by the colonist), and its def. */
	bool IsHoldingItem() const { return bHoldingItem; }
	colony::DefId GetHeldItemDef() const { return HeldItemDef; }
	/** Why the last grip on a sim item was refused (empty when it worked or none was tried), for the tests and the hint. */
	const FString& GetItemRefusal() const { return ItemRefusal; }

private:
	void TurnOff(bool bLetGoOfItem = true);
	USkeletalMeshComponent* FindBodyMesh(FString* OutWhyNot = nullptr) const;
	void UpdateGoal(float DeltaTime, USkeletalMeshComponent& Mesh);
	void UpdateKneel(USkeletalMeshComponent& Mesh, const FVector& Shoulder, float ArmLength, bool bWanted, const FVector& Wanted);
	void UpdateGrip(float DeltaTime, bool bGrip, USkeletalMeshComponent& Mesh);
	void ApplyGoal(USkeletalMeshComponent& Mesh, bool bClear);
	bool TryTakeItem(const FVector& Palm);
	/** Cm from the palm to the nearest sim item's grip box on the same level (huge if none). */
	double NearestItemCm(const FVector& Palm) const;
	void PutItemDown(const FVector& Palm);
	void UpdateHeldItem(float DeltaTime, USkeletalMeshComponent& Mesh, const FVector& Palm);
	void EnsureHolder(const FVector& At);
	void SetHeadHidden(USkeletalMeshComponent* Mesh, bool bHide);
	bool WantsFirstPerson() const;
	void DrawMarker() const;

	bool bOn = false;
	bool bLooking = false;
	bool bRightHand = true;
	bool bGripping = false;
	bool bGripClosed = false;        // the toggled grip (left mouse click closes, click again opens)
	bool bHoldingItem = false;       // a sim item taken by this hand is carried
	float PendingItemFor = 0.0f;     // seconds left waiting for the sim to put a taken item in the hands
	colony::DefId HeldItemDef;
	FString ItemRefusal;
	bool bHeadHidden = false;
	TArray<TWeakObjectPtr<USceneComponent>> HiddenOnHead;
	bool bTouching = false;
	bool bKneeling = false;          // down on the knees for something low
	float Alpha = 0.0f;              // eases the hand onto its goal and back
	float Reach = 0.85f;             // share of the arm's length the hand reaches out along the mouse ray (wheel)
	FVector2D Cursor = FVector2D(0.62, 0.55);  // the hand's point on the screen, 0..1 (moved by the mouse)
	FVector GoalWorld = FVector::ZeroVector;
	FVector SurfaceNormal = FVector::UpVector;
	bool bGoalStarted = false;
	bool bScripted = false;
	bool bScriptedGrip = false;
	FVector ScriptedPoint = FVector::ZeroVector;
	TWeakObjectPtr<USkeletalMeshComponent> LastMesh;
	FName HeldBone;
	FString LastRefusal;

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	UPROPERTY(Transient)
	TObjectPtr<UPhysicsHandleComponent> Handle;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> HeldMesh;
};
