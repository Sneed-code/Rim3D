// The gun range's spawn menu (sneed 2026-12-08, docs/design/gun-range.md "Spawn menu"): B opens a window of every
// building there is, A to Z down the columns, an X by the ones still drawn from stand-in shapes (no model of their own).
// A click picks one up as a ghost under the cursor, like a plan; a click on the ground builds it at once. To see what
// things look like, how they sit in the world, and what is still missing.
#include "OrdersSubsystem.h"

#include "Engine/World.h"

#include <imgui.h>

#include "BuildingSubsystem.h"
#include "ColonyHudStyle.h"
#include "ColonyHudSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/BuildPlanner.h"
#include "ColonySim/Sim.h"

#include <string>
#include <vector>

namespace
{
	/** The window's share of the screen, and the width a column wants (pixels at 1080p). */
	constexpr float SmWidthShare = 0.82f;
	constexpr float SmHeightShare = 0.72f;
	constexpr float SmColumnWidth = 230.0f;
}

void UOrdersSubsystem::SetSpawnMenuOpen(bool bOpen)
{
	if (bOpen == bSpawnMenuOpen)
	{
		return;
	}
	bSpawnMenuOpen = bOpen;
	if (bInstantBuild)
	{
		CancelTool();
	}
	if (bOpen)
	{
		SetBuildMenuOpen(false);
		ReadSpawnEntries();
	}
}

int32 UOrdersSubsystem::GetSpawnMenuMissing() const
{
	int32 Missing = 0;
	for (const FSpawnEntry& Entry : SpawnEntries)
	{
		Missing += Entry.bModel ? 0 : 1;
	}
	return Missing;
}

void UOrdersSubsystem::ReadSpawnEntries()
{
	SpawnEntries.Reset();
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim())
	{
		return;
	}
	const colony::Sim& Sim = *Bridge->GetSim();
	const UBuildingSubsystem* Buildings = GetWorld() ? GetWorld()->GetSubsystem<UBuildingSubsystem>() : nullptr;
	for (const colony::BuildMenuEntry& Entry : colony::BuildPlanner(Sim).spawnable())
	{
		FSpawnEntry Row;
		Row.DefName = UTF8_TO_TCHAR(Entry.defName.c_str());
		Row.Label = UTF8_TO_TCHAR(Entry.label.c_str());
		Row.SizeX = Entry.sizeX;
		Row.SizeY = Entry.sizeY;
		Row.bModel = Buildings && Buildings->HasModel(Sim.defs().idOf("Things", Entry.defName));
		SpawnEntries.Add(MoveTemp(Row));
	}
}

bool UOrdersSubsystem::SelectInstantBuilding(const FString& DefName)
{
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim())
	{
		return false;
	}
	const FSpawnEntry* Row = SpawnEntries.FindByPredicate([&DefName](const FSpawnEntry& Entry) { return Entry.DefName == DefName; });
	const colony::DefId Id = Bridge->GetSim()->defs().idOf("Things", TCHAR_TO_UTF8(*DefName));
	if (!Row || !Id.valid())
	{
		return false;
	}
	bDragging = false;
	MoveThing = colony::kNoEntity;
	Tool = EOrderTool::Build;
	BuildDef = Id;
	BuildStuff = colony::DefId();  // built as the def stands (SpawnThingCommand takes no stuff)
	BuildShape = colony::DragShape::Single;
	BuildRot = colony::Rot4::North;
	PlanSignature = 0;
	bInstantBuild = true;
	InstantSizeX = Row->SizeX;
	InstantSizeY = Row->SizeY;
	Say(FString::Printf(TEXT("%s: click to build it (R turns it, right click puts it down)"), *Row->Label));
	return true;
}

