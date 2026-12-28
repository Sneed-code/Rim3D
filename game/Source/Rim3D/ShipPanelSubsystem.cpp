#include "ShipPanelSubsystem.h"

#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

#include <imgui.h>

#include "ColonyHudStyle.h"

#include "FrameCost.h"
#include "KeyBindings.h"
#include "OverseerSubsystem.h"
#include "PanelsSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"
#include "StarshipSubsystem.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/ShipDeck.h"
#include "ColonySim/Sim.h"
#include "ColonySim/ShipGuns.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Starship.h"

#include <string>

namespace
{
	TAutoConsoleVariable<int32> GShipShowUi(
		TEXT("Ship.UI"), 1, TEXT("1 shows the ship window and the ending screen, 0 hides them."), ECVF_Default);

	FAutoConsoleCommandWithWorld GShipOpenCommand(
		TEXT("Ship.Open"), TEXT("Opens or closes the ship window (parts, reactor, caskets, launch)."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (UShipPanelSubsystem* Ship = World ? World->GetSubsystem<UShipPanelSubsystem>() : nullptr)
			{
				Ship->SetOpen(!Ship->IsOpen());
			}
		}));

	// ShipView::phase (colony::ShipPhase).
	constexpr uint8 ShipIdle = 0;
	constexpr uint8 ShipActivating = 1;
	constexpr uint8 ShipReady = 2;

	void SpText(const FString& Text)
	{
		const FTCHARToUTF8 Utf8(*Text);
		ImGui::TextUnformatted(Utf8.Get(), Utf8.Get() + Utf8.Length());
	}

	void SpTextColored(const ImVec4& Color, const FString& Text)
	{
		ImGui::PushStyleColor(ImGuiCol_Text, Color);
		SpText(Text);
		ImGui::PopStyleColor();
	}

	void SpTextWrapped(const ImVec4& Color, const FString& Text)
	{
		ImGui::PushStyleColor(ImGuiCol_Text, Color);
		ImGui::TextWrapped("%s", TCHAR_TO_UTF8(*Text));
		ImGui::PopStyleColor();
	}

	FString SpCapital(const std::string& Text)
	{
		FString Out = UTF8_TO_TCHAR(Text.c_str());
		if (Out.Len() > 0)
		{
			Out[0] = FChar::ToUpper(Out[0]);
		}
		return Out;
	}

	ImGuiWindowFlags SpFlags()
	{
		return ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
			ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
	}

	/** "12.5 days", "5 h", "less than an hour". */
	FString SpSpan(int64 Seconds)
	{
		if (Seconds >= 2 * colony::kSecondsPerDay)
		{
			return FString::Printf(TEXT("%.1f days"), static_cast<double>(Seconds) / colony::kSecondsPerDay);
		}
		if (Seconds >= colony::kSecondsPerHour)
		{
			return FString::Printf(TEXT("%lld h"), static_cast<long long>(Seconds / colony::kSecondsPerHour));
		}
		return TEXT("less than an hour");
	}

	const ImVec4 SpGrey(0.7f, 0.7f, 0.7f, 1.0f);
	const ImVec4 SpGood(0.55f, 0.85f, 0.55f, 1.0f);
	const ImVec4 SpBad(0.95f, 0.45f, 0.35f, 1.0f);
	const ImVec4 SpWarm(0.95f, 0.65f, 0.30f, 1.0f);

	/** "Engines  2 of 3", green when there are enough. */
	void SpPartLine(const TCHAR* Label, int32 Have, int32 Need, float Scale)
	{
		const bool bEnough = Have >= Need;
		SpTextColored(bEnough ? SpGood : SpBad, FString::Printf(TEXT("%s %s"), bEnough ? TEXT("[x]") : TEXT("[ ]"), Label));
		ImGui::SameLine(280.0f * Scale * ColonyHud::TextGrow());
		SpText(FString::Printf(TEXT("%d of %d"), Have, Need));
	}
}

// ---- Setup -------------------------------------------------------------------------------------

