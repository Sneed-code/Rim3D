#pragma once

#include "CoreMinimal.h"
#include "ToneLook.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Defs.h"
#include "ColonySim/SkyWeather.h"

#include "SkySubsystem.generated.h"

class AActor;
class FSkyExposureWatch;
class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPostProcessComponent;
struct FPostProcessSettings;
class USceneComponent;
class USimSubsystem;
class USkyAtmosphereComponent;
class USkyLightComponent;
class UStaticMesh;
class UVolumetricCloudComponent;
namespace colony { class Sim; }

/** One season's colour grade (data/look.json "seasons"). */
struct FLookSeason
{
	/** White balance in kelvin: 6500 neutral, lower looks colder, higher warmer. */
	float White = 6500.0f;
	float Saturation = 1.0f;
	float Contrast = 1.0f;
	FLinearColor Gain = FLinearColor::White;
};

/** One step of the Look.Quality setting (data/look.json "quality"). */
struct FLookQuality
{
	FString Name;
	/** The engine's quality level for every scalability group (Lumen needs 2 or more). */
	int32 Scalability = 2;
	bool bVolumetricFog = true;
	bool bContactShadows = true;
	bool bClouds = true;
	/** r.VolumetricFog.GridPixelSize: smaller is sharper and dearer. */
	int32 FogGridPixels = 12;
	/** Unreal's own settings this step changes (data/look.json "settings"): how finely bounced light is worked out, room for textures. */
	TArray<TPair<FString, float>> Settings;
	/** The same settings as Unreal has them at this step ("unreal"), for Look.FineLight 0 and the smoke tests. */
	TArray<TPair<FString, float>> Unreal;
};

/** How the world is lit and graded (data/look.json, docs/design/look.md). The numbers here are the defaults the file overrides. */
struct FLookConfig
{
	// Light in real-world units.
	float SunClearNoonLux = 110000.0f;
	FLinearColor SunColor = FLinearColor(1.0f, 0.975f, 0.94f);
	float SunFadeBelowDeg = -2.0f;
	float SunFadeAboveDeg = 3.0f;
	float ContactShadowLength = 0.04f;
	float ShadowDistanceCm = 30000.0f;
	float SunVolumetricScattering = 1.0f;
	float MoonFullLux = 0.5f;
	float MoonNewShare = 0.25f;
	FLinearColor MoonColor = FLinearColor(0.62f, 0.74f, 1.0f);
	// The gas giant (sneed 2026-12-07; docs/design/sky.md "Gas giant"): where it hangs (tidally locked, so it stays put),
	// how big it looks, how much sunlight it throws back, and how brightly its own disc is lit on screen.
	float GasGiantAzimuthDeg = 200.0f;
	float GasGiantElevationDeg = 38.0f;
	float GasGiantDiameterDeg = 20.0f;
	float GasGiantAlbedo = 0.52f;
	float GasGiantLightScale = 0.3f;
	float GasGiantSurfaceLux = 4000.0f;
	float GasGiantDayHours = 10.0f;
	FLinearColor GasGiantLightColor = FLinearColor(1.0f, 0.9f, 0.78f);
	float SkyLightDay = 1.0f;
	float SkyLightNight = 1.0f;
	float SkyLightOvercast = 0.8f;
	float LightningLux = 30000.0f;

	// The camera's exposure, EV100.
	float NoonEV = 15.0f;
	float Follow = 0.80f;
	float MinEV = -1.5f;
	float MaxEV = 16.0f;
	float BrighterEV = 0.75f;
	/** Under a roof the auto exposure may go this many stops below the target instead (rooms lit through windows). */
	float IndoorBrighterEV = 3.0f;
	/** The same under the trees of a forest by day (0 at night): the leaves keep out all but a few hundredths of the light. */
	float CanopyBrighterEV = 3.5f;
	/** Stops per second the indoor allowance eases in and out. */
	float IndoorEase = 1.5f;
	float DarkerEV = 0.25f;
	float SpeedUp = 2.0f;
	float SpeedDown = 1.5f;
	float SkyShareOfSun = 0.16f;

