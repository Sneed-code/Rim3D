#include "PanelsSubsystem.h"

#include "FrameCost.h"
#include "GameClock.h"

#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "Misc/ConfigCacheIni.h"
#include "HAL/IConsoleManager.h"

#include <imgui.h>

#include "ColonyHudStyle.h"
#include "HudLayout.h"
#include "JobTitleText.h"
#include "LovinHearts.h"

#include "ColonyHudSubsystem.h"
#include "Engine/Engine.h"
#include "OverseerSubsystem.h"
#include "ProtagonistPawn.h"
#include "SimSubsystem.h"

#include "ColonySim/Bills.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Departments.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Errands.h"
#include "ColonySim/Health.h"
#include "ColonySim/JobType.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Mood.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Quests.h"
#include "ColonySim/Sim.h"
#include "ColonySim/StarPorts.h"
#include "ColonySim/Temperature.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace
{
	constexpr int32 MaxLogLines = 300;

	TAutoConsoleVariable<int32> GPanelsShowUi(
		TEXT("Panels.UI"), 1, TEXT("1 shows the colony panels (work and schedule tabs, colonist and bill panels, message log), 0 hides them."), ECVF_Default);

	FAutoConsoleCommandWithWorldAndArgs GPanelsTabCommand(
		TEXT("Panels.Tab"), TEXT("Panels.Tab 0|1|2 opens no tab, the Work tab or the Schedule tab."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (UPanelsSubsystem* Panels = World ? World->GetSubsystem<UPanelsSubsystem>() : nullptr)
			{
				const int32 Index = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 0;
				Panels->SetTab(Index == 1 ? EColonyTab::Work : (Index == 2 ? EColonyTab::Schedule : EColonyTab::None));
			}
		}));

	void PText(const FString& Text)
	{
		ColonyHud::Text(Text);  // wraps in a box of held width
	}

	void PText(const std::string& Text)
	{
		ColonyHud::Text(FString(UTF8_TO_TCHAR(Text.c_str())));
	}

	void PTextColored(const ImVec4& Color, const FString& Text)
	{
		ImGui::PushStyleColor(ImGuiCol_Text, Color);
		PText(Text);
		ImGui::PopStyleColor();
	}

	FString PCapital(const std::string& Text)
	{
		FString Out = UTF8_TO_TCHAR(Text.c_str());
		if (Out.Len() > 0)
		{
			Out[0] = FChar::ToUpper(Out[0]);
		}
		return Out;
	}

	/** A code name in plain words: "WearApparel" -> "Wear apparel", "HaulToStockpile" -> "Haul to stockpile". */
	FString PWords(const char* Name)
	{
		const FString In = UTF8_TO_TCHAR(Name ? Name : "");
		FString Out;
		for (int32 Index = 0; Index < In.Len(); ++Index)
		{
			const TCHAR Letter = In[Index];
			if (Index > 0 && FChar::IsUpper(Letter) && !FChar::IsUpper(In[Index - 1]))
			{
				Out += TEXT(' ');
				Out += FChar::ToLower(Letter);
			}
			else
			{
				Out += Letter;
			}
		}
		return Out;
	}

	int32 PId(colony::Entity Id)
	{
		return static_cast<int32>(entt::to_integral(Id));
	}

	ImVec4 MoodColor(int32 Band)
	{
		switch (Band)
		{
			case 0: return ImVec4(0.55f, 0.85f, 0.55f, 1.0f);
			case 1: return ImVec4(0.95f, 0.85f, 0.35f, 1.0f);
			case 2: return ImVec4(0.95f, 0.60f, 0.25f, 1.0f);
			default: return ImVec4(0.95f, 0.35f, 0.30f, 1.0f);
		}
	}

	ImVec4 SeverityColor(uint8 Severity)
	{
		switch (Severity)
		{
			case 1: return ImVec4(0.95f, 0.65f, 0.30f, 1.0f);
			case 2: return ImVec4(0.95f, 0.35f, 0.30f, 1.0f);
			case 3: return ImVec4(0.55f, 0.85f, 0.55f, 1.0f);
			default: return ImVec4(0.85f, 0.85f, 0.85f, 1.0f);
		}
	}

	FString TimeText(int64 Seconds)
	{
		return FString::Printf(TEXT("Day %lld %02d:%02d"), static_cast<long long>(Seconds / colony::kSecondsPerDay + 1),
			static_cast<int32>((Seconds % colony::kSecondsPerDay) / colony::kSecondsPerHour),
			static_cast<int32>((Seconds % colony::kSecondsPerHour) / colony::kSecondsPerMinute));
	}

	const char* ScheduleLetter(colony::ScheduleKind Kind)
	{
		switch (Kind)
		{
			case colony::ScheduleKind::Anything: return "A";
			case colony::ScheduleKind::Work: return "W";
			case colony::ScheduleKind::Joy: return "J";
			default: return "S";
		}
	}

	ImVec4 ScheduleColor(colony::ScheduleKind Kind)
	{
		switch (Kind)
		{
			case colony::ScheduleKind::Anything: return ImVec4(0.38f, 0.38f, 0.40f, 1.0f);
			case colony::ScheduleKind::Work: return ImVec4(0.25f, 0.55f, 0.30f, 1.0f);
			case colony::ScheduleKind::Joy: return ImVec4(0.75f, 0.62f, 0.15f, 1.0f);
			default: return ImVec4(0.22f, 0.35f, 0.70f, 1.0f);
		}
	}

	const char* ScheduleWord(colony::ScheduleKind Kind)
	{
		switch (Kind)
		{
			case colony::ScheduleKind::Anything: return "Anything";
			case colony::ScheduleKind::Work: return "Work";
			case colony::ScheduleKind::Joy: return "Joy";
			default: return "Sleep";
		}
	}

	const char* BillModeWord(colony::BillMode Mode)
	{
		switch (Mode)
		{
			case colony::BillMode::Count: return "Do X times";
			case colony::BillMode::UntilHave: return "Do until you have X";
			default: return "Do forever";
		}
	}
}

// ---- Setup -------------------------------------------------------------------------------------

bool UPanelsSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UPanelsSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPanelsSubsystem, STATGROUP_Tickables);
}

void UPanelsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USimSubsystem* Bridge = Collection.InitializeDependency<USimSubsystem>())
	{
		EventHandle = Bridge->OnSimEvent.AddUObject(this, &UPanelsSubsystem::OnSimEvent);
		EventSource = Bridge;
	}
}

void UPanelsSubsystem::Deinitialize()
{
	if (USimSubsystem* Bridge = EventSource.Get())
	{
		Bridge->OnSimEvent.Remove(EventHandle);
	}
	Super::Deinitialize();
}

USimSubsystem* UPanelsSubsystem::GetBridge() const
{
	UWorld* World = GetWorld();
	return World ? World->GetSubsystem<USimSubsystem>() : nullptr;
}

bool UPanelsSubsystem::IsOverseerActive() const
{
	UWorld* World = GetWorld();
	const UOverseerSubsystem* Overseer = World ? World->GetSubsystem<UOverseerSubsystem>() : nullptr;
	return Overseer && Overseer->IsOverseerActive();
}

void UPanelsSubsystem::ResetForNewSim()
{
	Log.Reset();
	PawnLog.Reset();
	ShotBy.Reset();
	ShotGun.Reset();
	LastInspected = colony::kNoEntity;
	PopupLine = -1;
	Stats.CommandsSent = 0;
	NewBillBuilding = colony::kNoEntity;
	NewRecipe = 0;
	ThermoBuilding = colony::kNoEntity;
}

void UPanelsSubsystem::Submit(colony::Command Command)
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

FString UPanelsSubsystem::NameOf(colony::Entity Pawn) const
{
	const USimSubsystem* Bridge = GetBridge();
	const colony::Colonist* Colonist = Bridge && Bridge->GetSim() ? Bridge->GetSim()->colonistOf(Pawn) : nullptr;
	if (!Colonist)
	{
		return TEXT("Someone");
	}
	return UTF8_TO_TCHAR((Colonist->nickName.empty() ? Colonist->firstName : Colonist->nickName).c_str());
}

void UPanelsSubsystem::GetColonists(TArray<colony::Entity>& Out, bool bWithDead) const
{
	Out.Reset();
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim())
	{
		return;
	}
	for (const colony::ThingView& View : Bridge->GetCurrentSnapshot().things)
	{
		if (View.category == colony::ThingCategory::Pawn && View.faction == 1 && (bWithDead || !View.dead) && Bridge->GetSim()->colonistOf(View.id))
		{
			Out.Add(View.id);
		}
	}
}

// ---- The message log ---------------------------------------------------------------------------

void UPanelsSubsystem::AddLog(const FString& Text, uint8 Severity, colony::Entity Subject)
{
	AddAlert(Severity == 2 ? TEXT("Danger") : Severity == 1 ? TEXT("Trouble") : Severity == 3 ? TEXT("Good news") : TEXT("Notice"), TEXT("Other"), Text, Severity, Subject);
}

void UPanelsSubsystem::AddAlert(const FString& Title, const FString& Kind, const FString& Text, uint8 Severity, colony::Entity Subject, bool bAlert)
{
	const USimSubsystem* Bridge = GetBridge();
	const double Now = GameClock::Seconds();
	// The same alert again within a few seconds (a refused order clicked twice, a run of hurts) is counted on the last one.
	if (!Log.IsEmpty())
	{
		FColonyLogLine& Last = Log.Last();
		if (Last.Kind == Kind && Last.Text == Text && Last.Subject == Subject && Now - Last.RealSeconds < 5.0)
		{
			++Last.Repeats;
			Last.RealSeconds = Now;
			Last.bRead = Last.bDismissed = false;
			return;
		}
	}
	FColonyLogLine Line;
	Line.GameSeconds = Bridge ? Bridge->GetGameSeconds() : 0;
	Line.Text = Text;
	Line.Title = Title;
	Line.Kind = Kind;
	Line.Severity = Severity;
	Line.Subject = Subject;
	Line.RealSeconds = Now;
	Line.bAlert = bAlert;
	Log.Add(MoveTemp(Line));
	if (Log.Num() > MaxLogLines)
	{
		const int32 Cut = Log.Num() - MaxLogLines;
		Log.RemoveAt(0, Cut);
		PopupLine = PopupLine >= Cut ? PopupLine - Cut : -1;
	}
}