bool UShipPanelSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UShipPanelSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UShipPanelSubsystem, STATGROUP_Tickables);
}

void UShipPanelSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USimSubsystem* Bridge = Collection.InitializeDependency<USimSubsystem>())
	{
		EventHandle = Bridge->OnSimEvent.AddUObject(this, &UShipPanelSubsystem::OnSimEvent);
		EventSource = Bridge;
	}
}

void UShipPanelSubsystem::Deinitialize()
{
	if (USimSubsystem* Bridge = EventSource.Get())
	{
		Bridge->OnSimEvent.Remove(EventHandle);
	}
	Super::Deinitialize();
}

USimSubsystem* UShipPanelSubsystem::GetBridge() const
{
	UWorld* World = GetWorld();
	return World ? World->GetSubsystem<USimSubsystem>() : nullptr;
}

bool UShipPanelSubsystem::IsOverseerActive() const
{
	UWorld* World = GetWorld();
	const UOverseerSubsystem* Overseer = World ? World->GetSubsystem<UOverseerSubsystem>() : nullptr;
	return Overseer && Overseer->IsOverseerActive();
}

void UShipPanelSubsystem::SyncWithSim()
{
	// A new sim (a new game, a load) starts with the window shut and no ending shown.
	const USimSubsystem* Bridge = GetBridge();
	if (Bridge && ContentGeneration != Bridge->GetSimGeneration())
	{
		ContentGeneration = Bridge->GetSimGeneration();
		ResetForNewSim();
	}
}

void UShipPanelSubsystem::ResetForNewSim()
{
	bOpen = false;
	bEndingShown = false;
	EscapedNames.Reset();
	LastRiderNames.Reset();
	Stats.CommandsSent = 0;
}

void UShipPanelSubsystem::Submit(colony::Command Command)
{
	USimSubsystem* Bridge = GetBridge();
	if (!Bridge)
	{
		return;
	}
	Bridge->Submit(std::move(Command));
	++Stats.CommandsSent;
	// Commands are applied by the next step; while the game is paused, one step makes the change show at once.
	if (Bridge->GetSpeed() == 0)
	{
		Bridge->StepOnce();
	}
}

void UShipPanelSubsystem::OnSimEvent(const colony::Event& Event)
{
	SyncWithSim();
	if (Event.type == colony::EventType::ShipLaunched)
	{
		// The riders are off the map by now: their names come from the last tick. A rider in a casket that touches no
		// beam stays behind, so the names are only trusted when the count agrees.
		const int32 Escaped = FMath::RoundToInt(Event.amount);
		EscapedNames = LastRiderNames.Num() == Escaped ? LastRiderNames : TArray<FString>();
		bEndingShown = true;
		bStarshipEnding = false;
		bOpen = false;
	}
	else if (Event.type == colony::EventType::StarshipChanged)
	{
		if (Event.message == "in orbit")
		{
			bOpen = true;  // there is nothing else to steer it by up there
			bAskJump = false;
		}
		else if (Event.message == "jumped")
		{
			bEndingShown = true;
			bStarshipEnding = true;
			bOpen = false;
		}
	}
}

FString UShipPanelSubsystem::NameOf(colony::Entity Pawn) const
{
	const USimSubsystem* Bridge = GetBridge();
	const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
	if (const colony::Colonist* Colonist = Sim ? Sim->colonistOf(Pawn) : nullptr)
	{
		return UTF8_TO_TCHAR((Colonist->nickName.empty() ? Colonist->firstName : Colonist->nickName).c_str());
	}
	// A prisoner or an animal: its def's label.
	const colony::ThingView* View = Bridge ? Bridge->GetCurrentSnapshot().find(Pawn) : nullptr;
	return View && View->def.valid() && Sim ? SpCapital(Sim->defs().get(View->def).label()) : FString(TEXT("Someone"));
}

// ---- What the snapshot says ------------------------------------------------------------------------

