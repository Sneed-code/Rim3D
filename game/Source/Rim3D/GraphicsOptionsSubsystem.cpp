#include "GraphicsOptionsSubsystem.h"

#include "HAL/IConsoleManager.h"
#include "Misc/CoreDelegates.h"
#include "Misc/ConfigCacheIni.h"
#include "Modules/ModuleManager.h"
#include "RenderUtils.h"
#include "Scalability.h"

#include "ColonyHudStyle.h"
#include "HarpyArt.h"
#include "LifelikePeople.h"
#include "SkinDetailSubsystem.h"
#include "ToneLook.h"

#include <imgui.h>

DEFINE_LOG_CATEGORY_STATIC(LogGfxOptions, Log, All);

namespace
{
	const TCHAR* const GfxConfigSection = TEXT("Rim3D.Graphics");

	TAutoConsoleVariable<int32> GGfxRayTracing(
		TEXT("Gfx.RayTracing"), 1,
		TEXT("1 lights the world with hardware ray tracing (Lumen on the RTX cores), 0 with Lumen's software tracing (the fallback)."), ECVF_Default);
	TAutoConsoleVariable<int32> GGfxBouncedLight(
		TEXT("Gfx.BouncedLight"), 1,
		TEXT("1 lights the world with Unreal's Lumen: global illumination and reflections (quality High or Epic); 0 without, faster and flatter."), ECVF_Default);
	TAutoConsoleVariable<int32> GGfxUpscaler(
		TEXT("Gfx.Upscaler"), 0, TEXT("0 Unreal's TSR (the default: the game is held back by the processor, not the graphics card), 1 NVIDIA DLSS (falls back to TSR when the plugin or card can't)."), ECVF_Default);
	TAutoConsoleVariable<int32> GGfxResolution(
		TEXT("Gfx.Resolution"), -1,
		TEXT("Render resolution: 0 Native, 1 Quality (67%), 2 Balanced (58%), 3 Performance (50%), 4 Ultra performance (33%); -1 picks Quality with DLSS and Native with TSR."),
		ECVF_Default);
	TAutoConsoleVariable<int32> GGfxFrameGeneration(
		TEXT("Gfx.FrameGeneration"), 0, TEXT("1 turns on DLSS frame generation (smoother, a little more input lag; RTX 40 and 50 cards)."), ECVF_Default);
	TAutoConsoleVariable<int32> GGfxRayReconstruction(
		TEXT("Gfx.RayReconstruction"), 0, TEXT("1 lets DLSS ray reconstruction clean up the ray-traced light (sharper, costs some speed; DLSS only)."), ECVF_Default);

	struct FGfxResolutionStep
	{
		const char* Name;
		float Percent;
	};
	// NVIDIA's standard DLSS scales; TSR uses the same steps.
	const FGfxResolutionStep GfxResolutionSteps[] = {
		{"Native (100%)", 100.0f},
		{"Quality (67%)", 66.7f},
		{"Balanced (58%)", 58.0f},
		{"Performance (50%)", 50.0f},
		{"Ultra performance (33%)", 33.3f},
	};
	constexpr int32 GfxResolutionStepCount = UE_ARRAY_COUNT(GfxResolutionSteps);

	// The tropical sky's parts (docs/design/tropical-sky.md): each Off, Low or High.
	struct FGfxSkyPart
	{
		const char* Label;
		const TCHAR* Variable;
		const char* Help;
	};
	const FGfxSkyPart GfxSkyParts[] = {
		{"Storm clouds", TEXT("Sky.Storms"), "towering storms you see coming, lit by their lightning; Off is the plain clouds"},
		{"Light through trees", TEXT("Sky.LightShafts"), "sun shafts under the jungle canopy (needs overall quality High)"},
		{"Mist and haze", TEXT("Sky.Mist"), "morning mist and steam after rain; almost free"},
	};

	struct FGfxPictureSlider
	{
		const char* Label;
		const TCHAR* Variable;
	};
	const FGfxPictureSlider GfxPictureSliders[] = {
		{"Brightness##Gfx", TEXT("Look.Brightness")},
		{"Contrast##Gfx", TEXT("Look.Contrast")},
		{"Colour strength##Gfx", TEXT("Look.Colour")},
	};