double UPanelsSubsystem::AlertSeconds(uint8 Severity)
{
	// sneed 2026-11-24: "the fade time depends on importance but ... lets do 1 min for now". One place to tune it later.
	switch (Severity)
	{
		case 2: return 60.0;  // danger
		case 1: return 60.0;  // trouble
		case 3: return 60.0;  // good news
		default: return 60.0;
	}
}

void UPanelsSubsystem::GetLiveAlerts(TArray<int32>& Out) const
{
	Out.Reset();
	const double Now = GameClock::Seconds();
	for (int32 Index = Log.Num() - 1; Index >= 0; --Index)
	{
		const FColonyLogLine& Line = Log[Index];
		if (!Line.bAlert || Line.bRead || Line.bDismissed || ExcludedKinds.Contains(Line.Kind) || Now - Line.RealSeconds > AlertSeconds(Line.Severity))
		{
			continue;
		}
		Out.Add(Index);
	}
}

void UPanelsSubsystem::OpenAlert(int32 LogIndex)
{
	if (!Log.IsValidIndex(LogIndex))
	{
		return;
	}
	Log[LogIndex].bRead = true;
	PopupLine = LogIndex;
}

void UPanelsSubsystem::DismissAlert(int32 LogIndex, bool bForGood)
{
	if (!Log.IsValidIndex(LogIndex))
	{
		return;
	}
	Log[LogIndex].bDismissed = true;
	if (bForGood)
	{
		SetAlertKindOff(Log[LogIndex].Kind, true);
	}
}

void UPanelsSubsystem::SetAlertKindOff(const FString& Kind, bool bOff)
{
	LoadAlertPrefs();
	if (bOff)
	{
		ExcludedKinds.AddUnique(Kind);
	}
	else
	{
		ExcludedKinds.Remove(Kind);
	}
	SaveAlertPrefs();
}

void UPanelsSubsystem::LoadAlertPrefs()
{
	if (bAlertPrefsLoaded || !GConfig)
	{
		return;
	}
	bAlertPrefsLoaded = true;
	GConfig->GetArray(TEXT("Rim3D.Alerts"), TEXT("Off"), ExcludedKinds, GGameUserSettingsIni);
}

