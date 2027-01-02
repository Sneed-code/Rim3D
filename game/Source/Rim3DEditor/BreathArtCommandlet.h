#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "BreathArtCommandlet.generated.h"

/**
 * Makes what breathed-out smoke is drawn with (docs/design/smoking.md) into /Game/Rim3D/Generated/Breath (not in Git):
 *
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=BreathArt -unattended -nosplash -nullrhi [-force]
 *
 * - T_BreathSmoke: sixteen soft rounds full of threads (BreathPicture.h).
 * - M_BreathSmoke: a lit, see-through round that faces the camera, soft where it meets a face, a hand or a wall by a
 *   distance of its own, and thin right before the camera. Per instance: BreathFxData.
 * - M_BreathEmber: the glow of a lit end.
 */
UCLASS()
class UBreathArtCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UBreathArtCommandlet();
	virtual int32 Main(const FString& Params) override;
};
