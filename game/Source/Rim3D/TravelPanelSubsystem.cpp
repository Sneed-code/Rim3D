#include "TravelPanelSubsystem.h"

#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

#include <imgui.h>

#include "ColonyHudStyle.h"
#include "ColonyHudSubsystem.h"
#include "ItemIconTile.h"
#include "ScreenNotices.h"
#include "SimSubsystem.h"
#include "WorldScreenSubsystem.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Caravans.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Defs.h"
#include "ColonySim/FastTravel.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Map.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/RoadTraffic.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/TransportPods.h"
#include "ColonySim/TravelPlan.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <string>
#include <vector>

namespace
{
	FAutoConsoleCommandWithWorldAndArgs GTravelOpenCommand(
		TEXT("Travel.Open"), TEXT("Travel.Open TILE: opens the world map with the trip window for that world tile."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UTravelPanelSubsystem* Travel = World ? World->GetSubsystem<UTravelPanelSubsystem>() : nullptr;
			UWorldScreenSubsystem* Screen = World ? World->GetSubsystem<UWorldScreenSubsystem>() : nullptr;
			if (Travel && Screen && Args.Num() > 0)
			{
				Screen->SetOpen(true);
				Screen->SelectTile(FCString::Atoi(*Args[0]));
				Travel->OpenPlanner(FCString::Atoi(*Args[0]));
			}
		}));

	constexpr int32 TvNoticeKey = 0x54524156;
	// CaravanView::state (colony::CaravanState).
	constexpr uint8 TvForming = 0;
	constexpr uint8 TvTravelling = 1;
	constexpr uint8 TvResting = 2;

	FString TvCapital(FString Text)
	{
		if (Text.Len() > 0)
		{
			Text[0] = FChar::ToUpper(Text[0]);
		}
		return Text;
	}

	/** "2.5 days", "7 hours", "40 minutes" of the game's clock. */
	FString TvSpan(double Seconds)
	{
		if (Seconds >= 2.0 * colony::kSecondsPerDay)
		{
			return FString::Printf(TEXT("%.1f days"), Seconds / colony::kSecondsPerDay);
		}
		if (Seconds >= 2.0 * colony::kSecondsPerHour)
		{
			return FString::Printf(TEXT("%.0f hours"), Seconds / colony::kSecondsPerHour);
		}
		return FString::Printf(TEXT("%d minutes"), FMath::Max(1, FMath::RoundToInt32(Seconds / colony::kSecondsPerMinute)));
	}

	/** The same span as the player waits for it with the game at normal speed: "about 4 minutes of play". */
	FString TvPlaySpan(double Seconds, int32 DayMinutes)
	{
		const double Minutes = Seconds * DayMinutes / colony::kSecondsPerDay;
		return Minutes >= 90.0 ? FString::Printf(TEXT("about %.1f hours of play"), Minutes / 60.0)
			: Minutes >= 1.5   ? FString::Printf(TEXT("about %.0f minutes of play"), Minutes)
							   : FString(TEXT("about a minute of play"));
	}

	FString TvPeople(int32 Count)
	{
		return Count == 1 ? FString(TEXT("1 person")) : FString::Printf(TEXT("%d people"), Count);
	}

	/** A button that says why it is grey when the mouse rests on it. */
	bool TvButton(const FString& Label, const FString& WhyNot, const FString& Tip, float Width = 0.0f, bool bLit = false)
	{
		ImGui::BeginDisabled(!WhyNot.IsEmpty());
		const bool bClicked = ColonyHud::Button(Label, bLit, ImVec2(Width, 0.0f));
		ImGui::EndDisabled();
		ColonyHud::Tip(WhyNot.IsEmpty() ? Tip : WhyNot);
		return bClicked && WhyNot.IsEmpty();
	}

	/** The next button goes on this line if it fits, else on the next. */
	void TvNextButton(const TCHAR* Label)
	{
		const ImGuiStyle& Style = ImGui::GetStyle();
		const float Wide = ImGui::CalcTextSize(TCHAR_TO_UTF8(Label)).x + Style.FramePadding.x * 2.0f;
		const float Right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
		if (ImGui::GetItemRectMax().x + Style.ItemSpacing.x + Wide <= Right)
		{
			ImGui::SameLine();
		}
	}
}

// ---- Setup -------------------------------------------------------------------------------------

bool UTravelPanelSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UTravelPanelSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTravelPanelSubsystem, STATGROUP_Tickables);
}

void UTravelPanelSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	SyncWithSim();
}

USimSubsystem* UTravelPanelSubsystem::GetBridge() const
{
	UWorld* World = GetWorld();
	return World ? World->GetSubsystem<USimSubsystem>() : nullptr;
}

const colony::Sim* UTravelPanelSubsystem::GetHome() const
{
	const USimSubsystem* Bridge = GetBridge();
	const colony::Sim* Home = Bridge ? Bridge->GetColonySim() : nullptr;
	return Home && Home->world() && !Home->world()->empty() ? Home : nullptr;
}

void UTravelPanelSubsystem::SyncWithSim()
{
	// A new sim, or another map looked at: other people and other goods, so nothing stays picked.
	const USimSubsystem* Bridge = GetBridge();
	if (Bridge && ContentGeneration != Bridge->GetSimGeneration())
	{
		ContentGeneration = Bridge->GetSimGeneration();
		bPlanner = false;
		Mode = ETravelMode::Foot;
		Target = -1;
		People.Reset();
		Taken.Reset();
		Goods.Reset();
		GoodsAt = -1.0;
		Route.Reset();
		bPlanDirty = true;
		FastWhyAt = -1.0;
		bFastAsk = false;
	}
}

void UTravelPanelSubsystem::Submit(colony::Command Command)
{
	USimSubsystem* Bridge = GetBridge();
	if (!Bridge)
	{
		return;
	}
	Bridge->Submit(std::move(Command));
	++Stats.CommandsSent;
	Touch();
	// Commands are applied by the next step; while the game is paused, one step makes the change show at once.
	if (Bridge->GetSpeed() == 0)
	{
		Bridge->StepOnce();
	}
}

// ---- What the sim says -------------------------------------------------------------------------

int32 UTravelPanelSubsystem::HomeTile() const
{
	const colony::Sim* Home = GetHome();
	return Home ? Home->world()->startTile() : -1;
}

int32 UTravelPanelSubsystem::FromMap() const
{
	const USimSubsystem* Bridge = GetBridge();
	return Bridge && Bridge->GetSim() != Bridge->GetColonySim() ? Bridge->GetViewedTile() : -1;
}

FString UTravelPanelSubsystem::PlaceName(int32 Tile) const
{
	const colony::Sim* Home = GetHome();
	if (!Home || Tile < 0)
	{
		return TEXT("the colony");
	}
	return Tile == HomeTile() ? FString(TEXT("the colony")) : FString(UTF8_TO_TCHAR(Home->placeName(Tile).c_str()));
}

FString UTravelPanelSubsystem::Reason(const std::string& Problem) const
{
	return Problem.empty() ? FString() : TvCapital(UTF8_TO_TCHAR(Problem.c_str())) + TEXT(".");
}

FString UTravelPanelSubsystem::PersonName(colony::Entity Pawn, bool bAtHome) const
{
	const USimSubsystem* Bridge = GetBridge();
	const colony::Sim* Sim = Bridge ? (bAtHome ? Bridge->GetColonySim() : Bridge->GetSim()) : nullptr;
	const colony::Colonist* Colonist = Sim ? Sim->colonistOf(Pawn) : nullptr;
	return Colonist ? FString(UTF8_TO_TCHAR((Colonist->nickName.empty() ? Colonist->firstName : Colonist->nickName).c_str())) : FString(TEXT("Someone"));
}

void UTravelPanelSubsystem::GetPeople(TArray<colony::Entity>& Out) const
{
	Out.Reset();
	const USimSubsystem* Bridge = GetBridge();
	const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
	if (!Sim)
	{
		return;
	}
	for (const colony::ThingView& View : Bridge->GetCurrentSnapshot().things)
	{
		if (View.category == colony::ThingCategory::Pawn && View.faction == 1 && !View.dead && Sim->colonistOf(View.id))
		{
			Out.Add(View.id);
		}
	}
}

