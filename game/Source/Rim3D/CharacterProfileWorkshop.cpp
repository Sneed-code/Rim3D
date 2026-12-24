// The Workshop page of the main character's profile (docs/design/workshop-screen.md): every piece of gear that can go to a
// bench at the left; at the right the one picked, what mending it takes and the upgrade parts a gun can have. What it says
// comes from the sim (ColonySim/RepairInfo.h), what it does is RepairGearCommand, FitUpgradeCommand and the bag's PutDown.
#include "CharacterProfileSubsystem.h"

#include "Engine/World.h"

#include <imgui.h>

#include "CharacterProfileCanvas.h"
#include "ColonyHudStyle.h"
#include "ItemIconTile.h"
#include "ItemTooltip.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/RepairInfo.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

#include <string>
#include <vector>

namespace
{
	const TCHAR* CpwPlaceTitle(colony::GearPlace Place)
	{
		switch (Place)
		{
			case colony::GearPlace::Worn: return TEXT("Worn");
			case colony::GearPlace::Weapon: return TEXT("Your weapons");
			case colony::GearPlace::Bag: return TEXT("In your bag");
			case colony::GearPlace::Bench: return TEXT("Waiting for the bench");
			case colony::GearPlace::Storage: return TEXT("In the colony's stores");
			case colony::GearPlace::Ground: return TEXT("On the ground by you");
			default: return TEXT("Elsewhere");
		}
	}

	/** On the character: it has to be put down before a crafter can have it. */
	bool CpwOnYou(colony::GearPlace Place)
	{
		return Place == colony::GearPlace::Worn || Place == colony::GearPlace::Weapon || Place == colony::GearPlace::Bag;
	}

	FString CpwText(const std::string& Value) { return FString(UTF8_TO_TCHAR(Value.c_str())); }

	FString CpwMinutes(float Minutes)
	{
		const int32 Whole = FMath::Max(1, FMath::RoundToInt32(Minutes));
		return Whole >= 90 ? FString::Printf(TEXT("%.1f game hours"), Minutes / 60.0f) : FString::Printf(TEXT("%d game minutes"), Whole);
	}
}

void UCharacterProfileSubsystem::ShowInWorkshop(colony::Entity Item)
{
	WorkshopItem = Item;
	WorkshopAsked = -1;
	OpenPage(ECharacterPage::Workshop);
}

bool UCharacterProfileSubsystem::OrderRepair(colony::Entity Item, bool bRepair, bool bPutDown)
{
	if (Item == colony::kNoEntity || (bPutDown && !SendInventory("PutDown", Item)))
	{
		return false;
	}
	Submit(colony::RepairGearCommand{Item, bRepair});
	return true;
}

bool UCharacterProfileSubsystem::OrderFit(colony::Entity Gun, const FString& Part, bool bFit, bool bPutDown)
{
	if (Gun == colony::kNoEntity || (bPutDown && !SendInventory("PutDown", Gun)))
	{
		return false;
	}
	Submit(colony::FitUpgradeCommand{Gun, std::string(TCHAR_TO_UTF8(*Part)), bFit});
	return true;
}

