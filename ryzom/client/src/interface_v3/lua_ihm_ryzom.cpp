// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2010-2019  Winch Gate Property Limited
//
// This source file has been modified by the following contributors:
// Copyright (C) 2013  Laszlo KIS-ADAM (dfighter) <dfighter1985@gmail.com>
// Copyright (C) 2013-2021  Jan BOON (Kaetemi) <jan.boon@kaetemi.be>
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

#include "stdpch.h"

#include <algorithm>

// to get rid of you_must_not_use_assert___use_nl_assert___read_debug_h_file messages
#include <cassert>
#ifdef assert
#undef assert
#endif

// Warning: cannot use namespace std,    when using luabind
#ifdef NL_OS_WINDOWS
#  ifndef NL_EXTENDED_FOR_SCOPE
#    undef for
#  endif
#endif

#ifdef NL_DEBUG
#	define assert(x) nlassert(x)
#else
#	define assert(x)
#endif

// Always use unique_ptr with ValyriaTear/luabind on Ubuntu 20,
// since the setting is not stored in build_information.hpp
#ifndef LUABIND_USE_CXX11
#define LUABIND_USE_CXX11
#endif

#include <luabind/luabind.hpp>
// in luabind > 0.6, LUABIND_MAX_ARITY is set to 10
#if LUABIND_MAX_ARITY == 10
#	include <luabind/operator.hpp>
// only luabind > 0.7 have version.hpp (file checked with build system)
#	ifdef HAVE_LUABIND_VERSION
#		include <luabind/version.hpp>
#	endif
#	ifndef LUABIND_VERSION
// luabind 0.7 doesn't define LUABIND_VERSION
#		define LUABIND_VERSION 700
#	endif
// luabind 0.6 doesn't define LUABIND_VERSION but LUABIND_MAX_ARITY is set to 5
#elif LUABIND_MAX_ARITY == 5
#	define LUABIND_VERSION 600
#else
#	pragma error("luabind version not recognized")
#endif

#include "lua_ihm_ryzom.h"
#include "nel/gui/lua_ihm_ucstring.h"
#include "interface_manager.h"
#include "../achievements.h"
#include "../hall_of_fame.h"
#include "../spires_window.h"
#include "../spire_banner.h"
#include "game_share/spire_defs.h"
#include "../resale_sets_client.h"
#include "../string_manager_client.h"
#include "inventory_manager.h"
#include "game_share/companion_ticket_icons.h"
#include "game_share/taming_rules.h"
#include "game_share/damage_types.h"
#include "../dyeing_client.h"
#include "nel/gui/lua_helper.h"
#include "nel/gui/lua_object.h"

#include "nel/gui/lua_ihm.h"
#include "nel/gui/reflect.h"
#include "nel/gui/action_handler.h"
#include "action_handler_tools.h"
#include "interface_manager.h"
#include "nel/gui/interface_group.h"
#include "nel/gui/view_text.h"
#include "game_share/people_pd.h"
#include "nel/gui/group_tree.h"
#include "nel/gui/interface_link.h"
#include "nel/gui/interface_expr.h"
#include "people_interraction.h"
#include "nel/misc/algo.h"
#include "nel/misc/file.h"
#include "nel/misc/i18n.h"
#include "nel/misc/time_nl.h"
#include "skill_manager.h"
#include "nel/gui/group_html.h"
#include "../net_manager.h"
#include "../user_entity.h"
#include "sphrase_manager.h"
#include "guild_manager.h"
#include "../client_cfg.h"
#include "../sheet_manager.h"
#include "../decor_manager.h"
#include "../hair_set.h"
#include "character_3d.h"
#include "../client_sheets/item_sheet.h"
#include "../client_sheets/character_sheet.h"
#include "../commands.h"
#include "nel/gui/lua_object.h"
#include "game_share/emote_list_parser.h"
#include "game_share/pvp_clan.h"
#include "../weather.h"
#include "../continent_manager.h"
#include "../zone_util.h"
#include "../motion/user_controls.h"
#include "group_html_cs.h"
#include "bonus_malus.h"
#include "nel/gui/group_editbox.h"
#include "../entities.h"
#include "../sheet_manager.h"				// for emotes
#include "../global.h"						// for emotes
#include "../entity_animation_manager.h"	// for emotes
#include "../net_manager.h"				// for emotes
#include "../client_chat_manager.h"		// for emotes
#include "../login.h"
#include "nel/gui/lua_object.h"
#include "../actions.h"
#include "../bg_downloader_access.h"
#include "../connection.h"
#include "../login_patch.h"
#include "../r2/tool.h"
#include "../r2/editor.h"
#include "../entities.h"
#include "../misc.h"

#include "bot_chat_page_all.h"
#include "bot_chat_page_ring_sessions.h"
#include "nel/georges/u_form_loader.h"
#include "nel/georges/u_form.h"
#include "nel/georges/u_form_elm.h"
#include "nel/misc/polygon.h"
#include "game_share/scenario_entry_points.h"
#include "game_share/bg_downloader_msg.h"
#include "game_share/constants.h"
#include "game_share/visual_slot_manager.h"
#include "nel/gui/lua_manager.h"
#include "pacs_client.h"

#ifdef LUA_NEVRAX_VERSION
#include "lua_ide_dll_nevrax/include/lua_ide_dll/ide_interface.h" // external debugger
#endif


#ifdef LUA_NEVRAX_VERSION
extern ILuaIDEInterface* LuaDebuggerIDE;
#endif

using namespace NLMISC;
using namespace NLGUI;
using namespace NL3D;
using namespace NLPACS;
using namespace R2;

extern NLMISC::CLog	g_log;
extern CContinentManager ContinentMngr;
extern CClientChatManager		ChatMngr;

// ***************************************************************************
class CHandlerLUA : public IActionHandler
{
public:
	void execute(CCtrlBase *pCaller,    const std::string &sParams) NL_OVERRIDE
	{
		CInterfaceManager *pIM = CInterfaceManager::getInstance();

		// For getUI() LUA function,    push the UI caller
		if (pCaller)
			_UICallerStack.push_back(pCaller);

		// execute a small script. NB: use a small script here because
		// most often action handlers are called from xml files => lot of redundant script
		CLuaManager::getInstance().executeLuaScript(sParams,   true);

		// pop UI caller
		if (pCaller)
			_UICallerStack.pop_back();
	}

	// get the top of stack Caller to this LUA script
	static CCtrlBase* getUICaller();

private:
	static	std::deque<CRefPtr<CCtrlBase> >		_UICallerStack;
};
REGISTER_ACTION_HANDLER(CHandlerLUA,    "lua");
std::deque<CRefPtr<CCtrlBase> >		CHandlerLUA::_UICallerStack;

// ***************************************************************************
// Allow also to call script from expression
static DECLARE_INTERFACE_USER_FCT(lua)
{
	if (args.size() != 1 || !args[0].toString())
	{
		nlwarning("<lua> requires 1 arg (string=script)");
		return false;
	}

	// Retrieve lua state
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	CLuaState *state = CLuaManager::getInstance().getLuaState();

	if (!state)
		return false;

	CLuaState	&ls = *state;
	// *** clear return value
	const	std::string		retId = "__ui_internal_ret_";
	CLuaStackChecker	lsc(&ls);
	ls.pushGlobalTable();
	ls.push(retId);
	ls.pushNil();
	ls.setTable(-3); //pop pop
	ls.pop();

	// *** execute script
	std::string	script = args[0].getString();
	// assign return value in retId.
	script = retId + "= " + script;
	// execute a small script here,   because most often exprs are called from xml files => lot of redundant script
	CLuaManager::getInstance().executeLuaScript(script,   true);

	// *** retrieve and convert return value
	ls.pushGlobalTable();
	ls.push(retId);
	ls.getTable(-2);
	ls.remove(-2);
	bool ok = false;
	sint type = ls.type();

	if (type == LUA_TBOOLEAN)
	{
		// get and pop
		bool val = ls.toBoolean();
		ls.pop();
		// set result
		result.setBool(val);
		ok = true;
	}
	else if (type == LUA_TNUMBER)
	{
		if (ls.isInteger())
		{
			// get and pop
			sint64 val = ls.toInteger();
			ls.pop();
			result.setInteger(val);
			ok = true;
		}
		else
		{
			// get and pop
			double val = ls.toNumber();
			ls.pop();
			result.setDouble(val);
			ok = true;
		}
	}
	else if (type == LUA_TSTRING)
	{
		// get and pop
		std::string	val;
		ls.toString(-1,    val);
		ls.pop();
		// set result
		result.setString(val);
		ok = true;
	}
	else if (type == LUA_TUSERDATA)
	{
		// NB: the value is poped in obj.set() (no need to do ls.pop());

		// try with ucstring
#ifdef RYZOM_LUA_UCSTRING
		if (CLuaIHM::isUCStringOnStack(ls, -1))
		{
			std::string str;
			CLuaIHM::getUCStringOnStack(ls, -1, str);
			ls.pop();
			result.setString(str);
			ok = true;
		}

		if (!ok)
#endif
		{
			// try with RGBA
			NLMISC::CRGBA rgbaVal;

			if (CLuaIHM::pop(ls, rgbaVal))
			{
				result.setRGBA(rgbaVal);
				ok = true;
			}
		}
	}
	else
	{
		// error (nil for instance)
		ls.pop();
	}

	return ok;
}
REGISTER_INTERFACE_USER_FCT("lua",    lua)


CCtrlBase* CHandlerLUA::getUICaller()
{
	if (_UICallerStack.empty())
		return nullptr;
	else
		return _UICallerStack.back();
}

#define LUABIND_ENUM(__enum__, __name__, __num__, __toStringFunc__) \
	createLuaEnumTable(ls, __name__); \
	for (uint e=0 ; e<__num__ ; e++) \
	{ \
		std::string str = __toStringFunc__((__enum__)e); \
		std::string temp = __name__ + toString(".") + __toStringFunc__((__enum__)e) + " = " + toString("%d;", e); \
		ls.executeScript(temp); \
	} \



#define LUABIND_FUNC(__func__) luabind::def(#__func__,    &__func__)

// ***************************************************************************
int CLuaIHMRyzom::luaClientCfgIndex(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_luaClientCfgIndex)
	CConfigFile::CVar *v = ClientCfg.ConfigFile.getVarPtr(ls.toString(2));

	if (!v) return 0;

	if (v->size() != 1)
	{
		// arrays not implemented (would require a second metatable)....
		throw ELuaWrappedFunctionException(&ls, "Access to array inside client.cfg not supported.");
	}

	switch (v->Type)
	{
	case CConfigFile::CVar::T_REAL:
		ls.push(v->asDouble());
		return 1;
		break;

	case CConfigFile::CVar::T_STRING:
		ls.push(v->asString());
		return 1;
		break;

	default: // handle both T_INT && T_BOOL
	case CConfigFile::CVar::T_INT:
		ls.push(v->asInt());
		return 1;
		break;
	}

	return 0;
}

// ***************************************************************************
int CLuaIHMRyzom::luaClientCfgNewIndex(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_luaClientCfgNewIndex)
	throw ELuaWrappedFunctionException(&ls, "Can't write into config file from lua.");
}

static CLuaString lstr_Env("Env");
static CLuaString lstr_isNil("isNil");

// ***************************************************************************
void CLuaIHMRyzom::createLuaEnumTable(CLuaState &ls, const std::string &str)
{
	//H_AUTO(Lua_CLuaIHM_createLuaEnumTable)
	std::string path, script, p;
	CSString s = str;
	// Create table recursively (ex: 'game.TPVPClan' will check/create the table 'game' and 'game.TPVPClan')
	p = s.splitTo('.', true);

	while (!p.empty())
	{
		if (path.empty())
			path = p;
		else
			path += "." + p;

		script = "if (" + path + " == nil) then " + path + " = {}; end";
		ls.executeScript(script);
		p = s.splitTo('.', true);
	}
}

// ***************************************************************************
// The developer trace sink of the generic Lua bindings: the traces go through debugInfo() below, so they
// show in the system info window with a goto-line button when ClientCfg.DisplayLuaDebugInfo is set
class CLuaDebugOutputRyzom : public CLuaIHM::IDebugOutput
{
public:
	virtual void debugInfo(const std::string &dbg) NL_OVERRIDE
	{
		CLuaIHMRyzom::debugInfo(dbg);
	}
	virtual void dumpCallStack(int startStackLevel) NL_OVERRIDE
	{
		CLuaIHMRyzom::dumpCallStack(startStackLevel);
	}
};
static CLuaDebugOutputRyzom LuaDebugOutputRyzom;

extern NLMISC::CLog g_log;

// ***************************************************************************
void CLuaIHMRyzom::RegisterRyzomFunctions(NLGUI::CLuaState &ls)
{
	CLuaStackChecker lsc(&ls);

	// developer traces of the generic bindings go to the system info window, runCommand() output to the chat
	CLuaIHM::setDebugOutput(&LuaDebugOutputRyzom);
	CLuaIHM::setCommandLog(&g_log);

	// MISC ui ctors
	struct CUICtor
	{
		// CGroupTree::SNode
		static int SNode(CLuaState &ls)
		{
			CLuaIHM::checkArgCount(ls,    "SNode",    0);
			CLuaIHM::pushReflectableOnStack(ls,    new CGroupTree::SNode);
			return 1;
		}
	};

	ls.registerFunc("SNode",    CUICtor::SNode);

	// *** Register the metatable for access to client.cfg (nb nico this may be more general later -> access to any config file ...)
	ls.pushGlobalTable();
	CLuaObject globals(ls);
	CLuaObject clientCfg = globals.newTable("config");
	CLuaObject mt = globals.newTable("__cfmt");
	nlverify(clientCfg.setMetaTable(mt));
	mt.setValue("__index", luaClientCfgIndex);
	mt.setValue("__newindex", luaClientCfgNewIndex);
	globals.setNil("__cfmt"); // remove temp metatable

	ls.registerFunc("getUI", getUI);
	ls.registerFunc("validMessageBox",    validMessageBox);
	ls.registerFunc("getUICaller",    getUICaller);
	ls.registerFunc("getUI",    getUI);
	ls.registerFunc("getIndexInDB", getIndexInDB);
	ls.registerFunc("createGroupInstance", createGroupInstance);
	ls.registerFunc("createRootGroupInstance", createRootGroupInstance);
	ls.registerFunc("createUIElement", createUIElement);
	ls.registerFunc("launchContextMenuInGame",    launchContextMenuInGame);
	ls.registerFunc("parseInterfaceFromString",    parseInterfaceFromString);
	ls.registerFunc("updateAllLocalisedElements",    updateAllLocalisedElements);
	ls.registerFunc("formatUI",    formatUI);
	ls.registerFunc("formatDB",    formatDB);
	ls.registerFunc("dumpUI",    dumpUI);
	ls.registerFunc("setKeyboardContext",    setKeyboardContext);
	ls.registerFunc("breakPoint",    breakPoint);
	ls.registerFunc("setTextFormatTaged",    setTextFormatTaged);
	ls.registerFunc("initEmotesMenu", initEmotesMenu);
	ls.registerFunc("hideAllWindows", hideAllWindows);
	ls.registerFunc("hideAllNonSavableWindows", hideAllNonSavableWindows);
	ls.registerFunc("getDesktopIndex", getDesktopIndex);
	ls.registerFunc("setLuaBreakPoint", setLuaBreakPoint);
	ls.registerFunc("getMainPageURL", getMainPageURL);
	ls.registerFunc("getCharSlot", getCharSlot);
	ls.registerFunc("getShardId", getShardId);
	ls.registerFunc("getServerSeason", getServerSeason);
	ls.registerFunc("computeCurrSeason", computeCurrSeason);
	ls.registerFunc("getAutoSeason", getAutoSeason);
	ls.registerFunc("enableModalWindow", enableModalWindow);
	ls.registerFunc("getPlayerPos", getPlayerPos);
	ls.registerFunc("getGroundAtMouse", getGroundAtMouse),
	ls.registerFunc("getMousePos", getMousePos),
	ls.registerFunc("getMouseDown", getMouseDown),
	ls.registerFunc("getMouseMiddleDown", getMouseMiddleDown),
	ls.registerFunc("getMouseRightDown", getMouseRightDown),
	ls.registerFunc("getShapeIdAt", getShapeIdAt),
	ls.registerFunc("getPlayerFront", getPlayerFront);
	ls.registerFunc("getPlayerDirection", getPlayerDirection);
	ls.registerFunc("getPlayerGender", getPlayerGender);
	ls.registerFunc("getPlayerName", getPlayerName);
	ls.registerFunc("getPlayerTitleRaw", getPlayerTitleRaw);
	ls.registerFunc("getPlayerTitle", getPlayerTitle);
	ls.registerFunc("getTargetPos", getTargetPos);
	ls.registerFunc("getTargetFront", getTargetFront);
	ls.registerFunc("getTargetDirection", getTargetDirection);
	ls.registerFunc("getTargetGender", getTargetGender);
	ls.registerFunc("getTargetName", getTargetName);
	ls.registerFunc("getTargetTitleRaw", getTargetTitleRaw);
	ls.registerFunc("getTargetTitle", getTargetTitle);
#if RYZOM_WEB_BNP_DOWNLOAD
	ls.registerFunc("addSearchPathUser", addSearchPathUser);
#endif
	ls.registerFunc("displaySystemInfo", displaySystemInfo);
	ls.registerFunc("displayChatMessage", displayChatMessage);
	ls.registerFunc("disableContextHelpForControl", disableContextHelpForControl);
	ls.registerFunc("disableContextHelp", disableContextHelp);
	ls.registerFunc("setWeatherValue", setWeatherValue);
	ls.registerFunc("getWeatherValue", getWeatherValue);
	ls.registerFunc("getCompleteIslands", getCompleteIslands);
	ls.registerFunc("getAchievements", getAchievements);
	ls.registerFunc("getCompanionTickets", getCompanionTickets);
	ls.registerFunc("getCreatureInfo", getCreatureInfo);
	ls.registerFunc("getTameableSpecies", getTameableSpecies);
	ls.registerFunc("getHallOfFame", getHallOfFame);
	ls.registerFunc("getHallOfFamePoints", getHallOfFamePoints);
	ls.registerFunc("getHallOfFameMonthly", getHallOfFameMonthly);
	ls.registerFunc("getHallOfFameSpires", getHallOfFameSpires);
	ls.registerFunc("getSpires", getSpires);
	ls.registerFunc("getSpiresVersion", getSpiresVersion);
	ls.registerFunc("getSpire", getSpire);
	CResaleSetsClient::registerLua(ls);
	CDyeingClient::registerLua(ls);
	ls.registerFunc("displayBubble", displayBubble);
	ls.registerFunc("getIslandId", getIslandId);
	ls.registerFunc("getClientCfgVar", getClientCfgVar);
	ls.registerFunc("isPlayerFreeTrial", isPlayerFreeTrial);
	ls.registerFunc("isPlayerNewbie", isPlayerNewbie);
	ls.registerFunc("isInRingMode", isInRingMode);
	ls.registerFunc("getUserRace",  getUserRace);
	ls.registerFunc("getSheet2idx",  getSheet2idx);
	ls.registerFunc("builderLookItems",  builderLookItems);
	ls.registerFunc("builderLookPack",  builderLookPack);
	ls.registerFunc("builderLookUnpack",  builderLookUnpack);
	ls.registerFunc("builderLookFromSheet",  builderLookFromSheet);
	ls.registerFunc("builderLooksLoad",  builderLooksLoad);
	ls.registerFunc("builderLooksSave",  builderLooksSave);
	ls.registerFunc("builderDragBot",  builderDragBot);
	ls.registerFunc("builderDecorSelect",  builderDecorSelect);
	ls.registerFunc("builderDecorInfo",  builderDecorInfo);
	ls.registerFunc("builderItemList",  builderItemList);
	ls.registerFunc("builderTitleList", builderTitleList);
	ls.registerFunc("builderItemInfo",  builderItemInfo);
	ls.registerFunc("builderObjectInfo",  builderObjectInfo);
	ls.registerFunc("builderMobInfo",  builderMobInfo);
	ls.registerFunc("getTargetSlot",  getTargetSlot);
	ls.registerFunc("getSlotDataSetId",  getSlotDataSetId);
	ls.registerFunc("addShape",  addShape);
	ls.registerFunc("moveShape",  moveShape);
	ls.registerFunc("rotateShape",  rotateShape);
	ls.registerFunc("getShapePos",  getShapePos);
	ls.registerFunc("getShapeScale",  getShapeScale);
	ls.registerFunc("getShapeRot",  getShapeRot);
	ls.registerFunc("getShapeColPos",  getShapeColPos);
	ls.registerFunc("getShapeColScale",  getShapeColScale);
	ls.registerFunc("getShapeColOrient",  getShapeColOrient);
	ls.registerFunc("deleteShape",  deleteShape);
	ls.registerFunc("setupShape",  setupShape);
	
	lua_State *L = ls.getStatePointer();

	LUABIND_ENUM(PVP_CLAN::TPVPClan, "game.TPVPClan", PVP_CLAN::NbClans, PVP_CLAN::toString);
	LUABIND_ENUM(BONUS_MALUS::TBonusMalusSpecialTT, "game.TBonusMalusSpecialTT", BONUS_MALUS::NbSpecialTT, BONUS_MALUS::toString);

	luabind::module(L)
	[
		LUABIND_FUNC(getDbProp),
		LUABIND_FUNC(getDbProp64),
		LUABIND_FUNC(setDbProp),
		LUABIND_FUNC(setDbProp64),
		LUABIND_FUNC(addDbProp),
		LUABIND_FUNC(delDbProp),
		LUABIND_FUNC(getDbRGBA),
		LUABIND_FUNC(setDbRGBA),
		LUABIND_FUNC(debugInfo),
		LUABIND_FUNC(rawDebugInfo),
		LUABIND_FUNC(dumpCallStack),
		LUABIND_FUNC(getDefine),
		LUABIND_FUNC(setContextHelpText),
#ifdef RYZOM_LUA_UCSTRING
		luabind::def("messageBox", (void(*)(const CLuaUCString &)) &messageBox),
		luabind::def("messageBox", (void(*)(const CLuaUCString &, const std::string &)) &messageBox),
		luabind::def("messageBox", (void(*)(const CLuaUCString &, const std::string &, int caseMode)) &messageBox),
#endif
		// (text), (text, master group) and (text, master group, case mode: the case_* defines of the interface).
		// The last two were registered for CLuaUCString only, which no build has: a script that named the
		// master group or the case mode got "No matching overload found".
		luabind::def("messageBox", (void(*)(const std::string &)) &messageBox),
		luabind::def("messageBox", (void(*)(const std::string &, const std::string &)) &messageBox),
		luabind::def("messageBox", (void(*)(const std::string &, const std::string &, int caseMode)) &messageBox),
#ifdef RYZOM_LUA_UCSTRING
		luabind::def("messageBoxWithHelp", (void(*)(const CLuaUCString &)) &messageBoxWithHelp), // TODO: Lua UTF-8
		luabind::def("messageBoxWithHelp", (void(*)(const CLuaUCString &, const std::string &)) &messageBoxWithHelp), // TODO: Lua UTF-8
		luabind::def("messageBoxWithHelp", (void(*)(const CLuaUCString &, const std::string &, int caseMode)) &messageBoxWithHelp), // TODO: Lua UTF-8
#endif
		luabind::def("messageBoxWithHelp", (void(*)(const std::string &)) &messageBoxWithHelp),
		luabind::def("messageBoxWithHelp", (void(*)(const std::string &, const std::string &)) &messageBoxWithHelp),
		luabind::def("messageBoxWithHelp", (void(*)(const std::string &, const std::string &, int caseMode)) &messageBoxWithHelp),
		LUABIND_FUNC(replacePvpEffectParam),
		LUABIND_FUNC(secondsSince1970ToHour),
#ifdef RYZOM_BG_DOWNLOADER
		LUABIND_FUNC(pauseBGDownloader),
		LUABIND_FUNC(unpauseBGDownloader),
		LUABIND_FUNC(requestBGDownloaderPriority),
		LUABIND_FUNC(getBGDownloaderPriority),
#endif
		LUABIND_FUNC(loadBackground),
		LUABIND_FUNC(getPatchLastErrorMessage),
		LUABIND_FUNC(getPlayerSelectedSlot),
		LUABIND_FUNC(isInGame),
		LUABIND_FUNC(isPlayerSlotNewbieLand),
		LUABIND_FUNC(getSkillIdFromName),
		LUABIND_FUNC(getSkillLocalizedName),
		LUABIND_FUNC(getMaxSkillValue),
		LUABIND_FUNC(getSkillXpForNextLevel),
		LUABIND_FUNC(getBaseSkillValueMaxChildren),
		LUABIND_FUNC(getMagicResistChance),
		LUABIND_FUNC(getDodgeParryChance),
		LUABIND_FUNC(browseNpcWebPage),
		LUABIND_FUNC(clearHtmlUndoRedo),
		LUABIND_FUNC(getDynString),
		LUABIND_FUNC(isDynStringAvailable),
		LUABIND_FUNC(isFullyPatched),
		LUABIND_FUNC(getSheetType),
		LUABIND_FUNC(getSheetFamily),
		LUABIND_FUNC(getSheetName),
		LUABIND_FUNC(getFameIndex),
		LUABIND_FUNC(getFameName),
		LUABIND_FUNC(getFameDBIndex),
		LUABIND_FUNC(getFirstTribeFameIndex),
		LUABIND_FUNC(getNbTribeFameIndex),
		LUABIND_FUNC(getClientCfg),
		LUABIND_FUNC(sendMsgToServer),
		LUABIND_FUNC(sendMsgToServerPvpTag),
		LUABIND_FUNC(sendHallOfFameRequest),
		LUABIND_FUNC(sendHallOfFamePointsRequest),
		LUABIND_FUNC(sendHallOfFameMonthlyRequest),
		LUABIND_FUNC(sendHallOfFameSpiresRequest),
		LUABIND_FUNC(spiresRequest),
		LUABIND_FUNC(spiresClose),
		LUABIND_FUNC(spireSetCompass),
		LUABIND_FUNC(spireBanner),
		LUABIND_FUNC(sendMsgToServerUseItem),
		LUABIND_FUNC(isGuildQuitAvailable),
		LUABIND_FUNC(sortGuildMembers),
		LUABIND_FUNC(getNbGuildMembers),
		LUABIND_FUNC(getGuildMemberName),
		LUABIND_FUNC(getGuildMemberGrade),
		LUABIND_FUNC(isR2Player),
		LUABIND_FUNC(getR2PlayerRace),
		LUABIND_FUNC(isR2PlayerMale),
		LUABIND_FUNC(getCharacterSheetSkel),
		LUABIND_FUNC(getSheetId),
		LUABIND_FUNC(getCharacterSheetRegionForce),
		LUABIND_FUNC(getCharacterSheetRegionLevel),
		LUABIND_FUNC(getRegionByAlias),
		LUABIND_FUNC(getGroundZ),
		LUABIND_FUNC(tell),
		LUABIND_FUNC(isRingAccessPointInReach),
		LUABIND_FUNC(updateTooltipCoords),
		LUABIND_FUNC(isCtrlKeyDown),
		LUABIND_FUNC(encodeURLUnicodeParam),
		LUABIND_FUNC(getPlayerLevel),
		LUABIND_FUNC(getPlayerVpa),
		LUABIND_FUNC(getPlayerVpb),
		LUABIND_FUNC(getPlayerVpc),
		LUABIND_FUNC(getTargetLevel),
		LUABIND_FUNC(getTargetForceRegion),
		LUABIND_FUNC(getTargetLevelForce),
		LUABIND_FUNC(getTargetSheet),
		LUABIND_FUNC(getTargetVpa),
		LUABIND_FUNC(getTargetVpb),
		LUABIND_FUNC(getTargetVpc),
		LUABIND_FUNC(isTargetNPC),
		LUABIND_FUNC(isTargetPlayer),
		LUABIND_FUNC(isTargetUser),
		LUABIND_FUNC(isPlayerInPVPMode),
		LUABIND_FUNC(isTargetInPVPMode)
	];
}

