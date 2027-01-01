// The tropical clouds, storms, lightning, morning mist and canopy light of USkySubsystem (docs/design/tropical-sky.md).
// The sim's weather gives colony::SkyScene (what is leaving, here and coming, and where its edges are); this file draws it.

#include "SkySubsystem.h"

#include "BlastFxSubsystem.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SceneComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

#include "SimSubsystem.h"
#include "WindSubsystem.h"

#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/SkyWeather.h"
#include "ColonySim/Weather.h"

DEFINE_LOG_CATEGORY_STATIC(LogSkyStorms, Log, All);

namespace
{
	TAutoConsoleVariable<int32> GSkyStorms(
		TEXT("Sky.Storms"), 2,
		TEXT("Storm clouds: 0 Off (the engine's simple clouds), 1 Low (cheaper light, no rain curtains), 2 High (more still at Look.Quality 3). Settings > Graphics."), ECVF_Default);
	TAutoConsoleVariable<int32> GSkyLightShafts(
		TEXT("Sky.LightShafts"), 2, TEXT("Sun shafts under the trees: 0 Off, 1 Low, 2 High (needs volumetric fog: Look.Quality 2 and up). Settings > Graphics."), ECVF_Default);
	TAutoConsoleVariable<int32> GSkyMist(
		TEXT("Sky.Mist"), 2, TEXT("Morning mist and the haze after rain: 0 Off, 1 Low, 2 High. Settings > Graphics."), ECVF_Default);

	TAutoConsoleVariable<float> GSkyStormAt(
		TEXT("Sky.StormAt"), -1.0f, TEXT("Draws a thunderstorm coming in from this many km upwind, whatever the weather (only the picture; negative: off)."), ECVF_Default);

	const TCHAR* const StormSkyMaterialPath = TEXT("/Game/Rim3D/Generated/Sky/M_TropicalSky.M_TropicalSky");
	const TCHAR* const StormSkyLowMaterialPath = TEXT("/Game/Rim3D/Generated/Sky/M_TropicalSkyLow.M_TropicalSkyLow");

	// Sound in warm air, kilometres per second.
	constexpr float StormSoundKmPerSecond = 0.343f;
	// Cirrus lies up to here (CloudShader.h), so the cloud layer is never lower while there is any.
	constexpr float StormCirrusTopKm = 12.0f;
	// How far round the camera trees count as a canopy overhead, cells, and how high the camera may be over the ground.
	constexpr int32 StormCanopyCells = 9;
	constexpr double StormCanopyCameraCm = 1200.0;
	constexpr float StormFlashSeconds = 0.9f;

	int32 StormLevel(const TAutoConsoleVariable<int32>& Var)
	{
		return FMath::Clamp(Var.GetValueOnGameThread(), 0, 2);
	}

	float StormSmooth(float From, float To, float Value)
	{
		const float T = FMath::Clamp((Value - From) / (To - From), 0.0f, 1.0f);
		return T * T * (3.0f - 2.0f * T);
	}

	FLinearColor StormLookA(const colony::CloudLook& L)
	{
		return FLinearColor(static_cast<float>(L.cover), static_cast<float>(L.baseKm), static_cast<float>(L.topKm), static_cast<float>(L.extinction));
	}

	FLinearColor StormLookB(const colony::CloudLook& L)
	{
		return FLinearColor(static_cast<float>(L.heap), static_cast<float>(L.anvil), static_cast<float>(L.cirrus), static_cast<float>(L.rain));
	}
}

int32 USkySubsystem::GetStormLevel() const
{
	const int32 Level = StormLevel(GSkyStorms);
	return Level == 2 && AppliedQuality >= 3 ? 3 : Level;
}

int32 USkySubsystem::GetLightShaftLevel() const
{
	return StormLevel(GSkyLightShafts);
}

float USkySubsystem::GetThunderDelay() const
{
	return LastFlashKm < 0.0f ? -1.0f : LastFlashKm / StormSoundKmPerSecond;
}