void UTravelPanelSubsystem::RefreshGoods()
{
	Goods.Reset();
	const USimSubsystem* Bridge = GetBridge();
	const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
	if (!Sim)
	{
		return;
	}
	TMap<uint32, int32> Index;
	for (const colony::ThingView& View : Bridge->GetCurrentSnapshot().things)
	{
		if (View.category != colony::ThingCategory::Item || !View.def.valid() || View.stackCount <= 0 || View.forbidden)
		{
			continue;
		}
		int32* Known = Index.Find(View.def.value);
		if (!Known)
		{
			FTravelGoods& Kind = Goods.AddDefaulted_GetRef();
			Kind.Def = View.def;
			Kind.Label = TvCapital(UTF8_TO_TCHAR(Sim->defs().get(View.def).label().c_str()));
			Kind.FoodRank = Sim->caravans().foodRank(View.def);
			Known = &Index.Add(View.def.value, Goods.Num() - 1);
		}
		FTravelGoods& Kind = Goods[*Known];
		// Biggest stack first, so "one stack" is worth taking; the oldest of two alike.
		int32 At = 0;
		while (At < Kind.Counts.Num() && Kind.Counts[At] >= View.stackCount)
		{
			++At;
		}
		Kind.Stacks.Insert(View.id, At);
		Kind.Counts.Insert(View.stackCount, At);
		Kind.Total += View.stackCount;
	}
	// Food first (what caravans eat first on top), then silver to trade with, then by name.
	Goods.Sort([Sim](const FTravelGoods& A, const FTravelGoods& B)
	{
		if (A.FoodRank != B.FoodRank)
		{
			return A.FoodRank > B.FoodRank;
		}
		const bool bSilverA = Sim->defs().get(A.Def).defName() == "Silver";
		const bool bSilverB = Sim->defs().get(B.Def).defName() == "Silver";
		return bSilverA != bSilverB ? bSilverA : A.Label < B.Label;
	});
}

const TArray<FTravelGoods>& UTravelPanelSubsystem::GetGoods()
{
	SyncWithSim();
	const double Now = FPlatformTime::Seconds();
	if (GoodsAt < 0.0 || Now - GoodsAt > 0.5)
	{
		GoodsAt = Now;
		RefreshGoods();
	}
	return Goods;
}

uint32 UTravelPanelSubsystem::FindShuttle() const
{
	const USimSubsystem* Bridge = GetBridge();
	const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
	uint32 First = 0;
	if (!Sim)
	{
		return First;
	}
	for (const colony::Aircraft& Machine : Sim->aircraft().all())
	{
		const colony::AircraftSpec* Spec = Sim->aircraft().spec(Machine.def);
		if (!Spec || !Spec->rideable || Spec->passengers <= 0 || Machine.faction != colony::kPlayerFaction ||
			Machine.phase == colony::AircraftPhase::Wreck || Machine.phase == colony::AircraftPhase::Crashing)
		{
			continue;
		}
		if (Machine.rider != colony::kNoEntity)
		{
			return Machine.id;
		}
		First = First == 0 ? Machine.id : First;
	}
	return First;
}

colony::Entity UTravelPanelSubsystem::FindPilot(uint32 Shuttle) const
{
	const USimSubsystem* Bridge = GetBridge();
	const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
	const colony::Aircraft* Machine = Sim ? Sim->aircraft().find(Shuttle) : nullptr;
	if (!Machine)
	{
		return colony::kNoEntity;
	}
	if (Machine->rider != colony::kNoEntity)
	{
		return Machine->rider;
	}
	colony::Entity Nearest = colony::kNoEntity;
	float Best = 0.0f;
	for (const colony::Entity Pawn : People)
	{
		if (const colony::ThingView* View = Bridge->GetCurrentSnapshot().find(Pawn))
		{
			const float Distance = FMath::Square(View->x - Machine->x) + FMath::Square(View->y - Machine->y);
			if (Nearest == colony::kNoEntity || Distance < Best)
			{
				Nearest = Pawn;
				Best = Distance;
			}
		}
	}
	return Nearest;
}

void UTravelPanelSubsystem::FindPods(TArray<colony::Entity>& Out) const
{
	Out.Reset();
	const colony::Sim* Home = GetHome();
	const USimSubsystem* Bridge = GetBridge();
	if (!Home || !Bridge || Bridge->GetSim() != Home)
	{
		return;
	}
	const colony::DefId PodDef = Home->defs().idOf("Things", "TransportPod");
	for (const colony::ThingView& View : Bridge->GetCurrentSnapshot().things)
	{
		if (View.category == colony::ThingCategory::Building && View.stage == colony::ConstructionStage::Built && View.def == PodDef &&
			!Home->pods().podInGroup(View.id) && Home->pods().launcherOf(View.id) != colony::kNoEntity)
		{
			Out.Add(View.id);
		}
	}
}

FString UTravelPanelSubsystem::WhyNotMode(ETravelMode Which) const
{
	if (Which == ETravelMode::Pods)
	{
		if (FromMap() >= 0)
		{
			return TEXT("Transport pods only launch from the colony.");
		}
		TArray<colony::Entity> Pods;
		FindPods(Pods);
		return Pods.IsEmpty() ? FString(TEXT("No transport pod is free. Build a pod launcher and a transport pod beside it (Misc in the build menu, after the Transport pod research), and fill the launcher with chemfuel."))
							  : FString();
	}
	if (Which == ETravelMode::Shuttle && FindShuttle() == 0)
	{
		return TEXT("No shuttle stands on this map. A star port builds one.");
	}
	return FString();
}

// ---- The plan ----------------------------------------------------------------------------------

colony::CaravanCommand UTravelPanelSubsystem::MakeForm() const
{
	colony::CaravanCommand Command;
	Command.action = "Form";
	Command.map = FromMap();
	Command.tile = Target;
	for (const colony::Entity Pawn : People)
	{
		Command.pawns.push_back(Pawn);
	}
	for (const FTravelGoods& Kind : Goods)
	{
		const int32* Stacks = Taken.Find(Kind.Def.value);
		for (int32 Index = 0; Stacks && Index < FMath::Min(*Stacks, Kind.Stacks.Num()); ++Index)
		{
			Command.items.push_back(Kind.Stacks[Index]);
		}
	}
	return Command;
}

colony::PodCommand UTravelPanelSubsystem::MakeLoad() const
{
	const colony::CaravanCommand Same = MakeForm();
	colony::PodCommand Command;
	Command.action = "Load";
	Command.pawns = Same.pawns;
	Command.items = Same.items;
	// As many of the free pods as the load needs, so one launch doesn't use them all up.
	TArray<colony::Entity> Pods;
	FindPods(Pods);
	const colony::Sim* Home = GetHome();
	for (const colony::Entity Pod : Pods)
	{
		Command.pods.push_back(Pod);
		if (Home)
		{
			const colony::TravelPlan SoFar = colony::planPods(*Home, Command);
			if (SoFar.massKg <= SoFar.capacityKg)
			{
				break;
			}
		}
	}
	return Command;
}

const colony::TravelPlan& UTravelPanelSubsystem::GetPlan()
{
	SyncWithSim();
	const double Now = FPlatformTime::Seconds();
	if (!bPlanDirty && Now - PlanAt < 0.5)
	{
		return Plan;
	}
	bPlanDirty = false;
	PlanAt = Now;
	Plan = colony::TravelPlan();
	Route.Reset();
	GoodsAt = -1.0;
	GetGoods();
	const colony::Sim* Home = GetHome();
	if (!Home)
	{
		Plan.problem = "there is no world map to travel";
		return Plan;
	}
	// Someone who left or died since they were picked is not going.
	TArray<colony::Entity> Here;
	GetPeople(Here);
	People.RemoveAll([&Here](colony::Entity Pawn) { return !Here.Contains(Pawn); });
	if (Target == (FromMap() >= 0 ? FromMap() : HomeTile()))
	{
		Plan.problem = "they are there already: click another place on the map";
		return Plan;
	}
	switch (Mode)
	{
		case ETravelMode::Foot:
		{
			Plan = colony::planCaravan(*Home, MakeForm());
			const int32 From = FromMap() >= 0 ? FromMap() : HomeTile();
			Route.Add(From);
			for (const int32 Tile : Home->caravans().findPath(From, Target, Home->caravans().season()))
			{
				Route.Add(Tile);
			}
			break;
		}
		case ETravelMode::Pods:
			Plan = colony::planPods(*Home, MakeLoad());
			break;
		case ETravelMode::Shuttle:
		{
			colony::AircraftCommand Command;
			Command.action = colony::AircraftAction::Travel;
			Command.id = FindShuttle();
			Command.map = FromMap();
			Command.tile = Target;
			Command.pawn = FindPilot(Command.id);
			Plan = colony::planShuttle(*Home, Command);
			break;
		}
	}
	return Plan;
}

// ---- What a click does -------------------------------------------------------------------------

bool UTravelPanelSubsystem::OpenPlanner(int32 Tile)
{
	SyncWithSim();
	const colony::Sim* Home = GetHome();
	if (!Home || Tile < 0 || Tile >= Home->world()->tileCount())
	{
		return false;
	}
	bPlaceWindow = bPlaceWindow || !bPlanner;
	if (!bPlanner && People.IsEmpty() && GetBridge())
	{
		// The party is who goes unless another pick is made (docs/design/party.md).
		for (const colony::ThingView& View : GetBridge()->GetCurrentSnapshot().things)
		{
			if (View.party != 0 && !View.dead && !View.downed)
			{
				People.Add(View.id);
			}
		}
	}
	bPlanner = true;
	Target = Tile;
	// The window goes where the map's picked tile is, so that has to be this one.
	if (UWorldScreenSubsystem* Screen = GetWorld()->GetSubsystem<UWorldScreenSubsystem>())
	{
		Screen->SelectTile(Tile);
	}
	Touch();
	return true;
}

