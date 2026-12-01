#include "LettersSubsystem.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "InputCoreTypes.h"
#include <imgui.h>
#include "ColonyHudStyle.h"
#include "ColonyHudSubsystem.h"
#include "KeyBindings.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Narrator.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

#include <string>

namespace
{
	constexpr double LettersBannerSeconds = 6.0;  // the banner across the top
	constexpr int32 LettersKept = 40;
	constexpr int32 LettersTabsShown = 8;

	ImVec4 LettersKindColour(uint8 Kind)
	{
		switch (Kind)
		{
		case 0: return ImVec4(0.86f, 0.22f, 0.20f, 1.0f);  // big threat: red
		case 1: return ImVec4(0.95f, 0.55f, 0.18f, 1.0f);  // bad: orange
		case 3: return ImVec4(0.30f, 0.58f, 0.95f, 1.0f);  // good: blue
		default: return ImVec4(0.55f, 0.62f, 0.70f, 1.0f); // neutral: grey-blue
		}
	}

	FString LettersCapital(const std::string& Text)
	{
		FString Out = UTF8_TO_TCHAR(Text.c_str());
		if (!Out.IsEmpty())
		{
			Out[0] = FChar::ToUpper(Out[0]);
		}
		return Out;
	}

	FString LettersWhen(int64 Seconds)
	{
		const int64 Day = Seconds / colony::kSecondsPerDay + 1;
		const int64 Hour = (Seconds % colony::kSecondsPerDay) / 3600;
		return FString::Printf(TEXT("day %lld, %02lld:00"), Day, Hour);
	}
}

bool ULettersSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId ULettersSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULettersSubsystem, STATGROUP_Tickables);
}

void ULettersSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USimSubsystem* Bridge = Collection.InitializeDependency<USimSubsystem>())
	{
		BridgeSource = Bridge;
		EventHandle = Bridge->OnSimEvent.AddUObject(this, &ULettersSubsystem::OnSimEvent);
	}
}

void ULettersSubsystem::Deinitialize()
{
	if (USimSubsystem* Bridge = BridgeSource.Get())
	{
		Bridge->OnSimEvent.Remove(EventHandle);
	}
	Super::Deinitialize();
}

void ULettersSubsystem::OnSimEvent(const colony::Event& Event)
{
	if (Event.type != colony::EventType::Letter)
	{
		return;
	}
	USimSubsystem* Bridge = BridgeSource.Get();
	const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
	if (!Sim || Bridge->IsTitleBackdrop())
	{
		return;
	}
	FLetter Letter;
	Letter.Title = Event.def.valid() ? LettersCapital(Sim->defs().get(Event.def).label()) : FString(TEXT("Event"));
	Letter.Text = UTF8_TO_TCHAR(Event.message.c_str());
	Letter.Kind = static_cast<uint8>(FMath::Clamp(Event.count, 0, 3));
	Letter.Points = Event.amount;
	Letter.At = Sim->time().seconds;
	Letter.ShownAt = FPlatformTime::Seconds();
	Letters.Add(MoveTemp(Letter));
	if (Letters.Num() > LettersKept)
	{
		Letters.RemoveAt(0, Letters.Num() - LettersKept);
	}
	++LettersSeen;
}

bool ULettersSubsystem::TakesEscape() const
{
	return bEventsWindow || EscFrame == GFrameCounter;
}

void ULettersSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	USimSubsystem* Bridge = BridgeSource.Get();
	if (!Bridge || !Bridge->GetSim() || Bridge->IsTitleBackdrop())
	{
		bEventsWindow = false;
		UpdateCursor(false);
		return;
	}
	if (LastSim != Bridge->GetSim())
	{
		LastSim = Bridge->GetSim();  // a new game or a load: its letters start over
		Letters.Reset();
		bEventsWindow = false;
	}
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (Rim3DKeys::WasPressed(PC, ERim3DAction::EventsWindow))
		{
			bEventsWindow = !bEventsWindow;
		}
		else if (bEventsWindow && PC->WasInputKeyJustPressed(EKeys::Escape))
		{
			bEventsWindow = false;
			EscFrame = GFrameCounter;  // this Esc closed the window: it does not also bring up the menu
		}
	}
	UpdateCursor(bEventsWindow);
	Draw(*Bridge);
}

