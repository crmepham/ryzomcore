// Classic+: the collectors of the faction spires. See spire_collector.h.

#include "stdpch.h"

#include <algorithm>

#include "nel/misc/time_nl.h"
#include "nel/misc/variable.h"
#include "nel/net/message.h"
#include "nel/net/unified_network.h"
#include "game_share/bot_chat_types.h"
#include "game_share/generic_xml_msg_mngr.h"

#include "player_manager/character.h"
#include "player_manager/player_manager.h"
#include "creature_manager/creature.h"
#include "game_item_manager/game_item.h"
#include "game_item_manager/player_inventory.h"
#include "shop_type/shop_type_manager.h"
#include "egs_sheets/egs_sheets.h"
#include "zone_manager.h"
#include "egs_variables.h"
#include "spire_manager.h"
#include "spire_handin.h"
#include "spire_collector.h"

using namespace std;
using namespace NLMISC;
using namespace NLNET;

extern CGenericXmlMsgHeaderManager	GenericMsgManager;
// defined in spire_manager.cpp
extern CVariable<bool>		SpireActive;
extern CVariable<sint32>	SpirePointsPerBatch;

CVariable<sint32> SpireMinQuality("egs", "SpireMinQuality", "Classic+: lowest quality of the materials that a spire collector takes", 50, 0, true);
CVariable<sint32> SpireBatchSize("egs", "SpireBatchSize", "Classic+: units of materials for the component of the day in a batch handed in at a spire collector", 50, 0, true);

/// seconds a question stays valid
static const uint32 AskSeconds = 300;

/// what an answer of the bubble does
enum TAnswer { AnswerOne = 0, AnswerMany, AnswerNotNow, AnswerForKami, AnswerForKaravan };

/// The bit of a side in the sides of a collector
static unsigned sideBit(unsigned side)
{
	return 1u << side;
}

/// What a collector asks of a player now, from the server's own state
struct STerms
{
	STerms() : Spire(-1), Side(SpireSideNone), Day(0), BatchSize(1), Allowed(0), Have(0), Units(0) {}

	int			Spire;
	unsigned	Side;
	unsigned	Day;
	SPIRE_HANDIN::SAsk	Ask;
	unsigned	BatchSize;
	unsigned	Allowed;	// batches that the daily limit still allows
	unsigned	Have;		// batches that the bag holds
	uint64		Units;		// units in the bag that fit
};

//-----------------------------------------------------------------------------
CSpireCollector &CSpireCollector::getInstance()
{
	static CSpireCollector instance;
	return instance;
}

//-----------------------------------------------------------------------------
/// The sides that a collector serves (sideBit of each): the ones of its shop categories, both for the collector of a spire
static unsigned collectorSides(const CCreature &bot)
{
	unsigned sides = 0;
	const vector<uint32> &categories = bot.getBotChatCategory();
	for (uint i = 0; i < categories.size(); ++i)
	{
		if (categories[i] >= CShopTypeManager::getCategoryName().size())
			continue;
		const string &name = CShopTypeManager::getCategoryName()[categories[i]];
		if (name == "spire_collector_kami")
			sides |= sideBit(SpireSideKami);
		else if (name == "spire_collector_karavan")
			sides |= sideBit(SpireSideKaravan);
	}
	return sides;
}

//-----------------------------------------------------------------------------
bool CSpireCollector::isCollector(const CCreature &bot)
{
	return (bot.getBotChatProgram() & (1 << BOTCHATTYPE::SpireFlag)) != 0 && collectorSides(bot) != 0;
}

//-----------------------------------------------------------------------------
/// The side that a player serves at a collector: the one of his allegiance, none for a neutral player (who chooses)
static unsigned sideOfPlayer(CCharacter &c)
{
	const PVP_CLAN::TPVPClan cult = c.getAllegiance().first;
	if (cult == PVP_CLAN::Kami)
		return SpireSideKami;
	if (cult == PVP_CLAN::Karavan)
		return SpireSideKaravan;
	return SpireSideNone;
}

//-----------------------------------------------------------------------------
/// The spire of a collector: the one of the region it stands in (region_imperialdunes: spire_imperialdunes), -1 if none
static int collectorSpire(const CCreature &bot)
{
	const CRegion *region = NULL;
	if (!CZoneManager::getInstance().getRegion(bot.getState().X, bot.getState().Y, &region) || region == NULL)
		return -1;
	static const string prefix = "region_";
	const string &name = region->getName();
	if (name.compare(0, prefix.size(), prefix) != 0)
		return -1;
	return CSpireStore::find(name.substr(prefix.size()));
}

