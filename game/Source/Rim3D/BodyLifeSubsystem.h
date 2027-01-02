#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/BodyLife.h"

#include <vector>

#include "BodyLifeSubsystem.generated.h"

class USimSubsystem;
namespace colony { struct Event; }

/**
 * Makes people look alive (docs/design/body-life.md), all cosmetic: heads turn to what matters near them, people duck and
 * look at a bang, breathe hard after running, lean into slopes, wind and heavy loads, and shiver in the cold. The rules
 * are colony::BodyLife; this feeds it the people drawn near the camera and hands each its angles (FSimPawnAnimInputs::Life),
 * which FSimPawnLifeNode lays on the bones over whatever clip plays.
 *
 * Console: BodyLife.Enable, BodyLife.Metres (how near the camera), BodyLife.Max (how many at most).
 */
UCLASS()
class RIM3D_API UBodyLifeSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** For the smoke tests: the rules' own state, and the people it moves now. */
	const colony::BodyLife& GetLife() const { return Life; }
	/** A scene says where somebody looks (kNoEntity: straight ahead), until Undirect(). */
	void Direct(colony::Entity Who, colony::Entity At) { Life.direct(Who, At); }
	void FeelsNow(colony::Entity Who, colony::LookFeel Feel, float Amount) { Life.feelsNow(Who, Feel, Amount); }
	void Undirect() { Life.undirect(); }
	int32 GetAlive() const { return static_cast<int32>(Bodies.size()); }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	void OnSimEvent(const colony::Event& Event);

	TWeakObjectPtr<USimSubsystem> Bridge;
	FDelegateHandle EventHandle;
	colony::BodyLife Life;
	std::vector<colony::BodyLifeBody> Bodies;
	int32 BuiltGeneration = -1;
	/** People given angles last frame, to be let go of when they leave the list. */
	TSet<uint32> Given;
};
