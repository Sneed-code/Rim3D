// The main character's full-screen profile: opening, pausing, the pages. The live picture is CharacterProfilePortrait.cpp.
// Everything is laid out on a 1920 x 1080 page that is scaled to the screen (FCpCanvas), centred on wider ones.
#include "CharacterProfileSubsystem.h"

#include "Engine/Engine.h"
#include "Engine/Texture.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"

#include <imgui.h>

#include "CharacterProfileCanvas.h"
#include "ColonyHudStyle.h"
#include "ColonyHudSubsystem.h"
#include "FrameCost.h"
#include "HudIcons.h"
#include "InventoryPanelSubsystem.h"
#include "ItemIconTile.h"
#include "ItemTooltip.h"
#include "KeyBindings.h"
#include "PawnActor.h"
#include "ProtagonistSubsystem.h"
#include "RoadSubsystem.h"
#include "ShieldBeltText.h"
#include "SimSubsystem.h"
#include "ActionBar.h"

#include "ColonySim/Apparel.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/GearChoice.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Medicine.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Temperature.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <vector>

namespace
{
	TAutoConsoleVariable<int32> GCpShowUi(
		TEXT("Profile.UI"), 1, TEXT("1 lets the main character's profile open, 0 hides it."), ECVF_Default);

	UCharacterProfileSubsystem* CpOf(UWorld* World)
	{
		return World ? World->GetSubsystem<UCharacterProfileSubsystem>() : nullptr;
	}

	FAutoConsoleCommandWithWorldAndArgs GCpOpenCommand(
		TEXT("Profile.Open"), TEXT("Profile.Open [gear|workshop|health|skills|talents|persona] opens the main character's profile on that page."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (UCharacterProfileSubsystem* Profile = CpOf(World))
			{
				ECharacterPage Wanted = ECharacterPage::Gear;
				for (int32 Index = 0; Args.Num() > 0 && Index < static_cast<int32>(ECharacterPage::Count); ++Index)
				{
					if (Args[0].Equals(UCharacterProfileSubsystem::PageName(static_cast<ECharacterPage>(Index)), ESearchCase::IgnoreCase))
					{
						Wanted = static_cast<ECharacterPage>(Index);
					}
				}
				Profile->OpenPage(Wanted);
			}
		}));

	FAutoConsoleCommandWithWorld GCpCloseCommand(
		TEXT("Profile.Close"), TEXT("Closes the main character's profile."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (UCharacterProfileSubsystem* Profile = CpOf(World))
			{
				Profile->SetOpen(false);
			}
		}));

	/** Within this many metres a lying item shows under Within reach (the sim's reach for Take is 2 m). */
	constexpr float CpReachMetres = 2.0f;
	constexpr int32 CpGlowAlpha = 20;  // the page's jade glow at mid-height, out of 255

	/** A box with a thing's picture and its count, like the old inventory window's. */
	FCpClick CpItemBox(const FCpCanvas& C, UWorld* World, const colony::Sim& Sim, const char* Id, colony::DefId Def, int32 Count, int32 Quality, float X, float Y, float Size)
	{
		const FCpClick Click = CpPress(C, Id, X, Y, Size, Size);
		C.Fill(X, Y, Size, Size, CpBoxBg());
		if (Def.valid())
		{
			if (UTexture* Picture = ItemIconTile::Get(World, Def))
			{
				C.Icon(Picture, X + 5.0f, Y + 5.0f, Size - 10.0f);
			}
			else
			{
				C.Text(X + 5.0f, Y + 5.0f, 16.0f, ColonyHud::TextMain(), CpLabel(Sim, Def), 0.0f, Size - 10.0f);
			}
			if (Count > 1)
			{
				const FString Number = FString::FromInt(Count);
				C.Text(X + Size - 5.0f, Y + Size - 24.0f, 20.0f, ImVec4(0.0f, 0.0f, 0.0f, 0.9f), Number, 1.0f);
				C.Text(X + Size - 7.0f, Y + Size - 26.0f, 20.0f, ColonyHud::TextMain(), Number, 1.0f);
			}
		}
		const ImU32 QualityEdge = Def.valid() ? ItemTooltip::QualityEdge(Quality) : 0;
		const ImU32 EdgeColor = Click.bHovered ? ImGui::GetColorU32(ColonyHud::Accent()) : QualityEdge != 0 ? QualityEdge : ImGui::GetColorU32(ColonyHud::ButtonBorder());
		C.Draw->AddRect(C.At(X, Y), C.At(X + Size, Y + Size), EdgeColor, 0.0f, (Click.bHovered || QualityEdge != 0 ? 2.0f : 1.0f) * C.S);
		return Click;
	}

	/** Drags the thing the last item shows. */
	void CpDrag(const FCpCanvas& C, UWorld* World, const colony::Sim& Sim, const char* Type, colony::Entity Item, colony::DefId Def)
	{
		if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID))
		{
			const uint32 Raw = static_cast<uint32>(entt::to_integral(Item));
			ImGui::SetDragDropPayload(Type, &Raw, sizeof(Raw));
			if (UTexture* Picture = ItemIconTile::Get(World, Def))
			{
				ImGui::Image(ImTextureRef(Picture), ImVec2(64.0f * C.S, 64.0f * C.S));
			}
			ColonyHud::Text(CpLabel(Sim, Def));
			ImGui::EndDragDropSource();
		}
	}

	/** Takes a thing dropped on the last item. */
	bool CpDrop(const char* Type, colony::Entity& OutItem)
	{
		bool bDropped = false;
		if (ImGui::BeginDragDropTarget())
		{
			if (const ImGuiPayload* Payload = ImGui::AcceptDragDropPayload(Type); Payload && Payload->DataSize == sizeof(uint32))
			{
				uint32 Raw = 0;
				FMemory::Memcpy(&Raw, Payload->Data, sizeof(Raw));
				OutItem = static_cast<colony::Entity>(Raw);
				bDropped = true;
			}
			ImGui::EndDragDropTarget();
		}
		return bDropped;
	}

	const TCHAR* CpSkillIcon(const std::string& Skill)
	{
		struct FCpSkillIcon
		{
			const char* Skill;
			const TCHAR* Icon;
		};
		static const FCpSkillIcon Icons[] = {
			{"Shooting", TEXT("work_hunting")}, {"Melee", TEXT("pawn_draft")}, {"Construction", TEXT("work_construction")},
			{"Mining", TEXT("work_mining")}, {"Cooking", TEXT("work_cooking")}, {"Plants", TEXT("work_growing")},
			{"Animals", TEXT("work_handling")}, {"Crafting", TEXT("work_crafting")}, {"Artistic", TEXT("work_art")},
			{"Medicine", TEXT("work_doctor")}, {"Social", TEXT("work_warden")}, {"Intellectual", TEXT("work_research")},
		};
		for (const FCpSkillIcon& Entry : Icons)
		{
			if (Skill == Entry.Skill)
			{
				return Entry.Icon;
			}
		}
		return TEXT("work_skills");
	}

	/** A talent's place in the tree: under the first talent it needs, side by side when several need the same one. */
	struct FCpTalentSpot
	{
		const colony::Def* Def = nullptr;
		int32 Column = 0;
		int32 Row = 0;
		int32 Parent = INDEX_NONE;
	};

	TArray<FCpTalentSpot> CpTalentTree(const colony::DefDatabase& Defs, const std::string& TreeName)
	{
		TArray<const colony::Def*> All;
		for (const colony::DefId Id : Defs.idsOfKind("Talents"))
		{
			if (Defs.get(Id).text("tree") == TreeName && !Defs.get(Id).has("move"))
			{
				All.Add(&Defs.get(Id));
			}
		}
		const auto ParentOf = [&All](const colony::Def& Talent) -> const colony::Def*
		{
			for (const std::string& Name : Talent.keys("requires"))
			{
				for (const colony::Def* Other : All)
				{
					if (Other->defName() == Name)
					{
						return Other;
					}
				}
			}
			return nullptr;
		};
		TArray<FCpTalentSpot> Out;
		// Places written in the data (column, row): used when every talent of the tree has one, so that they are easy to move about.
		if (All.Num() > 0 && !All.ContainsByPredicate([](const colony::Def* Talent) { return !Talent->has("column") || !Talent->has("row"); }))
		{
			for (const colony::Def* Talent : All)
			{
				Out.Add(FCpTalentSpot{Talent, FMath::Clamp(static_cast<int32>(Talent->integer("column", 0)), 0, 5), FMath::Clamp(static_cast<int32>(Talent->integer("row", 0)), 0, 12), INDEX_NONE});
			}
			for (FCpTalentSpot& Spot : Out)
			{
				const colony::Def* Needed = ParentOf(*Spot.Def);
				Spot.Parent = Needed ? Out.IndexOfByPredicate([Needed](const FCpTalentSpot& Other) { return Other.Def == Needed; }) : INDEX_NONE;
			}
			return Out;
		}
		int32 NextColumn = 0;
		// Every branch from its root down; a second child opens a column of its own beside the first.
		const std::function<void(const colony::Def*, int32, int32, int32)> Place = [&](const colony::Def* Talent, int32 Column, int32 Row, int32 Parent)
		{
			if (Row > 12)
			{
				return;  // (a ring of talents that need each other)
			}
			const int32 Me = Out.Add(FCpTalentSpot{Talent, Column, Row, Parent});
			bool bFirst = true;
			for (const colony::Def* Other : All)
			{
				if (ParentOf(*Other) == Talent)
				{
					const int32 Under = bFirst ? Column : NextColumn++;
					bFirst = false;
					Place(Other, Under, Row + 1, Me);
				}
			}
		};
		for (const colony::Def* Talent : All)
		{
			if (!ParentOf(*Talent))
			{
				const int32 Column = NextColumn++;
				Place(Talent, Column, 0, INDEX_NONE);
			}
		}
		return Out;
	}

	/** The tree's move: the talent used with a key (talents.md), or null. */
	const colony::Def* CpTalentMove(const colony::DefDatabase& Defs, const std::string& TreeName)
	{
		for (const colony::DefId Id : Defs.idsOfKind("Talents"))
		{
			if (Defs.get(Id).has("move") && Defs.get(Id).text("tree") == TreeName)
			{
				return &Defs.get(Id);
			}
		}
		return nullptr;
	}

	int32 CpRankOf(const colony::TalentView* Talents, colony::DefId Talent)
	{
		if (Talents)
		{
			for (const colony::TalentRankView& Rank : Talents->ranks)
			{
				if (Rank.talent.value == Talent.value)
				{
					return Rank.rank;
				}
			}
		}
		return 0;
	}
}

// ---- Setup -------------------------------------------------------------------------------------

