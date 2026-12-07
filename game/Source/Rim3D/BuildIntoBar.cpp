#include "BuildIntoBar.h"

#include "ColonyHudStyle.h"
#include "ColonyHudSubsystem.h"
#include "HudIcons.h"
#include "ItemIconTile.h"
#include "OrdersSubsystem.h"
#include "SimSubsystem.h"

#include "Engine/World.h"

#include <imgui.h>

#include "ColonySim/Construction.h"
#include "ColonySim/Research.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <string>
#include <vector>

namespace
{
	int64 GBuildIntoFrames = 0;
	int64 GBuildIntoMarkFrames = 0;
	int32 GBuildIntoTiles = 0;
	colony::Entity GBuildIntoLast = colony::kNoEntity;

	struct FBuildIntoTile
	{
		colony::DefId Def;
		FString DefName;
		FString Label;
		FString Icon;      // painted icon name, empty: the def's own build icon or photo
		bool bCopy = false;
		FString Locked;    // why it can't be built yet (research), empty when it can
	};

	FString BuildIntoCapital(const std::string& Text)
	{
		FString Out = UTF8_TO_TCHAR(Text.c_str());
		if (!Out.IsEmpty())
		{
			Out[0] = FChar::ToUpper(Out[0]);
		}
		return Out;
	}

	/** Buildable from the Build menu at all (has a menu category, or is a build tool such as the window). */
	bool BuildIntoBuildable(const colony::Def& Def)
	{
		return !Def.text("designationCategory").empty() || Def.text("category") == "BuildTool";
	}

	void BuildIntoTiles(const colony::Sim& Sim, colony::DefId Selected, TArray<FBuildIntoTile>& Out)
	{
		const colony::DefDatabase& Defs = Sim.defs();
		const colony::Def& Old = Defs.get(Selected);
		const auto Add = [&](colony::DefId Id, bool bCopy, const TCHAR* Icon)
		{
			const colony::Def& Def = Defs.get(Id);
			FBuildIntoTile Tile;
			Tile.Def = Id;
			Tile.DefName = UTF8_TO_TCHAR(Def.defName().c_str());
			Tile.Label = bCopy ? FString(TEXT("Build copy")) : BuildIntoCapital(Def.label());
			Tile.Icon = Icon ? FString(Icon) : FString();
			Tile.bCopy = bCopy;
			std::string Why;
			if (!Sim.research().unlocked(Def, Why))
			{
				Tile.Locked = Why.empty() ? FString(TEXT("needs research")) : FString(UTF8_TO_TCHAR(Why.c_str()));
			}
			Out.Add(MoveTemp(Tile));
		};
		if (BuildIntoBuildable(Old))
		{
			Add(Selected, true, nullptr);
		}
		// Everything that goes into it, in def order (doors before autodoors, coolers before vents).
		for (const colony::DefId Id : Defs.idsOfKind("Things"))
		{
			const colony::Def& Def = Defs.get(Id);
			if (Id != Selected && !Def.text("designationCategory").empty() && Sim.construction().canReplace(Id, Selected))
			{
				Add(Id, false, nullptr);
			}
		}
		// A window cut into a wall that takes one (docs/design/windows.md).
		if (Old.flag("building.takesWindow"))
		{
			const colony::DefId Window = Defs.idOf("Things", "WindowTool");
			if (Window.valid())
			{
				Add(Window, false, TEXT("build_windowtool"));
			}
		}
	}

	UTexture* BuildIntoIcon(UWorld* World, const colony::Def& Def, const FBuildIntoTile& Tile, float Size)
	{
		if (!Tile.Icon.IsEmpty())
		{
			if (UTexture* Icon = HudIcons::Get(Tile.Icon, Size))
			{
				return Icon;
			}
		}
		if (UTexture* Icon = HudIcons::Get(TEXT("build_") + Tile.DefName.ToLower(), Size))
		{
			return Icon;
		}
		return ItemIconTile::Get(World, Def.id());
	}
}

namespace BuildIntoBar
{
	int64 FramesDrawn() { return GBuildIntoFrames; }
	int64 MarkFramesDrawn() { return GBuildIntoMarkFrames; }

