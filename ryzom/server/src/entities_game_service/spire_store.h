// Classic+: the state and the rules of the faction spires, without any link to the game so that it can be tested alone.
// A spire is built by players handing in batches of materials for Kami or Karavan. It comes online when the two totals
// together reach its goal, and the side with the higher total owns it. See spire_manager.h for what feeds it and how it is saved.

#ifndef RY_SPIRE_STORE_H
#define RY_SPIRE_STORE_H

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <stdint.h>
#include <string>
#include <vector>

/// The sides of a spire
enum TSpireSide { SpireSideNone = 0, SpireSideKami, SpireSideKaravan };

/// What add() did
enum TSpireResult { SpireRefused = 0, SpireAdded, SpireCameOnline, SpireOwnerChanged };

/// The static definition of a spire (from the primitives of the old PvP spires)
struct SSpireDef
{
	enum { MaxLinks = 7 };

	const char		*Name;			///< as in the primitives, e.g. "spire_imperialdunes"
	const char		*Land;			///< fyros, matis, tryker, zorai or roots
	unsigned		Phase;			///< 1 to 3: when it opens
	bool			Capital;		///< the four spires of the capitals are open from the start of their phase
	const char		*Bonus;			///< name in EFFECT_FAMILIES
	const char		*Links[MaxLinks + 1];	///< names of the linked spires, ended by a null pointer
};

/// The settings, given by the caller each time (the store has none of its own)
struct SSpireSettings
{
	SSpireSettings() : GoalCapital(150), GoalLinked(200), OpenPhase(1), DrainPercent(1) {}

	int		GoalCapital;	///< batches of both sides for a capital spire
	int		GoalLinked;		///< batches of both sides for a linked spire
	int		OpenPhase;		///< spires of this phase and the ones before it can be built
	int		DrainPercent;	///< lost by each total of an online spire each UTC day
};

/// What is known of a spire now
struct SSpireState
{
	SSpireState() : Kami(0), Karavan(0), Owner(SpireSideNone), OnlineDate(0), OwnerDate(0) {}

	unsigned	Kami;			///< batches handed in for Kami
	unsigned	Karavan;
	unsigned	Owner;			///< TSpireSide
	unsigned	OnlineDate;		///< seconds since 1970 (UTC), 0 when it is not online
	unsigned	OwnerDate;		///< when the owner last changed
};

class CSpireStore
{
public:
	/// MaxDrainDays: a server that was off for more days than this loses the drain of this many days only
	enum { NbSpires = 39, NotFound = -1, MaxDrainDays = 30, SecondsPerDay = 86400 };

	CSpireStore() : _LastDrainDay(0), _Dirty(false) {}

	//-------------------------------------------------------------------------
	// the table

