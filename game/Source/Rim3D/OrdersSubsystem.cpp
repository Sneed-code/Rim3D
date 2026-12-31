#include "OrdersSubsystem.h"
#include "FrameCost.h"
#include "RoadSubsystem.h"
#include "BuildIntoBar.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/LineBatchComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "UnrealClient.h"
#include "Widgets/SViewport.h"
#include "Components/SceneComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ConfigCacheIni.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

#include <imgui.h>

#include "ColonyHudStyle.h"
#include "HudIcons.h"
#include "HudLayout.h"

#include "BuildingSubsystem.h"
#include "ColonyHudSubsystem.h"
#include "LevelsSubsystem.h"
#include "BlueprintSubsystem.h"
#include "DefensePanelSubsystem.h"
#include "OverseerPawn.h"
#include "OverseerSubsystem.h"
#include "PowersPanelSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "BoatSubsystem.h"
#include "ConvoySubsystem.h"
#include "SimSubsystem.h"
#include "TerrainDraw.h"
#include "VisualMesh.h"
#include "WireSubsystem.h"

#include "ColonySim/BuildPlanner.h"
#include "ColonySim/Roads.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Designations.h"
#include "ColonySim/Farming.h"
#include "ColonySim/GlassHouses.h"
#include "ColonySim/Floors.h"
#include "ColonySim/InsectLair.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Things.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Research.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Attendants.h"
#include "ColonySim/Social.h"
#include "ColonySim/Windows.h"
#include "ColonySim/PitchedRoofs.h"
#include "ColonySim/UpperFloors.h"

#include <string>
#include <vector>

DEFINE_LOG_CATEGORY_STATIC(LogOrders, Log, All);

static TAutoConsoleVariable<int32> CVarOrdersClickFirst(TEXT("Orders.ClickFirst"), 1,
	TEXT("1: a left press on the world with an orders tool in hand is taken ahead of the ImGui overlay whenever no ImGui window is under the cursor. ")
	TEXT("0: the old way, through ImGui's want-the-mouse flag and the overseer pawn's key binding (smoke test orders_world shows the difference)."));

namespace
{
	TAutoConsoleVariable<int32> GOrdersMarks(
		TEXT("Orders.Marks"), 1, TEXT("1 draws the marks of the orders (mine, cut, harvest, deconstruct, stockpile cells), 0 hides them."), ECVF_Default);

	// The same flat-colour material as the terrain and buildings, and the see-through one the BuildingMaterials commandlet makes.
	const TCHAR* const OrdSolidMaterialPath = TEXT("/Engine/EngineDebugMaterials/VertexColorMaterial.VertexColorMaterial");
	const TCHAR* const OrdGhostMaterialPath = TEXT("/Game/Rim3D/Generated/Buildings/M_BuildingGhost.M_BuildingGhost");

	// What an overlay instance is. The key of a component is the kind times 10000 plus the post height in 50 cm steps.
	constexpr int32 OrdMine = 1;
	constexpr int32 OrdCut = 2;
	constexpr int32 OrdHarvest = 3;
	constexpr int32 OrdDeconstruct = 4;
	constexpr int32 OrdZoneTile = 5;
	constexpr int32 OrdZoneRing = 6;
	constexpr int32 OrdGrowTile = 7;
	constexpr int32 OrdGrowRing = 8;
	constexpr int32 OrdLandTile = 9;
	constexpr int32 OrdLandRing = 10;
	constexpr int32 OrdAreaRing = 11;
	constexpr int32 OrdAnimalRing = 12;
	constexpr int32 OrdZoneTileSel = 13;
	constexpr int32 OrdGrowTileSel = 14;
	constexpr int32 OrdRoofRing = 15;
	constexpr int32 OrdNoRoofRing = 16;
	constexpr int32 OrdKeyScale = 10000;

	constexpr int32 OrdMaxBuildOrigins = 600;
	// The tiles' hotkeys, in tile order: letters the overseer view uses for nothing else (not B build, I inventory,
	// O overseer, R turn, Y take over).
	const TCHAR* const OrdTileKeys = TEXT("ZXCVNMGHJKLUPT");
	constexpr int32 OrdPostMineCm = 150;
	constexpr double OrdMessageSeconds = 4.0;

	const FLinearColor OrdMineColor = FLinearColor::FromSRGBColor(FColor(255, 140, 30));
	const FLinearColor OrdCutColor = FLinearColor::FromSRGBColor(FColor(70, 210, 70));
	const FLinearColor OrdHarvestColor = FLinearColor::FromSRGBColor(FColor(245, 215, 50));
	const FLinearColor OrdDeconstructColor = FLinearColor::FromSRGBColor(FColor(225, 50, 50));
	const FLinearColor OrdZoneColor = FLinearColor::FromSRGBColor(FColor(60, 150, 230));
	const FLinearColor OrdGrowColor = FLinearColor::FromSRGBColor(FColor(120, 200, 60));
	const FLinearColor OrdLandColor = FLinearColor::FromSRGBColor(FColor(250, 185, 40));
	const FLinearColor OrdAreaColor = FLinearColor::FromSRGBColor(FColor(120, 150, 240));
	const FLinearColor OrdAnimalColor = FLinearColor::FromSRGBColor(FColor(205, 150, 90));
	const FLinearColor OrdRoofColor = FLinearColor::FromSRGBColor(FColor(110, 200, 255));
	const FLinearColor OrdNoRoofColor = FLinearColor::FromSRGBColor(FColor(235, 80, 70));

	bool OrdIsRoofTool(EOrderTool Tool)
	{
		return Tool == EOrderTool::RoofArea || Tool == EOrderTool::NoRoofArea || Tool == EOrderTool::ClearRoofArea;
	}

	uint64 OrdMix(uint64 Seed, uint64 Value)
	{
		Seed ^= Value + 0x9E3779B97F4A7C15ULL + (Seed << 6) + (Seed >> 2);
		return Seed;
	}

	uint64 OrdCellKey(int32 X, int32 Y)
	{
		return (static_cast<uint64>(static_cast<uint32>(X)) << 32) | static_cast<uint32>(Y);
	}

	colony::CellRect OrdRectOf(const colony::CellPos A, const colony::CellPos B)
	{
		const int32 MinX = FMath::Min(A.x, B.x);
		const int32 MinY = FMath::Min(A.y, B.y);
		return colony::CellRect{MinX, MinY, FMath::Abs(A.x - B.x) + 1, FMath::Abs(A.y - B.y) + 1, A.level};
	}

	/** The cells a building, plan or frame covers, from its snapshot entry. */
	colony::CellRect OrdThingRect(const colony::ThingView& View)
	{
		return colony::CellRect{FMath::RoundToInt32(View.x - static_cast<float>(View.sizeX) * 0.5f), FMath::RoundToInt32(View.y - static_cast<float>(View.sizeY) * 0.5f),
			FMath::Max(1, View.sizeX), FMath::Max(1, View.sizeY), View.level};
	}

	bool OrdOverlap(const colony::CellRect& A, const colony::CellRect& B)
	{
		return A.level == B.level && A.minX < B.minX + B.sizeX && B.minX < A.minX + A.sizeX && A.minY < B.minY + B.sizeY && B.minY < A.minY + A.sizeY;
	}

	/** A corner of a cell on the surface that is drawn (the rock block included; an upper level's floor height), lifted a little so lines don't sink into the ground. */
	FVector OrdCorner(const USimSubsystem& Bridge, int32 X, int32 Y, int32 Level)
	{
		const colony::Map& Map = Bridge.GetSim()->map();
		FVector Point = Bridge.SimToWorld(FMath::Clamp(static_cast<float>(X), 0.0f, static_cast<float>(Map.width()) - 0.01f),
			FMath::Clamp(static_cast<float>(Y), 0.0f, static_cast<float>(Map.height()) - 0.01f), Level);
		double Bonus = 0.0;
		for (int32 DY = -1; DY <= 0 && Level == 0; ++DY)
		{
			for (int32 DX = -1; DX <= 0; ++DX)
			{
				Bonus = FMath::Max(Bonus, TerrainDraw::SurfaceBonusCm(Map, X + DX + 0.5, Y + DY + 0.5));
			}
		}
		Point.Z += Bonus + 8.0;
		return Point;
	}

	/** The top of a cell's drawn surface (the highest corner, the rock block included), in world units. */
	double OrdCellTopCm(const USimSubsystem& Bridge, int32 X, int32 Y)
	{
		const colony::Map& Map = Bridge.GetSim()->map();
		float High = -1.0e9f;
		for (int32 DY = 0; DY <= 1; ++DY)
		{
			for (int32 DX = 0; DX <= 1; ++DX)
			{
				High = FMath::Max(High, Map.groundHeight(FMath::Clamp(X + DX, 0, Map.width() - 1), FMath::Clamp(Y + DY, 0, Map.height() - 1)));
			}
		}
		return Bridge.GetWorldOrigin().Z + static_cast<double>(High) * 100.0 + TerrainDraw::SurfaceBonusCm(Map, X + 0.5, Y + 0.5);
	}

	/** A cell rectangle's outline on the ground. InsetCm pulls it in from the cells' edges: two outlines of different colours
	 *  on the same edge (a red cell beside a green one in a drag, a blueprint's part on its area's border) drew the same
	 *  line twice and flickered between the colours (sneed 2026-12-08). */
	constexpr float OrdFootprintInsetCm = 5.0f;  // each planned footprint's outline, inside its cells' edges

	void OrdDrawRect(UWorld* World, const USimSubsystem& Bridge, const colony::CellRect& Rect, const FColor& Color, float Thickness, float InsetCm = 0.0f, ULineBatchComponent* Into = nullptr)
	{
		const FVector Mid = Bridge.SimToWorld(static_cast<float>(Rect.minX) + static_cast<float>(Rect.sizeX) * 0.5f,
			static_cast<float>(Rect.minY) + static_cast<float>(Rect.sizeY) * 0.5f, Rect.level);
		const auto Inset = [&](FVector Point)
		{
			if (InsetCm > 0.0f)
			{
				Point.X += FMath::Sign(Mid.X - Point.X) * InsetCm;
				Point.Y += FMath::Sign(Mid.Y - Point.Y) * InsetCm;
			}
			return Point;
		};
		const auto Segment = [&](int32 X0, int32 Y0, int32 X1, int32 Y1)
		{
			// Each end pulled in towards the middle on both axes, judged from the segment's ends together, so a run of
			// segments along one edge stays one straight line.
			const FVector A = OrdCorner(Bridge, X0, Y0, Rect.level);
			const FVector B = OrdCorner(Bridge, X1, Y1, Rect.level);
			FVector AIn = Inset(A);
			FVector BIn = Inset(B);
			if (X0 == X1)
			{
				AIn.Y = A.Y + (Y0 == Rect.minY ? FMath::Sign(Mid.Y - A.Y) * InsetCm : 0.0);
				BIn.Y = B.Y + (Y1 == Rect.minY + Rect.sizeY ? FMath::Sign(Mid.Y - B.Y) * InsetCm : 0.0);
			}
			else
			{
				AIn.X = A.X + (X0 == Rect.minX ? FMath::Sign(Mid.X - A.X) * InsetCm : 0.0);
				BIn.X = B.X + (X1 == Rect.minX + Rect.sizeX ? FMath::Sign(Mid.X - B.X) * InsetCm : 0.0);
			}
			if (Into)
			{
				Into->DrawLine(AIn, BIn, FLinearColor(Color), SDPG_Foreground, Thickness, 0.0f);  // stays until it is flushed
				return;
			}
			DrawDebugLine(World, AIn, BIn, Color, false, -1.0f, SDPG_Foreground, Thickness);
		};
		for (int32 X = Rect.minX; X < Rect.minX + Rect.sizeX; ++X)
		{
			Segment(X, Rect.minY, X + 1, Rect.minY);
			Segment(X, Rect.minY + Rect.sizeY, X + 1, Rect.minY + Rect.sizeY);
		}
		for (int32 Y = Rect.minY; Y < Rect.minY + Rect.sizeY; ++Y)
		{
			Segment(Rect.minX, Y, Rect.minX, Y + 1);
			Segment(Rect.minX + Rect.sizeX, Y, Rect.minX + Rect.sizeX, Y + 1);
		}
	}

	FColor OrdToolColor(EOrderTool Tool)
	{
		switch (Tool)
		{
			case EOrderTool::Mine: return FColor(255, 140, 30);
			case EOrderTool::Chop: return FColor(70, 210, 70);
			case EOrderTool::Harvest: return FColor(245, 215, 50);
			case EOrderTool::Stockpile: return FColor(60, 150, 230);
			case EOrderTool::RemoveZone: return FColor(160, 160, 170);
			case EOrderTool::Grow: return FColor(120, 200, 60);
			case EOrderTool::FishingGround: return FColor(70, 190, 200);
			case EOrderTool::LandingZone: return FColor(250, 185, 40);
			case EOrderTool::RemoveLandingZone: return FColor(160, 160, 170);
			case EOrderTool::Cancel: return FColor(255, 255, 255);
			case EOrderTool::Deconstruct: return FColor(225, 50, 50);
			case EOrderTool::RemoveFloor: return FColor(200, 120, 60);
			case EOrderTool::LevelEarth: return FColor(170, 120, 70);
			case EOrderTool::CancelEarth: return FColor(160, 160, 170);
			case EOrderTool::PaintArea: return FColor(120, 150, 240);
			case EOrderTool::EraseArea: return FColor(160, 160, 170);
			case EOrderTool::AnimalZone: return FColor(205, 150, 90);
			case EOrderTool::Tame: return FColor(120, 200, 230);
			case EOrderTool::Hunt: return FColor(230, 90, 70);
			case EOrderTool::Slaughter: return FColor(190, 60, 60);
			case EOrderTool::BlueprintArea: return FColor(90, 170, 255);
			case EOrderTool::RoofArea: return FColor(110, 200, 255);
			case EOrderTool::NoRoofArea: return FColor(235, 80, 70);
			case EOrderTool::ClearRoofArea: return FColor(160, 160, 170);
			default: return FColor(255, 255, 255);
		}
	}

	FString OrdCapital(const std::string& Text)
	{
		FString Out = UTF8_TO_TCHAR(Text.c_str());
		if (!Out.IsEmpty())
		{
			Out[0] = FChar::ToUpper(Out[0]);
		}
		return Out;
	}

	/** What the strip above the tiles calls a tool. */
	const TCHAR* OrdToolLabel(EOrderTool Tool)
	{
		switch (Tool)
		{
			case EOrderTool::Stockpile: return TEXT("Stockpile zone");
			case EOrderTool::RemoveZone: return TEXT("Remove zone");
			case EOrderTool::Mine: return TEXT("Mine");
			case EOrderTool::Chop: return TEXT("Chop trees");
			case EOrderTool::Harvest: return TEXT("Harvest");
			case EOrderTool::Cancel: return TEXT("Cancel");
			case EOrderTool::Deconstruct: return TEXT("Deconstruct");
			case EOrderTool::Grow: return TEXT("Growing zone");
			case EOrderTool::FishingGround: return TEXT("Fishing ground");
			case EOrderTool::RemoveFloor: return TEXT("Remove floor");
			case EOrderTool::AnimalZone: return TEXT("Animal zone");
			case EOrderTool::Tame: return TEXT("Tame");
			case EOrderTool::Hunt: return TEXT("Hunt");
			case EOrderTool::Slaughter: return TEXT("Slaughter");
			case EOrderTool::RoofArea: return TEXT("Add roof area");
			case EOrderTool::NoRoofArea: return TEXT("No roof area");
			case EOrderTool::ClearRoofArea: return TEXT("Remove roof area");
			case EOrderTool::Road: return TEXT("Roads");
			default: return TEXT("Build");
		}
	}

	const TCHAR* OrdToolName(EOrderTool Tool)
	{
		switch (Tool)
		{
			case EOrderTool::None: return TEXT("None");
			case EOrderTool::Build: return TEXT("Build");
			case EOrderTool::Stockpile: return TEXT("Stockpile");
			case EOrderTool::RemoveZone: return TEXT("RemoveZone");
			case EOrderTool::Mine: return TEXT("Mine");
			case EOrderTool::Chop: return TEXT("Chop");
			case EOrderTool::Harvest: return TEXT("Harvest");
			case EOrderTool::Cancel: return TEXT("Cancel");
			case EOrderTool::Deconstruct: return TEXT("Deconstruct");
			case EOrderTool::Grow: return TEXT("Grow");
			case EOrderTool::FishingGround: return TEXT("Fish");
			case EOrderTool::RemoveFloor: return TEXT("RemoveFloor");
			case EOrderTool::LandingZone: return TEXT("LandingZone");
			case EOrderTool::RemoveLandingZone: return TEXT("RemoveLandingZone");
			case EOrderTool::LevelEarth: return TEXT("LevelEarth");
			case EOrderTool::CancelEarth: return TEXT("CancelEarth");
			case EOrderTool::PaintArea: return TEXT("PaintArea");
			case EOrderTool::EraseArea: return TEXT("EraseArea");
			case EOrderTool::AnimalZone: return TEXT("AnimalZone");
			case EOrderTool::Tame: return TEXT("Tame");
			case EOrderTool::Hunt: return TEXT("Hunt");
			case EOrderTool::Slaughter: return TEXT("Slaughter");
			case EOrderTool::BlueprintArea: return TEXT("BlueprintArea");
			case EOrderTool::BlueprintPaste: return TEXT("BlueprintPaste");
			case EOrderTool::Road: return TEXT("Road");
			case EOrderTool::PanelPick: return TEXT("PanelPick");
			case EOrderTool::RoofArea: return TEXT("RoofArea");
			case EOrderTool::NoRoofArea: return TEXT("NoRoofArea");
			case EOrderTool::ClearRoofArea: return TEXT("ClearRoofArea");
		}
		return TEXT("?");
	}

	/** The painted icon of a tool (assets/ui/icons), empty for one that has none. */
	const TCHAR* OrdToolIcon(EOrderTool Tool)
	{
		switch (Tool)
		{
			case EOrderTool::Stockpile: return TEXT("zone_stockpile");
			case EOrderTool::RemoveZone: return TEXT("zone_remove");
			case EOrderTool::Mine: return TEXT("order_mine");
			case EOrderTool::Chop: return TEXT("order_chop");
			case EOrderTool::Harvest: return TEXT("order_harvest");
			case EOrderTool::Cancel: return TEXT("order_cancel");
			case EOrderTool::Deconstruct: return TEXT("order_deconstruct");
			case EOrderTool::Grow: return TEXT("zone_grow");
			case EOrderTool::FishingGround: return TEXT("zone_fish");
			case EOrderTool::RemoveFloor: return TEXT("order_remove_floor");
			case EOrderTool::LandingZone: return TEXT("zone_landing");
			case EOrderTool::RemoveLandingZone: return TEXT("zone_remove_landing");
			case EOrderTool::LevelEarth: return TEXT("earth_level");
			case EOrderTool::CancelEarth: return TEXT("earth_cancel");
			case EOrderTool::PaintArea: return TEXT("area_paint");
			case EOrderTool::EraseArea: return TEXT("area_erase");
			case EOrderTool::AnimalZone: return TEXT("zone_animal");
			case EOrderTool::Tame: return TEXT("order_tame");
			case EOrderTool::Hunt: return TEXT("order_hunt");
			case EOrderTool::Slaughter: return TEXT("order_slaughter");
			case EOrderTool::RoofArea: return TEXT("order_roof_area");
			case EOrderTool::NoRoofArea: return TEXT("order_no_roof_area");
			case EOrderTool::ClearRoofArea: return TEXT("order_clear_roof_area");
			case EOrderTool::BlueprintArea: return TEXT("order_blueprint_area");
			default: return TEXT("");
		}
	}

	/** The painted icon of a Build menu category: "cat_" and its name in lower case ("cat_structure", "cat_recreation"). */
	FString OrdCategoryIcon(const FString& Category)
	{
		return TEXT("cat_") + Category.ToLower().Replace(TEXT(" "), TEXT("_"));
	}

	void OrdText(const FString& Text)
	{
		const FTCHARToUTF8 Utf8(*Text);
		ImGui::TextUnformatted(Utf8.Get(), Utf8.Get() + Utf8.Length());
	}
	/** The painted icon of a road tile: "road_track", "road_avenue"... for a kind, else the tool's. */
	FString OrdRoadIcon(ERoadToolMode Mode, const FString& Kind)
	{
		switch (Mode)
		{
			case ERoadToolMode::Crossing: return TEXT("road_crossing");
			case ERoadToolMode::Repair: return TEXT("road_repair");
			case ERoadToolMode::Remove: return TEXT("road_remove");
			default: return TEXT("road_") + Kind.ToLower();
		}
	}
	/** A road tile is lit when the road tool in hand does what it does (and draws its kind). */
	bool OrdRoadTileActive(UWorld* World, ERoadToolMode Mode, const FString& Kind)
	{
		const URoadSubsystem* Roads = World ? World->GetSubsystem<URoadSubsystem>() : nullptr;
		return Roads && Roads->GetMode() == Mode && (Mode != ERoadToolMode::Draw || Roads->GetKind() == Kind);
	}
}

namespace
{
	/**
	 * Left button events for the orders tools, before the ImGui overlay's own input processor sees them. That processor swallows
	 * every mouse press while ImGui's io.WantCaptureMouse is set, and that flag also stays set while ImGui believes some mouse button
	 * is still held (a release it never got), so a press on the ground with a tool in hand could die there without a word, while
	 * the bar's own buttons kept working. Here a world press needs only that no ImGui window or popup is under the cursor.
	 */
	/** A list entry with a small picture before its name, no taller than the text (sneed 2026-12-10: "add little icons next
	 *  to the dropdown lists for items ie rice etc - not bigger than text"). */
	bool OrdIconSelectable(UTexture* Icon, const FString& Label, bool bSelected)
	{
		const float Line = ImGui::GetTextLineHeight();
		const ImVec2 At = ImGui::GetCursorScreenPos();
		const float Space = FMath::Max(1.0f, ImGui::CalcTextSize(" ").x);
		const int32 Pad = Icon ? FMath::CeilToInt32((Line + Space) / Space) : 0;
		const bool bPicked = ImGui::Selectable(TCHAR_TO_UTF8(*(FString::ChrN(Pad, TEXT(' ')) + Label)), bSelected);
		if (Icon)
		{
			HudIcons::Draw(ImGui::GetWindowDrawList(), Icon, ImVec2(At.x + Line * 0.5f, At.y + Line * 0.5f), Line);
		}
		return bPicked;
	}

	class FOrdersClickProcessor : public IInputProcessor
	{
	public:
		explicit FOrdersClickProcessor(UOrdersSubsystem* InOwner) : Owner(InOwner) {}

		virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}

		virtual bool HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& Event) override
		{
			UOrdersSubsystem* Orders = Owner.Get();
			return Orders && Event.GetEffectingButton() == EKeys::LeftMouseButton && Orders->HandleSlateLeftButton(true, FVector2D(Event.GetScreenSpacePosition()));
		}

		virtual bool HandleMouseButtonDoubleClickEvent(FSlateApplication& SlateApp, const FPointerEvent& Event) override
		{
			// A quick second click arrives as a double click; for a tool it is just another press.
			return HandleMouseButtonDownEvent(SlateApp, Event);
		}

		virtual bool HandleMouseButtonUpEvent(FSlateApplication& SlateApp, const FPointerEvent& Event) override
		{
			UOrdersSubsystem* Orders = Owner.Get();
			if (Orders && Event.GetEffectingButton() == EKeys::LeftMouseButton)
			{
				Orders->HandleSlateLeftButton(false, FVector2D(Event.GetScreenSpacePosition()));
			}
			// Everyone else (ImGui, the viewport) still gets the release.
			return false;
		}

		virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& Event) override
		{
			// Esc, Delete and Ctrl+Z, ahead of ImGui (which keeps keys from the game while its windows have focus).
			UOrdersSubsystem* Orders = Owner.Get();
			return Orders && !Event.IsRepeat() && Orders->HandleSlateKey(Event.GetKey(), Event.IsControlDown());
		}

		virtual const TCHAR* GetDebugName() const override { return TEXT("OrdersClickProcessor"); }

	private:
		TWeakObjectPtr<UOrdersSubsystem> Owner;
	};
}

bool UOrdersSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UOrdersSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UOrdersSubsystem, STATGROUP_Tickables);
}

void UOrdersSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<USimSubsystem>();
}

void UOrdersSubsystem::Deinitialize()
{
	if (ClickProcessor.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(ClickProcessor);
	}
	ClickProcessor.Reset();
	OverlayActor = nullptr;
	OverlayComponents.Reset();
	GhostGood = nullptr;
	GhostBad = nullptr;
	IconStage = nullptr;
	IconCapture = nullptr;
	IconMesh = nullptr;
	TileIcons.Reset();
	Super::Deinitialize();
}

USimSubsystem* UOrdersSubsystem::GetBridge() const
{
	UWorld* World = GetWorld();
	return World ? World->GetSubsystem<USimSubsystem>() : nullptr;
}

bool UOrdersSubsystem::IsOverseerActive() const
{
	UWorld* World = GetWorld();
	const UOverseerSubsystem* Overseer = World ? World->GetSubsystem<UOverseerSubsystem>() : nullptr;
	return Overseer && Overseer->IsOverseerActive();
}

void UOrdersSubsystem::Say(const FString& Text)
{
	Message = Text;
	MessageUntil = FPlatformTime::Seconds() + OrdMessageSeconds;
	UE_LOG(LogOrders, Log, TEXT("%s"), *Text);
}

void UOrdersSubsystem::Submit(colony::Command Command)
{
	if (USimSubsystem* Bridge = GetBridge())
	{
		Bridge->Submit(std::move(Command));
		++CommandsSent;
	}
}

void UOrdersSubsystem::FlushIfPaused()
{
	// Commands are applied by the next step; while the game is paused, one step makes the order show at once.
	if (USimSubsystem* Bridge = GetBridge(); Bridge && Bridge->GetSpeed() == 0)
	{
		Bridge->StepOnce();
	}
}

// ---- The sim changed ---------------------------------------------------------------------------

void UOrdersSubsystem::ResetForNewSim()
{
	Tool = EOrderTool::None;
	bInstantBuild = false;
	bSpawnMenuOpen = false;
	SpawnEntries.Reset();
	bDragging = false;
	bHasHover = false;
	BuildDef = colony::DefId();
	BuildStuff = colony::DefId();
	BuildRot = colony::Rot4::North;
	OpenCategory.Reset();
	StuffOptions.Reset();
	StuffOptionsSeconds = -1;
	CommandsSent = 0;
	Message.Reset();
	ClearZoneSelection();
	// The overlay was made for the old sim's origin; start it over.
	if (OverlayActor)
	{
		OverlayActor->Destroy();
	}
	OverlayActor = nullptr;
	OverlayComponents.Reset();
	MarkMeshes.Reset();
	KeepMeshes.Reset();
	GhostGood = nullptr;
	GhostBad = nullptr;
	ZoneMaterial = nullptr;
	GhostGoodMaterial = nullptr;
	GhostBadMaterial = nullptr;
	MarksSignature = 0;
	PreviewSignature = 0;
	OverlaySeconds = -1;
	// New defs and new building meshes: the tile pictures are made again (the render targets are kept and drawn over).
	WantedTileIcons.Reset();
	NoTileIcon.Reset();
	TileIconsReady.Reset();
	Stats = FOrdersStats();
	ReadBuildOptions();
}

void UOrdersSubsystem::ReadBuildOptions()
{
	BuildOptions.Reset();
	BuildCategories.Reset();
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim())
	{
		return;
	}
	const colony::Sim& Sim = *Bridge->GetSim();
	// The sim's own menu (docs/design/build-menu.md): categories in RimWorld's order, floors on Floors, locked entries kept.
	const colony::BuildPlanner Planner(Sim);
	for (const colony::BuildMenuCategory& Category : Planner.menu())
	{
		const FString Label = OrdCapital(Category.label);
		BuildCategories.AddUnique(Label);
		for (const colony::BuildMenuEntry& Entry : Category.entries)
		{
			FBuildOption Option;
			Option.Def = Sim.defs().idOf(Entry.floor ? "Terrain" : "Things", Entry.defName);
			if (!Option.Def.valid())
			{
				continue;
			}
			Option.DefName = UTF8_TO_TCHAR(Entry.defName.c_str());
			Option.Label = OrdCapital(Entry.label);
			Option.Category = Label;
			Option.bFloor = Entry.floor;
			Option.bTool = Entry.tool;
			Option.Locked = UTF8_TO_TCHAR(Entry.locked.c_str());
			Option.Drag = Entry.drag;
			Option.SizeX = FMath::Max(1, Entry.sizeX);
			Option.SizeY = FMath::Max(1, Entry.sizeY);
			// One "Floor" tile for the wood floor and stone tiles (sneed 2026-12-03: "replace wooden floor with Floor... it
			// has material choices"): stone tiles go under the wood floor's tile, by the stone picked.
			if (Entry.floor && Entry.defName == "StoneTile" && Sim.defs().find("Terrain", "WoodFloor") != nullptr)
			{
				continue;
			}
			if (Entry.floor && Entry.defName == "WoodFloor" && Sim.defs().find("Terrain", "StoneTile") != nullptr)
			{
				Option.bFloorGroup = true;
				Option.Label = TEXT("Floor");
			}
			BuildOptions.Add(Option);
		}
	}
	// The pieces of pre-made buildings (star port, robotics, workshop and any kit to come) are only in Blueprints (sneed
	// 2026-12-25): no category and never listed, but "Build copy" of one that stands can hold it.
	for (const colony::BuildMenuEntry& Entry : Planner.blueprintPieces())
	{
		FBuildOption Option;
		Option.Def = Sim.defs().idOf(Entry.floor ? "Terrain" : "Things", Entry.defName);
		Option.DefName = UTF8_TO_TCHAR(Entry.defName.c_str());
		Option.Label = OrdCapital(Entry.label);
		Option.bFloor = Entry.floor;
		Option.bTool = Entry.tool;
		Option.Locked = UTF8_TO_TCHAR(Entry.locked.c_str());
		Option.Drag = Entry.drag;
		Option.SizeX = FMath::Max(1, Entry.sizeX);
		Option.SizeY = FMath::Max(1, Entry.sizeY);
		Option.bBlueprintOnly = true;
		BuildOptions.Add(Option);
	}
	int32 Done = 0;
	for (const colony::ResearchView& Project : Bridge->GetCurrentSnapshot().research)
	{
		Done += Project.done ? 1 : 0;
	}
	ResearchDoneSeen = Done;
}

const UOrdersSubsystem::FBuildOption* UOrdersSubsystem::FindOption(colony::DefId Def) const
{
	if (const FBuildOption* Found = BuildOptions.FindByPredicate([Def](const FBuildOption& Option) { return Option.Def == Def; }))
	{
		return Found;
	}
	// Stone tiles are on the Floor tile.
	return IsFloorGroupDef(Def) ? BuildOptions.FindByPredicate([](const FBuildOption& Option) { return Option.bFloorGroup; }) : nullptr;
}

bool UOrdersSubsystem::IsFloorGroupDef(colony::DefId Def) const
{
	const USimSubsystem* Bridge = GetBridge();
	if (!Def.valid() || !Bridge || !Bridge->GetSim() || !BuildOptions.ContainsByPredicate([](const FBuildOption& Option) { return Option.bFloorGroup; }))
	{
		return false;
	}
	const colony::DefDatabase& Defs = Bridge->GetSim()->defs();
	return Def == Defs.idOf("Terrain", "WoodFloor") || Def == Defs.idOf("Terrain", "StoneTile");
}

FString UOrdersSubsystem::StuffMemoryKey(colony::DefId Def) const
{
	const USimSubsystem* Bridge = GetBridge();
	if (!Def.valid() || !Bridge || !Bridge->GetSim())
	{
		return FString();
	}
	return IsFloorGroupDef(Def) ? FString(TEXT("Floor")) : FString(UTF8_TO_TCHAR(Bridge->GetSim()->defs().get(Def).defName().c_str()));
}

