#include "GliderSubsystem.h"

#include "Algo/AnyOf.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include <imgui.h>

#include "ColonyHudStyle.h"
#include "ColonyHudSubsystem.h"
#include "FlyModeSubsystem.h"
#include "KeyBindings.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"
#include "SoundSubsystem.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Glide.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

namespace
{
	constexpr float GliderHoldSeconds = 0.18f;    // a tap is still a tap
	constexpr double GliderHintSeconds = 9.0;
	constexpr double GliderEarCm = 6000.0;
	constexpr int32 GliderHeardMost = 5;
	constexpr float GliderAirLoud = 14.0f;        // metres a second at which the air going by is at its loudest

	FString GliderFile()
	{
		return FPaths::ProjectSavedDir() / TEXT("GliderTuning.txt");
	}

	bool GliderUsesFile()
	{
		return !FString(FCommandLine::Get()).Contains(TEXT("-SmokeTest="));
	}

	bool GliderInAir(const colony::ThingView& View)
	{
		return View.gliding.on || View.thrown || View.traverse.kind == colony::TraverseKind::Drop || View.traverse.kind == colony::TraverseKind::Leap ||
			View.traverse.kind == colony::TraverseKind::Jet;
	}
}

bool UGliderSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UGliderSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGliderSubsystem, STATGROUP_Tickables);
}

void UGliderSubsystem::Deinitialize()
{
	if (USimSubsystem* Old = ListenedTo.Get())
	{
		Old->OnBeforeStep.Remove(StepHandle);
	}
	Super::Deinitialize();
}

USimSubsystem* UGliderSubsystem::GetBridge() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetSubsystem<USimSubsystem>() : nullptr;
}

const colony::ThingView* UGliderSubsystem::Mine(const USimSubsystem& Bridge) const
{
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	if (!Protagonist || !Protagonist->IsDirectMode() || !Protagonist->GetBody())
	{
		return nullptr;
	}
	const colony::ThingView* View = Bridge.GetCurrentSnapshot().find(Protagonist->GetControlled());
	return View && !View->dead && !View->downed ? View : nullptr;
}

void UGliderSubsystem::ListenTo(USimSubsystem& Bridge)
{
	if (ListenedTo.Get() == &Bridge)
	{
		return;
	}
	ListenedTo = &Bridge;
	StepHandle = Bridge.OnBeforeStep.AddUObject(this, &UGliderSubsystem::OnBeforeStep);
}

void UGliderSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	USimSubsystem* Bridge = GetBridge();
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!Bridge || !Bridge->GetSim() || !PC || Bridge->IsTitleBackdrop())
	{
		return;
	}
	ListenTo(*Bridge);
	if (Bridge->GetSimGeneration() != Generation)
	{
		Generation = Bridge->GetSimGeneration();
		KeyHeld = -1.0f;
		bSteering = false;
		WasOpen.Reset();
		DragKey.clear();
		SaveAfterStep = -1;
		LoadTuning(*Bridge);
	}
	if (SaveAfterStep >= 0 && static_cast<int64>(Bridge->GetSteps()) > SaveAfterStep)
	{
		SaveAfterStep = -1;
		SaveTuning();
	}
	const UColonyHudSubsystem* Hud = GetWorld()->GetSubsystem<UColonyHudSubsystem>();
	const bool bMenu = (Hud && (Hud->IsMainMenuOpen() || Hud->IsGameMenuBusy())) || Rim3DKeys::AreGameKeysBlocked() || UFlyModeSubsystem::IsFlying(GetWorld());
	const colony::ThingView* Me = Mine(*Bridge);
	if (!bMenu && Bridge->GetSpeed() != 0)
	{
		ReadKeys(*PC, Me, DeltaTime);
	}
	else
	{
		KeyHeld = -1.0f;
		if (!bScripted)
		{
			Way = FVector2D::ZeroVector;
			Lean = 0.0f;
		}
	}
	PlaySounds(*Bridge, *PC);
	if (!bMenu)
	{
		DrawHints(*Bridge, Me);
	}
}

