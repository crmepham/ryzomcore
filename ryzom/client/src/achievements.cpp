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
#include "achievements.h"

#include "game_share/character_title.h"
#include "game_share/gender.h"
#include "interface_v3/interface_manager.h"
#include "interface_v3/group_in_scene_bubble.h"
#include "string_manager_client.h"
#include "user_entity.h"
#include "fx_manager.h"
#include "client_cfg.h"
#include "nel/gui/action_handler.h"

#include "nel/gui/lua_manager.h"
#include "nel/gui/widget_manager.h"
#include "nel/gui/interface_group.h"
#include "nel/misc/command.h"
#include "nel/misc/i18n.h"

#include <ctime>
#include <vector>

using namespace NLMISC;

namespace CAchievements
{
	static CAchievementListMsg List;
	// updates that arrived before any list
	static std::vector<CAchievementMsg::SProgress> Pending;

	static const char *WindowId = "ui:interface:achievements";

	static void setEnabled(bool enabled)
	{
		CCDBNodeLeaf *leaf = NLGUI::CDBManager::getInstance()->getDbProp("UI:VARIABLES:ACHIEVEMENTS_ENABLED", false);
		if (leaf != NULL)
			leaf->setValue64(enabled ? 1 : 0);
		if (!enabled)
		{
			CInterfaceGroup *win = dynamic_cast<CInterfaceGroup *>(CWidgetManager::getInstance()->getElementFromId(WindowId));
			if (win != NULL && win->getActive())
				win->setActive(false);
		}
	}

	static CAchievementMsg::SEntry *find(const std::string &id)
	{
		for (uint i = 0; i < List.Entries.size(); ++i)
			if (List.Entries[i].State.Id == id)
				return &List.Entries[i];
		return NULL;
	}

	static void refreshWindow()
	{
		CInterfaceGroup *win = dynamic_cast<CInterfaceGroup *>(CWidgetManager::getInstance()->getElementFromId(WindowId));
		if (win != NULL && win->getActive())
			CLuaManager::getInstance().executeLuaScript("game:achRefresh()", false);
	}

	std::string name(const std::string &id)
	{
		const std::string key = "uiAch_" + id;
		return CI18N::hasTranslation(key) ? CI18N::get(key) : id;
	}

	std::string description(const std::string &id)
	{
		const std::string key = "uiAchDesc_" + id;
		return CI18N::hasTranslation(key) ? CI18N::get(key) : std::string();
	}

	std::string categoryName(const std::string &id)
	{
		const std::string key = "uiAchCat_" + id;
		return CI18N::hasTranslation(key) ? CI18N::get(key) : id;
	}

	std::string titleName(uint16 title)
	{
		if (title >= CHARACTER_TITLE::NB_CHARACTER_TITLE)
			return std::string();
		const bool woman = UserEntity != NULL && UserEntity->getGender() == GSGENDER::female;
		return STRING_MANAGER::CStringManagerClient::getTitleLocalizedName(
			CHARACTER_TITLE::toString((CHARACTER_TITLE::ECharacterTitle)title), woman);
	}

	std::string dateText(uint32 date)
	{
		if (date == 0)
			return std::string();
		const time_t t = (time_t)date;
		struct tm lt;
#ifdef NL_OS_WINDOWS
		if (localtime_s(&lt, &t) != 0)
			return std::string();
#else
		if (localtime_r(&t, &lt) == NULL)
			return std::string();
#endif
		char buf[32];
		strftime(buf, sizeof(buf), "%d/%m/%Y", &lt);
		return buf;
	}

	const CAchievementListMsg &get()
	{
		return List;
	}

	void clear()
	{
		List = CAchievementListMsg();
		Pending.clear();
		setEnabled(false);
	}

	bool isEnabled()
	{
		CCDBNodeLeaf *leaf = NLGUI::CDBManager::getInstance()->getDbProp("UI:VARIABLES:ACHIEVEMENTS_ENABLED", false);
		return leaf != NULL && leaf->getValue64() != 0;
	}

	void setList(const CAchievementListMsg &msg)
	{
		// the server sent a list: it has the achievements on, the taskbar button and the window are available
		setEnabled(true);
		List = msg;
		// updates that came first are merged quietly: the list already says what happened since
		for (uint i = 0; i < Pending.size(); ++i)
		{
			CAchievementMsg::SEntry *e = find(Pending[i].Id);
			if (e != NULL)
				e->State = Pending[i];
		}
		Pending.clear();
		refreshWindow();
	}

