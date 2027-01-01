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
#include "nel/misc/algo.h"
#include "nel/misc/vector_2d.h"
#include "nel/net/service.h"
#include "server_share/log_item_gen.h"
#include "server_share/r2_variables.h"

#include "building_manager/building_manager.h"
#include "player_manager/character.h"
#include "player_manager/player_manager.h"
#include "player_manager/player.h"
#include "zone_manager.h"
#include "mission_manager/mission_parser.h"
#include "creature_manager/creature_manager.h"
#include "guild_manager/fame_manager.h"
#include "primitives_parser.h"
#include "building_template.h"
#include "building_manager/building_physical.h"
#include "destination.h"
#include "building_manager/room_instance.h"
#include "server_share/light_ig_loader.h"
#include "nel/pacs/u_move_container.h"
#include "nel/pacs/u_primitive_block.h"
#include "nel/pacs/u_move_primitive.h"
#include "nel/georges/u_form_loader.h"
#include "nel/georges/u_form.h"
#include "nel/georges/u_form_elm.h"
#include "player_manager/player_room.h"
#include "guild_manager/guild_manager.h"
#include "guild_manager/guild.h"
#include "guild_manager/guild_member_module.h"

#include "egs_sheets/egs_sheets.h"

#include "outpost_manager/outpost_building.h"

extern CGenericXmlMsgHeaderManager GenericMsgManager;

CBuildingManager * CBuildingManager::_Instance = NULL;
extern bool GPMSIsUp;

using namespace std;
using namespace NLMISC;
using namespace NLNET;
using namespace NLLIGO;

NL_INSTANCE_COUNTER_IMPL(CTriggerRequestTimoutEvent);

// How far a user may be from where he entered a lift trigger when he uses it. The largest lift trigger
// in the shipped data is a 4.14 by 3.11 m box, 5.2 m from corner to corner.
static const double s_MaxTriggerDistSquare = 8.0 * 8.0;

/// a player entered in a lift
void cbLiftIn( NLNET::CMessage& msgin, const std::string &serviceName, NLNET::TServiceId serviceId )
{
	sint32 triggerId;
	TDataSetRow rowId;
	msgin.serial(triggerId);
	msgin.serial(rowId);

	CBuildingManager::getInstance()->addTriggerRequest( rowId, triggerId );
}
/// a player left a lift
void cbLiftOut( NLNET::CMessage& msgin, const std::string &serviceName, NLNET::TServiceId serviceId )
{
	sint32 triggerId;
	TDataSetRow rowId;
	msgin.serial(triggerId);
	msgin.serial(rowId);

	CBuildingManager::getInstance()->leaveTrigger(rowId, triggerId);
}

//----------------------------------------------------------------------------
void CBuildingManager::init()
{
	nlassert( _Instance == NULL );

	_Instance = new CBuildingManager;

	// register lift callbacks
	NLNET::TUnifiedCallbackItem _cbArray[] =
	{
		{ "PTRIG_IN",				cbLiftIn		},
		{ "PTRIG_OUT",				cbLiftOut		},
	};

	// register call back for lift trigger
	CUnifiedNetwork::getInstance()->addCallbackArray( _cbArray, sizeof(_cbArray) / sizeof(_cbArray[0]) );

	// init the player building sheet
	_Instance->_PlayerBuildingSheet = CSheetId( "player_building.sitem" );
	nlassert(_Instance->_PlayerBuildingSheet != CSheetId::Unknown );

	_Instance->_GuildBuildingSheet = CSheetId( "guild_main_building.sitem" );
	nlassert(_Instance->_GuildBuildingSheet != CSheetId::Unknown );
/*	_Instance->_RoleMasterSheets.resize( EGSPD::CSPType::EndSPType );

	_Instance->_RoleMasterSheets[ EGSPD::CSPType::Fight ] = CSheetId( "guild_rm_fight.sitem" );
	nlassert(_Instance->_RoleMasterSheets[ EGSPD::CSPType::Fight ] != CSheetId::Unknown );
	_Instance->_RoleMasterSheets[ EGSPD::CSPType::Magic ] = CSheetId( "guild_rm_magic.sitem" );
	nlassert(_Instance->_RoleMasterSheets[ EGSPD::CSPType::Magic ] != CSheetId::Unknown );
	_Instance->_RoleMasterSheets[ EGSPD::CSPType::Harvest ] = CSheetId( "guild_rm_harvest.sitem" );
	nlassert(_Instance->_RoleMasterSheets[ EGSPD::CSPType::Harvest ] != CSheetId::Unknown );
	_Instance->_RoleMasterSheets[ EGSPD::CSPType::Craft ] = CSheetId( "guild_rm_craft.sitem" );
	nlassert(_Instance->_RoleMasterSheets[ EGSPD::CSPType::Craft ] != CSheetId::Unknown );
*/
	// get primitives to parse
	const CPrimitivesParser::TPrimitivesList & primsList = CPrimitivesParser::getInstance().getPrimitives();
//	const vector<string> & primsFiles = CPrimitivesParser::getInstance().getPrimitiveFiles();


	nlinfo("PARSING TELEPORT INFOS");

	CPrimitivesParser::TPrimitivesList::const_iterator first, last;

	// build building templates
	CBuildingParseData parseData;
	for (first = primsList.begin(), last = primsList.end(); first != last; ++first)
	{
		if (! _Instance->parseBuildingTemplates(first->Primitive.RootNode ,parseData ) )
			nlwarning("<BUILDING> Error while building building templates in file '%s'", first->FileName.c_str());
	}

	// build "physical building" (see building_template.h for a description
	for (first = primsList.begin(), last = primsList.end(); first != last; ++first)
	{
		if (! _Instance->parsePhysicalBuildings(first->Primitive.RootNode, parseData ) )
			nlwarning("<BUILDING> Error while building triggers in file '%s'", first->FileName.c_str());
	}

	// build triggers
	for (first = primsList.begin(), last = primsList.end(); first != last; ++first)
	{
		if (! _Instance->parseTriggers(first->Primitive.RootNode, parseData ) )
			nlwarning("<BUILDING> Error while building triggers in file '%s'",first->FileName.c_str());
	}
	nlinfo("FINISHED PARSING TELEPORT INFOS");

	_Instance->buildBotOutdoorPositions();

	// Classic+: the towns of the nations, one apartment sheet each. The first building of a town is its canonical one.
	// A caretaker lists all the towns of its nation (same continent), the apartment of a nation is moved to the town bought.
	{
		struct CTownDef { const char * Sheet; const char * Buildings; };
		static const CTownDef towns[] =
		{
			{ "apartment_pyr.sitem",		"building_instance_FY_player_318 building_instance_FY_player_319 building_instance_FY_player_320 building_instance_FY_player_323 building_instance_FY_player_326 building_instance_FY_player_328" },
			{ "apartment_dyron.sitem",		"building_instance_FY_keeper_dyron" },
			{ "apartment_thesos.sitem",		"building_instance_FY_keeper_thesos" },
			{ "apartment_yrkanis.sitem",	"building_instance_MA_player_010 building_instance_MA_player_011 building_instance_MA_player_012 building_instance_MA_player_016 building_instance_MA_player_017 building_instance_MA_player_018" },
			{ "apartment_davae.sitem",		"building_instance_MA_keeper_davae" },
			{ "apartment_avalae.sitem",		"building_instance_MA_keeper_avalae" },
			{ "apartment_fairhaven.sitem",	"building_instance_TR_player_205 building_instance_TR_player_217 building_instance_TR_player_223 building_instance_TR_player_229" },
			{ "apartment_windermeer.sitem",	"building_instance_TR_keeper_windermeer" },
			{ "apartment_crystabell.sitem",	"building_instance_TR_keeper_crystabell" },
			{ "apartment_zora.sitem",		"building_instance_ZO_player_109 building_instance_ZO_player_110 building_instance_ZO_player_111 building_instance_ZO_player_112 building_instance_ZO_player_113 building_instance_ZO_player_114" },
			{ "apartment_jen_lai.sitem",	"building_instance_ZO_keeper_jen_lai" },
			{ "apartment_hoi_cho.sitem",	"building_instance_ZO_keeper_hoi_cho" },
		};
		for ( uint i = 0; i < sizeof(towns) / sizeof(towns[0]); ++i )
		{
			CApartmentTown town;
			town.Sheet = CSheetId( towns[i].Sheet );
			if ( town.Sheet == CSheetId::Unknown )
			{
				nlwarning("<BUILDING> apartment town sheet '%s' is unknown (sheet_id.bin not regenerated?), the town is not sold", towns[i].Sheet);
				continue;
			}
			vector<string> names;
			NLMISC::explode( string( towns[i].Buildings ), string(" "), names, true );
			for ( uint j = 0; j < names.size(); ++j )
			{
				CBuildingPhysicalPlayer * building = dynamic_cast<CBuildingPhysicalPlayer*>( _Instance->getBuildingPhysicalsByName( names[j] ) );
				if ( building == NULL )
					nlwarning("<BUILDING> apartment town '%s': building '%s' not found", towns[i].Sheet, names[j].c_str());
				else
					town.Buildings.push_back( building );
			}
			if ( town.Buildings.empty() )
			{
				nlwarning("<BUILDING> apartment town '%s' has no building, the town is not sold", towns[i].Sheet);
				continue;
			}
			_Instance->_ApartmentTowns.push_back( town );
		}
	}

	// init the room container
	_Instance->_FirstFreeRoomId = 0;
#ifdef NL_DEBUG
	_Instance->_RoomAllocStep = 1;
#else
	_Instance->_RoomAllocStep = 128;
#endif
	_Instance->reallocRooms();

}