bool UGliderSubsystem::PullOrFold()
{
	USimSubsystem* Bridge = GetBridge();
	const colony::ThingView* Me = Bridge && Bridge->GetSim() ? Mine(*Bridge) : nullptr;
	if (!Me || !GliderInAir(*Me) || Bridge->GetSim()->glide().gliderOf(Me->id) == colony::kNoEntity)
	{
		return false;
	}
	colony::GliderCommand Command;
	Command.action = Me->gliding.on && Me->gliding.open > 0.0f ? colony::GliderAction::Fold : colony::GliderAction::Open;
	Command.pawn = Me->id;
	Bridge->Submit(std::move(Command));
	return true;
}

void UGliderSubsystem::ReadKeys(const APlayerController& PC, const colony::ThingView* Me, float DeltaTime)
{
	// A press on the ground is a dive (UFightSubsystem): it has to be pressed again in the air.
	const bool bAir = Me && GliderInAir(*Me);
	if (!bAir)
	{
		KeyHeld = -1.0f;
	}
	else if (Rim3DKeys::WasPressed(&PC, ERim3DAction::RollDash))
	{
		KeyHeld = 0.0f;
	}
	else if (KeyHeld >= 0.0f)
	{
		KeyHeld = Rim3DKeys::IsDown(&PC, ERim3DAction::RollDash) ? KeyHeld + FMath::Min(DeltaTime, 0.1f) : -1.0f;
		if (KeyHeld >= GliderHoldSeconds)
		{
			KeyHeld = -1.0f;  // once for each hold
			PullOrFold();
		}
	}

	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const AProtagonistPawn* Body = Protagonist ? Protagonist->GetBody() : nullptr;
	if (!Me || !Me->gliding.on || !Body)
	{
		Way = FVector2D::ZeroVector;
		Lean = 0.0f;
		return;
	}
	const auto Axis = [&PC](ERim3DAction Plus, ERim3DAction Minus)
	{
		return (Rim3DKeys::IsDown(&PC, Plus) ? 1.0 : 0.0) - (Rim3DKeys::IsDown(&PC, Minus) ? 1.0 : 0.0);
	};
	FVector2D Input = bScripted ? ScriptedWay : FVector2D(Axis(ERim3DAction::MoveRight, ERim3DAction::MoveLeft), Axis(ERim3DAction::MoveForward, ERim3DAction::MoveBack));
	Lean = bScripted ? ScriptedLean : (Rim3DKeys::IsDown(&PC, ERim3DAction::Sprint) ? 1.0f : (Input.Y < 0.0 ? -1.0f : 0.0f));
	// Pulling back brakes; it never turns round to fly at the camera.
	Input.Y = FMath::Max(Input.Y, 0.0);
	const double Yaw = FMath::DegreesToRadians(static_cast<double>(Body->GetYaw()));
	const FVector2D Ahead(FMath::Cos(Yaw), FMath::Sin(Yaw));
	const FVector2D Side(-Ahead.Y, Ahead.X);
	Way = (Ahead * Input.Y + Side * Input.X).GetSafeNormal();
}

void UGliderSubsystem::OnBeforeStep()
{
	USimSubsystem* Bridge = ListenedTo.Get();
	const colony::ThingView* Me = Bridge && Bridge->GetSim() && GetWorld() ? Mine(*Bridge) : nullptr;
	if (!Me || !Me->gliding.on)
	{
		bSteering = false;
		return;
	}
	// Only what has changed, so a replay isn't filled with the same words.
	if (bSteering && FVector2D::DistSquared(Way, SentWay) < 0.0004 && FMath::IsNearlyEqual(Lean, SentLean, 0.01f))
	{
		return;
	}
	bSteering = true;
	SentWay = Way;
	SentLean = Lean;
	colony::GliderCommand Command;
	Command.action = colony::GliderAction::Steer;
	Command.pawn = Me->id;
	Command.x = static_cast<float>(Way.X);
	Command.y = static_cast<float>(Way.Y);
	Command.value = Lean;
	Bridge->Submit(std::move(Command));
}

