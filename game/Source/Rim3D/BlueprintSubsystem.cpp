#include "BlueprintSubsystem.h"

#include "ColonyHudStyle.h"
#include "ColonyHudSubsystem.h"
#include "FrameCost.h"
#include "HudIcons.h"
#include "OrdersSubsystem.h"
#include "OverseerSubsystem.h"
#include "SimSubsystem.h"

#include "Components/LineBatchComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"

#include <imgui.h>

#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Research.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

#include <string>
#include <vector>

DEFINE_LOG_CATEGORY_STATIC(LogBlueprints, Log, All);

namespace
{
	constexpr int32 BpMaxShown = 25;
	constexpr double BpMessageSeconds = 5.0;
	constexpr double BpGhostSeconds = 0.25;  // a standing ghost looks again this often whether each part still fits

	FString BpUtf8(const std::string& Text) { return FString(UTF8_TO_TCHAR(Text.c_str())); }

	/** The research a pre-made blueprint still waits for (the star port: flying machines), by its label; empty once done. */
	FString BpLockedBy(const USimSubsystem* Bridge, const colony::SavedBlueprint& Blueprint)
	{
		if (Blueprint.research.empty() || !Bridge || !Bridge->GetSim())
		{
			return FString();
		}
		const colony::Sim& Sim = *Bridge->GetSim();
		if (Sim.research().isDone(Blueprint.research))
		{
			return FString();
		}
		const colony::ResearchProject* Project = Sim.research().find(Blueprint.research);
		const std::string Label = Project && Project->def.valid() ? Sim.defs().get(Project->def).text("label") : Blueprint.research;
		return BpUtf8(Label.empty() ? Blueprint.research : Label);
	}

	/** `Name` word by word on at most two lines of `Room` pixels; only what still doesn't fit is cut, with dots. */
	FString BpTwoLines(const FString& Name, float Room)
	{
		const auto Fits = [Room](const FString& Text) { return ImGui::CalcTextSize(TCHAR_TO_UTF8(*Text)).x <= Room; };
		TArray<FString> Words;
		Name.ParseIntoArray(Words, TEXT(" "));
		TArray<FString> Lines;
		for (const FString& Word : Words)
		{
			if (Lines.Num() > 0 && (Lines.Num() == 2 || Fits(Lines.Last() + TEXT(" ") + Word)))
			{
				Lines.Last() += TEXT(" ") + Word;
			}
			else
			{
				Lines.Add(Word);
			}
		}
		for (FString& Line : Lines)
		{
			if (!Fits(Line))
			{
				while (Line.Len() > 1 && !Fits(Line + TEXT("...")))
				{
					Line.LeftChopInline(1);
				}
				Line += TEXT("...");
			}
		}
		return FString::Join(Lines, TEXT("\n"));
	}
}

bool UBlueprintSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UBlueprintSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UBlueprintSubsystem, STATGROUP_Tickables);
}

USimSubsystem* UBlueprintSubsystem::GetBridge() const
{
	return GetWorld() ? GetWorld()->GetSubsystem<USimSubsystem>() : nullptr;
}

FString UBlueprintSubsystem::Folder()
{
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Blueprints"));
}

void UBlueprintSubsystem::Say(const FString& Text)
{
	Message = Text;
	MessageUntil = FPlatformTime::Seconds() + BpMessageSeconds;
	UE_LOG(LogBlueprints, Log, TEXT("%s"), *Text);
}

FString UBlueprintSubsystem::PresetFolder() const
{
	const USimSubsystem* Bridge = GetBridge();
	return Bridge && !Bridge->GetDataRoot().IsEmpty() ? Bridge->GetDataRoot() / TEXT("blueprints") : FString();
}

void UBlueprintSubsystem::ReloadLibrary()
{
	bLibraryRead = true;
	Library.Reset();
	ReadFolder(Folder(), false);
	Library.Sort([](const FSavedBlueprintFile& A, const FSavedBlueprintFile& B) { return A.Stamp > B.Stamp; });
	// The pre-made ones first, by name.
	TArray<FSavedBlueprintFile> Saved = MoveTemp(Library);
	Library.Reset();
	if (const FString Presets = PresetFolder(); !Presets.IsEmpty())
	{
		ReadFolder(Presets, true);
		Library.Sort([](const FSavedBlueprintFile& A, const FSavedBlueprintFile& B) { return A.Name < B.Name; });
	}
	PresetCount = Library.Num();
	Library.Append(MoveTemp(Saved));
}

