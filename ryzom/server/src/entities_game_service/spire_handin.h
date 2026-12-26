// Classic+: the rules of handing in materials at a spire collector, without any link to the game so that they can be tested alone:
// the material of the day, the batches that the daily limit still allows, and which stacks of the bag make a batch.
// The conversation and the checks of the character are in spire_collector.cpp.

#ifndef RY_SPIRE_HANDIN_H
#define RY_SPIRE_HANDIN_H

#include <algorithm>
#include <stdint.h>
#include <string>
#include <vector>

namespace SPIRE_HANDIN
{

enum { NbMaterials = 47, NbLands = 5, SecondsPerDay = 86400 };

/// The materials that can be asked for: numbers of the raw materials (m<4 digits>dxa<ecosystem><grade>01.sitem) that can be dug up in all four lands
inline const unsigned *materials()
{
	static const unsigned table[NbMaterials] =
	{
		1, 6, 14, 15, 16, 21, 23, 31, 37, 40, 46, 49, 50, 53, 64, 93, 100, 101, 102, 103, 109, 113, 115, 117,
		118, 119, 123, 124, 125, 128, 142, 155, 497, 533, 534, 535, 541, 565, 610, 623, 624, 629, 630, 652, 659, 662, 679
	};
	return table;
}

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

/// The number of the material asked on a UTC day at the spires of a land, -1 for an unknown land. The land walks the table with its own
/// step (the table has a prime length, so every material comes round every 47 days and none comes two days running), starting
/// at its own place, so that two lands meet on one day of 47 at most.
inline int materialOfDay(unsigned day, int land)
{
	static const unsigned step[NbLands] = { 3, 7, 11, 13, 17 };
	static const unsigned start[NbLands] = { 0, 10, 20, 30, 40 };
	if (land < 0 || land >= (int)NbLands)
		return -1;
	return (int)materials()[(start[land] + (uint64_t)day * step[land]) % NbMaterials];
}

/// The sheet of the common, basic form of a material: it names the material in the texts
inline std::string materialSheetName(unsigned number)
{
	char buf[32];
	buf[0] = 'm';
	for (int i = 4; i >= 1; --i)
	{
		buf[i] = (char)('0' + number % 10);
		number /= 10;
	}
	buf[5] = 0;
	return std::string(buf) + "dxacb01.sitem";
}

/// The number of the material of a sheet such as m0014dxacb01.sitem (any ecosystem and grade of the "dxa" raw materials, with or
/// without the extension), -1 if the sheet is not one of the materials that can be asked for. m0014 does not match m0140.
inline int materialOfSheet(const std::string &sheet)
{
	std::string s = sheet;
	if (s.size() > 6 && s.compare(s.size() - 6, 6, ".sitem") == 0)
		s.resize(s.size() - 6);
	if (s.size() != 12 || s[0] != 'm' || s.compare(5, 3, "dxa") != 0 || s.compare(10, 2, "01") != 0)
		return -1;
	unsigned number = 0;
	for (int i = 1; i <= 4; ++i)
	{
		if (s[i] < '0' || s[i] > '9')
			return -1;
		number = number * 10 + (unsigned)(s[i] - '0');
	}
	if (std::string("cdfjlp").find(s[8]) == std::string::npos || std::string("abcdef").find(s[9]) == std::string::npos)
		return -1;
	for (unsigned i = 0; i < (unsigned)NbMaterials; ++i)
		if (materials()[i] == number)
			return (int)number;
	return -1;
}

/// The points a character earned today from hand-ins, from what is saved (the day and the points of that day). A saved day after
/// today (the clock went back) still counts, so that a clock cannot be used to earn more.
inline unsigned pointsToday(unsigned savedDay, unsigned savedPoints, unsigned today)
{
	return savedDay >= today ? savedPoints : 0;
}

/// The whole batches that the daily limit still allows. A setting of 0 or less for the points of a batch or of a day allows none.
inline unsigned batchesAllowed(unsigned earnedToday, int pointsPerBatch, int pointsPerDay)
{
	if (pointsPerBatch <= 0 || pointsPerDay <= 0)
		return 0;
	if (earnedToday >= (unsigned)pointsPerDay)
		return 0;
	return ((unsigned)pointsPerDay - earnedToday) / (unsigned)pointsPerBatch;
}

/// What is saved after earning points: the day (never earlier than the saved one) and the points of that day
inline void addPointsToday(unsigned &savedDay, unsigned &savedPoints, unsigned today, unsigned points)
{
	savedPoints = pointsToday(savedDay, savedPoints, today);
	if (savedDay < today)
		savedDay = today;
	savedPoints = (0xffffffffu - savedPoints < points) ? 0xffffffffu : savedPoints + points;
}

/// A stack of the bag
struct SStack
{
	SStack() : Slot(0), Quantity(0), Quality(0) {}
	SStack(unsigned slot, unsigned quantity, unsigned quality, const std::string &sheet) : Slot(slot), Quantity(quantity), Quality(quality), Sheet(sheet) {}

	unsigned	Slot;
	unsigned	Quantity;
	unsigned	Quality;
	std::string	Sheet;
};

/// What to take from a slot
struct SPick
{
	SPick() : Slot(0), Quantity(0) {}
	SPick(unsigned slot, unsigned quantity) : Slot(slot), Quantity(quantity) {}

	unsigned	Slot;
	unsigned	Quantity;
};

/// The units in the stacks that are the material and have this quality at least (a slot is counted once)
inline uint64_t unitsOf(const std::vector<SStack> &stacks, int material, unsigned minQuality)
{
	uint64_t total = 0;
	std::vector<unsigned> seen;
	for (size_t i = 0; i < stacks.size(); ++i)
	{
		if (stacks[i].Quantity == 0 || stacks[i].Quality < minQuality || materialOfSheet(stacks[i].Sheet) != material)
			continue;
		if (std::find(seen.begin(), seen.end(), stacks[i].Slot) != seen.end())
			continue;
		seen.push_back(stacks[i].Slot);
		total += stacks[i].Quantity;
	}
	return total;
}

/// Chooses the units to hand in, the stacks of the lowest quality first (then the lowest slot). One entry per slot, never more than the
/// stack has. False, and nothing chosen, when the stacks do not hold that many units.
inline bool chooseStacks(const std::vector<SStack> &stacks, int material, unsigned minQuality, uint64_t units, std::vector<SPick> &picks)
{
	picks.clear();
	if (units == 0 || unitsOf(stacks, material, minQuality) < units)
		return false;
	std::vector<SStack> usable;
	for (size_t i = 0; i < stacks.size(); ++i)
	{
		if (stacks[i].Quantity == 0 || stacks[i].Quality < minQuality || materialOfSheet(stacks[i].Sheet) != material)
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
		for (; j > 0 && (usable[j - 1].Quality > s.Quality || (usable[j - 1].Quality == s.Quality && usable[j - 1].Slot > s.Slot)); --j)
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
inline unsigned batchesIn(const std::vector<SStack> &stacks, int material, unsigned minQuality, unsigned batchSize)
{
	if (batchSize == 0)
		return 0;
	return (unsigned)std::min<uint64_t>(unitsOf(stacks, material, minQuality) / batchSize, 0xffffffffu);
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
