#include "QuestPanelSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"

#include <imgui.h>

#include "ColonyHudStyle.h"

#include "ColonyHudSubsystem.h"
#include "CrashIntroSubsystem.h"
#include "FilmSubsystem.h"
#include "HudLayout.h"
#include "KeyBindings.h"
#include "OverseerMapSubsystem.h"
#include "OverseerPawn.h"
#include "OverseerSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "QuestTuningSubsystem.h"
#include "SimSubsystem.h"
#if __has_include("TravelPanelSubsystem.h")
#include "TravelPanelSubsystem.h"
#define QUEST_PANEL_TRAVEL_MARKS 1
#else
#define QUEST_PANEL_TRAVEL_MARKS 0
#endif

#include "ColonySim/Clock.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

#include <algorithm>
#include <string>

namespace
{
	TAutoConsoleVariable<int32> GQuestShowUi(
		TEXT("Quests.UI"), 1, TEXT("1 shows the quest window when it is open, 0 hides it."), ECVF_Default);

	FAutoConsoleCommandWithWorld GQuestOpenCommand(
		TEXT("Quests.Open"), TEXT("Opens or closes the quest window (offers, quests under way, finished quests)."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (UQuestPanelSubsystem* Quests = World ? World->GetSubsystem<UQuestPanelSubsystem>() : nullptr)
			{
				Quests->SetOpen(!Quests->IsOpen());
			}
		}));

	// QuestView::state (colony::QuestState).
	constexpr uint8 QuestOffered = 0;
	constexpr uint8 QuestActive = 1;
	constexpr uint8 QuestCompleted = 2;
	constexpr uint8 QuestFailed = 3;
	constexpr uint8 QuestDeclined = 4;

	void QpText(const FString& Text)
	{
		const FTCHARToUTF8 Utf8(*Text);
		ImGui::TextUnformatted(Utf8.Get(), Utf8.Get() + Utf8.Length());
	}

	void QpTextColored(const ImVec4& Color, const FString& Text)
	{
		ImGui::PushStyleColor(ImGuiCol_Text, Color);
		QpText(Text);
		ImGui::PopStyleColor();
	}

	void QpTextWrapped(const ImVec4& Color, const FString& Text)
	{
		ImGui::PushStyleColor(ImGuiCol_Text, Color);
		ImGui::TextWrapped("%s", TCHAR_TO_UTF8(*Text));
		ImGui::PopStyleColor();
	}

	FString QpCapital(const std::string& Text)
	{
		FString Out = UTF8_TO_TCHAR(Text.c_str());
		if (Out.Len() > 0)
		{
			Out[0] = FChar::ToUpper(Out[0]);
		}
		return Out;
	}

	ImGuiWindowFlags QpFlags()
	{
		return ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
			ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
	}

	/** "2 days", "5 h", "less than an hour". */
	FString QpSpan(int64 Seconds)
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

	const char* QpStateWord(uint8 State)
	{
		switch (State)
		{
			case QuestOffered: return "waiting for an answer";
			case QuestActive: return "under way";
			case QuestCompleted: return "done";
			case QuestFailed: return "failed";
			case QuestDeclined: return "declined";
			default: return "lapsed";
		}
	}

	ImVec4 QpStateColor(uint8 State)
	{
		switch (State)
		{
			case QuestOffered: return ImVec4(0.95f, 0.85f, 0.35f, 1.0f);
			case QuestActive: return ImVec4(0.55f, 0.75f, 0.95f, 1.0f);
			case QuestCompleted: return ImVec4(0.55f, 0.85f, 0.55f, 1.0f);
			case QuestFailed: return ImVec4(0.95f, 0.35f, 0.30f, 1.0f);
			default: return ImVec4(0.6f, 0.6f, 0.6f, 1.0f);
		}
	}

	const ImVec4 QpGrey(0.7f, 0.7f, 0.7f, 1.0f);

	/** The quest's place is known and lies on the map being looked at: the colony's own, or one of the big city's districts. */
	bool QpOnThisMap(const USimSubsystem& Bridge, const colony::QuestView& Quest)
	{
		const int32 Tile = Bridge.GetViewedTile();
		return Tile < 0 ? Quest.siteHome : (Quest.sitePlaced && Quest.siteTile == Tile);
	}

	// Whether the list on the right side shows, kept over games in GameUserSettings.ini.
	constexpr const TCHAR* QpPrefsSection = TEXT("Rim3D.Quests");

	/** "Hard: bring a squad (5 to 8 people, you counted).   250 XP for you.", and a line of advice where the quest has one. */
	void QpEffortLine(const colony::QuestView& Quest)
	{
		if (Quest.effort > 0)
		{
			FString People;
			if (Quest.partyMost > 1)
			{
				People = Quest.partyLeast < Quest.partyMost ? FString::Printf(TEXT(" (%d to %d people, you counted)"), Quest.partyLeast, Quest.partyMost)
					: FString::Printf(TEXT(" (%d people, you counted)"), Quest.partyMost);
			}
			QpTextWrapped(ColonyHud::Ember(), FString::Printf(TEXT("%s: %s%s.   %d XP for you."), *QpCapital(Quest.effortName), UTF8_TO_TCHAR(Quest.effortWho.c_str()), *People, Quest.xp));
		}
		if (!Quest.advice.empty())
		{
			QpTextWrapped(ColonyHud::Ember(), UTF8_TO_TCHAR(Quest.advice.c_str()));
		}
	}
}

// ---- Setup -------------------------------------------------------------------------------------

bool UQuestPanelSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UQuestPanelSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UQuestPanelSubsystem, STATGROUP_Tickables);
}

void UQuestPanelSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (GConfig)
	{
		GConfig->GetBool(QpPrefsSection, TEXT("ListShown"), bListShown, GGameUserSettingsIni);
	}
	if (USimSubsystem* Bridge = Collection.InitializeDependency<USimSubsystem>())
	{
		EventHandle = Bridge->OnSimEvent.AddUObject(this, &UQuestPanelSubsystem::OnSimEvent);
		EventSource = Bridge;
	}
}

void UQuestPanelSubsystem::Deinitialize()
{
	if (USimSubsystem* Bridge = EventSource.Get())
	{
		Bridge->OnSimEvent.Remove(EventHandle);
	}
	Super::Deinitialize();
}

USimSubsystem* UQuestPanelSubsystem::GetBridge() const
{
	UWorld* World = GetWorld();
	return World ? World->GetSubsystem<USimSubsystem>() : nullptr;
}

bool UQuestPanelSubsystem::IsOverseerActive() const
{
	UWorld* World = GetWorld();
	const UOverseerSubsystem* Overseer = World ? World->GetSubsystem<UOverseerSubsystem>() : nullptr;
	return Overseer && Overseer->IsOverseerActive();
}

void UQuestPanelSubsystem::SyncWithSim()
{
	// A new sim (a new game, a load) starts with a clean list. Checked wherever the sim's state comes in, since events
	// and clicks can come before the next tick.
	const USimSubsystem* Bridge = GetBridge();
	if (Bridge && ContentGeneration != Bridge->GetSimGeneration())
	{
		ContentGeneration = Bridge->GetSimGeneration();
		ResetForNewSim();
	}
}

