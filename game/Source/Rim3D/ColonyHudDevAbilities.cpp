// Developer options, "Abilities, talents and powers" (sneed 2026-12-24, docs/design/abilities.md): a tick box for each one the
// data files hold, for the person you control. A new Abilities, Talents or Powers def is on this page by itself. A tick gives it
// at once, without points, story or level; taking the tick away puts back what was there before (Sim::applyAbilityCommand).

#include "ColonyHudSubsystem.h"

#include <imgui.h>

#include "ActionBar.h"
#include "ColonyHudStyle.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Abilities.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Talents.h"
#include "ColonySim/Things.h"

#include <string>
#include <utility>

namespace
{
	/** Whom the ticks are for: the person you control, else your main character. */
	colony::Entity DevAbilitiesWho(const colony::Sim& Colony)
	{
		if (const colony::Entity Controlled = Colony.controlledPawn(); Controlled != colony::kNoEntity)
		{
			return Controlled;
		}
		for (const auto [E, C] : Colony.things().registry().view<const colony::Colonist>().each())
		{
			if (C.protagonist && Colony.things().spawned(E))
			{
				return E;
			}
		}
		return colony::kNoEntity;
	}

	/** A box with its name and, on hover, what it does; true when it was clicked. */
	bool DevAbilitiesBox(const std::string& Key, const FString& Label, const FString& Tip, bool bOn)
	{
		ImGui::PushID(Key.c_str());
		bool bTicked = bOn;
		const FTCHARToUTF8 Utf8(*Label);
		const bool bClicked = ImGui::Checkbox(Utf8.Get(), &bTicked);
		ImGui::PopID();
		if (!Tip.IsEmpty())
		{
			ColonyHud::Tip(*Tip);
		}
		return bClicked;
	}
}

