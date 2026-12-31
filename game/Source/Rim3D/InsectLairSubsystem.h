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
namespace colony { struct Event; }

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
	int32 Litter = 0;        // small pieces underfoot
	int32 Redrawn = 0;       // blocks drawn anew because somebody dug or tore something there
	int32 PiecesGone = 0;    // broken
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
 * - the small stuff underfoot (`colony::lairLitter`): crumbled earth, bits of shell, slime puddles, hair roots;
 * - light: every pod glows, and the ones nearest to the camera have a real lamp in them.
 * What is dug away, torn off or broken in play (insect-lair.md "Everything breaks") goes from the picture the same second: only
 * the blocks the sim says have changed are worked out again, a few at a time.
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
	/** Looking down into the lair hides every plain actor (the land and the sky). One that must work down there too says so here. */
	static void KeepWithLair(AActor* Actor);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Whether all of the map's lair is up (true on a map without one). */
	bool IsBuilt() const { return BuiltSim != nullptr && Pending.IsEmpty() && !FirstCopy.IsValid(); }
	/** Whether it shows the lair as it is this moment, with all that was dug and broken. */
	bool IsUpToDate() const;
	const FInsectLairStats& GetStats() const { return Stats; }
	void RebuildAll();

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	void Reset();
	/** One block of the lair and what is up of it. */
	struct FBlock
	{
		int32 MinX = 0, MinY = 0, SizeX = 0, SizeY = 0;
		uint32 Version = 0;    // of the sim's block, as drawn or being worked out
		bool bWorking = false;
		TWeakObjectPtr<UProceduralMeshComponent> Skin, Grown;
		TArray<TPair<FString, int32>> Litter;  // which instances of which small pieces lie in it
	};
	/** One kind of the small stuff underfoot: all of it in the lair, and the instances no block uses now. */
	struct FLitterKind
	{
		TWeakObjectPtr<UInstancedStaticMeshComponent> Component;
		TArray<int32> Free;
	};
	/** A piece somebody may break: which instance shows it, and its light. */
	struct FPlaced
	{
		int32 Prop = -1;
		TWeakObjectPtr<UInstancedStaticMeshComponent> Component;
		int32 Instance = -1;
		int32 Pod = -1;
	};
	void FindBlocks(const colony::InsectLair& Lair);
	/** The next few of the blocks not drawn yet; never all at once, which would take every core of the machine. */
	void StartFirstBlocks();
	void StartBlock(int32 Index, const TSharedPtr<const colony::InsectLair, ESPMode::ThreadSafe>& Lair);
	void UpdateChanged(const colony::InsectLair& Lair);
	void PlaceLitter(FBlock& Block, const FLairBlockBuild& Build);
	void OnSimEvent(const colony::Event& Event);
	UProceduralMeshComponent* Upload(const FLairBlockBuild& Build);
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
	/** A block's skin and what grows on it, worked out together so that they always fit each other. */
	using FBlockPair = TPair<TSharedPtr<FLairBlockBuild, ESPMode::ThreadSafe>, TSharedPtr<FLairBlockBuild, ESPMode::ThreadSafe>>;
	TArray<TPair<int32, TFuture<FBlockPair>>> Pending;
	TArray<FBlock> Blocks;
	TSharedPtr<const colony::InsectLair, ESPMode::ThreadSafe> FirstCopy;  // the lair as it was at the start, until every block has begun
	TArray<FPlaced> Placed;
	TMap<FString, FLitterKind> LitterKinds;
	uint32 PropsSeen = 0;
	FDelegateHandle EventHandle;
	TArray<FVector> Pods;       // world places of the pods' light
	TArray<bool> PodOut;        // its pod is broken
	TArray<bool> PodCold;       // a wall sac's pale green light, not a pod's amber
	TArray<int32> LampPod;      // which pod a lamp stands in, -1 none
	TArray<float> LampNow;      // how bright it is, 0 to 1: lamps fade, they don't jump
	TArray<TWeakObjectPtr<AActor>> HiddenActors;
	const colony::Sim* BuiltSim = nullptr;
	int32 BuiltGeneration = -1;
	float SinceScan = 0.0f;
	FInsectLairStats Stats;
};
