#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Defs.h"

#include "PitchedRoofSubsystem.generated.h"

class AActor;
class UMaterialInterface;
class UProceduralMeshComponent;
class UTexture2D;
class USimSubsystem;
namespace colony { class Sim; struct PitchedRoof; }

/**
 * Slanted roofs on screen (sneed 2026-12-07, docs/design/pitched-roofs.md). The sim's PitchedRoofs says which cells
 * make one roof and how high its slope is over each; this draws every built roof tile as its own segment of the slope
 * (so a blown-out tile leaves a hole), with the eaves hanging over the roof's low edges, gable boards closing its ends
 * and trusses (rafters and tie beams every 2 m) under it. Wood shingles for wood, terracotta tiles for stone, rough timber
 * for the frame: the Codex textures in assets/textures/roofs, loaded at start onto the gun material (M_GunPBR); plain
 * colours if that is missing. One procedural mesh per roof, rebuilt when roofs, buildings or ceilings change.
 *
 * Hidden with the other roofs in the overseer view (\) and cut away above the level the overseer looks at.
 * Console: PitchedRoofs.Enable (0 draws none).
 */
UCLASS()
class RIM3D_API UPitchedRoofSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Roof tiles drawn now, and roofs. */
	int32 GetTilesDrawn() const { return TilesDrawn; }
	int32 GetRoofsDrawn() const { return Meshes.Num(); }
	int32 GetRebuilds() const { return Rebuilds; }

	/** A roof that has left the map (a skyhull in the air): a mesh of its own under the actor's root, in its frame (cells of
	 *  the roof's rect from the actor's origin, a level kLevelHeightM high). `Tiles` are the tiles that stand, by cell, and
	 *  what each is made of. Null if none does. */
	UProceduralMeshComponent* BuildInAir(AActor& Actor, const colony::PitchedRoof& Roof, const TMap<FIntPoint, colony::DefId>& Tiles);

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	void Teardown();
	void Rebuild();
	void ApplyVisibility(bool bForce);
	bool WantRoofs() const;
	void LoadMaterials();

	UPROPERTY()
	TObjectPtr<AActor> DrawActor;

	UPROPERTY()
	TArray<TObjectPtr<UProceduralMeshComponent>> Meshes;
	TArray<int32> MeshLevels;

	/** Wood shingles, terracotta tiles, timber. */
	UPROPERTY()
	TArray<TObjectPtr<UMaterialInterface>> Materials;
	UPROPERTY()
	TArray<TObjectPtr<UTexture2D>> Textures;
	bool bTextured = false;

	const colony::Sim* BuiltSim = nullptr;
	int32 BuiltGeneration = -1;
	uint64 Signature = ~0ULL;
	int32 ShownTop = -2;
	bool bRoofsShown = true;
	int32 TilesDrawn = 0;
	int32 Rebuilds = 0;
	FVector BuiltOrigin = FVector::ZeroVector;

	TWeakObjectPtr<USimSubsystem> Bridge;
};
