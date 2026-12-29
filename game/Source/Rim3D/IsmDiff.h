#pragma once

#include "CoreMinimal.h"
#include "InstanceDataTypes.h"

class UInstancedStaticMeshComponent;

/**
 * Changes only the instances that differ (docs/design/big-bases.md). Clearing an instanced component and adding all of it
 * again makes Unreal throw away everything it knows about it: its shadow pages, its place in Lumen's light, one physics
 * body for each piece. This keeps the instances that are the same and adds and removes the rest, so placing one wall or
 * dropping one item costs that one thing and not its whole chunk. For any layer drawn from lists of transforms: bases'
 * buildings, wall kits and floors use it; cities can too.
 *
 * Instances keep no order, so a component whose instances are moved by their index must not be used with this.
 */
struct FIsmDiff
{
	/** What one change did. */
	struct FResult
	{
		int32 Kept = 0;
		int32 Added = 0;
		int32 Removed = 0;
	};

	/**
	 * Makes `Component` hold exactly `Transforms` (in its own space). `Values`, if given, is one number for each instance,
	 * put in its custom data at `ValueIndex`; `Seconds` is another, put at `SecondIndex`. With `Bases.Incremental 0` it clears and adds everything, as before.
	 */
	FResult Apply(UInstancedStaticMeshComponent& Component, const TArray<FTransform>& Transforms, const TArray<float>* Values = nullptr, int32 ValueIndex = 0,
		const TArray<float>* Seconds = nullptr, int32 SecondIndex = 0);

	/** Forgets what it knows, for a component cleared or filled by someone else; the next Apply fills it afresh. */
	void Reset() { Held.Reset(); }

	/** A component and what keeps count of its instances, for whoever moves them for a while (FGravityFlex) and puts them back. */
	struct FHeld
	{
		UInstancedStaticMeshComponent* Component = nullptr;
		const FIsmDiff* Diff = nullptr;
	};
	/** The instances it put there. */
	void GetIds(TArray<FPrimitiveInstanceId>& Out) const
	{
		for (const auto& Pair : Held)
		{
			Out.Append(Pair.Value.GetData(), Pair.Value.Num());
		}
	}

	/** Bases.Incremental: 0 redraws bases the way they were before, for measuring (the `bigbase` smoke test). */
	static bool IsOn();

	/** One number for a whole list, to tell whether it changed at all. */
	static uint64 HashOf(const TArray<FTransform>& Transforms, const TArray<float>* Values = nullptr, const TArray<float>* Seconds = nullptr);

private:
	/** The instances now in the component, by what they are (the same thing twice in one place: two ids). */
	TMap<uint64, TArray<FPrimitiveInstanceId, TInlineAllocator<1>>> Held;
};
