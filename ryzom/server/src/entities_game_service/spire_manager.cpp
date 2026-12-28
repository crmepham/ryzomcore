// Classic+: the faction spires. See spire_manager.h.

#include "stdpch.h"

#include "nel/misc/command.h"
#include "nel/misc/time_nl.h"
#include "nel/misc/variable.h"
#include "game_share/backup_service_interface.h"
#include "game_share/fame.h"
#include "game_share/pvp_clan.h"
#include "server_share/r2_variables.h"

#include "egs_globals.h"
#include "egs_variables.h"
#include "spire_manager.h"
#include "spire_bonus.h"
#include "spire_handin.h"
#include "spire_window.h"
#include "spire_notice.h"
#include "event_notice_manager.h"
#include "nel/misc/sheet_id.h"
#include "nel/net/message.h"
#include "game_share/generic_xml_msg_mngr.h"
#include "game_share/tick_event_handler.h"
#include "player_manager/character.h"
#include "player_manager/player_manager.h"
#include "player_manager/hall_of_fame.h"

using namespace std;
using namespace NLMISC;
using namespace NLNET;

// Classic+: the settings of the spires, changeable while the shard runs
CVariable<bool> SpireActive("egs", "SpireActive", "Classic+: 1: the spires accept batches and drain; 0: nothing is accepted and nothing drains", true, 0, true);
CVariable<sint32> SpireGoalCapital("egs", "SpireGoalCapital", "Classic+: batches (of both sides together) that a spire of a capital needs to come online", 150, 0, true);
CVariable<sint32> SpireGoalLinked("egs", "SpireGoalLinked", "Classic+: batches (of both sides together) that a linked spire needs to come online", 200, 0, true);
CVariable<sint32> SpireOpenPhase("egs", "SpireOpenPhase", "Classic+: the spires of this phase (1 to 3) and the ones before it can be built", 1, 0, true);
CVariable<sint32> SpireDrainPercent("egs", "SpireDrainPercent", "Classic+: percent that each total of an online spire loses every UTC day", 1, 0, true);
// (for the hand-in and the bonus: not used yet)
extern CVariable<sint32> SpireBonus;
CVariable<sint32> SpirePointsPerBatch("egs", "SpirePointsPerBatch", "Classic+: faction points that a batch handed in gives", 5, 0, true);
CVariable<sint32> SpirePointsPerDay("egs", "SpirePointsPerDay", "Classic+: faction points that an account (all its characters together) can earn from hand-ins each day", 50, 0, true);
CVariable<sint32> SpireFameBatches("egs", "SpireFameBatches", "Classic+: more batches a day from 50 fame with the side that takes them, and twice as many at 100 (0: none)", 1, 0, true);
CVariable<sint32> SpireTakeoverLead("egs", "SpireTakeoverLead", "Classic+: batches that the other side must be ahead of the owner of a spire to start a takeover (at least 1)", 50, 0, true);
CVariable<sint32> SpireTakeoverStop("egs", "SpireTakeoverStop", "Classic+: a running takeover stops when the lead falls below this many batches (1: at a draw; never more than SpireTakeoverLead)", 25, 0, true);
CVariable<sint32> SpireTakeoverHours("egs", "SpireTakeoverHours", "Classic+: hours from the start of a takeover to the change of owner (0: at once)", 72, 0, true);
CVariable<sint32> SpireCalmHours("egs", "SpireCalmHours", "Classic+: hours after a spire changed owner (or came online) in which no takeover can start", 72, 0, true);
CVariable<sint32> SpireLinkPercent("egs", "SpireLinkPercent", "Classic+: at a spire that stands, percent that a batch counts more for each linked spire that the side holds (0 to 100; 0: off)", 10, 0, true);
CVariable<sint32> SpireLinkMaxPercent("egs", "SpireLinkMaxPercent", "Classic+: the most (percent) that the linked spires add to a batch (0 to 100; 0: off)", 30, 0, true);
CVariable<sint32> SpireBonus("egs", "SpireBonus", "Classic+: percent of the bonus that the owner of a spire gives to its members", 2, 0, true);

extern CVariable<sint32> SpireMinQuality;
extern CVariable<sint32> SpireBatchSize;
extern CGenericXmlMsgHeaderManager	GenericMsgManager;

// the file, relative to the save directory of the backup service
static const char *SpireFileName = "spires.txt";
static const char *SpireHistoryFileName = "spire_history.txt";
static const TTime WriteIntervalMs = 30000;

//-----------------------------------------------------------------------------
CSpireManager::CSpireManager() : _LoadRequested(false), _Loaded(false), _HistoryLoaded(false), _LastWrite(0), _HistoryLastWrite(0),
	// a version never repeats one of an earlier run: it starts from the clock, and is raised at most once a second
	_Sync((uint32)(CTime::getSecondsSince1970() * 2)),
	_EvalSecond(0), _EvalRevision(0), _EvalKey(0), _SentFull(0), _SentUpdate(0), _SentSelf(0), _BytesFull(0), _BytesUpdate(0), _BytesSelf(0)
{
}

