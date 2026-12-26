#include "OverseerSubsystem.h"

#include "FrameCost.h"
#include "GameClock.h"
#include "AnimalGizmos.h"
#include "BuildIntoBar.h"

#include "HudIcons.h"
#include "ItemIconTile.h"
#include "ItemTooltip.h"
#include "JobTitleText.h"
#include "KeyBindings.h"

#include "Camera/CameraComponent.h"
#include "Components/PrimitiveComponent.h"
#include "DrawDebugHelpers.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#include <imgui.h>

#include "ColonyHudStyle.h"
#include "ColonyHudSubsystem.h"
#include "DefensePanelSubsystem.h"
#include "HudLayout.h"

#include "BuildingSubsystem.h"
#include "FacilityPanel.h"
#include "FilmSubsystem.h"
#include "FlyModeSubsystem.h"
#include "LevelsSubsystem.h"
#include "OrdersSubsystem.h"
#include "OverseerPawn.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "PowersPanelSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"
#include "SimPicking.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Map.h"
#include "ColonySim/Farming.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Mineables.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Things.h"

#include <cmath>

DEFINE_LOG_CATEGORY_STATIC(LogOverseer, Log, All);

namespace
{
	TAutoConsoleVariable<int32> GOverseerSeeThrough(
		TEXT("Overseer.SeeThrough"), 1, TEXT("1 outlines people and buildings hidden behind trees, roofs and walls in the overseer view (SeeThroughArt)."), ECVF_Default);
	TAutoConsoleVariable<float> GOverseerBrighter(
		TEXT("Overseer.BrighterEV"), 0.8f, TEXT("Stops the overseer view is brighter than the third-person view (the ground under trees read as black)."), ECVF_Default);
	const TCHAR* const OverseerSeeThroughPath = TEXT("/Game/Rim3D/Generated/Overseer/M_SeeThrough.M_SeeThrough");

	/** Marks every primitive of an actor (and what hangs off it) for the see-through outline with a stencil value. */
	void OverseerMarkSeeThrough(AActor* Actor, int32 Stencil)
	{
		if (!Actor)
		{
			return;
		}
		TArray<UPrimitiveComponent*> Parts;
		Actor->GetComponents<UPrimitiveComponent>(Parts, true);
		for (UPrimitiveComponent* Part : Parts)
		{
			if (Part && Part->IsVisible() && !Part->ComponentHasTag(TEXT("NoSeeThrough")))
			{
				Part->SetRenderCustomDepth(true);
				Part->SetCustomDepthStencilValue(Stencil);
			}
		}
	}

	TAutoConsoleVariable<int32> GOverseerShowUi(
		TEXT("Overseer.UI"), 1, TEXT("1 shows the overseer's panels (speed, inspect, key hints), 0 hides them."), ECVF_Default);

	FAutoConsoleCommandWithWorld GOverseerEnterCommand(
		TEXT("Overseer.Enter"), TEXT("Switches to the overseer camera."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (UOverseerSubsystem* Overseer = World ? World->GetSubsystem<UOverseerSubsystem>() : nullptr)
			{
				Overseer->EnterOverseerMode();
			}
		}));

	void OverseerText(const FString& Text)
	{
		const FTCHARToUTF8 Utf8(*Text);
		ImGui::TextUnformatted(Utf8.Get(), Utf8.Get() + Utf8.Length());
	}

	void OverseerText(const std::string& Text)
	{
		ImGui::TextUnformatted(Text.c_str(), Text.c_str() + Text.size());
	}

	uint32 OverseerIdNumber(colony::Entity Id)
	{
		return static_cast<uint32>(entt::to_integral(Id));
	}

	const TCHAR* OverseerTerrainName(colony::Terrain Terrain)
	{
		switch (Terrain)
		{
			case colony::Terrain::Water: return TEXT("Water");
			case colony::Terrain::Sand: return TEXT("Sand");
			case colony::Terrain::Soil: return TEXT("Soil");
			case colony::Terrain::Rock: return TEXT("Rock");
			case colony::Terrain::RoughStone: return TEXT("Rough stone");
			case colony::Terrain::ShallowWater: return TEXT("Shallow water");
			case colony::Terrain::Marsh: return TEXT("Marsh");
			case colony::Terrain::Mud: return TEXT("Mud");
			case colony::Terrain::Air: return TEXT("Air");
			case colony::Terrain::UpperFloor: return TEXT("Upper floor");
		}
		return TEXT("?");
	}

	const TCHAR* OverseerCategoryName(colony::ThingCategory Category)
	{
		switch (Category)
		{
			case colony::ThingCategory::Pawn: return TEXT("Pawn");
			case colony::ThingCategory::Item: return TEXT("Item");
			case colony::ThingCategory::Building: return TEXT("Building");
		}
		return TEXT("Thing");
	}

	std::string OverseerLabel(const USimSubsystem& Bridge, const colony::ThingView& View)
	{
		// A colonist by name ("Theo 'Rusty' Ito"); anything else by its label, capitalised ("Human", "Wood log").
		if (const colony::Sim* Sim = Bridge.GetSim())
		{
			if (const colony::Colonist* Colonist = Sim->colonistOf(View.id))
			{
				std::string Name = Colonist->firstName;
				if (!Colonist->nickName.empty())
				{
					Name += " '" + Colonist->nickName + "'";
				}
				if (!Colonist->lastName.empty())
				{
					Name += " " + Colonist->lastName;
				}
				if (!Name.empty())
				{
					return Name + TCHAR_TO_UTF8(*JobTitleText::After(*Sim, View.id));
				}
			}
		}
		std::string Label = "thing";
		if (const colony::DefDatabase* Defs = Bridge.GetDefs().get())
		{
			Label = Defs->get(View.def).label();
			// A building made of something says what (sneed 2026-11-25): "wooden wall", "sandstone wall", as RimWorld's
			// stuffAdjective (blocks drop the " blocks").
			if (View.category == colony::ThingCategory::Building && View.stuff.valid())
			{
				const colony::Def& Stuff = Defs->get(View.stuff);
				std::string Adjective = Stuff.text("stuffProps.stuffAdjective", Stuff.label());
				const std::string Blocks = " blocks";
				if (Adjective.size() > Blocks.size() && Adjective.compare(Adjective.size() - Blocks.size(), Blocks.size(), Blocks) == 0)
				{
					Adjective.resize(Adjective.size() - Blocks.size());
				}
				if (!Adjective.empty())
				{
					Label = Adjective + " " + Label;
				}
			}
		}
		if (!Label.empty() && Label[0] >= 'a' && Label[0] <= 'z')
		{
			Label[0] = static_cast<char>(Label[0] - 'a' + 'A');
		}
		return Label;
	}
}

bool UOverseerSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UOverseerSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UOverseerSubsystem, STATGROUP_Tickables);
}

void UOverseerSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	// -Direct (the protagonist subsystem) takes the player controller itself.
	if (FParse::Param(FCommandLine::Get(), TEXT("Overseer")) && !FParse::Param(FCommandLine::Get(), TEXT("Direct")))
	{
		EnterOverseerMode();
	}
}

AOverseerPawn* UOverseerSubsystem::GetOverseerPawn() const
{
	return Pawn;
}

bool UOverseerSubsystem::IsOverseerActive() const
{
	return (bActive || bUiOverDirect) && IsValid(Pawn.Get()) && !UFlyModeSubsystem::IsFlying(GetWorld()) && !UFilmSubsystem::IsFilming(GetWorld());
}

bool UOverseerSubsystem::IsUiOverDirectView() const
{
	return bUiOverDirect && IsValid(Pawn);
}

bool UOverseerSubsystem::IsOverseerCamera() const
{
	return bActive && IsValid(Pawn.Get()) && !UFlyModeSubsystem::IsFlying(GetWorld()) && !UFilmSubsystem::IsFilming(GetWorld());
}

