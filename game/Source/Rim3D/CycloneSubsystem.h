#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/CycloneDebris.h"
#include "ColonySim/CycloneWind.h"
#include "ColonySim/Defs.h"
#include "ColonySim/GravityWell.h"

#include <vector>

#include "CycloneSubsystem.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
class UVolumeTexture;
class USimSubsystem;
namespace colony { struct Event; }

/** What it drew (smoke test `cyclone`). */
struct FCycloneStats
{
	int32 StormFrames = 0;   // frames x storms drawn
	int32 PiecesThrown = 0;  // boards, sheets and stones that came off buildings
	int32 LitterThrown = 0;  // twigs and scraps off the ground
	int32 MostPieces = 0;    // in the air or lying, at once
	int32 RoofCells = 0;     // roof squares that blew off
	int32 Walls = 0;         // buildings the wind broke
	float WorstMs = 0.0f;
};

/**
 * Twisters and cyclones, drawn (docs/design/cyclone.md). The sim decides where they are and what they break; this shows it: the funnel, the
 * dirt round its foot and the rain wall of a big storm (CycloneLook.ush, marched through in 3D), what comes off roofs and walls and is
 * carried round (ColonySim/CycloneDebris.h, by the same wind the sim breaks houses with), the roar, and the ground shaking near by.
 * Plants, smoke, cloth and hair bend by UWindSubsystem, which asks the same wind; loose things are pushed by ULooseSubsystem.
 *
 * What a singularity tears off flies by the same pieces (UGravitySubsystem has the rest of it).
 *
 * Console: Cyclone.Steps, Cyclone.Pieces, Cyclone.Litter.
 */
UCLASS()
class RIM3D_API UCycloneSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Its material is there. */
	bool IsReady();
	const FCycloneStats& GetStats() const { return Stats; }
	int32 GetPieces() const { return static_cast<int32>(Debris.pieces().size()); }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FLook
	{
		TWeakObjectPtr<UStaticMeshComponent> Mesh;
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
		colony::CycloneStorm Storm;
		FVector2f At = FVector2f::ZeroVector;  // metres, eased between the sim's steps
		float Strength = 0.0f;
		float Clock = 0.0f;                    // seconds it has been drawn
		bool bSeen = false;
	};
	/** Pieces of one material are one draw. */
	struct FHeap
	{
		TWeakObjectPtr<UInstancedStaticMeshComponent> Mesh;
		TArray<FTransform> Places;
	};

	void OnSimEvent(const colony::Event& Event);
	bool EnsureScene();
	void Forget();
	void DrawStorm(const USimSubsystem& Source, FLook& Look, float Delta);
	void DrawPieces(const USimSubsystem& Source, float Delta);
	/** Grit, twigs and leaves off the ground round a singularity. */
	void ThrowGrit(const USimSubsystem& Source, const colony::GravityWell& Well, float Delta);
	void ThrowLitter(const USimSubsystem& Source, const colony::CycloneStorm& Storm, float Delta);
	void Throw(const FVector3f& At, const FVector3f& Half, float Density, uint16 Heap);
	uint16 HeapOf(colony::DefId Stuff, const TCHAR* Category);
	void Hear(const USimSubsystem& Source, uint32 Id, const FLook& Look, const FVector& Eye) const;

	TWeakObjectPtr<USimSubsystem> Bridge;
	FDelegateHandle EventHandle;
	TMap<uint32, FLook> Looks;
	std::vector<colony::CycloneStorm> Blowing;  // as drawn this frame
	/** While a meteor's breakage is thrown: metres a second up and outwards. */
	float ThrownUp = 0.0f;
	FVector2f ThrownOut = FVector2f::ZeroVector;
	std::vector<colony::GravityWell> Pulling;   // singularities now: what comes off falls into them
	colony::CycloneDebris Debris{400};
	TArray<FHeap> Heaps;
	TMap<int32, uint16> HeapByStuff;
	FCycloneStats Stats;
	FRandomStream Random{5113};
	float LitterOwed = 0.0f;
	float GritOwed = 0.0f;
	float ShakeIn = 0.0f;
	int32 BuiltGeneration = -1;
	bool bArtTried = false;

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> Cube;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> StormMaterial;
};
