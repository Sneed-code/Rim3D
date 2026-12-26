#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "GazeRaySubsystem.generated.h"

class AActor;
class UBlastFxSubsystem;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UProceduralMeshComponent;

/** What it drew (for the smokes). */
struct FGazeRayStats
{
	int32 EyeFrames = 0;   // frames x eyes filling up
	int32 RayFrames = 0;   // frames x rays
	int32 LitFrames = 0;   // frames any of its lights burnt
};

/**
 * Looks that hurt, drawn (docs/design/onlooker.md): an eye that fills with light while it aims, then the line out of it, to where
 * the sim says it ends. All of it from colony::ThingView::gazes; the eye's own place from the creature as it is drawn.
 *
 * The line is a strip that faces the camera, its look M_SpellRay (art step spell-art): fire, cold, a shove or rot. Light falls from
 * the eye and from where the line lands, so faces, walls and wet ground take its colour; what it lands on sparks, frosts, shakes or steams.
 */
UCLASS()
class RIM3D_API UGazeRaySubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	const FGazeRayStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** One eye at it, from the first glow to the last of the line. */
	struct FRay
	{
		FVector Eye = FVector::ZeroVector;
		FVector End = FVector::ZeroVector;
		FVector WantEnd = FVector::ZeroVector;
		float SizeCm = 20.0f;   // of the eye it comes out of
		int32 Kind = 0;
		float Fills = 0.0f;     // the eye, 0 to 1
		float Shows = 0.0f;     // the line, 0 to 1
		float FxIn = 0.0f;
		bool bBurns = false;
		uint64 Seen = 0;
	};

	bool EnsureScene();
	void ReadGazes(float DeltaTime);
	void DrawRays();
	void DrawLights();
	/** What it does to the spot it is on, a little of it every few hundredths of a second. */
	void TouchFx(UBlastFxSubsystem& Blast, const FRay& Ray) const;

	TMap<uint32, FRay> Rays;  // by the creature and which of its eyes
	FGazeRayStats Stats;
	float Clock = 0.0f;
	bool bArtTried = false;

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	UPROPERTY(Transient)
	TObjectPtr<UProceduralMeshComponent> Mesh;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Material;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UPointLightComponent>> Lights;
};