void UTravelPanelSubsystem::ClosePlanner()
{
	bPlanner = false;
	Route.Reset();
}

void UTravelPanelSubsystem::SetTarget(int32 Tile)
{
	if (Target != Tile)
	{
		Target = Tile;
		Touch();
	}
}

void UTravelPanelSubsystem::SetMode(ETravelMode NewMode)
{
	Mode = NewMode;
	Touch();
}

void UTravelPanelSubsystem::SetPerson(colony::Entity Pawn, bool bGoes)
{
	SyncWithSim();
	if (bGoes)
	{
		People.AddUnique(Pawn);
	}
	else
	{
		People.Remove(Pawn);
	}
	Touch();
}

void UTravelPanelSubsystem::SetStacks(colony::DefId Def, int32 Stacks)
{
	for (const FTravelGoods& Kind : GetGoods())
	{
		if (Kind.Def == Def)
		{
			Taken.Add(Def.value, FMath::Clamp(Stacks, 0, Kind.Stacks.Num()));
			Touch();
			return;
		}
	}
}

int32 UTravelPanelSubsystem::GetStacks(colony::DefId Def) const
{
	const int32* Stacks = Taken.Find(Def.value);
	return Stacks ? *Stacks : 0;
}

void UTravelPanelSubsystem::PackFood()
{
	const colony::Sim* Home = GetHome();
	if (!Home)
	{
		return;
	}
	GetGoods();
	// Meals before raw food, the least raw food last; never what they'd only eat starving (rank 1: hay, kibble).
	TArray<colony::DefId> Kinds;
	for (const FTravelGoods& Kind : Goods)
	{
		if (Kind.FoodRank >= 2)
		{
			Kinds.Add(Kind.Def);
			Taken.Add(Kind.Def.value, 0);
		}
	}
	for (const colony::DefId Def : Kinds)
	{
		const FTravelGoods* Kind = Goods.FindByPredicate([Def](const FTravelGoods& Each) { return Each.Def == Def; });
		for (int32 Stacks = 1; Kind && Stacks <= Kind->Stacks.Num(); ++Stacks)
		{
			const colony::TravelPlan Now = colony::planCaravan(*Home, MakeForm());
			if (Now.seconds > 0.0 && Now.foodDays * colony::kSecondsPerDay >= 2.0 * Now.seconds)
			{
				Touch();
				return;
			}
			Taken.Add(Def.value, Stacks);
			const colony::TravelPlan With = colony::planCaravan(*Home, MakeForm());
			if (With.massKg > With.capacityKg)
			{
				Taken.Add(Def.value, Stacks - 1);
				break;
			}
		}
	}
	Touch();
}

bool UTravelPanelSubsystem::Send()
{
	bPlanDirty = true;
	if (!GetPlan().ok())
	{
		return false;
	}
	const FString Where = PlaceName(Target);
	switch (Mode)
	{
		case ETravelMode::Foot:
			Submit(MakeForm());
			ScreenNotices::Add(FString::Printf(TEXT("%s set out for %s."), *TvPeople(Plan.people), *Where), FColor(94, 212, 168), 5.0f, TvNoticeKey);
			break;
		case ETravelMode::Pods:
			Submit(MakeLoad());
			ScreenNotices::Add(TEXT("The pods are being loaded. Launch them from the world map when they are ready."), FColor(94, 212, 168), 6.0f, TvNoticeKey);
			break;
		case ETravelMode::Shuttle:
		{
			const uint32 Shuttle = FindShuttle();
			const colony::Sim* Sim = GetBridge()->GetSim();
			const colony::Aircraft* Machine = Sim ? Sim->aircraft().find(Shuttle) : nullptr;
			if (!Machine)
			{
				return false;
			}
			const int32 Going = Plan.people;
			colony::AircraftCommand Travel;
			Travel.action = colony::AircraftAction::Travel;
			Travel.id = Shuttle;
			Travel.tile = Target;
			if (Machine->rider == colony::kNoEntity)
			{
				// Not through Submit: both have to land in the same step, or a paused game takes one without the other.
				colony::AircraftCommand Mount;
				Mount.action = colony::AircraftAction::Mount;
				Mount.id = Shuttle;
				Mount.pawn = FindPilot(Shuttle);
				GetBridge()->Submit(Mount);
				++Stats.CommandsSent;
			}
			Submit(Travel);
			ScreenNotices::Add(FString::Printf(TEXT("The shuttle takes off for %s, %s aboard."), *Where, *TvPeople(Going)), FColor(94, 212, 168), 5.0f, TvNoticeKey);
			break;
		}
	}
	People.Reset();
	Taken.Reset();
	ClosePlanner();
	return true;
}

bool UTravelPanelSubsystem::CallToShuttle()
{
	USimSubsystem* Bridge = GetBridge();
	const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
	const colony::Aircraft* Machine = Sim ? Sim->aircraft().find(FindShuttle()) : nullptr;
	if (!Machine || People.IsEmpty())
	{
		return false;
	}
	// A free cell each, close round the shuttle: the pilot has to reach its hatch, the others only come near.
	std::vector<colony::CellPos> Spots;
	const colony::CellPos Middle{FMath::FloorToInt32(Machine->x), FMath::FloorToInt32(Machine->y), 0};
	for (int32 Ring = 1; Ring <= 6 && static_cast<int32>(Spots.size()) < People.Num(); ++Ring)
	{
		for (int32 DY = -Ring; DY <= Ring; ++DY)
		{
			for (int32 DX = -Ring; DX <= Ring; ++DX)
			{
				const colony::CellPos Cell{Middle.x + DX, Middle.y + DY, 0};
				if (FMath::Max(FMath::Abs(DX), FMath::Abs(DY)) == Ring && Sim->map().inBounds(Cell) && Sim->map().walkable(Cell))
				{
					Spots.push_back(Cell);
				}
			}
		}
	}
	const colony::Entity Pilot = FindPilot(Machine->id);
	TArray<colony::Entity> Order = People;
	if (Order.Remove(Pilot) > 0)
	{
		Order.Insert(Pilot, 0);
	}
	const colony::Entity Rider = Machine->rider;
	int32 Called = 0;
	for (const colony::Entity Pawn : Order)
	{
		if (Pawn == Rider || Called >= static_cast<int32>(Spots.size()))
		{
			continue;
		}
		const colony::Fighter* Fighter = Sim->things().registry().try_get<colony::Fighter>(Pawn);
		if (!Fighter || !Fighter->drafted)
		{
			Bridge->Submit(colony::DraftCommand{Pawn, true});
			++Stats.CommandsSent;
		}
		Bridge->Submit(colony::MoveOrderCommand{Pawn, Spots[static_cast<size_t>(Called)]});
		++Stats.CommandsSent;
		++Called;
	}
	Touch();
	if (Bridge->GetSpeed() == 0)
	{
		Bridge->StepOnce();
	}
	return Called > 0;
}

bool UTravelPanelSubsystem::OrderCaravan(int32 Caravan, const TCHAR* Action, int32 Tile)
{
	const colony::Sim* Home = GetHome();
	if (!Home)
	{
		return false;
	}
	colony::CaravanCommand Command;
	Command.action = TCHAR_TO_UTF8(Action);
	Command.caravan = Caravan;
	Command.tile = Tile;
	if (!colony::planCaravan(*Home, Command).ok())
	{
		return false;
	}
	Submit(Command);
	return true;
}

bool UTravelPanelSubsystem::LaunchPods(int32 Group, int32 Tile, const TCHAR* Arrival)
{
	const colony::Sim* Home = GetHome();
	colony::PodCommand Command;
	Command.action = "Launch";
	Command.group = Group;
	Command.tile = Tile;
	Command.arrival = TCHAR_TO_UTF8(Arrival);
	// The launch is the colony's: another map has no pods of its own.
	if (!Home || FromMap() >= 0 || !colony::planPods(*Home, Command).ok())
	{
		return false;
	}
	Submit(Command);
	ScreenNotices::Add(FString::Printf(TEXT("The pods are off to %s."), *PlaceName(Tile)), FColor(94, 212, 168), 5.0f, TvNoticeKey);
	return true;
}

bool UTravelPanelSubsystem::CancelPods(int32 Group)
{
	const colony::Sim* Home = GetHome();
	colony::PodCommand Command;
	Command.action = "Cancel";
	Command.group = Group;
	if (!Home || FromMap() >= 0 || !colony::planPods(*Home, Command).ok())
	{
		return false;
	}
	Submit(Command);
	return true;
}

