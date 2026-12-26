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
#include "ai_profile_pet.h"

#include "ai_bot_pet.h"			// for CSpawnBotPet
#include "ai_grp_pet.h"			// for CSpawnGroupPet
#include "server_share/animal_hunger.h"	// for CSpeedLimit

using namespace NLMISC;
using namespace NLNET;
using namespace RYAI_MAP_CRUNCH;
using namespace	AITYPES;

extern NLMISC::CVariable<float> CompanionRestFollowMeters;
extern NLMISC::CVariable<float> CompanionIdleLieSeconds;

/****************************************************************************/
/* Local classes                                                            */
/****************************************************************************/

//////////////////////////////////////////////////////////////////////////////
// CTopoPosValidator                                                        //
//////////////////////////////////////////////////////////////////////////////

class CTopoPosValidator
: public CWorldContainer::CPosValidator
{
public:
	CTopoPosValidator(CWorldPosition const& startPos, TAStarFlag denyFlags);
	bool check(CWorldPosition const& wpos) const NL_OVERRIDE;
	
private:
	CWorldPosition _StartPos;
	TAStarFlag     _DenyFlags;
};

/****************************************************************************/
/* Methods definitions                                                      */
/****************************************************************************/

//////////////////////////////////////////////////////////////////////////////
// CAIPetProfileStand                                                       //
//////////////////////////////////////////////////////////////////////////////

CAIPetProfileStand::CAIPetProfileStand(CSpawnBotPet* bot)
: CAIBaseProfile()
, _Bot(bot)
{
#ifndef NL_DEBUG
	nlassert(bot);
#endif
}

//////////////////////////////////////////////////////////////////////////////
// CAIPetProfileFollowPlayer                                                //
//////////////////////////////////////////////////////////////////////////////

CAIPetProfileFollowPlayer::CAIPetProfileFollowPlayer(CSpawnBotPet* bot, TDataSetRow const& playerRow)
: CAIBaseProfile()
, _Bot(bot)
, _PlayerRow(playerRow)
, _HasLastOwnerPos(false)
, _OwnerSpeed(0.f)
, _IdleLying(false)
, _HasIdleBase(false)
, _IdleOwnerBehaviour(0)
, _IdlePetBehaviour(0)
, _IdleTicks(0)
{
}

void CAIPetProfileFollowPlayer::endProfile()
{
	// Classic+: leaving the follow profile leaves the companion standing
	stopIdleLie();
}

void CAIPetProfileFollowPlayer::stopIdleLie()
{
	if (_IdleLying)
	{
		_IdleLying = false;
		_Bot->setRestMode(false);
	}
	_HasIdleBase = false;
	_IdleTicks = 0;
}

// Classic+: while its owner stands idle (not moving, mode NORMAL or SIT, no new behaviour: cast, harvest, craft, attack...) for
// CompanionIdleLieSeconds, the companion lies down in the REST pose where it is. Any move or action of the owner, a change of
// the companion's own behaviour (heal/care effects) or a destination farther than 6 m makes it get up at once.
bool CAIPetProfileFollowPlayer::updateIdleLie(uint ticksSinceLastUpdate)
{
	if (_Bot->isMounted() || !TheDataset.isAccessible(_Bot->dataSetRow()))
	{
		stopIdleLie();
		return false;
	}
	CAIEntityPhysical const* const owner = CAIS::instance().getEntityPhysical(_PlayerRow);
	if (!owner || !TheDataset.isAccessible(_PlayerRow))
	{
		stopIdleLie();
		return false;
	}

	CAIVector const ownerPos = owner->wpos().toAIVector();
	CMirrorPropValueRO<MBEHAV::CBehaviour> ownerBehaviour(TheDataset, _PlayerRow, DSPropertyBEHAVIOUR);
	CMirrorPropValueRO<MBEHAV::CBehaviour> petBehaviour(TheDataset, _Bot->dataSetRow(), DSPropertyBEHAVIOUR);
	const uint64 ownerBh = (uint64)ownerBehaviour();
	const uint64 petBh = (uint64)petBehaviour();
	const MBEHAV::EMode ownerMode = owner->getMode();

	// the baselines are taken at the first update and again at every sign of activity
	bool active = !_HasIdleBase
		|| (ownerMode != MBEHAV::NORMAL && ownerMode != MBEHAV::SIT)
		|| ownerBh != _IdleOwnerBehaviour
		|| petBh != _IdlePetBehaviour
		|| (ownerPos - _IdleOwnerPos).norm() > 0.3;
	// the companion has to follow its owner
	if (!active && (_Bot->spawnGrp().getPathCont().getDestination() - _Bot->wpos().toAIVector()).quickNorm() > 6.f)
		active = true;
	if (active)
	{
		stopIdleLie();
		_HasIdleBase = true;
		_IdleOwnerPos = ownerPos;
		_IdleOwnerBehaviour = ownerBh;
		_IdlePetBehaviour = petBh;
		return false;
	}

	_IdleTicks += ticksSinceLastUpdate;
	if (_IdleTicks >= (uint32)(std::max(0.f, CompanionIdleLieSeconds.get()) * 10.f))
	{
		_IdleLying = true;
		_Bot->setRestMode(true); // asserted again at each update, in case something changed the mode
		// lying down must not count as an action of the companion
		_IdlePetBehaviour = (uint64)CMirrorPropValueRO<MBEHAV::CBehaviour>(TheDataset, _Bot->dataSetRow(), DSPropertyBEHAVIOUR)();
		return true;
	}
	return false;
}

