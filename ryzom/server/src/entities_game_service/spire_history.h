// Classic+: what the Spires tab of the Hall of Fame shows, without any link to the game so that it can be tested alone.
// It keeps, for each character that handed in batches at the faction spires, the real batches handed in (all time and this month,
// for each spire and side: never the bonus that the links add), the faction points ever earned for Kami and for Karavan, and the
// history of the spires (came online, changed owner, takeover started or stopped). The lists are the top 25 with the own rank.
// See spire_manager.h for what feeds it and how it is saved.

#ifndef RY_SPIRE_HISTORY_H
#define RY_SPIRE_HISTORY_H

#include <algorithm>
#include <cstdlib>
#include <map>
#include <sstream>
#include <stdint.h>
#include <string>
#include <vector>

#include "character_key.h"
#include "spire_store.h"

/// What happened to a spire (the numbers are those of the protocol: CHallOfFameSpireListMsg)
enum TSpireHistoryWhat { SpireHistOnline = 1, SpireHistOwnerChanged, SpireHistTakeoverStarted, SpireHistTakeoverStopped };

/// A line of a list of contributors or points
struct SSpireHistoryRow
{
	SSpireHistoryRow() : Race(0), Cult(0), Value(0) {}

	std::string	Name;
	unsigned	Race;
	unsigned	Cult;
	unsigned	Value;
};

/// A thing that happened to a spire
struct SSpireHistoryEvent
{
	SSpireHistoryEvent() : Spire(0), What(0), Side(0), Date(0) {}

	int			Spire;	///< index in the table of spires
	unsigned	What;	///< TSpireHistoryWhat
	unsigned	Side;	///< online and owner changed: the new owner; takeover started: the attacker; takeover stopped: the owner that keeps it
	unsigned	Date;	///< seconds since 1970 (UTC)
};

class CSpireHistory
{
public:
	enum { NbSpires = NbSpireDefs, MaxEvents = 1000, MaxRows = 25, MaxEventRows = 50 };

	/// the lists of contributors
	enum TList { ListAllTime = 0, ListMonth = 1 };

	CSpireHistory() : _Dirty(false) {}

	//-------------------------------------------------------------------------
	// what feeds it

	/// A character handed in batches (the real number) for a side at a spire. Its name, race and cult are the ones it has now.
	/// month is the current month (yyyymm): the totals of another month start again from 0. False if something makes no sense.
	bool addBatches(const std::string &eid, const std::string &name, unsigned race, unsigned cult, int spire, unsigned side, unsigned batches, unsigned month)
	{
		if (eid.empty() || !CSpireStore::valid(spire) || (side != SpireSideKami && side != SpireSideKaravan) || batches == 0)
			return false;
		SPerson &p = _People[characterKey(clean(eid))];
		identify(p, name, race, cult);
		if (p.Month != month)
		{
			for (int i = 0; i < (int)NbSpires; ++i)
				p.Month_[i][0] = p.Month_[i][1] = 0;
			p.Month = month;
		}
		p.All[spire][side - 1] = saturate(p.All[spire][side - 1], batches);
		p.Month_[spire][side - 1] = saturate(p.Month_[spire][side - 1], batches);
		_Dirty = true;
		return true;
	}

	/// The faction points that a character earned in all (set, not added). Nothing is made for a character with none.
	void setPoints(const std::string &eid, const std::string &name, unsigned race, unsigned cult, unsigned kami, unsigned karavan)
	{
		if (eid.empty())
			return;
		const std::string key = characterKey(clean(eid));
		std::map<std::string, SPerson>::iterator it = _People.find(key);
		if (it == _People.end())
		{
			if (kami == 0 && karavan == 0)
				return;
			it = _People.insert(std::make_pair(key, SPerson())).first;
		}
		SPerson &p = it->second;
		const std::string n = clean(name);
		if (p.Name == n && p.Race == race && p.Cult == cult && p.Points[0] == kami && p.Points[1] == karavan)
			return;
		identify(p, name, race, cult);
		p.Points[0] = kami;
		p.Points[1] = karavan;
		_Dirty = true;
	}

