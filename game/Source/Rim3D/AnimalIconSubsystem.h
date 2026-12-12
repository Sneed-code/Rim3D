#pragma once

// Animal pictures for the HUD (sneed 2026-12-10: "get icons for animals ... in wildlife tab also have small icons next to
// it then overlay it with age, and gender (calfs look different young etc)"). Each animal's own model (the one the game
// draws it with, assets/animal_art.json) is posed on its idle clip and photographed side on in a small studio far under the
// map, one picture a frame on first ask, as the item and building pictures are. A young animal's picture shows it smaller in
// the same frame as an adult's, so a calf reads as a calf; the badges drawn over a picture (DrawBadges) add its sex and age.
// No painted icons: ChatGPT won't be asked for animals (no AI-made living things).

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Defs.h"

#include <imgui.h>

#include "AnimalIconSubsystem.generated.h"

class AActor;
class UTexture;
class UTextureRenderTarget2D;
class USceneCaptureComponent2D;
class USkeletalMeshComponent;
struct ImDrawList;

UCLASS()
class RIM3D_API UAnimalIconSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual void Deinitialize() override;

	/** The picture of an animal def at a life stage (0 baby, 1 young, 2 grown; a machine is always 2), or null while it is
	 *  being made or when the def has no model. */
	UTexture* GetIcon(colony::DefId Def, int32 LifeStage);

	/** The picture as a square of side `Size` at the cursor (it takes the space), with the badges over it: sex bottom right
	 *  (blue male, pink female), the life stage top left for a young one. `Sex` -1 and `LifeStage` 2 draw none. */
	static void DrawIcon(UWorld* World, colony::DefId Def, int32 LifeStage, int32 Sex, float Size, const FString& AgeText = FString());
	/** The badges alone over a square at `Min` of side `Size`. */
	static void DrawBadges(ImDrawList* Draw, const ImVec2& Min, float Size, int32 LifeStage, int32 Sex, const FString& AgeText);

	/** Pictures made so far, and how many models had none (smoke tests). */
	int32 GetIconsMade() const { return IconsMade; }
	int32 GetIconsMissing() const { return NoModel.Num(); }
	/** Writes every picture made so far to Saved/AnimalIcons/<def>_<stage>.png (smoke tests look at them). */
	int32 SaveIconsToDisk() const;

	static constexpr int32 IconPixels = 128;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	bool EnsureStudio();
	/** Poses the wanted model in the studio (frame 1); the capture is taken the frame after, once the pose is drawn. */
	bool Pose(int32 Key);
	void Capture();

	UPROPERTY(Transient)
	TObjectPtr<AActor> Studio;
	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> Body;
	UPROPERTY(Transient)
	TArray<TObjectPtr<USkeletalMeshComponent>> PartMeshes;
	UPROPERTY(Transient)
	TObjectPtr<USceneCaptureComponent2D> Camera;
	UPROPERTY(Transient)
	TMap<int32, TObjectPtr<UTextureRenderTarget2D>> Icons;

	TArray<int32> Wanted;
	TSet<int32> Ready;
	TSet<int32> NoModel;
	/** The key posed this frame and waiting for its capture (-1 none), and frames waited. */
	int32 Posing = -1;
	int32 PoseFrames = 0;
	int32 IconsMade = 0;
	TMap<int32, FString> KeyNames;
};
