#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "TownChildrenSubsystem.generated.h"

class AActor;
class UAnimSequence;
class USkeletalMesh;
class USkeletalMeshComponent;

/** One of the models (assets/town_children.json), loaded when its child first comes out. */
USTRUCT()
struct FTownChildModel
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<USkeletalMesh> Mesh;
	/** By colony::ChildPose. */
	UPROPERTY()
	TArray<TObjectPtr<UAnimSequence>> Clips;
	/** Metres a second the feet of its walk and run clips cover. */
	float WalkPace = 1.0f;
	float RunPace = 2.0f;
	/** Turns the mesh so that it looks along +X. */
	float YawOffset = 0.0f;
};

/** One child on the street. */
USTRUCT()
struct FTownChildFigure
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> Body;
	FString Look;
	int32 Pose = -1;
	float Yaw = 0.0f;
	bool bNew = true;
};

/**
 * Draws the few children of the big city (docs/design/town-children.md) where the sim has them (Snapshot::children).
 *
 * They are only pictures: no collision, not selectable, no pawn actor, so no shot, blast, order or gore can touch one. Each is
 * one mesh in its own clothes; there is nothing under them and nothing comes off.
 */
UCLASS()
class RIM3D_API UTownChildrenSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual void Deinitialize() override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return !IsTemplate(); }

	/** How many are drawn now, and whether every one has its model and clips (smoke test `devtravel`). */
	int32 GetDrawn() const { return Figures.Num(); }
	bool HasAllArt() const { return !bArtMissing; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	void ReadPaces();
	FTownChildModel* FindModel(const FString& Look);
	void Clear();

	UPROPERTY()
	TObjectPtr<AActor> Holder;
	UPROPERTY()
	TMap<int32, FTownChildFigure> Figures;
	UPROPERTY()
	TMap<FString, FTownChildModel> Models;
	/** Walk and run, metres a second. */
	TMap<FString, FVector2f> Paces;
	bool bPacesRead = false;
	bool bArtMissing = false;
	int32 SeenGeneration = -1;
};