// The mouse over the walking view while the window is open (as the inventory does); the overseer view has it anyway.
void ULettersSubsystem::UpdateCursor(bool bWant)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const UProtagonistSubsystem* Protagonist = World ? World->GetSubsystem<UProtagonistSubsystem>() : nullptr;
	const UColonyHudSubsystem* Hud = World ? World->GetSubsystem<UColonyHudSubsystem>() : nullptr;
	const bool bWalking = Protagonist && Protagonist->IsDirectMode() && !Protagonist->IsBuildUiOpen() && !(Hud && Hud->IsMainMenuOpen());
	if (!PC)
	{
		bCursorTaken = false;
		return;
	}
	if (bWant && bWalking)
	{
		if (!bCursorTaken || !PC->bShowMouseCursor)
		{
			bCursorTaken = true;
			Rim3DKeys::SetGameKeysBlocked(true);
			PC->bShowMouseCursor = true;
			FInputModeGameAndUI InputMode;
			InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			InputMode.SetHideCursorDuringCapture(false);
			PC->SetInputMode(InputMode);
		}
		return;
	}
	if (bCursorTaken)
	{
		bCursorTaken = false;
		if (!(Protagonist && Protagonist->IsBuildUiOpen()))
		{
			Rim3DKeys::SetGameKeysBlocked(false);
		}
		if (bWalking)
		{
			PC->bShowMouseCursor = false;
			PC->SetInputMode(FInputModeGameOnly());
		}
	}
}