colony::DefId UOrdersSubsystem::ShownStuff() const
{
	const USimSubsystem* Bridge = GetBridge();
	if (Bridge && Bridge->GetSim() && IsFloorGroupDef(BuildDef) && BuildDef == Bridge->GetSim()->defs().idOf("Terrain", "WoodFloor"))
	{
		return Bridge->GetSim()->defs().idOf("Things", "WoodLog");
	}
	return BuildStuff;
}

colony::DefId UOrdersSubsystem::ChooseStuffFor(colony::DefId Def) const
{
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim() || !Def.valid())
	{
		return colony::DefId();
	}
	const colony::Sim& Sim = *Bridge->GetSim();
	const std::vector<colony::StuffChoice> Choices = colony::BuildPlanner(Sim).stuffChoices(Sim.defs().get(Def).defName());
	if (Choices.empty())
	{
		return colony::DefId();
	}
	const auto Fits = [&Choices](const std::string& Name)
	{
		return std::any_of(Choices.begin(), Choices.end(), [&Name](const colony::StuffChoice& Choice) { return Choice.defName == Name; });
	};
	// The last material picked for it (sneed 2026-12-03: "whenever you choose a material it stays on that default for future
	// use until changed").
	FString Remembered;
	if (GConfig && GConfig->GetString(TEXT("Rim3D.BuildStuff"), *StuffMemoryKey(Def), Remembered, GGameUserSettingsIni) && Fits(TCHAR_TO_UTF8(*Remembered)))
	{
		return Sim.defs().idOf("Things", TCHAR_TO_UTF8(*Remembered));
	}
	// The def's own default (building.defaultStuff: steel for the wall ladder, sneed 2026-12-07).
	const std::string Default = Sim.defs().get(Def).text("building.defaultStuff");
	if (!Default.empty() && Fits(Default))
	{
		return Sim.defs().idOf("Things", Default);
	}
	// Wood is the go-to, whether or not any lies on the map yet (a plan waits for it).
	if (Fits("WoodLog"))
	{
		return Sim.defs().idOf("Things", "WoodLog");
	}
	return Sim.defs().idOf("Things", Choices.front().defName);
}

void UOrdersSubsystem::PickStuff(colony::DefId Stuff)
{
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim() || !BuildDef.valid() || !Stuff.valid())
	{
		return;
	}
	const colony::DefDatabase& Defs = Bridge->GetSim()->defs();
	const FString Key = StuffMemoryKey(BuildDef);
	if (IsFloorGroupDef(BuildDef))
	{
		// The Floor tile: wood makes the wood floor, a stone stone tiles of it.
		if (Stuff == Defs.idOf("Things", "WoodLog"))
		{
			BuildDef = Defs.idOf("Terrain", "WoodFloor");
			BuildStuff = colony::DefId();
		}
		else
		{
			BuildDef = Defs.idOf("Terrain", "StoneTile");
			BuildStuff = Stuff;
		}
	}
	else
	{
		BuildStuff = Stuff;
	}
	PlanSignature = 0;
	if (GConfig && !Key.IsEmpty())
	{
		GConfig->SetString(TEXT("Rim3D.BuildStuff"), *Key, UTF8_TO_TCHAR(Defs.get(Stuff).defName().c_str()), GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	RefreshStuffOptions();
}

void UOrdersSubsystem::RefreshStuffOptions()
{
	StuffOptions.Reset();
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim() || !BuildDef.valid())
	{
		return;
	}
	const colony::Sim& Sim = *Bridge->GetSim();
	StuffOptionsSeconds = Bridge->GetCurrentSnapshot().gameSeconds;
	// The stuffs that fit, the most on the map first (BuildPlanner::stuffChoices), for buildings and floors alike. Every one is
	// listed, none on the map or not (sneed 2026-12-03: wood was missing from the wall's list).
	std::string ChoicesOf = Sim.defs().get(BuildDef).defName();
	if (IsFloorGroupDef(BuildDef))
	{
		// The Floor tile: wood first (the wood floor), then the stones (stone tiles).
		FStuffOption Wood;
		Wood.Def = Sim.defs().idOf("Things", "WoodLog");
		Wood.Label = TEXT("Wood");
		Wood.InStock = colony::BuildPlanner(Sim).onMap(Wood.Def);
		if (Wood.Def.valid())
		{
			StuffOptions.Add(Wood);
		}
		ChoicesOf = "StoneTile";
	}
	for (const colony::StuffChoice& Choice : colony::BuildPlanner(Sim).stuffChoices(ChoicesOf))
	{
		FStuffOption Option;
		Option.Def = Sim.defs().idOf("Things", Choice.defName);
		Option.Label = OrdCapital(Choice.label);
		Option.InStock = Choice.onMap;
		if (Option.Def.valid())
		{
			StuffOptions.Add(Option);
		}
	}
}

colony::DefId UOrdersSubsystem::BestStuffFor(colony::DefId Def) const
{
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim() || !Def.valid())
	{
		return colony::DefId();
	}
	const colony::Sim& Sim = *Bridge->GetSim();
	const std::string Best = colony::BuildPlanner(Sim).bestStuff(Sim.defs().get(Def).defName());
	return Best.empty() ? colony::DefId() : Sim.defs().idOf("Things", Best);
}

// ---- Tools -------------------------------------------------------------------------------------

bool UOrdersSubsystem::SetGrowCrop(const FString& DefName)
{
	const USimSubsystem* Bridge = GetBridge();
	const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
	if (!Sim)
	{
		return false;
	}
	const colony::DefId Crop = Sim->defs().idOf("Things", TCHAR_TO_UTF8(*DefName));
	if (!Sim->farming().isCrop(Crop) || !Sim->research().unlocked(Sim->defs().get(Crop)))
	{
		return false;
	}
	GrowCrop = Crop;
	return true;
}

void UOrdersSubsystem::SetTool(EOrderTool NewTool)
{
	bDragging = false;
	MoveThing = colony::kNoEntity;
	if (Tool != NewTool)
	{
		OverlaySeconds = -1;  // the marks that show only with some tools (earthworks, roof areas) come and go at once
	}
	Tool = NewTool;
	if (Tool == EOrderTool::Build && !BuildDef.valid())
	{
		for (const FBuildOption& Option : BuildOptions)
		{
			if (Option.Locked.IsEmpty() && !Option.bBlueprintOnly)
			{
				BuildDef = Option.Def;
				BuildShape = Option.Drag;
				BuildStuff = ChooseStuffFor(BuildDef);
				RefreshStuffOptions();
				break;
			}
		}
	}
}

void UOrdersSubsystem::SetAreaTool(uint32 Area, bool bAdd)
{
	AreaToolArea = Area;
	SetTool(Area == 0 ? EOrderTool::None : (bAdd ? EOrderTool::PaintArea : EOrderTool::EraseArea));
	// The overlay shows the area's cells now, so it is worked out again at once.
	OverlaySeconds = -1;
}

bool UOrdersSubsystem::SelectBuilding(const FString& DefName, const FString& Stuff)
{
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim())
	{
		return false;
	}
	const FBuildOption* Option = BuildOptions.FindByPredicate([&DefName](const FBuildOption& Entry) { return Entry.DefName == DefName; });
	if (!Option)
	{
		return false;
	}
	if (!Option->Locked.IsEmpty())
	{
		Say(FString::Printf(TEXT("%s needs research first: %s"), *Option->Label, *Option->Locked));
		return false;
	}
	const colony::DefDatabase& Defs = Bridge->GetSim()->defs();
	const colony::DefId Id = Option->Def;
	const colony::DragShape Shape = Option->Drag;
	bDragging = false;
	MoveThing = colony::kNoEntity;
	bInstantBuild = false;
	Tool = EOrderTool::Build;
	BuildDef = Id;
	BuildShape = Shape;
	BuildRot = colony::Rot4::North;
	PlanSignature = 0;
	RefreshStuffOptions();
	if (Option->bFloorGroup)
	{
		// The Floor tile: the remembered material picks the floor (wood floor or stone tiles).
		FString Remembered;
		const colony::DefId Wood = Defs.idOf("Things", "WoodLog");
		colony::DefId Picked = Wood;
		if (GConfig && GConfig->GetString(TEXT("Rim3D.BuildStuff"), TEXT("Floor"), Remembered, GGameUserSettingsIni))
		{
			const colony::DefId Wanted = Defs.idOf("Things", TCHAR_TO_UTF8(*Remembered));
			if (StuffOptions.ContainsByPredicate([Wanted](const FStuffOption& Choice) { return Choice.Def == Wanted; }))
			{
				Picked = Wanted;
			}
		}
		if (Picked != Wood && Picked.valid())
		{
			BuildDef = Defs.idOf("Terrain", "StoneTile");
			BuildStuff = Picked;
		}
		else
		{
			BuildStuff = colony::DefId();
		}
		return true;
	}
	BuildStuff = ChooseStuffFor(Id);
	if (!Stuff.IsEmpty())
	{
		const colony::DefId Wanted = Defs.idOf("Things", TCHAR_TO_UTF8(*Stuff));
		if (StuffOptions.ContainsByPredicate([Wanted](const FStuffOption& Choice) { return Choice.Def == Wanted; }))
		{
			BuildStuff = Wanted;
		}
	}
	return true;
}

bool UOrdersSubsystem::IsWireTool() const
{
	const USimSubsystem* Bridge = GetBridge();
	return Tool == EOrderTool::Build && !bInstantBuild && MoveThing == colony::kNoEntity && BuildDef.valid() && Bridge && Bridge->GetSim() &&
		colony::buildToolOf(Bridge->GetSim()->defs(), Bridge->GetSim()->defs().get(BuildDef).defName()) == colony::BuildTool::StringWire;
}

void UOrdersSubsystem::RotateBuilding()
{
	if (UWireSubsystem* Wires = IsWireTool() ? GetWorld()->GetSubsystem<UWireSubsystem>() : nullptr)
	{
		Wires->NextPole();  // a wire has no turn: which pole goes on open ground
		return;
	}
	BuildRot = static_cast<colony::Rot4>((static_cast<uint8>(BuildRot) + 1) % 4);
}

bool UOrdersSubsystem::CancelTool()
{
	const bool bHadOne = Tool != EOrderTool::None || bDragging;
	Tool = EOrderTool::None;
	bDragging = false;
	MoveThing = colony::kNoEntity;
	bInstantBuild = false;
	return bHadOne;
}

bool UOrdersSubsystem::EscapeMenus()
{
	bool bAny = CancelTool();
	if (ZoneKind != EZoneKind::None)
	{
		ClearZoneSelection();
		bAny = true;
	}
	UColonyHudSubsystem* Hud = GetWorld() ? GetWorld()->GetSubsystem<UColonyHudSubsystem>() : nullptr;
	if (Hud && (Hud->GetOpenTab() != EHudTab::None || bBuildMenuOpen))
	{
		Hud->CloseTabs();
		bAny = true;
	}
	if (bBuildMenuOpen)
	{
		SetBuildMenuOpen(false);
		bAny = true;
	}
	if (bAny)
	{
		EscHandledFrame = GFrameCounter;
	}
	return bAny;
}

bool UOrdersSubsystem::HandleSlateKey(const FKey& Key, bool bCtrl)
{
	if (!IsOverseerActive())
	{
		return false;
	}
	UColonyHudSubsystem* Hud = GetWorld() ? GetWorld()->GetSubsystem<UColonyHudSubsystem>() : nullptr;
	if (Hud && (Hud->IsGameMenuBusy() || Hud->IsMainMenuOpen()))
	{
		return false;
	}
	if (bImGuiTyping)
	{
		return false;  // typing a name (a blueprint, a search): the keys are the text box's
	}
	if (HandleSquadKey(Key, bCtrl))
	{
		return true;  // control groups, or dropping an armed squad goal (OrdersSquads.cpp)
	}
	if (Key == EKeys::Escape)
	{
		// An open right-click menu first, as the camera pawn does; then the menus all at once.
		return CloseDraftMenu() || EscapeMenus();
	}
	if (Key == EKeys::Delete)
	{
		return DeleteSelected();
	}
	if (Key == EKeys::Z && bCtrl)
	{
		if (!UndoLast())
		{
			Say(TEXT("Nothing to undo"));
		}
		return true;
	}
	return false;
}

void UOrdersSubsystem::PushUndo(FUndoStep&& Step)
{
	UndoSteps.Add(MoveTemp(Step));
	if (UndoSteps.Num() > 20)
	{
		UndoSteps.RemoveAt(0);
	}
}

void UOrdersSubsystem::RememberPlans(const USimSubsystem& Bridge, const TArray<colony::Entity>& Things)
{
	const colony::Sim* Sim = Bridge.GetSim();
	if (!Sim)
	{
		return;
	}
	FUndoStep Step;
	const colony::Snapshot& Snap = Bridge.GetCurrentSnapshot();
	for (const colony::Entity Thing : Things)
	{
		const colony::ThingView* View = Snap.find(Thing);
		if (!View || View->category != colony::ThingCategory::Building || View->stage == colony::ConstructionStage::Built || !View->def.valid())
		{
			continue;
		}
		colony::PlaceBlueprintCommand Plan;
		Plan.def = Sim->defs().get(View->floor.valid() ? View->floor : View->def).defName();
		Plan.stuff = View->stuff.valid() ? Sim->defs().get(View->stuff).defName() : std::string();
		Plan.cell = colony::CellPos{FMath::RoundToInt32(View->x - static_cast<float>(View->sizeX) * 0.5f),
			FMath::RoundToInt32(View->y - static_cast<float>(View->sizeY) * 0.5f), View->level};
		Plan.rot = View->rotation;
		Step.Plans.Add(MoveTemp(Plan));
	}
	if (!Step.Plans.IsEmpty())
	{
		PushUndo(MoveTemp(Step));
	}
}

bool UOrdersSubsystem::DeleteSelected()
{
	USimSubsystem* Bridge = GetWorld() ? GetWorld()->GetSubsystem<USimSubsystem>() : nullptr;
	if (!Bridge || !Bridge->GetSim())
	{
		return false;
	}
	if (ZoneKind != EZoneKind::None)
	{
		DeletePickedZone(*Bridge);
		Say(TEXT("Zone deleted (Ctrl+Z puts it back)"));
		return true;
	}
	UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>();
	if (!Overseer)
	{
		return false;
	}
	TArray<colony::Entity> Selected;
	Overseer->GetSelectedThings(Selected);
	TArray<colony::Entity> Plans;
	const colony::Snapshot& Snap = Bridge->GetCurrentSnapshot();
	for (const colony::Entity Thing : Selected)
	{
		if (const colony::ThingView* View = Snap.find(Thing); View && View->category == colony::ThingCategory::Building &&
			View->stage != colony::ConstructionStage::Built)
		{
			Plans.Add(Thing);
		}
	}
	if (Plans.IsEmpty())
	{
		return false;
	}
	RememberPlans(*Bridge, Plans);
	for (const colony::Entity Plan : Plans)
	{
		Submit(colony::CancelBuildCommand{Plan});
	}
	Overseer->ClearSelection();
	FlushIfPaused();
	Say(FString::Printf(TEXT("%d plan%s cancelled (Ctrl+Z puts %s back)"), Plans.Num(), Plans.Num() == 1 ? TEXT("") : TEXT("s"), Plans.Num() == 1 ? TEXT("it") : TEXT("them")));
	return true;
}

bool UOrdersSubsystem::UndoLast()
{
	if (UndoSteps.IsEmpty())
	{
		return false;
	}
	FUndoStep Step = UndoSteps.Pop();
	if (Step.bZone)
	{
		Submit(Step.Zone);
		Say(TEXT("Zone put back"));
	}
	else
	{
		for (const colony::PlaceBlueprintCommand& Plan : Step.Plans)
		{
			Submit(Plan);
		}
		Say(FString::Printf(TEXT("%d plan%s put back"), Step.Plans.Num(), Step.Plans.Num() == 1 ? TEXT("") : TEXT("s")));
	}
	FlushIfPaused();
	return true;
}

bool UOrdersSubsystem::StartMove(const USimSubsystem& Bridge, colony::Entity Thing)
{
	// M (sneed 2026-12-03): the building's ghost follows the cursor like a plan; a click picks its new place, R turns it.
	// A constructor then takes it up, carries the job over and puts it down there (colony::MoveBuildingCommand).
	const colony::Sim* Sim = Bridge.GetSim();
	const colony::ThingView* View = Bridge.GetCurrentSnapshot().find(Thing);
	if (!Sim || !View || !Sim->jobs().movable(Thing))
	{
		Say(TEXT("That can't be moved"));
		return false;
	}
	const entt::registry& Reg = Sim->things().registry();
	const colony::Footprint* Foot = Reg.try_get<colony::Footprint>(Thing);
	bDragging = false;
	Tool = EOrderTool::Build;
	BuildDef = View->def;
	BuildStuff = View->stuff;
	BuildShape = colony::DragShape::Single;
	BuildRot = View->rotation;
	PlanSignature = 0;
	MoveThing = Thing;
	bInstantBuild = false;
	MoveSizeX = Foot ? Foot->sizeX : 1;
	MoveSizeY = Foot ? Foot->sizeY : 1;
	Say(FString::Printf(TEXT("Moving %s: click its new place (R turns it, right click stops)"), *OrdCapital(Sim->defs().get(View->def).label())));
	return true;
}

// ---- Walking the colony ------------------------------------------------------------------------

bool UOrdersSubsystem::IsDirectBuilding() const
{
	const UWorld* World = GetWorld();
	const UProtagonistSubsystem* Protagonist = World ? World->GetSubsystem<UProtagonistSubsystem>() : nullptr;
	// Not on the build screen (B): there the overseer's own tools run, under the cursor.
	return Tool == EOrderTool::Build && Protagonist && Protagonist->IsDirectMode() && !Protagonist->IsBuildUiOpen();
}

bool UOrdersSubsystem::CycleBuilding(int32 Direction)
{
	if (BuildOptions.IsEmpty())
	{
		return false;
	}
	const int32 Count = BuildOptions.Num();
	int32 Index = BuildOptions.IndexOfByPredicate([this](const FBuildOption& Option) { return Option.Def == BuildDef; });
	for (int32 Tries = 0; Tries < Count; ++Tries)
	{
		Index = Index < 0 ? (Direction >= 0 ? 0 : Count - 1) : (Index + (Direction >= 0 ? 1 : -1) + Count) % Count;
		if (BuildOptions[Index].Locked.IsEmpty() && !BuildOptions[Index].bBlueprintOnly)
		{
			return SelectBuilding(BuildOptions[Index].DefName);
		}
	}
	return false;
}

bool UOrdersSubsystem::CycleStuff()
{
	if (Tool != EOrderTool::Build || !BuildDef.valid())
	{
		return false;
	}
	RefreshStuffOptions();
	if (StuffOptions.Num() < 2)
	{
		return false;
	}
	const colony::DefId Shown = ShownStuff();
	const int32 Index = StuffOptions.IndexOfByPredicate([Shown](const FStuffOption& Option) { return Option.Def == Shown; });
	PickStuff(StuffOptions[(Index + 1 + StuffOptions.Num()) % StuffOptions.Num()].Def);
	return true;
}

FString UOrdersSubsystem::GetBuildSummary() const
{
	const USimSubsystem* Bridge = GetBridge();
	if (Tool != EOrderTool::Build || !BuildDef.valid() || !Bridge || !Bridge->GetSim())
	{
		return FString();
	}
	const colony::DefDatabase& Defs = Bridge->GetSim()->defs();
	FString Text = OrdCapital(Defs.get(BuildDef).label());
	if (BuildStuff.valid())
	{
		Text += FString::Printf(TEXT(" (%s)"), UTF8_TO_TCHAR(Defs.get(BuildStuff).label().c_str()));
	}
	return Text;
}

bool UOrdersSubsystem::PlaceAtHover()
{
	if (UWireSubsystem* Wires = IsWireTool() ? GetWorld()->GetSubsystem<UWireSubsystem>() : nullptr)
	{
		return Wires->Click();
	}
	if (Tool != EOrderTool::Build || !bHasHover)
	{
		return false;
	}
	const int32 SentBefore = CommandsSent;
	BeginDrag(Hover);
	EndDrag(Hover);
	return CommandsSent > SentBefore;
}

// ---- Mouse and cells ---------------------------------------------------------------------------

bool UOrdersSubsystem::ScreenToViewport(const FVector2D& ScreenSpace, FVector2D& OutPixel) const
{
	const UWorld* World = GetWorld();
	UGameViewportClient* Client = World ? World->GetGameViewport() : nullptr;
	const TSharedPtr<SViewport> Widget = Client ? Client->GetGameViewportWidget() : nullptr;
	if (!Widget || !Client->Viewport)
	{
		return false;
	}
	const FGeometry& Geometry = Widget->GetTickSpaceGeometry();
	const FVector2D LocalSize = FVector2D(Geometry.GetLocalSize());
	const FIntPoint Size = Client->Viewport->GetSizeXY();
	if (LocalSize.X <= 0.0 || LocalSize.Y <= 0.0 || Size.X <= 0 || Size.Y <= 0)
	{
		return false;
	}
	OutPixel = FVector2D(Geometry.AbsoluteToLocal(ScreenSpace)) * FVector2D(Size) / LocalSize;
	return OutPixel.X >= 0.0 && OutPixel.Y >= 0.0 && OutPixel.X < Size.X && OutPixel.Y < Size.Y;
}

bool UOrdersSubsystem::CursorViewportPosition(FVector2D& OutPixel) const
{
	return FSlateApplication::IsInitialized() && ScreenToViewport(FVector2D(FSlateApplication::Get().GetCursorPos()), OutPixel);
}

bool UOrdersSubsystem::HandleSlateLeftButton(bool bPressed, const FVector2D& ScreenSpace)
{
	if (bPressed)
	{
		FVector2D Pixel;
		if (CVarOrdersClickFirst.GetValueOnGameThread() == 0 || (Tool == EOrderTool::None && SquadPick == EOrdersSquadPick::None) || !IsOverseerActive() || bMouseOverUi || !ScreenToViewport(ScreenSpace, Pixel))
		{
			return false;
		}
		return HandleLeftPressed(Pixel);
	}
	if (!bDragging)
	{
		return false;
	}
	FVector2D Pixel;
	if (!ScreenToViewport(ScreenSpace, Pixel))
	{
		// Let go outside the game's view: the drag ends at the last cell it was over.
		UE_LOG(LogOrders, Log, TEXT("Left release outside the view: tool %s, ends at the last hovered cell"), OrdToolName(Tool));
		EndDrag(Hover);
		return true;
	}
	return HandleLeftReleased(Pixel);
}

void UOrdersSubsystem::FollowCeilingLevel(const USimSubsystem& Bridge)
{
	// sneed 2026-12-09 ("I can't build ceilings, every cell is red"): a ceiling is the floor of the level above, and a
	// pitched roof sits on a ceiling, so neither can go on the ground. Picked up while the overseer looks at the ground,
	// the view goes up one level, where they are aimed (on top of the walls) and their plans show; put away, it comes back.
	ULevelsSubsystem* Levels = GetWorld() ? GetWorld()->GetSubsystem<ULevelsSubsystem>() : nullptr;
	if (!Levels || !Bridge.GetSim())
	{
		return;
	}
	const colony::Sim& Sim = *Bridge.GetSim();
	const bool bOverWalls = Tool == EOrderTool::Build && !bInstantBuild && BuildDef.valid() && IsOverseerActive() &&
		(Sim.construction().isUpperFloor(BuildDef) || Sim.pitchedRoofs().isRoofTile(BuildDef) ||
			colony::buildToolOf(Sim.defs(), Sim.defs().get(BuildDef).defName()) == colony::BuildTool::RemoveCeiling);
	if (bOverWalls && CeilingViewFrom < 0 && Levels->GetViewLevel() == 0)
	{
		CeilingViewFrom = 0;
		Levels->SetViewLevel(1);
		bDragging = false;
		bHasHover = false;
		Say(TEXT("Ceilings and roofs go on top of the walls: looking at level 1 (Down to go back)"));
	}
	else if (!bOverWalls && CeilingViewFrom >= 0)
	{
		if (Levels->GetViewLevel() == CeilingViewFrom + 1)
		{
			Levels->SetViewLevel(CeilingViewFrom);
		}
		CeilingViewFrom = -1;
	}
}

FSimPick UOrdersSubsystem::PickGroundAt(const FVector2D& Screen) const
{
	UWorld* World = GetWorld();
	const USimSubsystem* Bridge = GetBridge();
	const APlayerController* PC = World ? UGameplayStatics::GetPlayerController(World, 0) : nullptr;
	FVector Origin;
	FVector Direction;
	if (!Bridge || !PC || !PC->DeprojectScreenPositionToWorld(static_cast<float>(Screen.X), static_cast<float>(Screen.Y), Origin, Direction))
	{
		return FSimPick();
	}
	// On the level the overseer looks at (docs/design/levels-draw.md). With the panels over the walking view (B) every
	// level is shown, so the ground is the player's own level instead (as the crosshair's ghost picks it).
	// The level looked at, not the top one drawn: with the roofs shown (the backslash key) every level is drawn, but tools still aim at
	// the one looked at (it was the top level of the map, so nothing could be placed with roofs shown).
	const ULevelsSubsystem* Levels = World->GetSubsystem<ULevelsSubsystem>();
	int32 Level = Levels ? Levels->GetViewLevel() : ULevelsSubsystem::TopShownLevel(World);
	const UOverseerSubsystem* Overseer = World->GetSubsystem<UOverseerSubsystem>();
	const UProtagonistSubsystem* Protagonist = World->GetSubsystem<UProtagonistSubsystem>();
	if (Overseer && !Overseer->IsOverseerCamera() && Protagonist)
	{
		const colony::ThingView* Self = Bridge->GetCurrentSnapshot().find(Protagonist->GetControlled());
		Level = Self ? Self->level : 0;
	}
	return SimPicking::PickGroundFromRay(*Bridge, Origin, Direction, Level);
}

bool UOrdersSubsystem::HandleLeftPressed(const FVector2D& Screen)
{
	if (SquadPick != EOrdersSquadPick::None && Tool == EOrderTool::None && IsOverseerActive() && HandleSquadPick(Screen))
	{
		return true;  // a squad goal armed in the squad panel (OrdersSquads.cpp)
	}
	if (UBoatSubsystem* Boats = GetWorld()->GetSubsystem<UBoatSubsystem>(); Boats && Tool == EOrderTool::None && IsOverseerActive() && Boats->HandleClick(PickGroundAt(Screen)))
	{
		return true;  // a boat, or the place it is to sail to (docs/design/boats.md)
	}
	if (UConvoySubsystem* Convoys = GetWorld()->GetSubsystem<UConvoySubsystem>(); Convoys && Tool == EOrderTool::None && IsOverseerActive() && Convoys->HandleClick(PickGroundAt(Screen)))
	{
		return true;  // goods on the road (docs/design/convoys.md)
	}
	if (Tool == EOrderTool::None || !IsOverseerActive())
	{
		UE_LOG(LogOrders, Verbose, TEXT("Left press at (%.0f, %.0f): no tool in hand (tool %s, overseer %s)"), Screen.X, Screen.Y,
			OrdToolName(Tool), IsOverseerActive() ? TEXT("on") : TEXT("off"));
		return false;
	}
	const FSimPick Pick = PickGroundAt(Screen);
	if (Tool == EOrderTool::PanelPick)
	{
		const UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>();
		const AOverseerPawn* Camera = Overseer ? Overseer->GetOverseerPawn() : nullptr;
		if (UDefensePanelSubsystem* Defence = GetWorld()->GetSubsystem<UDefensePanelSubsystem>())
		{
			Defence->HandlePick(Camera ? Camera->PickAtScreenPosition(Screen) : FSimPick(), Pick);
		}
		return true;
	}
	UE_LOG(LogOrders, Log, TEXT("Left press at (%.0f, %.0f): tool %s, ground %s"), Screen.X, Screen.Y, OrdToolName(Tool),
		Pick.Kind == ESimPickKind::Cell ? *FString::Printf(TEXT("cell %d, %d, %d"), Pick.Cell.x, Pick.Cell.y, Pick.Cell.level) : TEXT("none"));
	if (Tool == EOrderTool::Road && Pick.Kind == ESimPickKind::Cell)
	{
		// The road tools take clicks, not drags (docs/design/roads.md).
		if (URoadSubsystem* Roads = GetWorld()->GetSubsystem<URoadSubsystem>())
		{
			Roads->HandleClick(Pick);
		}
		return true;
	}
	if (Pick.Kind == ESimPickKind::Cell)
	{
		BeginDrag(Pick.Cell);
	}
	else
	{
		// Say why nothing happens instead of failing silently (off the map, the sky, or the camera has no view).
		Say(TEXT("Click on the ground"));
	}
	return true;
}

bool UOrdersSubsystem::HandleLeftReleased(const FVector2D& Screen)
{
	if (!bDragging)
	{
		return false;
	}
	const FSimPick Pick = PickGroundAt(Screen);
	UE_LOG(LogOrders, Log, TEXT("Left release at (%.0f, %.0f): tool %s, ground %s"), Screen.X, Screen.Y, OrdToolName(Tool),
		Pick.Kind == ESimPickKind::Cell ? *FString::Printf(TEXT("cell %d, %d, %d"), Pick.Cell.x, Pick.Cell.y, Pick.Cell.level) : TEXT("none (ends at the last hovered cell)"));
	EndDrag(Pick.Kind == ESimPickKind::Cell ? Pick.Cell : Hover);
	return true;
}

bool UOrdersSubsystem::HandleRightClick(const FVector2D& Screen)
{
	if (Tool == EOrderTool::Road)
	{
		// Right click finishes the road being drawn; with no point down it puts the tool away.
		if (URoadSubsystem* Roads = GetWorld()->GetSubsystem<URoadSubsystem>(); Roads && Roads->Finish())
		{
			return true;
		}
	}
	if (UWireSubsystem* Wires = IsWireTool() ? GetWorld()->GetSubsystem<UWireSubsystem>() : nullptr; Wires && Wires->EndLine())
	{
		return true;  // right click ends the line of wires; with none started it puts the tool away
	}
	if (Tool != EOrderTool::None || bDragging)
	{
		CancelTool();
		return true;
	}
	if (SquadPick != EOrdersSquadPick::None)
	{
		SquadPick = EOrdersSquadPick::None;
		Say(TEXT("Squad order dropped"));
		return true;
	}
	USimSubsystem* Bridge = GetBridge();
	UOverseerSubsystem* Overseer = GetWorld() ? GetWorld()->GetSubsystem<UOverseerSubsystem>() : nullptr;
	AOverseerPawn* Camera = Overseer ? Overseer->GetOverseerPawn() : nullptr;
	// Any drafted colonist in the selection takes the order (several selected with a drag box all go).
	TArray<const colony::ThingView*> Pawns;
	if (Bridge)
	{
		SelectedColonists(*Bridge, Pawns);
	}
	// Past the map's edge (docs/design/outland.md): a right click on the land out there sends every selected colonist out to
	// it, drafted or not; a right click on the map brings back those standing out there.
	if (Camera && !Pawns.IsEmpty() && OrderOutingSelected(*Bridge, Pawns, Camera->PickAtScreenPosition(Screen)))
	{
		return true;
	}
	const colony::ThingView* Selected = nullptr;
	for (const colony::ThingView* View : Pawns)
	{
		if (View->drafted)
		{
			Selected = View;
			break;
		}
	}
	if (!Selected && Camera && !Pawns.IsEmpty())
	{
		return OrderWorkHereSelected(*Bridge, Pawns, Camera->PickAtScreenPosition(Screen));
	}
	if (!Selected || !Camera)
	{
		return false;
	}
	DraftMenu.Reset();
	const FSimPick Pick = Camera->PickAtScreenPosition(Screen);
	if (Pick.Kind == ESimPickKind::Thing)
	{
		const colony::ThingView* Target = Bridge->GetCurrentSnapshot().find(Pick.Thing);
		if (Target && Target->id != Selected->id && OpenDraftMenu(*Bridge, *Target, Screen))
		{
			return true;
		}
	}
	if (Pick.Kind == ESimPickKind::None)
	{
		return false;
	}
	const FVector Local = (Pick.Location - Bridge->GetWorldOrigin()) / 100.0;
	const int32 Level = Pick.Kind == ESimPickKind::Cell ? Pick.Cell.level : 0;
	const colony::CellPos Cell{FMath::FloorToInt32(Local.X), FMath::FloorToInt32(Local.Y), Level};
	return OrderMoveSelected(Cell);
}

