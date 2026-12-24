// The Colony tab (docs/design/departments.md, sneed 2026-12-22: a colony of hundreds): one screen that says what is short, who is
// idle and what is stuck, the departments that do the work, and the stock targets. All but the feasts open up once the colony has eight people.

#include "ColonyHudSubsystem.h"

#include "Engine/World.h"

#include <imgui.h>

#include "ColonyHudStyle.h"
#include "HudLayout.h"
#include "ItemIconTile.h"
#include "JobTitleText.h"
#include "OverseerSubsystem.h"
#include "SimPicking.h"
#include "SimSubsystem.h"

#include "ColonySim/Apparel.h"
#include "ColonySim/Areas.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/ColonyReport.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Departments.h"
#include "ColonySim/Drugs.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/StockKeeper.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <string>
#include <vector>

namespace
{
	FString ColonyTabText(const std::string& Text, bool bCapital = false)
	{
		FString Out = UTF8_TO_TCHAR(Text.c_str());
		if (bCapital && Out.Len() > 0)
		{
			Out[0] = FChar::ToUpper(Out[0]);
		}
		return Out;
	}

	FString ColonyTabPerson(const colony::Sim& Sim, colony::Entity Pawn)
	{
		const colony::Colonist* Person = Pawn != colony::kNoEntity ? Sim.colonistOf(Pawn) : nullptr;
		if (!Person)
		{
			return TEXT("nobody");
		}
		return ColonyTabText((Person->nickName.empty() ? Person->firstName : Person->nickName) + " " + Person->lastName);
	}

	int32 ColonyTabSkill(const colony::Colonist& Person, const std::string& Skill)
	{
		const colony::SkillRecord* Record = Person.skill(Skill);
		return Record && !Record->disabled ? Record->level : 0;
	}

	colony::DepartmentCommand ColonyTabOrder(colony::DepartmentAction Action, uint32 Id = 0, int32 Value = 0, int32 Value2 = 0, const std::string& Text = std::string(),
		colony::Entity Pawn = colony::kNoEntity)
	{
		colony::DepartmentCommand Command;
		Command.action = Action;
		Command.id = Id;
		Command.pawn = Pawn;
		Command.text = Text;
		Command.value = Value;
		Command.value2 = Value2;
		return Command;
	}

	void ColonyTabHeader(const TCHAR* Label, const TCHAR* Tip)
	{
		ImGui::TableNextColumn();
		ColonyHud::TextColored(ColonyHud::TextDim(), Label);
		ColonyHud::Tip(Tip);
	}

	/** Working, off, idle and out of action as one bar. */
	void ColonyTabPeopleBar(const colony::DepartmentReport& Row, float Width, float Scale)
	{
		const ImVec2 At = ImGui::GetCursorScreenPos();
		const float Height = ImGui::GetTextLineHeight() * 0.62f;
		const float Top = At.y + (ImGui::GetTextLineHeight() - Height) * 0.5f;
		ImDrawList* Draw = ImGui::GetWindowDrawList();
		Draw->AddRectFilled(ImVec2(At.x, Top), ImVec2(At.x + Width, Top + Height), ImGui::GetColorU32(ColonyHud::FieldBg()), 2.0f * Scale);
		const struct
		{
			int32 Count;
			ImVec4 Color;
		} Parts[] = {
			{Row.working, ColonyHud::Good()},
			{Row.off, ImVec4(0.33f, 0.45f, 0.52f, 1.0f)},
			{Row.idle, ColonyHud::Ember()},
			{Row.unable, ColonyHud::Bad()},
		};
		float X = At.x;
		for (const auto& Part : Parts)
		{
			const float Wide = Row.people > 0 ? Width * static_cast<float>(Part.Count) / static_cast<float>(Row.people) : 0.0f;
			if (Wide > 0.0f)
			{
				Draw->AddRectFilled(ImVec2(X, Top), ImVec2(X + Wide, Top + Height), ImGui::GetColorU32(Part.Color));
			}
			X += Wide;
		}
		ImGui::Dummy(ImVec2(Width, ImGui::GetTextLineHeight()));
		ColonyHud::Tip(FString::Printf(TEXT("%d working, %d asleep, eating or free, %d with nothing to do, %d ill, fighting or away"), Row.working, Row.off, Row.idle, Row.unable));
	}

	const TCHAR* ColonyTabStockWords(colony::StockState State)
	{
		switch (State)
		{
			case colony::StockState::Met: return TEXT("Enough");
			case colony::StockState::Working: return TEXT("Being made or gathered");
			case colony::StockState::Paused: return TEXT("Paused");
			case colony::StockState::NoBench: return TEXT("Needs a");
			case colony::StockState::NoIngredient: return TEXT("Out of");
			case colony::StockState::NobodyWorks: return TEXT("Nobody can do that work");
			case colony::StockState::Farmed: return TEXT("Plant");
			case colony::StockState::NoSource: return TEXT("None near the base");
			default: return TEXT("");
		}
	}

	ImVec4 ColonyTabHourColor(colony::ScheduleKind Kind)
	{
		switch (Kind)
		{
			case colony::ScheduleKind::Work: return ImVec4(0.25f, 0.55f, 0.30f, 1.0f);
			case colony::ScheduleKind::Joy: return ImVec4(0.75f, 0.62f, 0.15f, 1.0f);
			case colony::ScheduleKind::Sleep: return ImVec4(0.22f, 0.33f, 0.62f, 1.0f);
			default: return ImVec4(0.38f, 0.38f, 0.40f, 1.0f);
		}
	}

