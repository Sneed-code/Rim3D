// The Feasts page of the Colony tab (docs/design/gatherings.md, sneed 2026-12-24): what is in the book, asking for a feast and
// who is invited, the holidays ahead, what is held by itself, and how the last ones went.

#include "ColonyHudSubsystem.h"

#include "Engine/World.h"

#include <imgui.h>

#include "ColonyHudStyle.h"
#include "HudLayout.h"
#include "OverseerSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "SimPicking.h"
#include "SimSubsystem.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Gatherings.h"
#include "ColonySim/Sim.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace
{
	FString FeastPageText(const std::string& Text)
	{
		return UTF8_TO_TCHAR(Text.c_str());
	}

	FString FeastPageFaction(const colony::Sim& Sim, const std::string& Faction)
	{
		const colony::Def* Def = Faction.empty() ? nullptr : Sim.defs().find("Factions", Faction);
		return Def ? FeastPageText(Def->label()) : FString(TEXT("nobody from outside"));
	}

	FString FeastPageDay(int64 Days)
	{
		return Days <= 0 ? FString(TEXT("today")) : Days == 1 ? FString(TEXT("tomorrow")) : FString::Printf(TEXT("in %lld days"), Days);
	}

	colony::GatheringCommand FeastPageOrder(colony::GatheringAction Action, uint32 Id = 0, const std::string& Text = std::string(), const std::string& Other = std::string(),
		colony::Entity Thing = colony::kNoEntity, bool bOn = false)
	{
		colony::GatheringCommand Command;
		Command.action = Action;
		Command.id = Id;
		Command.text = Text;
		Command.other = Other;
		Command.thing = Thing;
		Command.on = bOn;
		return Command;
	}

	/** A list of the friends who would come; true when another was picked. */
	bool FeastPageGuests(const colony::Sim& Sim, const std::vector<std::string>& Friends, std::string& Picked, float Scale)
	{
		bool bChanged = false;
		ImGui::SetNextItemWidth(240.0f * Scale);
		if (ImGui::BeginCombo("##guests", TCHAR_TO_UTF8(*FeastPageFaction(Sim, Picked))))
		{
			if (ImGui::Selectable("nobody from outside", Picked.empty()) && !Picked.empty())
			{
				Picked.clear();
				bChanged = true;
			}
			for (const std::string& Faction : Friends)
			{
				if (ImGui::Selectable(TCHAR_TO_UTF8(*FeastPageFaction(Sim, Faction)), Picked == Faction) && Picked != Faction)
				{
					Picked = Faction;
					bChanged = true;
				}
			}
			ImGui::EndCombo();
		}
		ColonyHud::Tip(TEXT("Only a faction that likes you well enough sends anybody. They bring a gift, and remember how they were fed"));
		return bChanged;
	}
}

