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

// Classic+ event notices: the slots of entities_game_service/event_notice_slots.h.

#include <gtest/gtest.h>

#include "../../entities_game_service/event_notice_slots.h"

namespace /* anonymous */ {

CEventNotice notice(const char *key, uint32 start, uint8 source = 1)
{
	CEventNotice n;
	n.Source = source;
	n.Key = key;
	n.Type = 1;
	n.Start = start;
	n.End = start + 100;
	return n;
}

TEST(EventNoticeSlots, SoonestFirst)
{
	CEventNoticeSlots slots;
	std::vector<CEventNotice> current;
	current.push_back(notice("late", 300));
	current.push_back(notice("soon", 100));
	current.push_back(notice("middle", 200));
	slots.update(current);
	EXPECT_EQ("soon", slots.slot(0).Key);
	EXPECT_EQ("middle", slots.slot(1).Key);
	EXPECT_EQ("late", slots.slot(2).Key);
	EXPECT_EQ(0, slots.slot(3).Type);
}

TEST(EventNoticeSlots, KeepsItsSlot)
{
	CEventNoticeSlots slots;
	std::vector<CEventNotice> current;
	current.push_back(notice("a", 100));
	current.push_back(notice("b", 200));
	slots.update(current);

	// b moves its start, a sooner event comes, the same key of another source is another event
	current[1].Start = 50;
	current.push_back(notice("c", 10));
	current.push_back(notice("a", 20, 2));
	slots.update(current);
	EXPECT_EQ("a", slots.slot(0).Key);
	EXPECT_EQ("b", slots.slot(1).Key);
	EXPECT_EQ(50u, slots.slot(1).Start);
	EXPECT_EQ("c", slots.slot(2).Key);
	EXPECT_EQ(2, slots.slot(3).Source);
}

TEST(EventNoticeSlots, FreesAndFillsAgain)
{
	CEventNoticeSlots slots;
	std::vector<CEventNotice> current;
	current.push_back(notice("a", 100));
	current.push_back(notice("b", 200));
	slots.update(current);

	current.erase(current.begin());
	slots.update(current);
	EXPECT_EQ(0, slots.slot(0).Type);
	EXPECT_EQ("b", slots.slot(1).Key);

	current.push_back(notice("c", 300));
	slots.update(current);
	EXPECT_EQ("c", slots.slot(0).Key);

	slots.update(std::vector<CEventNotice>());
	for (uint s = 0; s < CEventNoticeSlots::SlotCount; ++s)
		EXPECT_EQ(0, slots.slot(s).Type);
}

TEST(EventNoticeSlots, TheRestWaits)
{
	CEventNoticeSlots slots;
	std::vector<CEventNotice> current;
	const char *keys[] = { "0", "1", "2", "3", "4", "5", "6", "7", "8", "9" };
	for (uint i = 0; i < 10; ++i)
		current.push_back(notice(keys[i], 100 + i));
	slots.update(current);
	for (uint s = 0; s < CEventNoticeSlots::SlotCount; ++s)
		EXPECT_EQ(keys[s], slots.slot(s).Key);

	// a sooner one does not push an announced one out
	current.push_back(notice("sooner", 1));
	slots.update(current);
	EXPECT_EQ("0", slots.slot(0).Key);

	// it takes the first slot that comes free
	current.erase(current.begin() + 3);
	slots.update(current);
	EXPECT_EQ("sooner", slots.slot(3).Key);
}

TEST(EventNoticeSlots, KeepStart)
{
	// under way: the first start stays
	EXPECT_EQ(100u, CEventNoticeSlots::keepStart(100, 103, 500));
	// to come: the new one
	EXPECT_EQ(900u, CEventNoticeSlots::keepStart(100, 900, 500));
	EXPECT_EQ(950u, CEventNoticeSlots::keepStart(900, 950, 500));
	EXPECT_EQ(103u, CEventNoticeSlots::keepStart(0, 103, 500));
}

} // anonymous namespace