// ***************************************************************************
static sint32 getTargetSlotNr()
{
	const char *dbPath = "UI:VARIABLES:TARGET:SLOT";
	CInterfaceManager *im = CInterfaceManager::getInstance();
	CCDBNodeLeaf *node = NLGUI::CDBManager::getInstance()->getDbProp(dbPath, false);

	if (!node) return 0;

	if ((uint8) node->getValue32() == (uint8) CLFECOMMON::INVALID_SLOT)
	{
		return 0;
	}

	return node->getValue32();
}

static CEntityCL *getTargetEntity()
{
	const char *dbPath = "UI:VARIABLES:TARGET:SLOT";
	CInterfaceManager *im = CInterfaceManager::getInstance();
	CCDBNodeLeaf *node = NLGUI::CDBManager::getInstance()->getDbProp(dbPath, false);

	if (!node) return nullptr;

	if ((uint8) node->getValue32() == (uint8) CLFECOMMON::INVALID_SLOT)
	{
		return nullptr;
	}

	return EntitiesMngr.entity((uint) node->getValue32());
}


static CEntityCL *getSlotEntity(uint slot)
{
	return EntitiesMngr.entity(slot);
}


int	CLuaIHMRyzom::getUI(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getUI)
	// params: "ui:interface:...".
	// return: CInterfaceElement*  (nil if error)
	const char *funcName = "getUI";
	CLuaIHM::check(ls,  ls.getTop() == 1 || ls.getTop() == 2, funcName);
	CLuaIHM::checkArgType(ls,   funcName, 1, LUA_TSTRING);
	bool verbose = true;

	if (ls.getTop() > 1)
	{
		CLuaIHM::checkArgType(ls,   funcName, 2, LUA_TBOOLEAN);
		verbose = ls.toBoolean(2);
	}

	// get the string
	std::string	eltStr;
	ls.toString(1,    eltStr);

	// return the element
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	CInterfaceElement *pIE = CWidgetManager::getInstance()->getElementFromId(eltStr);

	if (!pIE)
	{
		ls.pushNil();

		if (verbose)
		{
			std::string stackContext;
			ls.getStackContext(stackContext,   1);
			debugInfo(NLMISC::toString("%s : getUI(): '%s' not found",    stackContext.c_str(),   eltStr.c_str()));
		}
	}
	else
	{
		CLuaIHM::pushUIOnStack(ls,    pIE);
	}

	return 1;
}


// ***************************************************************************
int		CLuaIHMRyzom::formatUI(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_formatUI)
	CLuaStackChecker lsc(&ls,    1);

	// params: "expr",    param1,    param2....
	// return: string with # and % parsed
	CLuaIHM::checkArgMin(ls,    "formatUI",    1);
	CLuaIHM::check(ls,   ls.isString(1),    "formatUI() require a string in param1");

	// get the string to format
	std::string	propVal;
	ls.toString(1,    propVal);

	// *** format with %
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	std::string	newPropVal,    defError;

	if (!CWidgetManager::getInstance()->getParser()->solveDefine(propVal, newPropVal, defError))
	{
		throw ELuaIHMException("formatUI(): Can't find define: '%s'",    defError.c_str());
	}

	// *** format with any additional parameter and #1,    #2,    #3 etc...
	// search backward,    starting from bigger param to replace (thus avoid to replace #1 before #13 for instance...)
	sint stackIndex = ls.getTop();

	while (stackIndex > 1)
	{
		std::string	paramValue;
		ls.toString(stackIndex,    paramValue);

		// For stack param 4,    the param index is 3 (because stack param 2 is the param No 1)
		sint paramIndex = stackIndex - 1;

		while (NLMISC::strFindReplace(newPropVal,    NLMISC::toString("#%d",    paramIndex),    paramValue));

		// next
		stackIndex--;
	}

	// return result
	ls.push(newPropVal);
	return 1;
}

// ***************************************************************************
int		CLuaIHMRyzom::formatDB(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_formatDB)
	CLuaStackChecker lsc(&ls,    1);

	// params: param1,    param2....
	// return: string with @ and ,    added
	CLuaIHM::checkArgMin(ls,    "formatDB",    1);
	uint top = ls.getTop();

	std::string	dbRes;

	for (uint i = 1; i <= top; i++)
	{
		if (i == 1)
			dbRes = "@";
		else
			dbRes += ",   @";

		std::string	paramValue;
		ls.toString(i,    paramValue);
		dbRes += paramValue;
	}

	// return result
	ls.push(dbRes);
	return 1;
}

// ***************************************************************************
int	CLuaIHMRyzom::dumpUI(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_dumpUI)
	CLuaStackChecker lsc(&ls,    0);

	// params: CInterfaceElement *
	// return: none
	CLuaIHM::checkArgCount(ls,    "dumpUI",    1);
	CLuaIHM::check(ls,   CLuaIHM::isUIOnStack(ls,    1),    "dumpUI() requires a UI object in param 1");

	// retrieve args
	CInterfaceElement *pIE = CLuaIHM::getUIOnStack(ls, 1);

	if (!pIE)
		debugInfo("UI: NULL");
	else
	{
		// Display also Information on RefPtr (warning: don't modify pinfo!!!)
		nlassert(pIE->pinfo);
		debugInfo(NLMISC::toString("UI: %x. %s. RefPtrCount: %d",    pIE,    pIE->getId().c_str(),
			pIE->pinfo->IsNullPtrInfo ? 0 : pIE->pinfo->RefCount));
	}

	return 0;
}

// ***************************************************************************
int	CLuaIHMRyzom::setKeyboardContext(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_setKeyboardContext)
	const char *funcName = "setKeyboardContext";
	CLuaIHM::checkArgMin(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);

	ActionsContext.setContext(ls.toString(1));

	return 0;
}


// ***************************************************************************
int CLuaIHMRyzom::validMessageBox(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_validMessageBox)
	const char *funcName = "validMessageBox";
	CLuaIHM::checkArgCount(ls, funcName, 6);
#ifdef RYZOM_LUA_UCSTRING
	std::string msg;
	CLuaIHM::check(ls, CLuaIHM::getUCStringOnStack(ls, 1, msg), "validMessageBox : ucstring or string wanted as first parameter");
#else
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
#endif
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 3, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 4, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 5, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 6, LUA_TSTRING);
	CInterfaceManager *im = CInterfaceManager::getInstance();
#ifdef RYZOM_LUA_UCSTRING
	im->validMessageBox(CInterfaceManager::QuestionIconMsg, msg, ls.toString(2), ls.toString(3), ls.toString(4), ls.toString(5), ls.toString(6));
#else
	im->validMessageBox(CInterfaceManager::QuestionIconMsg, ls.toString(1), ls.toString(2), ls.toString(3), ls.toString(4), ls.toString(5), ls.toString(6));
#endif
	return 0;
}

// ***************************************************************************
int CLuaIHMRyzom::breakPoint(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_breakPoint)
	std::string reason;
	ls.getStackContext(reason,   1);		// 1 because 0 is the current C function => return 1 for script called
	LuaHelperStuff::formatLuaStackContext(reason);
	NLMISC::InfoLog->displayRawNL("%s", reason.c_str());
	static volatile bool doAssert = true;

	if (doAssert) // breakPoint can be discarded in case of looping assert
	{
		NLMISC_BREAKPOINT;
	}

	return 0;
}


// ***************************************************************************
int	CLuaIHMRyzom::setTextFormatTaged(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_setTextFormatTaged)
	// params: CViewText*,    "text" (or ucstring)
	// return: none
	CLuaIHM::checkArgCount(ls,    "setTextFormatTaged",    2);

	// *** check and retrieve param 1
	CLuaIHM::check(ls,   CLuaIHM::isUIOnStack(ls,    1),    "setTextFormatTaged() requires a UI object in param 1");
	CInterfaceElement *pIE = CLuaIHM::getUIOnStack(ls,    1);

	// *** check and retrieve param 2. must be a string or a ucstring
#ifdef RYZOM_LUA_UCSTRING
	string	text;
	if (!CLuaIHM::getUCStringOnStack(ls, 2, text))
	{
		CLuaIHM::check(ls,   false,    "setTextFormatTaged() requires a string or a ucstring in param 2");
	}
#else
	string text;
	if (ls.isString(2))
	{
		ls.toString(2, text);
	}
#endif

	// must be a view text
	CViewText *vt = dynamic_cast<CViewText*>(pIE);

	if (!vt)
		throw ELuaIHMException("setTextFormatTaged(): '%s' is not a CViewText",    pIE->getId().c_str());

	// Set the text as format
	vt->setTextFormatTaged(text);

	return 0;
}


struct CEmoteStruct
{
	string EmoteId;
	string Path;
	string Anim;
	bool   UsableFromClientUI;

	bool operator< (const CEmoteStruct &entry) const
	{
		string path1 = Path;
		string path2 = entry.Path;

		for (;;)
		{
			string::size_type pos1 = path1.find('|');
			string::size_type pos2 = path2.find('|');

			std::string s1 = toUpper(CI18N::get(path1.substr(0, pos1)));
			std::string s2 = toUpper(CI18N::get(path2.substr(0, pos2)));

			sint result = s1.compare(s2);

			if (result != 0)
				return (result < 0);

			if (pos1 == string::npos)
				return (pos2 != string::npos);

			if (pos2 == string::npos)
				return false;

			path1 = path1.substr(pos1 + 1);
			path2 = path2.substr(pos2 + 1);
		}

		return false;
	}
};

// ***************************************************************************
int CLuaIHMRyzom::initEmotesMenu(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_initEmotesMenu)
	CLuaIHM::checkArgCount(ls, "initEmotesMenu", 2);
	CLuaIHM::checkArgType(ls, "initEmotesMenu", 2, LUA_TSTRING);

	const std::string &emoteMenu = ls.toString(1);
	const std::string &luaParams = ls.toString(2);

	// luaParams is the path of a function of the Ring editor's Lua (see where the lines are created)
	if (!luaParams.empty() && !R2::getEditor().isInitialized())
		nlwarning("initEmotesMenu: the lines get no action, '%s' is called through the Ring editor, which is not started", luaParams.c_str());

	ls.newTable();
	CLuaObject result(ls);
	std::map<std::string, std::string> emoteList;
	uint maxVisibleLine = 10;

	CTextEmotListSheet *pTELS = dynamic_cast<CTextEmotListSheet*>(SheetMngr.get(CSheetId("list.text_emotes")));
	if (pTELS == nullptr)
		return 0;

	std::list<CEmoteStruct> entries;

	if (entries.empty())
	{
		for (uint i = 0; i < pTELS->TextEmotList.size(); i++)
		{
			CEmoteStruct entry;
			entry.EmoteId = pTELS->TextEmotList[i].EmoteId;
			entry.Path = pTELS->TextEmotList[i].Path;
			entry.Anim = pTELS->TextEmotList[i].Anim;
			entry.UsableFromClientUI = pTELS->TextEmotList[i].UsableFromClientUI;
			entries.push_back(entry);
		}

		entries.sort();
	}

	// The list of behaviour missnames emotList
	CEmotListSheet *pEmotList = dynamic_cast<CEmotListSheet*>(SheetMngr.get(CSheetId("list.emot")));
	nlassert(pEmotList != NULL);
	nlassert(pEmotList->Emots.size() <= 255);
	// Get the focus beta tester flag
	bool betaTester = false;

	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	CSkillManager *pSM = CSkillManager::getInstance();

	betaTester = pSM->isTitleUnblocked(CHARACTER_TITLE::FBT);
	CGroupMenu *pInitRootMenu = dynamic_cast<CGroupMenu*>(CWidgetManager::getInstance()->getElementFromId(emoteMenu));
	pInitRootMenu->reset();

	for (std::list<CEmoteStruct>::const_iterator it = entries.begin(); it != entries.end(); it++)
	{
		std::string sEmoteId = (*it).EmoteId;
		std::string sState = (*it).Anim;
		std::string sName = (*it).Path;

		// Check that the emote can be added to UI
		// ---------------------------------------
		if ((*it).UsableFromClientUI == false)
		{
			continue;
		}

		// Check the emote reserved for FBT (hardcoded)
		// --------------------------------------------
		if (sState == "FBT" && !betaTester)
			continue;

		uint32 i, j;
		// Add to the game context menu
		// ----------------------------
		uint32 nbToken = 1;

		for (i = 0; i < sName.size(); ++i)
			if (sName[i] == '|')
				nbToken++;

		CGroupMenu *pRootMenu = dynamic_cast<CGroupMenu*>(CWidgetManager::getInstance()->getElementFromId(emoteMenu));
		CGroupSubMenu *pMenu = pRootMenu->getRootMenu();

		for (i = 0; i < nbToken; ++i)
		{
			if (i == 0)
			{
				sName = sName.substr(sName.find('|') + 1, sName.size());
			}
			else
			{
				string sTmp;

				if (i != (nbToken - 1))
					sTmp = sName.substr(0, sName.find('|'));
				else
					sTmp = sName;

				// Look if this part of the path is already present
				bool bFound = false;

				for (j = 0; j < pMenu->getNumLine(); ++j)
				{
					if (sTmp == pMenu->getLineId(j))
					{
						bFound = true;
						break;
					}
				}

				if (!bFound) // Create it
				{
					if (i != (nbToken - 1))
					{
						pMenu->addLine(CI18N::get(sTmp), "", "", sTmp);
						// Create a sub menu
						CGroupSubMenu* pNewSubMenu = new CGroupSubMenu(CViewBase::TCtorParam());
						pMenu->setSubMenu(j, pNewSubMenu);
					}
					else
					{
						// Create a line. Its action is the function named by luaParams, called with the id of
						// the emote and its name. The callers are the menus of the Ring editor: the call is made
						// with r2:uiCall (r2_ui_calls.lua), which keeps the two as values, where a name with a
						// quote in it ended the text of a call. Without a function the line has no action.
						std::string lineParams;
						if (!luaParams.empty() && R2::getEditor().isInitialized())
						{
							CLuaState &lua = R2::getEditor().getLua();
							int initialSize = lua.getTop();
							lua.push(luaParams);
							lua.push(sEmoteId);
							lua.push(toString(CI18N::get(sTmp)));
							if (R2::getEditor().callEnvMethod("uiCall", 3, 1))
								lua.toString(initialSize + 1, lineParams);
							lua.setTop(initialSize);
						}
						pMenu->addLine(CI18N::get(sTmp), "lua", lineParams, sTmp);
						emoteList[sEmoteId] = (toLower(CI18N::get(sTmp)));
					}
				}

				// Jump to sub menu
				if (i != (nbToken - 1))
				{
					pMenu = pMenu->getSubMenu(j);
					sName = sName.substr(sName.find('|') + 1, sName.size());
				}
			}
		}

		pMenu->setMaxVisibleLine(maxVisibleLine);
	}

	pInitRootMenu->setMaxVisibleLine(maxVisibleLine);
	std::map<std::string, std::string>::iterator it;

	for (it = emoteList.begin(); it != emoteList.end(); it++)
	{
		result.setValue(it->first, it->second);
	}

	result.push();

	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::hideAllWindows(CLuaState &/* ls */)
{
	//H_AUTO(Lua_CLuaIHM_hideAllWindows)
	CWidgetManager::getInstance()->hideAllWindows();
	return 0;
}

// ***************************************************************************
int CLuaIHMRyzom::hideAllNonSavableWindows(CLuaState &/* ls */)
{
	//H_AUTO(Lua_CLuaIHM_hideAllNonSavableWindows)
	CWidgetManager::getInstance()->hideAllNonSavableWindows();
	return 0;
}

// ***************************************************************************
int CLuaIHMRyzom::getDesktopIndex(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getDesktopIndex)
	ls.push(CInterfaceManager::getInstance()->getMode());
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::setLuaBreakPoint(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_setLuaBreakPoint)
	const char *funcName = "setLuaBreakPoint";
	CLuaIHM::checkArgCount(ls, funcName, 2);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TNUMBER);
#ifdef LUA_NEVRAX_VERSION

	if (LuaDebuggerIDE)
	{
		LuaDebuggerIDE->setBreakPoint(ls.toString(1), (int) ls.toInteger(2));
	}

#endif
	return 0;
}

// ***************************************************************************
int CLuaIHMRyzom::getMainPageURL(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getMainPageURL)
	const char *funcName = "getMainPageURL";
	CLuaIHM::checkArgCount(ls, funcName, 0);
	ls.push(RingMainURL);
	return 1;
}

// ***************************************************************************
int	CLuaIHMRyzom::getCharSlot(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getCharSlot)
	const char *funcName = "getCharSlot";
	CLuaIHM::checkArgCount(ls, funcName, 0);
	ls.push(PlayerSelectedSlot);
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getShardId(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getShardId)
	const char *funcName = "getShardId";
	CLuaIHM::checkArgCount(ls, funcName, 0);
	// 0 until the first shard this client connects to has sent its id, and with it its web server
	// (impulseShardId): the web pages of the shard are trusted, and get the login cookie, from then on.
	// It is not set back to 0 for a later connection: it is the id of the shard before until the next
	// shard sends its own.
	ls.push(ShardId);
	return 1;
}

int CLuaIHMRyzom::getServerSeason(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getServerSeason)
	const char *funcName = "getServerSeason";
	CLuaIHM::checkArgCount(ls, funcName, 0);
	extern uint8 ServerSeasonValue;
	ls.push(ServerSeasonValue);
	return 1;
}

int CLuaIHMRyzom::computeCurrSeason(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_computeCurrSeason)
	const char *funcName = "computeCurrSeason";
	CLuaIHM::checkArgCount(ls, funcName, 0);
	ls.push((sint)(::computeCurrSeason() + 1));
	return 1;
}

int CLuaIHMRyzom::getAutoSeason(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getAutoSeason)
	const char *funcName = "getAutoSeason";
	CLuaIHM::checkArgCount(ls, funcName, 0);
	ls.push((sint)(StartupSeason + 1));
	return 1;
}

int CLuaIHMRyzom::enableModalWindow(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_enableModalWindow)
	const char *funcName = "enableModalWindow";
	CLuaIHM::checkArgCount(ls, funcName, 2);

	CLuaIHM::check(ls,   CLuaIHM::isUIOnStack(ls, 1), "enableModalWindow() requires a UI object in param 1");
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TSTRING);

	CInterfaceElement *pIE = CLuaIHM::getUIOnStack(ls, 1);
	std::string modalId = ls.toString(2);

	// convert to id
	if (pIE)
	{
		CCtrlBase *ctrl = dynamic_cast<CCtrlBase*>(pIE);

		if (ctrl)
		{
			CInterfaceManager *pIM = CInterfaceManager::getInstance();
			CInterfaceGroup *group = dynamic_cast<CInterfaceGroup*>(CWidgetManager::getInstance()->getElementFromId(modalId));

			if (group)
			{
				UserControls.stopFreeLook();

				// enable the modal
				CWidgetManager::getInstance()->enableModalWindow(ctrl, group);
			}
			else
			{
				nlwarning("<CLuaIHMRyzom::enableModalWindow> Couldn't find group %s", modalId.c_str());
			}
		}
	}

	return 0;
}

int CLuaIHMRyzom::getMousePos(CLuaState &ls)
{
	sint32 x, y;
	CTool::getMousePos(x, y);
	ls.push(x);
	ls.push(y);
	
	return 2;
}

int CLuaIHMRyzom::getMouseDown(CLuaState &ls)
{
	sint32 x, y;
	bool down;
	CTool::getMouseDown(down, x, y);
	ls.push(down);
	ls.push(x);
	ls.push(y);
	
	return 3;
}

int CLuaIHMRyzom::getMouseMiddleDown(CLuaState &ls)
{
	sint32 x, y;
	bool down;
	CTool::getMouseMiddleDown(down, x, y);
	
	ls.push(down);
	ls.push(x);
	ls.push(y);
	
	return 3;
}

int CLuaIHMRyzom::getMouseRightDown(CLuaState &ls)
{
	sint32 x, y;
	bool down;
	CTool::getMouseRightDown(down, x, y);
	
	ls.push(down);
	ls.push(x);
	ls.push(y);
	
	return 3;
}


int CLuaIHMRyzom::getShapeIdAt(CLuaState &ls)
{
	const char* funcName = "getShapeIdAt";
	CLuaIHM::checkArgCount(ls, funcName, 2);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TNUMBER);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TNUMBER);
	
	uint32 x = (uint32)ls.toInteger(1);
	uint32 y = (uint32)ls.toInteger(2);	
	
	uint32 w, h;
	CViewRenderer &viewRender = *CViewRenderer::getInstance();
	viewRender.getScreenSize(w, h);
	if(x >= w || y >= h) {
		ls.push(-1);
		return 1;
	}

	float cursX = (float)x/(float)w;
	float cursY = (float)y/(float)h;
	
	sint32 instance_idx;
	EntitiesMngr.getShapeInstanceUnderPos(cursX, cursY, instance_idx);
	ls.push(instance_idx);
	
	return 1;
}

int CLuaIHMRyzom::getGroundAtMouse(CLuaState &ls)
{
	sint32 x, y;
	CTool::getMousePos(x, y);

	if (CTool::isInScreen(x, y))
	{
		float cursX, cursY;
		cursX = x / (float) CTool::getScreenWidth();
		cursY = y / (float) CTool::getScreenHeight();
		CMatrix camMatrix = MainCam.getMatrix();
		NL3D::CFrustum camFrust = MainCam.getFrustum();
		NL3D::CViewport viewport = Driver->getViewport();
		// Get the Ray made by the mouse.
		CTool::CWorldViewRay worldViewRay;
		worldViewRay.OnMiniMap = false;
		worldViewRay.Valid = true;
		viewport.getRayWithPoint(cursX, cursY, worldViewRay.Origin, worldViewRay.Dir, camMatrix, camFrust);
		worldViewRay.Dir.normalize();
		worldViewRay.Right = camMatrix.getI().normed();
		worldViewRay.Up = camMatrix.getK().normed();
		CVector sceneInter;
		CTool::TRayIntersectionType rayInterType = CTool::computeLandscapeRayIntersection(worldViewRay, sceneInter);
		
		ls.push(sceneInter.x);
		ls.push(sceneInter.y);
		ls.push(sceneInter.z);
	}
	else
	{
		ls.push(0);
		ls.push(0);
		ls.push(0);
	}

	return 3;
}

// ***************************************************************************
int CLuaIHMRyzom::getPlayerPos(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getPlayerPos)
	CLuaIHM::checkArgCount(ls, "getPlayerPos", 0);
	ls.push(UserEntity->pos().x);
	ls.push(UserEntity->pos().y);
	ls.push(UserEntity->pos().z);
	return 3;
}

