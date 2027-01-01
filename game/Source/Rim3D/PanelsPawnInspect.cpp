// The selected colonist's box, bottom left, and the tabs over it (sneed 2026-12-05, RimWorld's inspect pane and tabs; layout
// only, our own look): the box says who they are and what they are doing; a row of tabs (Log, Gear, Social, Bio, Needs,
// Health) sits on it, and the tab picked opens above the row without closing the box. Draft and take control are buttons
// to the box's right. A newly picked colonist closes the Build menu and any bar window. Also the colonist bar's marks
// over each mugshot: white corner brackets when selected, Zzz asleep, "Downed" with a yellow edge (knocked out too),
// a red fill from the bottom as they are hurt, and a grey picture once dead. And each colonist's own log (talks, blows
// and shots, from the sim's events). See docs/design/panels.md "The colonist's box".

#include "PanelsSubsystem.h"

#include "Engine/World.h"

#include <imgui.h>

#include "CharacterProfileSubsystem.h"
#include "ColonyHudStyle.h"
#include "ColonyHudSubsystem.h"
#include "HudIcons.h"
#include "HudLayout.h"
#include "ItemIconTile.h"
#include "JobTitleText.h"
#include "KeyBindings.h"
#include "OrdersSubsystem.h"
#include "OverseerSubsystem.h"
#include "PartyPanelSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "ShieldBeltText.h"
#include "SimSubsystem.h"

#include "ColonySim/Areas.h"
#include "ColonySim/Apparel.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/GearChoice.h"
#include "ColonySim/Health.h"
#include "ColonySim/JobType.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Medicine.h"
#include "ColonySim/Mood.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Social.h"
#include "ColonySim/Surgery.h"
#include "ColonySim/Temperature.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <string>
#include <vector>

namespace
{
	constexpr int32 PiMaxLogLines = 600;

	ImGuiWindowFlags PiFlags()
	{
		return ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
			ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
	}

	FString PiCap(const std::string& Text)
	{
		FString Out = UTF8_TO_TCHAR(Text.c_str());
		if (!Out.IsEmpty())
		{
			Out[0] = FChar::ToUpper(Out[0]);
		}
		return Out;
	}

	FString PiCapF(const FString& Text)
	{
		FString Out = Text;
		if (!Out.IsEmpty())
		{
			Out[0] = FChar::ToUpper(Out[0]);
		}
		return Out;
	}

	/** "WearApparel" -> "wear apparel". */
	FString PiWords(const char* Name)
	{
		const FString In = UTF8_TO_TCHAR(Name ? Name : "");
		FString Out;
		for (int32 Index = 0; Index < In.Len(); ++Index)
		{
			const TCHAR Letter = In[Index];
			if (Index > 0 && FChar::IsUpper(Letter) && !FChar::IsUpper(In[Index - 1]))
			{
				Out += TEXT(' ');
			}
			Out += FChar::ToLower(Letter);
		}
		return Out;
	}

	void PiText(const FString& Text, const ImVec4& Color = ColonyHud::TextMain())
	{
		const FTCHARToUTF8 Utf8(*Text);
		ImGui::PushStyleColor(ImGuiCol_Text, Color);
		ImGui::TextUnformatted(Utf8.Get());
		ImGui::PopStyleColor();
	}

	void PiWrapped(const FString& Text, const ImVec4& Color = ColonyHud::TextMain())
	{
		const FTCHARToUTF8 Utf8(*Text);
		ImGui::PushStyleColor(ImGuiCol_Text, Color);
		ImGui::PushTextWrapPos(0.0f);
		ImGui::TextUnformatted(Utf8.Get());
		ImGui::PopTextWrapPos();
		ImGui::PopStyleColor();
	}

	ImVec4 PiMoodColor(int32 Band)
	{
		switch (Band)
		{
			case 0: return ImVec4(0.55f, 0.85f, 0.55f, 1.0f);
			case 1: return ImVec4(0.95f, 0.85f, 0.35f, 1.0f);
			case 2: return ImVec4(0.95f, 0.60f, 0.25f, 1.0f);
			default: return ImVec4(0.95f, 0.35f, 0.30f, 1.0f);
		}
	}

	const TCHAR* PiMoodWord(int32 Band)
	{
		switch (Band)
		{
			case 0: return TEXT("Content");
			case 1: return TEXT("Stressed");
			case 2: return TEXT("On edge");
			default: return TEXT("Breaking");
		}
	}

	/** A small chip with a coloured fill, as RimWorld's row under the name. */
	void PiChip(const FString& Text, const ImVec4& Fill, float Width, float Scale)
	{
		const FTCHARToUTF8 Utf8(*Text);
		const ImVec2 Min = ImGui::GetCursorScreenPos();
		const float Height = ImGui::GetTextLineHeight() + 2.0f * Scale;
		ImGui::Dummy(ImVec2(Width, Height));
		ImDrawList* Draw = ImGui::GetWindowDrawList();
		Draw->AddRectFilled(Min, ImVec2(Min.x + Width, Min.y + Height), ImGui::GetColorU32(Fill), 2.0f * Scale);
		Draw->PushClipRect(Min, ImVec2(Min.x + Width, Min.y + Height), true);
		Draw->AddText(ImVec2(Min.x + 4.0f * Scale, Min.y + Scale), ImGui::GetColorU32(ColonyHud::TextMain()), Utf8.Get());
		Draw->PopClipRect();
	}

	/** A need bar: the name over a bar, its fill coloured, with tick marks (shares 0..1) under it. */
	void PiBar(const FString& Name, float Fraction, const ImVec4& Fill, float Width, float Scale, const std::vector<float>& Marks = {}, const FString& Overlay = FString())
	{
		if (!Name.IsEmpty())
		{
			PiText(Name);
		}
		const ImVec2 Min = ImGui::GetCursorScreenPos();
		const float Height = FMath::Max(10.0f, ImGui::GetTextLineHeight() * 0.85f);
		ImGui::Dummy(ImVec2(Width, Height));
		ImDrawList* Draw = ImGui::GetWindowDrawList();
		const ImVec2 Max(Min.x + Width, Min.y + Height);
		Draw->AddRectFilled(Min, Max, IM_COL32(6, 10, 9, 235));
		Draw->AddRectFilled(Min, ImVec2(Min.x + Width * FMath::Clamp(Fraction, 0.0f, 1.0f), Max.y), ImGui::GetColorU32(Fill));
		for (const float Mark : Marks)
		{
			const float X = Min.x + Width * FMath::Clamp(Mark, 0.0f, 1.0f);
			Draw->AddLine(ImVec2(X, Max.y - Height * 0.45f), ImVec2(X, Max.y), IM_COL32(10, 14, 12, 255), FMath::Max(1.0f, 1.5f * Scale));
		}
		Draw->AddRect(Min, Max, ImGui::GetColorU32(ColonyHud::ButtonBorder()));
		if (!Overlay.IsEmpty())
		{
			const FTCHARToUTF8 Utf8(*Overlay);
			const ImVec2 Size = ImGui::CalcTextSize(Utf8.Get());
			Draw->AddText(ImVec2(Max.x - Size.x - 4.0f * Scale, Min.y + (Height - Size.y) * 0.5f), IM_COL32(255, 255, 255, 230), Utf8.Get());
		}
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
		{
			ImGui::SetTooltip("%.0f%%", FMath::Clamp(Fraction, 0.0f, 1.0f) * 100.0f);
		}
	}

	FString PiName(const colony::Colonist& Colonist, bool bFull)
	{
		if (!bFull)
		{
			return UTF8_TO_TCHAR((Colonist.nickName.empty() ? Colonist.firstName : Colonist.nickName).c_str());
		}
		FString Full = UTF8_TO_TCHAR(Colonist.firstName.c_str());
		if (!Colonist.nickName.empty())
		{
			Full += FString::Printf(TEXT(" '%s'"), UTF8_TO_TCHAR(Colonist.nickName.c_str()));
		}
		return Full + FString::Printf(TEXT(" %s"), UTF8_TO_TCHAR(Colonist.lastName.c_str()));
	}

	/** A pawn's short name: a colonist's nickname or first name, else what it is ("Human", "Megasloth"). */
	FString PiWho(const colony::Sim& Sim, colony::Entity Pawn)
	{
		if (const colony::Colonist* Colonist = Sim.colonistOf(Pawn))
		{
			return PiName(*Colonist, false);
		}
		const entt::registry& Reg = Sim.things().registry();
		const colony::Thing* Thing = Reg.valid(Pawn) ? Reg.try_get<colony::Thing>(Pawn) : nullptr;
		return Thing ? PiCap(Sim.defs().get(Thing->def).label()) : FString(TEXT("Someone"));
	}

	FString PiPart(const colony::Sim& Sim, colony::Entity Pawn, int32 Part)
	{
		const entt::registry& Reg = Sim.things().registry();
		const colony::Thing* Thing = Reg.valid(Pawn) ? Reg.try_get<colony::Thing>(Pawn) : nullptr;
		if (!Thing || Part < 0)
		{
			return FString();
		}
		const std::vector<std::string> Labels = Sim.health().partLabels(Thing->def);
		return Part < static_cast<int32>(Labels.size()) ? FString(UTF8_TO_TCHAR(Labels[static_cast<size_t>(Part)].c_str())) : FString();
	}

	/** "Sniper rifle (normal)": the item's label and, if it has one, its quality. */
	FString PiItemLabel(const colony::Sim& Sim, colony::Entity Item)
	{
		const entt::registry& Reg = Sim.things().registry();
		const colony::Thing* Thing = Reg.valid(Item) ? Reg.try_get<colony::Thing>(Item) : nullptr;
		if (!Thing)
		{
			return FString();
		}
		FString Label = PiCap(Sim.defs().get(Thing->def).label());
		if (const colony::StackCount* Stack = Reg.try_get<colony::StackCount>(Item); Stack && Stack->count > 1)
		{
			Label += FString::Printf(TEXT(" x%d"), Stack->count);
		}
		if (const colony::Quality* Q = Reg.try_get<colony::Quality>(Item))
		{
			Label += FString::Printf(TEXT(" (%s)"), UTF8_TO_TCHAR(Sim.apparel().stats().qualityName(Q->level).c_str()));
		}
		return Label;
	}

	FString PiKg(float Kg)
	{
		return Kg < 1.0f ? FString::Printf(TEXT("%.0f g"), Kg * 1000.0f) : FString::Printf(TEXT("%.1f kg"), Kg);
	}

