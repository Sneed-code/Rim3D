#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "SolidShapesCommandlet.generated.h"

/**
 * Real collision from every building's own model (docs/design/solids.md):
 *
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=SolidShapes -Collision -nullrhi
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=SolidShapes -Out=<repo>/data/defs/Solids/Solids.json -nullrhi
 *
 * For each Things def of category Building with a visual.mesh, the mesh is split into a handful of tight convex pieces
 * (Unreal's own convex decomposition, UE::Geometry::FConvexDecomposition3, the one the editor's "auto convex collision"
 * tool uses). -Collision writes the pieces into the mesh as its simple collision and saves it, so physics bodies (bodies,
 * gibs, loose things) bounce off the drawn shape (the art step `solid-shapes` does this after every import). -Out writes the
 * same pieces, turned into the def's frame (metres, facing north, origin at the footprint's centre on the ground), as the
 * Solids defs the sim walks and topples by; that file is committed. -Only=A,B does only those defs (a model batch adds
 * its new ones and keeps the rest of the file: the old entries are read back and kept).
 */
UCLASS()
class USolidShapesCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	USolidShapesCommandlet();
	virtual int32 Main(const FString& Params) override;
};
