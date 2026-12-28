// The manager windows the Assign tab opens (Outfits, Areas, Medical, Prisoners, Drugs) and the main menu (new colony, load,
// settings, quit), docs/design/ui-layout.md "Screens". They read the sim and send its commands, like the tabs.

#include "ColonyHudSubsystem.h"
#include "DefensePanelSubsystem.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

#include <imgui.h>

#include "ColonyHudStyle.h"
#include "HudIcons.h"
#include "ItemIconTile.h"
#include "JobTitleText.h"

#include "OrdersSubsystem.h"
#include "OverseerSubsystem.h"
#include "SimPicking.h"
#include "SimSubsystem.h"
#include "WorldScreenSubsystem.h"

#include "ColonySim/Apparel.h"
#include "ColonySim/Areas.h"
#include "ColonySim/Bills.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Drugs.h"
#include "ColonySim/GearChoice.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Medicine.h"
#include "ColonySim/OutfitLook.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Surgery.h"
#include "ColonySim/Things.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <map>
#include <string>
#include <vector>

namespace
{
	FString HudScrCapital(const std::string& Text)
	{
		FString Out = UTF8_TO_TCHAR(Text.c_str());
		if (Out.Len() > 0)
		{
			Out[0] = FChar::ToUpper(Out[0]);
		}
		return Out;
	}

	FString HudScrPawnName(const colony::Sim& Sim, const colony::ThingView& View)
	{
		if (const colony::Colonist* Colonist = Sim.colonistOf(View.id))
		{
			const FString Name = UTF8_TO_TCHAR((Colonist->nickName.empty() ? Colonist->firstName : Colonist->nickName).c_str());
			return View.houseGuest ? Name + TEXT(" (guest)") : Name;
		}
		return HudScrCapital(Sim.defs().get(View.def).label());
	}

	int32 HudScrId(colony::Entity Id)
	{
		return static_cast<int32>(entt::to_integral(Id));
	}

	/** Selects a thing in the overseer view and centres on it. */
	void HudScrGoTo(UWorld* World, colony::Entity Thing)
	{
		UOverseerSubsystem* Overseer = World ? World->GetSubsystem<UOverseerSubsystem>() : nullptr;
		if (!Overseer)
		{
			return;
		}
		FSimPick Pick;
		Pick.Kind = ESimPickKind::Thing;
		Pick.Thing = Thing;
		Overseer->Select(Pick);
		Overseer->FocusOnSelection();
	}

	/** The window's place: centred above the bar, `Width` wide. */
	void HudScrPlace(float Scale, float Width)
	{
		const ImGuiViewport* Viewport = ImGui::GetMainViewport();
		const float W = FMath::Min(Width, Viewport->Size.x - 24.0f * Scale);
		ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x * 0.5f, ColonyHud::AboveBar(Viewport, Scale)), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
		ImGui::SetNextWindowSizeConstraints(ImVec2(W, 0.0f), ImVec2(W, Viewport->Size.y * 0.75f));
	}

	/** The title line with a Close button at the right; true when closed. */
	bool HudScrTitle(const FString& Title, float Scale)
	{
		ColonyHud::Title(Title);
		ImGui::SameLine(ImGui::GetContentRegionAvail().x + ImGui::GetCursorPosX() - 90.0f * Scale);
		return ColonyHud::Button(TEXT("Close##screen"), false, ImVec2(90.0f * Scale, 0.0f)) || ImGui::IsKeyPressed(ImGuiKey_Escape, false);
	}

	const TCHAR* const HudScrQualities[] = {TEXT("Awful"), TEXT("Poor"), TEXT("Normal"), TEXT("Good"), TEXT("Excellent"), TEXT("Masterwork"), TEXT("Legendary")};
	const char* const HudScrCareNames[] = {"NoCare", "NoMedicine", "Herbal", "Normal", "Best"};
	const TCHAR* const HudScrCareLabels[] = {TEXT("No care"), TEXT("No medicine"), TEXT("Herbal or worse"), TEXT("Normal or worse"), TEXT("Best")};
	// The prisoner modes the window offers, in PrisonerMode order.
	const TCHAR* const HudScrPrisonerModes[] = {TEXT("No interaction"), TEXT("Reduce resistance"), TEXT("Recruit"), TEXT("Release"), TEXT("Execute"),
		TEXT("Enslave"), TEXT("Reduce will")};
	constexpr int32 HudScrPrisonerModeCount = UE_ARRAY_COUNT(HudScrPrisonerModes);
	const TCHAR* const HudScrPrisonerModeTips[] = {
		TEXT("Wardens only feed it"),
		TEXT("Wardens talk its resistance down, but don't try to recruit it yet"),
		TEXT("Wardens talk its resistance down, then try to win it over to join the colony"),
		TEXT("A warden walks it out and lets it go home"),
		TEXT("A warden kills it"),
		TEXT("Wardens wear its will down to 0, then make it a slave of the colony"),
		TEXT("Wardens wear its will down, but don't enslave it yet")};

	/** Which group of the outfit editor an apparel def goes in, by its outermost layer. */
	FString HudScrApparelGroup(const colony::Def& Def)
	{
		bool bOverhead = false;
		bool bShell = false;
		bool bMiddle = false;
		bool bBelt = false;
		for (size_t Index = 0; Index < Def.count("apparel.layers"); ++Index)
		{
			const std::string Layer = Def.textAt("apparel.layers", Index);
			bOverhead = bOverhead || Layer == "Overhead" || Layer == "EyeCover";
			bShell = bShell || Layer == "Shell";
			bMiddle = bMiddle || Layer == "Middle";
			bBelt = bBelt || Layer == "Belt";
		}
		if (bOverhead)
		{
			return TEXT("Headgear");
		}
		if (bShell)
		{
			return TEXT("Outer layer");
		}
		if (bBelt)
		{
			return TEXT("Belts and packs");
		}
		if (bMiddle)
		{
			return TEXT("Middle layer");
		}
		return TEXT("On the skin");
	}
}

// ---- Dispatch ----------------------------------------------------------------------------------

void UColonyHudSubsystem::DrawScreen(USimSubsystem& Bridge, float Scale)
{
	if (OpenedScreen == EHudScreen::None)
	{
		return;
	}
	// A tab opened from the bar takes the window's place.
	if (GetOpenTab() != EHudTab::None)
	{
		OpenedScreen = EHudScreen::None;
		return;
	}
	switch (OpenedScreen)
	{
		case EHudScreen::Outfits: DrawOutfitsScreen(Bridge, Scale); break;
		case EHudScreen::Areas: DrawAreasScreen(Bridge, Scale); break;
		case EHudScreen::Medical: DrawMedicalScreen(Bridge, Scale); break;
		case EHudScreen::Prisoners: DrawPrisonersScreen(Bridge, Scale); break;
		case EHudScreen::Drugs: DrawDrugsScreen(Bridge, Scale); break;
		case EHudScreen::Defence:
			++Stats.ScreenFrames;
			if (UDefensePanelSubsystem* Defence = GetWorld()->GetSubsystem<UDefensePanelSubsystem>(); Defence && !Defence->DrawWindow(Bridge, Scale))
			{
				OpenedScreen = EHudScreen::None;
			}
			break;
		default: break;
	}
	// Closed with its Close button (or Esc): back to the Assign tab it came from.
	if (OpenedScreen == EHudScreen::None)
	{
		OpenTab(EHudTab::Assign);
	}
}

// ---- Drugs (docs/design/workshop-screen.md "Drug policies") --------------------------------------

namespace
{
	/** "Only if mood is under ...": the limits offered; above 1 is no limit. */
	const float HudScrDrugLimits[] = {1.01f, 0.75f, 0.5f, 0.35f, 0.2f};

	FString HudScrDrugLimit(float Below)
	{
		return Below > 1.0f ? FString(TEXT("Any time")) : FString::Printf(TEXT("Under %.0f%%"), Below * 100.0f);
	}

	bool HudScrDrugLimitPick(const char* Id, float& Below, float Width)
	{
		bool bPicked = false;
		ImGui::SetNextItemWidth(Width);
		if (ImGui::BeginCombo(Id, TCHAR_TO_UTF8(*HudScrDrugLimit(Below))))
		{
			for (const float Limit : HudScrDrugLimits)
			{
				if (ImGui::Selectable(TCHAR_TO_UTF8(*HudScrDrugLimit(Limit)), FMath::Abs(Limit - Below) < 0.005f))
				{
					Below = Limit;
					bPicked = true;
				}
			}
			ImGui::EndCombo();
		}
		return bPicked;
	}

