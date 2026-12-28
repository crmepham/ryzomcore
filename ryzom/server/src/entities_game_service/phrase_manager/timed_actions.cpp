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
#include "timed_actions.h"
#include "player_manager/character.h"
#include "mission_manager/mission_manager.h"
#include "player_manager/player_manager.h"
#include "player_manager/achievement_manager.h"
#include "entity_manager/entity_manager.h"
#include "phrase_utilities_functions.h"
#include "timed_action_phrase.h"
#include "player_manager/player.h"
#include "phrase_manager/s_effect.h"
#include "phrase_manager/phrase_manager.h"
#include "pvp_manager/pvp_manager_2.h"
#include "phrase_manager/phrase_utilities_functions.h"
#include "server_share/r2_vision.h"

#include "egs_sheets/egs_sheets.h"
#include "player_manager/teleporter_manager.h"
#include "zone_manager.h"
//
#include "nel/net/message.h"

#include "game_share/visual_fx.h"
#include "game_share/magic_fx.h"
#include "game_share/item_family.h"
#include "game_share/skills.h"
#include "game_share/animals_orders.h"
#include "creature_manager/creature.h"
#include "creature_manager/creature_manager.h"
#include "progression/progression_pve.h"
#include "entities_game_service.h"
#include "egs_variables.h"
#include "egs_mirror.h"
#include "ai_share/ai_event_report.h"

using namespace std;
using namespace NLMISC;
using namespace NLNET;
using namespace	PHRASE_UTILITIES;

NL_INSTANCE_COUNTER_IMPL(CTimedAction);

extern CRandom RandomGenerator;

//-----------------------------------------------
bool CTimedAction::testCancelOnHit( sint32 attackSkillValue, CEntityBase * attacker, CEntityBase * defender)
{
	// get defender defense skill
	sint32 defenderValue;
	if ( defender->getId().getType() == RYZOMID::player )
	{
		CCharacter *pC = dynamic_cast<CCharacter*> (defender);
		if (!pC)
		{
			nlwarning("Entity %s type is player but dynamic_cast in CCharacter * returns NULL ?!", defender->getId().toString().c_str());
			return false;
		}
		defenderValue = pC->getSkillValue(pC->getBestSkill());
	}
	else
	{
		const CStaticCreatures * form = defender->getForm();
		if ( !form )
		{
			nlwarning( "<MAGIC>invalid creature form %s in entity %s", defender->getType().toString().c_str(), defender->getId().toString().c_str() );
			return false;
		}	
		defenderValue = form->getAttackLevel();
	}
	
	//test if the spell is broken
	const uint8 chances = CStaticSuccessTable::getSuccessChance( SUCCESS_TABLE_TYPE::BreakCastResist, defenderValue - attackSkillValue);
	const uint8 roll = (uint8) RandomGenerator.rand(99);
	
	if ( roll >= chances )
		return true;
	else
		return false;
}

/*******************************************************************************/

//-----------------------------------------------
bool CTPTimedAction::validate(CTimedActionPhrase *phrase, CEntityBase *actor)
{
	if (!actor || !actor->canEntityUseAction() )
		return false;

	return true;
}

//-----------------------------------------------
void CTPTimedAction::applyAction(CTimedActionPhrase *phrase, CEntityBase *actor)
{
	BOMB_IF(!actor, "Actor is NULL", return);

	// must be used by a player
	CCharacter *character = dynamic_cast<CCharacter *> (actor);
	if (!character)
	{
		nlwarning("Error, cannot cast actor in CCharacter *, actor Id %s", actor->getId().toString().c_str());
		return;
	}

	const CSheetId ticket = character->getTpPendingDest();
	if (ticket == CSheetId::Unknown)
		return;
	clearTpFx(actor);
	character->setTpPendingDest(CSheetId::Unknown);

	// the ticket stays in the bag: it gives the landing point and the price of the destination
	// (it can have been destroyed while casting)
	const CStaticItem *form = CSheets::getForm(ticket);
	if (form == NULL || form->Family != ITEMFAMILY::TELEPORT || !character->ownsTeleportTicket(ticket))
		return;

	// the allegiance or fame can have changed while casting
	if (!CTeleporterManager::getInstance().canUse(*character, ticket))
	{
		sendDynamicSystemMessage(character->getEntityRowId(), "TELEPORTER_FAME_TOO_LOW");
		return;
	}

	// the tickets or the money can have changed while casting: with several tickets one is used up, the last costs its price
	if (!CTeleporterManager::getInstance().canPayUse(*character, *form))
		return;

	if( CPVPManager2::getInstance()->isTPValid(character, form) )
	{
		CTeleporterManager::getInstance().payUse(*character, *form);
		character->useTeleport(*form);
	}
	else
	{
		if( character->getPvPRecentActionFlag() )
		{
			sendDynamicSystemMessage(character->getEntityRowId(), "PVP_TP_FORBIDEN");
		}
		else
		{
			sendDynamicSystemMessage(character->getEntityRowId(), "PVP_TP_ENEMY_REGION_FORBIDEN");
		}
	}
}

//-----------------------------------------------
void CTPTimedAction::stopAction(CTimedActionPhrase *phrase, CEntityBase *actor)
{
	if (!actor)
		return;

	// must be used by a player
	CCharacter *character = dynamic_cast<CCharacter *> (actor);
	if (!character)
	{
		nlwarning("Error, cannot cast actor in CCharacter *, actor Id %s", actor->getId().toString().c_str());
		return;
	}

	clearTpFx(actor);
	character->setTpPendingDest(CSheetId::Unknown);

	// send message to player
	CCharacter::sendDynamicSystemMessage( actor->getId(), "TELEPORT_CANCELED" );
}

//-----------------------------------------------
void CTPTimedAction::clearTpFx(CEntityBase *actor)
{
	// Remove fx
	CMirrorPropValue<TYPE_VISUAL_FX> visualFx( TheDataset, actor->getEntityRowId() , DSPropertyVISUAL_FX );
	CVisualFX fx;
	fx.unpack(visualFx.getValue());
	fx.Aura = MAGICFX::NoAura;
	sint64 prop;
	fx.pack(prop);
	visualFx = (sint16)prop;
}

/*******************************************************************************/

//-----------------------------------------------
bool CDisconnectTimedAction::validate(CTimedActionPhrase *phrase, CEntityBase *actor)
{
	if (!actor) return false;

	return true;
}

//-----------------------------------------------
void CDisconnectTimedAction::applyAction(CTimedActionPhrase *phrase, CEntityBase *actor)
{
	// must be used by a player
	CCharacter *character = dynamic_cast<CCharacter *> (actor);
	if (!character)
	{
		nlwarning("Error, cannot cast actor in CCharacter *, actor Id %s", actor->getId().toString().c_str());
		return;
	}

	// disconnect player
	const uint32 userId = PlayerManager.getPlayerId(actor->getId());
	PlayerManager.disconnectPlayer( userId );
}

//-----------------------------------------------
void CDisconnectTimedAction::stopAction(CTimedActionPhrase *phrase, CEntityBase *actor)
{
	// send message to player
	CCharacter::sendDynamicSystemMessage( actor->getId(), "DISCONNECT_CANCELED" );

	CMessage msgout( "IMPULSION_ID" );
	msgout.serial( const_cast<CEntityId&> (actor->getId()) );
	CBitMemStream bms;
	if ( ! GenericMsgManager.pushNameToStream( "CONNECTION:SERVER_QUIT_ABORT", bms) )
	{
		nlwarning("<disconnectPlayer> Msg name CONNECTION:SERVER_QUIT_ABORT not found");
		return;
	}
	msgout.serialBufferWithSize((uint8*)bms.buffer(), bms.length());
	CUnifiedNetwork::getInstance()->send( NLNET::TServiceId(actor->getId().getDynamicId()), msgout );
}

//-----------------------------------------------
void CDisconnectTimedAction::stopBeforeExecution(CTimedActionPhrase *phrase, CEntityBase *actor)
{
	stopAction(phrase,actor);
}


/*******************************************************************************/

//-----------------------------------------------
bool CMountTimedAction::validate(CTimedActionPhrase *phrase, CEntityBase *actor)
{
	CBypassCheckFlags bypassCheckFlags;
	bypassCheckFlags.setFlag(CHECK_FLAG_TYPE::Invulnerability, true);

	if (!actor || !phrase || !actor->canEntityUseAction(bypassCheckFlags) )
		return false;

	CCharacter *playerChar = dynamic_cast<CCharacter*> (actor);
	if (!playerChar)
		return false;

	// test invisibility
	if ( !R2_VISION::isEntityVisibleToPlayers(playerChar->getWhoSeesMe()) )
	{
		PHRASE_UTILITIES::sendDynamicSystemMessage( playerChar->getEntityRowId(), "CANT_MOUNT_WHILE_INVISIBLE" ); // not translated (only for GM)
		return false;
	}

	_EntityToMount = phrase->getTarget();
	
	CEntityBase * e = CEntityBaseManager::getEntityBasePtr( _EntityToMount );
	if( e )
	{
		const CStaticCreatures * form = e->getForm();
		if( form )
		{
			if( form->getProperties().mountable() )
			{
				if( e->getRiderEntity().isNull() )
				{
					// check distance from mount
					playerChar->setAfkState(false);
					sint32 petIndex = playerChar->getPlayerPet( _EntityToMount );
					if( (petIndex!=-1) )
					{
						COfflineEntityState state =  e->getState();
						CVector2d destination( state.X, state.Y );
						CVector2d start( playerChar->getState().X, playerChar->getState().Y );
						float distance = (float)(start - destination).sqrnorm();
						if( distance <= MaxTalkingDistSquare * 1000 * 1000 )
						{
							return true;
						}
					}
					return false;
				}
			}
			else
			{
				nlwarning("<cbAnimalMount> %d Entity %s %s is not moutable !! sheeter or client bug ?", CTickEventHandler::getGameCycle(), e->getId().toString().c_str(), e->getType().toString().c_str() );
			}
		}
		else
		{
			nlwarning("<cbAnimalMount> %d Can't found static form sheet for entity %s %s !!", CTickEventHandler::getGameCycle(), e->getId().toString().c_str(), e->getType().toString().c_str() );
		}
	}
	
	CMessage msgout( "IMPULSION_ID" );
	msgout.serial( const_cast<CEntityId&> (playerChar->getId()) );
	CBitMemStream bms;
	if ( ! GenericMsgManager.pushNameToStream( "ANIMALS:MOUNT_ABORT", bms) )
	{
		nlwarning("<CEntityBase::tickUpdate> Msg name ANIMALS:MOUNT_ABORT not found");
		return false;
	}
	msgout.serialBufferWithSize((uint8*)bms.buffer(), bms.length());
	CUnifiedNetwork::getInstance()->send( NLNET::TServiceId(playerChar->getId().getDynamicId()), msgout );

	return false;
}

