#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "UObject/ObjectKey.h"

#include "ColonySim/BeltWear.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"

#include "WornBeltSubsystem.generated.h"

class ASimPawnActor;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UProceduralMeshComponent;
class USimPawnSubsystem;
class USimSubsystem;
class USkeletalMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;

namespace colony
{
	struct ThingView;
}

/**
 * Shield belts on whoever wears one (docs/design/shield-belts.md). Cosmetic only; the sim decides what a belt
 * stops (ShieldBelt.h) and tells it in ThingView::belt* and the Belt* events.
 *
 * The belt: measured once from the body and clothes as they are drawn (every race, build and outfit by one rule,
 * ColonySim/BeltWear.h), again when the outfit or the build changes. The strap and cables are a small mesh of their own, the
 * generators and pods ordinary models. Up close it follows the bending body every frame and gives way to it; farther off it
 * rides on the spine; far away it isn't drawn.
 *
 * The field round the wearer is UFieldBubbleSubsystem's, told here each frame where it is. When it breaks, the belt spits sparks.
 */
UCLASS()
class RIM3D_API UWornBeltSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Puts this belt on a body nobody in the sim has (the character screen's), or takes it off (no def). Call it each frame. */
	void ShowOn(ASimPawnActor& Actor, colony::DefId Belt);

	/** The belt this body is drawn with now; invalid: none. */
	colony::DefId DrawnOn(const ASimPawnActor& Actor) const;

	/** For the smoke test: how a pawn's belt sits now. */
	struct FStats
	{
		bool bWorn = false;
		bool bShown = false;
		/** The strap's length and the wearer's size (BeltWear.h). */
		float StrapCm = 0.0f;
		float Scale = 0.0f;
		int32 Units = 0;
		/** Points of the drawn body it was measured on. */
		int32 Points = 0;
		/** The deepest of the points it gives way to inside a unit now (cm), and how far the belt's middle is from the spine. */
		float DeepestCm = 0.0f;
		float OffSpineCm = 0.0f;
	};
	bool GetStats(const ASimPawnActor& Actor, FStats& Out) const;
	int32 CountShown() const;

private:
	struct FBelt
	{
		TWeakObjectPtr<ASimPawnActor> Actor;
		TWeakObjectPtr<UProceduralMeshComponent> Skin;
		TArray<TWeakObjectPtr<UStaticMeshComponent>> Units;

		/** What it was measured for (meshes, sliders, belt); 0 never. */
		uint64 Key = 0;
		double NextCheck = 0.0;
		double NextRigid = 0.0;
		colony::DefId Def;
		int32 Points = 0;
		colony::beltfit::Worn Worn;
		colony::beltfit::Posed Posed;
		std::vector<colony::beltfit::Move3> Moves;
		TWeakObjectPtr<USkeletalMeshComponent> Lead;
		/** The bone of Lead each of Worn's bones is, and from the wearer's frame at rest (metres) into that bone's own. */
		TArray<int32> LeadBones;
		TArray<FMatrix> ToBone;
		int32 SeatBone = INDEX_NONE;

		/** Seconds since the field broke. */
		float BrokeAge = 9.0f;
		float Fill = 1.0f;
		bool bUp = false;
		bool bBroken = false;
		/** What the lamps on the units show now, 0 dark to 1. */
		float Lamp = -1.0f;
		int32 Sputters = 0;
		float SputterIn = 0.0f;
		bool bOfSim = true;
		uint64 SeenFrame = 0;
	};

	void OnSimEvent(const colony::Event& Event);
	void DrawShown(USimSubsystem& Source, const USimPawnSubsystem& Pawns, float DeltaTime);
	void Update(ASimPawnActor& Actor, FBelt& Belt, float DeltaTime);
	bool Measure(ASimPawnActor& Actor, FBelt& Belt);
	void Place(ASimPawnActor& Actor, FBelt& Belt, bool bGiving);
	void Sputter(FBelt& Belt, float DeltaTime);
	void SetLamps(FBelt& Belt, float Lamp);
	static void Hide(FBelt& Belt);
	static void Remove(FBelt& Belt);
	FBelt& BeltOf(ASimPawnActor& Actor, colony::DefId Def);
	UStaticMesh* UnitMesh(const char* Model);
	bool LoadArt();

	TMap<TObjectKey<ASimPawnActor>, FBelt> Belts;
	TWeakObjectPtr<USimSubsystem> BridgeSource;
	FDelegateHandle EventHandle;
	uint64 Frame = 0;
	/** One body measured a frame at most. */
	bool bMeasured = false;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UStaticMesh>> UnitMeshes;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> StrapMaterial;
	bool bArtTried = false;
};
