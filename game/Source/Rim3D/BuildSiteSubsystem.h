#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/BuildStages.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"
#include "IsmDiff.h"

#include "BuildSiteSubsystem.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class USimSubsystem;
class UStaticMesh;

/**
 * Dresses building sites (docs/design/build-stages.md): stakes and string, the materials stacked beside the plan, the bare
 * frame, scaffolding and a ladder at tall parts, a machine's cable, and the offcuts and dust that fade once it is done. What
 * stands where is a rule in the sim plugin (ColonySim/BuildStages.h); the building itself closing over its frame is drawn by
 * UBuildingSubsystem. Cosmetic only.
 *
 * All sites share one instanced component for each kind of piece on a level, changed only where a site changed (FIsmDiff),
 * looked at a few times a second, so a big base with nothing being built costs one pass over its buildings and draws
 * nothing. Console: BuildSites.Enable (0 draws none).
 */
UCLASS()
class RIM3D_API UBuildSiteSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Sites dressed now, pieces drawn round them, and finished ones whose leftovers still lie there. */
	int32 GetSites() const { return Sites.Num(); }
	int32 GetPiecesDrawn() const { return PiecesDrawn; }
	int32 GetLeftovers() const { return Fading.Num(); }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FSite
	{
		colony::stages::Subject Subject;
		colony::stages::Look Look;
		colony::DefId Def;
		colony::CellPos Cell;     // one of its cells, to see later whether it was finished
		FVector2D Middle = FVector2D::ZeroVector;  // metres on the map
		float FootZ = 0.0f;       // metres
		bool bTakingDown = false;
		double DoneAt = 0.0;      // a finished one: when (world seconds)
	};
	struct FPieces
	{
		UInstancedStaticMeshComponent* Component = nullptr;
		FIsmDiff Diff;
	};

	void Clear();
	bool LoadPieces();
	void ReadSites(double Now);
	void Draw(double Now);

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMesh>> Meshes;
	TMap<int32, FPieces> Components;  // level * kPieces + piece
	TMap<uint32, FSite> Sites;        // by entt id
	TArray<FSite> Fading;
	bool bLoaded = false;
	bool bAnyMesh = false;
	const void* DrawnSim = nullptr;
	int32 PiecesDrawn = 0;
	uint64 DrawnSignature = 0;
	double NextLook = 0.0;
	int32 ShownTop = -2;
};
