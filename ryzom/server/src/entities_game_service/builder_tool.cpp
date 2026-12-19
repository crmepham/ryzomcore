// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2010  Winch Gate Property Limited
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU Affero General Public License as
// published by the Free Software Foundation, either version 3 of the
// License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU Affero General Public License for more details.
//
// You should have received a copy of the GNU Affero General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.

/*
 * Dev builder tool, server side: place and edit merchant NPCs from the game.
 *
 * Every change is written to the builder primitive file of the continent the player is in,
 * <BuilderPrimitivePath>/builder_<continent>.primitive (World Editor format, written with NeL ligo), and the AIS
 * that runs that continent is asked (message BUILDER_RELOAD_FILE, see ai_service/commands.cpp) to read the file
 * again, so the bot appears, changes or disappears without a restart. The file reaches live with the normal release.
 *
 * Nothing is written unless the service config has BuilderEnabled = 1 and a BuilderPrimitivePath. Only the dev shard
 * sets them. The commands are in the AdminCommandsInit table of admin.cpp, so that /a runs them (":DEV:" only,
 * and the commands check it again); the player eid is added as first argument.
 *
 * The first argument can also be "@<continent>" (for example "@fyros"), from the service console only (a player
 * cannot send it): the continent is given instead of a player, so the commands that take the position of the
 * player need explicit coordinates there.
 *
 * Bots of the other primitive files (market props, merchants, mission and guard NPCs...) can be selected (builderTarget,
 * builderInfo) and moved or turned (builderMove) too, nothing else is done to them. The bot is found by its alias: the EGS
 * knows the alias of every creature (CAIAliasTranslator), its static part gives the primitive file (file_index.cfg, found
 * with CPath like the services do), and the bot is read from that file. The move is written in place: only the PT and
 * ANGLE tags of that bot are replaced in the text of the file (builder_prim_edit.h), through a temporary file that replaces
 * the original; the first change of a file in a run of the service keeps a copy of it in <WriteFilesDirectory>/builder_backup/.
 * The AIS is not asked to read the file again (that would respawn every bot and manager of it): message BUILDER_MOVE_BOT
 * gives the new place of that one bot (see ai_service/commands.cpp). Files of a build output directory ("pipeline") are
 * never written. The Builder window shows a warning (reply line "warn") for the bots that missions, guards or scripts may
 * depend on (see botWarning).
 *
 * The player that sends a command also gets the state for its Builder window (message BUILDER:STATE: one UTF-8 string,
 * given to game:builderState() of the client). Lines end with LF, fields are separated by TAB:
 *   bot <alias> <name> <sheet> <x> <y> <z> <heading> <file> <locked>   the selected bot (meters, radians; locked 0 or 1, see
 *                                                              the locks below); starts a new selection
 *   warn <text>                                                the selected bot is one that missions or scripts may depend on
 *   look <sheet> <vpa> <vpb> <vpc> <ri> <li> <mode> <anims>    the look of that bot: creature sheet, visual properties A B C
 *                                                              (decimal), right and left hand item sheets, posture (SIT or REST),
 *                                                              animations (modes it plays now and then: eat,rest,alert,hungry,sit);
 *                                                              empty when unset (mode: standing)
 *   chat <index> <text>                                        one chat parameter of that bot, in order
 *   gone <alias>                                               the bot was deleted
 *   nearbegin                                                  starts a new list of nearby bots
 *   near <alias> <name> <sheet> <distance in meters> <orig> <file> <locked>   one nearby bot, nearest first: the bots of the builder
 *                                                              file of the place (orig 0) and the bots of the original files
 *                                                              that stand near the player (orig 1, at most BuilderMaxOriginalNear),
 *                                                              file is the primitive file of the bot
 *   decor <id> <sheet> <x> <y> <z> <yaw> <pitch> <roll> <scale> <color> <region> <locked> <islight> <r> <g> <b> <radius> <intensity> <flicker> <night>
 *                                                              the selected decoration (see builder_decor.h; a light has the sheet "light");
 *                                                              starts a new selection, replaces a selected bot
 *   decorgone <id>                                             the decoration was deleted
 *   msg <text>                                                 a status or error line
 *
 * Locks: builderLock / builderUnlock <player> <bot|decor> <alias|id> keep a bot (of the builder file or of an original file) or a
 * decoration from being changed by mistake. They are stored in <BuilderPrimitivePath>/builder_locks.txt (builder_locks_file.h),
 * written like the decoration files; the original primitive files are never touched for a lock. A locked object is refused by
 * builderMove (also the drag of the client, and the BUILDER_MOVE_BOT / BUILDER_DELETE_BOT messages to the AIS, which only
 * these commands send), builderDelete, builderName, builderTitle, builderSheet, builderLook, builderChat (but "list"), builderDecorMove and
 * builderDecorDelete, with the message "locked". builderDuplicate still copies it, and the copy is not locked.
 *
 * Decorations (item models placed in the world, shown to every player) have their commands at the end of this file
 * (builderDecorAdd, builderDecorMove, builderDecorDelete, builderDecorInfo); the data is in builder_decor.cpp.
 */

#include "stdpch.h"

#include "nel/misc/command.h"
#include "nel/misc/path.h"
#include "nel/misc/file.h"
#include "nel/misc/mem_stream.h"
#include "nel/misc/o_xml.h"
#include "nel/misc/i_xml.h"
#include "nel/misc/sheet_id.h"
#include "nel/misc/algo.h"
#include "nel/misc/config_file.h"
#include "nel/net/service.h"
#include "nel/net/unified_network.h"
#include "nel/ligo/primitive.h"
#include "nel/ligo/ligo_config.h"

#include "game_share/continent.h"
#include "player_manager/player_manager.h"
#include "player_manager/character.h"
#include "entity_manager/entity_manager.h"
#include "primitives_parser.h"
#include "zone_manager.h"
#include "building_manager/building_manager.h"
#include "building_manager/building_physical.h"
#include "building_manager/room_instance.h"
#include "mission_manager/ai_alias_translator.h"
#include "builder_prim_edit.h"
#include "builder_decor.h"
#include "builder_locks_file.h"
#include "creature_manager/creature_manager.h"

#include <fstream>
#include <set>

using namespace std;
using namespace NLMISC;
using namespace NLNET;
using namespace NLLIGO;

namespace
{

/// Longest name or chat string accepted
const uint BuilderMaxTextLength = 200;
/// Default radius of builderList, in meters
const float BuilderDefaultRadius = 50.f;
/// Most bots of the original files in the nearby list (the nearest ones)
const uint BuilderMaxOriginalNear = 150;

//-----------------------------------------------------------------------------
// the continent <-> builder file mapping
//-----------------------------------------------------------------------------

/// The name of the builder region of a continent, empty for the continents that have none (ring...)
string builderRegionOfContinent(CONTINENT::TContinent continent)
{
	switch (continent)
	{
	case CONTINENT::FYROS:
	case CONTINENT::ZORAI:
	case CONTINENT::TRYKER:
	case CONTINENT::MATIS:
	case CONTINENT::BAGNE:
	case CONTINENT::NEXUS:
	case CONTINENT::ROUTE_GOUFFRE:
	case CONTINENT::SOURCES:
	case CONTINENT::TERRE:
	case CONTINENT::FYROS_ISLAND:
	case CONTINENT::FYROS_NEWBIE:
	case CONTINENT::TRYKER_ISLAND:
	case CONTINENT::TRYKER_NEWBIE:
	case CONTINENT::ZORAI_ISLAND:
	case CONTINENT::ZORAI_NEWBIE:
	case CONTINENT::MATIS_ISLAND:
	case CONTINENT::MATIS_NEWBIE:
	case CONTINENT::NEWBIELAND:
	case CONTINENT::CORRUPTED_MOOR:
	case CONTINENT::KITINIERE:
		return toLower(CONTINENT::toString(continent));
	default:
		return string();
	}
}

/// The nations that have shared interiors, with the builder file (builder_indoors_<nation>) next to indoors_<nation>.primitive
bool isIndoorsNation(const string &nation)
{
	return nation == "fyros" || nation == "matis" || nation == "tryker" || nation == "zorai";
}

/// The nation of a builder region of a continent ("fyros_newbie" -> "fyros"), empty if it has no shared interiors
string nationOfRegion(string region)
{
	static const char *suffixes[] = { "_newbie", "_island" };
	for (uint i = 0; i < 2; ++i)
	{
		const size_t len = strlen(suffixes[i]);
		if (region.size() > len && region.compare(region.size() - len, len, suffixes[i]) == 0)
		{
			region.resize(region.size() - len);
			break;
		}
	}
	return isIndoorsNation(region) ? region : string();
}

/**
 * The builder region of the interior a character is in: "indoors_<nation>" for a shared (common) building, empty with the
 * reason in error otherwise. The room of the character is found from its cell; apartments and guild halls are one copy per
 * owner, so they are refused; the nation is the one of the continent of the exit spawn zone of the building.
 */
string builderRegionOfInterior(CCharacter *character, string &error)
{
	CMirrorPropValueRO<TYPE_CELL> mirrorCell(TheDataset, character->getEntityRowId(), DSPropertyCELL);
	const sint32 cell = mirrorCell;
	IRoomInstance *room = CBuildingManager::getInstance()->getRoomInstanceFromCell(cell);
	if (!room || !room->getBuilding())
	{
		error = "this interior is not a building room known to the server, go outdoors or to a shared interior";
		return string();
	}
	if (!dynamic_cast<CRoomInstanceCommon *>(room))
	{
		error = "apartments and guild halls are per-player copies; place in a shared interior or outdoors";
		return string();
	}
	const CTpSpawnZone *exit = CZoneManager::getInstance().getTpSpawnZone(room->getBuilding()->getDefaultExitSpawn());
	const string nation = exit ? nationOfRegion(builderRegionOfContinent(exit->getContinent())) : string();
	if (nation.empty())
	{
		error = "no builder file for this shared interior (only the fyros, matis, tryker and zorai ones have one)";
		return string();
	}
	return "indoors_" + nation;
}

/// The builder region given as "@<region>" from the service console, empty if it is not one
string builderRegionByName(const string &name)
{
	const string region = toLower(name);
	if (region.compare(0, 8, "indoors_") == 0 && isIndoorsNation(region.substr(8)))
		return region;
	for (uint i = 0; i < (uint)CONTINENT::NB_CONTINENTS; ++i)
	{
		if (builderRegionOfContinent((CONTINENT::TContinent)i) == region)
			return region;
	}
	return string();
}

//-----------------------------------------------------------------------------
// small primitive helpers
//-----------------------------------------------------------------------------

string primClass(const IPrimitive *prim)
{
	string cls;
	prim->getPropertyByName("class", cls);
	return cls;
}

string primName(const IPrimitive *prim)
{
	string name;
	prim->getPropertyByName("name", name);
	return name;
}

/// A property that was read with the class default (nothing in the file) is not written until it is not default
void markNotDefault(IPrimitive *prim, const string &name)
{
	IProperty *property = NULL;
	if (prim->getPropertyByName(name, property) && property)
		property->Default = false;
}

void setStringProperty(IPrimitive *prim, const string &name, const string &value)
{
	string *existing = NULL;
	if (prim->getPropertyByName(name, existing) && existing)
		*existing = value;
	else
		prim->addPropertyByName(name, new CPropertyString(value, false));
	markNotDefault(prim, name);
}

vector<string> &stringArrayProperty(IPrimitive *prim, const string &name)
{
	vector<string> *existing = NULL;
	if (!prim->getPropertyByName(name, existing) || !existing)
	{
		prim->addPropertyByName(name, new CPropertyStringArray(vector<string>(), false));
		prim->getPropertyByName(name, existing);
	}
	markNotDefault(prim, name);
	return *existing;
}

IPrimitive *createPrimitive(const char *type, const string &cls, const string &name)
{
	IPrimitive *prim = static_cast<IPrimitive *>(CClassRegistry::create(type));
	setStringProperty(prim, "class", cls);
	setStringProperty(prim, "name", name);
	return prim;
}

/// Add the alias child that makes a primitive addressable by the AIS
void addAliasChild(IPrimitive *parent)
{
	parent->insertChild(createPrimitive("CPrimAlias", "alias", "alias"));
}

IPrimitive *findChildOfClass(IPrimitive *parent, const string &cls)
{
	for (uint i = 0; i < parent->getNumChildren(); ++i)
	{
		IPrimitive *child = NULL;
		if (parent->getChild(child, i) && child && primClass(child) == cls)
			return child;
	}
	return NULL;
}

void collectBots(IPrimitive *node, vector<CPrimPoint *> &bots)
{
	if (primClass(node) == "npc_bot")
	{
		CPrimPoint *point = dynamic_cast<CPrimPoint *>(node);
		if (point)
			bots.push_back(point);
	}
	for (uint i = 0; i < node->getNumChildren(); ++i)
	{
		IPrimitive *child = NULL;
		if (node->getChild(child, i) && child)
			collectBots(child, bots);
	}
}

string botRef(CPrimPoint *bot)
{
	uint32 alias = 0;
	CPrimitivesParser::getAlias(bot, alias);
	return CPrimitivesParser::aliasToString(alias);
}

/// Text from the arguments [first, end), joined with spaces
string joinArgs(const vector<string> &args, uint first)
{
	string text;
	for (uint i = first; i < args.size(); ++i)
	{
		if (i > first)
			text += " ";
		text += args[i];
	}
	return text;
}

bool validText(const string &text, string &error)
{
	if (text.empty())
	{
		error = "empty text";
		return false;
	}
	if (text.size() > BuilderMaxTextLength)
	{
		error = "text too long";
		return false;
	}
	for (uint i = 0; i < text.size(); ++i)
	{
		if ((uint8)text[i] < 0x20)
		{
			error = "control character in text";
			return false;
		}
	}
	return true;
}

bool parseFloat(const string &text, float &value)
{
	char *end = NULL;
	value = (float)strtod(text.c_str(), &end);
	return !text.empty() && end && *end == 0 && value == value && fabs(value) < 1e8f;
}

//-----------------------------------------------------------------------------
// one command on one builder file
//-----------------------------------------------------------------------------

class CBuilderSession
{
public:
	CBuilderSession(CLog &log) : _Log(log), _Character(NULL), _Prims(NULL), _Ligo(NULL), _Zone(NULL) {}

	~CBuilderSession()
	{
		CPrimitiveContext::instance().CurrentPrimitive = NULL;
		delete _Prims;
	}

	/**
	 * Check the config, find the player and the builder file, read it. Writes the reason to the log if it fails.
	 * With optionalFile a place without builder file (or a file that cannot be read) is no failure: the session has no
	 * file then (hasFile() is false), which is enough for the commands that work on the bots of the other files.
	 */
	bool begin(const vector<string> &args, bool optionalFile = false)
	{
		string error;
		if (!checkConfig(error) || !findPlayer(args, error))
		{
			_Log.displayNL("Builder: %s", error.c_str());
			return false;
		}
		if (!findRegion(args, error) || !loadFile(error))
		{
			if (!optionalFile)
			{
				_Log.displayNL("Builder: %s", error.c_str());
				return false;
			}
			CPrimitiveContext::instance().CurrentPrimitive = NULL;
			delete _Prims;
			_Prims = NULL;
			_Zone = NULL;
			_Region.clear();
		}
		return true;
	}

	/// Like begin() for the decoration commands: the config, the player and the region, no primitive file. Writes the reason to the log if it fails.
	bool beginDecor(const vector<string> &args)
	{
		string error;
		if (!checkConfig(error) || !findPlayer(args, error) || !findRegion(args, error))
		{
			_Log.displayNL("Builder: %s", error.c_str());
			return false;
		}
		return true;
	}

	/// false when the place of the player has no builder file (see begin)
	bool hasFile() const { return _Prims != NULL; }

	CCharacter *character() { return _Character; }
	const string &region() const { return _Region; }
	const string &fileName() const { return _FileName; }
	IPrimitive *zone() { return _Zone; }

	vector<CPrimPoint *> bots()
	{
		vector<CPrimPoint *> result;
		if (_Prims)
			collectBots(_Prims->RootNode, result);
		return result;
	}

	/// The bot of the file with that full alias, NULL if none
	CPrimPoint *findBotByAlias(uint32 alias)
	{
		vector<CPrimPoint *> all = bots();
		for (uint i = 0; i < all.size(); ++i)
		{
			uint32 botAlias = 0;
			CPrimitivesParser::getAlias(all[i], botAlias);
			if (alias != 0 && botAlias == alias)
				return all[i];
		}
		return NULL;
	}

