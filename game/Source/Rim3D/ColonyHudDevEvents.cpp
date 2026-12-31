// Developer options > Spawn an event (sneed 2026-12-23, docs/design/dev-events.md): any event, quest, story chapter or Remnant
// commander the data has, now, with who sends it, how, how big and where, and away with it again. The sim keeps the list and does
// the work (DevEvents.h); this shows it and sends the commands.

#include "ColonyHudSubsystem.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

#include <imgui.h>

#include "ColonyHudStyle.h"
#include "SimPicking.h"
#include "SimSubsystem.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Cyclone.h"
#include "ColonySim/DevEvents.h"
#include "ColonySim/Grid.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Volcano.h"

#include <utility>
#include <vector>

namespace
{
	FString DevEventText(const std::string& Value)
	{
		return FString(UTF8_TO_TCHAR(Value.c_str()));
	}

	FString DevEventCapital(const std::string& Value)
	{
		const FString Plain = DevEventText(Value);
		return Plain.Left(1).ToUpper() + Plain.Mid(1);
	}

	/** Quests and the story are the colony's, whichever map is looked at. */
	bool DevEventIsColonys(const std::string& Key)
	{
		return Key.rfind("quest:", 0) == 0 || Key.rfind("story:", 0) == 0;
	}

	FString DevEventAgo(int64 Seconds)
	{
		const int64 Minutes = FMath::Max<int64>(0, Seconds) / 60;
		return Minutes < 1 ? FString(TEXT("just now"))
			: Minutes < 60 ? FString::Printf(TEXT("%lld min ago"), Minutes)
						   : FString::Printf(TEXT("%.1f hours ago"), static_cast<double>(Minutes) / 60.0);
	}

	const TCHAR* const kDevEventPlaces[] = {TEXT("Anywhere"), TEXT("North"), TEXT("East"), TEXT("South"), TEXT("West"), TEXT("Where I look")};
	constexpr int32 kDevEventLook = 5;

	/** Size, wind and pace of a storm. True: one was moved. */
	bool DevStormSliders(float& Core, float& Peak, float& Travel, bool bWide, float Width)
	{
		bool bMoved = false;
		float Across = Core * 2.0f;
		ImGui::SetNextItemWidth(Width);
		if (ImGui::SliderFloat("##devStormSize", &Across, bWide ? 20.0f : 3.0f, bWide ? 500.0f : 80.0f, "Size: hardest wind %.0f m across", ImGuiSliderFlags_Logarithmic))
		{
			Core = Across * 0.5f;
			bMoved = true;
		}
		float Wind = Peak * 3.6f;
		ImGui::SetNextItemWidth(Width);
		if (ImGui::SliderFloat("##devStormWind", &Wind, 30.0f, 500.0f, "Wind: %.0f km/h"))
		{
			Peak = Wind / 3.6f;
			bMoved = true;
		}
		float Pace = Travel * 3.6f;
		ImGui::SetNextItemWidth(Width);
		if (ImGui::SliderFloat("##devStormPace", &Pace, 0.0f, 108.0f, "Travels: %.0f km/h"))
		{
			Travel = Pace / 3.6f;
			bMoved = true;
		}
		return bMoved;
	}
}

void UColonyHudSubsystem::OpenDevEvents()
{
	SetGameMenuOpen(true);
	DevEventSaid.Reset();
	GameMenuPage = 4;
}

void UColonyHudSubsystem::PickDevEvent(const FString& Key)
{
	if (DevEventPicked == Key)
	{
		return;
	}
	DevEventPicked = Key;
	DevEventFaction.Reset();
	DevEventWay.Reset();
	DevEventPlace = 0;
	DevEventSize = 1.0f;
	bDevEventStart = true;
	DevStormCore = DevStormPeak = DevStormTravel = -1.0f;
	DevLavaPower = 1.0f;
	DevLavaRate = DevLavaBombs = DevLavaAsh = DevLavaLength = -1.0f;
	DevEventSaid.Reset();
}