//-----------------------------------------------------------------------------
SPIRE_SYNC::SGlobals CSpireManager::globals(unsigned now) const
{
	SPIRE_SYNC::SGlobals g;
	g.Active = SpireActive.get();
	g.Settings = settings();
	g.Bonus = CSpireBonus::sanePercent(SpireBonus.get());	// what the members really get
	g.BatchSize = max(SpireBatchSize.get(), (sint32)1);
	g.MinQuality = max(SpireMinQuality.get(), (sint32)0);
	g.Day = SPIRE_HANDIN::dayOf(now);
	return g;
}

//-----------------------------------------------------------------------------
void CSpireManager::refreshSync(unsigned now, TTime nowMs)
{
	_Sync.refresh(_Store, globals(now), now, nowMs);
}

//-----------------------------------------------------------------------------
unsigned CSpireManager::batchesLeft(const CCharacter &c, unsigned side, unsigned day) const
{
	const PVP_CLAN::TPVPClan clan = side == SpireSideKaravan ? PVP_CLAN::Karavan : PVP_CLAN::Kami;
	sint32 fame = CFameInterface::getInstance().getFameIndexed(c.getId(), PVP_CLAN::getFactionIndex(clan));
	fame = fame == NO_FAME ? 0 : fame / 6000;	// as shown, -100 to 100
	return SPIRE_HANDIN::batchesAllowed(_Store.handInPoints(PlayerManager.getPlayerId(c.getId()), day), SpirePointsPerBatch.get(), SpirePointsPerDay.get(),
		SPIRE_HANDIN::fameBatches(fame, SpireFameBatches.get()));
}

//-----------------------------------------------------------------------------
// the personal fields of a watched character: false when it is not in the game (any more)
bool CSpireManager::personalOf(uint64 key, uint8 &side, uint16 &batches) const
{
	CCharacter *c = PlayerManager.getChar(CEntityId(key));
	if (c == NULL || !c->getEnterFlag())
		return false;
	side = (uint8)spireSideOf(*c);
	if (!SpireActive.get())
	{
		batches = 0;
		return true;
	}
	// as the collector counts the batches that the daily limit still allows
	// (a neutral player may serve either side: the higher of both)
	const unsigned today = SPIRE_HANDIN::dayOf((unsigned)CTime::getSecondsSince1970());
	const unsigned left = side != SpireSideNone ? batchesLeft(*c, side, today)
		: std::max(batchesLeft(*c, SpireSideKami, today), batchesLeft(*c, SpireSideKaravan, today));
	batches = (uint16)SPIRE_WINDOW::clampInt(left, 0, 0xffff);
	return true;
}

//-----------------------------------------------------------------------------
// the message with its name in front, as a client reads it
template<class T>
static bool serialMessage(const char *name, T &msg, CBitMemStream &bms)
{
	if (!GenericMsgManager.pushNameToStream(name, bms))
	{
		nlwarning("<CSpireManager> Msg name %s not found", name);
		return false;
	}
	bms.serial(msg);
	return true;
}

static void sendStream(const CEntityId &id, const CBitMemStream &bms)
{
	CMessage msgout("IMPULSION_ID");
	CEntityId eid = id;
	msgout.serial(eid);
	msgout.serialBufferWithSize((uint8 *)bms.buffer(), bms.length());
	sendMessageViaMirror(NLNET::TServiceId(eid.getDynamicId()), msgout);
}

//-----------------------------------------------------------------------------
// sends a full list or a self; the shared update is sent by flushWatchers
void CSpireManager::sendAction(const SPIRE_SYNC::SAction &a, unsigned now)
{
	CBitMemStream bms;
	bool ok = false;
	if (a.Kind == SPIRE_SYNC::KindFull)
	{
		CSpireListMsg msg;
		_Sync.fillList(msg, a.Side, a.Batches, now);
		msg.SentTick = CTickEventHandler::getGameCycle();
		ok = serialMessage("SPIRES:LIST", msg, bms);
		++_SentFull;
		_BytesFull += bms.length();
	}
	else if (a.Kind == SPIRE_SYNC::KindSelf)
	{
		CSpireSelfMsg msg;
		msg.Side = a.Side;
		msg.BatchesLeft = a.Batches;
		ok = serialMessage("SPIRES:SELF", msg, bms);
		++_SentSelf;
		_BytesSelf += bms.length();
	}
	if (ok)
		sendStream(CEntityId(a.Key), bms);
}

//-----------------------------------------------------------------------------
void CSpireManager::request(CCharacter &c, uint32 heldVersion)
{
	if (IsRingShard || !_Loaded)
		return;
	const unsigned now = (unsigned)CTime::getSecondsSince1970();
	const TTime nowMs = CTime::getLocalTime();
	refreshSync(now, nowMs);
	uint8 side = 0;
	uint16 batches = 0;
	const uint64 key = c.getId().getRawId();
	if (!personalOf(key, side, batches))
		return;
	SPIRE_SYNC::SAction a;
	if (_Watchers.request(key, heldVersion, _Sync.version(), now, nowMs, side, batches, a))
		sendAction(a, now);
}

//-----------------------------------------------------------------------------
void CSpireManager::close(CCharacter &c)
{
	_Watchers.close(c.getId().getRawId(), (unsigned)CTime::getSecondsSince1970());
}