//----------------------------------------------------------------------------

//----------------------------------------------------------------------------
// Classic+: the building trigger primitives carry no coordinates; the trigger positions are the
// PACS trigger shapes placed in the continent instance groups (the same data GPMS uses).
// Load them into a temporary move container, without the collision retrievers.
void CBuildingManager::loadTriggerPositions( std::map<uint32, std::vector<std::pair<float, float> > > & triggerPos )
{
	triggerPos.clear();

	std::map<std::string, NLPACS::UPrimitiveBlock *> prims;
	std::string listName = CPath::lookup( "landscape_col_prim_pacs_list.txt", false, false );
	if ( !listName.empty() )
	{
		CIFile f;
		if ( f.open( listName ) )
		{
			char buf[1024];
			while ( !f.eof() )
			{
				f.getline( buf, 1024 );
				std::string line = CMissionParser::getNoBlankString( buf );
				if ( line.empty() )
					continue;
				std::string file = CPath::lookup( line, false, false );
				if ( file.empty() )
					continue;
				std::string name = NLMISC::toLowerAscii( CFile::getFilenameWithoutExtension( line ) );
				if ( prims.find( name ) != prims.end() )
					continue;
				try
				{
					prims[name] = NLPACS::UPrimitiveBlock::createPrimitiveBlockFromFile( file );
				}
				catch ( const Exception & )
				{
				}
			}
		}
	}
	if ( prims.empty() )
	{
		nlwarning( "<BUILDING> No PACS primitives found, indoor room bots keep their exit spawn positions" );
		return;
	}

	// instance groups of the outdoor continents: the village instance groups and the landscape list
	std::vector<std::string> igs;
	std::vector<std::string> continents;
	CPath::getFileList( "continent", continents );
	NLGEORGES::UFormLoader * formLoader = NLGEORGES::UFormLoader::createLoader();
	for ( uint c = 0; c < continents.size(); ++c )
	{
		if ( NLMISC::toLowerAscii( CFile::getFilename( continents[c] ) ) == "indoors.continent" )
			continue;
		NLGEORGES::UForm * form = formLoader->loadForm( continents[c].c_str() );
		if ( form == NULL )
			continue;
		const NLGEORGES::UFormElm & root = form->getRootNode();
		std::string landscapeIG;
		if ( root.getValueByName( landscapeIG, "LandscapeIG" ) && !landscapeIG.empty() )
		{
			std::string file = CPath::lookup( landscapeIG, false, false );
			CIFile f;
			if ( !file.empty() && f.open( file ) )
			{
				char buf[1024];
				while ( !f.eof() )
				{
					f.getline( buf, 1024 );
					std::string line = CMissionParser::getNoBlankString( buf );
					if ( !line.empty() )
						igs.push_back( line );
				}
			}
		}
		const NLGEORGES::UFormElm * villages = NULL;
		uint numVillages = 0;
		if ( root.getNodeByName( &villages, "Villages" ) && villages && villages->getArraySize( numVillages ) )
		{
			for ( uint v = 0; v < numVillages; ++v )
			{
				const NLGEORGES::UFormElm * village = NULL;
				const NLGEORGES::UFormElm * igList = NULL;
				uint numIgs = 0;
				if ( !villages->getArrayNode( &village, v ) || village == NULL )
					continue;
				if ( !village->getNodeByName( &igList, "IgList" ) || igList == NULL || !igList->getArraySize( numIgs ) )
					continue;
				for ( uint i = 0; i < numIgs; ++i )
				{
					const NLGEORGES::UFormElm * ig = NULL;
					std::string igName;
					if ( igList->getArrayNode( &ig, i ) && ig && ig->getValueByName( igName, "IgName" ) && !igName.empty() )
						igs.push_back( igName );
				}
			}
		}
	}
	NLGEORGES::UFormLoader::releaseLoader( formLoader );

	NLPACS::UMoveContainer * mc = NLPACS::UMoveContainer::createMoveContainer( -100000, -100000, 100000, 100000, 512, 512, 10.0, 1 );
	std::set<std::string> done;
	uint numTriggers = 0;
	for ( uint i = 0; i < igs.size(); ++i )
	{
		std::string igName = CFile::getFilenameWithoutExtension( igs[i] ) + ".ig";
		if ( !done.insert( NLMISC::toLowerAscii( igName ) ).second )
			continue;
		if ( CPath::lookup( igName, false, false ).empty() )
			continue;
		CLightIGLoader igLoader;
		try
		{
			igLoader.loadIG( igName );
		}
		catch ( const Exception & )
		{
			continue;
		}
		for ( uint k = 0; k < igLoader.getNumInstance(); ++k )
		{
			// a trigger shape is referenced by the instance name
			std::string inst = NLMISC::toLowerAscii( CFile::getFilenameWithoutExtension( igLoader.getInstanceName( k ) ) );
			std::map<std::string, NLPACS::UPrimitiveBlock *>::iterator pbIt = prims.find( inst );
			if ( pbIt == prims.end() )
				continue;
			CMatrix m;
			igLoader.getInstanceMatrix( k, m );
			CVector pos;
			float angle;
			NLPACS::UMoveContainer::getPACSCoordsFromMatrix( pos, angle, m );
			std::vector<NLPACS::UMovePrimitive *> inserted;
			mc->addCollisionnablePrimitiveBlock( pbIt->second, 0, 1, &inserted, angle, pos, true );
			for ( uint p = 0; p < inserted.size(); ++p )
			{
				uint triggerId = (uint)( ( inserted[p]->UserData & 0xffff0000 ) >> 16 );
				NLMISC::CVectorD fp = inserted[p]->getFinalPosition( 0 );
				triggerPos[triggerId].push_back( std::make_pair( (float)fp.x, (float)fp.y ) );
				++numTriggers;
			}
		}
	}
	NLPACS::UMoveContainer::deleteMoveContainer( mc );
	for ( std::map<std::string, NLPACS::UPrimitiveBlock *>::iterator it = prims.begin(); it != prims.end(); ++it )
		delete it->second;

	nlinfo( "<BUILDING> Loaded %u PACS trigger positions (%u trigger ids)", numTriggers, (uint)triggerPos.size() );
}