	/**
	 * Find a bot of the file by its alias "(A:s:d)" or by its exact name (case insensitive, must be unique).
	 * With report false nothing is written to the log when there is none.
	 */
	CPrimPoint *findBot(const string &ref, bool report = true)
	{
		if (!_Prims)
		{
			if (report)
				_Log.displayNL("Builder: there is no builder file for this place");
			return NULL;
		}
		vector<CPrimPoint *> all = bots();
		const uint32 alias = _Ligo->aliasFromString(ref);
		CPrimPoint *found = NULL;
		uint nbFound = 0;
		for (uint i = 0; i < all.size(); ++i)
		{
			uint32 botAlias = 0;
			CPrimitivesParser::getAlias(all[i], botAlias);
			if (alias != 0 && botAlias == alias)
				return all[i];
			if (alias == 0 && nlstricmp(primName(all[i]), ref) == 0)
			{
				found = all[i];
				++nbFound;
			}
		}
		if (nbFound > 1 && report)
			_Log.displayNL("Builder: %u bots are named '%s', use the alias (see builderList)", nbFound, ref.c_str());
		else if (nbFound == 0 && report)
			_Log.displayNL("Builder: no builder bot '%s' in the builder file of %s (see builderList); bots of other files can only be selected, moved and turned", ref.c_str(), _Region.c_str());
		return nbFound == 1 ? found : NULL;
	}

	/// Add a bot (in a group of its own, like the merchants of the other primitives)
	CPrimPoint *addBot(const string &sheet, const string &name, float x, float y, float z, float heading)
	{
		IPrimitive *group = createPrimitive("CPrimNode", "npc_group", name);
		_Zone->insertChild(group);
		addAliasChild(group);
		group->insertChild(createPrimitive("CPrimNode", "npc_group_parameters", "parameters"));

		CPrimPoint *bot = static_cast<CPrimPoint *>(createPrimitive("CPrimPoint", "npc_bot", name));
		bot->Point.x = x;
		bot->Point.y = y;
		bot->Point.z = z;
		bot->Angle = heading;
		setStringProperty(bot, "sheet_client", sheet);
		setStringProperty(bot, "is_stuck", "true");
		stringArrayProperty(bot, "chat_parameters");
		group->insertChild(bot);
		addAliasChild(bot);
		return bot;
	}

	/// Remove a bot, and its group when it is the only bot of it
	void removeBot(CPrimPoint *bot)
	{
		IPrimitive *group = bot->getParent();
		if (group && primClass(group) == "npc_group")
		{
			vector<CPrimPoint *> inGroup;
			collectBots(group, inGroup);
			if (inGroup.size() == 1 && group->getParent())
			{
				group->getParent()->removeChild(group);
				return;
			}
		}
		group->removeChild(bot);
	}

	/// The group that is only for this bot (named like it), NULL if the bot shares its group
	IPrimitive *soleGroup(CPrimPoint *bot)
	{
		IPrimitive *group = bot->getParent();
		if (group && primClass(group) == "npc_group")
		{
			vector<CPrimPoint *> inGroup;
			collectBots(group, inGroup);
			if (inGroup.size() == 1)
				return group;
		}
		return NULL;
	}

	/// Write the file (atomically: a temporary file that replaces it) and ask the AIS to read it again
	bool save()
	{
		try
		{
			CMemStream stream;
			COXml xml;
			xml.init(&stream);
			_Prims->write(xml.getDocument(), _FileName);
			xml.flush();

			COFile file;
			if (!file.open(_Path, false, false, true))
			{
				_Log.displayNL("Builder: cannot write '%s'", _Path.c_str());
				return false;
			}
			file.serialBuffer(const_cast<uint8 *>(stream.buffer()), stream.length());
			file.close();
		}
		catch (const Exception &e)
		{
			_Log.displayNL("Builder: error writing '%s': %s", _Path.c_str(), e.what());
			return false;
		}

		CMessage msgout("BUILDER_RELOAD_FILE");
		string path = _Path;
		msgout.serial(path);
		const uint nbAis = CUnifiedNetwork::getInstance()->send("AIS", msgout);
		if (nbAis == 0)
			_Log.displayNL("Builder: %s saved, but no AIS is connected to reload it", _FileName.c_str());
		else
			_Log.displayNL("Builder: %s saved, %u AIS asked to reload it", _FileName.c_str(), nbAis);
		return true;
	}

private:
	bool checkConfig(string &error)
	{
		IService *service = IService::getInstance();
		CConfigFile::CVar *enabled = service->ConfigFile.getVarPtr("BuilderEnabled");
		CConfigFile::CVar *path = service->ConfigFile.getVarPtr("BuilderPrimitivePath");
		if (!enabled || enabled->asInt() == 0 || !path || path->asString().empty())
		{
			error = "the builder tool is not enabled on this shard (config BuilderEnabled and BuilderPrimitivePath)";
			return false;
		}
		_Dir = CPath::standardizePath(path->asString());
		return true;
	}

	/// The player of the command (none from the service console, "@<region>"), that must be a :DEV: one
	bool findPlayer(const vector<string> &args, string &error)
	{
		if (args.empty() || args[0].empty())
		{
			error = "missing player";
			return false;
		}
		if (args[0][0] == '@')
			return true;

		CEntityId eid(args[0]);
		_Character = eid == CEntityId::Unknown ? NULL : PlayerManager.getChar(eid);
		if (!_Character || !_Character->getEnterFlag())
		{
			error = "player " + args[0] + " is not online";
			return false;
		}
		if (!_Character->havePriv(":DEV:"))
		{
			error = "the builder tool is for :DEV: accounts";
			return false;
		}
		return true;
	}

	bool findRegion(const vector<string> &args, string &error)
	{
		if (args[0][0] == '@')
		{
			// service console: the continent instead of a player
			_Region = builderRegionByName(args[0].substr(1));
			if (_Region.empty())
			{
				error = "unknown builder region " + args[0];
				return false;
			}
			return true;
		}

		if (_Character->getCurrentContinent() == CONTINENT::INDOORS)
		{
			_Region = builderRegionOfInterior(_Character, error);
			return !_Region.empty();
		}
		_Region = builderRegionOfContinent(_Character->getCurrentContinent());
		if (_Region.empty())
		{
			error = "there is no builder file for this place (ring...), go to an outdoor continent or a shared interior";
			return false;
		}
		return true;
	}

	bool loadFile(string &error)
	{
		_FileName = "builder_" + _Region + ".primitive";
		_Path = _Dir + _FileName;

		_Ligo = &CPrimitivesParser::getLigoConfig();
		if (!_Ligo->isFileStaticAliasMapped(_FileName))
		{
			error = _FileName + " has no alias index: add it to file_index.cfg and primitives.cfg";
			return false;
		}

		CPrimitiveContext &context = CPrimitiveContext::instance();
		context.CurrentLigoConfig = _Ligo;
		_Prims = new CPrimitives;
		context.CurrentPrimitive = _Prims;

		try
		{
			if (CFile::fileExists(_Path))
			{
				CIFile file;
				if (!file.open(_Path))
				{
					error = "cannot open " + _Path;
					return false;
				}
				CIXml xml;
				xml.init(file);
				if (!_Prims->read(xml.getRootNode(), _Path, *_Ligo))
				{
					error = "cannot read " + _Path;
					return false;
				}
			}
			else
			{
				_Prims->setAliasStaticPart(_Ligo->getFileStaticAliasMapping(_FileName));
			}
		}
		catch (const Exception &e)
		{
			error = "error reading " + _Path + ": " + e.what();
			return false;
		}

		// the structure of the merchants of the other primitives: npc_manager > npc_zone > npc_group > npc_bot
		IPrimitive *manager = findChildOfClass(_Prims->RootNode, "npc_manager");
		if (!manager)
		{
			manager = createPrimitive("CPrimZone", "npc_manager", "builder_" + _Region);
			_Prims->RootNode->insertChild(manager);
			addAliasChild(manager);
		}
		_Zone = findChildOfClass(manager, "npc_zone");
		if (!_Zone)
		{
			_Zone = createPrimitive("CPrimZone", "npc_zone", "builder");
			manager->insertChild(_Zone);
			addAliasChild(_Zone);
		}
		return true;
	}

	CLog &_Log;
	CCharacter *_Character;
	CPrimitives *_Prims;
	CLigoConfig *_Ligo;
	IPrimitive *_Zone;
	string _Dir;
	string _Region;
	string _FileName;
	string _Path;
};

//-----------------------------------------------------------------------------
// the bots of the other primitive files
//-----------------------------------------------------------------------------

/// Why the Builder window warns about a bot of an original file (missions, guards, scripts may depend on its place), empty if not
string botWarning(CPrimPoint *bot, const string &fileName, const string &path)
{
	// a mission or a mission tree of the bot: it gives missions
	for (uint i = 0; i < bot->getNumChildren(); ++i)
	{
		IPrimitive *child = NULL;
		if (bot->getChild(child, i) && child)
		{
			const string cls = primClass(child);
			if (cls == "mission" || cls == "mission_tree")
				return "Mission NPC - missions may point to its old spot";
		}
	}
	const string file = toLower(fileName);
	const string dirs = toLower(path);
	if (file.find("mission") != string::npos || file.compare(0, 5, "task_") == 0)
		return "Mission NPC - missions may point to its old spot";
	if (file.find("outpost") != string::npos)
		return "Outpost NPC - the outpost may expect it at its old spot";
	if (file.compare(0, 5, "boss_") == 0 || dirs.find("/events/") != string::npos || dirs.find("/storyline/") != string::npos)
		return "Event NPC - its script or story may expect it at its old spot";
	// a group with event handlers is run by scripts
	IPrimitive *group = bot->getParent();
	if (group && findChildOfClass(group, "npc_group_event_handler"))
		return "Scripted NPC - the event handlers of its group may expect it at its old spot";
	string sheet;
	bot->getPropertyByName("sheet_client", sheet);
	const string name = toLower(primName(bot)) + " " + toLower(sheet);
	if (name.find("guard") != string::npos || name.find("garde") != string::npos)
		return "Guard NPC - its guard post may expect it at its old spot";
	return string();
}

/**
 * A bot of an original primitive file, found by its alias: read from the file that the static part of the alias names
 * (file_index.cfg), the one that the services find with CPath. The bot is only read here (see moveForeignBot for the change).
 * While it exists the primitive context points to the file it read, which the aliases of its bots need; the previous
 * one is restored when it is destroyed.
 */
class CForeignBot
{
public:
	CForeignBot() : Bot(NULL), Alias(0), _Prims(NULL), _Previous(NULL), _Saved(false) {}

	~CForeignBot()
	{
		if (_Saved)
			CPrimitiveContext::instance().CurrentPrimitive = _Previous;
		delete _Prims;
	}

	/// Read the file of the alias and find the bot in it. Writes the reason to error if it fails.
	bool load(uint32 alias, string &error)
	{
		Alias = alias;
		CLigoConfig &ligo = CPrimitivesParser::getLigoConfig();
		FileName = ligo.getFileNameForStaticAlias(CPrimitivesParser::aliasGetStaticPart(alias));
		if (FileName.empty())
		{
			error = "no primitive file for the alias " + CPrimitivesParser::aliasToString(alias);
			return false;
		}
		if (FileName.compare(0, 8, "builder_") == 0)
		{
			error = "that bot is in " + FileName + ", the builder file of another place";
			return false;
		}
		Path = CPath::lookup(FileName, false, false, false);
		if (Path.empty())
		{
			error = "cannot find " + FileName;
			return false;
		}
		// the build output is not a source: what is written there is lost with the next build
		if (toLower(CPath::standardizePath(Path, false)).find("/pipeline/") != string::npos)
		{
			error = Path + " is in a build output directory (pipeline), not the leveldesign source";
			return false;
		}

		CPrimitiveContext &context = CPrimitiveContext::instance();
		_Previous = context.CurrentPrimitive;
		_Saved = true;
		context.CurrentLigoConfig = &ligo;
		_Prims = new CPrimitives;
		context.CurrentPrimitive = _Prims;
		try
		{
			CIFile file;
			if (!file.open(Path))
			{
				error = "cannot open " + Path;
				return false;
			}
			CIXml xml;
			xml.init(file);
			if (!_Prims->read(xml.getRootNode(), Path, ligo))
			{
				error = "cannot read " + Path;
				return false;
			}
		}
		catch (const Exception &e)
		{
			error = "error reading " + Path + ": " + e.what();
			return false;
		}

		vector<CPrimPoint *> all;
		collectBots(_Prims->RootNode, all);
		for (uint i = 0; i < all.size(); ++i)
		{
			uint32 botAlias = 0;
			CPrimitivesParser::getAlias(all[i], botAlias);
			if (botAlias == alias)
			{
				Bot = all[i];
				break;
			}
		}
		if (!Bot)
		{
			error = "no npc_bot " + CPrimitivesParser::aliasToString(alias) + " in " + FileName;
			return false;
		}
		Warning = botWarning(Bot, FileName, Path);
		return true;
	}

	CPrimPoint *Bot;
	uint32 Alias;
	string FileName;
	string Path;
	string Warning;

private:
	CPrimitives *_Prims;
	CPrimitives *_Previous;
	bool _Saved;
};

string readWholeFile(const string &path)
{
	ifstream file(path.c_str(), ios::in | ios::binary);
	if (!file)
		return string();
	return string((istreambuf_iterator<char>(file)), istreambuf_iterator<char>());
}

bool writeWholeFile(const string &path, const string &text)
{
	ofstream file(path.c_str(), ios::out | ios::binary | ios::trunc);
	if (!file)
		return false;
	file.write(text.data(), (streamsize)text.size());
	file.close();
	return !file.fail();
}

/// A copy of the file in <WriteFilesDirectory>/builder_backup/, the first time the file is changed in a run of the service
void backupOnce(const string &path, CLog &log)
{
	static set<string> done;
	if (!done.insert(path).second)
		return;
	const string dir = IService::getInstance()->WriteFilesDirectory.toString() + "builder_backup/";
	CFile::createDirectoryTree(dir);
	const string backup = dir + CFile::getFilename(path) + NLMISC::toString(".%u.bak", (uint)CTime::getSecondsSince1970());
	if (CFile::copyFile(backup, path))
		log.displayNL("Builder: copy of the original %s in %s", CFile::getFilename(path).c_str(), backup.c_str());
	else
		log.displayNL("Builder: warning, could not keep a copy of %s in %s", path.c_str(), backup.c_str());
}

/**
 * The locks (builder_locks.txt, see builder_locks_file.h). The file is read again when its date changes (it can be edited by
 * hand), at most twice a second, and written like the decoration files (a temporary file that replaces it).
 */
class CBuilderLocks
{
public:
	static CBuilderLocks &instance()
	{
		static CBuilderLocks locks;
		return locks;
	}

	bool isBot(uint32 alias)
	{
		if (alias == 0)
			return false;
		refresh();
		return _File.isBotLocked(CPrimitivesParser::aliasToString(alias), alias);
	}

	bool isDecor(uint32 id)
	{
		refresh();
		return _File.isDecorLocked(id);
	}

	/// Lock or unlock; false with the reason in error if the file could not be written. changed tells if the state was different.
	bool setBot(uint32 alias, bool lock, bool &changed, string &error)
	{
		refresh();
		const string text = CPrimitivesParser::aliasToString(alias);
		changed = lock ? _File.lockBot(text, alias) : _File.unlockBot(text, alias);
		return !changed || save(error);
	}

	bool setDecor(uint32 id, bool lock, bool &changed, string &error)
	{
		refresh();
		changed = lock ? _File.lockDecor(id) : _File.unlockDecor(id);
		return !changed || save(error);
	}

private:
	CBuilderLocks() : _Date(0), _Checked(0), _Known(false) {}

	string path()
	{
		const string dir = CDecorManager::writeDirectory();
		return dir.empty() ? CPath::lookup("builder_locks.txt", false, false, false) : dir + "builder_locks.txt";
	}

	void refresh()
	{
		const TTime now = CTime::getLocalTime();
		if (_Known && now >= _Checked && now - _Checked < 500)
			return;
		_Checked = now;
		const string file = path();
		const uint32 date = !file.empty() && CFile::fileExists(file) ? CFile::getFileModificationDate(file) : 0;
		if (_Known && file == _Path && date == _Date)
			return;
		_Known = true;
		_Path = file;
		_Date = date;
		string text;
		if (date != 0)
			text = readWholeFile(file);
		vector<string> errors;
		_File.parse(text, &errors);
		for (uint i = 0; i < errors.size(); ++i)
			nlwarning("Builder: builder_locks.txt %s (kept as it is)", errors[i].c_str());
		if (date == 0)
			_File.startNew();
	}

