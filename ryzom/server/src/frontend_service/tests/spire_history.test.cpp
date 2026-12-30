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
// Classic+ faction spires: the history of the Hall of Fame tab (contributors, points ever earned, events).

#include <gtest/gtest.h>

#include <cstdio>
#include <string>
#include <vector>

#include "../../entities_game_service/spire_history.h"

namespace /* anonymous */ {

const unsigned May = 202605;
const unsigned June = 202606;

int idx(const char *name)
{
	const int i = CSpireStore::find(name);
	EXPECT_NE(i, (int)CSpireStore::NotFound) << name;
	return i;
}

// a list of contributors, without the own rank
std::vector<SSpireHistoryRow> contributors(const CSpireHistory &h, unsigned list, unsigned side, int spire, unsigned month = May)
{
	unsigned rank, value;
	return h.contributors(list, side, spire, month, std::string(), rank, value);
}

} // anonymous namespace

TEST(SpireHistory, SumsPerSpireAndSide)
{
	CSpireHistory h;
	const int a = idx("imperialdunes"), b = idx("outlawcanyon");
	EXPECT_FALSE(h.dirty());
	EXPECT_TRUE(h.addBatches("e1", "Ann", 1, 1, a, SpireSideKami, 5, May));
	EXPECT_TRUE(h.dirty());
	EXPECT_TRUE(h.addBatches("e1", "Ann", 1, 1, a, SpireSideKami, 3, May));
	EXPECT_TRUE(h.addBatches("e1", "Ann", 1, 1, a, SpireSideKaravan, 2, May));
	EXPECT_TRUE(h.addBatches("e1", "Ann", 1, 1, b, SpireSideKami, 10, May));

	EXPECT_EQ(20u, contributors(h, CSpireHistory::ListAllTime, 0, -1)[0].Value);
	EXPECT_EQ(18u, contributors(h, CSpireHistory::ListAllTime, SpireSideKami, -1)[0].Value);
	EXPECT_EQ(2u, contributors(h, CSpireHistory::ListAllTime, SpireSideKaravan, -1)[0].Value);
	EXPECT_EQ(10u, contributors(h, CSpireHistory::ListAllTime, 0, a)[0].Value);
	EXPECT_EQ(10u, contributors(h, CSpireHistory::ListAllTime, 0, b)[0].Value);
	EXPECT_EQ(8u, contributors(h, CSpireHistory::ListAllTime, SpireSideKami, a)[0].Value);
	EXPECT_EQ(20u, contributors(h, CSpireHistory::ListMonth, 0, -1)[0].Value);
	// nothing at a spire where it gave nothing
	EXPECT_TRUE(contributors(h, CSpireHistory::ListAllTime, 0, idx("majesticgarden")).empty());
}

TEST(SpireHistory, RefusesNonsense)
{
	CSpireHistory h;
	const int a = idx("imperialdunes");
	EXPECT_FALSE(h.addBatches("", "Ann", 1, 1, a, SpireSideKami, 5, May));
	EXPECT_FALSE(h.addBatches("e1", "Ann", 1, 1, -1, SpireSideKami, 5, May));
	EXPECT_FALSE(h.addBatches("e1", "Ann", 1, 1, (int)NbSpireDefs, SpireSideKami, 5, May));
	EXPECT_FALSE(h.addBatches("e1", "Ann", 1, 1, a, SpireSideNone, 5, May));
	EXPECT_FALSE(h.addBatches("e1", "Ann", 1, 1, a, 3, 5, May));
	EXPECT_FALSE(h.addBatches("e1", "Ann", 1, 1, a, SpireSideKami, 0, May));
	EXPECT_FALSE(h.dirty());
	EXPECT_EQ(0u, h.personCount());
	EXPECT_FALSE(h.addEvent(a, 0, SpireSideKami, 1));
	EXPECT_FALSE(h.addEvent(a, 5, SpireSideKami, 1));
	EXPECT_FALSE(h.addEvent(a, SpireHistOnline, SpireSideNone, 1));
	EXPECT_FALSE(h.addEvent(-1, SpireHistOnline, SpireSideKami, 1));
	EXPECT_EQ(0u, h.eventCount());
}

