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
#include "mission_step_template.h"
#include "mission_manager/mission_template.h"
#include "mission_log.h"
#include "mission_manager/mission_parser.h"
#include "mission_manager/ai_alias_translator.h"
#include "egs_mirror.h"
#include "primitives_parser.h"
#include "egs_sheets/egs_sheets.h"
#include "player_manager/character.h"
#include "game_item_manager/game_item.h"


using namespace std;
using namespace NLMISC;

/***************************************************************************************************
Steps linked with items
	-forage
	-craft
	-buy
	-sell
***************************************************************************************************/

bool	IMissionStepItem::buildStep( uint32 line, const std::vector< std::string > & script, CMissionGlobalParsingData & globalData, CMissionSpecificParsingData & missionData )
{	
	_SourceLine = line;
	bool ret = true;
	if ( script.size() < 2 )
	{
		MISLOGSYNTAXERROR("<item> [<quantity>][<quality>] *[; <item> [<quantity>][<quality>]]");
		return false;
	}
	else
	{
		std::vector< std::string > subs;
		NLMISC::splitString( script[1],";", subs );
		bool qualityFound = false;
		bool qualityNotFound = false;
		for ( uint i = 0; i < subs.size(); i++ )
		{
			std::vector< std::string > args;
			CMissionParser::tokenizeString( subs[i]," \t", args );
			if ( args.size() < 1 || args.size() > 3 )
			{
				ret = false;
				MISLOGSYNTAXERROR("<item> [<quantity>][<quality>] *[; <item> [<quantity>][<quality>]]");
				return false;
			}
			CSubStep subStep;
			subStep.Sheet = CSheetId( args[0] + ".sitem" );
			missionData.ChatParams.push_back( make_pair( args[0], STRING_MANAGER::item ) );
			if ( args.size() > 1 )
				NLMISC::fromString(args[1], subStep.Quantity);
			else
				subStep.Quantity = 1;

			if ( args.size() == 3 )
			{
				NLMISC::fromString(args[2], subStep.Quality);
				qualityFound = true;
			}
			else
			{
				subStep.Quality = 0;
				qualityNotFound = true;
			}
			if ( subStep.Sheet == CSheetId::Unknown )
			{
				ret = false;
				MISLOGERROR1("invalid sheet %s", args[0].c_str());
			}
			else
			{
				_SubSteps.push_back( subStep );
			}
		}
		if ( qualityFound && qualityNotFound )
		{
			ret = false;
			MISLOGERROR("step mixing steps mixing quality and quantity");
		}
		return ret;
	}
}
	
void IMissionStepItem::getInitState( std::vector<uint32>& ret )
{
	ret.clear();
	ret.resize( _SubSteps.size() );
	for ( uint i = 0; i < _SubSteps.size(); i++ )
	{
		ret[i] = _SubSteps[i].Quantity;
	}
}
	
void IMissionStepItem::getNeededItems(const std::vector<uint32>& subStepStates, std::vector<CNeededItem>& items) const
{
	for ( uint i = 0; i < _SubSteps.size() && i < subStepStates.size(); i++ )
	{
		if ( _SubSteps[i].Sheet == CSheetId::Unknown )
			continue;
		CNeededItem item;
		item.Sheet = _SubSteps[i].Sheet;
		item.Quantity = _SubSteps[i].Quantity;
		item.Done = subStepStates[i] < item.Quantity ? item.Quantity - subStepStates[i] : 0;
		item.Quality = _SubSteps[i].Quality;
		items.push_back( item );
	}
}

inline void IMissionStepItem::getTextParams(uint & nbSubSteps, TVectorParamCheck& retParams, const std::vector<uint32>& subStepStates)
{
	nlassert( _SubSteps.size() == subStepStates.size() );
	for ( uint i  = 0; i < subStepStates.size();i++ )
	{
		if ( subStepStates[i] != 0 )
		{
			nbSubSteps++;
			retParams.push_back(STRING_MANAGER::TParam());
			retParams.back().Type = STRING_MANAGER::item;
			retParams.back().SheetId = _SubSteps[i].Sheet;
		
			retParams.push_back(STRING_MANAGER::TParam());
			retParams.back().Type = STRING_MANAGER::integer;
			retParams.back().Int = subStepStates[i];
		
			if ( _SubSteps[i].Quality )
			{
				retParams.push_back(STRING_MANAGER::TParam());
				retParams.back().Type = STRING_MANAGER::integer;
				retParams.back().Int = _SubSteps[i].Quality;
			}
		}
	}
}
	