	/** What the policy itself says of a drug, without the colonist's own changes. */
	colony::DrugPolicyEntry HudScrPolicyEntry(const colony::DrugPolicy* Policy, const std::string& Drug)
	{
		colony::DrugPolicyEntry Out;
		Out.drug = Drug;
		if (Policy)
		{
			for (const colony::DrugPolicyEntry& Entry : Policy->entries)
			{
				if (Entry.drug == Drug)
				{
					Out = Entry;
				}
			}
		}
		return Out;
	}

	bool HudScrSameEntry(const colony::DrugPolicyEntry& A, const colony::DrugPolicyEntry& B)
	{
		return A.forAddiction == B.forAddiction && A.forJoy == B.forJoy && A.scheduled == B.scheduled &&
			(!A.scheduled || (FMath::Abs(A.daysFrequency - B.daysFrequency) < 0.01f && FMath::Abs(A.moodBelow - B.moodBelow) < 0.005f && FMath::Abs(A.joyBelow - B.joyBelow) < 0.005f));
	}

	colony::SetDrugPolicyEntryCommand HudScrDrugCommand(colony::Entity Pawn, const colony::DrugPolicyEntry& Entry)
	{
		colony::SetDrugPolicyEntryCommand Command;
		Command.pawn = Pawn;
		Command.drug = Entry.drug;
		Command.forAddiction = Entry.forAddiction;
		Command.forJoy = Entry.forJoy;
		Command.scheduled = Entry.scheduled;
		Command.daysFrequency = Entry.daysFrequency;
		Command.moodBelow = Entry.moodBelow;
		Command.joyBelow = Entry.joyBelow;
		return Command;
	}

	/** Where a colonist stands with drugs, in one line: addictions first, then tolerance. */
	FString HudScrDrugState(const colony::Sim& Sim, const colony::DrugState* State, bool& bBad)
	{
		FString Out;
		bBad = false;
		for (const colony::ChemicalState& Chemical : State ? State->chemicals : std::vector<colony::ChemicalState>())
		{
			const colony::Def* Def = Sim.defs().find("Chemicals", Chemical.chemical);
			const FString Name = UTF8_TO_TCHAR((Def ? Def->label() : Chemical.chemical).c_str());
			if (Chemical.addicted)
			{
				bBad = true;
				Out += FString::Printf(TEXT("%sAddicted to %s (%s, %.0f%% over it)"), Out.IsEmpty() ? TEXT("") : TEXT(".  "), *Name,
					Chemical.need <= 0.0f ? TEXT("in withdrawal") : *FString::Printf(TEXT("need %.0f%% full"), Chemical.need * 100.0f), Chemical.progress * 100.0f);
			}
			else if (Chemical.tolerance >= 0.01f)
			{
				Out += FString::Printf(TEXT("%sTolerance to %s %.0f%%"), Out.IsEmpty() ? TEXT("") : TEXT(".  "), *Name, Chemical.tolerance * 100.0f);
			}
		}
		return Out.IsEmpty() ? FString(TEXT("Clean: no addiction and no tolerance.")) : Out;
	}
}

void UColonyHudSubsystem::OpenDrugs(colony::Entity Pawn)
{
	DrugPawnPicked = Pawn;
	OpenedScreen = EHudScreen::Drugs;
	CloseTabs();
}

bool UColonyHudSubsystem::CopyDrugPolicy(colony::Entity From, colony::Entity To)
{
	const USimSubsystem* Bridge = GetWorld() ? GetWorld()->GetSubsystem<USimSubsystem>() : nullptr;
	const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
	if (!Sim || From == To || !Sim->drugs().eligible(From) || !Sim->drugs().eligible(To))
	{
		return false;
	}
	const colony::DrugState* Found = Sim->drugs().state(From);
	const colony::DrugState State = Found ? *Found : colony::DrugState();  // (a copy: a command while paused steps the sim)
	Submit(colony::SetDrugPolicyCommand{To, State.policy.empty() ? Sim->drugs().rules().defaultPolicy : State.policy});
	for (const colony::DrugPolicyEntry& Entry : State.edits)
	{
		Submit(HudScrDrugCommand(To, Entry));
	}
	return true;
}

