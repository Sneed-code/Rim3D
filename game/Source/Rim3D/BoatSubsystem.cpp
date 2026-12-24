#include "BoatSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"

#include <imgui.h>

#include "ColonyHudStyle.h"
#include "ColonyHudSubsystem.h"
#include "FlyModeSubsystem.h"
#include "HandsOnSubsystem.h"
#include "KeyBindings.h"
#include "OrdersSubsystem.h"
#include "OverseerSubsystem.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "SimPicking.h"
#include "SimSubsystem.h"
#include "SoundSubsystem.h"
#include "VisualMesh.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Boats.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fishing.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

#include <vector>

namespace
{
	TAutoConsoleVariable<int32> GBoatsSpray(
		TEXT("Boats.Spray"), 1, TEXT("1 draws spray at the bow of a boat under way and bubbles round a sinking one, 0 none."), ECVF_Default);

	constexpr float BoatsRodM = 2.4f;        // how far out the rod's float hangs
	constexpr float BoatsWalkOffM = 1.0f;    // the line comes in when the player walks further than this
	constexpr int32 BoatsDropsMost = 260;
	constexpr float BoatsDropRadiusCm = 50.0f;
	const TCHAR* const BoatsSolidPath = TEXT("/Engine/EngineDebugMaterials/VertexColorMaterial.VertexColorMaterial");
	const TCHAR* const BoatsSprayPath = TEXT("/Game/Rim3D/Generated/Vehicles/M_JetDust.M_JetDust");

	FString BoatsCapital(const std::string& Text)
	{
		FString Out = UTF8_TO_TCHAR(Text.c_str());
		if (!Out.IsEmpty())
		{
			Out[0] = FChar::ToUpper(Out[0]);
		}
		return Out;
	}

	const colony::AircraftView* BoatsCraft(const colony::Snapshot& Snapshot, uint32 Id)
	{
		for (const colony::AircraftView& Craft : Snapshot.aircraft)
		{
			if (Craft.id == Id)
			{
				return &Craft;
			}
		}
		return nullptr;
	}

	const TCHAR* BoatsDoes(const colony::BoatView& Boat, const colony::AircraftView& Craft)
	{
		if (Craft.phase == static_cast<uint8>(colony::AircraftPhase::Wreck) || Craft.phase == static_cast<uint8>(colony::AircraftPhase::Crashing))
		{
			return TEXT("Going down");
		}
		switch (Boat.task)
		{
			case colony::BoatTask::ToGround: return TEXT("On the way out to fish");
			case colony::BoatTask::Fishing: return TEXT("Fishing");
			case colony::BoatTask::Home: return TEXT("Coming home");
			case colony::BoatTask::SailTo: return TEXT("Under way");
			case colony::BoatTask::Leave: return TEXT("Making for the open sea");
			case colony::BoatTask::ComeIn: return TEXT("Coming in from the sea");
			default: return Craft.rider != colony::kNoEntity ? TEXT("Somebody at the helm") : TEXT("Moored");
		}
	}
}

bool UBoatSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UBoatSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UBoatSubsystem, STATGROUP_Tickables);
}

void UBoatSubsystem::Deinitialize()
{
	if (Holder)
	{
		Holder->Destroy();
		Holder = nullptr;
	}
	Super::Deinitialize();
}

void UBoatSubsystem::Order(USimSubsystem& Bridge, const char* Action, uint32 Boat, float X, float Y, int32 Value, const std::string& Item) const
{
	colony::WaterOrderCommand Command;
	Command.action = Action;
	Command.boat = Boat;
	Command.x = X;
	Command.y = Y;
	Command.value = Value;
	Command.item = Item;
	if (const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>())
	{
		Command.pawn = Protagonist->GetControlled();
	}
	Bridge.Submit(std::move(Command));
	bOrdered = true;
}

