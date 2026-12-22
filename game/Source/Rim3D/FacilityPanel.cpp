#include "FacilityPanel.h"

#include <imgui.h>

#include "ColonyHudStyle.h"
#include "SimSubsystem.h"
#include "SkyhullSubsystem.h"

#include "Engine/World.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/Fuel.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <string>
#include <vector>

namespace
{
	FString FacilityText(const std::string& Text)
	{
		return FString(UTF8_TO_TCHAR(Text.c_str()));
	}

	FString FacilityPawnName(const colony::Sim& Sim, colony::Entity Pawn)
	{
		const colony::Colonist* Who = Sim.things().registry().try_get<colony::Colonist>(Pawn);
		if (!Who)
		{
			// A creature for the holding platform goes by its kind.
			const colony::Thing* What = Sim.things().registry().try_get<colony::Thing>(Pawn);
			return What ? FacilityText(Sim.defs().get(What->def).label()) : FString(TEXT("Someone"));
		}
		return FacilityText(Who->nickName.empty() ? Who->firstName : Who->nickName);
	}

	/** The list of people one order can send; picking one gives the order. */
	void FacilityPickPerson(USimSubsystem& Bridge, const colony::Sim& Sim, colony::Entity Building, const std::string& Action, const char* Popup)
	{
		if (!ImGui::BeginPopup(Popup))
		{
			return;
		}
		const std::vector<colony::Entity> People = Sim.facilities().candidates(Building);
		if (People.empty())
		{
			ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Nobody fits right now"));
		}
		for (const colony::Entity Pawn : People)
		{
			const FString Label = FString::Printf(TEXT("%s##FacPawn%u"), *FacilityPawnName(Sim, Pawn), static_cast<uint32>(Pawn));
			if (ImGui::Selectable(TCHAR_TO_UTF8(*Label)))
			{
				Bridge.Submit(colony::FacilityCommand{Building, Action, Pawn});
			}
		}
		ImGui::EndPopup();
	}
}

void FacilityPanel::Draw(USimSubsystem& Bridge, colony::Entity Building, float Scale)
{
	const colony::Sim* Sim = Bridge.GetSim();
	if (!Sim || !Sim->things().exists(Building))
	{
		return;
	}
	const colony::Facilities& Facilities = Sim->facilities();
	bool bFirstLine = true;
	for (const std::string& Line : Facilities.lines(Building))
	{
		// The first line says what the building is for, the others how it is doing.
		ImGui::PushTextWrapPos(0.0f);
		ColonyHud::TextColored(bFirstLine ? ColonyHud::TextDim() : ColonyHud::TextMain(), FacilityText(Line));
		ImGui::PopTextWrapPos();
		bFirstLine = false;
	}
	const bool bFacility = !bFirstLine;
	if (const colony::Fuel* Tank = bFacility ? Sim->things().registry().try_get<colony::Fuel>(Building) : nullptr)
	{
		const colony::FuelSpec Spec = colony::readFuelSpec(Sim->defs(), Sim->defs().get(Sim->things().registry().get<colony::Thing>(Building).def));
		if (Spec.present && Spec.item.valid())
		{
			ColonyHud::TextColored(ColonyHud::TextMain(), FString::Printf(TEXT("Holds %.0f of %.0f %s"), Tank->amount, Spec.capacity,
				*FacilityText(Sim->defs().get(Spec.item).label())));
		}
	}
	const ImVec2 Size(0.0f, ImGui::GetFrameHeight() * 1.15f);
	const float RowEnd = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
	bool bFirstButton = true;
	for (const colony::FacilityAction& Action : Facilities.actions(Building))
	{
		const FString Label = FacilityText(Action.label);
		const FString Key = Label + TEXT("##Fac_") + FacilityText(Action.id);
		// Onto the next row when it doesn't fit beside the last one.
		const float Wide = ImGui::CalcTextSize(TCHAR_TO_UTF8(*Label)).x + ImGui::GetStyle().FramePadding.x * 2.0f;
		if (!bFirstButton && ImGui::GetItemRectMax().x + 6.0f * Scale + Wide < RowEnd)
		{
			ImGui::SameLine(0.0f, 6.0f * Scale);
		}
		bFirstButton = false;
		const bool bBlocked = !Action.blocked.empty();
		const std::string Popup = "##FacPick_" + Action.id;
		ImGui::BeginDisabled(bBlocked);
		if (ColonyHud::Button(*Key, Action.chosen, Size))
		{
			if (Action.needsPawn)
			{
				ImGui::OpenPopup(Popup.c_str());
			}
			else
			{
				Bridge.Submit(colony::FacilityCommand{Building, Action.id, colony::kNoEntity});
			}
		}
		ImGui::EndDisabled();
		if (bBlocked && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
		{
			ImGui::SetTooltip("%s", Action.blocked.c_str());
		}
		if (Action.needsPawn)
		{
			FacilityPickPerson(Bridge, *Sim, Building, Action.id, Popup.c_str());
		}
	}
	// A part of a skyhull: how the hull is doing, and where to fly it (docs/design/skyhull.md).
	if (USkyhullSubsystem* Skyhull = Bridge.GetWorld() ? Bridge.GetWorld()->GetSubsystem<USkyhullSubsystem>() : nullptr)
	{
		Skyhull->DrawBuilding(Bridge, Building, Scale);
	}
}