	const TCHAR* ColonyTabHourWords(colony::ScheduleKind Kind)
	{
		switch (Kind)
		{
			case colony::ScheduleKind::Work: return TEXT("work");
			case colony::ScheduleKind::Joy: return TEXT("recreation");
			case colony::ScheduleKind::Sleep: return TEXT("sleep");
			default: return TEXT("anything");
		}
	}

	/** Looks at a cell of the map. */
	void ColonyTabGoTo(UWorld* World, const colony::CellPos& Cell)
	{
		if (UOverseerSubsystem* Overseer = World ? World->GetSubsystem<UOverseerSubsystem>() : nullptr)
		{
			FSimPick Pick;
			Pick.Kind = ESimPickKind::Cell;
			Pick.Cell = Cell;
			Overseer->Select(Pick);
			Overseer->FocusOnSelection();
		}
	}
}

void UColonyHudSubsystem::DrawColonyTab(USimSubsystem& Bridge, float Scale)
{
	const colony::Sim& Sim = *Bridge.GetSim();
	const colony::DepartmentSystem& Departments = Sim.departments();
	// A handful of people need no departments: until the eighth, only the feasts are here.
	if (!Departments.unlocked())
	{
		PlaceTabWindow(Scale, 1040.0f * Scale, 0.8f);
		ColonyHud::HoldWidth("##HudColony", Scale);
		if (ImGui::Begin("##HudColony", nullptr, ColonyHud::BoxFlags()))
		{
			++Stats.TabWindowFrames;
			ColonyHud::Title(TEXT("Colony"));
			ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Departments, stock targets and auto assign open here once there are eight of you."));
			ImGui::Separator();
			DrawFeastsPage(Sim, Scale);
		}
		ImGui::End();
		return;
	}
	// The report walks the whole colony, so it is made once a second, and at once after an order.
	const double Now = ImGui::GetTime();
	if (!ColonyReportNow.IsValid() || Now - ColonyReportAt > 1.0 || ColonyReportGeneration != ContentGeneration)
	{
		ColonyReportNow = MakeShared<colony::ColonyReport>(colony::colonyReport(const_cast<colony::Sim&>(Sim)));  // it asks the job system to look for work, and changes nothing
		ColonyReportAt = Now;
		ColonyReportGeneration = ContentGeneration;
	}
	const colony::ColonyReport& Report = *ColonyReportNow;
	const colony::Department* Picked = Departments.find(DepartmentPicked);
	if (ColonyPage == 1 && !Picked)
	{
		ColonyPage = 0;
	}

	PlaceTabWindow(Scale, 1240.0f * Scale, 0.8f);
	ColonyHud::HoldWidth("##HudColony", Scale);
	if (ImGui::Begin("##HudColony", nullptr, ColonyHud::BoxFlags()))
	{
		++Stats.TabWindowFrames;
		ColonyHud::Title(TEXT("Colony"));
		ImGui::SameLine(0.0f, 24.0f * Scale);
		if (ColonyHud::Button(TEXT("Overview"), ColonyPage == 0))
		{
			ColonyPage = 0;
		}
		ImGui::SameLine();
		if (ColonyHud::Button(TEXT("Stock targets"), ColonyPage == 2))
		{
			ColonyPage = 2;
		}
		ColonyHud::Tip(TEXT("How much of each thing the colony should have. It is made, felled, picked or mined until there is enough"));
		ImGui::SameLine();
		if (ColonyHud::Button(TEXT("Auto assign"), ColonyPage == 3))
		{
			ColonyPage = 3;
		}
		ColonyHud::Tip(TEXT("Gives people the work they are best at, fills gaps such as no cook, and keeps the roles even or in your own ratios"));
		ImGui::SameLine();
		if (ColonyHud::Button(TEXT("Feasts"), ColonyPage == 4))
		{
			ColonyPage = 4;
		}
		ColonyHud::Tip(TEXT("Feasts, weddings, harvest suppers and holidays"));
		if (ColonyPage == 1 && Picked)
		{
			ImGui::SameLine();
			ColonyHud::Button(ColonyTabText(Picked->name) + TEXT("##open"), true);
		}
		ColonyHud::TextColored(ColonyHud::TextDim(), FString::Printf(TEXT("%d people: %d working, %d asleep, eating or free, %d with nothing to do, %d out of action. Food for %.1f days."),
			Report.people, Report.working, Report.off, Report.idle, Report.unable, Report.foodDays));
		ImGui::Separator();
		if (ColonyPage == 1 && Picked)
		{
			DrawDepartmentPage(Sim, *Picked, Scale);
		}
		else if (ColonyPage == 2)
		{
			DrawStockPage(Sim, Scale);
		}
		else if (ColonyPage == 3)
		{
			DrawAutoAssign(Sim, Scale);
		}
		else if (ColonyPage == 4)
		{
			DrawFeastsPage(Sim, Scale);
		}
		else
		{
			DrawColonyOverview(Sim, Report, Scale);
		}
	}
	ImGui::End();
}

void UColonyHudSubsystem::SubmitColony(const colony::DepartmentCommand& Command)
{
	Submit(Command);
	AssignPlanAt = -10.0;
	ColonyReportAt = ImGui::GetTime() - 0.8;  // the page shows what it changed shortly after
}