void CSpireManager::forget(const CEntityId &id)
{
	_Watchers.remove(id.getRawId());
}

//-----------------------------------------------------------------------------
void CSpireManager::updateWorld(const SPIRE_SYNC::SGlobals &g)
{
	CSpireWorldMsg world;
	if (g.Active)
		for (int i = 0; i < (int)NbSpireDefs; ++i)
			world.What[i] = (uint8)spireWorldOf(_Store.stage(i, g.Settings), _Store.owner(i));
	if (world == _World)
		return;
	_World = world;
	CBitMemStream bms;
	if (!serialMessage("SPIRES:WORLD", world, bms))
		return;
	const CPlayerManager::TMapPlayers &players = PlayerManager.getPlayers();
	for (CPlayerManager::TMapPlayers::const_iterator it = players.begin(); it != players.end(); ++it)
	{
		CCharacter *c = it->second.Player ? it->second.Player->getActiveCharacter() : NULL;
		if (c && c->getEnterFlag())
			sendStream(c->getId(), bms);
	}
}

//-----------------------------------------------------------------------------
void CSpireManager::sendWorld(CCharacter &c) const
{
	CSpireWorldMsg world = _World;
	CBitMemStream bms;
	if (!IsRingShard && serialMessage("SPIRES:WORLD", world, bms))
		sendStream(c.getId(), bms);
}

//-----------------------------------------------------------------------------
// Once a second at most, and only with a window being watched: the changes since the last flush go to the watchers
void CSpireManager::flushWatchers(unsigned now, TTime nowMs)
{
	if (_Watchers.empty())
		return;
	vector<SPIRE_SYNC::SAction> actions;
	_Watchers.flush(nowMs, now,
		[this](uint64 key, uint8 &side, uint16 &batches) { return personalOf(key, side, batches); },
		[this, now, nowMs]() -> SPIRE_SYNC::SPublished { refreshSync(now, nowMs); _LastPublished = _Sync.take(); return _LastPublished; },
		actions);
	if (actions.empty())
		return;
	// the update is the same for everybody: serialized once
	CBitMemStream updateStream;
	bool haveUpdate = false;
	for (size_t i = 0; i < actions.size(); ++i)
	{
		const SPIRE_SYNC::SAction &a = actions[i];
		if (a.Kind != SPIRE_SYNC::KindUpdate)
		{
			sendAction(a, now);
			continue;
		}
		if (!haveUpdate)
		{
			haveUpdate = true;
			CSpireUpdateMsg msg;
			_Sync.fillUpdate(msg, _LastPublished, now);
			msg.SentTick = CTickEventHandler::getGameCycle();
			if (!serialMessage("SPIRES:UPDATE", msg, updateStream))
			{
				haveUpdate = false;
				break;
			}
		}
		sendStream(CEntityId(a.Key), updateStream);
		++_SentUpdate;
		_BytesUpdate += updateStream.length();
	}
}

//-----------------------------------------------------------------------------
void CSpireManager::showWatchers(CLog &log) const
{
	log.displayNL("Spires: %u windows watched, version %u, requests %u (%u answered later), sent: list %u (%u bytes), update %u (%u bytes), self %u (%u bytes)",
		(unsigned)_Watchers.watching(), _Sync.version(), (unsigned)_Watchers.Requests, (unsigned)_Watchers.Limited,
		(unsigned)_SentFull, (unsigned)_BytesFull, (unsigned)_SentUpdate, (unsigned)_BytesUpdate, (unsigned)_SentSelf, (unsigned)_BytesSelf);
}

//-----------------------------------------------------------------------------
CSpireManager &CSpireManager::getInstance()
{
	static CSpireManager instance;
	return instance;
}

//-----------------------------------------------------------------------------
SSpireSettings CSpireManager::settings()
{
	SSpireSettings s;
	s.GoalCapital = SpireGoalCapital.get();
	s.GoalLinked = SpireGoalLinked.get();
	s.OpenPhase = SpireOpenPhase.get();
	s.DrainPercent = SpireDrainPercent.get();
	s.TakeoverLead = SpireTakeoverLead.get();
	s.TakeoverStop = SpireTakeoverStop.get();
	s.TakeoverHours = SpireTakeoverHours.get();
	s.CalmHours = SpireCalmHours.get();
	s.LinkPercent = SpireLinkPercent.get();
	s.LinkMaxPercent = SpireLinkMaxPercent.get();
	return CSpireStore::sane(s);
}

//-----------------------------------------------------------------------------
void CSpireManager::getNotices(vector<CEventNotice> &notices, uint32 now) const
{
	const SSpireSettings s = settings();
	if (!_Loaded || !SpireActive.get() || IsRingShard)
		return;
	SPIRE_NOTICE::collect(_Store, now, s, EventNoticeLeadMinutes.get() * 60, CEventNoticeManager::TypeSpireRaised, CEventNoticeManager::TypeSpireTakeover, notices);
}

