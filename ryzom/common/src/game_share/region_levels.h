#ifndef RYZOM_REGION_LEVELS_H
#define RYZOM_REGION_LEVELS_H

#include "nel/misc/types_nl.h"
#include <string.h>

/// Classic+: the levels of the creatures of a region, shown under its name on the map (client) and when a player enters it (EGS).
/// The band of 50 levels (RegionForce of the creature sheets) that holds nearly all the creatures of the fauna primitives of the region.
struct CRegionLevels
{
	const char	*Region;	///< name of the region in the primitives
	uint		Min;
	uint		Max;
};

/// The levels of a region, NULL when it has no range (the islands, whose creatures are of all levels, and Silan)
inline const CRegionLevels *getRegionLevels(const char *region)
{
	static const CRegionLevels levels[] =
	{
		{ "region_imperialdunes", 1, 50 },
		{ "region_majesticgarden", 1, 50 },
		{ "region_libertylake", 1, 50 },
		{ "region_citiesofintuition", 1, 50 },
		{ "region_oflovaksoasis", 50, 100 },
		{ "region_fleetinggarden", 50, 100 },
		{ "region_dewdrops", 50, 100 },
		{ "region_windsofmuse", 50, 100 },
		{ "region_maidengrove", 50, 100 },
		{ "region_frahartowers", 100, 150 },
		{ "region_sawdustmines", 100, 150 },
		{ "region_knollofdissent", 100, 150 },
		{ "region_restingwater", 100, 150 },
		{ "region_thefount", 100, 150 },
		{ "region_havenofpurity", 100, 150 },
		{ "region_gate_of_obscurity", 100, 150 },
		{ "region_the_windy_gate", 100, 150 },
		{ "region_dunesofexil", 150, 200 },
		{ "region_outlawcanyon", 150, 200 },
		{ "region_thesavagedunes", 150, 200 },
		{ "region_hereticshovel", 150, 200 },
		{ "region_hiddensource", 150, 200 },
		{ "region_upperbog", 150, 200 },
		{ "region_bountybeaches", 150, 200 },
		{ "region_enchantedisle", 150, 200 },
		{ "region_groveofumbra", 150, 200 },
		{ "region_knotofdementia", 150, 200 },
		{ "region_nexus", 150, 200 },
		{ "region_the_abyss_of_ichor", 150, 200 },
		{ "region_the_elusive_forest", 150, 200 },
		{ "region_the_trench_of_trials", 150, 200 },
		{ "region_thescorchedcorridor", 200, 250 },
		{ "region_groveofconfusion", 200, 250 },
		{ "region_lagoonsofloria", 200, 250 },
		{ "region_thevoid", 200, 250 },
		{ "region_forbidden_depths", 200, 250 },
		{ "region_the_land_of_continuty", 200, 250 },
		{ "region_the_sunken_city", 200, 250 },
		{ "region_the_under_spring", 200, 250 },
	};
	for (uint i = 0; i < sizeof(levels) / sizeof(levels[0]); ++i)
	{
		if (strcmp(levels[i].Region, region) == 0)
			return &levels[i];
	}
	return NULL;
}

#endif // RYZOM_REGION_LEVELS_H
