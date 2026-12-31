#include "LevitateSubsystem.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

#include <imgui.h>

#include "ActionBar.h"
#include "BlastFxSubsystem.h"
#include "ColonyHudStyle.h"
#include "ColonyHudSubsystem.h"
#include "FlyModeSubsystem.h"
#include "KeyBindings.h"
#include "MakeHumanAnimInstance.h"
#include "MindArtData.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "ShooterFeelSubsystem.h"
#include "SimSubsystem.h"
#include "SoundSubsystem.h"

#include "ColonySim/Abilities.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Levitate.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

namespace
{
	constexpr float LevitateHintSeconds = 7.0f;
	constexpr float LevitateRingSeconds = 0.62f;
	constexpr float LevitateWarnSeconds = 3.0f;   // for the body and the air; the sim's own number tells when it says so
	constexpr float LevitateAirCm = 118.0f;       // the ball of air that shimmers
	constexpr float LevitateAirFaint = 0.13f;
	constexpr float LevitateAirLoud = 14.0f;      // metres a second at which the air going by is at its loudest

	/** Dust pressed away over the ground all round, low, as by air pushed down. */
	void LevitatePress(UBlastFxSubsystem& Blast, const FVector& Ground, float Strength, EImpactDust Dust)
	{
		constexpr int32 Ways = 9;
		for (int32 I = 0; I < Ways; ++I)
		{
			const float Turn = UE_TWO_PI * (static_cast<float>(I) + FMath::FRandRange(-0.3f, 0.3f)) / static_cast<float>(Ways);
			const FVector Out(FMath::Cos(Turn), FMath::Sin(Turn), 0.0);
			Blast.AddFootSpray(Ground + Out * 22.0, -Out, Strength * FMath::FRandRange(0.7f, 1.2f), Dust);
		}
	}

	FVector LevitateBlend(const colony::ThingView::Levitation& Before, const colony::ThingView::Levitation& Now, float Alpha)
	{
		return FMath::Lerp(FVector(Before.vx, Before.vy, Before.vz), FVector(Now.vx, Now.vy, Now.vz), static_cast<double>(Alpha));
	}
}

bool ULevitateSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId ULevitateSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULevitateSubsystem, STATGROUP_Tickables);
}

void ULevitateSubsystem::Deinitialize()
{
	if (USimSubsystem* Old = ListenedTo.Get())
	{
		Old->OnBeforeStep.Remove(StepHandle);
		Old->OnSimEvent.Remove(EventHandle);
	}
	Forget();
	if (Holder)
	{
		Holder->Destroy();
	}
	Holder = nullptr;
	Shapes.Reset();
	Super::Deinitialize();
}

USimSubsystem* ULevitateSubsystem::GetBridge() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetSubsystem<USimSubsystem>() : nullptr;
}

const colony::ThingView* ULevitateSubsystem::Mine(const USimSubsystem& Bridge) const
{
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	if (!Protagonist || !Protagonist->IsDirectMode() || !Protagonist->GetBody())
	{
		return nullptr;
	}
	const colony::ThingView* View = Bridge.GetCurrentSnapshot().find(Protagonist->GetControlled());
	return View && View->levitation.on ? View : nullptr;
}

void ULevitateSubsystem::ListenTo(USimSubsystem& Bridge)
{
	if (ListenedTo.Get() == &Bridge)
	{
		return;
	}
	ListenedTo = &Bridge;
	StepHandle = Bridge.OnBeforeStep.AddUObject(this, &ULevitateSubsystem::OnBeforeStep);
	EventHandle = Bridge.OnSimEvent.AddUObject(this, &ULevitateSubsystem::OnSimEvent);
}

void ULevitateSubsystem::Forget()
{
	for (const TPair<uint32, FFloater>& One : Floaters)
	{
		if (UStaticMeshComponent* Air = One.Value.Air.Get())
		{
			Air->DestroyComponent();
		}
	}
	Floaters.Reset();
	bSteering = false;
	bWasUp = false;
	Way = FVector::ZeroVector;
}

void ULevitateSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim() || Bridge->IsTitleBackdrop())
	{
		return;
	}
	ListenTo(*Bridge);
	if (Bridge->GetSimGeneration() != Generation)
	{
		Generation = Bridge->GetSimGeneration();
		Forget();
	}
	Origin = Bridge->GetWorldOrigin();
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const UColonyHudSubsystem* Hud = GetWorld()->GetSubsystem<UColonyHudSubsystem>();
	const bool bMenu = (Hud && (Hud->IsMainMenuOpen() || Hud->IsGameMenuBusy())) || Rim3DKeys::AreGameKeysBlocked() || UFlyModeSubsystem::IsFlying(GetWorld());
	const colony::ThingView* Me = Mine(*Bridge);
	if (PC && !bMenu)
	{
		ReadKeys(*PC, Me);
	}
	else if (!bScripted)
	{
		Way = FVector::ZeroVector;
		bFast = false;
	}
	MoveFloaters(*Bridge, DeltaTime);
	HintsFor = Me && !bWasUp ? LevitateHintSeconds : FMath::Max(0.0f, HintsFor - DeltaTime);
	bWasUp = Me != nullptr;
	if (!bMenu)
	{
		DrawHints(Me);
	}
}

void ULevitateSubsystem::ReadKeys(const APlayerController& PC, const colony::ThingView* Me)
{
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const AProtagonistPawn* Body = Protagonist ? Protagonist->GetBody() : nullptr;
	const bool bUpKey = Rim3DKeys::IsDown(&PC, ERim3DAction::RollDash) || Rim3DKeys::IsDown(&PC, ERim3DAction::Jump);
	if (!Me || !Body)
	{
		Way = FVector::ZeroVector;
		bFast = false;
		bUpWasDown = true;
		return;
	}
	bUpWasDown = bUpWasDown && bUpKey;
	const auto Down = [&PC](ERim3DAction Action) { return Rim3DKeys::IsDown(&PC, Action) ? 1.0 : 0.0; };
	const FVector Input = bScripted ? ScriptedWay
									: FVector(Down(ERim3DAction::MoveRight) - Down(ERim3DAction::MoveLeft), Down(ERim3DAction::MoveForward) - Down(ERim3DAction::MoveBack),
										  (bUpKey && !bUpWasDown ? 1.0 : 0.0) - Down(ERim3DAction::Crouch));
	// Sprint is a switch on foot (gait.md), and held it goes faster as well.
	bFast = bScripted ? bScriptedFast : Rim3DKeys::IsDown(&PC, ERim3DAction::Sprint) || Body->GetGait() == colony::Gait::Sprint;
	const double Yaw = FMath::DegreesToRadians(static_cast<double>(Body->GetYaw()));
	const FVector2D Ahead(FMath::Cos(Yaw), FMath::Sin(Yaw));
	const FVector2D Side(-Ahead.Y, Ahead.X);
	const FVector2D Flat = (Ahead * Input.Y + Side * Input.X).GetSafeNormal();
	Way = FVector(Flat.X, Flat.Y, FMath::Clamp(Input.Z, -1.0, 1.0));
}

void ULevitateSubsystem::OnBeforeStep()
{
	USimSubsystem* Bridge = ListenedTo.Get();
	const colony::ThingView* Me = Bridge && Bridge->GetSim() && GetWorld() ? Mine(*Bridge) : nullptr;
	if (!Me)
	{
		bSteering = false;
		return;
	}
	// Only what has changed, so a replay isn't filled with the same words.
	if (bSteering && FVector::DistSquared(Way, SentWay) < 0.0004 && bFast == bSentFast)
	{
		return;
	}
	bSteering = true;
	SentWay = Way;
	bSentFast = bFast;
	colony::AbilityCommand Command;
	Command.action = colony::AbilityAction::Fly;
	Command.pawn = Me->id;
	Command.x = static_cast<float>(Way.X);
	Command.y = static_cast<float>(Way.Y);
	Command.z = static_cast<float>(Way.Z);
	Command.open = bFast;
	Bridge->Submit(std::move(Command));
	++Stats.SteersSent;
}

