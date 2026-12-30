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

#ifndef CL_SPIRES_WORLD_H
#define CL_SPIRES_WORLD_H

class CSpireWorldMsg;

/**
 * Classic+ faction spires in the world: a plinth where no spire stands, with a white swirl above when one can be built, the Kami or Karavan spire
 * with the effect of its bonus where one stands. The server only says what stands where (SPIRES:WORLD); the positions are those
 * of the table (game_share/spire_defs.h) and the ground gives the height. Scene instances, not entities: nothing selects them.
 * They exist near the player only, and stop the player as a pillar would.
 */
namespace CSpiresWorld
{
	/// SPIRES:WORLD
	void set(const CSpireWorldMsg &msg);
	/// what stands at a spire (index in spireDefs()), a TSpireWorld
	uint8 what(uint index);
	/// the spire under the mouse (x and y from 0 to 1 on the screen), its index in the table, -1 if none
	int underPos(float x, float y);
	/// the player walks up to a spire, then its window opens
	void walkTo(int index);
	/// opens the Spires window and the window of a spire (spires.lua)
	void open(int index);
	/// every frame: makes the models near the player, deletes the far ones
	void update();
	/// deletes the models and what stops the player, they are made again (the continent changes, its collisions go)
	void removeInstances();
	/// forgets everything (leaving the game)
	void clear();
}

#endif // CL_SPIRES_WORLD_H