void UColonyHudSubsystem::DrawDrugsScreen(USimSubsystem& Bridge, float Scale)
{
	const colony::Sim& Sim = *Bridge.GetSim();
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	HudScrPlace(Scale, 1400.0f * Scale);
	ColonyHud::HoldWidth("##HudDrugs", Scale);
	if (!ImGui::Begin("##HudDrugs", nullptr, ColonyHud::BoxFlags()))
	{
		ImGui::End();
		return;
	}
	++Stats.ScreenFrames;
	if (HudScrTitle(TEXT("Drugs"), Scale))
	{
		OpenedScreen = EHudScreen::None;
	}
	ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("What each colonist takes by themselves. A tick here changes it for this colonist only."));

	// Left: the colonists.
	TArray<colony::Entity> Pawns;
	bool bPickedLives = false;
	const float NameWide = 190.0f * Scale;
	ImGui::BeginGroup();
	for (const colony::ThingView& View : Snapshot.things)
	{
		if (View.category == colony::ThingCategory::Pawn && !View.dead && View.faction == 1 && Sim.colonistOf(View.id) && Sim.drugs().eligible(View.id))
		{
			Pawns.Add(View.id);
			bPickedLives |= View.id == DrugPawnPicked;
		}
	}
	if (!bPickedLives)
	{
		DrugPawnPicked = Pawns.IsEmpty() ? colony::kNoEntity : Pawns[0];
	}
	colony::Entity Picked = DrugPawnPicked;
	for (const colony::Entity Pawn : Pawns)
	{
		const colony::ThingView* View = Snapshot.find(Pawn);
		if (View && ColonyHud::Button(FString::Printf(TEXT("%s##drugpawn%d"), *HudScrPawnName(Sim, *View), HudScrId(Pawn)), Pawn == DrugPawnPicked, ImVec2(NameWide, 0.0f)))
		{
			Picked = Pawn;
		}
	}
	ImGui::EndGroup();
	const colony::Entity Pawn = DrugPawnPicked;
	DrugPawnPicked = Picked;
	if (Pawn == colony::kNoEntity)
	{
		ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("No colonists."));
		ImGui::End();
		return;
	}

	// Right: the policy, how the colonist stands, and a row for every drug.
	const colony::DrugSystem& Drugs = Sim.drugs();
	const colony::DrugState* State = Drugs.state(Pawn);
	const std::string PolicyName = State && !State->policy.empty() ? State->policy : Drugs.rules().defaultPolicy;
	const colony::DrugPolicy* Policy = Drugs.policyNamed(PolicyName);
	const bool bOwnChanges = State && !State->edits.empty();
	// What was clicked: sent once the window is drawn, since a command while paused steps the sim.
	std::vector<colony::Command> Send;
	bool bCopyToAll = false;
	ImGui::SameLine(0.0f, 20.0f * Scale);
	ImGui::BeginGroup();
	ImGui::AlignTextToFramePadding();
	ColonyHud::Text(TEXT("Policy"));
	ImGui::SameLine();
	ImGui::SetNextItemWidth(270.0f * Scale);
	if (ImGui::BeginCombo("##policy", TCHAR_TO_UTF8(*(HudScrCapital(Policy ? Policy->label : PolicyName) + (bOwnChanges ? TEXT(" *") : TEXT(""))))))
	{
		for (const colony::DrugPolicy& Option : Drugs.policies())
		{
			if (ImGui::Selectable(TCHAR_TO_UTF8(*HudScrCapital(Option.label)), Option.defName == PolicyName))
			{
				Send.push_back(colony::SetDrugPolicyCommand{Pawn, Option.defName});
			}
		}
		ImGui::EndCombo();
	}
	ImGui::SameLine();
	ImGui::BeginDisabled(!bOwnChanges);
	if (ColonyHud::Button(TEXT("Undo changes")))
	{
		Send.push_back(colony::SetDrugPolicyCommand{Pawn, PolicyName});
	}
	ImGui::EndDisabled();
	ColonyHud::Tip(TEXT("Back to the policy as it is, without this colonist's own ticks"));
	ImGui::SameLine();
	bCopyToAll = ColonyHud::Button(TEXT("Same for everyone"));
	ColonyHud::Tip(TEXT("Every colonist gets this policy with these ticks"));
	bool bBad = false;
	const FString Standing = HudScrDrugState(Sim, State, bBad);
	ColonyHud::TextColored(bBad ? ColonyHud::Bad() : ColonyHud::TextDim(), Standing);

	const float Limit = 140.0f * Scale;
	if (ImGui::BeginTable("##HudDrugTable", 8, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_ScrollY,
		ImVec2(0.0f, FMath::Min(ImGui::GetMainViewport()->Size.y * 0.5f, ImGui::GetFrameHeightWithSpacing() * (static_cast<float>(Drugs.kinds().size()) + 1.6f)))))
	{
		const struct
		{
			const TCHAR* Label;
			const TCHAR* Tip;
			float Width;
		} Columns[] = {
			{TEXT(""), TEXT(""), 34.0f},
			{TEXT("Drug"), TEXT("In brackets: how many lie on the map"), 230.0f},
			{TEXT("Craving"), TEXT("An addict takes it to keep withdrawal away"), 96.0f},
			{TEXT("For fun"), TEXT("Taken for recreation in free hours, when recreation runs low"), 96.0f},
			{TEXT("On a plan"), TEXT("Taken every so many days, whether they feel like it or not"), 110.0f},
			{TEXT("Every"), TEXT("Days between planned doses"), 180.0f},
			{TEXT("If mood is"), TEXT("A planned dose is skipped while mood is higher than this"), 146.0f},
			{TEXT("If fun is"), TEXT("A planned dose is skipped while recreation is higher than this"), 146.0f},
		};
		for (const auto& Column : Columns)
		{
			ImGui::TableSetupColumn(nullptr, ImGuiTableColumnFlags_WidthFixed, Column.Width * Scale);
		}
		ImGui::TableSetupScrollFreeze(0, 1);
		ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
		for (const auto& Column : Columns)
		{
			ImGui::TableNextColumn();
			ColonyHud::TextColored(ColonyHud::TextDim(), Column.Label);
			ColonyHud::Tip(Column.Tip);
		}
		for (const colony::DrugKind& Kind : Drugs.kinds())
		{
			colony::DrugPolicyEntry Entry = Drugs.entryFor(Pawn, Kind.defName);
			Entry.drug = Kind.defName;
			const bool bOwn = !HudScrSameEntry(Entry, HudScrPolicyEntry(Policy, Kind.defName));
			const bool bMedical = Kind.category == colony::DrugCategory::Medical;
			bool bChanged = false;
			ImGui::PushID(Kind.defName.c_str());
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			if (UTexture* Picture = ItemIconTile::Get(GetWorld(), Kind.def))
			{
				ImGui::Image(ImTextureRef(Picture), ImVec2(ImGui::GetFrameHeight(), ImGui::GetFrameHeight()));
			}
			ImGui::TableNextColumn();
			ImGui::AlignTextToFramePadding();
			ColonyHud::TextColored(bOwn ? ColonyHud::Accent() : ColonyHud::TextMain(),
				FString::Printf(TEXT("%s (%d)"), *HudScrCapital(Sim.defs().get(Kind.def).label()), Sim.jobs().bills().stockOf(Kind.def)));
			ColonyHud::Tip(bMedical ? TEXT("Medical") : Kind.category == colony::DrugCategory::Hard ? TEXT("Hard drug: addictive, and too much at once can kill") : TEXT("Social drug"));
			ImGui::TableNextColumn();
			ImGui::BeginDisabled(Kind.addictiveness <= 0.0f);
			bChanged |= ImGui::Checkbox("##addiction", &Entry.forAddiction);
			ImGui::EndDisabled();
			ImGui::TableNextColumn();
			ImGui::BeginDisabled(bMedical);
			bChanged |= ImGui::Checkbox("##joy", &Entry.forJoy);
			ImGui::EndDisabled();
			ImGui::TableNextColumn();
			bChanged |= ImGui::Checkbox("##scheduled", &Entry.scheduled);
			ImGui::TableNextColumn();
			if (Entry.scheduled)
			{
				const auto Step = [&](const char* Label, float Delta)
				{
					if (ImGui::SmallButton(Label))
					{
						Entry.daysFrequency = FMath::Clamp(Entry.daysFrequency + Delta, 0.5f, 60.0f);
						bChanged = true;
					}
				};
				ImGui::AlignTextToFramePadding();
				Step(" - ", -0.5f);
				ImGui::SameLine();
				ColonyHud::Text(FString::Printf(TEXT("%.1f days"), Entry.daysFrequency));
				ImGui::SameLine();
				Step(" + ", 0.5f);
				ImGui::TableNextColumn();
				bChanged |= HudScrDrugLimitPick("##mood", Entry.moodBelow, Limit);
				ImGui::TableNextColumn();
				bChanged |= HudScrDrugLimitPick("##fun", Entry.joyBelow, Limit);
			}
			ImGui::PopID();
			if (bChanged)
			{
				Send.push_back(HudScrDrugCommand(Pawn, Entry));
			}
		}
		ImGui::EndTable();
	}
	ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Green names differ from the policy. Nobody takes a drug for fun during work hours."));
	ImGui::EndGroup();
	ImGui::End();
	for (colony::Command& Command : Send)
	{
		Submit(std::move(Command));
	}
	if (bCopyToAll)
	{
		for (const colony::Entity Other : Pawns)
		{
			CopyDrugPolicy(Pawn, Other);
		}
	}
}

// ---- Outfits -----------------------------------------------------------------------------------