void USkySubsystem::BuildStormClouds()
{
	bStormClouds = false;
	StormMaterial = nullptr;
	StormLowMaterial = nullptr;
	AppliedStormLevel = -1;
	if (UMaterialInterface* High = LoadObject<UMaterialInterface>(nullptr, StormSkyMaterialPath))
	{
		StormMaterial = UMaterialInstanceDynamic::Create(High, this);
	}
	if (UMaterialInterface* Low = LoadObject<UMaterialInterface>(nullptr, StormSkyLowMaterialPath))
	{
		StormLowMaterial = UMaterialInstanceDynamic::Create(Low, this);
	}
	if (!StormMaterial || !StormLowMaterial)
	{
		UE_LOG(LogSkyStorms, Warning, TEXT("No %s (run the SkyArt commandlet): the engine's simple clouds are used"), StormSkyMaterialPath);
		return;
	}
	for (UMaterialInstanceDynamic* Material : {StormMaterial.Get(), StormLowMaterial.Get()})
	{
		Material->SetScalarParameterValue(TEXT("PhaseForward"), Look.CloudPhaseForward);
		Material->SetScalarParameterValue(TEXT("PhaseBack"), Look.CloudPhaseBack);
		Material->SetScalarParameterValue(TEXT("PhaseBlend"), Look.CloudPhaseBlend);
		Material->SetScalarParameterValue(TEXT("MultiContribution"), Look.CloudMultiContribution);
		Material->SetScalarParameterValue(TEXT("MultiOcclusion"), Look.CloudMultiOcclusion);
		Material->SetScalarParameterValue(TEXT("MultiEccentricity"), Look.CloudMultiEccentricity);
	}
}

// Which clouds are drawn and how finely, from Settings > Graphics. Runs only when that changes.
void USkySubsystem::ApplyStormLevel(int32 Level)
{
	if (!Clouds || Level == AppliedStormLevel)
	{
		return;
	}
	AppliedStormLevel = Level;
	bStormClouds = Level > 0 && StormMaterial && StormLowMaterial;
	const UVolumetricCloudComponent* Plain = GetDefault<UVolumetricCloudComponent>();
	if (!bStormClouds)
	{
		Clouds->SetMaterial(CloudMaterial);
		Clouds->SetLayerBottomAltitude(Plain->LayerBottomAltitude);
		Clouds->SetLayerHeight(Plain->LayerHeight);
		Clouds->SetTracingMaxDistance(Plain->TracingMaxDistance);
		Clouds->SetTracingStartMaxDistance(Plain->TracingStartMaxDistance);
		Clouds->SetViewSampleCountScale(Plain->ViewSampleCountScale);
		Clouds->SetShadowTracingDistance(Plain->ShadowTracingDistance);
		StormLayerBottomKm = -1.0f;
		StormLayerTopKm = -1.0f;
		return;
	}
	Clouds->SetMaterial(Level == 1 ? StormLowMaterial : StormMaterial);
	const float Samples[3] = {Look.CloudSamplesLow, Look.CloudSamplesHigh, Look.CloudSamplesEpic};
	Clouds->SetViewSampleCountScale(Samples[FMath::Clamp(Level - 1, 0, 2)]);
	// A storm 40 km off is over the horizon's haze: march that far, and a little into it.
	Clouds->SetTracingStartMaxDistance(120.0f);
	Clouds->SetTracingMaxDistance(Level == 1 ? 45.0f : 60.0f);
	Clouds->SetShadowTracingDistance(12.0f);
	StormLayerBottomKm = -1.0f;
	StormLayerTopKm = -1.0f;
	UE_LOG(LogSkyStorms, Display, TEXT("Storm clouds: level %d, %.2f times the engine's samples"), Level, Samples[FMath::Clamp(Level - 1, 0, 2)]);
}

