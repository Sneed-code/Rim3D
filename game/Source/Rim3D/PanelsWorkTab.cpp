// The Work tab (docs/design/ui-layout.md "Work tab"): every colonist's work priorities as a grid of even squares.
//
// sneed 2026-12-04, with RimWorld screenshots as the layout reference:
// - The work names sit over their columns in two staggered rows, so every column is only as wide as its square and the
//   whole grid fits; a short tick runs from each name down to its column.
// - Under the last colonist, a row of painted work icons as big as the squares, so you can see which column is which.
// - Passions: a small flame in the square for a passion, a big one for a burning passion.
// - Hovering a square gives a coloured tooltip: the work and its priority, its skills, the colonist's average of them,
//   their passion and what the work is.
// - Alt toggles the squares between priorities and the colonist's skill for each work (with the flames), to see at a
//   glance who is best and worst at what. Closing and opening the tab goes back to priorities.

#include "PanelsSubsystem.h"

#include "ColonyHudStyle.h"
#include "ColonyHudSubsystem.h"
#include "HudIcons.h"
#include "HudLayout.h"
#include "JobTitleText.h"
#include "SimSubsystem.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"

#include <imgui.h>

#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Departments.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <string>
#include <vector>

namespace
{
	ImGuiWindowFlags PwtFlags()
	{
		return ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
			ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
	}

	FString PwtCapital(const std::string& Text)
	{
		FString Out = UTF8_TO_TCHAR(Text.c_str());
		if (!Out.IsEmpty())
		{
			Out[0] = FChar::ToUpper(Out[0]);
		}
		return Out;
	}

	void PwtText(const ImVec4& Color, const FString& Text)
	{
		const FTCHARToUTF8 Utf8(*Text);
		ImGui::TextColored(Color, "%s", Utf8.Get());
	}

	// The tooltip colours, after RimWorld's: the work's name gold, skills light blue, numbers by how good they are.
	ImVec4 PwtGold() { return ImVec4(1.00f, 0.84f, 0.42f, 1.0f); }
	ImVec4 PwtSkillBlue() { return ImVec4(0.55f, 0.80f, 1.00f, 1.0f); }
	ImVec4 PwtFlame() { return ImVec4(1.00f, 0.60f, 0.20f, 1.0f); }

	/** The number's colour in a square, as RimWorld's: 1 bright green, 2 yellow, 3 tan, 4 grey. */
	ImVec4 PwtPriorityText(int32 Priority)
	{
		switch (Priority)
		{
			case 1: return ImVec4(0.30f, 1.00f, 0.30f, 1.0f);
			case 2: return ImVec4(1.00f, 0.92f, 0.45f, 1.0f);
			case 3: return ImVec4(0.86f, 0.76f, 0.58f, 1.0f);
			default: return ImVec4(0.70f, 0.70f, 0.70f, 1.0f);
		}
	}

	const TCHAR* PwtPriorityWord(int32 Priority)
	{
		switch (Priority)
		{
			case 1: return TEXT("Top priority");
			case 2: return TEXT("High priority");
			case 3: return TEXT("Normal priority");
			case 4: return TEXT("Low priority");
			default: return TEXT("Not assigned");
		}
	}

	/** A skill level's colour: red for poor, bone for fair, green for good, gold for great. */
	ImVec4 PwtSkillColor(float Level)
	{
		if (Level < 4.0f)
		{
			return ColonyHud::Bad();
		}
		if (Level < 10.0f)
		{
			return ColonyHud::TextMain();
		}
		if (Level < 16.0f)
		{
			return ColonyHud::Good();
		}
		return PwtGold();
	}

	/** What a colonist brings to one work: the average of its relevant skills and the strongest passion among them. */
	struct FPwtSkill
	{
		bool bHasSkills = false;
		float Average = 0.0f;
		colony::Passion Passion = colony::Passion::None;
	};

