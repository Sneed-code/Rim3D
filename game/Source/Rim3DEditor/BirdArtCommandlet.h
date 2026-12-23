#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "BirdArtCommandlet.generated.h"

/**
 * Imports the background birds (docs/design/birds.md): every pose tools/animals/bird_prep.py wrote for the kinds in
 * assets/bird_art.json becomes a static mesh /Game/Rim3D/Generated/Birds/<kind>/SM_Bird_<kind>_<pose>, all with one
 * material, M_Bird_<kind>, made from the model's own picture and ready for instances (not in Git; run again to make them):
 *
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=BirdArt -unattended -nosplash -nullrhi
 */
UCLASS()
class UBirdArtCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UBirdArtCommandlet();
	virtual int32 Main(const FString& Params) override;
};