TEST(SpireHistory, NewMonthStartsAgain)
{
	CSpireHistory h;
	const int a = idx("imperialdunes");
	h.addBatches("e1", "Ann", 1, 1, a, SpireSideKami, 5, May);
	h.addBatches("e2", "Bob", 2, 2, a, SpireSideKaravan, 7, May);
	// June: the month of Ann is not counted any more, without her adding anything
	std::vector<SSpireHistoryRow> rows = contributors(h, CSpireHistory::ListMonth, 0, -1, June);
	EXPECT_TRUE(rows.empty());
	h.addBatches("e1", "Ann", 1, 1, a, SpireSideKami, 2, June);
	rows = contributors(h, CSpireHistory::ListMonth, 0, -1, June);
	ASSERT_EQ(1u, rows.size());
	EXPECT_EQ("Ann", rows[0].Name);
	EXPECT_EQ(2u, rows[0].Value);
	// all time keeps everything
	rows = contributors(h, CSpireHistory::ListAllTime, 0, -1, June);
	ASSERT_EQ(2u, rows.size());
	EXPECT_EQ(7u, rows[0].Value);
	EXPECT_EQ(7u, rows[1].Value);
	// May is still in the file of Bob
	rows = contributors(h, CSpireHistory::ListMonth, 0, -1, May);
	ASSERT_EQ(1u, rows.size());
	EXPECT_EQ("Bob", rows[0].Name);
}

TEST(SpireHistory, RankBeyondTwentyFive)
{
	CSpireHistory h;
	const int a = idx("imperialdunes");
	for (unsigned i = 0; i < 40; ++i)
	{
		char eid[16], name[16];
		sprintf(eid, "e%u", i);
		sprintf(name, "N%02u", i);
		h.addBatches(eid, name, 1, 1, a, SpireSideKami, 100 - i, May);
	}
	unsigned rank = 0, value = 0;
	std::vector<SSpireHistoryRow> rows = h.contributors(CSpireHistory::ListAllTime, 0, -1, May, "e30", rank, value);
	EXPECT_EQ(25u, rows.size());
	EXPECT_EQ("N00", rows[0].Name);
	EXPECT_EQ(100u, rows[0].Value);
	EXPECT_EQ(31u, rank);
	EXPECT_EQ(70u, value);
	// an unknown character, and one with nothing for the filter
	h.contributors(CSpireHistory::ListAllTime, 0, -1, May, "nobody", rank, value);
	EXPECT_EQ(0u, rank);
	EXPECT_EQ(0u, value);
	h.contributors(CSpireHistory::ListAllTime, 0, idx("majesticgarden"), May, "e0", rank, value);
	EXPECT_EQ(0u, rank);
	EXPECT_EQ(0u, value);
}

TEST(SpireHistory, TiesAreByName)
{
	CSpireHistory h;
	const int a = idx("imperialdunes");
	h.addBatches("e1", "Zed", 1, 1, a, SpireSideKami, 5, May);
	h.addBatches("e2", "Amy", 1, 1, a, SpireSideKami, 5, May);
	h.addBatches("e3", "Max", 1, 1, a, SpireSideKami, 9, May);
	unsigned rank = 0, value = 0;
	const std::vector<SSpireHistoryRow> rows = h.contributors(CSpireHistory::ListAllTime, 0, -1, May, "e1", rank, value);
	ASSERT_EQ(3u, rows.size());
	EXPECT_EQ("Max", rows[0].Name);
	EXPECT_EQ("Amy", rows[1].Name);
	EXPECT_EQ("Zed", rows[2].Name);
	EXPECT_EQ(3u, rank);
	EXPECT_EQ(5u, value);
}

TEST(SpireHistory, NameRaceAndCultAreRefreshed)
{
	CSpireHistory h;
	const int a = idx("imperialdunes");
	h.addBatches("e1", "Ann", 1, 3, a, SpireSideKami, 5, May);
	h.addBatches("e1", "Anna", 2, 1, a, SpireSideKami, 5, May);
	const std::vector<SSpireHistoryRow> rows = contributors(h, CSpireHistory::ListAllTime, 0, -1);
	ASSERT_EQ(1u, rows.size());
	EXPECT_EQ("Anna", rows[0].Name);
	EXPECT_EQ(2u, rows[0].Race);
	EXPECT_EQ(1u, rows[0].Cult);
	EXPECT_EQ(10u, rows[0].Value);
}