void CAIPetProfileFollowPlayer::updateProfile(uint ticksSinceLastUpdate)
{
	// Classic+: a companion with no energy left rests
	if (_Bot->isResting() && _Bot->isCompanion())
	{
		_Bot->setAIProfile(new CAIPetProfileRest(_Bot, _PlayerRow));
		return;
	}
	// Classic+: a companion lies down while its owner is idle
	if (_Bot->isCompanion())
	{
		if (updateIdleLie(ticksSinceLastUpdate))
			return;
	}
	follow(ticksSinceLastUpdate);
}

void CAIPetProfileFollowPlayer::follow(uint ticksSinceLastUpdate)
{
	H_AUTO(PetFollowPlayer);
	
	// Is the pet stucked by something?
	if (!_Bot->canMove())
		return;
	
	// Need to wait for a correct position before moving?
	CAIVector const& dest = _Bot->spawnGrp().getPathCont().getDestination();
	if (dest.x()==0 || dest.y()==0)
		return;
	
	// Classic+: a companion (the only invulnerable pet) keeps pace with its owner, who is faster than the companion's own
	// run speed with a speed boost or on a mount. The owner's speed is measured from its moves, so whatever makes it
	// faster counts; it decays slowly when the owner stops, and a jump of more than 30 m/s (a teleport) is not a move.
	const bool companion = _Bot->isCompanion();
	if (companion && ticksSinceLastUpdate > 0)
	{
		CAIEntityPhysical const* const owner = CAIS::instance().getEntityPhysical(_PlayerRow);
		if (owner)
		{
			CAIVector const ownerPos = owner->wpos().toAIVector();
			if (_HasLastOwnerPos)
			{
				float const moved = (float)(ownerPos - _LastOwnerPos).norm() / (float)ticksSinceLastUpdate;
				if (moved < 3.f)
					_OwnerSpeed = std::max(moved, _OwnerSpeed * 0.8f);
			}
			_LastOwnerPos = ownerPos;
			_HasLastOwnerPos = true;
		}
		else
			_HasLastOwnerPos = false;
	}

	CPathCont& pathCont = _Bot->spawnGrp().getPathCont();
	float const distToDest = (float)(pathCont.getDestination()-_Bot->wpos().toAIVector()).quickNorm();
	if (distToDest>6.f) // follow only if > 6 meters.
	{
		// Handle the hunger of the animal
		CSpeedLimit speedLimit( TheDataset, _Bot->dataSetRow() );
		float speedToUse = speedLimit.getSpeedLimit( _Bot->walkSpeed(), _Bot->runSpeed() );
		// the companion: at least its owner's pace, a bit more to close a gap (20% over 12 m), never over 30 m/s
		if (companion)
			speedToUse = std::max(speedToUse, std::min(_OwnerSpeed * (distToDest > 12.f ? 1.2f : 1.05f), 3.f));

		// Move
		float const dist = speedToUse * ticksSinceLastUpdate;
		CFollowPath::TFollowStatus const status = CFollowPath::getInstance()->followPath(
			_Bot,
			_Bot->pathPos(),
			pathCont,
			dist,
			0,
			.5f);
		if (status==CFollowPath::FOLLOW_NO_PATH)
		{
			nlwarning("problem with pet following behavior and ground properties like (Water, Nogo)");
		}
	}
}

