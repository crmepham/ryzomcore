// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2026  Winch Gate Property Limited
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

// Classic+ armour dyeing: grinding, mixing, dyeing, the dye vat and the Dye Book.
// The rules (palette, mixing, fees) are in game_share/dyeing.h.
// Every request is checked completely before anything changes: it does all it asks, or nothing.

#include "stdpch.h"
#include "game_share/generic_xml_msg_mngr.h"

#include "nel/misc/sheet_id.h"
#include "nel/misc/common.h"

#include "game_share/bot_chat_types.h"
#include "game_share/client_action_type.h"
#include "game_share/slot_equipment.h"

#include "player_manager/character.h"
#include "player_manager/achievement_manager.h"
#include "creature_manager/creature_manager.h"
#include "creature_manager/creature.h"
#include "game_item_manager/game_item.h"
#include "game_item_manager/game_item_manager.h"
#include "game_item_manager/player_inventory.h"
#include "egs_sheets/egs_sheets.h"
#include "egs_variables.h"
#include "entities_game_service.h"
#include "entity_manager/entity_base.h"

using namespace std;
using namespace NLMISC;
using namespace NLNET;

extern CGenericXmlMsgHeaderManager	GenericMsgManager;

/// seconds between two looks at the dye vat, in game cycles
static const TGameCycle DyeVatCheckPeriod = 10;

//-----------------------------------------------------------------------------
static CSheetId dyeSheet(uint8 color)
{
	return color < DYEING::NbColors ? CSheetId(DYEING::dyeSheetName(color)) : CSheetId::Unknown;
}

// a system message about an item
static void sendItemMessage(const CCharacter &character, const char *msg, const CSheetId &sheet)
{
	SM_STATIC_PARAMS_1(params, STRING_MANAGER::item);
	params[0].SheetId = sheet;
	CCharacter::sendDynamicSystemMessage(character.getEntityRowId(), msg, params);
}

// a system message about a piece and a colour, the colour as the sheet of its dye
static void sendColorMessage(const CCharacter &character, const char *msg, const CSheetId &sheet, uint8 color)
{
	SM_STATIC_PARAMS_2(params, STRING_MANAGER::item, STRING_MANAGER::item);
	params[0].SheetId = sheet;
	params[1].SheetId = dyeSheet(color);
	CCharacter::sendDynamicSystemMessage(character.getEntityRowId(), msg, params);
}

static void sendIntMessage(const CCharacter &character, const char *msg, sint32 value)
{
	SM_STATIC_PARAMS_1(params, STRING_MANAGER::integer);
	params[0].Int = value;
	CCharacter::sendDynamicSystemMessage(character.getEntityRowId(), msg, params);
}

// an item of the bag that the request may use up
static bool isFreeToConsume(const CGameItemPtr &item)
{
	return item->getLockCount() == 0 && !item->isBeingDyed() && !item->getLockedByOwner() && item->getRefInventory() == NULL;
}

//-----------------------------------------------------------------------------
bool CCharacter::refuseIfBeingDyed(const CGameItemPtr &item) const
{
	if (item == NULL || !item->isBeingDyed())
		return false;
	sendItemMessage(*this, "DYEING_ITEM_BUSY", item->getSheetId());
	return true;
}

//-----------------------------------------------------------------------------
bool CCharacter::isDyeable(const CGameItemPtr &item)
{
	if (item == NULL || item->getCraftParameters() == NULL)
		return false;
	const CStaticItem *form = item->getStaticForm();
	// -1: the model takes the colour of the player (3d.color = UserColor)
	return form != NULL && form->Family == ITEMFAMILY::ARMOR && form->Color == -1;
}

//-----------------------------------------------------------------------------
CCreature *CCharacter::getDyeMaster() const
{
	if (_CurrentInterlocutor == CEntityId::Unknown || _CurrentInterlocutor.getType() == RYZOMID::player)
		return NULL;
	CCreature *bot = CreatureManager.getCreature(_CurrentInterlocutor);
	if (bot == NULL || (bot->getBotChatProgram() & (1 << BOTCHATTYPE::DyeFlag)) == 0)
		return NULL;
	const double distanceSquare = CVector2d((bot->getState().X - _EntityState.X) / 1000.0, (bot->getState().Y - _EntityState.Y) / 1000.0).sqrnorm();
	return distanceSquare <= MaxTalkingDistSquare ? bot : NULL;
}

//-----------------------------------------------------------------------------
bool CCharacter::checkDyeRequest(bool whileBusy)
{
	if (isDead())
		return false;
	if (getDyeMaster() == NULL)
	{
		sendDynamicSystemMessage(_EntityRowId, "DYEING_NOT_AT_MASTER");
		return false;
	}
	if (isDipping() && !whileBusy)
	{
		sendDynamicSystemMessage(_EntityRowId, "DYEING_BUSY");
		return false;
	}
	return true;
}

//-----------------------------------------------------------------------------
void CCharacter::openDyeing()
{
	if (startBotChat(BOTCHATTYPE::DyeFlag) == NULL)
		return;
	refreshDyeVat();
	sendDyeState();
	sendDyeMaterials(_GroundMaterials, true);
}

