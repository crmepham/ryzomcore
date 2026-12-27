// Classic+: the state and the rules of the faction spires, without any link to the game so that it can be tested alone.
// A spire is built by players handing in batches of materials for Kami or Karavan. It comes online when the two totals
// together reach its goal, and the side with the higher total owns it. After that the owner does not change at once: when the other side
// leads by TakeoverLead batches (and a calm after the last change of owner is over) a takeover starts, and when it has run for
// TakeoverHours without the lead falling below TakeoverStop the other side owns the spire. See spire_manager.h for what feeds it and how it is saved.

#ifndef RY_SPIRE_STORE_H
#define RY_SPIRE_STORE_H

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <map>
#include <sstream>
#include <stdint.h>
#include <string>
#include <vector>

#include "game_share/spire_defs.h"

/// What add() did
enum TSpireResult { SpireRefused = 0, SpireAdded, SpireCameOnline, SpireOwnerChanged, SpireTakeoverStarted, SpireTakeoverStopped };

/// A change that update() found in a spire: SpireCameOnline, SpireOwnerChanged, SpireTakeoverStarted or SpireTakeoverStopped
struct SSpireEvent
{
	SSpireEvent(int spire, TSpireResult what) : Spire(spire), What(what) {}
	int				Spire;
	TSpireResult	What;
};

/// The settings, given by the caller each time (the store has none of its own)
struct SSpireSettings
{
	SSpireSettings() : GoalCapital(150), GoalLinked(200), OpenPhase(1), DrainPercent(1), TakeoverLead(50), TakeoverStop(25), TakeoverHours(72), CalmHours(72), LinkPercent(10), LinkMaxPercent(30) {}

	int		GoalCapital;	///< batches of both sides for a capital spire
	int		GoalLinked;		///< batches of both sides for a linked spire
	int		OpenPhase;		///< spires of this phase and the ones before it can be built
	int		DrainPercent;	///< lost by each total of an online spire each UTC day
	int		TakeoverLead;	///< batches that the other side must be ahead of the owner to start a takeover
	int		TakeoverStop;	///< a running takeover stops when the lead is less than this (1: at a draw), never more than TakeoverLead
	int		TakeoverHours;	///< hours from the start of a takeover to the change of owner (0: at once)
	int		CalmHours;		///< hours after a change of owner (or the spire coming online) in which no takeover can start
	int		LinkPercent;	///< at a spire that stands, a batch counts this much more (percent) for each linked spire that the side holds
	int		LinkMaxPercent;	///< the most that the links add (percent); 0 for either setting switches the links off
};

/// What is known of a spire now
struct SSpireState
{
	SSpireState() : Kami(0), Karavan(0), Owner(SpireSideNone), OnlineDate(0), OwnerDate(0), TakeoverDate(0), KamiRest(0), KaravanRest(0) {}

	unsigned	Kami;			///< batches handed in for Kami
	unsigned	Karavan;
	unsigned	Owner;			///< TSpireSide
	unsigned	OnlineDate;		///< seconds since 1970 (UTC), 0 when it is not online
	unsigned	OwnerDate;		///< when the owner last changed
	unsigned	TakeoverDate;	///< when the running takeover started, 0 when none runs
	unsigned	KamiRest;		///< 0 to 99: hundredths of a batch not yet in Kami (from the links), see CSpireStore::add
	unsigned	KaravanRest;
};

class CSpireStore
{
public:
	/// MaxDrainDays: a server that was off for more days than this loses the drain of this many days only
	enum { NbSpires = NbSpireDefs, NotFound = -1, MaxDrainDays = 30, SecondsPerDay = 86400, MaxTakeoverLead = 1000000, MaxHours = 24 * 365 };

	CSpireStore() : _LastDrainDay(0), _HandInDay(0), _Dirty(false), _Revision(1), _OwnersRevision(1) {}

	//-------------------------------------------------------------------------
	// the table

	static const SSpireDef *defs() { return spireDefs(); }

	static const SSpireDef &def(int spire) { return defs()[spire]; }
	static bool valid(int spire) { return spire >= 0 && spire < (int)NbSpires; }

