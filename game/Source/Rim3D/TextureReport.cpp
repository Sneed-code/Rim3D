#include "TextureReport.h"

#include "ContentStreaming.h"
#include "DynamicRHI.h"
#include "Engine/Texture.h"
#include "HAL/IConsoleManager.h"
#include "RHIStats.h"
#include "UObject/UObjectIterator.h"

DEFINE_LOG_CATEGORY_STATIC(LogTextureReport, Log, All);

namespace
{
	constexpr double TexReportMB = 1024.0 * 1024.0;

	FAutoConsoleCommand GTexReportCommand(
		TEXT("Perf.Textures"), TEXT("Writes to the log what the textures take of the graphics memory, and the forty largest."),
		FConsoleCommandDelegate::CreateLambda([]() { TextureReport::Measure(40); }));
}

TextureReport::FFigures TextureReport::Measure(int32 Largest)
{
	struct FRow
	{
		const UTexture* Texture = nullptr;
		uint32 Bytes = 0;
		bool bFixed = false;
	};
	FFigures Out;
	TArray<FRow> Rows;
	for (TObjectIterator<UTexture> It; It; ++It)
	{
		const UTexture* Texture = *It;
		if (!IsValid(Texture) || Texture->HasAnyFlags(RF_ClassDefaultObject))
		{
			continue;
		}
		FRow& Row = Rows.AddDefaulted_GetRef();
		Row.Texture = Texture;
		Row.Bytes = Texture->CalcTextureMemorySizeEnum(TMC_ResidentMips);
		Row.bFixed = Texture->NeverStream || !Texture->IsStreamable();
		Out.LoadedMB += Row.Bytes / TexReportMB;
		Out.FixedMB += Row.bFixed ? Row.Bytes / TexReportMB : 0.0;
	}
	Out.Textures = Rows.Num();
	const IRenderAssetStreamingManager& Streaming = IStreamingManager::Get().GetRenderAssetStreamingManager();
	Out.PoolMB = static_cast<double>(Streaming.GetPoolSize()) / TexReportMB;
	Out.WantedMB = static_cast<double>(Streaming.GetRequiredPoolSize()) / TexReportMB;
	Out.MostWantedMB = static_cast<double>(Streaming.GetMaxEverRequired()) / TexReportMB;
	UE_LOG(LogTextureReport, Display, TEXT("Textures: %d loaded, %.0f MB (%.0f MB of it fixed). Pool %.0f MB, wanted now %.0f MB, at most %.0f MB: %s"), Out.Textures,
		Out.LoadedMB, Out.FixedMB, Out.PoolMB, Out.WantedMB, Out.MostWantedMB, Out.Fits() ? TEXT("fits") : TEXT("TOO SMALL, textures get blurry"));
	Rows.Sort([](const FRow& A, const FRow& B) { return A.Bytes > B.Bytes; });
	for (int32 I = 0; I < FMath::Min(Largest, Rows.Num()); ++I)
	{
		UE_LOG(LogTextureReport, Display, TEXT("  %7.1f MB  %5.0f x %-5.0f %s %s"), Rows[I].Bytes / TexReportMB, Rows[I].Texture->GetSurfaceWidth(), Rows[I].Texture->GetSurfaceHeight(),
			Rows[I].bFixed ? TEXT("fixed ") : TEXT("stream"), *Rows[I].Texture->GetPathName());
	}
	return Out;
}

float TextureReport::PoolFor(float WantedMB)
{
	FTextureMemoryStats Card;
	if (GDynamicRHI)
	{
		GDynamicRHI->RHIGetTextureMemoryStats(Card);
	}
	const double CardMB = static_cast<double>(Card.DedicatedVideoMemory) / TexReportMB;
	// Unknown (nothing drawn, some drivers): the engine's own size for its best step.
	return CardMB > 0.0 ? FMath::Min(WantedMB, FMath::Max(static_cast<float>(CardMB * 0.25), 800.0f)) : FMath::Min(WantedMB, 1000.0f);
}