void UShipPanelSubsystem::GetParts(const char* Part, TArray<colony::Entity>& Out) const
{
	Out.Reset();
	const USimSubsystem* Bridge = GetBridge();
	const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
	if (!Sim)
	{
		return;
	}
	for (const colony::ThingView& View : Bridge->GetCurrentSnapshot().things)
	{
		if (View.category == colony::ThingCategory::Building && View.stage == colony::ConstructionStage::Built && View.def.valid() &&
			Sim->defs().get(View.def).text("ship.part") == Part)
		{
			Out.Add(View.id);
		}
	}
}

void UShipPanelSubsystem::GetCaskets(TArray<colony::Entity>& Out) const
{
	GetParts("Casket", Out);
}

void UShipPanelSubsystem::GetReactors(TArray<colony::Entity>& Out) const
{
	GetParts("Reactor", Out);
}

colony::Entity UShipPanelSubsystem::RiderOf(colony::Entity Casket) const
{
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge)
	{
		return colony::kNoEntity;
	}
	for (const std::pair<colony::Entity, colony::Entity>& Aboard : Bridge->GetCurrentSnapshot().ship.aboard)
	{
		if (Aboard.first == Casket)
		{
			return Aboard.second;
		}
	}
	return colony::kNoEntity;
}

bool UShipPanelSubsystem::HasShip() const
{
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim())
	{
		return false;
	}
	const colony::ShipView& Ship = Bridge->GetCurrentSnapshot().ship;
	return HasStarship() || Ship.phase != ShipIdle || Ship.won || Ship.beams + Ship.caskets + Ship.reactors + Ship.engines + Ship.cores + Ship.sensors > 0;
}

bool UShipPanelSubsystem::HasStarship() const
{
	const USimSubsystem* Bridge = GetBridge();
	return Bridge && Bridge->GetSim() && Bridge->GetCurrentSnapshot().starship.stage != static_cast<uint8>(colony::StarshipStage::None);
}

// ---- What a click does -------------------------------------------------------------------------

bool UShipPanelSubsystem::OrderStarship(const char* Action)
{
	if (!HasStarship())
	{
		return false;
	}
	colony::StarshipCommand Command;
	Command.action = Action;
	Submit(std::move(Command));
	return true;
}

void UShipPanelSubsystem::SetOpen(bool bInOpen)
{
	SyncWithSim();
	bOpen = bInOpen;
}

bool UShipPanelSubsystem::StartReactor()
{
	const USimSubsystem* Bridge = GetBridge();
	TArray<colony::Entity> Reactors;
	GetReactors(Reactors);
	if (!Bridge || Reactors.IsEmpty() || Bridge->GetCurrentSnapshot().ship.phase != ShipIdle || Bridge->GetCurrentSnapshot().ship.won)
	{
		return false;
	}
	colony::ShipCommand Command;
	Command.action = "StartReactor";
	Command.thing = Reactors[0];
	Submit(std::move(Command));
	return true;
}

bool UShipPanelSubsystem::Board(colony::Entity Casket, colony::Entity Pawn)
{
	TArray<colony::Entity> Caskets;
	GetCaskets(Caskets);
	if (!Caskets.Contains(Casket))
	{
		return false;
	}
	colony::ShipCommand Command;
	Command.action = "Board";
	Command.thing = Casket;
	Command.pawn = Pawn;
	Submit(std::move(Command));
	return true;
}

bool UShipPanelSubsystem::Launch()
{
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim() || !Bridge->GetCurrentSnapshot().ship.canLaunch)
	{
		return false;
	}
	colony::ShipCommand Command;
	Command.action = "Launch";
	Submit(std::move(Command));
	return true;
}

// ---- The tick and the windows ------------------------------------------------------------------

void UShipPanelSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("ship panel");
	Super::Tick(DeltaTime);
	USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim())
	{
		return;
	}
	SyncWithSim();
	LastRiderNames.Reset();
	for (const std::pair<colony::Entity, colony::Entity>& Aboard : Bridge->GetCurrentSnapshot().ship.aboard)
	{
		LastRiderNames.Add(NameOf(Aboard.second));
	}
	const bool bOrbit = Bridge->GetCurrentSnapshot().starship.orbit;
	if (GShipShowUi.GetValueOnGameThread() != 0 && !IsOverseerActive())
	{
		DrawPilot(*Bridge);
	}
	if ((!bOpen && !bEndingShown) || (!IsOverseerActive() && !bOrbit && !(bEndingShown && bStarshipEnding)) || GShipShowUi.GetValueOnGameThread() == 0)
	{
		return;
	}
	IConsoleVariable* ShowUi = IConsoleManager::Get().FindConsoleVariable(TEXT("Overseer.UI"));
	if (ShowUi && ShowUi->GetInt() == 0)
	{
		return;
	}
	if (bEndingShown)
	{
		DrawEnding(*Bridge);
	}
	else
	{
		DrawWindow(*Bridge);
	}
}

void UShipPanelSubsystem::DrawWindow(USimSubsystem& Bridge)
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

	const colony::Sim& Sim = *Bridge.GetSim();
	const colony::ShipView& Ship = Bridge.GetCurrentSnapshot().ship;
	const colony::Def* Rules = Sim.defs().find("Rules", "ShipRules");
	const int32 EnginesNeeded = Rules ? static_cast<int32>(Rules->integer("enginesNeeded", 3)) : 3;
	const double ActivationDays = Rules ? Rules->number("activationDays", 15.0) : 15.0;

	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x * 0.5f, Viewport->Pos.y + Viewport->Size.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSizeConstraints(ImVec2(560.0f * Scale, 0.0f), ImVec2(560.0f * Scale, Viewport->Size.y * 0.8f));
	if (ImGui::Begin("##ShipWindow", nullptr, SpFlags() & ~ImGuiWindowFlags_NoScrollbar))
	{
		++Stats.WindowFrames;
		Stats.CasketRows = 0;
		Stats.bLaunchEnabled = false;
		SpText(TEXT("Ship"));
		ImGui::SameLine();
		if (ImGui::SmallButton("Close"))
		{
			SetOpen(false);
			ImGui::End();
			return;
		}

		if (HasStarship())
		{
			DrawStarship(Bridge);
		}
		// RimWorld's ship of parts: only where an older game has some of it standing.
		if (Ship.phase == ShipIdle && !Ship.won && Ship.beams + Ship.caskets + Ship.reactors + Ship.engines + Ship.cores + Ship.sensors == 0)
		{
			ImGui::End();
			return;
		}

		// What a launch needs.
		ImGui::SeparatorText("Parts");
		SpPartLine(TEXT("Reactor"), Ship.reactors, 1, Scale);
		SpPartLine(TEXT("Engines"), Ship.engines, EnginesNeeded, Scale);
		SpPartLine(TEXT("Computer core"), Ship.cores, 1, Scale);
		SpPartLine(TEXT("Sensor cluster"), Ship.sensors, 1, Scale);
		SpPartLine(TEXT("Structural beams"), Ship.beams, 1, Scale);
		SpPartLine(TEXT("Cryptosleep caskets"), Ship.caskets, 1, Scale);

		// The reactor.
		ImGui::SeparatorText("Reactor");
		if (Ship.won)
		{
			SpText(TEXT("The ship has launched."));
		}
		else if (Ship.phase == ShipIdle)
		{
			TArray<colony::Entity> Reactors;
			GetReactors(Reactors);
			if (Reactors.IsEmpty())
			{
				SpTextColored(SpGrey, TEXT("No reactor stands yet."));
			}
			else
			{
				SpTextWrapped(SpWarm, FString::Printf(TEXT("Starting the reactor takes %.0f days, and raiders will come in waves the whole time."), ActivationDays));
				if (ImGui::Button("Start reactor"))
				{
					StartReactor();
				}
			}
		}
		else if (Ship.phase == ShipActivating)
		{
			const double Total = ActivationDays * colony::kSecondsPerDay;
			const float Done = Total > 0.0 ? FMath::Clamp(static_cast<float>(1.0 - Ship.activationLeft / Total), 0.0f, 1.0f) : 1.0f;
			SpText(FString::Printf(TEXT("Warming up: %s to go."), *SpSpan(Ship.activationLeft)));
			ImGui::ProgressBar(Done, ImVec2(-1.0f, 0.0f));
			SpTextColored(SpWarm, Ship.waves == 1 ? FString(TEXT("1 wave of raiders so far. Hold the reactor."))
												  : FString::Printf(TEXT("%d waves of raiders so far. Hold the reactor."), Ship.waves));
		}
		else if (Ship.phase == ShipReady)
		{
			SpTextColored(SpGood, TEXT("The reactor is active."));
		}

		// Who goes.
		ImGui::SeparatorText("Cryptosleep caskets");
		TArray<colony::Entity> Caskets;
		GetCaskets(Caskets);
		TArray<colony::Entity> Colonists;
		if (const UPanelsSubsystem* Panels = GetWorld()->GetSubsystem<UPanelsSubsystem>())
		{
			Panels->GetColonists(Colonists);
		}
		for (int32 Index = 0; Index < Caskets.Num(); ++Index)
		{
			const colony::Entity Casket = Caskets[Index];
			const colony::Entity Rider = RiderOf(Casket);
			ImGui::PushID(static_cast<int>(Index));
			SpText(FString::Printf(TEXT("Casket %d"), Index + 1));
			ImGui::SameLine();
			ImGui::SetNextItemWidth(220.0f * Scale);
			const FString Current = Rider == colony::kNoEntity ? FString(TEXT("empty")) : NameOf(Rider);
			if (!Ship.won && ImGui::BeginCombo("##Rider", TCHAR_TO_UTF8(*Current)))
			{
				if (ImGui::Selectable("empty", Rider == colony::kNoEntity) && Rider != colony::kNoEntity)
				{
					Board(Casket, colony::kNoEntity);
				}
				for (int32 PawnIndex = 0; PawnIndex < Colonists.Num(); ++PawnIndex)
				{
					const colony::Entity Pawn = Colonists[PawnIndex];
					ImGui::PushID(static_cast<int>(PawnIndex));
					if (ImGui::Selectable(TCHAR_TO_UTF8(*NameOf(Pawn)), Pawn == Rider) && Pawn != Rider)
					{
						Board(Casket, Pawn);
					}
					ImGui::PopID();
				}
				ImGui::EndCombo();
			}
			ImGui::PopID();
			++Stats.CasketRows;
		}
		if (Caskets.IsEmpty())
		{
			SpTextColored(SpGrey, TEXT("No casket stands yet. Each one carries one person, and must touch a structural beam."));
		}
		else
		{
			SpTextColored(SpGrey, TEXT("A casket must touch a structural beam. Those not aboard stay behind."));
		}

		// Go.
		ImGui::Separator();
		if (!Ship.won)
		{
			Stats.bLaunchEnabled = Ship.canLaunch;
			ImGui::BeginDisabled(!Ship.canLaunch);
			if (ImGui::Button("Launch"))
			{
				Launch();
			}
			ImGui::EndDisabled();
			if (!Ship.canLaunch && !Ship.problem.empty())
			{
				ImGui::SameLine();
				SpTextColored(SpGrey, SpCapital(Ship.problem) + TEXT("."));
			}
		}
	}
	ImGui::End();
}