void UCharacterProfileSubsystem::DrawWorkshop(const FCpCanvas& C, const colony::Sim& Sim, const colony::ThingView& View)
{
	UWorld* World = GetWorld();
	Stats.WorkshopRows = 0;
	Stats.PartCards = 0;
	if (WorkshopAsked != static_cast<int64>(Sim.time().seconds))
	{
		WorkshopAsked = static_cast<int64>(Sim.time().seconds);
		WorkshopGear = colony::workshopGear(Sim, View.id);
		// The piece picked may be gone (or this is the first look): the most worn one of the character's own, else the first.
		const colony::GearEntry* Picked = nullptr;
		const colony::GearEntry* Worst = nullptr;
		for (const colony::GearEntry& Entry : WorkshopGear)
		{
			Picked = Entry.item == WorkshopItem ? &Entry : Picked;
			if (!Worst || (CpwOnYou(Entry.place) && Entry.condition < Worst->condition))
			{
				Worst = &Entry;
			}
		}
		Picked = Picked ? Picked : Worst;
		WorkshopItem = Picked ? Picked->item : colony::kNoEntity;
		WorkshopRepair = Picked ? colony::repairOutlook(Sim, WorkshopItem) : colony::RepairOutlook();
		WorkshopParts = Picked ? colony::fitOutlooks(Sim, WorkshopItem) : std::vector<colony::FitOutlook>();
	}

	// ---- The gear at the left, under a heading for each place it is in.
	const float ListWide = 500.0f;
	C.Panel(CpLeft, CpTop, ListWide, CpBottom - CpTop);
	C.Heading(CpLeft + 16.0f, CpTop + 16.0f, TEXT("Gear"));
	const float RowHigh = 78.0f;
	const colony::GearEntry* Shown = nullptr;
	colony::Entity NewPick = colony::kNoEntity;
	ImGui::SetCursorScreenPos(C.At(CpLeft + 14.0f, CpTop + 50.0f));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
	if (ImGui::BeginChild("##cpwlist", ImVec2((ListWide - 22.0f) * C.S, (CpBottom - CpTop - 62.0f) * C.S)))
	{
		FCpCanvas List = C;
		List.Draw = ImGui::GetWindowDrawList();
		List.Origin = ImGui::GetCursorScreenPos();
		const float W = ListWide - 40.0f;
		float Y = 0.0f;
		bool bFirst = true;
		colony::GearPlace Place = colony::GearPlace::Other;
		for (const colony::GearEntry& Entry : WorkshopGear)
		{
			if (bFirst || Entry.place != Place)
			{
				Y += bFirst ? 0.0f : 10.0f;
				List.Text(2.0f, Y, 18.0f, ColonyHud::TextFaint(), FString(CpwPlaceTitle(Entry.place)).ToUpper());
				Y += 26.0f;
				Place = Entry.place;
				bFirst = false;
			}
			const bool bPicked = Entry.item == WorkshopItem;
			Shown = bPicked ? &Entry : Shown;
			ImGui::PushID(static_cast<int32>(entt::to_integral(Entry.item)));
			const FCpClick Click = CpPress(List, "##cpwgear", 0.0f, Y, W, RowHigh);
			ImGui::PopID();
			List.Fill(0.0f, Y, W, RowHigh, bPicked ? ColonyHud::AccentDark() : CpBoxBg());
			List.Edge(0.0f, Y, W, RowHigh, bPicked || Click.bHovered ? ColonyHud::Accent() : ColonyHud::ButtonBorder(), bPicked ? 2.0f : 1.0f);
			List.Icon(ItemIconTile::Get(World, Entry.def), 8.0f, Y + 7.0f, 64.0f);
			// What it waits for, at the right of the name.
			FString Tag = Entry.repairMarked ? FString(TEXT("repair")) : FString();
			if (Entry.fitOrder.valid())
			{
				Tag += (Tag.IsEmpty() ? TEXT("") : TEXT(", ")) + CpLabel(Sim, Entry.fitOrder).ToLower();
			}
			List.Text(84.0f, Y + 8.0f, 22.0f, ItemTooltip::QualityColor(Entry.quality), List.Fit(CpLabel(Sim, Entry.def), 22.0f, W - 96.0f));
			const FString Quality = CpQuality(Entry.quality);
			List.Text(84.0f, Y + 34.0f, 18.0f, ColonyHud::TextDim(), Entry.condition >= 0.995f ? (Quality.IsEmpty() ? FString(TEXT("Like new")) : Quality + TEXT(", like new"))
				: FString::Printf(TEXT("%s%.0f%%"), Quality.IsEmpty() ? TEXT("") : *(Quality + TEXT(", ")), Entry.condition * 100.0f));
			List.Text(W - 10.0f, Y + 34.0f, 18.0f, ColonyHud::Ember(), Tag, 1.0f);
			List.Bar(84.0f, Y + 60.0f, W - 94.0f, 7.0f, Entry.condition, CpShareColor(Entry.condition));
			if (Click.bLeft)
			{
				NewPick = Entry.item;
			}
			++Stats.WorkshopRows;
			Y += RowHigh + 7.0f;
		}
		ImGui::SetCursorScreenPos(List.At(0.0f, Y));
		ImGui::Dummy(ImVec2(1.0f, 1.0f));
	}
	ImGui::EndChild();
	ImGui::PopStyleVar();

	// ---- The piece picked.
	const float Left = CpLeft + ListWide + 18.0f;
	const float Wide = CpRight - Left;
	C.Panel(Left, CpTop, Wide, CpBottom - CpTop);
	if (!Shown)
	{
		C.Text(Left + Wide * 0.5f, CpTop + 380.0f, 24.0f, ColonyHud::TextFaint(), TEXT("Nothing to mend or upgrade. Weapons and clothes you wear, carry or store show up here."), 0.5f);
	}
	else
	{
		const float In = Left + 24.0f;
		const float InWide = Wide - 48.0f;
		C.Fill(In, CpTop + 22.0f, 132.0f, 132.0f, CpBoxBg());
		C.Edge(In, CpTop + 22.0f, 132.0f, 132.0f, ColonyHud::ButtonBorder());
		C.Icon(ItemIconTile::Get(World, Shown->def), In + 6.0f, CpTop + 28.0f, 120.0f);
		if (CpPress(C, "##cpwpicture", In, CpTop + 22.0f, 132.0f, 132.0f).bHovered)
		{
			ItemTooltip::Show(World, Sim, Shown->item, FString(), CpwPlaceTitle(Shown->place));
		}
		C.Text(In + 156.0f, CpTop + 22.0f, 34.0f, ItemTooltip::QualityColor(Shown->quality), C.Fit(CpLabel(Sim, Shown->def), 34.0f, InWide - 160.0f));
		const FString Quality = CpQuality(Shown->quality);
		C.Text(In + 156.0f, CpTop + 66.0f, 21.0f, ColonyHud::TextDim(), (Quality.IsEmpty() ? FString() : Quality + TEXT(", ")) + FString(CpwPlaceTitle(Shown->place)).ToLower());
		C.Text(In + 156.0f, CpTop + 102.0f, 21.0f, ColonyHud::TextDim(), TEXT("Condition"));
		C.Text(In + 556.0f, CpTop + 102.0f, 21.0f, ColonyHud::TextMain(), FString::Printf(TEXT("%.0f%%"), Shown->condition * 100.0f), 1.0f);
		C.Bar(In + 156.0f, CpTop + 132.0f, 400.0f, 11.0f, Shown->condition, CpShareColor(Shown->condition));
		DrawWorkshopRepair(C, Sim, *Shown, In, CpTop + 182.0f, InWide);
		DrawWorkshopParts(C, Sim, *Shown, In, CpTop + 402.0f, InWide);
	}
	C.Text(CpLeft, 1030.0f, 20.0f, ColonyHud::TextDim(),
		TEXT("Crafters do the work at a bench, with material or parts lying close by it. You get a message when a piece is done."));
	if (NewPick != colony::kNoEntity)
	{
		WorkshopItem = NewPick;
		WorkshopAsked = -1;
	}
}

