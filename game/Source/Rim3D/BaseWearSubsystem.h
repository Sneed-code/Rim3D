#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include <cstdint>
#include <vector>

#include "BaseWearSubsystem.generated.h"

class UMaterialParameterCollection;
class USimSubsystem;
class UTexture2D;
namespace colony { class Map; class Sim; }

/**
 * Draws how bases age (docs/design/base-wear.md). The sim keeps the marks (colony::BaseWear: rain stains, moss, scuffs,
 * soot, worn floors, old roofs); this copies them into two textures and the ground's height into a third, one texel a cell,
 * which the WetLookWear node in every building material looks up by world position. So no piece is ever drawn again for its
 * wear and there is nothing per instance: however big the base, it is a few textures rewritten once a game hour, a storey a
 * frame and only the rows that changed.
 *
 * It also says what each cell is made of, for the surface detail new builds have before any weather.
 *
 * Graphics options Gfx.SurfaceDetail and Gfx.BaseWear (Off, Low, High: how strongly each shows). Console: Wear.Dump, Wear.Strength (for looking at).
 */
UCLASS()
class RIM3D_API UBaseWearSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& InCollection) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** One line on the state of things, for the log (Wear.Dump). */
	FString Describe() const;
	/** True once the textures and the collection were found and can be written. */
	bool IsReady() const { return bUsable; }
	int32 GetUploads() const { return Uploads; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** A texture of ours and what it holds: CoverSize across, four bytes a texel. */
	struct FSheet
	{
		TArray<uint8> Texels;
		/** Rows changed since they were last sent. */
		int32 DirtyFrom = MAX_int32;
		int32 DirtyTo = -1;
		/** The texture's GPU copy last sent to (a new one has lost everything). */
		const void* Sent = nullptr;
	};

	void LoadAssets();
	/** Copies `Width` x `Height` texels into a sheet at X, Y and notes the rows that changed. */
	static void Put(FSheet& Sheet, const uint8* From, int32 Width, int32 Height, int32 X, int32 Y);
	static void Clear(FSheet& Sheet, int32 Width, int32 Height, int32 X, int32 Y);
	void Send(FSheet& Sheet, UTexture2D* Texture);
	void WriteHeights(const colony::Map& Map);
	/** What each cell of a storey is made of, with the ground's height, into the height sheet at X, Y. */
	void WriteKinds(const colony::Sim& Sim, int32 Level, int32 X, int32 Y);
	void WriteLevel(const colony::Sim& Sim, int32 Level);
	void PushParameters();

	TWeakObjectPtr<USimSubsystem> Bridge;
	UPROPERTY()
	TObjectPtr<UMaterialParameterCollection> Collection;
	UPROPERTY()
	TObjectPtr<UTexture2D> PiecesTexture;
	UPROPERTY()
	TObjectPtr<UTexture2D> GroundTexture;
	UPROPERTY()
	TObjectPtr<UTexture2D> HeightTexture;
	FSheet Pieces;
	FSheet Ground;
	FSheet Heights;
	bool bAssetsTried = false;
	bool bUsable = false;

	std::vector<uint8_t> LevelPieces;
	std::vector<uint8_t> LevelGround;
	std::vector<uint8_t> LevelKinds;
	/** The ground's height by cell as it goes into the texture (WetnessShared.h), and a storey ready to be put there. */
	TArray<float> GroundSteps;
	TArray<float> Packed;
	int32 BuiltGeneration = -1;
	uint64 WearChanges = ~0ULL;
	uint64 BuildingChanges = ~0ULL;
	uint64 EarthChanges = ~0ULL;
	uint64 FloorChanges = ~0ULL;
	/** The next storey to write, one a frame; kLevels when all are up to date. */
	int32 NextLevel = 0;
	/** Cells between the storeys' parts of the textures; 0 on a map too big for more than the ground level. */
	int32 Stride = 0;
	float SinceWrite = 0.0f;
	float WrittenStrength = -1.0f;
	float WrittenDetail = -1.0f;
	int32 WrittenStride = -1;
	int32 Uploads = 0;
	int32 Writes = 0;
	float LastWriteMs = 0.0f;
	bool bLevelShown[4] = {false, false, false, false};
	bool bKindsShown[4] = {false, false, false, false};
};