void UTravelPanelSubsystem::SetMarkedPlaces(const TArray<FTravelPlace>& NewPlaces)
{
	Places.Reset();
	const colony::Sim* Home = GetHome();
	if (!Home)
	{
		return;
	}
	PlacesSeed = Home->world()->seed();
	for (const FTravelPlace& Place : NewPlaces)
	{
		if (Place.Tile >= 0 && Place.Tile < Home->world()->tileCount() && Place.Tile != HomeTile())
		{
			Places.Add(Place);
		}
	}
}

bool UTravelPanelSubsystem::LookAt(int32 Tile)
{
	USimSubsystem* Bridge = GetBridge();
	if (!Bridge)
	{
		return false;
	}
	// Following the player's own colonist would pull the view back at once; it goes on again on the map they are on.
	Bridge->SetFollowProtagonist(false);
	const bool bLooking = Bridge->ViewMap(Tile);
	if (const colony::Sim* Sim = Bridge->GetSim())
	{
		for (const auto [Pawn, Colonist] : Sim->things().registry().view<const colony::Colonist>().each())
		{
			if (Colonist.protagonist && Sim->things().spawned(Pawn))
			{
				Bridge->SetFollowProtagonist(true);
				break;
			}
		}
	}
	SyncWithSim();
	return bLooking;
}

bool UTravelPanelSubsystem::BringHome(int32 Tile)
{
	if (!LookAt(Tile) || !OpenPlanner(HomeTile()))
	{
		return false;
	}
	TArray<colony::Entity> Here;
	GetPeople(Here);
	const colony::Sim* Home = GetHome();
	for (const colony::Entity Pawn : Here)
	{
		if (Home && colony::caravanJoinProblem(*Home, FromMap(), Pawn).empty())
		{
			People.AddUnique(Pawn);
		}
	}
	Touch();
	return true;
}

// ---- On the world map --------------------------------------------------------------------------

void UTravelPanelSubsystem::DrawOnMap(const FTravelMapView& View)
{
	Stats.TripsOnMap = 0;
	Stats.PlacesOnMap = 0;
	const colony::Sim* Home = GetHome();
	if (!Home || !View.World || View.World->seed() != Home->world()->seed())
	{
		return;
	}
	ImDrawList* Draw = ImGui::GetWindowDrawList();
	const float Stroke = FMath::Max(1.5f, 2.0f * View.Scale);
	const float Radius = FMath::Max(7.0f * View.Scale, View.TileSize * 0.28f);
	const auto Centre = [&View](int32 Tile)
	{
		const FVector2D At = UWorldScreenSubsystem::TileCentre(*View.World, View.Left, View.Top, View.TileSize, Tile);
		return ImVec2(static_cast<float>(At.X), static_cast<float>(At.Y));
	};
	// Tiles more than half the world apart are neighbours the other way round: no line right across the map.
	const auto Wraps = [&View](int32 A, int32 B) { return FMath::Abs(View.World->tileX(A) - View.World->tileX(B)) > View.World->width() / 2; };
	const auto Line = [&](int32 A, int32 B, ImU32 Color)
	{
		if (A >= 0 && B >= 0 && !Wraps(A, B))
		{
			Draw->AddLine(Centre(A), Centre(B), IM_COL32(0, 0, 0, 150), Stroke + 2.0f);
			Draw->AddLine(Centre(A), Centre(B), Color, Stroke);
		}
	};
	const auto Between = [&](int32 A, int32 B, float Alpha)
	{
		const ImVec2 From = Centre(A);
		if (B < 0 || Wraps(A, B))
		{
			return From;
		}
		const ImVec2 To = Centre(B);
		return ImVec2(FMath::Lerp(From.x, To.x, Alpha), FMath::Lerp(From.y, To.y, Alpha));
	};
	const auto Marker = [&](const ImVec2& At, ImU32 Color, int32 Count)
	{
		Draw->AddCircleFilled(At, Radius + 2.0f, IM_COL32(6, 10, 8, 235));
		Draw->AddCircleFilled(At, Radius, Color);
		const FTCHARToUTF8 Number(*FString::FromInt(Count));
		const ImVec2 Size = ImGui::CalcTextSize(Number.Get());
		const float Fit = FMath::Min(ImGui::GetFontSize(), Radius * 1.5f);
		const float Shrink = Fit / ImGui::GetFontSize();
		Draw->AddText(ImGui::GetFont(), Fit, ImVec2(At.x - Size.x * Shrink * 0.5f, At.y - Size.y * Shrink * 0.5f), IM_COL32(10, 16, 13, 255), Number.Get());
		++Stats.TripsOnMap;
	};
	const ImU32 Jade = IM_COL32(94, 212, 168, 255);
	const ImU32 Sand = IM_COL32(255, 214, 120, 255);
	const ImU32 Sky = IM_COL32(150, 205, 255, 255);

	TargetX = Target >= 0 ? Centre(Target).x : 0.0f;
	// Places the main character can fast travel to: a small jade ring at the hexagon's foot, clear of the markers in its middle.
	for (const colony::TravelPoint& Point : Home->fastTravel().points)
	{
		if (Point.tile >= 0 && Point.tile < View.World->tileCount())
		{
			const ImVec2 Middle = Centre(Point.tile);
			const ImVec2 At(Middle.x, Middle.y + View.TileSize * 0.36f);
			const float Ring = FMath::Max(2.5f, View.TileSize * 0.09f);
			Draw->AddCircleFilled(At, Ring + 1.5f, IM_COL32(6, 10, 8, 235));
			Draw->AddCircleFilled(At, Ring, Jade);
		}
	}
	// Marked places: an amber diamond with its name on a dark strip.
	for (const FTravelPlace& Place : Places)
	{
		if (PlacesSeed != View.World->seed())
		{
			break;
		}
		const ImVec2 At = Centre(Place.Tile);
		const float Arm = Radius * 1.25f;
		Draw->AddNgonFilled(At, Arm + 2.5f, IM_COL32(6, 10, 8, 235), 4);
		Draw->AddNgonFilled(At, Arm, IM_COL32(255, 176, 60, 255), 4);
		const FTCHARToUTF8 Name(*Place.Name);
		const ImVec2 Size = ImGui::CalcTextSize(Name.Get());
		// Left of it when the name would run off the map.
		const float Edge = Draw->GetClipRectMax().x;
		const float X = At.x + Arm + 6.0f + Size.x + 6.0f > Edge ? At.x - Arm - 6.0f - Size.x : At.x + Arm + 6.0f;
		Draw->AddRectFilled(ImVec2(X - 4.0f, At.y - Size.y * 0.5f - 2.0f), ImVec2(X + Size.x + 4.0f, At.y + Size.y * 0.5f + 2.0f), IM_COL32(6, 10, 8, 215), 3.0f);
		Draw->AddText(ImVec2(X, At.y - Size.y * 0.5f), IM_COL32(255, 214, 140, 255), Name.Get());
		++Stats.PlacesOnMap;
	}

	// The way of the trip being planned, dotted at each tile.
	if (bPlanner && Mode == ETravelMode::Foot)
	{
		for (int32 Index = 1; Index < Route.Num(); ++Index)
		{
			Line(Route[Index - 1], Route[Index], IM_COL32(94, 212, 168, 200));
			Draw->AddCircleFilled(Centre(Route[Index]), Stroke * 1.4f, Jade);
		}
	}
	else if (bPlanner && Target >= 0)
	{
		Line(FromMap() >= 0 ? FromMap() : HomeTile(), Target, IM_COL32(150, 205, 255, 200));
	}
	// The other maps the colony has been to: a ring.
	for (const colony::OtherMap& Other : Home->otherMaps())
	{
		Draw->AddCircle(Centre(Other.tile), Radius * 1.35f, Jade, 0, Stroke);
	}
	for (const colony::Caravan& Caravan : Home->caravans().caravans())
	{
		if (Caravan.state == colony::CaravanState::Forming)
		{
			continue;  // still walking off the map
		}
		int32 At = Caravan.tile;
		for (const int Next : Caravan.path)
		{
			Line(At, Next, Sand);
			At = Next;
		}
		const float Alpha = Caravan.cost > 0.0 ? static_cast<float>(FMath::Clamp(Caravan.progress / Caravan.cost, 0.0, 1.0)) : 0.0f;
		Marker(Between(Caravan.tile, Caravan.path.empty() ? -1 : Caravan.path.front(), Alpha), Sand, static_cast<int32>(Caravan.members.size()));
	}
	for (const colony::PodFlight& Flight : Home->pods().flights())
	{
		Line(Flight.from, Flight.to, Sky);
		const float Alpha = Flight.seconds > 0.0 ? static_cast<float>(FMath::Clamp(Flight.progress / Flight.seconds, 0.0, 1.0)) : 0.0f;
		Marker(Between(Flight.from, Flight.to, Alpha), Sky, static_cast<int32>(Flight.pawns.size()));
	}
	for (const colony::ShuttleTrip& Trip : Home->shuttleTrips())
	{
		const int32 From = Trip.fromMap < 0 ? HomeTile() : Trip.fromMap;
		Line(From, Trip.to, Sky);
		const float Alpha = Trip.stage == 0 ? 0.0f : Trip.stage == 2 ? 1.0f : static_cast<float>(FMath::Clamp(Trip.progress / FMath::Max(Trip.seconds, 1.0), 0.0, 1.0));
		Marker(Between(From, Trip.to, Alpha), Sky, static_cast<int32>(Trip.pawns.size()) + (Trip.stage == 0 ? 1 : 0));
	}
}