void UPanelsSubsystem::SaveAlertPrefs() const
{
	if (!GConfig)
	{
		return;
	}
	GConfig->SetArray(TEXT("Rim3D.Alerts"), TEXT("Off"), ExcludedKinds, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void UPanelsSubsystem::OnSimEvent(const colony::Event& Event)
{
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim())
	{
		return;
	}
	const colony::Sim& Sim = *Bridge->GetSim();
	const bool bColonist = Sim.colonistOf(Event.thing) != nullptr;
	PawnLogEvent(Sim, Event);
	switch (Event.type)
	{
		case colony::EventType::CommandFailed:
			if (USimSubsystem::IsQuietFailure(Event.message))
			{
				break;
			}
			AddAlert(TEXT("Order refused"), TEXT("Refused"), FString::Printf(TEXT("Refused: %s"), UTF8_TO_TCHAR(Event.message.c_str())), 1);
			break;
		case colony::EventType::PawnDied:
			if (bColonist)
			{
				AddAlert(FString::Printf(TEXT("%s died"), *NameOf(Event.thing)), TEXT("ColonistDied"), FString::Printf(TEXT("%s died (%s)."), *NameOf(Event.thing), UTF8_TO_TCHAR(Event.message.c_str())), 2, Event.thing);
			}
			break;
		case colony::EventType::PawnDowned:
			if (bColonist)
			{
				AddAlert(FString::Printf(TEXT("%s down"), *NameOf(Event.thing)), TEXT("ColonistDown"), FString::Printf(TEXT("%s is down."), *NameOf(Event.thing)), 2, Event.thing);
			}
			break;
		case colony::EventType::PawnGotUp:
			if (bColonist)
			{
				AddAlert(FString::Printf(TEXT("%s up again"), *NameOf(Event.thing)), TEXT("ColonistUp"), FString::Printf(TEXT("%s got back up."), *NameOf(Event.thing)), 3, Event.thing);
			}
			break;
		case colony::EventType::PawnInjured:
			if (bColonist && Event.def.valid())
			{
				AddAlert(FString::Printf(TEXT("%s hurt"), *NameOf(Event.thing)), TEXT("ColonistHurt"), FString::Printf(TEXT("%s was hurt: %s."), *NameOf(Event.thing), UTF8_TO_TCHAR(Sim.defs().get(Event.def).label().c_str())), 1, Event.thing);
			}
			break;
		case colony::EventType::PawnPartLost:
			if (bColonist)
			{
				AddAlert(TEXT("Body part lost"), TEXT("PartLost"), FString::Printf(TEXT("%s lost a body part."), *NameOf(Event.thing)), 2, Event.thing);
			}
			break;
		case colony::EventType::PawnMoodBand:
			if (bColonist)
			{
				const bool bStable = Event.message == "stable";
				AddAlert(bStable ? FString::Printf(TEXT("%s calmer"), *NameOf(Event.thing)) : FString(TEXT("Break risk")), bStable ? TEXT("Calmed") : TEXT("BreakRisk"),
					bStable ? FString::Printf(TEXT("%s has calmed down."), *NameOf(Event.thing))
							: FString::Printf(TEXT("%s is close to a %s mental break (mood %.0f)."), *NameOf(Event.thing), UTF8_TO_TCHAR(Event.message.c_str()), Event.amount),
					bStable ? 3 : (Event.message == "minor" ? 1 : 2), Event.thing);
			}
			break;
		case colony::EventType::RecipeDone:
		{
			const FString What = Event.def.valid() ? UTF8_TO_TCHAR(Sim.defs().get(Event.def).label().c_str()) : TEXT("a bill");
			// Each finished craft goes in the log only; a whole bill finished is an alert.
			AddAlert(TEXT("Bill done"), TEXT("BillDone"), FString::Printf(TEXT("%s finished: %s%s."), *NameOf(Event.thing), *What, Event.message.empty() ? TEXT("") : TEXT(" (bill done)")), 3,
				Event.thing, !Event.message.empty());
			break;
		}
		case colony::EventType::FacilityNote:
			// A burial, a finished pod cycle, a new machine, a speech (docs/design/facilities.md).
			AddAlert(TEXT("Buildings"), TEXT("FacilityNote"), UTF8_TO_TCHAR(Event.message.c_str()), 3, Event.thing);
			break;
		case colony::EventType::GearRepaired:
		case colony::EventType::WeaponUpgraded:
		{
			// The Workshop page's orders (docs/design/workshop-screen.md); `target` is the piece.
			const colony::Thing* Piece = Sim.things().exists(Event.target) ? Sim.things().registry().try_get<colony::Thing>(Event.target) : nullptr;
			if (!bColonist || !Piece)
			{
				break;
			}
			const FString Gear = PCapital(Sim.defs().get(Piece->def).label());
			if (Event.type == colony::EventType::GearRepaired)
			{
				AddAlert(TEXT("Gear repaired"), TEXT("GearRepaired"), FString::Printf(TEXT("%s mended: %s."), *NameOf(Event.thing), *Gear), 3, Event.target);
			}
			else
			{
				AddAlert(TEXT("Gun upgraded"), TEXT("GunUpgraded"), FString::Printf(TEXT("%s: %s fitted by %s."), *Gear,
					UTF8_TO_TCHAR(Sim.defs().get(Event.def).label().c_str()), *NameOf(Event.thing)), 3, Event.target);
			}
			break;
		}
		case colony::EventType::QuestChoice:
			AddAlert(TEXT("A choice waits"), TEXT("QuestChoice"), FString::Printf(TEXT("%s: open Quests to answer."), *PCapital(Event.message)), 0);
			break;
		case colony::EventType::TravelPointFound:
			AddAlert(TEXT("Fast travel"), TEXT("TravelPointFound"), FString::Printf(TEXT("%s: you can fast travel here from the world map now."), *PCapital(Event.message)), 3);
			break;
		case colony::EventType::MountCall:
			// The rest of it is only on the screen (UMountCallSubsystem): that one is lost, and how long until another comes, is kept.
			if (Event.part == 5)
			{
				AddAlert(TEXT("Your mount is lost"), TEXT("MountLost"), PCapital(Event.message) + TEXT("."), 1);
			}
			break;
		case colony::EventType::SiteClaimed:
		{
			// Its words are with the rest of the quests' (QuestTexts); the event's message is the place's key.
			const colony::Def* Texts = Sim.defs().find("QuestTexts", "QuestTexts");
			FString Told = Texts && Texts->count("claim.done") > 0 ? FString(UTF8_TO_TCHAR(Texts->textAt("claim.done", 0).c_str())) : FString(TEXT("{place} is yours."));
			const std::string Place = Bridge->GetColonySim() ? Bridge->GetColonySim()->errands().placeName(Event.message) : std::string();
			Told.ReplaceInline(TEXT("{place}"), Place.empty() ? TEXT("The place") : *PCapital(Place));
			AddAlert(TEXT("Place claimed"), TEXT("SiteClaimed"), Told, 3);
			break;
		}
		case colony::EventType::QuestOffered:
		case colony::EventType::QuestAccepted:
		case colony::EventType::QuestDeclined:
		case colony::EventType::QuestExpired:
		case colony::EventType::QuestCompleted:
		case colony::EventType::QuestFailed:
		{
			// Quests (docs/design/quests.md); the quest window is UQuestPanelSubsystem.
			FString What = PCapital(Event.def.valid() ? Sim.defs().get(Event.def).label() : Event.message);
			if (const colony::Sim* Colony = Bridge->GetColonySim())
			{
				// A quest drawn by rules has a title of its own.
				if (const colony::Quest* Quest = Colony->quests().find(static_cast<uint32>(Event.count)))
				{
					What = PCapital(Colony->quests().titleOf(*Quest));
				}
			}
			// The reason, unless it is only the title again (a quest drawn by rules tells how it ended in a letter).
			const FString Reason = UTF8_TO_TCHAR(Event.message.c_str());
			const FString Why = PCapital(Event.message) == What ? FString() : FString::Printf(TEXT(" (%s)"), *Reason);
			if (Event.type == colony::EventType::QuestAccepted && Event.def.valid() && Sim.defs().get(Event.def).flag("story"))
			{
				break;  // the story's chapters begin by themselves: their letter says so
			}
			if (Event.def.valid() && Sim.defs().get(Event.def).text("questType") == "Newcomer")
			{
				// Somebody who asks to live here is no quest to the player; what comes of it stands in a letter (docs/design/newcomers.md).
				if (Event.type == colony::EventType::QuestOffered)
				{
					AddAlert(TEXT("Wants to join"), TEXT("QuestOffered"), FString::Printf(TEXT("Wants to join: %s. Open Quests to answer."), *What), 0);
				}
				else if (Event.type == colony::EventType::QuestExpired)
				{
					AddAlert(TEXT("Gone again"), TEXT("QuestLapsed"), FString::Printf(TEXT("Gone again: %s."), *What), 1);
				}
				break;
			}
			switch (Event.type)
			{
				case colony::EventType::QuestOffered: AddAlert(TEXT("Quest offered"), TEXT("QuestOffered"), FString::Printf(TEXT("Quest offered: %s. Open Quests to answer."), *What), 0); break;
				case colony::EventType::QuestAccepted: AddAlert(TEXT("Quest accepted"), TEXT("QuestAccepted"), FString::Printf(TEXT("Quest accepted: %s."), *What), 0); break;
				case colony::EventType::QuestDeclined: AddAlert(TEXT("Quest declined"), TEXT("QuestDeclined"), FString::Printf(TEXT("Quest declined: %s."), *What), 0); break;
				case colony::EventType::QuestExpired: AddAlert(TEXT("Quest lapsed"), TEXT("QuestLapsed"), FString::Printf(TEXT("Quest lapsed: %s."), *What), 1); break;
				case colony::EventType::QuestCompleted: AddAlert(TEXT("Quest done"), TEXT("QuestDone"), FString::Printf(TEXT("Quest done: %s%s."), *What, *Why), 3); break;
				default: AddAlert(TEXT("Quest failed"), TEXT("QuestFailed"), FString::Printf(TEXT("Quest failed: %s%s."), *What, *Why), 2); break;
			}
			break;
		}
		// The main story (docs/design/story.md); its steps and log book are in the quest window.
		case colony::EventType::StoryStepDone:
			AddAlert(TEXT("Step done"), TEXT("StoryStep"), FString::Printf(TEXT("Done: %s."), *PCapital(Event.message)), 3);
			break;
		case colony::EventType::StoryLogFound:
			if (Event.def.valid() && Sim.defs().get(Event.def).text("kind") == "log")
			{
				AddAlert(TEXT("Something written"), TEXT("StoryLog"), FString::Printf(TEXT("Found: %s. It is in the log book (Quests)."), *PCapital(Event.message)), 0);
			}
			break;
		// The spaceship ending (docs/design/ship.md); the ship window is UShipPanelSubsystem.
		case colony::EventType::ShipReactorStarted:
			AddAlert(TEXT("Reactor starting"), TEXT("ShipReactor"), FString::Printf(TEXT("The ship reactor is starting. It needs %.0f days, and raiders will come for it."), Event.amount), 1, Event.thing);
			break;
		case colony::EventType::ShipWave:
			AddAlert(TEXT("Raid on reactor"), TEXT("ShipWave"), FString::Printf(TEXT("Raiders are coming for the ship reactor (wave %.0f)."), Event.amount), 2, Event.thing);
			break;
		case colony::EventType::ShipReactorReady:
			AddAlert(TEXT("Ship ready"), TEXT("ShipReady"), TEXT("The ship reactor is active. Open Ship to launch."), 3, Event.thing);
			break;
		case colony::EventType::ShipReactorLost:
			AddAlert(TEXT("Reactor lost"), TEXT("ShipLost"), TEXT("The ship reactor is lost. It must be started again."), 2);
			break;
		case colony::EventType::StarshipSectionDone:
			AddAlert(TEXT("Starship"), TEXT("StarshipSection"), FString::Printf(TEXT("The starship's %s: done. Raiders will have seen it."), UTF8_TO_TCHAR(Event.message.c_str())), 2);
			break;
		case colony::EventType::StarshipChanged:
			OnStarshipChanged(Event);
			break;
		case colony::EventType::ShipLaunched:
			AddAlert(TEXT("Ship launched"), TEXT("ShipLaunched"), FString::Printf(TEXT("The ship has launched with %.0f aboard."), Event.amount), 3);
			break;
		default:
			break;
	}
}

/** What the colony's starship tells (docs/design/starship.md). */
void UPanelsSubsystem::OnStarshipChanged(const colony::Event& Event)
{
	const struct
	{
		const char* What;
		const TCHAR* Title;
		const TCHAR* Text;
		int32 Kind;
	} Rows[] = {
		{"laid down", TEXT("Starship"), TEXT("The keel of a starship lies in the dock."), 1},
		{"finished", TEXT("Starship built"), TEXT("The starship is whole. Open Ship and start its reactor."), 3},
		{"reactor started", TEXT("Reactor starting"), TEXT("The starship's reactor is warming up. Raiders will come until it is done."), 1},
		{"wave", TEXT("Raid on the starship"), TEXT("Raiders are coming for the starship."), 2},
		{"last siege", TEXT("Last siege"), TEXT("The reactor is nearly up. Everyone who wants this ship is coming for it now."), 2},
		{"ready", TEXT("Starship ready"), TEXT("The starship can fly. Get in at the ramp."), 3},
		{"out of fuel", TEXT("Out of fuel"), TEXT("The starship's tanks are dry. It is coming down."), 2},
		{"limping down", TEXT("Starship badly hit"), TEXT("The starship's hull is failing. It is coming down."), 2},
		{"gun shot off", TEXT("Gun lost"), TEXT("A gun has been shot off the starship. It can be mended at the dock crane."), 2},
		{"engine shot off", TEXT("Engine lost"), TEXT("An engine has been shot off the starship. It can't hold itself up without it. The dock crane mends it, or its crew by itself in time."), 2},
		{"mast shot off", TEXT("Mast lost"), TEXT("A sensor mast has been shot off the starship. With both gone its guns see only half as far."), 2},
		{"part mended", TEXT("Starship mended"), TEXT("A part of the starship is back in its place."), 1},
		{"stores loaded", TEXT("Hold loaded"), TEXT("What lay at the foot of the ramp is in the starship's hold."), 1},
		{"stores unloaded", TEXT("Hold unloaded"), TEXT("The starship's hold is empty. Everything lies at the foot of the ramp."), 1},
		{"in orbit", TEXT("In orbit"), TEXT("The starship is in orbit."), 3},
		{"coming down", TEXT("Starship landing"), TEXT("The starship is coming down from orbit."), 1},
		{"jumped", TEXT("Gone"), TEXT("The starship has left for another star."), 3},
	};
	for (const auto& Row : Rows)
	{
		if (Event.message == Row.What)
		{
			AddAlert(Row.Title, FString::Printf(TEXT("Starship%hs"), Row.What), Row.Text, static_cast<uint8>(Row.Kind));
			return;
		}
	}
}

// ---- What a click does -------------------------------------------------------------------------

bool UPanelsSubsystem::CyclePriority(colony::Entity Pawn, int32 WorkIndex, bool bForward)
{
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim() || !Bridge->GetSim()->things().exists(Pawn))
	{
		return false;
	}
	const colony::Sim& Sim = *Bridge->GetSim();
	const colony::WorkSettings* Settings = Sim.things().registry().try_get<colony::WorkSettings>(Pawn);
	if (!Settings || WorkIndex < 0 || WorkIndex >= static_cast<int32>(Settings->entries.size()))
	{
		return false;
	}
	const colony::WorkPriority& Entry = Settings->entries[WorkIndex];
	if (Entry.disabled)
	{
		return false;
	}
	const int32 Count = colony::JobSystem::kMaxPriority + 1;
	const int32 Next = (static_cast<int32>(Entry.priority) + (bForward ? 1 : Count - 1)) % Count;
	Submit(colony::SetWorkPriorityCommand{Pawn, Sim.defs().get(Entry.workType).defName(), Next});
	return true;
}

