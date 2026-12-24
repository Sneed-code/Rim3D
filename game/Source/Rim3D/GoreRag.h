#pragma once

#include "CoreMinimal.h"
#include "ColonySim/Cloth.h"
#include "ColonySim/ClothTorn.h"
#include "Tasks/Task.h"
#include "UObject/WeakObjectPtr.h"

#include <vector>

class AActor;
class UProceduralMeshComponent;

/**
 * The clothes left on a torn piece of a body, as cloth (docs/design/cloth.md "Torn cloth"): the torn edges sag, fold over and settle on
 * what is under them, flutter while the piece flies and slap down when it lands. All garments on a piece move as one, so none goes
 * through another; the blood soaked into them and the threads on their edges go along. Worked out on other cores.
 *
 * The few nearest the camera (Cloth.TornNear) move all the way; the others are settled once, when they have come to rest. Once it
 * lies still it is done: the piece keeps its folds and costs nothing more.
 */
class FGoreRag
{
public:
	FGoreRag() = default;
	~FGoreRag();
	FGoreRag(const FGoreRag&) = delete;
	FGoreRag& operator=(const FGoreRag&) = delete;

	/** Something drawn that goes with the cloth: a section's points and normals in the actor's space, cm. `bCloth`: the cloth itself. */
	void AddDrawn(UProceduralMeshComponent& Mesh, int32 Section, const TArray<FVector>& Points, const TArray<FVector>& Normals, bool bCloth);
	/** Skin and flesh it lies on, and points along its torn edges. */
	void AddUnder(const TArray<FVector>& Points);
	void AddEdge(const FVector& Point);
	/** `Up` along the body and its front, in the actor's space. Without points of cloth it is over at once. */
	void Begin(const FVector& Up, const FVector& Front, const colony::cloth::Fabric& Fabric, float Scale, uint32 Seed);

	/** Each frame. False: it has come to rest and can be thrown away. `GroundZ`: the ground under it, world cm. */
	bool Tick(const AActor& Owner, float Seconds, bool bResting, double GroundZ);

private:
	struct FDrawn
	{
		TWeakObjectPtr<UProceduralMeshComponent> Mesh;
		int32 Section = 0;
		TArray<FVector> Home;
		TArray<FVector> HomeN;
		TArray<FVector> P;
		TArray<FVector> N;
	};
	void Launch(float Seconds, const FVector& Down, const FVector& Air, const FVector& GroundUp, float GroundAt);
	void Apply();

	TArray<FDrawn> Drawn;
	colony::cloth::TornCloth::Start In;
	colony::cloth::TornCloth Cloth;
	UE::Tasks::FTask Work;
	bool bStarted = false;
	bool bFailed = false;
	bool bBusy = false;
	bool bLive = false;
	bool bLast = false;
	float Clock = 0.0f;
	float Owed = 0.0f;
	float Resting = 0.0f;
	FVector LastAt = FVector::ZeroVector;
	FVector LastSpeed = FVector::ZeroVector;
	bool bKnown = false;
};
