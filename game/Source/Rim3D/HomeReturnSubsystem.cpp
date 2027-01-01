#include "HomeReturnSubsystem.h"

#include "Engine/World.h"
#include "Misc/App.h"

#include <imgui.h>

#include "SimSubsystem.h"

#include "ColonySim/FastTravel.h"
#include "ColonySim/Sim.h"

DEFINE_LOG_CATEGORY_STATIC(LogHomeReturn, Log, All);

namespace
{
	FString HomeReturnCount(int32 Count, const TCHAR* One, const TCHAR* Many)
	{
		return Count == 1 ? FString::Printf(TEXT("One of you %s"), One) : FString::Printf(TEXT("%d of you %s"), Count, Many);
	}

	/** "You're home. 4 of you walked in. One of you was carried." */
	FString HomeReturnLine(const colony::HomeReturn& Way)
	{
		FString Out = TEXT("You're home.");
		if (Way.walked + Way.carried + Way.dead <= 1)
		{
			return Out;
		}
		if (Way.walked > 0)
		{
			Out += TEXT(" ") + HomeReturnCount(Way.walked, TEXT("walked in."), TEXT("walked in."));
		}
		if (Way.carried > 0)
		{
			Out += TEXT(" ") + HomeReturnCount(Way.carried, TEXT("was carried."), TEXT("were carried."));
		}
		if (Way.dead > 0)
		{
			Out += TEXT(" ") + HomeReturnCount(Way.dead, TEXT("didn't live to see it, and came home all the same."), TEXT("didn't live to see it, and came home all the same."));
		}
		return Out;
	}
}

bool UHomeReturnSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UHomeReturnSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UHomeReturnSubsystem, STATGROUP_Tickables);
}

void UHomeReturnSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USimSubsystem* Bridge = Collection.InitializeDependency<USimSubsystem>())
	{
		EventHandle = Bridge->OnSimEvent.AddUObject(this, &UHomeReturnSubsystem::OnSimEvent);
		BridgeSource = Bridge;
	}
}

void UHomeReturnSubsystem::Deinitialize()
{
	if (USimSubsystem* Bridge = BridgeSource.Get())
	{
		Bridge->OnSimEvent.Remove(EventHandle);
	}
	Super::Deinitialize();
}

void UHomeReturnSubsystem::OnSimEvent(const colony::Event& Event)
{
	USimSubsystem* Bridge = BridgeSource.Get();
	if (Event.type != colony::EventType::QuestReturn || !Bridge || !Bridge->GetSim())
	{
		return;
	}
	if (Event.message == "begins")
	{
		Line.Reset();
		Bridge->SetFollowProtagonist(true);  // the view goes home with the player, whatever was looked at
	}
	else if (Event.message == "home")
	{
		if (const colony::HomeReturn* Way = Bridge->GetSim()->homeReturn())
		{
			Line = HomeReturnLine(*Way);
			UE_LOG(LogHomeReturn, Log, TEXT("Home from a quest: %d walked, %d carried, %d dead"), Way->walked, Way->carried, Way->dead);
		}
	}
}

void UHomeReturnSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const USimSubsystem* Bridge = BridgeSource.Get();
	const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
	const colony::HomeReturn* Way = Sim ? Sim->homeReturn() : nullptr;
	Dark = Way ? Sim->fastTravelRules().darkAt(Way->step) : 0.0f;
	Darkest = FMath::Max(Darkest, Dark);
	// The line comes and goes by itself while it is dark, and never outlives it.
	const float Wanted = Dark >= 1.0f && !Line.IsEmpty() ? 1.0f : 0.0f;
	LineShown = FMath::Min(Dark, FMath::FInterpConstantTo(LineShown, Wanted, static_cast<float>(FApp::GetDeltaTime()), 1.6f));
	if (Dark > 0.0f)
	{
		Draw();
	}
}

void UHomeReturnSubsystem::Draw() const
{
	const ImGui::FScopedContext ScopedContext;
	if (!ScopedContext)
	{
		return;
	}
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	if (Viewport->Size.x <= 0.0f || Viewport->Size.y <= 0.0f)
	{
		return;
	}
	ImDrawList* const Front = ImGui::GetForegroundDrawList();
	Front->AddRectFilled(Viewport->Pos, ImVec2(Viewport->Pos.x + Viewport->Size.x, Viewport->Pos.y + Viewport->Size.y), IM_COL32(0, 0, 0, static_cast<int32>(255.0f * Dark)));
	if (LineShown <= 0.0f)
	{
		return;
	}
	const FTCHARToUTF8 Text(*Line);
	const float Size = FMath::Clamp(Viewport->Size.y * 0.03f, 22.0f, 64.0f);
	const float Wrap = Viewport->Size.x * 0.6f;
	const ImVec2 Box = ImGui::GetFont()->CalcTextSizeA(Size, Wrap, Wrap, Text.Get());
	Front->AddText(ImGui::GetFont(), Size, ImVec2(Viewport->Pos.x + (Viewport->Size.x - Box.x) * 0.5f, Viewport->Pos.y + (Viewport->Size.y - Box.y) * 0.5f),
		IM_COL32(226, 220, 205, static_cast<int32>(235.0f * LineShown)), Text.Get(), nullptr, Wrap);
}