bool UOrdersSubsystem::OrderWorkHereSelected(USimSubsystem& Bridge, const TArray<const colony::ThingView*>& Pawns, const FSimPick& Pick)
{
	// Undrafted colonists selected and a right click on work (sneed 2026-12-03): they drop what they're doing and keep at
	// that work around there (12 m, or the whole growing zone) until it is all done; only food, sleep and emergencies come
	// first. The sim finds the work at the cell (colony::JobSystem::orderWorkHere) and says why when there is none.
	if (Pick.Kind == ESimPickKind::None)
	{
		return false;
	}
	colony::CellPos Cell;
	const colony::ThingView* Target = Pick.Kind == ESimPickKind::Thing ? Bridge.GetCurrentSnapshot().find(Pick.Thing) : nullptr;
	if (Target && Target->category == colony::ThingCategory::Pawn)
	{
		// A slave: hold a session with it (docs/design/overseeing.md). A free colonist: suggest the two become concubine and
		// partner, or part (docs/design/concubines.md). Anybody else is no place to work.
		return Target->slave ? OpenSlaveMenu(Bridge, Pawns, *Target) : OpenConcubineMenu(Bridge, Pawns, *Target);
	}
	if (Target)
	{
		Cell = colony::CellPos{FMath::FloorToInt32(Target->x), FMath::FloorToInt32(Target->y), Target->level};
	}
	else
	{
		const FVector Local = (Pick.Location - Bridge.GetWorldOrigin()) / 100.0;
		Cell = colony::CellPos{FMath::FloorToInt32(Local.X), FMath::FloorToInt32(Local.Y), Pick.Kind == ESimPickKind::Cell ? Pick.Cell.level : 0};
	}
	// A menu of what can be done there (RimWorld's "Prioritize constructing ..."), sneed 2026-12-06; with nothing to offer the
	// order still goes in, so the sim says why there is no work there.
	if (OpenWorkMenu(Bridge, Pawns, Cell))
	{
		return true;
	}
	int32 Sent = 0;
	for (const colony::ThingView* View : Pawns)
	{
		if (View && !View->drafted && !View->dead)
		{
			Submit(colony::PrioritizeWorkCommand{View->id, Cell, {}});
			++Sent;
		}
	}
	if (Sent == 0)
	{
		return false;
	}
	FlushIfPaused();
	return true;
}

namespace
{
	/** "constructing", "repairing"... for a giver's task, as RimWorld's float menu words it. */
	const TCHAR* OrdersTaskVerb(const FString& Task)
	{
		static const TMap<FString, const TCHAR*> Verbs = {
			{TEXT("Repair"), TEXT("repairing")}, {TEXT("MoveBuildings"), TEXT("moving")}, {TEXT("BuildRoofs"), TEXT("building the roof")},
			{TEXT("RemoveRoofs"), TEXT("removing the roof")}, {TEXT("ConstructFinishFrames"), TEXT("constructing")},
			{TEXT("ConstructDeliverResources"), TEXT("bringing materials for")}, {TEXT("Deconstruct"), TEXT("deconstructing")},
			{TEXT("RemoveFloor"), TEXT("removing the floor")}, {TEXT("WindowWork"), TEXT("fitting")}, {TEXT("StringWires"), TEXT("wiring")}, {TEXT("Earthworks"), TEXT("digging")},
			{TEXT("RearmTraps"), TEXT("rearming")}, {TEXT("UprightBuildings"), TEXT("standing up")}, {TEXT("HarvestCrops"), TEXT("harvesting")}, {TEXT("SowCrops"), TEXT("sowing")},
			{TEXT("Mine"), TEXT("mining")}, {TEXT("DrillDeep"), TEXT("drilling")}, {TEXT("CutOrHarvestDesignatedPlants"), TEXT("cutting")},
			{TEXT("HaulToStockpile"), TEXT("hauling")}, {TEXT("HaulCorpses"), TEXT("hauling")}, {TEXT("CarryToFacility"), TEXT("carrying")}, {TEXT("GraveWork"), TEXT("digging at")}, {TEXT("FillPools"), TEXT("filling")}, {TEXT("LayTable"), TEXT("laying")}, {TEXT("HangBunting"), TEXT("hanging bunting by")}, {TEXT("Strip"), TEXT("stripping")},
			{TEXT("Refuel"), TEXT("refuelling")}, {TEXT("LoadPods"), TEXT("loading")}, {TEXT("CleanFilth"), TEXT("cleaning")},
			{TEXT("ClearSnow"), TEXT("clearing")}, {TEXT("ExtinguishFires"), TEXT("putting out")}, {TEXT("TendPatients"), TEXT("tending")},
			{TEXT("Rescue"), TEXT("rescuing")}, {TEXT("FeedPatients"), TEXT("feeding")}, {TEXT("Research"), TEXT("researching at")},
			{TEXT("FlickSwitches"), TEXT("flicking")}, {TEXT("OpenContainers"), TEXT("opening")}, {TEXT("HuntDesignated"), TEXT("hunting")},
			{TEXT("Tame"), TEXT("taming")}, {TEXT("Train"), TEXT("training")}, {TEXT("Slaughter"), TEXT("slaughtering")},
			{TEXT("Milk"), TEXT("milking")}, {TEXT("Shear"), TEXT("shearing")}, {TEXT("BuildArt"), TEXT("sculpting")},
			{TEXT("CapturePrisoners"), TEXT("capturing")}, {TEXT("OverseeSlaves"), TEXT("overseeing")}, {TEXT("RepairWeapons"), TEXT("repairing")}, {TEXT("RepairApparel"), TEXT("mending")}};
		if (const TCHAR* const* Verb = Verbs.Find(Task))
		{
			return *Verb;
		}
		return Task.StartsWith(TEXT("DoBills")) ? TEXT("working at") : TEXT("working on");
	}
}

bool UOrdersSubsystem::OpenWorkMenu(USimSubsystem& Bridge, const TArray<const colony::ThingView*>& Pawns, colony::CellPos Cell)
{
	const colony::Sim* Sim = Bridge.GetSim();
	const colony::ThingView* Pawn = nullptr;
	for (const colony::ThingView* View : Pawns)
	{
		if (View && !View->drafted && !View->dead)
		{
			Pawn = View;
			break;
		}
	}
	if (!Sim || !Pawn)
	{
		return false;
	}
	// The scanners only read the world (JobSystem::workHereOptions), so asking between steps is safe.
	const std::vector<colony::JobSystem::WorkHereOption> Options = const_cast<colony::Sim*>(Sim)->jobs().workHereOptions(Pawn->id, Cell);
	DraftMenu.Reset();
	for (const colony::JobSystem::WorkHereOption& Option : Options)
	{
		FDraftMenuOption Line;
		Line.Kind = DraftMenuKindWork;
		Line.Task = UTF8_TO_TCHAR(Option.task.c_str());
		Line.Cell = Cell;
		Line.Target = Option.target;
		FString What;
		if (Option.targetDef.valid())
		{
			What = UTF8_TO_TCHAR(Sim->defs().get(Option.targetDef).label().c_str());
		}
		else if (Option.task == "SowCrops" || Option.task == "HarvestCrops")
		{
			What = TEXT("the growing zone");
		}
		else
		{
			What = TEXT("here");
		}
		// Clothes or armour lying there: put it on now, and keep it on whatever the outfit says (sneed 2026-12-11).
		Line.Label = colony::JobSystem::isWearTask(Option.task) ? FString::Printf(TEXT("Wear %s"), *What)
			: colony::JobSystem::isLoadTask(Option.task) ? FString::Printf(TEXT("Load %s"), *What)
			: FString::Printf(TEXT("Prioritize %s %s"), OrdersTaskVerb(Line.Task), *What);
		DraftMenu.Add(Line);
	}
	if (DraftMenu.IsEmpty())
	{
		return false;
	}
	bDraftMenuForDrafted = false;
	bDraftMenuFresh = true;
	bDraftMenuArmed = false;
	return true;
}

bool UOrdersSubsystem::OpenSlaveMenu(USimSubsystem& Bridge, const TArray<const colony::ThingView*>& Pawns, const colony::ThingView& Slave)
{
	// Only reading the world, as OpenWorkMenu does.
	colony::Sim* Sim = const_cast<colony::Sim*>(Bridge.GetSim());
	const colony::ThingView* Pawn = nullptr;
	for (const colony::ThingView* View : Pawns)
	{
		if (View && !View->drafted && !View->dead && !View->slave && View->id != Slave.id)
		{
			Pawn = View;
			break;
		}
	}
	if (!Sim || !Pawn)
	{
		return false;
	}
	DraftMenu.Reset();
	const std::string Why = Sim->prisoners().overseeReason(Pawn->id, Slave.id);
	const int32 Percent = FMath::RoundToInt32(FMath::Clamp(Slave.suppression, 0.0f, 1.0f) * 100.0f);
	const FString What = FString::Printf(TEXT("Discipline: suppression is %d%%"), Percent);
	FDraftMenuOption Line;
	Line.Kind = DraftMenuKindOversee;
	Line.Target = Slave.id;
	Line.bEnabled = Why.empty();
	Line.Label = Why.empty() ? What : FString::Printf(TEXT("%s (%s)"), *What, UTF8_TO_TCHAR(Why.c_str()));
	DraftMenu.Add(Line);
	bDraftMenuForDrafted = false;
	bDraftMenuFresh = true;
	bDraftMenuArmed = false;
	return true;
}

bool UOrdersSubsystem::OpenConcubineMenu(USimSubsystem& Bridge, const TArray<const colony::ThingView*>& Pawns, const colony::ThingView& Other)
{
	const colony::Sim* Sim = Bridge.GetSim();
	const colony::ThingView* Pawn = nullptr;
	for (const colony::ThingView* View : Pawns)
	{
		if (View && !View->drafted && !View->dead && View->id != Other.id)
		{
			Pawn = View;
			break;
		}
	}
	// Free adults only: for anyone else there is nothing to offer, not even greyed.
	if (!Sim || !Pawn || !Sim->social().rules().concubines || !Sim->social().freeAdult(Pawn->id) || !Sim->social().freeAdult(Other.id))
	{
		return false;
	}
	const auto NameOf = [Sim](colony::Entity Who)
	{
		const colony::Colonist* Colonist = Sim->colonistOf(Who);
		return Colonist ? FString(UTF8_TO_TCHAR(Colonist->firstName.c_str())) : FString(TEXT("them"));
	};
	const FString Asker = NameOf(Pawn->id);
	const FString Asked = NameOf(Other.id);
	DraftMenu.Reset();
	FDraftMenuOption Line;
	Line.Target = Other.id;
	if (Sim->social().concubines(Pawn->id, Other.id))
	{
		Line.Kind = DraftMenuKindEndConcubine;
		Line.Label = FString::Printf(TEXT("Suggest %s and %s part as friends"), *Asker, *Asked);
	}
	else
	{
		const std::string Why = Sim->social().concubineReason(Pawn->id, Other.id);
		Line.Kind = DraftMenuKindConcubine;
		Line.bEnabled = Why.empty();
		Line.Label = FString::Printf(TEXT("Suggest %s asks %s to be concubine and partner"), *Asker, *Asked);
		if (!Why.empty())
		{
			Line.Label += FString::Printf(TEXT(" (%s)"), UTF8_TO_TCHAR(Why.c_str()));
		}
	}
	DraftMenu.Add(Line);
	bDraftMenuForDrafted = false;
	bDraftMenuFresh = true;
	bDraftMenuArmed = false;
	return true;
}

bool UOrdersSubsystem::HandleRotateOrDraftKey()
{
	// A selected colonist (Draft R) takes R before the ghost does (repair is Y since 2026-12-15) (sneed 2026-12-05); the Turn (R)
	// button on the Build strip still turns it.
	if (Tool == EOrderTool::Build && !SelectionClaimsKey(EKeys::R))
	{
		RotateBuilding();
		return true;
	}
	if (Tool == EOrderTool::BlueprintPaste && !SelectionClaimsKey(EKeys::R))
	{
		if (UBlueprintSubsystem* Blueprints = GetWorld()->GetSubsystem<UBlueprintSubsystem>())
		{
			Blueprints->TurnPaste();
		}
		return true;
	}
	return ToggleDraftSelected();
}

void UOrdersSubsystem::SetHoverCell(colony::CellPos Cell)
{
	Hover = Cell;
	bHasHover = true;
}

void UOrdersSubsystem::BeginDrag(colony::CellPos Cell)
{
	if (Tool == EOrderTool::None)
	{
		return;
	}
	SetHoverCell(Cell);
	DragStart = Cell;
	bDragging = true;
	if (Tool == EOrderTool::LevelEarth)
	{
		LevelStartCm = LevelHeightAtCm(Cell);
	}
}

int32 UOrdersSubsystem::LevelHeightAtCm(colony::CellPos Cell) const
{
	// The ground in the middle of the cell, on the 25 cm steps every base keeps (docs/design/earthworks.md).
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim())
	{
		return 0;
	}
	const colony::Map& Map = Bridge->GetSim()->map();
	const float Metres = Map.heightAt(static_cast<float>(Cell.x) + 0.5f, static_cast<float>(Cell.y) + 0.5f);
	return FMath::RoundToInt32(Metres / colony::Map::kLevelStepM) * FMath::RoundToInt32(colony::Map::kLevelStepM * 100.0f);
}

colony::CellRect UOrdersSubsystem::DragRect() const
{
	return OrdRectOf(bDragging ? DragStart : Hover, Hover);
}

void UOrdersSubsystem::GetBuildOrigins(TArray<colony::CellPos>& Out) const
{
	Out.Reset();
	const USimSubsystem* Bridge = GetBridge();
	if (Tool != EOrderTool::Build || !BuildDef.valid() || !bHasHover || !Bridge || !Bridge->GetSim() || IsWireTool())
	{
		return;
	}
	const FBuildOption* Option = FindOption(BuildDef);
	const int32 SizeX = MoveThing != colony::kNoEntity ? MoveSizeX : bInstantBuild ? InstantSizeX : Option ? Option->SizeX : 1;
	const int32 SizeY = MoveThing != colony::kNoEntity ? MoveSizeY : bInstantBuild ? InstantSizeY : Option ? Option->SizeY : 1;
	const colony::CellRect Foot = colony::footprintRect(colony::CellPos{0, 0, 0}, SizeX, SizeY, BuildRot);
	if (BuildShape == colony::DragShape::Single || MoveThing != colony::kNoEntity || bInstantBuild)
	{
		// One, with its footprint centred on the cursor's cell.
		Out.Add(colony::CellPos{Hover.x - (Foot.sizeX - 1) / 2, Hover.y - (Foot.sizeY - 1) / 2, Hover.level});
		return;
	}
	// A line, a room's outline or a filled rectangle from where the drag started (BuildPlanner::dragCells, the sim's own shapes).
	const colony::CellPos From = bDragging ? DragStart : Hover;
	std::vector<colony::CellPos> Cells = colony::BuildPlanner::dragCells(From, Hover, BuildShape, Foot.sizeX, Foot.sizeY);
	const colony::Sim& PlanSim = *GetBridge()->GetSim();
	if (PlanSim.defs().get(BuildDef).kind() == "Things" && PlanSim.oil().isPipe(BuildDef))
	{
		// Raised and buried pipes stand only here and there along the drag (BuildPlanner::pipeRun).
		const std::vector<colony::PlannedSpot> Run = colony::BuildPlanner(PlanSim).pipeRun(PlanSim.defs().get(BuildDef).defName(), Cells);
		Cells.clear();
		for (const colony::PlannedSpot& Spot : Run)
		{
			Cells.push_back(Spot.cell);
		}
	}
	for (colony::CellPos Cell : Cells)
	{
		if (Out.Num() >= OrdMaxBuildOrigins)
		{
			break;
		}
		Cell.level = Hover.level;
		Out.Add(Cell);
	}
}

bool UOrdersSubsystem::IsCeilingWallTool() const
{
	const USimSubsystem* Bridge = GetBridge();
	if (Tool != EOrderTool::Build || bInstantBuild || MoveThing != colony::kNoEntity || !BuildDef.valid() || !Bridge || !Bridge->GetSim())
	{
		return false;
	}
	const colony::Def& Def = Bridge->GetSim()->defs().get(BuildDef);
	return Def.kind() == "Things" && Def.flag("building.holdsRoof") && Def.has("visual.link");  // the wall
}

bool UOrdersSubsystem::HandleWallStoreyKey(int32 Storeys)
{
	if (!IsCeilingWallTool() || ImGui::GetIO().WantTextInput)
	{
		return false;
	}
	WallStoreys = FMath::Clamp(Storeys, 1, 3);
	Say(WallStoreys == 1 ? FString(TEXT("Walls: 1 storey (3 m)")) : FString::Printf(TEXT("Walls: %d storeys (%d m), built from the bottom up"), WallStoreys, WallStoreys * 3));
	return true;
}

bool UOrdersSubsystem::CanPlace(colony::DefId Def, colony::CellPos Origin, colony::Rot4 Rot) const
{
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim() || !Def.valid())
	{
		return false;
	}
	// The sim's own rule for the plan (docs/design/build-menu.md): map edge, water, rock, a building, a plan, a floor already laid,
	// levels and climbing.
	if (MoveThing != colony::kNoEntity && Def == BuildDef)
	{
		return Bridge->GetSim()->jobs().whyNotMove(MoveThing, Origin, Rot).empty();  // its own cells count as free
	}
	if (bInstantBuild && Def == BuildDef)
	{
		// The spawn menu: the sim's own rule for putting a building down (Things::spawnAt), every footprint cell fitting
		// and free of buildings. Research and costs don't count.
		const colony::Sim& Sim = *Bridge->GetSim();
		const colony::Def& Placed = Sim.defs().get(Def);
		const colony::CellRect Rect = colony::footprintRect(Origin, InstantSizeX, InstantSizeY, Rot);
		for (int32 Y = Rect.minY; Y < Rect.minY + Rect.sizeY; ++Y)
		{
			for (int32 X = Rect.minX; X < Rect.minX + Rect.sizeX; ++X)
			{
				const colony::CellPos Cell{X, Y, Rect.level};
				if (!Sim.map().inBounds(Cell) || !colony::buildingFitsCell(Sim.map(), Placed, Cell) || Sim.map().buildingAt(Cell) != colony::kNoEntity)
				{
					return false;
				}
			}
		}
		return true;
	}
	const colony::Construction& Construction = Bridge->GetSim()->construction();
	const colony::DefId Stuff = Def == BuildDef ? BuildStuff : colony::DefId();
	const FBuildOption* Option = FindOption(Def);
	if (Option && Option->bTool)
	{
		// A tool (window, remove ceiling) has no blueprint: the planner says whether the sim would take the mark.
		const colony::Sim& Sim = *Bridge->GetSim();
		return colony::BuildPlanner(Sim).preview(Sim.defs().get(Def).defName(), std::string(), Origin, Origin, Rot, colony::DragShape::Single).plannable > 0;
	}
	return Option && Option->bFloor ? Construction.whyNotFloorPlan(Def, Stuff, Origin).empty() : Construction.whyNotBlueprint(Def, Stuff, Origin, Rot).empty();
}

int32 UOrdersSubsystem::EndDrag(colony::CellPos Cell)
{
	USimSubsystem* Bridge = GetBridge();
	if (!bDragging || !Bridge || !Bridge->GetSim())
	{
		bDragging = false;
		return 0;
	}
	SetHoverCell(Cell);
	const int32 SentBefore = CommandsSent;
	const colony::CellRect Rect = DragRect();
	const colony::Snapshot& Snapshot = Bridge->GetCurrentSnapshot();
	switch (Tool)
	{
		case EOrderTool::Build:
		{
			if (UWireSubsystem* Wires = IsWireTool() ? GetWorld()->GetSubsystem<UWireSubsystem>() : nullptr)
			{
				Wires->Click();
				break;
			}
			TArray<colony::CellPos> Origins;
			GetBuildOrigins(Origins);
			if (MoveThing != colony::kNoEntity)
			{
				const colony::Entity Moving = MoveThing;
				if (Origins.IsEmpty() || !CanPlace(BuildDef, Origins[0], BuildRot))
				{
					const std::string Why = Origins.IsEmpty() ? std::string("no place") : Bridge->GetSim()->jobs().whyNotMove(Moving, Origins[0], BuildRot);
					Say(FString::Printf(TEXT("Can't move it there: %s"), UTF8_TO_TCHAR(Why.c_str())));
					break;
				}
				Submit(colony::MoveBuildingCommand{Moving, Origins[0], BuildRot, false});
				Say(TEXT("A builder will move it there"));
				bDragging = false;
				CancelTool();
				break;
			}
			if (bInstantBuild)
			{
				// The spawn menu: built at once, the tool stays in hand for another.
				const std::string Spawned = Bridge->GetSim()->defs().get(BuildDef).defName();
				if (Origins.IsEmpty() || !CanPlace(BuildDef, Origins[0], BuildRot))
				{
					Say(TEXT("Can't put it there"));
					break;
				}
				Submit(colony::SpawnThingCommand{Spawned, Origins[0], 1, BuildRot});
				Say(FString::Printf(TEXT("Built %s"), *OrdCapital(Bridge->GetSim()->defs().get(BuildDef).label())));
				break;
			}
			const std::string DefName = Bridge->GetSim()->defs().get(BuildDef).defName();
			const std::string StuffName = BuildStuff.valid() ? Bridge->GetSim()->defs().get(BuildStuff).defName() : std::string();
			int32 Skipped = 0;
			// A pipe run brings its own valves, supports and ways to face (BuildPlanner::pipeRun).
			std::vector<colony::PlannedSpot> PipeSpots;
			if (Bridge->GetSim()->oil().isPipe(BuildDef) && !Origins.IsEmpty())
			{
				PipeSpots = colony::BuildPlanner(*Bridge->GetSim()).preview(DefName, StuffName, DragStart, Origins.Last(), BuildRot, BuildShape).spots;
			}
			for (const colony::PlannedSpot& Spot : PipeSpots)
			{
				if (!Spot.whyNot.empty())
				{
					++Skipped;
					continue;
				}
				Submit(colony::PlaceBlueprintCommand{Spot.defName.empty() ? DefName : Spot.defName, StuffName, Spot.cell, Spot.turn < 0 ? BuildRot : static_cast<colony::Rot4>(Spot.turn)});
			}
			for (const colony::CellPos& Origin : Origins)
			{
				if (!PipeSpots.empty())
				{
					break;
				}
				if (!CanPlace(BuildDef, Origin, BuildRot))
				{
					++Skipped;
					continue;
				}
				Submit(colony::PlaceBlueprintCommand{DefName, StuffName, Origin, BuildRot});
			}
			const int32 Planned = CommandsSent - SentBefore;
			if (Planned > 0 && WallStoreys > 1 && IsCeilingWallTool())
			{
				// Taller walls (keys 2 and 3): each storey over the one planned under it, bottom up; the sim refuses any
				// that would go past the third level or onto nothing.
				for (int32 Storey = 1; Storey < WallStoreys; ++Storey)
				{
					for (const colony::CellPos& Origin : Origins)
					{
						Submit(colony::PlaceBlueprintCommand{DefName, StuffName, colony::CellPos{Origin.x, Origin.y, Origin.level + Storey}, BuildRot});
					}
				}
			}
			if (Planned > 0 && bAddCeiling && IsCeilingWallTool() && !Origins.IsEmpty())
			{
				// "Add ceiling" (sneed 2026-12-10): after the walls, ceilings over any room they close in. Any wall cell of the
				// drag touches the room it closes; the first and the middle one cover a drag that closes two.
				Submit(colony::PlaceBlueprintCommand{"AutoCeilingTool", StuffName, Origins[Origins.Num() / 2], BuildRot});
				if (Origins.Num() > 1)
				{
					Submit(colony::PlaceBlueprintCommand{"AutoCeilingTool", StuffName, Origins[0], BuildRot});
				}
			}
			Say(Planned > 0 ? FString::Printf(TEXT("Planned %d x %s%s"), Planned, *OrdCapital(Bridge->GetSim()->defs().get(BuildDef).label()),
					Skipped > 0 ? *FString::Printf(TEXT(" (%d cells blocked)"), Skipped) : TEXT(""))
				: FString(TEXT("Can't build there")));
			break;
		}
		case EOrderTool::BlueprintArea:
			if (UBlueprintSubsystem* Blueprints = GetWorld()->GetSubsystem<UBlueprintSubsystem>())
			{
				Blueprints->OnAreaDragged(Rect);
			}
			break;
		case EOrderTool::BlueprintPaste:
			if (UBlueprintSubsystem* Blueprints = GetWorld()->GetSubsystem<UBlueprintSubsystem>())
			{
				Blueprints->PasteAt(Cell);
			}
			break;
		case EOrderTool::PanelPick:
			break;  // the press itself was the pick
		case EOrderTool::Stockpile:
			Submit(colony::CreateStockpileCommand{Rect, colony::StoragePriority::Normal});
			Say(FString::Printf(TEXT("Stockpile zone %d x %d"), Rect.sizeX, Rect.sizeY));
			break;
		case EOrderTool::RemoveZone:
			// Stockpile, growing and animal zones alike (each command fails quietly where it finds no zone of its kind).
			Submit(colony::RemoveZoneCellsCommand{Rect});
			Submit(colony::RemoveGrowingZoneCellsCommand{Rect});
			for (const colony::CellPos& Cell : Snapshot.animalZoneCells)
			{
				if (Rect.contains(Cell))
				{
					Submit(colony::RemoveAnimalZoneCellsCommand{Rect});
					break;
				}
			}
			for (const colony::FishingGroundView& Ground : Snapshot.waters.grounds)
			{
				// A fishing ground goes as a whole: only its water counts, so there is nothing to cut out of it.
				if (Ground.rect.minX < Rect.minX + Rect.sizeX && Rect.minX < Ground.rect.minX + Ground.rect.sizeX && Ground.rect.minY < Rect.minY + Rect.sizeY &&
					Rect.minY < Ground.rect.minY + Ground.rect.sizeY)
				{
					colony::WaterOrderCommand Drop;
					Drop.action = "removeGround";
					Drop.boat = Ground.id;
					Submit(std::move(Drop));
				}
			}
			Say(TEXT("Zone cells removed"));
			break;
		case EOrderTool::FishingGround:
		{
			colony::WaterOrderCommand Mark;
			Mark.action = "ground";
			Mark.rect = Rect;
			Submit(std::move(Mark));
			Say(FString::Printf(TEXT("Fishing ground %d x %d"), Rect.sizeX, Rect.sizeY));
			break;
		}
		case EOrderTool::Grow:
		{
			if (!GrowCrop.valid())
			{
				SetGrowCrop(TEXT("Plant_Rice"));
			}
			if (!GrowCrop.valid())
			{
				Say(TEXT("No crop to sow"));
				break;
			}
			const colony::Def& Crop = Bridge->GetSim()->defs().get(GrowCrop);
			Submit(colony::CreateGrowingZoneCommand{Rect, Crop.defName()});
			Say(FString::Printf(TEXT("Growing zone %d x %d: %s"), Rect.sizeX, Rect.sizeY, *OrdCapital(Crop.label())));
			break;
		}
		case EOrderTool::RoofArea:
		case EOrderTool::NoRoofArea:
		case EOrderTool::ClearRoofArea:
		{
			// The roof areas (docs/design/roofs.md "Roof areas"): 1 roof here, 2 keep it open, 0 no mark.
			const uint8 Mark = Tool == EOrderTool::RoofArea ? 1 : (Tool == EOrderTool::NoRoofArea ? 2 : 0);
			Submit(colony::SetRoofAreaCommand{Rect, Mark});
			Say(Mark == 1 ? FString::Printf(TEXT("Roof area %d x %d: builders put a roof up where walls hold it"), Rect.sizeX, Rect.sizeY)
				: Mark == 2 ? FString::Printf(TEXT("No roof area %d x %d: builders take built roofs off"), Rect.sizeX, Rect.sizeY)
							: FString(TEXT("Roof area marks removed")));
			break;
		}
		case EOrderTool::LandingZone:
		case EOrderTool::RemoveLandingZone:
		{
			const bool bAdd = Tool == EOrderTool::LandingZone;
			Submit(colony::SetLandingZoneCommand{Rect, bAdd});
			Say(bAdd ? FString::Printf(TEXT("Landing zone %d x %d"), Rect.sizeX, Rect.sizeY) : FString(TEXT("Landing zone cells removed")));
			break;
		}
		case EOrderTool::Mine:
			Submit(colony::DesignateCommand{Rect, colony::DesignationKind::Mine});
			Say(FString::Printf(TEXT("Mine %d x %d"), Rect.sizeX, Rect.sizeY));
			break;
		case EOrderTool::Chop:
		{
			// Only the trees (RimWorld's "Chop wood"), not every blade of grass (PC 2026-11-24: 61 marks for 4 trees).
			colony::DesignateCommand Chop{Rect, colony::DesignationKind::CutPlant};
			Chop.treesOnly = true;
			Submit(Chop);
			Say(FString::Printf(TEXT("Chop %d x %d"), Rect.sizeX, Rect.sizeY));
			break;
		}
		case EOrderTool::Harvest:
			Submit(colony::DesignateCommand{Rect, colony::DesignationKind::HarvestPlant});
			Say(FString::Printf(TEXT("Harvest %d x %d"), Rect.sizeX, Rect.sizeY));
			break;
		case EOrderTool::RemoveFloor:
		{
			bool bFloor = false;
			for (int32 Y = Rect.minY; Y < Rect.minY + Rect.sizeY && !bFloor; ++Y)
			{
				for (int32 X = Rect.minX; X < Rect.minX + Rect.sizeX && !bFloor; ++X)
				{
					bFloor = Bridge->GetSim()->floors().at(colony::CellPos{X, Y, Rect.level}).valid();
				}
			}
			if (bFloor)
			{
				Submit(colony::DesignateCommand{Rect, colony::DesignationKind::RemoveFloor});
			}
			Say(bFloor ? FString(TEXT("Floor marked to be taken up")) : FString(TEXT("No floor there")));
			break;
		}
		case EOrderTool::Cancel:
		{
			bool bMark = false;
			for (const colony::DesignationView& Mark : Snapshot.designations)
			{
				bMark = bMark || Rect.contains(Mark.cell);
			}
			if (bMark)
			{
				Submit(colony::CancelDesignationsCommand{Rect, colony::DesignationKind::None});
			}
			TArray<colony::Entity> CancelledPlans;
			for (const colony::ThingView& View : Snapshot.things)
			{
				if (View.category == colony::ThingCategory::Building && (View.stage != colony::ConstructionStage::Built || View.markedForDeconstruct) &&
					OrdOverlap(Rect, OrdThingRect(View)))
				{
					CancelledPlans.Add(View.id);
					Submit(colony::CancelBuildCommand{View.id});
				}
			}
			RememberPlans(*Bridge, CancelledPlans);  // Ctrl+Z puts them back
			if (UWireSubsystem* Wires = CommandsSent == SentBefore ? GetWorld()->GetSubsystem<UWireSubsystem>() : nullptr; Wires && Wires->RemoveAimed())
			{
				break;  // a hanging wire under the cursor
			}
			Say(CommandsSent > SentBefore ? FString(TEXT("Cancelled")) : FString(TEXT("Nothing to cancel there")));
			break;
		}
		case EOrderTool::LevelEarth:
		{
			const int32 HeightCm = LevelStartCm + LevelNudgeCm;
			Submit(colony::LevelEarthCommand{Rect, HeightCm});
			Say(FString::Printf(TEXT("Level earth %d x %d at %.2f m"), Rect.sizeX, Rect.sizeY, static_cast<float>(HeightCm) / 100.0f));
			break;
		}
		case EOrderTool::CancelEarth:
			Submit(colony::CancelEarthworksCommand{Rect});
			Say(TEXT("Earthworks cancelled"));
			break;
		case EOrderTool::PaintArea:
		case EOrderTool::EraseArea:
		{
			const bool bAdd = Tool == EOrderTool::PaintArea;
			Submit(colony::PaintAreaCommand{AreaToolArea, Rect, bAdd});
			Say(bAdd ? FString::Printf(TEXT("Area painted %d x %d"), Rect.sizeX, Rect.sizeY) : FString(TEXT("Area cells taken off")));
			break;
		}
		case EOrderTool::AnimalZone:
			Submit(colony::CreateAnimalZoneCommand{Rect});
			Say(FString::Printf(TEXT("Animal zone %d x %d"), Rect.sizeX, Rect.sizeY));
			break;
		case EOrderTool::Tame:
		case EOrderTool::Hunt:
		case EOrderTool::Slaughter:
		{
			// The sim marks every animal in the rectangle that can take the mark (wild ones to tame or hunt, tame ones to slaughter).
			const TCHAR* Mark = Tool == EOrderTool::Tame ? TEXT("Tame") : (Tool == EOrderTool::Hunt ? TEXT("Hunt") : TEXT("Slaughter"));
			Submit(colony::MarkAnimalsInAreaCommand{Rect, TCHAR_TO_UTF8(Mark), true});
			Say(FString::Printf(TEXT("%s: animals in %d x %d marked"), Mark, Rect.sizeX, Rect.sizeY));
			break;
		}
		case EOrderTool::Deconstruct:
			for (const colony::ThingView& View : Snapshot.things)
			{
				if (View.category == colony::ThingCategory::Building && View.stage == colony::ConstructionStage::Built && !View.markedForDeconstruct &&
					OrdOverlap(Rect, OrdThingRect(View)))
				{
					Submit(colony::DeconstructCommand{View.id});
				}
			}
			if (UWireSubsystem* Wires = CommandsSent == SentBefore ? GetWorld()->GetSubsystem<UWireSubsystem>() : nullptr; Wires && Wires->RemoveAimed())
			{
				break;  // a hanging wire under the cursor
			}
			Say(CommandsSent > SentBefore ? FString(TEXT("Marked to take down")) : FString(TEXT("No building there")));
			break;
		default:
			break;
	}
	bDragging = false;
	if (CommandsSent > SentBefore)
	{
		FlushIfPaused();
	}
	return CommandsSent - SentBefore;
}