void USkySubsystem::UpdateStormClouds(const colony::Sim& Sim, const USimSubsystem& Source, float Delta)
{
	ApplyStormLevel(GetStormLevel());
	if (!Clouds || !bStormClouds)
	{
		return;
	}
	// The cloud itself drifts at the speed real cloud does, in real time, so it does not race when the game runs fast; only the
	// edges of the weather keep the game's clock.
	const UWindSubsystem* Wind = GetWorld()->GetSubsystem<UWindSubsystem>();
	const float Strength = Wind ? Wind->GetStrength() : 0.5f;
	const float Km = Delta * 0.001f * Look.CloudDriftMetres * (0.4f + Strength);
	CloudDrift.X += static_cast<double>(Km) * Scene.travel.x;
	CloudDrift.Y += static_cast<double>(Km) * Scene.travel.y;
	CloudDrift.Z += static_cast<double>(Delta) * 0.02;

	// The layer the engine marches: no taller than the cloud there is, and down to the ground only when rain hangs under it.
	const bool bCurtains = AppliedStormLevel >= 2;
	float LowKm = 100.0f;
	float HighKm = 1.0f;
	bool bRainHangs = false;
	for (const colony::CloudLook* L : {&Scene.leaving, &Scene.here, &Scene.coming})
	{
		LowKm = FMath::Min(LowKm, static_cast<float>(L->baseKm));
		HighKm = FMath::Max3(HighKm, static_cast<float>(L->topKm), L->cirrus > 0.01 ? StormCirrusTopKm : 0.0f);
		bRainHangs |= L->rain > 0.01;
	}
	const float WantBottom = bCurtains && bRainHangs ? 0.0f : FMath::Max(0.0f, FMath::FloorToFloat(LowKm * 4.0f - 0.5f) * 0.25f);
	const float WantTop = FMath::CeilToFloat(HighKm * 2.0f + 0.2f) * 0.5f;
	if (WantBottom != StormLayerBottomKm || WantTop != StormLayerTopKm)
	{
		StormLayerBottomKm = WantBottom;
		StormLayerTopKm = WantTop;
		Clouds->SetLayerBottomAltitude(WantBottom);
		Clouds->SetLayerHeight(WantTop - WantBottom);
	}

	UMaterialInstanceDynamic* Material = AppliedStormLevel == 1 ? StormLowMaterial.Get() : StormMaterial.Get();
	const FVector Origin = Source.GetWorldOrigin();
	const colony::Map& Map = Sim.map();
	const FVector Middle = Origin + FVector(Map.width() * 50.0, Map.height() * 50.0, 0.0);
	CloudCentre = Middle * 0.00001;
	Material->SetVectorParameterValue(TEXT("Centre"), FLinearColor(static_cast<float>(Middle.X), static_cast<float>(Middle.Y), 0.0f, 0.0f));
	Material->SetVectorParameterValue(TEXT("LeaveA"), StormLookA(Scene.leaving));
	Material->SetVectorParameterValue(TEXT("LeaveB"), StormLookB(Scene.leaving));
	Material->SetVectorParameterValue(TEXT("HereA"), StormLookA(Scene.here));
	Material->SetVectorParameterValue(TEXT("HereB"), StormLookB(Scene.here));
	Material->SetVectorParameterValue(TEXT("ComeA"), StormLookA(Scene.coming));
	Material->SetVectorParameterValue(TEXT("ComeB"), StormLookB(Scene.coming));
	Material->SetVectorParameterValue(TEXT("Edge"), FLinearColor(static_cast<float>(FMath::Max(Scene.leavingEdgeKm, -1000.0)), static_cast<float>(Scene.leavingWidthKm),
		static_cast<float>(FMath::Min(Scene.comingEdgeKm, 1000.0)), static_cast<float>(Scene.comingWidthKm)));
	Material->SetVectorParameterValue(TEXT("Travel"), FLinearColor(static_cast<float>(Scene.travel.x), static_cast<float>(Scene.travel.y),
		1.0f, bCurtains ? 1.0f : 0.0f));
	Material->SetVectorParameterValue(TEXT("Drift"), FLinearColor(static_cast<float>(CloudDrift.X), static_cast<float>(CloudDrift.Y), static_cast<float>(CloudDrift.Z), 0.0f));
}

void USkySubsystem::ShowStormAt(const colony::Sim& Sim)
{
	const double Km = static_cast<double>(GSkyStormAt.GetValueOnGameThread());
	const colony::DefId Thunder = Sim.defs().idOf("Weathers", "RainyThunderstorm");
	if (Km < 0.0 || !Thunder.valid())
	{
		return;
	}
	Scene.coming = colony::cloudLookOf(Sim.defs(), Thunder);
	Scene.leaving = Scene.here;
	Scene.leavingEdgeKm = -1000.0;
	Scene.comingEdgeKm = Km;
	Scene.comingWidthKm = 2.0;
	Scene.stormKm = Km;
	Scene.towardStorm = colony::WindDirection{-Scene.travel.x, -Scene.travel.y};
	Scene.stormComing = FMath::Clamp(1.0 - Km / colony::kSkyStormReachKm, 0.0, 1.0);
}

