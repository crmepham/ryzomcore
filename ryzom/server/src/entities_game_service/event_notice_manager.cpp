// Classic+ event notices, see event_notice_manager.h

#include "stdpch.h"

#include <cerrno>
#include <cstdlib>

#include "nel/misc/command.h"
#include "nel/misc/time_nl.h"

#include "game_share/tick_event_handler.h"
#include "player_manager/player_manager.h"
#include "player_manager/player.h"
#include "player_manager/character.h"
#include "outpost_manager/outpost_manager.h"

#include "caravan_manager.h"
#include "spire_manager.h"
#include "egs_variables.h"
#include "event_notice_manager.h"

using namespace std;
using namespace NLMISC;

extern CPlayerManager PlayerManager;

static const char *EventNoticeTypeNames[] = { "none", "caravan", "outpost", "kitin", "spire raised", "spire takeover" };


//-----------------------------------------------------------------------------
CEventNoticeManager &CEventNoticeManager::getInstance()
{
	static CEventNoticeManager instance;
	return instance;
}

//-----------------------------------------------------------------------------
CEventNoticeManager::CEventNoticeManager()
: _NextId(1), _LastSecond(0)
{
}

//-----------------------------------------------------------------------------
uint32 CEventNoticeManager::post(TType type, uint32 startSecond, uint32 endSecond, sint32 xMm, sint32 yMm, CSheetId sheet)
{
	if (type < TypeCaravan || type > TypeKitin || endSecond <= startSecond || endSecond <= CTime::getSecondsSince1970())
		return 0;

	CPosted posted;
	posted.Type = type;
	posted.Start = startSecond;
	posted.End = endSecond;
	posted.X = xMm;
	posted.Y = yMm;
	posted.Sheet = sheet.asInt();

	const uint32 id = _NextId++;
	_Posted[id] = posted;
	_LastSecond = 0;	// show it this tick
	return id;
}

//-----------------------------------------------------------------------------
bool CEventNoticeManager::remove(uint32 id)
{
	if (_Posted.erase(id) == 0)
		return false;
	_LastSecond = 0;
	return true;
}

//-----------------------------------------------------------------------------
uint CEventNoticeManager::removeAll()
{
	const uint count = (uint)_Posted.size();
	_Posted.clear();
	_LastSecond = 0;
	return count;
}

//-----------------------------------------------------------------------------
void CEventNoticeManager::list(CLog &log) const
{
	const uint32 now = CTime::getSecondsSince1970();
	log.displayNL("event notices %s, lead time %u min", EventNoticesEnabled.get() ? "enabled" : "disabled", (uint)EventNoticeLeadMinutes.get());
	log.displayNL("%u posted:", (uint)_Posted.size());
	for (map<uint32, CPosted>::const_iterator it = _Posted.begin(); it != _Posted.end(); ++it)
	{
		const CPosted &p = it->second;
		log.displayNL("  %u: %s, starts in %d s, ends in %d s, at %d %d, sheet %s", it->first, EventNoticeTypeNames[p.Type],
			(sint32)(p.Start - now), (sint32)(p.End - now), p.X / 1000, p.Y / 1000, p.Sheet == 0 ? "-" : CSheetId(p.Sheet).toString().c_str());
	}
	log.displayNL("slots:");
	for (uint s = 0; s < CEventNoticeSlots::SlotCount; ++s)
	{
		const CEventNotice &n = _Slots.slot(s);
		if (n.Type == TypeNone)
			continue;
		log.displayNL("  EV%u: %s (%s), starts in %d s, ends in %d s, at %d %d", s, EventNoticeTypeNames[n.Type], n.Key.c_str(),
			(sint32)(n.Start - now), (sint32)(n.End - now), n.X / 1000, n.Y / 1000);
	}
}

//-----------------------------------------------------------------------------
uint32 CEventNoticeManager::CTickOfSecond::get(uint32 second, uint32 now)
{
	// the second may be past (an event under way)
	const double step = CTickEventHandler::getGameTimeStep();
	const sint64 tick = max((sint64)CTickEventHandler::getGameCycle() + (sint64)(((double)second - (double)now) / step), (sint64)1);
	const sint64 drift = tick - (sint64)Tick;
	if (second != Second || (double)(drift < 0 ? -drift : drift) * step > 3.0)
	{
		Second = second;
		Tick = (uint32)tick;
	}
	return Tick;
}

