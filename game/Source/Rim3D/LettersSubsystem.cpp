#include "LettersSubsystem.h"

#include "FrameCost.h"
#include "GameClock.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "InputCoreTypes.h"
#include <imgui.h>
#include "BlastFxSubsystem.h"
#include "EntryFxSubsystem.h"
#include "BuildingSubsystem.h"
#include "ColonyHudStyle.h"
#include "ColonyHudSubsystem.h"
#include "KeyBindings.h"
#include "OverseerPawn.h"
#include "OverseerSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Sim.h"
#include "ColonySim/SkyFallPath.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Trade.h"

#include <string>
#include <utility>

namespace
{
	constexpr double LettersBannerSeconds = 6.0;  // the banner across the top
	constexpr int32 LettersKept = 40;
	constexpr int32 LettersTabsShown = 8;
	constexpr double LettersFadeSeconds = 3.0;  // a tab fades out slowly at the end of its time

	// Colour coded by kind (sneed 2026-12-06: white text for a cargo pod, a good event).
	ImVec4 LettersKindColour(uint8 Kind)
	{
		switch (Kind)
		{
		case 0: return ImVec4(0.86f, 0.22f, 0.20f, 1.0f);  // big threat: red
		case 1: return ImVec4(0.95f, 0.55f, 0.18f, 1.0f);  // bad: orange
		case 3: return ImVec4(0.96f, 0.96f, 0.96f, 1.0f);  // good (a cargo pod, a wanderer): white
		default: return ImVec4(0.55f, 0.75f, 0.95f, 1.0f); // neutral: light blue
		}
	}

	// How long a letter's tab stays at the right edge, in real seconds whatever the game speed (sneed 2026-12-06: a cargo pod
	// 20 s, nothing ever stays for good, the longest a minute), then it fades over LettersFadeSeconds.
	double LettersTabSeconds(uint8 Kind)
	{
		switch (Kind)
		{
		case 0: return 60.0;
		case 1: return 45.0;
		case 3: return 20.0;
		default: return 30.0;
		}
	}

	FString LettersCapital(const std::string& Text)
	{
		FString Out = UTF8_TO_TCHAR(Text.c_str());
		if (!Out.IsEmpty())
		{
			Out[0] = FChar::ToUpper(Out[0]);
		}
		return Out;
	}

	FString LettersWhen(int64 Seconds)
	{
		const int64 Day = Seconds / colony::kSecondsPerDay + 1;
		const int64 Hour = (Seconds % colony::kSecondsPerDay) / 3600;
		return FString::Printf(TEXT("day %lld, %02lld:00"), Day, Hour);
	}
}

bool ULettersSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId ULettersSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULettersSubsystem, STATGROUP_Tickables);
}

void ULettersSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USimSubsystem* Bridge = Collection.InitializeDependency<USimSubsystem>())
	{
		BridgeSource = Bridge;
		EventHandle = Bridge->OnSimEvent.AddUObject(this, &ULettersSubsystem::OnSimEvent);
	}
}

void ULettersSubsystem::Deinitialize()
{
	if (USimSubsystem* Bridge = BridgeSource.Get())
	{
		Bridge->OnSimEvent.Remove(EventHandle);
	}
	Super::Deinitialize();
}