//-----------------------------------------------------------------------------
/// The lands where the materials of an ecosystem are found, for SStack::Lands
static unsigned landsOf(ECOSYSTEM::EECosystem ecosystem)
{
	const char *land = "";
	switch (ecosystem)
	{
		case ECOSYSTEM::common_ecosystem:	return SPIRE_HANDIN::allLands();
		case ECOSYSTEM::desert:				land = "fyros"; break;
		case ECOSYSTEM::forest:				land = "matis"; break;
		case ECOSYSTEM::lacustre:			land = "tryker"; break;
		case ECOSYSTEM::jungle:				land = "zorai"; break;
		case ECOSYSTEM::primary_root:		land = "roots"; break;
		default:							break;
	}
	return SPIRE_HANDIN::landBit(SPIRE_HANDIN::landIndex(land));
}

//-----------------------------------------------------------------------------
/// The stacks of the bag that may be used up (raw materials only; not the ones in use, locked or being dyed)
static void bagStacks(CCharacter &c, vector<SPIRE_HANDIN::SStack> &stacks)
{
	CInventoryPtr bag = c.getInventory(INVENTORIES::bag);
	if (bag == NULL)
		return;
	for (uint slot = 0; slot < bag->getSlotCount(); ++slot)
	{
		CGameItemPtr item = bag->getItem(slot);
		if (item == NULL || !CCharacter::isFreeToConsume(item))
			continue;
		const CStaticItem *form = item->getStaticForm();
		if (form == NULL || form->Family != ITEMFAMILY::RAW_MATERIAL || form->Mp == NULL)
			continue;
		// not the generic materials (system_mp), which make everything
		const string sheet = item->getSheetId().toString();
		if (sheet.size() < 2 || sheet[0] != 'm' || sheet[1] < '0' || sheet[1] > '9')
			continue;
		unsigned components = 0;
		for (uint i = 0; i < form->Mp->MpFaberParameters.size(); ++i)
			if (form->Mp->MpFaberParameters[i].MpFaberType < RM_FABER_TYPE::Unknown)
				components |= 1u << (uint)form->Mp->MpFaberParameters[i].MpFaberType;
		stacks.push_back(SPIRE_HANDIN::SStack(slot, item->getStackSize(), item->quality(), components, landsOf(form->Mp->Ecosystem),
			(unsigned)RM_CLASS_TYPE::getItemClass(form->Mp->StatEnergy)));
	}
}

//-----------------------------------------------------------------------------
static void sendMessage(CCharacter &c, const char *msg, const TVectorParamCheck &params = TVectorParamCheck())
{
	CCharacter::sendDynamicSystemMessage(c.getEntityRowId(), msg, params);
}

static void setInt(STRING_MANAGER::TParam &param, sint32 value)
{
	param.Type = STRING_MANAGER::integer;
	param.Int = value;
}

/// The name of a component, a text of its own inside the text
static void setComponent(STRING_MANAGER::TParam &param, const TDataSetRow &userRow, int component)
{
	TVectorParamCheck number(1);
	setInt(number[0], component);
	param.Type = STRING_MANAGER::dyn_string_id;
	param.StringId = STRING_MANAGER::sendStringToClient(userRow, "SPIRE_COMPONENT", number);
}

static sint32 asInt(uint64 n)
{
	return (sint32)min<uint64>(n, 0x7fffffff);
}

//-----------------------------------------------------------------------------
/// The spire of the collector, when the spires are on and it can be raised or stands. Tells the player why when not (spires off, spire
/// not open); sets t.Spire.
static bool spireOpen(CCharacter &c, const CCreature &bot, STerms &t)
{
	if (!SpireActive.get() || !CSpireManager::getInstance().loaded())
	{
		sendMessage(c, "SPIRE_COLLECTOR_NOT_ACTIVE");
		return false;
	}
	t.Spire = collectorSpire(bot);
	if (collectorSides(bot) == 0 || t.Spire < 0)
	{
		nlwarning("<CSpireCollector> the collector %s is not in the region of a spire", bot.getId().toString().c_str());
		sendMessage(c, "SPIRE_COLLECTOR_NO_SPIRE");
		return false;
	}
	const CSpireStore &store = CSpireManager::getInstance().store();
	if (!store.isOnline(t.Spire) && !store.isOpen(t.Spire, CSpireManager::settings()))
	{
		sendMessage(c, "SPIRE_COLLECTOR_NOT_OPEN");
		return false;
	}
	return true;
}

