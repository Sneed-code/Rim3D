#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "AnimalRagdollsCommandlet.generated.h"

/**
 * Animal ragdolls (sneed 2026-12-10: "animals ragdoll when died but have weight"): gives every living animal's mesh at
 * /Game/Rim3D/Generated/Animals/<model> a physics asset (<model>_PhysicsAsset, capsules on the bigger bones, joints
 * limited) where its import made none (the Sketchfab and Fab glTF imports). A dead animal falls limp on it
 * (ASimAnimalActor), weighed as the sim says (race.massKg). Machines and Codex creatures are left alone. Runs after
 * animal-art (tools/art_steps.json "animal-ragdolls"):
 *
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=AnimalRagdolls -unattended -nosplash -nullrhi
 */
UCLASS()
class UAnimalRagdollsCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UAnimalRagdollsCommandlet();
	virtual int32 Main(const FString& Params) override;
};
