#include "FrameCost.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/CoreDelegates.h"
#include "RHI.h"
#include "RenderCore.h"

DEFINE_LOG_CATEGORY_STATIC(LogFrameCost, Log, All);

namespace
{
	TAutoConsoleVariable<int32> GFrameCostShow(
		TEXT("Perf.FrameCost"), 0, TEXT("1 shows where each frame's time goes on screen, system by system (docs/design/frame-cost.md)."), ECVF_Default);
	TAutoConsoleVariable<float> GFrameCostSlowMs(
		TEXT("Perf.SlowFrameMs"), 30.0f, TEXT("A second whose frames average longer than this writes its dearest systems to the log (0 = never)."), ECVF_Default);

	constexpr double FrameCostWindowSeconds = 1.0;
	// A slow spell says so at once and then this often, so a long one doesn't fill the log.
	constexpr double FrameCostLogEverySeconds = 20.0;
	constexpr uint64 FrameCostMessageKey = 0x52464300;
	constexpr int32 FrameCostShownParts = 14;

	struct FFrameCostSum
	{
		TArray<uint64> Cycles;  // by part
		int32 Frames = 0;
		double FrameMs = 0.0;
		double WorstFrameMs = 0.0;
		double GameThreadMs = 0.0;
		double RenderThreadMs = 0.0;
		double GpuMs = 0.0;
	};

	struct FFrameCostState
	{
		TArray<const TCHAR*> Names;
		TArray<uint64> FrameCycles;  // this frame's, by part
		TArray<int32> Open;          // the parts being counted, outermost first
		uint64 Since = 0;            // the innermost open part has been running since then
		uint64 FrameStart = 0;
		FFrameCostSum Window;
		FFrameCostSum Collecting;
		bool bCollecting = false;
		FrameCost::FWindow Last;
		double NextLog = 0.0;
		bool bStarted = false;
		bool bActorsOpen = false;
		bool bSlateOpen = false;
		FDelegateHandle Begin;
		FDelegateHandle PreActors;
		FDelegateHandle PostActors;
	};

	FFrameCostState& FrameCostGet()
	{
		static FFrameCostState State;
		return State;
	}

	void FrameCostAddTo(FFrameCostSum& Sum, const FFrameCostState& State, double FrameMs)
	{
		Sum.Cycles.SetNumZeroed(FMath::Max(Sum.Cycles.Num(), State.FrameCycles.Num()));
		for (int32 Part = 0; Part < State.FrameCycles.Num(); ++Part)
		{
			Sum.Cycles[Part] += State.FrameCycles[Part];
		}
		++Sum.Frames;
		Sum.FrameMs += FrameMs;
		Sum.WorstFrameMs = FMath::Max(Sum.WorstFrameMs, FrameMs);
		Sum.GameThreadMs += FPlatformTime::ToMilliseconds(GGameThreadTime);
		Sum.RenderThreadMs += FPlatformTime::ToMilliseconds(GRenderThreadTime);
		Sum.GpuMs += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
	}

	FrameCost::FWindow FrameCostAverage(const FFrameCostSum& Sum, const TArray<const TCHAR*>& Names)
	{
		FrameCost::FWindow Out;
		Out.Frames = Sum.Frames;
		if (Sum.Frames == 0)
		{
			return Out;
		}
		const double Frames = static_cast<double>(Sum.Frames);
		Out.FrameMs = Sum.FrameMs / Frames;
		Out.WorstFrameMs = Sum.WorstFrameMs;
		Out.GameThreadMs = Sum.GameThreadMs / Frames;
		Out.RenderThreadMs = Sum.RenderThreadMs / Frames;
		Out.GpuMs = Sum.GpuMs / Frames;
		double Counted = 0.0;
		for (int32 Part = 0; Part < Sum.Cycles.Num(); ++Part)
		{
			const double Ms = FPlatformTime::ToMilliseconds64(Sum.Cycles[Part]) / Frames;
			Counted += Ms;
			if (Sum.Cycles[Part] > 0)
			{
				Out.Parts.Add({Names[Part], Ms});
			}
		}
		Out.RestMs = FMath::Max(0.0, Out.FrameMs - Counted);
		Out.Parts.Sort([](const FrameCost::FPartCost& A, const FrameCost::FPartCost& B) { return A.Ms > B.Ms; });
		return Out;
	}