	/// The index of a spire from its name, with or without "spire_", in any case. NotFound if there is none.
	static int find(const std::string &name)
	{
		const std::string n = withoutPrefix(lower(name));
		if (n.empty())
			return NotFound;
		for (int i = 0; i < (int)NbSpires; ++i)
			if (withoutPrefix(defs()[i].Name) == n)
				return i;
		return NotFound;
	}

	/// The settings made safe: a goal of 0 or less would put every spire online, so it falls back to the default
	static SSpireSettings sane(SSpireSettings s)
	{
		const SSpireSettings d;
		if (s.GoalCapital < 1) s.GoalCapital = d.GoalCapital;
		if (s.GoalLinked < 1) s.GoalLinked = d.GoalLinked;
		if (s.OpenPhase < 0) s.OpenPhase = d.OpenPhase;
		if (s.OpenPhase > 3) s.OpenPhase = 3;
		if (s.DrainPercent < 0) s.DrainPercent = 0;
		if (s.DrainPercent > 100) s.DrainPercent = 100;
		if (s.TakeoverLead < 1) s.TakeoverLead = 1;
		if (s.TakeoverLead > (int)MaxTakeoverLead) s.TakeoverLead = (int)MaxTakeoverLead;
		if (s.TakeoverStop < 1) s.TakeoverStop = 1;
		if (s.TakeoverStop > s.TakeoverLead) s.TakeoverStop = s.TakeoverLead;
		if (s.TakeoverHours < 0) s.TakeoverHours = d.TakeoverHours;
		if (s.TakeoverHours > (int)MaxHours) s.TakeoverHours = (int)MaxHours;
		if (s.CalmHours < 0) s.CalmHours = d.CalmHours;
		if (s.CalmHours > (int)MaxHours) s.CalmHours = (int)MaxHours;
		if (s.LinkPercent < 0) s.LinkPercent = 0;
		if (s.LinkPercent > 100) s.LinkPercent = 100;
		if (s.LinkMaxPercent < 0) s.LinkMaxPercent = 0;
		if (s.LinkMaxPercent > 100) s.LinkMaxPercent = 100;
		return s;
	}

	static const char *sideName(unsigned side)
	{
		return side == SpireSideKami ? "kami" : side == SpireSideKaravan ? "karavan" : "none";
	}

	/// kami or karavan, in any case; SpireSideNone for anything else
	static unsigned sideFromName(const std::string &name)
	{
		const std::string n = lower(name);
		return n == "kami" ? SpireSideKami : n == "karavan" ? SpireSideKaravan : SpireSideNone;
	}

	//-------------------------------------------------------------------------
	// queries

	const SSpireState &state(int spire) const { return _State[spire]; }
	unsigned owner(int spire) const { return _State[spire].Owner; }
	unsigned kami(int spire) const { return _State[spire].Kami; }
	unsigned karavan(int spire) const { return _State[spire].Karavan; }
	bool isOnline(int spire) const { return _State[spire].OnlineDate != 0; }

	static unsigned goal(int spire, const SSpireSettings &settings)
	{
		const SSpireSettings s = sane(settings);
		return (unsigned)(def(spire).Capital ? s.GoalCapital : s.GoalLinked);
	}

	/// Open for building: its phase has come, and it is a capital spire or one of its links is online
	bool isOpen(int spire, const SSpireSettings &settings) const
	{
		if (!valid(spire))
			return false;
		const SSpireSettings s = sane(settings);
		const SSpireDef &d = def(spire);
		if ((int)d.Phase > s.OpenPhase)
			return false;
		if (d.Capital)
			return true;
		const SSpireLinks &links = spireLinks();
		for (int i = 0; i < links.Count[spire]; ++i)
			if (isOnline(links.Index[spire][i]))
				return true;
		return false;
	}

	/// What can be done with a spire now. Online even when its phase is above the open one; an invalid index is later.
	TSpireStage stage(int spire, const SSpireSettings &settings) const
	{
		if (!valid(spire))
			return SpireLater;
		if (isOnline(spire))
			return SpireOnline;
		const SSpireSettings s = sane(settings);
		if ((int)def(spire).Phase > s.OpenPhase)
			return SpireLater;
		return isOpen(spire, s) ? SpireOpen : SpireClosed;
	}