void ULevitateSubsystem::MoveFloaters(const USimSubsystem& Bridge, float DeltaTime)
{
	// The sim's own time: nothing stirs while it is paused.
	const float Delta = DeltaTime * static_cast<float>(FMath::Max(Bridge.GetSpeed(), 0));
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	for (const colony::ThingView& View : Snapshot.things)
	{
		if (View.levitation.on)
		{
			Floaters.FindOrAdd(static_cast<uint32>(entt::to_integral(View.id)));
		}
	}
	if (Floaters.IsEmpty())
	{
		return;
	}
	USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>();
	for (auto It = Floaters.CreateIterator(); It; ++It)
	{
		FFloater& One = It.Value();
		const colony::Entity Who = static_cast<colony::Entity>(It.Key());
		const colony::ThingView* Now = Snapshot.find(Who);
		const colony::ThingView* Before = Bridge.GetPreviousSnapshot().find(Who);
		const ASimPawnActor* Actor = Pawns ? Pawns->FindPawn(Who) : nullptr;
		const bool bUp = Now && Now->levitation.on && !Now->downed && !Now->dead;
		const float Alpha = Bridge.GetBlendAlpha();
		const FVector Going = bUp ? LevitateBlend(Before && Before->levitation.on ? Before->levitation : Now->levitation, Now->levitation, Alpha) : FVector::ZeroVector;
		const float Room = !bUp ? 0.0f : Before && Before->levitation.on ? FMath::Lerp(Before->levitation.room, Now->levitation.room, Alpha) : Now->levitation.room;
		FVector Feet = Actor ? Actor->GetActorLocation() : Origin;
		if (Now)
		{
			(void)Bridge.GetBlendedLocation(Who, Feet);
		}
		const bool bFalters = bUp && Now->levitation.left < LevitateWarnSeconds;

		// The body.
		colony::cast::FloatInput In;
		In.on = bUp;
		if (bUp)
		{
			In.sinking = Now->levitation.phase == static_cast<uint8>(colony::LevitatePhase::Sink);
			In.armed = Now->weapon.valid() && Now->hands != 2;
			In.room = Room;
			const FVector Ahead = Actor ? Actor->GetActorForwardVector() : FVector::ForwardVector;
			const FVector Right = Actor ? Actor->GetActorRightVector() : FVector::RightVector;
			In.ahead = static_cast<float>(FVector::DotProduct(Going, Ahead));
			In.right = static_cast<float>(FVector::DotProduct(Going, Right));
			In.up = static_cast<float>(Going.Z);
			In.left = Now->levitation.left;
			In.warn = LevitateWarnSeconds;
		}
		// Long frames in full, a quarter of a second at a time.
		for (float Left = Delta; Left > 0.0f; Left -= 0.25f)
		{
			One.Motion.step(In, FMath::Min(Left, 0.25f));
		}
		const USkeletalMeshComponent* Mesh = Actor ? Actor->GetMakeHumanMesh() : nullptr;
		if (UMakeHumanAnimInstance* Anim = Mesh ? Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance()) : nullptr)
		{
			Anim->SetFloatPose(One.Motion.over() ? colony::cast::FloatPose() : One.Motion.pose());
			Stats.BodyFrames += One.Motion.over() ? 0 : 1;
			Stats.MostTilt = FMath::Max(Stats.MostTilt, FMath::Abs(One.Motion.pose().tilt));
		}
		if (bUp)
		{
			Stats.LeastRoom = Room;
			Stats.Highest = FMath::Max(Stats.Highest, Room);
		}

		// What it lifts off the ground.
		const FVector Metres = (Feet - Origin) / 100.0;
		const float Floor = static_cast<float>(Metres.Z) - Room;
		if (One.Gust > 0.0f)
		{
			One.Grit.gust(static_cast<float>(Metres.X), static_cast<float>(Metres.Y), Floor, One.Gust);
			One.Gust = 0.0f;
		}
		for (float Left = Delta; Left > 0.0f; Left -= 0.1f)
		{
			One.Grit.step(bUp, static_cast<float>(Metres.X), static_cast<float>(Metres.Y), Floor, Room, static_cast<float>(Going.X), static_cast<float>(Going.Y), FMath::Min(Left, 0.1f));
		}
		Stats.BitFrames += static_cast<int32>(One.Grit.bits().size());
		if (bUp && Blast && Delta > 0.0f)
		{
			const float Near = FMath::Clamp(1.0f - Room / 2.6f, 0.0f, 1.0f);
			Blast->AddLiftDust(FVector(Feet.X, Feet.Y, Origin.Z + static_cast<double>(Floor) * 100.0), 62.0f, 0.55f * Near, Delta, One.DustDebt);
			// Slow rings in the air under the feet: what holds them up. They come unevenly once it runs out.
			One.RingIn -= Delta;
			if (One.RingIn <= 0.0f)
			{
				const float Uneven = bFalters ? Random.FRandRange(0.35f, 1.5f) : Random.FRandRange(0.94f, 1.06f);
				One.RingIn = LevitateRingSeconds * Uneven;
				Blast->AddHazeRing(Feet - FVector(0.0, 0.0, 9.0) + Going * 100.0 * 0.12, 12.0f, 87.0f * (bFalters ? Random.FRandRange(0.5f, 1.0f) : 1.0f), 0.85f,
					bFalters ? Random.FRandRange(0.10f, 0.42f) : 0.30f);
			}
		}

		DrawAir(One, Feet, bUp, bFalters, Delta);

		// The sounds of it: the hum of what holds them, and the air going by.
		if (bUp && Sounds && Bridge.GetSpeed() > 0)
		{
			const uint64 Key = (0x4C76ull << 48) | (static_cast<uint64>(It.Key()) << 1);
			const float Trembles = bFalters ? 0.55f + 0.45f * FMath::PerlinNoise1D(Now->levitation.left * 7.0f) : 1.0f;
			Sounds->HoldLoop(TEXT("Spell_FlightHold"), Key, Feet, 0.75f * Trembles);
			const float Fast = static_cast<float>(Going.Size()) / LevitateAirLoud;
			if (Fast > 0.12f)
			{
				Sounds->HoldLoop(TEXT("Glide_Air"), Key | 1ull, Feet + FVector(0.0, 0.0, 120.0), FMath::Clamp(Fast, 0.0f, 1.0f) * 0.8f);
			}
		}
		if (!bUp && One.Motion.over() && One.Grit.bits().empty() && One.Holds <= 0.0f)
		{
			if (UStaticMeshComponent* Air = One.Air.Get())
			{
				Air->DestroyComponent();
			}
			It.RemoveCurrent();
		}
	}
	DrawBits();
}