void UShipPanelSubsystem::DrawEnding(USimSubsystem& Bridge)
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
	const colony::ShipView& Ship = Bridge.GetCurrentSnapshot().ship;

	// A dark veil over the world, then the words in the middle.
	ImGui::GetBackgroundDrawList()->AddRectFilled(Viewport->Pos, ImVec2(Viewport->Pos.x + Viewport->Size.x, Viewport->Pos.y + Viewport->Size.y), IM_COL32(0, 0, 0, 170));
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x * 0.5f, Viewport->Pos.y + Viewport->Size.y * 0.45f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSizeConstraints(ImVec2(640.0f * Scale, 0.0f), ImVec2(640.0f * Scale, Viewport->Size.y * 0.8f));
	if (ImGui::Begin("##ShipEnding", nullptr, SpFlags()))
	{
		++Stats.EndingFrames;
		ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.8f);
		SpText(bStarshipEnding ? TEXT("Another star") : TEXT("The ship has launched"));
		ImGui::PopFont();
		ImGui::Spacing();
		FString Who;
		for (const FString& Name : EscapedNames)
		{
			Who += (Who.IsEmpty() ? TEXT("") : TEXT(", ")) + Name;
		}
		if (bStarshipEnding)
		{
			const int32 Gone = Bridge.GetCurrentSnapshot().starship.escaped;
			SpTextWrapped(ImVec4(0.9f, 0.9f, 0.9f, 1.0f), FString::Printf(TEXT("The Threshold drive takes hold and the ship is gone, %d aboard. The sky they wake under is another one."), Gone));
		}
		else if (Ship.escaped == 0)
		{
			SpTextWrapped(SpGrey, TEXT("It left with no one aboard."));
		}
		else
		{
			SpTextWrapped(ImVec4(0.9f, 0.9f, 0.9f, 1.0f), Who.IsEmpty()
				? FString::Printf(TEXT("%d asleep in its caskets rise out of the sky, bound for a far star. The voyage will take longer than any of them has lived."), Ship.escaped)
				: EscapedNames.Num() == 1
				? FString::Printf(TEXT("%s, asleep in a casket, rises out of the sky, bound for a far star. The voyage will take longer than %s has lived."), *Who, *Who)
				: FString::Printf(TEXT("%s, asleep in the caskets, rise out of the sky, bound for a far star. The voyage will take longer than any of them has lived."), *Who));
		}
		ImGui::Spacing();
		SpTextWrapped(SpGrey, TEXT("Those left behind carry on. You can keep playing the colony."));
		ImGui::Spacing();
		if (ImGui::Button("Keep playing"))
		{
			DismissEnding();
		}
	}
	ImGui::End();
}