	/// Batches that the other side is ahead of the owner of an online spire (0 or less: not ahead; 0 for a spire that is not online)
	int64_t lead(int spire) const
	{
		if (!valid(spire) || !isOnline(spire))
			return 0;
		const SSpireState &s = _State[spire];
		return s.Owner == SpireSideKami ? (int64_t)s.Karavan - (int64_t)s.Kami : (int64_t)s.Kami - (int64_t)s.Karavan;
	}

	/// The side that is taking an online spire (the other one than its owner), SpireSideNone if there is no owner
	static unsigned otherSide(unsigned side)
	{
		return side == SpireSideKami ? (unsigned)SpireSideKaravan : side == SpireSideKaravan ? (unsigned)SpireSideKami : (unsigned)SpireSideNone;
	}

	/// The percent that a batch of a side counts more at an online spire: LinkPercent for each linked spire that is online and owned
	/// by the side, LinkMaxPercent at most. 0 at a spire that is not online (being built).
	unsigned linkStrength(int spire, unsigned side, const SSpireSettings &settings) const
	{
		if (!valid(spire) || !isOnline(spire) || (side != SpireSideKami && side != SpireSideKaravan))
			return 0;
		const SSpireSettings set = sane(settings);
		const SSpireLinks &links = spireLinks();
		unsigned n = 0;
		for (int i = 0; i < links.Count[spire]; ++i)
		{
			const int l = links.Index[spire][i];
			if (isOnline(l) && _State[l].Owner == side)
				++n;
		}
		const uint64_t percent = (uint64_t)n * (unsigned)set.LinkPercent;
		return (unsigned)std::min<uint64_t>(percent, (unsigned)set.LinkMaxPercent);
	}

	bool takeoverRunning(int spire) const { return valid(spire) && isOnline(spire) && _State[spire].TakeoverDate != 0; }

	/// Seconds until the running takeover ends: at least 1 while it runs, 0 when none runs. A clock that went back lengthens it.
	unsigned takeoverLeft(int spire, unsigned now, const SSpireSettings &settings) const
	{
		if (!takeoverRunning(spire))
			return 0;
		const int64_t end = (int64_t)_State[spire].TakeoverDate + (int64_t)sane(settings).TakeoverHours * 3600;
		return clampSeconds(end - (int64_t)now, 1);
	}

	/// Seconds until a takeover can start at an online spire, 0 when it can (or when the spire is not online)
	unsigned calmLeft(int spire, unsigned now, const SSpireSettings &settings) const
	{
		if (!valid(spire) || !isOnline(spire))
			return 0;
		const int64_t end = (int64_t)_State[spire].OwnerDate + (int64_t)sane(settings).CalmHours * 3600;
		return clampSeconds(end - (int64_t)now, 0);
	}

	/// The indices of the spires that are online
	std::vector<int> online() const
	{
		std::vector<int> v;
		for (int i = 0; i < (int)NbSpires; ++i)
			if (isOnline(i))
				v.push_back(i);
		return v;
	}

	/// The number of online spires that a side owns
	unsigned countOwned(unsigned side) const
	{
		unsigned n = 0;
		for (int i = 0; i < (int)NbSpires; ++i)
			if (isOnline(i) && _State[i].Owner == side)
				++n;
		return n;
	}

	/// True when a side owns every spire of a land (fyros, matis, tryker, zorai or roots)
	bool holdsFullLand(unsigned side, const std::string &land) const
	{
		if (side != SpireSideKami && side != SpireSideKaravan)
			return false;
		unsigned n = 0;
		for (int i = 0; i < (int)NbSpires; ++i)
		{
			if (land != def(i).Land)
				continue;
			if (!isOnline(i) || _State[i].Owner != side)
				return false;
			++n;
		}
		return n != 0;
	}

	//-------------------------------------------------------------------------
	// changes

