#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Departments.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"
#include "CreatorPeople.h"

#include <string>
#include <vector>

#include "ColonyHudSubsystem.generated.h"

class ACameraActor;
class APointLight;
class ATitleStage;

class AActor;
class USceneCaptureComponent2D;
class UStaticMeshComponent;
class ASimPawnActor;
class USimSubsystem;
class UTexture;
class UTextureRenderTarget2D;
class UTexture2D;
struct ImGuiViewport;
namespace colony
{
class DefDatabase;
class Sim;
struct Colonist;
struct ColonyReport;
struct Department;
struct DevEventInfo;
}

/** The tabs of the bottom bar, left to right (docs/design/ui-layout.md). */
enum class EHudTab : uint8
{
	None,
	Build,
	Work,
	Schedule,
	Assign,
	Animals,
	Mechs,
	Wildlife,
	Research,
	Quests,
	World,
	Inventory,
	/** Saved blueprints (UBlueprintSubsystem draws its box; sneed 2026-12-05). */
	Blueprint,
	/** Departments, stock targets and what is short, idle or stuck (docs/design/departments.md). Shows from eight people on. */
	Colony,
	/** Your own character's full-screen profile (UCharacterProfileSubsystem; sneed 2026-12-22). */
	Character,
	/** Your own mounts, and what else you could ride (UMountCallSubsystem; sneed 2026-12-27). */
	Mounts,
	Count
};

/** The manager windows opened from the Assign tab (ColonyHudScreens.cpp), one at a time. */
enum class EHudScreen : uint8
{
	None,
	Outfits,
	Areas,
	Medical,
	Prisoners,
	Drugs,
	/** Who does what when the alarm sounds (UDefensePanelSubsystem draws it). */
	Defence,
};

/** What the overseer's screen drew (smoke test `hud`). */
struct FHudStats
{
	int32 BarFrames = 0;
	int32 TabWindowFrames = 0;
	int32 HoverFrames = 0;
	int32 InfoFrames = 0;
	int32 SettingsFrames = 0;
	int32 MugshotsMade = 0;
	int32 CommandsSent = 0;
	int32 ScreenFrames = 0;
	int32 MainMenuFrames = 0;
	int32 LessonFrames = 0;
};

/**
 * The overseer's screen layout (docs/design/ui-layout.md), ImGui:
 *
 * - The bottom bar, full width: Build, Work, Schedule, Assign, Animals, Mechs, Wildlife, Research, Quests, World, Storage (EHudTab::Inventory), Blueprint, Character;
 *   at the far right the speed buttons, Factions (F10 opens the game menu, which holds Tutorial and Keys). A click opens a tab's window above the bar,
 *   a second click closes it; the open tab stays lit. Build, Work, Schedule, Quests and World are drawn by the subsystems
 *   that already had them (Orders, Panels, QuestPanel, WorldScreen); this one opens and closes them and draws the rest.
 * - The date, time, weather and the level looked at, just above the bar's right end.
 * - Bottom left, nothing selected and no Build menu: what the cursor is over (ground, walk speed, fertility, light).
 * - The info window ("i" on the selected panel): Basics and the rest on the left, the description on the right.
 * - Pinned resources (a star in the Inventory tab; silver by default), under the colonist bar.
 * - Colonist mugshots for the colonist bar: a face picture per colonist, made once and remade when their clothes change.
 * - Settings, from Menu, with pages down the left (Game, Display, Sound, Feel, Controls); other code adds pages.
 *
 * Console: Hud.UI 0|1, Hud.Tab <name>, UI.TextSize 0|1.
 */
