#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "MetaHumanEyesCommandlet.generated.h"

/**
 * "MetaHuman eyes" (docs/design/makehuman.md, sneed 2026-12-04): MetaHuman's own eye material (the MetaHumanCharacter
 * plugin's M_eye_eyeball_unified: the Eye shading model, refraction through the cornea, caustics, sclera transmission)
 * copied into /Game/Rim3D/Generated/MakeHuman as M_MH_EyeReal, with every texture coordinate it reads (its own and its
 * material functions', which are copied too) moved from MetaHuman's eye layout (one eye per texture, iris round the
 * middle, "Cornea Size" 0.16 across) to MakeHuman's (both eyes on one texture, irises round (0.293, 0.713) and
 * (0.707, 0.297), 0.111 across): uv' = 0.5 + (uv - centre) * MakeHumanUVScale. MI_MH_EyeReal takes MetaHuman's preset
 * left eye's values; the game puts it on a person's eyeballs when "MetaHuman eyes" is ticked, the iris colour as
 * MetaHuman's custom iris hue and value. Nothing about the bodies changes.
 *
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=MetaHumanEyes -unattended -nosplash -nullrhi
 */
UCLASS()
class UMetaHumanEyesCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UMetaHumanEyesCommandlet();
	virtual int32 Main(const FString& Params) override;
};