	void DrawMarks(UWorld* World, USimSubsystem& Bridge, const TArray<colony::Entity>& Selected, float Scale)
	{
		const colony::Sim* Sim = Bridge.GetSim();
		UOrdersSubsystem* Orders = World ? World->GetSubsystem<UOrdersSubsystem>() : nullptr;
		if (!Sim || !Orders || Selected.IsEmpty() || Orders->IsBuildMenuOpen())
		{
			return;
		}
		// What is selected: items and bodies take Allow, chunks take Haul things; buildings and the living take neither.
		TArray<colony::Entity> Allowable;
		TArray<colony::Entity> Haulable;
		int32 Forbidden = 0;
		int32 Marked = 0;
		for (const colony::Entity Thing : Selected)
		{
			const colony::ThingView* View = Bridge.GetCurrentSnapshot().find(Thing);
			if (!View)
			{
				continue;
			}
			const bool bItem = View->category == colony::ThingCategory::Item && View->stackCount > 0;
			const bool bBody = View->category == colony::ThingCategory::Pawn && View->dead;
			if (bItem && View->needsHaulMark)
			{
				Haulable.Add(Thing);
				Marked += View->haulMarked ? 1 : 0;
			}
			else if (bItem || bBody)
			{
				Allowable.Add(Thing);
				Forbidden += View->forbidden ? 1 : 0;
			}
		}
		if (Allowable.IsEmpty() && Haulable.IsEmpty())
		{
			return;
		}
		const ImGuiViewport* Viewport = ImGui::GetMainViewport();
		const float Tile = 84.0f * Scale;
		ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + 8.0f * Scale, ColonyHud::AboveBar(Viewport, Scale)), ImGuiCond_Always, ImVec2(0.0f, 1.0f));
		const ImGuiWindowFlags Flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
			ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoBackground;
		if (!ImGui::Begin("##ThingMarkBar", nullptr, Flags))
		{
			ImGui::End();
			return;
		}
		++GBuildIntoMarkFrames;
		ImDrawList* DrawList = ImGui::GetWindowDrawList();
		const auto TileButton = [&](const char* Id, const TCHAR* IconName, const TCHAR* Label, bool bOn, const ImVec4& Badge, bool bCross, const TCHAR* Tip)
		{
			ImGui::PushID(Id);
			const ImVec2 Min = ImGui::GetCursorScreenPos();
			const ImVec2 Max(Min.x + Tile, Min.y + Tile);
			const bool bClicked = ImGui::InvisibleButton("##mark", ImVec2(Tile, Tile));
			const bool bHovered = ImGui::IsItemHovered();
			DrawList->AddRectFilled(Min, Max, ImGui::GetColorU32(bHovered ? ColonyHud::ButtonHover() : ColonyHud::PanelBg()), 4.0f * Scale);
			DrawList->AddRect(Min, Max, ImGui::GetColorU32(bOn ? ColonyHud::Accent() : ColonyHud::ButtonBorder()), 4.0f * Scale, FMath::Max(1.0f, Scale));
			const float LabelHeight = ImGui::GetTextLineHeight();
			const float IconSize = Tile - LabelHeight - 10.0f * Scale;
			const ImVec2 IconCentre(Min.x + Tile * 0.5f, Min.y + 4.0f * Scale + IconSize * 0.5f);
			if (UTexture* Icon = HudIcons::Get(IconName, IconSize))
			{
				HudIcons::Draw(DrawList, Icon, IconCentre, IconSize);
			}
			// The badge top right: a green tick or a red cross (Allow), a blue ring (Haul things marked).
			const ImVec2 B(Max.x - Tile * 0.2f, Min.y + Tile * 0.2f);
			const float R = Tile * 0.12f;
			const ImU32 BadgeColour = ImGui::GetColorU32(Badge);
			const float Thick = FMath::Max(2.0f, 3.5f * Scale);
			if (bCross)
			{
				DrawList->AddLine(ImVec2(B.x - R, B.y - R), ImVec2(B.x + R, B.y + R), BadgeColour, Thick);
				DrawList->AddLine(ImVec2(B.x - R, B.y + R), ImVec2(B.x + R, B.y - R), BadgeColour, Thick);
			}
			else if (FCString::Strcmp(IconName, TEXT("order_allow")) == 0)
			{
				DrawList->AddLine(ImVec2(B.x - R, B.y), ImVec2(B.x - R * 0.3f, B.y + R * 0.8f), BadgeColour, Thick);
				DrawList->AddLine(ImVec2(B.x - R * 0.3f, B.y + R * 0.8f), ImVec2(B.x + R, B.y - R), BadgeColour, Thick);
			}
			else if (bOn)
			{
				DrawList->AddCircle(B, R, BadgeColour, 24, Thick);
			}
			const FTCHARToUTF8 Utf8(Label);
			const float LabelWidth = ImGui::CalcTextSize(Utf8.Get()).x;
			DrawList->AddText(ImVec2(Min.x + (Tile - LabelWidth) * 0.5f, Max.y - LabelHeight - 3.0f * Scale), ImGui::GetColorU32(ColonyHud::TextMain()), Utf8.Get());
			if (bHovered)
			{
				ImGui::BeginTooltip();
				ImGui::PushTextWrapPos(ImGui::GetFontSize() * 20.0f);
				ImGui::TextColored(ColonyHud::TextMain(), "%s", TCHAR_TO_UTF8(Tip));
				ImGui::PopTextWrapPos();
				ImGui::EndTooltip();
			}
			ImGui::PopID();
			return bClicked;
		};
		bool bFirst = true;
		if (!Allowable.IsEmpty())
		{
			const bool bAllAllowed = Forbidden == 0;
			if (TileButton("allow", TEXT("order_allow"), TEXT("Allow"), bAllAllowed, bAllAllowed ? ImVec4(0.35f, 0.85f, 0.35f, 1.0f) : ImVec4(0.9f, 0.2f, 0.2f, 1.0f), !bAllAllowed,
					bAllAllowed ? TEXT("Allowed: colonists may haul it, use it, eat it or build with it. Click to forbid it.")
								: TEXT("Forbidden: colonists leave it alone. Click to allow it.")))
			{
				for (const colony::Entity Thing : Allowable)
				{
					Orders->SubmitCommand(colony::ThingMarkCommand{Thing, colony::ThingMark::Forbid, bAllAllowed});
				}
			}
			bFirst = false;
		}
		if (!Haulable.IsEmpty())
		{
			if (!bFirst)
			{
				ImGui::SameLine(0.0f, 6.0f * Scale);
			}
			const bool bAllMarked = Marked == Haulable.Num();
			if (TileButton("haul", TEXT("work_hauling"), TEXT("Haul things"), bAllMarked, ImVec4(0.3f, 0.6f, 1.0f, 1.0f), false,
					bAllMarked ? TEXT("Marked: a hauler takes it to a stockpile that accepts it. Click to take the mark off.")
							   : TEXT("Chunks lie where they are. Click to have it hauled to a stockpile that accepts it.")))
			{
				for (const colony::Entity Thing : Haulable)
				{
					Orders->SubmitCommand(colony::ThingMarkCommand{Thing, colony::ThingMark::Haul, !bAllMarked});
				}
			}
		}
		ImGui::End();
	}
	int32 LastTileCount() { return GBuildIntoTiles; }

	void Draw(UWorld* World, USimSubsystem& Bridge, colony::Entity Selected, float Scale)
	{
		const colony::Sim* Sim = Bridge.GetSim();
		const colony::ThingView* View = (Sim && Selected != colony::kNoEntity) ? Bridge.GetCurrentSnapshot().find(Selected) : nullptr;
		// A blueprint or a frame shows the same tiles as the built thing (sneed 2026-12-07: "clicking a blueprint has the same
		// buttons as the thing, plus cancel": its Cancel (C) is with the selection's orders).
		const bool bPlan = View && View->stage != colony::ConstructionStage::Built;
		if (!World || !View || View->category != colony::ThingCategory::Building || (!bPlan && View->faction != 1))
		{
			GBuildIntoLast = colony::kNoEntity;
			return;
		}
		UOrdersSubsystem* Orders = World->GetSubsystem<UOrdersSubsystem>();
		UColonyHudSubsystem* Hud = World->GetSubsystem<UColonyHudSubsystem>();
		TArray<FBuildIntoTile> Tiles;
		BuildIntoTiles(*Sim, View->def, Tiles);
		if (Tiles.IsEmpty() || !Orders)
		{
			GBuildIntoLast = colony::kNoEntity;
			return;
		}
		// Newly picked: any open window on the bar (the Build menu and the rest) closes, so only this bar shows.
		if (GBuildIntoLast != Selected)
		{
			GBuildIntoLast = Selected;
			if (Hud && Hud->GetOpenTab() != EHudTab::None)
			{
				Hud->CloseTabs();
			}
			if (Orders->IsBuildMenuOpen())
			{
				Orders->SetBuildMenuOpen(false);
			}
		}
		// While a building from the bar is in hand the bar stays, as in RimWorld; the Build menu stays shut. The Blueprint
		// tab's box takes the same corner.
		if (Orders->IsBuildMenuOpen() || (Hud && Hud->GetOpenTab() == EHudTab::Blueprint))
		{
			return;
		}

		const ImGuiViewport* Viewport = ImGui::GetMainViewport();
		const float Tile = 84.0f * Scale;
		ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + 8.0f * Scale, ColonyHud::AboveBar(Viewport, Scale)), ImGuiCond_Always, ImVec2(0.0f, 1.0f));
		ImGui::SetNextWindowBgAlpha(0.0f);
		const ImGuiWindowFlags Flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
			ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoBackground;
		if (ImGui::Begin("##BuildIntoBar", nullptr, Flags))
		{
			++GBuildIntoFrames;
			GBuildIntoTiles = Tiles.Num();
			ImDrawList* DrawList = ImGui::GetWindowDrawList();
			const colony::DefId Stuff = View->stuff;
			for (int32 Index = 0; Index < Tiles.Num(); ++Index)
			{
				const FBuildIntoTile& Entry = Tiles[Index];
				const colony::Def& Def = Sim->defs().get(Entry.Def);
				if (Index > 0)
				{
					ImGui::SameLine(0.0f, 6.0f * Scale);
				}
				ImGui::PushID(Index);
				const ImVec2 Min = ImGui::GetCursorScreenPos();
				const ImVec2 Max(Min.x + Tile, Min.y + Tile);
				const bool bClicked = ImGui::InvisibleButton("##tile", ImVec2(Tile, Tile));
				const bool bHovered = ImGui::IsItemHovered();
				const bool bLocked = !Entry.Locked.IsEmpty();
				const bool bInHand = Orders->GetTool() == EOrderTool::Build && Orders->GetBuildDef() == Entry.Def;
				DrawList->AddRectFilled(Min, Max, ImGui::GetColorU32(bLocked ? ColonyHud::Locked() : (bHovered ? ColonyHud::ButtonHover() : ColonyHud::PanelBg())), 4.0f * Scale);
				DrawList->AddRect(Min, Max, ImGui::GetColorU32(bInHand ? ColonyHud::Accent() : ColonyHud::ButtonBorder()), 4.0f * Scale, FMath::Max(1.0f, (bInHand ? 2.0f : 1.0f) * Scale));
				// The picture in the upper part, the name along the bottom.
				const float LabelHeight = ImGui::GetTextLineHeight();
				const float IconSize = Tile - LabelHeight - 10.0f * Scale;
				if (UTexture* Icon = BuildIntoIcon(World, Def, Entry, IconSize))
				{
					HudIcons::Draw(DrawList, Icon, ImVec2(Min.x + Tile * 0.5f, Min.y + 4.0f * Scale + IconSize * 0.5f), IconSize, bLocked);
				}
				if (Entry.bCopy)
				{
					// A small plus in the corner says "another of these".
					if (UTexture* Plus = HudIcons::Get(TEXT("build_copy"), Tile * 0.3f))
					{
						HudIcons::Draw(DrawList, Plus, ImVec2(Max.x - Tile * 0.18f, Min.y + Tile * 0.18f), Tile * 0.3f);
					}
					else
					{
						DrawList->AddText(ImVec2(Max.x - Tile * 0.22f, Min.y + 2.0f * Scale), ImGui::GetColorU32(ColonyHud::Accent()), "+");
					}
				}
				FString Label = Entry.Label;
				const float Room = Tile - 6.0f * Scale;
				if (ImGui::CalcTextSize(TCHAR_TO_UTF8(*Label)).x > Room)
				{
					while (Label.Len() > 1 && ImGui::CalcTextSize(TCHAR_TO_UTF8(*(Label + TEXT("...")))).x > Room)
					{
						Label.LeftChopInline(1);
					}
					Label += TEXT("...");
				}
				const FTCHARToUTF8 Utf8(*Label);
				const float LabelWidth = ImGui::CalcTextSize(Utf8.Get()).x;
				DrawList->AddText(ImVec2(Min.x + (Tile - LabelWidth) * 0.5f, Max.y - LabelHeight - 3.0f * Scale),
					ImGui::GetColorU32(bLocked ? ColonyHud::TextFaint() : ColonyHud::TextMain()), Utf8.Get());
				if (bHovered)
				{
					ImGui::BeginTooltip();
					const FTCHARToUTF8 Name(*BuildIntoCapital(Def.label()));
					ImGui::TextColored(ColonyHud::Accent(), "%s", Name.Get());
					const std::string Description = Def.text("description");
					if (!Description.empty())
					{
						ImGui::PushTextWrapPos(ImGui::GetFontSize() * 20.0f);
						ImGui::TextColored(ColonyHud::TextMain(), "%s", Description.c_str());
						ImGui::PopTextWrapPos();
					}
					if (bLocked)
					{
						const FTCHARToUTF8 Why(*Entry.Locked);
						ImGui::TextColored(ColonyHud::Bad(), "%s", Why.Get());
					}
					else if (!Entry.bCopy && Entry.Icon.IsEmpty())
					{
						ImGui::TextColored(ColonyHud::TextDim(), "Place it over this one: a builder takes it down first.");
					}
					ImGui::EndTooltip();
				}
				if (bClicked && !bLocked)
				{
					// Made of the clicked building's stuff where it can be (a wooden wall gives a wooden door).
					const FString StuffName = Stuff.valid() ? FString(UTF8_TO_TCHAR(Sim->defs().get(Stuff).defName().c_str())) : FString();
					Orders->SelectBuilding(Entry.DefName, StuffName);
				}
				ImGui::PopID();
			}
		}
		ImGui::End();
	}
}