bool UPanelsSubsystem::CycleSchedule(colony::Entity Pawn, int32 Hour, bool bForward)
{
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim() || !Bridge->GetSim()->things().exists(Pawn) || Hour < 0 || Hour > 23)
	{
		return false;
	}
	const colony::Schedule* Schedule = Bridge->GetSim()->things().registry().try_get<colony::Schedule>(Pawn);
	if (!Schedule)
	{
		return false;
	}
	const int32 Kinds = 4;
	const int32 Next = (static_cast<int32>(Schedule->hours[Hour]) + (bForward ? 1 : Kinds - 1)) % Kinds;
	Submit(colony::SetScheduleCommand{Pawn, Hour, static_cast<colony::ScheduleKind>(Next)});
	return true;
}

bool UPanelsSubsystem::AddBill(colony::Entity Building, const FString& Recipe, colony::BillMode Mode, int32 Count)
{
	if (Building == colony::kNoEntity || Recipe.IsEmpty())
	{
		return false;
	}
	Submit(colony::AddBillCommand{Building, std::string(TCHAR_TO_UTF8(*Recipe)), Mode, Count});
	return true;
}

void UPanelsSubsystem::MakeInstantly(colony::Entity Building, const std::string& Recipe)
{
	colony::GodModeCommand Command;
	Command.action = colony::GodModeAction::Make;
	Command.building = Building;
	Command.recipe = Recipe;
	Submit(std::move(Command));
}

bool UPanelsSubsystem::RemoveBill(colony::Entity Building, uint32 BillId)
{
	if (Building == colony::kNoEntity || BillId == 0)
	{
		return false;
	}
	Submit(colony::RemoveBillCommand{Building, BillId});
	return true;
}

bool UPanelsSubsystem::ChangeBill(colony::Entity Building, uint32 BillId, colony::BillMode Mode, int32 Count, bool bSuspended)
{
	if (Building == colony::kNoEntity || BillId == 0)
	{
		return false;
	}
	Submit(colony::SetBillCommand{Building, BillId, Mode, Count, bSuspended});
	return true;
}

bool UPanelsSubsystem::SetBillOptions(colony::Entity Building, const colony::BillView& Bill)
{
	const USimSubsystem* Bridge = GetBridge();
	if (Building == colony::kNoEntity || Bill.id == 0 || !Bridge || !Bridge->GetSim())
	{
		return false;
	}
	colony::SetBillOptionsCommand Command;
	Command.building = Building;
	Command.bill = Bill.id;
	Command.skillMin = Bill.skillMin;
	Command.skillMax = Bill.skillMax;
	Command.radius = Bill.radius;
	Command.storeZone = Bill.storeZone;
	Command.countZone = Bill.countZone;
	Command.unpauseAt = Bill.unpauseAt;
	for (const colony::DefId Item : Bill.disallowed)
	{
		Command.disallowed.push_back(Bridge->GetSim()->defs().get(Item).defName());
	}
	Submit(std::move(Command));
	return true;
}

bool UPanelsSubsystem::MoveBill(colony::Entity Building, uint32 BillId, int32 Index)
{
	if (Building == colony::kNoEntity || BillId == 0 || Index < 0)
	{
		return false;
	}
	Submit(colony::MoveBillCommand{Building, BillId, Index});
	return true;
}

bool UPanelsSubsystem::AssignBed(colony::Entity Bed, colony::Entity Pawn)
{
	if (Bed == colony::kNoEntity)
	{
		return false;
	}
	Submit(colony::AssignBedCommand{Bed, Pawn});
	return true;
}

bool UPanelsSubsystem::SetThermostat(colony::Entity Building, float Celsius, bool bClear)
{
	const USimSubsystem* Bridge = GetBridge();
	const colony::ThingView* View = Bridge ? Bridge->GetCurrentSnapshot().find(Building) : nullptr;
	if (!View || !Bridge->GetSim() || !Bridge->GetSim()->defs().get(View->def).flag("heatPusher.adjustable"))
	{
		return false;
	}
	const colony::TemperatureNumbers& Numbers = Bridge->GetSim()->temperature().numbers();
	Submit(colony::SetThermostatCommand{Building, FMath::Clamp(Celsius, Numbers.thermostatMinC, Numbers.thermostatMaxC), bClear});
	return true;
}

// ---- The tick and the panels -------------------------------------------------------------------

void UPanelsSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("panels");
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
	if (!IsOverseerActive() || GPanelsShowUi.GetValueOnGameThread() == 0)
	{
		return;
	}
	IConsoleVariable* ShowUi = IConsoleManager::Get().FindConsoleVariable(TEXT("Overseer.UI"));
	if (ShowUi && ShowUi->GetInt() == 0)
	{
		return;
	}
	DrawPanels(*Bridge);
}

void UPanelsSubsystem::DrawPanels(USimSubsystem& Bridge)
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

	float MenuBottom = Margin;
	DrawMenuAndColonistBar(Bridge, Scale, Margin, MenuBottom);
	TopLeftBottom = MenuBottom;
	TopLeftFrame = GFrameCounter;

	if (Tab == EColonyTab::Work)
	{
		DrawWorkTab(Bridge, Scale);
	}
	else if (Tab == EColonyTab::Schedule)
	{
		DrawScheduleTab(Bridge, Scale);
	}

	// What is selected: a colonist's panel, or a work building's bills.
	const UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>();
	if (Overseer && Overseer->GetSelection().Kind == ESimPickKind::Thing)
	{
		if (const colony::ThingView* View = Bridge.GetCurrentSnapshot().find(Overseer->GetSelection().Thing))
		{
			const float Left = 0.0f;
			const float Top = MenuBottom;  // touching the faces' box (sneed 2026-11-25)
			if (View->category == colony::ThingCategory::Pawn && Bridge.GetSim()->colonistOf(View->id))
			{
				// Bottom left over the bar, RimWorld's way, with its tabs (sneed 2026-12-05, PanelsPawnInspect.cpp).
				TArray<colony::Entity> Picked;
				Overseer->GetSelectedThings(Picked);
				if (Picked.Num() <= 1)
				{
					DrawPawnInspect(Bridge, *View, Scale);
				}
			}
			else if (View->category == colony::ThingCategory::Building && View->stage == colony::ConstructionStage::Built)
			{
				if (Bridge.GetSim()->defs().get(View->def).flag("heatPusher.adjustable"))
				{
					DrawThermostatPanel(Bridge, *View, Left, Top, Scale);
				}
				else
				{
					const colony::ThingView Bench = *View;  // (a click while paused rewrites the snapshot under it)
					DrawBillsPanel(Bridge, Bench, Left, Top, Scale);
				}
			}
		}
	}

	DrawLog(Bridge, Scale, Margin);
	LovinHearts::Draw(GetWorld(), Bridge, Scale);
	++Stats.FramesDrawn;
}

namespace
{
	ImGuiWindowFlags PanelFlags()
	{
		return ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
			ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
	}
}

namespace
{
	// Leaves at most `Room` colonists in `People`, one place less when some are left out (for the button that says how many).
	// Those kept stay in their order, so nobody's face moves about. Returns how many were left out.
	int32 PanelsKeepWhoMatters(const colony::Sim& Sim, const colony::Snapshot& Snapshot, const UOverseerSubsystem* Overseer, int32 Room,
		TArray<colony::Entity>& People)
	{
		if (People.Num() <= Room)
		{
			return 0;
		}
		std::vector<std::pair<int32, int32>> Order;  // how little it matters, place in the list
		for (int32 Index = 0; Index < People.Num(); ++Index)
		{
			const colony::Entity Pawn = People[Index];
			const colony::ThingView* View = Snapshot.find(Pawn);
			const colony::Colonist* Person = Sim.colonistOf(Pawn);
			int32 Rank = 6;
			if (!View || View->inPod || View->dead)
			{
				Rank = 7;
			}
			else if ((Person && Person->protagonist) || (Overseer && Overseer->IsThingSelected(Pawn)))
			{
				Rank = 0;
			}
			else if (View->downed || View->moodBand >= static_cast<int32>(colony::MoodBand::Major))
			{
				Rank = 1;
			}
			else if (View->drafted)
			{
				Rank = 2;
			}
			else if (Sim.lowestPartHealth(Pawn) < 0.6f)
			{
				Rank = 3;
			}
			else if (std::any_of(Sim.departments().departments().begin(), Sim.departments().departments().end(),
				[&](const colony::Department& Department) { return Department.head == Pawn; }))
			{
				Rank = 4;
			}
			Order.emplace_back(Rank, Index);
		}
		std::sort(Order.begin(), Order.end());
		Order.resize(static_cast<size_t>(FMath::Max(1, Room - 1)));
		std::sort(Order.begin(), Order.end(), [](const std::pair<int32, int32>& A, const std::pair<int32, int32>& B) { return A.second < B.second; });
		const int32 Before = People.Num();
		TArray<colony::Entity> Kept;
		for (const std::pair<int32, int32>& One : Order)
		{
			Kept.Add(People[One.second]);
		}
		People = MoveTemp(Kept);
		return Before - People.Num();
	}
}

