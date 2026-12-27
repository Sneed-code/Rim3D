#include "WorldScreenSubsystem.h"

#include "Async/ParallelFor.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "TextureResource.h"

#include <imgui.h>

#include "ColonyHudStyle.h"

#include "FrameCost.h"
#include "OverseerSubsystem.h"
#include "SimSubsystem.h"
#include "TravelPanelSubsystem.h"

#include "ColonySim/Oil.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Economy.h"
#include "ColonySim/Railway.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Trains.h"
#include "ColonySim/World.h"
#include "ColonySim/WorldPicture.h"
#include "ColonySim/WorldRailMap.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace
{
	FAutoConsoleCommandWithWorldAndArgs GWorldScreenCommand(
		TEXT("World.Screen"), TEXT("World.Screen 0|1 closes or opens the world map screen (no argument toggles it)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (UWorldScreenSubsystem* Screen = World ? World->GetSubsystem<UWorldScreenSubsystem>() : nullptr)
			{
				Screen->SetOpen(Args.Num() > 0 ? FCString::Atoi(*Args[0]) != 0 : !Screen->IsOpen());
			}
		}));

	// ---- Hexagons ----------------------------------------------------------------------------------------------
	// Pointy-top hexagons one unit wide; row y's middles sit kWmRowStep apart, odd rows shifted half a unit right.
	constexpr float kWmRowStep = 0.8660254f;  // sqrt(3) / 2
	constexpr float kWmRadius = 0.5773503f;   // corner distance, 1 / sqrt(3)

	struct FWmHex
	{
		int32 X = -1;
		int32 Y = -1;
		float Dx = 0.0f;  // the point from the hexagon's middle, in hexagon widths
		float Dy = 0.0f;
	};

	float WmCentreX(int32 X, int32 Y)
	{
		return static_cast<float>(X) + 0.5f + ((Y & 1) != 0 ? 0.5f : 0.0f);
	}

	float WmCentreY(int32 Y)
	{
		return kWmRadius + static_cast<float>(Y) * kWmRowStep;
	}

	/** The hexagon holding map point (U, V) (hexagon widths from the map's top left); false off the map. */
	bool WmHexAt(int32 Width, int32 Height, float U, float V, FWmHex& Out)
	{
		const int32 Row0 = static_cast<int32>(std::floor((V - kWmRadius) / kWmRowStep));
		float Best = 1e9f;
		for (int32 Y = Row0; Y <= Row0 + 1; ++Y)
		{
			if (Y < 0 || Y >= Height)
			{
				continue;
			}
			const int32 X = static_cast<int32>(std::floor(U - ((Y & 1) != 0 ? 0.5f : 0.0f)));
			if (X < 0 || X >= Width)
			{
				continue;
			}
			const float Dx = U - WmCentreX(X, Y);
			const float Dy = V - WmCentreY(Y);
			const float D2 = Dx * Dx + Dy * Dy;
			if (D2 < Best)
			{
				Best = D2;
				Out.X = X;
				Out.Y = Y;
				Out.Dx = Dx;
				Out.Dy = Dy;
			}
		}
		if (Best > 1e8f)
		{
			return false;
		}
		// The nearest middle's hexagon holds every point nearer to it than to any other, except past the map's edge.
		const float Ax = std::fabs(Out.Dx);
		const float Ay = std::fabs(Out.Dy);
		return Ax <= 0.5f + 1e-4f && Ay <= kWmRadius * (1.0f - Ax) + 1e-4f;
	}

	/** The six corners of a hexagon on screen, its middle at C, Size wide (pointy top, clockwise from the top). */
	void WmCorners(const ImVec2& C, float Size, ImVec2 (&Out)[6])
	{
		const float R = kWmRadius * Size;
		const float Hw = 0.5f * Size;
		Out[0] = ImVec2(C.x, C.y - R);
		Out[1] = ImVec2(C.x + Hw, C.y - R * 0.5f);
		Out[2] = ImVec2(C.x + Hw, C.y + R * 0.5f);
		Out[3] = ImVec2(C.x, C.y + R);
		Out[4] = ImVec2(C.x - Hw, C.y + R * 0.5f);
		Out[5] = ImVec2(C.x - Hw, C.y - R * 0.5f);
	}

	// ---- Painting the map picture ---------------------------------------------------------------------------------

	/** Halves a BGRA picture, colour weighted by alpha (the map's ragged edge is see-through). */
	TArray<uint8> WmHalve(const TArray<uint8>& Src, int32 Width, int32 Height, int32& OutW, int32& OutH)
	{
		OutW = FMath::Max(1, Width / 2);
		OutH = FMath::Max(1, Height / 2);
		TArray<uint8> Out;
		Out.SetNumUninitialized(OutW * OutH * 4);
		for (int32 Y = 0; Y < OutH; ++Y)
		{
			for (int32 X = 0; X < OutW; ++X)
			{
				float Sum[3] = {0.0f, 0.0f, 0.0f};
				float AlphaSum = 0.0f;
				for (int32 Dy = 0; Dy < 2; ++Dy)
				{
					for (int32 Dx = 0; Dx < 2; ++Dx)
					{
						const uint8* P = &Src[(FMath::Min(Y * 2 + Dy, Height - 1) * Width + FMath::Min(X * 2 + Dx, Width - 1)) * 4];
						const float A = P[3] / 255.0f;
						Sum[0] += P[0] * A;
						Sum[1] += P[1] * A;
						Sum[2] += P[2] * A;
						AlphaSum += A;
					}
				}
				uint8* Q = &Out[(Y * OutW + X) * 4];
				for (int32 C = 0; C < 3; ++C)
				{
					Q[C] = AlphaSum > 0.0f ? static_cast<uint8>(FMath::Clamp(Sum[C] / AlphaSum, 0.0f, 255.0f)) : 0;
				}
				Q[3] = static_cast<uint8>(FMath::Clamp(AlphaSum / 4.0f * 255.0f + 0.5f, 0.0f, 255.0f));
			}
		}
		return Out;
	}

	UTexture2D* WmTexture(const TArray<uint8>& Bgra, int32 Width, int32 Height)
	{
		UTexture2D* Texture = UTexture2D::CreateTransient(Width, Height, PF_B8G8R8A8);
		FTexturePlatformData* Platform = Texture ? Texture->GetPlatformData() : nullptr;
		if (!Platform || Platform->Mips.IsEmpty())
		{
			return nullptr;
		}
		FTexture2DMipMap& Mip = Platform->Mips[0];
		void* Pixels = Mip.BulkData.Lock(LOCK_READ_WRITE);
		FMemory::Memcpy(Pixels, Bgra.GetData(), FMath::Min<int64>(Bgra.Num(), Mip.BulkData.GetBulkDataSize()));
		Mip.BulkData.Unlock();
		Texture->SRGB = true;
		Texture->Filter = TF_Bilinear;
		Texture->AddressX = TA_Clamp;
		Texture->AddressY = TA_Clamp;
		Texture->NeverStream = true;
		Texture->UpdateResource();
		return Texture;
	}

	ImU32 RoadColor(colony::RoadKind Kind)
	{
		switch (Kind)
		{
		case colony::RoadKind::Dirt: return IM_COL32(150, 100, 50, 255);
		case colony::RoadKind::Stone: return IM_COL32(90, 70, 50, 255);
		default: return IM_COL32(30, 25, 25, 255);
		}
	}

	/** The sides of a tile `IsSide` says yes to, in words: "north, south-east". Directions as World::kNeighbourDx/Dy. */
	template <typename TSide>
	FString WmSides(const TSide& IsSide)
	{
		static const TCHAR* const Names[8] = {TEXT("north"), TEXT("north-east"), TEXT("east"), TEXT("south-east"),
			TEXT("south"), TEXT("south-west"), TEXT("west"), TEXT("north-west")};
		FString Out;
		for (int32 Dir = 0; Dir < 8; ++Dir)
		{
			if (IsSide(Dir))
			{
				Out += (Out.IsEmpty() ? TEXT("") : TEXT(", "));
				Out += Names[Dir];
			}
		}
		return Out;
	}

	FString Words(const std::string& DefName)
	{
		// "TemperateForest" -> "temperate forest".
		FString Out;
		for (const char C : DefName)
		{
			if (std::isupper(static_cast<unsigned char>(C)) && !Out.IsEmpty())
			{
				Out.AppendChar(TEXT(' '));
			}
			Out.AppendChar(static_cast<TCHAR>(std::tolower(static_cast<unsigned char>(C))));
		}
		return Out;
	}

	FString HillsWords(colony::Hilliness H)
	{
		switch (H)
		{
		case colony::Hilliness::Flat: return TEXT("flat");
		case colony::Hilliness::SmallHills: return TEXT("small hills");
		case colony::Hilliness::LargeHills: return TEXT("large hills");
		case colony::Hilliness::Mountainous: return TEXT("mountainous");
		default: return TEXT("impassable mountains");
		}
	}

	void WText(const FString& Text)
	{
		const FTCHARToUTF8 Utf8(*Text);
		ImGui::TextUnformatted(Utf8.Get(), Utf8.Get() + Utf8.Length());
	}
}

void UWorldScreenSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<USimSubsystem>();
}

bool UWorldScreenSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UWorldScreenSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWorldScreenSubsystem, STATGROUP_Tickables);
}

USimSubsystem* UWorldScreenSubsystem::GetBridge() const
{
	UWorld* World = GetWorld();
	return World ? World->GetSubsystem<USimSubsystem>() : nullptr;
}

void UWorldScreenSubsystem::SetOpen(bool bNewOpen)
{
	bOpen = bNewOpen;
}

void UWorldScreenSubsystem::SetNewGame(const TArray<FString>& Biomes)
{
	NewGameBiomes = Biomes;
	bNewGame = Biomes.Num() > 0;
	bLanded = false;
	bCancelled = false;
	bPickOnOpen = bNewGame;
	bKeepIfSameTile = false;
}

void UWorldScreenSubsystem::ReopenNewGame(const TArray<FString>& Biomes)
{
	SetNewGame(Biomes);
	const USimSubsystem* Bridge = GetBridge();
	const colony::World* Own = Bridge && Bridge->GetSim() ? Bridge->GetSim()->world() : nullptr;
	if (Own && !Own->empty())
	{
		bPreview = false;
		Preview.reset();
		Selected = Own->startTile();
		bKeepIfSameTile = true;
	}
	bOpen = true;
}

bool UWorldScreenSubsystem::ConsumeLanding()
{
	const bool bWas = bLanded;
	bLanded = false;
	return bWas;
}

bool UWorldScreenSubsystem::ConsumeCancel()
{
	const bool bWas = bCancelled;
	bCancelled = false;
	return bWas;
}

bool UWorldScreenSubsystem::NewGameAllows(const colony::World& World, int32 Tile) const
{
	if (!bNewGame)
	{
		return true;
	}
	const colony::WorldTile& T = World.tile(Tile);
	return T.biome != colony::kNoBiome && NewGameBiomes.Contains(FString(UTF8_TO_TCHAR(World.biomeName(T).c_str())));
}

bool UWorldScreenSubsystem::PickRandomSite()
{
	const colony::World* World = GetShownWorld();
	if (!World)
	{
		return false;
	}
	TArray<int32> Good;
	for (int32 Tile = 0; Tile < World->tileCount(); ++Tile)
	{
		if (World->canStartAt(Tile) && NewGameAllows(*World, Tile))
		{
			Good.Add(Tile);
		}
	}
	return Good.Num() > 0 && SelectTile(Good[FMath::RandRange(0, Good.Num() - 1)]);
}

const colony::World* UWorldScreenSubsystem::GetShownWorld() const
{
	const USimSubsystem* Bridge = GetBridge();
	const colony::World* Shown = nullptr;
	if (!bPreview && Bridge && Bridge->GetColonySim())
	{
		Shown = Bridge->GetColonySim()->world();  // the colony's, also while another map is looked at
	}
	else if (Preview)
	{
		Shown = &*Preview;
	}
	return Shown && !Shown->empty() ? Shown : nullptr;
}

void UWorldScreenSubsystem::MakeWorld(int32 NewSeed)
{
	const USimSubsystem* Bridge = GetBridge();
	Selected = -1;
	MapZoom = 1.0f;
	MapViewCentre = FVector2D(-1.0, -1.0);
	Seed = NewSeed;
	SeedInput = NewSeed;
	bPreview = true;
	Preview.reset();
	if (Bridge && Bridge->GetDefs())
	{
		Preview = colony::World::generate(*Bridge->GetDefs(), static_cast<uint64>(NewSeed));
	}
}

bool UWorldScreenSubsystem::SelectTile(int32 Tile)
{
	const colony::World* World = GetShownWorld();
	if (!World || Tile < 0 || Tile >= World->tileCount())
	{
		return false;
	}
	Selected = Tile;
	++Stats.TilesPicked;
	return true;
}

int32 UWorldScreenSubsystem::TileAt(const colony::World& World, float MapLeft, float MapTop, float TileSize, float X, float Y)
{
	if (TileSize <= 0.0f || World.empty())
	{
		return -1;
	}
	FWmHex Hex;
	if (!WmHexAt(World.width(), World.height(), (X - MapLeft) / TileSize, (Y - MapTop) / TileSize, Hex))
	{
		return -1;
	}
	return World.index(Hex.X, Hex.Y);
}

FVector2D UWorldScreenSubsystem::TileCentre(const colony::World& World, float MapLeft, float MapTop, float TileSize, int32 Tile)
{
	if (World.empty() || Tile < 0 || Tile >= World.tileCount())
	{
		return FVector2D(MapLeft, MapTop);
	}
	const int32 X = World.tileX(Tile);
	const int32 Y = World.tileY(Tile);
	return FVector2D(MapLeft + WmCentreX(X, Y) * TileSize, MapTop + WmCentreY(Y) * TileSize);
}

FVector2D UWorldScreenSubsystem::MapSizeInTiles(const colony::World& World)
{
	if (World.empty())
	{
		return FVector2D(1.0, 1.0);
	}
	return FVector2D(World.width() + 0.5, 2.0 * kWmRadius + (World.height() - 1) * kWmRowStep);
}