void ULettersSubsystem::OnSimEvent(const colony::Event& Event)
{
	const bool bRoad = Event.type == colony::EventType::ConvoyNews;  // goods on the road (docs/design/convoys.md)
	const bool bAllies = Event.type == colony::EventType::AllyNews || bRoad;  // those who came to help (docs/design/allies.md)
	if (Event.type != colony::EventType::Letter && !bAllies)
	{
		return;
	}
	USimSubsystem* Bridge = BridgeSource.Get();
	const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
	if (!Sim || Bridge->IsTitleBackdrop())
	{
		return;
	}
	// A page of the main story comes up in the quest window's own way (UQuestPanelSubsystem): not twice.
	if (Event.def.valid() && Sim->defs().get(Event.def).defName() == "SiteRecord")
	{
		for (const colony::DefId Log : Sim->defs().idsOfKind("StoryLogs"))
		{
			if (Event.message.find(Sim->defs().get(Log).text("text")) != std::string::npos)
			{
				return;
			}
		}
	}
	FLetter Letter;
	Letter.Title = bRoad ? FString(TEXT("On the road")) : bAllies ? FString(TEXT("Friends")) : Event.def.valid() ? LettersCapital(Sim->defs().get(Event.def).label()) : FString(TEXT("Event"));
	Letter.Text = UTF8_TO_TCHAR(Event.message.c_str());
	Letter.Kind = bAllies ? static_cast<uint8>(Event.amount < 0.0f ? 0 : 2) : static_cast<uint8>(FMath::Clamp(Event.count, 0, 3));
	Letter.Points = bAllies ? 0.0f : Event.amount;
	Letter.At = Sim->time().seconds;
	Letter.ShownAt = GameClock::Seconds();
	// Cell 0, 0 is an event's "no place".
	Letter.bHasCell = Event.cell.x != 0 || Event.cell.y != 0;
	Letter.CellX = Event.cell.x;
	Letter.CellY = Event.cell.y;
	// A pod event (its incident lands somewhere on the map, spotMapFraction): a pod is seen coming down there.
	if (Letter.bHasCell && Event.def.valid() && Sim->defs().get(Event.def).count("spotMapFraction") > 0)
	{
		DropPod(*Bridge, Letter.CellX, Letter.CellY);
	}
	Letters.Add(MoveTemp(Letter));
	if (Letters.Num() > LettersKept)
	{
		Letters.RemoveAt(0, Letters.Num() - LettersKept);
	}
	++LettersSeen;
}

namespace
{
	constexpr double LettersPodFallSeconds = 3.4;
	constexpr double LettersPodStaySeconds = 40.0;
	constexpr double LettersPodSinkSeconds = 4.0;
}

void ULettersSubsystem::DropPod(USimSubsystem& Bridge, int32 CellX, int32 CellY)
{
	UWorld* World = GetWorld();
	const colony::Sim* Sim = Bridge.GetSim();
	if (!World || !Sim)
	{
		return;
	}
	UStaticMesh* Mesh = nullptr;
	// One of the three Codex cargo pods (sneed 2026-12-06: small, medium and large), picked by the landing cell so the same
	// drop always looks the same; the transport pod's model if they aren't imported yet.
	{
		static const TCHAR* const PodNames[] = {TEXT("CargoPodSmall"), TEXT("CargoPodMedium"), TEXT("CargoPodLarge")};
		const TCHAR* const Name = PodNames[static_cast<uint32>(HashCombine(GetTypeHash(CellX), GetTypeHash(CellY))) % 3u];
		Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Rim3D/Generated/Buildings/%s/SM_%s.SM_%s"), Name, Name, Name), nullptr,
			LOAD_NoWarn | LOAD_Quiet);
	}
	UBuildingSubsystem* Buildings = Mesh ? nullptr : World->GetSubsystem<UBuildingSubsystem>();
	if (Buildings)
	{
		const colony::DefId PodDef = Sim->defs().idOf("Things", "TransportPod");
		Mesh = PodDef.valid() ? Buildings->GetWholeMesh(PodDef, colony::DefId()) : nullptr;
	}
	const bool bStandIn = Mesh == nullptr;
	if (!Mesh)
	{
		Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	}
	if (!Mesh)
	{
		return;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FVector Ground = Bridge.SimToWorld(static_cast<float>(CellX) + 0.5f, static_cast<float>(CellY) + 0.5f, 0);
	AActor* Actor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Ground + FVector(0.0, 0.0, 30000.0)), Params);
	if (!Actor)
	{
		return;
	}
	UStaticMeshComponent* Body = NewObject<UStaticMeshComponent>(Actor, TEXT("Pod"));
	Body->SetStaticMesh(Mesh);
	Body->SetMobility(EComponentMobility::Movable);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (bStandIn)
	{
		Body->SetRelativeScale3D(FVector(1.1, 1.1, 1.4));
		Body->SetRelativeLocation(FVector(0.0, 0.0, 70.0));
	}
	Actor->SetRootComponent(Body);
	Body->RegisterComponent();
	FFallingPod Pod;
	Pod.Actor = Actor;
	Pod.Ground = Ground;
	Pod.Start = GameClock::Seconds();
	Pod.Seed = HashCombine(GetTypeHash(CellX), GetTypeHash(CellY));
	Pods.Add(Pod);
}

