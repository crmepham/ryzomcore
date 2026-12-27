// Classic+: keeping the Spires windows up to date, as plain code without any link to the game so that it can be tested alone.
// The windows that are open (the watchers) hold a version of the list. One CSpireSync follows the state of the spires and gives each real change
// a new version; CSpireWatchers decides what each watcher needs (nothing, its personal fields, the changes since its version, or the whole list)
// and the manager (spire_manager.cpp) serializes each message once and sends it. With no watcher nothing here is called except an integer test.

#ifndef RY_SPIRE_SYNC_H
#define RY_SPIRE_SYNC_H

#include <algorithm>
#include <functional>
#include <map>
#include <stdint.h>
#include <vector>

#include "spire_window.h"

namespace SPIRE_SYNC
{

enum
{
	WatchSeconds = 75,		///< a watcher that does not ask again within this is forgotten (the window asks every 30 seconds)
	RequestGapMs = 1000,	///< a request that comes sooner after the previous one of the same watcher waits for the next flush
	FlushGapMs = 1000,		///< changes are sent at most this often, and the state is looked at no more often than this
	MaxWatchers = 20000		///< a request of a new watcher beyond this is ignored
};

/// What the list shows besides the spires themselves: when any of it changes, the whole list is sent again
struct SGlobals
{
	SGlobals() : Active(false), Bonus(0), BatchSize(1), MinQuality(0), Day(0) {}

	bool			Active;
	SSpireSettings	Settings;
	int				Bonus;
	int				BatchSize;
	int				MinQuality;
	unsigned		Day;	///< the UTC day (the components asked for change with it)
};

/// A number that changes when any of the globals changes
inline uint32_t keyOf(const SGlobals &g)
{
	uint32_t h = 2166136261u;
	const int values[] = { g.Active ? 1 : 0, g.Settings.GoalCapital, g.Settings.GoalLinked, g.Settings.OpenPhase, g.Settings.DrainPercent, g.Settings.TakeoverLead, g.Settings.TakeoverStop,
		g.Settings.TakeoverHours, g.Settings.CalmHours, g.Settings.LinkPercent, g.Settings.LinkMaxPercent, g.Bonus, g.BatchSize, g.MinQuality, (int)g.Day };
	for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); ++i)
	{
		h ^= (uint32_t)values[i];
		h *= 16777619u;
	}
	return h;
}

/// What is compared to find that a spire changed: its state with the times as the moments they end (they do not change by themselves)
struct SSnap
{
	SSnap() : Stage(0), Owner(0), Kami(0), Karavan(0), TakeoverEnd(0), CalmEnd(0) {}

	uint8_t		Stage, Owner;
	uint32_t	Kami, Karavan;
	int64_t		TakeoverEnd;	///< 0 when no takeover runs
	int64_t		CalmEnd;		///< 0 when the spire is not online

	bool operator==(const SSnap &o) const
	{
		return Stage == o.Stage && Owner == o.Owner && Kami == o.Kami && Karavan == o.Karavan && TakeoverEnd == o.TakeoverEnd && CalmEnd == o.CalmEnd;
	}
};

/// What changed since the last time the manager took it
struct SPublished
{
	SPublished() : From(0), To(0), Current(0), Full(false), Any(false) { std::fill(Changed, Changed + NbSpireDefs, false); }

	uint32_t	From, To;
	uint32_t	Current;	///< the version when it was taken (set by take(), also when nothing changed)
	bool		Full;		///< a setting or the day changed: send the whole list
	bool		Any;
	bool		Changed[NbSpireDefs];
};

class CSpireSync
{
public:
	/// firstVersion: never the same as one of an earlier run (the manager gives a value from the clock), never 0
	explicit CSpireSync(uint32_t firstVersion) : _Version(firstVersion == 0 ? 1 : firstVersion), _Key(0), _Revision(0), _HasState(false), _NextRefreshMs(0)
	{
		_Snap.resize(NbSpireDefs);
	}

	uint32_t version() const { return _Version; }

