// Classic+: the records of the Hall of Fame, without any link to the game so that it can be tested alone:
//  - skill milestones (a skill of a character reaching 100/150/200/250) and points milestones (a character reaching 500/1000/2000/3000
//    achievement points, kept as records of the pseudo skill PointsKey): the first and the fastest
//  - the achievement points of each character (the ranking)
//  - the monthly totals of each character (skill levels gained, achievement points, missions, Kami fame, Karavan fame, all fame) of the current month, and the champions
//    (top 3 of each list) of the months that ended
// See hall_of_fame.h for what feeds it and how it is saved.

#ifndef RY_HALL_OF_FAME_STORE_H
#define RY_HALL_OF_FAME_STORE_H

#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "../character_key.h"

/// One milestone: a character whose skill reached a level (for the first time)
struct SHofRecord
{
	SHofRecord() : Race(0), Cult(0), Level(0), Date(0), Played(0) {}

	std::string		Eid;
	std::string		Name;		///< utf8, without the shard
	unsigned		Race;		///< CHallOfFameStore::Fyros .. Zorai
	unsigned		Cult;		///< CHallOfFameStore::Kami .. Neutral, at that moment
	std::string		Skill;		///< SKILLS enum name (CHallOfFameStore::PointsKey for the achievement points)
	unsigned		Level;		///< one of CHallOfFameStore::levels() (CHallOfFameStore::pointsLevels() for the points)
	unsigned		Date;		///< seconds since 1970 (UTC)
	unsigned		Played;		///< played time of the character at that moment, in seconds
};

/// What the window asks for
struct SHofFilter
{
	SHofFilter() : Race(0), Cult(0), Level(250), Fastest(false) {}

	std::string		Skill;		///< SKILLS enum name, empty for any skill
	unsigned		Race;		///< 0 for any race
	unsigned		Cult;		///< 0 for any cult
	unsigned		Level;
	bool			Fastest;	///< false: the first to reach (by date), true: the fastest (by played time)
};

/// The achievement points of a character now
struct SHofPoints
{
	SHofPoints() : Race(0), Cult(0), Points(0), Date(0) {}

	std::string		Eid;
	std::string		Name;
	unsigned		Race;
	unsigned		Cult;
	unsigned		Points;
	unsigned		Date;		///< when the points last changed (the one that got there first is ranked first)
};

/// The month lists: what is counted each month
enum THofMonthList { HofMonthProgress = 0, HofMonthAchPoints, HofMonthMissions, HofMonthFameKami, HofMonthFameKaravan, HofMonthFameAll, HofNbMonthLists };

/// The totals of a character in the current month (the fame lists are raw sums: 6000 per displayed fame point)
struct SHofMonthly
{
	SHofMonthly() : Race(0), Cult(0) { for (unsigned i = 0; i < HofNbMonthLists; ++i) Value[i] = 0; }

	std::string		Eid;
	std::string		Name;
	unsigned		Race;
	unsigned		Cult;
	unsigned		Value[HofNbMonthLists];
};

/// One of the three best of a list of a month that ended
struct SHofChampion
{
	SHofChampion() : Month(0), List(0), Rank(0), Race(0), Cult(0), Value(0) {}

	unsigned		Month;		///< yyyymm
	unsigned		List;		///< THofMonthList
	unsigned		Rank;		///< 1..3
	std::string		Name;
	unsigned		Race;
	unsigned		Cult;
	unsigned		Value;
};

class CHallOfFameStore
{
public:
	enum { Fyros = 1, Matis, Tryker, Zorai };
	enum { Kami = 1, Karavan, Neutral };

	/// Entries kept for each (skill, level): the first ones by date and the fastest ones by played time (an entry
	/// in either list is kept), which is all that the lists of the window can show
	static const unsigned KeepFirst = 100;
	static const unsigned KeepFastest = 100;
	/// Rows of a list
	static const unsigned ListSize = 25;
	/// Champions kept for each list of a month
	static const unsigned NbChampions = 3;

	/// The skill name that the records of the achievement points have
	static const char *pointsKey() { return "@POINTS"; }

	CHallOfFameStore() : _Dirty(false), _Month(0) {}

