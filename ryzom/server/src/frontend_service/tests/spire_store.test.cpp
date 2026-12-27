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

// takeovers. A capital online at T0 with Kami 100 and Karavan 50 (150 is its goal): Kami own it, the calm lasts until T0 + Calm.
const unsigned Hour = 3600;

struct STake
{
	STake() : Set(), Calm(Set.CalmHours * Hour), Take(Set.TakeoverHours * Hour)
	{
		S.add(Capital, SpireSideKami, 100, T0, Set);
		EXPECT_EQ(S.add(Capital, SpireSideKaravan, 50, T0, Set), SpireCameOnline);
		EXPECT_EQ(S.owner(Capital), (unsigned)SpireSideKami);
	}
	// the Karavan hand in until they lead by exactly `lead` batches
	TSpireResult leadBy(int lead, unsigned now)
	{
		const int have = (int)S.karavan(Capital) - (int)S.kami(Capital);
		return S.add(Capital, SpireSideKaravan, (unsigned)(lead - have), now, Set);
	}
	CSpireStore S;
	SSpireSettings Set;
	unsigned Calm, Take;
};

TEST(SpireStore, OwnerDoesNotChangeAtOnce)
{
	STake t;
	// far ahead during the calm: the hand-ins count, nothing happens
	EXPECT_EQ(t.S.add(Capital, SpireSideKaravan, 1000, T0 + 5, t.Set), SpireAdded);
	EXPECT_EQ(t.S.owner(Capital), (unsigned)SpireSideKami);
	EXPECT_FALSE(t.S.takeoverRunning(Capital));
	EXPECT_EQ(t.S.lead(Capital), 950);
	EXPECT_EQ(t.S.calmLeft(Capital, T0 + 5, t.Set), t.Calm - 5);
}

TEST(SpireStore, TakeoverStartsAtExactlyTheLeadAfterTheCalm)
{
	STake t;
	const unsigned later = T0 + t.Calm;
	EXPECT_EQ(t.leadBy(t.Set.TakeoverLead - 1, later), SpireAdded);
	EXPECT_FALSE(t.S.takeoverRunning(Capital));
	EXPECT_EQ(t.S.add(Capital, SpireSideKaravan, 1, later + 7, t.Set), SpireTakeoverStarted);
	EXPECT_TRUE(t.S.takeoverRunning(Capital));
	EXPECT_EQ(t.S.state(Capital).TakeoverDate, later + 7);
	EXPECT_EQ(t.S.owner(Capital), (unsigned)SpireSideKami);
	EXPECT_EQ(t.S.takeoverLeft(Capital, later + 7, t.Set), t.Take);
	EXPECT_EQ(t.S.takeoverLeft(Capital, later + 8, t.Set), t.Take - 1);
	// more hand-ins do not start it again
	EXPECT_EQ(t.S.add(Capital, SpireSideKaravan, 5, later + 8, t.Set), SpireAdded);
	EXPECT_EQ(t.S.state(Capital).TakeoverDate, later + 7);
}

TEST(SpireStore, CalmBlocksTheStartUntilItsLastSecond)
{
	STake t;
	// the lead is there one second before the calm ends: no start; the update right at the end starts it
	EXPECT_EQ(t.leadBy(t.Set.TakeoverLead + 20, T0 + t.Calm - 1), SpireAdded);
	std::vector<SSpireEvent> ev;
	t.S.update(T0 + t.Calm - 1, t.Set, &ev);
	EXPECT_TRUE(ev.empty());
	EXPECT_EQ(t.S.calmLeft(Capital, T0 + t.Calm - 1, t.Set), 1u);
	t.S.update(T0 + t.Calm, t.Set, &ev);
	ASSERT_EQ(ev.size(), 1u);
	EXPECT_EQ(ev[0].Spire, Capital);
	EXPECT_EQ(ev[0].What, SpireTakeoverStarted);
	EXPECT_EQ(t.S.state(Capital).TakeoverDate, T0 + t.Calm);
	EXPECT_EQ(t.S.calmLeft(Capital, T0 + t.Calm, t.Set), 0u);
	// and only once
	ev.clear();
	t.S.update(T0 + t.Calm + 1, t.Set, &ev);
	EXPECT_TRUE(ev.empty());
}

TEST(SpireStore, TakeoverStopsBelowTheStopLeadOnly)
{
	STake t;
	const unsigned t0 = T0 + t.Calm;
	ASSERT_EQ(t.leadBy(t.Set.TakeoverLead, t0), SpireTakeoverStarted);
	// the owner hands in until the lead is exactly TakeoverStop: it goes on
	EXPECT_EQ(t.S.add(Capital, SpireSideKami, (unsigned)(t.Set.TakeoverLead - t.Set.TakeoverStop), t0 + 10, t.Set), SpireAdded);
	EXPECT_EQ(t.S.lead(Capital), t.Set.TakeoverStop);
	EXPECT_TRUE(t.S.takeoverRunning(Capital));
	// one more batch stops it, though the other side still leads
	EXPECT_EQ(t.S.add(Capital, SpireSideKami, 1, t0 + 11, t.Set), SpireTakeoverStopped);
	EXPECT_EQ(t.S.lead(Capital), t.Set.TakeoverStop - 1);
	EXPECT_FALSE(t.S.takeoverRunning(Capital));
	EXPECT_EQ(t.S.takeoverLeft(Capital, t0 + 11, t.Set), 0u);
	EXPECT_EQ(t.S.owner(Capital), (unsigned)SpireSideKami);
	// back above TakeoverStop is not enough: the other side needs the whole lead again
	EXPECT_EQ(t.leadBy(t.Set.TakeoverLead - 1, t0 + 12), SpireAdded);
	EXPECT_FALSE(t.S.takeoverRunning(Capital));
	EXPECT_EQ(t.leadBy(t.Set.TakeoverLead, t0 + 13), SpireTakeoverStarted);
	EXPECT_EQ(t.S.state(Capital).TakeoverDate, t0 + 13);
	// the owner catching up in one go stops it
	EXPECT_EQ(t.S.add(Capital, SpireSideKami, (unsigned)t.Set.TakeoverLead, t0 + 14, t.Set), SpireTakeoverStopped);
}

