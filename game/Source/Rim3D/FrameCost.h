#pragma once

#include "CoreMinimal.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

/**
 * Where a frame's time goes on the game thread, always measured (docs/design/frame-cost.md). RIM_FRAME_PART("Name") at the
 * top of a block counts the rest of that block under the name; a part inside another is taken off the outer one, so the
 * parts add up. One costs two clock reads (well under a microsecond), so it stays on in normal play: a slow spell writes
 * its dearest parts to the log by itself, and `Perf.FrameCost 1` shows them on screen.
 */
namespace FrameCost
{
	/** One part's average over the last whole window. */
	struct FPartCost
	{
		const TCHAR* Name = TEXT("");
		double Ms = 0.0;
	};

	/** The last whole window (about a second), dearest part first. */
	struct FWindow
	{
		TArray<FPartCost> Parts;
		int32 Frames = 0;
		double FrameMs = 0.0;       // from one frame's start to the next
		double WorstFrameMs = 0.0;
		double GameThreadMs = 0.0;  // the engine's own numbers: work without waiting
		double RenderThreadMs = 0.0;
		double GpuMs = 0.0;
		/** Frame time in none of the parts: the engine's own work, and waiting for the render thread or the frame limit. */
		double RestMs = 0.0;

		double PartMs(const TCHAR* Name) const;
		/** "31.2 ms a frame (32 fps): sim steps 12.1, orders 3.0, ..." with the `Most` dearest parts. */
		FString Describe(int32 Most) const;
	};

	/** The number of a part, the same for the same name. Game thread. */
	int32 PartNumber(const TCHAR* Name);
	void Enter(int32 Part);
	void Leave();

	/** The window the engine's hooks last finished. */
	const FWindow& Latest();
	/** Adds up from here until Collected() is read, for a smoke that measures a phase. */
	void StartCollecting();
	FWindow Collected();

	/** Hooks the frame's own stages (actors, interface); called once by the game module. */
	void Startup();
	void Shutdown();

	class FScope
	{
	public:
		explicit FScope(int32 Part);
		~FScope();
		FScope(const FScope&) = delete;
		FScope& operator=(const FScope&) = delete;

	private:
		bool bCounting = false;
	};
}

#define RIM_FRAME_PART(Name) \
	static const int32 PREPROCESSOR_JOIN(RimFramePartNumber_, __LINE__) = FrameCost::PartNumber(TEXT(Name)); \
	const FrameCost::FScope PREPROCESSOR_JOIN(RimFramePartScope_, __LINE__)(PREPROCESSOR_JOIN(RimFramePartNumber_, __LINE__)); \
	TRACE_CPUPROFILER_EVENT_SCOPE_STR("Rim " Name)