bool UColonyHudSubsystem::DevEventLookCell(int32& OutX, int32& OutY) const
{
	const USimSubsystem* Bridge = GetBridge();
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!Bridge || !Bridge->GetSim() || !PC)
	{
		return false;
	}
	FVector Eye;
	FRotator Way;
	PC->GetPlayerViewPoint(Eye, Way);
	const FSimPick Pick = SimPicking::PickGroundFromRay(*Bridge, Eye, Way.Vector(), 0);
	if (Pick.IsValid())
	{
		OutX = Pick.Cell.x;
		OutY = Pick.Cell.y;
	}
	else
	{
		// At the sky, or off the map: 40 m ahead.
		const FVector Ahead = Eye + Way.Vector().GetSafeNormal2D() * 4000.0 - Bridge->GetWorldOrigin();
		OutX = FMath::FloorToInt32(Ahead.X / 100.0);
		OutY = FMath::FloorToInt32(Ahead.Y / 100.0);
	}
	return Bridge->GetSim()->map().inBounds(colony::CellPos{OutX, OutY, 0});
}

bool UColonyHudSubsystem::FireDevEvent()
{
	USimSubsystem* Bridge = GetBridge();
	const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
	if (!Sim || DevEventPicked.IsEmpty())
	{
		return false;
	}
	colony::DevEventCommand Command;
	Command.key = TCHAR_TO_UTF8(*DevEventPicked);
	std::string Label;
	for (const colony::DevEventInfo& Info : Sim->devEventList())
	{
		if (Info.key != Command.key)
		{
			continue;
		}
		Label = Info.label;
		Command.start = Info.canStart && bDevEventStart;
		// The usual size is left to the game, narrator and all.
		const float Most = Info.most > 0 ? static_cast<float>(Info.most) : 1.0e6f;
		Command.points = Info.points > 0.0f && !FMath::IsNearlyEqual(DevEventSize, 1.0f, 0.01f) ? FMath::Clamp(Info.points * DevEventSize, 1.0f, Most) : 0.0f;
		if (!Info.factions.empty())
		{
			Command.wish.faction = TCHAR_TO_UTF8(*DevEventFaction);
		}
		if (!Info.ways.empty())
		{
			Command.wish.way = TCHAR_TO_UTF8(*DevEventWay);
		}
		if (Info.edge && DevEventPlace >= 1 && DevEventPlace <= 4)
		{
			Command.wish.edge = DevEventPlace - 1;
		}
		if (Info.spot && DevEventPlace == kDevEventLook)
		{
			int32 X = 0;
			int32 Y = 0;
			if (!DevEventLookCell(X, Y))
			{
				DevEventSaid = TEXT("You are looking off the map. Look at some ground and try again.");
				bDevEventFailed = true;
				return false;
			}
			Command.wish.hasCell = true;
			Command.wish.cell = colony::CellPos{X, Y, 0};
		}
	}
	const bool bColonys = DevEventIsColonys(Command.key);
	const FString Why = Bridge->DevEvent(std::move(Command), bColonys);
	bDevEventFailed = !Why.IsEmpty();
	DevEventSaid = bDevEventFailed ? TEXT("It didn't happen: ") + Why : TEXT("Done: ") + DevEventText(Label) + TEXT(". Go back to the game to watch it.");
	return !bDevEventFailed;
}

bool UColonyHudSubsystem::MakeDevStorm(bool bWide)
{
	USimSubsystem* Bridge = GetBridge();
	const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	int32 X = 0;
	int32 Y = 0;
	if (!Sim || !PC || !DevEventLookCell(X, Y))
	{
		DevEventSaid = TEXT("You are looking off the map. Look at some ground and try again.");
		bDevEventFailed = true;
		return false;
	}
	FVector Eye;
	FRotator View;
	PC->GetPlayerViewPoint(Eye, View);
	const FVector Ahead = FRotator(0.0, View.Yaw, 0.0).Vector();
	colony::CycloneCommand Command;
	Command.kind = static_cast<int>(bWide ? colony::CycloneKind::Cyclone : colony::CycloneKind::Twister);
	Command.x = static_cast<float>(X) + 0.5f;
	Command.y = static_cast<float>(Y) + 0.5f;
	Command.dirX = static_cast<float>(Ahead.X);
	Command.dirY = static_cast<float>(Ahead.Y);
	Command.core = DevStormCore;
	Command.peak = DevStormPeak;
	Command.travel = DevStormTravel;
	Command.seconds = bWide ? 120.0f : 60.0f;
	Bridge->Submit(Command);
	bDevEventFailed = false;
	DevEventSaid = bWide ? TEXT("A cyclone forms where you look. Go back to the game to watch it.") : TEXT("A twister comes down where you look. Go back to the game to watch it.");
	return true;
}