TEST(SpireStore, OneDefenderCanStopAnAbandonedTakeover)
{
	// ten batches a day for three days, without any link
	STake t;
	const unsigned t0 = T0 + t.Calm;
	ASSERT_EQ(t.leadBy(t.Set.TakeoverLead, t0), SpireTakeoverStarted);
	EXPECT_EQ(t.S.add(Capital, SpireSideKami, 10, t0 + 100, t.Set), SpireAdded);
	EXPECT_EQ(t.S.add(Capital, SpireSideKami, 10, t0 + Day, t.Set), SpireAdded);
	EXPECT_EQ(t.S.add(Capital, SpireSideKami, 10, t0 + 2 * Day, t.Set), SpireTakeoverStopped);
	EXPECT_EQ(t.S.owner(Capital), (unsigned)SpireSideKami);
}

TEST(SpireStore, TakeoverStopOfOneIsADraw)
{
	STake t;
	t.Set.TakeoverStop = 1;
	const unsigned t0 = T0 + t.Calm;
	ASSERT_EQ(t.leadBy(t.Set.TakeoverLead, t0), SpireTakeoverStarted);
	EXPECT_EQ(t.S.add(Capital, SpireSideKami, (unsigned)t.Set.TakeoverLead - 1, t0 + 10, t.Set), SpireAdded);
	EXPECT_TRUE(t.S.takeoverRunning(Capital));
	EXPECT_EQ(t.S.add(Capital, SpireSideKami, 1, t0 + 11, t.Set), SpireTakeoverStopped);
}

TEST(SpireStore, TakeoverStopAboveTheLeadDoesNotStopAtOnce)
{
	// a stop above the lead is lowered to it: a takeover that starts does not stop at the next update
	STake t;
	t.Set.TakeoverLead = 10;
	t.Set.TakeoverStop = 500;
	const unsigned t0 = T0 + t.Calm;
	ASSERT_EQ(t.leadBy(10, t0), SpireTakeoverStarted);
	std::vector<SSpireEvent> ev;
	t.S.update(t0 + 1, t.Set, &ev);
	EXPECT_TRUE(ev.empty());
	EXPECT_TRUE(t.S.takeoverRunning(Capital));
	// a setting raised while one runs counts at the next update
	STake u;
	ASSERT_EQ(u.leadBy(u.Set.TakeoverLead, t0), SpireTakeoverStarted);
	u.S.add(Capital, SpireSideKami, 10, t0 + 1, u.Set);
	u.Set.TakeoverStop = 45;
	u.S.update(t0 + 2, u.Set, &ev);
	ASSERT_EQ(ev.size(), 1u);
	EXPECT_EQ(ev[0].What, SpireTakeoverStopped);
}

TEST(SpireStore, HandInPointsAreCountedByAccountAndDay)
{
	CSpireStore s;
	EXPECT_EQ(s.handInPoints(1, 100), 0u);
	s.addHandInPoints(1, 100, 5);
	s.addHandInPoints(1, 100, 10);
	s.addHandInPoints(2, 100, 50);
	EXPECT_TRUE(s.dirty());
	EXPECT_EQ(s.handInPoints(1, 100), 15u);
	EXPECT_EQ(s.handInPoints(2, 100), 50u);
	EXPECT_EQ(s.handInPoints(3, 100), 0u);
	// a new day starts again for everybody
	EXPECT_EQ(s.handInPoints(2, 101), 0u);
	s.addHandInPoints(1, 101, 5);
	EXPECT_EQ(s.handInPoints(1, 101), 5u);
	EXPECT_EQ(s.handInPoints(2, 101), 0u);
	// the clock went back: what was earned still counts, and more adds to it
	EXPECT_EQ(s.handInPoints(1, 100), 5u);
	s.addHandInPoints(1, 100, 5);
	EXPECT_EQ(s.handInPoints(1, 101), 10u);
	// no overflow
	s.addHandInPoints(1, 101, 0xfffffffeu);
	EXPECT_EQ(s.handInPoints(1, 101), 0xffffffffu);
	// clearing the spires does not give the day back
	s.resetAll();
	EXPECT_EQ(s.handInPoints(1, 101), 0xffffffffu);
}

