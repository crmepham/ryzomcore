// Classic+: the table of the 39 faction spires, shared by the server (spire_store.h) and the client (the Spires window).
// The place of a spire in the table is its number in the messages (CSpireListMsg), so the order is part of the protocol.

#ifndef RY_SPIRE_DEFS_H
#define RY_SPIRE_DEFS_H

#include <cstring>

/// The sides of a spire
enum TSpireSide { SpireSideNone = 0, SpireSideKami, SpireSideKaravan };

/// What can be done with a spire now
enum TSpireStage
{
	SpireLater = 0,	///< its phase has not come
	SpireClosed,	///< its phase has come but no linked spire is online
	SpireOpen,		///< it is being built, or can be
	SpireOnline
};

enum { NbSpireDefs = 39 };

/// What stands in the world at a spire (SPIRES:WORLD)
enum TSpireWorld
{
	SpireWorldNothing = 0,	///< the spires are off
	SpireWorldReady,		///< it can be built or is being built: the plinth, with the white swirl above
	SpireWorldKami,			///< it stands, held by the Kami
	SpireWorldKaravan,		///< it stands, held by the Karavan
	SpireWorldClosed		///< it cannot be built yet (its phase has not come, or no linked spire is online): the plinth alone
};

/// What stands at a spire of that stage (TSpireStage) and owner (TSpireSide, 0 none)
inline unsigned spireWorldOf(unsigned stage, unsigned owner)
{
	if (stage == SpireOpen)
		return SpireWorldReady;
	if (stage == SpireOnline && (owner == 1 || owner == 2))
		return owner == 1 ? SpireWorldKami : SpireWorldKaravan;
	return stage == SpireLater || stage == SpireClosed ? SpireWorldClosed : SpireWorldNothing;
}

/// The static definition of a spire (from the primitives of the old PvP spires)
struct SSpireDef
{
	enum { MaxLinks = 7 };

	const char		*Name;			///< as in the primitives, e.g. "spire_imperialdunes"
	const char		*Land;			///< fyros, matis, tryker, zorai or roots
	const char		*Map;			///< the continent (ryzom.world) whose map shows it
	int				X, Y;			///< world position in meters
	unsigned		Phase;			///< 1 to 3: when it opens
	bool			Capital;		///< the four spires of the capitals are open from the start of their phase
	const char		*Bonus;			///< name in EFFECT_FAMILIES
	const char		*Links[MaxLinks + 1];	///< names of the linked spires, ended by a null pointer
};

