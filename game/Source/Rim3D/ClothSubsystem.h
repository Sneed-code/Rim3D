#pragma once

#include "CoreMinimal.h"
#include "ColonySim/Cloth.h"
#include "ColonySim/ClothMotion.h"
#include "ColonySim/ClothPiece.h"
#include "ColonySim/ClothWorn.h"
#include "ColonySim/ClothText.h"
#include "Containers/StaticArray.h"
#include "Subsystems/WorldSubsystem.h"
#include "UObject/ObjectKey.h"
#include "Tasks/Task.h"

#include <vector>

#include "ClothSubsystem.generated.h"

class ASimPawnActor;
class UMaterialParameterCollection;
class USkeletalMesh;
class USkeletalMeshComponent;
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
 * - Coat tails, skirts and capes of the people nearest the camera swing the same way (ColonySim/ClothWorn.h), over the body as the
 *   no-clipping rule measured it (BodyTubes.h). Further away they stay as the garment's bones have them.
 *
 * Gfx.Cloth: 0 hangs still with its folds, 1 the films only, 2 (as it comes) also the near cloth. Without the assets of
 * -run=ClothArt nothing happens. Console: Cloth.Near and Cloth.WornNear (metres), Cloth.Slots, Cloth.Dump.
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
	/** Garments simulated now. */
	int32 GetWorn() const { return WornCount; }
	double GetLiveSeconds() const { return StepSeconds; }
	/** How far the point that moved most since the frame before did, metres: the smokes see by it that cloth moves. */
	float GetMostMoved() const { return MostMoved; }
	/** The models with cloth, for a check that hangs a few up. */
	TArray<FSoftObjectPath> GetModels() const;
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

	/** One garment whose loose part is simulated. */
	struct FWorn
	{
		TWeakObjectPtr<USkeletalMeshComponent> Mesh;
		uint32 Wearer = 0;
		const colony::cloth::WornShell* Shell = nullptr;
		const colony::cloth::Fabric* Fabric = nullptr;
		colony::cloth::Sheet Sheet;
		std::vector<colony::cloth::WornBone> Bones;
		std::vector<colony::cloth::Vec> Carried;
		std::vector<colony::cloth::Vec> Off;
		std::vector<colony::cloth::Vec> Turns;
		colony::cloth::Shapes Shapes;
		colony::cloth::Vec Air;
		float Share = 0.0f;
		bool bWanted = false;
		bool bStarted = false;
		/** Shown a frame ago in this slot, so the picture has a "before" for it. */
		bool bShown = false;
	};
	/** Chooses the garments to simulate: the nearest people's. */
	void GatherWorn(const FVector& Eye, float Metres);
	/** The garment's shell in this body's shape, made the first time; null while another was made in this look, or nothing is loose. */
	const colony::cloth::WornShell* ShellOf(const USkeletalMesh& Mesh, const ASimPawnActor& Wearer, const colony::cloth::WornRule& Rule);
	void CarryWorn();
	void StepWorn(FWorn& One, float Seconds) const;
	void ShowWorn(int32 Slot, FWorn& One);
	void DropWorn(FWorn& One);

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
	/** Whose body each of them is part of. */
	std::vector<uint32> BodyOf;
	std::vector<colony::cloth::WornRule> WornRules;
	TStaticArray<FWorn, colony::cloth::kWornSlots> Worn;
	TMap<TPair<FObjectKey, uint32>, TUniquePtr<colony::cloth::WornShell>> Shells;
	bool bShellMade = false;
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
	int32 WornCount = 0;
	int32 SentSlots = 0;
	float MostMoved = 0.0f;
};
