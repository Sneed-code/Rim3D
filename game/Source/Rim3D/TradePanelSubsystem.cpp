#include "TradePanelSubsystem.h"

#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

#include <imgui.h>

#include "ColonyHudStyle.h"
#include "ConvoySubsystem.h"
#include "HudIcons.h"

#include "OverseerSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Allies.h"
#include "ColonySim/Assault.h"
#include "ColonySim/Caller.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Customs.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Economy.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace
{
	TAutoConsoleVariable<int32> GTradeShowUi(
		TEXT("Trade.UI"), 1, TEXT("1 shows the trade strip, trade, gift and factions windows, 0 hides them."), ECVF_Default);

	FAutoConsoleCommandWithWorld GTradeFactionsCommand(
		TEXT("Trade.Factions"), TEXT("Toggles the factions window (reputation with every faction)."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (UTradePanelSubsystem* Trade = World ? World->GetSubsystem<UTradePanelSubsystem>() : nullptr)
			{
				Trade->SetFactionsOpen(!Trade->IsFactionsOpen());
			}
		}));

	void TpText(const FString& Text)
	{
		const FTCHARToUTF8 Utf8(*Text);
		ImGui::TextUnformatted(Utf8.Get(), Utf8.Get() + Utf8.Length());
	}

	void TpTextColored(const ImVec4& Color, const FString& Text)
	{
		ImGui::PushStyleColor(ImGuiCol_Text, Color);
		TpText(Text);
		ImGui::PopStyleColor();
	}

	/** What a faction makes of gifts, one line for what counts for more and one for what offends (docs/design/customs.md). */
	TArray<FString> TpTastes(const colony::Sim& Sim, const colony::FactionCustoms& Customs)
	{
		TArray<FString> Likes;
		TArray<FString> Less;
		TArray<FString> Insults;
		for (const colony::CustomTaste& Taste : Customs.tastes)
		{
			for (const std::string& What : Taste.what)
			{
				const colony::Def* Thing = Sim.defs().find("Things", What);
				const FString Label = UTF8_TO_TCHAR(Thing ? Thing->label().c_str() : What.c_str());
				(Taste.factor < 0.0f ? Insults : Taste.factor < 1.0f ? Less : Likes).AddUnique(Label.ToLower());
			}
		}
		TArray<FString> Out;
		if (!Likes.IsEmpty())
		{
			Out.Add(FString::Printf(TEXT("Counts for more with them: %s."), *FString::Join(Likes, TEXT(", "))));
		}
		if (!Less.IsEmpty())
		{
			Out.Add(FString::Printf(TEXT("Counts for little: %s."), *FString::Join(Less, TEXT(", "))));
		}
		if (!Insults.IsEmpty())
		{
			Out.Add(FString::Printf(TEXT("An insult: %s."), *FString::Join(Insults, TEXT(", "))));
		}
		return Out;
	}

	/** How a faction lives, under its reputation bar: habits, tastes, their dead, the next holiday, and how far the door is. */
	void TpDrawCustoms(const colony::Sim& Sim, const colony::FactionCustoms& Customs, float Scale)
	{
		ImGui::PushTextWrapPos(0.0f);
		ImGui::Indent(12.0f * Scale);
		for (const std::string& Habit : Customs.habits)
		{
			ColonyHud::TextColored(ColonyHud::TextDim(), UTF8_TO_TCHAR(Habit.c_str()));
		}
		for (const FString& Taste : TpTastes(Sim, Customs))
		{
			ColonyHud::Text(Taste);
		}
		if (!Customs.deadText.empty())
		{
			ColonyHud::TextColored(ColonyHud::TextDim(), UTF8_TO_TCHAR(Customs.deadText.c_str()));
		}
		constexpr int32 YearDays = 60;
		const int32 Today = static_cast<int32>(Sim.time().dayOfYear());
		const colony::CustomHoliday* Next = nullptr;
		int32 NextIn = YearDays;
		for (const colony::CustomHoliday& Holiday : Customs.holidays)
		{
			const int32 In = (Holiday.day - Today + YearDays) % YearDays;
			if (In < NextIn)
			{
				Next = &Holiday;
				NextIn = In;
			}
		}
		if (Next)
		{
			const FString When = NextIn == 0 ? FString(TEXT("today")) : NextIn == 1 ? FString(TEXT("tomorrow")) : FString::Printf(TEXT("in %d days"), NextIn);
			ColonyHud::Text(FString::Printf(TEXT("%s, %s. %s"), UTF8_TO_TCHAR(Next->name.c_str()), *When, UTF8_TO_TCHAR(Next->text.c_str())));
		}
		ImGui::Unindent(12.0f * Scale);
		ImGui::PopTextWrapPos();
	}

	FString TpCapital(const std::string& Text)
	{
		FString Out = UTF8_TO_TCHAR(Text.c_str());
		if (Out.Len() > 0)
		{
			Out[0] = FChar::ToUpper(Out[0]);
		}
		return Out;
	}

	ImGuiWindowFlags TpFlags()
	{
		return ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
			ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
	}

	/** A count with -10 -1 +1 +10 buttons round it. Returns the new value (held to 0..Max) and whether a button changed it. */
	bool TpStepper(int32& Value, int32 Max)
	{
		const int32 Before = Value;
		const auto Step = [&](const char* Label, int32 Delta)
		{
			if (ImGui::SmallButton(Label))
			{
				Value = FMath::Clamp(Value + Delta, 0, Max);
			}
			ImGui::SameLine();
		};
		Step("-10", -10);
		Step("-1", -1);
		TpText(FString::Printf(TEXT("%3d"), Value));
		ImGui::SameLine();
		Step("+1", 1);
		Step("+10", 10);
		ImGui::NewLine();
		return Value != Before;
	}

	const char* TpKindWord(uint8 Kind)
	{
		switch (Kind)
		{
			case 1: return "trade caravan";
			case 2: return "trade ship";
			case 3: return "town";
			case 4: return "goods wagons";
			default: return "visitors";
		}
	}

	ImVec4 TpRelationColor(uint8 Relation)
	{
		switch (Relation)
		{
			case 0: return ImVec4(0.95f, 0.35f, 0.30f, 1.0f);
			case 2: return ImVec4(0.55f, 0.85f, 0.55f, 1.0f);
			default: return ImVec4(0.85f, 0.85f, 0.85f, 1.0f);
		}
	}

	const char* TpRelationWord(uint8 Relation)
	{
		switch (Relation)
		{
			case 0: return "hostile";
			case 2: return "ally";
			default: return "neutral";
		}
	}

	/** A price: "1.5", "38". */
	FString TpPrice(double Price)
	{
		return Price < 10.0 ? FString::Printf(TEXT("%.1f"), Price) : FString::Printf(TEXT("%.0f"), Price);
	}

	/**
	 * After a price: a small arrow up (dearer than usual) or down (cheaper) and why, on the same line. Green when that is good
	 * for the colony, orange when it isn't. Nothing for a usual price (docs/design/economy.md).
	 */
	void TpPriceArrow(int32 Direction, const std::string& Reason, bool bBuying)
	{
		if (Direction == 0)
		{
			return;
		}
		const ImVec4 Tint = (Direction < 0) == bBuying ? ImVec4(0.55f, 0.85f, 0.55f, 1.0f) : ImVec4(0.95f, 0.65f, 0.30f, 1.0f);
		ImGui::SameLine();
		const float Side = ImGui::GetTextLineHeight() * 0.55f;
		const ImVec2 At = ImGui::GetCursorScreenPos();
		const float Top = At.y + (ImGui::GetTextLineHeight() - Side) * 0.5f;
		const float Base = Direction > 0 ? Top + Side : Top;
		const float Tip = Direction > 0 ? Top : Top + Side;
		ImGui::GetWindowDrawList()->AddTriangleFilled(ImVec2(At.x, Base), ImVec2(At.x + Side, Base), ImVec2(At.x + Side * 0.5f, Tip), ImGui::GetColorU32(Tint));
		ImGui::Dummy(ImVec2(Side, ImGui::GetTextLineHeight()));
		if (!Reason.empty())
		{
			ImGui::SameLine();
			TpTextColored(Tint, UTF8_TO_TCHAR(Reason.c_str()));
		}
	}

	/** A thing worth money that lies on the map, with the label to show. */
	struct FTpItem
	{
		FString Name;
		FString Label;
		const colony::Def* Def = nullptr;
		int32 Have = 0;
	};
}

// ---- Setup -------------------------------------------------------------------------------------

bool UTradePanelSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UTradePanelSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTradePanelSubsystem, STATGROUP_Tickables);
}

void UTradePanelSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<USimSubsystem>();
}

USimSubsystem* UTradePanelSubsystem::GetBridge() const
{
	UWorld* World = GetWorld();
	return World ? World->GetSubsystem<USimSubsystem>() : nullptr;
}

bool UTradePanelSubsystem::IsOverseerActive() const
{
	UWorld* World = GetWorld();
	const UOverseerSubsystem* Overseer = World ? World->GetSubsystem<UOverseerSubsystem>() : nullptr;
	return Overseer && Overseer->IsOverseerActive();
}

