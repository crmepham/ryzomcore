// Classic+ faction spires: keeping the Spires windows up to date (spire_sync.h), the messages and the pass over the bonuses (spire_bonus.h).

#include <gtest/gtest.h>

#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

#include "../../entities_game_service/spire_sync.h"
#include "../../entities_game_service/spire_bonus.h"
#include "game_share/spire_client_state.h"

using namespace SPIRE_SYNC;

namespace /* anonymous */ {

const unsigned Day = (unsigned)CSpireStore::SecondsPerDay;
const unsigned T0 = 100 * Day + 5;


SGlobals globalsAt(unsigned now, bool active = true)
{
	SGlobals g;
	g.Active = active;
	g.Bonus = 2;
	g.BatchSize = 50;
	g.MinQuality = 50;
	g.Day = now / Day;
	return g;
}

// the whole sync in one place: a store, the sync, the time
struct SRig
{
	SRig() : Sync(1000), Now(T0), NowMs(5000000) {}

	// brings the sync up to date at the current time (the gap between two looks is a second)
	bool look() { return Sync.refresh(Store, globalsAt(Now), Now, NowMs); }
	void pass(unsigned seconds) { Now += seconds; NowMs += (int64_t)seconds * 1000; }

	CSpireStore Store;
	CSpireSync Sync;
	unsigned Now;
	int64_t NowMs;
};

template<class T>
std::vector<uint8_t> bytesOf(T &msg)
{
	NLMISC::CBitMemStream out(false);
	msg.serial(out);
	return std::vector<uint8_t>(out.buffer(), out.buffer() + out.length());
}

template<class T>
void readBytes(T &msg, const std::vector<uint8_t> &bytes)
{
	NLMISC::CBitMemStream in(true);
	if (!bytes.empty())
		in.fill(&bytes[0], (uint32)bytes.size());
	msg.serial(in);
}

//-----------------------------------------------------------------------------
// the messages

TEST(SpireSync, ListRoundTripAndSize)
{
	SRig r;
	r.look();
	CSpireListMsg m;
	r.Sync.fillList(m, SpireSideKaravan, 7, r.Now);
	EXPECT_EQ(m.Version, r.Sync.version());
	EXPECT_EQ(m.Side, (uint8_t)SpireSideKaravan);
	EXPECT_EQ(m.BatchesLeft, 7);
	std::vector<uint8_t> bytes = bytesOf(m);
	CSpireListMsg back;
	readBytes(back, bytes);
	EXPECT_EQ(back.Version, m.Version);
	EXPECT_EQ(back.Spires.size(), (size_t)39);
	EXPECT_EQ(back.SecondsLeft, m.SecondsLeft);
	for (int i = 0; i < 5; ++i)
		EXPECT_EQ(back.Components[i], m.Components[i]);
	std::printf("[ SIZE ] list with nothing built: %u bytes\n", (unsigned)bytes.size());

	// 12 online
	SRig r12;
	for (int i = 0; i < 12; ++i)
		r12.Store.setOwner(i, i % 2 ? SpireSideKami : SpireSideKaravan, T0);
	r12.look();
	r12.Sync.fillList(m, 1, 5, r12.Now);
	bytes = bytesOf(m);
	std::printf("[ SIZE ] list with 12 online: %u bytes\n", (unsigned)bytes.size());
	readBytes(back, bytes);
	for (int i = 0; i < 39; ++i)
		EXPECT_TRUE(back.Spires[i] == m.Spires[i]) << i;

	// 39 online, with totals, all with a takeover running
	SRig r39;
	r39.Store = CSpireStore();
	SSpireSettings set;
	for (int i = 0; i < 39; ++i)
		r39.Store.setOwner(i, SpireSideKami, T0 - 4 * Day);
	for (int i = 0; i < 39; ++i)
		r39.Store.add(i, SpireSideKaravan, 1000 + i, T0 - 3 * Day, set);
	for (int i = 0; i < 39; ++i)
		r39.Store.update(T0 - 3 * Day + 1, set);
	// the calm is over and the lead is there: they run
	r39.Store.update(T0, set);
	r39.Store.update(T0 + 10, set);
	r39.look();
	r39.Sync.fillList(m, 2, 3, r39.Now);
	unsigned running = 0;
	for (int i = 0; i < 39; ++i)
		running += m.Spires[i].TakeoverLeft != 0 ? 1 : 0;
	EXPECT_EQ(running, 39u);
	bytes = bytesOf(m);
	std::printf("[ SIZE ] list with 39 online and 39 takeovers: %u bytes\n", (unsigned)bytes.size());
	readBytes(back, bytes);
	for (int i = 0; i < 39; ++i)
		EXPECT_TRUE(back.Spires[i] == m.Spires[i]) << i;
}

TEST(SpireSync, UpdateAndSelfRoundTripAndSize)
{
	SRig r;
	r.look();
	r.Sync.take();
	r.Store.add(3, SpireSideKami, 7, r.Now, SSpireSettings());	// a hand-in at a spire being built: one spire changes
	r.pass(2);
	ASSERT_TRUE(r.look());
	const SPublished p = r.Sync.take();
	CSpireUpdateMsg u;
	r.Sync.fillUpdate(u, p, r.Now);
	ASSERT_EQ(u.Changes.size(), 1u);
	EXPECT_EQ(u.Changes[0].Index, 3);
	EXPECT_EQ(u.Changes[0].State.Kami, 7u);
	EXPECT_EQ(u.From, p.From);
	EXPECT_EQ(u.To, r.Sync.version());
	const std::vector<uint8_t> bytes = bytesOf(u);
	std::printf("[ SIZE ] update of 1 spire: %u bytes\n", (unsigned)bytes.size());
	CSpireUpdateMsg back;
	readBytes(back, bytes);
	ASSERT_EQ(back.Changes.size(), 1u);
	EXPECT_TRUE(back.Changes[0].State == u.Changes[0].State);
	EXPECT_EQ(back.Changes[0].State.Stage, (uint8_t)SpireOpen);

	// a spire that comes online opens its neighbours: they are in the same update
	r.Store.setOwner(3, SpireSideKami, r.Now);
	r.pass(2);
	ASSERT_TRUE(r.look());
	r.Sync.fillUpdate(u, r.Sync.take(), r.Now);
	EXPECT_GE(u.Changes.size(), 2u);
	EXPECT_EQ(u.Changes[0].State.Stage, (uint8_t)SpireOnline);

	CSpireSelfMsg self;
	self.Side = 2;
	self.BatchesLeft = 9;
	const std::vector<uint8_t> sb = bytesOf(self);
	std::printf("[ SIZE ] self: %u bytes\n", (unsigned)sb.size());
	CSpireSelfMsg sback;
	readBytes(sback, sb);
	EXPECT_EQ(sback.Side, 2);
	EXPECT_EQ(sback.BatchesLeft, 9);
}

TEST(SpireSync, DamagedMessagesThrowAndNeverFillMemory)
{
	SRig r;
	r.look();
	CSpireListMsg m;
	r.Sync.fillList(m, 1, 1, r.Now);
	const std::vector<uint8_t> good = bytesOf(m);
	// every cut short copy is refused
	for (size_t n = 0; n < good.size(); ++n)
	{
		std::vector<uint8_t> cut(good.begin(), good.begin() + n);
		CSpireListMsg x;
		EXPECT_THROW(readBytes(x, cut), NLMISC::EStream) << n;
	}
	// every flipped byte either reads or throws, never anything else
	for (size_t n = 0; n < good.size(); ++n)
	{
		for (int bit = 0; bit < 8; ++bit)
		{
			std::vector<uint8_t> bad = good;
			bad[n] = (uint8_t)(bad[n] ^ (1 << bit));
			CSpireListMsg x;
			try { readBytes(x, bad); EXPECT_EQ(x.Spires.size(), (size_t)39); }
			catch (const NLMISC::EStream &) {}
		}
	}
	// a list of another size, an unknown owner, bit 7, an unknown side
	{
		CSpireListMsg x = m;
		x.Spires.resize(40);
		CSpireListMsg y;
		EXPECT_THROW(readBytes(y, bytesOf(x)), NLMISC::EInvalidDataStream);
		x = m;
		x.Spires.resize(3);
		EXPECT_THROW(readBytes(y, bytesOf(x)), NLMISC::EInvalidDataStream);
		x = m;
		x.Spires[5].Owner = 3;
		EXPECT_THROW(readBytes(y, bytesOf(x)), NLMISC::EInvalidDataStream);
		x = m;
		x.Side = 3;
		EXPECT_THROW(readBytes(y, bytesOf(x)), NLMISC::EInvalidDataStream);
	}
	// an update with an index out of range or too many changes
	{
		CSpireUpdateMsg u, v;
		u.From = 1;
		u.To = 2;
		u.Changes.push_back(CSpireUpdateMsg::SChange(39, CSpireListMsg::SSpire()));
		EXPECT_THROW(readBytes(v, bytesOf(u)), NLMISC::EInvalidDataStream);
		u.Changes.assign(40, CSpireUpdateMsg::SChange(1, CSpireListMsg::SSpire()));
		EXPECT_THROW(readBytes(v, bytesOf(u)), NLMISC::EInvalidDataStream);
		u.Changes.assign(39, CSpireUpdateMsg::SChange(1, CSpireListMsg::SSpire()));
		EXPECT_NO_THROW(readBytes(v, bytesOf(u)));
	}
	// garbage of every size
	for (unsigned seed = 1; seed < 300; ++seed)
	{
		std::vector<uint8_t> junk(seed % 90);
		unsigned x = seed * 2654435761u;
		for (size_t i = 0; i < junk.size(); ++i)
		{
			x = x * 1664525u + 1013904223u;
			junk[i] = (uint8_t)(x >> 24);
		}
		CSpireListMsg a;
		CSpireUpdateMsg b;
		CSpireSelfMsg c;
		try { readBytes(a, junk); } catch (const NLMISC::EStream &) {}
		try { readBytes(b, junk); } catch (const NLMISC::EStream &) {}
		try { readBytes(c, junk); } catch (const NLMISC::EStream &) {}
	}
}

//-----------------------------------------------------------------------------
// the versions

TEST(SpireSync, VersionOnlyForRealChanges)
{
	SRig r;
	EXPECT_TRUE(r.look());	// the first look
	const uint32_t v0 = r.Sync.version();
	EXPECT_FALSE(r.Sync.published().Any == false);	// the first look is a change
	r.Sync.take();
	r.pass(2);
	EXPECT_FALSE(r.look());
	r.pass(5);
	EXPECT_FALSE(r.look());
	EXPECT_EQ(r.Sync.version(), v0);
	// time passing without a change in what is shown (the store was touched, the shown state is the same)
	r.Store.resetAll();	// nothing was there: the revision is up, the state the same
	r.pass(2);
	EXPECT_FALSE(r.look());
	EXPECT_EQ(r.Sync.version(), v0);
	// a real change
	r.Store.add(0, SpireSideKami, 5, r.Now, SSpireSettings());
	r.pass(2);
	EXPECT_TRUE(r.look());
	EXPECT_EQ(r.Sync.version(), v0 + 1);
	const SPublished p = r.Sync.take();
	EXPECT_TRUE(p.Any);
	EXPECT_FALSE(p.Full);
	EXPECT_EQ(p.From, v0);
	EXPECT_EQ(p.To, v0 + 1);
	EXPECT_TRUE(p.Changed[0]);
	EXPECT_FALSE(p.Changed[1]);
	EXPECT_FALSE(r.Sync.published().Any);
}

TEST(SpireSync, AtMostOneVersionPerSecondAndChangesPileUp)
{
	SRig r;
	r.look();
	r.Sync.take();
	const uint32_t v0 = r.Sync.version();
	r.pass(2);
	r.Store.add(0, SpireSideKami, 5, r.Now, SSpireSettings());
	EXPECT_TRUE(r.look());
	r.Store.add(1, SpireSideKami, 5, r.Now, SSpireSettings());
	EXPECT_FALSE(r.look());	// the same second: later
	r.NowMs += 400;
	EXPECT_FALSE(r.look());
	r.NowMs += 700;
	EXPECT_TRUE(r.look());
	EXPECT_EQ(r.Sync.version(), v0 + 2);
	const SPublished p = r.Sync.take();	// not taken in between: both are in it
	EXPECT_EQ(p.From, v0);
	EXPECT_EQ(p.To, v0 + 2);
	EXPECT_TRUE(p.Changed[0]);
	EXPECT_TRUE(p.Changed[1]);
}

TEST(SpireSync, SettingsAndDayMakeAFullList)
{
	SRig r;
	r.look();
	r.Sync.take();
	r.pass(2);
	SGlobals g = globalsAt(r.Now);
	g.Settings.GoalCapital = 99;
	EXPECT_TRUE(r.Sync.refresh(r.Store, g, r.Now, r.NowMs));
	SPublished p = r.Sync.take();
	EXPECT_TRUE(p.Full);
	CSpireListMsg m;
	r.Sync.fillList(m, 0, 0, r.Now);
	EXPECT_EQ(m.GoalCapital, 99);
	// the day
	r.pass(Day);
	EXPECT_TRUE(r.Sync.refresh(r.Store, globalsAt(r.Now), r.Now, r.NowMs));
	p = r.Sync.take();
	EXPECT_TRUE(p.Full);
	// the components of the new day
	CSpireListMsg n;
	r.Sync.fillList(n, 0, 0, r.Now);
	EXPECT_NE(m.Components[0], n.Components[0]);
	// Active: a setting too
	r.pass(2);
	g = globalsAt(r.Now, false);
	EXPECT_TRUE(r.Sync.refresh(r.Store, g, r.Now, r.NowMs));
	EXPECT_TRUE(r.Sync.take().Full);
	r.Sync.fillList(n, 1, 9, r.Now);
	EXPECT_FALSE(n.Active);
	EXPECT_EQ(n.BatchesLeft, 0);	// none while it is off
}

TEST(SpireSync, SecondsAreCountedFromTheSendNotFromTheVersion)
{
	SRig r;
	r.Store.setOwner(0, SpireSideKami, r.Now);
	r.look();
	CSpireListMsg a, b;
	r.Sync.fillList(a, 0, 0, r.Now);
	r.Sync.fillList(b, 0, 0, r.Now + 100);
	EXPECT_EQ(a.SecondsLeft, b.SecondsLeft + 100);
	EXPECT_EQ(a.Spires[0].CalmLeft, b.Spires[0].CalmLeft + 100);
	EXPECT_EQ(a.Spires[0].CalmLeft, (uint32_t)(72 * 3600));
	// past the end of the calm
	r.Sync.fillList(b, 0, 0, r.Now + 72 * 3600 + 5);
	EXPECT_EQ(b.Spires[0].CalmLeft, 0u);
}

TEST(SpireSync, FirstVersionNeverRepeats)
{
	// a run that starts later has a first version above any that an earlier run could have reached (at most one a second, starting at twice the clock)
	const uint32_t first = 2 * 1000000u;
	CSpireSync a(first);
	CSpireSync b(2 * (1000000u + 50));
	EXPECT_GT(b.version(), first + 49);
	CSpireSync zero(0);
	EXPECT_NE(zero.version(), 0u);
}

//-----------------------------------------------------------------------------
// the watchers

struct SPersonals
{
	SPersonals() : Gone(false), Side(1), Batches(5) {}
	bool get(uint64_t, uint8_t &side, uint16_t &batches) { if (Gone) return false; side = Side; batches = Batches; return true; }
	bool Gone;
	uint8_t Side;
	uint16_t Batches;
};

struct SWatchRig : SRig
{
	SWatchRig() { look(); Sync.take(); }