bool ULevitateSubsystem::EnsureScene()
{
	if (Holder)
	{
		return true;
	}
	UShooterFeelSubsystem* Feel = GetWorld()->GetSubsystem<UShooterFeelSubsystem>();
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Holder = Feel ? GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params) : nullptr;
	if (!Holder)
	{
		return false;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("LevitateRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	AirMaterial = LoadObject<UMaterialInterface>(nullptr, MindArtData::FieldMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
	Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	for (const TObjectPtr<UStaticMesh>& Clod : Feel->GetClodMeshes())
	{
		UInstancedStaticMeshComponent* Shape = NewObject<UInstancedStaticMeshComponent>(Holder);
		Shape->SetStaticMesh(Clod);
		Shape->SetMobility(EComponentMobility::Movable);
		Shape->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Shape->SetGenerateOverlapEvents(false);
		Shape->SetCanEverAffectNavigation(false);
		Shape->SetCastShadow(true);
		Shape->bReceivesDecals = false;
		Shape->SetupAttachment(Root);
		Shape->RegisterComponent();
		Shapes.Add(Shape);
	}
	return true;
}

void ULevitateSubsystem::DrawAir(FFloater& One, const FVector& Feet, bool bUp, bool bFalters, float Delta)
{
	// In and out over half a second; it slips and catches again when it runs out. Nothing of it glows: what is behind it wavers.
	const float Want = !bUp ? 0.0f : bFalters ? Random.FRandRange(0.2f, 1.2f) : 1.0f;
	One.Holds = FMath::FInterpTo(One.Holds, Want, Delta, bFalters ? 14.0f : 6.0f);
	One.Holds = !bUp && One.Holds < 0.02f ? 0.0f : One.Holds;
	UStaticMeshComponent* Air = One.Air.Get();
	if (!Air && One.Holds > 0.0f && EnsureScene() && AirMaterial && Sphere)
	{
		Air = NewObject<UStaticMeshComponent>(Holder);
		Air->SetStaticMesh(Sphere);
		Air->SetMobility(EComponentMobility::Movable);
		Air->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Air->SetGenerateOverlapEvents(false);
		Air->SetCanEverAffectNavigation(false);
		Air->SetCastShadow(false);
		Air->bReceivesDecals = false;
		Air->SetupAttachment(Holder->GetRootComponent());
		Air->RegisterComponent();
		One.Air = Air;
		One.AirLook = UMaterialInstanceDynamic::Create(AirMaterial, Air);
		Air->SetMaterial(0, One.AirLook.Get());
	}
	UMaterialInstanceDynamic* Look = One.AirLook.Get();
	if (!Air || !Look)
	{
		return;
	}
	Air->SetVisibility(One.Holds > 0.0f);
	const FVector Middle = Feet + FVector(0.0, 0.0, 84.0);
	Air->SetWorldTransform(FTransform(FQuat::Identity, Middle, FVector(LevitateAirCm / 50.0)));  // the engine's sphere is a metre across
	Look->SetVectorParameterValue(TEXT("Middle"), FLinearColor(static_cast<float>(Middle.X), static_cast<float>(Middle.Y), static_cast<float>(Middle.Z)));
	Look->SetScalarParameterValue(TEXT("Radius"), LevitateAirCm);
	Look->SetScalarParameterValue(TEXT("Strength"), LevitateAirFaint * One.Holds);
}

void ULevitateSubsystem::DrawBits()
{
	bool bAny = false;
	for (const TPair<uint32, FFloater>& One : Floaters)
	{
		bAny = bAny || !One.Value.Grit.bits().empty();
	}
	if ((!bAny && !Holder) || !EnsureScene() || Shapes.IsEmpty())
	{
		return;
	}
	TArray<TArray<FTransform>> Placed;
	Placed.SetNum(Shapes.Num());
	for (const TPair<uint32, FFloater>& One : Floaters)
	{
		for (const colony::cast::LiftedBit& Bit : One.Value.Grit.bits())
		{
			const int32 Which = static_cast<int32>(Bit.kind) % Shapes.Num();
			const UStaticMesh* Mesh = Shapes[Which]->GetStaticMesh();
			const double Native = Mesh ? FMath::Max(2.0 * Mesh->GetBounds().BoxExtent.GetMax(), 1.0) : 100.0;
			const double Size = static_cast<double>(Bit.size * FMath::Clamp(Bit.shown, 0.0f, 1.0f)) * 100.0 / Native;
			// One in three is a flat flake of the ground, dry and curled, not a lump.
			const FVector Scale = Bit.kind % 3u == 0u ? FVector(Size, Size * 0.62, Size * 0.10) : FVector(Size);
			const FQuat Turn(FVector(Bit.ax, Bit.ay, Bit.az).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector), static_cast<double>(Bit.turn));
			Placed[Which].Emplace(Turn, Origin + FVector(Bit.x, Bit.y, Bit.z) * 100.0, Scale);
		}
	}
	for (int32 I = 0; I < Shapes.Num(); ++I)
	{
		if (Shapes[I]->GetInstanceCount() == 0 && Placed[I].IsEmpty())
		{
			continue;
		}
		Shapes[I]->ClearInstances();
		Shapes[I]->AddInstances(Placed[I], false, true);
	}
}