void ULettersSubsystem::Draw(USimSubsystem& Bridge)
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
	const UColonyHudSubsystem* Hud = GetWorld()->GetSubsystem<UColonyHudSubsystem>();
	if (Hud && Hud->IsMainMenuOpen())
	{
		return;
	}
	const float Scale = FMath::Clamp(Viewport->Size.y / 1080.0f, 1.0f, 2.0f);
	ColonyHud::ApplyFrameStyle(Scale);
	const double Now = FPlatformTime::Seconds();

	// The newest letter as a banner across the top for a few seconds, fading out.
	if (Letters.Num() > 0 && Now - Letters.Last().ShownAt < LettersBannerSeconds)
	{
		const FLetter& Newest = Letters.Last();
		const float Age = static_cast<float>(Now - Newest.ShownAt);
		const float Alpha = FMath::Clamp(FMath::Min(Age / 0.25f, (static_cast<float>(LettersBannerSeconds) - Age) / 0.8f), 0.0f, 1.0f);
		const ImVec4 Colour = LettersKindColour(Newest.Kind);
		ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x * 0.5f, Viewport->Pos.y + 70.0f * Scale), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
		ImGui::SetNextWindowSizeConstraints(ImVec2(320.0f * Scale, 0.0f), ImVec2(640.0f * Scale, 400.0f * Scale));
		ImGui::SetNextWindowBgAlpha(0.88f * Alpha);
		ImGui::PushStyleVar(ImGuiStyleVar_Alpha, Alpha);
		ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(Colour.x, Colour.y, Colour.z, 0.9f));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 2.0f * Scale);
		const ImGuiWindowFlags Flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
			ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs;
		if (ImGui::Begin("##LetterBanner", nullptr, Flags))
		{
			ImGui::TextColored(Colour, "%s", TCHAR_TO_UTF8(*Newest.Title));
			ImGui::PushTextWrapPos(600.0f * Scale);
			ImGui::TextUnformatted(TCHAR_TO_UTF8(*Newest.Text));
			ImGui::PopTextWrapPos();
		}
		ImGui::End();
		ImGui::PopStyleVar(2);
		ImGui::PopStyleColor();
	}

	// The stack of letters at the right edge, newest on top: hover for the text, right-click puts one away.
	if (Letters.Num() > 0)
	{
		const float TabWide = 190.0f * Scale;
		float Y = Viewport->Pos.y + Viewport->Size.y * 0.30f;
		int32 Shown = 0;
		for (int32 I = Letters.Num() - 1; I >= 0 && Shown < LettersTabsShown; --I, ++Shown)
		{
			const FLetter& Letter = Letters[I];
			const ImVec4 Colour = LettersKindColour(Letter.Kind);
			ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x - TabWide - 8.0f * Scale, Y), ImGuiCond_Always);
			ImGui::SetNextWindowSize(ImVec2(TabWide, 0.0f), ImGuiCond_Always);
			ImGui::SetNextWindowBgAlpha(0.80f);
			ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(Colour.x, Colour.y, Colour.z, 0.8f));
			const FString Id = FString::Printf(TEXT("##LetterTab%d"), I);
			const ImGuiWindowFlags Flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
				ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_AlwaysAutoResize;
			bool bRemove = false;
			if (ImGui::Begin(TCHAR_TO_UTF8(*Id), nullptr, Flags))
			{
				ImGui::TextColored(Colour, "%s", TCHAR_TO_UTF8(*Letter.Title));
				if (ImGui::IsWindowHovered())
				{
					ImGui::BeginTooltip();
					ImGui::PushTextWrapPos(420.0f * Scale);
					ImGui::TextUnformatted(TCHAR_TO_UTF8(*Letter.Text));
					ImGui::TextColored(ColonyHud::TextFaint(), "%s", TCHAR_TO_UTF8(*LettersWhen(Letter.At)));
					if (Letter.Points > 0.0f)
					{
						ImGui::TextColored(ColonyHud::TextFaint(), "Threat points %.0f", Letter.Points);
					}
					ImGui::TextColored(ColonyHud::TextFaint(), "Right-click to put it away");
					ImGui::PopTextWrapPos();
					ImGui::EndTooltip();
					bRemove = ImGui::IsMouseClicked(ImGuiMouseButton_Right);
				}
				Y += ImGui::GetWindowHeight() + 4.0f * Scale;
			}
			ImGui::End();
			ImGui::PopStyleColor();
			if (bRemove)
			{
				Letters.RemoveAt(I);
			}
		}
	}

	if (bEventsWindow)
	{
		DrawEventsWindow(Bridge, Scale);
	}
}