void UColonyHudSubsystem::DrawDevStorms(bool bWide, float Width)
{
	USimSubsystem* Bridge = GetBridge();
	const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
	if (!Sim)
	{
		return;
	}
	const colony::CycloneSize& Usual = bWide ? Sim->cyclones().rules().cyclone : Sim->cyclones().rules().twister;
	ImGui::Spacing();
	ImGui::Separator();
	ColonyHud::TextColored(ColonyHud::Accent(), TEXT("Or make your own, now, where I look"));
	float Core = DevStormCore < 0.0f ? Usual.core : DevStormCore;
	float Peak = DevStormPeak < 0.0f ? Usual.peak : DevStormPeak;
	float Travel = DevStormTravel < 0.0f ? Usual.travel : DevStormTravel;
	if (DevStormSliders(Core, Peak, Travel, bWide, Width))
	{
		DevStormCore = Core;
		DevStormPeak = Peak;
		DevStormTravel = Travel;
	}
	ColonyHud::TextColored(ColonyHud::TextFaint(), Peak < 28.0f ? TEXT("Throws light things about, buildings hold")
		: Peak < 45.0f ? TEXT("Takes weak roofs and bends trees")
		: Peak < 60.0f ? TEXT("Takes roofs and wooden walls, stone mostly holds")
		: Peak < 80.0f ? TEXT("Flattens wooden houses, takes the roof off stone ones")
					   : TEXT("Breaks stone walls too"));
	if (DevRow(bWide ? TEXT("Make this cyclone") : TEXT("Make this twister"), Width, true))
	{
		MakeDevStorm(bWide);
	}

	// Those that are on, a copy: a command may step a paused game and change the list.
	const std::vector<colony::CycloneStorm> On = Sim->cyclones().storms();
	for (const colony::CycloneStorm& Storm : On)
	{
		if (Storm.fade > 0)
		{
			continue;  // on its way out
		}
		const bool bThisWide = Storm.kind == colony::CycloneKind::Cyclone;
		ImGui::PushID(static_cast<int>(Storm.id));
		ImGui::Spacing();
		ColonyHud::TextColored(ColonyHud::Accent(), bThisWide ? TEXT("A cyclone that is on now") : TEXT("A twister that is on now"));
		float Core1 = Storm.core;
		float Peak1 = Storm.peak;
		float Travel1 = Storm.travel;
		colony::CycloneCommand Command;
		Command.id = Storm.id;
		if (DevStormSliders(Core1, Peak1, Travel1, bThisWide, Width))
		{
			Command.action = colony::CycloneAction::Change;
			Command.core = Core1;
			Command.peak = Peak1;
			Command.travel = Travel1;
			Bridge->Submit(Command);
		}
		if (DevRow(TEXT("Let it die down"), Width))
		{
			Command.action = colony::CycloneAction::End;
			Bridge->Submit(Command);
		}
		ImGui::PopID();
	}
}

bool UColonyHudSubsystem::MakeDevLava(bool bFissure)
{
	USimSubsystem* Bridge = GetBridge();
	const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
	colony::VolcanoCommand Command;
	Command.lava = DevLavaRate;
	Command.seconds = DevLavaMinutes * 60.0f;
	int32 X = 0;
	int32 Y = 0;
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	bDevEventFailed = true;
	if (!Sim || !PC)
	{
		DevEventSaid = TEXT("There is no game to do that in.");
		return false;
	}
	if (bFissure)
	{
		if (!DevEventLookCell(X, Y))
		{
			DevEventSaid = TEXT("You are looking off the map. Look at some ground and try again.");
			return false;
		}
		FVector Eye;
		FRotator View;
		PC->GetPlayerViewPoint(Eye, View);
		// Across the view, so all of it is seen.
		const FVector Across = FRotator(0.0, View.Yaw + 90.0, 0.0).Vector();
		Command.action = colony::VolcanoAction::Fissure;
		Command.x = static_cast<float>(X) + 0.5f;
		Command.y = static_cast<float>(Y) + 0.5f;
		Command.dirX = static_cast<float>(Across.X);
		Command.dirY = static_cast<float>(Across.Y);
		Command.length = DevLavaLength;
	}
	else
	{
		if (!Sim->volcano().shape().on)
		{
			DevEventSaid = TEXT("There is no volcano near here. It stands on the tile west of the start.");
			return false;
		}
		if (Sim->volcano().awake())
		{
			DevEventSaid = TEXT("It is awake already. Use the sliders below to change it.");
			return false;
		}
		Command.action = colony::VolcanoAction::Erupt;
		Command.power = DevLavaPower;
		Command.bombs = DevLavaBombs;
		Command.ash = DevLavaAsh;
		Command.warn = DevLavaWarn;
	}
	Bridge->Submit(Command);
	bDevEventFailed = false;
	DevEventSaid = bFissure ? TEXT("The ground splits open where you look. Go back to the game to watch it.") : TEXT("The volcano wakes up. Go back to the game to watch it.");
	return true;
}