void UGliderSubsystem::PlaySounds(const USimSubsystem& Bridge, const APlayerController& PC)
{
	Heard = 0;
	USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>();
	const APlayerCameraManager* Camera = PC.PlayerCameraManager;
	if (!Sounds || !Camera)
	{
		return;
	}
	const FVector Ear = Camera->GetCameraLocation();
	TSet<uint32> Open;
	for (const colony::ThingView& View : Bridge.GetCurrentSnapshot().things)
	{
		FVector At;
		if (!View.gliding.on || View.gliding.open <= 0.0f || !Bridge.GetBlendedLocation(View.id, At))
		{
			continue;
		}
		const uint32 Id = static_cast<uint32>(entt::to_integral(View.id));
		Open.Add(Id);
		At.Z += 220.0;
		if (FVector::DistSquared(Ear, At) > FMath::Square(GliderEarCm))
		{
			continue;
		}
		if (!WasOpen.Contains(Id) && View.gliding.phase == static_cast<uint8>(colony::GlidePhase::Opening))
		{
			Sounds->PlayCue(TEXT("Glide_Open"), At);
		}
		if (Bridge.GetSpeed() == 0 || Heard >= GliderHeardMost)
		{
			continue;
		}
		++Heard;
		const float Fast = FMath::Clamp(FMath::Sqrt(FMath::Square(View.gliding.air) + FMath::Square(View.gliding.vz)) / GliderAirLoud, 0.15f, 1.0f);
		const uint64 Key = (0x47Cull << 48) | (static_cast<uint64>(Id) << 1);
		Sounds->HoldLoop(TEXT("Glide_Air"), Key, At, Fast);
		// The cloth: slack while it fills and when it is torn, a low flutter otherwise.
		Sounds->HoldLoop(TEXT("Glide_Cloth"), Key | 1ull, At, FMath::Clamp(0.2f + 0.5f * Fast + View.gliding.torn + (1.0f - View.gliding.open), 0.0f, 1.0f));
	}
	WasOpen = MoveTemp(Open);
}

void UGliderSubsystem::DrawHints(const USimSubsystem& Bridge, const colony::ThingView* Me)
{
	const bool bOpen = Me && Me->gliding.on && Me->gliding.open > 0.0f;
	if (bOpen && !bHintOpen)
	{
		HintsUntil = FPlatformTime::Seconds() + GliderHintSeconds;
	}
	bHintOpen = bOpen;
	if (!Me || !GliderInAir(*Me))
	{
		return;
	}
	const colony::GlideSystem& Glide = Bridge.GetSim()->glide();
	const colony::Entity Item = Glide.gliderOf(Me->id);
	if (Item == colony::kNoEntity)
	{
		return;
	}
	FVector Feet;
	if (!Bridge.GetBlendedLocation(Me->id, Feet))
	{
		return;
	}
	const FVector Local = (Feet - Bridge.GetWorldOrigin()) / 100.0;
	const float X = static_cast<float>(Local.X);
	const float Y = static_cast<float>(Local.Y);
	const float Height = static_cast<float>(Local.Z) - Glide.solidUnder(X, Y, static_cast<float>(Local.Z) + 0.3f);
	const float NeedM = Glide.rules().minOpenM;
	if (!bOpen && Height < NeedM)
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
	float LineY = Viewport->Pos.y + Viewport->Size.y * 0.74f;
	const auto Line = [&](const FString& Text, ImU32 Color)
	{
		const FTCHARToUTF8 Utf8(*Text);
		ImDrawList* Draw = ImGui::GetForegroundDrawList();
		const float LineX = Viewport->Pos.x + (Viewport->Size.x - ImGui::GetFont()->CalcTextSizeA(Size, FLT_MAX, 0.0f, Utf8.Get()).x) * 0.5f;
		Draw->AddText(ImGui::GetFont(), Size, ImVec2(LineX + 1.5f * Scale, LineY + 1.5f * Scale), IM_COL32(0, 0, 0, 200), Utf8.Get());
		Draw->AddText(ImGui::GetFont(), Size, ImVec2(LineX, LineY), Color, Utf8.Get());
		LineY += Size * 1.35f;
	};
	using Rim3DKeys::GetKeyLabel;
	const FString Name = Bridge.GetDefs() && Me->gliding.def.valid() ? FString(UTF8_TO_TCHAR(Bridge.GetDefs()->get(Me->gliding.def).label().c_str())) : FString(TEXT("glider"));
	if (!bOpen)
	{
		Line(FString::Printf(TEXT("Hold %s: %s"), *GetKeyLabel(ERim3DAction::RollDash), *Name), IM_COL32(255, 235, 170, 245));
		return;
	}
	const colony::WindHere Wind = Glide.windAt(X, Y, static_cast<float>(Local.Z));
	const double Ground = FMath::Sqrt(FMath::Square(static_cast<double>(Me->gliding.vx)) + FMath::Square(static_cast<double>(Me->gliding.vy)));
	const double Blow = FMath::Sqrt(FMath::Square(static_cast<double>(Wind.x)) + FMath::Square(static_cast<double>(Wind.y)));
	FString Text = FString::Printf(TEXT("%d km/h   %d m up"), FMath::RoundToInt32(Ground * 3.6), FMath::RoundToInt32(FMath::Max(Height, 0.0f)));
	if (Blow > 0.8)
	{
		// Where it blows from, as the glider points.
		const double Off = FMath::FindDeltaAngleRadians(static_cast<double>(Me->gliding.yaw), FMath::Atan2(static_cast<double>(Wind.y), static_cast<double>(Wind.x)));
		const TCHAR* From = FMath::Abs(Off) < UE_DOUBLE_PI * 0.25 ? TEXT("behind") : FMath::Abs(Off) > UE_DOUBLE_PI * 0.75 ? TEXT("ahead") : Off > 0.0 ? TEXT("the left") : TEXT("the right");
		Text += FString::Printf(TEXT("   wind %d km/h from %s"), FMath::RoundToInt32(Blow * 3.6), From);
	}
	if (Wind.z > 0.5f)
	{
		Text += TEXT("   rising air");
	}
	Line(Text, IM_COL32(255, 255, 255, 225));
	if (FPlatformTime::Seconds() < HintsUntil)
	{
		Line(FString::Printf(TEXT("%s %s %s steer   %s brake   hold %s: dive   hold %s: fold it"), *GetKeyLabel(ERim3DAction::MoveForward), *GetKeyLabel(ERim3DAction::MoveLeft),
			*GetKeyLabel(ERim3DAction::MoveRight), *GetKeyLabel(ERim3DAction::MoveBack), *GetKeyLabel(ERim3DAction::Sprint), *GetKeyLabel(ERim3DAction::RollDash)), IM_COL32(225, 225, 225, 215));
	}
}

