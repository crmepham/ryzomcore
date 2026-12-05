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

#include "stdpch.h"
#include "player_manager/player_room.h"
#include "building_manager/building_manager.h"
#include "player_manager/character.h"
#include "player_manager/player.h"
#include "player_manager/player_manager.h"
#include "building_manager/building_physical.h"
#include "building_manager/room_instance.h"
#include "game_item_manager/player_inv_room.h"
#include "zone_manager.h"

using namespace std;
using namespace NLMISC;
using namespace NLNET;

NL_INSTANCE_COUNTER_IMPL(CPlayerRoomInterface);

//----------------------------------------------------------------------------
CPlayerRoomInterface::CPlayerRoomInterface()
: _Active(NULL)
{
}

//----------------------------------------------------------------------------
CPlayerRoomInterface::~CPlayerRoomInterface()
{
	_Active = NULL;
	while (!_Rooms.empty())
	{
		CPlayerRoomData * data = _Rooms.begin()->second;
		_Rooms.erase(_Rooms.begin());
		data->clear();
		delete data;
	}
}

//----------------------------------------------------------------------------
CONTINENT::TContinent CPlayerRoomInterface::getBuildingContinent(const CBuildingPhysicalPlayer * building)
{
	if (building == NULL)
		return CONTINENT::UNKNOWN;

	// the continent of an apartment is the continent of the outdoor spawn zone its exit leads to
	const CTpSpawnZone * zone = CZoneManager::getInstance().getTpSpawnZone(building->getDefaultExitSpawn());
	if (zone == NULL)
		return CONTINENT::UNKNOWN;

	// only respawn points know their continent, so otherwise look where the zone is
	if (zone->getContinent() != CONTINENT::UNKNOWN)
		return zone->getContinent();

	sint32 x, y;
	zone->getCenter(x, y);
	const CContinent * continent = CZoneManager::getInstance().getContinent(x, y);
	if (continent == NULL)
		return CONTINENT::UNKNOWN;
	return CONTINENT::TContinent(continent->getId());
}

//----------------------------------------------------------------------------
const CBuildingPhysicalPlayer * CPlayerRoomInterface::getBuilding(CONTINENT::TContinent continent) const
{
	map<CONTINENT::TContinent, CPlayerRoomData *>::const_iterator it = _Rooms.find(continent);
	if (it == _Rooms.end())
		return NULL;
	return it->second->Building;
}

//----------------------------------------------------------------------------
void CPlayerRoomInterface::getBuildings(std::vector<CBuildingPhysicalPlayer *> & buildings) const
{
	for (map<CONTINENT::TContinent, CPlayerRoomData *>::const_iterator it = _Rooms.begin(); it != _Rooms.end(); ++it)
		buildings.push_back(it->second->Building);
}

//----------------------------------------------------------------------------
bool CPlayerRoomInterface::hasBuilding(const CBuildingPhysicalPlayer * building) const
{
	for (map<CONTINENT::TContinent, CPlayerRoomData *>::const_iterator it = _Rooms.begin(); it != _Rooms.end(); ++it)
	{
		if (it->second->Building == building)
			return true;
	}
	return false;
}

//----------------------------------------------------------------------------
void CPlayerRoomInterface::getAllInventories(std::vector<CInventoryPtr> & inventories) const
{
	for (map<CONTINENT::TContinent, CPlayerRoomData *>::const_iterator it = _Rooms.begin(); it != _Rooms.end(); ++it)
		inventories.push_back(it->second->Inventory);
}

//----------------------------------------------------------------------------
void CPlayerRoomInterface::store(CPersistentDataRecord & pdr) const
{
	// the apartments are saved one by one by storeRoom(), this old single apartment format is only read
}

//----------------------------------------------------------------------------
void CPlayerRoomInterface::apply(CPersistentDataRecord & pdr, CCharacter * owner)
{
	// old saves have the (only) apartment here
	applyRoom(pdr, owner);
}

//----------------------------------------------------------------------------
void CPlayerRoomInterface::storeRoom(uint index, CPersistentDataRecord & pdr) const
{
	if (index >= _Rooms.size())
		return;
	map<CONTINENT::TContinent, CPlayerRoomData *>::const_iterator it = _Rooms.begin();
	std::advance(it, index);
	it->second->store(pdr);
}

//----------------------------------------------------------------------------
void CPlayerRoomInterface::applyRoom(CPersistentDataRecord & pdr, CCharacter * owner)
{
	CPlayerRoomData * data = new CPlayerRoomData(owner, NULL);
	data->apply(pdr);

	// if the apartment has no building, drop it
	if (data->Building == NULL)
	{
		delete data;
		return;
	}

	addRoom(owner, data);
}

//----------------------------------------------------------------------------
bool CPlayerRoomInterface::addRoom(CCharacter * owner, CPlayerRoomData * data)
{
	nlassert(data != NULL && data->Building != NULL);

	CONTINENT::TContinent continent = getBuildingContinent(data->Building);
	if (_Rooms.find(continent) != _Rooms.end())
	{
		// never lose the items of an apartment: keep it under a key of no continent, it is still saved and usable
		nlwarning("<BUILDING> character %s already has an apartment in continent %s, the apartment in building '%s' is kept apart",
			owner->getId().toString().c_str(), CONTINENT::toString(continent).c_str(), data->Building->getName().c_str());
		sint32 key = (sint32)CONTINENT::NB_CONTINENTS;
		while (_Rooms.find((CONTINENT::TContinent)key) != _Rooms.end())
			++key;
		continent = (CONTINENT::TContinent)key;
	}

	if (_View == NULL)
	{
		CPlayerRoomInvView * view = new CPlayerRoomInvView;
		view->setCharacter(owner);
		_View = view;
	}

	_Rooms[continent] = data;

	// the client sees the storage of one apartment, the first one until the player enters another one
	if (_Active == NULL)
		activate(data);
	return true;
}