void UPanelsSubsystem::DrawMenuAndColonistBar(USimSubsystem& Bridge, float Scale, float Margin, float& OutBottom)
{
	// The colonist bar, top left (docs/design/ui-layout.md): a mugshot of each colonist with the name under it, coloured by
	// mood (grey when downed). Click selects, double click centres the camera. The tabs that used to sit here are on the
	// bottom bar now; the pinned resources show under the bar.
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>();
	UColonyHudSubsystem* Hud = GetWorld()->GetSubsystem<UColonyHudSubsystem>();
	// Flush in the top left corner, with the selected colonist's box right under it (sneed 2026-11-25: no gaps).
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x, Viewport->Pos.y), ImGuiCond_Always, ImVec2(0.0f, 0.0f));
	ImGui::SetNextWindowSizeConstraints(ImVec2(0.0f, 0.0f), ImVec2(Viewport->Size.x * 0.55f, FLT_MAX));
	if (ImGui::Begin("##PanelsMenu", nullptr, PanelFlags()))
	{
		TArray<colony::Entity> Colonists;
		GetColonists(Colonists, true);  // the dead stay, in grey (sneed 2026-12-05)
		const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
		// The portraits grow with the text (sneed 2026-11-24: everything 50% bigger).
		const float Face = 56.0f * Scale * FMath::Max(1.0f, ImGui::GetStyle().FontScaleMain / (1.2f * Scale));
		const float Slot = Face + 16.0f * Scale;
		const int32 PerRow = FMath::Max(1, static_cast<int32>((Viewport->Size.x * 0.55f) / (Slot + ImGui::GetStyle().ItemSpacing.x)));
		// Two rows at most: a colony of hundreds would fill the screen. Past that the bar keeps whoever needs the player (their
		// own colonist, the selected, drafted, down, hurt or at breaking point, then the heads of departments), and one button
		// for the rest opens the Colony tab (docs/design/departments.md).
		const int32 Hidden = PanelsKeepWhoMatters(*Bridge.GetSim(), Snapshot, Overseer, PerRow * 2, Colonists);
		int32 Shown = 0;
		for (const colony::Entity Pawn : Colonists)
		{
			const colony::ThingView* View = Snapshot.find(Pawn);
			if (!View || View->inPod)
			{
				continue;  // still in its landing pod: it joins the bar once it has stepped out (crash-landing.md)
			}
			if (Shown % PerRow != 0)
			{
				ImGui::SameLine();
			}
			++Shown;
			const bool bSelected = Overseer && Overseer->IsThingSelected(Pawn);
			ImGui::PushID(PId(Pawn));
			ImGui::BeginGroup();
			const ImVec2 Corner = ImGui::GetCursorScreenPos();
			UTexture* Mugshot = Hud ? (View->dead ? Hud->GetMugshotGrey(Pawn) : Hud->GetMugshot(Pawn)) : nullptr;
			ImGui::PushStyleColor(ImGuiCol_Button, ColonyHud::ButtonBg());
			ImGui::PushStyleColor(ImGuiCol_Border, ColonyHud::ButtonBorder());
			bool bClicked = false;
			if (Mugshot)
			{
				bClicked = ImGui::ImageButton("##face", ImTextureRef(Mugshot), ImVec2(Face, Face));
			}
			else
			{
				// Until the picture is made: the first letter of the name.
				const FString Initial = NameOf(Pawn).Left(1);
				bClicked = ImGui::Button(TCHAR_TO_UTF8(*FString::Printf(TEXT("%s##face"), *Initial)), ImVec2(Face + 2.0f * ImGui::GetStyle().FramePadding.x,
					Face + 2.0f * ImGui::GetStyle().FramePadding.y));
			}
			ImGui::PopStyleColor(2);
			const bool bDouble = ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
			if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
			{
				const FString Who = NameOf(Pawn) + JobTitleText::After(*Bridge.GetSim(), Pawn);
				const FString Tip = View->mood >= 0.0f ? FString::Printf(TEXT("%s\nMood %.0f   Food %.0f%%   Rest %.0f%%\nClick to select, double click to centre"), *Who, View->mood,
					View->food * 100.0f, View->rest * 100.0f) : FString::Printf(TEXT("%s\nClick to select"), *Who);
				ImGui::SetTooltip("%s", TCHAR_TO_UTF8(*Tip));
			}
			// Drafted: a red edge. Selected brackets, Zzz, downed, hurt and dead marks over the picture (sneed 2026-12-05).
			const ImVec2 FaceMax = ImGui::GetItemRectMax();
			DrawBarMarks(Bridge, *View, Corner, FaceMax, bSelected, Scale);
			if (View->drafted)
			{
				ImGui::GetWindowDrawList()->AddRect(Corner, FaceMax, ImGui::GetColorU32(ColonyHud::Bad()), 4.0f * Scale, 2.0f * Scale, 0);
			}
			if (View->party != 0)
			{
				// In the party: a P in the corner, bright while they are with the player.
				const ImVec4 PartyColor = View->party == 2 ? ColonyHud::Accent() : ColonyHud::TextDim();
				const ImVec2 PartyAt(FaceMax.x - 15.0f * Scale, Corner.y + 2.0f * Scale);
				ImGui::GetWindowDrawList()->AddRectFilled(PartyAt, ImVec2(FaceMax.x - 2.0f * Scale, Corner.y + 18.0f * Scale), IM_COL32(8, 14, 12, 190), 3.0f * Scale);
				ImGui::GetWindowDrawList()->AddText(ImGui::GetFont(), 15.0f * Scale, ImVec2(PartyAt.x + 2.5f * Scale, PartyAt.y), ImGui::GetColorU32(PartyColor), "P");
			}
			// Health under the face (sneed 2026-11-24): the worst body part's share, green to amber to red, as the focus bar.
			{
				const float Health = FMath::Clamp(View->dead ? 0.0f : Bridge.GetSim()->lowestPartHealth(Pawn), 0.0f, 1.0f);
				const float BarHeight = FMath::Max(4.0f, 6.0f * Scale);
				ImGui::Dummy(ImVec2(FaceMax.x - Corner.x, BarHeight));
				const ImVec2 BarMin = ImGui::GetItemRectMin();
				const ImVec2 BarMax(FaceMax.x, BarMin.y + BarHeight);
				const ImVec4 Fill = Health > 0.6f ? ColonyHud::Good() : Health > 0.3f ? ColonyHud::Warn() : ColonyHud::Bad();
				ImDrawList* Draw = ImGui::GetWindowDrawList();
				Draw->AddRectFilled(BarMin, BarMax, ImGui::GetColorU32(ImVec4(0.0f, 0.0f, 0.0f, 0.65f)));
				Draw->AddRectFilled(BarMin, ImVec2(BarMin.x + (BarMax.x - BarMin.x) * Health, BarMax.y), ImGui::GetColorU32(Fill));
				Draw->AddRect(BarMin, BarMax, ImGui::GetColorU32(ColonyHud::ButtonBorder()));
				if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
				{
					ImGui::SetTooltip("Health %.0f%%", Health * 100.0f);
				}
			}
			ImGui::PushStyleColor(ImGuiCol_Text, View->downed ? ImVec4(0.6f, 0.6f, 0.6f, 1.0f) : MoodColor(View->moodBand));
			// The first name only, cut to the face's width with "..." so neighbours never run together, centred under it.
			FString Name = NameOf(Pawn);
			int32 Space = INDEX_NONE;
			if (Name.FindChar(TEXT(' '), Space) && Space > 0)
			{
				Name = Name.Left(Space);
			}
			const float NameRoom = FaceMax.x - Corner.x;
			if (ImGui::CalcTextSize(TCHAR_TO_UTF8(*Name)).x > NameRoom)
			{
				while (Name.Len() > 1 && ImGui::CalcTextSize(TCHAR_TO_UTF8(*(Name + TEXT("...")))).x > NameRoom)
				{
					Name.LeftChopInline(1);
				}
				Name += TEXT("...");
			}
			ImGui::SetCursorPosX(ImGui::GetCursorPosX() + FMath::Max(0.0f, (NameRoom - ImGui::CalcTextSize(TCHAR_TO_UTF8(*Name)).x) * 0.5f));
			PText(Name);
			ImGui::PopStyleColor();
			ImGui::EndGroup();
			if (bClicked && Overseer && ImGui::GetIO().KeyShift)
			{
				Overseer->ToggleThingSelected(Pawn);  // shift click adds or removes, as in the world
			}
			else if (bClicked && Overseer)
			{
				FSimPick Pick;
				Pick.Kind = ESimPickKind::Thing;
				Pick.Thing = Pawn;
				Overseer->Select(Pick);
			}
			if (bDouble && Overseer)
			{
				Overseer->FocusOnSelection();
			}
			ImGui::PopID();
		}
		if (Hidden > 0)
		{
			if (Shown % PerRow != 0)
			{
				ImGui::SameLine();
			}
			if (ColonyHud::Button(FString::Printf(TEXT("+%d"), Hidden), false, ImVec2(Face, Face)) && Hud)
			{
				Hud->OpenTab(EHudTab::Colony);
			}
			if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
			{
				ImGui::SetTooltip("%d more people. The bar shows whoever needs you; click for the whole colony", Hidden);
			}
		}
		if (Shown == 0)
		{
			PTextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), TEXT("No colonists"));
		}
		// No pinned resources under the faces (sneed 2026-11-25: silver hidden); the Inventory tab lists them.
		OutBottom = ImGui::GetWindowPos().y + ImGui::GetWindowSize().y - Viewport->Pos.y;
	}
	ImGui::End();
}