// ***************************************************************************
int CLuaIHMRyzom::getPlayerFront(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getPlayerFront", 0);
	ls.push(atan2(UserEntity->front().y, UserEntity->front().x));
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getPlayerDirection(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getPlayerDirection", 0);
	ls.push(atan2(UserEntity->dir().y, UserEntity->dir().x));
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getPlayerGender(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getPlayerGender", 0);
	ls.push((uint8)UserEntity->getGender());
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getPlayerName(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getPlayerName", 0);
	ls.push(UserEntity->getEntityName());
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getPlayerTitleRaw(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getPlayerTitleRaw", 0);
	ls.push(UserEntity->getTitleRaw());
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getPlayerTitle(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getPlayerTitle", 0);
	ls.push(UserEntity->getTitle());
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getTargetPos(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getTargetPos", 0);
	CEntityCL *target = getTargetEntity();

	if (!target) return 0;

	ls.push(target->pos().x);
	ls.push(target->pos().y);
	ls.push(target->pos().z);
	return 3;
}

// ***************************************************************************
int CLuaIHMRyzom::getTargetFront(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getTargetFront", 0);
	CEntityCL *target = getTargetEntity();

	if (!target) return 0;

	ls.push(atan2(target->front().y, target->front().x));
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getTargetDirection(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getTargetDirection", 0);
	CEntityCL *target = getTargetEntity();

	if (!target) return 0;

	ls.push(atan2(target->dir().y, target->dir().x));
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getTargetGender(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getTargetGender", 0);
	// the target may be an item, a forage source or an fx, which have no gender
	CCharacterCL* target = dynamic_cast<CCharacterCL*>(getTargetEntity());

	if (!target)
	{
		ls.push((uint8)GSGENDER::unknown);
		return 1;
	}

	ls.push((uint8)target->getGender());
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getTargetName(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getTargetName", 0);
	CEntityCL *target = getTargetEntity();

	if (!target) return 0;

	ls.push(target->getEntityName());
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getTargetTitleRaw(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getTargetTitleRaw", 0);
	CEntityCL *target = getTargetEntity();

	if (!target) return 0;

	ls.push(target->getTitleRaw());
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getTargetTitle(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getTargetTitle", 0);
	CEntityCL *target = getTargetEntity();

	if (!target) return 0;

	ls.push(target->getTitle());
	return 1;
}

#if RYZOM_WEB_BNP_DOWNLOAD
// ***************************************************************************
// Mounts user/, where the bnp downloads of web pages are installed (see RYZOM_WEB_BNP_DOWNLOAD in nel/gui/group_html.h)
int CLuaIHMRyzom::addSearchPathUser(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_addSearchPathUser)
	bool memoryCompressed = CPath::isMemoryCompressed();

	if (memoryCompressed)
	{
		CPath::memoryUncompress();
	}

	CPath::addSearchPath("user/", true, false, nullptr);

	if (memoryCompressed)
	{
		CPath::memoryCompress();
	}

	return 0;
}
#endif

// ***************************************************************************
int CLuaIHMRyzom::isPlayerFreeTrial(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "isPlayerFreeTrial", 0);
	ls.push(FreeTrial);
	return 1;
}



// ***************************************************************************
int CLuaIHMRyzom::disableContextHelp(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_disableContextHelp)
	CLuaStackChecker lsc(&ls,    0);
	CLuaIHM::checkArgCount(ls,    "disableContextHelp",    0);
	CWidgetManager::getInstance()->disableContextHelp();
	return 0;
}

// ***************************************************************************
int			CLuaIHMRyzom::disableContextHelpForControl(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_disableContextHelpForControl)
	CLuaStackChecker lsc(&ls,    0);

	// params: CCtrlBase*
	// return: none
	CLuaIHM::checkArgCount(ls,    "disableContextHelpForControl",    1);
	CLuaIHM::check(ls,   CLuaIHM::isUIOnStack(ls,   1),    "disableContextHelpForControl() requires a UI object in param 1");

	// retrieve args
	CInterfaceElement *pIE = CLuaIHM::getUIOnStack(ls,    1);

	// go
	CWidgetManager::getInstance()->disableContextHelpForControl(dynamic_cast<CCtrlBase*>(pIE));

	return 0;
}


// ***************************************************************************
int CLuaIHMRyzom::isPlayerNewbie(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "isPlayerNewbie", 0);
	CInterfaceManager *im = CInterfaceManager::getInstance();
	ls.push(NLGUI::CDBManager::getInstance()->getDbProp("SERVER:USER:IS_NEWBIE")->getValueBool());
	return 1;
}


// ***************************************************************************
int CLuaIHMRyzom::isInRingMode(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "isInRingMode", 0);
	extern bool IsInRingMode();
	ls.push(IsInRingMode());
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getUserRace(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getUserRace", 0);

	if (!UserEntity || !UserEntity->playerSheet())
	{
		ls.push("Unknwown");
	}
	else
	{
		ls.push(EGSPD::CPeople::toString(UserEntity->playerSheet()->People));
	}

	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getSheet2idx(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getSheet2idx", 2);
	CLuaIHM::checkArgType(ls, "getSheet2idx", 1, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, "getSheet2idx", 2, LUA_TNUMBER);

	const std::string &sheedtName = ls.toString(1);
	uint32 slotId = (uint32)ls.toInteger(2);

	NLMISC::CSheetId sheetId;

	if (sheetId.buildSheetId(sheedtName))
	{
		uint32 idx = CVisualSlotManager::getInstance()->sheet2Index(sheetId, (SLOTTYPE::EVisualSlot)slotId);
		ls.push(idx);
	}
	else
		return 0;

	return 1;
}

// ***************************************************************************
// Dev builder tool, Look tab (builder.xml / builder.lua).
// builderLookItems(kind, people, male): the items that can be worn in a visual slot, as lines "<index>TAB<sheet name>TAB<sheet id>"
//   (index = the model number of the visual property, sheet id = what an item icon control shows).
//   kind: hair hat chest arms hands legs feet right left ; people 0..3 (fyros matis tryker zorai) ; male 1 or 0.
// builderLookPack(branch): the decimal visual properties A, B and C of the character3d database branch (exact 64 bit values as strings)
// builderLookUnpack(branch, a, b, c, people): the other way round, writes the branch
static bool builderLookSlot(const std::string &kind, SLOTTYPE::EVisualSlot &slot)
{
	if (kind == "hair" || kind == "hat") slot = SLOTTYPE::HEAD_SLOT;
	else if (kind == "chest") slot = SLOTTYPE::CHEST_SLOT;
	else if (kind == "arms") slot = SLOTTYPE::ARMS_SLOT;
	else if (kind == "hands") slot = SLOTTYPE::HANDS_SLOT;
	else if (kind == "legs") slot = SLOTTYPE::LEGS_SLOT;
	else if (kind == "feet") slot = SLOTTYPE::FEET_SLOT;
	else if (kind == "right") slot = SLOTTYPE::RIGHT_HAND_SLOT;
	else if (kind == "left") slot = SLOTTYPE::LEFT_HAND_SLOT;
	else return false;
	return true;
}

static void builderLookAddItem(std::string &out, SLOTTYPE::EVisualSlot slot, uint index, bool male, bool hairOnly, bool noHair)
{
	CItemSheet *item = SheetMngr.getItem(slot, index);
	if (item == nullptr)
		return;
	const std::string shape = male ? item->getShape() : item->getShapeFemale();
	if (shape.empty())
		return;
	// the hair are items of the head slot with "cheveux" in their shape
	const bool isHair = NLMISC::toLowerAscii(shape).find("cheveux") != std::string::npos;
	if ((hairOnly && !isHair) || (noHair && isHair))
		return;
	// for the filters of the Look tab: the origin (fyros, matis, tryker, zorai, common, tribe...), the armour weight
	// (light, medium, heavy, from the item type) and the quality (0 low, 1 medium, 2 high: the map variant)
	const std::string type = ITEM_TYPE::toString(item->ItemType);
	const char *weight = type.compare(0, 6, "LIGHT_") == 0 ? "light" : type.compare(0, 7, "MEDIUM_") == 0 ? "medium" : type.compare(0, 6, "HEAVY_") == 0 ? "heavy" : "";
	out += NLMISC::toString("%u\t%s\t%u\t%s\t%s\t%u\n", index, item->Id.toString().c_str(), (uint)item->Id.asInt(),
		NLMISC::toLowerAscii(ITEM_ORIGIN::enumToString(item->ItemOrigin)).c_str(), weight, (uint)item->MapVariant);
}

int CLuaIHMRyzom::builderLookItems(CLuaState &ls)
{
	const char *funcName = "builderLookItems";
	CLuaIHM::checkArgCount(ls, funcName, 3);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TNUMBER);
	CLuaIHM::checkArgType(ls, funcName, 3, LUA_TNUMBER);

	const std::string kind = ls.toString(1);
	const sint people = (sint)ls.toInteger(2);
	const bool male = ls.toInteger(3) != 0;

	std::string out;
	SLOTTYPE::EVisualSlot slot;
	if (builderLookSlot(kind, slot))
	{
		if (kind == "hair")
		{
			// the hair of the race (index 0, the default item, is not one of them)
			if (people >= 0 && people < 4)
			{
				const EGSPD::CPeople::TPeople p = (EGSPD::CPeople::TPeople)people;
				const uint num = HairSet.getNumHairItem(p);
				for (uint k = 0; k < num; ++k)
				{
					const sint id = HairSet.getHairItemId(p, k);
					if (id > 0)
						builderLookAddItem(out, slot, (uint)id, male, true, false);
				}
			}
		}
		else
		{
			const uint num = SheetMngr.getNumItem(slot);
			for (uint i = 1; i < num; ++i)
				builderLookAddItem(out, slot, i, male, false, kind == "hat");
		}
	}
	ls.push(out);
	return 1;
}

int CLuaIHMRyzom::builderLookPack(CLuaState &ls)
{
	const char *funcName = "builderLookPack";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);

	CCharacterSummary cs;
	SCharacter3DSetup::setupCharacterSummaryFromDB(cs, std::string(ls.toString(1)));
	ls.push(NLMISC::toString("%" NL_I64 "u", (uint64)cs.VisualPropA.PropertyA));
	ls.push(NLMISC::toString("%" NL_I64 "u", (uint64)cs.VisualPropB.PropertyB));
	ls.push(NLMISC::toString("%" NL_I64 "u", (uint64)cs.VisualPropC.PropertyC));
	return 3;
}

int CLuaIHMRyzom::builderLookUnpack(CLuaState &ls)
{
	const char *funcName = "builderLookUnpack";
	CLuaIHM::checkArgCount(ls, funcName, 5);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 3, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 4, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 5, LUA_TNUMBER);

	CCharacterSummary cs;
	cs.VisualPropA.PropertyA = (uint64)strtoull(ls.toString(2), nullptr, 10);
	cs.VisualPropB.PropertyB = (uint64)strtoull(ls.toString(3), nullptr, 10);
	cs.VisualPropC.PropertyC = (uint64)strtoull(ls.toString(4), nullptr, 10);
	cs.People = (EGSPD::CPeople::TPeople)ls.toInteger(5);
	SCharacter3DSetup::setupDBFromCharacterSummary(std::string(ls.toString(1)), cs);
	return 0;
}

// builderLookFromSheet(sheet): the look of a client creature sheet (name with or without .creature), as the visual properties:
//   returns people, male (1 / 0), vpa, vpb, vpc (decimal strings, what builderLookUnpack takes), note ; or nil if the sheet is not a creature
//   sheet. The worn items of the sheet are mapped to the visual slot models (SheetMngr.getVSIndex); an equipment that is a shape and not
//   an item has no model and is left out (the note lists them). Hair: the first hair of the sheet with its hair colour. Face and body
//   are the defaults of the Look tab (the real NPC picks its clothes and hair from the server seed, so this is the sheet's own look).
static void builderLookSheetEquip(const CCharacterSheet::CEquipment &eq, SLOTTYPE::EVisualSlot slot, const char *label, std::string &note, sint &model, sint &color)
{
	model = 0;
	color = 0;
	const std::string item = eq.getItem();
	if (item.empty())
		return;
	const std::string ext = NLMISC::CFile::getExtension(item);
	if (ext != "item" && ext != "sitem")
	{
		note += std::string(" ") + label;
		return;
	}
	const sint idx = SheetMngr.getVSIndex(item, slot);
	if (idx < 0)
	{
		note += std::string(" ") + label;
		return;
	}
	model = idx;
	color = eq.Color;
	if (color < 0)
	{
		CSheetId id;
		CItemSheet *is = id.buildSheetId(item) ? dynamic_cast<CItemSheet *>(SheetMngr.get(id)) : nullptr;
		color = (is != nullptr && is->Color > 0) ? is->Color : 0;
	}
}

int CLuaIHMRyzom::builderLookFromSheet(CLuaState &ls)
{
	const char *funcName = "builderLookFromSheet";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);

	std::string name = NLMISC::toLowerAscii(std::string(ls.toString(1)));
	if (NLMISC::CFile::getExtension(name).empty())
		name += ".creature";
	CSheetId id;
	if (!id.buildSheetId(name))
		return 0;
	const CCharacterSheet *sheet = dynamic_cast<const CCharacterSheet *>(SheetMngr.get(id));
	if (sheet == nullptr)
		return 0;

	CCharacterSummary cs;
	cs.VisualPropA.PropertyA = 0;
	cs.VisualPropB.PropertyB = 0;
	cs.VisualPropC.PropertyC = 0;
	cs.People = sheet->Race;
	const bool male = sheet->Gender != GSGENDER::female;
	cs.VisualPropA.PropertySubData.Sex = male ? 0 : 1;

	std::string note;
	sint model, color;
	builderLookSheetEquip(sheet->Body, SLOTTYPE::CHEST_SLOT, "body", note, model, color);
	cs.VisualPropA.PropertySubData.JacketModel = model;
	cs.VisualPropA.PropertySubData.JacketColor = color & 7;
	builderLookSheetEquip(sheet->Legs, SLOTTYPE::LEGS_SLOT, "legs", note, model, color);
	cs.VisualPropA.PropertySubData.TrouserModel = model;
	cs.VisualPropA.PropertySubData.TrouserColor = color & 7;
	builderLookSheetEquip(sheet->Arms, SLOTTYPE::ARMS_SLOT, "arms", note, model, color);
	cs.VisualPropA.PropertySubData.ArmModel = model;
	cs.VisualPropA.PropertySubData.ArmColor = color & 7;
	builderLookSheetEquip(sheet->ObjectInRightHand, SLOTTYPE::RIGHT_HAND_SLOT, "right hand", note, model, color);
	cs.VisualPropA.PropertySubData.WeaponRightHand = model;
	builderLookSheetEquip(sheet->ObjectInLeftHand, SLOTTYPE::LEFT_HAND_SLOT, "left hand", note, model, color);
	cs.VisualPropA.PropertySubData.WeaponLeftHand = model;
	builderLookSheetEquip(sheet->Hands, SLOTTYPE::HANDS_SLOT, "hands", note, model, color);
	cs.VisualPropB.PropertySubData.HandsModel = model;
	cs.VisualPropB.PropertySubData.HandsColor = color & 7;
	builderLookSheetEquip(sheet->Feet, SLOTTYPE::FEET_SLOT, "feet", note, model, color);
	cs.VisualPropB.PropertySubData.FeetModel = model;
	cs.VisualPropB.PropertySubData.FeetColor = color & 7;

	// the head: the helm if any, else the first hair of the sheet in its hair colour
	if (!sheet->Head.getItem().empty())
	{
		builderLookSheetEquip(sheet->Head, SLOTTYPE::HEAD_SLOT, "head", note, model, color);
		cs.VisualPropA.PropertySubData.HatModel = model;
		cs.VisualPropA.PropertySubData.HatColor = color & 7;
	}
	else if (!sheet->HairItemList.empty())
	{
		builderLookSheetEquip(sheet->HairItemList[0], SLOTTYPE::HEAD_SLOT, "hair", note, model, color);
		cs.VisualPropA.PropertySubData.HatModel = model;
		const sint nbHair = SheetMngr.nbHairColor();
		cs.VisualPropA.PropertySubData.HatColor = (sheet->HairColor >= 0 && sheet->HairColor < nbHair) ? sheet->HairColor : 0;
	}

	// face and body: the defaults of the Look tab (middle sizes), the eyes colour of the sheet
	cs.VisualPropB.PropertySubData.Name = 0;
	cs.VisualPropC.PropertySubData.MorphTarget1 = 4;
	cs.VisualPropC.PropertySubData.MorphTarget2 = 4;
	cs.VisualPropC.PropertySubData.MorphTarget3 = 4;
	cs.VisualPropC.PropertySubData.MorphTarget4 = 4;
	cs.VisualPropC.PropertySubData.MorphTarget5 = 4;
	cs.VisualPropC.PropertySubData.MorphTarget6 = 4;
	cs.VisualPropC.PropertySubData.MorphTarget7 = 4;
	cs.VisualPropC.PropertySubData.MorphTarget8 = 4;
	cs.VisualPropC.PropertySubData.EyesColor = (sheet->EyesColor >= 0 && sheet->EyesColor < SheetMngr.nbEyesColor()) ? sheet->EyesColor : 0;
	cs.VisualPropC.PropertySubData.Tattoo = 0;
	cs.VisualPropC.PropertySubData.CharacterHeight = 7;
	cs.VisualPropC.PropertySubData.TorsoWidth = 7;
	cs.VisualPropC.PropertySubData.ArmsWidth = 7;
	cs.VisualPropC.PropertySubData.LegsWidth = 7;
	cs.VisualPropC.PropertySubData.BreastSize = 7;

	ls.push((double)(sint)sheet->Race);
	ls.push((double)(male ? 1 : 0));
	ls.push(NLMISC::toString("%" NL_I64 "u", (uint64)cs.VisualPropA.PropertyA));
	ls.push(NLMISC::toString("%" NL_I64 "u", (uint64)cs.VisualPropB.PropertyB));
	ls.push(NLMISC::toString("%" NL_I64 "u", (uint64)cs.VisualPropC.PropertyC));
	ls.push(note);
	return 6;
}

// builderLooksLoad(): the text of the saved looks file of the Builder (save/builder_looks.txt of the client), "" if there is none.
// builderLooksSave(text): writes the whole file (to a .tmp file first, then moved over the file); returns true if it worked.
// The format (one look per line, TAB separated) is the business of builder.lua.
static const char *BuilderLooksFile = "save/builder_looks.txt";

int CLuaIHMRyzom::builderLooksLoad(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "builderLooksLoad", 0);
	std::string text;
	if (CFile::fileExists(BuilderLooksFile))
	{
		try
		{
			const uint32 size = CFile::getFileSize(BuilderLooksFile);
			text.resize(size);
			NLMISC::CIFile f;
			if (f.open(BuilderLooksFile))
			{
				if (size > 0)
					f.serialBuffer((uint8 *)&text[0], size);
			}
			else
				text.clear();
		}
		catch (const NLMISC::EStream &e)
		{
			nlwarning("builderLooksLoad: %s", e.what());
			text.clear();
		}
	}
	ls.push(text);
	return 1;
}

int CLuaIHMRyzom::builderLooksSave(CLuaState &ls)
{
	const char *funcName = "builderLooksSave";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	const std::string text = ls.toString(1);
	const std::string tmp = std::string(BuilderLooksFile) + ".tmp";
	bool ok = false;
	try
	{
		if (!CFile::isExists("save"))
			CFile::createDirectory("save");
		NLMISC::COFile f;
		if (f.open(tmp))
		{
			if (!text.empty())
				f.serialBuffer((uint8 *)text.data(), (uint)text.size());
			f.close();
			ok = CFile::replaceFile(BuilderLooksFile, tmp);
		}
	}
	catch (const NLMISC::EStream &e)
	{
		nlwarning("builderLooksSave: %s", e.what());
		ok = false;
	}
	ls.push(ok);
	return 1;
}

// builderDragBot(alias, name, x, y, z, heading): tells the client which bot is selected in the Builder window (alias "" for none),
// so that a left drag on it in the world rotates / moves it (builderToolDrag in commands.cpp); an optional 7th argument: locked (no drag)
int CLuaIHMRyzom::builderDragBot(CLuaState &ls)
{
	const char *funcName = "builderDragBot";
	CLuaIHM::checkArgMin(ls, funcName, 6);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 3, LUA_TNUMBER);
	CLuaIHM::checkArgType(ls, funcName, 4, LUA_TNUMBER);
	CLuaIHM::checkArgType(ls, funcName, 5, LUA_TNUMBER);
	CLuaIHM::checkArgType(ls, funcName, 6, LUA_TNUMBER);
	// an optional 7th argument: true when the bot is locked (the server refuses every change, a drag does not start)
	const bool locked = ls.getTop() >= 7 && ls.toBoolean(7);
	builderToolSetBot(ls.toString(1), ls.toString(2), ls.toNumber(3), ls.toNumber(4), ls.toNumber(5), ls.toNumber(6), locked);
	return 0;
}

// builderDecorSelect(id): tells the client which decoration (item model placed with the Builder) is selected (0 for none), so that
// it gets the marker and a left drag on it in the world turns or moves it (builderToolDrag in commands.cpp)
int CLuaIHMRyzom::builderDecorSelect(CLuaState &ls)
{
	const char *funcName = "builderDecorSelect";
	CLuaIHM::checkArgMin(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TNUMBER);
	// an optional 2nd argument: true when the decoration is locked
	builderToolSetDecor((uint32)ls.toInteger(1), ls.getTop() >= 2 && ls.toBoolean(2));
	return 0;
}

// builderDecorInfo(sheet): the name in the language of the client of the item sheet of a decoration ("" if unknown)
int CLuaIHMRyzom::builderDecorInfo(CLuaState &ls)
{
	const char *funcName = "builderDecorInfo";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	ls.push(CDecorClient::itemName(ls.toString(1)));
	return 1;
}

// ***************************************************************************
// Dev builder tool, Items tab (builder.xml / builder.lua).
// builderItemList(filter, category, max): the item sheets of the sheet manager whose sheet name or localized name contains
//   the filter (case-insensitive for ASCII letters, "" matches all) and that belong to the category (all armour weapons materials
//   tools jewels consumables other). Returns the lines "<sheet name with .sitem>TAB<localized name>TAB<sheet id>TAB<category>"
//   (at most max, sorted by name) and the number of matching items.
// builderItemInfo(sheet): how to show an item: the worn slot kind (hat chest arms hands legs feet right left, or "" if it is not
//   worn / held), the model index of that slot, the shape name for a male and for a female
static std::string builderItemCategory(ITEMFAMILY::EItemFamily family)
{
	switch (family)
	{
	case ITEMFAMILY::ARMOR:
	case ITEMFAMILY::COSMETIC:
		return "armour";
	case ITEMFAMILY::MELEE_WEAPON:
	case ITEMFAMILY::RANGE_WEAPON:
	case ITEMFAMILY::AMMO:
	case ITEMFAMILY::SHIELD:
		return "weapons";
	case ITEMFAMILY::RAW_MATERIAL:
		return "materials";
	case ITEMFAMILY::CRAFTING_TOOL:
	case ITEMFAMILY::HARVEST_TOOL:
	case ITEMFAMILY::TAMING_TOOL:
	case ITEMFAMILY::TRAINING_TOOL:
		return "tools";
	case ITEMFAMILY::JEWELRY:
		return "jewels";
	case ITEMFAMILY::FOOD:
	case ITEMFAMILY::CONSUMABLE:
	case ITEMFAMILY::CRYSTALLIZED_SPELL:
	case ITEMFAMILY::ITEM_SAP_RECHARGE:
	case ITEMFAMILY::XP_CATALYSER:
	case ITEMFAMILY::SCROLL:
	case ITEMFAMILY::SCROLL_R2:
		return "consumables";
	default:
		return "other";
	}
}

struct CBuilderItemEntry
{
	std::string Sheet;
	std::string Name;
	std::string LowerName;
	uint32 Id;
	std::string Category;

	bool operator<(const CBuilderItemEntry &o) const
	{
		if (LowerName != o.LowerName)
			return LowerName < o.LowerName;
		return Sheet < o.Sheet;
	}
};

int CLuaIHMRyzom::builderItemList(CLuaState &ls)
{
	const char *funcName = "builderItemList";
	CLuaIHM::checkArgCount(ls, funcName, 3);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 3, LUA_TNUMBER);

	const std::string filter = NLMISC::toLowerAscii(std::string(ls.toString(1)));
	const std::string category = ls.toString(2);
	const sint maxCount = (sint)ls.toInteger(3);

	std::vector<CBuilderItemEntry> found;
	const CSheetManager::TEntitySheetMap &sheets = SheetMngr.getSheets();
	for (CSheetManager::TEntitySheetMap::const_iterator it = sheets.begin(); it != sheets.end(); ++it)
	{
		const CItemSheet *item = dynamic_cast<const CItemSheet *>(it->second.EntitySheet);
		if (item == nullptr || it->second.EntitySheet->Type != CEntitySheet::ITEM)
			continue;

		CBuilderItemEntry e;
		e.Category = builderItemCategory(item->Family);
		if (category != "all" && !category.empty() && e.Category != category)
			continue;

		e.Sheet = it->first.toString();
		const char *name = STRING_MANAGER::CStringManagerClient::getItemLocalizedName(it->first);
		e.Name = name != nullptr ? name : "";
		e.LowerName = NLMISC::toLowerAscii(e.Name);
		if (!filter.empty() && NLMISC::toLowerAscii(e.Sheet).find(filter) == std::string::npos && e.LowerName.find(filter) == std::string::npos)
			continue;

		e.Id = it->first.asInt();
		found.push_back(e);
	}
	std::sort(found.begin(), found.end());

	std::string out;
	for (size_t i = 0; i < found.size() && (sint)i < maxCount; ++i)
		out += NLMISC::toString("%s\t%s\t%u\t%s\n", found[i].Sheet.c_str(), found[i].Name.c_str(), (uint)found[i].Id, found[i].Category.c_str());
	ls.push(out);
	ls.push((double)found.size());
	return 2;
}

