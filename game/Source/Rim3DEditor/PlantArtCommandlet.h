#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "PlantArtCommandlet.generated.h"

/**
 * Brings the plant library (docs/design/plant-library.md) into the game: every model tools/plants/build.py made, listed in
 * data/defs/Rules/PlantModels.json, as a static mesh with its four detail levels, its scanned textures, and materials on
 * M_FoliageTex that sway with the wind and wither with age. Into /Game/Rim3D/Generated/Plants (not in Git; run again to
 * make them). FoliageMaterials must have run before.
 *
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=PlantArt -src=<folder with meshes/ and textures/> -AllowCommandletRendering
 *
 * The models are read straight from their .glb files (build.py writes just one shape of file), which is many times faster
 * than importing three thousand of them. Coordinates are kept as they are, in centimetres, so what grows on a trunk faces
 * +Y in the game as in the sim.
 */
UCLASS()
class UPlantArtCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UPlantArtCommandlet();
	virtual int32 Main(const FString& Params) override;
};
