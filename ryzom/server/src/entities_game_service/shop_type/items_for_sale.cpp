// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2010  Winch Gate Property Limited
//
// This source file has been modified by the following contributors:
// Copyright (C) 2019  Jan BOON (Kaetemi) <jan.boon@kaetemi.be>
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

#include "player_manager/character.h"
#include "player_manager/player_manager.h"
#include "player_manager/player.h"
#include "shop_type/shop_type_manager.h"
#include "shop_type/items_for_sale.h"
#include "dynamic_items.h"
#include "offline_character_command.h"
#include "player_manager/player_room.h"
#include "egs_sheets/egs_sheets.h"
#include "server_share/log_item_gen.h"
#include "game_share/shard_names.h"
#include "nel/misc/eid_translator.h"

using namespace NLMISC;
using namespace std;


#define PERSISTENT_TOKEN_FAMILY RyzomTokenFamily


NL_INSTANCE_COUNTER_IMPL(CItemsForSale);

//-----------------------------------------------------------------------------
bool CItemsForSale::addItemForSale( uint32 price, uint32 retirePrice, CGameItemPtr item, uint32 quantity )
{
#ifdef NL_DEBUG
	nlassert( _Character != 0 );
	nlassert( item != NULL );
//	nlassert( item->parent() == 0 );
	nlassert( item->getInventory() == 0 );
#endif
	if( _Character->getCurrentContinent() == CONTINENT::UNKNOWN )
	{
		nlwarning("<CItemsForSale::addItemForSale> Character %s is on unknown continent", _Character->getId().toString().c_str() );
		return false;
	}

	if( _ItemsForSale.size() >= NBMaxItemYoursSellDisplay )
	{
		return false;
	}

	if( item != 0 )
	{
		// TODO : check if this 'detach' is needed
//		item->detachFromParent();

		CSmartPtr< IItemTrade > ptr = new CItemForSale();
		ptr->itemForSale( price, retirePrice, item, quantity, _Character->getId(), _Character->getCurrentContinent(), _NextIdentifier++ );
		if( CDynamicItems::getInstance()->addDynamicItemForSell( ptr ) )
		{
			_ItemsForSale.push_back( ptr );
			return true;
		}
		// for prevent delete item if it can' be solded
		ptr->setItemPtr( 0 );
	}
	return false;
}

//-----------------------------------------------------------------------------
NLMISC::CSmartPtr< IItemTrade > CItemsForSale::removeItem( uint32 identifier, uint32 quantity, bool sellOffline )
{
	for( uint32 index = 0; index < _ItemsForSale.size(); ++index )
	{
		if( _ItemsForSale[ index ]->getIdentifier() == identifier )
		{
			if( sellOffline )
				_ItemsForSale[ index ]->removeQuantity( quantity );
			if( _ItemsForSale[ index ]->getQuantity() == 0 )
			{
				NLMISC::CSmartPtr< IItemTrade > itemTrade = _ItemsForSale[ index ];
				_ItemsForSale[ index ] = _ItemsForSale.back();
				_ItemsForSale.pop_back();
				return itemTrade;
			}
			else
			{
				return _ItemsForSale[ index ];
			}
		}
	}
	return 0;
}

//-----------------------------------------------------------------------------
void CItemsForSale::serial(NLMISC::IStream &f)
{
	// YOYO: we should not be here. OLD serial was very buggy.
	// AlainS ensure me this code is no more called (no write, use PDS instead, and old version
	// on read don't have ItemsForSale)
	nlstop;
}