	/** A square order button, RimWorld's gizmo: the picture in the upper part, the name under it in small type. */
	bool PiGizmo(const char* Id, UTexture* Icon, const FString& Label, bool bActive, float Size, float Scale)
	{
		const ImVec2 Min = ImGui::GetCursorScreenPos();
		const ImVec2 Max(Min.x + Size, Min.y + Size);
		const bool bClicked = ImGui::InvisibleButton(Id, ImVec2(Size, Size));
		const bool bHovered = ImGui::IsItemHovered();
		ImDrawList* Draw = ImGui::GetWindowDrawList();
		Draw->AddRectFilled(Min, Max, ImGui::GetColorU32(bActive ? ColonyHud::AccentDark() : (bHovered ? ColonyHud::ButtonHover() : ColonyHud::PanelBg())), 4.0f * Scale);
		Draw->AddRect(Min, Max, ImGui::GetColorU32(bActive ? ColonyHud::Accent() : ColonyHud::ButtonBorder()), 4.0f * Scale, FMath::Max(1.0f, Scale));
		const float TextSize = ImGui::GetFontSize() * 0.78f;
		TArray<FString> Lines;
		Label.ParseIntoArray(Lines, TEXT("\n"));
		const float LabelHeight = TextSize * static_cast<float>(FMath::Max(1, Lines.Num()));
		if (Icon)
		{
			const float IconSize = FMath::Max(8.0f, Size - LabelHeight - 10.0f * Scale);
			HudIcons::Draw(Draw, Icon, ImVec2(Min.x + Size * 0.5f, Min.y + 4.0f * Scale + IconSize * 0.5f), IconSize);
		}
		float Y = Icon ? Max.y - LabelHeight - 3.0f * Scale : Min.y + (Size - LabelHeight) * 0.5f;
		for (const FString& Line : Lines)
		{
			const FTCHARToUTF8 Utf8(*Line);
			const ImVec2 LineSize = ImGui::GetFont()->CalcTextSizeA(TextSize, FLT_MAX, 0.0f, Utf8.Get());
			Draw->AddText(ImGui::GetFont(), TextSize, ImVec2(Min.x + (Size - LineSize.x) * 0.5f, Y), ImGui::GetColorU32(ColonyHud::TextMain()), Utf8.Get());
			Y += TextSize;
		}
		return bClicked;
	}

	/** The tab row's names, in RimWorld's order. */
	const TCHAR* PiTabName(EPawnTab Tab)
	{
		switch (Tab)
		{
			case EPawnTab::Log: return TEXT("Log");
			case EPawnTab::Gear: return TEXT("Gear");
			case EPawnTab::Social: return TEXT("Social");
			case EPawnTab::Bio: return TEXT("Bio");
			case EPawnTab::Needs: return TEXT("Needs");
			case EPawnTab::Health: return TEXT("Health");
			default: return TEXT("");
		}
	}
}

// ---- The colonist's own log ---------------------------------------------------------------------

void UPanelsSubsystem::AddPawnLog(const FString& Text, colony::Entity A, colony::Entity B, bool bCombat)
{
	const USimSubsystem* Bridge = GetBridge();
	FPawnLogLine Line;
	Line.GameSeconds = Bridge && Bridge->GetSim() ? Bridge->GetSim()->time().seconds : 0;
	Line.Text = Text;
	Line.A = A;
	Line.B = B;
	Line.bCombat = bCombat;
	PawnLog.Add(MoveTemp(Line));
	if (PawnLog.Num() > PiMaxLogLines)
	{
		PawnLog.RemoveAt(0, PawnLog.Num() - PiMaxLogLines);
	}
}

void UPanelsSubsystem::PawnLogEvent(const colony::Sim& Sim, const colony::Event& Event)
{
	const auto Ours = [&](colony::Entity Pawn) { return Pawn != colony::kNoEntity && Sim.colonistOf(Pawn) != nullptr; };
	switch (Event.type)
	{
		case colony::EventType::Interaction:
		{
			if (!Ours(Event.thing) && !Ours(Event.target))
			{
				break;
			}
			const colony::Def* Def = Sim.defs().find("Interactions", Event.message);
			const FString What = Def ? FString(UTF8_TO_TCHAR(Def->label().c_str())) : PiWords(Event.message.c_str());
			AddPawnLog(FString::Printf(TEXT("%s and %s: %s%s."), *PiWho(Sim, Event.thing), *PiWho(Sim, Event.target), *What,
				Event.count == 0 ? TEXT(" (rebuffed)") : TEXT("")), Event.thing, Event.target, false);
			break;
		}
		case colony::EventType::ShotFired:
			if (Event.target != colony::kNoEntity)
			{
				ShotBy.Add(static_cast<uint32>(entt::to_integral(Event.target)), Event.thing);
				ShotGun.Add(static_cast<uint32>(entt::to_integral(Event.target)), Event.def);
			}
			break;
		case colony::EventType::ProjectileHit:
		{
			const uint32 Key = static_cast<uint32>(entt::to_integral(Event.thing));
			const colony::Entity Shooter = ShotBy.FindRef(Key);
			const colony::DefId Gun = ShotGun.FindRef(Key);
			ShotBy.Remove(Key);
			ShotGun.Remove(Key);
			if ((Event.hit != colony::ProjectileHitKind::Pawn && Event.hit != colony::ProjectileHitKind::Armor) || (!Ours(Shooter) && !Ours(Event.target)))
			{
				break;
			}
			const FString Part = PiPart(Sim, Event.target, Event.part);
			const FString With = Gun.valid() ? FString::Printf(TEXT(" with a %s"), UTF8_TO_TCHAR(Sim.defs().get(Gun).label().c_str())) : FString();
			const FString Who = Shooter != colony::kNoEntity ? PiWho(Sim, Shooter) : FString(TEXT("A shot"));
			AddPawnLog(Event.hit == colony::ProjectileHitKind::Armor
				? FString::Printf(TEXT("%s shot %s%s: the armour on the %s stopped it."), *Who, *PiWho(Sim, Event.target), *With, Part.IsEmpty() ? TEXT("body") : *Part)
				: FString::Printf(TEXT("%s shot %s in the %s%s (%.0f damage)."), *Who, *PiWho(Sim, Event.target), Part.IsEmpty() ? TEXT("body") : *Part, *With, Event.amount),
				Shooter, Event.target, true);
			break;
		}
		case colony::EventType::MeleeHit:
		{
			if (!Ours(Event.thing) && !Ours(Event.target))
			{
				break;
			}
			const FString Weapon = Event.def.valid() ? FString(UTF8_TO_TCHAR(Event.message.empty() ? Sim.defs().get(Event.def).label().c_str() : Event.message.c_str())) : FString(TEXT("blow"));
			const FString Part = PiPart(Sim, Event.target, Event.part);
			const FString Who = PiWho(Sim, Event.thing);
			const FString Whom = Event.target != colony::kNoEntity ? PiWho(Sim, Event.target) : FString(TEXT("the air"));
			FString Text;
			if (Event.hit == colony::ProjectileHitKind::Pawn)
			{
				Text = FString::Printf(TEXT("%s hit %s's %s with the %s (%.0f damage)."), *Who, *Whom, Part.IsEmpty() ? TEXT("body") : *Part,
					*Weapon.ToLower(), Event.amount);
			}
			else if (Event.hit == colony::ProjectileHitKind::Armor)
			{
				Text = FString::Printf(TEXT("%s's %s was turned by %s's armour (%.0f stopped)."), *Who, *Weapon.ToLower(), *Whom, Event.stopped);
			}
			else
			{
				const FString How = Event.message == "blocked" || Event.message == "parried" || Event.message == "dodged" || Event.message == "deflected" ? FString(UTF8_TO_TCHAR(Event.message.c_str())) : FString(TEXT("missed"));
				Text = How == TEXT("missed") ? FString::Printf(TEXT("%s swung at %s and missed."), *Who, *Whom)
											 : FString::Printf(TEXT("%s %s %s's blow."), *Whom, *How, *Who);
			}
			AddPawnLog(Text, Event.thing, Event.target, true);
			break;
		}
		case colony::EventType::PawnDowned:
			if (Ours(Event.thing))
			{
				AddPawnLog(FString::Printf(TEXT("%s went down."), *PiWho(Sim, Event.thing)), Event.thing, colony::kNoEntity, true);
			}
			break;
		case colony::EventType::PawnDied:
			if (Ours(Event.thing))
			{
				AddPawnLog(FString::Printf(TEXT("%s died (%s)."), *PiWho(Sim, Event.thing), UTF8_TO_TCHAR(Event.message.c_str())), Event.thing, colony::kNoEntity, true);
			}
			break;
		default:
			break;
	}
}

// ---- The colonist bar's marks -------------------------------------------------------------------

