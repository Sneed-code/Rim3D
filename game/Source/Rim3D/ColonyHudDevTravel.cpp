// Developer travel (sneed 2026-12-22, docs/design/dev-travel.md): the "can't be hurt" and "nobody turns hostile" switches and
// the travel page under F10, Developer options, and the world map's button for the picked tile. The sim does the travelling
// (GodModeCommand, DevTravel.cpp); this only shows what it says and sends the commands.

#include "ColonyHudSubsystem.h"

#include "Engine/World.h"

#include <imgui.h>

#include "ColonyHudStyle.h"
#include "FlyModeSubsystem.h"
#include "KeyBindings.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"
#include "WorldScreenSubsystem.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/ShipDeck.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/World.h"

#include <utility>

namespace
{
	/** The world tile the main character stands on, -1 on the road or dead. */
	int32 DevTravelTileNow(const colony::Sim& Colony)
	{
		const auto IsOn = [](const colony::Sim& Map)
		{
			for (const auto [E, C] : Map.things().registry().view<const colony::Colonist>().each())
			{
				if (C.protagonist && Map.things().spawned(E))
				{
					return true;
				}
			}
			return false;
		};
		if (IsOn(Colony))
		{
			return Colony.world() ? Colony.world()->startTile() : -1;
		}
		for (const colony::OtherMap& Other : Colony.otherMaps())
		{
			if (Other.sim && IsOn(*Other.sim))
			{
				return Other.tile;
			}
		}
		return -1;
	}

	/** Straight-line distance between two tiles, in tiles, the way the short side round the planet. */
	float DevTravelTiles(const colony::World& World, int32 A, int32 B)
	{
		const int32 Wide = FMath::Max(1, World.width());
		const int32 Across = FMath::Abs(A % Wide - B % Wide);
		const float X = static_cast<float>(FMath::Min(Across, Wide - Across));
		const float Y = static_cast<float>(FMath::Abs(A / Wide - B / Wide));
		return FMath::Sqrt(X * X + Y * Y);
	}

	struct FDevTravelTown
	{
		int32 Tile = -1;
		float Tiles = 0.0f;
		FString Name;
		FString About;
	};
}

bool UColonyHudSubsystem::DevRow(const TCHAR* Label, float Width, bool bActive)
{
	const bool bPressed = ColonyHud::Button(Label, bActive, ImVec2(Width, ImGui::GetFrameHeight() * 1.35f));
	const ImVec2 Min = ImGui::GetItemRectMin();
	const ImVec2 Max = ImGui::GetItemRectMax();
	ButtonRects.Add(Label, FBox2D(FVector2D(Min.x, Min.y), FVector2D(Max.x, Max.y)));
	return bPressed;
}

void UColonyHudSubsystem::ToggleDevOption(bool bSafe)
{
	const USimSubsystem* Bridge = GetBridge();
	const colony::Sim* Colony = Bridge ? Bridge->GetColonySim() : nullptr;
	if (!Colony)
	{
		return;
	}
	const colony::DevOptions& Now = Colony->devOptions();
	colony::GodModeCommand Command;
	if (bSafe)
	{
		Command.action = Now.safe ? colony::GodModeAction::SafeOff : colony::GodModeAction::SafeOn;
	}
	else
	{
		Command.action = Now.peace ? colony::GodModeAction::PeaceOff : colony::GodModeAction::PeaceOn;
	}
	Submit(std::move(Command));
}

bool UColonyHudSubsystem::DevTravelTo(int32 Tile)
{
	USimSubsystem* Bridge = GetBridge();
	if (!Bridge)
	{
		return false;
	}
	// Flying: back to the colonist for the jump, then on flying over the new place.
	UFlyModeSubsystem* Fly = GetWorld()->GetSubsystem<UFlyModeSubsystem>();
	const bool bFlying = Fly && Fly->IsOn();
	if (bFlying)
	{
		Fly->SetOn(false);
	}
	DevTravelWhyNot = Bridge->DevTravel(Tile);
	if (bFlying)
	{
		Fly->ResumeSoon();
	}
	if (!DevTravelWhyNot.IsEmpty())
	{
		return false;
	}
	CloseScreensOnArrival();
	return true;
}

bool UColonyHudSubsystem::FastTravelTo(uint32 Point, FString& WhyNot)
{
	USimSubsystem* Bridge = GetBridge();
	WhyNot = Bridge ? Bridge->FastTravel(Point) : FString(TEXT("There is no game running."));
	if (!WhyNot.IsEmpty())
	{
		return false;
	}
	CloseScreensOnArrival();
	return true;
}

void UColonyHudSubsystem::CloseScreensOnArrival()
{
	if (UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>(); Protagonist && Protagonist->IsBuildUiOpen())
	{
		Protagonist->CloseBuildUi();
	}
	CloseTabs();
	SetGameMenuOpen(false);
}

