#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "DistrictArtCommandlet.generated.h"

/**
 * Makes the city district kit's meshes and materials (docs/design/city-district-rules.md) into
 * /Game/Rim3D/Generated/District (not in Git; run this again to make them):
 *
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=DistrictArt -kit=<folder of DX_*_LOD0..3.glb> -scans=<folder of photo scans> [-borrowed=<folder>] -unattended -nosplash -nullrhi
 *
 * - The models come from tools/citygen/district/export_kit.py (one GLB per detail level, material slots by name), the scans
 *   from tools/citygen/district/get_scans.py (Poly Haven, CC0).
 * - -borrowed: the ready-made props, highway and street pieces of tools/citygen/district/export_borrowed.py with their own pictures.
 * - Every slot's material is an instance of one of these masters, with the numbers of data/city/district_materials.json: the
 *   same numbers the preview pictures use, so both look alike.
 *   M_DistrictSurface: a photo scan laid on from three sides, with joints, drips, rust, moss and dust (all by world position).
 *   M_DistrictGlow: lamps and lit windows. M_DistrictLeaf: leaves with light through them. M_DistrictMist: steam and mist.
 *   M_DistrictPhoto and M_DistrictPhotoCut: pieces with pictures of their own.
 * - Per-instance data: 0 seed, 1 style (colour of the palette), 2 lit.
 */
UCLASS()
class UDistrictArtCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UDistrictArtCommandlet();
	virtual int32 Main(const FString& Params) override;
};