const colony::ThingView* UBoatSubsystem::Mine(const USimSubsystem& Bridge) const
{
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	if (!Protagonist || !Protagonist->IsDirectMode() || !Protagonist->GetBody())
	{
		return nullptr;
	}
	const colony::ThingView* View = Bridge.GetCurrentSnapshot().find(Protagonist->GetControlled());
	return View && !View->dead && !View->downed ? View : nullptr;
}

const colony::BoatView* UBoatSubsystem::Helm(const USimSubsystem& Bridge, const colony::ThingView& Me, const colony::AircraftView** OutCraft) const
{
	if (Me.riding == 0)
	{
		return nullptr;
	}
	for (const colony::BoatView& Boat : Bridge.GetCurrentSnapshot().waters.boats)
	{
		if (Boat.craft == Me.riding)
		{
			const colony::AircraftView* Craft = BoatsCraft(Bridge.GetCurrentSnapshot(), Boat.craft);
			if (OutCraft)
			{
				*OutCraft = Craft;
			}
			return Craft ? &Boat : nullptr;
		}
	}
	return nullptr;
}

bool UBoatSubsystem::FindCast(const USimSubsystem& Bridge, const colony::ThingView& Me, FVector2D& Out) const
{
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const AProtagonistPawn* Body = Protagonist ? Protagonist->GetBody() : nullptr;
	if (!Body || Me.riding != 0 || Me.mount != colony::kNoEntity || Me.level != 0 || Me.waterDepth > 0.6f || Me.carriedCount > 0 || Me.carryingPawn != colony::kNoEntity)
	{
		return false;
	}
	// The rod points where the body does, so the float has to come down there: only when the player looks that way too.
	const FVector Look = Body->GetViewDirection();
	const FVector2D Way = FVector2D(Look.X, Look.Y).GetSafeNormal();
	if (Way.IsNearlyZero() || Look.Z > 0.35)
	{
		return false;
	}
	const colony::FishingSystem& Fishing = Bridge.GetSim()->fishing();
	const colony::Map& Map = Bridge.GetSim()->map();
	for (const float Reach : {BoatsRodM, BoatsRodM + 0.5f, BoatsRodM - 0.5f})
	{
		const FVector2D At(Me.x + Way.X * Reach, Me.y + Way.Y * Reach);
		const colony::CellPos Cell{FMath::FloorToInt32(At.X), FMath::FloorToInt32(At.Y), 0};
		if (Map.inBounds(Cell) && !Map.hasDeck(Cell) && Fishing.bodyAt(Cell) >= 0 && Map.waterDepthAt(At.X, At.Y) >= 0.4f)
		{
			Out = At;
			return true;
		}
	}
	return false;
}

bool UBoatSubsystem::CastOrPull()
{
	USimSubsystem* Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
	const colony::ThingView* Me = Bridge && Bridge->GetSim() ? Mine(*Bridge) : nullptr;
	if (!Me)
	{
		return false;
	}
	const colony::AircraftView* Craft = nullptr;
	if (const colony::BoatView* Boat = Helm(*Bridge, *Me, &Craft))
	{
		if (Craft->rider != Me->id)
		{
			return false;
		}
		Order(*Bridge, Boat->task == colony::BoatTask::Fishing ? "stop" : "fish", Boat->craft);
		return true;
	}
	if (Bridge->GetSim()->fishing().line(Me->id))
	{
		Order(*Bridge, "strike", 0);
		return true;
	}
	FVector2D At;
	if (!FindCast(*Bridge, *Me, At))
	{
		return false;
	}
	CastAt = FVector2D(Me->x, Me->y);
	Order(*Bridge, "cast", 0, static_cast<float>(At.X), static_cast<float>(At.Y));
	if (USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>())
	{
		Sounds->PlayCue(TEXT("Fish_Cast"), Bridge->SimToWorld(Me->x, Me->y, Me->level) + FVector(0.0, 0.0, 140.0));
	}
	return true;
}