	void FrameCostShow(const FrameCost::FWindow& Window)
	{
		if (!GEngine)
		{
			return;
		}
		// The engine lists the highest key first.
		uint64 Key = FrameCostMessageKey + FrameCostShownParts + 2;
		const auto Line = [&Key](const FColor& Color, const FString& Text)
		{
			GEngine->AddOnScreenDebugMessage(static_cast<int32>(Key--), static_cast<float>(FrameCostWindowSeconds) * 1.5f, Color, Text, false);
		};
		Line(FColor::White, FString::Printf(TEXT("Frame %.1f ms (%.0f fps), worst %.1f; game %.1f, render %.1f, GPU %.1f"), Window.FrameMs, 1000.0 / FMath::Max(Window.FrameMs, 0.001),
			Window.WorstFrameMs, Window.GameThreadMs, Window.RenderThreadMs, Window.GpuMs));
		for (int32 Index = 0; Index < FMath::Min(FrameCostShownParts, Window.Parts.Num()); ++Index)
		{
			const FrameCost::FPartCost& Part = Window.Parts[Index];
			Line(Part.Ms > 5.0 ? FColor::Red : Part.Ms > 1.5 ? FColor::Yellow : FColor::Green, FString::Printf(TEXT("%6.2f ms  %s"), Part.Ms, Part.Name));
		}
		Line(FColor::Silver, FString::Printf(TEXT("%6.2f ms  the rest (engine, waiting)"), Window.RestMs));
	}

	void FrameCostFrame()
	{
		FFrameCostState& State = FrameCostGet();
		const uint64 Now = FPlatformTime::Cycles64();
		// Nothing should still be open between two frames; a stage whose end never came must not swallow the next frame.
		State.Open.Reset();
		State.bActorsOpen = State.bSlateOpen = false;
		if (State.FrameStart != 0)
		{
			const double FrameMs = FPlatformTime::ToMilliseconds64(Now - State.FrameStart);
			FrameCostAddTo(State.Window, State, FrameMs);
			if (State.bCollecting)
			{
				FrameCostAddTo(State.Collecting, State, FrameMs);
			}
		}
		State.FrameStart = Now;
		for (uint64& Cycles : State.FrameCycles)
		{
			Cycles = 0;
		}
		if (State.Window.FrameMs < FrameCostWindowSeconds * 1000.0)
		{
			return;
		}
		State.Last = FrameCostAverage(State.Window, State.Names);
		State.Window = FFrameCostSum();
		if (GFrameCostShow.GetValueOnGameThread() != 0)
		{
			FrameCostShow(State.Last);
		}
		const float SlowMs = GFrameCostSlowMs.GetValueOnGameThread();
		const double Seconds = FPlatformTime::Seconds();
		// One long stall (loading, a save) is not a slow spell: only a second of several slow frames counts.
		if (SlowMs > 0.0f && State.Last.Frames >= 4 && State.Last.FrameMs > SlowMs && Seconds >= State.NextLog)
		{
			State.NextLog = Seconds + FrameCostLogEverySeconds;
			UE_LOG(LogFrameCost, Display, TEXT("Slow: %s"), *State.Last.Describe(10));
		}
	}

	bool FrameCostIsGame(const UWorld* World)
	{
		return World && World->IsGameWorld();
	}

	FAutoConsoleCommand GFrameCostLogCommand(TEXT("Perf.FrameCostLog"), TEXT("Writes where the last second's frame time went to the log."),
		FConsoleCommandDelegate::CreateLambda([]() { UE_LOG(LogFrameCost, Display, TEXT("%s"), *FrameCost::Latest().Describe(40)); }));
}

namespace FrameCost
{
	double FWindow::PartMs(const TCHAR* Name) const
	{
		for (const FPartCost& Part : Parts)
		{
			if (FCString::Strcmp(Part.Name, Name) == 0)
			{
				return Part.Ms;
			}
		}
		return 0.0;
	}

