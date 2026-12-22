#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "AnimalBodyCommandlet.generated.h"

/**
 * Writes the body of an animal that only exists as an Unreal asset (the elephant, a Fab pack) to game/Saved/AnimalBodies/
 * <model>.json, so tools/animals/tack.py can build its saddle on it in Blender (docs/design/riding.md "Tack"). Every model in
 * assets/animal_art.json with `assets.mesh` and `tack.body` gets one.
 *
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=AnimalBody -unattended -nosplash -nullrhi
 */
UCLASS()
class UAnimalBodyCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UAnimalBodyCommandlet();
	virtual int32 Main(const FString& Params) override;
};