// ---- The settings -----------------------------------------------------------------------------

void UGliderSubsystem::LoadTuning(USimSubsystem& Bridge)
{
	FString Text;
	if (!GliderUsesFile() || !FFileHelper::LoadFileToString(Text, *GliderFile()))
	{
		return;
	}
	// Your settings go for every game: whatever the save had is put back first.
	const colony::GlideSystem& Glide = Bridge.GetSim()->glide();
	colony::GliderCommand Clear;
	Clear.action = colony::GliderAction::Tune;
	Bridge.Submit(std::move(Clear));
	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines);
	for (const FString& Each : Lines)
	{
		FString Key;
		FString Value;
		if (!Each.Split(TEXT("="), &Key, &Value))
		{
			continue;
		}
		const std::string Name = TCHAR_TO_UTF8(*Key.TrimStartAndEnd());
		for (const colony::GlideKnob& Knob : colony::GlideSystem::knobs())
		{
			if (Name == Knob.key && !FMath::IsNearlyEqual(FCString::Atof(*Value), Glide.usual(Name)))
			{
				colony::GliderCommand Command;
				Command.action = colony::GliderAction::Tune;
				Command.key = Name;
				Command.value = FMath::Clamp(FCString::Atof(*Value), Knob.low, Knob.high);
				Bridge.Submit(std::move(Command));
			}
		}
	}
}

void UGliderSubsystem::SaveTuning() const
{
	const USimSubsystem* Bridge = GetBridge();
	if (!GliderUsesFile() || !Bridge || !Bridge->GetSim())
	{
		return;
	}
	FString Text;
	for (const colony::GlideTune& Each : Bridge->GetSim()->glide().tunes())
	{
		Text += FString::Printf(TEXT("%s=%g\n"), UTF8_TO_TCHAR(Each.key.c_str()), Each.value);
	}
	if (!FFileHelper::SaveStringToFile(Text, *GliderFile()))
	{
		UE_LOG(LogTemp, Warning, TEXT("Cannot write %s: the glider settings count for this game only"), *GliderFile());
	}
}

