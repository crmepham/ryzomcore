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
, _Inside(NULL)
, _Owner(NULL)
, _DbReady(false)
, _LastViewCycle(0)
{
}

//----------------------------------------------------------------------------
CPlayerRoomInterface::~CPlayerRoomInterface()
{
	_Active = NULL;
	_Inside = NULL;
	_Owner = NULL;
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

// Classic+: price step of the apartments after the first one: the 2nd costs 1 step, the 3rd 2 steps, and so on
NLMISC::CVariable<uint32> ApartmentExtraPriceStep("egs", "ApartmentExtraPriceStep", "Price in dappers of the 2nd apartment of a character; the 3rd costs twice this, the 4th three times... (the 1st costs the price of the sheet)", 10000000, 0, true);

//----------------------------------------------------------------------------
uint64 CPlayerRoomInterface::getPurchasePrice(const CBuildingPhysicalPlayer * building, uint64 basePrice) const
{
	const CONTINENT::TContinent continent = getBuildingContinent(building);

	// replacing the apartment of this continent: not a new apartment
	if (_Rooms.find(continent) != _Rooms.end())
		return basePrice;

	// apartments owned after the purchase
	const uint64 count = (uint64)_Rooms.size() + 1;
	if (count < 2)
		return basePrice;
	return (count - 1) * (uint64)ApartmentExtraPriceStep.get();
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
	return findRoom(building) != NULL;
}

//----------------------------------------------------------------------------
CPlayerRoomInterface::CPlayerRoomData * CPlayerRoomInterface::findRoom(const CBuildingPhysicalPlayer * building) const
{
	if (building == NULL)
		return NULL;

	// the apartment of a continent opens from every apartment entrance of the continent
	const CONTINENT::TContinent continent = getBuildingContinent(building);
	if (continent != CONTINENT::UNKNOWN)
	{
		map<CONTINENT::TContinent, CPlayerRoomData *>::const_iterator it = _Rooms.find(continent);
		if (it != _Rooms.end())
			return it->second;
	}

	// an apartment kept apart (see addRoom) or of an unknown continent: its own entrance only
	for (map<CONTINENT::TContinent, CPlayerRoomData *>::const_iterator it = _Rooms.begin(); it != _Rooms.end(); ++it)
	{
		if (it->second->Building == building)
			return it->second;
	}
	return NULL;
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
	_Owner = owner;

	// the client sees the storage of one apartment, the first one until the player enters or views another one
	if (_Active == NULL)
		activate(data);
	updateDb();
	if (owner->getEnterFlag())
		owner->sendBuildingMarks(); // Classic+: the map shows the entrance of the apartments
	return true;
}

//----------------------------------------------------------------------------
void CPlayerRoomInterface::activate(CPlayerRoomData * data)
{
	if (data == _Active)
		return;

	// the client ROOM inventory holds the items of the apartment viewed until now, up to its last used slot; with no
	// apartment viewed (login, or the viewed one was just replaced) what the client holds is unknown: rewrite all
	const bool switching = (_Active != NULL && _Active->Inventory != NULL);
	const uint32 previousEnd = switching ? _Active->Inventory->getUsedSlotEnd() : ~0u;

	_Active = data;
	if (_View == NULL || data == NULL)
		return;

	// only the view of this inventory writes the client ROOM inventory, binding it unbinds the previous one
	_View->bindToInventory(data->Inventory);

	// rewrite the slots used by either apartment (empty slots included, to clear the previous items); past both, the
	// client slots are empty already. Rewriting all the 1000 slots made a switch take a second or two to reach the client.
	data->Inventory->forceViewUpdateOfSlots(std::max(previousEnd, data->Inventory->getUsedSlotEnd()));
}

//----------------------------------------------------------------------------
void CPlayerRoomInterface::enterBuilding(const CBuildingPhysicalPlayer * building)
{
	CPlayerRoomData * data = findRoom(building);
	if (data == NULL)
		return;
	_Inside = data;
	activate(data);
	updateDb();
}

//----------------------------------------------------------------------------
void CPlayerRoomInterface::leaveBuilding(const CBuildingPhysicalPlayer * building)
{
	if (_Inside == NULL || _Inside != findRoom(building))
		return;

	// the items stay in the ROOM inventory of the client, which can no longer use them
	_Inside = NULL;
	updateDb();
}

//----------------------------------------------------------------------------
bool CPlayerRoomInterface::viewApartment(uint key)
{
	map<CONTINENT::TContinent, CPlayerRoomData *>::const_iterator it = _Rooms.find((CONTINENT::TContinent)key);
	if (it == _Rooms.end())
		return false;

	// nothing to do (and nothing to resend) if the client already views it
	if (it->second == _Active)
		return true;

	// switching rewrites the used slots of the client ROOM inventory, do not let a client ask for it every tick
	const NLMISC::TGameCycle cycle = CTickEventHandler::getGameCycle();
	if (_LastViewCycle != 0 && cycle - _LastViewCycle < 3)
		return false;
	_LastViewCycle = cycle;

	activate(it->second);
	updateDb();
	return true;
}

//----------------------------------------------------------------------------
void CPlayerRoomInterface::getApartmentKeys(std::vector<uint8> & keys) const
{
	for (map<CONTINENT::TContinent, CPlayerRoomData *>::const_iterator it = _Rooms.begin(); it != _Rooms.end(); ++it)
		keys.push_back((uint8)it->first);
}

//----------------------------------------------------------------------------
uint8 CPlayerRoomInterface::getViewedKey() const
{
	if (_Active != NULL)
	{
		for (map<CONTINENT::TContinent, CPlayerRoomData *>::const_iterator it = _Rooms.begin(); it != _Rooms.end(); ++it)
		{
			if (it->second == _Active)
				return (uint8)it->first;
		}
	}
	return (uint8)NoApartment;
}

//----------------------------------------------------------------------------
void CPlayerRoomInterface::startDb(CCharacter * owner)
{
	_Owner = owner;
	_DbReady = true;
	updateDb();
}

//----------------------------------------------------------------------------
void CPlayerRoomInterface::updateDb()
{
	if (!_DbReady || _Owner == NULL)
		return;

	std::vector<uint8> keys;
	getApartmentKeys(keys);
	_Owner->setRoomViewDb(keys, getViewedKey(), isViewedApartmentUsable());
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
		// Classic+: only the entrances of the town of the apartment open it: those of the old town close, unless it is
		// the same town (another entrance of a capital)
		if (!CBuildingManager::getInstance()->sameApartmentTown(data->Building, building))
			CBuildingManager::getInstance()->unregisterApartmentDoors(owner, data->Building);
		data->Building = building;
		if (owner->getEnterFlag())
			owner->sendBuildingMarks(); // Classic+: the map shows the entrance of the apartments
	}
	CBuildingManager::getInstance()->registerApartmentDoors(owner, building);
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

		// the owner stays registered at the entrances of the continent (all of them open the new apartment)
		old->clear();
		if (_Inside == old)
			_Inside = NULL;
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

	// update the destinations by registering the owner at every entrance of the continent
	CBuildingManager::getInstance()->registerApartmentDoors(owner, building);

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

	// the user must be inside one of his apartments...
	const CBuildingPhysicalPlayer * building = dynamic_cast<const CBuildingPhysicalPlayer *>(room->getBuilding());
	CPlayerRoomData * inside = findRoom(building);
	if (inside == NULL)
		return false;

	// ...and it must be the one whose storage the client views: the client indexes the items by the slots of the viewed
	// storage, so the apartment is never switched here (a user inside A while viewing B cannot touch either)
	if (_Active == NULL || _Active != inside)
	{
		nldebug("<BUILDING> character %s is inside an apartment that is not the one he views, room inventory refused", user->getId().toString().c_str());
		return false;
	}

	return true;
}