void UColonyHudSubsystem::DrawColonyOverview(const colony::Sim& Sim, const colony::ColonyReport& Report, float Scale)
{
	const colony::DepartmentSystem& Departments = Sim.departments();
	if (Departments.departments().empty())
	{
		ColonyHud::Heading(TEXT("Departments"));
		ColonyHud::Text(TEXT("The colony is big enough to run by departments: groups with one set of work, hours, area and clothes. "
			"Everyone gets a place by what they are good at, new people are placed by themselves, and somebody is in charge of each."));
		if (ColonyHud::Button(TEXT("Set up departments")))
		{
			SubmitColony(ColonyTabOrder(colony::DepartmentAction::SetUp));
		}
		ColonyHud::Tip(TEXT("Makes the departments a colony of this size needs. You can change all of it afterwards, or delete them again"));
		ImGui::Separator();
	}

	// What is short, idle or stuck.
	ColonyHud::Heading(TEXT("Short, idle or stuck"));
	if (Report.issues.empty())
	{
		ColonyHud::TextColored(ColonyHud::Good(), TEXT("Nothing. Everyone has work and there is enough of everything."));
	}
	const float IssuesHeight = FMath::Min(static_cast<float>(Report.issues.size()), 6.0f) * (ImGui::GetFrameHeightWithSpacing() + 2.0f * Scale) + 4.0f * Scale;
	if (!Report.issues.empty() && ImGui::BeginTable("##ColonyIssues", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY, ImVec2(0.0f, IssuesHeight)))
	{
		ImGui::TableSetupColumn("##kind", ImGuiTableColumnFlags_WidthFixed, 70.0f * Scale);
		ImGui::TableSetupColumn("##what", ImGuiTableColumnFlags_WidthStretch);
		ImGui::TableSetupColumn("##do", ImGuiTableColumnFlags_WidthFixed, 250.0f * Scale);
		int32 Index = 0;
		for (const colony::ColonyIssue& Issue : Report.issues)
		{
			ImGui::PushID(Index++);
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::AlignTextToFramePadding();
			const bool bBad = Issue.weight >= 3;
			ColonyHud::TextColored(bBad ? ColonyHud::Bad() : Issue.weight == 2 ? ColonyHud::Ember() : ColonyHud::TextDim(),
				Issue.kind == colony::ColonyIssue::Kind::Short ? TEXT("Short") : Issue.kind == colony::ColonyIssue::Kind::Idle ? TEXT("Idle") : TEXT("Stuck"));
			ImGui::TableNextColumn();
			ImGui::AlignTextToFramePadding();
			ColonyHud::Text(ColonyTabText(Issue.text, true) + TEXT("."));
			if (!Issue.advice.empty())
			{
				ImGui::SameLine();
				ColonyHud::TextColored(ColonyHud::TextDim(), ColonyTabText(Issue.advice));
			}
			ImGui::TableNextColumn();
			if (Issue.hasPlace)
			{
				if (ColonyHud::Button(TEXT("Show")))
				{
					ColonyTabGoTo(GetWorld(), Issue.place);
				}
				ColonyHud::Tip(TEXT("Go to it on the map"));
				ImGui::SameLine();
			}
			if (!Issue.fixLabel.empty() && ColonyHud::Button(ColonyTabText(Issue.fixLabel)))
			{
				SubmitColony(Issue.fix);
			}
			ImGui::PopID();
		}
		ImGui::EndTable();
	}

	if (!Departments.departments().empty())
	{
		ColonyHud::Heading(TEXT("Departments"));
		const float RowsHeight = (static_cast<float>(FMath::Min<int32>(static_cast<int32>(Departments.departments().size()), 12)) + 1.0f) * (ImGui::GetTextLineHeight() + 2.0f * ImGui::GetStyle().CellPadding.y) + 8.0f * Scale;
		if (ImGui::BeginTable("##ColonyDepartments", 8, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_ScrollY, ImVec2(0.0f, RowsHeight)))
		{
			ImGui::TableSetupScrollFreeze(0, 1);
			ImGui::TableNextRow();
			ColonyTabHeader(TEXT("Department"), TEXT("Click to see and change its orders"));
			ColonyTabHeader(TEXT("People"), TEXT("How many are in it, and how many its share of the colony comes to"));
			ColonyTabHeader(TEXT("Now"), TEXT("Green: working. Blue: asleep, eating or free. Orange: nothing to do. Red: ill, fighting or away"));
			ColonyTabHeader(TEXT("Idle today"), TEXT("How much of the last day's working hours there was nothing to do"));
			ColonyTabHeader(TEXT("Waiting"), TEXT("Jobs of its own kind of work waiting for somebody"));
			ColonyTabHeader(TEXT("In charge"), TEXT("A good head makes everyone in the department work faster and looks after its stock targets more often"));
			ColonyTabHeader(TEXT("Shifts"), TEXT("How many shifts share out the day and night"));
			ColonyTabHeader(TEXT("Who joins"), TEXT("How new people find their way into it"));
			for (size_t Index = 0; Index < Departments.departments().size() && Index < Report.departments.size(); ++Index)
			{
				const colony::Department& Department = Departments.departments()[Index];
				const colony::DepartmentReport& Row = Report.departments[Index];
				if (Row.id != Department.id)
				{
					continue;  // one was just made or taken away: the next report has it right
				}
				ImGui::PushID(static_cast<int32>(Department.id));
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				if (ImGui::Selectable(Department.name.c_str(), false, ImGuiSelectableFlags_None, ImVec2(150.0f * Scale, 0.0f)))
				{
					DepartmentPicked = Department.id;
					ColonyPage = 1;
				}
				ImGui::TableNextColumn();
				const bool bShort = Row.target > 0 && Row.people < Row.target;
				ColonyHud::TextColored(bShort ? ColonyHud::Ember() : ColonyHud::TextMain(),
					Row.target > 0 ? FString::Printf(TEXT("%d of %d"), Row.people, Row.target) : FString::Printf(TEXT("%d"), Row.people));
				ImGui::TableNextColumn();
				ColonyTabPeopleBar(Row, 170.0f * Scale, Scale);
				ImGui::TableNextColumn();
				ColonyHud::TextColored(Row.idleShare >= 0.3f ? ColonyHud::Ember() : ColonyHud::TextMain(), FString::Printf(TEXT("%.0f%%"), Row.idleShare * 100.0f));
				ImGui::TableNextColumn();
				ColonyHud::Text(FString::Printf(TEXT("%d"), Row.waiting));
				ImGui::TableNextColumn();
				ColonyHud::Text(ColonyTabPerson(Sim, Department.head));
				if (Department.lead > 0.0f)
				{
					ImGui::SameLine();
					ColonyHud::TextColored(ColonyHud::Good(), FString::Printf(TEXT("+%.0f%%"), Department.lead * 100.0f));
				}
				ImGui::TableNextColumn();
				ColonyHud::Text(FString::Printf(TEXT("%d"), Department.shifts));
				ImGui::TableNextColumn();
				ColonyHud::TextColored(ColonyHud::TextDim(), !Department.joins ? FString(TEXT("Only by hand"))
					: Department.skill.empty() ? FString(TEXT("Anyone"))
					: Department.minLevel > 0 ? FString::Printf(TEXT("%s %d or more"), *ColonyTabText(Department.skill), Department.minLevel)
					: FString::Printf(TEXT("Best at %s"), *ColonyTabText(Department.skill)));
				ImGui::PopID();
			}
			ImGui::EndTable();
		}
		if (ColonyHud::Button(TEXT("Even out")))
		{
			SubmitColony(ColonyTabOrder(colony::DepartmentAction::EvenOut));
		}
		ColonyHud::Tip(TEXT("Moves people from departments with too many to ones with too few, the best suited first. People you placed yourself stay"));
		ImGui::SameLine();
		if (ColonyHud::Button(TEXT("Suggest more")))
		{
			SubmitColony(ColonyTabOrder(colony::DepartmentAction::SetUp));
		}
		ColonyHud::Tip(TEXT("Adds the departments a colony of this size usually has, and gives everyone without one a place"));
		ImGui::SameLine();
		bool bPlacing = Departments.placing();
		if (ImGui::Checkbox("New people are given a place by themselves", &bPlacing))
		{
			SubmitColony(ColonyTabOrder(colony::DepartmentAction::Placing, 0, bPlacing ? 1 : 0));
		}
	}
	ImGui::SetNextItemWidth(270.0f * Scale);
	const bool bEnter = ImGui::InputTextWithHint("##newdepartment", "New department's name", NewDepartment, sizeof(NewDepartment), ImGuiInputTextFlags_EnterReturnsTrue);
	ImGui::SameLine();
	if ((ColonyHud::Button(TEXT("Add")) || bEnter) && NewDepartment[0] != '\0')
	{
		SubmitColony(ColonyTabOrder(colony::DepartmentAction::Create, 0, 0, 0, NewDepartment));
		NewDepartment[0] = '\0';
	}
	if (Report.noDepartment > 0 && !Departments.departments().empty())
	{
		ImGui::SameLine();
		ColonyHud::TextColored(ColonyHud::TextDim(), FString::Printf(TEXT("%d people are in no department."), Report.noDepartment));
	}
}

