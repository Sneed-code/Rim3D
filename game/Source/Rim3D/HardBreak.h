#pragma once

#include "CoreMinimal.h"

#include "ColonySim/Loose.h"

class UWorld;

namespace colony
{
class Def;
}
namespace bodyshards
{
struct FFall;
}

/** What a body that is not flesh is made of (a race's `race.madeOf`, a rig's `carry.madeOf`): docs/design/monsters.md "China and wood". */
enum class EHardStuff : uint8
{
	None,
	China,
	Wood,
	// These come apart in lumps of their own skin (BodyShards.h has how, by the same names).
	Stone,
	Statue,
	Iron,
	Clay,
	Ice,
	Glass,
	Slag,
	Cask,
	Bone,    // dry: old skeletons (docs/design/undead.md)
	Shroud,  // cloth with nobody in it
};

/**
 * Bodies that break instead of bleeding. The big pieces are the creature's own (FSimMachineWreck); this is what flies off
 * round them: shards of glaze and gold, splinters and leaves, chips of old bone, scraps of cloth, each with the dust of its kind.
 */
namespace HardBreak
{
	EHardStuff FromName(const FString& Name);
	EHardStuff Of(const colony::Def& Def);
	/** How a body of it comes apart in lumps; null: the older way (china, wood). */
	const bodyshards::FFall* FallOf(EHardStuff Stuff);
	/** What it weighs and sounds like when it lies about. */
	colony::loose::Kind KindOf(EHardStuff Stuff);
	/** A blow on it while it stands: a few chips back the way the blow came. */
	void Hit(UWorld& World, EHardStuff Stuff, const FVector& At, const FVector& Direction, float Damage);
	/** A piece of it goes: `Count` bits thrown out along `Out`, sized for a body `BodyScale` times a dog's, and a cloud. */
	void Burst(UWorld& World, EHardStuff Stuff, const FVector& At, const FVector& Out, int32 Count, float BodyScale);
	/** What it was carrying: leaves off a crown. China carries nothing. */
	void Spill(UWorld& World, EHardStuff Stuff, const FVector& At, int32 Count);
}
