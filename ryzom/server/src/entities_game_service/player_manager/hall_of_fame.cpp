// Classic+: Hall of Fame records. See hall_of_fame.h.

#include "stdpch.h"

#include "nel/misc/command.h"
#include "nel/misc/time_nl.h"
#include "nel/misc/eid_translator.h"
#include "game_share/pvp_clan.h"
#include "game_share/people.h"
#include "game_share/msg_client_server.h"
#include "game_share/backup_service_interface.h"
#include "game_share/generic_xml_msg_mngr.h"
#include "server_share/r2_variables.h"
#include "nel/misc/variable.h"

// Classic+: staff characters are left out of the Hall of Fame; the dev shard sets this to 1 (local.cfg) to see its own characters listed
NLMISC::CVariable<bool> HallOfFameIncludeStaff("egs", "HallOfFameIncludeStaff", "1: staff characters are listed in the Hall of Fame too (dev shard)", false, 0, true);

#include "egs_globals.h"
#include "egs_variables.h"
#include "player_manager/character.h"
#include "player_manager/player_manager.h"
#include "hall_of_fame.h"
#include "spire_manager.h"

using namespace std;
using namespace NLMISC;
using namespace NLNET;

extern CGenericXmlMsgHeaderManager	GenericMsgManager;

// the file, relative to the save directory of the backup service
static const char *HallOfFameFileName = "hall_of_fame.txt";
static const TTime WriteIntervalMs = 30000;

//-----------------------------------------------------------------------------
CHallOfFame &CHallOfFame::getInstance()
{
	static CHallOfFame instance;
	return instance;
}

//-----------------------------------------------------------------------------
// the character's race as the store has it, 0 for one that is not a player race
static uint32 raceOf(const CCharacter &c)
{
	switch (c.getRace())
	{
	case EGSPD::CPeople::Fyros: return CHallOfFameStore::Fyros;
	case EGSPD::CPeople::Matis: return CHallOfFameStore::Matis;
	case EGSPD::CPeople::Tryker: return CHallOfFameStore::Tryker;
	case EGSPD::CPeople::Zorai: return CHallOfFameStore::Zorai;
	default: return 0;
	}
}

// the cult of the character now, as the cult registry reads it
static uint32 cultOf(const CCharacter &c)
{
	if (c.getAllegiance().first == PVP_CLAN::Kami)
		return CHallOfFameStore::Kami;
	if (c.getAllegiance().first == PVP_CLAN::Karavan)
		return CHallOfFameStore::Karavan;
	return CHallOfFameStore::Neutral;
}

//-----------------------------------------------------------------------------
void CHallOfFame::onSkillRaised(CCharacter &c, SKILLS::ESkills skill, sint32 oldBase, sint32 newBase)
{
	if (IsRingShard || (uint)skill >= SKILLS::NUM_SKILLS || newBase <= oldBase)
		return;

	// the levels gained this month, whatever the skill
	onMonthly(c, HofMonthProgress, (uint32)(newBase - oldBase));

	// only if a level that is recorded was crossed
	const vector<unsigned> &levels = CHallOfFameStore::levels();
	vector<unsigned> crossed;
	for (size_t i = 0; i < levels.size(); ++i)
		if ((sint32)levels[i] > oldBase && (sint32)levels[i] <= newBase)
			crossed.push_back(levels[i]);
	if (crossed.empty())
		return;

	// the Hall of Fame is for the players: staff characters (any account privilege) are left out, as in the cult registry
	if (c.haveAnyPrivilege() && !HallOfFameIncludeStaff.get())
		return;
	const uint32 race = raceOf(c);
	if (race == 0)
		return;

	ucstring name = c.getName();
	CEntityIdTranslator::removeShardFromName(name);

	SHofRecord r;
	r.Eid = c.getId().toString();
	r.Name = name.toUtf8();
	r.Race = race;
	r.Cult = cultOf(c);
	r.Skill = SKILLS::toString(skill);
	r.Date = CTime::getSecondsSince1970();
	r.Played = c.getPlayedTime();
	for (size_t i = 0; i < crossed.size(); ++i)
	{
		r.Level = crossed[i];
		if (_Store.add(r))
			nlinfo("<CHallOfFame> %s (%s) reached %s %u after %u s of play", r.Name.c_str(), r.Eid.c_str(), r.Skill.c_str(), r.Level, r.Played);
	}
}

