#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Events.h"
#include "ColonySim/Snapshot.h"

#include <string>

#include "QuestPanelSubsystem.generated.h"

class USimSubsystem;

/** What the quest panel drew and did (smoke test `quests`). */
struct FQuestPanelStats
{
	int32 WindowFrames = 0;
	/** Quest rows drawn in the last frame the window was open, by section. */
	int32 OfferedRows = 0;
	int32 ActiveRows = 0;
	int32 FinishedRows = 0;
	/** The main story: steps of the chapter under way and log book entries drawn in the last frame the window was open. */
	int32 StorySteps = 0;
	int32 LogRows = 0;
	/** Quests that use the world: answers offered and places listed in the last frame the window was open. */
	int32 ChoiceRows = 0;
	/** Frames the box with the answers stood in the walking view. */
	int32 AskedFrames = 0;
	int32 PlaceRows = 0;
	/** Frames the list on the right side (in either view), the walking view's marker over the place, and a page just found were drawn. */
	int32 TrackerFrames = 0;
	/** Quests and steps in the list on the right side in the last frame. */
	int32 ListQuests = 0;
	int32 ListSteps = 0;
	int32 ListHeadings = 0;  // "Main quest" and "Side quests", as far as there are any
	int32 MarkerFrames = 0;
	int32 PageFrames = 0;
	/** Frames the window offered to take a call of the story's. */
	int32 CallFrames = 0;
	/** Commands the panel sent since the sim started. */
	int32 CommandsSent = 0;
};

/**
 * The quest window (docs/design/panels.md "Quests", sim side docs/design/quests.md), ImGui, all through USimSubsystem:
 *
 * - A Quests button in the panels' menu row (UPanelsSubsystem draws it) shows how many offers wait, amber while one has
 *   not been seen yet.
 * - The window lists the offers waiting for an answer (what is asked, the def's text, who comes, the raid's size, the
 *   rewards and how long the offer stays open) with Accept and Decline (QuestCommand), the quests under way (when the
 *   raid comes, how long is left), and the finished ones, newest first, with how they ended.
 * - The panels' message log says when a quest is offered, answered and ended (UPanelsSubsystem::OnSimEvent).
 *
 * The main story (docs/design/story.md) comes first in the window: the chapter under way with its steps ticked off, where its
 * place is and how far, and the log book of everything written that was found. The quests under way
 * stand in a list on the right side in both views, which a key or its heading hides; in the walking view the place is marked in the world with its distance, and a page just found is shown to read.
 *
 * Quests that use the world (docs/design/world-quests.md) show who asks, their steps, and, when one waits for an answer, the
 * question with a button for each choice and what comes of it. Under them, Places you know lists every place on the maps
 * (UOverseerMapSubsystem and the world map mark them) with a button to look at it and, once cleared, one to make it yours.
 *
 * The window only draws while the overseer view is the one in use. Console: Quests.UI 0|1, Quests.Open.
 */