TEST(SpireHistory, PointsAreSetNotAdded)
{
	CSpireHistory h;
	// nothing for a character with no points
	h.setPoints("e1", "Ann", 1, 1, 0, 0);
	EXPECT_EQ(0u, h.personCount());
	EXPECT_FALSE(h.dirty());
	h.setPoints("e1", "Ann", 1, 1, 100, 30);
	h.setPoints("e1", "Ann", 1, 1, 120, 30);
	h.setPoints("e2", "Bob", 2, 2, 0, 500);
	h.setPoints("e3", "Cy", 3, 3, 130, 0);

	unsigned rank = 0, value = 0;
	std::vector<SSpireHistoryRow> rows = h.points(0, "e1", rank, value);
	ASSERT_EQ(3u, rows.size());
	EXPECT_EQ("Bob", rows[0].Name);
	EXPECT_EQ(500u, rows[0].Value);
	EXPECT_EQ("Ann", rows[1].Name);
	EXPECT_EQ(150u, rows[1].Value);
	EXPECT_EQ("Cy", rows[2].Name);
	EXPECT_EQ(2u, rank);
	EXPECT_EQ(150u, value);
	rows = h.points(SpireSideKami, "e1", rank, value);
	ASSERT_EQ(2u, rows.size());
	EXPECT_EQ("Cy", rows[0].Name);
	EXPECT_EQ(130u, rows[0].Value);
	EXPECT_EQ(120u, rows[1].Value);
	EXPECT_EQ(2u, rank);
	rows = h.points(SpireSideKaravan, "e3", rank, value);
	ASSERT_EQ(2u, rows.size());
	EXPECT_EQ(0u, rank);
	// back to 0 on both: not listed any more
	h.setPoints("e3", "Cy", 3, 3, 0, 0);
	EXPECT_EQ(2u, h.points(0, "e3", rank, value).size());
	// a character that only has points is not a contributor
	EXPECT_TRUE(contributors(h, CSpireHistory::ListAllTime, 0, -1).empty());
}

TEST(SpireHistory, SettingTheSamePointsChangesNothing)
{
	CSpireHistory h;
	h.setPoints("e1", "Ann", 1, 1, 100, 30);
	h.clearDirty();
	h.setPoints("e1", "Ann", 1, 1, 100, 30);
	EXPECT_FALSE(h.dirty());
	h.setPoints("e1", "Ann", 1, 1, 101, 30);
	EXPECT_TRUE(h.dirty());
}

TEST(SpireHistory, EventsAreNewestFirstAndFiltered)
{
	CSpireHistory h;
	const int a = idx("imperialdunes"), b = idx("outlawcanyon");
	EXPECT_TRUE(h.addEvent(a, SpireHistOnline, SpireSideKami, 100));
	EXPECT_TRUE(h.addEvent(b, SpireHistOnline, SpireSideKaravan, 200));
	EXPECT_TRUE(h.addEvent(a, SpireHistTakeoverStarted, SpireSideKaravan, 300));
	EXPECT_TRUE(h.addEvent(a, SpireHistTakeoverStopped, SpireSideKami, 400));
	EXPECT_TRUE(h.addEvent(a, SpireHistOwnerChanged, SpireSideKaravan, 500));

	std::vector<SSpireHistoryEvent> e = h.events(0, -1);
	ASSERT_EQ(5u, e.size());
	EXPECT_EQ(500u, e[0].Date);
	EXPECT_EQ((unsigned)SpireHistOwnerChanged, e[0].What);
	EXPECT_EQ(100u, e[4].Date);
	e = h.events(0, b);
	ASSERT_EQ(1u, e.size());
	EXPECT_EQ(b, e[0].Spire);
	e = h.events(SpireSideKaravan, -1);
	ASSERT_EQ(3u, e.size());
	EXPECT_EQ(500u, e[0].Date);
	EXPECT_EQ(200u, e[2].Date);
	e = h.events(SpireSideKami, a);
	ASSERT_EQ(2u, e.size());
	EXPECT_EQ(400u, e[0].Date);
	EXPECT_TRUE(h.events(SpireSideKami, b).empty());
}