// builderTitleList(filter, max): the NPC title ids of the client (title_words_<language>.txt) whose id or localized text contains
//   the filter (case-insensitive for ASCII letters, "" matches all), as the lines "<id>TAB<localized text>" sorted by text (at most
//   max), and the number of matches. Dev builder tool, NPC tab.
struct CBuilderTitleEntry
{
	std::string Id, Name, LowerName;
	bool operator<(const CBuilderTitleEntry &o) const
	{
		if (LowerName != o.LowerName)
			return LowerName < o.LowerName;
		return Id < o.Id;
	}
};

int CLuaIHMRyzom::builderTitleList(CLuaState &ls)
{
	const char *funcName = "builderTitleList";
	CLuaIHM::checkArgCount(ls, funcName, 2);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TNUMBER);

	const std::string filter = NLMISC::toLowerAscii(std::string(ls.toString(1)));
	const sint maxCount = (sint)ls.toInteger(2);

	std::vector<std::string> ids;
	STRING_MANAGER::CStringManagerClient::getTitleIds(ClientCfg.LanguageCode, ids);

	std::vector<CBuilderTitleEntry> found;
	for (size_t i = 0; i < ids.size(); ++i)
	{
		CBuilderTitleEntry e;
		e.Id = ids[i];
		e.Name = STRING_MANAGER::CStringManagerClient::getTitleLocalizedName(e.Id, false);
		e.LowerName = NLMISC::toLowerAscii(e.Name);
		if (!filter.empty() && NLMISC::toLowerAscii(e.Id).find(filter) == std::string::npos && e.LowerName.find(filter) == std::string::npos)
			continue;
		found.push_back(e);
	}
	std::sort(found.begin(), found.end());

	std::string out;
	for (size_t i = 0; i < found.size() && (sint)i < maxCount; ++i)
		out += NLMISC::toString("%s\t%s\n", found[i].Id.c_str(), found[i].Name.c_str());
	ls.push(out);
	ls.push((double)found.size());
	return 2;
}

int CLuaIHMRyzom::builderItemInfo(CLuaState &ls)
{
	const char *funcName = "builderItemInfo";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);

	std::string kind;
	uint index = 0;
	std::string shape, shapeFemale;

	const CSheetId id(std::string(ls.toString(1)));
	if (id != CSheetId::Unknown)
	{
		CItemSheet *item = dynamic_cast<CItemSheet *>(SheetMngr.get(id));
		if (item != nullptr)
		{
			shape = item->getShape();
			shapeFemale = item->getShapeFemale();
			const CSheetManager::TVisualSlotItemArray *vs = SheetMngr.getVSItems(item);
			if (vs != nullptr)
			{
				for (size_t i = 0; i < vs->size() && kind.empty(); ++i)
				{
					switch ((*vs)[i].first)
					{
					case SLOTTYPE::HEAD_SLOT: kind = "hat"; break;
					case SLOTTYPE::CHEST_SLOT: kind = "chest"; break;
					case SLOTTYPE::ARMS_SLOT: kind = "arms"; break;
					case SLOTTYPE::HANDS_SLOT: kind = "hands"; break;
					case SLOTTYPE::LEGS_SLOT: kind = "legs"; break;
					case SLOTTYPE::FEET_SLOT: kind = "feet"; break;
					case SLOTTYPE::RIGHT_HAND_SLOT: kind = "right"; break;
					case SLOTTYPE::LEFT_HAND_SLOT: kind = "left"; break;
					default: break;
					}
					if (!kind.empty())
						index = (*vs)[i].second;
				}
			}
		}
	}
	ls.push(kind);
	ls.push((double)index);
	ls.push(shape);
	ls.push(shapeFemale);
	// the name of the item in the language of the client ("" if unknown), for the list of the items for sale
	std::string name;
	if (id != CSheetId::Unknown)
	{
		const char *n = STRING_MANAGER::CStringManagerClient::getItemLocalizedName(id);
		if (n != nullptr)
			name = n;
	}
	ls.push(name);
	return 5;
}

// ***************************************************************************
// builderObjectInfo(sheet): Objects tab of the dev builder. For a creature sheet (with or without ".creature"): the name in the
// language of the client ("" if the client has none) and the shape of the object (the body of the sheet, "" if none)
int CLuaIHMRyzom::builderObjectInfo(CLuaState &ls)
{
	const char *funcName = "builderObjectInfo";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);

	std::string sheet = NLMISC::toLowerAscii(std::string(ls.toString(1)));
	if (sheet.find('.') == std::string::npos)
		sheet += ".creature";

	std::string name, shape;
	const CSheetId id(sheet);
	if (id != CSheetId::Unknown)
	{
		const CCharacterSheet *ch = dynamic_cast<const CCharacterSheet *>(SheetMngr.get(id));
		if (ch != nullptr)
			shape = ch->Body.getItem();
		const char *n = STRING_MANAGER::CStringManagerClient::getCreatureLocalizedName(id);
		if (n != nullptr && n[0] != 0 && strncmp(n, "<NotExist:", 10) != 0)
			name = n;
	}
	ls.push(name);
	ls.push(shape);
	return 2;
}

// ***************************************************************************
// builderMobInfo(sheet): Mobs tab of the dev builder. For a creature sheet (with or without ".creature"): the name in the language
// of the client ("" if none), the shapes of the creature (the body parts of the sheet, separated by ",": body, legs, arms, hands,
// feet, head, face; an item of the sheet gives its shape, "" when a part has none), and the animations the creature can play when
// the server puts it in a mode (separated by ",": eat, rest, alert, hungry, sit): the ones whose animation set
// "<animset base name>_<mode>__" exists on the client, like CCharacterCL::computeAnimSet looks for it.
int CLuaIHMRyzom::builderMobInfo(CLuaState &ls)
{
	const char *funcName = "builderMobInfo";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);

	std::string sheet = NLMISC::toLowerAscii(std::string(ls.toString(1)));
	if (sheet.find('.') == std::string::npos)
		sheet += ".creature";

	std::string name, shapes, anims;
	const CSheetId id(sheet);
	if (id != CSheetId::Unknown)
	{
		const CCharacterSheet *ch = dynamic_cast<const CCharacterSheet *>(SheetMngr.get(id));
		if (ch != nullptr)
		{
			const CCharacterSheet::CEquipment *parts[] = { &ch->Body, &ch->Legs, &ch->Arms, &ch->Hands, &ch->Feet, &ch->Head, &ch->Face };
			for (uint i = 0; i < sizeof(parts) / sizeof(parts[0]); ++i)
			{
				std::string shape = parts[i]->getItem();
				const std::string ext = NLMISC::CFile::getExtension(shape);
				if (ext == "item" || ext == "sitem")
				{
					// an equipment item: the shape of that item
					std::string itemShape;
					const CSheetId itemId(shape);
					if (itemId != CSheetId::Unknown)
					{
						const CItemSheet *item = dynamic_cast<const CItemSheet *>(SheetMngr.get(itemId));
						if (item != nullptr)
							itemShape = item->getShape();
					}
					shape = itemShape;
				}
				if (shape == "none.shape")
					shape.clear();
				if (i > 0)
					shapes += ",";
				shapes += shape;
			}

			const std::string base = ch->getAnimSetBaseName();
			if (EAM != nullptr && !base.empty())
			{
				const MBEHAV::EMode modes[] = { MBEHAV::EAT, MBEHAV::REST, MBEHAV::ALERT, MBEHAV::HUNGRY, MBEHAV::SIT };
				for (uint i = 0; i < sizeof(modes) / sizeof(modes[0]); ++i)
				{
					std::string animName;
					if (!mode2Anim(modes[i], animName))
						continue;
					if (EAM->getAnimSet(base + "_" + animName + "__") == nullptr)
						continue;
					if (!anims.empty())
						anims += ",";
					anims += NLMISC::toLowerAscii(MBEHAV::modeToString(modes[i]));
				}
			}
			// a homin (an NPC with a race): the sit and rest postures are the ones the server puts it in (equipment MODE and ANIMS); the
			// animation sets looked for above are the ones of creatures
			if (anims.empty())
			{
				const EGSPD::CPeople::TPeople race = ch->Race;
				if (race == EGSPD::CPeople::Fyros || race == EGSPD::CPeople::Matis || race == EGSPD::CPeople::Tryker
					|| race == EGSPD::CPeople::Zorai || race == EGSPD::CPeople::Karavan || race == EGSPD::CPeople::Kami)
					anims = "rest,sit";
			}
		}
		const char *n = STRING_MANAGER::CStringManagerClient::getCreatureLocalizedName(id);
		if (n != nullptr && n[0] != 0 && strncmp(n, "<NotExist:", 10) != 0)
			name = n;
	}
	ls.push(name);
	ls.push(shapes);
	ls.push(anims);
	return 3;
}

// ***************************************************************************
int CLuaIHMRyzom::getTargetSlot(CLuaState &ls)
{
	uint32 slot = (uint32)getTargetSlotNr();
	ls.push(slot);
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getSlotDataSetId(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getSlotDataSetId", 1);
	CLuaIHM::checkArgType(ls, "getSlotDataSetId", 1, LUA_TNUMBER);

	uint32 slot = (uint32)ls.toInteger(1);
	CEntityCL *e = getSlotEntity(slot);
	string id = toString(e->dataSetId());
	ls.push(id);
	return 1;
}

int CLuaIHMRyzom::getClientCfgVar(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getClientCfgVar)
	const char *funcName = "getClientCfgVar";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	std::string varName = ls.toString(1);

	CConfigFile::CVar *v = ClientCfg.ConfigFile.getVarPtr(varName);

	if (!v) return 0;

	if (v->size() == 1)
	{
		switch (v->Type)
		{
		case CConfigFile::CVar::T_REAL:
			ls.push(v->asDouble());
			return 1;
			break;

		case CConfigFile::CVar::T_STRING:
			ls.push(v->asString());
			return 1;
			break;

		default: // handle both T_INT && T_BOOL
		case CConfigFile::CVar::T_INT:
			ls.push(v->asInt());
			return 1;
			break;
		}
	}
	else
	{
		ls.newTable();
		CLuaObject result(ls);
		uint count = 0;

		for (uint i = 0; i < v->StrValues.size(); i++)
		{
			result.setValue(toString(count).c_str(), v->StrValues[i]);
			count++;
		}

		for (uint i = 0; i < v->IntValues.size(); i++)
		{
			result.setValue(toString(count).c_str(), (sint32)v->IntValues[i]);
			count++;
		}

		for (uint i = 0; i < v->RealValues.size(); i++)
		{
			result.setValue(toString(count).c_str(), (double)v->RealValues[i]);
			count++;
		}

		result.push();
		return 1;
	}

	return 0;
}

int CLuaIHMRyzom::displaySystemInfo(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_displaySystemInfo)
	const char *funcName = "displaySystemInfo";
	CLuaIHM::checkArgCount(ls, funcName, 2);
#ifdef RYZOM_LUA_UCSTRING
	CLuaIHM::checkArgTypeUCString(ls, funcName, 1);
#else
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
#endif
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TSTRING);
#ifdef RYZOM_LUA_UCSTRING
	std::string msg;
	nlverify(CLuaIHM::getUCStringOnStack(ls, 1, msg));
#endif
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
#ifdef RYZOM_LUA_UCSTRING
	pIM->displaySystemInfo(msg, ls.toString(2));
#else
	pIM->displaySystemInfo(ls.toString(1), ls.toString(2));
#endif
	return 0;
}

int CLuaIHMRyzom::setWeatherValue(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_setWeatherValue)
	const char *funcName = "setWeatherValue";
	CLuaIHM::checkArgMin(ls, funcName, 1);
	CLuaIHM::checkArgMax(ls, funcName, 2);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TBOOLEAN);
	//	bool autoWeather = ls.toBoolean(1);
	ClientCfg.ManualWeatherSetup = !ls.toBoolean(1);

	if (ls.getTop() == 2)
	{
		CLuaIHM::checkArgType(ls, funcName, 2, LUA_TNUMBER);
		ManualWeatherValue = (float) ls.toNumber(2);
	}

	return 0;
}

int CLuaIHMRyzom::getWeatherValue(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getWeatherValue)
	const char *funcName = "getWeatherValue";
	CLuaIHM::checkArgCount(ls, funcName, 0);
	uint64 currDay = RT.getRyzomDay();
	float currHour = (float) RT.getRyzomTime();
	float weather = 0.f;
	if (ContinentMngr.cur())
	{
		weather = ::getBlendedWeather(currDay, currHour, *WeatherFunctionParams, ContinentMngr.cur()->WeatherFunction);
	}

	ls.push(weather);
	return 1;
}

int	CLuaIHMRyzom::getUICaller(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getUICaller)
	CLuaStackChecker lsc(&ls,    1);

	// params: none.
	// return: CInterfaceElement*  (nil if error)
	CInterfaceElement *pIE = CHandlerLUA::getUICaller();

	if (!pIE)
	{
		ls.pushNil();
		debugInfo(toString("getUICaller(): No UICaller found. return Nil"));
	}
	else
	{
		CLuaIHM::pushUIOnStack(ls,    pIE);
	}

	return 1;
}

// ***************************************************************************
int	CLuaIHMRyzom::getIndexInDB(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getIndexInDB)
	CLuaStackChecker lsc(&ls,    1);

	// params: CDBCtrlSheet*
	// return: index in DB of a dbctrlsheet  (empty if error)
	CLuaIHM::checkArgCount(ls,    "getIndexInDB",    1);
	CLuaIHM::check(ls,   CLuaIHM::isUIOnStack(ls,   1),    "getIndexInDB() requires a UI object in param 1");

	// retrieve args
	CInterfaceElement *pIE = CLuaIHM::getUIOnStack(ls,    1);
	CDBCtrlSheet *pCS = dynamic_cast<CDBCtrlSheet*>(pIE);

	// get the index in db
	if (pCS)
		ls.push(pCS->getIndexInDB());
	else
		ls.push((sint)0);

	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::createGroupInstance(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_createGroupInstance)
	const char *funcName = "createGroupInstance";
	CLuaIHM::checkArgCount(ls, funcName, 3);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 3, LUA_TTABLE);
	std::vector<std::pair<std::string, std::string> > templateParams;
	CLuaObject params;
	params.pop(ls);
	ENUM_LUA_TABLE(params, it)
	{
		if (!it.nextKey().isString())
		{
			nlwarning("%s : bad key encountered with type %s, string expected.", funcName, it.nextKey().getTypename());
			continue;
		}

		if (!it.nextValue().isString())
		{
			nlwarning("%s : bad value encountered with type %s for key %s, string expected.", funcName, it.nextValue().getTypename(), it.nextKey().toString().c_str());
			continue;
		}

		templateParams.push_back(std::pair<std::string, std::string>(it.nextKey().toString(), it.nextValue().toString())); // strange compilation bug here when I use std::make_pair ... :(
	}
	CInterfaceManager *im = CInterfaceManager::getInstance();
	CInterfaceGroup *result = CWidgetManager::getInstance()->getParser()->createGroupInstance(ls.toString(1), ls.toString(2), templateParams);

	if (!result)
	{
		ls.pushNil();
	}
	else
	{
		CLuaIHM::pushUIOnStack(ls, result);
	}

	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::createRootGroupInstance(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_createGroupInstance)
	const char *funcName = "createRootGroupInstance";
	CLuaIHM::checkArgCount(ls, funcName, 3);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 3, LUA_TTABLE);
	std::vector<std::pair<std::string, std::string> > templateParams;
	CLuaObject params;
	params.pop(ls);
	ENUM_LUA_TABLE(params, it)
	{
		if (!it.nextKey().isString())
		{
			nlwarning("%s : bad key encountered with type %s, string expected.", funcName, it.nextKey().getTypename());
			continue;
		}

		if (!it.nextValue().isString())
		{
			nlwarning("%s : bad value encountered with type %s for key %s, string expected.", funcName, it.nextValue().getTypename(), it.nextKey().toString().c_str());
			continue;
		}

		templateParams.push_back(std::pair<std::string, std::string>(it.nextKey().toString(), it.nextValue().toString())); // strange compilation bug here when I use std::make_pair ... :(
	}
	CInterfaceManager *im = CInterfaceManager::getInstance();
	CInterfaceGroup *result = CWidgetManager::getInstance()->getParser()->createGroupInstance(ls.toString(1), "ui:interface:" + string(ls.toString(2)), templateParams);

	if (!result)
	{
		ls.pushNil();
	}
	else
	{
		result->setId("ui:interface:" + string(ls.toString(2)));
		result->updateCoords();
		CWidgetManager::getInstance()->addWindowToMasterGroup("ui:interface", result);
		CInterfaceGroup *pRoot = dynamic_cast<CInterfaceGroup*>(CWidgetManager::getInstance()->getElementFromId("ui:interface"));
		result->setParent(pRoot);

		if (pRoot)
			pRoot->addGroup(result);

		result->setActive(true);
		CLuaIHM::pushUIOnStack(ls, result);
	}

	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::createUIElement(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_createUIElement)
	const char *funcName = "addUIElement";
	CLuaIHM::checkArgCount(ls, funcName, 3);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 3, LUA_TTABLE);
	std::vector<std::pair<std::string, std::string> > templateParams;
	CLuaObject params;
	params.pop(ls);
	ENUM_LUA_TABLE(params, it)
	{
		if (!it.nextKey().isString())
		{
			nlwarning("%s : bad key encountered with type %s, string expected.", funcName, it.nextKey().getTypename());
			continue;
		}

		if (!it.nextValue().isString())
		{
			nlwarning("%s : bad value encountered with type %s for key %s, string expected.", funcName, it.nextValue().getTypename(), it.nextKey().toString().c_str());
			continue;
		}

		templateParams.push_back(std::pair<std::string, std::string>(it.nextKey().toString(), it.nextValue().toString())); // strange compilation bug here when I use std::make_pair ... :(
	}
	CInterfaceManager *im = CInterfaceManager::getInstance();
	CInterfaceElement *result = CWidgetManager::getInstance()->getParser()->createUIElement(ls.toString(1), ls.toString(2), templateParams);

	if (!result)
	{
		ls.pushNil();
	}
	else
	{
		CLuaIHM::pushUIOnStack(ls, result);
	}

	return 1;
}


// ***************************************************************************
int CLuaIHMRyzom::displayBubble(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_createUIElement)
	const char *funcName = "displayBubble";
	CLuaIHM::checkArgCount(ls, funcName, 3);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TNUMBER);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 3, LUA_TTABLE);
	std::vector<std::string> strs;
	std::vector<std::string> links;
	CLuaObject params;
	params.pop(ls);
	ENUM_LUA_TABLE(params, it)
	{
		if (!it.nextKey().isString())
		{
			nlwarning("%s : bad key encountered with type %s, string expected.", funcName, it.nextKey().getTypename());
			continue;
		}

		if (!it.nextValue().isString())
		{
			nlwarning("%s : bad value encountered with type %s for key %s, string expected.", funcName, it.nextValue().getTypename(), it.nextKey().toString().c_str());
			continue;
		}

		links.push_back(it.nextValue().toString());
		strs.push_back(it.nextKey().toString());
	}

	InSceneBubbleManager.webIgChatOpen((uint32)ls.toInteger(1), ls.toString(2), strs, links);

	return 1;
}

int CLuaIHMRyzom::launchContextMenuInGame(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_launchContextMenuInGame)
	CLuaStackChecker lsc(&ls);
	CLuaIHM::checkArgCount(ls,    "launchContextMenuInGame",    1);
	CLuaIHM::check(ls,   ls.isString(1),    "launchContextMenuInGame() requires a string in param 1");
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	pIM->launchContextMenuInGame(ls.toString(1));
	return 0;
}

// ***************************************************************************
int CLuaIHMRyzom::parseInterfaceFromString(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_parseInterfaceFromString)
	CLuaStackChecker lsc(&ls,    1);
	CLuaIHM::checkArgCount(ls,    "parseInterfaceFromString",    1);
	CLuaIHM::check(ls,   ls.isString(1),    "parseInterfaceFromString() requires a string in param 1");
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	std::vector<std::string> script(1);
	script[0] = ls.toString(1);
	ls.push(pIM->parseInterface(script,    true,    false));
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::updateAllLocalisedElements(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_updateAllLocalisedElements)
	TTime startTime = CTime::getLocalTime();
	//
	CLuaStackChecker lsc(&ls);
	CLuaIHM::checkArgCount(ls,    "updateAllLocalisedElements",    0);
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	CWidgetManager::getInstance()->updateAllLocalisedElements();
	//
	TTime endTime = CTime::getLocalTime();

	if (ClientCfg.R2EDVerboseParseTime)
	{
		nlinfo("%.2f seconds for 'updateAllLocalisedElements'", (endTime - startTime) / 1000.f);
	}

	return 0;
}

// ***************************************************************************
int CLuaIHMRyzom::getCompleteIslands(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getCompleteIslands)
	const char *funcName = "getCompleteIslands";
	CLuaIHM::checkArgCount(ls, funcName, 0);

	ls.newTable();
	CLuaObject result(ls);

	// load entryPoints
	CScenarioEntryPoints scenarioEntryPoints = CScenarioEntryPoints::getInstance();
	const CScenarioEntryPoints::TCompleteIslands &islands =  scenarioEntryPoints.getCompleteIslands();

	CScenarioEntryPoints::TCompleteIslands::const_iterator island(islands.begin()), lastIsland(islands.end());

	for (; island != lastIsland ; ++island)
	{
		ls.newTable();
		CLuaObject islandTable(ls);
		islandTable.setValue("continent", island->Continent);
		islandTable.setValue("xmin", island->XMin);
		islandTable.setValue("ymin", island->YMin);
		islandTable.setValue("xmax", island->XMax);
		islandTable.setValue("ymax", island->YMax);

		ls.newTable();
		CLuaObject entrypointsTable(ls);

		for (uint e = 0; e < island->EntryPoints.size(); e++)
		{
			const CScenarioEntryPoints::CShortEntryPoint &entryPoint = island->EntryPoints[e];
			ls.newTable();
			CLuaObject entrypointTable(ls);
			entrypointTable.setValue("x", entryPoint.X);
			entrypointTable.setValue("y", entryPoint.Y);

			entrypointsTable.setValue(entryPoint.Location, entrypointTable);
		}

		islandTable.setValue("entrypoints", entrypointsTable);

		result.setValue(island->Island, islandTable);
	}

	result.push();

	return 1;
}

// ***************************************************************************
// Classic+ achievements: { categories = { {id, name, icon, done, total}, ... }, entries = { {id, name, description,
// category, icon, progress, target, done, doneDate, doneDateText, doneBy, title, titleName, share}, ... }, done, total }
// (share: tenths of a percent of the players that completed it, -1 if the server did not say)
int CLuaIHMRyzom::getAchievements(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getAchievements)
	CLuaIHM::checkArgCount(ls, "getAchievements", 0);

	const CAchievementListMsg &list = CAchievements::get();

	// arrays are built on the stack: CLuaObject only sets string keys
	ls.newTable();                                  // result

	ls.push("categories");
	ls.newTable();                                  // result, "categories", categories
	uint totalDone = 0;
	for (uint c = 0; c < list.Categories.size(); ++c)
	{
		const CAchievementMsg::SCategory &cat = list.Categories[c];
		uint done = 0, total = 0;
		for (uint i = 0; i < list.Entries.size(); ++i)
		{
			if (list.Entries[i].Category != cat.Id) continue;
			++total;
			if (list.Entries[i].State.DoneDate != 0) ++done;
		}
		totalDone += done;

		ls.newTable();
		CLuaObject t(ls);
		t.setValue("id", cat.Id);
		t.setValue("name", CAchievements::categoryName(cat.Id));
		t.setValue("icon", cat.Icon);
		t.setValue("done", (double)done);
		t.setValue("total", (double)total);
		ls.push((double)(c + 1));
		t.push();
		ls.setTable(-3);
	}
	ls.setTable(-3);

	ls.push("entries");
	ls.newTable();
	for (uint i = 0; i < list.Entries.size(); ++i)
	{
		const CAchievementMsg::SEntry &e = list.Entries[i];
		ls.newTable();
		CLuaObject t(ls);
		t.setValue("id", e.State.Id);
		t.setValue("name", CAchievements::name(e.State.Id));
		t.setValue("description", CAchievements::description(e.State.Id));
		t.setValue("category", e.Category);
		t.setValue("icon", e.Icon);
		t.setValue("progress", (double)e.State.Progress);
		t.setValue("target", (double)e.Target);
		t.setValue("done", e.State.DoneDate != 0);
		t.setValue("doneDate", (double)e.State.DoneDate);
		t.setValue("doneDateText", CAchievements::dateText(e.State.DoneDate));
		t.setValue("doneBy", e.State.DoneByName);
		t.setValue("share", e.State.Permille == CAchievementMsg::SProgress::NoShare ? -1.0 : (double)e.State.Permille);
		t.setValue("title", (double)e.Title);
		t.setValue("titleName", CAchievements::titleName(e.Title));
		t.setValue("points", (double)e.Points);
		ls.push((double)(i + 1));
		t.push();
		ls.setTable(-3);
	}
	ls.setTable(-3);

	ls.push("done");
	ls.push((double)totalDone);
	ls.setTable(-3);
	ls.push("total");
	ls.push((double)list.Entries.size());
	ls.setTable(-3);
	return 1;
}