//////////////////////////////////////////////////////////////////////////////
// CAIPetProfileRest                                                        //
//////////////////////////////////////////////////////////////////////////////

CAIPetProfileRest::CAIPetProfileRest(CSpawnBotPet* bot, TDataSetRow const& playerRow)
: CAIBaseProfile()
, _Bot(bot)
, _PlayerRow(playerRow)
, _Follow(bot, playerRow)
, _Lying(true) // it lies down where it stands
{
#ifndef NL_DEBUG
	nlassert(bot);
#endif
}

void CAIPetProfileRest::endProfile()
{
	_Bot->setRestMode(false);
}

void CAIPetProfileRest::updateProfile(uint ticksSinceLastUpdate)
{
	H_AUTO(PetRestProfile);
	
	// the rest is over (the EGS says so, see CPetRestMsgImp; this is only a safety)
	if (!_Bot->isResting())
	{
		_Bot->setAIProfile(new CAIPetProfileFollowPlayer(_Bot, _PlayerRow));
		return;
	}
	
	CAIEntityPhysical const* const owner = CAIS::instance().getEntityPhysical(_PlayerRow);
	
	if (_Lying)
	{
		// it lies there while the owner is near (the mode is set again if something changed it). A rest the owner ordered goes on
		// whatever the distance: the EGS ends it (it ends it when the owner is too far)
		if (!owner || _Bot->isRestCommanded() || (owner->wpos().toAIVector() - _Bot->wpos().toAIVector()).quickNorm() <= std::max(1.f, CompanionRestFollowMeters.get()))
		{
			_Bot->setRestMode(true);
			return;
		}
		// the owner went away: it gets up and follows
		_Lying = false;
		_Bot->setRestMode(false);
	}
	
	// it follows its owner until it stops near it (the follow profile moves while the destination is farther than 6 m), then it lies down again
	// (the group destination is only updated when the owner moves 4 m: it is aimed at the owner itself here, and the pet lies down
	// when it is within 6 m of its owner, not of a point the owner left)
	if (owner && owner->wpos().isValid())
	{
		CPathCont& pathCont = _Bot->spawnGrp().getPathCont();
		if ((pathCont.getDestination() - owner->wpos().toAIVector()).quickNorm() > 1.f)
			pathCont.setDestination(owner->wpos());
	}
	CAIVector const& dest = _Bot->spawnGrp().getPathCont().getDestination();
	const bool waitingForOwner = (dest.x()==0 || dest.y()==0);
	const float ownerDist = owner ? (float)(owner->wpos().toAIVector() - _Bot->wpos().toAIVector()).quickNorm() : 0.f;
	if (waitingForOwner || ownerDist <= 6.f)
	{
		_Lying = true;
		_Bot->setRestMode(true);
		return;
	}
	_Follow.follow(ticksSinceLastUpdate);
}

//////////////////////////////////////////////////////////////////////////////
// CAIPetProfileGotoPoint                                                   //
//////////////////////////////////////////////////////////////////////////////

CAIPetProfileGotoPoint::CAIPetProfileGotoPoint(CSpawnBotPet* bot, CAIPos const& position, TAStarFlag denyFlags, bool despawn, TDataSetRow const& followOwnerRow)
: CAIBaseProfile()
, _Bot(bot)
, _Pos(position)
, _Despawn(despawn)
, _FollowOwnerRow(followOwnerRow)
, _StillTicks(0)
, _Valid(false)
, _PathCont(denyFlags)
{
#ifndef NL_DEBUG
	nlassert(bot);
#endif
	CTopoPosValidator const posValidator(bot->wpos(), denyFlags);
	
	CWorldPosition gotoPos;
	if (!CWorldContainer::calcNearestWPosFromPosAnRadius(vp_auto, gotoPos, _Pos, 16, 300, posValidator))
	{
#ifdef NL_DEBUG
		nldebug("position problem CAIPetProfileGotoPoint");
#endif
		return;
	}
	_Pos.setXY(gotoPos.toAIVector());
	// to the place found, on its layer (the height of a stable's exit is its primitive's, which has none)
	_PathCont.setDestinationKeepingLayer(vp_auto, gotoPos);
	_GotoWPos = gotoPos;
	_Valid = true;
}

void CAIPetProfileGotoPoint::setGotoPos(CWorldPosition const& wpos)
{
	_Pos.setXY(wpos.toAIVector());
	_GotoWPos = wpos;
	_PathCont.setDestinationKeepingLayer(vp_auto, wpos);
	_Valid = true;
}