void UPanelsSubsystem::DrawBarMarks(USimSubsystem& Bridge, const colony::ThingView& View, const ImVec2& Min, const ImVec2& Max, bool bSelected, float Scale)
{
	ImDrawList* Draw = ImGui::GetWindowDrawList();
	const float W = Max.x - Min.x;
	const float H = Max.y - Min.y;
	++Stats.BarMarksDrawn;
	// Hurt: red rising from the bottom, 60% see-through, as high as the share of the body's hit points lost.
	if (!View.dead)
	{
		const float Lost = FMath::Clamp(1.0f - View.wholeHealth, 0.0f, 1.0f);
		if (Lost > 0.002f)
		{
			Draw->AddRectFilled(ImVec2(Min.x, Max.y - H * Lost), Max, IM_COL32(220, 25, 20, 102));
		}
	}
	// Downed (knocked out counts): a yellow glow round the edge and the word across the middle.
	if (View.downed && !View.dead)
	{
		const float Band = FMath::Max(3.0f, W * 0.16f);
		const ImU32 Edge = IM_COL32(245, 205, 40, 150);
		const ImU32 Clear = IM_COL32(245, 205, 40, 0);
		Draw->AddRectFilledMultiColor(Min, ImVec2(Max.x, Min.y + Band), Edge, Edge, Clear, Clear);
		Draw->AddRectFilledMultiColor(ImVec2(Min.x, Max.y - Band), Max, Clear, Clear, Edge, Edge);
		Draw->AddRectFilledMultiColor(Min, ImVec2(Min.x + Band, Max.y), Edge, Clear, Clear, Edge);
		Draw->AddRectFilledMultiColor(ImVec2(Max.x - Band, Min.y), Max, Clear, Edge, Edge, Clear);
		const char* Word = "Downed";
		const float Size = FMath::Min(ImGui::GetFontSize(), W / 4.2f);
		const ImVec2 TextSize = ImGui::GetFont()->CalcTextSizeA(Size, FLT_MAX, 0.0f, Word);
		const ImVec2 At(Min.x + (W - TextSize.x) * 0.5f, Min.y + (H - TextSize.y) * 0.5f);
		Draw->AddRectFilled(ImVec2(At.x - 2.0f * Scale, At.y), ImVec2(At.x + TextSize.x + 2.0f * Scale, At.y + TextSize.y), IM_COL32(0, 0, 0, 140), 2.0f * Scale);
		Draw->AddText(ImGui::GetFont(), Size, At, IM_COL32(255, 225, 90, 255), Word);
	}
	// Asleep: Zzz in the top left corner.
	if (View.asleep && !View.downed && !View.dead)
	{
		const float Size = FMath::Max(ImGui::GetFontSize() * 0.9f, H * 0.32f);
		const ImVec2 At(Min.x + 3.0f * Scale, Min.y + 1.0f * Scale);
		Draw->AddText(ImGui::GetFont(), Size, ImVec2(At.x + 1.5f, At.y + 1.5f), IM_COL32(0, 0, 0, 220), "Z");
		Draw->AddText(ImGui::GetFont(), Size, At, IM_COL32(255, 255, 255, 255), "Z");
		Draw->AddText(ImGui::GetFont(), Size * 0.62f, ImVec2(At.x + Size * 0.55f, At.y + Size * 0.05f), IM_COL32(255, 255, 255, 230), "z");
		Draw->AddText(ImGui::GetFont(), Size * 0.45f, ImVec2(At.x + Size * 0.85f, At.y - Size * 0.08f), IM_COL32(255, 255, 255, 210), "z");
	}
	// Selected: white brackets on the four corners, just outside the picture.
	if (bSelected)
	{
		const float Out = 3.0f * Scale;
		const float Arm = W * 0.24f;
		const float Thick = FMath::Max(2.0f, 2.0f * Scale);
		const ImU32 White = IM_COL32(255, 255, 255, 255);
		const ImVec2 A(Min.x - Out, Min.y - Out);
		const ImVec2 B(Max.x + Out, Max.y + Out);
		Draw->AddLine(A, ImVec2(A.x + Arm, A.y), White, Thick);
		Draw->AddLine(A, ImVec2(A.x, A.y + Arm), White, Thick);
		Draw->AddLine(ImVec2(B.x, A.y), ImVec2(B.x - Arm, A.y), White, Thick);
		Draw->AddLine(ImVec2(B.x, A.y), ImVec2(B.x, A.y + Arm), White, Thick);
		Draw->AddLine(ImVec2(A.x, B.y), ImVec2(A.x + Arm, B.y), White, Thick);
		Draw->AddLine(ImVec2(A.x, B.y), ImVec2(A.x, B.y - Arm), White, Thick);
		Draw->AddLine(B, ImVec2(B.x - Arm, B.y), White, Thick);
		Draw->AddLine(B, ImVec2(B.x, B.y - Arm), White, Thick);
	}
	(void)Bridge;
}

// ---- The box and its tabs -----------------------------------------------------------------------