bool UCharacterProfileSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UCharacterProfileSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UCharacterProfileSubsystem, STATGROUP_Tickables);
}

void UCharacterProfileSubsystem::Deinitialize()
{
	if (bInputHeld)
	{
		Rim3DKeys::SetGameKeysBlocked(false);  // the block outlives the world
		bInputHeld = false;
	}
	bOpen = false;
	Super::Deinitialize();
}

USimSubsystem* UCharacterProfileSubsystem::GetBridge() const
{
	UWorld* World = GetWorld();
	return World ? World->GetSubsystem<USimSubsystem>() : nullptr;
}

const TCHAR* UCharacterProfileSubsystem::PageName(ECharacterPage InPage)
{
	switch (InPage)
	{
		case ECharacterPage::Gear: return TEXT("Gear");
		case ECharacterPage::Health: return TEXT("Health");
		case ECharacterPage::Skills: return TEXT("Skills");
		case ECharacterPage::Talents: return TEXT("Talents");
		case ECharacterPage::Workshop: return TEXT("Workshop");
		case ECharacterPage::Persona: return TEXT("Persona");
		default: return TEXT("");
	}
}

colony::Entity UCharacterProfileSubsystem::GetCharacter() const
{
	UWorld* World = GetWorld();
	const UProtagonistSubsystem* Protagonist = World ? World->GetSubsystem<UProtagonistSubsystem>() : nullptr;
	return Protagonist ? Protagonist->FindProtagonist() : colony::kNoEntity;
}

void UCharacterProfileSubsystem::SetOpen(bool bInOpen)
{
	if (bInOpen == bOpen)
	{
		return;
	}
	UWorld* World = GetWorld();
	USimSubsystem* Bridge = GetBridge();
	if (bInOpen)
	{
		if (!World || !Bridge || !Bridge->GetSim() || GCpShowUi.GetValueOnGameThread() == 0)
		{
			return;
		}
		const UColonyHudSubsystem* Hud = World->GetSubsystem<UColonyHudSubsystem>();
		if (Hud && (Hud->IsMainMenuOpen() || Hud->IsGameMenuOpen()))
		{
			return;
		}
		// The build screen over the walking view and the small inventory window give way: they hold the mouse too.
		if (UProtagonistSubsystem* Protagonist = World->GetSubsystem<UProtagonistSubsystem>(); Protagonist && Protagonist->IsBuildUiOpen())
		{
			Protagonist->CloseBuildUi();
		}
		if (UInventoryPanelSubsystem* Inventory = World->GetSubsystem<UInventoryPanelSubsystem>())
		{
			Inventory->SetOpen(false);
		}
		SpeedBefore = Bridge->GetSpeed();
		Bridge->SetSpeed(0);
		PortraitYaw = 0.0f;
		WorkshopAsked = -1;
		PersonaShown = -1;
		PersonaHeard = -1;
		if (Page == ECharacterPage::Persona && !Bridge->GetCurrentSnapshot().persona.def.valid())
		{
			Page = ECharacterPage::Gear;  // another game, in which it hasn't been found
		}
		bOpen = true;
		return;
	}
	bOpen = false;
	if (Bridge && Bridge->GetSim())
	{
		Bridge->SetSpeed(SpeedBefore);
	}
}

void UCharacterProfileSubsystem::OpenPage(ECharacterPage InPage)
{
	Page = InPage < ECharacterPage::Count ? InPage : ECharacterPage::Gear;
	SetOpen(true);
}

void UCharacterProfileSubsystem::Submit(colony::Command Command)
{
	USimSubsystem* Bridge = GetBridge();
	if (!Bridge)
	{
		return;
	}
	if (bDrawing)
	{
		Clicked.push_back(std::move(Command));
		return;
	}
	Bridge->Submit(std::move(Command));
	++Stats.CommandsSent;
	// Commands are applied by the next step; the game is paused here, so one step makes the change show at once.
	if (Bridge->GetSpeed() == 0)
	{
		Bridge->StepOnce();
	}
}

bool UCharacterProfileSubsystem::BuyTalent(const FString& Talent)
{
	const colony::Entity Pawn = GetCharacter();
	if (Pawn == colony::kNoEntity)
	{
		return false;
	}
	Submit(colony::SpendTalentPointCommand{Pawn, std::string(TCHAR_TO_UTF8(*Talent))});
	return true;
}

bool UCharacterProfileSubsystem::SendInventory(const char* Action, colony::Entity Item, int32 Count)
{
	const colony::Entity Pawn = GetCharacter();
	if (Pawn == colony::kNoEntity)
	{
		return false;
	}
	Submit(colony::InventoryCommand{Pawn, Action, Item, Count});
	return true;
}

// ---- The mouse and the keys ----------------------------------------------------------------------

void UCharacterProfileSubsystem::HoldInput(bool bWant)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const UProtagonistSubsystem* Protagonist = World ? World->GetSubsystem<UProtagonistSubsystem>() : nullptr;
	const UColonyHudSubsystem* Hud = World ? World->GetSubsystem<UColonyHudSubsystem>() : nullptr;
	const bool bWalking = Protagonist && Protagonist->IsDirectMode() && !(Hud && Hud->IsMainMenuOpen());
	if (bWant)
	{
		if (!Rim3DKeys::AreGameKeysBlocked())
		{
			Rim3DKeys::SetGameKeysBlocked(true);  // (the small inventory window lets go of them a frame after it closes)
		}
		// B and L read through that block: held off too, their windows would open under this one.
		Rim3DKeys::SetSuppressed(ERim3DAction::BuildMode, true);
		Rim3DKeys::SetSuppressed(ERim3DAction::EventsWindow, true);
		if (PC && bWalking)
		{
			++Stats.CursorFrames;
			if (!bInputHeld || !PC->bShowMouseCursor)
			{
				PC->bShowMouseCursor = true;
				FInputModeGameAndUI InputMode;
				InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
				InputMode.SetHideCursorDuringCapture(false);
				PC->SetInputMode(InputMode);
				int32 ViewWide = 0;
				int32 ViewHigh = 0;
				PC->GetViewportSize(ViewWide, ViewHigh);
				if (!bInputHeld && ViewWide > 0 && ViewHigh > 0)
				{
					PC->SetMouseLocation(ViewWide / 2, ViewHigh / 2);
				}
			}
		}
		bInputHeld = true;
		return;
	}
	if (!bInputHeld)
	{
		return;
	}
	bInputHeld = false;
	Rim3DKeys::SetSuppressed(ERim3DAction::BuildMode, false);
	Rim3DKeys::SetSuppressed(ERim3DAction::EventsWindow, false);
	if (!(Protagonist && Protagonist->IsBuildUiOpen()))
	{
		Rim3DKeys::SetGameKeysBlocked(false);
	}
	if (PC && bWalking && !(Hud && Hud->IsGameMenuOpen()))
	{
		PC->bShowMouseCursor = false;
		PC->SetInputMode(FInputModeGameOnly());
	}
}

// ---- The tick ------------------------------------------------------------------------------------

void UCharacterProfileSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("character profile");
	Super::Tick(DeltaTime);
	USimSubsystem* Bridge = GetBridge();
	UWorld* World = GetWorld();
	if (!Bridge || !Bridge->GetSim() || !World)
	{
		bOpen = false;
		HoldInput(false);
		EndPortrait();
		return;
	}
	const UColonyHudSubsystem* Hud = World->GetSubsystem<UColonyHudSubsystem>();
	const UProtagonistSubsystem* Protagonist = World->GetSubsystem<UProtagonistSubsystem>();
	if (bOpen && (GCpShowUi.GetValueOnGameThread() == 0 || (Hud && (Hud->IsMainMenuOpen() || Hud->IsGameMenuOpen()))))
	{
		SetOpen(false);
	}
	if (const APlayerController* PC = World->GetFirstPlayerController())
	{
		const bool bMenus = Hud && (Hud->IsMainMenuOpen() || Hud->IsGameMenuBusy());
		{
			// Enter also ends a name or a search being typed.
			const ImGui::FScopedContext ScopedContext;
			TypedFrame = ScopedContext && ImGui::GetIO().WantTextInput ? GFrameCounter : TypedFrame;
		}
		const bool bTyping = TypedFrame != 0 && GFrameCounter <= TypedFrame + 2;
		// It is also the end of a road being drawn, and with Alt the window's full screen.
		const URoadSubsystem* Roads = World->GetSubsystem<URoadSubsystem>();
		const bool bEnterTaken = !bOpen && ((Roads && Roads->IsToolActive()) || PC->IsInputKeyDown(EKeys::LeftAlt) || PC->IsInputKeyDown(EKeys::RightAlt));
		if (!bMenus && !bEnterTaken && !bTyping && Rim3DKeys::WasPressed(PC, ERim3DAction::CharacterProfile))
		{
			const colony::ThingView* Me = Bridge->GetCurrentSnapshot().find(GetCharacter());
			if (bOpen)
			{
				SetOpen(false);
			}
			else if (Me && !Me->dead)
			{
				SetOpen(true);
			}
		}
		else if (bOpen && Protagonist && Protagonist->IsDirectMode() && PC->WasInputKeyJustPressed(EKeys::Escape))
		{
			SetOpen(false);
			EscFrame = GFrameCounter;  // (over the overseer view Esc closes it as it does any tab of the bar)
		}
	}
	HoldInput(bOpen);
	if (!bOpen)
	{
		EndPortrait();
		return;
	}
	// Nothing runs behind it, whatever key or window set the speed.
	if (Bridge->GetSpeed() != 0)
	{
		Bridge->SetSpeed(0);
	}
	if (Page == ECharacterPage::Gear || Page == ECharacterPage::Health)
	{
		UpdatePortrait(*Bridge, DeltaTime);
	}
	bDrawing = true;
	DrawScreen(*Bridge);
	bDrawing = false;
	std::vector<colony::Command> Sent;
	Sent.swap(Clicked);
	for (colony::Command& Command : Sent)
	{
		Submit(std::move(Command));
	}
}

// ---- The page ------------------------------------------------------------------------------------

