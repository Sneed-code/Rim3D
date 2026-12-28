#include "PowersPanelSubsystem.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"

#include <imgui.h>

#include "ColonyHudStyle.h"
#include "ColonyHudSubsystem.h"
#include "FrameCost.h"
#include "KeyBindings.h"
#include "OverseerSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "SimPicking.h"
#include "SimSubsystem.h"

#include "ColonySim/Binders.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/MechClusters.h"
#include "ColonySim/Resonance.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/SpecialWork.h"
#include "ColonySim/Things.h"

#include <string>
#include <vector>

namespace
{
	TAutoConsoleVariable<int32> GPowersShowUi(
		TEXT("Powers.UI"), 1, TEXT("1 lets the Powers and machines key open its window and use powers, 0 hides it."), ECVF_Default);

	FAutoConsoleCommandWithWorld GPowersOpenCommand(
		TEXT("Powers.Open"), TEXT("Opens or closes the powers and machines window."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (UPowersPanelSubsystem* Panel = World ? World->GetSubsystem<UPowersPanelSubsystem>() : nullptr)
			{
				Panel->SetOpen(!Panel->IsOpen());
			}
		}));

	/** Lines of each list, so the window keeps its height. */
	constexpr int32 PowersMaxRows = 6;

	FString PowersText(const std::string& Text)
	{
		return FString(UTF8_TO_TCHAR(Text.c_str()));
	}

	FString PowersLabel(const colony::Sim& Sim, colony::DefId Def)
	{
		FString Out = Def.valid() ? PowersText(Sim.defs().get(Def).label()) : FString(TEXT("nothing"));
		if (!Out.IsEmpty())
		{
			Out[0] = FChar::ToUpper(Out[0]);
		}
		return Out;
	}

	const colony::AttunedView* PowersAttuned(const colony::Snapshot& Snapshot, colony::Entity Pawn)
	{
		for (const colony::AttunedView& View : Snapshot.attuned)
		{
			if (View.pawn == Pawn)
			{
				return &View;
			}
		}
		return nullptr;
	}

	void PowersBar(const FString& Label, float Fraction, const ImVec4& Color, float Width)
	{
		ImGui::PushStyleColor(ImGuiCol_PlotHistogram, Color);
		ImGui::ProgressBar(FMath::Clamp(Fraction, 0.0f, 1.0f), ImVec2(Width, 0.0f), TCHAR_TO_UTF8(*Label));
		ImGui::PopStyleColor();
	}

	/** A button that goes grey with the sim's reason as its tooltip when the order can't be given. */
	bool PowersButton(const FString& Label, const std::string& Blocked, const FString& Help)
	{
		ImGui::BeginDisabled(!Blocked.empty());
		const bool bClicked = ColonyHud::Button(Label, false, ImVec2(0.0f, ImGui::GetFrameHeight() * 1.1f));
		ImGui::EndDisabled();
		if (!Blocked.empty())
		{
			if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
			{
				ImGui::SetTooltip("%s", Blocked.c_str());
			}
		}
		else
		{
			ColonyHud::Tip(Help);
		}
		return bClicked && Blocked.empty();
	}
}

bool PowersPanel::IsColonyMachine(const colony::Sim& Sim, colony::Entity Thing)
{
	return Sim.binders().isMachine(Thing);
}

bool PowersPanel::IsWorkerMachine(const colony::Sim& Sim, colony::Entity Thing)
{
	return IsColonyMachine(Sim, Thing) && Sim.facilities().worksAt(Thing);
}

bool UPowersPanelSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UPowersPanelSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPowersPanelSubsystem, STATGROUP_Tickables);
}

USimSubsystem* UPowersPanelSubsystem::GetBridge() const
{
	UWorld* World = GetWorld();
	return World ? World->GetSubsystem<USimSubsystem>() : nullptr;
}