	/// Hands in batches for a side (they count more at a spire that stands, see linkStrength). why gets the reason of a refusal. SpireCameOnline: it reached its goal with this; SpireTakeoverStarted
	/// and SpireTakeoverStopped: this hand-in made the other side lead enough, or took the lead away; SpireOwnerChanged: it was online
	/// and a takeover ended with this (only with 0 hours of takeover).
	TSpireResult add(int spire, unsigned side, unsigned batches, unsigned now, const SSpireSettings &settings, std::string *why = 0)
	{
		if (!valid(spire))
			return refuse(why, "unknown spire");
		if (side != SpireSideKami && side != SpireSideKaravan)
			return refuse(why, "not a side (kami or karavan)");
		if (batches == 0)
			return refuse(why, "0 batches");
		if (!isOnline(spire) && !isOpen(spire, settings))
			return refuse(why, "not open yet (its phase has not come, or no linked spire is online)");
		if (now == 0)
			now = 1;
		SSpireState &s = _State[spire];
		unsigned &mine = side == SpireSideKami ? s.Kami : s.Karavan;
		unsigned &rest = side == SpireSideKami ? s.KamiRest : s.KaravanRest;
		// at a spire that stands the batches count more for the links held now (before this hand-in); the fraction is kept in the rest
		// so that single batches and one big hand-in give the same total. At a spire being built every batch counts 1.
		const uint64_t credit = (uint64_t)batches * (100 + linkStrength(spire, side, settings)) + rest;
		const uint64_t add = credit / 100;
		if ((uint64_t)mine + add > 0xffffffffull)
		{
			mine = 0xffffffffu;
			rest = 0;
		}
		else
		{
			mine = (unsigned)(mine + add);
			rest = (unsigned)(credit % 100);
		}
		touch();
		if (!isOnline(spire))
			return checkOnline(spire, goal(spire, settings), now, side) ? SpireCameOnline : SpireAdded;
		// the owner does not change because of the totals: only a takeover does that
		return evaluate(spire, now, settings);
	}

	/// Time passing or a setting changed: a spire that is not online but has reached its goal (the goal was lowered) comes online.
	/// Then Kami and Karavan being equal, the owner is Kami (nobody completed it). The spires that came online.
	/// The online spires are evaluated too (takeovers starting, stopping or ending): events, if given, gets each change, the ones
	/// that came online included.
	std::vector<int> update(unsigned now, const SSpireSettings &settings, std::vector<SSpireEvent> *events = 0)
	{
		std::vector<int> v;
		if (now == 0)
			now = 1;
		for (int i = 0; i < (int)NbSpires; ++i)
		{
			if (!isOnline(i))
			{
				if (checkOnline(i, goal(i, settings), now, SpireSideNone))
				{
					v.push_back(i);
					if (events)
						events->push_back(SSpireEvent(i, SpireCameOnline));
				}
				continue;
			}
			const TSpireResult r = evaluate(i, now, settings);
			if (events && r != SpireAdded)
				events->push_back(SSpireEvent(i, r));
		}
		return v;
	}

	/// Admin: sets the seconds left of the running takeover (false when none runs)
	bool setTakeoverLeft(int spire, unsigned seconds, unsigned now, const SSpireSettings &settings)
	{
		if (!takeoverRunning(spire))
			return false;
		if (now == 0)
			now = 1;
		const int64_t date = (int64_t)now + (int64_t)seconds - (int64_t)sane(settings).TakeoverHours * 3600;
		_State[spire].TakeoverDate = (unsigned)(date < 1 ? 1 : date);
		touch();
		return true;
	}

	/// Admin: sets the seconds left of the calm of an online spire (false when it is not online)
	bool setCalmLeft(int spire, unsigned seconds, unsigned now, const SSpireSettings &settings)
	{
		if (!valid(spire) || !isOnline(spire))
			return false;
		if (now == 0)
			now = 1;
		const int64_t date = (int64_t)now + (int64_t)seconds - (int64_t)sane(settings).CalmHours * 3600;
		_State[spire].OwnerDate = (unsigned)(date < 1 ? 1 : date);
		touch();
		return true;
	}

