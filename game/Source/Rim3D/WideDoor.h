#pragma once

#include "CoreMinimal.h"

#include "ColonySim/Map.h"
#include "ColonySim/Snapshot.h"

/**
 * A wide door made of several doors side by side (docs/design/doors.md): the sim moves them as one and names the first one in
 * each (ThingView::doorFirst). What is played or lit once for the whole door asks here.
 */
namespace WideDoor
{
	/** True for the one door of its row that speaks for all (every one-cell door does). */
	inline bool IsFirst(const colony::ThingView& View)
	{
		return View.doorFirst == colony::kNoEntity || View.doorFirst == View.id;
	}

	/** Whether the row runs along y. Asked of its first door; a door on its own goes by its shape. */
	inline bool RunsAlongY(const colony::Map& Map, const colony::Snapshot& Snapshot, const colony::ThingView& First)
	{
		if (First.doorCount <= 1)
		{
			return First.sizeY > First.sizeX;
		}
		const colony::CellPos Next{FMath::FloorToInt32(First.x + First.sizeX * 0.5f + 0.25f), FMath::FloorToInt32(First.y), First.level};
		const colony::Entity Beside = Map.inBounds(Next) ? Map.buildingAt(Next) : colony::kNoEntity;
		const colony::ThingView* View = Beside != colony::kNoEntity ? Snapshot.find(Beside) : nullptr;
		return !(View && View->doorFirst == First.id && View->id != First.id);
	}

	/** The middle of the row in the sim's metres. */
	inline FVector2f Middle(const colony::ThingView& First, bool bAlongY)
	{
		const float Half = (First.doorCount - 1) * 0.5f;
		return FVector2f(First.x + (bAlongY ? 0.0f : Half * First.sizeX), First.y + (bAlongY ? Half * First.sizeY : 0.0f));
	}
}