void UWorldScreenSubsystem::BuildMapPicture(const colony::World& World)
{
	FString Key = FString::Printf(TEXT("%llu %d %d %d %d|"), static_cast<unsigned long long>(World.seed()), World.generator(), World.width(), World.height(), bNewGame ? 1 : 0);
	if (bNewGame)
	{
		Key += FString::Join(NewGameBiomes, TEXT(","));
	}
	if (Key == MapPictureKey && MapPictures.Num() > 0)
	{
		return;
	}
	MapPictureKey = Key;
	MapPictures.Reset();

	// Pixels per hexagon width: about 4800 pixels across the map, from 12 to 48 a hexagon, no side over 8192.
	const FVector2D Units = MapSizeInTiles(World);
	int32 PerHex = FMath::Clamp(static_cast<int32>(4800.0 / Units.X), 12, 48);
	while (PerHex > 8 && (Units.X * PerHex > 8192.0 || Units.Y * PerHex > 8192.0))
	{
		--PerHex;
	}

	// The sim's own painter (simrun --world draws the same): coasts, relief, climates, rivers and the hexagon grid.
	colony::WorldPicture Painter(World, PerHex);
	const int32 PicW = Painter.width();
	const int32 PicH = Painter.height();
	TArray<uint8> Dim;  // a new game's tiles that can't be settled yet: greyed, so the open land stands out
	if (bNewGame)
	{
		Dim.SetNumZeroed(World.tileCount());
		for (int32 Tile = 0; Tile < World.tileCount(); ++Tile)
		{
			Dim[Tile] = !World.tile(Tile).water && !NewGameAllows(World, Tile) ? 1 : 0;
		}
	}
	TArray<uint8> Pixels;
	Pixels.SetNumZeroed(PicW * PicH * 4);
	ParallelFor(PicH, [&Painter](int32 Row) { Painter.liftRow(Row); });
	ParallelFor(PicH, [&Painter, &Pixels, &Dim, PicW](int32 Row)
	{
		Painter.paintRow(Row, &Pixels[Row * PicW * 4], Dim.Num() > 0 ? Dim.GetData() : nullptr);
	});

	// The picture and its halves (each level is drawn when it is at least as big on screen: sharp, no shimmer).
	int32 LevelW = PicW;
	int32 LevelH = PicH;
	for (int32 Level = 0; Level < 4 && LevelW >= 64 && LevelH >= 32; ++Level)
	{
		if (UTexture2D* Texture = WmTexture(Pixels, LevelW, LevelH))
		{
			MapPictures.Add(Texture);
		}
		int32 HalfW = 0;
		int32 HalfH = 0;
		Pixels = WmHalve(Pixels, LevelW, LevelH, HalfW, HalfH);
		LevelW = HalfW;
		LevelH = HalfH;
	}
	UE_LOG(LogTemp, Display, TEXT("World map picture: %d x %d (%d px a hexagon), %d levels"), PicW, PicH, PerHex, MapPictures.Num());
}

FString UWorldScreenSubsystem::WhyNotStart(int32 Tile) const
{
	const colony::World* World = GetShownWorld();
	if (!World || Tile < 0 || Tile >= World->tileCount())
	{
		return TEXT("No tile is picked.");
	}
	if (World->canStartAt(Tile) && !NewGameAllows(*World, Tile))
	{
		return TEXT("Only tropical land can be settled for now: the other biomes are not finished yet.");
	}
	if (World->canStartAt(Tile))
	{
		return FString();
	}
	const colony::WorldTile& T = World->tile(Tile);
	if (T.water || T.biome == colony::kNoBiome)
	{
		return TEXT("A colony can't start on water.");
	}
	if (T.hilliness == colony::Hilliness::Impassable)
	{
		return TEXT("Impassable mountains.");
	}
	if (T.settlement != colony::kNoSettlement)
	{
		return TEXT("A settlement is already here.");
	}
	if (const int32 Near = World->nearSettlement(Tile); Near >= 0)
	{
		return FString::Printf(TEXT("Too close to %s: a colony must be at least 2 tiles from a settlement."),
			*FString(UTF8_TO_TCHAR(World->settlements()[static_cast<size_t>(Near)].name.c_str())));
	}
	return TEXT("Too steep for a colony.");
}

bool UWorldScreenSubsystem::IsRazed(int32 Tile) const
{
	// Only on the colony's own world: a preview world for a new game has nothing razed.
	const USimSubsystem* Bridge = GetBridge();
	const colony::Sim* Colony = Bridge ? Bridge->GetColonySim() : nullptr;
	const colony::World* Shown = GetShownWorld();
	return !bPreview && Colony && Colony->world() && Shown && Colony->world()->seed() == Shown->seed() && Colony->settlementRazed(Tile);
}

