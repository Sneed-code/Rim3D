#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/GravityWell.h"

#include "GravityFlex.h"

#include "GravitySubsystem.generated.h"

class AActor;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UStaticMesh;
class UStaticMeshComponent;
class USimSubsystem;
namespace colony { class Sim; struct Event; }

/** What it drew (smoke test `spells`). */
struct FGravityStats
{
	int32 WellFrames = 0;  // frames x singularities drawn
	int32 SeedFrames = 0;  // the small one in a hand
	int32 Opened = 0;
	int32 Shut = 0;
	int32 Creaks = 0;
	float WorstMs = 0.0f;
};

/**
 * Singularities, drawn (docs/design/abilities.md "Singularity"). The sim decides where they are, what they take and what they break; this
 * shows the black with the light bent round it (SingularityLook.ush), its glow on what is near, the small one in the hands while it is
 * called, walls and roofs that lean to it (FGravityFlex), the hum, the groaning of what is about to give way, and the ground that shakes.
 * What comes off buildings and off the ground flies by UCycloneSubsystem; plants, smoke, cloth and hair go by UWindSubsystem and pebbles
 * and scraps by ULooseSubsystem, which all ask AirAt.
 *
 * Console: Gravity.Steps, Gravity.Flex.
 */
UCLASS()
class RIM3D_API UGravitySubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Its material is there. */
	bool IsReady();
	/** The small one over a palm this frame, 0 to 1 grown; call it every frame it should be there. */
	void HoldSeed(uint32 Caster, const FVector& Palm, float Grown);
	/** The wind that pulls as hard, metres a second, at a place of the map (metres): for whatever goes by the wind. */
	static FVector AirAt(const colony::Sim& Sim, double X, double Y, double Z);

	const FGravityStats& GetStats() const { return Stats; }
	const FGravityFlexStats& GetFlexStats() const { return Flex.GetStats(); }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FLook
	{
		TWeakObjectPtr<UStaticMeshComponent> Mesh;
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
		TWeakObjectPtr<UPointLightComponent> Light;
		float Clock = 0.0f;
		bool bSeen = false;
	};
	/** One that is gone: what leant to it still swings. */
	struct FSprung
	{
		colony::GravityWell Well;
		float Seconds = 0.0f;
	};

	void OnSimEvent(const colony::Event& Event);
	bool EnsureScene();
	void Forget();
	static void Drop(FLook& Look);
	/** `Unit`: metres one metre of the look is; `Strong` as gravity::strength. */
	void DrawLook(FLook& Look, const FVector& At, float Unit, float Strong, float Seconds, float Spin, float Seed, float Dusty, float Candela, float Heat = 1.0f);
	void Creak(const USimSubsystem& Source, float Delta);

	TWeakObjectPtr<USimSubsystem> Bridge;
	FDelegateHandle EventHandle;
	TMap<uint32, FLook> Looks;
	/** Those whose shutting is already heard: its sound begins before they shut. */
	TSet<uint32> ShutHeard;
	TMap<uint32, FLook> Seeds;
	TArray<FSprung> Sprung;
	TArray<colony::GravityWell> Before;
	FGravityFlex Flex;
	FGravityStats Stats;
	FRandomStream Random{6421};
	float CreakIn = 0.0f;
	float ShakeIn = 0.0f;
	int32 BuiltGeneration = -1;
	bool bArtTried = false;

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> Cube;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> WellMaterial;
};