void ULevitateSubsystem::DrawHints(const colony::ThingView* Me)
{
	const bool bSinks = Me && Me->levitation.phase == static_cast<uint8>(colony::LevitatePhase::Sink);
	const bool bEnds = Me && !bSinks && Me->levitation.left <= LevitateWarnSeconds;
	if (!Me || (HintsFor <= 0.0f && !bEnds))
	{
		return;
	}
	const ImGui::FScopedContext ScopedContext;
	const ImGuiViewport* Viewport = ScopedContext ? ImGui::GetMainViewport() : nullptr;
	if (!Viewport || Viewport->Size.x <= 0.0f || Viewport->Size.y <= 0.0f)
	{
		return;
	}
	using Rim3DKeys::GetKeyLabel;
	const FString Text = bEnds ? FString::Printf(TEXT("The flight is wearing off: %d"), FMath::Max(1, FMath::CeilToInt32(Me->levitation.left)))
							   : FString::Printf(TEXT("%s up   %s down   %s faster   %s: come down"), *GetKeyLabel(ERim3DAction::RollDash), *GetKeyLabel(ERim3DAction::Crouch),
									 *GetKeyLabel(ERim3DAction::Sprint), *Rim3DBar::KeyLabel(TEXT("ability:Flight")));
	const float Scale = ColonyHud::ViewScale(Viewport);
	const float Size = 17.0f * Scale;
	const FTCHARToUTF8 Utf8(*Text);
	ImFont* Font = ImGui::GetFont();
	ImDrawList* Draw = ImGui::GetForegroundDrawList();
	const float X = Viewport->Pos.x + (Viewport->Size.x - Font->CalcTextSizeA(Size, FLT_MAX, 0.0f, Utf8.Get()).x) * 0.5f;
	const float Y = Viewport->Pos.y + Viewport->Size.y * 0.76f;
	const int32 Shown = bEnds ? 245 : FMath::RoundToInt32(225.0f * FMath::Clamp(HintsFor, 0.0f, 1.0f));
	Draw->AddText(Font, Size, ImVec2(X + 1.5f * Scale, Y + 1.5f * Scale), IM_COL32(0, 0, 0, Shown * 4 / 5), Utf8.Get());
	Draw->AddText(Font, Size, ImVec2(X, Y), bEnds ? IM_COL32(255, 214, 150, Shown) : IM_COL32(230, 230, 230, Shown), Utf8.Get());
}