	/// Once per UTC day both totals of each online spire lose DrainPercent percent (at least 1 while there is something, so that
	/// small totals do not stay for ever; never below 0). The owner is never touched: the loss cannot put one side above the
	/// other, and a tie keeps the owner. The first call only notes the day. The days missed are applied, up to MaxDrainDays.
	/// The number of days applied.
	unsigned drain(unsigned now, const SSpireSettings &settings)
	{
		const unsigned day = now / SecondsPerDay;
		if (day == 0 || day <= _LastDrainDay)
			return 0;
		const bool first = _LastDrainDay == 0;
		const unsigned days = first ? 0 : std::min(day - _LastDrainDay, (unsigned)MaxDrainDays);
		_LastDrainDay = day;
		touch();
		const unsigned pct = (unsigned)sane(settings).DrainPercent;
		for (unsigned d = 0; d < days && pct != 0; ++d)
		{
			for (int i = 0; i < (int)NbSpires; ++i)
			{
				if (!isOnline(i))
					continue;
				_State[i].Kami = drained(_State[i].Kami, pct);
				_State[i].Karavan = drained(_State[i].Karavan, pct);
			}
		}
		return days;
	}

	/// Notes today as drained without draining (the spires are not active: nothing drains while they are off)
	void skipDrain(unsigned now)
	{
		const unsigned day = now / SecondsPerDay;
		if (day > _LastDrainDay)
		{
			_LastDrainDay = day;
			touch();
		}
	}

	unsigned lastDrainDay() const { return _LastDrainDay; }

	//-------------------------------------------------------------------------
	// the daily limit: counted by account, so that other characters of the same player do not raise it

	/// The faction points that the characters of an account earned on a UTC day from hand-ins. When the last hand-in was on a later
	/// day (the clock went back) its points still count, so that a clock cannot be used to earn more.
	unsigned handInPoints(unsigned account, unsigned day) const
	{
		if (_HandInDay < day)
			return 0;
		const std::map<unsigned, unsigned>::const_iterator it = _HandIns.find(account);
		return it == _HandIns.end() ? 0 : it->second;
	}

	/// Adds points earned by an account. Only one day is kept: the first hand-in of a new day forgets the ones before.
	void addHandInPoints(unsigned account, unsigned day, unsigned points)
	{
		if (day > _HandInDay)
		{
			_HandIns.clear();
			_HandInDay = day;
		}
		unsigned &p = _HandIns[account];
		p = 0xffffffffu - p < points ? 0xffffffffu : p + points;
		_Dirty = true;
	}

	/// Admin: gives a spire to a side (it goes online if it was not), or takes it offline and clears its totals (SpireSideNone)
	bool setOwner(int spire, unsigned side, unsigned now)
	{
		if (!valid(spire) || side > SpireSideKaravan)
			return false;
		if (now == 0)
			now = 1;
		SSpireState &s = _State[spire];
		if (side == SpireSideNone)
		{
			s = SSpireState();
		}
		else
		{
			if (!isOnline(spire))
				s.OnlineDate = now;
			s.OwnerDate = now;	// a calm begins
			s.TakeoverDate = 0;
			s.Owner = side;
		}
		touchOwners();
		return true;
	}

	/// Admin: a spire as if nobody had touched it
	bool reset(int spire)
	{
		if (!valid(spire))
			return false;
		_State[spire] = SSpireState();
		touchOwners();
		return true;
	}

	void resetAll()
	{
		for (int i = 0; i < (int)NbSpires; ++i)
			_State[i] = SSpireState();
		touchOwners();
	}

	bool dirty() const { return _Dirty; }

	/// Raised by every change of anything a spire shows (totals, owner, dates, online): what a watcher of the Spires window compares
	unsigned revision() const { return _Revision; }
	/// Raised only when an online state or an owner changed (what the bonuses of the players depend on)
	unsigned ownersRevision() const { return _OwnersRevision; }
	void clearDirty() { _Dirty = false; }

	//-------------------------------------------------------------------------
	// the file