namespace
{
	/** One slot of an outfit's look: what the top, legwear or coat is drawn as, and its colour. True when picked anew. */
	bool HudScrLookSlot(const colony::DefDatabase& Defs, bool bFemale, colony::LookSlot Slot, const TCHAR* Label, bool bUnderDress, colony::LookPick& Pick, float Scale)
	{
		bool bPicked = false;
		ImGui::PushID(static_cast<int32>(Slot));
		ColonyHud::Text(Label);
		ImGui::SameLine(70.0f * Scale);
		if (bUnderDress)
		{
			ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("under the dress"));
			ImGui::PopID();
			return false;
		}
		const colony::Def* Now = Pick.look.empty() ? nullptr : Defs.find("ClothingLooks", Pick.look);
		ImGui::SetNextItemWidth(150.0f * Scale);
		if (ImGui::BeginCombo("##look", TCHAR_TO_UTF8(Now ? *HudScrCapital(Now->label()) : TEXT("As worn"))))
		{
			if (ImGui::Selectable("As worn", Pick.look.empty()) && !Pick.look.empty())
			{
				Pick.look.clear();
				bPicked = true;
			}
			for (const colony::DefId Id : Defs.idsOfKind("ClothingLooks"))
			{
				const colony::Def& Look = Defs.get(Id);
				if (!colony::lookFits(Defs, Look.defName(), Slot, bFemale))
				{
					continue;
				}
				ImGui::PushID(static_cast<int32>(Id.value));
				if (ImGui::Selectable(TCHAR_TO_UTF8(*HudScrCapital(Look.label())), Look.defName() == Pick.look) && Look.defName() != Pick.look)
				{
					Pick.look = Look.defName();
					bPicked = true;
				}
				ImGui::PopID();
			}
			ImGui::EndCombo();
		}
		const colony::Def* Rules = Defs.find("Rules", "LookRules");
		const int32 Colours = Rules ? colony::lookColourCount(Defs) : 0;
		const auto Dye = [Rules](int32 Colour)
		{
			const std::string Path = "colours." + std::to_string(Colour - 1) + ".color";
			return ImVec4(static_cast<float>(Rules->numberAt(Path.c_str(), 0, 1.0)), static_cast<float>(Rules->numberAt(Path.c_str(), 1, 1.0)),
				static_cast<float>(Rules->numberAt(Path.c_str(), 2, 1.0)), 1.0f);
		};
		ImGui::SameLine();
		const bool bHasDye = Pick.colour > 0 && Pick.colour <= Colours;
		if (ImGui::ColorButton("##dye", bHasDye ? Dye(Pick.colour) : ImVec4(0.0f, 0.0f, 0.0f, 0.0f), ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_AlphaPreviewHalf))
		{
			ImGui::OpenPopup("##dyes");
		}
		ColonyHud::Tip(TEXT("Colour. Empty keeps the garment's own."));
		if (ImGui::BeginPopup("##dyes"))
		{
			if (ColonyHud::Button(TEXT("Own colour"), Pick.colour == 0))
			{
				bPicked = bPicked || Pick.colour != 0;
				Pick.colour = 0;
				ImGui::CloseCurrentPopup();
			}
			for (int32 Colour = 1; Colour <= Colours; ++Colour)
			{
				if (Colour % 6 != 1)
				{
					ImGui::SameLine();
				}
				ImGui::PushID(Colour);
				if (ImGui::ColorButton("##one", Dye(Colour), ImGuiColorEditFlags_NoTooltip))
				{
					bPicked = bPicked || Pick.colour != Colour;
					Pick.colour = static_cast<uint8_t>(Colour);
					ImGui::CloseCurrentPopup();
				}
				ColonyHud::Tip(*HudScrCapital(Rules->text(("colours." + std::to_string(Colour - 1) + ".name").c_str())));
				ImGui::PopID();
			}
			ImGui::EndPopup();
		}
		ImGui::PopID();
		return bPicked;
	}

	/** How the women or the men of an outfit look (docs/design/casual-clothes.md "Looks"). True when picked anew. */
	bool HudScrLook(const colony::DefDatabase& Defs, bool bFemale, colony::OutfitLook& Look, float Scale)
	{
		bool bPicked = false;
		ImGui::PushID(bFemale ? "women" : "men");
		ImGui::BeginGroup();
		ColonyHud::Text(bFemale ? TEXT("Women look like") : TEXT("Men look like"));
		FString Ready = Look.any() ? TEXT("Own mix") : TEXT("What they wear");
		for (const colony::DefId Id : Defs.idsOfKind("LookSets"))
		{
			const colony::Def& Set = Defs.get(Id);
			if ((Set.text("sex") == "Female") == bFemale && Look.any() && colony::lookOfSet(Set) == Look)
			{
				Ready = HudScrCapital(Set.label());
			}
		}
		ImGui::SetNextItemWidth(250.0f * Scale);
		if (ImGui::BeginCombo("##set", TCHAR_TO_UTF8(*Ready)))
		{
			if (ImGui::Selectable("What they wear", !Look.any()) && Look.any())
			{
				Look = colony::OutfitLook{};
				bPicked = true;
			}
			for (const colony::DefId Id : Defs.idsOfKind("LookSets"))
			{
				const colony::Def& Set = Defs.get(Id);
				if ((Set.text("sex") == "Female") != bFemale)
				{
					continue;
				}
				ImGui::PushID(static_cast<int32>(Id.value));
				if (ImGui::Selectable(TCHAR_TO_UTF8(*HudScrCapital(Set.label())), colony::lookOfSet(Set) == Look))
				{
					Look = colony::lookOfSet(Set);
					bPicked = true;
				}
				ImGui::PopID();
			}
			ImGui::EndCombo();
		}
		using colony::LookSlot;
		colony::LookPick& Upper = Look.picks[static_cast<size_t>(LookSlot::Upper)];
		const colony::Def* Top = Upper.look.empty() ? nullptr : Defs.find("ClothingLooks", Upper.look);
		const bool bDress = Top && Top->text("covers") == "Both";
		bPicked = HudScrLookSlot(Defs, bFemale, LookSlot::Upper, TEXT("Top"), false, Upper, Scale) || bPicked;
		bPicked = HudScrLookSlot(Defs, bFemale, LookSlot::Lower, TEXT("Legs"), bDress, Look.picks[static_cast<size_t>(LookSlot::Lower)], Scale) || bPicked;
		bPicked = HudScrLookSlot(Defs, bFemale, LookSlot::Outer, TEXT("Coat"), false, Look.picks[static_cast<size_t>(LookSlot::Outer)], Scale) || bPicked;
		ImGui::EndGroup();
		ImGui::PopID();
		return bPicked;
	}
}

