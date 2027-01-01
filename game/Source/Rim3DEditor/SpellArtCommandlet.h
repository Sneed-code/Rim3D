#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "SpellArtCommandlet.generated.h"

/**
 * The materials of the spells (docs/design/abilities.md, "Spells"), by script, no picture needed; the look itself is written in
 * SpellFxShader.h and can be seen in the cloud with tools/spellfx/preview.js:
 *
 *   M_SpellFire  a ball of fire, marched through inside a sphere
 *   M_SpellBolt  the channel of a lightning bolt, on strips that face the eye
 *
 * -run=SpellArt -AllowCommandletRendering
 */
UCLASS()
class USpellArtCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	USpellArtCommandlet();
	virtual int32 Main(const FString& Params) override;
};