//-----------------------------------------------------------------------------
void CHallOfFame::sendList(CCharacter &c, const string &skill, uint32 race, uint32 cult, uint32 level, uint32 kind)
{
	// what the client sends is not trusted: a skill that exists, a level that is recorded
	SHofFilter f;
	if (!skill.empty())
	{
		if (skill.size() > 32 || SKILLS::toSkill(skill) == SKILLS::unknown)
			return;
		f.Skill = skill;
	}
	if (race > CHallOfFameStore::Zorai || cult > CHallOfFameStore::Neutral || kind > 1 || !CHallOfFameStore::isLevel(level))
		return;
	f.Race = race;
	f.Cult = cult;
	f.Level = level;
	f.Fastest = kind == 1;

	CHallOfFameListMsg msg;
	msg.Level = (uint8)level;
	msg.Kind = (uint8)kind;
	msg.Skill = f.Skill;
	msg.Race = (uint8)race;
	msg.Cult = (uint8)cult;
	const vector<SHofRecord> rows = _Store.query(f);
	for (size_t i = 0; i < rows.size(); ++i)
	{
		CHallOfFameListMsg::SRow row;
		row.Name = rows[i].Name;
		row.Race = (uint8)rows[i].Race;
		row.Cult = (uint8)rows[i].Cult;
		row.Skill = rows[i].Skill;
		row.Date = rows[i].Date;
		row.Played = rows[i].Played;
		msg.Rows.push_back(row);
	}
	msg.Skills = _Store.skills();

	CMessage msgout("IMPULSION_ID");
	CEntityId id = c.getId();
	msgout.serial(id);
	CBitMemStream bms;
	if (!GenericMsgManager.pushNameToStream("HALL_OF_FAME:LIST", bms))
	{
		nlwarning("<CHallOfFame::sendList> Msg name HALL_OF_FAME:LIST not found");
		return;
	}
	bms.serial(msg);
	msgout.serialBufferWithSize((uint8 *)bms.buffer(), bms.length());
	sendMessageViaMirror(NLNET::TServiceId(id.getDynamicId()), msgout);
}

//-----------------------------------------------------------------------------
// sends a message of the Hall of Fame to the client of a character
template<class T>
static void sendToClient(CCharacter &c, const char *name, T &msg)
{
	CMessage msgout("IMPULSION_ID");
	CEntityId id = c.getId();
	msgout.serial(id);
	CBitMemStream bms;
	if (!GenericMsgManager.pushNameToStream(name, bms))
	{
		nlwarning("<CHallOfFame> Msg name %s not found", name);
		return;
	}
	bms.serial(msg);
	msgout.serialBufferWithSize((uint8 *)bms.buffer(), bms.length());
	sendMessageViaMirror(NLNET::TServiceId(id.getDynamicId()), msgout);
}

//-----------------------------------------------------------------------------
bool CHallOfFame::identityOf(CCharacter &c, string &eid, string &name, uint32 &race, uint32 &cult)
{
	// the Hall of Fame is for the players: staff characters (any account privilege) are left out
	if (IsRingShard || (c.haveAnyPrivilege() && !HallOfFameIncludeStaff.get()))
		return false;
	race = raceOf(c);
	if (race == 0)
		return false;
	cult = cultOf(c);
	ucstring n = c.getName();
	CEntityIdTranslator::removeShardFromName(n);
	name = n.toUtf8();
	eid = c.getId().toString();
	return true;
}

//-----------------------------------------------------------------------------
// the key of the points of the account of a character
static string accountKeyOf(const CCharacter &c)
{
	return "A" + toString("%u", (unsigned)PlayerManager.getPlayerId(c.getId()));
}

//-----------------------------------------------------------------------------
void CHallOfFame::onPointsChanged(CCharacter &c, uint32 total, uint32 gained)
{
	string eid, name;
	uint32 race, cult;
	if (!identityOf(c, eid, name, race, cult))
		return;

	// the points are the account's: one entry for it, with the name, race and cult of the character that logged in or earned points last
	eid = accountKeyOf(c);
	const unsigned now = (unsigned)CTime::getSecondsSince1970();
	SHofPoints p;
	p.Eid = eid;
	p.Name = name;
	p.Race = race;
	p.Cult = cult;
	p.Points = total;
	_Store.setPoints(p, now);
	// the points of the achievement completed now count for this character this month
	if (gained != 0)
		onMonthly(c, HofMonthAchPoints, gained);

	// the points milestones crossed by what it just gained (not by the points it had when it logged in)
	if (gained == 0 || total == 0)
		return;
	const uint32 before = total > gained ? total - gained : 0;
	const vector<unsigned> &levels = CHallOfFameStore::pointsLevels();
	SHofRecord r;
	r.Eid = eid;
	r.Name = name;
	r.Race = race;
	r.Cult = cult;
	r.Skill = CHallOfFameStore::pointsKey();
	r.Date = now;
	r.Played = c.getPlayedTime();
	for (size_t i = 0; i < levels.size(); ++i)
	{
		if (before >= levels[i] || total < levels[i])
			continue;
		r.Level = levels[i];
		if (_Store.add(r))
			nlinfo("<CHallOfFame> %s (account %s) reached %u achievement points after %u s of play", name.c_str(), eid.c_str(), r.Level, r.Played);
	}
}

