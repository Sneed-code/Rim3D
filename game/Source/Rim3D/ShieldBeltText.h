#pragma once

#include "CoreMinimal.h"

#include "ColonySim/Snapshot.h"

/** A worn shield belt's charge in words (docs/design/shield-belts.md): the same on every panel that shows it. */
namespace ShieldBeltText
{
	/** "24 / 33", or why there is no field and how long until there is. `bLong` with a word of what to do about it. */
	inline FString Charge(const colony::ThingView& View, bool bLong)
	{
		if (View.beltBroken)
		{
			const int32 Seconds = FMath::CeilToInt32(View.beltSeconds);
			return FString::Printf(TEXT("%s %d:%02d"), bLong ? TEXT("Recharging, back in") : TEXT("Back in"), Seconds / 60, Seconds % 60);
		}
		const FString Left = FString::Printf(TEXT("%d / %d"), FMath::CeilToInt32(View.beltFill * View.beltHolds), FMath::RoundToInt32(View.beltHolds));
		return View.beltUp ? Left : Left + (bLong ? TEXT("  (down: hold a melee weapon or nothing)") : TEXT(" (down)"));
	}
}