// ---- Orders on selected things -----------------------------------------------------------------

int32 UOrdersSubsystem::ToggleDeconstruct(const USimSubsystem& Bridge, const TArray<colony::Entity>& Things)
{
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	TArray<const colony::ThingView*> Built;
	bool bAllMarked = true;
	for (const colony::Entity Thing : Things)
	{
		const colony::ThingView* View = Snapshot.find(Thing);
		if (View && View->category == colony::ThingCategory::Building && View->stage == colony::ConstructionStage::Built)
		{
			Built.Add(View);
			bAllMarked = bAllMarked && View->markedForDeconstruct;
		}
	}
	const int32 SentBefore = CommandsSent;
	for (const colony::ThingView* View : Built)
	{
		// X again takes the mark off (a toggle); a colonist with Construction work does the taking down.
		if (bAllMarked)
		{
			Submit(colony::CancelBuildCommand{View->id});
		}
		else if (!View->markedForDeconstruct)
		{
			Submit(colony::DeconstructCommand{View->id});
		}
	}
	if (CommandsSent > SentBefore)
	{
		Say(bAllMarked ? FString(TEXT("Deconstruct cancelled")) : FString(TEXT("Marked to take down")));
		FlushIfPaused();
	}
	return CommandsSent - SentBefore;
}

int32 UOrdersSubsystem::ToggleRepair(const USimSubsystem& Bridge, const TArray<colony::Entity>& Things)
{
	// R: repair on for all of them, or off for all when every one already has it on.
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	TArray<const colony::ThingView*> Built;
	bool bAllOn = true;
	for (const colony::Entity Thing : Things)
	{
		const colony::ThingView* View = Snapshot.find(Thing);
		if (View && View->category == colony::ThingCategory::Building && View->stage == colony::ConstructionStage::Built && View->maxHitPoints > 0 &&
			!View->unowned)
		{
			Built.Add(View);
			bAllOn = bAllOn && !View->noRepair;
		}
	}
	const int32 SentBefore = CommandsSent;
	for (const colony::ThingView* View : Built)
	{
		if (bAllOn || View->noRepair)
		{
			Submit(colony::SetRepairCommand{View->id, !bAllOn});
		}
	}
	if (CommandsSent > SentBefore)
	{
		Say(bAllOn ? FString(TEXT("Auto repair off: left as it is when damaged")) : FString(TEXT("Auto repair on: builders mend it when damaged")));
		FlushIfPaused();
	}
	return CommandsSent - SentBefore;
}

void UOrdersSubsystem::OrderDoors(const USimSubsystem& Bridge, const TArray<colony::Entity>& Things, colony::ThingMark Mark)
{
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	TSet<uint32> Told;  // once for each wide door: the sim tells the whole row
	for (const colony::Entity Thing : Things)
	{
		const colony::ThingView* View = Snapshot.find(Thing);
		if (!View || View->doorFirst == colony::kNoEntity || View->unowned || View->stage != colony::ConstructionStage::Built)
		{
			continue;
		}
		bool bAlready = false;
		Told.Add(static_cast<uint32>(entt::to_integral(View->doorFirst)), &bAlready);
		if (!bAlready)
		{
			Submit(colony::ThingMarkCommand{View->id, Mark, true});
		}
	}
	FlushIfPaused();
}

int32 UOrdersSubsystem::ToggleUpright(const USimSubsystem& Bridge, const TArray<colony::Entity>& Things)
{
	// U: every selected knocked-over building marked to be stood up, or the marks off when all have them.
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	TArray<const colony::ThingView*> Down;
	bool bAllMarked = true;
	for (const colony::Entity Thing : Things)
	{
		const colony::ThingView* View = Snapshot.find(Thing);
		if (View && View->category == colony::ThingCategory::Building && View->toppled)
		{
			Down.Add(View);
			bAllMarked = bAllMarked && View->uprightMarked;
		}
	}
	const int32 SentBefore = CommandsSent;
	for (const colony::ThingView* View : Down)
	{
		if (bAllMarked || !View->uprightMarked)
		{
			Submit(colony::ThingMarkCommand{View->id, colony::ThingMark::Upright, !bAllMarked});
		}
	}
	if (CommandsSent > SentBefore)
	{
		Say(bAllMarked ? FString(TEXT("Left lying where it fell")) : FString(TEXT("A builder will stand it up")));
		FlushIfPaused();
	}
	return CommandsSent - SentBefore;
}

/** A selected brood mound (docs/design/monsters.md "Insects think"), or null. */
static const colony::ThingView* OrdNestOf(const USimSubsystem& Bridge, const colony::ThingView* Only)
{
	const colony::Sim* Sim = Bridge.GetSim();
	return Sim && Only && Only->category == colony::ThingCategory::Building && Only->def == Sim->defs().idOf("Things", "Hive") ? Only : nullptr;
}

static FString OrdNestTip(const colony::ThingView& Nest)
{
	const TCHAR* Mood = Nest.nestMood == 2 ? TEXT("The nest is out to kill.") : Nest.nestMood == 1 ? TEXT("Something in it has heard you.") : TEXT("The nest is quiet.");
	return Nest.nestMarked
		? FString::Printf(TEXT("Your people are on their way to take it apart. Click to call them off. %s"), Mood)
		: FString::Printf(TEXT("Send your people to destroy it: those you have drafted, or everyone who is armed. They fight whatever comes at them and go back to work after. %s"), Mood);
}

int32 UOrdersSubsystem::ToggleNestOrder(const colony::ThingView& Nest)
{
	const int32 SentBefore = CommandsSent;
	Submit(colony::ThingMarkCommand{Nest.id, colony::ThingMark::DestroyNest, !Nest.nestMarked});
	Say(Nest.nestMarked ? FString(TEXT("Called off: the nest is left alone")) : FString(TEXT("On their way to destroy the nest")));
	FlushIfPaused();
	return CommandsSent - SentBefore;
}

int32 UOrdersSubsystem::CancelPlans(const USimSubsystem& Bridge, const TArray<colony::Entity>& Things)
{
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	const int32 SentBefore = CommandsSent;
	for (const colony::Entity Thing : Things)
	{
		const colony::ThingView* View = Snapshot.find(Thing);
		if (View && View->category == colony::ThingCategory::Building && View->stage != colony::ConstructionStage::Built)
		{
			Submit(colony::CancelBuildCommand{View->id});
		}
	}
	if (CommandsSent > SentBefore)
	{
		Say(TEXT("Plan cancelled"));
		FlushIfPaused();
	}
	return CommandsSent - SentBefore;
}

namespace
{
	/** What the selected things' order buttons count (DrawSelectedOrders and SelectionClaimsKey). */
	struct FOrdSelectedCounts
	{
		int32 Plans = 0;
		int32 Built = 0;
		int32 Marked = 0;
		int32 Repairable = 0;
		int32 RepairOn = 0;
		int32 Toppled = 0;     // knocked over (solids.md)
		int32 UprightOn = 0;   // ...and marked to be stood up
		int32 Doors = 0;       // the colony's doors (doors.md), and how many are told to stay open or shut
		int32 DoorsOpen = 0;
		int32 DoorsShut = 0;
		bool bMovable = false;
		bool bColonist = false;
	};

	/** The glass house a selected, finished glass wall or door belongs to (docs/design/glass-houses.md), or null. */
	const colony::GlassHouse* OrdGlassHouseOf(const USimSubsystem& Bridge, const colony::ThingView* View)
	{
		const colony::Sim* Sim = Bridge.GetSim();
		if (!View || !Sim || View->category != colony::ThingCategory::Building || View->stage != colony::ConstructionStage::Built)
		{
			return nullptr;
		}
		const colony::GlassHouses& Houses = Sim->glassHouses();
		if (!Houses.isGlazed(View->def) && !Houses.isGlassDoor(View->def))
		{
			return nullptr;
		}
		return Houses.houseOfWallOrFloor(colony::CellPos{FMath::FloorToInt32(View->x), FMath::FloorToInt32(View->y), 0});
	}

	/** The roof shape after `Style` when the player cycles them: gable, arch, dome. */
	colony::ThingMark OrdNextGlassRoof(colony::GlassRoofStyle Style, FString& OutName)
	{
		switch (Style)
		{
			case colony::GlassRoofStyle::Gable: OutName = TEXT("arched"); return colony::ThingMark::GlassRoofArch;
			case colony::GlassRoofStyle::Arch: OutName = TEXT("dome"); return colony::ThingMark::GlassRoofDome;
			case colony::GlassRoofStyle::Dome: break;
		}
		OutName = TEXT("gable");
		return colony::ThingMark::GlassRoofGable;
	}

	FOrdSelectedCounts OrdCountSelected(const USimSubsystem& Bridge, const TArray<colony::Entity>& Things)
	{
		FOrdSelectedCounts Out;
		const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
		const colony::Sim* Sim = Bridge.GetSim();
		for (const colony::Entity Thing : Things)
		{
			const colony::ThingView* View = Snapshot.find(Thing);
			if (!View)
			{
				continue;
			}
			if (View->category == colony::ThingCategory::Pawn && !View->dead && Sim && Sim->colonistOf(View->id) && View->faction == 1)
			{
				Out.bColonist = true;
			}
			if (View->category != colony::ThingCategory::Building)
			{
				continue;
			}
			if (View->stage != colony::ConstructionStage::Built)
			{
				++Out.Plans;
			}
			else
			{
				++Out.Built;
				Out.Marked += View->markedForDeconstruct ? 1 : 0;
				Out.Toppled += View->toppled ? 1 : 0;
				Out.UprightOn += View->toppled && View->uprightMarked ? 1 : 0;
				if (View->doorFirst != colony::kNoEntity && !View->unowned)
				{
					++Out.Doors;
					Out.DoorsOpen += View->doorOrder == colony::DoorOrder::StayOpen ? 1 : 0;
					Out.DoorsShut += View->doorOrder == colony::DoorOrder::StayShut ? 1 : 0;
				}
				if (View->maxHitPoints > 0 && !View->unowned)  // wreckage, ruins and the like aren't the colony's to mend
				{
					++Out.Repairable;
					Out.RepairOn += View->noRepair ? 0 : 1;
				}
			}
		}
		const colony::ThingView* Only = Things.Num() == 1 ? Snapshot.find(Things[0]) : nullptr;
		Out.bMovable = Only && Sim && Only->category == colony::ThingCategory::Building && Only->stage == colony::ConstructionStage::Built &&
			Sim->jobs().movable(Only->id);
		return Out;
	}
}

bool UOrdersSubsystem::SelectionClaimsKey(const FKey& Key) const
{
	const USimSubsystem* Bridge = GetBridge();
	const UOverseerSubsystem* Overseer = GetWorld() ? GetWorld()->GetSubsystem<UOverseerSubsystem>() : nullptr;
	if (!Bridge || !Bridge->GetSim() || !Overseer)
	{
		return false;
	}
	TArray<colony::Entity> Things;
	Overseer->GetSelectedThings(Things);
	if (Things.IsEmpty())
	{
		return false;
	}
	const FOrdSelectedCounts Counts = OrdCountSelected(*Bridge, Things);
	if (Key == EKeys::C)
	{
		return Counts.Plans > 0;
	}
	if (Key == EKeys::X)
	{
		return Counts.Built > 0;
	}
	if (Key == EKeys::R)
	{
		return Counts.bColonist;
	}
	if (Key == EKeys::Y)
	{
		// Repair is Y (sneed 2026-12-15): R and E turn a thing being moved, and Y only belongs to the selection when it
		// can be repaired (otherwise Y is the overseer's blueprint outlines).
		return Counts.Repairable > 0;
	}
	if (Key == EKeys::M)
	{
		return Counts.bMovable;
	}
	if (Key == EKeys::U)
	{
		return Counts.Toppled > 0;  // knocked over: U stands it up (otherwise U is the overseer's outlines)
	}
	if (Key == EKeys::T)
	{
		// Build copy (sneed 2026-12-07): one finished colony building.
		const colony::ThingView* Only = Things.Num() == 1 ? Bridge->GetCurrentSnapshot().find(Things[0]) : nullptr;
		return Only && Only->category == colony::ThingCategory::Building && Only->stage == colony::ConstructionStage::Built && Only->faction == 1;
	}
	return false;
}

void UOrdersSubsystem::DrawSelectedGizmos(USimSubsystem& Bridge, const TArray<colony::Entity>& Things, float Size, float Scale, int32& Count)
{
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	const FOrdSelectedCounts Counts = OrdCountSelected(Bridge, Things);
	if (Counts.Plans == 0 && Counts.Built == 0)
	{
		return;
	}
	bool bCancelKey = false;
	bool bDeconstructKey = false;
	bool bRepairKey = false;
	bool bMoveKey = false;
	bool bUprightKey = false;
	const UColonyHudSubsystem* Hud = GetWorld()->GetSubsystem<UColonyHudSubsystem>();
	if (!ImGui::GetIO().WantTextInput && !(Hud && Hud->IsGameMenuOpen()))
	{
		if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
		{
			bCancelKey = PC->WasInputKeyJustPressed(EKeys::C);
			bDeconstructKey = PC->WasInputKeyJustPressed(EKeys::X);
			bRepairKey = PC->WasInputKeyJustPressed(EKeys::Y);
			bMoveKey = PC->WasInputKeyJustPressed(EKeys::M) && !PC->IsInputKeyDown(EKeys::LeftControl) && !PC->IsInputKeyDown(EKeys::RightControl);
			bUprightKey = PC->WasInputKeyJustPressed(EKeys::U);
		}
	}
	const auto Tip = [](const FString& Text)
	{
		if (ImGui::IsItemHovered())
		{
			ImGui::BeginTooltip();
			ImGui::PushTextWrapPos(ImGui::GetFontSize() * 20.0f);
			ImGui::TextColored(ColonyHud::TextMain(), "%s", TCHAR_TO_UTF8(*Text));
			ImGui::PopTextWrapPos();
			ImGui::EndTooltip();
		}
	};
	BuildIntoBar::FGizmo Gizmo;
	if (Counts.Plans > 0)
	{
		Gizmo = BuildIntoBar::FGizmo();
		Gizmo.Id = "selcancel";
		Gizmo.Icon = HudIcons::Get(TEXT("order_cancel"), Size);
		Gizmo.Label = TEXT("Cancel");
		Gizmo.Key = TEXT("C");
		const bool bClicked = BuildIntoBar::GizmoTile(Gizmo, Size, Scale, Count);
		Tip(TEXT("Cancel (C): take the plan back; what was brought to it is put on the ground"));
		if (bClicked || bCancelKey)
		{
			CancelPlans(Bridge, Things);
		}
	}
	if (Counts.Built > 0)
	{
		const bool bAllMarked = Counts.Marked == Counts.Built;
		Gizmo = BuildIntoBar::FGizmo();
		Gizmo.Id = "seldeconstruct";
		Gizmo.Icon = HudIcons::Get(TEXT("order_deconstruct"), Size);
		Gizmo.Label = TEXT("Deconstruct");
		Gizmo.Key = TEXT("X");
		Gizmo.bOn = bAllMarked;
		const bool bClicked = BuildIntoBar::GizmoTile(Gizmo, Size, Scale, Count);
		Tip(bAllMarked ? FString(TEXT("Marked: a builder will take it down. X again takes the mark off"))
			: FString(TEXT("Deconstruct (X): have a builder take it down; half the materials come back")));
		if (bClicked || bDeconstructKey)
		{
			ToggleDeconstruct(Bridge, Things);
		}
	}
	if (Counts.Repairable > 0)
	{
		const bool bAllOn = Counts.RepairOn == Counts.Repairable;
		Gizmo = BuildIntoBar::FGizmo();
		Gizmo.Id = "selrepair";
		Gizmo.Icon = HudIcons::Get(TEXT("order_repair"), Size);
		Gizmo.Label = TEXT("Repair");
		Gizmo.Key = TEXT("R");
		Gizmo.bOn = bAllOn;
		Gizmo.Badge = bAllOn ? BuildIntoBar::EBadge::Tick : BuildIntoBar::EBadge::Cross;
		const bool bClicked = BuildIntoBar::GizmoTile(Gizmo, Size, Scale, Count);
		Tip(bAllOn ? FString(TEXT("Repair on (Y): a builder mends it whenever it is damaged. Y turns it off"))
			: FString(TEXT("Repair off (Y): left damaged. Y has builders mend it again")));
		if (bClicked || bRepairKey)
		{
			ToggleRepair(Bridge, Things);
		}
	}
	if (Counts.Toppled > 0)
	{
		// Knocked over (docs/design/solids.md): stand it up again where it was (Move puts it somewhere else instead).
		const bool bAllMarked = Counts.UprightOn == Counts.Toppled;
		Gizmo = BuildIntoBar::FGizmo();
		Gizmo.Id = "selupright";
		Gizmo.Icon = HudIcons::Get(TEXT("order_upright"), Size);
		Gizmo.Label = TEXT("Set upright");
		Gizmo.Key = TEXT("U");
		Gizmo.bOn = bAllMarked;
		const bool bClicked = BuildIntoBar::GizmoTile(Gizmo, Size, Scale, Count);
		Tip(bAllMarked ? FString(TEXT("A builder will stand it up where it was. U again leaves it lying"))
			: FString(TEXT("Set upright (U): it was knocked over and doesn't work lying down; a builder stands it up where it was")));
		if (bClicked || bUprightKey)
		{
			ToggleUpright(Bridge, Things);
		}
	}
	if (Counts.Doors > 0)
	{
		// A door, all of a wide one together (docs/design/doors.md): kept open, kept shut, or by itself again.
		const bool bAllOpen = Counts.DoorsOpen == Counts.Doors;
		Gizmo = BuildIntoBar::FGizmo();
		Gizmo.Id = "seldooropen";
		Gizmo.Icon = HudIcons::Get(TEXT("order_allow"), Size);
		Gizmo.Label = TEXT("Stay open");
		if (bAllOpen)
		{
			Gizmo.Badge = BuildIntoBar::EBadge::Tick;
		}
		const bool bOpenClicked = BuildIntoBar::GizmoTile(Gizmo, Size, Scale, Count);
		Tip(bAllOpen ? FString(TEXT("Told to stay open. Click to let it open and shut by itself again"))
			: FString(TEXT("Stay open: opens now and stays open. Left alone, it opens for whoever comes and shuts once they are through")));
		if (bOpenClicked)
		{
			OrderDoors(Bridge, Things, bAllOpen ? colony::ThingMark::DoorAuto : colony::ThingMark::DoorStayOpen);
		}
		const bool bAllShut = Counts.DoorsShut == Counts.Doors;
		Gizmo = BuildIntoBar::FGizmo();
		Gizmo.Id = "seldoorshut";
		Gizmo.Icon = HudIcons::Get(TEXT("order_forbid"), Size);
		Gizmo.Label = TEXT("Stay shut");
		if (bAllShut)
		{
			Gizmo.Badge = BuildIntoBar::EBadge::Tick;
		}
		const bool bShutClicked = BuildIntoBar::GizmoTile(Gizmo, Size, Scale, Count);
		Tip(bAllShut ? FString(TEXT("Told to stay shut. Click to let it open and shut by itself again"))
			: FString(TEXT("Stay shut: shuts as soon as nobody and nothing is in it, and nobody gets through until you say so")));
		if (bShutClicked)
		{
			OrderDoors(Bridge, Things, bAllShut ? colony::ThingMark::DoorAuto : colony::ThingMark::DoorStayShut);
		}
	}
	const colony::ThingView* Only = Things.Num() == 1 ? Snapshot.find(Things[0]) : nullptr;
	if (const colony::ThingView* Nest = OrdNestOf(Bridge, Only))
	{
		Gizmo = BuildIntoBar::FGizmo();
		Gizmo.Id = "selnest";
		Gizmo.Icon = HudIcons::Get(TEXT("order_hunt"), Size);
		Gizmo.Label = TEXT("Destroy nest");
		Gizmo.bOn = Nest->nestMarked;
		const bool bClicked = BuildIntoBar::GizmoTile(Gizmo, Size, Scale, Count);
		Tip(OrdNestTip(*Nest));
		if (bClicked)
		{
			ToggleNestOrder(*Nest);
		}
	}
	if (const colony::GlassHouse* House = OrdGlassHouseOf(Bridge, Only))
	{
		// A glass house's roof shape (docs/design/glass-houses.md): each click turns it to the next, gable, arch, dome.
		FString Next;
		const colony::ThingMark Mark = OrdNextGlassRoof(House->style, Next);
		Gizmo = BuildIntoBar::FGizmo();
		Gizmo.Id = "selglassroof";
		Gizmo.Icon = HudIcons::Get(TEXT("order_roof_area"), Size);
		Gizmo.Label = TEXT("Roof shape");
		const bool bClicked = BuildIntoBar::GizmoTile(Gizmo, Size, Scale, Count);
		Tip(FString::Printf(TEXT("Roof shape: %s now. Click for a %s roof (the glass and frame are rebuilt in place)"),
			UTF8_TO_TCHAR(colony::glassRoofStyleName(House->style)), *Next));
		if (bClicked)
		{
			Submit(colony::ThingMarkCommand{Only->id, Mark, true});
			FlushIfPaused();
		}
	}
	if (Only && Counts.bMovable)
	{
		Gizmo = BuildIntoBar::FGizmo();
		Gizmo.Id = "selmove";
		Gizmo.Icon = HudIcons::Get(TEXT("order_move"), Size);
		Gizmo.Label = TEXT("Move");
		Gizmo.Key = TEXT("M");
		Gizmo.bOn = Only->moving;
		const bool bClicked = BuildIntoBar::GizmoTile(Gizmo, Size, Scale, Count);
		Tip(Only->moving ? FString(TEXT("A builder will move it. M again calls it off"))
			: FString(TEXT("Move (M): pick a new place for it; a builder takes it up and puts it down there")));
		if (bClicked || bMoveKey)
		{
			if (Only->moving)
			{
				Submit(colony::MoveBuildingCommand{Only->id, Only->moveTo, Only->moveRot, true});
				Say(TEXT("Move cancelled"));
				FlushIfPaused();
			}
			else
			{
				StartMove(Bridge, Only->id);
			}
		}
	}
}

void UOrdersSubsystem::DrawSelectedOrders(USimSubsystem& Bridge, const TArray<colony::Entity>& Things, float Scale)
{
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	const FOrdSelectedCounts Counts = OrdCountSelected(Bridge, Things);
	const int32 Plans = Counts.Plans;
	const int32 Built = Counts.Built;
	const int32 Marked = Counts.Marked;
	const int32 Repairable = Counts.Repairable;
	const int32 RepairOn = Counts.RepairOn;
	if (Plans == 0 && Built == 0)
	{
		return;
	}
	// The hotkeys work whenever nothing is typed, the Build menu open or a tool in hand too: a selected thing's order keys
	// win over the menu's tile letters and the ghost's turn (sneed 2026-12-05; DrawBuildMenu and HandleRotateOrDraftKey skip
	// a key SelectionClaimsKey gives the selection).
	bool bCancelKey = false;
	bool bDeconstructKey = false;
	bool bRepairKey = false;
	bool bMoveKey = false;
	bool bUprightKey = false;
	const UColonyHudSubsystem* Hud = GetWorld()->GetSubsystem<UColonyHudSubsystem>();
	if (!ImGui::GetIO().WantTextInput && !(Hud && Hud->IsGameMenuOpen()))
	{
		if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
		{
			bCancelKey = PC->WasInputKeyJustPressed(EKeys::C);
			bDeconstructKey = PC->WasInputKeyJustPressed(EKeys::X);
			bRepairKey = PC->WasInputKeyJustPressed(EKeys::Y);
			bMoveKey = PC->WasInputKeyJustPressed(EKeys::M) && !PC->IsInputKeyDown(EKeys::LeftControl) && !PC->IsInputKeyDown(EKeys::RightControl);
			bUprightKey = PC->WasInputKeyJustPressed(EKeys::U);
		}
	}
	const ImVec2 Size(0.0f, ImGui::GetFrameHeight() * 1.15f);
	bool bFirst = true;
	if (Plans > 0)
	{
		if (ColonyHud::Button(TEXT("Cancel (C)##SelCancel"), false, Size) || bCancelKey)
		{
			CancelPlans(Bridge, Things);
		}
		ColonyHud::Tip(TEXT("Take the plan back; what was brought to it is put on the ground"));
		bFirst = false;
	}
	if (Built > 0)
	{
		if (!bFirst)
		{
			ImGui::SameLine();
		}
		const bool bAllMarked = Marked == Built;
		if (ColonyHud::Button(TEXT("Deconstruct (X)##SelDeconstruct"), bAllMarked, Size) || bDeconstructKey)
		{
			ToggleDeconstruct(Bridge, Things);
		}
		ColonyHud::Tip(bAllMarked ? FString(TEXT("Marked: a builder will take it down. X again takes the mark off"))
			: FString(TEXT("Have a builder take it down; half the materials come back")));
	}
	if (Repairable > 0)
	{
		ImGui::SameLine();
		const bool bAllOn = RepairOn == Repairable;
		// "Auto repair" with its icon, lit while on (sneed 2026-12-07); on by itself for everything the colony builds.
		if (HudIcons::Button(HudIcons::Get(TEXT("order_auto_repair"), ImGui::GetFrameHeight()), TEXT("Auto repair (Y)##SelRepair"), bAllOn, Size) || bRepairKey)
		{
			ToggleRepair(Bridge, Things);
		}
		ColonyHud::Tip(bAllOn ? FString(TEXT("Auto repair on: a builder mends it whenever it is damaged (on for everything you build). R turns it off"))
			: FString(TEXT("Auto repair off: left damaged. R has builders mend it again")));
	}
	if (Counts.Toppled > 0)
	{
		ImGui::SameLine();
		const bool bAllMarked = Counts.UprightOn == Counts.Toppled;
		if (ColonyHud::Button(TEXT("Set upright (U)##SelUpright"), bAllMarked, Size) || bUprightKey)
		{
			ToggleUpright(Bridge, Things);
		}
		ColonyHud::Tip(bAllMarked ? FString(TEXT("A builder will stand it up where it was. U again leaves it lying"))
			: FString(TEXT("Knocked over: it doesn't work lying down. A builder stands it up where it was")));
	}
	if (Counts.Doors > 0)
	{
		const bool bAllOpen = Counts.DoorsOpen == Counts.Doors;
		const bool bAllShut = Counts.DoorsShut == Counts.Doors;
		ImGui::SameLine();
		if (ColonyHud::Button(TEXT("Stay open##SelDoorOpen"), bAllOpen, Size))
		{
			OrderDoors(Bridge, Things, bAllOpen ? colony::ThingMark::DoorAuto : colony::ThingMark::DoorStayOpen);
		}
		ColonyHud::Tip(TEXT("Opens now and stays open; again lets it open and shut by itself"));
		ImGui::SameLine();
		if (ColonyHud::Button(TEXT("Stay shut##SelDoorShut"), bAllShut, Size))
		{
			OrderDoors(Bridge, Things, bAllShut ? colony::ThingMark::DoorAuto : colony::ThingMark::DoorStayShut);
		}
		ColonyHud::Tip(TEXT("Shuts once nobody is in it and lets nobody through; again lets it open and shut by itself"));
	}
	// Move: one building at a time, one that can be taken up (furniture, benches, machines; not walls or doors).
	const colony::ThingView* Only = Things.Num() == 1 ? Snapshot.find(Things[0]) : nullptr;
	if (const colony::ThingView* Nest = OrdNestOf(Bridge, Only))
	{
		ImGui::SameLine();
		if (ColonyHud::Button(TEXT("Destroy nest##SelNest"), Nest->nestMarked, Size))
		{
			ToggleNestOrder(*Nest);
		}
		ColonyHud::Tip(OrdNestTip(*Nest));
	}
	if (const colony::GlassHouse* House = OrdGlassHouseOf(Bridge, Only))
	{
		ImGui::SameLine();
		FString Next;
		const colony::ThingMark Mark = OrdNextGlassRoof(House->style, Next);
		if (ColonyHud::Button(TEXT("Roof shape##SelGlassRoof"), false, Size))
		{
			Submit(colony::ThingMarkCommand{Only->id, Mark, true});
			FlushIfPaused();
		}
		ColonyHud::Tip(FString::Printf(TEXT("Glass house roof: %s now. Click for a %s roof"), UTF8_TO_TCHAR(colony::glassRoofStyleName(House->style)), *Next));
	}
	if (Only && Counts.bMovable)
	{
		ImGui::SameLine();
		if (ColonyHud::Button(TEXT("Move (M)##SelMove"), Only->moving, Size) || bMoveKey)
		{
			if (Only->moving)
			{
				Submit(colony::MoveBuildingCommand{Only->id, Only->moveTo, Only->moveRot, true});
				Say(TEXT("Move cancelled"));
				FlushIfPaused();
			}
			else
			{
				StartMove(Bridge, Only->id);
			}
		}
		ColonyHud::Tip(Only->moving ? FString(TEXT("A builder will move it. M again calls it off"))
			: FString(TEXT("Pick a new place for it; a builder takes it up and puts it down there")));
	}
}

// ---- Fighting ----------------------------------------------------------------------------------

const colony::ThingView* UOrdersSubsystem::SelectedColonist(const USimSubsystem& Bridge) const
{
	TArray<const colony::ThingView*> All;
	SelectedColonists(Bridge, All);
	return All.IsEmpty() ? nullptr : All[0];
}

void UOrdersSubsystem::SelectedColonists(const USimSubsystem& Bridge, TArray<const colony::ThingView*>& Out) const
{
	// Every colonist in the selection (a drag box can hold several, docs/design/ui-layout.md "Selecting").
	Out.Reset();
	const UOverseerSubsystem* Overseer = GetWorld() ? GetWorld()->GetSubsystem<UOverseerSubsystem>() : nullptr;
	if (!Overseer || !Bridge.GetSim())
	{
		return;
	}
	TArray<colony::Entity> Things;
	Overseer->GetSelectedThings(Things);
	for (const colony::Entity Thing : Things)
	{
		const colony::ThingView* View = Bridge.GetCurrentSnapshot().find(Thing);
		// The colony's machines take move and attack orders like drafted colonists (docs/design/binders.md).
		if (View && View->category == colony::ThingCategory::Pawn && View->faction == 1 && !View->dead &&
			(Bridge.GetSim()->colonistOf(View->id) || PowersPanel::IsColonyMachine(*Bridge.GetSim(), View->id)))
		{
			Out.Add(View);
		}
	}
}

