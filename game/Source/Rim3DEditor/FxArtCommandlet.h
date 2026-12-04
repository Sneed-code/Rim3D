#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "FxArtCommandlet.generated.h"

/**
 * Makes the Codex effects (batch 19: spark shower, electric arc, plasma impact, magnetic field, psychic distortion) into
 * /Game/Rim3D/Generated/Fx (not in Git), art step codex-fx:
 *
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=FxArt -unattended -nosplash -nullrhi
 *
 * Each reads assets/raw/codex/<Name>/T_<Name>_Flipbook.png (an 8 x 8 sheet of 64 frames, premultiplied colour on black,
 * copied there by codex_prep) and makes T_<Name> and M_<Name>, a camera-facing additive flipbook sprite for instanced
 * meshes (per-instance data in FxArtData.h). An effect whose pictures aren't there yet is skipped. Always made again.
 */
UCLASS()
class UFxArtCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UFxArtCommandlet();
	virtual int32 Main(const FString& Params) override;
};