// ***************************************************************************
// Classic+ Bestiary: asks the server for the info of a companion ticket of the Bestiary inventory (its beast, name, roles and
// levels are in the item info) and redraws the window when it arrives
class CBestiaryInfoWaiter : public IItemInfoWaiter
{
public:
	bool Pending;

	CBestiaryInfoWaiter() : Pending(false) {}

	virtual void infoReceived() NL_OVERRIDE
	{
		getInventory().removeItemInfoWaiter(this);
		Pending = false;
		CInterfaceGroup *win = dynamic_cast<CInterfaceGroup *>(CWidgetManager::getInstance()->getElementFromId("ui:interface:bestiary"));
		CInterfaceGroup *detail = dynamic_cast<CInterfaceGroup *>(CWidgetManager::getInstance()->getElementFromId("ui:interface:bestiary_detail"));
		if ((win != NULL && win->getActive()) || (detail != NULL && detail->getActive()))
			CLuaManager::getInstance().executeLuaScript("game:bestiaryRefresh()", false);
	}
};

// one waiter per Bestiary slot (kept: the inventory manager holds pointers to them)
static std::map<uint, CBestiaryInfoWaiter> BestiaryInfoWaiters;

// ***************************************************************************
// Classic+ Bestiary: the habitat of a creature sheet ("chdfa1.creature"): the 4th letter is its ecosystem ("forest", "desert",
// "jungle", "lakes", "primeroots"), "" for any other
static const char *bestiaryHabitat(const std::string &sheet)
{
	if (sheet.size() > 3)
	{
		switch (sheet[3])
		{
		case 'f': return "forest";
		case 'd': return "desert";
		case 'j': return "jungle";
		case 'l': return "lakes";
		case 'p': return "primeroots";
		}
	}
	return "";
}

// ***************************************************************************
// Classic+ Bestiary: the companion tickets of the Bestiary inventory (INVENTORY:BESTIARY, the tickets the player stored there
// by dragging them from the bag; none of the bag), as an array of { slot (index in the Bestiary inventory), ticketSheet, beastSheet
// ("chdfa1.creature"), name (the name the owner gave, else the species), speciesName, creatureLevel, roles (bits of the item
// info: bit 7 predator), maxLevel, levels {3}, xp {3}, xpNext {3}, tamedDate, tamedDateText, habitat ("forest", "desert",
// "jungle", "lakes", "primeroots" or "": from the 4th letter of the creature sheet), infoKnown }. The item info is asked for
// the tickets that have none yet (infoKnown false until it arrives): game:bestiaryRefresh() is called when it does.
// This is the one place the Bestiary reads its data from.
int CLuaIHMRyzom::getCompanionTickets(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getCompanionTickets", 0);

	NLGUI::CDBManager *db = NLGUI::CDBManager::getInstance();
	ls.newTable();                                  // result
	uint n = 0;
	for (uint slot = 0; slot < MAX_BESTIARYINV_ENTRIES; ++slot)
	{
		const std::string base = "SERVER:INVENTORY:BESTIARY:" + toString(slot);
		CCDBNodeLeaf *sheetLeaf = db->getDbProp(base + ":SHEET", false);
		if (sheetLeaf == NULL || sheetLeaf->getValue32() == 0)
			continue;
		const CSheetId ticketId((uint32)sheetLeaf->getValue32());
		const CItemSheet *item = dynamic_cast<const CItemSheet *>(SheetMngr.get(ticketId));
		if (item == NULL || item->ItemType != ITEM_TYPE::COMPANION_TICKET)
			continue;

		// the item info: asked for once, when the server has a version we do not have
		const uint slotId = getInventory().getItemSlotId("SERVER:INVENTORY:BESTIARY", slot);
		if (!getInventory().isItemInfoUpToDate(slotId))
		{
			CBestiaryInfoWaiter &waiter = BestiaryInfoWaiters[slotId];
			waiter.ItemSlotId = slotId;
			waiter.ItemSheet = (uint)sheetLeaf->getValue32();
			if (!waiter.Pending)
			{
				waiter.Pending = true;
				getInventory().addItemInfoWaiter(&waiter);
			}
		}
		const bool known = getInventory().isItemInfoUpToDate(slotId) && getInventory().getItemInfo(slotId).IsCompanion;
		const CClientItemInfo &info = getInventory().getItemInfo(slotId);

		// the beast: the index of the ENCHANT leaf (known without the item info), else the one of the item info
		CSheetId beast = CSheetId::Unknown;
		if (CCDBNodeLeaf *enchant = db->getDbProp(base + ":ENCHANT", false))
			beast = CCompanionTicketIcons::instance().getBeast((uint)std::max<sint32>(0, enchant->getValue32()));
		if (beast == CSheetId::Unknown && known)
			beast = info.CompanionBeast;
		const std::string beastSheet = beast != CSheetId::Unknown ? beast.toString() : std::string();

		const CCharacterSheet *beastData = beast != CSheetId::Unknown ? dynamic_cast<const CCharacterSheet *>(SheetMngr.get(beast)) : NULL;
		std::string species;
		if (beast != CSheetId::Unknown)
		{
			const char *localized = STRING_MANAGER::CStringManagerClient::getCreatureLocalizedName(beast);
			species = (localized != NULL && *localized != 0) ? std::string(localized) : beastSheet.substr(0, beastSheet.find('.'));
		}

		// the name the owner gave: the one of the item info, else the string of the item (NAMEID leaf), else the species
		std::string name;
		if (known)
			name = info.CompanionName;
		if (name.empty())
		{
			CCDBNodeLeaf *nameLeaf = db->getDbProp(base + ":NAMEID", false);
			if (nameLeaf != NULL && nameLeaf->getValue32() != 0)
				STRING_MANAGER::CStringManagerClient::instance()->getDynString((uint32)nameLeaf->getValue32(), name);
		}
		if (name.empty())
			name = species;

		const char *habitat = bestiaryHabitat(beastSheet);

		ls.push((double)(++n));
		ls.newTable();
		ls.push("slot"); ls.push((double)slot); ls.setTable(-3);
		ls.push("ticketSheet"); ls.push(ticketId.toString()); ls.setTable(-3);
		ls.push("beastSheet"); ls.push(beastSheet); ls.setTable(-3);
		ls.push("name"); ls.push(name); ls.setTable(-3);
		ls.push("speciesName"); ls.push(species); ls.setTable(-3);
		ls.push("creatureLevel"); ls.push((double)(beastData != NULL ? beastData->Level : 0)); ls.setTable(-3);
		ls.push("roles"); ls.push((double)(known ? info.CompanionRoles : 0)); ls.setTable(-3);
		ls.push("maxLevel"); ls.push((double)(known ? info.CompanionMaxLevel : 0)); ls.setTable(-3);
		ls.push("levels");
		ls.newTable();
		for (uint k = 0; k < CItemInfos::NbCompanionSkills; ++k)
		{
			ls.push((double)(k + 1)); ls.push((double)(known ? info.CompanionLevel[k] : 0)); ls.setTable(-3);
		}
		ls.setTable(-3);
		ls.push("xp");
		ls.newTable();
		for (uint k = 0; k < CItemInfos::NbCompanionSkills; ++k)
		{
			ls.push((double)(k + 1)); ls.push((double)(known ? info.CompanionXp[k] : 0)); ls.setTable(-3);
		}
		ls.setTable(-3);
		ls.push("xpNext");
		ls.newTable();
		for (uint k = 0; k < CItemInfos::NbCompanionSkills; ++k)
		{
			ls.push((double)(k + 1)); ls.push((double)(known ? info.CompanionXpNext[k] : 0)); ls.setTable(-3);
		}
		ls.setTable(-3);
		const uint32 tamed = known ? info.CompanionTamedDate : 0;
		ls.push("tamedDate"); ls.push((double)tamed); ls.setTable(-3);
		ls.push("tamedDateText"); ls.push(CAchievements::dateText(tamed)); ls.setTable(-3);
		ls.push("habitat"); ls.push(habitat); ls.setTable(-3);
		ls.push("kills"); ls.push((double)(known ? info.CompanionKills : 0)); ls.setTable(-3);
		ls.push("infoKnown"); ls.push(known); ls.setTable(-3);
		ls.setTable(-3);                            // result[n] = the ticket
	}
	return 1;
}

// ***************************************************************************
// Classic+ Bestiary: what is known of a creature sheet ("chdfa1.creature"): { speciesName, level, race, habitat (as in
// getCompanionTickets), predator (a carnivore: it is subdued, not tamed), damageTypes = { localized names of the damage types
// of its melee attacks }, protections = { {key, name, factor (percent), max} x10 (piercing, slashing, blunt, rot, acid, cold,
// fire, poison, electricity, shock) }, resists = { {key, name, value, immune} x13 (fear, sleep, stun, root, blind, snare, slow,
// acid, cold, electricity, fire, poison, rot) } }; nil when the sheet is unknown.
int CLuaIHMRyzom::getCreatureInfo(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getCreatureInfo", 1);
	CLuaIHM::checkArgType(ls, "getCreatureInfo", 1, LUA_TSTRING);
	const std::string sheetName = ls.toString(1);

	const CSheetId id(sheetName);
	const CCharacterSheet *sheet = id != CSheetId::Unknown ? dynamic_cast<const CCharacterSheet *>(SheetMngr.get(id)) : NULL;
	if (sheet == NULL)
	{
		ls.pushNil();
		return 1;
	}

	// the names of the damage types of the protections (dt keys) and of the resists (dt keys, uiFear, uiBestiaryRes...)
	static const char *protectionKeys[CCharacterSheet::NumProtections] = { "piercing", "slashing", "blunt", "rot", "acid", "cold", "fire", "poison", "electricity", "shock" };
	static const char *protectionLabels[CCharacterSheet::NumProtections] = { "dtPIERCING", "dtSLASHING", "dtBLUNT", "dtROT", "dtACID", "dtCOLD", "dtFIRE", "dtPOISON", "dtELECTRICITY", "dtSHOCK" };
	static const char *resistKeys[CCharacterSheet::NumResists] = { "fear", "sleep", "stun", "root", "blind", "snare", "slow", "acid", "cold", "electricity", "fire", "poison", "rot" };
	static const char *resistLabels[CCharacterSheet::NumResists] = { "uiFear", "uiBestiaryResSleep", "uiBestiaryResStun", "uiBestiaryResRoot", "uiBestiaryResBlind", "uiBestiaryResSnare", "uiBestiaryResSlow", "dtACID", "dtCOLD", "dtELECTRICITY", "dtFIRE", "dtPOISON", "dtROT" };
	static const char *damageLabels[DMGTYPE::NBTYPES] = { "dtSLASHING", "dtPIERCING", "dtBLUNT", "dtROT", "dtACID", "dtCOLD", "dtFIRE", "dtPOISON", "dtELECTRICITY", "dtSHOCK" };

	const std::string beastSheet = id.toString();
	const char *localized = STRING_MANAGER::CStringManagerClient::getCreatureLocalizedName(id);
	const std::string species = (localized != NULL && *localized != 0) ? std::string(localized) : beastSheet.substr(0, beastSheet.find('.'));

	ls.newTable();                                  // result
	ls.push("speciesName"); ls.push(species); ls.setTable(-3);
	ls.push("level"); ls.push((double)sheet->Level); ls.setTable(-3);
	ls.push("race"); ls.push(std::string(EGSPD::CPeople::toString(sheet->Race))); ls.setTable(-3);
	ls.push("habitat"); ls.push(bestiaryHabitat(beastSheet)); ls.setTable(-3);
	ls.push("predator"); ls.push(TAMING::beastClass(sheet->Race) == TAMING::Carnivore); ls.setTable(-3);

	ls.push("damageTypes");
	ls.newTable();
	uint n = 0;
	for (uint t = 0; t < (uint)DMGTYPE::NBTYPES; ++t)
	{
		if ((sheet->DamageTypes & (1u << t)) == 0)
			continue;
		ls.push((double)(++n)); ls.push(CI18N::get(damageLabels[t])); ls.setTable(-3);
	}
	ls.setTable(-3);

	ls.push("protections");
	ls.newTable();
	for (uint i = 0; i < (uint)CCharacterSheet::NumProtections; ++i)
	{
		ls.push((double)(i + 1));
		ls.newTable();
		ls.push("key"); ls.push(protectionKeys[i]); ls.setTable(-3);
		ls.push("name"); ls.push(CI18N::get(protectionLabels[i])); ls.setTable(-3);
		ls.push("factor"); ls.push((double)sheet->ProtectionFactor[i]); ls.setTable(-3);
		ls.push("max"); ls.push((double)sheet->ProtectionMax[i]); ls.setTable(-3);
		ls.setTable(-3);
	}
	ls.setTable(-3);

	ls.push("resists");
	ls.newTable();
	for (uint i = 0; i < (uint)CCharacterSheet::NumResists; ++i)
	{
		ls.push((double)(i + 1));
		ls.newTable();
		ls.push("key"); ls.push(resistKeys[i]); ls.setTable(-3);
		ls.push("name"); ls.push(CI18N::get(resistLabels[i])); ls.setTable(-3);
		ls.push("value"); ls.push((double)sheet->Resist[i]); ls.setTable(-3);
		ls.push("immune"); ls.push(sheet->Resist[i] >= (sint32)CCharacterSheet::ResistImmune); ls.setTable(-3);
		ls.setTable(-3);
	}
	ls.setTable(-3);
	return 1;
}

// ***************************************************************************
// Classic+ Bestiary: every creature sheet the Tame action can work on (the rules of game_share/taming_rules.h: the sheet name,
// the race with a beast class) that has a habitat, as an array of { sheet, habitat, predator }, sorted by sheet name
int CLuaIHMRyzom::getTameableSpecies(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getTameableSpecies", 0);

	std::vector<std::pair<std::string, bool> > found;
	const CSheetManager::TEntitySheetMap &sheets = SheetMngr.getSheets();
	for (CSheetManager::TEntitySheetMap::const_iterator it = sheets.begin(); it != sheets.end(); ++it)
	{
		const CCharacterSheet *sheet = dynamic_cast<const CCharacterSheet *>(it->second.EntitySheet);
		if (sheet == NULL)
			continue;
		const std::string name = it->first.toString();
		if (!TAMING::isTameableFaunaSheetName(name))
			continue;
		const TAMING::TBeastClass cls = TAMING::beastClass(sheet->Race);
		if (cls == TAMING::NotTameable || *bestiaryHabitat(name) == 0)
			continue;
		found.push_back(std::make_pair(name, cls == TAMING::Carnivore));
	}
	std::sort(found.begin(), found.end());

	ls.newTable();
	for (uint i = 0; i < found.size(); ++i)
	{
		ls.push((double)(i + 1));
		ls.newTable();
		ls.push("sheet"); ls.push(found[i].first); ls.setTable(-3);
		ls.push("habitat"); ls.push(bestiaryHabitat(found[i].first)); ls.setTable(-3);
		ls.push("predator"); ls.push(found[i].second); ls.setTable(-3);
		ls.setTable(-3);
	}
	return 1;
}

// ***************************************************************************
// Classic+ Spires: a table with the numbers as an array, built on the stack and taken as an object
static CLuaObject spiresArray(CLuaState &ls, const std::vector<uint32> &values)
{
	ls.newTable();
	for (uint i = 0; i < values.size(); ++i)
	{
		ls.push((double)(i + 1));
		ls.push((double)values[i]);
		ls.setTable(-3);
	}
	return CLuaObject(ls);
}

// ***************************************************************************
// Classic+ Spires: the table of one spire (index from 0) of the list: { name, title, land, map, phase, capital, bonus, x, y, stage, owner, kami, karavan,
// takeoverLeft, calmLeft, goal, linkKami, linkKaravan, links = { indices from 1 } }. Left on the stack as a table.
static void spiresPushSpire(CLuaState &ls, const CSpireListMsg &list, uint i)
{
	const SSpireDef *defs = spireDefs();
	const SSpireDef &d = defs[i];
	const CSpireListMsg::SSpire &s = list.Spires[i];
	std::string name = d.Name;
	if (name.compare(0, 6, "spire_") == 0)
		name.erase(0, 6);
	ls.newTable();
	CLuaObject t(ls);
	t.setValue("name", name);
	t.setValue("title", CSpires::title(i));
	t.setValue("land", std::string(d.Land));
	t.setValue("map", std::string(d.Map));
	t.setValue("phase", (double)d.Phase);
	t.setValue("capital", d.Capital);
	t.setValue("bonus", std::string(d.Bonus));
	t.setValue("x", (double)d.X);
	t.setValue("y", (double)d.Y);
	t.setValue("stage", (double)s.Stage);
	t.setValue("owner", (double)s.Owner);
	t.setValue("kami", (double)s.Kami);
	t.setValue("karavan", (double)s.Karavan);
	t.setValue("takeoverLeft", (double)CSpires::takeoverLeft(i));
	t.setValue("calmLeft", (double)CSpires::calmLeft(i));
	t.setValue("goal", (double)(d.Capital ? list.GoalCapital : list.GoalLinked));
	// the links of the table, as indices from 1 (worked out once)
	const SSpireLinks &table = spireLinks();
	std::vector<uint32> links;
	for (int k = 0; k < table.Count[i]; ++k)
		links.push_back((uint32)(table.Index[i][k] + 1));
	t.setValue("links", spiresArray(ls, links));
	// the strength of each side here: LinkPercent for each linked spire it holds, LinkMaxPercent at most; only at a standing spire
	uint linkSide[3] = { 0, 0, 0 };
	if (s.Stage == SpireOnline)
		for (uint k = 0; k < links.size(); ++k)
		{
			const CSpireListMsg::SSpire &o = list.Spires[links[k] - 1];
			if (o.Stage == SpireOnline && o.Owner <= SpireSideKaravan)
				linkSide[o.Owner] += list.LinkPercent;
		}
	t.setValue("linkKami", (double)std::min<uint>(linkSide[SpireSideKami], list.LinkMaxPercent));
	t.setValue("linkKaravan", (double)std::min<uint>(linkSide[SpireSideKaravan], list.LinkMaxPercent));
	t.push();
}

// ***************************************************************************
// Classic+ Spires: the last list the server sent, nil until one has arrived: { version, active, goalCapital, goalLinked, bonusPercent, takeoverLead,
// linkPercent, linkMaxPercent, batchSize, minQuality, side (0 none, 1 Kami, 2 Karavan), batchesLeft, secondsLeft, components = { 5 RM_FABER_TYPE + 1 },
// nextComponents, spires = { one table per spire, see getSpire(), ... } }
// (components by land: fyros, matis, tryker, zorai, roots; spires and links in the order of the table of spire_defs.h, from 1)
// This builds a large table: getSpiresVersion() says cheaply whether the list changed since the last call of getSpires().
int CLuaIHMRyzom::getSpires(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getSpires)
	CLuaIHM::checkArgCount(ls, "getSpires", 0);

	const CSpireListMsg *list = CSpires::get();
	if (list == NULL)
	{
		ls.pushNil();
		return 1;
	}

	ls.newTable();
	CLuaObject res(ls);
	res.setValue("version", (double)list->Version);
	res.setValue("active", list->Active);
	res.setValue("goalCapital", (double)list->GoalCapital);
	res.setValue("goalLinked", (double)list->GoalLinked);
	res.setValue("bonusPercent", (double)list->BonusPercent);
	res.setValue("takeoverLead", (double)list->TakeoverLead);
	res.setValue("takeoverStop", (double)list->TakeoverStop);
	res.setValue("linkPercent", (double)list->LinkPercent);
	res.setValue("linkMaxPercent", (double)list->LinkMaxPercent);
	res.setValue("batchSize", (double)list->BatchSize);
	res.setValue("minQuality", (double)list->MinQuality);
	res.setValue("side", (double)list->Side);
	res.setValue("batchesLeft", (double)list->BatchesLeft);
	res.setValue("secondsLeft", (double)CSpires::secondsLeft());
	res.setValue("components", spiresArray(ls, std::vector<uint32>(list->Components, list->Components + CSpireListMsg::NbLands)));
	res.setValue("nextComponents", spiresArray(ls, std::vector<uint32>(list->NextComponents, list->NextComponents + CSpireListMsg::NbLands)));

	ls.newTable();
	for (uint i = 0; i < NbSpireDefs; ++i)
	{
		ls.push((double)(i + 1));
		spiresPushSpire(ls, *list, i);
		ls.setTable(-3);
	}
	CLuaObject spires(ls);
	res.setValue("spires", spires);

	res.push();
	return 1;
}

// ***************************************************************************
// Classic+ Spires: the version of the list held (0 until one has arrived); it changes when anything in the list changed (not with the countdowns)
int CLuaIHMRyzom::getSpiresVersion(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getSpiresVersion", 0);
	ls.push((double)CSpires::version());
	return 1;
}

// ***************************************************************************
// Classic+ Spires: getSpire(index): the table of one spire (index from 1) as in getSpires().spires, nil without a list or for another index
int CLuaIHMRyzom::getSpire(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getSpire", 1);
	const CSpireListMsg *list = CSpires::get();
	const double index = ls.isNumber(1) ? ls.toNumber(1) : 0.0;
	if (list == NULL || index < 1.0 || index > (double)NbSpireDefs)
	{
		ls.pushNil();
		return 1;
	}
	spiresPushSpire(ls, *list, (uint)index - 1);
	return 1;
}

// ***************************************************************************
// Classic+ Hall of Fame: the last list the server sent, { level, kind, skill, race, cult, rows = { {rank, name, race, raceName,
// cult, cultName, skill, skillName, date, dateText, played}, ... }, skills = { {id, name}, ... } } (skills: the ones that have
// a record, in the order of the skill tree)
int CLuaIHMRyzom::getHallOfFame(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getHallOfFame)
	CLuaIHM::checkArgCount(ls, "getHallOfFame", 0);

	const CHallOfFameListMsg &list = CHallOfFame::get();

	// arrays are built on the stack: CLuaObject only sets string keys
	ls.newTable();                                  // result

	ls.push("level");
	ls.push((double)list.Level);
	ls.setTable(-3);
	ls.push("kind");
	ls.push((double)list.Kind);
	ls.setTable(-3);
	ls.push("skill");
	ls.push(list.Skill.c_str());
	ls.setTable(-3);
	ls.push("race");
	ls.push((double)list.Race);
	ls.setTable(-3);
	ls.push("cult");
	ls.push((double)list.Cult);
	ls.setTable(-3);

	ls.push("rows");
	ls.newTable();
	for (uint i = 0; i < list.Rows.size(); ++i)
	{
		const CHallOfFameListMsg::SRow &r = list.Rows[i];
		ls.newTable();
		CLuaObject t(ls);
		t.setValue("rank", (double)(i + 1));
		t.setValue("name", r.Name);
		t.setValue("race", (double)r.Race);
		t.setValue("raceName", CHallOfFame::raceName(r.Race));
		t.setValue("cult", (double)r.Cult);
		t.setValue("cultName", CHallOfFame::cultName(r.Cult));
		t.setValue("skill", r.Skill);
		t.setValue("skillName", CHallOfFame::skillName(r.Skill));
		t.setValue("date", (double)r.Date);
		t.setValue("dateText", CAchievements::dateText(r.Date));
		t.setValue("played", (double)r.Played);
		ls.push((double)(i + 1));
		t.push();
		ls.setTable(-3);
	}
	ls.setTable(-3);

	// the skills that have a record, in the order of the skill tree
	std::vector<std::pair<uint, std::string> > skills;
	for (uint i = 0; i < list.Skills.size(); ++i)
	{
		const SKILLS::ESkills e = SKILLS::toSkill(list.Skills[i]);
		if (e != SKILLS::unknown)
			skills.push_back(std::make_pair((uint)e, list.Skills[i]));
	}
	std::sort(skills.begin(), skills.end());
	ls.push("skills");
	ls.newTable();
	for (uint i = 0; i < skills.size(); ++i)
	{
		ls.newTable();
		CLuaObject t(ls);
		t.setValue("id", skills[i].second);
		t.setValue("name", CHallOfFame::skillName(skills[i].second));
		ls.push((double)(i + 1));
		t.push();
		ls.setTable(-3);
	}
	ls.setTable(-3);
	return 1;
}