bool UOverseerSubsystem::MakeCameraPawn()
{
	UWorld* World = GetWorld();
	if (IsValid(Pawn.Get()))
	{
		return true;
	}
	if (!World)
	{
		return false;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Pawn = World->SpawnActor<AOverseerPawn>(AOverseerPawn::StaticClass(), FTransform::Identity, Params);
	if (!Pawn)
	{
		return false;
	}
	if (const USimSubsystem* Bridge = World->GetSubsystem<USimSubsystem>(); Bridge && Bridge->GetSim())
	{
		const colony::Map& Map = Bridge->GetSim()->map();
		Pawn->FocusOn(Bridge->SimToWorld(Map.width() * 0.5f, Map.height() * 0.5f, 0));
	}
	Pawn->SnapCamera();
	return true;
}

bool UOverseerSubsystem::SetUiOverDirectView(bool bOn)
{
	if (bOn && !MakeCameraPawn())
	{
		return false;
	}
	bUiOverDirect = bOn;
	UE_LOG(LogOverseer, Log, TEXT("Overseer panels over the walking view: %s"), bOn ? TEXT("on") : TEXT("off"));
	return true;
}

AOverseerPawn* UOverseerSubsystem::EnterOverseerMode()
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? UGameplayStatics::GetPlayerController(World, 0) : nullptr;
	if (!PC)
	{
		UE_LOG(LogOverseer, Warning, TEXT("No player controller to give the overseer camera to"));
		return nullptr;
	}
	if (!MakeCameraPawn())
	{
		return nullptr;
	}
	bUiOverDirect = false;
	bActive = true;
	PC->Possess(Pawn);
	PC->SetViewTarget(Pawn);
	PC->bShowMouseCursor = true;
	FInputModeGameAndUI InputMode;
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	InputMode.SetHideCursorDuringCapture(false);
	PC->SetInputMode(InputMode);
	UE_LOG(LogOverseer, Log, TEXT("Overseer camera active"));
	return Pawn;
}

void UOverseerSubsystem::Select(const FSimPick& Pick)
{
	Selection = Pick;
	Extra.Reset();
	ClearZonePick();
}

// A picked zone (its settings panel, UOrdersSubsystem) goes when anything else is selected.
void UOverseerSubsystem::ClearZonePick()
{
	if (UOrdersSubsystem* Orders = GetWorld() ? GetWorld()->GetSubsystem<UOrdersSubsystem>() : nullptr)
	{
		Orders->ClearZoneSelection();
	}
}

void UOverseerSubsystem::SelectThings(const TArray<colony::Entity>& Things)
{
	ClearZonePick();
	Extra.Reset();
	Selection = FSimPick();
	for (const colony::Entity Thing : Things)
	{
		if (Thing == colony::kNoEntity || IsThingSelected(Thing))
		{
			continue;
		}
		if (!Selection.IsValid())
		{
			Selection.Kind = ESimPickKind::Thing;
			Selection.Thing = Thing;
		}
		else
		{
			Extra.Add(Thing);
		}
	}
}

void UOverseerSubsystem::ToggleThingSelected(colony::Entity Thing)
{
	TArray<colony::Entity> Things;
	GetSelectedThings(Things);
	if (Things.Contains(Thing))
	{
		Things.Remove(Thing);
	}
	else
	{
		Things.Add(Thing);
	}
	SelectThings(Things);
}

void UOverseerSubsystem::GetSelectedThings(TArray<colony::Entity>& Out) const
{
	Out.Reset();
	if (Selection.Kind == ESimPickKind::Thing)
	{
		Out.Add(Selection.Thing);
		Out.Append(Extra);
	}
}

bool UOverseerSubsystem::IsThingSelected(colony::Entity Thing) const
{
	return Selection.Kind == ESimPickKind::Thing && (Selection.Thing == Thing || Extra.Contains(Thing));
}

void UOverseerSubsystem::ClearSelection()
{
	Selection = FSimPick();
	Extra.Reset();
	ClearZonePick();
}

void UOverseerSubsystem::FocusOnSelection()
{
	const USimSubsystem* Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
	if (!Bridge || !IsValid(Pawn.Get()))
	{
		return;
	}
	FVector Location;
	if (Selection.Kind == ESimPickKind::Thing && Bridge->GetBlendedLocation(Selection.Thing, Location))
	{
		Pawn->FocusOn(Location);
	}
	else if (Selection.Kind == ESimPickKind::Cell)
	{
		Pawn->FocusOn(Bridge->SimToWorld(Selection.Cell.x + 0.5f, Selection.Cell.y + 0.5f, Selection.Cell.level));
	}
}

bool UOverseerSubsystem::FocusOnColonists(bool bSelect)
{
	const USimSubsystem* Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
	if (!Bridge || !Bridge->GetSim() || !IsValid(Pawn.Get()))
	{
		return false;
	}
	const colony::Sim& Sim = *Bridge->GetSim();
	colony::Entity Found = colony::kNoEntity;
	for (const colony::ThingView& View : Bridge->GetCurrentSnapshot().things)
	{
		const colony::Colonist* Colonist = View.category == colony::ThingCategory::Pawn && !View.dead ? Sim.colonistOf(View.id) : nullptr;
		if (!Colonist || View.faction != 1)
		{
			continue;
		}
		if (Found == colony::kNoEntity || Colonist->protagonist)
		{
			Found = View.id;
		}
		if (Colonist->protagonist)
		{
			break;
		}
	}
	FVector Location;
	if (Found == colony::kNoEntity || !Bridge->GetBlendedLocation(Found, Location))
	{
		return false;
	}
	Pawn->FocusOn(Location);
	Pawn->SnapCamera();
	if (bSelect)
	{
		FSimPick Pick;
		Pick.Kind = ESimPickKind::Thing;
		Pick.Thing = Found;
		Select(Pick);
	}
	UE_LOG(LogOverseer, Log, TEXT("Camera on the colonists: #%u"), OverseerIdNumber(Found));
	return true;
}

void UOverseerSubsystem::FindThingsInBox(const FVector2D& A, const FVector2D& B, TArray<colony::Entity>& Out) const
{
	Out.Reset();
	const USimSubsystem* Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
	const APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0);
	if (!Bridge || !Bridge->GetSim() || !PC)
	{
		return;
	}
	const colony::Sim& Sim = *Bridge->GetSim();
	const FVector2D Min(FMath::Min(A.X, B.X), FMath::Min(A.Y, B.Y));
	const FVector2D Max(FMath::Max(A.X, B.X), FMath::Max(A.Y, B.Y));
	const int32 TopLevel = ULevelsSubsystem::TopShownLevel(GetWorld());
	// Sorted by how near the box's start they are on screen, so the main selection is the one the drag began on.
	struct FBoxHit
	{
		colony::Entity Id;
		int32 Group;  // 0 your colonists, 1 other people, 2 animals, 3 anything else
		colony::DefId Def;
		double Distance;
	};
	TArray<FBoxHit> Hits;
	for (const colony::ThingView& View : Bridge->GetCurrentSnapshot().things)
	{
		if (!ULevelsSubsystem::IsLevelUnderCut(View.level, TopLevel))
		{
			continue;
		}
		FVector Location;
		if (!Bridge->GetBlendedLocation(View.id, Location))
		{
			continue;
		}
		if (View.category == colony::ThingCategory::Pawn)
		{
			Location.Z += 80.0;  // the body's middle, not its feet
		}
		FVector2D Screen;
		if (!PC->ProjectWorldLocationToScreen(Location, Screen, true) || Screen.X < Min.X || Screen.X > Max.X || Screen.Y < Min.Y || Screen.Y > Max.Y)
		{
			continue;
		}
		int32 Group = 3;
		if (View.category == colony::ThingCategory::Pawn)
		{
			const bool bPerson = Sim.looksOf(View.id) != nullptr || Sim.colonistOf(View.id) != nullptr;
			Group = bPerson ? (Sim.colonistOf(View.id) && View.faction == 1 && !View.dead ? 0 : 1)
				: PowersPanel::IsColonyMachine(Sim, View.id) ? 0 : 2;  // your machines come along with your colonists
			if (View.dead)
			{
				Group = 3;  // bodies are things
			}
		}
		Hits.Add({View.id, Group, View.def, FVector2D::DistSquared(Screen, A)});
	}
	if (Hits.IsEmpty())
	{
		return;
	}
	Hits.Sort([](const FBoxHit& L, const FBoxHit& R) { return L.Distance < R.Distance; });
	int32 Best = 3;
	for (const FBoxHit& Hit : Hits)
	{
		Best = FMath::Min(Best, Hit.Group);
	}
	// People: your colonists if any are in the box, with anyone else of yours (prisoners and guests stay out unless no
	// colonist is in it). Animals: every animal. Else the kind of thing nearest the start (all the logs, all the walls).
	const colony::DefId Kind = Hits[0].Def;
	for (const FBoxHit& Hit : Hits)
	{
		if (Best <= 2 ? Hit.Group == Best : Hit.Def == Kind)
		{
			Out.Add(Hit.Id);
		}
	}
}