//-----------------------------------------------------------------------------
bool CCharacter::canReceiveDyeItem(const CGameItemPtr &newItem, const vector<pair<uint32, uint32> > &consumed)
{
	CInventoryPtr bag = getInventory(INVENTORIES::bag);
	if (bag == NULL || newItem == NULL)
		return false;

	// the bag as it is once the consumed items are gone
	uint32 freeSlots = bag->getFreeSlotCount();
	sint64 weight = bag->getInventoryWeight();
	sint64 bulk = bag->getInventoryBulk();
	for (uint i = 0; i < consumed.size(); ++i)
	{
		CGameItemPtr item = bag->getItem(consumed[i].first);
		if (item == NULL || item->getStaticForm() == NULL)
			return false;
		if (consumed[i].second >= item->getStackSize())
			++freeSlots;
		weight -= item->weight() * (sint64)consumed[i].second;
		bulk -= (sint64)(item->getStaticForm()->Bulk * consumed[i].second);
	}
	if (weight + (sint64)newItem->getStackWeight() > (sint64)bag->getMaxWeight()
		|| bulk + (sint64)newItem->getStackBulk() > (sint64)bag->getMaxBulk())
		return false;

	// room in the stacks it merges with (never the consumed ones: they are of another kind)
	uint32 room = 0;
	for (uint slot = 0; slot < bag->getSlotCount(); ++slot)
	{
		CGameItemPtr item = bag->getItem(slot);
		if (item != NULL && item->getStackSize() < item->getMaxStackSize() && CGameItem::areStackable(newItem, item))
			room += item->getMaxStackSize() - item->getStackSize();
	}
	return newItem->getStackSize() <= room || freeSlots > 0;
}

//-----------------------------------------------------------------------------
bool CCharacter::exchangeDyeItems(const CSheetId &sheet, uint32 quantity, const vector<pair<uint32, uint32> > &consumed, uint32 fee, bool checkOnly)
{
	const CStaticItem *form = CSheets::getForm(sheet);
	if (form == NULL)
	{
		nlwarning("<DYEING> no item sheet '%s'", sheet.toString().c_str());
		sendDynamicSystemMessage(_EntityRowId, "DYEING_CANT_DO");
		return false;
	}
	if (quantity == 0 || quantity > form->Stackable)
	{
		sendIntMessage(*this, "DYEING_TOO_MANY", form->Stackable);
		return false;
	}
	if (getMoney() < fee)
	{
		sendIntMessage(*this, "DYEING_NOT_ENOUGH_MONEY", fee);
		return false;
	}
	CGameItemPtr item = GameItemManager.createItem(sheet, 1, true, true);
	if (item == NULL)
	{
		sendDynamicSystemMessage(_EntityRowId, "DYEING_CANT_DO");
		return false;
	}
	item->setStackSize(quantity);
	if (!canReceiveDyeItem(item, consumed))
	{
		item.deleteItem();
		sendDynamicSystemMessage(_EntityRowId, "DYEING_NOT_ENOUGH_ROOM");
		return false;
	}

	if (checkOnly)
	{
		item.deleteItem();
		return true;
	}

	// everything is checked: no way back from here
	if (fee != 0)
		spendMoney(fee);
	for (uint i = 0; i < consumed.size(); ++i)
		destroyItem(INVENTORIES::bag, consumed[i].first, consumed[i].second, false);
	nlinfo("<DYEING> %s makes %u %s", _Id.toString().c_str(), quantity, sheet.toString().c_str());
	if (!addItemToInventory(INVENTORIES::bag, item))
	{
		// not expected (canReceiveDyeItem): never lose it
		nlwarning("<DYEING> %s: %u %s does not fit the bag", _Id.toString().c_str(), quantity, sheet.toString().c_str());
		if (item != NULL && !addItemToInventory(INVENTORIES::temporary, item))
			item.deleteItem();
	}
	return true;
}

//-----------------------------------------------------------------------------
bool CCharacter::checkGrind(const vector<pair<uint32, uint32> > &stacks, uint8 &color, uint32 &pigments, vector<CSheetId> &materials)
{
	color = DYEING::NoColor;
	materials.clear();
	CInventoryPtr bag = getInventory(INVENTORIES::bag);
	if (bag == NULL || stacks.empty() || stacks.size() > DYEING::MaxGrindStacks)
		return false;

	uint32 total = 0;
	for (uint i = 0; i < stacks.size(); ++i)
	{
		const uint32 slot = stacks[i].first;
		const uint32 quantity = stacks[i].second;
		for (uint j = 0; j < i; ++j)
		{
			if (stacks[j].first == slot)
			{
				nlwarning("HACK: %s sent DYEING:GRIND with the bag slot %u twice", _Id.toString().c_str(), slot);
				return false;
			}
		}
		CGameItemPtr item = slot < bag->getSlotCount() ? bag->getItem(slot) : CGameItemPtr();
		if (item == NULL || quantity == 0 || quantity > item->getStackSize())
		{
			sendDynamicSystemMessage(_EntityRowId, "DYEING_CANT_DO");
			return false;
		}
		const CStaticItem *form = item->getStaticForm();
		if (form == NULL || form->Family != ITEMFAMILY::RAW_MATERIAL || form->Mp == NULL || form->Mp->MpColor >= DYEING::NbBasicColors)
		{
			sendItemMessage(*this, "DYEING_NOT_A_MATERIAL", item->getSheetId());
			return false;
		}
		if (refuseIfBeingDyed(item))
			return false;
		if (!isFreeToConsume(item))
		{
			sendItemMessage(*this, "DYEING_ITEM_LOCKED", item->getSheetId());
			return false;
		}
		if (color != DYEING::NoColor && color != form->Mp->MpColor)
		{
			sendDynamicSystemMessage(_EntityRowId, "DYEING_GRIND_COLOR");
			return false;
		}
		color = form->Mp->MpColor;
		total += quantity;
		materials.push_back(item->getSheetId());
	}
	if (total % DYEING::MaterialsPerPigment != 0)
	{
		sendIntMessage(*this, "DYEING_GRIND_QUANTITY", DYEING::MaterialsPerPigment);
		return false;
	}

	pigments = total / DYEING::MaterialsPerPigment;
	return true;
}

