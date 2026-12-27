#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/ArmsHold.h"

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
 * Carrying a body (docs/design/pawn-carry.md): a downed pawn or a corpse the sim says is carried (`carriedBy`) rides
 * back to back on its carrier (sneed 2026-12-10, "their back is glued to your back (or jetpack), no gaps ... they never
 * change their orientation"). The lift and the lay are the ragdoll's: a point holds its chest with a joint and travels
 * in an arc from where it lay onto the back (`carryPhase`, `carryShare`) and back down. On the back it is no ragdoll at
 * all: its physics is switched off and the body is fastened to the carrier's upper spine bone (ASimPawnActor::
 * GlueRagdoll), so it moves with that bone exactly. Its back is laid against the carrier's back, or the outside of a worn
 * pack, measured from both bodies' drawn meshes so they touch with no gap and no overlap. Its arms hang back over the
 * carrier's shoulders, wrists held at the carrier's chest by the carrier's hands; its legs hang clear behind; legs and
 * head sway a little with gravity and the carrier's moves, nothing else moves. Cosmetic only.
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

public:
	/** For the smoke test: how the glued body sits. Valid once glued and measured. */
	struct FGlueStats
	{
		bool bGlued = false;
		bool bMeasured = false;
		/** The fit has settled and holds still from here (it settles again after a pack goes on or off). */
		bool bSettled = false;
		/** The measured backs: how far they press into each other over 95% of the grid (cm, 0 is touching, below 0 apart),
		 *  the deepest press anywhere, and the mean gap where they face (cm). */
		float Overlap = -1.0f;
		float Deepest = -1.0f;
		/** Measures taken so far (each fit measures). */
		int32 Measures = 0;
		float MeanGap = -1.0f;
		/** Cells of the backs compared, and the pack's depth behind the carrier's spine bone (cm, 0 without one). */
		int32 Cells = 0;
		float PackDepth = 0.0f;
		/** The carried chest's place in the carrier's spine bone's space (cm) and its turn (degrees), now. */
		FVector ChestInSeat = FVector::ZeroVector;
		FRotator TurnInSeat = FRotator::ZeroRotator;
	};
	bool GetGlueStats(uint32 CarriedId, FGlueStats& Out) const;
	/** Somebody carried in both arms, for the pose of whoever has them (ASimPawnActor::UpdateFlight): 0 on the ground to 1 up,
	 *  as shown now, and how they lay. Null when nobody does; good for this frame only. */
	const colony::HoldFrom* FindArms(uint32 CarriedId, float& OutHeld) const;