namespace
{
	/** A tool of the Build menu is in hand (or its drag under way): the left button is the tool's, never a select click. */
	bool OverseerToolInHand(const UWorld* World)
	{
		const UOrdersSubsystem* Orders = World ? World->GetSubsystem<UOrdersSubsystem>() : nullptr;
		return Orders && (Orders->GetTool() != EOrderTool::None || Orders->IsDragging());
	}
}

void UOverseerSubsystem::BeginSelectPress(const FVector2D& Screen)
{
	if (OverseerToolInHand(GetWorld()))
	{
		// sneed 2026-12-05: dragging a zone or a building must not change what is selected (pawns included).
		bBoxPressed = false;
		bBoxActive = false;
		return;
	}
	bBoxPressed = true;
	bBoxActive = false;
	BoxStart = BoxEnd = Screen;
}

void UOverseerSubsystem::UpdateSelectPress(const FVector2D& Screen)
{
	if (!bBoxPressed)
	{
		return;
	}
	BoxEnd = Screen;
	if (!bBoxActive && FVector2D::Distance(BoxStart, BoxEnd) > 10.0)
	{
		bBoxActive = true;
	}
}

bool UOverseerSubsystem::EndSelectPress(const FVector2D& Screen, bool bAdd)
{
	if (!bBoxPressed)
	{
		return false;
	}
	UpdateSelectPress(Screen);
	bBoxPressed = false;
	if (OverseerToolInHand(GetWorld()))
	{
		bBoxActive = false;
		return true;  // the tool's click: the selection stays as it was
	}
	if (bBoxActive)
	{
		bBoxActive = false;
		TArray<colony::Entity> Found;
		FindThingsInBox(BoxStart, BoxEnd, Found);
		UE_LOG(LogOverseer, Log, TEXT("Drag box (%.0f, %.0f) to (%.0f, %.0f): %d selected"), BoxStart.X, BoxStart.Y, BoxEnd.X, BoxEnd.Y, Found.Num());
		if (bAdd)
		{
			TArray<colony::Entity> Things;
			GetSelectedThings(Things);
			for (const colony::Entity Thing : Found)
			{
				Things.AddUnique(Thing);
			}
			SelectThings(Things);
		}
		else if (!Found.IsEmpty())
		{
			SelectThings(Found);
		}
		else
		{
			ClearSelection();
		}
		return true;
	}
	if (bAdd)
	{
		// Shift click adds a thing to the selection or takes it off; on bare ground it picks the zone there.
		const FSimPick Pick = IsValid(Pawn.Get()) ? Pawn->PickAtScreenPosition(Screen) : FSimPick();
		const USimSubsystem* Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
		const colony::ThingView* Picked = Bridge && Pick.Kind == ESimPickKind::Thing ? Bridge->GetCurrentSnapshot().find(Pick.Thing) : nullptr;
		if (!Picked)
		{
			if (UOrdersSubsystem* Orders = GetWorld()->GetSubsystem<UOrdersSubsystem>(); Orders && Orders->SelectZoneAt(Screen))
			{
				Selection = FSimPick();
				Extra.Reset();
				return true;
			}
		}
		if (Pick.Kind == ESimPickKind::Thing && (Selection.Kind == ESimPickKind::Thing || !Selection.IsValid()))
		{
			ToggleThingSelected(Pick.Thing);
		}
		else
		{
			Select(Pick);
		}
		return true;
	}
	// A double click on a thing: every thing of its kind on screen (sneed 2026-12-05). The second click doesn't go round
	// what is at the spot.
	const double NowSeconds = GameClock::Seconds();
	// Presses in the same frame (scripted clicks going round a spot) are no double click: a real one spans frames.
	const bool bDouble = LastPressSeconds >= 0.0 && NowSeconds - LastPressSeconds < 0.4 && GFrameCounter > LastPressFrame &&
		FVector2D::Distance(Screen, LastPressScreen) < 10.0 && Selection.Kind == ESimPickKind::Thing;
	LastPressSeconds = bDouble ? -1.0 : NowSeconds;
	LastPressFrame = GFrameCounter;
	LastPressScreen = Screen;
	if (bDouble && SelectSameKindOnScreen(Selection.Thing))
	{
		return true;
	}
	if (!SelectCycleAt(Screen))
	{
		Select(FSimPick());
	}
	return true;
}

bool UOverseerSubsystem::SelectSameKindOnScreen(colony::Entity Thing)
{
	// RimWorld's double click: everything of the clicked thing's kind in view. A plan or frame picks the plans of that
	// building (blueprints included), a built one the built ones; people and animals only those of the same side; bodies
	// only bodies.
	const USimSubsystem* Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
	const APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0);
	const colony::ThingView* Clicked = Bridge ? Bridge->GetCurrentSnapshot().find(Thing) : nullptr;
	if (!Clicked || !PC)
	{
		return false;
	}
	int32 SizeX = 0;
	int32 SizeY = 0;
	PC->GetViewportSize(SizeX, SizeY);
	const int32 TopLevel = ULevelsSubsystem::TopShownLevel(GetWorld());
	const auto IsPlan = [](const colony::ThingView& View)
	{
		return View.category == colony::ThingCategory::Building && View.stage != colony::ConstructionStage::Built;
	};
	TArray<colony::Entity> Found;
	Found.Add(Thing);
	for (const colony::ThingView& View : Bridge->GetCurrentSnapshot().things)
	{
		if (View.id == Thing || View.def != Clicked->def || !ULevelsSubsystem::IsLevelUnderCut(View.level, TopLevel) || IsPlan(View) != IsPlan(*Clicked) || View.dead != Clicked->dead ||
			(View.category == colony::ThingCategory::Pawn && View.faction != Clicked->faction))
		{
			continue;
		}
		FVector Location;
		if (!Bridge->GetBlendedLocation(View.id, Location))
		{
			continue;
		}
		FVector2D Screen;
		if (PC->ProjectWorldLocationToScreen(Location, Screen, true) && Screen.X >= 0.0 && Screen.Y >= 0.0 && Screen.X <= SizeX && Screen.Y <= SizeY)
		{
			Found.Add(View.id);
		}
	}
	SelectThings(Found);
	UE_LOG(LogOverseer, Log, TEXT("Double click: %d of that kind selected"), Found.Num());
	return true;
}

