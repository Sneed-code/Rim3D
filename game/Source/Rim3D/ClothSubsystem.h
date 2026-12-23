#pragma once

#include "CoreMinimal.h"
#include "ColonySim/Cloth.h"
#include "ColonySim/ClothMotion.h"
#include "ColonySim/ClothPiece.h"
#include "Subsystems/WorldSubsystem.h"
#include "Tasks/Task.h"

#include <vector>

#include "ClothSubsystem.generated.h"

class UMaterialParameterCollection;
class UStaticMesh;
class UStaticMeshComponent;
class UTexture2D;

/**
 * Loose cloth moves (docs/design/cloth.md), all cosmetic. Flags, banners, awnings, tarps, curtains and washing all follow one
 * rule (ColonySim/Cloth.h), whatever model they are on:
 *
 * - Every cloth plays the film of its way of hanging, in its material, by the wind passing it (MPC_Wind), still under a roof and
 *   heavier when wet. That costs nothing here.
 * - The few nearest the camera are simulated as they hang, pushed aside by people walking through. They ease in and out over
 *   the film, which is the same cloth at the same moment, so nothing shows. Worked out beside the game on other cores; the
 *   picture shows it a frame later.
 *
 * Gfx.Cloth: 0 hangs still with its folds, 1 the films only, 2 (as it comes) also the near cloth. Without the assets of
 * -run=ClothArt nothing happens. Console: Cloth.Near (metres), Cloth.Slots, Cloth.Dump.
 */
UCLASS()
class RIM3D_API UClothSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual void Deinitialize() override;

	/** True once the films, the live picture and the list of models were found. */
	bool HasAssets() const { return bReady; }
	/** Cloths simulated now, and how long the last step of them all took (seconds, spread over the cores). */
	int32 GetLive() const { return LiveCount; }
	double GetLiveSeconds() const { return StepSeconds; }
	/** How far the point that moved most since the frame before did, metres: the smokes see by it that cloth moves. */
	float GetMostMoved() const { return MostMoved; }
	FString Describe() const;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FModel
	{
		TArray<colony::cloth::PieceFound> Pieces;
	};
	void Load();
	bool LoadModels();
	/** The components of models with cloth, looked up again now and then. */
	void FindComponents();
	/** The pieces near the camera, nearest first. */
	void Gather(const FVector& Eye, float Metres);
	float OpenAt(const FVector& Top, float Yaw) const;
	void GatherBodies(const FVector& Eye, float Metres);
	/** Takes what the last step made to the picture. */
	void Show();
	void Launch(float Seconds, int32 Slots);

	bool bTried = false;
	bool bReady = false;
	colony::cloth::Rules Rules;
	colony::cloth::Motion Film;
	colony::cloth::Live Live;
	int32 StartedSlots = 0;
	TMap<FSoftObjectPath, FModel> Models;
	TArray<TWeakObjectPtr<UStaticMeshComponent>> Components;
	double NextFind = 0.0;
	double NextGather = 0.0;

	std::vector<colony::cloth::Live::Want> Wants;
	std::vector<colony::cloth::Capsule> Bodies;
	colony::cloth::WeatherNow Weather;
	UE::Tasks::FTask Step;
	bool bStepping = false;
	double StepSeconds = 0.0;

	UPROPERTY()
	TObjectPtr<UMaterialParameterCollection> Collection;
	UPROPERTY()
	TObjectPtr<UMaterialParameterCollection> WindCollection;
	UPROPERTY()
	TObjectPtr<UMaterialParameterCollection> WeatherCollection;
	UPROPERTY()
	TObjectPtr<UTexture2D> Picture;
	/** The picture as last sent: the right half is the frame before (ClothText.h). */
	TArray<FVector4f> Texels;
	double Clock = 0.0;
	int32 LiveCount = 0;
	int32 SentSlots = 0;
	float MostMoved = 0.0f;
};