//-----------------------------------------------------------------------------
/// Sends a phrase to every character in the game, or to the members of a side only
static void sendNews(const string &phrase, const TVectorParamCheck &params, unsigned audience)
{
	const CPlayerManager::TMapPlayers &players = PlayerManager.getPlayers();
	for (CPlayerManager::TMapPlayers::const_iterator it = players.begin(); it != players.end(); ++it)
	{
		CCharacter *c = it->second.Player ? it->second.Player->getActiveCharacter() : NULL;
		if (c != NULL && c->getEnterFlag() && (audience == SpireSideNone || spireSideOf(*c) == audience))
			CCharacter::sendDynamicSystemMessage(c->getEntityRowId(), phrase, params);
	}
}

//-----------------------------------------------------------------------------
void CSpireManager::announce(int spire, const char *what, unsigned side, unsigned audience, unsigned hours) const
{
	// "spire_libertylake" stands in the region "region_libertylake" (as in the Spires window)
	string region = CSpireStore::def(spire).Name;
	if (region.compare(0, 6, "spire_") == 0)
		region.erase(0, 6);
	TVectorParamCheck params(hours != 0 ? 2 : 1);
	params[0].Type = STRING_MANAGER::place;
	params[0].Identifier = "region_" + region;
	if (hours != 0)
	{
		params[1].Type = STRING_MANAGER::integer;
		params[1].Int = (sint32)hours;
	}
	sendNews(string("SPIRE_NEWS_") + what + (side == SpireSideKami ? "_KAMI" : "_KARAVAN"), params, audience);
}

//-----------------------------------------------------------------------------
void CSpireManager::announceOpen() const
{
	sendNews("SPIRE_NEWS_OPEN", TVectorParamCheck(), SpireSideNone);
}

//-----------------------------------------------------------------------------
void CSpireManager::logOnline(int spire)
{
	const SSpireState &s = _Store.state(spire);
	nlinfo("<CSpireManager> %s is online: kami %u karavan %u, owned by %s", CSpireStore::def(spire).Name, s.Kami, s.Karavan, CSpireStore::sideName(s.Owner));
	// every transition goes through here or logEvent once (logEvent leaves the one that came online to this)
	_History.addEvent(spire, SpireHistOnline, s.Owner, (unsigned)CTime::getSecondsSince1970());
	broadcastRaised(spire, s.Owner);
}

//-----------------------------------------------------------------------------
void CSpireManager::broadcastRaised(int spire, unsigned side) const
{
	if (!CSpireStore::valid(spire) || (side != SpireSideKami && side != SpireSideKaravan))
		return;
	// "spire_libertylake" stands in the region "region_libertylake" (as in the Spires window)
	string region = CSpireStore::def(spire).Name;
	if (region.compare(0, 6, "spire_") == 0)
		region.erase(0, 6);
	const string phrase = side == SpireSideKami ? "SPIRE_NEWS_RAISED_KAMI" : "SPIRE_NEWS_RAISED_KARAVAN";

	CSpireRaisedMsg msg;
	msg.Spire = (uint8)spire;
	msg.Side = (uint8)side;
	msg.Percent = (uint8)CSpireBonus::sanePercent(SpireBonus.get());

	const CPlayerManager::TMapPlayers &players = PlayerManager.getPlayers();
	for (CPlayerManager::TMapPlayers::const_iterator it = players.begin(); it != players.end(); ++it)
	{
		CCharacter *c = it->second.Player ? it->second.Player->getActiveCharacter() : NULL;
		if (c == NULL || !c->getEnterFlag())
			continue;
		// the banner
		CBitMemStream bms;
		if (serialMessage("SPIRES:RAISED", msg, bms))
			sendStream(c->getId(), bms);
		// the line in the Universe chat, as the one for a skill milestone (the phrases are rebuilt for each receiver)
		TVectorParamCheck params(1);
		params[0].Type = STRING_MANAGER::place;
		params[0].Identifier = "region_" + region;
		CCharacter::sendDynamicMessageToChatGroup(c->getEntityRowId(), phrase, CChatGroup::universe, params);
	}
}

//-----------------------------------------------------------------------------
TSpireResult CSpireManager::addBatches(int spire, unsigned side, unsigned batches, string &why)
{
	if (IsRingShard)
	{
		why = "ring shard";
		return SpireRefused;
	}
	if (!_Loaded)
	{
		why = "the spires file has not been read yet";
		return SpireRefused;
	}
	if (!_HistoryLoaded)
	{
		why = "the spire history file has not been read yet";
		return SpireRefused;
	}
	if (!SpireActive.get())
	{
		why = "the spires are not active (SpireActive is 0)";
		return SpireRefused;
	}
	const TSpireResult r = _Store.add(spire, side, batches, (unsigned)CTime::getSecondsSince1970(), settings(), &why);
	if (r == SpireRefused)
		return r;
	const SSpireState &s = _Store.state(spire);
	nlinfo("<CSpireManager> %u batches for %s at %s: kami %u karavan %u", batches, CSpireStore::sideName(side), CSpireStore::def(spire).Name, s.Kami, s.Karavan);
	if (r == SpireCameOnline)
		logOnline(spire);
	else if (r != SpireAdded)
		logEvent(spire, r);
	return r;
}

