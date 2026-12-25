#pragma once

#include "CoreMinimal.h"

#include "Async/Async.h"
#include "Misc/QueuedThreadPool.h"

#include <utility>

/**
 * The game's own few worker threads. Whatever the player or a test waits for runs here and never in the engine's shared pool
 * (EAsyncExecution::ThreadPool): Unreal's distance field builds hold that one for 15 seconds and more (PC tests of 727).
 */
namespace RimWork
{
	/** The threads, started at the first call. Game thread only. */
	FQueuedThreadPool& Pool();

	/** Ends them; the module calls it when the game closes. */
	void Shutdown();

	/** Runs `Work` there and gives its result as a TFuture. Game thread only. */
	template <typename WorkType>
	auto Run(WorkType&& Work)
	{
		return AsyncPool(Pool(), std::forward<WorkType>(Work));
	}
}
