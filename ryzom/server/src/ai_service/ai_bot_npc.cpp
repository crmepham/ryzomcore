// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2010  Winch Gate Property Limited
//
// This source file has been modified by the following contributors:
// Copyright (C) 2020  Jan BOON (Kaetemi) <jan.boon@kaetemi.be>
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

#include "game_share/visual_slot_manager.h"
#include "server_share/r2_variables.h"

#include "ai_bot_npc.h"
#include "ai_grp_npc.h"
#include "ai_mgr_npc.h"
#include "ai_player.h"
#include "states.h"
#include "ai_profile_npc.h"
#include "ai_control_npc.h"

#include "ais_user_models.h"
#include "dyn_grp_inline.h"
#include "ring_scenario_guard.h"
#include "game_share/magic_fx.h"
#include "game_share/hit_type.h"

using namespace MULTI_LINE_FORMATER;

using namespace std;
using namespace RYAI_MAP_CRUNCH;

// Stuff used for management of log messages
static bool VerboseLog = false;
#define LOG if (!VerboseLog) { } else nlinfo

//////////////////////////////////////////////////////////////////////////////
// CSpawnBotNpc                                                             //
//////////////////////////////////////////////////////////////////////////////

CSpawnBotNpc::CSpawnBotNpc(TDataSetRow const& row, CBot& owner, NLMISC::CEntityId const& id, float radius, uint32 level, RYAI_MAP_CRUNCH::TAStarFlag denyFlags)
: CSpawnBot(row, owner, id, radius, level, denyFlags)
{
	_OldHpPercentage = -1.f;
	_NbCurrentDynChats = 0;
	_FacingTheta = 0;
	_FacingTick = 0;
	_AnimNextTick = 0;
	_AnimPlaying = false;
	_TrainNextTick = 0;
	_TrainStep = 0;
	_TrainRound = 0;
	_TrainSwingsLeft = 0;
}

bool CSpawnBotNpc::isBotAttackable() const
{
	return getPersistent().grp().getBotAttackable();
}

void CSpawnBotNpc::sendInfoToEGS() const
{
	if (!EGSHasMirrorReady)
		return;
	
	CSpawnBot::sendInfoToEGS();

	TGenNpcDescMsgImp msg;
	msg.setEntityIndex(dataSetRow());
	
	getPersistent().fillDescriptionMsg(msg);
	
	msg.setChat(_CurrentChatProfile);
	msg.send("EGS");
}

CSpawnGroupNpc& CSpawnBotNpc::spawnGrp() const
{
	return static_cast<CSpawnGroupNpc&>(CSpawnBot::spawnGrp());
}

void CSpawnBotNpc::processEvent(CCombatInterface::CEvent const& event)
{
	// no self aggro.
	if (event._targetRow==event._originatorRow)
		return;
	
	// Classic+ Predators: the Guard companion of a player never draws aggro
	{
		CAIEntityPhysical const* const originator = CAIS::instance().getEntityPhysical(event._originatorRow);
		if (originator && originator->getRyzomType()==RYZOMID::pack_animal)
			return;
	}
	
	if ((event._nature==ACTNATURE::FIGHT || event._nature==ACTNATURE::OFFENSIVE_MAGIC) && !getPersistent().ignoreOffensiveActions())
	{
		float aggro = event._weight;
		if (aggro > -0.20f)
		{
			aggro = -0.20f;
		}
		if (event._nature==ACTNATURE::OFFENSIVE_MAGIC)
		{
			aggro=(1.f+aggro)*0.5f-1.f; // maximize aggro for magic
			//insure if aggressor is player, player have it's target seted for BOSS assist
			CAIEntityPhysical	*ep=CAIS::instance().getEntityPhysical(event._originatorRow);
			CBotPlayer	*player=dynamic_cast<CBotPlayer*>(ep);
			if(player)
			{
				CAIEntityPhysical	*target=player->getVisualTarget();
				if (target)
					player->setTarget(target);
			}
		}
		addAggroFor(event._originatorRow, aggro, true);
		// Classic+: with CampNpcShareAggro at 0, in bandit and tribe camps only the NPC that is hit takes the aggro, unless
		// the camp is on one of the CampNpcShareAggroContinents (the Wastelands)
		AITYPES::TProfiles const activity = spawnGrp().activityProfile().getAIProfileType();
		bool shareAggro = CampNpcShareAggro || (activity!=AITYPES::ACTIVITY_BANDIT && activity!=AITYPES::ACTIVITY_TRIBU) || campSharesAggroHere();
		if (shareAggro)
			spawnGrp().addAggroFor(event._originatorRow, aggro, true);
	}
}

 void CSpawnBotNpc::update(uint32 ticks)
{
	++AISStat::BotTotalUpdCtr;
	++AISStat::BotNpcUpdCtr;
	
	// The update raises events of the group (the hp triggers, the events of the fight profile). The
	// handlers of an event are script, and a script can despawn this bot: the object, and with it
	// the profile that is being updated, then lives until this function returns (CBot::releaseSpawnObj).
	NLMISC::CSmartPtr<CSpawnBot> const keptForUpdate(this);

	{
		H_AUTO(AIHpTrig);
		// Fix for HP triggers
		// :FIXME: Clean that triggering stuff, make it generic
		CGroupNpc& persGrp = spawnGrp().getPersistent();
		if (persGrp.haveHpTriggers())
		{
			float newHpPercentage = getPhysical().hpPercentage();
			if (_OldHpPercentage>=0.f && newHpPercentage!=_OldHpPercentage)
			{
				persGrp.hpTriggerCb(_OldHpPercentage, newHpPercentage);
				if (isDespawned())
					return;
			}
			_OldHpPercentage = newHpPercentage;
		}
		else
		{
			_OldHpPercentage = getPhysical().hpPercentage();
		}
	}
	
	// A training bot does not play ANIMS: TRAIN wins when both are in the equipment (the two would fight over the bot mode and behaviour)
	if (getPersistent()._SpawnTrain != CBotNpc::TrainNone)
		updateTraining();
	else
		updateAnims();

	// Bot chat and dyn chat override AI profile unless fighting
	// The directing adjustment is done client-slide (each player sees the NPC facing him)
	if (!getActiveChats().empty())
		return;
	if (getNbActiveDynChats() > 0)
		return;
	if (isStuned())
		return;

	// position before profile update
	CAIPos const startPos = CAIPos(pos());

	// nullify _PlayerController if it is not valid anymore
	if (_PlayerController != NULL && !_PlayerController->isValid())
	{
		CSpawnBot* sp = _PlayerController->getSpawnBot();
		if (sp)
		{
			sp->getPersistent().notifyStopNpcControl();
		}		

		_PlayerController = NULL;		
		
	}

	if (_PlayerController == NULL)
	{
		if (!getAISpawnProfile().isNull())
		{
			H_AUTO(BotNpcUpdateProfile);
			updateProfile(ticks); // then we can update the current bot profile.
			if (isDespawned())
				return;
		}
	}
	else
	{
		H_AUTO(BotNpcUpdateControl);
		// if there is a valid player controller, it overrides the current profile
		_PlayerController->updateControl(ticks);
	}

	{
		H_AUTO(BotNpcUpdateAgro);
		// every time we need to update bot aggros.
		this->CBotAggroOwner::update(ticks);
	}

	// If sit and move then stand up

	if (IsRingShard)
	{	
		if (getMode() == MBEHAV::SIT
			&& (x().asInt() != startPos.x().asInt() || y().asInt() != startPos.y().asInt()) )
		{
   			setMode(MBEHAV::NORMAL);
		}

		
		if (_FacingTick != 0)
		{	
			uint32 tick = CTimeInterface::gameCycle();
			if ( (tick - _FacingTick) > 40)
			{
				setTheta(_FacingTheta);
				_FacingTick = 0;
			}
		}
	}

}

/**
 * A builder bot with animations (equipment entry 'ANIMS : eat,rest'): it stands (in its MODE posture) for 6 to 15 seconds, then is put
 * in one of its modes at random for 5 to 10 seconds, and so on. The client plays the idle animation of the animation set of the
 * mode ("<creature>_eat__"...) for every player, a mode is held as long as it is set. Other bots do nothing here.
 */
void CSpawnBotNpc::updateAnims()
{
	CBotNpc const& persistent = getPersistent();
	std::vector<MBEHAV::EMode> const& anims = persistent._SpawnAnims;
	if (anims.empty())
		return;

	uint32 const now = CTimeInterface::gameCycle();
	if (_AnimNextTick == 0)
	{
		// first change after a spawn (not all the bots of a group at the same moment)
		_AnimNextTick = now + 10 * (2 + CAIS::rand16(8));
		return;
	}
	if ((sint32)(now - _AnimNextTick) < 0)
		return;

	if (_AnimPlaying)
	{
		setMode(getPersistent()._SpawnMode);
		_AnimPlaying = false;
		_AnimNextTick = now + 10 * (persistent._AnimWaitMin + CAIS::rand16(persistent._AnimWaitMax - persistent._AnimWaitMin + 1));
	}
	else
	{
		setMode(anims[CAIS::rand16((uint32)anims.size())]);
		_AnimPlaying = true;
		_AnimNextTick = now + 10 * (persistent._AnimHoldMin + CAIS::rand16(persistent._AnimHoldMax - persistent._AnimHoldMin + 1));
	}
}

