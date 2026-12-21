#pragma once

#include "Camera/PlayerCameraManager.h"
#include "CoreMinimal.h"

/** Whether what a light shines on can be on screen: a cone round the whole picture against the light's reach
 *  (docs/design/big-bases.md, colony::draw::LightBudget). */
struct FLightView
{
	FVector Camera = FVector::ZeroVector;
	FVector Forward = FVector::ForwardVector;
	double HalfAngle = UE_DOUBLE_PI;

	explicit FLightView(const APlayerCameraManager* Manager)
	{
		if (Manager)
		{
			Camera = Manager->GetCameraLocation();
			Forward = Manager->GetCameraRotation().Vector();
			// The field of view is across the screen; its corners reach a little further.
			const double Half = FMath::DegreesToRadians(FMath::Clamp(static_cast<double>(Manager->GetFOVAngle()), 5.0, 170.0) * 0.5);
			HalfAngle = FMath::Atan(FMath::Tan(Half) * 1.2);
		}
	}

	bool CanSee(const FVector& Position, double ReachCm) const
	{
		const FVector To = Position - Camera;
		const double Distance = To.Size();
		if (Distance <= ReachCm)
		{
			return true;
		}
		const double Angle = FMath::Acos(FMath::Clamp(FVector::DotProduct(To, Forward) / Distance, -1.0, 1.0));
		return Angle - FMath::Asin(ReachCm / Distance) <= HalfAngle;
	}
};
