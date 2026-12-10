#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "LiveFireArtCommandlet.generated.h"

/**
 * Live 3D fire (sneed 2026-12-10: "i really wanna see what niagara can pull off"; docs/design/live-fire.md), art step
 * live-fire:
 *
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=LiveFireArt -unattended -nosplash
 *
 * Copies the Niagara Fluids 3D gas templates listed in assets/live_fire.json into /Game/Rim3D/Generated/LiveFire (not in
 * Git), sets the template constants the file names ("set": name -> number, bool or [x, y, z(, w)]), compiles them and
 * saves them. It also writes game/Saved/LiveFire/dump_<name>.txt: every user parameter, renderer, material and constant
 * of each system, so the constants worth tuning can be found by name. Always made again.
 */
UCLASS()
class ULiveFireArtCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	ULiveFireArtCommandlet();
	virtual int32 Main(const FString& Params) override;
};
