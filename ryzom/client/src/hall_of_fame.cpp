// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2010-2019  Winch Gate Property Limited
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
#include "hall_of_fame.h"

#include "game_share/generic_xml_msg_mngr.h"
#include "game_share/skills.h"
#include "interface_v3/interface_manager.h"
#include "net_manager.h"
#include "string_manager_client.h"

#include "nel/gui/lua_manager.h"
#include "nel/gui/widget_manager.h"
#include "nel/gui/interface_group.h"
#include "nel/misc/command.h"
#include "nel/misc/i18n.h"

#include <ctime>

using namespace NLMISC;

namespace CHallOfFame
{
	static CHallOfFameListMsg List;
	static CHallOfFamePointsListMsg PointsList;
	static CHallOfFameMonthlyListMsg MonthlyList;
	static CHallOfFameSpireListMsg SpireList;

	static const char *WindowId = "ui:interface:hall_of_fame";

	static void refreshWindow()
	{
		CInterfaceGroup *win = dynamic_cast<CInterfaceGroup *>(CWidgetManager::getInstance()->getElementFromId(WindowId));
		if (win != NULL && win->getActive())
			CLuaManager::getInstance().executeLuaScript("game:hofRefresh()", false);
	}

	const CHallOfFameListMsg &get()
	{
		return List;
	}

	void clear()
	{
		List = CHallOfFameListMsg();
		PointsList = CHallOfFamePointsListMsg();
		MonthlyList = CHallOfFameMonthlyListMsg();
		SpireList = CHallOfFameSpireListMsg();
	}

	const CHallOfFamePointsListMsg &getPointsList()
	{
		return PointsList;
	}

	const CHallOfFameMonthlyListMsg &getMonthlyList()
	{
		return MonthlyList;
	}

	const CHallOfFameSpireListMsg &getSpireList()
	{
		return SpireList;
	}

	void setSpireList(const CHallOfFameSpireListMsg &msg)
	{
		SpireList = msg;
		refreshWindow();
	}

	void requestSpires(uint32 list, uint32 side, uint32 spire)
	{
		CBitMemStream out;
		if (!GenericMsgHeaderMngr.pushNameToStream("HALL_OF_FAME:REQUEST_SPIRES", out))
		{
			nlwarning("HALL_OF_FAME:REQUEST_SPIRES: unknown message name");
			return;
		}
		uint8 l = (uint8)list, s = (uint8)side, p = (uint8)spire;
		out.serial(l);
		out.serial(s);
		out.serial(p);
		NetMngr.push(out);
	}

	void setPointsList(const CHallOfFamePointsListMsg &msg)
	{
		PointsList = msg;
		refreshWindow();
	}

	void setMonthlyList(const CHallOfFameMonthlyListMsg &msg)
	{
		MonthlyList = msg;
		refreshWindow();
	}

	void requestPoints(uint32 race, uint32 cult, uint32 kind, uint32 level)
	{
		CBitMemStream out;
		if (!GenericMsgHeaderMngr.pushNameToStream("HALL_OF_FAME:REQUEST_POINTS", out))
		{
			nlwarning("HALL_OF_FAME:REQUEST_POINTS: unknown message name");
			return;
		}
		uint8 r = (uint8)race, c = (uint8)cult, k = (uint8)kind;
		uint16 l = (uint16)level;
		out.serial(r);
		out.serial(c);
		out.serial(k);
		out.serial(l);
		NetMngr.push(out);
	}

	void requestMonthly(uint32 race, uint32 cult, uint32 list)
	{
		CBitMemStream out;
		if (!GenericMsgHeaderMngr.pushNameToStream("HALL_OF_FAME:REQUEST_MONTHLY", out))
		{
			nlwarning("HALL_OF_FAME:REQUEST_MONTHLY: unknown message name");
			return;
		}
		uint8 r = (uint8)race, c = (uint8)cult, l = (uint8)list;
		out.serial(r);
		out.serial(c);
		out.serial(l);
		NetMngr.push(out);
	}

