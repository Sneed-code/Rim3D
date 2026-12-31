#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "PitchedRoofSubsystem.generated.h"

class AActor;
class UMaterialInterface;
class UProceduralMeshComponent;
class USimSubsystem;
namespace colony { class Sim; struct PitchedRoof; }

/**
 * Slanted roofs on screen (sneed 2026-12-07 and 2026-12-25, docs/design/pitched-roofs.md, roof-shell.md). The sim says
 * which cells make one roof (PitchedRoofs::shellOf) and builds its shape (buildPitchedRoof): shingles or tiles in rows, the
 * sides closed in the wall's own surface, eaves with gutters, a ridge, boards and rafters under it, holes where tiles are
 * gone. One mesh a roof and one for its fine detail (drawn up close only), made again only when that roof changes.
 *
 * Hidden with the other roofs in the overseer view (\) and cut away above the level the overseer looks at, or over the
 * building somebody is in (URoomViewSubsystem).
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
	int32 GetRoofsDrawn() const { return Roofs.Num(); }
	int32 GetRebuilds() const { return Rebuilds; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

protected:
	struct FRoof
	{
		UProceduralMeshComponent* Body = nullptr;
		UProceduralMeshComponent* Trim = nullptr;
		uint64 Signature = 0;
		int32 Level = 0;
		int32 Tiles = 0;
		/** Its cells (y * the map's width + x), for the building somebody is in. */
		TArray<int32> Cells;
		bool bSeen = false;
	};

	void Teardown();

private:
	void Rebuild();
	void ApplyVisibility(bool bForce);
	bool WantRoofs() const;
	/** The surface of a wall under the roof, for its sides. */
	UMaterialInterface* SideOf(const colony::PitchedRoof& Roof, FString& OutSheet, double& OutMetres) const;

	UPROPERTY()
	TObjectPtr<AActor> DrawActor;

	/** By the roof's id; the components belong to DrawActor. */
	TMap<int32, FRoof> Roofs;

	const colony::Sim* BuiltSim = nullptr;
	int32 BuiltGeneration = -1;
	uint64 RoofChanges = ~0ULL;
	uint64 OtherChanges = ~0ULL;
	double LastLook = 0.0;
	int32 ShownTop = -2;
	uint32 ShownOpened = 0;
	bool bRoofsShown = true;
	int32 TilesDrawn = 0;
	int32 Rebuilds = 0;
	FVector BuiltOrigin = FVector::ZeroVector;

	TWeakObjectPtr<USimSubsystem> Bridge;
};