//-----------------------------------------------------------------------------
void CEventNoticeManager::collectOutposts(vector<CEventNotice> &notices, uint32 now)
{
	const uint64 latestStart = (uint64)now + (uint64)EventNoticeLeadMinutes.get() * 60;
	map<uint32, uint32> starts;

	const vector<CSmartPtr<COutpost> > &outposts = COutpostManager::getInstance().getOutposts();
	for (uint i = 0; i < outposts.size(); ++i)
	{
		const COutpost *outpost = outposts[i];
		if (outpost == NULL)
			continue;
		uint32 start, end;
		if (!outpost->getFightPeriod(start, end))
			continue;
		const uint32 alias = (uint32)outpost->getAlias();
		const map<uint32, uint32>::const_iterator previous = _FightStarts.find(alias);
		if (previous != _FightStarts.end())
			start = CEventNoticeSlots::keepStart(previous->second, start, now);
		if ((uint64)start > latestStart)
			continue;
		starts[alias] = start;

		CEventNotice n;
		n.Source = SourceOutpost;
		n.Key = NLMISC::toString("%u", alias);
		n.Type = TypeOutpost;
		n.Start = start;
		n.End = end;
		n.X = outpost->getCenterX();
		n.Y = outpost->getCenterY();
		n.Sheet = outpost->getSheet().asInt();
		notices.push_back(n);
	}

	_FightStarts.swap(starts);
}

//-----------------------------------------------------------------------------
void CEventNoticeManager::collectPosted(vector<CEventNotice> &notices, uint32 now)
{
	const uint64 latestStart = (uint64)now + (uint64)EventNoticeLeadMinutes.get() * 60;

	for (map<uint32, CPosted>::iterator it = _Posted.begin(); it != _Posted.end(); )
	{
		const CPosted &p = it->second;
		if (now >= p.End)
		{
			_Posted.erase(it++);
			continue;
		}
		if ((uint64)p.Start <= latestStart)
		{
			CEventNotice n;
			n.Source = SourcePosted;
			n.Key = NLMISC::toString("%u", it->first);
			n.Type = (uint8)p.Type;
			n.Start = p.Start;
			n.End = p.End;
			n.X = p.X;
			n.Y = p.Y;
			n.Sheet = p.Sheet;
			notices.push_back(n);
		}
		++it;
	}
}

//-----------------------------------------------------------------------------
// every player in the game gets the 8 slots (the DB only sends what changed; a player who has just entered gets the values at its first
// second, they differ from the empty ones)
void CEventNoticeManager::updatePlayers(uint32 now)
{
	uint32 startTicks[CEventNoticeSlots::SlotCount];
	uint32 endTicks[CEventNoticeSlots::SlotCount];
	uint64 positions[CEventNoticeSlots::SlotCount];
	for (uint s = 0; s < CEventNoticeSlots::SlotCount; ++s)
	{
		const CEventNotice &n = _Slots.slot(s);
		const bool used = n.Type != TypeNone;
		startTicks[s] = used ? _StartTicks[s].get(n.Start, now) : 0;
		endTicks[s] = used ? _EndTicks[s].get(n.End, now) : 0;
		positions[s] = (((uint64)(uint32)n.X) << 32) | (uint64)(uint32)n.Y;
	}

	const CPlayerManager::TMapPlayers &players = PlayerManager.getPlayers();
	for (CPlayerManager::TMapPlayers::const_iterator it = players.begin(); it != players.end(); ++it)
	{
		CPlayer *p = it->second.Player;
		CCharacter *c = p ? p->getActiveCharacter() : NULL;
		if (!c || !c->getEnterFlag())
			continue;

		for (uint s = 0; s < CEventNoticeSlots::SlotCount; ++s)
		{
			const CEventNotice &n = _Slots.slot(s);
			c->eventNoticeToDatabase(s, n.Type, startTicks[s], endTicks[s], positions[s], n.Sheet);
		}
	}
}