void UBlueprintSubsystem::ReadFolder(const FString& Dir, bool bPresets)
{
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(Dir / TEXT("*.json")), true, false);
	for (const FString& File : Files)
	{
		FSavedBlueprintFile Entry;
		Entry.bPreset = bPresets;
		Entry.Path = Dir / File;
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *Entry.Path))
		{
			continue;
		}
		std::string Error;
		if (!colony::blueprintFromJson(std::string(TCHAR_TO_UTF8(*Text)), Entry.Blueprint, Error))
		{
			UE_LOG(LogBlueprints, Warning, TEXT("Blueprint %s skipped: %s"), *Entry.Path, *BpUtf8(Error));
			continue;
		}
		Entry.Name = Entry.Blueprint.name.empty() ? FPaths::GetBaseFilename(File) : BpUtf8(Entry.Blueprint.name);
		Entry.Stamp = IFileManager::Get().GetTimeStamp(*Entry.Path);
		Library.Add(MoveTemp(Entry));
	}
}

void UBlueprintSubsystem::StopAll()
{
	bSetting = false;
	bNaming = false;
	Pending = colony::SavedBlueprint();
	PasteIndex = INDEX_NONE;
	PasteTurns = 0;
	DeleteArmed = INDEX_NONE;
	if (UOrdersSubsystem* Orders = GetWorld() ? GetWorld()->GetSubsystem<UOrdersSubsystem>() : nullptr)
	{
		if (Orders->GetTool() == EOrderTool::BlueprintArea || Orders->GetTool() == EOrderTool::BlueprintPaste)
		{
			Orders->CancelTool();
		}
	}
}

void UBlueprintSubsystem::StartSetting()
{
	StopAll();
	bSetting = true;
	if (UOrdersSubsystem* Orders = GetWorld()->GetSubsystem<UOrdersSubsystem>())
	{
		Orders->SetTool(EOrderTool::BlueprintArea);
	}
	Say(TEXT("Drag over what to keep, then press Enter"));
}

void UBlueprintSubsystem::OnAreaDragged(const colony::CellRect& Rect)
{
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim())
	{
		return;
	}
	Pending = colony::captureBlueprint(Bridge->GetCurrentSnapshot(), Bridge->GetSim()->defs(), Rect);
	PendingArea = Rect;
	Say(Pending.parts.empty() ? FString(TEXT("Nothing buildable there: drag again"))
		: FString::Printf(TEXT("%d things, %d x %d. Enter to save it, or drag again"), static_cast<int32>(Pending.parts.size()), Pending.sizeX, Pending.sizeY));
}

bool UBlueprintSubsystem::ConfirmPending()
{
	if (Pending.parts.empty())
	{
		Say(TEXT("Drag over something first"));
		return false;
	}
	bNaming = true;
	bFocusName = true;
	if (!bLibraryRead)
	{
		ReloadLibrary();
	}
	const FString Default = FString::Printf(TEXT("Blueprint %d"), Library.Num() - PresetCount + 1);
	FCStringAnsi::Strncpy(NameBuffer, TCHAR_TO_UTF8(*Default), UE_ARRAY_COUNT(NameBuffer));
	if (UOrdersSubsystem* Orders = GetWorld()->GetSubsystem<UOrdersSubsystem>(); Orders && Orders->GetTool() == EOrderTool::BlueprintArea)
	{
		Orders->CancelTool();  // no new drags while naming
	}
	return true;
}