// Adds to 'best' the nearest spawned bot of the groups of a manager that has the given name (maxDist < 0: any distance)
static void findNamedBot(CManager& mgr, std::string const& name, CSpawnBot const* self, CAIPos const& from, double maxDist, CSpawnBot*& best, double& bestDist)
{
	for (CCont<CGroup>::iterator itGroup = mgr.groups().begin(), itGroupEnd = mgr.groups().end(); itGroup != itGroupEnd; ++itGroup)
	{
		CGroup* const group = *itGroup;
		for (CCont<CBot>::iterator itBot = group->bots().begin(), itBotEnd = group->bots().end(); itBot != itBotEnd; ++itBot)
		{
			CBot* const bot = *itBot;
			if (NLMISC::nlstricmp(bot->getName(), name) != 0)
				continue;
			CSpawnBot* const spawn = bot->getSpawnObj();
			if (spawn == NULL || spawn == self || !spawn->isAlive())
				continue;
			double const dist = from.distTo(spawn->pos());
			if ((maxDist >= 0.0 && dist > maxDist) || (best != NULL && dist >= bestDist))
				continue;
			best = spawn;
			bestDist = dist;
		}
	}
}

/// The spawned bot a training action is aimed at: the nearest one of the manager of this bot with the name of the equipment
/// entry, else the nearest one with that name in the other managers of the AI instance within 30 m. NULL when none is spawned.
CSpawnBot* CSpawnBotNpc::findTrainTarget() const
{
	std::string const& name = getPersistent()._SpawnTrainTarget;
	if (name.empty())
		return NULL;

	CManager* const mgr = getPersistent().getGroup().getOwner();
	if (mgr == NULL)
		return NULL;

	CSpawnBot* best = NULL;
	double bestDist = 0.0;
	CAIPos const from = CAIPos(pos());
	findNamedBot(*mgr, name, this, from, -1.0, best, bestDist);
	if (best != NULL)
		return best;

	CAIInstance* const instance = dynamic_cast<CAIInstance*>(mgr->getOwner());
	if (instance == NULL)
		return NULL;
	for (CCont<CManager>::iterator itMgr = instance->managers().begin(), itMgrEnd = instance->managers().end(); itMgr != itMgrEnd; ++itMgr)
	{
		CManager* const other = *itMgr;
		if (other != mgr)
			findNamedBot(*other, name, this, from, 30.0, best, bestDist);
	}
	return best;
}

/// One step of a training action: the EGS sets the target list of this bot (the target, or the bot itself when the target is
/// CEntityId::Unknown) and its behaviour, nothing else (no damage, no aggro, no combat state).
void CSpawnBotNpc::sendTrainStep(NLMISC::CEntityId const& target, MBEHAV::CBehaviour const& behaviour) const
{
	NLMISC::CEntityId botId = getEntityId();
	if (botId == NLMISC::CEntityId::Unknown)
		return;
	NLMISC::CEntityId targetId = target;
	MBEHAV::CBehaviour bh = behaviour;
	// the clients play no sound for a silent bot (bit 7 of Data2, read by the client on every behaviour)
	bh.setSilent(getPersistent()._SpawnTrainSilent);

	NLNET::CMessage msgout("BOT_TRAIN_ACTION");
	msgout.serial(botId);
	msgout.serial(targetId);
	msgout.serial(bh);
	NLNET::CUnifiedNetwork::getInstance()->send("EGS", msgout);
}

/**
 * A training bot (equipment entry 'TRAIN : <action> [target]'): one action of a town training group, over and over, for show only.
 * The first step comes 2 to 11 seconds after the spawn (the bots of a group are not in sync), then every action is
 * followed by a pause of 3 to 8 seconds. The bot turns to its target before it acts. The steps, as a player would send them:
 *  - cast_off / cast_heal: the bot goes to COMBAT mode (a player does the same when it casts or fights: the animation sets of
 *    the NORMAL mode have the init and end cast animations only, the begin, loop and success ones are in the COMBAT sets, and
 *    a state a set does not have leaves the bot frozen in the last pose it played), 1.5 seconds later the begin of a cast
 *    (CAST_OFF / CAST_CUR), 2 to 3 seconds later the success of it (CAST_OFF_SUCCESS / CAST_CUR_SUCCESS) with the spell FX that
 *    plays on the target (the FX rotates for cast_off), 1.5 seconds later back to the mode of the bot. The success is what ends
 *    the cast animation on the clients; when the target is gone by then the cast ends as a failure.
 *  - craft / repair: FABER / REPAIR, 4 to 6 seconds later FABER_END / REPAIR_END. The use animations are only in the sets of
 *    a tool in the right hand (RI : <tool>.sitem), the NORMAL set without a tool has none.
 *  - forage: EXTRACTING, 6 to 8 seconds later EXTRACTING_END (the prospecting states are not in the animation sets of the
 *    NORMAL mode). With a target the bot faces it (a bot with the CLIENT_SHEET of a forage source is the node it digs at).
 *  - melee: COMBAT mode (the attack animations are only in the COMBAT sets), 1.5 seconds later 2 to 4 swings (DEFAULT_ATTACK,
 *    no damage) 2 to 3 seconds apart, 1.5 seconds later back to the mode of the bot.
 * Every step changes the behaviour of the bot, and the EGS sets the time bits of it: the clients play it again.
 */
