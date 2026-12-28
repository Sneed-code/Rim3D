#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Templates/Function.h"
#include "Templates/PimplPtr.h"

#include "WildFireSubsystem.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UTexture2D;
class UTextureRenderTarget2D;
class UTextureRenderTargetVolume;
struct FWildFireFrame;

/** A patch of ground that burns, or has burned. */
USTRUCT(BlueprintType)
struct WILDFIRE_API FWildFireSpot
{
	GENERATED_BODY()

	/** On the ground, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wild Fire")
	FVector Where = FVector::ZeroVector;

	/** A square that wide, cm. The fire breaks its edges up by itself. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wild Fire")
	float WideCm = 100.0f;

	/** 0 (going out) to 1 (all ablaze). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wild Fire")
	float Strength = 1.0f;

	/** How high its flames go, cm: 60 short grass, 250 tall reeds, 600 a wood pile. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wild Fire")
	float FlamesCm = 180.0f;

	/** How long what grows or lies there keeps burning once the front has reached it: 0.1 dry grass, 1 logs. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wild Fire")
	float Lasts = 0.5f;

	/** Laid onto the ground there, whatever height Where says. Otherwise a spot well above or below it burns at its own (an upper floor). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wild Fire")
	bool bOnGround = false;
};

/** Something that moves through the fire and parts it, as a capsule. World cm, cm a second. */
struct FWildFireBody
{
	FVector A = FVector::ZeroVector;
	FVector B = FVector::ZeroVector;
	float FatCm = 20.0f;
	FVector Speed = FVector::ZeroVector;
};

/** Something that burns all over: a person, a tree's trunk, or (bAir) the space its crown fills. */
struct FWildFireShape
{
	FWildFireBody Body;
	/** 0 (going out) to 1 (all ablaze). */
	float Burn = 1.0f;
	/** Nothing solid: fire and air go through, and it burns in clumps all through it. */
	bool bAir = false;
};

/** A box of cells the fire asks to have filled with what is solid in it. Each column's lowest cell lies on the ground there. */
struct FWildFireSolidsBox
{
	/** Its low corner, cm. Its height is only that of the ground in its middle. */
	FVector Low = FVector::ZeroVector;
	float CellCm = 8.5f;
	/** x first, then y, then z. */
	FIntVector Cells = FIntVector::ZeroValue;

	FVector Middle() const { return Low + FVector(Cells.X, Cells.Y, 0.0) * (0.5 * static_cast<double>(CellCm)); }
};

/** Fills the box: a byte a cell, 255 solid, 0 open. It is run on a worker thread: it may not touch the world, only what it has brought. */
using FWildFireFill = TFunction<void(TArray<uint8>& Solid)>;

/**
 * Fire over any stretch of ground (README.md): say what burns, and there are flames, embers, smoke lit from below, light on what stands
 * around, and black ground behind. All of it is worked out live on the graphics card, and it costs about the same however much burns:
 * one fire close to the eye, that goes round walls and people; four more of different sizes that always burn out of sight, and
 * that every other flame is taken from, a moment ago; one box of smoke; and a map of where in the burning ground the front is now.
 *
 * Needs nothing but its materials (commandlet WildFireArt). Nothing of the game it is used in.
 *
 * Console: WildFire.Enable, WildFire.Steps, WildFire.Bright, WildFire.Smoke, WildFire.Embers, WildFire.Near.
 */
UCLASS()
class WILDFIRE_API UWildFireSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	UWildFireSubsystem();

	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** There are materials, and a graphics card to work it out on. */
	UFUNCTION(BlueprintCallable, Category = "Wild Fire")
	bool IsReady();

	/** All that burns, of what Owner looks after. Takes the place of what it said before; an empty list puts it out. */
	UFUNCTION(BlueprintCallable, Category = "Wild Fire")
	void SetFires(const UObject* Owner, const TArray<FWildFireSpot>& Spots);

	/** All that has burned and stays black, of what Owner looks after. What burns now is black behind the front anyway. */
	UFUNCTION(BlueprintCallable, Category = "Wild Fire")
	void SetBurnt(const UObject* Owner, const TArray<FWildFireSpot>& Spots);

	/** One flame by itself: a torch, a campfire, a burning barrel. Said again it moves; no taller than 0 puts it out. */
	UFUNCTION(BlueprintCallable, Category = "Wild Fire")
	void SetFlame(const UObject* Owner, int64 Key, const FVector& Foot, float TallCm, float WideCm);

	/** Something that burns all over, and may be on the move: its flames cling to it and trail behind. Said again it moves; a Burn of 0 puts it
	 *  out. Close to the eye its fire is worked out round it, farther off a few flames stand for it. */
	void SetShape(const UObject* Owner, int64 Key, const FWildFireShape& Shape);

	/** Everything Owner has said is forgotten. */
	UFUNCTION(BlueprintCallable, Category = "Wild Fire")
	void Forget(const UObject* Owner);