//-----------------------------------------------------------------------------
/// What the collector asks of this player for this side now. Tells the player why when it asks nothing (spires off, spire not open, other
/// side, limit reached). The side is the one he chose or his own: a member of a side never serves the other, a neutral player either.
static bool spireTerms(CCharacter &c, const CCreature &bot, unsigned side, STerms &t)
{
	if (!spireOpen(c, bot, t))
		return false;
	const unsigned own = sideOfPlayer(c);
	if (side == SpireSideNone || (collectorSides(bot) & sideBit(side)) == 0 || (own != SpireSideNone && own != side))
	{
		sendMessage(c, "SPIRE_COLLECTOR_OTHER_SIDE");
		return false;
	}
	t.Side = side;
	const CSpireStore &store = CSpireManager::getInstance().store();

	t.Day = SPIRE_HANDIN::dayOf((unsigned)CTime::getSecondsSince1970());
	t.Allowed = CSpireManager::getInstance().batchesLeft(c, t.Side, t.Day);
	if (t.Allowed == 0)
	{
		TVectorParamCheck params(1);
		setInt(params[0], asInt(store.handInPoints(PlayerManager.getPlayerId(c.getId()), t.Day)));
		sendMessage(c, "SPIRE_COLLECTOR_LIMIT", params);
		return false;
	}

	const int land = SPIRE_HANDIN::landIndex(CSpireStore::def(t.Spire).Land);
	t.Ask = SPIRE_HANDIN::SAsk(SPIRE_HANDIN::componentOfDay(t.Day, land), land, (unsigned)max(SpireMinQuality.get(), (sint32)0));
	if (t.Ask.Component < 0)
	{
		sendMessage(c, "SPIRE_COLLECTOR_NO_SPIRE");
		return false;
	}
	t.BatchSize = (unsigned)max(SpireBatchSize.get(), (sint32)1);
	vector<SPIRE_HANDIN::SStack> stacks;
	bagStacks(c, stacks);
	t.Units = SPIRE_HANDIN::unitsOf(stacks, t.Ask);
	t.Have = SPIRE_HANDIN::batchesIn(stacks, t.Ask, t.BatchSize);
	return true;
}

//-----------------------------------------------------------------------------
/// Shows the bubble of a collector to a player: the text and the answers (dynamic strings), through BOTCHAT:DYNCHAT_OPEN
static bool sendBubble(CCharacter &c, CCreature &bot, vector<uint32> dynStrings)
{
	CMirrorPropValue<TYPE_NAME_STRING_ID> nameId(TheDataset, bot.getEntityRowId(), DSPropertyNAME_STRING_ID);
	uint32 name = nameId;
	TDataSetIndex index = bot.getEntityRowId().getCompressedIndex();

	NLNET::CMessage msgout("IMPULSION_ID");
	CEntityId id = c.getId();
	msgout.serial(id);
	CBitMemStream bms;
	if (!GenericMsgManager.pushNameToStream("BOTCHAT:DYNCHAT_OPEN", bms))
	{
		nlwarning("<CSpireCollector::open> Msg name BOTCHAT:DYNCHAT_OPEN not found");
		return false;
	}
	bms.serial(index);
	bms.serial(name);
	bms.serialCont(dynStrings);
	msgout.serialBufferWithSize((uint8*)bms.buffer(), bms.length());
	NLNET::CUnifiedNetwork::getInstance()->send(NLNET::TServiceId(id.getDynamicId()), msgout);
	return true;
}

