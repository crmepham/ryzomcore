// Classic+ achievements: the manager that loads the definitions, follows the progress of the account (CAccountAchievements) and tells the client.

#include "stdpch.h"
#include "player_manager/achievement_manager.h"
#include "player_manager/character.h"
#include "player_manager/player_manager.h"
#include "player_manager/player_room.h"
#include "creature_manager/creature.h"
#include "game_item_manager/game_item.h"
#include "egs_variables.h"
#include "egs_sheets/egs_sheets.h"
#include "egs_globals.h"
#include "game_share/msg_client_server.h"
#include "game_share/fame.h"
#include "game_share/people.h"
#include "game_share/rm_family.h"
#include "game_share/character_title.h"
#include "nel/misc/path.h"
#include "nel/misc/command.h"
#include "nel/misc/log.h"
#include "nel/misc/file.h"

using namespace std;
using namespace NLMISC;
using namespace NLNET;

extern CGenericXmlMsgHeaderManager	GenericMsgManager;

// the gauges are looked at every 30 s, the changes are sent at most every 2 s
static const TTime GaugePeriodMs = 30000;
static const TTime FlushPeriodMs = 2000;
// money is shown up to this much (the biggest target is far below, and a uint32 holds it)
static const uint64 MaxMoneyProgress = 0xffffffffull;

//-----------------------------------------------------------------------------
CAchievementManager &CAchievementManager::getInstance()
{
	static CAchievementManager instance;
	return instance;
}

//-----------------------------------------------------------------------------
static bool resolveFameFaction(const string &faction, sint32 &index)
{
	const uint i = CStaticFames::getInstance().getFactionIndex(faction);
	if (i == CStaticFames::INVALID_FACTION_INDEX)
		return false;
	index = (sint32)i;
	return true;
}

//-----------------------------------------------------------------------------
// the skill trees by the first letters of their skill codes: SF fight, SM magic, SC craft, SH harvest
static sint skillTreeIndex(const string &prefix)
{
	if (prefix == "SF") return 0;
	if (prefix == "SM") return 1;
	if (prefix == "SC") return 2;
	if (prefix == "SH") return 3;
	return -1;
}

//-----------------------------------------------------------------------------
bool CAchievementManager::load()
{
	_Defs.clear();
	_ByCounter.clear();
	_ByRegion.clear();
	_MetasOf.clear();

	const string file = AchievementsFile.get();
	const string path = file.empty() ? string() : CPath::lookup(file, false, false);
	if (path.empty())
	{
		nlwarning("<CAchievementManager::load> achievements file '%s' not found, achievements are off", file.c_str());
		return false;
	}

	string text;
	{
		CIFile in;
		if (!in.open(path))
		{
			nlwarning("<CAchievementManager::load> cannot open '%s', achievements are off", path.c_str());
			return false;
		}
		text.resize(in.getFileSize());
		if (!text.empty())
			in.serialBuffer((uint8 *)&text[0], (uint)text.size());
	}

	uint skipped = _Defs.parse(text, resolveFameFaction);

	// skill_max: the target is the number of final skills (no child) of the tree
	{
		uint32 finals[4] = { 0, 0, 0, 0 };
		const CStaticSkillsTree *tree = CSheets::getSkillsTreeForm(CSheetId("skills.skill_tree"));
		for (uint s = 0; tree != NULL && s < (uint)SKILLS::NUM_SKILLS && s < tree->SkillsTree.size(); ++s)
		{
			if (!tree->SkillsTree[s].ChildSkills.empty())
				continue;
			const sint p = skillTreeIndex(SKILLS::toString((SKILLS::ESkills)s).substr(0, 2));
			if (p >= 0)
				++finals[p];
		}
		for (uint i = 0; i < _Defs.Achievements.size(); ++i)
		{
			CAchievementDef &def = _Defs.Achievements[i];
			if (def.Kind != AchSkillMax)
				continue;
			const uint32 finalsOfTree = def.Arg == "ALL" ? finals[0] + finals[1] + finals[2] + finals[3] : finals[skillTreeIndex(def.Arg)];
			if (finalsOfTree != 0)
				def.Target = finalsOfTree;
			if (finalsOfTree == 0)
				nlwarning("<CAchievementManager::load> skill_max '%s': no final skill of %s in the skills tree", def.Id.c_str(), def.Arg.c_str());
			else
				nlinfo("Achievements: %s counts the %u final skills of %s", def.Id.c_str(), def.Target, def.Arg.c_str());
		}
	}

	for (uint i = 0; i < _Defs.Achievements.size(); ++i)
	{
		const CAchievementDef &def = _Defs.Achievements[i];
		if (def.Kind == AchCounter)
			_ByCounter.insert(make_pair(def.Arg, i));
		else if (def.Kind == AchHarvestExcellent)
			_ByCounter.insert(make_pair(string(AchCounterExcellentHarvest), i));
		else if (def.Kind == AchCraftQuality)
			_ByCounter.insert(make_pair(string(AchCounterBestCraftQuality), i));
		else if (def.Kind == AchRegion)
			_ByRegion.insert(make_pair(def.Arg, i));
		for (uint j = 0; j < def.Members.size(); ++j)
			_MetasOf.insert(make_pair(def.Members[j], i));
	}

	nlinfo("Achievements: %u categories, %u achievements loaded from '%s' (%u lines skipped)",
		(uint)_Defs.Categories.size(), (uint)_Defs.Achievements.size(), path.c_str(), skipped);
	return true;
}

