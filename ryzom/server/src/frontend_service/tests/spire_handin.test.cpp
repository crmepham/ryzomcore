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
// the component of the day

TEST(SpireHandIn, ComponentsHaveNoDuplicate)
{
	std::set<unsigned> seen;
	for (unsigned i = 0; i < (unsigned)NbComponents; ++i)
		EXPECT_TRUE(seen.insert(components()[i]).second) << components()[i];
	EXPECT_EQ(seen.size(), 20u);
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
	EXPECT_EQ(componentOfDay(Day0, -1), -1);
	EXPECT_EQ(componentOfDay(Day0, 5), -1);
}

TEST(SpireHandIn, ComponentIsDeterministicAndFromTheTable)
{
	std::set<unsigned> table(components(), components() + NbComponents);
	for (int land = 0; land < (int)NbLands; ++land)
		for (unsigned d = Day0; d < Day0 + 200; ++d)
		{
			const int m = componentOfDay(d, land);
			EXPECT_EQ(m, componentOfDay(d, land));
			EXPECT_EQ(table.count((unsigned)m), 1u) << m;
		}
}

TEST(SpireHandIn, EveryComponentComesRoundForEveryLand)
{
	for (int land = 0; land < (int)NbLands; ++land)
	{
		std::set<int> seen;
		for (unsigned d = Day0; d < Day0 + 20; ++d)
			seen.insert(componentOfDay(d, land));
		EXPECT_EQ(seen.size(), 20u) << "land " << land;
	}
}

TEST(SpireHandIn, NeverTheSameComponentTwoDaysRunning)
{
	for (int land = 0; land < (int)NbLands; ++land)
		for (unsigned d = 0; d < 3000; ++d)
			EXPECT_NE(componentOfDay(d, land), componentOfDay(d + 1, land)) << "land " << land << " day " << d;
}

TEST(SpireHandIn, TheCycleRepeatsAfter20Days)
{
	for (int land = 0; land < (int)NbLands; ++land)
		EXPECT_EQ(componentOfDay(Day0, land), componentOfDay(Day0 + 20, land));
}

