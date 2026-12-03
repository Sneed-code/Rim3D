#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "FreeHandSubsystem.generated.h"

class AActor;
class UPhysicsHandleComponent;
class UPrimitiveComponent;
class USkeletalMeshComponent;

/**
 * Free hand mode (sneed 2026-11-17 and 2026-12-03, docs/design/free-hand.md): J in third person puts one of your hands
 * on the mouse. The hand reaches where the mouse points (the arm solver bends the arm within human joint limits, never
 * further than the arm reaches), lands on whatever it touches there (skin squishes under it), the wheel reaches further
 * or closer, left mouse closes the grip and right mouse held looks around. Gripping next to something loose (a severed
 * limb, a gib, an organ, a ragdolled body's arm or leg, a spent case) takes hold of it with physics: it hangs from the
 * hand, swings, drags and is thrown on letting go. The hand is the right one when the hands are empty, else the left.
 * Pure looks: nothing here reaches the sim. J again, a mode change or a menu lets go.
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

	bool IsOn() const { return bOn; }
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
	bool IsHolding() const;
	UPrimitiveComponent* GetHeld() const;
	bool IsRightHand() const { return bRightHand; }
	/** The hand bone's place now (world), or zero without a body. */
	FVector GetHandBone() const;

private:
	void TurnOff();
	USkeletalMeshComponent* FindBodyMesh(FString* OutWhyNot = nullptr) const;
	void UpdateGoal(float DeltaTime, USkeletalMeshComponent& Mesh);
	void UpdateKneel(USkeletalMeshComponent& Mesh, const FVector& Shoulder, float ArmLength, bool bWanted, const FVector& Wanted);
	void UpdateGrip(bool bGrip, USkeletalMeshComponent& Mesh);
	void ApplyGoal(USkeletalMeshComponent& Mesh, bool bClear);
	void DrawMarker() const;

	bool bOn = false;
	bool bLooking = false;
	bool bRightHand = true;
	bool bGripping = false;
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
};
