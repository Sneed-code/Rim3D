#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "RaceArtCommandlet.generated.h"

/**
 * The races' own art (docs/design/races.md "The looks") into /Game/Rim3D/Generated/Races (not in Git; run it again to make it, after
 * MakeHumanArt and KinArt): the skin sheets from assets/mh_races and, from game/Saved/Races (tools/races/build_parts.py), for every race
 * and creator body the mesh of horns, tusks, claws, tail and fur on that body's skeleton with its levels of detail, plus the material of
 * the solid pieces. The fur wears the kin's materials. The heads, bodies, hands and feet are shapes of the bodies (tools/makehuman/
 * mh_races.py) and the skin is in the bodies' own material (RaceMaterials.h); both come with MakeHumanArt.
 *
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=RaceArt -unattended -nosplash -nullrhi
 */
UCLASS()
class URaceArtCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	URaceArtCommandlet();
	virtual int32 Main(const FString& Params) override;
};