bool UBlueprintSubsystem::SavePending(const FString& Name)
{
	if (Pending.parts.empty())
	{
		return false;
	}
	FString Clean = Name.TrimStartAndEnd().Left(60);
	if (Clean.IsEmpty())
	{
		Clean = TEXT("Blueprint");
	}
	colony::SavedBlueprint ToSave = Pending;
	ToSave.name = TCHAR_TO_UTF8(*Clean);
	const FString Stem = BpUtf8(colony::blueprintFileStem(ToSave.name));
	IFileManager::Get().MakeDirectory(*Folder(), true);
	FString Path = Folder() / (Stem + TEXT(".json"));
	for (int32 Number = 2; IFileManager::Get().FileExists(*Path) && Number < 1000; ++Number)
	{
		Path = Folder() / FString::Printf(TEXT("%s %d.json"), *Stem, Number);
	}
	if (!FFileHelper::SaveStringToFile(BpUtf8(colony::blueprintToJson(ToSave)), *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		Say(FString::Printf(TEXT("Could not save %s"), *Path));
		return false;
	}
	bNaming = false;
	bSetting = false;
	Pending = colony::SavedBlueprint();
	ReloadLibrary();
	Say(FString::Printf(TEXT("Saved \"%s\""), *Clean));
	return true;
}

bool UBlueprintSubsystem::StartPaste(int32 Index)
{
	if (!Library.IsValidIndex(Index))
	{
		return false;
	}
	if (const FString Needs = BpLockedBy(GetBridge(), Library[Index].Blueprint); !Needs.IsEmpty())
	{
		Say(FString::Printf(TEXT("%s needs the research \"%s\" first"), *Library[Index].Name, *Needs));
		return false;
	}
	const bool bSame = PasteIndex == Index;
	StopAll();
	if (bSame)
	{
		return false;  // clicking the picked one again puts it down
	}
	PasteIndex = Index;
	PasteTurns = 0;
	PasteShape = Library[Index].Blueprint;
	GhostCornerUntil = 0.0;
	if (const USimSubsystem* Bridge = GetBridge(); Bridge && Bridge->GetSim())
	{
		FillMissingStuff(*Bridge, PasteShape);
	}
	if (UOrdersSubsystem* Orders = GetWorld()->GetSubsystem<UOrdersSubsystem>())
	{
		Orders->SetTool(EOrderTool::BlueprintPaste);
	}
	Say(FString::Printf(TEXT("\"%s\": click to place it, R turns it, right click stops"), *Library[Index].Name));
	return true;
}

void UBlueprintSubsystem::TurnPaste()
{
	if (!IsPasting())
	{
		return;
	}
	PasteTurns = (PasteTurns + 1) % 4;
	PasteShape = colony::turnBlueprint(PasteShape, 1);
	GhostCornerUntil = 0.0;
}

colony::CellPos UBlueprintSubsystem::PasteCorner(colony::CellPos Cell) const
{
	const colony::CellPos Corner{Cell.x - (PasteShape.sizeX - 1) / 2, Cell.y - (PasteShape.sizeY - 1) / 2, Cell.level};
	const USimSubsystem* Bridge = GetBridge();
	// Only the pre-made ones: a saved row of walls may well go right beside the first.
	if (!Bridge || !Bridge->GetSim() || !Library.IsValidIndex(PasteIndex) || !Library[PasteIndex].bPreset)
	{
		return Corner;
	}
	return colony::blueprintSnap(*Bridge->GetSim(), PasteShape, Corner);
}

void UBlueprintSubsystem::FillMissingStuff(const USimSubsystem& Bridge, colony::SavedBlueprint& Blueprint) const
{
	// A laid floor does not remember its stuff: pick wood if it fits, else the first stuff that does.
	const colony::Sim& Sim = *Bridge.GetSim();
	const colony::DefDatabase& Defs = Sim.defs();
	const colony::Construction& Construction = Sim.construction();
	TArray<colony::DefId> Stuffs;
	if (const colony::DefId Wood = Defs.idOf("Things", "WoodLog"); Wood.valid())
	{
		Stuffs.Add(Wood);
	}
	for (const colony::DefId Id : Defs.idsOfKind("Things"))
	{
		if (Defs.get(Id).has("stuffProps"))
		{
			Stuffs.AddUnique(Id);
		}
	}
	for (colony::BlueprintPart& Part : Blueprint.parts)
	{
		if (!Part.stuff.empty())
		{
			continue;
		}
		const colony::DefId Def = Defs.idOf(Part.floor ? "Terrain" : "Things", Part.def);
		if (!Def.valid() || Construction.stuffFits(Def, colony::DefId()))
		{
			continue;
		}
		for (const colony::DefId Stuff : Stuffs)
		{
			if (Construction.stuffFits(Def, Stuff))
			{
				Part.stuff = Defs.get(Stuff).defName();
				break;
			}
		}
	}
}

int32 UBlueprintSubsystem::PasteAt(colony::CellPos Cell)
{
	USimSubsystem* Bridge = GetBridge();
	if (!IsPasting() || !Bridge || !Bridge->GetSim())
	{
		return 0;
	}
	const colony::Construction& Construction = Bridge->GetSim()->construction();
	const colony::DefDatabase& Defs = Bridge->GetSim()->defs();
	int32 Sent = 0;
	int32 Blocked = 0;
	// What stands (or is planned) already is left out: placing a damaged building's blueprint over it plans only what is gone.
	const colony::CellPos Corner = PasteCorner(Cell);
	colony::SavedBlueprint Missing = PasteShape;
	const colony::Sim& Sim = *Bridge->GetSim();
	std::erase_if(Missing.parts, [&Sim, Corner](const colony::BlueprintPart& Part) { return colony::blueprintPartStands(Sim, Part, Corner); });
	const int32 Standing = static_cast<int32>(PasteShape.parts.size() - Missing.parts.size());
	// Its earthworks are only on their way, so a wide piece (the hospital's canopies) must not be left out for today's slope.
	const bool bOwnGround = Standing == 0 && !PasteShape.ground.empty();
	if (Standing == 0)
	{
		// A pre-made building's ground first: its plinth, ramps and yard. Not for one placed over what stands of it.
		for (const colony::LevelEarthCommand& Command : colony::blueprintGroundCommands(Sim, PasteShape, Corner))
		{
			Bridge->Submit(colony::Command(Command));
		}
	}
	for (const colony::PlaceBlueprintCommand& Command : colony::blueprintCommands(Missing, Corner))
	{
		// Windows go on walls this paste plans too, so they are sent whatever the ground says now; the rest only where
		// they can go, so a paste half over rock plans the half that fits without a pile of refusals.
		const colony::DefId Floor = Defs.idOf("Terrain", Command.def);
		const colony::DefId Thing = Defs.idOf("Things", Command.def);
		const colony::DefId Stuff = Command.stuff.empty() ? colony::DefId() : Defs.idOf("Things", Command.stuff);
		// Upstairs parts of a pre-made blueprint: the floor under them is only planned yet, so the sim decides (it keeps
		// them until the floor is built).
		const bool bTool = (Thing.valid() && Defs.get(Thing).text("category") == "BuildTool") || Command.cell.level > Cell.level;
		const std::string Why = bTool ? std::string() : Floor.valid() ? Construction.whyNotFloorPlan(Floor, Stuff, Command.cell)
			: Thing.valid() ? Construction.whyNotInBlueprint(Thing, Stuff, Command.cell, Command.rot, bOwnGround) : std::string("unknown");
		if (!Why.empty())
		{
			++Blocked;
			continue;
		}
		Bridge->Submit(colony::Command(Command));
		++Sent;
	}
	if (Standing == 0)
	{
		for (const colony::CreateStockpileCommand& Command : colony::blueprintZoneCommands(PasteShape, Corner))
		{
			Bridge->Submit(colony::Command(Command));
		}
	}
	if (Sent > 0 && Bridge->GetSpeed() == 0)
	{
		Bridge->StepOnce();
	}
	if (Missing.parts.empty())
	{
		Say(TEXT("Nothing is missing here: every piece stands or is planned"));
		return 0;
	}
	const FString Stood = Standing > 0 ? FString::Printf(TEXT(" missing pieces, %d stand already"), Standing) : FString();
	Say(Blocked > 0 ? FString::Printf(TEXT("Planned %d%s (%d could not go there)"), Sent, *Stood, Blocked) : FString::Printf(TEXT("Planned %d%s"), Sent, *Stood));
	return Sent;
}

bool UBlueprintSubsystem::DeleteSaved(int32 Index)
{
	if (!Library.IsValidIndex(Index) || Library[Index].bPreset)
	{
		return false;
	}
	const FString Name = Library[Index].Name;
	if (!IFileManager::Get().Delete(*Library[Index].Path))
	{
		Say(FString::Printf(TEXT("Could not delete \"%s\""), *Name));
		return false;
	}
	StopAll();
	ReloadLibrary();
	Say(FString::Printf(TEXT("Deleted \"%s\""), *Name));
	return true;
}

// ---- The tick ----------------------------------------------------------------------------------

void UBlueprintSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("blueprint");
	ON_SCOPE_EXIT
	{
		if (GhostFrame != GFrameCounter)
		{
			ClearGhost();  // put down, or its tab closed
		}
	};
	Super::Tick(DeltaTime);
	USimSubsystem* Bridge = GetBridge();
	UWorld* World = GetWorld();
	if (!Bridge || !Bridge->GetSim() || !World)
	{
		return;
	}
	if (ContentGeneration != Bridge->GetSimGeneration())
	{
		ContentGeneration = Bridge->GetSimGeneration();
		bSetting = bNaming = false;
		Pending = colony::SavedBlueprint();
		PasteIndex = INDEX_NONE;
	}
	const UColonyHudSubsystem* Hud = World->GetSubsystem<UColonyHudSubsystem>();
	const UOverseerSubsystem* Overseer = World->GetSubsystem<UOverseerSubsystem>();
	UOrdersSubsystem* Orders = World->GetSubsystem<UOrdersSubsystem>();
	const bool bOpen = Hud && Hud->GetOpenTab() == EHudTab::Blueprint && Overseer && Overseer->IsOverseerActive() && Orders;
	if (!bOpen)
	{
		if (bSetting || bNaming || IsPasting())
		{
			StopAll();
		}
		return;
	}
	if (!bLibraryRead)
	{
		ReloadLibrary();
	}
	// Esc or a right click put the tool down: the setting or pasting it was for stops too.
	if (bSetting && !bNaming && Orders->GetTool() != EOrderTool::BlueprintArea)
	{
		bSetting = false;
		Pending = colony::SavedBlueprint();
	}
	if (IsPasting() && Orders->GetTool() != EOrderTool::BlueprintPaste)
	{
		PasteIndex = INDEX_NONE;
	}
	IConsoleVariable* ShowUi = IConsoleManager::Get().FindConsoleVariable(TEXT("Overseer.UI"));
	if (ShowUi && ShowUi->GetInt() == 0)
	{
		return;
	}
	DrawGhost(*Bridge);
	DrawPanel();
}

