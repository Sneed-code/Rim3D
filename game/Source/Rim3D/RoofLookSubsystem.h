#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/RoofShell.h"

#include "RoofLookSubsystem.generated.h"

class AActor;
class UMaterialInterface;
class UProceduralMeshComponent;
class UTexture2D;

/**
 * What roofs and ceilings are made of on screen (docs/design/roof-shell.md): one material for each RoofSlot, from the
 * scanned surfaces the SurfaceMaterials commandlet imports (assets/stuff_textures.json: roof_shingles, roof_tiles,
 * roof_timber, wood, roof_sheet, roof_metal), laid by the shapes' own grain. Used by UPitchedRoofSubsystem and
 * ULevelsSubsystem.
 */
UCLASS()
class RIM3D_API URoofLookSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** The slot's material; the plain one when the scans aren't there. */
	UMaterialInterface* GetMaterial(colony::RoofSlot Slot);
	/** Whether the slot has its scans (smoke tests). */
	bool IsTextured(colony::RoofSlot Slot);

	/** A component for roof shapes on `Owner`, no collision. `bTrim`: the fine detail, drawn up close only, without a shadow. */
	static UProceduralMeshComponent* MakeMesh(AActor* Owner, bool bTrim);
	/** Puts one surface for each slot into the component, empty ones left out; `Wall` is the sides' material (null: boards),
	 *  `Sheet` another surface for the corrugated sheet (a wall's visual.roofSheet: rusty, dark; empty: the usual one),
	 *  `WallMetres` one repeat of the sides' picture (0: 2 m).
	 *  Returns the triangles laid. */
	int32 Apply(UProceduralMeshComponent* Mesh, const std::array<colony::RoofSurface, colony::kRoofSlots>& Surfaces, UMaterialInterface* Wall,
		const FString& Sheet = FString(), double WallMetres = 0.0);

	/** Every roof and ceiling it laid, and how often: whoever bends them (FGravityFlex) sees when one was laid again. */
	struct FMade
	{
		TWeakObjectPtr<UProceduralMeshComponent> Mesh;
		uint32 Serial = 0;
	};
	const TArray<FMade>& GetMade() const { return Laid; }

private:
	void Load();
	/** A material from a surface's three scans; null when they aren't there. */
	UMaterialInterface* MakeSurface(const FString& Surface, float Roughness, bool bMetal);
	TArray<FMade> Laid;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInterface>> Materials;
	UPROPERTY()
	TArray<TObjectPtr<UTexture2D>> Textures;
	/** Other roof sheets by their surface, made when a roof first asks. */
	UPROPERTY()
	TMap<FString, TObjectPtr<UMaterialInterface>> Sheets;
	uint32 TexturedSlots = 0;
};