bool UPowersPanelSubsystem::IsWalking() const
{
	const UWorld* World = GetWorld();
	const UProtagonistSubsystem* Protagonist = World ? World->GetSubsystem<UProtagonistSubsystem>() : nullptr;
	return Protagonist && Protagonist->IsDirectMode() && Protagonist->GetControlled() != colony::kNoEntity;
}

bool UPowersPanelSubsystem::TakesEscape() const
{
	return bOpen || bAiming || EscFrame == GFrameCounter;
}

colony::Entity UPowersPanelSubsystem::GetActor() const
{
	const UWorld* World = GetWorld();
	const USimSubsystem* Bridge = GetBridge();
	if (!World || !Bridge || !Bridge->GetSim())
	{
		return colony::kNoEntity;
	}
	if (IsWalking())
	{
		return World->GetSubsystem<UProtagonistSubsystem>()->GetControlled();
	}
	const UOverseerSubsystem* Overseer = World->GetSubsystem<UOverseerSubsystem>();
	if (Overseer && Overseer->IsOverseerActive())
	{
		TArray<colony::Entity> Things;
		Overseer->GetSelectedThings(Things);
		for (const colony::Entity Thing : Things)
		{
			const colony::ThingView* View = Bridge->GetCurrentSnapshot().find(Thing);
			if (View && View->category == colony::ThingCategory::Pawn && View->faction == 1 && !View->dead && Bridge->GetSim()->colonistOf(Thing))
			{
				return Thing;
			}
		}
	}
	return colony::kNoEntity;
}

void UPowersPanelSubsystem::Submit(colony::Command Command)
{
	USimSubsystem* Bridge = GetBridge();
	if (!Bridge)
	{
		return;
	}
	Bridge->Submit(MoveTemp(Command));
	++Stats.CommandsSent;
	if (Bridge->GetSpeed() == 0)
	{
		Bridge->StepOnce();  // paused: one step makes the change show at once
	}
}

bool UPowersPanelSubsystem::Order(const char* Action, colony::Entity Target)
{
	const colony::Entity Pawn = GetActor();
	if (Pawn == colony::kNoEntity)
	{
		return false;
	}
	Submit(colony::SpecialOrderCommand{Pawn, Action, Target});
	return true;
}

void UPowersPanelSubsystem::OrderMachine(const FString& Action, colony::Entity Machine)
{
	Submit(colony::SpecialOrderCommand{colony::kNoEntity, TCHAR_TO_UTF8(*Action), Machine});
}

// ---- Using a power -------------------------------------------------------------------------------

colony::DefId UPowersPanelSubsystem::GetChosenPower() const
{
	const USimSubsystem* Bridge = GetBridge();
	const colony::AttunedView* Mine = Bridge ? PowersAttuned(Bridge->GetCurrentSnapshot(), GetActor()) : nullptr;
	if (!Mine || Mine->powers.empty())
	{
		return colony::DefId();
	}
	for (const colony::DefId Power : Mine->powers)
	{
		if (Power == Chosen)
		{
			return Power;
		}
	}
	return Mine->powers.front();
}

void UPowersPanelSubsystem::NextPower()
{
	const USimSubsystem* Bridge = GetBridge();
	const colony::AttunedView* Mine = Bridge ? PowersAttuned(Bridge->GetCurrentSnapshot(), GetActor()) : nullptr;
	if (!Mine || Mine->powers.empty())
	{
		return;
	}
	const colony::DefId Now = GetChosenPower();
	for (size_t Index = 0; Index < Mine->powers.size(); ++Index)
	{
		if (Mine->powers[Index] == Now)
		{
			Chosen = Mine->powers[(Index + 1) % Mine->powers.size()];
			return;
		}
	}
}