// Morning mist lies in still, damp air and a wind stirs it away; after rain the wet ground steams in the sun.
void USkySubsystem::AdjustAir(FSkyState& Next) const
{
	const float Share = 0.5f * static_cast<float>(StormLevel(GSkyMist));
	const float Calm = FMath::Lerp(Look.MistWindFloor, 1.0f, static_cast<float>(Scene.calm));
	const float Damp = FMath::Lerp(1.0f, Look.MistDampGain, static_cast<float>(Scene.damp));
	const float Steam = static_cast<float>(Scene.afterRain) * Next.Daylight * (1.0f - Next.Rain) * (1.0f - Next.Snow);
	Next.MistDensity = Share * FMath::Max(Next.MistDensity * Calm * Damp, Look.MistDensity * Look.SteamMist * Steam);
	Next.FogDensity = FMath::Max(Next.FogDensity, Look.FogClearDensity + Share * Look.SteamHaze * Steam);
	// Mist and steam lie low: as thick where you stand, thinner above, so the sky and its clouds still show over them. (Under a
	// closed sky, in rain and fog, the air is thick all the way up.)
	const float Thicker = FMath::Clamp(Next.FogDensity / FMath::Max(Look.FogClearDensity, 0.0001f), 1.0f, FMath::Max(Look.MistLies, 1.0f));
	Next.FogLies = Share > 0.0f ? FMath::Lerp(Thicker, 1.0f, FMath::Clamp(Next.Overcast * 2.0f, 0.0f, 1.0f)) : 1.0f;
}

// Under trees with the camera near the ground: the eye opens up by day (GetOutdoorMinEV), and the sun comes through the leaves
// in shafts when the air is damp.
void USkySubsystem::UpdateCanopyShare(const colony::Sim& Sim, const USimSubsystem& Source, float RealDelta)
{
	CanopyCheckIn -= RealDelta;
	if (CanopyCheckIn <= 0.0f)
	{
		CanopyCheckIn = 0.25f;
		CanopyWanted = 0.0f;
		const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0);
		if (Camera)
		{
			const FVector From = (Camera->GetCameraLocation() - Source.GetWorldOrigin()) * 0.01;
			const colony::Map& Map = Sim.map();
			const colony::CellPos Mid{FMath::FloorToInt32(From.X), FMath::FloorToInt32(From.Y), 0};
			if (Map.inBounds(Mid) && (From.Z - Map.groundHeight(Mid.x, Mid.y)) * 100.0 < StormCanopyCameraCm)
			{
				int32 Trees = 0;
				for (int32 DY = -StormCanopyCells; DY <= StormCanopyCells; ++DY)
				{
					for (int32 DX = -StormCanopyCells; DX <= StormCanopyCells; ++DX)
					{
						const colony::CellPos Cell{Mid.x + DX, Mid.y + DY, 0};
						if (DX * DX + DY * DY <= StormCanopyCells * StormCanopyCells && Map.inBounds(Cell) && Sim.plants().isTree(Cell))
						{
							++Trees;
						}
					}
				}
				CanopyWanted = StormSmooth(3.0f, 14.0f, static_cast<float>(Trees));
			}
		}
	}
	const float Step = 0.6f * FMath::Min(RealDelta, 0.25f);
	CanopyShare = FMath::Clamp(CanopyShare + FMath::Clamp(CanopyWanted - CanopyShare, -Step, Step), 0.0f, 1.0f);
	// Damp air shows the light: always a little in a jungle, more at dawn, in mist and after rain. None without a sun.
	const float LowSun = 1.0f - 0.6f * StormSmooth(20.0f, 55.0f, State.SunElevation);
	const float Humid = FMath::Clamp(0.45f + 0.35f * static_cast<float>(Scene.damp) + 0.4f * static_cast<float>(Scene.afterRain), 0.0f, 1.0f);
	const float SunShare = StormSmooth(0.05f, 0.5f, State.SunLux / FMath::Max(Look.SunClearNoonLux, 1.0f));
	ShaftShare = 0.5f * static_cast<float>(GetLightShaftLevel()) * CanopyShare * LowSun * Humid * SunShare * (1.0f - IndoorShare);
}

