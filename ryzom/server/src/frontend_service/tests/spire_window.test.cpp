// Classic+ faction spires: what the Spires window shows (spire_window.h).

#include <gtest/gtest.h>

#include <string>

#include "../../entities_game_service/spire_window.h"

namespace /* anonymous */ {

const unsigned Day = (unsigned)CSpireStore::SecondsPerDay;

TEST(SpireWindow, SecondsLeft)
{
	EXPECT_EQ(SPIRE_WINDOW::secondsLeft(100 * Day), Day);
	EXPECT_EQ(SPIRE_WINDOW::secondsLeft(100 * Day + 1), Day - 1);
	EXPECT_EQ(SPIRE_WINDOW::secondsLeft(101 * Day - 1), 1u);
	EXPECT_EQ(SPIRE_WINDOW::secondsLeft(101 * Day), Day);
}

TEST(SpireWindow, Clamp)
{
	EXPECT_EQ(SPIRE_WINDOW::clampInt(-3, 0, 255), 0);
	EXPECT_EQ(SPIRE_WINDOW::clampInt(300, 0, 255), 255);
	EXPECT_EQ(SPIRE_WINDOW::clampInt(7, 0, 255), 7);
	EXPECT_EQ(SPIRE_WINDOW::clampInt(1LL << 40, 0, 0xffff), 0xffff);
}

TEST(SpireWindow, FillClampsAndCopies)
{
	CSpireStore st;
	SPIRE_WINDOW::SInput in;
	in.Active = true;
	in.Settings.GoalCapital = 70000;
	in.Settings.GoalLinked = 0;	// not sane: falls back to the default
	in.Bonus = 1000;
	in.BatchSize = 0;
	in.MinQuality = -5;
	in.Side = SpireSideKaravan;
	in.BatchesLeft = 100000;
	in.Now = 100 * Day + 10;
	CSpireListMsg m;
	SPIRE_WINDOW::fill(m, st, in);
	EXPECT_TRUE(m.Active);
	EXPECT_EQ(m.GoalCapital, 0xffff);
	EXPECT_EQ(m.GoalLinked, SSpireSettings().GoalLinked);
	EXPECT_EQ(m.BonusPercent, 255);
	EXPECT_EQ(m.BatchSize, 1);
	EXPECT_EQ(m.MinQuality, 0);
	EXPECT_EQ(m.Side, (uint8)SpireSideKaravan);
	EXPECT_EQ(m.BatchesLeft, 0xffff);
	EXPECT_EQ(m.SecondsLeft, Day - 10);
	ASSERT_EQ(m.Spires.size(), (size_t)39);
	EXPECT_EQ(m.Spires[0].Stage, (uint8)SpireOpen);
	EXPECT_EQ(m.Spires[4].Stage, (uint8)SpireClosed);
}

TEST(SpireWindow, InactiveHasNoBatches)
{
	CSpireStore st;
	st.setOwner(0, SpireSideKami, Day * 100);
	SPIRE_WINDOW::SInput in;
	in.Active = false;
	in.BatchesLeft = 9;
	in.Side = 7;	// not a side
	in.Now = 100 * Day;
	CSpireListMsg m;
	SPIRE_WINDOW::fill(m, st, in);
	EXPECT_FALSE(m.Active);
	EXPECT_EQ(m.BatchesLeft, 0);
	EXPECT_EQ(m.Side, 0);
	EXPECT_EQ(m.Spires[0].Stage, (uint8)SpireOnline);
	EXPECT_EQ(m.Spires[0].Owner, (uint8)SpireSideKami);
	EXPECT_EQ(m.Spires[1].Owner, (uint8)SpireSideNone);
}

TEST(SpireWindow, ComponentsChangeWithTheDay)
{
	CSpireStore st;
	SPIRE_WINDOW::SInput in;
	in.Now = 200 * Day + 5;
	CSpireListMsg a, b;
	SPIRE_WINDOW::fill(a, st, in);
	in.Now += Day;
	SPIRE_WINDOW::fill(b, st, in);
	for (int land = 0; land < 5; ++land)
	{
		EXPECT_EQ(a.Components[land], SPIRE_HANDIN::componentOfDay(200, land) + 1);
		EXPECT_EQ(a.NextComponents[land], SPIRE_HANDIN::componentOfDay(201, land) + 1);
		EXPECT_EQ(a.NextComponents[land], b.Components[land]);
		EXPECT_NE(a.Components[land], b.Components[land]);
	}
}

TEST(SpireWindow, TakeoverFields)
{
	SSpireSettings set;
	CSpireStore st;
	const unsigned t0 = 100 * Day;
	st.add(0, SpireSideKami, 100, t0, set);
	st.add(0, SpireSideKaravan, 50, t0, set);	// online, Kami own it, calm starts at t0
	SPIRE_WINDOW::SInput in;
	in.Settings = set;
	in.Now = t0 + 1000;
	CSpireListMsg m;
	SPIRE_WINDOW::fill(m, st, in);
	EXPECT_EQ(m.TakeoverLead, (uint16)set.TakeoverLead);
	EXPECT_EQ(m.TakeoverStop, (uint16)set.TakeoverStop);
	EXPECT_EQ(m.Spires[0].TakeoverLeft, 0u);
	EXPECT_EQ(m.Spires[0].CalmLeft, (uint32_t)(set.CalmHours * 3600 - 1000));
	EXPECT_EQ(m.Spires[1].CalmLeft, 0u);	// not online
	EXPECT_EQ(m.Spires[1].TakeoverLeft, 0u);

	// a takeover running: at least 1 second, and the calm is over
	in.Now = t0 + set.CalmHours * 3600;
	st.add(0, SpireSideKaravan, (unsigned)set.TakeoverLead + 50, in.Now, set);
	ASSERT_TRUE(st.takeoverRunning(0));
	SPIRE_WINDOW::fill(m, st, in);
	EXPECT_EQ(m.Spires[0].TakeoverLeft, (uint32_t)(set.TakeoverHours * 3600));
	EXPECT_EQ(m.Spires[0].CalmLeft, 0u);
	in.Now += set.TakeoverHours * 3600 - 1;
	SPIRE_WINDOW::fill(m, st, in);
	EXPECT_EQ(m.Spires[0].TakeoverLeft, 1u);
	in.Now += 5;	// not evaluated yet: still 1
	SPIRE_WINDOW::fill(m, st, in);
	EXPECT_EQ(m.Spires[0].TakeoverLeft, 1u);

	// the lead is clamped to the field
	in.Settings.TakeoverLead = 2000000;
	SPIRE_WINDOW::fill(m, st, in);
	EXPECT_EQ(m.TakeoverLead, 0xffff);
}

TEST(SpireWindow, LinkFields)
{
	CSpireStore st;
	SPIRE_WINDOW::SInput in;
	CSpireListMsg m;
	SPIRE_WINDOW::fill(m, st, in);
	EXPECT_EQ(m.LinkPercent, 10);
	EXPECT_EQ(m.LinkMaxPercent, 30);
	in.Settings.LinkPercent = 25;
	in.Settings.LinkMaxPercent = 70;
	SPIRE_WINDOW::fill(m, st, in);
	EXPECT_EQ(m.LinkPercent, 25);
	EXPECT_EQ(m.LinkMaxPercent, 70);
	in.Settings.LinkPercent = 1000;	// made sane: 100
	in.Settings.LinkMaxPercent = -3;	// 0
	SPIRE_WINDOW::fill(m, st, in);
	EXPECT_EQ(m.LinkPercent, 100);
	EXPECT_EQ(m.LinkMaxPercent, 0);
}

// what stands in the world follows the stage and the owner
TEST(SpireWindow, World)
{
	EXPECT_EQ(spireWorldOf(SpireLater, 0), (unsigned)SpireWorldClosed);
	EXPECT_EQ(spireWorldOf(SpireClosed, 0), (unsigned)SpireWorldClosed);
	EXPECT_EQ(spireWorldOf(SpireOpen, 0), (unsigned)SpireWorldReady);
	EXPECT_EQ(spireWorldOf(SpireOnline, SpireSideKami), (unsigned)SpireWorldKami);
	EXPECT_EQ(spireWorldOf(SpireOnline, SpireSideKaravan), (unsigned)SpireWorldKaravan);
	EXPECT_EQ(spireWorldOf(SpireOnline, 0), (unsigned)SpireWorldNothing);
}

TEST(SpireWindow, WorldMessage)
{
	CSpireWorldMsg a, b;
	for (unsigned i = 0; i < NbSpireDefs; ++i)
		a.What[i] = (uint8)(i % (SpireWorldClosed + 1));
	EXPECT_FALSE(a == b);
	NLMISC::CBitMemStream out;
	a.serial(out);
	NLMISC::CBitMemStream in(true);
	in.fill(out.buffer(), out.length());
	b.serial(in);
	EXPECT_TRUE(a == b);
}

}
