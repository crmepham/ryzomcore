// Classic+: the spire bonus on the characters. See spire_bonus.h for the rules.
// A member of Kami or Karavan gets one effect (the totem effects of the old PvP spires) per bonus its side owns. Every few seconds the
// server compares the effects of each online character with the ones it should have, and removes or adds only the difference.
// That covers login, joining or leaving a side, a change of owner or of a setting, a trained stat, and effects lost by a death.
// Effects are kept out of the character file: the characteristic modifier and the speed modifier are not saved with a character, and
// the scores derived from a modifier are worked out again at every tick, so nothing stays after a logout.

#include "stdpch.h"

#include "nel/misc/command.h"
#include "nel/misc/time_nl.h"
#include "nel/misc/variable.h"
#include "game_share/effect_families.h"
#include "game_share/characteristics.h"

#include "egs_globals.h"
#include "spire_manager.h"
#include "spire_bonus.h"
#include "entity_manager/entity_manager.h"
#include "player_manager/player_manager.h"
#include "player_manager/player.h"
#include "player_manager/character.h"
#include "pvp_manager/pvp_faction_reward_manager/totem_effect.h"

using namespace std;
using namespace NLMISC;

// the settings are in spire_manager.cpp
extern CVariable<bool> SpireActive;
extern CVariable<sint32> SpireBonus;

// seconds between two passes over the online characters (a change of owner or of a setting is handled at once)
static const TTime PassIntervalMs = 5000;
// the time over which a pass after a change is spread
static const TTime ChangePassMs = 1000;

//-----------------------------------------------------------------------------
// the percent now: 0 while the spires are off
static int bonusPercent()
{
	if (IsRingShard || !SpireActive.get())
		return 0;
	return CSpireBonus::sanePercent(SpireBonus.get());
}

//-----------------------------------------------------------------------------
unsigned spireSideOf(const CCharacter &c)
{
	if (c.isMemberOfFaction(PVP_CLAN::Kami))
		return SpireSideKami;
	if (c.isMemberOfFaction(PVP_CLAN::Karavan))
		return SpireSideKaravan;
	return SpireSideNone;
}

//-----------------------------------------------------------------------------
// the characteristic that a stat bonus raises (as in CTotemCharacEffect)
static CHARACTERISTICS::TCharacteristics characteristicOf(const string &bonus)
{
	using namespace CHARACTERISTICS;
	if (bonus == "TotemStatsHP") return constitution;
	if (bonus == "TotemRegenHP") return metabolism;
	if (bonus == "TotemStatsSap") return intelligence;
	if (bonus == "TotemRegenSap") return wisdom;
	if (bonus == "TotemStatsSta") return strength;
	if (bonus == "TotemRegenSta") return well_balanced;
	if (bonus == "TotemStatsFoc") return dexterity;
	if (bonus == "TotemRegenFoc") return will;
	return Unknown;
}

//-----------------------------------------------------------------------------
// the value of the characteristic itself (Base, trained): never the current one, which has the modifiers in it, or the bonus would feed itself
static int ownValue(CCharacter &c, const string &bonus)
{
	const CHARACTERISTICS::TCharacteristics ch = characteristicOf(bonus);
	if ((uint)ch >= (uint)CHARACTERISTICS::NUM_CHARACTERISTICS)
		return 0;
	return max((sint32)0, c.getCharacteristics()._PhysicalCharacteristics[ch].Base);
}

//-----------------------------------------------------------------------------
static CSpireBonus::TBonuses wantedFor(CCharacter &c)
{
	CCharacter *p = &c;
	return CSpireBonus::wanted(CSpireManager::getInstance().store(), spireSideOf(c), bonusPercent(), [p](const string &bonus) { return ownValue(*p, bonus); });
}

//-----------------------------------------------------------------------------
static bool isSpireEffect(const CSEffect &e)
{
	return e.getFamily() >= EFFECT_FAMILIES::BeginTotemEffects && e.getFamily() <= EFFECT_FAMILIES::EndTotemEffects;
}

// The spire effects a character has: by name, and the second effects of a family that has several (they are all taken away)
static CSpireBonus::TBonuses currentOf(CCharacter &c, map<string, CSEffectPtr> &byName, vector<CSEffectPtr> &extra)
{
	CSpireBonus::TBonuses actual;
	const vector<CSEffectPtr> effects = c.getSEffects();
	for (size_t i = 0; i < effects.size(); ++i)
	{
		if (effects[i] == NULL || !isSpireEffect(*effects[i]))
			continue;
		const string name = EFFECT_FAMILIES::toString(effects[i]->getFamily());
		if (byName.find(name) != byName.end())
		{
			extra.push_back(effects[i]);
			continue;
		}
		byName[name] = effects[i];
		actual[name] = effects[i]->getParamValue();
	}
	return actual;
}