bool UPowersPanelSubsystem::CastAt(colony::DefId Power, colony::Entity Target, colony::CellPos Cell)
{
	const USimSubsystem* Bridge = GetBridge();
	const colony::Entity Pawn = GetActor();
	const colony::PowerDef* Def = Bridge && Bridge->GetSim() && Power.valid() ? Bridge->GetSim()->resonance().power(Power) : nullptr;
	if (!Def || Pawn == colony::kNoEntity)
	{
		return false;
	}
	colony::CastPowerCommand Command;
	Command.pawn = Pawn;
	Command.power = Bridge->GetSim()->defs().get(Power).defName();
	Command.cell = Cell;
	Command.player = true;
	if (Def->onCell())
	{
		Command.target = colony::kNoEntity;
	}
	else if (Def->kind == colony::PowerDef::Kind::Jump)
	{
		Command.target = Pawn;  // oneself, to the place aimed at
	}
	else if (Target != colony::kNoEntity)
	{
		Command.target = Target;
	}
	else if (Def->self)
	{
		Command.target = Pawn;
	}
	else
	{
		return false;
	}
	Submit(MoveTemp(Command));
	return true;
}

bool UPowersPanelSubsystem::CastAlong(const FVector& Origin, const FVector& Direction)
{
	const USimSubsystem* Bridge = GetBridge();
	const colony::Entity Pawn = GetActor();
	if (!Bridge || Pawn == colony::kNoEntity)
	{
		return false;
	}
	TArray<colony::Entity> Things;
	FSimPick Ground;
	SimPicking::PickAllFromRay(*Bridge, Origin, Direction, Things, Ground);
	colony::Entity Target = colony::kNoEntity;
	for (const colony::Entity Thing : Things)
	{
		const colony::ThingView* View = Bridge->GetCurrentSnapshot().find(Thing);
		if (View && Thing != Pawn && View->category == colony::ThingCategory::Pawn && !View->dead)
		{
			Target = Thing;
			break;
		}
	}
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	if (Target == colony::kNoEntity && Protagonist)
	{
		Target = Protagonist->GetFocusTarget();
	}
	const bool bCell = Ground.Kind == ESimPickKind::Cell;
	const colony::DefId Power = GetChosenPower();
	const colony::PowerDef* Def = Bridge->GetSim() && Power.valid() ? Bridge->GetSim()->resonance().power(Power) : nullptr;
	if (Def && (Def->onCell() || Def->kind == colony::PowerDef::Kind::Jump) && !bCell)
	{
		return false;  // the sky
	}
	return CastAt(Power, Target, bCell ? Ground.Cell : colony::CellPos{});
}

void UPowersPanelSubsystem::BeginAim(colony::DefId Power)
{
	Chosen = Power;
	bAiming = true;
}

bool UPowersPanelSubsystem::HandleAimClick(const FSimPick& Pick)
{
	if (!bAiming)
	{
		return false;
	}
	bAiming = false;
	const USimSubsystem* Bridge = GetBridge();
	const colony::ThingView* View = Bridge && Pick.Kind == ESimPickKind::Thing ? Bridge->GetCurrentSnapshot().find(Pick.Thing) : nullptr;
	colony::CellPos Cell = Pick.Cell;
	if (View)
	{
		Cell = colony::CellPos{FMath::FloorToInt32(View->x), FMath::FloorToInt32(View->y), View->level};
	}
	else if (Pick.Kind != ESimPickKind::Cell)
	{
		return true;
	}
	const bool bPawn = View && View->category == colony::ThingCategory::Pawn && !View->dead;
	CastAt(Chosen, bPawn ? View->id : colony::kNoEntity, Cell);
	return true;
}

// ---- The tick ------------------------------------------------------------------------------------