bool UOverseerSubsystem::SelectCycleAt(const FVector2D& Screen)
{
	UWorld* World = GetWorld();
	const USimSubsystem* Bridge = World ? World->GetSubsystem<USimSubsystem>() : nullptr;
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	FVector Origin;
	FVector Direction;
	if (!Bridge || !Bridge->GetSim() || !PC || !PC->DeprojectScreenPositionToWorld(static_cast<float>(Screen.X), static_cast<float>(Screen.Y), Origin, Direction))
	{
		return false;
	}
	TArray<colony::Entity> Hits;
	FSimPick Ground;
	SimPicking::PickAllFromRay(*Bridge, Origin, Direction, Hits, Ground);

	// What is at the spot, in the order clicks go round it (sneed 2026-12-04): people and animals, then other things (items,
	// buildings, plants), then the zone, then plans and frames, then the tile itself.
	struct FCandidate
	{
		int32 Kind = 0;  // 0 thing, 1 zone, 2 tile
		colony::Entity Thing = colony::kNoEntity;
		EZoneKind Zone = EZoneKind::None;
		uint32 ZoneId = 0;
	};
	TArray<FCandidate> Pawns;
	TArray<FCandidate> Things;
	TArray<FCandidate> Plans;
	const colony::Snapshot& Snapshot = Bridge->GetCurrentSnapshot();
	for (const colony::Entity Id : Hits)
	{
		const colony::ThingView* View = Snapshot.find(Id);
		if (!View)
		{
			continue;
		}
		FCandidate Candidate;
		Candidate.Thing = Id;
		if (View->category == colony::ThingCategory::Pawn && !View->dead)
		{
			Pawns.Add(Candidate);
		}
		else if (View->category == colony::ThingCategory::Building && View->stage != colony::ConstructionStage::Built)
		{
			Plans.Add(Candidate);
		}
		else
		{
			Things.Add(Candidate);
		}
	}
	TArray<FCandidate> Order;
	Order.Append(Pawns);
	Order.Append(Things);
	UOrdersSubsystem* Orders = World->GetSubsystem<UOrdersSubsystem>();
	if (Ground.Kind == ESimPickKind::Cell && Orders)
	{
		FCandidate Zone;
		Zone.Kind = 1;
		if (Orders->ZoneAtCell(Ground.Cell, Zone.Zone, Zone.ZoneId))
		{
			Order.Add(Zone);
		}
	}
	Order.Append(Plans);
	if (Ground.Kind == ESimPickKind::Cell)
	{
		FCandidate Tile;
		Tile.Kind = 2;
		Order.Add(Tile);
	}
	if (Order.IsEmpty())
	{
		return false;
	}

	// The same spot clicked again while the last pick there is still what is selected: the next one round.
	const auto IsSelected = [&](const FCandidate& Candidate) -> bool
	{
		switch (Candidate.Kind)
		{
			case 0: return Selection.Kind == ESimPickKind::Thing && Selection.Thing == Candidate.Thing && Extra.IsEmpty();
			case 1: return Orders && Orders->GetSelectedZoneKind() == Candidate.Zone && Orders->GetSelectedZoneId() == Candidate.ZoneId;
			default: return Selection.Kind == ESimPickKind::Cell && Selection.Cell == Ground.Cell;
		}
	};
	int32 Index = 0;
	const bool bSameSpot = bHaveLastClick && Ground.Kind == ESimPickKind::Cell && LastClickCell == Ground.Cell;
	if (bSameSpot)
	{
		for (int32 At = 0; At < Order.Num(); ++At)
		{
			if (IsSelected(Order[At]))
			{
				Index = (At + 1) % Order.Num();
				break;
			}
		}
	}
	bHaveLastClick = Ground.Kind == ESimPickKind::Cell;
	LastClickCell = Ground.Cell;

	const FCandidate& Pick = Order[Index];
	if (Pick.Kind == 1)
	{
		Selection = FSimPick();
		Extra.Reset();
		Orders->SelectZone(Pick.Zone, Pick.ZoneId);
		UE_LOG(LogOverseer, Log, TEXT("Click cycle %d/%d: zone kind %d, zone %u"), Index + 1, Order.Num(), static_cast<int32>(Pick.Zone), Pick.ZoneId);
		return true;
	}
	FSimPick Chosen;
	if (Pick.Kind == 0)
	{
		Chosen.Kind = ESimPickKind::Thing;
		Chosen.Thing = Pick.Thing;
		Chosen.Location = Ground.Location;
	}
	else
	{
		Chosen = Ground;
	}
	Select(Chosen);
	UE_LOG(LogOverseer, Log, TEXT("Click cycle %d/%d: %s"), Index + 1, Order.Num(), Pick.Kind == 0 ? TEXT("thing") : TEXT("tile"));
	return true;
}

void UOverseerSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("overseer");
	Super::Tick(DeltaTime);
	USimSubsystem* Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
	if (!Bridge || !Bridge->GetSim() || !IsOverseerActive())
	{
		return;
	}

	// A selected thing that left the map (picked up, destroyed) is no longer selected.
	Extra.RemoveAll([Bridge](colony::Entity Thing) { return !Bridge->GetCurrentSnapshot().find(Thing); });
	if (Selection.Kind == ESimPickKind::Thing && !Bridge->GetCurrentSnapshot().find(Selection.Thing))
	{
		// The main one went: the next selected thing takes its place.
		TArray<colony::Entity> Rest = Extra;
		SelectThings(Rest);
	}
	UpdateSeeThrough(*Bridge);
	DrawSelectionHighlight(*Bridge);
	DrawResourceMarks(*Bridge);
	DrawItemLabels(*Bridge);
	DrawDeconstructDamage(*Bridge, DeltaTime);
	if (GOverseerShowUi.GetValueOnGameThread() != 0)
	{
		DrawPanels(*Bridge);
	}
}

void UOverseerSubsystem::ScanResourceMarks(const USimSubsystem& Bridge)
{
	ResourceMarks.Reset();
	const colony::Sim* Sim = Bridge.GetSim();
	if (!Sim || !Bridge.GetDefs())
	{
		return;
	}
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	const colony::DefDatabase& Defs = *Bridge.GetDefs();
	const colony::Map& Map = Sim->map();
	// Stockpile cells: what lies there is already stored, not to grab.
	TSet<uint64> Stored;
	const auto CellKey = [](int32 X, int32 Y, int32 Level) { return (static_cast<uint64>(Level) << 48) | (static_cast<uint64>(static_cast<uint32>(Y)) << 24) | static_cast<uint32>(X); };
	for (const colony::CellPos& C : Snapshot.zoneCells)
	{
		Stored.Add(CellKey(C.x, C.y, C.level));
	}
	for (const colony::ThingView& View : Snapshot.things)
	{
		if (!View.def.valid() || View.def.value >= Defs.size())
		{
			continue;
		}
		const colony::Def& Def = Defs.get(View.def);
		if (View.category == colony::ThingCategory::Building)
		{
			if (Def.flag("building.geyser"))
			{
				const FVector At = Bridge.SimToWorld(View.x, View.y, View.level);
				ResourceMarks.Add({At + FVector(0.0, 0.0, 20.0), 100.0f, 100.0f, 0});
			}
			continue;
		}
		if (View.category != colony::ThingCategory::Item)
		{
			continue;
		}
		const int32 CX = FMath::FloorToInt(View.x);
		const int32 CY = FMath::FloorToInt(View.y);
		if (Stored.Contains(CellKey(CX, CY, View.level)))
		{
			continue;
		}
		// Only useful things: no stone chunks, slag or bodies.
		const FString Name = UTF8_TO_TCHAR(Def.defName().c_str());
		if (Name.StartsWith(TEXT("Chunk")) || Name.Contains(TEXT("Corpse")) || Name.Contains(TEXT("Filth")) || Def.text("category") != "Item")
		{
			continue;
		}
		const bool bGear = Def.has("apparel") || Def.has("verbs") || Def.has("weaponSlot") || Def.has("tools") || Def.has("art") ||
			Def.has("comps.quality") || Def.flag("quality");
		const FVector At = Bridge.SimToWorld(View.x, View.y, View.level);
		ResourceMarks.Add({At + FVector(0.0, 0.0, 8.0), 42.0f, 42.0f, static_cast<uint8>(bGear ? 2 : 1)});
	}
	// Ore you can see: an ore cell with open ground beside it (not one deep inside the rock).
	const colony::Mineables& Rock = Sim->mineables();
	for (int32 Level = 0; Level < 2; ++Level)
	{
		for (int32 Y = 0; Y < Map.height(); ++Y)
		{
			for (int32 X = 0; X < Map.width(); ++X)
			{
				const colony::CellPos C{X, Y, Level};
				if (!Rock.has(C) || !Rock.isOre(Rock.defAt(C)))
				{
					continue;
				}
				bool bSeen = false;
				for (const colony::CellPos N : {colony::CellPos{X + 1, Y, Level}, colony::CellPos{X - 1, Y, Level}, colony::CellPos{X, Y + 1, Level}, colony::CellPos{X, Y - 1, Level}})
				{
					bSeen = bSeen || (Map.inBounds(N) && !Rock.has(N));
				}
				if (bSeen)
				{
					const FVector At = Bridge.SimToWorld(X + 0.5f, Y + 0.5f, Level);
					ResourceMarks.Add({At + FVector(0.0, 0.0, 120.0), 50.0f, 50.0f, 0});
				}
			}
		}
	}
}