//-----------------------------------------------------------------------------
void CSpireCollector::open(CCharacter &c)
{
	// old questions go when a new one is asked
	const uint32 now = CTime::getSecondsSince1970();
	for (map<TDataSetRow, CAsk>::iterator it = _Asks.begin(); it != _Asks.end();)
	{
		if (it->second.Until < now)
			_Asks.erase(it++);
		else
			++it;
	}
	_Asks.erase(c.getEntityRowId());

	CCreature *bot = c.isDead() ? NULL : c.startBotChat(BOTCHATTYPE::SpireFlag);
	if (bot == NULL)
		return;
	// a member of a side serves it; a neutral player chooses when the collector serves both
	unsigned side = sideOfPlayer(c);
	if (side == SpireSideNone)
	{
		const unsigned sides = collectorSides(*bot);
		if (sides == sideBit(SpireSideKami))
			side = SpireSideKami;
		else if (sides == sideBit(SpireSideKaravan))
			side = SpireSideKaravan;
	}
	show(c, *bot, side);
}

//-----------------------------------------------------------------------------
void CSpireCollector::show(CCharacter &c, CCreature &bot, unsigned side)
{
	const uint32 now = CTime::getSecondsSince1970();
	const TDataSetRow userRow = c.getEntityRowId();
	STerms t;
	CAsk ask;
	ask.Bot = bot.getEntityRowId();
	ask.Until = now + AskSeconds;
	vector<uint32> dynStrings;

	if (side == SpireSideNone)
	{
		// for whom? (the collector serves both sides, the spire must be there for either)
		if (collectorSides(bot) != (sideBit(SpireSideKami) | sideBit(SpireSideKaravan)) || !spireOpen(c, bot, t))
		{
			c.endBotChat();
			return;
		}
		ask.Spire = t.Spire;
		ask.Answers.push_back(AnswerForKami);
		ask.Answers.push_back(AnswerForKaravan);
		ask.Answers.push_back(AnswerNotNow);
		dynStrings.push_back(STRING_MANAGER::sendStringToClient(userRow, "SPIRE_COLLECTOR_CHOOSE", TVectorParamCheck()));
		dynStrings.push_back(STRING_MANAGER::sendStringToClient(userRow, "SPIRE_COLLECTOR_FOR_KAMI", TVectorParamCheck()));
		dynStrings.push_back(STRING_MANAGER::sendStringToClient(userRow, "SPIRE_COLLECTOR_FOR_KARAVAN", TVectorParamCheck()));
		dynStrings.push_back(STRING_MANAGER::sendStringToClient(userRow, "SPIRE_COLLECTOR_ANSWER_NOT_NOW", TVectorParamCheck()));
		if (!sendBubble(c, bot, dynStrings))
		{
			c.endBotChat();
			return;
		}
		_Asks[userRow] = ask;
		return;
	}

	if (!spireTerms(c, bot, side, t))
	{
		c.endBotChat();
		return;
	}

	const CSpireStore &store = CSpireManager::getInstance().store();
	const unsigned most = min(t.Have, t.Allowed);
	ask.Spire = t.Spire;
	ask.Side = t.Side;
	ask.Day = t.Day;
	ask.Component = t.Ask.Component;
	ask.MinQuality = t.Ask.MinQuality;
	ask.BatchSize = t.BatchSize;
	ask.Many = most;
	if (most >= 1)
		ask.Answers.push_back(AnswerOne);
	if (most > 1)
		ask.Answers.push_back(AnswerMany);
	ask.Answers.push_back(AnswerNotNow);

	// what the collector says: the component, the minimum quality, the batch, both totals and the goal or the owner, what the player can
	// still hand in today and what the bag holds (or lacks of one batch)
	const unsigned owner = store.isOnline(t.Spire) ? store.owner(t.Spire) : (unsigned)SpireSideNone;
	TVectorParamCheck say(12);
	setComponent(say[0], userRow, t.Ask.Component);
	setInt(say[1], asInt(t.Ask.MinQuality));
	setInt(say[2], asInt(t.BatchSize));
	setInt(say[3], asInt(store.kami(t.Spire)));
	setInt(say[4], asInt(store.karavan(t.Spire)));
	setInt(say[5], asInt(CSpireStore::goal(t.Spire, CSpireManager::settings())));
	setInt(say[6], asInt(owner));
	setInt(say[7], asInt(t.Allowed));
	setInt(say[8], asInt(t.Have));
	setInt(say[9], t.Have >= 1 ? 0 : asInt(t.BatchSize - min<uint64>(t.Units, t.BatchSize)));
	// the percent that the links add to a batch of the collector's side (0 while the spire is being built)
	setInt(say[10], asInt(store.linkStrength(t.Spire, t.Side, CSpireManager::settings())));
	// the batches that the collector's side still has to bring to raise the spire
	const uint64 goal = CSpireStore::goal(t.Spire, CSpireManager::settings());
	const uint64 brought = t.Side == SpireSideKami ? store.kami(t.Spire) : store.karavan(t.Spire);
	setInt(say[11], asInt(goal - min(goal, brought)));

	dynStrings.push_back(STRING_MANAGER::sendStringToClient(userRow, t.Side == SpireSideKami ? "SPIRE_COLLECTOR_SAY_KAMI" : "SPIRE_COLLECTOR_SAY_KARAVAN", say));
	for (uint i = 0; i < ask.Answers.size(); ++i)
	{
		if (ask.Answers[i] == AnswerOne)
			dynStrings.push_back(STRING_MANAGER::sendStringToClient(userRow, "SPIRE_COLLECTOR_ANSWER_ONE", TVectorParamCheck()));
		else if (ask.Answers[i] == AnswerMany)
		{
			TVectorParamCheck params(2);
			setInt(params[0], asInt(most));
			setInt(params[1], SPIRE_HANDIN::pluralForm(most));
			dynStrings.push_back(STRING_MANAGER::sendStringToClient(userRow, "SPIRE_COLLECTOR_ANSWER_MANY", params));
		}
		else
			dynStrings.push_back(STRING_MANAGER::sendStringToClient(userRow, "SPIRE_COLLECTOR_ANSWER_NOT_NOW", TVectorParamCheck()));
	}
	if (!sendBubble(c, bot, dynStrings))
	{
		c.endBotChat();
		return;
	}
	_Asks[userRow] = ask;
}

