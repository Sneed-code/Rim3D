// Auto assign on screen (docs/design/departments.md "Auto assign", sneed 2026-12-22): the ratios between roles, who would change
// and to what before anything is pressed, one press for everyone, and one to take it back. Drawn in the Work tab and the Colony tab.

#include "ColonyHudSubsystem.h"

#include <imgui.h>

#include "ColonyHudStyle.h"
#include "HudLayout.h"
#include "SimSubsystem.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Departments.h"
#include "ColonySim/Sim.h"

#include <algorithm>
#include <string>
#include <vector>

namespace
{
	FString AutoAssignText(const std::string& Text)
	{
		return UTF8_TO_TCHAR(Text.c_str());
	}

	FString AutoAssignRole(const colony::DepartmentSystem& Departments, int32 Role)
	{
		return Role >= 0 ? AutoAssignText(Departments.roles()[static_cast<size_t>(Role)].name) : FString(TEXT("no one role"));
	}

	FString AutoAssignDepartment(const colony::DepartmentSystem& Departments, uint32 Id)
	{
		const colony::Department* Department = Departments.find(Id);
		return Department ? AutoAssignText(Department->name) : FString(TEXT("none"));
	}

	colony::DepartmentCommand AutoAssignOrder(colony::DepartmentAction Action, int32 Value = 0, const std::string& Text = std::string(), colony::Entity Pawn = colony::kNoEntity)
	{
		colony::DepartmentCommand Command;
		Command.action = Action;
		Command.pawn = Pawn;
		Command.text = Text;
		Command.value = Value;
		return Command;
	}

	void AutoAssignHeader(const TCHAR* Label, const TCHAR* Tip)
	{
		ImGui::TableNextColumn();
		ColonyHud::TextColored(ColonyHud::TextDim(), Label);
		ColonyHud::Tip(Tip);
	}
}

void UColonyHudSubsystem::AutoAssignOne(colony::Entity Pawn)
{
	SubmitColony(AutoAssignOrder(colony::DepartmentAction::AutoAssign, 0, std::string(), Pawn));
}

void UColonyHudSubsystem::UndoAutoAssign()
{
	SubmitColony(AutoAssignOrder(colony::DepartmentAction::AutoUndo));
}

