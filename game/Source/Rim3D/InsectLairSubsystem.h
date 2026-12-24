#pragma once

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "Subsystems/WorldSubsystem.h"

#include "InsectLairSubsystem.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UPointLightComponent;
class UProceduralMeshComponent;
class USimSubsystem;
class UStaticMesh;
namespace colony { class InsectLair; class Map; class Sim; }
struct FLairBlockBuild;

/** What the insect lair has drawn (smoke test `insectlair`). */
struct FInsectLairStats
{
	int32 Blocks = 0;        // of its shape, up now
	int32 BlocksWanted = 0;
	int32 Pieces = 0;
	int32 KindsMissing = 0;  // pieces of the kit whose mesh isn't there
	int32 Pods = 0;          // glowing pods
	int32 LightsOn = 0;      // of the pool, lit now
	int64 Triangles = 0;
	int64 GrowthTriangles = 0;  // what the hive has grown over it
	double SlowestUploadMs = 0.0;
	bool bGroundHidden = false;  // the overseer looks down into it
};

/**
 * The great insect lair (docs/design/insect-lair.md). The sim plans it with the map (`Map::lair`); this only draws it, all
 * cosmetic (the sim's own cells stop feet and shots):
 * - its walls, floors and ceilings from the sim's own shape (`colony::lairMesh`), on the terrain's material: one block of 24 m
 *   at a time, worked out on other threads, put up one a frame;
 * - what the hive has grown over all that (`colony::lairGrowth`): a wet hide with ropes, tendons and films, on M_LairHide;
 * - what the hive put in it, from the lair kit (`colony::lairPieces`): eggs, cocoons, combs, resin, shells, bones, pods, roots;
 * - the boulders round its mouth;
 * - light: every pod glows, and the ones nearest to the camera have a real lamp in them.
 * The brood mounds are buildings and the insects creatures, drawn as everywhere.
 * When the overseer looks at the lair's level (Page Down from the ground, once somebody has been in it) the ground and all on
 * it is hidden, and since the skin has one side only, one sees into every chamber through its ceiling.
 * `InsectLair.Enable 0` hides it, `InsectLair.Lights <n>` sets how many lamps (0: by the foliage quality).
 */
UCLASS()
class RIM3D_API UInsectLairSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Whether all of the map's lair is up (true on a map without one). */
	bool IsBuilt() const { return BuiltSim != nullptr && Pending.IsEmpty(); }
	const FInsectLairStats& GetStats() const { return Stats; }
	void RebuildAll();

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	void Reset();
	void Upload(const FLairBlockBuild& Build);
	void PlacePieces(const colony::Map& Map);
	void UpdateLights(float DeltaTime);
	void UpdateGroundHidden();
	UInstancedStaticMeshComponent* NewPieces(UStaticMesh* Mesh, bool bShadow, float CullCm);

	TWeakObjectPtr<USimSubsystem> Bridge;
	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder = nullptr;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> SkinMaterial = nullptr;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> HideMaterial = nullptr;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> FilmMaterial = nullptr;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UPointLightComponent>> Lamps;
	TArray<TFuture<TSharedPtr<FLairBlockBuild, ESPMode::ThreadSafe>>> Pending;
	TArray<FVector> Pods;       // world places of the pods' light
	TArray<bool> PodCold;       // a wall sac's pale green light, not a pod's amber
	TArray<int32> LampPod;      // which pod a lamp stands in, -1 none
	TArray<float> LampNow;      // how bright it is, 0 to 1: lamps fade, they don't jump
	TArray<TWeakObjectPtr<AActor>> HiddenActors;
	const colony::Sim* BuiltSim = nullptr;
	int32 BuiltGeneration = -1;
	float SinceScan = 0.0f;
	FInsectLairStats Stats;
};
