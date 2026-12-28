// Smoke test `quests`: the quest window and the Quests button, driven by the calls their buttons make, in the game, offscreen.
#include "SmokeTest.h"

#include "HAL/IConsoleManager.h"

#include "OverseerMapSubsystem.h"
#include "OverseerPawn.h"
#include "OverseerSubsystem.h"
#include "PanelsSubsystem.h"
#include "QuestPanelSubsystem.h"
#include "QuestTuningSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Errands.h"
#include "ColonySim/Quests.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Trade.h"

#include <string>

namespace
{
	const FVector QuestsSmokeOrigin(-790000.0, 0.0, 0.0);

	struct FQuestsSmokeState
	{
		uint32 Wanderer = 0;
		uint32 Cache = 0;
		uint32 Declined = 0;
		int32 SteelBefore = 0;
		int32 SteelReward = 0;
		int32 ColonistsBefore = 0;
		uint32 Errand = 0;
	};
}

void USmokeTestSubsystem::BuildQuestsPhases()
{
	MaxPhaseStep = 0.1f;  // a frozen frame must not use up a short phase
	const TSharedRef<FQuestsSmokeState> State = MakeShared<FQuestsSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Panels = [this]() { return GetWorld()->GetSubsystem<UPanelsSubsystem>(); };
	const auto Quests = [this]() { return GetWorld()->GetSubsystem<UQuestPanelSubsystem>(); };
	const auto Overseer = [this]() { return GetWorld()->GetSubsystem<UOverseerSubsystem>(); };
	const auto SimOf = [=, this]() -> const colony::Sim* { USimSubsystem* B = Bridge(); return B ? B->GetSim() : nullptr; };
	// The narrator's way to make an offer; returns the new quest's id (0 if none came).
	const auto Offer = [=, this](const char* Kind) -> uint32
	{
		colony::QuestCommand Command;
		Command.action = "offer";
		Command.kind = Kind;
		Bridge()->Submit(std::move(Command));
		Bridge()->StepOnce();
		uint32 Id = 0;
		for (const colony::QuestView& Quest : Bridge()->GetCurrentSnapshot().quests)
		{
			if (Quest.kind == Kind && Quest.state == 0)
			{
				Id = Quest.id;
			}
		}
		return Id;
	};
	const auto Colonists = [=, this]() -> int32
	{
		TArray<colony::Entity> Pawns;
		Panels()->GetColonists(Pawns);
		return Pawns.Num();
	};
	const auto LogHas = [=, this](const TCHAR* Text) -> bool
	{
		for (const FColonyLogLine& Line : Panels()->GetLog())
		{
			if (Line.Text.Contains(Text))
			{
				return true;
			}
		}
		return false;
	};
	const auto StateOf = [=, this](uint32 Id) -> int32
	{
		const colony::QuestView* Quest = Quests()->FindQuest(Id);
		return Quest ? Quest->state : -1;
	};

	// 1. A new sim with the Crashlanded colonists; two offers come; the button counts them and the window lists them.
	FPhase Setup;
	Setup.Name = TEXT("quests_setup");
	Setup.WarmupSeconds = 3.0f;
	Setup.MeasureSeconds = 0.5f;
	Setup.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !Panels() || !Quests() || !Overseer())
		{
			Fail(TEXT("USimSubsystem, UPanelsSubsystem, UQuestPanelSubsystem or UOverseerSubsystem did not start"));
			return;
		}
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("Terrain.Roofs")))
		{
			Var->Set(0, ECVF_SetByCode);
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 256;
		Options.Scenario = TEXT("Crashlanded");
		B->SetWorldOrigin(QuestsSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetSpeed(0);
		if (!Overseer()->EnterOverseerMode())
		{
			Fail(TEXT("The overseer camera did not start"));
			return;
		}
		if (AOverseerPawn* Pawn = Overseer()->GetOverseerPawn())
		{
			const colony::CellPos Home = SimOf()->stockpileCell() ? *SimOf()->stockpileCell() : colony::CellPos{128, 128, 0};
			Pawn->ResetView();
			Pawn->Zoom(2.0f);
			Pawn->FocusOn(B->SimToWorld(Home.x + 0.5f, Home.y + 0.5f, 0));
			Pawn->SnapCamera();
		}
		B->StepOnce();
		State->Wanderer = Offer("WandererAsks");
		State->Cache = Offer("SupplyCache");
		if (State->Wanderer == 0 || State->Cache == 0)
		{
			Fail(FString::Printf(TEXT("quests_setup: the offers did not come (wanderer %u, cache %u)"), State->Wanderer, State->Cache));
			return;
		}
		if (Quests()->CountOffered() != 2 || !Quests()->HasUnseenOffer())
		{
			Fail(FString::Printf(TEXT("quests_setup: the button counts %d offers (unseen %d), wanted 2 and unseen"), Quests()->CountOffered(), Quests()->HasUnseenOffer() ? 1 : 0));
		}
		if (!LogHas(TEXT("Quest offered")))
		{
			Fail(TEXT("quests_setup: the log does not say a quest was offered"));
		}
		Quests()->SetOpen(true);
		if (Quests()->HasUnseenOffer())
		{
			Fail(TEXT("quests_setup: opening the window did not mark the offers seen"));
		}
	};
	Setup.Verify = [=, this]()
	{
		const FQuestPanelStats& Stats = Quests()->GetStats();
		if (Stats.WindowFrames == 0)
		{
			Fail(TEXT("quests_setup: the quest window was never drawn (ImGui not usable)"));
		}
		if (Stats.OfferedRows != 2)
		{
			Fail(FString::Printf(TEXT("quests_setup: the window shows %d offers, wanted 2"), Stats.OfferedRows));
		}
		Notes.Add(FString::Printf(TEXT("quests_setup: offers %u (wanderer) and %u (supply cache)"), State->Wanderer, State->Cache));
	};
	Phases.Add(MoveTemp(Setup));

	// 2. Accept both: the cache's goods land on the map, the wanderer joins, and an answered offer can't be answered again.
	FPhase Accept;
	Accept.Name = TEXT("quests_accept");
	Accept.WarmupSeconds = 1.5f;
	Accept.MeasureSeconds = 1.0f;
	Accept.Setup = [=, this]()
	{
		UQuestPanelSubsystem* Q = Quests();
		if (State->Cache == 0 || !Q)
		{
			return;
		}
		const colony::QuestView* Cache = Q->FindQuest(State->Cache);
		for (const std::pair<std::string, int>& Reward : Cache ? Cache->rewards : std::vector<std::pair<std::string, int>>())
		{
			if (Reward.first == "Steel")
			{
				State->SteelReward = Reward.second;
			}
		}
		if (State->SteelReward <= 0)
		{
			Fail(TEXT("quests_accept: the supply cache offers no steel"));
		}
		State->SteelBefore = SimOf()->trade().colonyHas("Steel");
		State->ColonistsBefore = Colonists();
		if (!Q->Accept(State->Cache) || !Q->Accept(State->Wanderer))
		{
			Fail(TEXT("quests_accept: Accept sent nothing"));
			return;
		}
		if (Q->Accept(State->Cache) || Q->Decline(State->Wanderer))
		{
			Fail(TEXT("quests_accept: a quest that was already answered took another answer"));
		}
	};
	Accept.Verify = [=, this]()
	{
		const int32 Steel = SimOf()->trade().colonyHas("Steel");
		if (Steel != State->SteelBefore + State->SteelReward)
		{
			Fail(FString::Printf(TEXT("quests_accept: steel went from %d to %d, wanted +%d"), State->SteelBefore, Steel, State->SteelReward));
		}
		if (Colonists() != State->ColonistsBefore + 1)
		{
			Fail(FString::Printf(TEXT("quests_accept: colonists went from %d to %d, wanted +1"), State->ColonistsBefore, Colonists()));
		}
		if (StateOf(State->Cache) != 2 || StateOf(State->Wanderer) != 2)
		{
			Fail(FString::Printf(TEXT("quests_accept: the quests are in states %d and %d, wanted 2 (done)"), StateOf(State->Cache), StateOf(State->Wanderer)));
		}
		if (Quests()->GetOutcome(State->Cache) != TEXT("delivered") || !LogHas(TEXT("Quest done")))
		{
			Fail(FString::Printf(TEXT("quests_accept: the cache's outcome is '%s' and the log %s 'Quest done'"), *Quests()->GetOutcome(State->Cache), LogHas(TEXT("Quest done")) ? TEXT("has") : TEXT("lacks")));
		}
		if (Quests()->GetStats().FinishedRows != 2 || Quests()->GetStats().OfferedRows != 0)
		{
			Fail(FString::Printf(TEXT("quests_accept: the window shows %d offers and %d finished, wanted 0 and 2"), Quests()->GetStats().OfferedRows, Quests()->GetStats().FinishedRows));
		}
		Notes.Add(FString::Printf(TEXT("quests_accept: steel %d -> %d, colonists %d -> %d"), State->SteelBefore, Steel, State->ColonistsBefore, Colonists()));
	};
	Phases.Add(MoveTemp(Accept));

	// 3. Decline a second wanderer; a new cache is left waiting for the picture.
	FPhase Decline;
	Decline.Name = TEXT("quests_decline");
	Decline.WarmupSeconds = 1.5f;
	Decline.MeasureSeconds = 1.0f;
	Decline.Setup = [=, this]()
	{
		UQuestPanelSubsystem* Q = Quests();
		if (!Q || State->Cache == 0)
		{
			return;
		}
		State->Declined = Offer("WandererAsks");
		State->ColonistsBefore = Colonists();
		if (State->Declined == 0 || !Q->Decline(State->Declined))
		{
			Fail(TEXT("quests_decline: no second wanderer to decline"));
			return;
		}
		if (Offer("SupplyCache") == 0)
		{
			Fail(TEXT("quests_decline: a second supply cache was not offered"));
		}
	};
	Decline.Verify = [=, this]()
	{
		if (StateOf(State->Declined) != 4)
		{
			Fail(FString::Printf(TEXT("quests_decline: the declined quest is in state %d, wanted 4"), StateOf(State->Declined)));
		}
		if (Colonists() != State->ColonistsBefore)
		{
			Fail(TEXT("quests_decline: someone joined after a decline"));
		}
		const FQuestPanelStats& Stats = Quests()->GetStats();
		if (Stats.OfferedRows != 1 || Stats.FinishedRows != 3 || !LogHas(TEXT("Quest declined")))
		{
			Fail(FString::Printf(TEXT("quests_decline: the window shows %d offers and %d finished (wanted 1 and 3), log %s 'Quest declined'"), Stats.OfferedRows, Stats.FinishedRows, LogHas(TEXT("Quest declined")) ? TEXT("has") : TEXT("lacks")));
		}
		Notes.Add(FString::Printf(TEXT("quests_decline: %d commands sent by the quest panel"), Stats.CommandsSent));
	};
	Phases.Add(MoveTemp(Decline));

	// 4. The main story (docs/design/story.md): its first chapter with three steps and four Primer entries in the log book,
	// one of them opened; then the chapter is done and the next one stands in its place.
	const auto StoryCommand = [=, this](const char* Action, const char* Kind)
	{
		colony::QuestCommand Command;
		Command.action = Action;
		Command.kind = Kind;
		Bridge()->Submit(std::move(Command));
		Bridge()->StepOnce();
	};
	FPhase Story;
	Story.Name = TEXT("quests_story");
	Story.WarmupSeconds = 1.5f;
	Story.MeasureSeconds = 1.0f;
	Story.Setup = [=, this]()
	{
		if (!Quests() || !SimOf())
		{
			return;
		}
		StoryCommand("beginStory", "Story_PlaceToStand");
		Quests()->OpenLog("Primer_ColdPrimer");
	};
	Story.Verify = [=, this]()
	{
		const colony::QuestView* Chapter = Quests()->GetChapter();
		const FQuestPanelStats& Stats = Quests()->GetStats();
		if (!Chapter || Chapter->chapter != 1 || Stats.StorySteps != 3 || Stats.LogRows != 4)
		{
			Fail(FString::Printf(TEXT("quests_story: chapter %d with %d steps and %d log entries drawn, wanted 1, 3 and 4"), Chapter ? Chapter->chapter : 0, Stats.StorySteps, Stats.LogRows));
		}
		if (Quests()->CountUnreadLogs() != 3)
		{
			Fail(FString::Printf(TEXT("quests_story: %d entries unread after opening one of four, wanted 3"), Quests()->CountUnreadLogs()));
		}
	};
	Phases.Add(MoveTemp(Story));

	FPhase Chapter;
	Chapter.Name = TEXT("quests_chapter");
	Chapter.WarmupSeconds = 1.5f;
	Chapter.MeasureSeconds = 1.0f;
	Chapter.Setup = [=, this]()
	{
		if (Quests() && SimOf())
		{
			StoryCommand("advanceStory", "");
			Bridge()->StepOnce();
		}
	};
	Chapter.Verify = [=, this]()
	{
		const colony::QuestView* Open = Quests()->GetChapter();
		if (!Open || Open->chapter != 2 || Quests()->GetStats().StorySteps != 1)
		{
			Fail(FString::Printf(TEXT("quests_chapter: chapter %d with %d steps drawn after the first was done, wanted 2 and 1"), Open ? Open->chapter : 0, Quests()->GetStats().StorySteps));
		}
	};
	Phases.Add(MoveTemp(Chapter));

	// 5. The small overseer map: drawn, with a mark on the wreck the story's second chapter is about.
	FPhase SmallMap;
	SmallMap.Name = TEXT("quests_map");
	SmallMap.WarmupSeconds = 1.5f;
	SmallMap.MeasureSeconds = 1.0f;
	SmallMap.Setup = [=, this]()
	{
		if (Quests())
		{
			Quests()->SetOpen(false);  // the picture shows the map
		}
	};
	SmallMap.Verify = [=, this]()
	{
		UOverseerMapSubsystem* Map = GetWorld()->GetSubsystem<UOverseerMapSubsystem>();
		if (!Map || Map->GetStats().Frames == 0 || Map->GetStats().PicturesMade == 0)
		{
			Fail(TEXT("quests_map: the small map was never drawn"));
			return;
		}
		if (Map->GetStats().PlaceMarks < 1 || Map->GetStats().PeopleDots < 1)
		{
			Fail(FString::Printf(TEXT("quests_map: %d places and %d people on the small map, wanted at least 1 of each"), Map->GetStats().PlaceMarks, Map->GetStats().PeopleDots));
		}
		AOverseerPawn* Pawn = Overseer()->GetOverseerPawn();
		const FVector Before = Pawn ? Pawn->GetFocus() : FVector::ZeroVector;
		if (!Map->LookAt(40.0f, 40.0f) || !Pawn || FVector::Dist2D(Before, Pawn->GetFocus()) < 100.0)
		{
			Fail(TEXT("quests_map: a click on the small map did not move the camera"));
		}
	};
	SmallMap.Ready = [this]()
	{
		const UOverseerMapSubsystem* Map = GetWorld()->GetSubsystem<UOverseerMapSubsystem>();
		return Map && Map->GetStats().Frames > 0 && Map->GetStats().PicturesMade > 0;
	};
	Phases.Add(MoveTemp(SmallMap));

	// The list on the right side: the story's chapter stands in it with its steps, and hiding it empties it. (Before the errand:
	// that starts a game of its own, where the story isn't under way.)
	const TSharedRef<int32> Frames = MakeShared<int32>(0);
	FPhase List;
	List.Name = TEXT("quests_list");
	List.WarmupSeconds = 1.0f;
	List.MeasureSeconds = 0.5f;
	List.Setup = [=, this]()
	{
		Quests()->SetTuning(false);
		Quests()->SetOpen(false);
		Quests()->SetListShown(true);
		*Frames = Quests()->GetStats().TrackerFrames;
	};
	List.Verify = [=, this]()
	{
		const FQuestPanelStats& Drawn = Quests()->GetStats();
		if (Drawn.TrackerFrames <= *Frames || Drawn.ListQuests != Quests()->CountActive() || (Quests()->GetChapter() && Drawn.ListSteps < 1))
		{
			Fail(FString::Printf(TEXT("quests_list: %d quests and %d steps in the list for %d under way"), Drawn.ListQuests, Drawn.ListSteps, Quests()->CountActive()));
		}
	};
	Phases.Add(MoveTemp(List));

	FPhase Hidden;
	Hidden.Name = TEXT("quests_list_hidden");
	Hidden.WarmupSeconds = 1.0f;
	Hidden.MeasureSeconds = 0.5f;
	Hidden.Setup = [=, this]() { Quests()->SetListShown(false); };
	Hidden.Verify = [=, this]()
	{
		if (Quests()->GetStats().ListQuests != 0)
		{
			Fail(TEXT("quests_list_hidden: the list still shows quests"));
		}
		Quests()->SetListShown(true);
	};
	Phases.Add(MoveTemp(Hidden));

	// 5b. Step by step through the story to the first call somebody has to take: the window offers to take it, and what was won is among
	// the quest items.
	FPhase Call;
	Call.Name = TEXT("quests_call");
	Call.WarmupSeconds = 1.5f;
	Call.MeasureSeconds = 1.0f;
	Call.Setup = [=, this]()
	{
		if (!Quests() || !SimOf())
		{
			return;
		}
		Quests()->SetOpen(true);
		for (int32 I = 0; I < 80; ++I)
		{
			const colony::QuestView* Open = Quests()->GetChapter();
			if (Open && Open->chapter == 4 && !Open->scene.empty())
			{
				return;
			}
			StoryCommand("advanceStep", "");
			Bridge()->StepOnce();
		}
	};
	Call.Verify = [=, this]()
	{
		const colony::QuestView* Open = Quests()->GetChapter();
		if (!Open || Open->chapter != 4 || Open->scene.empty() || Quests()->GetStats().CallFrames == 0)
		{
			Fail(FString::Printf(TEXT("quests_call: chapter %d, a call %s, offered in %d frames"), Open ? Open->chapter : 0,
				Open && !Open->scene.empty() ? TEXT("is waiting") : TEXT("is not waiting"), Quests()->GetStats().CallFrames));
		}
		if (Bridge()->GetCurrentSnapshot().questItems.empty())
		{
			Fail(TEXT("quests_call: the head is not among the quest items"));
		}
	};
	Phases.Add(MoveTemp(Call));

	// 6. A quest that uses the world (docs/design/world-quests.md), in a game with one: offered, taken, its place marked, and
	// the choice that ends it answered by its button.
	FPhase Errand;
	Errand.Name = TEXT("quests_errand");
	Errand.WarmupSeconds = 2.0f;
	Errand.MeasureSeconds = 1.0f;
	Errand.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !Quests())
		{
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 256;
		Options.Scenario = TEXT("Crashlanded");
		Options.bWorld = true;
		if (!B->StartSim(Options))
		{
			Fail(TEXT("quests_errand: the game with a world did not start"));
			return;
		}
		B->SetSpeed(0);
		Overseer()->EnterOverseerMode();
		colony::Sim* Sim = const_cast<colony::Sim*>(B->GetColonySim());
		colony::QuestSystemState& Kept = Sim->quests().state();
		// Drawn like an offer, whatever the day: the narrator waits a few days before it makes one.
		colony::Quest Made;
		Made.id = Kept.next++;
		Made.kind = "Errand_Hunt";
		Made.expiresAt = Sim->time().seconds + 100000;
		std::string Error;
		colony::ErrandSystem Draws(*Sim);
		if (!Draws.draw(Made, *Sim->defs().find("Quests", Made.kind), nullptr, Error))
		{
			Fail(FString::Printf(TEXT("quests_errand: no offer: %s"), UTF8_TO_TCHAR(Error.c_str())));
			return;
		}
		Made.errand.twist.clear();
		State->Errand = Made.id;
		Kept.quests.push_back(MoveTemp(Made));
		B->StepOnce();
		Quests()->SetOpen(true);
		if (!Quests()->Accept(State->Errand))
		{
			Fail(TEXT("quests_errand: the offer could not be accepted"));
			return;
		}
		for (colony::Quest& Quest : Kept.quests)
		{
			if (Quest.id == State->Errand && !Quest.stepsDone.empty())
			{
				Quest.stepsDone[0] = 1;  // as if the place had been cleared
			}
		}
		for (int32 Step = 0; Step < 12; ++Step)
		{
			B->StepOnce();
		}
	};
	Errand.Verify = [=, this]()
	{
		const colony::QuestView* Quest = Quests()->FindQuest(State->Errand);
		const FQuestPanelStats& Stats = Quests()->GetStats();
		if (!Quest || Quest->steps.empty() || Quest->options.size() < 2 || Stats.ChoiceRows != static_cast<int32>(Quest->options.size()))
		{
			Fail(FString::Printf(TEXT("quests_errand: %d steps, %d choices, %d drawn"), Quest ? static_cast<int32>(Quest->steps.size()) : -1,
				Quest ? static_cast<int32>(Quest->options.size()) : -1, Stats.ChoiceRows));
			return;
		}
		if (Stats.PlaceRows < 1 || Bridge()->GetCurrentSnapshot().knownPlaces.empty())
		{
			Fail(TEXT("quests_errand: the place is not in the list of places you know"));
		}
		const std::string First = Quest->options.front().id;
		if (!Quests()->Choose(State->Errand, First) || StateOf(State->Errand) != 2)
		{
			Fail(FString::Printf(TEXT("quests_errand: the quest is in state %d after the choice, wanted 2 (done)"), StateOf(State->Errand)));
		}
		Notes.Add(FString::Printf(TEXT("quests_errand: %d places listed, %d choices drawn"), Stats.PlaceRows, Stats.ChoiceRows));
	};
	Phases.Add(MoveTemp(Errand));

	// 7. The menu that tunes side quests: drawn, a knob turned is in force in the sim, the text goes out and in, an offer asked for comes.
	FPhase Tune;
	Tune.Name = TEXT("quests_tune");
	Tune.WarmupSeconds = 1.5f;
	Tune.MeasureSeconds = 1.0f;
	Tune.Setup = [=, this]()
	{
		UQuestTuningSubsystem* Menu = GetWorld()->GetSubsystem<UQuestTuningSubsystem>();
		if (!Menu || !Quests() || !Bridge()->GetColonySim())
		{
			Fail(TEXT("quests_tune: no tuning menu or no game"));
			return;
		}
		Quests()->SetOpen(true);
		Quests()->SetTuning(true);
		const colony::QuestSystem& Kept = Bridge()->GetColonySim()->quests();
		if (!Menu->SetKnob("enemies.factor", 2.0f) || Kept.tuned("enemies.factor") != 2.0f || Menu->SetKnob("nonsense", 1.0f))
		{
			Fail(TEXT("quests_tune: a turned knob is not in force"));
		}
		const FString Text = Menu->GetText();
		Menu->ResetAll();
		const bool bNormal = Kept.tuned("enemies.factor") == 1.0f && Menu->CountChanged() == 0;
		if (!bNormal || !Menu->SetText(Text) || Kept.tuned("enemies.factor") != 2.0f)
		{
			Fail(TEXT("quests_tune: the settings did not go back to normal and in again from their text"));
		}
		const float Usual = Bridge()->GetColonySim()->raids().threat(false).difficulty;
		if (!Menu->SetPreset("Brutal") || Bridge()->GetColonySim()->raids().threat(false).difficulty <= Usual || !Menu->SetPreset("Normal"))
		{
			Fail(TEXT("quests_tune: the Brutal preset does not make raids harder"));
		}
		const int32 Before = Quests()->CountOffered();
		Menu->OfferNow("Errand_Hunt");
		if (Quests()->CountOffered() != Before + 1)
		{
			Fail(TEXT("quests_tune: Offer now brought no offer"));
		}
	};
	Tune.Verify = [=, this]()
	{
		const UQuestTuningSubsystem* Menu = GetWorld()->GetSubsystem<UQuestTuningSubsystem>();
		if (!Menu || Menu->GetStats().Rows < 5)
		{
			Fail(FString::Printf(TEXT("quests_tune: %d settings drawn, wanted at least 5"), Menu ? Menu->GetStats().Rows : -1));
		}
	};
	Phases.Add(MoveTemp(Tune));
}