	FPwtSkill PwtSkillFor(const colony::Def& WorkDef, const colony::Colonist* Colonist)
	{
		FPwtSkill Out;
		if (!Colonist)
		{
			return Out;
		}
		int32 Count = 0;
		float Sum = 0.0f;
		for (size_t I = 0;; ++I)
		{
			const std::string Skill = WorkDef.textAt("relevantSkills", I);
			if (Skill.empty())
			{
				break;
			}
			if (const colony::SkillRecord* Record = Colonist->skill(Skill))
			{
				Sum += static_cast<float>(Record->level);
				++Count;
				if (static_cast<uint8>(Record->passion) > static_cast<uint8>(Out.Passion))
				{
					Out.Passion = Record->passion;
				}
			}
		}
		if (Count > 0)
		{
			Out.bHasSkills = true;
			Out.Average = Sum / static_cast<float>(Count);
		}
		return Out;
	}

	/** A flame of height `Size` standing on `Bottom` (its base centre): the painted passion icon, or a drawn one. */
	void PwtDrawFlame(ImDrawList* Draw, const ImVec2& Bottom, float Size, bool bMajor)
	{
		if (UTexture* Icon = HudIcons::Get(bMajor ? TEXT("passion_major") : TEXT("passion_minor"), Size))
		{
			HudIcons::Draw(Draw, Icon, ImVec2(Bottom.x, Bottom.y - Size * 0.5f), Size);
			return;
		}
		const float W = Size * 0.36f;
		Draw->AddTriangleFilled(ImVec2(Bottom.x - W, Bottom.y), ImVec2(Bottom.x + W, Bottom.y), ImVec2(Bottom.x, Bottom.y - Size),
			ImGui::GetColorU32(ImVec4(1.0f, 0.45f, 0.10f, 1.0f)));
		Draw->AddTriangleFilled(ImVec2(Bottom.x - W * 0.5f, Bottom.y), ImVec2(Bottom.x + W * 0.5f, Bottom.y), ImVec2(Bottom.x, Bottom.y - Size * 0.55f),
			ImGui::GetColorU32(ImVec4(1.0f, 0.88f, 0.35f, 1.0f)));
	}

	/** The words a passion is called in the tooltip. */
	const TCHAR* PwtPassionWord(colony::Passion Passion)
	{
		switch (Passion)
		{
			case colony::Passion::Minor: return TEXT("Interested (passion)");
			case colony::Passion::Major: return TEXT("Burning passion");
			default: return nullptr;
		}
	}

	/** The coloured tooltip of a work, for one colonist (Colonist null: the column's own, from its header or icon). */
	void PwtWorkTooltip(const colony::Sim& Sim, const colony::Def& WorkDef, const colony::Colonist* Colonist, const colony::WorkPriority* Entry, const FString& Who)
	{
		ImGui::BeginTooltip();
		ImGui::PushTextWrapPos(ImGui::GetFontSize() * 22.0f);
		const FString Work = PwtCapital(WorkDef.label());
		if (Entry && Entry->disabled)
		{
			PwtText(PwtGold(), Work + TEXT(":"));
			ImGui::SameLine();
			PwtText(ColonyHud::Bad(), FString::Printf(TEXT("%s can never do this"), *Who));
		}
		else if (Entry)
		{
			PwtText(PwtGold(), Work + TEXT(":"));
			ImGui::SameLine();
			PwtText(PwtPriorityText(Entry->priority), PwtPriorityWord(Entry->priority));
		}
		else
		{
			PwtText(PwtGold(), Work);
		}
		// Relevant skills, by name.
		FString Skills;
		for (size_t I = 0;; ++I)
		{
			const std::string Skill = WorkDef.textAt("relevantSkills", I);
			if (Skill.empty())
			{
				break;
			}
			const colony::Def* SkillDef = Sim.defs().find("Skills", Skill);
			Skills += (Skills.IsEmpty() ? TEXT("") : TEXT(", ")) + (SkillDef ? PwtCapital(SkillDef->label()) : PwtCapital(Skill));
		}
		if (!Skills.IsEmpty())
		{
			PwtText(ColonyHud::TextDim(), TEXT("Relevant skills:"));
			ImGui::SameLine();
			PwtText(PwtSkillBlue(), Skills);
			if (Colonist)
			{
				const FPwtSkill Skill = PwtSkillFor(WorkDef, Colonist);
				if (Skill.bHasSkills)
				{
					PwtText(ColonyHud::TextDim(), TEXT("Average of relevant skills:"));
					ImGui::SameLine();
					PwtText(PwtSkillColor(Skill.Average), FString::Printf(TEXT("%.0f"), Skill.Average));
				}
				if (const TCHAR* Passion = PwtPassionWord(Skill.Passion))
				{
					PwtText(PwtFlame(), Passion);
					ImGui::SameLine();
					PwtText(ColonyHud::TextFaint(), TEXT("learns faster and enjoys it"));
				}
			}
		}
		else
		{
			PwtText(ColonyHud::TextFaint(), TEXT("No skill needed: anyone does it as well"));
		}
		const std::string Description = WorkDef.text("description");
		if (!Description.empty())
		{
			ImGui::Spacing();
			PwtText(ColonyHud::TextMain(), UTF8_TO_TCHAR(Description.c_str()));
		}
		if (Entry && !Entry->disabled)
		{
			ImGui::Spacing();
			PwtText(ColonyHud::TextFaint(), TEXT("Left click raises, right click lowers. Alt shows skills."));
		}
		ImGui::PopTextWrapPos();
		ImGui::EndTooltip();
	}

