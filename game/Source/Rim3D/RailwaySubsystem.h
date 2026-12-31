#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "RailwaySubsystem.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UStaticMesh;
class UStaticMeshComponent;
class USimSubsystem;

/** What is drawn of the railway (smoke test `railway`). */
struct FRailwayStats
{
	int32 Kinds = 0;
	int32 Pieces = 0;
	int32 Lamps = 0;
	int32 Trains = 0;
	int32 Cars = 0;
	int32 OpenCars = 0;  // of those: the near ones, with their room inside
	TArray<FString> Missing;
	double DrawMs = 0.0;
};

/**
 * Draws the railway on the viewed map (docs/design/railway.md): the track, bridges, small stops and the port's quay as the sim's rules
 * place them (ColonySim/RailDress.h), and the trains where the sim says they are. The pieces are of the city's kit
 * (tools/citygen/district/rail_kit.py), made by the DistrictArt commandlet. The station in Thalassa is drawn with the city.
 */
UCLASS()
class RIM3D_API URailwaySubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	const FRailwayStats& GetStats() const { return Stats; }

	/** The carriage somebody sits in, as it is drawn this frame: its middle on the rails, x along it. False when that train isn't here. */
	static bool GetCarriage(const USimSubsystem& Bridge, uint32 Craft, int32 Seat, FTransform& Out);
	/** Whether this place in a carriage's own space (cm) is inside its room, with `Room` to spare. */
	static bool IsInCarriage(const FVector& Local, double Room);

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return !IsTemplate(); }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
protected:
	void Hide();

private:
	void Show();
	void MoveTrains();
	void TurnLights();
	void LightCar(const UStaticMeshComponent* Car);
	/** One of a pool's cars, made when it is first needed. */
	UStaticMeshComponent* PoolCar(TArray<TObjectPtr<UStaticMeshComponent>>& Pool, int32 Index, UStaticMesh* Model);
	UStaticMesh* Piece(const FString& Name);
	UMaterialInterface* Grounded(UMaterialInterface* Material, float GroundZ);

	UPROPERTY()
	TObjectPtr<AActor> Stage;

	/** Cars, made when first needed and hidden when no train uses them: middle cars, then driving cars. */
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> MiddleCars;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> HeadCars;

	/** The same two with clear windows and the room behind them, for the cars near the camera (docs/design/railway.md "Inside a carriage"). */
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> OpenMiddleCars;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> OpenHeadCars;

	/** The lamps in the ceiling of the nearest open car. */
	UPROPERTY()
	TArray<TObjectPtr<UPointLightComponent>> CarLights;
	int32 BuiltGeneration = -1;  // USimSubsystem::GetSimGeneration of what is drawn

	/** The two open cars in the middle of every train, for the towns' goods (docs/design/convoys.md). */
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> GoodsCars;

	UPROPERTY()
	TArray<TObjectPtr<UPointLightComponent>> Lights;

	UPROPERTY()
	TMap<TObjectPtr<UMaterialInterface>, TObjectPtr<UMaterialInstanceDynamic>> OnGround;

	TArray<FVector> LampSpots;
	FRailwayStats Stats;
	/** What is drawn: the map's layout, and where roads cross it; both may change. */
	const void* Shown = nullptr;
	int32 ShownTile = -2;
	int32 ShownQuality = -1;
	uint32 ShownTrack = 0;
	float SinceLook = 0.0f;
	float SinceLights = 1.0f;
};
