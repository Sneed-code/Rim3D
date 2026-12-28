#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "WildFireSubsystem.h"

#include "WildFireSource.generated.h"

/**
 * A fire to drop into a level: it starts where it stands and eats its way outward over the ground, faster with the wind, till it has gone as far
 * as it may; what it leaves is black. For projects that have no fire rules of their own (one that has calls UWildFireSubsystem).
 */
UCLASS()
class WILDFIRE_API AWildFireSource : public AActor
{
	GENERATED_BODY()

public:
	AWildFireSource();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaTime) override;

	UFUNCTION(BlueprintCallable, Category = "Wild Fire")
	void Ignite();

	/** It burns no farther, and dies down. */
	UFUNCTION(BlueprintCallable, Category = "Wild Fire")
	void PutOut();

	/** It burns from the start. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wild Fire")
	bool bBurning = true;

	/** How far it has burned when it starts, and how far it may go, metres. The same: a fire that stays where it is, and never goes out. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wild Fire", meta = (ClampMin = "0.5", ClampMax = "200"))
	float StartsM = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wild Fire", meta = (ClampMin = "0.5", ClampMax = "200"))
	float ReachM = 30.0f;

	/** Metres a second its front goes with no wind. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wild Fire", meta = (ClampMin = "0.01", ClampMax = "10"))
	float SpreadMs = 0.35f;

	/** How long a place burns, seconds, and how high its flames go, metres. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wild Fire", meta = (ClampMin = "1"))
	float BurnsFor = 30.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wild Fire", meta = (ClampMin = "0.2", ClampMax = "12"))
	float FlamesM = 2.0f;

	/** 0.1 dry grass, 1 logs. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wild Fire", meta = (ClampMin = "0", ClampMax = "1"))
	float Lasts = 0.5f;

	/** cm a second. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wild Fire")
	FVector Wind = FVector(120.0, 60.0, 0.0);

private:
	void Say();

	float Age = 0.0f;
	float SinceSaid = 1.0f;
	/** Seconds into the fire at which it was put out. */
	float OutAt = -1.0f;
	bool bLit = false;
};
