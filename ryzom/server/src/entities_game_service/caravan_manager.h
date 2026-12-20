// Classic+ caravan camp: twice a day (real clock, UTC) a caravan walks to a camp, stays an hour and leaves.
// The EGS drives every step: it tells the AI groups of the camp to spawn and despawn (user events), warns the players,
// and gives the Caravan Blessing to the players who sit by the fire (see CCharacter::caravanGrantBlessing).
//
// AI contract: the groups of a camp are named caravan_<camp>_<phase> (and caravan_<camp>_<phase>_1 .. _9),
// phase = arrive | camp | depart. user_event_0 spawns a group, user_event_1 despawns it.

#ifndef RYZOM_CARAVAN_MANAGER_H
#define RYZOM_CARAVAN_MANAGER_H

#include "nel/misc/types_nl.h"
#include "nel/misc/log.h"
#include "game_share/continent.h"

#include <string>
#include <vector>
#include <set>

class CCharacter;

class CCaravanManager
{
public:
	static CCaravanManager &getInstance();

	enum TPhase { PhaseNone, PhaseArrive, PhaseCamp, PhaseDepart };

	/// called every EGS tick: does its work once a second
	void tickUpdate();

	/// admin: run a visit of that camp now (travel phase, then camp). Returns false for an unknown camp.
	bool start(const std::string &campId);
	/// admin: run a visit of that camp now, in the camp phase at once. Returns false for an unknown camp.
	bool campNow(const std::string &campId);
	/// admin: end the current visit (the caravan leaves)
	void stop();
	/// admin: describe the state
	void status(NLMISC::CLog &log);

private:
	CCaravanManager();

	struct CCamp
	{
		std::string			Id;
		float				X, Y;		// fire position, metres
		CONTINENT::TContinent Continent;
	};

	/// a visit: camp index and the second (since 1970) the caravan arrives (the camp phase begins)
	struct CVisit
	{
		sint32	Camp;
		uint32	Arrival;
		CVisit() : Camp(-1), Arrival(0) {}
	};

	void loadCamps();
	/// the scheduled visit whose window includes that time (Camp -1 = none)
	CVisit scheduledVisit(uint32 now) const;
	TPhase phaseOf(const CVisit &visit, uint32 now, uint32 &phaseStart) const;
	void enterPhase(TPhase phase, bool announce);
	void endVisit();
	void beginVisit(const CVisit &visit);
	void sendGroupEvent(const CCamp &camp, TPhase phase, uint8 eventId);
	void broadcast(const std::string &msgName);
	void updatePlayers();
	static const char *phaseName(TPhase phase);

	std::vector<CCamp>	_Camps;
	std::string			_CampsSource;		// the CaravanCamps value _Camps was built from
	CVisit				_Visit;
	CCamp				_ActiveCamp;		// copy of the camp of the visit under way
	uint32				_StartSecond;
	TPhase				_Phase;
	uint32				_LastScheduled;		// arrival second of the last scheduled visit taken
	uint32				_LastSecond;
	std::set<std::string>	_MissingGroups;	// group names already reported as missing
};

#endif // RYZOM_CARAVAN_MANAGER_H
