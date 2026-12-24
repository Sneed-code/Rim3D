#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "BuildingDetailCommandlet.generated.h"

/**
 * Building models whose detail follows the distance (docs/design/big-bases.md):
 *
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=BuildingDetail -nullrhi
 *
 * The furniture and machine models are imported without any lighter versions, so a workshop across the map costs as many
 * triangles as one in your face. This turns Nanite on for every building model (visual.mesh, visual.stuffMesh,
 * visual.frameMesh, visual.cableArt): Unreal then draws only the triangles a pixel can show, thinning smoothly with no
 * steps to see. Small models and those with see-through parts stay as they are, and so do doors (their leaf is redrawn in the
 * door's stuff). Runs after every step that imports models (an import
 * turns it off again) and before WetLook, which goes over every material last and keeps the mark. A model already done is skipped.
 */
UCLASS()
class UBuildingDetailCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UBuildingDetailCommandlet();
	virtual int32 Main(const FString& Params) override;
};
