// The zone settings panel (sneed 2026-11-30, docs/design/orders.md "Zone settings"): with the Build menu open a click on a
// zone picks it (a shift click without the menu), its outline lights up on the ground and its settings open above the
// Build menu: a growing zone's crop as pictures (resting the cursor on one shows its details there), a stockpile's
// priority and what it takes, an animal zone's breeding. Every change is a command to the sim.
#include "OrdersSubsystem.h"

#include "DrawDebugHelpers.h"
#include "Engine/Texture.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"

#include <imgui.h>

#include "ColonyHudStyle.h"
#include "FrameCost.h"
#include "HudIcons.h"
#include "SimSubsystem.h"

#include "ColonySim/Farming.h"
#include "ColonySim/Fishing.h"
#include "ColonySim/Husbandry.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Research.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Zones.h"

#include <string>
#include <vector>

namespace
{
	FString ZpCapital(const std::string& Text)
	{
		FString Out = UTF8_TO_TCHAR(Text.c_str());
		if (!Out.IsEmpty())
		{
			Out[0] = FChar::ToUpper(Out[0]);
		}
		return Out;
	}

	// The stockpile filter's groups, in the order shown.
	const TCHAR* const ZpGroupNames[] = {TEXT("Meals and feed"), TEXT("Raw food"), TEXT("Medicine"), TEXT("Drugs"), TEXT("Textiles and leather"),
		TEXT("Materials"), TEXT("Stone chunks"), TEXT("Weapons"), TEXT("Apparel"), TEXT("Body parts"), TEXT("Weapon parts"), TEXT("Other")};
	constexpr int32 ZpGroupCount = UE_ARRAY_COUNT(ZpGroupNames);

	bool ZpHasCategory(const colony::Def& Def, const char* Name)
	{
		for (size_t Index = 0; Index < Def.count("thingCategories"); ++Index)
		{
			if (Def.textAt("thingCategories", Index) == Name)
			{
				return true;
			}
		}
		return false;
	}

	/** Which filter group an item def falls in (from its kind and RimWorld's thingCategories). */
	int32 ZpGroupOf(const colony::Def& Def)
	{
		const std::string& Name = Def.defName();
		if (Def.has("apparel"))
		{
			return 8;
		}
		if (Def.has("verbs") || Def.has("weaponSlot") || Def.has("thrown") || Def.has("turretGun") || ZpHasCategory(Def, "Weapons"))
		{
			return 7;
		}
		if (ZpHasCategory(Def, "Medicine"))
		{
			return 2;
		}
		if (ZpHasCategory(Def, "Drugs"))
		{
			return 3;
		}
		if (ZpHasCategory(Def, "Foods") || ZpHasCategory(Def, "PreparedFood") || ZpHasCategory(Def, "AnimalFeed") || Def.has("ingestible"))
		{
			return 0;
		}
		if (ZpHasCategory(Def, "FoodRaw"))
		{
			return 1;
		}
		if (ZpHasCategory(Def, "Textiles") || ZpHasCategory(Def, "Leathers"))
		{
			return 4;
		}
		if (ZpHasCategory(Def, "BodyPartsArtificial") || Name.rfind("Organ", 0) == 0)
		{
			return 9;
		}
		if (ZpHasCategory(Def, "WeaponParts"))
		{
			return 10;
		}
		if (Name.rfind("Chunk", 0) == 0)
		{
			return 6;
		}
		if (ZpHasCategory(Def, "StoneBlocks") || ZpHasCategory(Def, "Metals") || Def.has("stuffProps"))
		{
			return 5;
		}
		return 11;
	}

	/** Each cell's key in a set (x and y on its level). */
	uint64 ZpKey(int32 X, int32 Y)
	{
		return (static_cast<uint64>(static_cast<uint32>(X)) << 32) | static_cast<uint32>(Y);
	}

	/** Rows of neighbouring cells, so a zone can be taken out with one command a row run (a rectangle zone: one a row). */
	void ZpRuns(const TArray<colony::CellPos>& Cells, TArray<colony::CellRect>& Out)
	{
		TArray<colony::CellPos> Sorted = Cells;
		Sorted.Sort([](const colony::CellPos& A, const colony::CellPos& B)
		{
			return A.level != B.level ? A.level < B.level : (A.y != B.y ? A.y < B.y : A.x < B.x);
		});
		for (const colony::CellPos& Cell : Sorted)
		{
			if (!Out.IsEmpty())
			{
				colony::CellRect& Last = Out.Last();
				if (Last.level == Cell.level && Last.minY == Cell.y && Last.minX + Last.sizeX == Cell.x)
				{
					++Last.sizeX;
					continue;
				}
			}
			colony::CellRect Run;
			Run.minX = Cell.x;
			Run.minY = Cell.y;
			Run.sizeX = 1;
			Run.sizeY = 1;
			Run.level = Cell.level;
			Out.Add(Run);
		}
	}