//-----------------------------------------------------------------------------
void CEventNoticeManager::tickUpdate()
{
	const uint32 now = CTime::getSecondsSince1970();
	if (now == _LastSecond)
		return;
	_LastSecond = now;

	vector<CEventNotice> notices;
	if (EventNoticesEnabled.get())
	{
		CCaravanManager::getInstance().getNotices(notices, now);
		for (uint i = 0; i < notices.size(); ++i)
		{
			notices[i].Source = SourceCaravan;
			notices[i].Type = TypeCaravan;
		}
		collectOutposts(notices, now);
		collectPosted(notices, now);
		const uint first = (uint)notices.size();
		CSpireManager::getInstance().getNotices(notices, now);
		for (uint i = first; i < notices.size(); ++i)
			notices[i].Source = SourceSpire;
	}
	else
		_FightStarts.clear();

	_Slots.update(notices);
	updatePlayers(now);
}


//-----------------------------------------------------------------------------
// a whole number or a number with decimals, nothing else
static bool readNumber(const string &text, double limit, double &value)
{
	if (text.empty())
		return false;
	char *end = NULL;
	errno = 0;
	value = strtod(text.c_str(), &end);
	// the comparison also refuses a NaN
	return errno == 0 && *end == '\0' && value >= -limit && value <= limit;
}

NLMISC_COMMAND(eventNotice, "Classic+: the event notices of the players: list them, post one (minutes until its start, negative when it is under way; minutes it lasts from its start; position in metres, 0 0 = no place) or remove a posted one", "list | add <caravan|outpost|kitin> <minutes until start> <minutes long> <x> <y> [outpost sheet] | remove <id|all>")
{
	if (args.empty())
		return false;
	CEventNoticeManager &manager = CEventNoticeManager::getInstance();

	if (args[0] == "list")
	{
		if (args.size() != 1)
			return false;
		manager.list(log);
		return true;
	}

	if (args[0] == "remove")
	{
		if (args.size() != 2)
			return false;
		if (args[1] == "all")
		{
			log.displayNL("%u posted notices removed", manager.removeAll());
			return true;
		}
		double id;
		if (!readNumber(args[1], 4e9, id) || id < 1 || !manager.remove((uint32)id))
			log.displayNL("no posted notice '%s' (see eventNotice list)", args[1].c_str());
		else
			log.displayNL("notice %u removed", (uint32)id);
		return true;
	}

	if (args[0] != "add" || args.size() < 6 || args.size() > 7)
		return false;

	CEventNoticeManager::TType type = CEventNoticeManager::TypeNone;
	for (uint t = CEventNoticeManager::TypeCaravan; t <= CEventNoticeManager::TypeKitin; ++t)
		if (args[1] == EventNoticeTypeNames[t])
			type = (CEventNoticeManager::TType)t;
	if (type == CEventNoticeManager::TypeNone)
	{
		log.displayNL("unknown type '%s'", args[1].c_str());
		return false;
	}

	double untilStart, length, x, y;
	// a year in minutes; positions whose millimetres fit in 32 bits
	if (!readNumber(args[2], 525600.0, untilStart) || !readNumber(args[3], 525600.0, length)
		|| !readNumber(args[4], 2000000.0, x) || !readNumber(args[5], 2000000.0, y))
	{
		log.displayNL("bad number");
		return false;
	}
	if (length <= 0.0 || untilStart + length <= 0.0)
	{
		log.displayNL("the event must last some time and not be over");
		return true;
	}

	CSheetId sheet = CSheetId::Unknown;
	if (args.size() == 7)
	{
		if (type != CEventNoticeManager::TypeOutpost)
		{
			log.displayNL("only an outpost notice has a sheet");
			return true;
		}
		const string name = args[6].find('.') == string::npos ? args[6] + ".outpost" : args[6];
		if (name.size() < 8 || name.compare(name.size() - 8, 8, ".outpost") != 0 || !sheet.buildSheetId(name))
		{
			log.displayNL("unknown outpost sheet '%s'", args[6].c_str());
			return true;
		}
	}

	const uint32 now = CTime::getSecondsSince1970();
	const uint32 start = (uint32)((sint64)now + (sint64)(untilStart * 60.0));
	const uint32 end = (uint32)((sint64)start + (sint64)(length * 60.0));
	const uint32 id = manager.post(type, start, end, (sint32)(x * 1000.0), (sint32)(y * 1000.0), sheet);
	if (id == 0)
		log.displayNL("notice refused: the event must last some time and not be over");
	else
		log.displayNL("notice %u posted", id);
	return true;
}
