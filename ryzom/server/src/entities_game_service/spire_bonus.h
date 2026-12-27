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

/// The side of a character: Kami or Karavan when it is a member of that faction, else none
unsigned spireSideOf(const CCharacter &c);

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

	//-------------------------------------------------------------------------
	// the same rules without any string or map: a bonus is a slot (see spire_defs.h), -1 is "not there". This is what the pass over the
	// players does every few seconds; the strings above are used only when something has to be changed.

	enum { NbSlots = NbSpireBonusSlots, NbStatSlots = 8 };

	/// The number of online spires that a side owns, by slot of their bonus (all 0 for a side that is not Kami or Karavan)
	static void ownedCounts(const CSpireStore &store, unsigned side, int counts[NbSlots])
	{
		for (int k = 0; k < (int)NbSlots; ++k)
			counts[k] = 0;
		if (side != SpireSideKami && side != SpireSideKaravan)
			return;
		const int *slots = spireBonusSlots();
		for (int i = 0; i < (int)CSpireStore::NbSpires; ++i)
			if (slots[i] >= 0 && store.isOnline(i) && store.owner(i) == side)
				++counts[slots[i]];
	}

	/// What a member should have: the value by slot, -1 where nothing (the same as wanted(), by slot). base(slot): the character's own
	/// value of the characteristic of a stat slot, asked only for the stat slots that are owned.
	static void wantedSlots(const int counts[NbSlots], int percent, const std::function<int(int slot)> &base, int out[NbSlots])
	{
		percent = sanePercent(percent);
		for (int k = 0; k < (int)NbSlots; ++k)
		{
			out[k] = -1;
			if (percent <= 0 || counts[k] <= 0)
				continue;
			const int64_t count = counts[k];
			if (k >= (int)NbStatSlots)
			{
				out[k] = (int)(percent * count);
				continue;
			}
			const int64_t points = ((int64_t)(base ? base(k) : 0) * percent * count + 50) / 100;
			out[k] = (int)(points < 1 ? 1 : points);
		}
	}

	static bool sameSlots(const int a[NbSlots], const int b[NbSlots])
	{
		for (int k = 0; k < (int)NbSlots; ++k)
			if (a[k] != b[k])
				return false;
		return true;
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
