// Classic+: the records of the Hall of Fame (skill milestones), without any link to the game so that it can be tested alone.
// See hall_of_fame.h for what feeds it and how it is saved.

#ifndef RY_HALL_OF_FAME_STORE_H
#define RY_HALL_OF_FAME_STORE_H

#include <algorithm>
#include <cstdlib>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

/// One milestone: a character whose skill reached a level (for the first time)
struct SHofRecord
{
	SHofRecord() : Race(0), Cult(0), Level(0), Date(0), Played(0) {}

	std::string		Eid;
	std::string		Name;		///< utf8, without the shard
	unsigned		Race;		///< CHallOfFameStore::Fyros .. Zorai
	unsigned		Cult;		///< CHallOfFameStore::Kami .. Neutral, at that moment
	std::string		Skill;		///< SKILLS enum name
	unsigned		Level;		///< one of CHallOfFameStore::levels()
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

	CHallOfFameStore() : _Dirty(false) {}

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

	static bool isLevel(unsigned level)
	{
		const std::vector<unsigned> &l = levels();
		return std::find(l.begin(), l.end(), level) != l.end();
	}

	/// Adds a record. False when it is refused (not a recorded level, no skill, bad race or cult), already known
	/// (same character, skill and level) or too slow and too late to be kept.
	bool add(SHofRecord r)
	{
		if (!isLevel(r.Level) || r.Skill.empty() || r.Eid.empty() || r.Race < Fyros || r.Race > Zorai || r.Cult < Kami || r.Cult > Neutral)
			return false;
		clean(r.Eid);
		clean(r.Name);
		clean(r.Skill);
		std::vector<SHofRecord> &v = _Records[std::make_pair(r.Skill, r.Level)];
		for (size_t i = 0; i < v.size(); ++i)
			if (v[i].Eid == r.Eid)
				return false;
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
		for (std::map<std::pair<std::string, unsigned>, std::vector<SHofRecord> >::const_iterator it = _Records.begin(); it != _Records.end(); ++it)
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
		for (std::map<std::pair<std::string, unsigned>, std::vector<SHofRecord> >::const_iterator it = _Records.begin(); it != _Records.end(); ++it)
			if (!it->second.empty())
				s.insert(it->first.first);
		return std::vector<std::string>(s.begin(), s.end());
	}

	/// Removes the records of a character, given by its eid or its name (any case). The number removed.
	unsigned remove(const std::string &who)
	{
		unsigned n = 0;
		for (std::map<std::pair<std::string, unsigned>, std::vector<SHofRecord> >::iterator it = _Records.begin(); it != _Records.end();)
		{
			std::vector<SHofRecord> &v = it->second;
			for (size_t i = 0; i < v.size();)
			{
				if (v[i].Eid == who || lower(v[i].Name) == lower(who))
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
		if (n)
			_Dirty = true;
		return n;
	}

	unsigned count() const
	{
		unsigned n = 0;
		for (std::map<std::pair<std::string, unsigned>, std::vector<SHofRecord> >::const_iterator it = _Records.begin(); it != _Records.end(); ++it)
			n += (unsigned)it->second.size();
		return n;
	}

	bool dirty() const { return _Dirty; }
	void clearDirty() { _Dirty = false; }

	/// The text of the file: a header line, then a line per record, fields separated by tabs
	std::string serialize() const
	{
		std::ostringstream o;
		o << "HALL_OF_FAME 1\n";
		for (std::map<std::pair<std::string, unsigned>, std::vector<SHofRecord> >::const_iterator it = _Records.begin(); it != _Records.end(); ++it)
		{
			for (size_t i = 0; i < it->second.size(); ++i)
			{
				const SHofRecord &r = it->second[i];
				o << r.Eid << '\t' << r.Name << '\t' << r.Race << '\t' << r.Cult << '\t' << r.Skill << '\t' << r.Level
					<< '\t' << r.Date << '\t' << r.Played << '\n';
			}
		}
		return o.str();
	}

	/// Merges the records of a file into the store (what was recorded meanwhile stays). Lines that cannot be read are
	/// skipped. The number of records read; the dirty flag is left as it was.
	unsigned load(const std::string &text)
	{
		const bool wasDirty = _Dirty;
		unsigned n = 0;
		std::istringstream in(text);
		std::string line;
		bool header = false;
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
					continue;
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
			if (f.size() != 8)
				continue;
			SHofRecord r;
			r.Eid = f[0];
			r.Name = f[1];
			r.Race = (unsigned)strtoul(f[2].c_str(), NULL, 10);
			r.Cult = (unsigned)strtoul(f[3].c_str(), NULL, 10);
			r.Skill = f[4];
			r.Level = (unsigned)strtoul(f[5].c_str(), NULL, 10);
			r.Date = (unsigned)strtoul(f[6].c_str(), NULL, 10);
			r.Played = (unsigned)strtoul(f[7].c_str(), NULL, 10);
			if (add(r))
				++n;
		}
		_Dirty = wasDirty;
		return n;
	}

private:
	typedef std::map<std::pair<std::string, unsigned>, std::vector<SHofRecord> > TRecords;
	TRecords	_Records;
	bool		_Dirty;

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
