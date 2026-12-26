// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2026  Winch Gate Property Limited
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU Affero General Public License as
// published by the Free Software Foundation, either version 3 of the
// License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU Affero General Public License for more details.
//
// You should have received a copy of the GNU Affero General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.

// Classic+ faction spires: the rules of handing in materials at a collector.

#include <gtest/gtest.h>

#include <map>
#include <set>
#include <string>
#include <vector>

#include "../../entities_game_service/spire_handin.h"

using namespace SPIRE_HANDIN;

namespace /* anonymous */ {

const unsigned Day0 = 20000;

//-----------------------------------------------------------------------------
// the material of the day

TEST(SpireHandIn, TableHasNoDuplicate)
{
	std::set<unsigned> seen;
	for (unsigned i = 0; i < (unsigned)NbMaterials; ++i)
		EXPECT_TRUE(seen.insert(materials()[i]).second) << materials()[i];
	EXPECT_EQ(seen.size(), 47u);
}

TEST(SpireHandIn, Lands)
{
	EXPECT_EQ(landIndex("fyros"), 0);
	EXPECT_EQ(landIndex("matis"), 1);
	EXPECT_EQ(landIndex("tryker"), 2);
	EXPECT_EQ(landIndex("zorai"), 3);
	EXPECT_EQ(landIndex("roots"), 4);
	EXPECT_EQ(landIndex("Fyros"), -1);
	EXPECT_EQ(landIndex(""), -1);
	EXPECT_EQ(materialOfDay(Day0, -1), -1);
	EXPECT_EQ(materialOfDay(Day0, 5), -1);
}

TEST(SpireHandIn, MaterialIsDeterministicAndFromTheTable)
{
	std::set<unsigned> table(materials(), materials() + NbMaterials);
	for (int land = 0; land < (int)NbLands; ++land)
		for (unsigned d = Day0; d < Day0 + 200; ++d)
		{
			const int m = materialOfDay(d, land);
			EXPECT_EQ(m, materialOfDay(d, land));
			EXPECT_EQ(table.count((unsigned)m), 1u) << m;
		}
}

TEST(SpireHandIn, EveryMaterialComesRoundForEveryLand)
{
	for (int land = 0; land < (int)NbLands; ++land)
	{
		std::set<int> seen;
		for (unsigned d = Day0; d < Day0 + 47; ++d)
			seen.insert(materialOfDay(d, land));
		EXPECT_EQ(seen.size(), 47u) << "land " << land;
	}
}

TEST(SpireHandIn, NeverTheSameMaterialTwoDaysRunning)
{
	for (int land = 0; land < (int)NbLands; ++land)
		for (unsigned d = 0; d < 3000; ++d)
			EXPECT_NE(materialOfDay(d, land), materialOfDay(d + 1, land)) << "land " << land << " day " << d;
}

TEST(SpireHandIn, TheCycleRepeatsAfter47Days)
{
	for (int land = 0; land < (int)NbLands; ++land)
		EXPECT_EQ(materialOfDay(Day0, land), materialOfDay(Day0 + 47, land));
}

TEST(SpireHandIn, LandsAskDifferentMaterialsMostDays)
{
	unsigned allDifferent = 0;
	for (unsigned d = Day0; d < Day0 + 47; ++d)
	{
		std::set<int> day;
		for (int land = 0; land < (int)NbLands; ++land)
			day.insert(materialOfDay(d, land));
		if (day.size() == (size_t)NbLands)
			++allDifferent;
	}
	EXPECT_GE(allDifferent, 35u);
	// two lands share a material on one day of 47 at most
	for (int a = 0; a < (int)NbLands; ++a)
		for (int b = a + 1; b < (int)NbLands; ++b)
		{
			unsigned same = 0;
			for (unsigned d = Day0; d < Day0 + 47; ++d)
				if (materialOfDay(d, a) == materialOfDay(d, b))
					++same;
			EXPECT_LE(same, 1u) << a << " " << b;
		}
}

TEST(SpireHandIn, DayIsTheUtcDay)
{
	EXPECT_EQ(dayOf(0), 0u);
	EXPECT_EQ(dayOf(86399), 0u);
	EXPECT_EQ(dayOf(86400), 1u);
	EXPECT_EQ(dayOf(5 * 86400 + 3), 5u);
}

//-----------------------------------------------------------------------------
// the sheets

TEST(SpireHandIn, SheetNames)
{
	EXPECT_EQ(materialSheetName(14), "m0014dxacb01.sitem");
	EXPECT_EQ(materialSheetName(1), "m0001dxacb01.sitem");
	EXPECT_EQ(materialSheetName(497), "m0497dxacb01.sitem");
	for (unsigned i = 0; i < (unsigned)NbMaterials; ++i)
		EXPECT_EQ(materialOfSheet(materialSheetName(materials()[i])), (int)materials()[i]);
}

TEST(SpireHandIn, SheetMatching)
{
	EXPECT_EQ(materialOfSheet("m0014dxacb01.sitem"), 14);
	EXPECT_EQ(materialOfSheet("m0014dxacb01"), 14);
	EXPECT_EQ(materialOfSheet("m0014dxadf01.sitem"), 14);	// any ecosystem and grade
	EXPECT_EQ(materialOfSheet("m0014dxapd01.sitem"), 14);
	EXPECT_EQ(materialOfSheet("m0014dxajf01.sitem"), 14);
	// another material that starts or ends alike
	EXPECT_EQ(materialOfSheet("m0140dxacb01.sitem"), -1);
	EXPECT_EQ(materialOfSheet("m0001dxacb01.sitem"), 1);
	EXPECT_EQ(materialOfSheet("m0010dxacb01.sitem"), -1);
	EXPECT_EQ(materialOfSheet("m0141dxacb01.sitem"), -1);
	// not raw materials of that series, or not materials at all
	EXPECT_EQ(materialOfSheet("m0014cchca01.sitem"), -1);
	EXPECT_EQ(materialOfSheet("m0014dxacb02.sitem"), -1);
	EXPECT_EQ(materialOfSheet("m0014dxaxb01.sitem"), -1);
	EXPECT_EQ(materialOfSheet("m0014dxacz01.sitem"), -1);
	EXPECT_EQ(materialOfSheet("m00x4dxacb01.sitem"), -1);
	EXPECT_EQ(materialOfSheet("M0014dxacb01.sitem"), -1);
	EXPECT_EQ(materialOfSheet("m0014dxacb01.sbrick"), -1);
	EXPECT_EQ(materialOfSheet("m0014dxacb01x"), -1);
	EXPECT_EQ(materialOfSheet("icpmo01.sitem"), -1);
	EXPECT_EQ(materialOfSheet(""), -1);
	EXPECT_EQ(materialOfSheet(".sitem"), -1);
}

//-----------------------------------------------------------------------------
// the daily limit

TEST(SpireHandIn, PointsTodayFollowTheDay)
{
	EXPECT_EQ(pointsToday(100, 35, 100), 35u);
	EXPECT_EQ(pointsToday(99, 35, 100), 0u);
	EXPECT_EQ(pointsToday(0, 0, 100), 0u);
	// the clock went back: what was earned still counts
	EXPECT_EQ(pointsToday(101, 35, 100), 35u);
}

TEST(SpireHandIn, BatchesAllowed)
{
	EXPECT_EQ(batchesAllowed(0, 5, 50), 10u);
	EXPECT_EQ(batchesAllowed(5, 5, 50), 9u);
	EXPECT_EQ(batchesAllowed(46, 5, 50), 0u);		// only whole batches
	EXPECT_EQ(batchesAllowed(45, 5, 50), 1u);
	EXPECT_EQ(batchesAllowed(47, 5, 50), 0u);
	EXPECT_EQ(batchesAllowed(50, 5, 50), 0u);
	EXPECT_EQ(batchesAllowed(500, 5, 50), 0u);		// over the limit (the limit was lowered)
	EXPECT_EQ(batchesAllowed(0, 7, 50), 7u);
	EXPECT_EQ(batchesAllowed(0, 60, 50), 0u);		// a batch worth more than the day
	EXPECT_EQ(batchesAllowed(0xffffffffu, 5, 50), 0u);
}

TEST(SpireHandIn, BatchesAllowedWithBadSettings)
{
	EXPECT_EQ(batchesAllowed(0, 0, 50), 0u);
	EXPECT_EQ(batchesAllowed(0, -5, 50), 0u);
	EXPECT_EQ(batchesAllowed(0, 5, 0), 0u);
	EXPECT_EQ(batchesAllowed(0, 5, -50), 0u);
	EXPECT_EQ(batchesAllowed(0, 0, 0), 0u);
	EXPECT_EQ(batchesAllowed(0, 5, 2000000000), 400000000u);
}

TEST(SpireHandIn, AddPointsToday)
{
	unsigned day = 0, points = 0;
	addPointsToday(day, points, 100, 5);
	EXPECT_EQ(day, 100u);
	EXPECT_EQ(points, 5u);
	addPointsToday(day, points, 100, 10);
	EXPECT_EQ(points, 15u);
	// a new day starts again
	addPointsToday(day, points, 101, 5);
	EXPECT_EQ(day, 101u);
	EXPECT_EQ(points, 5u);
	// the clock went back: the saved day stays and the points add to it
	addPointsToday(day, points, 100, 5);
	EXPECT_EQ(day, 101u);
	EXPECT_EQ(points, 10u);
	// no overflow
	points = 0xfffffffeu;
	addPointsToday(day, points, 101, 10);
	EXPECT_EQ(points, 0xffffffffu);
}

TEST(SpireHandIn, LimitOverADay)
{
	// ten batches fill the day, the next day opens it again
	unsigned day = 0, points = 0;
	unsigned today = 7;
	unsigned handed = 0;
	while (batchesAllowed(pointsToday(day, points, today), 5, 50) != 0)
	{
		addPointsToday(day, points, today, 5);
		++handed;
	}
	EXPECT_EQ(handed, 10u);
	EXPECT_EQ(batchesAllowed(pointsToday(day, points, today + 1), 5, 50), 10u);
	EXPECT_EQ(batchesAllowed(pointsToday(day, points, today - 1), 5, 50), 0u);
}

TEST(SpireHandIn, PluralForms)
{
	EXPECT_EQ(pluralForm(1), 0);
	EXPECT_EQ(pluralForm(21), 0);
	EXPECT_EQ(pluralForm(11), 2);
	EXPECT_EQ(pluralForm(2), 1);
	EXPECT_EQ(pluralForm(24), 1);
	EXPECT_EQ(pluralForm(12), 2);
	EXPECT_EQ(pluralForm(5), 2);
	EXPECT_EQ(pluralForm(0), 2);
	EXPECT_EQ(pluralForm(10), 2);
}

//-----------------------------------------------------------------------------
// choosing the stacks

// the material 14 in the common basic form, and the same in the desert
const char *M14 = "m0014dxacb01.sitem";
const char *M14d = "m0014dxadd01.sitem";
const char *M140 = "m0140dxacb01.sitem";
const char *Other = "m0015dxacb01.sitem";

unsigned total(const std::vector<SPick> &picks)
{
	unsigned t = 0;
	for (size_t i = 0; i < picks.size(); ++i)
		t += picks[i].Quantity;
	return t;
}

TEST(SpireHandIn, OneStackExactlyEnough)
{
	std::vector<SStack> bag;
	bag.push_back(SStack(3, 50, 80, M14));
	std::vector<SPick> picks;
	ASSERT_TRUE(chooseStacks(bag, 14, 50, 50, picks));
	ASSERT_EQ(picks.size(), 1u);
	EXPECT_EQ(picks[0].Slot, 3u);
	EXPECT_EQ(picks[0].Quantity, 50u);
	EXPECT_FALSE(chooseStacks(bag, 14, 50, 51, picks));
	EXPECT_TRUE(picks.empty());
}

TEST(SpireHandIn, LowestQualityFirst)
{
	std::vector<SStack> bag;
	bag.push_back(SStack(0, 50, 200, M14));
	bag.push_back(SStack(1, 50, 60, M14d));
	bag.push_back(SStack(2, 50, 120, M14));
	std::vector<SPick> picks;
	ASSERT_TRUE(chooseStacks(bag, 14, 50, 50, picks));
	ASSERT_EQ(picks.size(), 1u);
	EXPECT_EQ(picks[0].Slot, 1u);
	ASSERT_TRUE(chooseStacks(bag, 14, 50, 100, picks));
	ASSERT_EQ(picks.size(), 2u);
	EXPECT_EQ(picks[0].Slot, 1u);
	EXPECT_EQ(picks[1].Slot, 2u);
	EXPECT_EQ(total(picks), 100u);
}

TEST(SpireHandIn, AcrossSeveralStacks)
{
	std::vector<SStack> bag;
	bag.push_back(SStack(5, 20, 100, M14));
	bag.push_back(SStack(6, 20, 100, M14d));
	bag.push_back(SStack(7, 25, 100, M14));
	std::vector<SPick> picks;
	ASSERT_TRUE(chooseStacks(bag, 14, 50, 50, picks));
	// the same quality: the lowest slot first; the last stack gives what is left
	ASSERT_EQ(picks.size(), 3u);
	EXPECT_EQ(picks[0].Slot, 5u);
	EXPECT_EQ(picks[0].Quantity, 20u);
	EXPECT_EQ(picks[1].Slot, 6u);
	EXPECT_EQ(picks[1].Quantity, 20u);
	EXPECT_EQ(picks[2].Slot, 7u);
	EXPECT_EQ(picks[2].Quantity, 10u);
}

TEST(SpireHandIn, StopsWhenEnough)
{
	std::vector<SStack> bag;
	bag.push_back(SStack(0, 100, 50, M14));
	bag.push_back(SStack(1, 100, 60, M14));
	std::vector<SPick> picks;
	ASSERT_TRUE(chooseStacks(bag, 14, 50, 50, picks));
	ASSERT_EQ(picks.size(), 1u);
	EXPECT_EQ(picks[0].Quantity, 50u);
	ASSERT_TRUE(chooseStacks(bag, 14, 50, 150, picks));
	ASSERT_EQ(picks.size(), 2u);
	EXPECT_EQ(picks[0].Quantity, 100u);
	EXPECT_EQ(picks[1].Quantity, 50u);
}

TEST(SpireHandIn, TooFew)
{
	std::vector<SStack> bag;
	bag.push_back(SStack(0, 30, 100, M14));
	bag.push_back(SStack(1, 19, 100, M14d));
	std::vector<SPick> picks;
	EXPECT_FALSE(chooseStacks(bag, 14, 50, 50, picks));
	EXPECT_TRUE(picks.empty());
	EXPECT_EQ(unitsOf(bag, 14, 50), 49u);
	EXPECT_EQ(batchesIn(bag, 14, 50, 50), 0u);
}

TEST(SpireHandIn, QualityTooLow)
{
	std::vector<SStack> bag;
	bag.push_back(SStack(0, 50, 49, M14));
	bag.push_back(SStack(1, 49, 50, M14));
	std::vector<SPick> picks;
	EXPECT_FALSE(chooseStacks(bag, 14, 50, 50, picks));
	EXPECT_EQ(unitsOf(bag, 14, 50), 49u);
	bag.push_back(SStack(2, 1, 50, M14));
	ASSERT_TRUE(chooseStacks(bag, 14, 50, 50, picks));
	EXPECT_EQ(total(picks), 50u);
	for (size_t i = 0; i < picks.size(); ++i)
		EXPECT_NE(picks[i].Slot, 0u);
}

TEST(SpireHandIn, OtherMaterialsAreNotTaken)
{
	std::vector<SStack> bag;
	bag.push_back(SStack(0, 500, 100, M140));
	bag.push_back(SStack(1, 500, 100, Other));
	bag.push_back(SStack(2, 500, 100, "m0014cchca01.sitem"));
	bag.push_back(SStack(3, 500, 100, "icpmo01.sitem"));
	bag.push_back(SStack(4, 10, 100, M14));
	std::vector<SPick> picks;
	EXPECT_FALSE(chooseStacks(bag, 14, 50, 50, picks));
	EXPECT_EQ(unitsOf(bag, 14, 50), 10u);
	ASSERT_TRUE(chooseStacks(bag, 14, 50, 10, picks));
	ASSERT_EQ(picks.size(), 1u);
	EXPECT_EQ(picks[0].Slot, 4u);
}

TEST(SpireHandIn, NothingAsked)
{
	std::vector<SStack> bag;
	bag.push_back(SStack(0, 50, 100, M14));
	std::vector<SPick> picks;
	EXPECT_FALSE(chooseStacks(bag, 14, 50, 0, picks));
	EXPECT_TRUE(picks.empty());
	EXPECT_FALSE(chooseStacks(std::vector<SStack>(), 14, 50, 1, picks));
}

TEST(SpireHandIn, EmptyStacksAreSkipped)
{
	std::vector<SStack> bag;
	bag.push_back(SStack(0, 0, 50, M14));
	bag.push_back(SStack(1, 50, 90, M14));
	std::vector<SPick> picks;
	ASSERT_TRUE(chooseStacks(bag, 14, 50, 50, picks));
	ASSERT_EQ(picks.size(), 1u);
	EXPECT_EQ(picks[0].Slot, 1u);
}

TEST(SpireHandIn, OneEntryPerSlot)
{
	// a slot listed twice is counted once, and taken once
	std::vector<SStack> bag;
	bag.push_back(SStack(2, 30, 100, M14));
	bag.push_back(SStack(2, 30, 100, M14));
	bag.push_back(SStack(4, 30, 100, M14));
	std::vector<SPick> picks;
	EXPECT_EQ(unitsOf(bag, 14, 50), 60u);
	EXPECT_FALSE(chooseStacks(bag, 14, 50, 61, picks));
	ASSERT_TRUE(chooseStacks(bag, 14, 50, 60, picks));
	std::set<unsigned> slots;
	for (size_t i = 0; i < picks.size(); ++i)
		EXPECT_TRUE(slots.insert(picks[i].Slot).second);
	EXPECT_EQ(total(picks), 60u);
	for (size_t i = 0; i < picks.size(); ++i)
		EXPECT_LE(picks[i].Quantity, 30u);
}

TEST(SpireHandIn, NeverMoreThanTheStackHas)
{
	std::vector<SStack> bag;
	for (unsigned i = 0; i < 12; ++i)
		bag.push_back(SStack(i, 7 + i, 50 + (i * 37) % 100, i % 2 ? M14 : M14d));
	for (unsigned units = 1; units <= 200; units += 13)
	{
		std::vector<SPick> picks;
		if (!chooseStacks(bag, 14, 50, units, picks))
		{
			EXPECT_LT(unitsOf(bag, 14, 50), (uint64_t)units);
			continue;
		}
		EXPECT_EQ(total(picks), units);
		std::set<unsigned> slots;
		for (size_t i = 0; i < picks.size(); ++i)
		{
			EXPECT_TRUE(slots.insert(picks[i].Slot).second);
			EXPECT_GT(picks[i].Quantity, 0u);
			EXPECT_LE(picks[i].Quantity, bag[picks[i].Slot].Quantity);
		}
	}
}

TEST(SpireHandIn, BatchesInTheBag)
{
	std::vector<SStack> bag;
	bag.push_back(SStack(0, 120, 80, M14));
	bag.push_back(SStack(1, 40, 80, M14d));
	EXPECT_EQ(batchesIn(bag, 14, 50, 50), 3u);
	EXPECT_EQ(batchesIn(bag, 14, 90, 50), 0u);
	EXPECT_EQ(batchesIn(bag, 14, 50, 0), 0u);
	EXPECT_EQ(batchesIn(bag, 15, 50, 50), 0u);
}

} // namespace