//-----------------------------------------------------------------------------
// what the gauges read from a character, each computed when first needed
struct CAchievementManager::CGaugeValues
{
	CGaugeValues(CCharacter &c) : Character(c), SkillsDone(false), MaxedDone(false), MoneyDone(false), ApartmentsDone(false)
	{
		for (uint i = 0; i < 4; ++i)
			BestSkill[i] = Maxed[i] = 0;
	}

	CCharacter	&Character;
	bool		SkillsDone;
	sint32		BestSkill[4];	// SF, SM, SC, SH
	bool		MaxedDone;
	uint32		Maxed[4];		// final skills at their max value, SF, SM, SC, SH
	bool		MoneyDone;
	uint64		Money;
	bool		ApartmentsDone;
	uint32		Apartments;

	static sint prefixIndex(const string &prefix) { return skillTreeIndex(prefix); }

	uint32 skill(const string &prefix)
	{
		if (!SkillsDone)
		{
			SkillsDone = true;
			// the skill codes start with the tree (SF fight, SM magic, SC craft, SH harvest)
			for (uint s = 0; s < (uint)SKILLS::NUM_SKILLS; ++s)
			{
				const string &name = SKILLS::toString((SKILLS::ESkills)s);
				if (name.size() < 2)
					continue;
				const sint p = prefixIndex(name.substr(0, 2));
				if (p < 0)
					continue;
				const sint32 level = Character.getSkillBaseValue((SKILLS::ESkills)s);
				if (level > BestSkill[p])
					BestSkill[p] = level;
			}
		}
		const sint p = prefixIndex(prefix);
		return p < 0 ? 0 : (uint32)BestSkill[p];
	}

	uint32 skillsMaxed(const string &prefix)
	{
		if (!MaxedDone)
		{
			MaxedDone = true;
			const CStaticSkillsTree *tree = CSheets::getSkillsTreeForm(CSheetId("skills.skill_tree"));
			for (uint s = 0; tree != NULL && s < (uint)SKILLS::NUM_SKILLS && s < tree->SkillsTree.size(); ++s)
			{
				const CStaticSkillsTree::SSkillData &data = tree->SkillsTree[s];
				if (!data.ChildSkills.empty())
					continue;
				const sint p = prefixIndex(SKILLS::toString((SKILLS::ESkills)s).substr(0, 2));
				if (p >= 0 && Character.getSkillBaseValue((SKILLS::ESkills)s) >= (sint32)data.MaxSkillValue)
					++Maxed[p];
			}
		}
		if (prefix == "ALL") // every final skill of the four trees
			return Maxed[0] + Maxed[1] + Maxed[2] + Maxed[3];
		const sint p = prefixIndex(prefix);
		return p < 0 ? 0 : Maxed[p];
	}

	uint32 money()
	{
		if (!MoneyDone)
		{
			MoneyDone = true;
			Money = Character.getMoney();
		}
		return (uint32)min(Money, MaxMoneyProgress);
	}

	uint32 apartments()
	{
		if (!ApartmentsDone)
		{
			ApartmentsDone = true;
			vector<CBuildingPhysicalPlayer *> buildings;
			Character.getRoomInterface().getBuildings(buildings);
			Apartments = (uint32)buildings.size();
		}
		return Apartments;
	}
};

//-----------------------------------------------------------------------------
static bool isGauge(TAchievementKind kind)
{
	return kind == AchSkill || kind == AchSkillMax || kind == AchFame || kind == AchMoney || kind == AchPlayedHours || kind == AchGuild || kind == AchApartments;
}

//-----------------------------------------------------------------------------
static uint32 counterValue(const CAccountAchievements &ach, const string &name)
{
	map<string, uint32>::const_iterator it = ach.Counters.find(name);
	return it == ach.Counters.end() ? 0 : it->second;
}

//-----------------------------------------------------------------------------
// The achievements belong to the account, not to a character: they are kept in the CAccountAchievements of the
// character's CPlayer (saved in account_<uid>_achievements_pdr). The per-character CCharacterAchievements only has
// the timers and the pending client updates now. NULL if the character has no player (nothing is done then).
static CAccountAchievements *accountOf(const CCharacter &character)
{
	if (!AchievementsEnabled)
		return NULL; // switched off: nothing is counted, unlocked or saved
	CPlayer *player = PlayerManager.getPlayer(PlayerManager.getPlayerId(character.getId()));
	// (a record that was not loaded at login, because the switch was off then, is not touched: it would overwrite the file)
	return (player != NULL && player->getAchievements().Loaded) ? &player->getAchievements() : NULL;
}