//-----------------------------------------------------------------------------
void CItemsForSale::checkSellStore( CEntityId charId )
{
	TLogContext_Item_CheckSaleStore itemStoreContext(charId);
	std::vector< TItemTradePtr > itemsForSaleOfCharacter;
	std::vector< TItemTradePtr > itemsOfCharacterMustBeRemoved;
	CDynamicItems::getInstance()->getItemsOfCharacter( charId, itemsForSaleOfCharacter );

	uint32 inSell = 0;
	// check for missing item in sell store
	for( uint32 i = 0; i < _ItemsForSale.size(); ++i )
	{
		bool mustBeAdded = true;
		for( uint32 j = 0; j < itemsForSaleOfCharacter.size(); ++j )
		{
			if( _ItemsForSale[ i ]->getIdentifier() == itemsForSaleOfCharacter[ j ]->getIdentifier() )
			{
				++inSell;
				mustBeAdded = false;
				
				IItemTrade * loadedItemTrade = _ItemsForSale[ i ];
				_ItemsForSale[ i ] = itemsForSaleOfCharacter[ j ];
				continue;
			}
		}
		if( mustBeAdded )
		{
			if( _ItemsForSale[ i ]->getQuantity() > 0 )
			{
				// item missing
				CDynamicItems::getInstance()->addDynamicItemForSell( _ItemsForSale[ i ] );
				++inSell;
			}
			else
			{
				// item have zero quantity due to a previous bug, must be removed from player sell
				itemsOfCharacterMustBeRemoved.push_back( _ItemsForSale[ i ] );
			}
		}
	}

	// remove item for sell with zero quantity (due to previous bug when item reach maximum sale date with character is offline)
	for( uint32 i = 0; i < itemsOfCharacterMustBeRemoved.size(); ++i )
	{
		removeItem( itemsOfCharacterMustBeRemoved[ i ]->getIdentifier(), 0, false );
	}
	itemsOfCharacterMustBeRemoved.clear();

	// if item in sell for character is the same than CDynamicItems, all is synchronized
	if( inSell == itemsForSaleOfCharacter.size() )
		return;

	// not synchronized, some item of character are in sell in CDynamicItems but not in character, remove it
	for( uint32 i = 0; i < itemsForSaleOfCharacter.size(); ++i )
	{
		bool mustBeRemoved = true;
		for( uint32 j = 0; j < _ItemsForSale.size(); ++j )
		{
			if( _ItemsForSale[ j ]->getIdentifier() == itemsForSaleOfCharacter[ i ]->getIdentifier() )
			{
				mustBeRemoved = false;
				continue;
			}
		}
		if( mustBeRemoved )
		{
			// remove item from sell store
			CDynamicItems::getInstance()->removeDynamicItemForSell( itemsForSaleOfCharacter[ i ] );
		}		
	}

	for( uint32 i = 0; i < _Character->getItemInShop().getContent().size(); ++i )
	{
		CCharacter *pChar = PlayerManager.getChar(charId);
		if (pChar != NULL)
		{
			const TItemTradePtr pITP = pChar->getItemInShop().getContent()[i];
			if (pITP->getOwner() != charId)
			{
				nlwarning("save corrupted : split or merge account badly done !");
			}
		}
	}
}

//-----------------------------------------------------------------------------
uint32 CItemsForSale::getNbItemsForSaleOnContinent(CONTINENT::TContinent continent) const
{
	if (continent == CONTINENT::UNKNOWN)
		return 0;

	uint32 nbItems = 0;
	for (uint i = 0; i < _ItemsForSale.size(); i++)
	{
		TItemTradePtr ptr = _ItemsForSale[i];
		if ( ptr.isNull() )
			continue;

		if (ptr->getContinent() == continent)
			nbItems++;
	}

	return nbItems;
}

//-----------------------------------------------------------------------------
std::vector<TItemTradePtr> CItemsForSale::removeItemsOnContinent(CONTINENT::TContinent continent)
{
	vector<TItemTradePtr> removedItems;

	if (continent == CONTINENT::UNKNOWN)
		return removedItems;

	uint i = 0;
	while (i < _ItemsForSale.size())
	{
		TItemTradePtr ptr = _ItemsForSale[i];
		if ( ptr.isNull() )
			continue;

		if (ptr->getContinent() == continent)
		{
			removedItems.push_back( _ItemsForSale[i] );
			_ItemsForSale[i] = _ItemsForSale.back();
			_ItemsForSale.pop_back();
		}
		else
		{
			i++;
		}
	}

	return removedItems;
}


//-----------------------------------------------------------------------------
// Commands
//-----------------------------------------------------------------------------