void UCharacterProfileSubsystem::DrawScreen(USimSubsystem& Bridge)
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
	ColonyHud::ApplyFrameStyle(ColonyHud::ViewScale(Viewport));
	ImGui::SetNextWindowPos(Viewport->Pos, ImGuiCond_Always);
	ImGui::SetNextWindowSize(Viewport->Size, ImGuiCond_Always);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
	ImGui::PushStyleColor(ImGuiCol_WindowBg, CpPage());
	const ImGuiWindowFlags Flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
		ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoScrollWithMouse;
	const bool bShown = ImGui::Begin(ColonyHud::CoverName(), nullptr, Flags);
	ImGui::PopStyleColor();
	ImGui::PopStyleVar(2);
	if (!bShown)
	{
		ImGui::End();
		return;
	}
	ColonyHud::CoverScreen();

	FCpCanvas C;
	C.Draw = ImGui::GetWindowDrawList();
	C.S = FMath::Min(Viewport->Size.x / 1920.0f, Viewport->Size.y / 1080.0f);
	C.Origin = ImVec2(Viewport->Pos.x + (Viewport->Size.x - 1920.0f * C.S) * 0.5f, Viewport->Pos.y + (Viewport->Size.y - 1080.0f * C.S) * 0.5f);
	// A jade glow rising from the middle, over the whole screen.
	{
		const ImVec2 From = Viewport->Pos;
		const ImVec2 To(From.x + Viewport->Size.x, From.y + Viewport->Size.y);
		const float Mid = From.y + Viewport->Size.y * 0.5f;
		const ImU32 Glow = IM_COL32(94, 212, 168, CpGlowAlpha);
		const ImU32 None = IM_COL32(94, 212, 168, 0);
		C.Draw->AddRectFilledMultiColor(From, ImVec2(To.x, Mid), None, None, Glow, Glow);
		C.Draw->AddRectFilledMultiColor(ImVec2(From.x, Mid), To, Glow, Glow, None, None);
	}

	const colony::Sim& Sim = *Bridge.GetSim();
	const colony::Snapshot& Snap = Bridge.GetCurrentSnapshot();
	const colony::Entity Pawn = GetCharacter();
	const colony::ThingView* View = Pawn != colony::kNoEntity ? Snap.find(Pawn) : nullptr;
	const colony::TalentView* Talents = nullptr;
	for (const colony::TalentView& Entry : Snap.talents)
	{
		if (Entry.pawn == Pawn)
		{
			Talents = &Entry;
		}
	}
	FString Name = TEXT("Your character");
	if (const colony::Colonist* Colonist = Pawn != colony::kNoEntity ? Sim.colonistOf(Pawn) : nullptr)
	{
		const FString First = UTF8_TO_TCHAR(Colonist->firstName.c_str());
		const FString Last = UTF8_TO_TCHAR(Colonist->lastName.c_str());
		const FString Nick = UTF8_TO_TCHAR(Colonist->nickName.c_str());
		Name = Nick.IsEmpty() || Nick == First || Nick == Last ? (First + TEXT(" ") + Last).TrimStartAndEnd() : FString::Printf(TEXT("%s \"%s\" %s"), *First, *Nick, *Last);
	}
	DrawHeader(C, Sim, Talents, Snap.persona, Name);
	++Stats.PageFrames[static_cast<int32>(Page)];
	if (!View || View->dead)
	{
		C.Text(960.0f, 500.0f, 30.0f, ColonyHud::TextDim(), TEXT("You have no main character alive in this game."), 0.5f);
	}
	else
	{
		switch (Page)
		{
			case ECharacterPage::Gear: DrawGear(C, Sim, Snap, *View); break;
			case ECharacterPage::Workshop: DrawWorkshop(C, Sim, *View); break;
			case ECharacterPage::Health: DrawHealth(C, Sim, *View); break;
			case ECharacterPage::Skills: DrawSkills(C, Sim, *View); break;
			case ECharacterPage::Talents: DrawTalents(C, Sim, Talents); break;
			case ECharacterPage::Persona: DrawPersona(C, Sim, Snap); break;
			default: break;
		}
	}
	// (ImGui wants an item after a cursor move, or it complains that the window was stretched)
	ImGui::SetCursorScreenPos(C.At(0.0f, 0.0f));
	ImGui::Dummy(ImVec2(1.0f, 1.0f));
	ImGui::End();
}

void UCharacterProfileSubsystem::DrawHeader(const FCpCanvas& C, const colony::Sim& Sim, const colony::TalentView* Talents, const colony::PersonaView& Persona, const FString& Name)
{
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	const float Under = C.At(0.0f, 112.0f).y;
	C.Draw->AddRectFilled(Viewport->Pos, ImVec2(Viewport->Pos.x + Viewport->Size.x, Under), IM_COL32(6, 10, 8, 225));
	C.Draw->AddLine(ImVec2(Viewport->Pos.x, Under), ImVec2(Viewport->Pos.x + Viewport->Size.x, Under), IM_COL32(94, 212, 168, 90), FMath::Max(1.0f, C.S));

	// The level in its diamond, the name, the way to the next level.
	const int32 Level = Talents ? Talents->level : 1;
	const bool bTop = Talents && Talents->xpForNextPoint == 0;
	const int64 Into = Talents ? static_cast<int64>(Talents->xp - Talents->xpForThisLevel) : 0;
	const int64 Need = Talents ? static_cast<int64>(Talents->xpForNextPoint - Talents->xpForThisLevel) : 0;
	const ImVec2 Diamond[] = {C.At(90.0f, 14.0f), C.At(132.0f, 56.0f), C.At(90.0f, 98.0f), C.At(48.0f, 56.0f)};
	C.Draw->AddConvexPolyFilled(Diamond, 4, ImGui::GetColorU32(ColonyHud::AccentDark()));
	for (int32 Index = 0; Index < 4; ++Index)
	{
		C.Draw->AddLine(Diamond[Index], Diamond[(Index + 1) % 4], ImGui::GetColorU32(ColonyHud::Accent()), 2.0f * C.S);
	}
	C.Text(90.0f, 38.0f, 36.0f, ColonyHud::TextMain(), FString::FromInt(Level), 0.5f);
	C.Text(152.0f, 12.0f, 31.0f, ColonyHud::TextMain(), C.Fit(Name, 31.0f, 440.0f));
	C.Text(152.0f, 50.0f, 21.0f, ColonyHud::TextDim(), bTop ? FString::Printf(TEXT("Level %d, the top"), Level)
		: FString::Printf(TEXT("Level %d,  %lld of %lld XP to level %d"), Level, Into, Need, Level + 1));
	C.Bar(152.0f, 84.0f, 400.0f, 9.0f, bTop ? 1.0f : Need > 0 ? static_cast<float>(static_cast<double>(Into) / static_cast<double>(Need)) : 0.0f, ColonyHud::Accent());
	if (CpPress(C, "##cplevel", 48.0f, 10.0f, 510.0f, 94.0f).bHovered)
	{
		CpTip(TEXT("Your level"), FString::Printf(TEXT("Finished quests give you experience. Every level gives you one talent point and one trait point, and a little more health.\nHealth from levels: +%.0f%%.  Trait points: %d (nothing to spend them on yet)."),
			Talents ? FMath::Max(0.0f, Talents->hpFactor - 1.0f) * 100.0f : 0.0f, Talents ? Talents->traitPoints : 0));
	}

	// The pages.
	const float TabWide = 176.0f;
	const bool bPersona = Persona.def.valid();
	const int32 Tabs = static_cast<int32>(ECharacterPage::Count) - (bPersona ? 0 : 1);  // its page is the last one
	const float TabsLeft = bPersona ? 1664.0f - TabWide * Tabs : 1000.0f - TabWide * Tabs * 0.5f;  // clear of the name and of Close
	for (int32 Index = 0; Index < Tabs; ++Index)
	{
		const ECharacterPage Which = static_cast<ECharacterPage>(Index);
		const float X = TabsLeft + Index * TabWide;
		ImGui::PushID(Index);
		const FCpClick Click = CpPress(C, "##cptab", X, 48.0f, TabWide, 64.0f);
		ImGui::PopID();
		const bool bOn = Page == Which;
		if (bOn)
		{
			C.Draw->AddRectFilledMultiColor(C.At(X, 48.0f), C.At(X + TabWide, 112.0f), IM_COL32(20, 66, 51, 0), IM_COL32(20, 66, 51, 0), IM_COL32(20, 66, 51, 255), IM_COL32(20, 66, 51, 255));
			C.Fill(X, 109.0f, TabWide, 3.0f, ColonyHud::Accent());
		}
		const int32 Free = Which == ECharacterPage::Talents && Talents ? Talents->pointsFree : Which == ECharacterPage::Persona ? Persona.unheard : 0;
		const FString TabName = Which == ECharacterPage::Persona && bPersona ? CpLabel(Sim, Persona.def) : FString(PageName(Which));
		C.Text(X + TabWide * 0.5f - (Free > 0 ? 14.0f : 0.0f), 68.0f, 24.0f, bOn || Click.bHovered ? ColonyHud::TextMain() : ColonyHud::TextDim(), TabName.ToUpper(), 0.5f);
		if (Free > 0)
		{
			C.Draw->AddCircleFilled(C.At(X + TabWide - 22.0f, 80.0f), 14.0f * C.S, ImGui::GetColorU32(ColonyHud::Ember()));
			C.Text(X + TabWide - 22.0f, 70.0f, 20.0f, ImVec4(0.05f, 0.03f, 0.02f, 1.0f), FString::FromInt(Free), 0.5f);
		}
		if (Click.bLeft)
		{
			Page = Which;
			PersonaShown = -1;
		}
	}

	C.Text(CpRight, 16.0f, 20.0f, ColonyHud::Ember(), TEXT("GAME PAUSED"), 1.0f);
	if (CpButton(C, "##cpclose", CpRight - 190.0f, 52.0f, 190.0f, 42.0f, FString::Printf(TEXT("Close (%s / Esc)"), *Rim3DKeys::GetKeyLabel(ERim3DAction::CharacterProfile))))
	{
		SetOpen(false);
	}
}