bool UOrdersSubsystem::SetDraft(colony::Entity Pawn, bool bDraft)
{
	USimSubsystem* Bridge = GetBridge();
	const colony::ThingView* View = Bridge ? Bridge->GetCurrentSnapshot().find(Pawn) : nullptr;
	if (!View || View->drafted == bDraft || (Bridge->GetSim() && PowersPanel::IsColonyMachine(*Bridge->GetSim(), Pawn) &&
		!PowersPanel::IsWorkerMachine(*Bridge->GetSim(), Pawn)))  // war machines are always on duty
	{
		return false;
	}
	Submit(colony::DraftCommand{Pawn, bDraft});
	return true;
}

bool UOrdersSubsystem::DraftSelected(bool bDraft)
{
	USimSubsystem* Bridge = GetBridge();
	TArray<const colony::ThingView*> Pawns;
	if (Bridge)
	{
		SelectedColonists(*Bridge, Pawns);
	}
	TArray<colony::Entity> Ids;
	for (const colony::ThingView* View : Pawns)
	{
		if (!bDraft || !View->downed)
		{
			Ids.Add(View->id);
		}
	}
	bool bAny = false;
	for (const colony::Entity Id : Ids)
	{
		bAny = SetDraft(Id, bDraft) || bAny;
	}
	if (bAny)
	{
		FlushIfPaused();
	}
	return bAny;
}

bool UOrdersSubsystem::ToggleDraftSelected()
{
	// Several selected: any of them not drafted drafts them all, else they all stand down (RimWorld's draft button).
	USimSubsystem* Bridge = GetBridge();
	TArray<const colony::ThingView*> Pawns;
	if (Bridge)
	{
		SelectedColonists(*Bridge, Pawns);
	}
	if (Pawns.IsEmpty())
	{
		return false;
	}
	bool bAnyUndrafted = false;
	for (const colony::ThingView* View : Pawns)
	{
		bAnyUndrafted = bAnyUndrafted || (!View->drafted && !View->downed);
	}
	return DraftSelected(bAnyUndrafted);
}

int32 UOrdersSubsystem::Alarm()
{
	USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim())
	{
		return 0;
	}
	// Until the raid task (F6) brings the defence plans, the alarm calls every colonist to arms.
	TArray<colony::Entity> Colonists;
	bool bAnyUndrafted = false;
	for (const colony::ThingView& View : Bridge->GetCurrentSnapshot().things)
	{
		if (View.category == colony::ThingCategory::Pawn && View.faction == 1 && !View.dead && !View.downed && Bridge->GetSim()->colonistOf(View.id))
		{
			Colonists.Add(View.id);
			bAnyUndrafted = bAnyUndrafted || !View.drafted;
		}
	}
	int32 Changed = 0;
	for (const colony::Entity Pawn : Colonists)
	{
		Changed += SetDraft(Pawn, bAnyUndrafted) ? 1 : 0;
	}
	if (Changed > 0)
	{
		Say(bAnyUndrafted ? FString::Printf(TEXT("Alarm: %d colonists drafted"), Changed) : FString::Printf(TEXT("Stand down: %d colonists back to work"), Changed));
		FlushIfPaused();
	}
	return Changed;
}

bool UOrdersSubsystem::OrderOutingSelected(USimSubsystem& Bridge, const TArray<const colony::ThingView*>& Pawns, const FSimPick& Pick)
{
	if (Pick.Kind != ESimPickKind::Outside && Pick.Kind != ESimPickKind::Cell)
	{
		return false;
	}
	const FVector Local = (Pick.Location - Bridge.GetWorldOrigin()) / 100.0;
	int32 Sent = 0;
	int32 Next = 0;
	for (const colony::ThingView* View : Pawns)
	{
		if (Pick.Kind == ESimPickKind::Cell)
		{
			// Back onto the map: only those out there now; the others take the click as before.
			if (!View->outside && View->outing == 0)
			{
				continue;
			}
			Submit(colony::OutingCommand{View->id, static_cast<float>(Pick.Cell.x) + 0.5f, static_cast<float>(Pick.Cell.y) + 0.5f});
			++Sent;
			continue;
		}
		// Out there, side by side round the spot clicked, 1.5 m apart.
		const float Ring = Next == 0 ? 0.0f : 1.5f * FMath::CeilToFloat(Next / 6.0f);
		const float Angle = Next * 1.0472f;
		Submit(colony::OutingCommand{View->id, static_cast<float>(Local.X) + Ring * FMath::Cos(Angle), static_cast<float>(Local.Y) + Ring * FMath::Sin(Angle)});
		++Next;
		++Sent;
	}
	if (Sent == 0)
	{
		return false;
	}
	Say(Pick.Kind == ESimPickKind::Outside ? FString::Printf(TEXT("%d sent out past the edge"), Sent) : FString::Printf(TEXT("%d coming back in"), Sent));
	FlushIfPaused();
	return true;
}

bool UOrdersSubsystem::OrderMoveSelected(colony::CellPos Cell)
{
	USimSubsystem* Bridge = GetBridge();
	TArray<const colony::ThingView*> Pawns;
	if (Bridge)
	{
		SelectedColonists(*Bridge, Pawns);
	}
	TArray<colony::Entity> Drafted;
	for (const colony::ThingView* View : Pawns)
	{
		if (View->drafted)
		{
			Drafted.Add(View->id);
		}
	}
	if (Drafted.IsEmpty())
	{
		return false;
	}
	// Squad command on (OrdersSquads.cpp): the drafted ones march there as one squad in formation, however many.
	if (Bridge && IsSquadCommandOn(*Bridge))
	{
		colony::SquadCommand Command;
		Command.action = colony::SquadAction::Order;
		Command.goal = static_cast<uint8_t>(colony::SquadGoal::Move);
		Command.cell = Cell;
		Command.formation = static_cast<uint8_t>(SquadFormation);
		for (const colony::Entity Pawn : Drafted)
		{
			Command.pawns.push_back(Pawn);
		}
		Submit(Command);
		FlushIfPaused();
		return true;
	}
	// Several go to cells side by side round the one clicked (the first on it), so they don't all stand in one spot.
	static const int32 OrdSpread[][2] = {{0, 0}, {1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, -1}, {1, -1}, {-1, 1}, {2, 0}, {-2, 0}, {0, 2}, {0, -2},
		{2, 1}, {-2, -1}, {1, 2}, {-1, -2}, {2, -1}, {-2, 1}, {1, -2}, {-1, 2}, {2, 2}, {-2, -2}, {2, -2}, {-2, 2}};
	const colony::Map* Map = Bridge->GetSim() ? &Bridge->GetSim()->map() : nullptr;
	int32 Next = 0;
	for (const colony::Entity Pawn : Drafted)
	{
		colony::CellPos Target = Cell;
		while (Next < static_cast<int32>(UE_ARRAY_COUNT(OrdSpread)))
		{
			const colony::CellPos Try{Cell.x + OrdSpread[Next][0], Cell.y + OrdSpread[Next][1], Cell.level};
			++Next;
			if (!Map || (Map->inBounds(Try) && Map->walkable(Try)))
			{
				Target = Try;
				break;
			}
		}
		Submit(colony::MoveOrderCommand{Pawn, Target});
	}
	FlushIfPaused();
	return true;
}

bool UOrdersSubsystem::OrderAttackSelected(colony::Entity Target)
{
	USimSubsystem* Bridge = GetBridge();
	TArray<const colony::ThingView*> Pawns;
	if (Bridge)
	{
		SelectedColonists(*Bridge, Pawns);
	}
	TArray<colony::Entity> Drafted;
	for (const colony::ThingView* View : Pawns)
	{
		if (View->drafted)
		{
			Drafted.Add(View->id);
		}
	}
	for (const colony::Entity Pawn : Drafted)
	{
		Submit(colony::AttackOrderCommand{Pawn, Target});
	}
	if (Drafted.IsEmpty())
	{
		return false;
	}
	FlushIfPaused();
	return true;
}

bool UOrdersSubsystem::OpenDraftMenu(USimSubsystem& Bridge, const colony::ThingView& Target, const FVector2D& Screen)
{
	const colony::Sim* Sim = Bridge.GetSim();
	if (!Sim || Target.dead)
	{
		return false;
	}
	FString Name = UTF8_TO_TCHAR(Sim->defs().get(Target.def).label().c_str());
	if (const colony::Colonist* Colonist = Sim->colonistOf(Target.id))
	{
		Name = UTF8_TO_TCHAR(Colonist->firstName.c_str());
	}
	DraftMenu.Reset();
	const auto Add = [&](const FString& Label, int32 Kind)
	{
		FDraftMenuOption Option;
		Option.Label = Label;
		Option.Kind = Kind;
		Option.Target = Target.id;
		DraftMenu.Add(Option);
	};
	if (Target.category == colony::ThingCategory::Pawn)
	{
		const bool bOurs = Target.faction == 1;
		const bool bPerson = Sim->colonistOf(Target.id) != nullptr || Sim->looksOf(Target.id) != nullptr;
		// Animals are never taken prisoner (sneed 2026-12-10: "remove the ability to capture animals, you can't anyway").
		const bool bAnimal = Target.lifeStage >= 0;
		// One who came to help is never attacked by a stray click: the menu asks.
		if (!bOurs && !Target.ally && !Target.downed && !Target.prisoner && !Target.visitor)
		{
			return OrderAttackSelected(Target.id);  // an enemy on its feet: attacked at once, as before
		}
		if (Target.downed)
		{
			Add(FString::Printf(TEXT("Rescue %s"), *Name), 1 + static_cast<int32>(colony::DraftOrder::Rescue));
			if ((!bOurs || bPerson) && !Target.ally && !bAnimal)
			{
				Add(FString::Printf(TEXT("Capture %s"), *Name), 1 + static_cast<int32>(colony::DraftOrder::Capture));
			}
		}
		if (Target.downed || Target.lowestPart < 0.999f)
		{
			Add(FString::Printf(TEXT("Tend %s's wounds"), *Name), 1 + static_cast<int32>(colony::DraftOrder::Tend));
		}
		if (!Target.downed && bPerson && !Target.ally && !Target.prisoner)
		{
			Add(FString::Printf(TEXT("Arrest %s"), *Name), 1 + static_cast<int32>(colony::DraftOrder::Arrest));
		}
		Add(Target.ally ? FString::Printf(TEXT("Attack %s (they came to help you)"), *Name) : FString::Printf(TEXT("Attack %s"), *Name), 0);
	}
	else if (Target.category == colony::ThingCategory::Building && Target.maxHitPoints > 0)
	{
		Add(FString::Printf(TEXT("Attack %s"), *Name), 0);
	}
	if (DraftMenu.IsEmpty())
	{
		return false;
	}
	(void)Screen;
	bDraftMenuForDrafted = true;
	bDraftMenuFresh = true;
	bDraftMenuArmed = false;
	return true;
}

void UOrdersSubsystem::DrawDraftMenu(USimSubsystem& Bridge)
{
	if (DraftMenu.IsEmpty())
	{
		return;
	}
	// It stays until dismissed (sneed 2026-12-06): a right click elsewhere (which opens the next menu), Escape, a left click off
	// it, or once none of the colonists it is for is selected (the draft ended, another thing was picked). The target moving
	// doesn't close it.
	{
		TArray<const colony::ThingView*> Pawns;
		SelectedColonists(Bridge, Pawns);
		const bool bStillFor = Pawns.ContainsByPredicate([this](const colony::ThingView* View)
			{ return View && !View->dead && View->drafted == bDraftMenuForDrafted; });
		if (!bStillFor)
		{
			DraftMenu.Reset();
			return;
		}
	}
	if (bDraftMenuFresh)
	{
		const ImVec2 Mouse = ImGui::GetMousePos();  // where it was right clicked, in the UI's own units
		DraftMenuAt = FVector2D(Mouse.x, Mouse.y);
	}
	ImGui::SetNextWindowPos(ImVec2(static_cast<float>(DraftMenuAt.X) + 8.0f, static_cast<float>(DraftMenuAt.Y) + 8.0f), ImGuiCond_Always);
	bool bOpen = true;
	if (ImGui::Begin("##DraftMenu", &bOpen, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize |
		ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse))
	{
		const bool bHovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
		TOptional<FDraftMenuOption> Chosen;
		for (int32 Index = 0; Index < DraftMenu.Num(); ++Index)
		{
			if (ImGui::Selectable(TCHAR_TO_UTF8(*FString::Printf(TEXT("%s##DraftOpt%d"), *DraftMenu[Index].Label, Index)), false,
				DraftMenu[Index].bEnabled ? ImGuiSelectableFlags_None : ImGuiSelectableFlags_Disabled))
			{
				Chosen = DraftMenu[Index];
			}
		}
		// A new click anywhere else closes it; the click that opened it reaches ImGui a frame late, so clicks count only once
		// both buttons have been seen up since it opened.
		const bool bClickedAway = bDraftMenuArmed && !bHovered && (ImGui::IsMouseClicked(ImGuiMouseButton_Left) || ImGui::IsMouseClicked(ImGuiMouseButton_Right));
		if (!bDraftMenuFresh && !ImGui::IsMouseDown(ImGuiMouseButton_Left) && !ImGui::IsMouseDown(ImGuiMouseButton_Right))
		{
			bDraftMenuArmed = true;
		}
		bDraftMenuFresh = false;
		ImGui::End();
		if (Chosen.IsSet())
		{
			DraftMenu.Reset();
			if (Chosen->Kind == DraftMenuKindWork)
			{
				TArray<const colony::ThingView*> Pawns;
				SelectedColonists(Bridge, Pawns);
				for (const colony::ThingView* View : Pawns)
				{
					if (View && !View->drafted && !View->dead)
					{
						Submit(colony::PrioritizeWorkCommand{View->id, Chosen->Cell, std::string(TCHAR_TO_UTF8(*Chosen->Task))});
					}
				}
				FlushIfPaused();
			}
			else if (Chosen->Kind == DraftMenuKindOversee)
			{
				TArray<const colony::ThingView*> Pawns;
				SelectedColonists(Bridge, Pawns);
				for (const colony::ThingView* View : Pawns)
				{
					if (View && !View->drafted && !View->dead && !View->slave && View->id != Chosen->Target)
					{
						Submit(colony::SlaveCommand{View->id, Chosen->Target});
						break;  // the one the menu was for
					}
				}
				FlushIfPaused();
			}
			else if (Chosen->Kind == DraftMenuKindConcubine || Chosen->Kind == DraftMenuKindEndConcubine)
			{
				TArray<const colony::ThingView*> Pawns;
				SelectedColonists(Bridge, Pawns);
				for (const colony::ThingView* View : Pawns)
				{
					if (View && !View->drafted && !View->dead && View->id != Chosen->Target)
					{
						Submit(colony::SuggestConcubineCommand{View->id, Chosen->Target, Chosen->Kind == DraftMenuKindEndConcubine});
						break;  // the one the menu was for
					}
				}
				FlushIfPaused();
			}
			else if (Chosen->Kind == 0)
			{
				OrderAttackSelected(Chosen->Target);
			}
			else
			{
				TArray<const colony::ThingView*> Pawns;
				SelectedColonists(Bridge, Pawns);
				for (const colony::ThingView* View : Pawns)
				{
					if (View->drafted && View->id != Chosen->Target)
					{
						// One pawn does the job (the first drafted one); the rest hold where they are.
						Submit(colony::DraftOrderCommand{View->id, Chosen->Target, static_cast<colony::DraftOrder>(Chosen->Kind - 1)});
						break;
					}
				}
				FlushIfPaused();
			}
			return;
		}
		if (bClickedAway || ImGui::IsKeyPressed(ImGuiKey_Escape))
		{
			DraftMenu.Reset();
		}
	}
	else
	{
		ImGui::End();
	}
	if (!bOpen)
	{
		DraftMenu.Reset();
	}
}

void UOrdersSubsystem::DrawAlarmButton(USimSubsystem& Bridge)
{
	// The alarm as a plain button beside the day (sneed 2026-11-25: "Draft", not a red ALARM box): drafts every colonist,
	// or, once all are drafted, reads Stand down and sends them back to work.
	const colony::Sim* Sim = Bridge.GetSim();
	if (!Sim)
	{
		return;
	}
	bool bAnyColonist = false;
	bool bAnyUndrafted = false;
	for (const colony::ThingView& View : Bridge.GetCurrentSnapshot().things)
	{
		if (View.category == colony::ThingCategory::Pawn && View.faction == 1 && !View.dead && !View.downed && Sim->colonistOf(View.id))
		{
			bAnyColonist = true;
			bAnyUndrafted = bAnyUndrafted || !View.drafted;
		}
	}
	if (ColonyHud::Button(bAnyUndrafted ? TEXT("Draft##alarm") : TEXT("Stand down##alarm"), !bAnyUndrafted && bAnyColonist) && bAnyColonist)
	{
		Alarm();
	}
	ColonyHud::Tip(bAnyUndrafted ? TEXT("Draft every colonist") : TEXT("Send every colonist back to work"));
	DrawSquadToggle(Bridge);
}

void UOrdersSubsystem::DrawDraftControls(const colony::ThingView& Seen)
{
	// A copy: a button here steps the sim at once while the game is paused, and that rewrites the snapshot Seen is in.
	const colony::ThingView View = Seen;
	if (View.category != colony::ThingCategory::Pawn || View.faction != 1 || View.dead)
	{
		return;
	}
	if (View.drafted)
	{
		if (HudIcons::Button(HudIcons::Get(TEXT("pawn_undraft"), ImGui::GetFrameHeight()), TEXT("Stand down (R)"), false, ImVec2(0.0f, 0.0f)))
		{
			DraftSelected(false);
		}
		ImGui::TextUnformatted("Right click: move, attack, or a person for more");
	}
	else if (!View.downed && HudIcons::Button(HudIcons::Get(TEXT("pawn_draft"), ImGui::GetFrameHeight()), TEXT("Draft (R)"), false, ImVec2(0.0f, 0.0f)))
	{
		DraftSelected(true);
	}
	DrawHostileResponse(View);
	DrawConcubineRole(View);
}

void UOrdersSubsystem::DrawConcubineRole(const colony::ThingView& View)
{
	const USimSubsystem* Bridge = GetBridge();
	const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
	const colony::Colonist* Person = Sim ? Sim->colonistOf(View.id) : nullptr;
	if (!Person || !Person->female || !Sim->attendants().rules().present || !Sim->social().freeAdult(View.id))
	{
		return;
	}
	const bool bHas = Sim->attendants().hasRole(View.id);
	const std::string Why = bHas ? std::string() : Sim->attendants().offerReason(View.id);
	ImGui::BeginDisabled(!Why.empty());
	const bool bPressed = ColonyHud::Button(bHas ? TEXT("Give up concubine role##ConcubineRole") : TEXT("Offer concubine role##ConcubineRole"), bHas, ImVec2(0.0f, 0.0f));
	ImGui::EndDisabled();
	if (!Why.empty())
	{
		ColonyHud::Tip(UTF8_TO_TCHAR(Why.c_str()));
	}
	else
	{
		ColonyHud::Tip(bHas ? TEXT("She goes back to her other work. Nobody minds.")
			: TEXT("Look after people: company, massages, music, drinks. She decides whether to take it; Social skill makes her better at it"));
	}
	if (bPressed && Why.empty())
	{
		Submit(colony::ConcubineRoleCommand{View.id, !bHas});
		FlushIfPaused();
	}
}

void UOrdersSubsystem::DrawHostileResponse(const colony::ThingView& View)
{
	// What the colonist does when it spots enemies while not drafted (sneed 2026-12-05, RimWorld's hostility response):
	// Attack fights until the threat is gone and goes back to work, Flee runs for shelter, Ignore works on. A small button
	// that opens the three choices; the choice goes to every selected colonist.
	const bool bFlee = View.fightResponse == colony::FightResponse::Flee || View.fightResponse == colony::FightResponse::FleeOnSight;
	const TCHAR* Current = View.fightResponse == colony::FightResponse::Ignore ? TEXT("Ignore") : (bFlee ? TEXT("Flee") : TEXT("Attack"));
	if (ColonyHud::Button(*FString::Printf(TEXT("Hostiles: %s##HostileResponse"), Current), false, ImVec2(0.0f, 0.0f)))
	{
		ImGui::OpenPopup("##HostileResponsePopup");
	}
	ColonyHud::Tip(TEXT("How this colonist reacts to enemies when not drafted"));
	if (ImGui::BeginPopup("##HostileResponsePopup"))
	{
		struct FChoice
		{
			const char* Label;
			const char* Tip;
			colony::FightResponse Response;
		};
		static const FChoice Choices[] = {
			{"Ignore", "Keeps working whatever happens", colony::FightResponse::Ignore},
			{"Attack", "Fights enemies it spots until they are gone, then goes back to work", colony::FightResponse::Attack},
			{"Flee", "Runs for shelter when it spots enemies", colony::FightResponse::FleeOnSight},
		};
		for (const FChoice& Choice : Choices)
		{
			if (ImGui::Selectable(Choice.Label, FCStringAnsi::Strcmp(Choice.Label, TCHAR_TO_UTF8(Current)) == 0))
			{
				if (USimSubsystem* Bridge = GetBridge())
				{
					TArray<const colony::ThingView*> Pawns;
					SelectedColonists(*Bridge, Pawns);
					for (const colony::ThingView* Pawn : Pawns)
					{
						Submit(colony::SetFightResponseCommand{Pawn->id, Choice.Response});
					}
					FlushIfPaused();
				}
			}
			if (ImGui::IsItemHovered())
			{
				ImGui::SetTooltip("%s", Choice.Tip);
			}
		}
		ImGui::EndPopup();
	}
}

// ---- The overlay -------------------------------------------------------------------------------

void UOrdersSubsystem::EnsureOverlayActor()
{
	if (OverlayActor)
	{
		return;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	OverlayActor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	USceneComponent* Root = NewObject<USceneComponent>(OverlayActor, TEXT("OrdersRoot"));
	OverlayActor->SetRootComponent(Root);
	Root->RegisterComponent();
#if WITH_EDITOR
	OverlayActor->SetActorLabel(TEXT("Orders"));
#endif
	SolidMaterial = LoadObject<UMaterialInterface>(nullptr, OrdSolidMaterialPath);
	if (UMaterialInterface* Parent = LoadObject<UMaterialInterface>(nullptr, OrdGhostMaterialPath))
	{
		const auto Make = [this, Parent](const FLinearColor& Color) -> UMaterialInstanceDynamic*
		{
			UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Parent, this);
			Material->SetVectorParameterValue(TEXT("Color"), Color);
			Material->SetScalarParameterValue(TEXT("Opacity"), Color.A);
			return Material;
		};
		ZoneMaterial = Make(FLinearColor(OrdZoneColor.R, OrdZoneColor.G, OrdZoneColor.B, 0.30f));
		GrowZoneMaterial = Make(FLinearColor(OrdGrowColor.R, OrdGrowColor.G, OrdGrowColor.B, 0.22f));
		LandZoneMaterial = Make(FLinearColor(OrdLandColor.R, OrdLandColor.G, OrdLandColor.B, 0.05f));
		// Unselected zones: about 90% see-through in all. The tile is a thin two-sided box, so its top and bottom both
		// blend in: 5% each (sneed 2026-12-04).
		ZoneFaintMaterial = Make(FLinearColor(OrdZoneColor.R, OrdZoneColor.G, OrdZoneColor.B, 0.05f));
		GrowZoneFaintMaterial = Make(FLinearColor(OrdGrowColor.R, OrdGrowColor.G, OrdGrowColor.B, 0.05f));
		GhostGoodMaterial = Make(FLinearColor(0.15f, 0.85f, 0.25f, 0.42f));
		GhostBadMaterial = Make(FLinearColor(0.95f, 0.18f, 0.15f, 0.42f));
	}
	else
	{
		UE_LOG(LogOrders, Warning, TEXT("%s not found: stockpile cells are drawn as outlines and no building ghost is shown. Run the BuildingMaterials commandlet (assets/manifest.json)."), OrdGhostMaterialPath);
	}
}

UStaticMesh* UOrdersSubsystem::GetMarkMesh(int32 Kind, int32 TopCm)
{
	const int32 Key = Kind * OrdKeyScale + TopCm / 50;
	if (const TObjectPtr<UStaticMesh>* Found = MarkMeshes.Find(Key))
	{
		return Found->Get();
	}
	TArray<VisualMesh::FPart> Parts;
	const auto Box = [&Parts](const FVector3f& Size, const FVector3f& At, const FLinearColor& Color)
	{
		VisualMesh::FPart Part;
		Part.Shape = VisualMesh::EShape::Box;
		Part.Size = Size;
		Part.At = At;
		Part.Color = Color;
		Parts.Add(Part);
	};
	const auto Ring = [&Box](const FLinearColor& Color)
	{
		Box(FVector3f(100.0f, 12.0f, 5.0f), FVector3f(0.0f, 44.0f, 0.0f), Color);
		Box(FVector3f(100.0f, 12.0f, 5.0f), FVector3f(0.0f, -44.0f, 0.0f), Color);
		Box(FVector3f(12.0f, 76.0f, 5.0f), FVector3f(44.0f, 0.0f, 0.0f), Color);
		Box(FVector3f(12.0f, 76.0f, 5.0f), FVector3f(-44.0f, 0.0f, 0.0f), Color);
	};
	switch (Kind)
	{
		case OrdMine:
			Ring(OrdMineColor);
			Box(FVector3f(14.0f, 14.0f, static_cast<float>(TopCm)), FVector3f::ZeroVector, OrdMineColor);
			break;
		case OrdCut:
		case OrdHarvest:
		{
			// A ring on the ground, a thin post and a plate above the plant, so it shows under a tree's crown from above.
			const FLinearColor& Color = Kind == OrdCut ? OrdCutColor : OrdHarvestColor;
			Ring(Color);
			Box(FVector3f(8.0f, 8.0f, static_cast<float>(TopCm)), FVector3f::ZeroVector, Color);
			Box(FVector3f(44.0f, 44.0f, 10.0f), FVector3f(0.0f, 0.0f, static_cast<float>(TopCm)), Color);
			break;
		}
		case OrdDeconstruct:
			Ring(OrdDeconstructColor);
			Box(FVector3f(70.0f, 70.0f, 8.0f), FVector3f::ZeroVector, OrdDeconstructColor);
			break;
		case OrdZoneTile:
		case OrdZoneTileSel:
			Box(FVector3f(96.0f, 96.0f, 3.0f), FVector3f::ZeroVector, OrdZoneColor);
			break;
		case OrdGrowTile:
		case OrdGrowTileSel:
			Box(FVector3f(96.0f, 96.0f, 3.0f), FVector3f::ZeroVector, OrdGrowColor);
			break;
		case OrdGrowRing:
			Ring(OrdGrowColor);
			break;
		case OrdLandTile:
			Box(FVector3f(96.0f, 96.0f, 3.0f), FVector3f::ZeroVector, OrdLandColor);
			break;
		case OrdLandRing:
			Ring(OrdLandColor);
			break;
		case OrdAreaRing:
			Ring(OrdAreaColor);
			break;
		case OrdAnimalRing:
			Ring(OrdAnimalColor);
			break;
		case OrdRoofRing:
			Ring(OrdRoofColor);
			break;
		case OrdNoRoofRing:
			Ring(OrdNoRoofColor);
			break;
		default:
			Ring(OrdZoneColor);
			break;
	}
	UStaticMesh* Mesh = VisualMesh::MakeMesh(this, SolidMaterial, Parts, VisualMesh::EPartSet::All, nullptr, false);
	if (Mesh)
	{
		KeepMeshes.Add(Mesh);
		MarkMeshes.Add(Key, Mesh);
	}
	return Mesh;
}

UInstancedStaticMeshComponent* UOrdersSubsystem::GetOverlayComponent(int32 Key, UStaticMesh* Mesh, UMaterialInterface* Material)
{
	if (const TObjectPtr<UInstancedStaticMeshComponent>* Found = OverlayComponents.Find(Key))
	{
		return Found->Get();
	}
	UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(OverlayActor);
	Component->SetStaticMesh(Mesh);
	Component->SetMobility(EComponentMobility::Movable);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetCanEverAffectNavigation(false);
	Component->SetCastShadow(false);
	Component->bAffectDistanceFieldLighting = false;
	if (Material)
	{
		Component->SetMaterial(0, Material);
	}
	// See-through zone tiles always draw under plans and the cursor's ghost (UBuildingSubsystem's sort order): sorted by
	// distance, the order swapped as the camera moved and a plan over a zone flickered (sneed 2026-12-08).
	Component->SetTranslucentSortPriority(-2);
	Component->SetupAttachment(OverlayActor->GetRootComponent());
	Component->RegisterComponent();
	OverlayComponents.Add(Key, Component);
	return Component;
}