	/** A picture with a name under it in a square button; true when clicked. Locked ones are dimmed. */
	bool ZpPictureButton(const FString& Id, UTexture* Picture, UTexture* Fallback, const FString& Name, bool bActive, bool bLocked, float Size, float Scale)
	{
		const ImVec2 Min = ImGui::GetCursorScreenPos();
		const float Height = Size * 1.25f;
		if (bLocked)
		{
			ImGui::PushStyleColor(ImGuiCol_Button, ColonyHud::Locked());
		}
		const bool bClicked = ColonyHud::Button(Id, bActive, ImVec2(Size, Height));
		if (bLocked)
		{
			ImGui::PopStyleColor();
		}
		ImDrawList* Draw = ImGui::GetWindowDrawList();
		const float Half = Size * 0.32f;
		const ImVec2 Centre(Min.x + Size * 0.5f, Min.y + Size * 0.44f);
		const ImU32 Tint = bLocked ? IM_COL32(255, 255, 255, 80) : IM_COL32(255, 255, 255, 255);
		if (Picture)
		{
			Draw->AddImage(ImTextureRef(Picture), ImVec2(Centre.x - Half, Centre.y - Half), ImVec2(Centre.x + Half, Centre.y + Half), ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), Tint);
		}
		else if (Fallback)
		{
			HudIcons::Draw(Draw, Fallback, Centre, Half * 1.6f, bLocked);
		}
		// The name, shrunk to fit on one line.
		const FTCHARToUTF8 Utf8(*Name);
		const float Room = Size - 6.0f * Scale;
		float FontSize = ImGui::GetFontSize() * 0.82f;
		const float Width = ImGui::GetFont()->CalcTextSizeA(FontSize, FLT_MAX, 0.0f, Utf8.Get()).x;
		if (Width > Room)
		{
			FontSize *= FMath::Max(0.6f, Room / Width);
		}
		const float LineWidth = ImGui::GetFont()->CalcTextSizeA(FontSize, FLT_MAX, 0.0f, Utf8.Get()).x;
		Draw->AddText(ImGui::GetFont(), FontSize, ImVec2(Min.x + (Size - LineWidth) * 0.5f, Min.y + Height - FontSize - 4.0f * Scale),
			ImGui::GetColorU32(bLocked ? ColonyHud::TextFaint() : ColonyHud::TextMain()), Utf8.Get());
		return bClicked;
	}
}

// ---- Picking ---------------------------------------------------------------------------------------

bool UOrdersSubsystem::SelectZoneAt(const FVector2D& Screen)
{
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim())
	{
		return false;
	}
	const FSimPick Pick = PickGroundAt(Screen);
	if (Pick.Kind != ESimPickKind::Cell)
	{
		return false;
	}
	EZoneKind Kind = EZoneKind::None;
	uint32 Id = 0;
	if (!ZoneAtCell(Pick.Cell, Kind, Id))
	{
		return false;
	}
	SelectZone(Kind, Id);
	UE_LOG(LogTemp, Log, TEXT("Zone picked at cell %d, %d: kind %d, zone %u"), Pick.Cell.x, Pick.Cell.y, static_cast<int32>(ZoneKind), SelectedZoneId);
	return true;
}

bool UOrdersSubsystem::ZoneAtCell(const colony::CellPos& Cell, EZoneKind& OutKind, uint32& OutId) const
{
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim())
	{
		return false;
	}
	const colony::Sim& Sim = *Bridge->GetSim();
	if (const colony::GrowingZoneId Grow = Sim.farming().zoneAt(Cell); Grow != colony::kNoGrowingZone)
	{
		OutKind = EZoneKind::Growing;
		OutId = Grow;
	}
	else if (const colony::ZoneId Store = Sim.zones().zoneAt(Cell); Store != colony::kNoZone)
	{
		OutKind = EZoneKind::Stockpile;
		OutId = Store;
	}
	else if (const colony::AnimalZoneId Pen = Sim.husbandry().zoneAt(Cell); Pen != colony::kNoAnimalZone)
	{
		OutKind = EZoneKind::Animal;
		OutId = Pen;
	}
	else
	{
		for (const colony::FishingZone& Ground : Sim.fishing().zones())
		{
			if (Ground.rect.contains(Cell) && Sim.fishing().bodyAt(Cell) >= 0)
			{
				OutKind = EZoneKind::Fishing;
				OutId = Ground.id;
				return true;
			}
		}
		return false;
	}
	return true;
}

void UOrdersSubsystem::SelectZone(EZoneKind Kind, uint32 Id)
{
	ZoneKind = Kind;
	SelectedZoneId = Id;
	ZoneSearch[0] = 0;
	ZoneDeleteArmedUntil = 0.0;
	if (const USimSubsystem* Bridge = GetBridge(); Bridge && Bridge->GetSim())
	{
		TArray<colony::CellPos> Cells;
		ZoneCells(*Bridge->GetSim(), Cells);
		if (Cells.IsEmpty())
		{
			ClearZoneSelection();
		}
	}
}

void UOrdersSubsystem::ZoneCells(const colony::Sim& Sim, TArray<colony::CellPos>& Out) const
{
	Out.Reset();
	if (ZoneKind == EZoneKind::Fishing)
	{
		if (const colony::FishingZone* Ground = Sim.fishing().zone(SelectedZoneId))
		{
			for (int32 Y = Ground->rect.minY; Y < Ground->rect.minY + Ground->rect.sizeY; ++Y)
			{
				for (int32 X = Ground->rect.minX; X < Ground->rect.minX + Ground->rect.sizeX; ++X)
				{
					if (const colony::CellPos Wet{X, Y, 0}; Sim.fishing().bodyAt(Wet) >= 0)
					{
						Out.Add(Wet);
					}
				}
			}
		}
		return;
	}
	const std::vector<colony::CellPos>* Cells = nullptr;
	switch (ZoneKind)
	{
		case EZoneKind::Stockpile:
			if (const colony::StockpileZone* Zone = Sim.zones().find(SelectedZoneId))
			{
				Cells = &Zone->cells;
			}
			break;
		case EZoneKind::Growing:
			if (const colony::GrowingZone* Zone = Sim.farming().find(SelectedZoneId))
			{
				Cells = &Zone->cells;
			}
			break;
		case EZoneKind::Animal:
			if (const colony::AnimalZone* Zone = Sim.husbandry().findZone(SelectedZoneId))
			{
				Cells = &Zone->cells;
			}
			break;
		default:
			break;
	}
	if (Cells)
	{
		Out.Reserve(static_cast<int32>(Cells->size()));
		for (const colony::CellPos& Cell : *Cells)
		{
			Out.Add(Cell);
		}
	}
}

