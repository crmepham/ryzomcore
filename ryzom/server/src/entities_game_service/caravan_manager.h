// Classic+ caravan camp: a continuous real-clock schedule (UTC) so that a camp is always up. Visit n (n = seconds since 1970 / P, P = the
// stay) has its camp phase planned in [n*P, (n+1)*P): the next caravan walks in during the last minutes of the camp before it, and the old
// one walks out while the new camp is up. Several visits run at the same time, each with its own state (CCaravanManager::CRunning).
// The camp of visit n comes from campOfVisit(n): no camp repeats within 3 consecutive visits.
// The EGS drives every step: it tells the AI groups of the camp to spawn and despawn (user events), warns the players,
// and gives the Caravan Blessing to the players who sit by a fire (see CCharacter::caravanGrantBlessing).
//
// AI contract: the groups of a camp are named caravan_<camp>_<phase> (and caravan_<camp>_<phase>_1 .. _9),
// phase = arrive | camp | depart. user_event_0 spawns a group, user_event_1 despawns it.
//
// Riders: in the arrive and depart phases the group caravan_<camp>_<phase> is the procession (it walks, with saddled mounts: sheets
// chid*), and the groups caravan_<camp>_<phase>_1 .. _9 hold homins standing (not moving) exactly on the spawn place of some of those mounts.
// A few seconds after the spawn the EGS seats each of those homins on the nearest free mount, like a player on a mount (modes, rider
// and mounted properties, ACQUIRE_CONTROL: the GPMS then carries the rider with the mount, the AI does not move the rider). It
// seats them off before the groups despawn, and when one of the two is gone or dead.

#ifndef RYZOM_CARAVAN_MANAGER_H
#define RYZOM_CARAVAN_MANAGER_H

#include "nel/misc/types_nl.h"
#include "nel/misc/log.h"
#include "game_share/continent.h"
#include "game_share/base_types.h"
#include "event_notice_slots.h"

#include <string>
#include <vector>
#include <set>
#include <map>

class CCharacter;
class CCreature;

class CCaravanManager
{
public:
	static CCaravanManager &getInstance();

	enum TPhase { PhaseNone, PhaseArrive, PhaseCamp, PhaseDepart };

	/// called every EGS tick: does its work once a second
	void tickUpdate();

	enum TStartResult { StartOk, StartUnknownCamp, StartCampRunning };

	/// admin: run an extra visit of that camp now (travel phase, then camp). The scheduled visits go on.
	TStartResult start(const std::string &campId);
	/// admin: run an extra visit of that camp now, in the camp phase at once.
	TStartResult campNow(const std::string &campId);
	/// admin: the caravan of that camp leaves (empty id: every running visit, scheduled or not). Returns how many visits were told to leave.
	uint stop(const std::string &campId);
	/// Classic+: a player talks to the Keeper of Offerings of a camp (BOTCHAT:OFFERING_OPEN): refuses (system message) or opens the
	/// bubble of the dynamic chat in which the Keeper tells what Atys asks, with the answers "Make the offering" and "Not now"
	void offeringOpen(CCharacter &c);
	/// Classic+: the player answered a bubble (BOTCHAT:DYNCHAT_SEND). Returns true when it was the question of a Keeper of Offerings (and
	/// has been handled), false when it belongs to the missions.
	bool offeringAnswer(CCharacter &c, const TDataSetRow &botRow, uint8 choice);

	/// Classic+: the visits to announce (event notices): walking in, or in the first EventNoticeCaravanMinutes of the camp. The key is the
	/// visit number (a manual visit: the camp id), the place the camp fire, the end the end of the camp. Source and Type are not set.
	void getNotices(std::vector<CEventNotice> &notices, uint32 now) const;

	/// admin: describe the state
	void status(NLMISC::CLog &log);
	/// admin: the next visits of the schedule (camp, UTC times) and a check of the camp order rule over many visits
	void scheduleReport(NLMISC::CLog &log, uint count);

	/// the camp (index in 0 .. campCount-1) of visit n of the schedule. A pure function of n and campCount: no camp repeats within 3 consecutive
	/// visits (for campCount >= 3).
	static uint32 campOfVisit(uint64 n, uint32 campCount);
	/// true when no camp repeats within 3 consecutive visits among the visits 0 .. visitCount-1 and every camp comes once per cycle; else the first bad visit is set
	static bool checkCampOrder(uint32 campCount, uint64 visitCount, uint64 &badVisit);

private:
	CCaravanManager();

	struct CCamp
	{
		std::string			Id;
		float				X, Y;		// fire position, metres
		CONTINENT::TContinent Continent;
	};