	bool save(string &error)
	{
		if (_Path.empty())
		{
			error = "no place to write builder_locks.txt (config BuilderPrimitivePath)";
			return false;
		}
		if (CFile::fileExists(_Path))
		{
			static set<string> done;
			if (done.insert(_Path).second)
			{
				const string dir = IService::getInstance()->WriteFilesDirectory.toString() + "builder_backup/";
				CFile::createDirectoryTree(dir);
				CFile::copyFile(dir + CFile::getFilename(_Path) + NLMISC::toString(".%u.bak", (uint)CTime::getSecondsSince1970()), _Path);
			}
		}
		const string temp = _Path + ".builder_tmp";
		if (!writeWholeFile(temp, _File.write()) || !CFile::replaceFile(_Path, temp))
		{
			CFile::deleteFile(temp);
			error = "cannot write " + _Path;
			_Known = false; // read it again, the memory does not match the file
			return false;
		}
		_Date = CFile::getFileModificationDate(_Path);
		return true;
	}

	BuilderLocksFile::CLockFile _File;
	string _Path;
	uint32 _Date;
	TTime _Checked;
	bool _Known;
};

/// The reply of a refused change: the bot or decoration is locked
void logLocked(CLog &log, const string &what)
{
	log.displayNL("Builder: locked, %s cannot be changed (builderUnlock it first)", what.c_str());
}

/// true (and the reason in the log) if the bot of that full alias is locked
bool botLocked(uint32 alias, const string &what, CLog &log)
{
	if (!CBuilderLocks::instance().isBot(alias))
		return false;
	logLocked(log, what);
	return true;
}

bool botLocked(CPrimPoint *bot, CLog &log)
{
	uint32 alias = 0;
	CPrimitivesParser::getAlias(bot, alias);
	return botLocked(alias, botRef(bot) + " '" + primName(bot) + "'", log);
}

/**
 * Move a bot of an original file, in place: only its PT and ANGLE change in the text of the file, which is written
 * through a temporary file that replaces it. Then the AIS that has the bot moves it (BUILDER_MOVE_BOT).
 */
bool moveForeignBot(CForeignBot &foreign, float x, float y, float z, float heading, CLog &log)
{
	if (botLocked(foreign.Bot, log))
		return false;
	const string text = readWholeFile(foreign.Path);
	if (text.empty())
	{
		log.displayNL("Builder: cannot read '%s'", foreign.Path.c_str());
		return false;
	}
	string edited = text;
	string error;
	if (!BuilderPrimEdit::moveBotInText(edited, CPrimitivesParser::aliasGetDynamicPart(foreign.Alias), x, y, z, heading, error))
	{
		log.displayNL("Builder: not moved, %s in %s", error.c_str(), foreign.FileName.c_str());
		return false;
	}
	backupOnce(foreign.Path, log);
	const string temp = foreign.Path + ".builder_tmp";
	if (!writeWholeFile(temp, edited) || !CFile::replaceFile(foreign.Path, temp))
	{
		CFile::deleteFile(temp);
		log.displayNL("Builder: cannot write '%s'", foreign.Path.c_str());
		return false;
	}

	CMessage msgout("BUILDER_MOVE_BOT");
	uint32 alias = foreign.Alias;
	msgout.serial(alias);
	msgout.serial(x);
	msgout.serial(y);
	msgout.serial(heading);
	const uint nbAis = CUnifiedNetwork::getInstance()->send("AIS", msgout);
	if (nbAis == 0)
		log.displayNL("Builder: %s saved, but no AIS is connected to move the bot", foreign.FileName.c_str());
	else
		log.displayNL("Builder: %s saved, %u AIS asked to move the bot", foreign.FileName.c_str(), nbAis);
	return true;
}

/**
 * Delete a bot of an original file, in place: its element (and its group when it is the only bot of it) is cut out of the
 * text of the file, which is written like in moveForeignBot. Then the AIS that has the bot despawns it and drops it from its
 * group (BUILDER_DELETE_BOT). A bot that has a warning (missions, outpost, event, script, guard) is refused.
 */
bool deleteForeignBot(CForeignBot &foreign, CLog &log)
{
	if (botLocked(foreign.Bot, log))
		return false;
	if (!foreign.Warning.empty())
	{
		const size_t dash = foreign.Warning.find(" - ");
		log.displayNL("Builder: %s: not deleted (missions, scripts or guard posts may use it)",
			(dash == string::npos ? foreign.Warning : foreign.Warning.substr(0, dash)).c_str());
		return false;
	}
	const string text = readWholeFile(foreign.Path);
	if (text.empty())
	{
		log.displayNL("Builder: cannot read '%s'", foreign.Path.c_str());
		return false;
	}
	string edited = text;
	string error;
	if (!BuilderPrimEdit::removeBotInText(edited, CPrimitivesParser::aliasGetDynamicPart(foreign.Alias), error))
	{
		log.displayNL("Builder: not deleted, %s in %s", error.c_str(), foreign.FileName.c_str());
		return false;
	}
	backupOnce(foreign.Path, log);
	const string temp = foreign.Path + ".builder_tmp";
	if (!writeWholeFile(temp, edited) || !CFile::replaceFile(foreign.Path, temp))
	{
		CFile::deleteFile(temp);
		log.displayNL("Builder: cannot write '%s'", foreign.Path.c_str());
		return false;
	}

	CMessage msgout("BUILDER_DELETE_BOT");
	uint32 alias = foreign.Alias;
	msgout.serial(alias);
	const uint nbAis = CUnifiedNetwork::getInstance()->send("AIS", msgout);
	if (nbAis == 0)
		log.displayNL("Builder: %s saved, but no AIS is connected to remove the bot", foreign.FileName.c_str());
	else
		log.displayNL("Builder: %s saved, %u AIS asked to remove the bot", foreign.FileName.c_str(), nbAis);
	return true;
}

/// The creature sheet name (without extension, lower case) if it exists, empty otherwise
string checkedSheetName(const string &arg, CLog &log)
{
	string sheet = toLower(arg);
	if (CFile::getExtension(sheet) == "creature")
		sheet = CFile::getFilenameWithoutExtension(sheet);
	if (sheet.empty() || CSheetId(sheet + ".creature") == CSheetId::Unknown)
	{
		log.displayNL("Builder: unknown creature sheet '%s'", arg.c_str());
		return string();
	}
	return sheet;
}

void describeBot(CLog &log, CBuilderSession &session, CPrimPoint *bot, const char *prefix)
{
	string sheet;
	bot->getPropertyByName("sheet_client", sheet);
	log.displayNL("%s%s '%s' %s at %.1f %.1f %.1f heading %.2f", prefix, botRef(bot).c_str(), primName(bot).c_str(), sheet.c_str(),
		bot->Point.x, bot->Point.y, bot->Point.z, bot->Angle);
}

/// The same for a bot of an original file that has just been moved to x y z heading
void describeBotPlace(CLog &log, CPrimPoint *bot, const string &file, float x, float y, float z, float heading)
{
	string sheet;
	bot->getPropertyByName("sheet_client", sheet);
	log.displayNL("Builder: moved %s '%s' %s in %s (not a builder file) to %.1f %.1f %.1f heading %.2f", botRef(bot).c_str(),
		primName(bot).c_str(), sheet.c_str(), file.c_str(), x, y, z, heading);
}

//-----------------------------------------------------------------------------
// the look of a bot: stored in the "equipment" string array of the bot primitive, read by the AIS (CBotNpc::equipmentAdd)
//
//  VPA : <hex>   VPB : <hex>   VPC : <hex>   the raw visual properties (what the client previews). As soon as one is
//                                           present the AIS sends A, B and C as they are (the missing ones are 0) and
//                                           ignores ri, li, colours and hat: weapons, colours, hair... are in VPA
//  ri : <item sheet>   li : <item sheet>    hand items, used only when there is no VPA/VPB/VPC
//  MODE : SIT | REST                        the posture of the bot from its spawn (none: standing); the AIS reads it
//  ANIMS : eat,rest,alert,hungry,sit        the modes (animations of the creature) the bot plays now and then, one of them at random
//                                           every few seconds, standing (or in its MODE posture) in between; the AIS reads it
//  TRAIN : <action> [<partner bot name>]    the bot loops that training action (cast_off cast_heal craft repair forage melee) with its
//                                           partner (the full name of a bot of its file, or of a spawned bot within 30 m); the AIS reads it
//  RI : <item sheet>                        the item in its hand while it trains (written with TRAIN, the default of the action unless given)
// Other entries of the array (loot...) are never touched.
//-----------------------------------------------------------------------------

/// The keys of the equipment array that describe the look (lower case), what "clear" removes
const char *LookEquipKeys[] = { "ri", "li", "vpa", "vpb", "vpc", "hat", "ih", "upper", "cu", "lower", "cl", "hair", "ch",
	"chead", "carms", "chands", "cbody", "clegs", "cfeets", "mode", "anims" };

/// The key of an equipment entry ("VPA : 1f" -> "VPA", "1f"), false if it has none
bool splitEquip(const string &entry, string &key, string &tail)
{
	const size_t colon = entry.find(':');
	if (colon == string::npos)
		return false;
	key = trim(entry.substr(0, colon));
	tail = trim(entry.substr(colon + 1));
	return !key.empty();
}

string equipValue(const vector<string> &equip, const char *key)
{
	for (uint i = 0; i < equip.size(); ++i)
	{
		string k, v;
		if (splitEquip(equip[i], k, v) && nlstricmp(k, key) == 0)
			return v;
	}
	return string();
}

/// Replace the entries of key by one entry with that value (none if the value is empty)
void setEquip(vector<string> &equip, const char *key, const string &value)
{
	for (sint i = (sint)equip.size() - 1; i >= 0; --i)
	{
		string k, v;
		if (splitEquip(equip[i], k, v) && nlstricmp(k, key) == 0)
			equip.erase(equip.begin() + i);
	}
	if (!value.empty())
		equip.push_back(string(key) + " : " + value);
}

void clearLookEquip(vector<string> &equip)
{
	for (sint i = (sint)equip.size() - 1; i >= 0; --i)
	{
		string k, v;
		if (!splitEquip(equip[i], k, v))
			continue;
		if (nlstricmp(k, "anims") == 0)
			continue; // the animations of a creature are not part of its look: a new look keeps them
		for (uint j = 0; j < sizeof(LookEquipKeys) / sizeof(LookEquipKeys[0]); ++j)
		{
			if (nlstricmp(k, LookEquipKeys[j]) == 0)
			{
				equip.erase(equip.begin() + i);
				break;
			}
		}
	}
}

/// A visual property of the equipment array (hex) as a decimal string, empty if unset
string equipVisualProperty(const vector<string> &equip, const char *key)
{
	const string hex = equipValue(equip, key);
	if (hex.empty())
		return string();
	uint64 val = 0;
	sscanf(hex.c_str(), "%" NL_I64 "x", &val);
	return NLMISC::toString("%" NL_I64 "u", val);
}

/// The item sheet name with its extension if it exists, empty otherwise (the extension is optional in the argument)
string checkedItemName(const string &arg, CLog &log)
{
	string sheet = toLower(arg);
	if (CFile::getExtension(sheet).empty())
		sheet += ".sitem";
	if (arg.empty() || CSheetId(sheet) == CSheetId::Unknown)
	{
		log.displayNL("Builder: unknown item sheet '%s'", arg.c_str());
		return string();
	}
	return sheet;
}

/// What the key=value arguments of the look ask for (checked, nothing is changed before all of them are valid)
struct CLookChange
{
	CLookChange() : Clear(false), HasSheet(false), HasTrain(false), HasTrainTarget(false), HasHand(false), HasSilent(false), Silent(false) {}
	bool Clear;
	bool HasSheet;
	string Sheet;
	/// train= (action, "" removes the training), traintarget= (partner name, "" none), hand= (item sheet, "" the default of the action)
	bool HasTrain, HasTrainTarget, HasHand;
	string Train, TrainTarget, Hand;
	/// trainsilent= (1 adds the '| silent' suffix of the TRAIN line, 0 removes it)
	bool HasSilent, Silent;
	/// key (lower case: vpa vpb vpc ri li mode), value as stored in the equipment array ("" removes)
	vector<pair<string, string> > Values;
};

bool isLookKey(const string &key)
{
	return key == "sheet" || key == "vpa" || key == "vpb" || key == "vpc" || key == "ri" || key == "li" || key == "mode" || key == "anims" || key == "animwait" || key == "animhold"
		|| key == "train" || key == "traintarget" || key == "hand" || key == "trainsilent";
}

/// The animation modes a bot can play (the idle sets of the creature animation sets), in the order they are stored
const char *BotAnimModes[] = { "eat", "rest", "alert", "hungry", "sit" };

/// "eat,rest" -> the valid modes of the list, each once, in the order of BotAnimModes ("" for none); false if a name is unknown
bool normalizeAnims(const string &value, string &result, CLog &log)
{
	set<string> wanted;
	vector<string> names;
	explode(toLower(value), string(","), names, true);
	for (uint i = 0; i < names.size(); ++i)
	{
		const string n = trim(names[i]);
		if (n.empty())
			continue;
		bool known = false;
		for (uint j = 0; j < sizeof(BotAnimModes) / sizeof(BotAnimModes[0]); ++j)
			known = known || n == BotAnimModes[j];
		if (!known)
		{
			log.displayNL("Builder: unknown animation '%s' (eat, rest, alert, hungry, sit)", n.c_str());
			return false;
		}
		wanted.insert(n);
	}
	result.clear();
	for (uint j = 0; j < sizeof(BotAnimModes) / sizeof(BotAnimModes[0]); ++j)
	{
		if (wanted.count(BotAnimModes[j]))
			result += (result.empty() ? "" : ",") + string(BotAnimModes[j]);
	}
	return true;
}

/// The ANIMS equipment entry: "eat,rest | wait 20-40 | hold 5-10" (the timing parts are optional, the AIS has defaults)
struct CAnimSpec
{
	string List, Wait, Hold; // List: "eat,rest" ; Wait, Hold: "min-max" in seconds, empty for the default
};

CAnimSpec parseAnimSpec(const string &value)
{
	CAnimSpec spec;
	vector<string> parts;
	explode(value, string("|"), parts, true);
	for (uint i = 0; i < parts.size(); ++i)
	{
		const string part = trim(parts[i]);
		if (i == 0)
			spec.List = toLower(part);
		else if (nlstricmp(part.substr(0, 4), "wait") == 0)
			spec.Wait = trim(part.substr(4));
		else if (nlstricmp(part.substr(0, 4), "hold") == 0)
			spec.Hold = trim(part.substr(4));
	}
	return spec;
}

/// The value of the entry, empty (no entry) without animations
string formatAnimSpec(const CAnimSpec &spec)
{
	if (spec.List.empty())
		return string();
	string r = spec.List;
	if (!spec.Wait.empty())
		r += " | wait " + spec.Wait;
	if (!spec.Hold.empty())
		r += " | hold " + spec.Hold;
	return r;
}

/// "20-40" or "20" -> "20-40" / "20-20" if it is within 1..maxSeconds and min <= max ; "" (the default) stays ""
bool normalizeAnimRange(const string &value, uint maxSeconds, const char *what, string &result, CLog &log)
{
	result.clear();
	const string v = trim(value);
	if (v.empty())
		return true;
	const size_t dash = v.find('-');
	uint lo = 0, hi = 0;
	const string a = dash == string::npos ? v : v.substr(0, dash);
	const string b = dash == string::npos ? v : v.substr(dash + 1);
	if (a.empty() || b.empty() || a.find_first_not_of("0123456789") != string::npos || b.find_first_not_of("0123456789") != string::npos
		|| !fromString(a, lo) || !fromString(b, hi) || lo < 1 || hi > maxSeconds || lo > hi)
	{
		log.displayNL("Builder: bad %s '%s' (min-max in seconds, 1 to %u, min not above max)", what, value.c_str(), maxSeconds);
		return false;
	}
	result = NLMISC::toString("%u-%u", lo, hi);
	return true;
}

/// Apply the anims / animwait / animhold values of a look change to the entry
void applyAnimChanges(CAnimSpec &spec, const CLookChange &change)
{
	for (uint i = 0; i < change.Values.size(); ++i)
	{
		const string &key = change.Values[i].first;
		if (key == "anims")
			spec.List = change.Values[i].second;
		else if (key == "animwait")
			spec.Wait = change.Values[i].second;
		else if (key == "animhold")
			spec.Hold = change.Values[i].second;
	}
}

bool isAnimKey(const string &key)
{
	return key == "anims" || key == "animwait" || key == "animhold";
}

//-----------------------------------------------------------------------------
// training: the equipment entries 'TRAIN : <action> [<partner>]' and 'RI : <sheet>' (see the description above)
//-----------------------------------------------------------------------------

/// A training action of the AIS: what it needs of a partner (0 none, 1 optional, 2 needed) and the item of the hand by default
struct CTrainAction
{
	const char *Name;
	const char *Hand;
	int Partner;
};

const CTrainAction TrainActions[] = {
	{ "cast_off", "icfm2ms.sitem", 2 },
	{ "cast_heal", "icfm2ms.sitem", 1 },
	{ "craft", "itarmor.sitem", 0 },
	{ "repair", "ittool.sitem", 0 },
	{ "forage", "itforage.sitem", 1 },
	{ "melee", "icfm1ss.sitem", 2 },
};

/// The AIS looks for the partner in the manager of the bot, else within this distance of it
const float TrainPartnerRadius = 30.f;

const CTrainAction *findTrainAction(const string &name)
{
	for (uint i = 0; i < sizeof(TrainActions) / sizeof(TrainActions[0]); ++i)
		if (nlstricmp(name, TrainActions[i].Name) == 0)
			return &TrainActions[i];
	return NULL;
}

/// "cast_off Abyan Krinn$Warrior_Apprentice$ | silent" -> action "cast_off", partner "Abyan Krinn$Warrior_Apprentice$", silent true
void parseTrainEntry(const string &value, string &action, string &partner, bool &silent)
{
	string v = value;
	silent = false;
	const size_t bar = v.find('|');
	if (bar != string::npos)
	{
		silent = nlstricmp(trim(v.substr(bar + 1)), "silent") == 0;
		v = v.substr(0, bar);
	}
	v = trim(v);
	const size_t space = v.find_first_of(" \t");
	action = toLower(space == string::npos ? v : v.substr(0, space));
	partner = space == string::npos ? string() : trim(v.substr(space));
}

/// The name without its $title$ part
string botBaseName(const string &name)
{
	const size_t d = name.find('$');
	return d == string::npos ? name : name.substr(0, d);
}

/**
 * Does the partner of the bot exist? A bot of the primitive file of the bot (a name with $title$ must match all of it, a plain one the
 * name without title), else a bot that the AIS spawned within TrainPartnerRadius meters of x y, found through the creatures that the EGS
 * knows like nearOriginalBots does (the EGS only knows the names without title).
 */
bool trainPartnerExists(CPrimPoint *bot, float x, float y, const string &partner)
{
	if (partner.empty())
		return false;
	const bool full = partner.find('$') != string::npos;
	const string wanted = toLower(full ? partner : botBaseName(partner));
	uint32 self = 0;
	CPrimitivesParser::getAlias(bot, self);
	IPrimitive *root = bot;
	while (root->getParent())
		root = root->getParent();
	vector<CPrimPoint *> all;
	collectBots(root, all);
	for (uint i = 0; i < all.size(); ++i)
	{
		if (all[i] == bot)
			continue;
		const string name = primName(all[i]);
		if (toLower(full ? name : botBaseName(name)) == wanted)
			return true;
	}

	const CAIAliasTranslator *translator = CAIAliasTranslator::getInstance();
	if (!translator)
		return false;
	const string base = toLower(botBaseName(partner));
	const TMapCreatures &creatures = CreatureManager.getCreature();
	for (TMapCreatures::const_iterator it = creatures.begin(); it != creatures.end(); ++it)
	{
		CCreature *creature = it->second;
		if (!creature)
			continue;
		const float dx = creature->getX() / 1000.f - x;
		const float dy = creature->getY() / 1000.f - y;
		if (dx * dx + dy * dy > TrainPartnerRadius * TrainPartnerRadius)
			continue;
		const TAIAlias alias = translator->getAIAlias(it->first);
		if (alias == CAIAliasTranslator::Invalid || alias == self)
			continue;
		string name;
		if (translator->getNPCNameFromAlias(alias, name) && toLower(botBaseName(name)) == base)
			return true;
	}
	return false;
}

/// What a look change does to the training of a bot, checked
struct CTrainResult
{
	CTrainResult() : Remove(false), Silent(false) {}
	bool Remove;           // the training stops (TRAIN removed, RI left alone)
	string Action, Partner; // lower case action, partner as written ("" none)
	bool Silent;           // the '| silent' suffix: no spell/weapon sounds
	string Hand;           // item sheet of the hand (RI)
	string entry() const { return Action + (Partner.empty() ? string() : " " + Partner) + (Silent ? " | silent" : ""); }
};

/// The training that the train= traintarget= hand= values of the change give to the bot (standing at x y); false with the reason in the log
bool resolveTrain(CPrimPoint *bot, float x, float y, const CLookChange &change, CTrainResult &result, CLog &log)
{
	vector<string> *equip = NULL;
	bot->getPropertyByName("equipment", equip);
	static const vector<string> none;
	const vector<string> &e = equip ? *equip : none;
	string oldAction, oldPartner;
	bool oldSilent = false;
	parseTrainEntry(equipValue(e, "TRAIN"), oldAction, oldPartner, oldSilent);

	if (change.HasTrain && change.Train.empty())
	{
		result.Remove = true;
		return true;
	}
	const string action = change.HasTrain ? change.Train : oldAction;
	const CTrainAction *def = findTrainAction(action);
	if (!def)
	{
		if (change.HasSilent && !change.HasTrain)
			log.displayNL("Builder: this NPC does not train, trainsilent= needs a training (give train=<cast_off|cast_heal|craft|repair|forage|melee> as well)");
		else
			log.displayNL("Builder: this NPC does not train, give train=<cast_off|cast_heal|craft|repair|forage|melee> as well");
		return false;
	}
	string partner = change.HasTrainTarget ? change.TrainTarget : oldPartner;
	if (def->Partner == 0 && !partner.empty())
	{
		if (change.HasTrainTarget)
		{
			log.displayNL("Builder: %s takes no partner", def->Name);
			return false;
		}
		partner.clear(); // the one of the old action is dropped
	}
	if (def->Partner == 2 && partner.empty())
	{
		log.displayNL("Builder: %s needs a partner (traintarget=<bot name>)", def->Name);
		return false;
	}
	if (!partner.empty())
	{
		string error;
		if (!validText(partner, error) || partner.find('|') != string::npos)
		{
			if (error.empty())
				error = "'|' in text";
			log.displayNL("Builder: bad partner name: %s", error.c_str());
			return false;
		}
		const bool self = nlstricmp(action, "cast_heal") == 0 && nlstricmp(partner, "self") == 0;
		if (!self && !trainPartnerExists(bot, x, y, partner))
		{
			log.displayNL("Builder: partner not found: no bot named '%s' in its primitive file or spawned within %.0f m of it", partner.c_str(),
				TrainPartnerRadius);
			return false;
		}
	}
	string hand;
	if (change.HasHand && !change.Hand.empty())
		hand = change.Hand;
	else if (!change.HasHand && nlstricmp(oldAction, def->Name) == 0 && !equipValue(e, "RI").empty())
		hand = equipValue(e, "RI"); // the same action: its hand item stays
	else
		hand = def->Hand;
	result.Action = def->Name;
	result.Partner = partner;
	result.Silent = change.HasSilent ? change.Silent : oldSilent;
	result.Hand = hand;
	return true;
}

/// Write the training to the equipment array of a bot (the RI entry stays when it stops)
void applyTrain(CPrimPoint *bot, const CTrainResult &train)
{
	vector<string> &equip = stringArrayProperty(bot, "equipment");
	setEquip(equip, "TRAIN", train.Remove ? string() : train.entry());
	if (!train.Remove)
		setEquip(equip, "RI", train.Hand);
	if (equip.empty())
	{
		IProperty *property = NULL;
		if (bot->getPropertyByName("equipment", property) && property)
			property->Default = true;
	}
}

/// "clear" or "<look key>=<value>"
bool isLookArg(const string &arg)
{
	if (nlstricmp(arg, "clear") == 0)
		return true;
	const size_t eq = arg.find('=');
	return eq != string::npos && isLookKey(toLower(arg.substr(0, eq)));
}

/// Parse the look arguments [first, end) ; writes the reason to the log and returns false if one is bad
bool parseLookArgs(const vector<string> &args, uint first, CLookChange &change, CLog &log, bool allowTrain = false)
{
	bool inTarget = false; // the previous argument was the partner name: a name with spaces arrives in pieces
	for (uint i = first; i < args.size(); ++i)
	{
		if (nlstricmp(args[i], "clear") == 0)
		{
			change.Clear = true;
			inTarget = false;
			continue;
		}
		const size_t eq = args[i].find('=');
		const string key = eq == string::npos ? string() : toLower(args[i].substr(0, eq));
		if (inTarget && !isLookKey(key))
		{
			change.TrainTarget = trim(change.TrainTarget + " " + args[i]);
			continue;
		}
		inTarget = false;
		if (!isLookKey(key))
		{
			log.displayNL("Builder: bad look argument '%s' (sheet= vpa= vpb= vpc= ri= li= mode= anims= animwait= animhold= train= traintarget= hand= trainsilent= clear)", args[i].c_str());
			return false;
		}
		const string value = args[i].substr(eq + 1);
		if (key == "train" || key == "traintarget" || key == "hand" || key == "trainsilent")
		{
			if (!allowTrain)
			{
				log.displayNL("Builder: %s= only changes an existing NPC", key.c_str());
				return false;
			}
			if (key == "train")
			{
				const string action = toLower(trim(value));
				if (!action.empty() && !findTrainAction(action))
				{
					log.displayNL("Builder: unknown training '%s' (cast_off, cast_heal, craft, repair, forage, melee, or empty to stop)", value.c_str());
					return false;
				}
				change.HasTrain = true;
				change.Train = action;
			}
			else if (key == "trainsilent")
			{
				const string v = trim(value);
				if (v != "0" && v != "1")
				{
					log.displayNL("Builder: trainsilent must be 0 or 1");
					return false;
				}
				change.HasSilent = true;
				change.Silent = v == "1";
			}
			else if (key == "traintarget")
			{
				change.HasTrainTarget = true;
				change.TrainTarget = trim(value);
				inTarget = true;
			}
			else
			{
				string stored;
				if (!trim(value).empty())
				{
					stored = checkedItemName(trim(value), log);
					if (stored.empty())
						return false;
					if (CFile::getExtension(stored) != "sitem")
					{
						log.displayNL("Builder: the hand item must be a .sitem sheet, not '%s'", value.c_str());
						return false;
					}
				}
				change.HasHand = true;
				change.Hand = stored;
			}
			continue;
		}
		if (key == "sheet")
		{
			change.Sheet = checkedSheetName(value, log);
			if (change.Sheet.empty())
				return false;
			change.HasSheet = true;
		}
		else if (key == "mode")
		{
			// the postures the humanoid animation sets have (standing is the absence of the entry)
			const string mode = toUpper(value);
			if (!mode.empty() && mode != "NORMAL" && mode != "STAND" && mode != "SIT" && mode != "REST")
			{
				log.displayNL("Builder: unknown mode '%s' (sit, rest, or empty for standing)", value.c_str());
				return false;
			}
			change.Values.push_back(make_pair(key, mode == "SIT" || mode == "REST" ? mode : string()));
		}
			else if (key == "anims")
		{
			string stored;
			if (!normalizeAnims(value, stored, log))
				return false;
			change.Values.push_back(make_pair(key, stored));
		}
		else if (key == "animwait" || key == "animhold")
		{
			string stored;
			if (!normalizeAnimRange(value, key == "animwait" ? 3600 : 600, key == "animwait" ? "wait" : "hold", stored, log))
				return false;
			change.Values.push_back(make_pair(key, stored));
		}
		else if (key == "ri" || key == "li")
		{
			string stored;
			if (!value.empty())
			{
				stored = checkedItemName(value, log);
				if (stored.empty())
					return false;
			}
			change.Values.push_back(make_pair(key, stored));
		}
		else
		{
			string stored;
			if (!value.empty())
			{
				uint64 val = 0;
				if (value.find_first_not_of("0123456789") != string::npos || !fromString(value, val))
				{
					log.displayNL("Builder: %s must be a decimal number", key.c_str());
					return false;
				}
				stored = NLMISC::toString("%" NL_I64 "x", val);
			}
			change.Values.push_back(make_pair(key, stored));
		}
	}
	return true;
}

void applyLook(CPrimPoint *bot, const CLookChange &change)
{
	if (change.HasSheet)
		setStringProperty(bot, "sheet_client", change.Sheet);
	if (!change.Clear && change.Values.empty())
		return;
	vector<string> &equip = stringArrayProperty(bot, "equipment");
	if (change.Clear)
		clearLookEquip(equip);
	CAnimSpec anim = parseAnimSpec(equipValue(equip, "ANIMS"));
	bool animChanged = false;
	for (uint i = 0; i < change.Values.size(); ++i)
	{
		const string &key = change.Values[i].first;
		if (isAnimKey(key))
		{
			animChanged = true;
			continue;
		}
		setEquip(equip, key == "vpa" ? "VPA" : key == "vpb" ? "VPB" : key == "vpc" ? "VPC" : key == "mode" ? "MODE" : key.c_str(), change.Values[i].second);
	}
	if (animChanged)
	{
		applyAnimChanges(anim, change);
		setEquip(equip, "ANIMS", formatAnimSpec(anim));
	}
	if (equip.empty())
	{
		// an empty array is not worth a property in the file
		IPrimitive *prim = bot;
		IProperty *property = NULL;
		if (prim->getPropertyByName("equipment", property) && property)
			property->Default = true;
	}
}

string fieldText(const string &text);

/// The fields of the "look" line: sheet vpa vpb vpc ri li mode anims animwait animhold train traintarget targetok hand silent
/// (x y: where the bot stands, for the search of the partner among the spawned bots)
string describeLook(CPrimPoint *bot, float x, float y)
{
	string sheet;
	bot->getPropertyByName("sheet_client", sheet);
	vector<string> *equip = NULL;
	bot->getPropertyByName("equipment", equip);
	static const vector<string> none;
	const vector<string> &e = equip ? *equip : none;
	const CAnimSpec anim = parseAnimSpec(equipValue(e, "ANIMS"));
	string train, partner;
	bool silent = false;
	parseTrainEntry(equipValue(e, "TRAIN"), train, partner, silent);
	const bool self = train == "cast_heal" && nlstricmp(partner, "self") == 0;
	const bool partnerOk = !train.empty() && !partner.empty() && (self || trainPartnerExists(bot, x, y, partner));
	return NLMISC::toString("%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%d\t%s\t%d", sheet.c_str(), equipVisualProperty(e, "VPA").c_str(),
		equipVisualProperty(e, "VPB").c_str(), equipVisualProperty(e, "VPC").c_str(), equipValue(e, "ri").c_str(),
		equipValue(e, "li").c_str(), toUpper(equipValue(e, "MODE")).c_str(), anim.List.c_str(), anim.Wait.c_str(), anim.Hold.c_str(),
		fieldText(train).c_str(), fieldText(partner).c_str(), partnerOk ? 1 : 0, equipValue(e, "RI").c_str(), silent && !train.empty() ? 1 : 0);
}

/// Write the edited text of the file of a foreign bot (a copy of the original first, then a temporary file that replaces it)
bool writeForeignText(CForeignBot &foreign, const string &edited, CLog &log)
{
	backupOnce(foreign.Path, log);
	const string temp = foreign.Path + ".builder_tmp";
	if (!writeWholeFile(temp, edited) || !CFile::replaceFile(foreign.Path, temp))
	{
		CFile::deleteFile(temp);
		log.displayNL("Builder: cannot write '%s'", foreign.Path.c_str());
		return false;
	}
	return true;
}

/// Tell the AIS(s) that have the bot (message name, alias, text), and say it in the log
void sendForeignBotText(const char *message, CForeignBot &foreign, const string &text, const char *what, CLog &log)
{
	CMessage msgout(message);
	uint32 alias = foreign.Alias;
	string value = text;
	msgout.serial(alias);
	msgout.serial(value);
	const uint nbAis = CUnifiedNetwork::getInstance()->send("AIS", msgout);
	if (nbAis == 0)
		log.displayNL("Builder: %s saved, but no AIS is connected to change the %s of the bot", foreign.FileName.c_str(), what);
	else
		log.displayNL("Builder: %s saved, %u AIS asked to change the %s of the bot", foreign.FileName.c_str(), nbAis, what);
}

/**
 * Set the animations (normalized list, empty removes them) of a bot of an original file, in place: only its equipment entry
 * 'ANIMS : a,b' changes in the text of the file. Then the AIS that has the bot takes them at once (BUILDER_SET_ANIMS).
 */
bool animsForeignBot(CForeignBot &foreign, const CLookChange &change, CLog &log)
{
	if (botLocked(foreign.Bot, log))
		return false;
	// the entry as it is in the file, with the changes
	CAnimSpec spec;
	{
		vector<string> *equip = NULL;
		foreign.Bot->getPropertyByName("equipment", equip);
		if (equip)
			spec = parseAnimSpec(equipValue(*equip, "ANIMS"));
	}
	applyAnimChanges(spec, change);
	const string anims = formatAnimSpec(spec);
	const string text = readWholeFile(foreign.Path);
	if (text.empty())
	{
		log.displayNL("Builder: cannot read '%s'", foreign.Path.c_str());
		return false;
	}
	string edited = text;
	string error;
	if (!BuilderPrimEdit::setBotEquipInText(edited, CPrimitivesParser::aliasGetDynamicPart(foreign.Alias), "ANIMS", anims, error))
	{
		log.displayNL("Builder: animations not changed, %s in %s", error.c_str(), foreign.FileName.c_str());
		return false;
	}
	if (!writeForeignText(foreign, edited, log))
		return false;
	sendForeignBotText("BUILDER_SET_ANIMS", foreign, anims, "animations", log);
	return true;
}

/**
 * Tell the AIS(s) that have the bot its new training (BUILDER_SET_TRAIN: uint32 alias, string action ("" stops the training),
 * string partner ("" none), string hand item sheet ("" keeps the current one), bool silent (false when the training stops)), and say it in the log
 */
void sendTrain(uint32 alias, const CTrainResult &train, const string &fileName, CLog &log)
{
	CMessage msgout("BUILDER_SET_TRAIN");
	uint32 a = alias;
	string action = train.Remove ? string() : train.Action;
	string partner = train.Remove ? string() : train.Partner;
	string hand = train.Remove ? string() : train.Hand;
	bool silent = !train.Remove && train.Silent;
	msgout.serial(a);
	msgout.serial(action);
	msgout.serial(partner);
	msgout.serial(hand);
	msgout.serial(silent);
	const uint nbAis = CUnifiedNetwork::getInstance()->send("AIS", msgout);
	if (nbAis == 0)
		log.displayNL("Builder: %s saved, but no AIS is connected to change the training of the bot", fileName.c_str());
	else
		log.displayNL("Builder: %s saved, %u AIS asked to change the training of the bot", fileName.c_str(), nbAis);
}

/**
 * Change the training of a bot of an original file, in place: only its equipment entries 'TRAIN : ...' and 'RI : ...' change in
 * the text of the file. Then the AIS that has the bot takes it at once (BUILDER_SET_TRAIN). x y: where the bot stands.
 */
bool trainForeignBot(CForeignBot &foreign, float x, float y, const CLookChange &change, CLog &log)
{
	if (botLocked(foreign.Bot, log))
		return false;
	CTrainResult train;
	if (!resolveTrain(foreign.Bot, x, y, change, train, log))
		return false;
	const string text = readWholeFile(foreign.Path);
	if (text.empty())
	{
		log.displayNL("Builder: cannot read '%s'", foreign.Path.c_str());
		return false;
	}
	string edited = text;
	string error;
	const unsigned int dynamicAlias = CPrimitivesParser::aliasGetDynamicPart(foreign.Alias);
	if (!BuilderPrimEdit::setBotEquipInText(edited, dynamicAlias, "TRAIN", train.Remove ? string() : train.entry(), error)
		|| (!train.Remove && !BuilderPrimEdit::setBotEquipInText(edited, dynamicAlias, "RI", train.Hand, error)))
	{
		log.displayNL("Builder: training not changed, %s in %s", error.c_str(), foreign.FileName.c_str());
		return false;
	}
	if (!writeForeignText(foreign, edited, log))
		return false;
	sendTrain(foreign.Alias, train, foreign.FileName, log);
	return true;
}

/**
 * Rename a bot of an original file, in place: its 'name' property changes in the text of the file. A plain name keeps the
 * $title$ part of the old one (a name with $..$ replaces it). The equipment entry FAUNA_BOT_USE_BOTNAME is added so that a
 * creature sheet that forces its own name on the client does not hide the new one. Then the AIS shows it at once (BUILDER_RENAME_BOT).
 */
bool renameForeignBot(CForeignBot &foreign, const string &requested, CLog &log, bool keepTitle = true)
{
	if (botLocked(foreign.Bot, log))
		return false;
	string name = requested;
	const string old = primName(foreign.Bot);
	const size_t titleStart = old.find('$');
	if (keepTitle && name.find('$') == string::npos && titleStart != string::npos && old[old.size() - 1] == '$')
		name += old.substr(titleStart);
	const string text = readWholeFile(foreign.Path);
	if (text.empty())
	{
		log.displayNL("Builder: cannot read '%s'", foreign.Path.c_str());
		return false;
	}
	string edited = text;
	string error;
	const unsigned int dynamicAlias = CPrimitivesParser::aliasGetDynamicPart(foreign.Alias);
	if (!BuilderPrimEdit::setBotStringInText(edited, dynamicAlias, "name", name, error)
		|| !BuilderPrimEdit::setBotEquipInText(edited, dynamicAlias, "FAUNA_BOT_USE_BOTNAME", "1", error, true))
	{
		log.displayNL("Builder: not renamed, %s in %s", error.c_str(), foreign.FileName.c_str());
		return false;
	}
	if (!writeForeignText(foreign, edited, log))
		return false;
	sendForeignBotText("BUILDER_RENAME_BOT", foreign, name, "name", log);
	return true;
}

/// Chat parameters of a bot (the property is created when missing)
vector<string> &botChat(CPrimPoint *bot);

/// The bots of the file within radius meters of the player (nearest first); false if there is no player (all of them, dist 0)
bool nearBots(CBuilderSession &session, float radius, vector<pair<float, CPrimPoint *> > &found)
{
	CCharacter *c = session.character();
	const float x = c ? c->getX() / 1000.f : 0.f;
	const float y = c ? c->getY() / 1000.f : 0.f;
	vector<CPrimPoint *> all = session.bots();
	for (uint i = 0; i < all.size(); ++i)
	{
		const float dist = c ? sqrtf((all[i]->Point.x - x) * (all[i]->Point.x - x) + (all[i]->Point.y - y) * (all[i]->Point.y - y)) : 0.f;
		if (!c || dist <= radius)
			found.push_back(make_pair(dist, all[i]));
	}
	sort(found.begin(), found.end());
	return c != NULL;
}

/// A bot of an original primitive file that stands near the player
struct COriginalNear
{
	float Dist;
	uint32 Alias;
	string Name, Sheet, File;
	bool operator<(const COriginalNear &o) const { return Dist < o.Dist; }
};

/**
 * The bots of the original primitive files within radius meters of the player, nearest first, at most BuilderMaxOriginalNear.
 * They are found among the creatures that the EGS knows (CreatureManager: every bot that the AIS spawned, scenery objects
 * included) through their alias (CAIAliasTranslator), the same way builderTarget finds the bot of a target; the static part
 * of the alias gives the primitive file. The bots of builder_*.primitive files are not in it (they are the other list), nor are
 * the creatures without alias (dynamic fauna). Nothing without a player (service console).
 */
void nearOriginalBots(CBuilderSession &session, float radius, vector<COriginalNear> &found)
{
	CCharacter *c = session.character();
	if (!c)
		return;
	const float px = c->getX() / 1000.f;
	const float py = c->getY() / 1000.f;
	CLigoConfig &ligo = CPrimitivesParser::getLigoConfig();
	const CAIAliasTranslator *translator = CAIAliasTranslator::getInstance();
	if (!translator)
		return;
	const TMapCreatures &creatures = CreatureManager.getCreature();
	for (TMapCreatures::const_iterator it = creatures.begin(); it != creatures.end(); ++it)
	{
		CCreature *creature = it->second;
		if (!creature)
			continue;
		const float dx = creature->getX() / 1000.f - px;
		const float dy = creature->getY() / 1000.f - py;
		if (fabsf(dx) > radius || fabsf(dy) > radius)
			continue;
		const float dist = sqrtf(dx * dx + dy * dy);
		if (dist > radius)
			continue;
		const TAIAlias alias = translator->getAIAlias(it->first);
		if (alias == CAIAliasTranslator::Invalid)
			continue;
		const string &file = ligo.getFileNameForStaticAlias(CPrimitivesParser::aliasGetStaticPart(alias));
		if (file.empty() || file.compare(0, 8, "builder_") == 0)
			continue;
		COriginalNear n;
		n.Dist = dist;
		n.Alias = alias;
		n.File = file;
		translator->getNPCNameFromAlias(alias, n.Name);
		n.Sheet = creature->getType().toString();
		const string ext = ".creature";
		if (n.Sheet.size() > ext.size() && n.Sheet.compare(n.Sheet.size() - ext.size(), ext.size(), ext) == 0)
			n.Sheet.resize(n.Sheet.size() - ext.size());
		found.push_back(n);
	}
	sort(found.begin(), found.end());
	if (found.size() > BuilderMaxOriginalNear)
		found.resize(BuilderMaxOriginalNear);
}

/// A text for one field of a TAB separated line
string fieldText(const string &text)
{
	string r = text;
	for (uint i = 0; i < r.size(); ++i)
		if (r[i] == '\t' || r[i] == '\n' || r[i] == '\r')
			r[i] = ' ';
	return r;
}

/**
 * Collects what the Builder window of the player that sent a command needs (see the format in the header of this file) and
 * sends it when it is destroyed. It also listens to the log of the command to turn the "Builder: ..." lines into msg lines,
 * so the failures reach the window too. Declare it before the session of the command.
 */
class CBuilderReply : public IDisplayer
{
public:
	CBuilderReply(CLog &log, const vector<string> &args) : _Log(log)
	{
		if (!args.empty() && !args[0].empty() && args[0][0] != '@')
			_Eid = CEntityId(args[0]);
		_Log.addDisplayer(this);
	}