void UCharacterProfileSubsystem::DrawWorkshopRepair(const FCpCanvas& C, const colony::Sim& Sim, const colony::GearEntry& Entry, float Left, float Top, float Wide)
{
	C.Heading(Left, Top, TEXT("Repair"));
	C.Fill(Left, Top + 32.0f, Wide, 1.0f, ColonyHud::Border());
	const colony::RepairOutlook& Look = WorkshopRepair;
	if (Entry.condition >= 0.995f && !Entry.repairMarked)
	{
		C.Text(Left, Top + 48.0f, 22.0f, ColonyHud::TextDim(), TEXT("Like new. There is nothing to mend."));
		return;
	}
	const auto Line = [&](int32 Row, const TCHAR* Label, const FString& Value)
	{
		C.Text(Left, Top + 46.0f + Row * 30.0f, 21.0f, ColonyHud::TextDim(), Label);
		C.Text(Left + 110.0f, Top + 46.0f + Row * 30.0f, 21.0f, ColonyHud::TextMain(), C.Fit(Value, 21.0f, Wide - 470.0f));
	};
	Line(0, TEXT("Takes"), Look.material.valid() ? FString::Printf(TEXT("%d %s  (%d by the bench)"), Look.count, *CpLabel(Sim, Look.material).ToLower(), Look.near) : FString(TEXT("Nothing")));
	Line(1, TEXT("Where"), CpCap(Look.bench));
	Line(2, TEXT("Who"), Look.worker.empty() ? FString(TEXT("Nobody yet")) : FString::Printf(TEXT("%s, about %s"), *CpwText(Look.worker), *CpwMinutes(Look.minutes)));
	const bool bReady = Look.problem.empty();
	const FString State = bReady ? (Entry.repairMarked ? FString(TEXT("Ordered. It is next when a crafter is free.")) : FString(TEXT("Everything is there: it can start right away.")))
		: (Entry.repairMarked ? FString(TEXT("Ordered, but waiting. ")) : FString()) + CpwText(Look.problem) + TEXT(".");
	C.Text(Left, Top + 144.0f, 21.0f, bReady ? ColonyHud::Good() : ColonyHud::Ember(), State, 0.0f, Wide - 360.0f);

	// The orders at the right.
	const float ButtonLeft = Left + Wide - 330.0f;
	if (Entry.repairMarked)
	{
		if (CpButton(C, "##cpwcancel", ButtonLeft, Top + 48.0f, 330.0f, 46.0f, TEXT("Cancel the repair")))
		{
			OrderRepair(Entry.item, false, false);
		}
	}
	else if (Entry.place == colony::GearPlace::Worn)
	{
		if (CpButton(C, "##cpwworn", ButtonLeft, Top + 48.0f, 330.0f, 46.0f, TEXT("Mend it while wearing it")))
		{
			OrderRepair(Entry.item, true, false);
		}
		if (CpButton(C, "##cpwoff", ButtonLeft, Top + 102.0f, 330.0f, 46.0f, TEXT("Take it off for a crafter")))
		{
			OrderRepair(Entry.item, true, true);
		}
	}
	else if (CpwOnYou(Entry.place))
	{
		if (CpButton(C, "##cpwdown", ButtonLeft, Top + 48.0f, 330.0f, 46.0f, TEXT("Put it down for repair")))
		{
			OrderRepair(Entry.item, true, true);
		}
	}
	else if (CpButton(C, "##cpwrepair", ButtonLeft, Top + 48.0f, 330.0f, 46.0f, TEXT("Repair")))
	{
		OrderRepair(Entry.item, true, false);
	}
}

