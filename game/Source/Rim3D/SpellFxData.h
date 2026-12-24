#pragma once

#include "CoreMinimal.h"

/** What the art step spell-art (SpellArtCommandlet) makes; USpellSubsystem and ULightningBoltSubsystem draw with it. */
namespace SpellFxData
{
	inline const TCHAR* const Folder = TEXT("/Game/Rim3D/Generated/Spells");
	/** A ball of living fire inside a sphere. */
	inline const TCHAR* const FireMaterial = TEXT("/Game/Rim3D/Generated/Spells/M_SpellFire.M_SpellFire");
	/** The channel of a lightning bolt, on strips that face the eye. */
	inline const TCHAR* const BoltMaterial = TEXT("/Game/Rim3D/Generated/Spells/M_SpellBolt.M_SpellBolt");
	/** The sphere is this many times as wide as the fire in it: room for the tongues (the 5.76 in SpellFxShader.h is its square). */
	constexpr float FireSphere = 2.4f;
}
