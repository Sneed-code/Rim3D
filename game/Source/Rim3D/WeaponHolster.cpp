#include "WeaponHolster.h"

#include "Components/SkeletalMeshComponent.h"
#include "HAL/IConsoleManager.h"
#include "Engine/SkeletalMesh.h"
#include "PhysicsEngine/AggregateGeom.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "UObject/StrongObjectPtr.h"

#include <initializer_list>

namespace
{
	// The ragdoll's physics asset (ASimPawnActor::StartRagdoll): its capsules are the body's surface, near enough. The
	// pawns' skeleton is the same, so the capsules ride on our bones even before the pawn ever falls.
	const TCHAR* const HolsterBodyAssetPath = TEXT("/Game/Characters/UEFN_Mannequin/Rigs/PA_UEFN_Mannequin.PA_UEFN_Mannequin");

	// The gap between the body's surface (with its clothes) and the weapon's side, cm: a sling or a holster holds it this
	// close. Clothes on the skin add a little.
	constexpr float HolsterGapCm = 2.5f;
	// A shield on the back lies closer still, its middle this far under the top of the chest.
	constexpr float HolsterShieldGapCm = 0.5f;
	constexpr float HolsterShieldDownCm = 8.0f;
	// A heavy build's back and hips stand out further than the ragdoll's capsules; a thin one a little less (cm at 1.0).
	constexpr float HolsterHeavyBackCm = 5.0f;
	constexpr float HolsterThinBackCm = 1.5f;
	constexpr float HolsterHeavyHipCm = 4.0f;
	// Without the capsules: the back this far behind the chest point, the hips this far out from the pelvis (1.80 m man).
	constexpr float HolsterGuessBackCm = 14.0f;
	constexpr float HolsterGuessHipCm = 17.0f;
	// A long weapon slung diagonally across the back (degrees from straight up), muzzle or hilt over the right shoulder;
	// a second one crosses it over the left.
	constexpr float HolsterBackSlantDeg = 28.0f;
	// Its lower end never hangs further than this below the pelvis (cm), so a long gun doesn't knock the back of the knees.
	constexpr float HolsterBackLowestCm = 22.0f;
	// Hips: a pistol's top this far above the pelvis bone with its muzzle down and a touch back; a blade's hilt higher,
	// leaning forward so the blade runs down behind the leg.
	constexpr float HolsterPistolTopCm = 4.0f;
	constexpr float HolsterPistolLeanDeg = 8.0f;
	constexpr float HolsterBladeTopCm = 14.0f;
	constexpr float HolsterBladeLeanDeg = 24.0f;
	// A long blade on a hip leans further, hilt forward and tip back like a sword in a scabbard, so its tip stays no lower
	// than this under the pelvis (cm: about the knee) instead of hanging into the ground (a plasma sword).
	constexpr float HolsterHipLowestCm = 40.0f;
	constexpr float HolsterHipMaxLeanDeg = 65.0f;
	// Behind the side line of the hip so the hanging hand and a walking arm pass in front of it (cm).
	constexpr float HolsterHipBackCm = 3.0f;
	// A one-handed weapon goes on a hip (sneed: "right hip for hand gun or 1 hand weapon"), however long its blade (a
	// plasma sword or gladius hangs at the hip like a scabbard); only one longer than this (cm, as drawn: a pole) goes on
	// the back, where it can't drag on the ground.
	constexpr float HolsterBackLengthCm = 125.0f;
	// A pole this long goes point up on the back (a spear), a shorter two-handed blade hilt up.
	constexpr float HolsterPoleLengthCm = 150.0f;

	TAutoConsoleVariable<int32> GHolsterOwnBody(TEXT("Weapons.HolsterOwnBody"), 1,
		TEXT("1: holstered weapons lie on the body's own physics asset (fitted to its skin); 0: on the mannequin ragdoll's capsules."));

	const UPhysicsAsset* HolsterBodyAsset()
	{
		static TStrongObjectPtr<UPhysicsAsset> Asset;
		static bool bTried = false;
		if (!bTried)
		{
			bTried = true;
			Asset.Reset(LoadObject<UPhysicsAsset>(nullptr, HolsterBodyAssetPath));
		}
		return Asset.Get();
	}