void UBlueprintSubsystem::DrawGhost(USimSubsystem& Bridge)
{
	RIM_FRAME_PART("blueprint ghost");
	const UOrdersSubsystem* Orders = GetWorld()->GetSubsystem<UOrdersSubsystem>();
	FGhostKey Key;
	Key.bArea = bSetting && !Pending.parts.empty();
	Key.bPaste = IsPasting() && Orders->HasHoverCell();
	if (!Key.bArea && !Key.bPaste)
	{
		return;
	}
	Key.Index = PasteIndex;
	Key.Turns = PasteTurns;
	Key.Parts = static_cast<int32>(Key.bArea ? Pending.parts.size() : PasteShape.parts.size());
	Key.Origin = Bridge.GetWorldOrigin();
	if (Key.bArea)
	{
		Key.Area = FIntVector4(PendingArea.minX, PendingArea.minY, PendingArea.sizeX, PendingArea.sizeY);
	}
	if (Key.bPaste)
	{
		// Looking for one of its kind to lock onto takes thousands of looks at the map: only when it moves, or twice a second.
		const colony::CellPos Hover = Orders->GetHoverCell();
		if (!(Hover == GhostCell) || FPlatformTime::Seconds() > GhostCornerUntil)
		{
			GhostCell = Hover;
			GhostCorner = PasteCorner(Hover);
			GhostCornerUntil = FPlatformTime::Seconds() + 0.5;
		}
		Key.Corner = FIntVector(GhostCorner.x, GhostCorner.y, GhostCorner.level);
	}
	GhostFrame = GFrameCounter;
	// A premade building has over a thousand parts: asking the sim about each and drawing its outline every frame cost
	// several ms (sneed 2026-12-25). The lines stand until the ghost moves; the sim is asked again a few times a second.
	const double Now = FPlatformTime::Seconds();
	if (bGhostUp && Key == GhostKey && Now < GhostUntil)
	{
		return;
	}
	if (!GhostLines)
	{
		GhostLines = NewObject<ULineBatchComponent>(this, NAME_None, RF_Transient);
		GhostLines->bCalculateAccurateBounds = false;
		GhostLines->RegisterComponentWithWorld(GetWorld());
	}
	GhostLines->Flush();
	GhostKey = Key;
	GhostUntil = Now + BpGhostSeconds;
	bGhostUp = true;
	++GhostBuilds;
	BuildGhost(Bridge);
}