// Classic+: a loot_mp / loot_item / forage step only counts the loot events, so a player who already carries the
// items would be stuck at 0. When the step is activated (mission taken, previous step done, login), the items of
// the main entity's bag (sheet equal, quality high enough) count as done: the remaining count of each sub step goes
// down to (quantity needed - items in the bag), never up, so a login with some progress already made does not count
// the same items again. The count goes through events, so the normal completion path runs (next step, journal,
// give_item). Items are not consumed. A team or guild mission only counts the bag of its main entity.
void IMissionStepItem::queueBagItems(CMission* inst, uint32 stepIndex, std::list< CMissionEvent * > & eventList, CMissionEvent::TMissionEventType type)
{
	if ( !inst )
		return;
	CCharacter * user = inst->getMainEntity();
	if ( !user )
		return;
	CInventoryPtr bag = user->getInventory( INVENTORIES::bag );
	if ( bag == NULL )
		return;
	const EGSPD::CActiveStepPD * step = inst->getSteps( stepIndex + 1 );
	if ( !step )
		return;

	uint subIdx = 0;
	for ( std::map<uint32, EGSPD::CActiveStepStatePD>::const_iterator it = step->getStates().begin(); it != step->getStates().end() && subIdx < _SubSteps.size(); ++it, ++subIdx )
	{
		const CSubStep & sub = _SubSteps[subIdx];
		const uint32 state = (*it).second.getState();
		if ( state == 0 || sub.Sheet == CSheetId::Unknown )
			continue;

		uint32 inBag = 0;
		for ( uint32 j = 0; j < bag->getSlotCount(); j++ )
		{
			CGameItemPtr item = bag->getItem( j );
			if ( item != NULL && item->getSheetId() == sub.Sheet && item->quality() >= sub.Quality )
				inBag += item->getStackSize();
		}

		const uint32 wanted = sub.Quantity > inBag ? sub.Quantity - inBag : 0;
		if ( state <= wanted )
			continue;
		const uint32 count = state - wanted;
		switch ( type )
		{
		case CMissionEvent::LootRm:
			eventList.push_back( new CMissionEventLootRm( sub.Sheet, count, sub.Quality ) );
			break;
		case CMissionEvent::LootItem:
			eventList.push_back( new CMissionEventLootItem( sub.Sheet, count, sub.Quality ) );
			break;
		case CMissionEvent::Forage:
			eventList.push_back( new CMissionEventForage( sub.Sheet, count, sub.Quality ) );
			break;
		default:
			break;
		}
	}
}


// ----------------------------------------------------------------------------
class CMissionStepForage : public IMissionStepItem
{
	void onActivation(CMission* inst,uint32 stepIndex, std::list< CMissionEvent * > & eventList) NL_OVERRIDE { queueBagItems(inst, stepIndex, eventList, CMissionEvent::Forage); }

	uint processEvent( const TDataSetRow & userRow, const CMissionEvent & event,uint subStepIndex,const TDataSetRow & giverRow ) NL_OVERRIDE
	{
		if ( event.Type == CMissionEvent::Forage )
		{
			CMissionEventForage & eventSpe = (CMissionEventForage&)event;
			if ( eventSpe.Sheet == _SubSteps[subStepIndex].Sheet && eventSpe.Quality >= _SubSteps[subStepIndex].Quality )
			{
				LOGMISSIONSTEPSUCCESS("forage");
				return eventSpe.Quantity;
			}
		}
		return 0;
	}

	virtual void getTextParams( uint & nbSubSteps, const std::string* & textPtr,TVectorParamCheck& retParams, const std::vector<uint32>& subStepStates) NL_OVERRIDE
	{
		IMissionStepItem::getTextParams(nbSubSteps, retParams, subStepStates);
		static const std::string stepText = "MIS_FORAGE_";
		textPtr = &stepText;
	}

	MISSION_STEP_GETNEWPTR(CMissionStepForage)
};
MISSION_REGISTER_STEP(CMissionStepForage,"forage")


// ----------------------------------------------------------------------------
class CMissionStepLootItem : public IMissionStepItem
{
	void onActivation(CMission* inst,uint32 stepIndex, std::list< CMissionEvent * > & eventList) NL_OVERRIDE { queueBagItems(inst, stepIndex, eventList, CMissionEvent::LootItem); }
	uint processEvent( const TDataSetRow & userRow, const CMissionEvent & event,uint subStepIndex,const TDataSetRow & giverRow ) NL_OVERRIDE
	{
		if ( event.Type == CMissionEvent::LootItem )
		{
			CMissionEventLootItem & eventSpe = (CMissionEventLootItem&)event;
			if ( eventSpe.Sheet == _SubSteps[subStepIndex].Sheet && eventSpe.Quality >= _SubSteps[subStepIndex].Quality )
			{
				LOGMISSIONSTEPSUCCESS("loot_item");
				return eventSpe.Quantity;
			}
		}
		return 0;
	}
	