bool UGliderSubsystem::SetKnob(const std::string& Key, float Value)
{
	USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim())
	{
		return false;
	}
	const bool bKnown = Key.empty() || Algo::AnyOf(colony::GlideSystem::knobs(), [&Key](const colony::GlideKnob& Knob) { return Key == Knob.key; });
	if (!bKnown)
	{
		return false;
	}
	colony::GliderCommand Command;
	Command.action = colony::GliderAction::Tune;
	Command.key = Key;
	Command.value = Value;
	const int64 Asked = static_cast<int64>(Bridge->GetSteps());
	Bridge->Submit(std::move(Command));
	if (Bridge->GetSpeed() == 0)
	{
		Bridge->StepOnce();
	}
	SaveAfterStep = Asked;  // once the sim has taken it (Tick)
	return true;
}

void UGliderSubsystem::ResetAll()
{
	SetKnob(std::string(), 0.0f);
}

void UGliderSubsystem::DrawKnob(USimSubsystem& Bridge, const colony::GlideKnob& Knob, float Width)
{
	const colony::GlideSystem& Glide = Bridge.GetSim()->glide();
	const float Usual = Glide.usual(Knob.key);
	const float Value = Glide.knob(Knob.key);
	const bool bChanged = !FMath::IsNearlyEqual(Value, Usual, 0.001f);
	ImGui::PushID(Knob.key);
	ImGui::PushStyleColor(ImGuiCol_Text, bChanged ? ColonyHud::Ember() : ColonyHud::TextMain());
	ImGui::TextUnformatted(Knob.label);
	ImGui::PopStyleColor();
	ColonyHud::Tip(UTF8_TO_TCHAR(Knob.help));
	float Now = DragKey == Knob.key ? DragValue : Value;
	const std::string Format = std::string(Knob.step < 0.1f ? "%.2f " : Knob.step < 1.0f ? "%.1f " : "%.0f ") + (std::string(Knob.unit) == "%" ? "%%" : Knob.unit);
	ImGui::SetNextItemWidth(Width * 0.72f);
	if (ImGui::SliderFloat("##value", &Now, Knob.low, Knob.high, Format.c_str(), ImGuiSliderFlags_AlwaysClamp))
	{
		DragKey = Knob.key;
		DragValue = FMath::Clamp(FMath::GridSnap(Now, Knob.step), Knob.low, Knob.high);
	}
	if (ImGui::IsItemDeactivatedAfterEdit() && DragKey == Knob.key)
	{
		DragKey.clear();
		SetKnob(Knob.key, DragValue);
	}
	if (bChanged)
	{
		ImGui::SameLine();
		if (ImGui::SmallButton("Normal"))
		{
			SetKnob(Knob.key, Usual);
		}
	}
	ImGui::PopID();
	++Rows;
}

bool UGliderSubsystem::DrawSettings(USimSubsystem& Bridge, float Width)
{
	Rows = 0;
	if (!Bridge.GetSim())
	{
		return false;
	}
	bool bClose = false;
	// A jump to try each kind: a new one in the bag, and up you go.
	const colony::Entity Me = Bridge.GetSim()->controlledPawn();
	ColonyHud::TextColored(ColonyHud::TextDim(), Me != colony::kNoEntity ? TEXT("Try one from 100 m up:") : TEXT("Take over a pawn to try one from 100 m up"));
	ImGui::BeginDisabled(Me == colony::kNoEntity);
	int32 Column = 0;
	for (const colony::DefId Id : Bridge.GetSim()->defs().idsOfKind("Things"))
	{
		if (!Bridge.GetSim()->glide().isGlider(Id))
		{
			continue;
		}
		if (Column++ % 2 != 0)
		{
			ImGui::SameLine();
		}
		const colony::Def& Kind = Bridge.GetSim()->defs().get(Id);
		if (ImGui::Button((Kind.label() + "##try").c_str(), ImVec2(Width * 0.48f, 0.0f)))
		{
			colony::GliderCommand Command;
			Command.action = colony::GliderAction::Jump;
			Command.pawn = Me;
			Command.value = 100.0f;
			Command.key = Kind.defName();
			Bridge.Submit(std::move(Command));
			bClose = true;
		}
	}
	ImGui::EndDisabled();
	ImGui::Separator();
	for (const colony::GlideKnob& Knob : colony::GlideSystem::knobs())
	{
		DrawKnob(Bridge, Knob, Width);
	}
	if (ImGui::Button("All back to normal"))
	{
		ResetAll();
	}
	return bClose;
}
