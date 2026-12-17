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
#include "mission_manager/mission_task_xp.h"
#include "mission_manager/mission_template.h"
#include "egs_sheets/egs_sheets.h"
#include "egs_sheets/egs_static_success_table.h"
#include "egs_variables.h"
#include "entity_manager/entity_manager.h"
#include "game_item_manager/game_item.h"
#include "game_share/continent.h"
#include "game_share/ecosystem.h"
#include "player_manager/character.h"
#include "progression/progression_pve.h"
#include "zone_manager.h"

using namespace std;
using namespace NLMISC;

CVariable<float> MissionXpFactor("egs", "MissionXpFactor", "Multiplies the skill XP the generic task missions give (1 = the XP of the work asked done by hand, 0 = no XP)", 1.0f, 0, true);

extern CVariable<uint32>	NBMeanCraftRawMaterials;
extern SKILLS::ESkills		BarehandCombatSkill;

namespace
{
	// work done by hand that one unit of a task stands for
	const uint ForageExtractionsPerItem = 3;
	// the highest quality a forager can extract above his skill level
	const sint32 ForageMaxQualityAboveSkill = 10;
	const uint CraftsPerItem = 2;
	// XPGainOnCreature of a creature sheet when it is not known (the default of the creature sheets)
	const double DefaultKillXpGain = 10.0;
	// kills kept for a mission (a task asks a few)
	const uint MaxRecordedKills = 250;

	SKILLS::ESkills ecosystemForageSkill(ECOSYSTEM::EECosystem ecosystem)
	{
		// as EcoTypeToUsedSkill (forage phrases)
		switch (ecosystem)
		{
		case ECOSYSTEM::desert:			return SKILLS::SHFDAEM;
		case ECOSYSTEM::forest:			return SKILLS::SHFFAEM;
		case ECOSYSTEM::lacustre:		return SKILLS::SHFLAEM;
		case ECOSYSTEM::jungle:			return SKILLS::SHFJAEM;
		case ECOSYSTEM::primary_root:	return SKILLS::SHFPAEM;
		default:						return SKILLS::unknown;
		}
	}

	ECOSYSTEM::EECosystem continentEcosystem(CONTINENT::TContinent continent)
	{
		switch (continent)
		{
		case CONTINENT::FYROS:
		case CONTINENT::FYROS_ISLAND:
		case CONTINENT::FYROS_NEWBIE:
		case CONTINENT::R2_DESERT:
			return ECOSYSTEM::desert;
		case CONTINENT::MATIS:
		case CONTINENT::MATIS_ISLAND:
		case CONTINENT::MATIS_NEWBIE:
		case CONTINENT::R2_FOREST:
			return ECOSYSTEM::forest;
		case CONTINENT::TRYKER:
		case CONTINENT::TRYKER_ISLAND:
		case CONTINENT::TRYKER_NEWBIE:
		case CONTINENT::R2_LAKES:
			return ECOSYSTEM::lacustre;
		case CONTINENT::ZORAI:
		case CONTINENT::ZORAI_ISLAND:
		case CONTINENT::ZORAI_NEWBIE:
		case CONTINENT::R2_JUNGLE:
			return ECOSYSTEM::jungle;
		case CONTINENT::R2_ROOTS:
		case CONTINENT::BAGNE:
		case CONTINENT::NEXUS:
		case CONTINENT::ROUTE_GOUFFRE:
		case CONTINENT::SOURCES:
		case CONTINENT::TERRE:
			return ECOSYSTEM::primary_root;
		default:
			return ECOSYSTEM::unknown;
		}
	}

	// ecosystem of the place where the bot that gave the mission stands
	ECOSYSTEM::EECosystem giverEcosystem(const CEntityId &giver)
	{
		if (giver == CEntityId::Unknown)
			return ECOSYSTEM::unknown;
		CEntityBase *bot = CEntityBaseManager::getEntityBasePtr(giver);
		if (bot == NULL)
			return ECOSYSTEM::unknown;
		CContinent *continent = CZoneManager::getInstance().getContinent(bot->getState().X, bot->getState().Y);
		if (continent == NULL)
			return ECOSYSTEM::unknown;
		return continentEcosystem((CONTINENT::TContinent)continent->getId());
	}

	// forage skill of a forage step: the ecosystem of the raw material when its sheet has one, else the one of the
	// continent of the bot that gave the mission, else the best forage skill of the character
	SKILLS::ESkills forageSkill(CCharacter &user, const CSheetId &sheet, const CEntityId &giver)
	{
		const CStaticItem *item = CSheets::getForm(sheet);
		SKILLS::ESkills skill = SKILLS::unknown;
		if (item != NULL && item->Mp != NULL)
			skill = ecosystemForageSkill(item->Mp->Ecosystem);
		if (skill == SKILLS::unknown)
			skill = ecosystemForageSkill(giverEcosystem(giver));
		if (skill == SKILLS::unknown)
		{
			static const SKILLS::ESkills all[] = { SKILLS::SHFDAEM, SKILLS::SHFFAEM, SKILLS::SHFLAEM, SKILLS::SHFJAEM, SKILLS::SHFPAEM };
			sint32 best = -1;
			for (uint i = 0; i < sizeofarray(all); i++)
			{
				const sint32 value = user.getSkillBaseValue(all[i]);
				if (value > best)
				{
					best = value;
					skill = all[i];
				}
			}
		}
		return skill;
	}

