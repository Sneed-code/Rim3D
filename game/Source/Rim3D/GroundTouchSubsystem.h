#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Entity.h"
#include "ColonySim/PlantTouch.h"

#include <vector>

#include "GroundTouchSubsystem.generated.h"

class UMaterialParameterCollection;
class USimSubsystem;
namespace colony { struct Event; struct Snapshot; class Sim; }

/**
 * What moves over the ground leaves its mark on it as it goes, all cosmetic and only near the camera:
 *
 * - Plants give way (docs/design/plant-touch.md): grass and bushes part round people, animals and vehicles and close behind
 *   them, a blast whips everything round it, a tree shudders at each blow of the axe. colony::PlantTouch keeps the list;
 *   this writes it into MPC_Wind, which every plant material reads (made by the FoliageMaterials commandlet).
 * - Feet throw up dust, sand, mud, snow or water by the ground they come down on (docs/design/footfall.md, colony::footfall),
 *   and so do hard landings.
 *
 * Console: GroundTouch.Plants, GroundTouch.Feet, GroundTouch.Metres.
 */
UCLASS()
class RIM3D_API UGroundTouchSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** For the smoke tests. */
	const colony::PlantTouch& GetPlants() const { return Plants; }
	bool HasPlantMaterials() const { return Collection != nullptr; }
	int32 GetSteps() const { return Steps; }
	int32 GetSprays() const { return Sprays; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** One walker's feet between two frames. */
	struct FWalker
	{
		FVector Last = FVector::ZeroVector;
		float Walked = 0.0f;   // metres since its last step
		float Falling = 0.0f;  // metres a second downwards, the fastest since it left the ground
		bool bLeft = false;    // which foot is next
		uint32 SeenFrame = 0;
	};

	void OnSimEvent(const colony::Event& Event);
	void OnWorkBeat(colony::Entity Who);
	void UpdatePlants(const colony::Sim& Sim, const colony::Snapshot& Snapshot, const FVector& Eye, float Seconds);
	void UpdateFeet(const colony::Sim& Sim, const colony::Snapshot& Snapshot, const FVector& Eye, float Seconds);

	TWeakObjectPtr<USimSubsystem> Bridge;
	FDelegateHandle EventHandle;
	FDelegateHandle BeatHandle;
	UPROPERTY()
	TObjectPtr<UMaterialParameterCollection> Collection;
	bool bLookedForCollection = false;
	int32 Written = 0;  // touches the collection holds now
	colony::PlantTouch Plants;
	std::vector<colony::PlantToucher> Touchers;
	TMap<uint32, FWalker> Walkers;
	uint32 Frame = 0;
	int32 BuiltGeneration = -1;
	int32 Steps = 0;
	int32 Sprays = 0;
};