//-----------------------------------------------------------------------------
void CCharacter::grindPigments(const vector<pair<uint32, uint32> > &stacks)
{
	// also while armour is dipped or dyes are made: what those use is held, so it cannot be ground
	if (!checkDyeRequest(true))
		return;
	if (isGrinding())
	{
		sendDynamicSystemMessage(_EntityRowId, "DYEING_BUSY");
		return;
	}
	uint8 color;
	uint32 pigments;
	vector<CSheetId> materials;
	if (!checkGrind(stacks, color, pigments, materials)
		|| !exchangeDyeItems(CSheetId(DYEING::pigmentSheetName(color)), pigments, stacks, DYEING::grindFee(pigments), true))
	{
		sendDyeResult(DYEING::ActionGrind, false, DYEING::NoColor, false, 0);
		return;
	}

	// the raw materials and the money are taken at the end. It has a time of its own, not the action bar: that one is for the
	// dipping or the making of dyes that may go on meanwhile
	CInventoryPtr bag = getInventory(INVENTORIES::bag);
	_GrindingStacks = stacks;
	_GrindingItems.clear();
	for (uint i = 0; i < stacks.size(); ++i)
		_GrindingItems.push_back(bag->getItem(stacks[i].first)->getItemId());
	_GrindingMaster = _CurrentInterlocutor;
	_GrindingEndCycle = CTickEventHandler::getGameCycle()
		+ std::max((TGameCycle)1, (TGameCycle)(DYEING::grindSeconds(pigments) / CTickEventHandler::getGameTimeStep()));
	setGrindingHold(true);
}

//-----------------------------------------------------------------------------
void CCharacter::setGrindingHold(bool hold)
{
	CInventoryPtr bag = getInventory(INVENTORIES::bag);
	if (bag == NULL)
		return;
	// by item id over the whole bag, as setDippingHold()
	for (uint slot = 0; slot < bag->getSlotCount(); ++slot)
	{
		CGameItemPtr item = bag->getItem(slot);
		if (item != NULL && find(_GrindingItems.begin(), _GrindingItems.end(), item->getItemId()) != _GrindingItems.end())
			item->setDippingHold(hold);
	}
}

//-----------------------------------------------------------------------------
void CCharacter::cancelGrinding(bool tell)
{
	if (!isGrinding())
		return;
	_GrindingEndCycle = 0;
	setGrindingHold(false);
	_GrindingStacks.clear();
	_GrindingItems.clear();
	if (tell && getEnterFlag())
	{
		sendDynamicSystemMessage(_EntityRowId, "DYEING_DIPPING_STOPPED");
		sendDyeResult(DYEING::ActionGrind, false, DYEING::NoColor, false, 0);
	}
}

//-----------------------------------------------------------------------------
void CCharacter::endGrinding()
{
	const vector<pair<uint32, uint32> > stacks = _GrindingStacks;
	const vector<INVENTORIES::TItemId> items = _GrindingItems;
	cancelGrinding(false);

	// check everything again, on the same items
	CInventoryPtr bag = getInventory(INVENTORIES::bag);
	bool same = bag != NULL;
	for (uint i = 0; same && i < stacks.size(); ++i)
	{
		CGameItemPtr item = bag->getItem(stacks[i].first);
		same = item != NULL && item->getItemId() == items[i];
	}
	uint8 color;
	uint32 pigments;
	vector<CSheetId> materials;
	if (!same || !checkGrind(stacks, color, pigments, materials)
		|| !exchangeDyeItems(CSheetId(DYEING::pigmentSheetName(color)), pigments, stacks, DYEING::grindFee(pigments)))
	{
		sendDyeResult(DYEING::ActionGrind, false, DYEING::NoColor, false, 0);
		return;
	}

	SM_STATIC_PARAMS_2(params, STRING_MANAGER::integer, STRING_MANAGER::item);
	params[0].Int = pigments;
	params[1].SheetId = CSheetId(DYEING::pigmentSheetName(color));
	sendDynamicSystemMessage(_EntityRowId, "DYEING_GROUND", params);
	// before the result: the window that it refreshes shows them
	const vector<CSheetId> learnt = learnGroundMaterials(materials);
	if (!learnt.empty())
		sendDyeMaterials(learnt, false);
	sendDyeResult(DYEING::ActionGrind, true, color, false, pigments);
}