	// Fog.
	float FogClearDensity = 0.006f;
	float FogSightDensity = 0.3f;
	float FogRainDensity = 0.02f;
	/** Rain haze (Gfx.RainHaze, docs/design/ground-surface.md): extra density per rain rate, and the share of the ground
	 *  mist that hangs low in rain and over wet ground, both times the graphics level (Off 0, Low half, High all). */
	float FogRainHaze = 0.08f;
	float FogRainMist = 0.5f;
	float FogMaxDensity = 0.6f;
	float FogHeightFalloff = 0.08f;
	float FogStartDistanceCm = 500.0f;
	FLinearColor FogOvercastColor = FLinearColor(0.62f, 0.64f, 0.68f);
	FLinearColor FogSnowColor = FLinearColor(0.78f, 0.80f, 0.84f);
	float FogVeilAlbedo = 0.35f;
	FLinearColor VolumetricAlbedo = FLinearColor(0.9f, 0.9f, 0.92f);
	float VolumetricExtinction = 1.0f;
	float VolumetricScatteringDistribution = 0.55f;
	float VolumetricDistanceCm = 9000.0f;
	/** Under a roof (IndoorShare): dust in the air, so sunbeams through windows show as soft shafts. The fog starts at the camera,
	 *  thickens by DustExtinction and reaches only DustDistanceCm, which also packs the fog's slices close for crisp shafts. */
	float DustStartDistanceCm = 0.0f;
	float DustExtinction = 4.0f;
	float DustDistanceCm = 3000.0f;
	/** Indoors the sky light and the sky's ambient light hardly light the fog (they would light it all through the roof, as a milky
	 *  haze), so the sun's beams through windows stand out against the dark air of the room. */
	float DustSkyScattering = 0.0f;
	float DustAmbient = 0.0f;
	float LowSunMist = 0.03f;
	float LowSunMistFromDeg = -3.0f;
	float LowSunMistToDeg = 14.0f;
	/** Ground mist (the fog's second layer, "morningMist"): thick and low at dawn, gone by mid morning; thicker after rain. */
	float MistDensity = 0.0f;
	float MistHeightFalloff = 0.9f;
	float MistHeightOffsetCm = 0.0f;
	float MistFromHour = 3.0f;
	float MistPeakHour = 6.2f;
	float MistToHour = 9.5f;
	float MistEvening = 0.15f;
	float MistAfterRain = 0.8f;
	float MistBaseShare = 0.35f;

	/** The night sky ("stars", docs/design/look.md "Night sky"): the star map's brightness, the colony's latitude. */
	float StarBrightness = 0.6f;
	float StarLatitudeDeg = 5.0f;
	float StarCloudCut = 0.85f;

	/** Tropical clouds, storms and air ("tropicalSky", docs/design/tropical-sky.md): how the light goes through the clouds, how
	 *  finely they are marched, how bright lightning is, and the mist's and the canopy light's strengths. */
	float CloudPhaseForward = 0.6f;
	float CloudPhaseBack = -0.2f;
	float CloudPhaseBlend = 0.4f;
	float CloudMultiContribution = 1.4f;
	float CloudMultiOcclusion = 0.1f;
	float CloudMultiEccentricity = 0.5f;
	float CloudSamplesLow = 0.75f;
	float CloudSamplesHigh = 1.5f;
	float CloudSamplesEpic = 2.5f;
	float CloudDriftMetres = 9.0f;
	float StormBoltShare = 0.25f;
	float StormFlashStops = 3.0f;
	float StormFlashCloud = 2.5f;
	float StormFlashHaze = 0.12f;
	FLinearColor StormAirLight = FLinearColor(0.42f, 0.36f, 0.3f);
	float MistLies = 3.0f;
	float MistWindFloor = 0.35f;
	float MistDampGain = 1.3f;
	float SteamMist = 0.35f;
	float SteamHaze = 0.02f;
	float ShaftExtinction = 3.0f;
	float ShaftSun = 2.0f;
	float ShaftSky = 0.35f;

