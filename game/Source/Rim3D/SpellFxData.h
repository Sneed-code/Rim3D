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
	/** A look that hurts, and the eye it comes out of, on strips that face the camera (UGazeRaySubsystem). */
	inline const TCHAR* const RayMaterial = TEXT("/Game/Rim3D/Generated/Spells/M_SpellRay.M_SpellRay");
	/** Simulated gas out of volume textures (SpellGasShape.h): the burst of a fireball, and a ball in flight with its tail. */
	inline const TCHAR* const BurstMaterial = TEXT("/Game/Rim3D/Generated/Spells/M_SpellBurst.M_SpellBurst");
	inline const TCHAR* const FlightMaterial = TEXT("/Game/Rim3D/Generated/Spells/M_SpellFlight.M_SpellFlight");
	/** The burst as the graphics card works it out live (Plugins/LiveGas), marched through; its two volumes are set at run time. */
	inline const TCHAR* const LiveMaterial = TEXT("/Game/Rim3D/Generated/Spells/M_SpellLive.M_SpellLive");
	/** Icy wind, worked out live as well (docs/design/abilities.md "Cone of cold"), the ice it leaves and the splinters in it. */
	inline const TCHAR* const ColdMaterial = TEXT("/Game/Rim3D/Generated/Spells/M_SpellCold.M_SpellCold");
	/** The living black of a starless maw, and what a knell's pulse, a frostbolt and a blink leave along their way (SpellStreak.ush). */
	inline const TCHAR* const MiasmaMaterial = TEXT("/Game/Rim3D/Generated/Spells/M_SpellMiasma.M_SpellMiasma");
	inline const TCHAR* const InkMaterial = TEXT("/Game/Rim3D/Generated/Spells/M_SpellInk.M_SpellInk");
	inline const TCHAR* const StreakMaterial = TEXT("/Game/Rim3D/Generated/Spells/M_SpellStreak.M_SpellStreak");
	inline const TCHAR* const IceMaterial = TEXT("/Game/Rim3D/Generated/Spells/M_SpellIce.M_SpellIce");
	inline const TCHAR* const IceBitMaterial = TEXT("/Game/Rim3D/Generated/Spells/M_SpellIceBit.M_SpellIceBit");
	/** A twister and the wall of a cyclone (art step cyclone-art, CycloneLook.ush), in a folder of their own: spell-art empties its own. */
	inline const TCHAR* const CycloneFolder = TEXT("/Game/Rim3D/Generated/Cyclone");
	inline const TCHAR* const CycloneMaterial = TEXT("/Game/Rim3D/Generated/Cyclone/M_Cyclone.M_Cyclone");
	/** A singularity (art step singularity-art, SingularityLook.ush), in a folder of its own as well. */
	inline const TCHAR* const SingularityFolder = TEXT("/Game/Rim3D/Generated/Singularity");
	inline const TCHAR* const SingularityMaterial = TEXT("/Game/Rim3D/Generated/Singularity/M_Singularity.M_Singularity");
	/** A meteor (art step meteor-art, MeteorLook.ush): its fire and smoke, the earth it throws up, and the stones it is and breaks into. */
	inline const TCHAR* const MeteorFolder = TEXT("/Game/Rim3D/Generated/Meteor");
	inline const TCHAR* const MeteorTrailMaterial = TEXT("/Game/Rim3D/Generated/Meteor/M_MeteorTrail.M_MeteorTrail");
	inline const TCHAR* const MeteorEarthMaterial = TEXT("/Game/Rim3D/Generated/Meteor/M_MeteorEarth.M_MeteorEarth");
	inline const TCHAR* const MeteorPallMaterial = TEXT("/Game/Rim3D/Generated/Meteor/M_MeteorPall.M_MeteorPall");
	inline const TCHAR* const MeteorRockMaterial = TEXT("/Game/Rim3D/Generated/Meteor/M_MeteorRock.M_MeteorRock");
	inline const TCHAR* const MeteorGroundMaterial = TEXT("/Game/Rim3D/Generated/Meteor/M_MeteorGround.M_MeteorGround");
	inline const TCHAR* const MeteorStoneModel = TEXT("SM_MeteorStone");
	constexpr int32 MeteorStoneModels = 6;
	/** Glowing crumbs, a small card each. */
	inline const TCHAR* const CinderMaterial = TEXT("/Game/Rim3D/Generated/Spells/M_SpellCinder.M_SpellCinder");
	/** Spittle in threads and drops (UDroolSubsystem): clear, a little milky, wet. */
	inline const TCHAR* const DroolMaterial = TEXT("/Game/Rim3D/Generated/Spells/M_SpellDrool.M_SpellDrool");
	/** The sphere is this many times as wide as the fire in it: room for the tongues (the 5.76 in SpellFxShader.h is its square). */
	constexpr float FireSphere = 2.4f;
}
