// Classic+ resale sets: a set of jewels or armour pieces put on sale as ONE resale entry.
// See resale_sets.h. The client messages are BOTCHAT:RESALE_* (msg.xml).

#include "stdpch.h"

#include <set>

#include "nel/misc/command.h"
#include "nel/misc/hierarchical_timer.h"
#include "nel/net/service.h"

#include "game_share/item_family.h"
#include "game_share/generic_xml_msg_mngr.h"
#include "game_share/bot_chat_types.h"
#include "game_share/item_infos.h"

#include "egs_sheets/egs_sheets.h"
#include "creature_manager/creature_manager.h"
#include "player_manager/character.h"
#include "player_manager/player_manager.h"
#include "player_manager/player.h"
#include "game_item_manager/player_inventory.h"
#include "server_share/log_item_gen.h"
#include "server_share/client_refusal.h"

#include "../egs_variables.h"
#include "shop_type/shop_type_manager.h"
#include "shop_type/character_shopping_list.h"
#include "shop_type/item_for_sale.h"
#include "shop_type/offline_character_command.h"
#include "shop_type/merchant.h"
#include "resale_sets.h"

using namespace std;
using namespace NLMISC;
using namespace NLNET;

#define PERSISTENT_TOKEN_FAMILY RyzomTokenFamily

extern CVariable<bool> EGSLight;


//-----------------------------------------------------------------------------
// Persistent data of a set
//-----------------------------------------------------------------------------

#define PERSISTENT_CLASS CResaleSet

#define PERSISTENT_DATA\
	PROP(uint32,_Id)\
	PROP(CEntityId,_Owner)\
	PROP2(_Continent,string,CONTINENT::toString(_Continent),_Continent=CONTINENT::toContinent(val))\
	PROP(uint32,_Type)\
	PROP(string,_Name)\
	PROP(uint32,_Image)\
	PROP(uint32,_Price)\
	PROP_GAME_CYCLE_COMP(_StartCycle)\
	LSTRUCT_VECT(_Pieces,\
		VECT_LOGIC(_Pieces),\
		_Pieces[i]->store(pdr),\
		{\
			CGameItemPtr piece;\
			piece.newItem();\
			CGameItem::CPersistentApplyArg applyArgs;\
			piece->apply(pdr, applyArgs);\
			_Pieces.push_back(piece);\
		}\
	)\

#include "game_share/persistent_data_template.h"

#undef PERSISTENT_DATA
#undef PERSISTENT_CLASS


//-----------------------------------------------------------------------------
// Persistent data of the store
//-----------------------------------------------------------------------------

#define PERSISTENT_CLASS CResaleSets

#define PERSISTENT_DATA\
	PROP(uint32,_NextId)\
	STRUCT_SMRTPTR_VECT(CResaleSet,_Sets)\

#include "game_share/persistent_data_template.h"

#undef PERSISTENT_DATA
#undef PERSISTENT_CLASS


//-----------------------------------------------------------------------------
// CResaleSet
//-----------------------------------------------------------------------------
CResaleSet::CResaleSet()
{
	_Id = 0;
	_Owner = CEntityId::Unknown;
	_Continent = CONTINENT::UNKNOWN;
	_Type = 0;
	_Image = 0;
	_Price = 0;
	_StartCycle = 0;
	_ReturnQueued = false;
}

CResaleSet::~CResaleSet()
{
	TLogNoContext_Item noLog;
	for (uint i = 0; i < _Pieces.size(); ++i)
	{
		if (_Pieces[i] != NULL)
			_Pieces[i].deleteItem();
	}
	_Pieces.clear();
}

const std::vector<const IShopUnit *> &CResaleSet::getUnits()
{
	if (_Units.size() != _Pieces.size())
	{
		_Units.clear();
		for (uint i = 0; i < _Pieces.size(); ++i)
			_Units.push_back(CResaleSets::getShopUnitOfItem(_Pieces[i]));
	}
	return _Units;
}

bool CResaleSet::isExpired() const
{
	return CTickEventHandler::getGameCycle() - _StartCycle >= MaxGameCycleSaleSet;
}