//-----------------------------------------------------------------------------
bool CCharacter::checkMix(const vector<uint32> &slots, uint32 quantity, vector<uint8> &pigments, vector<pair<uint32, uint32> > &consumed, uint8 &color)
{
	pigments.clear();
	consumed.clear();
	color = DYEING::NoColor;
	CInventoryPtr bag = getInventory(INVENTORIES::bag);
	if (bag == NULL || slots.empty() || slots.size() > DYEING::MaxPigments
		|| quantity == 0 || quantity > 0xffffffff / DYEING::RarePigmentsPerDye)
		return false;

	// the colours first: they give the dye, and with it what it takes of each
	for (uint i = 0; i < slots.size(); ++i)
	{
		for (uint j = 0; j < i; ++j)
		{
			if (slots[j] == slots[i])
			{
				nlwarning("HACK: %s sent DYEING:MIX with the bag slot %u twice", _Id.toString().c_str(), slots[i]);
				return false;
			}
		}
		CGameItemPtr item = slots[i] < bag->getSlotCount() ? bag->getItem(slots[i]) : CGameItemPtr();
		DYEING::CSheetInfo info;
		if (item == NULL || !DYEING::getSheetInfo(item->getSheetId(), info) || info.Kind != DYEING::SheetPigment)
		{
			sendDynamicSystemMessage(_EntityRowId, "DYEING_CANT_DO");
			return false;
		}
		if (refuseIfBeingDyed(item))
			return false;
		if (!isFreeToConsume(item))
		{
			sendItemMessage(*this, "DYEING_ITEM_LOCKED", item->getSheetId());
			return false;
		}
		pigments.push_back(info.Color);
	}
	if (DYEING::mix(pigments, color) != DYEING::MixOk)
	{
		sendDynamicSystemMessage(_EntityRowId, "DYEING_MIX_COLORS");
		return false;
	}

	// "quantity" is the number of dyes
	const uint32 needed = quantity * DYEING::pigmentsPerDye(color);
	for (uint i = 0; i < slots.size(); ++i)
	{
		CGameItemPtr item = bag->getItem(slots[i]);

		// this stack first, then the other ones of the same pigment
		uint32 missing = needed - std::min(needed, item->getStackSize());
		consumed.push_back(make_pair(slots[i], needed - missing));
		for (uint32 slot = 0; missing != 0 && slot < bag->getSlotCount(); ++slot)
		{
			CGameItemPtr other = bag->getItem(slot);
			if (slot == slots[i] || other == NULL || other->getSheetId() != item->getSheetId() || !isFreeToConsume(other))
				continue;
			const uint32 taken = std::min(missing, other->getStackSize());
			consumed.push_back(make_pair(slot, taken));
			missing -= taken;
		}
		if (missing != 0)
		{
			sendItemMessage(*this, "DYEING_NOT_ENOUGH_PIGMENT", item->getSheetId());
			return false;
		}
	}

	return true;
}

//-----------------------------------------------------------------------------
void CCharacter::mixDye(const vector<uint32> &slots, uint32 quantity)
{
	if (!checkDyeRequest())
		return;
	vector<uint8> pigments;
	vector<pair<uint32, uint32> > consumed;
	uint8 color;
	if (!checkMix(slots, quantity, pigments, consumed, color)
		|| !exchangeDyeItems(dyeSheet(color), quantity, consumed, DYEING::mixFee(quantity), true))
	{
		sendDyeResult(DYEING::ActionMix, false, DYEING::NoColor, false, 0);
		return;
	}

	// the pigments and the money are taken at the end
	CInventoryPtr bag = getInventory(INVENTORIES::bag);
	startDyeTimer(DyeMixSeconds.get());
	for (uint i = 0; i < consumed.size(); ++i)
		_MixingPigments.push_back(make_pair(consumed[i].first, bag->getItem(consumed[i].first)->getItemId()));
	_MixingSlots = slots;
	_MixingQuantity = quantity;
	setDippingHold(true);
}

//-----------------------------------------------------------------------------
void CCharacter::applyMix(const vector<uint32> &slots, uint32 quantity)
{
	vector<uint8> pigments;
	vector<pair<uint32, uint32> > consumed;
	uint8 color;
	if (!checkMix(slots, quantity, pigments, consumed, color)
		|| !exchangeDyeItems(dyeSheet(color), quantity, consumed, DYEING::mixFee(quantity)))
	{
		sendDyeResult(DYEING::ActionMix, false, DYEING::NoColor, false, 0);
		return;
	}
	const CSheetId sheet = dyeSheet(color);

	SM_STATIC_PARAMS_2(params, STRING_MANAGER::integer, STRING_MANAGER::item);
	params[0].Int = quantity;
	params[1].SheetId = sheet;
	sendDynamicSystemMessage(_EntityRowId, "DYEING_MIXED", params);
	const bool firstDiscovery = !isDyeDiscovered(color);
	const bool newRecipe = learnDyeRecipe(pigments);
	if (firstDiscovery)
	{
		sendItemMessage(*this, "DYEING_NEW_COLOR", sheet);
	}
	sendDyeResult(DYEING::ActionMix, true, color, firstDiscovery, quantity);
	if (newRecipe)
		sendDyeState();
}

//-----------------------------------------------------------------------------
bool CCharacter::isDyeDiscovered(uint8 color) const
{
	if (DYEING::isBasicColor(color))
		return true;
	for (uint32 r = 0; r < DYEING::NbRecipes; ++r)
	{
		const DYEING::CRecipe &recipe = DYEING::recipe(r);
		if (recipe.Color == color && find(_DyeRecipes.begin(), _DyeRecipes.end(), DYEING::recipeKey(recipe)) != _DyeRecipes.end())
			return true;
	}
	return false;
}