	/// Appends something that happened to a spire. The oldest events go when there are more than MaxEvents.
	bool addEvent(int spire, unsigned what, unsigned side, unsigned date)
	{
		if (!CSpireStore::valid(spire) || what < SpireHistOnline || what > SpireHistTakeoverStopped || (side != SpireSideKami && side != SpireSideKaravan))
			return false;
		SSpireHistoryEvent e;
		e.Spire = spire;
		e.What = what;
		e.Side = side;
		e.Date = date;
		_Events.push_back(e);
		if (_Events.size() > (size_t)MaxEvents)
			_Events.erase(_Events.begin(), _Events.begin() + (_Events.size() - MaxEvents));
		_Dirty = true;
		return true;
	}

	/// Forgets everything
	void clear()
	{
		_People.clear();
		_Events.clear();
		_Dirty = true;
	}

	//-------------------------------------------------------------------------
	// queries

	/// The best contributors, highest first, ties by name, at most MaxRows; those with 0 are not listed.
	/// list: ListAllTime or ListMonth (the totals of month); side: 0 both, SpireSideKami or SpireSideKaravan; spire: -1 all or an index.
	/// ownRank (0 if the character has 0 or is not known) and ownValue are those of eid, whatever its place.
	std::vector<SSpireHistoryRow> contributors(unsigned list, unsigned side, int spire, unsigned month, const std::string &eid, unsigned &ownRank, unsigned &ownValue) const
	{
		std::vector<SEntry> all;
		for (std::map<std::string, SPerson>::const_iterator it = _People.begin(); it != _People.end(); ++it)
		{
			const SPerson &p = it->second;
			uint64_t v = 0;
			for (int i = 0; i < (int)NbSpires; ++i)
			{
				if (spire >= 0 && i != spire)
					continue;
				for (unsigned k = 0; k < 2; ++k)
					if (side == 0 || side == k + 1)
						v += list == ListMonth ? (p.Month == month ? p.Month_[i][k] : 0) : p.All[i][k];
			}
			if (v != 0)
				all.push_back(SEntry(&it->first, &p, v > 0xffffffffull ? 0xffffffffu : (unsigned)v));
		}
		return top(all, eid, ownRank, ownValue);
	}

	/// The same for the faction points ever earned (side 0: both added together)
	std::vector<SSpireHistoryRow> points(unsigned side, const std::string &eid, unsigned &ownRank, unsigned &ownValue) const
	{
		std::vector<SEntry> all;
		for (std::map<std::string, SPerson>::const_iterator it = _People.begin(); it != _People.end(); ++it)
		{
			const SPerson &p = it->second;
			uint64_t v = 0;
			for (unsigned k = 0; k < 2; ++k)
				if (side == 0 || side == k + 1)
					v += p.Points[k];
			if (v != 0)
				all.push_back(SEntry(&it->first, &p, v > 0xffffffffu ? 0xffffffffu : (unsigned)v));
		}
		return top(all, eid, ownRank, ownValue);
	}

	/// The last events, newest first, at most MaxEventRows; spire -1 for all, side 0 for both
	std::vector<SSpireHistoryEvent> events(unsigned side, int spire) const
	{
		std::vector<SSpireHistoryEvent> r;
		for (size_t i = _Events.size(); i > 0 && r.size() < (size_t)MaxEventRows; --i)
		{
			const SSpireHistoryEvent &e = _Events[i - 1];
			if ((spire < 0 || e.Spire == spire) && (side == 0 || e.Side == side))
				r.push_back(e);
		}
		return r;
	}

	size_t personCount() const { return _People.size(); }
	size_t eventCount() const { return _Events.size(); }

	bool dirty() const { return _Dirty; }
	void clearDirty() { _Dirty = false; }

	//-------------------------------------------------------------------------
	// the file