// A flash somewhere in the storm: how far off, inside the cloud or a bolt to the ground, and how it lights cloud and land.
void USkySubsystem::StartStormFlash()
{
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0);
	const FVector Eye = Camera ? Camera->GetCameraLocation() : FVector::ZeroVector;
	const float StormKm = static_cast<float>(FMath::Max(Scene.stormKm, 0.0));
	const FVector Toward(Scene.towardStorm.x, Scene.towardStorm.y, 0.0);
	const bool bOverhead = StormKm < 2.0f || Toward.IsNearlyZero();
	const float Turn = bOverhead ? Random.FRandRange(0.0f, 360.0f) : static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Toward.Y, Toward.X))) + Random.FRandRange(-45.0f, 45.0f);
	const FVector Way = FRotator(0.0f, Turn, 0.0f).Vector();
	LastFlashKm = bOverhead ? FMath::Lerp(0.4f, 11.0f, FMath::Pow(Random.FRand(), 1.4f)) : StormKm + Random.FRandRange(1.0f, 9.0f);
	// Most lightning stays in the cloud; about one flash in four comes down.
	bFlashToGround = Random.FRand() < Look.StormBoltShare;
	FlashStrokes = 1 + FMath::FloorToInt32(Random.FRand() * 2.99f);

	// The cloud it is in: whichever band thunders there.
	const colony::CloudLook& Cloud = Scene.here.anvil >= Scene.coming.anvil && Scene.here.anvil >= Scene.leaving.anvil ? Scene.here
		: Scene.coming.anvil >= Scene.leaving.anvil ? Scene.coming : Scene.leaving;
	const float BaseKm = static_cast<float>(Cloud.baseKm);
	const float TopKm = static_cast<float>(Cloud.topKm);
	const float FlashHeightKm = bFlashToGround ? BaseKm + 0.6f : FMath::Lerp(BaseKm, TopKm, Random.FRandRange(0.12f, 0.5f));
	FlashPlace = Eye * 0.00001 + Way * static_cast<double>(LastFlashKm);
	FlashPlace.Z = FlashHeightKm;
	FlashRadiusKm = bFlashToGround ? Random.FRandRange(1.2f, 2.2f) : Random.FRandRange(2.0f, 4.5f);

	const float Up = FMath::Max(FMath::RadiansToDegrees(FMath::Atan2(FlashHeightKm, LastFlashKm)), 12.0f);
	Lightning->SetWorldRotation(FRotator(-Up, Turn + 180.0f, 0.0f));
	const float Falls = 1.0f / (1.0f + FMath::Square(LastFlashKm / 3.0f));
	// The eye is wide open at night: a flash may be this many stops over what it is set for, or the screen would go white.
	const float MostLux = 1.2f * PI * FMath::Pow(2.0f, State.ExposureEV + Look.StormFlashStops);
	FlashPeakLux = FMath::Min(Look.LightningLux * Falls * (bFlashToGround ? 1.0f : 0.45f), MostLux * FMath::Sqrt(Falls));
	FlashPeakLuminance = 1.2f * FMath::Pow(2.0f, State.ExposureEV) * Look.StormFlashCloud;

	if (!bFlashToGround || !Camera)
	{
		return;
	}
	// The bolt is drawn nearer than it is, at the size it would look: from the cloud's foot to the land.
	if (UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>())
	{
		const float ShownCm = FMath::Clamp(LastFlashKm * 100000.0f, 25000.0f, 90000.0f);
		const float HeightCm = ShownCm * FMath::Min(BaseKm / LastFlashKm, 1.1f);
		FVector At = Eye + Way * static_cast<double>(ShownCm);
		At.Z = Eye.Z + HeightCm * 0.5 - 500.0;
		Blast->SpawnFx(UBlastFxSubsystem::EFx::ElectricArc, At, HeightCm / 6.0f, 0.3f, FLinearColor(0.85f, 0.9f, 1.0f), 6.0f, FVector::UpVector, 6.0f);
	}
}

