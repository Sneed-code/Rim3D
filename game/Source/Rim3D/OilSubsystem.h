#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "OilSubsystem.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UProceduralMeshComponent;
class USimSubsystem;
class UStaticMesh;
namespace colony { class Map; class Sim; struct OilLeak; struct Snapshot; struct TarPatch; }

/** A flame the oil works feed (world cm): UFireSubsystem burns it with all the others. */
struct FOilFlame
{
	FVector Position = FVector::ZeroVector;
	float Size = 0.5f;      // 0 to 1.75, as a burning cell's
	float Scale = 1.0f;
	float SpreadCm = 30.0f;
	bool bSmoke = true;
};

/** What the oil subsystem draws now (smoke test `oil`). */
struct FOilStats
{
	int32 Pipes = 0;         // pipe buildings drawn
	int32 Pieces = 0;        // pipe pieces they are made of
	int32 MissingMeshes = 0; // pieces the codex-art step hasn't made
	int32 Patches = 0;       // tar pools
	int32 Bubbles = 0;
	int32 Leaks = 0;         // pouring now
	int32 Drops = 0;
	int32 Puffs = 0;
	int32 Sounds = 0;
};

/**
 * Pipes, tar and what pours out of a pipe (docs/design/oil.md). All cosmetic; the sim decides everything.
 * - Built pipes: the one steel kit (OI_P_*, tools/oil/pipes.py) put together from what joins what (ThingView::pipeArms and
 *   pipeSpan), leaning with the ground so that neighbours always meet. Plans and frames are drawn by UBuildingSubsystem
 *   (visual.builtBy), which also moves the pump jacks.
 * - Valve wheels, which turn when a valve opens or shuts.
 * - Tar pools: a wet black pool with a crusted rim in the sim's own outline (colony::tarEdge), gas bubbles rising in it.
 * - Leaks and open ends: jets of drops and spray, puffs of gas. Water lands in the sim's flood, oil in the sim's filth.
 * - The flames of burning leaks and of the refinery's flare are handed to UFireSubsystem; vapour off the hot stacks is drawn here.
 * `Oil.Enable 0` hides it all.
 */
UCLASS()
class RIM3D_API UOilSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	const FOilStats& GetStats() const { return Stats; }
	const TArray<FOilFlame>& GetFlames() const { return Flames; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** A built pipe, as last seen. */
	struct FPipe
	{
		uint32 Id = 0;
		uint8 Role = 0;      // colony::OilRole
		uint8 Rotation = 0;  // colony::Rot4
		uint8 Arms = 0;
		uint8 Span = 0;
		bool bShut = false;
		int32 X = 0;
		int32 Y = 0;
		int32 Level = 0;
	};
	/** A machine that sounds, steams or flares. */
	struct FMachine
	{
		uint32 Id = 0;
		uint8 Role = 0;
		uint8 Rotation = 0;
		float Flow = 0.0f;
		float Flare = 0.0f;
		FVector At = FVector::ZeroVector;  // map cm
		float Due = 0.0f;                  // puffs owed
	};
	struct FWheel
	{
		uint32 Id = 0;
		FTransform Rest;
		float Turn = 0.0f;  // degrees
	};
	struct FDrop
	{
		FVector Position;
		FVector Velocity;
		FLinearColor Color;
		float Radius = 1.0f;
		float FloorZ = 0.0f;
		float Age = 0.0f;
		float Life = 2.0f;
	};
	struct FPuff
	{
		FVector Position;
		FVector Velocity;
		FLinearColor Color;
		float Radius = 10.0f;
		float Grow = 3.0f;
		float Opacity = 0.3f;
		float Age = 0.0f;
		float Life = 1.0f;
	};
	struct FBubble
	{
		FVector At;
		float Period = 5.0f;
		float Phase = 0.0f;
		float Size = 1.0f;
	};

	void Reset();
	bool Begin();
	void Scan(const colony::Snapshot& Current);
	void BuildPipes(const colony::Map& Map);
	void BuildTar(const colony::Snapshot& Current);
	void BuildPool(const colony::Map& Map, const colony::TarPatch& Patch, int32 Index);
	void Piece(const TCHAR* Name, const FTransform& At);
	void Pour(const colony::Map& Map, const colony::Snapshot& Current, float Delta, const FVector& Camera);
	void Vapour(float Delta, const FVector& Camera);
	void MoveBits(float Delta);
	void DrawBits(const FVector& Camera);
	void TurnWheels(float Delta);
	void MoveBubbles(const FVector& Camera);
	void HoldSounds(const colony::Snapshot& Current, const FVector& Camera);
	UInstancedStaticMeshComponent* NewInstances(UStaticMesh* Mesh, UMaterialInterface* Material, int32 CustomFloats, bool bShadow);
	UStaticMesh* PieceMesh(const FString& Name);

	TWeakObjectPtr<USimSubsystem> Bridge;
	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder = nullptr;
	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UInstancedStaticMeshComponent>> Pieces;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UProceduralMeshComponent>> Pools;
	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> DropInstances = nullptr;
	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> PuffInstances = nullptr;

	const colony::Sim* BuiltSim = nullptr;
	int32 BuiltGeneration = -1;
	FVector BuiltOrigin = FVector::ZeroVector;
	/** colony::OilRole of every def, by DefId::value. */
	TArray<uint8> Roles;
	TSet<FString> Missing;
	TArray<FPipe> Pipes;
	TMap<FIntVector, int32> PipeAt;
	TArray<FMachine> Machines;
	uint64 PipeSignature = 0;
	float ScanWait = 0.0f;
	/** What BuildPipes gathers before it is handed to the components. */
	TMap<FString, TArray<FTransform>> Laid;
	TArray<FWheel> Wheels;
	TMap<uint32, float> WheelTurns;
	uint64 TarSignature = 0;
	TArray<FBubble> Bubbles;
	bool bBubblesNear = false;
	float Clock = 0.0f;  // seconds, standing still while the game is paused
	TMap<int64, float> Owed;
	TArray<FDrop> Drops;
	TArray<FPuff> Puffs;
	TArray<FOilFlame> Flames;
	FRandomStream Random{7919};
	FOilStats Stats;
};
