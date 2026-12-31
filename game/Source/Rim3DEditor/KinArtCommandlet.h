#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "KinArtCommandlet.generated.h"

/**
 * The animal kin's own art (docs/design/kin.md) into /Game/Rim3D/Generated/Kin (not in Git; run it again to make it, after
 * MakeHumanArt): the coats' masks from assets/raw/kin, and from game/Saved/Kin (tools/kin/build_parts.py) the hair tiles and, for
 * every kin and creator body, the mesh of ears, teeth, claws, whiskers, tail and locks on that body's skeleton with its levels of
 * detail, plus the two materials they wear. The heads, hands and feet are shapes of the bodies (tools/makehuman/mh_kin.py) and the
 * coat itself is in the bodies' skin (KinMaterials.h); both come with MakeHumanArt.
 *
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=KinArt -unattended -nosplash -nullrhi
 */
UCLASS()
class UKinArtCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UKinArtCommandlet();
	virtual int32 Main(const FString& Params) override;
};
