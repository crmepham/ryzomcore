// Classic+ caravan camp, see caravan_manager.h

#include "stdpch.h"

#include <algorithm>
#include <sstream>

#include "nel/misc/command.h"
#include "nel/misc/time_nl.h"

#include "game_share/tick_event_handler.h"
#include "game_share/visual_fx.h"
#include "server_share/msg_ai_service.h"
#include "server_share/used_continent.h"
#include "world_instances.h"
#include "mission_manager/ai_alias_translator.h"
#include "player_manager/player_manager.h"
#include "player_manager/player.h"
#include "player_manager/character.h"
#include "phrase_manager/phrase_utilities_functions.h"
#include "creature_manager/creature_manager.h"
#include "creature_manager/creature.h"

#include "egs_variables.h"
#include "nel/net/message.h"
#include "nel/net/unified_network.h"
#include "game_share/bot_chat_types.h"
#include "game_share/generic_xml_msg_mngr.h"
#include "caravan_manager.h"

using namespace std;
using namespace NLMISC;

extern CPlayerManager PlayerManager;

// seconds of the first minute after a start the schedule is not looked at (the AI service must be up to get the events)
static const uint32 CaravanStartupDelay = 60;
// seconds of blessing added by every full CaravanSitSeconds of sitting by the fire (CaravanBlessingPerSitMinute minutes per sitting minute)
static uint32 sitBlessingStepSeconds()
{
	return (uint32)max(0.0, (double)CaravanSitSeconds.get() * (double)CaravanBlessingPerSitMinute.get());
}
// end of the camp of scheduled visit n (start n * period): it packs up two walks before the next camp, so that its walk out ends as
// the next caravan starts walking in, and the event notice of the coming caravan never shows while a camp is still up or leaving
static uint64 scheduledCampEnd(uint64 n, uint64 period, uint64 travel)
{
	const uint64 start = n * period;
	return (period > 2 * travel + 60) ? start + period - 2 * travel : start + period;
}

// riders: seconds after the spawn of a procession when the pairing of riders and mounts starts and stops being tried
// (the bots spawn a moment after the event; later the mounts have walked away from the places the riders stand on)
static const uint32 CaravanRideFrom = 2;
static const uint32 CaravanRideUntil = 12;
// a rider is seated on the nearest free mount if it is at most that far (metres) from it
static const double CaravanRideRadius = 8.0;


//-----------------------------------------------------------------------------
CCaravanManager &CCaravanManager::getInstance()
{
	static CCaravanManager instance;
	return instance;
}