//----------------------------------------------------------------------------
void CPlayerRoomInterface::activate(CPlayerRoomData * data)
{
	if (data == _Active)
		return;

	_Active = data;
	if (_View == NULL || data == NULL)
		return;

	// only the view of this inventory writes the client ROOM inventory, binding it unbinds the previous one
	_View->bindToInventory(data->Inventory);

	// the client slots may hold the items of another apartment, rewrite all of them (empty slots included)
	data->Inventory->forceViewUpdateOfInventory(false);
}

//----------------------------------------------------------------------------
void CPlayerRoomInterface::activateBuilding(const CBuildingPhysicalPlayer * building)
{
	for (map<CONTINENT::TContinent, CPlayerRoomData *>::const_iterator it = _Rooms.begin(); it != _Rooms.end(); ++it)
	{
		if (it->second->Building == building)
		{
			activate(it->second);
			return;
		}
	}
}

//----------------------------------------------------------------------------
void CPlayerRoomInterface::clear()
{
	for (map<CONTINENT::TContinent, CPlayerRoomData *>::const_iterator it = _Rooms.begin(); it != _Rooms.end(); ++it)
		it->second->clear();
}

//----------------------------------------------------------------------------
void CPlayerRoomInterface::setBuilding(CCharacter * owner, CBuildingPhysicalPlayer * building)
{
	nlassert(owner != NULL);
	if (building == NULL)
		return;

	map<CONTINENT::TContinent, CPlayerRoomData *>::iterator it = _Rooms.find(getBuildingContinent(building));
	if (it == _Rooms.end())
	{
		init(owner, building);
		return;
	}

	// keep the storage, move the apartment
	CPlayerRoomData * data = it->second;
	if (data->Building != building)
	{
		data->Building->onPlayerDeletion(owner->getId());
		data->Building = building;
	}
	building->addPlayer(owner->getId());
}

//----------------------------------------------------------------------------
void CPlayerRoomInterface::init(CCharacter * owner, CBuildingPhysicalPlayer * building)
{
	nlassert(owner != NULL);
	if (building == NULL)
	{
		nlwarning("<BUILDING> character %s cannot get an apartment in a NULL building", owner->getId().toString().c_str());
		return;
	}

	// only the apartment of this continent is replaced
	map<CONTINENT::TContinent, CPlayerRoomData *>::iterator it = _Rooms.find(getBuildingContinent(building));
	if (it != _Rooms.end())
	{
		CPlayerRoomData * old = it->second;

		// unregister the player from the old building only
		if (old->Building != NULL)
			old->Building->onPlayerDeletion(owner->getId());

		old->clear();
		if (_Active == old)
		{
			if (_View != NULL)
				_View->unbindFromInventory();
			_Active = NULL;
		}
		_Rooms.erase(it);
		delete old;
	}

	CPlayerRoomData * data = new CPlayerRoomData(owner, building);

	// update the destination by registering this room
	building->addPlayer(owner->getId());

	addRoom(owner, data);
}

//----------------------------------------------------------------------------
bool CPlayerRoomInterface::isAllowedInBuilding(const CCharacter * owner, const CCharacter * user)
{
	// for the moment only owner is allowed in the room
	return (owner == user);
}

//----------------------------------------------------------------------------
CPlayerRoomInterface::CPlayerRoomData::CPlayerRoomData(CCharacter * owner, CBuildingPhysicalPlayer * building)
: Building(building)
{
	nlassert(owner != NULL);
	initInventory(owner);
}

//----------------------------------------------------------------------------
void CPlayerRoomInterface::CPlayerRoomData::initInventory(CCharacter * owner)
{
	nlassert(owner != NULL);
	nlassert(Inventory == NULL);

	// create the inventory (its view is bound by the interface when the player enters the apartment)
	Inventory = new CPlayerRoomInventory(owner);
	Inventory->setInventoryId(INVENTORIES::player_room);
	Inventory->setSlotCount(Inventory->getMaxSlot());
}

//----------------------------------------------------------------------------
void CPlayerRoomInterface::CPlayerRoomData::clear()
{
	if (Inventory != NULL)
		Inventory->clearInventory();
}

//----------------------------------------------------------------------------
bool CPlayerRoomInterface::canUseInventory(const CCharacter * owner, const CCharacter * user)
{
	/// only the owner can use its room, and only if he is inside
	if (owner != user)
		return false;

	CPlayer * p = PlayerManager.getPlayer(PlayerManager.getPlayerId( user->getId() ));
	BOMB_IF(p == NULL, "Failed to find player record for character: " << user->getId().toString().c_str(), return true);
	if ( p->isTrialPlayer() )
	{
		user->sendDynamicSystemMessage( user->getId(), "EGS_CANT_USE_ROOM_INV_IS_TRIAL_PLAYER" );
		return false;
	}

	CMirrorPropValueRO<TYPE_CELL> mirrorCell( TheDataset, user->getEntityRowId(), DSPropertyCELL );
	const sint32 cell = mirrorCell;
	if ( !CBuildingManager::getInstance()->isRoomCell(cell) )
		return false;

	const CRoomInstancePlayer * room = dynamic_cast<CRoomInstancePlayer*>( CBuildingManager::getInstance()->getRoomInstanceFromCell( cell ) );
	if (room == NULL)
		return false;

	if (room->getPlayer() != user->getId())
		return false;

	// the storage used is the one of the apartment the user is in
	const CBuildingPhysicalPlayer * building = dynamic_cast<const CBuildingPhysicalPlayer *>(room->getBuilding());
	if (building == NULL || !hasBuilding(building))
		return false;
	activateBuilding(building);

	return true;
}