NLMISC::TGameCycle CResaleSet::getCyclesLeft() const
{
	const TGameCycle age = CTickEventHandler::getGameCycle() - _StartCycle;
	return age >= MaxGameCycleSaleSet ? 0 : MaxGameCycleSaleSet - age;
}


//-----------------------------------------------------------------------------
// CResaleSets
//-----------------------------------------------------------------------------
CResaleSets * CResaleSets::_Instance = 0;

CResaleSets::CResaleSets()
{
	_NextId = 1;
	_NextToCheck = 0;
	_InitOk = false;
}

CResaleSets * CResaleSets::getInstance()
{
	if (_Instance == 0)
		_Instance = new CResaleSets();
	return _Instance;
}

void CResaleSets::getFileName(std::string &fileName) const
{
	fileName = "sale_store/sale_sets_pdr";
	fileName += XMLSave ? ".xml" : ".bin";
}

struct CResaleSetsFileCb : public IBackupFileReceiveCallback
{
	void callback(const CFileDescription& fileDescription, NLMISC::IStream& dataStream) NL_OVERRIDE
	{
		CResaleSets::getInstance()->fileAvailable(fileDescription, dataStream);
	}
};

void CResaleSets::fileAvailable(const CFileDescription& fileDescription, NLMISC::IStream& dataStream)
{
	// no file yet: no set
	if (fileDescription.FileSize == 0)
		return;

	static CPersistentDataRecord pdr;
	pdr.clear();
	pdr.fromBuffer(dataStream);
	apply(pdr);
}

void CResaleSets::init()
{
	_Sets.clear();
	_NextId = 1;
	_NextToCheck = 0;

	if (EGSLight)
	{
		_InitOk = true;
		return;
	}

	nlinfo("Loading the resale sets...");
	string fileName;
	getFileName(fileName);
	Bsi.syncLoadFile(fileName, new CResaleSetsFileCb);

	// the ids are never reused
	for (uint i = 0; i < _Sets.size(); ++i)
		_NextId = max(_NextId, _Sets[i]->_Id + 1);

	_InitOk = true;
	nlinfo("%u resale sets loaded", (uint)_Sets.size());
}

void CResaleSets::saveAll()
{
	// a store that was not loaded must not overwrite the file
	if (!_InitOk || EGSLight)
		return;

	H_AUTO(CResaleSets_save);

	static CPersistentDataRecordRyzomStore pdr;
	pdr.clear();
	store(pdr);

	string fileName;
	getFileName(fileName);
	CBackupMsgSaveFile msg(fileName, CBackupMsgSaveFile::SaveFile, Bsi);

	if (XMLSave)
	{
		string s;
		pdr.toString(s);
		msg.DataMsg.serialBuffer((uint8*)&s[0], (uint)s.size());
	}
	else
	{
		uint size = pdr.totalDataSize();
		vector<char> buffer(size);
		pdr.toBuffer(&buffer[0], size);
		msg.DataMsg.serialBuffer((uint8*)&buffer[0], size);
	}

	Bsi.sendFile(msg);
}

void CResaleSets::tickUpdate()
{
	if (!_InitOk || _Sets.empty())
		return;

	// one set a tick
	if (_NextToCheck >= _Sets.size())
		_NextToCheck = 0;
	TResaleSetPtr set = _Sets[_NextToCheck++];

	if (!set->isExpired() || set->_ReturnQueued)
		return;

	// the pieces go back to the seller, now when he is online, else when he comes (offline command)
	set->_ReturnQueued = true;
	string command;
	CResaleSetReturn::makeStringCommande(command, set->_Owner, set->_Id);
	COfflineCharacterCommand::getInstance()->addOfflineCommand(command);
}

CResaleSet * CResaleSets::find(uint32 id)
{
	for (uint i = 0; i < _Sets.size(); ++i)
		if (_Sets[i]->_Id == id)
			return _Sets[i];
	return NULL;
}

uint32 CResaleSets::countOfOwner(const NLMISC::CEntityId &owner, uint32 type) const
{
	uint32 n = 0;
	for (uint i = 0; i < _Sets.size(); ++i)
		if (_Sets[i]->_Owner == owner && _Sets[i]->_Type == type)
			++n;
	return n;
}

void CResaleSets::add(TResaleSetPtr set)
{
	set->_Id = _NextId++;
	_Sets.push_back(set);
	saveAll();
}