void UPanelsSubsystem::DrawPawnInspect(USimSubsystem& Bridge, const colony::ThingView& View, float Scale)
{
	UWorld* World = GetWorld();
	const colony::Sim& Sim = *Bridge.GetSim();
	const colony::Colonist* ColonistPtr = Sim.colonistOf(View.id);
	if (!World || !ColonistPtr)
	{
		return;
	}
	const colony::Colonist& Colonist = *ColonistPtr;
	UColonyHudSubsystem* Hud = World->GetSubsystem<UColonyHudSubsystem>();
	UOrdersSubsystem* Orders = World->GetSubsystem<UOrdersSubsystem>();
	// Picking a colonist leaves an open bar window (the Build menu, Work, Animals...) open (sneed 2026-12-07: picking
	// "minimised the UI"); while one is open the overseer's small box shows them top right instead.
	if (LastInspected != View.id)
	{
		LastInspected = View.id;
	}
	if ((Hud && Hud->GetOpenTab() != EHudTab::None) || (Orders && Orders->IsBuildMenuOpen()) || Tab != EColonyTab::None)
	{
		return;
	}

	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	const float Grow = FMath::Max(1.0f, ColonyHud::TextGrow());
	const float Width = 470.0f * Scale * Grow;
	const float Bottom = HudLayout::TabBottom(Viewport, Scale);
	const int64 Now = Sim.time().seconds;
	float BoxTop = Bottom;

	// The box.
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x, Bottom), ImGuiCond_Always, ImVec2(0.0f, 1.0f));
	ImGui::SetNextWindowSizeConstraints(ImVec2(Width, 0.0f), ImVec2(Width, Viewport->Size.y * 0.4f));
	ColonyHud::HeldBoxes().Add(ImHashStr("##PawnInspect"));
	if (ImGui::Begin("##PawnInspect", nullptr, PiFlags()))
	{
		++Stats.ColonistPanelFrames;
		// "Sass, farmer" large, with the info button at the right.
		ColonyHud::PushLarge();
		PiText(PiName(Colonist, false));
		ImGui::SameLine(0.0f, 0.0f);
		// What they are by the work they do most (sneed 2026-12-24, job-titles.md): "Sass, farmer".
		const FString JobTitle = JobTitleText::After(Sim, View.id);
		const FString After = View.dead ? FString(TEXT(", dead")) : JobTitle.IsEmpty() ? FString(TEXT(", colonist")) : JobTitle;
		// A long one ("Montgomery, slave animal handler") in ordinary letters, so it never runs under the buttons.
		const float AfterRoom = Width - ImGui::GetCursorPosX() - ImGui::CalcTextSize(" i  x ").x - 40.0f * Scale;
		const bool bLargeAfter = ImGui::CalcTextSize(TCHAR_TO_UTF8(*After)).x <= AfterRoom;
		if (!bLargeAfter)
		{
			ColonyHud::PopLarge();
		}
		PiText(After, ColonyHud::TextDim());
		if (bLargeAfter)
		{
			ColonyHud::PopLarge();
		}
		if (!View.dead && !JobTitle.IsEmpty())
		{
			ColonyHud::Tip(JobTitleText::Tip());
		}
		// Right-aligned inside the box's padding: both small buttons and the gap between them.
		{
			const ImGuiStyle& Style = ImGui::GetStyle();
			const float Buttons = ImGui::CalcTextSize(" i ").x + ImGui::CalcTextSize(" x ").x + 2.0f * Style.FramePadding.x * 2.0f + Style.ItemSpacing.x;
			ImGui::SameLine(FMath::Max(0.0f, Width - Style.WindowPadding.x - Buttons));
		}
		if (ImGui::SmallButton(" i "))
		{
			if (Hud)
			{
				Hud->OpenInfo(View.id);
			}
		}
		ColonyHud::Tip(TEXT("Everything about them"));
		ImGui::SameLine();
		if (ImGui::SmallButton(" x "))
		{
			if (UOverseerSubsystem* Overseer = World->GetSubsystem<UOverseerSubsystem>())
			{
				Overseer->ClearSelection();
			}
		}
		ColonyHud::Tip(TEXT("Deselect (Esc)"));

		// Health, mood, the hour's schedule and the area, as chips.
		{
			const float Chip = (Width - 2.0f * ImGui::GetStyle().WindowPadding.x - 3.0f * ImGui::GetStyle().ItemSpacing.x) / 4.0f;
			colony::HealthReport Report;
			const bool bReport = Sim.healthReport(View.id, Report);
			const bool bHurt = bReport && (!Report.injuries.empty() || !Report.missingParts.empty() || !Report.diseases.empty());
			const FString HealthWord = View.dead ? TEXT("Dead") : View.downed ? TEXT("Downed") : bHurt ? TEXT("Injured") : TEXT("Healthy");
			const ImVec4 HealthFill = View.dead || View.downed ? ImVec4(0.45f, 0.10f, 0.08f, 0.95f) : bHurt ? ImVec4(0.42f, 0.28f, 0.06f, 0.95f) : ImVec4(0.10f, 0.20f, 0.15f, 0.95f);
			PiChip(HealthWord, HealthFill, Chip, Scale);
			ImGui::SameLine();
			PiChip(View.mood >= 0.0f ? FString(PiMoodWord(View.moodBand)) : FString(TEXT("-")), ImVec4(0.10f, 0.16f, 0.14f, 0.95f), Chip, Scale);
			ImGui::SameLine();
			const colony::Schedule* Schedule = Sim.things().registry().try_get<colony::Schedule>(View.id);
			const colony::ScheduleKind Hour = Schedule ? Schedule->hours[static_cast<size_t>(Sim.time().hourOfDay())] : colony::ScheduleKind::Anything;
			const TCHAR* HourWord = Hour == colony::ScheduleKind::Work ? TEXT("Work") : Hour == colony::ScheduleKind::Joy ? TEXT("Recreation") : Hour == colony::ScheduleKind::Sleep ? TEXT("Sleep") : TEXT("Anything");
			const ImVec4 HourFill = Hour == colony::ScheduleKind::Work ? ImVec4(0.20f, 0.42f, 0.24f, 0.95f) : Hour == colony::ScheduleKind::Joy ? ImVec4(0.55f, 0.45f, 0.12f, 0.95f)
				: Hour == colony::ScheduleKind::Sleep ? ImVec4(0.20f, 0.26f, 0.55f, 0.95f) : ImVec4(0.30f, 0.30f, 0.32f, 0.95f);
			PiChip(HourWord, HourFill, Chip, Scale);
			ImGui::SameLine();
			FString AreaName = View.area == colony::kHomeArea ? FString(TEXT("Home")) : FString(TEXT("Unrestricted"));
			for (const colony::AreaView& Area : Bridge.GetCurrentSnapshot().areas)
			{
				if (View.area != 0 && Area.id == View.area)
				{
					AreaName = PiCap(Area.name);
				}
			}
			// Click to choose where they may go (sneed 2026-12-07): Unrestricted, Home (10 cells round what the colony has
			// built and grows, kept up to date) or a painted area.
			const bool bOurs = View.faction == 1 && !View.dead;
			PiChip(AreaName, bOurs && ImGui::IsMouseHoveringRect(ImGui::GetCursorScreenPos(), ImVec2(ImGui::GetCursorScreenPos().x + Chip,
				ImGui::GetCursorScreenPos().y + ImGui::GetTextLineHeight() + 2.0f * Scale)) ? ImVec4(0.38f, 0.40f, 0.44f, 0.95f) : ImVec4(0.30f, 0.30f, 0.32f, 0.95f), Chip, Scale);
			if (bOurs)
			{
				if (ImGui::IsItemHovered())
				{
					ImGui::SetTooltip("Where they may go. Click to change.\nHome: within 10 m of what the colony has built or grows.");
				}
				if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
				{
					ImGui::OpenPopup("##PiAreaPick");
				}
				if (ImGui::BeginPopup("##PiAreaPick"))
				{
					if (ImGui::Selectable("Unrestricted", View.area == 0))
					{
						Submit(colony::AssignAreaCommand{View.id, 0});
					}
					if (ImGui::Selectable("Home", View.area == colony::kHomeArea))
					{
						Submit(colony::AssignAreaCommand{View.id, colony::kHomeArea});
					}
					for (const colony::AreaView& Area : Bridge.GetCurrentSnapshot().areas)
					{
						if (ImGui::Selectable(TCHAR_TO_UTF8(*PiCap(Area.name)), Area.id == View.area))
						{
							Submit(colony::AssignAreaCommand{View.id, Area.id});
						}
					}
					ImGui::EndPopup();
				}
			}
		}

		// Who, what they hold and what they are doing.
		PiText(FString::Printf(TEXT("%s, age %d"), Colonist.female ? TEXT("Female") : TEXT("Male"), Colonist.age));
		// Their weapons as icons (sneed 2026-12-07): hover for the name and damage per second, right click to keep it
		// (lock), let them choose again, or put it back in a stockpile. A locked slot has a gold frame.
		{
			const entt::registry& Reg = Sim.things().registry();
			const colony::GearChoice* Choice = Reg.try_get<colony::GearChoice>(View.id);
			const float Icon = ImGui::GetTextLineHeight() * 2.2f;
			bool bAny = false;
			for (int32 SlotIndex = 0; SlotIndex < colony::kWeaponSlotCount; ++SlotIndex)
			{
				const colony::WeaponSlot Slot = static_cast<colony::WeaponSlot>(SlotIndex);
				const colony::Entity Weapon = Sim.combat().weaponIn(View.id, Slot);
				const bool bLocked = Choice && Choice->locked(Slot);
				if (Weapon == colony::kNoEntity && !bLocked)
				{
					continue;
				}
				if (bAny)
				{
					ImGui::SameLine();
				}
				bAny = true;
				ImGui::PushID(SlotIndex + 7100);
				const colony::Thing* WeaponThing = Weapon != colony::kNoEntity ? Reg.try_get<colony::Thing>(Weapon) : nullptr;
				UTexture* Picture = WeaponThing ? ItemIconTile::Get(World, WeaponThing->def) : nullptr;
				const ImVec2 At = ImGui::GetCursorScreenPos();
				if (Picture)
				{
					ImGui::Image(ImTextureRef(Picture), ImVec2(Icon, Icon));
				}
				else
				{
					ImGui::Dummy(ImVec2(Icon, Icon));
				}
				ImDrawList* Draw = ImGui::GetWindowDrawList();
				Draw->AddRect(At, ImVec2(At.x + Icon, At.y + Icon), bLocked ? IM_COL32(230, 190, 70, 255) : IM_COL32(90, 90, 96, 255), 3.0f,
					bLocked ? 2.5f * Scale : 1.0f, 0);
				if (!WeaponThing)
				{
					Draw->AddText(ImVec2(At.x + 4.0f * Scale, At.y + Icon * 0.3f), IM_COL32(200, 170, 80, 255), "none");
				}
				static const TCHAR* const SlotWords[] = {TEXT("Main weapon"), TEXT("Sidearm"), TEXT("Melee weapon")};
				if (ImGui::IsItemHovered())
				{
					const FString Line = WeaponThing
						? FString::Printf(TEXT("%s: %s\n%.1f damage a second%s\nRight click for options"), SlotWords[SlotIndex], *PiItemLabel(Sim, Weapon),
							Sim.combat().weaponDps(Weapon), bLocked ? TEXT("\nKept: they won't swap it") : TEXT(""))
						: FString::Printf(TEXT("%s: kept empty\nRight click for options"), SlotWords[SlotIndex]);
					ImGui::SetTooltip("%s", TCHAR_TO_UTF8(*Line));
				}
				if (ImGui::IsItemClicked(ImGuiMouseButton_Right) && View.faction == 1 && !View.dead)
				{
					ImGui::OpenPopup("##PiWeaponMenu");
				}
				if (ImGui::BeginPopup("##PiWeaponMenu"))
				{
					colony::GearChoiceCommand Command;
					Command.pawn = View.id;
					Command.slot = Slot;
					if (!bLocked && ImGui::Selectable("Keep this weapon (lock it)"))
					{
						Command.action = colony::GearChoiceAction::LockWeapon;
						Submit(Command);
					}
					if (bLocked && ImGui::Selectable("Let them choose a weapon (unlock)"))
					{
						Command.action = colony::GearChoiceAction::UnlockWeapon;
						Submit(Command);
					}
					if (WeaponThing && ImGui::Selectable("Put it back in a stockpile"))
					{
						Command.action = colony::GearChoiceAction::ReturnWeapon;
						Submit(Command);
					}
					ImGui::EndPopup();
				}
				ImGui::PopID();
			}
		}
		FString Doing;
		if (View.dead)
		{
			Doing = TEXT("Dead.");
		}
		else if (View.downed)
		{
			Doing = View.downedAwake ? TEXT("Lying on the ground, awake.") : TEXT("Unconscious.");
		}
		else if (View.asleep)
		{
			Doing = TEXT("Sleeping.");
		}
		else if (View.drafted)
		{
			Doing = TEXT("Drafted.");
		}
		else
		{
			Doing = PiCapF(PiWords(colony::jobTypeName(View.job))) + TEXT(".");
		}
		PiText(Doing, ColonyHud::TextDim());
		BoxTop = ImGui::GetWindowPos().y;
	}
	ImGui::End();

	// The draft and take control buttons, to the box's right.
	if (!View.dead)
	{
		ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Width + 6.0f * Scale, Bottom), ImGuiCond_Always, ImVec2(0.0f, 1.0f));
		ImGui::SetNextWindowBgAlpha(0.0f);
		if (ImGui::Begin("##PawnGizmos", nullptr, PiFlags() | ImGuiWindowFlags_NoBackground))
		{
			const float Big = 84.0f * Scale * Grow;
			if (Orders && !View.downed)
			{
				UTexture* Icon = HudIcons::Get(View.drafted ? TEXT("pawn_undraft") : TEXT("pawn_draft"), Big);
				if (PiGizmo("##PawnDraft", Icon, View.drafted ? TEXT("Stand down") : TEXT("Draft"), View.drafted, Big, Scale))
				{
					Orders->SetDraft(View.id, !View.drafted);
				}
				ColonyHud::Tip(View.drafted ? TEXT("Stand down (R). Drafted: right click to move, or on an enemy to attack.") : TEXT("Draft (R): under your orders, weapon ready."));
				ImGui::SameLine();
			}
			UPartyPanelSubsystem* Party = World->GetSubsystem<UPartyPanelSubsystem>();
			const bool bPartyMe = Bridge.GetSim() && Bridge.GetSim()->controlledPawn() == View.id;
			if (Party && !bPartyMe)
			{
				const bool bInParty = View.party != 0;
				const FString PartyKeyName = Rim3DKeys::GetKeyLabel(ERim3DAction::Party);
				if (PiGizmo("##PawnParty", nullptr, FString::Printf(TEXT("%s\nparty\n(%s)"), bInParty ? TEXT("Leave") : TEXT("Join"), *PartyKeyName), bInParty, Big, Scale))
				{
					Party->ToggleMembers({View.id});
				}
				ColonyHud::Tip(FString::Printf(TEXT("In your party they come along wherever you go and help by themselves: fight, dig, carry, look after the hurt. Not drafting. %s with nobody selected opens the party window."), *PartyKeyName));
				ImGui::SameLine();
			}
			if (!View.downed && PiGizmo("##PawnTakeControl", nullptr, FString::Printf(TEXT("Take\ncontrol\n(%s)"), *Rim3DKeys::GetKeyLabel(ERim3DAction::SwitchMode)), false, Big, Scale))
			{
				if (UProtagonistSubsystem* Protagonist = World->GetSubsystem<UProtagonistSubsystem>())
				{
					Protagonist->RequestControl(View.id);
				}
			}
			ColonyHud::Tip(TEXT("Play as them, in third person."));
		}
		ImGui::End();
	}

	// The tab row on the box.
	const float RowTop = BoxTop;
	float WindowBottom = RowTop;
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x, RowTop), ImGuiCond_Always, ImVec2(0.0f, 1.0f));
	ImGui::SetNextWindowBgAlpha(0.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2.0f * Scale, 0.0f));
	if (ImGui::Begin("##PawnTabRow", nullptr, PiFlags() | ImGuiWindowFlags_NoBackground))
	{
		const EPawnTab Order[] = {EPawnTab::Log, EPawnTab::Gear, EPawnTab::Social, EPawnTab::Bio, EPawnTab::Needs, EPawnTab::Health};
		const float Button = (Width - 5.0f * 2.0f * Scale) / 6.0f;
		for (int32 Index = 0; Index < 6; ++Index)
		{
			if (Index > 0)
			{
				ImGui::SameLine();
			}
			const EPawnTab Which = Order[Index];
			if (ColonyHud::Button(FString::Printf(TEXT("%s##PawnTab%d"), PiTabName(Which), Index), PawnTab == Which, ImVec2(Button, 0.0f)))
			{
				// Your own character's gear, skills and health open on its full-screen profile (sneed 2026-12-22).
				UCharacterProfileSubsystem* Profile = ColonistPtr->protagonist && !View.dead ? World->GetSubsystem<UCharacterProfileSubsystem>() : nullptr;
				if (Profile && (Which == EPawnTab::Gear || Which == EPawnTab::Health))
				{
					Profile->OpenPage(Which == EPawnTab::Gear ? ECharacterPage::Gear : ECharacterPage::Health);
				}
				else
				{
					PawnTab = PawnTab == Which ? EPawnTab::None : Which;
				}
			}
		}
		WindowBottom = ImGui::GetWindowPos().y;
	}
	ImGui::End();
	ImGui::PopStyleVar(2);

	// The open tab, over the row, the box still showing under it.
	if (PawnTab == EPawnTab::None)
	{
		return;
	}
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x, WindowBottom - 2.0f * Scale), ImGuiCond_Always, ImVec2(0.0f, 1.0f));
	const float TabWidth = (PawnTab == EPawnTab::Health || PawnTab == EPawnTab::Social || PawnTab == EPawnTab::Log ? 760.0f : PawnTab == EPawnTab::Needs ? 720.0f : 640.0f) * Scale * Grow;
	const float MaxHeight = FMath::Max(200.0f * Scale, WindowBottom - Viewport->Pos.y - HudLayout::RightGap(Scale) - 150.0f * Scale);
	ImGui::SetNextWindowSizeConstraints(ImVec2(TabWidth, 0.0f), ImVec2(TabWidth, MaxHeight));
	ColonyHud::HeldBoxes().Add(ImHashStr("##PawnTabWindow"));
	if (ImGui::Begin("##PawnTabWindow", nullptr, PiFlags() & ~ImGuiWindowFlags_NoScrollbar))
	{
		++Stats.PawnTabFrames;
		// Close at the top right, as RimWorld's X.
		const ImVec2 Back = ImGui::GetCursorPos();
		const float Right = Back.x + ImGui::GetContentRegionAvail().x;
		ImGui::SetCursorPos(ImVec2(Right - ImGui::GetFrameHeight(), Back.y));
		if (ImGui::SmallButton(" x ##PawnTabClose"))
		{
			PawnTab = EPawnTab::None;
		}
		ImGui::SetCursorPos(Back);
		switch (PawnTab)
		{
			case EPawnTab::Needs: DrawPawnNeeds(Bridge, View, Scale); break;
			case EPawnTab::Bio: DrawPawnBio(Bridge, View, Scale); break;
			case EPawnTab::Social: DrawPawnSocial(Bridge, View, Scale); break;
			case EPawnTab::Gear: DrawPawnGear(Bridge, View, Scale); break;
			case EPawnTab::Log: DrawPawnLogTab(Bridge, View, Scale); break;
			case EPawnTab::Health: DrawPawnHealth(Bridge, View, Scale); break;
			default: break;
		}
	}
	ImGui::End();
	(void)Now;
}

