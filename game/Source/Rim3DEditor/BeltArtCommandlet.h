#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "BeltArtCommandlet.generated.h"

/**
 * Makes what force fields and worn shield belts are drawn with (docs/design/field-bubble.md, shield-belts.md), into
 * /Game/Rim3D/Generated/Belts (not in Git; run this again to make it): M_FieldBubble, whose whole code is
 * FieldBubbleShader.hlsl, on the ball SM_FieldBubble, and the strap's webbing M_ShieldBeltWeb.
 *
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=BeltArt -maps=<folder with T_ShieldBeltWeb_BaseColor.png, _Normal.png and _ORM.png>
 *
 * The belts' generators and pods are ordinary models (assets/codex_art.json, tools/shieldbelt).
 */
UCLASS()
class UBeltArtCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UBeltArtCommandlet();
	virtual int32 Main(const FString& Params) override;
};