void UCharacterProfileSubsystem::DrawPortrait(const FCpCanvas& C, float X, float Y, float W, float H)
{
	ImGui::SetCursorScreenPos(C.At(X, Y));
	ImGui::InvisibleButton("##cpportrait", ImVec2(W * C.S, H * C.S));
	if (ImGui::IsItemActive())
	{
		PortraitYaw = FMath::Fmod(PortraitYaw - ImGui::GetIO().MouseDelta.x / FMath::Max(0.1f, C.S) * 0.5f, 360.0f);
	}
	if (!bPortraitReady || !PortraitTarget)
	{
		C.Text(X + W * 0.5f, Y + H * 0.5f, 22.0f, ColonyHud::TextFaint(), TEXT("..."), 0.5f);
		return;
	}
	C.Draw->AddImage(ImTextureRef(PortraitTarget.Get()), C.At(X, Y), C.At(X + W, Y + H));
	// Its edges melt into the page, which glows most at mid-height (DrawScreen): the same colour, height by height.
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	const auto PageAt = [&](float PageY, float Alpha)
	{
		const float Half = Viewport->Size.y * 0.5f;
		const float Glow = FMath::Clamp(1.0f - std::abs(C.At(0.0f, PageY).y - Viewport->Pos.y - Half) / Half, 0.0f, 1.0f) * CpGlowAlpha / 255.0f;
		const ImVec4 Base = CpPage();
		return ImGui::GetColorU32(ImVec4(Base.x + (94.0f / 255.0f - Base.x) * Glow, Base.y + (212.0f / 255.0f - Base.y) * Glow, Base.z + (168.0f / 255.0f - Base.z) * Glow, Alpha));
	};
	const float Side = W * 0.16f;
	const float End = H * 0.07f;
	const float Middle = 540.0f;
	const float Stops[] = {Y, Middle, Y + H};
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const float From = Stops[Index];
		const float To = Stops[Index + 1];
		C.Draw->AddRectFilledMultiColor(C.At(X, From), C.At(X + Side, To), PageAt(From, 1.0f), PageAt(From, 0.0f), PageAt(To, 0.0f), PageAt(To, 1.0f));
		C.Draw->AddRectFilledMultiColor(C.At(X + W - Side, From), C.At(X + W, To), PageAt(From, 0.0f), PageAt(From, 1.0f), PageAt(To, 1.0f), PageAt(To, 0.0f));
	}
	C.Draw->AddRectFilledMultiColor(C.At(X, Y), C.At(X + W, Y + End), PageAt(Y, 1.0f), PageAt(Y, 1.0f), PageAt(Y + End, 0.0f), PageAt(Y + End, 0.0f));
	C.Draw->AddRectFilledMultiColor(C.At(X, Y + H - End), C.At(X + W, Y + H), PageAt(Y + H - End, 0.0f), PageAt(Y + H - End, 0.0f), PageAt(Y + H, 1.0f), PageAt(Y + H, 1.0f));
}

// ---- Gear ----------------------------------------------------------------------------------------