void UOverseerSubsystem::DrawResourceMarks(const USimSubsystem& Bridge)
{
	RIM_FRAME_PART("overseer resource marks");
	if (!bShowResources || !IsOverseerCamera())
	{
		return;
	}
	APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0);
	if (!PC)
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	if (Now >= NextResourceScan)
	{
		NextResourceScan = Now + 1.0;
		ScanResourceMarks(Bridge);
	}
	// On the background, under the panels, over the world: they show through trees and roofs.
	ImDrawList* Draw = ImGui::GetBackgroundDrawList();
	static const ImU32 Lines[3] = {IM_COL32(90, 170, 255, 235), IM_COL32(255, 70, 60, 235), IM_COL32(255, 210, 60, 235)};
	static const ImU32 Fills[3] = {IM_COL32(90, 170, 255, 40), IM_COL32(255, 70, 60, 40), IM_COL32(255, 210, 60, 40)};
	const ImVec2 Display = ImGui::GetIO().DisplaySize;
	for (const FResourceMark& Mark : ResourceMarks)
	{
		const FVector Corners[4] = {Mark.Centre + FVector(-Mark.HalfX, -Mark.HalfY, 0.0), Mark.Centre + FVector(Mark.HalfX, -Mark.HalfY, 0.0),
			Mark.Centre + FVector(Mark.HalfX, Mark.HalfY, 0.0), Mark.Centre + FVector(-Mark.HalfX, Mark.HalfY, 0.0)};
		ImVec2 Points[4];
		bool bAll = true;
		bool bOnScreen = false;
		for (int32 I = 0; I < 4 && bAll; ++I)
		{
			FVector2D Screen;
			bAll = PC->ProjectWorldLocationToScreen(Corners[I], Screen, true);
			Points[I] = ImVec2(static_cast<float>(Screen.X), static_cast<float>(Screen.Y));
			bOnScreen = bOnScreen || (Screen.X >= 0.0 && Screen.Y >= 0.0 && Screen.X <= Display.x && Screen.Y <= Display.y);
		}
		if (!bAll || !bOnScreen)
		{
			continue;
		}
		const uint8 Kind = FMath::Min<uint8>(Mark.Kind, 2);
		Draw->AddConvexPolyFilled(Points, 4, Fills[Kind]);
		Draw->AddPolyline(Points, 4, Lines[Kind], 2.0f, ImDrawFlags_Closed);
	}
}

void UOverseerSubsystem::UpdateSeeThrough(const USimSubsystem& Bridge)
{
	RIM_FRAME_PART("overseer see-through");
	// The material goes on the overseer camera only, so the third-person view never shows it.
	if (!bSeeThroughLoaded)
	{
		bSeeThroughLoaded = true;
		SeeThroughMaterial = LoadObject<UMaterialInterface>(nullptr, OverseerSeeThroughPath);
		if (!SeeThroughMaterial)
		{
			UE_LOG(LogOverseer, Display, TEXT("No %s (art step see-through-art): no outlines through trees"), OverseerSeeThroughPath);
		}
	}
	UCameraComponent* Camera = Pawn ? Pawn->GetCamera() : nullptr;
	if (!Camera)
	{
		return;
	}
	// A touch brighter than the third-person view: from above, the ground under the canopy read as black (sneed 2026-11-25).
	Camera->PostProcessSettings.bOverride_AutoExposureBias = true;
	Camera->PostProcessSettings.AutoExposureBias = GOverseerBrighter.GetValueOnGameThread();
	if (!SeeThroughMaterial)
	{
		return;
	}
	const bool bWanted = GOverseerSeeThrough.GetValueOnGameThread() != 0;
	if (bWanted != bSeeThroughOnCamera)
	{
		TArray<FWeightedBlendable>& Blendables = Camera->PostProcessSettings.WeightedBlendables.Array;
		Blendables.RemoveAll([this](const FWeightedBlendable& Blend) { return Blend.Object.Get() == SeeThroughMaterial.Get(); });
		if (bWanted)
		{
			Blendables.Add(FWeightedBlendable(1.0f, SeeThroughMaterial.Get()));
		}
		bSeeThroughOnCamera = bWanted;
	}
	if (!bWanted)
	{
		return;
	}
	// New pawns, clothes and buildings come and go: mark them all again twice a second (a mark that is already set costs
	// nothing). Stencils: 1 the colony's own, 2 someone fighting, 3 other people and animals, 4 buildings.
	const double Now = FPlatformTime::Seconds();
	if (Now < NextSeeThroughMark)
	{
		return;
	}
	NextSeeThroughMark = Now + 0.5;
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	if (const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>())
	{
		for (const TPair<uint32, TObjectPtr<ASimPawnActor>>& Entry : Pawns->GetPawns())
		{
			ASimPawnActor* Actor = Entry.Value.Get();
			if (!IsValid(Actor))
			{
				continue;
			}
			const colony::ThingView* View = Snapshot.find(Actor->GetThing());
			int32 Stencil = 3;
			if (View && View->faction == 1)
			{
				Stencil = 1;
			}
			else if (View && (View->fighting || View->fightTarget != colony::kNoEntity))
			{
				Stencil = 2;
			}
			if (View && View->dead)
			{
				continue;
			}
			OverseerMarkSeeThrough(Actor, Stencil);
			TArray<AActor*> Attached;
			Actor->GetAttachedActors(Attached, true, true);
			for (AActor* Child : Attached)
			{
				OverseerMarkSeeThrough(Child, Stencil);
			}
		}
	}
	if (const UBuildingSubsystem* Buildings = GetWorld()->GetSubsystem<UBuildingSubsystem>())
	{
		OverseerMarkSeeThrough(Buildings->GetDrawActor(), 4);
	}
}

