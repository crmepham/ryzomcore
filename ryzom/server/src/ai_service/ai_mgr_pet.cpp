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
#include "ai_mgr_pet.h"
#include "time_interface.h"
#include "ai_grp_pet.h"
#include "ai_player.h"
#include "ai_mgr_npc.h"
#include "ai_bot_npc.h"
#include "server_share/animal_hunger.h"
#include "ai_profile_pet.h"

using namespace NLMISC;
using namespace NLNET;
using namespace RYAI_MAP_CRUNCH;
using namespace	AITYPES;

/****************************************************************************/
/* Methods definitions                                                      */
/****************************************************************************/

//////////////////////////////////////////////////////////////////////////////
// CEscortPosValidator                                                      //
//////////////////////////////////////////////////////////////////////////////

/// Classic+: a place a pet can walk to the start place from (a mount that comes to a teleporter altar spawns on such ground)
class CEscortPosValidator
: public CWorldContainer::CPosValidator
{
public:
	CEscortPosValidator(CWorldPosition const& startPos, TAStarFlag denyFlags)
	: _StartPos(startPos)
	, _DenyFlags(denyFlags)
	{
	}
	
	bool check(CWorldPosition const& wpos) const NL_OVERRIDE
	{
		CCompatibleResult res;
		areCompatiblesWithoutStartRestriction(_StartPos, wpos, _DenyFlags, res, true);
		return res.isValid();
	}
	
private:
	CWorldPosition _StartPos;
	TAStarFlag     _DenyFlags;
};

// Classic+: the length in metres of the walk from one place to another, from centre to centre of the topologies of the A* path
// (their centres are not in the coordinates of the AI positions: only the steps between them count), negative when there is no way
static double walkLength(CWorldPosition const& from, CWorldPosition const& to, TAStarFlag denyFlags)
{
	std::vector<CTopology::TTopologyRef> path;
	if (!CWorldContainer::getWorldMap().findAStarPath(from, to, path, denyFlags))
		return -1.0;
	double length = 0.0;
	for (size_t i = 1; i < path.size(); ++i)
	{
		NLMISC::CVector const& a = path[i - 1].getCstTopologyNode().Position;
		NLMISC::CVector const& b = path[i].getCstTopologyNode().Position;
		length += sqrt((double)(b.x - a.x) * (b.x - a.x) + (double)(b.y - a.y) * (b.y - a.y));
	}
	return length;
}

//////////////////////////////////////////////////////////////////////////////
// CMgrPet                                                                  //
//////////////////////////////////////////////////////////////////////////////

void CMgrPet::serviceEvent(CServiceEvent const& info)
{
	if (info.getServiceName()=="EGS" && info.getEventType()==CServiceEvent::SERVICE_DOWN)
	{
		despawnMgr(); //	despawn all groups.
		groups().setChildSize(0); //	remove all groups.
		_EntityIdToIndex.clear();
	}
}

void CMgrPet::update()
{
	// call the update methods for all of the groups in the manager
	uint32 const timeOffset = CTimeInterface::gameCycle();
	
	FOREACH(it, CCont<CGroup>, groups())
	{
		CGrpPet* const grpPet = NLMISC::safe_cast<CGrpPet*>(*it);
		
		if (grpPet->isSpawned() && ((grpPet->getChildIndex()+timeOffset)&3)==1)
			grpPet->getSpawnObj()->update();
		
		if (grpPet->bots().isEmpty())
			grpPet->getPetManager().removePetGroup(grpPet->getPetOwner());
	}
}

void CMgrPet::createPetGroup(CEntityId const& petOwnerId)
{
	nlassert(_EntityIdToIndex.find(petOwnerId)==_EntityIdToIndex.end());
	
	CSmartPtr<CGrpPet> const petGroup = new CGrpPet(this, petOwnerId);
	groups().addChild(petGroup);
	_EntityIdToIndex.insert(std::make_pair(petOwnerId,petGroup->getChildIndex()));
}