void CBuildingManager::buildBotOutdoorPositions()
{
	_BotOutdoorPos.clear();

	std::map<uint32, std::vector<std::pair<float, float> > > triggerPos;
	if ( !_RoomEntranceTriggers.empty() )
		loadTriggerPositions( triggerPos );
	uint entranceBots = 0, fallbackBots = 0;

	// Count how many physical buildings instantiate each template; only templates with a single
	// Common physical building have a unique outdoor entrance (guild halls and apartments share templates).
	std::map<const CBuildingTemplate *, std::pair<uint, const IBuildingPhysical *> > templateInstances;
	for ( std::map<TAIAlias, IBuildingPhysical *>::const_iterator it = _BuildingPhysicals.begin();
		it != _BuildingPhysicals.end(); ++it )
	{
		const IBuildingPhysical * building = it->second;
		if ( building == NULL || building->getTemplate() == NULL )
			continue;
		const CBuildingTemplate * templ = building->getTemplate();
		if ( templ->Type != BUILDING_TYPES::Common )
			continue;
		std::pair<uint, const IBuildingPhysical *> & entry = templateInstances[templ];
		entry.first++;
		entry.second = building;
	}

	std::set<TAIAlias> ambiguousBots;
	for ( std::map<const CBuildingTemplate *, std::pair<uint, const IBuildingPhysical *> >::const_iterator it = templateInstances.begin();
		it != templateInstances.end(); ++it )
	{
		if ( it->second.first != 1 )
			continue;
		const CBuildingTemplate * templ = it->first;
		const IBuildingPhysical * building = it->second.second;

		for ( uint r = 0; r < templ->Rooms.size(); ++r )
		{
			const CRoomTemplate & room = templ->Rooms[r];
			if ( room.Bots.empty() )
				continue;

			uint16 spawnZoneId = InvalidSpawnZoneId;
			if ( room.ExitIndex < 0xFF )
			{
				const IDestination * exit = building->getExit( (uint8)room.ExitIndex );
				if ( exit != NULL )
					spawnZoneId = exit->getSpawnZoneId( NULL );
			}
			if ( spawnZoneId == InvalidSpawnZoneId )
				spawnZoneId = building->getDefaultExitSpawn();

			const CTpSpawnZone * zone = CZoneManager::getInstance().getTpSpawnZone( spawnZoneId );
			if ( zone == NULL )
			{
				nlwarning("<BUILDING> Room '%s' in '%s' has no valid outdoor exit spawn zone (%u)",
					room.Name.c_str(), building->getName().c_str(), (uint)spawnZoneId );
				continue;
			}

			sint32 x = 0, y = 0;
			zone->getCenter( x, y );
			std::pair<sint32, sint32> pos( x, y );

			// Classic+: prefer the entrance trigger that leads into this room, nearest to the exit spawn
			bool entrance = false;
			std::map<std::pair<const IBuildingPhysical *, uint>, std::vector<uint32> >::const_iterator entIt =
				_RoomEntranceTriggers.find( std::make_pair( building, r ) );
			if ( entIt != _RoomEntranceTriggers.end() )
			{
				double best = 100.0 * 100.0; // an entrance farther than 100 m from the exit is not this building's
				for ( uint t = 0; t < entIt->second.size(); ++t )
				{
					std::map<uint32, std::vector<std::pair<float, float> > >::const_iterator tpIt = triggerPos.find( entIt->second[t] );
					if ( tpIt == triggerPos.end() )
						continue;
					for ( uint q = 0; q < tpIt->second.size(); ++q )
					{
						double dx = tpIt->second[q].first - x / 1000.0;
						double dy = tpIt->second[q].second - y / 1000.0;
						double d = dx * dx + dy * dy;
						if ( d < best )
						{
							best = d;
							pos = std::make_pair( (sint32)( tpIt->second[q].first * 1000.0f ), (sint32)( tpIt->second[q].second * 1000.0f ) );
							entrance = true;
						}
					}
				}
			}

			for ( uint b = 0; b < room.Bots.size(); ++b )
			{
				TAIAlias botAlias = room.Bots[b];
				if ( ambiguousBots.find( botAlias ) != ambiguousBots.end() )
					continue;
				std::map<TAIAlias, std::pair<sint32, sint32> >::iterator prev = _BotOutdoorPos.find( botAlias );
				if ( prev != _BotOutdoorPos.end() && prev->second != pos )
				{
					nlwarning("<BUILDING> Bot alias %u appears in multiple rooms with different exits; omitting outdoor override", (uint)botAlias );
					_BotOutdoorPos.erase( prev );
					ambiguousBots.insert( botAlias );
				}
				else
				{
					if ( prev == _BotOutdoorPos.end() )
					{
						if ( entrance )
							++entranceBots;
						else
							++fallbackBots;
					}
					_BotOutdoorPos[botAlias] = pos;
				}
			}
		}
	}

	nlinfo("<BUILDING> Mapped %u indoor room bots to outdoor positions: %u to their room entrance trigger, %u to their exit spawn zone",
		(uint)_BotOutdoorPos.size(), entranceBots, fallbackBots);
}

//----------------------------------------------------------------------------
bool CBuildingManager::getBotOutdoorPos( TAIAlias botAlias, sint32 & x, sint32 & y ) const
{
	std::map<TAIAlias, std::pair<sint32, sint32> >::const_iterator it = _BotOutdoorPos.find( botAlias );
	if ( it == _BotOutdoorPos.end() )
		return false;
	x = it->second.first;
	y = it->second.second;
	return true;
}

//----------------------------------------------------------------------------
void CBuildingManager::getBotCompassPos( const CCreature & bot, sint32 & x, sint32 & y )
{
	if ( _Instance != NULL && _Instance->getBotOutdoorPos( bot.getAlias(), x, y ) )
		return;
	x = bot.getState().X();
	y = bot.getState().Y();
}

//----------------------------------------------------------------------------
void CBuildingManager::release()
{
	nlassert( _Instance );
	delete _Instance;
	_Instance = NULL;
}

//----------------------------------------------------------------------------
void CBuildingManager::playerDisconnects(const CCharacter * user)
{
	nlassert(user);
	TTriggerRequestCont::iterator itReq = _TriggerRequests.find( user->getEntityRowId() );
	if ( itReq != _TriggerRequests.end() )
		eraseTriggerRequest(itReq);
	_VirtualIn.erase( user->getEntityRowId() );
}


//----------------------------------------------------------------------------
void CBuildingManager::gpmsConnection()
{
	// on non-ring shards we ask the GPMS to setup indoor room instances
	if (!IsRingShard)
	{
		// we register the cells
		for ( uint32 i = 0; i < _RoomInstances.size(); i++ )
		{
			//allocate the cells in GPMS
			NLNET::CMessage msgout("CREATE_INDOOR_UNIT");
			sint32 cellId = ( sint32(i) << 1 ) + 2;
			msgout.serial(cellId);
			sendMessageViaMirror ("GPMS", msgout);
		}
	}
}

//----------------------------------------------------------------------------
bool CBuildingManager::parseBuildingTemplates( const NLLIGO::IPrimitive* prim, CBuildingParseData & parseData )
{
	nlassert(prim);
	std::string value;
	if (prim->getPropertyByName("class",value) )
	{
		if ( value == "building_template" )
		{
			CBuildingTemplate * templ = new CBuildingTemplate;
			if ( !templ->build( prim,parseData ) )
			{
				delete templ;
				return false;
			}
			return true;
		}
	}
	bool ret = true;
	// Lookup recursively in the children
	for (uint i=0;i<prim->getNumChildren();++i)
	{
		const IPrimitive *child;
		if ( prim->getChild(child,i) && child )
			ret = parseBuildingTemplates(child,parseData) && ret;
	}
	return ret;
}

//----------------------------------------------------------------------------
bool CBuildingManager::parsePhysicalBuildings( const NLLIGO::IPrimitive* prim, CBuildingParseData & parseData )
{
	nlassert(prim);
	std::string value;
	bool ret = true;
	if (prim->getPropertyByName("class",value) )
	{
		if ( value == "building_instance" )
		{
			TAIAlias alias;
			nlverify( CPrimitivesParser::getAlias(prim, alias));
//			TAIAlias alias;
//			NLMISC::fromString(value, alias);
			if ( _BuildingPhysicals.find( alias ) != _BuildingPhysicals.end() )
			{
				nlwarning("<BUILDING>building instance %s exists more than once", CPrimitivesParser::aliasToString(alias).c_str());
				return false;
			}
			nlverify( prim->getPropertyByName("building_template",value) );
			map<string,CBuildingTemplate*>::iterator itTempl = parseData.BuildingTemplates.find( value );
			if ( itTempl == parseData.BuildingTemplates.end() )
			{
				nlwarning("<BUILDING>building instance %s has an invalid template '%s'", CPrimitivesParser::aliasToString(alias).c_str(), value.c_str() );
				return false;
			}
			IBuildingPhysical * building = NULL;
			if ( (*itTempl).second->Type == BUILDING_TYPES::Common )
				building = new CBuildingPhysicalCommon((*itTempl).second,alias);
			else if ( (*itTempl).second->Type == BUILDING_TYPES::Guild )
				building = new CBuildingPhysicalGuild((*itTempl).second,alias);
			else if ( (*itTempl).second->Type == BUILDING_TYPES::Player )
				building = new CBuildingPhysicalPlayer((*itTempl).second,alias);
			else
				nlerror("invalid build types previous checks not done");

			if ( !building->build( prim,parseData ) )
			{
				nlwarning("<BUILDING>error in building instance %s", CPrimitivesParser::aliasToString(alias).c_str() );
				delete building;
				return false;
			}
			else
			{
				_BuildingPhysicals.insert( make_pair( alias, building ) );
				_BuildingPhysicalsName.insert( make_pair( building->getName(), building));
				return true;
			}
		}
	}
	// Lookup recursively in the children
	for (uint i=0; i < prim->getNumChildren(); ++i)
	{
		const IPrimitive *child;
		if ( prim->getChild(child,i) && child )
			ret = parsePhysicalBuildings(child,parseData) && ret;
	}
	return ret;
}