	~CBuilderReply()
	{
		_Log.removeDisplayer(this);
		send();
	}

	/// The bot becomes the selection of the window, with its chat parameters
	void addBot(CPrimPoint *bot, const string &file)
	{
		addBotAt(bot, file, string(), bot->Point.x, bot->Point.y, bot->Point.z, bot->Angle);
	}

	/**
	 * The same for a bot of an original file, at the place where it is (the creature, or the move just made: the window finds
	 * the bot in the world by it) and with the warning that missions or scripts may depend on it, if there is one
	 */
	void addBotAt(CPrimPoint *bot, const string &file, const string &warning, float x, float y, float z, float angle)
	{
		string sheet;
		bot->getPropertyByName("sheet_client", sheet);
		uint32 full = 0;
		CPrimitivesParser::getAlias(bot, full);
		_Text += NLMISC::toString("bot\t%s\t%s\t%s\t%.3f\t%.3f\t%.3f\t%.4f\t%s\t%d\n", botRef(bot).c_str(), primName(bot).c_str(),
			sheet.c_str(), x, y, z, angle, file.c_str(), CBuilderLocks::instance().isBot(full) ? 1 : 0);
		if (!warning.empty())
			_Text += "warn\t" + warning + "\n";
		_Text += "look\t" + describeLook(bot, x, y) + "\n";
		const vector<string> &chat = botChat(bot);
		for (uint i = 0; i < chat.size(); ++i)
			_Text += NLMISC::toString("chat\t%u\t%s\n", i, chat[i].c_str());
	}