// ---- Needs: the bars on the left, mood and its thoughts on the right ----------------------------

void UPanelsSubsystem::DrawPawnNeeds(USimSubsystem& Bridge, const colony::ThingView& View, float Scale)
{
	const colony::Sim& Sim = *Bridge.GetSim();
	const float Grow = FMath::Max(1.0f, ColonyHud::TextGrow());
	if (ImGui::BeginTable("##PawnNeeds", 2, ImGuiTableFlags_SizingFixedFit))
	{
		ImGui::TableSetupColumn("needs", ImGuiTableColumnFlags_WidthFixed, 230.0f * Scale * Grow);
		ImGui::TableSetupColumn("mood", ImGuiTableColumnFlags_WidthStretch);
		ImGui::TableNextRow();
		ImGui::TableNextColumn();
		const float BarWide = 210.0f * Scale * Grow;
		const ImVec4 Cyan(0.22f, 0.78f, 0.86f, 1.0f);
		const auto Need = [&](const TCHAR* Name, float Value, const ImVec4& Fill, float Wide)
		{
			if (Value >= 0.0f)
			{
				PiBar(Name, Value, Fill, Wide, Scale, {0.1f, 0.3f});
				ImGui::Dummy(ImVec2(1.0f, 6.0f * Scale));
			}
		};
		// Every need the same: one colour, one bar size, one text size; libido last (sneed 2026-12-06).
		Need(TEXT("Food"), View.food, Cyan, BarWide);
		Need(TEXT("Rest"), View.rest, Cyan, BarWide);
		Need(TEXT("Recreation"), View.joy, Cyan, BarWide);
		Need(TEXT("Comfort"), View.comfort, Cyan, BarWide);
		Need(TEXT("Outdoors"), View.outdoors, Cyan, BarWide);
		if (View.beltHolds > 0.0f)
		{
			PiBar(TEXT("Shield"), View.beltFill, View.beltUp ? ImVec4(0.30f, 0.66f, 1.0f, 1.0f) : ImVec4(0.32f, 0.42f, 0.52f, 1.0f), BarWide, Scale, {}, ShieldBeltText::Charge(View, false));
			ColonyHud::Tip(TEXT("The worn shield belt's charge: ranged damage it can still stop. Up only with a melee weapon or bare hands. Empty, it breaks and takes five minutes to come back."));
			ImGui::Dummy(ImVec2(1.0f, 6.0f * Scale));
		}
		if (View.libido >= 0.0f)
		{
			Need(TEXT("Libido"), View.libido, Cyan, BarWide);
			ColonyHud::Tip(TEXT("Fills over three days. Lovin lowers it; full, they are sexually frustrated."));
		}

		ImGui::TableNextColumn();
		if (View.mood >= 0.0f)
		{
			float Minor = 0.0f;
			float Major = 0.0f;
			float Extreme = 0.0f;
			Sim.mood().breakLevels(View.id, Minor, Major, Extreme);
			const float MoodWide = ImGui::GetContentRegionAvail().x - 30.0f * Scale;
			PiBar(TEXT("Mood"), View.mood / 100.0f, Cyan, MoodWide, Scale, {Extreme / 100.0f, Major / 100.0f, Minor / 100.0f}, FString::Printf(TEXT("%.0f"), View.mood));
			ColonyHud::Tip(FString::Printf(TEXT("Mental breaks below %.0f (minor), %.0f (major), %.0f (extreme)."), Minor, Major, Extreme));
			ImGui::Dummy(ImVec2(1.0f, 10.0f * Scale));
			const std::vector<colony::ThoughtView> Thoughts = Sim.mood().thoughts(View.id, Sim.time().seconds);
			if (ImGui::BeginTable("##PawnThoughts", 2, ImGuiTableFlags_SizingStretchProp))
			{
				ImGui::TableSetupColumn("thought", ImGuiTableColumnFlags_WidthStretch);
				ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthFixed, 44.0f * Scale);
				for (const colony::ThoughtView& Thought : Thoughts)
				{
					ImGui::TableNextRow();
					ImGui::TableNextColumn();
					PiText(PiCap(Thought.label));
					if (!Thought.description.empty())
					{
						ColonyHud::Tip(FString(UTF8_TO_TCHAR(Thought.description.c_str())));
					}
					ImGui::TableNextColumn();
					const ImVec4 Color = Thought.offset > 0.0f ? ImVec4(0.35f, 0.9f, 0.35f, 1.0f) : Thought.offset < 0.0f ? ImVec4(0.95f, 0.38f, 0.32f, 1.0f) : ColonyHud::TextDim();
					PiText(FString::Printf(TEXT("%.0f"), Thought.offset), Color);
				}
				ImGui::EndTable();
			}
		}
		ImGui::EndTable();
	}
}

// ---- Bio: who they are, traits, skills, bed ------------------------------------------------------