void UBoatSubsystem::UpdateKeys(USimSubsystem& Bridge, const APlayerController& PC)
{
	bWantsInteract = false;
	const colony::ThingView* Me = Mine(Bridge);
	if (!Me)
	{
		return;
	}
	const colony::AircraftView* Craft = nullptr;
	if (const colony::BoatView* Boat = Helm(Bridge, *Me, &Craft))
	{
		const float Speed = FMath::Sqrt(Craft->vx * Craft->vx + Craft->vy * Craft->vy);
		bWantsInteract = Craft->rider == Me->id && (Boat->task == colony::BoatTask::Fishing || (Speed < 1.2f && Bridge.GetSim()->fishing().densityAt(
			colony::CellPos{FMath::FloorToInt32(Craft->x), FMath::FloorToInt32(Craft->y), 0}) > 0.02f));
	}
	else if (Bridge.GetSim()->fishing().line(Me->id))
	{
		bWantsInteract = true;
		if (FVector2D::Distance(FVector2D(Me->x, Me->y), CastAt) > BoatsWalkOffM)
		{
			Order(Bridge, "reel", 0);
			return;
		}
	}
	else
	{
		// Only where F has nothing better to do.
		const UHandsOnSubsystem* Hands = GetWorld()->GetSubsystem<UHandsOnSubsystem>();
		FVector2D At;
		bWantsInteract = (!Hands || !Hands->GetTarget().bValid || Hands->GetTarget().bGround) && FindCast(Bridge, *Me, At);
	}
	if (bWantsInteract && Bridge.GetSpeed() != 0 && Rim3DKeys::WasPressed(&PC, ERim3DAction::Interact))
	{
		CastOrPull();
	}
}

void UBoatSubsystem::DrawHelm(const USimSubsystem& Bridge) const
{
	const colony::ThingView* Me = Mine(Bridge);
	if (!Me)
	{
		return;
	}
	const ImGui::FScopedContext ScopedContext;
	const ImGuiViewport* Viewport = ScopedContext ? ImGui::GetMainViewport() : nullptr;
	if (!Viewport || Viewport->Size.x <= 0.0f || Viewport->Size.y <= 0.0f)
	{
		return;
	}
	const float Scale = ColonyHud::ViewScale(Viewport);
	const float Size = 18.0f * Scale;
	float LineY = Viewport->Pos.y + Viewport->Size.y * 0.72f;
	const auto Line = [&](const FString& Text, ImU32 Color)
	{
		const FTCHARToUTF8 Utf8(*Text);
		ImDrawList* Draw = ImGui::GetForegroundDrawList();
		const float LineX = Viewport->Pos.x + (Viewport->Size.x - ImGui::GetFont()->CalcTextSizeA(Size, FLT_MAX, 0.0f, Utf8.Get()).x) * 0.5f;
		Draw->AddText(ImGui::GetFont(), Size, ImVec2(LineX + 1.5f * Scale, LineY + 1.5f * Scale), IM_COL32(0, 0, 0, 200), Utf8.Get());
		Draw->AddText(ImGui::GetFont(), Size, ImVec2(LineX, LineY), Color, Utf8.Get());
		LineY += Size * 1.35f;
	};
	const FString Key = Rim3DKeys::GetKeyLabel(ERim3DAction::Interact);
	constexpr ImU32 Plain = IM_COL32(232, 226, 210, 235);
	const colony::AircraftView* Craft = nullptr;
	if (const colony::BoatView* Boat = Helm(Bridge, *Me, &Craft))
	{
		const int32 Water = FMath::RoundToInt32(Boat->water * 100.0f);
		if (Water >= 8)
		{
			Line(Water >= 60 ? FString(TEXT("She's going under. Make for the bank.")) : FString::Printf(TEXT("Taking in water: %d of 100"), Water),
				Water >= 40 ? IM_COL32(240, 100, 80, 250) : IM_COL32(255, 180, 90, 245));
		}
		if (Boat->holdKg > 0.05f)
		{
			Line(FString::Printf(TEXT("Hold %.0f of %.0f kg"), Boat->holdKg, Boat->holdMost), Plain);
		}
		if (bWantsInteract)
		{
			Line(Boat->task == colony::BoatTask::Fishing ? FString::Printf(TEXT("Fishing   %s take it in"), *Key) : FString::Printf(TEXT("%s fish here"), *Key), Plain);
		}
		return;
	}
	for (const colony::FishingLineView& Out : Bridge.GetCurrentSnapshot().waters.lines)
	{
		if (Out.pawn == Me->id && Bridge.GetSim()->fishing().line(Me->id))
		{
			Line(Out.bite ? FString::Printf(TEXT("%s  PULL"), *Key) : FString(TEXT("Watch the float")), Out.bite ? IM_COL32(255, 235, 140, 255) : Plain);
			return;
		}
	}
	if (bWantsInteract)
	{
		Line(FString::Printf(TEXT("%s cast a line"), *Key), Plain);
	}
}