void UOrdersSubsystem::DrawSpawnMenu(USimSubsystem& Bridge, float Scale)
{
	(void)Bridge;
	// Shut once the build screen it lives on closes (Esc, B, the overseer view, death).
	const UProtagonistSubsystem* Protagonist = GetWorld() ? GetWorld()->GetSubsystem<UProtagonistSubsystem>() : nullptr;
	if (!Protagonist || !Protagonist->IsBuildUiOpen())
	{
		SetSpawnMenuOpen(false);
		return;
	}
	if (IsInstantBuilding())
	{
		return;  // placing one: the list waits behind the ghost
	}
	if (SpawnEntries.IsEmpty())
	{
		ReadSpawnEntries();
	}
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	const ImVec2 Size(Viewport->Size.x * SmWidthShare, Viewport->Size.y * SmHeightShare);
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x * 0.5f, Viewport->Pos.y + Viewport->Size.y * 0.47f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSize(Size, ImGuiCond_Always);
	const ImGuiWindowFlags Flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav;
	ImGui::PushStyleColor(ImGuiCol_WindowBg, ColonyHud::PanelBg());
	ImGui::PushStyleColor(ImGuiCol_Border, ColonyHud::Border());
	if (ImGui::Begin("##SpawnMenu", nullptr, Flags))
	{
		const int32 Missing = GetSpawnMenuMissing();
		ColonyHud::Title(TEXT("Spawn"));
		ImGui::SameLine();
		ColonyHud::TextColored(ColonyHud::TextDim(), FString::Printf(TEXT("%d buildings, %d without a model (X).  Click one, then click the ground.  R turns, right click puts it down, Esc closes."),
			SpawnEntries.Num(), Missing));
		TArray<const FSpawnEntry*> Shown;
		for (const FSpawnEntry& Entry : SpawnEntries)
		{
			Shown.Add(&Entry);
		}
		ImGui::Separator();
		if (ImGui::BeginChild("##SpawnList", ImVec2(0.0f, 0.0f), false))
		{
			// A to Z down each column, then the next column to the right; the list scrolls down through all of them.
			const float Avail = ImGui::GetContentRegionAvail().x;
			const int32 Columns = FMath::Clamp(FMath::FloorToInt32(Avail / (SmColumnWidth * Scale)), 1, 12);
			const int32 Rows = FMath::Max(1, (Shown.Num() + Columns - 1) / Columns);
			const float ColumnWidth = Avail / Columns;
			const float RowHeight = ImGui::GetFrameHeight() + 2.0f * Scale;
			const ImVec2 Origin = ImGui::GetCursorPos();
			ImGui::PushStyleColor(ImGuiCol_Button, ColonyHud::ButtonBg());
			ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ColonyHud::AccentHover());
			ImGui::PushStyleColor(ImGuiCol_ButtonActive, ColonyHud::AccentDark());
			ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.0f, 0.5f));
			FString Picked;
			for (int32 Index = 0; Index < Shown.Num(); ++Index)
			{
				const FSpawnEntry& Entry = *Shown[Index];
				const int32 Column = Index / Rows;
				const int32 Row = Index % Rows;
				ImGui::SetCursorPos(ImVec2(Origin.x + Column * ColumnWidth, Origin.y + Row * RowHeight));
				ImGui::PushID(Index);
				const FString Text = Entry.bModel ? FString::Printf(TEXT("   %s"), *Entry.Label) : FString::Printf(TEXT("X  %s"), *Entry.Label);
				ImGui::PushStyleColor(ImGuiCol_Text, Entry.bModel ? ColonyHud::TextMain() : ColonyHud::Bad());
				if (ImGui::Button(TCHAR_TO_UTF8(*Text), ImVec2(ColumnWidth - 6.0f * Scale, 0.0f)))
				{
					Picked = Entry.DefName;
				}
				ImGui::PopStyleColor();
				if (ImGui::IsItemHovered())
				{
					ImGui::SetTooltip("%s  (%d x %d)%s", TCHAR_TO_UTF8(*Entry.DefName), Entry.SizeX, Entry.SizeY, Entry.bModel ? "" : "  no model yet");
				}
				ImGui::PopID();
			}
			ImGui::PopStyleVar();
			ImGui::PopStyleColor(3);
			// Room for the last row, so the scroll reaches it.
			ImGui::SetCursorPos(ImVec2(Origin.x, Origin.y + Rows * RowHeight));
			ImGui::Dummy(ImVec2(1.0f, 1.0f));
			if (!Picked.IsEmpty())
			{
				SelectInstantBuilding(Picked);
			}
		}
		ImGui::EndChild();
	}
	ImGui::End();
	ImGui::PopStyleColor(2);
}
