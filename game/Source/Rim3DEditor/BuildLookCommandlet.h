#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "BuildLookCommandlet.generated.h"

/**
 * Finished models shown part by part while they are built (docs/design/build-stages.md):
 *
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=BuildLook -nullrhi
 *
 * Every solid material a building model is drawn with (visual.mesh, visual.stuffMesh, the building surfaces and the plain
 * colour one) gets a rule that cuts away what is not on yet, and a twin beside it (<name>_Build) that uses it. The material
 * itself stays solid, so the rule costs a finished building nothing. Runs after WetLook; what is done already is skipped.
 */
UCLASS()
class UBuildLookCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UBuildLookCommandlet();
	virtual int32 Main(const FString& Params) override;
};
