#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "ChildArtCommandlet.generated.h"

/**
 * Imports the children of the big city (docs/design/town-children.md): each assets/raw/children/Child_<name>.glb that
 * tools/children/make_children.py made, for the names in assets/town_children.json, becomes one skinned mesh
 * /Game/Rim3D/Generated/Children/<name>/<name> with its five clips <name>_Idle, _Walk, _Run, _Play and _Sit
 * (not in Git; run again to make them):
 *
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=ChildArt -unattended -nosplash -nullrhi
 */
UCLASS()
class UChildArtCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UChildArtCommandlet();
	virtual int32 Main(const FString& Params) override;
};