	/// The levels that are recorded
	static const std::vector<unsigned> &levels()
	{
		static std::vector<unsigned> l;
		if (l.empty())
		{
			l.push_back(100);
			l.push_back(150);
			l.push_back(200);
			l.push_back(250);
		}
		return l;
	}

	/// The levels of the achievement points that are recorded
	static const std::vector<unsigned> &pointsLevels()
	{
		static std::vector<unsigned> l;
		if (l.empty())
		{
			l.push_back(500);
			l.push_back(1000);
			l.push_back(2000);
			l.push_back(3000);
		}
		return l;
	}

	/// The key of the points of an account (the points are the account's): "A<user id>", or "fake:<name>" for the test commands
	static bool isAccountKey(const std::string &eid)
	{
		return eid.compare(0, 5, "fake:") == 0 || (eid.size() > 1 && eid[0] == 'A' && eid.find_first_not_of("0123456789", 1) == std::string::npos);
	}

	static bool isLevel(unsigned level)
	{
		const std::vector<unsigned> &l = levels();
		return std::find(l.begin(), l.end(), level) != l.end();
	}

	static bool isPointsLevel(unsigned level)
	{
		const std::vector<unsigned> &l = pointsLevels();
		return std::find(l.begin(), l.end(), level) != l.end();
	}

	/// Adds a record. False when it is refused (not a recorded level, no skill, bad race or cult), already known
	/// (same character, skill and level, unless the new one is of an earlier date) or too slow and too late to be kept.
	bool add(SHofRecord r)
	{
		const bool points = r.Skill == pointsKey();
		if (points && !isAccountKey(r.Eid))
			return false;	// (the points records are one per account; old ones keyed by character are dropped)
		if (!(points ? isPointsLevel(r.Level) : isLevel(r.Level)) || r.Skill.empty() || r.Eid.empty() || !validIdentity(r.Race, r.Cult))
			return false;
		clean(r.Eid);
		r.Eid = characterKey(r.Eid);
		clean(r.Name);
		clean(r.Skill);
		std::vector<SHofRecord> &v = _Records[std::make_pair(r.Skill, r.Level)];
		for (size_t i = 0; i < v.size(); ++i)
			if (v[i].Eid == r.Eid)
			{
				if (r.Date >= v[i].Date)
					return false;
				v[i] = r;
				_Dirty = true;
				return true;
			}
		v.push_back(r);
		const size_t before = v.size();
		prune(v);
		bool kept = false;
		for (size_t i = 0; i < v.size(); ++i)
			if (v[i].Eid == r.Eid)
				kept = true;
		if (kept || v.size() != before)
			_Dirty = true;
		return kept;
	}

	/// The rows of a list, best first, at most ListSize
	std::vector<SHofRecord> query(const SHofFilter &f) const
	{
		std::vector<SHofRecord> rows;
		for (TRecords::const_iterator it = _Records.begin(); it != _Records.end(); ++it)
		{
			if (it->first.second != f.Level)
				continue;
			if (!f.Skill.empty() && it->first.first != f.Skill)
				continue;
			for (size_t i = 0; i < it->second.size(); ++i)
			{
				const SHofRecord &r = it->second[i];
				if ((f.Race != 0 && r.Race != f.Race) || (f.Cult != 0 && r.Cult != f.Cult))
					continue;
				rows.push_back(r);
			}
		}
		std::sort(rows.begin(), rows.end(), f.Fastest ? lessFastest : lessFirst);
		if (rows.size() > ListSize)
			rows.resize(ListSize);
		return rows;
	}

	/// The skills that have at least one record, in alphabetical order of their names
	std::vector<std::string> skills() const
	{
		std::set<std::string> s;
		for (TRecords::const_iterator it = _Records.begin(); it != _Records.end(); ++it)
			if (!it->second.empty() && it->first.first != pointsKey())
				s.insert(it->first.first);
		return std::vector<std::string>(s.begin(), s.end());
	}

	//-------------------------------------------------------------------------
	// achievement points