	// Film and lens.
	FToneFilm Film;
	/** Our own tone curves ("toneCurves", ToneLook.h): the film settings they run on, and the grades for a low sun and the night. */
	FToneFilm ToneShaper = {0.54f, 0.4f, 0.4f, 0.0f, 0.04f};
	FToneGrade ToneDusk;
	FToneGrade ToneNight;
	float Bloom = 0.35f;
	float Vignette = 0.2f;
	float AmbientOcclusion = 0.55f;
	float AmbientOcclusionRadiusCm = 120.0f;
	float LocalExposureHighlights = 0.85f;
	float LocalExposureShadows = 0.85f;
	/** Lumen's skylight leaking (post process): a little sky light that reaches every shaded spot, so shade under hardware ray tracing
	 * (which leaks less than software Lumen) does not go near black. 0 is the engine's default. */
	float SkylightLeaking = 0.0f;
	/** Lumen's diffuse colour boost (post process): dark surfaces throw a little more light on than they show, so shade gets more light
	 * to work with and less grain. 1 is the engine's default; the surfaces themselves look the same. */
	float BounceBoost = 1.0f;

	/** Spring, summer, autumn, winter. */
	FLookSeason Seasons[4];
	/** Low, Medium, High, Epic. */
	TArray<FLookQuality> Quality;

	FLookConfig();
	/** Reads a look file over these numbers. False, with the reason, if it is missing or broken (the defaults stay). */
	bool Load(const FString& Path, FString& OutError);
	/** The colour grade for a day of the year (0 to 60), blended between the seasons' middle days. */
	FLookSeason GradeFor(float DayOfYear) const;
};

/** What the sky is doing now, as worked out from the sim's clock and weather (smoke test `sky`, docs/design/sky.md). */
struct FSkyState
{
	/** Hour of the day, 0 to 24 (the sim's clock, or `Sky.Hour`). */
	float Hour = 12.0f;
	/** Day of the year, 0 to 60. */
	float DayOfYear = 0.0f;
	/** Degrees above the horizon (negative: below it) and compass bearing (0 north, 90 east). */
	float SunElevation = 0.0f;
	float SunAzimuth = 0.0f;
	float MoonElevation = 0.0f;
	float MoonAzimuth = 0.0f;
	/** 0 new moon to 1 full. */
	float MoonFullness = 1.0f;
	/** Unit vectors from the ground toward the sun and the moon (Unreal axes: x north, y east, z up). */
	FVector ToSun = FVector::UpVector;
	FVector ToMoon = FVector::DownVector;
	/** How much of the day the sky shows: 0 night to 1 sun well up. */
	float Daylight = 1.0f;
	/** 0 clear to 1 heavy cloud (the weather's sky glow turned round). */
	float Overcast = 0.0f;
	float SunLux = 110000.0f;
	float MoonLux = 0.0f;
	float SkyLightIntensity = 1.0f;
	/** How much light falls on open ground, lux (sun, sky and moon), and the exposure the camera is held near for it (EV100). */
	float GroundLux = 0.0f;
	float ExposureEV = 15.0f;
	float FogDensity = 0.0f;
	/** How many times quicker than data/look.json's heightFalloff the fog thins with height: over 1 for mist that lies low. */
	float FogLies = 1.0f;
	/** The ground mist layer's density (0: none), the stars' brightness (0 by day) and the sky's turn (radians: the local sidereal angle). */
	float MistDensity = 0.0f;
	float StarBrightness = 0.0f;
	float StarTurn = 0.0f;
	/** The grey or snow-white veil mixed into the fog's colour as the sky clouds over (the rest of its colour is the sky atmosphere's). */
	FLinearColor FogVeil = FLinearColor::Black;
	/** The cloud material's Cloud_GlobalCoverage: -0.4 a few wisps, 0 mostly cloud, 0.2 and more dark overcast. */
	float CloudCoverage = -0.4f;
	/** 0 to 1: how hard it rains or snows now, and how wet the ground is. */
	float Rain = 0.0f;
	float Snow = 0.0f;
	float Wetness = 0.0f;
	bool bLightning = false;
	/** The gas giant (when on): toward it, how much of its disc is lit as seen from here (0 to 1), and the share of the sun
	 *  it leaves (1 none hidden, 0 a total eclipse). */
	bool bGasGiant = false;
	FVector ToGasGiant = FVector::UpVector;
	float GasGiantLit = 0.0f;
	float SunUncovered = 1.0f;
};