	void addGone(const string &alias)
	{
		_Text += "gone\t" + alias + "\n";
	}

	/// The decoration becomes the selection of the window
	void addDecor(const BuilderDecorFile::SEntry &e, const string &region)
	{
		// the fields after the lock flag are the light ones (sheet is "light" for a light)
		_Text += NLMISC::toString("decor\t%u\t%s\t%.3f\t%.3f\t%.3f\t%.2f\t%.2f\t%.2f\t%.3f\t%d\t%s\t%d\t%d\t%d\t%d\t%d\t%.2f\t%.3f\t%s\t%d\n",
			(uint)e.Id, e.IsLight ? "light" : e.Sheet.c_str(), e.X, e.Y, e.Z, e.Yaw, e.Pitch, e.Roll, e.Scale, e.Color, region.c_str(),
			CBuilderLocks::instance().isDecor(e.Id) ? 1 : 0, e.IsLight ? 1 : 0, e.R, e.G, e.B, e.Radius, e.Intensity,
			BuilderDecorFile::flickerName(e.Flicker), e.NightOnly ? 1 : 0);
	}

	void addDecorGone(uint32 id)
	{
		_Text += NLMISC::toString("decorgone\t%u\n", (uint)id);
	}

	void addNear(CBuilderSession &session, float radius = BuilderDefaultRadius)
	{
		vector<pair<float, CPrimPoint *> > found;
		nearBots(session, radius, found);
		vector<COriginalNear> originals;
		nearOriginalBots(session, radius, originals);
		// both lists are sorted by distance: merged
		_Text += "nearbegin\n";
		uint b = 0, o = 0;
		while (b < found.size() || o < originals.size())
		{
			if (o >= originals.size() || (b < found.size() && found[b].first <= originals[o].Dist))
			{
				CPrimPoint *bot = found[b].second;
				string sheet;
				bot->getPropertyByName("sheet_client", sheet);
				uint32 full = 0;
				CPrimitivesParser::getAlias(bot, full);
				_Text += NLMISC::toString("near\t%s\t%s\t%s\t%.1f\t0\t%s\t%d\n", botRef(bot).c_str(), fieldText(primName(bot)).c_str(),
					sheet.c_str(), found[b].first, session.hasFile() ? session.fileName().c_str() : "", CBuilderLocks::instance().isBot(full) ? 1 : 0);
				++b;
			}
			else
			{
				const COriginalNear &n = originals[o++];
				_Text += NLMISC::toString("near\t%s\t%s\t%s\t%.1f\t1\t%s\t%d\n", CPrimitivesParser::aliasToString(n.Alias).c_str(),
					fieldText(n.Name).c_str(), n.Sheet.c_str(), n.Dist, n.File.c_str(), CBuilderLocks::instance().isBot(n.Alias) ? 1 : 0);
			}
		}
	}

protected:
	virtual void doDisplay(const CLog::TDisplayInfo &, const char *message) NL_OVERRIDE
	{
		string line = message ? message : "";
		while (!line.empty() && (line[line.size() - 1] == '\n' || line[line.size() - 1] == '\r'))
			line.resize(line.size() - 1);
		if (line.compare(0, 9, "Builder: ") == 0)
			_Msgs += "msg\t" + line.substr(9) + "\n";
	}

private:
	void send()
	{
		if (_Eid == CEntityId::Unknown)
			return;
		const string text = _Text + _Msgs;
		if (text.empty())
			return;
		CCharacter *character = PlayerManager.getChar(_Eid);
		if (!character || !character->getEnterFlag())
			return;

		CMessage msgout("IMPULSION_ID");
		CEntityId id = _Eid;
		msgout.serial(id);
		CBitMemStream bms;
		if (!GenericMsgManager.pushNameToStream("BUILDER:STATE", bms))
		{
			nlwarning("Builder: msg name BUILDER:STATE not found");
			return;
		}
		string payload = text;
		bms.serial(payload);
		msgout.serialBufferWithSize((uint8 *)bms.buffer(), bms.length());
		CUnifiedNetwork::getInstance()->send(NLNET::TServiceId(_Eid.getDynamicId()), msgout);
	}

