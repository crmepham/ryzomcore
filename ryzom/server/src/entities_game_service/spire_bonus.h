// Classic+: the bonus that the owner of a spire gives to its members, as plain rules without any link to the game so that they
// can be tested alone (spire_store.h is the same). A member of Kami or Karavan has, everywhere, the bonus of each online spire
// that its side owns; two spires with the same bonus add up. The game side (spire_bonus.cpp) gives the character the effects.

#ifndef RY_SPIRE_BONUS_H
#define RY_SPIRE_BONUS_H

#include <functional>
#include <map>
#include <stdint.h>
#include <string>

#include "spire_store.h"

class CCharacter;

class CSpireBonus
{
public:
	enum { MaxPercent = 20 };

	/// bonus name (as in EFFECT_FAMILIES) -> value of the effect
	typedef std::map<std::string, int> TBonuses;

	/// The character's own value (without any modifier) of the characteristic that a stat bonus raises
	typedef std::function<int(const std::string &bonus)> TBaseValue;

	/// 0 or less is no bonus at all, and the percent is kept to a sane size
	static int sanePercent(int percent) { return percent < 0 ? 0 : percent > (int)MaxPercent ? (int)MaxPercent : percent; }

	/// The eight stat families: their effect is a number of points, not a percent
	static bool isStat(const std::string &bonus)
	{
		static const char *names[] = { "TotemStatsHP", "TotemStatsSap", "TotemStatsSta", "TotemStatsFoc", "TotemRegenHP", "TotemRegenSap", "TotemRegenSta", "TotemRegenFoc" };
		for (unsigned i = 0; i < sizeof(names) / sizeof(names[0]); ++i)
			if (bonus == names[i])
				return true;
		return false;
	}

	/// What a member of a side should have now. Nothing for a side that is not Kami or Karavan, for a percent of 0 or less, or
	/// without owned spires. A stat bonus is the percent of the character's own value, rounded, at least 1; any other is the percent.
	/// Both are multiplied by the number of spires of the side that give that bonus.
	static TBonuses wanted(const CSpireStore &store, unsigned side, int percent, const TBaseValue &base)
	{
		TBonuses out;
		percent = sanePercent(percent);
		if (percent <= 0 || (side != SpireSideKami && side != SpireSideKaravan))
			return out;
		for (int i = 0; i < (int)CSpireStore::NbSpires; ++i)
			if (store.isOnline(i) && store.owner(i) == side)
				++out[CSpireStore::def(i).Bonus];
		for (TBonuses::iterator it = out.begin(); it != out.end(); ++it)
		{
			const int64_t count = it->second;
			if (!isStat(it->first))
			{
				it->second = (int)(percent * count);
				continue;
			}
			const int64_t points = ((int64_t)(base ? base(it->first) : 0) * percent * count + 50) / 100;
			it->second = (int)(points < 1 ? 1 : points);
		}
		return out;
	}

	/// What to do to go from the bonuses a character has to the ones it should have: the ones to remove (also the ones whose value
	/// is not the right one: a value is never changed in place) and the ones to add. Nothing when they are equal.
	static void changes(const TBonuses &wanted, const TBonuses &actual, TBonuses &toRemove, TBonuses &toAdd)
	{
		toRemove.clear();
		toAdd.clear();
		for (TBonuses::const_iterator it = actual.begin(); it != actual.end(); ++it)
		{
			const TBonuses::const_iterator w = wanted.find(it->first);
			if (w == wanted.end() || w->second != it->second)
				toRemove.insert(*it);
		}
		for (TBonuses::const_iterator it = wanted.begin(); it != wanted.end(); ++it)
		{
			const TBonuses::const_iterator a = actual.find(it->first);
			if (a == actual.end() || a->second != it->second)
				toAdd.insert(*it);
		}
	}

	/// A short text that changes when what the members should have may have changed for all of them (an owner, an online state, the percent)
	static std::string signature(const CSpireStore &store, int percent)
	{
		std::string s(1, (char)('A' + sanePercent(percent)));
		for (int i = 0; i < (int)CSpireStore::NbSpires; ++i)
			s += store.isOnline(i) ? (char)('0' + store.owner(i)) : '-';
		return s;
	}
};

/// Gives the character the bonuses it should have, and takes away the other spire effects (see spire_bonus.cpp)
void spireBonusRefresh(CCharacter &character);

/// Called every update: refreshes the online characters every few seconds, at once when an owner, an online state or a setting changed
void spireBonusTickUpdate();

#endif // RY_SPIRE_BONUS_H