void UPowersPanelSubsystem::UpdateCursor(bool bWant)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const UProtagonistSubsystem* Protagonist = World ? World->GetSubsystem<UProtagonistSubsystem>() : nullptr;
	const UColonyHudSubsystem* Hud = World ? World->GetSubsystem<UColonyHudSubsystem>() : nullptr;
	// As the inventory window: only over the walking view, never while the build screen or the main menu has the mouse.
	const bool bWalkingView = Protagonist && Protagonist->IsDirectMode() && !Protagonist->IsBuildUiOpen() && !(Hud && Hud->IsMainMenuOpen());
	if (!PC)
	{
		bCursorTaken = false;
		return;
	}
	if (bWant && bWalkingView)
	{
		if (!bCursorTaken || !PC->bShowMouseCursor)
		{
			bCursorTaken = true;
			Rim3DKeys::SetGameKeysBlocked(true);
			PC->bShowMouseCursor = true;
			FInputModeGameAndUI InputMode;
			InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			InputMode.SetHideCursorDuringCapture(false);
			PC->SetInputMode(InputMode);
		}
		return;
	}
	if (bCursorTaken)
	{
		bCursorTaken = false;
		if (!(Protagonist && Protagonist->IsBuildUiOpen()))
		{
			Rim3DKeys::SetGameKeysBlocked(false);
		}
		if (bWalkingView)
		{
			PC->bShowMouseCursor = false;
			PC->SetInputMode(FInputModeGameOnly());
		}
	}
}

void UPowersPanelSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("powers panel");
	Super::Tick(DeltaTime);
	USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim() || GPowersShowUi.GetValueOnGameThread() == 0)
	{
		bOpen = false;
		bAiming = false;
		UpdateCursor(false);
		return;
	}
	const bool bWalkingNow = IsWalking();
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		// Read past the block the window itself puts on the body's keys, so the same key closes it.
		const FKey OpenKey = Rim3DKeys::Get(ERim3DAction::PowersWindow);
		const bool bOpenPressed = bCursorTaken ? PC->WasInputKeyJustPressed(OpenKey) : Rim3DKeys::WasPressed(PC, ERim3DAction::PowersWindow);
		if (bOpenPressed && !Rim3DKeys::IsCapturing())
		{
			bOpen = !bOpen;
		}
		else if ((bOpen || bAiming) && PC->WasInputKeyJustPressed(EKeys::Escape))
		{
			bOpen = false;
			bAiming = false;
			EscFrame = GFrameCounter;
		}
		if (bWalkingNow && !bOpen)
		{
			if (Rim3DKeys::WasPressed(PC, ERim3DAction::NextPower))
			{
				NextPower();
			}
			if (Rim3DKeys::WasPressed(PC, ERim3DAction::UsePower))
			{
				FVector Origin;
				FRotator Rotation;
				PC->GetPlayerViewPoint(Origin, Rotation);
				CastAlong(Origin, Rotation.Vector());
			}
		}
	}
	if (bWalkingNow)
	{
		bAiming = false;
	}
	const colony::Entity Pawn = GetActor();
	const bool bAnyMachine = !Bridge->GetCurrentSnapshot().binders.machines.empty();
	const bool bShow = bOpen && (Pawn != colony::kNoEntity || bAnyMachine);
	UpdateCursor(bShow);
	if (bShow)
	{
		DrawWindow(*Bridge, Pawn);
	}
	else if (Pawn != colony::kNoEntity)
	{
		DrawHint(*Bridge, Pawn);
	}
}

// ---- Drawing -------------------------------------------------------------------------------------