void UOrdersSubsystem::RebuildMarks(const USimSubsystem& Bridge)
{
	const colony::Sim& Sim = *Bridge.GetSim();
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	const UBuildingSubsystem* Buildings = GetWorld()->GetSubsystem<UBuildingSubsystem>();
	TMap<int32, TArray<FTransform>> Batches;
	TMap<int32, UMaterialInterface*> Materials;
	Stats.MineMarks = Stats.CutMarks = Stats.HarvestMarks = Stats.DeconstructMarks = Stats.ZoneCells = Stats.GrowCells = Stats.LandingCells = Stats.AnimalZoneCells = 0;

	// How high a plant stands, from its def's stem and crown, cm.
	TMap<uint32, int32> PlantTop;
	const auto TopOfPlant = [&](colony::CellPos Cell) -> int32
	{
		const colony::DefId Def = Sim.plants().defAt(Cell);
		if (!Def.valid())
		{
			return 100;
		}
		if (const int32* Known = PlantTop.Find(Def.value))
		{
			return *Known;
		}
		float Top = 60.0f;
		VisualMesh::FPart Part;
		for (const char* Path : {"visual.stem", "visual.crown"})
		{
			if (VisualMesh::ReadPlantPart(Sim.defs().get(Def), Path, Part))
			{
				Top = FMath::Max(Top, Part.At.Z + Part.Size.Z);
			}
		}
		const int32 Quantised = FMath::Clamp(FMath::CeilToInt32((Top + 40.0f) / 50.0f) * 50, 100, 800);
		PlantTop.Add(Def.value, Quantised);
		return Quantised;
	};
	const auto Place = [&](int32 Kind, int32 TopCm, int32 X, int32 Y, double LiftCm, UMaterialInterface* Material)
	{
		const int32 Key = Kind * OrdKeyScale + TopCm / 50;
		const FVector Centre = Bridge.SimToWorld(static_cast<float>(X) + 0.5f, static_cast<float>(Y) + 0.5f, 0);
		Batches.FindOrAdd(Key).Add(FTransform(FRotator::ZeroRotator, FVector(Centre.X, Centre.Y, OrdCellTopCm(Bridge, X, Y) + LiftCm)));
		Materials.Add(Key, Material);
	};

	// Mine, cut, harvest, deconstruct and remove-floor marks are no longer posts in the world: flat rings drawn only while
	// that order's tool is in hand, or for the one thing or cell selected (DrawOrderRings, sneed 2026-11-24). Counted here.
	for (const colony::DesignationView& Mark : Snapshot.designations)
	{
		switch (Mark.kind)
		{
			case colony::DesignationKind::Mine: ++Stats.MineMarks; break;
			case colony::DesignationKind::CutPlant: ++Stats.CutMarks; break;
			case colony::DesignationKind::HarvestPlant: ++Stats.HarvestMarks; break;
			case colony::DesignationKind::RemoveFloor: ++Stats.DeconstructMarks; break;
			default: break;
		}
	}
	for (const colony::ThingView& View : Snapshot.things)
	{
		if (View.category == colony::ThingCategory::Building && View.stage == colony::ConstructionStage::Built && View.markedForDeconstruct)
		{
			++Stats.DeconstructMarks;
		}
	}
	(void)Buildings;
	(void)TopOfPlant;
	// Zones are nearly see-through unless selected; the selected one shows in full colour (sneed 2026-12-04).
	TSet<uint64> PickedCells;
	if (ZoneKind == EZoneKind::Stockpile || ZoneKind == EZoneKind::Growing)
	{
		TArray<colony::CellPos> Cells;
		ZoneCells(Sim, Cells);
		for (const colony::CellPos& Cell : Cells)
		{
			PickedCells.Add(OrdCellKey(Cell.x, Cell.y));
		}
	}
	UMaterialInterface* ZoneDraw = ZoneMaterial.Get();
	UMaterialInterface* ZoneFaint = ZoneFaintMaterial.Get();
	for (const colony::CellPos& Cell : Snapshot.zoneCells)
	{
		const bool bPicked = ZoneKind == EZoneKind::Stockpile && PickedCells.Contains(OrdCellKey(Cell.x, Cell.y));
		if (!ZoneDraw || !ZoneFaint)
		{
			Place(OrdZoneRing, 0, Cell.x, Cell.y, 2.0, nullptr);
		}
		else
		{
			Place(bPicked ? OrdZoneTileSel : OrdZoneTile, 0, Cell.x, Cell.y, 2.0, bPicked ? ZoneDraw : ZoneFaint);
		}
		++Stats.ZoneCells;
	}
	// Growing zones: a faint green tile under the crop, so a freshly drawn field shows before anything is sown.
	UMaterialInterface* GrowDraw = GrowZoneMaterial.Get();
	UMaterialInterface* GrowFaint = GrowZoneFaintMaterial.Get();
	for (const colony::CellPos& Cell : Snapshot.growingZoneCells)
	{
		const bool bPicked = ZoneKind == EZoneKind::Growing && PickedCells.Contains(OrdCellKey(Cell.x, Cell.y));
		if (!GrowDraw || !GrowFaint)
		{
			Place(OrdGrowRing, 0, Cell.x, Cell.y, 1.0, nullptr);
		}
		else
		{
			Place(bPicked ? OrdGrowTileSel : OrdGrowTile, 0, Cell.x, Cell.y, 1.0, bPicked ? GrowDraw : GrowFaint);
		}
		++Stats.GrowCells;
	}
	// The landing zone: a faint amber tile, a little above the others so it shows over a stockpile or field.
	UMaterialInterface* LandDraw = LandZoneMaterial.Get();
	for (const colony::CellPos& Cell : Snapshot.landingZone)
	{
		Place(LandDraw ? OrdLandTile : OrdLandRing, 0, Cell.x, Cell.y, 4.0, LandDraw);
		++Stats.LandingCells;
	}
	// Animal zones and pens (docs/design/husbandry.md): a tan ring on each cell, so a painted pen shows where its fence goes.
	for (const colony::CellPos& Cell : Snapshot.animalZoneCells)
	{
		Place(OrdAnimalRing, 0, Cell.x, Cell.y, 3.0, nullptr);
		++Stats.AnimalZoneCells;
	}

	// The roof areas while a roof tool is in hand (docs/design/roofs.md "Roof areas"): blue rings where a roof goes up,
	// red where it stays open. Upper levels' marks sit on their floors.
	if (OrdIsRoofTool(Tool))
	{
		for (const colony::CellPos& Cell : Snapshot.roofAreaBuild)
		{
			Place(OrdRoofRing, 0, Cell.x, Cell.y, 6.0 + 300.0 * Cell.level, nullptr);
		}
		for (const colony::CellPos& Cell : Snapshot.roofAreaRemove)
		{
			Place(OrdNoRoofRing, 0, Cell.x, Cell.y, 6.0 + 300.0 * Cell.level, nullptr);
		}
	}

	// The allowed area being painted (docs/design/areas.md): a blue ring on each of its cells while an area tool is in hand.
	if (AreaToolArea != 0 && (Tool == EOrderTool::PaintArea || Tool == EOrderTool::EraseArea))
	{
		for (const colony::AreaView& Area : Snapshot.areas)
		{
			if (Area.id != AreaToolArea)
			{
				continue;
			}
			for (uint32 Index = Area.firstCell; Index < Area.firstCell + Area.cellCount && Index < Snapshot.areaCells.size(); ++Index)
			{
				const colony::CellPos& Cell = Snapshot.areaCells[Index];
				Place(OrdAreaRing, 0, Cell.x, Cell.y, 5.0, nullptr);
			}
		}
	}

	// Earthworks waiting (docs/design/earthworks.md): an amber ring on every cell round a corner still to be dug or filled,
	// only while an earthworks tool is in hand: every plan's corners touched the cells beside it, so a new bed, wall or
	// floor came with yellow squares round it (sneed 2026-12-07).
	if (Tool == EOrderTool::LevelEarth || Tool == EOrderTool::CancelEarth)
	{
		const colony::Map& Map = Sim.map();
		TSet<int32> EarthCells;
		for (const uint32 Corner : Map.earthCorners())
		{
			const colony::CellPos K = Map.cellAt(static_cast<int>(Corner));
			for (int32 Y = K.y - 1; Y <= K.y; ++Y)
			{
				for (int32 X = K.x - 1; X <= K.x; ++X)
				{
					if (Map.inBounds(colony::CellPos{X, Y, 0}) && Sim.construction().siteAt(colony::CellPos{X, Y, 0}) == colony::kNoEntity)
					{
						EarthCells.Add(Map.index(colony::CellPos{X, Y, 0}));
					}
				}
			}
		}
		TArray<int32> Sorted = EarthCells.Array();
		Sorted.Sort();
		for (const int32 Index : Sorted)
		{
			const colony::CellPos Cell = Map.cellAt(Index);
			Place(OrdLandRing, 0, Cell.x, Cell.y, 3.0, nullptr);
		}
	}

	for (TPair<int32, TObjectPtr<UInstancedStaticMeshComponent>>& Pair : OverlayComponents)
	{
		if (Pair.Value)
		{
			Pair.Value->ClearInstances();
		}
	}
	for (TPair<int32, TArray<FTransform>>& Pair : Batches)
	{
		const int32 Kind = Pair.Key / OrdKeyScale;
		const int32 TopCm = (Pair.Key % OrdKeyScale) * 50;
		UStaticMesh* Mesh = GetMarkMesh(Kind, TopCm);
		if (!Mesh)
		{
			continue;
		}
		UMaterialInterface* Material = Materials.FindRef(Pair.Key);
		if (UInstancedStaticMeshComponent* Component = GetOverlayComponent(Pair.Key, Mesh, Material))
		{
			Component->AddInstances(Pair.Value, false, true);
		}
	}
	++Stats.OverlayRebuilds;
}

void UOrdersSubsystem::RefreshOverlay()
{
	USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim())
	{
		return;
	}
	EnsureOverlayActor();
	if (!OverlayActor)
	{
		return;
	}
	const colony::Snapshot& Snapshot = Bridge->GetCurrentSnapshot();
	const bool bShow = GOrdersMarks.GetValueOnGameThread() != 0;
	for (TPair<int32, TObjectPtr<UInstancedStaticMeshComponent>>& Pair : OverlayComponents)
	{
		if (Pair.Value)
		{
			Pair.Value->SetVisibility(bShow);
		}
	}
	const uint64 ZonePick = (static_cast<uint64>(ZoneKind) << 32) | SelectedZoneId;
	if (ZonePick != OverlayZonePick)
	{
		OverlayZonePick = ZonePick;
		OverlaySeconds = -1;  // picking a zone repaints it at once, paused too
	}
	if (OverlaySeconds != Snapshot.gameSeconds)
	{
		OverlaySeconds = Snapshot.gameSeconds;
		// A signature of everything the marks show, so they are rebuilt only when it changes.
		uint64 Signature = OrdMix(0, static_cast<uint64>(Bridge->GetSimGeneration()));
		const FVector Origin = Bridge->GetWorldOrigin();
		Signature = OrdMix(Signature, static_cast<uint64>(static_cast<int64>(Origin.X)) ^ (static_cast<uint64>(static_cast<int64>(Origin.Y)) << 20) ^ (static_cast<uint64>(static_cast<int64>(Origin.Z)) << 40));
		for (const colony::DesignationView& Mark : Snapshot.designations)
		{
			Signature = OrdMix(Signature, OrdCellKey(Mark.cell.x, Mark.cell.y) + static_cast<uint64>(Mark.kind));
		}
		for (const colony::CellPos& Cell : Snapshot.zoneCells)
		{
			Signature = OrdMix(Signature, OrdCellKey(Cell.x, Cell.y) ^ 0x5A5A5A5AULL);
		}
		for (const colony::CellPos& Cell : Snapshot.growingZoneCells)
		{
			Signature = OrdMix(Signature, OrdCellKey(Cell.x, Cell.y) ^ 0x67726F77ULL);
		}
		Signature = OrdMix(Signature, Snapshot.landingZoneChanges ^ 0x4C414E44ULL);
		Signature = OrdMix(Signature, OrdIsRoofTool(Tool) ? (Snapshot.roofAreaChanges ^ 0x524F4F46ULL) : 0ULL);
		Signature = OrdMix(Signature, ZonePick ^ 0x5049434BULL);
		for (const colony::CellPos& Cell : Snapshot.animalZoneCells)
		{
			Signature = OrdMix(Signature, OrdCellKey(Cell.x, Cell.y) ^ 0x414E494DULL);
		}
		if (AreaToolArea != 0 && (Tool == EOrderTool::PaintArea || Tool == EOrderTool::EraseArea))
		{
			Signature = OrdMix(Signature, (static_cast<uint64>(AreaToolArea) << 32) ^ 0x41524541ULL);
			for (const colony::AreaView& Area : Snapshot.areas)
			{
				Signature = OrdMix(Signature, Area.id == AreaToolArea ? static_cast<uint64>(Area.cellCount) : 0);
			}
		}
		Signature = OrdMix(Signature, Bridge->GetSim()->map().earthChanges() ^ 0x45415254ULL);
		Signature = OrdMix(Signature, static_cast<uint64>(Bridge->GetSim()->map().levelledCorners().size()));
		for (const colony::ThingView& View : Snapshot.things)
		{
			if (View.category == colony::ThingCategory::Building && View.stage == colony::ConstructionStage::Built && View.markedForDeconstruct)
			{
				Signature = OrdMix(Signature, static_cast<uint64>(static_cast<uint32>(View.id)) ^ 0xDEC0ULL);
			}
		}
		if (Signature != MarksSignature)
		{
			MarksSignature = Signature;
			RebuildMarks(*Bridge);
		}
	}
	UpdatePreview(*Bridge);
}

void UOrdersSubsystem::UpdatePreview(USimSubsystem& Bridge)
{
	UBuildingSubsystem* Buildings = GetWorld()->GetSubsystem<UBuildingSubsystem>();
	TArray<colony::CellPos> Origins;
	GetBuildOrigins(Origins);
	UStaticMesh* Mesh = Buildings && !Origins.IsEmpty() ? Buildings->GetWholeMesh(BuildDef, BuildStuff) : nullptr;
	if (!GhostGoodMaterial || !GhostBadMaterial)
	{
		Mesh = nullptr;
	}

	TArray<FTransform> Good;
	TArray<FTransform> Bad;
	uint64 Signature = 0;
	if (Mesh)
	{
		Signature = OrdMix(OrdMix(OrdMix(1, BuildDef.value), BuildStuff.value), static_cast<uint64>(BuildRot));
		for (const colony::CellPos& Origin : Origins)
		{
			FTransform Placed;
			const colony::Sim* PreviewSim = Bridge.GetSim();
			// A door turns to the wall it goes in, as the sim will place it (Construction::doorFacing, sneed 2026-11-30).
			const colony::Rot4 PlacedRot = PreviewSim ? PreviewSim->construction().doorFacing(BuildDef, Origin, BuildRot) : BuildRot;
			if (!Buildings->GetPlacedTransform(BuildDef, Origin, PlacedRot, Placed))
			{
				continue;
			}
			const bool bValid = CanPlace(BuildDef, Origin, PlacedRot);
			const bool bOverWall = bValid && PreviewSim && PreviewSim->map().inBounds(Origin) && PreviewSim->map().buildingAt(Origin) != colony::kNoEntity;
			if (bOverWall)
			{
				const colony::Map& PreviewMap = PreviewSim->map();
				// A door planned over a wall (docs/design/construction.md "Doors over walls"): the ghost is drawn a little
				// larger than the wall, so it shows over it, and along the wall as the finished door will stand.
				const auto WallAt = [&PreviewMap, &Origin](int32 DX, int32 DY)
				{
					const colony::CellPos Near{Origin.x + DX, Origin.y + DY, Origin.level};
					return PreviewMap.inBounds(Near) && PreviewMap.passage(Near) == colony::Passage::Blocked;
				};
				const bool bWallsEastWest = WallAt(-1, 0) || WallAt(1, 0);
				const bool bWallsNorthSouth = WallAt(0, -1) || WallAt(0, 1);
				if (bWallsEastWest != bWallsNorthSouth)
				{
					Placed.SetRotation(FRotator(0.0, bWallsNorthSouth ? 90.0 : 0.0, 0.0).Quaternion());
				}
				Placed.SetScale3D(FVector(1.14, 1.14, 1.03));
			}
			(bValid ? Good : Bad).Add(Placed);
			Signature = OrdMix(Signature, OrdCellKey(Origin.x, Origin.y) + (bValid ? 1 : 0) + (bOverWall ? 2 : 0) + (static_cast<uint64>(Origin.level) << 8) +
				(static_cast<uint64>(PlacedRot) << 12));
		}
	}
	if (Signature == PreviewSignature)
	{
		return;
	}
	PreviewSignature = Signature;

	const auto Fill = [this, Mesh](TObjectPtr<UInstancedStaticMeshComponent>& Component, UMaterialInterface* Material, const TArray<FTransform>& Transforms, int32& OutCount)
	{
		if (!Component && Mesh && Material)
		{
			Component = NewObject<UInstancedStaticMeshComponent>(OverlayActor);
			Component->SetMobility(EComponentMobility::Movable);
			Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Component->SetCanEverAffectNavigation(false);
			Component->SetCastShadow(false);
			Component->bAffectDistanceFieldLighting = false;
			Component->SetTranslucentSortPriority(1);  // over plans and zones (see GetOverlayComponent)
			Component->SetupAttachment(OverlayActor->GetRootComponent());
			Component->RegisterComponent();
		}
		OutCount = 0;
		if (!Component)
		{
			return;
		}
		Component->ClearInstances();
		if (Mesh && !Transforms.IsEmpty())
		{
			if (Component->GetStaticMesh() != Mesh)
			{
				Component->SetStaticMesh(Mesh);
			}
			Component->SetMaterial(0, Material);
			Component->AddInstances(Transforms, false, true);
			OutCount = Transforms.Num();
		}
	};
	Fill(GhostGood, GhostGoodMaterial, Good, Stats.GhostValid);
	Fill(GhostBad, GhostBadMaterial, Bad, Stats.GhostInvalid);
}

void UOrdersSubsystem::DrawCellRect(const colony::CellRect& Rect, const FColor& Color, float Thickness, float InsetCm) const
{
	if (const USimSubsystem* Bridge = GetBridge(); Bridge && Bridge->GetSim())
	{
		OrdDrawRect(GetWorld(), *Bridge, Rect, Color, Thickness, InsetCm);
	}
}

void UOrdersSubsystem::AddCellRect(ULineBatchComponent& Into, const colony::CellRect& Rect, const FColor& Color, float Thickness, float InsetCm) const
{
	if (const USimSubsystem* Bridge = GetBridge(); Bridge && Bridge->GetSim())
	{
		OrdDrawRect(GetWorld(), *Bridge, Rect, Color, Thickness, InsetCm, &Into);
	}
}

void UOrdersSubsystem::DrawWorkSpot(const colony::CellPos& Spot, const colony::CellRect& Bench, const FColor& Color) const
{
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim() || !Bridge->GetSim()->map().inBounds(Spot))
	{
		return;
	}
	// RimWorld's interaction spot: an inset square on the cell, and a line from its middle to the bench's edge.
	const FVector A = OrdCorner(*Bridge, Spot.x, Spot.y, Spot.level);
	const FVector B = OrdCorner(*Bridge, Spot.x + 1, Spot.y, Spot.level);
	const FVector C = OrdCorner(*Bridge, Spot.x + 1, Spot.y + 1, Spot.level);
	const FVector D = OrdCorner(*Bridge, Spot.x, Spot.y + 1, Spot.level);
	const FVector Mid = (A + B + C + D) * 0.25 + FVector(0.0, 0.0, 3.0);
	const FVector Corners[4] = {A, B, C, D};
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const FVector P0 = FMath::Lerp(Mid, Corners[Index] + FVector(0.0, 0.0, 3.0), 0.6);
		const FVector P1 = FMath::Lerp(Mid, Corners[(Index + 1) % 4] + FVector(0.0, 0.0, 3.0), 0.6);
		DrawDebugLine(GetWorld(), P0, P1, Color, false, -1.0f, SDPG_Foreground, 3.0f);
	}
	const int32 BX = FMath::Clamp(Spot.x, Bench.minX, Bench.minX + Bench.sizeX - 1);
	const int32 BY = FMath::Clamp(Spot.y, Bench.minY, Bench.minY + Bench.sizeY - 1);
	const FVector Toward = Bridge->SimToWorld(BX + 0.5f, BY + 0.5f, Spot.level);
	const FVector Edge = FMath::Lerp(Mid, FVector(Toward.X, Toward.Y, Mid.Z), 0.5);
	DrawDebugLine(GetWorld(), Mid, Edge, Color, false, -1.0f, SDPG_Foreground, 2.0f);
}

void UOrdersSubsystem::DrawDragOutline(const USimSubsystem& Bridge) const
{
	UWorld* World = GetWorld();
	if (Tool == EOrderTool::None || Tool == EOrderTool::BlueprintPaste || Tool == EOrderTool::PanelPick || !bHasHover)
	{
		return;  // the paste's ghost is UBlueprintSubsystem's, the pick's rings UDefensePanelSubsystem's
	}
	if (Tool == EOrderTool::Build)
	{
		// The footprint of each planned building: green where it can stand, red where it can't.
		TArray<colony::CellPos> Origins;
		GetBuildOrigins(Origins);
		const colony::Def& Def = Bridge.GetSim()->defs().get(BuildDef);
		for (const colony::CellPos& Origin : Origins)
		{
			const colony::CellRect Rect = colony::footprintRect(Origin, FMath::Max(1, FMath::RoundToInt32(static_cast<float>(Def.numberAt("size", 0, 1.0)))),
				FMath::Max(1, FMath::RoundToInt32(static_cast<float>(Def.numberAt("size", 1, 1.0)))), BuildRot);
			const bool bCanPlace = CanPlace(BuildDef, Origin, BuildRot);
			OrdDrawRect(World, Bridge, Rect, bCanPlace ? FColor(60, 230, 90) : FColor(240, 60, 50), 4.0f, OrdFootprintInsetCm);
			// Where a pawn will stand to work it (a bench's work spot), centred on its front and turning with it.
			if (Bridge.GetSim()->construction().hasWorkSpot(BuildDef))
			{
				DrawWorkSpot(colony::Construction::workSpotOf(Rect, BuildRot), Rect, bCanPlace ? FColor(250, 220, 90) : FColor(240, 60, 50));
			}
		}
		return;
	}
	OrdDrawRect(World, Bridge, DragRect(), OrdToolColor(Tool), bDragging ? 6.0f : 3.0f);
}

void UOrdersSubsystem::DrawDragCounts(const USimSubsystem& Bridge) const
{
	if (Tool == EOrderTool::None || !bHasHover || !bDragging || !Bridge.GetSim())
	{
		return;
	}
	APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0);
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	if (!PC || !Viewport)
	{
		return;
	}
	// What is being dragged out: the rectangle, and for buildings how many go in it and in what shape.
	colony::CellRect Rect = DragRect();
	int32 Count = Rect.sizeX * Rect.sizeY;
	bool bSides = true;
	if (Tool == EOrderTool::Build)
	{
		if (BuildShape == colony::DragShape::Single || MoveThing != colony::kNoEntity)
		{
			return;
		}
		TArray<colony::CellPos> Origins;
		GetBuildOrigins(Origins);
		if (Origins.IsEmpty())
		{
			return;
		}
		const colony::Def& Def = Bridge.GetSim()->defs().get(BuildDef);
		const int32 SizeX = FMath::Max(1, FMath::RoundToInt32(static_cast<float>(Def.numberAt("size", 0, 1.0))));
		const int32 SizeY = FMath::Max(1, FMath::RoundToInt32(static_cast<float>(Def.numberAt("size", 1, 1.0))));
		int32 MinX = MAX_int32, MinY = MAX_int32, MaxX = MIN_int32, MaxY = MIN_int32;
		for (const colony::CellPos& Origin : Origins)
		{
			const colony::CellRect Foot = colony::footprintRect(Origin, SizeX, SizeY, BuildRot);
			MinX = FMath::Min(MinX, Foot.minX);
			MinY = FMath::Min(MinY, Foot.minY);
			MaxX = FMath::Max(MaxX, Foot.minX + Foot.sizeX);
			MaxY = FMath::Max(MaxY, Foot.minY + Foot.sizeY);
		}
		Rect = colony::CellRect{MinX, MinY, MaxX - MinX, MaxY - MinY, Hover.level};
		Count = Origins.Num();
		// A line of walls shows only its count; a room's outline and a filled area show their sides too.
		bSides = BuildShape != colony::DragShape::Line;
	}
	ImDrawList* Draw = ImGui::GetBackgroundDrawList();
	const float FontSize = ImGui::GetFontSize() * 1.35f;
	const auto Label = [&](float X, float Y, int32 Number, bool bBig)
	{
		// (X, Y) in cells; the number sits on the ground there, centred, on a dark plate so it reads over grass and snow.
		FVector World = Bridge.SimToWorld(X, Y, Rect.level);
		World.Z = OrdCorner(Bridge, FMath::RoundToInt32(X), FMath::RoundToInt32(Y), Rect.level).Z;
		FVector2D P;
		if (!PC->ProjectWorldLocationToScreen(World, P, true))
		{
			return;
		}
		const FString Text = FString::FromInt(Number);
		const FTCHARToUTF8 Utf8(*Text);
		const float Size = bBig ? FontSize * 1.25f : FontSize;
		const ImVec2 TextSize = ImGui::GetFont()->CalcTextSizeA(Size, FLT_MAX, 0.0f, Utf8.Get());
		const ImVec2 At(Viewport->Pos.x + static_cast<float>(P.X) - TextSize.x * 0.5f, Viewport->Pos.y + static_cast<float>(P.Y) - TextSize.y * 0.5f);
		const float Pad = Size * 0.22f;
		Draw->AddRectFilled(ImVec2(At.x - Pad, At.y - Pad * 0.5f), ImVec2(At.x + TextSize.x + Pad, At.y + TextSize.y + Pad * 0.5f),
			IM_COL32(8, 14, 12, 190), Pad);
		Draw->AddText(ImGui::GetFont(), Size, ImVec2(At.x + 1.0f, At.y + 1.0f), IM_COL32(0, 0, 0, 220), Utf8.Get());
		Draw->AddText(ImGui::GetFont(), Size, At, IM_COL32(255, 255, 255, 255), Utf8.Get());
	};
	// SimToWorld's cell (x, y) is its corner; the middle of the rectangle and of its near sides.
	const float CX = static_cast<float>(Rect.minX) + static_cast<float>(Rect.sizeX) * 0.5f;
	const float CY = static_cast<float>(Rect.minY) + static_cast<float>(Rect.sizeY) * 0.5f;
	Label(CX, CY, Count, true);
	if (bSides && (Rect.sizeX > 1 || Rect.sizeY > 1))
	{
		Label(CX, static_cast<float>(Rect.minY) + 0.5f, Rect.sizeX, false);  // the width, on the middle of one long side
		Label(static_cast<float>(Rect.minX) + 0.5f, CY, Rect.sizeY, false);  // the depth, on the middle of the other
	}
	++DragCountFrames;
}

void UOrdersSubsystem::DrawWallCounts(const USimSubsystem& Bridge) const
{
	// sneed 2026-12-10: "when i place a door or thing on a wall etc it should show a number showing its count from the
	// corner". Over a wall (built, framed or planned) or a door: along the wall's line, the cells to its corner or end each
	// way, a number on the ground on each side.
	if (Tool != EOrderTool::Build || !bHasHover || (bDragging && BuildShape != colony::DragShape::Single) || !BuildDef.valid() || !Bridge.GetSim())
	{
		return;
	}
	const colony::DefDatabase& Defs = Bridge.GetSim()->defs();
	if (Defs.get(BuildDef).has("visual.link"))
	{
		return;  // drawing walls themselves: the drag counts say it
	}
	APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0);
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	if (!PC || !Viewport)
	{
		return;
	}
	const colony::Snapshot& Snap = Bridge.GetCurrentSnapshot();
	const int32 Level = Hover.level;
	TSet<int64> Walls;
	const auto CellKey = [](int32 X, int32 Y) { return (static_cast<int64>(X) << 32) ^ static_cast<int64>(static_cast<uint32>(Y)); };
	for (const colony::ThingView& View : Snap.things)
	{
		if (View.category != colony::ThingCategory::Building || View.level != Level || !View.def.valid())
		{
			continue;
		}
		const colony::Def& Def = Defs.get(View.def);
		if (!Def.has("visual.link") && Def.text("thingClass") != "Building_Door")
		{
			continue;
		}
		const int32 X0 = FMath::RoundToInt32(View.x - static_cast<float>(View.sizeX) * 0.5f);
		const int32 Y0 = FMath::RoundToInt32(View.y - static_cast<float>(View.sizeY) * 0.5f);
		for (int32 DY = 0; DY < FMath::Max(1, static_cast<int32>(View.sizeY)); ++DY)
		{
			for (int32 DX = 0; DX < FMath::Max(1, static_cast<int32>(View.sizeX)); ++DX)
			{
				Walls.Add(CellKey(X0 + DX, Y0 + DY));
			}
		}
	}
	const auto IsWall = [&](int32 X, int32 Y) { return Walls.Contains(CellKey(X, Y)); };
	if (!IsWall(Hover.x, Hover.y))
	{
		return;
	}
	const bool bAlongX = IsWall(Hover.x - 1, Hover.y) || IsWall(Hover.x + 1, Hover.y);
	const bool bAlongY = IsWall(Hover.x, Hover.y - 1) || IsWall(Hover.x, Hover.y + 1);
	if (bAlongX == bAlongY)
	{
		return;  // a lone post, or the hover is on a corner itself
	}
	const int32 SX = bAlongX ? 1 : 0;
	const int32 SY = bAlongX ? 0 : 1;
	// Steps from the hover to the corner (a wall cell with a wall off to the side) or to the last wall cell of the line.
	const auto Steps = [&](int32 Dir)
	{
		int32 N = 0;
		for (int32 X = Hover.x, Y = Hover.y; N < 512;)
		{
			if (!IsWall(X + SX * Dir, Y + SY * Dir))
			{
				return N;
			}
			X += SX * Dir;
			Y += SY * Dir;
			++N;
			if (IsWall(X + SY, Y + SX) || IsWall(X - SY, Y - SX))
			{
				return N;  // the corner
			}
		}
		return N;
	};
	ImDrawList* Draw = ImGui::GetBackgroundDrawList();
	const float Size = ImGui::GetFontSize() * 1.35f;
	for (const int32 Dir : {-1, 1})
	{
		const int32 N = Steps(Dir);
		if (N <= 0)
		{
			continue;
		}
		// Half way to that corner, on the ground beside the wall line.
		const float X = static_cast<float>(Hover.x) + 0.5f + static_cast<float>(SX * Dir) * (0.5f + 0.5f * static_cast<float>(N));
		const float Y = static_cast<float>(Hover.y) + 0.5f + static_cast<float>(SY * Dir) * (0.5f + 0.5f * static_cast<float>(N));
		FVector World = Bridge.SimToWorld(X, Y, Level);
		World.Z = OrdCorner(Bridge, FMath::RoundToInt32(X), FMath::RoundToInt32(Y), Level).Z + 40.0;
		FVector2D P;
		if (!PC->ProjectWorldLocationToScreen(World, P, true))
		{
			continue;
		}
		const FTCHARToUTF8 Utf8(*FString::FromInt(N));
		const ImVec2 TextSize = ImGui::GetFont()->CalcTextSizeA(Size, FLT_MAX, 0.0f, Utf8.Get());
		const ImVec2 At(Viewport->Pos.x + static_cast<float>(P.X) - TextSize.x * 0.5f, Viewport->Pos.y + static_cast<float>(P.Y) - TextSize.y * 0.5f);
		const float Pad = Size * 0.22f;
		Draw->AddRectFilled(ImVec2(At.x - Pad, At.y - Pad * 0.5f), ImVec2(At.x + TextSize.x + Pad, At.y + TextSize.y + Pad * 0.5f), IM_COL32(8, 14, 12, 190), Pad);
		Draw->AddText(ImGui::GetFont(), Size, ImVec2(At.x + 1.0f, At.y + 1.0f), IM_COL32(0, 0, 0, 220), Utf8.Get());
		Draw->AddText(ImGui::GetFont(), Size, At, IM_COL32(255, 255, 255, 255), Utf8.Get());
	}
	++WallCountFrames;
}

