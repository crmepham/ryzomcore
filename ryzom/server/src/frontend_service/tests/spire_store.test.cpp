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

// Classic+ faction spires: the table and the rules of the spire store.

#include <gtest/gtest.h>

#include <map>
#include <set>
#include <string>
#include <vector>

#include "../../entities_game_service/spire_store.h"

namespace /* anonymous */ {

const unsigned Day = (unsigned)CSpireStore::SecondsPerDay;
const unsigned T0 = 100 * Day + 5;

int idx(const char *name)
{
	const int i = CSpireStore::find(name);
	EXPECT_NE(i, (int)CSpireStore::NotFound) << name;
	return i;
}

// a spire of phase 1 that is not a capital, linked to a capital one: imperialdunes -> outlawcanyon
const int Capital = 0;	// spire_imperialdunes

//-----------------------------------------------------------------------------
// the table

TEST(SpireStore, TableCounts)
{
	ASSERT_EQ((int)CSpireStore::NbSpires, 39);
	unsigned phase[4] = { 0, 0, 0, 0 };
	unsigned capitals = 0;
	std::set<std::string> names;
	std::map<std::string, unsigned> lands;
	for (int i = 0; i < (int)CSpireStore::NbSpires; ++i)
	{
		const SSpireDef &d = CSpireStore::def(i);
		ASSERT_TRUE(d.Phase >= 1 && d.Phase <= 3) << d.Name;
		++phase[d.Phase];
		capitals += d.Capital ? 1 : 0;
		names.insert(d.Name);
		++lands[d.Land];
		EXPECT_EQ(std::string(d.Name).compare(0, 6, "spire_"), 0);
	}
	EXPECT_EQ(names.size(), 39u);
	EXPECT_EQ(phase[1], 12u);
	EXPECT_EQ(phase[2], 17u);
	EXPECT_EQ(phase[3], 10u);
	EXPECT_EQ(capitals, 4u);
	EXPECT_EQ(lands["roots"], 10u);
	EXPECT_EQ(lands.size(), 5u);
}

TEST(SpireStore, LinksExistAndAreTwoWay)
{
	for (int i = 0; i < (int)CSpireStore::NbSpires; ++i)
	{
		const SSpireDef &d = CSpireStore::def(i);
		unsigned n = 0;
		for (unsigned k = 0; k < (unsigned)SSpireDef::MaxLinks && d.Links[k]; ++k, ++n)
		{
			const int l = CSpireStore::find(d.Links[k]);
			ASSERT_NE(l, (int)CSpireStore::NotFound) << d.Name << " -> " << d.Links[k];
			EXPECT_NE(l, i) << d.Name << " links to itself";
			bool back = false;
			for (unsigned j = 0; j < (unsigned)SSpireDef::MaxLinks && CSpireStore::def(l).Links[j]; ++j)
				back = back || std::string(CSpireStore::def(l).Links[j]) == d.Name;
			EXPECT_TRUE(back) << d.Name << " -> " << d.Links[k] << " is not two-way";
		}
		EXPECT_GT(n, 0u) << d.Name << " has no link";
		EXPECT_LE(n, (unsigned)SSpireDef::MaxLinks);
	}
}

TEST(SpireStore, EveryPhaseReachableFromTheCapitals)
{
	// with only the spires up to a phase, every spire of that phase can be reached from the capitals through links
	for (unsigned phase = 1; phase <= 3; ++phase)
	{
		std::set<int> seen;
		std::vector<int> todo;
		for (int i = 0; i < (int)CSpireStore::NbSpires; ++i)
			if (CSpireStore::def(i).Capital) { seen.insert(i); todo.push_back(i); }
		while (!todo.empty())
		{
			const int i = todo.back();
			todo.pop_back();
			for (unsigned k = 0; k < (unsigned)SSpireDef::MaxLinks && CSpireStore::def(i).Links[k]; ++k)
			{
				const int l = CSpireStore::find(CSpireStore::def(i).Links[k]);
				if (CSpireStore::def(l).Phase <= phase && seen.insert(l).second)
					todo.push_back(l);
			}
		}
		for (int i = 0; i < (int)CSpireStore::NbSpires; ++i)
		{
			if (CSpireStore::def(i).Phase <= phase)
				EXPECT_TRUE(seen.count(i)) << CSpireStore::def(i).Name << " cannot be reached with phase " << phase;
		}
	}
}

TEST(SpireStore, Bonuses)
{
	// the totem families of common/src/game_share/effect_families.h
	const char *families[] = { "TotemStatsHP", "TotemStatsSap", "TotemStatsSta", "TotemStatsFoc", "TotemRegenHP", "TotemRegenSap", "TotemRegenSta", "TotemRegenFoc",
		"TotemHarvestAgg", "TotemHarvestQty", "TotemHarvestZRs", "TotemCraftSuc", "TotemCombatRes", "TotemCombatPar", "TotemCombatCri", "TotemCombatMagOff",
		"TotemCombatMagDef", "TotemCombatMROff", "TotemCombatMRSpd", "TotemCombatDS", "TotemCombatArm", "TotemCombatPoZ", "TotemMiscMov" };
	const std::set<std::string> known(families, families + sizeof(families) / sizeof(families[0]));
	std::set<std::string> phase1;
	for (int i = 0; i < (int)CSpireStore::NbSpires; ++i)
	{
		EXPECT_TRUE(known.count(CSpireStore::def(i).Bonus)) << CSpireStore::def(i).Name << ": " << CSpireStore::def(i).Bonus;
		if (CSpireStore::def(i).Phase == 1)
			phase1.insert(CSpireStore::def(i).Bonus);
	}
	EXPECT_EQ(phase1.size(), 12u);
}

TEST(SpireStore, FindNames)
{
	EXPECT_EQ(CSpireStore::find("imperialdunes"), CSpireStore::find("spire_imperialdunes"));
	EXPECT_EQ(CSpireStore::find("SPIRE_ImperialDunes"), Capital);
	EXPECT_EQ(CSpireStore::find("the_trench_of_trials"), CSpireStore::find("spire_the_trench_of_trials"));
	EXPECT_EQ(CSpireStore::find(""), (int)CSpireStore::NotFound);
	EXPECT_EQ(CSpireStore::find("spire_"), (int)CSpireStore::NotFound);
	EXPECT_EQ(CSpireStore::find("nowhere"), (int)CSpireStore::NotFound);
}

//-----------------------------------------------------------------------------
// opening

TEST(SpireStore, OpeningRulesAndPhaseGate)
{
	CSpireStore s;
	SSpireSettings set;	// open phase 1
	const int outlaw = idx("outlawcanyon");		// phase 1, linked to imperialdunes
	const int dunesOfExil = idx("dunesofexil");	// phase 2
	const int oflovak = idx("oflovaksoasis");	// phase 2, linked to imperialdunes
	EXPECT_TRUE(s.isOpen(Capital, set));
	EXPECT_FALSE(s.isOpen(outlaw, set));		// no linked spire online yet
	EXPECT_FALSE(s.isOpen(oflovak, set));		// phase 2
	EXPECT_FALSE(s.isOpen(-1, set));
	EXPECT_FALSE(s.isOpen(1000, set));
	ASSERT_EQ(s.add(Capital, SpireSideKami, 150, T0, set), SpireCameOnline);
	EXPECT_TRUE(s.isOpen(outlaw, set));
	EXPECT_FALSE(s.isOpen(oflovak, set));		// the phase is not open
	set.OpenPhase = 2;
	EXPECT_TRUE(s.isOpen(oflovak, set));
	EXPECT_FALSE(s.isOpen(dunesOfExil, set));	// its links (frahartowers...) are not online
	set.OpenPhase = 0;
	EXPECT_FALSE(s.isOpen(outlaw, set));
	EXPECT_FALSE(s.isOpen(idx("majesticgarden"), set));
	// a capital of phase 1 is a spire of phase 1: with open phase 0 nothing opens
	std::string why;
	EXPECT_EQ(s.add(outlaw, SpireSideKami, 1, T0, set, &why), SpireRefused);
	EXPECT_FALSE(why.empty());
}

TEST(SpireStore, OnlineSpireKeepsAcceptingWhenPhaseLowered)
{
	CSpireStore s;
	SSpireSettings set;
	set.OpenPhase = 2;
	const int oflovak = idx("oflovaksoasis");
	s.add(Capital, SpireSideKami, 150, T0, set);
	ASSERT_EQ(s.add(oflovak, SpireSideKaravan, 200, T0, set), SpireCameOnline);
	set.OpenPhase = 1;
	EXPECT_FALSE(s.isOpen(oflovak, set));
	EXPECT_EQ(s.add(oflovak, SpireSideKami, 5, T0, set), SpireAdded);
	EXPECT_EQ(s.kami(oflovak), 5u);
}

TEST(SpireStore, BuildingSpireStopsAcceptingWhenItsLinkIsLost)
{
	CSpireStore s;
	SSpireSettings set;
	const int outlaw = idx("outlawcanyon");
	s.add(Capital, SpireSideKami, 150, T0, set);
	ASSERT_EQ(s.add(outlaw, SpireSideKami, 10, T0, set), SpireAdded);
	s.setOwner(Capital, SpireSideNone, T0);
	std::string why;
	EXPECT_EQ(s.add(outlaw, SpireSideKami, 10, T0, set, &why), SpireRefused);
	EXPECT_EQ(s.kami(outlaw), 10u);
}

//-----------------------------------------------------------------------------
// coming online and owners

TEST(SpireStore, ComingOnline)
{
	CSpireStore s;
	SSpireSettings set;
	EXPECT_EQ(s.add(Capital, SpireSideKami, 100, T0, set), SpireAdded);
	EXPECT_FALSE(s.isOnline(Capital));
	EXPECT_EQ(s.owner(Capital), (unsigned)SpireSideNone);
	EXPECT_EQ(s.add(Capital, SpireSideKaravan, 49, T0, set), SpireAdded);	// 149
	EXPECT_FALSE(s.isOnline(Capital));
	EXPECT_EQ(s.add(Capital, SpireSideKaravan, 1, T0 + 7, set), SpireCameOnline);
	EXPECT_TRUE(s.isOnline(Capital));
	EXPECT_EQ(s.state(Capital).OnlineDate, T0 + 7);
	EXPECT_EQ(s.state(Capital).OwnerDate, T0 + 7);
	EXPECT_EQ(s.owner(Capital), (unsigned)SpireSideKami);	// 100 against 50
	EXPECT_EQ(s.online().size(), 1u);
	EXPECT_EQ(s.countOwned(SpireSideKami), 1u);
	EXPECT_EQ(s.countOwned(SpireSideKaravan), 0u);
}

TEST(SpireStore, LinkedGoalIsDifferent)
{
	CSpireStore s;
	SSpireSettings set;
	const int outlaw = idx("outlawcanyon");
	s.add(Capital, SpireSideKami, 150, T0, set);
	EXPECT_EQ(s.add(outlaw, SpireSideKaravan, 199, T0, set), SpireAdded);
	EXPECT_EQ(s.add(outlaw, SpireSideKaravan, 1, T0, set), SpireCameOnline);
	EXPECT_EQ(CSpireStore::goal(Capital, set), 150u);
	EXPECT_EQ(CSpireStore::goal(outlaw, set), 200u);
}

TEST(SpireStore, TieAtCompletionGoesToTheCompletingSide)
{
	for (unsigned side = SpireSideKami; side <= SpireSideKaravan; ++side)
	{
		CSpireStore s;
		SSpireSettings set;
		set.GoalCapital = 100;
		const unsigned other = side == SpireSideKami ? SpireSideKaravan : SpireSideKami;
		s.add(Capital, other, 50, T0, set);
		EXPECT_EQ(s.add(Capital, side, 50, T0, set), SpireCameOnline);
		EXPECT_EQ(s.owner(Capital), side);
	}
}

TEST(SpireStore, OwnerChangesOnlyWhenStrictlyHigher)
{
	CSpireStore s;
	SSpireSettings set;
	s.add(Capital, SpireSideKami, 100, T0, set);
	s.add(Capital, SpireSideKaravan, 50, T0, set);	// online, Kami owns it
	EXPECT_EQ(s.add(Capital, SpireSideKaravan, 49, T0 + 1, set), SpireAdded);	// 99 against 100
	EXPECT_EQ(s.add(Capital, SpireSideKaravan, 1, T0 + 2, set), SpireAdded);	// tie: Kami keeps it
	EXPECT_EQ(s.owner(Capital), (unsigned)SpireSideKami);
	EXPECT_EQ(s.add(Capital, SpireSideKaravan, 1, T0 + 3, set), SpireOwnerChanged);
	EXPECT_EQ(s.owner(Capital), (unsigned)SpireSideKaravan);
	EXPECT_EQ(s.state(Capital).OwnerDate, T0 + 3);
	EXPECT_EQ(s.state(Capital).OnlineDate, T0);
	// the owner adding more changes nothing; the other side tying keeps the owner
	EXPECT_EQ(s.add(Capital, SpireSideKaravan, 10, T0 + 4, set), SpireAdded);
	EXPECT_EQ(s.add(Capital, SpireSideKami, 11, T0 + 5, set), SpireAdded);	// 111 against 111
	EXPECT_EQ(s.owner(Capital), (unsigned)SpireSideKaravan);
	EXPECT_EQ(s.state(Capital).OwnerDate, T0 + 3);
}

TEST(SpireStore, InvalidInput)
{
	CSpireStore s;
	SSpireSettings set;
	std::string why;
	EXPECT_EQ(s.add(-1, SpireSideKami, 1, T0, set, &why), SpireRefused);
	EXPECT_EQ(why, "unknown spire");
	EXPECT_EQ(s.add(39, SpireSideKami, 1, T0, set), SpireRefused);
	EXPECT_EQ(s.add(Capital, SpireSideNone, 1, T0, set, &why), SpireRefused);
	EXPECT_EQ(s.add(Capital, 3, 1, T0, set), SpireRefused);
	EXPECT_EQ(s.add(Capital, SpireSideKami, 0, T0, set, &why), SpireRefused);
	EXPECT_EQ(s.add(idx("outlawcanyon"), SpireSideKami, 1, T0, set, &why), SpireRefused);	// not open
	EXPECT_FALSE(s.dirty());
	EXPECT_EQ(s.kami(Capital), 0u);
	EXPECT_FALSE(s.setOwner(-1, SpireSideKami, T0));
	EXPECT_FALSE(s.setOwner(Capital, 7, T0));
	EXPECT_FALSE(s.reset(100));
	EXPECT_EQ(CSpireStore::sideFromName("Kami"), (unsigned)SpireSideKami);
	EXPECT_EQ(CSpireStore::sideFromName("KARAVAN"), (unsigned)SpireSideKaravan);
	EXPECT_EQ(CSpireStore::sideFromName("both"), (unsigned)SpireSideNone);
}

TEST(SpireStore, OverflowSaturates)
{
	CSpireStore s;
	SSpireSettings set;
	set.GoalCapital = 2000000000;
	s.add(Capital, SpireSideKami, 4000000000u, T0, set);
	EXPECT_EQ(s.add(Capital, SpireSideKami, 4000000000u, T0, set), SpireAdded);
	EXPECT_EQ(s.kami(Capital), 0xffffffffu);
	EXPECT_TRUE(s.isOnline(Capital));
	EXPECT_EQ(s.add(Capital, SpireSideKami, 1, T0, set), SpireAdded);
	EXPECT_EQ(s.kami(Capital), 0xffffffffu);
	// both totals at the maximum: the sum does not wrap, and Karavan reaches it, never passing
	EXPECT_EQ(s.add(Capital, SpireSideKaravan, 0xffffffffu, T0, set), SpireAdded);
	EXPECT_EQ(s.owner(Capital), (unsigned)SpireSideKami);
	// the sum of two big totals must count as reaching the goal
	CSpireStore t;
	set.GoalCapital = 2147483647;
	t.add(Capital, SpireSideKami, 2147483647u, T0, set);
	EXPECT_TRUE(t.isOnline(Capital));
}

//-----------------------------------------------------------------------------
// settings

TEST(SpireStore, BadGoalsNeverPutEverySpireOnline)
{
	CSpireStore s;
	SSpireSettings set;
	set.GoalCapital = 0;
	set.GoalLinked = -5;
	EXPECT_EQ(CSpireStore::goal(Capital, set), 150u);
	EXPECT_EQ(CSpireStore::goal(idx("outlawcanyon"), set), 200u);
	EXPECT_TRUE(s.update(T0, set).empty());
	EXPECT_EQ(s.online().size(), 0u);
	EXPECT_EQ(s.add(Capital, SpireSideKami, 1, T0, set), SpireAdded);
	EXPECT_FALSE(s.isOnline(Capital));
	// nothing there at all never counts, whatever the goal
	set.GoalCapital = 1;
	EXPECT_TRUE(s.update(T0, set).size() == 1);
	CSpireStore e;
	EXPECT_TRUE(e.update(T0, set).empty());
}

TEST(SpireStore, SaneSettings)
{
	SSpireSettings set;
	set.OpenPhase = 9;
	set.DrainPercent = 500;
	SSpireSettings a = CSpireStore::sane(set);
	EXPECT_EQ(a.OpenPhase, 3);
	EXPECT_EQ(a.DrainPercent, 100);
	set.OpenPhase = -2;
	set.DrainPercent = -1;
	a = CSpireStore::sane(set);
	EXPECT_EQ(a.OpenPhase, 1);
	EXPECT_EQ(a.DrainPercent, 0);
}

TEST(SpireStore, GoalRaisedKeepsOnlineSpire)
{
	CSpireStore s;
	SSpireSettings set;
	s.add(Capital, SpireSideKami, 150, T0, set);
	set.GoalCapital = 1000;
	EXPECT_TRUE(s.update(T0 + 5, set).empty());
	EXPECT_TRUE(s.isOnline(Capital));
	EXPECT_EQ(s.owner(Capital), (unsigned)SpireSideKami);
	EXPECT_EQ(s.add(Capital, SpireSideKaravan, 1, T0, set), SpireAdded);
	EXPECT_TRUE(s.isOnline(Capital));
}

TEST(SpireStore, GoalLoweredComesOnlineAtUpdate)
{
	CSpireStore s;
	SSpireSettings set;
	s.add(Capital, SpireSideKaravan, 70, T0, set);
	s.add(Capital, SpireSideKami, 30, T0, set);
	EXPECT_FALSE(s.isOnline(Capital));
	set.GoalCapital = 100;
	const std::vector<int> came = s.update(T0 + 9, set);
	ASSERT_EQ(came.size(), 1u);
	EXPECT_EQ(came[0], Capital);
	EXPECT_EQ(s.state(Capital).OnlineDate, T0 + 9);
	EXPECT_EQ(s.owner(Capital), (unsigned)SpireSideKaravan);
	EXPECT_TRUE(s.update(T0 + 10, set).empty());	// only once
}

TEST(SpireStore, GoalLoweredOnAnAddAlsoComesOnline)
{
	CSpireStore s;
	SSpireSettings set;
	s.add(Capital, SpireSideKami, 100, T0, set);
	set.GoalCapital = 50;
	EXPECT_EQ(s.add(Capital, SpireSideKaravan, 1, T0, set), SpireCameOnline);
	EXPECT_EQ(s.owner(Capital), (unsigned)SpireSideKami);
}

TEST(SpireStore, GoalLoweredTieFavoursKami)
{
	CSpireStore s;
	SSpireSettings set;
	s.add(Capital, SpireSideKaravan, 50, T0, set);
	s.add(Capital, SpireSideKami, 50, T0, set);
	set.GoalCapital = 100;
	ASSERT_EQ(s.update(T0, set).size(), 1u);
	EXPECT_EQ(s.owner(Capital), (unsigned)SpireSideKami);
}

//-----------------------------------------------------------------------------
// drain

// an online capital with the given totals (Kami first), at open phase 1
CSpireStore online(unsigned kami, unsigned karavan, SSpireSettings set = SSpireSettings())
{
	CSpireStore s;
	set.GoalCapital = (int)std::max(1u, kami + karavan);
	s.add(Capital, SpireSideKami, kami, T0, set);
	s.add(Capital, SpireSideKaravan, karavan, T0, set);
	return s;
}

TEST(SpireStore, DrainOneDay)
{
	CSpireStore s = online(200, 100);
	SSpireSettings set;
	EXPECT_EQ(s.drain(T0, set), 0u);			// the first call notes the day
	EXPECT_EQ(s.kami(Capital), 200u);
	EXPECT_EQ(s.drain(T0 + 100, set), 0u);		// same day
	EXPECT_EQ(s.drain(T0 + Day, set), 1u);
	EXPECT_EQ(s.kami(Capital), 198u);
	EXPECT_EQ(s.karavan(Capital), 99u);
	EXPECT_EQ(s.drain(T0 + Day + 50, set), 0u);	// once per day
	EXPECT_EQ(s.kami(Capital), 198u);
	EXPECT_EQ(s.lastDrainDay(), T0 / Day + 1);
}

TEST(SpireStore, DrainSeveralDaysWithACap)
{
	CSpireStore s = online(1000, 0);
	SSpireSettings set;
	set.DrainPercent = 10;
	s.drain(T0, set);
	EXPECT_EQ(s.drain(T0 + 3 * Day, set), 3u);
	EXPECT_EQ(s.kami(Capital), 729u);	// 1000 -> 900 -> 810 -> 729
	EXPECT_EQ(s.drain(T0 + 1000 * Day, set), (unsigned)CSpireStore::MaxDrainDays);
	EXPECT_EQ(s.lastDrainDay(), (T0 + 1000 * Day) / Day);
	EXPECT_GT(s.kami(Capital), 0u);
	EXPECT_EQ(s.drain(T0 + 1000 * Day + 1, set), 0u);
}

TEST(SpireStore, DrainSmallTotalsDoNotStick)
{
	CSpireStore s = online(3, 1);
	SSpireSettings set;
	s.drain(T0, set);
	s.drain(T0 + Day, set);
	EXPECT_EQ(s.kami(Capital), 2u);
	EXPECT_EQ(s.karavan(Capital), 0u);
	s.drain(T0 + 2 * Day, set);
	s.drain(T0 + 3 * Day, set);
	s.drain(T0 + 4 * Day, set);
	EXPECT_EQ(s.kami(Capital), 0u);
	EXPECT_EQ(s.karavan(Capital), 0u);
	EXPECT_TRUE(s.isOnline(Capital));	// it stays online
	EXPECT_EQ(s.owner(Capital), (unsigned)SpireSideKami);
}

TEST(SpireStore, DrainNeverChangesTheOwner)
{
	SSpireSettings set;
	for (int pct = 1; pct <= 100; pct += 7)
	{
		set.DrainPercent = pct;
		for (unsigned k = 0; k <= 12; ++k)
		{
			for (unsigned c = 0; c <= 12; ++c)
			{
				if (k + c == 0)
					continue;
				CSpireStore s = online(k, c);
				const unsigned before = s.owner(Capital);
				s.drain(T0, set);
				for (unsigned d = 1; d <= 14; ++d)
				{
					s.drain(T0 + d * Day, set);
					ASSERT_EQ(s.owner(Capital), before) << pct << "% " << k << "/" << c << " day " << d;
					// the side that was ahead is never behind
					if (k > c)
					{
						ASSERT_GE(s.kami(Capital), s.karavan(Capital));
					}
					if (c > k)
					{
						ASSERT_GE(s.karavan(Capital), s.kami(Capital));
					}
				}
			}
		}
	}
}

TEST(SpireStore, DrainHundredPercentAndZero)
{
	CSpireStore s = online(40, 60);
	SSpireSettings set;
	set.DrainPercent = 0;
	s.drain(T0, set);
	s.drain(T0 + Day, set);
	EXPECT_EQ(s.kami(Capital), 40u);
	set.DrainPercent = 100;
	s.drain(T0 + 2 * Day, set);
	EXPECT_EQ(s.kami(Capital), 0u);
	EXPECT_EQ(s.karavan(Capital), 0u);
}

TEST(SpireStore, DrainNotWhileBuilding)
{
	CSpireStore s;
	SSpireSettings set;
	s.add(Capital, SpireSideKami, 100, T0, set);
	s.drain(T0, set);
	s.drain(T0 + 5 * Day, set);
	EXPECT_EQ(s.kami(Capital), 100u);
}

TEST(SpireStore, SkipDrainDoesNotDrain)
{
	CSpireStore s = online(200, 0);
	SSpireSettings set;
	s.drain(T0, set);
	s.skipDrain(T0 + 10 * Day);
	EXPECT_EQ(s.drain(T0 + 10 * Day + 5, set), 0u);
	EXPECT_EQ(s.kami(Capital), 200u);
	EXPECT_EQ(s.drain(T0 + 11 * Day, set), 1u);
	// a clock that goes back changes nothing
	EXPECT_EQ(s.drain(T0, set), 0u);
	EXPECT_EQ(s.lastDrainDay(), T0 / Day + 11);
}

//-----------------------------------------------------------------------------
// lands, admin

TEST(SpireStore, FullLand)
{
	CSpireStore s;
	EXPECT_FALSE(s.holdsFullLand(SpireSideKami, "fyros"));
	unsigned fyros = 0;
	for (int i = 0; i < (int)CSpireStore::NbSpires; ++i)
	{
		if (std::string(CSpireStore::def(i).Land) == "fyros")
		{
			++fyros;
			s.setOwner(i, SpireSideKami, T0);
		}
	}
	EXPECT_EQ(fyros, 8u);
	EXPECT_TRUE(s.holdsFullLand(SpireSideKami, "fyros"));
	EXPECT_FALSE(s.holdsFullLand(SpireSideKaravan, "fyros"));
	EXPECT_FALSE(s.holdsFullLand(SpireSideNone, "fyros"));
	EXPECT_FALSE(s.holdsFullLand(SpireSideKami, "matis"));
	EXPECT_FALSE(s.holdsFullLand(SpireSideKami, "nowhere"));
	s.setOwner(idx("sawdustmines"), SpireSideKaravan, T0);
	EXPECT_FALSE(s.holdsFullLand(SpireSideKami, "fyros"));
	// the roots
	CSpireStore r;
	for (int i = 0; i < (int)CSpireStore::NbSpires; ++i)
		if (std::string(CSpireStore::def(i).Land) == "roots")
			r.setOwner(i, SpireSideKaravan, T0);
	EXPECT_TRUE(r.holdsFullLand(SpireSideKaravan, "roots"));
	EXPECT_EQ(r.countOwned(SpireSideKaravan), 10u);
}

TEST(SpireStore, AdminSetOwnerAndReset)
{
	CSpireStore s;
	SSpireSettings set;
	s.add(Capital, SpireSideKami, 20, T0, set);
	EXPECT_TRUE(s.setOwner(Capital, SpireSideKaravan, T0 + 1));
	EXPECT_TRUE(s.isOnline(Capital));
	EXPECT_EQ(s.owner(Capital), (unsigned)SpireSideKaravan);
	EXPECT_TRUE(s.setOwner(Capital, SpireSideNone, T0 + 2));
	EXPECT_FALSE(s.isOnline(Capital));
	EXPECT_EQ(s.kami(Capital), 0u);
	EXPECT_EQ(s.owner(Capital), (unsigned)SpireSideNone);
	s.add(Capital, SpireSideKami, 20, T0, set);
	EXPECT_TRUE(s.reset(Capital));
	EXPECT_EQ(s.kami(Capital), 0u);
	s.add(Capital, SpireSideKami, 20, T0, set);
	s.resetAll();
	EXPECT_EQ(s.kami(Capital), 0u);
	EXPECT_TRUE(s.dirty());
}

//-----------------------------------------------------------------------------
// the file

TEST(SpireStore, SaveLoadRoundTrip)
{
	CSpireStore s;
	SSpireSettings set;
	s.add(Capital, SpireSideKami, 100, T0, set);
	s.add(Capital, SpireSideKaravan, 60, T0 + 1, set);
	s.add(idx("outlawcanyon"), SpireSideKaravan, 17, T0 + 2, set);
	s.drain(T0, set);
	s.drain(T0 + Day, set);
	const std::string text = s.serialize();
	EXPECT_EQ(text.compare(0, 8, "SPIRES 1"), 0);

	CSpireStore t;
	EXPECT_EQ(t.load(text), 2u);
	EXPECT_FALSE(t.dirty());
	for (int i = 0; i < (int)CSpireStore::NbSpires; ++i)
	{
		EXPECT_EQ(t.kami(i), s.kami(i));
		EXPECT_EQ(t.karavan(i), s.karavan(i));
		EXPECT_EQ(t.owner(i), s.owner(i));
		EXPECT_EQ(t.state(i).OnlineDate, s.state(i).OnlineDate);
		EXPECT_EQ(t.state(i).OwnerDate, s.state(i).OwnerDate);
	}
	EXPECT_EQ(t.lastDrainDay(), s.lastDrainDay());
	EXPECT_EQ(t.serialize(), text);
	// the day of the last drain is kept: no second drain the same day
	EXPECT_EQ(t.drain(T0 + Day + 10, set), 0u);
}

TEST(SpireStore, LoadKeepsDirtyFlag)
{
	CSpireStore s;
	s.load("SPIRES 1\n");
	EXPECT_FALSE(s.dirty());
	SSpireSettings set;
	s.add(Capital, SpireSideKami, 1, T0, set);
	s.load("");
	EXPECT_TRUE(s.dirty());
	EXPECT_EQ(s.kami(Capital), 0u);	// a load replaces the state
}

TEST(SpireStore, DamagedFileKeepsTheRest)
{
	const std::string good = "spire_majesticgarden\t10\t20\t2\t1000\t2000\n";
	const std::string text =
		"SPIRES 1\r\n"
		"@DRAIN\t77\n"
		"spire_nowhere\t1\t1\t1\t1\t1\n"				// unknown
		"garbage\n"
		"\n"
		"spire_imperialdunes\t1\t2\t3\t5\t5\n"		// owner out of range
		"spire_imperialdunes\tx\t2\t1\t5\t5\n"		// not a number
		"spire_imperialdunes\t-1\t2\t1\t5\t5\n"		// negative
		"spire_imperialdunes\t99999999999\t2\t1\t5\t5\n"	// too big
		"spire_imperialdunes\t1\t2\t1\t5\n"			// too few fields
		"spire_libertylake\t100\t30\t0\t900\t900\n"	// online without owner: the higher total
		"spire_citiesofintuition\t5\t6\t1\t0\t0\n"	// not online: no owner
		+ good +
		"majesticgarden\t1\t1\t1\t1\t1\n"			// no prefix: not a line of ours
		"spire_majesticgarden\t99\t99\t1\t1\t1\n";	// twice: the first one stays
	CSpireStore s;
	EXPECT_EQ(s.load(text), 3u);
	EXPECT_EQ(s.lastDrainDay(), 77u);
	const int mg = idx("majesticgarden");
	EXPECT_EQ(s.kami(mg), 10u);
	EXPECT_EQ(s.karavan(mg), 20u);
	EXPECT_EQ(s.owner(mg), (unsigned)SpireSideKaravan);
	EXPECT_EQ(s.state(mg).OnlineDate, 1000u);
	EXPECT_EQ(s.owner(idx("libertylake")), (unsigned)SpireSideKami);
	EXPECT_TRUE(s.isOnline(idx("libertylake")));
	EXPECT_FALSE(s.isOnline(idx("citiesofintuition")));
	EXPECT_EQ(s.owner(idx("citiesofintuition")), (unsigned)SpireSideNone);
	EXPECT_EQ(s.kami(Capital), 0u);
	// no header at all, and a file of nonsense, do not crash
	CSpireStore t;
	EXPECT_EQ(t.load(good), 1u);
	EXPECT_EQ(t.load(std::string("\0\t\t\t\n\t\t", 7) + "\xff\xfe"), 0u);
	EXPECT_EQ(t.load("@DRAIN\n@DRAIN\tz\n"), 0u);
	EXPECT_EQ(t.lastDrainDay(), 0u);
}

}

/* end of file */