void UColonyHudSubsystem::DrawDevLava(bool bFissure, float Width)
{
	USimSubsystem* Bridge = GetBridge();
	const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
	if (!Sim)
	{
		return;
	}
	// Copies: a command may step a paused game and change them.
	const colony::VolcanoRules Rules = Sim->volcano().rules();
	const colony::VolcanoState State = Sim->volcano().state();
	const bool bMountain = Sim->volcano().shape().on;
	const bool bAwake = Sim->volcano().awake();
	const bool bCracks = !Sim->volcano().vents().empty();
	ImGui::Spacing();
	ImGui::Separator();
	if (bFissure)
	{
		ColonyHud::TextColored(ColonyHud::Accent(), TEXT("Or open one now, where I look"));
		float Rate = DevLavaRate < 0.0f ? Rules.fissureRate : DevLavaRate;
		ImGui::SetNextItemWidth(Width);
		if (ImGui::SliderFloat("##devLavaRate", &Rate, 0.5f, 120.0f, "Lava: %.1f cubic metres a second", ImGuiSliderFlags_Logarithmic))
		{
			DevLavaRate = Rate;
		}
		float Length = DevLavaLength < 0.0f ? Rules.fissureLength : DevLavaLength;
		ImGui::SetNextItemWidth(Width);
		if (ImGui::SliderFloat("##devLavaLength", &Length, 1.0f, 80.0f, "Crack: %.0f m long"))
		{
			DevLavaLength = Length;
		}
		ImGui::SetNextItemWidth(Width);
		ImGui::SliderFloat("##devLavaMinutes", &DevLavaMinutes, 0.5f, 60.0f, "Goes on for %.1f minutes", ImGuiSliderFlags_Logarithmic);
		if (DevRow(TEXT("Split the ground here"), Width, true))
		{
			MakeDevLava(true);
		}
	}
	else if (!bMountain)
	{
		ColonyHud::TextColored(ColonyHud::TextFaint(), TEXT("There is no volcano near here. It stands on the tile west of the start."));
	}
	else
	{
		// Asleep, the sliders are the next eruption; awake, they move the one that is on.
		ColonyHud::TextColored(ColonyHud::Accent(), bAwake ? TEXT("The eruption that is on now") : TEXT("Or make your own, now"));
		float Power = bAwake ? State.power : DevLavaPower;
		float Rate = bAwake ? State.lava : DevLavaRate < 0.0f ? Rules.lava * Power : DevLavaRate;
		float Bombs = bAwake ? State.bombs : DevLavaBombs < 0.0f ? Rules.bombs * Power : DevLavaBombs;
		float Ash = bAwake ? State.ash : DevLavaAsh < 0.0f ? 1.0f : DevLavaAsh;
		colony::VolcanoCommand Change;
		Change.action = colony::VolcanoAction::Change;
		bool bMoved = false;
		ImGui::SetNextItemWidth(Width);
		if (ImGui::SliderFloat("##devVolcanoPower", &Power, 0.2f, 3.0f, "Strength: %.1f"))
		{
			DevLavaPower = Power;
			Change.power = Power;
			bMoved = true;
		}
		ImGui::SetNextItemWidth(Width);
		if (ImGui::SliderFloat("##devVolcanoLava", &Rate, 0.0f, 400.0f, "Lava: %.0f cubic metres a second"))
		{
			DevLavaRate = Rate;
			Change.lava = Rate;
			bMoved = true;
		}
		ImGui::SetNextItemWidth(Width);
		if (ImGui::SliderFloat("##devVolcanoBombs", &Bombs, 0.0f, 120.0f, "Glowing rocks: %.0f a minute"))
		{
			DevLavaBombs = Bombs;
			Change.bombs = Bombs;
			bMoved = true;
		}
		float Percent = Ash * 100.0f;
		ImGui::SetNextItemWidth(Width);
		if (ImGui::SliderFloat("##devVolcanoAsh", &Percent, 0.0f, 100.0f, "Ash in the smoke: %.0f%%"))
		{
			DevLavaAsh = Percent / 100.0f;
			Change.ash = DevLavaAsh;
			bMoved = true;
		}
		if (bAwake)
		{
			if (bMoved)
			{
				Bridge->Submit(Change);
			}
			if (DevRow(TEXT("Let the volcano die down"), Width))
			{
				colony::VolcanoCommand End;
				End.action = colony::VolcanoAction::End;
				Bridge->Submit(End);
			}
		}
		else
		{
			ImGui::SetNextItemWidth(Width);
			ImGui::SliderFloat("##devVolcanoWarn", &DevLavaWarn, 0.0f, 300.0f, "Rumbles for %.0f seconds first");
			ImGui::SetNextItemWidth(Width);
			ImGui::SliderFloat("##devLavaMinutes", &DevLavaMinutes, 0.5f, 60.0f, "Goes on for %.1f minutes", ImGuiSliderFlags_Logarithmic);
			if (DevRow(TEXT("Wake the volcano"), Width, true))
			{
				MakeDevLava(false);
			}
		}
	}
	if (bCracks || Sim->volcano().field() != nullptr)
	{
		if (DevRow(TEXT("Turn all lava here to rock"), Width))
		{
			colony::VolcanoCommand Freeze;
			Freeze.action = colony::VolcanoAction::Freeze;
			Bridge->Submit(Freeze);
		}
	}
}