CGrpPet* CMgrPet::getPetGroup(CEntityId const& petOwnerId)
{
	CGrpPet* grp = NULL;
	TEntityIdMapUint32::iterator const it = _EntityIdToIndex.find(petOwnerId);
	
	if (it!=_EntityIdToIndex.end())
	{		
		grp = NLMISC::type_cast<CGrpPet*>(groups()[it->second]);
		if (!grp)
			_EntityIdToIndex.erase(it);
	}
	return grp;
}

void CMgrPet::removePetGroup(NLMISC::CEntityId const& petOwnerId)
{
	TEntityIdMapUint32::iterator const it = _EntityIdToIndex.find(petOwnerId);
	if (it==_EntityIdToIndex.end())
		return;
	
	groups().removeChildByIndex(it->second);
	_EntityIdToIndex.erase(it);
}

//////////////////////////////////////////////////////////////////////////////
// CBotPet                                                                  //
//////////////////////////////////////////////////////////////////////////////

void CBotPet::changeOwner(NLMISC::CEntityId const& newOwner)
{
	if (newOwner==CEntityId::Unknown)
		return;
	
	CMgrPet* const petMgr = getAIInstance()->getPetMgr();
	
	CGrpPet* grp = petMgr->getPetGroup(newOwner);
	
	if (!grp)
	{
		petMgr->createPetGroup(newOwner);
		grp = petMgr->getPetGroup(newOwner);
		if (!grp)
			return;
	}
	if (!grp->isSpawned())
	{
		grp->spawn();
		if (!grp->isSpawned())
			return;
	}
	
	//	To Update. It s Ugly and the correct way to do that may be:
	//	a method call on the new player bot container giving the child and the new player as params.
	//	it reflects that to have a full autonomous architecture, with should have a container / owner relationship.
	//	This allow us more easy code to write but leads in more dependency or type casting as container should be template
	//	of owner or owner should derive of a base type (right way).
	{
		CGrpPet* const lastOwner = static_cast<CGrpPet*>(getOwner());
		uint32 const lastIndex = getChildIndex();
		setOwner(grp);
		if (isSpawned())
			getSpawnObj()->setSpawnGroup(grp->getSpawnObj());
		grp->bots().addChild(this);
		lastOwner->bots().removeChildByIndex(lastIndex);
				
		//	REmove Group if no more used ..
		if (lastOwner->bots().size()==0)
			lastOwner->getPetManager().removePetGroup(lastOwner->getPetOwner());
	}
}

//////////////////////////////////////////////////////////////////////////////
// CPetOwner                                                                //
//////////////////////////////////////////////////////////////////////////////

CPetOwner::~CPetOwner()
{
	if (_petGroup.isNull())
		return;
	
	NLMISC::safe_cast<CMgrPet*>(_petGroup->getOwner())->groups().removeChildByIndex(_petGroup->getChildIndex());
}

//////////////////////////////////////////////////////////////////////////////
// CPetSpawnMsgImp                                                          //
//////////////////////////////////////////////////////////////////////////////