void UCharacterProfileSubsystem::DrawGear(const FCpCanvas& C, const colony::Sim& Sim, const colony::Snapshot& Snap, const colony::ThingView& View)
{
	UWorld* World = GetWorld();
	const bool bShift = ImGui::GetIO().KeyShift;
	const entt::registry& Reg = Sim.things().registry();
	const colony::ApparelStats& Apparel = Sim.apparel().stats();
	Stats.WornRows = 0;
	Stats.BagCells = 0;
	colony::Entity Dropped = colony::kNoEntity;

	DrawPortrait(C, 414.0f, 128.0f, 640.0f, 720.0f);

	// ---- Worn: a row for every piece, and an empty one for each part of the body with nothing on it.
	C.Panel(CpLeft, CpTop, 338.0f, CpBottom - CpTop);
	C.Heading(CpLeft + 16.0f, CpTop + 16.0f, TEXT("Worn"));
	struct FRow
	{
		const TCHAR* Slot;
		const colony::ApparelView* Piece;
	};
	TArray<FRow> Rows;
	for (const TCHAR* Slot : {TEXT("Head"), TEXT("Torso"), TEXT("Hands"), TEXT("Legs"), TEXT("Feet"), TEXT("Accessories")})
	{
		const int32 Before = Rows.Num();
		for (uint32 Index = 0; Index < View.apparelCount; ++Index)
		{
			const colony::ApparelView& Piece = Snap.apparel[View.firstApparel + Index];
			if (FCString::Strcmp(UInventoryPanelSubsystem::SlotOf(Sim, Piece.def), Slot) == 0)
			{
				Rows.Add(FRow{Slot, &Piece});
			}
		}
		if (Rows.Num() == Before)
		{
			Rows.Add(FRow{Slot, nullptr});
		}
	}
	const float RowsTop = CpTop + 54.0f;
	const float RowGap = 10.0f;
	const float RowHigh = FMath::Min(102.0f, (CpBottom - 18.0f - RowsTop + RowGap) / Rows.Num() - RowGap);
	for (int32 Index = 0; Index < Rows.Num(); ++Index)
	{
		const FRow& Row = Rows[Index];
		const float X = CpLeft + 14.0f;
		const float Y = RowsTop + Index * (RowHigh + RowGap);
		const float W = 310.0f;
		ImGui::PushID(1000 + Index);
		// A worn-down piece has a way to the bench: pressed before the row, so the click is its own.
		const bool bWornDown = Row.Piece && FMath::Min(Row.Piece->durability, Row.Piece->hitPointShare) < 0.995f && RowHigh >= 74.0f;
		const FCpClick Mend = bWornDown ? CpPress(C, "##mend", X + W - 76.0f, Y + RowHigh - 34.0f, 68.0f, 27.0f) : FCpClick();
		const FCpClick Click = CpPress(C, "##worn", X, Y, W, RowHigh);
		if (Row.Piece)
		{
			CpDrag(C, World, Sim, "CP_WORN", Row.Piece->item, Row.Piece->def);
		}
		if (CpDrop("CP_BAG", Dropped))
		{
			SendInventory("Wear", Dropped);  // (the sim finds its real place)
		}
		ImGui::PopID();
		C.Fill(X, Y, W, RowHigh, CpBoxBg());
		const ImU32 Rim = Row.Piece ? ItemTooltip::QualityEdge(Row.Piece->quality) : 0;
		C.Draw->AddRect(C.At(X, Y), C.At(X + W, Y + RowHigh), Click.bHovered ? ImGui::GetColorU32(ColonyHud::Accent()) : Rim != 0 ? Rim : ImGui::GetColorU32(ColonyHud::ButtonBorder()),
			0.0f, (Click.bHovered || Rim != 0 ? 2.0f : 1.0f) * C.S);
		const float Tile = RowHigh - 14.0f;
		const float TextX = X + Tile + 18.0f;
		const float TextTop = Y + FMath::Max(3.0f, (RowHigh - 76.0f) * 0.5f);
		if (!Row.Piece)
		{
			C.Edge(X + 7.0f, Y + 7.0f, Tile, Tile, ColonyHud::ButtonBorder());
			C.Text(TextX, TextTop + 12.0f, 18.0f, ColonyHud::TextFaint(), FString(Row.Slot).ToUpper());
			C.Text(TextX, TextTop + 34.0f, 22.0f, ColonyHud::TextFaint(), TEXT("Empty"));
			continue;
		}
		++Stats.WornRows;
		C.Icon(ItemIconTile::Get(World, Row.Piece->def), X + 7.0f, Y + 7.0f, Tile);
		C.Text(TextX, TextTop, 18.0f, ColonyHud::TextFaint(), FString(Row.Slot).ToUpper());
		C.Text(TextX, TextTop + 21.0f, 22.0f, ItemTooltip::QualityColor(Row.Piece->quality), C.Fit(CpLabel(Sim, Row.Piece->def), 22.0f, X + W - TextX - 8.0f));
		if (RowHigh >= 74.0f)
		{
			C.Text(TextX, TextTop + 48.0f, 19.0f, Row.Piece->durability < 0.3f ? ColonyHud::Bad() : ColonyHud::TextDim(),
				FString::Printf(TEXT("%s, %.0f%%"), *CpQuality(Row.Piece->quality), Row.Piece->durability * 100.0f));
		}
		if (bWornDown)
		{
			CpSmallButton(C, Mend, X + W - 76.0f, Y + RowHigh - 34.0f, 68.0f, 27.0f, TEXT("Repair"));
			if (Mend.bLeft)
			{
				ShowInWorkshop(Row.Piece->item);
			}
		}
		if (Click.bHovered)
		{
			ItemTooltip::Show(World, Sim, Row.Piece->item, TEXT("Click: into the bag   Shift+click: drop it"), FString::Printf(TEXT("Worn: %s"), Row.Slot));
		}
		if (Click.bLeft || Click.bRight)
		{
			SendInventory(bShift ? "TakeOff" : "Stow", Row.Piece->item);
		}
	}

	// ---- Condition and protection, either side of the picture.
	const auto Gauge = [&](float Y, const TCHAR* Label, float Share, const FString& Value, const ImVec4& Color)
	{
		C.Text(408.0f, Y, 20.0f, ColonyHud::TextDim(), Label);
		C.Text(588.0f, Y, 20.0f, ColonyHud::TextMain(), Value, 1.0f);
		C.Bar(408.0f, Y + 27.0f, 180.0f, 9.0f, Share, Color);
	};
	C.Heading(408.0f, CpTop, TEXT("Condition"));
	Gauge(CpTop + 36.0f, TEXT("Health"), View.wholeHealth, FString::Printf(TEXT("%.0f%%"), View.wholeHealth * 100.0f), CpShareColor(View.wholeHealth));
	float GaugeTop = CpTop + 88.0f;
	if (View.food >= 0.0f)
	{
		Gauge(GaugeTop, TEXT("Food"), View.food, FString::Printf(TEXT("%.0f%%"), View.food * 100.0f), CpShareColor(View.food + 0.4f));
		GaugeTop += 52.0f;
	}
	const float Blood = FMath::Clamp(Sim.health().blood(View.id) / 3000.0f, 0.0f, 1.0f);
	Gauge(GaugeTop, TEXT("Blood"), Blood, FString::Printf(TEXT("%.0f%%"), Blood * 100.0f), ColonyHud::Bad());
	if (View.beltHolds > 0.0f)
	{
		GaugeTop += 52.0f;
		Gauge(GaugeTop, TEXT("Shield"), View.beltFill, ShieldBeltText::Charge(View, false), View.beltUp ? ImVec4(0.30f, 0.66f, 1.0f, 1.0f) : ImVec4(0.32f, 0.42f, 0.52f, 1.0f));
	}

	C.Text(1062.0f, CpTop, 22.0f, ColonyHud::Accent(), TEXT("PROTECTION"), 1.0f);
	const colony::Gear* Gear = Reg.try_get<colony::Gear>(View.id);
	const int32 Fields[] = {1, 0, 3};
	const TCHAR* const Kinds[] = {TEXT("Sharp"), TEXT("Blunt"), TEXT("Heat")};
	for (int32 Index = 0; Index < 3; ++Index)
	{
		// Each piece's share stacked: what gets through one gets through the next.
		float Through = 1.0f;
		for (const colony::Entity Item : Gear ? Gear->apparel : std::vector<colony::Entity>())
		{
			Through *= 1.0f - FMath::Clamp(Apparel.mitigation(Reg, Item).pct[Fields[Index]] / 100.0f, 0.0f, 1.0f);
		}
		C.Text(944.0f, CpTop + 36.0f + Index * 28.0f, 20.0f, ColonyHud::TextDim(), Kinds[Index]);
		C.Text(1062.0f, CpTop + 36.0f + Index * 28.0f, 20.0f, ColonyHud::TextMain(), FString::Printf(TEXT("%.0f%%"), (1.0f - Through) * 100.0f), 1.0f);
	}
	float Low = 0.0f;
	float High = 0.0f;
	if (Sim.temperature().comfortRange(View.id, Low, High))
	{
		C.Text(1062.0f, CpTop + 128.0f, 20.0f, ColonyHud::TextDim(), TEXT("Comfortable at"), 1.0f);
		C.Text(1062.0f, CpTop + 153.0f, 20.0f, ColonyHud::TextMain(), FString::Printf(TEXT("%.0f to %.0f C"), Low, High), 1.0f);
	}

	// ---- The weapons under the picture.
	const TCHAR* const WeaponSlots[] = {TEXT("Primary"), TEXT("Sidearm"), TEXT("Melee")};
	for (int32 Slot = 0; Slot < 3; ++Slot)
	{
		const float W = 212.0f;
		const float X = 408.0f + Slot * (W + 9.0f);
		const float Y = 856.0f;
		const float H = CpBottom - Y;
		const colony::DefId Def = View.carried[Slot];
		const bool bInHands = Def.valid() && Def.value == View.weapon.value;
		ImGui::PushID(2000 + Slot);
		const FCpClick Bench = Def.valid() ? CpPress(C, "##bench", X + W - 70.0f, Y + 34.0f, 62.0f, 27.0f) : FCpClick();
		const FCpClick Click = CpPress(C, "##weapon", X, Y, W, H);
		if (CpDrop("CP_BAG", Dropped))
		{
			SendInventory("Wear", Dropped);
		}
		ImGui::PopID();
		C.Fill(X, Y, W, H, CpBoxBg());
		C.Edge(X, Y, W, H, bInHands || Click.bHovered ? ColonyHud::Accent() : ColonyHud::ButtonBorder(), bInHands ? 2.0f : 1.0f);
		C.Text(X + 12.0f, Y + 8.0f, 18.0f, ColonyHud::TextFaint(), FString(WeaponSlots[Slot]).ToUpper());
		if (bInHands)
		{
			C.Text(X + W - 12.0f, Y + 8.0f, 18.0f, ColonyHud::Accent(), TEXT("in hands"), 1.0f);
		}
		if (!Def.valid())
		{
			C.Text(X + 12.0f, Y + H - 34.0f, 21.0f, ColonyHud::TextFaint(), TEXT("Empty"));
			continue;
		}
		C.Icon(ItemIconTile::Get(World, Def), X + (W - 100.0f) * 0.5f, Y + 26.0f, 100.0f);
		// A launcher's ammo stands beside its name (docs/design/launcher-ammo.md).
		const int32 Ammo = View.carriedAmmo[Slot];
		C.Text(X + 12.0f, Y + H - 34.0f, 21.0f, ItemTooltip::QualityColor(View.carriedQuality[Slot]), C.Fit(CpLabel(Sim, Def), 21.0f, W - (Ammo >= 0 ? 62.0f : 24.0f)));
		if (Ammo >= 0)
		{
			C.Text(X + W - 12.0f, Y + H - 36.0f, 24.0f, Ammo > 0 ? ColonyHud::TextMain() : ColonyHud::TextFaint(), FString::Printf(TEXT("%d"), Ammo), 1.0f);
		}
		CpSmallButton(C, Bench, X + W - 70.0f, Y + 34.0f, 62.0f, 27.0f, TEXT("Bench"));
		if (Bench.bHovered)
		{
			CpTip(TEXT("Workshop"), TEXT("Have it repaired, or an upgrade part fitted to a gun."));
		}
		if (Bench.bLeft)
		{
			ShowInWorkshop(View.carriedItem[Slot]);
		}
		if (Click.bHovered)
		{
			ItemTooltip::Show(World, Sim, View.carriedItem[Slot], TEXT("Right click: into the bag"), WeaponSlots[Slot]);
		}
		if (Click.bRight)
		{
			SendInventory("Stow", View.carriedItem[Slot]);
		}
	}

	// ---- The bag.
	const float BagLeft = 1084.0f;
	C.Panel(BagLeft, CpTop, CpRight - BagLeft, CpBottom - CpTop);
	const float In = BagLeft + 20.0f;
	const float InWide = CpRight - BagLeft - 40.0f;
	C.Heading(In, CpTop + 16.0f, TEXT("Bag"));
	const float Capacity = FMath::Max(View.capacityKg, 0.001f);
	const float Load = View.loadKg / Capacity;
	C.Text(In + InWide, CpTop + 16.0f, 21.0f, Load > 1.0f ? ColonyHud::Bad() : ColonyHud::TextMain(), FString::Printf(TEXT("%.1f of %.0f kg"), View.loadKg, View.capacityKg), 1.0f);
	C.Bar(In, CpTop + 48.0f, InWide, 9.0f, Load, Load > 1.0f ? ColonyHud::Bad() : Load > 0.6f ? ColonyHud::Ember() : ColonyHud::Good());
	const int32 WalkPercent = FMath::RoundToInt(100.0f * (1.0f - 0.25f * FMath::Max(0.0f, Load - 0.2f) / 0.8f));
	C.Text(In, CpTop + 62.0f, 18.0f, ColonyHud::TextDim(), Load > 1.0f ? FString(TEXT("Too much: you walk far slower"))
		: WalkPercent < 100 ? FString::Printf(TEXT("You walk at %d%% speed"), WalkPercent) : FString(TEXT("Light enough to run freely")));

	constexpr int32 Across = 6;
	const float Gap = 7.0f;
	const float Cell = (InWide - 10.0f - Gap * (Across - 1)) / Across;
	const float GridTop = CpTop + 94.0f;
	const float GridHigh = 5.0f * (Cell + Gap);
	const int32 Filled = static_cast<int32>(View.inventoryCount);
	// Five rows show; more things scroll.
	ImGui::SetCursorScreenPos(C.At(In, GridTop));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
	if (ImGui::BeginChild("##cpbag", ImVec2(InWide * C.S, GridHigh * C.S)))
	{
		FCpCanvas Bag = C;
		Bag.Draw = ImGui::GetWindowDrawList();
		Bag.Origin = ImGui::GetCursorScreenPos();
		// What belongs to the story sits behind the rest, edged: it can't be dropped, sold or lost (docs/design/story.md).
		const int32 QuestThings = static_cast<int32>(Snap.questItems.size());
		const int32 Boxes = FMath::Max(Across * 5, FMath::DivideAndRoundUp(Filled + QuestThings, Across) * Across);
		for (int32 Index = 0; Index < Boxes; ++Index)
		{
			const float X = (Index % Across) * (Cell + Gap);
			const float Y = (Index / Across) * (Cell + Gap);
			ImGui::PushID(Index);
			if (Index < Filled)
			{
				const colony::InventoryItemView& Item = Snap.inventory[View.firstInventory + Index];
				const FCpClick Click = CpItemBox(Bag, World, Sim, "##bag", Item.def, Item.count, Item.quality, X, Y, Cell);
				CpDrag(Bag, World, Sim, "CP_BAG", Item.item, Item.def);
				const colony::Def& ItemDef = Sim.defs().get(Item.def);
				const bool bWearable = Apparel.isApparel(Item.def) || ItemDef.has("verbs") || ItemDef.has("tools");
				if (Click.bHovered)
				{
					ItemTooltip::Show(World, Sim, Item.item, FString::Printf(TEXT("Carried weight %.2f kg\n%sRight click: drop   Shift+right click: drop one"), Item.massKg,
						bWearable ? TEXT("Click: put on / take in hand\n") : TEXT("")));
				}
				if (Click.bLeft && bWearable)
				{
					SendInventory("Wear", Item.item);
				}
				else if (Click.bRight)
				{
					SendInventory("Drop", Item.item, bShift && Item.count > 1 ? 1 : 0);
				}
				++Stats.BagCells;
			}
			else if (Index < Filled + QuestThings && Sim.defs().find("QuestItems", Snap.questItems[static_cast<size_t>(Index - Filled)].name))
			{
				const std::string& Its = Snap.questItems[static_cast<size_t>(Index - Filled)].name;
				const FCpClick Click = CpItemBox(Bag, World, Sim, "##quest", Sim.defs().idOf("QuestItems", Its), 1, -1, X, Y, Cell);
				Bag.Edge(X, Y, Cell, Cell, ColonyHud::Ember());
				if (Click.bHovered)
				{
					const colony::Def& What = *Sim.defs().find("QuestItems", Its);
					ImGui::BeginTooltip();
					ImGui::PushTextWrapPos(ImGui::GetFontSize() * 24.0f);
					ImGui::TextUnformatted(What.label().c_str());
					ImGui::TextUnformatted(What.text("text").c_str());
					ImGui::TextUnformatted("Part of your story: it can't be dropped, sold or lost.");
					ImGui::PopTextWrapPos();
					ImGui::EndTooltip();
				}
			}
			else
			{
				CpItemBox(Bag, World, Sim, "##empty", colony::DefId(), 0, -1, X, Y, Cell);
			}
			if (CpDrop("CP_WORN", Dropped))
			{
				SendInventory("Stow", Dropped);
			}
			if (CpDrop("CP_NEAR", Dropped))
			{
				SendInventory("Take", Dropped);
			}
			ImGui::PopID();
		}
	}
	ImGui::EndChild();
	ImGui::PopStyleVar();

	// ---- What lies within reach.
	const float NearTop = GridTop + GridHigh + 6.0f;
	C.Heading(In, NearTop, TEXT("Within reach"));
	const float NearBoxes = NearTop + 29.0f;
	int32 Near = 0;
	for (const colony::ThingView& Thing : Snap.things)
	{
		if (Thing.category != colony::ThingCategory::Item || Thing.level != View.level || Near >= Across ||
			FMath::Square(Thing.x - View.x) + FMath::Square(Thing.y - View.y) > CpReachMetres * CpReachMetres)
		{
			continue;
		}
		const float X = In + (Near % Across) * (Cell + Gap);
		const float Y = NearBoxes + (Near / Across) * (Cell + Gap);
		if (Y + Cell > CpBottom - 6.0f)
		{
			break;
		}
		ImGui::PushID(3000 + Near);
		const FCpClick Click = CpItemBox(C, World, Sim, "##near", Thing.def, FMath::Max(Thing.stackCount, 1), Thing.quality, X, Y, Cell);
		CpDrag(C, World, Sim, "CP_NEAR", Thing.id, Thing.def);
		if (CpDrop("CP_BAG", Dropped))
		{
			SendInventory("Drop", Dropped);
		}
		if (Click.bHovered)
		{
			ItemTooltip::Show(World, Sim, Thing.id, TEXT("Click: take it"));
		}
		if (Click.bLeft || Click.bRight)
		{
			SendInventory("Take", Thing.id);
		}
		ImGui::PopID();
		++Near;
	}
	if (Near == 0)
	{
		// Somewhere to drop things even when the ground is bare.
		CpPress(C, "##nearbare", In, NearBoxes, InWide, Cell);
		if (CpDrop("CP_BAG", Dropped))
		{
			SendInventory("Drop", Dropped);
		}
		C.Edge(In, NearBoxes, InWide, Cell, ColonyHud::ButtonBorder());
		C.Text(In + InWide * 0.5f, NearBoxes + Cell * 0.5f - 11.0f, 20.0f, ColonyHud::TextFaint(), TEXT("Nothing on the ground"), 0.5f);
	}
	C.Text(CpLeft, 1030.0f, 20.0f, ColonyHud::TextDim(), TEXT("Drag things between your body, your bag and the ground. Drag the picture to turn yourself round."));
}