	// The settings the Settings window keeps, with the console variable each one lives in.
	const TCHAR* const GfxSavedVariables[] = {
		TEXT("Sky.Storms"), TEXT("Sky.LightShafts"), TEXT("Sky.Mist"),
		ToneLook::Variable, ToneLook::BrightnessVariable, ToneLook::ContrastVariable, ToneLook::ColourVariable,
		TEXT("Look.Quality"), TEXT("Look.FineLight"), TEXT("Gfx.RayTracing"), TEXT("Gfx.BouncedLight"), TEXT("Gfx.Upscaler"), TEXT("Gfx.Resolution"), TEXT("Gfx.FrameGeneration"), TEXT("Gfx.RayReconstruction"),
		TEXT("Sky.GasGiant"), TEXT("Look.DarkSight"), TEXT("Look.TimeStopGrey"), TEXT("Look.Caustics"), TEXT("Look.CausticStrength"), TEXT("Pawns.FarBodiesSlow"), SkinDetailVariable, LifelikeVariable, SoftFlightVariable, TEXT("Pawns.BodyBuilds"), TEXT("Pawns.RaceLooks"),
		TEXT("Gfx.SmoothGround"), TEXT("Gfx.GroundDetail"), TEXT("Gfx.Puddles"), TEXT("Gfx.MudTracks"), TEXT("Gfx.GroundCover"), TEXT("Gfx.RainHaze"), TEXT("Gfx.BaseWear"), TEXT("Gfx.SurfaceDetail"), TEXT("Gfx.Cloth"), TEXT("Gfx.ClothWorn"),
	};

	// The wet muddy ground's parts (docs/design/ground-surface.md): each Off, Low or High, its console variable, its
	// default (High: what sneed's PC was tested at), and what Low and High mean.
	struct FGfxGroundPart
	{
		const char* Label;
		const TCHAR* Variable;
		int32 Default;
		const char* Help;
	};
	const FGfxGroundPart GfxGroundParts[] = {
		{"Smooth ground", TEXT("Gfx.SmoothGround"), 2, "the land's curves drawn finely near you; Low only half as far; Off leaves corners a metre apart"},
		{"Ground detail", TEXT("Gfx.GroundDetail"), 2, "scanned mud on muddy and worn ground; High adds real depth to mud and ruts up close"},
		{"Puddles", TEXT("Gfx.Puddles"), 2, "rain fills hollows and ruts, they dry after; High adds rain rings on the water"},
		{"Mud tracks", TEXT("Gfx.MudTracks"), 2, "walking wears muddy paths into the ground; High updates every second, Low every 4"},
		{"Ground cover", TEXT("Gfx.GroundCover"), 2, "grass tufts, weeds and dead leaves; Low is half as many (rebuilds the ground)"},
		{"Rain haze", TEXT("Gfx.RainHaze"), 2, "grey haze in rain and low mist over wet ground"},
		{"Surface detail", TEXT("Gfx.SurfaceDetail"), 2, "grain, dents, seams, screws and nails on what you build, from new; Low leaves out the small dents"},
		{"Base wear", TEXT("Gfx.BaseWear"), 2, "rain streaks, moss, rust, scuffs and soot on your buildings as they age; Low is fainter"},
		{"Moving cloth", TEXT("Gfx.Cloth"), 2, "flags, banners, awnings and washing blow in the wind; High really simulates the nearest, and people brush them aside; Off they hang still"},
		{"Moving clothes", TEXT("Gfx.ClothWorn"), 2, "clothes and capes on people swing, wrinkle and blow; Low only for the nearest two or three people; Off they sit still on the body and cost nothing (try this if fights or crowds lag)"},
	};

	IConsoleVariable* GfxFind(const TCHAR* Name)
	{
		return IConsoleManager::Get().FindConsoleVariable(Name);
	}

	int32 GfxGetInt(const TCHAR* Name, int32 Fallback)
	{
		const IConsoleVariable* Var = GfxFind(Name);
		return Var ? Var->GetInt() : Fallback;
	}

