#pragma once

#include "CoreMinimal.h"

#include "ColonySim/Pools.h"
#include "ColonySim/Snapshot.h"

/**
 * How bodies in water are drawn (docs/design/water.md, W4). The sim says how deep the water is at a pawn's feet and
 * whether it swims; a swimming body is drawn floating with its shoulders at the surface (its feet 80% of its height
 * below it) instead of walking on the bottom. In a stroke swum lying (docs/design/pools.md "The motions") the hips are held
 * just under the surface instead. Only the picture moves: the sim's position is unchanged.
 */
namespace WaterDraw
{
	/** Share of a body's height under the surface while it swims (shoulders at the surface). */
	constexpr float SwimSubmergedShare = 0.8f;

	/** How far under the surface the hips lie in a stroke swum lying, and the least they stay over the bottom, cm. */
	constexpr float SwimHipsUnderCm = 13.0f;
	constexpr float SwimHipsOverFloorCm = 24.0f;

	/** Whether a stroke is swum lying in the water. */
	inline bool SwimLying(const colony::ThingView& Now)
	{
		const colony::SwimStroke Stroke = static_cast<colony::SwimStroke>(Now.swimStroke);
		return Now.swimming && (Stroke == colony::SwimStroke::Crawl || Stroke == colony::SwimStroke::Breast || Stroke == colony::SwimStroke::Back ||
			Stroke == colony::SwimStroke::Butterfly || Stroke == colony::SwimStroke::Float);
	}

	/** Centimetres a body is drawn above the ground at its feet: 0 unless it swims. ClipHipsCm: how high the swimming clip
	 *  that shows holds its hips over the feet's ground, 0 when none shows. */
	inline float SwimLiftTargetCm(const colony::ThingView& Now, float BodyHeightM, float ClipHipsCm = 0.0f)
	{
		if (!Now.swimming)
		{
			return 0.0f;
		}
		if (ClipHipsCm > 0.0f && SwimLying(Now))
		{
			return FMath::Max(Now.waterDepth * 100.0f - SwimHipsUnderCm, SwimHipsOverFloorCm) - ClipHipsCm;
		}
		return FMath::Max(0.0f, (Now.waterDepth - SwimSubmergedShare * BodyHeightM) * 100.0f);
	}

	/** Eases the drawn lift towards its target so a body floats up and settles instead of jumping. */
	inline float SwimLiftEase(float Current, float Target, float DeltaTime, bool bSnap)
	{
		return bSnap ? Target : FMath::FInterpTo(Current, Target, DeltaTime, 3.0f);
	}
}