void UColonyHudSubsystem::DrawOutfitsScreen(USimSubsystem& Bridge, float Scale)
{
	const colony::Sim& Sim = *Bridge.GetSim();
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	HudScrPlace(Scale, 1000.0f * Scale);
	ColonyHud::HoldWidth("##HudOutfits", Scale);
	if (!ImGui::Begin("##HudOutfits", nullptr, ColonyHud::BoxFlags()))
	{
		ImGui::End();
		return;
	}
	++Stats.ScreenFrames;
	if (HudScrTitle(TEXT("Outfits"), Scale))
	{
		OpenedScreen = EHudScreen::None;
	}
	ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("What colonists following an outfit may wear. Pick an outfit for each colonist in the Assign tab."));

	// Left: the outfits, a new one and removing one.
	const colony::OutfitPolicy* Policy = Sim.apparel().outfit(OutfitPicked);
	if (!Policy && !Sim.apparel().outfits().empty())
	{
		OutfitPicked = Sim.apparel().outfits().front().id;
		Policy = &Sim.apparel().outfits().front();
	}
	ImGui::BeginGroup();
	for (const colony::OutfitView& Outfit : Snapshot.outfits)
	{
		if (ColonyHud::Button(FString::Printf(TEXT("%s##outfit%u"), UTF8_TO_TCHAR(Outfit.name.c_str()), Outfit.id), Outfit.id == OutfitPicked, ImVec2(200.0f * Scale, 0.0f)))
		{
			OutfitPicked = Outfit.id;
		}
	}
	ImGui::Spacing();
	ImGui::SetNextItemWidth(200.0f * Scale);
	ImGui::InputTextWithHint("##NewOutfit", "New outfit's name", NewName, sizeof(NewName));
	if (ColonyHud::Button(TEXT("Add outfit"), false, ImVec2(200.0f * Scale, 0.0f)) && NewName[0] != 0)
	{
		Submit(colony::AddOutfitCommand{std::string(NewName)});
		NewName[0] = 0;
	}
	if (Policy && Snapshot.outfits.size() > 1 && !Snapshot.outfits.empty() && Policy->id != Snapshot.outfits.front().id)
	{
		if (ColonyHud::Button(TEXT("Remove this outfit"), false, ImVec2(200.0f * Scale, 0.0f)))
		{
			Submit(colony::RemoveOutfitCommand{Policy->id});
		}
		ColonyHud::Tip(TEXT("Colonists who followed it go back to the first outfit"));
	}
	ImGui::EndGroup();

	if (!Policy)
	{
		ImGui::End();
		return;
	}

	// Right: what it allows.
	ImGui::SameLine(0.0f, 20.0f * Scale);
	ImGui::BeginGroup();
	ColonyHud::Heading(UTF8_TO_TCHAR(Policy->name.c_str()));
	colony::EditOutfitCommand Edit;
	Edit.outfit = Policy->id;
	Edit.disallowed = Policy->disallowed;
	Edit.hitPointsMin = Policy->hitPointsMin;
	Edit.hitPointsMax = Policy->hitPointsMax;
	Edit.qualityMin = Policy->qualityMin;
	Edit.qualityMax = Policy->qualityMax;
	bool bChanged = false;

	// Condition: two sliders, sent when let go (while one is dragged it keeps its own value).
	if (!bHpDragging)
	{
		HpDrag[0] = Edit.hitPointsMin * 100.0f;
		HpDrag[1] = Edit.hitPointsMax * 100.0f;
	}
	bool bAnyActive = false;
	ImGui::SetNextItemWidth(200.0f * Scale);
	ImGui::SliderFloat("##hpmin", &HpDrag[0], 0.0f, 100.0f, "Condition from %.0f%%", ImGuiSliderFlags_AlwaysClamp);
	bAnyActive = bAnyActive || ImGui::IsItemActive();
	const bool bMinDone = ImGui::IsItemDeactivatedAfterEdit();
	ImGui::SameLine();
	ImGui::SetNextItemWidth(200.0f * Scale);
	ImGui::SliderFloat("##hpmax", &HpDrag[1], 0.0f, 100.0f, "to %.0f%%", ImGuiSliderFlags_AlwaysClamp);
	bAnyActive = bAnyActive || ImGui::IsItemActive();
	const bool bMaxDone = ImGui::IsItemDeactivatedAfterEdit();
	bHpDragging = bAnyActive;
	if (bMinDone || bMaxDone)
	{
		Edit.hitPointsMin = FMath::Min(HpDrag[0], HpDrag[1]) / 100.0f;
		Edit.hitPointsMax = FMath::Max(HpDrag[0], HpDrag[1]) / 100.0f;
		bChanged = true;
	}
	ColonyHud::Tip(TEXT("Worn-out clothes below the low end are swapped for better ones"));
	int32 QMin = Edit.qualityMin;
	int32 QMax = Edit.qualityMax;
	ColonyHud::Text(TEXT("Quality"));
	ImGui::SameLine();
	ImGui::SetNextItemWidth(150.0f * Scale);
	if (ImGui::BeginCombo("##qmin", TCHAR_TO_UTF8(HudScrQualities[FMath::Clamp(QMin, 0, 6)])))
	{
		for (int32 Q = 0; Q <= 6; ++Q)
		{
			if (ImGui::Selectable(TCHAR_TO_UTF8(HudScrQualities[Q]), Q == QMin))
			{
				Edit.qualityMin = Q;
				Edit.qualityMax = FMath::Max(Q, QMax);
				bChanged = true;
			}
		}
		ImGui::EndCombo();
	}
	ImGui::SameLine();
	ColonyHud::Text(TEXT("to"));
	ImGui::SameLine();
	ImGui::SetNextItemWidth(150.0f * Scale);
	if (ImGui::BeginCombo("##qmax", TCHAR_TO_UTF8(HudScrQualities[FMath::Clamp(QMax, 0, 6)])))
	{
		for (int32 Q = 0; Q <= 6; ++Q)
		{
			if (ImGui::Selectable(TCHAR_TO_UTF8(HudScrQualities[Q]), Q == QMax))
			{
				Edit.qualityMax = Q;
				Edit.qualityMin = FMath::Min(Q, QMin);
				bChanged = true;
			}
		}
		ImGui::EndCombo();
	}

	// Fight gear in the bag (docs/design/armour.md).
	bool bArmourInBag = Policy->armourInBag;
	if (ImGui::Checkbox("Keep armour in the bag, put it on to fight", &bArmourInBag))
	{
		Submit(colony::SetOutfitFightGearCommand{Policy->id, bArmourInBag, Policy->clothesInBag});
	}
	bool bClothesInBag = Policy->clothesInBag;
	if (ImGui::Checkbox("Keep clothes in the bag, put them on to fight (nudists)", &bClothesInBag))
	{
		Submit(colony::SetOutfitFightGearCommand{Policy->id, Policy->armourInBag, bClothesInBag});
	}
	// Changing for better clothes of the same kind (sneed 2026-12-07).
	bool bUpQuality = Policy->upgradeQuality;
	bool bUpMaterial = Policy->upgradeMaterial;
	const bool bQualityTicked = ImGui::Checkbox("Change for better quality", &bUpQuality);
	ImGui::SameLine();
	const bool bMaterialTicked = ImGui::Checkbox("Change for a better material", &bUpMaterial);
	if (bQualityTicked || bMaterialTicked)
	{
		colony::GearChoiceCommand Command;
		Command.action = colony::GearChoiceAction::OutfitUpgrades;
		Command.value = Policy->id;
		Command.flags = (bUpQuality ? 1u : 0u) | (bUpMaterial ? 2u : 0u);
		Submit(Command);
	}

	// How they look, whatever they wear (docs/design/casual-clothes.md "Looks"): armour, warmth and wear stay the worn piece's.
	ColonyHud::Heading(TEXT("Looks"));
	ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Only how clothes look. Armour and helmets always show."));
	for (const bool bFemale : {true, false})
	{
		colony::OutfitLook Look = bFemale ? Policy->women : Policy->men;
		if (HudScrLook(Sim.defs(), bFemale, Look, Scale))
		{
			Submit(colony::SetOutfitLookCommand{Policy->id, bFemale, Look});
		}
		if (bFemale)
		{
			ImGui::SameLine(320.0f * Scale);
		}
	}

	// The apparel, grouped by layer, a tick each.
	std::map<FString, std::vector<colony::DefId>> Groups;
	for (const colony::DefId Id : Sim.defs().idsOfKind("Things"))
	{
		const colony::Def& Def = Sim.defs().get(Id);
		if (Def.has("apparel"))
		{
			Groups[HudScrApparelGroup(Def)].push_back(Id);
		}
	}
	if (ColonyHud::Button(TEXT("Allow all")))
	{
		Edit.disallowed.clear();
		bChanged = true;
	}
	ImGui::SameLine();
	if (ColonyHud::Button(TEXT("Allow none")))
	{
		Edit.disallowed.clear();
		for (const auto& Group : Groups)
		{
			for (const colony::DefId Id : Group.second)
			{
				Edit.disallowed.push_back(Sim.defs().get(Id).defName());
			}
		}
		bChanged = true;
	}
	if (ImGui::BeginChild("##OutfitApparel", ImVec2(640.0f * Scale, ImGui::GetMainViewport()->Size.y * 0.28f), ImGuiChildFlags_Borders))
	{
		for (const auto& Group : Groups)
		{
			ColonyHud::Heading(Group.first);
			int32 Column = 0;
			for (const colony::DefId Id : Group.second)
			{
				const colony::Def& Def = Sim.defs().get(Id);
				const bool bWasAllowed = std::find(Policy->disallowed.begin(), Policy->disallowed.end(), Def.defName()) == Policy->disallowed.end();
				bool bAllowed = bWasAllowed;
				if (Column % 3 != 0)
				{
					ImGui::SameLine(Column % 3 * 205.0f * Scale);
				}
				ImGui::PushID(static_cast<int32>(Id.value));
				if (ImGui::Checkbox(TCHAR_TO_UTF8(*HudScrCapital(Def.label())), &bAllowed))
				{
					auto Found = std::find(Edit.disallowed.begin(), Edit.disallowed.end(), Def.defName());
					if (bAllowed && Found != Edit.disallowed.end())
					{
						Edit.disallowed.erase(Found);
					}
					else if (!bAllowed && Found == Edit.disallowed.end())
					{
						Edit.disallowed.push_back(Def.defName());
					}
					bChanged = true;
				}
				ImGui::PopID();
				++Column;
			}
		}
	}
	ImGui::EndChild();
	ImGui::EndGroup();
	if (bChanged)
	{
		std::sort(Edit.disallowed.begin(), Edit.disallowed.end());
		Edit.disallowed.erase(std::unique(Edit.disallowed.begin(), Edit.disallowed.end()), Edit.disallowed.end());
		Submit(Edit);
	}
	ImGui::End();
}

// ---- Allowed areas -----------------------------------------------------------------------------