// ---- The outline on the ground -------------------------------------------------------------------

void UOrdersSubsystem::DrawZoneOutline(const USimSubsystem& Bridge) const
{
	if (ZoneKind == EZoneKind::None || !Bridge.GetSim())
	{
		return;
	}
	TArray<colony::CellPos> Cells;
	ZoneCells(*Bridge.GetSim(), Cells);
	TSet<uint64> In;
	for (const colony::CellPos& Cell : Cells)
	{
		In.Add(ZpKey(Cell.x, Cell.y));
	}
	const FColor Color = ZoneKind == EZoneKind::Fishing ? FColor(80, 220, 230) : ZoneKind == EZoneKind::Growing ? FColor(120, 235, 90) : (ZoneKind == EZoneKind::Stockpile ? FColor(110, 190, 255) : FColor(235, 190, 110));
	const FVector Lift(0.0, 0.0, 8.0);
	UWorld* World = GetWorld();
	// Only the edges with no zone cell beyond them: the zone's outline, holes included.
	for (const colony::CellPos& Cell : Cells)
	{
		const int32 X = Cell.x;
		const int32 Y = Cell.y;
		const float FX = static_cast<float>(X);
		const float FY = static_cast<float>(Y);
		const auto Edge = [&](float AX, float AY, float BX, float BY)
		{
			DrawDebugLine(World, Bridge.SimToWorld(AX, AY, Cell.level) + Lift, Bridge.SimToWorld(BX, BY, Cell.level) + Lift, Color, false, -1.0f, SDPG_Foreground, 5.0f);
		};
		if (!In.Contains(ZpKey(X, Y - 1)))
		{
			Edge(FX, FY, FX + 1.0f, FY);
		}
		if (!In.Contains(ZpKey(X, Y + 1)))
		{
			Edge(FX, FY + 1.0f, FX + 1.0f, FY + 1.0f);
		}
		if (!In.Contains(ZpKey(X - 1, Y)))
		{
			Edge(FX, FY, FX, FY + 1.0f);
		}
		if (!In.Contains(ZpKey(X + 1, Y)))
		{
			Edge(FX + 1.0f, FY, FX + 1.0f, FY + 1.0f);
		}
	}
}

void UOrdersSubsystem::DrawAllZoneOutlines(const USimSubsystem& Bridge) const
{
	RIM_FRAME_PART("zone outlines");
	// Every stockpile and growing zone, unselected ones nearly see-through: a thin, dim line on the edge of each (sneed
	// 2026-12-04, "only a mild outline"). Drawn in the world, so walls and crops hide it; the selected zone's bright one
	// comes on top (DrawZoneOutline).
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	UWorld* World = GetWorld();
	const FVector Lift(0.0, 0.0, 5.0);
	const auto Outline = [&](const std::vector<colony::CellPos>& Cells, const FColor& Color)
	{
		TSet<uint64> In;
		In.Reserve(static_cast<int32>(Cells.size()));
		for (const colony::CellPos& Cell : Cells)
		{
			In.Add(ZpKey(Cell.x, Cell.y));
		}
		for (const colony::CellPos& Cell : Cells)
		{
			const float FX = static_cast<float>(Cell.x);
			const float FY = static_cast<float>(Cell.y);
			const auto Edge = [&](float AX, float AY, float BX, float BY)
			{
				DrawDebugLine(World, Bridge.SimToWorld(AX, AY, Cell.level) + Lift, Bridge.SimToWorld(BX, BY, Cell.level) + Lift, Color, false, -1.0f, SDPG_World, 1.5f);
			};
			if (!In.Contains(ZpKey(Cell.x, Cell.y - 1)))
			{
				Edge(FX, FY, FX + 1.0f, FY);
			}
			if (!In.Contains(ZpKey(Cell.x, Cell.y + 1)))
			{
				Edge(FX, FY + 1.0f, FX + 1.0f, FY + 1.0f);
			}
			if (!In.Contains(ZpKey(Cell.x - 1, Cell.y)))
			{
				Edge(FX, FY, FX, FY + 1.0f);
			}
			if (!In.Contains(ZpKey(Cell.x + 1, Cell.y)))
			{
				Edge(FX + 1.0f, FY, FX + 1.0f, FY + 1.0f);
			}
		}
	};
	Outline(Snapshot.zoneCells, FColor(55, 105, 150));
	Outline(Snapshot.growingZoneCells, FColor(80, 130, 50));
	// Fishing grounds: just the rectangle, on the water.
	for (const colony::FishingGroundView& Ground : Snapshot.waters.grounds)
	{
		const float X0 = static_cast<float>(Ground.rect.minX);
		const float Y0 = static_cast<float>(Ground.rect.minY);
		const float X1 = X0 + static_cast<float>(Ground.rect.sizeX);
		const float Y1 = Y0 + static_cast<float>(Ground.rect.sizeY);
		const colony::Map& Map = Bridge.GetSim()->map();
		const auto Corner = [&](float X, float Y)
		{
			const float Top = Map.heightAt(X, Y) + Map.waterDepthAt(X, Y);
			return Bridge.GetWorldOrigin() + FVector(X * 100.0, Y * 100.0, Top * 100.0) + Lift;
		};
		const auto Side = [&](float AX, float AY, float BX, float BY)
		{
			const int32 Steps = FMath::Clamp(FMath::CeilToInt32(FMath::Max(FMath::Abs(BX - AX), FMath::Abs(BY - AY)) / 4.0f), 1, 64);
			for (int32 I = 0; I < Steps; ++I)
			{
				const float From = static_cast<float>(I) / Steps;
				const float To = (I + 0.6f) / Steps;  // broken, like corks on a line
				DrawDebugLine(World, Corner(FMath::Lerp(AX, BX, From), FMath::Lerp(AY, BY, From)), Corner(FMath::Lerp(AX, BX, To), FMath::Lerp(AY, BY, To)),
					Ground.on ? FColor(55, 140, 150) : FColor(80, 90, 90), false, -1.0f, SDPG_World, 2.0f);
			}
		};
		Side(X0, Y0, X1, Y0);
		Side(X1, Y0, X1, Y1);
		Side(X1, Y1, X0, Y1);
		Side(X0, Y1, X0, Y0);
	}
}