void UTradePanelSubsystem::ResetForNewSim()
{
	OpenVisit = 0;
	bGiftMode = false;
	Negotiator = colony::kNoEntity;
	ClearLines();
	Stats.CommandsSent = 0;
}

void UTradePanelSubsystem::Submit(colony::Command Command)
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

FString UTradePanelSubsystem::NameOf(colony::Entity Pawn) const
{
	const USimSubsystem* Bridge = GetBridge();
	const colony::Colonist* Colonist = Bridge && Bridge->GetSim() ? Bridge->GetSim()->colonistOf(Pawn) : nullptr;
	if (!Colonist)
	{
		return TEXT("Someone");
	}
	return UTF8_TO_TCHAR((Colonist->nickName.empty() ? Colonist->firstName : Colonist->nickName).c_str());
}

const colony::VisitView* UTradePanelSubsystem::FindVisit(uint32 Id) const
{
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || Id == 0)
	{
		return nullptr;
	}
	for (const colony::VisitView& Visit : Bridge->GetCurrentSnapshot().visits)
	{
		if (Visit.id == Id)
		{
			return &Visit;
		}
	}
	return nullptr;
}

void UTradePanelSubsystem::GetNegotiators(TArray<colony::Entity>& Out) const
{
	Out.Reset();
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim())
	{
		return;
	}
	for (const colony::ThingView& View : Bridge->GetCurrentSnapshot().things)
	{
		if (View.category == colony::ThingCategory::Pawn && View.faction == 1 && !View.dead && !View.downed && Bridge->GetSim()->colonistOf(View.id))
		{
			Out.Add(View.id);
		}
	}
}

colony::Entity UTradePanelSubsystem::GetNegotiator() const
{
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim())
	{
		return colony::kNoEntity;
	}
	TArray<colony::Entity> Pawns;
	GetNegotiators(Pawns);
	if (Pawns.Contains(Negotiator))
	{
		return Negotiator;
	}
	colony::Entity Best = colony::kNoEntity;
	float BestImprovement = -1000.0f;
	for (const colony::Entity Pawn : Pawns)
	{
		const float Improvement = Bridge->GetSim()->trade().priceImprovement(Pawn);
		if (Improvement > BestImprovement)
		{
			BestImprovement = Improvement;
			Best = Pawn;
		}
	}
	return Best;
}

// ---- What a click does -------------------------------------------------------------------------

bool UTradePanelSubsystem::OpenTrade(uint32 Visit)
{
	const colony::VisitView* View = FindVisit(Visit);
	if (!View || View->phase != 0 || View->kind == 0)
	{
		return false;
	}
	if (OpenVisit != Visit)
	{
		ClearLines();
	}
	OpenVisit = Visit;
	bGiftMode = false;
	return true;
}

bool UTradePanelSubsystem::OpenGift(uint32 Visit)
{
	const colony::VisitView* View = FindVisit(Visit);
	if (!View || View->phase != 0)
	{
		return false;
	}
	if (OpenVisit != Visit)
	{
		ClearLines();
	}
	OpenVisit = Visit;
	bGiftMode = true;
	return true;
}

void UTradePanelSubsystem::Close()
{
	OpenVisit = 0;
	bGiftMode = false;
	ClearLines();
}

void UTradePanelSubsystem::ClearLines()
{
	Buy.Reset();
	Sell.Reset();
	Gift.Reset();
}

void UTradePanelSubsystem::SetBuy(const FString& Thing, int32 Count)
{
	const colony::VisitView* Visit = FindVisit(OpenVisit);
	int32 Stock = 0;
	if (Visit)
	{
		for (const colony::StockView& Line : Visit->stock)
		{
			if (UTF8_TO_TCHAR(Line.thing.c_str()) == Thing)
			{
				Stock = Line.count;
			}
		}
	}
	Count = FMath::Clamp(Count, 0, Stock);
	if (Count == 0)
	{
		Buy.Remove(Thing);
	}
	else
	{
		Buy.Add(Thing, Count);
	}
}

void UTradePanelSubsystem::SetSell(const FString& Thing, int32 Count)
{
	const USimSubsystem* Bridge = GetBridge();
	const int32 Have = Bridge && Bridge->GetSim() ? Bridge->GetSim()->trade().colonyHas(TCHAR_TO_UTF8(*Thing)) : 0;
	Count = FMath::Clamp(Count, 0, Have);
	if (Count == 0)
	{
		Sell.Remove(Thing);
	}
	else
	{
		Sell.Add(Thing, Count);
	}
}

void UTradePanelSubsystem::SetGift(const FString& Thing, int32 Count)
{
	const USimSubsystem* Bridge = GetBridge();
	int32 Have = 0;
	if (Bridge && Bridge->GetSim())
	{
		Have = Thing == TEXT("Silver") ? Bridge->GetSim()->trade().silverOnMap() : Bridge->GetSim()->trade().colonyHas(TCHAR_TO_UTF8(*Thing));
	}
	Count = FMath::Clamp(Count, 0, Have);
	if (Count == 0)
	{
		Gift.Remove(Thing);
	}
	else
	{
		Gift.Add(Thing, Count);
	}
}

int32 UTradePanelSubsystem::GetBuy(const FString& Thing) const
{
	const int32* Count = Buy.Find(Thing);
	return Count ? *Count : 0;
}

int32 UTradePanelSubsystem::GetSell(const FString& Thing) const
{
	const int32* Count = Sell.Find(Thing);
	return Count ? *Count : 0;
}

int32 UTradePanelSubsystem::GetGift(const FString& Thing) const
{
	const int32* Count = Gift.Find(Thing);
	return Count ? *Count : 0;
}

bool UTradePanelSubsystem::GetQuote(FTradePanelQuote& Out) const
{
	Out = FTradePanelQuote();
	const USimSubsystem* Bridge = GetBridge();
	const colony::VisitView* Visit = FindVisit(OpenVisit);
	if (!Bridge || !Bridge->GetSim() || !Visit || bGiftMode)
	{
		return false;
	}
	const colony::Sim& Sim = *Bridge->GetSim();
	const colony::TradeSystem& Trade = Sim.trade();
	const colony::Visit* SimVisit = Trade.find(OpenVisit);
	if (!SimVisit)
	{
		return false;
	}
	std::vector<colony::TradeLine> BuyLines;
	std::vector<colony::TradeLine> SellLines;
	for (const TPair<FString, int32>& Line : Buy)
	{
		BuyLines.push_back(colony::TradeLine{std::string(TCHAR_TO_UTF8(*Line.Key)), Line.Value});
	}
	for (const TPair<FString, int32>& Line : Sell)
	{
		SellLines.push_back(colony::TradeLine{std::string(TCHAR_TO_UTF8(*Line.Key)), Line.Value});
	}
	Out.bAnything = !BuyLines.empty() || !SellLines.empty();
	// What the sim will charge, the price giving way as goods change hands (docs/design/economy.md).
	const colony::TradeSystem::Quote Deal = Trade.quote(*SimVisit, Trade.improvementWith(*SimVisit, GetNegotiator()), BuyLines, SellLines);
	for (size_t Index = 0; Index < BuyLines.size(); ++Index)
	{
		Out.BuyLines.Add(UTF8_TO_TCHAR(BuyLines[Index].thing.c_str()), Deal.buy[Index]);
	}
	for (size_t Index = 0; Index < SellLines.size(); ++Index)
	{
		Out.SellLines.Add(UTF8_TO_TCHAR(SellLines[Index].thing.c_str()), Deal.sell[Index]);
	}
	Out.BuyCost = static_cast<int32>(std::ceil(Deal.buyTotal - 1e-4));
	Out.SellGain = static_cast<int32>(std::floor(Deal.sellTotal + 1e-4));
	Out.Net = Out.BuyCost - Out.SellGain;
	if (!Out.bAnything)
	{
		Out.Problem = TEXT("Nothing is chosen yet.");
	}
	else if (GetNegotiator() == colony::kNoEntity)
	{
		Out.Problem = TEXT("No colonist is free to haggle.");
	}
	if (Out.Net > 0 && Trade.silverOnMap() < Out.Net)
	{
		Out.bAffordable = false;
		if (Out.Problem.IsEmpty())
		{
			Out.Problem = FString::Printf(TEXT("The colony is %d silver short."), Out.Net - Trade.silverOnMap());
		}
	}
	if (Out.Net < 0 && Visit->silver < -Out.Net)
	{
		Out.bTraderCanPay = false;
	}
	return true;
}

bool UTradePanelSubsystem::MakeTrade()
{
	FTradePanelQuote Quote;
	if (!GetQuote(Quote) || !Quote.bAnything)
	{
		return false;
	}
	colony::TradeCommand Command;
	Command.visit = OpenVisit;
	Command.negotiator = GetNegotiator();
	for (const TPair<FString, int32>& Line : Buy)
	{
		Command.buy.push_back(colony::TradeLine{std::string(TCHAR_TO_UTF8(*Line.Key)), Line.Value});
	}
	for (const TPair<FString, int32>& Line : Sell)
	{
		Command.sell.push_back(colony::TradeLine{std::string(TCHAR_TO_UTF8(*Line.Key)), Line.Value});
	}
	Submit(std::move(Command));
	ClearLines();
	return true;
}

