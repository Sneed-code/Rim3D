#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "BodyCarrySubsystem.generated.h"

class AActor;
class ASimPawnActor;
class UPhysicsConstraintComponent;
class USimSubsystem;
class USphereComponent;

namespace colony
{
	struct ThingView;
}

/**
 * Carrying a body (docs/design/pawn-carry.md, weapon-hold.md): a downed pawn or a corpse the sim says is carried
 * (`carriedBy`) rides over the carrier's right shoulder, a fireman's carry (sneed 2026-12-07; it was back to back before),
 * its back to the camera and on the outside of a worn pack. Its ragdoll is never moved
 * at once: a point that follows the carrier holds its chest with a joint, and that point travels in a smooth arc from
 * where the chest lay up onto the carrier's back over the sim's lift (`carryPhase`, `carryShare`) while the carrier bends
 * down to it, and back down to the ground or the bed over the lay. On the back the body lies along the carrier's bent
 * spine, facing the other way, head by the carrier's head; its wrists are hooked over the carrier's shoulders and the
 * carrier's hands hold them there; the legs hang. Cosmetic only: the sim moves the carried pawn with its carrier.
 */
UCLASS()
class RIM3D_API UBodyCarrySubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Bodies held on a back now, and how many were picked up so far (for the smoke tests). */
	int32 GetCarriedNow() const { return Carries.Num(); }
	int32 GetPickUps() const { return PickUps; }

	/** How far forward a carrier bends (degrees) for its carry's phase: deep over the lift and lay, a steady lean between.
	 *  0 if it carries nobody. */
	static float CarrierBend(const colony::ThingView& View);

private:
	struct FCarry
	{
		TWeakObjectPtr<ASimPawnActor> Carrier;
		TWeakObjectPtr<ASimPawnActor> Carried;
		TWeakObjectPtr<USphereComponent> Anchor;
		TWeakObjectPtr<UPhysicsConstraintComponent> Joint;
		/** Held points: the two knees in the crook of the carrier's right arm (soft: they suggest, never fight the chest). */
		TWeakObjectPtr<USphereComponent> Hook[2];
		TWeakObjectPtr<UPhysicsConstraintComponent> HookJoint[2];
		/** Each ragdoll body's own damping before the carry (put back when it ends). */
		TArray<FVector2f> Damping;
		/** The chest as it lay when the lift began, and the anchor when the lay began. */
		FTransform Start;
		FTransform LayFrom;
		/** 0 to 1, eased after the sim's share: through the lift, through the lay. */
		float Lift = 0.0f;
		float Lay = 0.0f;
		bool bLaying = false;
		bool bHands = false;
		/** The carrier's frame, smoothed in its own space (the run's bob and the spine's sway per stride were yanking the
		 *  body up and down three times a second: sneed 2026-12-09 "they flail around when I run and vibrate"). */
		bool bFrame = false;
		FVector ChestLocal = FVector::ZeroVector;
		FVector UpLocal = FVector::UpVector;
		FVector FrameChest = FVector::ZeroVector;
		FVector FrameUp = FVector::UpVector;
		FVector FrameFront = FVector::ForwardVector;
		FVector FrameRight = FVector::RightVector;
		/** The anchor last frame, for its velocity (limbs are calmed toward the shoulder's motion, not the world's). */
		FTransform PrevWant;
		bool bPrevWant = false;
		/** On the shoulder its parts touch nothing but each other (arms on the carrier's legs, the door frame: the jiggle). */
		bool bGhost = false;
	};

	static constexpr int32 BodyCarryHooks = 2;
	/** The carrier's chest bone and its spine's up, front and right. */
	bool CarrierFrame(const ASimPawnActor& Carrier, FVector& Chest, FVector& Up, FVector& Front, FVector& Right) const;
	/** How far a worn back pack stands out behind the chest bone (cm), 0 without one. */
	static float PackDepth(const ASimPawnActor& Carrier, const FVector& Chest, const FVector& Front);
	/** The carrier's frame eased in its own space (Carry.Frame*), from the raw one. */
	bool SmoothFrame(FCarry& Carry, const ASimPawnActor& Carrier, float RealDelta) const;
	/** Where the carried chest goes over the carrier's shoulder, from the smoothed frame. */
	bool BackFrame(const FCarry& Carry, const ASimPawnActor& Carrier, const ASimPawnActor& Carried, FTransform& Out) const;
	/** The chest bone's world rotation that puts the carried body's front along Front and its head along Up. */
	FQuat ChestRotation(const ASimPawnActor& Carried, const FVector& Front, const FVector& Up) const;
	bool Begin(FCarry& Carry);
	void Hold(FCarry& Carry, const colony::ThingView& CarrierView, float DeltaTime, float RealDelta);
	void UpdateHooks(FCarry& Carry, float Grip);
	/** Each part's motion relative to the anchor eased away (Rate per second): it swings and settles, never flails. */
	void Calm(FCarry& Carry, const FTransform& Want, float RealDelta, float Rate);
	void SetGhost(FCarry& Carry, bool bGhost);
	void End(FCarry& Carry);

	TWeakObjectPtr<USimSubsystem> BridgeSource;
	UPROPERTY()
	TObjectPtr<AActor> Holder;
	/** By the carried pawn's entity. */
	TMap<uint32, FCarry> Carries;
	int32 PickUps = 0;
};