void UColonyHudSubsystem::DrawDevSwitches(float Width)
{
	const USimSubsystem* Bridge = GetBridge();
	const colony::Sim* Colony = Bridge ? Bridge->GetColonySim() : nullptr;
	if (!Colony)
	{
		return;
	}
	const bool bSafe = Colony->devOptions().safe;
	const bool bPeace = Colony->devOptions().peace;
	if (DevRow(bSafe ? TEXT("Can't be hurt: on") : TEXT("Can't be hurt: off"), Width, bSafe))
	{
		ToggleDevOption(true);
	}
	ColonyHud::Tip(TEXT("Your main character takes no wounds, sickness or hunger damage and can't die, on every map. Turning it on heals it"));
	if (DevRow(bPeace ? TEXT("Nobody turns hostile: on") : TEXT("Nobody turns hostile: off"), Width, bPeace))
	{
		ToggleDevOption(false);
	}
	ColonyHud::Tip(TEXT("No raids, no attacks, no angry animals, and enemy towns receive you like friends. Off puts it all back as it was"));
	const FString FlyLabel = FString::Printf(TEXT("Fly anywhere (%s)"), *Rim3DKeys::GetKeyLabel(ERim3DAction::FlyMode));
	UFlyModeSubsystem* Fly = GetWorld()->GetSubsystem<UFlyModeSubsystem>();
	if (Fly && DevRow(Fly->IsOn() ? TEXT("Stop flying") : *FlyLabel, Width, Fly->IsOn()))
	{
		SetGameMenuOpen(false);
		Fly->SetOn(!Fly->IsOn());
	}
	ColonyHud::Tip(TEXT("The camera leaves your colonist and flies through everything, as fast as you like. Your colonist waits where it stands"));
	if (DevRow(TEXT("How often events come..."), Width))
	{
		OpenSettingsPage(TEXT("Difficulty"));
	}
	ColonyHud::Tip(TEXT("How often raids and friendly events come, how likely each kind is, and how hard the game gets"));
	if (DevRow(TEXT("Travel anywhere"), Width))
	{
		DevTravelWhyNot.Reset();
		GameMenuPage = 3;
	}
	ColonyHud::Tip(TEXT("Your main character is in any town or on any tile at once, and home again"));
	if (DevRow(TEXT("Spawn an event"), Width))
	{
		OpenDevEvents();
	}
	ColonyHud::Tip(TEXT("Raids, visitors, quests, weather and everything else that can happen: now, from whom, how big and where you like, and cleared away again. Also still targets to shoot at, and two sides that fight each other"));
	if (DevRow(TEXT("Any weapon, with ammo"), Width))
	{
		OpenDevWeapons();
	}
	ColonyHud::Tip(TEXT("Every gun, launcher, blade and grenade there is, loaded and in your hands at a click"));
	if (DevRow(TEXT("Abilities, talents and powers"), Width))
	{
		GameMenuPage = 6;
	}
	ColonyHud::Tip(TEXT("Tick boxes that give the person you control any ability, talent or power at once, to try it"));
}