bool UTradePanelSubsystem::TradePerson(colony::Entity Pawn, bool bBuy)
{
	if (!FindVisit(OpenVisit) || bGiftMode)
	{
		return false;
	}
	colony::TradePersonCommand Command;
	Command.visit = OpenVisit;
	Command.negotiator = GetNegotiator();
	Command.pawn = Pawn;
	Command.buy = bBuy;
	Submit(Command);
	return true;
}

float UTradePanelSubsystem::GiftGoodwill() const
{
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim())
	{
		return 0.0f;
	}
	const colony::Sim& Sim = *Bridge->GetSim();
	const colony::VisitView* Visit = FindVisit(OpenVisit); // what it is worth to them: their taste and their holidays
	double Value = 0.0;
	for (const TPair<FString, int32>& Line : Gift)
	{
		if (const colony::Def* Def = Sim.defs().find("Things", TCHAR_TO_UTF8(*Line.Key)))
		{
			Value += Visit ? Sim.trade().giftWorth(Visit->faction, *Def, Line.Value)
				: Def->number("stats.marketValue", Line.Key == TEXT("Silver") ? 1.0 : 0.0) * Line.Value;
		}
	}
	return static_cast<float>(Value / Sim.trade().rules().giftSilverPerPoint);
}

bool UTradePanelSubsystem::MakeGift()
{
	if (OpenVisit == 0 || !bGiftMode || Gift.IsEmpty())
	{
		return false;
	}
	colony::GiftCommand Command;
	Command.visit = OpenVisit;
	for (const TPair<FString, int32>& Line : Gift)
	{
		Command.items.push_back(colony::TradeLine{std::string(TCHAR_TO_UTF8(*Line.Key)), Line.Value});
	}
	Submit(std::move(Command));
	Gift.Reset();
	return true;
}

// ---- The tick and the windows ------------------------------------------------------------------

void UTradePanelSubsystem::Tick(float DeltaTime)
{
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
	// The visit left (or was never real): close its window.
	if (OpenVisit != 0)
	{
		const colony::VisitView* Visit = FindVisit(OpenVisit);
		if (!Visit || Visit->phase != 0)
		{
			Close();
		}
	}
	// Beside a goods wagon the deal is made on foot (UConvoySubsystem has the mouse out then).
	const UConvoySubsystem* Convoys = GetWorld()->GetSubsystem<UConvoySubsystem>();
	const bool bOnFoot = !IsOverseerActive() && OpenVisit != 0 && Convoys && Convoys->GetSelected() == OpenVisit;
	if ((!IsOverseerActive() && !bOnFoot) || GTradeShowUi.GetValueOnGameThread() == 0)
	{
		return;
	}
	IConsoleVariable* ShowUi = IConsoleManager::Get().FindConsoleVariable(TEXT("Overseer.UI"));
	if (ShowUi && ShowUi->GetInt() == 0)
	{
		return;
	}
	DrawAll(*Bridge);
}

void UTradePanelSubsystem::DrawAll(USimSubsystem& Bridge)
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

	if (IsOverseerActive())
	{
		DrawStrip(Bridge, Scale, Margin);
		DrawAssaultStrip(Bridge, Scale, Margin);
	}
	if (const colony::VisitView* Visit = FindVisit(OpenVisit))
	{
		if (bGiftMode)
		{
			DrawGiftWindow(Bridge, *Visit, Scale);
		}
		else
		{
			DrawTradeWindow(Bridge, *Visit, Scale);
		}
	}
	if (bFactionsOpen && IsOverseerActive())
	{
		DrawFactionsWindow(Bridge, Scale);
	}
}

void UTradePanelSubsystem::DrawStrip(USimSubsystem& Bridge, float Scale, float Margin)
{
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	const colony::Sim& Sim = *Bridge.GetSim();
	// Only while visitors are here: Factions has its own flag button on the bottom bar.
	if (Snapshot.visits.empty())
	{
		return;
	}
	// Under the clock at the top, in the middle.
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x * 0.5f, Viewport->Pos.y + Margin + 100.0f * Scale), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
	ImGui::SetNextWindowBgAlpha(0.6f);
	if (ImGui::Begin("##TradeStrip", nullptr, TpFlags()))
	{
		++Stats.StripFrames;
		for (const colony::VisitView& Visit : Snapshot.visits)
		{
			const colony::Def* Faction = Sim.defs().find("Factions", Visit.faction);
			const FString FactionName = Faction ? TpCapital(Faction->label()) : UTF8_TO_TCHAR(Visit.faction.c_str());
			const double HoursLeft = FMath::Max(0.0, static_cast<double>(Visit.leaveAt - Bridge.GetGameSeconds()) / colony::kSecondsPerHour);
			const FString When = Visit.phase != 0 ? FString(TEXT("leaving")) : FString::Printf(TEXT("leaves in %.0f h"), HoursLeft);
			const colony::Def* Kind = Visit.kind == 3 ? Sim.defs().find("TraderKinds", Visit.traderKind) : nullptr;
			ImGui::PushID(static_cast<int>(Visit.id));
			if (Visit.kind == 3)  // a town and its slave market stay where they are
			{
				TpText(FString::Printf(TEXT("%s %s"), *FactionName, Kind ? UTF8_TO_TCHAR(Kind->label().c_str()) : UTF8_TO_TCHAR(TpKindWord(Visit.kind))));
			}
			else
			{
				TpText(FString::Printf(TEXT("%s %s (%s)"), *FactionName, UTF8_TO_TCHAR(TpKindWord(Visit.kind)), *When));
			}
			if (Visit.phase == 0)
			{
				if (Visit.kind != 0)
				{
					ImGui::SameLine();
					if (ImGui::SmallButton("Trade"))
					{
						OpenTrade(Visit.id);
					}
				}
				ImGui::SameLine();
				if (ImGui::SmallButton("Gift"))
				{
					OpenGift(Visit.id);
				}
			}
			ImGui::PopID();
		}
	}
	ImGui::End();
}

int32 UTradePanelSubsystem::CountSellable(USimSubsystem& Bridge, const colony::Visit* SimVisit) const
{
	// The same filter as the You sell list: items on the map, not silver, worth something, that this trader takes.
	const colony::Sim& Sim = *Bridge.GetSim();
	TSet<uint32> Seen;
	int32 Count = 0;
	for (const colony::ThingView& View : Bridge.GetCurrentSnapshot().things)
	{
		if (View.category != colony::ThingCategory::Item || Seen.Contains(View.def.value))
		{
			continue;
		}
		Seen.Add(View.def.value);
		const colony::Def& Def = Sim.defs().get(View.def);
		if (Def.defName() != "Silver" && Def.number("stats.marketValue", 0.0) > 0.0 && (!SimVisit || Sim.trade().accepts(*SimVisit, Def)))
		{
			++Count;
		}
	}
	return Count;
}

void UTradePanelSubsystem::DrawPeople(USimSubsystem& Bridge, const colony::VisitView& Visit, bool bOurs)
{
	const colony::Sim& Sim = *Bridge.GetSim();
	const colony::Visit* SimVisit = Sim.trade().find(Visit.id);
	const colony::Entity Haggler = GetNegotiator();
	bool bAny = false;
	for (const colony::PersonForSaleView& Person : Visit.people)
	{
		const colony::Colonist* Who = Sim.colonistOf(Person.pawn);
		if (Person.ours != bOurs || !Who || !SimVisit)
		{
			continue;
		}
		if (!bAny)
		{
			TpTextColored(ImVec4(0.75f, 0.75f, 0.75f, 1.0f), bOurs ? TEXT("Your prisoners and slaves") : TEXT("People"));
			bAny = true;
		}
		// The two things this person does best.
		std::vector<colony::SkillRecord> Skills = Who->skills;
		std::sort(Skills.begin(), Skills.end(), [](const colony::SkillRecord& A, const colony::SkillRecord& B)
		{
			return (A.disabled ? -1 : A.level) > (B.disabled ? -1 : B.level);
		});
		FString Best;
		for (size_t Index = 0; Index < Skills.size() && Index < 2; ++Index)
		{
			Best += FString::Printf(TEXT("%s%s %d"), Index > 0 ? TEXT(", ") : TEXT(""), UTF8_TO_TCHAR(Skills[Index].def.c_str()), Skills[Index].level);
		}
		const int32 Price = Sim.trade().personPrice(Person.pawn, !bOurs, *SimVisit, Haggler);
		const bool bCanPay = bOurs ? Visit.silver >= Price : Sim.trade().silverOnMap() >= Price;
		ImGui::PushID(static_cast<int>(entt::to_integral(Person.pawn)));
		TpText(FString::Printf(TEXT("%s, %d   %d silver"), *NameOf(Person.pawn), Who->age, Price));
		ImGui::SameLine();
		ImGui::BeginDisabled(!bCanPay || Haggler == colony::kNoEntity);
		if (ImGui::SmallButton(bOurs ? "Sell" : "Buy"))
		{
			TradePerson(Person.pawn, !bOurs);
		}
		ImGui::EndDisabled();
		if (!bCanPay)
		{
			ImGui::SameLine();
			TpTextColored(ImVec4(0.95f, 0.65f, 0.30f, 1.0f), bOurs ? TEXT("the trader can't pay") : TEXT("not enough silver"));
		}
		TpTextColored(ImVec4(0.6f, 0.6f, 0.6f, 1.0f), TEXT("   ") + Best);
		ImGui::PopID();
	}
}