//----------------------------------------------------------------------------
bool CBuildingManager::parseTriggers( const NLLIGO::IPrimitive* prim, CBuildingParseData & parseData )
{
	nlassert(prim);
	std::string value;
	bool ret = true;
	if (prim->getPropertyByName("class",value) )
	{
		if ( value == "teleport_trigger" || value == "building_trigger" )
		{
			std::string name;
			nlverify( prim->getPropertyByName("name",name) );
			nlverify( prim->getPropertyByName("pacs_trigger_id",value) );
			uint32 triggerId;
			NLMISC::fromString(value, triggerId);

			if ( triggerId == 0 && CMissionParser::getNoBlankString( value ) != "0" )
			{
				nlwarning("<BUILDING>in tp '%s' : Invalid pacs_trigger_id '%s' : must be a number", name.c_str(),value.c_str() );
				return false;
			}
			CTrigger & trigger = _Triggers[triggerId];

			// Classic+: a walk-in zone (walkin_x, walkin_y, walkin_radius in meters) makes this trigger work without a PACS shape
			{
				string wx, wy, wr;
				if ( prim->getPropertyByName("walkin_x",wx) && prim->getPropertyByName("walkin_y",wy) && prim->getPropertyByName("walkin_radius",wr) )
				{
					CVirtualZone zone;
					zone.TriggerId = (sint32)triggerId;
					zone.X = (sint32)(atof(wx.c_str()) * 1000.0);
					zone.Y = (sint32)(atof(wy.c_str()) * 1000.0);
					const double radius = atof(wr.c_str()) * 1000.0;
					zone.Radius2 = (sint64)(radius * radius);
					_VirtualZones.push_back(zone);
				}
			}
	nlwarning("trig %d %s - %s", triggerId, name.c_str(), prim->getName().c_str());
			nlverify( prim->getPropertyByName("auto_teleport",value) );
			trigger.AutoTeleport = (value == "true");

			if ( prim->getNumChildren() == 0 )
			{
				nlwarning("<BUILDING>in tp '%s' : no destination", name.c_str() );
				return false;
			}

			// parse the children destinations
			const NLLIGO::IPrimitive * roomPrim = prim->getParent();

			for ( uint i = 0; i < prim->getNumChildren(); i++ )
			{
				const NLLIGO::IPrimitive* child = NULL;
				if ( prim->getChild(child,i) && child )
				{
					IDestination * dest = NULL;
					string name;
					nlverify( child->getPropertyByName("class",value) );
					nlverify( child->getPropertyByName("name",name) );

					if ( value == "teleport_destination" )
						dest = new CTPDestination(name);
					else if ( value == "building_destination" )
						dest = new  CBuildingDestination( name );
					else if ( value == "exit_destination" )
						dest = new CExitDestination(name);
					else if ( value == "room_destination" )
						dest = new CRoomDestination(name);
					else if ( value != "building_instance" )
						nlwarning("<BUILDING> invalid destination type '%s'",value.c_str() );
					if ( dest )
					{
						if ( dest->build(child,roomPrim,parseData) )
						{
							trigger.Destinations.push_back( dest );
							// Classic+: remember which outdoor trigger leads into which room
							if ( value == "building_destination" )
							{
								string buildingName, roomName;
								child->getPropertyByName( "building_instance", buildingName );
								child->getPropertyByName( "arrival_room", roomName );
								const IBuildingPhysical * building = getBuildingPhysicalsByName( buildingName );
								if ( building != NULL && building->getTemplate() != NULL )
								{
									const std::vector<CRoomTemplate> & rooms = building->getTemplate()->Rooms;
									for ( uint r = 0; r < rooms.size(); ++r )
									{
										if ( rooms[r].Name == roomName )
										{
											_RoomEntranceTriggers[std::make_pair( building, r )].push_back( triggerId );
											break;
										}
									}
								}
							}
						}
						else
							delete dest;
					}
				}
			}
			return ret;
		}
	}
	// Lookup recursively in the children
	for (uint i=0; i < prim->getNumChildren(); ++i)
	{
		const IPrimitive *child;
		if ( prim->getChild(child,i) && child )
			ret = parseTriggers(child,parseData) && ret;
	}
	return ret;
}

//----------------------------------------------------------------------------
void CBuildingManager::addTriggerRequest( const TDataSetRow & rowId, sint32 triggerId )
{
	//GPMS can send a trigger msg more than one. So check if we already received it
	TTriggerRequestCont::iterator itReq = _TriggerRequests.find( rowId );
	if (itReq != _TriggerRequests.end() && (*itReq).second.TriggerId == triggerId)
		return;

	/// get the trigger associated with the pacs trigger id
	CHashMap<sint,CTrigger>::iterator itTrigger =  _Triggers.find( triggerId );
	if ( itTrigger == _Triggers.end() )
	{
		nlwarning("<BUILDING> trigger %u is invalid. There was probably errors encountered during parsing", triggerId);
		return;
	}

	CTrigger & trigger = (*itTrigger).second;
	// ignore empty triggers
	if (  trigger.Destinations.empty() )
		return;

	// get user
	CCharacter * user= PlayerManager.getChar( rowId );
	if ( !user )
	{
		nlwarning("<BUILDING> row %u is invalid",rowId.getIndex() );
		return;
	}


	// build a request for our user
	CTriggerRequest request;
	request.Page = 0;
	request.Session = 0;

	CTriggerRequestEntry entry;
	const uint destCount = (uint)trigger.Destinations.size();
	for ( uint i = 0; i < destCount; i++ )
	{
		entry.Destination = trigger.Destinations[i];
		if (entry.Destination == NULL)
		{
			nlwarning("<BUILDING> NULL destination in trigger");
			return;
		}
		const uint16 ownerCount = entry.Destination->getEntryCount();
		bool addSession = false;
		for ( uint16 j = 0; j < ownerCount; j++ )
		{
			if ( entry.Destination->isUserAllowed(user,j) )
			{
				entry.OwnerIndex = j;
				request.Entries.push_back( entry );
				addSession = true;
			}
		}
		if ( addSession )
			request.Session += entry.Destination->getStateCounter();
	}
	if ( request.Entries.empty() )
	{
		return;
	}

	// the user entered this trigger before the GPMS reported him leaving the previous one, which
	// happens between neighbouring triggers in one move: the new trigger replaces the old one
	removeTriggerRequest(rowId);

	request.TriggerId = triggerId;
	// the GPMS sends the position of a trigger by id, and one id can be placed several times, so keep where the user is
	request.EnterX = user->getX();
	request.EnterY = user->getY();
	request.Timer = new CTimer;
	request.Timer->setRemaining( TriggerRequestTimout, new CTriggerRequestTimoutEvent(rowId) );
	// add the request to our manager
	_TriggerRequests.insert( make_pair( rowId, request ) );

	// if it is an auto teleport, force entity teleportation
	if ( trigger.AutoTeleport )
	{
		triggerTeleport( user , 0);
		return;
	}

	// tell client
	NLNET::CMessage msgout( "IMPULSION_ID" );
	CEntityId id = user->getId();
	msgout.serial( id );
	CBitMemStream bms;
	nlverify( GenericMsgManager.pushNameToStream( "GUILD:ASCENSOR", bms) );

	msgout.serialBufferWithSize((uint8*)bms.buffer(), bms.length());
	sendMessageViaMirror( NLNET::TServiceId(id.getDynamicId()), msgout );
}


//----------------------------------------------------------------------------
void CBuildingManager::fillTriggerPage(const NLMISC::CEntityId & eId, uint16 clientSession, bool resetPage )
{
	// get user
	CCharacter * user = PlayerManager.getChar( eId );
	if ( !user )
	{
		nlwarning("<BUILDING> invalid user %s",eId.toString().c_str() );
		return;
	}
	// get its request
	TTriggerRequestCont::iterator it =  _TriggerRequests.find( user->getEntityRowId() );
	if ( it == _TriggerRequests.end() )
	{
		// dont warn :client  may have quitted the trigger before sending the request
		return;
	}
	CTriggerRequest & request = (*it).second;

	// set basic database information
	if ( resetPage )
		request.Page = 0;
//	user->_PropertyDatabase.setProp( "ASCENSOR:SESSION",clientSession);
	CBankAccessor_PLR::getASCENSOR().setSESSION(user->_PropertyDatabase, clientSession);
//	user->_PropertyDatabase.setProp( "ASCENSOR:PAGE_ID",request.Page );
	CBankAccessor_PLR::getASCENSOR().setPAGE_ID(user->_PropertyDatabase, request.Page );

	// get the first entry to send
	uint start = request.Page * MaxEntryPerLiftPage;
	uint end = start + MaxEntryPerLiftPage;
	if ( end >= request.Entries.size() )
	{
		end = (uint)request.Entries.size();
//		user->_PropertyDatabase.setProp( "ASCENSOR:HAS_NEXT",0 );
		CBankAccessor_PLR::getASCENSOR().setHAS_NEXT(user->_PropertyDatabase, false);
	}
	else
//		user->_PropertyDatabase.setProp( "ASCENSOR:HAS_NEXT",1 );
		CBankAccessor_PLR::getASCENSOR().setHAS_NEXT(user->_PropertyDatabase, true);

	uint index = 0;
	for ( uint i = start; i < end; i++ )
	{
		IDestination * dest = request.Entries[i].Destination;
//		TVectorParamCheck params(1);
		uint32 txt;
		uint64 icon;
		dest->getClientDescription(request.Entries[i].OwnerIndex, user,icon,txt);
//		user->_PropertyDatabase.setProp( NLMISC::toString( "ASCENSOR:%u:NAME",index ),txt );
		CBankAccessor_PLR::getASCENSOR().getArray(index).setNAME(user->_PropertyDatabase, txt);
//		user->_PropertyDatabase.setProp( NLMISC::toString( "ASCENSOR:%u:ICON",index ),icon );
		CBankAccessor_PLR::getASCENSOR().getArray(index).setICON(user->_PropertyDatabase,icon);
		index++;
	}
	// reset remaining parameters
	for ( uint i = end; i < MaxEntryPerLiftPage; i++ )
	{
//		user->_PropertyDatabase.setProp( NLMISC::toString( "ASCENSOR:%u:ICON",i ),0 );
		CBankAccessor_PLR::getASCENSOR().getArray(i).setICON(user->_PropertyDatabase,0 );
//		user->_PropertyDatabase.setProp( NLMISC::toString( "ASCENSOR:%u:NAME",i ),0 );
		CBankAccessor_PLR::getASCENSOR().getArray(i).setNAME(user->_PropertyDatabase,0 );
	}
	request.Page++;
}