	/// Sets the points of a character (name, race and cult are the ones of now). 0 points take it off the ranking. The date of
	/// the entry changes only when the points do. True if something changed.
	bool setPoints(SHofPoints p, unsigned now)
	{
		if (p.Eid.empty() || !validIdentity(p.Race, p.Cult))
			return false;
		clean(p.Eid);
		clean(p.Name);
		TPoints::iterator it = _Points.find(p.Eid);
		if (p.Points == 0)
		{
			if (it == _Points.end())
				return false;
			_Points.erase(it);
			_Dirty = true;
			return true;
		}
		if (it == _Points.end())
		{
			p.Date = now;
			_Points[p.Eid] = p;
			_Dirty = true;
			return true;
		}
		SHofPoints &old = it->second;
		if (old.Points == p.Points && old.Name == p.Name && old.Race == p.Race && old.Cult == p.Cult)
			return false;
		p.Date = (old.Points == p.Points) ? old.Date : now;
		old = p;
		_Dirty = true;
		return true;
	}

	/// The points of a character, 0 if it is not ranked
	unsigned pointsOf(const std::string &eid) const
	{
		TPoints::const_iterator it = _Points.find(eid);
		return it == _Points.end() ? 0 : it->second.Points;
	}

	/// The ranking by points, best first, at most ListSize rows. ownRank: the rank of the character eid in the same filter (0 when it
	/// is not in it), ownPoints its points.
	std::vector<SHofPoints> queryPoints(unsigned race, unsigned cult, const std::string &eid, unsigned &ownRank, unsigned &ownPoints) const
	{
		std::vector<SHofPoints> rows;
		for (TPoints::const_iterator it = _Points.begin(); it != _Points.end(); ++it)
		{
			if ((race != 0 && it->second.Race != race) || (cult != 0 && it->second.Cult != cult))
				continue;
			rows.push_back(it->second);
		}
		std::sort(rows.begin(), rows.end(), lessPoints);
		ownRank = 0;
		ownPoints = 0;
		for (size_t i = 0; i < rows.size(); ++i)
		{
			if (rows[i].Eid == eid)
			{
				ownRank = (unsigned)i + 1;
				ownPoints = rows[i].Points;
				break;
			}
		}
		if (rows.size() > ListSize)
			rows.resize(ListSize);
		return rows;
	}

	unsigned pointsCount() const { return (unsigned)_Points.size(); }

	//-------------------------------------------------------------------------
	// monthly totals

	/// The month (yyyymm, UTC) of a date in seconds since 1970
	static unsigned monthOf(unsigned date)
	{
		const time_t t = (time_t)date;
		const struct tm *g = gmtime(&t);
		return g ? (unsigned)((g->tm_year + 1900) * 100 + g->tm_mon + 1) : 0;
	}

	static unsigned nextMonth(unsigned month)
	{
		return (month % 100 >= 12) ? (month / 100 + 1) * 100 + 1 : month + 1;
	}

	static bool validMonth(unsigned month)
	{
		return month / 100 >= 2000 && month / 100 <= 9999 && month % 100 >= 1 && month % 100 <= 12;
	}

	/// The month the totals are of (0 before the first total or rollover)
	unsigned month() const { return _Month; }

	/// Time passing: when nowMonth is after the month of the totals, that month ends (its champions are kept, its totals dropped).
	/// True if a month ended.
	bool rollover(unsigned nowMonth)
	{
		if (!validMonth(nowMonth))
			return false;
		if (_Month == 0)
		{
			_Month = nowMonth;
			_Dirty = true;
			return false;
		}
		if (nowMonth <= _Month)
			return false;
		endMonth(nowMonth);
		return true;
	}

	/// Test: ends the current month now (as at midnight of the last day); the totals restart in the next month, which stays the
	/// current one until the clock reaches it. True if there was a month.
	bool closeMonth()
	{
		if (_Month == 0)
			return false;
		endMonth(nextMonth(_Month));
		return true;
	}

	/// Adds to a total of a character in the current month (name, race and cult are the ones of now). nowMonth: the month of the clock.
	bool addMonthly(const SHofMonthly &who, unsigned list, unsigned amount, unsigned nowMonth)
	{
		if (list >= HofNbMonthLists || amount == 0 || who.Eid.empty() || !validIdentity(who.Race, who.Cult))
			return false;
		rollover(nowMonth);
		if (_Month == 0)
			return false;
		SHofMonthly m = who;
		clean(m.Eid);
		m.Eid = characterKey(m.Eid);
		clean(m.Name);
		TMonthly::iterator it = _Monthly.find(m.Eid);
		if (it == _Monthly.end())
		{
			for (unsigned i = 0; i < HofNbMonthLists; ++i)
				m.Value[i] = 0;
			it = _Monthly.insert(std::make_pair(m.Eid, m)).first;
		}
		SHofMonthly &e = it->second;
		e.Name = m.Name;
		e.Race = m.Race;
		e.Cult = m.Cult;
		e.Value[list] = saturate(e.Value[list], amount);
		_Dirty = true;
		return true;
	}