TEST(SpireStore, HandInPointsFileFormat)
{
	CSpireStore s;
	s.addHandInPoints(7, 100, 50);
	s.addHandInPoints(4000000000u, 100, 5);
	const std::string text = s.serialize();
	CSpireStore r;
	r.addHandInPoints(9, 200, 5);	// replaced by the file
	EXPECT_EQ(r.load(text), 0u);
	EXPECT_EQ(r.handInPoints(7, 100), 50u);
	EXPECT_EQ(r.handInPoints(4000000000u, 100), 5u);
	EXPECT_EQ(r.handInPoints(9, 100), 0u);
	EXPECT_EQ(r.serialize(), text);
	// damaged lines and lines of an earlier day are left out, the spires are read as before
	CSpireStore d;
	EXPECT_EQ(d.load("SPIRES 1\n@HANDIN\t99\t1\t50\n@HANDIN\t100\t2\t30\n@HANDIN\t99\t3\t50\n@HANDIN\t100\tx\t5\n@HANDIN\t100\t4\n@HANDIN\t0\t5\t5\nspire_imperialdunes\t10\t20\t2\t1000\t2000\n"), 1u);
	EXPECT_EQ(d.handInPoints(1, 99), 0u);
	EXPECT_EQ(d.handInPoints(2, 100), 30u);
	EXPECT_EQ(d.handInPoints(3, 99), 0u);
	EXPECT_EQ(d.handInPoints(4, 100), 0u);
	EXPECT_EQ(d.handInPoints(5, 100), 0u);
}

TEST(SpireStore, OwnerChangesAtTheEndOfTheTakeoverOnly)
{
	STake t;
	const unsigned t0 = T0 + t.Calm + 100;
	ASSERT_EQ(t.leadBy(t.Set.TakeoverLead, t0), SpireTakeoverStarted);
	t.S.add(Capital, SpireSideKaravan, 3, t0 + 5, t.Set);	// hand-ins during the takeover change nothing
	std::vector<SSpireEvent> ev;
	t.S.update(t0 + t.Take - 1, t.Set, &ev);
	EXPECT_TRUE(ev.empty());
	EXPECT_EQ(t.S.owner(Capital), (unsigned)SpireSideKami);
	EXPECT_EQ(t.S.takeoverLeft(Capital, t0 + t.Take - 1, t.Set), 1u);
	t.S.update(t0 + t.Take, t.Set, &ev);
	ASSERT_EQ(ev.size(), 1u);
	EXPECT_EQ(ev[0].What, SpireOwnerChanged);
	EXPECT_EQ(t.S.owner(Capital), (unsigned)SpireSideKaravan);
	EXPECT_EQ(t.S.state(Capital).OwnerDate, t0 + t.Take);
	EXPECT_EQ(t.S.state(Capital).TakeoverDate, 0u);
	EXPECT_EQ(t.S.state(Capital).OnlineDate, T0);
	EXPECT_EQ(t.S.countOwned(SpireSideKaravan), 1u);
	// a new calm: the Kami cannot take it back at once, whatever the lead
	EXPECT_EQ(t.S.calmLeft(Capital, t0 + t.Take, t.Set), t.Calm);
	EXPECT_EQ(t.S.add(Capital, SpireSideKami, 1000, t0 + t.Take + 10, t.Set), SpireAdded);
	EXPECT_FALSE(t.S.takeoverRunning(Capital));
	// ...only after the calm, and then only after the countdown
	t.S.update(t0 + t.Take + t.Calm - 1, t.Set, &ev);
	EXPECT_FALSE(t.S.takeoverRunning(Capital));
	ev.clear();
	t.S.update(t0 + t.Take + t.Calm, t.Set, &ev);
	ASSERT_EQ(ev.size(), 1u);
	EXPECT_EQ(ev[0].What, SpireTakeoverStarted);
	t.S.update(t0 + 2 * t.Take + t.Calm - 1, t.Set);
	EXPECT_EQ(t.S.owner(Capital), (unsigned)SpireSideKaravan);
	t.S.update(t0 + 2 * t.Take + t.Calm, t.Set);
	EXPECT_EQ(t.S.owner(Capital), (unsigned)SpireSideKami);
}

TEST(SpireStore, ZeroHoursChangeTheOwnerInTheSameStep)
{
	STake t;
	t.Set.TakeoverHours = 0;
	EXPECT_EQ(t.leadBy(t.Set.TakeoverLead - 1, T0 + t.Calm), SpireAdded);
	EXPECT_EQ(t.S.add(Capital, SpireSideKaravan, 1, T0 + t.Calm, t.Set), SpireOwnerChanged);
	EXPECT_EQ(t.S.owner(Capital), (unsigned)SpireSideKaravan);
	EXPECT_FALSE(t.S.takeoverRunning(Capital));
	EXPECT_EQ(t.S.state(Capital).OwnerDate, T0 + t.Calm);
	// zero hours of calm too: right away, but the new owner leads, so nothing more
	STake u;
	u.Set.TakeoverHours = 0;
	u.Set.CalmHours = 0;
	EXPECT_EQ(u.leadBy(u.Set.TakeoverLead, T0), SpireOwnerChanged);
	EXPECT_EQ(u.S.add(Capital, SpireSideKami, 1, T0, u.Set), SpireAdded);
	// update() does it as well
	STake v;
	v.leadBy(v.Set.TakeoverLead, T0 + 1);
	v.Set.TakeoverHours = 0;
	v.Set.CalmHours = 0;
	std::vector<SSpireEvent> ev;
	v.S.update(T0 + 2, v.Set, &ev);
	ASSERT_EQ(ev.size(), 1u);
	EXPECT_EQ(ev[0].What, SpireOwnerChanged);
}

