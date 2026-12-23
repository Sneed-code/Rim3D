#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "ClothArtCommandlet.generated.h"

/**
 * Makes every loose cloth in the game hang, fold and blow by the one cloth rule (docs/design/cloth.md):
 *
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=ClothArt -nullrhi [-Force]
 *
 * - Simulates each way of hanging (data/defs/Rules/ClothRules.json) at four strengths of wind and keeps the films
 *   (T_ClothFilm for the materials, cloth_film.bin for the near cloth). About a minute; only when the rules changed.
 * - Finds the cloth of every model in assets/cloth_pieces.json, tells its points where on the cloth they lie, and lays a fine
 *   sheet with a hem where the model only had a plain one. A model that is not on this PC is passed over.
 * - Gives that cloth its own copy of its material, moved by the film and the live picture, with small creases and the hem's
 *   stitches. The shared materials are left as they are.
 * - Lets the garments' two master materials move their loose part (coat tails, skirts) with the wearer's shell; the garments
 *   themselves are not touched.
 *
 * Runs after every step that imports those models and before BuildingDetail, SolidShapes and WetLook. A model already done is
 * skipped, so it can be run again at any time.
 */
UCLASS()
class UClothArtCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UClothArtCommandlet();
	virtual int32 Main(const FString& Params) override;
};
