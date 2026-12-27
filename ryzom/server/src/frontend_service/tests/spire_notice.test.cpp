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

// Classic+ faction spires: the event notices that follow from the state of the spires.

#include <gtest/gtest.h>

#include "../../entities_game_service/spire_notice.h"

namespace /* anonymous */ {

const unsigned T0 = 1800000000;
const uint8 Raised = 4, Takeover = 5;

SSpireSettings testSettings()
{
	SSpireSettings s;
	s.TakeoverLead = 50;
	s.TakeoverStop = 25;
	s.TakeoverHours = 72;
	s.CalmHours = 0;
	return s;
}

std::vector<CEventNotice> noticesOf(const CSpireStore &store, unsigned now)
{
	std::vector<CEventNotice> v;
	SPIRE_NOTICE::collect(store, now, testSettings(), 7200, Raised, Takeover, v);
	return v;
}

/// raises a spire for the Kami
int raise(CSpireStore &store, int skip, unsigned now)
{
	for (int i = 0; i < (int)CSpireStore::NbSpires; ++i)
		if (!store.isOnline(i) && store.isOpen(i, testSettings()) && skip-- == 0)
		{
			EXPECT_EQ(SpireCameOnline, store.add(i, SpireSideKami, store.goal(i, testSettings()), now, testSettings()));
			return i;
		}
	return -1;
}

TEST(SpireNotice, NothingWithoutSpires)
{
	CSpireStore store;
	EXPECT_TRUE(noticesOf(store, T0).empty());
}

TEST(SpireNotice, RaisedForAnHour)
{
	CSpireStore store;
	const int spire = raise(store, 0, T0);
	ASSERT_GE(spire, 0);
	const std::vector<CEventNotice> v = noticesOf(store, T0 + 3599);
	ASSERT_EQ(1u, v.size());
	EXPECT_EQ(Raised, v[0].Type);
	EXPECT_EQ(T0, v[0].Start);
	EXPECT_EQ(T0 + 3600, v[0].End);
	EXPECT_EQ((uint32)(spire + 1) | (SpireSideKami << 8), v[0].Sheet);
	EXPECT_EQ(CSpireStore::def(spire).X * 1000, v[0].X);
	EXPECT_EQ(CSpireStore::def(spire).Y * 1000, v[0].Y);
	EXPECT_TRUE(noticesOf(store, T0 + 3600).empty());
}

TEST(SpireNotice, TakeoverCountsDownAndGoesWhenItStops)
{
	CSpireStore store;
	const SSpireSettings settings = testSettings();
	const int spire = raise(store, 0, T0);
	ASSERT_GE(spire, 0);
	const unsigned kami = store.state(spire).Kami;
	ASSERT_EQ(SpireTakeoverStarted, store.add(spire, SpireSideKaravan, kami + 50, T0 + 10, settings));

	// days before its end there is no icon for it, only the one of the new spire
	const unsigned end = T0 + 10 + 72 * 3600;
	ASSERT_EQ(1u, noticesOf(store, T0 + 10).size());
	EXPECT_EQ(Raised, noticesOf(store, T0 + 10)[0].Type);
	EXPECT_TRUE(noticesOf(store, end - 7201).empty());

	// in the last two hours it counts down, and its start stays the same second
	for (unsigned now = end - 7200; now < end; now += 1234)
	{
		const std::vector<CEventNotice> v = noticesOf(store, now);
		ASSERT_EQ(1u, v.size());
		EXPECT_EQ(Takeover, v[0].Type);
		EXPECT_EQ(end, v[0].Start);
		EXPECT_GT(v[0].End, v[0].Start);
		EXPECT_EQ((uint32)(spire + 1) | (SpireSideKaravan << 8), v[0].Sheet);
	}

	ASSERT_EQ(SpireTakeoverStopped, store.add(spire, SpireSideKami, 40, end - 60, settings));
	EXPECT_TRUE(noticesOf(store, end - 60).empty());
}

TEST(SpireNotice, GoneWhenTheOwnerChanges)
{
	CSpireStore store;
	const SSpireSettings settings = testSettings();
	const int spire = raise(store, 0, T0);
	ASSERT_GE(spire, 0);
	ASSERT_EQ(SpireTakeoverStarted, store.add(spire, SpireSideKaravan, store.state(spire).Kami + 50, T0 + 10, settings));
	ASSERT_TRUE(store.setTakeoverLeft(spire, 5, T0 + 10, settings));
	store.update(T0 + 20, settings);
	ASSERT_EQ((unsigned)SpireSideKaravan, store.state(spire).Owner);
	EXPECT_TRUE(noticesOf(store, T0 + 20).empty());
}

TEST(SpireNotice, LeavesHalfOfTheSlots)
{
	CSpireStore store;
	unsigned raised = 0;
	for (unsigned i = 0; i < 6; ++i)
		if (raise(store, 0, T0 + i) >= 0)
			++raised;
	ASSERT_EQ(6u, raised);
	const std::vector<CEventNotice> v = noticesOf(store, T0 + 10);
	ASSERT_EQ(4u, v.size());
	EXPECT_LE((unsigned)v.size() * 2, (unsigned)CEventNoticeSlots::SlotCount);
	EXPECT_LE(v[0].Start, v[3].Start);
}

} // anonymous namespace