	/// Looks at the state (at most once per FlushGapMs; an integer test when nothing changed since) and gives a new version when something real
	/// changed. The changes pile up in published() until the manager takes them. True when a new version was made.
	bool refresh(const CSpireStore &store, const SGlobals &globals, unsigned now, int64_t nowMs)
	{
		if (_HasState && nowMs < _NextRefreshMs)
			return false;
		const uint32_t key = keyOf(globals);
		if (_HasState && key == _Key && store.revision() == _Revision)
			return false;
		_NextRefreshMs = nowMs + FlushGapMs;

		std::vector<SSnap> snap(NbSpireDefs);
		for (int i = 0; i < (int)NbSpireDefs; ++i)
			snap[i] = snapOf(store, i, globals.Settings);
		const bool globalsChanged = !_HasState || key != _Key;
		bool changed = globalsChanged;
		bool diff[NbSpireDefs];
		for (int i = 0; i < (int)NbSpireDefs; ++i)
		{
			diff[i] = !(snap[i] == _Snap[i]);
			changed = changed || diff[i];
		}
		_Revision = store.revision();
		if (!changed)
			return false;

		if (!_Published.Any)
			_Published.From = _Version;
		_Published.Any = true;
		_Published.Full = _Published.Full || globalsChanged;
		for (int i = 0; i < (int)NbSpireDefs; ++i)
			_Published.Changed[i] = _Published.Changed[i] || diff[i];
		++_Version;
		_Published.To = _Version;

		if (globalsChanged)
		{
			SPIRE_WINDOW::SInput in;
			in.Active = globals.Active;
			in.Settings = globals.Settings;
			in.Bonus = globals.Bonus;
			in.BatchSize = globals.BatchSize;
			in.MinQuality = globals.MinQuality;
			in.Now = globals.Day * (unsigned)CSpireStore::SecondsPerDay;	// only the day matters here: the seconds are adjusted when it is sent
			SPIRE_WINDOW::fill(_Common, store, in);
			_DayEnd = (int64_t)(globals.Day + 1) * CSpireStore::SecondsPerDay;
		}
		for (int i = 0; i < (int)NbSpireDefs; ++i)
		{
			_Common.Spires[i].Stage = snap[i].Stage;
			_Common.Spires[i].Owner = snap[i].Owner;
			_Common.Spires[i].Kami = snap[i].Kami;
			_Common.Spires[i].Karavan = snap[i].Karavan;
		}
		_Common.Version = _Version;
		_Snap.swap(snap);
		_Key = key;
		_HasState = true;
		return true;
	}

	/// The changes not taken yet; the manager takes them with take() once it has sent them
	const SPublished &published() const { return _Published; }
	SPublished take()
	{
		SPublished p = _Published;
		p.Current = _Version;
		_Published = SPublished();
		return p;
	}

	/// The whole list as of now for a watcher (the times are counted from now). Valid after the first refresh().
	void fillList(CSpireListMsg &out, uint8_t side, unsigned batchesLeft, unsigned now) const
	{
		out = _Common;
		out.Side = side;
		out.BatchesLeft = out.Active ? (uint16)SPIRE_WINDOW::clampInt(batchesLeft, 0, 0xffff) : 0;
		out.SecondsLeft = (uint32_t)std::max<int64_t>(0, std::min<int64_t>(_DayEnd - (int64_t)now, CSpireStore::SecondsPerDay));
		for (int i = 0; i < (int)NbSpireDefs; ++i)
			timesOf(i, now, out.Spires[i]);
	}

	/// The changes of the spires marked in a published set, with the times counted from now
	void fillUpdate(CSpireUpdateMsg &out, const SPublished &p, unsigned now) const
	{
		out = CSpireUpdateMsg();
		out.From = p.From;
		out.To = p.To;
		for (int i = 0; i < (int)NbSpireDefs; ++i)
		{
			if (!p.Changed[i])
				continue;
			CSpireListMsg::SSpire s = _Common.Spires[i];
			timesOf(i, now, s);
			out.Changes.push_back(CSpireUpdateMsg::SChange((uint8_t)i, s));
		}
	}

