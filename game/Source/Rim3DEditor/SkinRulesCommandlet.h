#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "SkinRulesCommandlet.generated.h"

/**
 * "Skin rules" (docs/design/skin-rules.md, sneed 2026-12-23): nails, creases, palm lines, veins, redness, freckles, moles,
 * body hair, age lines and a little sheen for every MakeHuman pawn, on any body, age and skin tone. Brings the four shared
 * textures of tools/makehuman/skin_rules.py (game/Saved/SkinRules) in as T_MH_SkinRules_* and puts the rules
 * into the skin material every pawn wears (M_MH_SkinDetail), under its tattoos, dents, wetness and blood. The bodies are not
 * touched, so this step is short; it can run any number of times and must run again when MakeHumanArt has made the skin
 * material anew. It also sets each base's muscle_normal.png (when there is one beside its FBX) on its skins.
 *
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=SkinRules -unattended -nosplash -nullrhi
 */
UCLASS()
class USkinRulesCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	USkinRulesCommandlet();
	virtual int32 Main(const FString& Params) override;
};