//-----------------------------------------------------------------------------
static void addBonus(CCharacter &c, const string &name, int value)
{
	const EFFECT_FAMILIES::TEffectFamily family = EFFECT_FAMILIES::toEffectFamily(name);
	if (family < EFFECT_FAMILIES::BeginTotemEffects || family > EFFECT_FAMILIES::EndTotemEffects)
		return;
	const TDataSetRow row = c.getEntityRowId();
	// the stats and the speed change the character itself, the others are read by the code that uses them
	const bool changesCharacter = CSpireBonus::isStat(name) || family == EFFECT_FAMILIES::TotemMiscMov;
	CTotemEffect *effect = changesCharacter ? new CTotemCharacEffect(row, row, family, value) : new CTotemEffect(row, row, family, value);
	effect->noEndMessages();
	// the effect is held by a smart pointer: the character keeps it, or it goes when it is refused
	CSEffectPtr ptr(effect);
	if (!c.addSabrinaEffect(ptr))
	{
		// refused: the timer of the effect would still apply its value on the next tick, with nobody to take it away
		ptr->isRemoved(true);
		ptr->stopEffect();
	}
}

//-----------------------------------------------------------------------------
// the characteristic of a stat slot (the first eight bonuses of spire_defs.h: StatsHP, Sap, Sta, Foc, RegenHP, Sap, Sta, Foc)
static int ownValueOfSlot(CCharacter &c, int slot)
{
	using namespace CHARACTERISTICS;
	static const TCharacteristics characteristics[CSpireBonus::NbStatSlots] = { constitution, intelligence, strength, dexterity, metabolism, wisdom, well_balanced, will };
	if (slot < 0 || slot >= (int)CSpireBonus::NbStatSlots)
		return 0;
	return max((sint32)0, c.getCharacteristics()._PhysicalCharacteristics[characteristics[slot]].Base);
}

//-----------------------------------------------------------------------------
// The slow part: works out the differences with strings, and changes the effects
static void changeEffects(CCharacter &c)
{
	const CSpireBonus::TBonuses wanted = wantedFor(c);
	map<string, CSEffectPtr> byName;
	vector<CSEffectPtr> extra;
	const CSpireBonus::TBonuses actual = currentOf(c, byName, extra);
	CSpireBonus::TBonuses toRemove, toAdd;
	CSpireBonus::changes(wanted, actual, toRemove, toAdd);
	if (toRemove.empty() && toAdd.empty() && extra.empty())
		return;

	// without waking an effect of the same family that sleeps: a value is never changed in place, it is removed and added again
	for (size_t i = 0; i < extra.size(); ++i)
		c.removeSabrinaEffect(extra[i], false);
	bool resistanceChanged = false;
	for (CSpireBonus::TBonuses::const_iterator it = toRemove.begin(); it != toRemove.end(); ++it)
	{
		c.removeSabrinaEffect(byName[it->first], false);
		resistanceChanged = resistanceChanged || it->first == "TotemCombatRes";
	}
	// the effect works out the resistance while it is still active when it is removed: do it again now that it has gone
	if (resistanceChanged)
		c.updateMagicProtectionAndResistance();
	for (CSpireBonus::TBonuses::const_iterator it = toAdd.begin(); it != toAdd.end(); ++it)
		addBonus(c, it->first, it->second);
	nldebug("<CSpireBonus> %s: %u removed, %u added", c.getId().toString().c_str(), (unsigned)(toRemove.size() + extra.size()), (unsigned)toAdd.size());
}

//-----------------------------------------------------------------------------
// counts: the spires of the character's side by slot of their bonus. Nothing is built when the character has what it should: the effects
// are compared with the wanted values slot by slot.
static void refreshWith(CCharacter &c, const int counts[CSpireBonus::NbSlots], int percent)
{
	// a dead character has lost its effects and gets them again once alive; an invulnerable one refuses every effect
	if (c.isDead() || c.invulnerableMode())
		return;

	int wanted[CSpireBonus::NbSlots];
	CCharacter *p = &c;
	CSpireBonus::wantedSlots(counts, percent, [p](int slot) { return ownValueOfSlot(*p, slot); }, wanted);

	int actual[CSpireBonus::NbSlots];
	for (int k = 0; k < (int)CSpireBonus::NbSlots; ++k)
		actual[k] = -1;
	bool odd = false;	// an effect that is not in the table, or two of one family: the slow part sorts it out
	const vector<CSEffectPtr> &effects = c.getSEffects();
	for (size_t i = 0; i < effects.size(); ++i)
	{
		if (effects[i] == NULL || !isSpireEffect(*effects[i]))
			continue;
		const int slot = (int)effects[i]->getFamily() - (int)EFFECT_FAMILIES::BeginTotemEffects;
		if (slot < 0 || slot >= (int)CSpireBonus::NbSlots || actual[slot] != -1)
		{
			odd = true;
			break;
		}
		actual[slot] = (int)effects[i]->getParamValue();
	}
	if (!odd && CSpireBonus::sameSlots(wanted, actual))
		return;
	changeEffects(c);
}

//-----------------------------------------------------------------------------
void spireBonusRefresh(CCharacter &c)
{
	int counts[CSpireBonus::NbSlots];
	CSpireBonus::ownedCounts(CSpireManager::getInstance().store(), spireSideOf(c), counts);
	refreshWith(c, counts, bonusPercent());
}