void ULevitateSubsystem::OnSimEvent(const colony::Event& Event)
{
	const USimSubsystem* Source = ListenedTo.Get();
	if (Event.type != colony::EventType::Spell || !Source || !Source->GetSim() || !Event.def.valid() || Source->GetSim()->defs().get(Event.def).text("kind", "") != "Levitation")
	{
		return;
	}
	const FString What = UTF8_TO_TCHAR(Event.message.c_str());
	const FVector At = Source->GetWorldOrigin() + FVector(Event.x, Event.y, Event.z) * 100.0;
	UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	UShooterFeelSubsystem* Feel = Protagonist && Protagonist->GetControlled() == Event.thing ? GetWorld()->GetSubsystem<UShooterFeelSubsystem>() : nullptr;
	const TCHAR* Cue = nullptr;
	float Debt = 0.0f;
	if (What == TEXT("rises"))
	{
		Cue = TEXT("Spell_FlightRise");
		if (Blast)
		{
			Blast->AddHazeRing(At + FVector(0.0, 0.0, 12.0), 18.0f, 230.0f, 0.55f, 0.55f);
			Blast->AddLiftDust(At, 70.0f, 1.0f, 0.3f, Debt);
			LevitatePress(*Blast, At, 0.65f, UBlastFxSubsystem::DustOf(*Source, Event.x, Event.y, Event.cell.level));
		}
		Floaters.FindOrAdd(static_cast<uint32>(entt::to_integral(Event.thing))).Gust = 1.0f;
		if (Feel)
		{
			Feel->AddShake(0.22f, 0.30f, 11.0f);
		}
	}
	else if (What == TEXT("warns"))
	{
		Cue = TEXT("Spell_FlightWarn");
	}
	else if (What == TEXT("sinks"))
	{
		Cue = TEXT("Spell_FlightSink");
	}
	else if (What == TEXT("lands"))
	{
		Cue = TEXT("Spell_FlightLand");
		if (Blast)
		{
			Blast->AddHazeRing(At + FVector(0.0, 0.0, 8.0), 20.0f, 130.0f, 0.40f, 0.30f);
			LevitatePress(*Blast, At, 0.40f, UBlastFxSubsystem::DustOf(*Source, Event.x, Event.y, Event.cell.level));
		}
		Floaters.FindOrAdd(static_cast<uint32>(entt::to_integral(Event.thing))).Gust = 0.6f;
	}
	else if (What == TEXT("falls"))
	{
		Cue = TEXT("Spell_Fizzle");
	}
	else if (What == TEXT("bumps") && Feel)
	{
		Feel->AddShake(FMath::Clamp(Event.amount * 0.06f, 0.1f, 0.6f), 0.18f, 18.0f);
	}
	if (Cue)
	{
		if (USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>())
		{
			Sounds->PlayCue(Cue, At);
		}
	}
}
