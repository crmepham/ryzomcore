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


#ifndef RY_TIMED_ACTIONS_H
#define RY_TIMED_ACTIONS_H


class CEntityBase;
class CGameItemPtr;
class CTimedActionPhrase;


class CStaticItem;
class CCharacter;
class CCreature;
struct TReportAction;

#include "nel/misc/sheet_id.h"
#include "game_share/base_types.h"
#include "game_share/people_pd.h"
#include "game_share/ecosystem.h"
#include "egs_sheets/egs_static_brick.cpp.h"

/**
 * Timed action base class
 * \author David Fleury
 * \author Nevrax France
 * \date 2004
 */
class CTimedAction
{
	NL_INSTANCE_COUNTER_DECL(CTimedAction);

	enum TFamily
	{
		Teleport,
		Disconnect,

		Unknown,
	};

public:
	/// \ctor
	CTimedAction() {}
	
	/// \dtor
	virtual ~CTimedAction() {}

	/// validate action
	virtual bool validate(CTimedActionPhrase *phrase, CEntityBase *actor) = 0;

	/// apply action
	virtual void applyAction(CTimedActionPhrase *phrase, CEntityBase *actor) = 0;

	/// stop action
	virtual void stopAction(CTimedActionPhrase *phrase, CEntityBase *actor) = 0;

	/// stop action before execution of the phrase
	virtual void stopBeforeExecution(CTimedActionPhrase *phrase, CEntityBase *actor) {}

	/// called at each tick while the phrase is executing, return false to cancel the phrase (stopAction is called)
	virtual bool updateAction(CTimedActionPhrase *phrase, CEntityBase *actor) { return true; }

	/// test if action is canceled when actor is being hit, return true if canceled
	virtual bool testCancelOnHit( sint32 attackSkillValue, CEntityBase * entity, CEntityBase * defender);

private:
	/// family
//	TFamily		_Family;
};


/**
 * Timed action specialized class for Teleport
 * \author David Fleury
 * \author Nevrax France
 * \date 2004
 */
class CTPTimedAction : public CTimedAction
{
public:
	/// \ctor
	CTPTimedAction() {}
	
	/// \dtor
	virtual ~CTPTimedAction() NL_OVERRIDE {}

	/// validate action
	virtual bool validate(CTimedActionPhrase *phrase, CEntityBase *actor) NL_OVERRIDE;
	
	/// apply action
	virtual void applyAction(CTimedActionPhrase *phrase, CEntityBase *actor) NL_OVERRIDE;

	/// stop action
	virtual void stopAction(CTimedActionPhrase *phrase, CEntityBase *actor) NL_OVERRIDE;

	/// stop action before execution of the phrase
	virtual void stopBeforeExecution(CTimedActionPhrase *phrase, CEntityBase *actor) NL_OVERRIDE { stopAction(phrase,actor); }

private:
	/// remove the teleport aura of the actor
	void clearTpFx(CEntityBase *actor);
};


/**
 * Timed action specialized class for Disconnection
 * \author David Fleury
 * \author Nevrax France
 * \date 2004
 */
class CDisconnectTimedAction : public CTimedAction
{
public:
	/// \ctor
	CDisconnectTimedAction() {}
	
	/// \dtor
	virtual ~CDisconnectTimedAction() NL_OVERRIDE {}

	/// validate action
	virtual bool validate(CTimedActionPhrase *phrase, CEntityBase *actor) NL_OVERRIDE;
	
	/// apply action
	virtual void applyAction(CTimedActionPhrase *phrase, CEntityBase *actor) NL_OVERRIDE;

	/// stop action
	virtual void stopAction(CTimedActionPhrase *phrase, CEntityBase *actor) NL_OVERRIDE;

	/// stop action before execution of the phrase
	virtual void stopBeforeExecution(CTimedActionPhrase *phrase, CEntityBase *actor) NL_OVERRIDE;
};


/**
 * Timed action specialized class for mounting a Mektoub
 * \author David Fleury
 * \author Nevrax France
 * \date 2004
 */
class CMountTimedAction : public CTimedAction
{
public:
	/// \ctor
	CMountTimedAction() {}
	
	/// \dtor
	virtual ~CMountTimedAction() NL_OVERRIDE {}

	/// validate action
	virtual bool validate(CTimedActionPhrase *phrase, CEntityBase *actor) NL_OVERRIDE;
	
	/// apply action
	virtual void applyAction(CTimedActionPhrase *phrase, CEntityBase *actor) NL_OVERRIDE;