void UColonyHudSubsystem::ClearDevEnemies()
{
	if (USimSubsystem* Bridge = GetBridge())
	{
		colony::DevEventCommand Command;
		Command.action = colony::DevEventAction::ClearEnemies;
		const FString Why = Bridge->DevEvent(std::move(Command), false);
		bDevEventFailed = !Why.IsEmpty();
		DevEventSaid = bDevEventFailed ? Why : FString(TEXT("Every enemy on this map is gone."));
	}
}

void UColonyHudSubsystem::ClearDevEvents(uint32 Only)
{
	USimSubsystem* Bridge = GetBridge();
	if (!Bridge)
	{
		return;
	}
	const auto ClearOn = [&](const colony::Sim* Map, bool bColony)
	{
		std::vector<uint32_t> Ids;
		for (const colony::DevEventRecord& Record : Map->devEventRecords())
		{
			Ids.push_back(Record.id);
		}
		for (const uint32_t Id : Ids)
		{
			colony::DevEventCommand Command;
			Command.action = colony::DevEventAction::Clear;
			Command.record = Id;
			Bridge->DevEvent(std::move(Command), bColony);  // one that ended meanwhile says so, which is fine
		}
	};
	if (Only != 0)
	{
		colony::DevEventCommand Command;
		Command.action = colony::DevEventAction::Clear;
		Command.record = Only & 0x7fffffffu;
		const FString Why = Bridge->DevEvent(std::move(Command), (Only & 0x80000000u) != 0);
		bDevEventFailed = !Why.IsEmpty();
		DevEventSaid = bDevEventFailed ? Why : FString(TEXT("Cleared."));
		return;
	}
	const colony::Sim* Viewed = Bridge->GetSim();
	const colony::Sim* Colony = Bridge->GetColonySim();
	if (Viewed && Viewed != Colony)
	{
		ClearOn(Viewed, false);
	}
	if (Colony)
	{
		ClearOn(Colony, true);
	}
	bDevEventFailed = false;
	DevEventSaid = TEXT("Everything you spawned is cleared.");
}