void CResaleSets::remove(uint32 id)
{
	for (uint i = 0; i < _Sets.size(); ++i)
	{
		if (_Sets[i]->_Id == id)
		{
			_Sets.erase(_Sets.begin() + i);
			saveAll();
			return;
		}
	}
}

bool CResaleSets::sameMarket(CONTINENT::TContinent a, CONTINENT::TContinent b)
{
	return resaleMarketOf(a) == resaleMarketOf(b);
}

const IShopUnit * CResaleSets::getShopUnitOfItem(const CGameItemPtr &item)
{
	if (item == NULL)
		return NULL;

	// the shop unit lookup takes a trade item: a temporary one that never owns the piece
	TItemTradePtr trade = new CItemForSale();
	trade->setItemPtr(item);
	const IShopUnit *unit = CShopTypeManager::getDynamicShopUnit(trade);
	trade->setItemPtr(CGameItemPtr());
	return unit;
}

ITEM_TYPE::TItemType CResaleSets::getItemType(const CGameItemPtr &item)
{
	if (item == NULL)
		return ITEM_TYPE::UNDEFINED;
	const CStaticItem *form = item->getStaticForm();
	return form ? form->Type : ITEM_TYPE::UNDEFINED;
}

static bool compareSets(const TResaleSetPtr &a, const TResaleSetPtr &b)
{
	return a->_Id > b->_Id;
}

uint8 CResaleSets::setTypesOf(CMerchant &merchant)
{
	const uint8 all = (uint8)((1 << RESALE_SET::NbTypes) - 1);
	uint8 mask = 0;
	const vector<const IShopUnit *> &units = merchant.getMerchantTradeList();
	for (uint i = 0; i < units.size() && mask != all; ++i)
	{
		if (units[i] == NULL || units[i]->getShopUnitType() != IShopUnit::StaticShop)
			continue;
		const TTradeList &content = units[i]->getShopContent(CONTINENT::UNKNOWN);
		for (uint k = 0; k < content.size() && mask != all; ++k)
		{
			if (content[k] == NULL)
				continue;
			const CStaticItem *form = CSheets::getForm(content[k]->getSheetId());
			const sint type = form ? RESALE_SET::setTypeOf(form->Type) : -1;
			if (type >= 0)
				mask |= (uint8)(1 << type);
		}
	}
	return mask;
}

void CResaleSets::getListFor(CCharacter &character, CMerchant &merchant, std::vector<TResaleSetPtr> &sets)
{
	sets.clear();
	if (!merchant.sellPlayerItem())
		return;

	// only the kinds of set this merchant trades
	const uint8 types = setTypesOf(merchant);

	// the dynamic shop units this merchant lists
	std::set<const IShopUnit *> merchantUnits;
	const vector<const IShopUnit *> &merchantList = merchant.getMerchantTradeList();
	for (uint i = 0; i < merchantList.size(); ++i)
		merchantUnits.insert(merchantList[i]);

	const CONTINENT::TContinent continent = character.getCurrentContinent();
	std::vector<TResaleSetPtr> others;
	for (uint i = 0; i < _Sets.size(); ++i)
	{
		const TResaleSetPtr &set = _Sets[i];
		if (set->isExpired() || !sameMarket(set->_Continent, continent) || set->_Type >= RESALE_SET::NbTypes || (types & (1 << set->_Type)) == 0)
			continue;

		if (set->_Owner == character.getId())
		{
			// the owner finds his sets at any merchant of the market that trades their kind, to take them back
			sets.push_back(set);
			continue;
		}

		// a merchant lists a set when it would list every piece as a single resale item
		const std::vector<const IShopUnit *> &units = set->getUnits();
		bool all = !units.empty();
		for (uint k = 0; k < units.size() && all; ++k)
			all = units[k] != NULL && merchantUnits.find(units[k]) != merchantUnits.end();
		if (all)
			others.push_back(set);
	}

	// the newest first, the owner's sets before the others
	std::sort(sets.begin(), sets.end(), compareSets);
	std::sort(others.begin(), others.end(), compareSets);
	sets.insert(sets.end(), others.begin(), others.end());
}