void UPowersPanelSubsystem::DrawHint(USimSubsystem& Bridge, colony::Entity Pawn)
{
	const colony::AttunedView* Mine = PowersAttuned(Bridge.GetCurrentSnapshot(), Pawn);
	const colony::DefId Power = GetChosenPower();
	const UColonyHudSubsystem* Hud = GetWorld()->GetSubsystem<UColonyHudSubsystem>();
	const bool bWalkingNow = IsWalking();
	if (!Mine || !Power.valid() || (!bWalkingNow && !bAiming) || (Hud && Hud->IsMainMenuOpen()) || (bWalkingNow && Rim3DKeys::AreGameKeysBlocked()))
	{
		return;
	}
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
	const colony::Sim& Sim = *Bridge.GetSim();
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + 14.0f * Scale, Viewport->Pos.y + Viewport->Size.y * 0.60f), ImGuiCond_Always);
	const ImGuiWindowFlags Flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs;
	if (ImGui::Begin("##PowersHint", nullptr, Flags))
	{
		++Stats.HintFrames;
		ColonyHud::TextColored(ColonyHud::Accent(), bAiming
			? FString::Printf(TEXT("%s: click its target (Esc calls it off)"), *PowersLabel(Sim, Power))
			: FString::Printf(TEXT("%s: %s   Next: %s"), *Rim3DKeys::GetKeyLabel(ERim3DAction::UsePower), *PowersLabel(Sim, Power), *Rim3DKeys::GetKeyLabel(ERim3DAction::NextPower)));
		const float Width = 200.0f * Scale;
		const float Strain = Mine->strainLimit > 0.0f ? Mine->strain / Mine->strainLimit : 1.0f;
		PowersBar(FString::Printf(TEXT("Strain %.0f of %.0f"), Mine->strain, Mine->strainLimit), Strain, Strain > 0.75f ? ColonyHud::Bad() : ColonyHud::Ember(), Width);
		PowersBar(FString::Printf(TEXT("Focus %.0f%%"), Mine->focus * 100.0f), Mine->focus, ColonyHud::AccentDark(), Width);
	}
	ImGui::End();
}

void UPowersPanelSubsystem::DrawWindow(USimSubsystem& Bridge, colony::Entity Pawn)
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
	const float Width = 520.0f * Scale * FMath::Max(1.0f, ColonyHud::TextGrow());
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x * 0.5f, Viewport->Pos.y + 90.0f * Scale), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
	ImGui::SetNextWindowSizeConstraints(ImVec2(Width, 0.0f), ImVec2(Width, Viewport->Size.y * 0.75f));
	const ImGuiWindowFlags Flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
	if (ImGui::Begin("##PowersWindow", nullptr, Flags))
	{
		++Stats.WindowFrames;
		ColonyHud::Heading(TEXT("Powers and machines"));
		if (Pawn != colony::kNoEntity)
		{
			DrawPowers(Bridge, Pawn, Scale);
			ImGui::Separator();
		}
		DrawMachines(Bridge, Pawn, Scale);
	}
	ImGui::End();
}

