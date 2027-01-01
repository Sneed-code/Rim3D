// The party's key and window (sneed 2027-01-01, docs/design/party.md).
#include "PartyPanelSubsystem.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"

#include <imgui.h>

#include "ColonyHudStyle.h"
#include "ColonyHudSubsystem.h"
#include "FrameCost.h"
#include "GunRangeSubsystem.h"
#include "KeyBindings.h"
#include "OverseerSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "ScreenNotices.h"
#include "SimSubsystem.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/PlayerParty.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <vector>

namespace
{
	TAutoConsoleVariable<int32> GPartyShowUi(TEXT("Party.UI"), 1, TEXT("1 lets the party key and its window work, 0 turns them off."), ECVF_Default);

	FAutoConsoleCommandWithWorld GPartyOpenCommand(
		TEXT("Party.Open"), TEXT("Opens or closes the party window."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (UPartyPanelSubsystem* Panel = World ? World->GetSubsystem<UPartyPanelSubsystem>() : nullptr)
			{
				Panel->SetOpen(!Panel->IsOpen());
			}
		}));

	constexpr int32 PartyNoticeKey = 0x50415254;
	constexpr int32 PartyGroupCount = 9;
	/** PartyCommand::map for the colony's own map while another one is viewed (any negative number is home to the sim). */
	constexpr int32 PartyHomeMap = -2;

	void PartyNotice(const FString& Text)
	{
		ScreenNotices::Add(Text, FColor(94, 212, 168), 4.0f, PartyNoticeKey);
	}

	const colony::Sim* PartyMapOf(const colony::Sim& Colony, int32 Tile)
	{
		return Tile < 0 ? &Colony : Colony.otherMap(Tile);
	}

	FString PartyName(const colony::Sim& Map, colony::Entity Pawn)
	{
		return Map.colonistOf(Pawn) ? UProtagonistSubsystem::ColonistLabel(Map, Pawn) : FString(TEXT("A machine"));
	}

	struct FPartyGroupCount
	{
		int32 People = 0;
		int32 In = 0;
	};

	void PartyCountGroups(const colony::Sim& Map, FPartyGroupCount (&Groups)[PartyGroupCount])
	{
		const entt::registry& Registry = Map.things().registry();
		for (const auto [Pawn, Member] : Registry.view<const colony::PartyMember>().each())
		{
			for (int32 Index = 0; Index < PartyGroupCount; ++Index)
			{
				if ((Member.groups & (1u << Index)) != 0)
				{
					++Groups[Index].People;
					Groups[Index].In += Member.in ? 1 : 0;
				}
			}
		}
	}
}

bool UPartyPanelSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UPartyPanelSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPartyPanelSubsystem, STATGROUP_Tickables);
}

USimSubsystem* UPartyPanelSubsystem::GetBridge() const
{
	UWorld* World = GetWorld();
	return World ? World->GetSubsystem<USimSubsystem>() : nullptr;
}

bool UPartyPanelSubsystem::IsWalking() const
{
	const UWorld* World = GetWorld();
	const UProtagonistSubsystem* Protagonist = World ? World->GetSubsystem<UProtagonistSubsystem>() : nullptr;
	return Protagonist && Protagonist->IsDirectMode() && Protagonist->GetControlled() != colony::kNoEntity;
}

bool UPartyPanelSubsystem::TakesEscape() const
{
	return bOpen || EscFrame == GFrameCounter;
}

void UPartyPanelSubsystem::GetPicked(TArray<colony::Entity>& Out) const
{
	Out.Reset();
	const UWorld* World = GetWorld();
	const USimSubsystem* Bridge = GetBridge();
	if (!World || !Bridge || !Bridge->GetSim())
	{
		return;
	}
	if (IsWalking())
	{
		const colony::Entity Looked = World->GetSubsystem<UProtagonistSubsystem>()->GetLookedAtColonist();
		const colony::ThingView* View = Looked != colony::kNoEntity ? Bridge->GetCurrentSnapshot().find(Looked) : nullptr;
		if (View && View->faction == 1 && !View->dead)
		{
			Out.Add(Looked);
		}
		return;
	}
	const UOverseerSubsystem* Overseer = World->GetSubsystem<UOverseerSubsystem>();
	if (!Overseer || !Overseer->IsOverseerActive())
	{
		return;
	}
	TArray<colony::Entity> Things;
	Overseer->GetSelectedThings(Things);
	for (const colony::Entity Thing : Things)
	{
		const colony::ThingView* View = Bridge->GetCurrentSnapshot().find(Thing);
		std::string Why;
		if (View && View->category == colony::ThingCategory::Pawn && (View->party != 0 || Bridge->GetSim()->playerParty().fits(Thing, Why)))
		{
			Out.Add(Thing);
		}
	}
}

