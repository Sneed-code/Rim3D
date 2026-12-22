// The details of one bill, in a window beside the bills panel (docs/design/workshop-screen.md "Bill details"): who may do
// it, from how far the ingredients come, where the products go, what an "until you have" bill counts and when it starts
// again, and which ingredients it may use. Everything goes to the sim as one SetBillOptionsCommand.
#include "PanelsSubsystem.h"

#include "Engine/World.h"

#include <imgui.h>

#include "ColonyHudStyle.h"
#include "SimSubsystem.h"

#include "ColonySim/Bills.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

#include <algorithm>
#include <string>
#include <vector>

namespace
{
	FString BillDetCapital(const std::string& Text)
	{
		FString Out = UTF8_TO_TCHAR(Text.c_str());
		if (Out.Len() > 0)
		{
			Out[0] = FChar::ToUpper(Out[0]);
		}
		return Out;
	}

	FString BillDetZone(const colony::Snapshot& Snapshot, uint32 Zone)
	{
		for (const colony::ZoneView& View : Snapshot.zones)
		{
			if (View.id == Zone)
			{
				return FString::Printf(TEXT("Stockpile zone %u (%u cells)"), Zone, View.cellCount);
			}
		}
		return FString::Printf(TEXT("Stockpile zone %u (gone)"), Zone);
	}

	/** A pick of one stockpile, or none (`NoneLabel`). True when another was picked. */
	bool BillDetZonePick(const char* Id, const colony::Snapshot& Snapshot, const TCHAR* NoneLabel, uint32& Zone, float Width)
	{
		bool bPicked = false;
		ImGui::SetNextItemWidth(Width);
		const FString Shown = Zone == 0 ? FString(NoneLabel) : BillDetZone(Snapshot, Zone);
		if (ImGui::BeginCombo(Id, TCHAR_TO_UTF8(*Shown)))
		{
			if (ImGui::Selectable(TCHAR_TO_UTF8(NoneLabel), Zone == 0) && Zone != 0)
			{
				Zone = 0;
				bPicked = true;
			}
			for (const colony::ZoneView& View : Snapshot.zones)
			{
				const uint32 Which = View.id;
				if (ImGui::Selectable(TCHAR_TO_UTF8(*BillDetZone(Snapshot, Which)), Which == Zone) && Which != Zone)
				{
					Zone = Which;
					bPicked = true;
				}
			}
			ImGui::EndCombo();
		}
		return bPicked;
	}

	/** "- 5 +" with a wider step beside each when `Big` is above 0. True when it changed. */
	bool BillDetStepper(const char* Id, int32& Value, int32 Low, int32 High, int32 Big = 0)
	{
		const int32 Before = Value;
		const auto Step = [&](const char* Label, int32 Delta)
		{
			if (ImGui::SmallButton(Label))
			{
				Value = FMath::Clamp(Value + Delta, Low, High);
			}
			ImGui::SameLine();
		};
		ImGui::PushID(Id);
		if (Big > 0)
		{
			Step("-10", -Big);
		}
		Step(" - ", -1);
		ColonyHud::Text(FString::FromInt(Before));
		ImGui::SameLine();
		Step(" + ", 1);
		if (Big > 0)
		{
			Step("+10", Big);
		}
		ImGui::NewLine();
		ImGui::PopID();
		return Value != Before;
	}

	const float BillDetRadii[] = {0.0f, 3.0f, 5.0f, 10.0f, 15.0f, 20.0f, 30.0f, 50.0f, 100.0f};

	FString BillDetRadius(float Radius)
	{
		return Radius <= 0.0f ? FString(TEXT("Anywhere on the map")) : FString::Printf(TEXT("Within %.0f m of the bench"), Radius);
	}
}