void UTradePanelSubsystem::DrawTradeWindow(USimSubsystem& Bridge, const colony::VisitView& Visit, float Scale)
{
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	const colony::Sim& Sim = *Bridge.GetSim();
	const colony::TradeSystem& Trade = Sim.trade();
	const colony::Visit* SimVisit = Trade.find(Visit.id);
	const colony::Def* Faction = Sim.defs().find("Factions", Visit.faction);
	const colony::Def* TraderKind = Sim.defs().find("TraderKinds", Visit.traderKind);

	// Its bottom edge just above the bar (clear of the date box's top at any size), as tall as the room there allows; the two
	// lists scroll inside it so the header and the Make the trade button always show.
	const float TradeBottom = ColonyHud::AboveBar(Viewport, Scale) - ColonyHud::DateBoxHeight(Scale);
	const float TradeMaxHeight = TradeBottom - Viewport->Pos.y - 8.0f * Scale;
	const float TradeWidth = FMath::Min(900.0f * Scale, Viewport->Size.x - 16.0f * Scale);
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x * 0.5f, TradeBottom), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
	ImGui::SetNextWindowSizeConstraints(ImVec2(TradeWidth, 0.0f), ImVec2(TradeWidth, TradeMaxHeight));
	if (ImGui::Begin("##TradeWindow", nullptr, TpFlags()))
	{
		++Stats.TradeFrames;
		const float Goodwill = Trade.goodwill(Visit.faction);
		TpText(FString::Printf(TEXT("Trade with the %s of %s"), TraderKind ? UTF8_TO_TCHAR(TraderKind->label().c_str()) : TEXT("trader"),
			Faction ? UTF8_TO_TCHAR(Faction->label().c_str()) : UTF8_TO_TCHAR(Visit.faction.c_str())));
		ImGui::SameLine();
		TpTextColored(TpRelationColor(static_cast<uint8>(Trade.relation(Visit.faction))), FString::Printf(TEXT("  reputation %.0f"), Goodwill));
		ImGui::SameLine();
		if (ImGui::SmallButton("Close"))
		{
			Close();
			ImGui::End();
			return;
		}

		// Who haggles.
		TArray<colony::Entity> Pawns;
		GetNegotiators(Pawns);
		const colony::Entity Chosen = GetNegotiator();
		const float Improvement = SimVisit ? Trade.improvementWith(*SimVisit, Chosen) : Trade.priceImprovement(Chosen);
		TpText(TEXT("Negotiator"));
		ImGui::SameLine();
		ImGui::SetNextItemWidth(200.0f * Scale);
		if (ImGui::BeginCombo("##Negotiator", TCHAR_TO_UTF8(*NameOf(Chosen))))
		{
			for (const colony::Entity Pawn : Pawns)
			{
				if (ImGui::Selectable(TCHAR_TO_UTF8(*NameOf(Pawn)), Pawn == Chosen))
				{
					Negotiator = Pawn;
				}
			}
			ImGui::EndCombo();
		}
		ImGui::SameLine();
		TpText(FString::Printf(TEXT("Prices %s%.1f%% for the colony"), Improvement >= 0.0f ? TEXT("better by ") : TEXT("worse by "), FMath::Abs(Improvement) * 100.0f));
		TpText(FString::Printf(TEXT("Colony silver on the map: %d     The trader has %d silver"), Trade.silverOnMap(), Visit.silver));
		FTradePanelQuote Quote;
		GetQuote(Quote);
		// Whose prices these are: a caravan asks what its own town does.
		if (const int PriceTown = SimVisit ? Trade.townOf(*SimVisit) : -1; PriceTown >= 0 && Visit.kind == 1)
		{
			TpTextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), FString::Printf(TEXT("They are from %s, and ask what things cost there."), UTF8_TO_TCHAR(Trade.economy()->townName(PriceTown).c_str())));
		}
		// "1.5 each", then where the price leans, then what the chosen number comes to.
		const auto DrawPrice = [&](const colony::Def& Def, const FString& Name, int32 Have, int32 Count, bool bBuying)
		{
			const float Each = SimVisit ? Trade.priceNow(*SimVisit, Def, bBuying, Improvement) : Trade.unitPrice(Def, bBuying, Improvement);
			TpText(FString::Printf(TEXT("%s  (%d)   %s each"), *TpCapital(Def.label()), Have, *TpPrice(Each)));
			std::string Reason;
			const int32 Direction = SimVisit ? Trade.priceArrow(*SimVisit, Def, Reason) : 0;
			TpPriceArrow(Direction, Reason, bBuying);
			if (const double* Total = (bBuying ? Quote.BuyLines : Quote.SellLines).Find(Name); Total && Count > 0)
			{
				const double Mean = *Total / Count;
				const bool bMoved = FMath::Abs(Mean / FMath::Max(0.001, static_cast<double>(Each)) - 1.0) > 0.03;
				ImGui::SameLine();
				TpTextColored(ImVec4(0.75f, 0.75f, 0.75f, 1.0f), bMoved
					? FString::Printf(TEXT("%d for %.0f, %s each"), Count, *Total, *TpPrice(Mean)) : FString::Printf(TEXT("%d for %.0f"), Count, *Total));
			}
		};
		ImGui::Separator();

		// The lists: as tall as their longer side needs, but leaving room for the totals and buttons under them.
		const float RowHeight = ImGui::GetTextLineHeightWithSpacing() + ImGui::GetFrameHeightWithSpacing();
		const int32 Rows = FMath::Max(static_cast<int32>(Visit.stock.size()), CountSellable(Bridge, SimVisit)) + 2 + static_cast<int32>(Visit.people.size());
		const float FooterHeight = 4.0f * ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().WindowPadding.y;
		const float ListRoom = TradeMaxHeight - (ImGui::GetCursorPosY() + FooterHeight);
		const float ListHeight = FMath::Max(3.0f * RowHeight, FMath::Min(RowHeight * static_cast<float>(Rows), ListRoom));
		ImGui::BeginChild("##TradeLists", ImVec2(0.0f, ListHeight), ImGuiChildFlags_None);
		if (ImGui::BeginTable("##TradeColumns", 2, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchSame))
		{
			ImGui::TableNextColumn();
			TpText(TEXT("They sell"));
			DrawPeople(Bridge, Visit, false);
			if (Visit.stock.empty() && Visit.people.empty())
			{
				TpTextColored(ImVec4(0.6f, 0.6f, 0.6f, 1.0f), TEXT("Nothing."));
			}
			for (const colony::StockView& Line : Visit.stock)
			{
				const colony::Def* Def = Sim.defs().find("Things", Line.thing);
				if (!Def || Line.count <= 0)
				{
					continue;
				}
				const FString Name = UTF8_TO_TCHAR(Line.thing.c_str());
				int32 Count = GetBuy(Name);
				ImGui::PushID(TCHAR_TO_UTF8(*Name));
				DrawPrice(*Def, Name, Line.count, Count, true);
				if (TpStepper(Count, Line.count))
				{
					SetBuy(Name, Count);
				}
				ImGui::PopID();
			}

			ImGui::TableNextColumn();
			TpText(TEXT("You sell"));
			DrawPeople(Bridge, Visit, true);
			// What lies on the map that this trader takes.
			TArray<FTpItem> Items;
			TSet<FString> Seen;
			for (const colony::ThingView& View : Bridge.GetCurrentSnapshot().things)
			{
				if (View.category != colony::ThingCategory::Item)
				{
					continue;
				}
				const colony::Def& Def = Sim.defs().get(View.def);
				const FString Name = UTF8_TO_TCHAR(Def.defName().c_str());
				if (Seen.Contains(Name) || Name == TEXT("Silver") || Def.number("stats.marketValue", 0.0) <= 0.0)
				{
					continue;
				}
				Seen.Add(Name);
				if (SimVisit && !Trade.accepts(*SimVisit, Def))
				{
					continue;
				}
				FTpItem Item;
				Item.Name = Name;
				Item.Label = TpCapital(Def.label());
				Item.Def = &Def;
				Item.Have = Trade.colonyHas(Def.defName());
				if (Item.Have > 0)
				{
					Items.Add(MoveTemp(Item));
				}
			}
			Items.Sort([](const FTpItem& A, const FTpItem& B) { return A.Label < B.Label; });
			if (Items.IsEmpty())
			{
				TpTextColored(ImVec4(0.6f, 0.6f, 0.6f, 1.0f), TEXT("Nothing this trader wants."));
			}
			for (const FTpItem& Item : Items)
			{
				int32 Count = GetSell(Item.Name);
				ImGui::PushID(TCHAR_TO_UTF8(*Item.Name));
				DrawPrice(*Item.Def, Item.Name, Item.Have, Count, false);
				if (TpStepper(Count, Item.Have))
				{
					SetSell(Item.Name, Count);
				}
				ImGui::PopID();
			}
			ImGui::EndTable();
		}
		ImGui::EndChild();

		ImGui::Separator();
		GetQuote(Quote);  // a button above may have changed it
		TpText(FString::Printf(TEXT("You pay %d silver     You get %d silver"), Quote.BuyCost, Quote.SellGain));
		if (Quote.Net > 0)
		{
			TpTextColored(Quote.bAffordable ? ImVec4(0.95f, 0.85f, 0.35f, 1.0f) : ImVec4(0.95f, 0.35f, 0.30f, 1.0f), FString::Printf(TEXT("The colony pays %d silver."), Quote.Net));
		}
		else if (Quote.Net < 0)
		{
			TpTextColored(ImVec4(0.55f, 0.85f, 0.55f, 1.0f), FString::Printf(TEXT("The trader pays %d silver."), -Quote.Net));
			if (!Quote.bTraderCanPay)
			{
				TpTextColored(ImVec4(0.95f, 0.65f, 0.30f, 1.0f), FString::Printf(TEXT("It has only %d silver and takes the rest of the goods for nothing."), Visit.silver));
			}
		}
		if (!Quote.Problem.IsEmpty())
		{
			TpTextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), Quote.Problem);
		}
		const bool bCanTrade = Quote.bAnything && Quote.bAffordable && Chosen != colony::kNoEntity;
		ImGui::BeginDisabled(!bCanTrade);
		if (ImGui::Button("Make the trade"))
		{
			MakeTrade();
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
		if (ImGui::Button("Clear"))
		{
			ClearLines();
		}
	}
	ImGui::End();
}

