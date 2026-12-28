#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ProcDressSubsystem.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class USimSubsystem;
class UStaticMesh;
class UTerrainSubsystem;
namespace colony { class Sim; class ProcDress; struct ProcPiece; }

/** What the generators' pieces came to on screen. */
struct FProcDressStats
{
	int32 Kinds = 0;          // kinds of piece the sim names
	int32 KindsWithMesh = 0;  // of those, the ones whose mesh was found
	int64 Instances = 0;      // pieces drawn now
	int64 Skipped = 0;        // pieces not drawn because their mesh is missing
	int32 PlantModels = 0;    // plant library models in use for vines, trunk ferns, logs and litter
	int32 Regions = 0;        // regions holding at least one piece
	int64 RegionRebuilds = 0; // regions rebuilt after a chunk changed (a tree felled, a wall torn down)
	double FullBuildMs = 0.0;
};

/**
 * The cosmetic pieces of the generated forests, ruins and caves (docs/design/procgen.md): vines, roots, fallen logs, rubble,
 * wrecks, stalactites. The sim decides every piece (`colony::ProcDress`) and takes one away with the tree or wall that held
 * it; this only draws them, instanced, with no collision (the sim's own solids are what blocks). Cut into regions of 4 x 4
 * sim chunks (128 m) like the rock kit; one region is rebuilt a frame at most. A kind whose mesh is not in the project is
 * skipped and counted. Vines, trunk ferns, logs and litter take their model from the plant library by the spot they are on
 * (docs/design/plant-library.md). `ProcDress.Enable 0` hides it all.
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
		/** What each kind was last drawn from: a kind that comes out the same keeps its component. */
		TArray<uint32> Drawn;
		int64 Instances = 0;
	};

protected:
	void Reset();

private:
	void LoadMeshes(const colony::ProcDress& Dress);
	/** Loads the plant library's models the pieces of this map pick, after the pieces' own meshes. */
	void LoadPlantModels(const colony::ProcDress& Dress);
	/** Where and how a piece stands when the plant library draws it: an index into Meshes, or -1 for one drawn as its own kind. */
	int32 PlantPiece(const colony::ProcPiece& Piece, FTransform& Out) const;
	void BuildRegion(const colony::ProcDress& Dress, int32 RX, int32 RY);
	bool RegionChanged(const colony::ProcDress& Dress, int32 RX, int32 RY) const;
	/** Rock overhead (cave ceilings, dripstone) goes with the roofs in the colony view; its shadow stays. */
	void ShowOverhead(bool bForce);

	TWeakObjectPtr<USimSubsystem> Bridge;
	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder = nullptr;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMesh>> Meshes;
	/** By the plant library's model index: an index into Meshes, -1 if unused or not made. The first PlantFirst meshes are the pieces' own. */
	TArray<int32> MeshOfModel;
	int32 PlantFirst = 0;
	/** By mesh: drawn with the rock material (M_RockPBR), which wants the map's rock colour with every piece. */
	TArray<bool> RockMade;
	/** By mesh: hangs from a cave's ceiling. */
	TArray<bool> Overhead;
	bool bOverheadShown = true;
	TWeakObjectPtr<UTerrainSubsystem> Terrain;
	TArray<FProcRegion> Regions;
	int32 RegionsX = 0;
	int32 RegionsY = 0;
	const colony::Sim* BuiltSim = nullptr;
	int32 BuiltGeneration = -1;
	int32 BuiltEnable = -1;
	FVector BuiltOrigin = FVector::ZeroVector;
	FProcDressStats Stats;
};
