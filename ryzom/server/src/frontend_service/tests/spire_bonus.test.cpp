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

// Classic+ faction spires: the bonuses of the owner of the spires.

#include <gtest/gtest.h>

#include <string>

#include "../../entities_game_service/spire_bonus.h"

namespace /* anonymous */ {

const unsigned T0 = 1000000;

int idx(const char *name)
{
	const int i = CSpireStore::find(name);
	EXPECT_NE(i, (int)CSpireStore::NotFound) << name;
	return i;
}

void give(CSpireStore &store, const char *name, unsigned side)
{
	ASSERT_TRUE(store.setOwner(idx(name), side, T0));
}

// the characteristic of the character: 100 for every stat
int base100(const std::string &) { return 100; }

CSpireBonus::TBonuses wanted(const CSpireStore &store, unsigned side, int percent, CSpireBonus::TBaseValue base = base100)
{
	return CSpireBonus::wanted(store, side, percent, base);
}

//-----------------------------------------------------------------------------
// who gets what

TEST(SpireBonus, NothingWithoutSpires)
{
	const CSpireStore store;
	EXPECT_TRUE(wanted(store, SpireSideKami, 2).empty());
}

TEST(SpireBonus, OwnerGetsTheBonusOfItsSpire)
{
	CSpireStore store;
	give(store, "spire_imperialdunes", SpireSideKami);
	const CSpireBonus::TBonuses w = wanted(store, SpireSideKami, 2);
	ASSERT_EQ(w.size(), 1u);
	EXPECT_EQ(w.at("TotemCombatMROff"), 2);
}

TEST(SpireBonus, NothingForTheOtherSide)
{
	CSpireStore store;
	give(store, "spire_imperialdunes", SpireSideKami);
	EXPECT_TRUE(wanted(store, SpireSideKaravan, 2).empty());
}

TEST(SpireBonus, NothingForNeutralOrNoSide)
{
	CSpireStore store;
	give(store, "spire_imperialdunes", SpireSideKami);
	give(store, "spire_majesticgarden", SpireSideKaravan);
	EXPECT_TRUE(wanted(store, SpireSideNone, 2).empty());
	EXPECT_TRUE(wanted(store, 7, 2).empty());
}

TEST(SpireBonus, NothingFromASpireThatIsNotOnline)
{
	CSpireStore store;
	give(store, "spire_imperialdunes", SpireSideKami);
	store.setOwner(idx("spire_imperialdunes"), SpireSideNone, T0);	// offline again
	EXPECT_TRUE(wanted(store, SpireSideKami, 2).empty());
	// a spire with some batches that has not reached its goal is not online
	std::string why;
	store.add(idx("spire_majesticgarden"), SpireSideKami, 5, T0, SSpireSettings(), &why);
	EXPECT_FALSE(store.isOnline(idx("spire_majesticgarden")));
	EXPECT_TRUE(wanted(store, SpireSideKami, 2).empty());
}

TEST(SpireBonus, NothingForAPercentOfZeroOrLess)
{
	CSpireStore store;
	give(store, "spire_imperialdunes", SpireSideKami);
	give(store, "spire_sawdustmines", SpireSideKami);
	EXPECT_TRUE(wanted(store, SpireSideKami, 0).empty());
	EXPECT_TRUE(wanted(store, SpireSideKami, -3).empty());
	EXPECT_FALSE(wanted(store, SpireSideKami, 1).empty());
}

TEST(SpireBonus, PercentIsKeptSane)
{
	EXPECT_EQ(CSpireBonus::sanePercent(-1), 0);
	EXPECT_EQ(CSpireBonus::sanePercent(0), 0);
	EXPECT_EQ(CSpireBonus::sanePercent(5), 5);
	EXPECT_EQ(CSpireBonus::sanePercent(1000), (int)CSpireBonus::MaxPercent);
	CSpireStore store;
	give(store, "spire_imperialdunes", SpireSideKami);
	EXPECT_EQ(wanted(store, SpireSideKami, 1000).at("TotemCombatMROff"), (int)CSpireBonus::MaxPercent);
}

TEST(SpireBonus, EachSideHasItsOwnSpires)
{
	CSpireStore store;
	give(store, "spire_imperialdunes", SpireSideKami);
	give(store, "spire_majesticgarden", SpireSideKaravan);
	const CSpireBonus::TBonuses k = wanted(store, SpireSideKami, 2);
	const CSpireBonus::TBonuses v = wanted(store, SpireSideKaravan, 2);
	ASSERT_EQ(k.size(), 1u);
	ASSERT_EQ(v.size(), 1u);
	EXPECT_EQ(k.begin()->first, "TotemCombatMROff");
	EXPECT_EQ(v.begin()->first, "TotemCraftSuc");
}

//-----------------------------------------------------------------------------
// the same bonus from two spires

TEST(SpireBonus, TwoSpiresWithTheSameBonusAddUp)
{
	CSpireStore store;
	give(store, "spire_majesticgarden", SpireSideKami);
	give(store, "spire_maidengrove", SpireSideKami);
	give(store, "spire_the_trench_of_trials", SpireSideKami);
	const CSpireBonus::TBonuses w = wanted(store, SpireSideKami, 2);
	ASSERT_EQ(w.size(), 1u);
	EXPECT_EQ(w.at("TotemCraftSuc"), 6);
}

TEST(SpireBonus, OnlyTheSpiresOfTheSideAddUp)
{
	CSpireStore store;
	give(store, "spire_majesticgarden", SpireSideKami);
	give(store, "spire_maidengrove", SpireSideKaravan);
	EXPECT_EQ(wanted(store, SpireSideKami, 2).at("TotemCraftSuc"), 2);
	EXPECT_EQ(wanted(store, SpireSideKaravan, 2).at("TotemCraftSuc"), 2);
}

//-----------------------------------------------------------------------------
// the stats: a percent of the character's own value

TEST(SpireBonus, StatBonusIsAPercentOfTheOwnValue)
{
	CSpireStore store;
	give(store, "spire_sawdustmines", SpireSideKami);	// TotemStatsHP
	EXPECT_EQ(wanted(store, SpireSideKami, 2, [](const std::string &) { return 100; }).at("TotemStatsHP"), 2);
	EXPECT_EQ(wanted(store, SpireSideKami, 2, [](const std::string &) { return 250; }).at("TotemStatsHP"), 5);
	EXPECT_EQ(wanted(store, SpireSideKami, 10, [](const std::string &) { return 250; }).at("TotemStatsHP"), 25);
}

TEST(SpireBonus, StatBonusIsRoundedToTheNearest)
{
	CSpireStore store;
	give(store, "spire_sawdustmines", SpireSideKami);
	// 2 percent of 124 is 2.48, of 125 is 2.5, of 126 is 2.52
	EXPECT_EQ(wanted(store, SpireSideKami, 2, [](const std::string &) { return 124; }).at("TotemStatsHP"), 2);
	EXPECT_EQ(wanted(store, SpireSideKami, 2, [](const std::string &) { return 125; }).at("TotemStatsHP"), 3);
	EXPECT_EQ(wanted(store, SpireSideKami, 2, [](const std::string &) { return 126; }).at("TotemStatsHP"), 3);
}

TEST(SpireBonus, StatBonusIsAtLeastOne)
{
	CSpireStore store;
	give(store, "spire_sawdustmines", SpireSideKami);
	EXPECT_EQ(wanted(store, SpireSideKami, 2, [](const std::string &) { return 10; }).at("TotemStatsHP"), 1);
	EXPECT_EQ(wanted(store, SpireSideKami, 2, [](const std::string &) { return 0; }).at("TotemStatsHP"), 1);
	EXPECT_EQ(wanted(store, SpireSideKami, 2, [](const std::string &) { return -5; }).at("TotemStatsHP"), 1);
	EXPECT_EQ(wanted(store, SpireSideKami, 2, CSpireBonus::TBaseValue()).at("TotemStatsHP"), 1);
}

TEST(SpireBonus, StatBonusAsksForTheStatOfItsName)
{
	CSpireStore store;
	give(store, "spire_sawdustmines", SpireSideKami);		// TotemStatsHP
	give(store, "spire_thescorchedcorridor", SpireSideKami);	// TotemRegenHP
	const CSpireBonus::TBonuses w = wanted(store, SpireSideKami, 10, [](const std::string &bonus) { return bonus == "TotemStatsHP" ? 200 : bonus == "TotemRegenHP" ? 50 : 1; });
	EXPECT_EQ(w.at("TotemStatsHP"), 20);
	EXPECT_EQ(w.at("TotemRegenHP"), 5);
}

TEST(SpireBonus, TwoStatSpiresAddBeforeTheRounding)
{
	CSpireStore store;
	give(store, "spire_sawdustmines", SpireSideKami);	// TotemStatsHP
	give(store, "spire_windsofmuse", SpireSideKami);	// TotemStatsHP
	// 2 percent of 125 is 2.5 for one spire: 5 for two (not 3 + 3)
	EXPECT_EQ(wanted(store, SpireSideKami, 2, [](const std::string &) { return 125; }).at("TotemStatsHP"), 5);
	// 2 percent of 30 is 0.6, so 1 for one spire; 1.2 for two, so 1 (not 2)
	EXPECT_EQ(wanted(store, SpireSideKami, 2, [](const std::string &) { return 30; }).at("TotemStatsHP"), 1);
}

TEST(SpireBonus, OtherBonusesDoNotAskForTheStat)
{
	CSpireStore store;
	give(store, "spire_imperialdunes", SpireSideKami);	// TotemCombatMROff
	give(store, "spire_libertylake", SpireSideKami);	// TotemMiscMov
	bool asked = false;
	const CSpireBonus::TBonuses w = wanted(store, SpireSideKami, 2, [&asked](const std::string &) { asked = true; return 1000; });
	EXPECT_FALSE(asked);
	EXPECT_EQ(w.at("TotemCombatMROff"), 2);
	EXPECT_EQ(w.at("TotemMiscMov"), 2);
}

TEST(SpireBonus, TheEightStatFamilies)
{
	const char *stats[] = { "TotemStatsHP", "TotemStatsSap", "TotemStatsSta", "TotemStatsFoc", "TotemRegenHP", "TotemRegenSap", "TotemRegenSta", "TotemRegenFoc" };
	for (unsigned i = 0; i < 8; ++i)
		EXPECT_TRUE(CSpireBonus::isStat(stats[i])) << stats[i];
	EXPECT_FALSE(CSpireBonus::isStat("TotemMiscMov"));
	EXPECT_FALSE(CSpireBonus::isStat("TotemCraftSuc"));
	EXPECT_FALSE(CSpireBonus::isStat(""));
}

TEST(SpireBonus, EveryBonusOfTheTableIsATotemFamily)
{
	// every spire gives one of the totem families; two spires for each of the eight stat ones
	unsigned stat = 0;
	for (int i = 0; i < (int)CSpireStore::NbSpires; ++i)
	{
		const std::string b = CSpireStore::def(i).Bonus;
		ASSERT_EQ(b.compare(0, 5, "Totem"), 0) << b;
		stat += CSpireBonus::isStat(b) ? 1 : 0;
	}
	EXPECT_EQ(stat, 16u);
}

//-----------------------------------------------------------------------------
// the difference

TEST(SpireBonus, NothingToDoWhenEqual)
{
	CSpireBonus::TBonuses w, a, rem, add;
	w["TotemCraftSuc"] = 2;
	w["TotemStatsHP"] = 5;
	a = w;
	CSpireBonus::changes(w, a, rem, add);
	EXPECT_TRUE(rem.empty());
	EXPECT_TRUE(add.empty());
	CSpireBonus::changes(CSpireBonus::TBonuses(), CSpireBonus::TBonuses(), rem, add);
	EXPECT_TRUE(rem.empty());
	EXPECT_TRUE(add.empty());
}

TEST(SpireBonus, NewBonusIsAdded)
{
	CSpireBonus::TBonuses w, a, rem, add;
	w["TotemCraftSuc"] = 2;
	CSpireBonus::changes(w, a, rem, add);
	EXPECT_TRUE(rem.empty());
	ASSERT_EQ(add.size(), 1u);
	EXPECT_EQ(add["TotemCraftSuc"], 2);
}

TEST(SpireBonus, LostSpireIsRemoved)
{
	CSpireBonus::TBonuses w, a, rem, add;
	a["TotemCraftSuc"] = 2;
	a["TotemMiscMov"] = 2;
	w["TotemMiscMov"] = 2;
	CSpireBonus::changes(w, a, rem, add);
	EXPECT_TRUE(add.empty());
	ASSERT_EQ(rem.size(), 1u);
	EXPECT_EQ(rem["TotemCraftSuc"], 2);
}

TEST(SpireBonus, ChangedValueIsRemovedAndAddedAgain)
{
	CSpireBonus::TBonuses w, a, rem, add;
	a["TotemStatsHP"] = 5;
	w["TotemStatsHP"] = 6;
	CSpireBonus::changes(w, a, rem, add);
	ASSERT_EQ(rem.size(), 1u);
	ASSERT_EQ(add.size(), 1u);
	EXPECT_EQ(rem["TotemStatsHP"], 5);
	EXPECT_EQ(add["TotemStatsHP"], 6);
}

TEST(SpireBonus, EverythingGoesWhenAMemberLeavesItsSide)
{
	CSpireStore store;
	give(store, "spire_imperialdunes", SpireSideKami);
	give(store, "spire_sawdustmines", SpireSideKami);
	const CSpireBonus::TBonuses has = wanted(store, SpireSideKami, 2);
	ASSERT_EQ(has.size(), 2u);
	CSpireBonus::TBonuses rem, add;
	CSpireBonus::changes(wanted(store, SpireSideNone, 2), has, rem, add);
	EXPECT_EQ(rem, has);
	EXPECT_TRUE(add.empty());
}

TEST(SpireBonus, ChangeOfOwnerMovesTheBonus)
{
	CSpireStore store;
	give(store, "spire_imperialdunes", SpireSideKami);
	const CSpireBonus::TBonuses kami = wanted(store, SpireSideKami, 2);
	give(store, "spire_imperialdunes", SpireSideKaravan);
	CSpireBonus::TBonuses rem, add;
	CSpireBonus::changes(wanted(store, SpireSideKami, 2), kami, rem, add);
	EXPECT_EQ(rem, kami);
	EXPECT_TRUE(add.empty());
	CSpireBonus::changes(wanted(store, SpireSideKaravan, 2), CSpireBonus::TBonuses(), rem, add);
	EXPECT_TRUE(rem.empty());
	EXPECT_EQ(add.at("TotemCombatMROff"), 2);
}

TEST(SpireBonus, TrainingAStatChangesItsValue)
{
	CSpireStore store;
	give(store, "spire_sawdustmines", SpireSideKami);
	const CSpireBonus::TBonuses before = wanted(store, SpireSideKami, 2, [](const std::string &) { return 100; });
	const CSpireBonus::TBonuses after = wanted(store, SpireSideKami, 2, [](const std::string &) { return 150; });
	CSpireBonus::TBonuses rem, add;
	CSpireBonus::changes(after, before, rem, add);
	EXPECT_EQ(rem.at("TotemStatsHP"), 2);
	EXPECT_EQ(add.at("TotemStatsHP"), 3);
}

//-----------------------------------------------------------------------------
// the signature

TEST(SpireBonus, SignatureChangesWithOwnerOnlineStateAndPercent)
{
	CSpireStore store;
	const std::string s0 = CSpireBonus::signature(store, 2);
	EXPECT_EQ(s0, CSpireBonus::signature(store, 2));
	EXPECT_NE(s0, CSpireBonus::signature(store, 3));
	EXPECT_EQ(CSpireBonus::signature(store, 0), CSpireBonus::signature(store, -4));
	give(store, "spire_imperialdunes", SpireSideKami);
	const std::string s1 = CSpireBonus::signature(store, 2);
	EXPECT_NE(s0, s1);
	give(store, "spire_imperialdunes", SpireSideKaravan);
	const std::string s2 = CSpireBonus::signature(store, 2);
	EXPECT_NE(s1, s2);
	store.setOwner(idx("spire_imperialdunes"), SpireSideNone, T0);
	EXPECT_EQ(s0, CSpireBonus::signature(store, 2));
}

} // namespace
