#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "LairHideCommandlet.generated.h"

/**
 * Makes what the hive's growth is drawn with (docs/design/insect-lair.md "What the hive grows") out of the square that
 * tools/lairkit/hide_tex.py baked, into /Game/Rim3D/Generated/Lair (not in Git; run this again to make it):
 *
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=LairHide -In=assets/raw/lairhide -unattended -nosplash
 *
 * - M_LairHide: the wet hide on walls, floors and ceilings, laid on from three sides, slime in its hollows;
 * - M_LairFilm: the thin skins between the tendons, worn into holes, with the light behind them coming through.
 * UInsectLairSubsystem gives them, a corner: UV0 = map x, y and UV1.x = z in metres, colour = thickness, rope, slime.
 */
UCLASS()
class ULairHideCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	ULairHideCommandlet();
	virtual int32 Main(const FString& Params) override;
};
