#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "DistrictSubsystem.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UStaticMesh;

/** What a drawn district holds (smoke test `district`). */
struct FDistrictStats
{
	int32 Kinds = 0;
	int32 Instances = 0;
	int32 Cables = 0;
	int32 People = 0;
	int32 Lamps = 0;
	int32 LitLamps = 0;
	TArray<FString> Missing;
	double RulesMs = 0.0;
	double DrawMs = 0.0;
	/** The concept picture's own viewpoint on the ringway commons, in world cm. */
	bool bHasCommons = false;
	FVector Eye = FVector::ZeroVector;
	FVector Target = FVector::ZeroVector;
};

/**
 * Draws a city district (docs/design/city-district-rules.md): the sim's rules (ColonySim/CityDistrict.h) place the kit's
 * pieces on a scene file of the city generator (data/city/scenes/<Name>.json), this puts them in the world as instanced
 * meshes made by the DistrictArt commandlet, with real lamps only near the camera. The graphics setting (0 low .. 3 ultra)
 * says how much filling there is, how far each piece is seen and how many lamps are real.
 *
 * Only for looking at so far (Debug > City district): the colony maps do not hold districts yet.
 */
UCLASS()
class RIM3D_API UDistrictSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Builds the scene with its focus at Origin (world cm). Quality 0..3; whatever was drawn before goes first. */
	bool Show(const FString& Scene, const FVector& Origin, int32 Quality);
	void Hide();
	const FDistrictStats& GetStats() const { return Stats; }

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return Stage != nullptr; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FLamp
	{
		FVector At = FVector::ZeroVector;
		float Kelvin = 2700.0f;
		float Lumens = 800.0f;
	};

	UInstancedStaticMeshComponent* AddKind(UStaticMesh* Mesh, float CullCm, bool bShadow, const TArray<FTransform>& Where, const TArray<float>& Data);
	UMaterialInterface* Grounded(UMaterialInterface* Material, float GroundZ);

	UPROPERTY()
	TObjectPtr<AActor> Stage;

	UPROPERTY()
	TArray<TObjectPtr<UPointLightComponent>> Lights;

	UPROPERTY()
	TMap<TObjectPtr<UMaterialInterface>, TObjectPtr<UMaterialInstanceDynamic>> OnGround;

	TArray<FLamp> Lamps;
	FDistrictStats Stats;
	float SinceLamps = 1.0f;
};
