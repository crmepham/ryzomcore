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

// Classic+ Hall of Fame: a character is one entry whatever the front end that it logged in through.

#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "../../entities_game_service/player_manager/hall_of_fame_store.h"

namespace /* anonymous */ {

const unsigned May = 202605;
const unsigned June = 202606;

SHofMonthly who(const char *eid, const char *name)
{
	SHofMonthly m;
	m.Eid = eid;
	m.Name = name;
	m.Race = 1;
	m.Cult = 1;
	return m;
}

SHofRecord record(const char *eid, unsigned date)
{
	SHofRecord r;
	r.Eid = eid;
	r.Name = "Ann";
	r.Race = 1;
	r.Cult = 1;
	r.Skill = "SCAM";
	r.Level = 100;
	r.Date = date;
	r.Played = date * 10;
	return r;
}

SHofFilter level100()
{
	SHofFilter f;
	f.Level = 100;
	return f;
}

const char *OldFile =
	"HALL_OF_FAME 3\n"
	"(0x00000000e0:00:00:8f)\tAnn\t1\t1\tSCAM\t100\t500\t5000\n"
	"(0x00000000e0:00:00:90)\tAnn\t1\t1\tSCAM\t100\t300\t3000\n"
	"@MONTH\t202605\n"
	"@M\t(0x00000000e0:00:00:8f)\tAnn\t1\t1\t10\t1\t0\t0\t0\t5\n"
	"@M\t(0x00000000e0:00:00:90)\tAnn\t1\t1\t20\t2\t0\t0\t0\t4294967295\n"
	"@M\t(0x00000000e1:00:00:90)\tBob\t1\t1\t25\t0\t0\t0\t0\t0\n";

}

TEST(HallOfFame, KeyOfACharacter)
{
	EXPECT_EQ("(0x00000000e0:00:00:00)", characterKey("(0x00000000e0:00:00:8f)"));
	EXPECT_EQ("(0x00000000e0:00:00:00)", characterKey("(0x00000000e0:00:00:00)"));
	EXPECT_NE(characterKey("(0x00000000e0:00:00:8f)"), characterKey("(0x00000000e1:00:00:8f)"));
	EXPECT_EQ("A14", characterKey("A14"));
	EXPECT_EQ("fake:a:b:c:d", characterKey("fake:a:b:c:d"));
	EXPECT_EQ("(a:b)", characterKey("(a:b)"));
	EXPECT_EQ("", characterKey(""));
}

TEST(HallOfFame, MonthlyTotalsOfTwoFrontEndsAreAddedUp)
{
	CHallOfFameStore s;
	EXPECT_TRUE(s.addMonthly(who("(0x00000000e0:00:00:8f)", "Ann"), HofMonthProgress, 10, May));
	EXPECT_TRUE(s.addMonthly(who("(0x00000000e0:00:00:90)", "Ann"), HofMonthProgress, 20, May));
	EXPECT_EQ(1u, s.monthlyCount());
	unsigned rank, value;
	EXPECT_EQ(1u, s.queryMonthly(HofMonthProgress, 0, 0, "(0x00000000e0:00:00:91)", rank, value).size());
	EXPECT_EQ(1u, rank);
	EXPECT_EQ(30u, value);
	EXPECT_EQ(1u, s.remove("(0x00000000e0:00:00:91)"));
	EXPECT_EQ(0u, s.monthlyCount());
}

TEST(HallOfFame, AMilestoneIsKeptOnceAtItsFirstDate)
{
	CHallOfFameStore s;
	EXPECT_TRUE(s.add(record("(0x00000000e0:00:00:8f)", 300)));
	EXPECT_FALSE(s.add(record("(0x00000000e0:00:00:90)", 500)));
	EXPECT_TRUE(s.add(record("(0x00000000e0:00:00:91)", 200)));
	const std::vector<SHofRecord> rows = s.query(level100());
	ASSERT_EQ(1u, rows.size());
	EXPECT_EQ(200u, rows[0].Date);
	EXPECT_EQ(2000u, rows[0].Played);
}

TEST(HallOfFame, EntriesPerFrontEndOfOldFilesBecomeOne)
{
	CHallOfFameStore s;
	// counted before the file arrived
	s.addMonthly(who("(0x00000000e0:00:00:91)", "Ann"), HofMonthProgress, 3, May);
	s.load(OldFile);
	EXPECT_EQ(2u, s.monthlyCount());
	unsigned rank, value;
	const std::vector<SHofMonthly> rows = s.queryMonthly(HofMonthProgress, 0, 0, "(0x00000000e0:00:00:8f)", rank, value);
	ASSERT_EQ(2u, rows.size());
	EXPECT_EQ("Ann", rows[0].Name);
	EXPECT_EQ(33u, value);
	s.queryMonthly(HofMonthFameAll, 0, 0, "(0x00000000e0:00:00:8f)", rank, value);
	EXPECT_EQ(0xffffffffu, value);
	const std::vector<SHofRecord> records = s.query(level100());
	ASSERT_EQ(1u, records.size());
	EXPECT_EQ(300u, records[0].Date);
	// saved and read again, nothing is added twice
	CHallOfFameStore again;
	again.load(s.serialize());
	EXPECT_EQ(s.serialize(), again.serialize());
}

TEST(HallOfFame, TheChampionsAreOfTheAddedUpTotals)
{
	CHallOfFameStore s;
	s.load(OldFile);
	s.rollover(June);
	const std::vector<SHofChampion> c = s.champions(May, HofMonthProgress);
	ASSERT_EQ(2u, c.size());
	EXPECT_EQ("Ann", c[0].Name);
	EXPECT_EQ(30u, c[0].Value);
	EXPECT_EQ("Bob", c[1].Name);
}
