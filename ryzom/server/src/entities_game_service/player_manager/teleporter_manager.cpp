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
#include "player_manager/teleporter_manager.h"
#include "player_manager/character.h"
#include "player_manager/player_manager.h"
#include "player_manager/player_room.h"
#include "creature_manager/creature.h"
#include "creature_manager/creature_manager.h"
#include "egs_sheets/egs_sheets.h"
#include "egs_variables.h"
#include "egs_globals.h"
#include "egs_mirror.h"
#include "game_share/msg_client_server.h"
#include "game_share/fame.h"
#include "game_share/visual_fx.h"
#include "game_item_manager/player_inventory.h"
#include "game_item_manager/game_item_manager.h"
#include "progression/progression_pvp.h"
#include "phrase_manager/phrase_manager.h"
#include "phrase_manager/phrase_utilities_functions.h"
#include "pvp_manager/pvp_manager_2.h"
#include "zone_manager.h"

using namespace std;
using namespace NLMISC;
using namespace NLNET;

//-----------------------------------------------------------------------------
CTeleporterManager & CTeleporterManager::getInstance()
{
	static CTeleporterManager instance;
	return instance;
}

//-----------------------------------------------------------------------------
void CTeleporterManager::registerAltar(const CSheetId & ticket, const CEntityId & altarId, uint32 alias, sint32 x, sint32 y,
	PVP_CLAN::TPVPClan clanRestriction, bool forNeutral, sint32 fameFaction, sint32 fameValue)
{
	CAltar altar;
	altar.Id = altarId;
	altar.Alias = alias;
	altar.X = x;
	altar.Y = y;
	altar.ClanRestriction = clanRestriction;
	altar.ForNeutral = forNeutral;
	altar.FameFaction = fameFaction;
	altar.FameValue = fameValue;
	_Altars[ticket] = altar;
}

//-----------------------------------------------------------------------------
void CTeleporterManager::unregisterAltar(const CSheetId & ticket, const CEntityId & altarId)
{
	if (ticket == CSheetId::Unknown)
		return;

	map<CSheetId, CAltar>::iterator it = _Altars.find(ticket);
	if (it != _Altars.end() && it->second.Id == altarId)
		_Altars.erase(it);
}

//-----------------------------------------------------------------------------
// the form of a teleport ticket that has a landing zone, NULL otherwise
static const CStaticItem * getTeleportForm(const CSheetId & ticket)
{
	const CStaticItem * form = CSheets::getForm(ticket);
	if (form == NULL || form->Family != ITEMFAMILY::TELEPORT)
		return NULL;
	if (CZoneManager::getInstance().getTpSpawnZoneIdByName(form->Destination) == InvalidSpawnZoneId)
		return NULL;
	return form;
}

//-----------------------------------------------------------------------------
bool CTeleporterManager::getDestinationPosition(const CSheetId & ticket, sint32 & x, sint32 & y, sint32 * z) const
{
	if (z != NULL)
		*z = 0;
	map<CSheetId, CAltar>::const_iterator it = _Altars.find(ticket);
	if (it != _Altars.end())
	{
		// where the altar stands now: its description can arrive before its position
		CCreature * altar = CreatureManager.getCreature(it->second.Id);
		if (altar != NULL && (altar->getState().X() != 0 || altar->getState().Y() != 0))
		{
			x = altar->getState().X();
			y = altar->getState().Y();
			if (z != NULL)
				*z = altar->getState().Z();
			return true;
		}
		if (it->second.X != 0 || it->second.Y != 0)
		{
			x = it->second.X;
			y = it->second.Y;
			return true;
		}
	}

	// no altar for this destination: use its landing zone
	const CStaticItem * form = getTeleportForm(ticket);
	if (form == NULL)
		return false;
	const CTpSpawnZone * zone = CZoneManager::getInstance().getTpSpawnZone(CZoneManager::getInstance().getTpSpawnZoneIdByName(form->Destination));
	if (zone == NULL)
		return false;
	zone->getCenter(x, y);
	if (z != NULL)
		*z = (sint32)zone->Point.z;
	return true;
}

