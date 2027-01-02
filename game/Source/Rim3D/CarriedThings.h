#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include <string>
#include <vector>

#include "ColonySim/Carried.h"

#include "CarriedThings.generated.h"

class ASimPawnActor;
class UBuildingSubsystem;
class UStaticMesh;
class UStaticMeshComponent;
class USimSubsystem;
class UWorkToolSubsystem;

namespace colony
{
	struct ThingView;
	struct WorkMotion;
}

/**
 * What people have in their hands, on the head or across the shoulders while they do something (docs/design/body-motion.md "What is
 * in the hand"). The rule is the sim library's (ColonySim/Carried.h); this only reads the drawn bodies, shows the models and lets
 * what was dropped lie until nobody looks. Nothing appears in a hand or vanishes out of it in sight, whatever happens to its holder.
 * The work tools, smokes and bottles of UWorkToolSubsystem come out and go away by the same rule (TakeOut, LetGo).
 *
 * Console: Carried.Things (0 off), Carried.LieSeconds (how long a dropped thing lies at least).
 */
UCLASS()
class RIM3D_API UCarriedThingsSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	static UCarriedThingsSubsystem* Get(const UWorld* World);

	/** A tool another system puts in a hand: where to draw it now, on its way out of the belt (a long one: off the back) for its first
	 *  moments. `Since`: seconds it has been in the hand. */
	static FTransform TakeOut(const ASimPawnActor& Actor, const FTransform& InHand, double Since, bool bLong);
	/** And when that system is done with it: back to the belt or the back, or, from somebody who was hit, thrown or is fighting, to the ground.
	 *  `bLies`: it lies there already. */
	void LetGo(ASimPawnActor& Actor, UStaticMesh* Mesh, const FTransform& World, bool bLong, bool bLies = false);

	/** Whether whoever this is must let go of everything (hit, thrown down, called to arms). */
	static bool Loses(const ASimPawnActor& Actor, const colony::ThingView& Now);

	struct FShownThing
	{
		FName Name;
		FTransform World;
	};
	/** What somebody has now, for smoke tests. */
	void GetShown(const ASimPawnActor* Actor, TArray<FShownThing>& Out) const;
	/** How many things lie about, and the furthest anything in a hand went against its holder's hips in one frame (cm; reset by reading). */
	int32 GetLying() const { return Litter.Num(); }
	double TakeFurthestJump();
	/** The furthest a hand that should be at a handle or an edge was from it (cm; reset by reading), and how many hands were measured. */
	double TakeFurthestGap(int32& OutHands);

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FCarrying
	{
		colony::carried::Carrier Carrier;
		TMap<int32, TWeakObjectPtr<UStaticMeshComponent>> Drawn;
		TMap<int32, FVector> Last;  // where each was last frame, from the hips
		bool bGripped[2] = {false, false};
		uint32 Lifts = 0;           // the building it has in its hands (entt id), 0 none
		FTransform LiftedFrom;      // where its middle was
		bool bSeen = false;
		colony::carried::Gripper Gripper;  // brings the hands to the handles or edges of what it carries, alone or with another
		const std::vector<colony::carried::Span>* Spans = nullptr;  // of the clip on show, this frame
		float Time = 0.0f;
		bool bLoses = false;
		bool bShares = false;       // it has the other end of what its partner carries
		bool bAtGrips = false;      // the gripper has its hands
	};
	/** Something nobody holds: it falls and lies, or is on its way back to a belt. */
	struct FLitter
	{
		colony::carried::Loose Thing;
		TWeakObjectPtr<UStaticMeshComponent> Drawn;
		double Floor = 0.0;
		double Lay = 0.0;     // seconds
		uint32 Stands = 0;    // it is this building, which shows again once it stands at `Place`
		FTransform Place;
		double Ends = 0.0;    // over 0: gone so many seconds from now
	};
	struct FGoing
	{
		TWeakObjectPtr<ASimPawnActor> Actor;
		TWeakObjectPtr<UStaticMeshComponent> Drawn;
		FTransform From;      // against the hips
		double Gone = 0.0;
		bool bLong = false;
	};
	void StepPawn(USimSubsystem& Bridge, UWorkToolSubsystem& Tools, ASimPawnActor& Actor, const colony::ThingView& Now, FCarrying& Has, double Seconds);
	UStaticMeshComponent* Draw(UStaticMesh* Mesh);
	static void Put(UStaticMeshComponent& Drawn, const colony::carried::Placed& At, double Scale);
	static void Remove(const TWeakObjectPtr<UStaticMeshComponent>& Drawn);
	void Grip(ASimPawnActor& Actor, FCarrying& Has) const;
	/** Both hands to what it carries, once every thing is where it belongs this frame. */
	void StepHands(USimSubsystem& Bridge, ASimPawnActor& Actor, const colony::ThingView& Now, FCarrying& Has, double Seconds);
	bool Gripped(const std::string& Thing) const;
	/** The building a motion for two lifts, before them. */
	const colony::ThingView* LiftedBuilding(const USimSubsystem& Bridge, const colony::WorkMotion& Motion, const FVector& Middle) const;
	void HideLifted();
	const colony::ThingView* ViewOf(const ASimPawnActor& Actor) const;

	TWeakObjectPtr<USimSubsystem> BridgeSource;
	UPROPERTY()
	TObjectPtr<AActor> Holder;
	std::vector<colony::carried::Kind> Kinds;
	const void* KindsOf = nullptr;
	TMap<TWeakObjectPtr<ASimPawnActor>, TSharedPtr<FCarrying>> Carrying;
	TArray<FLitter> Litter;
	TArray<FGoing> Going;
	TSet<uint32> Lifted;
	double FurthestJump = 0.0;
	double FurthestGap = 0.0;
	int32 GapHands = 0;
};