// ---- Health --------------------------------------------------------------------------------------

void UCharacterProfileSubsystem::DrawHealth(const FCpCanvas& C, const colony::Sim& Sim, const colony::ThingView& View)
{
	Stats.ZoneCards = 0;
	colony::HealthReport Report;
	if (!Sim.healthReport(View.id, Report))
	{
		C.Text(960.0f, 500.0f, 26.0f, ColonyHud::TextDim(), TEXT("No health to show."), 0.5f);
		return;
	}
	const colony::HealthSystem& Health = Sim.health();
	DrawPortrait(C, 640.0f, 128.0f, 640.0f, 720.0f);

	// ---- The six parts of the body round the picture. It faces you, so its right side is on your left.
	const std::vector<std::string> Zones = Health.zoneNames(View.id);
	int32 Arms = 0;
	int32 Legs = 0;
	for (size_t Zone = 0; Zone < Zones.size(); ++Zone)
	{
		const std::string& ZoneName = Zones[Zone];
		FString Label = CpCap(ZoneName);
		float X = 1200.0f;
		float Y = 370.0f;
		if (ZoneName == "Head")
		{
			X = 520.0f;
			Y = 150.0f;
		}
		else if (ZoneName == "Arm" || ZoneName == "Leg")
		{
			const bool bArm = ZoneName == "Arm";
			const bool bRightSide = (bArm ? Arms++ : Legs++) > 0;  // the left one comes first
			Label = FString::Printf(TEXT("%s %s"), bRightSide ? TEXT("Right") : TEXT("Left"), bArm ? TEXT("arm") : TEXT("leg"));
			X = bRightSide ? 520.0f : 1200.0f;
			Y = bArm ? 370.0f : 600.0f;
		}
		else
		{
			Y = 150.0f;
		}
		const float Share = FMath::Clamp(Health.zoneHealth(View.id, static_cast<int32>(Zone)), 0.0f, 1.0f);
		const int32 Bleeds = Health.zoneBleedLevel(View.id, static_cast<int32>(Zone));
		C.Fill(X, Y, 200.0f, 96.0f, CpBoxBg());
		C.Edge(X, Y, 200.0f, 96.0f, Bleeds > 0 ? ColonyHud::Bad() : ColonyHud::ButtonBorder(), Bleeds > 0 ? 2.0f : 1.0f);
		C.Text(X + 14.0f, Y + 10.0f, 21.0f, ColonyHud::TextMain(), Label);
		C.Text(X + 186.0f, Y + 10.0f, 21.0f, CpShareColor(Share), FString::Printf(TEXT("%.0f%%"), Share * 100.0f), 1.0f);
		C.Bar(X + 14.0f, Y + 42.0f, 172.0f, 10.0f, Share, CpShareColor(Share));
		C.Text(X + 14.0f, Y + 62.0f, 19.0f, Bleeds > 0 ? ColonyHud::Bad() : ColonyHud::TextFaint(),
			Bleeds >= 3 ? TEXT("Bleeding badly") : Bleeds > 0 ? TEXT("Bleeding") : Share <= 0.0f ? TEXT("Useless") : TEXT("Not bleeding"));
		++Stats.ZoneCards;
	}

	// ---- Left: how the whole body does.
	C.Panel(CpLeft, CpTop, 440.0f, CpBottom - CpTop);
	const float In = CpLeft + 22.0f;
	const float Out = CpLeft + 418.0f;
	float Y = CpTop + 16.0f;
	const auto Row = [&](const FString& Label, const FString& Value, const ImVec4& Color)
	{
		C.Text(In, Y, 22.0f, ColonyHud::TextDim(), Label);
		C.Text(Out, Y, 22.0f, Color, Value, 1.0f);
		Y += 33.0f;
	};
	C.Heading(In, Y, TEXT("Condition"));
	Y += 38.0f;
	Row(TEXT("Health"), FString::Printf(TEXT("%.0f%%"), View.wholeHealth * 100.0f), CpShareColor(View.wholeHealth));
	const float Blood = FMath::Clamp(Health.blood(View.id) / 3000.0f, 0.0f, 1.0f);
	Row(TEXT("Blood"), FString::Printf(TEXT("%.0f%%"), Blood * 100.0f), CpShareColor(Blood));
	Row(TEXT("Bleeding"), Report.bleedPerDay > 0.0f ? FString::Printf(TEXT("%.0f%% a day"), Report.bleedPerDay * 100.0f) : FString(TEXT("None")), Report.bleedPerDay > 0.0f ? ColonyHud::Bad() : ColonyHud::Good());
	Row(TEXT("Pain"), Report.pain <= 0.001f ? TEXT("None") : Report.pain < 0.15f ? TEXT("Minor") : Report.pain < 0.4f ? TEXT("Serious") : Report.pain < 0.8f ? TEXT("Intense") : TEXT("Extreme"),
		Report.pain > 0.4f ? ColonyHud::Bad() : Report.pain > 0.001f ? ColonyHud::Ember() : ColonyHud::Good());
	Y += 16.0f;
	C.Heading(In, Y, TEXT("What your body can do"));
	Y += 38.0f;
	for (const colony::HealthReport::CapacityLine& Capacity : Report.capacities)
	{
		if (Y > CpBottom - 36.0f)
		{
			break;
		}
		const colony::Def* CapacityDef = Sim.defs().find("Capacities", Capacity.name);
		Row(CpCap(CapacityDef ? CapacityDef->label() : Capacity.name), FString::Printf(TEXT("%.0f%%"), Capacity.value * 100.0f), Capacity.value > 1.001f ? ColonyHud::Accent() : CpShareColor(Capacity.value));
	}

	// ---- Right: wounds, implants and sicknesses, part by part.
	const float PanelLeft = 1428.0f;
	C.Panel(PanelLeft, CpTop, CpRight - PanelLeft, CpBottom - CpTop);
	const float ListLeft = PanelLeft + 22.0f;
	const float ListWide = CpRight - PanelLeft - 44.0f;
	C.Heading(ListLeft, CpTop + 16.0f, TEXT("Wounds and conditions"));
	struct FLine
	{
		FString Part;
		FString What;
		ImVec4 Color;
	};
	TArray<FLine> Lines;
	for (const colony::HealthReport::InjuryLine& Line : Report.injuries)
	{
		Lines.Add({CpCap(Line.part), CpCap(Line.injury) + (Line.permanent ? TEXT(", an old wound") : Line.tended ? TEXT(", patched") : TEXT(", needs patching")),
			Line.permanent ? ColonyHud::TextDim() : Line.tended ? ColonyHud::Good() : ColonyHud::Bad()});
	}
	for (const std::string& Part : Report.missingParts)
	{
		Lines.Add({CpCap(Part), TEXT("Missing"), ColonyHud::Bad()});
	}
	for (const colony::HealthReport::AddedLine& Line : Report.addedParts)
	{
		Lines.Add({CpCap(Line.part), FString::Printf(TEXT("%s, works at %.0f%%"), *CpCap(Line.label), Line.efficiency * 100.0f), ColonyHud::Accent()});
	}
	for (const colony::HealthReport::DiseaseLine& Line : Report.diseases)
	{
		if (Line.visible)
		{
			Lines.Add({Line.part.empty() ? FString(TEXT("Whole body")) : CpCap(Line.part), FString::Printf(TEXT("%s, %s, %.0f%% immune"), *CpCap(Line.name), UTF8_TO_TCHAR(Line.stage.c_str()),
				Line.immunity * 100.0f), Line.lifeThreatening ? ColonyHud::Bad() : ColonyHud::Ember()});
		}
	}
	for (const colony::HealthReport::EnvironmentLine& Line : Report.environment)
	{
		Lines.Add({TEXT("Whole body"), FString::Printf(TEXT("%s, %s"), *CpCap(Line.name), UTF8_TO_TCHAR(Line.stage.c_str())), Line.lifeThreatening ? ColonyHud::Bad() : ColonyHud::Ember()});
	}
	Lines.StableSort([](const FLine& A, const FLine& B) { return A.Part < B.Part; });
	const float ListTop = CpTop + 52.0f;
	const float ListHigh = 640.0f;
	if (Lines.IsEmpty())
	{
		C.Text(ListLeft, ListTop, 22.0f, ColonyHud::Good(), TEXT("Nothing is wrong with you."));
	}
	else
	{
		ImGui::SetCursorScreenPos(C.At(ListLeft, ListTop));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
		if (ImGui::BeginChild("##cpwounds", ImVec2(ListWide * C.S, ListHigh * C.S)))
		{
			FCpCanvas List = C;
			List.Draw = ImGui::GetWindowDrawList();
			List.Origin = ImGui::GetCursorScreenPos();
			float LineY = 0.0f;
			FString LastPart;
			for (const FLine& Line : Lines)
			{
				if (Line.Part != LastPart)
				{
					LineY += LastPart.IsEmpty() ? 0.0f : 8.0f;
					List.Text(0.0f, LineY, 21.0f, ColonyHud::TextMain(), Line.Part);
					LineY += 27.0f;
					LastPart = Line.Part;
				}
				LineY += List.Text(14.0f, LineY, 20.0f, Line.Color, Line.What, 0.0f, ListWide - 34.0f) + 5.0f;
			}
			ImGui::Dummy(ImVec2(1.0f, LineY * C.S));
		}
		ImGui::EndChild();
		ImGui::PopStyleVar();
	}

	// How you are looked after: the best medicine a doctor may use on you, and tending your own wounds.
	const float CareTop = ListTop + ListHigh + 14.0f;
	static const char* const CareNames[] = {"NoCare", "NoMedicine", "Herbal", "Normal", "Best"};
	static const TCHAR* const CareLabels[] = {TEXT("no care"), TEXT("no medicine"), TEXT("herbal or worse"), TEXT("normal or worse"), TEXT("the best")};
	const int32 Care = FMath::Clamp(static_cast<int32>(Sim.medicine().careOf(View.id)), 0, 4);
	if (CpButton(C, "##cpcare", ListLeft, CareTop, ListWide, 44.0f, FString::Printf(TEXT("Medicine allowed: %s"), CareLabels[Care])))
	{
		Submit(colony::SetMedicalCareCommand{View.id, CareNames[(Care + 1) % 5]});
	}
	const colony::GearChoice* Choice = Sim.things().registry().try_get<colony::GearChoice>(View.id);
	const bool bSelfTend = !Choice || Choice->selfTend;
	if (CpButton(C, "##cpselftend", ListLeft, CareTop + 54.0f, ListWide, 44.0f, bSelfTend ? TEXT("Tend my own wounds: yes") : TEXT("Tend my own wounds: no")))
	{
		colony::GearChoiceCommand Command;
		Command.pawn = View.id;
		Command.action = colony::GearChoiceAction::SelfTend;
		Command.value = bSelfTend ? 0u : 1u;
		Submit(Command);
	}
	C.Text(CpLeft, 1030.0f, 20.0f, ColonyHud::TextDim(),
		FString::Printf(TEXT("Hold still and press %s in the game to patch a bleeding wound. Drag the picture to turn yourself round."), *Rim3DKeys::GetKeyLabel(ERim3DAction::Patch)));
}