void UColonyHudSubsystem::DrawDevAbilitiesPage(USimSubsystem& Bridge, float Width, bool bEsc)
{
	ColonyHud::Title(TEXT("Abilities, talents and powers"));
	ImGui::Separator();
	const colony::Sim* Colony = Bridge.GetSim();
	const colony::Entity Who = Colony ? DevAbilitiesWho(*Colony) : colony::kNoEntity;
	if (Who == colony::kNoEntity)
	{
		ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Nobody here to give them to."));
	}
	else
	{
		const colony::DefDatabase& Defs = Colony->defs();
		const colony::AbilitySystem& Abilities = Colony->abilities();
		const colony::AbilityState* State = Abilities.state(Who);
		const auto Has = [State](const std::string& Key) { return State && State->granted.count(Key) != 0; };
		const auto Give = [this, Who](const std::string& Key, bool bOn)
		{
			colony::AbilityCommand Command;
			Command.action = bOn ? colony::AbilityAction::Grant : colony::AbilityAction::Take;
			Command.pawn = Who;
			Command.key = Key;
			Submit(std::move(Command));
		};
		const auto Options = [this](bool bFree, bool bNoWait, bool bFoes, bool bGuards)
		{
			colony::AbilityCommand Command;
			Command.action = colony::AbilityAction::Options;
			Command.x = bFree ? 1.0f : 0.0f;
			Command.y = bNoWait ? 1.0f : 0.0f;
			Command.z = bFoes ? 1.0f : 0.0f;
			Command.aimX = bGuards ? 1.0f : 0.0f;
			Submit(std::move(Command));
		};
		ColonyHud::TextColored(ColonyHud::TextDim(), *FString::Printf(TEXT("For %s. A tick works at once."), *UProtagonistSubsystem::ColonistLabel(*Colony, Who)));
		if (DevAbilitiesBox("free", TEXT("Abilities cost no mana"), TEXT("Everybody's abilities are free"), Abilities.freeMana))
		{
			Options(!Abilities.freeMana, Abilities.noWait, Abilities.foesCast, Abilities.allGuard);
		}
		if (DevAbilitiesBox("nowait", TEXT("Abilities are ready again at once"), TEXT("No waiting between two uses"), Abilities.noWait))
		{
			Options(Abilities.freeMana, !Abilities.noWait, Abilities.foesCast, Abilities.allGuard);
		}
		if (DevAbilitiesBox("foescast", TEXT("Enemies cast spells too"), TEXT("Enemies with hands throw shadowbolts and use frost nova by themselves, as they decide"), Abilities.foesCast))
		{
			Options(Abilities.freeMana, Abilities.noWait, !Abilities.foesCast, Abilities.allGuard);
		}
		if (DevAbilitiesBox("guards", TEXT("Every fighter knows the guard"), TEXT("Colonists and enemies raise a shield of light when they can't get out of the way"), Abilities.allGuard))
		{
			Options(Abilities.freeMana, Abilities.noWait, Abilities.foesCast, !Abilities.allGuard);
		}
		const float Height = FMath::Min(ImGui::GetMainViewport()->Size.y * 0.55f, ImGui::GetFrameHeightWithSpacing() * 20.0f);
		if (ImGui::BeginChild("##DevAbilities", ImVec2(Width, Height)))
		{
			ColonyHud::TextColored(ColonyHud::Accent(), TEXT("Abilities"));
			for (const colony::AbilityDef& Ability : Abilities.abilities())
			{
				const std::string Key = "ability:" + Ability.defName;
				const bool bOn = Abilities.knows(Who, Ability.defName);
				if (DevAbilitiesBox(Key, FString::Printf(TEXT("%s (%s)"), UTF8_TO_TCHAR(Ability.label.c_str()), *Rim3DBar::KeyLabel(UTF8_TO_TCHAR(Key.c_str()))), UTF8_TO_TCHAR(Ability.description.c_str()), bOn))
				{
					Give(Key, !bOn);
				}
			}
			if (Colony->talents().eligible(Who))
			{
				std::string Tree;
				for (const colony::DefId Id : Defs.idsOfKind("Talents"))
				{
					const colony::Def& Talent = Defs.get(Id);
					if (const std::string Own = Talent.text("tree"); Own != Tree)
					{
						Tree = Own;
						ImGui::Spacing();
						ColonyHud::TextColored(ColonyHud::Accent(), *FString::Printf(TEXT("Talents: %s"), UTF8_TO_TCHAR(Tree.c_str())));
					}
					const std::string Key = "talent:" + Talent.defName();
					const int32 Rank = Colony->talents().rank(Who, Talent.defName());
					const bool bOn = Has(Key);
					FString Label(UTF8_TO_TCHAR(Talent.label().c_str()));
					if (!bOn && Rank > 0)
					{
						Label += FString::Printf(TEXT(" (learned, %d)"), Rank);  // the tick lifts it to the full rank meanwhile
					}
					if (DevAbilitiesBox(Key, Label, TEXT("At its full rank, no points spent. Those used with a key go on the action bar"), bOn))
					{
						Give(Key, !bOn);
					}
				}
			}
			else
			{
				ImGui::Spacing();
				ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Talents belong to your main character: control them to tick those."));
			}
			ImGui::Spacing();
			ColonyHud::TextColored(ColonyHud::Accent(), TEXT("Resonance powers"));
			for (const colony::DefId Id : Defs.idsOfKind("Powers"))
			{
				const colony::Def& Power = Defs.get(Id);
				if (Power.flag("granted", false) || Power.flag("abstract", false))
				{
					continue;  // the Party Line's own
				}
				const std::string Key = "power:" + Power.defName();
				const bool bOn = Has(Key);
				if (DevAbilitiesBox(Key, FString::Printf(TEXT("%s (level %d)"), UTF8_TO_TCHAR(Power.label().c_str()), FMath::RoundToInt32(Power.number("level", 1.0))),
						TEXT("Attuned as high as it needs, with a full focus"), bOn))
				{
					Give(Key, !bOn);
				}
			}
		}
		ImGui::EndChild();
	}
	ImGui::Separator();
	if (DevRow(TEXT("Back"), Width) || bEsc)
	{
		GameMenuPage = 2;
	}
}