// ---- The Travel part of the right panel --------------------------------------------------------

void UTravelPanelSubsystem::DrawSection(int32 SelectedTile, float Scale)
{
	SyncWithSim();
	const colony::Sim* Home = GetHome();
	if (!Home)
	{
		return;
	}
	++Stats.SectionFrames;
	const float Wide = ImGui::GetContentRegionAvail().x;
	ColonyHud::Heading(TEXT("Travel"));
	const int32 From = FromMap();
	if (From >= 0)
	{
		ColonyHud::TextColored(ColonyHud::Accent(), FString::Printf(TEXT("You are looking at %s."), *PlaceName(From)));
		if (TvButton(TEXT("Back to the colony"), FString(), TEXT("Shows the colony's own map again. Everyone there carries on."), Wide))
		{
			LookAt(-1);
		}
	}
	DrawFastTravel(SelectedTile, Scale);
	const int32 Here = From >= 0 ? From : HomeTile();
	FString WhyNot;
	if (SelectedTile < 0)
	{
		WhyNot = TEXT("Click a place on the map first.");
	}
	else if (SelectedTile == Here)
	{
		WhyNot = TEXT("They are here already. Click another place on the map.");
	}
	else if (SelectedTile != HomeTile() && !Home->world()->canVisit(SelectedTile))
	{
		WhyNot = TEXT("Nobody can go there: it is water or impassable mountains.");
	}
	if (TvButton(SelectedTile == HomeTile() && From >= 0 ? TEXT("Send people home") : TEXT("Send people here"), WhyNot,
			TEXT("Pick who goes, what they take and how: on foot, by transport pod or by shuttle."), Wide, true))
	{
		OpenPlanner(SelectedTile);
	}
	// Who lives there, before anybody walks for days.
	if (SelectedTile >= 0 && Home->world()->tile(SelectedTile).settlement != colony::kNoSettlement)
	{
		const std::string& Faction = Home->world()->settlements()[static_cast<size_t>(Home->world()->tile(SelectedTile).settlement)].faction;
		const colony::Def* Def = Home->defs().find("Factions", Faction);
		if (Home->trade().relation(Faction) == colony::Relation::Hostile)
		{
			ColonyHud::TextColored(ColonyHud::Bad(), TEXT("Enemies live here. They will attack anyone you send."));
		}
		else
		{
			ColonyHud::TextColored(ColonyHud::TextDim(), Def && Def->flag("canTrade") ? TEXT("They are friendly enough to trade. Bring silver or goods to sell.") : TEXT("They let visitors in, but don't trade."));
		}
	}
	DrawPlaces(Scale);
	DrawPodGroups(SelectedTile, Scale);
	DrawTrips(SelectedTile, Scale);
	DrawOtherMaps(Scale);
}

bool UTravelPanelSubsystem::FastTravel(uint32 Point)
{
	UColonyHudSubsystem* Hud = GetWorld() ? GetWorld()->GetSubsystem<UColonyHudSubsystem>() : nullptr;
	FString WhyNot;
	const bool bWent = Hud && Hud->FastTravelTo(Point, WhyNot);
	FastWhyAt = -1.0;  // why not shows bottom right, as for any order
	return bWent;
}

const FString& UTravelPanelSubsystem::WhyNotFast(uint32 Point)
{
	const double Now = FPlatformTime::Seconds();
	if (FastWhyAt < 0.0 || Now - FastWhyAt > 0.5)
	{
		FastWhyAt = Now;
		FastWhy.Reset();
	}
	if (const FString* Known = FastWhy.Find(Point))
	{
		return *Known;
	}
	const colony::Sim* Home = GetHome();
	return FastWhy.Add(Point, Home ? Reason(Home->fastTravelProblem(Point)) : FString(TEXT("There is no game running.")));
}

void UTravelPanelSubsystem::DrawFastTravel(int32 SelectedTile, float Scale)
{
	const colony::Sim* Home = GetHome();
	Stats.FastPointsListed = 0;
	if (!Home || Home->time().steps == 0)
	{
		return;
	}
	const float Wide = ImGui::GetContentRegionAvail().x;
	uint32 Go = 0;
	bool bGo = false;
	const TCHAR* const Tip = TEXT("Your main character is there at once. No time passes. Your party comes along; the others stay where they are.");
	// A copy, since going there can unlock another. By kind: the city's landmarks, towns, the rest; the picked tile's are lit.
	const std::vector<colony::TravelPoint> Points = Home->fastTravel().points;
	const auto IsPicked = [&](const colony::TravelPoint& Point) { return (Point.tile < 0 ? HomeTile() : Point.tile) == SelectedTile; };
	const auto Name = [this](const colony::TravelPoint& Point)
	{
		const FString Own = TvCapital(UTF8_TO_TCHAR(Point.name.c_str()));
		const bool bWhere = Point.kind == colony::TravelPointKind::Site || Point.kind == colony::TravelPointKind::Landmark;
		return !bWhere ? Own
			: Point.tile < 0 ? Own + TEXT(" (near the colony)") : FString::Printf(TEXT("%s (%s)"), *Own, *PlaceName(Point.tile));
	};
	const auto Row = [&](uint32 Id, const FString& Label, bool bLit)
	{
		ImGui::PushID(static_cast<int>(Id));
		if (TvButton(Label, WhyNotFast(Id), Tip, Wide, bLit))
		{
			Go = Id;
			bGo = true;
		}
		ImGui::PopID();
		++Stats.FastPointsListed;
	};
	const auto Group = [&](const TCHAR* Title, auto&& Belongs)
	{
		bool bFirst = true;
		for (const colony::TravelPoint& Point : Points)
		{
			if (!Belongs(Point.kind))
			{
				continue;
			}
			if (bFirst)
			{
				ColonyHud::TextColored(ColonyHud::TextDim(), Title);
				bFirst = false;
			}
			Row(Point.id, Name(Point), IsPicked(Point));
		}
	};
	ColonyHud::TextColored(ColonyHud::Accent(), TEXT("Fast travel"));
	Row(colony::kBasePoint, TEXT("Home base"), SelectedTile == HomeTile());
	Group(TEXT("In the city"), [](colony::TravelPointKind Kind) { return Kind == colony::TravelPointKind::Landmark; });
	Group(TEXT("Towns"), [](colony::TravelPointKind Kind) { return Kind == colony::TravelPointKind::Town; });
	Group(TEXT("Special places"), [](colony::TravelPointKind Kind) { return Kind == colony::TravelPointKind::Site || Kind == colony::TravelPointKind::Place; });
	if (Points.empty())
	{
		ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Get to a town, a landmark of the city or a special place yourself once, on foot, mounted, driving or by train. From then on you can go there from here."));
	}
	if (const FString& Why = WhyNotFast(colony::kBasePoint); !Why.IsEmpty() && Why != TEXT("You are there already."))
	{
		ColonyHud::TextColored(ColonyHud::Warn(), Why);
	}
	// Something the player should know first: said here, and the same place has to be asked for again.
	if (bFastAsk)
	{
		ColonyHud::TextColored(ColonyHud::Warn(), FastAskText);
		if (TvButton(TEXT("Go anyway"), WhyNotFast(FastAsk), FString(), Wide * 0.5f, true))
		{
			bFastAsk = false;
			FastTravel(FastAsk);
		}
		ImGui::SameLine();
		if (TvButton(TEXT("Stay"), FString(), FString(), Wide * 0.45f, false))
		{
			bFastAsk = false;
		}
	}
	ImGui::Dummy(ImVec2(1.0f, 4.0f * Scale));
	ImGui::Separator();
	if (bGo)
	{
		const std::string Warning = Home->fastTravelWarning(Go);
		bFastAsk = !Warning.empty();
		if (bFastAsk)
		{
			FastAsk = Go;
			FastAskText = Reason(Warning);
		}
		else
		{
			FastTravel(Go);
		}
	}
}

void UTravelPanelSubsystem::DrawPlaces(float Scale)
{
	const colony::Sim* Home = GetHome();
	if (Places.IsEmpty() || PlacesSeed != Home->world()->seed())
	{
		return;
	}
	ImGui::Separator();
	ColonyHud::TextColored(ColonyHud::Accent(), TEXT("Marked places"));
	const int32 Here = FromMap() >= 0 ? FromMap() : HomeTile();
	for (int32 Index = 0; Index < Places.Num(); ++Index)
	{
		const FTravelPlace& Place = Places[Index];
		ImGui::PushID(Index);
		ColonyHud::Text(Place.Name);
		const FString WhyNot = Place.Tile == Here ? FString(TEXT("They are here already."))
			: Home->world()->canVisit(Place.Tile) ? FString() : FString(TEXT("Nobody can go there: it is water or impassable mountains."));
		if (TvButton(TEXT("Send people there"), WhyNot, TEXT("Picks this place on the map and opens the trip window for it."), 230.0f * Scale))
		{
			OpenPlanner(Place.Tile);
		}
		ImGui::PopID();
	}
}

