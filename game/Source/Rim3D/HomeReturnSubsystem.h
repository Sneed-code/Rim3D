#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Events.h"

#include "HomeReturnSubsystem.generated.h"

class USimSubsystem;

/**
 * The way home at a quest's end (docs/design/fast-travel.md "The way home"): the picture goes black, a line says who came home and
 * how, and it comes back with everybody standing or lying at the colony. The sim decides when (Sim::homeReturn, darkAt) and moves
 * them while it is black. This only draws the dark, over everything.
 */
UCLASS()
class RIM3D_API UHomeReturnSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** How dark it is now, 0 to 1, and the darkest it has been since the game began (the smoke asks). */
	float GetDark() const { return Dark; }
	float GetDarkest() const { return Darkest; }
	/** The line in the dark. */
	const FString& GetLine() const { return Line; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	void OnSimEvent(const colony::Event& Event);
	void Draw() const;

	float Dark = 0.0f;
	float Darkest = 0.0f;
	float LineShown = 0.0f;  // 0 to 1, real time
	FString Line;
	FDelegateHandle EventHandle;
	TWeakObjectPtr<USimSubsystem> BridgeSource;
};
