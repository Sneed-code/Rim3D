#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "SkinDetailSubsystem.generated.h"

class UMaterialParameterCollection;

/** Names shared with the SkinRules commandlet, which makes the collection. */
inline const TCHAR* const SkinDetailCollectionName = TEXT("MPC_MH_SkinDetail");
inline const FName SkinDetailOnParam(TEXT("SkinDetailOn"));
/** The option (1 on, 0 the skin as it was before the skin rules), kept with the graphics options. */
inline const TCHAR* const SkinDetailVariable = TEXT("Pawns.SkinDetail");

/** Whether the new skin detail is on (Pawns.SkinDetail). */
bool IsSkinDetailOn();

/**
 * The "New skin detail" tick box (sneed 2026-12-23: "tickbox options so i can see before after and we keep old stuff if the
 * new stuff is bad"; docs/design/skin-rules.md): one switch the skin material reads for every pawn at once, live. Off
 * is the old skin exactly: its own maps are still what the material starts from.
 */
UCLASS()
class USkinDetailSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual TStatId GetStatId() const override;

private:
	UPROPERTY()
	TObjectPtr<UMaterialParameterCollection> Collection;
	bool bLookedForCollection = false;
	int32 Shown = -1;
};