void UTravelPanelSubsystem::DrawTrips(int32 SelectedTile, float Scale)
{
	const colony::Sim* Home = GetHome();
	UWorldScreenSubsystem* Screen = GetWorld()->GetSubsystem<UWorldScreenSubsystem>();
	if (Home->caravans().caravans().empty() && Home->pods().flights().empty() && Home->shuttleTrips().empty())
	{
		return;
	}
	ImGui::Separator();
	ColonyHud::TextColored(ColonyHud::Accent(), TEXT("On the road"));
	// A copy: an order below can end a caravan while the list is drawn.
	const std::vector<colony::Caravan> Caravans = Home->caravans().caravans();
	for (const colony::Caravan& Caravan : Caravans)
	{
		ImGui::PushID(Caravan.id);
		FString Who;
		for (const colony::CaravanWalker& Walker : Caravan.members)
		{
			Who += (Who.IsEmpty() ? TEXT("") : TEXT(", ")) + PersonName(Walker.pawn, true);
		}
		ColonyHud::Text(Who);
		colony::CaravanCommand Ask;
		Ask.caravan = Caravan.id;
		const uint8 State = static_cast<uint8>(Caravan.state);
		if (State == TvForming)
		{
			ColonyHud::TextColored(ColonyHud::TextDim(), FString::Printf(TEXT("Walking off the map, bound for %s."), *PlaceName(Caravan.destination)));
		}
		else if (State == TvTravelling || State == TvResting)
		{
			Ask.action = "Move";
			Ask.tile = Caravan.destination;
			const colony::TravelPlan Rest = colony::planCaravan(*Home, Ask);
			const FString Left = Rest.seconds > 0.0 ? TEXT(", ") + TvSpan(Rest.seconds) + TEXT(" to go") : FString();
			ColonyHud::TextColored(ColonyHud::TextDim(), FString::Printf(TEXT("%s%s%s."), State == TvResting ? TEXT("Camped for the night, bound for ") : TEXT("On the way to "),
				*PlaceName(Caravan.destination), *Left));
			if (Rest.seconds < 0.0)
			{
				ColonyHud::TextColored(ColonyHud::Bad(), TEXT("They can't move: the load is too heavy."));
			}
			else if (Rest.hungry())
			{
				ColonyHud::TextColored(ColonyHud::Warn(), FString::Printf(TEXT("Food for %s: they will go hungry."), *TvSpan(Rest.foodDays * colony::kSecondsPerDay)));
			}
		}
		else
		{
			ColonyHud::TextColored(ColonyHud::TextDim(), FString::Printf(TEXT("Waiting at %s."), *PlaceName(Caravan.tile)));
		}
		const auto Why = [&](const char* Action, int32 Tile)
		{
			Ask.action = Action;
			Ask.tile = Tile;
			return Reason(colony::planCaravan(*Home, Ask).problem);
		};
		if (State != TvForming)
		{
			if (Caravan.tile != HomeTile() && Caravan.state == colony::CaravanState::Waiting)
			{
				if (TvButton(TEXT("Go in"), Why("Visit", -1), TEXT("They walk onto the land there. You can look at it, trade with its people, and send them home again.")))
				{
					const int32 There = Caravan.tile;
					if (OrderCaravan(Caravan.id, TEXT("Visit")) && Screen)
					{
						// The map is made on the sim's next step; the list of other places then has its Look button.
						Screen->SelectTile(There);
					}
				}
				TvNextButton(TEXT("Come home"));
			}
			if (Caravan.destination != HomeTile())
			{
				if (TvButton(TEXT("Come home"), Why("Move", HomeTile()), TEXT("They turn round and walk back to the colony.")))
				{
					OrderCaravan(Caravan.id, TEXT("Move"), HomeTile());
				}
				TvNextButton(TEXT("Stop"));
			}
			if (Caravan.state != colony::CaravanState::Waiting && TvButton(TEXT("Stop"), Why("Stop", -1), TEXT("They wait where they are until told to go on.")))
			{
				OrderCaravan(Caravan.id, TEXT("Stop"));
			}
			if (SelectedTile >= 0 && SelectedTile != Caravan.tile && SelectedTile != Caravan.destination && SelectedTile != HomeTile())
			{
				TvNextButton(TEXT("Go to the picked place"));
				if (TvButton(TEXT("Go to the picked place"), Why("Move", SelectedTile), FString::Printf(TEXT("They go to %s instead."), *PlaceName(SelectedTile))))
				{
					OrderCaravan(Caravan.id, TEXT("Move"), SelectedTile);
				}
			}
		}
		ImGui::Dummy(ImVec2(1.0f, 4.0f * Scale));
		ImGui::PopID();
	}
	for (const colony::PodFlight& Flight : Home->pods().flights())
	{
		ColonyHud::Text(FString::Printf(TEXT("Transport pods to %s: %s, landing in %s."), *PlaceName(Flight.to),
			Flight.pawns.empty() ? TEXT("goods only") : *TvPeople(static_cast<int32>(Flight.pawns.size())), *TvSpan(FMath::Max(0.0, Flight.seconds - Flight.progress))));
	}
	for (const colony::ShuttleTrip& Trip : Home->shuttleTrips())
	{
		ColonyHud::Text(Trip.stage == 0 ? FString::Printf(TEXT("The shuttle is leaving for %s."), *PlaceName(Trip.to))
						: Trip.stage == 2 ? FString::Printf(TEXT("The shuttle is landing at %s."), *PlaceName(Trip.to))
										  : FString::Printf(TEXT("The shuttle is on its way to %s."), *PlaceName(Trip.to)));
	}
}

void UTravelPanelSubsystem::DrawPodGroups(int32 SelectedTile, float Scale)
{
	const colony::Sim* Home = GetHome();
	if (Home->pods().groups().empty())
	{
		return;
	}
	ImGui::Separator();
	ColonyHud::TextColored(ColonyHud::Accent(), TEXT("Transport pods"));
	const bool bAway = FromMap() >= 0;
	const std::vector<colony::PodGroup> Groups = Home->pods().groups();
	for (const colony::PodGroup& Group : Groups)
	{
		ImGui::PushID(Group.id + 100000);
		const int32 Aboard = static_cast<int32>(std::count_if(Group.passengers.begin(), Group.passengers.end(), [](const colony::PodWalker& Walker) { return Walker.walk == 3; }));
		const FString Load = FString::Printf(TEXT("%d of %d people and %d of %d stacks are in"), Aboard, static_cast<int32>(Group.passengers.size()),
			static_cast<int32>(Group.loaded.size()), static_cast<int32>(Group.loaded.size() + Group.wanted.size()));
		ColonyHud::Text(FString::Printf(TEXT("%d %s: %s"), static_cast<int32>(Group.pods.size()), Group.pods.size() == 1 ? TEXT("pod") : TEXT("pods"),
			Group.state == colony::PodGroupState::Ready ? TEXT("ready to launch") : Group.state == colony::PodGroupState::Boarding ? TEXT("people are getting in") : TEXT("being loaded")));
		ColonyHud::TextColored(ColonyHud::TextDim(), Load + TEXT("."));
		const int32 Range = Home->pods().rangeOf(Group);
		ColonyHud::TextColored(Range < 0 ? ColonyHud::Warn() : ColonyHud::TextDim(), Range < 0 ? FString(TEXT("The launcher has no chemfuel.")) : FString::Printf(TEXT("Fuel for %d tiles."), Range));
		const auto Launch = [&](const TCHAR* Label, const TCHAR* Arrival, const TCHAR* Tip)
		{
			colony::PodCommand Ask;
			Ask.action = "Launch";
			Ask.group = Group.id;
			Ask.tile = SelectedTile;
			Ask.arrival = TCHAR_TO_UTF8(Arrival);
			const FString Why = bAway ? FString(TEXT("Go back to the colony's map first."))
				: SelectedTile < 0	  ? FString(TEXT("Click where they should go on the map first."))
									  : Reason(colony::planPods(*Home, Ask).problem);
			if (TvButton(Label, Why, Tip))
			{
				LaunchPods(Group.id, SelectedTile, Arrival);
			}
		};
		// Only the ways down that make sense for the picked place.
		const bool bHome = SelectedTile == HomeTile();
		const bool bSettlement = SelectedTile >= 0 && Home->world()->tile(SelectedTile).settlement != colony::kNoSettlement;
		if (bHome || (Home->otherMap(SelectedTile) != nullptr && !bSettlement))
		{
			Launch(TEXT("Launch and land there"), TEXT("Land"), TEXT("The pods come down on the land there with everything in them."));
		}
		if (!bHome && !Group.passengers.empty())
		{
			Launch(TEXT("Launch to the picked place"), TEXT("Caravan"), TEXT("The people come down there with the goods and wait for your orders, as a caravan does."));
		}
		if (bSettlement && Group.passengers.empty())
		{
			Launch(TEXT("Launch as a gift"), TEXT("Gift"), TEXT("The goods are a present: the settlement's people like you better for it."));
		}
		if (!bHome && !bSettlement && Group.passengers.empty() && Home->otherMap(SelectedTile) == nullptr)
		{
			ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Goods alone can go to a settlement as a gift, or land on a place your people have been to."));
		}
		if (TvButton(TEXT("Unload"), bAway ? FString(TEXT("Go back to the colony's map first.")) : FString(), TEXT("Everything and everyone comes out of the pods again.")))
		{
			CancelPods(Group.id);
		}
		ImGui::Dummy(ImVec2(1.0f, 4.0f * Scale));
		ImGui::PopID();
	}
}