	/** The work's painted icon file: work_<defname in lower case>. */
	FString PwtIconName(const colony::Def& WorkDef)
	{
		return FString(TEXT("work_")) + FString(UTF8_TO_TCHAR(WorkDef.defName().c_str())).ToLower();
	}
}

void UPanelsSubsystem::DrawWorkTab(USimSubsystem& Bridge, float Scale)
{
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	const colony::Sim& Sim = *Bridge.GetSim();
	const auto& WorkTypes = Sim.jobs().workTypes();
	UColonyHudSubsystem* Hud = GetWorld()->GetSubsystem<UColonyHudSubsystem>();

	// The Alt view resets whenever the tab was shut in between (sneed: "resets to just showing priority if i open close").
	if (GFrameCounter - WorkTabLastFrame > 2)
	{
		bWorkShowSkills = false;
		bWorkAutoAssign = false;
	}
	WorkTabLastFrame = GFrameCounter;
	if (const APlayerController* Controller = GetWorld()->GetFirstPlayerController())
	{
		if (Controller->WasInputKeyJustPressed(EKeys::LeftAlt) || Controller->WasInputKeyJustPressed(EKeys::RightAlt))
		{
			bWorkShowSkills = !bWorkShowSkills;
		}
	}

	// Only work that has a scanner does anything yet.
	std::vector<int32> Columns;
	for (int32 Index = 0; Index < static_cast<int32>(WorkTypes.size()); ++Index)
	{
		if (!WorkTypes[Index].givers.empty())
		{
			Columns.push_back(Index);
		}
	}
	HudLayout::PlaceTab(Viewport, Scale);
	ImGui::SetNextWindowSizeConstraints(ImVec2(0.0f, 0.0f), ImVec2(Viewport->Size.x, Viewport->Size.y * 0.75f));
	if (!ImGui::Begin("##PanelsWork", nullptr, PwtFlags()))
	{
		ImGui::End();
		return;
	}
	++Stats.WorkTabFrames;
	ColonyHud::Title(TEXT("Work"));
	ImGui::SameLine();
	PwtText(ColonyHud::TextDim(), TEXT("  1 is done first, 4 last.  Left click raises, right click lowers."));
	ImGui::SameLine();
	if (ColonyHud::Button(bWorkShowSkills ? TEXT("Showing skills (Alt)##skills") : TEXT("Show skills (Alt)##skills"), bWorkShowSkills))
	{
		bWorkShowSkills = !bWorkShowSkills;
	}
	ColonyHud::Tip(TEXT("Alt switches the squares between priorities and each colonist's skill for that work, with passion flames"));

	ImGui::SameLine();
	if (ColonyHud::Button(TEXT("Auto assign"), bWorkAutoAssign))
	{
		bWorkAutoAssign = !bWorkAutoAssign;
	}
	ColonyHud::Tip(TEXT("Gives people the work they are best at, fills gaps such as no cook, and keeps the roles even or in your own ratios"));
	if (bWorkAutoAssign && Hud)
	{
		ImGui::Separator();
		Hud->DrawAutoAssign(Sim, Scale);
		ImGui::End();
		return;
	}

	TArray<colony::Entity> Colonists;
	GetColonists(Colonists);

	// The work groups in use, as filter buttons along the top.
	TArray<FString> Groups;
	for (const colony::Entity Pawn : Colonists)
	{
		const colony::Colonist* Colonist = Sim.colonistOf(Pawn);
		if (Colonist && !Colonist->workGroup.empty())
		{
			Groups.AddUnique(UTF8_TO_TCHAR(Colonist->workGroup.c_str()));
		}
	}
	Groups.Sort();
	if (!WorkGroupFilter.IsEmpty() && !Groups.Contains(WorkGroupFilter))
	{
		WorkGroupFilter.Reset();
	}
	PwtText(ColonyHud::TextFaint(), TEXT("Show"));
	ImGui::SameLine();
	if (ColonyHud::Button(TEXT("Everyone"), WorkGroupFilter.IsEmpty()))
	{
		WorkGroupFilter.Reset();
	}
	for (const FString& Group : Groups)
	{
		ImGui::SameLine();
		if (ColonyHud::Button(Group + TEXT("##filter"), WorkGroupFilter == Group))
		{
			WorkGroupFilter = WorkGroupFilter == Group ? FString() : Group;
		}
	}

	// Prisoners have rows too, marked as such: they can't be given work.
	TArray<colony::Entity> Prisoners;
	for (const colony::ThingView& View : Bridge.GetCurrentSnapshot().things)
	{
		if (View.category == colony::ThingCategory::Pawn && View.prisoner && !View.dead)
		{
			Prisoners.Add(View.id);
		}
	}
	TArray<colony::Entity> Rows;
	for (const colony::Entity Pawn : Colonists)
	{
		const colony::Colonist* Colonist = Sim.colonistOf(Pawn);
		const FString Group = Colonist ? FString(UTF8_TO_TCHAR(Colonist->workGroup.c_str())) : FString();
		if (WorkGroupFilter.IsEmpty() || Group == WorkGroupFilter)
		{
			Rows.Add(Pawn);
		}
	}
	if ((Rows.IsEmpty() && Prisoners.IsEmpty()) || Columns.empty())
	{
		PwtText(ColonyHud::TextMain(), TEXT("No colonists or no work to set."));
		ImGui::End();
		return;
	}

	// The grid's measures. A square is as tall as a button; the columns are a square apart plus a small gap, or wider if
	// two names on the same staggered row (two columns apart) would touch.
	const ImGuiStyle& Style = ImGui::GetStyle();
	const float Cell = FMath::RoundToFloat(FMath::Max(ImGui::GetFrameHeight(), 30.0f * Scale));
	float WidestLabel = 0.0f;
	for (const int32 Index : Columns)
	{
		WidestLabel = FMath::Max(WidestLabel, ImGui::CalcTextSize(TCHAR_TO_UTF8(*PwtCapital(Sim.defs().get(WorkTypes[Index].def).label()))).x);
	}
	const float Pitch = FMath::RoundToFloat(FMath::Max(Cell + 4.0f * Scale, (WidestLabel + 10.0f * Scale) * 0.5f));
	const float GroupWidth = 110.0f * Scale;
	float NamesWidth = ImGui::CalcTextSize("Colonist").x;
	for (const TArray<colony::Entity>* List : {&Rows, &Prisoners})
	{
		for (const colony::Entity Pawn : *List)
		{
			NamesWidth = FMath::Max(NamesWidth, ImGui::CalcTextSize(TCHAR_TO_UTF8(*(NameOf(Pawn) + JobTitleText::After(Sim, Pawn)))).x);
		}
	}
	const float GridLeft = GroupWidth + Style.ItemSpacing.x + NamesWidth + 2.0f * Style.ItemSpacing.x;
	const float GridWidth = Pitch * static_cast<float>(Columns.size());
	const float LineHeight = ImGui::GetTextLineHeight();
	ImDrawList* Draw = ImGui::GetWindowDrawList();
	const float ContentLeft = ImGui::GetCursorScreenPos().x;
	const auto ColumnCentre = [&](int32 Column) { return ContentLeft + GridLeft + Pitch * (static_cast<float>(Column) + 0.5f); };

	// ---- The staggered names over the columns -------------------------------------------------------------------------
	{
		const float Top = ImGui::GetCursorScreenPos().y;
		const float Tick = 5.0f * Scale;
		const float HeaderHeight = 2.0f * LineHeight + Tick + 2.0f * Scale;
		// The last name may stand out past its column: the window is widened by that much so it is never cut off.
		const float LastLabel = ImGui::CalcTextSize(TCHAR_TO_UTF8(*PwtCapital(Sim.defs().get(WorkTypes[Columns.back()].def).label()))).x;
		const float Overhang = FMath::Max(0.0f, LastLabel * 0.5f - Pitch * 0.5f) + 4.0f * Scale;
		ImGui::Dummy(ImVec2(GridLeft + GridWidth + Overhang, HeaderHeight));
		Draw->AddText(ImVec2(ContentLeft + GroupWidth + Style.ItemSpacing.x, Top + HeaderHeight - LineHeight), ImGui::GetColorU32(ColonyHud::TextDim()), "Colonist");
		const ImVec2 Mouse = ImGui::GetIO().MousePos;
		for (int32 Column = 0; Column < static_cast<int32>(Columns.size()); ++Column)
		{
			const colony::Def& WorkDef = Sim.defs().get(WorkTypes[Columns[Column]].def);
			const FTCHARToUTF8 Label(*PwtCapital(WorkDef.label()));
			const float TextWidth = ImGui::CalcTextSize(Label.Get()).x;
			// The first column on the lower row, the next on the upper, and so on (as RimWorld lays them).
			const bool bUpper = (Column % 2) == 1;
			const float TextTop = Top + (bUpper ? 0.0f : LineHeight);
			const float X = ColumnCentre(Column);
			const ImVec2 TextMin(X - TextWidth * 0.5f, TextTop);
			const bool bHover = ImGui::IsWindowHovered() && Mouse.x >= TextMin.x && Mouse.x <= TextMin.x + TextWidth && Mouse.y >= TextTop && Mouse.y <= TextTop + LineHeight;
			Draw->AddText(TextMin, ImGui::GetColorU32(bHover ? ColonyHud::Accent() : ColonyHud::TextMain()), Label.Get());
			Draw->AddLine(ImVec2(X, TextTop + LineHeight), ImVec2(X, Top + HeaderHeight), ImGui::GetColorU32(ColonyHud::ButtonBorder()), FMath::Max(1.0f, Scale));
			if (bHover)
			{
				PwtWorkTooltip(Sim, WorkDef, nullptr, nullptr, FString());
			}
		}
	}

	// ---- One row of squares per colonist -------------------------------------------------------------------------------
	const float RowHeight = Cell + Style.ItemSpacing.y;
	const float RowsHeight = RowHeight * static_cast<float>(Rows.Num() + Prisoners.Num());
	const float MaxRows = Viewport->Size.y * 0.5f;
	const bool bScroll = RowsHeight > MaxRows;
	if (bScroll)
	{
		ImGui::BeginChild("##WorkRows", ImVec2(GridLeft + GridWidth + Style.ScrollbarSize, MaxRows), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
		Draw = ImGui::GetWindowDrawList();
	}
	const float RowLeft = ImGui::GetCursorScreenPos().x;
	const auto CellLeft = [&](int32 Column) { return RowLeft + GridLeft + Pitch * static_cast<float>(Column) + (Pitch - Cell) * 0.5f; };
	int32 RowIndex = 0;
	for (const colony::Entity Pawn : Rows)
	{
		const colony::WorkSettings* Settings = Sim.things().registry().try_get<colony::WorkSettings>(Pawn);
		const colony::Colonist* Colonist = Sim.colonistOf(Pawn);
		const FString Group = Colonist ? FString(UTF8_TO_TCHAR(Colonist->workGroup.c_str())) : FString();
		const FString Name = NameOf(Pawn);
		ImGui::PushID(static_cast<int>(entt::to_integral(Pawn)));
		const float RowTop = ImGui::GetCursorScreenPos().y;
		// A faint band on every other row, as a table's.
		if ((RowIndex++ % 2) == 1)
		{
			Draw->AddRectFilled(ImVec2(RowLeft, RowTop - Style.ItemSpacing.y * 0.5f), ImVec2(RowLeft + GridLeft + GridWidth, RowTop + Cell + Style.ItemSpacing.y * 0.5f),
				ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 0.035f)));
		}
		// The work group: blank to start; a click puts the colonist in a group (an old one or a new name).
		if (ColonyHud::Button(Group.IsEmpty() ? FString(TEXT("  +  ##group")) : Group + TEXT("##group"), false, ImVec2(GroupWidth, Cell)))
		{
			ImGui::OpenPopup("##GroupPopup");
			NewGroupName[0] = 0;
		}
		ColonyHud::Tip(TEXT("Put this colonist in a work group (Fighters, Growers, any name). Groups sort and filter this list"));
		if (ImGui::BeginPopup("##GroupPopup"))
		{
			for (const FString& Existing : Groups)
			{
				if (ImGui::Selectable(TCHAR_TO_UTF8(*Existing), Existing == Group) && Hud)
				{
					Hud->SetWorkGroup(Pawn, Existing);
				}
			}
			for (const TCHAR* Suggested : {TEXT("Fighters"), TEXT("Growers"), TEXT("Miners"), TEXT("Builders"), TEXT("Cooks")})
			{
				if (!Groups.Contains(Suggested) && ImGui::Selectable(TCHAR_TO_UTF8(Suggested)) && Hud)
				{
					Hud->SetWorkGroup(Pawn, Suggested);
				}
			}
			ImGui::SetNextItemWidth(180.0f * Scale);
			if (ImGui::InputTextWithHint("##newgroup", "New group, Enter", NewGroupName, sizeof(NewGroupName), ImGuiInputTextFlags_EnterReturnsTrue) && Hud && NewGroupName[0] != 0)
			{
				Hud->SetWorkGroup(Pawn, UTF8_TO_TCHAR(NewGroupName));
				ImGui::CloseCurrentPopup();
			}
			if (!Group.IsEmpty() && ImGui::Selectable("No group") && Hud)
			{
				Hud->SetWorkGroup(Pawn, FString());
			}
			ImGui::EndPopup();
		}
		ImGui::SameLine();
		ImGui::SetCursorScreenPos(ImVec2(RowLeft + GroupWidth + Style.ItemSpacing.x, RowTop + (Cell - LineHeight) * 0.5f));
		PwtText(ColonyHud::TextMain(), Name);
		// Their job title, dimmer (sneed 2026-12-24, job-titles.md).
		ImGui::SameLine(0.0f, 0.0f);
		PwtText(ColonyHud::TextDim(), JobTitleText::After(Sim, Pawn));
		// A click on the name: auto assign this one person.
		ImGui::SetCursorScreenPos(ImVec2(RowLeft + GroupWidth + Style.ItemSpacing.x, RowTop));
		if (ImGui::InvisibleButton("##name", ImVec2(NamesWidth, Cell)))
		{
			ImGui::OpenPopup("##NamePopup");
		}
		if (ImGui::IsItemHovered())
		{
			Draw->AddLine(ImVec2(ImGui::GetItemRectMin().x, RowTop + (Cell + LineHeight) * 0.5f), ImVec2(ImGui::GetItemRectMin().x + ImGui::CalcTextSize(TCHAR_TO_UTF8(*Name)).x,
				RowTop + (Cell + LineHeight) * 0.5f), ImGui::GetColorU32(ColonyHud::Accent()));
		}
		ColonyHud::Tip(TEXT("Click to give this one person the work that suits them best"));
		if (ImGui::BeginPopup("##NamePopup"))
		{
			if (ImGui::Selectable("Auto assign") && Hud)
			{
				Hud->AutoAssignOne(Pawn);
			}
			if (Sim.departments().canUndoAssign() && ImGui::Selectable("Undo the last auto assign") && Hud)
			{
				Hud->UndoAutoAssign();
			}
			ImGui::EndPopup();
		}

		for (int32 Column = 0; Column < static_cast<int32>(Columns.size()); ++Column)
		{
			const int32 Index = Columns[Column];
			const colony::Def& WorkDef = Sim.defs().get(WorkTypes[Index].def);
			const ImVec2 Min(CellLeft(Column), RowTop);
			const ImVec2 Max(Min.x + Cell, Min.y + Cell);
			ImGui::SetCursorScreenPos(Min);
			ImGui::PushID(Index);
			ImGui::InvisibleButton("##cell", ImVec2(Cell, Cell), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
			const bool bHovered = ImGui::IsItemHovered();
			const colony::WorkPriority* Entry = (Settings && Index < static_cast<int32>(Settings->entries.size())) ? &Settings->entries[Index] : nullptr;
			const FPwtSkill Skill = PwtSkillFor(WorkDef, Colonist);
			const float Rounding = 3.0f * Scale;
			if (!Entry || Entry->disabled)
			{
				// Can never do it: an empty sunken square, no number.
				Draw->AddRectFilled(Min, Max, ImGui::GetColorU32(ImVec4(0.0f, 0.0f, 0.0f, 0.45f)), Rounding);
				Draw->AddRect(Min, Max, ImGui::GetColorU32(ImVec4(0.30f, 0.18f, 0.18f, 0.55f)), Rounding);
			}
			else
			{
				// The square is lighter the better the colonist is at the work (RimWorld's box shading); no skill: middling.
				const float Shade = Skill.bHasSkills ? FMath::Clamp(Skill.Average / 20.0f, 0.0f, 1.0f) : 0.35f;
				const ImVec4 Fill(0.07f + 0.20f * Shade, 0.09f + 0.20f * Shade, 0.08f + 0.18f * Shade, 0.95f);
				Draw->AddRectFilled(Min, Max, ImGui::GetColorU32(Fill), Rounding);
				Draw->AddRect(Min, Max, ImGui::GetColorU32(bHovered ? ColonyHud::Accent() : ColonyHud::ButtonBorder()), Rounding, FMath::Max(1.0f, Scale));
				FString Label;
				ImVec4 LabelColor = ColonyHud::TextMain();
				if (bWorkShowSkills)
				{
					if (Skill.bHasSkills)
					{
						Label = FString::Printf(TEXT("%.0f"), Skill.Average);
						LabelColor = PwtSkillColor(Skill.Average);
					}
				}
				else if (Entry->priority > 0)
				{
					Label = FString::FromInt(Entry->priority);
					LabelColor = PwtPriorityText(Entry->priority);
				}
				// The passion: a small flame for interested, a big one for burning, at the square's bottom right.
				if (Skill.Passion != colony::Passion::None)
				{
					const bool bMajor = Skill.Passion == colony::Passion::Major;
					const float Size = Cell * (bMajor ? 0.72f : 0.52f);
					PwtDrawFlame(Draw, ImVec2(Max.x - Size * 0.42f - 1.0f, Max.y - 2.0f * Scale), Size, bMajor);
				}
				if (!Label.IsEmpty())
				{
					const FTCHARToUTF8 Utf8(*Label);
					const ImVec2 Size = ImGui::CalcTextSize(Utf8.Get());
					const ImVec2 At(Min.x + (Cell - Size.x) * 0.5f - (Skill.Passion != colony::Passion::None ? Cell * 0.10f : 0.0f), Min.y + (Cell - Size.y) * 0.5f);
					Draw->AddText(ImVec2(At.x + Scale, At.y + Scale), ImGui::GetColorU32(ImVec4(0.0f, 0.0f, 0.0f, 0.8f)), Utf8.Get());
					Draw->AddText(At, ImGui::GetColorU32(LabelColor), Utf8.Get());
				}
				if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
				{
					CyclePriority(Pawn, Index, true);
				}
				else if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
				{
					CyclePriority(Pawn, Index, false);
				}
			}
			if (bHovered)
			{
				PwtWorkTooltip(Sim, WorkDef, Colonist, Entry, Name);
			}
			ImGui::PopID();
		}
		ImGui::SetCursorScreenPos(ImVec2(RowLeft, RowTop + RowHeight));
		ImGui::Dummy(ImVec2(GridLeft + GridWidth, 0.0f));
		ImGui::PopID();
	}
	if (WorkGroupFilter.IsEmpty())
	{
		for (const colony::Entity Pawn : Prisoners)
		{
			const float RowTop = ImGui::GetCursorScreenPos().y;
			ImGui::SetCursorScreenPos(ImVec2(RowLeft, RowTop + (Cell - LineHeight) * 0.5f));
			PwtText(ColonyHud::Warn(), TEXT("Prisoner"));
			ImGui::SetCursorScreenPos(ImVec2(RowLeft + GroupWidth + Style.ItemSpacing.x, RowTop + (Cell - LineHeight) * 0.5f));
			const colony::ThingView* View = Bridge.GetCurrentSnapshot().find(Pawn);
			PwtText(ColonyHud::TextMain(), View ? (Sim.colonistOf(Pawn) ? NameOf(Pawn) : PwtCapital(Sim.defs().get(View->def).label())) : FString(TEXT("?")));
			ImGui::SetCursorScreenPos(ImVec2(RowLeft + GridLeft, RowTop + (Cell - LineHeight) * 0.5f));
			PwtText(ColonyHud::TextFaint(), TEXT("Prisoners don't work"));
			ImGui::SetCursorScreenPos(ImVec2(RowLeft, RowTop + RowHeight));
			ImGui::Dummy(ImVec2(GridLeft + GridWidth, 0.0f));
		}
	}
	if (bScroll)
	{
		ImGui::EndChild();
		Draw = ImGui::GetWindowDrawList();
	}

	// ---- The work icons under the last row, as big as the squares --------------------------------------------------------
	{
		const float Top = ImGui::GetCursorScreenPos().y + 2.0f * Scale;
		const float Left = ImGui::GetCursorScreenPos().x;
		for (int32 Column = 0; Column < static_cast<int32>(Columns.size()); ++Column)
		{
			const colony::Def& WorkDef = Sim.defs().get(WorkTypes[Columns[Column]].def);
			const ImVec2 Min(Left + GridLeft + Pitch * static_cast<float>(Column) + (Pitch - Cell) * 0.5f, Top);
			ImGui::SetCursorScreenPos(Min);
			ImGui::PushID(Columns[Column]);
			ImGui::InvisibleButton("##icon", ImVec2(Cell, Cell));
			if (UTexture* Icon = HudIcons::Get(PwtIconName(WorkDef), Cell))
			{
				HudIcons::Draw(Draw, Icon, ImVec2(Min.x + Cell * 0.5f, Min.y + Cell * 0.5f), Cell);
			}
			else
			{
				// No picture yet: the first two letters.
				const FTCHARToUTF8 Short(*PwtCapital(WorkDef.label()).Left(2));
				const ImVec2 Size = ImGui::CalcTextSize(Short.Get());
				Draw->AddRect(Min, ImVec2(Min.x + Cell, Min.y + Cell), ImGui::GetColorU32(ColonyHud::ButtonBorder()), 3.0f * Scale);
				Draw->AddText(ImVec2(Min.x + (Cell - Size.x) * 0.5f, Min.y + (Cell - Size.y) * 0.5f), ImGui::GetColorU32(ColonyHud::TextDim()), Short.Get());
			}
			if (ImGui::IsItemHovered())
			{
				PwtWorkTooltip(Sim, WorkDef, nullptr, nullptr, FString());
			}
			ImGui::PopID();
		}
		ImGui::SetCursorScreenPos(ImVec2(Left, Top + Cell));
		ImGui::Dummy(ImVec2(GridLeft + GridWidth, 2.0f * Scale));
	}

	// ---- The flying machines colonists may take to get to work (docs/design/sky-rocks.md "By craft") ----------------------
	bool bFirstCraft = true;
	for (const colony::AircraftView& Craft : Bridge.GetCurrentSnapshot().aircraft)
	{
		if (!Craft.forWork)
		{
			continue;
		}
		if (bFirstCraft)
		{
			ImGui::Separator();
			PwtText(ColonyHud::TextDim(), TEXT("May be flown to work:"));
			bFirstCraft = false;
		}
		ImGui::SameLine();
		ImGui::PushID(static_cast<int>(Craft.id));
		bool bAllowed = Craft.workUse;
		const FString CraftName = FString::Printf(TEXT("%s %u"), *PwtCapital(Sim.defs().get(Craft.def).label()), Craft.id);
		if (ImGui::Checkbox(TCHAR_TO_UTF8(*CraftName), &bAllowed))
		{
			colony::AircraftCommand Command;
			Command.action = colony::AircraftAction::WorkUse;
			Command.id = Craft.id;
			Command.yaw = bAllowed ? 1.0f : 0.0f;
			Bridge.Submit(Command);
		}
		ColonyHud::Tip(TEXT("Ticked: colonists take it by themselves when their work is up on a floating rock, share it, and bring it back. Untick it to keep it for yourself."));
		ImGui::PopID();
	}
	ImGui::End();
}