	/// The text of the file: a header line, the last drained day, then a line per spire that has something, fields separated by tabs:
	///   @DRAIN day
	///   name kami karavan owner(0-2) onlineDate ownerDate takeoverDate kamiRest karavanRest
	/// and a line per account that handed in on the last day with hand-ins:
	///   @HANDIN day account points
	/// (files from before the takeovers have 6 fields, from before the links 7: what is missing is read as 0)
	std::string serialize() const
	{
		std::ostringstream o;
		o << "SPIRES 1\n";
		if (_LastDrainDay != 0)
			o << "@DRAIN\t" << _LastDrainDay << '\n';
		for (int i = 0; i < (int)NbSpires; ++i)
		{
			const SSpireState &s = _State[i];
			if (s.Kami == 0 && s.Karavan == 0 && s.Owner == SpireSideNone && s.OnlineDate == 0)
				continue;
			o << def(i).Name << '\t' << s.Kami << '\t' << s.Karavan << '\t' << s.Owner << '\t' << s.OnlineDate << '\t' << s.OwnerDate << '\t' << s.TakeoverDate << '\t' << s.KamiRest << '\t' << s.KaravanRest << '\n';
		}
		for (std::map<unsigned, unsigned>::const_iterator it = _HandIns.begin(); it != _HandIns.end(); ++it)
			o << "@HANDIN\t" << _HandInDay << '\t' << it->first << '\t' << it->second << '\n';
		return o.str();
	}

	/// Replaces the state with the one of a file. Lines that cannot be read, unknown spires and values that make no sense are skipped
	/// (the others are kept). The number of spires read; the dirty flag is left as it was.
	unsigned load(const std::string &text)
	{
		const bool wasDirty = _Dirty;
		for (int i = 0; i < (int)NbSpires; ++i)
			_State[i] = SSpireState();
		_LastDrainDay = 0;
		_HandInDay = 0;
		_HandIns.clear();
		bool seen[NbSpires] = { false };
		unsigned n = 0;
		std::istringstream in(text);
		std::string line;
		while (std::getline(in, line))
		{
			if (!line.empty() && line[line.size() - 1] == '\r')
				line.erase(line.size() - 1);
			if (line.empty() || line.compare(0, 6, "SPIRES") == 0)
				continue;
			std::vector<std::string> f;
			size_t start = 0;
			for (;;)
			{
				const size_t p = line.find('\t', start);
				f.push_back(line.substr(start, p == std::string::npos ? std::string::npos : p - start));
				if (p == std::string::npos)
					break;
				start = p + 1;
			}
			unsigned v[8];
			if (f[0] == "@DRAIN")
			{
				if (f.size() == 2 && number(f[1], v[0]))
					_LastDrainDay = v[0];
				continue;
			}
			if (f[0] == "@HANDIN")
			{
				// a line of an earlier day than another one is of no use
				if (f.size() == 4 && number(f[1], v[0]) && number(f[2], v[1]) && number(f[3], v[2]) && v[0] != 0 && v[0] >= _HandInDay)
				{
					if (v[0] > _HandInDay)
						_HandIns.clear();
					_HandInDay = v[0];
					_HandIns[v[1]] = v[2];
				}
				continue;
			}
			const int i = f[0].compare(0, 6, "spire_") == 0 ? find(f[0]) : (int)NotFound;
			if (!valid(i) || seen[i] || (f.size() != 6 && f.size() != 7 && f.size() != 9))
				continue;
			bool ok = true;
			v[5] = v[6] = v[7] = 0;
			for (unsigned k = 0; k < f.size() - 1; ++k)
				ok = ok && number(f[1 + k], v[k]);
			if (!ok || v[2] > SpireSideKaravan || v[6] > 99 || v[7] > 99)
				continue;
			SSpireState s;
			s.Kami = v[0];
			s.Karavan = v[1];
			s.OnlineDate = v[3];
			s.OwnerDate = v[4];
			s.TakeoverDate = s.OnlineDate == 0 ? 0 : v[5];
			s.KamiRest = s.OnlineDate == 0 ? 0 : v[6];
			s.KaravanRest = s.OnlineDate == 0 ? 0 : v[7];
			// an online spire has an owner (the higher total, Kami on a tie), a spire that is not online has none
			s.Owner = s.OnlineDate == 0 ? (unsigned)SpireSideNone : v[2] != SpireSideNone ? v[2] : (s.Karavan > s.Kami ? (unsigned)SpireSideKaravan : (unsigned)SpireSideKami);
			_State[i] = s;
			seen[i] = true;
			++n;
		}
		_Dirty = wasDirty;
		touchOwners();
		_Dirty = wasDirty;
		return n;
	}

private:
	SSpireState		_State[NbSpires];
	unsigned		_LastDrainDay;
	unsigned		_HandInDay;	///< the UTC day of _HandIns
	std::map<unsigned, unsigned>	_HandIns;	///< points earned that day from hand-ins, by account
	bool			_Dirty;
	unsigned		_Revision;
	unsigned		_OwnersRevision;