bool UBoatSubsystem::HandleClick(const FSimPick& Pick)
{
	USimSubsystem* Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
	if (!Bridge || !Bridge->GetSim() || Pick.Kind != ESimPickKind::Cell)
	{
		return false;
	}
	const FVector Local = (Pick.Location - Bridge->GetWorldOrigin()) / 100.0;
	const colony::Snapshot& Snapshot = Bridge->GetCurrentSnapshot();
	if (bSailPick && Selected != 0)
	{
		bSailPick = false;
		Order(*Bridge, "sail", Selected, static_cast<float>(Local.X), static_cast<float>(Local.Y));
		return true;
	}
	for (const colony::BoatView& Boat : Snapshot.waters.boats)
	{
		const colony::AircraftView* Craft = BoatsCraft(Snapshot, Boat.craft);
		const colony::AircraftSpec* Spec = Craft ? Bridge->GetSim()->aircraft().spec(Craft->def) : nullptr;
		if (!Spec || Craft->faction != 1)
		{
			continue;
		}
		// On its deck, seen from above: along and across the hull, a little wider than it is.
		const double Dx = Local.X - Craft->x;
		const double Dy = Local.Y - Craft->y;
		const double Along = Dx * FMath::Cos(Craft->yaw) + Dy * FMath::Sin(Craft->yaw);
		const double Across = -Dx * FMath::Sin(Craft->yaw) + Dy * FMath::Cos(Craft->yaw);
		if (FMath::Abs(Along) < Spec->length * 0.5 + 0.8 && FMath::Abs(Across) < Spec->beam * 0.5 + 0.8)
		{
			Selected = Boat.craft;
			return true;
		}
	}
	if (Selected != 0)
	{
		Selected = 0;  // a click elsewhere closes the panel, and goes on to what it hit
	}
	return false;
}

