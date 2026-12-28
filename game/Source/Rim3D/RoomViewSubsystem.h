#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "BuildingSubsystem.h"
#include "IsmDiff.h"

#include "RoomViewSubsystem.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;
class USimSubsystem;

/**
 * Seeing inside buildings (sneed 2026-12-25, docs/design/seeing-inside.md). Two things, both only for the eye:
 *
 * - **As a colonist** in a building: once the camera is over the ceiling, the ceiling, the roof and the storeys above that
 *   building are off (ULevelsSubsystem::SetOpened), and the walls between the camera and the colonist sink to a low stub
 *   and rise again behind them. In the overseer view with roofs shown, the building a selected person is in is open the
 *   same way.
 * - **Low walls** in the overseer view with roofs off: the walls of the storey looked at are drawn as those stubs
 *   (ULevelsSubsystem::GetLowWallsLevel).
 *
 * Which building and which walls is worked out in the sim plugin (RoomView.h), ten times a second at most, and only while
 * somebody is inside; the stubs of a storey only when a wall changes.
 * Console: RoomView.Enable (0: roofs and walls stay in the way).
 */
UCLASS()
class RIM3D_API URoomViewSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Walls drawn low on the storey looked at, and walls sunk in front of the colonist (smoke test `levels`). */
	int32 GetLowWalls() const { return LowWalls; }
	int32 GetSunkWalls() const { return Sunk.Num(); }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FSunk
	{
		UBuildingSubsystem::FWallStub Stub;
		float HeightCm = 0.0f;
		double LastInWay = 0.0;
		int32 GoingFrames = 0;
	};
	/** The boxes of stubs: one component for each surface, and one for their caps. */
	struct FLayer
	{
		UInstancedStaticMeshComponent* Component = nullptr;
		FIsmDiff Diff;
	};
	using FBoxes = TMap<UMaterialInterface*, TArray<FTransform>>;

	void Teardown();
	bool MakeHolder();
	/** Opens the building over the colonist or the selected people, and finds the walls in the way. */
	void Look(double Now);
	void OpenAround(const TArray<colony::CellPos>& Cells);
	void StepSunk(double Now, float DeltaTime);
	void DrawLowWalls(double Now);
	void AddStub(const UBuildingSubsystem::FWallStub& Stub, float HeightCm, FBoxes& Boxes) const;
	void Draw(TMap<UMaterialInterface*, FLayer>& Layers, const FBoxes& Boxes);

	UPROPERTY()
	TObjectPtr<AActor> Holder;
	UPROPERTY()
	TObjectPtr<UStaticMesh> Box;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> CapMaterial;
	/** Keeps the walls' surfaces while a layer uses them. */
	UPROPERTY()
	TArray<TObjectPtr<UMaterialInterface>> Kept;

	TMap<UMaterialInterface*, FLayer> LowLayers;
	TMap<UMaterialInterface*, FLayer> SunkLayers;
	TMap<uint32, FSunk> Sunk;
	/** The building open now: its cells, and what it was worked out from. */
	TArray<colony::CellPos> OpenFor;
	uint64 OpenSignature = 0;
	uint32 OpenedSerial = 0;
	bool bOpen = false;
	double LastLook = 0.0;
	int32 LowLevel = -1;
	uint64 LowSeen = 0;
	uint64 LowDrawn = 0;
	double LowSeenAt = 0.0;
	int32 LowWalls = 0;
	const colony::Sim* BuiltSim = nullptr;
	int32 BuiltGeneration = -1;

	TWeakObjectPtr<USimSubsystem> Bridge;
};