	void GfxSetInt(const TCHAR* Name, int32 Value)
	{
		if (IConsoleVariable* Var = GfxFind(Name))
		{
			if (Var->GetInt() != Value)
			{
				Var->Set(Value, ECVF_SetByCode);
			}
		}
	}

	bool GfxRadio(const char* Label, int32& Value, int32 Mine)
	{
		const bool bClicked = ImGui::RadioButton(Label, Value == Mine);
		if (bClicked)
		{
			Value = Mine;
		}
		return bClicked;
	}
}

void UGraphicsOptionsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Load();
	const FConsoleVariableDelegate OnChange = FConsoleVariableDelegate::CreateWeakLambda(this, [this](IConsoleVariable*) { Apply(); });
	for (TAutoConsoleVariable<int32>* Var : {&GGfxRayTracing, &GGfxBouncedLight, &GGfxUpscaler, &GGfxResolution, &GGfxFrameGeneration, &GGfxRayReconstruction})
	{
		Var->AsVariable()->SetOnChangedCallback(OnChange);
	}
	Apply();
	// The DLSS plugin loads after the engine starts (even after OnPostEngineInit in the editor), so look again once it has.
	PostEngineInitHandle = FCoreDelegates::OnPostEngineInit.AddUObject(this, &UGraphicsOptionsSubsystem::Apply);
	ModulesChangedHandle = FModuleManager::Get().OnModulesChanged().AddUObject(this, &UGraphicsOptionsSubsystem::OnModulesChanged);
}

void UGraphicsOptionsSubsystem::OnModulesChanged(FName ModuleName, EModuleChangeReason Reason)
{
	static const FName GfxDlssModule(TEXT("DLSS"));
	static const FName GfxDlssgModule(TEXT("StreamlineDLSSG"));
	if (Reason == EModuleChangeReason::ModuleLoaded && (ModuleName == GfxDlssModule || ModuleName == GfxDlssgModule))
	{
		Apply();
	}
}

void UGraphicsOptionsSubsystem::Deinitialize()
{
	FCoreDelegates::OnPostEngineInit.Remove(PostEngineInitHandle);
	FModuleManager::Get().OnModulesChanged().Remove(ModulesChangedHandle);
	for (TAutoConsoleVariable<int32>* Var : {&GGfxRayTracing, &GGfxBouncedLight, &GGfxUpscaler, &GGfxResolution, &GGfxFrameGeneration, &GGfxRayReconstruction})
	{
		Var->AsVariable()->SetOnChangedCallback(FConsoleVariableDelegate());
	}
	Super::Deinitialize();
}

bool UGraphicsOptionsSubsystem::IsRayTracingAvailable()
{
	return IsRayTracingEnabled();
}

bool UGraphicsOptionsSubsystem::IsDlssAvailable()
{
	// The DLSS plugin registers r.NGX.DLSS.Enable only when NGX started on an RTX card.
	return GfxFind(TEXT("r.NGX.DLSS.Enable")) != nullptr && FModuleManager::Get().IsModuleLoaded(TEXT("DLSS"));
}

bool UGraphicsOptionsSubsystem::IsFrameGenerationAvailable()
{
	return GfxFind(TEXT("r.Streamline.DLSSG.Enable")) != nullptr;
}

void UGraphicsOptionsSubsystem::Load()
{
	if (!GConfig)
	{
		return;
	}
	for (const TCHAR* Name : GfxSavedVariables)
	{
		int32 Value = 0;
		if (GConfig->GetInt(GfxConfigSection, Name, Value, GGameUserSettingsIni))
		{
			if (IConsoleVariable* Var = GfxFind(Name))
			{
				// Below a command-line or console setting, so -ini overrides and smoke tests still win.
				Var->Set(Value, ECVF_SetByGameSetting);
			}
		}
	}
}

void UGraphicsOptionsSubsystem::Save() const
{
	if (!GConfig)
	{
		return;
	}
	for (const TCHAR* Name : GfxSavedVariables)
	{
		if (const IConsoleVariable* Var = GfxFind(Name))
		{
			GConfig->SetInt(GfxConfigSection, Name, Var->GetInt(), GGameUserSettingsIni);
		}
	}
	GConfig->Flush(false, GGameUserSettingsIni);
}