void UBlueprintSubsystem::ClearGhost()
{
	if (bGhostUp && GhostLines)
	{
		GhostLines->Flush();
	}
	bGhostUp = false;
}

void UBlueprintSubsystem::Deinitialize()
{
	if (GhostLines)
	{
		GhostLines->DestroyComponent();
		GhostLines = nullptr;
	}
	bGhostUp = false;
	Super::Deinitialize();
}

void UBlueprintSubsystem::BuildGhost(USimSubsystem& Bridge)
{
	const UOrdersSubsystem* Orders = GetWorld()->GetSubsystem<UOrdersSubsystem>();
	const colony::Sim& Sim = *Bridge.GetSim();
	if (bSetting && !Pending.parts.empty())
	{
		// The kept area, and each thing in it lit up.
		Orders->AddCellRect(*GhostLines, PendingArea, FColor(90, 170, 255), 3.0f);
		for (const colony::BlueprintPart& Part : Pending.parts)
		{
			const colony::CellRect Rect{Pending.capturedX + Part.x, Pending.capturedY + Part.y, Part.sizeX, Part.sizeY, PendingArea.level};
			// Inside the area's own outline (on the same edge the two flickered: sneed 2026-12-08), things inside floors.
			Orders->AddCellRect(*GhostLines, Rect, Part.floor ? FColor(70, 140, 220) : FColor(140, 200, 255), Part.floor ? 1.5f : 3.0f, Part.floor ? 6.0f : 12.0f);
		}
	}
	if (!IsPasting() || !Orders->HasHoverCell())
	{
		return;
	}
	const colony::CellPos Corner = GhostCorner;
	const colony::Construction& Construction = Sim.construction();
	const colony::DefDatabase& Defs = Sim.defs();
	Orders->AddCellRect(*GhostLines, colony::CellRect{Corner.x, Corner.y, PasteShape.sizeX, PasteShape.sizeY, Corner.level}, FColor(90, 170, 255), 2.0f);
	for (const colony::BlueprintPart& Part : PasteShape.parts)
	{
		if (Part.level > 0)
		{
			continue;  // upstairs: on floors not built yet; the box shows where the whole thing goes
		}
		if (colony::blueprintPartStands(Sim, Part, Corner))
		{
			continue;  // there already: only what is missing is marked
		}
		const colony::CellPos At{Corner.x + Part.x, Corner.y + Part.y, Corner.level};
		const colony::DefId Floor = Part.floor ? Defs.idOf("Terrain", Part.def) : colony::DefId();
		const colony::DefId Thing = Part.floor ? colony::DefId() : Defs.idOf("Things", Part.def);
		const colony::DefId Stuff = Part.stuff.empty() ? colony::DefId() : Defs.idOf("Things", Part.stuff);
		const bool bTool = Thing.valid() && Defs.get(Thing).text("category") == "BuildTool";
		bool bOk = true;
		if (!bTool)
		{
			bOk = Floor.valid() ? Construction.whyNotFloorPlan(Floor, Stuff, At).empty()
				: Thing.valid() && Construction.whyNotBlueprint(Thing, Stuff, At, Part.rot).empty();
		}
		const FColor Color = bTool ? FColor(150, 210, 255) : bOk ? (Part.floor ? FColor(60, 190, 110) : FColor(60, 230, 90)) : FColor(240, 60, 50);
		Orders->AddCellRect(*GhostLines, colony::CellRect{At.x, At.y, Part.sizeX, Part.sizeY, At.level}, Color, Part.floor ? 1.5f : 3.5f, Part.floor ? 6.0f : 12.0f);
	}
}

