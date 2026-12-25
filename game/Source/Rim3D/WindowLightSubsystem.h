#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/DrawBudget.h"

#include "WindowLightSubsystem.generated.h"

class AActor;
class URectLightComponent;
class USimSubsystem;
namespace colony { class Sim; }

/**
 * Daylight through windows (docs/design/windows.md "Drawing"): the sim lets the sky's light into a roofed room through each
 * window (Lights::windowShareAt), and this draws it. The nearest `Windows.MaxLights` windows with open sky on one side and a
 * roofed room on the other get a rect light the size of the opening, just inside the wall and facing into the room, as bright
 * as a patch of sky (`Windows.LightCd` candelas times the sim's sky glow now, so it follows the day and the weather). The
 * nearest `Windows.ShadowLights` cast shadows. Cosmetic only.
 *
 * The same for the glass of the premade buildings (Lights::daylight: glazed and louvred walls on any storey, skylights,
 * light.md): panes side by side share one light as long as they are, a skylight's faces down. And for a door standing open
 * to the day, as wide as the whole door and as bright as it is open (`Windows.DoorShare` of a window's).
 *
 * Console: Windows.Lights (0 off), Windows.MaxLights, Windows.ShadowLights, Windows.LightCd.
 */
UCLASS()
class RIM3D_API UWindowLightSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** How many window lights are shining now (smoke tests). */
	int32 GetShining() const { return Shining; }

private:
	/** One light wanted: a window, a run of panes or an open door. */
	struct FOpening
	{
		FVector Position = FVector::ZeroVector;
		FVector Inward = FVector::ForwardVector;
		uint64 Key = 0;
		float WidthCm = 70.0f;
		float HeightCm = 110.0f;
		float ReachCm = 1000.0f;
		/** Times a plain window's candelas. */
		float Bright = 1.0f;
	};

	void Teardown();
	/** The panes of the sim's Lights::daylight, side by side ones joined; read again when the sim's light layer was. */
	void ReadPanes(const colony::Sim& Sim, const USimSubsystem& Source);
	void AddOpenDoors(const colony::Sim& Sim, const USimSubsystem& Source, TArray<FOpening>& Out) const;

	TArray<FOpening> Panes;
	const colony::Sim* PanesSim = nullptr;
	uint64 PanesRebuild = ~0ULL;
	FVector PanesOrigin = FVector::ZeroVector;

	UPROPERTY()
	TObjectPtr<AActor> Holder;

	UPROPERTY()
	TArray<TObjectPtr<URectLightComponent>> Lights;
	/** Which window each of them is at now. */
	colony::draw::LightBudget LightBudget;

	TWeakObjectPtr<USimSubsystem> Bridge;
	int32 Shining = 0;
};