void UTravelPanelSubsystem::DrawOtherMaps(float Scale)
{
	const colony::Sim* Home = GetHome();
	if (Home->otherMaps().empty())
	{
		return;
	}
	ImGui::Separator();
	ColonyHud::TextColored(ColonyHud::Accent(), TEXT("Places you have been"));
	const int32 From = FromMap();
	for (size_t Index = 0; Index < Home->otherMaps().size(); ++Index)
	{
		const int32 Tile = Home->otherMaps()[Index].tile;
		int32 There = 0;
		const colony::Sim& Sim = *Home->otherMaps()[Index].sim;
		for (const auto [Pawn, Colonist] : Sim.things().registry().view<const colony::Colonist>().each())
		{
			(void)Colonist;
			There += Sim.things().spawned(Pawn) && Sim.fighters().factionOf(Pawn) == colony::kPlayerFaction ? 1 : 0;
		}
		ImGui::PushID(Tile);
		ColonyHud::Text(FString::Printf(TEXT("%s: %s"), *TvCapital(PlaceName(Tile)), There == 0 ? TEXT("nobody of yours there now") : *TvPeople(There)));
		bool bMoved = false;
		if (TvButton(TEXT("Look"), Tile == From ? FString(TEXT("You are looking at it.")) : FString(), TEXT("Shows that place on screen, as you left it. The colony carries on.")))
		{
			bMoved = true;
			LookAt(Tile);
		}
		if (There > 0 && !bMoved)
		{
			TvNextButton(TEXT("Bring them home"));
			if (TvButton(TEXT("Bring them home"), FString(), TEXT("Opens the trip window for the way home, with everyone there picked.")))
			{
				BringHome(Tile);
			}
		}
		ImGui::Dummy(ImVec2(1.0f, 4.0f * Scale));
		ImGui::PopID();
	}
}

// ---- The trip window ---------------------------------------------------------------------------

void UTravelPanelSubsystem::DrawPeopleList(float Width, float Height, float Scale)
{
	ImGui::BeginChild("##travelpeople", ImVec2(Width, Height), ImGuiChildFlags_Borders);
	ColonyHud::TextColored(ColonyHud::Accent(), TEXT("Who goes"));
	TArray<colony::Entity> Here;
	GetPeople(Here);
	const colony::Sim* Home = GetHome();
	const colony::Sim* Sim = GetBridge()->GetSim();
	const colony::Aircraft* Machine = Mode == ETravelMode::Shuttle && Sim ? Sim->aircraft().find(FindShuttle()) : nullptr;
	for (const colony::Entity Pawn : Here)
	{
		ImGui::PushID(static_cast<int32>(entt::to_integral(Pawn)));
		const bool bAtControls = Machine && Machine->rider == Pawn;
		FString Why;
		if (Mode == ETravelMode::Foot)
		{
			Why = Reason(colony::caravanJoinProblem(*Home, FromMap(), Pawn));
		}
		else if (Mode == ETravelMode::Pods)
		{
			Why = Reason(colony::podBoardProblem(*Home, Pawn));
		}
		bool bGoes = bAtControls || IsPersonGoing(Pawn);
		ImGui::BeginDisabled(!Why.IsEmpty() && !bGoes);
		if (ImGui::Checkbox(TCHAR_TO_UTF8(*PersonName(Pawn)), &bGoes) && !bAtControls)
		{
			SetPerson(Pawn, bGoes);
		}
		ImGui::EndDisabled();
		if (!Why.IsEmpty())
		{
			ColonyHud::Tip(Why);
			ColonyHud::TextColored(ColonyHud::Warn(), Why);
		}
		else if (bAtControls)
		{
			ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("At the controls."));
		}
		ImGui::PopID();
	}
	if (Here.IsEmpty())
	{
		ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("None of your people are on this map."));
	}
	if (Mode == ETravelMode::Foot && Home)
	{
		// What the colony does with its cars by itself (docs/design/road-traffic.md).
		ImGui::Separator();
		bool bCars = Home->roadTraffic().state().carsOn;
		if (ImGui::Checkbox("Take the cars along", &bCars))
		{
			Submit(colony::TrafficCommand{-1, "cars", bCars, 0});
		}
		ColonyHud::Tip(TEXT("If parked cars with fuel have seats for everybody and there is a road, they drive instead of walking, and bring the cars home again."));
		bool bOutings = Home->roadTraffic().state().outingsOn;
		if (ImGui::Checkbox("Days in town", &bOutings))
		{
			Submit(colony::TrafficCommand{-1, "outings", bOutings, 0});
		}
		ColonyHud::Tip(TEXT("Every few days two people with nothing urgent to do drive to a friendly town near by, eat there and come home the same day."));
	}
	ImGui::EndChild();
}

void UTravelPanelSubsystem::DrawGoodsList(float Width, float Height, float Scale)
{
	ImGui::BeginChild("##travelgoods", ImVec2(Width, Height), ImGuiChildFlags_Borders);
	if (Mode == ETravelMode::Shuttle)
	{
		ColonyHud::TextColored(ColonyHud::Accent(), TEXT("The shuttle"));
		const colony::Sim* Sim = GetBridge()->GetSim();
		const uint32 Shuttle = FindShuttle();
		const colony::Aircraft* Machine = Sim ? Sim->aircraft().find(Shuttle) : nullptr;
		const colony::AircraftSpec* Spec = Machine ? Sim->aircraft().spec(Machine->def) : nullptr;
		if (Spec)
		{
			ColonyHud::Text(FString::Printf(TEXT("It takes a pilot and %d more. They bring only what they carry on them."), Spec->passengers));
			ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("1. Tick who goes and call them to it."));
			ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("2. When they stand beside it, take off. Everyone within 8 m gets in."));
			const colony::Entity Pilot = FindPilot(Shuttle);
			FString Aboard = Machine->rider != colony::kNoEntity ? PersonName(Machine->rider) : FString();
			for (const colony::Entity Pawn : GetHome()->shuttlePassengers(Shuttle, FromMap(), Pilot))
			{
				Aboard += (Aboard.IsEmpty() ? TEXT("") : TEXT(", ")) + PersonName(Pawn);
			}
			ColonyHud::Text(FString::Printf(TEXT("Beside it or in it now: %s"), Aboard.IsEmpty() ? TEXT("nobody") : *Aboard));
			if (TvButton(TEXT("Call them to the shuttle"), People.IsEmpty() ? FString(TEXT("Tick who goes first.")) : FString(),
					TEXT("Drafts the people you ticked and walks them to the shuttle.")))
			{
				CallToShuttle();
			}
		}
		ImGui::EndChild();
		return;
	}
	ColonyHud::TextColored(ColonyHud::Accent(), TEXT("What they take"));
	if (Mode == ETravelMode::Foot)
	{
		ImGui::SameLine();
		if (TvButton(TEXT("Pack food"), People.IsEmpty() ? FString(TEXT("Tick who goes first.")) : FString(), TEXT("Takes enough food for the way there and back, meals first.")))
		{
			PackFood();
		}
	}
	const TArray<FTravelGoods> Listed = GetGoods();
	const float Row = ImGui::GetFrameHeight();
	if (ImGui::BeginTable("##travelgoodstable", 3, ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg, ImGui::GetContentRegionAvail()))
	{
		ImGui::TableSetupColumn("thing", ImGuiTableColumnFlags_WidthStretch);
		ImGui::TableSetupColumn("count", ImGuiTableColumnFlags_WidthFixed, 118.0f * Scale);
		ImGui::TableSetupColumn("buttons", ImGuiTableColumnFlags_WidthFixed, Row * 2.0f + 66.0f * Scale + ImGui::GetStyle().ItemSpacing.x * 2.0f);
		for (const FTravelGoods& Kind : Listed)
		{
			const int32 Stacks = GetStacks(Kind.Def);
			int32 Units = 0;
			for (int32 Index = 0; Index < FMath::Min(Stacks, Kind.Counts.Num()); ++Index)
			{
				Units += Kind.Counts[Index];
			}
			ImGui::PushID(static_cast<int32>(Kind.Def.value));
			ImGui::TableNextRow();
			ImGui::TableSetColumnIndex(0);
			ItemIconTile::Inline(GetWorld(), Kind.Def, Kind.Label, Row);
			ImGui::SameLine();
			ImGui::AlignTextToFramePadding();
			ImGui::PushStyleColor(ImGuiCol_Text, Stacks > 0 ? ColonyHud::TextMain() : ColonyHud::TextDim());
			ImGui::TextUnformatted(TCHAR_TO_UTF8(*Kind.Label));
			ImGui::PopStyleColor();
			ColonyHud::Tip(FString::Printf(TEXT("%s: %d in %d %s. Whole stacks are taken, the biggest first."), *Kind.Label, Kind.Total, Kind.Stacks.Num(),
				Kind.Stacks.Num() == 1 ? TEXT("stack") : TEXT("stacks")));
			ImGui::TableSetColumnIndex(1);
			ImGui::AlignTextToFramePadding();
			ImGui::TextColored(Stacks > 0 ? ColonyHud::Accent() : ColonyHud::TextDim(), "%d / %d", Units, Kind.Total);
			ImGui::TableSetColumnIndex(2);
			if (ImGui::Button("-", ImVec2(Row, Row)))
			{
				SetStacks(Kind.Def, Stacks - 1);
			}
			ColonyHud::Tip(TEXT("One stack less"));
			ImGui::SameLine();
			if (ImGui::Button("+", ImVec2(Row, Row)))
			{
				SetStacks(Kind.Def, Stacks + 1);
			}
			ColonyHud::Tip(TEXT("One stack more"));
			ImGui::SameLine();
			if (ImGui::Button(Stacks >= Kind.Stacks.Num() ? "None" : "All", ImVec2(56.0f * Scale, Row)))
			{
				SetStacks(Kind.Def, Stacks >= Kind.Stacks.Num() ? 0 : Kind.Stacks.Num());
			}
			ImGui::PopID();
		}
		ImGui::EndTable();
	}
	if (Listed.IsEmpty())
	{
		ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Nothing lies on this map that they could take."));
	}
	ImGui::EndChild();
}

