#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "CreatorHairCommandlet.generated.h"

/**
 * Writes the strands of the MetaHuman Creator's hair styles (assets/metahuman_hair.json) to game/Saved/MetaHumanHair for
 * tools/makehuman/grow_hair.py. A file that isn't a head of hair is written again; one that can't be fails the step.
 *
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=CreatorHair -unattended -nosplash -nullrhi [-force]
 *
 * Runs before ScanSkin -Hair, which then finds every strands file there and only adds the head they were made on. ScanSkin's own
 * strands are wrong (pr-lessons 128). It is left as it is because the skin, the bodies and all that follows are made again with it:
 * take its strands out the next time ScanSkinCommandlet.cpp changes anyway.
 */
UCLASS()
class UCreatorHairCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UCreatorHairCommandlet();
	virtual int32 Main(const FString& Params) override;
};