//-----------------------------------------------------------------------------
static void addToCounter(uint32 &value, uint32 add)
{
	value = (value > 0xffffffffu - add) ? 0xffffffffu : value + add;
}

//-----------------------------------------------------------------------------
// the progress of an achievement that is not a meta or a manual one, from the character's current state
static uint32 currentValue(CAchievementManager::CGaugeValues &gauge, CCharacter &character, const CAccountAchievements &ach, const CAchievementDef &def)
{
	switch (def.Kind)
	{
	case AchSkill:
		return gauge.skill(def.Arg);
	case AchSkillMax:
		return gauge.skillsMaxed(def.Arg);
	case AchFame:
	{
		const sint32 fame = CFameInterface::getInstance().getFameIndexed(character.getId(), (uint32)def.FameFaction);
		if (fame == NO_FAME || fame <= 0)
			return 0;
		// the display units run from -100 to 100 for the +-6000 of the fame values
		return (uint32)(fame / 6000);
	}
	case AchMoney:
		return gauge.money();
	case AchPlayedHours:
		return character.getPlayedTime() / 3600;
	case AchGuild:
		return character.getGuildId() != 0 ? 1 : 0;
	case AchApartments:
		return gauge.apartments();
	case AchRegion:
		return ach.Regions.find(def.Arg) != ach.Regions.end() ? 1 : 0;
	case AchCounter:
		return counterValue(ach, def.Arg);
	case AchHarvestExcellent:
		return counterValue(ach, AchCounterExcellentHarvest) > 0 ? 1 : 0;
	case AchCraftQuality:
	{
		uint32 quality = 0;
		NLMISC::fromString(def.Arg, quality);
		return counterValue(ach, AchCounterBestCraftQuality) >= quality ? 1 : 0;
	}
	default:
		return 0;
	}
}

//-----------------------------------------------------------------------------
// The state of an achievement for the account. Gauges and manual ones: the best progress saved; counters, regions and
// the yes/no events: from the account counters; metas: the members done by the account.
struct CAccountState
{
	uint32 Progress;	///< capped to the target
	uint32 DoneDate;	///< the date it was unlocked, 0 if not done
	const CAccountAchievementState *Saved;	///< the saved state (who unlocked it), NULL if none
	CAccountState() : Progress(0), DoneDate(0), Saved(NULL) {}
};

static CAccountState accountState(const CAchievementDefs &defs, const CAccountAchievements &acc, uint32 index)
{
	const CAchievementDef &def = defs.Achievements[index];
	CAccountState result;
	uint32 best = 0;
	CAccountAchievements::TStates::const_iterator it = acc.States.find(def.Id);
	if (it != acc.States.end())
	{
		result.Saved = &it->second;
		result.DoneDate = it->second.DoneDate;
		best = it->second.Progress;
	}

	if (result.DoneDate != 0)
	{
		result.Progress = def.Target;
		return result;
	}

	uint64 progress = best;
	switch (def.Kind)
	{
	case AchCounter:
		progress = counterValue(acc, def.Arg);
		break;
	case AchHarvestExcellent:
		progress = counterValue(acc, AchCounterExcellentHarvest) > 0 ? 1 : 0;
		break;
	case AchCraftQuality:
	{
		uint32 quality = 0;
		NLMISC::fromString(def.Arg, quality);
		progress = counterValue(acc, AchCounterBestCraftQuality) >= quality ? 1 : 0;
		break;
	}
	case AchRegion:
		progress = acc.Regions.find(def.Arg) != acc.Regions.end() ? 1 : 0;
		break;
	case AchMeta:
	{
		progress = 0;
		for (uint j = 0; j < def.Members.size(); ++j)
			if (accountState(defs, acc, def.Members[j]).DoneDate != 0)
				++progress;
		break;
	}
	default: // the gauges and the manual ones: the best progress saved
		break;
	}
	result.Progress = (uint32)min<uint64>(progress, def.Target);
	return result;
}