NLMISC_COMMAND(nbItemsForSale, "get the number of items for sale of a player", "<eid> <continent = all/FYROS/FYROS_NEWBIE/...>")
{
	if (args.size() != 2)
		return false;

	CEntityId eid(args[0]);
	CCharacter * c = PlayerManager.getChar( eid );
	if ( !c )
	{
		log.displayNL("Unknown player '%s' (%s)", eid.toString().c_str(), args[0].c_str());
		return false;
	}

	const string & contName = args[1];
	uint32 nbItems;
	if (contName == "all")
	{
		for (uint i = 0; i < CONTINENT::NB_CONTINENTS; i++)
		{
			CONTINENT::TContinent continent = CONTINENT::TContinent(i);
			nbItems = c->getItemInShop().getNbItemsForSaleOnContinent(continent);
			if (nbItems == 0)
				continue;

			log.displayNL("Player %s: %u items for sale on continent %s",
				eid.toString().c_str(), nbItems, CONTINENT::toString(continent).c_str()
				);
		}

		nbItems = c->getItemInShop().getNbItemInShopStore();
		log.displayNL("Player %s: total of %u items for sale", eid.toString().c_str(), nbItems);
	}
	else
	{
		nbItems = c->getItemInShop().getNbItemsForSaleOnContinent( CONTINENT::toContinent(contName) );
		log.displayNL("Player %s: %u items for sale on continent %s", eid.toString().c_str(), nbItems, contName.c_str());
	}

	return true;
}

//-----------------------------------------------------------------------------
NLMISC_COMMAND(deleteItemsForSale, "delete items for sale of a player on the given continent", "<eid> <continent = FYROS/FYROS_NEWBIE/...>")
{
	if (args.size() != 2)
		return false;

	CEntityId eid(args[0]);
	CCharacter * c = PlayerManager.getChar( eid );
	if ( !c )
	{
		log.displayNL("Unknown player '%s' (%s)", eid.toString().c_str(), args[0].c_str());
		return false;
	}

	const string & contName = args[1];
	uint32 nbItems;

	CONTINENT::TContinent continent = CONTINENT::toContinent(contName);
	nbItems = c->getItemInShop().getNbItemsForSaleOnContinent(continent);
	if (nbItems == 0)
	{
		log.displayNL("Player %s: no item for sale on continent %s", eid.toString().c_str(), contName.c_str());
		return true;
	}

	vector<TItemTradePtr> removedItems = const_cast<CItemsForSale &>( c->getItemInShop() ).removeItemsOnContinent(continent);
	for (uint i = 0; i < removedItems.size(); i++)
	{
		TItemTradePtr & item = removedItems[i];
		log.displayNL("Player %s: deleted '%s': quantity=%u, quality=%u, level=%u, wanted price=%u, retire price=%u",
			eid.toString().c_str(),
			item->getSheetId().toString().c_str(),
			item->getQuantity(),
			item->getQuality(),
			item->getLevel(),
			item->getPriceInfo().getAmount(),
			item->getRetirePrice()
			);
		CDynamicItems::getInstance()->removeDynamicItemForSell( item );
	}

	log.displayNL("Player %s: deleted %u items for sale on continent %s", eid.toString().c_str(), nbItems, contName.c_str());

	return true;
}



//-----------------------------------------------------------------------------
// buyAllResale: a character buys every player resale listing (admin tool to inject money into the economy)
//-----------------------------------------------------------------------------
extern NLMISC::CVariable<uint32> FixedSessionId;

namespace
{
	// a listing the command is allowed to buy, and the figures that go with it
	struct TResaleListing
	{
		TItemTradePtr	Trade;
		uint32			UnitPrice;
		uint32			Quantity;
	};

	string resaleSellerName(const CEntityId &eid)
	{
		const ucstring &name = CEntityIdTranslator::getInstance()->getByEntity(eid);
		return name.empty() ? eid.toString() : name.toUtf8();
	}

	// resolve an argument that is an eid or a character name
	CEntityId resaleResolveCharacter(const string &arg)
	{
		CEntityId eid;
		eid.fromString(arg.c_str());
		if (eid != CEntityId::Unknown)
			return eid;
		return CEntityIdTranslator::getInstance()->getByEntity(CShardNames::getInstance().makeFullNameFromRelative(TSessionId(FixedSessionId.get()), arg));
	}

	// put a bought item in the bag, or in the apartment room when the buyer stands in it and the bag is full
	bool resaleAddToInventory(CCharacter &buyer, CGameItemPtr &item, bool &roomChecked, bool &roomUsable)
	{
		if (buyer.addItemToInventory(INVENTORIES::bag, item))
			return true;
		if (!roomChecked)
		{
			roomChecked = true;
			roomUsable = buyer.getRoomInterface().isValid() && buyer.getRoomInterface().canUseInventory(&buyer, &buyer);
		}
		return roomUsable && buyer.addItemToInventory(INVENTORIES::player_room, item);
	}
}

