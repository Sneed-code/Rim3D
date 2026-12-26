#include "TalentMovesSubsystem.h"

#include "Engine/Texture.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

#include <imgui.h>

#include "AbilitySubsystem.h"
#include "ActionBar.h"
#include "BlastFxSubsystem.h"
#include "ColonyHudStyle.h"
#include "ColonyHudSubsystem.h"
#include "DarkSightSubsystem.h"
#include "KeyBindings.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

#include <string>

namespace
{
	TAutoConsoleVariable<int32> GTalentMovesBar(
		TEXT("Talents.Bar"), 1, TEXT("1 shows the talent moves on the abilities' bar while walking, 0 hides them (the keys still work)."), ECVF_Default);

	constexpr int32 TalentMovesTrees = 4;

	/** Where a talent's tree stands in TalentRules' list, or INDEX_NONE. */
	int32 TalentMovesTreeOf(const colony::DefDatabase& Defs, colony::DefId Talent)
	{
		const colony::Def* Rules = Defs.find("Rules", "TalentRules");
		const std::string Tree = Talent.valid() ? Defs.get(Talent).text("tree") : std::string();
		const int32 Count = Rules ? FMath::Min(TalentMovesTrees, static_cast<int32>(Rules->count("trees"))) : 0;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (Rules->text(("trees." + std::to_string(Index) + ".name").c_str()) == Tree)
			{
				return Index;
			}
		}
		return INDEX_NONE;
	}

	FString TalentMovesThing(const colony::Def& Talent) { return FString(TEXT("talent:")) + UTF8_TO_TCHAR(Talent.defName().c_str()); }

	/** The tree's colour for the glow and the tile's edge while its move works. */
	ImVec4 TalentMovesColor(int32 TreeIndex, float Alpha)
	{
		static const ImVec4 Colors[TalentMovesTrees] = {
			ImVec4(0.30f, 0.80f, 1.00f, 1.0f),   // cybernetics: electric blue
			ImVec4(1.00f, 0.30f, 0.22f, 1.0f),   // biology: blood
			ImVec4(0.72f, 0.45f, 1.00f, 1.0f),   // psy: violet
			ImVec4(0.37f, 0.83f, 0.66f, 1.0f)};  // engineering: the house jade
		ImVec4 Out = Colors[FMath::Clamp(TreeIndex, 0, TalentMovesTrees - 1)];
		Out.w = Alpha;
		return Out;
	}

	/** A soft glow along the four edges of the screen. */
	void TalentMovesGlow(const ImGuiViewport* Viewport, const ImVec4& Color)
	{
		ImDrawList* Back = ImGui::GetBackgroundDrawList();
		const ImU32 On = ImGui::GetColorU32(Color);
		const ImU32 Off = ImGui::GetColorU32(ImVec4(Color.x, Color.y, Color.z, 0.0f));
		const ImVec2 A = Viewport->Pos;
		const ImVec2 B(A.x + Viewport->Size.x, A.y + Viewport->Size.y);
		const float Deep = Viewport->Size.y * 0.13f;
		Back->AddRectFilledMultiColor(A, ImVec2(B.x, A.y + Deep), On, On, Off, Off);
		Back->AddRectFilledMultiColor(ImVec2(A.x, B.y - Deep), B, Off, Off, On, On);
		Back->AddRectFilledMultiColor(A, ImVec2(A.x + Deep, B.y), On, Off, Off, On);
		Back->AddRectFilledMultiColor(ImVec2(B.x - Deep, A.y), B, Off, On, On, Off);
	}
}

bool UTalentMovesSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UTalentMovesSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTalentMovesSubsystem, STATGROUP_Tickables);
}

void UTalentMovesSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USimSubsystem* Source = Collection.InitializeDependency<USimSubsystem>())
	{
		Bridge = Source;
		EventHandle = Source->OnSimEvent.AddUObject(this, &UTalentMovesSubsystem::OnSimEvent);
	}
}

void UTalentMovesSubsystem::Deinitialize()
{
	if (USimSubsystem* Source = Bridge.Get())
	{
		Source->OnSimEvent.Remove(EventHandle);
	}
	Super::Deinitialize();
}

const colony::TalentView* UTalentMovesSubsystem::FindTalents() const
{
	const USimSubsystem* Source = Bridge.Get();
	const UProtagonistSubsystem* Protagonist = GetWorld() ? GetWorld()->GetSubsystem<UProtagonistSubsystem>() : nullptr;
	if (!Source || !Source->GetSim() || !Protagonist || !Protagonist->IsDirectMode())
	{
		return nullptr;
	}
	const colony::Entity Me = Protagonist->GetControlled();
	for (const colony::TalentView& View : Source->GetCurrentSnapshot().talents)
	{
		if (View.pawn == Me)
		{
			return &View;
		}
	}
	return nullptr;
}

bool UTalentMovesSubsystem::UseMove(int32 TreeIndex)
{
	USimSubsystem* Source = Bridge.Get();
	const colony::TalentView* Talents = FindTalents();
	if (!Source || !Talents)
	{
		return false;
	}
	const colony::DefDatabase& Defs = Source->GetSim()->defs();
	for (const colony::TalentMoveView& Move : Talents->moves)
	{
		if (!Move.toggle && TalentMovesTreeOf(Defs, Move.talent) == TreeIndex)
		{
			if (Move.cooldownLeft > 0.0f)
			{
				return false;  // the tile shows how long; no error message for an eager finger
			}
			Source->Submit(colony::UseTalentMoveCommand{Talents->pawn, Defs.get(Move.talent).defName()});
			++Stats.MovesUsed;
			return true;
		}
	}
	return false;
}