//-----------------------------------------------------------------------------
bool CAchievementManager::setProgress(CCharacter &character, uint32 index, uint32 value, bool announce)
{
	const CAchievementDef &def = _Defs.Achievements[index];
	CCharacterAchievements &ach = character.getAchievements();
	CAccountAchievements *acc = accountOf(character);
	if (acc == NULL)
		return false;

	if (accountState(_Defs, *acc, index).DoneDate != 0)
		return false; // an achievement that is done stays done (it is for the whole account)

	if (value > def.Target)
		value = def.Target;

	// the account's saved progress: a gauge only goes up (this character may be poorer than another one was)
	bool changed = false;
	CAccountAchievements::TStates::iterator it = acc->States.find(def.Id);
	if (it == acc->States.end())
	{
		if (value != 0)
		{
			it = acc->States.insert(make_pair(def.Id, CAccountAchievementState())).first;
			it->second.Progress = value;
			changed = true;
		}
	}
	else
	{
		const bool keepBest = isGauge(def.Kind) || def.Kind == AchManual;
		const uint32 progress = keepBest ? max(it->second.Progress, value) : value;
		if (it->second.Progress != progress)
		{
			it->second.Progress = progress;
			changed = true;
		}
	}

	// done when the account reaches the target
	const bool done = accountState(_Defs, *acc, index).Progress >= def.Target;
	if (!changed && !done)
		return false;
	if (done)
	{
		// the account crossed the target now: saved with the character that did it
		if (it == acc->States.end())
			it = acc->States.insert(make_pair(def.Id, CAccountAchievementState())).first;
		it->second.DoneDate = CTime::getSecondsSince1970();
		it->second.DoneByCharId = character.getId();
		it->second.DoneByName = character.getName().toUtf8();
	}
	acc->Dirty = true;

	// what the client is told: the completions as they were (live or caught up), the other changes quietly
	if (done && announce)
	{
		ach.PendingQuiet.erase(def.Id);
		ach.PendingAnnounce.insert(def.Id);
	}
	else if (ach.PendingAnnounce.find(def.Id) == ach.PendingAnnounce.end())
		ach.PendingQuiet.insert(def.Id);
	if (ach.NextFlush == 0)
		ach.NextFlush = CTime::getLocalTime() + FlushPeriodMs;

	if (done)
	{
		if (def.Title != (uint16)CHARACTER_TITLE::NB_CHARACTER_TITLE)
			character.sendReservedTitleStatus((CHARACTER_TITLE::ECharacterTitle)def.Title, true);

		// the metas that count it
		pair<multimap<uint32, uint32>::const_iterator, multimap<uint32, uint32>::const_iterator> range = _MetasOf.equal_range(index);
		for (multimap<uint32, uint32>::const_iterator m = range.first; m != range.second; ++m)
		{
			setProgress(character, m->second, accountState(_Defs, *acc, m->second).Progress, announce);
		}
	}
	return true;
}

//-----------------------------------------------------------------------------
// evaluates every achievement that reads the state of the character (or only the gauges)
void CAchievementManager::evaluate(CCharacter &character, bool announce, bool gaugesOnly)
{
	const CAccountAchievements *acc = accountOf(character);
	if (acc == NULL)
		return;
	CGaugeValues gauge(character);
	for (uint i = 0; i < _Defs.Achievements.size(); ++i)
	{
		const CAchievementDef &def = _Defs.Achievements[i];
		if (def.Kind == AchMeta || def.Kind == AchManual)
			continue;
		if (gaugesOnly && !isGauge(def.Kind))
			continue;
		setProgress(character, i, currentValue(gauge, character, *acc, def), announce);
	}

	if (gaugesOnly)
		return;

	// the metas, in case the definitions changed since they were last looked at (the members' completions
	// already counted them above); members that are metas are in the file before the ones that count them
	for (uint i = 0; i < _Defs.Achievements.size(); ++i)
	{
		const CAchievementDef &meta = _Defs.Achievements[i];
		if (meta.Kind == AchMeta)
			setProgress(character, i, accountState(_Defs, *acc, i).Progress, announce);
	}
}

//-----------------------------------------------------------------------------
void CAchievementManager::sendList(CCharacter &character) const
{
	if (!AchievementsEnabled)
		return;
	CAchievementListMsg msg;
	for (uint i = 0; i < _Defs.Categories.size(); ++i)
	{
		CAchievementMsg::SCategory cat;
		cat.Id = _Defs.Categories[i].Id;
		cat.Icon = _Defs.Categories[i].Icon;
		msg.Categories.push_back(cat);
	}

	const CAccountAchievements *acc = accountOf(character);
	if (acc == NULL)
		return;
	for (uint i = 0; i < _Defs.Achievements.size(); ++i)
	{
		const CAchievementDef &def = _Defs.Achievements[i];
		if (def.Hidden)
			continue;
		CAchievementMsg::SEntry entry;
		entry.State.Id = def.Id;
		const CAccountState state = accountState(_Defs, *acc, i);
		entry.State.Progress = state.Progress;
		entry.State.DoneDate = state.DoneDate;
			if (state.DoneDate != 0 && state.Saved != NULL)
				entry.State.DoneByName = state.Saved->DoneByName;
		entry.Category = _Defs.Categories[def.Category].Id;
		entry.Icon = def.Icon;
		entry.Target = def.Target;
		entry.Title = def.Title;
		msg.Entries.push_back(entry);
	}

	CMessage msgout("IMPULSION_ID");
	CEntityId id = character.getId();
	msgout.serial(id);
	CBitMemStream bms;
	if (!GenericMsgManager.pushNameToStream("ACHIEVEMENTS:LIST", bms))
	{
		nlwarning("<CAchievementManager::sendList> Msg name ACHIEVEMENTS:LIST not found");
		return;
	}
	bms.serial(msg);
	msgout.serialBufferWithSize((uint8 *)bms.buffer(), bms.length());
	sendMessageViaMirror(NLNET::TServiceId(id.getDynamicId()), msgout);
}

