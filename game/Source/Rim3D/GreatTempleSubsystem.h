#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "GreatTempleSubsystem.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class UPointLightComponent;
class USceneComponent;
class UStaticMeshComponent;
namespace colony { struct SiteGate; class Sim; }

/** What the drawn temple holds (smoke test `temple`). */
struct FGreatTempleStats
{
	int32 Kinds = 0;
	int32 Instances = 0;
	int32 Lamps = 0;
	int32 LitLamps = 0;
	int32 Moving = 0;  // gates on their way now
	int32 Moved = 0;   // gates seen to open since the temple was drawn
	TArray<FString> Missing;
	double DrawMs = 0.0;
};

/** A burning bowl near the camera (world cm): UFireSubsystem burns it with all the others. */
struct FTempleFlame
{
	FVector Position = FVector::ZeroVector;
	float Size = 0.6f;
	float SpreadCm = 26.0f;
	/** Which lamp of the plan it is: the same flame every frame, though the list is in order of nearness. */
	int32 Bowl = 0;
};

/**
 * Draws the great temple's inside over the map it is (colony::ShipDeck with the rules `TempleDeckRules`, docs/design/great-temple.md):
 * the pieces of the plan the sim has drawn for this world as instanced meshes, real light only from the nearest bowls and candles, and
 * the great gates on their way when the sim has opened them. The gates that are shut, the seals and the doors are things of the sim, so
 * UBuildingSubsystem draws those. Seen from above (the overseer's view) roofs and vaults are left out but still keep the sun off.
 */
UCLASS()
class RIM3D_API UGreatTempleSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	const FGreatTempleStats& GetStats() const { return Stats; }
	bool IsShown() const { return Stage != nullptr; }
	const TArray<FTempleFlame>& GetFlames() const { return Flames; }
	/** The first room of this role in world cm, its floor as the lower side; false when the temple has none or isn't shown. */
	bool FindRoom(const FString& Role, FBox& Out) const;
	/** Moves a gate's model as if the sim had just opened it (smoke test `temple`; nothing changes in the game). */
	bool RehearseGate(const FString& Id);

	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return !IsTemplate(); }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	enum class ELampKind : uint8
	{
		Fire,
		Candle,
		White,
	};

	struct FLamp
	{
		FVector At = FVector::ZeroVector;
		float Lumens = 0.0f;
		float ReachCm = 1000.0f;
		float Seed = 0.0f;
		ELampKind Kind = ELampKind::Fire;
	};

	/** A gate of the plan: where it stands and how it moves. */
	struct FGate
	{
		FString Id;
		FString Thing;
		FVector At = FVector::ZeroVector;
		float YawDegrees = 0.0f;
		bool bOpen = false;
		/** On its way: seconds since it began, and how long it takes. */
		float Passed = -1.0f;
		float Seconds = 5.0f;
		float SwingDegrees = 0.0f;  // 0: it goes up into the wall
		float HeightCm = 0.0f;
		float HalfWidthCm = 0.0f;
	};

	bool Show(const colony::Sim& Sim, const FVector& Origin, int32 Quality);
	void Hide();
	void HideLand(bool bHidden);
	void PickLamps(const FVector& Eye);
	void Flicker(float Seconds);
	void ReadGates(const colony::Sim& Sim, bool bFirst);
	bool StartGate(int32 Index, const colony::Sim& Sim);
	void MoveGate(int32 Index);

	UPROPERTY()
	TObjectPtr<AActor> Stage;
	UPROPERTY()
	TArray<TObjectPtr<UPointLightComponent>> Lights;
	/** Roofs and vaults: not drawn for a camera high above. */
	UPROPERTY()
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Overhead;
	/** One for each gate of `Gates`; null while the sim's own thing stands there or once it is gone. */
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> GateParts;

	TArray<FGate> Gates;
	TArray<FLamp> Lamps;
	TArray<int32> LampOfLight;  // which lamp each of Lights is now
	TArray<FTempleFlame> Flames;
	TMap<FString, FBox> Rooms;
	FGreatTempleStats Stats;
	float SinceLamps = 1.0f;
	int32 ShownTile = -1;
	int32 ShownQuality = -1;
	int32 ShownGeneration = -1;
	bool bOverheadHidden = false;
	bool bLandHidden = false;
};
