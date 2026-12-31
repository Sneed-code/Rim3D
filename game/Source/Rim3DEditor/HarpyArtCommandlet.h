#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "HarpyArtCommandlet.generated.h"

/**
 * The harpy's own art (docs/design/harpies.md) from assets/raw/harpy (made in the cloud by tools/harpy) into
 * /Game/Rim3D/Generated/Harpy (not in Git; run it again to make it, after MakeHumanArt): the wings with their levels of detail,
 * sliders and folding clip, where they sit on each of the creator's bodies, and the scale, talon and feather materials. The
 * legs are garments of the bodies (assets/makehuman_limbs.json) and come with the makehuman-garments step.
 *
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=HarpyArt -unattended -nosplash -nullrhi
 */
UCLASS()
class UHarpyArtCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UHarpyArtCommandlet();
	virtual int32 Main(const FString& Params) override;
};
