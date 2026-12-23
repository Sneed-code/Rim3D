#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Birds.h"

#include "BirdSubsystem.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class UStaticMesh;
class USimSubsystem;
class UTerrainSubsystem;
namespace colony { struct Event; class Map; class Sim; }

/**
 * Background birds (docs/design/birds.md), all cosmetic: a few round the camera that fly in, sit on tree tops, walls and
 * roofs, and scatter from shots, blasts and falling trees. colony::BirdFlock moves them, the same rules for every kind
 * in assets/bird_art.json. They are drawn as instances of still poses (no skeletons, no animation), without shadows, and
 * a sitting bird costs nothing but its place in the list.
 *
 * Paused game: they wait. Console: Birds.Max (0: none).
 */
UCLASS()
class RIM3D_API UBirdSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& InCollection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Birds about now, and how many of them sit. */
	int32 GetBirds() const;
	int32 GetSitting() const;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FKind
	{
		FString Name;
		colony::BirdKind Numbers;
		float Share = 1.0f;
		TUniquePtr<colony::BirdFlock> Flock;
		/** First component of its poses in Draws: the wingbeat, then sitting. */
		int32 FirstDraw = 0;
		/** Per bird: the pose it is drawn in now (an index into Draws), or none. */
		TArray<int32> Drawn;
	};

	void OnSimEvent(const colony::Event& Event);
	void ReadKinds();
	bool EnsureScene();
	void Teardown();
	void Draw(FKind& Kind);

	TWeakObjectPtr<USimSubsystem> Bridge;
	FDelegateHandle EventHandle;
	UPROPERTY()
	TObjectPtr<AActor> Holder;
	UPROPERTY()
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Draws;
	TArray<FKind> Kinds;
	bool bKindsRead = false;
	bool bNoArt = false;
	int32 BuiltGeneration = -1;

	/** The highest point of each tree model, in its own space. */
	TMap<TWeakObjectPtr<const UStaticMesh>, FVector> Crowns;
	/** Top of the trees in blocks of 8 x 8 m (metres above sea level), and when it was looked up. */
	TMap<int32, FVector2f> Canopy;
	double Clock = 0.0;

	friend struct FBirdMapView;
};