// 0 to 1: the strokes of a flash, each a hard edge that dies away.
void USkySubsystem::FlashAbove(const FVector& World, float Strength)
{
	if (!Lightning || !bStormClouds || Strength <= 0.0f)
	{
		return;
	}
	const float BaseKm = FMath::Clamp(static_cast<float>(Scene.here.baseKm), 0.6f, 3.0f);
	bFlashToGround = false;
	FlashStrokes = 1;
	FlashAge = 0.0f;
	LastFlashKm = BaseKm;
	FlashPlace = World * 0.00001;
	FlashPlace.Z = BaseKm + 0.5;
	FlashRadiusKm = 1.1f;
	Lightning->SetWorldRotation(FRotator(-82.0f, Random.FRandRange(0.0f, 360.0f), 0.0f));
	FlashPeakLux = FMath::Min(Look.LightningLux, 1.2f * PI * FMath::Pow(2.0f, State.ExposureEV + Look.StormFlashStops)) * Strength * 0.25f;
	FlashPeakLuminance = 1.2f * FMath::Pow(2.0f, State.ExposureEV) * Look.StormFlashCloud * Strength;
}

float USkySubsystem::StormFlashEnvelope() const
{
	float Bright = 0.0f;
	for (int32 Stroke = 0; Stroke < FlashStrokes; ++Stroke)
	{
		const float Since = FlashAge - 0.16f * static_cast<float>(Stroke);
		if (Since >= 0.0f)
		{
			Bright = FMath::Max(Bright, (Stroke == 0 ? 1.0f : 0.65f) * FMath::Exp(-Since / 0.07f));
		}
	}
	return FlashAge < StormFlashSeconds && Bright > 0.01f ? Bright : 0.0f;
}

void USkySubsystem::UpdateStormLightning(float RealDelta)
{
	if (Scene.stormKm >= 0.0 || State.bLightning)
	{
		NextFlashIn -= RealDelta;
		if (NextFlashIn <= 0.0f && FlashAge > StormFlashSeconds)
		{
			FlashAge = 0.0f;
			++Flashes;
			const float Far = FMath::Clamp(static_cast<float>(Scene.stormKm / colony::kSkyStormReachKm), 0.0f, 1.0f);
			NextFlashIn = Random.FRandRange(3.0f, 12.0f) * (1.0f + Far);
			StartStormFlash();
		}
	}
	const float Bright = StormFlashEnvelope();
	if (FlashAge <= StormFlashSeconds)
	{
		FlashAge += RealDelta;
	}
	FlashIntensity = FlashPeakLux * Bright;
	const bool bOn = FlashIntensity > 0.0001f;
	if (Lightning->IsVisible() != bOn)
	{
		Lightning->SetVisibility(bOn);
	}
	const FLinearColor FlashTint(0.62f, 0.74f, 1.0f);
	if (bOn)
	{
		Lightning->SetIntensity(FlashIntensity);
		// Rain and haze light up with it (ApplyState sets the fog's own colour again next frame).
		if (Fog)
		{
			Fog->SetFogInscatteringColor(Fog->FogInscatteringLuminance + FlashTint * (FlashIntensity * Look.StormFlashHaze / PI));
		}
	}
	const float Luminance = FlashPeakLuminance * Bright;
	if (Luminance > 0.0f || bFlashLit)
	{
		bFlashLit = Luminance > 0.0f;
		if (UMaterialInstanceDynamic* Material = AppliedStormLevel == 1 ? StormLowMaterial.Get() : StormMaterial.Get())
		{
			Material->SetVectorParameterValue(TEXT("Flash"), FLinearColor(static_cast<float>(FlashPlace.X - CloudCentre.X),
				static_cast<float>(FlashPlace.Y - CloudCentre.Y), static_cast<float>(FlashPlace.Z), FlashRadiusKm));
			Material->SetVectorParameterValue(TEXT("FlashLight"), FlashTint * Luminance);
		}
	}
}
