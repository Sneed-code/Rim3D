// Developer options, "Any weapon, with ammo" (sneed 2026-12-29, docs/design/god-mode.md): every weapon a person can hold, from the
// data files, in the hands of the person you control at a click. A new weapon is on this page by itself. The sim does it
// (GodModeAction::Arm); what was held before goes in the bag.

#include "ColonyHudSubsystem.h"

#include <imgui.h>

#include "ColonyHudStyle.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Explosives.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <string>
#include <utility>

namespace
{
	struct FDevWeaponRow
	{
		FString Label;
		std::string Name;
	};

	/** Whom the weapon is for: the person you control, else your main character. */
	colony::Entity DevWeaponsWho(const colony::Sim& Map)
	{
		if (const colony::Entity Controlled = Map.controlledPawn(); Controlled != colony::kNoEntity)
		{
			return Controlled;
		}
		for (const auto [E, C] : Map.things().registry().view<const colony::Colonist>().each())
		{
			if (C.protagonist && Map.things().spawned(E))
			{
				return E;
			}
		}
		return colony::kNoEntity;
	}

	FString DevWeaponsCapital(const std::string& Label)
	{
		const FString Plain(UTF8_TO_TCHAR(Label.c_str()));
		return Plain.Left(1).ToUpper() + Plain.Mid(1);
	}
}

void UColonyHudSubsystem::OpenDevWeapons()
{
	SetGameMenuOpen(true);
	GameMenuPage = 7;
}

void UColonyHudSubsystem::GiveDevWeapon(const FString& DefName)
{
	colony::GodModeCommand Command;
	Command.action = colony::GodModeAction::Arm;
	Command.recipe = TCHAR_TO_UTF8(*DefName);
	Submit(std::move(Command));
}

void UColonyHudSubsystem::DrawDevWeaponsPage(USimSubsystem& Bridge, float Width, bool bEsc)
{
	ColonyHud::Title(TEXT("Any weapon, with ammo"));
	ImGui::Separator();
	const colony::Sim* Map = Bridge.GetSim();
	const colony::Entity Who = Map ? DevWeaponsWho(*Map) : colony::kNoEntity;
	if (Who == colony::kNoEntity)
	{
		ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Nobody here to give one to."));
	}
	else
	{
		const colony::DefDatabase& Defs = Map->defs();
		const entt::registry& Registry = Map->things().registry();
		const colony::Gear* Gear = Registry.try_get<colony::Gear>(Who);
		const colony::Thing* Held = Gear && Gear->weapon != colony::kNoEntity && Registry.valid(Gear->weapon) ? Registry.try_get<colony::Thing>(Gear->weapon) : nullptr;
		const std::string HeldName = Held ? Defs.get(Held->def).defName() : std::string();
		ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + Width);
		ColonyHud::TextColored(ColonyHud::TextDim(), *FString::Printf(TEXT("For %s. Loaded, and launchers come with a crate of ammo. What was in the hands goes in the bag."), *UProtagonistSubsystem::ColonistLabel(*Map, Who)));
		ColonyHud::Text(Held ? TEXT("In the hands: ") + DevWeaponsCapital(Defs.get(Held->def).label()) : FString(TEXT("In the hands: nothing")));
		ImGui::PopTextWrapPos();
		ImGui::SetNextItemWidth(Width);
		ImGui::InputTextWithHint("##devWeaponSearch", "Search", DevWeaponSearch, sizeof(DevWeaponSearch));
		const FString Search = FString(UTF8_TO_TCHAR(DevWeaponSearch)).TrimStartAndEnd();

		constexpr int32 Kinds = 4;
		const TCHAR* const Headings[Kinds] = {TEXT("Guns and bows"), TEXT("Launchers"), TEXT("Blades and other hand weapons"), TEXT("Grenades, on the belt")};
		TArray<FDevWeaponRow> Rows[Kinds];
		for (const colony::DefId Id : Defs.idsOfKind("Things"))
		{
			const bool bThrown = Map->explosives().isThrown(Id);
			if (!bThrown && !Map->handWeapon(Id))
			{
				continue;
			}
			const colony::Def& Def = Defs.get(Id);
			FDevWeaponRow Row;
			Row.Label = DevWeaponsCapital(Def.label());
			Row.Name = Def.defName();
			if (!Search.IsEmpty() && !Row.Label.Contains(Search))
			{
				continue;
			}
			const int32 Kind = bThrown ? 3 : !Map->combat().isGun(Id) ? 2 : Map->combat().ammoOf(Id).valid() ? 1 : 0;
			Rows[Kind].Add(MoveTemp(Row));
		}
		const float Height = FMath::Min(ImGui::GetMainViewport()->Size.y * 0.5f, ImGui::GetFrameHeightWithSpacing() * 18.0f);
		FString Wanted;
		if (ImGui::BeginChild("##DevWeapons", ImVec2(Width, Height)))
		{
			const float RowWidth = ImGui::GetContentRegionAvail().x;
			bool bAny = false;
			for (int32 Kind = 0; Kind < Kinds; ++Kind)
			{
				if (Rows[Kind].IsEmpty())
				{
					continue;
				}
				bAny = true;
				Rows[Kind].Sort([](const FDevWeaponRow& A, const FDevWeaponRow& B) { return A.Label != B.Label ? A.Label < B.Label : A.Name < B.Name; });
				ImGui::Spacing();
				ColonyHud::TextColored(ColonyHud::Accent(), Headings[Kind]);
				for (const FDevWeaponRow& Row : Rows[Kind])
				{
					const FString Name(UTF8_TO_TCHAR(Row.Name.c_str()));
					if (ColonyHud::Button(Row.Label + TEXT("##") + Name, Row.Name == HeldName, ImVec2(RowWidth, 0.0f)))
					{
						Wanted = Name;
					}
				}
			}
			if (!bAny)
			{
				ColonyHud::TextColored(ColonyHud::TextFaint(), TEXT("Nothing by that name."));
			}
		}
		ImGui::EndChild();
		if (!Wanted.IsEmpty())
		{
			GiveDevWeapon(Wanted);  // last: the order may step a paused game, and nothing above is read again
		}
	}
	ImGui::Separator();
	if (DevRow(TEXT("Back"), Width) || bEsc)
	{
		GameMenuPage = 2;
	}
}
