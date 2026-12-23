#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "LampArtCommandlet.generated.h"

/**
 * Makes what every lamp is drawn with (docs/design/lamps.md), into /Game/Rim3D/Generated/Lamps (not in Git; run this again to
 * make it): the kit's three textures, MPC_Lamps and M_RimLamp, whose lens is LampShader.hlsl.
 *
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=LampArt -kit=<folder with T_RimLamp_BaseColor.png, _Normal.png and _ORM.png>
 *
 * It has to run before the steps that import models: they put M_RimLamp on every slot named RimLamp (LampArt.h).
 */
UCLASS()
class ULampArtCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	ULampArtCommandlet();
	virtual int32 Main(const FString& Params) override;
};