	/// stop action
	virtual void stopAction(CTimedActionPhrase *phrase, CEntityBase *actor) NL_OVERRIDE;

	/// stop action before execution of the phrase
	virtual void stopBeforeExecution(CTimedActionPhrase *phrase, CEntityBase *actor) NL_OVERRIDE;

private:
	// entity to mount
	TDataSetRow		_EntityToMount;
};

/**
 * Timed action specialized class for unmounting a Mektoub
 * \author David Fleury
 * \author Nevrax France
 * \date 2004
 */
class CUnmountTimedAction : public CTimedAction
{
public:
	/// \ctor
	CUnmountTimedAction() {}
	
	/// \dtor
	virtual ~CUnmountTimedAction() NL_OVERRIDE {}

	/// validate action
	virtual bool validate(CTimedActionPhrase *phrase, CEntityBase *actor) NL_OVERRIDE;
	
	/// apply action
	virtual void applyAction(CTimedActionPhrase *phrase, CEntityBase *actor) NL_OVERRIDE;

	/// stop action
	virtual void stopAction(CTimedActionPhrase *phrase, CEntityBase *actor) NL_OVERRIDE;

	/// stop action before execution of the phrase
	virtual void stopBeforeExecution(CTimedActionPhrase *phrase, CEntityBase *actor) NL_OVERRIDE;

	/// test if action is canceled when actor is being hit, return true if canceled
	virtual bool testCancelOnHit( sint32 attackSkillValue, CEntityBase * attacker, CEntityBase * defender) NL_OVERRIDE { return false; }
};


/**
 * Timed action specialized class for consumming an item
 * \author David Fleury
 * \author Nevrax France
 * \date 2004
 */
class CConsumeItemTimedAction : public CTimedAction
{
public:
	/// \ctor
	CConsumeItemTimedAction() { _Form = 0; }
	
	/// \dtor
	virtual ~CConsumeItemTimedAction() NL_OVERRIDE {}

	/// validate action
	virtual bool validate(CTimedActionPhrase *phrase, CEntityBase *actor) NL_OVERRIDE;
	
	/// apply action
	virtual void applyAction(CTimedActionPhrase *phrase, CEntityBase *actor) NL_OVERRIDE;

	/// stop action
	virtual void stopAction(CTimedActionPhrase *phrase, CEntityBase *actor) NL_OVERRIDE;

	/// stop action before execution of the phrase
	virtual void stopBeforeExecution(CTimedActionPhrase *phrase, CEntityBase *actor) NL_OVERRIDE;

	/// test if action is canceled when actor is being hit, return true if canceled
	virtual bool testCancelOnHit( sint32 attackSkillValue, CEntityBase * attacker, CEntityBase * defender) NL_OVERRIDE;

private:
	const CStaticItem *_Form;
};


/**
 * The beasts the Tame action works on
 */
namespace TAMING
{
	enum TBeastClass
	{
		NotTameable = 0,
		Herbivore,
		Carnivore
	};

	/// the class of a creature race, NotTameable for anything but the herbivores and carnivores of the fauna (no kitin, goo, flora)
	TBeastClass beastClass(EGSPD::CPeople::TPeople race);

	/// the companion ticket of a tamed race, CSheetId::Unknown if the race has no companion yet
	NLMISC::CSheetId companionTicket(EGSPD::CPeople::TPeople race);

	enum TGrantResult
	{
		Granted = 0,			// the companion item is in the bag of the character
		NoCompanionForRace,		// this race has no companion yet, nothing was given
		BagFull,				// no room in the bag for the item
		Failed					// the item could not be made
	};

	/**
	 * Give a tamed beast to a character: a companion item of the race in its bag (it carries the beast, its name and its skills;
	 * the player equips it in the companion slot). The one place that makes the companion of a tamed beast: the Keep window of
	 * the taming calls it.
	 */
	TGrantResult grantCompanion(CCharacter &player, EGSPD::CPeople::TPeople race, const NLMISC::CSheetId &beastSheet);

	/// true if the character owns a companion item of this beast (bag, pack animals or apartment, equipped or not). An item without a
	/// creature sheet (given by hand) stands for every beast that gives the same ticket
	bool isBeastKept(CCharacter &player, const NLMISC::CSheetId &beastSheet, const NLMISC::CSheetId &ticket);

	/**
	 * The Keep/Release choice after a successful tame of a beast that can be kept: remember the beast on the character
	 * and send it the Yes/No window (ANIMALS:TAME_KEEP_ASK). Nothing is given until the player answers Keep.
	 */
	void askKeep(CCharacter &player, const NLMISC::CSheetId &beastSheet, EGSPD::CPeople::TPeople race);

