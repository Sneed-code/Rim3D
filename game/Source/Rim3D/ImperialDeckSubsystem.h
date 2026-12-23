#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ImperialDeckSubsystem.generated.h"

class AActor;
class USpotLightComponent;

/** What the drawn deck holds (smoke test `aboard`). */
struct FImperialDeckStats
{
	int32 Kinds = 0;
	int32 Instances = 0;
	int32 Lamps = 0;
	int32 LitLamps = 0;
	TArray<FString> Missing;
	double DrawMs = 0.0;
};

/**
 * Draws the imperial cruiser's inside over the map it is (colony::ShipDeck, docs/design/imperial-ship.md "Aboard"): the finished
 * rooms, passages and doorways of data/ships/<plan>.json as instanced meshes, with real lamps only near the camera. The doors
 * themselves are things of the sim, so UBuildingSubsystem draws and moves them. While it is viewed, the map's own ground and the
 * land round it are not drawn: outside the panes there is only sky, and the sea far below.
 */
UCLASS()
class RIM3D_API UImperialDeckSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	const FImperialDeckStats& GetStats() const { return Stats; }
	bool IsShown() const { return Stage != nullptr; }
	/** Draws data/ships/<Plan>.json at a place in the world; Tick does it by itself for the deck one is on. */
	bool Show(const FString& Plan, const FVector& Origin, int32 Quality);

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return !IsTemplate(); }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FLamp
	{
		FVector At = FVector::ZeroVector;
		FRotator Way = FRotator::ZeroRotator;
		FLinearColor Colour = FLinearColor::White;
		float Lumens = 0.0f;
		float SourceCm = 10.0f;
	};

	void Hide();
	void LightNearest();
	/** The map's ground and the land beyond it, away while aboard and back afterwards. */
	void HideLand(bool bHidden);

	UPROPERTY()
	TObjectPtr<AActor> Stage;

	UPROPERTY()
	TArray<TObjectPtr<USpotLightComponent>> Lights;

	TArray<FLamp> Lamps;
	FImperialDeckStats Stats;
	float SinceLamps = 1.0f;
	int32 ShownTile = -1;
	int32 ShownQuality = -1;
	bool bLandHidden = false;
};