void UColonyHudSubsystem::DrawDevEventChoices(const colony::DevEventInfo& Info, bool bPeace, float Width)
{
	const float Gap = ImGui::GetStyle().ItemSpacing.x;
	// A row of buttons to choose from, as many side by side as fit.
	float Left = 0.0f;
	const auto Choice = [&](const FString& Label, bool bOn, const TCHAR* Id)
	{
		const FTCHARToUTF8 Shown(*Label);
		const float Wide = ImGui::CalcTextSize(Shown.Get()).x + 2.0f * ImGui::GetStyle().FramePadding.x;
		if (Left > 0.0f && Left + Gap + Wide <= Width)
		{
			ImGui::SameLine();
			Left += Gap + Wide;
		}
		else
		{
			Left = Wide;
		}
		return ColonyHud::Button(Label + TEXT("##") + Id, bOn);
	};
	// The game's own words for a choice, or this event's.
	const auto Words = [](const std::string& Own, const TCHAR* Usual) { return Own.empty() ? FString(Usual) : DevEventText(Own); };
	const auto Ask = [&](const FString& Question)
	{
		ImGui::Spacing();
		ColonyHud::TextColored(ColonyHud::Accent(), Question);
		Left = 0.0f;
	};

	ColonyHud::Title(DevEventCapital(Info.label));
	ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + Width);
	if (!Info.note.empty())
	{
		ColonyHud::TextColored(ColonyHud::TextDim(), DevEventText(Info.note));
	}
	if (!Info.why.empty())
	{
		ColonyHud::TextColored(ColonyHud::Warn(), DevEventCapital(Info.why) + TEXT("."));
	}
	ImGui::PopTextWrapPos();

	const colony::DevEventFaction* From = nullptr;
	if (!Info.factions.empty())
	{
		Ask(Words(Info.factionAsk, TEXT("Who")));
		if (Choice(Words(Info.anyFaction, TEXT("Anyone who would")), DevEventFaction.IsEmpty(), TEXT("who")))
		{
			DevEventFaction.Reset();
		}
		for (const colony::DevEventFaction& Faction : Info.factions)
		{
			const FString Name = DevEventText(Faction.faction);
			if (Choice(DevEventCapital(Faction.label), DevEventFaction == Name, *Name))
			{
				DevEventFaction = Name;
			}
			if (Info.factionAsk.empty())
			{
				ColonyHud::Tip(Faction.hostile ? TEXT("Hostile to the colony now") : TEXT("Not hostile to the colony now"));
			}
			if (DevEventFaction == Name)
			{
				From = &Faction;
			}
		}
	}
	if (!Info.ways.empty())
	{
		Ask(Words(Info.wayAsk, TEXT("How")));
		if (Choice(Words(Info.anyWay, TEXT("As the game would")), DevEventWay.IsEmpty(), TEXT("how")))
		{
			DevEventWay.Reset();
		}
		for (const auto& [Way, WayLabel] : Info.ways)
		{
			const FString Name = DevEventText(Way);
			const bool bCraft = Way == "Landers" || Way == "Shuttle";
			if (bCraft && From && !From->landers)
			{
				if (DevEventWay == Name)
				{
					DevEventWay.Reset();
				}
				continue;  // they have nothing to fly
			}
			if (Choice(DevEventText(WayLabel), DevEventWay == Name, *Name))
			{
				DevEventWay = Name;
			}
		}
	}
	if (Info.points > 0.0f && !Info.each.empty())
	{
		// Counted by the head, not by threat points.
		Ask(TEXT("How many"));
		int32 Heads = FMath::Clamp(FMath::RoundToInt32(Info.points * DevEventSize), 1, FMath::Max(1, Info.most));
		const FTCHARToUTF8 Each(*(FString(TEXT("%d ")) + DevEventText(Info.each)));
		ImGui::SetNextItemWidth(Width);
		if (ImGui::SliderInt("##devEventHeads", &Heads, 1, FMath::Max(1, Info.most), Each.Get(), ImGuiSliderFlags_AlwaysClamp))
		{
			DevEventSize = static_cast<float>(Heads) / Info.points;
		}
	}
	else if (Info.points > 0.0f)
	{
		Ask(TEXT("How big"));
		const std::pair<const TCHAR*, float> Sizes[] = {
			{TEXT("Half"), 0.5f}, {TEXT("As the game would"), 1.0f}, {TEXT("Double"), 2.0f}, {TEXT("5 times"), 5.0f}, {TEXT("10 times"), 10.0f}};
		for (const auto& [SizeLabel, Times] : Sizes)
		{
			if (Choice(SizeLabel, FMath::IsNearlyEqual(DevEventSize, Times, 0.01f), TEXT("size")))
			{
				DevEventSize = Times;
			}
		}
		ImGui::SetNextItemWidth(Width);
		ImGui::SliderFloat("##devEventSize", &DevEventSize, 0.1f, 20.0f, "%.1f times", ImGuiSliderFlags_Logarithmic);
		const float Points = Info.points * DevEventSize;
		FString About = FString::Printf(TEXT("%.0f threat points"), Points);
		if (From && From->power > 0.0f)
		{
			const int32 Heads = FMath::Max(1, FMath::RoundToInt32(Points / From->power));
			About += Heads == 1 ? FString(TEXT(", about 1 attacker")) : FString::Printf(TEXT(", about %d attackers"), Heads);
		}
		ColonyHud::TextColored(ColonyHud::TextFaint(), About);
	}
	if (Info.edge || Info.spot)
	{
		Ask(TEXT("Where"));
		for (int32 Place = 0; Place <= kDevEventLook; ++Place)
		{
			const bool bOffered = Place == 0 || (Place == kDevEventLook ? Info.spot : Info.edge);
			if (bOffered && Choice(Place == 0 ? Words(Info.anyPlace, kDevEventPlaces[0]) : FString(kDevEventPlaces[Place]), DevEventPlace == Place, TEXT("where")))
			{
				DevEventPlace = Place;
			}
			if (bOffered && Place == kDevEventLook)
			{
				ColonyHud::Tip(TEXT("The ground in the middle of your view, behind this menu, or the nearest place there with room"));
			}
		}
	}
	if (Info.canStart)
	{
		Ask(TEXT("How far"));
		if (Choice(TEXT("Start it at once"), bDevEventStart, TEXT("start")))
		{
			bDevEventStart = true;
		}
		ColonyHud::Tip(TEXT("As if you had said yes, and the attack it warns of comes right away"));
		if (Choice(TEXT("Only offer it"), !bDevEventStart, TEXT("offer")))
		{
			bDevEventStart = false;
		}
	}
	ImGui::Spacing();
	if (bPeace && Info.threat)
	{
		ColonyHud::TextColored(ColonyHud::Warn(), TEXT("\"Nobody turns hostile\" is on, so this can't happen."));
		if (DevRow(TEXT("Let them be hostile again"), Width))
		{
			ToggleDevOption(false);
		}
	}
	else if (Info.why.empty())
	{
		if (DevRow(TEXT("Make it happen now"), Width, true) && FireDevEvent())
		{
			// Stays open, to add another.
		}
		if (DevRow(TEXT("Make it happen and go watch"), Width) && FireDevEvent())
		{
			SetGameMenuOpen(false);
		}
	}
	if (Info.key == "incident:Twister" || Info.key == "incident:Cyclone")
	{
		DrawDevStorms(Info.key == "incident:Cyclone", Width);
	}
	if (Info.key == "incident:VolcanoErupts" || Info.key == "incident:LavaFissure")
	{
		DrawDevLava(Info.key == "incident:LavaFissure", Width);
	}
}

