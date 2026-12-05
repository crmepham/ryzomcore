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
#include "phrase_manager/phrase_manager.h"
#include "phrase_manager/phrase_utilities_functions.h"
#include "pvp_manager/pvp_manager_2.h"
#include "zone_manager.h"

using namespace std;
using namespace NLMISC;
using namespace NLNET;

// a character can use a teleporter altar it has acquired from this far away (meters)
static const double TeleporterAltarMaxDistance = 10.0;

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
bool CTeleporterManager::getDestinationPosition(const CSheetId & ticket, sint32 & x, sint32 & y) const
{
	map<CSheetId, CAltar>::const_iterator it = _Altars.find(ticket);
	if (it != _Altars.end())
	{
		// where the altar stands now: its description can arrive before its position
		CCreature * altar = CreatureManager.getCreature(it->second.Id);
		if (altar != NULL && (altar->getState().X() != 0 || altar->getState().Y() != 0))
		{
			x = altar->getState().X();
			y = altar->getState().Y();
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
bool CTeleporterManager::useAltar(CCharacter & character, CCreature & altar)
{
	const CSheetId ticket = altar.getAltarTicket();
	const CStaticItem * form = getTeleportForm(ticket);
	if (form == NULL)
		return false;

	CAltar rule;
	rule.ClanRestriction = altar.getAltarClanRestriction();
	rule.ForNeutral = altar.getAltarForNeutral();
	rule.FameFaction = altar.getAltarFameRestriction();
	rule.FameValue = altar.getAltarFameValueRestriction();
	if (!checkRestriction(character, rule))
	{
		CCharacter::sendDynamicSystemMessage(character.getEntityRowId(), "TELEPORTER_FAME_TOO_LOW");
		character.endBotChat();
		return true;
	}

	if (character.acquireTeleporter(ticket))
	{
		SM_STATIC_PARAMS_1(params, STRING_MANAGER::item);
		params[0].SheetId = ticket;
		CCharacter::sendDynamicSystemMessage(character.getEntityRowId(), "TELEPORTER_ACQUIRED", params);
	}

	sendList(character, ticket);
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

	const set<CSheetId> & acquired = character.getAcquiredTeleporters();
	for (set<CSheetId>::const_iterator it = acquired.begin(); it != acquired.end(); ++it)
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
bool CTeleporterManager::isNearAcquiredAltar(CCharacter & character) const
{
	// in a bot chat with an acquired altar, and still beside it: a bot chat kept open is no way to teleport from afar
	CCreature * bot = CreatureManager.getCreature(character.getCurrentInterlocutor());
	if (bot != NULL && bot->getAltarTicket() != CSheetId::Unknown && character.hasTeleporter(bot->getAltarTicket()) && canUse(character, bot->getAltarTicket()))
	{
		const double distance = PHRASE_UTILITIES::getDistance(character.getId(), bot->getId());
		if (distance >= 0.0 && distance <= TeleporterAltarMaxDistance)
			return true;
	}

	// or close to one
	const set<CSheetId> & acquired = character.getAcquiredTeleporters();
	for (set<CSheetId>::const_iterator it = acquired.begin(); it != acquired.end(); ++it)
	{
		map<CSheetId, CAltar>::const_iterator altar = _Altars.find(*it);
		if (altar == _Altars.end() || !checkRestriction(character, altar->second))
			continue;
		const double distance = PHRASE_UTILITIES::getDistance(character.getId(), altar->second.Id);
		if (distance >= 0.0 && distance <= TeleporterAltarMaxDistance)
			return true;
	}
	return false;
}

//-----------------------------------------------------------------------------
void CTeleporterManager::go(CCharacter & character, uint32 ticketSheetId)
{
	if (!character.getEnterFlag() || character.isDead())
		return;

	const TDataSetRow rowId = character.getEntityRowId();
	const CSheetId ticket(ticketSheetId);

	// a destination the character acquired, from an altar it acquired
	const CStaticItem * form = getTeleportForm(ticket);
	if (form == NULL || !character.hasTeleporter(ticket) || !isNearAcquiredAltar(character))
	{
		CCharacter::sendDynamicSystemMessage(rowId, "TELEPORTER_UNKNOWN");
		return;
	}

	// the allegiance or fame of the character can have changed since it acquired the destination
	if (!canUse(character, ticket))
	{
		CCharacter::sendDynamicSystemMessage(rowId, "TELEPORTER_FAME_TOO_LOW");
		return;
	}

	// cannot use a second teleport when teleporting
	if (character.isTeleporting() || character.getTpTicketSlot() != INVENTORIES::INVALID_INVENTORY_SLOT)
	{
		CCharacter::sendDynamicSystemMessage(rowId, "ALREADY_TELEPORTING");
		return;
	}

	if (character.getMoney() < form->ItemPrice)
	{
		SM_STATIC_PARAMS_1(params, STRING_MANAGER::money);
		params[0].Money = form->ItemPrice;
		CCharacter::sendDynamicSystemMessage(rowId, "TELEPORTER_NOT_ENOUGH_MONEY", params);
		return;
	}

	if (!CPVPManager2::getInstance()->isTPValid(&character, form))
	{
		if (IsRingShard)
			CCharacter::sendDynamicSystemMessage(rowId, "TP_FORBIDEN_IN_RING_INSTANCE");
		else if (character.getPvPRecentActionFlag())
			CCharacter::sendDynamicSystemMessage(rowId, "PVP_TP_FORBIDEN");
		else
			CCharacter::sendDynamicSystemMessage(rowId, "PVP_TP_ENEMY_REGION_FORBIDEN");
		return;
	}

	character.endBotChat();
	character.startTeleportCast(ticket);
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
// acquire the destinations of the teleport tickets of an inventory and remove them, return the number of tickets
static uint32 convertTicketsOf(CCharacter & character, CInventoryPtr inventory)
{
	if (inventory == NULL)
		return 0;

	uint32 nbTickets = 0;
	for (uint slot = 0; slot < inventory->getSlotCount(); ++slot)
	{
		CGameItemPtr item = inventory->getItem(slot);
		if (item == NULL)
			continue;

		const CStaticItem * form = item->getStaticForm();
		if (form == NULL || form->Family != ITEMFAMILY::TELEPORT)
			continue;
		// a ticket to a destination that does not exist (any more) stays what it is
		if (CZoneManager::getInstance().getTpSpawnZoneIdByName(form->Destination) == InvalidSpawnZoneId)
			continue;

		character.acquireTeleporter(form->SheetId);
		nbTickets += item->getStackSize();
		inventory->deleteStackItem(slot);
	}
	return nbTickets;
}

//-----------------------------------------------------------------------------
void CCharacter::convertTeleportTickets()
{
	uint32 nbTickets = convertTicketsOf(*this, _Inventory[INVENTORIES::bag]);

	for (uint i = INVENTORIES::pet_animal; i < INVENTORIES::max_pet_animal; ++i)
		nbTickets += convertTicketsOf(*this, _Inventory[i]);

	// every apartment has its own storage
	vector<CInventoryPtr> roomInventories;
	getRoomInterface().getAllInventories(roomInventories);
	for (uint i = 0; i < roomInventories.size(); ++i)
		nbTickets += convertTicketsOf(*this, roomInventories[i]);

	_ConvertedTeleportTickets += nbTickets;
}