void CPetSpawnMsgImp::callback(std::string const& name, NLNET::TServiceId id)
{
	CAIInstance* aiInstance = NULL;
	CPetSpawnConfirmationMsg confirmMsg;
	
	confirmMsg.CharacterMirrorRow = CharacterMirrorRow;
	confirmMsg.PetIdx = PetIdx;
	
	switch(SpawnMode)
	{
	case NEAR_PLAYER:
	case NEAR_POINT:
		{
			CAIInstance* const aiInstance = CAIS::instance().getAIInstance(AIInstanceId);	//	gets the AIInstance.
			CEntityId const petOwnerId = CMirrors::getEntityId(CharacterMirrorRow);
			
			if (petOwnerId.isUnknownId() || !aiInstance)
			{
				confirmMsg.SpawnError = CPetSpawnConfirmationMsg::CHARATER_UNKNOWN;
				confirmMsg.send("EGS");
#ifdef NL_DEBUG
			nlwarning("Unknow player");
#endif
				return;
			}
			
			CGrpPet* petGrp = aiInstance->getPetMgr()->getPetGroup(petOwnerId);
			if (!petGrp)
			{
				aiInstance->getPetMgr()->createPetGroup(petOwnerId);
				petGrp = aiInstance->getPetMgr()->getPetGroup(petOwnerId);
			}
			
			if (!petGrp)
			{
				confirmMsg.SpawnError = CPetSpawnConfirmationMsg::INTERNAL_ERROR;
				confirmMsg.send("EGS");
#ifdef NL_DEBUG
				nlerror("Group must exist, perhaps Pet manager is not initialised or the player id is wrong.");
#else
				nlwarning("Group must exist, perhaps Pet manager is not initialised or the player id is wrong.");
#endif
				return;
			}
			
			CBotPet* botPet = NULL;
			if (PetIdx<petGrp->bots().size())
				botPet = static_cast<CBotPet*>(petGrp->bots()[PetIdx]);
			
			if (botPet && botPet->isSpawned())
			{
				confirmMsg.SpawnError = CPetSpawnConfirmationMsg::PET_ALREADY_SPAWNED;
				// which pet it is: the EGS can take it back if it lost it (lost spawn answer)
				if (botPet->getSpawn())
					confirmMsg.PetMirrorRow = botPet->getSpawn()->dataSetRow();
				confirmMsg.send("EGS");
				return;
			}
			
			if (!petGrp->isSpawned())
				petGrp->spawn();
			botPet = safe_cast<CBotPet*>(petGrp->bots().addChild(new CBotPet(petGrp),PetIdx));
			if (!botPet) // creation failed.
			{
				confirmMsg.SpawnError = CPetSpawnConfirmationMsg::INTERNAL_ERROR;	//	the creation failed coz of an internal error.
				confirmMsg.send("EGS");
#ifdef NL_DEBUG
				nlerror("Pet cannot be created, perhaps memory problems.");
#else
				nlwarning("Pet cannot be created, perhaps memory problems.");
#endif
				return;
			}
			
			//	calc a valid spawn position.
			{
				CAIPos position;
				CAIEntityPhysical const* const phys = CAIS::instance().getEntityPhysical(CMirrors::DataSet->getDataSetRow(petOwnerId));
				
				//	TSpawnMode
				switch (SpawnMode)
				{
				case NEAR_PLAYER:
					{
						if (phys)
						{
							position = phys->pos();
							CAngle angle = phys->theta	();
							double dist = 2 + (double)(botPet->getChildIndex()&3);
							position.setX(position.x() - CAICoord(dist*angle.asVector2d().x));
							position.setY(position.y() - CAICoord(dist*angle.asVector2d().y));
							break;
						}
						else
						{
							nlwarning("Trying to spawn a pet near a player %s that is not in this aiinstance. try to use Coordinates instead (NEAR_POINT).", petOwnerId.toString().c_str());
						}
					}
				case NEAR_POINT:
					// the height in millimetres, as the AI positions have it
					position = CAIPos(Coordinate_X*0.001f, Coordinate_Y*0.001f, Coordinate_H, Heading);
					break;
				}
				
				CWorldPosition spawnPos;
				bool found = CWorldContainer::calcNearestWPosFromPosAnRadius(position.h(), spawnPos, position, 16, 300, CWorldContainer::CPosValidatorDefault());
				if (!found)
				{
					// try with an auto vertical pos
					found = CWorldContainer::calcNearestWPosFromPosAnRadius(vp_auto, spawnPos, position, 16, 300, CWorldContainer::CPosValidatorDefault());
				}
				if (!found)
				{
					confirmMsg.SpawnError = CPetSpawnConfirmationMsg::INTERNAL_ERROR;
					confirmMsg.send("EGS");
#ifdef NL_DEBUG
					nlstopex(("Pet cannot be created, positionnal problem at %s", position.toString().c_str()) );
#else
					nlwarning("Pet cannot be created, positional problem at %s", position.toString().c_str() );
#endif
					return;
				}
				if (SpawnMode == NEAR_POINT && SpawnDistance > 0)
				{
					// Classic+: SpawnDistance metres from the point (spawnPos is the ground there) in a random direction, on ground that
					// leads to it (no cliff, no water between) by a walk at most half as long again as the straight line (not from the
					// bottom of a canyon to its top), at least 60 % of the distance away. None found in a few tries: 4 m in front of
					// the owner, else the point itself
					// the point is on the layer of the height the EGS gave (the character's ground): Pyr has ground under its
					// plateau, and the layer of the vertical pos rule can be that one
					CWorldPosition atHeight;
					if (CWorldContainer::calcNearestWPosAtHeight(Coordinate_H, 0.0, vp_auto, atHeight, position, 16, 300, CWorldContainer::CPosValidatorDefault()))
						spawnPos = atHeight;
					CWorldPosition const landing = spawnPos;
					sint32 const landingHeight = RYAI_MAP_CRUNCH::CWorldMap::getLayerHeight(landing);
					CEscortPosValidator const validator(landing, botPet->getGroup().getAStarFlag());
					CAIVector const centre = landing.toAIVector();
					double const wanted = (double)SpawnDistance;
					bool farFound = false;
					for (uint attempt = 0; attempt < 12; ++attempt)
					{
						double const angle = (double)CAIS::rand16(3600) * NLMISC::Pi / 1800.0;
						CAIPos const aimed(CAIVector(centre.x().asDouble() + cos(angle) * wanted, centre.y().asDouble() + sin(angle) * wanted), position.h(), 0.f);
						CWorldPosition farPos;
						// the ground within 8 m of the spot aimed at, at about the height of the point (10 m up or down at most)
						if (!CWorldContainer::calcNearestWPosAtHeight(landingHeight, wanted, vp_auto, farPos, aimed, 8, 80, validator))
						{
							nlinfo("mount far spawn %u: no ground leading to the point near %s", attempt, aimed.toString().c_str());
							continue;
						}
						sint32 const heightGap = RYAI_MAP_CRUNCH::CWorldMap::getLayerHeight(farPos) - landingHeight;
						if (abs(heightGap) > 10000)
						{
							nlinfo("mount far spawn %u: %s is %.1f m higher than the point", attempt, farPos.toString().c_str(), heightGap / 1000.0);
							continue;
						}
						double const straight = (farPos.toAIVector() - centre).norm();
						if (straight < 0.6 * wanted)
						{
							nlinfo("mount far spawn %u: %s only %.1f m away", attempt, farPos.toString().c_str(), straight);
							continue;
						}
						double const walk = walkLength(farPos, landing, botPet->getGroup().getAStarFlag());
						if (walk < 0.0 || walk > straight * 1.5 + 10.0)
						{
							nlinfo("mount far spawn %u: %s %.1f m away, walk %.1f m", attempt, farPos.toString().c_str(), straight, walk);
							continue;
						}
						spawnPos = farPos;
						farFound = true;
						break;
					}
					if (!farFound && phys != NULL)
					{
						NLMISC::CVector2d const front = phys->theta().asVector2d();
						CAIPos const aimed(CAIVector(centre.x().asDouble() + front.x * 4.0, centre.y().asDouble() + front.y * 4.0), position.h(), 0.f);
						CWorldPosition nearPos;
						if (CWorldContainer::calcNearestWPosAtHeight(landingHeight, 4.0, vp_auto, nearPos, aimed, 2, 20, validator)
							&& abs(RYAI_MAP_CRUNCH::CWorldMap::getLayerHeight(nearPos) - landingHeight) <= 3000)
							spawnPos = nearPos;
					}
				}
				position = CAIPos(spawnPos.toAIVector(), spawnPos.getMetricHeight(), position.theta());
				botPet->setSpawnPos(position);
			}
			
			AISHEETS::ICreatureCPtr const sheet = AISHEETS::CSheets::getInstance()->lookup(PetSheetId);
			
			if (!sheet)
			{
				confirmMsg.SpawnError = CPetSpawnConfirmationMsg::INTERNAL_ERROR;
				confirmMsg.send("EGS");
				return;
			}
			
			botPet->setSheet(sheet);

#ifdef RYZOM_FORGE_PET_NAME
			if (!CustomName.empty())
			{
				botPet->setCustomName(CustomName);
			}
#endif
			
			if (!botPet->spawn())
			{
				confirmMsg.SpawnError = CPetSpawnConfirmationMsg::INTERNAL_ERROR;
				confirmMsg.send("EGS");
#ifdef NL_DEBUG
				nlassert("Pet cannot be created, perhaps memory or positional problems.");
#else
				nlwarning("Pet cannot be created, perhaps memory or positional problems.");
#endif
				return;
			}
			
			if (!botPet->getSpawn())
			{
				confirmMsg.SpawnError = CPetSpawnConfirmationMsg::INTERNAL_ERROR; // the creation failed coz of an internal error.
				confirmMsg.send("EGS");
#ifdef NL_DEBUG
				nlerror("Pet cannot be created, perhaps memory problems.");
#else
				nlwarning("Pet cannot be created, perhaps memory problems.");
#endif
				return;
			}

			botPet->getSpawn()->setAIProfile(new CAIPetProfileStand(botPet->getSpawn()));
			
			confirmMsg.PetMirrorRow = botPet->getSpawn()->dataSetRow();
			
			if (!confirmMsg.PetMirrorRow.isValid()) // creation failed.
			{
				confirmMsg.SpawnError = CPetSpawnConfirmationMsg::INTERNAL_ERROR;
				confirmMsg.send("EGS");
#ifdef NL_DEBUG
				nlerror("Pet cannot be created, perhaps memory problems.");
#else
				nlwarning("Pet cannot be created, perhaps memory problems.");
#endif
				return;
			}
			
			confirmMsg.SpawnError = CPetSpawnConfirmationMsg::NO_ERROR_SPAWN;
			confirmMsg.send("EGS");
		}
		break;
	default:
		//	not implemented ..
		confirmMsg.SpawnError = CPetSpawnConfirmationMsg::NOT_IMPLEMENTED;
		confirmMsg.send("EGS");
#ifdef NL_DEBUG
		nlerror("Unimplemented Message");
#else
		nlwarning("Unimplemented Message");
#endif
		return;
	}
}