private:
	/** The carrier's back, in its spine bone's space (unscaled bone units): its up, front and right, the chest point, the
	 *  tops of its shoulders (0 its left, 1 its right) and where its hands hold the carried wrists. */
	struct FSeat
	{
		FVector Up = FVector::UpVector;
		FVector Front = FVector::ForwardVector;
		FVector Right = FVector::RightVector;
		FVector Chest = FVector::ZeroVector;
		FVector ShoulderMid = FVector::ZeroVector;
		FVector ShoulderTop[2] = {FVector::ZeroVector, FVector::ZeroVector};
		FVector Wrist[2] = {FVector::ZeroVector, FVector::ZeroVector};
		/** With a deep pack on (the carried shoulders too far back to reach the chest): the wrists over the front of each shoulder. */
		FVector WristPack[2] = {FVector::ZeroVector, FVector::ZeroVector};
		FVector Elbow[2] = {FVector::ZeroVector, FVector::ZeroVector};
		float PelvisHeight = -100.0f;
		/** World cm per bone unit. */
		float UnitCm = 1.0f;
	};

	/** What the hanging legs keep off, in the carried body's space: walls (normal out to the free side) and the carrier's
	 *  moving limbs as balls (centre, radius). */
	struct FCarryClear
	{
		TArray<FPlane> Walls;
		TArray<FSphere> Balls;
	};

	struct FCarry
	{
		TWeakObjectPtr<ASimPawnActor> Carrier;
		TWeakObjectPtr<ASimPawnActor> Carried;
		TWeakObjectPtr<USphereComponent> Anchor;
		TWeakObjectPtr<UPhysicsConstraintComponent> Joint;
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
		FTransform PrevWant;
		bool bPrevWant = false;
		/** Lifting and laying its parts touch nothing but each other. */
		bool bGhost = false;

		// --- Glued on the back. ---
		bool bGlued = false;
		TWeakObjectPtr<USkeletalMeshComponent> SeatMesh;
		FName SeatBone;
		FSeat Seat;
		/** 0 to 1: from the pose and place it was lifted in to its own on the back. */
		float GlueBlend = 0.0f;
		/** The body's place in the seat bone's space: where the glue began, now, and wanted (the measured fit). */
		FTransform RelStart;
		FTransform Rel;
		FTransform RelTarget;
		/** How far it has slid up along the back under it so far (cm). */
		float Slide = 0.0f;
		/** Its pose when the glue began (local, by bone index): the fingers and toes keep it. */
		TArray<FTransform> PoseFrom;
		/** The measuring: how many fits so far, the time to the next look, and the worn pack it was made for. */
		int32 Fits = 0;
		/** How many looks in a row it lay well (one look can catch the carrier between two breaths). */
		int32 LiesInRow = 0;
		/** How far it has given way outward since it is held (cm), and how far out the last look wants it (cm). */
		float HeldOut = 0.0f;
		float PushNow = 0.0f;
		/** The fit is done: from here on it holds still and is only measured. */
		bool bFitDone = false;
		/** How many times both backs were written to the log for this carry. */
		int32 BacksWritten = 0;
		float FitClock = 0.0f;
		uint64 PackKey = 0;
		float PackDepth = 0.0f;
		/** Gravity as the hanging parts feel it (its mesh's space), swinging after the real one, and how fast it moves. */
		bool bSway = false;
		FVector SwayDown = -FVector::UpVector;
		FVector SwayRate = FVector::ZeroVector;
		FVector PrevSeatAt = FVector::ZeroVector;
		FVector PrevSeatVel = FVector::ZeroVector;
		FVector SeatAccel = FVector::ZeroVector;
		int32 SeatFrames = 0;
		FGlueStats Stats;

		// --- In both arms (docs/design/flight.md "In its arms"): whoever has wings has no back to carry on. ---
		bool bArms = false;
		/** 0 on the ground to 1 held, as shown now, and where its hips were and how it lay when it was taken up. */
		float Held = 0.0f;
		FTransform HipsFrom;
		float ArmsClock = 0.0f;
		/** How it lay, for the rule: each bone's turn from rest in the world, and the same seen from the carrier now. */
		TArray<FQuat> LayTurns;
		colony::HoldFrom LayFrame;
		/** The sim's share the last time: on its way down it is being laid. */
		float ShareWas = 0.0f;
		/** Its loose limbs, and where the carrier was the last time. */
		colony::HoldSway Limbs;
		FTransform CarrierWas;
	};

	/** The carrier's mesh and bone the body is fastened to, and its back in that bone's space. */
	bool MakeSeat(const ASimPawnActor& Carrier, USkeletalMeshComponent*& OutMesh, FName& OutBone, FSeat& Out) const;
	/** How far a worn pack stands out behind the seat's chest (bone units), 0 without one; Key tells packs apart. */
	static float PackDepth(const ASimPawnActor& Carrier, const FTransform& SeatWorld, const FSeat& Seat, uint64& Key);
	/** A first place for the body in the seat bone's space (before measuring): shoulders over the carrier's, back on its back. */
	FTransform GuessRel(const FCarry& Carry, const ASimPawnActor& Carried, const FTransform& SeatWorld, const TArray<FTransform>& PoseCS) const;
	/** The carried pose (local and component space, by bone index): arms to the given wrists over the given elbows
	 *  (its mesh's space; 0 its left hand, 1 its right), legs hanging along Down. */
	bool MakePose(const ASimPawnActor& Carried, const TArray<FTransform>& Base, const FVector Elbow[2], const FVector Wrist[2],
		const FVector& Down, const FVector& Sway, TArray<FTransform>& OutLocal, TArray<FTransform>& OutCS, const FCarryClear* Clear = nullptr) const;
	/** Where the arms go (its mesh's space, 0 its left hand): over the carrier's shoulders to the carrier's chest. */
	/** Where the carried wrist on the carrier's side Side (0 left) is held, in the seat bone's space. */
	static FVector WristOf(const FCarry& Carry, int32 Side);
	void ArmTargets(const FCarry& Carry, const FTransform& Rel, FVector OutElbow[2], FVector OutWrist[2], int32 OutSide[2]) const;
	/** Measures both backs as drawn and returns the move of the carried chest (in the seat bone's space) and the slide that
	 *  lay one on the other, and whether it lies well already (colony::carrypose::fitBacks). */
	bool FitBacks(FCarry& Carry, FTransform& OutMove, float& OutSlide, bool& bOutLies);
	/** The chest bone's world rotation that puts the carried body's front along Front and its head along Up. */
	FQuat ChestRotation(const ASimPawnActor& Carried, const FVector& Front, const FVector& Up) const;
	bool Begin(FCarry& Carry);
	bool Glue(FCarry& Carry);
	void Unglue(FCarry& Carry);
	void HoldGlued(FCarry& Carry, float DeltaTime, float RealDelta);
	/** In both arms across the chest (BodyCarryArms.cpp): taken up from the ground, held and laid down again, where
	 *  colony::armsHold has it for how big the two are. No ragdoll from the first touch to the last. */
	void HoldInArms(FCarry& Carry, const colony::ThingView& CarrierView, float DeltaTime, float RealDelta);
	static void LetGoHands(FCarry& Carry);
	void Hold(FCarry& Carry, const colony::ThingView& CarrierView, float DeltaTime, float RealDelta);
	void SetHands(FCarry& Carry, float Alpha);
	/** The carrier's elbows give way to the legs that hang on its back (colony::carrypose::armAside). */
	void SetArmsAside(FCarry& Carry, float Alpha);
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
