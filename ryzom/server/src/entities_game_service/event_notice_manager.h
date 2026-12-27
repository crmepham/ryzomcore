// Classic+ event notices: what happens soon or now on Atys (database branch SERVER:EVENT_NOTICE, sent to every player in the game). Once a
// second the manager asks its sources:
//  - the caravan: a visit walking in to its camp (CCaravanManager::getNotices)
//  - the outposts with an attacker: an attack or defense period under way or beginning within EventNoticeLeadMinutes (COutpost::getFightPeriod)
//  - the faction spires: raised within the last hour, or taken by the other side within EventNoticeLeadMinutes (spire_notice.h)
//  - the posted notices, for events run by staff (command eventNotice) and by other code (post), shown from EventNoticeLeadMinutes before
//    their start up to their end. They are kept in memory only.
// The slot of every notice is chosen by CEventNoticeSlots.

#ifndef RYZOM_EVENT_NOTICE_MANAGER_H
#define RYZOM_EVENT_NOTICE_MANAGER_H

#include "nel/misc/types_nl.h"
#include "nel/misc/log.h"
#include "nel/misc/sheet_id.h"
#include "event_notice_slots.h"

#include <map>
#include <vector>

class CEventNoticeManager
{
public:
	static CEventNoticeManager &getInstance();

	/// TYPE of the database
	enum TType { TypeNone = 0, TypeCaravan = 1, TypeOutpost = 2, TypeKitin = 3, TypeSpireRaised = 4, TypeSpireTakeover = 5 };

	/// called every EGS tick: does its work once a second
	void tickUpdate();

	/// post a notice; seconds since 1970, position in millimetres (0 0 = no place). Returns its id, 0 when it is refused (bad type, or an
	/// end that is past or not after the start)
	uint32 post(TType type, uint32 startSecond, uint32 endSecond, sint32 xMm, sint32 yMm, NLMISC::CSheetId sheet = NLMISC::CSheetId::Unknown);
	/// remove a posted notice; false when there is none with that id
	bool remove(uint32 id);
	/// remove every posted notice, returns how many there were
	uint removeAll();

	/// admin: the posted notices and the slots
	void list(NLMISC::CLog &log) const;

private:
	CEventNoticeManager();

	/// the source of a notice
	enum TSource { SourceCaravan = 1, SourceOutpost, SourcePosted, SourceSpire };

	struct CPosted
	{
		TType	Type;
		uint32	Start, End;
		sint32	X, Y;
		uint32	Sheet;
	};

	/// the game cycle of a start or end second, worked out again only when the second changes or when it is more than 3 s
	/// off, after ticks that took longer than they should (else it would jump by a tick or so every second)
	struct CTickOfSecond
	{
		uint32	Second;
		uint32	Tick;
		CTickOfSecond() : Second(0), Tick(0) {}
		uint32 get(uint32 second, uint32 now);
	};

	void collectOutposts(std::vector<CEventNotice> &notices, uint32 now);
	void collectPosted(std::vector<CEventNotice> &notices, uint32 now);
	void updatePlayers(uint32 now);

	CEventNoticeSlots			_Slots;
	CTickOfSecond				_StartTicks[CEventNoticeSlots::SlotCount];
	CTickOfSecond				_EndTicks[CEventNoticeSlots::SlotCount];
	std::map<uint32, CPosted>	_Posted;		// by id
	std::map<uint32, uint32>	_FightStarts;	// by outpost alias: the start announced
	uint32						_NextId;
	uint32						_LastSecond;
};

#endif // RYZOM_EVENT_NOTICE_MANAGER_H