	/** Everything is gone at once (another map, another place). */
	UFUNCTION(BlueprintCallable, Category = "Wild Fire")
	void Clear();

	/** The wind, cm a second. */
	UFUNCTION(BlueprintCallable, Category = "Wild Fire")
	void SetWind(const FVector& CmPerSecond) { Wind = CmPerSecond; }

	/** How fast its time goes: 0 holds it still. */
	UFUNCTION(BlueprintCallable, Category = "Wild Fire")
	void SetPace(float InPace) { Pace = FMath::Max(0.0f, InPace); }

	/** What lights the smoke: the way to the sun, and how bright a white wall in the sun and one in the shade are next to what the screen
	 *  shows as white. Never said: worked out from the level's first directional light. */
	UFUNCTION(BlueprintCallable, Category = "Wild Fire")
	void SetDaylight(const FVector& ToSun, const FLinearColor& SunLight, const FLinearColor& SkyLight);

	/** How many point lights of its own shine from the fire (0: the game has lights there already). */
	UFUNCTION(BlueprintCallable, Category = "Wild Fire")
	void SetLights(int32 Most) { MostLights = FMath::Clamp(Most, 0, 32); }

	/** How high the ground is there, world cm. Not set: found by tracing down through the level. */
	TFunction<double(double X, double Y)> Ground;

	/** What is solid in a box: collected now, filled in later on a worker thread. Not set: found by asking the level's collision. */
	TFunction<FWildFireFill(const FWildFireSolidsBox& Box)> Solids;

	/** Changes when what is solid in that box does. Not set: looked at again every second. */
	TFunction<uint64(const FWildFireSolidsBox& Box)> SolidsKey;

	/** Who and what moves there. Not set: every pawn. */
	TFunction<void(const FBox& Around, TArray<FWildFireBody>& Out)> Bodies;

	// --- For tests and screens ---
	int32 GetBurning() const { return BurningCells; }
	int32 GetFlames() const { return Flames.Num(); }
	int32 GetShapes() const { return Shapes.Num(); }
	/** Of those, how many the near fire was worked out round in the last frame. */
	int32 GetShapesNear() const { return ShapesNear; }
	int32 GetFlamesShown() const { return FlamesShown; }
	int32 GetEmbers() const { return Embers.Num(); }
	/** Steps worked out so far of the near fire, the stock and the smoke. */
	int64 GetNearSteps() const { return NearSteps; }
	int64 GetStockSteps() const { return StockSteps; }
	int64 GetSmokeSteps() const { return SmokeSteps; }
	/** How much of the fire near the eye is the one worked out there (0 to 1). */
	float GetNearShown() const { return NearOn; }
	bool IsShown() const { return bShown; }
	/** The middle of the near fire's box, cm. */
	FVector GetNearMiddle() const;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FGpu;
	struct FOwned
	{
		TArray<FWildFireSpot> Burning;
		TArray<FWildFireSpot> Burnt;
	};
	struct FFlame
	{
		FVector Foot = FVector::ZeroVector;
		float TallCm = 0.0f;
		float WideCm = 0.0f;
		float Shown = 0.0f;
		float Turn = 0.0f;
		/** How far its top trails behind, cm. */
		FVector Lean = FVector::ZeroVector;
		/** 1: the near fire has taken its place, it isn't drawn. */
		float Hushed = 0.0f;
		/** It hangs in branches or on a body: its foot is ragged. */
		bool bLoose = false;
		TWeakObjectPtr<UStaticMeshComponent> Mesh;
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
	};
	struct FShape
	{
		FWildFireShape Said;
		/** Of its flames' keys. */
		int64 Number = 0;
		FVector Trail = FVector::ZeroVector;   // its speed, eased, cm a second
		float High = 0.0f;                     // metres its middle is over the ground
		bool bFar = false;
	};
	struct FEmber
	{
		FVector3f At = FVector3f::ZeroVector;     // metres, in the fire's own space
		FVector3f Speed = FVector3f::ZeroVector;
		float Age = 0.0f;
		float Life = 1.0f;
		float Size = 0.01f;
		float Seed = 0.0f;
	};
	struct FNearSolids;

	bool EnsureScene();
	void Teardown();
	UStaticMeshComponent* MakeCube(UMaterialInterface* Material, TObjectPtr<UMaterialInstanceDynamic>& Own);
	FVector3f ToField(const FVector& World) const { return FVector3f((World - Origin) * 0.01); }
	FVector ToWorld(const FVector3f& Field) const { return Origin + FVector(Field) * 100.0; }
	void FillCells();
	void FollowEye(const FVector3f& Eye);
	void RefreshGround();
	double GroundAt(double X, double Y) const;
	void TendNear(const FVector3f& Eye, const FVector3f& Look, float Delta, FWildFireFrame& Frame);
	void TendSmoke(const FVector3f& Eye, float Delta, FWildFireFrame& Frame);
	void TendSolids(float Delta, FWildFireFrame& Frame);
	void TendBodies(FWildFireFrame& Frame);
	void TendShapes(const FVector& Eye, float Delta);
	float GroundUnder(const FVector3f& Field) const;
	FWildFireFill LevelSolids(const FWildFireSolidsBox& Box) const;
	void Draw(const FVector3f& Eye);
	void DrawFlames(const FVector& Eye, float Delta);
	void TendEmbers(const FVector3f& Eye, float Delta);
	void TendLights(const FVector3f& Eye, float Delta);
	void LookForSun();

