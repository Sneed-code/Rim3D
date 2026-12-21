#pragma once

#include "CoreMinimal.h"
#include "HAL/IConsoleManager.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "ProfilingDebugging/CsvProfiler.h"

/**
 * Where a crowd's frame time goes (docs/design/crowd-fps.md). RIM_CROWD_SCOPE(Name) times the rest of its block for
 * Unreal Insights ("Crowd_<Name>") and the CSV profiler ("RimCrowd/<Name>", added up over the frame); it costs next to
 * nothing while neither records.
 */
CSV_DECLARE_CATEGORY_EXTERN(RimCrowd);

#define RIM_CROWD_SCOPE(Name) \
	TRACE_CPUPROFILER_EVENT_SCOPE(Crowd_##Name); \
	CSV_SCOPED_TIMING_STAT(RimCrowd, Name)

namespace CrowdTiming
{
	/** Pawns.CrowdSavings: 1 keeps what a pawn's drawing worked out until it changes, 0 works all of it out every frame
	 *  as before. The picture is the same either way; the switch is there to measure the difference. */
	bool SavingsOn();
}