	/// The current month's list, best first, at most ListSize rows (those that have a total only). The rows are SHofMonthly with
	/// the total of the list in Value[list]. ownRank: the rank of the character eid in the same filter (0 when it is not in it), ownValue its total.
	std::vector<SHofMonthly> queryMonthly(unsigned list, unsigned race, unsigned cult, const std::string &eid, unsigned &ownRank, unsigned &ownValue) const
	{
		std::vector<SHofMonthly> rows;
		ownRank = 0;
		ownValue = 0;
		if (list >= HofNbMonthLists)
			return rows;
		for (TMonthly::const_iterator it = _Monthly.begin(); it != _Monthly.end(); ++it)
		{
			if (it->second.Value[list] == 0 || (race != 0 && it->second.Race != race) || (cult != 0 && it->second.Cult != cult))
				continue;
			rows.push_back(it->second);
		}
		std::sort(rows.begin(), rows.end(), LessMonthly(list));
		const std::string key = characterKey(eid);
		for (size_t i = 0; i < rows.size(); ++i)
		{
			if (rows[i].Eid == key)
			{
				ownRank = (unsigned)i + 1;
				ownValue = rows[i].Value[list];
				break;
			}
		}
		if (rows.size() > ListSize)
			rows.resize(ListSize);
		return rows;
	}

	unsigned monthlyCount() const { return (unsigned)_Monthly.size(); }

	/// The most recent month that has champions, 0 if none
	unsigned lastChampionMonth() const
	{
		unsigned m = 0;
		for (size_t i = 0; i < _Champions.size(); ++i)
			m = std::max(m, _Champions[i].Month);
		return m;
	}

	/// The champions of a list of a month, by rank
	std::vector<SHofChampion> champions(unsigned month, unsigned list) const
	{
		std::vector<SHofChampion> v;
		for (size_t i = 0; i < _Champions.size(); ++i)
			if (_Champions[i].Month == month && _Champions[i].List == list)
				v.push_back(_Champions[i]);
		std::sort(v.begin(), v.end(), lessChampion);
		return v;
	}

	/// Every champion kept (all the months)
	const std::vector<SHofChampion> &allChampions() const { return _Champions; }

	//-------------------------------------------------------------------------

	/// Removes the records of a character, given by its eid or its name (any case): its skill records, its points and its
	/// monthly totals. The number removed.
	unsigned remove(const std::string &who)
	{
		unsigned n = 0;
		const std::string key = characterKey(who);
		for (TRecords::iterator it = _Records.begin(); it != _Records.end();)
		{
			std::vector<SHofRecord> &v = it->second;
			for (size_t i = 0; i < v.size();)
			{
				if (v[i].Eid == key || lower(v[i].Name) == lower(who))
				{
					v.erase(v.begin() + i);
					++n;
				}
				else
					++i;
			}
			if (v.empty())
				_Records.erase(it++);
			else
				++it;
		}
		for (TPoints::iterator it = _Points.begin(); it != _Points.end();)
		{
			if (it->second.Eid == who || lower(it->second.Name) == lower(who))
			{
				_Points.erase(it++);
				++n;
			}
			else
				++it;
		}
		for (TMonthly::iterator it = _Monthly.begin(); it != _Monthly.end();)
		{
			if (it->second.Eid == key || lower(it->second.Name) == lower(who))
			{
				_Monthly.erase(it++);
				++n;
			}
			else
				++it;
		}
		if (n)
			_Dirty = true;
		return n;
	}

	/// The skill and points milestones
	unsigned count() const
	{
		unsigned n = 0;
		for (TRecords::const_iterator it = _Records.begin(); it != _Records.end(); ++it)
			n += (unsigned)it->second.size();
		return n;
	}

	bool dirty() const { return _Dirty; }
	void clearDirty() { _Dirty = false; }