//-----------------------------------------------------------------------------
void CSpireManager::logEvent(int spire, TSpireResult what)
{
	const SSpireState &s = _Store.state(spire);
	const char *name = CSpireStore::def(spire).Name;
	const unsigned now = (unsigned)CTime::getSecondsSince1970();
	if (what == SpireCameOnline)
		logOnline(spire);
	else if (what == SpireTakeoverStarted)
	{
		_History.addEvent(spire, SpireHistTakeoverStarted, CSpireStore::otherSide(s.Owner), now);
		// the side that holds it only; everybody sees the notice under the compass in the last hours (EventNoticeLeadMinutes)
		announce(spire, "TAKEOVER", CSpireStore::otherSide(s.Owner), s.Owner, max(1u, (_Store.takeoverLeft(spire, now, settings()) + 1800) / 3600));
		nlinfo("<CSpireManager> takeover started at %s: %s lead by %d, they take it in %u seconds", name, CSpireStore::sideName(CSpireStore::otherSide(s.Owner)), (int)_Store.lead(spire), _Store.takeoverLeft(spire, now, settings()));
	}
	else if (what == SpireTakeoverStopped)
	{
		_History.addEvent(spire, SpireHistTakeoverStopped, s.Owner, now);
		announce(spire, "KEPT", s.Owner, SpireSideNone);
		nlinfo("<CSpireManager> takeover stopped at %s: %s keeps it (kami %u karavan %u)", name, CSpireStore::sideName(s.Owner), s.Kami, s.Karavan);
	}
	else if (what == SpireOwnerChanged)
	{
		_History.addEvent(spire, SpireHistOwnerChanged, s.Owner, now);
		announce(spire, "TAKEN", s.Owner, SpireSideNone);
		nlinfo("<CSpireManager> %s now belongs to %s (takeover done)", name, CSpireStore::sideName(s.Owner));
	}
}

//-----------------------------------------------------------------------------
void CSpireManager::recordContribution(CCharacter &c, int spire, unsigned side, unsigned batches)
{
	string eid, name;
	uint32 race, cult;
	if (!_HistoryLoaded || !CHallOfFame::identityOf(c, eid, name, race, cult))
		return;
	_History.addBatches(eid, name, race, cult, spire, side, batches, CHallOfFameStore::monthOf((unsigned)CTime::getSecondsSince1970()));
}

//-----------------------------------------------------------------------------
void CSpireManager::refreshPoints(CCharacter &c)
{
	string eid, name;
	uint32 race, cult;
	if (!_HistoryLoaded || !CHallOfFame::identityOf(c, eid, name, race, cult))
		return;
	_History.setPoints(eid, name, race, cult, c.getFactionPointEarned(PVP_CLAN::Kami), c.getFactionPointEarned(PVP_CLAN::Karavan));
}

//-----------------------------------------------------------------------------
// the file, as the backup service gives it (an empty file name when it does not exist)
class CSpireFileCallback : public IBackupFileReceiveCallback
{
public:
	void callback(const CFileDescription &fileDescription, NLMISC::IStream &dataStream) NL_OVERRIDE
	{
		string text;
		if (!fileDescription.FileName.empty())
		{
			try
			{
				NLMISC::CMemStream &memStream = dynamic_cast<NLMISC::CMemStream &>(dataStream);
				text.assign((const char *)memStream.buffer(), memStream.length());
			}
			catch (...)
			{
				nlwarning("<CSpireManager> Cannot read '%s', starting empty", fileDescription.FileName.c_str());
			}
		}
		CSpireManager::getInstance().onFileLoaded(text);
	}
};

void CSpireManager::onFileLoaded(const string &text)
{
	const unsigned n = _Store.load(text);
	_Loaded = true;
	nlinfo("<CSpireManager> %u spires loaded from '%s' (%u online)", n, SpireFileName, (unsigned)_Store.online().size());
}

// the history file, the same way
class CSpireHistoryFileCallback : public IBackupFileReceiveCallback
{
public:
	void callback(const CFileDescription &fileDescription, NLMISC::IStream &dataStream) NL_OVERRIDE
	{
		string text;
		if (!fileDescription.FileName.empty())
		{
			try
			{
				NLMISC::CMemStream &memStream = dynamic_cast<NLMISC::CMemStream &>(dataStream);
				text.assign((const char *)memStream.buffer(), memStream.length());
			}
			catch (...)
			{
				nlwarning("<CSpireManager> Cannot read '%s', starting empty", fileDescription.FileName.c_str());
			}
		}
		CSpireManager::getInstance().onHistoryLoaded(text);
	}
};

void CSpireManager::onHistoryLoaded(const string &text)
{
	const unsigned n = _History.load(text);
	_HistoryLoaded = true;
	nlinfo("<CSpireManager> %u characters and %u events loaded from '%s'", n, (unsigned)_History.eventCount(), SpireHistoryFileName);
}

//-----------------------------------------------------------------------------
bool CSpireManager::writeHistory()
{
	const string text = _History.serialize();
	CBackupMsgSaveFile msg(SpireHistoryFileName, CBackupMsgSaveFile::SaveFile, Bsi);
	msg.DataMsg.serialBuffer((uint8 *)text.data(), (uint)text.size());
	Bsi.sendFile(msg);
	return true;
}