void UPartyPanelSubsystem::Submit(colony::PartyCommand Command)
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

void UPartyPanelSubsystem::ToggleMembers(const TArray<colony::Entity>& Pawns)
{
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim() || !Bridge->GetColonySim() || Pawns.IsEmpty())
	{
		return;
	}
	colony::PartyCommand Command;
	Command.action = colony::PartyAction::Toggle;
	int32 Fresh = 0;
	for (const colony::Entity Pawn : Pawns)
	{
		Command.pawns.push_back(Pawn);
		const colony::ThingView* View = Bridge->GetCurrentSnapshot().find(Pawn);
		Fresh += View && View->party == 0 ? 1 : 0;
	}
	const bool bJoin = Fresh > 0;
	const int32 Count = bJoin ? Fresh : Pawns.Num();
	const FString Who = Count == 1 && Pawns.Num() == 1 ? PartyName(*Bridge->GetSim(), Pawns[0]) : FString::Printf(TEXT("%d people"), Count);
	const bool bHome = Bridge->GetSim() == Bridge->GetColonySim();
	const bool bCalled = Bridge->GetColonySim()->playerParty().state().called;
	Submit(MoveTemp(Command));
	PartyNotice(!bJoin ? FString::Printf(TEXT("%s: out of your party"), *Who)
		: bHome && !bCalled
		? FString::Printf(TEXT("%s: in your party. At home they go on with their own work; Shift+%s calls them to you"), *Who, *Rim3DKeys::GetKeyLabel(ERim3DAction::Party))
		: FString::Printf(TEXT("%s: in your party, coming with you"), *Who));
}

void UPartyPanelSubsystem::SetCalled(bool bCalled)
{
	colony::PartyCommand Command;
	Command.action = colony::PartyAction::Call;
	Command.on = bCalled;
	Submit(MoveTemp(Command));
	PartyNotice(bCalled ? TEXT("Your party comes to you and stays with you") : TEXT("At home your party goes about its own business"));
}

void UPartyPanelSubsystem::PressPartyKey()
{
	TArray<colony::Entity> Picked;
	GetPicked(Picked);
	if (Picked.IsEmpty() || bOpen)
	{
		bOpen = !bOpen;
		return;
	}
	ToggleMembers(Picked);
}

// ---- The tick ------------------------------------------------------------------------------------

void UPartyPanelSubsystem::UpdateCursor(bool bWant)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const UProtagonistSubsystem* Protagonist = World ? World->GetSubsystem<UProtagonistSubsystem>() : nullptr;
	const UColonyHudSubsystem* Hud = World ? World->GetSubsystem<UColonyHudSubsystem>() : nullptr;
	// As the inventory and powers windows: only over the walking view, never while the build screen or the menu has the mouse.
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

void UPartyPanelSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("party panel");
	Super::Tick(DeltaTime);
	USimSubsystem* Bridge = GetBridge();
	const UColonyHudSubsystem* Hud = GetWorld()->GetSubsystem<UColonyHudSubsystem>();
	if (!Bridge || !Bridge->GetSim() || !Bridge->GetColonySim() || GPartyShowUi.GetValueOnGameThread() == 0 || (Hud && Hud->IsMainMenuOpen()))
	{
		bOpen = false;
		UpdateCursor(false);
		return;
	}
	const UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>();
	const UGunRangeSubsystem* Range = GetWorld()->GetSubsystem<UGunRangeSubsystem>();
	const bool bPlaying = IsWalking() || (Overseer && Overseer->IsOverseerActive());
	const bool bRange = Range && Range->IsEnabled();  // the gun range's P calls a drone
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && bPlaying && !bRange && !(Hud && Hud->IsGameMenuBusy()))
	{
		bool bTyping = false;
		{
			const ImGui::FScopedContext ScopedContext;
			bTyping = ScopedContext && ImGui::GetIO().WantTextInput;
		}
		// Read past the block the window itself puts on the body's keys, so the same key closes it.
		const bool bPressed = bCursorTaken ? PC->WasInputKeyJustPressed(Rim3DKeys::Get(ERim3DAction::Party)) : Rim3DKeys::WasPressed(PC, ERim3DAction::Party);
		if (bPressed && !bTyping && !Rim3DKeys::IsCapturing())
		{
			if (PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift))
			{
				SetCalled(!Bridge->GetColonySim()->playerParty().state().called);
			}
			else
			{
				PressPartyKey();
			}
		}
		else if (bOpen && PC->WasInputKeyJustPressed(EKeys::Escape))
		{
			bOpen = false;
			EscFrame = GFrameCounter;
		}
	}
	const bool bShow = bOpen && bPlaying;
	UpdateCursor(bShow);
	if (bShow)
	{
		DrawWindow(*Bridge);
	}
	else if (IsWalking() && !Rim3DKeys::AreGameKeysBlocked())
	{
		DrawLine(*Bridge);
	}
}

