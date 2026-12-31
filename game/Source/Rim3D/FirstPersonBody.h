#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"

/**
 * The player's own body seen from its eyes (docs/design/first-person.md): what colony::fp::step works out for this frame,
 * as FMakeHumanViewNode takes it. Turns are from the body's rest pose, places in the view (x ahead, y right, z up, cm).
 */
struct FFirstPersonArms
{
	/** 0 the body as animated .. 1 the chest and both arms as below. */
	float Alpha = 0.0f;
	/** What the view hangs on: its place is read when the bones are made, after the camera has been put. */
	TWeakObjectPtr<const USceneComponent> View;
	FQuat Chest = FQuat::Identity;
	FVector Neck = FVector::ZeroVector;
	struct FArm
	{
		FQuat Clavicle = FQuat::Identity;
		FQuat Upper = FQuat::Identity;
		FQuat Lower = FQuat::Identity;
		FQuat Hand = FQuat::Identity;
		FQuat Finger[4][3];
		FQuat Thumb[3];
		FVector Shoulder = FVector::ZeroVector;
		FVector Elbow = FVector::ZeroVector;
		FVector Wrist = FVector::ZeroVector;
		FArm()
		{
			for (FQuat (&One)[3] : Finger)
			{
				One[0] = One[1] = One[2] = FQuat::Identity;
			}
			Thumb[0] = Thumb[1] = Thumb[2] = FQuat::Identity;
		}
		float Alpha = 1.0f;  // this arm's own share (one that casts, or is gone, keeps its animation)
	};
	FArm Arm[2];  // 0 left, 1 right
};

/** What the last pose of a body showed of itself, for the camera and the arms (component space, before the node). */
struct FFirstPersonBodyRead
{
	bool bValid = false;
	FVector Neck = FVector::ZeroVector;  // the joint under the neck as animated
	/** Lengths as drawn (component units), left and right: collarbone, upper arm, forearm, wrist to index knuckle. */
	double Length[2][4] = {{0.0, 0.0, 0.0, 0.0}, {0.0, 0.0, 0.0, 0.0}};
};