	void touch() { _Dirty = true; ++_Revision; }
	void touchOwners() { _Dirty = true; ++_Revision; ++_OwnersRevision; }

	static TSpireResult refuse(std::string *why, const char *reason)
	{
		if (why)
			*why = reason;
		return SpireRefused;
	}

	static unsigned clampSeconds(int64_t v, unsigned least)
	{
		return v < (int64_t)least ? least : v > 0xffffffffll ? 0xffffffffu : (unsigned)v;
	}

	/// The rules of the takeover for an online spire. Starts one when the other side leads by TakeoverLead and the calm is over,
	/// stops it when the lead is less than TakeoverStop, changes the owner when it has run for TakeoverHours (a new calm begins). The
	/// lead falling below TakeoverLead but not below TakeoverStop does not stop a running takeover. SpireAdded when nothing changed.
	TSpireResult evaluate(int spire, unsigned now, const SSpireSettings &settings)
	{
		if (!valid(spire) || !isOnline(spire))
			return SpireAdded;
		const SSpireSettings set = sane(settings);
		SSpireState &s = _State[spire];
		const int64_t lead = this->lead(spire);
		if (s.TakeoverDate == 0)
		{
			if (lead < (int64_t)set.TakeoverLead || (int64_t)now < (int64_t)s.OwnerDate + (int64_t)set.CalmHours * 3600)
				return SpireAdded;
			s.TakeoverDate = now == 0 ? 1 : now;
			touch();
			if (set.TakeoverHours != 0)
				return SpireTakeoverStarted;
		}
		else
		{
			if (lead < (int64_t)set.TakeoverStop)
			{
				s.TakeoverDate = 0;
				touch();
				return SpireTakeoverStopped;
			}
			if ((int64_t)now < (int64_t)s.TakeoverDate + (int64_t)set.TakeoverHours * 3600)
				return SpireAdded;
		}
		s.Owner = otherSide(s.Owner);
		s.OwnerDate = now;
		s.TakeoverDate = 0;
		touchOwners();
		return SpireOwnerChanged;
	}

	/// Brings a spire online when its totals reach the goal. The higher total owns it; on a tie it is the side that completed it
	/// (lastSide), or Kami when nobody did (the goal was lowered).
	bool checkOnline(int spire, unsigned goalValue, unsigned now, unsigned lastSide)
	{
		SSpireState &s = _State[spire];
		if (s.OnlineDate != 0 || (uint64_t)s.Kami + s.Karavan < goalValue || (s.Kami == 0 && s.Karavan == 0))
			return false;
		s.OnlineDate = now;
		s.OwnerDate = now;
		if (s.Kami != s.Karavan)
			s.Owner = s.Kami > s.Karavan ? (unsigned)SpireSideKami : (unsigned)SpireSideKaravan;
		else
			s.Owner = lastSide != SpireSideNone ? lastSide : (unsigned)SpireSideKami;
		touchOwners();
		return true;
	}

	/// A total after a day of drain: loses pct percent, rounded up so that a small total goes down too, never below 0
	static unsigned drained(unsigned total, unsigned pct)
	{
		const uint64_t loss = ((uint64_t)total * pct + 99) / 100;
		return loss >= total ? 0 : (unsigned)(total - loss);
	}

	static bool number(const std::string &s, unsigned &out)
	{
		if (s.empty() || s.size() > 10 || s.find_first_not_of("0123456789") != std::string::npos)
			return false;
		const unsigned long long v = strtoull(s.c_str(), NULL, 10);
		if (v > 0xffffffffull)
			return false;
		out = (unsigned)v;
		return true;
	}

	static std::string lower(std::string s)
	{
		for (size_t i = 0; i < s.size(); ++i)
			if (s[i] >= 'A' && s[i] <= 'Z')
				s[i] = (char)(s[i] - 'A' + 'a');
		return s;
	}

	static std::string withoutPrefix(const std::string &s)
	{
		return s.compare(0, 6, "spire_") == 0 ? s.substr(6) : s;
	}
};

#endif // RY_SPIRE_STORE_H
