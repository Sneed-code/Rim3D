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
	/** The no-pop rule's limit for one frame of Dt seconds (cm): 4 cm of miss, plus what a sound motion misses by when it
	 *  changes speed at once, which grows with the frame's length: a foot that stops dead at its step (850 cm/s) or hips and
	 *  a head whose knees catch them (450 cm/s). Measured on the sample's own jump, walk and run clips, played untouched
	 *  (2026-12-22): feet 9, 12, 25 and 41 cm at 80, 60, 30 and 20 frames a second, hips and head 6, 8, 16 and 18. (The
	 *  limit used to be 8 cm + 2500 dt^2 for all of them, 8.7 cm at 60: every honest heel strike broke it.) A reset, a snap
	 *  to a stance or a dropped set-back misses by its whole size in one frame whatever the frame rate. */
	static double Allowed(float Dt, bool bFoot = false)
	{
		return 4.0 + (bFoot ? 850.0 : 450.0) * FMath::Clamp(static_cast<double>(Dt), 0.0, 0.05);
	}

	/** The biggest miss so far (cm), the bone and the phase second it was at. */
	double Most = 0.0;
	/** The biggest miss against its frame's Allowed (over 1: the rule broken), its miss and when (AddTimed only). */
	double WorstShare = 0.0;
	double WorstMiss = 0.0;
	FName WorstBone;
	float WorstAt = 0.0f;
	FName MostBone;
	float MostAt = 0.0f;
	int32 Frames = 0;
	/** This frame's biggest miss against its own bone's Allowed (AddTimed only). */
	double FrameShare = 0.0;

	void Reset()
	{
		Most = 0.0;
		MostBone = NAME_None;
		MostAt = 0.0f;
		Frames = 0;
		Known = 0;
		WorstShare = 0.0;
		WorstMiss = 0.0;
		WorstBone = NAME_None;
		WorstAt = 0.0f;
	}

	/** Forgets the last frames (a stall, a teleport): the next two frames only start the lines again. */
	void Break() { Known = 0; }

	/** Takes this frame's bones; returns this frame's biggest miss (cm). `At` is only for the report. */
	double Add(const USkeletalMeshComponent* Mesh, float At) { return AddTimed(Mesh, At, 0.0f); }

	/** As Add, and measures each miss against Allowed(Dt) (Dt 0: not measured). */
	double AddTimed(const USkeletalMeshComponent* Mesh, float At, float Dt)
	{
		static const FName Bones[] = {FName(TEXT("pelvis")), FName(TEXT("head")), FName(TEXT("foot_l")), FName(TEXT("foot_r"))};
		if (!Mesh)
		{
			Known = 0;
			return 0.0;
		}
		double Frame = 0.0;
		FrameShare = 0.0;
		for (int32 i = 0; i < UE_ARRAY_COUNT(Bones); ++i)
		{
			if (Mesh->GetBoneIndex(Bones[i]) == INDEX_NONE)
			{
				continue;
			}
			const FVector Now = Mesh->GetSocketLocation(Bones[i]);
			if (Known >= 2)
			{
				// Where its own speed would have taken it: over this frame's length, not the last one's (an uneven frame
				// is not a pop: a 6 m/s sprint over frames of 20 then 30 ms misses a plain second difference by 6 cm).
				const double Scale = Dt > 0.0f && LastDt > 0.0f ? FMath::Clamp(static_cast<double>(Dt / LastDt), 0.25, 4.0) : 1.0;
				const double Miss = (Now - (Last[i] + (Last[i] - Before[i]) * Scale)).Size();
				Frame = FMath::Max(Frame, Miss);
				const double Limit = Allowed(Dt, i >= 2);
				FrameShare = Dt > 0.0f ? FMath::Max(FrameShare, Miss / Limit) : 0.0;
				if (Dt > 0.0f && Miss / Limit > WorstShare)
				{
					WorstShare = Miss / Limit;
					WorstMiss = Miss;
					WorstBone = Bones[i];
					WorstAt = At;
				}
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
		LastDt = Dt;
		++Frames;
		return Frame;
	}

	/** True when a frame broke the no-pop rule. */
	bool Broken() const { return WorstShare > 1.0; }

	FString Describe() const
	{
		return FString::Printf(TEXT("biggest one-frame pop %.1f cm (%s at %.2f s, %d frames)"), Most, *MostBone.ToString(), MostAt, Frames);
	}

private:
	FVector Last[4];
	FVector Before[4];
	int32 Known = 0;
	float LastDt = 0.0f;
};