//-----------------------------------------------------------------------------
CCaravanManager::CCaravanManager()
: _StartSecond(0), _LastSecond(0), _MarkEndSecond(0), _MarkEndTick(0)
{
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
// the PRNG of the camp order: a fixed xorshift64* so the order is the same on every platform and build
static uint64 campRngNext(uint64 &state)
{
	state ^= state >> 12;
	state ^= state << 25;
	state ^= state >> 27;
	return state * 0x2545F4914F6CDD1DULL;
}

//-----------------------------------------------------------------------------
// the camp order of cycle k as it comes out of the shuffle (before the fix of the first positions)
static void rawCyclePermutation(uint64 k, uint32 count, vector<uint32> &perm)
{
	perm.resize(count);
	for (uint32 i = 0; i < count; ++i)
		perm[i] = i;
	// seed: k mixed (splitmix64 step) so that neighbour cycles are unrelated; never 0
	uint64 state = (k + 1) * 0x9E3779B97F4A7C15ULL;
	state ^= state >> 30;
	state *= 0xBF58476D1CE4E5B9ULL;
	state ^= state >> 27;
	if (state == 0)
		state = 0x9E3779B97F4A7C15ULL;
	// Fisher-Yates
	for (uint32 i = count - 1; i > 0; --i)
	{
		const uint32 j = (uint32)((campRngNext(state) >> 11) % (uint64)(i + 1));
		swap(perm[i], perm[j]);
	}
}

//-----------------------------------------------------------------------------
// Camp of visit n: the camps come in cycles of count visits, every camp once per cycle in a shuffled order (seeded from the cycle number).
// A camp must not come back before two other camps have had a visit: the first positions of a cycle are fixed against the end of the cycle
// before. The last two positions of a cycle are never touched by that fix (it only moves the first three elements among themselves, the
// last two are at index >= 3 for count >= 5), so the previous cycle's end is its raw shuffle: no recursion.
uint32 CCaravanManager::campOfVisit(uint64 n, uint32 count)
{
	if (count == 0)
		return 0;
	// 3 or 4 camps: the plain rotation already satisfies the rule (fewer than 3 cannot)
	if (count < 5)
		return (uint32)(n % count);

	const uint64 k = n / count;
	const uint32 i = (uint32)(n % count);
	vector<uint32> perm;
	rawCyclePermutation(k, count, perm);
	if (k == 0 || i >= 3)
		return perm[i];

	vector<uint32> prev;
	rawCyclePermutation(k - 1, count, prev);
	const uint32 a = prev[count - 1], b = prev[count - 2];
	// position 0: not a, not b; position 1: not a; both taken from the first three elements (three elements always hold a fit)
	uint32 t[3] = { perm[0], perm[1], perm[2] };
	uint32 first = 0;
	while (t[first] == a || t[first] == b)
		++first;
	const uint32 p0 = t[first];
	uint32 rest[2];
	for (uint32 x = 0, r = 0; x < 3; ++x)
		if (x != first)
			rest[r++] = t[x];
	const uint32 p1 = (rest[0] != a) ? rest[0] : rest[1];
	const uint32 p2 = (rest[0] != a) ? rest[1] : rest[0];
	const uint32 fixed[3] = { p0, p1, p2 };
	return fixed[i];
}

//-----------------------------------------------------------------------------
bool CCaravanManager::checkCampOrder(uint32 count, uint64 visitCount, uint64 &badVisit)
{
	badVisit = 0;
	vector<uint32> seen(count, 0);
	uint32 c1 = 0, c2 = 0;	// the camps of the two visits before
	for (uint64 n = 0; n < visitCount; ++n)
	{
		const uint32 c = campOfVisit(n, count);
		if (c >= count)
		{
			badVisit = n;
			return false;
		}
		if (count >= 3 && n >= 2 && (c == c1 || c == c2))
		{
			badVisit = n;
			return false;
		}
		if (count >= 3 && n == 1 && c == c1)
		{
			badVisit = n;
			return false;
		}
		// every camp once per full cycle
		if (n % count == 0)
			fill(seen.begin(), seen.end(), 0);
		if (++seen[c] > 1)
		{
			badVisit = n;
			return false;
		}
		c2 = c1;
		c1 = c;
	}
	return true;
}

//-----------------------------------------------------------------------------
// the phase of a visit at that time (phaseStart: the second it began)
CCaravanManager::TPhase CCaravanManager::phaseOf(const CRunning &visit, uint32 now, uint32 &phaseStart) const
{
	const uint32 travel = CaravanTravelMinutes.get() * 60;
	phaseStart = 0;
	if (now + travel < visit.Arrival)
		return PhaseNone;
	if (now < visit.Arrival)
	{
		phaseStart = visit.Arrival - travel;
		return PhaseArrive;
	}
	if (now < visit.CampEnd)
	{
		phaseStart = visit.Arrival;
		return PhaseCamp;
	}
	if (now < visit.CampEnd + travel)
	{
		phaseStart = max(visit.CampEnd, visit.Arrival);
		return PhaseDepart;
	}
	return PhaseNone;
}

//-----------------------------------------------------------------------------
// send a user event to the groups caravan_<camp>_<phase> and caravan_<camp>_<phase>_0 .. _9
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
	for (sint n = -1; n <= 9; ++n)
	{
		const string name = n < 0 ? base : base + NLMISC::toString("_%d", n);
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
// change the phase of the visit: the groups of the old phase go away, those of the new one come
void CCaravanManager::enterPhase(CRunning &visit, TPhase phase)
{
	if (phase == visit.Phase)
		return;
	nlinfo("<CCaravanManager::enterPhase> camp %s: %s -> %s", visit.Camp.Id.c_str(), phaseName(visit.Phase), phaseName(phase));
	// the riders get off before their groups go
	unseatAll(visit);
	sendGroupEvent(visit.Camp, visit.Phase, 1);
	visit.Phase = phase;
	sendGroupEvent(visit.Camp, visit.Phase, 0);

	visit.PairFrom = visit.PairUntil = 0;
	if (phase == PhaseArrive || phase == PhaseDepart)
	{
		const uint32 now = CTime::getSecondsSince1970();
		visit.PairFrom = now + CaravanRideFrom;
		visit.PairUntil = now + CaravanRideUntil;
	}
}

//-----------------------------------------------------------------------------
// the living, reachable creature of that id (NULL otherwise)
static CCreature *rideCreature(const CEntityId &id)
{
	CCreature *c = CreatureManager.getCreature(id);
	if (c == NULL || !TheDataset.isAccessible(c->getEntityRowId()))
		return NULL;
	return c;
}

//-----------------------------------------------------------------------------
// seat a rider on a mount the way a player mounts (CCharacter::mount)
void CCaravanManager::seat(CRunning &visit, CCreature &rider, CCreature &mount)
{
	CRide ride;
	ride.Rider = rider.getId();
	ride.Mount = mount.getId();
	ride.MountWasMountable = mount.getContextualProperty().directAccessForStructMembers().mountable();

	rider.setEntityMounted(mount.getEntityRowId());
	mount.setRiderEntity(rider.getEntityRowId());

	rider.setMode(MBEHAV::MOUNT_NORMAL, true);

	// the GPMS carries the rider (master) with the mount (slave)
	NLNET::CMessage msgout("ACQUIRE_CONTROL");
	CEntityId mountId = ride.Mount;
	CEntityId riderId = ride.Rider;
	msgout.serial(mountId);
	msgout.serial(riderId);
	sint32 local = 0;
	msgout.serial(local);
	msgout.serial(local);
	msgout.serial(local);
	sendMessageViaMirror("GPMS", msgout);

	mount.setMode(MBEHAV::MOUNT_NORMAL, true);
	mount.getContextualProperty().directAccessForStructMembers().mountable(false);
	mount.getContextualProperty().setChanged();

	visit.Rides.push_back(ride);
	nlinfo("<CCaravanManager::seat> %s rides %s", riderId.toString().c_str(), mountId.toString().c_str());
}

//-----------------------------------------------------------------------------
// get a rider off (what is left of the pair is cleaned: one of the two may be gone or dead)
void CCaravanManager::unseat(const CRide &ride)
{
	CCreature *rider = rideCreature(ride.Rider);
	CCreature *mount = rideCreature(ride.Mount);

	// when one of the two is gone the GPMS has already ended the control (it does so when an entity leaves the mirror)
	if (rider && mount)
	{
		NLNET::CMessage msgout("LEAVE_CONTROL");
		CEntityId riderId = ride.Rider;
		msgout.serial(riderId);
		sendMessageViaMirror("GPMS", msgout);
	}
	if (rider)
	{
		rider->setEntityMounted(TDataSetRow());
		if (!rider->isDead())
			rider->setMode(MBEHAV::NORMAL, true);
	}
	if (mount)
	{
		mount->setRiderEntity(TDataSetRow());
		if (!mount->isDead())
			mount->setMode(MBEHAV::NORMAL, true);
		mount->setSpeedVariationModifier(0);
		mount->getContextualProperty().directAccessForStructMembers().mountable(ride.MountWasMountable);
		mount->getContextualProperty().setChanged();
	}
}

//-----------------------------------------------------------------------------
void CCaravanManager::unseatAll(CRunning &visit)
{
	for (uint i = 0; i < visit.Rides.size(); ++i)
		unseat(visit.Rides[i]);
	visit.Rides.clear();
}

//-----------------------------------------------------------------------------
// seat the riders of the phase (the creatures of the groups caravan_<camp>_<phase>_n) on the mounts (the chi* creatures (desert chid*, lakes chil*) of the group
// caravan_<camp>_<phase>): every rider on the nearest free mount, nearest pairs first
void CCaravanManager::pairRiders(CRunning &visit)
{
	const string base = "caravan_" + visit.Camp.Id + "_" + phaseName(visit.Phase);
	set<TAIAlias> mountGroups, riderGroups;
	// the riders are the group <base>_1; the saddled mounts walk in <base>_3 (or <base> itself in older layouts); <base>_2 is the packer chain
	for (uint n = 0; n <= 3; ++n)
	{
		if (n == 2)
			continue;
		vector<TAIAlias> aliases;
		CAIAliasTranslator::getInstance()->getGroupAliasesFromName(n == 0 ? base : base + NLMISC::toString("_%u", n), aliases);
		set<TAIAlias> &dest = (n == 1) ? riderGroups : mountGroups;
		dest.insert(aliases.begin(), aliases.end());
	}
	if (mountGroups.empty() || riderGroups.empty())
		return;

	set<CEntityId> busy;
	for (uint v = 0; v < _Visits.size(); ++v)
	{
		for (uint i = 0; i < _Visits[v].Rides.size(); ++i)
		{
			busy.insert(_Visits[v].Rides[i].Rider);
			busy.insert(_Visits[v].Rides[i].Mount);
		}
	}

	vector<CCreature *> riders, mounts;
	const TMapCreatures &creatures = CreatureManager.getCreature();
	for (TMapCreatures::const_iterator it = creatures.begin(); it != creatures.end(); ++it)
	{
		CCreature *c = it->second;
		if (c == NULL || c->isDead() || !TheDataset.isAccessible(c->getEntityRowId()) || busy.find(c->getId()) != busy.end())
			continue;
		const TAIAlias group = c->getAIGroupAlias();
		if (riderGroups.find(group) != riderGroups.end())
		{
			if (!TheDataset.isAccessible(c->getEntityMounted()))
				riders.push_back(c);
		}
		else if (mountGroups.find(group) != mountGroups.end())
		{
			// the saddled mounts have sheets chi* (the packers are chj*)
			if (c->getType().toString().compare(0, 3, "chi") == 0 && !TheDataset.isAccessible(c->getRiderEntity()))
				mounts.push_back(c);
		}
	}

	struct CCandidate
	{
		double	Dist2;
		uint	Rider, Mount;
		bool operator<(const CCandidate &o) const { return Dist2 < o.Dist2; }
	};
	vector<CCandidate> candidates;
	const double maxDist2 = CaravanRideRadius * 1000.0 * CaravanRideRadius * 1000.0;
	for (uint r = 0; r < riders.size(); ++r)
	{
		for (uint m = 0; m < mounts.size(); ++m)
		{
			const double dx = (double)riders[r]->getState().X() - (double)mounts[m]->getState().X();
			const double dy = (double)riders[r]->getState().Y() - (double)mounts[m]->getState().Y();
			CCandidate cand;
			cand.Dist2 = dx * dx + dy * dy;
			cand.Rider = r;
			cand.Mount = m;
			if (cand.Dist2 <= maxDist2)
				candidates.push_back(cand);
		}
	}
	sort(candidates.begin(), candidates.end());

	vector<bool> riderTaken(riders.size(), false), mountTaken(mounts.size(), false);
	for (uint i = 0; i < candidates.size(); ++i)
	{
		const CCandidate &cand = candidates[i];
		if (riderTaken[cand.Rider] || mountTaken[cand.Mount])
			continue;
		riderTaken[cand.Rider] = mountTaken[cand.Mount] = true;
		seat(visit, *riders[cand.Rider], *mounts[cand.Mount]);
	}
}

//-----------------------------------------------------------------------------
void CCaravanManager::countProcession(const CRunning &visit, uint32 &total, uint32 &arrived) const
{
	total = arrived = 0;
	if (visit.Phase != PhaseArrive && visit.Phase != PhaseDepart)
		return;
	const string base = "caravan_" + visit.Camp.Id + "_" + phaseName(visit.Phase);
	set<TAIAlias> groups;
	for (sint n = -1; n <= 9; ++n)
	{
		vector<TAIAlias> aliases;
		CAIAliasTranslator::getInstance()->getGroupAliasesFromName(n < 0 ? base : base + NLMISC::toString("_%d", n), aliases);
		groups.insert(aliases.begin(), aliases.end());
	}
	if (groups.empty())
		return;
	const double r = CaravanArriveRadius.get();
	const double r2 = r * r;
	const TMapCreatures &creatures = CreatureManager.getCreature();
	for (TMapCreatures::const_iterator it = creatures.begin(); it != creatures.end(); ++it)
	{
		CCreature *c = it->second;
		if (c == NULL || c->isDead() || !TheDataset.isAccessible(c->getEntityRowId()) || groups.find(c->getAIGroupAlias()) == groups.end())
			continue;
		++total;
		const double dx = c->getState().X() / 1000.0 - visit.Camp.X;
		const double dy = c->getState().Y() / 1000.0 - visit.Camp.Y;
		if (dx * dx + dy * dy <= r2)
			++arrived;
	}
}

//-----------------------------------------------------------------------------
// once a second: pair the riders of a procession that has just spawned, and release the pairs that have lost a member
void CCaravanManager::updateRides(CRunning &visit, uint32 now)
{
	if (visit.PairUntil != 0)
	{
		if (now > visit.PairUntil)
		{
			visit.PairFrom = visit.PairUntil = 0;
			nlinfo("<CCaravanManager::updateRides> camp %s: %u riders seated", visit.Camp.Id.c_str(), (uint)visit.Rides.size());
		}
		else if (now >= visit.PairFrom)
			pairRiders(visit);
	}

	for (uint i = 0; i < visit.Rides.size();)
	{
		CCreature *rider = rideCreature(visit.Rides[i].Rider);
		CCreature *mount = rideCreature(visit.Rides[i].Mount);
		if (rider && mount && !rider->isDead() && !mount->isDead())
		{
			++i;
			continue;
		}
		unseat(visit.Rides[i]);
		visit.Rides.erase(visit.Rides.begin() + i);
	}
}

//-----------------------------------------------------------------------------
// the groups go away and the riders get off; the caller removes the visit from the list
void CCaravanManager::endVisit(CRunning &visit)
{
	enterPhase(visit, PhaseNone);
}

//-----------------------------------------------------------------------------
CCaravanManager::CRunning *CCaravanManager::findRunning(const string &campId)
{
	for (uint i = 0; i < _Visits.size(); ++i)
		if (_Visits[i].Camp.Id == campId)
			return &_Visits[i];
	return NULL;
}

//-----------------------------------------------------------------------------
bool CCaravanManager::beginVisit(const CRunning &visit)
{
	// two visits never use the same camp at once
	if (findRunning(visit.Camp.Id) != NULL)
	{
		nlwarning("<CCaravanManager::beginVisit> camp %s already has a visit under way, not started", visit.Camp.Id.c_str());
		return false;
	}
	_Visits.push_back(visit);
	_Visits.back().Phase = PhaseNone;
	return true;
}

//-----------------------------------------------------------------------------
// the visits of the schedule whose window (travel in, camp, travel out) holds that time, each begun once
void CCaravanManager::beginScheduled(uint32 now)
{
	if (_Camps.empty())
		return;
	const uint64 travel = (uint64)CaravanTravelMinutes.get() * 60;
	const uint64 period = max((uint64)1, (uint64)CaravanStayMinutes.get() * 60);
	// a visit is in its window from (its start - travel) to (its planned end + travel)
	const uint64 first = (now > travel) ? (now - travel) / period : 0;
	const uint64 last = (now + travel) / period;

	// the numbers before the first window are done with
	_Taken.erase(_Taken.begin(), _Taken.lower_bound(first));

	for (uint64 n = first; n <= last; ++n)
	{
		const uint64 start = n * period, end = scheduledCampEnd(n, period, travel);
		if (!(now + travel >= start && now < end + travel))
			continue;
		if (_Taken.find(n) != _Taken.end())
			continue;
		_Taken.insert(n);

		CRunning v;
		v.Camp = _Camps[campOfVisit(n, (uint32)_Camps.size())];
		v.Index = (sint64)n;
		v.Arrival = (uint32)start;
		v.ArriveLatest = (uint32)(start + travel);
		v.CampEnd = v.PlannedEnd = (uint32)end;
		if (findRunning(v.Camp.Id) != NULL)
		{
			// a manual visit has the camp: the schedule goes on with the next ones
			nlwarning("<CCaravanManager::beginScheduled> visit %" NL_I64 "u: camp %s is in use by another visit, skipped", (uint64)n, v.Camp.Id.c_str());
			continue;
		}
		nlinfo("<CCaravanManager::beginScheduled> visit %" NL_I64 "u: camp %s", (uint64)n, v.Camp.Id.c_str());
		beginVisit(v);
	}
}

//-----------------------------------------------------------------------------
CCaravanManager::TStartResult CCaravanManager::start(const string &campId)
{
	loadCamps();
	for (uint i = 0; i < _Camps.size(); ++i)
	{
		if (_Camps[i].Id == campId)
		{
			if (findRunning(campId) != NULL)
				return StartCampRunning;
			const uint32 now = CTime::getSecondsSince1970();
			const uint32 travel = CaravanTravelMinutes.get() * 60;
			CRunning v;
			v.Camp = _Camps[i];
			v.Arrival = now + travel;
			v.ArriveLatest = v.Arrival + travel;
			v.CampEnd = v.PlannedEnd = v.Arrival + CaravanStayMinutes.get() * 60;
			beginVisit(v);
			_LastSecond = 0;	// look at the new visit this tick
			return StartOk;
		}
	}
	return StartUnknownCamp;
}

//-----------------------------------------------------------------------------
CCaravanManager::TStartResult CCaravanManager::campNow(const string &campId)
{
	loadCamps();
	for (uint i = 0; i < _Camps.size(); ++i)
	{
		if (_Camps[i].Id == campId)
		{
			if (findRunning(campId) != NULL)
				return StartCampRunning;
			const uint32 now = CTime::getSecondsSince1970();
			CRunning v;
			v.Camp = _Camps[i];
			v.Arrival = now;
			v.ArriveLatest = now;
			v.CampEnd = v.PlannedEnd = now + CaravanStayMinutes.get() * 60;
			beginVisit(v);
			_LastSecond = 0;
			return StartOk;
		}
	}
	return StartUnknownCamp;
}

//-----------------------------------------------------------------------------
uint CCaravanManager::stop(const string &campId)
{
	const uint32 now = CTime::getSecondsSince1970();
	uint count = 0;
	for (uint i = 0; i < _Visits.size(); ++i)
	{
		CRunning &v = _Visits[i];
		if ((!campId.empty() && v.Camp.Id != campId) || v.Stopped || v.Phase == PhaseDepart)
			continue;
		// the camp phase is over now: the caravan walks out (a scheduled visit is not begun again, its number is taken)
		v.Stopped = true;
		v.Arrival = min(v.Arrival, now);
		v.CampEnd = now;
		++count;
	}
	if (count > 0)
		_LastSecond = 0;
	return count;
}

//-----------------------------------------------------------------------------
// "2026-12-20 10:00:00" for a second since 1970 (UTC)
static string utcText(uint64 second)
{
	time_t t = (time_t)second;
	const tm *g = gmtime(&t);
	if (g == NULL)
		return "?";
	char buf[32];
	strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", g);
	return buf;
}

//-----------------------------------------------------------------------------
void CCaravanManager::status(CLog &log)
{
	loadCamps();
	const uint32 now = CTime::getSecondsSince1970();
	log.displayNL("Caravan: %s, travel %u min, stay %u min (a new visit every stay period, UTC)", CaravanEnabled.get() ? "enabled" : "disabled",
		(uint)CaravanTravelMinutes.get(), (uint)CaravanStayMinutes.get());
	for (uint i = 0; i < _Camps.size(); ++i)
		log.displayNL("  camp %s: fire at %.0f %.0f (%s)", _Camps[i].Id.c_str(), _Camps[i].X, _Camps[i].Y, CONTINENT::toString(_Camps[i].Continent).c_str());
	if (_Visits.empty())
		log.displayNL("  no visit now");
	for (uint i = 0; i < _Visits.size(); ++i)
	{
		const CRunning &v = _Visits[i];
		log.displayNL("  visit %s of %s, phase %s, camp phase from %d s ago to %d s from now%s", v.Index >= 0 ? toString("%" NL_I64 "d", (sint64)v.Index).c_str() : "(manual)",
			v.Camp.Id.c_str(), phaseName(v.Phase), (sint32)(now - v.Arrival), (sint32)(v.CampEnd - now), v.Stopped ? " (told to leave)" : "");
		uint32 total, arrived;
		countProcession(v, total, arrived);
		if (total > 0)
			log.displayNL("    procession: %u creatures, %u within %.0f m of the fire (camp up at %u%%)", total, arrived, CaravanArriveRadius.get(), (uint)CaravanArrivePercent.get());
		log.displayNL("    riders seated on mounts: %u", (uint)v.Rides.size());
		for (uint r = 0; r < v.Rides.size(); ++r)
		{
			CCreature *rider = rideCreature(v.Rides[r].Rider);
			CCreature *mount = rideCreature(v.Rides[r].Mount);
			if (rider && mount)
				log.displayNL("      rider at %.1f,%.1f  mount at %.1f,%.1f",
					rider->getState().X() / 1000.0, rider->getState().Y() / 1000.0, mount->getState().X() / 1000.0, mount->getState().Y() / 1000.0);
		}
	}

	uint32 sitting = 0, blessed = 0;
	string sitters;
	const CPlayerManager::TMapPlayers &players = PlayerManager.getPlayers();
	for (CPlayerManager::TMapPlayers::const_iterator it = players.begin(); it != players.end(); ++it)
	{
		CPlayer *pl = it->second.Player;
		CCharacter *c = pl ? pl->getActiveCharacter() : NULL;
		if (!c)
			continue;
		if (c->CaravanSitCount != 0)
		{
			++sitting;
			sitters += toString(" %s %us", c->getName().toUtf8().c_str(), (uint)c->CaravanSitCount);
		}
		if (c->hasCaravanBlessing())
			++blessed;
	}
	log.displayNL("  players sitting by a fire: %u, with the blessing: %u", sitting, blessed);
	if (!sitters.empty())
		log.displayNL("  sitting seconds:%s", sitters.c_str());

	// the next visits of the schedule
	if (!_Camps.empty())
	{
		const uint64 period = max((uint64)1, (uint64)CaravanStayMinutes.get() * 60);
		const uint64 travel = (uint64)CaravanTravelMinutes.get() * 60;
		for (uint64 n = now / period + 1, c = 0; c < 3; ++n, ++c)
			log.displayNL("  next scheduled: visit %" NL_I64 "u camp %s, walks in %s, camp up %s, leaves %s UTC", n, _Camps[campOfVisit(n, (uint32)_Camps.size())].Id.c_str(),
				utcText(n * period - travel).c_str(), utcText(n * period).c_str(), utcText(scheduledCampEnd(n, period, travel)).c_str());
	}
}

//-----------------------------------------------------------------------------
void CCaravanManager::scheduleReport(CLog &log, uint count)
{
	loadCamps();
	const uint32 now = CTime::getSecondsSince1970();
	const uint64 period = max((uint64)1, (uint64)CaravanStayMinutes.get() * 60);
	const uint64 travel = (uint64)CaravanTravelMinutes.get() * 60;
	const uint32 campCount = (uint32)_Camps.size();
	if (campCount == 0)
	{
		log.displayNL("no camps");
		return;
	}
	for (uint64 n = now / period + 1, c = 0; c < count; ++n, ++c)
	{
		const uint32 camp = campOfVisit(n, campCount);
		log.displayNL("visit %" NL_I64 "u: camp #%u %s, walks in %s, camp up %s, leaves %s UTC", n, camp, _Camps[camp].Id.c_str(),
			utcText(n * period - travel).c_str(), utcText(n * period).c_str(), utcText(scheduledCampEnd(n, period, travel)).c_str());
	}
	// the rule over many visits, for the present camp count and for the other counts too
	for (uint32 cnt = 3; cnt <= max((uint32)9, campCount); ++cnt)
	{
		uint64 bad;
		const bool ok = checkCampOrder(cnt, 20000, bad);
		log.displayNL("camp order check, %u camps, 20000 visits: %s", cnt, ok ? "ok" : toString("FAILED at visit %" NL_I64 "u", bad).c_str());
	}
	if (campCount < 3)
		log.displayNL("with fewer than 3 camps a camp cannot wait for two others");
}

//-----------------------------------------------------------------------------
// Classic+: what the map shows of the caravan: one marker. The visit in the camp phase that came up last (the fire); none: an arriving visit,
// then a leaving one. Camped: the fire. Travelling: the middle of the creatures of the procession group
// (caravan_<camp>_<phase>; the riders are in the groups _1 .. _9), 0 while none of them is there.
void CCaravanManager::computeMapMarker(uint8 &state, uint64 &pos, uint32 &endTick)
{
	state = 0;
	pos = 0;
	endTick = 0;

	const CRunning *shown = NULL;
	for (uint pass = 0; pass < 3 && shown == NULL; ++pass)
	{
		const TPhase wanted = (pass == 0) ? PhaseCamp : (pass == 1) ? PhaseArrive : PhaseDepart;
		for (uint i = 0; i < _Visits.size(); ++i)
		{
			const CRunning &v = _Visits[i];
			if (v.Phase != wanted)
				continue;
			// camp: the one that came up last; travelling: the one that is the closest to its end
			if (shown == NULL || (wanted == PhaseCamp ? v.Arrival > shown->Arrival : v.Arrival < shown->Arrival))
				shown = &v;
		}
	}
	if (shown == NULL)
		return;

	const uint32 travel = CaravanTravelMinutes.get() * 60;
	uint32 endSecond;
	if (shown->Phase == PhaseCamp)
	{
		state = 2;
		endSecond = shown->CampEnd;
		pos = (((uint64)(uint32)(sint32)(shown->Camp.X * 1000.f)) << 32) | (uint64)(uint32)(sint32)(shown->Camp.Y * 1000.f);
	}
	else
	{
		state = (shown->Phase == PhaseArrive) ? 1 : 3;
		endSecond = (shown->Phase == PhaseArrive) ? shown->Arrival : shown->CampEnd + travel;

		vector<TAIAlias> aliases;
		CAIAliasTranslator::getInstance()->getGroupAliasesFromName("caravan_" + shown->Camp.Id + "_" + phaseName(shown->Phase), aliases);
		const set<TAIAlias> groups(aliases.begin(), aliases.end());
		double sumX = 0.0, sumY = 0.0;
		uint count = 0;
		if (!groups.empty())
		{
			const TMapCreatures &creatures = CreatureManager.getCreature();
			for (TMapCreatures::const_iterator it = creatures.begin(); it != creatures.end(); ++it)
			{
				CCreature *c = it->second;
				if (c == NULL || c->isDead() || !TheDataset.isAccessible(c->getEntityRowId()) || groups.find(c->getAIGroupAlias()) == groups.end())
					continue;
				sumX += (double)c->getState().X();
				sumY += (double)c->getState().Y();
				++count;
			}
		}
		if (count > 0)
			pos = (((uint64)(uint32)(sint32)(sumX / count)) << 32) | (uint64)(uint32)(sint32)(sumY / count);
	}

	// the end tick is worked out once for an end second (it would jump by a tick or so from one second to the next)
	if (endSecond != _MarkEndSecond)
	{
		const uint32 now = CTime::getSecondsSince1970();
		const uint32 left = endSecond > now ? endSecond - now : 0;
		_MarkEndSecond = endSecond;
		_MarkEndTick = (uint32)(CTickEventHandler::getGameCycle() + left / CTickEventHandler::getGameTimeStep());
	}
	endTick = _MarkEndTick;
}

//-----------------------------------------------------------------------------
// what comes: a visit is announced while it walks in only. The camp that is up is not news, the client has it from CARAVAN:STATE, POS
void CCaravanManager::getNotices(vector<CEventNotice> &notices, uint32 now) const
{
	for (uint i = 0; i < _Visits.size(); ++i)
	{
		const CRunning &v = _Visits[i];
		if (v.Stopped || v.Phase != PhaseArrive)
			continue;
		CEventNotice n;
		n.Key = v.Index >= 0 ? NLMISC::toString("%" NL_I64 "d", v.Index) : v.Camp.Id;
		n.Start = v.Arrival;
		// a late caravan: its Arrival moves on every second and would look like now; say up to 40 s, in steps of 30 s
		if (v.Arrival < now + 5)
			n.Start = ((now + 10) / 30 + 1) * 30;
		n.End = v.CampEnd;
		n.X = (sint32)(v.Camp.X * 1000.f);
		n.Y = (sint32)(v.Camp.Y * 1000.f);
		notices.push_back(n);
	}
}

//-----------------------------------------------------------------------------
// once a second: the blessing of every online player counts down; in the camp phase the seated players near the fire count up
void CCaravanManager::updatePlayers()
{
	// Classic+: the caravan marker of the map, sent to every player in the game (the DB only sends what changed; a player who has
	// just entered gets the values at its first second, they differ from the empty ones)
	uint8 markState;
	uint64 markPos;
	uint32 markEnd;
	computeMapMarker(markState, markPos, markEnd);

	// the fires of the camps that are up: sitting near any of them counts
	vector<pair<sint32, sint32> > fires;
	for (uint i = 0; i < _Visits.size(); ++i)
		if (_Visits[i].Phase == PhaseCamp)
			fires.push_back(make_pair((sint32)(_Visits[i].Camp.X * 1000.f), (sint32)(_Visits[i].Camp.Y * 1000.f)));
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

		// Classic+: the caravan on the map
		c->caravanMapToDatabase(markState, markPos, markEnd);

		bool near = false;
		if (!fires.empty() && !c->isDead() && c->getMode() == MBEHAV::SIT)
		{
			for (uint f = 0; f < fires.size() && !near; ++f)
			{
				const float dx = (float)(c->getState().X() - fires[f].first);
				const float dy = (float)(c->getState().Y() - fires[f].second);
				near = (dx * dx + dy * dy <= radius2);
			}
		}
		if (!near)
		{
			// stopped sitting (stood up, walked or teleported away): the blessing runs again, send its real end (it was shown paused)
			if (c->CaravanSitCount != 0)
			{
				c->CaravanSitCount = 0;
				c->caravanBlessingToDatabase();
			}
			continue;
		}
		if (++c->CaravanSitCount == 1)
		{
			CCharacter::sendDynamicSystemMessage(c->getEntityRowId(), "CARAVAN_SIT_START");
		}
		// every full CaravanSitSeconds of sitting adds sitBlessingStepSeconds() to the blessing the player has, up to CaravanBlessingMaxMinutes
		const uint32 sitSeconds = max(CaravanSitSeconds.get(), (uint32)1);
		if (c->CaravanSitCount % sitSeconds == 0)
		{
			const uint32 cap = CaravanBlessingMaxMinutes.get() * 60;
			const uint32 seconds = min(cap, c->getCaravanBlessingSeconds() + sitBlessingStepSeconds());
			if (seconds > c->getCaravanBlessingSeconds())
			{
				if (!c->hasCaravanBlessing())
					startBlessingFx(*c, CTime::getSecondsSince1970());
				c->caravanGrantBlessing(seconds);
				SM_STATIC_PARAMS_1(params, STRING_MANAGER::integer);
				params[0].Int = (sint32)(seconds / 60);
				CCharacter::sendDynamicSystemMessage(c->getEntityRowId(), "CARAVAN_BLESSING_GIVEN", params);
			}
		}
	}
}

//-----------------------------------------------------------------------------
// Classic+: offerings to Atys, made to the Keeper of Offerings of a camp (bot chat program offering_keeper).
// The Keeper speaks in the in-scene bubble of the dynamic chat (BOTCHAT:DYNCHAT_OPEN, answered by BOTCHAT:DYNCHAT_SEND): its reason,
// then what Atys asks, with the answers "Make the offering" (0) and "Not now" (1).
//-----------------------------------------------------------------------------
extern CGenericXmlMsgHeaderManager	GenericMsgManager;

/// the answers of the bubble
static const uint8 OfferingAnswerMake = 0;
/// seconds a question stays valid
static const uint32 OfferingAskSeconds = 300;

/// the plural form of a number of minutes for the phrases (0 one, 1 few, 2 many: the rule of Russian, the other languages use the
/// minutes themselves)
static sint32 minutesForm(uint32 minutes)
{
	if (minutes % 10 == 1 && minutes % 100 != 11)
		return 0;
	if (minutes % 10 >= 2 && minutes % 10 <= 4 && (minutes % 100 < 12 || minutes % 100 > 14))
		return 1;
	return 2;
}

/// The offering Atys asks of this player now: the seconds of blessing it gives (one hour, less when only that fits under
/// CaravanBlessingMaxMinutes) and the dappers it asks for them (pro rata, rounded up). Tells the player why when there is none.
static bool offeringTerms(CCharacter &c, uint32 &seconds, uint32 &dappers)
{
	const uint32 cap = CaravanBlessingMaxMinutes.get() * 60;
	const uint32 have = c.getCaravanBlessingSeconds();
	if (have >= cap)
	{
		CCharacter::sendDynamicSystemMessage(c.getEntityRowId(), "CARAVAN_OFFERING_NOT_NEEDED");
		return false;
	}
	seconds = min((uint32)3600, cap - have);
	dappers = (uint32)min((uint64)0xFFFFFFFF, ((uint64)CaravanOfferingDappersPerHour.get() * seconds + 3599) / 3600);
	if (c.getMoney() < dappers)
	{
		SM_STATIC_PARAMS_1(params, STRING_MANAGER::integer);
		params[0].Int = (sint32)dappers;
		CCharacter::sendDynamicSystemMessage(c.getEntityRowId(), "CARAVAN_OFFERING_TOO_SMALL", params);
		return false;
	}
	return true;
}

//-----------------------------------------------------------------------------
void CCaravanManager::offeringOpen(CCharacter &c)
{
	CCreature *keeper = c.isDead() ? NULL : c.startBotChat(BOTCHATTYPE::OfferingFlag);
	if (keeper == NULL)
		return;
	uint32 seconds, dappers;
	if (!offeringTerms(c, seconds, dappers))
	{
		c.endBotChat();
		return;
	}

	// the people of the caravan: the nation of the camp whose fire is nearest to the Keeper (its id starts with the nation)
	loadCamps();
	uint nation = 4;
	float best = 0.f;
	bool first = true;
	for (uint i = 0; i < _Camps.size(); ++i)
	{
		const float dx = (float)(keeper->getState().X / 1000.0 - _Camps[i].X);
		const float dy = (float)(keeper->getState().Y / 1000.0 - _Camps[i].Y);
		const float d2 = dx * dx + dy * dy;
		if (!first && d2 >= best)
			continue;
		first = false;
		best = d2;
		nation = 4;
		static const char *nations[4] = { "fyros_", "tryker_", "zorai_", "matis_" };
		for (uint n = 0; n < 4; ++n)
			if (_Camps[i].Id.compare(0, strlen(nations[n]), nations[n]) == 0)
				nation = n;
	}

	// what the Keeper says (the reason of its people, then the question) and the two answers
	const uint32 minutes = (seconds + 59) / 60;
	SM_STATIC_PARAMS_3(params, STRING_MANAGER::integer, STRING_MANAGER::integer, STRING_MANAGER::integer);
	params[0].Int = (sint32)dappers;
	params[1].Int = (sint32)minutes;
	params[2].Int = minutesForm(minutes);
	const TDataSetRow userRow = c.getEntityRowId();
	vector<uint32> dynStrings(3);
	dynStrings[0] = STRING_MANAGER::sendStringToClient(userRow, nation < 4 ? NLMISC::toString("CARAVAN_OFFERING_SAY_%u", nation) : string("CARAVAN_OFFERING_SAY_X"), params);
	dynStrings[1] = STRING_MANAGER::sendStringToClient(userRow, "CARAVAN_OFFERING_ANSWER_MAKE", TVectorParamCheck());
	dynStrings[2] = STRING_MANAGER::sendStringToClient(userRow, "CARAVAN_OFFERING_ANSWER_NOT_NOW", TVectorParamCheck());

	CMirrorPropValue<TYPE_NAME_STRING_ID> nameId(TheDataset, keeper->getEntityRowId(), DSPropertyNAME_STRING_ID);
	uint32 name = nameId;
	TDataSetIndex index = keeper->getEntityRowId().getCompressedIndex();

	NLNET::CMessage msgout("IMPULSION_ID");
	CEntityId id = c.getId();
	msgout.serial(id);
	CBitMemStream bms;
	if (!GenericMsgManager.pushNameToStream("BOTCHAT:DYNCHAT_OPEN", bms))
	{
		nlwarning("<CCaravanManager::offeringOpen> Msg name BOTCHAT:DYNCHAT_OPEN not found");
		c.endBotChat();
		return;
	}
	bms.serial(index);
	bms.serial(name);
	bms.serialCont(dynStrings);
	msgout.serialBufferWithSize((uint8*)bms.buffer(), bms.length());
	NLNET::CUnifiedNetwork::getInstance()->send(NLNET::TServiceId(id.getDynamicId()), msgout);

	COffering &o = _Offerings[userRow];
	o.Bot = keeper->getEntityRowId();
	o.Seconds = seconds;
	o.Dappers = dappers;
	o.Until = CTime::getSecondsSince1970() + OfferingAskSeconds;
}

//-----------------------------------------------------------------------------
bool CCaravanManager::offeringAnswer(CCharacter &c, const TDataSetRow &botRow, uint8 choice)
{
	map<TDataSetRow, COffering>::iterator it = _Offerings.find(c.getEntityRowId());
	if (it == _Offerings.end() || it->second.Bot != botRow)
		return false;
	const COffering asked = it->second;
	_Offerings.erase(it);

	if (choice == OfferingAnswerMake && CTime::getSecondsSince1970() <= asked.Until)
	{
		offering(c, asked.Seconds, asked.Dappers);
		return true;
	}
	c.endBotChat();
	return true;
}

//-----------------------------------------------------------------------------
void CCaravanManager::offering(CCharacter &c, uint32 seconds, uint32 dappers)
{
	// near a Keeper of Offerings, and one that is still the target
	if (c.isDead() || c.startBotChat(BOTCHATTYPE::OfferingFlag) == NULL)
		return;
	uint32 nowSeconds, nowDappers;
	if (!offeringTerms(c, nowSeconds, nowDappers))
	{
		c.endBotChat();
		return;
	}
	// The blessing counts down while the player reads the question, so what fits under the cap only grows and the
	// terms answered stay good. Ask again only when they no longer fit (the player gained blessing meanwhile, by
	// sitting at a fire) or the price per hour changed.
	const uint64 pricePerHour = CaravanOfferingDappersPerHour.get();
	if (seconds > nowSeconds || seconds == 0 || dappers != (uint32)min((uint64)0xFFFFFFFF, (pricePerHour * seconds + 3599) / 3600) || c.getMoney() < dappers)
	{
		offeringOpen(c);
		return;
	}

	// everything is checked: the dappers go, the blessing comes (the aura only when the player had none, as when sitting)
	if (dappers != 0)
		c.spendMoney(dappers);
	if (!c.hasCaravanBlessing())
		startBlessingFx(c, CTime::getSecondsSince1970());
	const uint32 total = c.getCaravanBlessingSeconds() + seconds;
	c.caravanGrantBlessing(total);
	nlinfo("<CCaravanManager::offering> %s offers %u dappers for %u s of blessing", c.getId().toString().c_str(), dappers, seconds);
	const uint32 minutes = (total + 59) / 60;
	SM_STATIC_PARAMS_3(params, STRING_MANAGER::integer, STRING_MANAGER::integer, STRING_MANAGER::integer);
	params[0].Int = (sint32)dappers;
	params[1].Int = (sint32)minutes;
	params[2].Int = minutesForm(minutes);
	CCharacter::sendDynamicSystemMessage(c.getEntityRowId(), "CARAVAN_OFFERING_ACCEPTED", params);
	c.endBotChat();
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

	// the visits of the schedule (not before the AI service had time to start: visits under way are resumed from the clock)
	if (CaravanEnabled.get() && now >= _StartSecond + CaravanStartupDelay)
		beginScheduled(now);

	const uint32 travel = CaravanTravelMinutes.get() * 60;
	for (uint i = 0; i < _Visits.size();)
	{
		CRunning &v = _Visits[i];

		// hand-over: the camp is up until the next caravan has its camp up, or at the latest PlannedEnd + travel (its ArriveLatest)
		if (v.Index >= 0 && !v.Stopped && v.Phase == PhaseCamp && now >= v.CampEnd && now < v.PlannedEnd + travel)
		{
			for (uint j = 0; j < _Visits.size(); ++j)
			{
				const CRunning &next = _Visits[j];
				if (next.Index == v.Index + 1 && (next.Phase == PhaseArrive || next.Phase == PhaseNone))
				{
					v.CampEnd = now + 1;
					break;
				}
			}
		}

		// walking in: the camp is up as soon as CaravanArrivePercent of the procession is near the fire; until then (and at the latest
		// ArriveLatest) the arrival waits
		if (v.Phase == PhaseArrive && !v.Stopped)
		{
			uint32 total, arrived;
			countProcession(v, total, arrived);
			if (total > 0 && arrived * 100 >= total * CaravanArrivePercent.get())
			{
				if (v.Arrival > now)
					nlinfo("<CCaravanManager::tickUpdate> camp %s: %u of %u arrived, camp up %u s early", v.Camp.Id.c_str(), arrived, total, v.Arrival - now);
				v.Arrival = min(v.Arrival, now);
			}
			else if (now >= v.Arrival && now < v.ArriveLatest)
				v.Arrival = now + 1;
			// a manual visit stays its time from the actual arrival
			if (v.Index < 0)
				v.CampEnd = v.Arrival + CaravanStayMinutes.get() * 60;
		}

		uint32 phaseStart;
		const TPhase phase = phaseOf(v, now, phaseStart);
		if (phase == PhaseNone)
		{
			endVisit(v);
			_Visits.erase(_Visits.begin() + i);
			continue;
		}
		enterPhase(v, phase);
		updateRides(v, now);
		++i;
	}

	// questions nobody answered
	for (std::map<TDataSetRow, COffering>::iterator it = _Offerings.begin(); it != _Offerings.end(); )
	{
		if (now > it->second.Until)
			_Offerings.erase(it++);
		else
			++it;
	}

	updatePlayers();
	updateBlessingFx(now);
}

//-----------------------------------------------------------------------------
void CCaravanManager::startBlessingFx(CCharacter &c, uint32 now)
{
	const uint32 duration = CaravanBlessingFxSeconds.get();
	if (duration == 0)
		return;
	CMirrorPropValue<TYPE_VISUAL_FX> visualFx(TheDataset, c.getEntityRowId(), DSPropertyVISUAL_FX);
	CVisualFX fx;
	fx.unpack(visualFx.getValue());
	// never over an aura the player has from a power
	if (fx.Aura != MAGICFX::NoAura)
		return;
	fx.Aura = (MAGICFX::TAuraFX)CaravanBlessingFxAura.get();
	sint64 prop;
	fx.pack(prop);
	visualFx = (sint16)prop;
	_BlessingFxEnd[c.getEntityRowId()] = now + duration;
}

//-----------------------------------------------------------------------------
void CCaravanManager::updateBlessingFx(uint32 now)
{
	for (std::map<TDataSetRow, uint32>::iterator it = _BlessingFxEnd.begin(); it != _BlessingFxEnd.end(); )
	{
		if (now < it->second)
		{
			++it;
			continue;
		}
		if (TheDataset.isAccessible(it->first) && PlayerManager.getChar(it->first) != NULL)
		{
			CMirrorPropValue<TYPE_VISUAL_FX> visualFx(TheDataset, it->first, DSPropertyVISUAL_FX);
			CVisualFX fx;
			fx.unpack(visualFx.getValue());
			// only the blessing aura is taken away (an aura power used since then stays)
			if (fx.Aura == (MAGICFX::TAuraFX)CaravanBlessingFxAura.get())
			{
				fx.Aura = MAGICFX::NoAura;
				sint64 prop;
				fx.pack(prop);
				visualFx = (sint16)prop;
			}
		}
		_BlessingFxEnd.erase(it++);
	}
}


//-----------------------------------------------------------------------------
// Admin commands
//-----------------------------------------------------------------------------
NLMISC_COMMAND(caravanStart, "Classic+: run an extra caravan visit of a camp now (the caravan walks in, then the camp is up); the scheduled visits go on", "<camp id, e.g. fyros_1>")
{
	if (args.size() != 1)
		return false;
	switch (CCaravanManager::getInstance().start(args[0]))
	{
	case CCaravanManager::StartUnknownCamp:
		log.displayNL("unknown camp '%s' (see caravanStatus)", args[0].c_str());
		break;
	case CCaravanManager::StartCampRunning:
		log.displayNL("camp '%s' already has a visit under way", args[0].c_str());
		break;
	default:
		log.displayNL("caravan visit of %s started", args[0].c_str());
	}
	return true;
}

NLMISC_COMMAND(caravanCamp, "Classic+: run an extra caravan visit of a camp now, the camp is up at once; the scheduled visits go on", "<camp id, e.g. fyros_1>")
{
	if (args.size() != 1)
		return false;
	switch (CCaravanManager::getInstance().campNow(args[0]))
	{
	case CCaravanManager::StartUnknownCamp:
		log.displayNL("unknown camp '%s' (see caravanStatus)", args[0].c_str());
		break;
	case CCaravanManager::StartCampRunning:
		log.displayNL("camp '%s' already has a visit under way", args[0].c_str());
		break;
	default:
		log.displayNL("caravan camp %s is up", args[0].c_str());
	}
	return true;
}

NLMISC_COMMAND(caravanStop, "Classic+: the caravan of a camp leaves; without a camp id every visit under way (scheduled ones too, they are not begun again) leaves", "[camp id]")
{
	if (args.size() > 1)
		return false;
	const uint count = CCaravanManager::getInstance().stop(args.empty() ? string() : args[0]);
	log.displayNL("%u caravan visit(s) told to leave", count);
	return true;
}

NLMISC_COMMAND(caravanStatus, "Classic+: the camps, the visits under way and the next scheduled visits", "")
{
	if (args.size() != 0)
		return false;
	CCaravanManager::getInstance().status(log);
	return true;
}

NLMISC_COMMAND(caravanSchedule, "Classic+: the next visits of the schedule (camp, UTC times) and a check of the camp order rule (no camp within 3 consecutive visits)", "[number of visits, default 12]")
{
	if (args.size() > 1)
		return false;
	uint count = 12;
	if (args.size() == 1)
		fromString(args[0], count);
	CCaravanManager::getInstance().scheduleReport(log, min(count, (uint)500));
	return true;
}
