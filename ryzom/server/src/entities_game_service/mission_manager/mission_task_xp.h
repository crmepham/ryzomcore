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

#ifndef RY_MISSION_TASK_XP_H
#define RY_MISSION_TASK_XP_H

// Classic+: skill XP of the generic task missions (title TEMPLATE_TASK_*): a task gives, when it succeeds, the XP the
// work it asks would give if it was done by hand, in the skill of that work. See CMissionTaskXp.

#include "nel/misc/types_nl.h"
#include "nel/misc/sheet_id.h"
#include "nel/misc/entity_id.h"
#include "nel/misc/variable.h"
#include "game_share/skills.h"
#include <vector>

class CCharacter;
class CMissionTemplate;

/// Classic+: multiplies the skill XP of the task missions (1 = as the work done by hand, 0 = no XP)
extern NLMISC::CVariable<float> MissionXpFactor;

/// Classic+: one kind of work asked by a task mission, built from its steps
struct CMissionTaskWork
{
	enum TKind
	{
		Forage,	// forage step: Quantity items of quality Quality
		Craft,	// craft step: Quantity items of quality Quality
		Loot,	// loot_mp / loot_item step: Quantity items of quality Quality, one creature each
		Kill	// kill step: Quantity creatures (level not known by the mission)
	};
	TKind				Kind;
	NLMISC::CSheetId	Sheet;
	uint32				Quantity;
	uint16				Quality;
};

/// Classic+: what the kills counted by a task mission were, kept while the mission is running (not saved: after a
/// restart of the EGS or a relog the kills already counted are not known, and the estimate is used for them)
struct CMissionKillRecord
{
	/// a kill counted by a kill step
	struct CKill
	{
		uint16	Level;		// level of the creature
		float	XpGain;		// XP the creature gives (XPGainOnCreature of its sheet)
	};
	/// the skill a killer used for the kills he made
	struct CSkillCount
	{
		NLMISC::CEntityId	Killer;
		SKILLS::ESkills		Skill;
		uint16				Count;
	};

	std::vector<CKill>			Kills;
	std::vector<CSkillCount>	Skills;

	/// add a kill counted for the mission
	void add(const NLMISC::CEntityId &killer, SKILLS::ESkills skill, uint16 level, float xpGain);
	/// skill the killer used the most for the kills, SKILLS::unknown if none is known
	SKILLS::ESkills getSkill(const NLMISC::CEntityId &killer) const;
};

/**
 * Skill XP of the generic task missions.
 *
 * What a task gives is the XP of the work it asks, done by hand at the level of the task, by the very rules of the
 * hand-made actions (same tables, factors and bonuses), for the character at its current skill level:
 *  - forage: 3 extractions per item asked, at the quality asked, in the forage skill of the ecosystem
 *  - craft: 2 crafts per item asked, at the quality asked, in the skill of the craft plan of the item
 *  - kill: 1 kill per creature asked, at the level of the creature killed, in the fight skill used for the kills
 *  - loot: 1 kill per item asked, at the quality asked, in the fight skill (weapon in the right hand)
 * See CMissionTaskXp::compute for the formulas. Deliveries, visits and the like give no XP.
 */
class CMissionTaskXp
{
public:
	/// XP of a task for one skill
	struct CGain
	{
		SKILLS::ESkills	Skill;
		double			Xp;	// raw XP (what addXpToSkill takes), before the bonuses of addXpToSkill, with MissionXpFactor
	};

	/**
	 * Work out the XP the work gives to the character at its current skill level.
	 * \param giver the bot that gave the mission, for the continent of the forage ecosystem (can be unknown)
	 * \param record the kills counted for the mission (can be NULL: the level of the kills is then the skill level of the character)
	 * \param guessed if not NULL, set to true when some kills asked are not counted yet (their XP is a guess: at the skill level of the character)
	 */
	static void compute(CCharacter &user, const std::vector<CMissionTaskWork> &work, const NLMISC::CEntityId &giver, const CMissionKillRecord *record, std::vector<CGain> &gains, bool *guessed = NULL);

	/// Give the XP of the task to the character (message "You gain N experience points in skill" included), shared with the other nbEntities - 1
	static void give(CCharacter &user, const CMissionTemplate &templ, const NLMISC::CEntityId &giver, const CMissionKillRecord *record, uint nbEntities);

	/// What the XP of the task would be for the character, as given by give() (with the bonuses), in the unit of the
	/// recv_xp action (the "gain" message shows 100 times as much). 0 if the mission gives none.
	/// With guessed: true when the kills still to make are guessed at the character's level (weaker targets give less).
	static uint32 estimate(CCharacter &user, CMissionTemplate &templ, const NLMISC::CEntityId &giver, const CMissionKillRecord *record, uint nbEntities, bool *guessed = NULL);

	/// Set in a REWARDS:XP database value when it is only the most the mission can give (the client shows "up to")
	static const uint32 XpUpToFlag = 0x80000000;
};

#endif // RY_MISSION_TASK_XP_H