//-----------------------------------------------------------------------------
void CAchievementManager::sendUpdate(CCharacter &character, const set<string> &ids, bool announce) const
{
	if (!AchievementsEnabled)
		return;
	if (ids.empty())
		return;

	CAchievementUpdateMsg msg;
	msg.Announce = announce;
	const CAccountAchievements *acc = accountOf(character);
	if (acc == NULL)
		return;
	for (set<string>::const_iterator it = ids.begin(); it != ids.end(); ++it)
	{
		map<string, uint32>::const_iterator index = _Defs.IndexById.find(*it);
		if (index == _Defs.IndexById.end() || _Defs.Achievements[index->second].Hidden)
			continue;
		CAchievementMsg::SProgress progress;
		progress.Id = *it;
		const CAccountState state = accountState(_Defs, *acc, index->second);
		progress.Progress = state.Progress;
		progress.DoneDate = state.DoneDate;
			if (state.DoneDate != 0 && state.Saved != NULL)
				progress.DoneByName = state.Saved->DoneByName;
		msg.Changed.push_back(progress);
	}
	if (msg.Changed.empty())
		return;

	CMessage msgout("IMPULSION_ID");
	CEntityId id = character.getId();
	msgout.serial(id);
	CBitMemStream bms;
	if (!GenericMsgManager.pushNameToStream("ACHIEVEMENTS:UPDATE", bms))
	{
		nlwarning("<CAchievementManager::sendUpdate> Msg name ACHIEVEMENTS:UPDATE not found");
		return;
	}
	bms.serial(msg);
	msgout.serialBufferWithSize((uint8 *)bms.buffer(), bms.length());
	sendMessageViaMirror(NLNET::TServiceId(id.getDynamicId()), msgout);
}

//-----------------------------------------------------------------------------
void CAchievementManager::flush(CCharacter &character)
{
	if (!AchievementsEnabled)
		return;
	CCharacterAchievements &ach = character.getAchievements();
	ach.NextFlush = 0;
	// the live completions first: the client tells the player about them
	set<string> announce, quiet;
	announce.swap(ach.PendingAnnounce);
	quiet.swap(ach.PendingQuiet);
	sendUpdate(character, announce, true);
	sendUpdate(character, quiet, false);
}

//-----------------------------------------------------------------------------
// the achievement titles that the account has, to tell the client they are available
void CAchievementManager::sendTitles(CCharacter &character) const
{
	if (!AchievementsEnabled)
		return;
	vector<uint16> titles;
	const CAccountAchievements *acc = accountOf(character);
	if (acc == NULL)
		return;
	for (uint i = 0; i < _Defs.Achievements.size(); ++i)
	{
		const CAchievementDef &def = _Defs.Achievements[i];
		if (def.Title == (uint16)CHARACTER_TITLE::NB_CHARACTER_TITLE)
			continue;
		if (accountState(_Defs, *acc, i).DoneDate != 0)
			titles.push_back(def.Title);
	}
	if (!titles.empty())
		character.sendReservedTitlesStatus(titles, true);
}

//-----------------------------------------------------------------------------
void CAchievementManager::onLogin(CCharacter &character)
{
	if (!AchievementsEnabled)
		return;
	CCharacterAchievements &ach = character.getAchievements();
	ach.Started = true;
	ach.PendingAnnounce.clear();
	ach.PendingQuiet.clear();
	ach.NextFlush = 0;
	// spread the first evaluations of the characters that log in together
	ach.NextGauge = CTime::getLocalTime() + GaugePeriodMs + (TTime)(character.getId().getShortId() % 10000);

	CAccountAchievements *acc = accountOf(character);
	if (_Defs.Achievements.empty() || acc == NULL)
		return;

	// the client gets the list as the save has it, then what the character did already is caught up quietly
	// (the client counts those completions in one line)
	sendList(character);

	// the missions done before the counter existed: the save remembers which ones were done, not how often
	uint32 successfulMissions = 0;
	const map<TAIAlias, TMissionHistory> &histories = character.getMissionHistories();
	for (map<TAIAlias, TMissionHistory>::const_iterator it = histories.begin(); it != histories.end(); ++it)
		if (it->second.Successfull)
			++successfulMissions;
	// (the account counter is raised to what this character did, never lowered)
	if (successfulMissions != 0 && counterValue(*acc, AchCounterMissions) < successfulMissions)
	{
		acc->Counters[AchCounterMissions] = successfulMissions;
		acc->Dirty = true;
	}

	evaluate(character, false, false);
	// the titles of the achievements that were done already are available from the start
	sendTitles(character);
}