//-----------------------------------------------
void CMountTimedAction::applyAction(CTimedActionPhrase *phrase, CEntityBase *actor)
{
	BOMB_IF(!actor, "Actor is NULL", return);

	CCharacter *playerChar = dynamic_cast<CCharacter*> (actor);
	if (!playerChar)
		return;

	playerChar->mount(_EntityToMount);
}

//-----------------------------------------------
void CMountTimedAction::stopAction(CTimedActionPhrase *phrase, CEntityBase *actor)
{
	if (!actor)
		return;

	CMessage msgout( "IMPULSION_ID" );
	msgout.serial( const_cast<CEntityId&> (actor->getId()) );
	CBitMemStream bms;
	if ( ! GenericMsgManager.pushNameToStream( "ANIMALS:MOUNT_ABORT", bms) )
	{
		nlwarning("<CEntityBase::tickUpdate> Msg name ANIMALS:MOUNT_ABORT not found");
		return;
	}
	msgout.serialBufferWithSize((uint8*)bms.buffer(), bms.length());
	CUnifiedNetwork::getInstance()->send( NLNET::TServiceId(actor->getId().getDynamicId()), msgout );
}

//-----------------------------------------------
void CMountTimedAction::stopBeforeExecution(CTimedActionPhrase *phrase, CEntityBase *actor)
{
	stopAction(phrase,actor);
}


/*******************************************************************************/


//-----------------------------------------------
bool CUnmountTimedAction::validate(CTimedActionPhrase *phrase, CEntityBase *actor)
{
	CBypassCheckFlags bypassCheckFlags;
	bypassCheckFlags.setFlag(CHECK_FLAG_TYPE::OnMount, true);
	bypassCheckFlags.setFlag(CHECK_FLAG_TYPE::Invulnerability, true);

	if (!actor || !phrase || !actor->canEntityUseAction(bypassCheckFlags) )
		return false;

	return true;
}

//-----------------------------------------------
void CUnmountTimedAction::applyAction(CTimedActionPhrase *phrase, CEntityBase *actor)
{
	BOMB_IF(!actor, "Actor is NULL", return);

	CCharacter *playerChar = dynamic_cast<CCharacter*> (actor);
	if (!playerChar)
		return;

	// Classic+: a mount follows its owner as soon as the owner gets off, as with the order Follow Me (unmount() clears IsMounted: look first)
	sint32 mountIndex = -1;
	const std::vector<CPetAnimal> &pets = playerChar->getPlayerPets();
	for (uint i = 0; i < pets.size() && mountIndex < 0; ++i)
		if (pets[i].IsMounted)
			mountIndex = (sint32)i;

	playerChar->unmount();

	if (mountIndex >= 0)
		playerChar->sendPetCommand(CPetCommandMsg::FOLLOW, (uint)mountIndex, true);
}

//-----------------------------------------------
void CUnmountTimedAction::stopAction(CTimedActionPhrase *phrase, CEntityBase *actor)
{
}

//-----------------------------------------------
void CUnmountTimedAction::stopBeforeExecution(CTimedActionPhrase *phrase, CEntityBase *actor)
{
}

/*******************************************************************************/


//-----------------------------------------------
bool CConsumeItemTimedAction::validate(CTimedActionPhrase *phrase, CEntityBase *actor)
{
	CCharacter *player = dynamic_cast<CCharacter *> (actor);
	// get consumed item
	BOMB_IF(player == NULL, "actor is null", return false);

	CGameItemPtr consumedItem = player->getConsumedItem();
	if (consumedItem ==NULL)
		return false;

	const CStaticItem *form = consumedItem->getStaticForm();
	if (!form || !form->ConsumableItem)
		return false;

	CBypassCheckFlags bypassCheckFlags;

	if (form->ConsumableItem->Flags.Mektoub != 0)
		bypassCheckFlags.setFlag(CHECK_FLAG_TYPE::OnMount, true);

	if (form->ConsumableItem->Flags.Sit != 0)
		bypassCheckFlags.setFlag(CHECK_FLAG_TYPE::WhileSitting, true);

	if (form->ConsumableItem->Flags.Swim != 0)
		bypassCheckFlags.setFlag(CHECK_FLAG_TYPE::InWater, true);
	
	if (form->ConsumableItem->Flags.StandUp == false)
	{
		// check player is sit, on a mektoub or swimming otherwise return false
		const MBEHAV::EMode mode = player->getMode();
		if (mode != MBEHAV::SIT && mode != MBEHAV::MOUNT_NORMAL && mode != MBEHAV::MOUNT_SWIM && mode != MBEHAV::SWIM && !player->isInWater())
		{
			CCharacter::sendDynamicSystemMessage(player->getId(),"CONSUMABLE_NOT_STAND_UP");
			return false;
		}
	}

	if (!actor || !phrase || !player->canEntityUseAction(bypassCheckFlags) )
		return false;

	//NB: overdose timer is checked before lauching this action
	
	return true;
}

//-----------------------------------------------
void CConsumeItemTimedAction::applyAction(CTimedActionPhrase *phrase, CEntityBase *actor)
{
	BOMB_IF(!actor, "Actor is NULL", return);
	
	CCharacter *playerChar = dynamic_cast<CCharacter*> (actor);
	if (!playerChar)
		return;

	// get consumed item form
	CGameItemPtr consumedItem = playerChar->getConsumedItem();
	if (consumedItem ==NULL)
		return;

	uint16 quality = consumedItem->quality();
	
	_Form = consumedItem->getStaticForm();
	if (!_Form || !_Form->ConsumableItem)
		return;

	// destroy consumed item
	playerChar->destroyConsumedItem();
	playerChar->disableConsumableFamily(_Form->ConsumableItem->Family, CTickEventHandler::getGameCycle() + TGameCycle(_Form->ConsumableItem->OverdoseTimer /  CTickEventHandler::getGameTimeStep()) );
	
	// execute power
	CPhraseManager::getInstance().useConsumableItem(actor->getEntityRowId(), _Form, quality);
	
}

//-----------------------------------------------
void CConsumeItemTimedAction::stopAction(CTimedActionPhrase *phrase, CEntityBase *actor)
{
	BOMB_IF(actor == NULL, "actor is null", return);
	CCharacter *playerChar = dynamic_cast<CCharacter*> (actor);
	if (!playerChar)
		return;

	CCharacter::sendDynamicSystemMessage(playerChar->getId(),"CONSUMABLE_CANCEL");
//	Fix: item are already desalocated, and _Form is NULL
	playerChar->resetConsumedItem(true);
}

//-----------------------------------------------
void CConsumeItemTimedAction::stopBeforeExecution(CTimedActionPhrase *phrase, CEntityBase *actor)
{
	BOMB_IF(actor == NULL, "actor is null", return);
	CCharacter *playerChar = dynamic_cast<CCharacter*> (actor);
	if (!playerChar)
		return;

	CCharacter::sendDynamicSystemMessage(playerChar->getId(),"CONSUMABLE_CANCEL");

	playerChar->resetConsumedItem(true);
}

//-----------------------------------------------
bool CConsumeItemTimedAction::testCancelOnHit( sint32 attackSkillValue, CEntityBase * attacker, CEntityBase * defender)
{
	// get consumed item
	CCharacter *player = dynamic_cast<CCharacter *> (defender);
	// get consumed item
	BOMB_IF(player == NULL, "actor is null", return false);

	CGameItemPtr consumedItem = player->getConsumedItem();
	if (consumedItem ==NULL)
		return true;

	const CStaticItem *form = consumedItem->getStaticForm();
	if (!form || !form->ConsumableItem)
		return true;

	return form->ConsumableItem->Flags.BreakWhenHit;
}


/*******************************************************************************/
/* Taming                                                                      */
/*******************************************************************************/