	/// the answer of the player (ANIMALS:TAME_KEEP_ANSWER): Keep gives the companion item, Release lets the beast go. Ignored if nothing is pending
	void answerKeep(CCharacter &player, bool keep);

	/// let the pending beast go (no answer in time, teleport, disconnection): tell, close the window of the client
	void releaseKeep(CCharacter &player, bool tell);

	/// release the pending beast when the time to answer is over (called from the periodic update of the character)
	void updateKeep(CCharacter &player);
}


/**
 * Timed action specialized class for taming a beast. The phrase is made of the Tame root brick, a beast level brick, a
 * focus credit and options (TA_TAME, TAME_LEVEL, TAME_MOD, FOCUS and FG_ECT_SPC properties of its bricks).
 * Classic+ Predators: the same class does the Subdue action (TA_SUBDUE root brick), the "Tame" of a weakened carnivore: instant, made
 * in the fight, a share of the Tame chance, one try per beast. A Tame refuses carnivores.
 */
class CTameTimedAction : public CTimedAction
{
public:
	/// \ctor
	CTameTimedAction();

	/// \dtor
	virtual ~CTameTimedAction() NL_OVERRIDE {}

	/// read the properties of a brick of the phrase
	void addBrickParam(const TBrickParam::IId *param);

	/// the root brick is the Subdue one (TA_SUBDUE)
	void setSubdue() { _Subdue = true; }

	/// admin command forceSubdue: the beast is subdued whatever the chance (nothing is checked, spent or earned)
	void subdueByAdmin(CCharacter *player, CCreature *beast) { _Subdue = true; tameSucceeds(player, beast, NULL); }

	/// the phrase is complete: compute the focus cost of the character
	void endBuild(CCharacter *player);

	/// the time to cast, in seconds
	float castSeconds() const;

	/// the range to the beast, in meters
	float rangeMeters() const;

	/// validate action
	virtual bool validate(CTimedActionPhrase *phrase, CEntityBase *actor) NL_OVERRIDE;

	/// apply action
	virtual void applyAction(CTimedActionPhrase *phrase, CEntityBase *actor) NL_OVERRIDE;

	/// stop action
	virtual void stopAction(CTimedActionPhrase *phrase, CEntityBase *actor) NL_OVERRIDE;

	/// stop action before execution of the phrase
	virtual void stopBeforeExecution(CTimedActionPhrase *phrase, CEntityBase *actor) NL_OVERRIDE { endAnimation(actor); }

	/// the player or the beast are checked at each tick: a hit or an aggro cancels the taming
	virtual bool updateAction(CTimedActionPhrase *phrase, CEntityBase *actor) NL_OVERRIDE;

	/// a hit on the player always breaks the taming
	virtual bool testCancelOnHit( sint32 attackSkillValue, CEntityBase * attacker, CEntityBase * defender) NL_OVERRIDE { return !_Subdue; }

private:
	/// check the character, the target and the focus. tell: send the reason to the player
	bool check(CTimedActionPhrase *phrase, CCharacter *player, CCreature *&beast, TAMING::TBeastClass &beastClass, bool tell);

	/// true if the player or the beast were hit or got into a fight since the last call
	bool interrupted(CCharacter *player, CCreature *beast);

	/// the beast is tamed or subdued: it goes away and the Keep/Release window comes. report: the XP of the action (NULL: nothing is
	/// spent and no XP, see subdueByAdmin)
	void tameSucceeds(CCharacter *player, CCreature *beast, TReportAction *report);

	/// take the focus of the action from the player
	void spendFocus(CCharacter *player);

	/// the cast plays the prospecting animation of the player (the one of the forage), started with the cast
	void startAnimation(CEntityBase *actor);
	/// end the prospecting animation if it plays, before any other behaviour (success or failure) is sent
	void endAnimation(CEntityBase *actor);

	/// the highest level of beast of the phrase (the beast level brick)
	uint32	_MaxBeastLevel;
	/// the focus the action takes
	sint32	_FocusCost;
	/// seconds added to the cast by Patience, taken off by Quick Hands
	float	_PatienceSeconds;
	float	_QuickSeconds;
	/// meters added to the range by Reach
	float	_ReachMeters;
	/// percent added to the success chance by Steady Hand
	float	_SteadyPercent;
	bool	_Subdue = false;		// Classic+ Predators: the phrase is a Subdue action
	/// percent the crafted Dmg of the Taming Stick gives at full quality (scaled by its effective quality once the beast is known)
	float	_StickSteadyPercent;
	/// Ecosystem Lore: the ecosystem where the success chance has a bonus (ECOSYSTEM::unknown for none)
	ECOSYSTEM::EECosystem _EcosystemLore;

