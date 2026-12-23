#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Physics/Experimental/ChaosEventType.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include "WreckSubsystem.generated.h"

class AActor;
class UGeometryCollection;
class UGeometryCollectionComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USimSubsystem;
class UStaticMesh;
class UStaticMeshComponent;
namespace colony { struct Event; }

/**
 * Buildings that come down (docs/design/destruction.md), all cosmetic: when the sim wrecks a building (BuildingWrecked:
 * shot, blown up or battered to pieces) the building does not just vanish. It falls apart into broken pieces of its own
 * stuff (wood, stone blocks, steel; the stuff's real surface material, so a granite wall breaks into granite) that
 * tumble down from where it stood, under Chaos physics, with a cloud of dust rising as it goes. Once they settle the
 * pieces stay where they lie as the rubble, for as long as the sim keeps its Rubble filth in those cells: a colonist who
 * cleans the rubble away takes the pieces with it.
 *
 * Realistic breaking (docs/design/breakage.md): a building with a pre-broken model (art step breakables: its own model
 * split offline into its real parts, each part cracked the way its material cracks, with real inside materials on the
 * cracks) comes apart as that model under Chaos: the joints go first (legs off a chair), then parts close enough to the
 * blast crack by how strong their material is (wood splinters, stone shells, metal only bends unless right by it). Each
 * break throws dust in the part's own colour, sparks off metal, arcs off electronics. Walls and other buildings drawn
 * from their stuff break as a stuff kit (stone blocks, planks and studs, steel sheet) in the stuff's own surface.
 * Buildings without one still fall apart into the old cubes of their stuff.
 *
 * Bigger and taller buildings make more pieces (a wall about 18 a cell). At most Wreck.MaxPieces lie about; the oldest
 * wreck is cleared first. Console: Wreck.Enabled, Wreck.MaxPieces, Wreck.Breakable.
 */