CVariable<float> TameCastSeconds( "egs", "TameCastSeconds", "Seconds a Tame action takes before Quick Hands and Patience", 6.0f, 0, true );
CVariable<float> TameMinCastSeconds( "egs", "TameMinCastSeconds", "Fewest seconds a Tame action takes, whatever Quick Hands does", 2.0f, 0, true );
CVariable<float> TameBaseRangeMeters( "egs", "TameBaseRangeMeters", "Range of a Tame action in meters before Reach", 5.0f, 0, true );
CVariable<float> TameMaxRangeMeters( "egs", "TameMaxRangeMeters", "Longest range of a Tame action in meters, whatever Reach does", 30.0f, 0, true );
CVariable<float> TameRangeToleranceMeters( "egs", "TameRangeToleranceMeters", "Meters a beast may wander away from the range of a Tame action while it is cast", 2.0f, 0, true );
// Classic+: taming has its own curve above the level of the beast: the fight table is too flat there (80% at 11 levels
// above), and a failed Tame loses the whole cast and the focus. Below the level of the beast the fight table stays.
CVariable<float> TameChanceEvenLevel( "egs", "TameChanceEvenLevel", "Chance of a Tame action (percent) when the taming skill equals the level of the beast", 75.0f, 0, true );
CVariable<float> TameChancePerLevelAbove( "egs", "TameChancePerLevelAbove", "Percent added to the chance of a Tame action for each level the taming skill is above the level of the beast", 2.0f, 0, true );
CVariable<float> TameChanceMaxAbove( "egs", "TameChanceMaxAbove", "Highest chance of a Tame action (percent) from the skill being above the level of the beast, before the stick and Ecosystem Lore", 95.0f, 0, true );
CVariable<float> TameEcosystemLorePercent( "egs", "TameEcosystemLorePercent", "Percent added to the chance of a Tame action by Ecosystem Lore in the ecosystem of the beast", 15.0f, 0, true );
CVariable<float> TameSuccessXPFactor( "egs", "TameSuccessXPFactor", "XP factor of a tamed beast (two forage extractions): Tame succeeds often, the skill is grinded", 20.0f, 0, true );
// Classic+ Predators: Subdue is the Tame action of a weakened carnivore: the Tame chance times this factor, one try per beast
CVariable<float> SubdueChanceFactor( "egs", "SubdueChanceFactor", "Share of the Tame chance a Subdue action keeps (a Subdue works on a weakened carnivore, once per beast)", 0.5f, 0, true );
CVariable<float> TameFailureXPFactor( "egs", "TameFailureXPFactor", "XP factor of a failed Tame action", 2.0f, 0, true );
CVariable<float> TameCatchUpXPFactor( "egs", "TameCatchUpXPFactor", "Most XP multiplier (success and failure) of a Tame action in a region whose Taming skill is below the best region of the player (Prime Roots excluded): reached at TameCatchUpFullGap levels behind, it shrinks to 1 as the region catches up. 1 = no catch-up bonus", 2.5f, 0, true );
CVariable<float> TameCatchUpFullGap( "egs", "TameCatchUpFullGap", "Levels behind the best region at which a Tame action gets the whole TameCatchUpXPFactor (less behind: a share of it)", 200.0f, 0, true );
CVariable<sint32> TameLevelMargin( "egs", "TameLevelMargin", "Levels a beast may be above the taming skill of the player (the first Beast Level brick tames level 10 at skill 0)", 10, 0, true );
CVariable<uint32> TameDespawnDelayTicks( "egs", "TameDespawnDelayTicks", "Ticks a tamed beast lies down, named 'Tamed <creature>', after the spell effect, before it despawns", 40, 0, true );
CVariable<float> TameStickQuickSeconds( "egs", "TameStickQuickSeconds", "Seconds a Taming Stick with the best crafted Speed takes off a Tame action (scaled by its crafted Speed, 0 to 1)", 1.5f, 0, true );
CVariable<float> TameStickSteadyPercent( "egs", "TameStickSteadyPercent", "Percent a Taming Stick with the best crafted Dmg adds to the chance of a Tame action (scaled by its crafted Dmg, 0 to 1)", 8.0f, 0, true );
CVariable<float> TameStickPenaltyPercent( "egs", "TameStickPenaltyPercent", "Percent of chance a Tame action loses for each level the beast is above the quality of the Taming Stick", 3.0f, 0, true );
CVariable<sint32> TameStickMaxLevelsAbove( "egs", "TameStickMaxLevelsAbove", "Levels a beast may be above the quality of the Taming Stick before the stick refuses it", 20, 0, true );
CVariable<float> TameStickFullBonusQuality( "egs", "TameStickFullBonusQuality", "Quality at which a Taming Stick gives the whole of its crafted Quick and Steady bonuses (below it they shrink in proportion; the quality counts at most the Taming skill of the wielder)", 250.0f, 0, true );
CVariable<uint32> TameKeepAnswerTicks( "egs", "TameKeepAnswerTicks", "Ticks the player has to answer the Keep/Release window of a tamed beast before it is released (default = 60 s)", 600, 0, true );

//-----------------------------------------------
namespace TAMING
{
	//-----------------------------------------------
	// beastClass: the races of the fauna by what they eat (the creature sheets name them the same way: ch... herbivores,
	// cc... carnivores). The kitins, the goo, the flora and the animals of the players are not tameable.
	//-----------------------------------------------
	TBeastClass beastClass(EGSPD::CPeople::TPeople race)
	{
		switch (race)
		{
		case EGSPD::CPeople::Arma:
		case EGSPD::CPeople::Bul:
		case EGSPD::CPeople::Capryni:
		case EGSPD::CPeople::Dag:
		case EGSPD::CPeople::Kakty:
		case EGSPD::CPeople::Mektoub:
		case EGSPD::CPeople::Ryzoholo:
		case EGSPD::CPeople::Vampignon:
		case EGSPD::CPeople::Estrasson:
		case EGSPD::CPeople::Filin:
		case EGSPD::CPeople::Cute:
		case EGSPD::CPeople::Kazoar:
		case EGSPD::CPeople::Lightbird:
		case EGSPD::CPeople::race_h1:
		case EGSPD::CPeople::race_h2:
		case EGSPD::CPeople::race_h3:
		case EGSPD::CPeople::race_h4:
		case EGSPD::CPeople::race_h5:
		case EGSPD::CPeople::race_h6:
		case EGSPD::CPeople::race_h7:
		case EGSPD::CPeople::race_h8:
		case EGSPD::CPeople::race_h9:
		case EGSPD::CPeople::race_h10:
		case EGSPD::CPeople::race_h11:
		case EGSPD::CPeople::race_h12:
			return Herbivore;

		case EGSPD::CPeople::Chonari:
		case EGSPD::CPeople::Cococlaw:
		case EGSPD::CPeople::Hachtaha:
		case EGSPD::CPeople::Varinx:
		case EGSPD::CPeople::Zerx:
		case EGSPD::CPeople::Jungler:
		case EGSPD::CPeople::Regus:
		case EGSPD::CPeople::Diranak:
		case EGSPD::CPeople::Ryzerb:
		case EGSPD::CPeople::Ryzoholok:
		case EGSPD::CPeople::Gibbai:
		case EGSPD::CPeople::Frahar:
		case EGSPD::CPeople::Yber:
		case EGSPD::CPeople::race_c1:
		case EGSPD::CPeople::race_c2:
		case EGSPD::CPeople::race_c3:
		case EGSPD::CPeople::race_c4:
		case EGSPD::CPeople::race_c6:
		case EGSPD::CPeople::race_c7:
			return Carnivore;

		default:
			// race_c5 and Pucetron are kitin, the packers and mounts belong to the players
			return NotTameable;
		}
	}

	//-----------------------------------------------
	// companionTicket: every tameable beast is kept in the same companion item (iacompanion); the beast it holds is stored on
	// the item and decides its look, name and ticket icon. The old yubo items (iacyubo) stay valid.
	//-----------------------------------------------
	CSheetId companionTicket(EGSPD::CPeople::TPeople race)
	{
		static const CSheetId companionItem("iacompanion.sitem");
		if (beastClass(race) == NotTameable)
			return CSheetId::Unknown;
		return companionItem;
	}

	//-----------------------------------------------
	// isBeastKept: the player owns a companion item of this beast (bag, pack animals or apartment; the equipped one is in the bag)
	//-----------------------------------------------
	bool isBeastKept(CCharacter &player, const CSheetId &beastSheet, const CSheetId &ticket)
	{
		return player.ownsCompanionOfBeast(beastSheet, ticket);
	}

	//-----------------------------------------------
	// grantCompanion: a companion item of the tamed beast, in the bag. The beast starts at level 0 with its Loot role
	//-----------------------------------------------
	TGrantResult grantCompanion(CCharacter &player, EGSPD::CPeople::TPeople race, const CSheetId &beastSheet)
	{
		const CSheetId ticket = companionTicket(race);
		if (ticket == CSheetId::Unknown)
			return NoCompanionForRace;

		CInventoryPtr bag = player.getInventory(INVENTORIES::bag);
		if (bag == NULL || bag->getFreeSlotCount() == 0)
			return BagFull;

		CGameItemPtr item = player.createCompanionItem(ticket, beastSheet);
		if (item == NULL)
			return Failed;
		item->setCompanionTamedDate(NLMISC::CTime::getSecondsSince1970());
		return Granted;
	}

	//-----------------------------------------------
	// sendKeepImpulse: ANIMALS:TAME_KEEP_ASK (with the text id of the question) or ANIMALS:TAME_KEEP_CLOSE to the client
	//-----------------------------------------------
	static void sendKeepImpulse(CCharacter &player, const char *msgName, const uint32 *textId)
	{
		const CEntityId &id = player.getId();
		CMessage msgout("IMPULSION_ID");
		msgout.serial(const_cast<CEntityId &>(id));
		CBitMemStream bms;
		if (!GenericMsgManager.pushNameToStream(msgName, bms))
		{
			nlwarning("Msg name %s not found", msgName);
			return;
		}
		if (textId)
			bms.serial(const_cast<uint32 &>(*textId));
		msgout.serialBufferWithSize((uint8 *)bms.buffer(), bms.length());
		CUnifiedNetwork::getInstance()->send(NLNET::TServiceId(id.getDynamicId()), msgout);
	}

	//-----------------------------------------------
	// sendBeastMessage: a system message of the taming about a beast ($c$ = the name of the beast sheet)
	//-----------------------------------------------
	static void sendBeastMessage(CCharacter &player, const char *msgName, const CSheetId &beastSheet)
	{
		SM_STATIC_PARAMS_1(params, STRING_MANAGER::creature_model);
		params[0].SheetId = beastSheet;
		PHRASE_UTILITIES::sendDynamicSystemMessage(player.getEntityRowId(), msgName, params);
	}

