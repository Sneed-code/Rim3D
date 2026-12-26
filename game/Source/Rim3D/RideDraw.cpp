#include "RideDraw.h"

#include "AnimalActor.h"
#include "AnimalSubsystem.h"
#include "FightSubsystem.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

#include "Engine/World.h"

namespace
{
	// How far a back turns in the saddle; past it the arms take the rest.
	constexpr float RideTwistMaxDeg = 115.0f;
}

bool RideDraw::Rides(const colony::ThingView& View)
{
	return View.riding != 0 || View.mount != colony::kNoEntity;
}

bool RideDraw::HasGunUp(const UWorld& World, const USimSubsystem& Bridge, const colony::ThingView& View)
{
	if (!Rides(View) || View.climbing != 0 || !View.weapon.valid() || !Bridge.GetSim() || !Bridge.GetDefs() || !Bridge.GetDefs()->get(View.weapon).has("verbs") ||
		!Bridge.GetSim()->riding().shootsOwnGun(View.id))
	{
		return false;
	}
	const UProtagonistSubsystem* Protagonist = World.GetSubsystem<UProtagonistSubsystem>();
	if (Protagonist && Protagonist->IsDirectMode() && Protagonist->GetControlled() == View.id)
	{
		return true;
	}
	// The last: a colonist under the player's control from above has no fight of its own, but shoots.
	return View.fighting || View.reloading || View.shotReadyIn > 0 || View.fightTarget != colony::kNoEntity;
}

bool RideDraw::GetSeat(const UWorld& World, const USimSubsystem& Bridge, const colony::ThingView& View, UAircraftSubsystem::FRiderSeat& Out)
{
	if (View.riding != 0)
	{
		const UAircraftSubsystem* Air = World.GetSubsystem<UAircraftSubsystem>();
		return Air && Air->GetRiderSeat(View.id, Out);
	}
	if (View.mount == colony::kNoEntity)
	{
		return false;
	}
	const USimAnimalSubsystem* Beasts = World.GetSubsystem<USimAnimalSubsystem>();
	const ASimAnimalActor* Beast = Beasts ? Beasts->FindAnimal(View.mount) : nullptr;
	return Beast && Beast->GetRideSeat(Bridge, Out);
}

float RideDraw::WantedTwist(const UWorld& World, const USimSubsystem& Bridge, const colony::ThingView& View, float SeatYaw)
{
	if (!HasGunUp(World, Bridge, View))
	{
		return 0.0f;
	}
	float Twist = FMath::RadiansToDegrees(View.twist);
	const UProtagonistSubsystem* Protagonist = World.GetSubsystem<UProtagonistSubsystem>();
	if (Protagonist && Protagonist->IsDirectMode() && Protagonist->GetControlled() == View.id)
	{
		const AProtagonistPawn* Player = Protagonist->GetBody();
		const UFightSubsystem* Fight = World.GetSubsystem<UFightSubsystem>();
		const bool bAims = Player && Player->HasGunDrawn() && (Player->GetAimBlend() > 0.05f || (Fight && Fight->IsTurningToShoot()));
		if (!bAims)
		{
			return 0.0f;
		}
		Twist = FMath::FindDeltaAngleDegrees(SeatYaw, static_cast<float>(Player->GetYaw()));
	}
	return FMath::Clamp(Twist, -RideTwistMaxDeg, RideTwistMaxDeg);
}

float RideDraw::MountYaw(const colony::ThingView& Now, const colony::ThingView* Before, float Alpha)
{
	const float To = FMath::RadiansToDegrees(FMath::Atan2(Now.facingY, Now.facingX));
	if (!Before || Before->mountedBy == colony::kNoEntity)
	{
		return To;
	}
	const float From = FMath::RadiansToDegrees(FMath::Atan2(Before->facingY, Before->facingX));
	return FRotator::NormalizeAxis(From + FMath::FindDeltaAngleDegrees(From, To) * Alpha);
}