	/// a rider (homin of the group caravan_<camp>_<phase>_n) seated on a mount (creature of the procession group)
	struct CRide
	{
		NLMISC::CEntityId	Rider;
		NLMISC::CEntityId	Mount;
		bool				MountWasMountable;
		CRide() : MountWasMountable(false) {}
	};

	/// a running visit, with everything that is per visit
	struct CRunning
	{
		CCamp				Camp;			// copy of the camp (the camp list may be reloaded while the visit runs)
		sint64				Index;			// the visit number of the schedule, -1 for a manual visit
		uint32				Arrival;		// the second (since 1970) the camp phase begins (moves with an early or late arrival)
		uint32				ArriveLatest;	// the arrival waits for CaravanArrivePercent of the procession until then
		uint32				CampEnd;		// the second the camp phase ends (the caravan walks out from then on)
		uint32				PlannedEnd;		// scheduled visits: the planned end of the camp phase, CampEnd may be later (hand-over)
		bool				Stopped;		// told to leave by an admin
		TPhase				Phase;
		std::vector<CRide>	Rides;
		uint32				PairFrom;		// second range in which the riders of the phase are paired (0 = none)
		uint32				PairUntil;
		CRunning() : Index(-1), Arrival(0), ArriveLatest(0), CampEnd(0), PlannedEnd(0), Stopped(false), Phase(PhaseNone), PairFrom(0), PairUntil(0)
		{
			Camp.X = Camp.Y = 0.f;
			Camp.Continent = CONTINENT::UNKNOWN;
		}
	};

	void loadCamps();
	CRunning *findRunning(const std::string &campId);
	TPhase phaseOf(const CRunning &visit, uint32 now, uint32 &phaseStart) const;
	void enterPhase(CRunning &visit, TPhase phase);
	/// the living creatures of the procession of the phase of the visit (leader, column, riders) and how many are within CaravanArriveRadius of the fire
	void countProcession(const CRunning &visit, uint32 &total, uint32 &arrived) const;
	void endVisit(CRunning &visit);
	/// adds a running visit (false when its camp is already running)
	bool beginVisit(const CRunning &visit);
	/// begins the scheduled visits whose window holds that time
	void beginScheduled(uint32 now);
	void sendGroupEvent(const CCamp &camp, TPhase phase, uint8 eventId);
	void updatePlayers();
	/// the aura shown on a player who just received the blessing (not when it is extended), cleared after CaravanBlessingFxSeconds
	void startBlessingFx(CCharacter &c, uint32 now);
	void updateBlessingFx(uint32 now);
	/// Classic+: the marker of the caravan on the map: state (0 none, 1 arriving, 2 camped, 3 leaving), position (X << 32 | Y, millimeters) and end tick of the phase.
	/// It shows the visit in the camp phase that came up last; none: an arriving one (then a leaving one).
	void computeMapMarker(uint8 &state, uint64 &pos, uint32 &endTick);

	void updateRides(CRunning &visit, uint32 now);
	void pairRiders(CRunning &visit);
	void seat(CRunning &visit, CCreature &rider, CCreature &mount);
	void unseat(const CRide &ride);
	void unseatAll(CRunning &visit);
	static const char *phaseName(TPhase phase);

	std::vector<CCamp>	_Camps;
	std::string			_CampsSource;		// the CaravanCamps value _Camps was built from
	std::vector<CRunning>	_Visits;		// the visits under way
	std::set<uint64>	_Taken;				// scheduled visit numbers already begun (or skipped): a visit is never begun twice
	uint32				_StartSecond;
	uint32				_LastSecond;
	uint32				_MarkEndSecond;		// end of the phase (second since 1970) _MarkEndTick was computed for
	uint32				_MarkEndTick;
	std::set<std::string>	_MissingGroups;	// group names already reported as missing
	/// the question a Keeper of Offerings asked a player: the terms are the server's, the answer only says yes or no
	struct COffering
	{
		TDataSetRow	Bot;
		uint32		Seconds;
		uint32		Dappers;
		uint32		Until;		// second (since 1970) after which the question is no more valid
		COffering() : Seconds(0), Dappers(0), Until(0) {}
	};
	std::map<TDataSetRow, COffering>	_Offerings;	// per player
	/// Classic+: the player gives the offering after the question; asks again when the terms are no more the same
	void offering(CCharacter &c, uint32 seconds, uint32 dappers);
	std::map<TDataSetRow, uint32>	_BlessingFxEnd;	// players showing the blessing aura, and when it ends
};

#endif // RYZOM_CARAVAN_MANAGER_H