void UPowersPanelSubsystem::DrawPowers(USimSubsystem& Bridge, colony::Entity Pawn, float Scale)
{
	const colony::Sim& Sim = *Bridge.GetSim();
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	const colony::AttunedView* Mine = PowersAttuned(Snapshot, Pawn);
	const float RowEnd = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
	Stats.PowerRows = 0;
	Stats.ItemRows = 0;
	if (!Mine)
	{
		ImGui::PushTextWrapPos(0.0f);
		ColonyHud::TextColored(ColonyHud::TextDim(), FString::Printf(
			TEXT("%s isn't attuned to resonance. A resonant seed wakes it: watch for the quest, or an exotic goods trader."), *UProtagonistSubsystem::ColonistLabel(Sim, Pawn)));
		ImGui::PopTextWrapPos();
	}
	else
	{
		ColonyHud::TextColored(ColonyHud::TextMain(), FString::Printf(TEXT("%s, attunement level %d"), *UProtagonistSubsystem::ColonistLabel(Sim, Pawn), Mine->level));
		const float Half = (ImGui::GetContentRegionAvail().x - 8.0f * Scale) * 0.5f;
		const float Strain = Mine->strainLimit > 0.0f ? Mine->strain / Mine->strainLimit : 1.0f;
		PowersBar(FString::Printf(TEXT("Strain %.0f of %.0f"), Mine->strain, Mine->strainLimit), Strain, Strain > 0.75f ? ColonyHud::Bad() : ColonyHud::Ember(), Half);
		ColonyHud::Tip(TEXT("Every power adds strain; one that would go past the limit is refused. It falls by itself"));
		ImGui::SameLine(0.0f, 8.0f * Scale);
		PowersBar(FString::Printf(TEXT("Focus %.0f%%"), Mine->focus * 100.0f), Mine->focus, ColonyHud::AccentDark(), Half);
		ColonyHud::Tip(TEXT("Powers spend focus and it fades slowly. Meditating fills it; level 3 and 4 powers need 25%, 5 and 6 need 50%"));
		const colony::DefId Now = GetChosenPower();
		bool bFirst = true;
		for (const colony::DefId Id : Mine->powers)
		{
			const colony::PowerDef* Power = Sim.resonance().power(Id);
			if (!Power)
			{
				continue;
			}
			const FString Name = PowersLabel(Sim, Id);
			const float Wide = ImGui::CalcTextSize(TCHAR_TO_UTF8(*Name)).x + ImGui::GetStyle().FramePadding.x * 2.0f;
			if (!bFirst && ImGui::GetItemRectMax().x + 6.0f * Scale + Wide < RowEnd)
			{
				ImGui::SameLine(0.0f, 6.0f * Scale);
			}
			bFirst = false;
			if (ColonyHud::Button(FString::Printf(TEXT("%s##Power%u"), *Name, Id.value), Id == Now, ImVec2(0.0f, ImGui::GetFrameHeight() * 1.1f)))
			{
				if (IsWalking())
				{
					ChoosePower(Id);
				}
				else
				{
					BeginAim(Id);
				}
			}
			ColonyHud::Tip(FString::Printf(TEXT("Level %d, %.0f strain, %.1f%% focus, %.0f m. %s"), Power->level, Power->strain, Power->focusCost * 100.0f, Power->range,
				*PowersText(Sim.defs().get(Id).text("note"))));
			++Stats.PowerRows;
		}
		const colony::Worker* Work = Sim.things().registry().try_get<colony::Worker>(Pawn);
		const bool bMeditating = Work && Work->job.type == colony::JobType::Special && Work->job.bill == static_cast<uint32_t>(colony::SpecialKind::Meditate);
		if (ColonyHud::Button(bMeditating ? TEXT("Stop meditating##PowerMeditate") : TEXT("Meditate##PowerMeditate"), bMeditating))
		{
			Order(bMeditating ? "stop" : "meditate");
		}
		ColonyHud::Tip(TEXT("Focus rises 2% an hour, more at an altar or throne. Walking off ends it. Colonists do it by themselves when low"));
	}
	// Seeds, primers and binder links: in the bag, then lying about.
	TArray<colony::Entity> Items;
	const colony::Gear* Gear = Sim.things().registry().try_get<colony::Gear>(Pawn);
	for (const colony::Entity Item : Gear ? Gear->inventory : std::vector<colony::Entity>())
	{
		const colony::Thing* Thing = Sim.things().registry().try_get<colony::Thing>(Item);
		if (Thing && colony::SpecialWork::usable(Sim.defs().get(Thing->def)))
		{
			Items.Add(Item);
		}
	}
	for (const colony::ThingView& View : Snapshot.things)
	{
		if (View.category == colony::ThingCategory::Item && colony::SpecialWork::usable(Sim.defs().get(View.def)) &&
			(!IsWalking() || Sim.special().beside(Pawn, View.id)))
		{
			Items.Add(View.id);
		}
	}
	for (const colony::Entity Item : Items)
	{
		if (Stats.ItemRows >= PowersMaxRows)
		{
			break;
		}
		const colony::Thing* Thing = Sim.things().registry().try_get<colony::Thing>(Item);
		if (!Thing)
		{
			continue;
		}
		const colony::Def& Def = Sim.defs().get(Thing->def);
		std::string Why;
		Sim.special().can(colony::SpecialKind::UseItem, Pawn, Item, Why);
		if (PowersButton(FString::Printf(TEXT("Use the %s##Use%u"), *PowersText(Def.label()), static_cast<uint32>(Item)), Why, PowersText(Def.text("description"))))
		{
			Order("use", Item);
		}
		++Stats.ItemRows;
	}
}

