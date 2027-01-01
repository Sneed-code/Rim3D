#pragma once

#include "CoreMinimal.h"

#include "ColonySim/Unclip.h"

#include <vector>

class USkeletalMesh;
class USkeletalMeshComponent;

/**
 * Every drawn body as rounded tubes, measured from its own skin (docs/design/no-clipping.md): people with their sliders, animals,
 * mechs, robots. One rule, nothing set by hand. Used to keep limbs out of bodies, and by anything else that must not go into one.
 */
namespace BodyTubes
{
	struct FBody
	{
		colony::unclip::Rig Rig;   // in the mesh's own space, cm; its bones are the mesh's reference skeleton's, by index
		std::vector<int> Parent;
		std::vector<colony::unclip::Frame> RefLocal;  // each bone in its parent's space, for bones a far level of detail drops
		std::vector<unsigned char> Trunk;             // one a tube: 1 the trunk, 0 a limb
		// The mouth, in the head bone's own space: between the lips, and the way the face looks. Measured on the skin over the teeth, so a
		// muzzle's is where the muzzle is.
		FVector Lips = FVector::ZeroVector;
		FVector LipsAhead = FVector::ZeroVector;
		bool bPerson = false;                         // has the limbs a person has: arms 0 and 1 (left, right), legs 2 and 3, neck 4
	};

	/**
	 * The tubes of this mesh in this shape, measured the first time (a few ms) and kept. Shape: the sliders' morph weights, which
	 * are part of what is remembered. Null while another body was measured this frame already, or when its skin can't be read and
	 * it has no physics bodies to go by.
	 */
	RIM3D_API const FBody* Of(const USkeletalMesh& Mesh, const TArray<TPair<FName, float>>& Shape);

	/** The body's tubes as it is drawn now, world space, cm, one for each of Body.Rig.tubes(). */
	RIM3D_API void PlaceDrawn(const USkeletalMeshComponent& Mesh, const FBody& Body, std::vector<colony::unclip::Tube>& Out);

	inline colony::arm::V3 V(const FVector& P) { return colony::arm::V3{P.X, P.Y, P.Z}; }
	inline FVector F(const colony::arm::V3& P) { return FVector(P.x, P.y, P.z); }
	/**
	 * How much thicker a bone is drawn than it was made, from its own scale (component space): the middle one of its three sizes, so
	 * that a limb only stretched along its length counts as it was. 1 for one folded away (cut off).
	 */
	RIM3D_API double Thickness(const FVector& Scale);
	/** The same of a mesh's bone as it is drawn now, whatever the size of the whole body; 1 for a bone it doesn't have. */
	RIM3D_API double Thickness(const USkeletalMeshComponent& Mesh, FName Bone);
	/** A transform as a frame, with its thickness for a size. */
	RIM3D_API colony::unclip::Frame FrameOf(const FTransform& T);
}
