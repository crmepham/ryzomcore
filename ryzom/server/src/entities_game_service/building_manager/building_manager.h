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



#ifndef RY_BUILDING_MANAGER_H
#define RY_BUILDING_MANAGER_H

#include "nel/ligo/primitive.h"
#include "building_enums.h"
#include "egs_pd.h"
#include "game_share/timer.h"

class CGuild;
class CCharacter;
class CCreature;
class CStaticItem;
class IBuildingPhysical;
class IRoomInstance;
class CBuildingPhysicalGuild;
class CBuildingPhysicalPlayer;
class IDestination;
struct CBuildingParseData;

static const uint MaxEntryPerLiftPage = 8;


/**
 * Manager for buildings
 * \author Nicolas Brigand
 * \author Nevrax France
 * \date 2004
 */
class CBuildingManager
{
	friend class CBuildingTest;

public:
	///\name Low level/basic features management, interaction with the shard
	//@{
	/// return the singleton instance
	static inline CBuildingManager* getInstance();
	/// init the manager
	static void init();
	/// release the manager
	static void release();
	/// callback for player disconnection
	void playerDisconnects(const CCharacter * user);
	/// callback for GPMS connexion
	void gpmsConnection();
	/// Classic+: the walk-in zones (see tickUpdate in the cpp): called every tick, works once a second
	void tickUpdate();
	//@}

	///\name triggers management
	//@{
	/// a user request a trigger destination list
	void addTriggerRequest( const TDataSetRow & rowId, sint32 triggerId );
	/// fill a player trigger page
	void fillTriggerPage(const NLMISC::CEntityId & eId, uint16 clientSession, bool resetPage );
	/// remove the trigger request of a user and close its window
	void removeTriggerRequest( const TDataSetRow & rowId);
	/// a user left a trigger, remove its request if it is for that trigger
	void leaveTrigger(const TDataSetRow &rowId, sint32 triggerId);
	/// teleport a user through a lift
	void triggerTeleport(CCharacter * user, uint16 index);
	//@}


	///\name rooms / building management
	//@{
	/// remove a guild from the system ( clear its building )
	void removeGuildBuilding( uint32 guildId );
	/// remove a player from the system ( clear its building )
	void removePlayerBuilding( const NLMISC::CEntityId & userId );
	/// register a guild in the system
	void registerGuild( EGSPD::TGuildId guildId, TAIAlias building );
	/// register a player in the system
	void registerPlayer( CCharacter * user );
	/// Classic+: allow the owner of an apartment at every player building (apartment entrance) of the town of 'home'
	void registerApartmentDoors( CCharacter * user, const CBuildingPhysicalPlayer * home );
	/// Classic+: true if both buildings are entrances of the same town (false if one of them belongs to no town)
	bool sameApartmentTown( const CBuildingPhysicalPlayer * a, const CBuildingPhysicalPlayer * b ) const
	{
		const CApartmentTown * town = getApartmentTownOfBuilding( a );
		return town != NULL && town == getApartmentTownOfBuilding( b );
	}
	/// Classic+: the entrances of the town of home stop opening the apartment of user (it moves to another town)
	void unregisterApartmentDoors( CCharacter * user, const CBuildingPhysicalPlayer * home );
	/// get a building destination from its alias.
	IBuildingPhysical* getBuildingPhysicalsByAlias( TAIAlias Alias );
	/// get a building destination from its name.
	IBuildingPhysical* getBuildingPhysicalsByName( const std::string & name );
	/// remove a player from a room
	void removePlayerFromRoom( CCharacter * user );
	/// alocate a new room instance. Fills the room cell passed a sparam and returns a pointer on the instance
	IRoomInstance * allocateRoom( sint32 & cellRet, BUILDING_TYPES::TBuildingType type );
	/// get a room instance from its cell
	IRoomInstance * getRoomInstanceFromCell( sint32 cellId )
	{
		if ( !isRoomCell(cellId ) )
			return NULL;
		uint idx = getRoomIdxFromCell(cellId);
		if ( idx >= _RoomInstances.size() )
			return NULL;
		return _RoomInstances[idx].Ptr;
	}
	/// get the default exit zone of a cell
	uint16 getDefaultExitZone( sint32 cellId );
	/// return true if the param cell is a room cell. ( even values < -2 )
	bool isRoomCell( sint32 cellId )
	{
		return ( cellId <= -2 && ( cellId & 0x00000001) == 0 );
	}
	/// Classic+: if the bot stands in an indoor room of a unique common building (e.g. village task/rite rooms),
	/// sets x and y to that room's outdoor exit door (mm) and returns true; otherwise returns false.
	bool getBotOutdoorPos( TAIAlias botAlias, sint32 & x, sint32 & y ) const;
	/// Classic+: returns the bot's outdoor door position (mm) when it stands in a unique common indoor room,
	/// or its own world position otherwise (for mission compass, map pins, and giver region lookup).
	static void getBotCompassPos( const CCreature & bot, sint32 & x, sint32 & y );
	//@}