void UColonyHudSubsystem::DrawDepartmentPage(const colony::Sim& Sim, const colony::Department& Department, float Scale)
{
	using colony::DepartmentAction;
	const colony::DepartmentSystem& Departments = Sim.departments();
	const colony::DefDatabase& Defs = Sim.defs();
	const uint32 Id = Department.id;
	const float Combo = 210.0f * Scale;
	ImGui::PushID(static_cast<int32>(Id));

	// Its work: click a priority up, right click down, as in the Work tab.
	ColonyHud::Heading(TEXT("Work"));
	const std::vector<colony::JobSystem::WorkType>& Types = Sim.jobs().workTypes();
	const float CellWide = 178.0f * Scale;
	const int32 PerRow = FMath::Max(1, static_cast<int32>(ImGui::GetContentRegionAvail().x / (CellWide + ImGui::GetStyle().ItemSpacing.x)));
	int32 Drawn = 0;
	for (const colony::JobSystem::WorkType& Type : Types)
	{
		if (Type.givers.empty())
		{
			continue;
		}
		int32 Priority = 0;
		for (const colony::DepartmentWork& Work : Department.work)
		{
			Priority = Work.workType == Type.defName ? Work.priority : Priority;
		}
		if (Drawn % PerRow != 0)
		{
			ImGui::SameLine();
		}
		++Drawn;
		const FString Label = ColonyTabText(Defs.get(Type.def).label(), true);
		const FString Shown = Priority > 0 ? FString::Printf(TEXT("%s  %d"), *Label, Priority) : Label;
		if (ColonyHud::Button(Shown + TEXT("##") + ColonyTabText(Type.defName), Priority > 0, ImVec2(CellWide, 0.0f)))
		{
			SubmitColony(ColonyTabOrder(DepartmentAction::Work, Id, Priority == 0 ? 1 : Priority == 4 ? 0 : Priority + 1, 0, Type.defName));
		}
		if (ImGui::IsItemClicked(ImGuiMouseButton_Right) && Priority > 0)
		{
			SubmitColony(ColonyTabOrder(DepartmentAction::Work, Id, 0, 0, Type.defName));
		}
		ColonyHud::Tip(TEXT("Click: first, second, third, fourth, off. Right click: off. Work no department does is done by everyone"));
	}
	bool bHelps = Department.helps;
	if (ImGui::Checkbox("Hauls and cleans when its own work is done", &bHelps))
	{
		SubmitColony(ColonyTabOrder(DepartmentAction::Helps, Id, bHelps ? 1 : 0));
	}

	// Its day.
	ColonyHud::Heading(TEXT("Hours"));
	const float HourWide = FMath::Min(34.0f * Scale, (ImGui::GetContentRegionAvail().x - 23.0f * 2.0f * Scale) / 24.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2.0f * Scale, ImGui::GetStyle().ItemSpacing.y));
	for (int32 Hour = 0; Hour < 24; ++Hour)
	{
		const colony::ScheduleKind Kind = Department.hours[static_cast<size_t>(Hour)];
		if (Hour > 0)
		{
			ImGui::SameLine();
		}
		ImGui::PushID(Hour);
		ImGui::PushStyleColor(ImGuiCol_Button, ColonyTabHourColor(Kind));
		if (ColonyHud::Button(FString::Printf(TEXT("%d"), Hour), false, ImVec2(HourWide, 0.0f)))
		{
			SubmitColony(ColonyTabOrder(DepartmentAction::Hour, Id, Hour, (static_cast<int32>(Kind) + 1) % 4));
		}
		ImGui::PopStyleColor();
		ColonyHud::Tip(FString::Printf(TEXT("%d:00 %s. Click to change it. Grey: anything, green: work, yellow: recreation, blue: sleep"), Hour, ColonyTabHourWords(Kind)));
		ImGui::PopID();
	}
	ImGui::PopStyleVar();
	ImGui::AlignTextToFramePadding();
	ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Shifts"));
	for (int32 Shifts = 1; Shifts <= Departments.numbers().maxShifts; ++Shifts)
	{
		ImGui::SameLine();
		if (ColonyHud::Button(FString::Printf(TEXT("%d##shifts"), Shifts), Department.shifts == Shifts))
		{
			SubmitColony(ColonyTabOrder(DepartmentAction::Shifts, Id, Shifts));
		}
		ColonyHud::Tip(TEXT("With two or three shifts the hours above are the first shift's, and the others start 12 or 8 hours apart"));
	}

	// Its orders, in two columns.
	if (ImGui::BeginTable("##DepartmentOrders", 4, ImGuiTableFlags_SizingFixedFit))
	{
		const auto Cell = [&](const TCHAR* Label, const TCHAR* Tip)
		{
			ImGui::TableNextColumn();
			ImGui::AlignTextToFramePadding();
			ColonyHud::TextColored(ColonyHud::TextDim(), Label);
			ColonyHud::Tip(Tip);
			ImGui::TableNextColumn();
			ImGui::SetNextItemWidth(Combo);
		};
		Cell(TEXT("Area"), TEXT("Where they may go"));
		FString AreaName = Department.area == colony::kHomeArea ? TEXT("Home") : TEXT("Unrestricted");
		for (const colony::Area& Area : Sim.areas().areas())
		{
			AreaName = Area.id == Department.area ? ColonyTabText(Area.name) : AreaName;
		}
		if (ImGui::BeginCombo("##area", TCHAR_TO_UTF8(*AreaName)))
		{
			if (ImGui::Selectable("Unrestricted", Department.area == colony::kNoArea))
			{
				SubmitColony(ColonyTabOrder(DepartmentAction::Area, Id, 0));
			}
			if (ImGui::Selectable("Home", Department.area == colony::kHomeArea))
			{
				SubmitColony(ColonyTabOrder(DepartmentAction::Area, Id, -1));
			}
			for (const colony::Area& Area : Sim.areas().areas())
			{
				ImGui::PushID(static_cast<int32>(Area.id));
				if (ImGui::Selectable(Area.name.c_str(), Area.id == Department.area))
				{
					SubmitColony(ColonyTabOrder(DepartmentAction::Area, Id, static_cast<int32>(Area.id)));
				}
				ImGui::PopID();
			}
			ImGui::EndCombo();
		}
		Cell(TEXT("In charge"), TEXT("Social skill and skill at the department's work make a good head. Leading takes some of its own working time"));
		if (ImGui::BeginCombo("##head", TCHAR_TO_UTF8(*ColonyTabPerson(Sim, Department.head))))
		{
			if (ImGui::Selectable("The best one, picked by itself", !Department.headChosen))
			{
				SubmitColony(ColonyTabOrder(DepartmentAction::Head, Id));
			}
			for (const colony::Entity Pawn : Departments.membersOf(Id))
			{
				const colony::Colonist* Person = Sim.colonistOf(Pawn);
				if (!Person)
				{
					continue;
				}
				ImGui::PushID(static_cast<int32>(entt::to_integral(Pawn)));
				const FString Row = FString::Printf(TEXT("%s (Social %d%s)"), *ColonyTabPerson(Sim, Pawn), ColonyTabSkill(*Person, "Social"),
					*(Department.skill.empty() ? FString() : FString::Printf(TEXT(", %s %d"), *ColonyTabText(Department.skill), ColonyTabSkill(*Person, Department.skill))));
				if (ImGui::Selectable(TCHAR_TO_UTF8(*Row), Pawn == Department.head))
				{
					SubmitColony(ColonyTabOrder(DepartmentAction::Head, Id, 0, 0, std::string(), Pawn));
				}
				ImGui::PopID();
			}
			ImGui::EndCombo();
		}
		Cell(TEXT("Outfit"), TEXT("What they wear"));
		const colony::OutfitPolicy* Outfit = Department.outfit != 0 ? Sim.apparel().outfit(Department.outfit) : nullptr;
		if (ImGui::BeginCombo("##outfit", Outfit ? Outfit->name.c_str() : "Each their own"))
		{
			if (ImGui::Selectable("Each their own", !Outfit))
			{
				SubmitColony(ColonyTabOrder(DepartmentAction::Outfit, Id, 0));
			}
			for (const colony::OutfitPolicy& One : Sim.apparel().outfits())
			{
				ImGui::PushID(static_cast<int32>(One.id));
				if (ImGui::Selectable(One.name.c_str(), One.id == Department.outfit))
				{
					SubmitColony(ColonyTabOrder(DepartmentAction::Outfit, Id, static_cast<int32>(One.id)));
				}
				ImGui::PopID();
			}
			ImGui::EndCombo();
		}
		Cell(TEXT("Who joins"), TEXT("New people are placed where they fit best and are needed most"));
		const FString Rule = !Department.joins ? FString(TEXT("Nobody by themselves")) : Department.skill.empty() ? FString(TEXT("Anyone")) : ColonyTabText(Department.skill);
		if (ImGui::BeginCombo("##rule", TCHAR_TO_UTF8(*Rule)))
		{
			if (ImGui::Selectable("Nobody by themselves", !Department.joins))
			{
				SubmitColony(ColonyTabOrder(DepartmentAction::Rule, Id, Department.minLevel, 0, Department.skill));
			}
			if (ImGui::Selectable("Anyone", Department.joins && Department.skill.empty()))
			{
				SubmitColony(ColonyTabOrder(DepartmentAction::Rule, Id, 0, 1));
			}
			for (const colony::DefId Skill : Defs.idsOfKind("Skills"))
			{
				const std::string& Name = Defs.get(Skill).defName();
				if (ImGui::Selectable(Name.c_str(), Department.joins && Department.skill == Name))
				{
					SubmitColony(ColonyTabOrder(DepartmentAction::Rule, Id, Department.minLevel, 1, Name));
				}
			}
			ImGui::EndCombo();
		}
		Cell(TEXT("Drugs"), TEXT("Which drugs they take by themselves"));
		const colony::Def* Policy = Department.drugPolicy.empty() ? nullptr : Defs.find("DrugPolicies", Department.drugPolicy);
		if (ImGui::BeginCombo("##drugs", Policy ? TCHAR_TO_UTF8(*ColonyTabText(Policy->label(), true)) : "Each their own"))
		{
			if (ImGui::Selectable("Each their own", !Policy))
			{
				SubmitColony(ColonyTabOrder(DepartmentAction::Drugs, Id));
			}
			for (const colony::DefId One : Defs.idsOfKind("DrugPolicies"))
			{
				const colony::Def& Def = Defs.get(One);
				if (ImGui::Selectable(TCHAR_TO_UTF8(*ColonyTabText(Def.label(), true)), Def.defName() == Department.drugPolicy))
				{
					SubmitColony(ColonyTabOrder(DepartmentAction::Drugs, Id, 0, 0, Def.defName()));
				}
			}
			ImGui::EndCombo();
		}
		if (Department.joins)
		{
			Cell(TEXT("Share"), TEXT("How big a part of the colony this department should be, next to the others' shares. It grows as the colony grows"));
			int32 Share = Department.share;
			if (ImGui::InputInt("##share", &Share, 1, 5) && Share != Department.share)
			{
				SubmitColony(ColonyTabOrder(DepartmentAction::Share, Id, FMath::Clamp(Share, 0, 99)));
			}
			if (!Department.skill.empty())
			{
				Cell(TEXT("Lowest level"), TEXT("How good somebody must be to be put here by the rule"));
				int32 Level = Department.minLevel;
				if (ImGui::InputInt("##level", &Level, 1, 5) && Level != Department.minLevel)
				{
					SubmitColony(ColonyTabOrder(DepartmentAction::Rule, Id, FMath::Clamp(Level, 0, 20), 1, Department.skill));
				}
			}
		}
		ImGui::EndTable();
	}

	// Its people.
	const std::vector<colony::Entity> Members = Departments.membersOf(Id);
	ColonyHud::Heading(FString::Printf(TEXT("People (%d)"), static_cast<int32>(Members.size())));
	const float PeopleHeight = (FMath::Min(static_cast<float>(Members.size()), 7.0f) + 1.0f) * ImGui::GetFrameHeightWithSpacing() + 6.0f * Scale;
	if (!Members.empty() && ImGui::BeginTable("##DepartmentPeople", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_ScrollY, ImVec2(0.0f, PeopleHeight)))
	{
		ImGui::TableSetupScrollFreeze(0, 1);
		ImGui::TableNextRow();
		ColonyTabHeader(TEXT("Name"), TEXT("Click to go there"));
		ColonyTabHeader(TEXT("Skill"), TEXT("Their level at what the department asks for"));
		ColonyTabHeader(TEXT("Shift"), TEXT("Click for the next shift"));
		ColonyTabHeader(TEXT("Own settings"), TEXT("What you set for this one person by hand. The department leaves that alone"));
		ColonyTabHeader(TEXT("Move to"), TEXT("Another department"));
		for (const colony::Entity Pawn : Members)
		{
			const colony::Colonist* Person = Sim.colonistOf(Pawn);
			const colony::DepartmentMember* Member = Sim.things().registry().try_get<colony::DepartmentMember>(Pawn);
			if (!Person || !Member)
			{
				continue;
			}
			ImGui::PushID(static_cast<int32>(entt::to_integral(Pawn)));
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			if (ImGui::Selectable(TCHAR_TO_UTF8(*(ColonyTabPerson(Sim, Pawn) + JobTitleText::After(Sim, Pawn))), false, ImGuiSelectableFlags_None, ImVec2(300.0f * Scale, 0.0f)))
			{
				if (const colony::Position* At = Sim.things().registry().try_get<colony::Position>(Pawn))
				{
					ColonyTabGoTo(GetWorld(), colony::cellOf(*At));
				}
			}
			ImGui::TableNextColumn();
			ColonyHud::Text(Department.skill.empty() ? FString(TEXT("-")) : FString::Printf(TEXT("%s %d"), *ColonyTabText(Department.skill), ColonyTabSkill(*Person, Department.skill)));
			ImGui::TableNextColumn();
			if (Department.shifts > 1 && ColonyHud::Button(FString::Printf(TEXT("%d##shift"), Member->shift + 1)))
			{
				SubmitColony(ColonyTabOrder(DepartmentAction::Shift, 0, (Member->shift + 1) % Department.shifts, 0, std::string(), Pawn));
			}
			ImGui::TableNextColumn();
			const struct
			{
				uint8 Bit;
				const TCHAR* Word;
			} Owns[] = {{colony::kOwnWork, TEXT("work")}, {colony::kOwnHours, TEXT("hours")}, {colony::kOwnArea, TEXT("area")}, {colony::kOwnOutfit, TEXT("outfit")}, {colony::kOwnDrugs, TEXT("drugs")}};
			FString Own;
			for (const auto& One : Owns)
			{
				if (Member->own & One.Bit)
				{
					Own += (Own.IsEmpty() ? TEXT("") : TEXT(", ")) + FString(One.Word);
				}
			}
			if (Own.IsEmpty())
			{
				ColonyHud::TextColored(ColonyHud::TextFaint(), TEXT("none"));
			}
			else
			{
				ColonyHud::TextColored(ColonyHud::Ember(), Own);
				ImGui::SameLine();
				if (ColonyHud::Button(TEXT("Match")))
				{
					SubmitColony(ColonyTabOrder(DepartmentAction::Match, 0, 0, 0, std::string(), Pawn));
				}
				ColonyHud::Tip(TEXT("Follow the department in everything again"));
			}
			ImGui::TableNextColumn();
			ImGui::SetNextItemWidth(170.0f * Scale);
			if (ImGui::BeginCombo("##move", Department.name.c_str()))
			{
				for (const colony::Department& Other : Departments.departments())
				{
					if (ImGui::Selectable(Other.name.c_str(), Other.id == Id) && Other.id != Id)
					{
						SubmitColony(ColonyTabOrder(DepartmentAction::Join, Other.id, 0, 0, std::string(), Pawn));
					}
				}
				if (ImGui::Selectable("None"))
				{
					SubmitColony(ColonyTabOrder(DepartmentAction::Join, 0, 0, 0, std::string(), Pawn));
				}
				ImGui::EndCombo();
			}
			ImGui::PopID();
		}
		ImGui::EndTable();
	}
	if (ColonyHud::Button(TEXT("Delete department")))
	{
		SubmitColony(ColonyTabOrder(DepartmentAction::Delete, Id));
	}
	ColonyHud::Tip(TEXT("Its people keep the work and hours they have now, and are free to be placed elsewhere"));
	ImGui::PopID();
}