//////////////////////////////////////////////////////////////////////////////
// CPetSetOwnerImp                                                          //
//////////////////////////////////////////////////////////////////////////////

void CPetSetOwnerImp::callback(std::string const& name, NLNET::TServiceId id)
{
	CEntityId const& petOwner = CMirrors::getEntityId(OwnerMirrorRow);
	
	CSpawnBotPet* const petSpawnPtr = NLMISC::type_cast<CSpawnBotPet*>(CAIS::instance().getEntityPhysical(PetMirrorRow));
	if (!petSpawnPtr)
		return;
	
	petSpawnPtr->getPersistent().changeOwner(petOwner);
}

//////////////////////////////////////////////////////////////////////////////
// CPetCommandMsgImp                                                        //
//////////////////////////////////////////////////////////////////////////////

void CPetCommandMsgImp::callback(std::string const& name, NLNET::TServiceId id)
{
	CAIEntityPhysical* petEntPtr = CAIS::instance().getEntityPhysical(PetMirrorRow);
	if (!petEntPtr)
		return;
	
	CSpawnBotPet* petSpawnPtr = NLMISC::type_cast<CSpawnBotPet*>(petEntPtr);
	if (!petSpawnPtr)
		return;

	CAIPos const position(Coordinate_X*0.001f, Coordinate_Y*0.001f, Coordinate_H, 0);
	
	// Classic+: an order takes a mount over from the Kami that walks it to a teleporter altar
	petSpawnPtr->getPersistent().getAIInstance()->stopMountEscort(PetMirrorRow);
	
	switch (Command)
	{
	case STAND:
		petSpawnPtr->setAIProfile(new CAIPetProfileStand(petSpawnPtr));
		// Classic+: a pet told to stand faces its owner (a companion stands to heal its owner)
		if (CAIEntityPhysical const* owner = CAIS::instance().getEntityPhysical(CharacterMirrorRow))
			petSpawnPtr->setTheta(CAIVector(petSpawnPtr->pos()).angleTo(CAIVector(owner->pos())));
		break;
		
	case FOLLOW:
		petSpawnPtr->setAIProfile(new CAIPetProfileFollowPlayer(petSpawnPtr, CharacterMirrorRow));
		break;
		
	case GOTO_POINT:
		{
			CAIPetProfileGotoPoint* const profile = new CAIPetProfileGotoPoint(petSpawnPtr, position, petSpawnPtr->getAStarFlag());
			
			if (profile->isValid())
				petSpawnPtr->setAIProfile(profile);
			else
				CPetCommandConfirmationMsg(CPetCommandConfirmationMsg::POSITION_COLLISION_NOT_VALID, *this).send("EGS");
		}
		break;
		
	case GOTO_POINT_DESPAWN:
		{
			CAIPetProfileGotoPoint* const profile = new CAIPetProfileGotoPoint(petSpawnPtr, position, petSpawnPtr->getAStarFlag(), true);
			
			if (profile->isValid())
				petSpawnPtr->setAIProfile(profile);
			else
				CPetCommandConfirmationMsg(CPetCommandConfirmationMsg::POSITION_COLLISION_NOT_VALID,*this).send("EGS");
		}
		break;
		
	case LIBERATE:	//	not really implemented for now ..
		petSpawnPtr->getPersistent().setDespawn();
		break;
		
	case DESPAWN:
		petSpawnPtr->getPersistent().setDespawn();
		break;
	default:
		break;
	}
};