void UOverseerSubsystem::DrawSelectionHighlight(const USimSubsystem& Bridge) const
{
	UWorld* World = GetWorld();
	if (Selection.Kind == ESimPickKind::Thing)
	{
		// A flat ring on the ground round each selected thing (sneed 2026-11-24: "a unit circle, no 3 dimensions"), sized to
		// what it is: a person's ring is about a metre across, a building's covers its footprint.
		const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
		TArray<colony::Entity> Things;
		GetSelectedThings(Things);
		const FColor Ring(170, 240, 205);
		for (const colony::Entity Thing : Things)
		{
			const colony::ThingView* View = Snapshot.find(Thing);
			FBox Box;
			if (!View || !SimPicking::ThingBox(Bridge, *View, Box))
			{
				continue;
			}
			FVector Feet;
			if (!Bridge.GetBlendedLocation(View->id, Feet))
			{
				Feet = FVector(Box.GetCenter().X, Box.GetCenter().Y, Box.Min.Z);
			}
			const FVector Extent = Box.GetExtent();
			float Radius = static_cast<float>(FMath::Max(Extent.X, Extent.Y));
			Radius = View->category == colony::ThingCategory::Pawn ? FMath::Clamp(Radius * 0.85f, 45.0f, 260.0f) : FMath::Max(Radius * 0.95f, 35.0f);
			const FVector Centre(Box.GetCenter().X, Box.GetCenter().Y, Feet.Z + 6.0);
			// Half as thick as before (sneed 2026-12-05), and red on a building marked to be taken down: the deconstruct mark
			// shows only on the selection ring, not as a ring of its own.
			const bool bTakeDown = View->category == colony::ThingCategory::Building && View->markedForDeconstruct;
			DrawDebugCircle(World, Centre, Radius, 48, bTakeDown ? FColor(235, 60, 50) : Ring, false, -1.0f, SDPG_World, FMath::Max(1.25f, Radius * 0.0225f),
				FVector(1.0, 0.0, 0.0), FVector(0.0, 1.0, 0.0), false);
			// A bench's work spot (sneed 2026-12-07): where its worker stands.
			if (View->category == colony::ThingCategory::Building && Bridge.GetSim())
			{
				colony::CellPos Spot;
				const colony::Footprint* Print = Bridge.GetSim()->things().registry().try_get<colony::Footprint>(View->id);
				if (Print && Bridge.GetSim()->construction().workSpotOf(View->id, Spot))
				{
					if (const UOrdersSubsystem* Orders = World->GetSubsystem<UOrdersSubsystem>())
					{
						Orders->DrawWorkSpot(Spot, Print->rect(), FColor(250, 220, 90));
					}
				}
			}
			// A moving pawn's route ahead, from its feet along the waypoints, flat on the ground.
			// Not on the build screen over the walking view (B), where it was a stray line from the player's feet.
			if (!bUiOverDirect && View->category == colony::ThingCategory::Pawn && View->waypointCount > 0 && View->faction == 1)
			{
				FVector From = Feet + FVector(0.0, 0.0, 8.0);
				for (uint32 Index = 0; Index < View->waypointCount; ++Index)
				{
					const colony::PathPointView& Point = Snapshot.waypoints[View->firstWaypoint + Index];
					const FVector To = Bridge.SimToWorld(Point.x, Point.y, View->level) + FVector(0.0, 0.0, 8.0);
					DrawDebugLine(World, From, To, FColor(120, 220, 255, 200), false, -1.0f, SDPG_World, 2.0f);
					From = To;
				}
			}
		}
	}
	else if (Selection.Kind == ESimPickKind::Cell)
	{
		// The cell's outline lying on the ground surface.
		const colony::CellPos Cell = Selection.Cell;
		const FVector Lift(0.0, 0.0, 6.0);
		const FVector Corner[4] = {
			Bridge.SimToWorld(Cell.x, Cell.y, Cell.level) + Lift,
			Bridge.SimToWorld(Cell.x + 1.0f, Cell.y, Cell.level) + Lift,
			Bridge.SimToWorld(Cell.x + 1.0f, Cell.y + 1.0f, Cell.level) + Lift,
			Bridge.SimToWorld(Cell.x, Cell.y + 1.0f, Cell.level) + Lift,
		};
		for (int32 Index = 0; Index < 4; ++Index)
		{
			DrawDebugLine(World, Corner[Index], Corner[(Index + 1) % 4], FColor::Yellow, false, -1.0f, SDPG_Foreground, 5.0f);
		}
	}
}

