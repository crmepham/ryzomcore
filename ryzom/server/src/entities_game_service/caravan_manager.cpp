// Classic+ caravan camp, see caravan_manager.h

#include "stdpch.h"

#include <algorithm>
#include <sstream>

#include "nel/misc/command.h"
#include "nel/misc/time_nl.h"

#include "server_share/msg_ai_service.h"
#include "server_share/used_continent.h"
#include "world_instances.h"
#include "mission_manager/ai_alias_translator.h"
#include "player_manager/player_manager.h"
#include "player_manager/player.h"
#include "player_manager/character.h"
#include "phrase_manager/phrase_utilities_functions.h"

#include "egs_variables.h"
#include "caravan_manager.h"

using namespace std;
using namespace NLMISC;

extern CPlayerManager PlayerManager;

// seconds of the first minute after a start the schedule is not looked at (the AI service must be up to get the events)
static const uint32 CaravanStartupDelay = 60;
// the sit counter of a player who got the blessing while seated: nothing more to count until he stands
static const uint32 CaravanSitDone = 0xFFFFFFFF;
// a phase that began less than this many seconds ago is announced to the players (an older one is a resume after a restart)
static const uint32 CaravanAnnounceWindow = 15;


//-----------------------------------------------------------------------------
CCaravanManager &CCaravanManager::getInstance()
{
	static CCaravanManager instance;
	return instance;
}

//-----------------------------------------------------------------------------
CCaravanManager::CCaravanManager()
: _Phase(PhaseNone), _LastScheduled(0), _LastSecond(0), _StartSecond(0)
{
	_ActiveCamp.X = _ActiveCamp.Y = 0.f;
	_ActiveCamp.Continent = CONTINENT::UNKNOWN;
}

//-----------------------------------------------------------------------------
const char *CCaravanManager::phaseName(TPhase phase)
{
	switch (phase)
	{
	case PhaseArrive:	return "arrive";
	case PhaseCamp:		return "camp";
	case PhaseDepart:	return "depart";
	default:			return "none";
	}
}

//-----------------------------------------------------------------------------
// CaravanCamps: "id x y id x y ..."
void CCaravanManager::loadCamps()
{
	if (_CampsSource == CaravanCamps.get() && !_Camps.empty())
		return;
	_CampsSource = CaravanCamps.get();
	_Camps.clear();

	vector<string> tokens;
	explode(_CampsSource, string(" "), tokens, true);
	for (uint i = 0; i + 2 < tokens.size(); i += 3)
	{
		CCamp camp;
		camp.Id = tokens[i];
		fromString(tokens[i+1], camp.X);
		fromString(tokens[i+2], camp.Y);
		// the continent is the part of the id before the first '_'
		camp.Continent = CONTINENT::toContinent(camp.Id.substr(0, camp.Id.find('_')));
		if (camp.Continent == CONTINENT::UNKNOWN)
		{
			nlwarning("<CCaravanManager::loadCamps> camp '%s': unknown continent (the id must start with the continent name), skipped", camp.Id.c_str());
			continue;
		}
		_Camps.push_back(camp);
	}
	if (tokens.size() % 3 != 0)
		nlwarning("<CCaravanManager::loadCamps> CaravanCamps has %u words, it must be groups of 3 (id x y)", (uint)tokens.size());
}

//-----------------------------------------------------------------------------
// the visit of the schedule whose window (travel in, stay, travel out) holds that time
CCaravanManager::CVisit CCaravanManager::scheduledVisit(uint32 now) const
{
	CVisit none;
	if (_Camps.empty())
		return none;

	vector<uint32> hours;
	vector<string> tokens;
	explode(CaravanSlotHoursUtc.get(), string(" "), tokens, true);
	for (uint i = 0; i < tokens.size(); ++i)
	{
		uint32 h;
		if (fromString(tokens[i], h) && h < 24)
			hours.push_back(h);
	}
	if (hours.empty())
		return none;
	sort(hours.begin(), hours.end());

	const uint32 travel = CaravanTravelMinutes.get() * 60;
	const uint32 stay = CaravanStayMinutes.get() * 60;
	const uint32 today = now / 86400;
	for (uint32 day = (today > 0 ? today - 1 : 0); day <= today + 1; ++day)
	{
		for (uint i = 0; i < hours.size(); ++i)
		{
			const uint32 arrival = day * 86400 + hours[i] * 3600;
			if (now + travel >= arrival && now < arrival + stay + travel)
			{
				// slot n goes to camp n mod count
				CVisit v;
				v.Camp = (sint32)(((uint64)day * hours.size() + i) % _Camps.size());
				v.Arrival = arrival;
				return v;
			}
		}
	}
	return none;
}