void CSpawnBotNpc::updateTraining()
{
	CBotNpc const& npc = getPersistent();
	uint32 const now = CTimeInterface::gameCycle();
	if (_TrainNextTick == 0)
	{
		_TrainNextTick = now + 10 * (2 + CAIS::rand16(10));
		return;
	}
	if ((sint32)(now - _TrainNextTick) < 0)
		return;

	// pause between two actions: 3 to 8 seconds
	uint32 const pause = 10 * (3 + CAIS::rand16(6));

	// do not start an action while the bot talks to a player (one that is going on is finished)
	if (_TrainStep == 0 && (!getActiveChats().empty() || getNbActiveDynChats() > 0 || isStuned()))
	{
		_TrainNextTick = now + 20;
		return;
	}

	switch (npc._SpawnTrain)
	{
	case CBotNpc::TrainCastOff:
	case CBotNpc::TrainCastHeal:
	{
		bool const offensive = (npc._SpawnTrain == CBotNpc::TrainCastOff);
		bool const needTarget = !npc._SpawnTrainTarget.empty();
		CSpawnBot* const target = needTarget ? findTrainTarget() : NULL;
		NLMISC::CEntityId const targetId = target ? target->getEntityId() : NLMISC::CEntityId::Unknown;
		switch (_TrainStep)
		{
		case 0:
			// the target is not spawned: skip this action
			if (needTarget && target == NULL)
			{
				_TrainNextTick = now + pause;
				return;
			}
			if (target)
				setTheta(pos().angleTo(target->pos()));
			setMode(MBEHAV::COMBAT);
			_TrainStep = 1;
			_TrainNextTick = now + 15;
			break;
		case 1:
			if (needTarget && target == NULL)
			{
				// the target is gone: give up this action
				_TrainStep = 3;
				_TrainNextTick = now;
				break;
			}
			sendTrainStep(targetId, MBEHAV::CBehaviour(offensive ? MBEHAV::CAST_OFF : MBEHAV::CAST_CUR));
			_TrainStep = 2;
			_TrainNextTick = now + 20 + CAIS::rand16(11);
			break;
		case 2:
			if (needTarget && target == NULL)
			{
				// the target is gone: end the cast anyway, else the clients keep the bot casting
				sendTrainStep(NLMISC::CEntityId::Unknown, MBEHAV::CBehaviour(offensive ? MBEHAV::CAST_OFF_FAIL : MBEHAV::CAST_CUR_FAIL));
			}
			else
			{
				static MAGICFX::TMagicFx const offensiveFx[] = { MAGICFX::Fire, MAGICFX::Acid, MAGICFX::Cold, MAGICFX::Rot };
				MBEHAV::CBehaviour bh(offensive ? MBEHAV::CAST_OFF_SUCCESS : MBEHAV::CAST_CUR_SUCCESS);
				// the spell mode of a spell on one target (the same as the cast of a player)
				bh.Spell.SpellMode = MAGICFX::Chain;
				bh.Spell.SpellId = offensive ? offensiveFx[_TrainRound % (sizeof(offensiveFx) / sizeof(offensiveFx[0]))] : MAGICFX::HealHP;
				bh.Spell.SpellIntensity = 3;
				bh.Spell.Resist = 0;
				// 0 = cast animation and FX on the target list (1 would skip the cast animation)
				bh.Spell2.SelfSpell = 0;
				sendTrainStep(targetId, bh);
			}
			++_TrainRound;
			_TrainStep = 3;
			_TrainNextTick = now + 15;
			break;
		default:
			// back to the posture of the bot
			setMode(npc._SpawnMode);
			_TrainStep = 0;
			_TrainNextTick = now + pause;
			break;
		}
		break;
	}

	case CBotNpc::TrainCraft:
	case CBotNpc::TrainRepair:
	{
		bool const craft = (npc._SpawnTrain == CBotNpc::TrainCraft);
		if (_TrainStep == 0)
		{
			sendTrainStep(NLMISC::CEntityId::Unknown, MBEHAV::CBehaviour(craft ? MBEHAV::FABER : MBEHAV::REPAIR));
			_TrainStep = 1;
			_TrainNextTick = now + 10 * (4 + CAIS::rand16(3));
		}
		else
		{
			sendTrainStep(NLMISC::CEntityId::Unknown, MBEHAV::CBehaviour(craft ? MBEHAV::FABER_END : MBEHAV::REPAIR_END));
			_TrainStep = 0;
			_TrainNextTick = now + pause;
		}
		break;
	}

	case CBotNpc::TrainForage:
	{
		if (_TrainStep == 0)
		{
			// turn to the node: skip this action when it is not spawned
			if (!npc._SpawnTrainTarget.empty())
			{
				CSpawnBot* const target = findTrainTarget();
				if (target == NULL)
				{
					_TrainNextTick = now + pause;
					return;
				}
				setTheta(pos().angleTo(target->pos()));
			}
			MBEHAV::CBehaviour bh(MBEHAV::EXTRACTING);
			bh.ForageExtraction.Level = 3; // size of the trail of the tool
			sendTrainStep(NLMISC::CEntityId::Unknown, bh);
			_TrainStep = 1;
			_TrainNextTick = now + 10 * (6 + CAIS::rand16(3));
		}
		else
		{
			sendTrainStep(NLMISC::CEntityId::Unknown, MBEHAV::CBehaviour(MBEHAV::EXTRACTING_END));
			_TrainStep = 0;
			_TrainNextTick = now + pause;
		}
		break;
	}

	case CBotNpc::TrainMelee:
	{
		CSpawnBot* const target = findTrainTarget();
		if (_TrainStep == 0)
		{
			// the target is not spawned: skip this action
			if (target == NULL)
			{
				_TrainNextTick = now + pause;
				return;
			}
			setTheta(pos().angleTo(target->pos()));
			setMode(MBEHAV::COMBAT);
			_TrainSwingsLeft = 2 + CAIS::rand16(3);
			_TrainStep = 1;
			_TrainNextTick = now + 15;
		}
		else if (_TrainStep == 1 && target != NULL)
		{
			setTheta(pos().angleTo(target->pos()));
			// a hit that does no damage (DeltaHP 0 shows no number): the swing animation and the impact FX on the target
			MBEHAV::CBehaviour bh(MBEHAV::DEFAULT_ATTACK);
			bh.Combat.HitType = HITTYPE::Hit;
			bh.Combat.ImpactIntensity = 2;
			sendTrainStep(target->getEntityId(), bh);
			if (--_TrainSwingsLeft == 0)
			{
				_TrainStep = 2;
				_TrainNextTick = now + 15;
			}
			else
				_TrainNextTick = now + 20 + CAIS::rand16(11);
		}
		else
		{
			// done (or the target is gone): back to the posture of the bot
			setMode(npc._SpawnMode);
			_TrainStep = 0;
			_TrainNextTick = now + pause;
		}
		break;
	}

	default:
		break;
	}
}

void CSpawnBotNpc::restartTraining()
{
	_TrainStep = 0;
	_TrainSwingsLeft = 0;
	_TrainNextTick = 0; // decided again at the next update, a few seconds later
	setMode(getPersistent()._SpawnMode);
}

void CSpawnBotNpc::restartAnims()
{
	_AnimPlaying = false;
	_AnimNextTick = 0; // decided again at the next update, a few seconds later
	setMode(getPersistent()._SpawnMode);
}

void CSpawnBotNpc::setFacing(CAngle theta)
{
	if (_FacingTick == 0)
	{
		_FacingTheta = pos().theta();
	}
	
	setTheta(theta);
	_FacingTick = CTimeInterface::gameCycle();
}

void CSpawnBotNpc::setUserModelId(const std::string &id)
{
	_UserModelId = id;
}

void CSpawnBotNpc::setCustomLootTableId(const std::string &id)
{
	_CustomLootTableId = id;
}


void CSpawnBotNpc::setPrimAlias(uint32 primAlias)
{
	_PrimAlias = primAlias;
}
void CSpawnBotNpc::updateChat(CAIState const* state)
{
	if (!state)
		return;
	CBotNpc const& botNpc = getPersistent();
	
	FOREACHC(itChat, CCont<CAIStateChat>, state->chats())
	{
		if (!itChat->testCompatibility(botNpc))
			continue;
		
		// update chat information if any
		CNpcChatProfileImp const* const chatProfile = botNpc.getChat();
		if (chatProfile)
		{
			_CurrentChatProfile = CNpcChatProfileImp::combineChatProfile(*chatProfile, itChat->getChat());
			// the chat profile has been combined, send it to EGS
			sendInfoToEGS();
		}
		break;
	}
}

std::vector<std::string> CSpawnBotNpc::getMultiLineInfoString() const
{
	std::vector<std::string> container;
	std::vector<std::string> strings;
	
	
	pushTitle(container, "CSpawnBotNpc");
	strings.clear();
	strings = CSpawnBot::getMultiLineInfoString();
	FOREACHC(itString, std::vector<std::string>, strings)
		pushEntry(container, *itString);
	pushEntry(container, "profile: " + CProfilePtr::getOneLineInfoString());
	pushEntry(container, "state: " + spawnGrp().getPersistent().buidStateInstanceDebugString());
	std::string userModelId = getPersistent().getUserModelId();
	if (!(userModelId.empty()))
	{
		pushEntry(container, "UserModelId: " + userModelId);
	}
	if (_CurrentChatProfile.getMissions().empty())
		pushEntry(container, "no mission");
	else
	{
		vector<uint32> const& missions = _CurrentChatProfile.getMissions();
		pushEntry(container, "missions:");
		for (size_t i=0; i<missions.size(); ++i)
		{
			string name = getAIInstance()->findMissionName(missions[i]);
			pushEntry(container, NLMISC::toString("          %u (%s)", missions[i], name.c_str()));
		}
	}
	pushFooter(container);
	
	
	return container;
}

void CSpawnBotNpc::beginBotChat(CBotPlayer* plr)
{
#ifdef NL_DEBUG
	for (size_t i=0; i<_ActiveChats.size(); ++i)
	{
		if (_ActiveChats[i]==plr)
			nlwarning("Chat pair added more than once!!!");
	}
#endif
	
	// add an entry to the bot chat vector
	_ActiveChats.push_back(plr);
}

void CSpawnBotNpc::endBotChat(CBotPlayer* plr)
{
	// run through the bot chat vector looking for a player to erase
	for (size_t i=0;i<_ActiveChats.size();++i)
	{
		if	(_ActiveChats[i]!=plr)
			continue;
		
		// we've found a match for the player so remove the entry from the _aciveChats vector and return
		_ActiveChats[i]	= _ActiveChats[_ActiveChats.size()-1];
		_ActiveChats.pop_back();
		
#ifdef NL_DEBUG
		for (size_t j=i;j<_ActiveChats.size();++j)
		{
			if (_ActiveChats[i]==plr)
			{
				nlwarning("Chat pair removed but another of the same still exists!!!");
			}
		}
#endif
		return;
	}
	// we should never end up here!
	nlwarning("Chat pair removed but not previously added!!!");
}

// Classic+: whether the camps (bandits, tribes) of this bot's continent still fight as one (CampNpcShareAggroContinents)
bool CSpawnBotNpc::campSharesAggroHere() const
{
	std::vector<std::string> continents;
	NLMISC::splitString(CampNpcShareAggroContinents.get(), " ", continents);
	CAIInstance const* const instance = getPersistent().getOwner()->getAIInstance();
	return instance && std::find(continents.begin(), continents.end(), instance->getContinentName()) != continents.end();
}

