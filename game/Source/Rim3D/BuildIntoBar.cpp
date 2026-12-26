#include "BuildIntoBar.h"

#include "ColonyHudStyle.h"
#include "ColonyHudSubsystem.h"
#include "HudIcons.h"
#include "ItemIconTile.h"
#include "OrdersSubsystem.h"
#include "SimSubsystem.h"

#include "Engine/World.h"

#include <imgui.h>

#include "ColonySim/BuildPlanner.h"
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
		// A piece of a pre-made building goes only into a wall of such a building: ordinary walls aren't offered star port or
		// robotics parts (sneed 2026-12-25: those are only in Blueprints).
		const bool bOldOfKit = colony::BuildPlanner::blueprintOnly(Defs, Old);
		// Everything that goes into it, in def order (doors before autodoors, coolers before vents).
		for (const colony::DefId Id : Defs.idsOfKind("Things"))
		{
			const colony::Def& Def = Defs.get(Id);
			if (Id != Selected && !Def.text("designationCategory").empty() && Sim.construction().canReplace(Id, Selected) &&
				(!colony::BuildPlanner::blueprintOnly(Defs, Def) || (bOldOfKit && Def.text("designationCategory") == Old.text("designationCategory"))))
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
	int32 LastTileCount() { return GBuildIntoTiles; }

	float TileSize(float Scale)
	{
		return 84.0f * Scale * FMath::Max(1.0f, ColonyHud::TextGrow());
	}

	bool GizmoTile(const FGizmo& Gizmo, float Size, float Scale, int32& Count)
	{
		if (Count++ > 0)
		{
			ImGui::SameLine(0.0f, 6.0f * Scale);
		}
		ImGui::PushID(Gizmo.Id);
		const ImVec2 Min = ImGui::GetCursorScreenPos();
		const ImVec2 Max(Min.x + Size, Min.y + Size);
		const bool bClicked = ImGui::InvisibleButton("##gizmo", ImVec2(Size, Size)) && !Gizmo.bLocked;
		const bool bHovered = ImGui::IsItemHovered();
		ImDrawList* DrawList = ImGui::GetWindowDrawList();
		DrawList->AddRectFilled(Min, Max, ImGui::GetColorU32(Gizmo.bLocked ? ColonyHud::Locked() : (bHovered ? ColonyHud::ButtonHover() : ColonyHud::PanelBg())), 4.0f * Scale);
		DrawList->AddRect(Min, Max, ImGui::GetColorU32(Gizmo.bOn ? ColonyHud::Accent() : ColonyHud::ButtonBorder()), 4.0f * Scale, FMath::Max(1.0f, (Gizmo.bOn ? 2.0f : 1.0f) * Scale));
		// The picture in the upper part, the name along the bottom (RimWorld's gizmo).
		const float TextSize = ImGui::GetFontSize() * 0.78f;
		const float IconSize = Size - TextSize - 10.0f * Scale;
		if (Gizmo.Icon)
		{
			HudIcons::Draw(DrawList, Gizmo.Icon, ImVec2(Min.x + Size * 0.5f, Min.y + 4.0f * Scale + IconSize * 0.5f), IconSize, Gizmo.bLocked);
		}
		if (Gizmo.Corner)
		{
			HudIcons::Draw(DrawList, Gizmo.Corner, ImVec2(Max.x - Size * 0.18f, Min.y + Size * 0.18f), Size * 0.3f);
		}
		// The badge top right: a green tick or a red cross (Allow), a blue ring (Haul things marked).
		const ImVec2 B(Max.x - Size * 0.2f, Min.y + Size * 0.2f);
		const float R = Size * 0.12f;
		const float Thick = FMath::Max(2.0f, 3.5f * Scale);
		switch (Gizmo.Badge)
		{
			case EBadge::Cross:
			{
				const ImU32 Red = ImGui::GetColorU32(ImVec4(0.9f, 0.2f, 0.2f, 1.0f));
				DrawList->AddLine(ImVec2(B.x - R, B.y - R), ImVec2(B.x + R, B.y + R), Red, Thick);
				DrawList->AddLine(ImVec2(B.x - R, B.y + R), ImVec2(B.x + R, B.y - R), Red, Thick);
				break;
			}
			case EBadge::Tick:
			{
				const ImU32 Green = ImGui::GetColorU32(ImVec4(0.35f, 0.85f, 0.35f, 1.0f));
				DrawList->AddLine(ImVec2(B.x - R, B.y), ImVec2(B.x - R * 0.3f, B.y + R * 0.8f), Green, Thick);
				DrawList->AddLine(ImVec2(B.x - R * 0.3f, B.y + R * 0.8f), ImVec2(B.x + R, B.y - R), Green, Thick);
				break;
			}
			case EBadge::Ring:
				DrawList->AddCircle(B, R, ImGui::GetColorU32(ImVec4(0.3f, 0.6f, 1.0f, 1.0f)), 24, Thick);
				break;
			case EBadge::None:
				break;
		}
		// The hotkey letter in the top left corner.
		if (!Gizmo.Key.IsEmpty())
		{
			const FTCHARToUTF8 Key(*Gizmo.Key);
			DrawList->AddText(ImGui::GetFont(), TextSize, ImVec2(Min.x + 4.0f * Scale, Min.y + 2.0f * Scale), ImGui::GetColorU32(ColonyHud::TextDim()), Key.Get());
		}
		FString Label = Gizmo.Label;
		const float Room = Size - 6.0f * Scale;
		const auto Width = [TextSize](const FString& Text) { return ImGui::GetFont()->CalcTextSizeA(TextSize, FLT_MAX, 0.0f, TCHAR_TO_UTF8(*Text)).x; };
		if (Width(Label) > Room)
		{
			while (Label.Len() > 1 && Width(Label + TEXT("...")) > Room)
			{
				Label.LeftChopInline(1);
			}
			Label += TEXT("...");
		}
		const FTCHARToUTF8 Utf8(*Label);
		DrawList->AddText(ImGui::GetFont(), TextSize, ImVec2(Min.x + (Size - Width(Label)) * 0.5f, Max.y - TextSize - 3.0f * Scale),
			ImGui::GetColorU32(Gizmo.bLocked ? ColonyHud::TextFaint() : ColonyHud::TextMain()), Utf8.Get());
		ImGui::PopID();
		return bClicked;  // the tile is the last item: the caller's ImGui::IsItemHovered shows its tooltip
	}

	void DrawMarks(UWorld* World, USimSubsystem& Bridge, const TArray<colony::Entity>& Selected, float Size, float Scale, int32& Count)
	{
		const colony::Sim* Sim = Bridge.GetSim();
		UOrdersSubsystem* Orders = World ? World->GetSubsystem<UOrdersSubsystem>() : nullptr;
		if (!Sim || !Orders || Selected.IsEmpty())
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
		++GBuildIntoMarkFrames;
		const auto Tip = [](const TCHAR* Text)
		{
			if (ImGui::IsItemHovered())
			{
				ImGui::BeginTooltip();
				ImGui::PushTextWrapPos(ImGui::GetFontSize() * 20.0f);
				ImGui::TextColored(ColonyHud::TextMain(), "%s", TCHAR_TO_UTF8(Text));
				ImGui::PopTextWrapPos();
				ImGui::EndTooltip();
			}
		};
		if (!Allowable.IsEmpty())
		{
			const bool bAllAllowed = Forbidden == 0;
			FGizmo Gizmo;
			Gizmo.Id = "allow";
			Gizmo.Icon = HudIcons::Get(TEXT("order_allow"), Size);
			Gizmo.Label = TEXT("Allow");
			Gizmo.bOn = bAllAllowed;
			Gizmo.Badge = bAllAllowed ? EBadge::Tick : EBadge::Cross;
			const bool bClicked = GizmoTile(Gizmo, Size, Scale, Count);
			Tip(bAllAllowed ? TEXT("Allowed: colonists may haul it, use it, eat it or build with it. Click to forbid it.")
							: TEXT("Forbidden: colonists leave it alone. Click to allow it."));
			if (bClicked)
			{
				for (const colony::Entity Thing : Allowable)
				{
					Orders->SubmitCommand(colony::ThingMarkCommand{Thing, colony::ThingMark::Forbid, bAllAllowed});
				}
			}
		}
		if (!Haulable.IsEmpty())
		{
			const bool bAllMarked = Marked == Haulable.Num();
			FGizmo Gizmo;
			Gizmo.Id = "haul";
			Gizmo.Icon = HudIcons::Get(TEXT("work_hauling"), Size);
			Gizmo.Label = TEXT("Haul things");
			Gizmo.bOn = bAllMarked;
			Gizmo.Badge = bAllMarked ? EBadge::Ring : EBadge::None;
			const bool bClicked = GizmoTile(Gizmo, Size, Scale, Count);
			Tip(bAllMarked ? TEXT("Marked: a hauler takes it to a stockpile that accepts it. Click to take the mark off.")
						   : TEXT("Chunks lie where they are. Click to have it hauled to a stockpile that accepts it."));
			if (bClicked)
			{
				for (const colony::Entity Thing : Haulable)
				{
					Orders->SubmitCommand(colony::ThingMarkCommand{Thing, colony::ThingMark::Haul, !bAllMarked});
				}
			}
		}
	}

	namespace
	{
		const colony::ThingView* BuildIntoPicked(USimSubsystem& Bridge, colony::Entity Selected)
		{
			const colony::Sim* Sim = Bridge.GetSim();
			const colony::ThingView* View = (Sim && Selected != colony::kNoEntity) ? Bridge.GetCurrentSnapshot().find(Selected) : nullptr;
			// A blueprint or a frame shows the same tiles as the built thing (sneed 2026-12-07: "clicking a blueprint has the
			// same buttons as the thing, plus cancel": its Cancel (C) is with the selection's orders).
			const bool bPlan = View && View->stage != colony::ConstructionStage::Built;
			if (!View || View->category != colony::ThingCategory::Building || (!bPlan && View->faction != 1))
			{
				return nullptr;
			}
			return View;
		}
	}

	bool BuildCopy(UWorld* World, USimSubsystem& Bridge, colony::Entity Selected)
	{
		const colony::ThingView* View = BuildIntoPicked(Bridge, Selected);
		UOrdersSubsystem* Orders = World ? World->GetSubsystem<UOrdersSubsystem>() : nullptr;
		if (!View || !Orders)
		{
			return false;
		}
		const colony::Sim& Sim = *Bridge.GetSim();
		const colony::Def& Def = Sim.defs().get(View->def);
		std::string Why;
		if (!BuildIntoBuildable(Def) || !Sim.research().unlocked(Def, Why))
		{
			return false;
		}
		const FString StuffName = View->stuff.valid() ? FString(UTF8_TO_TCHAR(Sim.defs().get(View->stuff).defName().c_str())) : FString();
		return Orders->SelectBuilding(UTF8_TO_TCHAR(Def.defName().c_str()), StuffName);
	}

	void DrawInto(UWorld* World, USimSubsystem& Bridge, colony::Entity Selected, float Size, float Scale, int32& Count)
	{
		const colony::ThingView* View = BuildIntoPicked(Bridge, Selected);
		UOrdersSubsystem* Orders = World ? World->GetSubsystem<UOrdersSubsystem>() : nullptr;
		if (!View || !Orders)
		{
			GBuildIntoLast = colony::kNoEntity;
			return;
		}
		const colony::Sim* Sim = Bridge.GetSim();
		TArray<FBuildIntoTile> Tiles;
		BuildIntoTiles(*Sim, View->def, Tiles);
		if (Tiles.IsEmpty())
		{
			GBuildIntoLast = colony::kNoEntity;
			return;
		}
		GBuildIntoLast = Selected;
		++GBuildIntoFrames;
		GBuildIntoTiles = Tiles.Num();
		const colony::DefId Stuff = View->stuff;
		for (int32 Index = 0; Index < Tiles.Num(); ++Index)
		{
			const FBuildIntoTile& Entry = Tiles[Index];
			const colony::Def& Def = Sim->defs().get(Entry.Def);
			const bool bLocked = !Entry.Locked.IsEmpty();
			FGizmo Gizmo;
			const FTCHARToUTF8 IdText(*FString::Printf(TEXT("into%d"), Index));
			Gizmo.Id = IdText.Get();
			Gizmo.Icon = BuildIntoIcon(World, Def, Entry, Size);
			Gizmo.Label = Entry.Label;
			Gizmo.Key = Entry.bCopy ? FString(TEXT("T")) : FString();
			Gizmo.bOn = Orders->GetTool() == EOrderTool::Build && Orders->GetBuildDef() == Entry.Def;
			Gizmo.bLocked = bLocked;
			Gizmo.Corner = Entry.bCopy ? HudIcons::Get(TEXT("build_copy"), Size * 0.3f) : nullptr;
			const bool bClicked = GizmoTile(Gizmo, Size, Scale, Count);
			if (ImGui::IsItemHovered())
			{
				ImGui::BeginTooltip();
				const FTCHARToUTF8 Name(*(Entry.bCopy ? FString(TEXT("Build copy (T): ")) + BuildIntoCapital(Def.label()) : BuildIntoCapital(Def.label())));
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
			if (bClicked)
			{
				// Made of the clicked building's stuff where it can be (a wooden wall gives a wooden door).
				const FString StuffName = Stuff.valid() ? FString(UTF8_TO_TCHAR(Sim->defs().get(Stuff).defName().c_str())) : FString();
				Orders->SelectBuilding(Entry.DefName, StuffName);
			}
		}
	}
}