	static const SSpireDef *defs()
	{
		static const SSpireDef table[NbSpires] =
		{
	{ "spire_imperialdunes", "fyros", 1, true, "TotemCombatMROff", { "spire_oflovaksoasis", "spire_outlawcanyon", "spire_thescorchedcorridor" } },
	{ "spire_majesticgarden", "matis", 1, true, "TotemCraftSuc", { "spire_fleetinggarden", "spire_knollofdissent" } },
	{ "spire_libertylake", "tryker", 1, true, "TotemMiscMov", { "spire_bountybeaches", "spire_dewdrops", "spire_enchantedisle", "spire_lagoonsofloria", "spire_restingwater", "spire_the_trench_of_trials" } },
	{ "spire_citiesofintuition", "zorai", 1, true, "TotemHarvestQty", { "spire_groveofumbra", "spire_havenofpurity", "spire_knotofdementia", "spire_maidengrove" } },
	{ "spire_outlawcanyon", "fyros", 1, false, "TotemHarvestAgg", { "spire_imperialdunes", "spire_sawdustmines", "spire_thesavagedunes", "spire_thescorchedcorridor" } },
	{ "spire_thescorchedcorridor", "fyros", 1, false, "TotemRegenHP", { "spire_dunesofexil", "spire_frahartowers", "spire_imperialdunes", "spire_oflovaksoasis", "spire_outlawcanyon", "spire_the_windy_gate", "spire_thesavagedunes" } },
	{ "spire_fleetinggarden", "matis", 1, false, "TotemStatsSap", { "spire_hereticshovel", "spire_majesticgarden", "spire_upperbog" } },
	{ "spire_knollofdissent", "matis", 1, false, "TotemRegenSta", { "spire_groveofconfusion", "spire_hiddensource", "spire_majesticgarden", "spire_the_abyss_of_ichor" } },
	{ "spire_dewdrops", "tryker", 1, false, "TotemRegenFoc", { "spire_libertylake", "spire_windsofmuse" } },
	{ "spire_enchantedisle", "tryker", 1, false, "TotemRegenSap", { "spire_libertylake", "spire_restingwater" } },
	{ "spire_groveofumbra", "zorai", 1, false, "TotemCombatMagOff", { "spire_citiesofintuition", "spire_havenofpurity", "spire_maidengrove", "spire_the_trench_of_trials" } },
	{ "spire_knotofdementia", "zorai", 1, false, "TotemCombatRes", { "spire_citiesofintuition", "spire_havenofpurity", "spire_the_under_spring" } },
	{ "spire_dunesofexil", "fyros", 2, false, "TotemCombatCri", { "spire_forbidden_depths", "spire_frahartowers", "spire_the_under_spring", "spire_thescorchedcorridor" } },
	{ "spire_frahartowers", "fyros", 2, false, "TotemStatsSta", { "spire_dunesofexil", "spire_oflovaksoasis", "spire_thescorchedcorridor" } },
	{ "spire_oflovaksoasis", "fyros", 2, false, "TotemRegenSta", { "spire_frahartowers", "spire_imperialdunes", "spire_thescorchedcorridor" } },
	{ "spire_sawdustmines", "fyros", 2, false, "TotemStatsHP", { "spire_outlawcanyon", "spire_thesavagedunes" } },
	{ "spire_thesavagedunes", "fyros", 2, false, "TotemCombatArm", { "spire_hiddensource", "spire_outlawcanyon", "spire_sawdustmines", "spire_thescorchedcorridor" } },
	{ "spire_groveofconfusion", "matis", 2, false, "TotemCombatMagDef", { "spire_knollofdissent" } },
	{ "spire_hereticshovel", "matis", 2, false, "TotemRegenHP", { "spire_fleetinggarden", "spire_lagoonsofloria", "spire_upperbog" } },
	{ "spire_hiddensource", "matis", 2, false, "TotemCombatPar", { "spire_knollofdissent", "spire_thesavagedunes" } },
	{ "spire_upperbog", "matis", 2, false, "TotemHarvestAgg", { "spire_fleetinggarden", "spire_hereticshovel" } },
	{ "spire_bountybeaches", "tryker", 2, false, "TotemCombatPoZ", { "spire_libertylake", "spire_the_trench_of_trials", "spire_thefount", "spire_windsofmuse" } },
	{ "spire_lagoonsofloria", "tryker", 2, false, "TotemHarvestZRs", { "spire_hereticshovel", "spire_libertylake", "spire_windsofmuse" } },
	{ "spire_restingwater", "tryker", 2, false, "TotemCombatDS", { "spire_enchantedisle", "spire_libertylake", "spire_thefount" } },
	{ "spire_thefount", "tryker", 2, false, "TotemStatsFoc", { "spire_bountybeaches", "spire_restingwater" } },
	{ "spire_windsofmuse", "tryker", 2, false, "TotemStatsHP", { "spire_bountybeaches", "spire_dewdrops", "spire_lagoonsofloria" } },
	{ "spire_havenofpurity", "zorai", 2, false, "TotemRegenSap", { "spire_citiesofintuition", "spire_groveofumbra", "spire_knotofdementia", "spire_maidengrove", "spire_thevoid" } },
	{ "spire_maidengrove", "zorai", 2, false, "TotemCraftSuc", { "spire_citiesofintuition", "spire_groveofumbra", "spire_havenofpurity", "spire_thevoid" } },
	{ "spire_thevoid", "zorai", 2, false, "TotemStatsSap", { "spire_havenofpurity", "spire_maidengrove", "spire_the_land_of_continuty" } },
	{ "spire_forbidden_depths", "roots", 3, false, "TotemCraftSuc", { "spire_dunesofexil", "spire_the_land_of_continuty", "spire_the_sunken_city" } },
	{ "spire_gate_of_obscurity", "roots", 3, false, "TotemMiscMov", { "spire_the_elusive_forest", "spire_the_trench_of_trials" } },
	{ "spire_nexus", "roots", 3, false, "TotemHarvestZRs", { "spire_the_abyss_of_ichor", "spire_the_elusive_forest", "spire_the_sunken_city" } },
	{ "spire_the_abyss_of_ichor", "roots", 3, false, "TotemStatsSta", { "spire_knollofdissent", "spire_nexus" } },
	{ "spire_the_elusive_forest", "roots", 3, false, "TotemRegenFoc", { "spire_gate_of_obscurity", "spire_nexus", "spire_the_windy_gate" } },
	{ "spire_the_land_of_continuty", "roots", 3, false, "TotemHarvestQty", { "spire_forbidden_depths", "spire_the_sunken_city", "spire_thevoid" } },
	{ "spire_the_sunken_city", "roots", 3, false, "TotemHarvestZRs", { "spire_forbidden_depths", "spire_nexus", "spire_the_land_of_continuty" } },
	{ "spire_the_trench_of_trials", "roots", 3, false, "TotemCraftSuc", { "spire_bountybeaches", "spire_gate_of_obscurity", "spire_groveofumbra", "spire_libertylake" } },
	{ "spire_the_under_spring", "roots", 3, false, "TotemCombatMRSpd", { "spire_dunesofexil", "spire_knotofdementia" } },
	{ "spire_the_windy_gate", "roots", 3, false, "TotemStatsFoc", { "spire_the_elusive_forest", "spire_thescorchedcorridor" } },
		};
		return table;
	}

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
		for (unsigned i = 0; i < (unsigned)SSpireDef::MaxLinks && d.Links[i]; ++i)
		{
			const int l = find(d.Links[i]);
			if (valid(l) && isOnline(l))
				return true;
		}
		return false;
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

