#include "SlowTime.h"

#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"

namespace
{
	constexpr float SlowTimePitch = 0.72f;        // how deep everything sounds at a fifth of the pace or slower
	constexpr float SlowTimePitchSeconds = 0.18f;

	struct FSlowTimeState
	{
		TWeakObjectPtr<UWorld> World;
		TMap<FName, float> Asked;
		float Pace = 1.0f;  // what the world was last put at here
		float Pitch = 1.0f;
		float StopPace = 1.0f;  // time stop's share of it
		bool bStopped = false;
		colony::Entity Free = colony::kNoEntity;
	};

	constexpr float SlowTimeEffectFull = 0.07f;   // so old an effect still runs at full pace in stopped time,
	constexpr float SlowTimeEffectHangs = 0.26f;  // and so old it hangs

	FSlowTimeState& SlowTimeState()
	{
		static FSlowTimeState State;
		return State;
	}

	/** The state of this world; a new world starts afresh. */
	FSlowTimeState& SlowTimeOf(UWorld* World)
	{
		FSlowTimeState& State = SlowTimeState();
		if (State.World.Get() != World)
		{
			State = FSlowTimeState();
			State.World = World;
		}
		return State;
	}

	/** Puts the world at the slowest pace asked for. */
	void SlowTimeApply(UWorld* World, FSlowTimeState& State)
	{
		float Asked = 1.0f;
		for (const TPair<FName, float>& One : State.Asked)
		{
			Asked = FMath::Min(Asked, One.Value);
		}
		// The deeper sound belongs to slowed time. Stopped time bends every sound by itself (USoundSubsystem), and leaves the free one's alone.
		const float Pitch = FMath::GetMappedRangeValueClamped(FVector2f(0.2f, 1.0f), FVector2f(SlowTimePitch, 1.0f), Asked);
		if (!FMath::IsNearlyEqual(Pitch, State.Pitch, 0.001f))
		{
			UGameplayStatics::SetGlobalPitchModulation(World, Pitch, SlowTimePitchSeconds);
			State.Pitch = Pitch;
		}
		const float Want = FMath::Min(Asked, State.StopPace);
		if (FMath::IsNearlyEqual(Want, State.Pace, 0.0001f))
		{
			return;
		}
		const float Now = UGameplayStatics::GetGlobalTimeDilation(World);
		if (FMath::IsNearlyEqual(Now, State.Pace, 0.001f) || FMath::IsNearlyEqual(Now, 1.0f, 0.001f))
		{
			UGameplayStatics::SetGlobalTimeDilation(World, Want);
		}
		State.Pace = Want;
	}
}

namespace Rim3DSlowTime
{
	void Set(UWorld* World, FName Who, float Pace)
	{
		if (!World)
		{
			return;
		}
		FSlowTimeState& State = SlowTimeOf(World);
		if (Pace < 0.999f)
		{
			State.Asked.Add(Who, FMath::Max(Pace, 0.05f));
		}
		else
		{
			State.Asked.Remove(Who);
		}
		SlowTimeApply(World, State);
	}

	void SetStop(UWorld* World, bool bStopped, colony::Entity Free, float Pace)
	{
		if (!World)
		{
			return;
		}
		FSlowTimeState& State = SlowTimeOf(World);
		State.bStopped = bStopped;
		State.Free = bStopped ? Free : colony::kNoEntity;
		// Never quite nothing: the engine divides by a frame's seconds in places.
		State.StopPace = FMath::Clamp(Pace, 0.001f, 1.0f);
		SlowTimeApply(World, State);
	}

	bool IsStopped(const UWorld* World)
	{
		const FSlowTimeState& State = SlowTimeState();
		return World && State.bStopped && State.World.Get() == World;
	}

	colony::Entity GetFree(const UWorld* World)
	{
		return IsStopped(World) ? SlowTimeState().Free : colony::kNoEntity;
	}

	bool IsFree(const UWorld* World, colony::Entity Thing)
	{
		return Thing != colony::kNoEntity && IsStopped(World) && SlowTimeState().Free == Thing;
	}

	float GetPace(const UWorld* World)
	{
		const FSlowTimeState& State = SlowTimeState();
		return World && State.World.Get() == World ? State.Pace : 1.0f;
	}

	float OwnSeconds(const UWorld* World, float DeltaTime)
	{
		if (IsStopped(World))
		{
			return FMath::Min(static_cast<float>(FApp::GetDeltaTime()), 0.1f);  // (also of seconds that are its own already)
		}
		return FMath::Min(DeltaTime / GetPace(World), FMath::Max(DeltaTime, 0.1f));
	}

	float BodySeconds(const UWorld* World, colony::Entity Thing, float DeltaTime)
	{
		return IsFree(World, Thing) ? OwnSeconds(World, DeltaTime) : DeltaTime;
	}

	float PlayerSeconds(const UWorld* World, float DeltaTime)
	{
		return IsStopped(World) ? OwnSeconds(World, DeltaTime) : DeltaTime;
	}

	float EffectSeconds(const UWorld* World, float Age, float DeltaTime)
	{
		if (!IsStopped(World) || DeltaTime <= 0.0f)
		{
			return DeltaTime;
		}
		return FMath::Max(DeltaTime, OwnSeconds(World, DeltaTime) * (1.0f - FMath::SmoothStep(SlowTimeEffectFull, SlowTimeEffectHangs, Age)));
	}
}