void UQuestPanelSubsystem::ResetForNewSim()
{
	bOpen = false;
	bTuning = false;
	bUnseenOffer = false;
	Outcomes.Reset();
	OpenLogName.clear();
	PageName.clear();
	PageLeft = 0.0f;
	MarkedPlaces.Reset();
	GivingUp = 0;
	Stats.CommandsSent = 0;
}

void UQuestPanelSubsystem::Submit(colony::Command Command)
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

void UQuestPanelSubsystem::OnSimEvent(const colony::Event& Event)
{
	SyncWithSim();
	switch (Event.type)
	{
		case colony::EventType::QuestOffered:
			bUnseenOffer = !bOpen;
			break;
		case colony::EventType::QuestExpired:
		case colony::EventType::QuestCompleted:
		case colony::EventType::QuestFailed:
			Outcomes.Add(static_cast<uint32>(Event.count), UTF8_TO_TCHAR(Event.message.c_str()));
			break;
		case colony::EventType::StoryLogFound:
		{
			// Something written just found on foot is held up to read (what she remembers from the Primer isn't).
			const USimSubsystem* Bridge = GetBridge();
			const colony::Def* Log = Bridge && Bridge->GetSim() && Event.def.valid() ? &Bridge->GetSim()->defs().get(Event.def) : nullptr;
			if (Log && Log->text("kind") == "log" && !IsOverseerActive())
			{
				PageName = Log->defName();
				// Time to read it: a second for every 14 letters.
				PageLeft = FMath::Clamp(static_cast<float>(Log->text("text").size()) / 14.0f, 10.0f, 45.0f);
			}
			break;
		}
		default:
			break;
	}
}

// ---- What a click does -------------------------------------------------------------------------

void UQuestPanelSubsystem::SetOpen(bool bInOpen)
{
	SyncWithSim();
	bOpen = bInOpen;
	if (bOpen)
	{
		bUnseenOffer = false;
	}
}

const colony::QuestView* UQuestPanelSubsystem::FindQuest(uint32 Quest) const
{
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || Quest == 0)
	{
		return nullptr;
	}
	for (const colony::QuestView& View : Bridge->GetCurrentSnapshot().quests)
	{
		if (View.id == Quest)
		{
			return &View;
		}
	}
	return nullptr;
}

int32 UQuestPanelSubsystem::CountOffered() const
{
	const USimSubsystem* Bridge = GetBridge();
	int32 Count = 0;
	if (Bridge && Bridge->GetSim())
	{
		for (const colony::QuestView& View : Bridge->GetCurrentSnapshot().quests)
		{
			Count += View.state == QuestOffered ? 1 : 0;
		}
	}
	return Count;
}

int32 UQuestPanelSubsystem::CountActive() const
{
	const USimSubsystem* Bridge = GetBridge();
	int32 Count = 0;
	if (Bridge && Bridge->GetSim())
	{
		for (const colony::QuestView& View : Bridge->GetCurrentSnapshot().quests)
		{
			Count += View.state == QuestActive ? 1 : 0;
		}
	}
	return Count;
}

FString UQuestPanelSubsystem::GetOutcome(uint32 Quest) const
{
	const FString* Outcome = Outcomes.Find(Quest);
	return Outcome ? *Outcome : FString();
}

bool UQuestPanelSubsystem::Accept(uint32 Quest)
{
	const colony::QuestView* View = FindQuest(Quest);
	if (!View || View->state != QuestOffered)
	{
		return false;
	}
	colony::QuestCommand Command;
	Command.action = "accept";
	Command.quest = Quest;
	Submit(std::move(Command));
	return true;
}

bool UQuestPanelSubsystem::Decline(uint32 Quest)
{
	const colony::QuestView* View = FindQuest(Quest);
	if (!View || View->state != QuestOffered)
	{
		return false;
	}
	colony::QuestCommand Command;
	Command.action = "decline";
	Command.quest = Quest;
	Submit(std::move(Command));
	return true;
}

bool UQuestPanelSubsystem::Choose(uint32 Quest, const std::string& Option)
{
	const colony::QuestView* View = FindQuest(Quest);
	const bool bCan = View && View->state == QuestActive && std::any_of(View->options.begin(), View->options.end(),
		[&Option](const colony::QuestView::Option& Each) { return Each.id == Option && Each.whyNot.empty(); });
	if (!bCan)
	{
		return false;
	}
	colony::QuestCommand Command;
	Command.action = "choose";
	Command.quest = Quest;
	Command.kind = Option;
	Submit(std::move(Command));
	return true;
}

bool UQuestPanelSubsystem::Abandon(uint32 Quest)
{
	const colony::QuestView* View = FindQuest(Quest);
	if (!View || View->state != QuestActive || !View->errand)
	{
		return false;
	}
	colony::QuestCommand Command;
	Command.action = "abandon";
	Command.quest = Quest;
	Submit(std::move(Command));
	return true;
}

bool UQuestPanelSubsystem::Start(uint32 Quest)
{
	const colony::QuestView* View = FindQuest(Quest);
	if (!View || !View->canStart)
	{
		return false;
	}
	colony::QuestCommand Command;
	Command.action = "start";
	Command.quest = Quest;
	Submit(std::move(Command));
	return true;
}

void UQuestPanelSubsystem::DrawCall(const colony::QuestView& Quest)
{
	// Somebody of the story waits for an answer, as long as it takes: the scene begins when she gives it.
	if (Quest.scene.empty())
	{
		return;
	}
	++Stats.CallFrames;
	if (!ImGui::Button(TCHAR_TO_UTF8(*QpCapital(Quest.sceneButton))))
	{
		return;
	}
	colony::QuestCommand Command;
	Command.action = "scene";
	Command.quest = Quest.id;
	SetOpen(false);
	Submit(std::move(Command));
}

void UQuestPanelSubsystem::DrawStart(const colony::QuestView& Quest)
{
	if (Quest.started)
	{
		QpTextColored(ColonyHud::Good(), TEXT("Under way: nothing else will happen meanwhile."));
	}
	if (!Quest.canStart && Quest.startWhy.empty())
	{
		return;
	}
	ImGui::BeginDisabled(!Quest.canStart);
	if (ImGui::Button("Start now"))
	{
		Start(Quest.id);
	}
	ImGui::EndDisabled();
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
	{
		ImGui::SetTooltip("%s", Quest.canStart
			? "It starts by itself when you get there. Start it now and no raid or other event comes until it is done, for a day and a half at most."
			: Quest.startWhy.c_str());
	}
}

bool UQuestPanelSubsystem::Claim(const colony::KnownPlaceView& Place)
{
	if (!Place.canClaim || !Place.placed)
	{
		return false;
	}
	colony::ClaimPlaceCommand Command;
	Command.tile = Place.home ? -1 : Place.tile;
	Command.cell = colony::CellPos{FMath::FloorToInt32(Place.x), FMath::FloorToInt32(Place.y), 0};
	Submit(std::move(Command));
	return true;
}

