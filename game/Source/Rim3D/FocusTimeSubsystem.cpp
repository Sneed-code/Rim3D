#include "FocusTimeSubsystem.h"

#include "Components/PostProcessComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "Misc/App.h"

#include <imgui.h>

#include "ActionBar.h"
#include "ColonyHudStyle.h"
#include "ColonyHudSubsystem.h"
#include "InsectLairSubsystem.h"
#include "KeyBindings.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"
#include "SlowTime.h"
#include "SoundSubsystem.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

#include <string>
#include <utility>

namespace
{
	constexpr float FocusTimeFadeIn = 0.12f;   // own seconds the look takes to come
	constexpr float FocusTimeFadeOut = 0.30f;
	constexpr float FocusTimeBeatEvery = 0.85f;

	/** Text with a dark edge, its middle at `At`. */
	void FocusTimeText(ImDrawList* Draw, const FString& Value, float Size, const ImVec2& At, ImU32 Color)
	{
		const FTCHARToUTF8 Utf8(*Value);
		const char* End = Utf8.Get() + Utf8.Length();
		ImFont* Font = ImGui::GetFont();
		const ImVec2 Room = Font->CalcTextSizeA(Size, FLT_MAX, 0.0f, Utf8.Get(), End);
		const ImVec2 From(At.x - Room.x * 0.5f, At.y - Room.y * 0.5f);
		Draw->AddText(Font, Size, ImVec2(From.x + 1.5f, From.y + 1.5f), IM_COL32(0, 0, 0, 215), Utf8.Get(), End);
		Draw->AddText(Font, Size, From, Color, Utf8.Get(), End);
	}
}

bool UFocusTimeSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UFocusTimeSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFocusTimeSubsystem, STATGROUP_Tickables);
}

void UFocusTimeSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Bridge = Collection.InitializeDependency<USimSubsystem>();
}

void UFocusTimeSubsystem::Deinitialize()
{
	Rim3DSlowTime::Set(GetWorld(), TEXT("Focus"), 1.0f);
	if (Holder)
	{
		Holder->Destroy();
	}
	Holder = nullptr;
	Picture = nullptr;
	Super::Deinitialize();
}

const colony::TalentMoveView* UFocusTimeSubsystem::FindMove() const
{
	const USimSubsystem* Source = Bridge.Get();
	const UProtagonistSubsystem* Protagonist = GetWorld() ? GetWorld()->GetSubsystem<UProtagonistSubsystem>() : nullptr;
	if (!Source || !Source->GetSim() || !Protagonist || !Protagonist->IsDirectMode())
	{
		return nullptr;
	}
	for (const colony::TalentView& Talents : Source->GetCurrentSnapshot().talents)
	{
		if (Talents.pawn != Protagonist->GetControlled())
		{
			continue;
		}
		for (const colony::TalentMoveView& Move : Talents.moves)
		{
			if (Move.toggle)
			{
				return &Move;
			}
		}
	}
	return nullptr;
}

bool UFocusTimeSubsystem::IsAimingRanged() const
{
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const AProtagonistPawn* Body = Protagonist && Protagonist->IsDirectMode() ? Protagonist->GetBody() : nullptr;
	return Body && Body->IsAimHeld();
}

void UFocusTimeSubsystem::SendEnd()
{
	USimSubsystem* Source = Bridge.Get();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const colony::TalentMoveView* Move = FindMove();
	bLettingGo = true;
	if (Source && Protagonist && Move)
	{
		colony::AbilityCommand Command;
		Command.action = colony::AbilityAction::EndMove;
		Command.pawn = Protagonist->GetControlled();
		Command.key = Source->GetSim()->defs().get(Move->talent).defName();
		Source->Submit(std::move(Command));
	}
}

bool UFocusTimeSubsystem::Toggle()
{
	USimSubsystem* Source = Bridge.Get();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const colony::TalentMoveView* Move = FindMove();
	if (!Source || !Protagonist || !Move)
	{
		return false;
	}
	if (Move->on)
	{
		if (!bLettingGo)
		{
			SendEnd();
		}
		return true;
	}
	if (!IsAimingRanged())
	{
		Note = TEXT("Aim a gun or a bow first");
		NoteFor = 1.8f;
		return false;
	}
	bLettingGo = false;
	Source->Submit(colony::UseTalentMoveCommand{Protagonist->GetControlled(), Source->GetSim()->defs().get(Move->talent).defName()});
	return true;
}

void UFocusTimeSubsystem::PlayMine(const TCHAR* Cue) const
{
	if (USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>())
	{
		Sounds->PlayCue(Cue, FVector::ZeroVector, true);
	}
}

void UFocusTimeSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	USimSubsystem* Source = Bridge.Get();
	const float OwnDelta = FMath::Min(static_cast<float>(FApp::GetDeltaTime()), 0.1f);
	const colony::TalentMoveView* Move = FindMove();
	if (Move && !Rim3DKeys::AreGameKeysBlocked())
	{
		const APlayerController* PC = GetWorld()->GetFirstPlayerController();
		const std::string Name = Source->GetSim()->defs().get(Move->talent).defName();
		if (PC && Rim3DKeys::WasPressed(PC, Rim3DBar::ActionOf(FString(TEXT("talent:")) + UTF8_TO_TCHAR(Name.c_str()))))
		{
			Toggle();
		}
	}
	const bool bSimOn = Move && Move->on;
	if (bSimOn && !bLettingGo && !IsAimingRanged())
	{
		SendEnd();
	}
	bLettingGo = bLettingGo && bSimOn;
	const bool bOn = bSimOn && !bLettingGo;
	Rim3DSlowTime::Set(GetWorld(), TEXT("Focus"), bOn ? Move->worldSpeed : 1.0f);
	if (bOn != bShownOn)
	{
		bShownOn = bOn;
		BeatIn = FocusTimeBeatEvery * 0.6f;
		(bOn ? Stats.Started : Stats.Ended) += 1;
		if (!bOn)
		{
			PlayMine(TEXT("Focus_Out"));  // (it comes on with the sim's TalentMoveUsed)
		}
	}
	const bool bRuns = Source && Source->GetSpeed() > 0;
	if (bOn && bRuns)
	{
		++Stats.SlowFrames;
		BeatIn -= OwnDelta;
		if (BeatIn <= 0.0f)
		{
			BeatIn += FocusTimeBeatEvery;
			PlayMine(TEXT("Focus_Beat"));
		}
	}
	NoteFor = FMath::Max(0.0f, NoteFor - OwnDelta);
	Show(OwnDelta);
	const UColonyHudSubsystem* Hud = GetWorld()->GetSubsystem<UColonyHudSubsystem>();
	if (Move && !(Hud && Hud->IsMainMenuOpen()) && !Rim3DKeys::AreGameKeysBlocked())
	{
		DrawMeter(*Move);
	}
}

void UFocusTimeSubsystem::Show(float OwnDelta)
{
	Strength = FMath::FInterpConstantTo(Strength, bShownOn ? 1.0f : 0.0f, OwnDelta, 1.0f / (bShownOn ? FocusTimeFadeIn : FocusTimeFadeOut));
	if (Strength > 0.001f && !Holder)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
		if (!Holder)
		{
			return;
		}
		// Over the sky's own grade (priority 5), under night vision (20). The middle, where you aim, stays as clear as it was.
		UInsectLairSubsystem::KeepWithLair(Holder);
		Picture = NewObject<UPostProcessComponent>(Holder);
		Picture->bUnbound = true;
		Picture->Priority = 15.0f;
		FPostProcessSettings& P = Picture->Settings;
		P.bOverride_ColorSaturation = true;
		P.ColorSaturation = FVector4(0.62, 0.62, 0.62, 1.0);
		P.bOverride_ColorContrast = true;
		P.ColorContrast = FVector4(1.07, 1.07, 1.07, 1.0);
		P.bOverride_VignetteIntensity = true;
		P.VignetteIntensity = 0.95f;
		P.bOverride_SceneFringeIntensity = true;
		P.SceneFringeIntensity = 1.2f;  // only shows towards the edges
		Holder->SetRootComponent(Picture);
		Picture->RegisterComponent();
	}
	if (Picture)
	{
		Picture->bEnabled = Strength > 0.001f;
		Picture->BlendWeight = FMath::SmoothStep(0.0f, 1.0f, Strength);
	}
}

void UFocusTimeSubsystem::DrawMeter(const colony::TalentMoveView& Move) const
{
	const bool bMeter = bShownOn || (Move.charge < 0.999f && IsAimingRanged());
	if (!bMeter && NoteFor <= 0.0f)
	{
		return;
	}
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
	ImDrawList* Draw = ImGui::GetForegroundDrawList();
	const ImVec2 Middle(Viewport->Pos.x + Viewport->Size.x * 0.5f, Viewport->Pos.y + Viewport->Size.y * 0.5f);
	if (bMeter)
	{
		// It shrinks towards the middle, under the crosshair. Fainter while it fills again.
		const float Half = 62.0f * Scale;
		const float Full = FMath::Clamp(Move.charge, 0.0f, 1.0f) * Half;
		const float Y = Middle.y + 74.0f * Scale;
		const float High = 3.0f * Scale;
		const int32 Alpha = bShownOn ? 235 : 120;
		Draw->AddRectFilled(ImVec2(Middle.x - Half - Scale, Y - Scale), ImVec2(Middle.x + Half + Scale, Y + High + Scale), IM_COL32(6, 10, 9, Alpha * 6 / 10), 2.0f * Scale);
		Draw->AddRectFilled(ImVec2(Middle.x - Full, Y), ImVec2(Middle.x + Full, Y + High), bShownOn && Move.charge < 0.25f ? IM_COL32(255, 96, 70, Alpha) : IM_COL32(236, 232, 214, Alpha), 1.5f * Scale);
	}
	if (NoteFor > 0.0f)
	{
		ImVec4 Color = ColonyHud::Ember();
		Color.w = FMath::Clamp(NoteFor * 2.0f, 0.0f, 1.0f);
		FocusTimeText(Draw, Note, 18.0f * Scale, ImVec2(Middle.x, Middle.y + 118.0f * Scale), ImGui::GetColorU32(Color));
	}
}