	/// More than half of the spires changed: the whole list is smaller
	static bool tooMany(const SPublished &p)
	{
		unsigned n = 0;
		for (int i = 0; i < (int)NbSpireDefs; ++i)
			n += p.Changed[i] ? 1 : 0;
		return n * 2 > (unsigned)NbSpireDefs;
	}

private:
	static SSnap snapOf(const CSpireStore &store, int i, const SSpireSettings &settings)
	{
		SSnap s;
		const SSpireSettings set = CSpireStore::sane(settings);
		s.Stage = (uint8_t)store.stage(i, set);
		s.Owner = (uint8_t)(store.isOnline(i) ? store.owner(i) : (unsigned)SpireSideNone);
		s.Kami = store.kami(i);
		s.Karavan = store.karavan(i);
		if (store.takeoverRunning(i))
			s.TakeoverEnd = (int64_t)store.state(i).TakeoverDate + (int64_t)set.TakeoverHours * 3600;
		if (store.isOnline(i))
			s.CalmEnd = (int64_t)store.state(i).OwnerDate + (int64_t)set.CalmHours * 3600;
		return s;
	}

	/// A takeover that runs never shows less than 1 second, as CSpireStore::takeoverLeft
	void timesOf(int i, unsigned now, CSpireListMsg::SSpire &s) const
	{
		const SSnap &n = _Snap[i];
		s.TakeoverLeft = n.TakeoverEnd == 0 ? 0 : (uint32_t)std::min<int64_t>(0xffffffffll, std::max<int64_t>(1, n.TakeoverEnd - (int64_t)now));
		s.CalmLeft = n.CalmEnd == 0 ? 0 : (uint32_t)std::min<int64_t>(0xffffffffll, std::max<int64_t>(0, n.CalmEnd - (int64_t)now));
	}

	uint32_t				_Version;
	uint32_t				_Key;
	unsigned				_Revision;
	bool					_HasState;
	int64_t					_NextRefreshMs;
	int64_t					_DayEnd = 0;
	std::vector<SSnap>		_Snap;
	CSpireListMsg			_Common;	// the list of the current version without anything personal
	SPublished				_Published;
};

/// What a watcher gets in a flush
enum TKind { KindUpdate = 0, KindSelf, KindFull };

struct SAction
{
	SAction() : Key(0), Kind(KindSelf), Side(0), Batches(0) {}
	SAction(uint64_t key, TKind kind, uint8_t side, uint16_t batches) : Key(key), Kind(kind), Side(side), Batches(batches) {}

	uint64_t	Key;
	TKind		Kind;
	uint8_t		Side;		///< personal fields, for a full list and a self
	uint16_t	Batches;
};

/// The personal fields of a watcher now; false when it is gone (logged out, another character)
typedef std::function<bool(uint64_t key, uint8_t &side, uint16_t &batches)> TPersonal;

class CSpireWatchers
{
public:
	CSpireWatchers() : _NextFlushMs(0), Requests(0), Limited(0) {}

	bool empty() const { return _W.empty(); }
	size_t size() const { return _W.size(); }
	/// without the ones that closed a moment ago
	size_t watching() const
	{
		size_t n = 0;
		for (std::map<uint64_t, SWatcher>::const_iterator it = _W.begin(); it != _W.end(); ++it)
			n += it->second.Closed ? 0 : 1;
		return n;
	}

	struct SWatcher
	{
		SWatcher() : Expires(0), Held(0), Side(0), Batches(0), Known(false), Pending(false), Closed(false), LastRequestMs(-1000000) {}

		unsigned	Expires;		///< seconds
		uint32_t	Held;			///< the version the client holds
		uint8_t		Side;			///< what was sent last
		uint16_t	Batches;
		bool		Known;			///< personal fields were sent
		bool		Pending;		///< a request came too soon: the next flush answers it
		bool		Closed;			///< the window was closed: nothing is sent, and the entry goes a moment later
		int64_t		LastRequestMs;
	};