	/// The text of the file: a header line, then a line per item, fields separated by tabs. The first field tells the item:
	/// a character id for a milestone (8 fields: eid name race cult skill level date played), or
	///   @P eid name race cult points date               the points of a character
	///   @MONTH yyyymm                                   the month of the monthly totals
	///   @M eid name race cult progress achpoints missions fameKami fameKaravan fameAll    a monthly total
	///   @C yyyymm list rank name race cult value 0      a champion of a month that ended (the last field is reserved)
	std::string serialize() const
	{
		std::ostringstream o;
		o << "HALL_OF_FAME 3\n";
		for (TRecords::const_iterator it = _Records.begin(); it != _Records.end(); ++it)
		{
			for (size_t i = 0; i < it->second.size(); ++i)
			{
				const SHofRecord &r = it->second[i];
				o << r.Eid << '\t' << r.Name << '\t' << r.Race << '\t' << r.Cult << '\t' << r.Skill << '\t' << r.Level
					<< '\t' << r.Date << '\t' << r.Played << '\n';
			}
		}
		for (TPoints::const_iterator it = _Points.begin(); it != _Points.end(); ++it)
		{
			const SHofPoints &p = it->second;
			o << "@P\t" << p.Eid << '\t' << p.Name << '\t' << p.Race << '\t' << p.Cult << '\t' << p.Points << '\t' << p.Date << '\n';
		}
		if (_Month != 0)
			o << "@MONTH\t" << _Month << '\n';
		for (TMonthly::const_iterator it = _Monthly.begin(); it != _Monthly.end(); ++it)
		{
			const SHofMonthly &m = it->second;
			o << "@M\t" << m.Eid << '\t' << m.Name << '\t' << m.Race << '\t' << m.Cult;
			for (unsigned i = 0; i < HofNbMonthLists; ++i)
				o << '\t' << m.Value[i];
			o << '\n';
		}
		for (size_t i = 0; i < _Champions.size(); ++i)
		{
			const SHofChampion &c = _Champions[i];
			o << "@C\t" << c.Month << '\t' << c.List << '\t' << c.Rank << '\t' << c.Name << '\t' << c.Race << '\t' << c.Cult << '\t' << c.Value << "\t0\n";
		}
		return o.str();
	}