// ---- The crop's details under the cursor -----------------------------------------------------------

void UOrdersSubsystem::DrawCropDetails(const colony::Sim& Sim, colony::DefId Crop, float Scale)
{
	const colony::Def& Def = Sim.defs().get(Crop);
	const colony::DefId Product = Sim.defs().idOf("Things", Def.text("plant.harvestedThingDef"));
	++CropTipFrames;
	ImGui::SetNextWindowSizeConstraints(ImVec2(300.0f * Scale, 0.0f), ImVec2(420.0f * Scale, FLT_MAX));
	ImGui::BeginTooltip();
	ImGui::PushTextWrapPos(400.0f * Scale);
	if (UTexture* Picture = GetTileIcon(Product.valid() ? Product : Crop))
	{
		const float Size = 96.0f * Scale;
		ImGui::Image(ImTextureRef(Picture), ImVec2(Size, Size));
		ImGui::SameLine();
	}
	ImGui::BeginGroup();
	ColonyHud::Title(ZpCapital(Def.label()));
	if (Product.valid())
	{
		ColonyHud::TextColored(ColonyHud::TextDim(), FString::Printf(TEXT("Gives %s"), *ZpCapital(Sim.defs().get(Product).label())));
	}
	ImGui::EndGroup();
	const std::string About = Def.text("description");
	if (!About.empty())
	{
		ColonyHud::TextColored(ColonyHud::TextDim(), UTF8_TO_TCHAR(About.c_str()));
	}
	ImGui::Separator();
	// Days to grow in good soil: growDays round the clock, 13 growing hours a day, times the life pace (as the Grow tool says).
	const double Days = Def.number("plant.growDays", 1.0) * 24.0 / 13.0 / FMath::Max(Sim.plants().growthTuning(), 0.01);
	ColonyHud::Text(FString::Printf(TEXT("Grows in %.1f days (good soil, light and warmth)"), Days));
	if (Def.has("plant.harvestYield"))
	{
		ColonyHud::Text(FString::Printf(TEXT("Harvest: %d %s a plant"), FMath::RoundToInt32(static_cast<float>(Def.number("plant.harvestYield"))),
			Product.valid() ? *FString(UTF8_TO_TCHAR(Sim.defs().get(Product).label().c_str())) : TEXT("")));
	}
	const int32 Skill = FMath::RoundToInt32(static_cast<float>(Def.number("plant.sowMinSkill", 0.0)));
	ColonyHud::Text(Skill > 0 ? FString::Printf(TEXT("Needs Growing skill %d to sow"), Skill) : FString(TEXT("Anyone can sow it")));
	const double Sensitivity = Def.number("plant.fertilitySensitivity", 1.0);
	ColonyHud::Text(FString::Printf(TEXT("Soil matters: %d%%"), FMath::RoundToInt32(static_cast<float>(Sensitivity * 100.0))));
	if (Def.number("plant.fertilityMin", 0.0) > 0.0)
	{
		ColonyHud::Text(FString::Printf(TEXT("Needs soil of at least %d%% fertility"), FMath::RoundToInt32(static_cast<float>(Def.number("plant.fertilityMin") * 100.0))));
	}
	if (Def.has("plant.growMinTemperature") || Def.has("plant.growMaxTemperature"))
	{
		ColonyHud::Text(FString::Printf(TEXT("Grows from %.0f to %.0f C, best %.0f to %.0f C"), Def.number("plant.growMinTemperature", 0.0), Def.number("plant.growMaxTemperature", 58.0),
			Def.number("plant.growOptimalMinTemperature", 6.0), Def.number("plant.growOptimalMaxTemperature", 42.0)));
	}
	if (Def.has("plant.coldDamageBelow"))
	{
		ColonyHud::TextColored(ColonyHud::TextDim(), FString::Printf(TEXT("Frost below %.0f C kills it"), Def.number("plant.coldDamageBelow")));
	}
	if (!Sim.research().unlocked(Def))
	{
		const std::string Needs = Def.text("researchPrerequisite");
		const colony::DefId Project = Sim.defs().idOf("Research", Needs);
		ColonyHud::TextColored(ColonyHud::Warn(), FString::Printf(TEXT("Needs research: %s"), Project.valid() ? *ZpCapital(Sim.defs().get(Project).label()) : UTF8_TO_TCHAR(Needs.c_str())));
	}
	ImGui::PopTextWrapPos();
	ImGui::EndTooltip();
}