void UColonyHudSubsystem::DrawAreasScreen(USimSubsystem& Bridge, float Scale)
{
	const colony::Sim& Sim = *Bridge.GetSim();
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	UOrdersSubsystem* Orders = GetWorld()->GetSubsystem<UOrdersSubsystem>();
	HudScrPlace(Scale, 760.0f * Scale);
	ColonyHud::HoldWidth("##HudAreas", Scale);
	if (!ImGui::Begin("##HudAreas", nullptr, ColonyHud::BoxFlags()))
	{
		ImGui::End();
		return;
	}
	++Stats.ScreenFrames;
	if (HudScrTitle(TEXT("Allowed areas"), Scale))
	{
		OpenedScreen = EHudScreen::None;
		if (Orders && Orders->GetAreaToolArea() != 0)
		{
			Orders->SetAreaTool(0, true);
		}
	}
	ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Paint areas on the map, then limit colonists and animals to one in the Assign tab."));
	if (ImGui::BeginTable("##HudAreasTable", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit))
	{
		for (const colony::AreaView& Area : Snapshot.areas)
		{
			ImGui::PushID(static_cast<int32>(Area.id));
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ColonyHud::Text(UTF8_TO_TCHAR(Area.name.c_str()));
			ImGui::TableNextColumn();
			int32 Limited = 0;
			for (const colony::ThingView& View : Snapshot.things)
			{
				Limited += View.category == colony::ThingCategory::Pawn && View.area == Area.id ? 1 : 0;
			}
			ColonyHud::TextColored(ColonyHud::TextDim(), FString::Printf(TEXT("%u cells, %d limited to it"), Area.cellCount, Limited));
			ImGui::TableNextColumn();
			const bool bPainting = Orders && Orders->GetAreaToolArea() == Area.id && Orders->GetTool() == EOrderTool::PaintArea;
			const bool bErasing = Orders && Orders->GetAreaToolArea() == Area.id && Orders->GetTool() == EOrderTool::EraseArea;
			if (HudIcons::Button(HudIcons::Get(TEXT("area_paint"), ImGui::GetFrameHeight()), TEXT("Paint"), bPainting, ImVec2(0.0f, 0.0f)) && Orders)
			{
				Orders->SetAreaTool(bPainting ? 0 : Area.id, true);
			}
			ColonyHud::Tip(TEXT("Drag rectangles on the map to add them to the area. Right click or Esc stops"));
			ImGui::SameLine();
			if (HudIcons::Button(HudIcons::Get(TEXT("area_erase"), ImGui::GetFrameHeight()), TEXT("Erase"), bErasing, ImVec2(0.0f, 0.0f)) && Orders)
			{
				Orders->SetAreaTool(bErasing ? 0 : Area.id, false);
			}
			ColonyHud::Tip(TEXT("Drag rectangles on the map to take them out of the area"));
			ImGui::TableNextColumn();
			if (AreaPicked == Area.id)
			{
				ColonyHud::TextColored(ColonyHud::Warn(), TEXT("Delete?"));
				ImGui::SameLine();
				if (ColonyHud::Button(TEXT("Yes")))
				{
					Submit(colony::DeleteAreaCommand{Area.id});
					if (Orders && Orders->GetAreaToolArea() == Area.id)
					{
						Orders->SetAreaTool(0, true);
					}
					AreaPicked = 0;
				}
				ImGui::SameLine();
				if (ColonyHud::Button(TEXT("No")))
				{
					AreaPicked = 0;
				}
			}
			else if (ColonyHud::Button(TEXT("Delete")))
			{
				AreaPicked = Area.id;
			}
			ImGui::PopID();
		}
		ImGui::EndTable();
	}
	if (Snapshot.areas.empty())
	{
		ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("No areas yet. Make one, then paint it."));
	}
	ImGui::Spacing();
	// The work square (sneed 2026-12-23): how far from the map's middle people on foot go for work, drawn as a line on the
	// ground in the overseer view (UHorizonSubsystem).
	const int32 MapSide = FMath::Min(Sim.map().width(), Sim.map().height());
	const int32 LeastSide = FMath::Min(Sim.workSquareLeast() * 2, MapSide);
	if (LeastSide < MapSide)
	{
		ColonyHud::Text(TEXT("Work square"));
		ImGui::SameLine();
		const int32 Now = Sim.areas().workHalf() > 0 ? Sim.areas().workHalf() * 2 : MapSide;
		int32 Side = WorkSquareDrag >= 0 ? WorkSquareDrag : Now;
		ImGui::SetNextItemWidth(320.0f * Scale);
		const FString Label = Side >= MapSide ? FString::Printf(TEXT("whole map (%d m)"), MapSide) : FString::Printf(TEXT("%d x %d m"), Side, Side);
		if (ImGui::SliderInt("##WorkSquare", &Side, LeastSide, MapSide, TCHAR_TO_UTF8(*Label), ImGuiSliderFlags_NoInput))
		{
			WorkSquareDrag = FMath::Clamp(FMath::RoundToInt(static_cast<float>(Side) / 20.0f) * 20, LeastSide, MapSide);
		}
		if (ImGui::IsItemDeactivatedAfterEdit() && WorkSquareDrag >= 0)
		{
			Submit(colony::SetWorkSquareCommand{WorkSquareDrag >= MapSide ? 0 : WorkSquareDrag / 2});
			WorkSquareDrag = -1;
		}
		ColonyHud::Tip(TEXT("People on foot only take work inside this square round the middle of the map. The line on the ground shows it. Your own orders, and people given an area you painted, go anywhere"));
		ImGui::Spacing();
	}
	ImGui::SetNextItemWidth(260.0f * Scale);
	ImGui::InputTextWithHint("##NewArea", "New area's name", NewName, sizeof(NewName));
	ImGui::SameLine();
	if (ColonyHud::Button(TEXT("New area")))
	{
		const std::string Name = NewName[0] != 0 ? std::string(NewName) : "Area " + std::to_string(Snapshot.areas.size() + 1);
		Submit(colony::CreateAreaCommand{Name});
		NewName[0] = 0;
	}
	ImGui::End();
}

// ---- Medical -----------------------------------------------------------------------------------

void UColonyHudSubsystem::DrawMedicalScreen(USimSubsystem& Bridge, float Scale)
{
	const colony::Sim& Sim = *Bridge.GetSim();
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	HudScrPlace(Scale, 1150.0f * Scale);
	ColonyHud::HoldWidth("##HudMedical", Scale);
	if (!ImGui::Begin("##HudMedical", nullptr, ColonyHud::BoxFlags()))
	{
		ImGui::End();
		return;
	}
	++Stats.ScreenFrames;
	if (HudScrTitle(TEXT("Medical"), Scale))
	{
		OpenedScreen = EHudScreen::None;
	}
	ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Colonists and prisoners: how they are, the care they get and operations planned for them."));

	// Left: the patients.
	TArray<const colony::ThingView*> Patients;
	for (const colony::ThingView& View : Snapshot.things)
	{
		if (View.category == colony::ThingCategory::Pawn && !View.dead && (Sim.colonistOf(View.id) || View.prisoner))
		{
			Patients.Add(&View);
		}
	}
	bool bPickedFound = false;
	for (const colony::ThingView* View : Patients)
	{
		bPickedFound = bPickedFound || View->id == PatientPicked;
	}
	if (!bPickedFound)
	{
		PatientPicked = Patients.Num() > 0 ? Patients[0]->id : colony::kNoEntity;
	}
	ImGui::BeginGroup();
	if (ImGui::BeginTable("##HudMedicalList", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_ScrollY,
		ImVec2(470.0f * Scale, ImGui::GetMainViewport()->Size.y * 0.45f)))
	{
		for (const colony::ThingView* View : Patients)
		{
			ImGui::PushID(HudScrId(View->id));
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			FString Name = HudScrPawnName(Sim, *View);
			if (View->prisoner)
			{
				Name += TEXT(" (prisoner)");
			}
			if (ImGui::Selectable(TCHAR_TO_UTF8(*Name), View->id == PatientPicked, ImGuiSelectableFlags_AllowDoubleClick, ImVec2(200.0f * Scale, 0.0f)))
			{
				PatientPicked = View->id;
				if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
				{
					HudScrGoTo(GetWorld(), View->id);
				}
			}
			ImGui::TableNextColumn();
			if (View->downed)
			{
				ColonyHud::TextColored(ColonyHud::Bad(), TEXT("Down"));
			}
			else if (View->bleedPerDay > 0.0f)
			{
				ColonyHud::TextColored(ColonyHud::Warn(), FString::Printf(TEXT("Bleeding %.0f%%/day"), View->bleedPerDay * 100.0f));
			}
			else
			{
				ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Up"));
			}
			ImGui::TableNextColumn();
			const int32 Care = FMath::Clamp(static_cast<int32>(Sim.medicine().careOf(View->id)), 0, 4);
			ImGui::SetNextItemWidth(170.0f * Scale);
			if (ImGui::BeginCombo("##care", TCHAR_TO_UTF8(HudScrCareLabels[Care])))
			{
				for (int32 Index = 0; Index < 5; ++Index)
				{
					if (ImGui::Selectable(TCHAR_TO_UTF8(HudScrCareLabels[Index]), Index == Care))
					{
						Submit(colony::SetMedicalCareCommand{View->id, HudScrCareNames[Index]});
					}
				}
				ImGui::EndCombo();
			}
			ColonyHud::Tip(TEXT("The best medicine a doctor may use on them"));
			ImGui::PopID();
		}
		ImGui::EndTable();
	}
	ImGui::EndGroup();

	// Right: the picked patient's health and operations.
	ImGui::SameLine(0.0f, 16.0f * Scale);
	ImGui::BeginGroup();
	colony::HealthReport Report;
	if (PatientPicked != colony::kNoEntity && Sim.healthReport(PatientPicked, Report))
	{
		const colony::ThingView* View = Snapshot.find(PatientPicked);
		ColonyHud::Heading(View ? HudScrPawnName(Sim, *View) + JobTitleText::After(Sim, View->id) : FString(TEXT("Patient")));
		ColonyHud::TextColored(ColonyHud::TextDim(), FString::Printf(TEXT("Pain %.0f%%   Blood lost %.0f%%   Bleeding %.0f%% a day"), Report.pain * 100.0f,
			Report.bloodLoss * 100.0f, Report.bleedPerDay * 100.0f));
		if (ImGui::BeginChild("##HudMedicalReport", ImVec2(600.0f * Scale, ImGui::GetMainViewport()->Size.y * 0.22f), ImGuiChildFlags_Borders))
		{
			if (Report.injuries.empty() && Report.missingParts.empty() && Report.diseases.empty() && Report.addedParts.empty())
			{
				ColonyHud::TextColored(ColonyHud::Good(), TEXT("Healthy"));
			}
			for (const colony::HealthReport::InjuryLine& Line : Report.injuries)
			{
				const ImVec4 Color = Line.permanent ? ColonyHud::TextDim() : (Line.tended ? ColonyHud::TextMain() : ColonyHud::Warn());
				ColonyHud::TextColored(Color, FString::Printf(TEXT("%s: %s%s%s"), *HudScrCapital(Line.part), UTF8_TO_TCHAR(Line.injury.c_str()),
					Line.tended ? TEXT(" (tended)") : TEXT(""), Line.permanent ? TEXT(" (old)") : TEXT("")));
			}
			for (const std::string& Part : Report.missingParts)
			{
				ColonyHud::TextColored(ColonyHud::Bad(), FString::Printf(TEXT("%s: missing"), *HudScrCapital(Part)));
			}
			for (const colony::HealthReport::AddedLine& Line : Report.addedParts)
			{
				ColonyHud::Text(FString::Printf(TEXT("%s: %s (%.0f%%)"), *HudScrCapital(Line.part), UTF8_TO_TCHAR(Line.label.c_str()), Line.efficiency * 100.0f));
			}
			for (const colony::HealthReport::DiseaseLine& Line : Report.diseases)
			{
				if (Line.visible)
				{
					ColonyHud::TextColored(Line.lifeThreatening ? ColonyHud::Bad() : ColonyHud::Warn(), FString::Printf(TEXT("%s (%s), immunity %.0f%%"),
						*HudScrCapital(Line.name), UTF8_TO_TCHAR(Line.stage.c_str()), Line.immunity * 100.0f));
				}
			}
		}
		ImGui::EndChild();

		// Operations planned, and a new one.
		ColonyHud::Heading(TEXT("Operations"));
		const std::vector<colony::OperationLine> Lines = Sim.surgery().lines(PatientPicked);
		if (Lines.empty())
		{
			ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("None planned."));
		}
		for (const colony::OperationLine& Line : Lines)
		{
			ImGui::PushID(static_cast<int32>(Line.id));
			ColonyHud::Text(FString::Printf(TEXT("%s: %s (Medicine %d)"), *HudScrCapital(Line.label), UTF8_TO_TCHAR(Line.part.c_str()), Line.minSkill));
			ImGui::SameLine();
			if (ColonyHud::Button(TEXT("Remove")))
			{
				Submit(colony::RemoveOperationCommand{PatientPicked, Line.id});
			}
			ImGui::PopID();
		}
		ImGui::SetNextItemWidth(420.0f * Scale);
		if (ImGui::BeginCombo("##AddOperation", "Add an operation..."))
		{
			const std::vector<std::string> PartLabels = View ? Sim.health().partLabels(View->def) : std::vector<std::string>();
			for (const colony::SurgeryRecipe& Recipe : Sim.surgery().recipes())
			{
				for (const int Part : Sim.surgery().targets(PatientPicked, Recipe))
				{
					const std::string PartLabel = Part >= 0 && Part < static_cast<int>(PartLabels.size()) ? PartLabels[static_cast<size_t>(Part)] : std::string();
					const FString Label = FString::Printf(TEXT("%s: %s##op%s%d"), *HudScrCapital(Recipe.label), UTF8_TO_TCHAR(PartLabel.c_str()),
						UTF8_TO_TCHAR(Recipe.defName.c_str()), Part);
					if (ImGui::Selectable(TCHAR_TO_UTF8(*Label)))
					{
						Submit(colony::AddOperationCommand{PatientPicked, Recipe.defName, Part});
					}
				}
			}
			ImGui::EndCombo();
		}
		ColonyHud::Tip(TEXT("Operations that can be done on this patient now. A doctor does them in a bed"));
	}
	else
	{
		ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("No patient."));
	}
	ImGui::EndGroup();
	ImGui::End();
}

