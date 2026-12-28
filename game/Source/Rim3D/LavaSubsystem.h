#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/LavaField.h"
#include "ColonySim/VolcanoFountain.h"

#include <vector>

#include "LavaSubsystem.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UProceduralMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;
class USimSubsystem;
namespace colony { struct Event; class Sim; }

/** What it drew (smoke test `volcano`). */
struct FLavaStats
{
	int32 Chunks = 0;        // blocks of lava drawn now
	int32 FarChunks = 0;     // of those, on another tile than the one looked at
	int32 Rebuilds = 0;      // blocks laid afresh so far
	int32 Triangles = 0;
	int32 PlumeFrames = 0;   // frames x columns of smoke and steam
	int32 MostClots = 0;     // melt in the air at once
	int32 BombFrames = 0;    // frames x bombs in the air
	int32 AshFrames = 0;     // frames in which ash fell
	int32 Lights = 0;        // lit now
	float WorstMs = 0.0f;
};

/**
 * The volcano and lava, drawn (docs/design/volcano.md). The sim decides where lava runs, how hot it is and what it burns; this shows
 * it: the flows (a mesh for each block of 16 m, shared corners, M_Lava), the column of smoke over the crater and the steam where lava
 * meets water, the fountain and the bombs, the light all that gives, ash falling, the rumble and the shaking. Lava on the tile next
 * door is drawn as well, so an eruption is seen from home. Things lava sets alight burn with the game's own fire.
 *
 * Console: Lava.Draw, Lava.Chunks, Lava.Steps, Lava.Ash.
 */
UCLASS()
class RIM3D_API ULavaSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Its materials are there. */
	bool IsReady();
	const FLavaStats& GetStats() const { return Stats; }
	/** Blocks whose newest state isn't drawn yet. */
	int32 GetWaiting() const { return Waiting; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** One map's lava, and where that map lies. */
	struct FSource
	{
		const colony::LavaField* Field = nullptr;
		const colony::Sim* Sim = nullptr;  // null: a field on land nobody has been to (VolcanoSystem::farField)
		FVector Origin = FVector::ZeroVector;
		int32 Tile = -1;
	};
	struct FChunk
	{
		TWeakObjectPtr<UProceduralMeshComponent> Mesh;
		uint64 Version = MAX_uint64;
		uint32 SeenFrame = 0;
		int32 Triangles = 0;
		FVector Hot = FVector::ZeroVector;  // the middle of what glows in it
		float Glow = 0.0f;                  // how much light it gives
		TArray<int32> Shape;                // its triangles, to change only the corners while they stay the same
	};
	/** A column of smoke or steam. */
	struct FPlume
	{
		TWeakObjectPtr<UStaticMeshComponent> Mesh;
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
		float Clock = 0.0f;
	};
	struct FSteam
	{
		FVector At = FVector::ZeroVector;
		float Left = 0.0f;  // seconds
		float Strong = 0.0f;
	};
	struct FLamp
	{
		TWeakObjectPtr<UPointLightComponent> Light;
		uint64 Key = 0;  // the block it stands over
		FVector At = FVector::ZeroVector;
		float Candelas = 0.0f;
	};

	void OnSimEvent(const colony::Event& Event);
	bool EnsureScene();
	void Forget();
	void FindSources(const USimSubsystem& Source, TArray<FSource>& Out) const;
	void DrawLava(const USimSubsystem& Source, const TArray<FSource>& Fields, const FVector& Eye);
	void BuildChunk(const FSource& From, const colony::LavaField::Chunk& Lava, FChunk& Chunk, bool bNear);
	void DrawPlume(FPlume& Plume, const FVector& Foot, float Scale, float Vent, float Power, float Smoke, float Fire, float Ash, float Seed, float Steps, float Delta);
	void DrawClots(const USimSubsystem& Source, float Delta);
	void DrawAsh(const USimSubsystem& Source, const FVector& Eye, float Delta);
	void DrawLights(const FVector& Eye, float Delta);
	void Hear(const USimSubsystem& Source, const FVector& Eye, float DeltaTime);
	UInstancedStaticMeshComponent* NewClots() const;
	/** The lava's surface over a place of the map looked at, or the ground's. */
	float SurfaceAt(const colony::Sim& Sim, float X, float Y) const;

	TWeakObjectPtr<USimSubsystem> Bridge;
	FDelegateHandle EventHandle;
	TMap<uint64, FChunk> Chunks;
	FPlume Column;
	TArray<FPlume> SteamPlumes;
	TArray<FPlume> HolePlumes;  // over the holes that always steam, the nearest
	TArray<FSteam> Steams;
	TArray<FLamp> Lamps;
	std::vector<colony::fountain::Clot> Made;
	TArray<FTransform> Places;
	TArray<float> PlaceData;
	FLavaStats Stats;
	FRandomStream Random{4177};
	FVector2D Wind = FVector2D(4.0, 0.0);  // metres a second, eased: a column doesn't swing round in a moment
	float Clock = 0.0f;                    // seconds of the game while it is drawn
	float Flash = 0.0f;                    // a bolt inside the column
	float FlashIn = 4.0f;
	float ShakeIn = 0.0f;
	float AshFall = 0.0f;                  // 0..1, eased
	uint32 Frame = 0;
	int32 Waiting = 0;
	int32 BuiltLand = -1;
	bool bWindKnown = false;
	bool bArtTried = false;

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> Cube;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> Ball;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> LavaBase;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> PlumeBase;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> ClotBase;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> LavaMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> Clots;
	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> Flakes;
};