TEST(SpireStore, DrainDoesNotChangeTheOwnerOrStartAnything)
{
	STake t;
	const unsigned t0 = T0 + t.Calm;
	ASSERT_EQ(t.leadBy(t.Set.TakeoverLead, t0), SpireTakeoverStarted);
	t.Set.DrainPercent = 10;
	t.S.drain(t0, t.Set);
	t.S.drain(t0 + Day, t.Set);
	EXPECT_EQ(t.S.owner(Capital), (unsigned)SpireSideKami);
	EXPECT_TRUE(t.S.takeoverRunning(Capital));
	EXPECT_GT(t.S.lead(Capital), 0);
	// both totals at 0 (a long drain): equal, so the takeover stops at the next update, and it never starts again
	t.Set.DrainPercent = 100;
	t.S.drain(t0 + 2 * Day, t.Set);
	EXPECT_EQ(t.S.owner(Capital), (unsigned)SpireSideKami);
	std::vector<SSpireEvent> ev;
	t.S.update(t0 + 2 * Day, t.Set, &ev);
	ASSERT_EQ(ev.size(), 1u);
	EXPECT_EQ(ev[0].What, SpireTakeoverStopped);
	EXPECT_EQ(t.S.owner(Capital), (unsigned)SpireSideKami);
}

TEST(SpireStore, ClockGoingBackNeverUnderflows)
{
	STake t;
	const unsigned t0 = T0 + t.Calm;
	ASSERT_EQ(t.leadBy(t.Set.TakeoverLead, t0), SpireTakeoverStarted);
	// the clock is a day before the start: still running, longer to wait, no change
	EXPECT_EQ(t.S.takeoverLeft(Capital, t0 - Day, t.Set), t.Take + Day);
	t.S.update(t0 - Day, t.Set);
	EXPECT_EQ(t.S.owner(Capital), (unsigned)SpireSideKami);
	EXPECT_TRUE(t.S.takeoverRunning(Capital));
	// before the owner date: the calm is longer, and the left time is not a huge number
	EXPECT_EQ(t.S.calmLeft(Capital, T0 - Day, t.Set), t.Calm + Day);
	STake u;
	u.leadBy(u.Set.TakeoverLead + 5, T0 - 100);
	EXPECT_FALSE(u.S.takeoverRunning(Capital));
	// a time of 0 is taken as 1
	u.S.update(0, u.Set);
	EXPECT_FALSE(u.S.takeoverRunning(Capital));
}

TEST(SpireStore, AdminSetsTakeoverAndCalm)
{
	STake t;
	EXPECT_FALSE(t.S.setTakeoverLeft(Capital, 100, T0, t.Set));	// none running
	EXPECT_FALSE(t.S.setCalmLeft(idx("outlawcanyon"), 100, T0, t.Set));	// not online
	EXPECT_FALSE(t.S.setCalmLeft(-1, 100, T0, t.Set));
	const unsigned now = T0 + 50;
	EXPECT_TRUE(t.S.setCalmLeft(Capital, 0, now, t.Set));
	EXPECT_EQ(t.S.calmLeft(Capital, now, t.Set), 0u);
	ASSERT_EQ(t.leadBy(t.Set.TakeoverLead, now), SpireTakeoverStarted);
	EXPECT_TRUE(t.S.setTakeoverLeft(Capital, 30, now, t.Set));
	EXPECT_EQ(t.S.takeoverLeft(Capital, now, t.Set), 30u);
	t.S.update(now + 29, t.Set);
	EXPECT_EQ(t.S.owner(Capital), (unsigned)SpireSideKami);
	t.S.update(now + 30, t.Set);
	EXPECT_EQ(t.S.owner(Capital), (unsigned)SpireSideKaravan);
	// longer than the setting, and 0
	STake u;
	u.S.setCalmLeft(Capital, 0, T0, u.Set);
	u.leadBy(u.Set.TakeoverLead, T0);
	EXPECT_TRUE(u.S.setTakeoverLeft(Capital, u.Take + 1000, T0, u.Set));
	EXPECT_EQ(u.S.takeoverLeft(Capital, T0, u.Set), u.Take + 1000);
	EXPECT_TRUE(u.S.setTakeoverLeft(Capital, 0, T0, u.Set));
	EXPECT_EQ(u.S.takeoverLeft(Capital, T0, u.Set), 1u);	// at least 1 while it runs
	// setOwner and reset clear the takeover; setOwner starts a calm
	EXPECT_TRUE(u.S.setOwner(Capital, SpireSideKaravan, T0 + 9));
	EXPECT_FALSE(u.S.takeoverRunning(Capital));
	EXPECT_EQ(u.S.calmLeft(Capital, T0 + 9, u.Set), u.Calm);
	EXPECT_TRUE(u.S.reset(Capital));
	EXPECT_FALSE(u.S.takeoverRunning(Capital));
	EXPECT_EQ(u.S.state(Capital).TakeoverDate, 0u);
}