void UOverseerSubsystem::DrawPanels(USimSubsystem& Bridge)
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
	const colony::Sim& Sim = *Bridge.GetSim();
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();

	// Readable from 1080p to 4K.
	const float Scale = FMath::Clamp(Viewport->Size.y / 1080.0f, 1.0f, 2.0f);
	ColonyHud::ApplyFrameStyle(Scale);
	const float Margin = 12.0f * Scale;
	if (bBoxActive)
	{
		// The drag box: a faint jade fill with a bright edge, over the world and under the boxes.
		ImDrawList* Draw = ImGui::GetBackgroundDrawList();
		const ImVec2 A(Viewport->Pos.x + static_cast<float>(FMath::Min(BoxStart.X, BoxEnd.X)), Viewport->Pos.y + static_cast<float>(FMath::Min(BoxStart.Y, BoxEnd.Y)));
		const ImVec2 B(Viewport->Pos.x + static_cast<float>(FMath::Max(BoxStart.X, BoxEnd.X)), Viewport->Pos.y + static_cast<float>(FMath::Max(BoxStart.Y, BoxEnd.Y)));
		Draw->AddRectFilled(A, B, ImGui::GetColorU32(ImVec4(0.37f, 0.83f, 0.66f, 0.10f)));
		Draw->AddRect(A, B, ImGui::GetColorU32(ImVec4(0.55f, 0.95f, 0.78f, 0.85f)), 0.0f, 1.5f * Scale, 0);
	}
	const ImGuiWindowFlags PanelFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;

	// The speed buttons, the date and the level looked at are on the bottom bar now (UColonyHudSubsystem).

	UColonyHudSubsystem* TabsHud = GetWorld()->GetSubsystem<UColonyHudSubsystem>();
	UOrdersSubsystem* KeyOrders = GetWorld()->GetSubsystem<UOrdersSubsystem>();

	// Overseer keys (sneed 2026-12-07): B opens or closes the Build tab, Y switches plans between the blue ghosts and white
	// outlines, T puts another of the selected building in hand (Build copy). Not while typing or in the game menu.
	if (const APlayerController* KeyPC = GetWorld()->GetFirstPlayerController();
		KeyPC && !ImGui::GetIO().WantTextInput && !(TabsHud && (TabsHud->IsGameMenuBusy() || TabsHud->IsMainMenuOpen())))
	{
		// Not while the bar is up over the walking view: there B belongs to UHandsOnSubsystem::ToggleBuilding (the build screen,
		// or the gun range's spawn menu), and toggling the tab here too shut it again the same frame (sneed 2026-12-08: B in
		// the gun range only hid the interface).
		if (!bUiOverDirect && Rim3DKeys::WasPressed(KeyPC, ERim3DAction::BuildMode) && TabsHud)
		{
			TabsHud->ToggleTab(EHudTab::Build);
		}
		if (KeyPC->WasInputKeyJustPressed(EKeys::Y) && !(KeyOrders && KeyOrders->SelectionClaimsKey(EKeys::Y)))
		{
			if (UBuildingSubsystem* Buildings = GetWorld()->GetSubsystem<UBuildingSubsystem>())
			{
				Buildings->ToggleBlueprintOutlines();
			}
		}
		if (KeyPC->WasInputKeyJustPressed(EKeys::T) && Selection.Kind == ESimPickKind::Thing && Extra.Num() == 0)
		{
			BuildIntoBar::BuildCopy(GetWorld(), Bridge, Selection.Thing);
		}
	}

	// The inspect box (sneed 2026-12-07, RimWorld's inspect pane): bottom left on the bar, as wide as a colonist's, with the
	// command tiles in a row to its right. Picking something no longer closes an open bar window (Build, Work...): while
	// one is open the box goes top right, where it was, and keeps its order buttons there.
	const bool bTabOpen = (TabsHud && TabsHud->GetOpenTab() != EHudTab::None) || (KeyOrders && KeyOrders->IsBuildMenuOpen());
	// One colonist picked: their box is bottom left with its tabs (UPanelsSubsystem::DrawPawnInspect, sneed 2026-12-05).
	bool bColonistBox = false;
	if (Selection.Kind == ESimPickKind::Thing && Extra.Num() == 0 && !bTabOpen)
	{
		const colony::ThingView* Picked = Snapshot.find(Selection.Thing);
		bColonistBox = Picked && Picked->category == colony::ThingCategory::Pawn && Sim.colonistOf(Picked->id) != nullptr;
	}
	const bool bBottomLeft = !bTabOpen;
	const float BoxWidth = 470.0f * Scale * FMath::Max(1.0f, ColonyHud::TextGrow());
	bool bBoxDrawn = false;
	if (Selection.IsValid() && !bColonistBox)
	{
		if (bBottomLeft)
		{
			ImGui::SetNextWindowPos(ImVec2(HudLayout::TabLeft(Viewport), HudLayout::TabBottom(Viewport, Scale)), ImGuiCond_Always, ImVec2(0.0f, 1.0f));
			ImGui::SetNextWindowSizeConstraints(ImVec2(BoxWidth, 150.0f * Scale * FMath::Max(1.0f, ColonyHud::TextGrow())), ImVec2(BoxWidth, Viewport->Size.y * 0.45f));
			ColonyHud::HeldBoxes().Add(ImHashStr("##OverseerInspect"));
		}
		else
		{
			HudLayout::PlaceRight(Viewport, HudLayout::ERightSlot::Inspect, Scale);
			ImGui::SetNextWindowSizeConstraints(ImVec2(300.0f * Scale, 0.0f), ImVec2(560.0f * Scale, FLT_MAX));
		}
		bBoxDrawn = true;
		if (ImGui::Begin("##OverseerInspect", nullptr, PanelFlags))
		{
			if (Selection.Kind == ESimPickKind::Thing)
			{
				if (const colony::ThingView* View = Snapshot.find(Selection.Thing))
				{
					// The name large, with the info button ("i", the full info window) and close at the right.
					// The buttons sit centred on the big title's line, inside the box (they used to hang off its top edge).
					ColonyHud::PushLarge();
					const float TitleTop = ImGui::GetCursorPosY();
					// A thing with a quality (a weapon, gear, furniture, art) has its name in the quality's colour and the full
					// item tooltip on hover (sneed 2026-12-04, item-tooltips.md).
					const bool bQualityTitle = View->category != colony::ThingCategory::Pawn && View->quality >= 0;
					if (bQualityTitle)
					{
						ImGui::PushStyleColor(ImGuiCol_Text, ItemTooltip::QualityColor(View->quality));
					}
					OverseerText(OverseerLabel(Bridge, *View));
					if (bQualityTitle)
					{
						ImGui::PopStyleColor();
					}
					const float TitleHeight = ImGui::GetItemRectSize().y;
					if (View->category != colony::ThingCategory::Pawn && ImGui::IsItemHovered())
					{
						ColonyHud::PopLarge();
						ItemTooltip::Show(GetWorld(), Sim, View->id);
						ColonyHud::PushLarge();
					}
					const float CapHeight = ImGui::GetFontSize() * 0.78f;  // a capital letter's height in the big title
					ColonyHud::PopLarge();
					// A small picture of the thing after its name, as tall as a capital letter, the same size for everything
					// (sneed 2026-12-03): the painted build icon of a building, else the thing's own photographed model.
					if (View->category != colony::ThingCategory::Pawn)
					{
						const FString DefName = UTF8_TO_TCHAR(Sim.defs().get(View->def).defName().c_str());
						UTexture* Icon = View->category == colony::ThingCategory::Building ? HudIcons::Get(TEXT("build_") + DefName.ToLower(), CapHeight) : nullptr;
						if (!Icon)
						{
							Icon = ItemIconTile::Get(GetWorld(), View->def);
						}
						if (Icon)
						{
							ImGui::SameLine(0.0f, 10.0f * Scale);
							ImGui::SetCursorPosY(TitleTop + FMath::Max(0.0f, (TitleHeight - CapHeight) * 0.5f));
							ImGui::Image(ImTextureRef(Icon), ImVec2(CapHeight, CapHeight));
						}
					}
					ImGui::SameLine(0.0f, 16.0f * Scale);
					ImGui::SetCursorPosY(TitleTop + FMath::Max(0.0f, (TitleHeight - ImGui::GetFontSize()) * 0.5f));
					if (ImGui::SmallButton(" i "))
					{
						if (UColonyHudSubsystem* Hud = GetWorld()->GetSubsystem<UColonyHudSubsystem>())
						{
							Hud->OpenInfo(View->id);
						}
					}
					ColonyHud::Tip(TEXT("Everything about it"));
					ImGui::SameLine();
					ImGui::SetCursorPosY(TitleTop + FMath::Max(0.0f, (TitleHeight - ImGui::GetFontSize()) * 0.5f));
					if (ImGui::SmallButton(" x "))
					{
						ClearSelection();
					}
					ColonyHud::Tip(TEXT("Deselect (Esc)"));
					if (Extra.Num() > 0)
					{
						ColonyHud::TextColored(ColonyHud::Accent(), FString::Printf(TEXT("and %d more selected"), Extra.Num()));
					}
					ImGui::Separator();
					// No kind and number, cell, ground height or footprint lines (sneed 2026-11-25): only what matters to play.
					if (View->maxHitPoints > 0)
					{
						const FString Overlay = FString::Printf(TEXT("%d / %d"), View->hitPoints, View->maxHitPoints);
						const FTCHARToUTF8 Utf8(*Overlay);
						ImGui::ProgressBar(static_cast<float>(View->hitPoints) / static_cast<float>(View->maxHitPoints), ImVec2(-1.0f, 0.0f), Utf8.Get());
					}
					if (!View->clusterNote.empty() && !View->dead)
					{
						// What this piece of a Remnant cluster does to the colony, and whether it is awake.
						ImGui::PushTextWrapPos(0.0f);
						ColonyHud::TextColored(ColonyHud::TextDim(), FString(UTF8_TO_TCHAR(View->clusterNote.c_str())));
						ImGui::PopTextWrapPos();
					}
					switch (View->category)
					{
						case colony::ThingCategory::Pawn:
						{
							if (View->dead)
							{
								// Bury, burn or leave this body (docs/design/burials.md); nothing for animals and machines.
								if (Extra.Num() == 0)
								{
									FacilityPanel::Draw(Bridge, View->id, Scale);
								}
								break;
							}
							const float Speed = std::sqrt(View->vx * View->vx + View->vy * View->vy);
							OverseerText(FString::Printf(TEXT("Moving at %.1f m/s"), Speed));
							if (View->waypointCount > 0)
							{
								const colony::PathPointView& End = Snapshot.waypoints[View->firstWaypoint + View->waypointCount - 1];
								OverseerText(FString::Printf(TEXT("Heading to cell %d, %d"), FMath::FloorToInt32(End.x), FMath::FloorToInt32(End.y)));
							}
							if (PowersPanel::IsColonyMachine(Sim, View->id))
							{
								OverseerText(FString::Printf(TEXT("Your machine: right click to send it or set it on an enemy. %s for its orders"),
									*Rim3DKeys::GetKeyLabel(ERim3DAction::PowersWindow)));
							}
							if (Sim.colonistOf(View->id))
							{
								if (ImGui::Button(TCHAR_TO_UTF8(*FString::Printf(TEXT("Take control (%s)##TakeControl"), *Rim3DKeys::GetKeyLabel(ERim3DAction::SwitchMode)))))
								{
									if (UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>())
									{
										Protagonist->RequestControl(View->id);
									}
								}
								// Draft, stand down and the hint for move and attack orders (U7).
								if (UOrdersSubsystem* Orders = GetWorld()->GetSubsystem<UOrdersSubsystem>())
								{
									Orders->DrawDraftControls(*View);
								}
							}
							break;
						}
						case colony::ThingCategory::Item:
						{
							// Items (components, steel, meals...) as RimWorld shows them: the stack, its worth and weight, a line
							// about it, and whether colonists may touch it (the Allow tile beside the box).
							const colony::Def& ItemDef = Sim.defs().get(View->def);
							OverseerText(FString::Printf(TEXT("Stack of %d"), View->stackCount));
							const double Value = ItemDef.number("stats.marketValue", 0.0);
							const double Mass = ItemDef.number("stats.mass", 0.0);
							if (Value > 0.0 || Mass > 0.0)
							{
								ColonyHud::TextColored(ColonyHud::TextDim(), FString::Printf(TEXT("Worth %.0f silver each   %.2f kg each"), Value, Mass));
							}
							if (View->forbidden)
							{
								ColonyHud::TextColored(ColonyHud::Bad(), TEXT("Forbidden: colonists leave it alone"));
							}
							const std::string Description = ItemDef.text("description");
							if (!Description.empty())
							{
								ImGui::PushTextWrapPos(0.0f);
								ColonyHud::TextColored(ColonyHud::TextDim(), UTF8_TO_TCHAR(Description.c_str()));
								ImGui::PopTextWrapPos();
							}
							break;
						}
						case colony::ThingCategory::Building:
						{
							// What a grave, pod or workshop says and offers (docs/design/facilities.md); one building at a time.
							if (Extra.Num() == 0)
							{
								FacilityPanel::Draw(Bridge, View->id, Scale);
							}
							// Cancel (C) a plan, Deconstruct (X) a building, for everything selected (sneed 2026-12-03); bottom
							// left these are the command tiles beside the box.
							if (UOrdersSubsystem* Orders = GetWorld()->GetSubsystem<UOrdersSubsystem>(); Orders && !bBottomLeft)
							{
								TArray<colony::Entity> Things;
								GetSelectedThings(Things);
								Orders->DrawSelectedOrders(Bridge, Things, Scale);
							}
							break;
						}
					}
				}
			}
			else
			{
				const colony::CellPos Cell = Selection.Cell;
				const colony::Map& Map = Sim.map();
				OverseerText(Cell.level > 0 ? FString::Printf(TEXT("Cell %d, %d   %s"), Cell.x, Cell.y, *ULevelsSubsystem::DescribeLevel(Cell.level))
					: FString::Printf(TEXT("Cell %d, %d"), Cell.x, Cell.y));
				ImGui::Separator();
				OverseerText(FString::Printf(TEXT("%s, ground %.1f m"), OverseerTerrainName(Map.terrain(Cell)), Map.groundHeight(Cell)));
				OverseerText(FString(Map.isDoor(Cell) ? TEXT("Door: walkable, own region") : (Map.walkable(Cell) ? TEXT("Walkable") : TEXT("Not walkable"))));
				// A plant on the cell and how far grown it is (sneed 2026-12-07: a sown cell shows its sprout at 0%).
				if (Cell.level == 0 && Sim.plants().has(Cell))
				{
					const colony::Def& PlantDef = Sim.defs().get(Sim.plants().defAt(Cell));
					FString PlantName = UTF8_TO_TCHAR(PlantDef.label().c_str());
					if (!PlantName.IsEmpty())
					{
						PlantName[0] = FChar::ToUpper(PlantName[0]);
					}
					const float Grown = Sim.plants().growth(Cell);
					ColonyHud::TextColored(ColonyHud::Accent(), FString::Printf(TEXT("%s, %d%% grown%s"), *PlantName, FMath::FloorToInt32(Grown * 100.0f),
						Grown >= 1.0f ? TEXT(" (ready)") : TEXT("")));
					ImGui::ProgressBar(Grown, ImVec2(-1.0f, ImGui::GetFontSize() * 0.5f), "");
				}
				const colony::Entity Building = Map.buildingAt(Cell);
				if (const colony::ThingView* View = Building == colony::kNoEntity ? nullptr : Snapshot.find(Building))
				{
					OverseerText(FString::Printf(TEXT("Building: %s"), UTF8_TO_TCHAR(OverseerLabel(Bridge, *View).c_str())));
				}
				for (const colony::ThingView& View : Snapshot.things)
				{
					if (View.category != colony::ThingCategory::Building && View.level == Cell.level && FMath::FloorToInt32(View.x) == Cell.x && FMath::FloorToInt32(View.y) == Cell.y)
					{
						OverseerText(FString::Printf(TEXT("%s: %s"), OverseerCategoryName(View.category), UTF8_TO_TCHAR(OverseerLabel(Bridge, View).c_str())));
					}
				}
			}
			if (!bBottomLeft)
			{
				HudLayout::ReportRight(HudLayout::ERightSlot::Inspect);
			}
		}
		ImGui::End();
	}

	// The command tiles right of the bottom-left box (BuildIntoBar.h): orders (Cancel, Deconstruct, Repair, Move), Build copy
	// and what can be built into a wall or fence, Allow and Haul things. The colonist box draws its own (Draft, take control).
	if (bBoxDrawn && bBottomLeft && Selection.Kind == ESimPickKind::Thing)
	{
		TArray<colony::Entity> Picked;
		GetSelectedThings(Picked);
		ImGui::SetNextWindowPos(ImVec2(HudLayout::TabLeft(Viewport) + BoxWidth + 6.0f * Scale, HudLayout::TabBottom(Viewport, Scale)), ImGuiCond_Always, ImVec2(0.0f, 1.0f));
		ImGui::SetNextWindowBgAlpha(0.0f);
		if (ImGui::Begin("##OverseerGizmos", nullptr, PanelFlags | ImGuiWindowFlags_NoBackground))
		{
			const float Tile = BuildIntoBar::TileSize(Scale);
			int32 Tiles = 0;
			if (KeyOrders)
			{
				KeyOrders->DrawSelectedGizmos(Bridge, Picked, Tile, Scale, Tiles);
			}
			BuildIntoBar::DrawInto(GetWorld(), Bridge, Extra.Num() == 0 ? Selection.Thing : colony::kNoEntity, Tile, Scale, Tiles);
			BuildIntoBar::DrawMarks(GetWorld(), Bridge, Picked, Tile, Scale, Tiles);
			AnimalGizmos::Draw(GetWorld(), Bridge, Picked, Tile, Scale, Tiles);
			if (UDefensePanelSubsystem* Defence = GetWorld()->GetSubsystem<UDefensePanelSubsystem>())
			{
				Defence->DrawGizmos(Bridge, Picked, Tile, Scale, Tiles);
			}
			if (Tiles == 0)
			{
				ImGui::Dummy(ImVec2(1.0f, 1.0f));
			}
		}
		ImGui::End();
	}

	// Key hints, bottom right, only while the key list is switched on (F1, or Menu > Key list). No folded "F1 keys" box any
	// more (sneed 2026-11-25).
	if (USimSubsystem::IsKeyHelpShown())
	{
		ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x - Margin, ColonyHud::AboveBar(Viewport, Scale) - ColonyHud::DateBoxHeight(Scale)),
			ImGuiCond_Always, ImVec2(1.0f, 1.0f));
		ImGui::SetNextWindowBgAlpha(0.6f);
		if (ImGui::Begin("##OverseerHints", nullptr, PanelFlags | ImGuiWindowFlags_NoInputs))
		{
			ImGui::TextUnformatted("F1 hide   F3 speed   WASD pan   Q/E turn   wheel zoom");
			ImGui::TextUnformatted("middle-drag orbit   click select");
			ImGui::TextUnformatted("F centre   Home reset   Esc deselect");
			ImGui::TextUnformatted("Page Up / Page Down level above / below");
			ImGui::TextUnformatted("Z / X raise / sink the view");
			ImGui::TextUnformatted(TCHAR_TO_UTF8(*FString::Printf(TEXT("%s take control of the selected colonist"), *Rim3DKeys::GetKeyLabel(ERim3DAction::SwitchMode))));
			ImGui::TextUnformatted("R draft colonist / turn building   right click order");
		}
		ImGui::End();
	}

	// The shooter feel and sound settings are pages of Settings now (Menu > Settings).

	++PanelFramesDrawn;
}