void UBoatSubsystem::DrawPanel(USimSubsystem& Bridge)
{
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	const colony::BoatView* Boat = nullptr;
	for (const colony::BoatView& B : Snapshot.waters.boats)
	{
		Boat = B.craft == Selected ? &B : Boat;
	}
	const colony::AircraftView* Craft = Boat ? BoatsCraft(Snapshot, Boat->craft) : nullptr;
	const UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>();
	if (!Craft || !Overseer || !Overseer->IsOverseerActive())
	{
		Selected = 0;
		bSailPick = false;
		return;
	}
	const ImGui::FScopedContext ScopedContext;
	const ImGuiViewport* Viewport = ScopedContext ? ImGui::GetMainViewport() : nullptr;
	if (!Viewport || Viewport->Size.x <= 0.0f || Viewport->Size.y <= 0.0f)
	{
		return;
	}
	const colony::Sim& Sim = *Bridge.GetSim();
	const float Scale = ColonyHud::ViewScale(Viewport);
	ColonyHud::ApplyFrameStyle(Scale);
	const uint32 Id = Boat->craft;
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x, ColonyHud::AboveBar(Viewport, Scale)), ImGuiCond_Always, ImVec2(0.0f, 1.0f));
	ImGui::SetNextWindowSizeConstraints(ImVec2(420.0f * Scale, 0.0f), ImVec2(560.0f * Scale, Viewport->Size.y * 0.7f));
	if (ImGui::Begin("##BoatPanel", nullptr, ColonyHud::BoxFlags()))
	{
		++PanelFrames;
		ColonyHud::PushLarge();
		ColonyHud::Text(BoatsCapital(Sim.defs().get(Craft->def).label()));
		ColonyHud::PopLarge();
		ImGui::SameLine();
		if (ImGui::SmallButton(" x ##BoatClose"))
		{
			Selected = 0;
		}
		ColonyHud::TextColored(ColonyHud::TextDim(), BoatsDoes(*Boat, *Craft));
		FString State = FString::Printf(TEXT("Hull %d of 100"), FMath::RoundToInt32(Craft->health * 100.0f));
		if (Craft->fuel >= 0.0f)
		{
			State += FString::Printf(TEXT("   Fuel %d of 100"), FMath::RoundToInt32(Craft->fuel * 100.0f));
		}
		ColonyHud::Text(State);
		if (Boat->water > 0.05f)
		{
			ColonyHud::TextColored(ColonyHud::Bad(), FString::Printf(TEXT("Water aboard: %d of 100. Mend it at a slipway."), FMath::RoundToInt32(Boat->water * 100.0f)));
		}
		ImGui::Separator();
		if (ColonyHud::Button(bSailPick ? TEXT("Click where it is to go") : TEXT("Sail to"), bSailPick))
		{
			bSailPick = !bSailPick;
		}
		ColonyHud::Tip(TEXT("Needs somebody at the helm. Right click a colonist's way to a boat, or let your fishers man it."));
		ImGui::SameLine();
		if (ColonyHud::Button(TEXT("Stop")))
		{
			Order(Bridge, "stop", Id);
		}
		ImGui::SameLine();
		if (ColonyHud::Button(TEXT("Unload")))
		{
			Order(Bridge, "unload", Id);
		}
		ColonyHud::Tip(TEXT("Everything in the hold is put ashore. It has to lie within reach of the bank or a jetty."));
		bool bWork = Boat->work;
		if (ImGui::Checkbox("Fishers may take it out", &bWork))
		{
			Order(Bridge, "work", Id, 0.0f, 0.0f, bWork ? 1 : 0);
		}
		ColonyHud::Tip(TEXT("Colonists with Fishing work take it to the fishing grounds in the morning, and are home by dark."));

		ColonyHud::Heading(FString::Printf(TEXT("Hold: %.0f of %.0f kg"), Boat->holdKg, Boat->holdMost));
		if (Boat->hold.empty() && Boat->wanted.empty())
		{
			ColonyHud::TextColored(ColonyHud::TextFaint(), TEXT("Empty"));
		}
		for (const auto& [Item, Count] : Boat->hold)
		{
			ColonyHud::Text(FString::Printf(TEXT("%d  %s"), Count, *BoatsCapital(Sim.defs().get(Item).label())));
		}
		for (const auto& [Item, Count] : Boat->wanted)
		{
			ColonyHud::TextColored(ColonyHud::Ember(), FString::Printf(TEXT("%d  %s, still to be carried aboard"), Count, *BoatsCapital(Sim.defs().get(Item).label())));
			ImGui::SameLine();
			ImGui::PushID(static_cast<int>(Item.value));
			if (ImGui::SmallButton("leave it"))
			{
				Order(Bridge, "load", Id, 0.0f, 0.0f, 0, Sim.defs().get(Item).defName());
			}
			ImGui::PopID();
		}
		ImGui::SetNextItemWidth(90.0f * Scale);
		ImGui::InputInt("##BoatCount", &LoadCount, 0, 0);
		LoadCount = FMath::Clamp(LoadCount, 1, 9999);
		ImGui::SameLine();
		ImGui::SetNextItemWidth(220.0f * Scale);
		ImGui::InputTextWithHint("##BoatSearch", "of what? Type a name", LoadSearch, sizeof(LoadSearch));
		const FString Search = FString(UTF8_TO_TCHAR(LoadSearch)).TrimStartAndEnd();
		if (Search.Len() >= 2)
		{
			// What the colony has lying about, by name.
			TMap<FString, colony::DefId> Found;
			for (const colony::ThingView& View : Snapshot.things)
			{
				if (View.category == colony::ThingCategory::Item && View.def.valid() && Sim.boats().canStow(View.def))
				{
					const FString Name = BoatsCapital(Sim.defs().get(View.def).label());
					if (Name.Contains(Search))
					{
						Found.Add(Name, View.def);
					}
				}
			}
			Found.KeySort([](const FString& A, const FString& B) { return A < B; });
			int32 Shown = 0;
			for (const TPair<FString, colony::DefId>& Pair : Found)
			{
				if (++Shown > 6)
				{
					break;
				}
				if (ColonyHud::Button(FString::Printf(TEXT("Load %d %s"), LoadCount, *Pair.Key)))
				{
					Order(Bridge, "load", Id, 0.0f, 0.0f, LoadCount, Sim.defs().get(Pair.Value).defName());
					LoadSearch[0] = 0;
				}
			}
			if (Found.IsEmpty())
			{
				ColonyHud::TextColored(ColonyHud::TextFaint(), TEXT("There is none of that lying about"));
			}
		}
	}
	ImGui::End();
}