void UColonyHudSubsystem::DrawDevEventsPage(USimSubsystem& Bridge, float Width, bool bEsc)
{
	const float Scale = Width / 340.0f;
	const float ListWidth = 250.0f * Scale;
	const float SideWidth = 430.0f * Scale;
	const float Whole = ListWidth + SideWidth + ImGui::GetStyle().ItemSpacing.x;
	ColonyHud::Title(TEXT("Spawn an event"));
	ImGui::Separator();
	// The sliders for how often the game sends events by itself, where that page is part of the game.
	const TCHAR* OftenPage = TEXT("Difficulty");
	if (SettingsPages.ContainsByPredicate([OftenPage](const FSettingsPage& Page) { return Page.Name == OftenPage; }) &&
		DevRow(TEXT("How often events come..."), Whole))
	{
		OpenSettingsPage(OftenPage);
	}
	const colony::Sim* Sim = Bridge.GetSim();
	const colony::Sim* Colony = Bridge.GetColonySim();
	if (Sim && Colony && Sim->time().steps > 0)
	{
		const std::vector<colony::DevEventInfo> List = Sim->devEventList();
		const float Height = ImGui::GetMainViewport()->Size.y * 0.5f;
		const colony::DevEventInfo* Picked = nullptr;
		ImGui::BeginGroup();
		ImGui::SetNextItemWidth(ListWidth);
		ImGui::InputTextWithHint("##devEventSearch", "Search", DevEventSearch, sizeof(DevEventSearch));
		const FString Search = FString(UTF8_TO_TCHAR(DevEventSearch)).TrimStartAndEnd();
		if (ImGui::BeginChild("##DevEventList", ImVec2(ListWidth, Height - ImGui::GetFrameHeightWithSpacing())))
		{
			const float RowWidth = ImGui::GetContentRegionAvail().x;
			std::string Group;
			for (const colony::DevEventInfo& Info : List)
			{
				const FString Key = DevEventText(Info.key);
				if (Key == DevEventPicked)
				{
					Picked = &Info;
				}
				const FString Label = DevEventCapital(Info.label);
				if (!Search.IsEmpty() && !Label.Contains(Search) && !DevEventText(Info.group).Contains(Search))
				{
					continue;
				}
				if (Info.group != Group)
				{
					Group = Info.group;
					ImGui::Spacing();
					ColonyHud::TextColored(ColonyHud::Accent(), DevEventText(Group));
				}
				if (!Info.why.empty())
				{
					ImGui::PushStyleColor(ImGuiCol_Text, ColonyHud::TextFaint());
				}
				const bool bPressed = ColonyHud::Button(Label + TEXT("##") + Key, Key == DevEventPicked, ImVec2(RowWidth, 0.0f));
				if (!Info.why.empty())
				{
					ImGui::PopStyleColor();
				}
				if (bPressed)
				{
					PickDevEvent(Key);
					Picked = &Info;
				}
			}
			if (Group.empty())
			{
				ColonyHud::TextColored(ColonyHud::TextFaint(), TEXT("Nothing by that name."));
			}
		}
		ImGui::EndChild();
		ImGui::EndGroup();
		ImGui::SameLine();
		if (ImGui::BeginChild("##DevEventSide", ImVec2(SideWidth, Height)))
		{
			const float Inner = ImGui::GetContentRegionAvail().x;
			if (Picked)
			{
				DrawDevEventChoices(*Picked, Colony->devOptions().peace, Inner);
			}
			else
			{
				ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + Inner);
				ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Pick an event on the left. It happens on the map you are looking at. Quests and the story belong to your colony."));
				ImGui::PopTextWrapPos();
			}
		}
		ImGui::EndChild();
		if (!DevEventSaid.IsEmpty())
		{
			ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + Whole);
			ColonyHud::TextColored(bDevEventFailed ? ColonyHud::Warn() : ColonyHud::Good(), DevEventSaid);
			ImGui::PopTextWrapPos();
		}

		ImGui::Separator();
		// What it made and is still there, newest first.
		struct FRow
		{
			const colony::Sim* Map;
			const colony::DevEventRecord* Record;
			bool bColony;
		};
		TArray<FRow> Rows;
		for (const colony::Sim* Map : {Sim, Colony})
		{
			if (Map == Colony && Sim == Colony && !Rows.IsEmpty())
			{
				break;  // looked at already
			}
			for (auto It = Map->devEventRecords().rbegin(); It != Map->devEventRecords().rend(); ++It)
			{
				Rows.Add(FRow{Map, &*It, Map == Colony});
			}
		}
		uint32 Clear = 0;
		if (!Rows.IsEmpty())
		{
			ColonyHud::TextColored(ColonyHud::Accent(), TEXT("What you spawned"));
			const float RowHeight = ImGui::GetFrameHeightWithSpacing();
			if (ImGui::BeginChild("##DevEventMade", ImVec2(Whole, RowHeight * static_cast<float>(FMath::Min(Rows.Num(), 5)))))
			{
				for (const FRow& Row : Rows)
				{
					const uint32 Tagged = Row.Record->id | (Row.bColony ? 0x80000000u : 0u);
					ImGui::PushID(static_cast<int>(Tagged));
					if (ColonyHud::Button(TEXT("Clear")))
					{
						Clear = Tagged;
					}
					ImGui::PopID();
					ImGui::SameLine();
					ColonyHud::Text(DevEventCapital(Row.Record->label));
					ImGui::SameLine();
					const FString LeftOver = DevEventText(Row.Map->devEventLeft(*Row.Record));
					ColonyHud::TextColored(ColonyHud::TextFaint(), FString::Printf(TEXT("%s%s%s"), *LeftOver, LeftOver.IsEmpty() ? TEXT("") : TEXT(", "),
						*DevEventAgo(Row.Map->time().seconds - Row.Record->at)));
				}
			}
			ImGui::EndChild();
		}
		const float Half = (Whole - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
		bool bClearAll = false;
		if (!Rows.IsEmpty())
		{
			bClearAll = DevRow(TEXT("Clear everything you spawned"), Half);
			ColonyHud::Tip(TEXT("People, animals, machines, camps, fires in the sky, weather and sickness from these events. What your colony has put away or wears stays"));
			ImGui::SameLine();
		}
		if (DevRow(TEXT("Remove every enemy on this map"), Rows.IsEmpty() ? Whole : Half))
		{
			ClearDevEnemies();
		}
		else if (bClearAll)
		{
			ClearDevEvents(0);
		}
		else if (Clear != 0)
		{
			ClearDevEvents(Clear);
		}
		ColonyHud::Tip(TEXT("Raiders, hives, mad animals and machines on the map you look at, wherever they came from. The fallen stay"));
	}
	else
	{
		ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("There is no game running."));
	}
	ImGui::Separator();
	if (DevRow(TEXT("Back"), Whole) || bEsc)
	{
		GameMenuPage = 2;
	}
}
