#include "OverseerMapSubsystem.h"

#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "TextureResource.h"

#include <imgui.h>

#include "ColonyHudStyle.h"
#include "FrameCost.h"
#include "OverseerPawn.h"
#include "OverseerSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Entity.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Map.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <algorithm>

namespace
{
	TAutoConsoleVariable<int32> GOverseerMapShowUi(
		TEXT("OverseerMap.UI"), 1, TEXT("1 shows the small map in the overseer view, 0 hides it."), ECVF_Default);

	constexpr double OvMapPictureSeconds = 8.0;
	constexpr int32 OvMapMostPixels = 256;

	FColor OvMapGround(colony::Terrain Ground)
	{
		switch (Ground)
		{
			case colony::Terrain::Water: return FColor(38, 74, 92);
			case colony::Terrain::ShallowWater: return FColor(62, 108, 118);
			case colony::Terrain::Sand: return FColor(166, 148, 108);
			case colony::Terrain::Rock: return FColor(66, 63, 60);
			case colony::Terrain::RoughStone: return FColor(104, 100, 94);
			case colony::Terrain::Marsh: return FColor(58, 78, 58);
			case colony::Terrain::Mud: return FColor(92, 76, 56);
			default: return FColor(70, 90, 54);
		}
	}

	ImU32 OvMapPlaceColor(colony::KnownPlaceState State)
	{
		return ImGui::GetColorU32(State == colony::KnownPlaceState::Claimed ? ColonyHud::Good()
			: State == colony::KnownPlaceState::Cleared ? ColonyHud::TextDim() : ColonyHud::Accent());
	}
}

bool UOverseerMapSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UOverseerMapSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UOverseerMapSubsystem, STATGROUP_Tickables);
}

bool UOverseerMapSubsystem::LookAt(float SimX, float SimY)
{
	UWorld* World = GetWorld();
	const USimSubsystem* Bridge = World ? World->GetSubsystem<USimSubsystem>() : nullptr;
	UOverseerSubsystem* Overseer = World ? World->GetSubsystem<UOverseerSubsystem>() : nullptr;
	AOverseerPawn* Pawn = Overseer ? Overseer->GetOverseerPawn() : nullptr;
	if (!Bridge || !Bridge->GetSim() || !Pawn)
	{
		return false;
	}
	Pawn->FocusOn(Bridge->SimToWorld(SimX, SimY, 0));
	return true;
}

void UOverseerMapSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("small map");
	Super::Tick(DeltaTime);
	UWorld* World = GetWorld();
	const USimSubsystem* Bridge = World ? World->GetSubsystem<USimSubsystem>() : nullptr;
	const UOverseerSubsystem* Overseer = World ? World->GetSubsystem<UOverseerSubsystem>() : nullptr;
	if (!Bridge || !Bridge->GetSim() || Bridge->IsTitleBackdrop() || !Overseer || !Overseer->IsOverseerActive() ||
		GOverseerMapShowUi.GetValueOnGameThread() == 0)
	{
		return;
	}
	const IConsoleVariable* ShowUi = IConsoleManager::Get().FindConsoleVariable(TEXT("Overseer.UI"));
	if (ShowUi && ShowUi->GetInt() == 0)
	{
		return;
	}
	const bool bOther = MadeForGeneration != Bridge->GetSimGeneration() || MadeForTile != Bridge->GetViewedTile();
	if (!bFolded && (bOther || World->GetRealTimeSeconds() - MadeAt > OvMapPictureSeconds))
	{
		MakePicture(*Bridge);
	}
	Draw(*Bridge);
}

