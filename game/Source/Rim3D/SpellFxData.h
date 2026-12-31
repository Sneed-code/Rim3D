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
	/** Where a shadowbolt breaks, and the cold of a frost nova (LiveGloom, LiveNova). */
	inline const TCHAR* const GloomMaterial = TEXT("/Game/Rim3D/Generated/Spells/M_SpellGloom.M_SpellGloom");
	inline const TCHAR* const NovaMaterial = TEXT("/Game/Rim3D/Generated/Spells/M_SpellNova.M_SpellNova");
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
	/** Time stop (art step time-stop-art, TimeStopLook.ush): the colour leaving all but its caster, over the whole finished picture. */
	inline const TCHAR* const TimeStopFolder = TEXT("/Game/Rim3D/Generated/TimeStop");
	inline const TCHAR* const TimeStopMaterial = TEXT("/Game/Rim3D/Generated/TimeStop/M_TimeStop.M_TimeStop");
	/** Custom stencil of the caster, what they wear and what they hold (the others: MindArtData.h, 1 to 4 and 77). */
	constexpr int32 StencilTimeStop = 49;
	/** A dimensional door (art step door-art, DoorLook.ush): one end, with the picture of the other in it. */
	inline const TCHAR* const DoorFolder = TEXT("/Game/Rim3D/Generated/Door");
	inline const TCHAR* const DoorMaterial = TEXT("/Game/Rim3D/Generated/Door/M_Door.M_Door");
	/** Custom stencil of whoever is on their way into a door: drawn before its window, not cut off by it. */
	constexpr int32 StencilDoor = 50;
	/** A shockwave (art step surge-art, SurgeLook.ush), likewise. */
	inline const TCHAR* const SurgeFolder = TEXT("/Game/Rim3D/Generated/Surge");
	inline const TCHAR* const SurgeMaterial = TEXT("/Game/Rim3D/Generated/Surge/M_Surge.M_Surge");
	/** Roots and the earth they throw up (art step roots-art, RootLook.ush), in a folder of its own as well. */
	inline const TCHAR* const RootsFolder = TEXT("/Game/Rim3D/Generated/Roots");
	inline const TCHAR* const RootMaterial = TEXT("/Game/Rim3D/Generated/Roots/M_Root.M_Root");
	inline const TCHAR* const RootSoilMaterial = TEXT("/Game/Rim3D/Generated/Roots/M_RootSoil.M_RootSoil");
	/** A meteor (art step meteor-art, MeteorLook.ush): its fire and smoke, the earth it throws up, and the stones it is and breaks into. */
	inline const TCHAR* const MeteorFolder = TEXT("/Game/Rim3D/Generated/Meteor");
	inline const TCHAR* const MeteorTrailMaterial = TEXT("/Game/Rim3D/Generated/Meteor/M_MeteorTrail.M_MeteorTrail");
	inline const TCHAR* const MeteorEarthMaterial = TEXT("/Game/Rim3D/Generated/Meteor/M_MeteorEarth.M_MeteorEarth");
	inline const TCHAR* const MeteorPallMaterial = TEXT("/Game/Rim3D/Generated/Meteor/M_MeteorPall.M_MeteorPall");
	inline const TCHAR* const MeteorRockMaterial = TEXT("/Game/Rim3D/Generated/Meteor/M_MeteorRock.M_MeteorRock");
	inline const TCHAR* const MeteorGroundMaterial = TEXT("/Game/Rim3D/Generated/Meteor/M_MeteorGround.M_MeteorGround");
	inline const TCHAR* const MeteorStoneModel = TEXT("SM_MeteorStone");
	constexpr int32 MeteorStoneModels = 6;
	/** A blizzard (art step blizzard-art, BlizzardLook.ush): its cloud and snow, and the rime on the ground under it. The rime on bodies is
	 *  part of M_GrimeOverlay (blood-art), which takes the same noise. */
	inline const TCHAR* const BlizzardFolder = TEXT("/Game/Rim3D/Generated/Blizzard");
	inline const TCHAR* const BlizzardMaterial = TEXT("/Game/Rim3D/Generated/Blizzard/M_BlizzardLook.M_BlizzardLook");
	inline const TCHAR* const BlizzardGroundMaterial = TEXT("/Game/Rim3D/Generated/Blizzard/M_BlizzardGround.M_BlizzardGround");
	inline const TCHAR* const BlizzardNoise = TEXT("/Game/Rim3D/Generated/Blizzard/T_CycloneNoise.T_CycloneNoise");
	/** A crushing wave (art step wave-art, WaveLook.ush): its water, the mist off its crest, its drops, and the ground it leaves wet. */
	inline const TCHAR* const WaveFolder = TEXT("/Game/Rim3D/Generated/Wave");
	inline const TCHAR* const WaveWaterMaterial = TEXT("/Game/Rim3D/Generated/Wave/M_WaveWater.M_WaveWater");
	inline const TCHAR* const WaveSprayMaterial = TEXT("/Game/Rim3D/Generated/Wave/M_WaveSpray.M_WaveSpray");
	inline const TCHAR* const WaveDropMaterial = TEXT("/Game/Rim3D/Generated/Wave/M_WaveDrop.M_WaveDrop");
	inline const TCHAR* const WaveWetMaterial = TEXT("/Game/Rim3D/Generated/Wave/M_WaveWet.M_WaveWet");
	/** Glowing crumbs, a small card each. */
	inline const TCHAR* const CinderMaterial = TEXT("/Game/Rim3D/Generated/Spells/M_SpellCinder.M_SpellCinder");
	/** Spittle in threads and drops (UDroolSubsystem): clear, a little milky, wet. */
	inline const TCHAR* const DroolMaterial = TEXT("/Game/Rim3D/Generated/Spells/M_SpellDrool.M_SpellDrool");
	/** The sphere is this many times as wide as the fire in it: room for the tongues (the 5.76 in SpellFxShader.h is its square). */
	constexpr float FireSphere = 2.4f;
}