void UPanelsSubsystem::DrawBillDetails(USimSubsystem& Bridge, const colony::ThingView& View, const colony::BillView& Bill, float Left, float Top, float Scale)
{
	const colony::Sim& Sim = *Bridge.GetSim();
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	const colony::BillSystem& Bills = Sim.jobs().bills();
	const colony::Recipe* Recipe = Bills.recipe(Bill.recipe);
	if (!Recipe)
	{
		return;
	}
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	const float Width = FMath::Min(640.0f * Scale, FMath::Max(360.0f * Scale, Viewport->Size.x - Left));
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Left, Viewport->Pos.y + Top), ImGuiCond_Always, ImVec2(0.0f, 0.0f));
	ImGui::SetNextWindowSizeConstraints(ImVec2(Width, 0.0f), ImVec2(Width, FMath::Max(240.0f * Scale, Viewport->Size.y - Top - 90.0f * Scale)));
	colony::BillView Edit = Bill;
	// A stockpile taken away since: back to none, or the sim would refuse every other change with it.
	const auto Gone = [&Snapshot](uint32 Zone)
	{
		return std::none_of(Snapshot.zones.begin(), Snapshot.zones.end(), [Zone](const colony::ZoneView& Entry) { return Entry.id == Zone; });
	};
	Edit.storeZone = Gone(Edit.storeZone) ? 0 : Edit.storeZone;
	Edit.countZone = Gone(Edit.countZone) ? 0 : Edit.countZone;
	bool bChanged = false;
	bool bClose = false;
	if (ImGui::Begin("##PanelsBillDetails", nullptr, ColonyHud::BoxFlags() & ~ImGuiWindowFlags_NoScrollbar))
	{
		++Stats.BillDetailFrames;
		const float Field = ImGui::GetContentRegionAvail().x;
		ColonyHud::Heading(BillDetCapital(Recipe->label.empty() ? Recipe->defName : Recipe->label));
		ImGui::SameLine(Field - 70.0f * Scale);
		bClose = ColonyHud::Button(TEXT("Close##bill"));

		// Who: the skill range.
		if (!Recipe->skill.empty())
		{
			const FString Skill = UTF8_TO_TCHAR(Recipe->skill.c_str());
			ColonyHud::TextColored(ColonyHud::TextDim(), FString::Printf(TEXT("Only for workers with %s"), *Skill));
			ImGui::AlignTextToFramePadding();
			ColonyHud::Text(TEXT("from"));
			ImGui::SameLine();
			bChanged |= BillDetStepper("##min", Edit.skillMin, 0, Edit.skillMax);
			ImGui::AlignTextToFramePadding();
			ColonyHud::Text(TEXT("up to"));
			ImGui::SameLine();
			bChanged |= BillDetStepper("##max", Edit.skillMax, Edit.skillMin, 20);
			if (Recipe->minSkill > Bill.skillMax)
			{
				ColonyHud::TextColored(ColonyHud::Bad(), FString::Printf(TEXT("Nobody can: it takes %s %d."), *Skill, Recipe->minSkill));
			}
			ImGui::Spacing();
		}

		// From how far.
		ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Take ingredients from"));
		ImGui::SetNextItemWidth(Field);
		if (ImGui::BeginCombo("##radius", TCHAR_TO_UTF8(*BillDetRadius(Bill.radius))))
		{
			for (const float Radius : BillDetRadii)
			{
				if (ImGui::Selectable(TCHAR_TO_UTF8(*BillDetRadius(Radius)), FMath::Abs(Radius - Bill.radius) < 0.5f))
				{
					Edit.radius = Radius;
					bChanged = true;
				}
			}
			ImGui::EndCombo();
		}

		// Where to.
		ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Bring what is made to"));
		bChanged |= BillDetZonePick("##store", Snapshot, TEXT("The best stockpile for it"), Edit.storeZone, Field);

		// An "until you have" bill: what it counts, and when it starts again.
		if (Bill.mode == colony::BillMode::UntilHave)
		{
			ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Count what lies in"));
			bChanged |= BillDetZonePick("##count", Snapshot, TEXT("The whole map"), Edit.countZone, Field);
			bool bWaits = Bill.unpauseAt > 0;
			if (ImGui::Checkbox("Rest once there are enough", &bWaits))
			{
				Edit.unpauseAt = bWaits ? FMath::Max(1, Bill.count / 2) : 0;
				bChanged = true;
			}
			ColonyHud::Tip(TEXT("Off: one is made as soon as one is missing. On: it stops at the full count and starts again only when the stock has fallen low"));
			if (Bill.unpauseAt > 0)
			{
				ImGui::AlignTextToFramePadding();
				ColonyHud::Text(TEXT("Start again under"));
				ImGui::SameLine();
				bChanged |= BillDetStepper("##unpause", Edit.unpauseAt, 1, FMath::Max(1, Bill.count), 10);
			}
		}
		ImGui::Spacing();

		// Which ingredients.
		std::vector<colony::DefId> Items;
		for (const colony::RecipeIngredient& Ingredient : Recipe->ingredients)
		{
			Items.insert(Items.end(), Ingredient.items.begin(), Ingredient.items.end());
		}
		const auto ById = [](colony::DefId A, colony::DefId B) { return A.value < B.value; };
		std::sort(Items.begin(), Items.end(), ById);
		Items.erase(std::unique(Items.begin(), Items.end()), Items.end());
		if (Items.size() > 1)
		{
			ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Ingredients it may use"));
			ImGui::SameLine(Field - 210.0f * Scale);
			if (ColonyHud::Button(TEXT("All##ing"), false, ImVec2(100.0f * Scale, 0.0f)))
			{
				Edit.disallowed.clear();
				bChanged = true;
			}
			ImGui::SameLine();
			if (ColonyHud::Button(TEXT("None##ing"), false, ImVec2(100.0f * Scale, 0.0f)))
			{
				Edit.disallowed = Items;
				bChanged = true;
			}
			std::sort(Items.begin(), Items.end(), [&Sim](colony::DefId A, colony::DefId B) { return Sim.defs().get(A).label() < Sim.defs().get(B).label(); });
			const int32 Rows = FMath::DivideAndRoundUp(static_cast<int32>(Items.size()), 2);
			const float High = FMath::Min(Rows * ImGui::GetFrameHeightWithSpacing() + 12.0f * Scale, 300.0f * Scale);
			if (ImGui::BeginChild("##BillIngredients", ImVec2(0.0f, High), ImGuiChildFlags_Borders))
			{
				if (ImGui::BeginTable("##BillIngredientTable", 2, ImGuiTableFlags_SizingStretchSame))
				{
					for (const colony::DefId Item : Items)
					{
						const auto Found = std::find(Edit.disallowed.begin(), Edit.disallowed.end(), Item);
						bool bAllowed = Found == Edit.disallowed.end();
						ImGui::TableNextColumn();
						ImGui::PushID(static_cast<int32>(Item.value));
						if (ImGui::Checkbox(TCHAR_TO_UTF8(*BillDetCapital(Sim.defs().get(Item).label())), &bAllowed))
						{
							if (bAllowed)
							{
								Edit.disallowed.erase(Found);
							}
							else
							{
								Edit.disallowed.push_back(Item);
							}
							bChanged = true;
						}
						ImGui::PopID();
					}
					ImGui::EndTable();
				}
			}
			ImGui::EndChild();
			const bool bNone = std::all_of(Items.begin(), Items.end(), [&Bill](colony::DefId Item)
				{ return std::find(Bill.disallowed.begin(), Bill.disallowed.end(), Item) != Bill.disallowed.end(); });
			if (bNone)
			{
				ColonyHud::TextColored(ColonyHud::Bad(), TEXT("Nothing is allowed, so nobody can do this bill."));
			}
		}
	}
	ImGui::End();
	if (bChanged)
	{
		SetBillOptions(View.id, Edit);
	}
	if (bClose)
	{
		DetailsBill = 0;
	}
}