//-----------------------------------------------------------------------------
bool CSpireManager::write()
{
	const string text = _Store.serialize();
	CBackupMsgSaveFile msg(SpireFileName, CBackupMsgSaveFile::SaveFile, Bsi);
	msg.DataMsg.serialBuffer((uint8 *)text.data(), (uint)text.size());
	Bsi.sendFile(msg);
	return true;
}

//-----------------------------------------------------------------------------
void CSpireManager::tickUpdate()
{
	if (IsRingShard)
		return;
	if (!_LoadRequested)
	{
		_LoadRequested = true;
		Bsi.requestFile(SpireFileName, new CSpireFileCallback());
		Bsi.requestFile(SpireHistoryFileName, new CSpireHistoryFileCallback());
		return;
	}
	// nothing is done or written before the files have been read: they would replace what they have
	if (!_Loaded || !_HistoryLoaded)
		return;
	const unsigned now = (unsigned)CTime::getSecondsSince1970();
	// nothing is looked at again until the second changes, or the store or a setting did (no string, no map, no lookup by name here)
	const SPIRE_SYNC::SGlobals g = globals(now);
	const uint32 key = SPIRE_SYNC::keyOf(g);
	if (now != _EvalSecond || _Store.revision() != _EvalRevision || key != _EvalKey)
	{
		_EvalSecond = now;
		_EvalKey = key;
		if (g.Active)
		{
			// the bonus of a character follows the owners within a few seconds (spire_bonus.cpp), so a change of owner found here needs nothing more
			vector<SSpireEvent> events;
			_Store.update(now, g.Settings, &events);
			for (size_t i = 0; i < events.size(); ++i)
				logEvent(events[i].Spire, events[i].What);
			const unsigned days = _Store.drain(now, g.Settings);
			if (days != 0)
				nlinfo("<CSpireManager> drained %u day(s) at %d percent", days, g.Settings.DrainPercent);
		}
		else
		{
			// nothing drains while the spires are off, and the days that pass are not made up for afterwards
			_Store.skipDrain(now);
		}
		_EvalRevision = _Store.revision();
		updateWorld(g);
	}
	flushWatchers(now, CTime::getLocalTime());
	if (!_Store.dirty() && !_History.dirty())
		return;
	const TTime t = CTime::getLocalTime();
	if (_Store.dirty() && t - _LastWrite >= WriteIntervalMs)
	{
		_LastWrite = t;
		if (write())
			_Store.clearDirty();
	}
	if (_History.dirty() && t - _HistoryLastWrite >= WriteIntervalMs)
	{
		_HistoryLastWrite = t;
		if (writeHistory())
			_History.clearDirty();
	}
}

//-----------------------------------------------------------------------------
void CSpireManager::flush()
{
	if (IsRingShard)
		return;
	if (_Loaded && _Store.dirty() && write())
		_Store.clearDirty();
	if (_HistoryLoaded && _History.dirty() && writeHistory())
		_History.clearDirty();
}

//-----------------------------------------------------------------------------
// admin commands

// a spire from the first argument, with a message when there is none
static int spireArg(const string &name, CLog &log)
{
	const int i = CSpireStore::find(name);
	if (!CSpireStore::valid(i))
		log.displayNL("Spires: no spire called '%s' (try spireShow)", name.c_str());
	return i;
}

// the commands change the state only once the file has been read: the file would replace it
static bool spireReady(CLog &log)
{
	if (IsRingShard || !CSpireManager::getInstance().loaded())
	{
		log.displayNL("Spires: not ready (ring shard, or the spires file has not been read yet)");
		return false;
	}
	return true;
}

static void showSpire(int i, CLog &log)
{
	const CSpireStore &store = CSpireManager::getInstance().store();
	const SSpireSettings set = CSpireManager::settings();
	const SSpireDef &d = CSpireStore::def(i);
	const SSpireState &s = store.state(i);
	string links;
	for (unsigned k = 0; k < (unsigned)SSpireDef::MaxLinks && d.Links[k]; ++k)
		links += string(k ? " " : "") + d.Links[k];
	log.displayNL("%s (%s, phase %u%s): %s, owner %s, kami %u + karavan %u / goal %u, bonus %s, links: %s", d.Name, d.Land, d.Phase, d.Capital ? ", capital" : "",
		store.isOnline(i) ? "ONLINE" : store.isOpen(i, set) ? "open" : "closed", CSpireStore::sideName(s.Owner), s.Kami, s.Karavan, CSpireStore::goal(i, set), d.Bonus, links.c_str());
	if (store.isOnline(i))
	{
		const unsigned now = (unsigned)CTime::getSecondsSince1970();
		const int64_t lead = store.lead(i);
		string text = toString("  %s lead by %d (a takeover starts at %d and stops below %d)", lead > 0 ? CSpireStore::sideName(CSpireStore::otherSide(s.Owner)) : "nobody", (int)(lead > 0 ? lead : 0), set.TakeoverLead, set.TakeoverStop);
		if (store.takeoverRunning(i))
			text += toString("; TAKEOVER by %s running, %u seconds left", CSpireStore::sideName(CSpireStore::otherSide(s.Owner)), store.takeoverLeft(i, now, set));
		else
			text += "; no takeover running";
		text += toString("; calm: %u seconds left", store.calmLeft(i, now, set));
		text += toString("; link strength: kami +%u%%, karavan +%u%%", store.linkStrength(i, SpireSideKami, set), store.linkStrength(i, SpireSideKaravan, set));
		log.displayNL("%s", text.c_str());
	}
}