//----------------------------------------------------------------------------
void CBuildingManager::removeTriggerRequest( const TDataSetRow & rowId )
{
	// remove the request
	TTriggerRequestCont::iterator itReq = _TriggerRequests.find( rowId );
	if ( itReq == _TriggerRequests.end() )
		return;

	eraseTriggerRequest(itReq);

	CCharacter * user = PlayerManager.getChar( rowId );
	if ( !user )
	{
		nlwarning("<BUILDING> row %u is invalid",rowId.getIndex() );
		return;
	}

	// tell client
	CEntityId id = user->getId();
	NLNET::CMessage msgout( "IMPULSION_ID" );
	msgout.serial( id );
	CBitMemStream bms;
	if ( ! GenericMsgManager.pushNameToStream( "GUILD:LEAVE_ASCENSOR", bms) )
	{
		nlwarning("<BUILDING> Msg name GUILD:LEAVE_ASCENSOR not found");
		return;
	}
	msgout.serialBufferWithSize((uint8*)bms.buffer(), bms.length());
	sendMessageViaMirror( NLNET::TServiceId(id.getDynamicId()), msgout );

	// clear database
//	user->_PropertyDatabase.setProp( "ASCENSOR:SESSION",0 );
	CBankAccessor_PLR::getASCENSOR().setSESSION(user->_PropertyDatabase, 0);
//	user->_PropertyDatabase.setProp( "ASCENSOR:PAGE_ID",0 );
	CBankAccessor_PLR::getASCENSOR().setPAGE_ID(user->_PropertyDatabase, 0);
	for ( uint i = 0; i < MaxEntryPerLiftPage; i++ )
	{
//		user->_PropertyDatabase.setProp( NLMISC::toString( "ASCENSOR:%u:ICON",i ),0 );
		CBankAccessor_PLR::getASCENSOR().getArray(i).setICON(user->_PropertyDatabase, 0);
//		user->_PropertyDatabase.setProp( NLMISC::toString( "ASCENSOR:%u:NAME",i), 0 );
		CBankAccessor_PLR::getASCENSOR().getArray(i).setNAME(user->_PropertyDatabase, 0 );
	}
}

//----------------------------------------------------------------------------
void CBuildingManager::leaveTrigger(const TDataSetRow &rowId, sint32 triggerId)
{
	// the request belongs to another trigger when the user entered that one before leaving this one
	TTriggerRequestCont::iterator itReq = _TriggerRequests.find(rowId);
	if (itReq == _TriggerRequests.end() || (*itReq).second.TriggerId != triggerId)
		return;

	removeTriggerRequest(rowId);
}

//----------------------------------------------------------------------------
// Classic+ walk-in zones. Once a second, every player in the game is compared with the few zones (a handful of integer
// operations per player and zone, nothing when no zone is defined). The first second a player is inside a zone the request of
// its trigger is opened, as if the PACS had reported him entering; it is closed when he is out of the zone (or dead).
// A player who answers the window while still in the zone is not asked again until he has left it.
//----------------------------------------------------------------------------
void CBuildingManager::tickUpdate()
{
	if ( _VirtualZones.empty() )
		return;
	const uint32 now = CTime::getSecondsSince1970();
	if ( now == _VirtualLastSecond )
		return;
	_VirtualLastSecond = now;

	const CPlayerManager::TMapPlayers & players = PlayerManager.getPlayers();
	for ( CPlayerManager::TMapPlayers::const_iterator it = players.begin(); it != players.end(); ++it )
	{
		CPlayer * p = it->second.Player;
		CCharacter * c = p ? p->getActiveCharacter() : NULL;
		if ( !c || !c->getEnterFlag() )
			continue;

		const TDataSetRow row = c->getEntityRowId();
		sint32 inZone = 0;
		if ( !c->isDead() )
		{
			const sint64 x = c->getState().X();
			const sint64 y = c->getState().Y();
			for ( uint i = 0; i < _VirtualZones.size(); i++ )
			{
				const sint64 dx = x - _VirtualZones[i].X;
				const sint64 dy = y - _VirtualZones[i].Y;
				if ( dx * dx + dy * dy <= _VirtualZones[i].Radius2 )
				{
					inZone = _VirtualZones[i].TriggerId;
					break;
				}
			}
		}

		map<TDataSetRow, sint32>::iterator itIn = _VirtualIn.find( row );
		if ( inZone == 0 )
		{
			if ( itIn != _VirtualIn.end() )
			{
				leaveTrigger( row, itIn->second );
				_VirtualIn.erase( itIn );
			}
		}
		else if ( itIn == _VirtualIn.end() || itIn->second != inZone )
		{
			// a room cell is not outdoors (the coordinates of the rooms are elsewhere, this is only a safety)
			CMirrorPropValueRO<TYPE_CELL> mirrorCell( TheDataset, row, DSPropertyCELL );
			if ( isRoomCell( mirrorCell ) )
				continue;
			if ( itIn != _VirtualIn.end() )
				leaveTrigger( row, itIn->second );
			_VirtualIn[row] = inZone;
			addTriggerRequest( row, inZone );
			// nothing to offer yet (no apartment): ask again next second, so a player who buys one while standing in
			// the zone gets the window without stepping out first
			TTriggerRequestCont::iterator itReq = _TriggerRequests.find( row );
			if ( itReq == _TriggerRequests.end() || (*itReq).second.TriggerId != inZone )
				_VirtualIn.erase( row );
		}
	}
}

//----------------------------------------------------------------------------
void CBuildingManager::eraseTriggerRequest(TTriggerRequestCont::iterator it)
{
	// a timeout left behind would later remove the next request of the same user
	delete (*it).second.Timer;
	_TriggerRequests.erase(it);
}


//----------------------------------------------------------------------------
void CBuildingManager::removeGuildBuilding( uint32 guildId )
{
	if( this == 0 )
	{
		nlwarning("<BUILDING> called with null this pointer !!!");
		return;
	}
	// WARNING : to avoid problems of guild deinstanciation, this should be called in the CGuild dtor.
	// lift lists should not be buggy in case of deinstanciation if lift sessions are managed correctly
	map<TAIAlias,IBuildingPhysical*>::iterator itBuilding = _BuildingPhysicals.begin();
	for (; itBuilding != _BuildingPhysicals.end(); ++itBuilding )
	{
		(*itBuilding).second->onGuildDeletion(guildId);
	}
}

//----------------------------------------------------------------------------
void CBuildingManager::removePlayerBuilding( const NLMISC::CEntityId & userId )
{
	// WARNING : to avoid problems of guild deinstanciation, this should be called in the deleteChar method
	// lift lists should not be buggy in case of deinstanciation if lift sessions are managed correctly
	// WARNING : there will be a problem on player deletion. count flag the room as 'to be destroyed' and wait that nobody is in to actulally destroy it
	// WARNING : to avoid problems of guild deinstanciation, this should be called in the CGuild dtor.
	// lift lists should not be buggy in case of deinstanciation if lift sessions are managed correctly
	map<TAIAlias,IBuildingPhysical*>::iterator itBuilding = _BuildingPhysicals.begin();
	for (; itBuilding != _BuildingPhysicals.end(); ++itBuilding )
	{
		(*itBuilding).second->onPlayerDeletion(userId);
	}
}

//----------------------------------------------------------------------------
void CBuildingManager::registerGuild( EGSPD::TGuildId guildId, TAIAlias alias )
{
	H_AUTO(BM_RegisterGuild);
	CBuildingPhysicalGuild * building = dynamic_cast<CBuildingPhysicalGuild *>( getBuildingPhysicalsByAlias( alias ) );
	if ( building )
		building->addGuild( guildId );
	else
		nlwarning("<BUILDING> invalid building %u", building );
}