	/// The text of the file, fields separated by tabs, spires by name:
	///   SPIRE_HISTORY 1
	///   P eid name race cult month kamiPoints karavanPoints		(a character; the B lines that follow are its own)
	///   B spire side allTime thisMonth							(batches handed in for a side at a spire)
	///   E spire what side date									(an event, oldest first)
	std::string serialize() const
	{
		std::ostringstream o;
		o << "SPIRE_HISTORY 1\n";
		for (std::map<std::string, SPerson>::const_iterator it = _People.begin(); it != _People.end(); ++it)
		{
			const SPerson &p = it->second;
			o << "P\t" << it->first << '\t' << p.Name << '\t' << p.Race << '\t' << p.Cult << '\t' << p.Month << '\t' << p.Points[0] << '\t' << p.Points[1] << '\n';
			for (int i = 0; i < (int)NbSpires; ++i)
				for (unsigned k = 0; k < 2; ++k)
					if (p.All[i][k] != 0 || p.Month_[i][k] != 0)
						o << "B\t" << CSpireStore::def(i).Name << '\t' << (k + 1) << '\t' << p.All[i][k] << '\t' << p.Month_[i][k] << '\n';
		}
		for (size_t i = 0; i < _Events.size(); ++i)
			o << "E\t" << CSpireStore::def(_Events[i].Spire).Name << '\t' << _Events[i].What << '\t' << _Events[i].Side << '\t' << _Events[i].Date << '\n';
		return o.str();
	}

	/// Replaces everything with what a file holds. Lines that cannot be read and unknown spires are skipped (the others are kept).
	/// Older files have one entry of a character per front end that it logged in through: they become one (see character_key.h).
	/// The number of characters read; the dirty flag is left as it was.
	unsigned load(const std::string &text)
	{
		const bool wasDirty = _Dirty;
		_People.clear();
		_Events.clear();
		SPerson *current = NULL;
		bool currentMonth = false;	// the entry read is of the month that the character has now
		std::istringstream in(text);
		std::string line;
		while (std::getline(in, line))
		{
			if (!line.empty() && line[line.size() - 1] == '\r')
				line.erase(line.size() - 1);
			std::vector<std::string> f = split(line);
			if (f.empty())
				continue;
			unsigned v[4];
			if (f[0] == "P")
			{
				current = NULL;
				if (f.size() < 8 || f[1].empty() || !number(f[3], v[0]) || !number(f[4], v[1]) || !number(f[5], v[2]) || !number(f[6], v[3]))
					continue;
				unsigned karavan;
				if (!number(f[7], karavan))
					continue;
				// a new character has the values of SPerson(); of an entry already read, the batches are added up, the points are
				// the highest (each entry has all that was earned when it was written) and the totals of the last month count
				SPerson &p = _People[characterKey(f[1])];
				p.Name = f[2];
				p.Race = v[0];
				p.Cult = v[1];
				if (v[2] > p.Month)
				{
					for (int i = 0; i < (int)NbSpires; ++i)
						p.Month_[i][0] = p.Month_[i][1] = 0;
					p.Month = v[2];
				}
				currentMonth = v[2] == p.Month;
				p.Points[0] = std::max(p.Points[0], v[3]);
				p.Points[1] = std::max(p.Points[1], karavan);
				current = &p;
			}
			else if (f[0] == "B")
			{
				unsigned side, all, month;
				const int spire = f.size() >= 5 ? CSpireStore::find(f[1]) : (int)CSpireStore::NotFound;
				if (current == NULL || !CSpireStore::valid(spire) || !number(f[2], side) || (side != SpireSideKami && side != SpireSideKaravan) || !number(f[3], all) || !number(f[4], month))
					continue;
				current->All[spire][side - 1] = saturate(current->All[spire][side - 1], all);
				if (currentMonth)
					current->Month_[spire][side - 1] = saturate(current->Month_[spire][side - 1], month);
			}
			else if (f[0] == "E")
			{
				unsigned what, side, date;
				const int spire = f.size() >= 5 ? CSpireStore::find(f[1]) : (int)CSpireStore::NotFound;
				if (!CSpireStore::valid(spire) || !number(f[2], what) || !number(f[3], side) || !number(f[4], date))
					continue;
				addEvent(spire, what, side, date);
			}
		}
		_Dirty = wasDirty;
		return (unsigned)_People.size();
	}

private:
	struct SPerson
	{
		SPerson() : Race(0), Cult(0), Month(0)
		{
			for (int i = 0; i < (int)NbSpires; ++i)
				All[i][0] = All[i][1] = Month_[i][0] = Month_[i][1] = 0;
			Points[0] = Points[1] = 0;
		}

