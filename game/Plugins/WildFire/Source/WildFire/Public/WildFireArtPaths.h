#pragma once

#include "CoreTypes.h"

/** The materials the fire is drawn with. The commandlet WildFireArt makes them (they are not in Git); they go with the plugin's folder. */
namespace WildFireArtPaths
{
	inline const TCHAR* const Folder = TEXT("/WildFire");
	inline const TCHAR* const Fire = TEXT("/WildFire/M_WildFire.M_WildFire");
	inline const TCHAR* const Flame = TEXT("/WildFire/M_WildFlame.M_WildFlame");
	inline const TCHAR* const Ember = TEXT("/WildFire/M_WildFireEmber.M_WildFireEmber");
}
