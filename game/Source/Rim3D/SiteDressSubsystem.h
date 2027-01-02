#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "SiteDressSubsystem.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class UStaticMesh;
class USimSubsystem;
namespace colony { class Sim; }

/**
 * What the places to explore are dressed with (docs/design/explore-sites.md "Dressing", docs/design/structure-kit.md): dirt,
 * puddles, broken tiles, papers and cables, the pipes on the walls, the beams, the ceilings and a crashed ship's outer skin. The sim's rules say which piece lies where (colony::dressSite); here each kind of piece is one instanced mesh
 * for all of them, so a whole laboratory is one draw call a kind, on a few shared texture sheets. Only looks: nothing collides or
 * is saved, and only the building parts (ST_*, and a town's TR_*, PR_*, CR_*, LR_*, RT_*, TP_*) cast shadows. Beams, ceilings and outer roofs are hidden with the roofs.
 *
 * A place is dressed when the camera comes near it and undressed when it is far away. While it is near and something was
 * built, taken down or laid on the map, its pieces are worked out again, and drawn again only if they changed.
 *
 * The factions' towns (docs/design/faction-towns.md) are dressed the same way by colony::dressTown: wall faces, roofs, banners,
 * the town wall and its gate.
 *
 * A piece belongs to a storey of its house (docs/design/faction-towns.md, "Upper floors"): it goes from view with that storey,
 * when the player looks at a lower one or stands on one inside (ULevelsSubsystem).
 *
 * Console: Sites.Dress (0 draws none).
 */
UCLASS()
class RIM3D_API USiteDressSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Pieces drawn now, the instanced meshes that draw them, and pieces whose model is missing (smoke tests). */
	int32 GetPieces() const { return Pieces; }
	int32 GetComponents() const { return Components.Num(); }
	int32 GetMissing() const { return Missing; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	void Clear();
	/** A piece as it stands, and what it goes from view with. */
	struct FLaid
	{
		FTransform Place;
		FName Mesh;
		int32 Level = 0;    // the map level of its storey
		int32 Column = 0;
		bool bOverhead = false;
	};
	struct FKind
	{
		FName Mesh;
		int32 Level = 0;
		bool bOverhead = false;  // goes with the roofs
		bool bOpened = false;    // over the storey somebody is on inside: only its shadow stays
		uint64 Sum = 0;          // of its instances
	};

	void Gather(const colony::Sim& Core, const TArray<int32>& Near);
	void Draw();
	void ShowStoreys(bool bForce);

	TWeakObjectPtr<USimSubsystem> Bridge;
	UPROPERTY(Transient)
	TObjectPtr<AActor> DrawActor;
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UInstancedStaticMeshComponent>> Components;
	TMap<FName, FKind> Kinds;  // of Components
	TArray<FLaid> Laid;
	bool bRoofsShown = true;
	int32 ShownTop = 0;        // the highest storey shown
	uint32 BuiltOpened = 0;    // ULevelsSubsystem::GetOpenedSerial the pieces were drawn for
	const colony::Sim* BuiltSim = nullptr;
	int32 BuiltGeneration = -1;
	uint64 BuiltChanges = 0;   // the map's buildings and floors when the pieces were last worked out
	uint64 BuiltPieces = 0;    // what was drawn, as one number
	TArray<int32> BuiltNear;
	float Waited = 0.0f;
	int32 Pieces = 0;
	int32 Missing = 0;
};