void UPanelsSubsystem::DrawPawnBio(USimSubsystem& Bridge, const colony::ThingView& View, float Scale)
{
	const colony::Sim& Sim = *Bridge.GetSim();
	const colony::Colonist& Colonist = *Sim.colonistOf(View.id);
	const colony::DefDatabase& Defs = Sim.defs();
	const float Grow = FMath::Max(1.0f, ColonyHud::TextGrow());
	ColonyHud::PushLarge();
	PiText(PiName(Colonist, true));
	ImGui::SameLine(0.0f, 0.0f);
	PiText(JobTitleText::After(Sim, View.id), ColonyHud::TextDim());
	ColonyHud::PopLarge();
	PiText(FString::Printf(TEXT("%s, age %d"), Colonist.female ? TEXT("Female") : TEXT("Male"), Colonist.age));
	ImGui::Dummy(ImVec2(1.0f, 6.0f * Scale));
	if (ImGui::BeginTable("##PawnBio", 2, ImGuiTableFlags_SizingFixedFit))
	{
		ImGui::TableSetupColumn("story", ImGuiTableColumnFlags_WidthFixed, 300.0f * Scale * Grow);
		ImGui::TableSetupColumn("skills", ImGuiTableColumnFlags_WidthStretch);
		ImGui::TableNextRow();
		ImGui::TableNextColumn();
		const float Chip = 160.0f * Scale * Grow;
		const auto Story = [&](const TCHAR* Label, const std::string& Name)
		{
			if (Name.empty())
			{
				return;
			}
			const colony::Def* Def = Defs.find("Backstories", Name);
			PiText(Label);
			ImGui::SameLine(110.0f * Scale * Grow);
			PiChip(PiCap(Def ? Def->text("title", Def->label()) : Name), ImVec4(0.12f, 0.15f, 0.14f, 0.95f), Chip, Scale);
			if (Def && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip) && !Def->text("description").empty())
			{
				ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 22.0f, 0.0f));
				ImGui::BeginTooltip();
				ImGui::TextWrapped("%s", Def->text("description").c_str());
				ImGui::EndTooltip();
			}
		};
		Story(TEXT("Childhood"), Colonist.childhood);
		Story(TEXT("Adulthood"), Colonist.adulthood);
		PiText(TEXT("Traits"), ImVec4(0.95f, 0.85f, 0.35f, 1.0f));
		if (Colonist.traits.empty())
		{
			PiText(TEXT("None"), ColonyHud::TextFaint());
		}
		float LineUsed = 0.0f;
		const float Room = 290.0f * Scale * Grow;
		for (const colony::TraitRecord& Trait : Colonist.traits)
		{
			const colony::Def* Def = Defs.find("Traits", Trait.def);
			FString Label = Def ? FString(UTF8_TO_TCHAR(Def->label().c_str())) : FString(UTF8_TO_TCHAR(Trait.def.c_str()));
			std::string Description = Def ? Def->text("description") : std::string();
			for (size_t Index = 0; Def && Index < Def->count("degreeDatas"); ++Index)
			{
				const std::string Base = "degreeDatas." + std::to_string(Index);
				if (static_cast<int>(Def->integer((Base + ".degree").c_str(), 0)) == Trait.degree)
				{
					Label = UTF8_TO_TCHAR(Def->text((Base + ".label").c_str(), Def->label()).c_str());
					Description = Def->text((Base + ".description").c_str(), Description);
				}
			}
			Label = PiCapF(Label);
			const float Wide = ImGui::CalcTextSize(TCHAR_TO_UTF8(*Label)).x + 10.0f * Scale;
			if (LineUsed > 0.0f && LineUsed + Wide <= Room)
			{
				ImGui::SameLine();
			}
			else
			{
				LineUsed = 0.0f;
			}
			LineUsed += Wide + ImGui::GetStyle().ItemSpacing.x;
			PiChip(Label, ImVec4(0.12f, 0.15f, 0.14f, 0.95f), Wide, Scale);
			if (!Description.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
			{
				ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 22.0f, 0.0f));
				ImGui::BeginTooltip();
				ImGui::TextWrapped("%s", Description.c_str());
				ImGui::EndTooltip();
			}
		}
		ImGui::Dummy(ImVec2(1.0f, 4.0f * Scale));
		PiText(TEXT("Incapable of"), ImVec4(0.95f, 0.85f, 0.35f, 1.0f));
		FString Incapable;
		for (const std::string& Tag : Colonist.disabledWorkTags)
		{
			Incapable += (Incapable.IsEmpty() ? TEXT("") : TEXT(", ")) + PiWords(Tag.c_str());
		}
		PiWrapped(Incapable.IsEmpty() ? FString(TEXT("None")) : PiCapF(Incapable), Incapable.IsEmpty() ? ColonyHud::TextFaint() : ColonyHud::TextMain());

		// Bed.
		ImGui::Dummy(ImVec2(1.0f, 4.0f * Scale));
		const colony::Entity BedOwned = Sim.jobs().bedOf(View.id);
		const colony::ThingView* BedView = BedOwned == colony::kNoEntity ? nullptr : Bridge.GetCurrentSnapshot().find(BedOwned);
		PiText(TEXT("Bed"), ImVec4(0.95f, 0.85f, 0.35f, 1.0f));
		PiText(BedView ? PiCap(Defs.get(BedView->def).label()) : FString(TEXT("None (sleeps on the ground)")));
		if (BedView)
		{
			ImGui::SameLine();
			if (ImGui::SmallButton("Free it"))
			{
				AssignBed(BedOwned, colony::kNoEntity);
			}
		}
		ImGui::SetNextItemWidth(Room);
		if (ImGui::BeginCombo("##PawnAssignBed", "Assign a bed"))
		{
			for (const colony::ThingView& Other : Bridge.GetCurrentSnapshot().things)
			{
				if (Other.category != colony::ThingCategory::Building || Other.stage != colony::ConstructionStage::Built || !Defs.get(Other.def).has("building.bed"))
				{
					continue;
				}
				ImGui::PushID(static_cast<int32>(entt::to_integral(Other.id)));
				const FString Line = FString::Printf(TEXT("%s at %d, %d"), *PiCap(Defs.get(Other.def).label()), FMath::FloorToInt32(Other.x), FMath::FloorToInt32(Other.y));
				if (ImGui::Selectable(TCHAR_TO_UTF8(*Line), Other.id == BedOwned))
				{
					AssignBed(Other.id, View.id);
				}
				ImGui::PopID();
			}
			ImGui::EndCombo();
		}

		// Skills, with passion flames and a bar.
		ImGui::TableNextColumn();
		const float NameWide = 120.0f * Scale * Grow;
		const float Flame = ImGui::GetTextLineHeight();
		const float ColumnWide = ImGui::GetContentRegionAvail().x;
		const float BarWide = ColumnWide - NameWide - Flame - 12.0f * Scale;
		// Show XP (sneed 2026-12-07): a thin bar under each name, as wide as the names' column, for the experience towards the
		// next level; hovering a skill tells the numbers.
		ImGui::Checkbox("Show XP##PawnSkillXp", &bShowSkillXp);
		const colony::SkillRules& Rules = Sim.jobs().skillRules();
		for (const colony::SkillRecord& Skill : Colonist.skills)
		{
			const colony::Def* SkillDef = Defs.find("Skills", Skill.def);
			const FString SkillName = PiCap(SkillDef ? SkillDef->label() : Skill.def);
			const ImVec2 RowMin = ImGui::GetCursorScreenPos();
			PiText(SkillName, Skill.disabled ? ColonyHud::TextFaint() : ColonyHud::TextMain());
			const float RowBottom = ImGui::GetItemRectMax().y;
			const int32 MaxLevel = Rules.maxLevel();
			const double Need = Rules.xpToNextLevel.empty() ? 0.0
				: Rules.xpToNextLevel[static_cast<size_t>(FMath::Clamp(Skill.level, 0, FMath::Max(0, MaxLevel)))];
			const float Fill = Need > 0.0 ? FMath::Clamp(static_cast<float>(static_cast<double>(Skill.xp) / Need), 0.0f, 1.0f) : 0.0f;
			if (bShowSkillXp && !Skill.disabled)
			{
				ImDrawList* Under = ImGui::GetWindowDrawList();
				const float Thick = FMath::Max(2.0f, 2.0f * Scale);
				const float Left = RowMin.x;
				const float Wide = NameWide - 10.0f * Scale;
				Under->AddRectFilled(ImVec2(Left, RowBottom - Thick), ImVec2(Left + Wide, RowBottom), IM_COL32(40, 46, 44, 200));
				Under->AddRectFilled(ImVec2(Left, RowBottom - Thick), ImVec2(Left + Wide * Fill, RowBottom), ImGui::GetColorU32(ColonyHud::Accent()));
			}
			if (ImGui::IsMouseHoveringRect(RowMin, ImVec2(RowMin.x + ColumnWide, RowBottom)))
			{
				ImGui::BeginTooltip();
				ImGui::TextColored(ColonyHud::Accent(), "%s: level %d", TCHAR_TO_UTF8(*SkillName), Skill.level);
				if (Skill.disabled)
				{
					ImGui::TextColored(ColonyHud::TextDim(), "Can't do this work: learns nothing.");
				}
				else
				{
					if (Skill.level >= MaxLevel && MaxLevel > 0)
					{
						ImGui::TextUnformatted(TCHAR_TO_UTF8(*FString::Printf(TEXT("Top level. Experience %.0f / %.0f keeps it from slipping."), Skill.xp, Need)));
					}
					else
					{
						ImGui::TextUnformatted(TCHAR_TO_UTF8(*FString::Printf(TEXT("Experience %.0f / %.0f to level %d"), Skill.xp, Need, Skill.level + 1)));
					}
					const int32 PassionIndex = static_cast<int32>(Skill.passion);
					const double Learn = Rules.passionLearn[FMath::Clamp(PassionIndex, 0, 2)];
					const TCHAR* PassionWord = Skill.passion == colony::Passion::Major ? TEXT("burning passion") : Skill.passion == colony::Passion::Minor ? TEXT("interested") : TEXT("no passion");
					ImGui::TextUnformatted(TCHAR_TO_UTF8(*FString::Printf(TEXT("Learns at %.0f%% (%s)"), Learn * 100.0, PassionWord)));
					ImGui::TextUnformatted(TCHAR_TO_UTF8(*FString::Printf(TEXT("Learned today: %.0f (slows to %.0f%% after %.0f)"), Skill.xpToday, Rules.xpFactorOverCap * 100.0, Rules.dailyXpSoftCap)));
					ImGui::TextColored(ColonyHud::TextDim(), "Doing the work this skill is for raises it a little every second.");
				}
				if (SkillDef && !SkillDef->text("description").empty())
				{
					ImGui::PushTextWrapPos(ImGui::GetFontSize() * 22.0f);
					ImGui::TextColored(ColonyHud::TextDim(), "%s", SkillDef->text("description").c_str());
					ImGui::PopTextWrapPos();
				}
				ImGui::EndTooltip();
			}
			ImGui::SameLine(NameWide);
			const ImVec2 FlameAt = ImGui::GetCursorScreenPos();
			ImGui::Dummy(ImVec2(Flame, Flame));
			if (Skill.passion != colony::Passion::None)
			{
				if (UTexture* Icon = HudIcons::Get(Skill.passion == colony::Passion::Major ? TEXT("passion_major") : TEXT("passion_minor"), Flame))
				{
					HudIcons::Draw(ImGui::GetWindowDrawList(), Icon, ImVec2(FlameAt.x + Flame * 0.5f, FlameAt.y + Flame * 0.5f), Flame);
				}
				else
				{
					ImGui::GetWindowDrawList()->AddText(FlameAt, ImGui::GetColorU32(ColonyHud::Ember()), Skill.passion == colony::Passion::Major ? "**" : "*");
				}
			}
			ImGui::SameLine();
			if (Skill.disabled)
			{
				PiText(TEXT("-"), ColonyHud::TextFaint());
				continue;
			}
			const ImVec2 Min = ImGui::GetCursorScreenPos();
			const float Height = ImGui::GetTextLineHeight();
			ImGui::Dummy(ImVec2(BarWide, Height));
			ImDrawList* Draw = ImGui::GetWindowDrawList();
			Draw->AddRectFilled(Min, ImVec2(Min.x + BarWide * FMath::Clamp(Skill.level / 20.0f, 0.0f, 1.0f), Min.y + Height), IM_COL32(70, 78, 74, 220));
			Draw->AddText(ImVec2(Min.x + 4.0f * Scale, Min.y), ImGui::GetColorU32(ColonyHud::TextMain()), TCHAR_TO_UTF8(*FString::FromInt(Skill.level)));
		}
		ImGui::EndTable();
	}
}

// ---- Social: relations and the talks --------------------------------------------------------------

void UPanelsSubsystem::DrawPawnSocial(USimSubsystem& Bridge, const colony::ThingView& View, float Scale)
{
	const colony::Sim& Sim = *Bridge.GetSim();
	const colony::SocialSystem& Social = Sim.social();
	TArray<colony::Entity> Others;
	GetColonists(Others, true);
	struct FRow
	{
		colony::Entity Who;
		FString Relation;
		float Mine;
		float Theirs;
		bool bDead;
	};
	TArray<FRow> Rows;
	for (const colony::Entity Other : Others)
	{
		if (Other == View.id)
		{
			continue;
		}
		const colony::ThingView* OtherView = Bridge.GetCurrentSnapshot().find(Other);
		FRow Row{Other, TEXT("Acquaintance"), Social.opinion(View.id, Other), Social.opinion(Other, View.id), OtherView && OtherView->dead};
		if (const colony::Bond* Bond = Social.bondBetween(View.id, Other))
		{
			Row.Relation = PiCapF(PiWords(colony::bondKindName(Bond->kind)));
			// The bond is the same for both; the man of the two is the partner (docs/design/concubines.md).
			const colony::Colonist* OtherRecord = Sim.colonistOf(Other);
			if (Bond->kind == colony::BondKind::Concubine && OtherRecord && !OtherRecord->female)
			{
				Row.Relation = TEXT("Partner");
			}
		}
		else if (Social.rival(View.id, Other))
		{
			Row.Relation = TEXT("Rival");
		}
		else if (Social.friends(View.id, Other))
		{
			Row.Relation = TEXT("Friend");
		}
		if (Social.haremMan(View.id) == Other || Social.haremMan(Other) == View.id)
		{
			Row.Relation += TEXT(" (harem)");
		}
		Rows.Add(Row);
	}
	Rows.Sort([](const FRow& A, const FRow& B) { return A.Mine > B.Mine; });
	if (Rows.IsEmpty())
	{
		PiText(TEXT("No one else in the colony."), ColonyHud::TextDim());
	}
	else if (ImGui::BeginTable("##PawnSocial", 4, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_RowBg))
	{
		ImGui::TableSetupColumn("relation", ImGuiTableColumnFlags_WidthFixed, 170.0f * Scale);
		ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthFixed, 280.0f * Scale);
		ImGui::TableSetupColumn("mine", ImGuiTableColumnFlags_WidthFixed, 70.0f * Scale);
		ImGui::TableSetupColumn("theirs", ImGuiTableColumnFlags_WidthStretch);
		for (const FRow& Row : Rows)
		{
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			PiText(Row.Relation, ColonyHud::TextDim());
			ImGui::TableNextColumn();
			const colony::Colonist* Other = Sim.colonistOf(Row.Who);
			PiText(Other ? PiName(*Other, true) : PiWho(Sim, Row.Who));
			if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
			{
				FString Why;
				for (const colony::OpinionLine& Line : Social.opinionLines(View.id, Row.Who))
				{
					Why += FString::Printf(TEXT("%s: %+.0f\n"), *PiCap(Line.label), Line.offset);
				}
				if (!Why.IsEmpty())
				{
					ImGui::SetTooltip("%s", TCHAR_TO_UTF8(*Why));
				}
			}
			ImGui::TableNextColumn();
			PiText(FString::Printf(TEXT("%+.0f"), Row.Mine), Row.Mine > 0.0f ? ImVec4(0.35f, 0.9f, 0.35f, 1.0f) : Row.Mine < 0.0f ? ImVec4(0.95f, 0.38f, 0.32f, 1.0f) : ColonyHud::TextDim());
			ImGui::TableNextColumn();
			if (Row.bDead)
			{
				PiText(TEXT("Dead"), ColonyHud::TextFaint());
			}
			else
			{
				PiText(FString::Printf(TEXT("(%+.0f)"), Row.Theirs), ImVec4(0.35f, 0.75f, 0.35f, 0.75f));
				ColonyHud::Tip(TEXT("What they think of this colonist"));
			}
		}
		ImGui::EndTable();
	}
	ImGui::Separator();
	int32 Shown = 0;
	for (int32 Index = PawnLog.Num() - 1; Index >= 0 && Shown < 40; --Index)
	{
		const FPawnLogLine& Line = PawnLog[Index];
		if (!Line.bCombat && (Line.A == View.id || Line.B == View.id))
		{
			PiWrapped(Line.Text, Shown < 3 ? ColonyHud::TextMain() : ColonyHud::TextDim());
			++Shown;
		}
	}
	if (Shown == 0)
	{
		PiText(TEXT("No talks yet."), ColonyHud::TextFaint());
	}
}