UCLASS()
class RIM3D_API UQuestPanelSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	bool IsOpen() const { return bOpen; }
	/** The list on the right side, shown or hidden (key ERim3DAction::QuestList, or its heading); the choice is kept. */
	bool IsListShown() const { return bListShown; }
	void SetListShown(bool bShown);
	/** Opening the window marks every offer as seen. */
	void SetOpen(bool bInOpen);
	void SetTuning(bool bInTuning) { bTuning = bInTuning; }

	// ---- What a click does (the window calls these; the smoke test calls them too) --------------
	/** Sends QuestCommand "accept" / "decline". False (nothing sent) if the quest is not an offer waiting for an answer. */
	bool Accept(uint32 Quest);
	bool Decline(uint32 Quest);
	/** Answers the choice a quest waits for (an option's id) / gives an accepted one up. False if it can't be. */
	bool Choose(uint32 Quest, const std::string& Option);
	/**
	 * Walking, standing before somebody of the story who asks something (docs/design/story.md "In the city"): a box with the
	 * answers is up. The wheel or the arrow keys pick one, the interact key gives it (UHandsOnSubsystem).
	 */
	bool IsAsked() const { return AskedQuest != 0; }
	void PickAnswer(int32 By);
	/** Gives the picked answer; if it can't be given, false and why. */
	bool GiveAnswer(FString& OutWhyNot);
	bool Abandon(uint32 Quest);
	/** "Start now": the quest is under way from here on, and no event comes on top of it. False if it can't be. */
	bool Start(uint32 Quest);
	/** Makes a cleared place the colony's own; false (nothing sent) if this one can't be. */
	bool Claim(const colony::KnownPlaceView& Place);
	/** A quest waits for a choice. */
	bool HasChoice() const;

	/** Offers waiting for an answer / quests under way, from the snapshot. */
	int32 CountOffered() const;
	int32 CountActive() const;
	/** An offer came since the window was last open. */
	bool HasUnseenOffer() const { return bUnseenOffer; }
	/** How a finished quest ended, from its last event ("the raid is over", "the refugees died"); empty if not heard. */
	FString GetOutcome(uint32 Quest) const;
	/** The quest in the snapshot; nullptr if there is none. */
	const colony::QuestView* FindQuest(uint32 Quest) const;

	/** The story chapter under way; nullptr when there is none. */
	const colony::QuestView* GetChapter() const;
	/** Log book entries not opened yet. */
	int32 CountUnreadLogs() const;
	/** Opens an entry of the log book (a StoryLogs defName; empty closes it) and tells the sim it was read. */
	void OpenLog(const std::string& Name);

	const FQuestPanelStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	USimSubsystem* GetBridge() const;
	bool IsOverseerActive() const;
	void Submit(colony::Command Command);
	void OnSimEvent(const colony::Event& Event);
	void SyncWithSim();
	void ResetForNewSim();

	void DrawWindow(USimSubsystem& Bridge);
	/** Puts the chapter's place on the world map (UTravelPanelSubsystem, when it is in the build). */
	void MarkPlaces();
	/** The chapter under way at the top of the window, and the log book. */
	void DrawStory(USimSubsystem& Bridge, float Scale);
	void DrawLogBook(USimSubsystem& Bridge, float Scale);
	/** The walking view: the open steps, the marker over the place, and the page just found. */
	void DrawWalking(USimSubsystem& Bridge, float DeltaTime);
	void DrawMarker(const USimSubsystem& Bridge, const colony::QuestView& Chapter, float Scale);
	void DrawPlaceMarker(const USimSubsystem& Bridge, const std::string& Name, float X, float Y, float Radius, float Scale);
	/** "120 m away", "3 tiles away on the world map"; empty if the story has no place now. */
	FString WhereIs(const USimSubsystem& Bridge, const colony::QuestView& Chapter) const;
	void DrawQuest(USimSubsystem& Bridge, const colony::QuestView& Quest, float Scale);
	void DrawChoices(const colony::QuestView& Quest, float Scale);
	/** The box with the answers in the walking view; clears AskedQuest when nobody asks. */
	void DrawAsked(const colony::QuestView* Chapter, float Scale);
	void DrawErrand(const colony::QuestView& Quest, int64 Now, float Scale);
	void DrawPlaces(USimSubsystem& Bridge, float Scale);
	/** The button "Start now", or that the quest is under way. */
	void DrawStart(const colony::QuestView& Quest);
	void DrawCall(const colony::QuestView& Quest);
	/** The list down the right side, in both views: every quest under way with its steps. */
	void DrawList(USimSubsystem& Bridge, bool bWalking);
	void DrawListQuest(const USimSubsystem& Bridge, const colony::QuestView& Quest, float Scale);

	bool bOpen = false;
	bool bListShown = true;
	/** The window shows the tuning menu (UQuestTuningSubsystem) in place of the quests. */
	bool bTuning = false;
	bool bUnseenOffer = false;
	TMap<uint32, FString> Outcomes;
	/** The log book entry open in the window, and the page shown in the walking view with the seconds it has left. */
	std::string OpenLogName;
	std::string PageName;
	float PageLeft = 0.0f;
	/** The places last handed to the world map, as one text to compare with. */
	FString MarkedPlaces;
	/** The quest whose Give up button was pressed once; the second press does it. */
	uint32 GivingUp = 0;
	int32 ContentGeneration = -1;
	/** The story chapter whose question stands on the screen in the walking view (0: none), and the answer picked in it. */
	uint32 AskedQuest = 0;
	std::string AskedText;
	int32 AskedPick = 0;

	FDelegateHandle EventHandle;
	TWeakObjectPtr<USimSubsystem> EventSource;

	FQuestPanelStats Stats;
};