//-----------------------------------------------------------------------------
void CHallOfFame::onMonthly(CCharacter &c, unsigned list, uint32 amount)
{
	if (amount == 0 || list >= HofNbMonthLists)
		return;
	SHofMonthly m;
	uint32 race, cult;
	if (!identityOf(c, m.Eid, m.Name, race, cult))
		return;
	m.Race = race;
	m.Cult = cult;
	_Store.addMonthly(m, list, amount, CHallOfFameStore::monthOf((unsigned)CTime::getSecondsSince1970()));
}

//-----------------------------------------------------------------------------
void CHallOfFame::onFameGained(CCharacter &c, bool kami, bool karavan, uint32 gained)
{
	if (gained == 0)
		return;
	if (kami)
		onMonthly(c, HofMonthFameKami, gained);
	if (karavan)
		onMonthly(c, HofMonthFameKaravan, gained);
	onMonthly(c, HofMonthFameAll, gained);
}

//-----------------------------------------------------------------------------
void CHallOfFame::sendPointsList(CCharacter &c, uint32 race, uint32 cult, uint32 kind, uint32 level)
{
	// what the client sends is not trusted
	if (race > CHallOfFameStore::Zorai || cult > CHallOfFameStore::Neutral || kind > 2 || (kind != 0 && !CHallOfFameStore::isPointsLevel(level)))
		return;
	if (kind == 0)
		level = 0;

	CHallOfFamePointsListMsg msg;
	msg.Kind = (uint8)kind;
	msg.Level = (uint16)level;
	msg.Race = (uint8)race;
	msg.Cult = (uint8)cult;
	if (kind == 0)
	{
		unsigned ownRank = 0, ownPoints = 0;
		const vector<SHofPoints> rows = _Store.queryPoints(race, cult, accountKeyOf(c), ownRank, ownPoints);
		for (size_t i = 0; i < rows.size(); ++i)
		{
			CHallOfFamePointsListMsg::SRow row;
			row.Name = rows[i].Name;
			row.Race = (uint8)rows[i].Race;
			row.Cult = (uint8)rows[i].Cult;
			row.Points = rows[i].Points;
			msg.Rows.push_back(row);
		}
		msg.OwnRank = ownRank;
		msg.OwnPoints = ownPoints;
	}
	else
	{
		SHofFilter f;
		f.Skill = CHallOfFameStore::pointsKey();
		f.Race = race;
		f.Cult = cult;
		f.Level = level;
		f.Fastest = kind == 2;
		const vector<SHofRecord> rows = _Store.query(f);
		for (size_t i = 0; i < rows.size(); ++i)
		{
			CHallOfFamePointsListMsg::SRow row;
			row.Name = rows[i].Name;
			row.Race = (uint8)rows[i].Race;
			row.Cult = (uint8)rows[i].Cult;
			row.Date = rows[i].Date;
			row.Played = rows[i].Played;
			msg.Rows.push_back(row);
		}
	}
	sendToClient(c, "HALL_OF_FAME:POINTS_LIST", msg);
}

