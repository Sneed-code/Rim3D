#include "SlowTime.h"

#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	constexpr float SlowTimePitch = 0.72f;        // how deep everything sounds at a fifth of the pace or slower
	constexpr float SlowTimePitchSeconds = 0.18f;

	struct FSlowTimeState
	{
		TWeakObjectPtr<UWorld> World;
		TMap<FName, float> Asked;
		float Pace = 1.0f;  // what the world was last put at here
	};

	FSlowTimeState& SlowTimeState()
	{
		static FSlowTimeState State;
		return State;
	}
}

namespace Rim3DSlowTime
{
	void Set(UWorld* World, FName Who, float Pace)
	{
		FSlowTimeState& State = SlowTimeState();
		if (!World)
		{
			return;
		}
		if (State.World.Get() != World)
		{
			State = FSlowTimeState();
			State.World = World;
		}
		if (Pace < 0.999f)
		{
			State.Asked.Add(Who, FMath::Max(Pace, 0.05f));
		}
		else
		{
			State.Asked.Remove(Who);
		}
		float Want = 1.0f;
		for (const TPair<FName, float>& One : State.Asked)
		{
			Want = FMath::Min(Want, One.Value);
		}
		if (FMath::IsNearlyEqual(Want, State.Pace, 0.001f))
		{
			return;
		}
		const float Now = UGameplayStatics::GetGlobalTimeDilation(World);
		const bool bOurs = FMath::IsNearlyEqual(Now, State.Pace, 0.001f) || FMath::IsNearlyEqual(Now, 1.0f, 0.001f);
		if (bOurs)
		{
			UGameplayStatics::SetGlobalTimeDilation(World, Want);
		}
		UGameplayStatics::SetGlobalPitchModulation(World, FMath::GetMappedRangeValueClamped(FVector2f(0.2f, 1.0f), FVector2f(SlowTimePitch, 1.0f), Want), SlowTimePitchSeconds);
		State.Pace = Want;
	}

	float GetPace(const UWorld* World)
	{
		const FSlowTimeState& State = SlowTimeState();
		return World && State.World.Get() == World ? State.Pace : 1.0f;
	}

	float OwnSeconds(const UWorld* World, float DeltaTime)
	{
		return FMath::Min(DeltaTime / GetPace(World), FMath::Max(DeltaTime, 0.1f));
	}
}
