#pragma once

#include "CoreMinimal.h"

class UTexture2D;
struct FPostProcessSettings;

/** Which tone curve lays the light on the screen (Settings > Graphics "Picture"; docs/design/look.md "Tone curves"). */
enum class EToneLook : uint8
{
	Unreal,   // the engine's own film curve, exactly as before
	Natural,  // data/looks/natural.cube (default)
	Film      // data/looks/film.cube
};

/** The film settings a look runs on. For ours they only squeeze the light into the table's range; the table does the rest. */
struct FToneFilm
{
	float Slope = 0.88f;
	float Toe = 0.55f;
	float Shoulder = 0.26f;
	float BlackClip = 0.0f;
	float WhiteClip = 0.04f;
};

/** A grade laid on over the season's, before the curve. */
struct FToneGrade
{
	float Saturation = 1.0f;
	float Contrast = 1.0f;
	FLinearColor Gain = FLinearColor::White;
};

namespace ToneLook
{
	extern const TCHAR* const Variable;            // Look.Tone: 0 Unreal, 1 Natural, 2 Film
	extern const TCHAR* const BrightnessVariable;  // Look.Brightness, Look.Contrast, Look.Colour: -50 to 50, 0 as made
	extern const TCHAR* const ContrastVariable;
	extern const TCHAR* const ColourVariable;
	constexpr int32 Default = 1;
	constexpr int32 SliderRange = 50;

	EToneLook Wanted();
	/** The table's file name without ".cube"; null for Unreal's look. */
	const TCHAR* FileName(EToneLook Look);
	/** Reads a .cube table of 16 steps a side and makes the 256 x 16 strip the engine reads. Null, with the reason, if broken. */
	UTexture2D* LoadTable(const FString& Path, FString& OutError);
	/** Sets the film curve and the table on a post process: ours with a table, the engine's own without. */
	void ApplyCurve(FPostProcessSettings& Post, const FToneFilm& Engine, const FToneFilm& Shaper, UTexture2D* Table);
	/** The hour's grade by the sun's height: Dusk while it is low, Night once it is well down, nothing by day. */
	FToneGrade HourGrade(const FToneGrade& Dusk, const FToneGrade& Night, float SunElevationDeg);
	/** What the player's three sliders do. */
	FToneGrade PlayerGrade();
}