	///\name building trade management
	//@{
	/// parse a guild caretaker options. Return the destination
	CBuildingPhysicalGuild * parseGuildCaretaker( const std::string & script );
	/// parse a player caretaker options. Return the destination
	CBuildingPhysicalPlayer * parsePlayerCaretaker( const std::string & script );
	/// build a flat option list
	void buildBuildingTradeList(const NLMISC::CEntityId & userId, uint16 session);
	/// buy a player flat option
	void buyBuildingOption(const NLMISC::CEntityId & userId, uint8 idx);
	void buyBuilding(const NLMISC::CEntityId & userId, TAIAlias alias);
	//@}

private:

	///\name Singleton specifics
	//@{
	/// instance of the singleton
	static CBuildingManager * _Instance;
	/// ctor
	CBuildingManager() : _VirtualLastSecond(0) {}
	/// dtor
	~CBuildingManager(){}
	//@}
	
	/// a teleport trigger structure
	struct CTrigger
	{
		/// the entry destinations
		std::vector< IDestination* >	Destinations;
		/// true if auto teleportation
		bool							AutoTeleport;
	};

	/// Classic+: a walk-in zone, a trigger that needs no PACS trigger shape: a circle outdoors (see tickUpdate)
	struct CVirtualZone
	{
		sint32	TriggerId;
		sint32	X;			// mm
		sint32	Y;			// mm
		sint64	Radius2;	// mm squared
	};
	std::vector<CVirtualZone>		_VirtualZones;
	/// the walk-in zone each player is in (the request is open until he leaves it)
	std::map<TDataSetRow, sint32>	_VirtualIn;
	uint32							_VirtualLastSecond;

	/// an entry of a user request for infos concernig a trigger
	struct CTriggerRequestEntry
	{
		/// destination of the choice entry
		IDestination*					Destination;
		/// owner of the entry ( example : in destination "My Dest", guild number X )
		uint16							OwnerIndex;
	};

	/// a user request for infos concernig a trigger
	struct CTriggerRequest
	{
		CTriggerRequest()
		{
			Timer = NULL;
			TriggerId = 0;
			EnterX = 0;
			EnterY = 0;
		}
		// clang-format off
		uint8								Page;
		uint16								Session;
		std::vector<CTriggerRequestEntry>	Entries;
		CTimer*								Timer;
		/// the trigger the request was opened for
		sint32								TriggerId;
		/// where the user entered the trigger (mm), the request is only valid near it
		sint32								EnterX;
		sint32								EnterY;
		// clang-format on
	};

	///\name structs and members used during parsing only
	//@{
	// parse all building templates
	bool parseBuildingTemplates( const NLLIGO::IPrimitive* prim, CBuildingParseData & parseData );
	/// parse triggers to uninstanciated destinations
	bool parseTriggers( const NLLIGO::IPrimitive* prim, CBuildingParseData & parseData );
	/// parse "physical building" (see building_template.h for a description
	bool parsePhysicalBuildings( const NLLIGO::IPrimitive* prim, CBuildingParseData & parseData );
	/// parse a tp destination ( uninstanciate destinations )
	IDestination * parseTeleportDestination( const NLLIGO::IPrimitive* prim );
	//@}