void UBoatSubsystem::PlaySounds(const USimSubsystem& Bridge)
{
	USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>();
	if (!Sounds)
	{
		return;
	}
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	TMap<uint32, uint8> PhaseNow;
	for (const colony::BoatView& Boat : Snapshot.waters.boats)
	{
		if (const colony::AircraftView* Craft = BoatsCraft(Snapshot, Boat.craft))
		{
			PhaseNow.Add(Boat.craft, Craft->phase);
			const uint8* Was = PhaseWas.Find(Boat.craft);
			const FVector At = Bridge.GetWorldOrigin() + FVector(Craft->x * 100.0, Craft->y * 100.0, Boat.surface * 100.0);
			if (Was && *Was != Craft->phase && Craft->phase == static_cast<uint8>(colony::AircraftPhase::Crashing))
			{
				Sounds->PlayCue(TEXT("Boat_Sink"), At);
			}
		}
	}
	for (const colony::AircraftView& Before : Bridge.GetPreviousSnapshot().aircraft)
	{
		// Stopped dead between two steps: it ran onto something.
		const colony::AircraftView* Now = PhaseNow.Contains(Before.id) ? BoatsCraft(Snapshot, Before.id) : nullptr;
		if (Now && FMath::Square(Before.vx) + FMath::Square(Before.vy) > 1.0f && FMath::Square(Now->vx) + FMath::Square(Now->vy) < 0.04f)
		{
			Sounds->PlayCue(TEXT("Boat_Aground"), Bridge.GetWorldOrigin() + FVector(Now->x * 100.0, Now->y * 100.0, Now->z * 100.0));
		}
	}
	PhaseWas = MoveTemp(PhaseNow);
	TMap<uint32, bool> BiteNow;
	const colony::ThingView* Me = Mine(Bridge);
	for (const colony::FishingLineView& Line : Snapshot.waters.lines)
	{
		const uint32 Key = static_cast<uint32>(entt::to_integral(Line.pawn));
		BiteNow.Add(Key, Line.bite);
		const bool* Was = BiteWas.Find(Key);
		const FVector At = Bridge.SimToWorld(Line.x, Line.y, 0);
		if (Me && Me->id == Line.pawn && Line.bite && !(Was && *Was))
		{
			Sounds->PlayCue(TEXT("Fish_Bite"), At);
		}
		else if (!Line.bite && Was && *Was && !(Me && Me->id == Line.pawn))
		{
			Sounds->PlayCue(TEXT("Fish_Land"), At);
		}
	}
	BiteWas = MoveTemp(BiteNow);
}

