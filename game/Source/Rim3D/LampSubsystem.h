#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "LampSubsystem.generated.h"

class UMaterialParameterCollection;

/**
 * Tells every lamp in the world how dark it is outside (docs/design/lamps.md): one number in MPC_Lamps, a few times a second.
 * Lamps are off by day, come on one after another at dusk and go out at dawn. `Lamps.Night` 0 to 1 holds it for pictures.
 */
UCLASS()
class ULampSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** 0 broad day .. 1 night, as the lamps have it. */
	float GetNight() const { return Night; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	UPROPERTY()
	TObjectPtr<UMaterialParameterCollection> LampCollection;
	float Night = 1.0f;
	float Written = -1.0f;
	float UntilLook = 0.0f;
};
