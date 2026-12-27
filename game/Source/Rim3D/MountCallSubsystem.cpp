#include "MountCallSubsystem.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

#include <imgui.h>

#include <array>

#include "ColonyHudSubsystem.h"
#include "FilmSubsystem.h"
#include "KeyBindings.h"
#include "ProtagonistSubsystem.h"
#include "ScreenNotices.h"
#include "SimSubsystem.h"
#include "SoundSubsystem.h"

#include "ColonySim/Commands.h"
#include "ColonySim/MountCalls.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

namespace
{
	TAutoConsoleVariable<int32> GMountCallShowUi(
		TEXT("Mounts.UI"), 1, TEXT("1 shows the list of your mounts while the call key is held, 0 hides it."), ECVF_Default);

	constexpr float MountCallHoldSeconds = 0.35f;  // held longer than this it is no tap
	constexpr float MountCallLitSeconds = 0.8f;    // each stays lit in the list
	constexpr int32 MountCallNoticeKey = 0x4D43;

	FString MountCallStateText(const colony::CallView& View)
	{
		const int32 Seconds = View.waitSeconds;
		const FString Wait = Seconds > 90 ? FString::Printf(TEXT("%d min"), (Seconds + 59) / 60) : FString::Printf(TEXT("%d s"), Seconds);
		switch (View.state)
		{
		case colony::CallState::None: return TEXT("ride one and it is yours");
		case colony::CallState::Away: return TEXT("comes when you call");
		case colony::CallState::Here: return TEXT("here");
		case colony::CallState::Coming: return TEXT("on its way");
		case colony::CallState::Leaving: return TEXT("leaving");
		case colony::CallState::Hurt: return TEXT("lying hurt");
		case colony::CallState::Resting: return FString::Printf(TEXT("resting, %s"), *Wait);
		case colony::CallState::Dead: return FString::Printf(TEXT("lost, another in %s"), *Wait);
		}
		return FString();
	}

	/** The next of the player's mounts after `From`, round again; -1: they have none. */
	int32 MountCallNext(const std::array<colony::CallView, colony::kCallKinds>& Views, int32 From)
	{
		for (int32 Step = 1; Step <= colony::kCallKinds; ++Step)
		{
			const int32 Kind = (From + Step + colony::kCallKinds) % colony::kCallKinds;
			if (Views[static_cast<size_t>(Kind)].state != colony::CallState::None)
			{
				return Kind;
			}
		}
		return -1;
	}
}

bool UMountCallSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UMountCallSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMountCallSubsystem, STATGROUP_Tickables);
}

void UMountCallSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USimSubsystem* Bridge = Collection.InitializeDependency<USimSubsystem>())
	{
		EventHandle = Bridge->OnSimEvent.AddUObject(this, &UMountCallSubsystem::OnSimEvent);
		EventSource = Bridge;
	}
}

void UMountCallSubsystem::Deinitialize()
{
	if (USimSubsystem* Bridge = EventSource.Get())
	{
		Bridge->OnSimEvent.Remove(EventHandle);
	}
	Super::Deinitialize();
}

void UMountCallSubsystem::OnSimEvent(const colony::Event& Event)
{
	const USimSubsystem* Bridge = EventSource.Get();
	if (Event.type != colony::EventType::MountCall || !Bridge)
	{
		return;
	}
	// 0 called: a whistle for an animal (a machine is heard coming).
	if (Event.part == 0 && Event.count != static_cast<int>(colony::CallKind::Motorcycle))
	{
		const colony::ThingView* Me = Bridge->GetCurrentSnapshot().find(Event.thing);
		USoundSubsystem* Sounds = GetWorld() ? GetWorld()->GetSubsystem<USoundSubsystem>() : nullptr;
		if (Me && Sounds)
		{
			Sounds->PlayCue(TEXT("Player_Whistle"), Bridge->SimToWorld(Me->x, Me->y, Me->level) + FVector(0.0, 0.0, 165.0));
		}
	}
	if (!Event.message.empty())
	{
		FString Told = UTF8_TO_TCHAR(Event.message.c_str());
		Told[0] = FChar::ToUpper(Told[0]);
		const bool bGood = Event.part == 4;
		ScreenNotices::Add(Told, bGood ? FColor(150, 220, 150) : FColor(255, 200, 110), 7.0f, MountCallNoticeKey);
	}
}

void UMountCallSubsystem::CallMount(int32 Kind)
{
	USimSubsystem* Bridge = EventSource.Get();
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!Bridge || !Bridge->GetSim() || !PC)
	{
		return;
	}
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	const FVector Ahead = FRotator(0.0, Look.Yaw, 0.0).Vector();
	colony::MountCallCommand Command;
	Command.kind = Kind;
	Command.viewX = static_cast<float>(Ahead.X);
	Command.viewY = static_cast<float>(Ahead.Y);
	Bridge->Submit(Command);
}

void UMountCallSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* World = GetWorld();
	const USimSubsystem* Bridge = EventSource.Get();
	const colony::Sim* Sim = Bridge ? Bridge->GetColonySim() : nullptr;  // it keeps them, whichever map is viewed
	const UProtagonistSubsystem* Protagonist = World ? World->GetSubsystem<UProtagonistSubsystem>() : nullptr;
	const UColonyHudSubsystem* Hud = World ? World->GetSubsystem<UColonyHudSubsystem>() : nullptr;
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	// While the game is paused the same key steps it (USimSubsystem).
	const bool bCan = Sim && Protagonist && PC && Protagonist->GetControlled() != colony::kNoEntity && Bridge->GetSpeed() > 0 &&
		!Protagonist->IsDeathScreenUp() && !UFilmSubsystem::IsFilming(World) && !(Hud && (Hud->IsMainMenuOpen() || Hud->IsGameMenuOpen()));
	if (!bCan)
	{
		bHeld = false;
		bListUp = false;
		return;
	}
	if (!bHeld)
	{
		if (!Rim3DKeys::WasPressed(PC, ERim3DAction::CallMount))
		{
			return;
		}
		bHeld = true;
		bListUp = false;
		HeldFor = 0.0f;
	}
	const bool bDown = Rim3DKeys::IsDown(PC, ERim3DAction::CallMount);
	if (bDown)
	{
		HeldFor += FMath::Min(DeltaTime, 0.1f);
		const auto Views = Sim->mountCalls();
		if (!bListUp && HeldFor >= MountCallHoldSeconds)
		{
			// The one called last first.
			bListUp = true;
			LitFor = 0.0f;
			Lit = -1;
			for (int32 Kind = 0; Kind < colony::kCallKinds; ++Kind)
			{
				if (Views[static_cast<size_t>(Kind)].last)
				{
					Lit = Kind;
				}
			}
			if (Lit < 0)
			{
				Lit = MountCallNext(Views, -1);
			}
		}
		else if (bListUp)
		{
			LitFor += FMath::Min(DeltaTime, 0.1f);
			if (LitFor >= MountCallLitSeconds)
			{
				LitFor = 0.0f;
				Lit = MountCallNext(Views, Lit);
			}
		}
		if (bListUp && GMountCallShowUi.GetValueOnGameThread() != 0)
		{
			DrawList(*Bridge);
		}
		return;
	}
	bHeld = false;
	CallMount(bListUp ? Lit : -1);
	bListUp = false;
}

void UMountCallSubsystem::DrawList(const USimSubsystem& Bridge) const
{
	const ImGui::FScopedContext ScopedContext;
	const ImGuiViewport* Viewport = ScopedContext ? ImGui::GetMainViewport() : nullptr;
	if (!Viewport || Viewport->Size.x <= 0.0f || Viewport->Size.y <= 0.0f)
	{
		return;
	}
	static const TCHAR* const Kinds[colony::kCallKinds] = {TEXT("Horse"), TEXT("Utahraptor"), TEXT("Motorcycle")};
	const auto Views = Bridge.GetColonySim()->mountCalls();
	const float Scale = FMath::Clamp(Viewport->Size.y / 1080.0f, 0.75f, 3.0f);
	const float Size = 21.0f * Scale;
	const float Pad = 14.0f * Scale;
	const float Row = Size * 1.6f;
	const float Wide = 470.0f * Scale;
	const float Tall = Row * (static_cast<float>(colony::kCallKinds) + 0.9f) + Pad * 2.0f;
	const ImVec2 Low(Viewport->Pos.x + (Viewport->Size.x - Wide) * 0.5f, Viewport->Pos.y + Viewport->Size.y * 0.78f - Tall);
	ImFont* Font = ImGui::GetFont();
	ImDrawList* Draw = ImGui::GetForegroundDrawList();
	Draw->AddRectFilled(Low, ImVec2(Low.x + Wide, Low.y + Tall), ImGui::GetColorU32(ImVec4(0.030f, 0.045f, 0.040f, 0.86f)), 3.0f * Scale);
	const auto Write = [&](float X, float Y, float TextSize, const ImVec4& Color, const FString& Text)
	{
		const FTCHARToUTF8 Utf8(*Text);
		Draw->AddText(Font, TextSize, ImVec2(X, Y), ImGui::GetColorU32(Color), Utf8.Get(), Utf8.Get() + Utf8.Length());
	};
	Write(Low.x + Pad, Low.y + Pad, Size * 0.8f, ImVec4(0.66f, 0.70f, 0.67f, 1.0f), TEXT("Let go to call"));
	for (int32 Kind = 0; Kind < colony::kCallKinds; ++Kind)
	{
		const colony::CallView& View = Views[static_cast<size_t>(Kind)];
		const float Y = Low.y + Pad + Row * (static_cast<float>(Kind) + 0.9f);
		const bool bHas = View.state != colony::CallState::None;
		if (Kind == Lit)
		{
			Draw->AddRectFilled(ImVec2(Low.x + Pad * 0.4f, Y - Row * 0.18f), ImVec2(Low.x + Wide - Pad * 0.4f, Y + Row * 0.82f),
				ImGui::GetColorU32(ImVec4(0.36f, 0.30f, 0.16f, 0.9f)), 3.0f * Scale);
		}
		const ImVec4 Color = bHas ? ImVec4(0.93f, 0.91f, 0.86f, 1.0f) : ImVec4(0.52f, 0.55f, 0.53f, 1.0f);
		FString Name = Kinds[Kind];
		const FString Own = UTF8_TO_TCHAR(View.label.c_str());
		if (bHas && !Own.Equals(Name, ESearchCase::IgnoreCase))
		{
			Name = FString::Printf(TEXT("%s (%s)"), *Own, *Name.ToLower());
		}
		Write(Low.x + Pad, Y, Size, Color, Name);
		const FString State = MountCallStateText(View);
		const FTCHARToUTF8 Utf8(*State);
		const float StateWide = Font->CalcTextSizeA(Size * 0.85f, FLT_MAX, 0.0f, Utf8.Get(), Utf8.Get() + Utf8.Length()).x;
		Write(Low.x + Wide - Pad - StateWide, Y + Size * 0.08f, Size * 0.85f, Color, State);
	}
}