TEST(SpireHistory, EventsAreCapped)
{
	CSpireHistory h;
	const int a = idx("imperialdunes");
	for (unsigned i = 1; i <= 1200; ++i)
		h.addEvent(a, SpireHistOnline, SpireSideKami, i);
	EXPECT_EQ(1000u, h.eventCount());
	// the newest 50 are asked for, the oldest 200 are gone
	const std::vector<SSpireHistoryEvent> e = h.events(0, -1);
	ASSERT_EQ(50u, e.size());
	EXPECT_EQ(1200u, e[0].Date);
	EXPECT_EQ(1151u, e[49].Date);
	// and what is kept after a save and a load starts at 201
	CSpireHistory g;
	g.load(h.serialize());
	EXPECT_EQ(1000u, g.eventCount());
	EXPECT_EQ(1200u, g.events(0, -1)[0].Date);
}

TEST(SpireHistory, SaturatingAdditions)
{
	CSpireHistory h;
	const int a = idx("imperialdunes");
	h.addBatches("e1", "Ann", 1, 1, a, SpireSideKami, 0xfffffff0u, May);
	h.addBatches("e1", "Ann", 1, 1, a, SpireSideKami, 0x100u, May);
	EXPECT_EQ(0xffffffffu, contributors(h, CSpireHistory::ListAllTime, SpireSideKami, a)[0].Value);
	EXPECT_EQ(0xffffffffu, contributors(h, CSpireHistory::ListMonth, SpireSideKami, a)[0].Value);
	// the two sides together do not wrap either
	h.addBatches("e1", "Ann", 1, 1, a, SpireSideKaravan, 0xffffff00u, May);
	EXPECT_EQ(0xffffffffu, contributors(h, CSpireHistory::ListAllTime, 0, -1)[0].Value);
	// nor the points
	h.setPoints("e2", "Bob", 1, 1, 0xffffffffu, 0xffffffffu);
	unsigned rank, value;
	EXPECT_EQ(0xffffffffu, h.points(0, "e2", rank, value)[0].Value);
}

TEST(SpireHistory, SaveAndLoadRoundTrip)
{
	CSpireHistory h;
	const int a = idx("imperialdunes"), b = idx("the_trench_of_trials");
	h.addBatches("e1", "Ann", 1, 1, a, SpireSideKami, 5, May);
	h.addBatches("e1", "Ann", 1, 1, b, SpireSideKaravan, 7, May);
	h.addBatches("e2", "Bob", 4, 2, a, SpireSideKaravan, 9, May);
	h.setPoints("e1", "Ann", 1, 1, 50, 20);
	h.setPoints("e3", "Cy", 2, 3, 0, 15);
	h.addEvent(a, SpireHistOnline, SpireSideKami, 1000);
	h.addEvent(b, SpireHistTakeoverStarted, SpireSideKaravan, 2000);

	const std::string text = h.serialize();
	EXPECT_EQ(0u, text.find("SPIRE_HISTORY 1\n"));
	// by name, so that the table can change
	EXPECT_NE(std::string::npos, text.find("spire_imperialdunes"));

	CSpireHistory g;
	g.addBatches("old", "Old", 1, 1, a, SpireSideKami, 1, May);
	g.clearDirty();
	EXPECT_EQ(3u, g.load(text));
	EXPECT_FALSE(g.dirty());
	EXPECT_EQ(text, g.serialize());

	unsigned rank, value;
	std::vector<SSpireHistoryRow> rows = g.contributors(CSpireHistory::ListAllTime, 0, -1, May, "e2", rank, value);
	ASSERT_EQ(2u, rows.size());
	EXPECT_EQ("Ann", rows[0].Name);
	EXPECT_EQ(12u, rows[0].Value);
	EXPECT_EQ(2u, rank);
	EXPECT_EQ(9u, value);
	EXPECT_EQ(4u, rows[1].Race);
	EXPECT_EQ(2u, rows[1].Cult);
	rows = g.contributors(CSpireHistory::ListMonth, SpireSideKaravan, b, May, "e1", rank, value);
	ASSERT_EQ(1u, rows.size());
	EXPECT_EQ(7u, rows[0].Value);
	rows = g.points(0, "e3", rank, value);
	ASSERT_EQ(2u, rows.size());
	EXPECT_EQ("Ann", rows[0].Name);
	EXPECT_EQ(2u, rank);
	EXPECT_EQ(15u, value);
	const std::vector<SSpireHistoryEvent> e = g.events(0, -1);
	ASSERT_EQ(2u, e.size());
	EXPECT_EQ(b, e[0].Spire);
	EXPECT_EQ((unsigned)SpireHistTakeoverStarted, e[0].What);
	EXPECT_EQ((unsigned)SpireSideKaravan, e[0].Side);
	EXPECT_EQ(2000u, e[0].Date);
	// the month of the totals is kept: another month counts as 0
	EXPECT_TRUE(g.contributors(CSpireHistory::ListMonth, 0, -1, June, "e1", rank, value).empty());
}