	/** How far the body's capsules on these bones reach along `Direction` (world cm, a dot product with it). */
	bool HolsterSupport(const USkeletalMeshComponent& Mesh, const UPhysicsAsset& Asset, std::initializer_list<const TCHAR*> Bones, const FVector& Direction, double& OutReach)
	{
		bool bAny = false;
		OutReach = -1.0e9;
		for (const TCHAR* BoneName : Bones)
		{
			const int32 BodyIndex = Asset.FindBodyIndex(FName(BoneName));
			const int32 BoneIndex = Mesh.GetBoneIndex(FName(BoneName));
			if (BodyIndex == INDEX_NONE || BoneIndex == INDEX_NONE || !Asset.SkeletalBodySetups.IsValidIndex(BodyIndex) || !Asset.SkeletalBodySetups[BodyIndex])
			{
				continue;
			}
			const FTransform Bone = Mesh.GetBoneTransform(BoneIndex);
			const double Scale = Bone.GetMaximumAxisScale();
			const FKAggregateGeom& Geom = Asset.SkeletalBodySetups[BodyIndex]->AggGeom;
			for (const FKSphylElem& E : Geom.SphylElems)
			{
				const FVector Centre = Bone.TransformPosition(E.Center);
				const FVector Axis = Bone.TransformVectorNoScale(E.Rotation.RotateVector(FVector::UpVector)).GetSafeNormal();
				OutReach = FMath::Max(OutReach, FVector::DotProduct(Centre, Direction) + Scale * (0.5 * E.Length * FMath::Abs(FVector::DotProduct(Axis, Direction)) + E.Radius));
				bAny = true;
			}
			for (const FKTaperedCapsuleElem& E : Geom.TaperedCapsuleElems)
			{
				const FVector Centre = Bone.TransformPosition(E.Center);
				const FVector Axis = Bone.TransformVectorNoScale(E.Rotation.RotateVector(FVector::UpVector)).GetSafeNormal();
				OutReach = FMath::Max(OutReach, FVector::DotProduct(Centre, Direction) +
					Scale * (0.5 * E.Length * FMath::Abs(FVector::DotProduct(Axis, Direction)) + FMath::Max(E.Radius0, E.Radius1)));
				bAny = true;
			}
			for (const FKSphereElem& E : Geom.SphereElems)
			{
				OutReach = FMath::Max(OutReach, FVector::DotProduct(Bone.TransformPosition(E.Center), Direction) + Scale * E.Radius);
				bAny = true;
			}
			for (const FKBoxElem& E : Geom.BoxElems)
			{
				const FQuat Turn = Bone.GetRotation() * E.Rotation.Quaternion();
				const double Reach = 0.5 * (E.X * FMath::Abs(FVector::DotProduct(Turn.GetAxisX(), Direction)) + E.Y * FMath::Abs(FVector::DotProduct(Turn.GetAxisY(), Direction)) +
					E.Z * FMath::Abs(FVector::DotProduct(Turn.GetAxisZ(), Direction)));
				OutReach = FMath::Max(OutReach, FVector::DotProduct(Bone.TransformPosition(E.Center), Direction) + Scale * Reach);
				bAny = true;
			}
		}
		return bAny;
	}

	/** The rotation that takes local axis A to world W1 and local B (at right angles to A) as near W2 as it can go. */
	FQuat HolsterTurn(const FVector& LocalA, const FVector& LocalB, const FVector& WorldA, const FVector& WorldB)
	{
		const FVector A = LocalA.GetSafeNormal();
		const FVector B = (LocalB - A * FVector::DotProduct(LocalB, A)).GetSafeNormal();
		const FVector WA = WorldA.GetSafeNormal();
		const FVector WB = (WorldB - WA * FVector::DotProduct(WorldB, WA)).GetSafeNormal();
		const FMatrix Local(A, B, FVector::CrossProduct(A, B), FVector::ZeroVector);
		const FMatrix World(WA, WB, FVector::CrossProduct(WA, WB), FVector::ZeroVector);
		// Row vectors (Unreal): local coordinates in A, B, AxB, then out along the world's.
		return FQuat(Local.GetTransposed() * World).GetNormalized();
	}

