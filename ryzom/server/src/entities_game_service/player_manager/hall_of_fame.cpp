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

#include "egs_globals.h"
#include "egs_variables.h"
#include "player_manager/character.h"
#include "player_manager/player_manager.h"
#include "hall_of_fame.h"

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

	// only if a level that is recorded was crossed
	const vector<unsigned> &levels = CHallOfFameStore::levels();
	vector<unsigned> crossed;
	for (size_t i = 0; i < levels.size(); ++i)
		if ((sint32)levels[i] > oldBase && (sint32)levels[i] <= newBase)
			crossed.push_back(levels[i]);
	if (crossed.empty())
		return;

	// the Hall of Fame is for the players: staff characters (any account privilege) are left out, as in the cult registry
	if (c.haveAnyPrivilege())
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
	nlinfo("<CHallOfFame> %u records loaded from '%s' (%u in all)", n, HallOfFameFileName, _Store.count());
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

NLMISC_COMMAND(hallOfFameDump, "Classic+: show the Hall of Fame records of a skill and level", "[skill [level [fastest]]]")
{
	SHofFilter f;
	f.Level = 250;
	if (args.size() >= 1)
		f.Skill = args[0];
	if (args.size() >= 2)
		fromString(args[1], f.Level);
	f.Fastest = args.size() >= 3;
	const vector<SHofRecord> rows = CHallOfFame::getInstance().store().query(f);
	log.displayNL("Hall of Fame: %u records in all, %u rows for skill '%s' level %u", CHallOfFame::getInstance().store().count(), (uint)rows.size(), f.Skill.c_str(), f.Level);
	for (size_t i = 0; i < rows.size(); ++i)
		log.displayNL("%u. %s race %u cult %u %s date %u played %u s", (uint)i + 1, rows[i].Name.c_str(), rows[i].Race, rows[i].Cult, rows[i].Skill.c_str(), rows[i].Date, rows[i].Played);
	return true;
}