void UPanelsSubsystem::DrawScheduleTab(USimSubsystem& Bridge, float Scale)
{
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	const colony::Sim& Sim = *Bridge.GetSim();
	const int32 Now = Sim.time().hourOfDay();
	HudLayout::PlaceTab(Viewport, Scale);
	ImGui::SetNextWindowSizeConstraints(ImVec2(0.0f, 0.0f), ImVec2(Viewport->Size.x, Viewport->Size.y * 0.7f));
	if (ImGui::Begin("##PanelsSchedule", nullptr, PanelFlags() & ~ImGuiWindowFlags_NoScrollbar))
	{
		++Stats.ScheduleTabFrames;
		ColonyHud::Title(TEXT("Schedule"));
		ImGui::SameLine();
		PTextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), TEXT("  Click an hour to change it, right click to go back.  "));
		for (const colony::ScheduleKind Kind : {colony::ScheduleKind::Anything, colony::ScheduleKind::Work, colony::ScheduleKind::Joy, colony::ScheduleKind::Sleep})
		{
			ImGui::SameLine();
			PTextColored(ScheduleColor(Kind), FString::Printf(TEXT("%s = %s"), UTF8_TO_TCHAR(ScheduleLetter(Kind)), UTF8_TO_TCHAR(ScheduleWord(Kind))));
		}
		TArray<colony::Entity> Colonists;
		GetColonists(Colonists);
		if (Colonists.IsEmpty())
		{
			PText(TEXT("No colonists."));
		}
		else if (ImGui::BeginTable("##ScheduleTable", 25, ImGuiTableFlags_Borders | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_RowBg))
		{
			ImGui::TableSetupColumn("Colonist");
			for (int32 Hour = 0; Hour < 24; ++Hour)
			{
				ImGui::TableSetupColumn(TCHAR_TO_UTF8(*(Hour == Now ? FString::Printf(TEXT(">%d<"), Hour) : FString::FromInt(Hour))));
			}
			ImGui::TableHeadersRow();
			for (const colony::Entity Pawn : Colonists)
			{
				const colony::Schedule* Schedule = Sim.things().registry().try_get<colony::Schedule>(Pawn);
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				PText(NameOf(Pawn));
				ImGui::SameLine(0.0f, 0.0f);
				PTextColored(ColonyHud::TextDim(), JobTitleText::After(Sim, Pawn));
				for (int32 Hour = 0; Hour < 24; ++Hour)
				{
					ImGui::TableNextColumn();
					ImGui::PushID(PId(Pawn) * 32 + Hour);
					if (!Schedule)
					{
						PText(TEXT("."));
					}
					else
					{
						const colony::ScheduleKind Kind = Schedule->hours[Hour];
						ImGui::PushStyleColor(ImGuiCol_Button, ScheduleColor(Kind));
						ImGui::Button(ScheduleLetter(Kind), ImVec2(26.0f * Scale, 0.0f));
						ImGui::PopStyleColor();
						if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
						{
							CycleSchedule(Pawn, Hour, true);
						}
						else if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
						{
							CycleSchedule(Pawn, Hour, false);
						}
						if (ImGui::IsItemHovered())
						{
							ImGui::SetTooltip("%02d:00  %s", Hour, ScheduleWord(Kind));
						}
					}
					ImGui::PopID();
				}
			}
			ImGui::EndTable();
		}
	}
	ImGui::End();
}

void UPanelsSubsystem::DrawBillsPanel(USimSubsystem& Bridge, const colony::ThingView& View, float Left, float Top, float Scale)
{
	const colony::Sim& Sim = *Bridge.GetSim();
	const colony::BillSystem& Bills = Sim.jobs().bills();
	const colony::DefDatabase& Defs = Sim.defs();
	// The recipes this building can make; a building with none has no bills.
	std::vector<const colony::Recipe*> Usable;
	for (const colony::Recipe& Recipe : Bills.recipes())
	{
		if (Bills.canMake(View.def, Recipe))
		{
			Usable.push_back(&Recipe);
		}
	}
	if (Usable.empty())
	{
		return;
	}
	if (NewBillBuilding != View.id)
	{
		NewBillBuilding = View.id;
		NewRecipe = 0;
		NewMode = 0;
		NewCount = 1;
		// Another bench picked: the last one's details close. (Those asked for on this very bench stay.)
		DetailsBill = DetailsBench == View.id ? DetailsBill : 0;
	}
	NewRecipe = FMath::Clamp(NewRecipe, 0, static_cast<int32>(Usable.size()) - 1);

	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Left, Viewport->Pos.y + Top), ImGuiCond_Always, ImVec2(0.0f, 0.0f));
	ImGui::SetNextWindowSizeConstraints(ImVec2(420.0f * Scale, 0.0f), ImVec2(560.0f * Scale, FMath::Max(200.0f * Scale, Viewport->Size.y - Top - 330.0f * Scale)));
	float PanelRight = Left;
	if (ImGui::Begin("##PanelsBills", nullptr, PanelFlags() & ~ImGuiWindowFlags_NoScrollbar))
	{
		++Stats.BillPanelFrames;
		PText(FString::Printf(TEXT("%s: bills"), *PCapital(Defs.get(View.def).label())));
		PTextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), TEXT("Tried from the top; the first one that can be done is."));
		ImGui::Separator();
		// A copy: a click while the game is paused steps the sim and rewrites the snapshot.
		const std::vector<colony::BillView>& AllBills = Bridge.GetCurrentSnapshot().bills;
		const std::vector<colony::BillView> List(AllBills.begin() + View.firstBill, AllBills.begin() + View.firstBill + View.billCount);
		if (View.billCount == 0)
		{
			PText(TEXT("No bills yet."));
		}
		for (uint32 Index = 0; Index < View.billCount; ++Index)
		{
			const colony::BillView& Bill = List[Index];
			const colony::Recipe* Recipe = Bills.recipe(Bill.recipe);
			ImGui::PushID(static_cast<int>(Bill.id));
			FString Title = Recipe ? PCapital(Recipe->label.empty() ? Recipe->defName : Recipe->label) : FString(TEXT("(unknown recipe)"));
			// A "do X times" bill that has made them all stays, red, until it is ordered again or removed (sneed 2026-12-15).
			const bool bDone = Bill.mode == colony::BillMode::Count && Bill.count <= 0;
			if (bDone)
			{
				Title += TEXT("  (done)");
			}
			else if (Bill.suspended)
			{
				Title += TEXT("  (paused)");
			}
			const ImVec4 TitleColor = bDone ? ImVec4(0.95f, 0.3f, 0.25f, 1.0f) : Bill.suspended ? ImVec4(0.6f, 0.6f, 0.6f, 1.0f) : ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
			PTextColored(TitleColor, FString::Printf(TEXT("%u. %s"), Index + 1, *Title));
			FString HowLong;
			int Stock = 0;
			if (Recipe)
			{
				Bills.stockFor(*Recipe, Stock, Bill.countZone);
			}
			switch (Bill.mode)
			{
				case colony::BillMode::Count:
					HowLong = bDone ? FString::Printf(TEXT("made all %d"), FMath::Max(Bill.ordered, 1))
					                : FString::Printf(TEXT("%d more time%s"), Bill.count, Bill.count == 1 ? TEXT("") : TEXT("s"));
					break;
				case colony::BillMode::UntilHave:
					HowLong = FString::Printf(TEXT("until %d %s (%d now)"), Bill.count,
						Bill.countZone != 0 ? *FString::Printf(TEXT("in stockpile zone %u"), Bill.countZone) : TEXT("on the map"), Stock);
					if (Bill.satisfied)
					{
						HowLong += FString::Printf(TEXT(", waits for under %d"), Bill.unpauseAt);
					}
					break;
				default: HowLong = TEXT("forever"); break;
			}
			ImGui::SameLine();
			PTextColored(bDone ? ImVec4(0.95f, 0.45f, 0.4f, 1.0f) : ImVec4(0.7f, 0.8f, 0.9f, 1.0f), HowLong);
			if (Recipe && Recipe->minSkill > 0 && !Recipe->skill.empty())
			{
				PTextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), FString::Printf(TEXT("   needs %s %d"), UTF8_TO_TCHAR(Recipe->skill.c_str()), Recipe->minSkill));
			}
			// Bills for machines wait for one in their place (star-port.md, vehicle-workshop.md): say what is missing.
			std::string WaitsFor;
			if (Recipe && !bDone && !Bill.suspended && !Sim.starPorts().canWork(View.id, *Recipe, &WaitsFor))
			{
				PTextColored(ImVec4(0.95f, 0.8f, 0.4f, 1.0f), FString::Printf(TEXT("   waiting: %s"), UTF8_TO_TCHAR(WaitsFor.c_str())));
			}

			// Mode, count, pause, remove.
			int ModeIndex = static_cast<int>(Bill.mode);
			ImGui::SetNextItemWidth(215.0f * Scale);
			if (ImGui::BeginCombo("##Mode", BillModeWord(Bill.mode)))
			{
				for (int32 ModeOption = 0; ModeOption < 3; ++ModeOption)
				{
					if (ImGui::Selectable(BillModeWord(static_cast<colony::BillMode>(ModeOption)), ModeOption == ModeIndex) && ModeOption != ModeIndex)
					{
						ChangeBill(View.id, Bill.id, static_cast<colony::BillMode>(ModeOption), FMath::Max(Bill.count, 1), Bill.suspended);
					}
				}
				ImGui::EndCombo();
			}
			if (Bill.mode != colony::BillMode::Forever)
			{
				ImGui::SameLine();
				const auto Step = [&](const char* Label, int32 Delta)
				{
					if (ImGui::SmallButton(Label))
					{
						ChangeBill(View.id, Bill.id, Bill.mode, FMath::Clamp(Bill.count + Delta, 1, Bills.numbers().maxBillCount), bDone ? false : Bill.suspended);
					}
					ImGui::SameLine();
				};
				Step("-10", -10);
				Step("-1", -1);
				Step("+1", 1);
				Step("+10", 10);
			}
			else
			{
				ImGui::SameLine();
			}
			if (bDone)
			{
				if (ImGui::SmallButton(TCHAR_TO_UTF8(*FString::Printf(TEXT("Order %d again"), FMath::Max(Bill.ordered, 1)))))
				{
					ChangeBill(View.id, Bill.id, Bill.mode, FMath::Clamp(Bill.ordered, 1, Bills.numbers().maxBillCount), false);
				}
			}
			else if (ImGui::SmallButton(Bill.suspended ? "Resume" : "Pause"))
			{
				ChangeBill(View.id, Bill.id, Bill.mode, FMath::Max(Bill.count, 1), !Bill.suspended);
			}
			// On a line of their own: its place in the list, and its details in a window beside this one.
			ImGui::BeginDisabled(Index == 0);
			if (ColonyHud::Button(TEXT("Up")))
			{
				MoveBill(View.id, Bill.id, static_cast<int32>(Index) - 1);
			}
			ImGui::EndDisabled();
			ImGui::SameLine();
			ImGui::BeginDisabled(Index + 1 == View.billCount);
			if (ColonyHud::Button(TEXT("Down")))
			{
				MoveBill(View.id, Bill.id, static_cast<int32>(Index) + 1);
			}
			ImGui::EndDisabled();
			ImGui::SameLine();
			if (ColonyHud::Button(TEXT("Details"), DetailsBill == Bill.id))
			{
				DetailsBill = DetailsBill == Bill.id ? 0 : Bill.id;
				DetailsBench = View.id;
			}
			ColonyHud::Tip(TEXT("Who may do it, from how far the ingredients come, where the products go, and which ingredients it may use"));
			ImGui::SameLine();
			if (ColonyHud::Button(TEXT("Remove")))
			{
				RemoveBill(View.id, Bill.id);
			}
			// God mode (docs/design/god-mode.md): one run of it comes out beside the bench at once.
			if (Sim.godMode() && Recipe && !Recipe->products.empty())
			{
				ImGui::SameLine();
				ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.82f, 0.3f, 1.0f));
				if (ImGui::SmallButton("Make instantly"))
				{
					MakeInstantly(View.id, Recipe->defName);
				}
				ImGui::PopStyleColor();
			}
			ImGui::PopID();
			ImGui::Separator();
		}

		// Add one.
		PText(TEXT("Add a bill"));
		ImGui::SetNextItemWidth(260.0f * Scale);
		const colony::Recipe& Picked = *Usable[NewRecipe];
		if (ImGui::BeginCombo("##Recipe", TCHAR_TO_UTF8(*PCapital(Picked.label.empty() ? Picked.defName : Picked.label))))
		{
			for (int32 Index = 0; Index < static_cast<int32>(Usable.size()); ++Index)
			{
				const colony::Recipe& Option = *Usable[Index];
				FString OptionName = PCapital(Option.label.empty() ? Option.defName : Option.label);
				if (Option.minSkill > 0 && !Option.skill.empty())
				{
					OptionName += FString::Printf(TEXT("  (needs %s %d)"), UTF8_TO_TCHAR(Option.skill.c_str()), Option.minSkill);
				}
				if (ImGui::Selectable(TCHAR_TO_UTF8(*OptionName), Index == NewRecipe))
				{
					NewRecipe = Index;
				}
			}
			ImGui::EndCombo();
		}
		ImGui::SetNextItemWidth(190.0f * Scale);
		if (ImGui::BeginCombo("##NewMode", BillModeWord(static_cast<colony::BillMode>(NewMode))))
		{
			for (int32 ModeOption = 0; ModeOption < 3; ++ModeOption)
			{
				if (ImGui::Selectable(BillModeWord(static_cast<colony::BillMode>(ModeOption)), ModeOption == NewMode))
				{
					NewMode = ModeOption;
				}
			}
			ImGui::EndCombo();
		}
		if (static_cast<colony::BillMode>(NewMode) != colony::BillMode::Forever)
		{
			ImGui::SameLine();
			const auto Step = [&](const char* Label, int32 Delta)
			{
				if (ImGui::SmallButton(Label))
				{
					NewCount = FMath::Clamp(NewCount + Delta, 1, Bills.numbers().maxBillCount);
				}
				ImGui::SameLine();
			};
			Step("-10", -10);
			Step("-1", -1);
			PText(FString::FromInt(NewCount));
			ImGui::SameLine();
			Step("+1", 1);
			Step("+10", 10);
			ImGui::NewLine();
		}
		if (ImGui::Button("Add bill"))
		{
			AddBill(View.id, UTF8_TO_TCHAR(Picked.defName.c_str()), static_cast<colony::BillMode>(NewMode), NewCount);
		}
		if (Sim.godMode() && !Picked.products.empty())
		{
			ImGui::SameLine();
			ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.82f, 0.3f, 1.0f));
			if (ImGui::Button("Make instantly"))
			{
				MakeInstantly(View.id, Picked.defName);
			}
			ImGui::PopStyleColor();
		}
	}
	PanelRight = ImGui::GetWindowPos().x + ImGui::GetWindowSize().x - Viewport->Pos.x;
	ImGui::End();

	// The details of the bill picked, beside the panel. (A click above steps the sim, so the bill is looked up afresh.)
	const colony::Snapshot& Now = Bridge.GetCurrentSnapshot();
	const colony::ThingView* Bench = DetailsBill != 0 ? Now.find(View.id) : nullptr;
	bool bFound = false;
	for (uint32 Index = 0; Bench && !bFound && Index < Bench->billCount; ++Index)
	{
		if (Now.bills[Bench->firstBill + Index].id == DetailsBill)
		{
			bFound = true;
			const colony::ThingView BenchCopy = *Bench;
			const colony::BillView BillCopy = Now.bills[Bench->firstBill + Index];
			DrawBillDetails(Bridge, BenchCopy, BillCopy, PanelRight, Top, Scale);
			break;
		}
	}
	DetailsBill = bFound ? DetailsBill : 0;
}