NLMISC_COMMAND(spireShow, "Classic+: show the spires (all, or one): open or online, owner, totals and goal, phase, bonus, links", "[name]")
{
	if (args.size() > 1)
		return false;
	CSpireManager &m = CSpireManager::getInstance();
	log.displayNL("Spires: %s, file %s, %u online (kami %u, karavan %u), open phase %d", SpireActive.get() ? "active" : "NOT active", m.loaded() ? "read" : "NOT read yet",
		(unsigned)m.store().online().size(), m.store().countOwned(SpireSideKami), m.store().countOwned(SpireSideKaravan), CSpireManager::settings().OpenPhase);
	if (args.size() == 1)
	{
		const int i = spireArg(args[0], log);
		if (i >= 0)
			showSpire(i, log);
		return true;
	}
	for (int i = 0; i < (int)CSpireStore::NbSpires; ++i)
		showSpire(i, log);
	return true;
}

NLMISC_COMMAND(spireWatchers, "Classic+: the Spires windows being watched, the version of the list and what was sent since the start", "")
{
	CSpireManager::getInstance().showWatchers(log);
	return true;
}

NLMISC_COMMAND(spireAdd, "Classic+: hand in batches for a side at a spire, with the same rules as a player (the spires must be active)", "<name> <kami|karavan> <batches>")
{
	if (args.size() != 3)
		return false;
	if (!spireReady(log))
		return true;
	const int i = spireArg(args[0], log);
	if (i < 0)
		return true;
	const unsigned side = CSpireStore::sideFromName(args[1]);
	unsigned batches = 0;
	if (side == SpireSideNone || !fromString(args[2], batches))
	{
		log.displayNL("Spires: the side is kami or karavan, the batches a number");
		return true;
	}
	string why;
	const unsigned strength = CSpireManager::getInstance().store().linkStrength(i, side, CSpireManager::settings());
	const TSpireResult r = CSpireManager::getInstance().addBatches(i, side, batches, why);
	if (r == SpireRefused)
		log.displayNL("Spires: refused: %s", why.c_str());
	else
	{
		if (strength != 0)
			log.displayNL("Spires: the links make these batches count %u%% more", strength);
		log.displayNL("Spires: %s", r == SpireCameOnline ? "added, it came online" : r == SpireOwnerChanged ? "added, the owner changed" : r == SpireTakeoverStarted ? "added, a takeover started" : r == SpireTakeoverStopped ? "added, the takeover stopped" : "added");
	}
	showSpire(i, log);
	return true;
}

// shared by spireTakeover and spireCalm
static bool spireSeconds(const std::vector<std::string> &args, int &spire, unsigned &seconds, CLog &log)
{
	if (!spireReady(log))
		return false;
	spire = spireArg(args[0], log);
	if (spire < 0)
		return false;
	if (!fromString(args[1], seconds) || seconds > 10 * 365 * 86400u)
	{
		log.displayNL("Spires: the seconds left are a number (10 years at most)");
		return false;
	}
	return true;
}

NLMISC_COMMAND(spireTakeover, "Classic+: set the seconds left of the takeover running at a spire (to test; 0: it ends at the next update)", "<name> <seconds left>")
{
	if (args.size() != 2)
		return false;
	int i;
	unsigned seconds;
	if (!spireSeconds(args, i, seconds, log))
		return true;
	if (!CSpireManager::getInstance().store().setTakeoverLeft(i, seconds, (unsigned)CTime::getSecondsSince1970(), CSpireManager::settings()))
		log.displayNL("Spires: no takeover is running at %s", CSpireStore::def(i).Name);
	else
		nlinfo("<CSpireManager> takeover at %s set to %u seconds left by an admin command", CSpireStore::def(i).Name, seconds);
	showSpire(i, log);
	return true;
}

NLMISC_COMMAND(spireCalm, "Classic+: set the seconds left of the calm of an online spire (to test; 0: a takeover can start now)", "<name> <seconds left>")
{
	if (args.size() != 2)
		return false;
	int i;
	unsigned seconds;
	if (!spireSeconds(args, i, seconds, log))
		return true;
	if (!CSpireManager::getInstance().store().setCalmLeft(i, seconds, (unsigned)CTime::getSecondsSince1970(), CSpireManager::settings()))
		log.displayNL("Spires: %s is not online", CSpireStore::def(i).Name);
	else
		nlinfo("<CSpireManager> calm at %s set to %u seconds left by an admin command", CSpireStore::def(i).Name, seconds);
	showSpire(i, log);
	return true;
}