// ---- Gear: what they carry and wear ------------------------------------------------------------------

void UPanelsSubsystem::DrawPawnGear(USimSubsystem& Bridge, const colony::ThingView& View, float Scale)
{
	const colony::Sim& Sim = *Bridge.GetSim();
	const entt::registry& Reg = Sim.things().registry();
	const colony::ApparelStats& Apparel = Sim.apparel().stats();
	const colony::Gear* Gear = Reg.try_get<colony::Gear>(View.id);
	float Carried = 0.0f;
	if (Gear)
	{
		for (const colony::Entity Item : Gear->stowed)
		{
			Carried += Apparel.weightKg(Reg, Item);
		}
		for (const colony::Entity Item : Gear->inventory)
		{
			Carried += Apparel.weightKg(Reg, Item);
		}
		if (Gear->weapon != colony::kNoEntity)
		{
			Carried += Apparel.weightKg(Reg, Gear->weapon);
		}
	}
	PiText(FString::Printf(TEXT("Mass carried: %.2f / %.0f kg"), Carried, Sim.jobs().carryCapacity(View.id)));
	float Low = 0.0f;
	float High = 0.0f;
	if (Sim.temperature().comfortRange(View.id, Low, High))
	{
		PiText(FString::Printf(TEXT("Comfortable temperature range: %.0f C ~ %.0f C"), Low, High));
	}
	// Overall armour: each piece's share stacked (what gets through one gets through the next).
	if (Gear)
	{
		ColonyHud::Heading(TEXT("Overall armour"));
		const int32 Fields[] = {1, 0, 3};
		const TCHAR* Names[] = {TEXT("Sharp"), TEXT("Blunt"), TEXT("Heat")};
		for (int32 Index = 0; Index < 3; ++Index)
		{
			float Through = 1.0f;
			for (const colony::Entity Item : Gear->apparel)
			{
				Through *= 1.0f - FMath::Clamp(Apparel.mitigation(Reg, Item).pct[Fields[Index]] / 100.0f, 0.0f, 1.0f);
			}
			PiText(Names[Index]);
			ImGui::SameLine(150.0f * Scale);
			PiText(FString::Printf(TEXT("%.0f%%"), (1.0f - Through) * 100.0f));
		}
	}
	const auto ItemRow = [&](colony::Entity Item, const TCHAR* Action, const char* Command)
	{
		const colony::Thing* Thing = Reg.try_get<colony::Thing>(Item);
		if (!Thing)
		{
			return;
		}
		ImGui::PushID(static_cast<int32>(entt::to_integral(Item)));
		const float RowRight = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
		const float Icon = ImGui::GetTextLineHeight() * 1.3f;
		if (UTexture* Picture = ItemIconTile::Get(GetWorld(), Thing->def))
		{
			ImGui::Image(ImTextureRef(Picture), ImVec2(Icon, Icon));
			ImGui::SameLine();
		}
		PiText(PiItemLabel(Sim, Item));
		ImGui::SameLine(RowRight - 200.0f * Scale);
		PiText(PiKg(Apparel.weightKg(Reg, Item)), ColonyHud::TextDim());
		if (Command && !View.dead && !View.downed)
		{
			ImGui::SameLine(RowRight - 80.0f * Scale);
			if (ImGui::SmallButton(TCHAR_TO_UTF8(Action)))
			{
				Submit(colony::InventoryCommand{View.id, Command, Item, 0});
			}
		}
		ImGui::PopID();
	};
	ColonyHud::Heading(TEXT("Equipment"));
	if (Gear && Gear->weapon != colony::kNoEntity)
	{
		ItemRow(Gear->weapon, TEXT(""), nullptr);
	}
	for (const colony::Entity Item : Gear ? Gear->stowed : std::vector<colony::Entity>())
	{
		ItemRow(Item, TEXT(""), nullptr);
	}
	if (!Gear || (Gear->weapon == colony::kNoEntity && Gear->stowed.empty()))
	{
		PiText(TEXT("None"), ColonyHud::TextFaint());
	}
	// Which kinds of weapon they may pick up for themselves (sneed 2026-12-07: "Bob is only allowed shotguns").
	if (Reg.all_of<colony::Colonist>(View.id) && View.faction == 1)
	{
		ColonyHud::Heading(TEXT("Weapons they may use"));
		const colony::GearChoice* Choice = Reg.try_get<colony::GearChoice>(View.id);
		const uint32 Kinds = Choice ? Choice->weaponKinds : colony::kAllWeaponKinds;
		static const TCHAR* const KindWords[colony::kWeaponKindCount] = {TEXT("Pistols"), TEXT("SMGs"), TEXT("Rifles"), TEXT("Shotguns"),
			TEXT("Sniper rifles"), TEXT("Heavy guns"), TEXT("Launchers"), TEXT("Bows"), TEXT("Thrown"), TEXT("Blades"), TEXT("Blunt"), TEXT("Spears")};
		if (ImGui::BeginTable("##PawnWeaponKinds", 3, ImGuiTableFlags_SizingStretchSame))
		{
			for (int32 Kind = 0; Kind < colony::kWeaponKindCount; ++Kind)
			{
				ImGui::TableNextColumn();
				bool bOn = (Kinds & (1u << Kind)) != 0;
				if (ImGui::Checkbox(TCHAR_TO_UTF8(*FString::Printf(TEXT("%s##WeaponKind%d"), KindWords[Kind], Kind)), &bOn))
				{
					colony::GearChoiceCommand Command;
					Command.pawn = View.id;
					Command.action = colony::GearChoiceAction::WeaponKinds;
					Command.value = bOn ? (Kinds | (1u << Kind)) : (Kinds & ~(1u << Kind));
					Submit(Command);
				}
			}
			ImGui::EndTable();
		}
		if (ColonyHud::Button(TEXT("All##WeaponKindsAll")))
		{
			colony::GearChoiceCommand Command;
			Command.pawn = View.id;
			Command.action = colony::GearChoiceAction::WeaponKinds;
			Command.value = colony::kAllWeaponKinds;
			Submit(Command);
		}
		ColonyHud::Tip(TEXT("They pick the weapon with the most damage a second from a stockpile, the best to the most skilled."));
	}
	ColonyHud::Heading(TEXT("Apparel"));
	for (const colony::Entity Item : Gear ? Gear->apparel : std::vector<colony::Entity>())
	{
		ItemRow(Item, TEXT("Drop"), "TakeOff");
	}
	if (!Gear || Gear->apparel.empty())
	{
		PiText(TEXT("None"), ColonyHud::TextFaint());
	}
	ColonyHud::Heading(TEXT("Inventory"));
	for (const colony::Entity Item : Gear ? Gear->inventory : std::vector<colony::Entity>())
	{
		ItemRow(Item, TEXT("Drop"), "Drop");
	}
	if (!Gear || Gear->inventory.empty())
	{
		PiText(TEXT("Nothing"), ColonyHud::TextFaint());
	}
}

// ---- Log: talks and fights ---------------------------------------------------------------------------

void UPanelsSubsystem::DrawPawnLogTab(USimSubsystem& Bridge, const colony::ThingView& View, float Scale)
{
	ImGui::Checkbox("Show social", &bPawnLogSocial);
	ImGui::SameLine(0.0f, 24.0f * Scale);
	ImGui::Checkbox("Show combat", &bPawnLogCombat);
	ImGui::Separator();
	const colony::Sim& Sim = *Bridge.GetSim();
	int32 Shown = 0;
	if (ImGui::BeginTable("##PawnLogTable", 2, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_RowBg))
	{
		ImGui::TableSetupColumn("what", ImGuiTableColumnFlags_WidthStretch);
		ImGui::TableSetupColumn("when", ImGuiTableColumnFlags_WidthFixed, 110.0f * Scale);
		for (int32 Index = PawnLog.Num() - 1; Index >= 0 && Shown < 200; --Index)
		{
			const FPawnLogLine& Line = PawnLog[Index];
			if ((Line.A != View.id && Line.B != View.id) || (Line.bCombat ? !bPawnLogCombat : !bPawnLogSocial))
			{
				continue;
			}
			++Shown;
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			PiWrapped(Line.Text, Line.bCombat ? ImVec4(0.95f, 0.62f, 0.52f, 1.0f) : ColonyHud::TextMain());
			ImGui::TableNextColumn();
			const int64 Ago = FMath::Max<int64>(0, Sim.time().seconds - Line.GameSeconds);
			PiText(Ago < colony::kSecondsPerHour ? FString::Printf(TEXT("%lld min ago"), static_cast<long long>(Ago / colony::kSecondsPerMinute))
				: Ago < colony::kSecondsPerDay ? FString::Printf(TEXT("%lld h ago"), static_cast<long long>(Ago / colony::kSecondsPerHour))
				: FString::Printf(TEXT("%lld days ago"), static_cast<long long>(Ago / colony::kSecondsPerDay)), ColonyHud::TextFaint());
		}
		ImGui::EndTable();
	}
	if (Shown == 0)
	{
		PiText(TEXT("Nothing yet."), ColonyHud::TextFaint());
	}
}

// ---- Health: Overview (care, pain, capacities) or Operations, with the body's conditions on the right ----