void UOverseerMapSubsystem::MakePicture(const USimSubsystem& Bridge)
{
	const colony::Map& Map = Bridge.GetSim()->map();
	MadeAt = GetWorld()->GetRealTimeSeconds();
	MadeForGeneration = Bridge.GetSimGeneration();
	MadeForTile = Bridge.GetViewedTile();
	const int32 Side = FMath::Max(Map.width(), Map.height());
	if (Side <= 0)
	{
		return;
	}
	// One pixel for every Step cells; the picture is square, so a map that isn't leaves a dark edge.
	const int32 Step = FMath::Max(1, FMath::DivideAndRoundUp(Side, OvMapMostPixels));
	const int32 Pixels = FMath::DivideAndRoundUp(Side, Step);
	TArray<FColor> Colors;
	Colors.Init(FColor(8, 12, 11), Pixels * Pixels);
	for (int32 Y = 0; Y < Map.height(); Y += Step)
	{
		for (int32 X = 0; X < Map.width(); X += Step)
		{
			FColor Color = OvMapGround(Map.terrain(X, Y));
			// A thin wall must not fall between two pixels.
			for (int32 K = 0; K < Step * Step; ++K)
			{
				const colony::CellPos Cell{X + K % Step, Y + K / Step, 0};
				if (Map.inBounds(Cell) && Map.buildingAt(Cell) != colony::kNoEntity)
				{
					Color = FColor(196, 188, 172);
					break;
				}
			}
			Colors[(Y / Step) * Pixels + X / Step] = Color;
		}
	}
	UTexture2D* Texture = Picture;
	if (!Texture || Texture->GetSizeX() != Pixels)
	{
		Texture = UTexture2D::CreateTransient(Pixels, Pixels, PF_B8G8R8A8);
		if (!Texture)
		{
			return;
		}
		Texture->SRGB = true;
		Texture->Filter = TF_Bilinear;
		Texture->AddressX = TA_Clamp;
		Texture->AddressY = TA_Clamp;
		Texture->NeverStream = true;
		Picture = Texture;
	}
	FTexturePlatformData* Platform = Texture->GetPlatformData();
	if (!Platform || Platform->Mips.IsEmpty())
	{
		return;
	}
	FTexture2DMipMap& Mip = Platform->Mips[0];
	void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
	FMemory::Memcpy(Data, Colors.GetData(), FMath::Min<int64>(static_cast<int64>(Colors.Num()) * sizeof(FColor), Mip.BulkData.GetBulkDataSize()));
	Mip.BulkData.Unlock();
	Texture->UpdateResource();
	++Stats.PicturesMade;
}