	//-----------------------------------------------
	void askKeep(CCharacter &player, const CSheetId &beastSheet, EGSPD::CPeople::TPeople race)
	{
		player.setTameKeepPending(beastSheet, race, CTickEventHandler::getGameCycle() + TameKeepAnswerTicks.get());

		SM_STATIC_PARAMS_1(params, STRING_MANAGER::creature_model);
		params[0].SheetId = beastSheet;
		const uint32 textId = STRING_MANAGER::sendStringToClient(player.getEntityRowId(), "TAME_KEEP_ASK", params);
		sendKeepImpulse(player, "ANIMALS:TAME_KEEP_ASK", &textId);
	}

	//-----------------------------------------------
	void answerKeep(CCharacter &player, bool keep)
	{
		// an answer after the timeout, or a forged one, finds nothing
		if (!player.hasTameKeepPending())
			return;

		const CSheetId beastSheet = player.getTameKeepBeast();
		const EGSPD::CPeople::TPeople race = player.getTameKeepRace();
		player.clearTameKeepPending();

		if (!keep)
		{
			sendBeastMessage(player, "TAME_RELEASED", beastSheet);
			return;
		}

		// what changed since the tame (the bag filled up) lets the beast go
		switch (grantCompanion(player, race, beastSheet))
		{
		case Granted:
			sendBeastMessage(player, "TAME_KEPT", beastSheet);
			// the Keep answer gave the companion item: this kind of beast counts for the Taming achievements
			CAchievementManager::getInstance().onTamedKept(player, beastSheet);
			break;
		case BagFull:
			sendBeastMessage(player, "TAME_KEEP_BAG_FULL", beastSheet);
			break;
		default:
			sendBeastMessage(player, "TAME_RELEASED", beastSheet);
			break;
		}
	}

	//-----------------------------------------------
	void releaseKeep(CCharacter &player, bool tell)
	{
		if (!player.hasTameKeepPending())
			return;

		const CSheetId beastSheet = player.getTameKeepBeast();
		player.clearTameKeepPending();
		if (tell)
		{
			sendKeepImpulse(player, "ANIMALS:TAME_KEEP_CLOSE", NULL);
			sendBeastMessage(player, "TAME_RELEASED", beastSheet);
		}
	}

	//-----------------------------------------------
	void updateKeep(CCharacter &player)
	{
		if (player.hasTameKeepPending() && CTickEventHandler::getGameCycle() >= player.getTameKeepDeadline())
			releaseKeep(player, true);
	}
}

static sint32 tameBestChainValue(CCharacter *player);

//-----------------------------------------------
// Classic+: the taming level that the level checks and the chance use. In the Prime Roots it is the better of the Prime Roots
// Taming skill and the best mainland region: the weakest Prime Roots beasts are level 100, so a Prime Roots skill that starts
// at 50 could never begin. The Prime Roots penalty (TamePrimeRootsPenalty) still follows the Prime Roots skill, and the XP goes to it
static sint32 tameEffectiveSkill(CCharacter *player, SKILLS::ESkills topSkill)
{
	const sint32 skill = player->getSkillValue(topSkill);
	if (topSkill != SKILLS::STBPAEM)
		return skill;
	return std::max(skill, tameBestChainValue(player));
}

//-----------------------------------------------
// Classic+: the quality a Taming Stick counts as: its own, at most the taming level of its wielder for the beast
static sint32 tameStickQuality(const CGameItemPtr &stick, CCharacter *player, SKILLS::ESkills topSkill)
{
	return std::min((sint32)stick->quality(), std::max((sint32)0, tameEffectiveSkill(player, topSkill)));
}

// the share (0 to 1) of the crafted Quick and Steady bonuses of a stick that its effective quality gives
static float tameStickScale(sint32 effectiveQuality)
{
	const float full = std::max(1.f, TameStickFullBonusQuality.get());
	return std::max(0.f, std::min(1.f, (float)effectiveQuality / full));
}

// the top Taming skill of the region chain of a beast: its ecosystem decides (desert, forest, jungle, lacustre or primary root).
// A beast without a regional ecosystem (common, goo or unknown) takes the region where the player stands (the ecotype zones,
// as the forage does); outside any region the beast is not tameable (SKILLS::unknown).
static SKILLS::ESkills tameTopSkill(const CStaticCreatures *form, CCharacter *player)
{
	ECOSYSTEM::EECosystem eco = form->getEcosystem();
	if (eco != ECOSYSTEM::desert && eco != ECOSYSTEM::forest && eco != ECOSYSTEM::jungle && eco != ECOSYSTEM::lacustre && eco != ECOSYSTEM::primary_root)
	{
		NLMISC::CVector pos;
		player->getState().getVector(pos);
		eco = CZoneManager::getInstance().getEcotype(pos);
	}
	switch (eco)
	{
	case ECOSYSTEM::desert:			return SKILLS::STBDAEM;
	case ECOSYSTEM::forest:			return SKILLS::STBFAEM;
	case ECOSYSTEM::jungle:			return SKILLS::STBJAEM;
	case ECOSYSTEM::lacustre:		return SKILLS::STBLAEM;
	case ECOSYSTEM::primary_root:	return SKILLS::STBPAEM;
	default:						return SKILLS::unknown;
	}
}

//-----------------------------------------------
// the value of a region chain: the base value of its deepest unlocked skill (the top skill when it is unlocked, else the
// first unlocked parent: the region skill, then the shared Beast Taming one)
static sint32 tameChainValue(CCharacter *player, SKILLS::ESkills topSkill)
{
	return player->getSkillBaseValue(topSkill);
}

//-----------------------------------------------
// the best chain value over the four mainland regions (Prime Roots neither gives nor gets the catch-up bonus)
static sint32 tameBestChainValue(CCharacter *player)
{
	static const SKILLS::ESkills tops[] = { SKILLS::STBDAEM, SKILLS::STBFAEM, SKILLS::STBJAEM, SKILLS::STBLAEM };
	sint32 best = 0;
	for (uint i = 0; i < sizeof(tops) / sizeof(tops[0]); ++i)
		best = std::max(best, tameChainValue(player, tops[i]));
	return best;
}

//-----------------------------------------------
// the stick wears a little with every Tame attempt, a success or a failure (a refusal is no attempt)
static void wearTamingStick(CCharacter *player)
{
	CGameItemPtr stick = player->getItem(INVENTORIES::equipment, SLOT_EQUIPMENT::TAMING_STICK);
	if (stick == 0 || stick->getItemWornState() == ITEM_WORN_STATE::Worned)
		return;
	stick->removeHp(stick->getWearPerAction());
	if (stick->getItemWornState() == ITEM_WORN_STATE::Worned)
	{
		// like a pick: the player is told, and the stick stays in its slot until it is replaced
		const std::string msgName = ITEM_WORN_STATE::getMessageForState(ITEM_WORN_STATE::Worned);
		if (!msgName.empty())
		{
			SM_STATIC_PARAMS_1(params, STRING_MANAGER::item);
			params[0].SheetId = stick->getSheetId();
			PHRASE_UTILITIES::sendDynamicSystemMessage(player->getEntityRowId(), msgName, params);
		}
	}
}

//-----------------------------------------------
CTameTimedAction::CTameTimedAction()
:	_MaxBeastLevel(0), _FocusCost(0), _PatienceSeconds(0.f), _QuickSeconds(0.f), _ReachMeters(0.f), _SteadyPercent(0.f), _StickSteadyPercent(0.f),
	_EcosystemLore(ECOSYSTEM::unknown), _LastHp(0), _Started(false), _MessageSent(false), _AnimationOn(false)
{
}

//-----------------------------------------------
void CTameTimedAction::startAnimation(CEntityBase *actor)
{
	if (_AnimationOn || !actor)
		return;
	_AnimationOn = true;
	// the animation of the forage prospecting, without the prospection area (range, angle and level at 0)
	MBEHAV::CBehaviour behav(MBEHAV::PROSPECTING);
	behav.ForageProspection.Range = 0;
	behav.ForageProspection.Angle = 0;
	behav.ForageProspection.Level = 0;
	PHRASE_UTILITIES::sendUpdateBehaviour(actor->getEntityRowId(), behav);
}

//-----------------------------------------------
void CTameTimedAction::endAnimation(CEntityBase *actor)
{
	if (!_AnimationOn || !actor)
		return;
	_AnimationOn = false;
	PHRASE_UTILITIES::sendUpdateBehaviour(actor->getEntityRowId(), MBEHAV::PROSPECTING_END);
}

//-----------------------------------------------
void CTameTimedAction::addBrickParam(const TBrickParam::IId *param)
{
	switch (param->id())
	{
	case TBrickParam::TAME_LEVEL:
		_MaxBeastLevel = std::max(_MaxBeastLevel, ((const CSBrickParamTameLevel *)param)->Level);
		break;

	case TBrickParam::FOCUS:
		_FocusCost += (sint32)((const CSBrickParamFocus *)param)->Focus;
		break;

	case TBrickParam::FG_ECT_SPC:
		_EcosystemLore = ECOSYSTEM::stringToEcosystem(((const CSBrickParamForageEcotypeSpec *)param)->Ecotype);
		break;

	case TBrickParam::TAME_MOD:
		{
			const CSBrickParamTameMod *mod = (const CSBrickParamTameMod *)param;
			const std::string kind = NLMISC::toLowerAscii(mod->Kind);
			if (kind == "patience")
				_PatienceSeconds += mod->Value;
			else if (kind == "quick")
				_QuickSeconds += mod->Value;
			else if (kind == "reach")
				_ReachMeters += mod->Value;
			else if (kind == "steady")
				_SteadyPercent += mod->Value;
			else
				nlwarning("TAME_MOD: unknown kind '%s'", mod->Kind.c_str());
		}
		break;

	default:;
	}
}