bool UQuestPanelSubsystem::HasChoice() const
{
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim())
	{
		return false;
	}
	const std::vector<colony::QuestView>& Quests = Bridge->GetCurrentSnapshot().quests;
	return std::any_of(Quests.begin(), Quests.end(), [](const colony::QuestView& Quest) { return !Quest.options.empty(); });
}

const colony::QuestView* UQuestPanelSubsystem::GetChapter() const
{
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim())
	{
		return nullptr;
	}
	for (const colony::QuestView& View : Bridge->GetCurrentSnapshot().quests)
	{
		if (View.story && View.chapter > 0 && View.state == QuestActive)
		{
			return &View;
		}
	}
	return nullptr;
}

int32 UQuestPanelSubsystem::CountUnreadLogs() const
{
	const USimSubsystem* Bridge = GetBridge();
	int32 Count = 0;
	if (Bridge && Bridge->GetSim())
	{
		for (const colony::StoryLogView& Log : Bridge->GetCurrentSnapshot().storyLogs)
		{
			Count += Log.read ? 0 : 1;
		}
	}
	return Count;
}

void UQuestPanelSubsystem::OpenLog(const std::string& Name)
{
	OpenLogName = Name;
	const USimSubsystem* Bridge = GetBridge();
	if (Name.empty() || !Bridge || !Bridge->GetSim())
	{
		return;
	}
	for (const colony::StoryLogView& Log : Bridge->GetCurrentSnapshot().storyLogs)
	{
		if (Log.name == Name && !Log.read)
		{
			colony::QuestCommand Command;
			Command.action = "readLog";
			Command.kind = Name;
			Submit(std::move(Command));
			return;  // the list may be a new one now
		}
	}
}

// ---- The tick and the window -------------------------------------------------------------------

void UQuestPanelSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim())
	{
		return;
	}
	SyncWithSim();
	MarkPlaces();
	if (GQuestShowUi.GetValueOnGameThread() == 0 || Bridge->IsTitleBackdrop())
	{
		return;
	}
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && Rim3DKeys::WasPressed(PC, ERim3DAction::QuestList))
	{
		const ImGui::FScopedContext KeyContext;
		if (!KeyContext || !ImGui::GetIO().WantTextInput)
		{
			SetListShown(!bListShown);
		}
	}
	if (!IsOverseerActive())
	{
		DrawWalking(*Bridge, DeltaTime);
		return;
	}
	IConsoleVariable* ShowUi = IConsoleManager::Get().FindConsoleVariable(TEXT("Overseer.UI"));
	if (ShowUi && ShowUi->GetInt() == 0)
	{
		return;
	}
	const UColonyHudSubsystem* Hud = GetWorld()->GetSubsystem<UColonyHudSubsystem>();
	if (!Hud || !Hud->IsGameMenuOpen())
	{
		DrawList(*Bridge, false);
	}
	if (bOpen)
	{
		DrawWindow(*Bridge);
	}
}

// ---- The list on the right side (sneed 2026-12-23) ---------------------------------------------

