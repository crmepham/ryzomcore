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
 * client only knows one ROOM inventory: it is bound to the storage of one apartment (the "active" one, the
 * one the client views). Entering an apartment makes it the active one, and the client can ask to view another
 * one at any time (viewApartment()). The items of the active apartment can be moved or used only while the
 * player is inside that very apartment (canUseInventory()).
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

	/// Classic+ tiered prices: the price in dappers of buying an apartment in this building. The first apartment costs
	/// basePrice (the price of the sheet), the n-th one (n = apartments owned after the purchase, n >= 2) costs
	/// (n-1) * ApartmentExtraPriceStep. Replacing the apartment of the continent of the building is not a new apartment:
	/// it costs basePrice. Call it BEFORE init(), which changes the apartments.
	uint64 getPurchasePrice(const CBuildingPhysicalPlayer * building, uint64 basePrice) const;

	/// return the building of the apartment of the given continent (NULL if none)
	const CBuildingPhysicalPlayer * getBuilding(CONTINENT::TContinent continent) const;

	/// return all the buildings where the player has an apartment
	void getBuildings(std::vector<CBuildingPhysicalPlayer *> & buildings) const;

	/// return true if the player has an apartment that opens from this entrance (same continent)
	bool hasBuilding(const CBuildingPhysicalPlayer * building) const;

	/// set the building of the apartment of the continent of this building (keeps the storage of an existing apartment)
	void setBuilding(CCharacter * owner, CBuildingPhysicalPlayer * building);

	/// init the room. Should be called when a user buys it.
	/// Replaces the apartment of the same continent (if any), keeps the apartments of the other continents
	void init(CCharacter * owner, CBuildingPhysicalPlayer * building);

	/// the owner enters his apartment in this building: bind the client ROOM inventory to its storage (if the owner has
	/// one there), and the items of the ROOM inventory can be used from now on
	void enterBuilding(const CBuildingPhysicalPlayer * building);

	/// the owner leaves his apartment in this building: its items stay visible in the ROOM inventory, but can no longer be used
	void leaveBuilding(const CBuildingPhysicalPlayer * building);

	/// the client wants to see the storage of the apartment of this key (the continent, see getApartmentKeys()), wherever
	/// the player is. Return false if the player has no such apartment, or if the request is too frequent.
	bool viewApartment(uint key);

	/// the keys of the apartments of the player, as the client knows them
	void getApartmentKeys(std::vector<uint8> & keys) const;

	/// the key of the apartment the client views (NoApartment if none)
	uint8 getViewedKey() const;

	/// return true if the player is inside the apartment the client views (the items of the ROOM inventory are usable)
	bool isViewedApartmentUsable() const { return _Active != NULL && _Active == _Inside; }

	/// the database of the owner exists: the apartment databases can be written from now on, write them (also tells the
	/// client that there is no apartment, if so)
	void startDb(CCharacter * owner);

	/// the key sent to the client when no apartment is viewed
	enum { NoApartment = 255 };

	/// return true if char is allowed in the building
	bool isAllowedInBuilding(const CCharacter * owner, const CCharacter * user);

	/// return true if user can use the ROOM inventory: he is inside his own apartment, and the client views this
	/// very apartment (the storage is never changed here: a player inside an apartment he does not view cannot touch it)
	bool canUseInventory(const CCharacter * owner, const CCharacter * user);

	/// return the active room inventory (the one the client views)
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

	/// the apartment that opens from this entrance: the one of its continent (NULL if none)
	CPlayerRoomData * findRoom(const CBuildingPhysicalPlayer * building) const;

	/// bind the client view to the inventory of the given apartment and resend it to the client
	void activate(CPlayerRoomData * data);

	/// write the apartment list, the viewed apartment and its usability in the database of the client
	void updateDb();

	/// the apartments by continent
	std::map<CONTINENT::TContinent, CPlayerRoomData *> _Rooms;

	/// the apartment whose inventory is seen by the client (NULL if no apartment)
	CPlayerRoomData * _Active;

	/// the apartment the owner is inside (NULL if he is in none)
	CPlayerRoomData * _Inside;

	/// the owner of the apartments, whose database is written (set when an apartment is added)
	CCharacter * _Owner;

	/// true once the database of the owner exists
	bool _DbReady;

	/// the game cycle of the last change of the viewed apartment asked by the client
	uint32 _LastViewCycle;

	/// the unique client view of the ROOM inventory
	CInventoryViewPtr _View;
};



#endif // RY_PLAYER_ROOM_H

/* End of player_room.h */
