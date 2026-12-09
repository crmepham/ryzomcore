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


#ifndef CL_ACHIEVEMENTS_H
#define CL_ACHIEVEMENTS_H

#include "game_share/msg_client_server.h"

#include <string>

/**
 * Classic+ achievements, as the server sends them (ACHIEVEMENTS:LIST and ACHIEVEMENTS:UPDATE).
 * The server owns the definitions and the progress; this keeps the last list and merges the updates by id.
 * The window (achievements.xml / achievements.lua) reads it through the Lua function getAchievements().
 */
namespace CAchievements
{
	/// replace everything with an ACHIEVEMENTS:LIST message; refreshes the window when it is open
	void setList(const CAchievementListMsg &msg);
	/// merge an ACHIEVEMENTS:UPDATE message by id, tell the player about the completions, refresh the window
	void update(const CAchievementUpdateMsg &msg);
	/// forget everything (leaving the game); the achievements button and window go away again
	void clear();

	/// true once the server has sent a list (the server has the achievements switched on): UI:VARIABLES:ACHIEVEMENTS_ENABLED
	bool isEnabled();

	/// the last list, with the updates merged
	const CAchievementListMsg &get();

	/// name of an achievement ("uiAch_<id>"), the id itself when there is no text
	std::string name(const std::string &id);
	/// description of an achievement ("uiAchDesc_<id>"), empty when there is no text
	std::string description(const std::string &id);
	/// name of a category ("uiAchCat_<id>"), the id itself when there is no text
	std::string categoryName(const std::string &id);
	/// localised name of an achievement title, empty for CHARACTER_TITLE::NB_CHARACTER_TITLE
	std::string titleName(uint16 title);
	/// dd/mm/yyyy in local time of a date in seconds since 1970 (UTC), empty for 0
	std::string dateText(uint32 date);
}

#endif // CL_ACHIEVEMENTS_H