// ***************************************************************************
// Classic+ Hall of Fame, achievement points: the last list the server sent, { kind, level, race, cult, ownRank, ownPoints,
// rows = { {rank, name, race, raceName, cult, cultName, points, date, dateText, played}, ... } }
int CLuaIHMRyzom::getHallOfFamePoints(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getHallOfFamePoints)
	CLuaIHM::checkArgCount(ls, "getHallOfFamePoints", 0);

	const CHallOfFamePointsListMsg &list = CHallOfFame::getPointsList();

	ls.newTable();
	ls.push("kind");
	ls.push((double)list.Kind);
	ls.setTable(-3);
	ls.push("level");
	ls.push((double)list.Level);
	ls.setTable(-3);
	ls.push("race");
	ls.push((double)list.Race);
	ls.setTable(-3);
	ls.push("cult");
	ls.push((double)list.Cult);
	ls.setTable(-3);
	ls.push("ownRank");
	ls.push((double)list.OwnRank);
	ls.setTable(-3);
	ls.push("ownPoints");
	ls.push((double)list.OwnPoints);
	ls.setTable(-3);

	ls.push("rows");
	ls.newTable();
	for (uint i = 0; i < list.Rows.size(); ++i)
	{
		const CHallOfFamePointsListMsg::SRow &r = list.Rows[i];
		ls.newTable();
		CLuaObject t(ls);
		t.setValue("rank", (double)(i + 1));
		t.setValue("name", r.Name);
		t.setValue("race", (double)r.Race);
		t.setValue("raceName", CHallOfFame::raceName(r.Race));
		t.setValue("cult", (double)r.Cult);
		t.setValue("cultName", CHallOfFame::cultName(r.Cult));
		t.setValue("points", (double)r.Points);
		t.setValue("date", (double)r.Date);
		t.setValue("dateText", CAchievements::dateText(r.Date));
		t.setValue("played", (double)r.Played);
		ls.push((double)(i + 1));
		t.push();
		ls.setTable(-3);
	}
	ls.setTable(-3);
	return 1;
}

// ***************************************************************************
// Classic+ Hall of Fame, monthly totals: the last list the server sent, { list, race, cult, month, monthName, ownRank, ownValue,
// championMonth, championMonthName, rows = { {rank, name, race, raceName, cult, cultName, value}, ... }, champions = { the same, 3 at most } }
int CLuaIHMRyzom::getHallOfFameMonthly(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getHallOfFameMonthly)
	CLuaIHM::checkArgCount(ls, "getHallOfFameMonthly", 0);

	const CHallOfFameMonthlyListMsg &list = CHallOfFame::getMonthlyList();

	ls.newTable();
	ls.push("list");
	ls.push((double)list.List);
	ls.setTable(-3);
	ls.push("race");
	ls.push((double)list.Race);
	ls.setTable(-3);
	ls.push("cult");
	ls.push((double)list.Cult);
	ls.setTable(-3);
	ls.push("month");
	ls.push((double)list.Month);
	ls.setTable(-3);
	ls.push("monthName");
	ls.push(CHallOfFame::monthName(list.Month).c_str());
	ls.setTable(-3);
	ls.push("ownRank");
	ls.push((double)list.OwnRank);
	ls.setTable(-3);
	ls.push("ownValue");
	ls.push((double)list.OwnValue);
	ls.setTable(-3);
	ls.push("championMonth");
	ls.push((double)list.ChampionMonth);
	ls.setTable(-3);
	ls.push("championMonthName");
	ls.push(CHallOfFame::monthName(list.ChampionMonth).c_str());
	ls.setTable(-3);

	for (uint pass = 0; pass < 2; ++pass)
	{
		const std::vector<CHallOfFameMonthlyListMsg::SRow> &rows = pass == 0 ? list.Rows : list.Champions;
		ls.push(pass == 0 ? "rows" : "champions");
		ls.newTable();
		for (uint i = 0; i < rows.size(); ++i)
		{
			const CHallOfFameMonthlyListMsg::SRow &r = rows[i];
			ls.newTable();
			CLuaObject t(ls);
			t.setValue("rank", (double)(i + 1));
			t.setValue("name", r.Name);
			t.setValue("race", (double)r.Race);
			t.setValue("raceName", CHallOfFame::raceName(r.Race));
			t.setValue("cult", (double)r.Cult);
			t.setValue("cultName", CHallOfFame::cultName(r.Cult));
			t.setValue("value", (double)r.Value);
			ls.push((double)(i + 1));
			t.push();
			ls.setTable(-3);
		}
		ls.setTable(-3);
	}
	return 1;
}

// ***************************************************************************
// Classic+ Hall of Fame, Spires tab: the last list the server sent, { list, side, spire (0 any, else the index from 1), month, monthName,
// ownRank, ownValue, rows = { {rank, name, race, raceName, cult, cultName, value}, ... },
// events = { {spire (index from 1), spireName, what (1 online, 2 owner changed, 3 takeover started, 4 takeover stopped), side, date, dateText}, ... },
// spires = { {index (from 1), name, open}, ... } }
int CLuaIHMRyzom::getHallOfFameSpires(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getHallOfFameSpires)
	CLuaIHM::checkArgCount(ls, "getHallOfFameSpires", 0);

	const CHallOfFameSpireListMsg &list = CHallOfFame::getSpireList();

	ls.newTable();
	ls.push("list");
	ls.push((double)list.List);
	ls.setTable(-3);
	ls.push("side");
	ls.push((double)list.Side);
	ls.setTable(-3);
	ls.push("spire");
	ls.push((double)list.Spire);
	ls.setTable(-3);
	ls.push("month");
	ls.push((double)list.Month);
	ls.setTable(-3);
	ls.push("monthName");
	ls.push(CHallOfFame::monthName(list.Month).c_str());
	ls.setTable(-3);
	ls.push("ownRank");
	ls.push((double)list.OwnRank);
	ls.setTable(-3);
	ls.push("ownValue");
	ls.push((double)list.OwnValue);
	ls.setTable(-3);

	ls.push("rows");
	ls.newTable();
	for (uint i = 0; i < list.Rows.size(); ++i)
	{
		const CHallOfFameSpireListMsg::SRow &r = list.Rows[i];
		ls.newTable();
		CLuaObject t(ls);
		t.setValue("rank", (double)(i + 1));
		t.setValue("name", r.Name);
		t.setValue("race", (double)r.Race);
		t.setValue("raceName", CHallOfFame::raceName(r.Race));
		t.setValue("cult", (double)r.Cult);
		t.setValue("cultName", CHallOfFame::cultName(r.Cult));
		t.setValue("value", (double)r.Value);
		ls.push((double)(i + 1));
		t.push();
		ls.setTable(-3);
	}
	ls.setTable(-3);

	ls.push("events");
	ls.newTable();
	for (uint i = 0; i < list.Events.size(); ++i)
	{
		const CHallOfFameSpireListMsg::SEvent &e = list.Events[i];
		ls.newTable();
		CLuaObject t(ls);
		t.setValue("spire", (double)e.Spire);
		t.setValue("spireName", e.Spire >= 1 && e.Spire <= NbSpireDefs ? CSpires::title((uint)e.Spire - 1) : std::string());
		t.setValue("what", (double)e.What);
		t.setValue("side", (double)e.Side);
		t.setValue("date", (double)e.Date);
		t.setValue("dateText", CAchievements::dateText(e.Date));
		ls.push((double)(i + 1));
		t.push();
		ls.setTable(-3);
	}
	ls.setTable(-3);

	// the table of spires for the drop-down: open is true when the phase of the spire has come, or when the client has no list to tell
	const CSpireListMsg *spireState = CSpires::get();
	ls.push("spires");
	ls.newTable();
	for (uint i = 0; i < NbSpireDefs; ++i)
	{
		ls.newTable();
		CLuaObject t(ls);
		t.setValue("index", (double)(i + 1));
		t.setValue("name", CSpires::title(i));
		t.setValue("open", spireState == NULL || spireState->Spires[i].Stage != SpireLater);
		ls.push((double)(i + 1));
		t.push();
		ls.setTable(-3);
	}
	ls.setTable(-3);
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getIslandId(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getIslandId)
	const char *funcName = "getIslandId";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::check(ls,   ls.isString(1),    "getIslandId() requires a string in param 1");

	CScenarioEntryPoints scenarioEntryPoints = CScenarioEntryPoints::getInstance();
	uint32 id = scenarioEntryPoints.getIslandId(ls.toString(1));
	ls.push(id);
	return 1;
}

// ***************************************************************************
//
// addShape("shape", .x, .y, .z, "angle", .scale, collision?, "context", "url", highlight?, transparency?, "texture", "skeleton")
//
//********
int CLuaIHMRyzom::addShape(CLuaState &ls)
{
	const char* funcName = "addShape";
	CLuaIHM::checkArgMin(ls, funcName, 1);
	CLuaIHM::checkArgMax(ls, funcName, 13);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);

	sint32 idx = -1;
	
	if (!Scene)
	{
		nlwarning("No scene available");
		ls.pushNil();
		return 1;
	}

	string shape = ls.toString(1);
	
	float x = 0.0f, y = 0.0f, z = 0.0f;
	float scale = 1.0f;
	string context, url, skeleton, texture;
	bool highlight = false;
	bool transparency = false;
	bool collision = true;
	
	if (ls.getTop() >= 2)
	{
		CLuaIHM::checkArgType(ls, funcName, 2, LUA_TNUMBER);
		x = (float) ls.toNumber(2);
	}

	if (ls.getTop() >= 3)
	{
		CLuaIHM::checkArgType(ls, funcName, 3, LUA_TNUMBER);
		y = (float) ls.toNumber(3);
	}

	if (ls.getTop() >= 4)
	{
		CLuaIHM::checkArgType(ls, funcName, 4, LUA_TNUMBER);
		z = (float) ls.toNumber(4);
	}


	if (x == 0.f && y == 0.f)
	{
		x = UserEntity->pos().x;
		y = UserEntity->pos().y;
		z = UserEntity->pos().z;
	}
	
	CVector userDir = UserEntity->dir();
	
	if (ls.getTop() >= 5)
	{
		CLuaIHM::checkArgType(ls, funcName, 5, LUA_TSTRING);
		string angle = ls.toString(5);
	
		if (angle != "user")
		{
			float a;
			fromString(angle, a);
			userDir = CVector(sin(a), cos(a), 0.f);
		}
	}
	
	if (ls.getTop() >= 6)
	{
		CLuaIHM::checkArgType(ls, funcName, 6, LUA_TNUMBER);
		scale = (float) ls.toNumber(6);
	}

	if (ls.getTop() >= 7)
	{
		CLuaIHM::checkArgType(ls, funcName, 7, LUA_TBOOLEAN);
		collision = ls.toBoolean(7);
	}
	
	if (ls.getTop() >= 8)
	{
		CLuaIHM::checkArgType(ls, funcName, 8, LUA_TSTRING);
		context = ls.toString(8);
	}
	
	if (ls.getTop() >= 9)
	{
		CLuaIHM::checkArgType(ls, funcName, 9, LUA_TSTRING);
		url = ls.toString(9);
	}
	
	if (ls.getTop() >= 10)
	{
		CLuaIHM::checkArgType(ls, funcName, 10, LUA_TBOOLEAN);
		highlight = ls.toBoolean(10);
	}

	if (ls.getTop() >= 11)
	{
		CLuaIHM::checkArgType(ls, funcName, 11, LUA_TBOOLEAN);
		transparency = ls.toBoolean(11);
	}
	
	if (ls.getTop() >= 12)
	{
		CLuaIHM::checkArgType(ls, funcName, 12, LUA_TSTRING);
		texture = ls.toString(12);
	}
	
	if (ls.getTop() >= 13)
	{
		CLuaIHM::checkArgType(ls, funcName, 13, LUA_TSTRING);
		skeleton = ls.toString(13);
	}
	
	CShapeInstanceReference instref = EntitiesMngr.createInstance(shape, CVector(x, y, z), context, url, collision, idx);
	UInstance instance = instref.Instance;

	if(!instance.empty())
	{
		for(uint j=0;j<instance.getNumMaterials();j++)
		{
			if (!highlight)
			{
				instance.getMaterial(j).setAmbient(CRGBA(0,0,0,255));
				instance.getMaterial(j).setEmissive(CRGBA(255,255,255,255));
				instance.getMaterial(j).setShininess(10.0f);
			}
			else
			{
				instance.getMaterial(j).setAmbient(CRGBA(0,0,0,255));
				instance.getMaterial(j).setEmissive(CRGBA(255,0,0,255));
				instance.getMaterial(j).setShininess(1000.0f);
			}

			if (!texture.empty())
			{
				sint numStages = instance.getMaterial(j).getLastTextureStage() + 1;
				for(sint l = 0; l < numStages; l++)
				{
					if (instance.getMaterial(j).isTextureFile((uint) l))
					{
						instance.getMaterial(j).setTextureFileName(texture, (uint) l);
					}
				}
			}
		}

		if (!transparency)
			makeInstanceTransparent(instance, 255, false);
		else
			makeInstanceTransparent(instance, 100, true);

		instance.setClusterSystem(UserEntity->getClusterSystem()); // for simplicity, assume it is in the same
																   // cluster system than the user
		// Compute the direction Matrix
		CMatrix dir;
		dir.identity();
		CVector vi = userDir^CVector(0.f, 0.f, 1.f);
		CVector vk = vi^userDir;
		dir.setRot(vi, userDir, vk, true);
		// Set Orientation : User Direction should be normalized.
		if (!skeleton.empty())
		{
			USkeleton skel = Scene->createSkeleton(skeleton);
			if (!skel.empty())
			{
				skel.bindSkin(instance);
				skel.setClusterSystem(UserEntity->getClusterSystem());
				skel.setScale(skel.getScale()*scale);
				skel.setPos(CVector(x, y, z));
				skel.setRotQuat(dir.getRot());
			}
		}
		else
		{
			instance.setScale(instance.getScale()*scale);
			instance.setPos(CVector(x, y, z));
			instance.setRotQuat(dir.getRot());
		}
		
		instance.setTransformMode(UTransformable::RotEuler);
		
		// if the shape is a particle system, additionnal parameters are user params
		UParticleSystemInstance psi;
		psi.cast (instance);
		/*if (!psi.empty())
		{
			// set each user param that is present
			for(uint k = 0; k < 4; ++k)
			{
				if (args.size() >= (k + 2))
				{
					float uparam;
					if (fromString(args[k + 1], uparam))
					{
						psi.setUserParam(k, uparam);
					}
					else
					{
						nlwarning("Cant read param %d", k);
					}
				}
			}
		}*/
		
		UMovePrimitive *primitive = instref.Primitive;
		if (primitive)
		{
			NLMISC::CAABBox bbox;
			instance.getShapeAABBox(bbox);

			primitive->setReactionType(UMovePrimitive::Slide);
			primitive->setTriggerType(UMovePrimitive::NotATrigger);
			primitive->setAbsorbtion(0);
			
			primitive->setPrimitiveType(UMovePrimitive::_2DOrientedBox);
			primitive->setSize((bbox.getMax().x - bbox.getMin().x)*scale, (bbox.getMax().y - bbox.getMin().y)*scale);
			primitive->setHeight((bbox.getMax().z - bbox.getMin().z)*scale);

			primitive->setCollisionMask(MaskColPlayer | MaskColNpc | MaskColDoor);
			primitive->setOcclusionMask(MaskColPlayer | MaskColNpc | MaskColDoor);
			primitive->setObstacle(true);
			
			
			primitive->setGlobalPosition(instance.getPos(), dynamicWI);
			
			primitive->insertInWorldImage(dynamicWI);
		}
	}

	ls.push(idx);
	return 1;
}

int CLuaIHMRyzom::setupShape(CLuaState &ls)
{
	const char* funcName = "setupShape";
	CLuaIHM::checkArgCount(ls, funcName, 2);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TNUMBER);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TTABLE);
	
	uint32 idx = (uint32)ls.toInteger(1);
	
	std::vector<string> keys;
	std::vector<string> values;
	CLuaObject params;
	params.pop(ls);

	ENUM_LUA_TABLE(params, it)
	{
		if (!it.nextKey().isString())
		{
			nlwarning("%s : bad key encountered with type %s, string expected.", funcName, it.nextKey().getTypename());
			continue;
		}

		if (!it.nextValue().isString())
		{
			nlwarning("%s : bad value encountered with type %s for key %s, string expected.", funcName, it.nextValue().getTypename(), it.nextKey().toString().c_str());
			continue;
		}

		values.push_back(it.nextValue().toString());
		keys.push_back(it.nextKey().toString());
	}
		
	if (EntitiesMngr.setupInstance(idx, keys, values))
		ls.push(1);
	else
		ls.pushNil();
	
	return 1;
}

int CLuaIHMRyzom::moveShape(CLuaState &ls)
{
	const char* funcName = "moveShape";
	CLuaIHM::checkArgCount(ls, funcName, 4);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TNUMBER);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 3, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 4, LUA_TSTRING);
		
	uint32 idx = (uint32)ls.toInteger(1);
	
	CVector pos = EntitiesMngr.getInstancePos(idx);

	string x = ls.toString(2);
	string y = ls.toString(3);
	string z = ls.toString(4);
	
	float move_x = 0;
	float move_y = 0;
	float move_z = 0;

	if (!x.empty())
	{
		if (x[0] == '+')
		{
			fromString(x.substr(1), move_x);
			pos.x += move_x;
		}
		else
		{
			fromString(x, move_x);
			pos.x = move_x;
		}
	}
	
	if (!y.empty())
	{
		if (y[0] == '+')
		{
			fromString(y.substr(1), move_y);
			pos.y += move_y;
		}
		else
		{
			fromString(y, move_y);
			pos.y = move_y;
		}
	}
	
	if (!z.empty())
	{
		if (z[0] == '+')
		{
			fromString(z.substr(1), move_z);
			pos.z += move_z;
		}
		else
		{
			fromString(z, move_z);
			pos.z = move_z;
		}
	}
		
	if (EntitiesMngr.setInstancePos(idx, pos))
		ls.push(1);
	else
		ls.pushNil();
	
	return 1;
}

int CLuaIHMRyzom::rotateShape(CLuaState &ls)
{
	const char* funcName = "rotateShape";
	CLuaIHM::checkArgCount(ls, funcName, 4);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TNUMBER);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 3, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 4, LUA_TSTRING);
		
	uint32 idx = (uint32)ls.toInteger(1);
	
	CVector rot = EntitiesMngr.getInstanceRot(idx);

	string x = ls.toString(2);
	string y = ls.toString(3);
	string z = ls.toString(4);

	float rot_x = 0;
	float rot_y = 0;
	float rot_z = 0;

	if (!x.empty())
	{
		if (x[0] == '+')
		{
			fromString(x.substr(1), rot_x);
			rot.x += rot_x;
		}
		else
		{
			fromString(x, rot_x);
			rot.x = rot_x;
		}
	}
	
	if (!y.empty())
	{
		if (y[0] == '+')
		{
			fromString(y.substr(1), rot_y);
			rot.y += rot_y;
		}
		else
		{
			fromString(y, rot_y);
			rot.y = rot_y;
		}
	}
	
	if (!z.empty())
	{
		if (z[0] == '+')
		{
			fromString(z.substr(1), rot_z);
			rot.z += rot_z;
		}
		else
		{
			fromString(z, rot_z);
			rot.z = rot_z;
		}
	}
	
	if (EntitiesMngr.setInstanceRot(idx, rot))
		ls.push(1);
	else
		ls.pushNil();
	
	return 1;
}

int CLuaIHMRyzom::deleteShape(CLuaState &ls)
{
	const char* funcName = "deleteShape";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TNUMBER);
	
	if (EntitiesMngr.deleteInstance((uint32)ls.toInteger(1)))
		ls.push(1);
	else
		ls.pushNil();

	return 1;
}

int CLuaIHMRyzom::getShapePos(CLuaState &ls)
{
	const char* funcName = "getShapePos";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TNUMBER);
	
	uint32 idx = (uint32)ls.toInteger(1);
			
	CVector pos = EntitiesMngr.getInstancePos(idx);

	ls.push(pos.x);
	ls.push(pos.y);
	ls.push(pos.z);
	return 3;
}

int CLuaIHMRyzom::getShapeRot(CLuaState &ls)
{
	const char* funcName = "getShapeRot";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TNUMBER);
	
	uint32 idx = (uint32)ls.toInteger(1);
		
	CVector rot = EntitiesMngr.getInstanceRot(idx);

	ls.push(rot.x);
	ls.push(rot.y);
	ls.push(rot.z);
	return 3;
}

int CLuaIHMRyzom::getShapeScale(CLuaState &ls)
{
	const char* funcName = "getShapeScale";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TNUMBER);
	
	uint32 idx = (uint32)ls.toInteger(1);
	
	CVector scale = EntitiesMngr.getInstanceScale(idx);
	
	ls.push(scale.x);
	ls.push(scale.y);
	ls.push(scale.z);
	return 3;
}

int CLuaIHMRyzom::getShapeColPos(CLuaState &ls)
{
	const char* funcName = "getShapeColPos";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TNUMBER);
	
	uint32 idx = (uint32)ls.toInteger(1);
	
	CVector pos = EntitiesMngr.getInstanceColPos(idx);
	
	ls.push(pos.x);
	ls.push(pos.y);
	ls.push(pos.z);
	return 3;
}

int CLuaIHMRyzom::getShapeColScale(CLuaState &ls)
{
	const char* funcName = "getShapeColScale";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TNUMBER);
	
	uint32 idx = (uint32)ls.toInteger(1);
	
	CVector scale = EntitiesMngr.getInstanceColScale(idx);
	
	ls.push(scale.x);
	ls.push(scale.y);
	ls.push(scale.z);
	return 3;
}

int CLuaIHMRyzom::getShapeColOrient(CLuaState &ls)
{
	const char* funcName = "getShapeColOrient";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TNUMBER);
	
	uint32 idx = (uint32)ls.toInteger(1);
	
	double orient = EntitiesMngr.getInstanceColOrient(idx);
	
	ls.push(orient);
	return 1;
}


////////////////////////////////////////// Standard Lua stuff ends here //////////////////////////////////////

// ***************************************************************************
sint32	CLuaIHMRyzom::getDbProp(const std::string &dbProp)
{
	//H_AUTO(Lua_CLuaIHM_getDbProp)
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	CCDBNodeLeaf *node = NLGUI::CDBManager::getInstance()->getDbProp(dbProp,    false);

	if (node)
		return node->getValue32();
	else
	{
		debugInfo(toString("getDbProp(): '%s' dbProp Not found",    dbProp.c_str()));
		return 0;
	}
}

sint64	CLuaIHMRyzom::getDbProp64(const std::string &dbProp)
{
	//H_AUTO(Lua_CLuaIHM_getDbProp)
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	CCDBNodeLeaf *node = NLGUI::CDBManager::getInstance()->getDbProp(dbProp,    false);

	if (node)
	{
		return node->getValue64();
	}
	else
	{
		debugInfo(toString("getDbProp64(): '%s' dbProp Not found",    dbProp.c_str()));
		return 0;
	}
}


void	CLuaIHMRyzom::setDbProp(const std::string &dbProp,    sint32 value)
{
	//H_AUTO(Lua_CLuaIHM_setDbProp)
	// Do not allow Write on SERVER: or LOCAL:
	static const std::string	dbServer = "SERVER:";
	static const std::string	dbLocal = "LOCAL:";
	static const std::string	dbLocalR2 = "LOCAL:R2";

	if ((dbProp.compare(0,    dbServer.size(),    dbServer) == 0) ||
		(dbProp.compare(0,    dbLocal.size(),    dbLocal) == 0)
		)
	{
		if (dbProp.compare(0,    dbLocalR2.size(),    dbLocalR2) != 0)
		{
			nlstop;
			throw ELuaIHMException("setDbProp(): You are not allowed to write on 'SERVER:...' or 'LOCAL:...' database");
		}
	}

	// Write to the DB if found
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	CCDBNodeLeaf *node = NLGUI::CDBManager::getInstance()->getDbProp(dbProp,    false);

	if (node)
		node->setValue32(value);
	else
		debugInfo(toString("setDbProp(): '%s' dbProp Not found",    dbProp.c_str()));
}

void	CLuaIHMRyzom::setDbProp64(const std::string &dbProp,    sint64 value)
{
	//H_AUTO(Lua_CLuaIHM_setDbProp)
	// Do not allow Write on SERVER: or LOCAL:
	static const std::string	dbServer = "SERVER:";
	static const std::string	dbLocal = "LOCAL:";
	static const std::string	dbLocalR2 = "LOCAL:R2";

	if ((dbProp.compare(0,    dbServer.size(),    dbServer) == 0) ||
		(dbProp.compare(0,    dbLocal.size(),    dbLocal) == 0)
		)
	{
		if (dbProp.compare(0,    dbLocalR2.size(),    dbLocalR2) != 0)
		{
			nlstop;
			throw ELuaIHMException("setDbProp(): You are not allowed to write on 'SERVER:...' or 'LOCAL:...' database");
		}
	}

	// Write to the DB if found
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	CCDBNodeLeaf *node = NLGUI::CDBManager::getInstance()->getDbProp(dbProp,    false);

	if (node)
		node->setValue64(value);
	else
		debugInfo(toString("setDbProp(): '%s' dbProp Not found",    dbProp.c_str()));
}


void	CLuaIHMRyzom::delDbProp(const string &dbProp)
{
	//H_AUTO(Lua_CLuaIHM_setDbProp)
	// Do not allow Write on SERVER: or LOCAL:
	static const string	dbServer = "SERVER:";
	static const string	dbLocal = "LOCAL:";
	static const string	dbLocalR2 = "LOCAL:R2";

	if ((dbProp.compare(0,    dbServer.size(),    dbServer) == 0) ||
		(dbProp.compare(0,    dbLocal.size(),    dbLocal) == 0)
		)
	{
		if (dbProp.compare(0,    dbLocalR2.size(),    dbLocalR2) != 0)
		{
			nlstop;
			throw ELuaIHMException("setDbProp(): You are not allowed to write on 'SERVER:...' or 'LOCAL:...' database");
		}
	}

	// Write to the DB if found
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	NLGUI::CDBManager::getInstance()->delDbProp(dbProp);
}

