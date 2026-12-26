#include "ActionBar.h"

#include "Misc/ConfigCacheIni.h"

#include "ColonyHudStyle.h"

#include "ColonySim/ActionBar.h"
#include "ColonySim/Defs.h"

#include <imgui.h>

#include <string>
#include <vector>

namespace
{
	const TCHAR* const ActionBarSection = TEXT("Rim3D.Keys");

	struct FActionBarState
	{
		const colony::DefDatabase* Defs = nullptr;
		std::vector<colony::BarThing> Things;
		TMap<FString, FString> Labels;
		colony::BarSlots Slots;
	};

	FActionBarState& ActionBarState()
	{
		static FActionBarState State;
		return State;
	}

	FString ActionBarIniKey(int32 Slot) { return FString::Printf(TEXT("ActionSlot%dHolds"), Slot + 1); }

	void ActionBarSave()
	{
		if (!GConfig)
		{
			return;
		}
		const FActionBarState& State = ActionBarState();
		for (int32 Slot = 0; Slot < colony::kBarSlots; ++Slot)
		{
			GConfig->SetString(ActionBarSection, *ActionBarIniKey(Slot), UTF8_TO_TCHAR(State.Slots[static_cast<size_t>(Slot)].c_str()), GGameUserSettingsIni);
		}
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}

namespace Rim3DBar
{
	void Use(const colony::DefDatabase& Defs)
	{
		FActionBarState& State = ActionBarState();
		if (State.Defs == &Defs && !State.Things.empty())
		{
			return;
		}
		State.Defs = &Defs;
		State.Things = colony::barThings(Defs);
		State.Labels.Reset();
		for (const colony::BarThing& Thing : State.Things)
		{
			const size_t Split = Thing.key.find(':');
			const colony::Def* Found = Defs.find(Thing.key.compare(0, Split, "talent") == 0 ? "Talents" : "Abilities", Thing.key.substr(Split + 1));
			State.Labels.Add(UTF8_TO_TCHAR(Thing.key.c_str()), Found ? FString(UTF8_TO_TCHAR(Found->label().c_str())) : FString(UTF8_TO_TCHAR(Thing.key.c_str())));
		}
		std::vector<std::string> Saved(static_cast<size_t>(colony::kBarSlots));
		for (int32 Slot = 0; GConfig && Slot < colony::kBarSlots; ++Slot)
		{
			FString Holds;
			if (GConfig->GetString(ActionBarSection, *ActionBarIniKey(Slot), Holds, GGameUserSettingsIni))
			{
				Saved[static_cast<size_t>(Slot)] = TCHAR_TO_UTF8(*Holds);
			}
		}
		State.Slots = colony::arrangeBar(State.Things, Saved);
	}

	int32 SlotOf(const FString& Thing)
	{
		return colony::barSlotOf(ActionBarState().Slots, TCHAR_TO_UTF8(*Thing));
	}

	ERim3DAction SlotAction(int32 Slot)
	{
		static_assert(static_cast<int32>(ERim3DAction::ActionSlot15) - static_cast<int32>(ERim3DAction::ActionSlot1) + 1 == colony::kBarSlots, "a key action for every slot");
		return Slot >= 0 && Slot < colony::kBarSlots ? static_cast<ERim3DAction>(static_cast<int32>(ERim3DAction::ActionSlot1) + Slot) : ERim3DAction::Count;
	}

	ERim3DAction ActionOf(const FString& Thing)
	{
		return SlotAction(SlotOf(Thing));
	}

	FString KeyLabel(const FString& Thing)
	{
		const ERim3DAction Action = ActionOf(Thing);
		return Action == ERim3DAction::Count ? FString() : Rim3DKeys::GetKeyLabel(Action);
	}

	void Place(int32 Slot, const FString& Thing)
	{
		colony::placeOnBar(ActionBarState().Slots, Slot, TCHAR_TO_UTF8(*Thing));
		ActionBarSave();
	}

	void ResetPlaces()
	{
		FActionBarState& State = ActionBarState();
		State.Slots = colony::arrangeBar(State.Things, {});
		ActionBarSave();
	}

	void DrawPage(float Scale)
	{
		const FActionBarState& State = ActionBarState();
		ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Click a key to change it. A key that is taken swaps with the other one, so nothing ever shares."));
		ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("What you haven't learned yet stays off the bar, and its key does what it always did."));
		int32 PlaceIn = INDEX_NONE;
		FString PlaceWhat;
		if (ImGui::BeginTable("##Rim3DBarSlots", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit))
		{
			ImGui::TableSetupColumn("Slot", ImGuiTableColumnFlags_WidthFixed, 70.0f * Scale);
			ImGui::TableSetupColumn("Key", ImGuiTableColumnFlags_WidthFixed, 170.0f * Scale);
			ImGui::TableSetupColumn("Holds", ImGuiTableColumnFlags_WidthFixed, 230.0f * Scale);
			for (int32 Slot = 0; Slot < colony::kBarSlots; ++Slot)
			{
				ImGui::TableNextRow();
				ImGui::TableSetColumnIndex(0);
				ColonyHud::Text(FString::Printf(TEXT("Slot %d"), Slot + 1));
				ImGui::TableSetColumnIndex(1);
				Rim3DKeys::DrawKeyButton(SlotAction(Slot), Scale);
				ImGui::TableSetColumnIndex(2);
				const std::string& Holds = State.Slots[static_cast<size_t>(Slot)];
				const FString* Label = State.Labels.Find(UTF8_TO_TCHAR(Holds.c_str()));
				ImGui::PushID(Slot);
				ImGui::SetNextItemWidth(220.0f * Scale);
				if (ImGui::BeginCombo("##holds", Label ? TCHAR_TO_UTF8(**Label) : "empty"))
				{
					for (const colony::BarThing& Thing : State.Things)
					{
						const FString Key(UTF8_TO_TCHAR(Thing.key.c_str()));
						const FString* Name = State.Labels.Find(Key);
						if (Name && ImGui::Selectable(TCHAR_TO_UTF8(**Name), Thing.key == Holds))
						{
							PlaceIn = Slot;
							PlaceWhat = Key;
						}
					}
					ImGui::EndCombo();
				}
				ImGui::PopID();
			}
			ImGui::EndTable();
		}
		if (PlaceIn != INDEX_NONE)
		{
			Place(PlaceIn, PlaceWhat);
		}
		if (ImGui::Button("Put everything back in its own slot"))
		{
			ResetPlaces();
		}
	}
}