	/// Merges the records of a file into the store (what was recorded meanwhile stays: the points of a character and the
	/// monthly totals counted before the file arrived are kept, the totals of the file of the same month are added to them).
	/// Older files have one entry of a character per front end that it logged in through: they become one (see character_key.h).
	/// Lines that cannot be read are skipped. The number of items read; the dirty flag is left as it was.
	unsigned load(const std::string &text)
	{
		const bool wasDirty = _Dirty;
		unsigned n = 0;
		unsigned fileMonth = 0;
		TMonthly fileMonthly;
		std::istringstream in(text);
		std::string line;
		bool header = false;
		unsigned version = 0;	// (before 3 the monthly lists were other ones: their totals and champions are dropped)
		while (std::getline(in, line))
		{
			if (!line.empty() && line[line.size() - 1] == '\r')
				line.erase(line.size() - 1);
			if (line.empty())
				continue;
			if (!header)
			{
				header = true;
				if (line.compare(0, 12, "HALL_OF_FAME") == 0)
				{
					version = num(line.substr(12));
					continue;
				}
			}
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
			if (f[0] == "@P" && f.size() == 7)
			{
				SHofPoints p;
				p.Eid = f[1];
				p.Name = f[2];
				p.Race = num(f[3]);
				p.Cult = num(f[4]);
				p.Points = num(f[5]);
				p.Date = num(f[6]);
				clean(p.Eid);
				clean(p.Name);
				// the one counted since the start is newer
				if (p.Points != 0 && isAccountKey(p.Eid) && validIdentity(p.Race, p.Cult) && _Points.find(p.Eid) == _Points.end())
				{
					_Points[p.Eid] = p;
					++n;
				}
			}
			else if (f[0] == "@MONTH" && f.size() == 2 && version >= 3)
			{
				const unsigned m = num(f[1]);
				if (validMonth(m))
					fileMonth = m;
			}
			else if (f[0] == "@M" && f.size() == 5 + HofNbMonthLists && version >= 3)
			{
				SHofMonthly m;
				m.Eid = f[1];
				m.Name = f[2];
				m.Race = num(f[3]);
				m.Cult = num(f[4]);
				for (unsigned i = 0; i < HofNbMonthLists; ++i)
					m.Value[i] = num(f[5 + i]);
				clean(m.Eid);
				m.Eid = characterKey(m.Eid);
				clean(m.Name);
				if (!m.Eid.empty() && validIdentity(m.Race, m.Cult))
				{
					const std::pair<TMonthly::iterator, bool> added = fileMonthly.insert(std::make_pair(m.Eid, m));
					if (!added.second)
						addValues(added.first->second, m);
					++n;
				}
			}
			else if (f[0] == "@C" && f.size() == 9 && version >= 3)
			{
				SHofChampion c;
				c.Month = num(f[1]);
				c.List = num(f[2]);
				c.Rank = num(f[3]);
				c.Name = f[4];
				c.Race = num(f[5]);
				c.Cult = num(f[6]);
				c.Value = num(f[7]);
				clean(c.Name);
				if (validMonth(c.Month) && c.List < HofNbMonthLists && c.Rank >= 1 && c.Rank <= NbChampions && !hasChampion(c.Month, c.List, c.Rank))
				{
					_Champions.push_back(c);
					++n;
				}
			}
			else if (f.size() == 8 && f[0][0] != '@')
			{
				SHofRecord r;
				r.Eid = f[0];
				r.Name = f[1];
				r.Race = num(f[2]);
				r.Cult = num(f[3]);
				r.Skill = f[4];
				r.Level = num(f[5]);
				r.Date = num(f[6]);
				r.Played = num(f[7]);
				if (add(r))
					++n;
			}
		}

		// the monthly totals of the file: of the month of the clock (or later: a month closed by a test) they are added to the ones
		// counted since the start; of an earlier month, that month ended: its champions are kept and its totals dropped
		if (fileMonth != 0)
		{
			if (_Month == 0 || fileMonth >= _Month)
			{
				_Month = fileMonth;
				for (TMonthly::iterator it = fileMonthly.begin(); it != fileMonthly.end(); ++it)
				{
					TMonthly::iterator mine = _Monthly.find(it->first);
					if (mine == _Monthly.end())
					{
						_Monthly[it->first] = it->second;
						continue;
					}
					addValues(mine->second, it->second);
				}
			}
			else
			{
				TMonthly current;
				current.swap(_Monthly);
				_Monthly.swap(fileMonthly);
				const unsigned keep = _Month;
				_Month = fileMonth;
				endMonth(keep);
				// (endMonth cleared the totals: the ones counted since the start come back)
				_Monthly.swap(current);
			}
		}
		_Dirty = wasDirty;
		return n;
	}

private:
	typedef std::map<std::pair<std::string, unsigned>, std::vector<SHofRecord> > TRecords;
	typedef std::map<std::string, SHofPoints> TPoints;
	typedef std::map<std::string, SHofMonthly> TMonthly;
	TRecords					_Records;
	TPoints						_Points;
	TMonthly					_Monthly;
	std::vector<SHofChampion>	_Champions;
	bool						_Dirty;
	unsigned					_Month;

	static bool validIdentity(unsigned race, unsigned cult)
	{
		return race >= Fyros && race <= Zorai && cult >= Kami && cult <= Neutral;
	}

	static unsigned saturate(unsigned a, unsigned b)
	{
		return b > 0xffffffffu - a ? 0xffffffffu : a + b;
	}

	static void addValues(SHofMonthly &to, const SHofMonthly &from)
	{
		for (unsigned i = 0; i < HofNbMonthLists; ++i)
			to.Value[i] = saturate(to.Value[i], from.Value[i]);
	}

	static unsigned num(const std::string &s)
	{
		return (unsigned)strtoul(s.c_str(), NULL, 10);
	}

	static void clean(std::string &s)
	{
		for (size_t i = 0; i < s.size(); ++i)
			if (s[i] == '\t' || s[i] == '\n' || s[i] == '\r')
				s[i] = ' ';
	}

	static std::string lower(std::string s)
	{
		for (size_t i = 0; i < s.size(); ++i)
			if (s[i] >= 'A' && s[i] <= 'Z')
				s[i] = (char)(s[i] - 'A' + 'a');
		return s;
	}