//-----------------------------------------------------------------------------
bool CSpireCollector::answer(CCharacter &c, const TDataSetRow &botRow, uint8 choice)
{
	map<TDataSetRow, CAsk>::iterator it = _Asks.find(c.getEntityRowId());
	if (it == _Asks.end() || it->second.Bot != botRow)
		return false;
	// the question is used up by the answer
	const CAsk asked = it->second;
	_Asks.erase(it);

	if (choice >= asked.Answers.size() || asked.Answers[choice] == AnswerNotNow || CTime::getSecondsSince1970() > asked.Until)
	{
		c.endBotChat();
		return true;
	}
	const uint8 what = asked.Answers[choice];
	if (what == AnswerForKami || what == AnswerForKaravan)
	{
		// the choice of a side: near the collector, and one that is still the target; the terms of the side are checked in show()
		CCreature *bot = c.isDead() ? NULL : c.startBotChat(BOTCHATTYPE::SpireFlag);
		if (bot == NULL)
			return true;
		if (bot->getEntityRowId() != asked.Bot)
		{
			c.endBotChat();
			return true;
		}
		show(c, *bot, what == AnswerForKami ? SpireSideKami : SpireSideKaravan);
		return true;
	}
	handIn(c, asked, what == AnswerOne ? 1 : asked.Many);
	return true;
}