//-----------------------------------------------------------------------------
// CCharacter: resale sets
//-----------------------------------------------------------------------------

// the bot the character trades with, when it is a resale merchant the character may trade with (NULL otherwise)
static CCreature * getResaleSetBot(CCharacter &character, const CEntityId &interlocutor, bool report)
{
	CCreature *bot = CreatureManager.getCreature(interlocutor);
	if (!bot || (bot->getBotChatProgram() & (1 << BOTCHATTYPE::TradeItemFlag)) == 0)
		return NULL;
	CMerchant *merchant = bot->getMerchantPtr();
	if (merchant == NULL || !merchant->sellPlayerItem())
		return NULL;

	// same fame rule as the single items
	sint32 fame = CFameInterface::getInstance().getFameIndexed(character.getId(), bot->getForm()->getFaction());
	if (fame != NO_FAME && fame < MinFameToTrade)
	{
		if (report)
		{
			SM_STATIC_PARAMS_1(params, STRING_MANAGER::bot);
			params[0].setEIdAIAlias(interlocutor, CAIAliasTranslator::getInstance()->getAIAlias(interlocutor));
			CCharacter::sendDynamicSystemMessage(character.getId(), "TRADE_FAME_TOO_LOW", params);
		}
		return NULL;
	}
	return bot;
}

// true when the inventory can take all the items (free slots, weight and bulk)
static bool inventoryCanTake(const CInventoryPtr &inv, const std::vector<CGameItemPtr> &items)
{
	if (inv == NULL || inv->getFreeSlotCount() < items.size())
		return false;
	uint64 weight = inv->getInventoryWeight();
	uint64 bulk = inv->getInventoryBulk();
	for (uint i = 0; i < items.size(); ++i)
	{
		weight += items[i]->getStackWeight();
		bulk += items[i]->getStackBulk();
	}
	return weight <= inv->getMaxWeight() && bulk <= inv->getMaxBulk();
}

// a system message with the name of the set, and its price when there is one (price < 0: none)
static void sendSetMessage(CCharacter &character, const char *msg, const std::string &name, sint64 price = -1)
{
	if (price < 0)
	{
		SM_STATIC_PARAMS_1(params, STRING_MANAGER::literal);
		params[0].Literal = ucstring::makeFromUtf8(name);
		CCharacter::sendDynamicSystemMessage(character.getId(), msg, params);
	}
	else
	{
		SM_STATIC_PARAMS_2(params, STRING_MANAGER::literal, STRING_MANAGER::integer);
		params[0].Literal = ucstring::makeFromUtf8(name);
		params[1].Int = (sint32)price;
		CCharacter::sendDynamicSystemMessage(character.getId(), msg, params);
	}
}

