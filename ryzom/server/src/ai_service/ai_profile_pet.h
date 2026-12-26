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

#ifndef RYAI_PROFILE_PET_H
#define RYAI_PROFILE_PET_H

#include "profile.h"	// for CAIBaseProfile
#include "ai_share/ai_types.h"	// for TProfiles
#include "ai_pos.h"				// for CAIPos
#include "ai_share/world_map.h"	// for TAStarFlag
#include "path_behaviors.h"		// for CPathCont

class CSpawnBotPet;
#include "ai_bot.h"			// for CSpawnBot (ai_generic_fight.h)
#include "ai_generic_fight.h"	// for CBotProfileFight (the Guard profile)
/*
#include "ai_mgr.h"
#include "ai_bot_pet.h"
#include "server_share/pet_interface_msg.h"
*/

//////////////////////////////////////////////////////////////////////////////
// CAIPetProfileStand                                                       //
//////////////////////////////////////////////////////////////////////////////

class CAIPetProfileStand
: public CAIBaseProfile
{
public:
	CAIPetProfileStand(CSpawnBotPet* bot);
	
	virtual void beginProfile() NL_OVERRIDE { }
	virtual	void updateProfile(uint ticksSinceLastUpdate) NL_OVERRIDE { }
	virtual void endProfile() NL_OVERRIDE { }
	
	virtual std::string getOneLineInfoString() const NL_OVERRIDE { return std::string("stand pet profile"); }
	
	AITYPES::TProfiles getAIProfileType() const NL_OVERRIDE { return AITYPES::PET_STAND; }
	
private:
	NLMISC::CDbgPtr<CSpawnBotPet> _Bot;
};

//////////////////////////////////////////////////////////////////////////////
// CAIPetProfileFollowPlayer                                                //
//////////////////////////////////////////////////////////////////////////////

class CAIPetProfileFollowPlayer
: public CAIBaseProfile
{
public:
	CAIPetProfileFollowPlayer(CSpawnBotPet* bot, TDataSetRow const& playerRow);
	
	virtual void beginProfile() NL_OVERRIDE { }
	virtual	void updateProfile(uint ticksSinceLastUpdate) NL_OVERRIDE;
	virtual void endProfile() NL_OVERRIDE;

	virtual std::string getOneLineInfoString() const NL_OVERRIDE { return std::string("follow_player pet profile"); }
	
	AITYPES::TProfiles getAIProfileType() const NL_OVERRIDE { return AITYPES::PET_FOLLOW; }
	
	/// the walk after the owner (no check of the rest of a companion: the profile of a resting companion calls it)
	void follow(uint ticksSinceLastUpdate);
	
protected:
private:
	NLMISC::CDbgPtr<CSpawnBotPet>	_Bot;
	TDataSetRow	_PlayerRow;
	// Classic+: the owner's measured speed (meters per tick), so a companion keeps pace with a mounted or boosted owner
	CAIVector	_LastOwnerPos;
	bool		_HasLastOwnerPos;
	float		_OwnerSpeed;
	// Classic+: a companion lies down (REST mode) while its owner stands idle (see updateIdleLie)
	bool		_IdleLying;			// the companion lies because of the owner's idleness
	bool		_HasIdleBase;		// the idle baselines below are valid
	CAIVector	_IdleOwnerPos;		// where the owner stood when its idleness started
	uint64		_IdleOwnerBehaviour;
	uint64		_IdlePetBehaviour;
	uint32		_IdleTicks;			// ticks the owner has been idle

	/// true if the companion lies (or has just lain) down because its owner is idle; the follow is then skipped
	bool updateIdleLie(uint ticksSinceLastUpdate);
	void stopIdleLie();
};

//////////////////////////////////////////////////////////////////////////////
// CAIPetProfileRest                                                        //
//////////////////////////////////////////////////////////////////////////////

/// Classic+ companions: a companion with no energy left (the EGS tells the AIS, see CPetRestMsg and CSpawnBotPet::isResting) lies down
/// (REST mode) where it stands (at once) while its owner is within CompanionRestFollowMeters. The owner going farther makes it get up (NORMAL
/// mode) and follow like CAIPetProfileFollowPlayer; once it has stopped near its owner again it lies down again. The mode is back to
/// NORMAL when the profile ends (the rest is over, or another profile takes the pet: guard, goto, stand)
class CAIPetProfileRest
: public CAIBaseProfile
{
public:
	CAIPetProfileRest(CSpawnBotPet* bot, TDataSetRow const& playerRow);
	
	virtual void beginProfile() NL_OVERRIDE { }
	virtual	void updateProfile(uint ticksSinceLastUpdate) NL_OVERRIDE;
	virtual void endProfile() NL_OVERRIDE;
	
	virtual std::string getOneLineInfoString() const NL_OVERRIDE { return std::string("rest pet profile"); }
	
	AITYPES::TProfiles getAIProfileType() const NL_OVERRIDE { return AITYPES::PET_FOLLOW; }
	
private:
	NLMISC::CDbgPtr<CSpawnBotPet>	_Bot;
	TDataSetRow						_PlayerRow;
	CAIPetProfileFollowPlayer		_Follow;
	bool							_Lying;
};

//////////////////////////////////////////////////////////////////////////////
// CAIPetProfileGotoPoint                                                   //
//////////////////////////////////////////////////////////////////////////////