void UGraphicsOptionsSubsystem::Apply()
{
	if (bApplying)
	{
		return;
	}
	TGuardValue<bool> Guard(bApplying, true);

	// Ray tracing: Lumen traces against the RTX hardware's scene, or its own distance fields when off or unavailable.
	const bool bRayTracing = GGfxRayTracing.GetValueOnGameThread() != 0 && IsRayTracingAvailable();
	GfxSetInt(TEXT("r.Lumen.HardwareRayTracing"), bRayTracing ? 1 : 0);

	// Bounced light: Lumen for the light that walls, floors and sky throw on, and for reflections; off, a flat sky light and
	// screen reflections. Lumen itself only runs at quality High or Epic.
	const bool bBounced = GGfxBouncedLight.GetValueOnGameThread() != 0;
	GfxSetInt(TEXT("r.DynamicGlobalIlluminationMethod"), bBounced ? 1 : 0);
	GfxSetInt(TEXT("r.ReflectionMethod"), bBounced ? 1 : 2);

	// Upscaler.
	const bool bDlss = GGfxUpscaler.GetValueOnGameThread() == static_cast<int32>(EGfxUpscaler::Dlss) && IsDlssAvailable();
	ActiveUpscaler = bDlss ? EGfxUpscaler::Dlss : EGfxUpscaler::Tsr;
	GfxSetInt(TEXT("r.NGX.DLSS.Enable"), bDlss ? 1 : 0);
	GfxSetInt(TEXT("r.NGX.DLSS.DenoiserMode"), bDlss && bRayTracing && GGfxRayReconstruction.GetValueOnGameThread() != 0 ? 1 : 0);
	GfxSetInt(TEXT("r.Streamline.DLSSG.Enable"), bDlss && GGfxFrameGeneration.GetValueOnGameThread() != 0 ? 1 : 0);
	// TSR stays the anti-aliasing method; the DLSS plugin takes over from it when it is on.
	GfxSetInt(TEXT("r.AntiAliasingMethod"), 4);

	// Render resolution, through the scalability's resolution so the sky's Look.Quality keeps it.
	int32 Step = GGfxResolution.GetValueOnGameThread();
	if (Step < 0 || Step >= GfxResolutionStepCount)
	{
		Step = bDlss ? 1 : 0;
	}
	ActiveScreenPercent = GfxResolutionSteps[Step].Percent;
	Scalability::FQualityLevels Levels = Scalability::GetQualityLevels();
	if (!FMath::IsNearlyEqual(Levels.ResolutionQuality, ActiveScreenPercent, 0.05f))
	{
		Levels.ResolutionQuality = ActiveScreenPercent;
		Scalability::SetQualityLevels(Levels);
	}

	UE_LOG(LogGfxOptions, Display, TEXT("Graphics: ray tracing %s (hardware %s), %s at %.0f%%, frame generation %d, ray reconstruction %d"),
		bRayTracing ? TEXT("on") : TEXT("off"), IsRayTracingAvailable() ? TEXT("ready") : TEXT("not available"), bDlss ? TEXT("DLSS") : TEXT("TSR"),
		ActiveScreenPercent, GfxGetInt(TEXT("r.Streamline.DLSSG.Enable"), 0), GfxGetInt(TEXT("r.NGX.DLSS.DenoiserMode"), 0));
}