	FString FWindow::Describe(int32 Most) const
	{
		FString Text = FString::Printf(TEXT("%.1f ms a frame (%.0f fps), worst %.1f, game thread %.1f, render thread %.1f, GPU %.1f;"), FrameMs, 1000.0 / FMath::Max(FrameMs, 0.001),
			WorstFrameMs, GameThreadMs, RenderThreadMs, GpuMs);
		for (int32 Index = 0; Index < FMath::Min(Most, Parts.Num()); ++Index)
		{
			Text += FString::Printf(TEXT(" %s %.2f,"), Parts[Index].Name, Parts[Index].Ms);
		}
		return Text + FString::Printf(TEXT(" the rest %.2f"), RestMs);
	}

	int32 PartNumber(const TCHAR* Name)
	{
		FFrameCostState& State = FrameCostGet();
		for (int32 Part = 0; Part < State.Names.Num(); ++Part)
		{
			if (FCString::Strcmp(State.Names[Part], Name) == 0)
			{
				return Part;
			}
		}
		State.FrameCycles.Add(0);
		return State.Names.Add(Name);
	}

	void Enter(int32 Part)
	{
		FFrameCostState& State = FrameCostGet();
		const uint64 Now = FPlatformTime::Cycles64();
		if (!State.Open.IsEmpty())
		{
			State.FrameCycles[State.Open.Last()] += Now - State.Since;
		}
		State.Open.Add(Part);
		State.Since = Now;
	}

	void Leave()
	{
		FFrameCostState& State = FrameCostGet();
		if (State.Open.IsEmpty())
		{
			return;
		}
		const uint64 Now = FPlatformTime::Cycles64();
		State.FrameCycles[State.Open.Pop(EAllowShrinking::No)] += Now - State.Since;
		State.Since = Now;
	}

	FScope::FScope(int32 Part)
		: bCounting(IsInGameThread())
	{
		if (bCounting)
		{
			Enter(Part);
		}
	}

	FScope::~FScope()
	{
		if (bCounting)
		{
			Leave();
		}
	}

	const FWindow& Latest()
	{
		return FrameCostGet().Last;
	}

	void StartCollecting()
	{
		FFrameCostState& State = FrameCostGet();
		State.Collecting = FFrameCostSum();
		State.bCollecting = true;
	}

	FWindow Collected()
	{
		FFrameCostState& State = FrameCostGet();
		State.bCollecting = false;
		return FrameCostAverage(State.Collecting, State.Names);
	}

	void Startup()
	{
		FFrameCostState& State = FrameCostGet();
		if (State.bStarted)
		{
			return;
		}
		State.bStarted = true;
		State.Begin = FCoreDelegates::OnBeginFrame.AddStatic(&FrameCostFrame);
		// Everything the engine ticks for the world: actors, bodies' animation, physics. The game's own subsystems tick
		// inside it and take their parts off.
		State.PreActors = FWorldDelegates::OnWorldPreActorTick.AddLambda([](UWorld* World, ELevelTick, float)
		{
			if (FrameCostIsGame(World) && !FrameCostGet().bActorsOpen)
			{
				static const int32 Part = PartNumber(TEXT("actors and animation"));
				FrameCostGet().bActorsOpen = true;
				Enter(Part);
			}
		});
		State.PostActors = FWorldDelegates::OnWorldPostActorTick.AddLambda([](UWorld* World, ELevelTick, float)
		{
			if (FrameCostIsGame(World) && FrameCostGet().bActorsOpen)
			{
				FrameCostGet().bActorsOpen = false;
				Leave();
			}
		});
		FCoreDelegates::OnPostEngineInit.AddLambda([]()
		{
			if (!FSlateApplication::IsInitialized())
			{
				return;
			}
			FSlateApplication::Get().OnPreTick().AddLambda([](float)
			{
				static const int32 Part = PartNumber(TEXT("putting the interface on screen"));
				if (!FrameCostGet().bSlateOpen)
				{
					FrameCostGet().bSlateOpen = true;
					Enter(Part);
				}
			});
			FSlateApplication::Get().OnPostTick().AddLambda([](float)
			{
				if (FrameCostGet().bSlateOpen)
				{
					FrameCostGet().bSlateOpen = false;
					Leave();
				}
			});
		});
	}

	void Shutdown()
	{
		FFrameCostState& State = FrameCostGet();
		FCoreDelegates::OnBeginFrame.Remove(State.Begin);
		FWorldDelegates::OnWorldPreActorTick.Remove(State.PreActors);
		FWorldDelegates::OnWorldPostActorTick.Remove(State.PostActors);
		State.bStarted = false;
	}
}