		std::string	Name;
		unsigned	Race;
		unsigned	Cult;
		unsigned	Month;					///< the month (yyyymm) that Month_ belongs to
		unsigned	All[NbSpires][2];		///< batches handed in, by spire and side (Kami, Karavan)
		unsigned	Month_[NbSpires][2];	///< the same in the month Month
		unsigned	Points[2];				///< faction points ever earned for Kami and Karavan
	};

	struct SEntry
	{
		SEntry(const std::string *e, const SPerson *p, unsigned v) : Eid(e), Person(p), Value(v) {}

		const std::string	*Eid;
		const SPerson		*Person;
		unsigned			Value;
	};

	static bool before(const SEntry &a, const SEntry &b)
	{
		if (a.Value != b.Value)
			return a.Value > b.Value;
		if (a.Person->Name != b.Person->Name)
			return a.Person->Name < b.Person->Name;
		return *a.Eid < *b.Eid;
	}

	static std::vector<SSpireHistoryRow> top(std::vector<SEntry> &all, const std::string &eid, unsigned &ownRank, unsigned &ownValue)
	{
		std::sort(all.begin(), all.end(), before);
		ownRank = 0;
		ownValue = 0;
		const std::string key = characterKey(clean(eid));
		for (size_t i = 0; i < all.size(); ++i)
			if (*all[i].Eid == key)
			{
				ownRank = (unsigned)i + 1;
				ownValue = all[i].Value;
				break;
			}
		std::vector<SSpireHistoryRow> rows;
		for (size_t i = 0; i < all.size() && i < (size_t)MaxRows; ++i)
		{
			SSpireHistoryRow r;
			r.Name = all[i].Person->Name;
			r.Race = all[i].Person->Race;
			r.Cult = all[i].Person->Cult;
			r.Value = all[i].Value;
			rows.push_back(r);
		}
		return rows;
	}

	static void identify(SPerson &p, const std::string &name, unsigned race, unsigned cult)
	{
		p.Name = clean(name);
		p.Race = race;
		p.Cult = cult;
	}

	/// a text without what the file could not keep: tabs and line ends
	static std::string clean(const std::string &s)
	{
		std::string r;
		for (size_t i = 0; i < s.size(); ++i)
			if (s[i] != '\t' && s[i] != '\n' && s[i] != '\r')
				r += s[i];
		return r;
	}

	static unsigned saturate(unsigned a, unsigned b)
	{
		return b > 0xffffffffu - a ? 0xffffffffu : a + b;
	}

	/// the fields of a line, the empty ones too
	static std::vector<std::string> split(const std::string &line)
	{
		std::vector<std::string> f;
		if (line.empty())
			return f;
		size_t start = 0;
		for (;;)
		{
			const size_t tab = line.find('\t', start);
			if (tab == std::string::npos)
			{
				f.push_back(line.substr(start));
				break;
			}
			f.push_back(line.substr(start, tab - start));
			start = tab + 1;
		}
		return f;
	}

	/// an unsigned number of digits only that fits in 32 bits
	static bool number(const std::string &s, unsigned &out)
	{
		if (s.empty() || s.size() > 10)
			return false;
		for (size_t i = 0; i < s.size(); ++i)
			if (s[i] < '0' || s[i] > '9')
				return false;
		const unsigned long long v = strtoull(s.c_str(), NULL, 10);
		if (v > 0xffffffffull)
			return false;
		out = (unsigned)v;
		return true;
	}

	std::map<std::string, SPerson>	_People;	///< by entity id
	std::vector<SSpireHistoryEvent>	_Events;	///< oldest first
	bool							_Dirty;
};

#endif // RY_SPIRE_HISTORY_H
