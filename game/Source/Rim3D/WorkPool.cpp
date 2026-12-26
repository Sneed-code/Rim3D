#include "WorkPool.h"

#include "HAL/PlatformMisc.h"

namespace
{
	constexpr int32 RimWorkMostThreads = 6;
	constexpr uint32 RimWorkStackBytes = 1024 * 1024;

	FQueuedThreadPool* RimWorkPool = nullptr;
}

FQueuedThreadPool& RimWork::Pool()
{
	check(IsInGameThread());
	if (!RimWorkPool)
	{
		RimWorkPool = FQueuedThreadPool::Allocate();
		const int32 Threads = FMath::Clamp(FPlatformMisc::NumberOfCores() - 2, 2, RimWorkMostThreads);
		verify(RimWorkPool->Create(static_cast<uint32>(Threads), RimWorkStackBytes, TPri_SlightlyBelowNormal, TEXT("Rim3DWork")));
	}
	return *RimWorkPool;
}

void RimWork::Shutdown()
{
	if (RimWorkPool)
	{
		RimWorkPool->Destroy();
		delete RimWorkPool;
		RimWorkPool = nullptr;
	}
}
