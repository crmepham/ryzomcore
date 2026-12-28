// Classic+: the rules of handing in materials at a spire collector, without any link to the game so that they can be tested alone:
// the component of the day, the batches that the daily limit still allows, and which stacks of the bag make a batch.
// The conversation and the checks of the character are in spire_collector.cpp.

#ifndef RY_SPIRE_HANDIN_H
#define RY_SPIRE_HANDIN_H

#include <algorithm>
#include <stdint.h>
#include <string>
#include <vector>

namespace SPIRE_HANDIN
{

enum { NbComponents = 20, NbLands = 5, SecondsPerDay = 86400 };

/// The components that can be asked for: numbers of RM_FABER_TYPE (rm_family.h), all but the parts of tools. In every land materials
/// for each of them can be dug up and hunted.
inline const unsigned *components()
{
	static const unsigned table[NbComponents] =
	{
		0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17,	// blade to jewel
		24, 25															// clothes, magic focus
	};
	return table;
}

/// The bit of a land in SStack::Lands; a material of all lands has them all
inline unsigned landBit(int land) { return land < 0 || land >= (int)NbLands ? 0u : 1u << land; }
inline unsigned allLands() { return (1u << (unsigned)NbLands) - 1; }

/// 0 to 4 for fyros, matis, tryker, zorai and roots; -1 for anything else
inline int landIndex(const std::string &land)
{
	static const char *names[NbLands] = { "fyros", "matis", "tryker", "zorai", "roots" };
	for (int i = 0; i < (int)NbLands; ++i)
		if (land == names[i])
			return i;
	return -1;
}

/// The UTC day of a time in seconds since 1970
inline unsigned dayOf(unsigned seconds) { return seconds / (unsigned)SecondsPerDay; }

/// The component asked on a UTC day at the spires of a land, -1 for an unknown land. The land walks the table with its own step (none
/// shares a factor with the length of the table, so every component comes round every 20 days and none comes two days running), and
/// the places where they start make two lands meet as rarely as possible.
inline int componentOfDay(unsigned day, int land)
{
	static const unsigned step[NbLands] = { 3, 7, 9, 11, 13 };
	static const unsigned start[NbLands] = { 0, 1, 0, 3, 2 };
	if (land < 0 || land >= (int)NbLands)
		return -1;
	return (int)components()[(start[land] + (uint64_t)day * step[land]) % NbComponents];
}

/// What a collector asks for: any materials of the land that make the component, mixed as the player likes
struct SAsk
{
	SAsk() : Component(-1), Land(-1), MinQuality(0) {}
	SAsk(int component, int land, unsigned minQuality) : Component(component), Land(land), MinQuality(minQuality) {}

	int			Component;
	int			Land;
	unsigned	MinQuality;
};

/// The whole batches that the daily limit still allows. A setting of 0 or less for the points of a batch or of a day allows none.
inline unsigned batchesAllowed(unsigned earnedToday, int pointsPerBatch, int pointsPerDay)
{
	if (pointsPerBatch <= 0 || pointsPerDay <= 0)
		return 0;
	if (earnedToday >= (unsigned)pointsPerDay)
		return 0;
	return ((unsigned)pointsPerDay - earnedToday) / (unsigned)pointsPerBatch;
}

/// The extra batches a day for the fame (-100 to 100) of the player with the side that takes them: perStep more from 50, twice that at 100.
/// Less fame never takes any away. A setting of 0 or less gives none.
inline unsigned fameBatches(int fame, int perStep)
{
	if (fame < 50 || perStep <= 0)
		return 0;
	return (fame >= 100 ? 2u : 1u) * (unsigned)perStep;
}

/// The same with the extra batches: they are added to the limit in points, so what was earned today still counts
inline unsigned batchesAllowed(unsigned earnedToday, int pointsPerBatch, int pointsPerDay, unsigned extraBatches)
{
	if (pointsPerBatch <= 0 || pointsPerDay <= 0)
		return 0;
	const long long limit = (long long)pointsPerDay / pointsPerBatch * pointsPerBatch + (long long)extraBatches * pointsPerBatch;
	return batchesAllowed(earnedToday, pointsPerBatch, (int)(limit > 0x7fffffff ? 0x7fffffff : limit));
}

/// A stack of raw materials of the bag
struct SStack
{
	SStack() : Slot(0), Quantity(0), Quality(0), Components(0), Lands(0), Grade(0) {}
	SStack(unsigned slot, unsigned quantity, unsigned quality, unsigned components, unsigned lands, unsigned grade)
		: Slot(slot), Quantity(quantity), Quality(quality), Components(components), Lands(lands), Grade(grade) {}