void CSpawnBotNpc::propagateAggro() const
{
	if (getAggroPropagationRadius()<0.f)
		return;
	// Classic+: with CampNpcShareAggro at 0, the groups of a tribe do not come to help each other, except where camps fight as one
	if (!CampNpcShareAggro && !campSharesAggroHere())
		return;
	CGroup* pGroup = getPersistent().getOwner();
	CSpawnGroup* spGroup = pGroup->getSpawnObj();
	CDynGrpBase* myDgb = pGroup->getGrpDynBase();
	nlassert(myDgb);
	CFamilyBehavior* myfb = myDgb->getFamilyBehavior();
	
	CAIVision<CPersistentOfPhysical> vision;
	// look for bots around
	vision.updateBotsAndPlayers(pGroup->getAIInstance(), CAIVector(pos()), 0, (uint32)getAggroPropagationRadius());
	
	typedef map<CSpawnBot*, float> TCandidatesCont;
	TCandidatesCont	candidates;
	
	if (myfb!=NULL)
	{
		FOREACH(it, CAIVision<CPersistentOfPhysical>, vision)
		{
			CBot& otherPBot = static_cast<CBot&>(*it);
			CSpawnBot* otherSpBot = otherPBot.getSpawnObj();
			CGroup* otherPGroup = otherPBot.getOwner();
			CSpawnGroup* otherSpGroup = otherPGroup->getSpawnObj();
			
			// If bot is in our group skip it
			if (otherSpGroup==spGroup)
				continue;
			
			// If bot is not in a dynamic system skip it
			CDynGrpBase* otherDGB = otherPGroup->getGrpDynBase();
			if (!otherDGB)
				continue;
			
			// If bot is not in our family skip it
			CFamilyBehavior* otherFB = otherDGB->getFamilyBehavior();
			if (otherFB!=myfb)
				continue;
			
			// ok, this group should help us !
			
			// TODO : take only groups with the 'activity_figth' property
			// filter out if the group is already in combat mode
			
			// If group is not spawned skip it (???) (:TODO: See why this test)
			if (!otherPGroup->isSpawned())
				continue;
			
			CProfilePtr& otherFightProfile = otherSpGroup->fightProfile();
			
			if (!otherFightProfile.getAIProfile() || otherFightProfile.getAIProfileType()!=AITYPES::FIGHT_NORMAL || !(static_cast<CGrpProfileFight*>(otherFightProfile.getAIProfile())->stillHaveEnnemy()))
			{
				float dist = (float)CAIVector(otherSpBot->pos()).quickDistTo(pos());
				if (dist<getAggroPropagationRadius())
					candidates[otherSpBot] = dist;
			}
		}
	}
	
	if (!candidates.empty())
		nldebug("Tick %u, prop aggro from %p to %u bots", CTickEventHandler::getGameCycle(), this, candidates.size());
	
	FOREACH (it, TCandidatesCont, candidates)
	{
		float propFactor = 1.0f - (it->second / getAggroPropagationRadius());
		nldebug("  prop aggro from %p to %p at %f meters, prop factor = %f",
			this,
			it->first,
			it->second,
			propFactor);
		// add aggro list of this group to the other group pondered by distance
		it->first->mergeAggroList(*this, propFactor);
	}
}

float CSpawnBotNpc::getReturnDistCheck() const
{
	if (getPersistent().isSheetValid() && getPersistent().getSheet()->AggroReturnDistCheck()>=0.f)
		return getPersistent().getSheet()->AggroReturnDistCheck();
	else
		return AggroReturnDistCheckNpc;
}

void CSpawnBotNpc::setPlayerController(CBotPlayer* player)
{
	if (player != NULL)
	{
		_PlayerController = new CPlayerControlNpc(player, this);
		nlassert(_PlayerController->isValid());

	}
	else
	{
		_PlayerController = NULL;
	}
}

void CSpawnBotNpc::setCurrentChatProfile(CNpcChatProfileImp* chatProfile)
{
	if (chatProfile)
		_CurrentChatProfile = *chatProfile;
	else			
		_CurrentChatProfile.clear();	// clear the chat profile
}

CBotNpc& CSpawnBotNpc::getPersistent() const
{
	return static_cast<CBotNpc&>(CSpawnBot::getPersistent());
}

//////////////////////////////////////////////////////////////////////////////
// CBotNpc                                                                  //
//////////////////////////////////////////////////////////////////////////////

CBotNpc::CBotNpc(CGroup* owner, CAIAliasDescriptionNode* alias)
: CBot(owner, alias)
, _Sheet(NULL)
{
	_Sheet = CBotNpcSheetPtr(new CBotNpcSheet(NULL));
	_Sheet->setSheet(CBot::getSheet());
	init();
}

CBotNpc::CBotNpc(CGroup* owner, uint32 alias, std::string const& name)
: CBot(owner, alias, name)
, _Sheet(NULL)
{
	_Sheet = CBotNpcSheetPtr(new CBotNpcSheet(NULL));
	_Sheet->setSheet(CBot::getSheet());
	init();
}

CBotNpc::~CBotNpc() 
{
	if (isSpawned())
	{
		despawnBot();
	}
}

void CBotNpc::calcSpawnPos(RYAI_MAP_CRUNCH::CWorldMap const& worldMap)
{
	// a place drawn from the state: the height given with the start position is not its height
	m_HasStartHeight = false;
	CAIStatePositional const* const state = static_cast<CAIStatePositional*>(grp().getStartState());
	RYAI_MAP_CRUNCH::CWorldPosition	wp;
	uint32 maxTries = 100;
	
	breakable
	{
		if (!state)
			break;
		
		if (state->shape().hasPatat() && state->shape().getRandomPosCount())
		{
			do
			{
				RYAI_MAP_CRUNCH::CWorldPosition wp;
				state->shape().getRandomPos(wp);
				_StartPos.setXY(wp);
				maxTries--;
			} while(!worldMap.setWorldPosition(_VerticalPos, wp, _StartPos) && maxTries);
			_StartPos.setTheta(0); // to initialise among vertices deltas (no?).
			break;
		}
		
		if (!state->shape().hasPoints())
			break;
		
		std::vector<CShape::TPosition> const& posList = state->shape().getGeometry();		
		do
		{
			const	uint32 a=CAIS::rand16((uint32)posList.size());
			const	uint32 b=(a+1)%posList.size();
			const	double weight=CAIS::frand();
			_StartPos.setXY(posList[a].toAIVector()+(posList[b].toAIVector()-posList[a].toAIVector())*weight);
			--maxTries;
		} while	(!worldMap.setWorldPosition(_VerticalPos, wp, _StartPos) && maxTries);
		_StartPos.setTheta(0);	// to initialise among vertices deltas (no?).
	}

	if (!wp.isValid() && !isStuck())
		RYAI_GROUP_WARNING(getOwner(), NLMISC::toString("Cannot generate a valid position for Npc %s", getFullName().c_str()));
}

CGroupNpc& CBotNpc::grp() const
{
	return *static_cast<CGroupNpc*>(getOwner());
}

void CBotNpc::setUserModelId(const std::string &userModelId)
{
	if (!userModelId.empty())
	{
		if (!CAIUserModelManager::getInstance()->isUserModel(_PrimAlias, userModelId))
		{
			nlwarning("Error while parsing equipment params: cannot find user model id '%s' associated to primAlias '%u'", userModelId.c_str(), _PrimAlias);
			_UserModelId = "";
			return;
		}
		_UserModelId = userModelId;
	}
}

void CBotNpc::setCustomLootTableId(const std::string &customLootTableId)
{
	if (!customLootTableId.empty())
	{
		if (!CAIUserModelManager::getInstance()->isCustomLootTable(_PrimAlias, customLootTableId))
		{
			nlwarning("Error while parsing equipment params: invalid customLootTableId specified: '%s'", customLootTableId.c_str());
			_CustomLootTableId = "";
			return;
		}
		_CustomLootTableId = customLootTableId;
	}
}

std::string CBotNpc::getUserModelId()
{
	return _UserModelId;
}

std::string CBotNpc::getCustomLootTableId()
{
	return _CustomLootTableId;
}

void CBotNpc::setPrimAlias(uint32 alias) 
{ 
	_PrimAlias = alias;
}


uint32 CBotNpc::getPrimAlias() const 
{ 
	return _PrimAlias; 
}