//-----------------------------------------------------------------------------
void CHallOfFame::sendMonthlyList(CCharacter &c, uint32 race, uint32 cult, uint32 list)
{
	if (race > CHallOfFameStore::Zorai || cult > CHallOfFameStore::Neutral || list >= HofNbMonthLists)
		return;
	_Store.rollover(CHallOfFameStore::monthOf((unsigned)CTime::getSecondsSince1970()));

	CHallOfFameMonthlyListMsg msg;
	msg.List = (uint8)list;
	msg.Race = (uint8)race;
	msg.Cult = (uint8)cult;
	msg.Month = _Store.month();
	unsigned ownRank = 0, ownValue = 0;
	const vector<SHofMonthly> rows = _Store.queryMonthly(list, race, cult, c.getId().toString(), ownRank, ownValue);
	for (size_t i = 0; i < rows.size(); ++i)
	{
		CHallOfFameMonthlyListMsg::SRow row;
		row.Name = rows[i].Name;
		row.Race = (uint8)rows[i].Race;
		row.Cult = (uint8)rows[i].Cult;
		row.Value = rows[i].Value[list];
		msg.Rows.push_back(row);
	}
	msg.OwnRank = ownRank;
	msg.OwnValue = ownValue;

	// the champions of the last month that ended: the whole shard's, whatever the race and cult filters
	msg.ChampionMonth = _Store.lastChampionMonth();
	const vector<SHofChampion> champs = _Store.champions(msg.ChampionMonth, list);
	for (size_t i = 0; i < champs.size(); ++i)
	{
		CHallOfFameMonthlyListMsg::SRow row;
		row.Name = champs[i].Name;
		row.Race = (uint8)champs[i].Race;
		row.Cult = (uint8)champs[i].Cult;
		row.Value = champs[i].Value;
		msg.Champions.push_back(row);
	}
	sendToClient(c, "HALL_OF_FAME:MONTHLY_LIST", msg);
}

//-----------------------------------------------------------------------------
void CHallOfFame::sendSpireList(CCharacter &c, uint32 list, uint32 side, uint32 spire)
{
	// what the client sends is not trusted
	if (list > 3 || side > SpireSideKaravan || spire > (uint32)NbSpireDefs)
		return;
	CSpireManager &manager = CSpireManager::getInstance();
	if (IsRingShard || !manager.historyLoaded())
		return;
	const unsigned month = CHallOfFameStore::monthOf((unsigned)CTime::getSecondsSince1970());
	const int spireIndex = (int)spire - 1;
	const string eid = c.getId().toString();

	CHallOfFameSpireListMsg msg;
	msg.List = (uint8)list;
	msg.Side = (uint8)side;
	msg.Spire = (uint8)spire;
	msg.Month = month;
	const CSpireHistory &history = manager.history();
	if (list == 3)
	{
		const vector<SSpireHistoryEvent> events = history.events(side, spireIndex);
		for (size_t i = 0; i < events.size(); ++i)
		{
			CHallOfFameSpireListMsg::SEvent e;
			e.Spire = (uint8)(events[i].Spire + 1);
			e.What = (uint8)events[i].What;
			e.Side = (uint8)events[i].Side;
			e.Date = events[i].Date;
			msg.Events.push_back(e);
		}
	}
	else
	{
		unsigned ownRank = 0, ownValue = 0;
		const vector<SSpireHistoryRow> rows = list == 2 ? history.points(side, eid, ownRank, ownValue) : history.contributors(list, side, spireIndex, month, eid, ownRank, ownValue);
		for (size_t i = 0; i < rows.size(); ++i)
		{
			CHallOfFameSpireListMsg::SRow row;
			row.Name = rows[i].Name;
			row.Race = (uint8)rows[i].Race;
			row.Cult = (uint8)rows[i].Cult;
			row.Value = rows[i].Value;
			msg.Rows.push_back(row);
		}
		msg.OwnRank = ownRank;
		msg.OwnValue = ownValue;
	}
	sendToClient(c, "HALL_OF_FAME:SPIRE_LIST", msg);
}

//-----------------------------------------------------------------------------
// the file, as the backup service gives it (an empty file name when it does not exist)
class CHallOfFameFileCallback : public IBackupFileReceiveCallback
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
				nlwarning("<CHallOfFame> Cannot read '%s', starting empty", fileDescription.FileName.c_str());
			}
		}
		CHallOfFame::getInstance().onFileLoaded(text);
	}
};

void CHallOfFame::onFileLoaded(const string &text)
{
	const unsigned n = _Store.load(text);
	_Loaded = true;
	nlinfo("<CHallOfFame> %u items loaded from '%s' (%u records, %u characters with points, %u with monthly totals of %u, %u champions)", n, HallOfFameFileName,
		_Store.count(), _Store.pointsCount(), _Store.monthlyCount(), _Store.month(), (unsigned)_Store.allChampions().size());
}

//-----------------------------------------------------------------------------
bool CHallOfFame::write()
{
	const string text = _Store.serialize();
	CBackupMsgSaveFile msg(HallOfFameFileName, CBackupMsgSaveFile::SaveFile, Bsi);
	msg.DataMsg.serialBuffer((uint8 *)text.data(), (uint)text.size());
	Bsi.sendFile(msg);
	return true;
}