	unsigned	Slot;
	unsigned	Quantity;
	unsigned	Quality;
	unsigned	Components;	// a bit for each component that the material makes
	unsigned	Lands;		// see landBit()
	unsigned	Grade;		// 0 basic to 4 supreme (RM_CLASS_TYPE)
};

/// Basic materials are never taken: they are the ones that the merchants sell without end, and what a spire gets must be dug up or hunted.
/// Supreme materials are never taken: they are rare, and a player who hands in everything would lose them without noticing
enum { MinGrade = 1, MaxGrade = 3 };

/// Whether a stack is what the collector asks for
inline bool fits(const SStack &s, const SAsk &ask)
{
	return s.Quantity != 0 && s.Quality >= ask.MinQuality && s.Grade >= (unsigned)MinGrade && s.Grade <= (unsigned)MaxGrade
		&& ask.Component >= 0 && ask.Component < 32 && (s.Components & (1u << ask.Component)) != 0
		&& (s.Lands & landBit(ask.Land)) != 0;
}

/// What to take from a slot
struct SPick
{
	SPick() : Slot(0), Quantity(0) {}
	SPick(unsigned slot, unsigned quantity) : Slot(slot), Quantity(quantity) {}

	unsigned	Slot;
	unsigned	Quantity;
};

/// The units in the stacks that fit (a slot is counted once)
inline uint64_t unitsOf(const std::vector<SStack> &stacks, const SAsk &ask)
{
	uint64_t total = 0;
	std::vector<unsigned> seen;
	for (size_t i = 0; i < stacks.size(); ++i)
	{
		if (!fits(stacks[i], ask))
			continue;
		if (std::find(seen.begin(), seen.end(), stacks[i].Slot) != seen.end())
			continue;
		seen.push_back(stacks[i].Slot);
		total += stacks[i].Quantity;
	}
	return total;
}

/// The order in which stacks are used up
inline bool before(const SStack &a, const SStack &b)
{
	if (a.Grade != b.Grade)
		return a.Grade < b.Grade;
	if (a.Quality != b.Quality)
		return a.Quality < b.Quality;
	return a.Slot < b.Slot;
}

/// Chooses the units to hand in, the stacks of the lowest grade first, then of the lowest quality (then the lowest slot). One entry per slot, never more than the
/// stack has. False, and nothing chosen, when the stacks do not hold that many units.
inline bool chooseStacks(const std::vector<SStack> &stacks, const SAsk &ask, uint64_t units, std::vector<SPick> &picks)
{
	picks.clear();
	if (units == 0 || unitsOf(stacks, ask) < units)
		return false;
	std::vector<SStack> usable;
	for (size_t i = 0; i < stacks.size(); ++i)
	{
		if (!fits(stacks[i], ask))
			continue;
		bool dup = false;
		for (size_t j = 0; j < usable.size(); ++j)
			dup = dup || usable[j].Slot == stacks[i].Slot;
		if (!dup)
			usable.push_back(stacks[i]);
	}
	for (size_t i = 1; i < usable.size(); ++i)
	{
		const SStack s = usable[i];
		size_t j = i;
		for (; j > 0 && before(s, usable[j - 1]); --j)
			usable[j] = usable[j - 1];
		usable[j] = s;
	}
	uint64_t left = units;
	for (size_t i = 0; i < usable.size() && left != 0; ++i)
	{
		const unsigned take = (unsigned)std::min<uint64_t>(left, usable[i].Quantity);
		picks.push_back(SPick(usable[i].Slot, take));
		left -= take;
	}
	return true;
}

/// How many whole batches of this many units the stacks hold
inline unsigned batchesIn(const std::vector<SStack> &stacks, const SAsk &ask, unsigned batchSize)
{
	if (batchSize == 0)
		return 0;
	return (unsigned)std::min<uint64_t>(unitsOf(stacks, ask) / batchSize, 0xffffffffu);
}

/// The plural form of a number for the phrases (0 one, 1 few, 2 many: the rule of Russian, the other languages use the number itself)
inline int pluralForm(unsigned n)
{
	if (n % 10 == 1 && n % 100 != 11)
		return 0;
	if (n % 10 >= 2 && n % 10 <= 4 && (n % 100 < 12 || n % 100 > 14))
		return 1;
	return 2;
}

} // SPIRE_HANDIN

#endif // RY_SPIRE_HANDIN_H