	static bool lessFirst(const SHofRecord &a, const SHofRecord &b)
	{
		if (a.Date != b.Date) return a.Date < b.Date;
		if (a.Played != b.Played) return a.Played < b.Played;
		if (a.Name != b.Name) return a.Name < b.Name;
		if (a.Skill != b.Skill) return a.Skill < b.Skill;
		return a.Eid < b.Eid;
	}

	static bool lessFastest(const SHofRecord &a, const SHofRecord &b)
	{
		if (a.Played != b.Played) return a.Played < b.Played;
		if (a.Date != b.Date) return a.Date < b.Date;
		if (a.Name != b.Name) return a.Name < b.Name;
		if (a.Skill != b.Skill) return a.Skill < b.Skill;
		return a.Eid < b.Eid;
	}

	static bool lessPoints(const SHofPoints &a, const SHofPoints &b)
	{
		if (a.Points != b.Points) return a.Points > b.Points;
		if (a.Date != b.Date) return a.Date < b.Date;
		if (a.Name != b.Name) return a.Name < b.Name;
		return a.Eid < b.Eid;
	}

	struct LessMonthly
	{
		explicit LessMonthly(unsigned list) : List(list) {}
		bool operator()(const SHofMonthly &a, const SHofMonthly &b) const
		{
			if (a.Value[List] != b.Value[List]) return a.Value[List] > b.Value[List];
			if (a.Name != b.Name) return a.Name < b.Name;
			return a.Eid < b.Eid;
		}
		unsigned List;
	};

	static bool lessChampion(const SHofChampion &a, const SHofChampion &b)
	{
		return a.Rank < b.Rank;
	}

	bool hasChampion(unsigned month, unsigned list, unsigned rank) const
	{
		for (size_t i = 0; i < _Champions.size(); ++i)
			if (_Champions[i].Month == month && _Champions[i].List == list && _Champions[i].Rank == rank)
				return true;
		return false;
	}

	/// The current month ends: the top NbChampions of each list become its champions (replacing the ones it had), the totals
	/// are dropped, and the totals go on in newMonth
	void endMonth(unsigned newMonth)
	{
		for (unsigned list = 0; list < HofNbMonthLists; ++list)
		{
			for (size_t i = 0; i < _Champions.size();)
			{
				if (_Champions[i].Month == _Month && _Champions[i].List == list)
					_Champions.erase(_Champions.begin() + i);
				else
					++i;
			}
			std::vector<SHofMonthly> rows;
			for (TMonthly::const_iterator it = _Monthly.begin(); it != _Monthly.end(); ++it)
				if (it->second.Value[list] != 0)
					rows.push_back(it->second);
			std::sort(rows.begin(), rows.end(), LessMonthly(list));
			for (size_t i = 0; i < rows.size() && i < NbChampions; ++i)
			{
				SHofChampion c;
				c.Month = _Month;
				c.List = list;
				c.Rank = (unsigned)i + 1;
				c.Name = rows[i].Name;
				c.Race = rows[i].Race;
				c.Cult = rows[i].Cult;
				c.Value = rows[i].Value[list];
				_Champions.push_back(c);
			}
		}
		_Monthly.clear();
		_Month = newMonth;
		_Dirty = true;
	}

	/// Keeps the first KeepFirst by date and the KeepFastest fastest
	static void prune(std::vector<SHofRecord> &v)
	{
		if (v.size() <= KeepFirst || v.size() <= KeepFastest)
			return;
		std::vector<SHofRecord> byDate(v), byPlayed(v);
		std::sort(byDate.begin(), byDate.end(), lessFirst);
		std::sort(byPlayed.begin(), byPlayed.end(), lessFastest);
		std::set<std::string> keep;
		for (size_t i = 0; i < KeepFirst && i < byDate.size(); ++i)
			keep.insert(byDate[i].Eid);
		for (size_t i = 0; i < KeepFastest && i < byPlayed.size(); ++i)
			keep.insert(byPlayed[i].Eid);
		std::vector<SHofRecord> out;
		for (size_t i = 0; i < v.size(); ++i)
			if (keep.count(v[i].Eid))
				out.push_back(v[i]);
		v.swap(out);
	}
};

#endif // RY_HALL_OF_FAME_STORE_H
