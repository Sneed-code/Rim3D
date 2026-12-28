#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "RoadSubsystem.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UProceduralMeshComponent;
class UStaticMesh;
class USimSubsystem;
struct FSimPick;
namespace colony { class Sim; }

/** What a click does with the road tools in hand (docs/design/roads.md). */
enum class ERoadToolMode : uint8
{
	/** Click points along the way, right click (or Enter) to finish: the road is planned through them. */
	Draw,
	/** Click on a road: a zebra crossing there. */
	Crossing,
	/** Click on a road: its craters and cracked cells are dug up and laid again. */
	Repair,
	/** Click on a road: it is taken away (its laid floors marked to be taken up). */
	Remove,
};

/**
 * City roads and pavements on screen (sneed 2026-12-15, docs/design/roads.md). The sim's Roads says where every road
 * runs, its kind, its junctions and its damage; this draws each finished road as one smooth surface along its curve:
 * the carriageway in its asphalt (or concrete, cobbles, gravel), gutters and kerb stones, raised pavements behind them
 * with dropped kerbs at crossings, the painted lines (dashed centre lines, double yellows, lane lines, edge lines, stop
 * lines, zebra crossings), junction areas with rounded kerbed corners, and holes where blasts left craters (the Astra
 * crater pieces sit in them) with drains and manhole covers along the way. Plans and half-laid roads show as the
 * floors being laid, cell by cell; once a road's every cell is laid it is drawn whole.
 *
 * The road tools (Build menu, Roads): a road kind tile in hand, click points along the way and right click to finish.
 * Console: Roads.Enable (0 draws none, the laid floors show instead), Roads.Props (0: no drains or manholes).
 */
UCLASS()
class RIM3D_API URoadSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	// ---- The tools (UOrdersSubsystem hands clicks here while a road tool is in hand) ----
	void SetMode(ERoadToolMode NewMode) { Mode = NewMode; Points.Reset(); }
	ERoadToolMode GetMode() const { return Mode; }
	/** The road kind drawn (a Roads def of kind "kind": Track, Street, Road, Avenue, Footpath); its default surfaces. */
	void SetKind(const FString& Kind);
	const FString& GetKind() const { return Kind; }
	/** A left click on the ground with a road tool. */
	void HandleClick(const FSimPick& Pick);
	/** Right click or Enter: finishes the road being drawn. False when no point is down (the tool is put away). */
	bool Finish();
	/** Escape: drops the points; false if there were none. */
	bool DropPoints();
	int32 GetPointCount() const { return Points.Num(); }
	/** Inside the strip over the build tiles while a road tool is in hand: what a click does, surface, pavement. */
	void DrawToolContents(float Scale);
	/** Called by the orders tools when the road tool is put away. */
	void ToolPutAway() { Points.Reset(); }
	bool IsToolActive() const;

	// ---- For tests ----
	/** How often the strip was drawn with a road kind in hand (smoke `hud`). */
	int32 GetToolFrames() const { return ToolFrames; }
	int32 GetSegmentsDrawn() const { return SegmentsDrawn; }
	int32 GetJunctionsDrawn() const { return JunctionsDrawn; }
	int32 GetHolesCut() const { return HolesCut; }
	int32 GetRebuilds() const { return Rebuilds; }
	int32 GetPropsPlaced() const { return PropsPlaced; }
	int32 GetTriangles() const { return Triangles; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
protected:
	void Teardown();

private:
	void Rebuild();
	void LoadMaterials();
	UMaterialInterface* SurfaceMaterial(const FString& FloorSurface);
	UStaticMesh* KitMesh(const TCHAR* Name);
	UInstancedStaticMeshComponent* PropComponent(UStaticMesh* Mesh);
	void DrawPreview() const;

	UPROPERTY()
	TObjectPtr<AActor> DrawActor;

	UPROPERTY()
	TArray<TObjectPtr<UProceduralMeshComponent>> Meshes;

	UPROPERTY()
	TMap<FString, TObjectPtr<UMaterialInterface>> Surfaces;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> Paint;

	UPROPERTY()
	TMap<FString, TObjectPtr<UStaticMesh>> Kit;

	UPROPERTY()
	TMap<TObjectPtr<UStaticMesh>, TObjectPtr<UInstancedStaticMeshComponent>> Props;

	const colony::Sim* BuiltSim = nullptr;
	int32 BuiltGeneration = -1;
	uint64 Signature = ~0ULL;
	FVector BuiltOrigin = FVector::ZeroVector;
	int32 ToolFrames = 0;
	int32 SegmentsDrawn = 0;
	int32 JunctionsDrawn = 0;
	int32 HolesCut = 0;
	int32 Rebuilds = 0;
	int32 PropsPlaced = 0;
	int32 Triangles = 0;

	ERoadToolMode Mode = ERoadToolMode::Draw;
	FString Kind = TEXT("Street");
	FString Surface;
	FString Pavement;
	bool bNoPavement = false;
	TArray<FVector2D> Points;

	TWeakObjectPtr<USimSubsystem> Bridge;
};