void CAIPetProfileGotoPoint::updateProfile(uint ticksSinceLastUpdate)
{
	H_AUTO(PetGotoPoint);
	if (!_Bot->canMove())
		return;
	
	CAIVector botPos = _Bot->wpos().toAIVector();
	float speed = _Bot->runSpeed();
	
	// Classic+: behind a leader (the Kami that walks a mount to an altar): it keeps 3 m behind, at the pace of the leader once
	// near it; when the leader is gone, it goes to its own point
	if (!_LeaderRow.isNull())
	{
		CAIEntityPhysical* const leader = CAIS::instance().getEntityPhysical(_LeaderRow);
		if (leader == NULL || !leader->isAlive())
		{
			_LeaderRow = TDataSetRow();
			_PathCont.setDestinationKeepingLayer(vp_auto, _GotoWPos);
		}
		else
		{
			_StillTicks = 0;
			const float toLeader = (leader->wpos().toAIVector() - botPos).quickNorm();
			if (toLeader <= 3.f)
				return;
			if (toLeader <= 6.f && leader->runSpeed() < speed)
				speed = leader->runSpeed();
			_PathCont.setDestination(leader->wpos());
			CFollowPath::TFollowStatus const status = CFollowPath::getInstance()->followPath(_Bot, _Bot->pathPos(), _PathCont,
				speed * ticksSinceLastUpdate, 0.f, .5f);
			if (status == CFollowPath::FOLLOW_NO_PATH)
			{
				// no way to the leader: it goes to its own point
				_LeaderRow = TDataSetRow();
				_PathCont.setDestinationKeepingLayer(vp_auto, _GotoWPos);
			}
			return;
		}
	}
	float dist = speed * ticksSinceLastUpdate;
	
	// Classic+: a pet sent to a point walks right up to it (a companion to the forage source it cares for, or to a
	// corpse it loots); it used to stop 3 m short
	bool arrived = (_PathCont.getDestination()-botPos).quickNorm()<=0.75f;
	if (!arrived)
	{
		CFollowPath::TFollowStatus const status = CFollowPath::getInstance()->followPath(
			_Bot,
			_Bot->pathPos(),
			_PathCont,
			dist,
			0.f,
			.5f);
		if (status==CFollowPath::FOLLOW_NO_PATH)
		{
			nlwarning("PetGotoPoint problem with destination properties (Water, Nogo)");
		}
		if (status==CFollowPath::FOLLOW_ARRIVED)
			arrived = true;
	}
	botPos -= _Bot->wpos().toAIVector();
	
	// Classic+: it stops when it is there. Not moving for one update is no arrival: the path may still be computing (it
	// used to stand after its first step, then walk a step each time the order came again). Stuck for 3 s, it stands.
	if (!arrived && botPos.quickNorm()<(dist*0.1))
		_StillTicks += ticksSinceLastUpdate;
	else if (!arrived)
		_StillTicks = 0;
	if (arrived || _StillTicks >= 30)
	{
		if (_Despawn)
		{
			_Bot->getPersistent().setDespawn();
			return;
		}
		if (!_FollowOwnerRow.isNull())
		{
			// the follow destination of the group is only updated when the owner moves 4 m: aim it at the owner now, so the pet
			// walks back even if its owner stood still (it was left near the fight spot)
			CAIEntityPhysical* const owner = CAIS::instance().getEntityPhysical(_FollowOwnerRow);
			if (owner)
				_Bot->spawnGrp().getPathCont().setDestination(owner->wpos());
			_Bot->setAIProfile(new CAIPetProfileFollowPlayer(_Bot, _FollowOwnerRow));
			return;
		}
		_Bot->setAIProfile(new CAIPetProfileStand(_Bot));
		return;
	}
}

TProfiles CAIPetProfileGotoPoint::getAIProfileType() const
{
	if (_Despawn)
		return PET_GOTO_AND_DESPAWN;
	else
		return PET_GOTO;
}

//////////////////////////////////////////////////////////////////////////////
// CAIPetProfileGuard                                                       //
//////////////////////////////////////////////////////////////////////////////