void UColonyHudSubsystem::DrawAutoAssign(const colony::Sim& Sim, float Scale)
{
	using colony::DepartmentAction;
	const colony::DepartmentSystem& Departments = Sim.departments();
	const std::vector<colony::WorkRole>& Roles = Departments.roles();
	const double Now = ImGui::GetTime();
	if (Now - AssignPlanAt > 1.0 || AssignPlanGeneration != ContentGeneration)
	{
		AssignPlan = Departments.planAssign(colony::kNoEntity, bAssignByHandToo);
		AssignPlanAt = Now;
		AssignPlanGeneration = ContentGeneration;
	}

	ColonyHud::Text(TEXT("Everyone does what they are best at first. When nobody does a job the colony needs, such as cooking, the best person for it does that first."));
	ColonyHud::Text(TEXT("Their own best work then comes second. Nothing changes until you press, and you can still change anybody by hand afterwards."));

	// How many of each there are and would be.
	std::vector<int32> Has(Roles.size(), 0);
	std::vector<int32> Would(Roles.size(), 0);
	int32 Changing = 0;
	int32 OtherFirst = 0;
	int32 ByHand = 0;
	size_t Next = 0;
	for (const colony::Entity Pawn : Departments.people())
	{
		const int32 Role = Departments.roleOf(Pawn);
		int32 Then = Role;
		if (Next < AssignPlan.size() && AssignPlan[Next].pawn == Pawn)
		{
			const colony::AssignChange& Change = AssignPlan[Next++];
			Changing += Change.changes ? 1 : 0;
			OtherFirst += Change.changes && Change.role != Change.before ? 1 : 0;
			Then = Change.role >= 0 ? Change.role : Role;
		}
		if (Role >= 0)
		{
			++Has[static_cast<size_t>(Role)];
		}
		if (Then >= 0)
		{
			++Would[static_cast<size_t>(Then)];
		}
		ByHand += Departments.setByHand(Pawn) ? 1 : 0;
	}

	const float Left = 580.0f * Scale;
	const float Tall = (static_cast<float>(Roles.size()) + 1.0f) * (ImGui::GetFrameHeightWithSpacing() + 4.0f * Scale) + 10.0f * Scale;
	if (ImGui::BeginChild("##AssignRoles", ImVec2(Left, Tall)))
	{
		if (ImGui::BeginTable("##Roles", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit))
		{
			ImGui::TableNextRow();
			AutoAssignHeader(TEXT("Role"), TEXT("What somebody does first"));
			AutoAssignHeader(TEXT("Now"), TEXT("How many people do this first now"));
			AutoAssignHeader(TEXT("After"), TEXT("How many would, once you press Auto assign everyone"));
			AutoAssignHeader(TEXT("Share"), TEXT("100% is an even share. 150% means half as many again as the others, 0% means nobody"));
			for (size_t Index = 0; Index < Roles.size(); ++Index)
			{
				const int32 Role = static_cast<int32>(Index);
				ImGui::PushID(Role);
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				ImGui::AlignTextToFramePadding();
				ColonyHud::Text(AutoAssignText(Roles[Index].name));
				ImGui::TableNextColumn();
				ImGui::AlignTextToFramePadding();
				ColonyHud::TextColored(Roles[Index].needed && Has[Index] == 0 ? ColonyHud::Bad() : ColonyHud::TextMain(), FString::FromInt(Has[Index]));
				ImGui::TableNextColumn();
				ImGui::AlignTextToFramePadding();
				ColonyHud::TextColored(Would[Index] != Has[Index] ? ColonyHud::Accent() : ColonyHud::TextDim(), FString::FromInt(Would[Index]));
				ImGui::TableNextColumn();
				const int32 Percent = Departments.ratio(Role);
				if (ColonyHud::Button(TEXT("-")) && Percent > 0)
				{
					SubmitColony(AutoAssignOrder(DepartmentAction::Ratio, FMath::Max(0, Percent - Departments.ratioStep()), Roles[Index].name));
				}
				ImGui::SameLine();
				const float At = ImGui::GetCursorPosX();
				ImGui::AlignTextToFramePadding();
				ColonyHud::TextColored(Percent != Roles[Index].ratio ? ColonyHud::Accent() : ColonyHud::TextMain(), FString::Printf(TEXT("%d%%"), Percent));
				ImGui::SameLine();
				ImGui::SetCursorPosX(At + 62.0f * Scale);
				if (ColonyHud::Button(TEXT("+")))
				{
					SubmitColony(AutoAssignOrder(DepartmentAction::Ratio, FMath::Min(Departments.ratioMax(), Percent + Departments.ratioStep()), Roles[Index].name));
				}
				if (Percent > 0 && !Departments.roleOpen(Role))
				{
					ImGui::SameLine();
					ColonyHud::TextColored(ColonyHud::TextFaint(), Roles[Index].when == "prisoners" ? TEXT("no prisoners yet") : TEXT("no animals yet"));
				}
				ImGui::PopID();
			}
			ImGui::EndTable();
		}
	}
	ImGui::EndChild();
	ImGui::SameLine(0.0f, 20.0f * Scale);
	if (ImGui::BeginChild("##AssignChanges", ImVec2(0.0f, Tall)))
	{
		ColonyHud::Heading(Changing > 0 ? FString::Printf(TEXT("%d would change, %d of them what they do first"), Changing, OtherFirst) : FString(TEXT("Nobody would change")));
		const bool bDepartments = !Departments.departments().empty();
		if (Changing > 0 && ImGui::BeginTable("##Changes", bDepartments ? 5 : 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_ScrollY))
		{
			ImGui::TableSetupScrollFreeze(0, 1);
			ImGui::TableNextRow();
			AutoAssignHeader(TEXT("Person"), TEXT("Who"));
			AutoAssignHeader(TEXT("First now"), TEXT("What they do first at the moment"));
			AutoAssignHeader(TEXT("First after"), TEXT("What they would do first"));
			AutoAssignHeader(TEXT("Then"), TEXT("What they are best at, when something else is needed more"));
			if (bDepartments)
			{
				AutoAssignHeader(TEXT("Department"), TEXT("Where they would work"));
			}
			std::vector<const colony::AssignChange*> Shown;  // whoever gets other work first on top
			for (const colony::AssignChange& Change : AssignPlan)
			{
				Shown.push_back(&Change);
			}
			std::stable_partition(Shown.begin(), Shown.end(), [](const colony::AssignChange* Change) { return Change->role != Change->before; });
			for (const colony::AssignChange* Row : Shown)
			{
				const colony::AssignChange& Change = *Row;
				const colony::Colonist* Person = Change.changes ? Sim.colonistOf(Change.pawn) : nullptr;
				if (!Person)
				{
					continue;
				}
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				ColonyHud::Text(AutoAssignText(Person->nickName.empty() ? Person->firstName : Person->nickName));
				ImGui::TableNextColumn();
				ColonyHud::TextColored(ColonyHud::TextDim(), AutoAssignRole(Departments, Change.before));
				ImGui::TableNextColumn();
				ColonyHud::TextColored(Change.role != Change.before ? ColonyHud::Accent() : ColonyHud::TextMain(), AutoAssignRole(Departments, Change.role));
				ImGui::TableNextColumn();
				ColonyHud::TextColored(ColonyHud::TextDim(), Change.best >= 0 ? AutoAssignRole(Departments, Change.best) : FString(TEXT("-")));
				if (bDepartments)
				{
					ImGui::TableNextColumn();
					const bool bMoves = Change.department != Change.departmentBefore;
					ColonyHud::TextColored(bMoves ? ColonyHud::Accent() : ColonyHud::TextDim(), bMoves
						? AutoAssignDepartment(Departments, Change.departmentBefore) + TEXT(" to ") + AutoAssignDepartment(Departments, Change.department)
						: AutoAssignDepartment(Departments, Change.department));
				}
			}
			ImGui::EndTable();
		}
	}
	ImGui::EndChild();

	if (!Departments.departments().empty())
	{
		ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Each department keeps the number of people it is set to. The shares here split the work inside it, and among people in no department."));
	}
	bool bNew = Departments.assignsNew();
	if (ImGui::Checkbox("Assign new people when they join", &bNew))
	{
		SubmitColony(AutoAssignOrder(DepartmentAction::AutoNew, bNew ? 1 : 0));
	}
	ColonyHud::Tip(TEXT("Only the new person gets work. Nobody else changes"));
	const FString HandLabel = FString::Printf(TEXT("Also change the %d whose work you set by hand###byhand"), ByHand);
	if (ImGui::Checkbox(TCHAR_TO_UTF8(*HandLabel), &bAssignByHandToo))
	{
		AssignPlanAt = -10.0;
	}
	ColonyHud::Tip(TEXT("Off: anybody whose work you changed yourself keeps it"));

	ImGui::BeginDisabled(Changing == 0);
	if (ColonyHud::Button(TEXT("Auto assign everyone"), Changing > 0))
	{
		SubmitColony(AutoAssignOrder(DepartmentAction::AutoAssign, bAssignByHandToo ? 1 : 0));
	}
	ImGui::EndDisabled();
	ColonyHud::Tip(TEXT("For one person: click their name in the Work tab"));
	ImGui::SameLine();
	ImGui::BeginDisabled(!Departments.canUndoAssign());
	if (ColonyHud::Button(TEXT("Undo")))
	{
		UndoAutoAssign();
	}
	ImGui::EndDisabled();
	ColonyHud::Tip(TEXT("Takes back the last auto assign. What you changed by hand since then stays"));
}