// ---- Skills --------------------------------------------------------------------------------------

void UCharacterProfileSubsystem::DrawSkills(const FCpCanvas& C, const colony::Sim& Sim, const colony::ThingView& View)
{
	Stats.SkillCards = 0;
	const colony::Colonist* Colonist = Sim.colonistOf(View.id);
	if (!Colonist)
	{
		return;
	}
	const colony::SkillRules& Rules = Sim.jobs().skillRules();
	const int32 MaxLevel = FMath::Max(1, Rules.maxLevel());
	const int32 PerColumn = FMath::Max(1, FMath::DivideAndRoundUp(static_cast<int32>(Colonist->skills.size()), 2));
	const float High = FMath::Min(136.0f, (CpBottom - CpTop + 10.0f) / PerColumn - 10.0f);
	const float Wide = 900.0f;
	int32 Index = 0;
	for (const colony::SkillRecord& Skill : Colonist->skills)
	{
		const float X = CpLeft + (Index / PerColumn) * (Wide + 16.0f);
		const float Y = CpTop + (Index % PerColumn) * (High + 10.0f);
		const colony::Def* Def = Sim.defs().find("Skills", Skill.def);
		const FString Name = CpCap(Def ? Def->label() : Skill.def);
		const bool bHot = Skill.passion != colony::Passion::None;
		ImGui::PushID(Index);
		const FCpClick Hover = CpPress(C, "##skill", X, Y, Wide, High);
		ImGui::PopID();
		C.Fill(X, Y, Wide, High, CpBoxBg());
		C.Edge(X, Y, Wide, High, Hover.bHovered ? ColonyHud::Accent() : ColonyHud::ButtonBorder());
		C.Icon(HudIcons::Get(CpSkillIcon(Skill.def), 128.0f * C.S), X + 14.0f, Y + (High - 96.0f) * 0.5f, 96.0f, Skill.disabled);
		const float TextX = X + 128.0f;
		const float Right = X + Wide - 22.0f;
		C.Text(TextX, Y + 10.0f, 26.0f, Skill.disabled ? ColonyHud::TextFaint() : ColonyHud::TextMain(), Name);
		if (bHot && !Skill.disabled)
		{
			C.Icon(HudIcons::Get(Skill.passion == colony::Passion::Major ? TEXT("passion_major") : TEXT("passion_minor"), 32.0f * C.S), TextX + 190.0f, Y + 9.0f, 30.0f);
			C.Text(TextX + 226.0f, Y + 14.0f, 19.0f, ColonyHud::Ember(), Skill.passion == colony::Passion::Major ? TEXT("burning passion") : TEXT("interested"));
		}
		if (Skill.disabled)
		{
			C.Text(TextX, Y + 48.0f, 20.0f, ColonyHud::TextFaint(), TEXT("You can't do this work."));
			++Index;
			++Stats.SkillCards;
			continue;
		}
		C.Text(Right, Y + 8.0f, 30.0f, Skill.level > 0 ? ColonyHud::Accent() : ColonyHud::TextDim(), FString::Printf(TEXT("%d / %d"), Skill.level, MaxLevel), 1.0f);
		// One block a level, the one being learned filling up.
		const double Need = Rules.xpToNextLevel.empty() ? 0.0 : Rules.xpToNextLevel[static_cast<size_t>(FMath::Clamp(Skill.level, 0, static_cast<int32>(Rules.xpToNextLevel.size()) - 1))];
		const float Share = Need > 0.0 ? FMath::Clamp(static_cast<float>(static_cast<double>(Skill.xp) / Need), 0.0f, 1.0f) : 0.0f;
		const float Block = (Right - TextX + 4.0f) / MaxLevel;
		for (int32 Step = 0; Step < MaxLevel; ++Step)
		{
			C.Fill(TextX + Step * Block, Y + 48.0f, Block - 4.0f, 14.0f, ImVec4(0.0f, 0.0f, 0.0f, 0.55f));
			const float Part = Step < Skill.level ? 1.0f : Step == Skill.level ? Share : 0.0f;
			if (Part > 0.0f)
			{
				C.Fill(TextX + Step * Block, Y + 48.0f, (Block - 4.0f) * Part, 14.0f, Step < Skill.level ? ColonyHud::Accent() : ColonyHud::Ember());
			}
		}
		const FString About = Def ? FString(UTF8_TO_TCHAR(Def->text("description").c_str())) : FString();
		C.Text(TextX, Y + 70.0f, 19.0f, ColonyHud::TextDim(), C.Fit(About, 19.0f, Right - TextX));
		C.Text(TextX, Y + 96.0f, 18.0f, ColonyHud::TextFaint(), Skill.level >= MaxLevel ? FString(TEXT("Mastered"))
			: FString::Printf(TEXT("%.0f of %.0f XP to level %d"), FMath::Max(0.0, static_cast<double>(Skill.xp)), Need, Skill.level + 1));
		if (Hover.bHovered)
		{
			const double Learn = Rules.passionLearn[FMath::Clamp(static_cast<int32>(Skill.passion), 0, 2)];
			CpTip(FString::Printf(TEXT("%s: level %d"), *Name, Skill.level), FString::Printf(TEXT("%s\nYou learn it at %.0f%% speed by doing the work. Learned today: %.0f XP (slower after %.0f)."),
				*About, Learn * 100.0, static_cast<double>(Skill.xpToday), static_cast<double>(Rules.dailyXpSoftCap)));
		}
		++Index;
		++Stats.SkillCards;
	}
	C.Text(CpLeft, 1030.0f, 20.0f, ColonyHud::TextDim(), TEXT("You start with nothing learned. Doing a kind of work teaches its skill; a passion makes it quicker."));
}

// ---- Talents -------------------------------------------------------------------------------------

