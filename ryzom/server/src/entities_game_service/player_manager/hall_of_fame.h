// Classic+: the Hall of Fame records. The first time a skill of a character reaches 100, 150, 200 and 250 it is
// recorded (character, race, cult at that moment, skill, level, date, played time). The records are shared by the
// shard and kept in one text file written through the backup service (hall_of_fame.txt in the save directory),
// read back at start. The window of the client (HALL_OF_FAME:REQUEST / LIST) shows the first and the fastest to reach.
// It also keeps the achievement points of each account (a ranking, and the first and fastest to reach 500, 1000, 2000 and
// 3000 points: HALL_OF_FAME:REQUEST_POINTS / POINTS_LIST) and the monthly totals of skill levels gained, achievement points, missions and fame gained
// (the current month's lists and the champions of the months that ended: HALL_OF_FAME:REQUEST_MONTHLY / MONTHLY_LIST).
// The records themselves are in hall_of_fame_store.h.

#ifndef RY_HALL_OF_FAME_H
#define RY_HALL_OF_FAME_H

#include "nel/misc/types_nl.h"
#include "nel/misc/time_nl.h"
#include "game_share/skills.h"
#include "hall_of_fame_store.h"

class CCharacter;

class CHallOfFame
{
public:
	static CHallOfFame &getInstance();

	/// A skill of a character went from oldBase to its current base value (whatever the cause: experience, admin command...).
	/// Records the levels crossed. Staff characters are left out.
	void onSkillRaised(CCharacter &character, SKILLS::ESkills skill, sint32 oldBase, sint32 newBase);

	/// Answers a request of the window
	void sendList(CCharacter &character, const std::string &skill, uint32 race, uint32 cult, uint32 level, uint32 kind);

	/// The achievement points of the account of a character are total now (it logged in: gained is 0, or it completed an
	/// achievement that gave gained points). Updates the ranking and records the points milestones crossed by gained.
	void onPointsChanged(CCharacter &character, uint32 total, uint32 gained);

	/// The character did amount more of what a monthly list counts (THofMonthList; fame in raw units, 6000 per displayed point)
	void onMonthly(CCharacter &character, unsigned list, uint32 amount);

	/// The player fame of the character really went up by gained (raw units, after the caps) with a faction; kami and karavan tell
	/// which of the two cults it is, if any. Counts for the Kami, Karavan and all fame lists.
	void onFameGained(CCharacter &character, bool kami, bool karavan, uint32 gained);

	/// Answers the requests of the points and monthly tabs
	void sendPointsList(CCharacter &character, uint32 race, uint32 cult, uint32 kind, uint32 level);
	void sendMonthlyList(CCharacter &character, uint32 race, uint32 cult, uint32 list);

	/// Answers the request of the Spires tab (the lists are kept by CSpireManager, see spire_history.h): list 0 contributors of all time,
	/// 1 this month, 2 faction points ever earned, 3 history; side 0 any, 1 Kami, 2 Karavan; spire 0 any, else index + 1
	void sendSpireList(CCharacter &character, uint32 list, uint32 side, uint32 spire);

	/// Called every update: asks for the file once, writes it when it changed, at most every 30 seconds
	void tickUpdate();

	/// Writes the file now if it changed (service shutdown)
	void flush();

	/// The file arrived (an empty text when there was none)
	void onFileLoaded(const std::string &text);

	CHallOfFameStore &store() { return _Store; }

	/// the identity of a character as the store has it; false for one that has no place in the Hall of Fame (staff, no race)
	static bool identityOf(CCharacter &c, std::string &eid, std::string &name, uint32 &race, uint32 &cult);

private:
	CHallOfFame() : _LoadRequested(false), _Loaded(false), _LastWrite(0) {}

	bool write();

	CHallOfFameStore	_Store;
	bool				_LoadRequested;
	bool				_Loaded;
	NLMISC::TTime		_LastWrite;
};

#endif // RY_HALL_OF_FAME_H