//-----------------------------------------------------------------------------
// same rule as CCharacterShoppingList::checkAltarRestriction(), which gates buying a ticket at this altar
bool CTeleporterManager::checkRestriction(CCharacter & character, const CAltar & altar)
{
	PVP_CLAN::TPVPClan altarClanRestriction = altar.ClanRestriction;
	if (altarClanRestriction != PVP_CLAN::None)
	{
		pair<PVP_CLAN::TPVPClan, PVP_CLAN::TPVPClan> allegeance = character.getAllegiance();
		if (allegeance.first != altarClanRestriction && allegeance.second != altarClanRestriction)
		{
			if (altar.ForNeutral == false)
				return false;
			else if (allegeance.first != PVP_CLAN::Neutral)
				return false;
		}
	}

	uint32 altarFameRestriction = altar.FameFaction;
	if (altarFameRestriction != CStaticFames::INVALID_FACTION_INDEX)
	{
		if (CFameInterface::getInstance().getFameIndexed(character.getId(), altarFameRestriction) < altar.FameValue)
			return false;
	}
	return true;
}

//-----------------------------------------------------------------------------
bool CTeleporterManager::canUse(CCharacter & character, const CSheetId & ticket) const
{
	map<CSheetId, CAltar>::const_iterator it = _Altars.find(ticket);
	if (it == _Altars.end())
		return true;
	return checkRestriction(character, it->second);
}

//-----------------------------------------------------------------------------
void CTeleporterManager::sendKnown(CCharacter & character) const
{
	sendList(character, CSheetId::Unknown);
}

//-----------------------------------------------------------------------------
void CTeleporterManager::sendList(CCharacter & character, const CSheetId & currentTicket) const
{
	CTeleporterListMsg msg;
	msg.CurrentTicket = currentTicket.asInt();

	// the destinations whose ticket is in the bag
	set<CSheetId> owned;
	CInventoryPtr bag = character.getInventory(INVENTORIES::bag);
	if (bag != NULL)
	{
		for (uint slot = 0; slot < bag->getSlotCount(); ++slot)
		{
			CGameItemPtr item = bag->getItem(slot);
			if (item != NULL && item->getStaticForm() != NULL && item->getStaticForm()->Family == ITEMFAMILY::TELEPORT)
				owned.insert(item->getSheetId());
		}
	}

	for (set<CSheetId>::const_iterator it = owned.begin(); it != owned.end(); ++it)
	{
		const CStaticItem * form = getTeleportForm(*it);
		if (form == NULL || !canUse(character, *it))
			continue;

		CTeleporterListMsg::SDestination destination;
		destination.Ticket = it->asInt();
		destination.Price = form->ItemPrice;
		if (!getDestinationPosition(*it, destination.X, destination.Y))
			continue;
		msg.Destinations.push_back(destination);
	}

	CMessage msgout("IMPULSION_ID");
	CEntityId id = character.getId();
	msgout.serial(id);
	CBitMemStream bms;
	if (!GenericMsgManager.pushNameToStream("TELEPORTER:LIST", bms))
	{
		nlwarning("<CTeleporterManager::sendList> Msg name TELEPORTER:LIST not found");
		return;
	}
	bms.serial(msg);
	msgout.serialBufferWithSize((uint8 *)bms.buffer(), bms.length());
	sendMessageViaMirror(NLNET::TServiceId(id.getDynamicId()), msgout);
}

//-----------------------------------------------------------------------------
void CTeleporterManager::go(CCharacter & character, uint32 ticketSheetId)
{
	// the teleport map is gone: a teleport goes through the ticket, which is used from the bag
	nlwarning("<CTeleporterManager::go> %s asked a teleport to %s through TELEPORTER:GO, refused",
		character.getId().toString().c_str(), CSheetId(ticketSheetId).toString().c_str());
}

//-----------------------------------------------------------------------------
// number of tickets of a sheet in the bag (sum of the stack sizes); slot gets the first slot holding it
static uint32 countBagTickets(CCharacter & character, const CSheetId & ticket, uint32 * slot = NULL)
{
	uint32 nb = 0;
	CInventoryPtr bag = character.getInventory(INVENTORIES::bag);
	if (bag == NULL)
		return 0;
	for (uint i = 0; i < bag->getSlotCount(); ++i)
	{
		CGameItemPtr item = bag->getItem(i);
		if (item != NULL && item->getSheetId() == ticket)
		{
			if (nb == 0 && slot != NULL)
				*slot = i;
			nb += item->getStackSize();
		}
	}
	return nb;
}

