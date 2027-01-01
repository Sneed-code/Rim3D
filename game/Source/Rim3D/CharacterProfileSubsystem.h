#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Commands.h"
#include "ColonySim/RepairInfo.h"
#include "ColonySim/Snapshot.h"

#include <string>
#include <vector>

#include "CharacterProfileSubsystem.generated.h"

namespace colony
{
	class Sim;
}

class AActor;
class ASimPawnActor;
class UPointLightComponent;
class USceneCaptureComponent2D;
class USimSubsystem;
class UTexture;
class UTextureRenderTarget2D;
struct FCpCanvas;

/** The pages of the main character's profile, in the order of their tabs. */
enum class ECharacterPage : uint8
{
	Gear,
	Workshop,
	Health,
	Skills,
	Talents,
	/** The ship's persona (docs/design/persona.md): its tab is there once the player has found it. */
	Persona,
	Count
};

/** What the profile drew and did (smoke test `profile`). */
struct FCharacterProfileStats
{
	int32 PageFrames[static_cast<int32>(ECharacterPage::Count)] = {};
	/** Rows, boxes and cards drawn in the last frame of the page that is open. */
	int32 WornRows = 0;
	/** Workshop: pieces listed and part cards drawn. */
	int32 WorkshopRows = 0;
	int32 PartCards = 0;
	int32 BagCells = 0;
	int32 ZoneCards = 0;
	int32 SkillCards = 0;
	int32 TalentCards = 0;
	/** The persona's page: things it can be asked, and things it has said. */
	int32 PersonaTopics = 0;
	int32 PersonaLines = 0;
	int32 CommandsSent = 0;
	/** Times the live picture of the character was taken. */
	int32 PortraitFrames = 0;
	/** Frames it held the mouse over the walking view. */
	int32 CursorFrames = 0;
};

/**
 * The main character's profile (docs/design/character-profile.md; sneed 2026-12-22: "when you look at your main character it
 * opens up like cyberpunk profile full screen and pauses game as it manages everything from wear inventory etc."): one
 * screen over everything, ImGui, the game paused while it is up.
 *
 * - Gear: the character itself (a photo double that breathes, drag to turn it), worn pieces, weapons, the bag, what lies
 *   within reach. Health: the body zone by zone, wounds, capacities. Skills: the twelve, out of 20. Talents: the tree.
 *   Workshop: mending gear and fitting upgrade parts to guns. Persona: talking to the ship's persona once it is found.
 * - The level and its bar at the top are the talent XP: a level is a talent point (docs/design/talents.md).
 * - Opened by the Character tab (right of Blueprint), Enter (ERim3DAction::CharacterProfile), I while you are the main
 *   character, or the Gear and Health tabs of the main character's own box in the overseer view.
 *
 * Console: Profile.Open [gear|workshop|health|skills|talents|persona], Profile.Close, Profile.UI 0|1.
 */