//-----------------------------------------------------------------------------
bool CCharacter::learnDyeRecipe(const vector<uint8> &pigments)
{
	// a pigment alone gives its own colour: nothing to learn
	if (pigments.size() < 2)
		return false;
	uint8 key = 0;
	for (uint i = 0; i < pigments.size(); ++i)
		key |= 1 << pigments[i];
	if (find(_DyeRecipes.begin(), _DyeRecipes.end(), key) != _DyeRecipes.end())
		return false;
	_DyeRecipes.push_back(key);
	return true;
}

//-----------------------------------------------------------------------------
vector<CSheetId> CCharacter::learnGroundMaterials(const vector<CSheetId> &materials)
{
	vector<CSheetId> learnt;
	for (uint i = 0; i < materials.size() && _GroundMaterials.size() < DYEING::MaxGroundMaterials; ++i)
	{
		if (find(_GroundMaterials.begin(), _GroundMaterials.end(), materials[i]) != _GroundMaterials.end())
			continue;
		_GroundMaterials.push_back(materials[i]);
		learnt.push_back(materials[i]);
	}
	return learnt;
}

//-----------------------------------------------------------------------------
uint32 CCharacter::countDyedPiecesWorn(bool rareOnly) const
{
	static const SLOT_EQUIPMENT::TSlotEquipment slots[] = { SLOT_EQUIPMENT::HEAD, SLOT_EQUIPMENT::CHEST, SLOT_EQUIPMENT::ARMS,
		SLOT_EQUIPMENT::HANDS, SLOT_EQUIPMENT::LEGS, SLOT_EQUIPMENT::FEET };
	uint32 count = 0;
	for (uint i = 0; i < sizeofarray(slots); ++i)
	{
		const CGameItemPtr item = getItem(INVENTORIES::equipment, slots[i]);
		if (item == NULL)
			continue;
		const uint8 color = item->getDyeColor();
		if (color < DYEING::NbColors && (!rareOnly || DYEING::colorInfo(color).Tier == DYEING::TierRare))
			++count;
	}
	return count;
}

//-----------------------------------------------------------------------------
uint32 CCharacter::countDyesFound() const
{
	uint32 count = 0;
	for (uint32 c = DYEING::NbBasicColors; c < DYEING::NbColors; ++c)
	{
		if (isDyeDiscovered((uint8)c))
			++count;
	}
	bool ground[DYEING::NbBasicColors] = { false };
	for (uint i = 0; i < _GroundMaterials.size(); ++i)
	{
		const CStaticItem *form = CSheets::getForm(_GroundMaterials[i]);
		if (form == NULL || form->Mp == NULL || form->Mp->MpColor >= DYEING::NbBasicColors || ground[form->Mp->MpColor])
			continue;
		ground[form->Mp->MpColor] = true;
		++count;
	}
	return count;
}

//-----------------------------------------------------------------------------
bool CCharacter::checkDyePieces(const vector<pair<uint32, uint32> > &pieces, vector<CDyePiece> &checked, uint32 &fee)
{
	checked.clear();
	fee = 0;
	CInventoryPtr bag = getInventory(INVENTORIES::bag);
	if (bag == NULL || pieces.empty() || pieces.size() > DYEING::MaxPieces)
		return false;

	uint64 total = 0;
	for (uint i = 0; i < pieces.size(); ++i)
	{
		const uint32 slot = pieces[i].first;
		const uint32 dyeSlot = pieces[i].second;
		for (uint j = 0; j < i; ++j)
		{
			if (pieces[j].first == slot)
			{
				nlwarning("HACK: %s sent DYEING:DYE with the bag slot %u twice", _Id.toString().c_str(), slot);
				return false;
			}
		}
		CGameItemPtr item = slot < bag->getSlotCount() ? bag->getItem(slot) : CGameItemPtr();
		CGameItemPtr dye = dyeSlot < bag->getSlotCount() ? bag->getItem(dyeSlot) : CGameItemPtr();
		DYEING::CSheetInfo info;
		if (item == NULL || dye == NULL || !DYEING::getSheetInfo(dye->getSheetId(), info) || info.Kind != DYEING::SheetDye)
		{
			sendDynamicSystemMessage(_EntityRowId, "DYEING_CANT_DO");
			return false;
		}
		if (!isDyeable(item))
		{
			sendItemMessage(*this, "DYEING_NOT_DYEABLE", item->getSheetId());
			return false;
		}
		if (refuseIfBeingDyed(item) || refuseIfBeingDyed(dye))
			return false;
		// a piece its owner has locked may be dyed, one in an exchange may not
		if (item->getLockCount() != 0)
		{
			sendItemMessage(*this, "DYEING_ITEM_LOCKED", item->getSheetId());
			return false;
		}
		// one dye for each piece: count the pieces that use this stack
		uint32 used = 0;
		for (uint j = 0; j <= i; ++j)
		{
			if (pieces[j].second == dyeSlot)
				++used;
		}
		if (!isFreeToConsume(dye) || used > dye->getStackSize())
		{
			sendItemMessage(*this, used > dye->getStackSize() ? "DYEING_NOT_ENOUGH_DYE" : "DYEING_ITEM_LOCKED", dye->getSheetId());
			return false;
		}
		if (item->color() == info.Color)
		{
			sendColorMessage(*this, "DYEING_SAME_COLOR", item->getSheetId(), info.Color);
			return false;
		}
		total += DYEING::dyeFee(info.Color, item->quality());

		CDyePiece piece;
		piece.Slot = slot;
		piece.ItemId = item->getItemId();
		piece.DyeSlot = dyeSlot;
		piece.DyeItemId = dye->getItemId();
		piece.Color = info.Color;
		checked.push_back(piece);
	}
	if (getMoney() < total)
	{
		sendIntMessage(*this, "DYEING_NOT_ENOUGH_MONEY", (sint32)total);
		return false;
	}
	fee = (uint32)total;
	return true;
}