void UColonyHudSubsystem::DrawFeastsPage(const colony::Sim& Sim, float Scale)
{
	const colony::GatheringSystem& Gatherings = Sim.gatherings();
	const colony::GatheringState& State = Gatherings.state();
	const std::vector<std::string> Friends = Gatherings.friendsToAsk();
	const int64 Today = Sim.time().day();
	const UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>();
	const colony::Entity Selected = Overseer && Overseer->GetSelection().Kind == ESimPickKind::Thing ? Overseer->GetSelection().Thing : colony::kNoEntity;

	// ---- The book ----
	ColonyHud::Heading(TEXT("In the book"));
	if (State.book.empty())
	{
		ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Nothing planned."));
	}
	// A copy: a button here steps the sim at once while the game is paused, and that step may change the book.
	const std::vector<colony::Gathering> Book = State.book;
	for (const colony::Gathering& Each : Book)
	{
		ImGui::PushID(static_cast<int>(Each.id));
		const FString Title = FeastPageText(Each.title);
		if (Each.state == colony::GatherState::Underway)
		{
			const colony::GatherKind* Kind = Gatherings.kindOf(Each.kind);
			ColonyHud::Text(FString::Printf(TEXT("%s, going on now. %d people came."), *Title, static_cast<int32>(Each.came.size())));
			if (Kind && Each.act >= 0 && !Each.lines.empty())
			{
				ColonyHud::TextColored(ColonyHud::TextDim(), FeastPageText(Each.lines.back()));
			}
			const float Quality = Gatherings.quality(Each);
			ColonyHud::TextColored(Quality >= 0.6f ? ColonyHud::Good() : Quality >= 0.35f ? ColonyHud::TextMain() : ColonyHud::Ember(),
				Quality >= 0.6f ? TEXT("It is going well.") : Quality >= 0.35f ? TEXT("It is going all right.") : TEXT("It is dragging. Food, a drink, music and a roof all help."));
			ColonyHud::Tip(FString::Printf(TEXT("%d meals eaten, %d went without, %d drinks%s"), Each.served, Each.hungry, Each.drunk, Each.music > 0 ? TEXT(", music") : TEXT(", no music")));
			const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
			const colony::Entity Me = Protagonist ? Protagonist->GetControlled() : colony::kNoEntity;
			if (!Each.toasted && Me != colony::kNoEntity)
			{
				if (ColonyHud::Button(TEXT("Raise a cup")))
				{
					Submit(FeastPageOrder(colony::GatheringAction::Toast, Each.id, std::string(), std::string(), Me));
				}
				ColonyHud::Tip(TEXT("Once a feast, standing near the table. It lifts the evening a little"));
				ImGui::SameLine();
			}
			if (ColonyHud::Button(TEXT("Send everybody home")))
			{
				Submit(FeastPageOrder(colony::GatheringAction::CallOff, Each.id));
			}
		}
		else if (Each.state == colony::GatherState::Clearing)
		{
			ColonyHud::TextColored(ColonyHud::TextDim(), Title + TEXT(" is over. The bunting comes down by morning."));
		}
		else
		{
			ColonyHud::Text(FString::Printf(TEXT("%s, %s at %lld:00."), *Title, *FeastPageDay(Each.startAt / colony::kSecondsPerDay - Today),
				static_cast<int64>(Each.startAt % colony::kSecondsPerDay / colony::kSecondsPerHour)));
			if (Each.state == colony::GatherState::Preparing)
			{
				int32 Meals = 0;
				for (const colony::GatherFood& Food : Each.laid)
				{
					Meals += Food.count;
				}
				ColonyHud::TextColored(ColonyHud::TextDim(), FString::Printf(TEXT("Getting ready: %d of %d meals and drinks on the table, %d of %d poles up."),
					Meals, Each.mealsWanted + Each.drinksWanted, Each.polesUp, static_cast<int32>(Each.poles.size())));
			}
			ImGui::AlignTextToFramePadding();
			ColonyHud::Text(TEXT("Guests:"));
			ImGui::SameLine();
			std::string Guests = Each.guests;
			ImGui::BeginDisabled(Each.visit != 0);
			if (FeastPageGuests(Sim, Friends, Guests, Scale))
			{
				Submit(FeastPageOrder(colony::GatheringAction::Invite, Each.id, std::string(), Guests));
			}
			ImGui::EndDisabled();
			ImGui::SameLine();
			if (ColonyHud::Button(TEXT("Put off a day")))
			{
				Submit(FeastPageOrder(colony::GatheringAction::PutOff, Each.id));
			}
			ImGui::SameLine();
			if (ColonyHud::Button(TEXT("Call it off")))
			{
				Submit(FeastPageOrder(colony::GatheringAction::CallOff, Each.id));
			}
			ColonyHud::Tip(Each.a != colony::kNoEntity ? TEXT("No party. The two are married quietly instead") : TEXT("Nobody holds it against you"));
			if (Each.state == colony::GatherState::Planned)
			{
				ImGui::SameLine();
				ImGui::BeginDisabled(Selected == colony::kNoEntity);
				if (ColonyHud::Button(TEXT("Hold it here")))
				{
					Submit(FeastPageOrder(colony::GatheringAction::Place, Each.id, std::string(), std::string(), Selected));
				}
				ImGui::EndDisabled();
				ColonyHud::Tip(TEXT("Select a table or a campfire first. Otherwise they pick the best table"));
			}
		}
		ImGui::PopID();
		ImGui::Separator();
	}

	// ---- Ask for one ----
	for (const colony::GatherKind& Kind : Gatherings.kinds())
	{
		if (Kind.when != "call")
		{
			continue;
		}
		ImGui::PushID(Kind.defName.c_str());
		const std::string WhyNot = Gatherings.whyNot(Kind.defName);
		ImGui::AlignTextToFramePadding();
		ColonyHud::Text(TEXT("Guests:"));
		ImGui::SameLine();
		if (!FeastGuests.empty() && std::find(Friends.begin(), Friends.end(), FeastGuests) == Friends.end())
		{
			FeastGuests.clear();
		}
		FeastPageGuests(Sim, Friends, FeastGuests, Scale);
		ImGui::SameLine();
		ImGui::BeginDisabled(!WhyNot.empty());
		if (ColonyHud::Button(TEXT("Hold a ") + FeastPageText(Kind.label), WhyNot.empty()))
		{
			Submit(FeastPageOrder(colony::GatheringAction::Plan, 0, Kind.defName, FeastGuests));
		}
		ImGui::EndDisabled();
		ColonyHud::Tip(FeastPageText(Kind.about));
		if (!WhyNot.empty())
		{
			ImGui::SameLine();
			ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Not now: ") + FeastPageText(WhyNot) + TEXT("."));
		}
		ImGui::PopID();
	}

	// ---- What comes by itself ----
	ColonyHud::Heading(TEXT("Held without asking you"));
	const auto Option = [this](const char* Label, const char* What, bool bNow, const TCHAR* Tip)
	{
		bool bOn = bNow;
		if (ImGui::Checkbox(Label, &bOn))
		{
			Submit(FeastPageOrder(colony::GatheringAction::Option, 0, What, std::string(), colony::kNoEntity, bOn));
		}
		ColonyHud::Tip(Tip);
	};
	Option("Weddings", "weddings", State.weddings, TEXT("A couple who agree to marry wait for their wedding. Off: they are married on the spot"));
	ImGui::SameLine();
	Option("Harvest suppers", "harvest", State.harvest, TEXT("After a good crop has been brought in"));
	ImGui::SameLine();
	Option("Holidays", "holidays", State.holidays, TEXT("The colony's own days, once a year each"));
	ImGui::SameLine();
	Option("Ask friends along", "guests", State.guests, TEXT("The faction that likes you best is asked to these"));
	for (const std::pair<int, const colony::GatherKind*>& Ahead : Gatherings.holidaysAhead())
	{
		ColonyHud::Text(FString::Printf(TEXT("%s, %s"), *FeastPageText(Ahead.second->label), *FeastPageDay(Ahead.first)));
		ColonyHud::Tip(FeastPageText(Ahead.second->about));
	}

	// ---- The ones before ----
	ColonyHud::Heading(TEXT("How they went"));
	if (State.past.empty())
	{
		ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("None yet."));
		return;
	}
	if (ImGui::BeginChild("##FeastsPast", ImVec2(0.0f, 220.0f * Scale)))
	{
		for (size_t Index = State.past.size(); Index-- > 0;)
		{
			const colony::PastGathering& Each = State.past[Index];
			const bool bHeld = Each.outcome != colony::GatherOutcome::None;
			const TCHAR* const Went = Each.outcome == colony::GatherOutcome::Great ? TEXT("people still bring it up") : Each.outcome == colony::GatherOutcome::Good ? TEXT("a good one")
				: Each.outcome == colony::GatherOutcome::Flat ? TEXT("nothing special") : Each.outcome == colony::GatherOutcome::Sour ? TEXT("it went badly") : TEXT("never held");
			const int64 Ago = Today - Each.at / colony::kSecondsPerDay;
			FString Line = FString::Printf(TEXT("%s, %s: %s."), *FeastPageText(Each.title), Ago <= 0 ? TEXT("today") : *FString::Printf(TEXT("%lld days ago"), Ago), Went);
			if (bHeld)
			{
				Line += FString::Printf(TEXT(" %d people"), Each.people);
				Line += Each.guests > 0 ? FString::Printf(TEXT(" and %d from %s."), Each.guests, *FeastPageFaction(Sim, Each.faction)) : FString(TEXT("."));
			}
			ColonyHud::TextColored(Each.outcome == colony::GatherOutcome::Great ? ColonyHud::Good() : Each.outcome == colony::GatherOutcome::Sour ? ColonyHud::Bad() : ColonyHud::TextMain(), Line);
			for (const std::string& Written : Each.lines)
			{
				ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("    ") + FeastPageText(Written));
			}
		}
	}
	ImGui::EndChild();
}