void UPanelsSubsystem::DrawThermostatPanel(USimSubsystem& Bridge, const colony::ThingView& View, float Left, float Top, float Scale)
{
	const colony::Sim& Sim = *Bridge.GetSim();
	const colony::Def& Def = Sim.defs().get(View.def);
	const colony::TemperatureSystem& Temperature = Sim.temperature();
	const colony::TemperatureNumbers& Numbers = Temperature.numbers();
	const bool bHeater = Def.number("heatPusher.heatPerSecond", 0.0) > 0.0;
	const bool bOwnTarget = Temperature.hasThermostat(View.id);
	const float Target = Temperature.thermostat(View.id);
	const double OwnLimit = Def.number(bHeater ? "heatPusher.maxTemp" : "heatPusher.minTemp", 21.0);
	// A new building: start the drag value from its target.
	if (ThermoBuilding != View.id)
	{
		ThermoBuilding = View.id;
		ThermoDragValue = Target;
		bThermoDragging = false;
	}

	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Left, Viewport->Pos.y + Top), ImGuiCond_Always, ImVec2(0.0f, 0.0f));
	ImGui::SetNextWindowSizeConstraints(ImVec2(380.0f * Scale, 0.0f), ImVec2(520.0f * Scale, FLT_MAX));
	if (ImGui::Begin("##PanelsThermostat", nullptr, PanelFlags()))
	{
		++Stats.ThermostatPanelFrames;
		PText(FString::Printf(TEXT("%s: thermostat"), *PCapital(Def.label())));
		PTextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), bHeater ? TEXT("Heats the room up to this and then rests.") : TEXT("Cools the room down to this and then rests."));
		// The room it works on, now (read only; the sim keeps it up to date every step).
		const colony::CellPos Cell{static_cast<int>(std::floor(View.x)), static_cast<int>(std::floor(View.y)), View.level};
		const float RoomNow = const_cast<colony::TemperatureSystem&>(Temperature).temperatureAt(Cell);
		PText(FString::Printf(TEXT("Room now: %.1f C"), RoomNow));
		ImGui::Separator();

		float Shown = bThermoDragging ? ThermoDragValue : Target;
		ImGui::SetNextItemWidth(300.0f * Scale);
		ImGui::SliderFloat("##Target", &Shown, Numbers.thermostatMinC, Numbers.thermostatMaxC, "%.0f C");
		if (ImGui::IsItemActive())
		{
			bThermoDragging = true;
			ThermoDragValue = Shown;
		}
		if (ImGui::IsItemDeactivatedAfterEdit())
		{
			SetThermostat(View.id, std::round(ThermoDragValue), false);
		}
		if (ImGui::IsItemDeactivated())
		{
			bThermoDragging = false;
		}
		const auto Nudge = [&](const char* Label, float Delta)
		{
			if (ImGui::SmallButton(Label))
			{
				SetThermostat(View.id, std::round(Target + Delta), false);
			}
			ImGui::SameLine();
		};
		Nudge("-5", -5.0f);
		Nudge("-1", -1.0f);
		Nudge("+1", 1.0f);
		Nudge("+5", 5.0f);
		if (ImGui::SmallButton("Reset"))
		{
			SetThermostat(View.id, Target, true);
		}
		PTextColored(ImVec4(0.7f, 0.8f, 0.9f, 1.0f), bOwnTarget ? FString::Printf(TEXT("Set to %.0f C (the building's own limit is %.0f C)."), Target, OwnLimit)
														 : FString::Printf(TEXT("At the building's own limit, %.0f C."), OwnLimit));
	}
	ImGui::End();
}

void UPanelsSubsystem::DrawLog(USimSubsystem& Bridge, float Scale, float Margin)
{
	(void)Margin;
	LoadAlertPrefs();
	++Stats.LogPanelFrames;
	DrawAlerts(Bridge, Scale);
	DrawAlertPopup(Bridge, Scale);
	if (bLogOpen)
	{
		DrawLogWindow(Bridge, Scale);
	}
}