//-----------------------------------------------------------------------------
void CCharacter::dyeArmour(const vector<pair<uint32, uint32> > &pieces)
{
	if (!checkDyeRequest())
		return;
	vector<CDyePiece> checked;
	uint32 fee;
	if (!checkDyePieces(pieces, checked, fee))
		return;

	uint32 dipped = 0;
	for (uint i = 0; i < checked.size(); ++i)
	{
		if (DYEING::isBasicColor(checked[i].Color))
			++dipped;
	}

	// basic colours: a dipping, the dyes and the money are taken at its end
	if (dipped == 0)
		applyDye(checked, fee);
	else
		startDipping(checked, DYEING::batchSeconds(DyeDippingSeconds.get(), dipped));
}

//-----------------------------------------------------------------------------
void CCharacter::startDipping(const vector<CDyePiece> &pieces, uint32 seconds)
{
	startDyeTimer(seconds);
	_DippingPieces = pieces;
	setDippingHold(true);
}

//-----------------------------------------------------------------------------
void CCharacter::startDyeTimer(uint32 seconds)
{
	const TGameCycle duration = std::max((TGameCycle)1, (TGameCycle)(seconds / CTickEventHandler::getGameTimeStep()));
	setCurrentAction(CLIENT_ACTION_TYPE::Dye, CTickEventHandler::getGameCycle() + duration);
	_DippingPieces.clear();
	_MixingPigments.clear();
	_MixingSlots.clear();
	_MixingQuantity = 0;
	_DippingMaster = _CurrentInterlocutor;
	_DippingEndCycle = CTickEventHandler::getGameCycle() + duration;
}

//-----------------------------------------------------------------------------
void CCharacter::setDippingHold(bool hold)
{
	CInventoryPtr bag = getInventory(INVENTORIES::bag);
	if (bag == NULL)
		return;
	// by item id over the whole bag: a hold is never left behind, wherever its item is
	for (uint slot = 0; slot < bag->getSlotCount(); ++slot)
	{
		CGameItemPtr item = bag->getItem(slot);
		if (item == NULL)
			continue;
		for (uint i = 0; i < _DippingPieces.size(); ++i)
		{
			if (item->getItemId() == _DippingPieces[i].ItemId || item->getItemId() == _DippingPieces[i].DyeItemId)
			{
				item->setDippingHold(hold);
				break;
			}
		}
		for (uint i = 0; i < _MixingPigments.size(); ++i)
		{
			if (item->getItemId() == _MixingPigments[i].second)
			{
				item->setDippingHold(hold);
				break;
			}
		}
	}
}

//-----------------------------------------------------------------------------
void CCharacter::cancelDipping(bool clearBar, bool tell)
{
	if (!isDipping())
		return;
	// first: clearCurrentAction() comes back here
	_DippingEndCycle = 0;
	const bool mixing = _MixingQuantity != 0;
	setDippingHold(false);
	_DippingPieces.clear();
	_MixingPigments.clear();
	_MixingSlots.clear();
	_MixingQuantity = 0;
	if (clearBar)
		clearCurrentAction();
	if (tell && getEnterFlag())
	{
		sendDynamicSystemMessage(_EntityRowId, "DYEING_DIPPING_STOPPED");
		sendDyeResult(mixing ? DYEING::ActionMix : DYEING::ActionDye, false, DYEING::NoColor, false, 0);
	}
}

//-----------------------------------------------------------------------------
void CCharacter::endDipping()
{
	const vector<CDyePiece> dipped = _DippingPieces;
	const vector<pair<uint32, INVENTORIES::TItemId> > mixed = _MixingPigments;
	const vector<uint32> slots = _MixingSlots;
	const uint32 quantity = _MixingQuantity;
	const bool atMaster = !isDead() && _CurrentInterlocutor == _DippingMaster && getDyeMaster() != NULL;
	if (!atMaster)
	{
		cancelDipping(true, true);
		return;
	}
	cancelDipping(true, false);

	// check everything again, on the same items
	CInventoryPtr bag = getInventory(INVENTORIES::bag);
	bool same = bag != NULL;
	if (quantity != 0)
	{
		for (uint i = 0; same && i < mixed.size(); ++i)
		{
			CGameItemPtr item = bag->getItem(mixed[i].first);
			same = item != NULL && item->getItemId() == mixed[i].second;
		}
		if (same)
			applyMix(slots, quantity);
		else
			sendDyeResult(DYEING::ActionMix, false, DYEING::NoColor, false, 0);
		return;
	}
	vector<pair<uint32, uint32> > pieces;
	for (uint i = 0; same && i < dipped.size(); ++i)
	{
		CGameItemPtr item = bag->getItem(dipped[i].Slot);
		CGameItemPtr dye = bag->getItem(dipped[i].DyeSlot);
		same = item != NULL && item->getItemId() == dipped[i].ItemId && dye != NULL && dye->getItemId() == dipped[i].DyeItemId;
		pieces.push_back(make_pair(dipped[i].Slot, dipped[i].DyeSlot));
	}
	vector<CDyePiece> checked;
	uint32 fee = 0;
	if (!same || !checkDyePieces(pieces, checked, fee))
	{
		sendDyeResult(DYEING::ActionDye, false, DYEING::NoColor, false, 0);
		return;
	}
	applyDye(checked, fee);
}