//-----------------------------------------------------------------------------
void CCharacter::sellResaleSet(uint32 type, const ucstring &nameIn, uint32 image, uint32 price, const std::vector<uint32> &bagSlots)
{
	TLogContext_Item_Sell contextLog(_Id);

	if (!CResaleSets::getInstance()->isInit())
		return;
	CCreature *bot = getResaleSetBot(*this, _CurrentInterlocutor, true);
	if (!bot)
		return;

	if (getCurrentContinent() == CONTINENT::UNKNOWN)
	{
		nlwarning("<CCharacter::sellResaleSet> Character %s is on unknown continent", _Id.toString().c_str());
		sendDynamicSystemMessage(_Id, "RESALE_SET_CANT_BE_SOLD");
		return;
	}

	// the client sends the bag slots of the pieces; the bag only, like for the single items
	CInventoryPtr bag = _Inventory[INVENTORIES::bag];
	if (bag == NULL)
		return;

	std::vector<CGameItemPtr> items;
	std::vector<ITEM_TYPE::TItemType> types;
	for (uint i = 0; i < bagSlots.size(); ++i)
	{
		const uint32 slot = bagSlots[i];
		if (slot >= bag->getSlotCount())
		{
			nlwarning("HACK: %s sent BOTCHAT:RESALE_SET_SELL for bag slot %u, refused", _Id.toString().c_str(), slot);
			reportRefusedClientMessage(_Id);
			return;
		}
		for (uint j = 0; j < i; ++j)
		{
			if (bagSlots[j] == slot)
			{
				nlwarning("HACK: %s sent BOTCHAT:RESALE_SET_SELL with the bag slot %u twice, refused", _Id.toString().c_str(), slot);
				reportRefusedClientMessage(_Id);
				return;
			}
		}

		CGameItemPtr item = bag->getItem(slot);
		if (refuseIfBeingDyed(item))
			return;
		if (item == NULL || item->getLockCount() || item->getLockedByOwner())
		{
			sendDynamicSystemMessage(_Id, "RESALE_SET_CANT_BE_SOLD");
			return;
		}
		const CStaticItem *itemForm = CSheets::getForm(item->getSheetId());
		if (!itemForm)
		{
			nlwarning("<CCharacter::sellResaleSet> character %s Invalid item sheet %s", _Id.toString().c_str(), item->getSheetId().toString().c_str());
			return;
		}
		// the rules of the single items (sellItem): a teleport ticket and a companion item are permanent, what cannot be dropped or sold,
		// what the family excludes, what is worn, what is equipped
		if (itemForm->Family == ITEMFAMILY::TELEPORT || itemForm->Type == ITEM_TYPE::COMPANION_TICKET
			|| (!item->getMovable() && (!itemForm->DropOrSell || item->getUnMovable()))
			|| !ITEMFAMILY::isSellableByPlayer(itemForm->Family)
			|| !itemForm->DropOrSell
			|| (item->maxDurability() && item->durability() != item->maxDurability())
			|| item->getRefInventory() == _Inventory[INVENTORIES::equipment]
			|| item->getItemWornState() == ITEM_WORN_STATE::Worned)
		{
			sendDynamicSystemMessage(_Id, "RESALE_SET_CANT_BE_SOLD");
			return;
		}

		items.push_back(item);
		types.push_back(itemForm->Type);
	}

	// a merchant takes only the kinds of set it trades (the client offers only those)
	if (type >= RESALE_SET::NbTypes || bot->getMerchantPtr() == NULL || (CResaleSets::setTypesOf(*bot->getMerchantPtr()) & (1 << type)) == 0)
	{
		sendDynamicSystemMessage(_Id, "RESALE_SET_CANT_BE_SOLD");
		return;
	}

	const string name = RESALE_SET::cleanName(nameIn.toUtf8());
	if (RESALE_SET::check((sint)type, types, (sint)image, name, price) != RESALE_SET::Ok)
	{
		// the client checks the same rules before it sends
		nlwarning("<CCharacter::sellResaleSet> character %s sent a set that is not valid, refused", _Id.toString().c_str());
		sendDynamicSystemMessage(_Id, "RESALE_SET_CANT_BE_SOLD");
		return;
	}

	if (CResaleSets::getInstance()->countOfOwner(_Id, type) >= MaxResaleSetsPerPlayer)
	{
		SM_STATIC_PARAMS_1(params, STRING_MANAGER::integer);
		params[0].Int = MaxResaleSetsPerPlayer;
		sendDynamicSystemMessage(_Id, "RESALE_SET_LIMIT_REACHED", params);
		return;
	}

	// a merchant must be able to list each piece (a shop sells it as a resale item)
	for (uint i = 0; i < items.size(); ++i)
	{
		if (CResaleSets::getShopUnitOfItem(items[i]) == NULL)
		{
			sendDynamicSystemMessage(_Id, "RESALE_SET_CANT_BE_SOLD");
			return;
		}
	}

	// the pieces leave the bag: all or nothing
	std::vector<CGameItemPtr> removed;
	for (uint i = 0; i < bagSlots.size(); ++i)
	{
		CGameItemPtr piece = removeItemFromInventory(INVENTORIES::bag, bagSlots[i], 1);
		if (piece == NULL)
		{
			for (uint k = 0; k < removed.size(); ++k)
			{
				if (!addItemToInventory(INVENTORIES::bag, removed[k]))
					addItemToInventory(INVENTORIES::temporary, removed[k]);
			}
			sendDynamicSystemMessage(_Id, "RESALE_SET_CANT_BE_SOLD");
			return;
		}
		removed.push_back(piece);
	}

	// the pieces in the order of the set slots (boots, gloves, pants, sleeves, vest, helmet; the jewels in their order), the image follows its piece
	TResaleSetPtr set = new CResaleSet();
	std::vector<sint> slots;
	RESALE_SET::assignSlots((sint)type, types, slots);
	std::vector< std::pair<sint, uint> > order;
	for (uint i = 0; i < removed.size(); ++i)
		order.push_back(std::make_pair(i < slots.size() ? slots[i] : RESALE_SET::MaxPieces, i));
	std::sort(order.begin(), order.end());
	set->_Image = 0;
	for (uint i = 0; i < order.size(); ++i)
	{
		set->_Pieces.push_back(removed[order[i].second]);
		if (order[i].second == image)
			set->_Image = i;
	}
	for (uint i = 0; i < set->_Pieces.size(); ++i)
		log_Item_PutInSaleStore(set->_Pieces[i]->getItemId());

	set->_Owner = _Id;
	set->_Continent = getCurrentContinent();
	set->_Type = type;
	set->_Name = name;
	set->_Price = price;
	set->_StartCycle = CTickEventHandler::getGameCycle();
	CResaleSets::getInstance()->add(set);

	sendSetMessage(*this, "RESALE_SET_PUT", name, price);
	sendResaleSets(0, 1);
}