//-----------------------------------------------------------------------------
CCaravanManager::TPhase CCaravanManager::phaseOf(const CVisit &visit, uint32 now, uint32 &phaseStart) const
{
	const uint32 travel = CaravanTravelMinutes.get() * 60;
	const uint32 stay = CaravanStayMinutes.get() * 60;
	phaseStart = 0;
	if (now + travel < visit.Arrival)
		return PhaseNone;
	if (now < visit.Arrival)
	{
		phaseStart = visit.Arrival - travel;
		return PhaseArrive;
	}
	if (now < visit.Arrival + stay)
	{
		phaseStart = visit.Arrival;
		return PhaseCamp;
	}
	if (now < visit.Arrival + stay + travel)
	{
		phaseStart = visit.Arrival + stay;
		return PhaseDepart;
	}
	return PhaseNone;
}

//-----------------------------------------------------------------------------
// send a user event to the groups caravan_<camp>_<phase> and caravan_<camp>_<phase>_1 .. _9
void CCaravanManager::sendGroupEvent(const CCamp &camp, TPhase phase, uint8 eventId)
{
	if (phase == PhaseNone)
		return;
	const uint32 instance = CUsedContinent::instance().getInstanceForContinent(camp.Continent);
	if (instance == std::numeric_limits<uint32>::max())
	{
		nlwarning("<CCaravanManager::sendGroupEvent> camp '%s': no AI instance for the continent", camp.Id.c_str());
		return;
	}

	const string base = "caravan_" + camp.Id + "_" + phaseName(phase);
	for (uint n = 0; n <= 9; ++n)
	{
		const string name = n == 0 ? base : base + NLMISC::toString("_%u", n);
		vector<TAIAlias> aliases;
		CAIAliasTranslator::getInstance()->getGroupAliasesFromName(name, aliases);
		if (aliases.empty())
		{
			// not an error: a camp has as many groups as its primitive makes
			if (_MissingGroups.insert(name).second)
				nldebug("<CCaravanManager::sendGroupEvent> no AI group named '%s'", name.c_str());
			continue;
		}
		for (uint i = 0; i < aliases.size(); ++i)
		{
			CUserEventMsg eventMsg;
			eventMsg.InstanceNumber = instance;
			eventMsg.GrpAlias = aliases[i];
			eventMsg.EventId = eventId;
			CWorldInstances::instance().msgToAIInstance(eventMsg.InstanceNumber, eventMsg);
		}
	}
}

//-----------------------------------------------------------------------------
void CCaravanManager::broadcast(const string &msgName)
{
	const CPlayerManager::TMapPlayers &players = PlayerManager.getPlayers();
	for (CPlayerManager::TMapPlayers::const_iterator it = players.begin(); it != players.end(); ++it)
	{
		CPlayer *p = it->second.Player;
		CCharacter *c = p ? p->getActiveCharacter() : NULL;
		if (c && c->getEnterFlag())
			CCharacter::sendDynamicSystemMessage(c->getEntityRowId(), msgName);
	}
}

//-----------------------------------------------------------------------------
// change the phase of the visit: the groups of the old phase go away, those of the new one come
void CCaravanManager::enterPhase(TPhase phase, bool announce)
{
	if (phase == _Phase)
		return;
	nlinfo("<CCaravanManager::enterPhase> camp %s: %s -> %s", _ActiveCamp.Id.c_str(), phaseName(_Phase), phaseName(phase));
	sendGroupEvent(_ActiveCamp, _Phase, 1);
	_Phase = phase;
	sendGroupEvent(_ActiveCamp, _Phase, 0);

	if (announce)
	{
		string campKey = _ActiveCamp.Id;
		for (uint i = 0; i < campKey.size(); ++i)
			campKey[i] = (char)toupper(campKey[i]);
		switch (phase)
		{
		case PhaseArrive:	broadcast("CARAVAN_COMING_" + campKey); break;
		case PhaseCamp:		broadcast("CARAVAN_ARRIVED_" + campKey); break;
		case PhaseDepart:	broadcast("CARAVAN_LEAVING_" + campKey); break;
		default:;
		}
	}
}