void UTradePanelSubsystem::DrawGiftWindow(USimSubsystem& Bridge, const colony::VisitView& Visit, float Scale)
{
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	const colony::Sim& Sim = *Bridge.GetSim();
	const colony::TradeSystem& Trade = Sim.trade();
	const colony::Def* Faction = Sim.defs().find("Factions", Visit.faction);

	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x * 0.5f, Viewport->Pos.y + Viewport->Size.y * 0.45f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSizeConstraints(ImVec2(480.0f * Scale, 0.0f), ImVec2(Viewport->Size.x * 0.6f, Viewport->Size.y * 0.8f));
	if (ImGui::Begin("##GiftWindow", nullptr, TpFlags() & ~ImGuiWindowFlags_NoScrollbar))
	{
		++Stats.GiftFrames;
		TpText(FString::Printf(TEXT("Gift to %s"), Faction ? UTF8_TO_TCHAR(Faction->label().c_str()) : UTF8_TO_TCHAR(Visit.faction.c_str())));
		ImGui::SameLine();
		TpTextColored(TpRelationColor(static_cast<uint8>(Trade.relation(Visit.faction))), FString::Printf(TEXT("  reputation %.0f"), Trade.goodwill(Visit.faction)));
		ImGui::SameLine();
		if (ImGui::SmallButton("Close"))
		{
			Close();
			ImGui::End();
			return;
		}
		TpTextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), FString::Printf(TEXT("Every %.0f silver of value earns 1 reputation."), Trade.rules().giftSilverPerPoint));
		ImGui::Separator();

		TArray<FTpItem> Items;
		TSet<FString> Seen;
		if (Trade.silverOnMap() > 0)
		{
			FTpItem Silver;
			Silver.Name = TEXT("Silver");
			Silver.Label = TEXT("Silver");
			Silver.Have = Trade.silverOnMap();
			Items.Add(MoveTemp(Silver));
			Seen.Add(TEXT("Silver"));
		}
		for (const colony::ThingView& View : Bridge.GetCurrentSnapshot().things)
		{
			if (View.category != colony::ThingCategory::Item)
			{
				continue;
			}
			const colony::Def& Def = Sim.defs().get(View.def);
			const FString Name = UTF8_TO_TCHAR(Def.defName().c_str());
			if (Seen.Contains(Name) || Def.number("stats.marketValue", 0.0) <= 0.0)
			{
				continue;
			}
			Seen.Add(Name);
			FTpItem Item;
			Item.Name = Name;
			Item.Label = TpCapital(Def.label());
			Item.Have = Trade.colonyHas(Def.defName());
			if (Item.Have > 0)
			{
				Items.Add(MoveTemp(Item));
			}
		}
		Items.Sort([](const FTpItem& A, const FTpItem& B) { return A.Label < B.Label; });
		if (Items.IsEmpty())
		{
			TpTextColored(ImVec4(0.6f, 0.6f, 0.6f, 1.0f), TEXT("Nothing lies on the map worth giving."));
		}
		ImGui::BeginChild("##GiftItems", ImVec2(0.0f, 320.0f * Scale), false);
		for (const FTpItem& Item : Items)
		{
			int32 Count = GetGift(Item.Name);
			ImGui::PushID(TCHAR_TO_UTF8(*Item.Name));
			TpText(FString::Printf(TEXT("%s  (%d)"), *Item.Label, Item.Have));
			if (TpStepper(Count, Item.Have))
			{
				SetGift(Item.Name, Count);
			}
			ImGui::PopID();
		}
		ImGui::EndChild();
		ImGui::Separator();
		if (const colony::FactionCustoms* Customs = Sim.customs().of(Visit.faction))
		{
			for (const FString& Taste : TpTastes(Sim, *Customs))
			{
				TpTextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), Taste);
			}
			if (const colony::CustomHoliday* Today = colony::customHoliday(*Customs, static_cast<int>(Sim.time().dayOfYear())); Today && Today->giftFactor > 1.0f)
			{
				TpText(FString::Printf(TEXT("Today is %s. A gift counts %.1f times."), UTF8_TO_TCHAR(Today->name.c_str()), Today->giftFactor));
			}
		}
		const float Earns = GiftGoodwill();
		if (Earns < 0.0f)
		{
			TpTextColored(ColonyHud::Bad(), FString::Printf(TEXT("This gift insults them: %.1f reputation."), Earns));
		}
		else
		{
			TpText(FString::Printf(TEXT("This gift earns %.1f reputation."), Earns));
		}
		ImGui::BeginDisabled(Gift.IsEmpty());
		if (ImGui::Button("Give the gift"))
		{
			MakeGift();
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
		if (ImGui::Button("Clear"))
		{
			Gift.Reset();
		}
	}
	ImGui::End();
}

namespace
{
	/** A faction's emblem (assets/ui/icons/faction_<defname>_<1-3>.png): one of its variants, picked by the game's seed so
	 *  it stays the same all game; a missing variant falls back to the others, a faction with none to faction_unknown_*.
	 *  "colony" is the player's own colony. */
	UTexture* TpFactionEmblem(const std::string& Faction, uint64 Seed, float Pixels)
	{
		const FString Base = FString(TEXT("faction_")) + FString(UTF8_TO_TCHAR(Faction.c_str())).ToLower() + TEXT("_");
		const uint32 Pick = (GetTypeHash(Base) ^ static_cast<uint32>(Seed) ^ static_cast<uint32>(Seed >> 32)) % 3u;
		for (uint32 Try = 0; Try < 3u; ++Try)
		{
			if (UTexture* Icon = HudIcons::Get(Base + FString::FromInt(static_cast<int32>((Pick + Try) % 3u) + 1), Pixels))
			{
				return Icon;
			}
		}
		// A faction with no emblem of its own (a new one): the plain unknown crest.
		return Faction == "unknown" ? nullptr : TpFactionEmblem("unknown", Seed, Pixels);
	}
}

namespace
{
	// The settlement's people on a map (W6), or null when the map has none.
	const colony::Visit* TpSettlementOn(const colony::Sim& Sim)
	{
		for (const colony::Visit& Visit : Sim.trade().state().visits)
		{
			if (Visit.kind == colony::VisitKind::Settlement && Visit.range > 0)  // not its market
			{
				return &Visit;
			}
		}
		return nullptr;
	}

	const TCHAR* TpLineWords(int32 Line)
	{
		switch (Line)
		{
			case 0: return TEXT("holding the wall");
			case 1: return TEXT("fallen back to the inner ring");
			default: return TEXT("making a last stand in the keep");
		}
	}
}

int32 UTradePanelSubsystem::GetAssaultTile() const
{
	const USimSubsystem* Bridge = GetBridge();
	const colony::Sim* Colony = Bridge ? Bridge->GetColonySim() : nullptr;
	if (!Colony)
	{
		return -1;
	}
	const int32 Viewed = Bridge->GetViewedTile();
	int32 First = -1;
	for (const colony::OtherMap& Other : Colony->otherMaps())
	{
		if (Other.sim->assault().phase == colony::AssaultPhase::UnderAttack)
		{
			if (Other.tile == Viewed)
			{
				return Other.tile;
			}
			First = First < 0 ? Other.tile : First;
		}
	}
	return First;
}

bool UTradePanelSubsystem::AttackSettlement()
{
	USimSubsystem* Bridge = GetBridge();
	const colony::Sim* Viewed = Bridge ? Bridge->GetSim() : nullptr;
	if (!Viewed || Bridge->GetViewedTile() < 0 || Viewed == Bridge->GetColonySim() || !TpSettlementOn(*Viewed))
	{
		return false;
	}
	colony::AssaultCommand Command;
	Command.map = Bridge->GetViewedTile();
	Command.action = "attack";
	Submit(Command);
	bAttackArmed = false;
	return true;
}