TEST(SpireStore, TakeoverSettingsAreMadeSane)
{
	SSpireSettings set;
	EXPECT_EQ(set.TakeoverLead, 50);
	EXPECT_EQ(set.TakeoverStop, 25);
	EXPECT_EQ(set.TakeoverHours, 72);
	EXPECT_EQ(set.CalmHours, 72);
	set.TakeoverLead = 0;
	set.TakeoverHours = -1;
	set.CalmHours = -5;
	SSpireSettings a = CSpireStore::sane(set);
	EXPECT_EQ(a.TakeoverLead, 1);
	EXPECT_EQ(a.TakeoverStop, 1);
	EXPECT_EQ(a.TakeoverHours, 72);
	EXPECT_EQ(a.CalmHours, 72);
	set.TakeoverLead = 2000000000;
	set.TakeoverHours = 0;
	set.CalmHours = 2000000000;
	a = CSpireStore::sane(set);
	EXPECT_EQ(a.TakeoverLead, (int)CSpireStore::MaxTakeoverLead);
	EXPECT_EQ(a.TakeoverHours, 0);
	EXPECT_EQ(a.CalmHours, (int)CSpireStore::MaxHours);
}

TEST(SpireStore, TakeoverFileFormat)
{
	STake t;
	const unsigned t0 = T0 + t.Calm;
	ASSERT_EQ(t.leadBy(t.Set.TakeoverLead, t0), SpireTakeoverStarted);
	const std::string text = t.S.serialize();
	CSpireStore r;
	EXPECT_EQ(r.load(text), 1u);
	EXPECT_EQ(r.state(Capital).TakeoverDate, t0);
	EXPECT_EQ(r.serialize(), text);
	// the old format (6 fields) has no takeover
	CSpireStore o;
	EXPECT_EQ(o.load("SPIRES 1\nspire_imperialdunes\t10\t20\t2\t1000\t2000\n"), 1u);
	EXPECT_EQ(o.state(Capital).TakeoverDate, 0u);
	EXPECT_EQ(o.owner(Capital), (unsigned)SpireSideKaravan);
	// a damaged takeover date: the line is skipped like any damaged field; a date on a spire that is not online is dropped
	CSpireStore d;
	EXPECT_EQ(d.load("spire_imperialdunes\t10\t20\t2\t1000\t2000\tx\n"
		"spire_majesticgarden\t10\t20\t2\t1000\t2000\t-3\n"
		"spire_libertylake\t10\t20\t2\t1000\t2000\t5\t6\n"
		"spire_citiesofintuition\t1\t2\t0\t0\t0\t55\n"), 1u);
	EXPECT_EQ(d.state(idx("citiesofintuition")).TakeoverDate, 0u);
	EXPECT_FALSE(d.isOnline(Capital));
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

//-----------------------------------------------------------------------------
// link strength: outlawcanyon (phase 1) is linked to imperialdunes, sawdustmines, thesavagedunes and thescorchedcorridor

struct SLinks
{
	SLinks() : Target(idx("outlawcanyon"))
	{
		Names[0] = idx("imperialdunes");
		Names[1] = idx("sawdustmines");
		Names[2] = idx("thesavagedunes");
		Names[3] = idx("thescorchedcorridor");
		S.setOwner(Target, SpireSideKami, T0);	// online, owned by Kami, no totals
	}
	// the first n neighbours are online and owned by the side
	void own(int n, unsigned side)
	{
		for (int i = 0; i < n; ++i)
			S.setOwner(Names[i], side, T0);
	}
	CSpireStore S;
	SSpireSettings Set;
	int Target;
	int Names[4];
};

TEST(SpireLinks, StrengthByLinkedSpiresHeld)
{
	SLinks l;
	EXPECT_EQ(l.S.linkStrength(l.Target, SpireSideKami, l.Set), 0u);
	const unsigned expected[5] = { 0, 10, 20, 30, 30 };	// the cap is 30
	for (int n = 1; n <= 4; ++n)
	{
		l.S.setOwner(l.Names[n - 1], SpireSideKami, T0);
		EXPECT_EQ(l.S.linkStrength(l.Target, SpireSideKami, l.Set), expected[n]) << n;
	}
	EXPECT_EQ(l.S.linkStrength(l.Target, SpireSideKaravan, l.Set), 0u);
	// the settings: another step and cap, and off
	l.Set.LinkPercent = 7;
	l.Set.LinkMaxPercent = 25;
	EXPECT_EQ(l.S.linkStrength(l.Target, SpireSideKami, l.Set), 25u);
	l.Set.LinkMaxPercent = 100;
	EXPECT_EQ(l.S.linkStrength(l.Target, SpireSideKami, l.Set), 28u);
	l.Set.LinkPercent = 0;
	EXPECT_EQ(l.S.linkStrength(l.Target, SpireSideKami, l.Set), 0u);
	l.Set.LinkPercent = 10;
	l.Set.LinkMaxPercent = 0;
	EXPECT_EQ(l.S.linkStrength(l.Target, SpireSideKami, l.Set), 0u);
	// nonsense
	EXPECT_EQ(l.S.linkStrength(-1, SpireSideKami, l.Set), 0u);
	EXPECT_EQ(l.S.linkStrength(l.Target, SpireSideNone, l.Set), 0u);
}

TEST(SpireLinks, OtherSideAndOfflineLinksDoNotCount)
{
	SLinks l;
	l.S.setOwner(l.Names[0], SpireSideKaravan, T0);
	l.S.setOwner(l.Names[1], SpireSideKami, T0);
	// the two others are not online
	EXPECT_EQ(l.S.linkStrength(l.Target, SpireSideKami, l.Set), 10u);
	EXPECT_EQ(l.S.linkStrength(l.Target, SpireSideKaravan, l.Set), 10u);
	l.S.setOwner(l.Names[1], SpireSideNone, T0);	// offline again
	EXPECT_EQ(l.S.linkStrength(l.Target, SpireSideKami, l.Set), 0u);
}

TEST(SpireLinks, NothingWhileBuildingAndTheLastBatchCountsOne)
{
	SLinks l;
	// a spire being built: the neighbours do not help
	CSpireStore s;
	SSpireSettings set;
	s.setOwner(l.Names[0], SpireSideKami, T0);
	s.setOwner(l.Names[1], SpireSideKami, T0);
	s.setOwner(l.Names[2], SpireSideKami, T0);
	EXPECT_EQ(s.linkStrength(l.Target, SpireSideKami, set), 0u);
	EXPECT_EQ(s.add(l.Target, SpireSideKami, 199, T0, set), SpireAdded);
	EXPECT_EQ(s.kami(l.Target), 199u);
	EXPECT_EQ(s.add(l.Target, SpireSideKami, 1, T0, set), SpireCameOnline);
	EXPECT_EQ(s.kami(l.Target), 200u);
	EXPECT_EQ(s.state(l.Target).KamiRest, 0u);
	// from now on it counts
	EXPECT_EQ(s.linkStrength(l.Target, SpireSideKami, set), 30u);
	s.add(l.Target, SpireSideKami, 10, T0 + 1, set);
	EXPECT_EQ(s.kami(l.Target), 213u);
}

TEST(SpireLinks, SingleBatchesEqualOneBigHandIn)
{
	for (int n = 1; n <= 3; ++n)
	{
		for (unsigned batches = 1; batches <= 40; ++batches)
		{
			SLinks a, b;
			a.own(n, SpireSideKami);	// the owner is Kami as well: strength 10, 20 or 30
			b.own(n, SpireSideKami);
			for (unsigned i = 0; i < batches; ++i)
				a.S.add(a.Target, SpireSideKami, 1, T0 + 1, a.Set);
			b.S.add(b.Target, SpireSideKami, batches, T0 + 1, b.Set);
			ASSERT_EQ(a.S.kami(a.Target), b.S.kami(b.Target)) << n << " links, " << batches << " batches";
			ASSERT_EQ(a.S.state(a.Target).KamiRest, b.S.state(b.Target).KamiRest);
			ASSERT_EQ(a.S.kami(a.Target), batches * (100 + 10 * n) / 100);
		}
	}
	// 10 single batches at +20% give exactly 12
	SLinks l;
	l.own(2, SpireSideKami);
	for (int i = 0; i < 10; ++i)
		l.S.add(l.Target, SpireSideKami, 1, T0 + 1, l.Set);
	EXPECT_EQ(l.S.kami(l.Target), 12u);
	EXPECT_EQ(l.S.state(l.Target).KamiRest, 0u);
}

TEST(SpireLinks, BothSidesAtOnceKeepTheirOwnRests)
{
	SLinks l;
	l.S.setOwner(l.Names[0], SpireSideKami, T0);
	l.S.setOwner(l.Names[1], SpireSideKaravan, T0);
	l.S.setOwner(l.Names[2], SpireSideKaravan, T0);
	// Kami +10%, Karavan +20%
	for (int i = 0; i < 10; ++i)
	{
		l.S.add(l.Target, SpireSideKami, 1, T0 + 1, l.Set);
		l.S.add(l.Target, SpireSideKaravan, 1, T0 + 1, l.Set);
	}
	EXPECT_EQ(l.S.kami(l.Target), 11u);
	EXPECT_EQ(l.S.karavan(l.Target), 12u);
	EXPECT_EQ(l.S.state(l.Target).KamiRest, 0u);
	EXPECT_EQ(l.S.state(l.Target).KaravanRest, 0u);
	l.S.add(l.Target, SpireSideKami, 1, T0 + 1, l.Set);	// 110: one and a rest of 10
	EXPECT_EQ(l.S.kami(l.Target), 12u);
	EXPECT_EQ(l.S.state(l.Target).KamiRest, 10u);
	EXPECT_EQ(l.S.state(l.Target).KaravanRest, 0u);
}

TEST(SpireLinks, ANeighbourChangingOwnerChangesTheNextHandIn)
{
	SLinks l;
	l.own(3, SpireSideKami);
	l.S.add(l.Target, SpireSideKami, 10, T0 + 1, l.Set);
	EXPECT_EQ(l.S.kami(l.Target), 13u);	// +30%
	l.S.setOwner(l.Names[0], SpireSideKaravan, T0 + 2);
	l.S.add(l.Target, SpireSideKami, 10, T0 + 3, l.Set);
	EXPECT_EQ(l.S.kami(l.Target), 25u);	// +20%
	EXPECT_EQ(l.S.add(l.Target, SpireSideKaravan, 10, T0 + 3, l.Set), SpireAdded);
	EXPECT_EQ(l.S.karavan(l.Target), 11u);	// one link: +10%
}

TEST(SpireLinks, ATakeoverStartedByTheStrengthenedTotal)
{
	SLinks l;
	l.Set.CalmHours = 0;
	l.Set.TakeoverLead = 50;
	// no links: 39 batches are not enough, a lead of 50 is
	EXPECT_EQ(l.S.add(l.Target, SpireSideKaravan, 49, T0 + 1, l.Set), SpireAdded);
	EXPECT_FALSE(l.S.takeoverRunning(l.Target));
	// the Karavan hold three neighbours: +30%. 39 batches count 50 (50.7)
	SLinks m;
	m.Set.CalmHours = 0;
	m.own(3, SpireSideKaravan);
	EXPECT_EQ(m.S.add(m.Target, SpireSideKaravan, 38, T0 + 1, m.Set), SpireAdded);	// 49 (49.4)
	EXPECT_EQ(m.S.karavan(m.Target), 49u);
	EXPECT_EQ(m.S.add(m.Target, SpireSideKaravan, 1, T0 + 1, m.Set), SpireTakeoverStarted);	// 50 (the rest 70 + 130)
	EXPECT_EQ(m.S.karavan(m.Target), 50u);
}

TEST(SpireLinks, PercentZeroIsExactAndBigHandInsDoNotOverflow)
{
	SLinks l;
	l.own(3, SpireSideKami);
	l.Set.LinkPercent = 0;
	l.S.add(l.Target, SpireSideKami, 33, T0 + 1, l.Set);
	EXPECT_EQ(l.S.kami(l.Target), 33u);
	EXPECT_EQ(l.S.state(l.Target).KamiRest, 0u);
	l.Set.LinkPercent = 10;
	l.S.add(l.Target, SpireSideKami, 0xffffffffu, T0 + 1, l.Set);
	EXPECT_EQ(l.S.kami(l.Target), 0xffffffffu);
	EXPECT_EQ(l.S.state(l.Target).KamiRest, 0u);
	l.S.add(l.Target, SpireSideKami, 5, T0 + 1, l.Set);
	EXPECT_EQ(l.S.kami(l.Target), 0xffffffffu);
	// a big count that fits: 4e9 at +30% is more than 32 bits, it saturates
	SLinks m;
	m.own(3, SpireSideKami);
	m.S.add(m.Target, SpireSideKami, 3500000000u, T0 + 1, m.Set);
	EXPECT_EQ(m.S.kami(m.Target), 0xffffffffu);
}

TEST(SpireLinks, RestsAreKeptByTheDrainAndClearedByResets)
{
	SLinks l;
	l.own(1, SpireSideKami);
	l.S.add(l.Target, SpireSideKami, 15, T0 + 1, l.Set);	// 16.5: 16 and 50
	EXPECT_EQ(l.S.state(l.Target).KamiRest, 50u);
	l.S.drain(T0, l.Set);
	l.S.drain(T0 + Day, l.Set);
	EXPECT_EQ(l.S.state(l.Target).KamiRest, 50u);
	l.S.reset(l.Target);
	EXPECT_EQ(l.S.state(l.Target).KamiRest, 0u);
	l.S.setOwner(l.Target, SpireSideKami, T0);
	l.S.add(l.Target, SpireSideKami, 15, T0 + 1, l.Set);
	EXPECT_EQ(l.S.state(l.Target).KamiRest, 50u);
	l.S.setOwner(l.Target, SpireSideNone, T0 + 2);
	EXPECT_EQ(l.S.state(l.Target).KamiRest, 0u);
	EXPECT_EQ(l.S.state(l.Target).KaravanRest, 0u);
}

TEST(SpireLinks, SettingsAreMadeSane)
{
	SSpireSettings set;
	EXPECT_EQ(set.LinkPercent, 10);
	EXPECT_EQ(set.LinkMaxPercent, 30);
	set.LinkPercent = -4;
	set.LinkMaxPercent = 500;
	SSpireSettings a = CSpireStore::sane(set);
	EXPECT_EQ(a.LinkPercent, 0);
	EXPECT_EQ(a.LinkMaxPercent, 100);
	set.LinkPercent = 500;
	set.LinkMaxPercent = -1;
	a = CSpireStore::sane(set);
	EXPECT_EQ(a.LinkPercent, 100);
	EXPECT_EQ(a.LinkMaxPercent, 0);
}

TEST(SpireLinks, FileFormats)
{
	SLinks l;
	l.own(2, SpireSideKami);
	l.S.add(l.Target, SpireSideKami, 3, T0 + 1, l.Set);	// 3.6: 3 and 60
	l.S.add(l.Target, SpireSideKaravan, 1, T0 + 1, l.Set);	// 1: no link of the Karavan
	const std::string text = l.S.serialize();
	CSpireStore r;
	EXPECT_EQ(r.load(text), 3u);
	EXPECT_EQ(r.state(l.Target).KamiRest, 60u);
	EXPECT_EQ(r.state(l.Target).KaravanRest, 0u);
	EXPECT_EQ(r.serialize(), text);
	// 6, 7 and 9 fields; 8 fields and a rest of 100 or more are damaged
	CSpireStore d;
	EXPECT_EQ(d.load(
		"spire_imperialdunes\t10\t20\t2\t1000\t2000\n"
		"spire_majesticgarden\t10\t20\t2\t1000\t2000\t0\n"
		"spire_libertylake\t10\t20\t2\t1000\t2000\t0\t40\t7\n"
		"spire_citiesofintuition\t10\t20\t2\t1000\t2000\t0\t40\n"
		"spire_outlawcanyon\t10\t20\t2\t1000\t2000\t0\t100\t0\n"
		"spire_dewdrops\t10\t20\t2\t1000\t2000\t0\t0\tx\n"), 3u);
	EXPECT_EQ(d.state(0).KamiRest, 0u);
	EXPECT_EQ(d.state(idx("majesticgarden")).KamiRest, 0u);
	EXPECT_EQ(d.state(idx("libertylake")).KamiRest, 40u);
	EXPECT_EQ(d.state(idx("libertylake")).KaravanRest, 7u);
	EXPECT_FALSE(d.isOnline(idx("citiesofintuition")));
	EXPECT_FALSE(d.isOnline(idx("outlawcanyon")));
	// a rest on a spire that is not online is dropped
	CSpireStore o;
	EXPECT_EQ(o.load("spire_libertylake\t5\t5\t0\t0\t0\t0\t30\t30\n"), 1u);
	EXPECT_EQ(o.state(idx("libertylake")).KamiRest, 0u);
}

//-----------------------------------------------------------------------------
// stage()

TEST(SpireStore, StageLaterClosedOpenOnline)
{
	CSpireStore st;
	SSpireSettings s;
	s.OpenPhase = 1;
	const int linked = idx("spire_outlawcanyon");	// phase 1, linked to the capital imperialdunes
	const int phase2 = idx("spire_oflovaksoasis");	// phase 2, linked to imperialdunes
	const int roots = idx("spire_the_windy_gate");	// phase 3
	EXPECT_EQ(st.stage(Capital, s), SpireOpen);
	EXPECT_EQ(st.stage(linked, s), SpireClosed);
	EXPECT_EQ(st.stage(phase2, s), SpireLater);
	EXPECT_EQ(st.stage(roots, s), SpireLater);
	EXPECT_EQ(st.stage(-1, s), SpireLater);
	EXPECT_EQ(st.stage((int)CSpireStore::NbSpires, s), SpireLater);

	// a neighbour online opens the linked spire
	st.setOwner(Capital, SpireSideKami, T0);
	EXPECT_EQ(st.stage(Capital, s), SpireOnline);
	EXPECT_EQ(st.stage(linked, s), SpireOpen);
	EXPECT_EQ(st.stage(phase2, s), SpireLater);

	// the phase comes
	s.OpenPhase = 2;
	EXPECT_EQ(st.stage(phase2, s), SpireOpen);

	// online stays online when the open phase is below its own
	st.setOwner(phase2, SpireSideKaravan, T0);
	s.OpenPhase = 1;
	EXPECT_EQ(st.stage(phase2, s), SpireOnline);

	// bad settings are made sane, not trusted
	s.OpenPhase = -5;
	EXPECT_EQ(st.stage(Capital, s), SpireOnline);
}

//-----------------------------------------------------------------------------
// the shared table

TEST(SpireDefs, TableIsConsistent)
{
	struct SBounds { const char *Map; int XMin, YMin, XMax, YMax; };
	static const SBounds bounds[] =
	{
		{ "fyros", 15840, -27040, 20320, -23840 }, { "matis", 320, -7840, 6240, -320 }, { "tryker", 13760, -34880, 20000, -29440 },
		{ "zorai", 6880, -5920, 12480, -960 }, { "bagne", 480, -11360, 1600, -9760 }, { "route_gouffre", 5440, -16960, 7360, -9600 },
		{ "sources", 2560, -11360, 3840, -9760 }, { "terre", 160, -15840, 3040, -13120 }, { "nexus", 7840, -8320, 9760, -6080 }
	};
	const SSpireDef *t = spireDefs();
	ASSERT_EQ((int)NbSpireDefs, 39);
	std::set<std::string> names;
	for (int i = 0; i < (int)NbSpireDefs; ++i)
	{
		const SSpireDef &d = t[i];
		EXPECT_TRUE(names.insert(d.Name).second) << "duplicate " << d.Name;
		const SBounds *b = NULL;
		for (size_t k = 0; k < sizeof(bounds) / sizeof(bounds[0]); ++k)
			if (std::string(d.Map) == bounds[k].Map)
				b = &bounds[k];
		ASSERT_TRUE(b != NULL) << d.Name << " has an unknown map " << d.Map;
		EXPECT_TRUE(d.X >= b->XMin && d.X <= b->XMax && d.Y >= b->YMin && d.Y <= b->YMax) << d.Name << " is outside the map " << d.Map;
		for (unsigned l = 0; l < (unsigned)SSpireDef::MaxLinks && d.Links[l]; ++l)
		{
			const int o = CSpireStore::find(d.Links[l]);
			ASSERT_TRUE(CSpireStore::valid(o)) << d.Name << " links to the unknown " << d.Links[l];
			bool back = false;
			for (unsigned m = 0; m < (unsigned)SSpireDef::MaxLinks && t[o].Links[m]; ++m)
				back = back || CSpireStore::find(t[o].Links[m]) == i;
			EXPECT_TRUE(back) << d.Name << " -> " << d.Links[l] << " does not go back";
		}
	}
	EXPECT_EQ((int)names.size(), 39);
}

}

/* end of file */