	/// Classic+: a town of a nation, sold as one apartment sheet in the BUILDING TRADE window of the caretakers of the nation
	struct CApartmentTown
	{
		NLMISC::CSheetId								Sheet;
		/// the caretaker buildings of the town, the first is the canonical one (where the apartment goes when the bot is elsewhere)
		std::vector<CBuildingPhysicalPlayer *>			Buildings;
	};
	std::vector<CApartmentTown>		_ApartmentTowns;
	/// the town of an apartment sheet (NULL if the sheet is not a town)
	const CApartmentTown * getApartmentTown( const NLMISC::CSheetId & sheet ) const;
	/// the town that has this building among its caretaker buildings (NULL if none)
	const CApartmentTown * getApartmentTownOfBuilding( const CBuildingPhysicalPlayer * building ) const;

	/// buy the apartment sold by this bot (a caretaker, 'sheet' is the entry of the trade list): all the checks, the money,
	/// a new apartment, or the move of the apartment of the nation to another town. Return true if bought.
	bool buyPlayerBuilding( CCharacter * user, CCreature * bot, const CStaticItem * form, const NLMISC::CSheetId & sheet );

	/// reallocate the room container
	void reallocRooms();


	/// return a room index from a cell values
	uint getRoomIdxFromCell( sint32 cell )
	{
		return uint(  ( -(cell+2) ) >> 1);
	}
	/// return a room cell from a room idx
	sint32 getRoomCellFromIdx( uint idx )
	{
		return ( -2 - sint32( idx << 1 ) );
	}
	
	/// container of triggers
	CHashMap< sint,CTrigger >	_Triggers;

	/// trigger requests of the players
	typedef CHashMap< TDataSetRow , CTriggerRequest , TDataSetRow::CHashCode > TTriggerRequestCont;
	TTriggerRequestCont		_TriggerRequests;

	/// delete the timeout of a trigger request and erase the request
	void eraseTriggerRequest(TTriggerRequestCont::iterator it);

	/// physical buildings by Alias
	std::map<TAIAlias,IBuildingPhysical*> _BuildingPhysicals;

	/// physical buildings by name
	std::map<std::string,IBuildingPhysical*> _BuildingPhysicalsName;

	/// room instances
	struct CRoomInstanceEntry
	{
		uint32			NextFreeId;
		IRoomInstance*	Ptr;
	};
	std::vector< CRoomInstanceEntry > _RoomInstances;

	/// sheet id of the player building
	NLMISC::CSheetId		_PlayerBuildingSheet;
	/// sheet id of the guild building
	NLMISC::CSheetId		_GuildBuildingSheet;
	/// sheet ids of the rolemasters trade options
//	std::vector< NLMISC::CSheetId > _RoleMasterSheets;
	/// id of the first free building
	uint32					_FirstFreeRoomId;
	///allocation step in the building container
	uint32					_RoomAllocStep;

	/// copied bots in room instances, sorted by alias
	std::multimap<TAIAlias,TDataSetRow> _CopiedBots;

	/// Classic+: derive outdoor door positions for bots standing in single-instance common indoor rooms
	void buildBotOutdoorPositions();
	/// Classic+: indoor room bot alias -> outdoor exit door position (x, y in mm)
	std::map<TAIAlias, std::pair<sint32, sint32> > _BotOutdoorPos;

	/// Classic+: load the outdoor positions of the PACS teleport triggers (trigger id -> positions in m)
	void loadTriggerPositions( std::map<uint32, std::vector<std::pair<float, float> > > & triggerPos );
	/// Classic+: (physical building, room index) -> ids of the outdoor triggers whose destination is that room
	std::map<std::pair<const IBuildingPhysical *, uint>, std::vector<uint32> > _RoomEntranceTriggers;
};

class CTriggerRequestTimoutEvent : public CTimerEvent
{
	NL_INSTANCE_COUNTER_DECL(CTriggerRequestTimoutEvent);
public:

	CTriggerRequestTimoutEvent( const TDataSetRow & userRow )
		:_UserRow( userRow ){}
	
	void timerCallback(CTimer* owner) NL_OVERRIDE
	{
		H_AUTO(CTriggerRequestTimoutEvent);

		CBuildingManager::getInstance()->removeTriggerRequest( _UserRow );
	}
	
private:
	TDataSetRow _UserRow;
	
};

//----------------------------------------------------------------------------
inline CBuildingManager* CBuildingManager::getInstance()
{
	nlassert( _Instance );
	return _Instance;
}

#endif // RY_BUILDING_MANAGER_H

/* End of building_manager.h */