// ---- Drawing -------------------------------------------------------------------------------------

void UPartyPanelSubsystem::DrawLine(USimSubsystem& Bridge)
{
	const std::vector<colony::PartyPerson> People = Bridge.GetColonySim()->party();
	if (People.empty())
	{
		return;
	}
	const ImGui::FScopedContext ScopedContext;
	const ImGuiViewport* Viewport = ScopedContext ? ImGui::GetMainViewport() : nullptr;
	if (!Viewport || Viewport->Size.x <= 0.0f || Viewport->Size.y <= 0.0f)
	{
		return;
	}
	int32 With = 0;
	int32 Waiting = 0;
	int32 Hurt = 0;
	int32 Away = 0;
	for (const colony::PartyPerson& One : People)
	{
		if (One.downed || One.dead)
		{
			++Hurt;
		}
		else if (One.waits)
		{
			++Waiting;
		}
		else if (One.with && One.sameMap)
		{
			++With;
		}
		else
		{
			++Away;
		}
	}
	FString Line = FString::Printf(TEXT("Party: %d with you"), With);
	Line += Waiting > 0 ? FString::Printf(TEXT(", %d waiting"), Waiting) : FString();
	Line += Away > 0 ? FString::Printf(TEXT(", %d elsewhere or at work"), Away) : FString();
	Line += Hurt > 0 ? FString::Printf(TEXT(", %d down"), Hurt) : FString();
	const float Scale = ColonyHud::ViewScale(Viewport);
	ColonyHud::ApplyFrameStyle(Scale);
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + 14.0f * Scale, Viewport->Pos.y + Viewport->Size.y * 0.56f), ImGuiCond_Always);
	const ImGuiWindowFlags Flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs;
	if (ImGui::Begin("##PartyLine", nullptr, Flags))
	{
		++Stats.LineFrames;
		ColonyHud::TextColored(Hurt > 0 ? ColonyHud::Warn() : ColonyHud::Accent(), Line);
	}
	ImGui::End();
}

