#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/TravelPlan.h"

#include <string>

#include "TravelPanelSubsystem.generated.h"

class USimSubsystem;

namespace colony
{
	class Sim;
	class World;
}

/** How a trip goes. */
enum class ETravelMode : uint8
{
	Foot,
	Pods,
	Shuttle,
};

/** Where the world screen draws its map this frame (UWorldScreenSubsystem::TileCentre's corner and hexagon width). */
struct FTravelMapView
{
	const colony::World* World = nullptr;
	float Left = 0.0f;
	float Top = 0.0f;
	float TileSize = 1.0f;
	float Scale = 1.0f;
};

/** One kind of goods lying on the map the trip leaves from: its stacks, biggest first (a trip takes whole stacks). */
struct FTravelGoods
{
	colony::DefId Def;
	FString Label;
	TArray<colony::Entity> Stacks;
	TArray<int32> Counts;
	int32 Total = 0;
	/** What caravans eat first is highest; 0 is not food. */
	int32 FoodRank = 0;
};

/** A place the game wants noticed on the world map (a quest's site): drawn with its name, and listed with a button that opens
 *  the trip window for it. */
struct FTravelPlace
{
	int32 Tile = -1;
	FString Name;
};

/** What the travel screen drew and did (smoke test `travel`). */
struct FTravelPanelStats
{
	int32 SectionFrames = 0;
	int32 PlannerFrames = 0;
	/** Trips drawn on the world map in the last frame. */
	int32 TripsOnMap = 0;
	/** Marked places drawn there. */
	int32 PlacesOnMap = 0;
	/** Fast travel points listed in the last frame, the colony included. */
	int32 FastPointsListed = 0;
	/** The planner's Send (or Load, or Take off) button was drawn enabled in its last frame. */
	bool bSendEnabled = false;
	/** Commands sent since the sim started. */
	int32 CommandsSent = 0;
};

/**
 * Travel from the world screen (docs/design/travel-screen.md), ImGui, all through USimSubsystem's commands:
 *
 * - UWorldScreenSubsystem calls DrawOnMap (trips on the map), DrawSection (the Travel part of the right panel) and
 *   DrawPlanner (the trip window, over the left of the map); this class keeps everything else.
 * - The trip window: on foot (CaravanCommand Form), by transport pod (PodCommand Load, then Launch) or by shuttle (the crew is
 *   called to it, then AircraftCommand Mount and Travel). It picks people and whole stacks, and shows the load against
 *   the limit, how long the food lasts, how long the way takes, and the sim's own reason when it can't be done
 *   (ColonySim/TravelPlan.h).
 * - The Travel section lists every trip under way, with go here, stop, go in and come home, pods waiting to launch,
 *   and the other maps the colony has people on, with a button to look at each and one back to the colony.
 *
 * People leave from the map being looked at. Console: Travel.Open TILE.
 */