void UShipPanelSubsystem::DrawStarship(USimSubsystem& Bridge)
{
	const float Scale = FMath::Clamp(ImGui::GetMainViewport()->Size.y / 1080.0f, 1.0f, 2.0f);
	const colony::Sim& Colony = *Bridge.GetColonySim();
	const colony::StarshipView& Ship = Bridge.GetCurrentSnapshot().starship;
	const colony::StarshipStage Stage = static_cast<colony::StarshipStage>(Ship.stage);
	const colony::StarshipRules& Rules = Colony.starship().rules();
	const colony::AircraftView* Craft = nullptr;
	for (const colony::AircraftView& View : Bridge.GetCurrentSnapshot().aircraft)
	{
		Craft = UStarshipSubsystem::IsStarship(Bridge, View) ? &View : Craft;
	}
	Stats.SectionRows = 0;
	ImGui::SeparatorText("Starship");
	if (Stage == colony::StarshipStage::Building)
	{
		for (const colony::StarshipView::Section& Section : Ship.sections)
		{
			SpTextColored(Section.done >= Section.units ? SpGood : (Section.done > 0 ? SpWarm : SpGrey), SpCapital(Section.label));
			ImGui::SameLine(280.0f * Scale * ColonyHud::TextGrow());
			SpText(FString::Printf(TEXT("%d of %d"), Section.done, Section.units));
			++Stats.SectionRows;
		}
		SpTextWrapped(SpGrey, TEXT("Each part is a bill at the dock crane. A finished section draws raiders."));
		return;
	}
	if (Stage == colony::StarshipStage::Jumped)
	{
		SpText(FString::Printf(TEXT("Gone to another star with %d aboard."), Ship.escaped));
		return;
	}
	if (Craft)
	{
		SpText(FString::Printf(TEXT("Hull %.0f%%"), Craft->health * 100.0f));
	}
	SpText(FString::Printf(TEXT("Fuel %.0f of %.0f"), Ship.fuel, Ship.fuelMax));
	DrawParts(Colony, Ship);
	DrawRamp(Bridge, Craft);
	if (Stage == colony::StarshipStage::Cold)
	{
		SpTextWrapped(SpWarm, FString::Printf(TEXT("Its reactor is cold. Warming it up takes %.0f days, and raiders will come the whole time."), Rules.warmUpDays));
		if (ImGui::Button("Start the reactor##Starship"))
		{
			OrderStarship("StartReactor");
		}
		return;
	}
	if (Stage == colony::StarshipStage::WarmingUp)
	{
		const double Total = Rules.warmUpDays * colony::kSecondsPerDay;
		SpText(FString::Printf(TEXT("The reactor is warming up: %s to go."), *SpSpan(Ship.warmUpLeft)));
		ImGui::ProgressBar(Total > 0.0 ? FMath::Clamp(static_cast<float>(1.0 - Ship.warmUpLeft / Total), 0.0f, 1.0f) : 1.0f, ImVec2(-1.0f, 0.0f));
		SpTextColored(SpWarm, FString::Printf(TEXT("Raids so far: %d. Hold the dock."), Ship.waves));
	}
	bool bHold = Ship.holdFire;
	if (ImGui::Checkbox("Its guns hold their fire", &bHold))
	{
		OrderStarship(bHold ? "HoldFire" : "FireAtWill");
	}
	if (Stage != colony::StarshipStage::Ready)
	{
		return;
	}
	if (Ship.orbit)
	{
		SpTextColored(SpGood, TEXT("In orbit."));
		if (ImGui::Button("Land at home"))
		{
			OrderStarship("Land");
		}
		ImGui::SameLine();
		if (ImGui::Button(bAskJump ? "Yes, leave this world" : "Leave for another star"))
		{
			if (bAskJump)
			{
				OrderStarship("Jump");
			}
			bAskJump = !bAskJump;
		}
		if (bAskJump)
		{
			SpTextWrapped(SpWarm, TEXT("Everyone aboard leaves for good. Those on the ground stay, and the colony goes on without them."));
		}
		return;
	}
	if (!Ship.problem.empty())
	{
		SpTextWrapped(SpBad, SpCapital(Ship.problem) + TEXT("."));
	}
	else if (!Craft || Craft->rider == colony::kNoEntity)
	{
		SpTextWrapped(SpGrey, TEXT("Ready. Get in at the ramp to fly it."));
	}
	else
	{
		const bool bUp = Craft->phase == static_cast<uint8>(colony::AircraftPhase::Flying) && Ship.fuel >= Rules.fuelOrbit;
		ImGui::BeginDisabled(!bUp);
		if (ImGui::Button("Up to orbit"))
		{
			OrderStarship("ToOrbit");
		}
		ImGui::EndDisabled();
		SpTextColored(SpGrey, FString::Printf(TEXT("Takes %.0f fuel, from the air. The world map flies it to another place."), Rules.fuelOrbit));
	}
}