// ---- The panel ---------------------------------------------------------------------------------------

void UOrdersSubsystem::DrawZonePanel(USimSubsystem& Bridge, float Scale)
{
	bZonePanelShown = false;
	if (ZoneKind == EZoneKind::None || !Bridge.GetSim())
	{
		return;
	}
	const colony::Sim& Sim = *Bridge.GetSim();
	TArray<colony::CellPos> Cells;
	ZoneCells(Sim, Cells);
	if (Cells.IsEmpty())
	{
		ClearZoneSelection();  // taken out from under it
		return;
	}
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	// Above the Build menu when it is open (sneed: "for stuff like farming it shows above the build interface"), else above the bar.
	const float Bottom = bBuildMenuShown ? static_cast<float>(BuildMenuRect.Min.Y) : ColonyHud::AboveBar(Viewport, Scale);
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x, Bottom), ImGuiCond_Always, ImVec2(0.0f, 1.0f));
	ImGui::SetNextWindowSizeConstraints(ImVec2(420.0f * Scale, 0.0f), ImVec2(FMath::Min(720.0f * Scale, Viewport->Size.x * 0.6f), FMath::Max(200.0f * Scale, Bottom - Viewport->Pos.y - 40.0f * Scale)));
	if (ImGui::Begin("##ZonePanel", nullptr, ColonyHud::BoxFlags()))
	{
		const TCHAR* Icon = ZoneKind == EZoneKind::Fishing ? TEXT("zone_fish") : ZoneKind == EZoneKind::Growing ? TEXT("zone_grow") : (ZoneKind == EZoneKind::Stockpile ? TEXT("zone_stockpile") : TEXT("zone_animal"));
		const FString Title = ZoneKind == EZoneKind::Fishing ? FString::Printf(TEXT("Fishing ground %u"), SelectedZoneId)
			: ZoneKind == EZoneKind::Growing ? FString::Printf(TEXT("Growing zone %u"), SelectedZoneId)
			: ZoneKind == EZoneKind::Stockpile ? FString::Printf(TEXT("Stockpile zone %u"), SelectedZoneId)
			: FString::Printf(TEXT("%s %u"), Sim.husbandry().isPen(SelectedZoneId) ? TEXT("Animal pen") : TEXT("Animal zone"), SelectedZoneId);
		// The title row: the zone's icon, its name, how big it is, close at the right.
		{
			ColonyHud::PushLarge();
			const float Line = ImGui::GetFrameHeight();
			if (UTexture* Picture = HudIcons::Get(Icon, Line * 1.4f))
			{
				const ImVec2 At = ImGui::GetCursorScreenPos();
				ImGui::Dummy(ImVec2(Line * 1.2f, Line));
				HudIcons::Draw(ImGui::GetWindowDrawList(), Picture, ImVec2(At.x + Line * 0.6f, At.y + Line * 0.5f), Line * 1.15f);
				ImGui::SameLine();
			}
			ColonyHud::Text(Title);
			ColonyHud::PopLarge();
			ImGui::SameLine();
			ColonyHud::TextColored(ColonyHud::TextFaint(), FString::Printf(TEXT("%d cells"), Cells.Num()));
			ImGui::SameLine(0.0f, 16.0f * Scale);
			if (ImGui::SmallButton(" x ##ZoneClose"))
			{
				ClearZoneSelection();
			}
			ColonyHud::Tip(TEXT("Close (Esc)"));
		}
		ImGui::Separator();

		if (ZoneKind == EZoneKind::Growing)
		{
			const colony::GrowingZone* Zone = Sim.farming().find(SelectedZoneId);
			const colony::DefId Current = Zone ? Zone->crop : colony::DefId();
			// How the field is doing.
			int32 Sown = 0;
			int32 Ready = 0;
			for (const colony::CellPos& Cell : Cells)
			{
				if (Sim.plants().has(Cell) && Sim.plants().defAt(Cell) == Current)
				{
					++Sown;
					Ready += Sim.farming().readyToHarvest(Cell) ? 1 : 0;
				}
			}
			ColonyHud::TextColored(ColonyHud::TextDim(), FString::Printf(TEXT("%s: %d of %d cells sown, %d ready to harvest"),
				Current.valid() ? *ZpCapital(Sim.defs().get(Current).label()) : TEXT("Nothing"), Sown, Cells.Num(), Ready));
			ColonyHud::Heading(TEXT("Crop"));
			// Every crop as a picture of what it gives; the ones research hasn't opened are dimmed.
			// In about four wide rows, so the panel stays low over the map instead of running up the screen.
			const float Size = 66.0f * Scale;
			const int32 CropCount = static_cast<int32>(Sim.farming().crops().size());
			const int32 PerRow = FMath::Clamp((CropCount + 3) / 4, 5, 9);
			int32 Index = 0;
			UTexture* Fallback = HudIcons::Get(TEXT("zone_grow"), Size);
			for (const colony::DefId Crop : Sim.farming().crops())
			{
				const colony::Def& Def = Sim.defs().get(Crop);
				const colony::DefId Product = Sim.defs().idOf("Things", Def.text("plant.harvestedThingDef"));
				const bool bLocked = !Sim.research().unlocked(Def);
				if (Index % PerRow != 0)
				{
					ImGui::SameLine();
				}
				FString Name = ZpCapital(Def.label());
				Name.RemoveFromEnd(TEXT(" plant"));
				// The painted crop icon (assets/ui/icons/crop_<name>.png, ChatGPT, sneed 2026-12-09) first, else the picture of its harvest.
				FString CropIcon = FString(UTF8_TO_TCHAR(Def.defName().c_str())).ToLower();
				CropIcon.RemoveFromStart(TEXT("plant_"));
				UTexture* Painted = HudIcons::Get(TEXT("crop_") + CropIcon, Size);
				if (ZpPictureButton(FString::Printf(TEXT("##crop%d"), Index), Painted ? nullptr : GetTileIcon(Product.valid() ? Product : Crop), Painted ? Painted : Fallback, Name, Crop == Current, bLocked, Size, Scale))
				{
					if (bLocked)
					{
						Say(TEXT("Research it first"));
					}
					else if (Crop != Current)
					{
						Submit(colony::SetGrowingZoneCropCommand{SelectedZoneId, Def.defName()});
						GrowCrop = Crop;  // the next field drawn sows it too
						FlushIfPaused();
					}
				}
				if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNone))
				{
					DrawCropDetails(Sim, Crop, Scale);
				}
				++Index;
			}
		}
		else if (ZoneKind == EZoneKind::Stockpile)
		{
			const colony::StockpileZone* Zone = Sim.zones().find(SelectedZoneId);
			// Priority: haulers move things to a higher one.
			ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Priority"));
			ImGui::SameLine();
			for (int32 P = static_cast<int32>(colony::StoragePriority::Low); P <= static_cast<int32>(colony::StoragePriority::Critical); ++P)
			{
				const colony::StoragePriority Priority = static_cast<colony::StoragePriority>(P);
				if (P > static_cast<int32>(colony::StoragePriority::Low))
				{
					ImGui::SameLine();
				}
				if (ColonyHud::Button(FString::Printf(TEXT("%s##prio%d"), *ZpCapital(colony::storagePriorityName(Priority)), P), Zone && Zone->priority == Priority) && Zone &&
					Zone->priority != Priority)
				{
					Submit(colony::SetStockpilePriorityCommand{SelectedZoneId, Priority});
					FlushIfPaused();
				}
			}
			ColonyHud::Tip(TEXT("Haulers carry things to a stockpile of higher priority"));

			// What it takes: the items by group, each with its picture.
			struct FItem
			{
				colony::DefId Def;
				FString Label;
				bool bAllowed;
			};
			TArray<FItem> Groups[ZpGroupCount];
			const FString Search = FString(UTF8_TO_TCHAR(ZoneSearch)).TrimStartAndEnd();
			for (const colony::DefId Id : Sim.defs().idsOfKind("Things"))
			{
				const colony::Def& Def = Sim.defs().get(Id);
				if (Def.text("category") != "Item" || Def.flag("mechOnly"))
				{
					continue;
				}
				FItem Item;
				Item.Def = Id;
				Item.Label = ZpCapital(Def.label());
				if (!Search.IsEmpty() && !Item.Label.Contains(Search))
				{
					continue;
				}
				Item.bAllowed = !Zone || Zone->allows(Id);
				Groups[ZpGroupOf(Def)].Add(Item);
			}
			const auto SetAll = [this, &Sim](const TArray<FItem>& Items, bool bAllow)
			{
				for (const FItem& Item : Items)
				{
					if (Item.bAllowed != bAllow)
					{
						Submit(colony::SetStockpileAllowedCommand{SelectedZoneId, Sim.defs().get(Item.Def).defName(), bAllow});
					}
				}
			};
			ImGui::SetNextItemWidth(200.0f * Scale);
			ImGui::InputTextWithHint("##ZoneSearch", "Search items", ZoneSearch, sizeof(ZoneSearch));
			ImGui::SameLine();
			bool bChanged = false;
			if (ColonyHud::Button(TEXT("Allow all")))
			{
				for (const TArray<FItem>& Items : Groups)
				{
					SetAll(Items, true);
				}
				bChanged = true;
			}
			ImGui::SameLine();
			if (ColonyHud::Button(TEXT("Clear all")))
			{
				for (const TArray<FItem>& Items : Groups)
				{
					SetAll(Items, false);
				}
				bChanged = true;
			}
			const float ListHeight = FMath::Min(380.0f * Scale, FMath::Max(160.0f * Scale, Bottom - Viewport->Pos.y - 260.0f * Scale));
			if (ImGui::BeginChild("##ZoneFilter", ImVec2(FMath::Max(ImGui::GetContentRegionAvail().x, 400.0f * Scale), ListHeight), ImGuiChildFlags_Borders))
			{
				const float Row = ImGui::GetFrameHeight();
				for (int32 G = 0; G < ZpGroupCount; ++G)
				{
					const TArray<FItem>& Items = Groups[G];
					if (Items.IsEmpty())
					{
						continue;
					}
					int32 Allowed = 0;
					for (const FItem& Item : Items)
					{
						Allowed += Item.bAllowed ? 1 : 0;
					}
					ImGui::PushID(G);
					// The group's box: ticked, empty, or a dash for some.
					bool bAll = Allowed == Items.Num();
					if (Allowed > 0 && !bAll)
					{
						ImGui::PushItemFlag(ImGuiItemFlags_MixedValue, true);
					}
					if (ImGui::Checkbox("##group", &bAll))
					{
						SetAll(Items, Allowed != Items.Num());
						bChanged = true;
					}
					if (Allowed > 0 && Allowed != Items.Num())
					{
						ImGui::PopItemFlag();
					}
					ImGui::SameLine();
					const bool bOpen = ImGui::TreeNodeEx("##tree", Search.IsEmpty() ? ImGuiTreeNodeFlags_None : ImGuiTreeNodeFlags_DefaultOpen, "%s  (%d of %d)",
						TCHAR_TO_UTF8(ZpGroupNames[G]), Allowed, Items.Num());
					if (bOpen)
					{
						for (int32 I = 0; I < Items.Num(); ++I)
						{
							const FItem& Item = Items[I];
							ImGui::PushID(I);
							bool bTick = Item.bAllowed;
							if (ImGui::Checkbox("##item", &bTick))
							{
								Submit(colony::SetStockpileAllowedCommand{SelectedZoneId, Sim.defs().get(Item.Def).defName(), bTick});
								bChanged = true;
							}
							ImGui::SameLine();
							if (UTexture* Picture = GetTileIcon(Item.Def))
							{
								ImGui::Image(ImTextureRef(Picture), ImVec2(Row, Row));
							}
							else
							{
								ImGui::Dummy(ImVec2(Row, Row));
							}
							ImGui::SameLine();
							ColonyHud::TextColored(Item.bAllowed ? ColonyHud::TextMain() : ColonyHud::TextFaint(), Item.Label);
							if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
							{
								const std::string About = Sim.defs().get(Item.Def).text("description");
								if (!About.empty())
								{
									ImGui::SetNextWindowSizeConstraints(ImVec2(0.0f, 0.0f), ImVec2(380.0f * Scale, FLT_MAX));
									ImGui::BeginTooltip();
									ImGui::PushTextWrapPos(360.0f * Scale);
									ColonyHud::Title(Item.Label);
									ColonyHud::TextColored(ColonyHud::TextDim(), UTF8_TO_TCHAR(About.c_str()));
									ImGui::PopTextWrapPos();
									ImGui::EndTooltip();
								}
							}
							ImGui::PopID();
						}
						ImGui::TreePop();
					}
					ImGui::PopID();
				}
			}
			ImGui::EndChild();
			if (bChanged)
			{
				FlushIfPaused();
			}
		}
		else if (ZoneKind == EZoneKind::Fishing)
		{
			DrawFishingGround(Sim, Scale);
		}
		else if (ZoneKind == EZoneKind::Animal)
		{
			const colony::AnimalZone* Zone = Sim.husbandry().findZone(SelectedZoneId);
			const bool bPen = Sim.husbandry().isPen(SelectedZoneId);
			ColonyHud::TextColored(ColonyHud::TextDim(), bPen ? FString(TEXT("Fenced in all round: animals in it can't wander off."))
				: FString(TEXT("Not fenced in yet: ring it with fence and a fence gate (Structure) to make a pen.")));
			ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Pick it for animals in the Animals tab."));
			bool bBreeding = Zone && !Zone->breedingOff;
			if (ImGui::Checkbox("Animals in it may breed", &bBreeding))
			{
				Submit(colony::SetBreedingCommand{colony::kNoEntity, SelectedZoneId, bBreeding});
				FlushIfPaused();
			}
		}

		// Delete: a second press within three seconds.
		ImGui::Separator();
		const bool bArmed = FPlatformTime::Seconds() < ZoneDeleteArmedUntil;
		if (ColonyHud::Button(bArmed ? TEXT("Press again to delete##ZoneDelete") : TEXT("Delete zone##ZoneDelete"), bArmed))
		{
			if (!bArmed)
			{
				ZoneDeleteArmedUntil = FPlatformTime::Seconds() + 3.0;
			}
			else
			{
				const bool bBack = ZoneKind != EZoneKind::Fishing;
				DeletePickedZone(Bridge);
				Say(FString::Printf(TEXT("%s deleted%s"), *Title, bBack ? TEXT(" (Ctrl+Z puts it back)") : TEXT("")));
			}
		}
		ColonyHud::Tip(TEXT("Takes the whole zone away (Delete does it at once; Ctrl+Z puts it back)"));
		const ImVec2 Pos = ImGui::GetWindowPos();
		const ImVec2 WindowSize = ImGui::GetWindowSize();
		ZonePanelRect = FBox2D(FVector2D(Pos.x, Pos.y), FVector2D(Pos.x + WindowSize.x, Pos.y + WindowSize.y));
		bZonePanelShown = true;
	}
	ImGui::End();
	if (!bBuildMenuOpen)
	{
		UpdateTileIcons();  // the Build menu makes one a frame while it is open
	}
}