void UBoatSubsystem::MakeSpray(const USimSubsystem& Bridge, float Delta)
{
	if (GBoatsSpray.GetValueOnGameThread() == 0 || Delta <= 0.0f)
	{
		return;
	}
	const auto Next = [this]()
	{
		RandomState = RandomState * 1664525u + 1013904223u;
		return static_cast<float>(RandomState >> 8) / 16777216.0f;
	};
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	for (const colony::BoatView& Boat : Snapshot.waters.boats)
	{
		const colony::AircraftView* Craft = BoatsCraft(Snapshot, Boat.craft);
		const colony::AircraftSpec* Spec = Craft ? Bridge.GetSim()->aircraft().spec(Craft->def) : nullptr;
		if (!Spec)
		{
			continue;
		}
		const float Speed = FMath::Sqrt(Craft->vx * Craft->vx + Craft->vy * Craft->vy);
		const bool bSinks = Craft->phase == static_cast<uint8>(colony::AircraftPhase::Crashing);
		const float Rate = bSinks ? 26.0f : FMath::Max(0.0f, Speed - 1.6f) * Spec->beam * 6.0f;
		SprayDue += Rate * Delta;
		const FVector2D Ahead(FMath::Cos(Craft->yaw), FMath::Sin(Craft->yaw));
		const FVector2D Side(-Ahead.Y, Ahead.X);
		while (SprayDue >= 1.0f)
		{
			SprayDue -= 1.0f;
			if (Drops.Num() >= BoatsDropsMost)
			{
				continue;
			}
			FDrop& Drop = Drops.AddDefaulted_GetRef();
			const float Hand = Next() < 0.5f ? -1.0f : 1.0f;
			const float Along = bSinks ? (Next() - 0.5f) * Spec->length : Spec->length * (0.46f - 0.16f * Next());
			const float Across = bSinks ? (Next() - 0.5f) * Spec->beam : Hand * Spec->beam * (0.16f + 0.3f * Next());
			const FVector2D At = FVector2D(Craft->x, Craft->y) + Ahead * Along + Side * Across;
			Drop.Position = Bridge.GetWorldOrigin() + FVector(At.X * 100.0, At.Y * 100.0, (Boat.surface + 0.05) * 100.0);
			const FVector2D Out = Side * (Hand * (60.0f + 90.0f * Next()) * (bSinks ? 0.3f : Speed * 0.3f)) + Ahead * (Speed * 35.0f);
			Drop.Velocity = FVector(Out.X, Out.Y, (bSinks ? 60.0f : 45.0f * FMath::Min(Speed, 6.0f)) * (0.4f + 0.7f * Next()));
			Drop.Life = 0.45f + 0.6f * Next();
			Drop.SizeCm = (bSinks ? 16.0f : 7.0f) + 12.0f * Next();
		}
	}
}