	bool isFightSkill(SKILLS::ESkills skill)
	{
		if (skill == SKILLS::unknown)
			return false;
		const string &name = SKILLS::toString(skill);
		return name.size() > 1 && name[1] == 'F';
	}

	// fight skill when the one used for the kills is not known: the one of the weapon in the right hand, else bare hands
	SKILLS::ESkills fallbackFightSkill(CCharacter &user)
	{
		CGameItemPtr weapon = user.getRightHandItem();
		if (weapon != NULL)
		{
			const CStaticItem *form = weapon->getStaticForm();
			if (form != NULL && isFightSkill(form->Skill))
				return form->Skill;
		}
		return BarehandCombatSkill;
	}

	// XP of one kill, as CCharacterActions::dispatchXpGain gives it (alone, all of it to one skill)
	double killXp(sint32 deltaLevel, double creatureXpGain)
	{
		const double xp = CStaticSuccessTable::getXPGain(SUCCESS_TABLE_TYPE::FightPhrase, deltaLevel) * creatureXpGain;
		return min(xp, (double)MaxXPGainPerPlayer.get());
	}

	void addGain(vector<CMissionTaskXp::CGain> &gains, SKILLS::ESkills skill, double xp)
	{
		if (skill == SKILLS::unknown || xp <= 0.0)
			return;
		for (uint i = 0; i < gains.size(); i++)
		{
			if (gains[i].Skill == skill)
			{
				gains[i].Xp += xp;
				return;
			}
		}
		CMissionTaskXp::CGain gain;
		gain.Skill = skill;
		gain.Xp = xp;
		gains.push_back(gain);
	}
}

//----------------------------------------------------------------------------
void CMissionKillRecord::add(const CEntityId &killer, SKILLS::ESkills skill, uint16 level, float xpGain)
{
	if (Kills.size() < MaxRecordedKills)
	{
		CKill kill;
		kill.Level = level;
		kill.XpGain = xpGain;
		Kills.push_back(kill);
	}
	if (skill == SKILLS::unknown)
		return;
	for (uint i = 0; i < Skills.size(); i++)
	{
		if (Skills[i].Killer == killer && Skills[i].Skill == skill)
		{
			if (Skills[i].Count < 65535)
				Skills[i].Count++;
			return;
		}
	}
	CSkillCount count;
	count.Killer = killer;
	count.Skill = skill;
	count.Count = 1;
	Skills.push_back(count);
}

//----------------------------------------------------------------------------
SKILLS::ESkills CMissionKillRecord::getSkill(const CEntityId &killer) const
{
	SKILLS::ESkills best = SKILLS::unknown;
	uint16 bestCount = 0;
	for (uint i = 0; i < Skills.size(); i++)
	{
		if (Skills[i].Killer == killer && Skills[i].Count > bestCount)
		{
			best = Skills[i].Skill;
			bestCount = Skills[i].Count;
		}
	}
	return best;
}