void UOrdersSubsystem::DrawFishingGround(const colony::Sim& Sim, float Scale)
{
	const USimSubsystem* Bridge = GetBridge();
	const colony::FishingGroundView* Ground = nullptr;
	for (const colony::FishingGroundView& G : Bridge->GetCurrentSnapshot().waters.grounds)
	{
		Ground = G.id == SelectedZoneId ? &G : Ground;
	}
	if (!Ground)
	{
		return;
	}
	const TCHAR* const Water = Ground->water == colony::WaterKind::Sea ? TEXT("sea") : Ground->water == colony::WaterKind::River ? TEXT("river")
		: Ground->water == colony::WaterKind::Lake ? TEXT("lake") : TEXT("pond");
	const int32 Percent = FMath::RoundToInt32(Ground->full * 100.0f);
	// How it stands with the fish, in words first.
	const TCHAR* const State = Percent >= 75 ? TEXT("full of fish") : Percent >= 45 ? TEXT("well stocked") : Percent >= 20 ? TEXT("thinned out") : TEXT("nearly fished out");
	ColonyHud::TextColored(Percent >= 45 ? ColonyHud::Good() : Percent >= 20 ? ColonyHud::Warn() : ColonyHud::Bad(),
		FString::Printf(TEXT("This %s is %s: %d of 100"), Water, State, Percent));
	FString Kinds;
	for (const colony::DefId Kind : Ground->kinds)
	{
		Kinds += (Kinds.IsEmpty() ? TEXT("") : TEXT(", ")) + FString(UTF8_TO_TCHAR(Sim.defs().get(Kind).label().c_str()));
	}
	ColonyHud::TextColored(ColonyHud::TextDim(), Kinds.IsEmpty() ? FString(TEXT("Nothing left that bites.")) : FString::Printf(TEXT("Mostly %s."), *Kinds));
	bool bOn = Ground->on;
	const int32 Stored = FMath::RoundToInt32(Ground->keep * 100.0f);
	if (!bFishKeepHeld)
	{
		FishKeep = Stored;
	}
	bool bSend = ImGui::Checkbox("Fish here", &bOn);
	ColonyHud::Text(TEXT("Leave this much in the water"));
	ImGui::SetNextItemWidth(260.0f * Scale);
	ImGui::SliderInt("##FishKeep", &FishKeep, 0, 90, "%d of 100");
	bFishKeepHeld = ImGui::IsItemActive();
	bSend = bSend || ImGui::IsItemDeactivatedAfterEdit();
	ColonyHud::Tip(TEXT("They stop at this mark and wait for the fish to grow back. Half is safe for ever. Under a tenth the young ones run out and the water stays poor for seasons."));
	if (bSend)
	{
		colony::WaterOrderCommand Set;
		Set.action = "setGround";
		Set.boat = SelectedZoneId;
		Set.x = bOn ? 1.0f : 0.0f;
		Set.y = FishKeep / 100.0f;
		Submit(std::move(Set));
		FlushIfPaused();
	}
}

