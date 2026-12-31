#pragma once

// Where a carried weapon rides on the body while it is not in the hands (docs/design/weapon-hold.md "Holsters",
// sneed 2026-11-30: "slung over the back for a rifle / larger gun / 2 hand weapon, right hip for a hand gun or 1 hand
// weapon, the other hip if dual wield"). Placed from the body's own bones every frame, so it follows a lean, a crouch,
// a roll and any body size, and held off the body's surface (the ragdoll's capsules for the torso and hips, grown for a
// heavy build and for armour) by the weapon's own thickness, so it never sinks into the back or the thigh.
// Pure looks: the sim only says which weapons a pawn carries.

#include "CoreMinimal.h"

#include "ColonySim/GearShown.h"
#include "ColonySim/Hold.h"

class USkeletalMeshComponent;

namespace WeaponHolster
{
	/** The four places: across the back (a second long weapon crosses the first, further out), and the two hips. */
	enum class EPlace : uint8
	{
		Back,
		BackCross,
		HipRight,
		HipLeft,
	};

	/** The weapon and both hand goals take the same path. T is already eased by the switch or ready clock. */
	struct FDrawPath
	{
		FTransform Start = FTransform::Identity;
		FVector Arc = FVector::ZeroVector;
		TOptional<FQuat> Via;
		FTransform ToHands(const FTransform& Held, float T) const;
	};

	/** The body this frame (world cm): the chest's frame and how far its back surface is behind the chest point, and
	 *  the hips' frame and how far each side's surface is from the pelvis. */
	struct FBody
	{
		FVector ChestAt = FVector::ZeroVector;
		FVector Up = FVector::UpVector;
		FVector Right = FVector::RightVector;
		FVector Forward = FVector::ForwardVector;
		float BackOut = 14.0f;
		FVector PelvisAt = FVector::ZeroVector;
		FVector HipUp = FVector::UpVector;
		FVector HipRight = FVector::RightVector;
		FVector HipForward = FVector::ForwardVector;
		float HipOutRight = 17.0f;
		float HipOutLeft = 17.0f;
		/** The body's size (its bones' scale): fixed offsets below are for the 1.80 m man. */
		float Scale = 1.0f;
		/** True when the torso's surface came from the ragdoll's capsules (false: fixed guesses from the bones). */
		bool bMeasured = false;
	};

	/**
	 * Measures the body from its bones (pelvis, spine, thighs, upper arms). `Weight` is the looks' build (-1 thin to 1
	 * heavy), `TorsoBulkCm` and `HipBulkCm` what worn armour and coats add over the skin. False without those bones
	 * (the old fixed holsters are used then).
	 */
	bool MeasureBody(const USkeletalMeshComponent& Mesh, const FVector& ActorForward, float Weight, float TorsoBulkCm, float HipBulkCm, FBody& Out);

	/** How far the body's skin on one bone reaches along a direction (world cm, a dot product with it): its own physics
	 *  asset, else the ragdoll's. False without a shape on that bone. */
	bool ReachOf(const USkeletalMeshComponent& Mesh, const TCHAR* Bone, const FVector& Direction, double& OutReach);

	/** A shield flat on the back (world, scale `Size`): the plate against the body's surface, its straps behind it out of
	 *  sight, upright along the spine. */
	FTransform PlaceShield(const FBody& Body, const colony::ShieldFit& Fit, float Size);

	/** How far a shield on the back stands out from the body's surface (cm): a long weapon goes over it. */
	float ShieldOut(const colony::ShieldFit& Fit, float Size);

	/** Two-handed (rifles, two-handed blades, spears, launchers), a bow, or a one-handed pole over 1.25 m: on the back;
	 *  every other one-handed weapon on a hip. */
	bool IsBackWeapon(const colony::WeaponHold& Hold, const FBox& LocalBounds, float Size);

	/**
	 * The weapon's transform (world, scale `Size`) at a place. `LocalBounds` is its mesh's box (unscaled), `bGun` points
	 * the muzzle up on the back and down in a hip holster, a blade goes hilt up. `ExtraOut` pushes it further from the
	 * body (cm): a slung shield under it, or the first weapon under a crossed second one.
	 */
	FTransform Place(const FBody& Body, EPlace Where, const FBox& LocalBounds, float Size, const colony::WeaponHold& Hold, bool bGun, float ExtraOut);

	/** How thick the weapon lies against the body at its place (cm, its thinnest side): the next one out goes past it. */
	float Thickness(const FBox& LocalBounds, float Size);

	/** The bone a holstered weapon at this place rides on, so it moves with the body between updates. */
	FName RideBone(EPlace Where);
}
