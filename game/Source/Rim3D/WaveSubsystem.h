#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "WaveDress.h"

#include "ColonySim/Entity.h"
#include "ColonySim/WaveWater.h"

#include "UObject/StrongObjectPtr.h"

#include <cstdint>
#include <vector>

#include "WaveSubsystem.generated.h"

class AActor;
class UDecalComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
class USimSubsystem;
class UTexture2D;
namespace colony { struct Event; struct Wave; }

/** What it drew (smoke test `spells`). */
struct FWaveStats
{
	int32 Risen = 0;
	int32 WaterFrames = 0;  // frames x waves on the screen
	int32 MostDrops = 0;
	int32 Slams = 0;        // walls it struck hard
	int32 WetGrounds = 0;   // squares of ground that are wet now
	float Highest = 0.0f;   // metres of water anywhere
	float WorstMs = 0.0f;
};

/**
 * A crushing wave, drawn (docs/design/abilities.md "Crushing wave"). The sim works out the water itself, half a metre to a cell
 * (colony::WaveSystem); this gives it a surface: one mesh for all of it whose dots the graphics card lifts to where the water stands
 * (WaveLook.ush), with the engine's own water shading, the mist off the crest and where it strikes something, drops that fly, the
 * ground it leaves wet, and its roar. What it carries along is drawn by whoever draws it anyway; the boards of a wall it broke are
 * UCycloneSubsystem's, wet bodies UWetnessSubsystem's.
 *
 * It stands between the sim's last two steps like everything else, and stands still when that does. What it costs is the same however
 * big the wave is: one mesh, two pictures of 72 by 72 dots.
 *
 * Console: Wave.Drops, Wave.Steps.
 */
UCLASS()
class RIM3D_API UWaveSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Its materials are there. */
	bool IsReady();
	const FWaveStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** One wave from the first bulge to the last puddle. */
	struct FLook
	{
		uint32 Id = 0;
		float Seed = 0.3f;
		float Age = 0.0f;        // seconds, between the sim's steps
		float High = 3.0f;       // metres, as its numbers say
		float Speed = 11.0f;
		float Base = 0.0f;       // metres above the sea: where its mesh lies
		bool bSeen = false;
		int32 Painted = -1;      // the step the pictures below are of
		WaveDress::FPictures Was, Now, Shown;
		WaveDress::FDrops Drops;
		FVector2f Corner = FVector2f::ZeroVector;
		FVector Crest = FVector::ZeroVector;  // world: where most of it stands
		float Force = 0.0f;      // 0 to 1: how loud it is
		float Runs = 0.0f;       // 0 to 1: how much shallow water still runs
		TWeakObjectPtr<UStaticMeshComponent> Mesh;
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
		TWeakObjectPtr<UStaticMeshComponent> Spray;
		TWeakObjectPtr<UMaterialInstanceDynamic> SprayMaterial;
		TStrongObjectPtr<UTexture2D> Water, Air;
	};
	/** A square of ground that a wave wetted. */
	struct FWet
	{
		FIntVector Corner = FIntVector::ZeroValue;  // cells, and the storey
		TWeakObjectPtr<UDecalComponent> Decal;
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
		TStrongObjectPtr<UTexture2D> Picture;
	};

	void OnSimEvent(const colony::Event& Event);
	bool EnsureScene();
	void Forget();
	static void Drop(FLook& Look);
	UStaticMeshComponent* NewMesh(UStaticMesh* Shape, UMaterialInterface* Material);
	void Follow(const USimSubsystem& Source, float Delta);
	void Draw(const USimSubsystem& Source, FLook& Look);
	void DrawDrops(const USimSubsystem& Source);
	void DrawWet(const USimSubsystem& Source, float DeltaTime);
	void Hear(const FLook& Look, const FVector& Eye, float DeltaTime);

	TWeakObjectPtr<USimSubsystem> Bridge;
	FDelegateHandle EventHandle;
	TArray<FLook> Looks;
	TArray<FWet> Wets;
	TArray<FTransform> DropPlaces;
	FWaveStats Stats;
	int32 BuiltGeneration = -1;
	uint64 WetChanges = 0;
	float WetIn = 0.0f;
	float ShakeIn = 0.0f;
	float SplashIn = 0.0f;
	bool bArtTried = false;

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> Cube;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> Sphere;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> Sheet;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> WaterMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> SprayLook;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> DropMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> WetMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> DropMesh;
};