void UQuestPanelSubsystem::SetListShown(bool bShown)
{
	bListShown = bShown;
	if (GConfig && !FString(FCommandLine::Get()).Contains(TEXT("-SmokeTest=")))
	{
		GConfig->SetBool(QpPrefsSection, TEXT("ListShown"), bListShown, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}

void UQuestPanelSubsystem::DrawListQuest(const USimSubsystem& Bridge, const colony::QuestView& Quest, float Scale)
{
	QpTextWrapped(ColonyHud::Accent(), Quest.xp > 0 ? FString::Printf(TEXT("%s  (%d XP)"), *QpCapital(Quest.label), Quest.xp) : QpCapital(Quest.label));
	++Stats.ListQuests;
	if (!Quest.options.empty() && !Quest.story)
	{
		QpTextWrapped(ColonyHud::Ember(), TEXT("Waits for your answer: open Quests in the overseer view."));
		return;
	}
	for (const colony::QuestView::Step& Step : Quest.steps)
	{
		// Done ones stay, ticked off, so you see how far you are.
		const FString Count = Step.need > 1 && !Step.done ? FString::Printf(TEXT("  %d/%d"), Step.have, Step.need) : FString();
		QpTextWrapped(Step.done ? ColonyHud::Good() : ColonyHud::TextMain(),
			FString::Printf(TEXT("%s %s%s"), Step.done ? TEXT("[x]") : TEXT("[  ]"), UTF8_TO_TCHAR(Step.label.c_str()), *Count));
		++Stats.ListSteps;
	}
	if (Quest.started)
	{
		QpTextColored(ColonyHud::Good(), TEXT("Under way"));
	}
	if (!Quest.scene.empty())
	{
		QpTextColored(ColonyHud::Ember(), FString::Printf(TEXT("%s: %s"), *Rim3DKeys::GetKeyLabel(ERim3DAction::Interact), *QpCapital(Quest.sceneButton)));
	}
	if (const FString Where = Quest.siteName.empty() ? FString() : WhereIs(Bridge, Quest); !Where.IsEmpty())
	{
		QpTextColored(QpGrey, Where);
	}
	if (Quest.deadline > 0)
	{
		QpTextColored(QpGrey, FString::Printf(TEXT("%s left"), *QpSpan(FMath::Max<int64>(0, Quest.deadline - Bridge.GetGameSeconds()))));
	}
	ImGui::Dummy(ImVec2(1.0f, 3.0f * Scale));
}

void UQuestPanelSubsystem::DrawList(USimSubsystem& Bridge, bool bWalking)
{
	const std::vector<colony::QuestView>& Quests = Bridge.GetCurrentSnapshot().quests;
	const int32 Active = CountActive();
	Stats.ListQuests = 0;
	Stats.ListSteps = 0;
	Stats.ListHeadings = 0;
	if (Active == 0 || (!bListShown && bWalking))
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
	const float Scale = FMath::Clamp(Viewport->Size.y / 1080.0f, 1.0f, 2.0f);
	ColonyHud::ApplyFrameStyle(Scale);
	HudLayout::PlaceRight(Viewport, HudLayout::ERightSlot::Quests, Scale);
	ImGui::SetNextWindowBgAlpha(bWalking ? 0.45f : 0.8f);
	if (bListShown)
	{
		const float Width = 330.0f * Scale;
		ImGui::SetNextWindowSizeConstraints(ImVec2(Width, 0.0f), ImVec2(Width, Viewport->Size.y * 0.42f));
	}
	if (ImGui::Begin("##QuestList", nullptr, bWalking ? QpFlags() | ImGuiWindowFlags_NoInputs : QpFlags() | ImGuiWindowFlags_NoBringToFrontOnFocus))
	{
		HudLayout::ReportRight(HudLayout::ERightSlot::Quests);
		const FString Key = Rim3DKeys::GetKeyLabel(ERim3DAction::QuestList);
		if (bWalking)
		{
			QpTextColored(QpGrey, FString::Printf(TEXT("Quests   %s hides them"), *Key));
		}
		else
		{
			// The heading is the button: one click folds the list away, another brings it back.
			if (ImGui::SmallButton(TCHAR_TO_UTF8(*FString::Printf(TEXT("%s Quests (%d)###QuestListToggle"), bListShown ? TEXT("-") : TEXT("+"), Active))))
			{
				SetListShown(!bListShown);
			}
			ColonyHud::Tip(FString::Printf(TEXT("Show or hide this list. Key: %s"), *Key));
			if (bListShown)
			{
				ImGui::SameLine();
				if (ImGui::SmallButton("Open all"))
				{
					SetOpen(true);
				}
			}
		}
		if (bListShown)
		{
			++Stats.TrackerFrames;
			// The main line first, then the side quests, each under its own heading (sneed 2026-12-23).
			for (const bool bMain : {true, false})
			{
				bool bHeading = false;
				for (const colony::QuestView& Quest : Quests)
				{
					if (Quest.state != QuestActive || Quest.main != bMain)
					{
						continue;
					}
					if (!bHeading)
					{
						bHeading = true;
						ImGui::SeparatorText(bMain ? "Main quest" : "Side quests (optional)");
						++Stats.ListHeadings;
					}
					DrawListQuest(Bridge, Quest, Scale);
				}
			}
			for (const colony::QuestView& Quest : Quests)
			{
				if (Quest.state == QuestOffered)
				{
					QpTextWrapped(ColonyHud::Ember(), FString::Printf(TEXT("%s: waits for your answer. Open Quests in the overseer view."), *QpCapital(Quest.label)));
				}
			}
		}
	}
	ImGui::End();
}

void UQuestPanelSubsystem::DrawWindow(USimSubsystem& Bridge)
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

	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x * 0.5f, Viewport->Pos.y + Viewport->Size.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSizeConstraints(ImVec2(620.0f * Scale, 0.0f), ImVec2(620.0f * Scale, Viewport->Size.y * 0.8f));
	ColonyHud::HeldBoxes().Add(ImHashStr("##QuestWindow"));
	if (ImGui::Begin("##QuestWindow", nullptr, QpFlags() & ~ImGuiWindowFlags_NoScrollbar))
	{
		++Stats.WindowFrames;
		Stats.OfferedRows = 0;
		Stats.ActiveRows = 0;
		Stats.FinishedRows = 0;
		Stats.StorySteps = 0;
		Stats.LogRows = 0;
		Stats.ChoiceRows = 0;
		Stats.PlaceRows = 0;
		QpText(TEXT("Quests"));
		ImGui::SameLine();
		if (ImGui::SmallButton("Close"))
		{
			SetOpen(false);
			ImGui::End();
			return;
		}
		ImGui::SameLine();
		if (ImGui::SmallButton(bTuning ? "Back to the quests" : "Difficulty and tuning"))
		{
			bTuning = !bTuning;
		}
		if (UQuestTuningSubsystem* Tuning = bTuning ? GetWorld()->GetSubsystem<UQuestTuningSubsystem>() : nullptr)
		{
			Tuning->Draw(Bridge, Scale);
			ImGui::End();
			return;
		}
		// Before the lists: opening a log can step the sim, which makes a new snapshot.
		DrawStory(Bridge, Scale);
		// A copy: an answer given while the game is paused steps the sim, which replaces the snapshot under these loops.
		const std::vector<colony::QuestView> Quests = Bridge.GetCurrentSnapshot().quests;
		const uint32 ChapterId = GetChapter() ? GetChapter()->id : 0;

		ImGui::SeparatorText("Side quests waiting for an answer");
		for (const colony::QuestView& Quest : Quests)
		{
			if (Quest.state == QuestOffered)
			{
				DrawQuest(Bridge, Quest, Scale);
				++Stats.OfferedRows;
			}
		}
		if (Stats.OfferedRows == 0)
		{
			QpTextColored(QpGrey, TEXT("No offers. Word comes now and then from travellers and neighbours."));
		}

		// The open chapter is above, in "Your story"; what the main line has under way beside it (the Vigil's scouts) comes first.
		for (const bool bMain : {true, false})
		{
			bool bHeading = !bMain;
			if (!bMain)
			{
				ImGui::SeparatorText("Side quests under way");
			}
			for (const colony::QuestView& Quest : Quests)
			{
				if (Quest.state != QuestActive || Quest.id == ChapterId || Quest.main != bMain)
				{
					continue;
				}
				if (!bHeading)
				{
					bHeading = true;
					ImGui::SeparatorText("Main quest under way");
				}
				DrawQuest(Bridge, Quest, Scale);
				++Stats.ActiveRows;
			}
		}
		if (Stats.ActiveRows == 0)
		{
			QpTextColored(QpGrey, TEXT("Nothing under way."));
		}

		DrawPlaces(Bridge, Scale);

		// Finished ones, newest first (the sim keeps them in id order).
		int32 Finished = 0;
		for (const colony::QuestView& Quest : Quests)
		{
			Finished += Quest.state != QuestOffered && Quest.state != QuestActive ? 1 : 0;
		}
		if (Finished > 0 && ImGui::CollapsingHeader(TCHAR_TO_UTF8(*FString::Printf(TEXT("Finished (%d)"), Finished)), ImGuiTreeNodeFlags_DefaultOpen))
		{
			for (auto It = Quests.rbegin(); It != Quests.rend(); ++It)
			{
				if (It->state != QuestOffered && It->state != QuestActive)
				{
					DrawQuest(Bridge, *It, Scale);
					++Stats.FinishedRows;
				}
			}
		}
	}
	ImGui::End();
}

void UQuestPanelSubsystem::DrawQuest(USimSubsystem& Bridge, const colony::QuestView& Quest, float Scale)
{
	const colony::Sim& Sim = *Bridge.GetSim();
	const colony::Def* Def = Sim.defs().find("Quests", Quest.kind);
	const int64 Now = Bridge.GetGameSeconds();
	const std::string Type = Def ? Def->text("questType") : std::string();

	ImGui::PushID(static_cast<int>(Quest.id));
	QpText(QpCapital(Quest.label));
	ImGui::SameLine();
	QpTextColored(QpStateColor(Quest.state), FString::Printf(TEXT("  %s"), UTF8_TO_TCHAR(QpStateWord(Quest.state))));

	if (Quest.errand)
	{
		DrawErrand(Quest, Now, Scale);
	}
	if (Quest.state == QuestOffered || Quest.state == QuestActive)
	{
		QpEffortLine(Quest);
		if (Def && !Quest.errand)
		{
			QpTextWrapped(QpGrey, UTF8_TO_TCHAR((Quest.text.empty() ? Def->text("text") : Quest.text).c_str()));
			if (Type == "Traveller" && Quest.goodwill > 0)
			{
				QpTextColored(QpGrey, FString::Printf(TEXT("For %s (reputation +%d)."), UTF8_TO_TCHAR(Quest.giver.c_str()), Quest.goodwill));
			}
			for (const colony::QuestView::Step& Step : Quest.steps)
			{
				QpTextWrapped(Step.done ? ColonyHud::Good() : ColonyHud::TextMain(),
					FString::Printf(TEXT("%s  %s"), Step.done ? TEXT("[x]") : TEXT("[  ]"), UTF8_TO_TCHAR(Step.label.c_str())));
			}
		}
		if (Quest.newcomer && !Quest.race.empty())
		{
			QpTextColored(QpGrey, FString::Printf(TEXT("Race: %s."), UTF8_TO_TCHAR(Quest.race.c_str())));
		}
		// What comes of it.
		const colony::Def* Faction = Def ? Sim.defs().find("Factions", Def->text("faction", "Pirate")) : nullptr;
		const FString Raiders = Faction ? UTF8_TO_TCHAR(Faction->label().c_str()) : TEXT("raiders");
		if (Type == "Refugees")
		{
			QpText(FString::Printf(TEXT("%d %s join the colony; %s follow with a raid of %.0f points."), Quest.people, Quest.people == 1 ? TEXT("person") : TEXT("people"), *Raiders, Quest.points));
		}
		else if (Type == "Wanderer")
		{
			QpText(TEXT("One person joins the colony."));
		}
		else if (Type == "Stash")
		{
			QpText(TEXT("The goods land near the colony at once."));
		}
		else if (Type == "Defend" && Quest.story)
		{
			// Nobody tells you how many the Vigil sends.
			QpText(TEXT("Beat them within a day of their coming."));
		}
		else if (Type == "Defend")
		{
			QpText(FString::Printf(TEXT("%s send a raid of %.0f points; beat it within a day."), *Raiders, Quest.points));
		}
		if (!Quest.rewards.empty())
		{
			FString Rewards;
			for (const std::pair<std::string, int>& Reward : Quest.rewards)
			{
				const colony::Def* Thing = Sim.defs().find("Things", Reward.first);
				Rewards += FString::Printf(TEXT("%s%d %s"), Rewards.IsEmpty() ? TEXT("") : TEXT(", "), Reward.second,
					Thing ? UTF8_TO_TCHAR(Thing->label().c_str()) : UTF8_TO_TCHAR(Reward.first.c_str()));
			}
			QpTextColored(ImVec4(0.55f, 0.85f, 0.55f, 1.0f), FString::Printf(TEXT("Reward: %s"), *Rewards));
		}
	}

	if (Quest.state == QuestOffered)
	{
		QpTextColored(QpGrey, FString::Printf(TEXT("The offer stands for %s."), *QpSpan(FMath::Max<int64>(0, Quest.expiresAt - Now))));
		if (ImGui::Button(Quest.newcomer ? "Take them in" : "Accept"))
		{
			Accept(Quest.id);
		}
		ImGui::SameLine();
		if (ImGui::Button(Quest.newcomer ? "Turn them away" : "Decline"))
		{
			Decline(Quest.id);
		}
	}
	else if (Quest.errand)
	{
		// Its own lines say how long is left and how it ended.
	}
	else if (Type == "Traveller" && Quest.state == QuestActive)
	{
		QpTextColored(ColonyHud::Ember(), FString::Printf(TEXT("%s will be here in %s."), *QpCapital(Quest.giver), *QpSpan(FMath::Max<int64>(0, Quest.deadline - Now))));
	}
	else if (Quest.state == QuestActive && Quest.deadline > 0)
	{
		// The raid comes `deadlineHours` before the deadline.
		const int64 LaunchAt = Quest.deadline - static_cast<int64>((Def ? Def->number("deadlineHours", 24.0) : 24.0) * colony::kSecondsPerHour);
		if (Now < LaunchAt)
		{
			QpTextColored(ImVec4(0.95f, 0.65f, 0.30f, 1.0f), FString::Printf(TEXT("The raiders come in about %s."), *QpSpan(LaunchAt - Now)));
		}
		else
		{
			QpTextColored(ImVec4(0.95f, 0.65f, 0.30f, 1.0f), FString::Printf(TEXT("The raid is on. Beat it within %s."), *QpSpan(FMath::Max<int64>(0, Quest.deadline - Now))));
		}
	}
	else if (Quest.state != QuestActive)
	{
		const FString Outcome = GetOutcome(Quest.id);
		if (!Outcome.IsEmpty() && Outcome != UTF8_TO_TCHAR(Quest.kind.c_str()))
		{
			QpTextColored(QpGrey, QpCapital(TCHAR_TO_UTF8(*Outcome)) + TEXT("."));
		}
	}
	if (Quest.state == QuestActive)
	{
		DrawStart(Quest);
	}
	ImGui::Separator();
	ImGui::PopID();
}

void UQuestPanelSubsystem::DrawErrand(const colony::QuestView& Quest, int64 Now, float Scale)
{
	if (Quest.state != QuestOffered && Quest.state != QuestActive)
	{
		QpTextWrapped(QpGrey, UTF8_TO_TCHAR(Quest.now.c_str()));
		return;
	}
	QpTextWrapped(ColonyHud::TextMain(), UTF8_TO_TCHAR(Quest.text.c_str()));
	QpTextColored(QpGrey, Quest.goodwill > 0
		? FString::Printf(TEXT("For %s (reputation +%d)."), UTF8_TO_TCHAR(Quest.giver.c_str()), Quest.goodwill)
		: FString::Printf(TEXT("For %s."), UTF8_TO_TCHAR(Quest.giver.c_str())));
	if (Quest.state != QuestActive)
	{
		return;
	}
	for (const colony::QuestView::Step& Step : Quest.steps)
	{
		const FString Count = Step.need > 1 && !Step.done ? FString::Printf(TEXT("  (%d of %d)"), Step.have, Step.need) : FString();
		QpTextWrapped(Step.done ? ColonyHud::Good() : ColonyHud::TextMain(),
			FString::Printf(TEXT("%s  %s%s"), Step.done ? TEXT("[x]") : TEXT("[  ]"), UTF8_TO_TCHAR(Step.label.c_str()), *Count));
	}
	if (Quest.siteTile >= 0)
	{
		QpTextColored(QpGrey, FString::Printf(TEXT("%s is marked on the world map."), *QpCapital(Quest.siteName)));
	}
	if (Quest.options.empty())
	{
		QpTextColored(ColonyHud::Ember(), FString::Printf(TEXT("%s left."), *QpSpan(FMath::Max<int64>(0, Quest.deadline - Now))));
		ImGui::SameLine();
		if (ImGui::SmallButton(GivingUp == Quest.id ? "Give up: sure?" : "Give up"))
		{
			if (GivingUp == Quest.id)
			{
				GivingUp = 0;
				Abandon(Quest.id);
			}
			else
			{
				GivingUp = Quest.id;
			}
		}
		return;
	}
	DrawChoices(Quest, Scale);
	QpTextColored(QpGrey, FString::Printf(TEXT("Without an answer the first one that can be done is taken in %s."), *QpSpan(FMath::Max<int64>(0, Quest.decideBy - Now))));
}

// A choice: the question, and a button for each answer with what comes of it.
void UQuestPanelSubsystem::DrawChoices(const colony::QuestView& Quest, float Scale)
{
	ImGui::Dummy(ImVec2(1.0f, 4.0f * Scale));
	QpTextWrapped(ColonyHud::Ember(), UTF8_TO_TCHAR(Quest.now.c_str()));
	for (const colony::QuestView::Option& Option : Quest.options)
	{
		ImGui::PushID(Option.id.c_str());
		ImGui::BeginDisabled(!Option.whyNot.empty());
		if (ImGui::Button(Option.label.c_str()))
		{
			Choose(Quest.id, Option.id);
		}
		ImGui::EndDisabled();
		ImGui::Indent(14.0f * Scale);
		if (!Option.does.empty())
		{
			QpTextWrapped(QpGrey, UTF8_TO_TCHAR(Option.does.c_str()));
		}
		if (!Option.whyNot.empty())
		{
			QpTextWrapped(ColonyHud::Bad(), UTF8_TO_TCHAR(Option.whyNot.c_str()));
		}
		ImGui::Unindent(14.0f * Scale);
		ImGui::PopID();
		++Stats.ChoiceRows;
	}
}

void UQuestPanelSubsystem::DrawPlaces(USimSubsystem& Bridge, float Scale)
{
	const std::vector<colony::KnownPlaceView> Places = Bridge.GetCurrentSnapshot().knownPlaces;  // a copy, like the quests
	if (Places.empty() || !ImGui::CollapsingHeader(TCHAR_TO_UTF8(*FString::Printf(TEXT("Places you know (%d)###Places"), static_cast<int32>(Places.size()))), ImGuiTreeNodeFlags_DefaultOpen))
	{
		return;
	}
	int32 Row = 0;
	for (const colony::KnownPlaceView& Place : Places)
	{
		ImGui::PushID(++Row);
		const TCHAR* State = TEXT("heard of");
		switch (Place.state)
		{
			case colony::KnownPlaceState::Found: State = TEXT("found"); break;
			case colony::KnownPlaceState::Entered: State = TEXT("not cleared yet"); break;
			case colony::KnownPlaceState::Cleared: State = TEXT("cleared"); break;
			case colony::KnownPlaceState::Claimed: State = TEXT("yours"); break;
			default: break;
		}
		QpText(QpCapital(Place.name));
		ImGui::SameLine();
		QpTextColored(Place.state == colony::KnownPlaceState::Claimed ? ColonyHud::Good() : QpGrey,
			FString::Printf(TEXT("  %s, %s"), Place.kind == "Town" ? TEXT("a town") : State, Place.home ? TEXT("near your colony") : TEXT("on the world map")));
		const int32 Viewed = Bridge.GetViewedTile();
		UOverseerMapSubsystem* Map = GetWorld()->GetSubsystem<UOverseerMapSubsystem>();
		if (Map && Place.placed && (Place.home ? Viewed < 0 : Place.tile == Viewed))
		{
			ImGui::SameLine();
			if (ImGui::SmallButton("Show it"))
			{
				Map->LookAt(Place.x, Place.y);
			}
		}
		if (Place.canClaim)
		{
			ImGui::SameLine();
			if (ImGui::SmallButton("Make it yours"))
			{
				Claim(Place);
			}
			ColonyHud::Tip(TEXT("Its walls, beds, stores and traps become the colony's and it joins your home area. Whoever held it may come back for it."));
		}
		ImGui::PopID();
		++Stats.PlaceRows;
	}
}

void UQuestPanelSubsystem::MarkPlaces()
{
#if QUEST_PANEL_TRAVEL_MARKS
	// The world map marks every place you know of away from home, with a button that plans the trip there.
	UTravelPanelSubsystem* Travel = GetWorld()->GetSubsystem<UTravelPanelSubsystem>();
	const USimSubsystem* Bridge = GetBridge();
	if (!Travel || !Bridge || !Bridge->GetSim())
	{
		return;
	}
	TArray<FTravelPlace> Places;
	FString Now;
	for (const colony::KnownPlaceView& Place : Bridge->GetCurrentSnapshot().knownPlaces)
	{
		if (Place.home || Place.tile < 0)
		{
			continue;
		}
		const FString Name = QpCapital(Place.name) + (Place.state == colony::KnownPlaceState::Claimed ? TEXT(" (yours)")
			: Place.state == colony::KnownPlaceState::Cleared ? TEXT(" (cleared)") : TEXT(""));
		Places.Add(FTravelPlace{Place.tile, Name});
		Now += FString::Printf(TEXT("%d:%s;"), Place.tile, *Name);
	}
	if (Now != MarkedPlaces)
	{
		MarkedPlaces = Now;
		Travel->SetMarkedPlaces(Places);
	}
#endif
}

// ---- The main story (docs/design/story.md) -----------------------------------------------------

FString UQuestPanelSubsystem::WhereIs(const USimSubsystem& Bridge, const colony::QuestView& Chapter) const
{
	if (Chapter.siteHome && Bridge.GetViewedTile() >= 0)
	{
		return TEXT("near your colony");
	}
	if (QpOnThisMap(Bridge, Chapter))
	{
		const APlayerController* PC = GetWorld()->GetFirstPlayerController();
		if (IsOverseerActive() || !PC || !PC->PlayerCameraManager)
		{
			return TEXT("on this map");
		}
		const double Far = FVector::Dist2D(PC->PlayerCameraManager->GetCameraLocation(), Bridge.SimToWorld(Chapter.siteX, Chapter.siteY, 0)) / 100.0;
		return FString::Printf(TEXT("%.0f m away"), FMath::Max(0.0, Far - Chapter.siteRadius));
	}
	return Chapter.siteTile >= 0 ? FString(TEXT("marked on the world map")) : FString();
}

void UQuestPanelSubsystem::DrawStory(USimSubsystem& Bridge, float Scale)
{
	const colony::QuestView* Chapter = GetChapter();
	if (Chapter)
	{
		ImGui::SeparatorText("Main quest: your story");
		const colony::Def* Def = Bridge.GetSim()->defs().find("Quests", Chapter->kind);
		QpTextColored(ColonyHud::Accent(), FString::Printf(TEXT("Chapter %d: %s"), Chapter->chapter, *QpCapital(Chapter->label)));
		QpEffortLine(*Chapter);
		if (Def)
		{
			QpTextWrapped(QpGrey, UTF8_TO_TCHAR(Def->text("text").c_str()));
		}
		for (const colony::QuestView::Step& Step : Chapter->steps)
		{
			const FString Count = Step.need > 1 && !Step.done ? FString::Printf(TEXT("  (%d of %d)"), Step.have, Step.need) : FString();
			QpTextColored(Step.done ? ColonyHud::Good() : ColonyHud::TextMain(),
				FString::Printf(TEXT("%s  %s%s"), Step.done ? TEXT("[x]") : TEXT("[  ]"), UTF8_TO_TCHAR(Step.label.c_str()), *Count));
			++Stats.StorySteps;
		}
		if (!Chapter->siteName.empty())
		{
			QpText(FString::Printf(TEXT("%s: %s"), *QpCapital(Chapter->siteName), *WhereIs(Bridge, *Chapter)));
			UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>();
			AOverseerPawn* Pawn = Overseer ? Overseer->GetOverseerPawn() : nullptr;
			if (Chapter->siteHome && Pawn && Bridge.GetViewedTile() < 0)
			{
				ImGui::SameLine();
				if (ImGui::SmallButton("Show it"))
				{
					Pawn->FocusOn(Bridge.SimToWorld(Chapter->siteX, Chapter->siteY, 0));
				}
			}
		}
		if (Chapter->deadline > 0)
		{
			QpTextColored(ColonyHud::Ember(), FString::Printf(TEXT("%s left."), *QpSpan(FMath::Max<int64>(0, Chapter->deadline - Bridge.GetGameSeconds()))));
		}
		DrawStart(*Chapter);
		DrawCall(*Chapter);
		if (!Chapter->options.empty())
		{
			const colony::QuestView Asks = *Chapter;  // a copy: an answer can step the sim and replace the snapshot
			DrawChoices(Asks, Scale);
		}
	}
	DrawLogBook(Bridge, Scale);
}

void UQuestPanelSubsystem::DrawLogBook(USimSubsystem& Bridge, float Scale)
{
	// A copy: opening an entry can step the sim and replace the snapshot under this loop.
	const std::vector<colony::StoryLogView> Logs = Bridge.GetCurrentSnapshot().storyLogs;
	if (Logs.empty())
	{
		return;
	}
	const int32 Unread = CountUnreadLogs();
	const FString Heading = Unread > 0 ? FString::Printf(TEXT("Log book (%d new)###LogBook"), Unread) : FString(TEXT("Log book###LogBook"));
	if (!ImGui::CollapsingHeader(TCHAR_TO_UTF8(*Heading), ImGuiTreeNodeFlags_DefaultOpen))
	{
		return;
	}
	// Newest first.
	for (auto It = Logs.rbegin(); It != Logs.rend(); ++It)
	{
		const colony::Def* Log = Bridge.GetSim()->defs().find("StoryLogs", It->name);
		if (!Log)
		{
			continue;
		}
		ImGui::PushID(It->name.c_str());
		const bool bThis = OpenLogName == It->name;
		ImGui::PushStyleColor(ImGuiCol_Text, It->read ? ColonyHud::TextMain() : ColonyHud::Ember());
		if (ImGui::Selectable(TCHAR_TO_UTF8(*QpCapital(Log->label())), bThis))
		{
			OpenLog(bThis ? std::string() : It->name);
		}
		ImGui::PopStyleColor();
		if (bThis)
		{
			ImGui::Indent(14.0f * Scale);
			const std::string Date = Log->text("date");
			QpTextColored(QpGrey, UTF8_TO_TCHAR((Log->text("from") + (Date.empty() ? std::string() : ". " + Date)).c_str()));
			QpTextWrapped(ColonyHud::TextMain(), UTF8_TO_TCHAR(Log->text("text").c_str()));
			ImGui::Unindent(14.0f * Scale);
		}
		ImGui::PopID();
		++Stats.LogRows;
	}
}

void UQuestPanelSubsystem::DrawMarker(const USimSubsystem& Bridge, const colony::QuestView& Chapter, float Scale)
{
	if (QpOnThisMap(Bridge, Chapter))
	{
		DrawPlaceMarker(Bridge, Chapter.siteName, Chapter.siteX, Chapter.siteY, Chapter.siteRadius, Scale);
	}
}

void UQuestPanelSubsystem::DrawPlaceMarker(const USimSubsystem& Bridge, const std::string& Name, float X, float Y, float Radius, float Scale)
{
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || !PC->PlayerCameraManager)
	{
		return;
	}
	const FVector Place = Bridge.SimToWorld(X, Y, 0) + FVector(0.0, 0.0, 700.0);
	const double Far = FVector::Dist2D(PC->PlayerCameraManager->GetCameraLocation(), Place) / 100.0;
	FVector2D Screen;
	if (Far < Radius + 4.0 || !PC->ProjectWorldLocationToScreen(Place, Screen, true))
	{
		return;  // there already, or behind you
	}
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	const FString Text = FString::Printf(TEXT("%s  %.0f m"), *QpCapital(Name), Far - Radius);
	const FTCHARToUTF8 Utf8(*Text);
	const ImVec2 Size = ImGui::CalcTextSize(Utf8.Get(), Utf8.Get() + Utf8.Length());
	const float Pad = 5.0f * Scale;
	const ImVec2 Tip(Viewport->Pos.x + static_cast<float>(Screen.X), Viewport->Pos.y + static_cast<float>(Screen.Y));
	const ImVec2 Corner(Tip.x - Size.x * 0.5f, Tip.y - Size.y - 16.0f * Scale);
	ImDrawList* Draw = ImGui::GetBackgroundDrawList();
	const ImU32 Jade = ImGui::GetColorU32(ColonyHud::Accent());
	Draw->AddRectFilled(ImVec2(Corner.x - Pad, Corner.y - Pad * 0.6f), ImVec2(Corner.x + Size.x + Pad, Corner.y + Size.y + Pad * 0.6f), IM_COL32(10, 12, 14, 150), 4.0f * Scale);
	Draw->AddText(Corner, Jade, Utf8.Get(), Utf8.Get() + Utf8.Length());
	Draw->AddQuadFilled(ImVec2(Tip.x, Tip.y - 9.0f * Scale), ImVec2(Tip.x + 6.0f * Scale, Tip.y - 3.0f * Scale), ImVec2(Tip.x, Tip.y + 3.0f * Scale),
		ImVec2(Tip.x - 6.0f * Scale, Tip.y - 3.0f * Scale), Jade);
	++Stats.MarkerFrames;
}