//////////////////////////////////////////////////////////////////////////////
// CPetGuardMsgImp                                                          //
//////////////////////////////////////////////////////////////////////////////

void CPetGuardMsgImp::callback(std::string const& name, NLNET::TServiceId id)
{
	CAIEntityPhysical* const petEntPtr = CAIS::instance().getEntityPhysical(PetMirrorRow);
	if (!petEntPtr || petEntPtr->getRyzomType()!=RYZOMID::pack_animal)
		return;
	
	CSpawnBotPet* const pet = NLMISC::type_cast<CSpawnBotPet*>(petEntPtr);
	if (!pet || !pet->isAlive() || !pet->isCompanion() || pet->isMounted())
		return;
	
	CAIPetProfileGuard* const guard = dynamic_cast<CAIPetProfileGuard*>(pet->getAIProfile());
	CAIPetProfileSentry* const holding = dynamic_cast<CAIPetProfileSentry*>(pet->getAIProfile());
	// Classic+ Predators: the post of a sentry (in meters)
	const CAIVector post(PostX, PostY);
	
	// a resting companion (no energy left) does not fight
	if (!Stop && pet->isResting())
		return;
	
	if (Stop)
	{
		// the fight ends (a pet that is not guarding anything is left alone)
		// (Flee: a scared companion bolts from the creature in TargetMirrorRow whatever it was doing, even following its owner)
		if (!guard && !holding && !Flee)
			return;
		// the end of a scuffle: the pet first breaks away from the other pet (TargetMirrorRow), 6 to 10 m in a random direction
		// within 60 degrees of straight away from it, then follows its owner again
		if (Scuffle || Flee)
		{
			const CAIPos from = pet->aipos();
			CAIEntityPhysical* const opponent = CAIS::instance().getEntityPhysical(TargetMirrorRow);
			double away = (double)CAIS::rand16(3600) * NLMISC::Pi / 1800.0;
			if (opponent)
			{
				const CAIPos other = opponent->aipos();
				const double dx = from.x().asDouble() - other.x().asDouble();
				const double dy = from.y().asDouble() - other.y().asDouble();
				if (dx * dx + dy * dy > 0.01)
					away = atan2(dy, dx) + ((double)CAIS::rand16(1201) - 600.0) * NLMISC::Pi / 1800.0;
			}
			const double meters = 6.0 + (double)CAIS::rand16(401) / 100.0;
			const CAIPos to(CAIVector(from.x().asDouble() + cos(away) * meters, from.y().asDouble() + sin(away) * meters), from.h(), 0.f);
			CAIPetProfileGotoPoint* const breakAway = new CAIPetProfileGotoPoint(pet, to, pet->getAStarFlag(), false, CharacterMirrorRow);
			if (breakAway->isValid())
			{
				pet->setAIProfile(breakAway);
				return;
			}
			delete breakAway;
		}
		// Classic+ Predators: a sentry whose fight is over goes back to its post
		if (Sentry)
		{
			CAIPetProfileSentry* const sentry = new CAIPetProfileSentry(pet, CharacterMirrorRow, post);
			if (sentry->isValid())
			{
				pet->setAIProfile(sentry);
				return;
			}
			delete sentry;
		}
		pet->setAIProfile(new CAIPetProfileFollowPlayer(pet, CharacterMirrorRow));
		return;
	}
	
	// Classic+ Predators: a sentry without a target runs to its post and holds it (the order is sent again every few seconds: nothing to
	// do when it holds it already; a fight in progress is not interrupted)
	if (Sentry && TargetMirrorRow.isNull())
	{
		if (guard || (holding && holding->holds(post)))
			return;
		CAIPetProfileSentry* const sentry = new CAIPetProfileSentry(pet, CharacterMirrorRow, post);
		if (sentry->isValid())
			pet->setAIProfile(sentry);
		else
			delete sentry;
		return;
	}
	
	// the target: a creature that is alive, never a player nor a pet (no PvP), except in a scuffle: then the companion of another
	// player and nothing else
	CAIEntityPhysical* const target = CAIS::instance().getEntityPhysical(TargetMirrorRow);
	if (	!target
		||	!target->isAlive()
		||	target->getRyzomType()==RYZOMID::player
		||	target==pet)
		return;
	if (Scuffle)
	{
		CSpawnBotPet* const opponent = (target->getRyzomType()==RYZOMID::pack_animal) ? NLMISC::type_cast<CSpawnBotPet*>(target) : NULL;
		if (!opponent || !opponent->isCompanion() || opponent->isMounted())
			return;
	}
	else if (target->getRyzomType()==RYZOMID::pack_animal)
		return;
	
	// the order is sent again every few seconds: nothing to do when the pet fights this target already
	if (guard && guard->fights(TargetMirrorRow))
		return;
	
	pet->setAIProfile(new CAIPetProfileGuard(pet, CharacterMirrorRow, target, MaxChaseMeters, Sentry, post));
}

