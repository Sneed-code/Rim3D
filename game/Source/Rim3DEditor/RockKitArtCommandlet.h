#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "RockKitArtCommandlet.generated.h"

/**
 * The terrain rock kit's material (docs/design/terrain-rules.md "Drawing"; art step `rock-kit-look`, after the GunArt
 * import of assets/rock_kit.json):
 *
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=RockKitArt -unattended -nosplash -nullrhi
 *
 * Makes /Game/Rim3D/Generated/RockKit/M_RockPBR: base colour, normal and ORM maps (the parameter names of GunArt's
 * M_GunPBR, so its instances keep their maps when moved onto it), plus
 * - UseUV1 1: every map read with the second UV set (the waterfall rocks keep their repeating detail UVs there);
 * - the mesh's vertex colour multiplies the base colour by VertexTint (the kit's mineral, seep and moss staining);
 * - per-instance custom data written by UTerrainDressSubsystem: 0 = moss (towards MossColor by MossStrength), 1 = wet
 *   (darker, glossier), 2 to 5 = the map's rock colour and how far to pull a scan to it, 6 = the water's height (cm).
 *   Without custom data all are 0: the piece looks as Astra made it.
 * Then every material instance GunArt made for the kit (/Game/Rim3D/Generated/RockKit/Materials/MI_*) is moved onto
 * it, with UseUV1 1 for the waterfall rocks' WF_ materials. So are the scanned cliffs' (.../RockKit/Cliffs/MI_*, art
 * step cliff-scans-look, docs/design/natural-cliffs.md), with MeanColor from data/defs/Rules/CliffScans.json and CliffLook
 * 1: pulled to the map's one rock, streaked, mossy on top and dark along the tide line.
 */
UCLASS()
class URockKitArtCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	URockKitArtCommandlet();
	virtual int32 Main(const FString& Params) override;
};