TEST(SpireHandIn, LandsAskDifferentComponentsMostDays)
{
	unsigned allDifferent = 0;
	for (unsigned d = Day0; d < Day0 + 20; ++d)
	{
		std::set<int> day;
		for (int land = 0; land < (int)NbLands; ++land)
			day.insert(componentOfDay(d, land));
		if (day.size() == (size_t)NbLands)
			++allDifferent;
	}
	EXPECT_GE(allDifferent, 18u);
	// two lands share a component on two days of 20 at most
	for (int a = 0; a < (int)NbLands; ++a)
		for (int b = a + 1; b < (int)NbLands; ++b)
		{
			unsigned same = 0;
			for (unsigned d = Day0; d < Day0 + 20; ++d)
				if (componentOfDay(d, a) == componentOfDay(d, b))
					++same;
			EXPECT_LE(same, 2u) << a << " " << b;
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
// the daily limit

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

TEST(SpireHandIn, FameGivesMoreBatches)
{
	EXPECT_EQ(fameBatches(-100, 1), 0u);
	EXPECT_EQ(fameBatches(0, 1), 0u);
	EXPECT_EQ(fameBatches(49, 1), 0u);
	EXPECT_EQ(fameBatches(50, 1), 1u);
	EXPECT_EQ(fameBatches(99, 1), 1u);
	EXPECT_EQ(fameBatches(100, 1), 2u);
	EXPECT_EQ(fameBatches(100, 0), 0u);				// off
	EXPECT_EQ(fameBatches(100, -3), 0u);

	EXPECT_EQ(batchesAllowed(0, 5, 50, 0), 10u);
	EXPECT_EQ(batchesAllowed(0, 5, 50, 1), 11u);
	EXPECT_EQ(batchesAllowed(0, 5, 50, 2), 12u);
	EXPECT_EQ(batchesAllowed(50, 5, 50, 0), 0u);
	EXPECT_EQ(batchesAllowed(50, 5, 50, 1), 1u);	// what was earned today still counts
	EXPECT_EQ(batchesAllowed(55, 5, 50, 1), 0u);
	EXPECT_EQ(batchesAllowed(60, 5, 50, 1), 0u);	// the fame fell after the hand-in
	EXPECT_EQ(batchesAllowed(0, 7, 50, 1), 8u);		// a limit that isn't whole batches: one more, not two
	EXPECT_EQ(batchesAllowed(0, 0, 50, 2), 0u);
	EXPECT_EQ(batchesAllowed(0, 5, 0, 2), 0u);		// no hand-ins at all stays none
	EXPECT_EQ(batchesAllowed(0, 5, 0x7fffffff, 2), 0x7fffffffu / 5);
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

const int Stuffing = 14, Lining = 13, Blade = 0;
const int Fyros = 0, Matis = 1;
const SAsk Ask(Stuffing, Fyros, 50);

// a stack for a land (-1: found in all of them)
SStack stack(unsigned slot, unsigned quantity, unsigned quality, int land = -1, unsigned grade = 1, unsigned components = 1u << 14 | 1u << 13)
{
	return SStack(slot, quantity, quality, components, land < 0 ? allLands() : landBit(land), grade);
}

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
	bag.push_back(stack(3, 50, 80));
	std::vector<SPick> picks;
	ASSERT_TRUE(chooseStacks(bag, Ask, 50, picks));
	ASSERT_EQ(picks.size(), 1u);
	EXPECT_EQ(picks[0].Slot, 3u);
	EXPECT_EQ(picks[0].Quantity, 50u);
	EXPECT_FALSE(chooseStacks(bag, Ask, 51, picks));
	EXPECT_TRUE(picks.empty());
}

TEST(SpireHandIn, LowestQualityFirst)
{
	std::vector<SStack> bag;
	bag.push_back(stack(0, 50, 200));
	bag.push_back(stack(1, 50, 60, Fyros));
	bag.push_back(stack(2, 50, 120));
	std::vector<SPick> picks;
	ASSERT_TRUE(chooseStacks(bag, Ask, 50, picks));
	ASSERT_EQ(picks.size(), 1u);
	EXPECT_EQ(picks[0].Slot, 1u);
	ASSERT_TRUE(chooseStacks(bag, Ask, 100, picks));
	ASSERT_EQ(picks.size(), 2u);
	EXPECT_EQ(picks[0].Slot, 1u);
	EXPECT_EQ(picks[1].Slot, 2u);
	EXPECT_EQ(total(picks), 100u);
}

TEST(SpireHandIn, AcrossSeveralStacks)
{
	std::vector<SStack> bag;
	bag.push_back(stack(5, 20, 100));
	bag.push_back(stack(6, 20, 100, Fyros));
	bag.push_back(stack(7, 25, 100));
	std::vector<SPick> picks;
	ASSERT_TRUE(chooseStacks(bag, Ask, 50, picks));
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
	bag.push_back(stack(0, 100, 50));
	bag.push_back(stack(1, 100, 60));
	std::vector<SPick> picks;
	ASSERT_TRUE(chooseStacks(bag, Ask, 50, picks));
	ASSERT_EQ(picks.size(), 1u);
	EXPECT_EQ(picks[0].Quantity, 50u);
	ASSERT_TRUE(chooseStacks(bag, Ask, 150, picks));
	ASSERT_EQ(picks.size(), 2u);
	EXPECT_EQ(picks[0].Quantity, 100u);
	EXPECT_EQ(picks[1].Quantity, 50u);
}

TEST(SpireHandIn, TooFew)
{
	std::vector<SStack> bag;
	bag.push_back(stack(0, 30, 100));
	bag.push_back(stack(1, 19, 100, Fyros));
	std::vector<SPick> picks;
	EXPECT_FALSE(chooseStacks(bag, Ask, 50, picks));
	EXPECT_TRUE(picks.empty());
	EXPECT_EQ(unitsOf(bag, Ask), 49u);
	EXPECT_EQ(batchesIn(bag, Ask, 50), 0u);
}

TEST(SpireHandIn, QualityTooLow)
{
	std::vector<SStack> bag;
	bag.push_back(stack(0, 50, 49));
	bag.push_back(stack(1, 49, 50));
	std::vector<SPick> picks;
	EXPECT_FALSE(chooseStacks(bag, Ask, 50, picks));
	EXPECT_EQ(unitsOf(bag, Ask), 49u);
	bag.push_back(stack(2, 1, 50));
	ASSERT_TRUE(chooseStacks(bag, Ask, 50, picks));
	EXPECT_EQ(total(picks), 50u);
	for (size_t i = 0; i < picks.size(); ++i)
		EXPECT_NE(picks[i].Slot, 0u);
}

TEST(SpireHandIn, OtherMaterialsAreNotTaken)
{
	std::vector<SStack> bag;
	bag.push_back(stack(0, 500, 100, -1, 1, 1u << Blade));		// for another component
	bag.push_back(stack(1, 500, 100, -1, 1, 0));				// for none
	bag.push_back(stack(2, 500, 100, Matis));					// of another land
	bag.push_back(stack(3, 500, 250, Fyros, 4));				// supreme
	bag.push_back(stack(4, 10, 100));
	std::vector<SPick> picks;
	EXPECT_FALSE(chooseStacks(bag, Ask, 50, picks));
	EXPECT_EQ(unitsOf(bag, Ask), 10u);
	ASSERT_TRUE(chooseStacks(bag, Ask, 10, picks));
	ASSERT_EQ(picks.size(), 1u);
	EXPECT_EQ(picks[0].Slot, 4u);
}

TEST(SpireHandIn, BasicMaterialsAreNotTaken)
{
	// the merchants sell basic materials: they never count, whatever their quality, and are left in the bag
	std::vector<SStack> bag;
	bag.push_back(stack(0, 500, 100, Fyros, 0));
	bag.push_back(stack(1, 500, 250, -1, 0));
	std::vector<SPick> picks;
	EXPECT_EQ(unitsOf(bag, Ask), 0u);
	EXPECT_EQ(batchesIn(bag, Ask, 50), 0u);
	EXPECT_FALSE(chooseStacks(bag, Ask, 1, picks));
	// fine, choice and excellent do
	for (unsigned grade = 1; grade <= 3; ++grade)
		bag.push_back(stack(1 + grade, 50, 50, Fyros, grade));
	EXPECT_EQ(batchesIn(bag, Ask, 50), 3u);
	ASSERT_TRUE(chooseStacks(bag, Ask, 150, picks));
	for (size_t i = 0; i < picks.size(); ++i)
		EXPECT_GE(picks[i].Slot, 2u);
}

TEST(SpireHandIn, MixedMaterialsMakeABatch)
{
	// dug and hunted, common and of the land, for several components: all count for one batch
	std::vector<SStack> bag;
	bag.push_back(stack(0, 20, 100, -1, 1, 1u << Stuffing));
	bag.push_back(stack(1, 20, 60, Fyros, 1, 1u << Stuffing | 1u << Blade));
	bag.push_back(stack(2, 10, 250, Fyros, 3));
	EXPECT_EQ(batchesIn(bag, Ask, 50), 1u);
	EXPECT_EQ(unitsOf(bag, SAsk(Stuffing, Matis, 50)), 20u);
	EXPECT_EQ(unitsOf(bag, SAsk(Lining, Fyros, 50)), 10u);
	EXPECT_EQ(unitsOf(bag, SAsk(Blade, Fyros, 50)), 20u);
	EXPECT_EQ(unitsOf(bag, SAsk(-1, Fyros, 50)), 0u);
	EXPECT_EQ(unitsOf(bag, SAsk(Stuffing, -1, 50)), 0u);
	EXPECT_EQ(unitsOf(bag, SAsk()), 0u);
}

TEST(SpireHandIn, LowestGradeFirst)
{
	// a good material goes last, even when its quality is lower
	std::vector<SStack> bag;
	bag.push_back(stack(0, 50, 60, Fyros, 3));
	bag.push_back(stack(1, 50, 250, Fyros, 1));
	bag.push_back(stack(2, 50, 100, Fyros, 2));
	std::vector<SPick> picks;
	ASSERT_TRUE(chooseStacks(bag, Ask, 150, picks));
	ASSERT_EQ(picks.size(), 3u);
	EXPECT_EQ(picks[0].Slot, 1u);
	EXPECT_EQ(picks[1].Slot, 2u);
	EXPECT_EQ(picks[2].Slot, 0u);
}

TEST(SpireHandIn, NothingAsked)
{
	std::vector<SStack> bag;
	bag.push_back(stack(0, 50, 100));
	std::vector<SPick> picks;
	EXPECT_FALSE(chooseStacks(bag, Ask, 0, picks));
	EXPECT_TRUE(picks.empty());
	EXPECT_FALSE(chooseStacks(std::vector<SStack>(), Ask, 1, picks));
}

TEST(SpireHandIn, EmptyStacksAreSkipped)
{
	std::vector<SStack> bag;
	bag.push_back(stack(0, 0, 50));
	bag.push_back(stack(1, 50, 90));
	std::vector<SPick> picks;
	ASSERT_TRUE(chooseStacks(bag, Ask, 50, picks));
	ASSERT_EQ(picks.size(), 1u);
	EXPECT_EQ(picks[0].Slot, 1u);
}

TEST(SpireHandIn, OneEntryPerSlot)
{
	// a slot listed twice is counted once, and taken once
	std::vector<SStack> bag;
	bag.push_back(stack(2, 30, 100));
	bag.push_back(stack(2, 30, 100));
	bag.push_back(stack(4, 30, 100));
	std::vector<SPick> picks;
	EXPECT_EQ(unitsOf(bag, Ask), 60u);
	EXPECT_FALSE(chooseStacks(bag, Ask, 61, picks));
	ASSERT_TRUE(chooseStacks(bag, Ask, 60, picks));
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
		bag.push_back(stack(i, 7 + i, 50 + (i * 37) % 100, i % 2 ? -1 : Fyros));
	for (unsigned units = 1; units <= 200; units += 13)
	{
		std::vector<SPick> picks;
		if (!chooseStacks(bag, Ask, units, picks))
		{
			EXPECT_LT(unitsOf(bag, Ask), (uint64_t)units);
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
	bag.push_back(stack(0, 120, 80));
	bag.push_back(stack(1, 40, 80, Fyros));
	EXPECT_EQ(batchesIn(bag, Ask, 50), 3u);
	EXPECT_EQ(batchesIn(bag, SAsk(Stuffing, Fyros, 90), 50), 0u);
	EXPECT_EQ(batchesIn(bag, Ask, 0), 0u);
	EXPECT_EQ(batchesIn(bag, SAsk(Blade, Fyros, 50), 50), 0u);
}

} // namespace