/// The NbSpireDefs spires
inline const SSpireDef *spireDefs()
{
	static const SSpireDef table[NbSpireDefs] =
	{
		{ "spire_imperialdunes", "fyros", "fyros", 18532, -25451, 1, true, "TotemCombatMROff", { "spire_oflovaksoasis", "spire_outlawcanyon", "spire_thescorchedcorridor" } },
		{ "spire_majesticgarden", "matis", "matis", 4001, -2858, 1, true, "TotemCraftSuc", { "spire_fleetinggarden", "spire_knollofdissent" } },
		{ "spire_libertylake", "tryker", "tryker", 15813, -33440, 1, true, "TotemMiscMov", { "spire_bountybeaches", "spire_dewdrops", "spire_enchantedisle", "spire_lagoonsofloria", "spire_restingwater", "spire_the_trench_of_trials" } },
		{ "spire_citiesofintuition", "zorai", "zorai", 9325, -3849, 1, true, "TotemHarvestQty", { "spire_groveofumbra", "spire_havenofpurity", "spire_knotofdementia", "spire_maidengrove" } },
		{ "spire_outlawcanyon", "fyros", "fyros", 20049, -24540, 1, false, "TotemHarvestAgg", { "spire_imperialdunes", "spire_sawdustmines", "spire_thesavagedunes", "spire_thescorchedcorridor" } },
		{ "spire_thescorchedcorridor", "fyros", "fyros", 18195, -26537, 1, false, "TotemRegenHP", { "spire_dunesofexil", "spire_frahartowers", "spire_imperialdunes", "spire_oflovaksoasis", "spire_outlawcanyon", "spire_the_windy_gate", "spire_thesavagedunes" } },
		{ "spire_fleetinggarden", "matis", "matis", 5140, -5326, 1, false, "TotemStatsSap", { "spire_hereticshovel", "spire_majesticgarden", "spire_upperbog" } },
		{ "spire_knollofdissent", "matis", "matis", 3001, -1360, 1, false, "TotemRegenSta", { "spire_groveofconfusion", "spire_hiddensource", "spire_majesticgarden", "spire_the_abyss_of_ichor" } },
		{ "spire_dewdrops", "tryker", "tryker", 17648, -30862, 1, false, "TotemRegenFoc", { "spire_libertylake", "spire_windsofmuse" } },
		{ "spire_enchantedisle", "tryker", "tryker", 18504, -33938, 1, false, "TotemRegenSap", { "spire_libertylake", "spire_restingwater" } },
		{ "spire_groveofumbra", "zorai", "zorai", 11649, -4183, 1, false, "TotemCombatMagOff", { "spire_citiesofintuition", "spire_havenofpurity", "spire_maidengrove", "spire_the_trench_of_trials" } },
		{ "spire_knotofdementia", "zorai", "zorai", 7533, -2704, 1, false, "TotemCombatRes", { "spire_citiesofintuition", "spire_havenofpurity", "spire_the_under_spring" } },
		{ "spire_dunesofexil", "fyros", "fyros", 16434, -25641, 2, false, "TotemCombatCri", { "spire_forbidden_depths", "spire_frahartowers", "spire_the_under_spring", "spire_thescorchedcorridor" } },
		{ "spire_frahartowers", "fyros", "fyros", 17052, -25341, 2, false, "TotemStatsSta", { "spire_dunesofexil", "spire_oflovaksoasis", "spire_thescorchedcorridor" } },
		{ "spire_oflovaksoasis", "fyros", "fyros", 17925, -24392, 2, false, "TotemRegenSta", { "spire_frahartowers", "spire_imperialdunes", "spire_thescorchedcorridor" } },
		{ "spire_sawdustmines", "fyros", "fyros", 19273, -25663, 2, false, "TotemStatsHP", { "spire_outlawcanyon", "spire_thesavagedunes" } },
		{ "spire_thesavagedunes", "fyros", "fyros", 19706, -26730, 2, false, "TotemCombatArm", { "spire_hiddensource", "spire_outlawcanyon", "spire_sawdustmines", "spire_thescorchedcorridor" } },
		{ "spire_groveofconfusion", "matis", "matis", 5059, -1078, 2, false, "TotemCombatMagDef", { "spire_knollofdissent" } },
		{ "spire_hereticshovel", "matis", "matis", 5007, -6971, 2, false, "TotemRegenHP", { "spire_fleetinggarden", "spire_lagoonsofloria", "spire_upperbog" } },
		{ "spire_hiddensource", "matis", "matis", 860, -1284, 2, false, "TotemCombatPar", { "spire_knollofdissent", "spire_thesavagedunes" } },
		{ "spire_upperbog", "matis", "matis", 3723, -6216, 2, false, "TotemHarvestAgg", { "spire_fleetinggarden", "spire_hereticshovel" } },
		{ "spire_bountybeaches", "tryker", "tryker", 13834, -31957, 2, false, "TotemCombatPoZ", { "spire_libertylake", "spire_the_trench_of_trials", "spire_thefount", "spire_windsofmuse" } },
		{ "spire_lagoonsofloria", "tryker", "tryker", 19912, -30648, 2, false, "TotemHarvestZRs", { "spire_hereticshovel", "spire_libertylake", "spire_windsofmuse" } },
		{ "spire_restingwater", "tryker", "tryker", 16873, -33861, 2, false, "TotemCombatDS", { "spire_enchantedisle", "spire_libertylake", "spire_thefount" } },
		{ "spire_thefount", "tryker", "tryker", 14969, -34636, 2, false, "TotemStatsFoc", { "spire_bountybeaches", "spire_restingwater" } },
		{ "spire_windsofmuse", "tryker", "tryker", 14900, -30813, 2, false, "TotemStatsHP", { "spire_bountybeaches", "spire_dewdrops", "spire_lagoonsofloria" } },
		{ "spire_havenofpurity", "zorai", "zorai", 9017, -2052, 2, false, "TotemRegenSap", { "spire_citiesofintuition", "spire_groveofumbra", "spire_knotofdementia", "spire_maidengrove", "spire_thevoid" } },
		{ "spire_maidengrove", "zorai", "zorai", 10704, -2996, 2, false, "TotemCraftSuc", { "spire_citiesofintuition", "spire_groveofumbra", "spire_havenofpurity", "spire_thevoid" } },
		{ "spire_thevoid", "zorai", "zorai", 11865, -2532, 2, false, "TotemStatsSap", { "spire_havenofpurity", "spire_maidengrove", "spire_the_land_of_continuty" } },
		{ "spire_forbidden_depths", "roots", "terre", 2491, -15514, 3, false, "TotemCraftSuc", { "spire_dunesofexil", "spire_the_land_of_continuty", "spire_the_sunken_city" } },
		{ "spire_gate_of_obscurity", "roots", "route_gouffre", 6795, -14784, 3, false, "TotemMiscMov", { "spire_the_elusive_forest", "spire_the_trench_of_trials" } },
		{ "spire_nexus", "roots", "nexus", 8801, -7369, 3, false, "TotemHarvestZRs", { "spire_the_abyss_of_ichor", "spire_the_elusive_forest", "spire_the_sunken_city" } },
		{ "spire_the_abyss_of_ichor", "roots", "bagne", 1280, -10332, 3, false, "TotemStatsSta", { "spire_knollofdissent", "spire_nexus" } },
		{ "spire_the_elusive_forest", "roots", "route_gouffre", 6488, -12639, 3, false, "TotemRegenFoc", { "spire_gate_of_obscurity", "spire_nexus", "spire_the_windy_gate" } },
		{ "spire_the_land_of_continuty", "roots", "terre", 1178, -14955, 3, false, "TotemHarvestQty", { "spire_forbidden_depths", "spire_the_sunken_city", "spire_thevoid" } },
		{ "spire_the_sunken_city", "roots", "terre", 2454, -13800, 3, false, "TotemHarvestZRs", { "spire_forbidden_depths", "spire_nexus", "spire_the_land_of_continuty" } },
		{ "spire_the_trench_of_trials", "roots", "route_gouffre", 6549, -16570, 3, false, "TotemCraftSuc", { "spire_bountybeaches", "spire_gate_of_obscurity", "spire_groveofumbra", "spire_libertylake" } },
		{ "spire_the_under_spring", "roots", "sources", 3264, -10464, 3, false, "TotemCombatMRSpd", { "spire_dunesofexil", "spire_knotofdementia" } },
		{ "spire_the_windy_gate", "roots", "route_gouffre", 5588, -10816, 3, false, "TotemStatsFoc", { "spire_the_elusive_forest", "spire_thescorchedcorridor" } },
	};
	return table;
}