bool UTradePanelSubsystem::AskForHelp(const FString& Faction, int32 Tile, bool bSilver, int32 Size)
{
	colony::AllyCommand Command;
	Command.map = Tile;
	Command.action = "ask";
	Command.faction = TCHAR_TO_UTF8(*Faction);
	Command.pay = bSilver ? "silver" : "goodwill";
	Command.size = FMath::Clamp(Size, 0, 2);
	Submit(Command);
	return true;
}

bool UTradePanelSubsystem::SendHelpHome(const FString& Faction, int32 Tile)
{
	colony::AllyCommand Command;
	Command.map = Tile;
	Command.action = "dismiss";
	Command.faction = TCHAR_TO_UTF8(*Faction);
	Submit(Command);
	return true;
}

int32 UTradePanelSubsystem::GetHelpTile() const
{
	const USimSubsystem* Bridge = GetBridge();
	const colony::Sim* Colony = Bridge ? Bridge->GetColonySim() : nullptr;
	if (!Colony)
	{
		return -1;
	}
	const int32 Attack = GetAssaultTile();
	// The attack being watched first, then a fight at home, then an attack elsewhere.
	return Attack >= 0 && (Attack == Bridge->GetViewedTile() || Colony->allies().enemies() == 0) ? Attack : -1;
}

void UTradePanelSubsystem::DrawHelp(const colony::Sim& There, int32 Tile, const std::string& FactionName, float Scale)
{
	const FString Faction = UTF8_TO_TCHAR(FactionName.c_str());
	const colony::AllySystem& Allies = There.allies();
	bool bHere = false;
	// A copy: "Send home" steps the sim at once while the game is paused, and that can take a group off the list.
	const auto Groups = Allies.state().contingents;
	for (const colony::Contingent& Group : Groups)
	{
		if (Group.faction != FactionName)
		{
			continue;
		}
		bHere = bHere || !(Group.phase == colony::AllyPhase::Resting && Group.fetched);
		int Able = 0;
		int Downed = 0;
		Allies.count(Group, Able, Downed);
		ImGui::PushID(static_cast<int>(Group.id));
		if (Group.phase == colony::AllyPhase::Coming)
		{
			const double Hours = FMath::Max(0.0, static_cast<double>(Group.at - There.time().seconds) / colony::kSecondsPerHour);
			TpTextColored(ColonyHud::Good(), FString::Printf(TEXT("Their fighters are on the way: here in %.1f h."), Hours));
		}
		else
		{
			TpTextColored(ColonyHud::Good(), FString::Printf(TEXT("%d of them here, %s%s%s."), Able, UTF8_TO_TCHAR(colony::allyPhaseName(Group.phase)),
				Downed > 0 ? *FString::Printf(TEXT(", %d down"), Downed) : TEXT(""), Group.lost > 0 ? *FString::Printf(TEXT(", %d dead"), Group.lost) : TEXT("")));
		}
		if (Group.phase == colony::AllyPhase::Coming || Group.phase == colony::AllyPhase::Fighting)
		{
			ImGui::SameLine();
			if (ColonyHud::Button(TEXT("Send home")))
			{
				SendHelpHome(Faction, Tile);
			}
			ColonyHud::Tip(TEXT("They pick up their wounded and leave. You get nothing back."));
		}
		ImGui::PopID();
	}
	if (bHere)
	{
		return;
	}
	static const TCHAR* const Sizes[3] = {TEXT("A few"), TEXT("A group"), TEXT("Many")};
	int32& Size = HelpSizes.FindOrAdd(Faction, 1);
	const bool bAlly = There.trade().relation(FactionName) == colony::Relation::Ally;
	const colony::AllyTerms Favour = There.allyTerms(FactionName, colony::AllyPay::Goodwill, Size);
	const colony::AllyTerms Hired = There.allyTerms(FactionName, colony::AllyPay::Silver, Size);
	if (!Favour.can && !Hired.can)
	{
		// One quiet line, not greyed buttons. An ally's reason is why a favour won't do; anyone else can only be hired.
		TpTextColored(ColonyHud::TextFaint(), FString::Printf(TEXT("Fighters: %s."), UTF8_TO_TCHAR((bAlly ? Favour.why : Hired.why).c_str())));
		return;
	}
	ImGui::SetNextItemWidth(110.0f * Scale);
	if (ImGui::BeginCombo("##helpsize", TCHAR_TO_UTF8(Sizes[Size])))
	{
		for (int32 Index = 0; Index < 3; ++Index)
		{
			if (ImGui::Selectable(TCHAR_TO_UTF8(Sizes[Index]), Size == Index))
			{
				Size = Index;
			}
		}
		ImGui::EndCombo();
	}
	const colony::AllyTerms& Terms = Favour.can ? Favour : Hired;
	const FString Comes = FString::Printf(TEXT("About %d fighters, here in %.1f h. They fight beside you, take nothing and go home after. Every one who dies costs goodwill, and more if your people kill them."),
		Terms.people, Terms.hours);
	if (bAlly)
	{
		ImGui::SameLine();
		ImGui::BeginDisabled(!Favour.can);
		if (ColonyHud::Button(FString::Printf(TEXT("Ask for fighters (-%.0f reputation)"), Favour.goodwill)))
		{
			AskForHelp(Faction, Tile, false, Size);
		}
		ImGui::EndDisabled();
		ColonyHud::Tip(Favour.can ? Comes : FString(UTF8_TO_TCHAR(Favour.why.c_str())));
	}
	ImGui::SameLine();
	ImGui::BeginDisabled(!Hired.can);
	if (ColonyHud::Button(FString::Printf(TEXT("Hire fighters (%d silver)"), Hired.silver)))
	{
		AskForHelp(Faction, Tile, true, Size);
	}
	ImGui::EndDisabled();
	ColonyHud::Tip(Hired.can ? Comes : FString(UTF8_TO_TCHAR(Hired.why.c_str())));
}

void UTradePanelSubsystem::DrawAssaultStrip(USimSubsystem& Bridge, float Scale, float Margin)
{
	// Only on another map with a settlement (docs/design/assault.md): what its people are doing, the Attack button while
	// they are at peace, and while the colony attacks, how the fight goes and the allies it can call.
	const colony::Sim* Colony = Bridge.GetColonySim();
	const colony::Sim* Here = Bridge.GetSim();
	const int32 Tile = Bridge.GetViewedTile();
	if (!Colony || !Here || Here == Colony || Tile < 0)
	{
		return;
	}
	const colony::Visit* Settlement = TpSettlementOn(*Here);
	const colony::AssaultState& Assault = Here->assault();
	if (!Settlement && Assault.phase == colony::AssaultPhase::None)
	{
		return;
	}
	const colony::World* World = Colony->world();
	FString Place = TEXT("The settlement");
	if (World && Tile < World->tileCount() && World->tile(Tile).settlement != colony::kNoSettlement)
	{
		Place = UTF8_TO_TCHAR(World->settlements()[static_cast<size_t>(World->tile(Tile).settlement)].name.c_str());
	}
	const std::string FactionName = Settlement ? Settlement->faction : Assault.faction;
	const colony::Def* Faction = Here->defs().find("Factions", FactionName);
	const FString Who = Faction ? TpCapital(Faction->label()) : FString(UTF8_TO_TCHAR(FactionName.c_str()));

	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	// Under the visits strip, in the middle at the top.
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x * 0.5f, Viewport->Pos.y + Margin + 150.0f * Scale), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
	ImGui::SetNextWindowBgAlpha(0.7f);
	if (ImGui::Begin("##AssaultStrip", nullptr, TpFlags()))
	{
		++Stats.AssaultFrames;
		switch (Assault.phase)
		{
			case colony::AssaultPhase::Taken:
				TpTextColored(ColonyHud::Good(), FString::Printf(TEXT("%s has fallen. Its goods are yours to take."), *Place));
				break;
			case colony::AssaultPhase::UnderAttack:
			{
				const int32 Standing = static_cast<int32>(Assault.posts.size());
				TpTextColored(ColonyHud::Bad(), FString::Printf(TEXT("Attacking %s (%s)"), *Place, *Who));
				TpText(Assault.routed ? FString(TEXT("Its defenders are running."))
									  : FString::Printf(TEXT("%d of %d defenders %s."), Standing, Assault.defendersAtStart, TpLineWords(Assault.line)));
				int32 Reinforcing = 0;
				int32 Allies = 0;
				int64 NextReinforce = -1;
				for (const colony::AssaultArrival& Coming : Assault.coming)
				{
					if (Coming.ally)
					{
						++Allies;
					}
					else
					{
						++Reinforcing;
						NextReinforce = NextReinforce < 0 ? Coming.at : FMath::Min<int64>(NextReinforce, Coming.at);
					}
				}
				if (Reinforcing > 0)
				{
					const double Hours = FMath::Max(0.0, static_cast<double>(NextReinforce - Bridge.GetGameSeconds()) / colony::kSecondsPerHour);
					TpTextColored(ColonyHud::Bad(), FString::Printf(TEXT("%d group%s of reinforcements on the way, the first in %.1f h."),
						Reinforcing, Reinforcing == 1 ? TEXT("") : TEXT("s"), Hours));
				}
				if (Allies > 0)
				{
					TpTextColored(ColonyHud::Good(), FString::Printf(TEXT("%d allied group%s on the way."), Allies, Allies == 1 ? TEXT("") : TEXT("s")));
				}
				// Help: every faction that isn't an enemy, for goodwill or silver (docs/design/allies.md).
				bool bAnyone = false;
				for (const colony::GoodwillView& Line : Bridge.GetCurrentSnapshot().goodwill)
				{
					const colony::Def* AllyDef = Colony->defs().find("Factions", Line.faction);
					if (Line.faction == Assault.faction || Colony->trade().hostile(Line.faction) || !AllyDef || AllyDef->count("pawnKinds") == 0)
					{
						continue;
					}
					bAnyone = true;
					ImGui::PushID(Line.faction.c_str());
					TpText(TpCapital(AllyDef->label()));
					DrawHelp(*Here, Tile, Line.faction, Scale);
					ImGui::PopID();
				}
				if (!bAnyone)
				{
					TpTextColored(ColonyHud::TextFaint(), FString(TEXT("Nobody to ask for help.")));
				}
				break;
			}
			default:
			{
				const bool bHostile = Settlement && Settlement->phase == colony::VisitPhase::Defending;
				if (Assault.phase == colony::AssaultPhase::Repelled)
				{
					TpTextColored(ColonyHud::Bad(), FString::Printf(TEXT("The attack on %s was beaten back."), *Place));
				}
				else if (Assault.phase == colony::AssaultPhase::Withdrawn)
				{
					TpText(FString::Printf(TEXT("Your people withdrew from %s."), *Place));
				}
				if (bHostile)
				{
					TpTextColored(ColonyHud::Bad(), FString::Printf(TEXT("%s (%s) is at war with you. Its people fight anyone of yours who comes."), *Place, *Who));
				}
				else if (Settlement)
				{
					TpText(FString::Printf(TEXT("%s (%s), at peace with you."), *Place, *Who));
					if (!bAttackArmed)
					{
						if (ColonyHud::Button(TEXT("Attack")))
						{
							bAttackArmed = true;
						}
						ColonyHud::Tip(TEXT("Attack this settlement. Its faction becomes your enemy."));
					}
					else
					{
						TpTextColored(ColonyHud::Bad(), FString::Printf(TEXT("Attack? The %s become your enemy."), *Who));
						if (ColonyHud::Button(TEXT("Yes, attack")))
						{
							AttackSettlement();
						}
						ImGui::SameLine();
						if (ColonyHud::Button(TEXT("No")))
						{
							bAttackArmed = false;
						}
					}
				}
				break;
			}
		}
	}
	ImGui::End();
}