NLMISC_COMMAND(spireSetOwner, "Classic+: give a spire to a side (it goes online if it was not), or 'none': it goes offline and its totals are cleared", "<name> <kami|karavan|none>")
{
	if (args.size() != 2)
		return false;
	if (!spireReady(log))
		return true;
	const int i = spireArg(args[0], log);
	if (i < 0)
		return true;
	const unsigned side = CSpireStore::sideFromName(args[1]);
	if (side == SpireSideNone && args[1] != "none")
	{
		log.displayNL("Spires: the owner is kami, karavan or none");
		return true;
	}
	CSpireManager::getInstance().store().setOwner(i, side, (unsigned)CTime::getSecondsSince1970());
	nlinfo("<CSpireManager> %s set to %s by an admin command", CSpireStore::def(i).Name, CSpireStore::sideName(side));
	showSpire(i, log);
	return true;
}

NLMISC_COMMAND(spireReset, "Classic+: clear a spire (totals, owner, online); the word 'all' clears every spire", "<name|all>")
{
	if (args.size() != 1)
		return false;
	if (!spireReady(log))
		return true;
	CSpireStore &store = CSpireManager::getInstance().store();
	if (args[0] == "all")
	{
		store.resetAll();
		nlinfo("<CSpireManager> every spire reset by an admin command");
		log.displayNL("Spires: all spires reset");
		return true;
	}
	const int i = spireArg(args[0], log);
	if (i < 0)
		return true;
	store.reset(i);
	nlinfo("<CSpireManager> %s reset by an admin command", CSpireStore::def(i).Name);
	showSpire(i, log);
	return true;
}

// the history commands need its file as well
static bool spireHistoryReady(CLog &log)
{
	if (!spireReady(log))
		return false;
	if (!CSpireManager::getInstance().historyLoaded())
	{
		log.displayNL("Spires: the spire history file has not been read yet");
		return false;
	}
	return true;
}

NLMISC_COMMAND(spireHistory, "Classic+: show the last events of the spires (all, or one) and the top contributors (batches handed in) and faction points ever earned", "[name]")
{
	if (args.size() > 1)
		return false;
	if (!spireHistoryReady(log))
		return true;
	int spire = -1;
	if (args.size() == 1)
	{
		spire = spireArg(args[0], log);
		if (spire < 0)
			return true;
	}
	const CSpireHistory &h = CSpireManager::getInstance().history();
	log.displayNL("Spires: history of %u characters and %u events", (unsigned)h.personCount(), (unsigned)h.eventCount());
	static const char *what[] = { "?", "came online", "changed owner", "takeover started", "takeover stopped" };
	const vector<SSpireHistoryEvent> events = h.events(0, spire);
	for (size_t i = 0; i < events.size(); ++i)
		log.displayNL("  %u %s: %s (%s)", events[i].Date, CSpireStore::def(events[i].Spire).Name, what[events[i].What], CSpireStore::sideName(events[i].Side));
	const unsigned month = CHallOfFameStore::monthOf((unsigned)CTime::getSecondsSince1970());
	unsigned rank, value;
	for (unsigned list = 0; list < 2; ++list)
	{
		const vector<SSpireHistoryRow> rows = h.contributors(list, 0, spire, month, string(), rank, value);
		log.displayNL("Contributors %s: %u rows", list == 0 ? "all time" : "this month", (unsigned)rows.size());
		for (size_t i = 0; i < rows.size(); ++i)
			log.displayNL("  %u. %s race %u cult %u: %u batches", (unsigned)i + 1, rows[i].Name.c_str(), rows[i].Race, rows[i].Cult, rows[i].Value);
	}
	const vector<SSpireHistoryRow> rows = h.points(0, string(), rank, value);
	log.displayNL("Faction points ever earned: %u rows", (unsigned)rows.size());
	for (size_t i = 0; i < rows.size(); ++i)
		log.displayNL("  %u. %s race %u cult %u: %u points", (unsigned)i + 1, rows[i].Name.c_str(), rows[i].Race, rows[i].Cult, rows[i].Value);
	return true;
}

NLMISC_COMMAND(spireRaisedTest, "Classic+: send the 'spire raised' banner and the Universe line for a spire to everybody in the game, to test them (no spire changes)", "<name> <kami|karavan>")
{
	if (args.size() != 2)
		return false;
	const int i = spireArg(args[0], log);
	if (i < 0)
		return true;
	const unsigned side = CSpireStore::sideFromName(args[1]);
	if (side == SpireSideNone)
	{
		log.displayNL("Spires: the side is kami or karavan");
		return true;
	}
	CSpireManager::getInstance().broadcastRaised(i, side);
	log.displayNL("Spires: sent the raised banner of %s for %s", CSpireStore::def(i).Name, CSpireStore::sideName(side));
	return true;
}

NLMISC_COMMAND(spireNewsOpen, "Classic+: tell every player in the game, each in their language, that the spires are open", "")
{
	if (!args.empty())
		return false;
	CSpireManager::getInstance().announceOpen();
	log.displayNL("Spires: announced");
	return true;
}

//-----------------------------------------------------------------------------
NLMISC_COMMAND(spireHistoryClear, "Classic+: empty the whole spire history (contributors, points ever earned, events), to remove test data; the word 'all' is required", "all")
{
	if (args.size() != 1 || args[0] != "all")
		return false;
	if (!spireHistoryReady(log))
		return true;
	CSpireManager::getInstance().history().clear();
	nlinfo("<CSpireManager> the spire history was cleared by an admin command");
	log.displayNL("Spires: the spire history is empty");
	return true;
}