// L: the narrator, what the next raid would be scaled to and why, recent letters, and a button for each event.
void ULettersSubsystem::DrawEventsWindow(USimSubsystem& Bridge, float Scale)
{
	const colony::Sim& Sim = *Bridge.GetSim();
	const colony::Snapshot& Snap = Bridge.GetCurrentSnapshot();
	const colony::DefDatabase& Defs = Sim.defs();
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x * 0.5f, Viewport->Pos.y + Viewport->Size.y * 0.5f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSize(ImVec2(560.0f * Scale, 620.0f * Scale), ImGuiCond_Appearing);
	bool bOpen = true;
	if (ImGui::Begin("Events###EventsWindow", &bOpen, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse))
	{
		const colony::NarratorView& N = Snap.narrator;
		if (N.narrator.valid())
		{
			ImGui::TextColored(ColonyHud::Accent(), "%s", TCHAR_TO_UTF8(*LettersCapital(Defs.get(N.narrator).label())));
			if (N.difficulty.valid())
			{
				ImGui::SameLine();
				ImGui::TextColored(ColonyHud::TextDim(), "on %s", TCHAR_TO_UTF8(*FString(UTF8_TO_TCHAR(Defs.get(N.difficulty).label().c_str()))));
			}
		}
		else
		{
			ImGui::TextColored(ColonyHud::TextDim(), "No narrator: events come only from the buttons below.");
		}
		ImGui::Separator();
		ImGui::TextColored(ColonyHud::Accent(), "What raids are scaled to");
		ImGui::Text("Colony wealth: %.0f", N.wealth);
		ImGui::Text("Threat points now: %.0f", N.threatPoints);
		ImGui::Text("Adapted for: %.1f days", Sim.raids().state().adaptDays);
		ImGui::PushTextWrapPos(0.0f);
		ImGui::TextColored(ColonyHud::TextFaint(),
			"Raids, packs and machine clusters get bigger with your wealth (buildings, items, weapons and armour count most), "
			"how many colonists you have, and how long things have gone well; they ease off after you lose people. "
			"Each threat buys its attackers with these points.");
		ImGui::PopTextWrapPos();
		const int64 NextThreat = Sim.narrator().nextThreatAt();
		if (NextThreat >= 0)
		{
			const double Hours = static_cast<double>(NextThreat - Snap.gameSeconds) / 3600.0;
			if (Hours > 0.0)
			{
				ImGui::Text("Next big threat due in about %.0f hours", Hours);
			}
			else
			{
				ImGui::Text("A big threat is due now");
			}
		}
		ImGui::Text("Events so far: %u", N.incidents);
		for (const colony::NarratorConditionView& C : N.conditions)
		{
			if (C.incident.valid())
			{
				const double Left = static_cast<double>(C.endsAt - Snap.gameSeconds) / 3600.0;
				ImGui::BulletText("%s, %.0f hours left", TCHAR_TO_UTF8(*LettersCapital(Defs.get(C.incident).label())), FMath::Max(0.0, Left));
			}
		}

		ImGui::Separator();
		ImGui::TextColored(ColonyHud::Accent(), "Recent");
		if (Letters.Num() == 0)
		{
			ImGui::TextColored(ColonyHud::TextFaint(), "Nothing yet.");
		}
		for (int32 I = Letters.Num() - 1; I >= 0 && I >= Letters.Num() - 10; --I)
		{
			const FLetter& Letter = Letters[I];
			ImGui::TextColored(LettersKindColour(Letter.Kind), "%s", TCHAR_TO_UTF8(*Letter.Title));
			ImGui::SameLine();
			ImGui::TextColored(ColonyHud::TextFaint(), "%s", TCHAR_TO_UTF8(*LettersWhen(Letter.At)));
			if (ImGui::IsItemHovered())
			{
				ImGui::SetTooltip("%s", TCHAR_TO_UTF8(*Letter.Text));
			}
		}

		ImGui::Separator();
		ImGui::TextColored(ColonyHud::Accent(), "Make one happen now");
		ImGui::TextColored(ColonyHud::TextFaint(), "Threats come at the colony's threat points. Some need things (power, a roof, a hostile faction).");
		int32 Column = 0;
		for (const colony::DefId Id : Defs.idsOfKind("Incidents"))
		{
			const colony::Def& Def = Defs.get(Id);
			const std::string Letter = Def.text("letter", "NeutralEvent");
			const uint8 Kind = Letter == "ThreatBig" ? 0 : Letter == "NegativeEvent" ? 1 : Letter == "PositiveEvent" ? 3 : 2;
			if (Column % 3 != 0)
			{
				ImGui::SameLine();
			}
			ImGui::PushStyleColor(ImGuiCol_Text, LettersKindColour(Kind));
			const FString Label = LettersCapital(Def.label()) + TEXT("##fire") + FString(UTF8_TO_TCHAR(Def.defName().c_str()));
			if (ImGui::Button(TCHAR_TO_UTF8(*Label), ImVec2(170.0f * Scale, 0.0f)))
			{
				Bridge.Submit(colony::FireIncidentCommand{Def.defName(), 0.0f});
			}
			ImGui::PopStyleColor();
			++Column;
		}
		ImGui::Separator();
		ImGui::TextColored(ColonyHud::TextFaint(), "%s or Esc closes this", TCHAR_TO_UTF8(*Rim3DKeys::GetKeyLabel(ERim3DAction::EventsWindow)));
	}
	ImGui::End();
	if (!bOpen)
	{
		bEventsWindow = false;
	}
}