// ---- Prisoners ---------------------------------------------------------------------------------

void UColonyHudSubsystem::DrawPrisonersScreen(USimSubsystem& Bridge, float Scale)
{
	const colony::Sim& Sim = *Bridge.GetSim();
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	HudScrPlace(Scale, 980.0f * Scale);
	ColonyHud::HoldWidth("##HudPrisoners", Scale);
	if (!ImGui::Begin("##HudPrisoners", nullptr, ColonyHud::BoxFlags()))
	{
		ImGui::End();
		return;
	}
	++Stats.ScreenFrames;
	if (HudScrTitle(TEXT("Prisoners"), Scale))
	{
		OpenedScreen = EHudScreen::None;
	}
	ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Downed enemies are carried to a prison bed by wardens. Here you say what wardens do with them."));
	ColonyHud::Heading(TEXT("Prisoners"));
	int32 Prisoners = 0;
	if (ImGui::BeginTable("##HudPrisonersTable", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit))
	{
		for (const colony::ThingView& View : Snapshot.things)
		{
			if (View.category != colony::ThingCategory::Pawn || View.dead || !View.prisoner)
			{
				continue;
			}
			++Prisoners;
			ImGui::PushID(HudScrId(View.id));
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			const FString Name = HudScrPawnName(Sim, View);
			if (ImGui::Selectable(TCHAR_TO_UTF8(*Name), false, ImGuiSelectableFlags_None, ImVec2(200.0f * Scale, 0.0f)))
			{
				HudScrGoTo(GetWorld(), View.id);
			}
			ColonyHud::Tip(TEXT("Click to go there"));
			ImGui::TableNextColumn();
			ColonyHud::TextColored(ColonyHud::TextDim(), FString::Printf(TEXT("Resistance %.1f  Will %.1f"), View.resistance, View.will));
			ColonyHud::Tip(TEXT("Resistance: wardens talk it down to 0, then a recruit attempt can win the prisoner over.\nWill: wardens wear it down to 0, then the prisoner can be enslaved."));
			ImGui::TableNextColumn();
			const int32 Mode = FMath::Clamp(static_cast<int32>(View.prisonerMode), 0, HudScrPrisonerModeCount - 1);
			ImGui::SetNextItemWidth(220.0f * Scale);
			if (ImGui::BeginCombo("##mode", TCHAR_TO_UTF8(HudScrPrisonerModes[Mode])))
			{
				for (int32 Index = 0; Index < HudScrPrisonerModeCount; ++Index)
				{
					if (ImGui::Selectable(TCHAR_TO_UTF8(HudScrPrisonerModes[Index]), Index == Mode))
					{
						Submit(colony::SetPrisonerModeCommand{View.id, colony::prisonerModeName(static_cast<colony::PrisonerMode>(Index))});
					}
					ColonyHud::Tip(HudScrPrisonerModeTips[Index]);
				}
				ImGui::EndCombo();
			}
			ImGui::TableNextColumn();
			if (View.downed)
			{
				ColonyHud::TextColored(ColonyHud::Warn(), TEXT("Down"));
			}
			ImGui::PopID();
		}
		ImGui::EndTable();
	}
	if (Prisoners == 0)
	{
		ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("No prisoners."));
	}

	// Slaves (docs/design/prisoners.md, Slaves): their suppression, and freeing them.
	ImGui::Spacing();
	ColonyHud::Heading(TEXT("Slaves"));
	int32 Slaves = 0;
	if (ImGui::BeginTable("##HudSlavesTable", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit))
	{
		for (const colony::ThingView& View : Snapshot.things)
		{
			if (View.category != colony::ThingCategory::Pawn || View.dead || !View.slave)
			{
				continue;
			}
			++Slaves;
			ImGui::PushID(HudScrId(View.id));
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			const FString Name = HudScrPawnName(Sim, View);
			if (ImGui::Selectable(TCHAR_TO_UTF8(*Name), false, ImGuiSelectableFlags_None, ImVec2(200.0f * Scale, 0.0f)))
			{
				HudScrGoTo(GetWorld(), View.id);
			}
			ColonyHud::Tip(TEXT("Click to go there"));
			ImGui::TableNextColumn();
			const float Suppression = FMath::Clamp(View.suppression, 0.0f, 1.0f);
			ImGui::PushStyleColor(ImGuiCol_PlotHistogram, Suppression < 0.333f ? ColonyHud::Bad() : (Suppression < 0.5f ? ColonyHud::Warn() : ColonyHud::Good()));
			ImGui::ProgressBar(Suppression, ImVec2(180.0f * Scale, 0.0f), TCHAR_TO_UTF8(*FString::Printf(TEXT("Suppression %d%%"), FMath::RoundToInt32(Suppression * 100.0f))));
			ImGui::PopStyleColor();
			ColonyHud::Tip(TEXT("Falls 16% a day. At 50% a colonist who does warden work holds a short session with the slave, which gives 65% back. You can also order one: select a colonist and right-click the slave. Low suppression: the slaves may rise up, more so when no free colonist is around."));
			ImGui::TableNextColumn();
			if (ColonyHud::Button(TEXT("Emancipate")))
			{
				Submit(colony::SetPrisonerModeCommand{View.id, "Emancipate"});
			}
			ColonyHud::Tip(TEXT("Free the slave: it stays and joins the colony as a colonist"));
			ImGui::SameLine();
			if (ColonyHud::Button(TEXT("Release")))
			{
				Submit(colony::SetPrisonerModeCommand{View.id, "Release"});
			}
			ColonyHud::Tip(TEXT("Free the slave and let it go home"));
			ImGui::TableNextColumn();
			if (View.downed)
			{
				ColonyHud::TextColored(ColonyHud::Warn(), TEXT("Down"));
			}
			ImGui::PopID();
		}
		ImGui::EndTable();
	}
	if (Slaves == 0)
	{
		ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("No slaves. Set a prisoner to Enslave to make one."));
	}
	else
	{
		ColonyHud::TextColored(ColonyHud::TextFaint(), TEXT("Slaves work at 85% speed, can't be drafted and don't do warden, hunting, art or research work."));
	}

	// Beds: mark one for prisoners.
	ImGui::Spacing();
	ColonyHud::Heading(TEXT("Beds"));
	int32 Beds = 0;
	for (const colony::ThingView& View : Snapshot.things)
	{
		const colony::Def& Def = Sim.defs().get(View.def);
		if (View.category != colony::ThingCategory::Building || View.stage != colony::ConstructionStage::Built || !Def.flag("building.bed"))
		{
			continue;
		}
		++Beds;
		ImGui::PushID(HudScrId(View.id));
		bool bPrison = View.prisonBed;
		if (ImGui::Checkbox(TCHAR_TO_UTF8(*FString::Printf(TEXT("%s at %d, %d: for prisoners"), *HudScrCapital(Def.label()),
			FMath::FloorToInt32(View.x), FMath::FloorToInt32(View.y))), &bPrison))
		{
			Submit(colony::SetPrisonBedCommand{View.id, bPrison});
		}
		ImGui::SameLine();
		if (ColonyHud::Button(TEXT("Show")))
		{
			HudScrGoTo(GetWorld(), View.id);
		}
		ImGui::PopID();
	}
	if (Beds == 0)
	{
		ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("No beds built yet. A prison bed should stand in a closed room."));
	}
	ImGui::End();
}