	void update(const CAchievementUpdateMsg &msg)
	{
		std::vector<CAchievementMsg::SProgress> done;
		for (uint i = 0; i < msg.Changed.size(); ++i)
		{
			const CAchievementMsg::SProgress &p = msg.Changed[i];
			CAchievementMsg::SEntry *e = find(p.Id);
			if (e == NULL)
			{
				Pending.push_back(p);
				if (p.DoneDate != 0)
					done.push_back(p);
				continue;
			}
			const bool wasDone = e->State.DoneDate != 0;
			e->State = p;
			if (!wasDone && p.DoneDate != 0)
				done.push_back(p);
		}

		if (!done.empty())
		{
			CInterfaceManager *pIM = CInterfaceManager::getInstance();
			if (msg.Announce)
			{
				// Classic+: the level up effect, and a message in the middle of the screen as for a level up
				bool fx = false;
				for (uint i = 0; i < done.size(); ++i)
				{
					const std::string desc = description(done[i].Id);
					if (find(done[i].Id) != NULL && !desc.empty())
					{
						std::string popup = CI18N::get("uiAchCompletedPopup");
						strFindReplace(popup, "%1", desc);
						InSceneBubbleManager.addMessagePopup(popup, CRGBA(214, 170, 40),
							CWidgetManager::getInstance()->getSystemOption(CWidgetManager::OptionTimeoutMessages).getValSInt32());
						if (!fx && UserEntity != NULL)
						{
							// Classic+: the level-up sparkle without its own sound, and the quest completion jingle
							NL3D::UParticleSystemInstance achFX = FXMngr.instantFX(ClientCfg.SkillUpFXName);
							if (!achFX.empty())
							{
								achFX.stopSound(); // also applies when the system is created later
								achFX.setClusterSystem(UserEntity->getClusterSystem());
								achFX.setPos(UserEntity->pos());
							}
							CAHManager::getInstance()->runActionHandler("play_event_music", NULL, "music=Quest End.ogg|loop=0|xfade=0");
							fx = true;
						}
					}
				}
				for (uint i = 0; i < done.size(); ++i)
				{
					// one line: the achievement by what was done (its description), or its name if it has none
					const std::string desc = description(done[i].Id);
					std::string line = CI18N::get("uiAchAnnounce");
					strFindReplace(line, "%1", desc.empty() ? name(done[i].Id) : desc);
					pIM->displaySystemInfo(line, "ACH");
				}
			}
			else
			{
				std::string line = CI18N::get("uiAchCatchUp");
				strFindReplace(line, "%1", toString((uint)done.size()));
				pIM->displaySystemInfo(line, "ACH");
			}
		}
		refreshWindow();
	}
}

// Test data without a server: a few categories and entries, some done, some half way, one with a title.
NLMISC_COMMAND(achievementsFake, "fill the achievements window with test data (no server needed)", "[announce]")
{
	CAchievementListMsg msg;
	const char *cats[][2] = { { "general", "ico_task_generic.tga" }, { "exploration", "LM_continent.tga" },
		{ "skills", "ico_cataliseur_xp.tga" }, { "hunting", "r2ed_feature_bandit_camp.tga" } };
	for (uint c = 0; c < 4; ++c)
	{
		CAchievementMsg::SCategory cat;
		cat.Id = cats[c][0];
		cat.Icon = cats[c][1];
		msg.Categories.push_back(cat);
		for (uint i = 0; i < 6 + c * 3; ++i)
		{
			CAchievementMsg::SEntry e;
			e.State.Id = toString("fake_%s_%u", cat.Id.c_str(), i);
			e.Category = cat.Id;
			e.Icon = cat.Icon;
			e.Target = (i % 3 == 0) ? 1 : 100 * (i + 1);
			e.State.Progress = (i % 4 == 0) ? e.Target : (e.Target > 1 ? e.Target / 3 : 0);
			e.State.DoneDate = (e.State.Progress >= e.Target) ? (uint32)time(NULL) - 86400 * (i + 1) : 0;
			if (e.State.DoneDate != 0)
				e.State.DoneByName = (i % 2 == 0) ? "Xymoros" : "Final";
			e.State.Permille = (uint16)((i * 137 + c * 29) % 1000);
			e.Points = (uint16)(10 * (1 + i % 5));
			e.Title = (i == 4) ? (uint16)CHARACTER_TITLE::Title00001 : (uint16)CHARACTER_TITLE::NB_CHARACTER_TITLE;
			msg.Entries.push_back(e);
		}
	}
	CAchievements::setList(msg);

	if (args.size() == 1)
	{
		// complete one more entry as if it just happened
		CAchievementUpdateMsg up;
		up.Announce = true;
		CAchievementMsg::SProgress p;
		p.Id = "fake_general_1";
		p.Progress = 100;
		p.DoneDate = (uint32)time(NULL);
		up.Changed.push_back(p);
		CAchievements::update(up);
	}
	return true;
}
