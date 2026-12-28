#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Defs.h"
#include "ColonySim/WallKit.h"

#include "IsmDiff.h"

#include "WallKitSubsystem.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class UStaticMesh;
class USimSubsystem;

/** How many kit walls and pieces are drawn (smoke test `walls`). */
struct FWallKitStats
{
	int32 Kits = 0;        // kits whose meshes are on this PC
	int32 Walls = 0;       // walls drawn from a kit
	int32 Pieces = 0;      // pieces placed
	int32 Hidden = 0;      // pieces UWallHoleSubsystem draws broken instead
	int32 Components = 0;
	int64 Rebuilds = 0;    // chunks rebuilt since the start
	int32 Proxies = 0;     // plain boxes bounced light sees instead of the pieces
	int64 Relaid = 0;      // walls laid (again) since the start, and the pieces that put in and took out
	int64 PiecesAdded = 0;
	int64 PiecesRemoved = 0;
	double LastMs = 0.0;   // the last change's time on the game thread, and the slowest since the start
	double SlowestMs = 0.0;
};

/**
 * Photoreal wall kits (sneed 2026-12-14, docs/design/wall-kits.md). A finished wall whose def and stuff have a kit
 * (assets/wall_kits.json) is drawn here, piece by piece: every block, plank, log, stud, steel sheet and frame member is
 * one instance of a modelled piece (Neon made the wood and stone kits, Codex Astra 6.3 the steel one), laid by
 * ColonySim/WallKit.h so courses, joints and sheets line up along whole runs, corners interlock and free ends are toothed.
 * UBuildingSubsystem works out which walls these are and what is beside each (GetKitWalls); it still draws a kit wall's
 * window frame and glass. A kit whose meshes aren't imported on this PC is not used (those walls are drawn as before).
 *
 * Holes: UWallHoleSubsystem cuts a struck kit wall's own pieces (GetPieces) and draws the broken ones itself; the ones it
 * draws are hidden here (SetHidden). Console: WallKits.Enable (0: every wall drawn the old way),
 * WallKits.LightProxies.
 *
 * Big bases (docs/design/big-bases.md): a change lays again only the walls in line with it and changes only their pieces;
 * bounced light and reflections see each run of wall as one plain box.
 */
UCLASS()
class RIM3D_API UWallKitSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** WallKits.Enable. */
	static bool IsOn();
	/** The kit a finished wall of `Def` made of `Stuff` is laid with, or -1 (none, or its meshes are not on this PC). */
	int32 KitFor(colony::DefId Def, colony::DefId Stuff);
	const colony::wallkit::Spec* GetSpec(int32 Kit) const { return Kits.IsValidIndex(Kit) ? &Kits[Kit].Spec : nullptr; }
	FString GetKitName(int32 Kit) const { return Kits.IsValidIndex(Kit) ? Kits[Kit].Name : FString(); }
	/** A kit's sound cue for an event in its "sounds" (bullet, ricochet, pierce, blunt, blade, tear, collapse, creak), or empty. */
	FString GetSound(int32 Kit, const FString& Event) const;
	/** The dust its holes throw (EImpactDust name: Stone, Wood, Metal), empty for the stuff's own. */
	FString GetHoleDust(int32 Kit) const { return Kits.IsValidIndex(Kit) ? Kits[Kit].HoleDust : FString(); }

	/** A kit wall's pieces as laid now (by entt id), in its own frame (metres); null if it isn't one. */
	const TArray<colony::wallkit::Piece>* GetPieces(uint32 Id) const;
	int32 GetKitOf(uint32 Id) const;
	/** Pieces of a wall UWallHoleSubsystem draws broken itself (indices into GetPieces), hidden here; empty shows them all. */
	void SetHidden(uint32 Id, const TArray<int32>& Pieces);

	const FWallKitStats& GetStats() const { return Stats; }
	/** Everything drawn here, for whoever bends it for a while (FGravityFlex). */
	void GatherHeld(TArray<FIsmDiff::FHeld>& Out) const
	{
		for (const TPair<int32, FChunkDraw>& Chunk : Chunks)
		{
			for (const TPair<UStaticMesh*, FPieces>& Pair : Chunk.Value.Pieces)
			{
				Out.Add({Pair.Value.Component, &Pair.Value.Diff});
			}
		}
	}
	/** Pieces really in the drawn components (smoke test `bigbase`: nothing left behind, nothing lost). */
	int32 CountDrawn() const;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FKit
	{
		FString Name;
		colony::wallkit::Spec Spec;
		/** Per kind, its variants' meshes (A, B, ...). */
		TArray<TArray<UStaticMesh*>> Meshes;
		TMap<FString, FString> Sounds;
		FString HoleDust;
		bool bReady = false;
	};
	struct FLaid
	{
		int32 Kit = -1;
		int32 Level = 0;
		int32 Chunk = -1;
		int32 X = 0;
		int32 Y = 0;
		colony::wallkit::Cell Cell;
		colony::wallkit::CellSides Sides;
		colony::DefId Stuff;
		bool bWhole = true;        // finished: a wall being built has no light stand-in
		uint64 WallSignature = 0;  // UBuildingSubsystem::FKitWall::Signature it was laid from
		FTransform World;
		TArray<colony::wallkit::Piece> Pieces;
		uint64 Signature = 0;
	};
	struct FPieces
	{
		UInstancedStaticMeshComponent* Component = nullptr;
		FIsmDiff Diff;
	};
	struct FChunkDraw
	{
		TMap<UStaticMesh*, FPieces> Pieces;
		/** By stuff (def id): the plain boxes bounced light and reflections see (WallKits.LightProxies). */
		TMap<uint32, FPieces> Proxies;
	};

	void LoadKits();
	void Relay();
	void RebuildChunk(int32 ChunkKey);
	void RebuildProxies(int32 ChunkKey, FChunkDraw& Chunk);
	void DropChunk(int32 ChunkKey);
	UInstancedStaticMeshComponent* MakePieces(UStaticMesh* Mesh);
	void Clear();

	TWeakObjectPtr<USimSubsystem> Bridge;
	UPROPERTY()
	TObjectPtr<AActor> Holder;
	/** Every mesh the kits use, kept loaded. */
	UPROPERTY()
	TArray<TObjectPtr<UStaticMesh>> KeepMeshes;
	TArray<FKit> Kits;
	TMap<FString, int32> KitByName;
	/** "Def|Stuff" names to kit, and the same by def ids once the sim's defs are known. */
	TMap<FString, int32> UseByName;
	TMap<uint64, int32> UseById;
	const void* UseFor = nullptr;
	TMap<uint32, FLaid> Laid;
	TMap<uint32, TArray<int32>> Hidden;
	TMap<int32, FChunkDraw> Chunks;
	/** The walls of each chunk, the wall in each cell (WallKitCellKey), and the chunks to redraw. */
	TMap<int32, TSet<uint32>> ChunkWalls;
	TMap<uint64, uint32> ByCell;
	TSet<int32> DirtyChunks;
	UPROPERTY()
	TObjectPtr<UStaticMesh> ProxyBox;
	FTransform LaidWorld = FTransform::Identity;
	bool bProxiesDrawn = true;
	uint64 BuiltSignature = 0;
	bool bLoaded = false;
	int32 ShownTop = -1;
	int32 ShownLow = -1;
	/** Walls off to look inside (UBuildingSubsystem::IsCut), by entt id. */
	TSet<uint32> Cut;
	uint32 CutSerial = 0;
	FWallKitStats Stats;
};