//-----------------------------------------------------------------------------
void CSpireCollector::handIn(CCharacter &c, const CAsk &asked, unsigned batches)
{
	// near a collector, and one that is still the target
	CCreature *bot = c.isDead() ? NULL : c.startBotChat(BOTCHATTYPE::SpireFlag);
	if (bot == NULL)
		return;
	STerms t;
	if (bot->getEntityRowId() != asked.Bot || !spireTerms(c, *bot, asked.Side, t))
	{
		c.endBotChat();
		return;
	}
	// the day, the component or the rules changed while the player thought: ask again
	if (t.Spire != asked.Spire || t.Day != asked.Day || t.Ask.Component != asked.Component
		|| t.Ask.MinQuality != asked.MinQuality || t.BatchSize != asked.BatchSize || batches == 0 || batches > t.Allowed)
	{
		show(c, *bot, asked.Side);
		return;
	}

	vector<SPIRE_HANDIN::SStack> stacks;
	bagStacks(c, stacks);
	vector<SPIRE_HANDIN::SPick> picks;
	const uint64 units = (uint64)batches * t.BatchSize;
	if (!SPIRE_HANDIN::chooseStacks(stacks, t.Ask, units, picks))
	{
		TVectorParamCheck params(3);
		setComponent(params[0], c.getEntityRowId(), t.Ask.Component);
		setInt(params[1], asInt(t.Ask.MinQuality));
		setInt(params[2], asInt(units - min<uint64>(units, SPIRE_HANDIN::unitsOf(stacks, t.Ask))));
		sendMessage(c, "SPIRE_HANDIN_MISSING", params);
		c.endBotChat();
		return;
	}

	// everything is checked: the spire takes the batches, and only then do the materials go and the points come
	string why;
	const TSpireResult result = CSpireManager::getInstance().addBatches(t.Spire, t.Side, batches, why);
	if (result == SpireRefused)
	{
		nlinfo("<CSpireCollector> %s: the spire %s refuses %u batches: %s", c.getId().toString().c_str(), CSpireStore::def(t.Spire).Name, batches, why.c_str());
		sendMessage(c, "SPIRE_HANDIN_REFUSED");
		c.endBotChat();
		return;
	}
	for (uint i = 0; i < picks.size(); ++i)
		c.destroyItem(INVENTORIES::bag, picks[i].Slot, picks[i].Quantity, false);

	// the real batches (not the link bonus) go to the Spires tab of the Hall of Fame
	CSpireManager::getInstance().recordContribution(c, t.Spire, t.Side, batches);

	const unsigned points = batches * (unsigned)SpirePointsPerBatch.get();
	const PVP_CLAN::TPVPClan clan = t.Side == SpireSideKami ? PVP_CLAN::Kami : PVP_CLAN::Karavan;
	CSpireManager::getInstance().store().addHandInPoints(PlayerManager.getPlayerId(c.getId()), t.Day, points);
	c.gainFactionPoint(clan, points);
	c.sendFactionPointGainMessage(clan, points);
	nlinfo("<CSpireCollector> %s hands in %u batches (%u units for component %s) at %s for %s: %u points", c.getId().toString().c_str(), batches,
		(unsigned)units, RM_FABER_TYPE::toString((RM_FABER_TYPE::TRMFType)t.Ask.Component).c_str(), CSpireStore::def(t.Spire).Name, CSpireStore::sideName(t.Side), points);

	TVectorParamCheck done(4);
	setInt(done[0], asInt(batches));
	setInt(done[1], SPIRE_HANDIN::pluralForm(batches));
	done[2].Type = STRING_MANAGER::faction;
	done[2].Enum = PVP_CLAN::getFactionIndex(clan);
	setInt(done[3], asInt(c.getFactionPoint(clan)));
	sendMessage(c, "SPIRE_HANDIN_DONE", done);

	if (result == SpireCameOnline || result == SpireOwnerChanged)
	{
		// the owner changes in a hand-in only when a takeover takes no time (SpireTakeoverHours is 0)
		const bool kami = CSpireManager::getInstance().store().owner(t.Spire) == SpireSideKami;
		if (result == SpireCameOnline)
			sendMessage(c, kami ? "SPIRE_HANDIN_ONLINE_KAMI" : "SPIRE_HANDIN_ONLINE_KARAVAN");
		else
			sendMessage(c, kami ? "SPIRE_HANDIN_OWNER_KAMI" : "SPIRE_HANDIN_OWNER_KARAVAN");
	}
	else if (result == SpireTakeoverStarted || result == SpireTakeoverStopped)
	{
		// started: the side that leads is the one that will take it (not the owner); stopped: the owner keeps it
		const unsigned owner = CSpireManager::getInstance().store().owner(t.Spire);
		const bool kami = (result == SpireTakeoverStarted ? CSpireStore::otherSide(owner) : owner) == SpireSideKami;
		if (result == SpireTakeoverStarted)
		{
			const SSpireSettings set = CSpireManager::settings();
			TVectorParamCheck params(2);
			setInt(params[0], asInt((unsigned)set.TakeoverHours));
			setInt(params[1], asInt((unsigned)set.TakeoverStop));
			sendMessage(c, kami ? "SPIRE_HANDIN_TAKEOVER_STARTED_KAMI" : "SPIRE_HANDIN_TAKEOVER_STARTED_KARAVAN", params);
		}
		else
			sendMessage(c, kami ? "SPIRE_HANDIN_TAKEOVER_STOPPED_KAMI" : "SPIRE_HANDIN_TAKEOVER_STOPPED_KARAVAN");
	}
	c.endBotChat();
}
