#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "WildFireArtCommandlet.generated.h"

/**
 * The three materials of the wild fire, by script, into the plugin's own Content folder. What they do is in Shaders/Private/WildFireLook.ush.
 *
 *   M_WildFire       all flames, smoke and burnt ground, marched through in one box
 *   M_WildFlame      one flame by itself (a torch, a campfire)
 *   M_WildFireEmber  a glowing speck
 *
 * -run=WildFireArt -AllowCommandletRendering
 */
UCLASS()
class UWildFireArtCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UWildFireArtCommandlet();
	virtual int32 Main(const FString& Params) override;
};