//-----------------------------------------------------------------------------
bool CTeleporterManager::canPayUse(CCharacter & character, const CStaticItem & form) const
{
	const uint32 nb = countBagTickets(character, form.SheetId);
	if (nb == 0)
		return false;
	const uint32 price = usePrice(character, form);
	if (nb > 1 || character.getMoney() >= price)
		return true;

	SM_STATIC_PARAMS_1(params, STRING_MANAGER::money);
	params[0].Money = price;
	CCharacter::sendDynamicSystemMessage(character.getEntityRowId(), "TELEPORTER_NOT_ENOUGH_MONEY", params);
	return false;
}

//-----------------------------------------------------------------------------
uint32 CTeleporterManager::usePrice(CCharacter & character, const CStaticItem & form) const
{
	PVP_CLAN::TPVPClan clan;
	if (form.TpType == TELEPORT_TYPES::KAMI)
		clan = PVP_CLAN::Kami;
	else if (form.TpType == TELEPORT_TYPES::KARAVAN)
		clan = PVP_CLAN::Karavan;
	else
		return form.ItemPrice;
	const sint32 fame = CFameInterface::getInstance().getFameIndexed(character.getId(), PVP_CLAN::getFactionIndex(clan));
	if (fame == NO_FAME)
		return form.ItemPrice;
	// in displayed points, computed as for the client database (FAME:PLAYERx:VALUE) so that the menu shows the same price
	const sint32 points = (sint32)(sint8)(float(fame) / FameAbsoluteMax * 100);
	return TELEPORT_TYPES::getTicketUsePrice(form.ItemPrice, points);
}

//-----------------------------------------------------------------------------
void CTeleporterManager::payUse(CCharacter & character, const CStaticItem & form) const
{
	uint32 slot = 0;
	const uint32 nb = countBagTickets(character, form.SheetId, &slot);
	if (nb > 1)
		character.destroyItem(INVENTORIES::bag, slot, 1, true);
	else
	{
		const uint32 price = usePrice(character, form);
		character.spendMoney(price);
		// Classic+: tell the player what the use of the ticket cost
		SM_STATIC_PARAMS_1(params, STRING_MANAGER::money);
		params[0].Money = price;
		CCharacter::sendDynamicSystemMessage(character.getEntityRowId(), "TELEPORT_TICKET_PAID", params);
	}
}

//-----------------------------------------------------------------------------
// the mount to send: the first mektoub mount (not a packer, not the companion) that is alive and that the character does not
// ride. Return its pet index, or -1 with the message to tell the player in error.
static sint32 pickMount(CCharacter & character, const char *& error)
{
	const vector<CPetAnimal> & pets = character.getPlayerPets();
	sint32 index = -1;
	bool hasMount = false, isRidden = false;
	for (uint i = 0; i < pets.size(); ++i)
	{
		const CPetAnimal & pet = pets[i];
		if (pet.PetStatus == CPetAnimal::not_present || CCharacter::isCompanionIndex(i))
			continue;
		const CStaticCreatures * petForm = CSheets::getCreaturesForm(pet.PetSheetId);
		if (petForm == NULL || petForm->getRace() != EGSPD::CPeople::MektoubMount)
			continue;
		hasMount = true;

		const bool out = TheDataset.isAccessible(pet.SpawnedPets);
		if (pet.IsMounted || (out && character.getEntityMounted() == pet.SpawnedPets))
		{
			isRidden = true;
			continue;
		}
		if (index < 0)
		{
			// dead ones are skipped here and reported below if nothing else is found
			bool dead = pet.PetStatus == CPetAnimal::death;
			if (!dead && out)
			{
				CCreature * creature = CreatureManager.getCreature(TheDataset.getEntityId(pet.SpawnedPets));
				dead = creature != NULL && creature->isDead();
			}
			if (!dead)
				index = (sint32)i;
		}
	}
	if (index < 0)
		error = !hasMount ? "TELEPORTER_MOUNT_NONE" : (isRidden ? "TELEPORTER_MOUNT_RIDDEN" : "TELEPORTER_MOUNT_DEAD");
	return index;
}