void UCharacterProfileSubsystem::DrawTalentTree(const FCpCanvas& C, const colony::Sim& Sim, const colony::TalentView* Talents, int32 TreeIndex, const std::string& TreeName,
	const FString& Label, const FString& Description, float Left, float PanelWide)
{
	const colony::DefDatabase& Defs = Sim.defs();
	const float Top = 162.0f;
	const TArray<FCpTalentSpot> Tree = CpTalentTree(Defs, TreeName);
	const colony::Def* TreeMove = CpTalentMove(Defs, TreeName);
	const int32 Free = Talents ? Talents->pointsFree : 0;
	int32 Columns = 1;
	int32 RowCount = 1;
	int32 Learned = 0;
	for (const FCpTalentSpot& Spot : Tree)
	{
		Columns = FMath::Max(Columns, Spot.Column + 1);
		RowCount = FMath::Max(RowCount, Spot.Row + 1);
		Learned += CpRankOf(Talents, Spot.Def->id());
	}
	C.Panel(Left, Top, PanelWide, CpBottom - Top);
	C.Heading(Left + 14.0f, Top + 10.0f, Label);
	C.Text(Left + PanelWide - 14.0f, Top + 10.0f, 19.0f, Learned > 0 ? ColonyHud::Accent() : ColonyHud::TextFaint(),
		Learned == 1 ? FString(TEXT("1 rank")) : FString::Printf(TEXT("%d ranks"), Learned), 1.0f);
	C.Text(Left + 14.0f, Top + 38.0f, 18.0f, ColonyHud::TextDim(), C.Fit(Description, 18.0f, PanelWide - 28.0f));

	const float InLeft = Left + 8.0f;
	const float InTop = Top + 66.0f;
	const float InWide = PanelWide - 16.0f;
	const float Gap = 8.0f;
	const float Between = 12.0f;
	const float High = 150.0f;
	const float MoveRoom = TreeMove ? High + 14.0f : 0.0f;  // the tree's move stays in sight at the bottom; the talents scroll above it
	const float InHigh = CpBottom - 8.0f - InTop - MoveRoom;
	// Room for the scroll bar when the tree is deeper than its panel, so that it never lies over a card.
	const float BarRoom = RowCount * (High + Between) - Between + 2.0f > InHigh ? ImGui::GetStyle().ScrollbarSize / C.S + 2.0f : 0.0f;
	const float Wide = FMath::Clamp((InWide - 2.0f - BarRoom + Gap) / Columns - Gap, 190.0f, 260.0f);
	const float TreeWide = Columns * (Wide + Gap) - Gap;
	const float Spread = FMath::Max(0.0f, (InWide - 2.0f - BarRoom - TreeWide) * 0.5f);
	ImGui::SetCursorScreenPos(C.At(InLeft, InTop));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
	FCpCanvas Page2 = C;
	// One talent: picture, name and ranks along the top, what it does, and the button or what it still needs.
	const auto Card = [&](const colony::Def& Def, int32 Index, float X, float Y, float CardWide)
	{
		const bool bMove = &Def == TreeMove;
		const int32 Rank = CpRankOf(Talents, Def.id());
		const int32 MaxRank = FMath::Max(1, static_cast<int32>(Def.integer("maxRank", 1)));
		const int32 Cost = FMath::Max(1, static_cast<int32>(Def.integer("cost", 1)));
		FString Missing;
		const bool bForgotten = !Def.text("story").empty() && (!Talents ||
			std::any_of(Talents->storyLocked.begin(), Talents->storyLocked.end(), [&Def](colony::DefId Id) { return Id.value == Def.id().value; }));
		if (Talents && Talents->shut)
		{
			Missing = TEXT("Not yet");  // the story opens them all at once (Rules/TalentRules `unlockedBy`)
		}
		else if (bForgotten)
		{
			Missing = TEXT("You don't remember this yet");
		}
		for (const std::string& NeedName : Def.keys("requires"))
		{
			const colony::Def* NeedDef = Defs.find("Talents", NeedName);
			const int32 NeedRank = static_cast<int32>(Def.integer(("requires." + NeedName).c_str(), 1));
			if (!bForgotten && !(Talents && Talents->shut) && NeedDef && CpRankOf(Talents, NeedDef->id()) < NeedRank)
			{
				Missing += FString::Printf(TEXT("%s%s rank %d"), Missing.IsEmpty() ? TEXT("Needs ") : TEXT(", "), *CpCap(NeedDef->label()), NeedRank);
			}
		}
		const int32 NeedInTree = static_cast<int32>(Def.integer("treeRanks", 0));
		if (Missing.IsEmpty() && Learned < NeedInTree)
		{
			Missing = FString::Printf(TEXT("Needs %d ranks in %s"), NeedInTree, *Label.ToLower());
		}
		const bool bLocked = !Missing.IsEmpty();
		const float Picture = 42.0f;
		const float TextLeft = X + Picture + 15.0f;
		const float ButtonTop = High - 33.0f;
		Page2.Fill(X, Y, CardWide, High, Rank > 0 ? ImVec4(0.060f, 0.135f, 0.108f, 0.95f) : CpBoxBg());
		Page2.Edge(X, Y, CardWide, High, Rank > 0 ? ColonyHud::Accent() : bMove ? ColonyHud::Ember() : ColonyHud::ButtonBorder(), Rank > 0 ? 2.0f : 1.0f);
		const FString IconName = UTF8_TO_TCHAR(Def.text("icon", "work_skills").c_str());
		Page2.Icon(HudIcons::Get(IconName, 128.0f * C.S), X + 8.0f, Y + 8.0f, Picture, bLocked);
		const float NameRoom = X + CardWide - 8.0f - TextLeft - (bMove ? 130.0f : 0.0f);
		Page2.Text(TextLeft, Y + 7.0f, 19.0f, bLocked ? ColonyHud::TextFaint() : ColonyHud::TextMain(), Page2.Fit(CpCap(Def.label()), 19.0f, NameRoom));
		if (bMove)
		{
			// Used with a key, unlike the rest, and how often.
			Page2.Text(X + CardWide - 10.0f, Y + 10.0f, 18.0f, ColonyHud::Ember(),
				FString::Printf(TEXT("Move, key %s"), *Rim3DBar::KeyLabel(FString(TEXT("talent:")) + UTF8_TO_TCHAR(Def.defName().c_str()))), 1.0f);
			const int32 Steps = static_cast<int32>(Def.count("move.cooldown"));
			if (Steps > 0)
			{
				const std::string Now = "move.cooldown." + std::to_string(FMath::Clamp(Rank - 1, 0, Steps - 1));
				Page2.Text(X + CardWide - 10.0f, Y + 31.0f, 17.0f, ColonyHud::TextDim(),
					FString::Printf(TEXT("Every %d s"), FMath::RoundToInt32(Def.number(Now.c_str()))), 1.0f);
			}
		}
		// A block a rank.
		const float Block = 17.0f;
		for (int32 Step = 0; Step < MaxRank; ++Step)
		{
			Page2.Fill(TextLeft + Step * Block, Y + 37.0f, Block - 4.0f, 8.0f, Step < Rank ? ColonyHud::Accent() : ImVec4(0.0f, 0.0f, 0.0f, 0.60f));
		}
		Page2.Text(TextLeft + MaxRank * Block + 4.0f, Y + 31.0f, 17.0f, ColonyHud::TextDim(), FString::Printf(TEXT("%d/%d"), Rank, MaxRank));
		FString About = UTF8_TO_TCHAR(Def.text("description").c_str());
		About.ReplaceInline(TEXT("{jump}"), *Rim3DKeys::GetKeyLabel(ERim3DAction::Jump));
		About.ReplaceInline(TEXT("{key}"), *Rim3DBar::KeyLabel(FString(TEXT("talent:")) + UTF8_TO_TCHAR(Def.defName().c_str())));
		Page2.Text(X + 10.0f, Y + 56.0f, 16.0f, ColonyHud::TextDim(), About, 0.0f, CardWide - 18.0f);
		if (bLocked)
		{
			Page2.Text(X + CardWide * 0.5f, Y + ButtonTop + 6.0f, 16.0f, ColonyHud::TextFaint(), Page2.Fit(Missing, 16.0f, CardWide - 8.0f), 0.5f);
		}
		else if (Rank >= MaxRank)
		{
			Page2.Text(X + CardWide * 0.5f, Y + ButtonTop + 4.0f, 18.0f, ColonyHud::Accent(), TEXT("Mastered"), 0.5f);
		}
		else
		{
			ImGui::PushID(Index);
			if (CpButton(Page2, "##buy", X + 10.0f, Y + ButtonTop, CardWide - 20.0f, 27.0f, Cost == 1 ? FString(TEXT("Learn (1 point)")) : FString::Printf(TEXT("Learn (%d points)"), Cost), Free >= Cost, 17.0f))
			{
				BuyTalent(UTF8_TO_TCHAR(Def.defName().c_str()));
			}
			ImGui::PopID();
		}
		++Stats.TalentCards;
	};
	if (ImGui::BeginChild("##cptree", ImVec2(InWide * C.S, InHigh * C.S), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar))
	{
		Page2.Draw = ImGui::GetWindowDrawList();
		Page2.Origin = ImGui::GetCursorScreenPos();
		const auto SpotX = [&](const FCpTalentSpot& Spot) { return Spread + Spot.Column * (Wide + Gap) + 1.0f; };
		const auto SpotY = [&](const FCpTalentSpot& Spot) { return Spot.Row * (High + Between) + 1.0f; };
		// The branches under the cards.
		for (const FCpTalentSpot& Spot : Tree)
		{
			if (Spot.Parent != INDEX_NONE)
			{
				const FCpTalentSpot& Up = Tree[Spot.Parent];
				const bool bOpenBranch = CpRankOf(Talents, Up.Def->id()) >= static_cast<int32>(Spot.Def->integer(("requires." + Up.Def->defName()).c_str(), 1));
				const ImU32 Line = ImGui::GetColorU32(bOpenBranch ? ColonyHud::Accent() : ColonyHud::ButtonBorder());
				const ImVec2 From = Page2.At(SpotX(Up) + Wide * 0.5f, SpotY(Up) + High);
				const ImVec2 To = Page2.At(SpotX(Spot) + Wide * 0.5f, SpotY(Spot));
				const float Mid = (From.y + To.y) * 0.5f;
				Page2.Draw->AddLine(From, ImVec2(From.x, Mid), Line, 2.0f * C.S);
				Page2.Draw->AddLine(ImVec2(From.x, Mid), ImVec2(To.x, Mid), Line, 2.0f * C.S);
				Page2.Draw->AddLine(ImVec2(To.x, Mid), To, Line, 2.0f * C.S);
			}
		}
		for (int32 Index = 0; Index < Tree.Num(); ++Index)
		{
			Card(*Tree[Index].Def, Index, SpotX(Tree[Index]), SpotY(Tree[Index]), Wide);
		}
		ImGui::SetCursorScreenPos(Page2.At(0.0f, 0.0f));
		ImGui::Dummy(ImVec2((TreeWide + 2.0f) * C.S, (RowCount * (High + Between) - Between + 2.0f) * C.S));
	}
	ImGui::EndChild();
	ImGui::PopStyleVar();
	if (TreeMove)
	{
		Page2 = C;
		const float MoveTop = CpBottom - 8.0f - High;
		C.Draw->AddLine(C.At(Left + 10.0f, MoveTop - 8.0f), C.At(Left + PanelWide - 10.0f, MoveTop - 8.0f), ImGui::GetColorU32(ColonyHud::ButtonBorder()), FMath::Max(1.0f, C.S));
		Card(*TreeMove, Tree.Num(), InLeft + 1.0f, MoveTop, InWide - 2.0f);
	}
}

void UCharacterProfileSubsystem::DrawTalents(const FCpCanvas& C, const colony::Sim& Sim, const colony::TalentView* Talents)
{
	Stats.TalentCards = 0;
	const colony::DefDatabase& Defs = Sim.defs();
	const int32 Free = Talents ? Talents->pointsFree : 0;
	C.Heading(CpLeft, 126.0f, TEXT("Talents"));
	C.Text(CpRight, 124.0f, 24.0f, Free > 0 ? ColonyHud::Ember() : ColonyHud::TextDim(),
		Free == 1 ? FString(TEXT("1 point to spend")) : FString::Printf(TEXT("%d points to spend"), Free), 1.0f);
	const int32 TraitPoints = Talents ? Talents->traitPoints : 0;
	const int32 LevelHealth = Talents ? FMath::RoundToInt32((Talents->hpFactor - 1.0f) * 100.0f) : 0;
	C.Text(CpRight - 300.0f, 127.0f, 20.0f, ColonyHud::TextDim(),
		FString::Printf(TEXT("Health from levels +%d%%     Trait points %d"), LevelHealth, TraitPoints), 1.0f);

	// One panel a tree, side by side; a tree wider than two branches or deeper than four steps scrolls in its own panel. Its move is the wide card at the bottom, always in sight.
	const colony::Def* Rules = Defs.find("Rules", "TalentRules");
	const bool bShut = Talents && Talents->shut;
	const int32 TreeCount = Rules ? static_cast<int32>(Rules->count("trees")) : 0;
	for (int32 TreeIndex = 0; TreeIndex < TreeCount; ++TreeIndex)
	{
		const std::string At = "trees." + std::to_string(TreeIndex);
		const float PanelGap = 14.0f;
		const float PanelWide = FMath::Max((CpRight - CpLeft + PanelGap) / TreeCount - PanelGap, 340.0f);
		const float PanelLeft = CpLeft + TreeIndex * (PanelWide + PanelGap);
		ImGui::PushID(TreeIndex);
		DrawTalentTree(C, Sim, Talents, TreeIndex, Rules->text((At + ".name").c_str()), CpCap(Rules->text((At + ".label").c_str())),
			UTF8_TO_TCHAR(Rules->text((At + ".description").c_str()).c_str()), PanelLeft, PanelWide);
		ImGui::PopID();
	}
	if (bShut && Rules)
	{
		C.Text(CpLeft, 1030.0f, 22.0f, ColonyHud::Ember(), UTF8_TO_TCHAR(Rules->text("lockedText").c_str()));
		return;
	}
	C.Text(CpLeft, 1030.0f, 20.0f, ColonyHud::TextDim(), TEXT("Every level gives you one talent point, one trait point and a little more health. You earn levels by finishing quests. A move is used with its key while you walk."));
}