void UTravelPanelSubsystem::DrawPlanLines(float Scale)
{
	const colony::TravelPlan& Now = GetPlan();
	if (Mode != ETravelMode::Shuttle)
	{
		// The load as a bar, red when it is too much.
		const float Share = Now.capacityKg > 0.0 ? static_cast<float>(Now.massKg / Now.capacityKg) : 0.0f;
		const FTCHARToUTF8 Load(*FString::Printf(TEXT("Load %.0f of %.0f kg"), Now.massKg, Now.capacityKg));
		ImGui::PushStyleColor(ImGuiCol_PlotHistogram, Share > 1.0f ? ColonyHud::Bad() : ColonyHud::AccentHover());
		ImGui::ProgressBar(FMath::Clamp(Share, 0.0f, 1.0f), ImVec2(-1.0f, 0.0f), Load.Get());
		ImGui::PopStyleColor();
		ColonyHud::Tip(Mode == ETravelMode::Foot ? TEXT("Each person carries 35 kg. The more they carry, the slower they walk.")
												 : TEXT("Each pod lifts 150 kg, the weight of the people in it included."));
	}
	if (Mode == ETravelMode::Foot)
	{
		if (Now.seconds > 0.0)
		{
			ColonyHud::Text(FString::Printf(TEXT("The way there takes %s once they are off the map, nights included: %s at normal speed."), *TvSpan(Now.seconds),
				*TvPlaySpan(Now.seconds, GetBridge() ? GetBridge()->GetDayMinutes() : colony::kBaseDayMinutes)));
			const FString Food = Now.foodDays > 0.0 ? FString::Printf(TEXT("Food for %s."), *TvSpan(Now.foodDays * colony::kSecondsPerDay)) : FString(TEXT("No food packed."));
			const bool bBoth = Now.foodDays * colony::kSecondsPerDay >= 2.0 * Now.seconds;
			ColonyHud::TextColored(Now.hungry() ? ColonyHud::Warn() : ColonyHud::TextMain(),
				Food + (Now.hungry() ? TEXT(" Not enough: they will go hungry on the way.") : bBoth ? TEXT(" Enough for there and back.") : TEXT(" Enough to get there, not to come back.")));
		}
	}
	else if (Mode == ETravelMode::Pods)
	{
		ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Haulers load the pods first. Then launch them from the panel on the right. The pods are used up."));
	}
	else if (Now.seconds > 0.0)
	{
		ColonyHud::Text(FString::Printf(TEXT("%s, %s in the air."), *TvPeople(Now.people), *TvSpan(Now.seconds)));
	}
}

void UTravelPanelSubsystem::DrawPlanner(int32 SelectedTile, const FVector2D& AreaMin, const FVector2D& AreaMax, float Scale)
{
	SyncWithSim();
	if (!bPlanner)
	{
		return;
	}
	const colony::Sim* Home = GetHome();
	if (!Home || !GetBridge()->GetSim())
	{
		ClosePlanner();
		return;
	}
	// Another tile clicked on the map while the window is open: they go there instead.
	if (SelectedTile >= 0)
	{
		SetTarget(SelectedTile);
	}
	++Stats.PlannerFrames;
	const float Inset = 10.0f * Scale;
	const float Wide = FMath::Min(static_cast<float>(AreaMax.X - AreaMin.X) - 2.0f * Inset, 900.0f * Scale);
	const float High = static_cast<float>(AreaMax.Y - AreaMin.Y) - 2.0f * Inset;
	if (bPlaceWindow)
	{
		// Beside the place it is for, not over it. It stays on that side until it is opened again.
		bPlaceWindow = false;
		bPlannerRight = TargetX < static_cast<float>(AreaMin.X) + Inset + Wide;
	}
	const float Left = bPlannerRight ? static_cast<float>(AreaMax.X) - Inset - Wide : static_cast<float>(AreaMin.X) + Inset;
	ImGui::SetCursorScreenPos(ImVec2(Left, static_cast<float>(AreaMin.Y) + Inset));
	ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.030f, 0.050f, 0.043f, 0.97f));
	const bool bDrawn = ImGui::BeginChild("##travelplanner", ImVec2(Wide, High), ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding);
	ImGui::PopStyleColor();
	if (!bDrawn)
	{
		ImGui::EndChild();
		return;
	}
	const FString From = FromMap() >= 0 ? FString::Printf(TEXT(" from %s"), *PlaceName(FromMap())) : FString();
	ColonyHud::Title(FString::Printf(TEXT("Trip%s to %s"), *From, *PlaceName(Target)));
	ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Click another place on the map to go there instead."));

	const auto ModeButton = [this](const TCHAR* Label, ETravelMode Which, const TCHAR* Tip)
	{
		if (TvButton(Label, WhyNotMode(Which), Tip, 0.0f, Mode == Which))
		{
			SetMode(Which);
		}
	};
	ModeButton(TEXT("On foot"), ETravelMode::Foot, TEXT("They walk, camping at night. Slow, but it costs nothing and carries goods."));
	ImGui::SameLine();
	ModeButton(TEXT("Transport pods"), ETravelMode::Pods, TEXT("Shot through the sky in minutes, one way. Burns chemfuel and uses the pods up."));
	ImGui::SameLine();
	ModeButton(TEXT("Shuttle"), ETravelMode::Shuttle, TEXT("Flies people there and can fly them back."));

	const float Foot = ImGui::GetFrameHeightWithSpacing() * 6.2f;
	const float ListHigh = FMath::Max(120.0f * Scale, ImGui::GetContentRegionAvail().y - Foot);
	const float PeopleWide = 230.0f * Scale;
	DrawPeopleList(PeopleWide, ListHigh, Scale);
	ImGui::SameLine();
	DrawGoodsList(ImGui::GetContentRegionAvail().x, ListHigh, Scale);

	DrawPlanLines(Scale);
	const FString Problem = Reason(GetPlan().problem);
	if (!Problem.IsEmpty())
	{
		ColonyHud::TextColored(ColonyHud::Bad(), Problem);
	}
	Stats.bSendEnabled = Problem.IsEmpty();
	const TCHAR* Go = Mode == ETravelMode::Foot ? TEXT("Send them") : Mode == ETravelMode::Pods ? TEXT("Load the pods") : TEXT("Take off");
	if (TvButton(Go, Problem, TEXT("They leave with what is picked above."), 220.0f * Scale, Problem.IsEmpty()))
	{
		Send();
	}
	ImGui::SameLine();
	if (ColonyHud::Button(TEXT("Cancel")))
	{
		ClosePlanner();
	}
	ImGui::EndChild();
}
