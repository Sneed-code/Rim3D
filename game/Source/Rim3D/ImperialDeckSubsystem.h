#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ImperialDeckSubsystem.generated.h"

class AActor;
class ATitleStage;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USpotLightComponent;
class UStaticMeshComponent;
class UTextureRenderTargetCube;
namespace colony { class Sim; }

/** What the drawn deck holds (smoke test `aboard`). */
struct FImperialDeckStats
{
	int32 Kinds = 0;
	int32 Instances = 0;
	int32 Lamps = 0;
	int32 LitLamps = 0;
	TArray<FString> Missing;
	double DrawMs = 0.0;
};

/** What there is to see from the bridge of the colony's own starship. */
enum class EStarshipOutside : uint8
{
	Nothing,  // the sky and the sea far below, as on the cruiser
	Ground,   // the map it stands on
	Clouds,   // in the air
	Orbit,    // the planet and the stars
};

/**
 * Draws the imperial cruiser's inside over the map it is (colony::ShipDeck, docs/design/imperial-ship.md "Aboard"): the finished
 * rooms, passages and doorways of data/ships/<plan>.json as instanced meshes, with real lamps only near the camera. The doors
 * themselves are things of the sim, so UBuildingSubsystem draws and moves them. While it is viewed, the map's own ground and the
 * land round it are not drawn: outside the panes there is only sky, and the sea far below.
 */
UCLASS()
class RIM3D_API UImperialDeckSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	const FImperialDeckStats& GetStats() const { return Stats; }
	bool IsShown() const { return Stage != nullptr; }
	/** Called just before the view goes to another map: if that is the deck of the starship and it stands on the map drawn now, one
	 *  picture all the way round is taken from its bridge. Its windows show that until one looks from inside again. */
	void RememberOutside(const colony::Sim& Next);
	/** Takes that picture now; false when the starship isn't drawn whole here. */
	bool TakeOutside();
	/** What the starship's windows show now; the smoke test asks for each by itself. */
	EStarshipOutside GetOutside() const { return Outside; }
	void ShowOutside(EStarshipOutside What);
	/** Draws data/ships/<Plan>.json at a place in the world; Tick does it by itself for the deck one is on. */
	bool Show(const FString& Plan, const FVector& Origin, int32 Quality);
	/** Takes it away again. */
	void Hide();

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return !IsTemplate(); }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FLamp
	{
		FVector At = FVector::ZeroVector;
		FRotator Way = FRotator::ZeroRotator;
		FLinearColor Colour = FLinearColor::White;
		float Lumens = 0.0f;
		float SourceCm = 10.0f;
	};

	void LightNearest();
	/** Where the starship is now, for its windows. */
	EStarshipOutside WhereIs(const colony::Sim& Colony) const;
	void ClearOutside();
	/** A mesh round or under the deck that nobody touches and that throws no shadow. */
	UStaticMeshComponent* AddOutside(const TCHAR* Mesh, UMaterialInterface* Material, const FVector& At, const FVector& Scale);
	/** The map's ground and the land beyond it, away while aboard and back afterwards. */
	void HideLand(bool bHidden);

	UPROPERTY()
	TObjectPtr<AActor> Stage;

	UPROPERTY()
	TArray<TObjectPtr<USpotLightComponent>> Lights;

	/** The picture taken from the bridge when the ship stood on the ground (six sides), and how light it was then. */
	UPROPERTY()
	TObjectPtr<UTextureRenderTargetCube> Round;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Dome;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> DomeLook;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> CloudSea;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Sea;
	UPROPERTY()
	TObjectPtr<ATitleStage> Orbit;

	EStarshipOutside Outside = EStarshipOutside::Nothing;
	FQuat RoundTurn = FQuat::Identity;  // from the models' frame to the world the picture was taken in
	float RoundLux = 0.0f;
	bool bRound = false;
	bool bOwnShip = false;  // the deck shown is the colony's own starship
	bool bHeldSky = false;  // we put the sky away for the orbit

	TArray<FLamp> Lamps;
	FImperialDeckStats Stats;
	float SinceLamps = 1.0f;
	int32 ShownTile = -1;
	int32 ShownQuality = -1;
	bool bLandHidden = false;
};
