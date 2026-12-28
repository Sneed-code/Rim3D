#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/VolcanoShards.h"

#include <vector>

#include "VolcanoRockSubsystem.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class UStaticMesh;
class USimSubsystem;
namespace colony { struct Event; class Sim; }

/** What it drew (smoke test `volcano`). */
struct FVolcanoRockStats
{
	int32 Obsidian = 0;  // clusters standing now, each one that can be mined
	int32 Boulders = 0;
	int32 Loose = 0;     // pieces that only lie about near the eye
	int32 Broken = 0;    // seen to break so far
	float WorstMs = 0.0f;
};

/**
 * What stands and lies on a volcano (docs/design/volcano.md "Obsidian"): the obsidian and the lava boulders the sim has in its cells
 * (Mineables), and round the eye the splinters and stones that lie about, which are only to be looked at. None of those where lava has
 * run, where something is built or where a thing stands. Models and material: art step lava-art.
 *
 * Console: Lava.Rocks.
 */
UCLASS()
class RIM3D_API UVolcanoRockSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Its models are there. */
	bool IsReady();
	const FVolcanoRockStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** A block of loose pieces, 16 m a side. */
	struct FBlock
	{
		TArray<TWeakObjectPtr<UInstancedStaticMeshComponent>> Parts;
		uint64 Free = 0;  // which cells had room for them
		int32 Count = 0;
	};
	struct FStanding
	{
		FTransform At;
		int32 Model = 0;  // obsidian first, then the boulders
		int32 Cell = 0;
	};

	void OnSimEvent(const colony::Event& Event);
	void Forget();
	bool EnsureHolder();
	UInstancedStaticMeshComponent* NewPart(UStaticMesh* Mesh, double SeenCm);
	/** Looks through a few rows more of the map; once through all, what stands is drawn afresh if any of it is new, gone or higher. */
	void LookForStanding(const colony::Sim& Sim, const FVector& Origin);
	void DrawStanding(int32 Model);
	void DrawLoose(const colony::Sim& Sim, const FVector& Origin, const FVector& Eye);
	uint64 FreeCells(const colony::Sim& Sim, int32 BlockX, int32 BlockY, TArray<bool>& Out) const;
	void BuildBlock(const colony::Sim& Sim, const FVector& Origin, int32 BlockX, int32 BlockY, const TArray<bool>& Free, FBlock& Block);
	void Drop(FBlock& Block);

	TWeakObjectPtr<USimSubsystem> Bridge;
	FDelegateHandle EventHandle;
	TMap<FIntPoint, FBlock> Blocks;
	TArray<FStanding> Found;    // so far, this time through the map
	TArray<FStanding> Standing;  // as drawn
	uint32 FoundHash = 0;
	uint32 DrawnHash = 0;
	int32 NextRow = 0;
	int32 NextCheck = 0;
	int32 BuiltLand = -1;
	std::vector<colony::shards::Lying> Some;
	FVolcanoRockStats Stats;
	bool bArtTried = false;

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	/** Obsidian, boulders, splinters: colony::shards' models in that order. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMesh>> Models;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Stand;
};