void UOrdersSubsystem::RememberZone(const USimSubsystem& Bridge, const TArray<colony::CellPos>& Cells)
{
	const colony::Sim* Sim = Bridge.GetSim();
	if (!Sim || ZoneKind == EZoneKind::None || Cells.IsEmpty())
	{
		return;
	}
	FUndoStep Step;
	Step.bZone = true;
	Step.Zone.kind = ZoneKind == EZoneKind::Stockpile ? 0 : (ZoneKind == EZoneKind::Growing ? 1 : 2);
	for (const colony::CellPos& Cell : Cells)
	{
		Step.Zone.cells.push_back(Cell);
	}
	if (ZoneKind == EZoneKind::Stockpile)
	{
		if (const colony::StockpileZone* Zone = Sim->zones().find(SelectedZoneId))
		{
			Step.Zone.priority = Zone->priority;
			for (const colony::DefId Def : Zone->disallowed)
			{
				Step.Zone.disallowed.push_back(Sim->defs().get(Def).defName());
			}
		}
	}
	else if (ZoneKind == EZoneKind::Growing)
	{
		if (const colony::GrowingZone* Zone = Sim->farming().find(SelectedZoneId); Zone && Zone->crop.valid())
		{
			Step.Zone.crop = Sim->defs().get(Zone->crop).defName();
		}
	}
	PushUndo(MoveTemp(Step));
}

void UOrdersSubsystem::DeletePickedZone(USimSubsystem& Bridge)
{
	const colony::Sim* Sim = Bridge.GetSim();
	if (!Sim || ZoneKind == EZoneKind::None)
	{
		return;
	}
	if (ZoneKind == EZoneKind::Fishing)
	{
		colony::WaterOrderCommand Drop;
		Drop.action = "removeGround";
		Drop.boat = SelectedZoneId;
		Submit(std::move(Drop));
		ClearZoneSelection();
		FlushIfPaused();
		return;
	}
	TArray<colony::CellPos> Cells;
	ZoneCells(*Sim, Cells);
	RememberZone(Bridge, Cells);
	TArray<colony::CellRect> Runs;
	ZpRuns(Cells, Runs);
	for (const colony::CellRect& Run : Runs)
	{
		if (ZoneKind == EZoneKind::Growing)
		{
			Submit(colony::RemoveGrowingZoneCellsCommand{Run});
		}
		else if (ZoneKind == EZoneKind::Stockpile)
		{
			Submit(colony::RemoveZoneCellsCommand{Run});
		}
		else
		{
			Submit(colony::RemoveAnimalZoneCellsCommand{Run});
		}
	}
	ClearZoneSelection();
	FlushIfPaused();
}
