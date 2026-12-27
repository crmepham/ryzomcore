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


#ifndef CL_SPIRES_WINDOW_H
#define CL_SPIRES_WINDOW_H

#include "game_share/msg_client_server.h"
#include "game_share/spire_client_state.h"

#include <string>

/**
 * Classic+ Spires window: the state of the 39 faction spires (see CSpireListMsg and game_share/spire_defs.h).
 * The window (spires.xml / spires.lua) tells the server that it is open with spiresRequest() (when it opens and every 30 seconds
 * while it is open) and that it is closed with spiresClose(). The server sends the whole list only when the version held is not the
 * current one; then it pushes SPIRES:UPDATE (the spires that changed) and SPIRES:SELF (side, batches left), which are merged here
 * (game_share/spire_client_state.h). game:spiresRefresh() is called once per message that arrives, only while the window is open.
 * A gap in the versions makes one request for the list, never a loop. The map is the group "spire_map" (group_spire_map.cpp), which
 * draws straight from the list kept here. The window is opened by a Spire Noticeboard or a spire in the world.
 */
namespace CSpires
{
	/// SPIRES:LIST: the whole list; refreshes the window when it is open
	void setList(const CSpireListMsg &msg);
	/// SPIRES:UPDATE: merged into the list; asks for the list when it does not fit the version held
	void update(const CSpireUpdateMsg &msg);
	/// SPIRES:SELF: side and batches left
	void setSelf(const CSpireSelfMsg &msg);

	/// the list as it is now (updates merged), NULL until one has arrived
	const CSpireListMsg *get();
	/// the version of the list held, 0 when none
	uint32 version();
	/// local time (milliseconds) of the last change of the state
	NLMISC::TTime arrivedAt();
	/// seconds until the materials change, counted down from the message that gave it
	uint32 secondsLeft();
	/// seconds until the takeover at a spire (index in spireDefs()) ends: at least 1 while the list says one runs, 0 when none runs
	uint32 takeoverLeft(uint index);
	/// seconds in which no takeover can start at a spire, 0 when one can
	uint32 calmLeft(uint index);
	/// forget everything (leaving the game, another character)
	void clear();

	/// tell the server that the window is open, and which version of the list is held
	void request();
	/// tell the server that the window is closed
	void close();

	/// localised name of the region of a spire (index in spireDefs()), its name when the region has none
	std::string title(uint index);

	/// point the compass at a spire (index in spireDefs()), with its region name as the name of the target
	void setCompass(uint index);
}

#endif // CL_SPIRES_WINDOW_H