/**
 * The sky, and the weather in the air (docs/design/sky.md): what the sim's clock, season and weather (E1) look like.
 * All of it is cosmetic; the sim decides what the weather does.
 *
 * - The sun and the moon are directional lights that cross the sky with the sim's clock (sunrise 06:00, sunset 18:00 to
 *   match the sim's daylight curve); the sun climbs higher in summer than in winter, the moon waxes and wanes over 30 days.
 * - A sky atmosphere makes the blue sky, the sunset reds and the moon's glow; a real-time sky light lights the ground from it.
 * - Volumetric clouds that cover more as the weather clouds over, exponential fog that thickens with the weather's sight factor.
 * - Rain and snow: streaks and flakes in a block of air around where the camera looks, only over cells without a roof;
 *   rain splashes on the ground. Thunderstorms flash.
 * - The ground gets wet in the rain (the terrain's `Wetness`) and dries after; snow on the ground is USnowSubsystem's.
 * - The level's own sun, sky light and fog are put out while this one is in use, and put back when it is not.
 * - The look (L1, docs/design/look.md): light in real-world units from data/look.json, an exposure that follows it, the film
 *   curve, one colour grade per season, volumetric fog, and the Look.Quality setting (0 Low to 3 Epic).
 *
 * Console: Sky.Enable (0 puts the level's own sky back), Sky.Hour (a time of day to show instead of the sim's; negative:
 * the sim's), Sky.DayOfYear (the same for the day of the year), Sky.Precipitation (0 draws no rain or snow),
 * Sky.CloudCoverage, Sky.CloudDensity and Sky.FogLuminance (for tuning the look), Look.Quality, Look.Exposure (an EV100 to hold
 * the camera at instead; negative follows the light), Look.Reload (reads data/look.json again).
 */