void CBotNpc::fillDescriptionMsg(RYMSG::TGenNpcDescMsg& msg) const
{
	msg.setPlayerAttackable(grp().getPlayerAttackable());
	msg.setBotAttackable(grp().getBotAttackable());
	msg.setAlias(getAlias());
	msg.setGrpAlias(grp().getAlias());
	
	msg.setSheet(getSheet()->SheetId());
	
	msg.setRightHandItem(getSheet()->RightItem());
	msg.setRightHandItemQuality(1);
	
	msg.setLeftHandItem(getSheet()->LeftItem());
	msg.setLeftHandItemQuality(1);
	
	msg.setDontFollow(isStuck());
	msg.setBuildingBot(isBuildingBot());
	
	for	(size_t i=0; i<_LootList.size(); ++i)
	{
		NLMISC::CSheetId const& sheetRef = _LootList[i];
		if (sheetRef!=NLMISC::CSheetId::Unknown)
			msg.getLootList().push_back(sheetRef);
	}

	CGroupNpc::TFactionAttackableSet const& factionAttackableAbove = grp().getFactionAttackableAbove();
	FOREACHC(itFaction, CGroupNpc::TFactionAttackableSet, factionAttackableAbove)
		msg.getOptionalProperties().push_back("FactionAttackableAbove:" + itFaction->first + ":" + NLMISC::toString(itFaction->second));
	CGroupNpc::TFactionAttackableSet const& factionAttackableBelow = grp().getFactionAttackableBelow();
	FOREACHC(itFaction, CGroupNpc::TFactionAttackableSet, factionAttackableBelow)
		msg.getOptionalProperties().push_back("FactionAttackableBelow:" + itFaction->first + ":" + NLMISC::toString(itFaction->second));

	msg.setMaxHitRangeForPC(_MaxHitRangeForPC);

//	msg.setIsMissionStepIconDisplayable(_MissionIconFlags.IsMissionStepIconDisplayable);
//	msg.setIsMissionGiverIconDisplayable(_MissionIconFlags.IsMissionGiverIconDisplayable);
	msg.setUserModelId(_UserModelId);
	msg.setCustomLootTableId(_CustomLootTableId);
	msg.setPrimAlias(_PrimAlias);
}

// :KLUDGE: This methods is a part of the trick for bot respawn
// :TODO: Clean that mess
bool CBotNpc::finalizeSpawnNpc()
{
	// For squads, setup specific mirror properties
	COutpost* ownerOutpost = dynamic_cast<COutpost*>(getOwner()->getOwner()->getOwner());
	if (ownerOutpost)
	{
		// Propagate the alliance id and outpost alias to the instanciated bot
		// Currently, all squads are assumed to be defender of the outpost (not attacker)
		getSpawn()->setOutpostAlias(ownerOutpost->getAlias());
		getSpawn()->setOutpostSide(_OutpostSide);
	}
	
	CMirrors::initSheetServer(getSpawn()->dataSetRow(), getSheet()->SheetId());
	
	getSpawn()->setCurrentChatProfile(_ChatProfile);
	getSpawn()->sendInfoToEGS();
	
	// a bot with a posture (builder tool) sits or rests from its spawn; nothing in its profile stands it up (see CSpawnBotNpc::update for the Ring)
	if (_SpawnMode != MBEHAV::NORMAL)
		getSpawn()->setMode(_SpawnMode);
	
	if (_useVisualProperties)	// use VisualPropertyA, B, C
	{
		sendVisualProperties();
	}
	else	// use alternate VPA
	{
		sendVPA	();
	}
	
	getSpawn()->spawnGrp().botHaveSpawn(this);
	
	return true;
}

void CBotNpc::initAdditionalMirrorValues()
{
	// Write the Mission Alias to mirror now - it must be done before CMirrors::declareEntity()
	// to ensure the FS will receive the Sheet and it at the same time, hence it can't be
	// done in finalizeSpawnNpc(), which is called after that
	EGSPD::CPeople::TPeople race = getSheet()->Race();
	if (race < EGSPD::CPeople::Creature ||
		race == EGSPD::CPeople::Kami ||
		race == EGSPD::CPeople::Unknown) // only for humanoid NPCs and bot objects (beware, even some creatures have the entity type RYZOMID::npc)
	{
		//if ((_ChatProfile != NULL) && (!_ChatProfile->getMissions().empty())) // only if the bot has missions to give: not
		CMirrors::initNPCAlias(getSpawn()->dataSetRow(), getAlias());
	}
}

bool CBotNpc::spawn()
{
	if (!isSheetValid())
	{
		RYAI_GROUP_WARNING(getOwner(), NLMISC::toString("spawn() Aborted for bot '%s' due to bad sheet", getFullName().c_str()));
		return false;
	}
	
	if (!CBot::spawn())
		return false;
	
	// :KLUDGE: Last part calls a tricky method also called by sheetChanged
	// :TODO: Clean that mess
	return finalizeSpawnNpc();
}

void CBotNpc::sendVPA()	// alternate VPA
{
	SAltLookProp visProp;
	//	sets weapons information.
	{
		CVisualSlotManager* visualSlotManager = CVisualSlotManager::getInstance();
		NLMISC::CSheetId rightSheet = getSheet()->RightItem();
		NLMISC::CSheetId leftSheet = getSheet()->LeftItem();
		
		visProp.Element.WeaponRightHand = visualSlotManager->rightItem2Index(rightSheet);
		visProp.Element.WeaponLeftHand = visualSlotManager->leftItem2Index(leftSheet);
	}
	
	// setting up the visual property A mirror record	
	visProp.Element.ColorTop   = getSheet()->ColorBody();
	visProp.Element.ColorBot   = getSheet()->ColorLegs();
	visProp.Element.ColorHair  = getSheet()->ColorHead();
	visProp.Element.ColorGlove = getSheet()->ColorHands();
	visProp.Element.ColorBoot  = getSheet()->ColorFeets();
	visProp.Element.ColorArm   = getSheet()->ColorArms();
	visProp.Element.Hat = _Hat;
	visProp.Element.Seed = getAlias()!=0?getAlias():(uint32)(size_t)(void*)this;
	LOG("BOT: %s  L: %d  R: %u  H: %u  CHEAD: %u  CARMS: %u  CHANDS: %u CBODY: %u CLEGS: %u CFEETS: %u SEED: %u",
		getName().c_str(),
		visProp.Element.WeaponLeftHand,
		visProp.Element.WeaponRightHand,
		visProp.Element.Hat,
		visProp.Element.ColorTop,
		visProp.Element.ColorBot,
		visProp.Element.ColorHair,
		visProp.Element.ColorGlove,
		visProp.Element.ColorBoot,
		visProp.Element.ColorArm,
		visProp.Element.Seed);
	
	CMirrors::setVPA(getSpawn()->dataSetRow(), visProp);
}

void CBotNpc::sendVisualProperties()	// VisualPropertyA, B, C
{
	if (getSpawn())
	{
		CMirrors::setVisualPropertyA( getSpawn()->dataSetRow(), _VisualPropertyA );
		CMirrors::setVisualPropertyB( getSpawn()->dataSetRow(), _VisualPropertyB );
		CMirrors::setVisualPropertyC( getSpawn()->dataSetRow(), _VisualPropertyC );
	}
}

bool CBotNpc::reSpawn(bool sendMessage)
{
	if (!spawn())
		return false;
	
	getSpawn()->updateChat(grp().getCAIState());
	return true;
}

void CBotNpc::despawnBot()
{
	if (isSpawned())
	{
		getSpawn()->spawnGrp().botHaveDespawn(this);
		CBot::despawnBot();
	}
}

void CBotNpc::equipmentInit()					
{
	_Sheet->reset();
	_Hat = false;
	_SpawnMode = MBEHAV::NORMAL;
	_SpawnAnims.clear();
	_SpawnTrain = TrainNone;
	_SpawnTrainTarget.clear();
	_SpawnTrainSilent = false;
	_AnimWaitMin = 6;
	_AnimWaitMax = 15;
	_AnimHoldMin = 5;
	_AnimHoldMax = 10;
	_useVisualProperties = false;	// default is to use alternate VPA
	_VisualPropertyA = 0;
	_VisualPropertyB = 0;
	_VisualPropertyC = 0;
	_FaunaBotUseBotName = false;
}

// 'TRAIN : <action> [target bot name] [| silent]': the action is one of cast_off (needs a target), cast_heal (target or self), craft, repair,
// forage, melee (needs a target). The target is the full bot name of the primitive ("Name$title$").
// The optional suffix '| silent' makes the clients play no sound for the bot while it trains.
bool CBotNpc::setTrainFromText(const std::string &text)
{
	std::string value = NLMISC::trim(text);
	bool silent = false;
	size_t const bar = value.find('|');
	if (bar != std::string::npos)
	{
		silent = (NLMISC::nlstricmp(NLMISC::trim(value.substr(bar + 1)), "silent") == 0);
		if (!silent)
			nlwarning("Bot '%s'%s: unknown training option '%s' (silent)", getAliasFullName().c_str(), getAliasString().c_str(), NLMISC::trim(value.substr(bar + 1)).c_str());
		value = NLMISC::trim(value.substr(0, bar));
	}
	size_t const space = value.find_first_of(" \t");
	std::string const action = NLMISC::toLowerAscii(value.substr(0, space));
	std::string target = (space == std::string::npos) ? std::string() : NLMISC::trim(value.substr(space));
	if (NLMISC::nlstricmp(target, "self") == 0)
		target.clear();

	TTrainAction train = TrainNone;
	if (action == "cast_off")
		train = TrainCastOff;
	else if (action == "cast_heal")
		train = TrainCastHeal;
	else if (action == "craft")
		train = TrainCraft;
	else if (action == "repair")
		train = TrainRepair;
	else if (action == "forage")
		train = TrainForage;
	else if (action == "melee")
		train = TrainMelee;

	if (train == TrainNone)
	{
		nlwarning("Bot '%s'%s: unsupported training action '%s' (cast_off, cast_heal, craft, repair, forage or melee)", getAliasFullName().c_str(), getAliasString().c_str(), action.c_str());
		return false;
	}
	if ((train == TrainCastOff || train == TrainMelee) && target.empty())
	{
		nlwarning("Bot '%s'%s: training action '%s' needs a target bot name", getAliasFullName().c_str(), getAliasString().c_str(), action.c_str());
		return false;
	}
	_SpawnTrain = train;
	_SpawnTrainTarget = target;
	_SpawnTrainSilent = silent;
	return true;
}