void UPanelsSubsystem::DrawAlerts(USimSubsystem& Bridge, float Scale)
{
	// sneed 2026-11-24, as RimWorld: short alerts down the right side, one to three words each, coloured by how bad they
	// are. Left click opens the whole message in the middle of the screen (and reads it, so it goes), right click turns it
	// off, shift right click turns its kind off for good (Menu > Message log turns it back on). Each fades out after
	// AlertSeconds; everything stays in the message log.
	(void)Bridge;
	TArray<int32> Live;
	GetLiveAlerts(Live);
	if (Live.IsEmpty())
	{
		return;
	}
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	const double Now = GameClock::Seconds();
	HudLayout::PlaceRight(Viewport, HudLayout::ERightSlot::Alerts, Scale);
	ImGui::SetNextWindowBgAlpha(0.0f);
	if (ImGui::Begin("##PanelsAlerts", nullptr, PanelFlags() | ImGuiWindowFlags_NoBackground))
	{
		const int32 Shown = FMath::Min(Live.Num(), 14);
		// All the same width, right-aligned: the widest title sets it.
		float Width = 0.0f;
		for (int32 Index = 0; Index < Shown; ++Index)
		{
			const FColonyLogLine& Line = Log[Live[Index]];
			const FString Label = Line.Repeats > 1 ? FString::Printf(TEXT("%s  x%d"), *Line.Title, Line.Repeats) : Line.Title;
			Width = FMath::Max(Width, ImGui::CalcTextSize(TCHAR_TO_UTF8(*Label)).x);
		}
		Width += 2.0f * ImGui::GetStyle().FramePadding.x + 10.0f * Scale;
		const bool bShift = ImGui::GetIO().KeyShift;
		int32 Open = -1;
		int32 Dismiss = -1;
		for (int32 Index = 0; Index < Shown; ++Index)
		{
			const int32 LogIndex = Live[Index];
			const FColonyLogLine& Line = Log[LogIndex];
			const double Age = Now - Line.RealSeconds;
			const float Fade = static_cast<float>(FMath::Clamp((AlertSeconds(Line.Severity) - Age) / 8.0, 0.15, 1.0));
			const ImVec4 Ink = SeverityColor(Line.Severity);
			ImGui::PushID(LogIndex);
			ImGui::PushStyleVar(ImGuiStyleVar_Alpha, Fade);
			ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.03f, 0.05f, 0.043f, 0.88f));
			ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ColonyHud::ButtonHover());
			ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(Ink.x, Ink.y, Ink.z, 0.55f));
			ImGui::PushStyleColor(ImGuiCol_Text, Ink);
			ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(1.0f, 0.5f));
			const FString Label = Line.Repeats > 1 ? FString::Printf(TEXT("%s  x%d"), *Line.Title, Line.Repeats) : Line.Title;
			ImGui::SetCursorPosX(ImGui::GetCursorPosX() + FMath::Max(0.0f, ImGui::GetContentRegionAvail().x - Width));
			ImGui::Button(TCHAR_TO_UTF8(*(Label + TEXT("##alert"))), ImVec2(Width, 0.0f));
			// A bar of the severity's colour on the left edge.
			const ImVec2 Min = ImGui::GetItemRectMin();
			const ImVec2 Max = ImGui::GetItemRectMax();
			ImGui::GetWindowDrawList()->AddRectFilled(Min, ImVec2(Min.x + 3.0f * Scale, Max.y), ImGui::GetColorU32(Ink));
			if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
			{
				Open = LogIndex;
			}
			else if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
			{
				Dismiss = LogIndex;
			}
			if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
			{
				ImGui::SetTooltip("%s\n\nClick: read it.  Right click: dismiss.  Shift + right click: never show this kind again.", TCHAR_TO_UTF8(*Line.Text));
			}
			ImGui::PopStyleVar(2);
			ImGui::PopStyleColor(4);
			ImGui::PopID();
		}
		if (Live.Num() > Shown)
		{
			PTextColored(ColonyHud::TextFaint(), FString::Printf(TEXT("%d more in the message log"), Live.Num() - Shown));
		}
		HudLayout::ReportRight(HudLayout::ERightSlot::Alerts);
		if (Open >= 0)
		{
			OpenAlert(Open);
		}
		if (Dismiss >= 0)
		{
			DismissAlert(Dismiss, bShift);
		}
	}
	ImGui::End();
}

void UPanelsSubsystem::DrawAlertPopup(USimSubsystem& Bridge, float Scale)
{
	if (!Log.IsValidIndex(PopupLine))
	{
		PopupLine = -1;
		return;
	}
	const FColonyLogLine& Line = Log[PopupLine];
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	const float Width = FMath::Min(620.0f * Scale * FMath::Max(1.0f, ImGui::GetStyle().FontScaleMain / (1.2f * Scale)), Viewport->Size.x * 0.8f);
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x * 0.5f, Viewport->Pos.y + Viewport->Size.y * 0.42f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSizeConstraints(ImVec2(Width, 0.0f), ImVec2(Width, Viewport->Size.y * 0.7f));
	if (ImGui::Begin("##PanelsAlertPopup", nullptr, PanelFlags()))
	{
		ColonyHud::PushLarge();
		PTextColored(SeverityColor(Line.Severity), Line.Title);
		ColonyHud::PopLarge();
		PTextColored(ColonyHud::TextFaint(), TimeText(Line.GameSeconds));
		ImGui::Separator();
		ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + Width - 2.0f * ImGui::GetStyle().WindowPadding.x);
		PText(Line.Text);
		ImGui::PopTextWrapPos();
		ImGui::Spacing();
		UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>();
		const bool bCanJump = Overseer && Line.Subject != colony::kNoEntity && Bridge.GetCurrentSnapshot().find(Line.Subject);
		if (bCanJump && ColonyHud::Button(TEXT("Jump to it")))
		{
			FSimPick Pick;
			Pick.Kind = ESimPickKind::Thing;
			Pick.Thing = Line.Subject;
			Overseer->Select(Pick);
			Overseer->FocusOnSelection();
			PopupLine = -1;
		}
		if (bCanJump)
		{
			ImGui::SameLine();
		}
		if (ColonyHud::Button(TEXT("Close")) || ImGui::IsKeyPressed(ImGuiKey_Escape))
		{
			PopupLine = -1;
		}
		ImGui::SameLine();
		if (ColonyHud::Button(TEXT("Never show this kind")))
		{
			SetAlertKindOff(Line.Kind, true);
			PopupLine = -1;
		}
		ColonyHud::Tip(TEXT("Turn this kind of alert off for good. The message log turns it back on"));
	}
	ImGui::End();
}

void UPanelsSubsystem::DrawLogWindow(USimSubsystem& Bridge, float Scale)
{
	// Menu > Message log: every message with its time and title, newest last, and the alert kinds turned off for good.
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>();
	const float Width = FMath::Min(900.0f * Scale * FMath::Max(1.0f, ImGui::GetStyle().FontScaleMain / (1.2f * Scale)), Viewport->Size.x * 0.9f);
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x * 0.5f, Viewport->Pos.y + Viewport->Size.y * 0.45f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSize(ImVec2(Width, Viewport->Size.y * 0.7f), ImGuiCond_Always);
	if (ImGui::Begin("##PanelsLogWindow", nullptr, PanelFlags() & ~ImGuiWindowFlags_AlwaysAutoResize))
	{
		ColonyHud::Title(TEXT("Message log"));
		ImGui::SameLine(ImGui::GetContentRegionAvail().x - 80.0f * Scale);
		if (ColonyHud::Button(TEXT("Close")))
		{
			bLogOpen = false;
		}
		const float OffHeight = ExcludedKinds.IsEmpty() ? 0.0f : ImGui::GetFrameHeightWithSpacing() * (1.6f + FMath::Min(ExcludedKinds.Num(), 4));
		if (ImGui::BeginChild("##LogLines", ImVec2(0.0f, -OffHeight), ImGuiChildFlags_Borders))
		{
			if (Log.IsEmpty())
			{
				PTextColored(ColonyHud::TextFaint(), TEXT("Nothing has happened yet."));
			}
			for (int32 Index = 0; Index < Log.Num(); ++Index)
			{
				const FColonyLogLine& Line = Log[Index];
				ImGui::PushID(Index);
				PTextColored(ColonyHud::TextFaint(), TimeText(Line.GameSeconds));
				ImGui::SameLine();
				PTextColored(SeverityColor(Line.Severity), Line.Title + (Line.Repeats > 1 ? FString::Printf(TEXT(" x%d"), Line.Repeats) : FString()));
				ImGui::SameLine();
				ImGui::PushTextWrapPos(0.0f);
				const FString Text = Line.Text;
				if (ImGui::Selectable(TCHAR_TO_UTF8(*Text)) && Overseer && Line.Subject != colony::kNoEntity && Bridge.GetCurrentSnapshot().find(Line.Subject))
				{
					FSimPick Pick;
					Pick.Kind = ESimPickKind::Thing;
					Pick.Thing = Line.Subject;
					Overseer->Select(Pick);
					Overseer->FocusOnSelection();
				}
				ImGui::PopTextWrapPos();
				ImGui::PopID();
			}
			if (Log.Num() != LastLogCountShown)
			{
				ImGui::SetScrollHereY(1.0f);
			}
			LastLogCountShown = Log.Num();
		}
		ImGui::EndChild();
		if (!ExcludedKinds.IsEmpty())
		{
			PTextColored(ColonyHud::TextDim(), TEXT("Alerts turned off for good (they still go in the log):"));
			FString TurnOn;
			for (const FString& Kind : ExcludedKinds)
			{
				// The newest title of that kind names it, else the kind itself.
				FString Name = Kind;
				for (int32 Index = Log.Num() - 1; Index >= 0; --Index)
				{
					if (Log[Index].Kind == Kind)
					{
						Name = Log[Index].Title;
						break;
					}
				}
				if (ColonyHud::Button(FString::Printf(TEXT("Turn on: %s##%s"), *Name, *Kind)))
				{
					TurnOn = Kind;
				}
				ImGui::SameLine();
			}
			ImGui::NewLine();
			if (!TurnOn.IsEmpty())
			{
				SetAlertKindOff(TurnOn, false);
			}
		}
	}
	ImGui::End();
}