void UPowersPanelSubsystem::DrawMachines(USimSubsystem& Bridge, colony::Entity Pawn, float Scale)
{
	const colony::Sim& Sim = *Bridge.GetSim();
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	const colony::BinderView& Binders = Snapshot.binders;
	Stats.MachineRows = 0;
	Stats.WreckRows = 0;
	bool bBinder = false;
	for (const colony::Entity Who : Binders.binders)
	{
		bBinder = bBinder || Who == Pawn;
	}
	ColonyHud::TextColored(Binders.used > Binders.bandwidth ? ColonyHud::Bad() : ColonyHud::TextMain(),
		FString::Printf(TEXT("Machines: %d. Bandwidth %d of %d"), static_cast<int32>(Binders.machines.size()), Binders.used, Binders.bandwidth));
	ColonyHud::Tip(TEXT("Every machine needs bandwidth. A binder link gives 6, a band node 1, an airwire headset 3, a mechcommander helmet 6. Past the limit the newest machines stop obeying, and may turn on you after a day"));
	if (Binders.machines.empty())
	{
		ImGui::PushTextWrapPos(0.0f);
		ColonyHud::TextColored(ColonyHud::TextDim(), bBinder ? FString(TEXT("Raise a dead Remnant machine, or grow one in a machine gestator."))
			: FString(TEXT("Someone with a binder link can raise dead Remnant machines to fight for you.")));
		ImGui::PopTextWrapPos();
	}
	else
	{
		static const TCHAR* const AllOrders[][3] = {{TEXT("All: guard here"), TEXT("machines:guard"), TEXT("Every machine stays where it stands and fights what comes near")},
			{TEXT("All: follow me"), TEXT("machines:follow"), TEXT("Every machine keeps close to the colonist you play")},
			{TEXT("All: recharge"), TEXT("machines:recharge"), TEXT("Every machine goes to a machine recharger")}};
		for (int32 Index = 0; Index < 3; ++Index)
		{
			if (Index > 0)
			{
				ImGui::SameLine(0.0f, 6.0f * Scale);
			}
			if (ColonyHud::Button(FString::Printf(TEXT("%s##All%d"), AllOrders[Index][0], Index)))
			{
				OrderMachine(AllOrders[Index][1]);
			}
			ColonyHud::Tip(AllOrders[Index][2]);
		}
	}
	static const TCHAR* const OrderNames[] = {TEXT("guarding"), TEXT("following"), TEXT("recharging"), TEXT("working")};
	for (const colony::MachineView& Machine : Binders.machines)
	{
		const colony::ThingView* View = Snapshot.find(Machine.machine);
		if (!View || Stats.MachineRows >= PowersMaxRows)
		{
			continue;
		}
		const uint32 Id = static_cast<uint32>(Machine.machine);
		const FString State = !Machine.controlled ? FString(TEXT("out of control")) : Machine.dormant ? FString(TEXT("shut down, no energy"))
			: Machine.charging ? FString(TEXT("charging")) : FString(OrderNames[FMath::Min<int32>(Machine.order, 3)]);
		ColonyHud::TextColored(Machine.controlled ? ColonyHud::TextMain() : ColonyHud::Bad(),
			FString::Printf(TEXT("%s: %s, energy %.0f%%"), *PowersLabel(Sim, View->def), *State, Machine.energy * 100.0f));
		static const TCHAR* const OneOrders[][2] = {{TEXT("Guard"), TEXT("machine:guard")}, {TEXT("Follow"), TEXT("machine:follow")},
			{TEXT("Recharge"), TEXT("machine:recharge")}, {TEXT("As the others"), TEXT("machine:all")}};
		const bool bWorker = PowersPanel::IsWorkerMachine(Sim, Machine.machine);
		for (int32 Index = 0; Index < 4; ++Index)
		{
			if (Index > 0)
			{
				ImGui::SameLine(0.0f, 4.0f * Scale);
			}
			const bool bOn = Index < 3 ? Machine.own && Machine.order == Index : !Machine.own;
			if (ColonyHud::Button(FString::Printf(TEXT("%s##One%u_%d"), bWorker && Index == 3 ? TEXT("Work") : OneOrders[Index][0], Id, Index), bOn))
			{
				OrderMachine(OneOrders[Index][1], Machine.machine);
			}
		}
		if (Machine.damaged && Pawn != colony::kNoEntity)
		{
			std::string Why;
			if (Sim.special().can(colony::SpecialKind::Mend, Pawn, Machine.machine, Why) && IsWalking() && !Sim.special().beside(Pawn, Machine.machine))
			{
				Why = "stand next to it";
			}
			ImGui::SameLine(0.0f, 4.0f * Scale);
			if (PowersButton(FString::Printf(TEXT("Mend##Mend%u"), Id), Why, TEXT("Mends it with its own energy")))
			{
				Order("mend", Machine.machine);
			}
		}
		++Stats.MachineRows;
	}
	// Dead machines to raise: beside the colonist you walk, or anywhere for one you send.
	if (!bBinder)
	{
		return;
	}
	// The Remnant's commanders answer a binder's call (docs/design/mech-moves.md "Calling a commander"): they come down
	// with their escort to fight the colony, and leave the chip the next vats need.
	for (const auto& [BossDef, BossHelp] : {std::pair<const char*, const TCHAR*>{"Mech_Furnace", TEXT("Calls a remnant furnace down on the colony, with an escort that grows each time. Beat it for its signal chip")},
			 std::pair<const char*, const TCHAR*>{"Mech_Matriarch", TEXT("Calls a remnant matriarch down on the colony, with an escort that grows each time. Beat it for its powerfocus chip")},
			 std::pair<const char*, const TCHAR*>{"Mech_Regent", TEXT("Calls the remnant regent down on the colony, with an escort that grows each time. Beat it for its nano structuring chip")}})
	{
		const colony::DefId BossId = Sim.defs().idOf("Things", BossDef);
		if (!BossId.valid())
		{
			continue;
		}
		std::string Why;
		Sim.clusters().canCallBoss(BossDef, Why);
		if (PowersButton(FString::Printf(TEXT("Call a %s##CallBoss%u"), *PowersText(Sim.defs().get(BossId).label()), BossId.value), Why, BossHelp))
		{
			Bridge.Submit(colony::StartThreatCommand{std::string("CallBoss:") + BossDef, 0.0f, -1});
		}
	}
	const colony::ThingView* Me = Snapshot.find(Pawn);
	TArray<TPair<float, const colony::ThingView*>> Wrecks;
	for (const colony::ThingView& View : Snapshot.things)
	{
		if (Me && View.category == colony::ThingCategory::Pawn && View.dead && Sim.defs().get(View.def).has("race.bandwidth") &&
			(!IsWalking() || Sim.special().beside(Pawn, View.id)))
		{
			Wrecks.Emplace(FMath::Square(View.x - Me->x) + FMath::Square(View.y - Me->y), &View);
		}
	}
	Wrecks.Sort([](const TPair<float, const colony::ThingView*>& L, const TPair<float, const colony::ThingView*>& R) { return L.Key < R.Key; });
	for (const TPair<float, const colony::ThingView*>& Wreck : Wrecks)
	{
		if (Stats.WreckRows >= PowersMaxRows)
		{
			break;
		}
		std::string Why;
		Sim.special().can(colony::SpecialKind::Raise, Pawn, Wreck.Value->id, Why);
		const FString Label = FString::Printf(TEXT("Raise the dead %s (%d steel, %d bandwidth)##Raise%u"), *PowersText(Sim.defs().get(Wreck.Value->def).label()),
			Sim.binders().raiseSteel(Wreck.Value->def), static_cast<int32>(Sim.defs().get(Wreck.Value->def).integer("race.bandwidth", 1)), static_cast<uint32>(Wreck.Value->id));
		if (PowersButton(Label, Why, TEXT("Two minutes of work beside it, less for a good crafter. The steel comes out of your storage")))
		{
			Order("raise", Wreck.Value->id);
		}
		++Stats.WreckRows;
	}
}