void CBotNpc::setTraining(const std::string &action, const std::string &target, const std::string &hand, bool silent)
{
	if (action.empty())
	{
		_SpawnTrain = TrainNone;
		_SpawnTrainTarget.clear();
		_SpawnTrainSilent = false;
	}
	else if (!setTrainFromText(action + " " + target))
		return;
	else
		_SpawnTrainSilent = silent;

	if (!hand.empty())
	{
		_Sheet->setRightItem(NLMISC::nlstricmp(hand, "none") == 0 ? NLMISC::CSheetId::Unknown : NLMISC::CSheetId(hand));
		if (isSpawned() && getSpawn() && !_useVisualProperties)
			sendVPA();
	}

	if (isSpawned() && getSpawn())
	{
		// a bot that no longer trains goes back to its animations (or its posture)
		if (_SpawnTrain == TrainNone)
			getSpawn()->restartAnims();
		else
			getSpawn()->restartTraining();
	}
}

void CBotNpc::setAnimsFromText(const std::string &text)
{
	_SpawnAnims.clear();
	_AnimWaitMin = 6;
	_AnimWaitMax = 15;
	_AnimHoldMin = 5;
	_AnimHoldMax = 10;
	// "eat,rest | wait 20-40 | hold 5-10": the modes, then the optional timing in seconds (wait 1-3600, hold 1-600)
	std::vector<std::string> sections;
	NLMISC::explode(text, std::string("|"), sections, true);
	for (size_t i = 1; i < sections.size(); ++i)
	{
		std::string const section = NLMISC::trim(sections[i]);
		bool const isWait = NLMISC::nlstricmp(section.substr(0, 4), "wait") == 0;
		bool const isHold = NLMISC::nlstricmp(section.substr(0, 4), "hold") == 0;
		uint32 lo = 0, hi = 0;
		std::string const range = NLMISC::trim(section.size() > 4 ? section.substr(4) : std::string());
		size_t const dash = range.find('-');
		bool ok = (isWait || isHold) && NLMISC::fromString(dash == std::string::npos ? range : range.substr(0, dash), lo)
			&& NLMISC::fromString(dash == std::string::npos ? range : range.substr(dash + 1), hi);
		ok = ok && lo >= 1 && lo <= hi && hi <= (isWait ? 3600u : 600u);
		if (!ok)
		{
			nlwarning("Bot '%s'%s: bad animation timing '%s' (wait min-max 1..3600, hold min-max 1..600)", getAliasFullName().c_str(), getAliasString().c_str(), section.c_str());
			continue;
		}
		if (isWait)
		{
			_AnimWaitMin = lo;
			_AnimWaitMax = hi;
		}
		else
		{
			_AnimHoldMin = lo;
			_AnimHoldMax = hi;
		}
	}
	std::string const tail = sections.empty() ? std::string() : sections[0];
	std::vector<std::string> names;
	NLMISC::explode(tail, std::string(","), names, true);
	for (size_t i = 0; i < names.size(); ++i)
	{
		if (NLMISC::trim(names[i]).empty())
			continue;
		MBEHAV::EMode const mode = MBEHAV::stringToMode(NLMISC::toUpperAscii(NLMISC::trim(names[i])));
		if (mode == MBEHAV::EAT || mode == MBEHAV::REST || mode == MBEHAV::ALERT || mode == MBEHAV::HUNGRY || mode == MBEHAV::SIT)
			_SpawnAnims.push_back(mode);
		else
			nlwarning("Bot '%s'%s: unsupported equipment animation '%s' (EAT, REST, ALERT, HUNGRY or SIT)", getAliasFullName().c_str(), getAliasString().c_str(), names[i].c_str());
	}
}

void CBotNpc::equipmentAdd(std::string const& input)
{
	// if string is empty just return without making a fuss
	if (input.empty())
		return;
	
	// split string into keyword and tail
	std::string keyword, tail;
	if (!AI_SHARE::stringToKeywordAndTail(input,keyword,tail))
	{
		nlwarning("Bot '%s'%s: failed to parse equipment text: '%s'",
			getAliasFullName().c_str(),
			getAliasString().c_str(),
			input.c_str());
		return;
	}
	
	// do something depending on keyword
	if (NLMISC::nlstricmp(keyword,"ri")==0)
	{
		if (tail.empty())
		{
			nlwarning("No sheet name supplied for equipment slot 'ri': '%s'%s",getAliasFullName().c_str(),getAliasString().c_str());
			_Sheet->setRightItem(NLMISC::CSheetId::Unknown);
		}
		else if (NLMISC::nlstricmp(tail,"none")==0)
		{
			_Sheet->setRightItem(NLMISC::CSheetId::Unknown);
		}
		else
		{
			_Sheet->setRightItem(NLMISC::CSheetId(tail));
		}
	}
	else if (NLMISC::nlstricmp(keyword,"li")==0)
	{
		if (tail.empty())
        {
            nlwarning("No sheet name supplied for equipment slot 'li': '%s'%s",getAliasFullName().c_str(),getAliasString().c_str());
			_Sheet->setLeftItem(NLMISC::CSheetId::Unknown);
        }
		else if (NLMISC::nlstricmp(tail,"none")==0)
		{
			_Sheet->setLeftItem(NLMISC::CSheetId::Unknown);
		}
        else
        {
			_Sheet->setLeftItem(NLMISC::CSheetId(tail));
		}
 	}
	else if (NLMISC::nlstricmp(keyword,"HAT")==0 || NLMISC::nlstricmp(keyword,"IH")==0)
	{
		_Hat = true;
	}
	else if (
		NLMISC::nlstricmp(keyword,"UPPER" )==0 || NLMISC::nlstricmp(keyword,"CU")==0 ||
		NLMISC::nlstricmp(keyword,"LOWER" )==0 || NLMISC::nlstricmp(keyword,"CL")==0 ||
		NLMISC::nlstricmp(keyword,"HAIR"  )==0 || NLMISC::nlstricmp(keyword,"CH")==0 ||
		NLMISC::nlstricmp(keyword,"CHEAD" )==0 ||
		NLMISC::nlstricmp(keyword,"CARMS" )==0 ||
		NLMISC::nlstricmp(keyword,"CHANDS")==0 ||
		NLMISC::nlstricmp(keyword,"CBODY" )==0 ||
		NLMISC::nlstricmp(keyword,"CLEGS" )==0 ||
		NLMISC::nlstricmp(keyword,"CFEETS")==0
		)
	{
		setColours(input);
	}
	else if(
		NLMISC::nlstricmp(keyword,"VPA")==0 || NLMISC::nlstricmp(keyword,"VPB")==0 ||
		NLMISC::nlstricmp(keyword,"VPC")==0
		)
	{

		setVisualProperties(input);
	}
	else if ( NLMISC::nlstricmp(keyword,"CLIENT_SHEET")==0  )
	{
		// a full sheet name (with its extension) is taken as it is: 'CLIENT_SHEET : 1_0.forage_source' shows the bot as a forage node
		setClientSheet(tail.find('.') == std::string::npos ? tail + ".creature" : tail);
	}	
	else if (NLMISC::nlstricmp(keyword,"loot")==0)
	{
        if (tail.empty())
        {
            nlwarning("No sheet name supplied for loot list entry: '%s'%s",getAliasFullName().c_str(),getAliasString().c_str());
        }
        else
        {
			_LootList.push_back(NLMISC::CSheetId(tail));
        }
 	}
	else if (NLMISC::nlstricmp(keyword,"MODE")==0)
	{
		// the posture of a static bot (SIT, REST: the idle postures the humanoid animation sets have; NORMAL is standing)
		MBEHAV::EMode const mode = MBEHAV::stringToMode(NLMISC::toUpperAscii(tail));
		if (mode == MBEHAV::NORMAL || mode == MBEHAV::SIT || mode == MBEHAV::REST)
			_SpawnMode = mode;
		else
			nlwarning("Bot '%s'%s: unsupported equipment mode '%s' (NORMAL, SIT or REST)", getAliasFullName().c_str(), getAliasString().c_str(), tail.c_str());
	}
	else if (NLMISC::nlstricmp(keyword,"ANIMS")==0)
	{
		// the modes of the bot at random now and then (builder tool): comma separated, the idle animation sets of its creature
		setAnimsFromText(tail);
	}
	else if (NLMISC::nlstricmp(keyword,"TRAIN")==0)
	{
		// a training bot (see updateTraining)
		setTrainFromText(tail);
	}
	else if (NLMISC::nlstricmp(keyword,"FAUNA_BOT_USE_BOTNAME")==0)
	{
		_FaunaBotUseBotName = true;
	}
	else if (NLMISC::nlstricmp(keyword, "USER_MODEL") == 0)
	{
		
		uint32 primAlias = getAlias() >> LigoConfig.getDynamicAliasSize();
		nldebug("Parsing userModelId '%s' with primAlias: '%u'", tail.c_str(), primAlias);
		setPrimAlias(primAlias);
		setUserModelId(tail);
	}
	else if (NLMISC::nlstricmp(keyword, "CUSTOM_LOOT_TABLE") == 0)
	{	
		uint32 primAlias = getAlias() >> LigoConfig.getDynamicAliasSize();
		nldebug("Parsing customLootTableId '%s' with primAlias: '%u'", tail.c_str(), primAlias);
		setPrimAlias(primAlias);
		setCustomLootTableId(tail);
	}
	else
	{
		nlwarning("Bot '%s'%s:failed to parse equipment argument: '%s'",
			getAliasFullName().c_str(),
			getAliasString().c_str(),
			input.c_str());
	}
}