void UColonyHudSubsystem::DrawDevTravelPage(USimSubsystem& Bridge, float Width, bool bEsc)
{
	ColonyHud::Title(TEXT("Travel anywhere"));
	ImGui::Separator();
	const colony::Sim* Colony = Bridge.GetColonySim();
	const colony::World* World = Colony ? Colony->world() : nullptr;
	if (!World || World->empty())
	{
		ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("This game has no world map to travel over."));
	}
	else
	{
		const int32 Now = DevTravelTileNow(*Colony);
		const int32 HomeTile = World->startTile();
		int32 GoTo = -1;
		bool bGo = false;
		if (Now != HomeTile && DevRow(TEXT("Go home"), Width))
		{
			GoTo = HomeTile;
			bGo = true;
		}
		if (DevRow(TEXT("Pick a tile on the world map"), Width))
		{
			UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
			SetGameMenuOpen(false);
			if (UFlyModeSubsystem* Fly = GetWorld()->GetSubsystem<UFlyModeSubsystem>())
			{
				Fly->SetOn(false);  // the map needs the mouse and the view it opens over
			}
			// Walking, the world map lies over the walking view as the build screen does; it frees the mouse.
			if (Protagonist && Protagonist->IsDirectMode() && !Protagonist->OpenBuildUi())
			{
				DevTravelWhyNot = TEXT("The world map can't open now (asleep or dead).");
				SetGameMenuOpen(true);
				GameMenuPage = 3;
			}
			else
			{
				OpenTab(EHudTab::World);
				return;
			}
		}
		ColonyHud::Tip(TEXT("Click a tile there, then \"Go there now\" on the right"));
		// The Concord cruiser over Thalassa has no town's name to click: a button of its own.
		const int32 ShipTile = colony::shipDeckTile(*World, Colony->defs());
		if (ShipTile >= 0 && ShipTile != Now && DevRow(TEXT("Go aboard the Concord cruiser"), Width))
		{
			GoTo = ShipTile;
			bGo = true;
		}
		// The great temple of chapter six, whatever the story has reached (docs/design/great-temple.md).
		const int32 TempleTile = colony::templeDeckTile(*World, Colony->defs());
		if (TempleTile >= 0 && TempleTile != Now && DevRow(TEXT("Go into the great temple"), Width))
		{
			GoTo = TempleTile;
			bGo = true;
		}
		if (!DevTravelWhyNot.IsEmpty())
		{
			ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + Width);
			ColonyHud::TextColored(ColonyHud::Warn(), DevTravelWhyNot);
			ImGui::PopTextWrapPos();
		}
		ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Or a town, nearest first:"));
		const int32 From = Now >= 0 ? Now : HomeTile;
		TArray<FDevTravelTown> Towns;
		for (const colony::WorldSettlement& S : World->settlements())
		{
			if (S.tile == Now || S.tile == HomeTile || !World->canVisit(S.tile))
			{
				continue;
			}
			FDevTravelTown Town;
			Town.Tile = S.tile;
			Town.Tiles = DevTravelTiles(*World, From, S.tile);
			Town.Name = UTF8_TO_TCHAR(Colony->placeName(S.tile).c_str());
			const colony::Def* Faction = Colony->defs().find("Factions", S.faction);
			Town.About = FString::Printf(TEXT("%s, %s, %d tiles away"),
				Faction ? *FString(UTF8_TO_TCHAR(Faction->label().c_str())) : *FString(UTF8_TO_TCHAR(S.faction.c_str())),
				Colony->trade().hostile(S.faction) ? TEXT("hostile") : TEXT("not hostile"), FMath::RoundToInt32(Town.Tiles));
			Towns.Add(MoveTemp(Town));
		}
		Towns.Sort([](const FDevTravelTown& A, const FDevTravelTown& B) { return A.Tiles != B.Tiles ? A.Tiles < B.Tiles : A.Tile < B.Tile; });
		const float ListHeight = FMath::Min(static_cast<float>(Towns.Num()) * ImGui::GetFrameHeight() * 2.3f, ImGui::GetMainViewport()->Size.y * 0.42f);
		if (Towns.IsEmpty())
		{
			ColonyHud::TextColored(ColonyHud::TextFaint(), TEXT("No towns on this world."));
		}
		else if (ImGui::BeginChild("##DevTowns", ImVec2(Width, ListHeight)))
		{
			const float RowWidth = ImGui::GetContentRegionAvail().x;
			for (const FDevTravelTown& Town : Towns)
			{
				ImGui::PushID(Town.Tile);
				if (ColonyHud::Button(Town.Name, false, ImVec2(RowWidth, 0.0f)))
				{
					GoTo = Town.Tile;
					bGo = true;
				}
				ColonyHud::TextColored(ColonyHud::TextFaint(), Town.About);
				ImGui::PopID();
			}
		}
		if (!Towns.IsEmpty())
		{
			ImGui::EndChild();
		}
		if (bGo && DevTravelTo(GoTo))
		{
			return;
		}
	}
	ImGui::Separator();
	if (DevRow(TEXT("Back"), Width) || bEsc)
	{
		GameMenuPage = 2;
	}
}

void UWorldScreenSubsystem::DrawDevTravel(const colony::World& World)
{
	USimSubsystem* Bridge = GetBridge();
	UColonyHudSubsystem* Hud = GetWorld() ? GetWorld()->GetSubsystem<UColonyHudSubsystem>() : nullptr;
	const colony::Sim* Colony = Bridge ? Bridge->GetColonySim() : nullptr;
	if (bNewGame || bPreview || !Hud || !Colony || Colony->world() != &World || Colony->time().steps == 0)
	{
		return;
	}
	const int32 Now = DevTravelTileNow(*Colony);
	const int32 HomeTile = World.startTile();
	ImGui::Separator();
	int32 GoTo = -1;
	bool bGo = false;
	if (Selected >= 0 && Selected != Now && Selected != HomeTile && World.canVisit(Selected) && ImGui::Button("Go there now (developer)"))
	{
		GoTo = Selected;
		bGo = true;
	}
	if (Now != HomeTile && ImGui::Button("Go home now (developer)"))
	{
		GoTo = HomeTile;
		bGo = true;
	}
	if (bGo)
	{
		Hud->DevTravelTo(GoTo);  // why not shows bottom right, as for any order
	}
}