//-----------------------------------------------
void CTameTimedAction::endBuild(CCharacter *player)
{
	// like the forage actions: wearing heavy things costs more focus
	if (player)
		_FocusCost = (sint32)(((float)_FocusCost) * (1.0f + player->wearMalus()));

	// a crafted Taming Stick: its Speed (what the shaft and the grip give) is a Quick Hands, its Dmg (the shaft) a Steady Hand
	if (player)
	{
		CGameItemPtr stick = player->getItem(INVENTORIES::equipment, SLOT_EQUIPMENT::TAMING_STICK);
		if (stick != 0 && stick->getCraftParameters() != NULL)
		{
			const CStaticItem *stickForm = stick->getStaticForm();
			if (stickForm && stickForm->Family == ITEMFAMILY::TAMING_TOOL)
			{
				// both are scaled by the effective quality of the stick (TameStickFullBonusQuality for the whole bonus). The cast
				// time is fixed here, before the beast is known: Quick Hands counts the best Taming skill of the player over the
				// regions. Steady Hand waits for the beast (applyAction)
				static const SKILLS::ESkills tops[] = { SKILLS::STBDAEM, SKILLS::STBFAEM, SKILLS::STBJAEM, SKILLS::STBLAEM, SKILLS::STBPAEM };
				sint32 bestSkill = 0;
				for (uint i = 0; i < sizeof(tops) / sizeof(tops[0]); ++i)
					bestSkill = std::max(bestSkill, player->getSkillValue(tops[i]));
				const sint32 quickQuality = std::min((sint32)stick->quality(), bestSkill);
				_QuickSeconds += std::max(0.f, std::min(1.f, stick->getCraftParameters()->Speed)) * TameStickQuickSeconds.get() * tameStickScale(quickQuality);
				_StickSteadyPercent = std::max(0.f, std::min(1.f, stick->getCraftParameters()->Dmg)) * TameStickSteadyPercent.get();
			}
		}
	}
}

//-----------------------------------------------
float CTameTimedAction::castSeconds() const
{
	// Classic+ Predators: a Subdue is instant (one tick, the minimum of a timed action phrase)
	if (_Subdue)
		return 0.f;
	return std::max(TameMinCastSeconds.get(), TameCastSeconds.get() - _QuickSeconds + _PatienceSeconds);
}

//-----------------------------------------------
float CTameTimedAction::rangeMeters() const
{
	return std::min(TameMaxRangeMeters.get(), TameBaseRangeMeters.get() + _ReachMeters);
}

//-----------------------------------------------
bool CTameTimedAction::check(CTimedActionPhrase *phrase, CCharacter *player, CCreature *&beast, TAMING::TBeastClass &beastClass, bool tell)
{
	beast = NULL;
	beastClass = TAMING::NotTameable;

	if (!player || !phrase || player->isDead())
		return false;

	const TDataSetRow playerRow = player->getEntityRowId();
	// every refusal tells the player once
	#define TAME_REFUSE(msg) { if (tell) { PHRASE_UTILITIES::sendDynamicSystemMessage(playerRow, msg); _MessageSent = true; } return false; }

	if (!player->canEntityUseAction(CBypassCheckFlags::NoFlags, tell))
	{
		_MessageSent = true;
		return false;
	}

	// not while fighting (a Subdue is made in the fight)
	if (!_Subdue && TheDataset.isAccessible(CPhraseManager::getInstance().getEntityEngagedMeleeBy(playerRow)))
		TAME_REFUSE("TAME_IN_COMBAT");

	// the taming stick has to be in the Taming Stick slot of the equipment (the hands keep the weapon), and not worn out
	CGameItemPtr stick = player->getItem(INVENTORIES::equipment, SLOT_EQUIPMENT::TAMING_STICK);
	if (stick == 0)
		TAME_REFUSE("TAME_NEED_STICK");
	const CStaticItem *stickForm = CSheets::getForm(stick->getSheetId());
	if (!stickForm || stickForm->Family != ITEMFAMILY::TAMING_TOOL || stick->getItemWornState() == ITEM_WORN_STATE::Worned)
		TAME_REFUSE("TAME_NEED_STICK");

	// one Keep/Release choice at a time
	if (player->hasTameKeepPending())
		TAME_REFUSE("TAME_KEEP_PENDING");

	// the beast: a living fauna creature
	const TDataSetRow targetRow = phrase->getTarget();
	if (!TheDataset.isAccessible(targetRow))
		TAME_REFUSE("TAME_NEED_TARGET");
	CCreature *creature = CreatureManager.getCreature(targetRow);
	// a beast somebody tamed is leaving (it stays a few seconds): nobody else can tame it
	if (!creature || creature->isDead())
		TAME_REFUSE("TAME_NOT_TAMEABLE");
	if (creature->isTamed())
		TAME_REFUSE("TAME_BEAST_LEAVING");
	const CStaticCreatures *form = creature->getForm();
	if (!form)
		TAME_REFUSE("TAME_NOT_TAMEABLE");

	// only ordinary fauna sheets ("ch..." herbivores, "cc..." carnivores and "cb..." birds; the "cd..." sheets stay untameable): no npc, no pet ("c_..."), no named
	// creature or boss. (The AI group alias is not a test: the EGS does not know it for every fauna creature.)
	const std::string sheetName = creature->getType().toString();
	if (sheetName.size() < 3 || sheetName[0] != 'c' || (sheetName[1] != 'h' && sheetName[1] != 'c' && sheetName[1] != 'b'))
		TAME_REFUSE("TAME_NOT_TAMEABLE");
	// the fauna sheet names end with a level code (cbajb7.creature): 1 to 4 are the ordinary creatures; 5 the named ones,
	// 6 a few special ones, 7 the bosses, 8 the invasion ones (Slayer, Destroyer), 9 Tenwo: none of those is tameable
	// (also their variants, cclgf5_a.creature; the other names, chonari_des_lvl_01.creature, have no level code there)
	if (sheetName.size() > 5 && sheetName[5] >= '5' && sheetName[5] <= '9')
		TAME_REFUSE("TAME_NOT_TAMEABLE");

	const TAMING::TBeastClass cls = TAMING::beastClass(form->getRace());
	if (cls == TAMING::NotTameable)
		TAME_REFUSE("TAME_NOT_TAMEABLE");
	// Classic+ Predators: a predator (carnivore) is not tamed: it is weakened in the fight, then subdued with a Subdue action
	// (once per beast: a failed Subdue marks it unsubduable)
	const bool predator = (cls == TAMING::Carnivore);
	if (_Subdue)
	{
		if (!predator)
			TAME_REFUSE("TAME_NOT_TAMEABLE");
		if (creature->isUnsubduable())
			TAME_REFUSE("SUBDUE_RESISTED");
		if (!creature->isWeakened())
			TAME_REFUSE("SUBDUE_NOT_WEAKENED");
	}
	else if (predator)
		TAME_REFUSE("TAME_PREDATOR_USE_SUBDUE");
	// the region of the beast gives the taming skill (its ecosystem, else where the player stands)
	const SKILLS::ESkills topSkill = tameTopSkill(form, player);
	if (topSkill == SKILLS::unknown)
		TAME_REFUSE("TAME_NOT_TAMEABLE");

	// full life and in no fight (a weakened predator is hurt by definition)
	if (!_Subdue && (creature->currentHp() < creature->maxHp() || !creature->getAggroList().empty()))
		TAME_REFUSE("TAME_BEAST_HURT");

	// the level of the beast: at most a little above the taming level of the player, and what the phrase tames
	const sint32 beastLevel = (sint32)form->getXPLevel();
	if (beastLevel > tameEffectiveSkill(player, topSkill) + TameLevelMargin.get())
		TAME_REFUSE("TAME_BEAST_TOO_STRONG");
	if (beastLevel > (sint32)_MaxBeastLevel)
		TAME_REFUSE("TAME_BEAST_ABOVE_ACTION");
	// the quality of the stick: above its quality the chance drops (see apply), and far above it the stick refuses. A stick
	// counts as at most the taming skill of its wielder, so a high stick crafted or bought early gives no head start
	const sint32 stickQuality = tameStickQuality(stick, player, topSkill);
	if (beastLevel > stickQuality + TameStickMaxLevelsAbove.get())
	{
		if (tell)
		{
			SM_STATIC_PARAMS_2(stickParams, STRING_MANAGER::integer, STRING_MANAGER::integer);
			stickParams[0].Int = stickQuality;
			stickParams[1].Int = beastLevel;
			PHRASE_UTILITIES::sendDynamicSystemMessage(playerRow, "TAME_STICK_TOO_WEAK", stickParams);
			_MessageSent = true;
		}
		return false;
	}

	// range, with a little room for a beast that wanders while it is cast
	const float range = rangeMeters() + (_Started ? TameRangeToleranceMeters.get() : 0.f);
	if (!PHRASE_UTILITIES::testRange(*player, *creature, (uint32)(range * 1000.f)))
		TAME_REFUSE("TAME_TOO_FAR");

	// focus
	if (player->getScores()._PhysicalScores[SCORES::focus].Current < _FocusCost)
		TAME_REFUSE("PHRASE_NOT_ENOUGH_FOCUS");

	#undef TAME_REFUSE

	beast = creature;
	beastClass = cls;
	return true;
}

//-----------------------------------------------
bool CTameTimedAction::interrupted(CCharacter *player, CCreature *beast)
{
	// a hit on the player (its hit points go down), a fight against it, or anyone hurting or fighting the beast
	const bool hit = player->currentHp() < _LastHp;
	_LastHp = player->currentHp();
	const bool fight = TheDataset.isAccessible(CPhraseManager::getInstance().getEntityEngagedMeleeBy(player->getEntityRowId()));
	// a Subdue is instant and made in the fight: nothing breaks it
	if (_Subdue)
		return false;
	const bool beastFight = beast && (beast->currentHp() < beast->maxHp() || !beast->getAggroList().empty());
	return hit || fight || beastFight;
}