UCLASS()
class RIM3D_API UCharacterProfileSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual void Deinitialize() override;

	bool IsOpen() const { return bOpen; }
	/** Opens (the game pauses) or closes it (the speed it had comes back). */
	void SetOpen(bool bInOpen);
	void OpenPage(ECharacterPage InPage);
	ECharacterPage GetPage() const { return Page; }
	/** The main character, or kNoEntity. */
	colony::Entity GetCharacter() const;
	/** True while it is open, or on the frame Esc closed it (so that Esc does not open the menu too). */
	bool TakesEscape() const { return bOpen || EscFrame == GFrameCounter; }
	/** Buys the next rank of a talent (defName). False (nothing sent) without a character. */
	bool BuyTalent(const FString& Talent);
	/** Asks the ship's persona something (a topic id of its Personas def). False (nothing sent) before it is found. */
	bool AskPersona(const FString& Topic);
	/** InventoryCommand for the main character: Take, Drop, DropAll, Wear, Stow, TakeOff. */
	bool SendInventory(const char* Action, colony::Entity Item, int32 Count = 0);
	/** Workshop: opens that page on a piece of gear. */
	void ShowInWorkshop(colony::Entity Item);
	/** Marks a piece for repair, or takes the mark off. `bPutDown`: the character lays it on the ground first (worn, held or in the bag). */
	bool OrderRepair(colony::Entity Item, bool bRepair, bool bPutDown);
	/** Orders an upgrade part (a Things defName) fitted to a gun, or cancels the gun's order. `bPutDown` as above. */
	bool OrderFit(colony::Entity Gun, const FString& Part, bool bFit, bool bPutDown);
	/** Whether the live picture shows the character now. */
	bool HasPortrait() const { return bPortraitReady; }

	static const TCHAR* PageName(ECharacterPage InPage);

	const FCharacterProfileStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	USimSubsystem* GetBridge() const;
	void Submit(colony::Command Command);
	/** Takes the mouse and the walking keys while open, gives them back once closed. */
	void HoldInput(bool bWant);

	void DrawScreen(USimSubsystem& Bridge);
	void DrawHeader(const FCpCanvas& C, const colony::Sim& Sim, const colony::TalentView* Talents, const colony::PersonaView& Persona, const FString& Name);
	void DrawGear(const FCpCanvas& C, const colony::Sim& Sim, const colony::Snapshot& Snap, const colony::ThingView& View);
	/** Repairs and upgrade parts (CharacterProfileWorkshop.cpp, docs/design/workshop-screen.md). */
	void DrawWorkshop(const FCpCanvas& C, const colony::Sim& Sim, const colony::ThingView& View);
	void DrawWorkshopRepair(const FCpCanvas& C, const colony::Sim& Sim, const colony::GearEntry& Entry, float Left, float Top, float Wide);
	void DrawWorkshopParts(const FCpCanvas& C, const colony::Sim& Sim, const colony::GearEntry& Entry, float Left, float Top, float Wide);
	void DrawHealth(const FCpCanvas& C, const colony::Sim& Sim, const colony::ThingView& View);
	void DrawSkills(const FCpCanvas& C, const colony::Sim& Sim, const colony::ThingView& View);
	void DrawTalents(const FCpCanvas& C, const colony::Sim& Sim, const colony::TalentView* Talents);
	/** The ship's persona (CharacterProfilePersona.cpp, docs/design/persona.md). */
	void DrawPersona(const FCpCanvas& C, const colony::Sim& Sim, const colony::Snapshot& Snap);
	// One tree's panel on the Talents page (`TreeName` as in the Talents defs' `tree`).
	void DrawTalentTree(const FCpCanvas& C, const colony::Sim& Sim, const colony::TalentView* Talents, int32 TreeIndex, const std::string& TreeName,
		const FString& Label, const FString& Description, float Left, float PanelWide);
	/** The live picture in a rectangle of the 1920 x 1080 page; dragging it turns the character. */
	void DrawPortrait(const FCpCanvas& C, float X, float Y, float W, float H);

	// ---- The photo double (CharacterProfilePortrait.cpp) ----
	void UpdatePortrait(USimSubsystem& Bridge, float DeltaTime);
	bool EnsurePortraitStudio();
	void EndPortrait();

	/** Commands clicked while the page was being drawn: sent after it, because a step rewrites the snapshot it reads. */
	std::vector<colony::Command> Clicked;
	bool bDrawing = false;

	bool bOpen = false;
	bool bInputHeld = false;
	ECharacterPage Page = ECharacterPage::Gear;
	int32 SpeedBefore = 1;
	uint64 EscFrame = 0;
	uint64 TypedFrame = 0;
	FCharacterProfileStats Stats;

	/** The piece picked on the Workshop page, and what the sim says about the gear, asked again after every sim second. */
	colony::Entity WorkshopItem = colony::kNoEntity;
	int64 WorkshopAsked = -1;
	std::vector<colony::GearEntry> WorkshopGear;
	colony::RepairOutlook WorkshopRepair;
	std::vector<colony::FitOutlook> WorkshopParts;

	/** The persona's page: lines on it when it last scrolled to the end, and lines there, and when, before they count as heard. */
	int32 PersonaShown = -1;
	int32 PersonaHeard = -1;
	double PersonaOpened = 0.0;

	float PortraitYaw = 0.0f;
	bool bPortraitReady = false;
	bool bPortraitPosed = false;
	double PortraitStarted = 0.0;
	uint32 PortraitOf = 0;
	/** The clothes and body shape the double wears, so a change remakes or redresses it. */
	FString PortraitBody;

	UPROPERTY()
	TObjectPtr<ASimPawnActor> PortraitDouble;
	UPROPERTY()
	TObjectPtr<AActor> PortraitStudio;
	UPROPERTY()
	TObjectPtr<USceneCaptureComponent2D> PortraitCapture;
	UPROPERTY()
	TObjectPtr<UTextureRenderTarget2D> PortraitTarget;
};
