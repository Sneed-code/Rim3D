#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Bound.h"
#include "ColonySim/Entity.h"
#include "ColonySim/WireRope.h"

#include <vector>

#include "RestraintSubsystem.generated.h"

class AActor;
class ASimPawnActor;
class UInstancedStaticMeshComponent;
class UPhysicsConstraintComponent;
class USimPawnSubsystem;
class USimSubsystem;
class USkeletalMeshComponent;
class UStaticMesh;
namespace colony { struct ThingView; }

/**
 * Cuffs, leg irons, collars, ropes and the chains between them on whoever the sim says is held (docs/design/captives.md). Cosmetic
 * only. Each cuff is measured once round the limb it sits on, clothes and all, so one model fits every race, build and outfit; what
 * somebody wears is never changed. Chains hang and swing (colony::WireRope). Let go, the iron falls to the ground and lies there until
 * nobody looks. A limp body's wrists and ankles are tied together by the physics as well.
 *
 * How hands and feet are kept within their chains: ASimPawnActor::UpdateBound, with the same numbers (ColonySim/Bound.h).
 *
 * Console: Captives.Draw (0 off), Captives.Far (metres).
 */
UCLASS()
class RIM3D_API URestraintSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Where the rings are that this one hangs in, world space; false when it is in none. */
	static bool GetRings(const UWorld& World, const USimSubsystem& Bridge, const colony::ThingView& Now, colony::bound::Rings& Out);
	/** What holds it, as the rule wants it. */
	static colony::bound::Holds HoldsOf(const colony::ThingView& Now);

	/** For the `captives` smoke test. */
	struct FStats
	{
		int32 Held = 0;        // people drawn in something
		int32 Cuffs = 0;
		int32 Links = 0;
		int32 Lines = 0;       // neck to neck
		int32 Lying = 0;       // irons on the ground
		double Widest = 0.0;   // the furthest two chained limbs were apart over their chain's length, cm
		bool bArt = false;
	};
	const FStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	enum class EPiece : uint8 { Cuff, Iron, Collar, Wrap, Link, LinkHeavy, Rope, Count };
	enum EPlace : int32 { WristL, WristR, AnkleL, AnkleR, Neck, Places };

	struct FChain
	{
		colony::WireRope Rope;
		bool bLaid = false;
		float Length = 0.0f;
	};
	struct FHeld
	{
		TWeakObjectPtr<ASimPawnActor> Actor;
		uint64 Key = 0;                  // what it was measured in
		double Radius[Places] = {};      // cm, at the body's own size
		double NextCheck = 0.0;
		colony::bound::Holds Holds;
		FTransform Cuff[Places];
		bool bCuff[Places] = {};
		FVector Ring[Places];            // where its chain is fastened
		FVector RingBack = FVector::ZeroVector;  // the collar's other ring, behind
		FVector RingFront = FVector::ZeroVector;
		FChain Between[3];               // wrists, ankles, wrists to ankles
		FChain ToRing[4];
		FChain ToNext;
		TArray<TWeakObjectPtr<UPhysicsConstraintComponent>> Ties;  // while it is limp
		bool bSeen = false;
	};
	/** A cuff that came off. */
	struct FFallen
	{
		EPiece Piece = EPiece::Cuff;
		FTransform At;
		FVector Speed = FVector::ZeroVector;
		FQuat Flat = FQuat::Identity;
		double Floor = 0.0;
		float Lay = 0.0f;
		bool bDown = false;
	};

	bool LoadArt();
	void Put(EPiece Piece, const FTransform& At) { Batches[static_cast<int32>(Piece)].Add(At); }
	void Measure(const ASimPawnActor& Actor, FHeld& Held) const;
	void Dress(const USimSubsystem& Bridge, const colony::ThingView& Now, ASimPawnActor& Actor, FHeld& Held, float Seconds, bool bNear);
	void DrawChain(FChain& Chain, EPiece Piece, const FVector& A, const FVector& B, double LengthCm, double PitchCm, float Seconds, bool bNear, double FloorZ);
	void Tie(ASimPawnActor& Actor, FHeld& Held, double Size);
	void Untie(FHeld& Held);
	void TakeOff(FHeld& Held);
	void Clear();

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMesh>> Meshes;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Drawn;
	TArray<FTransform> Batches[static_cast<int32>(EPiece::Count)];
	TMap<uint32, TSharedPtr<FHeld>> People;
	TArray<FFallen> Fallen;
	FStats Stats;
	bool bArtTried = false;
};