	CLog &_Log;
	CEntityId _Eid;
	string _Text;
	string _Msgs;
};

vector<string> &botChat(CPrimPoint *bot)
{
	return stringArrayProperty(bot, "chat_parameters");
}

/// Position and heading of the player, in meters and radians
bool playerPosition(CBuilderSession &session, CLog &log, float &x, float &y, float &z, float &heading)
{
	CCharacter *c = session.character();
	if (!c)
	{
		log.displayNL("Builder: no player here (service console): give x y z heading");
		return false;
	}
	x = c->getX() / 1000.f;
	y = c->getY() / 1000.f;
	z = c->getZ() / 1000.f;
	heading = c->getHeading();
	return true;
}

/**
 * Select a bot of an original file in the Builder window (builderInfo, builderTarget). pos is the place of the creature
 * (meters) if known, the window finds the bot in the world by it. False if there is no such bot (the reason is logged).
 */
bool selectForeignBot(uint32 alias, const float *pos, CLog &log, CBuilderReply &reply)
{
	CForeignBot foreign;
	string error;
	if (!foreign.load(alias, error))
	{
		log.displayNL("Builder: %s", error.c_str());
		return false;
	}
	// no place given: the one of the creature, which can differ from the file (it is what the window finds in the world)
	float found[3];
	if (!pos)
	{
		const CAIAliasTranslator *translator = CAIAliasTranslator::getInstance();
		const CEntityId &eid = translator ? translator->findEntityId(alias) : CEntityId::Unknown;
		CEntityBase *base = eid == CEntityId::Unknown ? NULL : CEntityBaseManager::getEntityBasePtr(eid);
		if (base)
		{
			found[0] = base->getX() / 1000.f;
			found[1] = base->getY() / 1000.f;
			found[2] = base->getZ() / 1000.f;
			pos = found;
		}
	}
	CPrimPoint *bot = foreign.Bot;
	string sheet;
	bot->getPropertyByName("sheet_client", sheet);
	log.displayNL("Builder: %s '%s' %s in %s (not a builder file) at %.1f %.1f %.1f heading %.2f", botRef(bot).c_str(), primName(bot).c_str(),
		sheet.c_str(), foreign.FileName.c_str(), bot->Point.x, bot->Point.y, bot->Point.z, bot->Angle);
	reply.addBotAt(bot, foreign.FileName, foreign.Warning, pos ? pos[0] : bot->Point.x, pos ? pos[1] : bot->Point.y,
		pos ? pos[2] : bot->Point.z, bot->Angle);
	if (!foreign.Warning.empty())
		log.displayNL("Builder: %s", foreign.Warning.c_str());
	return true;
}

} // anonymous namespace

//-----------------------------------------------------------------------------
// for the decorations (builder_decor.cpp)
//-----------------------------------------------------------------------------

string builderRegionOfCharacter(CCharacter *character, string &error)
{
	if (character->getCurrentContinent() == CONTINENT::INDOORS)
		return builderRegionOfInterior(character, error);
	const string region = builderRegionOfContinent(character->getCurrentContinent());
	if (region.empty())
		error = "there is no builder region for this place";
	return region;
}

void builderAllRegions(vector<string> &regions)
{
	for (uint i = 0; i < (uint)CONTINENT::NB_CONTINENTS; ++i)
	{
		const string region = builderRegionOfContinent((CONTINENT::TContinent)i);
		if (!region.empty() && find(regions.begin(), regions.end(), region) == regions.end())
			regions.push_back(region);
	}
	static const char *nations[] = { "fyros", "matis", "tryker", "zorai" };
	for (uint i = 0; i < 4; ++i)
		regions.push_back(string("indoors_") + nations[i]);
}

string builderRegionNamed(const string &name)
{
	return builderRegionByName(name);
}

//-----------------------------------------------------------------------------
// the commands
//-----------------------------------------------------------------------------

NLMISC_COMMAND(builderPlace, "Place a merchant NPC at the position and heading of the player (dev builder tool)",
	"<player eid> <creature sheet> [<name>] [<look key=value>...]")
{
	if (args.size() < 2)
		return false;

	CBuilderReply reply(log, args);
	CBuilderSession session(log);
	if (!session.begin(args))
		return true;

	float x, y, z, heading;
	if (!playerPosition(session, log, x, y, z, heading))
		return true;

	const string sheet = checkedSheetName(args[1], log);
	if (sheet.empty())
		return true;
	const bool hasName = args.size() > 2 && !isLookArg(args[2]);
	const string name = hasName ? args[2] : sheet;
	string error;
	if (!validText(name, error))
	{
		log.displayNL("Builder: bad name: %s", error.c_str());
		return true;
	}
	CLookChange look;
	if (!parseLookArgs(args, hasName ? 3 : 2, look, log))
		return true;

	CPrimPoint *bot = session.addBot(sheet, name, x, y, z, heading);
	applyLook(bot, look);
	if (session.save())
	{
		describeBot(log, session, bot, "Builder: placed ");
		reply.addBot(bot, session.fileName());
		reply.addNear(session);
	}
	return true;
}

NLMISC_COMMAND(builderPlaceAt, "Place a merchant NPC at explicit coordinates, in meters, heading in radians (dev builder tool)",
	"<player eid> <creature sheet> <name> <x> <y> <z> <heading> [<look key=value>...]")
{
	if (args.size() < 7)
		return false;

	CBuilderReply reply(log, args);
	CBuilderSession session(log);
	if (!session.begin(args))
		return true;

	float x, y, z, heading;
	if (!parseFloat(args[3], x) || !parseFloat(args[4], y) || !parseFloat(args[5], z) || !parseFloat(args[6], heading))
	{
		log.displayNL("Builder: x y z heading must be numbers");
		return true;
	}
	const string sheet = checkedSheetName(args[1], log);
	if (sheet.empty())
		return true;
	string error;
	if (!validText(args[2], error))
	{
		log.displayNL("Builder: bad name: %s", error.c_str());
		return true;
	}
	CLookChange look;
	if (!parseLookArgs(args, 7, look, log))
		return true;

	CPrimPoint *bot = session.addBot(sheet, args[2], x, y, z, heading);
	applyLook(bot, look);
	if (session.save())
	{
		describeBot(log, session, bot, "Builder: placed ");
		reply.addBot(bot, session.fileName());
		reply.addNear(session);
	}
	return true;
}

NLMISC_COMMAND(builderMove, "Move a builder NPC, to the position and heading of the player by default (dev builder tool)",
	"<player eid> <bot alias or name> [<x> <y> <z> <heading>]")
{
	if (args.size() != 2 && args.size() != 6)
		return false;

	CBuilderReply reply(log, args);
	CBuilderSession session(log);
	if (!session.begin(args, true))
		return true;

	float x, y, z, heading;
	if (args.size() == 6)
	{
		if (!parseFloat(args[2], x) || !parseFloat(args[3], y) || !parseFloat(args[4], z) || !parseFloat(args[5], heading))
		{
			log.displayNL("Builder: x y z heading must be numbers");
			return true;
		}
	}
	else if (!playerPosition(session, log, x, y, z, heading))
	{
		return true;
	}

	CPrimPoint *bot = session.findBot(args[1], false);
	if (!bot)
	{
		// a bot of another primitive file, given by its alias: moved in place in that file
		const uint32 alias = CPrimitivesParser::aliasFromString(args[1]);
		if (alias == 0)
		{
			session.findBot(args[1]); // says why there is none
			return true;
		}
		CForeignBot foreign;
		string error;
		if (!foreign.load(alias, error))
		{
			log.displayNL("Builder: %s", error.c_str());
			return true;
		}
		if (moveForeignBot(foreign, x, y, z, heading, log))
		{
			describeBotPlace(log, foreign.Bot, foreign.FileName, x, y, z, heading);
			reply.addBotAt(foreign.Bot, foreign.FileName, foreign.Warning, x, y, z, heading);
			if (!foreign.Warning.empty())
				log.displayNL("Builder: %s", foreign.Warning.c_str());
		}
		return true;
	}

	if (botLocked(bot, log))
		return true;
	bot->Point.x = x;
	bot->Point.y = y;
	bot->Point.z = z;
	bot->Angle = heading;
	if (session.save())
	{
		describeBot(log, session, bot, "Builder: moved ");
		reply.addBot(bot, session.fileName());
		reply.addNear(session);
	}
	return true;
}

/// What a duplicate takes from a bot: its look and sheet, its place, and the chat parameters of a builder bot
struct CBotCopy
{
	CBotCopy() : X(0.f), Y(0.f), Z(0.f), Angle(0.f), HasChat(false) {}
	string Name, Sheet;
	float X, Y, Z, Angle;
	vector<string> Look; // the entries of the equipment array that describe the look (not loot...)
	vector<string> Chat;
	bool HasChat;

	void take(CPrimPoint *bot, bool withChat)
	{
		Name = primName(bot);
		bot->getPropertyByName("sheet_client", Sheet);
		X = bot->Point.x;
		Y = bot->Point.y;
		Z = bot->Point.z;
		Angle = bot->Angle;
		vector<string> *equip = NULL;
		if (bot->getPropertyByName("equipment", equip) && equip)
		{
			for (uint i = 0; i < equip->size(); ++i)
			{
				string key, tail;
				if (!splitEquip((*equip)[i], key, tail))
					continue;
				for (uint j = 0; j < sizeof(LookEquipKeys) / sizeof(LookEquipKeys[0]); ++j)
				{
					if (nlstricmp(key, LookEquipKeys[j]) == 0)
					{
						Look.push_back((*equip)[i]);
						break;
					}
				}
			}
		}
		if (withChat)
		{
			HasChat = true;
			Chat = botChat(bot);
		}
	}
};

NLMISC_COMMAND(builderDuplicate, "Copy a NPC (of the builder file or of any original file) as a new builder NPC about 2 m to its right, and select the copy (dev builder tool)",
	"<player eid> [<bot alias or name>]")
{
	if (args.size() != 1 && args.size() != 2)
		return false;

	CBuilderReply reply(log, args);
	CBuilderSession session(log);
	if (!session.begin(args))
		return true;

	// the source: the given bot, or the bot of the target of the player
	string ref;
	if (args.size() == 2)
	{
		ref = args[1];
	}
	else if (session.character() && session.character()->getTarget() != CEntityId::Unknown)
	{
		const TAIAlias alias = CAIAliasTranslator::getInstance()->getAIAlias(session.character()->getTarget());
		if (alias != CAIAliasTranslator::Invalid)
			ref = CPrimitivesParser::aliasToString(alias);
	}
	if (ref.empty())
	{
		log.displayNL("Builder: select an NPC first");
		return true;
	}

	CBotCopy copy;
	CPrimPoint *inFile = session.findBot(ref, false);
	if (inFile)
	{
		copy.take(inFile, true);
	}
	else
	{
		// a bot of an original file: read, copied, and released before the new bot is made (its aliases come from the builder file)
		const uint32 alias = CPrimitivesParser::aliasFromString(ref);
		if (alias == 0)
		{
			session.findBot(ref); // says why there is none
			return true;
		}
		CForeignBot foreign;
		string error;
		if (!foreign.load(alias, error))
		{
			log.displayNL("Builder: %s", error.c_str());
			return true;
		}
		copy.take(foreign.Bot, false);
	}
	string error;
	if (copy.Sheet.empty() || !validText(copy.Name, error))
	{
		log.displayNL("Builder: that bot has no creature sheet or name to copy");
		return true;
	}

	// 2 m to the right of the original (the front is (cos, sin)), same heading
	const float x = copy.X + sinf(copy.Angle) * 2.f;
	const float y = copy.Y - cosf(copy.Angle) * 2.f;
	CPrimPoint *bot = session.addBot(copy.Sheet, copy.Name, x, y, copy.Z, copy.Angle);
	if (!copy.Look.empty())
	{
		vector<string> &equip = stringArrayProperty(bot, "equipment");
		equip.insert(equip.end(), copy.Look.begin(), copy.Look.end());
	}
	if (copy.HasChat && !copy.Chat.empty())
		botChat(bot) = copy.Chat;
	if (session.save())
	{
		describeBot(log, session, bot, "Builder: duplicated as ");
		reply.addBot(bot, session.fileName());
		reply.addNear(session);
	}
	return true;
}

NLMISC_COMMAND(builderDelete, "Delete a builder NPC (dev builder tool)", "<player eid> <bot alias or name>")
{
	if (args.size() != 2)
		return false;

	CBuilderReply reply(log, args);
	CBuilderSession session(log);
	if (!session.begin(args, true))
		return true;
	CPrimPoint *bot = session.findBot(args[1], false);
	if (!bot)
	{
		// a bot of another primitive file: cut out of that file
		const uint32 alias = CPrimitivesParser::aliasFromString(args[1]);
		if (alias == 0)
		{
			session.findBot(args[1]); // says why there is none
			return true;
		}
		CForeignBot foreign;
		string error;
		if (!foreign.load(alias, error))
		{
			log.displayNL("Builder: %s", error.c_str());
			return true;
		}
		const string what = botRef(foreign.Bot) + " '" + primName(foreign.Bot) + "' of " + foreign.FileName;
		const string aliasText = botRef(foreign.Bot);
		if (deleteForeignBot(foreign, log))
		{
			log.displayNL("Builder: deleted %s", what.c_str());
			reply.addGone(aliasText);
		}
		return true;
	}

	if (botLocked(bot, log))
		return true;
	const string what = botRef(bot) + " '" + primName(bot) + "'";
	const string alias = botRef(bot);
	session.removeBot(bot);
	if (session.save())
	{
		log.displayNL("Builder: deleted %s", what.c_str());
		reply.addGone(alias);
		reply.addNear(session);
	}
	return true;
}

NLMISC_COMMAND(builderName, "Rename a builder NPC (dev builder tool)", "<player eid> <bot alias or name> <name>")
{
	if (args.size() < 3)
		return false;

	CBuilderReply reply(log, args);
	CBuilderSession session(log);
	if (!session.begin(args, true))
		return true;
	CPrimPoint *bot = session.findBot(args[1], false);
	const string name = joinArgs(args, 2);
	string error;
	if (!bot)
	{
		// a bot of another primitive file: renamed in place in that file
		const uint32 alias = CPrimitivesParser::aliasFromString(args[1]);
		if (alias == 0)
		{
			session.findBot(args[1]); // says why there is none
			return true;
		}
		if (!validText(name, error))
		{
			log.displayNL("Builder: bad name: %s", error.c_str());
			return true;
		}
		CForeignBot foreign;
		if (!foreign.load(alias, error))
		{
			log.displayNL("Builder: %s", error.c_str());
			return true;
		}
		if (renameForeignBot(foreign, name, log))
		{
			log.displayNL("Builder: renamed %s '%s' in %s (not a builder file)", botRef(foreign.Bot).c_str(), primName(foreign.Bot).c_str(), foreign.FileName.c_str());
			selectForeignBot(alias, NULL, log, reply); // reads the file again: the window shows the new name
		}
		return true;
	}

	if (botLocked(bot, log))
		return true;
	if (!validText(name, error))
	{
		log.displayNL("Builder: bad name: %s", error.c_str());
		return true;
	}

	IPrimitive *group = session.soleGroup(bot);
	if (group)
		setStringProperty(group, "name", name);
	setStringProperty(bot, "name", name);
	if (session.save())
	{
		describeBot(log, session, bot, "Builder: renamed ");
		reply.addBot(bot, session.fileName());
		reply.addNear(session);
	}
	return true;
}

/// The name with its $title$ part replaced by $title$ (no title part at all when title is empty); the base name is what is before the first '$'
string nameWithTitle(const string &old, const string &title)
{
	string base = old.substr(0, old.find('$'));
	while (!base.empty() && base[base.size() - 1] == ' ')
		base.erase(base.size() - 1);
	return title.empty() ? base : base + "$" + title + "$";
}

/**
 * The title of a bot is the $id$ part of its name. The EGS cannot see the title words of the client (title_words_*.txt), so any id
 * of letters, digits and '_' is accepted here (the client shows an unknown id as <NotExist:id>; its Builder window only offers the
 * known ids). "none" removes the title part: the name has no '$' any more.
 */
NLMISC_COMMAND(builderTitle, "Change or remove the title of a builder or original NPC (dev builder tool)", "<player eid> <bot alias or name> <title id | none>")
{
	if (args.size() != 3)
		return false;

	string title = args[2];
	if (NLMISC::toLowerAscii(title) == "none")
		title.clear();
	else
	{
		bool ok = title.size() <= 100;
		for (uint i = 0; ok && i < title.size(); ++i)
			ok = (title[i] >= 'a' && title[i] <= 'z') || (title[i] >= 'A' && title[i] <= 'Z') || (title[i] >= '0' && title[i] <= '9') || title[i] == '_';
		if (!ok)
		{
			log.displayNL("Builder: bad title id '%s' (letters, digits and _ only, or none)", title.c_str());
			return true;
		}
	}

	CBuilderReply reply(log, args);
	CBuilderSession session(log);
	if (!session.begin(args, true))
		return true;
	CPrimPoint *bot = session.findBot(args[1], false);
	if (!bot)
	{
		// a bot of another primitive file: changed in place in that file
		const uint32 alias = CPrimitivesParser::aliasFromString(args[1]);
		if (alias == 0)
		{
			session.findBot(args[1]); // says why there is none
			return true;
		}
		string error;
		CForeignBot foreign;
		if (!foreign.load(alias, error))
		{
			log.displayNL("Builder: %s", error.c_str());
			return true;
		}
		const string name = nameWithTitle(primName(foreign.Bot), title);
		if (name.empty())
		{
			log.displayNL("Builder: the bot has no name");
			return true;
		}
		if (renameForeignBot(foreign, name, log, false))
		{
			log.displayNL("Builder: title of %s set to '%s' in %s (not a builder file)", botRef(foreign.Bot).c_str(), title.c_str(), foreign.FileName.c_str());
			selectForeignBot(alias, NULL, log, reply);
		}
		return true;
	}

	if (botLocked(bot, log))
		return true;
	const string name = nameWithTitle(primName(bot), title);
	if (name.empty())
	{
		log.displayNL("Builder: the bot has no name");
		return true;
	}
	IPrimitive *group = session.soleGroup(bot);
	if (group)
		setStringProperty(group, "name", name);
	setStringProperty(bot, "name", name);
	if (session.save())
	{
		describeBot(log, session, bot, "Builder: title changed ");
		reply.addBot(bot, session.fileName());
		reply.addNear(session);
	}
	return true;
}

