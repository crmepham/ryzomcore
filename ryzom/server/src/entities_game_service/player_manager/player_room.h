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


#ifndef RY_PLAYER_ROOM_H
#define RY_PLAYER_ROOM_H

#include "game_item_manager/game_item_manager.h"
#include "game_share/continent.h"
#include <map>
#include <vector>


class CBuildingPhysicalPlayer;
/**
 * A player room interface.
 * A character can own one apartment per continent (biome). Each apartment has its own storage, but the
 * client only knows one ROOM inventory: it is bound to the storage of the apartment the player is in
 * (the "active" apartment).
 * \author Nicolas Brigand
 * \author Nevrax France
 * \date 2004
 */
class CPlayerRoomInterface
{
	NL_INSTANCE_COUNTER_DECL(CPlayerRoomInterface);
public:

	/// ctor
	CPlayerRoomInterface();

	/// dtor
	~CPlayerRoomInterface();

	/// persistence of the old single apartment format (read only now, apartments are saved by storeRoom())
	void store(CPersistentDataRecord & pdr) const;
	void apply(CPersistentDataRecord & pdr, CCharacter * owner);

	/// persistence of the apartments, one persistent struct per apartment
	uint getRoomCount() const { return (uint)_Rooms.size(); }
	void storeRoom(uint index, CPersistentDataRecord & pdr) const;
	void applyRoom(CPersistentDataRecord & pdr, CCharacter * owner);

	/// clear all the player rooms
	void clear();

	/// return the continent (biome) where a player building is, used as key of the apartments
	static CONTINENT::TContinent getBuildingContinent(const CBuildingPhysicalPlayer * building);

	/// return the building of the apartment of the given continent (NULL if none)
	const CBuildingPhysicalPlayer * getBuilding(CONTINENT::TContinent continent) const;

	/// return all the buildings where the player has an apartment
	void getBuildings(std::vector<CBuildingPhysicalPlayer *> & buildings) const;

	/// return true if the player has an apartment in this very building
	bool hasBuilding(const CBuildingPhysicalPlayer * building) const;

	/// set the building of the apartment of the continent of this building (keeps the storage of an existing apartment)
	void setBuilding(CCharacter * owner, CBuildingPhysicalPlayer * building);

	/// init the room. Should be called when a user buys it.
	/// Replaces the apartment of the same continent (if any), keeps the apartments of the other continents
	void init(CCharacter * owner, CBuildingPhysicalPlayer * building);

	/// bind the client ROOM inventory to the storage of the apartment in this building (if the owner has one there)
	void activateBuilding(const CBuildingPhysicalPlayer * building);

	/// return true if char is allowed in the building
	bool isAllowedInBuilding(const CCharacter * owner, const CCharacter * user);

	/// return true if user can use inventory (also selects the storage of the apartment the user is in)
	bool canUseInventory(const CCharacter * owner, const CCharacter * user);

	/// return the active room inventory (the one of the apartment the player is in, or was last in)
	CInventoryPtr getInventory() const
	{
		if (_Active == NULL)
			return NULL;
		return _Active->Inventory;
	}

	/// return the inventory of every apartment
	void getAllInventories(std::vector<CInventoryPtr> & inventories) const;

	/// return true if the player has a room
	bool isValid() const { return !_Rooms.empty(); }


private:
	/// internal data accessed through the interface
	class CPlayerRoomData
	{
	public:
		DECLARE_PERSISTENCE_METHODS

		/// ctor
		CPlayerRoomData(CCharacter * owner, CBuildingPhysicalPlayer * building);

		/// initialize the inventory
		void initInventory(CCharacter * owner);

		/// clear
		void clear();

	public:
		/// the room inventory
		CInventoryPtr Inventory;

		/// the building where the room is
		CBuildingPhysicalPlayer * Building;
	};

	/// add an apartment (takes ownership of data); one whose continent already has an apartment is kept under a spare key
	bool addRoom(CCharacter * owner, CPlayerRoomData * data);

	/// bind the client view to the inventory of the given apartment and resend it to the client
	void activate(CPlayerRoomData * data);

	/// the apartments by continent
	std::map<CONTINENT::TContinent, CPlayerRoomData *> _Rooms;

	/// the apartment whose inventory is seen by the client (NULL if no apartment)
	CPlayerRoomData * _Active;

	/// the unique client view of the ROOM inventory
	CInventoryViewPtr _View;
};



#endif // RY_PLAYER_ROOM_H

/* End of player_room.h */