void UColonyHudSubsystem::DrawStockPage(const colony::Sim& Sim, float Scale)
{
	using colony::DepartmentAction;
	const colony::StockKeeper& Stock = Sim.stock();
	const colony::DefDatabase& Defs = Sim.defs();
	const float IconSize = ImGui::GetFrameHeight();
	if (Stock.orders().empty())
	{
		ColonyHud::Text(TEXT("Say how much of something the colony should have. Benches that can make it get bills for it, and trees, wild plants "
			"and ore near the base are marked, until there is enough."));
	}
	const float RowsHeight = (FMath::Min(static_cast<float>(Stock.orders().size()), 12.0f) + 1.0f) * (ImGui::GetFrameHeightWithSpacing() + 2.0f * Scale) + 6.0f * Scale;
	if (!Stock.orders().empty() && ImGui::BeginTable("##ColonyStock", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_ScrollY, ImVec2(0.0f, RowsHeight)))
	{
		ImGui::TableSetupScrollFreeze(0, 1);
		ImGui::TableNextRow();
		ColonyTabHeader(TEXT("Item"), TEXT("What to keep in stock"));
		ColonyTabHeader(TEXT("There is"), TEXT("On the map now, against what is wanted"));
		ColonyTabHeader(TEXT("Keep"), TEXT("How many to have"));
		ColonyTabHeader(TEXT("For every 10 people"), TEXT("The amount grows with the colony"));
		ColonyTabHeader(TEXT("How it goes"), TEXT("A department with a good head looks at its stock more often"));
		ColonyTabHeader(TEXT(""), TEXT(""));
		const std::vector<colony::StockOrder> Orders = Stock.orders();  // a copy: Remove takes one out at once while the game is paused
		for (const colony::StockOrder& Order : Orders)
		{
			ImGui::PushID(static_cast<int32>(Order.id));
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			const FString Item = ColonyTabText(Defs.get(Order.item).label(), true);
			ItemIconTile::Inline(GetWorld(), Order.item, Item, IconSize);
			ImGui::SameLine();
			ImGui::AlignTextToFramePadding();
			ColonyHud::Text(Item);
			ImGui::TableNextColumn();
			const int32 Have = Stock.stock(Order);
			const int32 Want = Stock.wanted(Order);
			ImGui::PushStyleColor(ImGuiCol_PlotHistogram, Have >= Want ? ColonyHud::AccentDark() : Have * 2 >= Want ? ImVec4(0.45f, 0.38f, 0.12f, 1.0f) : ImVec4(0.50f, 0.20f, 0.10f, 1.0f));
			ImGui::ProgressBar(FMath::Clamp(static_cast<float>(Have) / static_cast<float>(FMath::Max(1, Want)), 0.0f, 1.0f), ImVec2(210.0f * Scale, 0.0f),
				TCHAR_TO_UTF8(*FString::Printf(TEXT("%d of %d"), Have, Want)));
			ImGui::PopStyleColor();
			ImGui::TableNextColumn();
			int32 Amount = Order.amount;
			ImGui::SetNextItemWidth(130.0f * Scale);
			ImGui::InputInt("##amount", &Amount, 5, 50);
			if (ImGui::IsItemDeactivatedAfterEdit() && Amount != Order.amount)
			{
				SubmitColony(ColonyTabOrder(DepartmentAction::OrderSet, Order.id, FMath::Clamp(Amount, 1, 9999), Order.perTen ? 1 : 0));
			}
			ImGui::TableNextColumn();
			bool bPerTen = Order.perTen;
			if (ImGui::Checkbox("##perten", &bPerTen))
			{
				SubmitColony(ColonyTabOrder(DepartmentAction::OrderSet, Order.id, Order.amount, bPerTen ? 1 : 0));
			}
			ImGui::TableNextColumn();
			ImGui::AlignTextToFramePadding();
			const bool bFine = Have >= Want || Order.state == colony::StockState::Met || Order.state == colony::StockState::Working;
			const FString About = Order.about.valid() ? TEXT(" ") + ColonyTabText(Defs.get(Order.about).label()) : FString();
			ColonyHud::TextColored(bFine ? ColonyHud::Good() : Order.paused ? ColonyHud::TextDim() : ColonyHud::Ember(),
				Have >= Want && !Order.paused ? FString(TEXT("Enough")) : FString(ColonyTabStockWords(Order.state)) + About);
			ImGui::TableNextColumn();
			if (ColonyHud::Button(Order.paused ? TEXT("Go on") : TEXT("Pause")))
			{
				SubmitColony(ColonyTabOrder(DepartmentAction::OrderPause, Order.id, Order.paused ? 0 : 1));
			}
			ImGui::SameLine();
			if (ColonyHud::Button(TEXT("Remove")))
			{
				SubmitColony(ColonyTabOrder(DepartmentAction::OrderRemove, Order.id));
			}
			ImGui::PopID();
		}
		ImGui::EndTable();
	}

	ImGui::SetNextItemWidth(320.0f * Scale);
	if (ImGui::BeginCombo("##addstock", "Add a stock target"))
	{
		if (ImGui::IsWindowAppearing())
		{
			StockSearch[0] = '\0';
			ImGui::SetKeyboardFocusHere();
		}
		ImGui::SetNextItemWidth(-1.0f);
		ImGui::InputTextWithHint("##find", "Search", StockSearch, sizeof(StockSearch));
		const FString Find = FString(UTF8_TO_TCHAR(StockSearch)).ToLower();
		for (const colony::DefId Item : Stock.orderable())
		{
			const FString Label = ColonyTabText(Defs.get(Item).label(), true);
			const bool bThere = std::any_of(Stock.orders().begin(), Stock.orders().end(), [&](const colony::StockOrder& Order) { return Order.item == Item; });
			if (bThere || (!Find.IsEmpty() && !Label.ToLower().Contains(Find)))
			{
				continue;
			}
			ImGui::PushID(static_cast<int32>(Item.value));
			if (ImGui::Selectable(TCHAR_TO_UTF8(*Label)))
			{
				SubmitColony(ColonyTabOrder(DepartmentAction::OrderAdd, 0, 10, 1, Defs.get(Item).defName()));
			}
			ImGui::PopID();
		}
		ImGui::EndCombo();
	}
	ColonyHud::Tip(TEXT("Anything a bench can make, or that grows wild or lies in the rock. It starts at 10 for every 10 people"));
}