	UPROPERTY()
	TObjectPtr<AActor> Holder;
	UPROPERTY()
	TObjectPtr<UStaticMesh> Cube;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> FireMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> FlameMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> EmberMaterial;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> FireMesh;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> FireOwn;
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> EmberMesh;
	UPROPERTY()
	TArray<TObjectPtr<UPointLightComponent>> Lights;
	UPROPERTY()
	TObjectPtr<UTextureRenderTargetVolume> NearLook;
	UPROPERTY()
	TObjectPtr<UTextureRenderTargetVolume> StockLook;
	UPROPERTY()
	TObjectPtr<UTextureRenderTargetVolume> SmokeLook;
	UPROPERTY()
	TObjectPtr<UTextureRenderTarget2D> MapLook;
	UPROPERTY()
	TObjectPtr<UTextureRenderTarget2D> ReachLook;
	UPROPERTY()
	TObjectPtr<UTexture2D> GroundLook;

	TPimplPtr<FGpu> Gpu;
	TMap<TWeakObjectPtr<const UObject>, FOwned> Owned;
	TMap<TPair<TWeakObjectPtr<const UObject>, int64>, FFlame> Flames;
	TMap<TPair<TWeakObjectPtr<const UObject>, int64>, FShape> Shapes;
	int64 LastShape = 0;
	int32 ShapesNear = 0;
	TArray<FEmber> Embers;
	FRandomStream Random = FRandomStream(0x51F1);
	bool bArtTried = false;

	/** Where the fire's own space has its middle, world cm; metres from there on. */
	FVector Origin = FVector::ZeroVector;
	bool bPlaced = false;
	bool bCellsNew = false;
	bool bFreshMap = true;
	bool bMapMade = false;
	bool bShown = false;
	/** The map's low corner, metres (a whole number of them). */
	FIntPoint MapLow = FIntPoint::ZeroValue;
	FIntPoint MapMoved = FIntPoint::ZeroValue;   // metres since the last frame sent
	TArray<uint32> Cells;
	/** What burns, in the map now: middle (metres), strength. */
	TArray<FVector4f> Burning;
	FBox2f BurntBox = FBox2f(ForceInit);
	FBox2f FireBox = FBox2f(ForceInit);
	float Tallest = 0.0f;
	float LowestGround = 0.0f;
	float HighestGround = 0.0f;
	int32 BurningCells = 0;
	TArray<float> GroundCells;                   // metres, in the fire's own space
	TArray<uint8> GroundTold;                    // 1: a fire there says how high it is (an upper floor)
	int32 GroundRow = 0;
	bool bGroundKnown = false;                   // looked at all over once
	/** A light's place in the fire: the block it shines from, and how bright it is by now. */
	struct FLightHold
	{
		FIntPoint Block = FIntPoint::ZeroValue;
		float Shown = 0.0f;
		bool bHeld = false;
	};
	TArray<FLightHold> LightHolds;

	FVector Wind = FVector(120.0, 60.0, 0.0);
	float Pace = 1.0f;
	float Clock = 0.0f;
	float SinceFire = 1000.0f;
	float StockOwed = 0.0f;
	float SmokeOwed = 0.0f;
	float MapOwed = 0.0f;
	int32 Moment = 0;
	int64 NearSteps = 0;
	int64 StockSteps = 0;
	int64 SmokeSteps = 0;
	int32 FlamesShown = 0;

	FIntVector NearLow = FIntVector::ZeroValue;   // cells
	bool bNearRuns = false;
	float NearOn = 0.0f;
	float NearRan = 0.0f;
	FIntPoint SmokeLow = FIntPoint::ZeroValue;    // cells
	bool bSmokeRuns = false;
	TSharedPtr<FNearSolids, ESPMode::ThreadSafe> Asked;
	FIntVector SolidsLow = FIntVector::ZeroValue;
	bool bSolidsKnown = false;
	uint64 SolidsSeen = 0;
	float SolidsAge = 0.0f;

	bool bDaylightSaid = false;
	FVector3f ToSun = FVector3f(0.3f, 0.2f, 0.9f);
	FLinearColor SunLight = FLinearColor::Black;
	FLinearColor SkyLight = FLinearColor(0.03f, 0.034f, 0.042f);
	int32 MostLights = 8;
	float EmbersOwed = 0.0f;
	bool bEmbersUp = false;
};
