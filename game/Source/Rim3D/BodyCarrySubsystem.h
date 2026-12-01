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
 * (`carriedBy`) rides on the carrier's back, back to back (sneed 2026-12-01: "one lugs them"). Its ragdoll is never moved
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
		/** The wrists hooked over the carrier's shoulders: a point at each of its hands, joined softly to the carried hand. */
		TWeakObjectPtr<USphereComponent> Hook[2];
		TWeakObjectPtr<UPhysicsConstraintComponent> HookJoint[2];
		/** The chest as it lay when the lift began, and the anchor when the lay began. */
		FTransform Start;
		FTransform LayFrom;
		/** 0 to 1, eased after the sim's share: through the lift, through the lay. */
		float Lift = 0.0f;
		float Lay = 0.0f;
		bool bLaying = false;
		bool bHands = false;
	};

	/** Where the carried chest goes on the carrier's back, back to back, turned and bent with it. */
	bool BackFrame(const ASimPawnActor& Carrier, const ASimPawnActor& Carried, FTransform& Out) const;
	/** The chest bone's world rotation that puts the carried body's front along Front and its head along Up. */
	FQuat ChestRotation(const ASimPawnActor& Carried, const FVector& Front, const FVector& Up) const;
	bool Begin(FCarry& Carry);
	void Hold(FCarry& Carry, const colony::ThingView& CarrierView, float DeltaTime);
	void UpdateHooks(FCarry& Carry, float Grip);
	void End(FCarry& Carry);

	TWeakObjectPtr<USimSubsystem> BridgeSource;
	UPROPERTY()
	TObjectPtr<AActor> Holder;
	/** By the carried pawn's entity. */
	TMap<uint32, FCarry> Carries;
	int32 PickUps = 0;
};
