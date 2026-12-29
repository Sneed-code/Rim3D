#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "EyeLifeCommandlet.generated.h"

/**
 * The lifelike eye (docs/design/eyes.md "The lifelike eye", sneed 2026-12-29: "why cant we get real-looking eyes"): makes the material
 * M_MH_EyeLife, which people wear while "Lifelike people" is ticked; unticked they keep M_MH_Eye. Unreal's own eye shading, with the
 * maths of EyeTurn.h and EyeLife.h and the two pictures of tools/makehuman/eye_sheet.py (game/Saved/EyeLife). Touches no body.
 *
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=EyeLife -unattended -nosplash -nullrhi
 */
UCLASS()
class UEyeLifeCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UEyeLifeCommandlet();
	virtual int32 Main(const FString& Params) override;
};