//-----------------------------------------------
bool CTameTimedAction::validate(CTimedActionPhrase *phrase, CEntityBase *actor)
{
	CCharacter *player = dynamic_cast<CCharacter *>(actor);
	CCreature *beast = NULL;
	TAMING::TBeastClass cls;
	if (!check(phrase, player, beast, cls, true))
		return false;

	if (!_Started)
	{
		_Started = true;
		_LastHp = player->currentHp();
		_Beast = beast->getEntityRowId();
		if (!_Subdue)
			startAnimation(player);
	}
	else
	{
		// the second validation, at the end of the cast
		if (beast->getEntityRowId() != _Beast || interrupted(player, beast))
		{
			endAnimation(player);
			PHRASE_UTILITIES::sendDynamicSystemMessage(player->getEntityRowId(), "TAME_INTERRUPTED");
			_MessageSent = true;
			return false;
		}
	}
	return true;
}

//-----------------------------------------------
bool CTameTimedAction::updateAction(CTimedActionPhrase *phrase, CEntityBase *actor)
{
	CCharacter *player = dynamic_cast<CCharacter *>(actor);
	CCreature *beast = NULL;
	TAMING::TBeastClass cls;
	if (!_Started || !check(phrase, player, beast, cls, false) || beast->getEntityRowId() != _Beast || interrupted(player, beast))
	{
		endAnimation(actor);
		if (player && !_MessageSent)
			PHRASE_UTILITIES::sendDynamicSystemMessage(player->getEntityRowId(), "TAME_INTERRUPTED");
		_MessageSent = true;
		return false;
	}
	return true;
}

//-----------------------------------------------
void CTameTimedAction::stopAction(CTimedActionPhrase *phrase, CEntityBase *actor)
{
	endAnimation(actor);
	// cancelled (moved, another action...) without a reason given yet
	if (_Started && !_MessageSent && actor)
		PHRASE_UTILITIES::sendDynamicSystemMessage(actor->getEntityRowId(), "TAME_INTERRUPTED");
	_MessageSent = true;
}

//-----------------------------------------------
void CTameTimedAction::applyAction(CTimedActionPhrase *phrase, CEntityBase *actor)
{
	CCharacter *player = dynamic_cast<CCharacter *>(actor);
	CCreature *beast = NULL;
	TAMING::TBeastClass cls;
	// the end of the animation goes before the success or failure behaviour, or it would swallow it
	endAnimation(actor);
	if (!check(phrase, player, beast, cls, true))
		return;

	const CStaticCreatures *form = beast->getForm();
	const TDataSetRow playerRow = player->getEntityRowId();

	// the taming skill the player uses: the deepest unlocked one of the chain of the beast
	const SKILLS::ESkills topSkill = tameTopSkill(form, player);
	if (topSkill == SKILLS::unknown)
		return;
	const SKILLS::ESkills usedSkill = player->getFirstUnlockedParentSkill(topSkill);
	const sint32 beastLevel = (sint32)form->getXPLevel();

	// the chance: at or above the level of the beast, the taming curve (75% at even level, +2% a level, up to 95%); below
	// it, the fight action success table on (taming skill - level of the beast); then Steady Hand and Ecosystem Lore
	const sint32 deltaLevel = tameEffectiveSkill(player, topSkill) - beastLevel;
	sint32 chance;
	if (deltaLevel >= 0)
		chance = (sint32)(std::min(TameChanceMaxAbove.get(), TameChanceEvenLevel.get() + (float)deltaLevel * TameChancePerLevelAbove.get()) + 0.5f);
	else
		chance = (sint32)CStaticSuccessTable::getSuccessChance(SUCCESS_TABLE_TYPE::FightPhrase, deltaLevel);
	// a stick of a lower quality than the level of the beast takes some of the chance; the Steady Hand of a crafted stick
	// shrinks with its effective quality
	{
		CGameItemPtr stick = player->getItem(INVENTORIES::equipment, SLOT_EQUIPMENT::TAMING_STICK);
		const sint32 stickQuality = (stick != 0) ? tameStickQuality(stick, player, topSkill) : 0;
		chance += (sint32)(_SteadyPercent + _StickSteadyPercent * tameStickScale(stickQuality));
		if (stick != 0 && beastLevel > stickQuality)
			chance -= (sint32)((float)(beastLevel - stickQuality) * TameStickPenaltyPercent.get() + 0.5f);
	}
	if (_EcosystemLore != ECOSYSTEM::unknown && form->getEcosystem() == _EcosystemLore)
		chance += (sint32)TameEcosystemLorePercent.get();
	// Classic+: taming is harder in the Prime Roots, less so the more Prime Roots Taming the player has (none at CompanionPrimeRootsFearlessSkill);
	// after the stick and Ecosystem Lore bonuses, so the penalty is a share of the whole chance
	if (player->isInPrimeRoots())
	{
		const float fearless = std::max(1.f, CompanionPrimeRootsFearlessSkill.get());
		const float scale = std::max(0.f, 1.f - (float)player->getPrimeRootsTamingLevel() / fearless);
		chance = (sint32)((float)chance * std::max(0.f, 1.f - TamePrimeRootsPenalty.get() * scale) + 0.5f);
	}
	// Classic+ Predators: a Subdue keeps a share of the Tame chance (the stick, lore and Prime Roots modifiers included)
	if (_Subdue)
		chance = (sint32)((float)chance * std::max(0.f, SubdueChanceFactor.get()) + 0.5f);
	chance = std::max((sint32)1, std::min((sint32)99, chance));

	const bool success = !PHRASE_UTILITIES::forceActionFailure(player) && (sint32)RandomGenerator.rand(99) < chance;

	// the XP goes through the normal path of the actions: delta level of the skill and the beast, so the skill points
	// of the level ups come the way they do for the other skills
	TReportAction report;
	report.ActorRowId = playerRow;
	report.TargetRowId = beast->getEntityRowId();
	report.ActionNature = ACTNATURE::HARVEST;
	report.DeltaLvl = player->getSkillBaseValue(usedSkill) - beastLevel;
	report.Skill = usedSkill;
	report.factor = success ? TameSuccessXPFactor.get() : TameFailureXPFactor.get();
	// catch-up: a region chain below the best of the five gains faster, until it reaches that best value
	// catch-up: a mainland region behind the best one gains more, the more it is behind (the whole factor at
	// TameCatchUpFullGap levels, nothing more once caught up)
	if (topSkill != SKILLS::STBPAEM)
	{
		const sint32 gap = tameBestChainValue(player) - tameChainValue(player, topSkill);
		if (gap > 0)
		{
			const float full = std::max(1.f, TameCatchUpFullGap.get());
			const float share = std::min(1.f, (float)gap / full);
			report.factor *= 1.f + (std::max(1.f, TameCatchUpXPFactor.get()) - 1.f) * share;
		}
	}
	// a beast far below the player is worth as little as in a fight: the harvest table the report uses falls off
	// slowly (0.68 at 16 levels below), so the factor follows the fight table instead (0.17 at 16 levels below)
	if (report.DeltaLvl > 0)
	{
		const float harvestGain = CStaticSuccessTable::getXPGain(SUCCESS_TABLE_TYPE::actionNatureToTableType(ACTNATURE::HARVEST), report.DeltaLvl);
		const float fightGain = CStaticSuccessTable::getXPGain(SUCCESS_TABLE_TYPE::FightPhrase, report.DeltaLvl);
		if (harvestGain > 0.f && fightGain < harvestGain)
			report.factor *= fightGain / harvestGain;
	}

	if (success)
		tameSucceeds(player, beast, &report);
	else
	{
		spendFocus(player);
		wearTamingStick(player);

		// Classic+ Predators: a beast that resists a Subdue is never subdued again, the fight goes on
		if (_Subdue)
		{
			beast->setUnsubduable();
			SM_STATIC_PARAMS_1(resistParams, STRING_MANAGER::creature_model);
			resistParams[0].SheetId = beast->getType();
			PHRASE_UTILITIES::sendDynamicSystemMessage(playerRow, "SUBDUE_FAILED", resistParams);
			PROGRESSIONPVE::CCharacterProgressionPVE::getInstance()->actionReport(report, true, false);
			return;
		}
		// the beast turns on the player: a full aggro through the AI event reports, like a hit would give
		CAiEventReport aggro;
		aggro.Originator = playerRow;
		aggro.Target = beast->getEntityRowId();
		aggro.Type = ACTNATURE::FIGHT;
		aggro.AggroAdd = -1.0f;
		CPhraseManager::getInstance().addAiEventReport(aggro);

		PHRASE_UTILITIES::sendDynamicSystemMessage(playerRow, "TAME_FAILED");

		PROGRESSIONPVE::CCharacterProgressionPVE::getInstance()->actionReport(report, true, false);
	}
}