void UPartyPanelSubsystem::DrawWindow(USimSubsystem& Bridge)
{
	const ImGui::FScopedContext ScopedContext;
	const ImGuiViewport* Viewport = ScopedContext ? ImGui::GetMainViewport() : nullptr;
	if (!Viewport || Viewport->Size.x <= 0.0f || Viewport->Size.y <= 0.0f)
	{
		return;
	}
	const float Scale = ColonyHud::ViewScale(Viewport);
	ColonyHud::ApplyFrameStyle(Scale);
	const float Width = 620.0f * Scale * FMath::Max(1.0f, ColonyHud::TextGrow());
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x * 0.5f, Viewport->Pos.y + 90.0f * Scale), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
	ImGui::SetNextWindowSizeConstraints(ImVec2(Width, 0.0f), ImVec2(Width, Viewport->Size.y * 0.75f));
	const ImGuiWindowFlags Flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
	if (ImGui::Begin("##PartyWindow", nullptr, Flags))
	{
		++Stats.WindowFrames;
		ColonyHud::Heading(TEXT("Your party"));
		const bool bCalled = Bridge.GetColonySim()->playerParty().state().called;
		if (ColonyHud::Button(bCalled ? TEXT("At home: with you##partycall") : TEXT("At home: own work##partycall"), bCalled))
		{
			SetCalled(!bCalled);
		}
		ColonyHud::Tip(FString::Printf(TEXT("On: at home too they come to you, stay near, do what you do and defend you. Off: they live and work as usual there. Away from home they are always with you (Shift+%s)"),
			*Rim3DKeys::GetKeyLabel(ERim3DAction::Party)));
		ImGui::SameLine();
		if (ColonyHud::Button(TEXT("Wait here##partywait")))
		{
			colony::PartyCommand Command;
			Command.action = colony::PartyAction::Wait;
			Submit(MoveTemp(Command));
		}
		ColonyHud::Tip(TEXT("Everybody stays where they are, looks after themselves and defends the place, until you have them come"));
		ImGui::SameLine();
		if (ColonyHud::Button(TEXT("Come along##partycome")))
		{
			colony::PartyCommand Command;
			Command.action = colony::PartyAction::Come;
			Submit(MoveTemp(Command));
		}
		ColonyHud::Tip(TEXT("Whoever was told to wait comes again"));
		ImGui::SameLine();
		if (ColonyHud::Button(TEXT("Send home##partyhome")))
		{
			colony::PartyCommand Command;
			Command.action = colony::PartyAction::SendHome;
			Submit(MoveTemp(Command));
		}
		ColonyHud::Tip(TEXT("Everybody leaves the party and goes home: from another place they travel back by themselves"));
		ImGui::SameLine();
		if (ColonyHud::Button(TEXT("Let all go##partyleave")))
		{
			colony::PartyCommand Command;
			Command.action = colony::PartyAction::Leave;
			Submit(MoveTemp(Command));
		}
		ColonyHud::Tip(TEXT("Everybody leaves the party and stays where they are. The groups stay"));
		ImGui::Separator();
		DrawGroups(Bridge, Scale);
		ImGui::Separator();
		DrawMembers(Bridge, Scale);
	}
	ImGui::End();
}

void UPartyPanelSubsystem::DrawGroups(USimSubsystem& Bridge, float Scale)
{
	FPartyGroupCount Groups[PartyGroupCount];
	const colony::Sim& Colony = *Bridge.GetColonySim();
	PartyCountGroups(Colony, Groups);
	for (const colony::OtherMap& Map : Colony.otherMaps())
	{
		PartyCountGroups(*Map.sim, Groups);
	}
	ColonyHud::TextColored(ColonyHud::TextMain(), TEXT("Groups: click one to take it along, click again to let it go"));
	for (int32 Index = 0; Index < PartyGroupCount; ++Index)
	{
		const FPartyGroupCount& Group = Groups[Index];
		const bool bIn = Group.People > 0 && Group.In == Group.People;
		if (Index > 0)
		{
			ImGui::SameLine(0.0f, 4.0f * Scale);
		}
		ImGui::BeginDisabled(Group.People == 0);
		if (ColonyHud::Button(FString::Printf(TEXT("%d: %d##partygroup%d"), Index + 1, Group.People, Index), bIn))
		{
			colony::PartyCommand Command;
			Command.action = bIn ? colony::PartyAction::LeaveGroup : colony::PartyAction::JoinGroup;
			Command.group = Index + 1;
			Submit(MoveTemp(Command));
		}
		ImGui::EndDisabled();
	}
	// Who a group is made of: whoever is selected, else the party as it is now.
	TArray<colony::Entity> Picked;
	if (!IsWalking())
	{
		GetPicked(Picked);
	}
	ColonyHud::TextColored(ColonyHud::TextDim(), Picked.IsEmpty() ? FString(TEXT("Keep the party as it is now as group:"))
		: FString::Printf(TEXT("Keep the %d selected as group:"), Picked.Num()));
	for (int32 Index = 0; Index < PartyGroupCount; ++Index)
	{
		if (Index > 0)
		{
			ImGui::SameLine(0.0f, 4.0f * Scale);
		}
		if (ColonyHud::Button(FString::Printf(TEXT("%d##partykeep%d"), Index + 1, Index)))
		{
			colony::PartyCommand Command;
			Command.action = colony::PartyAction::SetGroup;
			Command.group = Index + 1;
			if (!Picked.IsEmpty())
			{
				Command.pawns.assign(Picked.GetData(), Picked.GetData() + Picked.Num());
				Submit(MoveTemp(Command));
			}
			else
			{
				// The party may stand on several maps: cleared first, then each map's people are added.
				Submit(Command);
				TMap<int32, colony::PartyCommand> ByMap;
				for (const colony::PartyPerson& One : Colony.party())
				{
					colony::PartyCommand& Part = ByMap.FindOrAdd(One.tile, Command);
					Part.map = One.tile < 0 ? PartyHomeMap : One.tile;
					Part.on = true;
					Part.pawns.push_back(One.pawn);
				}
				for (TPair<int32, colony::PartyCommand>& Part : ByMap)
				{
					Submit(MoveTemp(Part.Value));
				}
			}
			PartyNotice(FString::Printf(TEXT("Group %d kept"), Index + 1));
		}
	}
}

