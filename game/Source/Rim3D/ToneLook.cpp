#include "ToneLook.h"

#include "Engine/Scene.h"
#include "Engine/Texture2D.h"
#include "HAL/IConsoleManager.h"
#include "Math/Float16Color.h"
#include "Misc/FileHelper.h"
#include "TextureResource.h"

namespace
{
	constexpr int32 ToneTableSize = 16;

	TAutoConsoleVariable<int32> GToneLook(
		TEXT("Look.Tone"), ToneLook::Default, TEXT("How light becomes picture: 0 Unreal's film curve, 1 Natural (open shadows, true colours), 2 Film-like."), ECVF_Default);
	TAutoConsoleVariable<int32> GToneBrightness(TEXT("Look.Brightness"), 0, TEXT("The picture's brightness, -50 to 50 (0 as made)."), ECVF_Default);
	TAutoConsoleVariable<int32> GToneContrast(TEXT("Look.Contrast"), 0, TEXT("The picture's contrast, -50 to 50 (0 as made)."), ECVF_Default);
	TAutoConsoleVariable<int32> GToneColour(TEXT("Look.Colour"), 0, TEXT("How strong the picture's colours are, -50 to 50 (0 as made)."), ECVF_Default);

	float ToneSlider(const TAutoConsoleVariable<int32>& Var)
	{
		return FMath::Clamp(static_cast<float>(Var.GetValueOnGameThread()) / static_cast<float>(ToneLook::SliderRange), -1.0f, 1.0f);
	}

	FToneGrade ToneBlend(const FToneGrade& From, const FToneGrade& To, float Share)
	{
		FToneGrade Out;
		Out.Saturation = FMath::Lerp(From.Saturation, To.Saturation, Share);
		Out.Contrast = FMath::Lerp(From.Contrast, To.Contrast, Share);
		Out.Gain = FMath::Lerp(From.Gain, To.Gain, Share);
		return Out;
	}
}

namespace ToneLook
{
	const TCHAR* const Variable = TEXT("Look.Tone");
	const TCHAR* const BrightnessVariable = TEXT("Look.Brightness");
	const TCHAR* const ContrastVariable = TEXT("Look.Contrast");
	const TCHAR* const ColourVariable = TEXT("Look.Colour");

	EToneLook Wanted()
	{
		return static_cast<EToneLook>(FMath::Clamp(GToneLook.GetValueOnGameThread(), 0, 2));
	}

	const TCHAR* FileName(EToneLook Look)
	{
		switch (Look)
		{
		case EToneLook::Natural: return TEXT("natural");
		case EToneLook::Film: return TEXT("film");
		default: return nullptr;
		}
	}

	UTexture2D* LoadTable(const FString& Path, FString& OutError)
	{
		TArray<FString> Lines;
		if (!FFileHelper::LoadFileToStringArray(Lines, *Path))
		{
			OutError = FString::Printf(TEXT("%s not found"), *Path);
			return nullptr;
		}
		// Red runs fastest, then green, then blue, as every .cube file.
		TArray<FLinearColor> Colours;
		for (const FString& Line : Lines)
		{
			TArray<FString> Parts;
			Line.ParseIntoArrayWS(Parts);
			if (Parts.Num() == 3 && Parts[0].IsNumeric())
			{
				Colours.Emplace(FCString::Atof(*Parts[0]), FCString::Atof(*Parts[1]), FCString::Atof(*Parts[2]));
			}
		}
		constexpr int32 Steps = ToneTableSize;
		if (Colours.Num() != Steps * Steps * Steps)
		{
			OutError = FString::Printf(TEXT("%s holds %d colours, not %d"), *Path, Colours.Num(), Steps * Steps * Steps);
			return nullptr;
		}
		UTexture2D* Table = UTexture2D::CreateTransient(Steps * Steps, Steps, PF_FloatRGBA);
		if (!Table)
		{
			OutError = TEXT("no texture");
			return nullptr;
		}
		Table->SRGB = false;
		Table->Filter = TF_Bilinear;
		Table->AddressX = TA_Clamp;
		Table->AddressY = TA_Clamp;
		Table->NeverStream = true;
		Table->LODGroup = TEXTUREGROUP_ColorLookupTable;
		// The strip: one 16 x 16 square per step of blue, red to the right, green downwards.
		FTexture2DMipMap& Mip = Table->GetPlatformData()->Mips[0];
		FFloat16Color* Pixels = static_cast<FFloat16Color*>(Mip.BulkData.Lock(LOCK_READ_WRITE));
		for (int32 Blue = 0; Blue < Steps; ++Blue)
		{
			for (int32 Green = 0; Green < Steps; ++Green)
			{
				for (int32 Red = 0; Red < Steps; ++Red)
				{
					Pixels[Green * Steps * Steps + Blue * Steps + Red] = FFloat16Color(Colours[(Blue * Steps + Green) * Steps + Red]);
				}
			}
		}
		Mip.BulkData.Unlock();
		Table->UpdateResource();
		return Table;
	}

	void ApplyCurve(FPostProcessSettings& Post, const FToneFilm& Engine, const FToneFilm& Shaper, UTexture2D* Table)
	{
		const bool bOurs = Table != nullptr;
		const FToneFilm& Film = bOurs ? Shaper : Engine;
		Post.bOverride_FilmSlope = true;
		Post.FilmSlope = Film.Slope;
		Post.bOverride_FilmToe = true;
		Post.FilmToe = Film.Toe;
		Post.bOverride_FilmShoulder = true;
		Post.FilmShoulder = Film.Shoulder;
		Post.bOverride_FilmBlackClip = true;
		Post.FilmBlackClip = Film.BlackClip;
		Post.bOverride_FilmWhiteClip = true;
		Post.FilmWhiteClip = Film.WhiteClip;
		// The engine's two colour tricks for its own curve would be undone wrongly by the table.
		Post.bOverride_BlueCorrection = bOurs;
		Post.BlueCorrection = bOurs ? 0.0f : 0.6f;
		Post.bOverride_ExpandGamut = bOurs;
		Post.ExpandGamut = bOurs ? 0.0f : 1.0f;
		Post.bOverride_ColorGradingLUT = bOurs;
		Post.ColorGradingLUT = Table;
		Post.bOverride_ColorGradingIntensity = bOurs;
		Post.ColorGradingIntensity = 1.0f;
	}

	FToneGrade HourGrade(const FToneGrade& Dusk, const FToneGrade& Night, float SunElevationDeg)
	{
		const float Low = 1.0f - FMath::SmoothStep(4.0f, 16.0f, SunElevationDeg);
		const float Dark = 1.0f - FMath::SmoothStep(-10.0f, -3.0f, SunElevationDeg);
		return ToneBlend(ToneBlend(FToneGrade(), Dusk, Low), Night, Dark);
	}

	FToneGrade PlayerGrade()
	{
		FToneGrade Out;
		Out.Saturation = 1.0f + 0.5f * ToneSlider(GToneColour);
		Out.Contrast = 1.0f + 0.25f * ToneSlider(GToneContrast);
		const float Gain = FMath::Pow(2.0f, ToneSlider(GToneBrightness));
		Out.Gain = FLinearColor(Gain, Gain, Gain);
		return Out;
	}
}
