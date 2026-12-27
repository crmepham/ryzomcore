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
#include "spires_window.h"

#include "game_share/generic_xml_msg_mngr.h"
#include "game_share/spire_defs.h"
#include "interface_v3/interface_manager.h"
#include "interface_v3/group_compas.h"
#include "net_manager.h"
#include "string_manager_client.h"

#include "nel/gui/lua_manager.h"
#include "nel/gui/widget_manager.h"
#include "nel/gui/interface_group.h"
#include "nel/misc/time_nl.h"

using namespace NLMISC;

namespace CSpires
{
	static CSpireClientState State;
	// the last time a list was asked for because an update did not fit (no more than one request in a few seconds, so that it cannot loop)
	static TTime LastGapRequest = 0;
	static const TTime GapRequestMs = 3000;

	static const char *WindowId = "ui:interface:spires";

	// how long a message waited on its way
	static sint64 ageOf(uint32 sentTick)
	{
		return CSpireClientState::age(sentTick, NetMngr.getCurrentServerTick(), NetMngr.getMsPerTick());
	}

	static void refreshWindow()
	{
		CInterfaceGroup *win = dynamic_cast<CInterfaceGroup *>(CWidgetManager::getInstance()->getElementFromId(WindowId));
		if (win != NULL && win->getActive())
			CLuaManager::getInstance().executeLuaScript("game:spiresRefresh()", false);
	}

	void setList(const CSpireListMsg &msg)
	{
		// a list that does not fit the table is not shown
		if (State.setList(msg, CTime::getLocalTime(), ageOf(msg.SentTick)))
			refreshWindow();
	}

	void update(const CSpireUpdateMsg &msg)
	{
		const TTime now = CTime::getLocalTime();
		switch (State.update(msg, now, ageOf(msg.SentTick)))
		{
		case CSpireClientState::Applied:
			refreshWindow();
			break;
		case CSpireClientState::NeedList:
			// before any list, or another version than the one the update goes from: the server answers with the list
			if (now - LastGapRequest >= GapRequestMs || LastGapRequest == 0)
			{
				LastGapRequest = now;
				request();
			}
			break;
		default:
			break;
		}
	}

	void setSelf(const CSpireSelfMsg &msg)
	{
		if (State.setSelf(msg, CTime::getLocalTime()))
			refreshWindow();
	}

	const CSpireListMsg *get()
	{
		return State.has() ? &State.list() : NULL;
	}

	uint32 version()
	{
		return State.version();
	}

	TTime arrivedAt()
	{
		return State.changedAt();
	}

	uint32 secondsLeft()
	{
		return State.secondsLeft(CTime::getLocalTime());
	}

	uint32 takeoverLeft(uint index)
	{
		return State.takeoverLeft(index, CTime::getLocalTime());
	}

	uint32 calmLeft(uint index)
	{
		return State.calmLeft(index, CTime::getLocalTime());
	}

	void clear()
	{
		State.clear();
		LastGapRequest = 0;
	}

	void request()
	{
		CBitMemStream out;
		if (!GenericMsgHeaderMngr.pushNameToStream("SPIRES:REQUEST", out))
		{
			nlwarning("SPIRES:REQUEST: unknown message name");
			return;
		}
		uint32 held = State.version();
		out.serial(held);
		NetMngr.push(out);
	}

	void close()
	{
		CBitMemStream out;
		if (!GenericMsgHeaderMngr.pushNameToStream("SPIRES:CLOSE", out))
		{
			nlwarning("SPIRES:CLOSE: unknown message name");
			return;
		}
		NetMngr.push(out);
	}

	std::string title(uint index)
	{
		if (index >= NbSpireDefs)
			return std::string();
		// the names are looked up once (the words of the places never change while the client runs)
		static std::string cache[NbSpireDefs];
		if (!cache[index].empty())
			return cache[index];
		// "spire_libertylake" -> the place word "region_libertylake" (all 39 spires have one with that name)
		std::string name = spireDefs()[index].Name;
		if (name.compare(0, 6, "spire_") == 0)
			name.erase(0, 6);
		const std::string key = "region_" + name;
		const char *word = STRING_MANAGER::CStringManagerClient::getPlaceLocalizedName(key);
		if (word != NULL && word[0] != 0 && key != word)
		{
			cache[index] = word;
			return cache[index];
		}
		// no place word: the name, readable
		for (uint i = 0; i < name.size(); ++i)
			if (name[i] == '_')
				name[i] = ' ';
		return name;
	}

	void setCompass(uint index)
	{
		if (index >= NbSpireDefs)
			return;
		CGroupCompas *compass = dynamic_cast<CGroupCompas *>(CWidgetManager::getInstance()->getElementFromId("ui:interface:compass"));
		if (compass == NULL)
			return;
		CCompassTarget target;
		target.setType(CCompassTarget::ContinentLandMark);
		target.Name = title(index);
		target.Pos.set((float)spireDefs()[index].X, (float)spireDefs()[index].Y);
		compass->setActive(true);
		compass->setTarget(target);
		compass->blink();
		CWidgetManager::getInstance()->setTopWindow(compass);
	}
}