void	CLuaIHMRyzom::addDbProp(const std::string &dbProp,    sint32 value)
{
	//H_AUTO(Lua_CLuaIHM_setDbProp)
	// Do not allow Write on SERVER: or LOCAL:
	static const std::string	dbServer = "SERVER:";
	static const std::string	dbLocal = "LOCAL:";
	static const std::string	dbLocalR2 = "LOCAL:R2";

	if ((dbProp.compare(0,    dbServer.size(),    dbServer) == 0) ||
		(dbProp.compare(0,    dbLocal.size(),    dbLocal) == 0)
		)
	{
		if (dbProp.compare(0,    dbLocalR2.size(),    dbLocalR2) != 0)
		{
			nlstop;
			throw ELuaIHMException("setDbProp(): You are not allowed to write on 'SERVER:...' or 'LOCAL:...' database");
		}
	}

	// Write to the DB if found
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	CCDBNodeLeaf *node = NLGUI::CDBManager::getInstance()->getDbProp(dbProp, true);

	if (node)
		node->setValue32(value);
}

// ***************************************************************************
void		CLuaIHMRyzom::debugInfo(const std::string &cstDbg)
{
	//H_AUTO(Lua_CLuaIHM_debugInfo)
	if (ClientCfg.DisplayLuaDebugInfo)
	{
		std::string dbg = cstDbg;

		if (ClientCfg.LuaDebugInfoGotoButtonEnabled)
		{
			CInterfaceManager *pIM = CInterfaceManager::getInstance();
			lua_State *ls = CLuaManager::getInstance().getLuaState()->getStatePointer();
			lua_Debug	luaDbg;

			if (lua_getstack(ls, 1, &luaDbg))
			{
				if (lua_getinfo(ls, "lS", &luaDbg))
				{
					// add a command button to jump to the wanted file
					dbg = createGotoFileButtonTag(luaDbg.short_src, luaDbg.currentline) + dbg;
				}
			}
		}

		rawDebugInfo(dbg);
	}
}

// ***************************************************************************
void CLuaIHMRyzom::rawDebugInfo(const std::string &dbg)
{
	//H_AUTO(Lua_CLuaIHM_rawDebugInfo)
	if (ClientCfg.DisplayLuaDebugInfo)
	{
		CInterfaceManager *pIM = CInterfaceManager::getInstance();

		if (!dbg.empty() && dbg[0] == '@')
		{
			// if color is already given use the message as it
			NLMISC::InfoLog->displayRawNL("%s", dbg.c_str());
		}
		else
		{
			NLMISC::InfoLog->displayRawNL("%s", LuaHelperStuff::formatLuaErrorSysInfo(dbg).c_str());
		}

#ifdef LUA_NEVRAX_VERSION

		if (LuaDebuggerIDE)
		{
			LuaDebuggerIDE->debugInfo(dbg.c_str());
		}

#endif
		pIM->displaySystemInfo(LuaHelperStuff::formatLuaErrorSysInfo(dbg));
	}
}


void CLuaIHMRyzom::dumpCallStack(int startStackLevel)
{
	//H_AUTO(Lua_CLuaIHM_dumpCallStack)
	if (ClientCfg.DisplayLuaDebugInfo)
	{
		lua_Debug	dbg;
		CInterfaceManager *pIM = CInterfaceManager::getInstance();
		lua_State *ls = CLuaManager::getInstance().getLuaState()->getStatePointer();
		int stackLevel = startStackLevel;
		rawDebugInfo("Call stack : ");
		rawDebugInfo("-------------");

		while (lua_getstack(ls, stackLevel, &dbg))
		{
			if (lua_getinfo(ls, "lS", &dbg))
			{
				std::string result = createGotoFileButtonTag(dbg.short_src,   dbg.currentline) + NLMISC::toString("%s:%d:",   dbg.short_src,   dbg.currentline);
				rawDebugInfo(result);
			}

			++ stackLevel;
		}
	}
}

// ***************************************************************************
void CLuaIHMRyzom::getCallStackAsString(int startStackLevel /*=0*/, std::string &result)
{
	//H_AUTO(Lua_CLuaIHM_getCallStackAsString)
	result.clear();
	lua_Debug	dbg;
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	lua_State *ls = CLuaManager::getInstance().getLuaState()->getStatePointer();
	int stackLevel = startStackLevel;
	result += "Call stack : \n";
	result += "-------------";

	while (lua_getstack(ls,   stackLevel,   &dbg))
	{
		if (lua_getinfo(ls,   "lS",   &dbg))
		{
			result += NLMISC::toString("%s:%d:",   dbg.short_src,   dbg.currentline);
		}

		++ stackLevel;
	}
}

// ***************************************************************************
std::string	CLuaIHMRyzom::getDefine(const std::string &def)
{
	//H_AUTO(Lua_CLuaIHM_getDefine)
	CInterfaceManager *pIM = CInterfaceManager::getInstance();

	if (ClientCfg.DisplayLuaDebugInfo && !CWidgetManager::getInstance()->getParser()->isDefineExist(def))
		debugInfo(toString("getDefine(): '%s' not found",    def.c_str()));

	return CWidgetManager::getInstance()->getParser()->getDefine(def);
}

#ifdef RYZOM_LUA_UCSTRING
// ***************************************************************************
void		CLuaIHMRyzom::setContextHelpText(const CLuaUCString &text)
{
	CWidgetManager::getInstance()->setContextHelpText(text.Utf8);
}
#else
// ***************************************************************************
void		CLuaIHMRyzom::setContextHelpText(const std::string &text)
{
	CWidgetManager::getInstance()->setContextHelpText(text);
}
#endif

#ifdef RYZOM_LUA_UCSTRING
// ***************************************************************************
void		CLuaIHMRyzom::messageBox(const CLuaUCString &text)
{
	//H_AUTO(Lua_CLuaIHM_messageBox)
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	pIM->messageBox(text.Utf8);
}

// ***************************************************************************
void		CLuaIHMRyzom::messageBox(const CLuaUCString &text, const std::string &masterGroup)
{
	//H_AUTO(Lua_CLuaIHM_messageBox)
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	pIM->messageBox(text.Utf8, masterGroup);
}

// ***************************************************************************
void		CLuaIHMRyzom::messageBox(const CLuaUCString &text, const std::string &masterGroup, int caseMode)
{
	if (caseMode < 0 || caseMode >= CaseCount)
	{
		throw ELuaIHMException("messageBox: case mode value is invalid.");
	}

	//H_AUTO(Lua_CLuaIHM_messageBox)
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	pIM->messageBox(text.Utf8, masterGroup, (TCaseMode) caseMode);
}
#endif

// ***************************************************************************
void		CLuaIHMRyzom::messageBox(const std::string &text)
{
	//H_AUTO(Lua_CLuaIHM_messageBox)
	static volatile bool dumpCallStack = false;

	if (dumpCallStack)
	{
		CLuaIHMRyzom::dumpCallStack(0);
	}

	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	pIM->messageBox(text);
}

// ***************************************************************************
void		CLuaIHMRyzom::messageBox(const std::string &text, const std::string &masterGroup)
{
	//H_AUTO(Lua_CLuaIHM_messageBox)
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	pIM->messageBox(text, masterGroup);
}

// ***************************************************************************
void		CLuaIHMRyzom::messageBox(const std::string &text, const std::string &masterGroup, int caseMode)
{
	if (caseMode < 0 || caseMode >= CaseCount)
	{
		throw ELuaIHMException("messageBox: case mode value is invalid.");
	}

	//H_AUTO(Lua_CLuaIHM_messageBox)
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	pIM->messageBox(text, masterGroup, (TCaseMode) caseMode);
}

#ifdef RYZOM_LUA_UCSTRING
// ***************************************************************************
void		CLuaIHMRyzom::messageBoxWithHelp(const CLuaUCString &text) // TODO: Lua UTF-8
{
	//H_AUTO(Lua_CLuaIHM_messageBox)
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	pIM->messageBoxWithHelp(text.Utf8);
}

// ***************************************************************************
void		CLuaIHMRyzom::messageBoxWithHelp(const CLuaUCString &text, const std::string &masterGroup) // TODO: Lua UTF-8
{
	//H_AUTO(Lua_CLuaIHM_messageBox)
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	pIM->messageBoxWithHelp(text.Utf8, masterGroup);
}

// ***************************************************************************
void		CLuaIHMRyzom::messageBoxWithHelp(const CLuaUCString &text, const std::string &masterGroup, int caseMode) // TODO: Lua UTF-8
{
	if (caseMode < 0 || caseMode >= CaseCount)
	{
		throw ELuaIHMException("messageBoxWithHelp: case mode value is invalid.");
	}

	//H_AUTO(Lua_CLuaIHM_messageBox)
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	pIM->messageBoxWithHelp(text.Utf8, masterGroup, "" , "", (TCaseMode) caseMode);
}
#endif

// ***************************************************************************
void		CLuaIHMRyzom::messageBoxWithHelp(const std::string &text)
{
	//H_AUTO(Lua_CLuaIHM_messageBox)
	static volatile bool dumpCallStack = false;

	if (dumpCallStack)
	{
		CLuaIHMRyzom::dumpCallStack(0);
	}

	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	pIM->messageBoxWithHelp(text);
}

// ***************************************************************************
void		CLuaIHMRyzom::messageBoxWithHelp(const std::string &text, const std::string &masterGroup)
{
	//H_AUTO(Lua_CLuaIHM_messageBox)
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	pIM->messageBoxWithHelp(text, masterGroup);
}

// ***************************************************************************
void		CLuaIHMRyzom::messageBoxWithHelp(const std::string &text, const std::string &masterGroup, int caseMode)
{
	if (caseMode < 0 || caseMode >= CaseCount)
	{
		throw ELuaIHMException("messageBoxWithHelp: case mode value is invalid.");
	}

	//H_AUTO(Lua_CLuaIHM_messageBox)
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	pIM->messageBoxWithHelp(text, masterGroup, "" , "", (TCaseMode) caseMode);
}

// ***************************************************************************
bool CLuaIHMRyzom::executeFunctionOnStack(CLuaState &ls,   int numArgs,   int numRet)
{
	//H_AUTO(Lua_CLuaIHM_executeFunctionOnStack)
	static volatile bool dumpFunction = false;

	if (dumpFunction)
	{
		CLuaStackRestorer lsr(&ls, ls.getTop());
		lua_Debug ar;
		ls.pushValue(-1 - numArgs);
		lua_getinfo(ls.getStatePointer(), ">lS", &ar);
		nlwarning("%s", (std::string(ar.what) + ", at line " + toString(ar.linedefined) + " in " + std::string(ar.source)).c_str());
	}

	int result = ls.pcall(numArgs,   numRet);

	switch (result)
	{
	case LUA_ERRRUN:
	case LUA_ERRMEM:
	case LUA_ERRERR:
	{
		debugInfo(ls.toString(-1));
		ls.pop();
		return false;
	}
	break;

	case 0:
		return true;
		break;

	default:
		nlassert(0);
		break;
	}

	return false;
}

// ***************************************************************************
#ifdef RYZOM_LUA_UCSTRING
CLuaUCString CLuaIHMRyzom::replacePvpEffectParam(const CLuaUCString &str, sint32 parameter)
#else
std::string CLuaIHMRyzom::replacePvpEffectParam(const std::string &str, sint32 parameter)
#endif
{
	//H_AUTO(Lua_CLuaIHM_replacePvpEffectParam)
#ifdef RYZOM_LUA_UCSTRING
	std::string result = str.Utf8;
	CSString s = str.Utf8;
#else
	std::string result = str;
	CSString s = str;
#endif
	std::string p, paramString;

	// Locate parameter and store it
	p = s.splitTo('%', true);

	while (!p.empty() && !s.empty())
	{
		if (s[0] == 'p' || s[0] == 'n' || s[0] == 'r')
		{
			paramString = "%";
			paramString += s[0];
			break;
		}

		p = s.splitTo('%', true);
	}

	// Return original string if param isn't found
	if (paramString.size() < 2)
		return str;

	// Replace parameter based on its type
	switch (paramString[1])
	{
	case 'p':
		p = toString("%.1f %%", parameter / 100.0);
		break;

	case 'n':
		p = toString(parameter);
		break;

	case 'r':
		p = toString("%.1f", parameter / 100.0);
		break;

	default:
#ifdef RYZOM_LUA_UCSTRING
		debugInfo("Bad arguments in " + str.Utf8 + " : " + paramString);
#else
		debugInfo("Bad arguments in " + str + " : " + paramString);
#endif
	}

	strFindReplace(result, paramString.c_str(), p);

	return result;
}

// ***************************************************************************
sint32 CLuaIHMRyzom::secondsSince1970ToHour(sint32 seconds)
{
	//H_AUTO(Lua_CLuaIHM_secondsSince1970ToHour)
	// convert to readable form
	struct tm *tstruct;
	time_t tval = seconds;
	tstruct = gmtime(&tval);

	if (!tstruct)
	{
		debugInfo(toString("Bad Date Received: %d", seconds));
		return 0;
	}

	return tstruct->tm_hour;	// 0-23
}

#ifdef RYZOM_BG_DOWNLOADER
// ***************************************************************************
void CLuaIHMRyzom::pauseBGDownloader()
{
	::pauseBGDownloader();
}

// ***************************************************************************
void CLuaIHMRyzom::unpauseBGDownloader()
{
	::unpauseBGDownloader();
}

// ***************************************************************************
void CLuaIHMRyzom::requestBGDownloaderPriority(uint priority)
{
	if (priority >= BGDownloader::ThreadPriority_Count)
	{
		throw NLMISC::Exception("requestBGDownloaderPriority() : invalid priority");
	}

	CBGDownloaderAccess::getInstance().requestDownloadThreadPriority((BGDownloader::TThreadPriority) priority, false);
}

// ***************************************************************************
sint CLuaIHMRyzom::getBGDownloaderPriority()
{
	return CBGDownloaderAccess::getInstance().getDownloadThreadPriority();
}
#endif

// ***************************************************************************
void CLuaIHMRyzom::loadBackground(const std::string &bg)
{
	LoadingBackground = CustomBackground;
	LoadingBackgroundBG = bg;
}


// ***************************************************************************
#ifdef RYZOM_LUA_UCSTRING
CLuaUCString CLuaIHMRyzom::getPatchLastErrorMessage()
#else
std::string CLuaIHMRyzom::getPatchLastErrorMessage()
#endif
{
#ifdef RYZOM_BG_DOWNLOADER
	if (isBGDownloadEnabled())
	{
		return CBGDownloaderAccess::getInstance().getLastErrorMessage();
	}
	else
#endif
	{
		CPatchManager *pPM = CPatchManager::getInstance();
		return pPM->getLastErrorMessage();
	}
}

// ***************************************************************************
bool CLuaIHMRyzom::isInGame()
{
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	return pIM->isInGame();
}

// ***************************************************************************
uint32 CLuaIHMRyzom::getPlayerSelectedSlot()
{
	return (uint32) PlayerSelectedSlot;
}

// ***************************************************************************
bool CLuaIHMRyzom::isPlayerSlotNewbieLand(uint32 slot)
{
	if (slot > CharacterSummaries.size())
	{
		throw ELuaIHMException("isPlayerSlotNewbieLand(): Invalid slot %d", (int) slot);
	}

	return CharacterSummaries[slot].InNewbieland;
}

// ***************************************************************************
sint32	CLuaIHMRyzom::getSkillIdFromName(const std::string &def)
{
	//H_AUTO(Lua_CLuaIHM_getSkillIdFromName)
	SKILLS::ESkills	e = SKILLS::toSkill(def);

	// Avoid any bug,    return SF if not found
	if (e >= SKILLS::unknown)
		e = SKILLS::SF;

	return e;
}

// ***************************************************************************
#ifdef RYZOM_LUA_UCSTRING
CLuaUCString	CLuaIHMRyzom::getSkillLocalizedName(sint32 skillId)
{
	//H_AUTO(Lua_CLuaIHM_getSkillLocalizedName)
	return CLuaUCString(STRING_MANAGER::CStringManagerClient::getSkillLocalizedName((SKILLS::ESkills)skillId));
}
#else
std::string	CLuaIHMRyzom::getSkillLocalizedName(sint32 skillId)
{
	//H_AUTO(Lua_CLuaIHM_getSkillLocalizedName)
	return STRING_MANAGER::CStringManagerClient::getSkillLocalizedName((SKILLS::ESkills)skillId);
}
#endif

// ***************************************************************************
sint32	CLuaIHMRyzom::getMaxSkillValue(sint32 skillId)
{
	//H_AUTO(Lua_CLuaIHM_getMaxSkillValue)
	CSkillManager *pSM = CSkillManager::getInstance();
	return pSM->getMaxSkillValue((SKILLS::ESkills)skillId);
}

// ***************************************************************************
sint32	CLuaIHMRyzom::getSkillXpForNextLevel(sint32 skillId)
{
	CSkillManager *pSM = CSkillManager::getInstance();
	return (sint32) pSM->getXpForNextLevel((SKILLS::ESkills)skillId);
}

// ***************************************************************************
sint32	CLuaIHMRyzom::getBaseSkillValueMaxChildren(sint32 skillId)
{
	//H_AUTO(Lua_CLuaIHM_getBaseSkillValueMaxChildren)
	CSkillManager *pSM = CSkillManager::getInstance();
	return pSM->getBaseSkillValueMaxChildren((SKILLS::ESkills)skillId);
}

// ***************************************************************************
sint32	CLuaIHMRyzom::getMagicResistChance(bool elementalSpell,   sint32 casterSpellLvl,   sint32 victimResistLvl)
{
	//H_AUTO(Lua_CLuaIHM_getMagicResistChance)
	CSPhraseManager *pPM = CSPhraseManager::getInstance();
	casterSpellLvl = std::max(casterSpellLvl,   sint32(0));
	victimResistLvl = std::max(victimResistLvl,   sint32(0));
	/*  The success rate in the table is actually the "Casting Success Chance".
		Thus,   the relativeLevel is casterSpellLvl - victimResistLvl
		Moreover,   must take the "PartialSuccessMaxDraw" line because the spell is not resisted if success>0
	*/
	sint32	chanceToHit = pPM->getSuccessRate(elementalSpell ? CSPhraseManager::STResistMagic : CSPhraseManager::STResistMagicLink,
						  casterSpellLvl - victimResistLvl,   true);
	clamp(chanceToHit,   0,   100);

	// Thus,   the resist chance is 100 - hit chance.
	return 100 - chanceToHit;
}

// ***************************************************************************
sint32	CLuaIHMRyzom::getDodgeParryChance(sint32 attLvl, sint32 defLvl)
{
	//H_AUTO(Lua_CLuaIHM_getDodgeParryChance)
	CSPhraseManager *pPM = CSPhraseManager::getInstance();
	attLvl = std::max(attLvl, sint32(0));
	defLvl = std::max(defLvl, sint32(0));

	sint32 chance = pPM->getSuccessRate(CSPhraseManager::STDodgeParry, defLvl - attLvl, false);
	clamp(chance, 0, 100);

	return chance;
}

// ***************************************************************************
void	CLuaIHMRyzom::browseNpcWebPage(const std::string &htmlId, const std::string &urlIn, bool addParameters, double timeout)
{
	//H_AUTO(Lua_CLuaIHM_browseNpcWebPage)
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	CGroupHTML *groupHtml = dynamic_cast<CGroupHTML*>(CWidgetManager::getInstance()->getElementFromId(htmlId));

	if (groupHtml)
	{
		// if true, it means that we want to display a web page that use webig auth
		bool webig = urlIn.find("http://") == 0 || urlIn.find("https://") == 0;

		string	url;

		// append the WebServer to the url
		if (urlIn.find("ring_access_point=1") != std::string::npos)
		{
			url = RingMainURL + "?" + urlIn;
		}
		else if (webig)
		{
			url = urlIn;
		}
		else
		{
			url = WebServer + urlIn;
		}

		if (addParameters && !webig)
		{
			// append shardid, playername and language code
			string userName;
			string guildName;

			if (UserEntity)
			{
				userName = UserEntity->getDisplayName();
				STRING_MANAGER::CStringManagerClient *pSMC = STRING_MANAGER::CStringManagerClient::instance();
				pSMC->getString(UserEntity->getGuildNameID(), guildName);

				while (guildName.find(' ') != string::npos)
				{
					guildName[guildName.find(' ')] = '_';
				}
			}

			url += ((url.find('?') != string::npos) ? "&" : "?") +
				   string("shard=") + toString(ShardId) +
				   string("&user_login=") + userName +
				   string("&lang=") + ClientCfg.getHtmlLanguageCode() +
				   string("&guild_name=") + guildName;
		}

		/* Already added by GroupHtml
				if(webig)
				{
					// append special webig auth params
					addWebIGParams(url);
				}
		*/
		// set the wanted timeout
		groupHtml->setTimeout((float)std::max(0.0, timeout));

		// Browse the url
		groupHtml->browse(url.c_str());
		// Set top of the page
		CCtrlScroll *pScroll = groupHtml->getScrollBar();

		if (pScroll != nullptr)
			pScroll->moveTrackY(10000);
	}
}


// ***************************************************************************
void		CLuaIHMRyzom::clearHtmlUndoRedo(const std::string &htmlId)
{
	//H_AUTO(Lua_CLuaIHM_clearHtmlUndoRedo)
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	CGroupHTML *groupHtml = dynamic_cast<CGroupHTML*>(CWidgetManager::getInstance()->getElementFromId(htmlId));

	if (groupHtml)
		groupHtml->clearUndoRedo();
}

// ***************************************************************************
#ifdef RYZOM_LUA_UCSTRING
CLuaUCString	CLuaIHMRyzom::getDynString(sint32 dynStringId)
{
	//H_AUTO(Lua_CLuaIHM_getDynString)
	string result;
	STRING_MANAGER::CStringManagerClient::instance()->getDynString(dynStringId,   result);
	return CLuaUCString(result); // Compatibility
}
#else
std::string	CLuaIHMRyzom::getDynString(sint32 dynStringId)
{
	//H_AUTO(Lua_CLuaIHM_getDynString)
	string result;
	STRING_MANAGER::CStringManagerClient::instance()->getDynString(dynStringId,   result);
	return result;
}
#endif

// ***************************************************************************
bool		CLuaIHMRyzom::isDynStringAvailable(sint32 dynStringId)
{
	//H_AUTO(Lua_CLuaIHM_isDynStringAvailable)
	string result;
	bool res = STRING_MANAGER::CStringManagerClient::instance()->getDynString(dynStringId,   result);
	return res;
}

// ***************************************************************************
bool CLuaIHMRyzom::isFullyPatched()
{
	return AvailablePatchs == 0;
}

// ***************************************************************************
std::string CLuaIHMRyzom::getSheetType(const std::string &sheet)
{
	//H_AUTO(Lua_CLuaIHM_getSheetType)
	const CEntitySheet *sheetPtr = SheetMngr.get(CSheetId(sheet));

	if (!sheetPtr) return "";

	return CEntitySheet::typeToString(sheetPtr->Type);
}


// ***************************************************************************
std::string CLuaIHMRyzom::getSheetFamily(const std::string &sheet)
{
	CEntitySheet *pES = SheetMngr.get ( CSheetId(sheet) );
	if ((pES != nullptr) && (pES->type() == CEntitySheet::ITEM))
	{
		CItemSheet *pIS = (CItemSheet*)pES;

		if (pIS)
			return ITEMFAMILY::toString(pIS->Family);
	}
	
	return "";
}

// ***************************************************************************
std::string CLuaIHMRyzom::getSheetName(uint32 sheetId)
{
	return CSheetId(sheetId).toString();
}

// ***************************************************************************
sint32	CLuaIHMRyzom::getFameIndex(const std::string &factionName)
{
	//H_AUTO(Lua_CLuaIHM_getFameIndex)
	return CStaticFames::getInstance().getFactionIndex(factionName);
}

// ***************************************************************************
std::string	CLuaIHMRyzom::getFameName(sint32 fameIndex)
{
	//H_AUTO(Lua_CLuaIHM_getFameName)
	return CStaticFames::getInstance().getFactionName(fameIndex);
}

// ***************************************************************************
sint32	CLuaIHMRyzom::getFameDBIndex(sint32 fameIndex)
{
	//H_AUTO(Lua_CLuaIHM_getFameDBIndex)
	// Yoyo: avoid crash if fames not initialized
	if (CStaticFames::getInstance().getNbFame() == 0)
		return 0;
	else
		return CStaticFames::getInstance().getDatabaseIndex(fameIndex);
}

// ***************************************************************************
sint32	CLuaIHMRyzom::getFirstTribeFameIndex()
{
	//H_AUTO(Lua_CLuaIHM_getFirstTribeFameIndex)
	return CStaticFames::getInstance().getFirstTribeFameIndex();
}

// ***************************************************************************
sint32	CLuaIHMRyzom::getNbTribeFameIndex()
{
	//H_AUTO(Lua_CLuaIHM_getNbTribeFameIndex)
	// Yoyo: avoid crash if fames not initialized. at leasst one tribe
	return std::max(1U, CStaticFames::getInstance().getNbTribeFameIndex());
}