void UOrdersSubsystem::DrawOrderRings(const USimSubsystem& Bridge) const
{
	RIM_FRAME_PART("order marks");
	// sneed 2026-11-24: no tall marker posts. A flat ring on each marked cell (green chop, yellow harvest, orange mine,
	// red deconstruct and floors to take up), drawn over everything so it shows under a tree's crown, and only while that
	// order's tool is in hand (Cancel shows them all), or on the cell or building selected. The orders stay either way.
	if (GOrdersMarks.GetValueOnGameThread() == 0 || !Bridge.GetSim())
	{
		return;
	}
	const bool bAll = Tool == EOrderTool::Cancel;
	const bool bMine = bAll || Tool == EOrderTool::Mine;
	const bool bCut = bAll || Tool == EOrderTool::Chop;
	const bool bHarvest = bAll || Tool == EOrderTool::Harvest;
	const bool bTakeDown = bAll || Tool == EOrderTool::Deconstruct || Tool == EOrderTool::RemoveFloor;
	const UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>();
	const FSimPick Picked = Overseer ? Overseer->GetSelection() : FSimPick();
	const bool bPickedCell = Picked.Kind == ESimPickKind::Cell;
	UWorld* World = GetWorld();
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	int32 Drawn = 0;
	const auto Ring = [&](int32 X, int32 Y, double Z, const FLinearColor& Color, float RadiusCm)
	{
		const FVector Centre = Bridge.SimToWorld(static_cast<float>(X) + 0.5f, static_cast<float>(Y) + 0.5f, 0);
		DrawDebugCircle(World, FVector(Centre.X, Centre.Y, Z), RadiusCm, 20, Color.ToFColor(true), false, -1.0f, SDPG_Foreground, 1.75f, FVector(1.0, 0.0, 0.0),
			FVector(0.0, 1.0, 0.0), false);
		++Drawn;
	};
	const colony::Map& Map = Bridge.GetSim()->map();
	const int32 TopShown = ULevelsSubsystem::TopShownLevel(World);
	for (const colony::DesignationView& Mark : Snapshot.designations)
	{
		if (Drawn >= 4000)
		{
			break;
		}
		const bool bThisCell = bPickedCell && Picked.Cell.x == Mark.cell.x && Picked.Cell.y == Mark.cell.y;
		const FLinearColor* Color = nullptr;
		switch (Mark.kind)
		{
			case colony::DesignationKind::Mine: Color = (bMine || bThisCell) ? &OrdMineColor : nullptr; break;
			case colony::DesignationKind::CutPlant: Color = (bCut || bThisCell) ? &OrdCutColor : nullptr; break;
			case colony::DesignationKind::HarvestPlant: Color = (bHarvest || bThisCell) ? &OrdHarvestColor : nullptr; break;
			case colony::DesignationKind::RemoveFloor: Color = (bTakeDown || bThisCell) ? &OrdDeconstructColor : nullptr; break;
			case colony::DesignationKind::RemoveCeiling: Color = (bTakeDown || bThisCell) ? &OrdDeconstructColor : nullptr; break;
			default: break;
		}
		if (Color)
		{
			const bool bDeep = Mark.cell.level == colony::Map::kDeepLevel;
			if (bDeep != (TopShown == colony::Map::kDeepLevel))
			{
				continue;  // in the insect lair, seen when looking into it, and only then
			}
			const double Top = bDeep ? Bridge.GetWorldOrigin().Z + Map.lair().floorAt(static_cast<float>(Mark.cell.x) + 0.5f, static_cast<float>(Mark.cell.y) + 0.5f) * 100.0
									 : OrdCellTopCm(Bridge, Mark.cell.x, Mark.cell.y);
			Ring(Mark.cell.x, Mark.cell.y, Top + 8.0, *Color, 38.0f);
		}
	}
	// A building marked to be taken down has no ring of its own (sneed 2026-12-05): its selection ring turns red while it
	// is selected (UOverseerSubsystem::DrawSelectionHighlight).

	// The player's marks on things (sneed 2026-12-06), always shown in the overseer view: a small red X over a forbidden item
	// or body, a blue ring round a chunk marked to be hauled.
	const FColor ForbidColour(230, 40, 35);
	const FColor HaulColour(70, 150, 255);
	for (const colony::ThingView& View : Snapshot.things)
	{
		if (Drawn >= 4000)
		{
			break;
		}
		if (!View.forbidden && !View.haulMarked)
		{
			continue;
		}
		FVector At;
		if (!Bridge.GetBlendedLocation(View.id, At))
		{
			At = Bridge.SimToWorld(View.x, View.y, View.level);
		}
		if (View.forbidden)
		{
			const FVector Mid = At + FVector(0.0, 0.0, 45.0);
			const double Half = 9.0;
			DrawDebugLine(World, Mid + FVector(-Half, -Half, 0.0), Mid + FVector(Half, Half, 0.0), ForbidColour, false, -1.0f, SDPG_Foreground, 2.5f);
			DrawDebugLine(World, Mid + FVector(-Half, Half, 0.0), Mid + FVector(Half, -Half, 0.0), ForbidColour, false, -1.0f, SDPG_Foreground, 2.5f);
			++Drawn;
		}
		if (View.haulMarked)
		{
			DrawDebugCircle(World, At + FVector(0.0, 0.0, 6.0), 42.0f, 24, HaulColour, false, -1.0f, SDPG_Foreground, 2.0f, FVector(1.0, 0.0, 0.0),
				FVector(0.0, 1.0, 0.0), false);
			++Drawn;
		}
	}
}

void UOrdersSubsystem::DrawDraftMarkers(const USimSubsystem& Bridge) const
{
	UWorld* World = GetWorld();
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	for (const colony::ThingView& View : Snapshot.things)
	{
		if (View.category != colony::ThingCategory::Pawn || !View.drafted || View.faction != 1 || View.dead)
		{
			continue;
		}
		FVector Feet;
		if (!Bridge.GetBlendedLocation(View.id, Feet))
		{
			continue;
		}
		// No red ring round a drafted pawn (sneed 2026-12-05): its usual selection ring is enough.
		const FVector Spot = Bridge.SimToWorld(View.fightSpot.x + 0.5f, View.fightSpot.y + 0.5f, View.level);
		if (View.fighting && FVector::DistSquared2D(Spot, Feet) > 150.0 * 150.0)
		{
			DrawDebugLine(World, Feet + FVector(0.0, 0.0, 20.0), Spot + FVector(0.0, 0.0, 20.0), FColor(240, 220, 60), false, -1.0f, SDPG_Foreground, 2.0f);
		}
		FVector Target;
		if (View.fightTarget != colony::kNoEntity && Bridge.GetBlendedLocation(View.fightTarget, Target))
		{
			DrawDebugLine(World, Feet + FVector(0.0, 0.0, 120.0), Target + FVector(0.0, 0.0, 120.0), FColor(235, 50, 40), false, -1.0f, SDPG_Foreground, 2.0f);
		}
	}
}

// ---- The tick and the panels -------------------------------------------------------------------

void UOrdersSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("orders");
	Super::Tick(DeltaTime);
	USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim())
	{
		return;
	}
	if (ContentGeneration != Bridge->GetSimGeneration())
	{
		ContentGeneration = Bridge->GetSimGeneration();
		ResetForNewSim();
	}
	RefreshOverlay();
	FollowCeilingLevel(*Bridge);

	if (!IsOverseerActive())
	{
		DraftMenu.Reset();  // the drafted orders menu is the overseer's
		// Walking the colony (U10): the Build tool stays, aimed by the crosshair (UHandsOnSubsystem), and draws its outline.
		if (IsDirectBuilding())
		{
			if (Bridge->GetCurrentSnapshot().gameSeconds != StuffOptionsSeconds)
			{
				RefreshStuffOptions();
			}
			DrawDragOutline(*Bridge);
			return;
		}
		CancelTool();
		return;
	}
	if (bMouseDriven && Tool != EOrderTool::None && !bMouseOverUi)
	{
		// Slate's own cursor first: the viewport's cached mouse position only moves while the viewport gets mouse moves.
		FVector2D Mouse;
		float MouseX = 0.0f;
		float MouseY = 0.0f;
		const APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0);
		bool bHaveMouse = CursorViewportPosition(Mouse);
		if (!bHaveMouse && PC && PC->GetMousePosition(MouseX, MouseY))
		{
			Mouse = FVector2D(MouseX, MouseY);
			bHaveMouse = true;
		}
		if (bHaveMouse)
		{
			const FSimPick Pick = PickGroundAt(Mouse);
			if (Pick.Kind == ESimPickKind::Cell)
			{
				SetHoverCell(Pick.Cell);
			}
		}
	}
	if (Tool == EOrderTool::Build && Bridge->GetCurrentSnapshot().gameSeconds != StuffOptionsSeconds)
	{
		RefreshStuffOptions();
	}
	DrawDragOutline(*Bridge);
	// The build screen over the walking view (B) is for building: no drafted fight lines or order rings in the world there
	// (sneed 2026-12-10: B in the gun range drew odd lines from the player).
	const UOverseerSubsystem* LineOverseer = GetWorld()->GetSubsystem<UOverseerSubsystem>();
	const bool bOverWalking = LineOverseer && LineOverseer->IsUiOverDirectView();
	if (!bOverWalking)
	{
		DrawDraftMarkers(*Bridge);
		DrawOrderRings(*Bridge);
	}
	DrawAllZoneOutlines(*Bridge);
	DrawZoneOutline(*Bridge);
	// The gun range hides the overseer's panels (Overseer.UI 0), but its spawn menu is one of them and must show
	// (sneed 2026-12-10: "pressing B in gun range STILL DOES NOT LET ME MAKE ANYTHING": the menu opened, unseen).
	IConsoleVariable* ShowUi = IConsoleManager::Get().FindConsoleVariable(TEXT("Overseer.UI"));
	if (!ShowUi || ShowUi->GetInt() != 0 || bSpawnMenuOpen)
	{
		DrawPanels(*Bridge);
	}
	DrawDraftMenu(*Bridge);
}

void UOrdersSubsystem::DrawPanels(USimSubsystem& Bridge)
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
	const colony::Sim& Sim = *Bridge.GetSim();
	const float Scale = FMath::Clamp(Viewport->Size.y / 1080.0f, 1.0f, 2.0f);
	ColonyHud::ApplyFrameStyle(Scale);
	const float Margin = 12.0f * Scale;
	const ImGuiWindowFlags PanelFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
	// Ahead of ImGui's input processor, which is up by now (see FOrdersClickProcessor).
	if (!bClickProcessorAtFront && FSlateApplication::IsInitialized())
	{
		if (ClickProcessor.IsValid())
		{
			FSlateApplication::Get().UnregisterInputPreProcessor(ClickProcessor);
		}
		ClickProcessor = MakeShared<FOrdersClickProcessor>(this);
		FSlateApplication::Get().RegisterInputPreProcessor(ClickProcessor, 0);
		bClickProcessorAtFront = true;
	}
	// ImGui knows from the last frame whether the cursor is over one of its windows (or a popup is open). Not io.WantCaptureMouse:
	// that also stays on while ImGui thinks a mouse button is held.
	bImGuiTyping = ImGui::GetIO().WantTextInput;
	bMouseOverUi = CVarOrdersClickFirst.GetValueOnGameThread() == 0 ? ImGui::GetIO().WantCaptureMouse
		: ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup);
	if (ImGui::GetIO().WantCaptureMouse && !bMouseOverUi && !ImGui::IsAnyItemActive() && !bWarnedImGuiHeld)
	{
		bWarnedImGuiHeld = true;
		UE_LOG(LogOrders, Warning, TEXT("ImGui wants the mouse with no window under it (it thinks a button is held); world clicks with a tool go through anyway"));
	}
	ButtonRects.Reset();

	// The alarm is the date box's Draft button now (DrawAlarmButton, sneed 2026-11-25).

	// The Build menu (the bottom bar's Build tab), above the bar on the left. A message (what a drag did) shows in it, or on its
	// own above the bar while the menu is closed (building in direct mode).
	bBarShown = false;
	bBuildMenuShown = false;
	if (bSpawnMenuOpen)
	{
		DrawSpawnMenu(Bridge, Scale);
	}
	if (bBuildMenuOpen && !bSpawnMenuOpen)
	{
		DrawBuildMenu(Bridge, Scale);
	}
	else if (!Message.IsEmpty() && FPlatformTime::Seconds() < MessageUntil)
	{
		ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x * 0.5f, ColonyHud::AboveBar(Viewport, Scale)), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
		ColonyHud::HoldWidth("##OrdersMessage", Scale);
		if (ImGui::Begin("##OrdersMessage", nullptr, ColonyHud::BoxFlags() | ImGuiWindowFlags_NoInputs))
		{
			OrdText(Message);
		}
		ImGui::End();
	}
	// The picked zone's settings, above the Build menu (or the bar).
	DrawZonePanel(Bridge, Scale);
	DrawSquadPanel(Bridge, Scale);
	DrawDragCounts(Bridge);
	DrawWallCounts(Bridge);
	if (const UWireSubsystem* Wires = IsWireTool() ? GetWorld()->GetSubsystem<UWireSubsystem>() : nullptr)
	{
		Wires->DrawHint();
	}
	DrawCoolerArrows(Bridge);
}

void UOrdersSubsystem::DrawCoolerArrowsAt(const USimSubsystem& Bridge, const colony::CellPos& Cell, colony::Rot4 Rot) const
{
	const colony::CellPos Hot = colony::companionCellOf(Cell, Rot);
	const colony::CellPos Cold{2 * Cell.x - Hot.x, 2 * Cell.y - Hot.y, Cell.level};
	const FVector Dir(static_cast<double>(Cold.x - Cell.x), static_cast<double>(Cold.y - Cell.y), 0.0);
	const FVector Side(-Dir.Y, Dir.X, 0.0);
	// A flat arrow lying 25 cm over the ground in the middle of `At`, pointing along Dir: shaft and head, drawn three times
	// a little apart so it reads as a thick band from the overseer's height.
	const auto Arrow = [&](const colony::CellPos& At, const FColor& Color)
	{
		const FVector Mid = (OrdCorner(Bridge, At.x, At.y, At.level) + OrdCorner(Bridge, At.x + 1, At.y + 1, At.level)) * 0.5 + FVector(0.0, 0.0, 25.0);
		const FVector Tail = Mid - Dir * 35.0;
		const FVector Tip = Mid + Dir * 35.0;
		for (int32 Offset = -1; Offset <= 1; ++Offset)
		{
			const FVector Shift = Side * (2.0 * Offset);
			DrawDebugLine(GetWorld(), Tail + Shift, Tip + Shift, Color, false, -1.0f, SDPG_Foreground, 4.0f);
			DrawDebugLine(GetWorld(), Tip + Shift, Tip - Dir * 18.0 + Side * 16.0 + Shift, Color, false, -1.0f, SDPG_Foreground, 4.0f);
			DrawDebugLine(GetWorld(), Tip + Shift, Tip - Dir * 18.0 - Side * 16.0 + Shift, Color, false, -1.0f, SDPG_Foreground, 4.0f);
		}
	};
	if (Bridge.GetSim()->map().inBounds(Cold))
	{
		Arrow(Cold, FColor(60, 150, 255));  // cooled air into the room
	}
	if (Bridge.GetSim()->map().inBounds(Hot))
	{
		Arrow(Hot, FColor(240, 60, 40));  // the heat out of the outdoor unit
	}
}

void UOrdersSubsystem::DrawCoolerArrows(const USimSubsystem& Bridge) const
{
	if (!Bridge.GetSim())
	{
		return;
	}
	const colony::DefDatabase& Defs = Bridge.GetSim()->defs();
	if (Tool == EOrderTool::Build && bHasHover && BuildDef.valid() && Defs.get(BuildDef).flag("heatPusher.inWall"))
	{
		TArray<colony::CellPos> Origins;
		GetBuildOrigins(Origins);
		for (const colony::CellPos& Origin : Origins)
		{
			DrawCoolerArrowsAt(Bridge, Origin, BuildRot);
		}
	}
	const UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>();
	if (!Overseer)
	{
		return;
	}
	TArray<colony::Entity> Things;
	Overseer->GetSelectedThings(Things);
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	for (const colony::Entity Thing : Things)
	{
		const colony::ThingView* View = Snapshot.find(Thing);
		if (View && View->category == colony::ThingCategory::Building && Defs.get(View->def).flag("heatPusher.inWall"))
		{
			DrawCoolerArrowsAt(Bridge, colony::CellPos{FMath::FloorToInt32(View->x), FMath::FloorToInt32(View->y), View->level}, View->rotation);
		}
	}
}

void UOrdersSubsystem::SetBuildMenuOpen(bool bOpen)
{
	if (bBuildMenuOpen && !bOpen)
	{
		CancelTool();
	}
	bBuildMenuOpen = bOpen;
	if (bOpen && OpenCategory.IsEmpty())
	{
		OpenCategory = TEXT("Orders");
	}
}

// ---- Build tile pictures -----------------------------------------------------------------------

namespace
{
	TAutoConsoleVariable<int32> GOrdersTileIcons(TEXT("Orders.TileIcons"), 1,
		TEXT("1: Build tiles show the building's own mesh; 0: the drawn footprint icons."));
	TAutoConsoleVariable<int32> GOrdersTileIconsLit(TEXT("Orders.TileIconsLit"), 0,
		TEXT("1: tile pictures are lit by the world's light (shaded, but dark at night); 0: unlit (flat colours, the same at any hour)."));
	/** Where the pictures are taken: far under the map, where only the picture's own mesh is drawn (a show-only capture). */
	const FVector OrdIconStageAt(0.0, 0.0, -400000.0);
	constexpr int32 OrdIconPixels = 128;
}

UTexture* UOrdersSubsystem::GetTileIcon(colony::DefId Def)
{
	if (!Def.valid() || GOrdersTileIcons.GetValueOnGameThread() == 0)
	{
		return nullptr;
	}
	const int32 Mode = GOrdersTileIconsLit.GetValueOnGameThread() != 0 ? 1 : 0;
	if (Mode != TileIconMode)
	{
		TileIconMode = Mode;
		TileIconsReady.Reset();
		WantedTileIcons.Reset();
	}
	const int32 Key = static_cast<int32>(Def.value);
	if (TileIconsReady.Contains(Key))
	{
		const TObjectPtr<UTextureRenderTarget2D>* Found = TileIcons.Find(Key);
		return Found ? Found->Get() : nullptr;
	}
	if (!NoTileIcon.Contains(Key))
	{
		WantedTileIcons.AddUnique(Key);
	}
	return nullptr;
}

void UOrdersSubsystem::UpdateTileIcons()
{
	UWorld* World = GetWorld();
	UBuildingSubsystem* Buildings = World ? World->GetSubsystem<UBuildingSubsystem>() : nullptr;
	if (WantedTileIcons.IsEmpty() || !Buildings)
	{
		return;
	}
	const int32 Key = WantedTileIcons[0];
	WantedTileIcons.RemoveAt(0);
	colony::DefId Def;
	Def.value = static_cast<uint32>(Key);
	UStaticMesh* Mesh = Buildings->GetWholeMesh(Def, BestStuffFor(Def));
	if (!Mesh)
	{
		// The building subsystem may not be built yet: ask again later, unless the def has no picture at all.
		if (Buildings->IsBuilt() && Buildings->GetDrawnHeightCm(Def) <= 0.0f)
		{
			NoTileIcon.Add(Key);
		}
		return;
	}
	if (!IconStage)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		IconStage = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(OrdIconStageAt), Params);
		if (!IconStage)
		{
			return;
		}
		USceneComponent* Root = NewObject<USceneComponent>(IconStage);
		IconStage->SetRootComponent(Root);
		Root->RegisterComponent();
		IconStage->SetActorLocation(OrdIconStageAt);
		IconMesh = NewObject<UStaticMeshComponent>(IconStage);
		IconMesh->SetupAttachment(Root);
		IconMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		IconMesh->SetCastShadow(false);
		IconMesh->RegisterComponent();
		IconCapture = NewObject<USceneCaptureComponent2D>(IconStage);
		IconCapture->SetupAttachment(Root);
		IconCapture->RegisterComponent();
		IconCapture->bCaptureEveryFrame = false;
		IconCapture->bCaptureOnMovement = false;
		IconCapture->FOVAngle = 30.0f;
		IconCapture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
		IconCapture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
		IconCapture->ShowFlags.SetAtmosphere(false);
		IconCapture->ShowFlags.SetFog(false);
		IconCapture->ShowFlags.SetMotionBlur(false);
		IconCapture->ShowFlags.SetEyeAdaptation(false);
		IconCapture->ShowOnlyComponents.Add(IconMesh);
		UStaticMesh* Sheet = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
		UMaterialInterface* Paint = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		if (Sheet && Paint)
		{
			IconBack = NewObject<UStaticMeshComponent>(IconStage);
			IconBack->SetupAttachment(Root);
			IconBack->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			IconBack->SetCastShadow(false);
			IconBack->SetStaticMesh(Sheet);
			UMaterialInstanceDynamic* Colour = UMaterialInstanceDynamic::Create(Paint, IconBack);
			const ImVec4 Tile = ColonyHud::ButtonBg();
			// Seen unlit, so its colour comes out as painted; a shade lighter than the tile, for dark steel to show on it.
			Colour->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(FLinearColor(Tile.x * 1.6f, Tile.y * 1.6f, Tile.z * 1.6f).ToFColor(false)));
			IconBack->SetMaterial(0, Colour);
			IconBack->RegisterComponent();
			IconCapture->ShowOnlyComponents.Add(IconBack);
		}
	}
	IconCapture->ShowFlags.SetLighting(GOrdersTileIconsLit.GetValueOnGameThread() != 0);
	IconMesh->SetStaticMesh(Mesh);
	IconMesh->SetWorldLocation(OrdIconStageAt);
	// From the south-west, above at about 35 degrees, far enough back that the whole mesh fits.
	const FBoxSphereBounds Bounds = IconMesh->CalcBounds(IconMesh->GetComponentTransform());
	const float Radius = FMath::Max(10.0f, static_cast<float>(Bounds.SphereRadius));
	const float Distance = Radius / FMath::Tan(FMath::DegreesToRadians(IconCapture->FOVAngle * 0.5f)) * 1.05f;
	const FVector Look = FVector(1.0, 0.8, -0.85).GetSafeNormal();
	const FVector Eye = Bounds.Origin - Look * Distance;
	IconCapture->SetWorldLocationAndRotation(Eye, Look.Rotation());
	if (IconBack)
	{
		// Behind the building, square to the view and wider than it sees there (the engine's plane is 1 m).
		const float Behind = Distance + Radius * 1.2f;
		IconBack->SetWorldLocationAndRotation(Eye + Look * Behind, FRotationMatrix::MakeFromZ(-Look).Rotator());
		IconBack->SetWorldScale3D(FVector(Behind * 0.012f, Behind * 0.012f, 1.0f));
	}

	TObjectPtr<UTextureRenderTarget2D>& Target = TileIcons.FindOrAdd(Key);
	if (!Target)
	{
		Target = NewObject<UTextureRenderTarget2D>(this);
		Target->RenderTargetFormat = RTF_RGBA8;
		// The tile's own colour, so the picture sits in the button with no box round it.
		const ImVec4 Back = ColonyHud::ButtonBg();
		Target->ClearColor = FLinearColor(Back.x, Back.y, Back.z, 1.0f);
		Target->InitAutoFormat(OrdIconPixels, OrdIconPixels);
		Target->UpdateResourceImmediate(true);
	}
	IconCapture->TextureTarget = Target;
	IconCapture->CaptureScene();
	TileIconsReady.Add(Key);
	++Stats.TileIconsMade;
}

void UOrdersSubsystem::DrawStuffPopup(const colony::Sim& Sim, float Scale)
{
	if (!ImGui::BeginPopup("##StuffPick"))
	{
		return;
	}
	ColonyHud::TextColored(ColonyHud::TextFaint(), TEXT("Made of"));
	ImGui::Separator();
	const colony::DefId Shown = ShownStuff();
	for (int32 Index = 0; Index < StuffOptions.Num(); ++Index)
	{
		const FStuffOption& Option = StuffOptions[Index];
		const FString Line = FString::Printf(TEXT("%s   %d on the map##pick%d"), *Option.Label, Option.InStock, Index);
		if (ImGui::Selectable(TCHAR_TO_UTF8(*Line), Option.Def == Shown, 0, ImVec2(240.0f * Scale, 0.0f)))
		{
			PickStuff(Option.Def);
			ImGui::CloseCurrentPopup();
		}
	}
	ImGui::EndPopup();
}