//-----------------------------------------------
// the beast is tamed (or subdued): it is calmed, goes away and the Keep/Release window comes. report: the XP of the action
// (NULL for the admin command forceSubdue: nothing is spent, no XP)
//-----------------------------------------------
void CTameTimedAction::tameSucceeds(CCharacter *player, CCreature *beast, TReportAction *report)
{
	const CStaticCreatures *form = beast->getForm();
	const TDataSetRow playerRow = player->getEntityRowId();
	const sint32 beastLevel = (sint32)form->getXPLevel();

	// a beast that could not be kept anyway (no room in the bag for its item) stays where it is, and nothing is spent.
	// The item itself is only given when the player answers Keep (TAMING::answerKeep).
	const EGSPD::CPeople::TPeople race = form->getRace();
	const CSheetId ticket = TAMING::companionTicket(race);
	const bool keepable = ticket != CSheetId::Unknown;
	// a beast the player has kept already (a companion item of it, anywhere in its own inventories) gives the XP and goes back to the wild:
	// there is nothing to keep and no room to make
	const bool known = keepable && TAMING::isBeastKept(*player, beast->getType(), ticket);
	if (keepable && !known)
	{
		// the companion item goes in the bag
		CInventoryPtr bag = player->getInventory(INVENTORIES::bag);
		if (bag == NULL || bag->getFreeSlotCount() == 0)
		{
			PHRASE_UTILITIES::sendDynamicSystemMessage(playerRow, "TAME_BAG_FULL");
			return;
		}
	}

	if (report)
	{
		spendFocus(player);
		wearTamingStick(player);
	}
	// Classic+ Predators: a subdued beast stops fighting and nobody can hurt it any more, then it goes the way a tamed one does
	if (_Subdue)
		beast->subdue();

	// the spell effect on the beast, then it is gone (it is the companion now, or it is back in the wild)
	MBEHAV::CBehaviour behav = MBEHAV::CAST_CUR_SUCCESS;
	behav.Spell.SpellId = MAGICFX::HealSap;
	behav.Spell.SpellMode = MAGICFX::Chain;
	behav.Spell.Time = CTickEventHandler::getGameCycle();
	behav.Spell.SpellIntensity = 1 + (uint)std::min((sint32)249, beastLevel) / 50;
	CMirrorPropValueList<uint32> targetList(TheDataset, playerRow, DSPropertyTARGET_LIST);
	targetList.clear();
	PHRASE_UTILITIES::updateMirrorTargetList(targetList, beast->getEntityRowId(), (float)PHRASE_UTILITIES::getDistance(playerRow, beast->getEntityRowId()), false);
	PHRASE_UTILITIES::sendUpdateBehaviour(playerRow, behav);
	// the beast lies down and is named with the marker the client shows as "Tamed <creature name>", in green, until it is gone
	beast->setMode(MBEHAV::REST);
	{
		// same literal as in CEntityCL::onStringAvailable (client)
		static const char *const TAMED_NAME_MARKER = "~tamed~";
		ucstring name;
		name.fromUtf8(TAMED_NAME_MARKER);
		TDataSetRow beastRow = beast->getEntityRowId();
		NLNET::CMessage msgout("CHARACTER_NAME");
		msgout.serial(beastRow);
		msgout.serial(name);
		sendMessageViaMirror("IOS", msgout);
	}
	beast->requestTamedDespawn(TameDespawnDelayTicks.get());

	if (report)
		PROGRESSIONPVE::CCharacterProgressionPVE::getInstance()->actionReport(*report, true, false);

	if (known)
	{
		SM_STATIC_PARAMS_1(knownParams, STRING_MANAGER::creature_model);
		knownParams[0].SheetId = beast->getType();
		PHRASE_UTILITIES::sendDynamicSystemMessage(playerRow, "TAME_ALREADY_KNOWN", knownParams);
	}
	else if (keepable)
	{
		// the Keep/Release window: the companion comes on Keep, the beast is gone either way
		PHRASE_UTILITIES::sendDynamicSystemMessage(playerRow, "TAME_SUCCESS_CALMED");
		TAMING::askKeep(*player, beast->getType(), race);
	}
	else
		PHRASE_UTILITIES::sendDynamicSystemMessage(playerRow, "TAME_SUCCESS_CANT_KEEP");
}

//-----------------------------------------------
void CTameTimedAction::spendFocus(CCharacter *player)
{
	SCharacteristicsAndScores &focus = player->getScores()._PhysicalScores[SCORES::focus];
	focus.Current = std::max((sint32)0, (sint32)focus.Current - _FocusCost);
}

//-----------------------------------------------
// CCallCompanionTimedAction
//-----------------------------------------------
/// the number of bits set in a mask
static uint bitCount(uint8 mask)
{
	uint n = 0;
	for (; mask != 0; mask = (uint8)(mask & (mask - 1)))
		++n;
	return n;
}

CVariable<float> CallCompanionCastSeconds( "egs", "CallCompanionCastSeconds", "Seconds a Call Companion action takes", 2.0f, 0, true );

//-----------------------------------------------
void CCallCompanionTimedAction::addBrickParam(const TBrickParam::IId *param)
{
	switch (param->id())
	{
	case TBrickParam::COMPANION_ROLE:
		{
			// loot, heal, care (one stat each); heal_alt, heal_shared take two stat bricks, care_shared works on both Care
			// stats (Life then Stability) without a stat brick; the two heal stats: each cast to the lower one (alt) or shared 60/40 (shared).
			// guard has no stat (its behaviour is not here, the role bit is only set)
			const std::string role = NLMISC::toLowerAscii(((const CSBrickParamCompanionRole *)param)->Role);
			// Classic+ Range bricks (bttkn01-03) are no role: they add 5, 15 or 25 m to the Guard chase and the Heal ranges of the companion
			// (the Range level, 1 to 3, goes in the mode bits; the highest one of the stanza counts)
			if( role.size() == 6 && role.compare( 0, 5, "range" ) == 0 && role[ 5 ] >= '1' && role[ 5 ] <= '3' )
			{
				const uint8 level = (uint8)( role[ 5 ] - '0' );
				if( level > ( ( _Modes & CCharacter::CompanionModeRangeMask ) >> CCharacter::CompanionModeRangeShift ) )
					_Modes = (uint8)( ( _Modes & ~CCharacter::CompanionModeRangeMask ) | ( level << CCharacter::CompanionModeRangeShift ) );
				break;
			}
			// Classic+ Predators: Killing Blow (bttol02) is no role, an option of Guard: only a mode flag, dropped in endBuild without Guard
			if (role == "killing_blow")
			{
				_Modes |= CCharacter::CompanionModeKillingBlow;
				break;
			}
			// Classic+ Predators: Taunt (bttkt01) is the same kind of option of Guard
			if (role == "taunt")
			{
				_Modes |= CCharacter::CompanionModeTaunt;
				break;
			}
			// Classic+ Predators: Sentry (bttks01), another option of Guard: the companion holds the spot where its owner stands
			if (role == "sentry")
			{
				_Modes |= CCharacter::CompanionModeSentry;
				break;
			}
			// Classic+ Predators: Attack (bttka01) and Rest (bttkr01) are orders, not roles: the companion that is out keeps its roles
			if (role == "attack")
			{
				_Attack = true;
				break;
			}
			if (role == "rest")
			{
				_Rest = true;
				break;
			}
			uint bit = 3;
			uint need = 1;
			if (role == "loot")
				bit = CCharacter::CompanionLoot;
			else if (role == "guard")
				bit = CCharacter::CompanionGuard;
			else if (role == "heal" || role == "heal_alt" || role == "heal_shared")
			{
				bit = CCharacter::CompanionHeal;
				need = (role == "heal") ? 1 : 2;
				if (role == "heal_alt")
					_Modes |= CCharacter::CompanionModeHealAlternate;
			}
			else if (role == "care" || role == "care_shared")
			{
				bit = CCharacter::CompanionCare;
				need = (role == "care") ? 1 : 2;
				// Care has only two stats: Shared always uses both, no stat brick is needed (the first, Life, is the
				// focus, the second, Stability, the twin)
				if (need == 2)
					_CareStats |= (uint8)(CCharacter::CompanionFocusLife | CCharacter::CompanionFocusStability);
			}
			else
			{
				nlwarning("COMPANION_ROLE: unknown role '%s'", role.c_str());
				break;
			}
			if ((_Roles & (1 << bit)) == 0)
			{
				_Roles |= (uint8)(1 << bit);
				++_NbRoles;
				if (bit == CCharacter::CompanionHeal)
					_HealNeed = need;
				else if (bit == CCharacter::CompanionCare)
					_CareNeed = need;
			}
			else if (bit != CCharacter::CompanionLoot && bit != CCharacter::CompanionGuard)
				_FocusBad = true;
			// the stat bricks that follow belong to this role
			_LastOption = (bit == CCharacter::CompanionHeal) ? LastHeal : (bit == CCharacter::CompanionCare) ? LastCare : LastNone;
		}
		break;

	case TBrickParam::COMPANION_FOCUS:
		{
			// a stat brick follows its role (Heal or Care), in the slots to its right
			const std::string focus = NLMISC::toLowerAscii(((const CSBrickParamCompanionFocus *)param)->Focus);
			uint8 bit = 0;
			bool healStat = false;
			if (focus == "life")
				bit = CCharacter::CompanionFocusLife;
			else if (focus == "stability")
				bit = CCharacter::CompanionFocusStability;
			else if (focus == "hp")
			{
				bit = CCharacter::CompanionFocusHp;
				healStat = true;
			}
			else if (focus == "sap")
			{
				bit = CCharacter::CompanionFocusSap;
				healStat = true;
			}
			else if (focus == "stamina")
			{
				bit = CCharacter::CompanionFocusStamina;
				healStat = true;
			}
			else
			{
				nlwarning("COMPANION_FOCUS: unknown focus '%s'", focus.c_str());
				_FocusBad = true;
				break;
			}
			// the stat must belong to a role of its kind (a heal stat under Heal, a care stat under Care), once
			uint8 *slot = NULL;
			if (_LastOption == LastHeal && healStat)
				slot = &_HealStats;
			else if (_LastOption == LastCare && !healStat)
				slot = &_CareStats;
			if (slot == NULL || (*slot & bit) != 0)
				_FocusBad = true;
			else
				*slot |= bit;
		}
		break;

	case TBrickParam::FOCUS:
		_FocusCost += (sint32)((const CSBrickParamFocus *)param)->Focus;
		break;

	case TBrickParam::COMPANION_BOND:
		_BondRoles = std::max(_BondRoles, (uint)((const CSBrickParamCompanionBond *)param)->Roles);
		break;

	default:;
	}
}

//-----------------------------------------------
void CCallCompanionTimedAction::endBuild(CCharacter *player)
{
	// like the forage actions: wearing heavy things costs more focus
	if (player)
		_FocusCost = (sint32)(((float)_FocusCost) * (1.0f + player->wearMalus()));
}

//-----------------------------------------------
float CCallCompanionTimedAction::castSeconds() const
{
	// the orders (Attack, Rest: actions of their own, no role) are instant (one tick, the minimum of a timed action phrase)
	if (_NbRoles == 0 && (_Attack || _Rest))
		return 0.f;
	return CallCompanionCastSeconds.get();
}

