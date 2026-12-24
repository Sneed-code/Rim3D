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
	/** Simulated gas out of volume textures (SpellGasShape.h): the burst of a fireball, and a ball in flight with its tail. */
	inline const TCHAR* const BurstMaterial = TEXT("/Game/Rim3D/Generated/Spells/M_SpellBurst.M_SpellBurst");
	inline const TCHAR* const FlightMaterial = TEXT("/Game/Rim3D/Generated/Spells/M_SpellFlight.M_SpellFlight");
	/** The faint shaft over a spot lightning is being called down on. */
	inline const TCHAR* const ColumnMaterial = TEXT("/Game/Rim3D/Generated/Spells/M_SpellColumn.M_SpellColumn");
	/** Glowing crumbs, a small card each. */
	inline const TCHAR* const CinderMaterial = TEXT("/Game/Rim3D/Generated/Spells/M_SpellCinder.M_SpellCinder");
	/** The sphere is this many times as wide as the fire in it: room for the tongues (the 5.76 in SpellFxShader.h is its square). */
	constexpr float FireSphere = 2.4f;
}