void UOrdersSubsystem::DrawBuildMenu(USimSubsystem& Bridge, float Scale)
{
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	const colony::Sim& Sim = *Bridge.GetSim();
	const float Margin = 12.0f * Scale;
	// sneed 2026-11-24: the menu sits right on the bar from the screen's left edge, the tiles hard against the categories, both
	// the same height, no world showing between them (HudLayout).
	const float Bottom = HudLayout::TabBottom(Viewport, Scale);
	// sneed 2026-12-25 ("the button height is 6"): the search box and six rows of two category buttons, whatever is open and
	// however many categories or tiles there are; anything longer scrolls inside.
	constexpr int32 NavRows = 6;
	const float PanelHeight = FMath::CeilToFloat(2.0f * ImGui::GetStyle().WindowPadding.y + (NavRows + 1) * ImGui::GetFrameHeight() + NavRows * ImGui::GetStyle().ItemSpacing.y) + 1.0f;  // whole pixels, so the buttons never need a scrollbar
	BuildPanelHeight = PanelHeight;
	const ImGuiWindowFlags PanelFlags = ColonyHud::BoxFlags() & ~ImGuiWindowFlags_NoScrollbar;

	// Research finished since the menu was read: locked entries open up.
	int32 Done = 0;
	for (const colony::ResearchView& Project : Bridge.GetCurrentSnapshot().research)
	{
		Done += Project.done ? 1 : 0;
	}
	if (Done != ResearchDoneSeen)
	{
		ReadBuildOptions();
	}

	const auto Record = [this](const FString& Label)
	{
		const ImVec2 Min = ImGui::GetItemRectMin();
		const ImVec2 Max = ImGui::GetItemRectMax();
		ButtonRects.Add(Label, FBox2D(FVector2D(Min.x, Min.y), FVector2D(Max.x, Max.y)));
	};
	FBox2D Menu(ForceInit);
	const auto Grow = [&Menu]()
	{
		const ImVec2 Pos = ImGui::GetWindowPos();
		const ImVec2 Size = ImGui::GetWindowSize();
		Menu += FBox2D(FVector2D(Pos.x, Pos.y), FVector2D(Pos.x + Size.x, Pos.y + Size.y));
	};

	// Left: the search box and the categories, two columns, the picked one lit.
	// Held at its width as the text grew (sneed 2026-11-24): flush left, as tall as the tiles beside it; text wraps.
	// Wide enough for two columns of the longest category name and its icon, so none is cut ("Productic", "Temperat" at 1.5x text).
	float NavWidth = 250.0f * Scale;
	{
		float Widest = FMath::Max(ImGui::CalcTextSize("Orders").x, ImGui::CalcTextSize("Zone").x);
		for (const FString& Name : BuildCategories)
		{
			Widest = FMath::Max(Widest, ImGui::CalcTextSize(TCHAR_TO_UTF8(*Name)).x);
		}
		const ImGuiStyle& NavStyle = ImGui::GetStyle();
		NavWidth = FMath::Max(NavWidth, 2.0f * (Widest + ImGui::GetFrameHeight() + 2.0f * NavStyle.FramePadding.x + 8.0f * Scale) + NavStyle.ItemSpacing.x +
			2.0f * NavStyle.WindowPadding.x);  // each button: its icon, then the name
	}
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x, Bottom), ImGuiCond_Always, ImVec2(0.0f, 1.0f));
	ImGui::SetNextWindowSizeConstraints(ImVec2(NavWidth, PanelHeight), ImVec2(NavWidth, PanelHeight));
	ColonyHud::HeldBoxes().Add(ImHashStr("##BuildNav"));
	if (ImGui::Begin("##BuildNav", nullptr, PanelFlags))
	{
		ImGui::SetNextItemWidth(-1.0f);
		ImGui::InputTextWithHint("##BuildSearch", "Search", BuildSearch, sizeof(BuildSearch));
		TArray<FString> Categories = {TEXT("Orders"), TEXT("Zone")};
		Categories.Append(BuildCategories);
		// Only the categories there are (an odd count leaves the last cell of the grid empty, not drawn).
		const float CellWidth = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
		for (int32 Index = 0; Index < Categories.Num(); ++Index)
		{
			if (Index % 2 == 1)
			{
				ImGui::SameLine();
			}
			const FString& Name = Categories[Index];
			if (HudIcons::Button(HudIcons::Get(OrdCategoryIcon(Name), ImGui::GetFrameHeight()), Name, OpenCategory == Name && BuildSearch[0] == 0, ImVec2(CellWidth, 0.0f)))
			{
				OpenCategory = Name;
				BuildSearch[0] = 0;
			}
			Record(Name);
		}
		BuildNavHeight = ImGui::GetWindowSize().y;
		Grow();
	}
	ImGui::End();

	// The tiles of the open category (or what the search finds): Cancel and Deconstruct first.
	struct FTile
	{
		FString Label;
		FString Tip;
		EOrderTool TileTool = EOrderTool::None;
		const FBuildOption* Option = nullptr;
		/** The wall, dragged as a 45 degree line (the "Diagonal wall" tile, sneed 2026-11-30). */
		bool bDiagonal = false;
		/** A road tool: the kind drawn (empty for the crossing, repair and remove tools) and what a click does. */
		FString RoadKind;
		ERoadToolMode RoadMode = ERoadToolMode::Draw;
	};
	TArray<FTile> Tiles;
	const auto AddTool = [&Tiles](const TCHAR* Label, EOrderTool ForTool, const TCHAR* Tip)
	{
		FTile Tile;
		Tile.Label = Label;
		Tile.TileTool = ForTool;
		Tile.Tip = Tip;
		Tiles.Add(Tile);
	};
	const FString Search = UTF8_TO_TCHAR(BuildSearch);
	const auto AddOption = [&Tiles, &Sim](const FBuildOption& Option)
	{
		FTile Tile;
		Tile.Label = Option.Label;
		Tile.Option = &Option;
		const std::string About = Sim.defs().get(Option.Def).text("description");
		Tile.Tip = Option.Locked.IsEmpty() ? FString(UTF8_TO_TCHAR(About.c_str())) : FString::Printf(TEXT("Needs research: %s"), *Option.Locked);
		Tiles.Add(Tile);
	};
	// City roads and pavements (docs/design/roads.md), part of Structure (sneed 2026-12-25): one tile per road kind, then the
	// road tools; with a word, only those it finds ("road" finds them all).
	const auto AddRoads = [&Tiles, &AddTool, &Sim](const FString& Word)
	{
		const bool bAll = Word.IsEmpty() || FString(TEXT("roads")).Contains(Word);
		const auto AddRoad = [&](const FString& Label, ERoadToolMode Mode, const FString& RoadKind, const FString& Tip)
		{
			if (bAll || Label.Contains(Word))
			{
				AddTool(*Label, EOrderTool::Road, *Tip);
				Tiles.Last().RoadMode = Mode;
				Tiles.Last().RoadKind = RoadKind;
			}
		};
		for (const colony::RoadKindInfo& RoadKind : Sim.roads().kinds())
		{
			const colony::Def& KindDef = Sim.defs().get(RoadKind.def);
			AddRoad(OrdCapital(KindDef.label()), ERoadToolMode::Draw, UTF8_TO_TCHAR(KindDef.defName().c_str()), UTF8_TO_TCHAR(KindDef.text("description").c_str()));
		}
		AddRoad(TEXT("Zebra crossing"), ERoadToolMode::Crossing, FString(), TEXT("Click on a road: a zebra crossing there, the kerbs dropped"));
		AddRoad(TEXT("Repair road"), ERoadToolMode::Repair, FString(), TEXT("Click on a road: its craters and cracked patches are dug up and laid again"));
		AddRoad(TEXT("Remove road"), ERoadToolMode::Remove, FString(), TEXT("Click on a road: it is taken away and its floors taken up"));
	};
	if (!Search.IsEmpty())
	{
		for (const FBuildOption& Option : BuildOptions)
		{
			if (!Option.bBlueprintOnly && Option.Label.Contains(Search))
			{
				AddOption(Option);
			}
		}
		AddRoads(Search);
	}
	else if (OpenCategory == TEXT("Orders"))
	{
		AddTool(TEXT("Cancel"), EOrderTool::Cancel, TEXT("Drag over marks, plans and frames to take them off"));
		AddTool(TEXT("Deconstruct"), EOrderTool::Deconstruct, TEXT("Drag over buildings to have them taken down"));
		AddTool(TEXT("Mine"), EOrderTool::Mine, TEXT("Drag over rock to have it mined"));
		AddTool(TEXT("Chop trees"), EOrderTool::Chop, TEXT("Drag over trees to have them chopped for wood"));
		AddTool(TEXT("Harvest"), EOrderTool::Harvest, TEXT("Drag over grown plants to have them harvested"));
		AddTool(TEXT("Remove floor"), EOrderTool::RemoveFloor, TEXT("Drag over laid floors to have them taken up"));
		AddTool(TEXT("Tame"), EOrderTool::Tame, TEXT("Drag over wild animals: a colonist with Handling work tries to tame them"));
		AddTool(TEXT("Hunt"), EOrderTool::Hunt, TEXT("Drag over wild animals: a colonist with Hunting work and a gun shoots them for meat"));
		AddTool(TEXT("Slaughter"), EOrderTool::Slaughter, TEXT("Drag over tame animals: a colonist with Handling work kills them for meat"));
	}
	else if (OpenCategory == TEXT("Zone"))
	{
		AddTool(TEXT("Cancel"), EOrderTool::Cancel, TEXT("Drag over marks, plans and frames to take them off"));
		AddTool(TEXT("Stockpile"), EOrderTool::Stockpile, TEXT("Drag a stockpile zone: haulers bring things there"));
		AddTool(TEXT("Growing zone"), EOrderTool::Grow, TEXT("Drag a growing zone on soil: growers sow the crop you pick"));
		AddTool(TEXT("Fishing ground"), EOrderTool::FishingGround, TEXT("Drag over water: colonists with Fishing work fish it from the bank, from jetties and with your boats"));
		AddTool(TEXT("Animal zone"), EOrderTool::AnimalZone, TEXT("Drag an animal zone; pick it for animals in the Animals tab. Ring it with fence and a gate to make a pen"));
		AddTool(TEXT("Remove zone"), EOrderTool::RemoveZone, TEXT("Drag over zone cells to take them out of their zones"));
		AddTool(TEXT("Landing zone"), EOrderTool::LandingZone, TEXT("Drag where craft may set down and goods from orbit come down"));
		AddTool(TEXT("Remove landing zone"), EOrderTool::RemoveLandingZone, TEXT("Drag over landing zone cells to take them out"));
		AddTool(TEXT("Add roof area"), EOrderTool::RoofArea, TEXT("Drag a roof area: builders put a roof up where walls or columns hold it (closed rooms get one by themselves)"));
		AddTool(TEXT("Remove roof area"), EOrderTool::ClearRoofArea, TEXT("Drag over roof area cells to take the marks off (built roofs stay)"));
		AddTool(TEXT("No roof area"), EOrderTool::NoRoofArea, TEXT("Drag a no-roof area: builders take built roofs off and closed rooms there stay open to the sky"));
	}
	else if (!OpenCategory.IsEmpty())
	{
		AddTool(TEXT("Cancel"), EOrderTool::Cancel, TEXT("Drag over marks, plans and frames to take them off"));
		AddTool(TEXT("Deconstruct"), EOrderTool::Deconstruct, TEXT("Drag over buildings to have them taken down"));
		for (const FBuildOption& Option : BuildOptions)
		{
			if (Option.Category == OpenCategory)
			{
				AddOption(Option);
				// Right after the wall: the same wall dragged corner to corner, drawn as one smooth slanted wall.
				if (OpenCategory == TEXT("Structure") && Option.DefName == TEXT("Wall"))
				{
					AddOption(Option);
					Tiles.Last().Label = TEXT("Diagonal wall");
					Tiles.Last().Tip = TEXT("Drag a wall at 45 degrees: a smooth slanted wall, corner to corner");
					Tiles.Last().bDiagonal = true;
				}
			}
		}
		if (OpenCategory == TEXT("Structure"))
		{
			AddTool(TEXT("Level earth"), EOrderTool::LevelEarth, TEXT("Drag to have the ground dug or filled flat"));
			AddTool(TEXT("Cancel earthworks"), EOrderTool::CancelEarth, TEXT("Drag over planned earthworks to drop them"));
			AddRoads(FString());
		}
	}

	const auto Activate = [this](const FTile& Tile)
	{
		if (Tile.Option)
		{
			const bool bDiagonalNow = BuildShape == colony::DragShape::Diagonal;
			if (Tool == EOrderTool::Build && (BuildDef == Tile.Option->Def || (Tile.Option->bFloorGroup && IsFloorGroupDef(BuildDef))) && bDiagonalNow == Tile.bDiagonal)
			{
				CancelTool();
			}
			else if (SelectBuilding(Tile.Option->DefName) && Tile.bDiagonal)
			{
				BuildShape = colony::DragShape::Diagonal;
			}
		}
		else if (Tile.TileTool == EOrderTool::Road)
		{
			URoadSubsystem* Roads = GetWorld()->GetSubsystem<URoadSubsystem>();
			const bool bSame = Roads && Tool == EOrderTool::Road && Roads->GetMode() == Tile.RoadMode &&
				(Tile.RoadMode != ERoadToolMode::Draw || Roads->GetKind() == Tile.RoadKind);
			if (bSame || !Roads)
			{
				SetTool(EOrderTool::None);
			}
			else
			{
				if (Tile.RoadMode == ERoadToolMode::Draw)
				{
					Roads->SetKind(Tile.RoadKind);
				}
				Roads->SetMode(Tile.RoadMode);
				SetTool(EOrderTool::Road);
			}
		}
		else
		{
			SetTool(Tool == Tile.TileTool ? EOrderTool::None : Tile.TileTool);
		}
	};

	// Hotkeys: the letter in each tile's corner, while nothing is being typed, unless the selected thing has an order on that key.
	if (!ImGui::GetIO().WantTextInput)
	{
		APlayerController* KeyPC = GetWorld()->GetFirstPlayerController();
		if (KeyPC && IsCeilingWallTool() && KeyPC->WasInputKeyJustPressed(EKeys::C))
		{
			// With a wall in hand C ticks "Add ceiling" (sneed 2026-12-10) instead of picking the Window tile.
			bAddCeiling = !bAddCeiling;
			Say(bAddCeiling ? TEXT("Add ceiling: on (closed rooms get a ceiling)") : TEXT("Add ceiling: off"));
		}
		else if (APlayerController* PC = KeyPC)
		{
			const int32 KeyCount = FCString::Strlen(OrdTileKeys);
			for (int32 Index = 0; Index < Tiles.Num() && Index < KeyCount; ++Index)
			{
				const TCHAR Letter[2] = {OrdTileKeys[Index], 0};
				const FKey TileKey{FName(Letter)};
				if (PC->WasInputKeyJustPressed(TileKey) && !SelectionClaimsKey(TileKey))
				{
					Activate(Tiles[Index]);
					break;
				}
			}
		}
	}

	float TilesTop = Bottom;
	const float TilesLeft = Viewport->Pos.x + NavWidth;
	BuildTilesHeight = 0.0f;
	if (!Tiles.IsEmpty())
	{
		// Tiles are a little taller than wide: the picture on top, the name (up to two lines) under it at a readable size.
		const float TileSize = 92.0f * Scale;
		const float TileHeight = TileSize * 1.2f;
		const float Step = TileSize + ImGui::GetStyle().ItemSpacing.x;
		const float Pad = 2.0f * ImGui::GetStyle().WindowPadding.x;
		float MaxWidth = Viewport->Size.x - (TilesLeft - Viewport->Pos.x) - 330.0f * Scale;  // the date box stays clear
		if (MaxWidth < 4.0f * Step + Pad)
		{
			// A narrow window: the tiles may cover the date box rather than stand in a tall column.
			MaxWidth = Viewport->Size.x - (TilesLeft - Viewport->Pos.x) - Margin;
		}
		// As many a row as fit, then evened out so the last row isn't one lone tile (27 tiles at 13 a row: 9, 9, 9).
		const int32 Fit = FMath::Max(1, static_cast<int32>((MaxWidth - Pad) / Step));
		const int32 RowCount = FMath::DivideAndRoundUp(Tiles.Num(), Fit);
		const int32 PerRow = FMath::Max(1, FMath::DivideAndRoundUp(Tiles.Num(), RowCount));
		ImGui::SetNextWindowPos(ImVec2(TilesLeft, Bottom), ImGuiCond_Always, ImVec2(0.0f, 1.0f));
		ImGui::SetNextWindowSizeConstraints(ImVec2(0.0f, PanelHeight), ImVec2(FLT_MAX, PanelHeight));
		if (ImGui::Begin("##BuildTiles", nullptr, PanelFlags))
		{
			if (const FString Showing = OpenCategory + TEXT("/") + Search; Showing != BuildTilesShown)
			{
				BuildTilesShown = Showing;
				ImGui::SetScrollY(0.0f);
			}
			ImDrawList* Draw = ImGui::GetWindowDrawList();
			for (int32 Index = 0; Index < Tiles.Num(); ++Index)
			{
				const FTile& Tile = Tiles[Index];
				if (Index % PerRow != 0)
				{
					ImGui::SameLine();
				}
				const bool bLocked = Tile.Option && !Tile.Option->Locked.IsEmpty();
				const bool bActive = Tile.Option ? (Tool == EOrderTool::Build && (BuildDef == Tile.Option->Def || (Tile.Option->bFloorGroup && IsFloorGroupDef(BuildDef))) &&
					(Tile.Option->DefName != TEXT("Wall") || (BuildShape == colony::DragShape::Diagonal) == Tile.bDiagonal))
					: (Tool == Tile.TileTool && Tool != EOrderTool::None && (Tool != EOrderTool::Road || OrdRoadTileActive(GetWorld(), Tile.RoadMode, Tile.RoadKind)));
				ImGui::PushID(Index);
				const ImVec2 Min = ImGui::GetCursorScreenPos();
				if (bLocked)
				{
					ImGui::PushStyleColor(ImGuiCol_Text, ColonyHud::TextFaint());
					ImGui::PushStyleColor(ImGuiCol_Button, ColonyHud::Locked());
				}
				// The button carries no text: the name is drawn under the picture below, on two lines when it is long.
				bool bClicked = false;
				if (bActive)
				{
					bClicked = ColonyHud::Button(TEXT("##tile"), true, ImVec2(TileSize, TileHeight));
				}
				else
				{
					bClicked = ImGui::Button("##tile", ImVec2(TileSize, TileHeight));
				}
				// Right click: the list of materials it can be made of (sneed 2026-12-03); the pick is kept for next time.
				if (Tile.Option && !bLocked && ImGui::IsItemClicked(ImGuiMouseButton_Right))
				{
					const bool bInHand = Tool == EOrderTool::Build && (BuildDef == Tile.Option->Def || (Tile.Option->bFloorGroup && IsFloorGroupDef(BuildDef)));
					if (!bInHand)
					{
						Activate(Tile);
					}
					RefreshStuffOptions();
					if (!StuffOptions.IsEmpty())
					{
						StuffPopupDef = Tile.Option->Def;
						ImGui::OpenPopup("##StuffPick");
					}
				}
				{
					// A long name wraps word by word at 90% of the text size (up to three lines), and shrinks only if a single word
					// is still too wide ("Ground-penetrating").
					const float Room = TileSize - 2.0f * ImGui::GetStyle().FramePadding.x;
					const float WrapScale = ImGui::CalcTextSize(TCHAR_TO_UTF8(*Tile.Label)).x > Room ? 0.9f : 1.0f;
					const auto WidthAt = [](const FString& Text, float Size) { return ImGui::GetFont()->CalcTextSizeA(Size, FLT_MAX, 0.0f, TCHAR_TO_UTF8(*Text)).x; };
					const float WrapSize = ImGui::GetFontSize() * WrapScale;
					TArray<FString> Words;
					Tile.Label.ParseIntoArray(Words, TEXT(" "));
					TArray<FString> Lines;
					for (const FString& Word : Words)
					{
						if (Lines.Num() > 0 && Lines.Num() <= 3 && WidthAt(Lines.Last() + TEXT(" ") + Word, WrapSize) <= Room)
						{
							Lines.Last() += TEXT(" ") + Word;
						}
						else if (Lines.Num() < 3)
						{
							Lines.Add(Word);
						}
						else
						{
							Lines.Last() += TEXT(" ") + Word;
						}
					}
					if (Lines.IsEmpty())
					{
						Lines.Add(Tile.Label);
					}
					float Widest = 1.0f;
					for (const FString& Line : Lines)
					{
						Widest = FMath::Max(Widest, WidthAt(Line, WrapSize));
					}
					// Never taller than the room under the picture (which ends at 68% of the tile's width), so three lines don't
					// run into it.
					const float NameRoom = TileHeight - 5.0f * Scale - TileSize * 0.70f;
					const float FontSize = FMath::Min(WrapSize * FMath::Clamp(Room / Widest, 0.75f, 1.0f), NameRoom / static_cast<float>(Lines.Num()));
					const ImU32 NameColor = ImGui::GetColorU32(bLocked ? ColonyHud::TextFaint() : ColonyHud::TextMain());
					float LineY = Min.y + TileHeight - 5.0f * Scale - FontSize * Lines.Num();
					for (const FString& Line : Lines)
					{
						const FTCHARToUTF8 Utf8(*Line);
						const float LineWidth = ImGui::GetFont()->CalcTextSizeA(FontSize, FLT_MAX, 0.0f, Utf8.Get()).x;
						Draw->AddText(ImGui::GetFont(), FontSize, ImVec2(Min.x + (TileSize - LineWidth) * 0.5f, LineY), NameColor, Utf8.Get());
						LineY += FontSize;
					}
				}
				if (bLocked)
				{
					ImGui::PopStyleColor(2);
				}
				Record(Tile.Label);
				if (bClicked && !bLocked)
				{
					Activate(Tile);
				}
				else if (bClicked)
				{
					Say(Tile.Tip);
				}
				ColonyHud::Tip(Tile.Tip);
				// The hotkey in the corner, and an icon: the footprint for a building, a hatched square for a floor, the tool's colour for an order.
				if (Index < FCString::Strlen(OrdTileKeys))
				{
					const char Key[2] = {static_cast<char>(OrdTileKeys[Index]), 0};
					Draw->AddText(ImVec2(Min.x + 5.0f * Scale, Min.y + 3.0f * Scale), ImGui::GetColorU32(ColonyHud::TextFaint()), Key);
				}
				const ImVec2 IconCentre(Min.x + TileSize * 0.5f, Min.y + TileSize * 0.40f);
				const float IconSize = TileSize * 0.40f;
				const ImU32 IconColor = ImGui::GetColorU32(bLocked ? ColonyHud::TextFaint() : ColonyHud::Rgb(0xd6d0c3));
				// The painted icon of a building or floor if there is one (assets/ui/icons/build_<defname>.png, sneed 2026-11-30:
				// "use the good icons from ChatGPT for wall etc"), else its rendered picture or a drawn glyph.
				UTexture* Painted = Tile.Option ? HudIcons::Get(Tile.bDiagonal ? FString(TEXT("build_wall_diagonal")) : TEXT("build_") + Tile.Option->DefName.ToLower(), TileSize * 0.62f) : nullptr;
				if (Painted)
				{
					HudIcons::Draw(Draw, Painted, ImVec2(IconCentre.x, IconCentre.y + TileSize * 0.02f), TileSize * 0.62f, bLocked);
				}
				else if (Tile.Option && Tile.Option->bFloor)
				{
					const ImVec2 A(IconCentre.x - IconSize * 0.5f, IconCentre.y - IconSize * 0.5f);
					const ImVec2 B(IconCentre.x + IconSize * 0.5f, IconCentre.y + IconSize * 0.5f);
					Draw->AddRect(A, B, IconColor, 2.0f, 1.5f, 0);
					for (int32 Line = 1; Line < 4; ++Line)
					{
						const float T = IconSize * Line / 4.0f;
						Draw->AddLine(ImVec2(A.x + T, A.y), ImVec2(A.x, A.y + T), IconColor, 1.0f);
						Draw->AddLine(ImVec2(B.x - T, B.y), ImVec2(B.x, B.y - T), IconColor, 1.0f);
					}
				}
				else if (UTexture* Picture = Tile.Option ? GetTileIcon(Tile.Option->Def) : nullptr)
				{
					const float Half = TileSize * 0.28f;
					Draw->AddImage(ImTextureRef(Picture), ImVec2(IconCentre.x - Half, IconCentre.y - Half), ImVec2(IconCentre.x + Half, IconCentre.y + Half),
						ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), bLocked ? IM_COL32(255, 255, 255, 90) : IM_COL32(255, 255, 255, 255));
				}
				else if (Tile.Option)
				{
					const int32 W = FMath::Clamp(Tile.Option->SizeX, 1, 4);
					const int32 H = FMath::Clamp(Tile.Option->SizeY, 1, 4);
					const float Cell = IconSize / FMath::Max(W, H);
					const ImVec2 A(IconCentre.x - Cell * W * 0.5f, IconCentre.y - Cell * H * 0.5f);
					for (int32 Y = 0; Y < H; ++Y)
					{
						for (int32 X = 0; X < W; ++X)
						{
							Draw->AddRectFilled(ImVec2(A.x + X * Cell + 1.0f, A.y + Y * Cell + 1.0f), ImVec2(A.x + (X + 1) * Cell - 1.0f, A.y + (Y + 1) * Cell - 1.0f), IconColor, 2.0f);
						}
					}
				}
				else if (UTexture* ToolIcon = HudIcons::Get(Tile.TileTool == EOrderTool::Road ? OrdRoadIcon(Tile.RoadMode, Tile.RoadKind) : FString(OrdToolIcon(Tile.TileTool)), TileSize * 0.62f))
				{
					HudIcons::Draw(Draw, ToolIcon, ImVec2(IconCentre.x, IconCentre.y + TileSize * 0.02f), TileSize * 0.62f, bLocked);
				}
				else
				{
					const FColor Color = OrdToolColor(Tile.TileTool);
					Draw->AddCircle(IconCentre, IconSize * 0.45f, IM_COL32(Color.R, Color.G, Color.B, 255), 24, 3.0f * Scale);
					if (Tile.TileTool == EOrderTool::Cancel || Tile.TileTool == EOrderTool::Deconstruct || Tile.TileTool == EOrderTool::RemoveZone ||
						Tile.TileTool == EOrderTool::RemoveFloor || Tile.TileTool == EOrderTool::RemoveLandingZone || Tile.TileTool == EOrderTool::CancelEarth ||
						Tile.TileTool == EOrderTool::NoRoofArea || Tile.TileTool == EOrderTool::ClearRoofArea)
					{
						const float R = IconSize * 0.3f;
						Draw->AddLine(ImVec2(IconCentre.x - R, IconCentre.y - R), ImVec2(IconCentre.x + R, IconCentre.y + R), IM_COL32(Color.R, Color.G, Color.B, 255), 3.0f * Scale);
					}
				}
				ImGui::PopID();
			}
			DrawStuffPopup(Sim, Scale);
			BuildTilesHeight = ImGui::GetWindowSize().y;
			Grow();
			TilesTop = ImGui::GetWindowPos().y;
			UpdateTileIcons();
		}
		ImGui::End();
	}

	// The strip about the tool in hand: name, what it does, material, drag shape and what the drag plans and costs.
	const bool bMessage = !Message.IsEmpty() && FPlatformTime::Seconds() < MessageUntil;
	if (Tool != EOrderTool::None || bMessage)
	{
		ImGui::SetNextWindowPos(ImVec2(TilesLeft, TilesTop), ImGuiCond_Always, ImVec2(0.0f, 1.0f));
		ImGui::SetNextWindowSizeConstraints(ImVec2(0.0f, 0.0f), ImVec2(Viewport->Size.x - (TilesLeft - Viewport->Pos.x) - Margin, FLT_MAX));
		ColonyHud::HoldWidth("##BuildStrip", Scale);
		if (ImGui::Begin("##BuildStrip", nullptr, ColonyHud::BoxFlags()))
		{
			if (Tool == EOrderTool::Build && BuildDef.valid())
			{
				const colony::Def& Def = Sim.defs().get(BuildDef);
				ImGui::BeginGroup();
				// The Floor tile says what the floor is made of: "Wood floor", "Granite floor" (sneed 2026-12-03).
				FString Title = OrdCapital(Def.label());
				if (IsFloorGroupDef(BuildDef) && ShownStuff().valid())
				{
					const colony::Def& Made = Sim.defs().get(ShownStuff());
					std::string Adjective = Made.text("stuffProps.stuffAdjective");
					Title = OrdCapital((Adjective.empty() ? Made.label() : Adjective) + " floor");
				}
				ColonyHud::Title(Title);
				FString About = UTF8_TO_TCHAR(Def.text("description").c_str());
				int32 Stop = INDEX_NONE;
				if (About.FindChar(TEXT('.'), Stop) && Stop > 0)
				{
					About = About.Left(Stop + 1);
				}
				ColonyHud::TextColored(ColonyHud::TextDim(), About.Len() > 96 ? About.Left(93) + TEXT("...") : About);
				ImGui::EndGroup();
				// Material, with how much lies on the map.
				if (!StuffOptions.IsEmpty())
				{
					// Every material it can be made of, in a list (with how much lies on the map); the pick is remembered.
					ImGui::SameLine(0.0f, 16.0f * Scale);
					ImGui::BeginGroup();
					ColonyHud::TextColored(ColonyHud::TextFaint(), TEXT("Made of (right click a tile)"));
					const colony::DefId Shown = ShownStuff();
					const FStuffOption* Current = StuffOptions.FindByPredicate([Shown](const FStuffOption& Option) { return Option.Def == Shown; });
					ImGui::SetNextItemWidth(200.0f * Scale);
					if (ImGui::BeginCombo("##OrdersStuff", Current ? TCHAR_TO_UTF8(*FString::Printf(TEXT("%s (%d)"), *Current->Label, Current->InStock)) : "?"))
					{
						for (int32 Index = 0; Index < StuffOptions.Num(); ++Index)
						{
							const FStuffOption& Option = StuffOptions[Index];
							if (OrdIconSelectable(GetTileIcon(Option.Def), FString::Printf(TEXT("%s (%d)##stuff%d"), *Option.Label, Option.InStock, Index), Option.Def == Shown))
							{
								PickStuff(Option.Def);
							}
						}
						ImGui::EndCombo();
					}
					ImGui::EndGroup();
				}
				// The drag shape.
				ImGui::SameLine(0.0f, 16.0f * Scale);
				ImGui::BeginGroup();
				ColonyHud::TextColored(ColonyHud::TextFaint(), TEXT("Drag"));
				const colony::DragShape Shapes[] = {colony::DragShape::Single, colony::DragShape::Line, colony::DragShape::Outline, colony::DragShape::Filled,
					colony::DragShape::Diagonal};
				const TCHAR* const ShapeTips[] = {TEXT("One, where you let go"), TEXT("A row along the drag"), TEXT("The edge of the dragged rectangle: a room's walls"),
					TEXT("Every cell of the dragged rectangle"), TEXT("A 45 degree line: walls on it make one smooth slanted wall")};
				for (int32 Index = 0; Index < 5; ++Index)
				{
					if (Index > 0)
					{
						ImGui::SameLine();
					}
					if (ColonyHud::Button(UTF8_TO_TCHAR(colony::dragShapeName(Shapes[Index])), BuildShape == Shapes[Index]))
					{
						BuildShape = Shapes[Index];
					}
					ColonyHud::Tip(ShapeTips[Index]);
				}
				ImGui::SameLine();
				if (ColonyHud::Button(TEXT("Turn (R)")))
				{
					RotateBuilding();
				}
				if (IsCeilingWallTool())
				{
					ImGui::SameLine(0.0f, 12.0f * Scale);
					ImGui::Checkbox("Add ceiling (C)", &bAddCeiling);
					ColonyHud::Tip(TEXT("Rooms these walls close in get a ceiling planned on top, as far as the walls hold it up"));
					ImGui::SameLine(0.0f, 12.0f * Scale);
					ImGui::TextUnformatted("Storeys:");
					for (int32 Storey = 1; Storey <= 3; ++Storey)
					{
						ImGui::SameLine();
						const FString StoreyLabel = FString::Printf(TEXT("%s%d%s"), WallStoreys == Storey ? TEXT("[") : TEXT(""), Storey, WallStoreys == Storey ? TEXT("]") : TEXT(""));
						if (ColonyHud::Button(*StoreyLabel))
						{
							HandleWallStoreyKey(Storey);
						}
					}
					ColonyHud::Tip(TEXT("Keys 1, 2, 3: how many storeys the walls go up (3 m each). Builders finish each storey, then climb onto the wall beside it to build the next."));
				}
				ImGui::EndGroup();

				// What the drag plans and costs, worked out again only when it changes.
				if (bHasHover)
				{
					const colony::CellPos From = bDragging ? DragStart : Hover;
					TArray<colony::CellPos> Origins;
					GetBuildOrigins(Origins);
					uint64 Signature = OrdMix(OrdMix(OrdMix(OrdMix(7, BuildDef.value), BuildStuff.value), static_cast<uint64>(BuildRot)), static_cast<uint64>(BuildShape));
					Signature = OrdMix(OrdMix(Signature, OrdCellKey(From.x, From.y)), OrdCellKey(Hover.x, Hover.y) + static_cast<uint64>(Hover.level));
					Signature = OrdMix(Signature, static_cast<uint64>(Bridge.GetCurrentSnapshot().gameSeconds / 10));
					if (Signature != PlanSignature && !Origins.IsEmpty())
					{
						PlanSignature = Signature;
						const colony::CellPos Start = BuildShape == colony::DragShape::Single ? Origins[0] : From;
						const colony::CellPos End = BuildShape == colony::DragShape::Single ? Origins[0] : Hover;
						const colony::BuildPreview Preview = colony::BuildPlanner(Sim).preview(Def.defName(),
							BuildStuff.valid() ? Sim.defs().get(BuildStuff).defName() : std::string(), Start, End, BuildRot, BuildShape);
						if (!Preview.whyNot.empty())
						{
							PlanText = UTF8_TO_TCHAR(Preview.whyNot.c_str());
							bPlanAffordable = false;
						}
						else
						{
							FString Cost;
							for (const colony::BuildCostLine& Line : Preview.cost)
							{
								Cost += FString::Printf(TEXT("%s%d %s"), Cost.IsEmpty() ? TEXT("") : TEXT(", "), Line.needed, UTF8_TO_TCHAR(Line.label.c_str()));
							}
							PlanText = FString::Printf(TEXT("%d planned%s%s"), Preview.plannable, Cost.IsEmpty() ? TEXT("") : TEXT("  -  "), *Cost);
							bPlanAffordable = Preview.affordable();
							// A drag that is all red says why (sneed 2026-12-06: "i can't seem to make floors inside a room?").
							if (Preview.plannable == 0 && !Preview.spots.empty() && !Preview.spots.front().whyNot.empty())
							{
								PlanText = FString::Printf(TEXT("Can't: %s"), UTF8_TO_TCHAR(Preview.spots.front().whyNot.c_str()));
								bPlanAffordable = false;
								UE_LOG(LogOrders, Log, TEXT("Build drag of %s at level %d: none can be planned (%s)"), UTF8_TO_TCHAR(Def.defName().c_str()),
									Start.level, *PlanText);
							}
						}
					}
					ImGui::SameLine(0.0f, 16.0f * Scale);
					ColonyHud::TextColored(bPlanAffordable ? ColonyHud::Good() : ColonyHud::Warn(), PlanText);
					if (!bPlanAffordable && !PlanText.StartsWith(TEXT("Can't")))
					{
						ColonyHud::Tip(TEXT("Not enough on the map yet: builders wait for more, as in RimWorld"));
					}
				}
			}
			else if (Tool == EOrderTool::Road)
			{
				ColonyHud::Title(TEXT("Roads"));
				if (URoadSubsystem* Roads = GetWorld()->GetSubsystem<URoadSubsystem>())
				{
					Roads->DrawToolContents(Scale);
				}
			}
			else if (Tool == EOrderTool::Grow)
			{
				if (!GrowCrop.valid())
				{
					SetGrowCrop(TEXT("Plant_Rice"));
				}
				// The crops the colony may sow now (research done), with their growing time.
				ColonyHud::Title(TEXT("Growing zone"));
				// The painted crop icon (crop_<name>), else the picture of its harvest.
				const auto CropIconOf = [this, &Sim](colony::DefId Crop) -> UTexture*
				{
					const colony::Def& Def = Sim.defs().get(Crop);
					FString CropIcon = FString(UTF8_TO_TCHAR(Def.defName().c_str())).ToLower();
					CropIcon.RemoveFromStart(TEXT("plant_"));
					UTexture* Icon = HudIcons::Get(TEXT("crop_") + CropIcon, 64.0f);
					if (!Icon)
					{
						const colony::DefId Product = Sim.defs().idOf("Things", Def.text("plant.harvestedThingDef"));
						Icon = GetTileIcon(Product.valid() ? Product : Crop);
					}
					return Icon;
				};
				// The closed box shows the chosen crop's picture too (sneed 2026-12-10).
				UTexture* const ChosenIcon = GrowCrop.valid() ? CropIconOf(GrowCrop) : nullptr;
				const float CropLine = ImGui::GetTextLineHeight();
				const int32 CropPad = ChosenIcon ? FMath::CeilToInt32((CropLine + FMath::Max(1.0f, ImGui::CalcTextSize(" ").x)) / FMath::Max(1.0f, ImGui::CalcTextSize(" ").x)) : 0;
				const FString Preview = FString::ChrN(CropPad, TEXT(' ')) + (GrowCrop.valid() ? OrdCapital(Sim.defs().get(GrowCrop).label()) : FString(TEXT("(none)")));
				OrdText(TEXT("Crop"));
				ImGui::SameLine();
				ImGui::SetNextItemWidth(220.0f * Scale);
				const ImVec2 CropBoxAt = ImGui::GetCursorScreenPos();
				ImDrawList* const CropBoxDraw = ImGui::GetWindowDrawList();
				const bool bCropOpen = ImGui::BeginCombo("##OrdersCrop", TCHAR_TO_UTF8(*Preview));
				if (ChosenIcon)
				{
					const ImVec2 CropFramePad = ImGui::GetStyle().FramePadding;
					HudIcons::Draw(CropBoxDraw, ChosenIcon, ImVec2(CropBoxAt.x + CropFramePad.x + CropLine * 0.5f, CropBoxAt.y + CropFramePad.y + CropLine * 0.5f), CropLine);
				}
				if (bCropOpen)
				{
					for (const colony::DefId Crop : Sim.farming().crops())
					{
						const colony::Def& Def = Sim.defs().get(Crop);
						if (!Sim.research().unlocked(Def))
						{
							continue;
						}
						// Days to grow in good soil: growDays round the clock, 13 growing hours a day, times the life pace.
						const double Days = Def.number("plant.growDays", 1.0) * 24.0 / 13.0 / FMath::Max(Sim.plants().growthTuning(), 0.01);
						const FString Label = FString::Printf(TEXT("%s (%.1f days)"), *OrdCapital(Def.label()), Days);
						if (OrdIconSelectable(CropIconOf(Crop), Label, Crop == GrowCrop))
						{
							GrowCrop = Crop;
						}
					}
					ImGui::EndCombo();
				}
				ImGui::SameLine();
				ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Drag a rectangle on open soil. Colonists with Growing work sow it."));
			}
			else if (Tool == EOrderTool::LevelEarth)
			{
				// The height comes from the ground where the drag starts; these nudge it in 25 cm steps (at most twice a wall's
				// height from any corner: the sim leaves out cells further off).
				ColonyHud::Title(TEXT("Level earth"));
				const int32 StartCm = bDragging ? LevelStartCm : (bHasHover ? LevelHeightAtCm(Hover) : 0);
				OrdText(FString::Printf(TEXT("Height %.2f m"), static_cast<float>(StartCm + LevelNudgeCm) / 100.0f));
				ImGui::SameLine();
				if (ColonyHud::Button(TEXT("Lower 25 cm")))
				{
					LevelNudgeCm = FMath::Max(LevelNudgeCm - 25, -600);
				}
				ImGui::SameLine();
				if (ColonyHud::Button(TEXT("Raise 25 cm")))
				{
					LevelNudgeCm = FMath::Min(LevelNudgeCm + 25, 600);
				}
				if (LevelNudgeCm != 0)
				{
					ImGui::SameLine();
					if (ColonyHud::Button(TEXT("Reset")))
					{
						LevelNudgeCm = 0;
					}
				}
				ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Drag from the height you want. Builders dig or fill it, about a second per quarter metre."));
			}
			else if (Tool == EOrderTool::AnimalZone)
			{
				ColonyHud::Title(TEXT("Animal zone"));
				ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Drag rectangles. Then pick the zone for animals in the Animals tab. Ring it with fence (Structure) and a fence gate to make a pen they can't leave."));
			}
			else if (Tool == EOrderTool::RoofArea || Tool == EOrderTool::NoRoofArea || Tool == EOrderTool::ClearRoofArea)
			{
				ColonyHud::Title(OrdToolLabel(Tool));
				ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Blue rings: a roof goes up there (builders, Construction work). Red rings: kept open, built roofs come off. Closed rooms are marked by themselves. A roof needs a wall or column within 6.9 m."));
			}
			else if (Tool == EOrderTool::LandingZone)
			{
				ColonyHud::Title(TEXT("Landing zone"));
				ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Drag rectangles on open, level ground. Your own craft (when the pads are taken), visitors' shuttles and goods from orbit come down in it. A gunship needs 14 x 12 m, a shuttle 12 x 6."));
			}
			else if (Tool != EOrderTool::None)
			{
				ColonyHud::Title(OrdToolLabel(Tool));
				ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Drag a rectangle on the ground. Right click or Esc puts it down."));
			}
			if (bMessage)
			{
				ColonyHud::TextColored(ColonyHud::Accent(), Message);
			}
			Grow();
		}
		ImGui::End();
	}
	BuildMenuRect = Menu;
	bBuildMenuShown = Menu.bIsValid;
	BarRect = Menu;
	bBarShown = Menu.bIsValid;
}