/*
Colors are something like that:
	3D				INTERFACE			MP 
0:	ROUGE			ROUGE				RED 
1:	BEIGE			ORANGE				BEIGE 
2:	VERT CITRON		VERT CITRON			GREEN 
3:	VERT			VERT				TURQUOISE 
4:	BLEU			BLEU				BLUE 
5:	ROUGE dark		ROUGE (normal)		CRIMSON 
6:	BLANC			JAUNE				WHITE 
7:	NOIR			BLEU very dark		BLACK

3D column is (probably) used for equipment
*/
void CBotNpc::setColour(uint8 colour)
{
	_Sheet->setColorHead(colour);
	_Sheet->setColorArms(colour);
	_Sheet->setColorHands(colour);	
	_Sheet->setColorBody(colour);
	_Sheet->setColorLegs(colour);
	_Sheet->setColorFeets(colour);
}

void CBotNpc::setColours(std::string input)
{
	// stuff for manageing colour names
	int const numColours = 8;
	static std::vector <std::string> colourNames[numColours];
	static bool	init = false;
	
	// if string is empty just return without making a fuss
	if (input.empty())
		return;
	
	if (!init)
	{
		// lookup 'ColourNames' in config file (should be a multi-line field)
		NLMISC::CConfigFile::CVar* varPtr = NLNET::IService::getInstance()->ConfigFile.getVarPtr(std::string("ColourNames"));
		if (varPtr!=NULL)
		{
			// for each line in config file var try to add an alternative name for one of the colour slots
			for (uint i=0; i<varPtr->size(); ++i)
			{
				// split line into name and idx (line example: 'red: 5') 
				std::string name, idxStr;
				if (AI_SHARE::stringToKeywordAndTail(varPtr->asString(i),name,idxStr))
				{
					// split succeeded so verify that idxStr contains anumber in range 0..7 and add
					// the name to the list of valid names for the given slot
					uint32 idx;
					NLMISC::fromString(idxStr, idx);
					if (NLMISC::toString(idx)==idxStr && idx<numColours)
						colourNames[idx].push_back(name);
				}
			}
		}
		init = true;
	}

	// split 'input' string into keyword and tail
	std::string keyword, tail;
	if (!AI_SHARE::stringToKeywordAndTail(input,keyword,tail))
	{
		nlwarning("Failed to parse colour text: '%s' for bot: '%s'",input.c_str(),getAliasNode()->fullName().c_str());
		return;
	}

	// do something depending on keyword
	if (NLMISC::nlstricmp(keyword,"UPPER" )==0 || NLMISC::nlstricmp(keyword,"CU")==0 ||
		NLMISC::nlstricmp(keyword,"LOWER" )==0 || NLMISC::nlstricmp(keyword,"CL")==0 ||
		NLMISC::nlstricmp(keyword,"HAIR"  )==0 || NLMISC::nlstricmp(keyword,"CH")==0 ||
		NLMISC::nlstricmp(keyword,"CHEAD" )==0 ||
		NLMISC::nlstricmp(keyword,"CARMS" )==0 ||
		NLMISC::nlstricmp(keyword,"CHANDS")==0 ||
		NLMISC::nlstricmp(keyword,"CBODY" )==0 ||
		NLMISC::nlstricmp(keyword,"CLEGS" )==0 ||
		NLMISC::nlstricmp(keyword,"CFEETS")==0
		)
	{
		std::vector <uint32> results;
		std::string colour;
		while (!tail.empty())
		{
			// extract the next word from the tail
			AI_SHARE::stringToWordAndTail(tail,colour,tail);
			// if the colour string is a number then treat it directly
			uint32 idx;
			NLMISC::fromString(colour, idx);
			if (NLMISC::toString(idx)==colour)
			{
				// we've got a number so make sue it's in valid range and add to results vector
				if (idx<numColours)
					results.push_back(idx);
				else
					nlwarning("Bot '%s'%s: failed to identify colour: '%s' in line: '%s'",
						getAliasFullName().c_str(),
						getAliasString().c_str(),
						colour.c_str(),
						input.c_str());
			}
			else
			{
				// try to find an entry in the colour list that matches the 'colour' string
				bool done=false;
				size_t i;
				for (i=0; i<numColours && !done; ++i)
				{
					for (size_t j=0; j<colourNames[i].size() && !done; ++j)
					{
						if (NLMISC::nlstricmp(colour,colourNames[i][j])==0)
						{
							// found an entry so add to the results vector
							results.push_back((uint32)i);
							done=true;
						}
					}
				}
				
				if (i==numColours)
					nlwarning("Failed to identify colour: '%s' in line: '%s'",colour.c_str(),input.c_str());
			}
		}
		
		// assuming that we found more than	0 results pick one at random
		if (results.empty())
		{
			nlwarning("Bot '%s'%s: failed to identify any valid input in line: '%s'",
				getAliasFullName().c_str(),
				getAliasString().c_str(),
				input.c_str());
			return;
		}
		NLMISC::CRandom generator;
 		sint32 seed = getAlias();
 		uint8* p = (uint8*)&seed;
 		p[1] ^= p[0];
 		p[2] ^= p[0];
 		p[3] ^= p[0];
		if ( NLMISC::nlstricmp(keyword,"UPPER")==0 || NLMISC::nlstricmp(keyword,"CU")==0 )
		{
			// upper body colour
 			generator.srand(seed+975*0x10000);
			uint8 val = (uint8)results[generator.rand((uint16)results.size()-1)];
			_Sheet->setColorArms(val);
			_Sheet->setColorHands(val);
			_Sheet->setColorBody(val);
		}
		else if ( NLMISC::nlstricmp(keyword,"LOWER")==0 || NLMISC::nlstricmp(keyword,"CL")==0 )
		{
			// lower body colour
 			generator.srand(seed+977*0x10000);
			uint8 val = (uint8)results[generator.rand((uint16)results.size()-1)];
			_Sheet->setColorLegs(val);
			_Sheet->setColorFeets(val);
		}
		else if ( NLMISC::nlstricmp(keyword,"HAIR")==0 || NLMISC::nlstricmp(keyword,"CH")==0 )
		{
			// hair colour, mapped to head
 			generator.srand(seed+976*0x10000);
			uint8 val = (uint8)results[generator.rand((uint16)results.size()-1)];
			_Sheet->setColorHead(val);
		}
		else if ( NLMISC::nlstricmp(keyword,"CHEAD")==0)
		{
			// head color
 			generator.srand(seed+979*0x10000);
			uint8 val = (uint8)results[generator.rand((uint16)results.size()-1)];
			_Sheet->setColorHead(val);
		}
		else if ( NLMISC::nlstricmp(keyword,"CARMS")==0)
		{
			// arms color
 			generator.srand(seed+981*0x10000);
			uint8 val = (uint8)results[generator.rand((uint16)results.size()-1)];
			_Sheet->setColorArms(val);
		}
		else if ( NLMISC::nlstricmp(keyword,"CHANDS")==0)
		{
			// arms color
 			generator.srand(seed+983*0x10000);
			uint8 val = (uint8)results[generator.rand((uint16)results.size()-1)];
			_Sheet->setColorHands(val);
		}
		else if ( NLMISC::nlstricmp(keyword,"CBODY")==0)
		{
			// arms color
 			generator.srand(seed+985*0x10000);
			uint8 val = (uint8)results[generator.rand((uint16)results.size()-1)];
			_Sheet->setColorBody(val);
		}
		else if ( NLMISC::nlstricmp(keyword,"CLEGS")==0)
		{
			// arms color
 			generator.srand(seed+987*0x10000);
			uint8 val = (uint8)results[generator.rand((uint16)results.size()-1)];
			_Sheet->setColorLegs(val);
		}
		else if ( NLMISC::nlstricmp(keyword,"CFEETS")==0)
		{
			// arms color
 			generator.srand(seed+989*0x10000);
			uint8 val = (uint8)results[generator.rand((uint16)results.size()-1)];
			_Sheet->setColorFeets(val);
		}
	}
	else
	{
		nlwarning("Bot '%s'%s: failed to parse colours argument: '%s'",
			getAliasFullName().c_str(),
			getAliasString().c_str(),
			input.c_str());
	}
}