void UCharacterProfileSubsystem::DrawWorkshopParts(const FCpCanvas& C, const colony::Sim& Sim, const colony::GearEntry& Entry, float Left, float Top, float Wide)
{
	C.Heading(Left, Top, TEXT("Upgrade parts"));
	C.Fill(Left, Top + 32.0f, Wide, 1.0f, ColonyHud::Border());
	if (!Entry.gun)
	{
		C.Text(Left, Top + 48.0f, 22.0f, ColonyHud::TextDim(), TEXT("Only guns take upgrade parts."));
		return;
	}
	C.Text(Left + Wide, Top + 2.0f, 19.0f, ColonyHud::TextDim(), TEXT("One part to a slot, one order at a time. A part stays on for good."), 1.0f);
	// A card for each part; more than fit scroll sideways.
	const float Gap = 10.0f;
	const float High = CpBottom - 18.0f - (Top + 46.0f);
	const float CardWide = (Wide - 4.0f * Gap) / 5.0f;
	ImGui::SetCursorScreenPos(C.At(Left, Top + 46.0f));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
	if (ImGui::BeginChild("##cpwparts", ImVec2(Wide * C.S, High * C.S), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar))
	{
		FCpCanvas Row = C;
		Row.Draw = ImGui::GetWindowDrawList();
		Row.Origin = ImGui::GetCursorScreenPos();
		float X = 0.0f;
		const float H = High - (WorkshopParts.size() > 5 ? 14.0f : 0.0f);
		for (const colony::FitOutlook& Part : WorkshopParts)
		{
			++Stats.PartCards;
			const bool bCan = !Part.fitted && Part.blocker.empty();
			const float In = X + 12.0f;
			const float Room = CardWide - 24.0f;
			Row.Fill(X, 0.0f, CardWide, H, Part.fitted ? ColonyHud::AccentDark() : CpBoxBg());
			Row.Edge(X, 0.0f, CardWide, H, Part.fitted || Part.ordered ? ColonyHud::Accent() : ColonyHud::ButtonBorder(), Part.fitted ? 2.0f : 1.0f);
			Row.Text(In, 8.0f, 17.0f, ColonyHud::TextFaint(), CpCap(Part.slot).ToUpper());
			if (UTexture* Picture = ItemIconTile::Get(GetWorld(), Part.part))
			{
				Row.Icon(Picture, X + (CardWide - 88.0f) * 0.5f, 28.0f, 88.0f, !Part.fitted && !bCan);
			}
			float Y = 122.0f;
			Y += Row.Text(In, Y, 21.0f, bCan || Part.fitted ? ColonyHud::TextMain() : ColonyHud::TextFaint(), CpLabel(Sim, Part.part), 0.0f, Room) + 4.0f;
			for (const std::string& Effect : Part.good)
			{
				Row.Text(In, Y, 18.0f, ColonyHud::Good(), CpwText(Effect));
				Y += 22.0f;
			}
			for (const std::string& Effect : Part.bad)
			{
				Row.Text(In, Y, 18.0f, ColonyHud::Ember(), CpwText(Effect));
				Y += 22.0f;
			}
			Y += 6.0f;
			ImGui::PushID(static_cast<int32>(Part.part.value));
			const FString Name = UTF8_TO_TCHAR(Sim.defs().get(Part.part).defName().c_str());
			if (Part.fitted)
			{
				Row.Text(X + CardWide * 0.5f, H - 40.0f, 21.0f, ColonyHud::Accent(), TEXT("Fitted"), 0.5f);
			}
			else if (!bCan)
			{
				Row.Text(In, Y, 18.0f, ColonyHud::TextFaint(), CpwText(Part.blocker), 0.0f, Room);
			}
			else
			{
				Row.Text(In, Y, 18.0f, ColonyHud::TextDim(), FString::Printf(TEXT("Crafting %d, %d in store"), Part.minSkill, Part.onMap));
				Y += 24.0f;
				const FString State = !Part.problem.empty() ? CpwText(Part.problem) + TEXT(".") : Part.ordered ? FString(TEXT("A crafter does it when free."))
					: FString::Printf(TEXT("Ready: about %s."), *CpwMinutes(Part.minutes));
				Row.Text(In, Y, 18.0f, Part.problem.empty() ? ColonyHud::Good() : ColonyHud::Ember(), State, 0.0f, Room);
				const bool bPutDown = CpwOnYou(Entry.place);
				if (Part.ordered)
				{
					if (CpButton(Row, "##cpwunfit", In, H - 50.0f, Room, 38.0f, TEXT("Cancel"), true, 19.0f))
					{
						OrderFit(Entry.item, Name, false, false);
					}
				}
				else if (CpButton(Row, "##cpwfit", In, H - 50.0f, Room, 38.0f, bPutDown ? TEXT("Put down and fit") : TEXT("Fit it"), Part.onMap > 0, 19.0f))
				{
					OrderFit(Entry.item, Name, true, bPutDown);
				}
			}
			ImGui::PopID();
			X += CardWide + Gap;
		}
		ImGui::SetCursorScreenPos(Row.At(X - Gap - 1.0f, 0.0f));
		ImGui::Dummy(ImVec2(1.0f, 1.0f));
	}
	ImGui::EndChild();
	ImGui::PopStyleVar();
}