	/// the hit points of the player at the last tick, a drop is a hit
	sint32	_LastHp;
	/// the first validation has been made
	bool	_Started;
	/// the player was told why the taming ends
	bool	_MessageSent;
	/// the prospecting animation plays on the player
	bool	_AnimationOn;
	/// the beast being tamed
	TDataSetRow	_Beast;
};


/**
 * Timed action of the Call Companion stanza: the beast of the companion item equipped in the Companion slot comes out beside the
 * player doing the roles of the stanza (the Loot, Heal and Care role bricks), or, if it is out already, changes its roles. The
 * Heal and Care roles work on the stat of the stat brick to their right (one stat for Heal and Care, two for the Alternate and Shared
 * ones: used in turn, or the cast shared 60/40). The Companion Bond brick of the stanza (a mandatory brick, it pays nothing) says how many roles it holds. The
 * action costs focus (the Focus Credit brick, like the Tame action). The server counts it all again at the cast.
 */
class CCallCompanionTimedAction : public CTimedAction
{
public:
	CCallCompanionTimedAction() : _Roles(0), _NbRoles(0), _HealStats(0), _CareStats(0), _HealNeed(0), _CareNeed(0), _Modes(0), _FocusBad(false), _LastOption(LastNone), _BondRoles(0), _FocusCost(0), _MessageSent(false), _EmotePlayed(false), _Attack(false), _Rest(false) {}

	virtual ~CCallCompanionTimedAction() NL_OVERRIDE {}

	/// read the properties of a brick of the phrase
	void addBrickParam(const TBrickParam::IId *param);

	/// the stanza is complete: wearing heavy things costs more focus, like the forage actions
	void endBuild(CCharacter *player);

	/// the time to cast, in seconds
	float castSeconds() const;

	virtual bool validate(CTimedActionPhrase *phrase, CEntityBase *actor) NL_OVERRIDE;
	virtual void applyAction(CTimedActionPhrase *phrase, CEntityBase *actor) NL_OVERRIDE;
	virtual void stopAction(CTimedActionPhrase *phrase, CEntityBase *actor) NL_OVERRIDE;
	virtual bool updateAction(CTimedActionPhrase *phrase, CEntityBase *actor) NL_OVERRIDE;
	/// a hit on the player breaks the call
	virtual bool testCancelOnHit( sint32 attackSkillValue, CEntityBase * attacker, CEntityBase * defender) NL_OVERRIDE { return true; }

private:
	/// check the character and the stanza. tell: send the reason to the player
	bool check(CCharacter *player, bool tell);

	/// the roles of the stanza, a bit per CCharacter::TCompanionSkill
	uint8	_Roles;
	uint	_NbRoles;
	/// the stats of the stat bricks of the Heal and of the Care role (a bit per CCharacter::TCompanionFocus): the bricks come in
	/// action order, the stat bricks (in the slots to the right of their role) follow their role (_LastOption)
	uint8	_HealStats;
	uint8	_CareStats;
	/// how many stats the Heal and the Care role take: 1 for Heal and Care, 2 for the Alternate and Shared ones (0: the role is not in the action)
	uint	_HealNeed;
	uint	_CareNeed;
	/// Alternate roles (a bit per CCharacter::TCompanionMode; a two-stat role without its bit is Shared)
	uint8	_Modes;
	/// a stat brick without a role, of the wrong kind or given twice, or a role given twice
	bool	_FocusBad;
	enum TLastOption { LastNone, LastHeal, LastCare };
	TLastOption	_LastOption;
	/// how many roles the Bond brick of the stanza allows (0: no Bond brick)
	uint	_BondRoles;
	/// the focus the action takes (the Focus Credit brick)
	sint32	_FocusCost;
	bool	_MessageSent;
	/// the beckoning emote is played at the first validation only (the phrase is validated again when the cast ends)
	bool	_EmotePlayed;
	/// Classic+ Predators: the orders of the stanza (bttka01, bttkr01), no role: they only command the companion that is out
	bool	_Attack;
	bool	_Rest;
};

#endif // RY_TIMED_ACTIONS_H


/* End of timed_actions.h */
