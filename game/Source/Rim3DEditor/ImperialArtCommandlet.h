#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "ImperialArtCommandlet.generated.h"

/**
 * Makes the imperial cruiser's meshes and materials (docs/design/imperial-ship.md) into /Game/Rim3D/Generated/Imperial (not in
 * Git; run this again to make them):
 *
 *   UnrealEditor-Cmd.exe Rim3D.uproject -run=ImperialArt -kit=<folder with models/ and tex/> -unattended -nosplash -nullrhi
 *
 * The colony's starship comes the same way (docs/design/starship.md): -ship=starship -folder=/Game/Rim3D/Generated/Starship
 * -first=SS_Hull -wear=SS_Wear, its models from tools/starship/export_models.py and its list data/ships/starship.json.
 *
 * - The models come from tools/imperial/export_models.py (GLB, slots by name), the sheets from make_sheets.py and make_detail.py
 *   (ambientCG scans, CC0); the list of models is data/ships/imperial_cruiser.json. Every piece is a Nanite mesh; the whole ship
 *   as seen from the city (IS_ShipFar) has three detail levels of its own.
 * - M_ImperialSurface: a scanned sheet, the shared rivets and hatches laid on each plate by its own size, streaks, rust, chipped
 *   edges and hot metal (the same sums as tools/imperial/scene.py). M_ImperialGlow: windows, lamps, screens.
 *   M_ImperialJet: the simulated engine fire, on a card that the game turns to the camera.
 * - The models are turned from the kit's right-handed axes into Unreal's by x -> -x, so port stays port and writing reads.
 */
UCLASS()
class UImperialArtCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UImperialArtCommandlet();
	virtual int32 Main(const FString& Params) override;
};