void UQuestPanelSubsystem::PickAnswer(int32 By)
{
	const colony::QuestView* Chapter = AskedQuest != 0 ? FindQuest(AskedQuest) : nullptr;
	const int32 Count = Chapter ? static_cast<int32>(Chapter->options.size()) : 0;
	if (Count > 0)
	{
		AskedPick = ((AskedPick + By) % Count + Count) % Count;
	}
}

bool UQuestPanelSubsystem::GiveAnswer(FString& OutWhyNot)
{
	const colony::QuestView* Chapter = AskedQuest != 0 ? FindQuest(AskedQuest) : nullptr;
	if (!Chapter || AskedPick < 0 || AskedPick >= static_cast<int32>(Chapter->options.size()))
	{
		return false;
	}
	const colony::QuestView::Option Option = Chapter->options[AskedPick];  // a copy: the answer can replace the snapshot
	OutWhyNot = UTF8_TO_TCHAR(Option.whyNot.c_str());
	return Choose(AskedQuest, Option.id);
}

void UQuestPanelSubsystem::DrawAsked(const colony::QuestView* Chapter, float Scale)
{
	if (!Chapter || Chapter->options.empty() || !Chapter->asksHere)
	{
		AskedQuest = 0;
		return;
	}
	if (AskedQuest != Chapter->id || AskedText != Chapter->now)
	{
		AskedQuest = Chapter->id;
		AskedText = Chapter->now;
		AskedPick = 0;
	}
	AskedPick = FMath::Clamp(AskedPick, 0, static_cast<int32>(Chapter->options.size()) - 1);
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		// The wheel does it too: AProtagonistPawn hands it over while somebody asks.
		PickAnswer((PC->WasInputKeyJustPressed(EKeys::Down) ? 1 : 0) - (PC->WasInputKeyJustPressed(EKeys::Up) ? 1 : 0));
	}
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	const float Width = FMath::Min(620.0f * Scale, Viewport->Size.x * 0.9f);
	// Low in the middle: under the face of whoever asks, above the bar and the hand prompt.
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x * 0.5f, Viewport->Pos.y + Viewport->Size.y * 0.76f), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
	ImGui::SetNextWindowSizeConstraints(ImVec2(Width, 0.0f), ImVec2(Width, Viewport->Size.y * 0.5f));
	ImGui::SetNextWindowBgAlpha(0.82f);
	if (ImGui::Begin("##StoryAsked", nullptr, QpFlags() | ImGuiWindowFlags_NoInputs))
	{
		QpTextWrapped(ColonyHud::Ember(), UTF8_TO_TCHAR(Chapter->now.c_str()));
		ImGui::Dummy(ImVec2(1.0f, 3.0f * Scale));
		int32 Row = 0;
		for (const colony::QuestView::Option& Option : Chapter->options)
		{
			const bool bPicked = Row == AskedPick;
			const bool bCan = Option.whyNot.empty();
			QpTextWrapped(!bCan ? QpGrey : bPicked ? ColonyHud::Accent() : ColonyHud::TextMain(),
				FString::Printf(TEXT("%s %s"), bPicked ? TEXT(">") : TEXT("  "), UTF8_TO_TCHAR(Option.label.c_str())));
			ImGui::Indent(20.0f * Scale);
			if (bPicked && !Option.does.empty())
			{
				QpTextWrapped(QpGrey, UTF8_TO_TCHAR(Option.does.c_str()));
			}
			if (!bCan)
			{
				QpTextWrapped(ColonyHud::Bad(), UTF8_TO_TCHAR(Option.whyNot.c_str()));
			}
			ImGui::Unindent(20.0f * Scale);
			++Row;
		}
		ImGui::Dummy(ImVec2(1.0f, 3.0f * Scale));
		QpTextColored(QpGrey, FString::Printf(TEXT("Wheel or up and down: pick   %s: answer"), *Rim3DKeys::GetKeyLabel(ERim3DAction::Interact)));
		++Stats.AskedFrames;
	}
	ImGui::End();
}