//-----------------------------------------------------------------------------
void CCaravanManager::endVisit()
{
	if (_Visit.Camp < 0)
		return;
	enterPhase(PhaseNone, false);
	_Visit = CVisit();
}

//-----------------------------------------------------------------------------
void CCaravanManager::beginVisit(const CVisit &visit)
{
	endVisit();
	_Visit = visit;
	_ActiveCamp = _Camps[visit.Camp];
	_Phase = PhaseNone;
}

//-----------------------------------------------------------------------------
bool CCaravanManager::start(const string &campId)
{
	loadCamps();
	for (uint i = 0; i < _Camps.size(); ++i)
	{
		if (_Camps[i].Id == campId)
		{
			CVisit v;
			v.Camp = (sint32)i;
			v.Arrival = CTime::getSecondsSince1970() + CaravanTravelMinutes.get() * 60;
			beginVisit(v);
			_LastSecond = 0;	// look at the new visit this tick
			return true;
		}
	}
	return false;
}

//-----------------------------------------------------------------------------
bool CCaravanManager::campNow(const string &campId)
{
	loadCamps();
	for (uint i = 0; i < _Camps.size(); ++i)
	{
		if (_Camps[i].Id == campId)
		{
			CVisit v;
			v.Camp = (sint32)i;
			v.Arrival = CTime::getSecondsSince1970();
			beginVisit(v);
			_LastSecond = 0;
			return true;
		}
	}
	return false;
}

//-----------------------------------------------------------------------------
void CCaravanManager::stop()
{
	if (_Visit.Camp < 0)
		return;
	// the camp phase is over now: the caravan walks out
	_Visit.Arrival = CTime::getSecondsSince1970() - CaravanStayMinutes.get() * 60;
	_LastSecond = 0;
}

//-----------------------------------------------------------------------------
void CCaravanManager::status(CLog &log)
{
	loadCamps();
	const uint32 now = CTime::getSecondsSince1970();
	log.displayNL("Caravan: %s, slots (UTC hours) '%s', travel %u min, stay %u min", CaravanEnabled.get() ? "enabled" : "disabled",
		CaravanSlotHoursUtc.get().c_str(), (uint)CaravanTravelMinutes.get(), (uint)CaravanStayMinutes.get());
	for (uint i = 0; i < _Camps.size(); ++i)
		log.displayNL("  camp %s: fire at %.0f %.0f (%s)", _Camps[i].Id.c_str(), _Camps[i].X, _Camps[i].Y, CONTINENT::toString(_Camps[i].Continent).c_str());
	if (_Visit.Camp < 0)
	{
		log.displayNL("  no visit now");
		return;
	}
	const uint32 stay = CaravanStayMinutes.get() * 60;
	log.displayNL("  visit of %s, phase %s, camp phase from %d s ago to %d s from now", _ActiveCamp.Id.c_str(), phaseName(_Phase),
		(sint32)(now - _Visit.Arrival), (sint32)(_Visit.Arrival + stay - now));
	uint32 sitting = 0, blessed = 0;
	const CPlayerManager::TMapPlayers &players = PlayerManager.getPlayers();
	for (CPlayerManager::TMapPlayers::const_iterator it = players.begin(); it != players.end(); ++it)
	{
		CPlayer *pl = it->second.Player;
		CCharacter *c = pl ? pl->getActiveCharacter() : NULL;
		if (!c)
			continue;
		if (c->CaravanSitCount != 0 && c->CaravanSitCount != CaravanSitDone)
			++sitting;
		if (c->hasCaravanBlessing())
			++blessed;
	}
	log.displayNL("  players counting their sitting seconds: %u, with the blessing: %u", sitting, blessed);
}

