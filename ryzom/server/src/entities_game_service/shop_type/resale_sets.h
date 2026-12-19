// Classic+ resale sets: a set of jewels or armour pieces put on sale as ONE resale entry.
// The store is separate from the one of the single items (CDynamicItems): its own file, its own limits.

#ifndef RYZOM_RESALE_SETS_H
#define RYZOM_RESALE_SETS_H

#include "nel/misc/types_nl.h"
#include "nel/misc/entity_id.h"
#include "nel/misc/smart_ptr.h"

#include "game_share/continent.h"
#include "game_share/backup_service_interface.h"
#include "game_share/resale_set_rules.h"

#include "game_item_manager/game_item.h"

#include <vector>
#include <string>

class CCharacter;
class CMerchant;
class IShopUnit;

/**
 * A resale set: pieces that are sold together for one price
 */
class CResaleSet : public NLMISC::CRefCount
{
public:
	// persistence: void store(CPersistentDataRecord &pdr) const; void apply(CPersistentDataRecord &pdr);
	DECLARE_PERSISTENCE_METHODS

	CResaleSet();
	~CResaleSet();

	uint32					_Id;
	NLMISC::CEntityId		_Owner;
	CONTINENT::TContinent	_Continent;
	uint32					_Type;		// RESALE_SET::TType
	std::string				_Name;		// UTF-8
	uint32					_Image;		// index of the piece shown as the image of the set
	uint32					_Price;
	NLMISC::TGameCycle		_StartCycle;
	std::vector<CGameItemPtr>	_Pieces;

	// not saved
	bool					_ReturnQueued;	// the offline command that gives the pieces back was sent
	std::vector<const IShopUnit *>	_Units;	// the dynamic shop unit of each piece (a merchant lists the set when it lists all of them)

	/// the dynamic shop units of the pieces (computed once)
	const std::vector<const IShopUnit *> &getUnits();
	/// true when the time on sale is over
	bool isExpired() const;
	/// game cycles left on sale
	NLMISC::TGameCycle getCyclesLeft() const;
};
typedef NLMISC::CSmartPtr<CResaleSet> TResaleSetPtr;


/**
 * The store of the resale sets
 */
class CResaleSets
{
public:
	DECLARE_PERSISTENCE_METHODS

	static CResaleSets * getInstance();

	/// load the save file
	void init();
	bool isInit() const { return _InitOk; }

	/// write the save file
	void saveAll();

	/// expiry of the sets, one a tick
	void tickUpdate();

	/// the set of that id, NULL when there is none
	CResaleSet * find( uint32 id );

	/// number of sets of a character on sale
	/// sets of that owner on sale, of one type (RESALE_SET::TType)
	uint32 countOfOwner( const NLMISC::CEntityId &owner, uint32 type ) const;

	/// adds a set (its pieces now belong to the store), gives it its id, saves the store
	void add( TResaleSetPtr set );

	/// removes a set from the store (its remaining pieces are deleted), saves the store
	void remove( uint32 id );

	/// the sets a merchant lists to a character, in the order they are listed (the owner's sets first)
	void getListFor( CCharacter &character, CMerchant &merchant, std::vector<TResaleSetPtr> &sets );

	/// the set types a merchant trades (bit 1 << RESALE_SET::TType): the kinds of set pieces in its own stock
	/// (a jewel merchant the jewel sets, a light armour merchant the light armour sets...)
	static uint8 setTypesOf( CMerchant &merchant );

	/// gives the pieces of an expired set back to its owner (online), removes the set when all went back
	void returnToOwner( uint32 id, CCharacter &owner );

	/// same market (the resale markets of the single items)
	static bool sameMarket( CONTINENT::TContinent a, CONTINENT::TContinent b );

	/// the dynamic shop unit of an item, 0 when no shop sells it as a resale item
	static const IShopUnit * getShopUnitOfItem( const CGameItemPtr &item );

	/// the type of set (RESALE_SET::TType) is not checked here, only the item type
	static ITEM_TYPE::TItemType getItemType( const CGameItemPtr &item );

	/// callback of the backup service
	void fileAvailable( const CFileDescription& fileDescription, NLMISC::IStream& dataStream );

private:
	CResaleSets();

	void getFileName( std::string &fileName ) const;

	static CResaleSets *		_Instance;

	std::vector<TResaleSetPtr>	_Sets;
	uint32						_NextId;
	uint32						_NextToCheck;
	bool						_InitOk;
};

#endif // RYZOM_RESALE_SETS_H