NLMISC_COMMAND(builderSheet, "Change the creature sheet of a builder NPC (dev builder tool)",
	"<player eid> <bot alias or name> <creature sheet>")
{
	if (args.size() != 3)
		return false;

	CBuilderReply reply(log, args);
	CBuilderSession session(log);
	if (!session.begin(args))
		return true;
	CPrimPoint *bot = session.findBot(args[1]);
	if (!bot)
		return true;
	if (botLocked(bot, log))
		return true;
	const string sheet = checkedSheetName(args[2], log);
	if (sheet.empty())
		return true;

	setStringProperty(bot, "sheet_client", sheet);
	if (session.save())
	{
		describeBot(log, session, bot, "Builder: changed ");
		reply.addBot(bot, session.fileName());
		reply.addNear(session);
	}
	return true;
}

/**
 * The change of a bot (args[1]) with the look arguments from args[2] on: the work of builderLook and builderTrainPartner. The bot is
 * a builder bot, or one of an original file (only its animations and training can change there, in place in its file).
 */
static void runBuilderLook(CLog &log, const vector<string> &args, CBuilderReply &reply, CBuilderSession &session)
{
	CPrimPoint *bot = session.findBot(args[1], false);
	if (!bot)
	{
		// a bot of another primitive file: only its animations and training can be changed, in place in that file
		const uint32 alias = CPrimitivesParser::aliasFromString(args[1]);
		if (alias == 0)
		{
			session.findBot(args[1]); // says why there is none
			return;
		}
		CLookChange look;
		if (!parseLookArgs(args, 2, look, log, true))
			return;
		bool onlyAnims = !look.Clear && !look.HasSheet;
		for (uint i = 0; i < look.Values.size(); ++i)
			onlyAnims = onlyAnims && isAnimKey(look.Values[i].first);
		const bool hasTrain = look.HasTrain || look.HasTrainTarget || look.HasHand || look.HasSilent;
		if (!onlyAnims || (look.Values.empty() && !hasTrain))
		{
			log.displayNL("Builder: bots of other files can only have their animations (anims= animwait= animhold=) and training (train= traintarget= hand= trainsilent=) changed, not the rest of their look");
			return;
		}
		CForeignBot foreign;
		string error;
		if (!foreign.load(alias, error))
		{
			log.displayNL("Builder: %s", error.c_str());
			return;
		}
		// where the bot stands (the partner is searched around it): the creature, else the file
		float x = foreign.Bot->Point.x, y = foreign.Bot->Point.y;
		{
			const CAIAliasTranslator *translator = CAIAliasTranslator::getInstance();
			const CEntityId &eid = translator ? translator->findEntityId(alias) : CEntityId::Unknown;
			CEntityBase *base = eid == CEntityId::Unknown ? NULL : CEntityBaseManager::getEntityBasePtr(eid);
			if (base)
			{
				x = base->getX() / 1000.f;
				y = base->getY() / 1000.f;
			}
		}
		// everything is checked before the file is written
		if (hasTrain)
		{
			CTrainResult checked;
			if (botLocked(foreign.Bot, log) || !resolveTrain(foreign.Bot, x, y, look, checked, log))
				return;
		}
		bool done = true;
		if (!look.Values.empty())
			done = animsForeignBot(foreign, look, log);
		if (done && hasTrain)
			done = trainForeignBot(foreign, x, y, look, log);
		if (done)
		{
			log.displayNL("Builder: %s of %s '%s' in %s changed", hasTrain ? "training" : "animations", botRef(foreign.Bot).c_str(),
				primName(foreign.Bot).c_str(), foreign.FileName.c_str());
			selectForeignBot(alias, NULL, log, reply); // reads the file again: the window shows the new look
		}
		return;
	}
	if (botLocked(bot, log))
		return;
	CLookChange look;
	if (!parseLookArgs(args, 2, look, log, true))
		return;
	const bool hasTrain = look.HasTrain || look.HasTrainTarget || look.HasHand || look.HasSilent;
	CTrainResult train;
	if (hasTrain && !resolveTrain(bot, bot->Point.x, bot->Point.y, look, train, log))
		return;

	applyLook(bot, look);
	if (hasTrain)
		applyTrain(bot, train);
	if (session.save())
	{
		describeBot(log, session, bot, "Builder: changed look of ");
		reply.addBot(bot, session.fileName());
		reply.addNear(session);
		if (hasTrain)
		{
			uint32 alias = 0;
			CPrimitivesParser::getAlias(bot, alias);
			sendTrain(alias, train, session.fileName(), log);
		}
	}
}

NLMISC_COMMAND(builderLook, "Change the look of a builder NPC (dev builder tool): sheet=<creature sheet> vpa=<n> vpb=<n> vpc=<n> "
	"(decimal visual properties) ri=<item sheet> li=<item sheet> mode=<sit|rest> anims=<eat,rest,alert,hungry,sit> (empty value removes, empty mode is standing) clear (removes the look entries first); "
	"training (also for the NPCs of original files): train=<cast_off|cast_heal|craft|repair|forage|melee> (empty stops it) traintarget=<partner bot name> hand=<item sheet> (empty: the default of the action) trainsilent=<0|1> (no spell/weapon sounds, needs a training)",
	"<player eid> <bot alias or name> <key>=<value>...")
{
	if (args.size() < 3)
		return false;

	CBuilderReply reply(log, args);
	CBuilderSession session(log);
	if (!session.begin(args, true))
		return true;
	runBuilderLook(log, args, reply, session);
	return true;
}

NLMISC_COMMAND(builderTrainPartner, "Make the NPC under the cursor of the player the training partner of a NPC (dev builder tool); more look arguments (train= hand=) can follow",
	"<player eid> <bot alias or name> <dataset index> <x> <y> <z> [<key>=<value>...]")
{
	if (args.size() < 6)
		return false;

	CBuilderReply reply(log, args);
	CBuilderSession session(log);
	if (!session.begin(args, true))
		return true;
	CCharacter *c = session.character();
	if (!c)
		return true;
	uint32 index = 0;
	float cx, cy, cz;
	if (!fromString(args[2], index) || !parseFloat(args[3], cx) || !parseFloat(args[4], cy) || !parseFloat(args[5], cz))
	{
		log.displayNL("Builder: bad entity");
		return true;
	}
	const TDataSetRow row = TDataSetRow::createFromRawIndex(index);
	const CEntityId id = TheDataset.isAccessible(row) ? TheDataset.getEntityId(row) : CEntityId::Unknown;
	CEntityBase *named = id == CEntityId::Unknown ? NULL : CEntityBaseManager::getEntityBasePtr(id);
	if (!named)
	{
		log.displayNL("Builder: that entity is not known to the server (row %u)", index);
		return true;
	}
	// it must stand near where the client says (see builderTarget)
	const float dx = named->getX() / 1000.f - cx, dy = named->getY() / 1000.f - cy;
	if (dx * dx + dy * dy > 10.f * 10.f)
	{
		log.displayNL("Builder: that entity has moved: '%s' is at %.1f %.1f on the server, the client shows it at %.1f %.1f",
			named->getName().toUtf8().c_str(), named->getX() / 1000.f, named->getY() / 1000.f, cx, cy);
		return true;
	}
	const TAIAlias alias = CAIAliasTranslator::getInstance()->getAIAlias(id);
	if (alias == CAIAliasTranslator::Invalid)
	{
		log.displayNL("Builder: that is not a bot of a primitive file, it cannot be a partner");
		return true;
	}
	if (alias == CPrimitivesParser::aliasFromString(args[1]))
	{
		log.displayNL("Builder: a NPC cannot be its own partner");
		return true;
	}
	// its full name as written in the primitive (the bot of the builder file, or of an original file)
	string name;
	CPrimPoint *inFile = session.findBotByAlias(alias);
	if (inFile)
	{
		name = primName(inFile);
	}
	else
	{
		CForeignBot foreign;
		string error;
		if (!foreign.load(alias, error))
		{
			log.displayNL("Builder: the partner cannot be read: %s", error.c_str());
			return true;
		}
		name = primName(foreign.Bot);
	}
	vector<string> look;
	look.push_back(args[0]);
	look.push_back(args[1]);
	for (uint i = 6; i < args.size(); ++i)
		look.push_back(args[i]);
	look.push_back("traintarget=" + name);
	runBuilderLook(log, look, reply, session);
	return true;
}

NLMISC_COMMAND(builderChat, "Edit the chat parameters (shop, items, sale, altar...) of a builder NPC (dev builder tool): "
	"list | set <index> <text> | add <text> | del <index> | clear (index from 0)",
	"<player eid> <bot alias or name> <op> [<value...>]")
{
	if (args.size() < 3)
		return false;

	CBuilderReply reply(log, args);
	CBuilderSession session(log);
	if (!session.begin(args))
		return true;
	CPrimPoint *bot = session.findBot(args[1]);
	if (!bot)
		return true;

	const string op = toLower(args[2]);
	if (op != "list" && botLocked(bot, log))
		return true;
	vector<string> &chat = stringArrayProperty(bot, "chat_parameters");
	const string text = joinArgs(args, 3);
	string error;

	if (op == "list")
	{
		describeBot(log, session, bot, "Builder: ");
		for (uint i = 0; i < chat.size(); ++i)
			log.displayNL("  [%u] %s", i, chat[i].c_str());
		if (chat.empty())
			log.displayNL("  (no chat parameter)");
		reply.addBot(bot, session.fileName());
		return true;
	}
	else if (op == "add")
	{
		if (!validText(text, error))
		{
			log.displayNL("Builder: bad text: %s", error.c_str());
			return true;
		}
		chat.push_back(text);
	}
	else if (op == "set" || op == "del")
	{
		uint index = 0;
		if (args.size() < 4 || !fromString(args[3], index) || index >= chat.size())
		{
			log.displayNL("Builder: the index must be 0..%d (see builderChat <bot> list)", (int)chat.size() - 1);
			return true;
		}
		if (op == "set")
		{
			const string value = joinArgs(args, 4);
			if (!validText(value, error))
			{
				log.displayNL("Builder: bad text: %s", error.c_str());
				return true;
			}
			chat[index] = value;
		}
		else
		{
			chat.erase(chat.begin() + index);
		}
	}
	else if (op == "clear")
	{
		chat.clear();
	}
	else
	{
		return false;
	}

	if (session.save())
	{
		describeBot(log, session, bot, "Builder: ");
		for (uint i = 0; i < chat.size(); ++i)
			log.displayNL("  [%u] %s", i, chat[i].c_str());
		reply.addBot(bot, session.fileName());
	}
	return true;
}

NLMISC_COMMAND(builderInfo, "Show a builder NPC and its chat parameters, and select it in the Builder window (dev builder tool)",
	"<player eid> <bot alias or name>")
{
	if (args.size() != 2)
		return false;

	CBuilderReply reply(log, args);
	CBuilderSession session(log);
	if (!session.begin(args, true))
		return true;
	CPrimPoint *bot = session.findBot(args[1], false);
	if (!bot)
	{
		// a bot of another primitive file
		const uint32 alias = CPrimitivesParser::aliasFromString(args[1]);
		if (alias != 0)
			selectForeignBot(alias, NULL, log, reply);
		else
			session.findBot(args[1]); // says why there is none
		return true;
	}

	describeBot(log, session, bot, "Builder: ");
	const vector<string> &chat = botChat(bot);
	for (uint i = 0; i < chat.size(); ++i)
		log.displayNL("  [%u] %s", i, chat[i].c_str());
	reply.addBot(bot, session.fileName());
	return true;
}

NLMISC_COMMAND(builderTarget, "Select the builder NPC that the player targets, or the one with that dataset index (checked against its place) in the Builder window (dev builder tool)",
	"<player eid> [<dataset index> <x> <y> <z>]")
{
	if (args.size() != 1 && args.size() != 5)
		return false;

	CBuilderReply reply(log, args);
	CBuilderSession session(log);
	if (!session.begin(args, true))
		return true;
	CCharacter *c = session.character();
	if (!c)
		return true;
	// the entity: the one the client names (a prop cannot be the target of the player), else the target of the player
	CEntityId targetId = c->getTarget();
	if (args.size() == 5)
	{
		uint32 index = 0;
		float cx, cy, cz;
		if (!fromString(args[1], index) || !parseFloat(args[2], cx) || !parseFloat(args[3], cy) || !parseFloat(args[4], cz))
		{
			log.displayNL("Builder: bad entity");
			return true;
		}
		const TDataSetRow row = TDataSetRow::createFromRawIndex(index);
		targetId = TheDataset.isAccessible(row) ? TheDataset.getEntityId(row) : CEntityId::Unknown;
		CEntityBase *named = targetId == CEntityId::Unknown ? NULL : CEntityBaseManager::getEntityBasePtr(targetId);
		// it must stand near where the client says (the index is the client's, the place proves it is the same entity). The
		// client may show a bot a few meters from its server position (an action animation that moves it, e.g. the training
		// NPCs' foraging), so 10 m are allowed
		if (!named)
		{
			log.displayNL("Builder: that entity is not known to the server (row %u)", index);
			return true;
		}
		const float dx = named->getX() / 1000.f - cx, dy = named->getY() / 1000.f - cy;
		if (dx * dx + dy * dy > 10.f * 10.f)
		{
			log.displayNL("Builder: that entity has moved: '%s' is at %.1f %.1f on the server, the client shows it at %.1f %.1f",
				named->getName().toUtf8().c_str(), named->getX() / 1000.f, named->getY() / 1000.f, cx, cy);
			return true;
		}
	}
	CEntityBase *target = targetId == CEntityId::Unknown ? NULL : CEntityBaseManager::getEntityBasePtr(targetId);
	if (!target)
	{
		log.displayNL("Builder: no target, click an NPC first");
		return true;
	}

	// the bot of the target is known by its alias: in the builder file, or in any other primitive file
	const float tx = target->getX() / 1000.f;
	const float ty = target->getY() / 1000.f;
	const float tz = target->getZ() / 1000.f;
	const TAIAlias targetAlias = CAIAliasTranslator::getInstance()->getAIAlias(targetId);
	if (targetAlias != CAIAliasTranslator::Invalid)
	{
		CPrimPoint *inFile = session.findBotByAlias(targetAlias);
		if (inFile)
		{
			describeBot(log, session, inFile, "Builder: ");
			reply.addBot(inFile, session.fileName());
			return true;
		}
		const float pos[3] = { tx, ty, tz };
		if (selectForeignBot(targetAlias, pos, log, reply))
			return true;
		// not a bot of a primitive file that can be read: nothing else to try, unless a builder bot stands there (below)
	}
	if (!session.hasFile())
	{
		log.displayNL("Builder: the target is not an NPC of a primitive file");
		return true;
	}

	// the bot of the builder file that stands where the target stands
	vector<CPrimPoint *> all = session.bots();
	CPrimPoint *best = NULL;
	float bestDist = 4.f; // meters
	for (uint i = 0; i < all.size(); ++i)
	{
		const float d = sqrtf((all[i]->Point.x - tx) * (all[i]->Point.x - tx) + (all[i]->Point.y - ty) * (all[i]->Point.y - ty));
		if (d <= bestDist)
		{
			bestDist = d;
			best = all[i];
		}
	}
	if (!best)
	{
		log.displayNL("Builder: the target is not a builder NPC of %s", session.fileName().c_str());
		return true;
	}
	describeBot(log, session, best, "Builder: ");
	reply.addBot(best, session.fileName());
	return true;
}