void ULettersSubsystem::TickPods(float DeltaTime)
{
	const double Now = GameClock::Seconds();
	UBlastFxSubsystem* Fx = GetWorld() ? GetWorld()->GetSubsystem<UBlastFxSubsystem>() : nullptr;
	for (int32 Index = Pods.Num() - 1; Index >= 0; --Index)
	{
		FFallingPod& Pod = Pods[Index];
		AActor* Actor = Pod.Actor.Get();
		const double Age = Now - Pod.Start;
		if (!Actor || Age > LettersPodFallSeconds + LettersPodStaySeconds + LettersPodSinkSeconds)
		{
			if (UEntryFxSubsystem* Entry = GetWorld()->GetSubsystem<UEntryFxSubsystem>(); Entry && Pod.EntryHandle > 0)
			{
				Entry->End(Pod.EntryHandle);
			}
			if (Actor)
			{
				Actor->Destroy();
			}
			Pods.RemoveAt(Index);
			continue;
		}
		if (Age < LettersPodFallSeconds)
		{
			// The one way things come out of the sky (SkyFallPath.h), hot from it (UEntryFxSubsystem), its braking rocket at the end.
			const float Left = static_cast<float>(LettersPodFallSeconds - Age);
			const colony::SkyFallPoint Point = colony::skyFallAt(Left, Pod.Seed, Pod.Seed);
			const colony::SkyFallPoint Next = colony::skyFallAt(FMath::Max(0.0f, Left - 0.05f), Pod.Seed, Pod.Seed);
			const FVector Out(Point.dirX, Point.dirY, 0.0);
			const FVector At = Pod.Ground + Out * static_cast<double>(Point.backM * 100.0f) + FVector(0.0, 0.0, Point.upM * 100.0f);
			const FVector Ahead = Pod.Ground + Out * static_cast<double>(Next.backM * 100.0f) + FVector(0.0, 0.0, Next.upM * 100.0f);
			const FVector Way = Left > 0.05f ? (Ahead - At).GetSafeNormal() : FVector::DownVector;
			const FQuat Tilt = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(FVector::DownVector, Way), FMath::Clamp(Left / 1.4f, 0.1f, 0.85f));
			Actor->SetActorLocationAndRotation(At, Tilt);
			UEntryFxSubsystem* Entry = GetWorld()->GetSubsystem<UEntryFxSubsystem>();
			UMeshComponent* Body = Cast<UMeshComponent>(Actor->GetRootComponent());
			if (Entry && Body && Pod.EntryHandle == 0)
			{
				const int32 Handle = Entry->Begin(Body, 1.0f);
				Pod.EntryHandle = Handle > 0 ? Handle : -1;  // full, or no art: don't ask every frame
			}
			if (Entry && Pod.EntryHandle > 0)
			{
				Entry->SetFlight(Pod.EntryHandle, Way, Point.speedMps, Point.altitudeM);
			}
			if (Fx && Left < 0.9f)
			{
				Fx->AddTrail(At, FVector::DownVector, TEXT("rocket"), DeltaTime);
			}
			continue;
		}
		if (!Pod.bLanded)
		{
			// It strikes: a burst of soil, the pod tipped where it hit.
			Pod.bLanded = true;
			Actor->SetActorLocationAndRotation(Pod.Ground - FVector(0.0, 0.0, 20.0), FRotator(0.0, static_cast<double>(Pod.Seed % 360u), 8.0));
			if (UEntryFxSubsystem* Entry = GetWorld()->GetSubsystem<UEntryFxSubsystem>(); Entry && Pod.EntryHandle > 0)
			{
				Entry->End(Pod.EntryHandle);
				Pod.EntryHandle = 0;
			}
			if (Fx)
			{
				Fx->SpawnBurrowBurst(Pod.Ground, 1.4f);
				Fx->AddSlamImpact(Pod.Ground, FVector::ForwardVector, 1.6f, EImpactDust::Soil);
				Fx->AddSlamScorch(Pod.Ground, FVector::UpVector, 1.8f, 0.7f);
			}
			continue;
		}
		const double Sink = Age - LettersPodFallSeconds - LettersPodStaySeconds;
		if (Sink > 0.0)
		{
			Actor->SetActorLocation(Pod.Ground - FVector(0.0, 0.0, 20.0 + 250.0 * Sink / LettersPodSinkSeconds));
		}
	}
}

bool ULettersSubsystem::TakesEscape() const
{
	return bEventsWindow || EscFrame == GFrameCounter;
}

void ULettersSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("letters");
	Super::Tick(DeltaTime);
	TickPods(DeltaTime);
	USimSubsystem* Bridge = BridgeSource.Get();
	if (!Bridge || !Bridge->GetSim() || Bridge->IsTitleBackdrop())
	{
		bEventsWindow = false;
		UpdateCursor(false);
		return;
	}
	if (LastSim != Bridge->GetSim())
	{
		LastSim = Bridge->GetSim();  // a new game or a load: its letters start over
		Letters.Reset();
		bEventsWindow = false;
	}
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (Rim3DKeys::WasPressed(PC, ERim3DAction::EventsWindow))
		{
			bEventsWindow = !bEventsWindow;
		}
		else if (bEventsWindow && PC->WasInputKeyJustPressed(EKeys::Escape))
		{
			bEventsWindow = false;
			EscFrame = GFrameCounter;  // this Esc closed the window: it does not also bring up the menu
		}
	}
	UpdateCursor(bEventsWindow);
	Draw(*Bridge);
}

// The mouse over the walking view while the window is open (as the inventory does); the overseer view has it anyway.
void ULettersSubsystem::UpdateCursor(bool bWant)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const UProtagonistSubsystem* Protagonist = World ? World->GetSubsystem<UProtagonistSubsystem>() : nullptr;
	const UColonyHudSubsystem* Hud = World ? World->GetSubsystem<UColonyHudSubsystem>() : nullptr;
	const bool bWalking = Protagonist && Protagonist->IsDirectMode() && !Protagonist->IsBuildUiOpen() && !(Hud && Hud->IsMainMenuOpen());
	if (!PC)
	{
		bCursorTaken = false;
		return;
	}
	if (bWant && bWalking)
	{
		if (!bCursorTaken || !PC->bShowMouseCursor)
		{
			bCursorTaken = true;
			Rim3DKeys::SetGameKeysBlocked(true);
			PC->bShowMouseCursor = true;
			FInputModeGameAndUI InputMode;
			InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			InputMode.SetHideCursorDuringCapture(false);
			PC->SetInputMode(InputMode);
		}
		return;
	}
	if (bCursorTaken)
	{
		bCursorTaken = false;
		if (!(Protagonist && Protagonist->IsBuildUiOpen()))
		{
			Rim3DKeys::SetGameKeysBlocked(false);
		}
		if (bWalking)
		{
			PC->bShowMouseCursor = false;
			PC->SetInputMode(FInputModeGameOnly());
		}
	}
}

