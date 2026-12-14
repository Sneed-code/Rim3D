#pragma once

#include "CoreMinimal.h"
#include "Components/SkeletalMeshComponent.h"

/**
 * A pop meter for the smoke tests (docs/design/body-motion.md "Settling", sneed 2026-12-10: "I'm sick of these resetting
 * animations"): the hips, head and feet of a drawn body followed frame by frame, and how far each landed from where its
 * own speed would have taken it (the second difference of its place, cm). A body that moves, however fast, changes
 * speed smoothly; a reset, a snap to a stance or a dropped set-back lands a bone far off its line in one frame.
 */
struct FSmokePopMeter
{
	/** The biggest miss so far (cm), the bone and the phase second it was at. */
	double Most = 0.0;
	FName MostBone;
	float MostAt = 0.0f;
	int32 Frames = 0;

	void Reset()
	{
		Most = 0.0;
		MostBone = NAME_None;
		MostAt = 0.0f;
		Frames = 0;
		Known = 0;
	}

	/** Forgets the last frames (a stall, a teleport): the next two frames only start the lines again. */
	void Break() { Known = 0; }

	/** Takes this frame's bones; returns this frame's biggest miss (cm). `At` is only for the report. */
	double Add(const USkeletalMeshComponent* Mesh, float At)
	{
		static const FName Bones[] = {FName(TEXT("pelvis")), FName(TEXT("head")), FName(TEXT("foot_l")), FName(TEXT("foot_r"))};
		if (!Mesh)
		{
			Known = 0;
			return 0.0;
		}
		double Frame = 0.0;
		for (int32 i = 0; i < UE_ARRAY_COUNT(Bones); ++i)
		{
			if (Mesh->GetBoneIndex(Bones[i]) == INDEX_NONE)
			{
				continue;
			}
			const FVector Now = Mesh->GetSocketLocation(Bones[i]);
			if (Known >= 2)
			{
				const double Miss = (Now - 2.0 * Last[i] + Before[i]).Size();
				Frame = FMath::Max(Frame, Miss);
				if (Miss > Most)
				{
					Most = Miss;
					MostBone = Bones[i];
					MostAt = At;
				}
			}
			Before[i] = Last[i];
			Last[i] = Now;
		}
		Known = FMath::Min(Known + 1, 2);
		++Frames;
		return Frame;
	}

	FString Describe() const
	{
		return FString::Printf(TEXT("biggest one-frame pop %.1f cm (%s at %.2f s, %d frames)"), Most, *MostBone.ToString(), MostAt, Frames);
	}

private:
	FVector Last[4];
	FVector Before[4];
	int32 Known = 0;
};