CAIPetProfileGuard::CAIPetProfileGuard(CSpawnBotPet* bot, TDataSetRow const& ownerRow, CAIEntityPhysical* target, float maxChaseMeters, bool sentry, CAIVector const& post)
: CBotProfileFight(bot, target)
, _OwnerRow(ownerRow)
, _MaxChaseMeters(maxChaseMeters)
, _Sentry(sentry)
, _Post(post)
{
}

bool CAIPetProfileGuard::fights(TDataSetRow const& target) const
{
	return _Ennemy != NULL && _Ennemy->dataSetRow() == target;
}

void CAIPetProfileGuard::noMoreTarget()
{
	CSpawnBotPet* const pet = static_cast<CSpawnBotPet*>(_Bot.ptr());
	// (the fight is ended and the target forgotten by the end of this profile)
	pet->setAIProfile(new CAIPetProfileFollowPlayer(pet, _OwnerRow));
}

void CAIPetProfileGuard::updateProfile(uint ticksSinceLastUpdate)
{
	H_AUTO(PetGuardProfile);
	
	// the end of the fight: the owner is gone, the target is gone or dead or too far from the owner. Classic+: a dead owner does not
	// end it (the companion fights on until its target or itself falls; the respawn of the owner dismisses it, see the EGS)
	CAIEntityPhysical const* const owner = CAIS::instance().getEntityPhysical(_OwnerRow);
	CAIEntityPhysical const* const target = _Ennemy;
	if (	owner==NULL
		||	target==NULL
		||	!target->isAlive()
		||	(CAIVector(target->aipos())-(_Sentry ? _Post : CAIVector(owner->aipos()))).quickNorm()>_MaxChaseMeters)
	{
		noMoreTarget();
		return;
	}
	
	CBotProfileFight::updateProfile(ticksSinceLastUpdate);
}

//////////////////////////////////////////////////////////////////////////////
// CAIPetProfileSentry                                                      //
//////////////////////////////////////////////////////////////////////////////

CAIPetProfileSentry::CAIPetProfileSentry(CSpawnBotPet* bot, TDataSetRow const& ownerRow, CAIVector const& post)
: CAIBaseProfile()
, _Bot(bot)
, _OwnerRow(ownerRow)
, _PathCont(bot->getAStarFlag())
, _Post(post)
, _Arrived(false)
, _Valid(false)
{
#ifndef NL_DEBUG
	nlassert(bot);
#endif
	CTopoPosValidator const posValidator(bot->wpos(), bot->getAStarFlag());
	CWorldPosition postPos;
	if (!CWorldContainer::calcNearestWPosFromPosAnRadius(vp_auto, postPos, _Post, 16, 300, posValidator))
		return;
	// (the post is not moved: the pet holds the spot where its owner stood, or the nearest one it can reach)
	_PathCont.setDestinationKeepingLayer(vp_auto, postPos);
	_Valid = true;
}

void CAIPetProfileSentry::updateProfile(uint ticksSinceLastUpdate)
{
	H_AUTO(PetSentry);
	if (!_Bot->canMove())
		return;
	
	// the owner is gone: the pet follows (what is left of it)
	if (!CAIS::instance().getEntityPhysical(_OwnerRow))
	{
		_Bot->setAIProfile(new CAIPetProfileFollowPlayer(_Bot, _OwnerRow));
		return;
	}
	
	// at the post it stands; pushed more than 2 m away, it walks back
	const float dist = (float)(_PathCont.getDestination() - _Bot->wpos().toAIVector()).quickNorm();
	if (dist <= 0.75f || (_Arrived && dist <= 2.f))
	{
		_Arrived = true;
		return;
	}
	_Arrived = false;
	CFollowPath::TFollowStatus const status = CFollowPath::getInstance()->followPath(
		_Bot,
		_Bot->pathPos(),
		_PathCont,
		_Bot->runSpeed() * ticksSinceLastUpdate,
		0.f,
		.5f);
	if (status == CFollowPath::FOLLOW_ARRIVED)
		_Arrived = true;
}

//////////////////////////////////////////////////////////////////////////////
// CTopoPosValidator                                                        //
//////////////////////////////////////////////////////////////////////////////

CTopoPosValidator::CTopoPosValidator(CWorldPosition const& startPos, TAStarFlag denyFlags)
: _StartPos(startPos)
, _DenyFlags(denyFlags)
{
}

bool CTopoPosValidator::check(CWorldPosition const& wpos) const
{
	CCompatibleResult res;
	areCompatiblesWithoutStartRestriction(_StartPos, wpos, _DenyFlags, res, true);
	return res.isValid();
}