TArray<FString> UWorldScreenSubsystem::DescribeTile(int32 Tile) const
{
	TArray<FString> Lines;
	const colony::World* World = GetShownWorld();
	if (!World || Tile < 0 || Tile >= World->tileCount())
	{
		return Lines;
	}
	const colony::WorldTile& T = World->tile(Tile);
	Lines.Add(FString::Printf(TEXT("Tile %d (%d, %d)"), Tile, World->tileX(Tile), World->tileY(Tile)));
	if (T.biome == colony::kNoBiome)
	{
		Lines.Add(TEXT("Biome: open water"));
	}
	else
	{
		Lines.Add(FString::Printf(TEXT("Biome: %s%s"), *Words(World->biomeName(T)), T.water ? TEXT(" (frozen water)") : TEXT("")));
	}
	if (!T.water)
	{
		Lines.Add(FString::Printf(TEXT("Terrain: %s"), *HillsWords(T.hilliness)));
	}
	Lines.Add(FString::Printf(TEXT("Elevation: %d m"), static_cast<int32>(T.elevation)));
	Lines.Add(FString::Printf(TEXT("Temperature: %.1f C a year"), T.temperature));
	Lines.Add(FString::Printf(TEXT("Rainfall: %.0f mm a year"), T.rainfall));
	if (T.river != colony::RiverSize::None)
	{
		const FString Flows = T.riverFlowsTo < 8 ? WmSides([&T](int32 Dir) { return Dir == T.riverFlowsTo; }) : FString();
		Lines.Add(FString::Printf(TEXT("River: %s%s"), *Words(colony::riverSizeName(T.river)),
			Flows.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(", flows %s"), *Flows)));
	}
	if (!T.water)
	{
		const colony::WorldSite Site = World->siteFor(Tile);
		const FString Shores = WmSides([&Site](int32 Dir) { return Site.waterEdges[static_cast<size_t>(Dir)]; });
		if (!Shores.IsEmpty())
		{
			Lines.Add(FString::Printf(TEXT("Water to the: %s"), *Shores));
		}
	}
	if (T.road != colony::RoadKind::None)
	{
		Lines.Add(FString::Printf(TEXT("Road: %s"), UTF8_TO_TCHAR(colony::roadKindName(T.road))));
	}
	if (const USimSubsystem* const OilBridge = GetBridge(); OilBridge && OilBridge->GetSim() && colony::oilFieldOnTile(*World, OilBridge->GetSim()->defs(), Tile))
	{
		Lines.Add(TEXT("Oil field: three tar patches"));
	}
	if (T.rail)
	{
		const auto Stop = std::find_if(World->railStops().begin(), World->railStops().end(), [Tile](const colony::WorldRailStop& S) { return S.tile == Tile; });
		Lines.Add(Stop == World->railStops().end() ? TEXT("Railway: runs through, no stop")
			: Stop->city ? TEXT("Railway: the main station") : TEXT("Railway: a station"));
		if (Stop != World->railStops().end() && Stop->port)
		{
			Lines.Add(TEXT("Port: ships and trains meet here"));
		}
	}
	if (T.settlement != colony::kNoSettlement)
	{
		const colony::WorldSettlement& S = World->settlements()[static_cast<size_t>(T.settlement)];
		const USimSubsystem* const Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
		const colony::Sim* const Colony = Bridge ? Bridge->GetColonySim() : nullptr;
		const std::string Name = Colony && Colony->world() == World ? Colony->placeName(Tile) : S.name;  // the big city has its own name
		Lines.Add(FString::Printf(TEXT("Settlement: %s (%s)%s"), UTF8_TO_TCHAR(Name.c_str()), *Words(S.faction),
			IsRazed(Tile) ? TEXT(", ruins: your colony took it") : TEXT("")));
		// What to bring there and what to fetch (docs/design/economy.md).
		const colony::Economy* const Economy = Colony && Colony->world() == World ? Colony->economy() : nullptr;
		if (const int Market = Economy ? Economy->townAt(Tile) : -1; Market >= 0)
		{
			for (const colony::Economy::Tip& Tip : Economy->tips(Market, 5))
			{
				Lines.Add(FString::Printf(TEXT("%s: %s, %.0f%% %s usual (%s)"), Tip.arrow > 0 ? TEXT("Dear here") : TEXT("Cheap here"), UTF8_TO_TCHAR(Tip.label.c_str()),
					FMath::Abs(Tip.factor - 1.0f) * 100.0f, Tip.arrow > 0 ? TEXT("over") : TEXT("under"), UTF8_TO_TCHAR(Tip.reason.c_str())));
			}
			for (const std::string& Load : Economy->coming(Market))
			{
				Lines.Add(FString::Printf(TEXT("On the way: %s"), UTF8_TO_TCHAR(Load.c_str())));
			}
		}
	}
	// Goods on this very tile (docs/design/convoys.md).
	if (const colony::Economy* const Goods = Colony && Colony->world() == World ? Colony->economy() : nullptr)
	{
		for (const colony::EconomyFreight& Load : Goods->state().freight)
		{
			const std::vector<int>& Way = Goods->route(Load.from, Load.to, Load.train);
			const int Place = Goods->placeOf(Load, Colony->time().seconds);
			if (Load.id == 0 || Place < 0 || static_cast<size_t>(Place) >= Way.size() || (Load.held >= 0 ? Load.held : Way[static_cast<size_t>(Place)]) != Tile)
			{
				continue;
			}
			FString What;
			for (const std::pair<std::int32_t, float>& Good : Load.goods)
			{
				const size_t Id = static_cast<size_t>(Good.first);
				What += (What.IsEmpty() ? TEXT("") : TEXT(", ")) + FString(Id < Goods->rules().goods.size() ? UTF8_TO_TCHAR(Goods->rules().goods[Id].label.c_str()) : TEXT(""));
			}
			Lines.Add(FString::Printf(TEXT("%s here now: %s, from %s to %s%s"), Load.train ? TEXT("Goods train") : TEXT("Goods wagons"), *What,
				UTF8_TO_TCHAR(Goods->townName(Load.from).c_str()), UTF8_TO_TCHAR(Goods->townName(Load.to).c_str()), Load.guarded ? TEXT(" (you guard it)") : TEXT("")));
		}
	}
	return Lines;
}

bool UWorldScreenSubsystem::StartHere()
{
	USimSubsystem* Bridge = GetBridge();
	const colony::World* World = GetShownWorld();
	if (!Bridge || !World || Selected < 0 || !World->canStartAt(Selected) || !NewGameAllows(*World, Selected))
	{
		return false;
	}
	if (bNewGame && bKeepIfSameTile && !bPreview && Bridge->GetSim() && Bridge->GetSim()->world() == World && World->startTile() == Selected)
	{
		// The colony behind the character screens is already on this tile: back to it as it was.
		bOpen = false;
		bNewGame = false;
		bKeepIfSameTile = false;
		bLanded = true;
		UE_LOG(LogTemp, Display, TEXT("World screen: landed on the same site again; the colony made for it is kept"));
		return true;
	}
	bKeepIfSameTile = false;
	FSimStartOptions Options = Bridge->GetStartOptions();
	Options.bWorld = true;
	Options.WorldSeed = World->seed();
	Options.WorldGenerator = World->generator();
	Options.WorldWidth = World->width();
	Options.WorldHeight = World->height();
	Options.WorldStartTile = Selected;
	if (Options.Scenario.IsEmpty())
	{
		Options.Scenario = TEXT("Crashlanded");
	}
	const int32 Wanted = Selected;
	// A new game waits paused at its first second for the character screen (its edits are refused once it has run).
	if (bNewGame)
	{
		Bridge->SetSpeed(0);
	}
	Bridge->StartSim(Options);
	const colony::World* Made = Bridge->GetSim() ? Bridge->GetSim()->world() : nullptr;
	if (!Made || Made->startTile() != Wanted)
	{
		return false;
	}
	// The sim's world is now the one on screen; the picked tile stays so the colony's tile is marked.
	bPreview = false;
	Preview.reset();
	SimGeneration = Bridge->GetSimGeneration();
	ShownColony = Bridge->GetColonySim();
	ShownViewedTile = Bridge->GetViewedTile();
	bOpen = false;
	++Stats.ColoniesStarted;
	if (bNewGame)
	{
		bNewGame = false;
		bLanded = true;
	}
	return true;
}

void UWorldScreenSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("world screen");
	Super::Tick(DeltaTime);
	USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim())
	{
		return;
	}
	if (SimGeneration != Bridge->GetSimGeneration())
	{
		SimGeneration = Bridge->GetSimGeneration();
		const bool bOnlyLooking = !bPreview && Bridge->GetColonySim() == ShownColony && Bridge->GetViewedTile() != ShownViewedTile;
		ShownColony = Bridge->GetColonySim();
		ShownViewedTile = Bridge->GetViewedTile();
		if (!bOnlyLooking)
		{
			// The sim was replaced (new start, load): show its world, or a preview of the same seed without one. (Looking at
			// another map of the same colony, UTravelPanelSubsystem::LookAt, leaves the world as it is.)
			const colony::World* SimWorld = Bridge->GetColonySim() ? Bridge->GetColonySim()->world() : nullptr;
			bPreview = !SimWorld || SimWorld->empty();
			Preview.reset();
			Selected = SimWorld ? SimWorld->startTile() : -1;
			if (bPreview)
			{
				MakeWorld(static_cast<int32>(Bridge->GetStartOptions().Seed & 0x7fffffff));
			}
		}
	}
	else if (bPreview && !Preview && Bridge->GetDefs())
	{
		MakeWorld(Seed);
	}
	const UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>();
	if (!bOpen && !(Overseer && Overseer->IsOverseerActive()))
	{
		return;
	}
	DrawScreen(*Bridge);
}