//-----------------------------------------------------------------------------
void CAchievementManager::characterTick(CCharacter &character)
{
	if (!AchievementsEnabled)
		return;
	CCharacterAchievements &ach = character.getAchievements();
	if (!ach.Started || _Defs.Achievements.empty())
		return;

	const TTime now = CTime::getLocalTime();
	if (now >= ach.NextGauge)
	{
		ach.NextGauge = now + GaugePeriodMs;
		evaluate(character, true, true);
	}
	if (ach.NextFlush != 0 && now >= ach.NextFlush)
		flush(character);
}

//-----------------------------------------------------------------------------
// the achievements that read a counter or a region, after it changed
void CAchievementManager::updateDependents(CCharacter &character, const multimap<string, uint32> &index, const string &name)
{
	const CAccountAchievements *acc = accountOf(character);
	if (acc == NULL)
		return;
	CGaugeValues gauge(character);
	pair<multimap<string, uint32>::const_iterator, multimap<string, uint32>::const_iterator> range = index.equal_range(name);
	for (multimap<string, uint32>::const_iterator it = range.first; it != range.second; ++it)
		setProgress(character, it->second, currentValue(gauge, character, *acc, _Defs.Achievements[it->second]), true);
}

//-----------------------------------------------------------------------------
static void addCounter(CCharacter &character, const string &name, uint32 add)
{
	CAccountAchievements *acc = accountOf(character);
	if (acc == NULL)
		return;
	addToCounter(acc->Counters[name], add);
	acc->Dirty = true;
}

//-----------------------------------------------------------------------------
void CAchievementManager::onRegionEntered(CCharacter &character, const string &regionName)
{
	if (!AchievementsEnabled)
		return;
	if (regionName.empty())
		return;
	CAccountAchievements *acc = accountOf(character);
	if (acc == NULL || acc->Regions.find(regionName) != acc->Regions.end())
		return;
	acc->Regions[regionName] = CTime::getSecondsSince1970();
	acc->Dirty = true;
	if (character.getAchievements().Started)
		updateDependents(character, _ByRegion, regionName);
}

//-----------------------------------------------------------------------------
bool CAchievementManager::isBoss(const CCreature &creature)
{
	// the fauna sheet names end with a level code: 1 to 4 the usual levels, 5 the named creatures (Spinah,
	// Dabbin...), 6 a few special ones (counted as neither), 7 the bosses (Raspaketh, Plodekya, Kitin Queen...)
	const string name = creature.getType().toString();
	return name.size() == 15 && name[5] == '7';
}

//-----------------------------------------------------------------------------
bool CAchievementManager::isNamed(const CCreature &creature)
{
	const string name = creature.getType().toString();
	return name.size() == 15 && name[5] == '5';
}

//-----------------------------------------------------------------------------
string CAchievementManager::getFamily(const CCreature &creature)
{
	if (creature.getForm() == NULL)
		return string();

	// the classification that the game already gives to each race (the encyclopedia and skill mods use it)
	const EGSPD::CPeople::TPeople race = creature.getForm()->getRace();
	using EGSPD::CClassificationType;
	static const struct { CClassificationType::TClassificationType Type; const char *Family; } families[] =
	{
		// flying kitins are also kitins: they come first
		{ CClassificationType::TypeFlyingKitin, "flying_kitin" },
		{ CClassificationType::TypeKitin, "kitin" },
		{ CClassificationType::TypeLandKitin, "kitin" },
		{ CClassificationType::TypeBird, "bird" },
		{ CClassificationType::TypeDog, "canine" },
		{ CClassificationType::TypeShellfish, "crustacean" },
		{ CClassificationType::TypeHorse, "equine" },
		{ CClassificationType::TypeFish, "fish" },
		{ CClassificationType::TypeGreatRyzomian, "large_ryzomian" },
		{ CClassificationType::TypePachyderm, "pachyderm" },
		{ CClassificationType::TypeRunner, "runner" },
		{ CClassificationType::TypeRyzomian, "ryzomian" },
	};
	for (uint i = 0; i < sizeof(families) / sizeof(families[0]); ++i)
		if (EGSPD::testClassificationType(race, families[i].Type))
			return families[i].Family;
	return string();
}