UCLASS()
class RIM3D_API USkySubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** The date as the HUD shows it: "Spring 6, Year 1". */
	static FString DescribeDate(const colony::Sim& Sim);
	/** The weather as the HUD shows it: "12°C, rain". */
	static FString DescribeClimate(const colony::Sim& Sim);

	/** 0 with the camera outdoors, 1 under a roof (the indoor exposure allowance). */
	float GetIndoorShare() const { return IndoorShare; }
	/** The sky light's volumetric scattering now (smoke tests). */
	float GetSkyLightScattering() const;
	/** The state the sky was last set to. */
	const FSkyState& GetState() const { return State; }
	/** Works out the state for a time of day and day of the year with the weather the sim has now (no scene needed). */
	FSkyState ComputeState(const colony::Sim& Sim, float Hour, float DayOfYear) const;

	/** Whether the sky has its own lights and atmosphere in the world. */
	bool IsSceneBuilt() const { return Holder != nullptr; }
	UDirectionalLightComponent* GetSun() const { return Sun; }
	UDirectionalLightComponent* GetMoon() const { return Moon; }
	UExponentialHeightFogComponent* GetFog() const { return Fog; }
	UVolumetricCloudComponent* GetClouds() const { return Clouds; }
	USkyAtmosphereComponent* GetAtmosphere() const { return Atmosphere; }
	/** The level's own lights and fog that were put out. */
	int32 GetLevelLightsHidden() const { return LevelParts.Num(); }

	/** Rain streaks, snowflakes and splashes drawn now. */
	int32 GetRainDrawn() const { return RainDrawn; }
	int32 GetSnowDrawn() const { return SnowDrawn; }
	int32 GetSplashesDrawn() const { return SplashesDrawn; }
	/** Particles hidden in the last frame because a roof is over them. */
	int32 GetRoofedHidden() const { return RoofedHidden; }
	/** Lightning flashes since the sim started or loaded. */
	int32 GetFlashes() const { return Flashes; }
	/** How far off the last flash was, km, and the seconds its thunder takes to get here; negative before the first, and with the
	 *  engine's simple clouds (Sky.Storms 0), where a flash has no place. */
	float GetLastFlashKm() const { return LastFlashKm; }
	float GetThunderDelay() const;
	/** The weather's place in the sky: storms coming and going, the haze after rain (for sound and the HUD). */
	const colony::SkyScene& GetScene() const { return Scene; }
	/** The Sky.Storms step in use: 0 the engine's simple clouds, 1 Low, 2 High, 3 High at Look.Quality 3. */
	int32 GetStormLevel() const;
	int32 GetLightShaftLevel() const;
	/** True while the storm clouds' own material is drawn (false: Off, or the SkyArt step has not run). */
	bool AreStormCloudsDrawn() const { return bStormClouds; }
	/** 0 to 1: how much canopy is over the camera, and how strongly sun shafts show in it now. */
	float GetCanopyShare() const { return CanopyShare; }
	float GetShaftShare() const { return ShaftShare; }
	/** The lightning light's intensity right now (0 between flashes). */
	/** Lightning in the cloud right over a place, as strong as that share of the storm's own: the land and the cloud flicker. */
	void FlashAbove(const FVector& World, float Strength);
	float GetFlashIntensity() const { return FlashIntensity; }
	/** The centre of the block of air the precipitation fills, world units. */
	FVector GetPrecipitationCentre() const { return PrecipCentre; }
	float GetPrecipitationHalfSizeCm() const;
	/** Frames the sky was applied. */
	int32 GetFramesApplied() const { return FramesApplied; }
	/** The exposure the camera is held near now, EV100. */
	float GetExposure() const { return State.ExposureEV; }
	/**
	 * How many times brighter a lamp under a roof shines than its night candelas, so that it still reads as lit to an eye used
	 * to the day outside (light.md): 1 at night, about 170 at a clear noon.
	 */
	float GetLampBoost() const { return FMath::Pow(2.0f, FMath::Clamp((State.ExposureEV - Look.MinEV) * 0.45f, 0.0f, 7.5f)); }
	/** The darkest the eye may open up to under the open sky (EV100): further by day under trees, so a forest at noon isn't black. */
	float GetOutdoorMinEV() const
	{
		return State.ExposureEV - FMath::Lerp(Look.BrighterEV, FMath::Max(Look.BrighterEV, Look.CanopyBrighterEV), CanopyShare * FMath::Clamp(State.Daylight, 0.0f, 1.0f));
	}
	/** The darkest the eye may open up to under a roof (EV100). */
	float GetIndoorMinEV() const
	{
		const float NightRoom = FMath::Min(Look.MinEV - 5.0f, State.ExposureEV - Look.BrighterEV);
		// No daylight reaches the insect lair: down there it is a room at night at any hour.
		return bDeepBelow ? NightRoom : FMath::Max(State.ExposureEV - FMath::Max(Look.BrighterEV, Look.IndoorBrighterEV), NightRoom);
	}
	/** The look file's numbers (data/look.json), and whether the file was read. */
	const FLookConfig& GetLook() const { return Look; }
	bool IsLookFileLoaded() const { return bLookLoaded; }
	/** The Look.Quality step in use (0 Low to 3 Epic) and its name. */
	int32 GetQualityLevel() const { return AppliedQuality; }
	FString GetQualityName() const;
	/** The post-process settings the sky drives (exposure, film, grade); null before the scene is built. */
	const FPostProcessSettings* GetPostProcess() const;
	/** The tone curve drawn now: Unreal's when the wanted one's table is missing. */
	EToneLook GetToneLook() const { return ToneTable ? AppliedTone : EToneLook::Unreal; }
	/** Holds the sky at this hour of the day whatever the sim's clock says (the new game's character screen); < 0 lets go. */
	void SetHourOverride(float Hour) { HourOverride = Hour; }
	float GetHourOverride() const { return HourOverride; }
	/** Times the camera's exposure was made to jump to its target (a time jump, a new game). */
	int32 GetExposureCuts() const { return ExposureCuts; }
	/** The exposure (EV100) the renderer really used for the player's view, -99 before it has one. */
	float GetMeasuredExposure() const { return MeasuredExposureEV; }
	/** Whether the camera's own exposure keeps to what the sky allows it now (the overseer's bias and the lens model aside). */
	bool IsExposureKept() const;
	/** How many times a stuck exposure had its view history reset (WatchExposure). */
	int32 GetExposureHeals() const { return ExposureHeals; }
	/** The title screen's starship stage stands (ATitleStage, docs/design/new-game.md "Title"): the sky's lights,
	 *  atmosphere, fog, clouds, stars, rain and its exposure are put away (the stage brings its own) until it goes. */
	void SetStageMode(bool bOn);
	bool IsStageMode() const { return bStageMode; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FDrop
	{
		FVector Position = FVector::ZeroVector;
		/** Cm per second downward, and a number 0 to 1 that makes this one different from the next. */
		float Speed = 0.0f;
		float Seed = 0.0f;
		/** False while this drop is over a roofed cell. */
		bool bShown = true;
	};

	struct FSplash
	{
		FVector Position = FVector::ZeroVector;
		float Age = 1.0f;
	};

	void BuildScene();
	/** The gas giant in the sky (Sky.GasGiant): made the first time it is wanted, hidden when it is not. */
	void UpdateGasGiant(const FVector& CameraLocation);
	void BuildGasGiant();
	void WatchExposure(float RealDelta);
	void DestroyScene();
	void HideLevelParts();
	void ShowLevelParts();
	void ApplyState(const FSkyState& NewState);
	void LoadLook();
	/** Lays the wanted tone curve on the camera; does nothing while it is the one in use. */
	void ApplyTone();
	void ApplyQuality(int32 Level);
	/** Whether the finer bounced light and the bigger room for textures are on (Look.FineLight; off in smoke tests unless it is 2). */
	static bool WantsFineLight();
	void ApplyWetness(const colony::Sim& Sim, float GameSeconds, float RealDelta);
	void UpdateLightning(const colony::Sim& Sim, float RealDelta);
	// SkySubsystemStorms.cpp.
	void BuildStormClouds();
	void ApplyStormLevel(int32 Level);
	void UpdateStormClouds(const colony::Sim& Sim, const USimSubsystem& Source, float Delta);
	void AdjustAir(FSkyState& Next) const;
	/** Sky.StormAt: a thunderstorm drawn on its way at that distance, whatever the sim's weather (for pictures and tests). */
	void ShowStormAt(const colony::Sim& Sim);
	void UpdateCanopyShare(const colony::Sim& Sim, const USimSubsystem& Source, float RealDelta);
	void StartStormFlash();
	void UpdateStormLightning(float RealDelta);
	float StormFlashEnvelope() const;
	void UpdatePrecipitation(const colony::Sim& Sim, USimSubsystem& Source, float Delta);
	UInstancedStaticMeshComponent* MakeInstanced(UStaticMesh* Mesh);
	UStaticMesh* MakeBox(float X, float Y, float Z, const FLinearColor& Color);
	void RespawnDrop(FDrop& Drop, const colony::Sim& Sim, const USimSubsystem& Source, bool bAnywhere);
	void ResetPrecipitation();
	double GroundZ(const colony::Sim& Sim, const USimSubsystem& Source, double X, double Y) const;

	UPROPERTY()
	TObjectPtr<AActor> Holder;
	UPROPERTY()
	TObjectPtr<UDirectionalLightComponent> Sun;
	UPROPERTY()
	TObjectPtr<UDirectionalLightComponent> Moon;
	UPROPERTY()
	TObjectPtr<UDirectionalLightComponent> Lightning;
	UPROPERTY()
	TObjectPtr<USkyAtmosphereComponent> Atmosphere;
	UPROPERTY()
	TObjectPtr<USkyLightComponent> SkyLight;
	UPROPERTY()
	TObjectPtr<UExponentialHeightFogComponent> Fog;
	UPROPERTY()
	TObjectPtr<UVolumetricCloudComponent> Clouds;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> CloudMaterial;
	/** The tropical clouds (SkyArt commandlet): light marched through them, or taken from their shadow map (Low). */
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> StormMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> StormLowMaterial;
	UPROPERTY()
	TObjectPtr<UPostProcessComponent> Exposure;
	/** The tone curve in use (Look.Tone) and its colour table; no table is Unreal's own look. */
	UPROPERTY()
	TObjectPtr<UTexture2D> ToneTable;
	EToneLook AppliedTone = EToneLook::Unreal;
	bool bToneApplied = false;
	/** Exposure's own actor: the sky's Holder is hidden while the overseer looks into the insect lair, the camera's eye never is. */
	UPROPERTY()
	TObjectPtr<AActor> EyeHolder;
	/** The star dome: a huge sphere round the camera with the star map (made by the SkyArt commandlet; none without it). */
	UPROPERTY()
	TObjectPtr<class UStaticMeshComponent> StarDome;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> StarMaterial;
	UPROPERTY()
	TObjectPtr<class UProceduralMeshComponent> GasGiant;
	/** Sunlight on the gas giant only (lighting channel 1), so the ground under the horizon never shades it. */
	UPROPERTY()
	TObjectPtr<UDirectionalLightComponent> GasGiantSun;
	UPROPERTY()
	TObjectPtr<class UTexture2D> GasGiantMap;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> GasGiantMaterial;
	bool bGasGiantTried = false;
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> RainInstances;
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> SnowInstances;
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> SplashInstances;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMesh>> KeepMeshes;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> SolidMaterial;
	/** The level's own sun, sky light, fog, atmosphere and clouds, put out while ours are in use. */
	TArray<TWeakObjectPtr<USceneComponent>> LevelParts;
	FLookConfig Look;
	/** World height of the map's low ground (its 30th percentile), where the ground mist lies; -1e9 until worked out. */
	double MistBaseZ = -1.0e9;
	bool bMistBaseMoved = false;
	void FindMistBase(const colony::Sim& Sim, const USimSubsystem& Source);
	bool bLookLoaded = false;
	int32 AppliedQuality = -1;
	bool bAppliedFineLight = false;
	int32 ExposureCuts = 0;
	TSharedPtr<FSkyExposureWatch, ESPMode::ThreadSafe> ExposureWatch;
	float MeasuredExposureEV = -99.0f;
	float ExposureStuckSeconds = 0.0f;
	int32 ExposureHeals = 0;
	float HourOverride = -1.0f;
	/** SetStageMode: on, and the sky's parts it hid (shown again when it goes off). */
	bool bStageMode = false;
	TArray<TWeakObjectPtr<USceneComponent>> StageHidden;
	void HideForStage();
	float LastExposureEV = -100.0f;
	/** 0 with the camera outdoors, 1 under a roof; eased so stepping through a door is not a jump. */
	float IndoorShare = 0.0f;
	/** Looking down into the insect lair, or playing somebody who is in it. */
	bool bDeepBelow = false;
	bool bDeepFromAbove = false;
	void UpdateIndoorShare(const colony::Sim& Sim, const USimSubsystem& Source, float RealDelta);

	FSkyState State;
	colony::SkyScene Scene;
	bool bStormClouds = false;
	int32 AppliedStormLevel = -1;
	float StormLayerBottomKm = -1.0f;
	float StormLayerTopKm = -1.0f;
	/** How far the clouds have drifted (km), and the map's middle in the world (km). */
	FVector CloudDrift = FVector::ZeroVector;
	FVector CloudCentre = FVector::ZeroVector;
	/** The flash going on: its place in the world (km, z its height), and what it lights. */
	FVector FlashPlace = FVector::ZeroVector;
	float FlashRadiusKm = 1.0f;
	float FlashPeakLux = 0.0f;
	float FlashPeakLuminance = 0.0f;
	float LastFlashKm = -1.0f;
	int32 FlashStrokes = 1;
	bool bFlashToGround = false;
	bool bFlashLit = false;
	float CanopyShare = 0.0f;
	float CanopyWanted = 0.0f;
	float CanopyCheckIn = 0.0f;
	float ShaftShare = 0.0f;
	TArray<FDrop> Rain;
	TArray<FDrop> Snow;
	TArray<FSplash> Splashes;
	FRandomStream Random = FRandomStream(0x5C1);
	FVector PrecipCentre = FVector::ZeroVector;
	bool bPrecipCentreKnown = false;
	int32 RainDrawn = 0;
	int32 SnowDrawn = 0;
	int32 SplashesDrawn = 0;
	int32 RoofedHidden = 0;
	int32 Flashes = 0;
	float FlashIntensity = 0.0f;
	float FlashAge = 99.0f;
	float NextFlashIn = 6.0f;
	float GroundWet = 0.0f;
	float LastWetnessSeconds = -1.0f;
	int32 FramesApplied = 0;
	int32 BuiltGeneration = -1;
	bool bSceneWanted = false;
	TWeakObjectPtr<USimSubsystem> Bridge;
};