void UQuestPanelSubsystem::DrawWalking(USimSubsystem& Bridge, float DeltaTime)
{
	// Put up again by DrawAsked if somebody still asks: nothing else may take the keys for an answer.
	const uint32 WasAsked = AskedQuest;
	AskedQuest = 0;
	UWorld* World = GetWorld();
	const UProtagonistSubsystem* Protagonist = World->GetSubsystem<UProtagonistSubsystem>();
	const UColonyHudSubsystem* Hud = World->GetSubsystem<UColonyHudSubsystem>();
	const UCrashIntroSubsystem* Film = World->GetSubsystem<UCrashIntroSubsystem>();
	if (!Protagonist || !Protagonist->IsDirectMode() || Protagonist->IsDeathScreenUp() || Protagonist->IsAsleep() || Protagonist->IsBuildUiOpen() ||
		(Hud && Hud->IsGameMenuOpen()) || (Film && Film->IsPlaying()) || UFilmSubsystem::IsFilming(World))
	{
		return;
	}
	const colony::QuestView* Chapter = GetChapter();
	const colony::Def* Page = PageLeft > 0.0f ? Bridge.GetSim()->defs().find("StoryLogs", PageName) : nullptr;
	PageLeft = FMath::Max(0.0f, PageLeft - DeltaTime);
	const std::vector<colony::QuestView>& Quests = Bridge.GetCurrentSnapshot().quests;
	const bool bAny = std::any_of(Quests.begin(), Quests.end(), [](const colony::QuestView& Quest) { return Quest.state == QuestActive || (Quest.state == QuestOffered && Quest.siteHome); });
	if (!Page && !bAny)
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
	const float Scale = FMath::Clamp(Viewport->Size.y / 1080.0f, 1.0f, 2.0f);
	ColonyHud::ApplyFrameStyle(Scale);
	const ImGuiWindowFlags Flags = QpFlags() | ImGuiWindowFlags_NoInputs;
	if (bAny)
	{
		if (Chapter)
		{
			DrawMarker(Bridge, *Chapter, Scale);
		}
		for (const colony::QuestView& Quest : Quests)
		{
			// A place somebody came upon, like the insects' hole; a traveller waiting for an answer, or the raptor they are after.
			const bool bCurrent = Quest.state == QuestActive || Quest.state == QuestOffered;
			if (bCurrent && Quest.siteHome && !Quest.siteName.empty() && (!Quest.story || Quest.chapter == 0))
			{
				DrawMarker(Bridge, Quest, Scale);
			}
		}
		for (const colony::KnownPlaceView& Place : Bridge.GetCurrentSnapshot().knownPlaces)
		{
			if (Place.quest != 0 && Place.placed && !Place.home && Place.tile == Bridge.GetViewedTile())
			{
				DrawPlaceMarker(Bridge, Place.name, Place.x, Place.y, Place.radius, Scale);
			}
		}
	}
	AskedQuest = WasAsked;
	DrawAsked(Chapter, Scale);
	if (!Page)  // the page she holds up takes the right side while it is there
	{
		DrawList(Bridge, true);
	}
	if (Page)
	{
		// The page she is holding: right of the middle, clear of the body and the crosshair.
		ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x - 24.0f * Scale, Viewport->Pos.y + Viewport->Size.y * 0.45f), ImGuiCond_Always, ImVec2(1.0f, 0.5f));
		ImGui::SetNextWindowSizeConstraints(ImVec2(430.0f * Scale, 0.0f), ImVec2(430.0f * Scale, Viewport->Size.y * 0.7f));
		ImGui::SetNextWindowBgAlpha(0.85f * FMath::Clamp(PageLeft / 1.5f, 0.0f, 1.0f));
		if (ImGui::Begin("##StoryPage", nullptr, Flags))
		{
			const std::string Date = Page->text("date");
			QpTextColored(ColonyHud::Accent(), QpCapital(Page->label()));
			QpTextWrapped(QpGrey, UTF8_TO_TCHAR((Page->text("from") + (Date.empty() ? std::string() : ". " + Date)).c_str()));
			QpTextWrapped(ColonyHud::TextMain(), UTF8_TO_TCHAR(Page->text("text").c_str()));
			QpTextWrapped(QpGrey, TEXT("It is in your log book too: overseer view, Quests."));
			++Stats.PageFrames;
		}
		ImGui::End();
	}
}