//-----------------------------------------------------------------------------
void CAchievementManager::onKill(CCharacter &character, const CCreature &creature)
{
	if (!AchievementsEnabled)
		return;
	vector<string> names;
	names.push_back(AchCounterKills);
	if (isBoss(creature))
		names.push_back(AchCounterKillsBoss);
	// each named creature and boss once: kill_<sheet>, for the "defeat every one of a region" achievements
	if (isBoss(creature) || isNamed(creature))
	{
		string sheet = toLowerAscii(creature.getType().toString());
		sheet = sheet.substr(0, sheet.find('.'));
		names.push_back(string(AchCounterKillPrefix) + sheet);
	}
	const string family = getFamily(creature);
	if (!family.empty())
		names.push_back("kills_family_" + family);
	// the four mainland npc bosses, one per nation (not their helpers or copies: the sheet names are exact)
	static const struct { const char *Sheet; const char *Counter; } npcBosses[] =
	{
		{ "boss_mainland_fyros_aen.creature", "npcboss_aen" },
		{ "boss_mainland_matis_sirgio.creature", "npcboss_sirgio" },
		{ "boss_mainland_tryker_lixie.creature", "npcboss_lixie" },
		{ "boss_mainland_zorai_pei.creature", "npcboss_pei" },
	};
	const string sheet = toLowerAscii(creature.getType().toString());
	for (uint i = 0; i < sizeof(npcBosses) / sizeof(npcBosses[0]); ++i)
		if (sheet == npcBosses[i].Sheet)
			names.push_back(npcBosses[i].Counter);

	for (uint i = 0; i < names.size(); ++i)
	{
		addCounter(character, names[i], 1);
		if (character.getAchievements().Started)
			updateDependents(character, _ByCounter, names[i]);
	}
}

//-----------------------------------------------------------------------------
void CAchievementManager::onHarvest(CCharacter &character, bool excellent, const string &supremeNode, const NLMISC::CSheetId &material)
{
	if (!AchievementsEnabled)
		return;
	if (accountOf(character) == NULL)
		return;
	addCounter(character, AchCounterDigs, 1);
	if (character.getAchievements().Started)
		updateDependents(character, _ByCounter, AchCounterDigs);

	// the class of a raw material comes from its stat energy (RM_CLASS_TYPE, 51 and more is excellent or supreme)
	if (excellent)
	{
		CAccountAchievements *acc = accountOf(character);
		uint32 &flag = acc->Counters[AchCounterExcellentHarvest];
		if (flag == 0)
		{
			flag = 1;
			acc->Dirty = true;
			if (character.getAchievements().Started)
				updateDependents(character, _ByCounter, AchCounterExcellentHarvest);
		}
	}

	// a supreme node: the counter supreme_<type>_<family> is 1 once that material was harvested there
	// (the family is the 4 digits after the 'm' of the raw material sheet, e.g. m0565dxacb01.sitem -> m0565, Irin Oil)
	const string sheet = material.toString();
	if (!supremeNode.empty() && sheet.size() > 5 && sheet[0] == 'm')
	{
		const string name = string(AchCounterSupremePrefix) + supremeNode + "_" + sheet.substr(0, 5);
		CAccountAchievements *acc = accountOf(character);
		uint32 &flag = acc->Counters[name];
		if (flag == 0)
		{
			flag = 1;
			acc->Dirty = true;
			if (character.getAchievements().Started)
				updateDependents(character, _ByCounter, name);
		}
	}
}

//-----------------------------------------------------------------------------
void CAchievementManager::onCraft(CCharacter &character, uint32 quality, uint32 nbItems)
{
	if (!AchievementsEnabled)
		return;
	CAccountAchievements *acc = accountOf(character);
	if (acc == NULL)
		return;
	addCounter(character, AchCounterCrafts, nbItems);
	uint32 &best = acc->Counters[AchCounterBestCraftQuality];
	const bool better = quality > best;
	if (better)
	{
		best = quality;
		acc->Dirty = true;
	}
	if (character.getAchievements().Started)
	{
		updateDependents(character, _ByCounter, AchCounterCrafts);
		if (better)
			updateDependents(character, _ByCounter, AchCounterBestCraftQuality);
	}
}

//-----------------------------------------------------------------------------
void CAchievementManager::onMissionDone(CCharacter &character)
{
	if (!AchievementsEnabled)
		return;
	addCounter(character, AchCounterMissions, 1);
	if (character.getAchievements().Started)
		updateDependents(character, _ByCounter, AchCounterMissions);
}

//-----------------------------------------------------------------------------
bool CAchievementManager::isAchievementTitle(uint16 title)
{
	return title >= (uint16)CHARACTER_TITLE::Title00000 && title < (uint16)CHARACTER_TITLE::WIND;
}

//-----------------------------------------------------------------------------
bool CAchievementManager::hasTitle(const CCharacter &character, uint16 title) const
{
	const CAccountAchievements *acc = accountOf(character);
	if (acc == NULL)
		return false;
	for (uint i = 0; i < _Defs.Achievements.size(); ++i)
	{
		const CAchievementDef &def = _Defs.Achievements[i];
		if (def.Title == title && accountState(_Defs, *acc, i).DoneDate != 0)
			return true;
	}
	return false;
}