void UPartyPanelSubsystem::DrawMembers(USimSubsystem& Bridge, float Scale)
{
	const colony::Sim& Colony = *Bridge.GetColonySim();
	const std::vector<colony::PartyPerson> People = Colony.party();
	Stats.Rows = static_cast<int32>(People.size());
	if (People.empty())
	{
		ImGui::PushTextWrapPos(0.0f);
		ColonyHud::TextColored(ColonyHud::TextDim(), FString::Printf(
			TEXT("Nobody is in it. Select your people (click, drag a box, or the faces at the top) and press %s, or look at somebody while you walk and press %s."),
			*Rim3DKeys::GetKeyLabel(ERim3DAction::Party), *Rim3DKeys::GetKeyLabel(ERim3DAction::Party)));
		ImGui::PopTextWrapPos();
		return;
	}
	ColonyHud::TextColored(ColonyHud::TextMain(), FString::Printf(TEXT("%d in the party"), static_cast<int32>(People.size())));
	const float Row = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y;
	const float Height = FMath::Min(Row * static_cast<float>(People.size()) + 12.0f * Scale, Row * 11.0f);
	colony::PartyCommand Command;
	bool bSend = false;
	if (ImGui::BeginChild("##partymembers", ImVec2(0.0f, Height), ImGuiChildFlags_Borders))
	{
		const float Wide = ImGui::GetContentRegionAvail().x;
		ImGuiListClipper Clipper;  // a party of hundreds draws the rows in sight only
		Clipper.Begin(static_cast<int>(People.size()), Row);
		while (Clipper.Step())
		{
			for (int Index = Clipper.DisplayStart; Index < Clipper.DisplayEnd; ++Index)
			{
				const colony::PartyPerson& One = People[static_cast<size_t>(Index)];
				const colony::Sim* Map = PartyMapOf(Colony, One.tile);
				if (!Map)
				{
					ImGui::Dummy(ImVec2(1.0f, ImGui::GetFrameHeight()));
					continue;
				}
				ImGui::PushID(Index);
				ImGui::AlignTextToFramePadding();
				ColonyHud::TextColored(One.dead || One.downed ? ColonyHud::Warn() : ColonyHud::TextMain(), PartyName(*Map, One.pawn));
				ImGui::SameLine(Wide * 0.32f);
				FString State = One.dead ? TEXT("dead") : One.downed ? TEXT("down") : One.waits ? TEXT("waits") : One.with ? TEXT("with you") : TEXT("own work");
				if (!One.sameMap)
				{
					const std::string Place = One.tile < 0 ? std::string("home") : Colony.placeName(One.tile);
					State += FString::Printf(TEXT(", %s"), UTF8_TO_TCHAR(Place.c_str()));
				}
				ColonyHud::TextColored(ColonyHud::TextDim(), State);
				const auto Send = [&](colony::PartyAction Action)
				{
					Command.action = Action;
					Command.pawns = {One.pawn};
					Command.map = One.tile < 0 ? PartyHomeMap : One.tile;
					bSend = true;
				};
				ImGui::SameLine(Wide * 0.62f);
				if (!One.dead && ColonyHud::Button(One.waits ? TEXT("Come##one") : TEXT("Wait##one")))
				{
					Send(One.waits ? colony::PartyAction::Come : colony::PartyAction::Wait);
				}
				ImGui::SameLine();
				if (One.tile >= 0 && !One.dead)
				{
					if (ColonyHud::Button(TEXT("Home##one")))
					{
						Send(colony::PartyAction::SendHome);
					}
					ColonyHud::Tip(TEXT("Leaves the party and travels home by themselves"));
					ImGui::SameLine();
				}
				if (ColonyHud::Button(TEXT("Leave##one")))
				{
					Send(colony::PartyAction::Leave);
				}
				ImGui::PopID();
			}
		}
	}
	ImGui::EndChild();
	if (bSend)
	{
		Submit(MoveTemp(Command));  // after the list, which a step of a paused game would change under it
	}
}