void UBlueprintSubsystem::DrawPanel()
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

	// Enter keeps the area dragged (sneed: "you click and drag then hit enter when satisfied").
	if (bSetting && !bNaming && ColonyHud::EnterPressed())
	{
		ConfirmPending();
	}
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + 8.0f * Scale, ColonyHud::AboveBar(Viewport, Scale)), ImGuiCond_Always, ImVec2(0.0f, 1.0f));
	ColonyHud::HeldBoxes().Add(ImHashStr("##BlueprintBox"));
	if (ImGui::Begin("##BlueprintBox", nullptr, ColonyHud::BoxFlags()))
	{
		++PanelFrames;
		ColonyHud::Heading(TEXT("Blueprints"));
		const float ButtonHeight = ImGui::GetFrameHeight() * 1.2f;
		if (ColonyHud::Button(bSetting ? FString(TEXT("Setting blueprint...##SetBp")) : FString(TEXT("Set blueprint##SetBp")), bSetting, ImVec2(0.0f, ButtonHeight)))
		{
			if (bSetting)
			{
				StopAll();
			}
			else
			{
				StartSetting();
			}
		}
		ColonyHud::Tip(TEXT("Drag over walls, doors, furniture and floors (built or planned), then press Enter and name it"));
		if (bSetting && !Pending.parts.empty() && !bNaming)
		{
			ImGui::SameLine();
			if (ColonyHud::Button(TEXT("Save (Enter)##SaveBp"), false, ImVec2(0.0f, ButtonHeight)))
			{
				ConfirmPending();
			}
		}
		if (IsPasting())
		{
			ImGui::SameLine();
			if (ColonyHud::Button(TEXT("Turn (R)##TurnBp"), false, ImVec2(0.0f, ButtonHeight)))
			{
				TurnPaste();
			}
		}
		if (FPlatformTime::Seconds() < MessageUntil || bSetting || IsPasting())
		{
			ColonyHud::TextColored(ColonyHud::TextDim(), Message);
		}
		ImGui::Separator();
		const float TileWidth = 150.0f * Scale;
		const float TileHeight = 2.0f * ImGui::GetTextLineHeight() + 2.0f * ImGui::GetStyle().FramePadding.y;  // room for a name on two lines
		if (PresetCount > 0)
		{
			// The ones that come with the game (sneed 2026-12-13: "the blueprints UI will have pre-made structures").
			ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Pre-made"));
			for (int32 Index = 0; Index < PresetCount; ++Index)
			{
				if (Index % 5 != 0)
				{
					ImGui::SameLine();
				}
				DrawLibraryButton(Index, TileWidth, TileHeight, Scale);
			}
			ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Saved"));
		}
		const int32 SavedCount = Library.Num() - PresetCount;
		if (SavedCount <= 0)
		{
			ColonyHud::TextColored(ColonyHud::TextFaint(), TEXT("No saved blueprints yet"));
		}
		// The saved ones: five to a row, newest first, up to 25.
		const int32 Shown = FMath::Min(SavedCount, BpMaxShown);
		for (int32 Shown0 = 0; Shown0 < Shown; ++Shown0)
		{
			if (Shown0 % 5 != 0)
			{
				ImGui::SameLine();
			}
			const int32 CountBefore = Library.Num();
			DrawLibraryButton(PresetCount + Shown0, TileWidth, TileHeight, Scale);
			if (Library.Num() != CountBefore)
			{
				break;  // one was deleted
			}
		}
		if (SavedCount > BpMaxShown)
		{
			ColonyHud::TextColored(ColonyHud::TextFaint(), FString::Printf(TEXT("%d more in the Blueprints folder"), SavedCount - BpMaxShown));
		}
	}
	ImGui::End();
	if (bNaming)
	{
		DrawNaming(Scale);
	}
}