//////////////////////////////////////////////////////////////////////////////
// CPetRestMsgImp                                                           //
//////////////////////////////////////////////////////////////////////////////

// Classic+ companions: the EGS says that the companion has no energy left (it lies down), or has its breath back (it gets up).
// The order is sent again while it rests: nothing to do when the pet rests already.
void CPetRestMsgImp::callback(std::string const& name, NLNET::TServiceId id)
{
	CAIEntityPhysical* const petEntPtr = CAIS::instance().getEntityPhysical(PetMirrorRow);
	if (!petEntPtr || petEntPtr->getRyzomType()!=RYZOMID::pack_animal)
		return;
	
	CSpawnBotPet* const pet = NLMISC::type_cast<CSpawnBotPet*>(petEntPtr);
	if (!pet || !pet->isAlive() || !pet->isCompanion())
		return;
	
	pet->setResting(Resting);
	// Classic+ Predators: a rest the owner ordered goes on wherever it goes (see CAIPetProfileRest)
	pet->setRestCommanded(Resting && Command);
	IAIProfile* const profile = pet->getAIProfile();
	if (Resting)
	{
		// the pet that follows its owner (or stands: its care or heal spot) lies down; a pet that is somewhere else (a goto, a fight)
		// does it when it follows again (see CAIPetProfileFollowPlayer::updateProfile) or at the next order
		if (dynamic_cast<CAIPetProfileFollowPlayer*>(profile) || dynamic_cast<CAIPetProfileStand*>(profile))
			pet->setAIProfile(new CAIPetProfileRest(pet, CharacterMirrorRow));
	}
	else if (dynamic_cast<CAIPetProfileRest*>(profile))
	{
		// it gets up (the end of the profile sets the NORMAL mode) and follows its owner
		pet->setAIProfile(new CAIPetProfileFollowPlayer(pet, CharacterMirrorRow));
	}
}