void ULettersSubsystem::Draw(USimSubsystem& Bridge)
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
	const UColonyHudSubsystem* Hud = GetWorld()->GetSubsystem<UColonyHudSubsystem>();
	if (Hud && Hud->IsMainMenuOpen())
	{
		return;
	}
	const float Scale = FMath::Clamp(Viewport->Size.y / 1080.0f, 1.0f, 2.0f);
	ColonyHud::ApplyFrameStyle(Scale);
	const double Now = GameClock::Seconds();

	// The newest letter as a banner across the top for a few seconds, fading out.
	if (Letters.Num() > 0 && Now - Letters.Last().ShownAt < LettersBannerSeconds)
	{
		const FLetter& Newest = Letters.Last();
		const float Age = static_cast<float>(Now - Newest.ShownAt);
		const float Alpha = FMath::Clamp(FMath::Min(Age / 0.25f, (static_cast<float>(LettersBannerSeconds) - Age) / 0.8f), 0.0f, 1.0f);
		const ImVec4 Colour = LettersKindColour(Newest.Kind);
		ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x * 0.5f, Viewport->Pos.y + 70.0f * Scale), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
		ImGui::SetNextWindowSizeConstraints(ImVec2(320.0f * Scale, 0.0f), ImVec2(640.0f * Scale, 400.0f * Scale));
		ImGui::SetNextWindowBgAlpha(0.88f * Alpha);
		ImGui::PushStyleVar(ImGuiStyleVar_Alpha, Alpha);
		ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(Colour.x, Colour.y, Colour.z, 0.9f));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 2.0f * Scale);
		const ImGuiWindowFlags Flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
			ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs;
		if (ImGui::Begin("##LetterBanner", nullptr, Flags))
		{
			ImGui::TextColored(Colour, "%s", TCHAR_TO_UTF8(*Newest.Title));
			ImGui::PushTextWrapPos(600.0f * Scale);
			ImGui::TextUnformatted(TCHAR_TO_UTF8(*Newest.Text));
			ImGui::PopTextWrapPos();
		}
		ImGui::End();
		ImGui::PopStyleVar(2);
		ImGui::PopStyleColor();
	}

	// The stack of letters at the right edge, newest on top: hover for the text, right-click puts one away. Each goes by itself
	// after its time (LettersTabSeconds, real time), fading at the end; the one under the mouse waits.
	if (Letters.Num() > 0)
	{
		const float TabWide = 190.0f * Scale;
		float Y = Viewport->Pos.y + Viewport->Size.y * 0.30f;
		int32 Shown = 0;
		for (int32 I = Letters.Num() - 1; I >= 0 && Shown < LettersTabsShown; --I, ++Shown)
		{
			FLetter& Letter = Letters[I];
			if (Now - Letter.ShownAt > LettersTabSeconds(Letter.Kind) + LettersFadeSeconds)
			{
				--Shown;  // its time is up: no tab (still in the Events window's list)
				continue;
			}
			const ImVec4 Colour = LettersKindColour(Letter.Kind);
			const double Left = LettersTabSeconds(Letter.Kind) + LettersFadeSeconds - (Now - Letter.ShownAt);
			const float Fade = static_cast<float>(FMath::Clamp(Left / LettersFadeSeconds, 0.0, 1.0));
			ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x - TabWide - 8.0f * Scale, Y), ImGuiCond_Always);
			ImGui::SetNextWindowSize(ImVec2(TabWide, 0.0f), ImGuiCond_Always);
			ImGui::SetNextWindowBgAlpha(0.80f * Fade);
			ImGui::PushStyleVar(ImGuiStyleVar_Alpha, Fade);
			ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(Colour.x, Colour.y, Colour.z, 0.8f));
			const FString Id = FString::Printf(TEXT("##LetterTab%d"), I);
			const ImGuiWindowFlags Flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
				ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_AlwaysAutoResize;
			bool bRemove = false;
			if (ImGui::Begin(TCHAR_TO_UTF8(*Id), nullptr, Flags))
			{
				ImGui::TextColored(Colour, "%s", TCHAR_TO_UTF8(*Letter.Title));
				if (ImGui::IsWindowHovered())
				{
					// Being read: its time stands still (and it comes back from a fade).
					Letter.ShownAt = FMath::Max(Letter.ShownAt, Now - LettersTabSeconds(Letter.Kind) * 0.75);
					ImGui::BeginTooltip();
					ImGui::PushTextWrapPos(420.0f * Scale);
					ImGui::TextUnformatted(TCHAR_TO_UTF8(*Letter.Text));
					ImGui::TextColored(ColonyHud::TextFaint(), "%s", TCHAR_TO_UTF8(*LettersWhen(Letter.At)));
					if (Letter.Points > 0.0f)
					{
						ImGui::TextColored(ColonyHud::TextFaint(), "Threat points %.0f", Letter.Points);
					}
					if (Letter.bHasCell)
					{
						ImGui::TextColored(ColonyHud::TextFaint(), "Click to look there");
					}
					ImGui::TextColored(ColonyHud::TextFaint(), "Right-click to put it away");
					ImGui::PopTextWrapPos();
					ImGui::EndTooltip();
					bRemove = ImGui::IsMouseClicked(ImGuiMouseButton_Right);
					// A left click puts the overseer's camera over the place at once (sneed 2026-12-03: the pan "took forever").
					if (Letter.bHasCell && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
					{
						UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>();
						AOverseerPawn* Camera = Overseer && Overseer->IsOverseerActive() ? Overseer->GetOverseerPawn() : nullptr;
						if (Camera)
						{
							Camera->FocusOn(Bridge.SimToWorld(static_cast<float>(Letter.CellX) + 0.5f, static_cast<float>(Letter.CellY) + 0.5f, 0));
							Camera->SnapCamera();
						}
					}
				}
				Y += ImGui::GetWindowHeight() + 4.0f * Scale;
			}
			ImGui::End();
			ImGui::PopStyleColor();
			ImGui::PopStyleVar();
			if (bRemove)
			{
				Letters.RemoveAt(I);
			}
		}
	}

	if (bEventsWindow)
	{
		DrawEventsWindow(Bridge, Scale);
	}
}