	std::string monthName(uint32 month)
	{
		const uint32 m = month % 100;
		if (month / 100 < 2000 || m < 1 || m > 12)
			return std::string();
		return CI18N::get(toString("uiMonth%02u", m)) + " " + toString("%u", month / 100);
	}

	void setList(const CHallOfFameListMsg &msg)
	{
		List = msg;
		refreshWindow();
	}

	void request(const std::string &skill, uint32 race, uint32 cult, uint32 level, uint32 kind)
	{
		CBitMemStream out;
		if (!GenericMsgHeaderMngr.pushNameToStream("HALL_OF_FAME:REQUEST", out))
		{
			nlwarning("HALL_OF_FAME:REQUEST: unknown message name");
			return;
		}
		std::string s = skill;
		uint8 r = (uint8)race, c = (uint8)cult, l = (uint8)level, k = (uint8)kind;
		out.serial(s);
		out.serial(r);
		out.serial(c);
		out.serial(l);
		out.serial(k);
		NetMngr.push(out);
	}

	std::string skillName(const std::string &skill)
	{
		const SKILLS::ESkills e = SKILLS::toSkill(skill);
		if (e == SKILLS::unknown)
			return skill;
		const char *name = STRING_MANAGER::CStringManagerClient::getSkillLocalizedName(e);
		return (name != NULL && name[0] != 0) ? std::string(name) : skill;
	}

	std::string raceName(uint32 race)
	{
		switch (race)
		{
		case 1: return CI18N::get("ioFyros");
		case 2: return CI18N::get("ioMatis");
		case 3: return CI18N::get("ioTryker");
		case 4: return CI18N::get("ioZorai");
		default: return std::string();
		}
	}

	std::string cultName(uint32 cult)
	{
		switch (cult)
		{
		case 1: return CI18N::get("ioKami");
		case 2: return CI18N::get("ioKaravan");
		case 3: return CI18N::get("uiPvpClanNeutral");
		default: return std::string();
		}
	}
}

// Opens the Hall of Fame window (the stele does the same)
NLMISC_COMMAND(halloffame, "open the Hall of Fame window (the records of the skills that reached 100, 150, 200 and 250)", "")
{
	CInterfaceGroup *win = dynamic_cast<CInterfaceGroup *>(CWidgetManager::getInstance()->getElementFromId("ui:interface:hall_of_fame"));
	if (win == NULL)
	{
		log.displayNL("The Hall of Fame window is not loaded");
		return false;
	}
	win->setActive(true);
	return true;
}