	virtual void getTextParams( uint & nbSubSteps, const std::string* & textPtr,TVectorParamCheck& retParams, const std::vector<uint32>& subStepStates) NL_OVERRIDE
	{
		IMissionStepItem::getTextParams(nbSubSteps, retParams, subStepStates);
		static const std::string stepText = "MIS_LOOT_ITEM_";
		textPtr = &stepText;
	}

	MISSION_STEP_GETNEWPTR(CMissionStepLootItem)
};
MISSION_REGISTER_STEP(CMissionStepLootItem,"loot_item")


// ----------------------------------------------------------------------------
uint CMissionStepLootRm::processEvent( const TDataSetRow & userRow, const CMissionEvent & event,uint subStepIndex,const TDataSetRow & giverRow )
{
	if ( event.Type == CMissionEvent::LootRm )
	{
		CMissionEventLootRm & eventSpe = (CMissionEventLootRm&)event;
		if ( eventSpe.Sheet == _SubSteps[subStepIndex].Sheet && eventSpe.Quality >= _SubSteps[subStepIndex].Quality )
		{
			LOGMISSIONSTEPSUCCESS("loot_mp");
			return eventSpe.Quantity;
		}
	}
	return 0;
}

void CMissionStepLootRm::getTextParams( uint & nbSubSteps, const std::string* & textPtr,TVectorParamCheck& retParams, const std::vector<uint32>& subStepStates)
{
	IMissionStepItem::getTextParams(nbSubSteps, retParams, subStepStates);
	static const std::string stepText = "MIS_LOOT_MP_";
	textPtr = &stepText;
}
MISSION_REGISTER_STEP(CMissionStepLootRm,"loot_mp")


// ----------------------------------------------------------------------------
class CMissionStepCraft : public IMissionStepItem
{
	uint processEvent( const TDataSetRow & userRow, const CMissionEvent & event,uint subStepIndex,const TDataSetRow & giverRow ) NL_OVERRIDE
	{
		if ( event.Type == CMissionEvent::Craft )
		{
			CMissionEventCraft & eventSpe = (CMissionEventCraft&)event;
			if ( eventSpe.Sheet == _SubSteps[subStepIndex].Sheet && 
				eventSpe.Quality >= _SubSteps[subStepIndex].Quality )
			{
				LOGMISSIONSTEPSUCCESS("craft");
				return eventSpe.Quantity;
			}
		}
		return 0;
	}
	
	virtual void getTextParams( uint & nbSubSteps, const std::string* & textPtr,TVectorParamCheck& retParams, const std::vector<uint32>& subStepStates) NL_OVERRIDE
	{
		IMissionStepItem::getTextParams(nbSubSteps, retParams, subStepStates);
		static const std::string stepText = "MIS_CRAFT_";
		textPtr = &stepText;
	}

	MISSION_STEP_GETNEWPTR(CMissionStepCraft)
};
MISSION_REGISTER_STEP(CMissionStepCraft,"craft")


// ----------------------------------------------------------------------------
class CMissionStepBuyItem : public IMissionStepItem
{
	virtual bool	buildStep( uint32 line, const std::vector< std::string > & script, CMissionGlobalParsingData & globalData, CMissionSpecificParsingData & missionData ) NL_OVERRIDE
	{	
		_SourceLine = line;
		_HasBot = false;
		_Bot = CAIAliasTranslator::Invalid;
		if ( !IMissionStepItem::buildStep(line, script,globalData,missionData) )
			return false;
		if ( script.size() == 3 )
		{
			_HasBot = true;;
			if ( !CMissionParser::parseBotName(script[2],_Bot,missionData) )
				return false;
		}
		return true;
	}
	
	uint processEvent( const TDataSetRow & userRow, const CMissionEvent & event,uint subStepIndex,const TDataSetRow & giverRow ) NL_OVERRIDE
	{
		if ( event.Type == CMissionEvent::BuyItem )
		{
			CMissionEventBuyItem & eventSpe = (CMissionEventBuyItem&)event;
			if ( eventSpe.Sheet == _SubSteps[subStepIndex].Sheet && eventSpe.Quality >= _SubSteps[subStepIndex].Quality )
			{
				if ( _HasBot )
				{
					if ( _Bot != CAIAliasTranslator::Invalid )
					{
						const CEntityId & eId = CAIAliasTranslator::getInstance()->getEntityId( _Bot );
						if ( eId == CEntityId::Unknown )
						{
							LOGMISSIONSTEPERROR("buy : invalid npc alias '" + CPrimitivesParser::aliasToString(_Bot) + "'");
							return 0;
						}
						if ( getEntityIdFromRow(eventSpe.TargetEntity) != eId )
							return 0;
					}
					else
					{
						if ( eventSpe.TargetEntity != giverRow )
							return 0;
					}
				}
				LOGMISSIONSTEPSUCCESS("buy");
				return eventSpe.Quantity;
			}
		}
		return 0;
	}
	