// L: the narrator, what the next raid would be scaled to and why, recent letters, and a button for each event.
void ULettersSubsystem::DrawEventsWindow(USimSubsystem& Bridge, float Scale)
{
	const colony::Sim& Sim = *Bridge.GetSim();
	const colony::Snapshot& Snap = Bridge.GetCurrentSnapshot();
	const colony::DefDatabase& Defs = Sim.defs();
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x * 0.5f, Viewport->Pos.y + Viewport->Size.y * 0.5f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSize(ImVec2(560.0f * Scale, 620.0f * Scale), ImGuiCond_Appearing);
	bool bOpen = true;
	if (ImGui::Begin("Events###EventsWindow", &bOpen, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse))
	{
		const colony::NarratorView& N = Snap.narrator;
		if (N.narrator.valid())
		{
			ImGui::TextColored(ColonyHud::Accent(), "%s", TCHAR_TO_UTF8(*LettersCapital(Defs.get(N.narrator).label())));
			if (N.difficulty.valid())
			{
				ImGui::SameLine();
				ImGui::TextColored(ColonyHud::TextDim(), "on %s", TCHAR_TO_UTF8(*FString(UTF8_TO_TCHAR(Defs.get(N.difficulty).label().c_str()))));
			}
		}
		else
		{
			ImGui::TextColored(ColonyHud::TextDim(), "No narrator: events come only from the buttons below.");
		}
		ImGui::Separator();
		ImGui::TextColored(ColonyHud::Accent(), "What raids are scaled to");
		// The parts of the sum (docs/design/difficulty.md); the settings' Difficulty page changes them.
		const colony::RaidSystem::Threat T = Sim.raids().threat(false);
		ImGui::Text("Difficulty now: %.0f", T.difficulty);
		ImGui::BulletText("the start: %.0f", T.base);
		ImGui::BulletText("your level %d: +%.1f", T.level, T.levelPart);
		ImGui::BulletText("%.0f fighters and a wealth of %.0f: +%.1f", T.fighters, T.wealth, T.colonyPart);
		ImGui::BulletText("the days gone by: x%.2f", T.dayFactor);
		if (T.relief < 0.995f)
		{
			ImGui::BulletText("a rest after your losses: x%.2f", T.relief);
		}
		ImGui::Text("That is about %.0f attackers as well armed as your people.", FMath::Max(1.0f, FMath::RoundToFloat(N.threatPoints / FMath::Max(1.0f, T.enemyCost))));
		ImGui::PushTextWrapPos(0.0f);
		ImGui::TextColored(ColonyHud::TextFaint(),
			"For raids, packs and machine clusters your colony counts most, for quests your level does. "
			"Better armed attackers come in smaller numbers. Change it all under Settings, Difficulty.");
		ImGui::PopTextWrapPos();
		if (!N.heldBy.empty())
		{
			ImGui::Text("No events now: %s.", N.heldBy.c_str());
		}
		else
		{
			const auto Next = [&Snap](const char* What, int64 At)
			{
				if (At >= 0)
				{
					ImGui::Text("Next %s event in about %.0f hours", What, FMath::Max(0.0, static_cast<double>(At - Snap.gameSeconds) / 3600.0));
				}
			};
			Next("hostile", N.nextHostileAt);
			Next("friendly", N.nextFriendlyAt);
		}
		if (N.buildUp > 0.005f)
		{
			ImGui::Text("Held-off events come %.0f%% faster", 100.0 * N.buildUp);
		}
		ImGui::Text("Events so far: %u", N.incidents);
		for (const colony::NarratorConditionView& C : N.conditions)
		{
			if (C.incident.valid())
			{
				const double Left = static_cast<double>(C.endsAt - Snap.gameSeconds) / 3600.0;
				ImGui::BulletText("%s, %.0f hours left", TCHAR_TO_UTF8(*LettersCapital(Defs.get(C.incident).label())), FMath::Max(0.0, Left));
			}
		}

		ImGui::Separator();
		ImGui::TextColored(ColonyHud::Accent(), "Recent");
		if (Letters.Num() == 0)
		{
			ImGui::TextColored(ColonyHud::TextFaint(), "Nothing yet.");
		}
		for (int32 I = Letters.Num() - 1; I >= 0 && I >= Letters.Num() - 10; --I)
		{
			const FLetter& Letter = Letters[I];
			ImGui::TextColored(LettersKindColour(Letter.Kind), "%s", TCHAR_TO_UTF8(*Letter.Title));
			ImGui::SameLine();
			ImGui::TextColored(ColonyHud::TextFaint(), "%s", TCHAR_TO_UTF8(*LettersWhen(Letter.At)));
			if (ImGui::IsItemHovered())
			{
				ImGui::SetTooltip("%s", TCHAR_TO_UTF8(*Letter.Text));
			}
		}

		ImGui::Separator();
		ImGui::TextColored(ColonyHud::Accent(), "Make one happen now");
		ImGui::TextColored(ColonyHud::TextFaint(), "Threats come at the colony's threat points. Some need things (power, a roof, a hostile faction).");
		if (ImGui::Button("Choose who, how big and where, or clear them##devevents"))
		{
			if (UColonyHudSubsystem* Hud = GetWorld() ? GetWorld()->GetSubsystem<UColonyHudSubsystem>() : nullptr)
			{
				Hud->OpenDevEvents();
			}
		}
		int32 Column = 0;
		for (const colony::DefId Id : Defs.idsOfKind("Incidents"))
		{
			const colony::Def& Def = Defs.get(Id);
			const std::string Letter = Def.text("letter", "NeutralEvent");
			const uint8 Kind = Letter == "ThreatBig" ? 0 : Letter == "NegativeEvent" ? 1 : Letter == "PositiveEvent" ? 3 : 2;
			if (Column % 3 != 0)
			{
				ImGui::SameLine();
			}
			ImGui::PushStyleColor(ImGuiCol_Text, LettersKindColour(Kind));
			const FString Label = LettersCapital(Def.label()) + TEXT("##fire") + FString(UTF8_TO_TCHAR(Def.defName().c_str()));
			if (ImGui::Button(TCHAR_TO_UTF8(*Label), ImVec2(170.0f * Scale, 0.0f)))
			{
				colony::DevEventCommand Command;  // the same as the developer menu's, so it can be cleared there
				Command.key = "incident:" + Def.defName();
				Bridge.Submit(std::move(Command));
			}
			ImGui::PopStyleColor();
			++Column;
		}
		ImGui::Separator();
		ImGui::TextColored(ColonyHud::Accent(), "By Concord shuttle");
		const auto SendConcord = [&Bridge](const char* Key, const char* Way)
		{
			colony::DevEventCommand Command;
			Command.key = Key;
			Command.wish.faction = "Concord";
			Command.wish.way = Way;
			Bridge.Submit(std::move(Command));
		};
		if (ImGui::Button("Troops land##landers", ImVec2(170.0f * Scale, 0.0f)))
		{
			SendConcord("incident:RaidEnemy", "Landers");
		}
		ImGui::SameLine();
		if (ImGui::Button("An envoy visits##landers", ImVec2(170.0f * Scale, 0.0f)))
		{
			SendConcord("incident:VisitorGroup", "Shuttle");
		}
		ImGui::SameLine();
		if (ImGui::Button("Traders land##landers", ImVec2(170.0f * Scale, 0.0f)))
		{
			SendConcord("incident:TraderCaravanArrival", "Shuttle");
		}
		ImGui::Separator();
		ImGui::TextColored(ColonyHud::Accent(), "From the air, under parachutes and gliders");
		int32 DropColumn = 0;
		for (const colony::DefId Id : Defs.idsOfKind("Factions"))
		{
			const colony::Def& Side = Defs.get(Id);
			if (Side.text("paradrop.craft", "").empty())
			{
				continue;
			}
			if (DropColumn++ % 3 != 0)
			{
				ImGui::SameLine();
			}
			const FString Label = LettersCapital(Side.label()) + TEXT("##drop") + FString(UTF8_TO_TCHAR(Side.defName().c_str()));
			if (ImGui::Button(TCHAR_TO_UTF8(*Label), ImVec2(170.0f * Scale, 0.0f)))
			{
				Bridge.Submit(colony::StartRaidCommand{Side.defName(), 0.0f, colony::kRaidByDrop});
			}
		}
		ImGui::Separator();
		ImGui::TextColored(ColonyHud::TextFaint(), "%s or Esc closes this", TCHAR_TO_UTF8(*Rim3DKeys::GetKeyLabel(ERim3DAction::EventsWindow)));
	}
	ImGui::End();
	if (!bOpen)
	{
		bEventsWindow = false;
	}
}