//----------------------------------------------------------------------------
void CBuildingManager::registerPlayer( CCharacter * user )
{
	nlassert(user);
	// register the player in the buildings of all his apartments
	vector<CBuildingPhysicalPlayer *> buildings;
	user->getRoomInterface().getBuildings( buildings );
	for ( uint i = 0; i < buildings.size(); i++ )
		registerApartmentDoors( user, buildings[i] );
}

//----------------------------------------------------------------------------
void CBuildingManager::registerApartmentDoors( CCharacter * user, const CBuildingPhysicalPlayer * home )
{
	nlassert(user);
	if ( home == NULL )
		return;

	// Classic+: the apartment opens from every apartment entrance of its town (the capitals have several): the owner is
	// registered (an empty room cell per room) in all of them, so the destination lists and the access checks need no change
	const_cast<CBuildingPhysicalPlayer *>(home)->addPlayer( user->getId() );
	const CApartmentTown * town = getApartmentTownOfBuilding( home );
	if ( town == NULL )
		return;
	for ( uint i = 0; i < town->Buildings.size(); ++i )
		town->Buildings[i]->addPlayer( user->getId() );
}

//----------------------------------------------------------------------------
void CBuildingManager::unregisterApartmentDoors( CCharacter * user, const CBuildingPhysicalPlayer * home )
{
	nlassert(user);
	if ( home == NULL )
		return;

	// the removal of a deleted character: its room cells go and the indices of the other owners stay right
	const_cast<CBuildingPhysicalPlayer *>(home)->onPlayerDeletion( user->getId() );
	const CApartmentTown * town = getApartmentTownOfBuilding( home );
	if ( town == NULL )
		return;
	for ( uint i = 0; i < town->Buildings.size(); ++i )
	{
		if ( town->Buildings[i] != home )
			town->Buildings[i]->onPlayerDeletion( user->getId() );
	}
}

//----------------------------------------------------------------------------
void CBuildingManager::removePlayerFromRoom( CCharacter * user )
{
#ifdef NL_DEBUG
	nlassert(user);
#endif

	CMirrorPropValueRO<TYPE_CELL> mirrorCell( TheDataset, user->getEntityRowId(), DSPropertyCELL );
	sint32 cell = mirrorCell;
	if ( !isRoomCell(cell) )
		return;
	uint idx = getRoomIdxFromCell( cell );
	if ( idx >= _RoomInstances.size() )
	{
		nlwarning("<BUILDING>%s cell %d is not a valid room ( count is  %u)", user->getId().toString().c_str(), cell,_RoomInstances.size() );
		return;
	}
	if ( !_RoomInstances[idx].Ptr )
	{
		nlwarning("<BUILDING>%s cell %d is not a valid room!", user->getId().toString().c_str(), cell);
		return;
	}
	// remove a reference from the room
	_RoomInstances[idx].Ptr->removeUser( user );
	// if there is nobody in the room, remove it
	if ( !_RoomInstances[idx].Ptr->isValid() )
	{
		delete _RoomInstances[idx].Ptr;
		_RoomInstances[idx].Ptr = NULL;
		_RoomInstances[idx].NextFreeId = _FirstFreeRoomId;
		_FirstFreeRoomId = idx;
	}
}

//----------------------------------------------------------------------------
IRoomInstance *  CBuildingManager::allocateRoom( sint32 & cellRet, BUILDING_TYPES::TBuildingType type)
{
	// update room vector
	if ( _FirstFreeRoomId >= _RoomInstances.size() )
		reallocRooms();
	uint idx = _FirstFreeRoomId;
	_FirstFreeRoomId = _RoomInstances[_FirstFreeRoomId].NextFreeId;
	cellRet = -2 - ( (sint32) idx << 1 );
	if ( type == BUILDING_TYPES::Common )
		_RoomInstances[idx].Ptr = new CRoomInstanceCommon;
	else if ( type == BUILDING_TYPES::Guild )
		_RoomInstances[idx].Ptr = new CRoomInstanceGuild;
	else if ( type == BUILDING_TYPES::Player )
		_RoomInstances[idx].Ptr = new CRoomInstancePlayer;
	else
	{
		nlwarning("<BUILDING>invalid room type %d",type);
		return NULL;
	}
	return _RoomInstances[idx].Ptr;
}


//----------------------------------------------------------------------------
inline void  CBuildingManager::reallocRooms()
{
	// here the current size of the vector is _FirstFreeBuildingId
	_RoomInstances.resize(_FirstFreeRoomId + _RoomAllocStep);

	// we init the new building as unset
	// if the GPMS is up we register the cells. There is code copy here because we want to avoid a test on the GPMS at each iteration
	if ( GPMSIsUp )
	{
		// on non-ring shards we ask the GPMS to setup indoor room instances
		if (!IsRingShard)
		{
			for (uint32 i = _FirstFreeRoomId; i < _RoomInstances.size(); i++)
			{
				_RoomInstances[i].NextFreeId =i+1 ;
				_RoomInstances[i].Ptr = NULL;
				//allocate the cell in GPMS ( here cell values must be > 0 )
				NLNET::CMessage msgout("CREATE_INDOOR_UNIT");
				sint32 cellId = -getRoomCellFromIdx(i);
				msgout.serial(cellId);
				sendMessageViaMirror ("GPMS", msgout);
			}
		}
	}
	else
	{
		for (uint32 i = _FirstFreeRoomId; i < _RoomInstances.size(); i++)
		{
			_RoomInstances[i].NextFreeId = i+1;
			_RoomInstances[i].Ptr = NULL;
		}
	}

}

//----------------------------------------------------------------------------
void CBuildingManager::triggerTeleport(CCharacter * user, uint16 index)
{
#ifdef NL_DEBUG
	nlassert(user);
#endif
	// find the user request
	TTriggerRequestCont::iterator it = _TriggerRequests.find( user->getEntityRowId() );
	if ( it == _TriggerRequests.end() )
	{
		nlwarning( "<BUILDING> char %s has no valid request",user->getId().toString().c_str() );
		return;
	}

	// the request ends when the GPMS reports that the user left the trigger, refuse it if he left unreported
	const double sqrDistance = CVector2d(user->getX() - (*it).second.EnterX, user->getY() - (*it).second.EnterY).sqrnorm();
	if (sqrDistance > s_MaxTriggerDistSquare * 1000.0 * 1000.0)
	{
		nlwarning("<BUILDING> char %s uses a lift %.1f m away from where he entered it", user->getId().toString().c_str(), sqrt(sqrDistance) * 0.001);
		removeTriggerRequest(user->getEntityRowId());
		return;
	}

	// check if sessions mactch between user and system
	uint16 session = 0;
	const uint16 destCount = (uint16)(*it).second.Entries.size();
	IDestination * currentDest = NULL;
	for ( uint i = 0; i < destCount; i++ )
	{
		// sum up all state counters to compute the session
		if ( (*it).second.Entries[i].Destination != currentDest )
		{
			currentDest = (*it).second.Entries[i].Destination;
			session += currentDest->getStateCounter();
		}
	}

	if ( session != (*it).second.Session )
	{
		CCharacter::sendDynamicSystemMessage(user->getEntityRowId(),"TELEPORT_BAD_SESSION");
		removeTriggerRequest(user->getEntityRowId());
		return;
	}

	// find the selected entry
	if ( index >= (*it).second.Entries.size() )
	{
		nlwarning( "<BUILDING> char %s : dest = %u, count = %u",user->getId().toString().c_str(), index, (*it).second.Entries.size() );
		removeTriggerRequest(user->getEntityRowId());
		return;
	}
	CTriggerRequestEntry & entry = (*it).second.Entries[index];
	IDestination * dest = entry.Destination;
	uint16 ownerIdx = entry.OwnerIndex;

	// remove the request
	eraseTriggerRequest(it);

	if ( !dest->isUserAllowed(user,ownerIdx) )
	{
		return;
	}

	// check if mounts are allowed
	if ( !dest->arePetsAllowed() )
	{
		user->forbidNearPetTp();
		if ( ! user->getEntityMounted().isNull() )
		{
			CCharacter::sendDynamicSystemMessage( user->getId(), "TELEPORT_NO_PET" );
			return;
		}
/*
		for ( uint i = 0; i < user->getPlayerPets().size(); i++ )
		{
			if ( user->getPlayerPets()[i].PetStatus == CPetAnimal::landscape )
			{
				CCharacter::sendDynamicSystemMessage( user->getId(), "TELEPORT_NO_PET" );
				return;
			}
		}
*/	}
	else
		user->allowNearPetTp();

	// reset database
//	user->_PropertyDatabase.setProp( "ASCENSOR:SESSION",0 );
	CBankAccessor_PLR::getASCENSOR().setSESSION(user->_PropertyDatabase,0 );
//	user->_PropertyDatabase.setProp( "ASCENSOR:PAGE_ID",0 );
	CBankAccessor_PLR::getASCENSOR().setPAGE_ID(user->_PropertyDatabase,0 );
	for ( uint i = 0; i < MaxEntryPerLiftPage; i++ )
	{
//		user->_PropertyDatabase.setProp( NLMISC::toString( "ASCENSOR:%u:ICON",i ),0 );
		CBankAccessor_PLR::getASCENSOR().getArray(i).setICON(user->_PropertyDatabase,0 );
//		user->_PropertyDatabase.setProp( NLMISC::toString( "ASCENSOR:%u:NAME",i), 0 );
		CBankAccessor_PLR::getASCENSOR().getArray(i).setNAME(user->_PropertyDatabase, 0 );
	}

	// get the destination zone
	const CTpSpawnZone * zone = CZoneManager::getInstance().getTpSpawnZone( dest->getSpawnZoneId(user) );
	if ( !zone )
	{
		nlwarning( "<BUILDING> char %s : invalid zone %u", user->getId().toString().c_str(), dest->getSpawnZoneId(user) );
		return;
	}

	// get destination coords from the zone
	sint32 x,y,z;
	float heading;
	zone->getRandomPoint( x,y,z, heading );

	// add a user to the room
	sint32 cellId;
	if ( dest->addUser(user,ownerIdx,cellId) )
	{
		// teleport the player
		if ( cellId )
		{
			user->tpWanted(x,y,z,true,heading,0xFF,cellId);
			if ( dest->isGuildRoomDestination() )
				PlayerManager.sendImpulseToClient(user->getId(), "GUILD:OPEN_INVENTORY");
		}
		else
			user->tpWanted(x,y,z,true,heading);
	}
	else
	{
		nlwarning("<BUILDING>%s error while getting destination cell id %s",user->getId().toString().c_str(), dest->getName().c_str() );
		//Note: what were these two lines for?
		//CMirrorPropValueRO<TYPE_CELL> mirrorValue( TheDataset, user->getEntityRowId(), DSPropertyCELL );
		//const sint32 oldCellId = mirrorValue;
		removePlayerFromRoom( user );
	}
}

