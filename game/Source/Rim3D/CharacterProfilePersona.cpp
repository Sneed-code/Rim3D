// The page of the ship's persona on the main character's profile (docs/design/persona.md): what it says to do next, what it can be
// asked, and everything it has said, to read again. It is no item: the page is there for good once the core has been found.
#include "CharacterProfileSubsystem.h"

#include <imgui.h>

#include "CharacterProfileCanvas.h"
#include "ColonyHudStyle.h"
#include "SimSubsystem.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Persona.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

#include <string>
#include <vector>

namespace
{
	constexpr float CpPersonaSideWide = 470.0f;
	constexpr float CpPersonaAskWide = 470.0f;
	constexpr float CpPersonaGap = 18.0f;
	/** Its own colour, the lamp of its eye: as in the scene (Scenes/ShipCore.json). */
	ImVec4 CpPersonaLamp(float Alpha = 1.0f) { return ImVec4(1.0f, 0.82f, 0.55f, Alpha); }

	FString CpPersonaText(const std::string& Value) { return FString(UTF8_TO_TCHAR(Value.c_str())); }

	/** Its eye: a lens in a ring of screws that looks at the mouse. */
	void CpPersonaEye(const FCpCanvas& C, float X, float Y, float Radius)
	{
		const ImVec2 Middle = C.At(X, Y);
		const float R = Radius * C.S;
		C.Draw->AddCircleFilled(Middle, R, IM_COL32(34, 37, 36, 255), 48);
		C.Draw->AddCircle(Middle, R, IM_COL32(92, 98, 94, 255), 48, 2.0f * C.S);
		C.Draw->AddCircle(Middle, R * 0.80f, IM_COL32(12, 14, 13, 255), 48, 3.0f * C.S);
		for (int32 Index = 0; Index < 8; ++Index)
		{
			const float Angle = (Index + 0.5f) * UE_TWO_PI / 8.0f;
			const ImVec2 At(Middle.x + FMath::Cos(Angle) * R * 0.90f, Middle.y + FMath::Sin(Angle) * R * 0.90f);
			C.Draw->AddCircleFilled(At, R * 0.045f, IM_COL32(120, 124, 118, 255), 8);
			C.Draw->AddLine(ImVec2(At.x - R * 0.03f, At.y), ImVec2(At.x + R * 0.03f, At.y), IM_COL32(30, 32, 30, 255), FMath::Max(1.0f, C.S));
		}
		C.Draw->AddCircleFilled(Middle, R * 0.74f, IM_COL32(9, 11, 12, 255), 48);
		// The pupil leans towards the mouse, never out of the glass.
		const ImVec2 Mouse = ImGui::GetIO().MousePos;
		const FVector2f Way(Mouse.x - Middle.x, Mouse.y - Middle.y);
		const float Far = Way.Size();
		const float Lean = FMath::Min(Far / FMath::Max(R * 6.0f, 1.0f), 1.0f) * R * 0.24f;
		const ImVec2 Pupil(Middle.x + (Far > 1.0f ? Way.X / Far * Lean : 0.0f), Middle.y + (Far > 1.0f ? Way.Y / Far * Lean : 0.0f));
		for (int32 Ring = 6; Ring > 0; --Ring)
		{
			C.Draw->AddCircleFilled(Pupil, R * 0.07f * Ring, ImGui::GetColorU32(CpPersonaLamp(0.10f + 0.05f * (6 - Ring))), 32);
		}
		C.Draw->AddCircleFilled(Pupil, R * 0.13f, ImGui::GetColorU32(ImVec4(1.0f, 0.95f, 0.85f, 1.0f)), 24);
		C.Draw->AddCircleFilled(ImVec2(Middle.x - R * 0.30f, Middle.y - R * 0.34f), R * 0.10f, IM_COL32(255, 255, 255, 38), 16);
	}
}

