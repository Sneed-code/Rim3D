#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "SolidShapesCommandlet.generated.h"

/**
 * Every standing thing's real shape, measured from its own model (docs/design/solids.md):
 *
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=SolidShapes -Collision -nullrhi            (the solid-shapes art step)
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=SolidShapes -Collision -Out=<repo>/data/defs/Solids/Solids.json -nullrhi
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=SolidShapes -Check -nullrhi                 (fails, 3, if Git's file is stale)
 *
 * For each Things def of category Building with a visual.mesh (doors, gates, stairs, traps and the like aside), the model as
 * the game shows it standing (its mesh plus its moving parts where their held clips leave them) is hashed (FNV-1a 64 over
 * its triangles and how its def places it) and, if no shape on record has that hash, measured again: split into a handful
 * of tight convex pieces (UE::Geometry::FConvexDecomposition3), or for a walk-in model (walkOn) gridded into floor heights
 * and boxes of what stands in the way. -Collision writes the pieces into the mesh as its simple collision. -Out writes the
 * shapes, in the def's frame, into that file (Git's; -Force measures every model). Without -Out the step writes the
 * shapes it measured into data/local/Solids/Solids.json (not in Git), which the sim uses instead of Git's file while
 * Git's file is unchanged, so a model replaced under the same name is never left with its old shape.
 * -Only=A,B does only those defs.
 */
UCLASS()
class USolidShapesCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	USolidShapesCommandlet();
	virtual int32 Main(const FString& Params) override;
};
