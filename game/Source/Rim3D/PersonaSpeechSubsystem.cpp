#include "PersonaSpeechSubsystem.h"

#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

#include <imgui.h>

#include "CharacterProfileSubsystem.h"
#include "ColonyHudStyle.h"
#include "ColonyHudSubsystem.h"
#include "FilmSubsystem.h"
#include "KeyBindings.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Persona.h"
#include "ColonySim/Sim.h"

namespace
{
	TAutoConsoleVariable<int32> GPersonaSpeechShowUi(
		TEXT("Persona.UI"), 1, TEXT("1 shows what the ship's persona says by itself, 0 hides it."), ECVF_Default);

	constexpr float PersonaSpeechFade = 0.35f;
}

bool UPersonaSpeechSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UPersonaSpeechSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPersonaSpeechSubsystem, STATGROUP_Tickables);
}

void UPersonaSpeechSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USimSubsystem* Bridge = Collection.InitializeDependency<USimSubsystem>())
	{
		EventHandle = Bridge->OnSimEvent.AddUObject(this, &UPersonaSpeechSubsystem::OnSimEvent);
		EventSource = Bridge;
	}
}

void UPersonaSpeechSubsystem::Deinitialize()
{
	if (USimSubsystem* Bridge = EventSource.Get())
	{
		Bridge->OnSimEvent.Remove(EventHandle);
	}
	Super::Deinitialize();
}

void UPersonaSpeechSubsystem::OnSimEvent(const colony::Event& Event)
{
	const USimSubsystem* Bridge = EventSource.Get();
	const bool bSpoke = Event.type == colony::EventType::PersonaSpoke && Event.count != 0;  // (what it was asked is read on its page)
	if ((!bSpoke && Event.type != colony::EventType::StoryLogFound) || !Bridge || !Bridge->GetSim() || !Event.def.valid())
	{
		return;
	}
	if (SpeechGeneration != Bridge->GetSimGeneration())
	{
		SpeechGeneration = Bridge->GetSimGeneration();
		Waiting.Reset();
		Into = 0.0f;
	}
	const colony::Def& Persona = Bridge->GetSim()->defs().get(Event.def);
	if (!bSpoke)
	{
		// A call answered in a scene has been heard already, and so have words a talk scene plays (the event counts 1).
		if (Persona.text("kind") == "call" && !Persona.flag("inScene") && Event.count == 0)
		{
			HearCall(Persona.text("text"));
		}
		return;
	}
	const colony::PersonaWords Words = colony::personaWords(Persona, Event.message);
	if (!Words.found || Words.text.empty())
	{
		return;
	}
	FSpeechLine Line;
	Line.Name = UTF8_TO_TCHAR(Persona.label().c_str());
	Line.Text = UTF8_TO_TCHAR(Words.text.c_str());
	Line.Seconds = FMath::Clamp(2.0f + static_cast<float>(Words.text.size()) / 15.0f, 5.0f, 28.0f);
	Waiting.Add(MoveTemp(Line));
}

void UPersonaSpeechSubsystem::HearCall(const std::string& Text)
{
	// "Speaker: words", with an empty line between one and the next.
	TArray<FString> Said;
	const FString Whole = UTF8_TO_TCHAR(Text.c_str());
	Whole.ParseIntoArray(Said, TEXT("\n\n"));
	for (const FString& One : Said)
	{
		FSpeechLine Line;
		if (!One.Split(TEXT(": "), &Line.Name, &Line.Text))
		{
			Line.Text = One;
		}
		Line.bPersona = false;
		Line.Seconds = FMath::Clamp(1.5f + static_cast<float>(Line.Text.Len()) / 15.0f, 3.0f, 28.0f);
		Waiting.Add(MoveTemp(Line));
	}
}

void UPersonaSpeechSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* World = GetWorld();
	const USimSubsystem* Bridge = EventSource.Get();
	if (Waiting.IsEmpty() || !World || !Bridge || !Bridge->GetSim() || GPersonaSpeechShowUi.GetValueOnGameThread() == 0)
	{
		return;
	}
	if (SpeechGeneration != Bridge->GetSimGeneration())
	{
		Waiting.Reset();  // another game
		Into = 0.0f;
		return;
	}
	// It waits for a scene, a menu, the death screen; on the profile its page has it already.
	const UColonyHudSubsystem* Hud = World->GetSubsystem<UColonyHudSubsystem>();
	const UProtagonistSubsystem* Protagonist = World->GetSubsystem<UProtagonistSubsystem>();
	const UCharacterProfileSubsystem* Profile = World->GetSubsystem<UCharacterProfileSubsystem>();
	if (UFilmSubsystem::IsFilming(World) || (Hud && (Hud->IsMainMenuOpen() || Hud->IsGameMenuOpen())) || (Protagonist && Protagonist->IsDeathScreenUp()))
	{
		return;
	}
	if (Profile && Profile->IsOpen())
	{
		if (Profile->GetPage() == ECharacterPage::Persona)
		{
			Waiting.Reset();
			Into = 0.0f;
		}
		return;
	}
	const ImGui::FScopedContext ScopedContext;
	const ImGuiViewport* Viewport = ScopedContext ? ImGui::GetMainViewport() : nullptr;
	if (!Viewport || Viewport->Size.x <= 0.0f || Viewport->Size.y <= 0.0f)
	{
		return;
	}
	if (Into <= 0.0f)
	{
		++Shown;
	}
	Into += FMath::Min(DeltaTime, 0.1f);
	const FSpeechLine& Line = Waiting[0];
	const float Alpha = FMath::Clamp(FMath::Min(Into, Line.Seconds - Into) / PersonaSpeechFade, 0.0f, 1.0f);
	const float Scale = FMath::Clamp(Viewport->Size.y / 1080.0f, 0.75f, 3.0f);
	const float Wide = FMath::Min(Viewport->Size.x * 0.5f, 760.0f * Scale);
	const float Size = 21.0f * Scale;
	const float Pad = 14.0f * Scale;
	ImFont* Font = ImGui::GetFont();
	const FTCHARToUTF8 Text(*Line.Text);
	const FTCHARToUTF8 Name(*Line.Name);
	const FTCHARToUTF8 Hint(*FString::Printf(TEXT("%s: talk"), *Rim3DKeys::GetKeyLabel(ERim3DAction::CharacterProfile)));
	const ImVec2 Room = Font->CalcTextSizeA(Size, FLT_MAX, Wide - Pad * 2.0f, Text.Get(), Text.Get() + Text.Length());
	const float Tall = Room.y + Size * 1.35f + Pad * 2.0f;
	// Clear of the health and weapon boxes at the bottom.
	const ImVec2 Low(Viewport->Pos.x + (Viewport->Size.x - Wide) * 0.5f, Viewport->Pos.y + Viewport->Size.y * 0.80f - Tall);
	const ImVec2 High(Low.x + Wide, Low.y + Tall);
	const auto Shade = [Alpha](float R, float G, float B, float A) { return ImGui::GetColorU32(ImVec4(R, G, B, A * Alpha)); };
	ImDrawList* Draw = ImGui::GetBackgroundDrawList();
	Draw->AddRectFilled(Low, High, Shade(0.030f, 0.045f, 0.040f, 0.82f), 3.0f * Scale);
	const ImU32 Its = Line.bPersona ? Shade(1.0f, 0.82f, 0.55f, 1.0f) : Shade(0.72f, 0.86f, 0.95f, 1.0f);
	Draw->AddRectFilled(Low, ImVec2(Low.x + 3.0f * Scale, High.y), Its);
	Draw->AddText(Font, Size * 0.85f, ImVec2(Low.x + Pad, Low.y + Pad), Its, Name.Get(), Name.Get() + Name.Length());
	if (Line.bPersona)
	{
		const float HintWide = Font->CalcTextSizeA(Size * 0.75f, FLT_MAX, 0.0f, Hint.Get(), Hint.Get() + Hint.Length()).x;
		Draw->AddText(Font, Size * 0.75f, ImVec2(High.x - Pad - HintWide, Low.y + Pad), Shade(0.66f, 0.70f, 0.67f, 0.9f), Hint.Get(), Hint.Get() + Hint.Length());
	}
	Draw->AddText(Font, Size, ImVec2(Low.x + Pad, Low.y + Pad + Size * 1.35f), Shade(0.93f, 0.91f, 0.86f, 1.0f), Text.Get(), Text.Get() + Text.Length(), Wide - Pad * 2.0f);
	if (Into >= Line.Seconds)
	{
		Waiting.RemoveAt(0);
		Into = 0.0f;
	}
}
