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
#include "player_manager/player_manager.h"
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
//
#include "nel/net/message.h"

#include "game_share/visual_fx.h"
#include "game_share/magic_fx.h"
#include "game_share/item_family.h"
#include "game_share/skills.h"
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

	playerChar->unmount();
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
CVariable<float> TameEcosystemLorePercent( "egs", "TameEcosystemLorePercent", "Percent added to the chance of a Tame action by Ecosystem Lore in the ecosystem of the beast", 15.0f, 0, true );
CVariable<float> TameSuccessXPFactor( "egs", "TameSuccessXPFactor", "XP factor of a tamed beast (forage extraction uses 10): a large burst on the taming skill", 40.0f, 0, true );
CVariable<float> TameFailureXPFactor( "egs", "TameFailureXPFactor", "XP factor of a failed Tame action", 4.0f, 0, true );
CVariable<sint32> TameLevelMargin( "egs", "TameLevelMargin", "Levels a beast may be above the taming skill of the player (the first Beast Level brick tames level 10 at skill 0)", 10, 0, true );
CVariable<uint32> TameDespawnDelayTicks( "egs", "TameDespawnDelayTicks", "Ticks between the spell effect of a tamed beast and its despawn", 15, 0, true );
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
	// companionTicket: only the yubos have a companion for now
	//-----------------------------------------------
	CSheetId companionTicket(EGSPD::CPeople::TPeople race)
	{
		static const CSheetId yuboTicket("iacyubo.sitem");
		switch (race)
		{
		case EGSPD::CPeople::Dag:
			return yuboTicket;
		default:
			return CSheetId::Unknown;
		}
	}

	//-----------------------------------------------
	bool hasCompanion(CCharacter &player)
	{
		const std::vector<CPetAnimal> &pets = player.getPlayerPets();
		return CompanionPetIndex < pets.size() && pets[CompanionPetIndex].TicketPetSheetId != CSheetId::Unknown;
	}

	//-----------------------------------------------
	TGrantResult grantCompanion(CCharacter &player, EGSPD::CPeople::TPeople race)
	{
		const CSheetId ticket = companionTicket(race);
		if (ticket == CSheetId::Unknown)
			return NoCompanionForRace;

		if (player.getFreePetSlot(ticket) < 0)
			return CompanionSlotBusy;

		// same as the addPetAnimal command: the ticket in the bag, then the pet it stands for
		CGameItemPtr item = player.createItemInInventoryFreeSlot(INVENTORIES::bag, 1, 1, ticket);
		if (item == 0)
			return BagFull;

		if (!player.addCharacterAnimal(ticket, 0, item))
		{
			item.deleteItem();
			return Failed;
		}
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

		// what changed since the tame (a companion got in the slot, the bag filled up) lets the beast go
		switch (grantCompanion(player, race))
		{
		case Granted:
			sendBeastMessage(player, "TAME_KEPT", beastSheet);
			break;
		case CompanionSlotBusy:
			sendBeastMessage(player, "TAME_KEEP_SLOT_BUSY", beastSheet);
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

//-----------------------------------------------
static SKILLS::ESkills tameTopSkill(TAMING::TBeastClass beastClass)
{
	return beastClass == TAMING::Carnivore ? SKILLS::STBCAEM : SKILLS::STBHAEM;
}

//-----------------------------------------------
CTameTimedAction::CTameTimedAction()
:	_MaxBeastLevel(0), _FocusCost(0), _PatienceSeconds(0.f), _QuickSeconds(0.f), _ReachMeters(0.f), _SteadyPercent(0.f),
	_PredatorLore(false), _EcosystemLore(ECOSYSTEM::unknown), _LastHp(0), _Started(false), _MessageSent(false)
{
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
			else if (kind == "predator")
				_PredatorLore = mod->Value != 0.f;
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
}

//-----------------------------------------------
float CTameTimedAction::castSeconds() const
{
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

	// not while fighting
	if (TheDataset.isAccessible(CPhraseManager::getInstance().getEntityEngagedMeleeBy(playerRow)))
		TAME_REFUSE("TAME_IN_COMBAT");

	// the taming stick has to be in the right hand, and not worn out (like the forage tool)
	CGameItemPtr stick = player->getItem(INVENTORIES::handling, INVENTORIES::right);
	if (stick == 0)
		TAME_REFUSE("TAME_NEED_STICK");
	const CStaticItem *stickForm = CSheets::getForm(stick->getSheetId());
	if (!stickForm || stickForm->Family != ITEMFAMILY::TAMING_TOOL || stick->getItemWornState() == ITEM_WORN_STATE::Worned)
		TAME_REFUSE("TAME_NEED_STICK");

	// one companion at a time
	if (TAMING::hasCompanion(*player))
		TAME_REFUSE("TAME_ALREADY_COMPANION");

	// one Keep/Release choice at a time
	if (player->hasTameKeepPending())
		TAME_REFUSE("TAME_KEEP_PENDING");

	// the beast: a living fauna creature
	const TDataSetRow targetRow = phrase->getTarget();
	if (!TheDataset.isAccessible(targetRow))
		TAME_REFUSE("TAME_NEED_TARGET");
	CCreature *creature = CreatureManager.getCreature(targetRow);
	if (!creature || creature->isDead())
		TAME_REFUSE("TAME_NOT_TAMEABLE");
	const CStaticCreatures *form = creature->getForm();
	if (!form)
		TAME_REFUSE("TAME_NOT_TAMEABLE");

	// only ordinary fauna sheets ("ch..." herbivores and "cc..." carnivores): no npc, no pet ("c_..."), no named
	// creature or boss. (The AI group alias is not a test: the EGS does not know it for every fauna creature.)
	const std::string sheetName = creature->getType().toString();
	if (sheetName.size() < 3 || sheetName[0] != 'c' || (sheetName[1] != 'h' && sheetName[1] != 'c'))
		TAME_REFUSE("TAME_NOT_TAMEABLE");

	const TAMING::TBeastClass cls = TAMING::beastClass(form->getRace());
	if (cls == TAMING::NotTameable)
		TAME_REFUSE("TAME_NOT_TAMEABLE");
	if (cls == TAMING::Carnivore && !_PredatorLore)
		TAME_REFUSE("TAME_NEED_PREDATOR_LORE");

	// full life and in no fight
	if (creature->currentHp() < creature->maxHp() || !creature->getAggroList().empty())
		TAME_REFUSE("TAME_BEAST_HURT");

	// the level of the beast: at most a little above the taming level of the player, and what the phrase tames
	const sint32 beastLevel = (sint32)form->getXPLevel();
	if (beastLevel > player->getSkillValue(tameTopSkill(cls)) + TameLevelMargin.get())
		TAME_REFUSE("TAME_BEAST_TOO_STRONG");
	if (beastLevel > (sint32)_MaxBeastLevel)
		TAME_REFUSE("TAME_BEAST_ABOVE_ACTION");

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
	}
	else
	{
		// the second validation, at the end of the cast
		if (beast->getEntityRowId() != _Beast || interrupted(player, beast))
		{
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
		if (player)
			PHRASE_UTILITIES::sendDynamicSystemMessage(player->getEntityRowId(), "TAME_INTERRUPTED");
		_MessageSent = true;
		return false;
	}
	return true;
}

//-----------------------------------------------
void CTameTimedAction::stopAction(CTimedActionPhrase *phrase, CEntityBase *actor)
{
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
	if (!check(phrase, player, beast, cls, true))
		return;

	const CStaticCreatures *form = beast->getForm();
	const TDataSetRow playerRow = player->getEntityRowId();

	// the taming skill the player uses: the deepest unlocked one of the chain of the beast
	const SKILLS::ESkills topSkill = tameTopSkill(cls);
	const SKILLS::ESkills usedSkill = player->getFirstUnlockedParentSkill(topSkill);
	const sint32 beastLevel = (sint32)form->getXPLevel();

	// the chance: the fight action success table on (taming skill - level of the beast), the table the client shows
	// for the action (75% at the level of the player, 65% at 10 levels above), then Steady Hand and Ecosystem Lore
	sint32 chance = (sint32)CStaticSuccessTable::getSuccessChance(SUCCESS_TABLE_TYPE::FightPhrase, player->getSkillValue(topSkill) - beastLevel);
	chance += (sint32)_SteadyPercent;
	if (_EcosystemLore != ECOSYSTEM::unknown && form->getEcosystem() == _EcosystemLore)
		chance += (sint32)TameEcosystemLorePercent.get();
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

	if (success)
	{
		// a beast that could not be kept anyway (no room for the companion or its ticket) stays where it is, and nothing
		// is spent. The companion itself is only given when the player answers Keep (TAMING::answerKeep).
		const EGSPD::CPeople::TPeople race = form->getRace();
		const CSheetId ticket = TAMING::companionTicket(race);
		const bool keepable = ticket != CSheetId::Unknown;
		if (keepable)
		{
			if (player->getFreePetSlot(ticket) < 0)
			{
				PHRASE_UTILITIES::sendDynamicSystemMessage(playerRow, "TAME_ALREADY_COMPANION");
				return;
			}
			CInventoryPtr bag = player->getInventory(INVENTORIES::bag);
			if (bag == NULL || bag->getFreeSlotCount() == 0)
			{
				PHRASE_UTILITIES::sendDynamicSystemMessage(playerRow, "TAME_BAG_FULL");
				return;
			}
		}

		spendFocus(player);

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
		beast->requestDespawn(TameDespawnDelayTicks.get());

		PROGRESSIONPVE::CCharacterProgressionPVE::getInstance()->actionReport(report, true, false);

		if (keepable)
		{
			// the Keep/Release window: the companion comes on Keep, the beast is gone either way
			PHRASE_UTILITIES::sendDynamicSystemMessage(playerRow, "TAME_SUCCESS_CALMED");
			TAMING::askKeep(*player, beast->getType(), race);
		}
		else
			PHRASE_UTILITIES::sendDynamicSystemMessage(playerRow, "TAME_SUCCESS_CANT_KEEP");
	}
	else
	{
		spendFocus(player);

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
void CTameTimedAction::spendFocus(CCharacter *player)
{
	SCharacteristicsAndScores &focus = player->getScores()._PhysicalScores[SCORES::focus];
	focus.Current = std::max((sint32)0, (sint32)focus.Current - _FocusCost);
}