//-----------------------------------------------------------------------------
void CAchievementManager::printState(const CCharacter &character, CLog &log) const
{
	const CAccountAchievements *acc = accountOf(character);
	if (acc == NULL)
	{
		log.displayNL("%s has no player: its account achievements are not available", character.getId().toString().c_str());
		return;
	}
	log.displayNL("Achievements of the account of %s: %u definitions; the account saved %u states, %u counters, %u regions",
		character.getId().toString().c_str(), (uint)_Defs.Achievements.size(), (uint)acc->States.size(),
		(uint)acc->Counters.size(), (uint)acc->Regions.size());

	uint done = 0;
	for (uint c = 0; c < _Defs.Categories.size(); ++c)
	{
		log.displayNL("category %s", _Defs.Categories[c].Id.c_str());
		for (uint i = 0; i < _Defs.Achievements.size(); ++i)
		{
			const CAchievementDef &def = _Defs.Achievements[i];
			if (def.Category != c)
				continue;
			const CAccountState state = accountState(_Defs, *acc, i);
			string when;
			if (state.DoneDate != 0)
			{
				++done;
				when = " DONE " + timestampToHumanReadable(state.DoneDate);
				if (state.Saved != NULL && !state.Saved->DoneByName.empty())
					when += " by " + state.Saved->DoneByName;
			}
			string title;
			if (def.Title != (uint16)CHARACTER_TITLE::NB_CHARACTER_TITLE)
				title = " title=" + CHARACTER_TITLE::toString((CHARACTER_TITLE::ECharacterTitle)def.Title);
			log.displayNL("  %s %u/%u%s%s", def.Id.c_str(), state.Progress, def.Target, when.c_str(), title.c_str());
		}
	}
	log.displayNL("done: %u of %u", done, (uint)_Defs.Achievements.size());

	// the ones that the save has and the definitions do not (kept for when they come back)
	for (CAccountAchievements::TStates::const_iterator it = acc->States.begin(); it != acc->States.end(); ++it)
		if (_Defs.IndexById.find(it->first) == _Defs.IndexById.end())
			log.displayNL("  unknown id kept: %s %u date %u", it->first.c_str(), it->second.Progress, it->second.DoneDate);

	for (CAccountAchievements::TNamedValues::const_iterator it = acc->Counters.begin(); it != acc->Counters.end(); ++it)
		log.displayNL("counter %s = %u", it->first.c_str(), it->second);
	for (CAccountAchievements::TNamedValues::const_iterator it = acc->Regions.begin(); it != acc->Regions.end(); ++it)
		log.displayNL("region %s entered %s", it->first.c_str(), timestampToHumanReadable(it->second).c_str());
}

//-----------------------------------------------------------------------------
bool CAchievementManager::grant(CCharacter &character, const string &id)
{
	map<string, uint32>::const_iterator it = _Defs.IndexById.find(id);
	if (it == _Defs.IndexById.end())
		return false;
	CAccountAchievements *acc = accountOf(character);
	if (acc == NULL)
	{
		nlwarning("<CAchievementManager::grant> %s has no player, nothing is done", character.getId().toString().c_str());
		return false;
	}
	if (accountState(_Defs, *acc, it->second).DoneDate != 0)
		return true;
	CAccountAchievements::TStates::iterator s = acc->States.find(id);
	// setProgress completes it from the target (the progress of a gauge comes back at its next evaluation)
	if (s != acc->States.end())
		s->second.Progress = 0;
	setProgress(character, it->second, _Defs.Achievements[it->second].Target, true);
	return true;
}

//-----------------------------------------------------------------------------
// the achievement is the account's: one record, so it goes for every character
bool CAchievementManager::revoke(CCharacter &character, const string &id)
{
	map<string, uint32>::const_iterator it = _Defs.IndexById.find(id);
	CAccountAchievements *acc = accountOf(character);
	if (acc == NULL)
	{
		nlwarning("<CAchievementManager::revoke> %s has no player, nothing is done", character.getId().toString().c_str());
		return false;
	}
	const bool had = acc->States.erase(id) > 0;
	if (had)
		acc->Dirty = true;

	if (it == _Defs.IndexById.end())
		return had; // an id that the definitions do not have: dropped from the record
	if (!had)
		return true;

	// tell the client it is not done any more; the title goes if no other done achievement gives it
	CCharacterAchievements &ach = character.getAchievements();
	ach.PendingAnnounce.erase(id);
	ach.PendingQuiet.insert(id);
	ach.NextFlush = CTime::getLocalTime() + FlushPeriodMs;
	const uint16 title = _Defs.Achievements[it->second].Title;
	if (title != (uint16)CHARACTER_TITLE::NB_CHARACTER_TITLE && !hasTitle(character, title))
		character.sendReservedTitleStatus((CHARACTER_TITLE::ECharacterTitle)title, false);
	return true;
}

//-----------------------------------------------------------------------------
void CAchievementManager::setCounter(CCharacter &character, const string &counter, uint32 value)
{
	CAccountAchievements *acc = accountOf(character);
	if (acc == NULL)
	{
		nlwarning("<CAchievementManager::setCounter> %s has no player, nothing is done", character.getId().toString().c_str());
		return;
	}
	acc->Counters[counter] = value;
	acc->Dirty = true;
	if (character.getAchievements().Started)
		updateDependents(character, _ByCounter, counter);
}
