#pragma once

#include "CoreMinimal.h"

#include "ColonySim/HandHolds.h"

class ASimPawnActor;
class USkeletalMeshComponent;
namespace colony { class DefDatabase; struct MotionBook; struct MotionTake; struct WorkMotion; }

/**
 * Small things held that go to the face: a smoke, a pipe, a bottle, a cup, an injector (docs/design/smoking.md). Which way each is
 * held is colony::holds' rule; what the thing is stands in WorkTools.json `motionTools`. World, cm.
 */
namespace FaceHold
{
	struct FThing
	{
		colony::holds::Hold Hold = colony::holds::Hold::None;
		colony::holds::Goal Goal = colony::holds::Goal::Lips;
		double Thick = 1.0;                       // cm, half as wide where the hand goes round it
		FVector Meets = FVector::ZeroVector;      // the point of it that meets the lips, in its own axes
		FVector Lit = FVector::ZeroVector;        // the lit end
		bool bLit = false;
		bool bHose = false;                       // a hose runs from `From` to its Tail
		FVector Tail = FVector::ZeroVector;
		bool bGone = false;                       // swallowed: no longer in the hand after it has been there
		FVector Far = FVector::ZeroVector;        // its end away from the face: where the other hand's thing goes
		bool bFlame = false;                      // burns at `Meets`: a lighter
	};

	/** The row this one has of it: a pipe is the one of `looks` that is theirs. */
	RIM3D_API std::string RowFor(const colony::DefDatabase* Defs, const std::string& Tool, uint32 Who);

	/** The thing of this name, false when it isn't one that goes to the face. */
	RIM3D_API bool Of(const colony::DefDatabase* Defs, const std::string& Tool, FThing& Out);

	/** A hand as it is drawn now; false while it isn't. */
	RIM3D_API bool HandOf(const ASimPawnActor& Actor, bool bRight, colony::holds::Hand& Out);

	struct FPlaced
	{
		FTransform Thing;
		FVector Meets = FVector::ZeroVector;  // its point for the lips now
		FVector Goal = FVector::ZeroVector;   // where that should be
	};
	/** How this body holds it with its right hand now; `Near` 1 at the face, 0 away from it. False without a drawn hand and mouth. */
	RIM3D_API bool Place(const ASimPawnActor& Actor, const FThing& Thing, float Near, FPlaced& Out, bool bRight = true);

	/** What a take has in the right hand: its own `tool`, else the motion's. */
	RIM3D_API const std::string& ToolOf(const colony::WorkMotion& Motion, const colony::MotionTake& Take);

	/** 1 while that thing is where it is brought to (the lips, or the partner's smoke for a light), 0 away from it. */
	RIM3D_API float NearOf(const colony::MotionTake& Take, float Time);

	/** The far end of what this one has in the right hand now: where somebody else's lighter goes. */
	RIM3D_API bool EndOf(const ASimPawnActor& Actor, const colony::DefDatabase* Defs, const colony::MotionBook& Book, uint32 Who, FVector& Out);

	struct FOther
	{
		std::string Row;     // WorkTools.json motionTools
		FThing Thing;
		FPlaced Placed;
		float Near = 0.0f;   // 1 at the far end of the first thing
	};
	/** What the other hand has at this moment of the clip (the take's `other`); its goal is the far end of the first thing. */
	RIM3D_API bool PlaceOther(const ASimPawnActor& Actor, const colony::DefDatabase* Defs, const colony::MotionTake& Take, float Time, uint32 Who, const FThing& First,
		const FPlaced& FirstPlaced, FOther& Out);
}