void UTradePanelSubsystem::DrawFactionsWindow(USimSubsystem& Bridge, float Scale)
{
	// RimWorld's Factions tab: each faction with its tech level, what it does, a goodwill bar with the hostile and ally lines,
	// and the comms console's caravan request for an ally (docs/design/comms-console.md).
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	const colony::Sim& Sim = *Bridge.GetSim();
	const colony::TradeSystem& Trade = Sim.trade();
	const colony::TradeRules& Rules = Trade.rules();
	const int64 Now = Bridge.GetGameSeconds();
	const float Width = FMath::Min(760.0f * Scale, Viewport->Size.x - 32.0f * Scale);
	// Bottom edge just above the bar, so a long list grows upward and scrolls rather than running off the screen.
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x * 0.5f, ColonyHud::AboveBar(Viewport, Scale)), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
	ImGui::SetNextWindowSizeConstraints(ImVec2(Width, 0.0f), ImVec2(Width, (ColonyHud::AboveBar(Viewport, Scale) - Viewport->Pos.y) * 0.85f));
	ColonyHud::HoldWidth("##FactionsWindow", Scale);
	if (ImGui::Begin("##FactionsWindow", nullptr, ColonyHud::BoxFlags() & ~ImGuiWindowFlags_NoScrollbar))
	{
		++Stats.FactionFrames;
		ColonyHud::Title(TEXT("Factions"));
		ImGui::SameLine(ImGui::GetWindowWidth() - ImGui::GetStyle().WindowPadding.x - ImGui::CalcTextSize("Close").x - 2.0f * ImGui::GetStyle().FramePadding.x);
		if (ColonyHud::Button(TEXT("Close")))
		{
			bFactionsOpen = false;
		}
		const colony::Entity Speaker = GetNegotiator();
		const bool bConsole = Trade.commsConsole(Speaker) != colony::kNoEntity;
		ColonyHud::TextColored(ColonyHud::TextDim(), bConsole
			? FString::Printf(TEXT("Comms console ready. %s does the talking."), *NameOf(Speaker))
			: FString(TEXT("Build a comms console (and power it) to call allies for a caravan or for fighters.")));
		ImGui::Separator();

		// The player's own colony first, with its crest.
		if (UTexture* Ours = TpFactionEmblem("colony", Sim.seed(), 40.0f * Scale))
		{
			ImGui::Image(ImTextureRef(Ours), ImVec2(40.0f * Scale, 40.0f * Scale));
			ImGui::SameLine(0.0f, 10.0f * Scale);
			ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 20.0f * Scale - ImGui::GetTextLineHeight() * 0.5f);
			ColonyHud::Heading(TEXT("Your colony"));
			ImGui::Separator();
		}
		const colony::TradeState& State = Trade.state();
		for (const colony::GoodwillView& Line : Bridge.GetCurrentSnapshot().goodwill)
		{
			if (!Line.emerged)
			{
				continue; // nobody here has met them yet (docs/design/factions.md)
			}
			const colony::Def* Faction = Sim.defs().find("Factions", Line.faction);
			const FString Name = Faction ? TpCapital(Faction->label()) : UTF8_TO_TCHAR(Line.faction.c_str());
			const ImVec4 Color = Line.relation == 0 ? ColonyHud::Bad() : Line.relation == 2 ? ColonyHud::Good() : ColonyHud::TextMain();
			ImGui::PushID(Line.faction.c_str());

			// The faction's emblem first, then its name, relation and what it does (sneed 2026-12-04: faction icons, a few
			// variants each; which one a faction wears is fixed by the game's seed).
			if (UTexture* Emblem = TpFactionEmblem(Line.faction, Sim.seed(), 56.0f * Scale))
			{
				const ImVec2 EmblemMin = ImGui::GetCursorScreenPos();
				ImGui::Dummy(ImVec2(56.0f * Scale, 56.0f * Scale));
				HudIcons::Draw(ImGui::GetWindowDrawList(), Emblem, ImVec2(EmblemMin.x + 28.0f * Scale, EmblemMin.y + 28.0f * Scale), 56.0f * Scale);
				if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
				{
					ImGui::BeginTooltip();
					ImGui::Image(ImTextureRef(Emblem), ImVec2(160.0f * Scale, 160.0f * Scale));
					ImGui::EndTooltip();
				}
				ImGui::SameLine(0.0f, 10.0f * Scale);
				ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 28.0f * Scale - ImGui::GetTextLineHeight() * 0.5f);
			}
			ColonyHud::Heading(Name);
			ImGui::SameLine();
			ColonyHud::TextColored(Color, UTF8_TO_TCHAR(TpRelationWord(Line.relation)));
			if (Faction)
			{
				TArray<FString> Does;
				Does.Add(UTF8_TO_TCHAR(Faction->text("techLevel", "Industrial").c_str()));
				if (Faction->flag("canRaid"))
				{
					Does.Add(TEXT("raids"));
				}
				if (Faction->flag("canTrade"))
				{
					Does.Add(TEXT("trades"));
				}
				if (Faction->flag("canVisit"))
				{
					Does.Add(TEXT("visits"));
				}
				ImGui::SameLine();
				ColonyHud::TextColored(ColonyHud::TextFaint(), FString::Join(Does, TEXT(", ")));
				if (Faction->flag("permanentEnemy"))
				{
					ImGui::SameLine();
					ColonyHud::TextColored(ColonyHud::Bad(), TEXT("permanent enemy"));
					ColonyHud::Tip(TEXT("Never makes peace, whatever you give"));
				}
			}

			if (Line.provoked)
			{
				ColonyHud::TextColored(ColonyHud::Bad(), FString::Printf(TEXT("You attacked their people. Those near here strike back for %.0f more hours, or until you leave them be."),
					FMath::Max(0.0, static_cast<double>(Line.calmAt - Now) / colony::kSecondsPerHour)));
			}
			if (Line.noReputation)
			{
				ColonyHud::TextColored(ColonyHud::TextDim(), TEXT("Every settlement of theirs stands alone. What one thinks of you, the next has never heard."));
			}

			// What they believe in one line; how they live opens under it.
			if (const colony::FactionCustoms* Customs = Sim.customs().of(Line.faction))
			{
				const FString FactionKey = UTF8_TO_TCHAR(Line.faction.c_str());
				const bool bShown = OpenCustoms.Contains(FactionKey);
				ImGui::PushTextWrapPos(0.0f);
				ColonyHud::TextColored(ColonyHud::TextDim(), UTF8_TO_TCHAR(Customs->creed.c_str()));
				ImGui::PopTextWrapPos();
				if (Line.faction == "PartyLine" && Sim.caller().door() > 0.0f)
				{
					ColonyHud::TextColored(ColonyHud::Bad(), FString::Printf(TEXT("Their door is %.0f%% built."), Sim.caller().door() * 100.0f));
					ColonyHud::Tip(TEXT("Every person they carry off moves it along. The further it is, the more their operators can do. Smash the door in their town to set it back."));
				}
				if (ColonyHud::Button(bShown ? TEXT("Hide customs") : TEXT("Customs"), bShown))
				{
					if (bShown)
					{
						OpenCustoms.Remove(FactionKey);
					}
					else
					{
						OpenCustoms.Add(FactionKey);
					}
				}
				if (bShown)
				{
					TpDrawCustoms(Sim, *Customs, Scale);
				}
			}

			// The reputation bar: -100 to 100, filled from the middle, with the war and ally lines.
			if (!Line.noReputation)
			{
				const float BarWidth = Width - 2.0f * ImGui::GetStyle().WindowPadding.x - 80.0f * Scale;
				const float BarHeight = 14.0f * Scale;
				const ImVec2 Min = ImGui::GetCursorScreenPos();
				const ImVec2 Max(Min.x + BarWidth, Min.y + BarHeight);
				ImDrawList* Draw = ImGui::GetWindowDrawList();
				const float Span = FMath::Max(1.0f, Rules.goodwillMax - Rules.goodwillMin);
				const auto At = [&](float Goodwill) { return Min.x + BarWidth * FMath::Clamp((Goodwill - Rules.goodwillMin) / Span, 0.0f, 1.0f); };
				Draw->AddRectFilled(Min, Max, ImGui::GetColorU32(ColonyHud::FieldBg()));
				const float Zero = At(0.0f);
				const float Value = At(Line.goodwill);
				Draw->AddRectFilled(ImVec2(FMath::Min(Zero, Value), Min.y + 2.0f * Scale), ImVec2(FMath::Max(Zero, Value), Max.y - 2.0f * Scale),
					ImGui::GetColorU32(Line.relation == 0 ? ColonyHud::Bad() : Line.relation == 2 ? ColonyHud::Good() : ColonyHud::Accent()));
				for (const float Mark : {Rules.hostileAtOrBelow, 0.0f, Rules.alliedAtOrAbove})
				{
					const float X = At(Mark);
					Draw->AddLine(ImVec2(X, Min.y), ImVec2(X, Max.y), ImGui::GetColorU32(ColonyHud::ButtonBorder()), 1.0f);
				}
				Draw->AddRect(Min, Max, ImGui::GetColorU32(ColonyHud::Border()));
				ImGui::Dummy(ImVec2(BarWidth, BarHeight));
				ColonyHud::Tip(FString::Printf(TEXT("Reputation %.0f. At war at %.0f or less, ally at %.0f or more. A grudge fades by %.1f a day; a war only ends when you make it good."),
					Line.goodwill, Rules.hostileAtOrBelow, Rules.alliedAtOrAbove, Rules.driftPerDay));
				ImGui::SameLine();
				ColonyHud::TextColored(Color, FString::Printf(TEXT("%+.0f"), Line.goodwill));
			}

			// Its last few goodwill changes, newest first, with why (the sim's goodwill log).
			{
				int32 Shown = 0;
				FString Recent;
				for (auto It = State.goodwillLog.rbegin(); It != State.goodwillLog.rend() && Shown < 3; ++It)
				{
					if (It->faction != Line.faction)
					{
						continue;
					}
					const FString Why = It->reason.empty() ? FString(TEXT("change")) : FString(UTF8_TO_TCHAR(It->reason.c_str()));
					Recent += FString::Printf(TEXT("%s%+.0f %s (day %lld)"), Shown > 0 ? TEXT(",  ") : TEXT(""), It->amount, *Why,
						static_cast<long long>(It->at / colony::kSecondsPerDay) + 1);
					++Shown;
				}
				if (Shown > 0)
				{
					ColonyHud::TextColored(ColonyHud::TextDim(), FString::Printf(TEXT("Lately: %s"), *Recent));
				}
			}

			// Fighters to stand beside the colony, at home or in its attack on a settlement (docs/design/allies.md).
			if (const colony::Sim* Colony = Bridge.GetColonySim(); Colony && Line.relation != 0 && Faction && Faction->count("pawnKinds") > 0)
			{
				const int32 HelpTile = GetHelpTile();
				const colony::Sim* There = HelpTile >= 0 ? Colony->otherMap(HelpTile) : Colony;
				if (There && !(HelpTile >= 0 && There->assault().faction == Line.faction))
				{
					DrawHelp(*There, HelpTile, Line.faction, Scale);
				}
			}

			// The caravan request: only factions that send caravans.
			const size_t KindCount = Faction ? Faction->count("traders.caravan") : 0;
			if (Faction && Faction->flag("canTrade") && KindCount > 0)
			{
				const colony::CaravanRequest* Coming = nullptr;
				for (const colony::CaravanRequest& Request : State.requests)
				{
					if (Request.faction == Line.faction)
					{
						Coming = &Request;
					}
				}
				int64 CalledAt = -1;
				for (const colony::CommsCall& Call : State.calls)
				{
					if (Call.faction == Line.faction)
					{
						CalledAt = Call.at;
					}
				}
				const int64 ReadyAt = CalledAt < 0 ? 0 : CalledAt + static_cast<int64>(Rules.requestCooldownDays * static_cast<float>(colony::kSecondsPerDay));
				FString Blocker;
				if (Coming)
				{
					Blocker = FString::Printf(TEXT("A caravan is on its way: it walks in within %.0f hours."),
						FMath::Max(0.0, static_cast<double>(Coming->arriveAt - Now) / colony::kSecondsPerHour));
				}
				else if (Line.relation != 2)
				{
					Blocker = FString::Printf(TEXT("Only an ally sends caravans when called (reputation %.0f or more)."), Rules.alliedAtOrAbove);
				}
				else if (ReadyAt > Now)
				{
					Blocker = FString::Printf(TEXT("Asked lately: they can be called again in %.1f days."), static_cast<double>(ReadyAt - Now) / colony::kSecondsPerDay);
				}
				else if (!bConsole)
				{
					Blocker = TEXT("Needs a powered comms console a colonist can walk to.");
				}

				// A faction that is no ally gets one quiet line, not a greyed button.
				if (!Coming && Line.relation != 2)
				{
					ColonyHud::TextColored(ColonyHud::TextFaint(), FString::Printf(TEXT("Sends a caravan when called once it is an ally (reputation %.0f)."), Rules.alliedAtOrAbove));
					ImGui::Spacing();
					ImGui::PopID();
					continue;
				}
				FString& Kind = RequestKinds.FindOrAdd(UTF8_TO_TCHAR(Line.faction.c_str()));
				ImGui::BeginDisabled(!Blocker.IsEmpty());
				if (ColonyHud::Button(FString::Printf(TEXT("Call for a caravan (-%.0f reputation)"), Rules.requestGoodwillCost)))
				{
					colony::CommsCommand Command;
					Command.action = "RequestCaravan";
					Command.faction = Line.faction;
					Command.traderKind = TCHAR_TO_UTF8(*Kind);
					Command.negotiator = Speaker;
					Submit(Command);
				}
				ImGui::SameLine();
				ImGui::SetNextItemWidth(200.0f * Scale);
				const colony::Def* KindDef = Kind.IsEmpty() ? nullptr : Sim.defs().find("TraderKinds", TCHAR_TO_UTF8(*Kind));
				const FString KindLabel = Kind.IsEmpty() ? FString(TEXT("Any trader")) : KindDef ? TpCapital(KindDef->label()) : Kind;
				if (ImGui::BeginCombo("##kind", TCHAR_TO_UTF8(*KindLabel)))
				{
					if (ImGui::Selectable("Any trader", Kind.IsEmpty()))
					{
						Kind.Reset();
					}
					for (size_t Index = 0; Index < KindCount; ++Index)
					{
						const std::string KindName = Faction->textAt("traders.caravan", Index);
						const colony::Def* Option = Sim.defs().find("TraderKinds", KindName);
						const FString OptionName = UTF8_TO_TCHAR(KindName.c_str());
						const FString OptionLabel = Option ? TpCapital(Option->label()) : OptionName;
						if (ImGui::Selectable(TCHAR_TO_UTF8(*OptionLabel), Kind == OptionName))
						{
							Kind = OptionName;
						}
					}
					ImGui::EndCombo();
				}
				ImGui::EndDisabled();
				if (!Blocker.IsEmpty())
				{
					ColonyHud::TextColored(ColonyHud::TextFaint(), Blocker);
				}
				else
				{
					ColonyHud::TextColored(ColonyHud::TextFaint(), FString::Printf(TEXT("They come %.0f days after the call."), Rules.requestArrivalDays));
				}
			}
			ImGui::Spacing();
			ImGui::PopID();
		}
	}
	ImGui::End();
}