//-----------------------------------------------------------------------------
void CHallOfFame::tickUpdate()
{
	if (IsRingShard)
		return;
	// a month ended: its champions are kept
	_Store.rollover(CHallOfFameStore::monthOf((unsigned)CTime::getSecondsSince1970()));
	if (!_LoadRequested)
	{
		_LoadRequested = true;
		Bsi.requestFile(HallOfFameFileName, new CHallOfFameFileCallback());
		return;
	}
	// nothing is written before the file has been read: it would replace the records it has
	if (!_Loaded || !_Store.dirty())
		return;
	const TTime now = CTime::getLocalTime();
	if (now - _LastWrite < WriteIntervalMs)
		return;
	_LastWrite = now;
	if (write())
		_Store.clearDirty();
}

//-----------------------------------------------------------------------------
void CHallOfFame::flush()
{
	if (IsRingShard || !_Loaded || !_Store.dirty())
		return;
	if (write())
		_Store.clearDirty();
}

//-----------------------------------------------------------------------------
NLMISC_COMMAND(hallOfFameRemove, "Classic+: remove the records of a character from the Hall of Fame (name or eid), for records that a test or an admin command made", "<name or eid>")
{
	if (args.size() != 1)
		return false;
	const unsigned n = CHallOfFame::getInstance().store().remove(args[0]);
	log.displayNL("Hall of Fame: %u records of '%s' removed", n, args[0].c_str());
	return true;
}

// a made-up character's race and cult from the arguments of the fake commands
static bool fakeIdentity(const string &raceArg, const string &cultArg, SHofMonthly &who)
{
	fromString(raceArg, who.Race);
	fromString(cultArg, who.Cult);
	return who.Race >= CHallOfFameStore::Fyros && who.Race <= CHallOfFameStore::Zorai && who.Cult >= CHallOfFameStore::Kami && who.Cult <= CHallOfFameStore::Neutral;
}

NLMISC_COMMAND(hallOfFameFakePoints, "Classic+: give a made-up character achievement points in the Hall of Fame ranking (remove it with hallOfFameRemove)", "<name> <points> <race 1-4> <cult 1-3>")
{
	if (args.size() != 4)
		return false;
	SHofMonthly who;
	SHofPoints p;
	if (!fakeIdentity(args[2], args[3], who))
		return false;
	p.Eid = "fake:" + args[0];
	p.Name = args[0];
	p.Race = who.Race;
	p.Cult = who.Cult;
	fromString(args[1], p.Points);
	CHallOfFame::getInstance().store().setPoints(p, (unsigned)CTime::getSecondsSince1970());
	log.displayNL("Hall of Fame: '%s' has %u achievement points", p.Name.c_str(), p.Points);
	return true;
}

NLMISC_COMMAND(hallOfFameFakeMonthly, "Classic+: add to the monthly total of a made-up character (remove it with hallOfFameRemove)", "<name> <list 0 progress, 1 achievement points, 2 missions, 3 Kami fame, 4 Karavan fame, 5 all fame (raw: 6000 per fame point)> <amount> <race 1-4> <cult 1-3>")
{
	if (args.size() != 5)
		return false;
	SHofMonthly who;
	if (!fakeIdentity(args[3], args[4], who))
		return false;
	who.Eid = "fake:" + args[0];
	who.Name = args[0];
	unsigned list = 99, amount = 0;
	fromString(args[1], list);
	fromString(args[2], amount);
	if (!CHallOfFame::getInstance().store().addMonthly(who, list, amount, CHallOfFameStore::monthOf((unsigned)CTime::getSecondsSince1970())))
		return false;
	log.displayNL("Hall of Fame: '%s' +%u in list %u", who.Name.c_str(), amount, list);
	return true;
}

NLMISC_COMMAND(hallOfFameCloseMonth, "Classic+: test: end the current month of the Hall of Fame now (its top 3 of each list become the champions, the totals start again in the next month)", "")
{
	CHallOfFameStore &store = CHallOfFame::getInstance().store();
	store.rollover(CHallOfFameStore::monthOf((unsigned)CTime::getSecondsSince1970()));
	const unsigned ended = store.month();
	if (!store.closeMonth())
		return false;
	log.displayNL("Hall of Fame: month %u closed, the totals are now of month %u", ended, store.month());
	return true;
}