	std::vector<SAction> flush(SPersonals &p)
	{
		std::vector<SAction> actions;
		W.flush(NowMs, Now, [&p](uint64_t k, uint8_t &s, uint16_t &b) { return p.get(k, s, b); },
			[this]() { look(); return Sync.take(); }, actions);
		return actions;
	}
	bool request(uint64_t key, uint32_t held, const SPersonals &p, SAction &a)
	{
		look();
		return W.request(key, held, Sync.version(), Now, NowMs, p.Side, p.Batches, a);
	}
	CSpireWatchers W;
};

TEST(SpireWatchers, FirstRequestGetsTheListOrOnlyItsPersonalFields)
{
	SWatchRig r;
	SPersonals p;
	SAction a;
	// no version held: the list
	ASSERT_TRUE(r.request(1, 0, p, a));
	EXPECT_EQ(a.Kind, KindFull);
	EXPECT_EQ(a.Side, 1);
	EXPECT_EQ(a.Batches, 5);
	// another window with the current version: only what is personal (it never got it from this watching)
	ASSERT_TRUE(r.request(2, r.Sync.version(), p, a));
	EXPECT_EQ(a.Kind, KindSelf);
	// an old version: the list
	ASSERT_TRUE(r.request(3, r.Sync.version() - 1, p, a));
	EXPECT_EQ(a.Kind, KindFull);
	EXPECT_EQ(r.W.size(), 3u);
	// asking again a second later with everything current: nothing
	r.pass(31);
	EXPECT_FALSE(r.request(1, r.Sync.version(), p, a));
	// ... but a changed personal field comes at once
	p.Batches = 4;
	r.pass(31);
	ASSERT_TRUE(r.request(1, r.Sync.version(), p, a));
	EXPECT_EQ(a.Kind, KindSelf);
	EXPECT_EQ(a.Batches, 4);
}

TEST(SpireWatchers, ARequestThatComesTooSoonIsAnsweredByTheNextFlush)
{
	SWatchRig r;
	SPersonals p;
	SAction a;
	ASSERT_TRUE(r.request(1, 0, p, a));	// open
	r.W.remove(1);						// closed
	ASSERT_TRUE(r.request(1, 0, p, a));	// opened again at once: a new watcher, the first request counts
	// a second request within the second, for a version the server does not have: refused now, kept
	r.NowMs += 300;
	EXPECT_FALSE(r.request(1, 12345, p, a));
	ASSERT_TRUE(r.W.find(1) != NULL);
	EXPECT_TRUE(r.W.find(1)->Pending);
	r.NowMs += 800;
	r.Now += 1;
	std::vector<SAction> actions = r.flush(p);
	ASSERT_EQ(actions.size(), 1u);
	EXPECT_EQ(actions[0].Key, 1u);
	EXPECT_EQ(actions[0].Kind, KindFull);
	EXPECT_FALSE(r.W.find(1)->Pending);
	// a pending request with a current version and unchanged personals needs nothing
	r.NowMs += 100;
	r.request(1, r.Sync.version(), p, a);
	r.NowMs += 1200;
	r.Now += 2;
	EXPECT_TRUE(r.flush(p).empty());
}

// Closing and opening the window again and again must not get more than one list a second out of the server
TEST(SpireWatchers, ClosingAndOpeningDoesNotGetRoundTheGap)
{
	SWatchRig r;
	SPersonals p;
	SAction a;
	unsigned sent = 0;
	for (unsigned second = 0; second < 5; ++second)
	{
		for (unsigned k = 0; k < 100; ++k)
		{
			sent += r.request(1, 0, p, a) ? 1 : 0;
			r.W.close(1, r.Now);
			r.NowMs += 10;
		}
		r.Now += 1;
	}
	EXPECT_EQ(sent, 5u);
	EXPECT_EQ(r.W.watching(), 0u);
	// closed: nothing is sent for a change, and the entry goes by itself
	r.Store.setOwner(0, SpireSideKami, r.Now);
	EXPECT_TRUE(r.flush(p).empty());
	r.pass(3);
	EXPECT_TRUE(r.flush(p).empty());
	EXPECT_TRUE(r.W.empty());
	// opened again a moment after closing: the request that was held back is answered by the next flush
	ASSERT_TRUE(r.request(1, 0, p, a));
	r.W.close(1, r.Now);
	EXPECT_FALSE(r.request(1, 0, p, a));
	EXPECT_EQ(r.W.watching(), 1u);
	r.pass(1);
	const std::vector<SAction> actions = r.flush(p);
	ASSERT_EQ(actions.size(), 1u);
	EXPECT_EQ(actions[0].Kind, KindFull);
}

TEST(SpireWatchers, ChangesAreCoalescedAndSentOnceAWatcherHoldingTheVersion)
{
	SWatchRig r;
	SPersonals p;
	SAction a;
	for (uint64_t k = 1; k <= 50; ++k)
	{
		r.NowMs += 1;
		ASSERT_TRUE(r.request(k, 0, p, a));
	}
	r.pass(2);
	r.Store.add(0, SpireSideKami, 3, r.Now, SSpireSettings());
	r.Store.add(7, SpireSideKaravan, 4, r.Now, SSpireSettings());
	std::vector<SAction> actions = r.flush(p);
	ASSERT_EQ(actions.size(), 50u);
	for (size_t i = 0; i < actions.size(); ++i)
		EXPECT_EQ(actions[i].Kind, KindUpdate);
	CSpireUpdateMsg u;
	// the manager keeps what the flush published: here the rig took it
	// no change: nothing at all and no watcher loses its place
	r.pass(2);
	EXPECT_TRUE(r.flush(p).empty());
	for (uint64_t k = 1; k <= 50; ++k)
		EXPECT_EQ(r.W.find(k)->Held, r.Sync.version());
}

TEST(SpireWatchers, AClientThatIsBehindGetsTheListNotTheUpdate)
{
	SWatchRig r;
	SPersonals p;
	SAction a;
	ASSERT_TRUE(r.request(1, 0, p, a));
	r.pass(2);
	r.NowMs += 1;
	EXPECT_FALSE(r.request(2, 0, p, a) == false);	// watcher 2 holds nothing
	r.W.remove(2);
	r.pass(1);
	// watcher 3 claims an old version, the server has two newer ones
	r.NowMs += 1500;
	ASSERT_TRUE(r.request(3, r.Sync.version() - 5, p, a));
	EXPECT_EQ(a.Kind, KindFull);
	r.Store.add(0, SpireSideKami, 3, r.Now, SSpireSettings());
	r.pass(2);
	const uint32_t before = r.Sync.version();
	std::vector<SAction> actions = r.flush(p);
	EXPECT_EQ(r.Sync.version(), before + 1);
	ASSERT_EQ(actions.size(), 2u);
	for (size_t i = 0; i < actions.size(); ++i)
		EXPECT_EQ(actions[i].Kind, KindUpdate);
}

TEST(SpireWatchers, MoreThanHalfChangedIsAFullList)
{
	SWatchRig r;
	SPersonals p;
	SAction a;
	r.request(1, 0, p, a);
	r.request(2, 0, p, a);
	r.pass(2);
	for (int i = 0; i < 20; ++i)	// 20 of 39
		r.Store.setOwner(i, SpireSideKami, r.Now);
	std::vector<SAction> actions = r.flush(p);
	ASSERT_EQ(actions.size(), 2u);
	EXPECT_EQ(actions[0].Kind, KindFull);
	r.pass(2);
	for (int i = 0; i < 19; ++i)	// 19 of 39: an update
		r.Store.setOwner(i, SpireSideKaravan, r.Now);
	actions = r.flush(p);
	ASSERT_EQ(actions.size(), 2u);
	EXPECT_EQ(actions[0].Kind, KindUpdate);
	// 39 at once
	r.pass(2);
	for (int i = 0; i < 39; ++i)
		r.Store.setOwner(i, SpireSideKami, r.Now);
	actions = r.flush(p);
	ASSERT_EQ(actions.size(), 2u);
	EXPECT_EQ(actions[0].Kind, KindFull);
	CSpireListMsg m;
	r.Sync.fillList(m, 0, 0, r.Now);
	for (int i = 0; i < 39; ++i)
		EXPECT_EQ(m.Spires[i].Owner, (uint8_t)SpireSideKami);
}

TEST(SpireWatchers, PersonalChangesAndGoneCharacters)
{
	SWatchRig r;
	SPersonals p;
	SAction a;
	r.request(1, 0, p, a);
	r.pass(2);
	EXPECT_TRUE(r.flush(p).empty());
	// a hand-in: the next flush sends only the new numbers, never the list
	p.Batches = 3;
	r.pass(2);
	std::vector<SAction> actions = r.flush(p);
	ASSERT_EQ(actions.size(), 1u);
	EXPECT_EQ(actions[0].Kind, KindSelf);
	EXPECT_EQ(actions[0].Batches, 3);
	// a change of side
	p.Side = 2;
	r.pass(2);
	actions = r.flush(p);
	ASSERT_EQ(actions.size(), 1u);
	EXPECT_EQ(actions[0].Kind, KindSelf);
	EXPECT_EQ(actions[0].Side, 2);
	// together with an update: both
	r.Store.add(0, SpireSideKami, 3, r.Now, SSpireSettings());
	p.Batches = 2;
	r.pass(2);
	actions = r.flush(p);
	ASSERT_EQ(actions.size(), 2u);
	EXPECT_EQ(actions[0].Kind, KindUpdate);
	EXPECT_EQ(actions[1].Kind, KindSelf);
	// the character is gone: no entry stays
	p.Gone = true;
	r.pass(2);
	EXPECT_TRUE(r.flush(p).empty());
	EXPECT_TRUE(r.W.empty());
}

TEST(SpireWatchers, ExpiryCloseAndLimits)
{
	SWatchRig r;
	SPersonals p;
	SAction a;
	r.request(1, 0, p, a);
	r.request(2, 0, p, a);
	r.pass(74);
	EXPECT_TRUE(r.flush(p).empty());
	EXPECT_EQ(r.W.size(), 2u);
	r.W.remove(2);	// close
	EXPECT_EQ(r.W.size(), 1u);
	// asked again in time: the 75 seconds start again
	r.request(1, r.Sync.version(), p, a);
	r.pass(74);
	r.flush(p);
	EXPECT_EQ(r.W.size(), 1u);
	r.pass(2);
	r.flush(p);
	EXPECT_TRUE(r.W.empty());
	// the table is limited
	for (uint64_t k = 0; k < (uint64_t)MaxWatchers + 50; ++k)
		r.W.request(k + 1, 0, r.Sync.version(), r.Now, r.NowMs, 0, 0, a);
	EXPECT_EQ(r.W.size(), (size_t)MaxWatchers);
	r.W.clear();
	EXPECT_TRUE(r.W.empty());
}

TEST(SpireWatchers, NothingToDoWithoutWatchers)
{
	SWatchRig r;
	SPersonals p;
	int refreshed = 0;
	std::vector<SAction> actions;
	for (int i = 0; i < 1000; ++i)
	{
		r.NowMs += 100;
		r.W.flush(r.NowMs, r.Now, [&p](uint64_t k, uint8_t &s, uint16_t &b) { return p.get(k, s, b); },
			[&refreshed]() { ++refreshed; return SPublished(); }, actions);
	}
	EXPECT_EQ(refreshed, 0);
	EXPECT_TRUE(actions.empty());
}

TEST(SpireWatchers, ATakeoverEndingIsPushedByTheServer)
{
	SWatchRig r;
	SPersonals p;
	SAction a;
	SSpireSettings set;
	r.Store.setOwner(0, SpireSideKami, r.Now);
	r.pass(2);
	r.request(1, 0, p, a);
	const unsigned start = r.Now + 72 * 3600;
	r.Store.add(0, SpireSideKaravan, 60, start, set);
	ASSERT_TRUE(r.Store.takeoverRunning(0));
	r.Now = start;
	r.NowMs += (int64_t)72 * 3600 * 1000;
	r.W.request(1, 0, 0, r.Now, r.NowMs, 1, 5, a);	// keeps it alive
	std::vector<SAction> actions = r.flush(p);
	r.Now = start + 72 * 3600;
	r.NowMs += (int64_t)72 * 3600 * 1000;
	r.W.request(1, r.Sync.version(), r.Sync.version(), r.Now, r.NowMs, 1, 5, a);
	r.Store.update(r.Now, set);
	EXPECT_EQ(r.Store.owner(0), (unsigned)SpireSideKaravan);
	actions = r.flush(p);
	bool update = false;
	for (size_t i = 0; i < actions.size(); ++i)
		update = update || actions[i].Kind == KindUpdate || actions[i].Kind == KindFull;
	EXPECT_TRUE(update);
}

//-----------------------------------------------------------------------------
// the client side

CSpireListMsg listWith(uint32_t version)
{
	CSpireListMsg m;
	m.Version = version;
	m.Spires.assign(39, CSpireListMsg::SSpire());
	m.SecondsLeft = 5000;
	return m;
}

CSpireUpdateMsg updateOf(uint32_t from, uint32_t to)
{
	CSpireUpdateMsg u;
	u.From = from;
	u.To = to;
	return u;
}

// A message that waited behind others (the data of a character that logs in) does not make the countdowns late
TEST(SpireClient, TheTimeOnTheWayIsTakenOff)
{
	EXPECT_EQ(CSpireClientState::age(1000, 1270, 100), 27000);
	EXPECT_EQ(CSpireClientState::age(1000, 1000, 100), 0);
	EXPECT_EQ(CSpireClientState::age(1001, 1000, 100), 0);				// sent after the last tick the client knows
	EXPECT_EQ(CSpireClientState::age(0, 1000, 100), 0);					// no tick
	EXPECT_EQ(CSpireClientState::age(1000, 1270, 0), 0);
	EXPECT_EQ(CSpireClientState::age(1000, 100000, 100), 0);			// hours: not believed
	EXPECT_EQ(CSpireClientState::age(0xfffffff0u, 0x10u, 100), 3200);	// the tick starts again
	CSpireClientState c;
	CSpireListMsg m = listWith(10);
	m.SentTick = 77;
	m.Spires[2].TakeoverLeft = 1000;
	m.Spires[6].CalmLeft = 20;
	CSpireListMsg back;
	readBytes(back, bytesOf(m));
	EXPECT_EQ(back.SentTick, 77u);
	ASSERT_TRUE(c.setList(back, 1000000, 27000));
	EXPECT_EQ(c.secondsLeft(1000000), 5000u - 27u);
	EXPECT_EQ(c.takeoverLeft(2, 1000000), 1000u - 27u);
	EXPECT_EQ(c.calmLeft(6, 1000000), 0u);
	EXPECT_EQ(c.changedAt(), 1000000);
	// an update changes only the countdowns of its own spires
	CSpireUpdateMsg u = updateOf(10, 11);
	u.SentTick = 78;
	CSpireListMsg::SSpire s;
	s.TakeoverLeft = 100;
	u.Changes.push_back(CSpireUpdateMsg::SChange(3, s));
	CSpireUpdateMsg uback;
	readBytes(uback, bytesOf(u));
	EXPECT_EQ(uback.SentTick, 78u);
	EXPECT_EQ(c.update(uback, 1000000, 2000), CSpireClientState::Applied);
	EXPECT_EQ(c.takeoverLeft(3, 1000000), 98u);
	EXPECT_EQ(c.takeoverLeft(2, 1000000), 973u);
}

TEST(SpireClient, ListAndMergedUpdates)
{
	CSpireClientState c;
	EXPECT_FALSE(c.has());
	EXPECT_EQ(c.version(), 0u);
	CSpireListMsg m = listWith(10);
	m.Side = 1;
	m.Spires[2].TakeoverLeft = 1000;
	m.Spires[2].Stage = SpireOnline;
	m.Spires[4].TakeoverLeft = 500;
	m.Spires[4].Stage = SpireOnline;
	m.Spires[6].CalmLeft = 300;
	ASSERT_TRUE(c.setList(m, 1000000));
	EXPECT_EQ(c.version(), 10u);
	EXPECT_EQ(c.takeoverLeft(2, 1000000), 1000u);
	EXPECT_EQ(c.secondsLeft(1000000), 5000u);
	// an update 100 s later changes spire 4 only
	CSpireUpdateMsg u = updateOf(10, 11);
	CSpireListMsg::SSpire s;
	s.Stage = SpireOnline;
	s.Owner = 2;
	s.Kami = 5;
	s.TakeoverLeft = 4000;
	u.Changes.push_back(CSpireUpdateMsg::SChange(4, s));
	EXPECT_EQ(c.update(u, 1100000), CSpireClientState::Applied);
	EXPECT_EQ(c.version(), 11u);
	EXPECT_EQ(c.list().Spires[4].Kami, 5u);
	// the countdown of spire 2 was not shifted by it; spire 4 counts from the update
	EXPECT_EQ(c.takeoverLeft(2, 1200000), 800u);
	EXPECT_EQ(c.takeoverLeft(4, 1200000), 3900u);
	EXPECT_EQ(c.secondsLeft(1200000), 4800u);
	EXPECT_EQ(c.calmLeft(6, 1200000), 100u);
	EXPECT_EQ(c.calmLeft(6, 1300000), 0u);
	EXPECT_EQ(c.calmLeft(6, 9000000), 0u);
	// a takeover that runs never shows 0
	EXPECT_EQ(c.takeoverLeft(2, 1000000 + 5000000), 1u);
	EXPECT_EQ(c.takeoverLeft(3, 1000000), 0u);
	// the personal fields
	CSpireSelfMsg self;
	self.Side = 2;
	self.BatchesLeft = 4;
	EXPECT_TRUE(c.setSelf(self, 1300000));
	EXPECT_EQ(c.list().Side, 2);
	EXPECT_EQ(c.list().BatchesLeft, 4);
	EXPECT_EQ(c.version(), 11u);
	self.Side = 5;
	EXPECT_FALSE(c.setSelf(self, 1300000));
	EXPECT_EQ(c.list().Side, 2);
}

TEST(SpireClient, GapsAndOrder)
{
	CSpireClientState c;
	// an update before any list
	EXPECT_EQ(c.update(updateOf(5, 6), 1000), CSpireClientState::NeedList);
	CSpireSelfMsg self;
	EXPECT_FALSE(c.setSelf(self, 1000));
	ASSERT_TRUE(c.setList(listWith(7), 1000));
	// another version than the one it goes from
	EXPECT_EQ(c.update(updateOf(5, 6), 2000), CSpireClientState::NeedList);
	EXPECT_EQ(c.update(updateOf(8, 9), 2000), CSpireClientState::NeedList);
	EXPECT_EQ(c.version(), 7u);
	// the right one, then the same again: ignored, nothing changes twice
	CSpireUpdateMsg u = updateOf(7, 8);
	CSpireListMsg::SSpire s;
	s.Kami = 3;
	u.Changes.push_back(CSpireUpdateMsg::SChange(1, s));
	EXPECT_EQ(c.update(u, 3000), CSpireClientState::Applied);
	EXPECT_EQ(c.update(u, 3000), CSpireClientState::Ignored);
	EXPECT_EQ(c.version(), 8u);
	// an index out of the table never gets in
	u = updateOf(8, 9);
	u.Changes.push_back(CSpireUpdateMsg::SChange(1, s));
	u.Changes.push_back(CSpireUpdateMsg::SChange(60, s));
	EXPECT_EQ(c.update(u, 3000), CSpireClientState::Ignored);
	EXPECT_EQ(c.version(), 8u);
	// a list of the wrong size or side is refused and the old one stays
	CSpireListMsg bad = listWith(50);
	bad.Spires.resize(10);
	EXPECT_FALSE(c.setList(bad, 4000));
	bad = listWith(51);
	bad.Side = 9;
	EXPECT_FALSE(c.setList(bad, 4000));
	EXPECT_EQ(c.version(), 8u);
}

TEST(SpireClient, AnotherCharacterDoesNotSeeTheOldOne)
{
	CSpireClientState c;
	CSpireListMsg m = listWith(3);
	m.Side = 2;
	m.BatchesLeft = 9;
	m.Spires[0].TakeoverLeft = 99;
	c.setList(m, 1000);
	c.clear();
	EXPECT_FALSE(c.has());
	EXPECT_EQ(c.version(), 0u);
	EXPECT_EQ(c.list().Side, 0);
	EXPECT_EQ(c.takeoverLeft(0, 1000), 0u);
	EXPECT_EQ(c.secondsLeft(1000), 0u);
	// the next character holds no version: the server sends the list
	EXPECT_EQ(c.update(updateOf(3, 4), 2000), CSpireClientState::NeedList);
}

TEST(SpireClient, AllSpiresChangingAtOnce)
{
	CSpireClientState c;
	c.setList(listWith(1), 1000);
	CSpireUpdateMsg u = updateOf(1, 2);
	for (int i = 0; i < 39; ++i)
	{
		CSpireListMsg::SSpire s;
		s.Stage = SpireOnline;
		s.Owner = (uint8_t)(1 + i % 2);
		s.Kami = i;
		s.TakeoverLeft = 100 + i;
		u.Changes.push_back(CSpireUpdateMsg::SChange((uint8_t)i, s));
	}
	// through the stream as the network does it
	CSpireUpdateMsg back;
	readBytes(back, bytesOf(u));
	EXPECT_EQ(c.update(back, 5000), CSpireClientState::Applied);
	for (int i = 0; i < 39; ++i)
	{
		EXPECT_EQ(c.list().Spires[i].Owner, (uint8_t)(1 + i % 2));
		EXPECT_EQ(c.takeoverLeft(i, 5000), (uint32_t)(100 + i));
	}
}

//-----------------------------------------------------------------------------
// benchmarks (the numbers are printed; the limits are wide, they only catch a disaster)

double msSince(const std::chrono::steady_clock::time_point &t)
{
	return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
}

TEST(SpireSync, BenchmarkIdleAndFlush)
{
	// idle: no watcher; what a tick does is an integer test
	{
		SWatchRig r;
		SPersonals p;
		std::vector<SAction> actions;
		const std::chrono::steady_clock::time_point t = std::chrono::steady_clock::now();
		const int n = 1000000;
		for (int i = 0; i < n; ++i)
			r.W.flush(i, r.Now, [&p](uint64_t k, uint8_t &s, uint16_t &b) { return p.get(k, s, b); }, []() { return SPublished(); }, actions);
		const double ms = msSince(t);
		std::printf("[ BENCH ] idle flush call, no watcher: %.1f ns per tick\n", ms * 1e6 / n);
		EXPECT_LT(ms * 1e6 / n, 2000.0);
	}
	// what tickUpdate does when nothing changed: the globals, their key and two comparisons; and the evaluation of the 39 spires, once a second
	{
		CSpireStore store;
		for (int i = 0; i < 20; ++i)
			store.setOwner(i, i % 2 ? SpireSideKami : SpireSideKaravan, T0);
		const int n = 1000000;
		uint32_t acc = 0;
		unsigned lastRev = store.revision();
		uint32_t lastKey = 0;
		const std::chrono::steady_clock::time_point t = std::chrono::steady_clock::now();
		for (int i = 0; i < n; ++i)
		{
			const SGlobals g = globalsAt(T0 + 1);
			const uint32_t key = keyOf(g);
			acc += (store.revision() != lastRev || key != lastKey) ? 1 : 0;
			lastKey = key;
		}
		const double ms = msSince(t);
		std::printf("[ BENCH ] idle tickUpdate gate (globals, key, compare): %.1f ns per tick (%u)\n", ms * 1e6 / n, acc);
		const int m = 100000;
		const std::chrono::steady_clock::time_point t2 = std::chrono::steady_clock::now();
		for (int i = 0; i < m; ++i)
			store.update(T0 + i, SSpireSettings());
		const double ms2 = msSince(t2);
		std::printf("[ BENCH ] store.update over the 39 spires (once a second): %.2f us\n", ms2 * 1000.0 / m);
	}
	// 500 watchers, one spire changed: the whole flush, with the update serialized once and the lists not needed
	{
		SWatchRig r;
		SPersonals p;
		SAction a;
		for (uint64_t k = 1; k <= 500; ++k)
		{
			r.NowMs += 2;
			r.request(k, 0, p, a);
		}
		r.pass(2);
		r.Store.add(0, SpireSideKami, 3, r.Now, SSpireSettings());
		const std::chrono::steady_clock::time_point t = std::chrono::steady_clock::now();
		std::vector<SAction> actions = r.flush(p);
		SPublished pub;
		pub.From = r.Sync.version() - 1;
		pub.To = r.Sync.version();
		pub.Changed[0] = true;
		CSpireUpdateMsg u;
		r.Sync.fillUpdate(u, pub, r.Now);
		NLMISC::CBitMemStream bms(false);
		u.serial(bms);
		const double ms = msSince(t);
		ASSERT_EQ(actions.size(), 500u);
		std::printf("[ BENCH ] flush with 500 watchers, 1 spire changed (decide + build + serialize once): %.3f ms\n", ms);
		EXPECT_LT(ms, 50.0);

		// the same with a full list for each of 500 watchers (a setting changed): serialized per watcher
		const std::chrono::steady_clock::time_point t2 = std::chrono::steady_clock::now();
		size_t total = 0;
		for (int k = 0; k < 500; ++k)
		{
			CSpireListMsg m;
			r.Sync.fillList(m, 1, (unsigned)k % 50, r.Now);
			NLMISC::CBitMemStream out(false);
			m.serial(out);
			total += out.length();
		}
		const double ms2 = msSince(t2);
		std::printf("[ BENCH ] 500 full lists built and serialized: %.3f ms (%u bytes in all)\n", ms2, (unsigned)total);
		EXPECT_LT(ms2, 200.0);
	}
	// the look at the state when something changed: 39 spires compared
	{
		SRig r;
		r.look();
		const int n = 2000;
		const std::chrono::steady_clock::time_point t = std::chrono::steady_clock::now();
		for (int i = 0; i < n; ++i)
		{
			r.Store.setOwner(i % 39, i % 2 ? SpireSideKami : SpireSideKaravan, r.Now);
			r.NowMs += 1000;
			r.look();
		}
		const double ms = msSince(t);
		std::printf("[ BENCH ] a look at the state after a change: %.2f us\n", ms * 1000.0 / n);
	}
}

//-----------------------------------------------------------------------------
// the bonuses without strings

TEST(SpireBonusSlots, SameAsTheStringVersion)
{
	CSpireStore store;
	unsigned seed = 7;
	for (int round = 0; round < 200; ++round)
	{
		for (int i = 0; i < 39; ++i)
		{
			seed = seed * 1664525u + 1013904223u;
			const unsigned r = (seed >> 16) % 3;
			if (r == 0)
				store.setOwner(i, SpireSideNone, T0);
			else
				store.setOwner(i, r == 1 ? SpireSideKami : SpireSideKaravan, T0);
		}
		for (unsigned side = 0; side < 3; ++side)
			for (int percent = -1; percent <= 25; percent += 6)
			{
				const int basevalue = 40 + round;
				CSpireBonus::TBonuses t = CSpireBonus::wanted(store, side, percent, [basevalue](const std::string &) { return basevalue; });
				int counts[CSpireBonus::NbSlots], slots[CSpireBonus::NbSlots];
				CSpireBonus::ownedCounts(store, side, counts);
				CSpireBonus::wantedSlots(counts, percent, [basevalue](int) { return basevalue; }, slots);
				for (int k = 0; k < (int)CSpireBonus::NbSlots; ++k)
				{
					const CSpireBonus::TBonuses::const_iterator it = t.find(spireBonusNames()[k]);
					EXPECT_EQ(slots[k], it == t.end() ? -1 : it->second) << spireBonusNames()[k] << " side " << side << " percent " << percent;
				}
			}
	}
	// every bonus of the table has a slot
	for (int i = 0; i < 39; ++i)
		EXPECT_GE(spireBonusSlots()[i], 0) << spireDefs()[i].Name;
	// the stat slots are the stat bonuses
	for (int k = 0; k < (int)CSpireBonus::NbSlots; ++k)
		EXPECT_EQ(CSpireBonus::isStat(spireBonusNames()[k]), k < (int)CSpireBonus::NbStatSlots) << spireBonusNames()[k];
}

TEST(SpireBonusSlots, LinksByIndexAreTheLinksByName)
{
	const SSpireLinks &l = spireLinks();
	for (int i = 0; i < 39; ++i)
	{
		int n = 0;
		for (unsigned k = 0; k < (unsigned)SSpireDef::MaxLinks && spireDefs()[i].Links[k]; ++k)
		{
			++n;
			ASSERT_LT(k, (unsigned)l.Count[i]);
			EXPECT_EQ(l.Index[i][k], CSpireStore::find(spireDefs()[i].Links[k]));
		}
		EXPECT_EQ(l.Count[i], n);
	}
}

TEST(SpireBonusSlots, BenchmarkThePassOver1000Players)
{
	CSpireStore store;
	for (int i = 0; i < 20; ++i)
		store.setOwner(i, i % 2 ? SpireSideKami : SpireSideKaravan, T0);
	int counts[3][CSpireBonus::NbSlots];
	for (unsigned side = 0; side < 3; ++side)
		CSpireBonus::ownedCounts(store, side, counts[side]);
	// 1000 players that have what they should (the usual case): wanted values worked out and compared with the effects they hold
	std::vector<std::vector<int> > have(1000, std::vector<int>(CSpireBonus::NbSlots));
	for (int pl = 0; pl < 1000; ++pl)
		CSpireBonus::wantedSlots(counts[pl % 3], 2, [pl](int) { return 50 + pl % 40; }, &have[pl][0]);
	unsigned equal = 0;
	const std::chrono::steady_clock::time_point t = std::chrono::steady_clock::now();
	for (int round = 0; round < 100; ++round)
		for (int pl = 0; pl < 1000; ++pl)
		{
			int wanted[CSpireBonus::NbSlots];
			CSpireBonus::wantedSlots(counts[pl % 3], 2, [pl](int) { return 50 + pl % 40; }, wanted);
			equal += CSpireBonus::sameSlots(wanted, &have[pl][0]) ? 1 : 0;
		}
	const double ms = msSince(t);
	EXPECT_EQ(equal, 100000u);
	std::printf("[ BENCH ] bonus check of 1000 players (compute wanted and compare): %.1f us for the whole pass (the effects list is read besides)\n", ms * 1000.0 / 100);
}

}