//----------------------------------------------------------------------------
IBuildingPhysical * CBuildingManager::getBuildingPhysicalsByAlias( TAIAlias alias )
{
	std::map<TAIAlias,IBuildingPhysical*>::iterator it =  _BuildingPhysicals.find( alias );
	if ( it != _BuildingPhysicals.end() )
	{
		return (*it).second;
	}
	return NULL;
}

//----------------------------------------------------------------------------
IBuildingPhysical* CBuildingManager::getBuildingPhysicalsByName( const std::string & name )
{
	std::map<std::string,IBuildingPhysical*>::iterator it =  _BuildingPhysicalsName.find( name );
	if ( it != _BuildingPhysicalsName.end() )
	{
		if( (*it).second == NULL )
		{
			nlwarning("<BUILDING> NULL building in building maps. Checks should be done at init time");
			return NULL;
		}
		return (*it).second;
	}

	return NULL;
}

//----------------------------------------------------------------------------
uint16 CBuildingManager::getDefaultExitZone( sint32 cellId )
{
	IRoomInstance* room = getRoomInstanceFromCell( cellId );
	if ( !room )
		return InvalidSpawnZoneId;
	return room->getBuilding()->getDefaultExitSpawn();
}

//----------------------------------------------------------------------------
const CBuildingManager::CApartmentTown * CBuildingManager::getApartmentTown( const CSheetId & sheet ) const
{
	for ( uint i = 0; i < _ApartmentTowns.size(); ++i )
	{
		if ( _ApartmentTowns[i].Sheet == sheet )
			return &_ApartmentTowns[i];
	}
	return NULL;
}

//----------------------------------------------------------------------------
const CBuildingManager::CApartmentTown * CBuildingManager::getApartmentTownOfBuilding( const CBuildingPhysicalPlayer * building ) const
{
	if ( building == NULL )
		return NULL;
	for ( uint i = 0; i < _ApartmentTowns.size(); ++i )
	{
		const vector<CBuildingPhysicalPlayer *> & buildings = _ApartmentTowns[i].Buildings;
		if ( find( buildings.begin(), buildings.end(), building ) != buildings.end() )
			return &_ApartmentTowns[i];
	}
	return NULL;
}

//----------------------------------------------------------------------------
CBuildingPhysicalGuild * CBuildingManager::parseGuildCaretaker( const std::string & script )
{
	CBuildingPhysicalGuild * dest = dynamic_cast<CBuildingPhysicalGuild*>( getBuildingPhysicalsByName( script ) );
	if ( !dest )
	{
		nlwarning("<BUILDING>invalid building instance in a caretaker '%s'", script.c_str());
		return NULL;
	}
	return dest;
}

//----------------------------------------------------------------------------
CBuildingPhysicalPlayer * CBuildingManager::parsePlayerCaretaker( const std::string & script )
{
	CBuildingPhysicalPlayer * dest = dynamic_cast<CBuildingPhysicalPlayer*>( getBuildingPhysicalsByName( script ) );
	if ( !dest )
	{
		nlwarning("<BUILDING>invalid building instance in a caretaker '%s'", script.c_str());
		return NULL;
	}
	return dest;
}

//----------------------------------------------------------------------------
void CBuildingManager::buildBuildingTradeList(const NLMISC::CEntityId & userId, uint16 session)
{
	H_AUTO(CBuildingManager_buildTradeGuildOptions);

	// Get the player
	CCharacter * user = PlayerManager.getChar( userId );
	if ( !user )
	{
		nlwarning("<BUILDING> invalid user %s", userId.toString().c_str());
		return;
	}
	user->setAfkState(false);

	// start a new trade session
	user->setCurrentTradeSession(session);

	// start a bot chat, startBotChat refuses an invalid target or one that does not offer it, and tells the client
	CCreature * bot = CreatureManager.getCreature(user->getTarget());
	if (bot != NULL && bot->getOutpostBuilding())
		bot = user->startBotChat( BOTCHATTYPE::TradeOutpostBuilding );
	else
		bot = user->startBotChat( BOTCHATTYPE::TradeBuildingOptions );
	if (!bot)
		return;

	// build the list
	vector< CTradePhrase > & tradeList =  user->currentPhrasesTradeList();
	tradeList.clear();

	bool enableBuildingLossWarning = false;

	// *** if the bot sells guild building options
	if ( bot->getGuildBuilding() && user->getGuildId() != 0 )
	{
		CGuild * guild = CGuildManager::getInstance()->getGuildFromId( user->getGuildId() );
		if (!guild)
		{
			nlwarning("user %s has an invalid guild %u", userId.toString().c_str(), user->getGuildId() );
			return;
		}

		bool canBuyBuilding = true;

		if ( guild->getBuilding() != CAIAliasTranslator::Invalid )
		{
			// check rolemasters : they are sold if the guild don't own them already
//			for ( uint i = 0; i < EGSPD::CSPType::EndSPType; i++ )
//			{
//				// if role master is not there, propose it
//				if ( guild->hasRoleMaster( (EGSPD::CSPType::TSPType) i ) )
//				{
//					CTradePhrase tradePhrase;
//					tradePhrase.SheetId = _RoleMasterSheets[i];
//					tradeList.push_back( tradePhrase );
//				}
//			}

			IBuildingPhysical * building = getBuildingPhysicalsByAlias( guild->getBuilding() );
			if (building != NULL)
			{
				if (building->getAlias() == bot->getGuildBuilding()->getAlias())
					canBuyBuilding = false;
				else
					enableBuildingLossWarning = true;
			}
		}

		if (canBuyBuilding)
		{
			CTradePhrase tradePhrase;
			tradePhrase.SheetId = _GuildBuildingSheet;
			tradeList.push_back( tradePhrase );
		}
	}

	// *** if the bot sells player building options
	if ( bot->getPlayerBuilding() )
	{
		// one apartment per nation (continent)
		const CBuildingPhysicalPlayer * home = bot->getPlayerBuilding();
		const CONTINENT::TContinent continent = CPlayerRoomInterface::getBuildingContinent( home );
		const CBuildingPhysicalPlayer * ownedBuilding = user->getRoomInterface().getBuilding( continent );

		// Classic+ tiered prices: the client shows this price instead of the one of the sheet (a new apartment, or the
		// move of the one of the nation, which costs the base price)
		const CStaticItem * buildingForm = CSheets::getForm( _PlayerBuildingSheet );
		if ( buildingForm != NULL && buildingForm->GuildOption != NULL )
			user->setRoomNextPriceDb( user->getRoomInterface().getPurchasePrice( home, buildingForm->GuildOption->MoneyCost ) );

		// Classic+: every town of the nation, the one that holds the apartment too (buying it is refused)
		bool townListed = false;
		for ( uint i = 0; i < _ApartmentTowns.size(); ++i )
		{
			if ( CPlayerRoomInterface::getBuildingContinent( _ApartmentTowns[i].Buildings[0] ) != continent )
				continue;
			CTradePhrase tradePhrase;
			tradePhrase.SheetId = _ApartmentTowns[i].Sheet;
			tradePhrase.Available = ( ownedBuilding == NULL || getApartmentTownOfBuilding( ownedBuilding ) != &_ApartmentTowns[i] );
			tradeList.push_back( tradePhrase );
			townListed = true;
		}

		// a caretaker of no known town: the apartment of its building, unless the nation's one is already owned
		if ( !townListed && ownedBuilding == NULL )
		{
			CTradePhrase tradePhrase;
			tradePhrase.SheetId = _PlayerBuildingSheet;
			tradeList.push_back( tradePhrase );
		}
	}

	// *** if the bot sells outpost building options
	if (bot->getOutpostBuilding() != NULL)
	{
		const COutpostBuilding *pOB = bot->getOutpostBuilding();
		const COutpost *pO = pOB->getParent();
		if ((pOB != NULL) && (pO != NULL))
		{
			const CStaticOutpostBuilding *pSOB = pOB->getStaticData();
			for (uint i = 0; i < pSOB->Upgrade.size(); ++i)
			{
				CTradePhrase tradePhrase;
				tradePhrase.SheetId = pSOB->Upgrade[i];
				// Check we can effectively build this building
				if (pO->canConstructBuilding(pSOB->Upgrade[i], pOB))
					tradeList.push_back( tradePhrase );
			}
		}
	}

	// *** lets fill the selling pages
	if( !tradeList.empty() )
	{
		// get nb of pages for trade list
		nlassert(NB_SLOT_PER_PAGE > 0);
		const uint16 nbPages = (uint16)ceil( double(tradeList.size()) / NB_SLOT_PER_PAGE );
		for (uint i = 0 ; i < nbPages ; ++i)
			user->addTradePageToUpdate(i);
		user->fillTradePage(session, enableBuildingLossWarning);
	}
	else
	{
		if (bot->getOutpostBuilding() != NULL)
		{
			CCharacter::sendDynamicSystemMessage( user->getId(), "EGS_CANT_CONSTRUCT_ANYTHING" );
			user->fillTradePage(session);
		}
		else
		{
			CCharacter::sendDynamicSystemMessage( user->getId(), "EGS_CANT_SELL_ANYTHING" );
		}
	}
}