//-----------------------------------------------
bool CCallCompanionTimedAction::check(CCharacter *player, bool tell)
{
	if (!player || player->isDead())
		return false;

	const TDataSetRow playerRow = player->getEntityRowId();
	#define CALL_REFUSE(msg) { if (tell) { PHRASE_UTILITIES::sendDynamicSystemMessage(playerRow, msg); _MessageSent = true; } return false; }

	if (!player->canEntityUseAction(CBypassCheckFlags::NoFlags, tell))
	{
		_MessageSent = true;
		return false;
	}

	// Attack and Rest are actions of their own (Command, a Bond and one order): never with a role or with each other
	if ((_Attack || _Rest) && (_NbRoles > 0 || (_Attack && _Rest)))
		CALL_REFUSE("COMPANION_ORDER_ALONE");

	// not while fighting (the Attack order alone is for a fight: it only sends the companion at the target)
	if (TheDataset.isAccessible(CPhraseManager::getInstance().getEntityEngagedMeleeBy(playerRow)) && !(_NbRoles == 0 && _Attack))
		CALL_REFUSE("CALL_COMPANION_IN_COMBAT");

	// a Call needs a Bond and at least one role, or an order (Attack, Rest) for the companion that is out
	const bool orderOnly = _NbRoles == 0 && (_Attack || _Rest);
	if ((_NbRoles == 0 && !orderOnly) || _BondRoles == 0)
		CALL_REFUSE("CALL_COMPANION_NO_ROLE");

	// Heal and Care work on the stats of the stat bricks to their right: a Heal or Care role takes exactly one stat of its kind, an Alternate or Shared role
	// exactly two
	if (_FocusBad || bitCount(_HealStats) != _HealNeed || bitCount(_CareStats) != _CareNeed)
		CALL_REFUSE("CALL_COMPANION_NO_FOCUS");

	// the roles fit in the Bond brick of the stanza (one role per Bond level, whatever its level; the stats do not count): the
	// composer refuses a stanza that does not fit, but the server never trusts it
	if (_NbRoles > _BondRoles)
	{
		if (tell)
		{
			SM_STATIC_PARAMS_1(params, STRING_MANAGER::integer);
			params[0].Int = (sint32)_NbRoles;
			PHRASE_UTILITIES::sendDynamicSystemMessage(playerRow, "CALL_COMPANION_BOND", params);
			_MessageSent = true;
		}
		return false;
	}

	// focus, like the Tame action
	if (player->getScores()._PhysicalScores[SCORES::focus].Current < _FocusCost)
		CALL_REFUSE("PHRASE_NOT_ENOUGH_FOCUS");

	CGameItemPtr item = player->getEquippedCompanionItem();
	if (item == NULL)
		CALL_REFUSE("CALL_COMPANION_NO_ITEM");

	// Classic+ Predators: a knocked out companion cannot be called before its time
	const uint32 knockoutSeconds = player->getCompanionKnockoutSecondsLeft();
	if (knockoutSeconds > 0)
	{
		if (tell)
		{
			SM_STATIC_PARAMS_1(params, STRING_MANAGER::integer);
			params[0].Int = (sint32)knockoutSeconds;
			PHRASE_UTILITIES::sendDynamicSystemMessage(playerRow, "CALL_COMPANION_KNOCKED_OUT", params);
			_MessageSent = true;
		}
		return false;
	}

	// Classic+: no call of a companion right after its item was equipped or unequipped (one that is out only changes its roles)
	const uint32 swapSeconds = player->getCompanionSwapSecondsLeft();
	if (swapSeconds > 0 && !player->isCompanionCalled(item))
	{
		if (tell)
		{
			SM_STATIC_PARAMS_1(params, STRING_MANAGER::integer);
			params[0].Int = (sint32)swapSeconds;
			PHRASE_UTILITIES::sendDynamicSystemMessage(playerRow, "CALL_COMPANION_SWAP_WAIT", params);
			_MessageSent = true;
		}
		return false;
	}

	// an order alone needs the companion out already (the call that brought it is the one that sets its roles)
	if (orderOnly && !player->isCompanionCalled(item))
		CALL_REFUSE("COMPANION_ORDER_NOT_OUT");

	// the roles by class of beast: a predator (carnivore) has the Loot and Guard roles only, a herbivore the Loot, Heal and Care roles only
	const bool predator = CCharacter::isCompanionBeastPredator(item->getCompanionBeast() != CSheetId::Unknown ? item->getCompanionBeast() : CCharacter::getDefaultCompanionBeast(item->getSheetId()));
	if (predator && (_Roles & ((1 << CCharacter::CompanionHeal) | (1 << CCharacter::CompanionCare))) != 0)
		CALL_REFUSE("CALL_COMPANION_PREDATOR_NO_HEAL");
	if (!predator && (_Roles & (1 << CCharacter::CompanionGuard)) != 0)
		CALL_REFUSE("CALL_COMPANION_GUARD_PREDATOR_ONLY");

	#undef CALL_REFUSE
	return true;
}

//-----------------------------------------------
bool CCallCompanionTimedAction::validate(CTimedActionPhrase *phrase, CEntityBase *actor)
{
	CCharacter *player = dynamic_cast<CCharacter *>(actor);
	if (!check(player, true))
		return false;

	// the caller beckons the companion (the "follow" emote) while it is called, once: the phrase manager validates the
	// phrase again when the cast ends
	// (the orders play their own emote instead, once the order is given: see applyAction)
	if (_EmotePlayed || _Attack || _Rest)
		return true;
	_EmotePlayed = true;
	static uint32 followEmote = ~0u;
	if (followEmote == ~0u && !CMissionManager::getEmoteId("follow", followEmote))
		followEmote = ~0u - 1;
	if (followEmote < ~0u - 1)
		player->setEmote((MBEHAV::EBehaviour)(MBEHAV::EMOTE_BEGIN + followEmote));
	return true;
}

//-----------------------------------------------
bool CCallCompanionTimedAction::updateAction(CTimedActionPhrase *phrase, CEntityBase *actor)
{
	if (!check(dynamic_cast<CCharacter *>(actor), false))
	{
		if (actor && !_MessageSent)
			PHRASE_UTILITIES::sendDynamicSystemMessage(actor->getEntityRowId(), "CALL_COMPANION_INTERRUPTED");
		_MessageSent = true;
		return false;
	}
	return true;
}

//-----------------------------------------------
void CCallCompanionTimedAction::stopAction(CTimedActionPhrase *phrase, CEntityBase *actor)
{
	if (!_MessageSent && actor)
		PHRASE_UTILITIES::sendDynamicSystemMessage(actor->getEntityRowId(), "CALL_COMPANION_INTERRUPTED");
	_MessageSent = true;
}

//-----------------------------------------------
void CCallCompanionTimedAction::applyAction(CTimedActionPhrase *phrase, CEntityBase *actor)
{
	CCharacter *player = dynamic_cast<CCharacter *>(actor);
	if (!check(player, true))
		return;
	// the first stat of a role is its focus, the second (a two-stat role) its twin: the beast shares the cast 60/40
	const uint8 firstHeal = _HealStats & (uint8)(-(sint)_HealStats);
	const uint8 firstCare = _CareStats & (uint8)(-(sint)_CareStats);
	const uint8 focus = (uint8)(firstHeal | firstCare);
	const uint8 twin = (uint8)((_HealStats ^ firstHeal) | (_CareStats ^ firstCare));
	// Classic+ Predators: Killing Blow only works with Guard
	uint8 modes = _Modes;
	if ((_Roles & (1 << CCharacter::CompanionGuard)) == 0)
		modes &= (uint8)~(CCharacter::CompanionModeKillingBlow | CCharacter::CompanionModeTaunt | CCharacter::CompanionModeSentry);
	// Classic+ Predators: an order (Attack, Rest) ends the Sentry
	if (_Attack || _Rest)
	{
		modes &= (uint8)~CCharacter::CompanionModeSentry;
		player->stopCompanionSentry(true);
	}
	// Classic+ Predators: any Command ends the rest the companion was ordered to
	player->stopCompanionCommandRest(true);
	if (_NbRoles > 0)
	{
		if (!player->callCompanion(_Roles, focus, twin, modes))
		{
			PHRASE_UTILITIES::sendDynamicSystemMessage(player->getEntityRowId(), "CALL_COMPANION_NO_ITEM");
			return;
		}
		// Classic+ Predators: Sentry: the post is the spot where the owner stands now (a Command without it has ended it)
		if ((modes & CCharacter::CompanionModeSentry) != 0)
			player->startCompanionSentry();
	}
	// the order (Attack and Rest together: Attack only), once the roles are set
	if (_Attack || _Rest)
	{
		const char *refusal = _Attack ? player->commandCompanionAttack() : player->commandCompanionRest();
		if (refusal != NULL)
		{
			PHRASE_UTILITIES::sendDynamicSystemMessage(player->getEntityRowId(), refusal);
			// an order alone that was refused costs no focus
			if (_NbRoles == 0)
				return;
		}
		else
		{
			// the owner points at the target (the "point" emote) for Attack, calms the companion down (the "calm" emote of
			// /calmdown) for Rest, once
			static uint32 pointEmote = ~0u, calmEmote = ~0u;
			uint32 &emote = _Attack ? pointEmote : calmEmote;
			if (emote == ~0u && !CMissionManager::getEmoteId(_Attack ? "point" : "calm", emote))
				emote = ~0u - 1;
			if (emote < ~0u - 1)
				player->setEmote((MBEHAV::EBehaviour)(MBEHAV::EMOTE_BEGIN + emote));
		}
	}
	// the action costs focus once the beast is called
	SCharacteristicsAndScores &focusScore = player->getScores()._PhysicalScores[SCORES::focus];
	focusScore.Current = std::max((sint32)0, (sint32)focusScore.Current - _FocusCost);
}
