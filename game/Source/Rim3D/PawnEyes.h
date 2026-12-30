#pragma once

#include "CoreMinimal.h"

#include "PawnFaceMocap.h"

class USkeletalMeshComponent;

/**
 * Where a face's eyes look (docs/design/eyes.md). The eyeballs never move: the eye material turns the iris on them (its Gaze
 * parameter), so no eye can come through its lids. One rule for people, harpies and every kin.
 */
struct FPawnEyes
{
	float Yaw = 0.0f;    // degrees, to its right
	float Pitch = 0.0f;  // up
	float Verge = 0.0f;  // each turned in towards the nose
	float Fear = 0.0f;   // 0 to 1: the pupils opened wide

	/** Takes the ways of looking out of a face's curves (their shapes would push the eyeball through the lids) and gives them as
	 *  a turn of the eyes. */
	static FPawnEyes Take(const FPawnFaceMocapLibrary& Library, float (&Curves)[FPawnFaceMocapLibrary::Channels]);

	/** Turns the eyes of a MakeHuman body. */
	void Show(USkeletalMeshComponent& Mesh) const;
};