//-----------------------------------------------------------------------------
void CCharacter::buyResaleSet(uint32 id)
{
	TLogContext_Item_BuyItem logContext(_Id);

	if (!CResaleSets::getInstance()->isInit())
		return;
	CCreature *bot = getResaleSetBot(*this, _CurrentInterlocutor, true);
	if (!bot)
		return;

	CResaleSet *setPtr = CResaleSets::getInstance()->find(id);
	// the pieces would move: keep the set alive until the end
	TResaleSetPtr set = setPtr;
	if (set == NULL || set->isExpired() || !CResaleSets::sameMarket(set->_Continent, getCurrentContinent()))
	{
		sendDynamicSystemMessage(_Id, "RESALE_SET_NOT_AVAILABLE");
		return;
	}

	const bool mine = set->_Owner == _Id;
	if (!mine)
	{
		// the merchant lists the set (the client only asks for the sets of the list)
		CMerchant *merchant = bot->getMerchantPtr();
		std::vector<TResaleSetPtr> listed;
		CResaleSets::getInstance()->getListFor(*this, *merchant, listed);
		bool found = false;
		for (uint i = 0; i < listed.size() && !found; ++i)
			found = listed[i] == set;
		if (!found)
		{
			sendDynamicSystemMessage(_Id, "RESALE_SET_NOT_AVAILABLE");
			return;
		}

		if ((uint64)set->_Price > _Money)
		{
			sendDynamicSystemMessage(_Id, "OPS_NOT_ENOUGHT_SEED");
			return;
		}
	}

	// room for every piece, or nothing is bought
	CInventoryPtr bag = _Inventory[INVENTORIES::bag];
	if (!inventoryCanTake(bag, set->_Pieces))
	{
		SM_STATIC_PARAMS_1(params, STRING_MANAGER::integer);
		params[0].Int = (sint32)set->_Pieces.size();
		sendDynamicSystemMessage(_Id, "RESALE_SET_NO_ROOM", params);
		return;
	}

	std::vector<uint32> addedSlots;
	bool ok = true;
	for (uint i = 0; i < set->_Pieces.size() && ok; ++i)
	{
		CGameItemPtr copy = set->_Pieces[i]->getItemCopy();
		if (copy == NULL)
		{
			ok = false;
			break;
		}
		// no auto stacking: the slot of the copy stays valid
		if (addItemToInventory(INVENTORIES::bag, copy, false))
			addedSlots.push_back(copy->getInventorySlot());
		else
		{
			copy.deleteItem();
			ok = false;
		}
	}
	if (!ok)
	{
		// give back what was added
		for (uint i = 0; i < addedSlots.size(); ++i)
		{
			CGameItemPtr added = bag->removeItem(addedSlots[i], 1);
			if (added != NULL)
				added.deleteItem();
		}
		SM_STATIC_PARAMS_1(params, STRING_MANAGER::integer);
		params[0].Int = (sint32)set->_Pieces.size();
		sendDynamicSystemMessage(_Id, "RESALE_SET_NO_ROOM", params);
		return;
	}

	if (mine)
	{
		for (uint i = 0; i < set->_Pieces.size(); ++i)
			log_Item_RemoveFromSaleStore(set->_Pieces[i]->getItemId());
		sendSetMessage(*this, "RESALE_SET_TAKEN_BACK", set->_Name);
	}
	else
	{
		spendMoney(set->_Price);
		sendSetMessage(*this, "RESALE_SET_BOUGHT", set->_Name, set->_Price);

		// the seller gets the price, now or when he is back
		string command;
		CResaleSetSold::makeStringCommande(command, set->_Owner, set->_Price, set->_Id, _Id, set->_Name);
		COfflineCharacterCommand::getInstance()->addOfflineCommand(command);
	}

	CResaleSets::getInstance()->remove(set->_Id);
}