//-----------------------------------------------------------------------------
void CTeleporterManager::summonMount(CCharacter & character, const CSheetId & ticket)
{
	const TDataSetRow rowId = character.getEntityRowId();

	// the merchant the character talks to must sell this very ticket (the trade list it was shown, as for a buy)
	// the price is the one of the ticket in this list (with the fame of the character), as the row under it shows
	const CStaticItem * form = getTeleportForm(ticket);
	uint32 price = 0;
	if (form == NULL || !character.currentMerchantSellsTicket(ticket, &price))
	{
		nlwarning("<CTeleporterManager::summonMount> %s asked a mount for %s, which its merchant does not sell, refused",
			character.getId().toString().c_str(), ticket.toString().c_str());
		CCharacter::sendDynamicSystemMessage(rowId, "TELEPORTER_MOUNT_CANT");
		return;
	}

	// the same allegiance and fame rule as a use of the ticket
	if (!canUse(character, ticket))
	{
		CCharacter::sendDynamicSystemMessage(rowId, "TELEPORTER_FAME_TOO_LOW");
		return;
	}

	sint32 x, y, z;
	if (!getDestinationPosition(ticket, x, y, &z))
	{
		CCharacter::sendDynamicSystemMessage(rowId, "TELEPORTER_MOUNT_CANT");
		return;
	}

	// the mount must exist now (it is picked again when the cast ends)
	const char * error = NULL;
	if (pickMount(character, error) < 0)
	{
		CCharacter::sendDynamicSystemMessage(rowId, error);
		return;
	}

	if (character.getMoney() < price)
	{
		SM_STATIC_PARAMS_1(params, STRING_MANAGER::money);
		params[0].Money = price;
		CCharacter::sendDynamicSystemMessage(rowId, "TELEPORTER_NOT_ENOUGH_MONEY", params);
		return;
	}

	if (character.isTeleporting())
	{
		CCharacter::sendDynamicSystemMessage(rowId, "ALREADY_TELEPORTING");
		return;
	}
	if (character.isDead())
	{
		CCharacter::sendDynamicSystemMessage(rowId, "TELEPORTER_MOUNT_CANT");
		return;
	}

	// no cast: the walk of the mount is the wait
	finishSummonMount(character, ticket, price);
}

//-----------------------------------------------------------------------------
void CTeleporterManager::finishSummonMount(CCharacter & character, const CSheetId & ticket, uint32 price)
{
	const TDataSetRow rowId = character.getEntityRowId();

	if (!canUse(character, ticket))
	{
		CCharacter::sendDynamicSystemMessage(rowId, "TELEPORTER_FAME_TOO_LOW");
		return;
	}

	const char * error = NULL;
	const sint32 index = pickMount(character, error);
	if (index < 0)
	{
		CCharacter::sendDynamicSystemMessage(rowId, error);
		return;
	}

	if (character.getMoney() < price)
	{
		SM_STATIC_PARAMS_1(params, STRING_MANAGER::money);
		params[0].Money = price;
		CCharacter::sendDynamicSystemMessage(rowId, "TELEPORTER_NOT_ENOUGH_MONEY", params);
		return;
	}

	character.spendMoney(price);

	// the mount comes to the character (who stood still at the altar for the cast)
	const sint32 x = character.getState().X;
	const sint32 y = character.getState().Y;
	const sint32 z = character.getState().Z;

	// the mount comes walking from 50 m away, with a Kami of the faction of the altar (the creature seen at its altars):
	// a Kami pact, the preacher of the lowest level; a Karavan pact, a female emissary of the lowest level. No Kami for another
	// kind of ticket (the mount still walks)
	CSheetId escort = CSheetId::Unknown;
	const CStaticItem * form = getTeleportForm(ticket);
	if (form != NULL && form->TpType == TELEPORT_TYPES::KAMI)
		escort = CSheetId("kami_preacher_b.creature");
	else if (form != NULL && form->TpType == TELEPORT_TYPES::KARAVAN)
		escort = CSheetId("karavan_emissary_f_b.creature");
	character.sendPetTo((uint)index, x, y, z, true, escort);

	SM_STATIC_PARAMS_1(params, STRING_MANAGER::money);
	params[0].Money = price;
	CCharacter::sendDynamicSystemMessage(rowId, "TELEPORTER_MOUNT_SENT", params);
}