TEST(SpireHistory, ClearEmptiesEverything)
{
	CSpireHistory h;
	h.addBatches("e1", "Ann", 1, 1, 0, SpireSideKami, 5, May);
	h.setPoints("e1", "Ann", 1, 1, 5, 5);
	h.addEvent(0, SpireHistOnline, SpireSideKami, 1);
	h.clearDirty();
	h.clear();
	EXPECT_TRUE(h.dirty());
	EXPECT_EQ(0u, h.personCount());
	EXPECT_EQ(0u, h.eventCount());
	EXPECT_TRUE(contributors(h, CSpireHistory::ListAllTime, 0, -1).empty());
	EXPECT_EQ(std::string("SPIRE_HISTORY 1\n"), h.serialize());
}

TEST(SpireHistory, BadLinesAreSkipped)
{
	const std::string text =
		"SPIRE_HISTORY 1\r\n"
		"B\tspire_imperialdunes\t1\t4\t4\n"			// before any character: skipped
		"P\te1\tAnn\t1\t1\t202605\t10\t0\r\n"
		"B\tspire_imperialdunes\t1\t5\t3\r\n"
		"B\tspire_nowhere\t1\t5\t3\n"					// unknown spire
		"B\tspire_imperialdunes\t7\t5\t3\n"				// no such side
		"B\tspire_imperialdunes\t1\tx\t3\n"				// not a number
		"B\tspire_imperialdunes\t1\n"					// too short
		"B\tspire_imperialdunes\t2\t99999999999\t3\n"	// does not fit
		"P\te2\tBob\t2\n"								// too short: its lines are skipped too
		"B\tspire_imperialdunes\t1\t50\t50\n"
		"garbage\n"
		"\n"
		"E\tspire_imperialdunes\t1\t1\t100\r\n"
		"E\tspire_imperialdunes\t9\t1\t100\n"			// no such event
		"E\tspire_nowhere\t1\t1\t100\n"
		"E\tspire_imperialdunes\t1\t1\n"
		"P\te3\tCy\t3\t3\t202605\t0\t0\n"
		"B\tspire_outlawcanyon\t2\t8\t8\n";
	CSpireHistory h;
	EXPECT_EQ(2u, h.load(text));
	unsigned rank, value;
	const std::vector<SSpireHistoryRow> rows = h.contributors(CSpireHistory::ListAllTime, 0, -1, May, "e3", rank, value);
	ASSERT_EQ(2u, rows.size());
	EXPECT_EQ("Cy", rows[0].Name);
	EXPECT_EQ(8u, rows[0].Value);
	EXPECT_EQ("Ann", rows[1].Name);
	EXPECT_EQ(5u, rows[1].Value);
	EXPECT_EQ(1u, rank);
	EXPECT_EQ(1u, h.eventCount());
	EXPECT_EQ(100u, h.events(0, -1)[0].Date);
	// an empty text and a text of nothing readable give an empty history
	EXPECT_EQ(0u, h.load(""));
	EXPECT_EQ(0u, h.eventCount());
	EXPECT_EQ(0u, h.load("not a history\n\t\t\n"));
}

// the last part of an entity id is the front end of the login: a character is one entry whatever it is
TEST(SpireHistory, AnotherFrontEndIsTheSameCharacter)
{
	const int a = idx("spire_imperialdunes");
	CSpireHistory h;
	h.addBatches("(0x00000000e0:00:00:8f)", "Ann", 1, 1, a, SpireSideKami, 11, May);
	h.addBatches("(0x00000000e0:00:00:90)", "Ann", 1, 1, a, SpireSideKami, 11, May);
	h.addBatches("(0x00000000e1:00:00:90)", "Bob", 1, 1, a, SpireSideKami, 7, May);
	h.setPoints("(0x00000000e0:00:00:8f)", "Ann", 1, 1, 55, 0);
	h.setPoints("(0x00000000e0:00:00:91)", "Ann", 1, 1, 110, 0);
	EXPECT_EQ(2u, h.personCount());
	unsigned rank, value;
	const std::vector<SSpireHistoryRow> rows = h.contributors(CSpireHistory::ListAllTime, 0, -1, May, "(0x00000000e0:00:00:91)", rank, value);
	ASSERT_EQ(2u, rows.size());
	EXPECT_EQ("Ann", rows[0].Name);
	EXPECT_EQ(22u, rows[0].Value);
	EXPECT_EQ(1u, rank);
	EXPECT_EQ(22u, value);
	h.points(0, "(0x00000000e0:00:00:8f)", rank, value);
	EXPECT_EQ(110u, value);
}