//-----------------------------------------------------------------------------
void CCharacter::applyDye(const vector<CDyePiece> &pieces, uint32 fee)
{
	CInventoryPtr bag = getInventory(INVENTORIES::bag);
	nlassert(bag != NULL);
	const uint32 now = CTime::getSecondsSince1970();
	// the pieces already in the vat count: putting them in one by one is not faster
	uint32 inVat = 0;
	for (uint slot = 0; slot < bag->getSlotCount(); ++slot)
	{
		CGameItemPtr item = bag->getItem(slot);
		if (item != NULL && item->isInDyeVat())
			++inVat;
	}
	for (uint i = 0; i < pieces.size(); ++i)
	{
		if (!DYEING::isBasicColor(pieces[i].Color))
			++inVat;
	}
	const uint32 vatSeconds = std::max((uint32)1, DYEING::batchSeconds(DyeVatSeconds.get(), inVat));

	if (fee != 0)
		spendMoney(fee);
	bool vat = false;
	for (uint i = 0; i < pieces.size(); ++i)
	{
		const CDyePiece &piece = pieces[i];
		CGameItemPtr item = bag->getItem(piece.Slot);
		const CSheetId sheet = item->getSheetId();
		destroyItem(INVENTORIES::bag, piece.DyeSlot, 1, false);
		nlinfo("<DYEING> %s dyes %s (slot %u) with colour %u", _Id.toString().c_str(), sheet.toString().c_str(), piece.Slot, (uint)piece.Color);
		if (DYEING::isBasicColor(piece.Color))
		{
			item->setDyeColor(piece.Color);
			updateDyedPieceVisual(item);
			sendColorMessage(*this, "DYEING_DYED", sheet, piece.Color);
		}
		else
		{
			// a worn piece comes off before it goes in the vat
			if (item->getRefInventory() != NULL)
				unequipCharacter(item->getRefInventory()->getInventoryId(), item->getRefInventorySlot());
			item->putInDyeVat(piece.Color, now + vatSeconds);
			vat = true;
			SM_STATIC_PARAMS_3(params, STRING_MANAGER::item, STRING_MANAGER::item, STRING_MANAGER::integer);
			params[0].SheetId = sheet;
			params[1].SheetId = dyeSheet(piece.Color);
			params[2].Int = (vatSeconds + 59) / 60;
			sendDynamicSystemMessage(_EntityRowId, "DYEING_IN_VAT", params);
		}
	}
	sendDyeResult(DYEING::ActionDye, true, pieces.front().Color, false, (uint32)pieces.size());
	if (vat)
	{
		refreshDyeVat();
		sendDyeState();
	}
}

//-----------------------------------------------------------------------------
void CCharacter::updateDyedPieceVisual(const CGameItemPtr &item)
{
	const CInventoryPtr ref = item->getRefInventory();
	if (ref != NULL && ref->getInventoryId() == INVENTORIES::equipment)
		setVisualPropertyForEquipment((uint16)item->getRefInventorySlot(), item->getStaticForm(), (uint16)item->quality(), item->color());
}

//-----------------------------------------------------------------------------
void CCharacter::refreshDyeVat()
{
	_DyeNextFinish = 0;
	CInventoryPtr bag = getInventory(INVENTORIES::bag);
	if (bag == NULL)
		return;
	for (uint slot = 0; slot < bag->getSlotCount(); ++slot)
	{
		CGameItemPtr item = bag->getItem(slot);
		if (item != NULL && item->isInDyeVat() && (_DyeNextFinish == 0 || item->getDyeFinishTime() < _DyeNextFinish))
			_DyeNextFinish = item->getDyeFinishTime();
	}
}

//-----------------------------------------------------------------------------
uint32 CCharacter::finishDyeVat(bool all)
{
	CInventoryPtr bag = getInventory(INVENTORIES::bag);
	if (bag == NULL)
		return 0;
	const uint32 now = CTime::getSecondsSince1970();
	uint32 count = 0;
	for (uint slot = 0; slot < bag->getSlotCount(); ++slot)
	{
		CGameItemPtr item = bag->getItem(slot);
		if (item == NULL || !item->isInDyeVat() || (!all && item->getDyeFinishTime() > now))
			continue;
		item->finishDyeVat();
		updateDyedPieceVisual(item);
		_DyeReadyReport.push_back(make_pair(item->getSheetId(), item->color()));
		++count;
	}
	refreshDyeVat();
	// told now when the player is in the world, else when it enters (setEnterFlag)
	if (count != 0 && getEnterFlag())
	{
		sendDyeReadyReport();
		sendDyeState();
	}
	return count;
}

//-----------------------------------------------------------------------------
void CCharacter::sendDyeReadyReport()
{
	for (uint i = 0; i < _DyeReadyReport.size(); ++i)
		sendColorMessage(*this, "DYEING_READY", _DyeReadyReport[i].first, _DyeReadyReport[i].second);
	_DyeReadyReport.clear();
}