void UBoatSubsystem::DrawSpray(float Delta)
{
	SprayDrawn = Drops.Num();
	if (Drops.IsEmpty() && (!SprayMesh || SprayMesh->GetInstanceCount() == 0))
	{
		return;
	}
	if (!Holder)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
		USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("BoatSprayRoot"));
		Holder->SetRootComponent(Root);
		Root->RegisterComponent();
		TArray<VisualMesh::FPart> Parts;
		VisualMesh::FPart& Ball = Parts.AddDefaulted_GetRef();
		Ball.Shape = VisualMesh::EShape::Sphere;
		Ball.Size = FVector3f(BoatsDropRadiusCm, BoatsDropRadiusCm, BoatsDropRadiusCm * 2.0f);
		Ball.At = FVector3f(0.0f, 0.0f, -BoatsDropRadiusCm);
		Ball.Color = FLinearColor(0.86f, 0.9f, 0.9f);
		SprayMesh = NewObject<UInstancedStaticMeshComponent>(Holder, TEXT("BoatSpray"));
		SprayMesh->SetStaticMesh(VisualMesh::MakeMesh(this, LoadObject<UMaterialInterface>(nullptr, BoatsSolidPath), Parts, VisualMesh::EPartSet::All, nullptr, false));
		if (UMaterialInterface* Mist = LoadObject<UMaterialInterface>(nullptr, BoatsSprayPath, nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			SprayMesh->SetMaterial(0, Mist);
		}
		SprayMesh->SetMobility(EComponentMobility::Movable);
		SprayMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		SprayMesh->SetCastShadow(false);
		SprayMesh->bReceivesDecals = false;
		SprayMesh->NumCustomDataFloats = 1;
		SprayMesh->SetupAttachment(Root);
		SprayMesh->RegisterComponent();
	}
	TArray<FTransform> At;
	TArray<float> Alpha;
	for (int32 I = Drops.Num() - 1; I >= 0; --I)
	{
		FDrop& Drop = Drops[I];
		Drop.Age += Delta;
		if (Drop.Age >= Drop.Life)
		{
			Drops.RemoveAtSwap(I);
			continue;
		}
		Drop.Velocity.Z -= 700.0 * Delta;
		Drop.Position += Drop.Velocity * Delta;
		const float T = Drop.Age / Drop.Life;
		At.Add(FTransform(FQuat::Identity, Drop.Position, FVector((Drop.SizeCm * (1.0f + 1.6f * T)) / BoatsDropRadiusCm)));
		Alpha.Add(0.55f * (1.0f - T));
	}
	SprayMesh->ClearInstances();
	if (!At.IsEmpty())
	{
		SprayMesh->AddInstances(At, false, true);
		for (int32 I = 0; I < Alpha.Num(); ++I)
		{
			SprayMesh->SetCustomDataValue(I, 0, Alpha[I], I == Alpha.Num() - 1);
		}
	}
}

void UBoatSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	bWantsInteract = false;
	USimSubsystem* Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!Bridge || !Bridge->GetSim() || !PC || Bridge->IsTitleBackdrop())
	{
		return;
	}
	if (Bridge->GetSimGeneration() != Generation)
	{
		Generation = Bridge->GetSimGeneration();
		Selected = 0;
		bSailPick = false;
		Drops.Reset();
		PhaseWas.Reset();
		BiteWas.Reset();
	}
	const float Delta = Bridge->GetSpeed() > 0 ? FMath::Min(DeltaTime, 0.1f) : 0.0f;
	MakeSpray(*Bridge, Delta);
	DrawSpray(Delta);
	if (Delta > 0.0f)
	{
		PlaySounds(*Bridge);
	}
	const UColonyHudSubsystem* Hud = GetWorld()->GetSubsystem<UColonyHudSubsystem>();
	if ((Hud && (Hud->IsMainMenuOpen() || Hud->IsGameMenuBusy())) || Rim3DKeys::AreGameKeysBlocked() || UFlyModeSubsystem::IsFlying(GetWorld()))
	{
		return;
	}
	UpdateKeys(*Bridge, *PC);
	DrawHelm(*Bridge);
	if (Selected != 0)
	{
		DrawPanel(*Bridge);
	}
	// While the game is paused one step carries the order out at once, as the other windows do; only now, for the panel draws from
	// the snapshot that a step replaces.
	if (bOrdered && Bridge->GetSpeed() == 0)
	{
		Bridge->StepOnce();
	}
	bOrdered = false;
}