// ***************************************************************************
string CLuaIHMRyzom::getClientCfg(const string &varName)
{
	//H_AUTO(Lua_CLuaIHM_getClientCfg)
	return ClientCfg.readString(varName);
}

// ***************************************************************************
void CLuaIHMRyzom::sendMsgToServer(const std::string &sMsg)
{
	//H_AUTO(Lua_CLuaIHM_sendMsgToServer)
	::sendMsgToServer(sMsg);
}

// ***************************************************************************
void CLuaIHMRyzom::sendHallOfFameRequest(const std::string &skill, sint32 race, sint32 cult, sint32 level, sint32 kind)
{
	//H_AUTO(Lua_CLuaIHM_sendHallOfFameRequest)
	CHallOfFame::request(skill, (uint32)std::max<sint32>(0, race), (uint32)std::max<sint32>(0, cult), (uint32)std::max<sint32>(0, level), (uint32)std::max<sint32>(0, kind));
}

// ***************************************************************************
void CLuaIHMRyzom::sendHallOfFamePointsRequest(sint32 race, sint32 cult, sint32 kind, sint32 level)
{
	//H_AUTO(Lua_CLuaIHM_sendHallOfFamePointsRequest)
	CHallOfFame::requestPoints((uint32)std::max<sint32>(0, race), (uint32)std::max<sint32>(0, cult), (uint32)std::max<sint32>(0, kind), (uint32)std::max<sint32>(0, level));
}

// ***************************************************************************
void CLuaIHMRyzom::sendHallOfFameSpiresRequest(sint32 side, sint32 spire, sint32 list)
{
	//H_AUTO(Lua_CLuaIHM_sendHallOfFameSpiresRequest)
	CHallOfFame::requestSpires((uint32)std::max<sint32>(0, list), (uint32)std::max<sint32>(0, side), (uint32)std::max<sint32>(0, spire));
}

// ***************************************************************************
void CLuaIHMRyzom::sendHallOfFameMonthlyRequest(sint32 race, sint32 cult, sint32 list)
{
	//H_AUTO(Lua_CLuaIHM_sendHallOfFameMonthlyRequest)
	CHallOfFame::requestMonthly((uint32)std::max<sint32>(0, race), (uint32)std::max<sint32>(0, cult), (uint32)std::max<sint32>(0, list));
}

// ***************************************************************************
// tells the server that the window is open and which version of the list is held: when the window opens, then every 30 seconds while it is open
void CLuaIHMRyzom::spiresRequest()
{
	//H_AUTO(Lua_CLuaIHM_spiresRequest)
	CSpires::request();
}

// ***************************************************************************
// tells the server that the window is closed
void CLuaIHMRyzom::spiresClose()
{
	//H_AUTO(Lua_CLuaIHM_spiresClose)
	CSpires::close();
}

// ***************************************************************************
// index of the spire in the list of getSpires(), from 1
void CLuaIHMRyzom::spireSetCompass(sint32 index)
{
	//H_AUTO(Lua_CLuaIHM_spireSetCompass)
	if (index >= 1)
		CSpires::setCompass((uint)(index - 1));
}

// ***************************************************************************
// shows the banner "a spire was raised" without the server (game:spireBanner in spire_banner.lua); index of the spire from 1,
// side 1 Kami or 2 Karavan
void CLuaIHMRyzom::spireBanner(sint32 index, sint32 side)
{
	//H_AUTO(Lua_CLuaIHM_spireBanner)
	if (index >= 1 && side >= 1)
		CSpireBanner::play((uint)(index - 1), (uint)side);
}

// ***************************************************************************
void CLuaIHMRyzom::sendMsgToServerPvpTag(bool pvpTag)
{
	//H_AUTO(Lua_CLuaIHM_sendMsgToServerPvpTag)
	uint8 tag = (uint8)pvpTag;
	::sendMsgToServer("PVP:PVP_TAG", tag);
}

// ***************************************************************************
void CLuaIHMRyzom::sendMsgToServerUseItem(sint32 slot)
{
    //H_AUTO(Lua_CLuaIHM_sendMsgToServerUseItem)
    uint8 u8n1 = (uint8)((uint16)slot >> 8);
    uint8 u8n2 = (uint8)((uint16)slot & 0x00FF);

    ::sendMsgToServer("ITEM:USE_ITEM", u8n1, u8n2);
}

// ***************************************************************************
bool CLuaIHMRyzom::isGuildQuitAvailable()
{
	//H_AUTO(Lua_CLuaIHM_isGuildQuitAvailable)
	return CGuildManager::getInstance()->getGuild().QuitGuildAvailable;
}

// ***************************************************************************
void CLuaIHMRyzom::sortGuildMembers()
{
	//H_AUTO(Lua_CLuaIHM_sortGuildMembers)
	CGuildManager::getInstance()->sortGuildMembers();
}

// ***************************************************************************
sint32 CLuaIHMRyzom::getNbGuildMembers()
{
	//H_AUTO(Lua_CLuaIHM_getNbGuildMembers)
	return (sint32)CGuildManager::getInstance()->getGuildMembers().size();
}

// ***************************************************************************
string CLuaIHMRyzom::getGuildMemberName(sint32 nMemberId)
{
	//H_AUTO(Lua_CLuaIHM_getGuildMemberName)
	if ((nMemberId < 0) || (nMemberId >= getNbGuildMembers()))
		return "";

	return CGuildManager::getInstance()->getGuildMembers()[nMemberId].Name;
}

// ***************************************************************************
string CLuaIHMRyzom::getGuildMemberGrade(sint32 nMemberId)
{
	//H_AUTO(Lua_CLuaIHM_getGuildMemberGrade)
	if ((nMemberId < 0) || (nMemberId >= getNbGuildMembers()))
		return "";

	return EGSPD::CGuildGrade::toString(CGuildManager::getInstance()->getGuildMembers()[nMemberId].Grade);
}

// ***************************************************************************
bool CLuaIHMRyzom::isR2Player(const std::string &sheet)
{
	//H_AUTO(Lua_CLuaIHM_isR2Player)
	const CEntitySheet *entitySheet = SheetMngr.get(CSheetId(sheet));

	if (!entitySheet) return false;

	const CCharacterSheet *chSheet = dynamic_cast<const CCharacterSheet*>(entitySheet);

	if (!chSheet) return false;

	return chSheet->R2Npc;
}

// ***************************************************************************
std::string CLuaIHMRyzom::getR2PlayerRace(const std::string &sheet)
{
	//H_AUTO(Lua_CLuaIHM_getR2PlayerRace)
	const CEntitySheet *entitySheet = SheetMngr.get(CSheetId(sheet));

	if (!entitySheet) return "";

	const CCharacterSheet *chSheet = dynamic_cast<const CCharacterSheet*>(entitySheet);

	if (!chSheet) return "";

	return EGSPD::CPeople::toString(chSheet->Race);
}

// ***************************************************************************
bool CLuaIHMRyzom::isR2PlayerMale(const std::string &sheet)
{
	//H_AUTO(Lua_CLuaIHM_isR2PlayerMale)
	const CEntitySheet *entitySheet = SheetMngr.get(CSheetId(sheet));

	if (!entitySheet) return true;

	const CCharacterSheet *chSheet = dynamic_cast<const CCharacterSheet*>(entitySheet);

	if (!chSheet) return true;

	return (chSheet->Gender == GSGENDER::male);
}

// ***************************************************************************
std::string CLuaIHMRyzom::getCharacterSheetSkel(const std::string &sheet, bool isMale)
{
	//H_AUTO(Lua_CLuaIHM_getCharacterSheetSkel)
	const CEntitySheet *sheetPtr = SheetMngr.get(CSheetId(sheet));
	const CCharacterSheet *charSheet = dynamic_cast<const CCharacterSheet*>(sheetPtr);

	if (charSheet) return charSheet->getSkelFilename();

	const CRaceStatsSheet *raceStatSheet = dynamic_cast<const CRaceStatsSheet*>(sheetPtr);

	if (raceStatSheet) return raceStatSheet->GenderInfos[isMale ? 0 : 1].Skelfilename;

	return "";
}

// ***************************************************************************
sint32	CLuaIHMRyzom::getSheetId(const std::string &itemName)
{
	//H_AUTO(Lua_CLuaIHM_getSheetId)
	return (sint32)CSheetId(itemName).asInt();
}

// ***************************************************************************
sint CLuaIHMRyzom::getCharacterSheetRegionForce(const std::string &sheet)
{
	//H_AUTO(Lua_CLuaIHM_getCharacterSheetRegionForce)
	const CCharacterSheet *charSheet = dynamic_cast<const CCharacterSheet*>(SheetMngr.get(CSheetId(sheet)));

	if (!charSheet) return 0;

	return charSheet->RegionForce;
}

// ***************************************************************************
sint CLuaIHMRyzom::getCharacterSheetRegionLevel(const std::string &sheet)
{
	//H_AUTO(Lua_CLuaIHM_getCharacterSheetRegionLevel)
	const CCharacterSheet *charSheet = dynamic_cast<const CCharacterSheet*>(SheetMngr.get(CSheetId(sheet)));

	if (!charSheet) return 0;

	return charSheet->RegionForce;
}

// ***************************************************************************
string CLuaIHMRyzom::getRegionByAlias(uint32 alias)
{
	//H_AUTO(Lua_CLuaIHM_getRegionByAlias)
	return ContinentMngr.getRegionNameByAlias(alias);
}

float CLuaIHMRyzom::getGroundZ(float x, float y)
{
	CVector vect = UserEntity->pos();
	vect.x = x;
	vect.y = y;

	UserEntity->getCollisionEntity()->snapToGround(vect);

	return vect.z;
}

void setMouseCursor(const std::string &texture)
{
	if (texture.empty())
		CTool::setMouseCursor("curs_default.tga");
	else
		CTool::setMouseCursor(texture);
}

// ***************************************************************************
#ifdef RYZOM_LUA_UCSTRING
void CLuaIHMRyzom::tell(const CLuaUCString &player, const CLuaUCString &msg)
#else
void CLuaIHMRyzom::tell(const std::string &player, const std::string &msg)
#endif
{
	//H_AUTO(Lua_CLuaIHM_tell)
	// display a /tell command in the main chat
	if (!player.empty())
	{
		if (!msg.empty())
		{
			// Parse any tokens in the message.
#ifdef RYZOM_LUA_UCSTRING
			string msg_modified = msg.Utf8;
#else
			string msg_modified = msg;
#endif

			// Parse any tokens in the text
			if (! CInterfaceManager::parseTokens(msg_modified))
			{
				return;
			}

#ifdef RYZOM_LUA_UCSTRING
			ChatMngr.tell(player.Utf8, msg_modified);
#else
			ChatMngr.tell(player, msg_modified);
#endif
		}
		else
		{
			CChatWindow *w = PeopleInterraction.ChatGroup.Window;

			if (w)
			{
				CInterfaceManager *im = CInterfaceManager::getInstance();
				w->setKeyboardFocus();
				w->enableBlink(1);
#ifdef RYZOM_LUA_UCSTRING
				w->setCommand("tell " + CEntityCL::removeTitleFromName(player.Utf8) + " ", false);
#else
				w->setCommand("tell " + CEntityCL::removeTitleFromName(player) + " ", false);
#endif
				CGroupEditBox *eb = w->getEditBox();

				if (eb != nullptr)
				{
					eb->bypassNextKey();
				}

				if (w->getContainer())
				{
					w->getContainer()->setActive(true);
					CWidgetManager::getInstance()->setTopWindow(w->getContainer());
				}
			}
		}
	}
}

// ***************************************************************************
bool CLuaIHMRyzom::isRingAccessPointInReach()
{
	//H_AUTO(Lua_CLuaIHM_isRingAccessPointInReach)
	if (BotChatPageAll->RingSessions->RingAccessPointPos == CVector::Null) return false;

	const CVectorD &vect1 = BotChatPageAll->RingSessions->RingAccessPointPos;
	CVectorD vect2 = UserEntity->pos();
	double distanceSquare = pow(vect1.x - vect2.x, 2) + pow(vect1.y - vect2.y, 2);
	return distanceSquare <= MaxTalkingDistSquare;
}

// ***************************************************************************
void CLuaIHMRyzom::updateTooltipCoords()
{
	CWidgetManager::getInstance()->updateTooltipCoords();
}

// ***************************************************************************
bool CLuaIHMRyzom::isCtrlKeyDown()
{
	//H_AUTO(Lua_CLuaIHM_isCtrlKeyDown)
	bool ctrlDown = Driver->AsyncListener.isKeyDown(KeyLCONTROL) ||
					Driver->AsyncListener.isKeyDown(KeyRCONTROL);

	if (ctrlDown) nlwarning("ctrl down");
	else nlwarning("ctrl up");

	return ctrlDown;
}

// ***************************************************************************
#ifdef RYZOM_LUA_UCSTRING
std::string CLuaIHMRyzom::encodeURLUnicodeParam(const CLuaUCString &text)
{
	//H_AUTO(Lua_CLuaIHM_encodeURLUnicodeParam)
	return convertToHTML(text.Utf8);
}
#else
std::string CLuaIHMRyzom::encodeURLUnicodeParam(const std::string &text)
{
	//H_AUTO(Lua_CLuaIHM_encodeURLUnicodeParam)
	return convertToHTML(text);
}
#endif

// ***************************************************************************
sint32 CLuaIHMRyzom::getPlayerLevel()
{
	if (!UserEntity) return -1;

	CSkillManager *pSM = CSkillManager::getInstance();
	uint32 maxskill = pSM->getBestSkillValue(SKILLS::SC);
	maxskill = std::max(maxskill, pSM->getBestSkillValue(SKILLS::SF));
	maxskill = std::max(maxskill, pSM->getBestSkillValue(SKILLS::SH));
	maxskill = std::max(maxskill, pSM->getBestSkillValue(SKILLS::SM));
	return sint32(maxskill);
}

// ***************************************************************************
sint64 CLuaIHMRyzom::getPlayerVpa()
{
	sint64 prop = NLGUI::CDBManager::getInstance()->getDbProp("SERVER:Entities:E0:P" + toString("%d", CLFECOMMON::PROPERTY_VPA))->getValue64();
	return prop;
}

// ***************************************************************************
sint64 CLuaIHMRyzom::getPlayerVpb()
{
	sint64 prop = NLGUI::CDBManager::getInstance()->getDbProp("SERVER:Entities:E0:P" + toString("%d", CLFECOMMON::PROPERTY_VPB))->getValue64();
	return prop;
}

// ***************************************************************************
sint64 CLuaIHMRyzom::getPlayerVpc()
{
	sint64 prop = NLGUI::CDBManager::getInstance()->getDbProp("SERVER:Entities:E0:P" + toString("%d", CLFECOMMON::PROPERTY_VPC))->getValue64();
	return prop;
}

// ***************************************************************************
sint32 CLuaIHMRyzom::getTargetLevel()
{
	CEntityCL *target = getTargetEntity();

	if (!target) return -1;

	if (target->isPlayer())
	{
		CInterfaceManager *pIM = CInterfaceManager::getInstance();
		CCDBNodeLeaf *pDbPlayerLevel = NLGUI::CDBManager::getInstance()->getDbProp(CWidgetManager::getInstance()->getParser()->getDefine("target_player_level"));
		return pDbPlayerLevel ? pDbPlayerLevel->getValue32() : -1;
	}
	else
	{
		CCharacterSheet *pCS = dynamic_cast<CCharacterSheet*>(SheetMngr.get(target->sheetId()));

		if (!pCS) return -1;

		// only display the consider if the target is attackable #523
		if (!pCS->Attackable) return -1;

		if (!target->properties().attackable()) return -1;

		return sint32(pCS->Level);
	}

	return -1;
}

// ***************************************************************************
#ifdef RYZOM_LUA_UCSTRING
CLuaUCString CLuaIHMRyzom::getTargetSheet()
{
	CEntityCL *target = getTargetEntity();
	if (!target) return CLuaUCString();

	return target->sheetId().toString();
}
#else
std::string CLuaIHMRyzom::getTargetSheet()
{
	CEntityCL *target = getTargetEntity();
	if (!target) return std::string();

	return target->sheetId().toString();
}
#endif

// ***************************************************************************
sint64 CLuaIHMRyzom::getTargetVpa()
{
	CEntityCL *target = getTargetEntity();
	if (!target) return 0;

	sint64 prop = NLGUI::CDBManager::getInstance()->getDbProp("SERVER:Entities:E" + toString("%d", getTargetSlotNr()) + ":P" + toString("%d", CLFECOMMON::PROPERTY_VPA))->getValue64();

	return prop;
}

// ***************************************************************************
sint64 CLuaIHMRyzom::getTargetVpb()
{
	CEntityCL *target = getTargetEntity();
	if (!target) return 0;

	sint64 prop = NLGUI::CDBManager::getInstance()->getDbProp("SERVER:Entities:E" + toString("%d", getTargetSlotNr()) + ":P" + toString("%d", CLFECOMMON::PROPERTY_VPB))->getValue64();

	return prop;
}

// ***************************************************************************
sint64 CLuaIHMRyzom::getTargetVpc()
{
	CEntityCL *target = getTargetEntity();
	if (!target) return 0;

	sint64 prop = NLGUI::CDBManager::getInstance()->getDbProp("SERVER:Entities:E" + toString("%d", getTargetSlotNr()) + ":P" + toString("%d", CLFECOMMON::PROPERTY_VPC))->getValue64();

	return prop;
}

// ***************************************************************************
sint32 CLuaIHMRyzom::getTargetForceRegion()
{
	CEntityCL *target = getTargetEntity();

	if (!target) return -1;

	if (target->isPlayer())
	{
		CInterfaceManager *pIM = CInterfaceManager::getInstance();
		CCDBNodeLeaf *pDbPlayerLevel = NLGUI::CDBManager::getInstance()->getDbProp(CWidgetManager::getInstance()->getParser()->getDefine("target_player_level"));

		if (!pDbPlayerLevel) return -1;

		sint nLevel = pDbPlayerLevel->getValue32();

		if (nLevel < 250)
		{
			return (sint32)((nLevel < 20) ? 1 : (nLevel / 50) + 2);
		}
		else
		{
			return 8;
		}
	}
	else
	{
		CCharacterSheet *pCS = dynamic_cast<CCharacterSheet*>(SheetMngr.get(target->sheetId()));
		return pCS ? (sint32) pCS->RegionForce : -1;
	}

	return 0;
}

// ***************************************************************************
sint32 CLuaIHMRyzom::getTargetLevelForce()
{
	CEntityCL *target = getTargetEntity();

	if (!target) return -1;

	if (target->isPlayer())
	{
		CInterfaceManager *pIM = CInterfaceManager::getInstance();
		CCDBNodeLeaf *pDbPlayerLevel = NLGUI::CDBManager::getInstance()->getDbProp(CWidgetManager::getInstance()->getParser()->getDefine("target_player_level"));

		if (!pDbPlayerLevel) return -1;

		sint nLevel = pDbPlayerLevel->getValue32();

		if (nLevel < 250)
		{
			return (sint32)(((nLevel % 50) * 5 / 50) + 1);
		}
		else
		{
			return 6;
		}
	}
	else
	{
		CCharacterSheet *pCS = dynamic_cast<CCharacterSheet*>(SheetMngr.get(target->sheetId()));
		return pCS ? (sint32) pCS->ForceLevel : -1;
	}

	return 0;
}

// ***************************************************************************
bool CLuaIHMRyzom::isTargetNPC()
{
	CEntityCL *target = getTargetEntity();

	if (!target) return false;

	return target->isNPC();
}

// ***************************************************************************
bool CLuaIHMRyzom::isTargetPlayer()
{
	CEntityCL *target = getTargetEntity();

	if (!target) return false;

	return target->isPlayer();
}


// ***************************************************************************
bool CLuaIHMRyzom::isTargetUser()
{
	CEntityCL *target = getTargetEntity();

	if (!target) return false;

	return target->isUser();
}

// ***************************************************************************
bool CLuaIHMRyzom::isPlayerInPVPMode()
{
	if (!UserEntity) return false;

	return (UserEntity->getPvpMode() & PVP_MODE::PvpFaction || UserEntity->getPvpMode() & PVP_MODE::PvpFactionFlagged || UserEntity->getPvpMode() & PVP_MODE::PvpZoneFaction)  != 0;
}

// ***************************************************************************
bool CLuaIHMRyzom::isTargetInPVPMode()
{
	CEntityCL *target = getTargetEntity();

	if (!target) return false;

	return (target->getPvpMode() & PVP_MODE::PvpFaction || target->getPvpMode() & PVP_MODE::PvpFactionFlagged || target->getPvpMode() & PVP_MODE::PvpZoneFaction)  != 0;
}

// ***************************************************************************
std::string	CLuaIHMRyzom::createGotoFileButtonTag(const char *fileName, uint line)
{
	//H_AUTO(Lua_CLuaIHM_createGotoFileButtonTag)
	if (ClientCfg.LuaDebugInfoGotoButtonEnabled)
	{
		// TODO nico : put this in the interface
		// add a command button to jump to the wanted file
		return toString("/$$%s|%s|lua|%s('%s',   %d)$$/",
						ClientCfg.LuaDebugInfoGotoButtonTemplate.c_str(),
						ClientCfg.LuaDebugInfoGotoButtonCaption.c_str(),
						ClientCfg.LuaDebugInfoGotoButtonFunction.c_str(),
						fileName,
						line
					   );
	}

	return "";
}

// ***************************************************************************
void CLuaIHMRyzom::setDbRGBA(const std::string &dbProp, const NLMISC::CRGBA &color)
{
	//H_AUTO(Lua_CLuaIHM_setDbRGBA)
	static const std::string dbServer = "SERVER:";
	static const std::string dbLocal = "LOCAL:";
	static const std::string dbLocalR2 = "LOCAL:R2";

	// do not allow write on SERVER: or LOCAL:
	if ((dbProp.compare(0, dbServer.size(), dbServer) == 0) || (dbProp.compare(0, dbLocal.size(), dbLocal) == 0))
	{
		if (dbProp.compare(0, dbLocalR2.size(), dbLocalR2) != 0)
		{
			nlstop;
			throw ELuaIHMException("setDbRGBA(): You are not allowed to write on 'SERVER:...' or 'LOCAL:...' database");
		}
	}
	// write to the db
	CCDBNodeLeaf *node = NLGUI::CDBManager::getInstance()->getDbProp(dbProp, true);
	if (node)
		node->setValue64(color.R+(color.G<<8)+(color.B<<16)+(color.A<<24));
	return;
}

// ***************************************************************************
std::string CLuaIHMRyzom::getDbRGBA(const std::string &dbProp)
{
	//H_AUTO(Lua_CLuaIHM_getDbRGBA)
	CCDBNodeLeaf *node = NLGUI::CDBManager::getInstance()->getDbProp(dbProp, false);
	if (node)
	{
		CRGBA color = CRGBA::White;
		sint64 rgba = (sint64)node->getValue64();

		color.R = (sint8)(rgba & 0xff);
		color.G = (sint8)((rgba >> 8) & 0xff);
		color.B = (sint8)((rgba >> 16) & 0xff);
		color.A = (sint8)((rgba >> 24) & 0xff);

		return toString("%i %i %i %i", color.R, color.G, color.B, color.A);
	}
	return "";
}

// ***************************************************************************
int CLuaIHMRyzom::displayChatMessage(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_displayChatMessage)
	const char *funcName = "displayChatMessage";
	CLuaIHM::checkArgMin(ls, funcName, 2);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);

	CInterfaceProperty prop;
	CChatStdInput &ci = PeopleInterraction.ChatInput;

	std::string msg = ls.toString(1);
	const std::string dbPath = "UI:SAVE:CHAT:COLORS";

	if (ls.type(2) == LUA_TSTRING)
	{
		std::string input = toLowerAscii(ls.toString(2));
		if (input == "around")
		{
			prop.readRGBA(std::string(dbPath + ":SAY").c_str(), " ");
			ci.AroundMe.displayMessage(msg, prop.getRGBA());
		}
		else if (input == "region")
		{
			prop.readRGBA(std::string(dbPath + ":REGION").c_str(), " ");
			ci.Region.displayMessage(msg, prop.getRGBA());
		}
		else if (input == "universe")
		{
			prop.readRGBA(std::string(dbPath + ":UNIVERSE_NEW").c_str(), " ");
			ci.Universe.displayMessage(msg, prop.getRGBA());
		}
		else if (input == "guild")
		{
			prop.readRGBA(std::string(dbPath + ":CLADE").c_str(), " ");
			ci.Guild.displayMessage(msg, prop.getRGBA());
		}
		else if (input == "team")
		{
			prop.readRGBA(std::string(dbPath + ":GROUP").c_str(), " ");
			ci.Team.displayMessage(msg, prop.getRGBA());
		}
	}
	if (ls.type(2) == LUA_TNUMBER)
	{
		sint64 id = ls.toInteger(2);
		prop.readRGBA(toString("%s:DYN:%i", dbPath.c_str(), id).c_str(), " ");
		if (id >= 0 && id < CChatGroup::MaxDynChanPerPlayer)
			ci.DynamicChat[id].displayMessage(msg, prop.getRGBA());
	}
	return 1;
}