	/// Hands in batches for a side. why gets the reason of a refusal. SpireCameOnline: it reached its goal with this; SpireOwnerChanged:
	/// it was online and the other side has more now.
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
		mine = (0xffffffffu - mine < batches) ? 0xffffffffu : mine + batches;
		_Dirty = true;
		if (!isOnline(spire))
			return checkOnline(spire, goal(spire, settings), now, side) ? SpireCameOnline : SpireAdded;
		const unsigned other = side == SpireSideKami ? s.Karavan : s.Kami;
		if (s.Owner != side && mine > other)
		{
			s.Owner = side;
			s.OwnerDate = now;
			return SpireOwnerChanged;
		}
		return SpireAdded;
	}

	/// Time passing or a setting changed: a spire that is not online but has reached its goal (the goal was lowered) comes online.
	/// Then Kami and Karavan being equal, the owner is Kami (nobody completed it). The spires that came online.
	std::vector<int> update(unsigned now, const SSpireSettings &settings)
	{
		std::vector<int> v;
		if (now == 0)
			now = 1;
		for (int i = 0; i < (int)NbSpires; ++i)
			if (!isOnline(i) && checkOnline(i, goal(i, settings), now, SpireSideNone))
				v.push_back(i);
		return v;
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
		_Dirty = true;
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
			_Dirty = true;
		}
	}

	unsigned lastDrainDay() const { return _LastDrainDay; }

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
			if (s.Owner != side)
				s.OwnerDate = now;
			s.Owner = side;
		}
		_Dirty = true;
		return true;
	}

	/// Admin: a spire as if nobody had touched it
	bool reset(int spire)
	{
		if (!valid(spire))
			return false;
		_State[spire] = SSpireState();
		_Dirty = true;
		return true;
	}

	void resetAll()
	{
		for (int i = 0; i < (int)NbSpires; ++i)
			_State[i] = SSpireState();
		_Dirty = true;
	}

	bool dirty() const { return _Dirty; }
	void clearDirty() { _Dirty = false; }

	//-------------------------------------------------------------------------
	// the file

	/// The text of the file: a header line, the last drained day, then a line per spire that has something, fields separated by tabs:
	///   @DRAIN day
	///   name kami karavan owner(0-2) onlineDate ownerDate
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
			o << def(i).Name << '\t' << s.Kami << '\t' << s.Karavan << '\t' << s.Owner << '\t' << s.OnlineDate << '\t' << s.OwnerDate << '\n';
		}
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
			unsigned v[5];
			if (f[0] == "@DRAIN")
			{
				if (f.size() == 2 && number(f[1], v[0]))
					_LastDrainDay = v[0];
				continue;
			}
			const int i = f[0].compare(0, 6, "spire_") == 0 ? find(f[0]) : (int)NotFound;
			if (!valid(i) || seen[i] || f.size() != 6)
				continue;
			bool ok = true;
			for (unsigned k = 0; k < 5; ++k)
				ok = ok && number(f[1 + k], v[k]);
			if (!ok || v[2] > SpireSideKaravan)
				continue;
			SSpireState s;
			s.Kami = v[0];
			s.Karavan = v[1];
			s.OnlineDate = v[3];
			s.OwnerDate = v[4];
			// an online spire has an owner (the higher total, Kami on a tie), a spire that is not online has none
			s.Owner = s.OnlineDate == 0 ? (unsigned)SpireSideNone : v[2] != SpireSideNone ? v[2] : (s.Karavan > s.Kami ? (unsigned)SpireSideKaravan : (unsigned)SpireSideKami);
			_State[i] = s;
			seen[i] = true;
			++n;
		}
		_Dirty = wasDirty;
		return n;
	}

private:
	SSpireState		_State[NbSpires];
	unsigned		_LastDrainDay;
	bool			_Dirty;

	static TSpireResult refuse(std::string *why, const char *reason)
	{
		if (why)
			*why = reason;
		return SpireRefused;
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
		_Dirty = true;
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