UCLASS()
class RIM3D_API UColonyHudSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	// ---- Tabs ---------------------------------------------------------------------------------
	/** The tab whose window is open now, read from the subsystems that draw them. */
	EHudTab GetOpenTab() const;
	/** Opens a tab (closing the others), or closes it if it is open. */
	void ToggleTab(EHudTab Tab);
	void OpenTab(EHudTab Tab);
	void CloseTabs();
	static const TCHAR* TabLabel(EHudTab Tab);

	// ---- Settings -----------------------------------------------------------------------------
	/** Adds a page to the Settings window (or replaces one of that name). `Draw` draws the page's widgets inside the window. */
	void AddSettingsPage(const FString& Name, TFunction<void(float Scale)> Draw);
	void OpenSettingsPage(const FString& Name);
	bool IsSettingsOpen() const { return bSettingsOpen; }
	void SetSettingsOpen(bool bOpen) { bSettingsOpen = bOpen; }

	// ---- The info window ----------------------------------------------------------------------
	void OpenInfo(colony::Entity Thing) { InfoThing = Thing; }
	void CloseInfo() { InfoThing = colony::kNoEntity; }
	colony::Entity GetInfoThing() const { return InfoThing; }

	// ---- Manager windows (Outfits, Areas, Medical, Prisoners) ----------------------------------
	void OpenScreen(EHudScreen Screen) { OpenedScreen = Screen; }
	/** The Drugs window on one colonist (docs/design/workshop-screen.md "Drug policies"). */
	void OpenDrugs(colony::Entity Pawn);
	/** Gives a colonist another one's drug policy, with that one's own changes. */
	bool CopyDrugPolicy(colony::Entity From, colony::Entity To);
	EHudScreen GetOpenScreen() const { return OpenedScreen; }

	// ---- The main menu (new colony, load, settings, quit) ------------------------------------
	/** Shown at launch when the game was started without a scenario (not in smoke tests), and from Menu > New colony. */
	/** Also settles the launch check (a smoke test opening the menu keeps it open). */
	void SetMainMenuOpen(bool bOpen) { bMainMenuOpen = bOpen; bMainMenuChecked = true; MainMenuOpenedFrame = GFrameCounter; }
	bool IsMainMenuOpen() const { return bMainMenuOpen; }

	// ---- The game menu (F10, sneed 2026-12-03) ----------------------------------------------
	/** The menu in the middle of the screen over a game in progress: back, save, load, settings, message log, tutorial,
	 *  keys, developer options, main menu (back to the title screen), quit. Opening it pauses the game; closing it puts
	 *  back the speed it had (pause included). F10 opens and closes it, Esc goes back. */
	void SetGameMenuOpen(bool bOpen);
	bool IsGameMenuOpen() const { return bGameMenuOpen; }
	/** The open game menu's page (smoke tests). */
	void SetGameMenuPageForTest(int32 Page) { GameMenuPage = Page; }
	/** Open, or closed this frame or the last (the Esc that closed it opens nothing else). */
	bool IsGameMenuBusy() const { return bGameMenuOpen || GFrameCounter <= GameMenuClosedFrame + 1; }
	/** Leaves the game for the title screen (the level loads again with a plain start). */
	void ReturnToTitle();
	// God mode for testing (docs/design/god-mode.md): on or off, and a vehicle spawned beside the player while it is on.
	void ToggleGodMode();
	void SpawnGodVehicle(const FString& DefName);
	// Developer travel (docs/design/dev-travel.md, ColonyHudDevTravel.cpp): the main character to a world tile at once, under 0
	// home; closes the menu, the world map and the build screen when it worked. Why not is kept for the travel page.
	bool DevTravelTo(int32 Tile);
	// Fast travel (docs/design/fast-travel.md): the main character to a TravelPoint at once, 0 the colony, with the same screens
	// closed. False when the game refused, `WhyNot` in plain words.
	bool FastTravelTo(uint32 Point, FString& WhyNot);
	// Spawn an event (docs/design/dev-events.md, ColonyHudDevEvents.cpp): the page, the event picked on it (a DevEventInfo key),
	// that one now with what is chosen (false: GetDevEventSaid says why not), and away with one (its id, the top bit set for the
	// colony's own) or with all of them (0), or with every enemy on the viewed map.
	void OpenDevEvents();
	void PickDevEvent(const FString& Key);
	bool FireDevEvent();
	void ClearDevEvents(uint32 Only);
	void ClearDevEnemies();
	/** Any weapon with its ammo (docs/design/god-mode.md, ColonyHudDevWeapons.cpp): the page, and one (a Things defName) into the
	 *  hands of the person you control. */
	void OpenDevWeapons();
	void GiveDevWeapon(const FString& DefName);
	const FString& GetDevEventSaid() const { return DevEventSaid; }
	/** A twister (false) or a cyclone set down where the player looks, as the storm sliders say, off at once and the way they look. */
	bool MakeDevStorm(bool bWide);
	void SetDevStormForTest(float Core, float Peak, float Travel) { DevStormCore = Core; DevStormPeak = Peak; DevStormTravel = Travel; }
	/** The volcano wakes up, or (true) the ground cracks open where the player looks, as the lava sliders say. */
	bool MakeDevLava(bool bFissure);
	void SetDevLavaForTest(float Power, float Rate) { DevLavaPower = Power; DevLavaRate = Rate; }
	void SetDevEventChoicesForTest(const FString& Faction, const FString& Way, int32 Place)
	{
		DevEventFaction = Faction;
		DevEventWay = Way;
		DevEventPlace = Place;
	}
	/** "Can't be hurt" (true) or "Nobody turns hostile" (false), switched over. */
	void ToggleDevOption(bool bSafe);
	/** A new colony made for the character screens and not landed yet (its map is only the screens' backdrop). */
	bool IsPregameColony() const { return bPregameColony; }
	/** The frame SetMainMenuOpen was last called: the Esc that opened the menu doesn't close it again that frame. */
	uint64 MainMenuOpenedFrame = 0;
	/** The main menu's page: 0 title, 1 scenario, 2 load, 3 people (docs/design/new-game.md). For the smoke test. */
	int32 GetMainMenuPage() const { return MainMenuPage; }
	void SetMainMenuPageForTest(int32 Page) { MainMenuPage = Page; }
	/** True while the title's own camera circles the backdrop map (smoke tests). */
	bool HasTitleCamera() const { return TitleCamera.IsValid(); }
	/** The title's starship stage (ATitleStage) while it stands, else null (smoke tests). */
	const ATitleStage* GetTitleStage() const;
	/** The new game's seed and map size, and the people page's picked colonist and tab (smoke test `newgame`). */
	void SetNewGameForTest(int32 Seed, int32 MapSize) { NewSeed = Seed; NewMapSize = MapSize; }
	/** Slot 0 opens "You", another slot "Your companions" on that stranger; Tab 0 traits, 1 looks. */
	void SetPeopleForTest(int32 Selected, int32 Tab) { PeopleSelected = Selected; PeopleTab = Tab; MainMenuPage = Selected == 0 ? 3 : 4; }
	void SetPeopleClothesForTest(bool bOn) { bPeopleClothes = bOn; }
	void SetPeopleSpinForTest(float Rate) { PeopleSpinRate = Rate; }
	/** The expression viewer as the player sets it: which expression and whether its tick box is on. */
	void SetPeopleExpressionForTest(int32 Index, bool bOn) { PeopleExpression = Index; bPeopleExpressionOn = bOn; }
	/** The right-button orbit of the character screen's camera, degrees round the body (smoke test). */
	void SetPeopleOrbitForTest(float Degrees) { PeopleOrbit = Degrees; }
	void SetPeopleDistanceForTest(float Centimetres) { PeopleDistance = Centimetres; }
	/** The camera's aim height as a share of the body's half height above its middle (-1 .. 1); below -5 the usual aim. */
	void SetPeopleFocusForTest(float Share) { PeopleFocusForTest = Share; }
	/** Aims the character screen's camera at one bone, from this pitch (down is negative); NAME_None: the usual aim again. */
	void SetPeopleBoneForTest(FName Bone, float Pitch) { PeopleBoneForTest = Bone; PeoplePitch = PeopleBonePitchForTest = Pitch; }
	/** How far over that bone to look (the eyes stand 3 to 4 cm over the head's). */
	void SetPeopleLiftForTest(float Centimetres) { PeopleLiftForTest = Centimetres; }
	void SubmitPeopleLookForTest(colony::Entity Pawn, int32 Slot, const CreatorPeople::FLook& Look) { SubmitPeopleLook(Pawn, Slot, Look); }
	/** Start on the people page, as the button does. */
	void LandColonyForTest();

	// ---- The learning helper (lessons at the top right) -----------------------------------------
	bool AreLessonsOn() const { return bLessonsOn; }
	static int32 CountLessons();
	/** Smoke tests: turns the helper on or off and, with bForget, forgets the lessons learned, saving neither. */
	void SetLessonsForTest(bool bOn, bool bForget)
	{
		bLessonsOn = bOn;
		if (bForget)
		{
			LearnedLessons.Reset();
		}
	}
	/** Starts a new colony with the main menu's choices (scenario, narrator, difficulty, seed); the site is the scenario
	 *  biome's unless bPickSite, which opens the world map to pick one. Always on the one home world at its fixed start
	 *  (docs/design/start-location.md) unless "A random world" is ticked. True if the sim started. */
	bool StartNewColony(bool bPickSite);

	// ---- Pinned resources ---------------------------------------------------------------------
	bool IsPinned(const FString& DefName) const { return Pinned.Contains(DefName); }
	void TogglePin(const FString& DefName);
	/** Draws the pinned resources and their counts on the map, one line (inside an open window). False if none are pinned. */
	bool DrawPinnedResources(USimSubsystem& Bridge);

	// ---- Mugshots -----------------------------------------------------------------------------
	/** The colonist's face picture, or null until it has been made. */
	UTexture* GetMugshot(colony::Entity Pawn) const;
	/** The same picture in black and white, for a colonist who died (made once, from the last colour picture). */
	UTexture* GetMugshotGrey(colony::Entity Pawn);
	/** Takes every colonist's picture again; the old ones stay up meanwhile (console Hud.RetakeMugshots; smoke test `hud`). */
	void RetakeMugshots();
	/** Writes every mugshot as <Dir>/<name>.png (console Hud.SaveMugshots; smoke test `hud`). Returns how many. */
	int32 SaveMugshots(const FString& Dir);
	/** A picture is being taken now, or one is still due. */
	bool IsMugshotBusy() const { return MugshotJobKey != 0 || bMugshotsDue; }
	int32 GetMugshotCount() const;
	/** What is not alike in the pictures (none yet, a head not measured, another backdrop or light); empty when all are. */
	FString CheckMugshots() const;

	// ---- Work groups (the Work tab) -----------------------------------------------------------
	/** Puts a colonist in a work group (SetWorkGroupCommand); an empty name takes it out. */
	bool SetWorkGroup(colony::Entity Pawn, const FString& Group);
	/** Auto assign for one person, and taking back the last one (DepartmentCommand). */
	void AutoAssignOne(colony::Entity Pawn);
	void UndoAutoAssign();
	/** The auto assign page, drawn inside the open window. */
	void DrawAutoAssign(const colony::Sim& Sim, float Scale);
	/** The Feasts page (ColonyHudGatherings.cpp). */
	void DrawFeastsPage(const colony::Sim& Sim, float Scale);

	// ---- State for tests ----------------------------------------------------------------------
	const FHudStats& GetStats() const { return Stats; }
	/** Where the bar drew the button with this label last frame, in ImGui pixels. */
	bool GetButtonRect(const FString& Label, FBox2D& Out) const;
	/** The cell under the cursor last frame (the hover readout), if any. */
	bool GetHoverCell(colony::CellPos& Out) const
	{
		Out = HoverCell;
		return bHasHoverCell;
	}

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FSettingsPage
	{
		FString Name;
		TFunction<void(float)> Draw;
	};

	struct FMugshot
	{
		TObjectPtr<UTextureRenderTarget2D> Target;
		/** Black and white, once dead (GetMugshotGrey). */
		TObjectPtr<UTexture2D> Grey;
		/** The look and clothes it was taken of (MugSignature). */
		uint64 Signature = 0;
		/** The look it should have now, and since when (real time): a new picture waits until the look holds still. */
		uint64 Wanted = 0;
		double WantedSince = 0.0;
		/** Real time before which a picture that came out blank is not tried again. */
		double RetryAt = 0.0;
		int32 Failures = 0;
		/** Framed by the head as drawn (always, but in a cooked build). */
		bool bMeasured = false;
	};

	USimSubsystem* GetBridge() const;
	bool IsOverseerActive() const;
	void Submit(colony::Command Command);

	void DrawHud(USimSubsystem& Bridge);
	void DrawBar(USimSubsystem& Bridge, float Scale);
	void DrawDateBox(USimSubsystem& Bridge, float Scale);
	void DrawGameMenu(USimSubsystem& Bridge);
	/** Developer options: the two switches and the way to the travel page; and that page (ColonyHudDevTravel.cpp). */
	bool DevRow(const TCHAR* Label, float Width, bool bActive = false);
	void DrawDevSwitches(float Width);
	void DrawDevTravelPage(USimSubsystem& Bridge, float Width, bool bEsc);
	/** A tick box for every ability, talent and power (ColonyHudDevAbilities.cpp, docs/design/abilities.md). */
	void DrawDevAbilitiesPage(USimSubsystem& Bridge, float Width, bool bEsc);
	void DrawDevWeaponsPage(USimSubsystem& Bridge, float Width, bool bEsc);
	char DevWeaponSearch[64] = {};
	/** After a travel: nothing in the way of looking round. */
	void CloseScreensOnArrival();
	FString DevTravelWhyNot;
	/** The events page, and what can be chosen for the event picked on it (ColonyHudDevEvents.cpp). */
	void DrawDevEventsPage(USimSubsystem& Bridge, float Width, bool bEsc);
	void DrawDevEventChoices(const colony::DevEventInfo& Info, bool bPeace, float Width);
	/** Size, wind and pace of a storm, and of those that are on (docs/design/cyclone.md). */
	void DrawDevStorms(bool bWide, float Width);
	/** Strength, lava, bombs and ash of the volcano, or a crack's lava and length (docs/design/volcano.md). */
	void DrawDevLava(bool bFissure, float Width);
	/** The map cell in the middle of the view. False: off the map. */
	bool DevEventLookCell(int32& OutX, int32& OutY) const;
	char DevEventSearch[64] = {};
	FString DevEventPicked;
	FString DevEventFaction;   // empty: anyone
	FString DevEventWay;       // empty: as the game would
	int32 DevEventPlace = 0;   // 0 anywhere, 1 to 4 north, east, south, west, 5 where the player looks
	float DevEventSize = 1.0f; // times the usual
	bool bDevEventStart = true;
	float DevStormCore = -1.0f;    // metres from the eye's middle to the hardest wind; under 0 the usual, as the next two
	float DevStormPeak = -1.0f;    // metres a second
	float DevStormTravel = -1.0f;  // metres a second
	float DevLavaPower = 1.0f;     // the volcano's strength, 1 a proper eruption
	float DevLavaRate = -1.0f;     // cubic metres a second; under 0 the usual, as the next three
	float DevLavaBombs = -1.0f;    // thrown a minute
	float DevLavaAsh = -1.0f;      // 0 to 1
	float DevLavaLength = -1.0f;   // metres of a crack
	float DevLavaWarn = 10.0f;     // seconds of rumbling first
	float DevLavaMinutes = 5.0f;   // real minutes it goes on
	FString DevEventSaid;      // what came of the last one
	bool bDevEventFailed = false;
	void DrawHoverReadout(USimSubsystem& Bridge, float Scale);
	void DrawInfoWindow(USimSubsystem& Bridge, float Scale);
	void DrawSettings(USimSubsystem& Bridge, float Scale);
	void DrawKeyListPage(float Scale);

	// The manager windows and the main menu (ColonyHudScreens.cpp).
	void DrawScreen(USimSubsystem& Bridge, float Scale);
	void DrawOutfitsScreen(USimSubsystem& Bridge, float Scale);
	void DrawAreasScreen(USimSubsystem& Bridge, float Scale);
	void DrawMedicalScreen(USimSubsystem& Bridge, float Scale);
	void DrawPrisonersScreen(USimSubsystem& Bridge, float Scale);
	void DrawDrugsScreen(USimSubsystem& Bridge, float Scale);
	void DrawMainMenu(USimSubsystem& Bridge);
	/** Sends the narrator and difficulty picked in the main menu once the new sim runs. */
	void SendPendingNarrator(USimSubsystem& Bridge);

	// The title screen and the new game (ColonyHudNewGame.cpp, docs/design/new-game.md).
	void DrawTitlePage(USimSubsystem& Bridge, float Scale);
	/** The veil and vignette behind every menu page but the people pages. */
	void DrawMenuBackdrop(USimSubsystem& Bridge, float Scale);
	void DrawLoadPage(USimSubsystem& Bridge, float Scale);
	/** The save files, newest first, into SaveSlots. */
	void RefreshSaveSlots();
	/** The title's camera: a slow drift round an open glade of the backdrop map, in morning light. */
	void UpdateTitleCamera(USimSubsystem& Bridge);
	/** The title in its starship (ATitleStage, Title.Stage 1): builds the stage high over the map once and puts the
	 *  title camera in it. False if it could not (the glade camera is used instead). */
	bool UpdateTitleStage(USimSubsystem& Bridge);
	void EndTitleCamera();
	/** Loads a save from the title or the load page and goes to the colony. */
	void LoadFromMenu(USimSubsystem& Bridge, const FString& Slot);
	void DrawScenarioPage(USimSubsystem& Bridge, float Scale);
	void DrawPeoplePage(USimSubsystem& Bridge, float Scale);
	/** After "Choose landing site": the world screen's landing opens the people page, its Back the scenario page. */
	void CheckLanding(USimSubsystem& Bridge);
	/** The people page over the new colony, paused at its first second. bFresh false: back to a colony already shown
	 *  (the same landing site picked again), its edits and camera kept. */
	void EnterPeoplePage(USimSubsystem& Bridge, bool bFresh = true);
	/** Back from "Who you are": the landing site map again, over the colony made for it (UWorldScreenSubsystem::ReopenNewGame). */
	void ReopenLanding(USimSubsystem& Bridge);
	/** The biomes the picked scenario may land in. */
	TArray<FString> NewScenarioBiomes(const USimSubsystem& Bridge) const;
	/** Start on the people page: the game begins. */
	void LandColony(USimSubsystem& Bridge);
	void UpdatePeopleCamera(colony::Entity Pawn);
	void EndPeopleCamera();
	/** Sends a colonist's creator look to the sim (EditColonistCommand) and remembers it. */
	void SubmitPeopleLook(colony::Entity Pawn, int32 Slot, const CreatorPeople::FLook& Look);
	/** The character screens' parts (ColonyHudNewGame.cpp): names, the looks sliders, the trait shop and skills. */
	void DrawPeopleNames(const colony::DefDatabase& Defs, const colony::Colonist& Colonist, colony::Entity Picked, int32 Slot, float Scale);
	void DrawPeopleMarks(CreatorPeople::FLook& Look, const CreatorPeople::FLook& Full, bool& bLive, bool& bSend, float Scale);
	void DrawPeopleJewellery(CreatorPeople::FLook& Look, const CreatorPeople::FLook& Full, bool& bLive, bool& bSend, float Scale);
	void DrawPeopleLooks(const colony::Sim& Sim, colony::Entity Picked, int32 Slot, bool bYou, float Scale);
	/** The looks' expression viewer: the drop-down, the wheel, the loop tick (CreatorPeople::ShowExpression). */
	void DrawPeopleExpressions(const colony::Sim& Sim, colony::Entity Picked, float Scale, bool bMetaHuman);
	void DrawTraitShop(const colony::Sim& Sim, const colony::Colonist& Colonist, int32 Slot, float Scale);

	// The learning helper (ColonyHudLessons.cpp).
	void DrawLessons(USimSubsystem& Bridge, float Scale);

	// The tabs this subsystem draws itself (ColonyHudTabs.cpp).
	void DrawAssignTab(USimSubsystem& Bridge, float Scale);
	void DrawAnimalsTab(USimSubsystem& Bridge, float Scale, bool bWild);
	void DrawMechsTab(USimSubsystem& Bridge, float Scale);
	void DrawResearchTab(USimSubsystem& Bridge, float Scale);
	void DrawInventoryTab(USimSubsystem& Bridge, float Scale);
	// The Colony tab (ColonyHudColony.cpp).
	void DrawColonyTab(USimSubsystem& Bridge, float Scale);
	/** ColonyHudMounts.cpp. */
	void DrawMountsTab(USimSubsystem& Bridge, float Scale);
	void DrawColonyOverview(const colony::Sim& Sim, const colony::ColonyReport& Report, float Scale);
	void DrawDepartmentPage(const colony::Sim& Sim, const colony::Department& Department, float Scale);
	void DrawStockPage(const colony::Sim& Sim, float Scale);
	void SubmitColony(const colony::DepartmentCommand& Command);
	/** Puts the next window centred above the bar, at most `WidthShare` of the screen wide. */
	void PlaceTabWindow(float Scale, float Width, float MaxHeightShare = 0.7f) const;

	void UpdateHoverCell(USimSubsystem& Bridge);
	/** The mugshots (ColonyHudMugshots.cpp): picks who needs a picture; builds, poses and photographs the double. */
	void UpdateMugshots(USimSubsystem& Bridge);
	void TickMugshotJob(USimSubsystem& Bridge);
	bool EnsureMugshotStudio();
	void EndMugshotJob();
	/** Ends any picture under way and forgets every picture (a new game, or leaving). */
	void ResetMugshots();
	void LoadPrefs();
	void SavePrefs() const;

	EHudTab OwnTab = EHudTab::None;
	bool bSettingsOpen = false;
	/** The learning helper is on (the book on the bar); the lessons marked "Got it". Saved with the HUD's settings. */
	bool bLessonsOn = true;
	TSet<FString> LearnedLessons;
	FString SettingsPage = TEXT("Game");
	TArray<FSettingsPage> SettingsPages;
	colony::Entity InfoThing = colony::kNoEntity;
	TArray<FString> Pinned;
	bool bHasHoverCell = false;
	colony::CellPos HoverCell;
	bool bQuitAsked = false;
	TMap<FString, FBox2D> ButtonRects;
	int32 ContentGeneration = -1;

	// The Research tab: the project picked in the tree (shown in the info panel), by defName.
	FString ResearchPicked;
	// The Inventory tab's search box.
	char InventorySearch[64] = {};
	// The Colony tab: its page (0 overview, 1 a department, 2 stock targets, 3 auto assign, 4 feasts), the department shown, the report and when it was made.
	int32 ColonyPage = 0;
	std::string FeastGuests;  // the faction to ask to the next feast, by defName
	uint32 DepartmentPicked = 0;
	std::vector<colony::AssignChange> AssignPlan;  // who auto assign would change, looked at once a second
	double AssignPlanAt = -10.0;
	int32 AssignPlanGeneration = -1;
	bool bAssignByHandToo = false;
	TSharedPtr<colony::ColonyReport> ColonyReportNow;
	double ColonyReportAt = 0.0;
	int32 ColonyReportGeneration = -1;
	char NewDepartment[25] = {};
	char StockSearch[64] = {};
	// The Animals and Wildlife tabs: name being typed.
	colony::Entity RenamingAnimal = colony::kNoEntity;
	char AnimalName[32] = {};

	// Manager windows.
	EHudScreen OpenedScreen = EHudScreen::None;
	uint32 OutfitPicked = 1;
	float HpDrag[2] = {0.0f, 100.0f};
	bool bHpDragging = false;
	char NewName[32] = {};
	uint32 AreaPicked = 0;
	colony::Entity PatientPicked = colony::kNoEntity;
	colony::Entity DrugPawnPicked = colony::kNoEntity;

	// The main menu: its page and the new colony's choices.
	bool bMainMenuOpen = false;
	bool bMainMenuChecked = false;
	/** The F10 game menu: open, its page (0 the list, 1 save, 2 developer options, 3 developer travel, 4 spawn an event, 5 gliders, 6 abilities, 7 weapons), the speed to put back. */
	bool bGameMenuOpen = false;
	int32 GameMenuPage = 0;
	int32 GameMenuSpeedBefore = 1;
	uint64 GameMenuOpenedFrame = 0;
	uint64 GameMenuClosedFrame = 0;
	/** The load page was opened from the game menu: its Back comes back to the game menu. */
	bool bLoadFromGameMenu = false;
	char SaveName[64] = {};
	int32 MainMenuPage = 0;  // 0 the title, 1 new colony (scenario), 2 load, 3 you, 4 your companions (docs/design/new-game.md)
	/** F10 in a debug scene has started the title screen; this copy is closing. */
	bool bLeavingDebugScene = false;
	void TickSceneHop();
	bool bCvarDumped = false;
	int32 ViewResetFrames = 0;
	/** The menu has the mouse (cursor shown, UI input) while it is open; given back when the game takes over. */
	bool bMenuMouse = false;
	TWeakObjectPtr<ACameraActor> TitleCamera;
	TWeakObjectPtr<ATitleStage> TitleStageActor;
	/** A left-button drag on the title that began off the menu turns the character (ATitleStage::AddSpin). */
	bool bTitleSpinDrag = false;
	bool bTitleStageSky = false;  // the sky was told to step aside for the stage (USkySubsystem::SetStageMode)
	FVector2D TitleFocus = FVector2D::ZeroVector;  // sim metres: the glade the title camera circles
	float TitleRadius = 14.0f;                    // metres from the glade's middle to the camera
	float TitleYaw = 0.0f;                        // degrees round the glade
	double TitleShownAt = -1.0;                   // ImGui time the title page was first drawn (its fade-in)
	FString NewScenario = TEXT("CrashLanded");
	FString NewNarrator = TEXT("Orrin");
	// The only difficulty for now, never shown (sneed 2026-11-21: "standard").
	FString NewDifficulty = TEXT("StriveToSurvive");
	// The new game's landing site and people pages.
	bool bAwaitingLanding = false;
	/** A colony started for its people pages and not landed yet: backing out of the new colony pages goes back to the title
	 *  screen, not to a title menu over that half-made colony's map (sneed 2026-11-28: "it reverts me to the default UE5"). */
	bool bPregameColony = false;
	int32 PeopleSelected = 0;
	int32 PeopleGeneration = -1;
	int32 PeopleRerolls = 0;
	int32 PeopleTab = 0;  // on the companions screen: 0 traits and skills, 1 looks
	uint32 PeopleTraitRoll = 0;
	bool bPeopleClothes = false;  // "clothes on": the cargo pack's cotton on everyone, cosmetic
	int32 PeopleExpression = 0;        // the expression viewer's pick (CreatorPeople::ExpressionLabel)
	bool bPeopleExpressionOn = false;  // its tick: looping on the face shown
	bool bPeopleIrisPicking = false;   // the eye colour wheel is being dragged (sent to the sim when let go)
	float PeopleSpin = 0.0f;      // the turntable, degrees past the body's facing
	float PeopleSpinRate = 0.0f;  // degrees a second, easing off after a drag
	TMap<uint32, FString> PeopleLooks;  // by pawn: the look text being edited (shown before the sim has it)
	colony::Entity PeopleNamesFor = colony::kNoEntity;
	char PeopleFirst[32] = {};
	char PeopleNick[32] = {};
	char PeopleLast[32] = {};
	float PeoplePitch = -4.0f;
	float PeopleDistance = 280.0f;
	TWeakObjectPtr<ACameraActor> PeopleCamera;
	TWeakObjectPtr<APointLight> PeopleLamp;  // a soft key light by the camera (cosmetic)
	colony::Entity PeopleViewFor = colony::kNoEntity;  // the pawn the clear view below was picked for
	float PeopleViewYaw = 0.0f;  // degrees off the body's facing where the camera stands, picked clear of trees
	float PeopleFocusForTest = -10.0f;  // SetPeopleFocusForTest
	FName PeopleBoneForTest;            // SetPeopleBoneForTest
	float PeopleBonePitchForTest = 0.0f;
	float PeopleLiftForTest = 0.0f;
	float PeopleOrbit = 0.0f;    // degrees the camera is carried round the body by holding the right mouse button
	bool bPeopleOrbiting = false;        // a right-button orbit under way (started over the open middle)
	bool bPeopleHadCursor = false;
	FVector2D PeopleLastCursor = FVector2D::ZeroVector;
	float PickPeopleView(colony::Entity Pawn) const;
	int32 NewSeed = 42;
	int32 NewMapSize = 1000;  // 1 km by 1 km (sneed 2026-12-23; was 500)
	bool bNewRandomWorld = false;  // a world made from the seed, with a site to choose, instead of the home world
	int32 WorkSquareDrag = -1;  // the work square being dragged on the areas window, metres across; -1 when not
	bool bNarratorPending = false;
	int32 NarratorGeneration = -1;
	TArray<FString> SaveSlots;

	// Mugshots: render targets by entity, one capture component that takes each picture.
	TMap<uint32, FMugshot> Mugshots;
	UPROPERTY()
	TArray<TObjectPtr<UTextureRenderTarget2D>> MugshotTargets;
	UPROPERTY()
	TArray<TObjectPtr<UTexture2D>> MugshotGreys;
	UPROPERTY()
	TObjectPtr<AActor> MugshotActor;
	UPROPERTY()
	TObjectPtr<USceneCaptureComponent2D> MugshotCapture;
	/** The sheet behind the head. */
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> MugshotBackdrop;
	/** The photo double: a copy of the colonist, never the living pawn, so no job, walk, sleep, wound or time of day gets
	 *  into a picture. */
	UPROPERTY()
	TObjectPtr<ASimPawnActor> MugshotDouble;
	/** Each picture is taken here first, and into the colonist's own only once it is not blank. */
	UPROPERTY()
	TObjectPtr<UTextureRenderTarget2D> MugshotScratch;
	uint32 MugshotJobKey = 0;
	double MugshotJobStarted = 0.0;
	double MugshotJobReadyAt = 0.0;
	int32 MugshotJobFrames = 0;
	int32 MugshotJobTries = 0;
	bool bMugshotPosed = false;
	bool bMugshotsDue = false;
	double NextMugshotCheck = 0.0;

	FHudStats Stats;
};