//----------------------------------------------------------------------------
void CMissionTaskXp::compute(CCharacter &user, const vector<CMissionTaskWork> &work, const CEntityId &giver, const CMissionKillRecord *record, vector<CGain> &gains, bool *guessed)
{
	gains.clear();
	if (guessed != NULL)
		*guessed = false;
	const float factor = MissionXpFactor.get();
	if (factor <= 0.0f || work.empty())
		return;

	PROGRESSIONPVE::CCharacterProgressionPVE *progression = PROGRESSIONPVE::CCharacterProgressionPVE::getInstance();

	// fight skill of the kills and of the loots
	SKILLS::ESkills fightSkill = SKILLS::unknown;
	uint killsAsked = 0;
	for (uint i = 0; i < work.size(); i++)
	{
		switch (work[i].Kind)
		{
		case CMissionTaskWork::Forage:
		{
			// per extraction: table(skill - quality) * SkillProgressionFactor * ForageExtractionXPFactor (a source
			// prospected by the forager himself, of an average quality, so a bonus factor of 1)
			const SKILLS::ESkills skill = forageSkill(user, work[i].Sheet, giver);
			// a forager only extracts up to about 10 above his skill: an item of a higher quality cannot be foraged by him
			// (he buys or trades it), so it gives no forage XP
			const sint32 delta = user.getSkillBaseValue(skill) - (sint32)work[i].Quality;
			if (delta < -ForageMaxQualityAboveSkill)
				break;
			const double xp = progression->previewSimpleActionXp(&user, delta, skill, ForageExtractionXPFactor.get(), SUCCESS_TABLE_TYPE::ForageExtract);
			addGain(gains, skill, xp * ForageExtractionsPerItem * work[i].Quantity);
			break;
		}
		case CMissionTaskWork::Craft:
		{
			// per craft: table(skill - quality) * SkillProgressionFactor * (number of raw materials of the plan / NBMeanCraftRawMaterials)
			const CStaticItem *item = CSheets::getForm(work[i].Sheet);
			if (item == NULL || item->CraftPlan == CSheetId::Unknown)
				break;
			const CStaticBrick *plan = CSheets::getSBrickForm(item->CraftPlan);
			if (plan == NULL || plan->Faber == NULL || plan->getSkill(0) == SKILLS::unknown)
				break;
			uint32 nbMps = 0;
			for (uint mp = 0; mp < plan->Faber->NeededMps.size(); mp++)
				nbMps += plan->Faber->NeededMps[mp].Quantity;
			const SKILLS::ESkills skill = plan->getSkill(0);
			const sint32 delta = user.getSkillBaseValue(skill) - (sint32)work[i].Quality;
			const float mpFactor = NBMeanCraftRawMaterials.get() > 0 ? float(nbMps) / float(NBMeanCraftRawMaterials.get()) : 1.0f;
			const double xp = progression->previewSimpleActionXp(&user, delta, skill, mpFactor, SUCCESS_TABLE_TYPE::Craft);
			addGain(gains, skill, xp * CraftsPerItem * work[i].Quantity);
			break;
		}
		case CMissionTaskWork::Kill:
			killsAsked += work[i].Quantity;
			break;
		case CMissionTaskWork::Loot:
			break;
		}
	}

	bool hasLoot = false;
	for (uint i = 0; i < work.size(); i++)
		if (work[i].Kind == CMissionTaskWork::Loot)
			hasLoot = true;
	if (killsAsked == 0 && !hasLoot)
	{
		for (uint i = 0; i < gains.size(); i++)
			gains[i].Xp *= factor;
		return;
	}

	fightSkill = record != NULL ? record->getSkill(user.getId()) : SKILLS::unknown;
	if (fightSkill == SKILLS::unknown)
		fightSkill = fallbackFightSkill(user);
	const sint32 fightLevel = user.getSkillBaseValue(fightSkill);

	// kills: each kill counted by the mission, at the level of the creature, the others at the skill level (no level difference)
	double killsXp = 0.0;
	uint nbKnown = 0;
	if (record != NULL)
	{
		for (; nbKnown < record->Kills.size() && nbKnown < killsAsked; nbKnown++)
			killsXp += killXp(fightLevel - (sint32)record->Kills[nbKnown].Level, record->Kills[nbKnown].XpGain);
	}
	killsXp += (killsAsked - nbKnown) * killXp(0, DefaultKillXpGain);
	if (guessed != NULL && nbKnown < killsAsked)
		*guessed = true;
	addGain(gains, fightSkill, killsXp);

	// loot: one kill per item asked, at the quality asked
	for (uint i = 0; i < work.size(); i++)
	{
		if (work[i].Kind == CMissionTaskWork::Loot)
			addGain(gains, fightSkill, killXp(fightLevel - (sint32)work[i].Quality, DefaultKillXpGain) * work[i].Quantity);
	}

	for (uint i = 0; i < gains.size(); i++)
		gains[i].Xp *= factor;
}

//----------------------------------------------------------------------------
void CMissionTaskXp::give(CCharacter &user, const CMissionTemplate &templ, const CEntityId &giver, const CMissionKillRecord *record, uint nbEntities)
{
	const vector<CMissionTaskWork> &work = const_cast<CMissionTemplate &>(templ).getTaskWork();
	if (work.empty())
		return;
	vector<CGain> gains;
	compute(user, work, giver, record, gains);

	// shared with the other entities of the mission, as recv_xp does
	const double share = nbEntities > 1 ? 1.0 / double(nbEntities) : 1.0;
	TLogContext_Character_MissionRecvXp logContext(user.getId());
	for (uint i = 0; i < gains.size(); i++)
	{
		const double xp = gains[i].Xp * share;
		if (xp < 0.001)
			continue;
		// the very call of the hand-made actions (forage, craft): bonuses (double xp...) and the message "you gain N xp";
		// a reward past a level goes on to the next ones instead of being lost
		user.addXpToSkillCarryOver(xp, SKILLS::toString(gains[i].Skill));
	}
}

//----------------------------------------------------------------------------
uint32 CMissionTaskXp::estimate(CCharacter &user, CMissionTemplate &templ, const CEntityId &giver, const CMissionKillRecord *record, uint nbEntities, bool *guessed)
{
	if (guessed != NULL)
		*guessed = false;
	const vector<CMissionTaskWork> &work = templ.getTaskWork();
	if (work.empty())
		return 0;
	vector<CGain> gains;
	compute(user, work, giver, record, gains, guessed);

	const double share = nbEntities > 1 ? 1.0 / double(nbEntities) : 1.0;
	double total = 0.0;
	for (uint i = 0; i < gains.size(); i++)
	{
		double totalGain, xpForLevel;
		SKILLS::ESkills usedSkill;
		if (user.previewXpToSkill(gains[i].Xp * share, gains[i].Skill, totalGain, xpForLevel, usedSkill))
			total += totalGain;
	}
	if (total <= 0.0)
		return 0;
	return (uint32)max(1.0, min(1.0e9, floor(total + 0.5)));
}