NLMISC_COMMAND(builderList, "List the builder NPCs of the continent near the player (dev builder tool)",
	"<player eid> [<radius in meters, default 50>]")
{
	if (args.size() < 1 || args.size() > 2)
		return false;

	CBuilderReply reply(log, args);
	CBuilderSession session(log);
	if (!session.begin(args))
		return true;

	float radius = BuilderDefaultRadius;
	if (args.size() == 2 && !parseFloat(args[1], radius))
	{
		log.displayNL("Builder: the radius must be a number");
		return true;
	}

	// nearest first
	vector<pair<float, CPrimPoint *> > found;
	const bool hasPosition = nearBots(session, radius, found);

	log.displayNL("Builder: %u bots in builder_%s.primitive%s", (uint)found.size(), session.region().c_str(),
		hasPosition ? NLMISC::toString(" within %.0f m", radius).c_str() : "");
	for (uint i = 0; i < found.size(); ++i)
	{
		string sheet;
		found[i].second->getPropertyByName("sheet_client", sheet);
		if (hasPosition)
			log.displayNL("  %s '%s' %s %.1f m", botRef(found[i].second).c_str(), primName(found[i].second).c_str(), sheet.c_str(), found[i].first);
		else
			log.displayNL("  %s '%s' %s", botRef(found[i].second).c_str(), primName(found[i].second).c_str(), sheet.c_str());
	}
	if (hasPosition)
	{
		vector<COriginalNear> originals;
		nearOriginalBots(session, radius, originals);
		log.displayNL("Builder: %u bots of the original files within %.0f m", (uint)originals.size(), radius);
		for (uint i = 0; i < originals.size() && i < 20; ++i)
			log.displayNL("  %s '%s' %s %.1f m (%s)", CPrimitivesParser::aliasToString(originals[i].Alias).c_str(), originals[i].Name.c_str(),
				originals[i].Sheet.c_str(), originals[i].Dist, originals[i].File.c_str());
	}
	reply.addNear(session, radius);
	return true;
}


//-----------------------------------------------------------------------------
// the decorations: item models placed in the world, see builder_decor.h
//-----------------------------------------------------------------------------

namespace
{

/// The most decorations of one region
const uint32 DecorMaxPerRegion = 5000;

/// The item sheet of a decoration, lower case with .sitem, empty (and the reason in the log) if it is not an item sheet
string checkedDecorSheet(const string &arg, CLog &log)
{
	string sheet = toLower(arg);
	if (CFile::getExtension(sheet).empty())
		sheet += ".sitem";
	if (CFile::getExtension(sheet) != "sitem" || CSheetId(sheet) == CSheetId::Unknown)
	{
		log.displayNL("Builder: unknown item sheet '%s'", arg.c_str());
		return string();
	}
	return sheet;
}

bool parseDecorNumber(const string &text, const char *what, float lo, float hi, float &value, CLog &log)
{
	if (!parseFloat(text, value) || value < lo || value > hi)
	{
		log.displayNL("Builder: bad %s '%s' (%g to %g)", what, text.c_str(), lo, hi);
		return false;
	}
	return true;
}

/// Read the 6 numbers x y z yaw pitch roll from args[first...] (pitch and roll optional with allowShort) and the optional scale and color after them
bool parseDecorPose(const vector<string> &args, uint first, uint nbRequired, BuilderDecorFile::SEntry &e, CLog &log)
{
	float *fields[8] = { &e.X, &e.Y, &e.Z, &e.Yaw, &e.Pitch, &e.Roll, &e.Scale, NULL };
	static const char *names[7] = { "x", "y", "z", "yaw", "pitch", "roll", "scale" };
	for (uint i = 0; i < 7 && first + i < args.size(); ++i)
	{
		float lo = -1e6f, hi = 1e6f;
		if (i >= 3 && i <= 5)
			lo = -100000.f, hi = 100000.f;
		else if (i == 6)
			lo = 0.01f, hi = 100.f;
		if (!parseDecorNumber(args[first + i], names[i], lo, hi, *fields[i], log))
			return false;
	}
	if (args.size() < first + nbRequired)
	{
		log.displayNL("Builder: missing arguments");
		return false;
	}
	if (first + 7 < args.size())
	{
		float color = 0.f;
		if (!parseDecorNumber(args[first + 7], "color", -1.f, 7.f, color, log))
			return false;
		e.Color = (int)color;
	}
	return true;
}

/// The decoration of an id, that must be one of the region of the session; reports the reason otherwise
const BuilderDecorFile::SEntry *findDecorInRegion(CBuilderSession &session, const string &arg, CLog &log)
{
	uint32 id = 0;
	if (!fromString(arg, id) || id == 0)
	{
		log.displayNL("Builder: bad decoration id '%s'", arg.c_str());
		return NULL;
	}
	string region;
	const BuilderDecorFile::SEntry *e = CDecorManager::instance().find(id, region);
	if (!e)
	{
		log.displayNL("Builder: no decoration %u", (uint)id);
		return NULL;
	}
	if (region != session.region())
	{
		log.displayNL("Builder: decoration %u is in the region %s, not %s", (uint)id, region.c_str(), session.region().c_str());
		return NULL;
	}
	return e;
}

void describeDecor(CLog &log, const BuilderDecorFile::SEntry &e, const char *prefix)
{
	if (e.IsLight)
	{
		log.displayNL("%slight %u at %.2f %.2f %.2f colour %d %d %d radius %.1f intensity %.2f flicker %s night only %d", prefix, (uint)e.Id, e.X, e.Y,
			e.Z, e.R, e.G, e.B, e.Radius, e.Intensity, BuilderDecorFile::flickerName(e.Flicker), e.NightOnly ? 1 : 0);
		return;
	}
	log.displayNL("%sdecoration %u %s at %.2f %.2f %.2f yaw %.1f pitch %.1f roll %.1f scale %.2f color %d", prefix, (uint)e.Id, e.Sheet.c_str(), e.X,
		e.Y, e.Z, e.Yaw, e.Pitch, e.Roll, e.Scale, e.Color);
}

} // anonymous namespace

NLMISC_COMMAND(builderDecorAdd, "Place a decoration (a static item model, shown to all players) in the world (dev builder tool)",
	"<player eid> <item sheet> <x> <y> <z> <yaw degrees> [<pitch> <roll> <scale> <color -1..7>]")
{
	if (args.size() < 6 || args.size() > 10)
		return false;

	CBuilderReply reply(log, args);
	CBuilderSession session(log);
	if (!session.beginDecor(args))
		return true;

	BuilderDecorFile::SEntry e;
	e.Sheet = checkedDecorSheet(args[1], log);
	if (e.Sheet.empty() || !parseDecorPose(args, 2, 4, e, log))
		return true;
	CDecorManager &manager = CDecorManager::instance();
	if (manager.count(session.region()) >= DecorMaxPerRegion)
	{
		log.displayNL("Builder: %s has %u decorations already", session.region().c_str(), (uint)DecorMaxPerRegion);
		return true;
	}
	string error;
	if (!manager.add(session.region(), e, error))
	{
		log.displayNL("Builder: %s", error.c_str());
		return true;
	}
	describeDecor(log, e, "Builder: placed ");
	reply.addDecor(e, session.region());
	return true;
}

/// Read r g b radius intensity flicker [night] from args[first...] into a light
bool parseLightParams(const vector<string> &args, uint first, BuilderDecorFile::SEntry &e, CLog &log)
{
	if (args.size() < first + 6 || args.size() > first + 7)
	{
		log.displayNL("Builder: expected r g b radius intensity flicker [night]");
		return false;
	}
	float r, g, b, night = 1.f;
	if (!parseDecorNumber(args[first], "red", 0.f, 255.f, r, log) || !parseDecorNumber(args[first + 1], "green", 0.f, 255.f, g, log)
		|| !parseDecorNumber(args[first + 2], "blue", 0.f, 255.f, b, log) || !parseDecorNumber(args[first + 3], "radius", 1.f, 30.f, e.Radius, log)
		|| !parseDecorNumber(args[first + 4], "intensity", 0.f, 4.f, e.Intensity, log))
		return false;
	const int flicker = BuilderDecorFile::flickerFromName(toLower(args[first + 5]));
	if (flicker < 0)
	{
		log.displayNL("Builder: bad flicker '%s' (none, candle or fire)", args[first + 5].c_str());
		return false;
	}
	if (args.size() > first + 6 && !parseDecorNumber(args[first + 6], "night only", 0.f, 1.f, night, log))
		return false;
	e.R = (int)(r + 0.5f);
	e.G = (int)(g + 0.5f);
	e.B = (int)(b + 0.5f);
	e.Flicker = flicker;
	e.NightOnly = night >= 0.5f;
	return true;
}

NLMISC_COMMAND(builderDecorAddLight, "Place a point light (a decoration that lights the ground, buildings and characters) in the world (dev builder tool)",
	"<player eid> <x> <y> <z> [<r> <g> <b> <radius m 1..30> <intensity 0..4> <flicker none|candle|fire> [<night only 0|1>]]")
{
	if (args.size() != 4 && args.size() != 10 && args.size() != 11)
		return false;

	CBuilderReply reply(log, args);
	CBuilderSession session(log);
	if (!session.beginDecor(args))
		return true;

	BuilderDecorFile::SEntry e;
	e.IsLight = true;
	float *pos[3] = { &e.X, &e.Y, &e.Z };
	static const char *names[3] = { "x", "y", "z" };
	for (uint i = 0; i < 3; ++i)
		if (!parseDecorNumber(args[1 + i], names[i], -1e6f, 1e6f, *pos[i], log))
			return true;
	if (args.size() > 4 && !parseLightParams(args, 4, e, log))
		return true;
	CDecorManager &manager = CDecorManager::instance();
	if (manager.count(session.region()) >= DecorMaxPerRegion)
	{
		log.displayNL("Builder: %s has %u decorations already", session.region().c_str(), (uint)DecorMaxPerRegion);
		return true;
	}
	string error;
	if (!manager.add(session.region(), e, error))
	{
		log.displayNL("Builder: %s", error.c_str());
		return true;
	}
	describeDecor(log, e, "Builder: placed ");
	reply.addDecor(e, session.region());
	return true;
}

NLMISC_COMMAND(builderDecorLight, "Change the colour, radius, intensity, flicker and night flag of a light (dev builder tool)",
	"<player eid> <id> <r> <g> <b> <radius m 1..30> <intensity 0..4> <flicker none|candle|fire> [<night only 0|1>]")
{
	if (args.size() != 8 && args.size() != 9)
		return false;

	CBuilderReply reply(log, args);
	CBuilderSession session(log);
	if (!session.beginDecor(args))
		return true;
	const BuilderDecorFile::SEntry *found = findDecorInRegion(session, args[1], log);
	if (!found)
		return true;
	if (!found->IsLight)
	{
		log.displayNL("Builder: decoration %u is not a light", (uint)found->Id);
		return true;
	}
	if (CBuilderLocks::instance().isDecor(found->Id))
	{
		logLocked(log, "decoration " + NLMISC::toString("%u", (uint)found->Id));
		reply.addDecor(*found, session.region());
		return true;
	}
	BuilderDecorFile::SEntry e = *found;
	if (!parseLightParams(args, 2, e, log))
		return true;
	string error;
	if (!CDecorManager::instance().update(e, error))
	{
		log.displayNL("Builder: %s", error.c_str());
		return true;
	}
	describeDecor(log, e, "Builder: changed ");
	reply.addDecor(e, session.region());
	return true;
}

NLMISC_COMMAND(builderDecorMove, "Move, turn, tilt or scale a decoration (dev builder tool)",
	"<player eid> <id> <x> <y> <z> <yaw degrees> <pitch> <roll> [<scale> <color -1..7>]")
{
	if (args.size() < 8 || args.size() > 10)
		return false;

	CBuilderReply reply(log, args);
	CBuilderSession session(log);
	if (!session.beginDecor(args))
		return true;
	const BuilderDecorFile::SEntry *found = findDecorInRegion(session, args[1], log);
	if (!found)
		return true;
	if (CBuilderLocks::instance().isDecor(found->Id))
	{
		logLocked(log, "decoration " + NLMISC::toString("%u", (uint)found->Id));
		reply.addDecor(*found, session.region()); // the window learns that it is locked
		return true;
	}
	BuilderDecorFile::SEntry e = *found;
	if (!parseDecorPose(args, 2, 6, e, log))
		return true;
	string error;
	if (!CDecorManager::instance().update(e, error))
	{
		log.displayNL("Builder: %s", error.c_str());
		return true;
	}
	describeDecor(log, e, "Builder: moved ");
	reply.addDecor(e, session.region());
	return true;
}

NLMISC_COMMAND(builderDecorDelete, "Delete a decoration (dev builder tool)", "<player eid> <id>")
{
	if (args.size() != 2)
		return false;

	CBuilderReply reply(log, args);
	CBuilderSession session(log);
	if (!session.beginDecor(args))
		return true;
	const BuilderDecorFile::SEntry *found = findDecorInRegion(session, args[1], log);
	if (!found)
		return true;
	const uint32 id = found->Id;
	if (CBuilderLocks::instance().isDecor(id))
	{
		logLocked(log, "decoration " + NLMISC::toString("%u", (uint)id));
		return true;
	}
	const string what = found->IsLight ? string("light") : found->Sheet;
	string error;
	if (!CDecorManager::instance().remove(id, error))
	{
		log.displayNL("Builder: %s", error.c_str());
		return true;
	}
	log.displayNL("Builder: deleted decoration %u %s", (uint)id, what.c_str());
	reply.addDecorGone(id);
	return true;
}

NLMISC_COMMAND(builderDecorInfo, "Show a decoration and select it in the Builder window (dev builder tool)", "<player eid> <id>")
{
	if (args.size() != 2)
		return false;

	CBuilderReply reply(log, args);
	CBuilderSession session(log);
	if (!session.beginDecor(args))
		return true;
	const BuilderDecorFile::SEntry *found = findDecorInRegion(session, args[1], log);
	if (!found)
		return true;
	describeDecor(log, *found, "Builder: ");
	reply.addDecor(*found, session.region());
	return true;
}

/**
 * builderLock / builderUnlock <player eid> <bot|decor> <alias|id>: the lock file is written, and the window gets the state of
 * the object (its lock flag) as a new selection.
 */
static bool builderSetLock(CLog &log, const vector<string> &args, bool lock)
{
	if (args.size() != 3)
		return false;
	const string kind = toLower(args[1]);
	if (kind != "bot" && kind != "decor")
		return false;

	CBuilderReply reply(log, args);
	CBuilderSession session(log);
	string error;
	bool changed = false;
	if (kind == "decor")
	{
		if (!session.beginDecor(args))
			return true;
		const BuilderDecorFile::SEntry *found = findDecorInRegion(session, args[2], log);
		if (!found)
			return true;
		const BuilderDecorFile::SEntry e = *found;
		if (!CBuilderLocks::instance().setDecor(e.Id, lock, changed, error))
		{
			log.displayNL("Builder: %s", error.c_str());
			return true;
		}
		log.displayNL("Builder: decoration %u %s", (uint)e.Id, !changed ? (lock ? "was locked already" : "was not locked") : (lock ? "locked" : "unlocked"));
		reply.addDecor(e, session.region());
		return true;
	}

	if (!session.begin(args, true))
		return true;
	CPrimPoint *inFile = session.findBot(args[2], false);
	if (inFile)
	{
		uint32 full = 0;
		CPrimitivesParser::getAlias(inFile, full);
		if (!CBuilderLocks::instance().setBot(full, lock, changed, error))
		{
			log.displayNL("Builder: %s", error.c_str());
			return true;
		}
		log.displayNL("Builder: %s '%s' %s", botRef(inFile).c_str(), primName(inFile).c_str(),
			!changed ? (lock ? "was locked already" : "was not locked") : (lock ? "locked" : "unlocked"));
		reply.addBot(inFile, session.fileName());
		reply.addNear(session);
		return true;
	}

	// a bot of another primitive file: it must exist
	const uint32 alias = CPrimitivesParser::aliasFromString(args[2]);
	if (alias == 0)
	{
		session.findBot(args[2]); // says why there is none
		return true;
	}
	{
		CForeignBot foreign;
		if (!foreign.load(alias, error))
		{
			log.displayNL("Builder: %s", error.c_str());
			return true;
		}
		if (!CBuilderLocks::instance().setBot(alias, lock, changed, error))
		{
			log.displayNL("Builder: %s", error.c_str());
			return true;
		}
		log.displayNL("Builder: %s '%s' %s", botRef(foreign.Bot).c_str(), primName(foreign.Bot).c_str(),
			!changed ? (lock ? "was locked already" : "was not locked") : (lock ? "locked" : "unlocked"));
	}
	selectForeignBot(alias, NULL, log, reply);
	reply.addNear(session);
	return true;
}

NLMISC_COMMAND(builderLock, "Lock a bot or a decoration so that the builder commands refuse to change it (dev builder tool)",
	"<player eid> <bot|decor> <bot alias | decoration id>")
{
	return builderSetLock(log, args, true);
}

NLMISC_COMMAND(builderUnlock, "Unlock a bot or a decoration (dev builder tool)", "<player eid> <bot|decor> <bot alias | decoration id>")
{
	return builderSetLock(log, args, false);
}