void UOverseerMapSubsystem::Draw(const USimSubsystem& Bridge)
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
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	// Above the row of overlay switches, and above the key list while that is on.
	const float Up = (USimSubsystem::IsKeyHelpShown() ? 190.0f : 48.0f) * Scale;
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x - 12.0f * Scale, ColonyHud::AboveBar(Viewport, Scale) - Up), ImGuiCond_Always, ImVec2(1.0f, 1.0f));
	ImGui::SetNextWindowBgAlpha(0.75f);
	const ImGuiWindowFlags Flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoBringToFrontOnFocus;
	if (ImGui::Begin("##OverseerMap", nullptr, Flags))
	{
		if (ImGui::SmallButton(bFolded ? "Map" : "Hide map"))
		{
			bFolded = !bFolded;
		}
		if (!bFolded && Picture && Snapshot.mapWidth > 0 && Snapshot.mapHeight > 0)
		{
			++Stats.Frames;
			Stats.PlaceMarks = 0;
			Stats.PeopleDots = 0;
			const float Size = 210.0f * Scale;
			const ImVec2 Corner = ImGui::GetCursorScreenPos();
			const float Metre = Size / static_cast<float>(FMath::Max(Snapshot.mapWidth, Snapshot.mapHeight));
			ImGui::InvisibleButton("##OverseerMapArea", ImVec2(Size, Size));
			const bool bHovered = ImGui::IsItemHovered();
			const ImVec2 Mouse = ImGui::GetIO().MousePos;
			if (ImGui::IsItemActive())
			{
				LookAt(FMath::Clamp((Mouse.x - Corner.x) / Metre, 0.0f, static_cast<float>(Snapshot.mapWidth - 1)),
					FMath::Clamp((Mouse.y - Corner.y) / Metre, 0.0f, static_cast<float>(Snapshot.mapHeight - 1)));
			}
			ImDrawList* List = ImGui::GetWindowDrawList();
			const ImVec2 Far(Corner.x + Size, Corner.y + Size);
			List->PushClipRect(Corner, Far, true);
			List->AddImage(ImTextureRef(Picture), Corner, Far);
			const auto At = [&](float X, float Y) { return ImVec2(Corner.x + X * Metre, Corner.y + Y * Metre); };

			// Your people, and whoever is after them.
			const auto& Registry = Bridge.GetSim()->things().registry();
			for (const colony::ThingView& Thing : Snapshot.things)
			{
				if (Thing.category != colony::ThingCategory::Pawn || Thing.dead)
				{
					continue;
				}
				const bool bOurs = Bridge.GetSim()->colonistOf(Thing.id) != nullptr && Thing.faction == colony::kPlayerFaction;
				if (bOurs || (Registry.valid(Thing.id) && Registry.all_of<colony::Raider>(Thing.id)))
				{
					List->AddCircleFilled(At(Thing.x, Thing.y), (bOurs ? 2.6f : 2.2f) * Scale, ImGui::GetColorU32(bOurs ? ColonyHud::TextMain() : ColonyHud::Bad()));
					Stats.PeopleDots += 1;
				}
			}

			// Where the camera looks.
			const UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>();
			if (const AOverseerPawn* Pawn = Overseer ? Overseer->GetOverseerPawn() : nullptr)
			{
				const FVector Zero = Bridge.SimToWorld(0.0f, 0.0f, 0);
				const FVector East = Bridge.SimToWorld(1.0f, 0.0f, 0) - Zero;
				const FVector South = Bridge.SimToWorld(0.0f, 1.0f, 0) - Zero;
				const auto Along = [](const FVector& Vector, const FVector& Axis) { return static_cast<float>((Vector.X * Axis.X + Vector.Y * Axis.Y) / FMath::Max(1.0, Axis.X * Axis.X + Axis.Y * Axis.Y)); };
				const FVector Focus = Pawn->GetFocus() - Zero;
				const ImVec2 Eye = At(Along(Focus, East), Along(Focus, South));
				const double YawRad = FMath::DegreesToRadians(static_cast<double>(Pawn->GetYaw()));
				const FVector Look(FMath::Cos(YawRad) * 100.0, FMath::Sin(YawRad) * 100.0, 0.0);
				const ImVec2 Dir(Along(Look, East), Along(Look, South));
				const float Reach = 9.0f * Scale;
				List->AddCircle(Eye, 5.0f * Scale, ImGui::GetColorU32(ColonyHud::TextMain()), 0, 1.5f * Scale);
				List->AddLine(ImVec2(Eye.x + Dir.x * 5.0f * Scale, Eye.y + Dir.y * 5.0f * Scale), ImVec2(Eye.x + Dir.x * (5.0f * Scale + Reach), Eye.y + Dir.y * (5.0f * Scale + Reach)),
					ImGui::GetColorU32(ColonyHud::TextMain()), 1.5f * Scale);
			}

			// The places you know on this map.
			const int32 Viewed = Bridge.GetViewedTile();
			FString Hovered;
			for (const colony::KnownPlaceView& Place : Snapshot.knownPlaces)
			{
				if (!Place.placed || (Viewed < 0 ? !Place.home : Place.home || Place.tile != Viewed))
				{
					continue;
				}
				const ImVec2 Mid = At(Place.x, Place.y);
				const float Half = 5.5f * Scale;
				const ImU32 Color = OvMapPlaceColor(Place.state);
				List->AddQuadFilled(ImVec2(Mid.x, Mid.y - Half), ImVec2(Mid.x + Half, Mid.y), ImVec2(Mid.x, Mid.y + Half), ImVec2(Mid.x - Half, Mid.y), Color);
				List->AddQuad(ImVec2(Mid.x, Mid.y - Half), ImVec2(Mid.x + Half, Mid.y), ImVec2(Mid.x, Mid.y + Half), ImVec2(Mid.x - Half, Mid.y), IM_COL32(10, 12, 14, 230), 1.2f * Scale);
				if (Place.quest != 0 || Place.story)
				{
					List->AddCircle(Mid, 9.0f * Scale, Color, 0, 1.4f * Scale);
				}
				++Stats.PlaceMarks;
				if (bHovered && FMath::Square(Mouse.x - Mid.x) + FMath::Square(Mouse.y - Mid.y) < FMath::Square(10.0f * Scale))
				{
					Hovered = UTF8_TO_TCHAR(Place.name.c_str());
				}
			}
			List->PopClipRect();
			if (!Hovered.IsEmpty())
			{
				Hovered[0] = FChar::ToUpper(Hovered[0]);
				ImGui::SetTooltip("%s", TCHAR_TO_UTF8(*Hovered));
			}
		}
	}
	ImGui::End();
}