//-----------------------------------------------------------------------------
void CCharacter::resaleSetSold(uint32 setId, uint32 price, const NLMISC::CEntityId &buyer, const std::string &name)
{
	TLogContext_Item_SaleStoreSold logContext(_Id);
	giveMoney(price);

	SM_STATIC_PARAMS_3(params, STRING_MANAGER::literal, STRING_MANAGER::entity, STRING_MANAGER::integer);
	params[0].Literal = ucstring::makeFromUtf8(name);
	params[1].setEIdAIAlias(buyer, CAIAliasTranslator::getInstance()->getAIAlias(buyer));
	params[2].Int = (sint32)price;
	sendDynamicSystemMessage(_Id, "RESALE_SET_SOLD", params);
}

//-----------------------------------------------------------------------------
void CCharacter::resaleSetReturn(uint32 setId)
{
	TLogContext_Item_SaleStoreTimeout logContext(_Id);

	TResaleSetPtr set = CResaleSets::getInstance()->find(setId);
	if (set == NULL || set->_Owner != _Id)
		return;

	// the whole set goes back at once (the pieces of a set are few); with no room it stays on the store and is tried again
	CInventoryPtr bag = _Inventory[INVENTORIES::bag];
	if (!inventoryCanTake(bag, set->_Pieces))
	{
		set->_ReturnQueued = false;
		return;
	}
	for (uint i = 0; i < set->_Pieces.size(); ++i)
	{
		CGameItemPtr copy = set->_Pieces[i]->getItemCopy();
		if (copy != NULL && !addItemToInventory(INVENTORIES::bag, copy, false))
			copy.deleteItem();
		else if (copy == NULL)
			nlwarning("<CCharacter::resaleSetReturn> %s: a piece of the set %u could not be copied", _Id.toString().c_str(), setId);
		log_Item_RemoveFromSaleStore(set->_Pieces[i]->getItemId());
	}

	sendSetMessage(*this, "RESALE_SET_EXPIRED", set->_Name);
	CResaleSets::getInstance()->remove(setId);
}

//-----------------------------------------------------------------------------
void CCharacter::sendResaleSetTypes(CCreature &merchant)
{
	CMerchant *m = merchant.getMerchantPtr();
	const bool tradesItems = (merchant.getBotChatProgram() & (1 << BOTCHATTYPE::TradeItemFlag)) != 0;
	uint8 types = (tradesItems && m != NULL && m->sellPlayerItem()) ? CResaleSets::setTypesOf(*m) : 0;

	CMessage msgout("IMPULSION_ID");
	CEntityId id = _Id;
	msgout.serial(id);
	CBitMemStream bms;
	if (!GenericMsgManager.pushNameToStream("BOTCHAT:RESALE_SET_TYPES", bms))
	{
		nlwarning("<CCharacter::sendResaleSetTypes> Msg name BOTCHAT:RESALE_SET_TYPES not found");
		return;
	}
	bms.serial(types);
	msgout.serialBufferWithSize((uint8*)bms.buffer(), bms.length());
	CUnifiedNetwork::getInstance()->send(NLNET::TServiceId(id.getDynamicId()), msgout);
}