//-----------------------------------------------------------------------------
// once a second: the blessing of every online player counts down; in the camp phase the seated players near the fire count up
void CCaravanManager::updatePlayers()
{
	const bool inCamp = (_Phase == PhaseCamp);
	const sint32 fireX = (sint32)(_ActiveCamp.X * 1000.f);
	const sint32 fireY = (sint32)(_ActiveCamp.Y * 1000.f);
	const float radius = CaravanFireRadius.get() * 1000.f;
	const float radius2 = radius * radius;

	const CPlayerManager::TMapPlayers &players = PlayerManager.getPlayers();
	for (CPlayerManager::TMapPlayers::const_iterator it = players.begin(); it != players.end(); ++it)
	{
		CPlayer *p = it->second.Player;
		CCharacter *c = p ? p->getActiveCharacter() : NULL;
		if (!c || !c->getEnterFlag())
			continue;

		c->caravanBlessingSecondTick();

		bool near = false;
		if (inCamp && !c->isDead() && c->getMode() == MBEHAV::SIT)
		{
			const float dx = (float)(c->getState().X() - fireX);
			const float dy = (float)(c->getState().Y() - fireY);
			near = (dx * dx + dy * dy <= radius2);
		}
		if (!near)
		{
			c->CaravanSitCount = 0;
			continue;
		}
		if (c->CaravanSitCount == CaravanSitDone)
			continue;
		if (++c->CaravanSitCount == 1)
			CCharacter::sendDynamicSystemMessage(c->getEntityRowId(), "CARAVAN_SIT_START");
		if (c->CaravanSitCount >= CaravanSitSeconds.get())
		{
			c->CaravanSitCount = CaravanSitDone;
			c->caravanGrantBlessing(CaravanBlessingMinutes.get() * 60);
			SM_STATIC_PARAMS_1(params, STRING_MANAGER::integer);
			params[0].Int = (sint32)CaravanBlessingMinutes.get();
			CCharacter::sendDynamicSystemMessage(c->getEntityRowId(), "CARAVAN_BLESSING_GIVEN", params);
		}
	}
}

//-----------------------------------------------------------------------------
void CCaravanManager::tickUpdate()
{
	const uint32 now = CTime::getSecondsSince1970();
	if (_StartSecond == 0)
		_StartSecond = now;
	if (now == _LastSecond)
		return;
	_LastSecond = now;

	loadCamps();

	// a visit of the schedule (not before the AI service had time to start: a visit under way is resumed from the clock)
	if (_Visit.Camp < 0 && CaravanEnabled.get() && now >= _StartSecond + CaravanStartupDelay)
	{
		const CVisit v = scheduledVisit(now);
		if (v.Camp >= 0 && v.Arrival > _LastScheduled)
		{
			_LastScheduled = v.Arrival;
			beginVisit(v);
		}
	}

	if (_Visit.Camp >= 0)
	{
		uint32 phaseStart;
		const TPhase phase = phaseOf(_Visit, now, phaseStart);
		if (phase == PhaseNone)
			endVisit();
		else
			enterPhase(phase, now - phaseStart < CaravanAnnounceWindow);
	}

	updatePlayers();
}


//-----------------------------------------------------------------------------
// Admin commands
//-----------------------------------------------------------------------------
NLMISC_COMMAND(caravanStart, "Classic+: run a caravan visit of a camp now (the caravan walks in, then the camp is up)", "<camp id, e.g. fyros_1>")
{
	if (args.size() != 1)
		return false;
	if (!CCaravanManager::getInstance().start(args[0]))
	{
		log.displayNL("unknown camp '%s' (see caravanStatus)", args[0].c_str());
		return true;
	}
	log.displayNL("caravan visit of %s started", args[0].c_str());
	return true;
}

NLMISC_COMMAND(caravanCamp, "Classic+: run a caravan visit of a camp now, the camp is up at once", "<camp id, e.g. fyros_1>")
{
	if (args.size() != 1)
		return false;
	if (!CCaravanManager::getInstance().campNow(args[0]))
	{
		log.displayNL("unknown camp '%s' (see caravanStatus)", args[0].c_str());
		return true;
	}
	log.displayNL("caravan camp %s is up", args[0].c_str());
	return true;
}

NLMISC_COMMAND(caravanStop, "Classic+: end the current caravan visit (the caravan walks out)", "")
{
	if (args.size() != 0)
		return false;
	CCaravanManager::getInstance().stop();
	log.displayNL("caravan visit ended");
	return true;
}

NLMISC_COMMAND(caravanStatus, "Classic+: the caravan schedule, the camps and the visit under way", "")
{
	if (args.size() != 0)
		return false;
	CCaravanManager::getInstance().status(log);
	return true;
}