void UTalentMovesSubsystem::OnSimEvent(const colony::Event& Event)
{
	if (Event.type != colony::EventType::TalentMoveUsed)
	{
		return;
	}
	++Stats.MovesSeen;
	const USimSubsystem* Source = Bridge.Get();
	UBlastFxSubsystem* Blast = GetWorld() ? GetWorld()->GetSubsystem<UBlastFxSubsystem>() : nullptr;
	if (Source && Blast && Event.amount > 0.0f)
	{
		Blast->AddSlamImpact(Source->SimToWorld(Event.x, Event.y, Event.cell.level), FVector::ForwardVector, 2.0f, EImpactDust::Soil);
	}
}

void UTalentMovesSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const USimSubsystem* Source = Bridge.Get();
	const colony::TalentView* Talents = FindTalents();
	if (!Source || !Talents || Talents->moves.empty() || Rim3DKeys::AreGameKeysBlocked())
	{
		return;
	}
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		const colony::DefDatabase& Defs = Source->GetSim()->defs();
		int32 Pressed = INDEX_NONE;
		for (const colony::TalentMoveView& Move : Talents->moves)
		{
			if (!Move.toggle && Rim3DKeys::WasPressed(PC, Rim3DBar::ActionOf(TalentMovesThing(Defs.get(Move.talent)))))
			{
				Pressed = TalentMovesTreeOf(Defs, Move.talent);
			}
		}
		if (Pressed != INDEX_NONE)
		{
			UseMove(Pressed);
		}
	}
	const UColonyHudSubsystem* Hud = GetWorld()->GetSubsystem<UColonyHudSubsystem>();
	if (GTalentMovesBar.GetValueOnGameThread() != 0 && !(Hud && Hud->IsMainMenuOpen()))
	{
		DrawWorking(*Source, *Talents);
	}
}

void UTalentMovesSubsystem::GetTiles(TArray<FAbilityTile>& Out) const
{
	const USimSubsystem* Source = Bridge.Get();
	const colony::TalentView* Talents = GTalentMovesBar.GetValueOnGameThread() != 0 ? FindTalents() : nullptr;
	if (!Source || !Talents)
	{
		return;
	}
	const colony::DefDatabase& Defs = Source->GetSim()->defs();
	for (const colony::TalentMoveView& Move : Talents->moves)
	{
		const colony::Def& Talent = Defs.get(Move.talent);
		const ImVec4 Color = TalentMovesColor(TalentMovesTreeOf(Defs, Move.talent), 1.0f);
		FAbilityTile& Tile = Out.AddDefaulted_GetRef();
		Tile.Thing = TalentMovesThing(Talent);
		Tile.Icon = UTF8_TO_TCHAR(Talent.text("icon", "work_skills").c_str());
		Tile.Color = FLinearColor(Color.x, Color.y, Color.z);
		if (Move.toggle)
		{
			Tile.Charge = Move.charge;
			Tile.bSelected = Move.on;
			continue;
		}
		Tile.CooldownLeft = Move.cooldownLeft;
		Tile.CooldownFor = Move.cooldownFor;
		Tile.ActiveLeft = Move.activeLeft;
		Tile.ActiveFor = Move.activeFor;
	}
	const colony::Def* Sight = Talents->darkVision ? Defs.find("Talents", "DarkVision") : nullptr;
	if (Sight)
	{
		const UDarkSightSubsystem* Dark = GetWorld()->GetSubsystem<UDarkSightSubsystem>();
		const ImVec4 Color = TalentMovesColor(TalentMovesTreeOf(Defs, Sight->id()), 1.0f);
		FAbilityTile& Tile = Out.AddDefaulted_GetRef();
		Tile.Thing = TalentMovesThing(*Sight);
		Tile.Icon = UTF8_TO_TCHAR(Sight->text("icon", "work_skills").c_str());
		Tile.Color = FLinearColor(Color.x, Color.y, Color.z);
		Tile.bSelected = Dark && Dark->IsNightVisionOn();
	}
}

void UTalentMovesSubsystem::DrawWorking(const USimSubsystem& Source, const colony::TalentView& Talents)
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
	const float Scale = ColonyHud::ViewScale(Viewport);
	const colony::DefDatabase& Defs = Source.GetSim()->defs();
	for (const colony::TalentMoveView& Move : Talents.moves)
	{
		const int32 TreeIndex = TalentMovesTreeOf(Defs, Move.talent);
		if (!Move.toggle && TreeIndex != INDEX_NONE && Move.activeLeft > 0.0f && Move.activeFor > 0.0f)
		{
			// It fades with its last second.
			TalentMovesGlow(Viewport, TalentMovesColor(TreeIndex, 0.20f * FMath::Clamp(Move.activeLeft, 0.0f, 1.0f)));
		}
	}
	if (Talents.barrier > 0.0f && Talents.barrierFull > 0.0f)
	{
		// Under the health and stamina bars (UProtagonistSubsystem::DrawVitals: 12 + 6 + 9 from the margin).
		ImDrawList* Draw = ImGui::GetForegroundDrawList();
		const ImVec2 A(Viewport->Pos.x + 14.0f * Scale, Viewport->Pos.y + 54.0f * Scale);
		const ImVec2 B(A.x + 221.0f * Scale, A.y + 9.0f * Scale);
		Draw->AddRectFilled(A, B, IM_COL32(8, 14, 12, 205));
		Draw->AddRectFilled(A, ImVec2(A.x + (B.x - A.x) * FMath::Clamp(Talents.barrier / Talents.barrierFull, 0.0f, 1.0f), B.y), ImGui::GetColorU32(TalentMovesColor(3, 0.95f)));
		Draw->AddRect(A, B, ImGui::GetColorU32(ColonyHud::ButtonBorder()), 0.0f, 1.5f * Scale);
	}
	++Stats.BarFrames;
}