// ---- The main menu -----------------------------------------------------------------------------

void UColonyHudSubsystem::SendPendingNarrator(USimSubsystem& Bridge)
{
	if (bNarratorPending && Bridge.GetSimGeneration() != NarratorGeneration)
	{
		bNarratorPending = false;
		Submit(colony::SetNarratorCommand{TCHAR_TO_UTF8(*NewNarrator), TCHAR_TO_UTF8(*NewDifficulty)});
	}
}

TArray<FString> UColonyHudSubsystem::NewScenarioBiomes(const USimSubsystem& Bridge) const
{
	// The biomes a site may be in: the scenario's `siteBiomes`, else its `biome` (docs/design/new-game.md).
	TArray<FString> Biomes;
	if (const colony::DefDatabase* Defs = Bridge.GetDefs().get())
	{
		if (const colony::Def* Scenario = Defs->find("Scenarios", TCHAR_TO_UTF8(*NewScenario)))
		{
			for (size_t i = 0; i < Scenario->count("siteBiomes"); ++i)
			{
				Biomes.Add(UTF8_TO_TCHAR(Scenario->textAt("siteBiomes", i).c_str()));
			}
			if (Biomes.IsEmpty() && !Scenario->text("biome").empty())
			{
				Biomes.Add(UTF8_TO_TCHAR(Scenario->text("biome").c_str()));
			}
		}
	}
	return Biomes;
}

bool UColonyHudSubsystem::StartNewColony(bool bPickSite)
{
	USimSubsystem* Bridge = GetBridge();
	if (!Bridge)
	{
		return false;
	}
	FSimStartOptions Options = Bridge->GetStartOptions();
	const bool bHome = !bNewRandomWorld && !bPickSite;  // the one home world, whose start is fixed
	if (bHome && bPregameColony && !Options.bTitle && PeopleGeneration == Bridge->GetSimGeneration() && Options.Scenario == NewScenario &&
		Options.Seed == static_cast<uint64>(FMath::Max(NewSeed, 0)) && Options.MapSize == NewMapSize &&
		Options.WorldGenerator == colony::World::kHomeGenerator)
	{
		// Back from the character screens and on again with nothing changed: the colony and the edits as they were.
		EnterPeoplePage(*Bridge, false);
		return true;
	}
	Options.bTitle = false;
	Options.Scenario = NewScenario;
	Options.Seed = static_cast<uint64>(FMath::Max(NewSeed, 0));
	Options.MapSize = NewMapSize;
	Options.Pawns = 0;
	Options.Items = 0;
	Options.bFlatMap = false;
	Options.bInsectLair = true;
	Options.WildAnimals = 100;
	Options.bWorld = true;
	Options.WorldSeed = 0;
	// A random world gets the newest kind there is, whatever the last one had.
	Options.WorldGenerator = bHome ? colony::World::kHomeGenerator : 0;
	Options.WorldWidth = 0;
	Options.WorldHeight = 0;
	Options.WorldStartTile = -1;
	Options.DayMinutes = USimSubsystem::GetSavedDayMinutes();
	bNarratorPending = true;
	NarratorGeneration = Bridge->GetSimGeneration();
	const TArray<FString> Biomes = NewScenarioBiomes(*Bridge);
	if (bPickSite)
	{
		// The world map picks the tile; its "Land here" starts the sim with these options and opens the people page.
		Bridge->SetStartOptions(Options);
		if (UWorldScreenSubsystem* WorldScreen = GetWorld()->GetSubsystem<UWorldScreenSubsystem>())
		{
			WorldScreen->MakeWorld(NewSeed);
			WorldScreen->SetNewGame(Biomes);
			WorldScreen->SetOpen(true);
			bAwaitingLanding = true;
			bMainMenuOpen = false;
			return true;
		}
		return false;
	}
	Bridge->SetSpeed(0);  // held at its first second for the character screen
	const bool bStarted = Bridge->StartSim(Options);
	if (bStarted)
	{
		EnterPeoplePage(*Bridge);
	}
	return bStarted;
}

void UColonyHudSubsystem::DrawMainMenu(USimSubsystem& Bridge)
{
	const ImGui::FScopedContext ScopedContext;
	if (!ScopedContext)
	{
		return;
	}
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	if (Viewport->Size.x <= 0.0f || Viewport->Size.y <= 0.0f)
	{
		return;
	}
	const float Scale = ColonyHud::ViewScale(Viewport);
	ColonyHud::ApplyFrameStyle(Scale);
	++Stats.MainMenuFrames;

	if (MainMenuPage == 3 || MainMenuPage == 4)
	{
		// The people page shows the colony's real 3D people: no veil over them.
		EndTitleCamera();
		DrawPeoplePage(Bridge, Scale);
	}
	else
	{
		// Over a colony made for the people pages (backed out to the scenario), its glade stays behind the veil: ending the
		// people camera there left Unreal's empty default view (sneed 2026-11-30: "it still shows the default ue 5 screen").
		if (!bPregameColony || Bridge.IsTitleBackdrop())
		{
			EndPeopleCamera();
		}
		// The title's own living backdrop (a wild rainforest map) gets a slow camera of its own; over a game in progress
		// the menu shows that game behind it.
		if (Bridge.IsTitleBackdrop())
		{
			UpdateTitleCamera(Bridge);
		}
		else
		{
			EndTitleCamera();
		}
		DrawMenuBackdrop(Bridge, Scale);
		if (MainMenuPage == 0)
		{
			DrawTitlePage(Bridge, Scale);
		}
		else if (MainMenuPage == 1)
		{
			DrawScenarioPage(Bridge, Scale);
		}
		else if (MainMenuPage == 5)
		{
			DrawDebugPage(Scale);
		}
		else
		{
			DrawLoadPage(Bridge, Scale);
		}
	}
	if (bSettingsOpen)
	{
		DrawSettings(Bridge, Scale);
	}
}