void UGraphicsOptionsSubsystem::DrawOptions(float Scale)
{
	bool bChanged = false;
	const ImVec4 Grey(0.7f, 0.7f, 0.7f, 1.0f);

	// Quality step (the sky's Look.Quality).
	int32 Quality = GfxGetInt(TEXT("Look.Quality"), 2);
	ImGui::TextUnformatted("Quality");
	ImGui::SameLine(110.0f * Scale * ColonyHud::TextGrow());
	bool bQuality = false;
	bQuality |= GfxRadio("Low##GfxQ", Quality, 0);
	ImGui::SameLine();
	bQuality |= GfxRadio("Medium##GfxQ", Quality, 1);
	ImGui::SameLine();
	bQuality |= GfxRadio("High##GfxQ", Quality, 2);
	ImGui::SameLine();
	bQuality |= GfxRadio("Epic##GfxQ", Quality, 3);
	if (bQuality)
	{
		GfxSetInt(TEXT("Look.Quality"), Quality);
		bChanged = true;
	}

	// The picture: the tone curve (docs/design/look.md "Tone curves") and three sliders over it; all of it at once, no restart.
	{
		int32 Tone = FMath::Clamp(GfxGetInt(ToneLook::Variable, ToneLook::Default), 0, 2);
		ImGui::TextUnformatted("Picture");
		ImGui::SameLine(110.0f * Scale * ColonyHud::TextGrow());
		bool bTone = GfxRadio("Natural##GfxTone", Tone, 1);
		ImGui::SameLine();
		bTone |= GfxRadio("Film-like##GfxTone", Tone, 2);
		ImGui::SameLine();
		bTone |= GfxRadio("Unreal's look##GfxTone", Tone, 0);
		if (bTone)
		{
			GfxSetInt(ToneLook::Variable, Tone);
			bChanged = true;
		}
		for (const FGfxPictureSlider& Slider : GfxPictureSliders)
		{
			int32 Amount = FMath::Clamp(GfxGetInt(Slider.Variable, 0), -ToneLook::SliderRange, ToneLook::SliderRange);
			ImGui::SetNextItemWidth(260.0f * Scale);
			if (ImGui::SliderInt(Slider.Label, &Amount, -ToneLook::SliderRange, ToneLook::SliderRange))
			{
				GfxSetInt(Slider.Variable, Amount);
			}
			bChanged |= ImGui::IsItemDeactivatedAfterEdit();
		}
		ImGui::SameLine();
		if (ImGui::Button("Reset sliders##GfxTone"))
		{
			for (const FGfxPictureSlider& Slider : GfxPictureSliders)
			{
				GfxSetInt(Slider.Variable, 0);
			}
			bChanged = true;
		}
	}

	// Ray tracing.
	if (IsRayTracingAvailable())
	{
		bool bRayTracing = GGfxRayTracing.GetValueOnGameThread() != 0;
		if (ImGui::Checkbox("Ray-traced light##Gfx", &bRayTracing))
		{
			GGfxRayTracing.AsVariable()->Set(bRayTracing ? 1 : 0, ECVF_SetByCode);
			bChanged = true;
		}
		ImGui::SameLine();
		ImGui::TextColored(Grey, "%s", bRayTracing ? "(RTX cores: truer bounce light, reflections, soft shadows)" : "(off: Lumen's cheaper software light)");
	}
	else
	{
		ImGui::TextColored(Grey, "Ray-traced light: not available on this card or driver.");
	}

	// Upscaler.
	int32 Upscaler = GGfxUpscaler.GetValueOnGameThread();
	ImGui::TextUnformatted("Upscaler");
	ImGui::SameLine(110.0f * Scale * ColonyHud::TextGrow());
	bool bUpscaler = GfxRadio("TSR (Unreal)##Gfx", Upscaler, 0);
	if (IsDlssAvailable())
	{
		ImGui::SameLine();
		bUpscaler |= GfxRadio("DLSS (NVIDIA)##Gfx", Upscaler, 1);
	}
	else
	{
		ImGui::SameLine();
		ImGui::TextColored(Grey, "DLSS: plugin not installed");
	}
	if (bUpscaler)
	{
		GGfxUpscaler.AsVariable()->Set(Upscaler, ECVF_SetByCode);
		bChanged = true;
	}

	// Render resolution.
	int32 Step = GGfxResolution.GetValueOnGameThread();
	if (Step < 0 || Step >= GfxResolutionStepCount)
	{
		Step = ActiveUpscaler == EGfxUpscaler::Dlss ? 1 : 0;
	}
	ImGui::SetNextItemWidth(260.0f * Scale);
	if (ImGui::BeginCombo("Render resolution##Gfx", GfxResolutionSteps[Step].Name))
	{
		for (int32 Index = 0; Index < GfxResolutionStepCount; ++Index)
		{
			if (ImGui::Selectable(GfxResolutionSteps[Index].Name, Index == Step))
			{
				GGfxResolution.AsVariable()->Set(Index, ECVF_SetByCode);
				bChanged = true;
			}
		}
		ImGui::EndCombo();
	}
	ImGui::TextColored(Grey, "Lower draws fewer pixels and lets the upscaler fill in: faster. Native with DLSS is DLAA, the sharpest.");

	// DLSS extras.
	if (ActiveUpscaler == EGfxUpscaler::Dlss)
	{
		if (GGfxRayTracing.GetValueOnGameThread() != 0 && IsRayTracingAvailable())
		{
			bool bReconstruct = GGfxRayReconstruction.GetValueOnGameThread() != 0;
			if (ImGui::Checkbox("Ray reconstruction##Gfx", &bReconstruct))
			{
				GGfxRayReconstruction.AsVariable()->Set(bReconstruct ? 1 : 0, ECVF_SetByCode);
				bChanged = true;
			}
			ImGui::SameLine();
			ImGui::TextColored(Grey, "(cleaner ray-traced light and reflections, a little slower)");
		}
		if (IsFrameGenerationAvailable())
		{
			bool bFrameGen = GGfxFrameGeneration.GetValueOnGameThread() != 0;
			if (ImGui::Checkbox("Frame generation##Gfx", &bFrameGen))
			{
				GGfxFrameGeneration.AsVariable()->Set(bFrameGen ? 1 : 0, ECVF_SetByCode);
				bChanged = true;
			}
			ImGui::SameLine();
			ImGui::TextColored(Grey, "(smoother motion, slightly more input lag)");
		}
	}

	for (const FGfxSkyPart& SkyPart : GfxSkyParts)
	{
		int32 SkyLevel = FMath::Clamp(GfxGetInt(SkyPart.Variable, 2), 0, 2);
		ImGui::PushID(SkyPart.Label);
		ImGui::TextUnformatted(SkyPart.Label);
		ImGui::SameLine(150.0f * Scale * ColonyHud::TextGrow());
		bool bSkyPart = GfxRadio("Off", SkyLevel, 0);
		ImGui::SameLine();
		bSkyPart |= GfxRadio("Low", SkyLevel, 1);
		ImGui::SameLine();
		bSkyPart |= GfxRadio("High", SkyLevel, 2);
		ImGui::SameLine();
		ImGui::TextColored(Grey, "(%s)", SkyPart.Help);
		ImGui::PopID();
		if (bSkyPart)
		{
			GfxSetInt(SkyPart.Variable, SkyLevel);
			bChanged = true;
		}
	}

	// The gas giant (sneed 2026-12-07): this world as a giant planet's moon; on or off at once, no reload.
	{
		bool bGiant = GfxGetInt(TEXT("Sky.GasGiant"), 0) != 0;
		if (ImGui::Checkbox("Gas giant in the sky (this world is its moon: it lights the night)##Gfx", &bGiant))
		{
			GfxSetInt(TEXT("Sky.GasGiant"), bGiant ? 1 : 0);
			bChanged = true;
		}
	}

	// Bounced light (sneed 2026-12-25: "does the game have global illumination ... option to toggle it off").
	{
		bool bBounced = GfxGetInt(TEXT("Gfx.BouncedLight"), 1) != 0;
		if (ImGui::Checkbox("Bounced light, global illumination (daylight spreads into rooms and off walls; off is faster and flatter)##Gfx", &bBounced))
		{
			GfxSetInt(TEXT("Gfx.BouncedLight"), bBounced ? 1 : 0);
			bChanged = true;
		}
		if (bBounced && GfxGetInt(TEXT("Look.Quality"), 2) < 2)
		{
			ImGui::TextColored(Grey, "Needs quality High or Epic: at Low and Medium there is none.");
		}
	}

	// Finer bounced light and more room for textures (docs/design/clean-shade.md).
	{
		bool bFine = GfxGetInt(TEXT("Look.FineLight"), 1) != 0;
		if (ImGui::Checkbox("Clean shade and sharp textures (less grain in dark corners, uses more of the graphics card)##Gfx", &bFine))
		{
			GfxSetInt(TEXT("Look.FineLight"), bFine ? 1 : 0);
			bChanged = true;
		}
	}

	// Dark sight (sneed 2026-12-09): a soft light over you in a pitch-black room, so you are never blind.
	{
		bool bDark = GfxGetInt(TEXT("Look.DarkSight"), 1) != 0;
		if (ImGui::Checkbox("Light in pitch-black rooms (a soft glow around you when a roofed room has no light)##Gfx", &bDark))
		{
			GfxSetInt(TEXT("Look.DarkSight"), bDark ? 1 : 0);
			bChanged = true;
		}
	}

	// Time stop (sneed 2026-12-28: "have a toggle in options to make everything not go grey"): only the look, at once.
	{
		bool bGrey = GfxGetInt(TEXT("Look.TimeStopGrey"), 1) != 0;
		if (ImGui::Checkbox("The world goes grey while you stop time (untick to keep its colours)##Gfx", &bGrey))
		{
			GfxSetInt(TEXT("Look.TimeStopGrey"), bGrey ? 1 : 0);
			bChanged = true;
		}
	}

	// Caustics (docs/design/water.md; sneed 2026-12-31: "caustics should be its own setting to test it on its own though not low"): at
	// once, and no picture quality preset touches it.
	{
		bool bCaustics = GfxGetInt(TEXT("Look.Caustics"), 1) != 0;
		if (ImGui::Checkbox("Light ripples on the floor of pools and shallow water##Gfx", &bCaustics))
		{
			GfxSetInt(TEXT("Look.Caustics"), bCaustics ? 1 : 0);
			bChanged = true;
		}
		if (bCaustics)
		{
			int32 Percent = FMath::Clamp(GfxGetInt(TEXT("Look.CausticStrength"), 80), 10, 150);
			ImGui::SetNextItemWidth(260.0f * Scale);
			if (ImGui::SliderInt("How strong the light ripples are##Gfx", &Percent, 10, 150, "%d%%"))
			{
				GfxSetInt(TEXT("Look.CausticStrength"), Percent);
			}
			bChanged |= ImGui::IsItemDeactivatedAfterEdit();
		}
	}

	// The new body builds (docs/design/body-builds.md; sneed 2026-12-23: a tick box, to compare with the old bodies): at once.
	{
		bool bBuilds = GfxGetInt(TEXT("Pawns.BodyBuilds"), 1) != 0;
		if (ImGui::Checkbox("New body builds: petite to obese to giant (untick for the old bodies)##Gfx", &bBuilds))
		{
			GfxSetInt(TEXT("Pawns.BodyBuilds"), bBuilds ? 1 : 0);
			bChanged = true;
		}
	}

	// The races' own bodies (docs/design/races.md; sneed 2026-12-23: a tick box, to compare with the old looks): at once.
	{
		bool bRaces = GfxGetInt(TEXT("Pawns.RaceLooks"), 1) != 0;
		if (ImGui::Checkbox("New race looks: drow, orcoid, impid and the rest (untick for the old ones)##Gfx", &bRaces))
		{
			GfxSetInt(TEXT("Pawns.RaceLooks"), bRaces ? 1 : 0);
			bChanged = true;
		}
	}

	// Faraway bodies (docs/design/crowd-fps.md): off unless ticked, because a far body then moves in small steps.
	{
		bool bFarBodies = GfxGetInt(TEXT("Pawns.FarBodiesSlow"), 0) != 0;
		if (ImGui::Checkbox("Simpler movement for faraway people (faster in big battles)##Gfx", &bFarBodies))
		{
			GfxSetInt(TEXT("Pawns.FarBodiesSlow"), bFarBodies ? 1 : 0);
			bChanged = true;
		}
	}
	// The skin rules (docs/design/skin-rules.md), also in the character screen; off is the old skin exactly.
	{
		bool bSkinDetail = IsSkinDetailOn();
		if (ImGui::Checkbox("New skin detail (nails, creases, veins, freckles; untick for the old skin)##Gfx", &bSkinDetail))
		{
			GfxSetInt(SkinDetailVariable, bSkinDetail ? 1 : 0);
			bChanged = true;
		}
	}
	// Lifelike people (docs/design/photoreal-people.md), also in the character screen; off is everybody exactly as before.
	{
		bool bLifelike = IsLifelikeOn();
		if (ImGui::Checkbox("Lifelike people (real faces, living expressions, brow hairs, pores, no bare scalp; untick for before)##Gfx", &bLifelike))
		{
			GfxSetInt(LifelikeVariable, bLifelike ? 1 : 0);
			bChanged = true;
		}
	}
	// How a harpy flies (docs/design/flight.md "Soft flight", "Fluid flight"); each is kept exactly as it was made.
	{
		int32 FlightStyle = FMath::Clamp(GfxGetInt(SoftFlightVariable, 2), 0, 2);
		ImGui::TextUnformatted("Harpy flight:");
		ImGui::SameLine();
		bool bFlightStyle = GfxRadio("First##GfxFlight", FlightStyle, 0);
		ImGui::SameLine();
		bFlightStyle |= GfxRadio("Soft##GfxFlight", FlightStyle, 1);
		ImGui::SameLine();
		bFlightStyle |= GfxRadio("Most fluid##GfxFlight", FlightStyle, 2);
		if (bFlightStyle)
		{
			GfxSetInt(SoftFlightVariable, FlightStyle);
			bChanged = true;
		}
	}
	// The wet muddy ground: Off, Low or High each.
	ImGui::Separator();
	ImGui::TextUnformatted("Ground and weather (each can be turned off for speed)");
	for (const FGfxGroundPart& Part : GfxGroundParts)
	{
		int32 Level = FMath::Clamp(GfxGetInt(Part.Variable, Part.Default), 0, 2);
		ImGui::PushID(Part.Label);
		ImGui::TextUnformatted(Part.Label);
		ImGui::SameLine(110.0f * Scale * ColonyHud::TextGrow());
		bool bPart = GfxRadio("Off", Level, 0);
		ImGui::SameLine();
		bPart |= GfxRadio("Low", Level, 1);
		ImGui::SameLine();
		bPart |= GfxRadio("High", Level, 2);
		ImGui::SameLine();
		ImGui::TextColored(Grey, "(%s)", Part.Help);
		ImGui::PopID();
		if (bPart)
		{
			GfxSetInt(Part.Variable, Level);
			bChanged = true;
		}
	}

	if (ImGui::Button("Graphics defaults##Gfx"))
	{
		GfxSetInt(TEXT("Pawns.FarBodiesSlow"), 0);
		GfxSetInt(SkinDetailVariable, 1);
		GfxSetInt(LifelikeVariable, 1);
		GfxSetInt(TEXT("Pawns.BodyBuilds"), 1);
		GfxSetInt(SoftFlightVariable, 2);
		GfxSetInt(TEXT("Pawns.RaceLooks"), 1);
		for (const FGfxGroundPart& Part : GfxGroundParts)
		{
			GfxSetInt(Part.Variable, Part.Default);
		}
		GfxSetInt(TEXT("Look.Quality"), 2);
		GfxSetInt(TEXT("Look.FineLight"), 1);
		GfxSetInt(ToneLook::Variable, ToneLook::Default);
		for (const FGfxPictureSlider& Slider : GfxPictureSliders)
		{
			GfxSetInt(Slider.Variable, 0);
		}
		GGfxRayTracing.AsVariable()->Set(1, ECVF_SetByCode);
		GGfxBouncedLight.AsVariable()->Set(1, ECVF_SetByCode);
		GGfxUpscaler.AsVariable()->Set(0, ECVF_SetByCode);
		GGfxResolution.AsVariable()->Set(-1, ECVF_SetByCode);
		for (const FGfxSkyPart& SkyPart : GfxSkyParts)
		{
			GfxSetInt(SkyPart.Variable, 2);
		}
		GGfxFrameGeneration.AsVariable()->Set(0, ECVF_SetByCode);
		GGfxRayReconstruction.AsVariable()->Set(0, ECVF_SetByCode);
		bChanged = true;
	}

	if (bChanged)
	{
		Save();
	}
}
