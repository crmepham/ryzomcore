// Classic+: the Hall of Fame records. The first time a skill of a character reaches 100, 150, 200 and 250 it is
// recorded (character, race, cult at that moment, skill, level, date, played time). The records are shared by the
// shard and kept in one text file written through the backup service (hall_of_fame.txt in the save directory),
// read back at start. The window of the client (HALL_OF_FAME:REQUEST / LIST) shows the first and the fastest to reach.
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

	/// Called every update: asks for the file once, writes it when it changed, at most every 30 seconds
	void tickUpdate();

	/// Writes the file now if it changed (service shutdown)
	void flush();

	/// The file arrived (an empty text when there was none)
	void onFileLoaded(const std::string &text);

	CHallOfFameStore &store() { return _Store; }

private:
	CHallOfFame() : _LoadRequested(false), _Loaded(false), _LastWrite(0) {}

	bool write();

	CHallOfFameStore	_Store;
	bool				_LoadRequested;
	bool				_Loaded;
	NLMISC::TTime		_LastWrite;
};

#endif // RY_HALL_OF_FAME_H