void UPanelsSubsystem::DrawPawnHealth(USimSubsystem& Bridge, const colony::ThingView& View, float Scale)
{
	const colony::Sim& Sim = *Bridge.GetSim();
	const colony::DefDatabase& Defs = Sim.defs();
	const float Grow = FMath::Max(1.0f, ColonyHud::TextGrow());
	colony::HealthReport Report;
	if (!Sim.healthReport(View.id, Report))
	{
		PiText(TEXT("No health to show."), ColonyHud::TextDim());
		return;
	}
	if (ColonyHud::Button(TEXT("Overview##PawnHealthOverview"), !bHealthOperations, ImVec2(140.0f * Scale * Grow, 0.0f)))
	{
		bHealthOperations = false;
	}
	ImGui::SameLine();
	if (ColonyHud::Button(TEXT("Operations##PawnHealthOps"), bHealthOperations, ImVec2(140.0f * Scale * Grow, 0.0f)))
	{
		bHealthOperations = true;
	}
	// Self-tending (sneed 2026-12-07): a colonist tends its own wounds, without medicine, unless switched off here.
	if (Sim.things().registry().all_of<colony::Colonist>(View.id))
	{
		const colony::GearChoice* Choice = Sim.things().registry().try_get<colony::GearChoice>(View.id);
		const bool bSelfTend = !Choice || Choice->selfTend;
		ImGui::SameLine();
		if (ColonyHud::Button(bSelfTend ? TEXT("Self-tend: on##PawnSelfTend") : TEXT("Self-tend: off##PawnSelfTend"), bSelfTend,
			ImVec2(140.0f * Scale * Grow, 0.0f)))
		{
			colony::GearChoiceCommand Command;
			Command.pawn = View.id;
			Command.action = colony::GearChoiceAction::SelfTend;
			Command.value = bSelfTend ? 0u : 1u;
			Submit(Command);
		}
		ColonyHud::Tip(TEXT("Tends their own wounds when free, any wound, without medicine. Click to switch."));
	}
	if (ImGui::BeginTable("##PawnHealth", 2, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_BordersInnerV))
	{
		ImGui::TableSetupColumn("left", ImGuiTableColumnFlags_WidthFixed, 290.0f * Scale * Grow);
		ImGui::TableSetupColumn("right", ImGuiTableColumnFlags_WidthStretch);
		ImGui::TableNextRow();
		ImGui::TableNextColumn();
		if (!bHealthOperations)
		{
			// The best medicine a doctor may use on them.
			static const char* const CareNames[] = {"NoCare", "NoMedicine", "Herbal", "Normal", "Best"};
			static const TCHAR* const CareLabels[] = {TEXT("No care"), TEXT("No medicine"), TEXT("Herbal or worse"), TEXT("Normal or worse"), TEXT("Best")};
			const int32 Care = FMath::Clamp(static_cast<int32>(Sim.medicine().careOf(View.id)), 0, 4);
			PiText(TEXT("Allow medicine:"));
			ImGui::SameLine();
			ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
			if (ImGui::BeginCombo("##PawnCare", TCHAR_TO_UTF8(CareLabels[Care])))
			{
				for (int32 Index = 0; Index < 5; ++Index)
				{
					if (ImGui::Selectable(TCHAR_TO_UTF8(CareLabels[Index]), Index == Care))
					{
						Submit(colony::SetMedicalCareCommand{View.id, CareNames[Index]});
					}
				}
				ImGui::EndCombo();
			}
			ImGui::Separator();
			const auto Row = [&](const FString& Name, const FString& Value, const ImVec4& Color)
			{
				PiText(Name);
				ImGui::SameLine(190.0f * Scale * Grow);
				PiText(Value, Color);
			};
			const FString PainWord = Report.pain <= 0.001f ? TEXT("None") : Report.pain < 0.15f ? TEXT("Minor") : Report.pain < 0.4f ? TEXT("Serious") : Report.pain < 0.8f ? TEXT("Intense") : TEXT("Extreme");
			Row(TEXT("Pain"), PainWord, Report.pain > 0.4f ? ColonyHud::Bad() : Report.pain > 0.0f ? ColonyHud::Warn() : ImVec4(0.5f, 0.6f, 0.95f, 1.0f));
			if (Report.bleedPerDay > 0.0f)
			{
				Row(TEXT("Bleeding"), FString::Printf(TEXT("%.0f%%/day"), Report.bleedPerDay * 100.0f), ColonyHud::Bad());
			}
			if (Report.bloodLoss > 0.0f)
			{
				Row(TEXT("Blood lost"), FString::Printf(TEXT("%.0f%%"), Report.bloodLoss * 100.0f), ColonyHud::Warn());
			}
			ImGui::Dummy(ImVec2(1.0f, 4.0f * Scale));
			for (const colony::HealthReport::CapacityLine& Capacity : Report.capacities)
			{
				const colony::Def* CapacityDef = Defs.find("Capacities", Capacity.name);
				const ImVec4 Color = Capacity.value > 1.001f ? ImVec4(0.55f, 0.55f, 1.0f, 1.0f) : Capacity.value >= 0.999f ? ImVec4(0.5f, 0.6f, 0.95f, 1.0f)
					: Capacity.value > 0.5f ? ColonyHud::Warn() : ColonyHud::Bad();
				Row(PiCap(CapacityDef ? CapacityDef->label() : Capacity.name), FString::Printf(TEXT("%.0f%%"), Capacity.value * 100.0f), Color);
			}
		}
		else
		{
			// Operations: add one, and those queued.
			const std::vector<std::string> PartLabels = Sim.health().partLabels(View.def);
			ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
			if (ImGui::BeginCombo("##PawnAddOperation", "Add bill"))
			{
				for (const colony::SurgeryRecipe& Recipe : Sim.surgery().recipes())
				{
					for (const int Part : Sim.surgery().targets(View.id, Recipe))
					{
						const std::string PartLabel = Part >= 0 && Part < static_cast<int>(PartLabels.size()) ? PartLabels[static_cast<size_t>(Part)] : std::string();
						const FString Label = FString::Printf(TEXT("%s%s%s##op%s%d"), *PiCap(Recipe.label), PartLabel.empty() ? TEXT("") : TEXT(": "), UTF8_TO_TCHAR(PartLabel.c_str()),
							UTF8_TO_TCHAR(Recipe.defName.c_str()), Part);
						if (ImGui::Selectable(TCHAR_TO_UTF8(*Label)))
						{
							Submit(colony::AddOperationCommand{View.id, Recipe.defName, Part});
						}
					}
				}
				ImGui::EndCombo();
			}
			ColonyHud::Tip(TEXT("Operations that can be done on them now. A doctor does them in a bed."));
			const std::vector<colony::OperationLine> Lines = Sim.surgery().lines(View.id);
			if (Lines.empty())
			{
				PiText(TEXT("None planned."), ColonyHud::TextFaint());
			}
			for (const colony::OperationLine& Line : Lines)
			{
				ImGui::PushID(static_cast<int32>(Line.id));
				PiWrapped(FString::Printf(TEXT("%s%s%s (Medicine %d)"), *PiCap(Line.label), Line.part.empty() ? TEXT("") : TEXT(": "), UTF8_TO_TCHAR(Line.part.c_str()), Line.minSkill));
				if (ImGui::SmallButton("Remove"))
				{
					Submit(colony::RemoveOperationCommand{View.id, Line.id});
				}
				ImGui::PopID();
			}
		}

		// The body: each part with what is on it (implants, wounds, missing), then the whole body's conditions.
		ImGui::TableNextColumn();
		struct FLine
		{
			FString Part;
			FString What;
			ImVec4 Color;
		};
		TArray<FLine> Lines;
		const ImVec4 Implant(0.55f, 0.55f, 1.0f, 1.0f);
		for (const colony::HealthReport::AddedLine& Line : Report.addedParts)
		{
			Lines.Add({PiCap(Line.part), FString::Printf(TEXT("%s (%.0f%%)"), *PiCap(Line.label), Line.efficiency * 100.0f), Implant});
		}
		for (const colony::HealthReport::InjuryLine& Line : Report.injuries)
		{
			const ImVec4 Color = Line.permanent ? ColonyHud::TextDim() : Line.tended ? ImVec4(0.85f, 0.85f, 0.6f, 1.0f) : ColonyHud::Bad();
			Lines.Add({PiCap(Line.part), FString::Printf(TEXT("%s%s%s"), *PiCap(Line.injury), Line.tended ? TEXT(" (tended)") : TEXT(""), Line.permanent ? TEXT(" (old)") : TEXT("")), Color});
		}
		for (const std::string& Part : Report.missingParts)
		{
			Lines.Add({PiCap(Part), TEXT("Missing"), ColonyHud::Bad()});
		}
		for (const colony::HealthReport::DiseaseLine& Line : Report.diseases)
		{
			if (Line.visible)
			{
				Lines.Add({Line.part.empty() ? FString(TEXT("Whole body")) : PiCap(Line.part), FString::Printf(TEXT("%s (%s), immunity %.0f%%"), *PiCap(Line.name),
					UTF8_TO_TCHAR(Line.stage.c_str()), Line.immunity * 100.0f), Line.lifeThreatening ? ColonyHud::Bad() : ColonyHud::Warn()});
			}
		}
		for (const colony::HealthReport::EnvironmentLine& Line : Report.environment)
		{
			Lines.Add({TEXT("Whole body"), FString::Printf(TEXT("%s (%s)"), *PiCap(Line.name), UTF8_TO_TCHAR(Line.stage.c_str())), Line.lifeThreatening ? ColonyHud::Bad() : ColonyHud::Warn()});
		}
		Lines.StableSort([](const FLine& A, const FLine& B) { return A.Part == TEXT("Whole body") ? false : B.Part == TEXT("Whole body") ? true : A.Part < B.Part; });
		if (Report.dead)
		{
			PiText(TEXT("Dead"), ColonyHud::Bad());
		}
		if (Lines.IsEmpty())
		{
			PiText(TEXT("Healthy"), ColonyHud::Good());
		}
		else if (ImGui::BeginTable("##PawnBody", 2, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_RowBg))
		{
			ImGui::TableSetupColumn("part", ImGuiTableColumnFlags_WidthFixed, 170.0f * Scale * Grow);
			ImGui::TableSetupColumn("what", ImGuiTableColumnFlags_WidthStretch);
			FString LastPart;
			for (const FLine& Line : Lines)
			{
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				if (Line.Part != LastPart)
				{
					PiText(Line.Part, ImVec4(0.55f, 0.85f, 0.55f, 1.0f));
					LastPart = Line.Part;
				}
				ImGui::TableNextColumn();
				PiText(Line.What, Line.Color);
			}
			ImGui::EndTable();
		}
		ImGui::EndTable();
	}
}