//----------------------------------------------------------------------------
void CBuildingManager::buyBuildingOption(const NLMISC::CEntityId & userId, uint8 idx)
{
	// item log context
	TLogContext_Item_BuyGuildOption	itemCtx(userId);

	// get all trade parameters
	CCharacter * user = PlayerManager.getChar(userId);
	if ( !user )
	{
		nlwarning("<BUILDING> Invalid char %s",userId.toString().c_str());
		return;
	}
	user->setAfkState(false);

	if ((user->getBotChatType() != (uint8)BOTCHATTYPE::TradeBuildingOptions) &&
		(user->getBotChatType() != (uint8)BOTCHATTYPE::TradeOutpostBuilding))
	{
		nlwarning("<BUILDING> char %s is not trading guild options or outpost building!!",userId.toString().c_str());
		return;
	}

	const vector<CTradePhrase> & phrases = user->currentPhrasesTradeList();
	if ( idx >= phrases.size() )
	{
		nlwarning("<BUILDING> char %s, idx = %u, count = %u",userId.toString().c_str(),idx,phrases.size());
		return;
	}

	const CStaticItem * form = CSheets::getForm( phrases[idx].SheetId );
	if ( form == NULL )
	{
		// ok this is not an item it could be an outpost building
		const CStaticOutpostBuilding *pSOB = CSheets::getOutpostBuildingForm(phrases[idx].SheetId);
		if (pSOB == NULL)
		{
			nlwarning("<BUILDING> char %s, idx = %u, count = %u. sheet %s is invalid",userId.toString().c_str(),idx,phrases.size(),phrases[idx].SheetId.toString().c_str());
			return;
		}

		CGuildMemberModule *pGuildMember;
		if (user->getModuleParent().getModule(pGuildMember))
			pGuildMember->buyOutpostBuilding(phrases[idx].SheetId);
		return;
	}
	if ( form->GuildOption == NULL )
	{
		nlwarning("<BUILDING> char %s, idx = %u, count = %u. sheet %s has no Guild Option",userId.toString().c_str(),idx,phrases.size(),phrases[idx].SheetId.toString().c_str());
		return;
	}
	if ( form->GuildOption->Type == GUILD_OPTION::PlayerMainBuilding )
	{
		CCreature * bot = CreatureManager.getCreature( user->getCurrentInterlocutor() );
		if ( !bot )
		{
			nlwarning("<BUILDING> char %s no interlocutor",userId.toString().c_str());
			return;
		}
		if ( !bot->getPlayerBuilding() )
		{
			nlwarning("<BUILDING> char %s, bot does not sell a player building",userId.toString().c_str());
			return;
		}
		buyPlayerBuilding( user, bot, form, phrases[idx].SheetId );
	}
	else
	{
		CGuildMemberModule * module;
		if ( user->getModuleParent().getModule( module ) )
			module->buyGuildOption( form );
	}
}

//----------------------------------------------------------------------------
bool CBuildingManager::buyPlayerBuilding( CCharacter * user, CCreature * bot, const CStaticItem * form, const CSheetId & sheet )
{
	nlassert( user && bot && form && form->GuildOption && bot->getPlayerBuilding() );
	const NLMISC::CEntityId & userId = user->getId();

	// Classic+: the building of the apartment. A town of the nation of the bot: the building of the bot if it is one of the town's,
	// else the canonical one. The sheet of the old data (no town) is the building of the bot.
	CBuildingPhysicalPlayer * home = const_cast<CBuildingPhysicalPlayer*>( bot->getPlayerBuilding() );
	CBuildingPhysicalPlayer * target = home;
	const CApartmentTown * town = getApartmentTown( sheet );
	if ( town != NULL )
	{
		if ( CPlayerRoomInterface::getBuildingContinent( town->Buildings[0] ) != CPlayerRoomInterface::getBuildingContinent( home ) )
		{
			nlwarning("<BUILDING> char %s asks for an apartment of another nation than the caretaker's", userId.toString().c_str());
			return false;
		}
		target = ( find( town->Buildings.begin(), town->Buildings.end(), home ) != town->Buildings.end() ) ? home : town->Buildings[0];
	}

	// Classic+: one apartment per nation. The one of this town is not sold again (it would only wipe its storage), the one
	// of another town is moved here, with its storage.
	const CONTINENT::TContinent continent = CPlayerRoomInterface::getBuildingContinent( target );
	const CBuildingPhysicalPlayer * owned = user->getRoomInterface().getBuilding( continent );
	if ( owned != NULL && ( town == NULL || getApartmentTownOfBuilding( owned ) == town ) )
	{
		CCharacter::sendDynamicSystemMessage( userId, "PLAYER_BUILDING_ALREADY_OWNED" );
		return false;
	}

	// Classic+ tiered prices (the base price for a move), computed before the apartments change
	const uint64 price = user->getRoomInterface().getPurchasePrice( target, form->GuildOption->MoneyCost );
	if ( user->getMoney() < price )
	{
		nlwarning("<BUILDING> char %s not enough money (price %" NL_I64 "u)",userId.toString().c_str(),price);
		SM_STATIC_PARAMS_1(moneyParams, STRING_MANAGER::money);
		moneyParams[0].Money = price;
		CCharacter::sendDynamicSystemMessage( userId, "PLAYER_BUILDING_NOT_ENOUGH_MONEY", moneyParams);
		return false;
	}
	sint32 fame = CFameInterface::getInstance().getFameIndexed( userId, bot->getForm()->getFaction());
	if ( fame < MinFameToBuyPlayerBuilding )
	{
		SM_STATIC_PARAMS_2(params, STRING_MANAGER::integer, STRING_MANAGER::race);
		params[0].Int = MinFameToBuyPlayerBuilding;
		params[1].Enum = bot->getRace();
		CCharacter::sendDynamicSystemMessage( userId, "PLAYER_BUILDING_BAD_FAME", params);
		return false;
	}
	if ( owned != NULL )
		user->getRoomInterface().setBuilding( user, target ); // keeps the storage
	else
		user->getRoomInterface().init( user, target );
	user->spendMoney( price );
	// the price of the next purchase from this vendor
	user->setRoomNextPriceDb( user->getRoomInterface().getPurchasePrice( home, form->GuildOption->MoneyCost ) );
	return true;
}

//----------------------------------------------------------------------------
void CBuildingManager::buyBuilding(const NLMISC::CEntityId & userId, TAIAlias alias)
{
	CCharacter * user = PlayerManager.getChar(userId);
	user->getRoomInterface().init( user, dynamic_cast<CBuildingPhysicalPlayer*>(getBuildingPhysicalsByAlias(alias)) );
}
