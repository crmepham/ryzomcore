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

#ifndef CL_DECOR_MANAGER_H
#define CL_DECOR_MANAGER_H

#include "game_share/msg_client_server.h"
#include "nel/misc/vector.h"
#include <vector>

/**
 * Classic+ decorations on the client: static item models the server places in the world (DECOR:LIST, DECOR:SET and
 * DECOR:REMOVE, see CDecorMsg and the EGS builder_decor.h). Each one is a scene instance of the shape of its item sheet, put at
 * its position with its yaw, pitch, roll (degrees) and scale. They are not entities: nothing selects, targets or collides with them.
 * The instances are made for the decorations near the player only (a region can have thousands) and deleted when it goes far.
 * The dev Builder picks them with a ray (pick) while its window is open.
 *
 * A decoration of Kind 1 is a point light, not a model: a NL3D::UPointLight (the dynamic light of the engine, the one of the
 * torch of the player) that lights the landscape (landscape dynamic lighting, 30 m at most), the instances (buildings, props)
 * and the characters. The engine mixes at most 3 lights per object (the best ones) and tests every visible dynamic light against
 * the landscape patches, so only the MaxActiveLights nearest to the camera (within LightDistance) have a UPointLight, the others
 * have none. The colour is the one of the light times its intensity, a flicker and (NightOnly) the night level of the light cycle.
 * Lights are invisible: while the Builder window is open (setBuilderMarkers) each one shows a small marker FX so it can be clicked.
 */
namespace CDecorClient
{
	/// DECOR:LIST: replaces everything when msg.Replace, adds otherwise
	void list(const CDecorMsg::SDecor *first, size_t count, bool replace);
	/// DECOR:SET: a new decoration or a changed one
	void set(const CDecorMsg::SDecor &decor);
	/// DECOR:REMOVE
	void remove(uint32 id);
	/// forget everything and delete the instances (leaving the game)
	void clear();
	/// every frame: make the instances of the decorations near the player, delete the far ones
	void update();

	/// the decoration of that id, false if unknown
	bool get(uint32 id, CDecorMsg::SDecor &decor);
	/// show the decoration of that id at another pose, on this client only (the drag of the Builder); the server data is not changed
	void preview(const CDecorMsg::SDecor &decor);
	/// the decoration under a ray (start, direction normalized) within maxDist meters, 0 if none. Only the decorations that have an instance
	uint32 pick(const NLMISC::CVector &start, const NLMISC::CVector &dir, float maxDist);
	/// every decoration under a ray within maxDist meters (same test as pick), unsorted
	void pickAll(const NLMISC::CVector &start, const NLMISC::CVector &dir, float maxDist, std::vector<uint32> &ids);
	/// the box of the instance of a decoration (center and half size in meters, world), false if it has none
	bool bounds(uint32 id, NLMISC::CVector &center, NLMISC::CVector &halfSize);
	/// the localized name of the item of a sheet ("" if unknown)
	std::string itemName(const std::string &sheet);
	/// the number of decorations known and with an instance
	void counts(size_t &known, size_t &shown);
	/// the Builder window is open: lights get a marker and can be picked
	void setBuilderMarkers(bool on);
	/// the number of lights known and with a dynamic light
	void lightCounts(size_t &known, size_t &active);
}

#endif // CL_DECOR_MANAGER_H
