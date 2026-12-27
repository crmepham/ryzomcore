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


#ifndef CL_HALL_OF_FAME_H
#define CL_HALL_OF_FAME_H

#include "game_share/msg_client_server.h"
#include "game_share/skills.h"

#include <string>

/**
 * Classic+ Hall of Fame: the records of the skills that reached 100, 150, 200 and 250 (see CHallOfFameListMsg).
 * The server keeps the records and sends one list at a time, the one the window asked for (HALL_OF_FAME:REQUEST).
 * The window (hall_of_fame.xml / hall_of_fame.lua) reads the last list through the Lua function getHallOfFame() and
 * asks for another one with sendHallOfFameRequest(). It is opened by the stele (a bot with "web: MENU_HALL_OF_FAME
 * window:hall_of_fame", see info_player.lua) or by the command /halloffame.
 */
namespace CHallOfFame
{
	/// the list the server sent last; refreshes the window when it is open
	void setList(const CHallOfFameListMsg &msg);
	const CHallOfFameListMsg &get();
	/// forget everything (leaving the game)
	void clear();

	/// ask the server for a list: skill name (empty: any), race (0 any, 1..4), cult (0 any, 1..3), level (100, 150, 200, 250), kind (0 first, 1 fastest)
	void request(const std::string &skill, uint32 race, uint32 cult, uint32 level, uint32 kind);

	/// the achievement points list and the monthly list the server sent last (the Points and Monthly tabs); each refreshes the window when it is open
	void setPointsList(const CHallOfFamePointsListMsg &msg);
	const CHallOfFamePointsListMsg &getPointsList();
	void setMonthlyList(const CHallOfFameMonthlyListMsg &msg);
	const CHallOfFameMonthlyListMsg &getMonthlyList();

	/// ask the server for the points list: race, cult, kind (0 ranking, 1 first to reach, 2 fastest to reach), level (500, 1000, 2000, 3000; 0 for the ranking)
	void requestPoints(uint32 race, uint32 cult, uint32 kind, uint32 level);
	/// ask the server for the monthly list: race, cult, list (0 levels gained, 1 achievement points, 2 missions, 3 Kami fame, 4 Karavan fame, 5 all fame)
	void requestMonthly(uint32 race, uint32 cult, uint32 list);

	/// the Spires list the server sent last (the Spires tab); refreshes the window when it is open
	void setSpireList(const CHallOfFameSpireListMsg &msg);
	const CHallOfFameSpireListMsg &getSpireList();
	/// ask the server for the Spires list: list (0 contributors of all time, 1 this month, 2 faction points ever earned, 3 history),
	/// side (0 any, 1 Kami, 2 Karavan), spire (0 any, else the index in the table of spires + 1)
	void requestSpires(uint32 list, uint32 side, uint32 spire);

	/// localised name of a month given as yyyymm ("December 2026"), empty for a bad value
	std::string monthName(uint32 month);

	/// localised name of a skill (SKILLS enum name), the name itself when it is not a skill
	std::string skillName(const std::string &skill);
	/// localised name of a race (1 Fyros .. 4 Zorai), empty for another value
	std::string raceName(uint32 race);
	/// localised name of a cult (1 Kami, 2 Karavan, 3 Neutral), empty for another value
	std::string cultName(uint32 cult);
}

#endif // CL_HALL_OF_FAME_H