void UWorldScreenSubsystem::DrawScreen(USimSubsystem& Bridge)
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
	const float Scale = FMath::Clamp(Viewport->Size.y / 1080.0f, 1.0f, 2.0f);
	ColonyHud::ApplyFrameStyle(Scale);
	const float Margin = 12.0f * Scale;

	ImGuiIO& IO = ImGui::GetIO();
	if (!bNewGame && !IO.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_M, false))
	{
		bOpen = !bOpen;
	}
	if (bOpen && !IO.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Escape, false))
	{
		bOpen = false;
		if (bNewGame)
		{
			bNewGame = false;
			bCancelled = true;
		}
	}
	// Opened from the bottom bar's World tab (UColonyHudSubsystem) or the M key.
	if (!bOpen)
	{
		return;
	}

	const colony::World* World = GetShownWorld();
	if (bNewGame && bPickOnOpen && World)
	{
		// The landing map opens with a random valid site already picked (not landed: the player can click elsewhere).
		bPickOnOpen = false;
		if (Selected < 0 || WhyNotStart(Selected).Len() > 0)
		{
			PickRandomSite();
		}
	}
	if (bNewGame && Selected >= 0 && WhyNotStart(Selected).IsEmpty() && ColonyHud::EnterPressed())
	{
		StartHere();
		return;
	}
	ImGui::SetNextWindowPos(Viewport->Pos, ImGuiCond_Always);
	ImGui::SetNextWindowSize(Viewport->Size, ImGuiCond_Always);
	// Opaque while picking a landing site: whatever stands behind (the title's ship, a half-made colony) is not shown
	// through it (sneed 2026-11-30: going back to the map showed Unreal's empty default view behind it).
	ImGui::SetNextWindowBgAlpha(bNewGame ? 1.0f : 0.96f);
	const ImGuiWindowFlags Flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
		ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
	if (ImGui::Begin("##WorldScreen", nullptr, Flags))
	{
		const float PanelWidth = 360.0f * Scale;
		if (bNewGame)
		{
			// The new game's second step (docs/design/new-game.md): pick where the shuttle comes down.
			if (ImGui::Button("Back"))
			{
				bOpen = false;
				bNewGame = false;
				bCancelled = true;
			}
			ImGui::SameLine();
			ImGui::TextColored(ColonyHud::Accent(), "Choose your landing site");
			ImGui::SameLine();
			ImGui::TextColored(ColonyHud::TextDim(), "(Scenario  >  Landing site  >  People)");
			ImGui::SameLine();
			if (ImGui::Button("Pick a random site"))
			{
				PickRandomSite();
			}
		}
		else
		{
			ImGui::TextUnformatted("World map");
			ImGui::SameLine();
			if (ImGui::Button("Close"))
			{
				bOpen = false;
			}
		}
		ImGui::SameLine();
		ImGui::SetNextItemWidth(110.0f * Scale);
		ImGui::InputInt("##seed", &SeedInput, 0, 0);
		ImGui::SameLine();
		if (ImGui::Button("Make world"))
		{
			MakeWorld(FMath::Max(SeedInput, 1));
			World = GetShownWorld();
		}
		ImGui::SameLine();
		ImGui::TextUnformatted(bPreview ? "(preview - the colony is not on it yet)" : "(the colony's world)");

		const ImVec2 Origin = ImGui::GetCursorScreenPos();
		const float MapW = FMath::Max(1.0f, Viewport->Pos.x + Viewport->Size.x - PanelWidth - Margin - Origin.x);
		const float MapH = FMath::Max(1.0f, Viewport->Pos.y + Viewport->Size.y - Margin - Origin.y);
		Stats.TilesDrawn = 0;
		if (!World)
		{
			ImGui::TextUnformatted("No world: the data folder has no WorldGen def.");
		}
		else
		{
			BuildMapPicture(*World);
			ImDrawList* Draw = ImGui::GetWindowDrawList();
			const ImVec2 ViewMin = Origin;
			const ImVec2 ViewMax(Origin.x + MapW, Origin.y + MapH);

			// The view: zoom 1 fits the whole map; the middle of the view is a map point (hexagon widths), kept so the map
			// never slides off.
			const FVector2D Units = MapSizeInTiles(*World);
			const float FitSize = std::min(MapW / static_cast<float>(Units.X), MapH / static_cast<float>(Units.Y));
			MapZoom = FMath::Clamp(MapZoom, 1.0f, 8.0f);
			float TileSize = FitSize * MapZoom;
			const auto ClampView = [&]()
			{
				const double HalfW = MapW * 0.5 / TileSize;
				const double HalfH = MapH * 0.5 / TileSize;
				MapViewCentre.X = Units.X <= 2.0 * HalfW ? Units.X * 0.5 : FMath::Clamp(MapViewCentre.X, HalfW, Units.X - HalfW);
				MapViewCentre.Y = Units.Y <= 2.0 * HalfH ? Units.Y * 0.5 : FMath::Clamp(MapViewCentre.Y, HalfH, Units.Y - HalfH);
			};
			if (MapViewCentre.X < 0.0)
			{
				MapViewCentre = Units * 0.5;
			}
			ClampView();

			// The map takes the mouse: the wheel zooms at the pointer, dragging (any button) moves it, a click picks.
			ImGui::SetCursorScreenPos(ViewMin);
			const bool bMapClicked = ImGui::InvisibleButton("##map", ImVec2(MapW, MapH),
				ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
			const bool bMapHovered = ImGui::IsItemHovered();
			const bool bMapActive = ImGui::IsItemActive();
			const ImVec2 Mouse = ImGui::GetMousePos();
			if (bMapHovered && IO.MouseWheel != 0.0f)
			{
				const double PointerU = MapViewCentre.X + (Mouse.x - (ViewMin.x + MapW * 0.5f)) / TileSize;
				const double PointerV = MapViewCentre.Y + (Mouse.y - (ViewMin.y + MapH * 0.5f)) / TileSize;
				MapZoom = FMath::Clamp(MapZoom * FMath::Pow(1.2f, IO.MouseWheel), 1.0f, 8.0f);
				TileSize = FitSize * MapZoom;
				MapViewCentre.X = PointerU - (Mouse.x - (ViewMin.x + MapW * 0.5f)) / TileSize;
				MapViewCentre.Y = PointerV - (Mouse.y - (ViewMin.y + MapH * 0.5f)) / TileSize;
				ClampView();
			}
			if (ImGui::IsItemActivated())
			{
				bMapDragged = false;
			}
			if (bMapActive && (ImGui::IsMouseDragging(ImGuiMouseButton_Left, 4.0f) || ImGui::IsMouseDragging(ImGuiMouseButton_Right, 2.0f) ||
				ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 2.0f)))
			{
				bMapDragged = true;
				MapViewCentre.X -= IO.MouseDelta.x / TileSize;
				MapViewCentre.Y -= IO.MouseDelta.y / TileSize;
				ClampView();
			}
			const float Left = ViewMin.x + MapW * 0.5f - static_cast<float>(MapViewCentre.X) * TileSize;
			const float Top = ViewMin.y + MapH * 0.5f - static_cast<float>(MapViewCentre.Y) * TileSize;
			const auto Center = [&](int32 Tile)
			{
				const FVector2D C = TileCentre(*World, Left, Top, TileSize, Tile);
				return ImVec2(static_cast<float>(C.X), static_cast<float>(C.Y));
			};
			const int32 Hover = bMapHovered ? TileAt(*World, Left, Top, TileSize, Mouse.x, Mouse.y) : -1;
			if (Hover >= 0 && bMapClicked && ImGui::IsMouseReleased(ImGuiMouseButton_Left) && !bMapDragged)
			{
				SelectTile(Hover);
			}

			Draw->PushClipRect(ViewMin, ViewMax, true);
			Draw->AddRectFilled(ViewMin, ViewMax, IM_COL32(6, 10, 16, 255));
			const float PicW = static_cast<float>(Units.X) * TileSize;
			const float PicH = static_cast<float>(Units.Y) * TileSize;
			if (MapPictures.Num() > 0)
			{
				// The smallest level still at least as wide as it is drawn.
				int32 Level = 0;
				while (Level + 1 < MapPictures.Num() && MapPictures[Level + 1] && static_cast<float>(MapPictures[Level + 1]->GetSizeX()) >= PicW)
				{
					++Level;
				}
				if (UTexture2D* Picture = MapPictures[Level])
				{
					Draw->AddImage(ImTextureRef(Picture), ImVec2(Left, Top), ImVec2(Left + PicW, Top + PicH));
				}
			}

			// Which hexagons are on screen (all of them at zoom 1: the smoke test counts them).
			const auto OnScreen = [&](const ImVec2& C)
			{
				return C.x >= ViewMin.x - TileSize && C.x <= ViewMax.x + TileSize && C.y >= ViewMin.y - TileSize && C.y <= ViewMax.y + TileSize;
			};
			const bool bCrispGrid = MapPictures.Num() > 0 && TileSize > static_cast<float>(MapPictures[0]->GetSizeX()) / static_cast<float>(Units.X) * 1.4f;
			ImVec2 Corners[6];
			for (int32 Tile = 0; Tile < World->tileCount(); ++Tile)
			{
				const ImVec2 C = Center(Tile);
				if (!OnScreen(C))
				{
					continue;
				}
				++Stats.TilesDrawn;
				if (bCrispGrid)
				{
					// Zoomed in past the picture's own detail: draw the grid sharp over it.
					WmCorners(C, TileSize, Corners);
					Draw->AddPolyline(Corners, 6, IM_COL32(0, 0, 0, 46), 1.0f, ImDrawFlags_Closed);
				}
			}

			// Roads: smooth curves through the hexagons' middles (not across the wrap). A tile two roads meet in bends them
			// into each other; at an end or a crossing they run straight to its middle. Rivers are in the picture.
			const auto Mid = [](const ImVec2& A, const ImVec2& B) { return ImVec2((A.x + B.x) * 0.5f, (A.y + B.y) * 0.5f); };
			struct FWmJoin
			{
				int32 Count = 0;
				int32 Other[2] = {-1, -1};
				colony::RoadKind Kind = colony::RoadKind::None;
			};
			TMap<int32, FWmJoin> Joins;
			for (const colony::WorldRoad& Road : World->roads())
			{
				if (std::abs(World->tileX(Road.tileA) - World->tileX(Road.tileB)) > 1)
				{
					continue;
				}
				for (int32 End = 0; End < 2; ++End)
				{
					FWmJoin& Join = Joins.FindOrAdd(End == 0 ? Road.tileA : Road.tileB);
					if (Join.Count < 2)
					{
						Join.Other[Join.Count] = End == 0 ? Road.tileB : Road.tileA;
					}
					++Join.Count;
					Join.Kind = FMath::Max(Join.Kind, Road.kind);
				}
			}
			const float RoadThick = FMath::Max(1.0f, TileSize * 0.06f);
			for (int32 Pass = 0; Pass < 2; ++Pass)  // the dark edges first, so no road is cut by another's
			{
				for (const TPair<int32, FWmJoin>& Item : Joins)
				{
					const ImVec2 C = Center(Item.Key);
					if (!OnScreen(C))
					{
						continue;
					}
					const FWmJoin& Join = Item.Value;
					const ImU32 Ink = Pass == 0 ? IM_COL32(20, 14, 10, 120) : RoadColor(Join.Kind);
					const float Thick = Pass == 0 ? RoadThick + 1.5f : RoadThick;
					if (Join.Count == 2)
					{
						Draw->AddBezierQuadratic(Mid(C, Center(Join.Other[0])), C, Mid(C, Center(Join.Other[1])), Ink, Thick, 8);
					}
					else if (Join.Count == 1)
					{
						Draw->AddLine(C, Mid(C, Center(Join.Other[0])), Ink, Thick);
					}
				}
				for (const colony::WorldRoad& Road : World->roads())
				{
					if (std::abs(World->tileX(Road.tileA) - World->tileX(Road.tileB)) > 1)
					{
						continue;
					}
					const ImVec2 A = Center(Road.tileA);
					const ImVec2 B = Center(Road.tileB);
					if (!OnScreen(A) && !OnScreen(B))
					{
						continue;
					}
					const ImU32 Ink = Pass == 0 ? IM_COL32(20, 14, 10, 120) : RoadColor(Road.kind);
					const float Thick = Pass == 0 ? RoadThick + 1.5f : RoadThick;
					if (Joins[Road.tileA].Count > 2)
					{
						Draw->AddLine(A, Mid(A, B), Ink, Thick);
					}
					if (Joins[Road.tileB].Count > 2)
					{
						Draw->AddLine(B, Mid(A, B), Ink, Thick);
					}
				}
			}
			// The railway: a dark line with light gaps, as maps draw them, bent through the hexagons beside the road.
			{
				const std::vector<std::vector<colony::WorldRailPoint>> Rails = colony::worldRailCurves(*World);
				const auto At = [&](const colony::WorldRailPoint& P) { return ImVec2(Left + P.x * TileSize, Top + P.y * TileSize); };
				const float RailThick = FMath::Max(2.5f, TileSize * 0.10f);
				for (int32 Pass = 0; Pass < 2; ++Pass)
				{
					for (const std::vector<colony::WorldRailPoint>& Line : Rails)
					{
						if (!OnScreen(At(Line.front())) && !OnScreen(At(Line.back())))
						{
							continue;
						}
						for (size_t I = 0; I + 1 < Line.size(); ++I)
						{
							if (Pass == 0)
							{
								Draw->AddLine(At(Line[I]), At(Line[I + 1]), IM_COL32(16, 16, 20, 255), RailThick);
							}
							else if ((I & 1) == 0)
							{
								Draw->AddLine(At(Line[I]), At(Line[I + 1]), IM_COL32(236, 232, 220, 255), RailThick * 0.42f);
							}
						}
					}
				}
				// Trains on their way, where the timetable has them (TrainSystem uses the same one).
				const USimSubsystem* const Trips = GetBridge();
				if (!bPreview && !bNewGame && Trips && Trips->GetSim() && Trips->GetSim()->world() == World && TileSize > 10.0f * Scale)
				{
					if (!RailTimes.IsValid() || RailTimesOf != World || RailTimesGeneration != SimGeneration)
					{
						RailTimes = MakeShared<colony::RailTimetable>(*World, colony::RailRules::read(Trips->GetSim()->defs()));
						RailTimesOf = World;
						RailTimesGeneration = SimGeneration;
					}
					std::vector<colony::RailTimetable::OnMap> Running;
					RailTimes->onMap(Trips->GetSim()->time().steps, Running);
					for (const colony::RailTimetable::OnMap& Train : Running)
					{
						const colony::WorldRailPoint A = colony::worldRailSign(*World, Train.tileA);
						const colony::WorldRailPoint B = colony::worldRailSign(*World, Train.tileB);
						const ImVec2 C = At(colony::WorldRailPoint{A.x + (B.x - A.x) * Train.share, A.y + (B.y - A.y) * Train.share});
						if (std::fabs(A.x - B.x) <= 1.5f && OnScreen(C))
						{
							Draw->AddCircleFilled(C, RailThick * 0.95f, IM_COL32(16, 16, 20, 255));
							Draw->AddCircleFilled(C, RailThick * 0.60f, IM_COL32(150, 28, 34, 255));
						}
					}
				}
			}
			// Settlements: a dark-ringed red marker with a light middle; named once there is room.
			const bool bNames = TileSize >= 30.0f * Scale;
			// Goods between the towns nearby (docs/design/convoys.md): where to go to meet them. Gold: the colony guards it.
			if (const colony::Economy* const Goods = Bridge.GetColonySim() && Bridge.GetColonySim()->world() == World ? Bridge.GetColonySim()->economy() : nullptr;
				Goods && World->startTile() >= 0 && TileSize >= 5.0f)
			{
				for (const colony::EconomyFreight& Load : Goods->state().freight)
				{
					const std::vector<int>& Way = Goods->route(Load.from, Load.to, Load.train);
					const int Place = Goods->placeOf(Load, Bridge.GetGameSeconds());
					if (Load.id == 0 || Place < 0 || static_cast<size_t>(Place) >= Way.size())
					{
						continue;
					}
					const int32 Tile = Load.held >= 0 ? Load.held : Way[static_cast<size_t>(Place)];
					const ImVec2 C = Center(Tile);
					const ImVec2 Home = Center(World->startTile());
					if (!OnScreen(C) || FMath::Square(C.x - Home.x) + FMath::Square(C.y - Home.y) > FMath::Square(TileSize * 20.0f))
					{
						continue;
					}
					// A cart seen from the side: a box on two wheels, a train's on three.
					const float Half = FMath::Clamp(TileSize * 0.15f, 3.0f, 14.0f);
					const ImU32 Ink = IM_COL32(24, 18, 12, 255);
					const ImU32 Paint = Load.guarded ? IM_COL32(246, 200, 74, 255) : Load.train ? IM_COL32(176, 188, 196, 255) : IM_COL32(196, 150, 92, 255);
					Draw->AddRectFilled(ImVec2(C.x - Half - 1.5f, C.y - Half * 0.7f - 1.5f), ImVec2(C.x + Half + 1.5f, C.y + Half * 0.35f + 1.5f), Ink, Half * 0.2f);
					Draw->AddRectFilled(ImVec2(C.x - Half, C.y - Half * 0.7f), ImVec2(C.x + Half, C.y + Half * 0.35f), Paint, Half * 0.15f);
					const int32 Wheels = Load.train ? 3 : 2;
					for (int32 W = 0; W < Wheels; ++W)
					{
						const ImVec2 Hub(C.x + Half * (Load.train ? -0.65f + 0.65f * W : -0.5f + W), C.y + Half * 0.55f);
						Draw->AddCircleFilled(Hub, Half * 0.38f, Ink);
						Draw->AddCircleFilled(Hub, Half * 0.18f, Paint);
					}
				}
			}
			for (const colony::WorldSettlement& Settlement : World->settlements())
			{
				const ImVec2 C = Center(Settlement.tile);
				if (!OnScreen(C))
				{
					continue;
				}
				const float Radius = FMath::Max(3.0f, TileSize * 0.24f);
				if (IsRazed(Settlement.tile))
				{
					// Ruins of a settlement the colony took: a grey marker crossed out in soot.
					const float Arm = Radius * 0.75f;
					const float SootWidth = FMath::Max(1.5f, Radius * 0.28f);
					Draw->AddCircleFilled(C, Radius + 1.5f, IM_COL32(20, 18, 16, 230));
					Draw->AddCircleFilled(C, Radius, IM_COL32(118, 112, 104, 255));
					Draw->AddLine(ImVec2(C.x - Arm, C.y - Arm), ImVec2(C.x + Arm, C.y + Arm), IM_COL32(30, 26, 22, 255), SootWidth);
					Draw->AddLine(ImVec2(C.x - Arm, C.y + Arm), ImVec2(C.x + Arm, C.y - Arm), IM_COL32(30, 26, 22, 255), SootWidth);
				}
				else
				{
					Draw->AddCircleFilled(C, Radius + 1.5f, IM_COL32(20, 8, 8, 230));
					Draw->AddCircleFilled(C, Radius, IM_COL32(214, 52, 44, 255));
					Draw->AddCircleFilled(C, Radius * 0.4f, IM_COL32(255, 214, 190, 255));
				}
				if (bNames)
				{
					const char* Name = Settlement.name.c_str();
					const ImVec2 TextSize = ImGui::CalcTextSize(Name);
					const ImVec2 At(C.x - TextSize.x * 0.5f, C.y + Radius + 2.0f);
					Draw->AddText(ImVec2(At.x + 1.0f, At.y + 1.0f), IM_COL32(0, 0, 0, 200), Name);
					Draw->AddText(At, IM_COL32(245, 235, 220, 255), Name);
				}
			}
			// Stations: a white sign on the line over the town; an anchor's blue one at the port.
			for (const colony::WorldRailStop& Stop : World->railStops())
			{
				const colony::WorldRailPoint P = colony::worldRailSign(*World, Stop.tile);
				const float Half = FMath::Max(3.0f, TileSize * (Stop.city ? 0.17f : 0.13f));
				const ImVec2 C(Left + P.x * TileSize + TileSize * 0.27f, Top + P.y * TileSize - TileSize * 0.10f);
				if (!OnScreen(C))
				{
					continue;
				}
				const ImU32 Ink = IM_COL32(20, 22, 28, 255);
				Draw->AddRectFilled(ImVec2(C.x - Half - 1.5f, C.y - Half - 1.5f), ImVec2(C.x + Half + 1.5f, C.y + Half + 1.5f), Ink, Half * 0.4f);
				Draw->AddRectFilled(ImVec2(C.x - Half, C.y - Half), ImVec2(C.x + Half, C.y + Half),
					Stop.port ? IM_COL32(150, 196, 232, 255) : IM_COL32(240, 236, 226, 255), Half * 0.3f);
				if (Half < 5.0f)
				{
					continue;
				}
				const float Pen = FMath::Max(1.0f, Half * 0.16f);
				if (Stop.port)
				{
					// An anchor: ring, shank, stock, flukes.
					Draw->AddCircle(ImVec2(C.x, C.y - Half * 0.58f), Half * 0.16f, Ink, 12, Pen);
					Draw->AddLine(ImVec2(C.x, C.y - Half * 0.42f), ImVec2(C.x, C.y + Half * 0.66f), Ink, Pen);
					Draw->AddLine(ImVec2(C.x - Half * 0.32f, C.y - Half * 0.20f), ImVec2(C.x + Half * 0.32f, C.y - Half * 0.20f), Ink, Pen);
					Draw->AddBezierQuadratic(ImVec2(C.x - Half * 0.62f, C.y + Half * 0.16f), ImVec2(C.x - Half * 0.42f, C.y + Half * 0.68f),
						ImVec2(C.x, C.y + Half * 0.68f), Ink, Pen, 8);
					Draw->AddBezierQuadratic(ImVec2(C.x + Half * 0.62f, C.y + Half * 0.16f), ImVec2(C.x + Half * 0.42f, C.y + Half * 0.68f),
						ImVec2(C.x, C.y + Half * 0.68f), Ink, Pen, 8);
				}
				else
				{
					// A train from the front: its body, window and lamps over two rails.
					Draw->AddRectFilled(ImVec2(C.x - Half * 0.46f, C.y - Half * 0.66f), ImVec2(C.x + Half * 0.46f, C.y + Half * 0.36f), Ink, Half * 0.24f);
					Draw->AddRectFilled(ImVec2(C.x - Half * 0.30f, C.y - Half * 0.46f), ImVec2(C.x + Half * 0.30f, C.y - Half * 0.10f), IM_COL32(200, 214, 222, 255));
					Draw->AddLine(ImVec2(C.x - Half * 0.30f, C.y + Half * 0.42f), ImVec2(C.x - Half * 0.52f, C.y + Half * 0.78f), Ink, Pen);
					Draw->AddLine(ImVec2(C.x + Half * 0.30f, C.y + Half * 0.42f), ImVec2(C.x + Half * 0.52f, C.y + Half * 0.78f), Ink, Pen);
				}
			}
			const float Stroke = FMath::Max(1.0f, Scale);
			if (World->startTile() >= 0 && !bPreview)
			{
				WmCorners(Center(World->startTile()), TileSize, Corners);
				Draw->AddPolyline(Corners, 6, IM_COL32(0, 0, 0, 160), 4.0f * Stroke, ImDrawFlags_Closed);
				Draw->AddPolyline(Corners, 6, IM_COL32(255, 222, 40, 255), 2.5f * Stroke, ImDrawFlags_Closed);
			}
			if (Hover >= 0 && Hover != Selected)
			{
				WmCorners(Center(Hover), TileSize, Corners);
				Draw->AddConvexPolyFilled(Corners, 6, IM_COL32(255, 255, 255, 38));
				Draw->AddPolyline(Corners, 6, IM_COL32(255, 255, 255, 170), 1.5f * Stroke, ImDrawFlags_Closed);
			}
			if (Selected >= 0)
			{
				// The picked hexagon: a bright jade outline with a soft glow that breathes.
				const ImVec2 C = Center(Selected);
				const float Pulse = 0.5f + 0.5f * std::sin(static_cast<float>(ImGui::GetTime()) * 3.0f);
				WmCorners(C, TileSize * 1.18f, Corners);
				Draw->AddPolyline(Corners, 6, IM_COL32(94, 212, 168, static_cast<int32>(40.0f + 50.0f * Pulse)), 3.0f * Stroke, ImDrawFlags_Closed);
				WmCorners(C, TileSize, Corners);
				Draw->AddConvexPolyFilled(Corners, 6, IM_COL32(94, 212, 168, 40));
				Draw->AddPolyline(Corners, 6, IM_COL32(0, 0, 0, 170), 4.5f * Stroke, ImDrawFlags_Closed);
				Draw->AddPolyline(Corners, 6, IM_COL32(150, 255, 214, 255), 2.5f * Stroke, ImDrawFlags_Closed);
			}
			UTravelPanelSubsystem* Travel = !bNewGame && !bPreview ? GetWorld()->GetSubsystem<UTravelPanelSubsystem>() : nullptr;
			if (Travel)
			{
				Travel->DrawOnMap(FTravelMapView{World, Left, Top, TileSize, Scale});
			}
			Draw->PopClipRect();

			if (Hover >= 0)
			{
				const colony::WorldTile& T = World->tile(Hover);
				const FString Name = T.biome == colony::kNoBiome ? FString(TEXT("open water")) : Words(World->biomeName(T));
				ImGui::SetTooltip("%s", TCHAR_TO_UTF8(*FString::Printf(TEXT("%s, %s"), *Name, T.water ? TEXT("water") : *HillsWords(T.hilliness))));
			}

			// The facts of the picked tile, and the button that starts a colony on it.
			ImGui::SetCursorScreenPos(ImVec2(Viewport->Pos.x + Viewport->Size.x - PanelWidth, Origin.y));
			ImGui::BeginChild("##facts", ImVec2(PanelWidth - Margin, MapH), ImGuiChildFlags_Borders);
			ImGui::PushTextWrapPos(0.0f);  // long lines ran off the panel's edge
			if (Selected < 0)
			{
				ImGui::TextUnformatted("Click a tile to see what is there.");
			}
			else
			{
				for (const FString& Line : DescribeTile(Selected))
				{
					WText(Line);
				}
				ImGui::Separator();
				const FString Why = WhyNotStart(Selected);
				if (Travel)
				{
					// A running game: trips come first, starting over is folded away.
					Travel->DrawSection(Selected, Scale);
					ImGui::Separator();
					if (Why.IsEmpty() && Selected != World->startTile() && ImGui::TreeNode("Start a new colony here"))
					{
						ImGui::TextWrapped("This ends the game you are playing and starts a new one on this tile.");
						if (ImGui::Button("Start colony here"))
						{
							StartHere();
						}
						ImGui::TreePop();
					}
				}
				else if (Why.IsEmpty())
				{
					if (ImGui::Button(bNewGame ? "Land here" : "Start colony here"))
					{
						StartHere();
					}
					if (!bNewGame && !bPreview && Selected != World->startTile())
					{
						ImGui::TextUnformatted("This starts a new colony.");
					}
				}
				else
				{
					WText(Why);
				}
			}
			DrawDevTravel(*World);
			// What people say about the towns round here, the latest first.
			if (const colony::Economy* const Talk = Bridge.GetColonySim() && Bridge.GetColonySim()->world() == World ? Bridge.GetColonySim()->economy() : nullptr;
				Talk && !Talk->state().news.empty())
			{
				ImGui::Separator();
				ImGui::TextUnformatted("Heard on the road");
				const std::vector<colony::EconomyNews>& News = Talk->state().news;
				for (size_t Back = 0; Back < News.size() && Back < 4; ++Back)
				{
					const colony::EconomyNews& Item = News[News.size() - 1 - Back];
					WText(FString::Printf(TEXT("Day %lld: %s."), static_cast<long long>(Item.day + 1), UTF8_TO_TCHAR(Item.text.c_str())));
				}
			}
			ImGui::Separator();
			ImGui::TextUnformatted("Red markers: settlements (grey, crossed: ruins you took). Blue: rivers.");
			ImGui::TextUnformatted("Brown to black lines: roads.");
			ImGui::TextUnformatted("Small carts: goods between towns within 20 tiles, grey ones by train. Go to the road ahead of them to meet them.");
			if (!World->rails().empty())
			{
				ImGui::TextUnformatted("Black and white line: the railway. Signs: its stations, blue with an anchor at the port.");
			}
			if (World->startTile() >= 0 && !bPreview)
			{
				ImGui::TextUnformatted("Yellow hexagon: the colony's tile.");
			}
			ImGui::TextColored(ColonyHud::TextDim(), "Mouse wheel zooms, drag to move the map.");
			ImGui::PopTextWrapPos();
			ImGui::EndChild();
			if (Travel)
			{
				Travel->DrawPlanner(Selected, FVector2D(ViewMin.x, ViewMin.y), FVector2D(ViewMax.x, ViewMax.y), Scale);
			}
		}
	}
	ImGui::End();
	++Stats.FramesDrawn;
}
