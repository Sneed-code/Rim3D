#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "BreakArtCommandlet.generated.h"

/**
 * Realistic destruction (docs/design/breakage.md): the art step `breakables` runs this around tools/breakage/fracture.py.
 *
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=BreakArt -Materials -Export -nullrhi   (before Blender)
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=BreakArt -Build -nullrhi               (after Blender)
 *
 * -Materials: imports the inside textures (tools/breakage/inside_textures.py downloads them) and makes M_BreakInside with one
 *   MI_Inside_<id> each (wood end grain, bare steel, foam, circuit board...), and M_BreakOuter for the stuff walls' kits.
 * -Export: writes every building model listed in game/Saved/Breakable/models.json (tools/breakage/list_models.py) to
 *   game/Saved/Breakable/src/<Name>.r3m with its slot textures, small, for Blender to read; a model whose package has not
 *   changed is left alone.
 * -Build: turns each broken model Blender wrote (game/Saved/Breakable/out/<Name>.r3p) into a Chaos geometry collection,
 *   /Game/Rim3D/Generated/Breakable/<Name>/GC_<Name>: one bone per piece, the pieces of a part clustered under it, the parts
 *   under the root; small pieces fade a few seconds after they break off. Only new or changed ones are built.
 * -Only=A,B limits it to those models.
 */
UCLASS()
class UBreakArtCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UBreakArtCommandlet();
	virtual int32 Main(const FString& Params) override;
};
