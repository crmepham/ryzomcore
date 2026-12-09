// Classic+ achievements: the manager that loads the definitions, follows the progress of the account and tells the client.
// The definitions are in data_shard/egs/achievements.txt (AchievementsFile); the progress is saved once per account (CAccountAchievements).

#ifndef RY_ACHIEVEMENT_MANAGER_H
#define RY_ACHIEVEMENT_MANAGER_H

#include "nel/misc/types_nl.h"
#include "nel/misc/time_nl.h"
#include "nel/misc/sheet_id.h"
#include "nel/misc/entity_id.h"
#include "game_share/persistent_data.h"
#include "player_manager/achievement_defs.h"
#include <map>
#include <set>
#include <string>

class CCharacter;
class CCreature;
class CGameItem;
namespace NLMISC { class CLog; }

/// what the character save keeps of one achievement (the ones that are not in the definitions are kept as they are)
struct CAchievementState
{
	uint32 Progress;
	uint32 DoneDate;	///< seconds since 1970 (UTC), 0 while not done

	CAchievementState() : Progress(0), DoneDate(0) {}
};

/// what the account saves of one achievement: who unlocked it and when (the ids the definitions do not have are kept)
struct CAccountAchievementState
{
	uint32				Progress;
	uint32				DoneDate;		///< seconds since 1970 (UTC), 0 while not done
	NLMISC::CEntityId	DoneByCharId;	///< the character that unlocked it (when DoneDate != 0)
	std::string			DoneByName;		///< its name (utf8) at that time

	CAccountAchievementState() : Progress(0), DoneDate(0) {}
};

/// The achievements of an account (Classic+): saved once per account in account_<uid>_achievements_pdr, whatever
/// the characters; owned by CPlayer. Gauges keep the best progress, counters are the account totals.
class CAccountAchievements
{
public:
	DECLARE_PERSISTENCE_METHODS

	typedef std::map<std::string, CAccountAchievementState> TStates;
	typedef std::map<std::string, uint32> TNamedValues;

	TStates			States;		///< achievement id -> state
	TNamedValues	Counters;	///< counter name -> account total
	TNamedValues	Regions;	///< region place name -> date it was entered first (by any character)

	bool			Loaded;		///< the account file was read (or the record was built from the characters)
	bool			Dirty;		///< changed since it was last saved

	CAccountAchievements() : Loaded(false), Dirty(false) {}
	void clear() { States.clear(); Counters.clear(); Regions.clear(); }
};

/// The achievement data of one character. Only the pending changes, the timers and Started are used now; States,
/// Counters and Regions are what old saves have: they are still read and written (not removed from the saves), but
/// only to build the account record the first time (CPlayer::migrateAchievements), then they are ignored.
class CCharacterAchievements
{
public:
	typedef std::map<std::string, CAchievementState> TStates;
	typedef std::map<std::string, uint32> TNamedValues;

	TStates			States;		///< achievement id -> progress
	TNamedValues	Counters;	///< counter name -> value
	TNamedValues	Regions;	///< region place name -> date it was entered first

	CCharacterAchievements() : NextGauge(0), NextFlush(0), Started(false) {}

	/// ids changed since the last UPDATE, split by whether the client tells the player about the completions
	std::set<std::string>	PendingAnnounce;
	std::set<std::string>	PendingQuiet;
	NLMISC::TTime			NextGauge;	///< when the gauges are evaluated next (ms)
	NLMISC::TTime			NextFlush;	///< when the pending changes are sent (ms)
	bool					Started;	///< the login evaluation was done
};

class CAchievementManager
{
public:
	static CAchievementManager &getInstance();

	/// read AchievementsFile (at EGS start; also for the achievementReload command). Returns false if nothing was loaded.
	bool load();

	const CAchievementDefs &getDefs() const { return _Defs; }

	/// the character entered the game: send the list, then catch up quietly on what it already did
	void onLogin(CCharacter &character);

	/// send ACHIEVEMENTS:LIST (login, and the client asked for it)
	void sendList(CCharacter &character) const;

	/// called by the tick of each online character: evaluates its gauges every 30 s and sends the pending changes every 2 s
	void characterTick(CCharacter &character);

	/// @name hooks
	//@{
	/// the character entered a region (CPlace::getName() of the region place, e.g. region_imperialdunes)
	void onRegionEntered(CCharacter &character, const std::string &regionName);
	/// the character (or its team) got the credit of a creature kill
	void onKill(CCharacter &character, const CCreature &creature);
	/// the character took the result of a forage extraction (a dig); excellent is true if the material is of the excellent class or better
	void onHarvest(CCharacter &character, bool excellent, const std::string &supremeNode, const NLMISC::CSheetId &material);
	/// the character crafted an item of this quality
	void onCraft(CCharacter &character, uint32 quality, uint32 nbItems);
	/// the character completed a mission
	void onMissionDone(CCharacter &character);
	//@}

	/// true if the character unlocked this title (CHARACTER_TITLE::ECharacterTitle) with a done achievement
	bool hasTitle(const CCharacter &character, uint16 title) const;
	/// true if the title is one that achievements unlock (Title00000..Title00078 and Title00080..Title00199), whoever has it
	static bool isAchievementTitle(uint16 title);
	/// the rule that classifies a creature, for the kills_family_<family> counters ("" if it has no family); public for the dumps
	static std::string getFamily(const CCreature &creature);
	/// a boss (fauna sheet level code 7); public for the dumps
	static bool isBoss(const CCreature &creature);
	/// a named creature (fauna sheet level code 5)
	static bool isNamed(const CCreature &creature);

	/// @name staff commands
	//@{
	void printState(const CCharacter &character, NLMISC::CLog &log) const;
	/// returns false if the id is unknown
	bool grant(CCharacter &character, const std::string &id);
	bool revoke(CCharacter &character, const std::string &id);
	void setCounter(CCharacter &character, const std::string &counter, uint32 value);
	//@}

	/// what the gauges read from a character, each computed when first needed (public for the helpers of the .cpp)
	struct CGaugeValues;

private:
	CAchievementManager() {}

	/// evaluate the achievements that read the state of the character (only the gauges when gaugesOnly)
	void evaluate(CCharacter &character, bool announce, bool gaugesOnly);
	/// bring one achievement's progress to value (the metas that count it follow); returns true if the state changed
	bool setProgress(CCharacter &character, uint32 index, uint32 value, bool announce);
	/// recompute the achievements that read a counter or a region, after it changed
	void updateDependents(CCharacter &character, const std::multimap<std::string, uint32> &index, const std::string &name);
	void sendUpdate(CCharacter &character, const std::set<std::string> &ids, bool announce) const;
	/// send the pending changes now
	void flush(CCharacter &character);
	/// tell the client which achievement titles are available
	void sendTitles(CCharacter &character) const;

	CAchievementDefs	_Defs;
	/// counter or region name -> achievements that read it
	std::multimap<std::string, uint32>	_ByCounter;
	std::multimap<std::string, uint32>	_ByRegion;
	/// achievement -> metas that count it
	std::multimap<uint32, uint32>		_MetasOf;
};

#endif // RY_ACHIEVEMENT_MANAGER_H