UCLASS()
class RIM3D_API UWreckSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** The inside material a broken piece of this stuff shows (breakage.md); `FallbackCategory` for no stuff. Null if not made yet. */
	UMaterialInterface* GetInsideMaterial(colony::DefId Stuff, const FString& FallbackCategory) { return InsideFor(Stuff, FallbackCategory); }
	virtual void Initialize(FSubsystemCollectionBase& InCollection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Breaks a building of this def and stuff apart at a map point (metres, the ground's height), as a BuildingWrecked does. */
	void Wreck(colony::DefId Def, colony::DefId Stuff, float MapX, float MapY, float GroundM, int32 SizeX, int32 SizeY, int32 Level,
		colony::Entity Thing = colony::kNoEntity, colony::CellPos Footprint = colony::CellPos{}, float Yaw = 0.0f);

	// For the smoke test.
	int32 GetWrecks() const { return Wrecks.Num(); }
	int32 GetWrecksMade() const { return WrecksMade; }
	int32 GetPiecesAlive() const;
	int32 GetPiecesSettled() const { return PiecesSettled; }
	int32 GetPiecesCleared() const { return PiecesCleared; }
	/** Wrecks that broke as a pre-broken model or kit, and the dust, sparks and arcs their breaks threw. */
	int32 GetBreakWrecksMade() const { return BreakWrecksMade; }
	/** Wrecks that broke into the chunks their own model came with (visual.chunkMeshes). */
	int32 GetChunkWrecksMade() const { return ChunkWrecksMade; }
	int32 GetBreakFxPlayed() const { return BreakFxPlayed; }
	int32 GetBreaksSeen() const { return BreaksSeen; }

	/** The pre-broken asset a building of this def and stuff breaks as (its own model's, else its stuff's kit for kit
	 *  defs), null for none; `OutKitScale` how much to stretch a kit to the building (zero for a model). */
	UGeometryCollection* FindBreakable(colony::DefId Def, colony::DefId Stuff, FVector& OutKitScale);
	/** Takes every wreck away at once (the smoke test, between rows). */
	void ClearForTest() { Teardown(); }
	/** A blast for the wrecks that follow it (sim Explosion events note theirs; the smoke test its own). */
	void NoteBlast(const FVector& CentreCm, float RadiusM);

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** What one bone of a pre-broken asset is (from its name, P03_C01|wood|8c5c33: part 3, cell 1, wood, that colour). */
	struct FBreakBone
	{
		int32 Class = 0;
		FLinearColor Colour = FLinearColor::Gray;
		bool bPart = false;       // a part's cluster (its cells under it)
		bool bLeaf = false;
		FVector CentreCm = FVector::ZeroVector;  // in the model
	};
	struct FBreakAsset
	{
		TArray<FBreakBone> Bones;
		int32 Root = INDEX_NONE;
		int32 Leaves = 0;
		int32 MainClass = 0;
	};
	struct FBreakClass
	{
		FString Name;
		float Strength = 1.0f;
		uint8 Dust = 0;     // EImpactDust
		FString Fx;         // splinters, grit, sparks, arcs, shards, fluff
	};

	struct FWreck
	{
		TArray<TWeakObjectPtr<UStaticMeshComponent>> Pieces;
		// Pre-broken: the breaking model, its asset's bones, and where it is in its breaking.
		TWeakObjectPtr<UGeometryCollectionComponent> Broken;
		const FBreakAsset* Asset = nullptr;
		int32 Stage = 0;
		TArray<TPair<int32, float>> LateCracks;  // parts that crack a moment later (a hard landing), at this age
		FVector BlastCm = FVector::ZeroVector;
		float BlastPower = 0.0f;
		float BlastReachCm = 0.0f;
		float PushCmPerS = 0.0f;
		int32 FxLeft = 0;
		int32 FxThisFrame = 0;
		// A building made of a stuff (a wooden or steel table): its frame breaks as that stuff, whatever the model's look.
		int32 StuffClass = INDEX_NONE;
		TWeakObjectPtr<UStaticMeshComponent> Floor;
		/** The footprint's cells (index on the ground), to see whether the sim still has rubble there. */
		TArray<int32> Cells;
		int32 Level = 0;
		float Age = 0.0f;
		bool bSettled = false;
	};

	void OnSimEvent(const colony::Event& Event);
	/** Breaks the building as its pre-broken model; false if it has none (the caller drops the old cubes). */
	bool WreckBreakable(FWreck& Ruin, colony::DefId Def, colony::DefId Stuff, colony::Entity Thing, colony::CellPos Origin, const FVector& CentreCm, int32 SizeX, int32 SizeY);
	void StepBreaking(FWreck& Ruin);
	void LoadRules();
	const FBreakAsset* AssetInfo(UGeometryCollection* Asset);
	UMaterialInterface* KitOuter(colony::DefId Stuff);
	/** The class a bone breaks as in this wreck (its stuff's for the frame classes). */
	int32 ClassIn(const FWreck& Ruin, int32 BoneClass) const;
	UMaterialInterface* InsideFor(colony::DefId Stuff, const FString& FallbackCategory);
	UFUNCTION()
	void OnPieceBreak(const FChaosBreakEvent& BreakEvent);
	void EnsureScene();
	void Teardown();
	/** A 10 cm cube of the stuff's surface (its plain colour without one), with a box to collide with; made once a stuff. */
	UStaticMesh* PieceMesh(colony::DefId Stuff);
	void ClearWreck(FWreck& Wreck);
	/** A building whose model comes broken already (visual.chunkMeshes, the vehicle workshop's: the model's own pieces
	 *  in its frame, at visual.chunkAt, visual.chunkMass kg): those pieces fall, not cubes. False if it has none. */
	bool WreckChunks(const colony::Def& Def, const FVector& Centre, float Yaw, FWreck& Ruin);
	/** The chunk meshes of a def, loaded once (nulls where one is missing). */
	const TArray<UStaticMesh*>& ChunksOf(const colony::Def& Def);
	void ClearCleanedRubble();

	TWeakObjectPtr<USimSubsystem> Bridge;
	FDelegateHandle EventHandle;
	UPROPERTY()
	TObjectPtr<AActor> Holder;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> SolidMaterial;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMesh>> KeepMeshes;
	TMap<int32, TObjectPtr<UStaticMesh>> MeshByStuff;
	TMap<uint32, TArray<UStaticMesh*>> ChunkMeshes;
	TArray<FWreck> Wrecks;
	FRandomStream Random{0x5752454Bu};
	int32 BuiltGeneration = -1;
	uint64 SeenFilthChanges = ~0ULL;
	int32 WrecksMade = 0;
	int32 PiecesSettled = 0;
	int32 PiecesCleared = 0;

	// Realistic breaking: assets/breakage.json, the assets met so far, the kits' stuff looks.
	bool bRulesLoaded = false;
	TArray<FBreakClass> Classes;
	TMap<FString, int32> ClassIndex;
	TMap<FString, FString> KitByCategory;
	TMap<FString, FVector> KitDefSize;
	TMap<FString, FString> KitDefCategory;
	TMap<FString, FVector> KitSize;
	TMap<FString, FString> StuffInside;
	TMap<FString, FString> CategoryInside;
	TMap<FString, FString> StuffCategoryClass;
	TSet<int32> FrameClasses;
	TSet<FString> FrameInsides;
	TMap<const UGeometryCollection*, TUniquePtr<FBreakAsset>> Assets;
	UPROPERTY()
	TArray<TObjectPtr<UGeometryCollection>> KeepAssets;
	UPROPERTY()
	TMap<int32, TObjectPtr<UMaterialInterface>> KitOuterByStuff;
	UPROPERTY()
	TMap<int32, TObjectPtr<UMaterialInterface>> InsideByStuff;
	TSet<FString> MissingBreakables;
	// The last blast, and the last hit on each building (where a wreck breaks from when no blast did it).
	FVector LastBlastCm = FVector::ZeroVector;
	float LastBlastRadiusM = 0.0f;
	double LastBlastAt = -100.0;
	TMap<uint32, TPair<FVector, double>> LastHitOn;
	int32 BreakWrecksMade = 0;
	int32 ChunkWrecksMade = 0;
	int32 BreakFxPlayed = 0;
	int32 BreaksSeen = 0;
};
