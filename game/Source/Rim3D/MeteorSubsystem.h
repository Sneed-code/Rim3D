#pragma once

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/MeteorFall.h"
#include "ColonySim/MeteorGround.h"

#include "MeteorSubsystem.generated.h"

class AActor;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UProceduralMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;
class USimSubsystem;
namespace colony { struct Event; }

/** What it drew (smoke test `spells`). */
struct FMeteorStats
{
	int32 FallFrames = 0;   // frames x rocks drawn on their way
	int32 TrailFrames = 0;  // frames x smoke trails
	int32 EarthFrames = 0;  // frames x earth in the air
	int32 PallFrames = 0;   // frames x dark smoke over a hollow
	int32 MostLumps = 0;
	int32 Punches = 0;
	int32 Struck = 0;
	int32 Skins = 0;        // pieces of broken ground laid
	int32 SkinTriangles = 0;  // of the largest
	float WorstMs = 0.0f;
};

/**
 * Meteors, drawn (docs/design/abilities.md "Meteor"). The sim decides where they come down and what they break; this shows the rock with its
 * cracks aglow, the fire and the rope of smoke it leaves in the sky and the earth it throws up (MeteorLook.ush), its light on everything
 * under it, the burning lumps that come off it and the hot stones in the hollow, and it has the roar, the shaking and the crackling after.
 * The ball of fire when it bursts is the Explosion's own (live gas, UBlastFxSubsystem); what burns on is the fire's.
 *
 * Console: Meteor.Steps, Meteor.Lumps.
 */
UCLASS()
class RIM3D_API UMeteorSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Its materials and stones are there. */
	bool IsReady();
	const FMeteorStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FBox3
	{
		TWeakObjectPtr<UStaticMeshComponent> Mesh;
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
	};
	struct FLump
	{
		TWeakObjectPtr<UStaticMeshComponent> Mesh;
		float SmokeOwed = 0.0f;
		float Turned = 0.0f;  // seconds in the air so far: it may fall twice
	};
	struct FLook
	{
		colony::MeteorFall Fall;  // as the sim last had it
		float Age = 0.0f;         // steps, between the sim's
		float Since = -1.0f;      // seconds since it struck, under 0 before
		FVector Hit = FVector::ZeroVector;  // map metres, on the ground as it was
		float Size = 1.2f;        // half its width as it came down
		FBox3 Trail;
		FBox3 Earth;
		FBox3 Pall;
		FVector Air = FVector::ZeroVector;  // metres a second the wind takes its smoke along: one wind for good, or a gust would shove all of it to and fro
		bool bAired = false;
		TWeakObjectPtr<UStaticMeshComponent> Rock;
		TWeakObjectPtr<UMaterialInstanceDynamic> RockSkin;
		TWeakObjectPtr<UMaterialInstanceDynamic> LumpSkin;
		TWeakObjectPtr<UPointLightComponent> Light;
		TArray<FLump> Lumps;
		TArray<TWeakObjectPtr<UStaticMeshComponent>> Stones;  // in the hollow
		FLinearColor Dirt = FLinearColor(0.20f, 0.145f, 0.10f);
		bool bWater = false;
		bool bInAir = false;      // burst before it reached the ground
		bool bClose = false;      // its last second and a half is heard
		bool bRain = false;       // and the earth coming down again
		bool bSeen = false;
	};

	/** The ground one of them broke up, laid over the hollow (ColonySim/MeteorGround.h). It stays as long as the game remembers it. */
	struct FGround
	{
		colony::MeteorScar Scar;
		TFuture<colony::meteor::BrokenSkin> Coming;  // being worked out on another thread
		TWeakObjectPtr<UProceduralMeshComponent> Mesh;
		TWeakObjectPtr<UMaterialInstanceDynamic> Skin;
		uint64 Under = 0;       // what the map had there when it was laid
		uint64 UnderComing = 0;
		float LookIn = 0.0f;    // seconds until the map is asked again
		float SmokeOwed = 0.0f;
		bool bSeen = false;
	};

	void OnSimEvent(const colony::Event& Event);
	void DrawGround(const USimSubsystem& Source, const FVector& Eye, float Delta, float RealDelta);
	void LayGround(const USimSubsystem& Source, FGround& Ground) const;
	void ShowGround(const USimSubsystem& Source, FGround& Ground);
	void Shake(const FVector& Eye, float Delta);
	bool EnsureScene();
	void Forget();
	static void Drop(FLook& Look);
	UStaticMeshComponent* NewMesh(UStaticMesh* Model, UMaterialInterface* Material, bool bShadow);
	void DrawBox(FBox3& Box, UMaterialInterface* Material, const FTransform& Where, bool bShown);
	void DrawFall(const USimSubsystem& Source, FLook& Look, float Delta);
	void DrawEarth(const USimSubsystem& Source, FLook& Look);
	void DrawPall(const USimSubsystem& Source, FLook& Look);
	FVector AirAt(const USimSubsystem& Source, FLook& Look) const;
	void DrawLumps(const USimSubsystem& Source, FLook& Look, float Delta);
	void DrawLight(FLook& Look, const FVector& At);
	void LayStones(const USimSubsystem& Source, FLook& Look);
	void Hear(const USimSubsystem& Source, FLook& Look, float Pace);

	TWeakObjectPtr<USimSubsystem> Bridge;
	FDelegateHandle EventHandle;
	TMap<uint32, FLook> Looks;
	TMap<uint64, FGround> Grounds;
	/** The blow running out through the ground from where one struck. */
	struct FTremor
	{
		FVector At = FVector::ZeroVector;
		float Since = 0.0f;
		float Whole = 1.0f;
		bool bFelt = false;
		bool bDust = true;
	};
	TArray<FTremor> Tremors;
	FMeteorStats Stats;
	FRandomStream Random{7307};
	float ShakeIn = 0.0f;
	int32 BuiltGeneration = -1;
	bool bArtTried = false;

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> Cube;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMesh>> StoneModels;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> TrailMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> EarthMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> PallMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> RockMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> GroundMaterial;
};