//-----------------------------------------------------------------------------
// The pass over the online characters is spread over its duration (a slice of the characters at each update), so that it never costs
// one update much. It starts every few seconds, and again within a second when an owner, an online state or the percent changed.
namespace
{
	struct SPass
	{
		SPass() : Running(false), Next(0), Start(0), Duration(0), OwnersRevision(0), Percent(-1), LastRevision(0), LastPercent(-1), NextPassAt(0) {}

		bool				Running;
		vector<CEntityId>	Ids;
		size_t				Next;
		TTime				Start, Duration;
		unsigned			OwnersRevision;
		int					Percent;
		int					Counts[3][CSpireBonus::NbSlots];	// by side
		unsigned			LastRevision;
		int					LastPercent;
		TTime				NextPassAt;
	};
}

static void startPass(SPass &pass, const CSpireStore &store, int percent, TTime now, TTime duration)
{
	pass.Ids.clear();
	for (CPlayerManager::TMapPlayers::const_iterator it = PlayerManager.getPlayers().begin(); it != PlayerManager.getPlayers().end(); ++it)
	{
		if ((*it).second.Player == 0)
			continue;
		CCharacter *c = (*it).second.Player->getActiveCharacter();
		if (c && c->getEnterFlag())
			pass.Ids.push_back(c->getId());
	}
	pass.Running = !pass.Ids.empty();
	pass.Next = 0;
	pass.Start = now;
	pass.Duration = duration;
	pass.OwnersRevision = store.ownersRevision();
	pass.Percent = percent;
	for (unsigned side = 0; side < 3; ++side)
		CSpireBonus::ownedCounts(store, side, pass.Counts[side]);
	pass.LastRevision = pass.OwnersRevision;
	pass.LastPercent = percent;
	pass.NextPassAt = now + PassIntervalMs;
}

//-----------------------------------------------------------------------------
void spireBonusTickUpdate()
{
	if (IsRingShard)
		return;
	static SPass pass;
	const CSpireStore &store = CSpireManager::getInstance().store();
	const int percent = bonusPercent();
	const TTime now = CTime::getLocalTime();
	if (pass.Running && (store.ownersRevision() != pass.OwnersRevision || percent != pass.Percent))
		startPass(pass, store, percent, now, ChangePassMs);	// the owners changed in the middle of a pass: again, quickly
	else if (!pass.Running)
	{
		if (store.ownersRevision() != pass.LastRevision || percent != pass.LastPercent)
			startPass(pass, store, percent, now, ChangePassMs);
		else if (now >= pass.NextPassAt)
			startPass(pass, store, percent, now, PassIntervalMs);
		else
			return;
	}
	if (!pass.Running)
		return;

	// how far the pass should be by now
	const TTime elapsed = now - pass.Start;
	const size_t total = pass.Ids.size();
	const size_t target = elapsed >= pass.Duration ? total : min(total, (size_t)((double)total * (double)elapsed / (double)pass.Duration) + 1);
	while (pass.Next < target)
	{
		CCharacter *c = PlayerManager.getChar(pass.Ids[pass.Next++]);
		if (c && c->getEnterFlag() && TheDataset.isAccessible(c->getEntityRowId()))
			refreshWith(*c, pass.Counts[spireSideOf(*c)], pass.Percent);
	}
	if (pass.Next >= total)
	{
		pass.Running = false;
		pass.Ids.clear();
	}
}

//-----------------------------------------------------------------------------
static string listOf(const CSpireBonus::TBonuses &b)
{
	string s;
	for (CSpireBonus::TBonuses::const_iterator it = b.begin(); it != b.end(); ++it)
		s += string(s.empty() ? "" : ", ") + it->first + " " + toString(it->second);
	return s.empty() ? "nothing" : s;
}

NLMISC_COMMAND(spireBonuses, "Classic+: show the spire bonuses a player should have and the spire effects it has now", "<player eid or name>")
{
	if (args.size() != 1)
		return false;
	CCharacter *c = PlayerManager.getCharacterByName(args[0]);
	if (c == NULL)
	{
		const CEntityId eid(args[0]);
		if (eid != CEntityId::Unknown)
			c = PlayerManager.getChar(eid);
	}
	if (c == NULL || !c->getEnterFlag())
	{
		log.displayNL("Spires: no player in the game with that eid or name ('%s')", args[0].c_str());
		return true;
	}
	map<string, CSEffectPtr> byName;
	vector<CSEffectPtr> extra;
	log.displayNL("Spires: %s (%s) is a member of %s, bonus %d percent (spires %s)", c->getName().toString().c_str(), c->getId().toString().c_str(),
		CSpireStore::sideName(spireSideOf(*c)), bonusPercent(), SpireActive.get() ? "active" : "NOT active");
	log.displayNL("  should have: %s", listOf(wantedFor(*c)).c_str());
	log.displayNL("  has: %s%s", listOf(currentOf(*c, byName, extra)).c_str(), extra.empty() ? "" : " (and some more of the same families)");
	if (c->isDead() || c->invulnerableMode())
		log.displayNL("  not refreshed while dead or invulnerable");
	return true;
}
