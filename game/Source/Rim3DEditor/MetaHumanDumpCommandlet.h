#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "MetaHumanDumpCommandlet.generated.h"

/**
 * Writes what the MetaHuman eyes and expressions work needs (docs/design/makehuman.md, "MetaHuman eyes and
 * expressions") to game/Saved/MetaHumanDump, read only, nothing saved into the project:
 * - eye_material.txt: the MetaHuman eye material's node graph (every node, its caption and where its inputs come from)
 *   and the material functions it calls, so the eye can be fitted to MakeHuman's eyeballs;
 * - expressions.json: MetaHuman's template face animations (expression loops and poses) as curves sampled at 30 per
 *   second, and the ARKit mapping pose asset (each ARKit shape as MetaHuman face controls), so
 *   tools/makehuman/mh_expressions.py can turn them into ARKit curves for our faces.
 *
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=MetaHumanDump -unattended -nosplash -nullrhi
 */
UCLASS()
class UMetaHumanDumpCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UMetaHumanDumpCommandlet();
	virtual int32 Main(const FString& Params) override;
};
