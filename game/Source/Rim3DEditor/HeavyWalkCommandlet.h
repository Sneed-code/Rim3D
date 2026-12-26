#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "HeavyWalkCommandlet.generated.h"

/**
 * Makes the slow, heavy walk of the very big animals (docs/design/big-animals.md "The heavy walk") for every model in
 * assets/animal_art.json with a `heavyWalk` block and an `assets` block: the walk is worked out by the sim plugin's
 * makeHeavyWalk from the model's own skeleton and saved as /Game/Rim3D/Generated/HeavyWalk/<model>_HeavyWalk. The pack's own
 * assets are not touched. The log says how far a standing foot slides (it should not) and which bones it took for the feet.
 *
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=HeavyWalk -unattended -nosplash -nullrhi
 */
UCLASS()
class UHeavyWalkCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UHeavyWalkCommandlet();
	virtual int32 Main(const FString& Params) override;
};
