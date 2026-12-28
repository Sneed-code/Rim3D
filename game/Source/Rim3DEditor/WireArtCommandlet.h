#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "WireArtCommandlet.generated.h"

/**
 * Makes what every hanging power wire is drawn with (docs/design/power-wires.md), into /Game/Rim3D/Generated/Wires (not in
 * Git; run this again to make it): the stranded copper's three textures, M_PowerWire, whose bending is WireShader.hlsl, and
 * SM_PowerWire, one straight wire a metre long.
 *
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=WireArt -maps=<folder with T_PL_Wire_BaseColor.png, _Normal.png and _ORM.png>
 *
 * After FoliageMaterials, which makes the wind's collection (MPC_Wind). The poles and fittings are ordinary models
 * (assets/codex_art.json, tools/powerlines).
 */
UCLASS()
class UWireArtCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UWireArtCommandlet();
	virtual int32 Main(const FString& Params) override;
};