NLMISC_COMMAND(hallOfFameDump, "Classic+: show the Hall of Fame records of a skill and level; 'points [race cult]': the ranking; 'pointsfirst <level> [fastest]': the points milestones; 'monthly [list [race cult]]': this month; 'champions': every champion kept", "[skill [level [fastest]] | points ... | pointsfirst ... | monthly ... | champions]")
{
	CHallOfFameStore &store = CHallOfFame::getInstance().store();
	if (!args.empty() && args[0] == "points")
	{
		unsigned race = 0, cult = 0, ownRank, ownPoints;
		if (args.size() >= 2) fromString(args[1], race);
		if (args.size() >= 3) fromString(args[2], cult);
		const vector<SHofPoints> rows = store.queryPoints(race, cult, string(), ownRank, ownPoints);
		log.displayNL("Hall of Fame: %u characters with points, %u rows for race %u cult %u", store.pointsCount(), (uint)rows.size(), race, cult);
		for (size_t i = 0; i < rows.size(); ++i)
			log.displayNL("%u. %s race %u cult %u %u points (since %u)", (uint)i + 1, rows[i].Name.c_str(), rows[i].Race, rows[i].Cult, rows[i].Points, rows[i].Date);
		return true;
	}
	if (!args.empty() && args[0] == "pointsfirst")
	{
		SHofFilter f;
		f.Skill = CHallOfFameStore::pointsKey();
		f.Level = 500;
		if (args.size() >= 2) fromString(args[1], f.Level);
		f.Fastest = args.size() >= 3;
		const vector<SHofRecord> rows = store.query(f);
		log.displayNL("Hall of Fame: %u rows for %u achievement points%s", (uint)rows.size(), f.Level, f.Fastest ? " (fastest)" : "");
		for (size_t i = 0; i < rows.size(); ++i)
			log.displayNL("%u. %s race %u cult %u date %u played %u s", (uint)i + 1, rows[i].Name.c_str(), rows[i].Race, rows[i].Cult, rows[i].Date, rows[i].Played);
		return true;
	}
	if (!args.empty() && args[0] == "monthly")
	{
		unsigned race = 0, cult = 0, ownRank, ownValue;
		static const char *names[HofNbMonthLists] = { "progress", "achpoints", "missions", "fame kami (raw)", "fame karavan (raw)", "fame all (raw)" };
		log.displayNL("Hall of Fame: month %u, %u characters with totals", store.month(), store.monthlyCount());
		if (args.size() >= 3) fromString(args[2], race);
		if (args.size() >= 4) fromString(args[3], cult);
		for (unsigned list = 0; list < HofNbMonthLists; ++list)
		{
			unsigned only = list;
			if (args.size() >= 2 && fromString(args[1], only) && only != list)
				continue;
			const vector<SHofMonthly> rows = store.queryMonthly(list, race, cult, string(), ownRank, ownValue);
			log.displayNL("%s: %u rows", names[list], (uint)rows.size());
			for (size_t i = 0; i < rows.size(); ++i)
				log.displayNL("  %u. %s race %u cult %u %u", (uint)i + 1, rows[i].Name.c_str(), rows[i].Race, rows[i].Cult, rows[i].Value[list]);
		}
		return true;
	}
	if (!args.empty() && args[0] == "champions")
	{
		const vector<SHofChampion> &all = store.allChampions();
		log.displayNL("Hall of Fame: %u champions kept, the last month that ended is %u", (uint)all.size(), store.lastChampionMonth());
		for (size_t i = 0; i < all.size(); ++i)
			log.displayNL("  %u list %u rank %u %s race %u cult %u %u", all[i].Month, all[i].List, all[i].Rank, all[i].Name.c_str(), all[i].Race, all[i].Cult, all[i].Value);
		return true;
	}

	SHofFilter f;
	f.Level = 250;
	if (args.size() >= 1)
		f.Skill = args[0];
	if (args.size() >= 2)
		fromString(args[1], f.Level);
	f.Fastest = args.size() >= 3;
	const vector<SHofRecord> rows = store.query(f);
	log.displayNL("Hall of Fame: %u records in all, %u rows for skill '%s' level %u", store.count(), (uint)rows.size(), f.Skill.c_str(), f.Level);
	for (size_t i = 0; i < rows.size(); ++i)
		log.displayNL("%u. %s race %u cult %u %s date %u played %u s", (uint)i + 1, rows[i].Name.c_str(), rows[i].Race, rows[i].Cult, rows[i].Skill.c_str(), rows[i].Date, rows[i].Played);
	return true;
}
