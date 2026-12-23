#pragma once

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "Subsystems/WorldSubsystem.h"

#include "SkyRocksSubsystem.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UPrimitiveComponent;
class UProceduralMeshComponent;
class USceneComponent;
class USimSubsystem;
class UStaticMesh;
namespace colony { class Sim; }
struct FSkyRocksShared;
struct FSkyRockBuild;

/** What the floating rocks have drawn (smoke test `skyrocks`). */
struct FSkyRocksStats
{
	int32 Rocks = 0;       // over the map
	int32 Distant = 0;     // past its edge
	int32 Drawn = 0;       // of both, up now
	int32 KindsMissing = 0;  // scans and plants whose mesh isn't there
	int64 Scans = 0;
	int64 Plants = 0;
	int64 Strands = 0;
	int32 MistBanks = 0;
	int32 OreCells = 0;    // ore boulders standing
	int32 Hidden = 0;      // out of the overseer's sight now
	int64 Triangles = 0;   // of the rocks' own skins, finest level
	double SlowestUploadMs = 0.0;
};

/**
 * The floating rocks (docs/design/sky-rocks.md). The sim makes them with the map (`Map::skyRocks`) and says what they wear
 * (`colony::skyDress`); this only draws it, all cosmetic (no collision: the sim's own shape is what stops a craft):
 * - each rock's skin, from the sim's formula, in up to three levels of detail by distance, on the terrain's own material;
 * - the scanned cliffs of the rock kit pressed into its faces, and the plant library's trees, ferns, ivy and lianas,
 *   instanced, small things gone past a distance and thinned by the foliage quality setting;
 * - roots down the sides and slung between the rocks, as tubes in the strangler fig's bark;
 * - banks of mist round the big ones (local fog volumes); the water that falls off them is the waterfall subsystem's;
 * - the lumps of rare ore on the tops, as boulders, each gone once it is mined;
 * - the giants past the map's edge: a coarse skin and a forest.
 * Everything heavy is worked out on other threads, nearest rock first, and put up one rock a frame.
 * In the overseer's view a rock between the camera and the ground looked at is hidden, but keeps its shadow.
 * `SkyRocks.Enable 0` hides them all, `SkyRocks.Mist 0` the mist.
 */
UCLASS()
class RIM3D_API USkyRocksSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Whether every rock of the map is up. */
	bool IsBuilt() const { return Holder != nullptr && Pending.IsEmpty(); }
	const FSkyRocksStats& GetStats() const { return Stats; }
	/** Builds every rock again from the sim now. */
	void RebuildAll();
	/** False while a rock is hidden from the overseer: clicks then go to the ground under it. */
	static bool AreShown(const UWorld* World);

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FRock
	{
		int32 Id = -1;  // -1: the roots between the rocks
		FVector Middle = FVector::ZeroVector;  // map cm
		double RadiusCm = 0.0;
		double BottomCm = 0.0;
		double TopCm = 0.0;
		bool bDistant = false;
		UProceduralMeshComponent* Skin = nullptr;  // owned by Holder, as the rest
		TArray<UPrimitiveComponent*> Parts;
		int32 Levels = 0;
		int32 ShownLevel = -1;
		bool bHidden = false;
	};
	struct FOreCell
	{
		int32 X = 0;
		int32 Y = 0;
		UInstancedStaticMeshComponent* Component = nullptr;
		int32 Instance = -1;
	};

	void Reset();
	void LoadMeshes();
	void Launch(int32 Id, const FVector& Middle, double RadiusCm, double BottomCm, double TopCm, bool bDistant);
	void Upload(const FSkyRockBuild& Build, FRock& Rock);
	void UploadOres();
	void UpdateOres();
	void UpdateViews();
	UProceduralMeshComponent* NewMesh(const TCHAR* Name, bool bShadow);

	TWeakObjectPtr<USimSubsystem> Bridge;
	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder = nullptr;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMesh>> ScanMeshes;
	/** One per plant of the rules and model of it: PlantFirst[plant] + model. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMesh>> PlantMeshes;
	TArray<int32> PlantFirst;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> SkinMaterial = nullptr;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> RootMaterial = nullptr;

	TSharedPtr<const FSkyRocksShared, ESPMode::ThreadSafe> Shared;
	TArray<TPair<FRock, TFuture<TSharedPtr<FSkyRockBuild, ESPMode::ThreadSafe>>>> Pending;
	TArray<FRock> Rocks;
	TArray<FOreCell> Ores;
	const colony::Sim* BuiltSim = nullptr;
	int32 BuiltGeneration = -1;
	int32 BuiltFoliage = -1;
	int32 HiddenNow = 0;
	FVector BuiltOrigin = FVector::ZeroVector;
	FSkyRocksStats Stats;
};