	virtual void getTextParams( uint & nbSubSteps, const std::string* & textPtr,TVectorParamCheck& retParams, const std::vector<uint32>& subStepStates) NL_OVERRIDE
	{
		IMissionStepItem::getTextParams(nbSubSteps, retParams, subStepStates);
		static const std::string stepText = "MIS_BUY_";
		static const std::string stepTextNpc = "MIS_BUY_NPC_";
		if ( _HasBot )
		{
			STRING_MANAGER::TParam param;
			param.Type = STRING_MANAGER::bot;

			if ( _Bot != CAIAliasTranslator::Invalid )
				param.Int = _Bot;
			else
				param.Identifier = "giver";
			retParams.push_back(param);
			textPtr = &stepTextNpc;
		}
		else
			textPtr = &stepText;
	}
	
	virtual TAIAlias getInvolvedBot(bool& invalidIsGiver) const NL_OVERRIDE { invalidIsGiver=true; return _Bot; }

	bool _HasBot;
	TAIAlias _Bot;

	MISSION_STEP_GETNEWPTR(CMissionStepBuyItem)
};
MISSION_REGISTER_STEP(CMissionStepBuyItem,"buy")


// ----------------------------------------------------------------------------
class CMissionStepSellItem : public IMissionStepItem
{
	virtual bool	buildStep( uint32 line, const std::vector< std::string > & script, CMissionGlobalParsingData & globalData, CMissionSpecificParsingData & missionData ) NL_OVERRIDE
	{	
		_SourceLine = line;
		_HasBot = false;
		_Bot = CAIAliasTranslator::Invalid;
		if ( !IMissionStepItem::buildStep(line, script,globalData,missionData) )
			return false;
		if ( script.size() == 3 )
		{
			_HasBot = true;;
			if ( !CMissionParser::parseBotName(script[2],_Bot,missionData) )
				return false;
		}
		return true;
	}
	
	uint processEvent( const TDataSetRow & userRow, const CMissionEvent & event,uint subStepIndex,const TDataSetRow & giverRow ) NL_OVERRIDE
	{
		if ( event.Type == CMissionEvent::SellItem )
		{
			CMissionEventSellItem & eventSpe = (CMissionEventSellItem&)event;
			if ( eventSpe.Sheet == _SubSteps[subStepIndex].Sheet && eventSpe.Quality >= _SubSteps[subStepIndex].Quality )
			{
				if ( _HasBot )
				{
					if ( _Bot != CAIAliasTranslator::Invalid )
					{
						const CEntityId & eId = CAIAliasTranslator::getInstance()->getEntityId( _Bot );
						if ( eId == CEntityId::Unknown )
						{
							LOGMISSIONSTEPERROR("sell : invalid bot alias '" + CPrimitivesParser::aliasToString(_Bot) + "'");
							return 0;
						}
						if ( getEntityIdFromRow(eventSpe.TargetEntity) != eId )
							return 0;
					}
					else
					{
						if ( eventSpe.TargetEntity != giverRow )
							return 0;
					}
				}
				LOGMISSIONSTEPSUCCESS("sell");				
				return eventSpe.Quantity;
			}
		}
		return 0;
	}
	
	virtual void getTextParams( uint & nbSubSteps, const std::string* & textPtr,TVectorParamCheck& retParams, const std::vector<uint32>& subStepStates) NL_OVERRIDE
	{
		IMissionStepItem::getTextParams(nbSubSteps,retParams, subStepStates);
		static const std::string stepText = "MIS_SELL_";
		static const std::string stepTextNpc = "MIS_SELL_NPC_";
		if ( _HasBot )
		{
			STRING_MANAGER::TParam param;
			param.Type = STRING_MANAGER::bot;

			if ( _Bot != CAIAliasTranslator::Invalid )
				param.Int = _Bot;
			else
				param.Identifier = "giver";
			
			retParams.push_back(param);
			textPtr = &stepTextNpc;
		}
		else
			textPtr = &stepText;
	}
	
	virtual TAIAlias getInvolvedBot(bool& invalidIsGiver) const NL_OVERRIDE { invalidIsGiver=true; return _Bot; }

	bool _HasBot;
	TAIAlias _Bot;

	MISSION_STEP_GETNEWPTR(CMissionStepSellItem)
};
MISSION_REGISTER_STEP(CMissionStepSellItem,"sell")
