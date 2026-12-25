#pragma once

#include "CoreMinimal.h"

#include "ColonySim/Loose.h"

#include "GoreTongue.h"

#include <array>
#include <vector>

class AActor;
class UProceduralMeshComponent;
class ULooseSubsystem;

/**
 * What hangs limp on a severed head (docs/design/loose-things.md, "What hangs"): the slack jaw, the tongue out of it, the ears.
 * The rule for loose things says how far each is on (ULooseSubsystem::Hang, GetHung); here is what is drawn for it where the model
 * has no shape of its own.
 */

/** A tongue for a head whose model has none (GoreTongue.h), a mesh of its own on `Owner`. */
class FGoreTongue
{
public:
	/**
	 * `Jaw`: the points that go with the lower jaw, shut, in the head's space (cm), `Ahead` out of the mouth, `Up` to the nose.
	 * `JawMove`: how far a point there goes with the jaw fully open. `ToOwner`: from the head's space to the owner's. False: no jaw
	 * to lay it on.
	 */
	bool Make(AActor* Owner, const std::vector<goreshape::V3>& Jaw, const FVector& Ahead, const FVector& Up, const FTransform& ToOwner, int32 Seed,
		TFunctionRef<FVector(const FVector&)> JawMove);
	bool IsMade() const { return Drawn.IsValid(); }
	UProceduralMeshComponent* GetMesh() const { return Drawn.Get(); }
	/** Its two ways, for colony::loose::readHangs. `Part`: of its owner, the one the head is. */
	void AddShapes(std::vector<colony::loose::ShapeMove>& Out, int32 Part) const;
	/** Drawn with the jaw, its hang and its loll as far on as said. */
	void Show(float JawOn, float HangOn, float LollOn);

private:
	TWeakObjectPtr<UProceduralMeshComponent> Drawn;
	FTransform Placed;
	goreshape::Tongue Shape;
	TArray<FVector> WithJaw;
	FVector Last = FVector(-10.0);
};

/** One flap of a chunk made of a model's own triangles (FSimMachineWreck): turned about its hinge. */
struct FGoreFlap
{
	/** What colony::loose::readHangs knows it by. */
	const char* Shape = "";
	std::array<int, 2> Of{-1, 0};
	/** Where the chunk's points are, by section and number, and how far each goes with the flap fully on. */
	TArray<FIntPoint> Points;
	TArray<FVector> Moves;
	float Measured = 1.0f;  // how far on it is while the chunk's shape is taken: what it lies on never reaches past it
};

/** A chunk's flaps and its tongue. */
class FGoreSlack
{
public:
	/** `Sections`: the chunk's points as made, in the owner's space. */
	explicit FGoreSlack(TArray<TArray<FVector>>&& Sections) : Base(MoveTemp(Sections)) {}
	/** The points `Has` says are on it turn about `Axis` through `Hinge`, `Degrees` when it is fully on. False: nothing on it. */
	bool AddFlap(const char* Shape, const FVector& Hinge, const FVector& Axis, float Degrees, float Measured, TFunctionRef<bool(int32, int32)> Has);
	bool IsEmpty() const { return Flaps.IsEmpty(); }
	/** Lays a tongue on its first flap, the jaw. */
	void AddTongue(AActor* Owner, const FVector& Hinge, const FVector& Axis, int32 Seed);
	/** Drawn as its shape is to be measured. */
	void Lay(UProceduralMeshComponent& Chunk);
	/** Handed to the rule once it holds the chunk. */
	void Hang(ULooseSubsystem& Loose, uint32 Id);
	/** Drawn as the rule has it now. */
	void Follow(const ULooseSubsystem& Loose, uint32 Id, UProceduralMeshComponent& Chunk);

private:
	void Draw(UProceduralMeshComponent& Chunk, const TArray<float>& On);

	TArray<TArray<FVector>> Base;
	TArray<FGoreFlap> Flaps;
	TArray<float> Shown;
	FGoreTongue Tongue;
	std::array<int, 2> TongueHangs{-1, 0};
	std::array<int, 2> TongueLolls{-1, 0};
	bool bHung = false;
};