void UBlueprintSubsystem::DrawLibraryButton(int32 Index, float TileWidth, float ButtonHeight, float Scale)
{
	const FSavedBlueprintFile& Entry = Library[Index];
	const bool bLocked = !BpLockedBy(GetBridge(), Entry.Blueprint).IsEmpty();
	const FString Label = BpTwoLines(Entry.Name, TileWidth - 12.0f * Scale);
	const bool bArmed = DeleteArmed == Index && FPlatformTime::Seconds() < DeleteArmedUntil;
	if (bArmed)
	{
		ImGui::PushStyleColor(ImGuiCol_Button, ColonyHud::EmberDark());
	}
	if (bLocked)
	{
		// Greyed out like a locked tile of the Build menu; the tip says which research it needs.
		ImGui::PushStyleColor(ImGuiCol_Text, ColonyHud::TextFaint());
		ImGui::PushStyleColor(ImGuiCol_Button, ColonyHud::Locked());
	}
	if (ColonyHud::Button(FString::Printf(TEXT("%s##Bp%d"), *Label, Index), PasteIndex == Index, ImVec2(TileWidth, ButtonHeight)))
	{
		StartPaste(Index);
	}
	if (bLocked)
	{
		ImGui::PopStyleColor(2);
	}
	if (bArmed)
	{
		ImGui::PopStyleColor();
	}
	int32 Levels = 1;
	for (const colony::BlueprintPart& Part : Entry.Blueprint.parts)
	{
		Levels = FMath::Max(Levels, Part.level + 1);
	}
	const FString Size = FString::Printf(TEXT("%d things, %d x %d%s"), static_cast<int32>(Entry.Blueprint.parts.size()), Entry.Blueprint.sizeX,
		Entry.Blueprint.sizeY, Levels > 1 ? *FString::Printf(TEXT(", %d levels"), Levels) : TEXT(""));
	if (const FString Needs = BpLockedBy(GetBridge(), Entry.Blueprint); !Needs.IsEmpty())
	{
		ColonyHud::Tip(FString::Printf(TEXT("%s: %s. Needs the research \"%s\""), *Entry.Name, *Size, *Needs));
		return;
	}
	if (Entry.bPreset)
	{
		ColonyHud::Tip(FString::Printf(TEXT("%s: %s. Click to place it; builders put up the upper floors once the walls below stand. Place it over a damaged one to bring back its lost pieces"), *Entry.Name, *Size));
		return;
	}
	if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
	{
		if (bArmed)
		{
			DeleteSaved(Index);
			return;
		}
		DeleteArmed = Index;
		DeleteArmedUntil = FPlatformTime::Seconds() + 4.0;
		Say(FString::Printf(TEXT("Right click \"%s\" again to delete it"), *Entry.Name));
	}
	ColonyHud::Tip(FString::Printf(TEXT("%s: %s. Click to place it; right click twice deletes it"), *Entry.Name, *Size));
}