	/** The box's longest local axis (0 X, 1 Y, 2 Z) and its thinnest of the other two. */
	void HolsterAxes(const FBox& Box, int32& OutLong, int32& OutThin)
	{
		const FVector Size = Box.GetSize();
		OutLong = Size.X >= Size.Y && Size.X >= Size.Z ? 0 : (Size.Y >= Size.Z ? 1 : 2);
		const int32 A = (OutLong + 1) % 3;
		const int32 B = (OutLong + 2) % 3;
		OutThin = Size[A] <= Size[B] ? A : B;
	}

	FVector HolsterAxis(int32 Index)
	{
		return Index == 0 ? FVector::ForwardVector : (Index == 1 ? FVector::RightVector : FVector::UpVector);
	}
}

namespace WeaponHolster
{
	bool MeasureBody(const USkeletalMeshComponent& Mesh, const FVector& ActorForward, float Weight, float TorsoBulkCm, float HipBulkCm, FBody& Out)
	{
		for (const TCHAR* Name : {TEXT("pelvis"), TEXT("spine_01"), TEXT("spine_03"), TEXT("neck_01"), TEXT("thigh_l"), TEXT("thigh_r"), TEXT("upperarm_l"), TEXT("upperarm_r")})
		{
			if (Mesh.GetBoneIndex(FName(Name)) == INDEX_NONE)
			{
				return false;
			}
		}
		const auto At = [&Mesh](const TCHAR* Name) { return Mesh.GetBoneLocation(FName(Name)); };
		const FVector Pelvis = At(TEXT("pelvis"));
		const FVector Spine1 = At(TEXT("spine_01"));
		const FVector Spine3 = At(TEXT("spine_03"));
		const FVector Neck = At(TEXT("neck_01"));
		const FVector Spine4 = Mesh.GetBoneIndex(TEXT("spine_04")) != INDEX_NONE ? At(TEXT("spine_04")) : FMath::Lerp(Spine3, Neck, 0.35);

		// The chest: up the spine, across the shoulders, forward from those (Unreal's X = Y x Z).
		FVector Up = (Neck - Spine1).GetSafeNormal();
		FVector Across = (At(TEXT("upperarm_r")) - At(TEXT("upperarm_l"))).GetSafeNormal();
		if (Up.IsNearlyZero() || Across.IsNearlyZero())
		{
			return false;
		}
		FVector Forward = FVector::CrossProduct(Across, Up).GetSafeNormal();
		if (FVector::DotProduct(Forward, ActorForward) < 0.0)
		{
			Forward = -Forward;
		}
		Out.Up = Up;
		Out.Forward = Forward;
		Out.Right = FVector::CrossProduct(Up, Forward).GetSafeNormal();
		Out.ChestAt = Spine4;

		// The hips: up from the pelvis to the spine, across the thighs.
		FVector HipUp = (Spine3 - Pelvis).GetSafeNormal();
		const FVector HipAcross = (At(TEXT("thigh_r")) - At(TEXT("thigh_l"))).GetSafeNormal();
		FVector HipForward = FVector::CrossProduct(HipAcross, HipUp).GetSafeNormal();
		if (HipForward.IsNearlyZero())
		{
			HipUp = Up;
			HipForward = Forward;
		}
		if (FVector::DotProduct(HipForward, ActorForward) < 0.0)
		{
			HipForward = -HipForward;
		}
		Out.HipUp = HipUp;
		Out.HipForward = HipForward;
		Out.HipRight = FVector::CrossProduct(HipUp, HipForward).GetSafeNormal();
		Out.PelvisAt = Pelvis;

		// The body's size: the ragdoll's capsules grow with the bones' scale; the guesses with the spine's length.
		Out.Scale = FMath::Clamp(static_cast<float>(FVector::Dist(Neck, Pelvis) / 50.0), 0.5f, 1.6f);
		const float Build = Weight >= 0.0f ? Weight * HolsterHeavyBackCm : Weight * HolsterThinBackCm;
		const float HipBuild = FMath::Max(Weight, 0.0f) * HolsterHeavyHipCm;

		Out.bMeasured = false;
		Out.BackOut = HolsterGuessBackCm * Out.Scale;
		Out.HipOutRight = Out.HipOutLeft = HolsterGuessHipCm * Out.Scale;
		// The body's own physics asset first (a MakeHuman body's is fitted to its own skin when it is imported, so a slim
		// woman's back is where her skin is, sneed 2026-12-08 "it floats off the back"), else the mannequin ragdoll's
		// (a big man's capsules). Weapons.HolsterOwnBody 0 always uses the mannequin's.
		const UPhysicsAsset* Own = GHolsterOwnBody.GetValueOnGameThread() != 0 ? Mesh.GetPhysicsAsset() : nullptr;
		double OwnReach = 0.0;
		const bool bOwnBack = Own && HolsterSupport(Mesh, *Own, {TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03"), TEXT("spine_04"), TEXT("spine_05")}, -Forward, OwnReach);
		if (const UPhysicsAsset* Asset = bOwnBack ? Own : HolsterBodyAsset())
		{
			double Reach = 0.0;
			// The back: everything from the buttocks to the shoulder blades a straight weapon could touch.
			if (HolsterSupport(Mesh, *Asset, {TEXT("pelvis"), TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03"), TEXT("spine_04"), TEXT("spine_05"), TEXT("clavicle_l"), TEXT("clavicle_r")}, -Forward, Reach))
			{
				Out.BackOut = FMath::Max(4.0f, static_cast<float>(Reach - FVector::DotProduct(Spine4, -Forward)));
				Out.bMeasured = true;
			}
			if (HolsterSupport(Mesh, *Asset, {TEXT("pelvis"), TEXT("thigh_r")}, Out.HipRight, Reach))
			{
				Out.HipOutRight = FMath::Max(6.0f, static_cast<float>(Reach - FVector::DotProduct(Pelvis, Out.HipRight)));
			}
			if (HolsterSupport(Mesh, *Asset, {TEXT("pelvis"), TEXT("thigh_l")}, -Out.HipRight, Reach))
			{
				Out.HipOutLeft = FMath::Max(6.0f, static_cast<float>(Reach - FVector::DotProduct(Pelvis, -Out.HipRight)));
			}
		}
		Out.BackOut += (Build + TorsoBulkCm) * Out.Scale;
		Out.HipOutRight += (HipBuild + HipBulkCm) * Out.Scale;
		Out.HipOutLeft += (HipBuild + HipBulkCm) * Out.Scale;
		return true;
	}

	bool ReachOf(const USkeletalMeshComponent& Mesh, const TCHAR* Bone, const FVector& Direction, double& OutReach)
	{
		const UPhysicsAsset* Own = GHolsterOwnBody.GetValueOnGameThread() != 0 ? Mesh.GetPhysicsAsset() : nullptr;
		if (Own && HolsterSupport(Mesh, *Own, {Bone}, Direction, OutReach))
		{
			return true;
		}
		const UPhysicsAsset* Shared = HolsterBodyAsset();
		return Shared && HolsterSupport(Mesh, *Shared, {Bone}, Direction, OutReach);
	}

	FTransform PlaceShield(const FBody& Body, const colony::ShieldFit& Fit, float Size)
	{
		// Its face (+x) out behind, its up along the spine. The rim's back lies on the clothes.
		const FQuat Turn = FRotationMatrix::MakeFromXZ(-Body.Forward, Body.Up).ToQuat();
		const FVector At = Body.ChestAt - Body.Forward * (Body.BackOut + HolsterShieldGapCm * Body.Scale) - Body.Up * (HolsterShieldDownCm * Body.Scale);
		const FVector Middle(Fit.plateX, Fit.midY, Fit.midZ);
		return FTransform(Turn, At - Turn.RotateVector(Middle * Size), FVector(Size));
	}

	float ShieldOut(const colony::ShieldFit& Fit, float Size)
	{
		return HolsterShieldGapCm + FMath::Max(0.0f, Fit.frontX - Fit.plateX) * Size;
	}

	bool IsBackWeapon(const colony::WeaponHold& Hold, const FBox& LocalBounds, float Size)
	{
		if (Hold.hands >= 2 || Hold.hasOff || Hold.styleName == "Hold_Bow")
		{
			return true;
		}
		return LocalBounds.IsValid && LocalBounds.GetSize().GetMax() * Size > HolsterBackLengthCm;
	}

	float Thickness(const FBox& LocalBounds, float Size)
	{
		if (!LocalBounds.IsValid)
		{
			return 4.0f;
		}
		int32 Long = 0;
		int32 Thin = 1;
		HolsterAxes(LocalBounds, Long, Thin);
		return static_cast<float>(LocalBounds.GetSize()[Thin]) * Size;
	}

	FTransform FDrawPath::ToHands(const FTransform& Held, float T) const
	{
		if (T <= 0.0f || T >= 1.0f)
		{
			return T <= 0.0f ? Start : Held;
		}
		// A blade rolling directly from hilt-up to guard sweeps its tip through the belly. A turn
		// through the carrying side guides the tip out with no corner in the middle of the draw.
		FQuat From = Start.GetRotation();
		FQuat To = Held.GetRotation();
		if (Via.IsSet())
		{
			From = FQuat::Slerp(From, Via.GetValue(), T);
			To = FQuat::Slerp(Via.GetValue(), To, T);
		}
		const FVector At = FMath::Lerp(Start.GetLocation(), Held.GetLocation(), static_cast<double>(T)) + Arc * (4.0 * T * (1.0 - T));
		return FTransform(FQuat::Slerp(From, To, T), At);
	}

	FName RideBone(EPlace Where)
	{
		return Where == EPlace::Back || Where == EPlace::BackCross ? FName(TEXT("spine_03")) : FName(TEXT("pelvis"));
	}

	FTransform Place(const FBody& Body, EPlace Where, const FBox& LocalBounds, float Size, const colony::WeaponHold& Hold, bool bGun, float ExtraOut)
	{
		const FBox Box = LocalBounds.IsValid ? LocalBounds : FBox(FVector(-30.0, -2.0, -4.0), FVector(30.0, 2.0, 4.0));
		int32 Long = 0;
		int32 Thin = 1;
		HolsterAxes(Box, Long, Thin);
		const FVector LongAxis = HolsterAxis(Long);
		const FVector ThinAxis = HolsterAxis(Thin);
		const FVector Centre = Box.GetCenter();
		const double HalfLength = 0.5 * Box.GetSize()[Long] * Size;
		const double HalfThin = 0.5 * Box.GetSize()[Thin] * Size;
		const double Length = 2.0 * HalfLength;
		// Which way along its length the weapon's grip lies (from the box's middle): a blade's hilt end.
		const double GripAlong = FVector::DotProduct(FVector(Hold.main.x, Hold.main.y, Hold.main.z) - Centre, LongAxis);
		const FVector TowardGrip = GripAlong <= 0.0 ? -LongAxis : LongAxis;

		const bool bBack = Where == EPlace::Back || Where == EPlace::BackCross;
		FVector LocalUp;
		FVector WorldUp;
		FVector Outward;
		FVector At;
		if (bBack)
		{
			// Guns muzzle up (+X: the muzzle end), poles point up, blades hilt up over the shoulder.
			if (bGun)
			{
				LocalUp = Long == 0 ? FVector::ForwardVector : LongAxis;
			}
			else
			{
				LocalUp = Length >= HolsterPoleLengthCm ? -TowardGrip : TowardGrip;
			}
			const double Side = Where == EPlace::Back ? 1.0 : -1.0;
			const double Slant = FMath::DegreesToRadians(HolsterBackSlantDeg);
			WorldUp = (Body.Up * FMath::Cos(Slant) + Body.Right * (Side * FMath::Sin(Slant))).GetSafeNormal();
			Outward = -Body.Forward;
			const double Out = Body.BackOut + HolsterGapCm * Body.Scale + HalfThin + ExtraOut;
			At = Body.ChestAt + Outward * Out;
			// Raised so its lower end stays above the back of the knees.
			const FVector Lower = At - WorldUp * HalfLength;
			const double Below = FVector::DotProduct(Body.PelvisAt - Lower, Body.Up) - HolsterBackLowestCm * Body.Scale;
			if (Below > 0.0)
			{
				At += Body.Up * Below;
			}
		}
		else
		{
			const double Side = Where == EPlace::HipRight ? 1.0 : -1.0;
			Outward = Body.HipRight * Side;
			double Lean = FMath::DegreesToRadians(bGun ? HolsterPistolLeanDeg : HolsterBladeLeanDeg);
			const double MostDrop = (HolsterHipLowestCm + (bGun ? HolsterPistolTopCm : HolsterBladeTopCm)) * Body.Scale;
			if (Length > MostDrop && FMath::Cos(Lean) * Length > MostDrop)
			{
				Lean = FMath::Min(FMath::Acos(MostDrop / Length), FMath::DegreesToRadians(static_cast<double>(HolsterHipMaxLeanDeg)));
			}
			WorldUp = (Body.HipUp * FMath::Cos(Lean) + Body.HipForward * FMath::Sin(Lean)).GetSafeNormal();
			// A gun's muzzle (+X) down, its grip up and to the back; a blade's hilt up.
			LocalUp = bGun ? (Long == 0 ? -FVector::ForwardVector : -LongAxis) : TowardGrip;
			const double HipOut = Side > 0.0 ? Body.HipOutRight : Body.HipOutLeft;
			const double Top = (bGun ? HolsterPistolTopCm : HolsterBladeTopCm) * Body.Scale;
			At = Body.PelvisAt + Outward * (HipOut + HolsterGapCm * Body.Scale + HalfThin + ExtraOut) + Body.HipUp * Top - WorldUp * HalfLength -
				Body.HipForward * (HolsterHipBackCm * Body.Scale);
		}
		// The thin side against the body. On the back a gun's top faces the left; on a hip a gun's grip faces back, the
		// same on either hip (the thin axis flips with the side).
		FVector LocalThin = ThinAxis;
		if (!bBack && Where == EPlace::HipLeft)
		{
			LocalThin = -ThinAxis;
		}
		const FQuat Turn = HolsterTurn(LocalUp, LocalThin, WorldUp, Outward);
		if (!bBack)
		{
			// The lean above only counts the length: the whole turned box (a guard's width, a grip's depth) keeps its lowest
			// corner within HolsterHipLowestCm of the pelvis, lifted if it would hang lower (smoke holsters: a gladius and a
			// plasma sword hung 50 cm below the pelvis).
			// Along the hips' own up, then straight down too (bent over at work the hips tip forward and the point dips lower).
			const double Limit = HolsterHipLowestCm * Body.Scale;
			for (const FVector& Along : {Body.HipUp, FVector::UpVector})
			{
				double Lowest = 1.0e9;
				for (int32 Corner = 0; Corner < 8; ++Corner)
				{
					const FVector P((Corner & 1) ? Box.Max.X : Box.Min.X, (Corner & 2) ? Box.Max.Y : Box.Min.Y, (Corner & 4) ? Box.Max.Z : Box.Min.Z);
					Lowest = FMath::Min(Lowest, FVector::DotProduct(Turn.RotateVector((P - Centre) * Size), Along));
				}
				const double Drop = FVector::DotProduct(Body.PelvisAt - At, Along) - Lowest;
				if (Drop > Limit)
				{
					At += Along * (Drop - Limit);
				}
			}
		}
		// The box's middle lands on `At`.
		const FVector Origin = At - Turn.RotateVector(Centre * Size);
		return FTransform(Turn, Origin, FVector(Size));
	}
}