/// The links of the table as indices, worked out once (the names are looked up only here)
struct SSpireLinks
{
	int Count[NbSpireDefs];
	int Index[NbSpireDefs][SSpireDef::MaxLinks];
};

inline const SSpireLinks &spireLinks()
{
	struct SBuilder
	{
		SSpireLinks Links;
		SBuilder()
		{
			const SSpireDef *t = spireDefs();
			for (int i = 0; i < (int)NbSpireDefs; ++i)
			{
				Links.Count[i] = 0;
				for (unsigned k = 0; k < (unsigned)SSpireDef::MaxLinks; ++k)
					Links.Index[i][k] = -1;
				for (unsigned k = 0; k < (unsigned)SSpireDef::MaxLinks && t[i].Links[k]; ++k)
					for (int j = 0; j < (int)NbSpireDefs; ++j)
						if (std::strcmp(t[j].Name, t[i].Links[k]) == 0)
						{
							Links.Index[i][Links.Count[i]++] = j;
							break;
						}
			}
		}
	};
	static const SBuilder builder;
	return builder.Links;
}

/// The bonuses of the spires, in the order of the totem families of EFFECT_FAMILIES (TotemStatsHP first): a bonus is a slot
enum { NbSpireBonusSlots = 23 };

inline const char *const *spireBonusNames()
{
	static const char *const names[NbSpireBonusSlots] =
	{
		"TotemStatsHP", "TotemStatsSap", "TotemStatsSta", "TotemStatsFoc", "TotemRegenHP", "TotemRegenSap", "TotemRegenSta", "TotemRegenFoc",
		"TotemHarvestAgg", "TotemHarvestQty", "TotemHarvestZRs", "TotemCraftSuc",
		"TotemCombatRes", "TotemCombatPar", "TotemCombatCri", "TotemCombatMagOff", "TotemCombatMagDef", "TotemCombatMROff", "TotemCombatMRSpd",
		"TotemCombatDS", "TotemCombatArm", "TotemCombatPoZ", "TotemMiscMov"
	};
	return names;
}

/// The slot of the bonus of each spire of the table, worked out once
inline const int *spireBonusSlots()
{
	struct SBuilder
	{
		int Slots[NbSpireDefs];
		SBuilder()
		{
			for (int i = 0; i < (int)NbSpireDefs; ++i)
			{
				Slots[i] = -1;
				for (int k = 0; k < (int)NbSpireBonusSlots; ++k)
					if (std::strcmp(spireBonusNames()[k], spireDefs()[i].Bonus) == 0)
						Slots[i] = k;
			}
		}
	};
	static const SBuilder builder;
	return builder.Slots;
}

#endif // RY_SPIRE_DEFS_H