//-----------------------------------------------------------------------------
void CCharacter::dyeTick()
{
	const TGameCycle now = CTickEventHandler::getGameCycle();
	if (isDipping())
	{
		if (isDead() || _CurrentInterlocutor != _DippingMaster || getDyeMaster() == NULL)
			cancelDipping(true, true);
		else if (now >= _DippingEndCycle)
			endDipping();
	}
	if (isGrinding())
	{
		if (isDead() || _CurrentInterlocutor != _GrindingMaster || getDyeMaster() == NULL)
			cancelGrinding(true);
		else if (now >= _GrindingEndCycle)
			endGrinding();
	}
	if (_DyeNextFinish != 0 && now >= _DyeNextCheckCycle)
	{
		_DyeNextCheckCycle = now + DyeVatCheckPeriod;
		if (CTime::getSecondsSince1970() >= _DyeNextFinish)
			finishDyeVat(false);
	}
}

//-----------------------------------------------------------------------------
void CCharacter::sendDyeState()
{
	CMessage msgout("IMPULSION_ID");
	CEntityId id = _Id;
	msgout.serial(id);
	CBitMemStream bms;
	if (!GenericMsgManager.pushNameToStream("DYEING:STATE", bms))
	{
		nlwarning("<CCharacter::sendDyeState> Msg name DYEING:STATE not found");
		return;
	}

	const uint32 now = CTime::getSecondsSince1970();
	vector<uint16> slots;
	vector<uint8> colors;
	vector<uint32> seconds;
	CInventoryPtr bag = getInventory(INVENTORIES::bag);
	if (bag != NULL)
	{
		for (uint slot = 0; slot < bag->getSlotCount() && slots.size() < 255; ++slot)
		{
			CGameItemPtr item = bag->getItem(slot);
			if (item == NULL || !item->isInDyeVat())
				continue;
			slots.push_back((uint16)slot);
			colors.push_back(item->getDyePendingColor());
			seconds.push_back(item->getDyeFinishTime() > now ? item->getDyeFinishTime() - now : 0);
		}
	}

	uint8 recipes[DYEING::RecipeSetBytes] = { 0 };
	for (uint32 r = 0; r < DYEING::NbRecipes; ++r)
	{
		if (find(_DyeRecipes.begin(), _DyeRecipes.end(), DYEING::recipeKey(DYEING::recipe(r))) != _DyeRecipes.end())
			recipes[r / 8] |= 1 << (r % 8);
	}
	uint32 vatSeconds = DyeVatSeconds.get();
	uint32 dippingSeconds = DyeDippingSeconds.get();
	uint8 count = (uint8)slots.size();
	for (uint i = 0; i < DYEING::RecipeSetBytes; ++i)
		bms.serial(recipes[i]);
	bms.serial(vatSeconds);
	bms.serial(dippingSeconds);
	bms.serial(count);
	for (uint i = 0; i < count; ++i)
	{
		bms.serial(slots[i]);
		bms.serial(colors[i]);
		bms.serial(seconds[i]);
	}
	msgout.serialBufferWithSize((uint8*)bms.buffer(), bms.length());
	CUnifiedNetwork::getInstance()->send(NLNET::TServiceId(id.getDynamicId()), msgout);
}

//-----------------------------------------------------------------------------
void CCharacter::sendDyeMaterials(const vector<CSheetId> &materials, bool replace)
{
	uint first = 0;
	// (an empty list is still sent when it replaces the one of the client)
	do
	{
		CMessage msgout("IMPULSION_ID");
		CEntityId id = _Id;
		msgout.serial(id);
		CBitMemStream bms;
		if (!GenericMsgManager.pushNameToStream("DYEING:MATERIALS", bms))
		{
			nlwarning("<CCharacter::sendDyeMaterials> Msg name DYEING:MATERIALS not found");
			return;
		}
		uint8 flags = replace && first == 0 ? DYEING::MaterialsReplace : 0;
		uint16 count = (uint16)min((size_t)DYEING::MaterialsPerMessage, materials.size() - first);
		bms.serial(flags);
		bms.serial(count);
		for (uint i = 0; i < count; ++i)
		{
			uint32 sheet = materials[first + i].asInt();
			bms.serial(sheet);
		}
		first += count;
		msgout.serialBufferWithSize((uint8*)bms.buffer(), bms.length());
		CUnifiedNetwork::getInstance()->send(NLNET::TServiceId(id.getDynamicId()), msgout);
	}
	while (first < materials.size());
}

//-----------------------------------------------------------------------------
void CCharacter::sendDyeResult(uint8 action, bool ok, uint8 color, bool firstDiscovery, uint32 quantity)
{
	CMessage msgout("IMPULSION_ID");
	CEntityId id = _Id;
	msgout.serial(id);
	CBitMemStream bms;
	if (!GenericMsgManager.pushNameToStream("DYEING:RESULT", bms))
	{
		nlwarning("<CCharacter::sendDyeResult> Msg name DYEING:RESULT not found");
		return;
	}
	uint8 okValue = ok ? 1 : 0;
	uint8 firstValue = firstDiscovery ? 1 : 0;
	uint16 quantityValue = (uint16)quantity;
	bms.serial(action);
	bms.serial(okValue);
	bms.serial(color);
	bms.serial(firstValue);
	bms.serial(quantityValue);
	msgout.serialBufferWithSize((uint8*)bms.buffer(), bms.length());
	CUnifiedNetwork::getInstance()->send(NLNET::TServiceId(id.getDynamicId()), msgout);
}