class CAIPetProfileGotoPoint
: public CAIBaseProfile
{
public:
	/// followOwnerRow: once there (or stuck), the pet follows this player again instead of standing (Classic+: a companion breaking
	/// away from a scuffle)
	CAIPetProfileGotoPoint(CSpawnBotPet* bot, CAIPos const& position, RYAI_MAP_CRUNCH::TAStarFlag denyFlags, bool despawn = false, TDataSetRow const& followOwnerRow = TDataSetRow());
	
	bool isValid() const { return _Valid; }
	
	/// Classic+: the pet follows this creature, a few metres behind, and goes to its point once the creature is gone (a mount
	/// that a Kami walks to a teleporter altar)
	void setLeader(TDataSetRow const& leaderRow) { _LeaderRow = leaderRow; }
	/// Classic+: go to this place, on its layer (the constructor takes the layer of the vertical pos rule at the position given)
	void setGotoPos(RYAI_MAP_CRUNCH::CWorldPosition const& wpos);
	
	virtual void beginProfile() NL_OVERRIDE { }
	virtual void updateProfile(uint ticksSinceLastUpdate) NL_OVERRIDE;
	virtual void endProfile() NL_OVERRIDE { }
	
	virtual std::string getOneLineInfoString() const NL_OVERRIDE { return std::string("goto_point pet profile"); }
	
	AITYPES::TProfiles getAIProfileType() const NL_OVERRIDE;
	
private:
	NLMISC::CDbgPtr<CSpawnBotPet> _Bot;
	CPathCont	_PathCont;
	CAIVector	_Pos;
	bool const	_Despawn;
	TDataSetRow	_FollowOwnerRow;
	/// Classic+: ticks the pet has not moved while not there yet (path still computing, or stuck)
	uint32		_StillTicks;
	bool		_Valid;
	/// Classic+: the creature it follows (null: none), and its own destination for when the creature is gone
	TDataSetRow	_LeaderRow;
	RYAI_MAP_CRUNCH::CWorldPosition	_GotoWPos;
};

//////////////////////////////////////////////////////////////////////////////
// CAIPetProfileGuard                                                       //
//////////////////////////////////////////////////////////////////////////////

/// Classic+ Predators: the Guard companion fights the creature that hurt its owner, with the generic fight profile of the bots (it
/// runs to the target and attacks it with its creature melee, the EGS resolves the damage). The fight ends, and the pet follows its
/// owner again, when the target dies or is lost, goes farther than MaxChaseMeters from the owner, or the owner is gone or dead.
/// The pet never starts a fight by itself and never takes aggro (see CSpawnBotFauna::processEvent)
class CAIPetProfileGuard
: public CBotProfileFight
{
public:
	/// sentry: the Sentry option of the Command action: maxChaseMeters is then the distance from the post (postX, postY, in meters),
	/// not from the owner, and the pet goes back to hold the post when the fight is over
	CAIPetProfileGuard(CSpawnBotPet* bot, TDataSetRow const& ownerRow, CAIEntityPhysical* target, float maxChaseMeters, bool sentry = false, CAIVector const& post = CAIVector());
	
	virtual std::string getOneLineInfoString() const NL_OVERRIDE { return std::string("guard pet profile"); }
	
	virtual void updateProfile(uint ticksSinceLastUpdate) NL_OVERRIDE;
	
	// the fight is over: the pet follows its owner again
	virtual void noMoreTarget() NL_OVERRIDE;
	virtual void eventBeginFight() NL_OVERRIDE { }
	virtual void eventTargetKilled() NL_OVERRIDE { }
	// the pet has no aggro list: the target stays valid without it
	virtual bool fightsWithoutAggro() const NL_OVERRIDE { return true; }
	
	/// true if this profile fights this creature
	bool fights(TDataSetRow const& target) const;
	
private:
	TDataSetRow	_OwnerRow;
	float		_MaxChaseMeters;
	bool		_Sentry;
	CAIVector	_Post;
};

//////////////////////////////////////////////////////////////////////////////
// CAIPetProfileSentry                                                      //
//////////////////////////////////////////////////////////////////////////////

/// Classic+ Predators: the Sentry option of the Command action: the companion runs to a post (a spot, where its owner stood when it gave
/// the command) and holds it, it does not follow its owner. It fights only when the EGS gives it a target (CAIPetProfileGuard, with the
/// post) and comes back here after. The EGS ends it with a stop order (the pet follows its owner again)
class CAIPetProfileSentry
: public CAIBaseProfile
{
public:
	CAIPetProfileSentry(CSpawnBotPet* bot, TDataSetRow const& ownerRow, CAIVector const& post);
	
	bool isValid() const { return _Valid; }
	
	virtual void beginProfile() NL_OVERRIDE { }
	virtual void updateProfile(uint ticksSinceLastUpdate) NL_OVERRIDE;
	virtual void endProfile() NL_OVERRIDE { }
	
	virtual std::string getOneLineInfoString() const NL_OVERRIDE { return std::string("sentry pet profile"); }
	
	AITYPES::TProfiles getAIProfileType() const NL_OVERRIDE { return AITYPES::PET_GOTO; }
	
	/// true if this profile holds this post
	bool holds(CAIVector const& post) const { return (post - _Post).quickNorm() < 0.5f; }
	
private:
	NLMISC::CDbgPtr<CSpawnBotPet>	_Bot;
	TDataSetRow						_OwnerRow;
	CPathCont						_PathCont;
	CAIVector						_Post;
	bool							_Arrived;
	bool							_Valid;
};

#endif
