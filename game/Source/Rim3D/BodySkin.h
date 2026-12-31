#pragma once

#include "CoreMinimal.h"

class AActor;
class USceneComponent;

/**
 * The skin of a body as it is drawn this moment, in points: what ice grows on (UFrostSubsystem) and what roots wind about (URootsSubsystem).
 * One rule for everything that has a skeleton: people of any build and what they wear, animals, machines. Costs a few milliseconds: one body a frame.
 */
namespace BodySkin
{
	/** What a point moves with: a bone, or a whole mesh that hangs on the body (`Bone` INDEX_NONE). */
	struct FPart
	{
		TWeakObjectPtr<const USceneComponent> Of;
		int32 Bone = INDEX_NONE;

		/** Where it is now, in the world. False: it has gone. */
		bool Now(FTransform& Out) const;
	};

	struct FPoint
	{
		FVector At;      // cm, in the space asked for
		int32 Part = 0;  // of the list of parts
	};

	/** Every place of it once, none farther from the next than about twice `CellCm`. `bHeld`: also what it holds or has on its back. */
	void Take(const AActor& Whose, const FTransform& Space, double CellCm, bool bHeld, TArray<FPoint>& OutPoints, TArray<FPart>& OutParts);
}
