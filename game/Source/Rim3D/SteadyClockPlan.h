#pragma once

#include <algorithm>

/**
 * How long a frame may count for in a smoke test on the steady clock (docs/setup/steady-clock.md). Plain C++ with no
 * Unreal in it, so the cloud's unit tests run it (ColonySim/Tests/SteadyClockPlanTests.cpp).
 */
namespace SteadyClockPlan
{
	constexpr double kFine = 1.0 / 60.0;    // tests that judge poses frame by frame, or physics
	constexpr double kCoarse = 1.0 / 30.0;  // one sim step: the rest
	/** Share of the time limit the test may plan to use up: the rest is for hitches and loading still to come. */
	constexpr double kBudgetShare = 0.8;

	/** Real seconds that GameSeconds of play take when a frame takes FrameSeconds and counts for at most MaxStep
	 *  (nought: real time). Never under GameSeconds: short frames are not sped up. */
	inline double realSeconds(double GameSeconds, double FrameSeconds, double MaxStep)
	{
		return MaxStep > 0.0 && FrameSeconds > MaxStep ? GameSeconds * FrameSeconds / MaxStep : GameSeconds;
	}

	/** The step to go on with: the one in use while the play left fits in the time limit with it, else the coarse one,
	 *  else nought (real time, as without the steady clock). Never finer than the one in use, so it can't swing to and fro. */
	inline double nextStep(double StepNow, double GameSecondsLeft, double FrameSeconds, double RealSecondsUsed, double TimeLimit)
	{
		const double Left = TimeLimit * kBudgetShare - RealSecondsUsed;
		for (const double Step : {StepNow, std::max(StepNow, kCoarse)})
		{
			if (Step > 0.0 && realSeconds(GameSecondsLeft, FrameSeconds, Step) <= Left)
			{
				return Step;
			}
		}
		// Out of time either way: keep a step that costs nothing (the frames are shorter than it; it only holds hitches down).
		if (StepNow > 0.0 && FrameSeconds <= std::max(StepNow, kCoarse))
		{
			return FrameSeconds <= StepNow ? StepNow : std::max(StepNow, kCoarse);
		}
		return 0.0;
	}
}
