#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Blizzard.h"
#include "ColonySim/Entity.h"

#include "UObject/StrongObjectPtr.h"

#include <vector>

#include "BlizzardSubsystem.generated.h"

class AActor;
class UDecalComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USkeletalMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;
class USimSubsystem;
class UTexture2D;
namespace colony { struct Event; }

/** What it drew (smoke test `spells`). */
struct FBlizzardStats
{
	int32 Opened = 0;
	int32 GatherFrames = 0;  // frames x clouds that still drew together
	int32 StormFrames = 0;   // frames x storms on the screen
	int32 MostHail = 0;      // splinters drawn at once
	int32 BracedFrames = 0;  // frames x bodies bent into it
	float MostRime = 0.0f;   // the whitest anybody got, 0 to 1
	float WorstMs = 0.0f;
};

/**
 * A blizzard, drawn (docs/design/abilities.md "Blizzard"). The sim decides where it blows, whom it slows and hurts and how long
 * (colony::BlizzardSystem); this shows it: the black cloud that draws together while it is called, the snow that howls round under it
 * (BlizzardLook.ush, marched through in 3D), the hail that strikes and skips (BlizzardIce.h), the rime that spreads over the ground and
 * whatever stands there and thaws again, the cloud's shadow, how bodies bend into the wind, the noise and the ground that shakes.
 * The rime on bodies is UGrimeSubsystem's, which asks GetRime. Plants, hair, cloth and smoke bend by UWindSubsystem.
 *
 * Everything is worked out from the sim's own time, so it stands still when that does. What it costs is bounded: two storms are drawn in
 * full, any more with half the steps and without hail.
 *
 * Console: Blizzard.Steps, Blizzard.Hail.
 */
UCLASS()
class RIM3D_API UBlizzardSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Its materials are there. */
	bool IsReady();
	/** How white with rime somebody is, 0 to 1. */
	float GetRime(colony::Entity Thing) const;
	/**
	 * The cells some cold gets to (walls keep it out of the next room) as the picture `Open` of M_BlizzardGround and M_BlizzardLook: `Half`
	 * cells each way round X, Y (the sim's metres). Into `Reuse` if that fits. Null: those are not its cells.
	 */
	static UTexture2D* PaintOpen(const std::vector<uint8_t>& Cells, int32 Half, float Radius, float X, float Y, UTexture2D* Reuse, FLinearColor& OutOpenAt);
	const FBlizzardStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** One storm from the first wisp of its cloud to the last of its rime. */
	struct FLook
	{
		colony::Blizzard Storm;      // as the sim had it last; its id is 0 while it is only being called
		uint32 Caster = 0;
		FVector At = FVector::ZeroVector;  // world: its middle on the floor
		float Seed = 0.3f;
		float Clock = 0.0f;          // seconds since its cloud began, as the cloud and the snow turn by
		float Gather = 0.0f;
		float Strong = 0.0f;
		float Rime = 0.0f;
		float Age = 0.0f;            // seconds since it broke
		bool bSeen = false;
		TWeakObjectPtr<UStaticMeshComponent> Mesh;
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
		TWeakObjectPtr<UDecalComponent> Ground;
		TWeakObjectPtr<UMaterialInstanceDynamic> GroundMaterial;
		TWeakObjectPtr<UStaticMeshComponent> Shade[5];
		TStrongObjectPtr<UTexture2D> Open;  // which cells the wind gets to
		std::vector<uint8_t> OpenCells;     // as that picture has them
	};
	/** An animal with rime on it. */
	struct FIcedAnimal
	{
		TWeakObjectPtr<USkeletalMeshComponent> Mesh;
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
	};

	void OnSimEvent(const colony::Event& Event);
	bool EnsureScene();
	void Forget();
	static void Drop(FLook& Look);
	void Gather(const USimSubsystem& Source, float Delta);
	void Follow(const USimSubsystem& Source);
	void Draw(const USimSubsystem& Source, FLook& Look, bool bFull);
	void DrawGround(FLook& Look);
	void DrawShade(FLook& Look, const FVector& ToSun);
	void ShowOpen(FLook& Look);
	void DrawHail(const USimSubsystem& Source, const TArray<FLook*>& Near);
	void Brace(const USimSubsystem& Source);
	void IceAnimals(const USimSubsystem& Source);
	void Hear(const FLook& Look, const FVector& Eye, float DeltaTime);

	TWeakObjectPtr<USimSubsystem> Bridge;
	FDelegateHandle EventHandle;
	TArray<FLook> Looks;
	TMap<uint32, FIcedAnimal> Animals;
	TArray<TArray<FTransform>> HailPlaces;
	FBlizzardStats Stats;
	int32 BuiltGeneration = -1;
	float ShakeIn = 0.0f;
	bool bArtTried = false;

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> Cube;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> Sphere;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> StormMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> RimeMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> BitMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> BodyMaterial;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> HailMeshes;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMesh>> HailShapes;
};