void CCharacter::sendResaleSets(uint32 page, uint32 event)
{
	if (!CResaleSets::getInstance()->isInit())
		return;
	CCreature *bot = getResaleSetBot(*this, _CurrentInterlocutor, false);
	if (!bot || bot->getMerchantPtr() == NULL)
		return;

	std::vector<TResaleSetPtr> sets;
	CResaleSets::getInstance()->getListFor(*this, *bot->getMerchantPtr(), sets);

	// no paging: all the sets, the owner's first then the newest, up to MaxResaleSetsListed (the page of the request is ignored).
	// One message: the front end cuts what is larger than a packet into parts and the client gets it whole.
	uint32 total = (uint32)sets.size();
	page = 0;
	const uint32 begin = 0;
	const uint32 end = min<uint32>(total, min<uint32>((uint32)MaxResaleSetsListed, RESALE_SET::MaxListed));

	CMessage msgout("IMPULSION_ID");
	CEntityId id = _Id;
	msgout.serial(id);
	CBitMemStream bms;
	if (!GenericMsgManager.pushNameToStream("BOTCHAT:RESALE_SETS", bms))
	{
		nlwarning("<CCharacter::sendResaleSets> Msg name BOTCHAT:RESALE_SETS not found");
		return;
	}

	uint8 eventValue = (uint8)event;
	uint8 setTypes = CResaleSets::setTypesOf(*bot->getMerchantPtr());
	uint16 pageValue = (uint16)page;
	uint8 count = (uint8)(end - begin);
	bms.serial(eventValue);
	bms.serial(setTypes);
	bms.serial(total);
	bms.serial(pageValue);
	bms.serial(count);
	for (uint32 i = begin; i < end; ++i)
	{
		CResaleSet &set = *sets[i];
		uint32 setId = set._Id;
		string name = set._Name;
		uint32 price = set._Price;
		string seller = CEntityIdTranslator::getInstance()->getByEntity(set._Owner).toUtf8();
		uint8 type = (uint8)set._Type;
		uint8 mine = set._Owner == _Id ? 1 : 0;
		uint8 image = (uint8)set._Image;
		uint32 expiresIn = (uint32)(set.getCyclesLeft() * CTickEventHandler::getGameTimeStep());
		uint8 nbPieces = (uint8)set._Pieces.size();
		bms.serial(setId);
		bms.serial(name);
		bms.serial(price);
		bms.serial(seller);
		bms.serial(type);
		bms.serial(mine);
		bms.serial(image);
		bms.serial(expiresIn);
		bms.serial(nbPieces);
		for (uint k = 0; k < set._Pieces.size(); ++k)
		{
			uint32 sheet = set._Pieces[k]->getSheetId().asInt();
			uint16 quality = (uint16)set._Pieces[k]->quality();
			uint32 weight = set._Pieces[k]->weight() / 10; // the scale of the inventory database
			uint8 buffs = set._Pieces[k]->buffFlags(); // the HP/Sap/Stamina/Focus bonus icons of the slot
			bms.serial(sheet);
			bms.serial(quality);
			bms.serial(weight);
			bms.serial(buffs);
		}
	}
	msgout.serialBufferWithSize((uint8*)bms.buffer(), bms.length());
	CUnifiedNetwork::getInstance()->send(NLNET::TServiceId(id.getDynamicId()), msgout);
}

//-----------------------------------------------------------------------------
void CCharacter::sendResaleSetPieceInfo(uint32 setId, uint32 pieceIndex, uint32 slotId)
{
	// the slot is one of the trading ones kept for the pieces
	const uint32 index = slotId & CItemInfos::SlotIdIndexBitMask;
	if ((slotId >> CItemInfos::SlotIdIndexBitSize) != (uint32)INVENTORIES::trading
		|| index < (uint32)RESALE_SET::PieceInfoSlotBase || index >= (uint32)(RESALE_SET::PieceInfoSlotBase + RESALE_SET::PieceInfoSlotCount))
	{
		nlwarning("HACK: %s sent BOTCHAT:RESALE_SET_PIECE_INFO for slot %u, refused", _Id.toString().c_str(), slotId);
		reportRefusedClientMessage(_Id);
		return;
	}

	CResaleSet *set = CResaleSets::getInstance()->find(setId);
	if (set == NULL || pieceIndex >= set->_Pieces.size() || set->isExpired() || !CResaleSets::sameMarket(set->_Continent, getCurrentContinent()))
		return;

	sendItemInfos((uint16)slotId, set->_Pieces[pieceIndex]);
}
