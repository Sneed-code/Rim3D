#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "MindArtCommandlet.generated.h"

/**
 * The materials of telekinesis (docs/design/abilities.md, "What you see"), all by script, no picture needed:
 *
 *   M_MindOutline  a post process: a fine line round what the aim marks with a custom stencil (MindArtData.h)
 *   M_MawOutline   the same for who and what stands in a starless maw: red, green, yellow (USpellSightSubsystem)
 *   M_MindField    bent air round what a mind holds: refraction only, nothing painted, on a sphere
 *   M_MindDot      the flight path's points and the landing ring, unlit
 *
 * -run=MindArt -AllowCommandletRendering
 */
UCLASS()
class UMindArtCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UMindArtCommandlet();
	virtual int32 Main(const FString& Params) override;
};
