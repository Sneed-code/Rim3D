#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "WetLeftoversCommandlet.generated.h"

/**
 * Takes an old wet look out of every generated material that its own commandlet built again round it (the lair's hide and film,
 * PC 2027-01-01). Such a material isn't wet any more, yet WetLook refused it or counted it as done. Runs before WetLook, which then
 * lays the look afresh.
 *
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=WetLeftovers -unattended -nosplash -nullrhi
 *
 * A commandlet of its own, because the people's bodies are made again with every change to WetLookCommandlet.cpp.
 */
UCLASS()
class UWetLeftoversCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UWetLeftoversCommandlet();
	virtual int32 Main(const FString& Params) override;
};
