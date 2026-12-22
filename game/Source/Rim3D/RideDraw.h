#pragma once

#include "CoreMinimal.h"

#include "AircraftSubsystem.h"

#include "ColonySim/Entity.h"

class USimSubsystem;
class UWorld;
namespace colony { struct ThingView; }

/**
 * Drawing pawns that ride (docs/design/riding.md "On screen"): where a rider sits on a horse or in a vehicle, whether its
 * hands are on the reins or on its gun, and how far its body is turned round to shoot.
 */
namespace RideDraw
{
	/** On an animal or any seat of a machine. */
	bool Rides(const colony::ThingView& View);

	/** The rider's gun is in its hands: it may shoot from where it sits, holds a gun, and is fighting (or is the player). */
	bool HasGunUp(const UWorld& World, const USimSubsystem& Bridge, const colony::ThingView& View);

	/** The seat this frame, on an animal (its back as its clip moves it) or a machine. False if there is none to draw. */
	bool GetSeat(const UWorld& World, const USimSubsystem& Bridge, const colony::ThingView& View, UAircraftSubsystem::FRiderSeat& Out);

	/** Degrees the rider wants its chest turned from the way the seat points: toward the view for a player that aims, toward
	 *  its target for the rest, within what a back can do. */
	float WantedTwist(const UWorld& World, const USimSubsystem& Bridge, const colony::ThingView& View, float SeatYaw);

	/** The way a ridden animal points this frame: the sim's heading between two steps. The animal and its rider both use it,
	 *  so neither lags the other whichever is drawn first. */
	float MountYaw(const colony::ThingView& Now, const colony::ThingView* Before, float Alpha);
}