//-----------------------------------------------------------------------------
void CTeleporterManager::useTicket(CCharacter & character, const CStaticItem & form)
{
	const TDataSetRow rowId = character.getEntityRowId();
	const CSheetId ticket = form.SheetId;

	// the allegiance or fame of the character can have changed since it bought the ticket
	if (!canUse(character, ticket))
	{
		CCharacter::sendDynamicSystemMessage(rowId, "TELEPORTER_FAME_TOO_LOW");
		return;
	}

	if (CPVPManager2::getInstance()->isTPValid(&character, &form) && IsRingShard == false)
	{
		// a ticket of a stack is used up, the last one stays and costs its price
		if (!canPayUse(character, form))
			return;

		// teleport does not work in the same way if the user is dead or alive
		if (character.isDead())
		{
			PROGRESSIONPVP::CCharacterProgressionPVP::getInstance()->playerRespawn(&character);
			// apply respawn effects because user is dead
			character.applyRespawnEffects();
			// simply teleport the user
			payUse(character, form);
			character.useTeleport(form);
		}
		else
		{
			// cannot use a second teleport when teleporting
			if (character.isTeleporting())
			{
				CCharacter::sendDynamicSystemMessage(rowId, "ALREADY_TELEPORTING");
				return;
			}

			character.startTeleportCast(ticket);
		}
	}
	else
	{
		if (character.isDead())
			CCharacter::sendDynamicSystemMessage(rowId, "PVP_RESPAWN_FORBIDEN");
		else if (character.getPvPRecentActionFlag())
			CCharacter::sendDynamicSystemMessage(rowId, "PVP_TP_FORBIDEN");
		else if (IsRingShard)
			CCharacter::sendDynamicSystemMessage(rowId, "TP_FORBIDEN_IN_RING_INSTANCE");
		else
			CCharacter::sendDynamicSystemMessage(rowId, "PVP_TP_ENEMY_REGION_FORBIDEN");
	}
}

//-----------------------------------------------------------------------------
void CCharacter::startTeleportCast(const CSheetId & ticket)
{
	SM_STATIC_PARAMS_1(params, STRING_MANAGER::integer);
	params[0].Int = DelayBeforeItemTP / 10;
	CCharacter::sendDynamicSystemMessage(_Id, "TELEPORT_USED", params);

	_TpPendingDest = ticket;

#ifdef RYZOM_FORGE
	// add fx
	const pair<PVP_CLAN::TPVPClan, PVP_CLAN::TPVPClan> allegeance = getAllegiance();
	CMirrorPropValue<TYPE_VISUAL_FX> visualFx(TheDataset, _EntityRowId, DSPropertyVISUAL_FX);
	CVisualFX fx;
	fx.unpack(visualFx.getValue());
	if (allegeance.first != PVP_CLAN::None
		&& allegeance.first != PVP_CLAN::Neutral
		&& CFameInterface::getInstance().getFameIndexed(_Id, PVP_CLAN::getFactionIndex(allegeance.first)) >= 600000)
	{
		if (allegeance.first == PVP_CLAN::Kami)
		{
			fx.Aura = MAGICFX::TeleportKami;
		}
		else if (allegeance.first == PVP_CLAN::Karavan)
		{
			fx.Aura = MAGICFX::TeleportKara;
		}
		else
		{
			fx.Aura = MAGICFX::NoAura;
		}
	}
	else
	{
		fx.Aura = MAGICFX::NoAura;
	}
	sint64 prop;
	fx.pack(prop);
	visualFx = (sint16)prop;
#endif

	// add tp phrase in manager
	static CSheetId tpBrick("bapa01.sbrick");
	vector<CSheetId> bricks;
	bricks.push_back(tpBrick);
	CPhraseManager::getInstance().executePhrase(_EntityRowId, _EntityRowId, bricks);
}

//-----------------------------------------------------------------------------
// the inventories a teleport ticket can be in: the bag, the temporary inventory, the pack animals and the apartments
static void getTicketInventories(CCharacter & character, vector<CInventoryPtr> & inventories, bool withTemporary)
{
	CInventoryPtr bag = character.getInventory(INVENTORIES::bag);
	if (bag != NULL)
		inventories.push_back(bag);

	if (withTemporary)
	{
		CInventoryPtr temp = character.getInventory(INVENTORIES::temporary);
		if (temp != NULL)
			inventories.push_back(temp);
	}

	for (uint i = INVENTORIES::pet_animal; i < INVENTORIES::max_pet_animal; ++i)
	{
		CInventoryPtr pet = character.getInventory(INVENTORIES::TInventory(i));
		if (pet != NULL)
			inventories.push_back(pet);
	}

	// every apartment has its own storage
	vector<CInventoryPtr> roomInventories;
	character.getRoomInterface().getAllInventories(roomInventories);
	for (uint i = 0; i < roomInventories.size(); ++i)
	{
		if (roomInventories[i] != NULL)
			inventories.push_back(roomInventories[i]);
	}
}