// the files of before kept an entry per front end
TEST(SpireHistory, EntriesPerFrontEndOfOldFilesBecomeOne)
{
	const std::string text =
		"SPIRE_HISTORY 1\n"
		"P\t(0x00000000e0:00:00:8f)\tAnn\t4\t1\t202606\t110\t0\n"
		"B\tspire_imperialdunes\t1\t11\t2\n"
		"P\t(0x00000000e0:00:00:90)\tAnn\t4\t1\t202605\t55\t3\n"		// its month is over: only its total of all time counts
		"B\tspire_imperialdunes\t1\t11\t9\n"
		"P\t(0x00000000e0:00:00:91)\tAnn\t4\t1\t0\t110\t0\n"
		"P\t(0x00000000e1:00:00:8f)\tBob\t1\t3\t202605\t5\t0\n"
		"B\tspire_imperialdunes\t1\t3\t3\n"
		"P\t(0x00000000e1:00:00:90)\tBob\t1\t3\t202606\t5\t0\n"		// the later month comes second
		"B\tspire_imperialdunes\t1\t4\t4\n";
	CSpireHistory h;
	EXPECT_EQ(2u, h.load(text));
	for (int pass = 0; pass < 2; ++pass)
	{
		const std::vector<SSpireHistoryRow> all = contributors(h, CSpireHistory::ListAllTime, 0, -1, June);
		ASSERT_EQ(2u, all.size());
		EXPECT_EQ(22u, all[0].Value);
		EXPECT_EQ(7u, all[1].Value);
		const std::vector<SSpireHistoryRow> month = contributors(h, CSpireHistory::ListMonth, 0, -1, June);
		ASSERT_EQ(2u, month.size());
		EXPECT_EQ("Bob", month[0].Name);
		EXPECT_EQ(4u, month[0].Value);
		EXPECT_EQ(2u, month[1].Value);
		unsigned rank, value;
		h.points(SpireSideKami, "(0x00000000e0:00:00:8f)", rank, value);
		EXPECT_EQ(110u, value);
		h.points(SpireSideKaravan, "(0x00000000e0:00:00:8f)", rank, value);
		EXPECT_EQ(3u, value);
		// saved and read again, nothing is added twice
		const std::string saved = h.serialize();
		EXPECT_EQ(2u, h.load(saved));
		EXPECT_EQ(saved, h.serialize());
	}
}

TEST(SpireHistory, TabsAndNewlinesInNamesAreStripped)
{
	CSpireHistory h;
	const int a = idx("imperialdunes");
	h.addBatches("e1", "A\tn\nn\r", 1, 1, a, SpireSideKami, 5, May);
	h.addBatches("e1", "A\tn\nn\r", 1, 1, a, SpireSideKami, 5, May);
	h.setPoints("e2", "B\to\tb", 1, 1, 7, 0);
	CSpireHistory g;
	EXPECT_EQ(2u, g.load(h.serialize()));
	unsigned rank, value;
	std::vector<SSpireHistoryRow> rows = g.contributors(CSpireHistory::ListAllTime, 0, -1, May, "e1", rank, value);
	ASSERT_EQ(1u, rows.size());
	EXPECT_EQ("Ann", rows[0].Name);
	EXPECT_EQ(10u, rows[0].Value);
	rows = g.points(0, "e2", rank, value);
	ASSERT_EQ(1u, rows.size());
	EXPECT_EQ("Bob", rows[0].Name);
	EXPECT_EQ(7u, value);
	// an empty name keeps its empty field
	CSpireHistory k;
	k.addBatches("e9", "", 1, 1, a, SpireSideKami, 1, May);
	CSpireHistory m;
	EXPECT_EQ(1u, m.load(k.serialize()));
	EXPECT_EQ(1u, contributors(m, CSpireHistory::ListAllTime, 0, -1).size());
}
