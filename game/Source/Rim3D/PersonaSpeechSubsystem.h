#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Events.h"

#include "PersonaSpeechSubsystem.generated.h"

class USimSubsystem;

/**
 * What the ship's persona says by itself, on the screen for as long as it takes to read (docs/design/persona.md): its name and its
 * words low in the middle, in both views, one after the other. All of it is on its page of the profile as well
 * (UCharacterProfileSubsystem), so nothing is lost by looking away. Console: Persona.UI 0|1.
 */
UCLASS()
class RIM3D_API UPersonaSpeechSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Lines shown since the world began (smoke test `profile`). */
	int32 GetShown() const { return Shown; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	void OnSimEvent(const colony::Event& Event);

	struct FSpeechLine
	{
		FString Name;
		FString Text;
		float Seconds = 0.0f;
	};
	TArray<FSpeechLine> Waiting;
	float Into = 0.0f;
	int32 Shown = 0;
	int32 SpeechGeneration = -1;

	FDelegateHandle EventHandle;
	TWeakObjectPtr<USimSubsystem> EventSource;
};