// Test data without a server
NLMISC_COMMAND(hallOfFameFake, "fill the Hall of Fame window with test data (no server needed); points: the Points tab, monthly [list]: the Monthly tab; spires [list]: the Spires tab (0 contributors of all time, 1 this month, 2 points, 3 history)", "[points|monthly [list]|spires [list]]")
{
	CInterfaceGroup *fakeWin = dynamic_cast<CInterfaceGroup *>(CWidgetManager::getInstance()->getElementFromId("ui:interface:hall_of_fame"));
	if (!args.empty() && args[0] == "points")
	{
		CHallOfFamePointsListMsg msg;
		msg.Kind = 0;
		for (uint i = 0; i < 25; ++i)
		{
			CHallOfFamePointsListMsg::SRow r;
			r.Name = (i % 2) ? "Xymoros" : "Final";
			r.Race = (uint8)(1 + i % 4);
			r.Cult = (uint8)(1 + i % 3);
			r.Points = 4015 - i * 97;
			msg.Rows.push_back(r);
		}
		msg.OwnRank = 37;
		msg.OwnPoints = 1240;
		CHallOfFame::setPointsList(msg);
		if (fakeWin != NULL)
			fakeWin->setActive(true);
		return true;
	}
	if (!args.empty() && args[0] == "monthly")
	{
		CHallOfFameMonthlyListMsg msg;
		uint32 list = 0;
		if (args.size() >= 2)
			fromString(args[1], list);
		msg.List = (uint8)list;
		msg.Month = 202612;
		for (uint i = 0; i < 25; ++i)
		{
			CHallOfFameMonthlyListMsg::SRow r;
			r.Name = (i % 2) ? "Xymoros" : "Final";
			r.Race = (uint8)(1 + i % 4);
			r.Cult = (uint8)(1 + i % 3);
			r.Value = (list >= 3 ? 6000 * 40 : 1000) - i * (list >= 3 ? 9000 : 31);
			msg.Rows.push_back(r);
		}
		msg.OwnRank = 12;
		msg.OwnValue = msg.Rows[11].Value;
		msg.ChampionMonth = 202611;
		for (uint i = 0; i < 3; ++i)
		{
			CHallOfFameMonthlyListMsg::SRow r;
			r.Name = (i % 2) ? "Xymoros" : "Final";
			r.Race = (uint8)(1 + i);
			r.Cult = (uint8)(1 + i);
			r.Value = (list >= 3 ? 6000 * 50 : 1200) - i * 15000;
			msg.Champions.push_back(r);
		}
		CHallOfFame::setMonthlyList(msg);
		if (fakeWin != NULL)
			fakeWin->setActive(true);
		return true;
	}
	if (!args.empty() && args[0] == "spires")
	{
		CHallOfFameSpireListMsg msg;
		uint32 list = 0;
		if (args.size() >= 2)
			fromString(args[1], list);
		msg.List = (uint8)list;
		msg.Month = 202612;
		if (list == 3)
		{
			for (uint i = 0; i < 12; ++i)
			{
				CHallOfFameSpireListMsg::SEvent e;
				e.Spire = (uint8)(1 + (i * 7) % NbSpireDefs);
				e.What = (uint8)(1 + i % 4);
				e.Side = (uint8)(1 + i % 2);
				e.Date = (uint32)time(NULL) - 86400 * (i * 3);
				msg.Events.push_back(e);
			}
		}
		else
		{
			for (uint i = 0; i < 25; ++i)
			{
				CHallOfFameSpireListMsg::SRow r;
				r.Name = (i % 2) ? "Xymoros" : "Final";
				r.Race = (uint8)(1 + i % 4);
				r.Cult = (uint8)(1 + i % 2);
				r.Value = (list == 2 ? 4015 : 300) - i * (list == 2 ? 97 : 11);
				msg.Rows.push_back(r);
			}
			msg.OwnRank = 12;
			msg.OwnValue = msg.Rows[11].Value;
		}
		CHallOfFame::setSpireList(msg);
		if (fakeWin != NULL)
			fakeWin->setActive(true);
		return true;
	}
	CHallOfFameListMsg msg;
	const char *skills[] = { "SFM", "SCA", "SHFM", "SMO" };
	msg.Level = 250;
	msg.Kind = 0;
	for (uint i = 0; i < 25; ++i)
	{
		CHallOfFameListMsg::SRow r;
		r.Name = (i % 2) ? "Xymoros" : "Final";
		r.Race = (uint8)(1 + i % 4);
		r.Cult = (uint8)(1 + i % 3);
		r.Skill = skills[i % 4];
		r.Date = (uint32)time(NULL) - 86400 * (30 - i);
		r.Played = 3600 * (50 + i) + 60 * (i * 7 % 60);
		msg.Rows.push_back(r);
	}
	for (uint i = 0; i < 4; ++i)
		msg.Skills.push_back(skills[i]);
	CHallOfFame::setList(msg);
	CInterfaceGroup *win = dynamic_cast<CInterfaceGroup *>(CWidgetManager::getInstance()->getElementFromId("ui:interface:hall_of_fame"));
	if (win != NULL)
		win->setActive(true);
	return true;
}
