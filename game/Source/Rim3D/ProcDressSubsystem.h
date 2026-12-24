#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ProcDressSubsystem.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class USimSubsystem;
class UStaticMesh;
namespace colony { class Sim; class ProcDress; }

/** What the generators' pieces came to on screen. */
struct FProcDressStats
{
	int32 Kinds = 0;          // kinds of piece the sim names
	int32 KindsWithMesh = 0;  // of those, the ones whose mesh was found
	int64 Instances = 0;      // pieces drawn now
	int64 Skipped = 0;        // pieces not drawn because their mesh is missing
	int32 Regions = 0;        // regions holding at least one piece
	int64 RegionRebuilds = 0; // regions rebuilt after a chunk changed (a tree felled, a wall torn down)
	double FullBuildMs = 0.0;
};

/**
 * The cosmetic pieces of the generated forests, ruins and caves (docs/design/procgen.md): vines, roots, fallen logs, rubble,
 * wrecks, stalactites. The sim decides every piece (`colony::ProcDress`) and takes one away with the tree or wall that held
 * it; this only draws them, instanced, with no collision (the sim's own solids are what blocks). Cut into regions of 4 x 4
 * sim chunks (128 m) like the rock kit; one region is rebuilt a frame at most. A kind whose mesh is not in the project is
 * skipped and counted. `ProcDress.Enable 0` hides it all.
 */
UCLASS()
class RIM3D_API UProcDressSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	bool IsBuilt() const { return Holder != nullptr; }
	const FProcDressStats& GetStats() const { return Stats; }
	/** Builds every region again from the sim now. */
	void RebuildAll();

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FProcRegion
	{
		/** One component per kit kind (index), null where the region has none of it. */
		TArray<UInstancedStaticMeshComponent*> Components;  // owned by Holder
		/** The sim chunk versions this region was built from, row by row over its chunks. */
		TArray<uint32> Versions;
		int64 Instances = 0;
	};

protected:
	void Reset();

private:
	void LoadMeshes(const colony::ProcDress& Dress);
	void BuildRegion(const colony::ProcDress& Dress, int32 RX, int32 RY);
	bool RegionChanged(const colony::ProcDress& Dress, int32 RX, int32 RY) const;

	TWeakObjectPtr<USimSubsystem> Bridge;
	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder = nullptr;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMesh>> Meshes;
	TArray<FProcRegion> Regions;
	int32 RegionsX = 0;
	int32 RegionsY = 0;
	const colony::Sim* BuiltSim = nullptr;
	int32 BuiltGeneration = -1;
	int32 BuiltEnable = -1;
	FVector BuiltOrigin = FVector::ZeroVector;
	FProcDressStats Stats;
};
