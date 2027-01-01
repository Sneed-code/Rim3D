#pragma once

#include "CoreMinimal.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"

/** A body held stiff in ice (UFrostSubsystem): every skeleton on it stops where it is and goes on from there, nothing jumps. */
struct FIceHold
{
	bool bOn = false;
	FVector Off = FVector::ZeroVector;  // where it is drawn, from where the sim has it

	void Set(const AActor& Whose, bool bHold, const FVector& From)
	{
		bOn = bHold;
		Off = From;
		if (bHold)
		{
			TInlineComponentArray<USkeletalMeshComponent*> Meshes;
			Whose.GetComponents(Meshes);
			Held.Reset();
			for (USkeletalMeshComponent* Mesh : Meshes)
			{
				if (Mesh)
				{
					Held.Add({Mesh, static_cast<bool>(Mesh->bPauseAnims), static_cast<bool>(Mesh->bNoSkeletonUpdate)});
					Mesh->bPauseAnims = true;
					Mesh->bNoSkeletonUpdate = true;
				}
			}
			return;
		}
		for (const FHeld& One : Held)
		{
			if (USkeletalMeshComponent* Mesh = One.Mesh.Get())
			{
				Mesh->bPauseAnims = One.bPaused;
				Mesh->bNoSkeletonUpdate = One.bNoUpdate;
			}
		}
		Held.Reset();
	}

private:
	struct FHeld
	{
		TWeakObjectPtr<USkeletalMeshComponent> Mesh;
		bool bPaused = false;
		bool bNoUpdate = false;
	};
	TArray<FHeld> Held;
};