void UShipPanelSubsystem::DrawParts(const colony::Sim& Colony, const colony::StarshipView& Ship)
{
	Stats.PartRows = 0;
	const colony::ShipBattery& Battery = Colony.starship().battery();
	for (int32 Index = 0; Index < static_cast<int32>(FMath::Min(Ship.parts.size(), Battery.partCount())); ++Index)
	{
		const float Whole = Ship.parts[Index];
		if (Whole >= 1.0f)
		{
			continue;
		}
		const colony::ShipHullPart& Part = Battery.part(Index);
		const TCHAR* const Side = Part.at.x > 0.5 ? TEXT("left") : Part.at.x < -0.5 ? TEXT("right") : TEXT("middle");
		const TCHAR* const What = Part.gun ? TEXT("Gun") : Part.piece == "SS_Engine" ? TEXT("Engine") : TEXT("Sensor mast");
		SpTextColored(Whole <= 0.0f ? SpBad : SpWarm, Whole <= 0.0f ? FString::Printf(TEXT("%s, %s: shot off"), What, Side)
			: FString::Printf(TEXT("%s, %s: %.0f%%"), What, Side, Whole * 100.0f));
		++Stats.PartRows;
	}
	if (Stats.PartRows > 0)
	{
		SpTextWrapped(SpGrey, TEXT("Mending it is a bill at the dock crane."));
	}
}