void UCharacterProfileSubsystem::DrawPersona(const FCpCanvas& C, const colony::Sim& Sim, const colony::Snapshot& Snap)
{
	Stats.PersonaTopics = 0;
	Stats.PersonaLines = 0;
	const colony::PersonaView& Persona = Snap.persona;
	if (!Persona.def.valid())
	{
		C.Text(960.0f, 500.0f, 28.0f, ColonyHud::TextDim(), TEXT("There is nobody here yet."), 0.5f);
		return;
	}
	const colony::Def& Words = Sim.defs().get(Persona.def);

	// Who it is, and what it says to do next.
	const float High = CpBottom - CpTop;
	C.Panel(CpLeft, CpTop, CpPersonaSideWide, High);
	const float In = CpLeft + 24.0f;
	const float InWide = CpPersonaSideWide - 48.0f;
	CpPersonaEye(C, In + 58.0f, CpTop + 84.0f, 58.0f);
	C.Text(In + 136.0f, CpTop + 34.0f, 34.0f, CpPersonaLamp(), CpCap(Words.label()));
	C.Text(In + 136.0f, CpTop + 76.0f, 18.0f, ColonyHud::TextDim(), CpPersonaText(Words.text("title")), 0.0f, InWide - 136.0f);
	float Y = CpTop + 172.0f;
	Y += C.Text(In, Y, 19.0f, ColonyHud::TextDim(), CpPersonaText(Words.text("about")), 0.0f, InWide) + 30.0f;
	C.Heading(In, Y, TEXT("What next"));
	Y += 36.0f;
	Y += C.Text(In, Y, 22.0f, ColonyHud::TextMain(), CpPersonaText(Persona.next), 0.0f, InWide) + 20.0f;
	for (const colony::QuestView& Quest : Snap.quests)
	{
		if (Quest.id != Persona.nextQuest || Persona.nextQuest == 0)
		{
			continue;
		}
		C.Fill(In, Y, 3.0f, 24.0f, ColonyHud::Ember());
		Y += C.Text(In + 14.0f, Y, 20.0f, ColonyHud::Ember(), CpCap(Quest.label), 0.0f, InWide - 14.0f) + 6.0f;
		for (const colony::QuestView::Step& Step : Quest.steps)
		{
			if (!Step.done)
			{
				Y += C.Text(In + 14.0f, Y, 19.0f, ColonyHud::TextDim(), CpPersonaText(Step.label), 0.0f, InWide - 14.0f) + 6.0f;
				break;
			}
		}
	}

	// Everything it has said, the newest at the bottom.
	const float SaidLeft = CpLeft + CpPersonaSideWide + CpPersonaGap;
	const float SaidWide = CpRight - CpPersonaAskWide - CpPersonaGap - SaidLeft;
	C.Panel(SaidLeft, CpTop, SaidWide, High);
	C.Heading(SaidLeft + 24.0f, CpTop + 18.0f, TEXT("Said so far"));
	ImGui::SetCursorScreenPos(C.At(SaidLeft + 24.0f, CpTop + 58.0f));
	if (ImGui::BeginChild("##cpsaid", ImVec2((SaidWide - 36.0f) * C.S, (High - 76.0f) * C.S)))
	{
		FCpCanvas List = C;
		List.Draw = ImGui::GetWindowDrawList();
		List.Origin = ImGui::GetCursorScreenPos();
		const float TextWide = SaidWide - 72.0f;
		float LineY = 0.0f;
		for (const colony::PersonaView::Said& Said : Persona.said)
		{
			const colony::PersonaWords One = colony::personaWords(Words, Said.id);
			if (!One.found)
			{
				continue;  // the data files no longer have it
			}
			const bool bAsked = !One.ask.empty();
			const FString Day = FString::Printf(TEXT("Day %lld"), static_cast<long long>(Said.at / colony::kSecondsPerDay + 1));
			List.Text(TextWide, LineY, 17.0f, ColonyHud::TextFaint(), Day, 1.0f);
			LineY += List.Text(0.0f, LineY, 19.0f, bAsked ? ColonyHud::Accent() : Said.heard ? ColonyHud::TextDim() : ColonyHud::Ember(),
				bAsked ? CpPersonaText(One.ask) : Said.heard ? FString(TEXT("Unasked")) : FString(TEXT("Unasked, new")), 0.0f, TextWide - 90.0f) + 6.0f;
			LineY += List.Text(0.0f, LineY, 22.0f, ColonyHud::TextMain(), CpPersonaText(One.text), 0.0f, TextWide) + 28.0f;
			++Stats.PersonaLines;
		}
		ImGui::Dummy(ImVec2(TextWide * List.S, FMath::Max(1.0f, LineY * List.S)));
		if (PersonaShown != Stats.PersonaLines)
		{
			ImGui::SetScrollHereY(1.0f);  // something new was said, or the page was just opened
			PersonaShown = Stats.PersonaLines;
		}
	}
	ImGui::EndChild();

	// What it can be asked.
	const float AskLeft = CpRight - CpPersonaAskWide;
	C.Panel(AskLeft, CpTop, CpPersonaAskWide, High);
	C.Heading(AskLeft + 24.0f, CpTop + 18.0f, TEXT("Talk to it"));
	ImGui::SetCursorScreenPos(C.At(AskLeft + 24.0f, CpTop + 58.0f));
	if (ImGui::BeginChild("##cpask", ImVec2((CpPersonaAskWide - 36.0f) * C.S, (High - 76.0f) * C.S)))
	{
		FCpCanvas List = C;
		List.Draw = ImGui::GetWindowDrawList();
		List.Origin = ImGui::GetCursorScreenPos();
		const float RowWide = CpPersonaAskWide - 60.0f;
		float RowY = 0.0f;
		for (const std::string& Topic : Persona.topics)
		{
			const FString Ask = CpPersonaText(colony::personaWords(Words, Topic).ask);
			const FTCHARToUTF8 Utf8(*Ask);
			const float RowHigh = ImGui::GetFont()->CalcTextSizeA(20.0f * List.S, FLT_MAX, (RowWide - 28.0f) * List.S, Utf8.Get(), Utf8.Get() + Utf8.Length()).y / List.S + 22.0f;
			ImGui::PushID(Topic.c_str());
			const FCpClick Click = CpPress(List, "##ask", 0.0f, RowY, RowWide, RowHigh);
			ImGui::PopID();
			List.Fill(0.0f, RowY, RowWide, RowHigh, Click.bHovered ? ColonyHud::AccentHover() : CpBoxBg());
			List.Edge(0.0f, RowY, RowWide, RowHigh, Click.bHovered ? ColonyHud::Accent() : ColonyHud::ButtonBorder());
			List.Text(14.0f, RowY + 10.0f, 20.0f, ColonyHud::TextMain(), Ask, 0.0f, RowWide - 28.0f);
			if (Click.bLeft)
			{
				AskPersona(CpPersonaText(Topic));
			}
			RowY += RowHigh + 8.0f;
			++Stats.PersonaTopics;
		}
		if (Persona.topics.empty())
		{
			RowY += List.Text(0.0f, 0.0f, 20.0f, ColonyHud::TextDim(), TEXT("You have asked it everything you can think of. What you find and what you do will give you more to talk about."), 0.0f, RowWide);
		}
		ImGui::SetCursorScreenPos(List.At(0.0f, RowY));
		ImGui::Dummy(ImVec2(1.0f, 1.0f));
	}
	ImGui::EndChild();
	C.Text(CpLeft, 1030.0f, 20.0f, ColonyHud::TextDim(), TEXT("It is yours for good and takes no room in your bag. It speaks up by itself when it has something to say."));
	if (Persona.unheard > 0 && PersonaHeard != static_cast<int32>(Persona.said.size()))
	{
		PersonaHeard = static_cast<int32>(Persona.said.size());  // once for what is there now: a command takes a step to count
		PersonaOpened = FPlatformTime::Seconds();
	}
	if (Persona.unheard > 0 && FPlatformTime::Seconds() - PersonaOpened > 4.0)
	{
		// It stays marked as new for as long as it takes to see which.
		PersonaOpened = FPlatformTime::Seconds();
		colony::QuestCommand Heard;
		Heard.action = "heard";
		Submit(Heard);
	}
}

bool UCharacterProfileSubsystem::AskPersona(const FString& Topic)
{
	USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetCurrentSnapshot().persona.def.valid())
	{
		return false;
	}
	colony::QuestCommand Ask;
	Ask.action = "ask";
	Ask.kind = std::string(TCHAR_TO_UTF8(*Topic));
	Submit(Ask);
	return true;
}