NLMISC_COMMAND(buyAllResale, "make a character buy every player resale listing (dry run unless execute=1)", "<buyer eid or name> [execute=0|1] [continent=all|<CONTINENT name>] [skip=<name,name,...>]")
{
	if (args.size() < 1)
		return false;

	bool execute = false;
	bool allContinents = true;
	CONTINENT::TContinent onlyContinent = CONTINENT::UNKNOWN;
	set<CEntityId> skipped;

	for (uint a = 1; a < args.size(); ++a)
	{
		const string &arg = args[a];
		const string::size_type eq = arg.find('=');
		if (eq == string::npos)
		{
			log.displayNL("Unknown argument '%s'", arg.c_str());
			return false;
		}
		const string key = toLower(arg.substr(0, eq));
		const string value = arg.substr(eq + 1);
		if (key == "execute")
		{
			execute = (value == "1");
			if (value != "0" && value != "1")
			{
				log.displayNL("execute must be 0 or 1");
				return false;
			}
		}
		else if (key == "continent")
		{
			if (toLower(value) != "all")
			{
				onlyContinent = CONTINENT::toContinent(value);
				if (onlyContinent == CONTINENT::UNKNOWN)
				{
					log.displayNL("Unknown continent '%s'", value.c_str());
					return false;
				}
				allContinents = false;
			}
		}
		else if (key == "skip")
		{
			vector<string> names;
			explode(value, string(","), names, true);
			for (uint n = 0; n < names.size(); ++n)
			{
				const CEntityId id = resaleResolveCharacter(names[n]);
				if (id == CEntityId::Unknown)
					log.displayNL("Warning: skip name '%s' is not a known character, ignored", names[n].c_str());
				else
					skipped.insert(id);
			}
		}
		else
		{
			log.displayNL("Unknown argument '%s'", arg.c_str());
			return false;
		}
	}

	const CEntityId buyerId = resaleResolveCharacter(args[0]);
	CCharacter *buyer = (buyerId == CEntityId::Unknown) ? NULL : PlayerManager.getChar(buyerId);
	if (buyer == NULL)
	{
		log.displayNL("Unknown or offline buyer '%s'", args[0].c_str());
		return false;
	}

	// snapshot of the listings that may be bought
	vector<TItemTradePtr> all;
	CDynamicItems::getInstance()->getAllItems(all);

	vector<TResaleListing> listings;
	uint nbSkippedOwner = 0, nbSkippedOther = 0, nbNotResale = 0;
	for (uint i = 0; i < all.size(); ++i)
	{
		const TItemTradePtr &trade = all[i];
		if (trade.isNull() || trade->getItemPtr() == NULL)
			continue;
		if (trade->getOwner() == buyerId || skipped.find(trade->getOwner()) != skipped.end())
		{
			++nbSkippedOwner;
			continue;
		}
		if (!allContinents && trade->getContinent() != onlyContinent)
			continue;
		if (!trade->isAvailable(1) || trade->getGameCycleLeft() == 0 || trade->getQuantity() == 0
			|| trade->getPriceInfo().getCurrency().getValue() != RYMSG::TTradeCurrency::tc_dappers)
		{
			++nbSkippedOther;
			continue;
		}
		const CStaticItem *form = CSheets::getForm(trade->getSheetId());
		if (form == NULL)
		{
			++nbSkippedOther;
			continue;
		}
		if (form->Family == ITEMFAMILY::PET_ANIMAL_TICKET || form->Family == ITEMFAMILY::COSMETIC || form->Family == ITEMFAMILY::SERVICE)
		{
			++nbNotResale;
			log.displayNL("Not a resale good, ignored: %s from %s", trade->getSheetId().toString().c_str(), resaleSellerName(trade->getOwner()).c_str());
			continue;
		}
		TResaleListing l;
		l.Trade = trade;
		l.UnitPrice = (uint32)trade->getPriceInfo().getAmount();
		l.Quantity = trade->getQuantity();
		listings.push_back(l);
	}

	uint64 totalUnits = 0, totalCost = 0;
	set<CEntityId> sellers;
	map<CONTINENT::TContinent, pair<uint32, uint64> > perContinent; // listings, cost
	for (uint i = 0; i < listings.size(); ++i)
	{
		const uint64 cost = (uint64)listings[i].UnitPrice * listings[i].Quantity;
		totalUnits += listings[i].Quantity;
		totalCost += cost;
		sellers.insert(listings[i].Trade->getOwner());
		pair<uint32, uint64> &c = perContinent[listings[i].Trade->getContinent()];
		++c.first;
		c.second += cost;
	}

	const uint64 money = buyer->getMoney();
	const string buyerName = resaleSellerName(buyerId);

	if (!execute)
	{
		log.displayNL("buyAllResale DRY RUN for %s (%s)", buyerName.c_str(), buyerId.toString().c_str());
		log.displayNL("Listings: %u, units: %" NL_I64 "u, total cost: %" NL_I64 "u dappers, distinct sellers: %u",
			(uint)listings.size(), totalUnits, totalCost, (uint)sellers.size());
		log.displayNL("Left out: %u of the buyer or skipped sellers, %u unavailable or expired, %u not resale goods",
			nbSkippedOwner, nbSkippedOther, nbNotResale);
		for (map<CONTINENT::TContinent, pair<uint32, uint64> >::const_iterator it = perContinent.begin(); it != perContinent.end(); ++it)
			log.displayNL("  continent %s: %u listings, %" NL_I64 "u dappers", CONTINENT::toString(it->first).c_str(), it->second.first, it->second.second);
		log.displayNL("Buyer money: %" NL_I64 "u dappers, %s (%s%" NL_I64 "u)", money, (money >= totalCost) ? "sufficient" : "NOT sufficient",
			(money >= totalCost) ? "spare " : "short by ", (money >= totalCost) ? money - totalCost : totalCost - money);

		vector<uint> order;
		for (uint i = 0; i < listings.size(); ++i)
			order.push_back(i);
		const uint nbTop = min((uint)order.size(), (uint)10);
		partial_sort(order.begin(), order.begin() + nbTop, order.end(), [&](uint x, uint y)
			{ return (uint64)listings[x].UnitPrice * listings[x].Quantity > (uint64)listings[y].UnitPrice * listings[y].Quantity; });
		log.displayNL("Most expensive listings:");
		for (uint t = 0; t < nbTop; ++t)
		{
			const TResaleListing &l = listings[order[t]];
			log.displayNL("  %s q%u x%u at %u each (%" NL_I64 "u), seller %s (%s)", l.Trade->getSheetId().toString().c_str(), l.Trade->getLevel(),
				l.Quantity, l.UnitPrice, (uint64)l.UnitPrice * l.Quantity, resaleSellerName(l.Trade->getOwner()).c_str(), l.Trade->getOwner().toString().c_str());
		}
		log.displayNL("Nothing was changed. Run again with execute=1 to buy.");
		return true;
	}

	// ---- execute
	TLogContext_Item_BuyItem logContext(buyerId);
	nlinfo("buyAllResale: %s (%s) starts buying %u listings, %" NL_I64 "u dappers, money %" NL_I64 "u",
		buyerName.c_str(), buyerId.toString().c_str(), (uint)listings.size(), totalCost, money);

	uint nbBoughtListings = 0;
	uint64 nbBoughtUnits = 0, spent = 0;
	set<CEntityId> paidSellers;
	string stopReason;
	bool roomChecked = false, roomUsable = false;
	uint next = 0;

	for (; next < listings.size(); ++next)
	{
		TItemTradePtr trade = listings[next].Trade;
		const uint32 unitPrice = listings[next].UnitPrice;
		const CEntityId owner = trade->getOwner();
		const CSheetId sheet = trade->getSheetId();
		const CStaticItem *form = CSheets::getForm(sheet);

		// the listing may have been bought, withdrawn or changed since the snapshot
		if (form == NULL || trade->getItemPtr() == NULL || !trade->isAvailable(listings[next].Quantity)
			|| (uint32)trade->getPriceInfo().getAmount() != unitPrice)
		{
			log.displayNL("Listing of %s by %s changed since the snapshot, skipped", sheet.toString().c_str(), resaleSellerName(owner).c_str());
			continue;
		}

		const uint32 quantity = trade->getQuantity();
		uint32 remaining = quantity;
		bool removedFromStore = false;
		bool anyBought = false;
		while (remaining > 0)
		{
			// check for enough money for this stack (in 64 bits)
			CGameItemPtr item = trade->getItemPtr()->getItemCopy();
			nlassert(item != NULL);
			const uint stackSize = min(item->getMaxStackSize(), remaining);
			if ((uint64)unitPrice * stackSize > buyer->getMoney())
			{
				item.deleteItem();
				stopReason = "not enough money";
				break;
			}

			item->setTotalSaleCycle(item->getTotalSaleCycle() + CTickEventHandler::getGameCycle() - trade->getStartSaleCycle());
			item->setStackSize(stackSize);

			if (!removedFromStore)
			{
				// leaves the whole listing out of the store (the first call does it, the others are no-ops)
				for (uint32 u = 0; u < quantity; ++u)
					CDynamicItems::getInstance()->removeDynamicItemForSell(trade);
				removedFromStore = true;
			}

			const uint32 itemQuality = trade->getLevel();
			if (!resaleAddToInventory(*buyer, item, roomChecked, roomUsable))
			{
				item.deleteItem();
				stopReason = "inventory full";
				break;
			}

			buyer->spendMoney((uint64)unitPrice * stackSize);
			spent += (uint64)unitPrice * stackSize;
			nbBoughtUnits += stackSize;
			remaining -= stackSize;
			anyBought = true;
			paidSellers.insert(owner);

			string command;
			CSoldItem::makeStringCommande(command, owner, sheet, stackSize, unitPrice, trade->getRetirePrice(), trade->getIdentifier(), buyerId);
			COfflineCharacterCommand::getInstance()->addOfflineCommand(command);

			nlinfo("buyAllResale: %s bought %s q%u x%u at %u each (%" NL_I64 "u) from %s (%s)", buyerName.c_str(), sheet.toString().c_str(),
				itemQuality, stackSize, unitPrice, (uint64)unitPrice * stackSize, resaleSellerName(owner).c_str(), owner.toString().c_str());
		}

		if (remaining == 0)
			++nbBoughtListings;
		else if (removedFromStore)
		{
			// put the unbought rest back in the store, as buyItem does when the item does not fit
			// (the quantity is not raised: unlike a purchase of a part, the store never lowered it)
			if (anyBought)
				trade->removeQuantity(quantity - remaining);
			CDynamicItems::getInstance()->addDynamicItemForSell(trade);
		}

		if (!stopReason.empty())
			break; // this listing counts as left
	}

	// listings not bought: the current one (when put back) and the following ones
	const uint nbLeft = (uint)listings.size() - next;
	log.displayNL("buyAllResale done for %s: %u listings bought (%" NL_I64 "u units), %" NL_I64 "u dappers spent, %u sellers paid, buyer money now %" NL_I64 "u",
		buyerName.c_str(), nbBoughtListings, nbBoughtUnits, spent, (uint)paidSellers.size(), buyer->getMoney());
	if (!stopReason.empty())
		log.displayNL("Stopped: %s, %u listings left%s", stopReason.c_str(), nbLeft, (stopReason == "inventory full") ? ". Empty the bags and run again." : "");
	nlinfo("buyAllResale summary: %s bought %u listings, %" NL_I64 "u units, spent %" NL_I64 "u, sellers paid %u, stopped: %s",
		buyerName.c_str(), nbBoughtListings, nbBoughtUnits, spent, (uint)paidSellers.size(), stopReason.empty() ? "no, all done" : stopReason.c_str());
	return true;
}


//-----------------------------------------------------------------------------
// Persistent data for CItemsForSale
//-----------------------------------------------------------------------------

#define PERSISTENT_CLASS CItemsForSale

#define PERSISTENT_DATA\
	PROP( uint32, _NextIdentifier)\
	LSTRUCT_VECT(\
		_ItemsForSale,\
		VECT_LOGIC(_ItemsForSale),\
		((CItemForSale*)&*(_ItemsForSale[ i ]))->store(pdr),\
		{\
			_ItemsForSale.push_back(new CItemForSale); \
			((CItemForSale*)&*_ItemsForSale.back())->apply(pdr);\
		}\
	)\
	
//#pragma message( PERSISTENT_GENERATION_MESSAGE )
#include "game_share/persistent_data_template.h"