void UBlueprintSubsystem::DrawNaming(float Scale)
{
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x * 0.5f, Viewport->Pos.y + Viewport->Size.y * 0.45f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
	ColonyHud::HeldBoxes().Add(ImHashStr("##BlueprintName"));
	if (ImGui::Begin("##BlueprintName", nullptr, ColonyHud::BoxFlags() & ~ImGuiWindowFlags_NoFocusOnAppearing))
	{
		ColonyHud::Heading(FString::Printf(TEXT("Name this blueprint (%d things)"), static_cast<int32>(Pending.parts.size())));
		ImGui::SetNextItemWidth(320.0f * Scale);
		if (bFocusName)
		{
			ImGui::SetKeyboardFocusHere();
			bFocusName = false;
		}
		const bool bEnter = ImGui::InputText("##BpName", NameBuffer, UE_ARRAY_COUNT(NameBuffer), ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
		if (ColonyHud::Button(TEXT("Save##BpNameSave")) || bEnter)
		{
			SavePending(UTF8_TO_TCHAR(NameBuffer));
		}
		ImGui::SameLine();
		if (ColonyHud::Button(TEXT("Cancel##BpNameCancel")) || ImGui::IsKeyPressed(ImGuiKey_Escape, false))
		{
			// Back to dragging, the pick kept.
			bNaming = false;
			bSetting = true;
			if (UOrdersSubsystem* Orders = GetWorld()->GetSubsystem<UOrdersSubsystem>())
			{
				Orders->SetTool(EOrderTool::BlueprintArea);
			}
		}
	}
	ImGui::End();
}