UCLASS()
class RIM3D_API UTravelPanelSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	// ---- The world screen's hooks ----------------------------------------------------------------
	/** Trips, routes and the people on other maps, drawn into the current ImGui window over the map. */
	void DrawOnMap(const FTravelMapView& View);
	/** The Travel part of the world screen's right panel. */
	void DrawSection(int32 SelectedTile, float Scale);
	/** The trip window over the map, between the two screen corners. Nothing when it is closed. */
	void DrawPlanner(int32 SelectedTile, const FVector2D& AreaMin, const FVector2D& AreaMax, float Scale);

	// ---- What a click does (the windows call these; the smoke test calls them too) --------------
	bool IsPlannerOpen() const { return bPlanner; }
	/** Opens the trip window for the world tile, its people and goods those of the map looked at. False: no world or no such tile. */
	bool OpenPlanner(int32 Tile);
	void ClosePlanner();
	int32 GetTarget() const { return Target; }
	void SetTarget(int32 Tile);
	ETravelMode GetMode() const { return Mode; }
	void SetMode(ETravelMode NewMode);
	/** Why a way of travel isn't there at all (no pods built, no shuttle), or empty. */
	FString WhyNotMode(ETravelMode Which) const;
	void SetPerson(colony::Entity Pawn, bool bGoes);
	bool IsPersonGoing(colony::Entity Pawn) const { return People.Contains(Pawn); }
	/** Takes that many whole stacks of a kind, the biggest first (clamped to what lies there). */
	void SetStacks(colony::DefId Def, int32 Stacks);
	int32 GetStacks(colony::DefId Def) const;
	/** Packs food for the way there and back, the best first, as far as they can carry it. */
	void PackFood();
	/** The dry run of what Send would do now. */
	const colony::TravelPlan& GetPlan();
	/** On foot: they set out. Pods: loading starts. Shuttle: it takes off. False (nothing sent) while the plan has a problem. */
	bool Send();
	/** Shuttle: drafts the people picked and walks them to it. False when there is no shuttle or nobody is picked. */
	bool CallToShuttle();

	/** CaravanCommand Move, Stop, Visit or Enter for a caravan on the world. False (nothing sent) when the sim would refuse. */
	bool OrderCaravan(int32 Caravan, const TCHAR* Action, int32 Tile = -1);
	/** PodCommand Launch ("Land", "Caravan" or "Gift") or, with no arrival, Cancel. */
	bool LaunchPods(int32 Group, int32 Tile, const TCHAR* Arrival);
	bool CancelPods(int32 Group);
	/** Draws another map's people and land instead of the colony's (-1: the colony). False when there is no such map. */
	bool LookAt(int32 Tile);
	/** Puts the main character at a TravelPoint at once (0: the colony, FastTravel.h) and closes the map. False when the sim refuses. */
	bool FastTravel(uint32 Point);
	/** Looks at that map and opens the trip window for home with everyone there picked. */
	bool BringHome(int32 Tile);

	/** The places marked on the world map, all at once; tiles off the world and the colony's own are left out. They stay until
	 *  the next call or a new game, so whoever knows them (the quests) sets them again when they change. */
	void SetMarkedPlaces(const TArray<FTravelPlace>& NewPlaces);
	const TArray<FTravelPlace>& GetMarkedPlaces() const { return Places; }

	/** Goods and people of the map looked at, as the trip window lists them. */
	const TArray<FTravelGoods>& GetGoods();
	void GetPeople(TArray<colony::Entity>& Out) const;
	/** "Harrow", "the colony", "tropical rainforest". */
	FString PlaceName(int32 Tile) const;

	const FTravelPanelStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	USimSubsystem* GetBridge() const;
	const colony::Sim* GetHome() const;
	void SyncWithSim();
	void Submit(colony::Command Command);
	void Touch() { bPlanDirty = true; }
	int32 HomeTile() const;
	/** The tile of the map looked at: -1 the colony's. */
	int32 FromMap() const;
	/** The colony's riding machine with seats on the map looked at: the one somebody sits in, else the first. 0 for none. */
	uint32 FindShuttle() const;
	/** Who would fly it: whoever sits in it, else the nearest of those picked. */
	colony::Entity FindPilot(uint32 Shuttle) const;
	void FindPods(TArray<colony::Entity>& Out) const;
	FString PersonName(colony::Entity Pawn, bool bAtHome = false) const;
	FString Reason(const std::string& Problem) const;
	colony::CaravanCommand MakeForm() const;
	colony::PodCommand MakeLoad() const;
	void RefreshGoods();

	void DrawFastTravel(int32 SelectedTile, float Scale);
	/** Why the main character can't fast travel to a point now, or empty: the sim's answer, asked twice a second. */
	const FString& WhyNotFast(uint32 Point);
	void DrawPlaces(float Scale);
	void DrawTrips(int32 SelectedTile, float Scale);
	void DrawPodGroups(int32 SelectedTile, float Scale);
	void DrawOtherMaps(float Scale);
	void DrawPeopleList(float Width, float Height, float Scale);
	void DrawGoodsList(float Width, float Height, float Scale);
	void DrawPlanLines(float Scale);

	bool bPlanner = false;
	/** The trip window is at the right of the map: the place it is for would be under it at the left. */
	bool bPlannerRight = false;
	/** Where the target was last drawn on the map, screen pixels across. */
	float TargetX = 0.0f;
	bool bPlaceWindow = false;
	ETravelMode Mode = ETravelMode::Foot;
	int32 Target = -1;
	TArray<colony::Entity> People;
	/** Def id value to whole stacks taken. */
	TMap<uint32, int32> Taken;
	TArray<FTravelGoods> Goods;
	double GoodsAt = -1.0;

	colony::TravelPlan Plan;
	bool bPlanDirty = true;
	double PlanAt = -1.0;
	/** The way on foot to the target, for drawing it on the map. */
	TArray<int32> Route;

	TMap<uint32, FString> FastWhy;
	double FastWhyAt = -1.0;
	/** A place whose warning (Sim::fastTravelWarning) waits for the player's answer. */
	bool bFastAsk = false;
	uint32 FastAsk = 0;
	FString FastAskText;

	TArray<FTravelPlace> Places;
	/** The game they belong to: looking at another map of the same game keeps them. */
	uint64 PlacesSeed = 0;

	int32 ContentGeneration = -1;
	FTravelPanelStats Stats;
};