void CBotNpc::setVisualProperties(std::string input)	// AJM
{
	// set the VisualPropertyA, VisualPropertyB, VisualPropertyC bitfield values
	//	using a hexadecimal entry format

	// if string is empty just return without making a fuss
	if(input.empty())
		return;

	// split 'input' string into keyword and tail
	std::string keyword, tail;
	if(!AI_SHARE::stringToKeywordAndTail(input,keyword,tail))
	{
		nlwarning("Failed to parse visual property text: '%s' for bot: '%s'",input.c_str(),getAliasNode()->fullName().c_str());
		return;
	}

	// load val from tail
	// accept 64bit hex value
	uint64 val;
	sscanf( tail.c_str(), "%" NL_I64 "x", &val );

	// can't set into mirror row until bot is spawned, so save away
	if( NLMISC::nlstricmp( keyword,"VPA")==0 )	// VisualPropertyA
	{
		_VisualPropertyA = val;
		_useVisualProperties = true;
	}
	else if( NLMISC::nlstricmp( keyword,"VPB")==0 )	// VisualPropertyB
	{
		_VisualPropertyB = val;
		_useVisualProperties = true;
	}
	else if( NLMISC::nlstricmp( keyword,"VPC")==0 )	// VisualPropertyC
	{
		_VisualPropertyC = val;
		_useVisualProperties = true;
	}

	else
	{
		nlwarning("Bot '%s'%s: failed to parse visual property argument: '%s'",
			getAliasFullName().c_str(),
			getAliasString().c_str(),
			input.c_str());
	}
}

void CBotNpc::setStartPos(double x, double y, float theta, AITYPES::TVerticalPos verticalPos)
{
	_StartPos = CAIPos(x, y, 0, theta);
	_VerticalPos = verticalPos;
	m_HasStartHeight = false;
}

void CBotNpc::moveStartPos(double x, double y, float theta)
{
	const bool wasSpawned = isSpawned();
	setStartPos(x, y, theta, _VerticalPos);
	if (!wasSpawned)
		return;
	despawnBot();
	reSpawn();
}

void CBotNpc::setStartHeight(sint32 height)
{
	m_HasStartHeight = true;
	m_StartHeight = height;
	m_StartHeightReported = false;
}

RYAI_MAP_CRUNCH::CWorldPosition CBotNpc::getStartWorldPos() const
{
	RYAI_MAP_CRUNCH::CWorldPosition pos;
	if (m_HasStartHeight)
		CWorldContainer::getWorldMap().setWorldPositionNearestHeight(m_StartHeight, 0.0, _VerticalPos, pos, _StartPos);
	return pos;
}

void CBotNpc::init()
{
	m_HasStartHeight = false;
	m_StartHeight = 0;
	m_StartHeightReported = false;
	_ChatProfile = NULL;
	_MaxHitRangeForPC = -1.0f;
//	_MissionIconFlags.IsMissionStepIconDisplayable = true;
//	_MissionIconFlags.IsMissionGiverIconDisplayable = true;
	
	equipmentInit();
}

CSpawnBotNpc* CBotNpc::getSpawn()
{
	return static_cast<CSpawnBotNpc*>(getSpawnObj());
}

CSpawnBotNpc const* CBotNpc::getSpawn() const
{
	return static_cast<CSpawnBotNpc const*>(getSpawnObj());
}

void CBotNpc::getSpawnPos(CAIVector& triedPos, RYAI_MAP_CRUNCH::CWorldPosition& pos, RYAI_MAP_CRUNCH::CWorldMap const& worldMap, CAngle& spawnTheta)
{
	if (_StartPos.isNull())
		calcSpawnPos(worldMap);
	
	if ((isStuck() || IsRingShard) && m_HasStartHeight)
	{
		bool atHeight;
		if (worldMap.setWorldPositionNearestHeight(m_StartHeight, 0.0, _VerticalPos, pos, _StartPos, NULL, &atHeight) && !atHeight && !m_StartHeightReported)
		{
			m_StartHeightReported = true;
			nlwarning("CBotNpc: '%s' at %s has a height of %.1f m that no layer there is near, it stands on the layer of its vertical pos",
			    getAliasFullName().c_str(), _StartPos.toString().c_str(), m_StartHeight / 1000.0);
		}
	}
	else if (isStuck() || IsRingShard)
		worldMap.setWorldPosition(_VerticalPos, pos, _StartPos);
	else if (m_HasStartHeight)
		CWorldContainer::calcNearestWPosAtHeight(m_StartHeight, 0.0, _VerticalPos, worldMap, pos, _StartPos, 10, 200, CWorldContainer::CPosValidatorDefault());
	else
		CWorldContainer::calcNearestWPosFromPosAnRadius(_VerticalPos, worldMap, pos, _StartPos, 10, 200, CWorldContainer::CPosValidatorDefault());
	
#ifdef NL_DEBUG
	if (!pos.isValid() && !isStuck())
	{
		nlwarning("Npc Spawn Pos Error %s", pos.toString().c_str());
	}
#endif
	
	spawnTheta = _StartPos.theta();
	triedPos = _StartPos;
}

CSpawnBot* CBotNpc::getSpawnBot(TDataSetRow const& row, NLMISC::CEntityId const& id, float radius)
{
	return new CSpawnBotNpc(row, *this, id, radius, getSheet()->Level(), getGroup().getAStarFlag());
}

void CBotNpc::newChat()
{
	_ChatProfile = new CNpcChatProfileImp();
}

CAIS::CCounter& CBotNpc::getSpawnCounter()
{
	return CAIS::instance()._NpcBotCounter;
}

void CBotNpc::setSheet(AISHEETS::ICreatureCPtr const& sheet)
{
	_Sheet->setSheet(sheet);
	sheetChanged();
}

// :KLUDGE: This method is very tricky. It's a copy'n'paste of the method in CBot (BAD!) with more content
// :TODO: Clean that mess
void CBotNpc::sheetChanged()
{
	if (getSpawnObj())
	{
		// Get bot state
		RYAI_MAP_CRUNCH::CWorldPosition botWPos = getSpawnObj()->wpos();
		CAngle spawnTheta = getSpawnObj()->theta();
		float botMeterSize = getSheet()->Scale()*getSheet()->Radius();
		// :TODO: Save profile info
		
		// If stuck bot position may be outside collision and must be recomputed
		if (isStuck() || IsRingShard)
			getSpawnPos(lastTriedPos, botWPos, CWorldContainer::getWorldMap(), spawnTheta);
		
		// Delete old bot
		CMirrors::removeEntity(getSpawnObj()->getEntityId());
		releaseSpawnObj();
		notifyBotDespawn();
		
		// Finalize spawn object creation
		if (!finalizeSpawn(botWPos, spawnTheta, botMeterSize))
			return;
		
		// :KLUDGE: Both finalizeSpawn and finalizeSpawnNpc are called,
		// sheetChanged has a strange herited meaning and may confuse future
		// coders
		// :TODO: Clean that mess and find a more elegant C++ solution to the
		// problem
		finalizeSpawnNpc();
	}
}

//////////////////////////////////////////////////////////////////////////////
// Commmands                                                                //
//////////////////////////////////////////////////////////////////////////////

// Control over verbose nature of logging
NLMISC_COMMAND(verboseNPCBotProfiles, "Turn on or off or check the state of verbose bot profile change logging","")
{
	if (args.size()>1)
		return false;
	
	if (args.size()==1)
		NLMISC::fromString(args[0], VerboseLog);
	
	nlinfo("VerboseLogging is %s",VerboseLog?"ON":"OFF");
	return	true;
}
// virtual function so do not need to be inlined
bool CBotNpc::getFaunaBotUseBotName() const
{ 
	return _FaunaBotUseBotName; 
}