void UShipPanelSubsystem::DrawRamp(USimSubsystem& Bridge, const colony::AircraftView* Craft)
{
	const UProtagonistSubsystem* const Me = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const colony::Entity Who = Me && Me->IsDirectMode() ? Me->GetControlled() : colony::kNoEntity;
	if (Who == colony::kNoEntity || !Bridge.GetSim())
	{
		return;
	}
	const colony::ShipDeck* const Deck = Bridge.GetSim()->shipDeck();
	const bool bInside = Deck && Deck->rules == colony::kStarshipDeck;
	if (!bInside && (!Craft || Craft->phase != static_cast<uint8>(colony::AircraftPhase::Parked)))
	{
		return;
	}
	if (ImGui::Button(bInside ? "Down the ramp and out" : "Go aboard and look round"))
	{
		colony::StarshipCommand Command;
		Command.action = bInside ? "Leave" : "Board";
		Command.pawn = Who;
		Submit(std::move(Command));
	}
	if (ImGui::Button("Load what lies at the ramp"))
	{
		OrderStarship("LoadStores");
	}
	ImGui::SameLine();
	if (ImGui::Button("Unload the hold"))
	{
		OrderStarship("UnloadStores");
	}
}

void UShipPanelSubsystem::DrawPilot(USimSubsystem& Bridge)
{
	const UProtagonistSubsystem* Me = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const UStarshipSubsystem* Starship = GetWorld()->GetSubsystem<UStarshipSubsystem>();
	FVector Middle;
	if (!Me || !Me->IsDirectMode() || !Starship || !Starship->GetPilotView(Me->GetControlled(), Middle))
	{
		return;
	}
	const colony::StarshipView& Ship = Bridge.GetCurrentSnapshot().starship;
	const colony::AircraftView* Craft = nullptr;
	for (const colony::AircraftView& View : Bridge.GetCurrentSnapshot().aircraft)
	{
		Craft = View.rider == Me->GetControlled() ? &View : Craft;
	}
	const ImGui::FScopedContext ScopedContext;
	if (!ScopedContext || !Craft)
	{
		return;
	}
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	const float Scale = FMath::Clamp(Viewport->Size.y / 1080.0f, 1.0f, 2.0f);
	ColonyHud::ApplyFrameStyle(Scale);
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x * 0.5f, Viewport->Pos.y + Viewport->Size.y * 0.965f), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
	if (ImGui::Begin("##StarshipPilot", nullptr, SpFlags() | ImGuiWindowFlags_NoInputs))
	{
		++Stats.PilotFrames;
		SpTextColored(Craft->health < 0.25f ? SpBad : SpGood, FString::Printf(TEXT("Hull %.0f%%"), Craft->health * 100.0f));
		ImGui::SameLine();
		SpTextColored(Ship.fuel < Ship.fuelMax * 0.1f ? SpBad : SpGood, FString::Printf(TEXT("  Fuel %.0f"), Ship.fuel));
		ImGui::SameLine();
		SpText(FString::Printf(TEXT("  %.0f m up   %.0f km/h"), Craft->z - Craft->ground, FMath::Sqrt(Craft->vx * Craft->vx + Craft->vy * Craft->vy) * 3.6f));
		if (!Ship.problem.empty() && Craft->phase == static_cast<uint8>(colony::AircraftPhase::Parked))
		{
			SpTextColored(SpBad, SpCapital(Ship.problem) + TEXT("."));
		}
		else
		{
			SpTextColored(SpGrey, FString::Printf(TEXT("Hold %s: up to orbit"), *Rim3DKeys::GetKeyLabel(ERim3DAction::ToOrbit)));
		}
		if (Starship->GetOrbitHeld() > 0.0f)
		{
			ImGui::ProgressBar(Starship->GetOrbitHeld(), ImVec2(-1.0f, 0.0f), "");
		}
	}
	ImGui::End();
}