//-----------------------------------------------------------------------------
bool CCharacter::ownsTeleportTicket(const CSheetId & ticket) const
{
	vector<CInventoryPtr> inventories;
	getTicketInventories(const_cast<CCharacter &>(*this), inventories, true);

	for (uint i = 0; i < inventories.size(); ++i)
	{
		for (uint slot = 0; slot < inventories[i]->getSlotCount(); ++slot)
		{
			CGameItemPtr item = inventories[i]->getItem(slot);
			if (item != NULL && item->getSheetId() == ticket)
				return true;
		}
	}
	return false;
}

//-----------------------------------------------------------------------------
uint32 CCharacter::removeTeleportTickets(const CSheetId & ticket)
{
	vector<CInventoryPtr> inventories;
	getTicketInventories(*this, inventories, true);

	uint32 nbRemoved = 0;
	for (uint i = 0; i < inventories.size(); ++i)
	{
		for (uint slot = 0; slot < inventories[i]->getSlotCount(); ++slot)
		{
			CGameItemPtr item = inventories[i]->getItem(slot);
			if (item == NULL || item->getStaticForm() == NULL || item->getStaticForm()->Family != ITEMFAMILY::TELEPORT)
				continue;
			if (ticket != CSheetId::Unknown && item->getSheetId() != ticket)
				continue;
			nbRemoved += item->getStackSize();
			inventories[i]->deleteStackItem(slot);
		}
	}

	if (ticket == CSheetId::Unknown)
		_AcquiredTeleporters.clear();
	else
		_AcquiredTeleporters.erase(ticket);

	return nbRemoved;
}

//-----------------------------------------------------------------------------
void CCharacter::migrateTeleportTickets()
{
	CInventoryPtr bag = getInventory(INVENTORIES::bag);
	if (bag == NULL)
		return;

	// a ticket for each destination of the old acquired teleporters, unless the character has one
	set<CSheetId> toGive = _AcquiredTeleporters;
	for (set<CSheetId>::const_iterator it = toGive.begin(); it != toGive.end(); ++it)
	{
		if (getTeleportForm(*it) == NULL)
		{
			nlwarning("<TELEPORT>%s acquired teleporter %s is not a destination any more, dropped", _Id.toString().c_str(), it->toString().c_str());
			_AcquiredTeleporters.erase(*it);
			continue;
		}

		if (ownsTeleportTicket(*it))
		{
			nlinfo("<TELEPORT>%s already has the ticket %s of an acquired teleporter", _Id.toString().c_str(), it->toString().c_str());
			_AcquiredTeleporters.erase(*it);
			continue;
		}

		CGameItemPtr item = GameItemManager.createItem(*it, 1, true, true);
		if (item == NULL)
			continue;
		item->setStackSize(1);
		if (bag->insertItem(item) != CInventoryBase::ior_ok)
		{
			// no room in the bag: the destination stays to be given at the next login
			item.deleteItem();
			nlwarning("<TELEPORT>%s no room in the bag for the ticket %s of an acquired teleporter, kept for the next login", _Id.toString().c_str(), it->toString().c_str());
			continue;
		}

		nlinfo("<TELEPORT>%s ticket %s given for an acquired teleporter", _Id.toString().c_str(), it->toString().c_str());
		_AcquiredTeleporters.erase(*it);
		++_MigratedTicketsGiven;
	}
}

//-----------------------------------------------------------------------------
void CCharacter::sendTeleportMigrationReport()
{
	if (_MigratedTicketsGiven != 0)
	{
		SM_STATIC_PARAMS_1(params, STRING_MANAGER::integer);
		params[0].Int = (sint32)_MigratedTicketsGiven;
		sendDynamicSystemMessage(_EntityRowId, "TELEPORTER_TICKETS_GIVEN", params);
		_MigratedTicketsGiven = 0;
	}
}