	/// A request of a client (SPIRES:REQUEST): returns what to send now, in action; false when nothing. A request that comes too soon is not
	/// lost: it is answered by the next flush. current: the version now (after refresh).
	bool request(uint64_t key, uint32_t held, uint32_t current, unsigned nowSec, int64_t nowMs, uint8_t side, uint16_t batches, SAction &action)
	{
		std::map<uint64_t, SWatcher>::iterator it = _W.find(key);
		if (it == _W.end())
		{
			if (_W.size() >= (size_t)MaxWatchers)
				return false;
			it = _W.insert(std::make_pair(key, SWatcher())).first;
		}
		SWatcher &w = it->second;
		++Requests;
		w.Expires = nowSec + (unsigned)WatchSeconds;
		w.Held = held;
		w.Closed = false;
		if (nowMs - w.LastRequestMs < RequestGapMs)
		{
			w.Pending = true;
			++Limited;
			return false;
		}
		w.LastRequestMs = nowMs;
		w.Pending = false;
		return decide(key, w, current, side, batches, action);
	}

	/// SPIRES:CLOSE. The entry stays for as long as the gap between two answers: closing and opening again and again does not get round it.
	void close(uint64_t key, unsigned nowSec)
	{
		std::map<uint64_t, SWatcher>::iterator it = _W.find(key);
		if (it == _W.end())
			return;
		it->second.Closed = true;
		it->second.Pending = false;
		it->second.Expires = nowSec + RequestGapMs / 1000 + 1;
	}
	/// logout, change of character
	void remove(uint64_t key) { _W.erase(key); }
	void clear() { _W.clear(); }

	/// Once per FlushGapMs at most: expires the watchers, looks at what the manager published and at the personal fields, and gives each
	/// watcher what it needs. refreshFn is called once, only when there is a watcher, and says what changed.
	template<class TRefresh>
	void flush(int64_t nowMs, unsigned nowSec, const TPersonal &personal, TRefresh refreshFn, std::vector<SAction> &actions)
	{
		actions.clear();
		if (_W.empty() || nowMs < _NextFlushMs)
			return;
		_NextFlushMs = nowMs + FlushGapMs;
		const SPublished pub = refreshFn();
		const uint32_t current = pub.Current;
		const bool full = pub.Any && (pub.Full || CSpireSync::tooMany(pub));
		for (std::map<uint64_t, SWatcher>::iterator it = _W.begin(); it != _W.end();)
		{
			SWatcher &w = it->second;
			uint8_t side = 0;
			uint16_t batches = 0;
			if (w.Closed && nowSec < w.Expires)
			{
				++it;
				continue;
			}
			if (nowSec >= w.Expires || !personal(it->first, side, batches))
			{
				_W.erase(it++);
				continue;
			}
			const uint64_t key = it->first;
			++it;
			SAction a;
			if (pub.Any && w.Held != pub.To)
			{
				if (full || w.Held != pub.From)
				{
					// the whole list has the personal fields in it
					sentFull(w, current, side, batches);
					actions.push_back(SAction(key, KindFull, side, batches));
					w.Pending = false;
					continue;
				}
				w.Held = pub.To;
				actions.push_back(SAction(key, KindUpdate, 0, 0));
			}
			if (w.Pending || !w.Known || w.Side != side || w.Batches != batches)
			{
				if (decide(key, w, current, side, batches, a))
					actions.push_back(a);
				w.Pending = false;
			}
		}
	}

	const SWatcher *find(uint64_t key) const
	{
		std::map<uint64_t, SWatcher>::const_iterator it = _W.find(key);
		return it == _W.end() ? NULL : &it->second;
	}

	uint64_t Requests;	///< counters for spireWatchers
	uint64_t Limited;

private:
	static void sentFull(SWatcher &w, uint32_t current, uint8_t side, uint16_t batches)
	{
		w.Held = current;
		w.Known = true;
		w.Side = side;
		w.Batches = batches;
	}

	/// Not up to date: the whole list; only the personal fields differ (or were never sent): a self; else nothing
	bool decide(uint64_t key, SWatcher &w, uint32_t current, uint8_t side, uint16_t batches, SAction &action)
	{
		if (w.Held != current)
		{
			sentFull(w, current, side, batches);
			action = SAction(key, KindFull, side, batches);
			return true;
		}
		if (!w.Known || w.Side != side || w.Batches != batches)
		{
			w.Known = true;
			w.Side = side;
			w.Batches = batches;
			action = SAction(key, KindSelf, side, batches);
			return true;
		}
		return false;
	}

	std::map<uint64_t, SWatcher>	_W;
	int64_t							_NextFlushMs;
};

}

#endif // RY_SPIRE_SYNC_H
