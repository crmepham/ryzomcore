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
extern CVariable<sint32>	SpirePointsPerDay;

CVariable<sint32> SpireMinQuality("egs", "SpireMinQuality", "Classic+: lowest quality of the materials that a spire collector takes", 50, 0, true);
CVariable<sint32> SpireBatchSize("egs", "SpireBatchSize", "Classic+: units of the material of the day in a batch handed in at a spire collector", 50, 0, true);

/// seconds a question stays valid
static const uint32 AskSeconds = 300;

/// what an answer of the bubble does
enum TAnswer { AnswerOne = 0, AnswerMany, AnswerNotNow };

/// What a collector asks of a player now, from the server's own state
struct STerms
{
	STerms() : Spire(-1), Side(SpireSideNone), Day(0), Material(-1), MinQuality(0), BatchSize(1), Allowed(0), Have(0), Units(0) {}

	int			Spire;
	unsigned	Side;
	unsigned	Day;
	int			Material;
	unsigned	MinQuality;
	unsigned	BatchSize;
	unsigned	Allowed;	// batches that the daily limit still allows
	unsigned	Have;		// batches that the bag holds
	uint64		Units;		// units of the material in the bag that count
};

//-----------------------------------------------------------------------------
CSpireCollector &CSpireCollector::getInstance()
{
	static CSpireCollector instance;
	return instance;
}

//-----------------------------------------------------------------------------
/// The side of a collector: the one of its shop category
static unsigned collectorSide(const CCreature &bot)
{
	const vector<uint32> &categories = bot.getBotChatCategory();
	for (uint i = 0; i < categories.size(); ++i)
	{
		if (categories[i] >= CShopTypeManager::getCategoryName().size())
			continue;
		const string &name = CShopTypeManager::getCategoryName()[categories[i]];
		if (name == "spire_collector_kami")
			return SpireSideKami;
		if (name == "spire_collector_karavan")
			return SpireSideKaravan;
	}
	return SpireSideNone;
}

//-----------------------------------------------------------------------------
bool CSpireCollector::isCollector(const CCreature &bot)
{
	return (bot.getBotChatProgram() & (1 << BOTCHATTYPE::SpireFlag)) != 0 && collectorSide(bot) != SpireSideNone;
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
		if (form == NULL || form->Family != ITEMFAMILY::RAW_MATERIAL)
			continue;
		stacks.push_back(SPIRE_HANDIN::SStack(slot, item->getStackSize(), item->quality(), item->getSheetId().toString()));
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

static void setItem(STRING_MANAGER::TParam &param, int material)
{
	param.Type = STRING_MANAGER::item;
	param.SheetId = CSheetId(SPIRE_HANDIN::materialSheetName((unsigned)material));
}

static sint32 asInt(uint64 n)
{
	return (sint32)min<uint64>(n, 0x7fffffff);
}

//-----------------------------------------------------------------------------
/// What the collector asks of this player now. Tells the player why when it asks nothing (spires off, spire not open, other side,
/// limit reached).
static bool spireTerms(CCharacter &c, const CCreature &bot, STerms &t)
{
	if (!SpireActive.get() || !CSpireManager::getInstance().loaded())
	{
		sendMessage(c, "SPIRE_COLLECTOR_NOT_ACTIVE");
		return false;
	}
	t.Side = collectorSide(bot);
	t.Spire = collectorSpire(bot);
	if (t.Side == SpireSideNone || t.Spire < 0)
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

	// a member of the other side is refused; a neutral player may serve either
	const PVP_CLAN::TPVPClan cult = c.getAllegiance().first;
	if (cult == (t.Side == SpireSideKami ? PVP_CLAN::Karavan : PVP_CLAN::Kami))
	{
		sendMessage(c, "SPIRE_COLLECTOR_OTHER_SIDE");
		return false;
	}

	t.Day = SPIRE_HANDIN::dayOf((unsigned)CTime::getSecondsSince1970());
	const unsigned earned = SPIRE_HANDIN::pointsToday(c.getSpireHandInDay(), c.getSpireHandInPoints(), t.Day);
	t.Allowed = SPIRE_HANDIN::batchesAllowed(earned, SpirePointsPerBatch.get(), SpirePointsPerDay.get());
	if (t.Allowed == 0)
	{
		TVectorParamCheck params(1);
		setInt(params[0], asInt(earned));
		sendMessage(c, "SPIRE_COLLECTOR_LIMIT", params);
		return false;
	}

	t.Material = SPIRE_HANDIN::materialOfDay(t.Day, SPIRE_HANDIN::landIndex(CSpireStore::def(t.Spire).Land));
	if (t.Material < 0)
	{
		sendMessage(c, "SPIRE_COLLECTOR_NO_SPIRE");
		return false;
	}
	t.MinQuality = (unsigned)max(SpireMinQuality.get(), (sint32)0);
	t.BatchSize = (unsigned)max(SpireBatchSize.get(), (sint32)1);
	vector<SPIRE_HANDIN::SStack> stacks;
	bagStacks(c, stacks);
	t.Units = SPIRE_HANDIN::unitsOf(stacks, t.Material, t.MinQuality);
	t.Have = SPIRE_HANDIN::batchesIn(stacks, t.Material, t.MinQuality, t.BatchSize);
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
	STerms t;
	if (!spireTerms(c, *bot, t))
	{
		c.endBotChat();
		return;
	}

	const CSpireStore &store = CSpireManager::getInstance().store();
	const unsigned most = min(t.Have, t.Allowed);
	CAsk ask;
	ask.Bot = bot->getEntityRowId();
	ask.Spire = t.Spire;
	ask.Side = t.Side;
	ask.Day = t.Day;
	ask.Material = t.Material;
	ask.MinQuality = t.MinQuality;
	ask.BatchSize = t.BatchSize;
	ask.Many = most;
	if (most >= 1)
		ask.Answers.push_back(AnswerOne);
	if (most > 1)
		ask.Answers.push_back(AnswerMany);
	ask.Answers.push_back(AnswerNotNow);
	ask.Until = now + AskSeconds;

	// what the collector says: the material, the minimum quality, the batch, both totals and the goal or the owner, what the player can
	// still hand in today and what the bag holds (or lacks of one batch)
	const unsigned owner = store.isOnline(t.Spire) ? store.owner(t.Spire) : (unsigned)SpireSideNone;
	TVectorParamCheck say(10);
	setItem(say[0], t.Material);
	setInt(say[1], asInt(t.MinQuality));
	setInt(say[2], asInt(t.BatchSize));
	setInt(say[3], asInt(store.kami(t.Spire)));
	setInt(say[4], asInt(store.karavan(t.Spire)));
	setInt(say[5], asInt(CSpireStore::goal(t.Spire, CSpireManager::settings())));
	setInt(say[6], asInt(owner));
	setInt(say[7], asInt(t.Allowed));
	setInt(say[8], asInt(t.Have));
	setInt(say[9], t.Have >= 1 ? 0 : asInt(t.BatchSize - min<uint64>(t.Units, t.BatchSize)));

	const TDataSetRow userRow = c.getEntityRowId();
	vector<uint32> dynStrings;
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

	CMirrorPropValue<TYPE_NAME_STRING_ID> nameId(TheDataset, bot->getEntityRowId(), DSPropertyNAME_STRING_ID);
	uint32 name = nameId;
	TDataSetIndex index = bot->getEntityRowId().getCompressedIndex();

	NLNET::CMessage msgout("IMPULSION_ID");
	CEntityId id = c.getId();
	msgout.serial(id);
	CBitMemStream bms;
	if (!GenericMsgManager.pushNameToStream("BOTCHAT:DYNCHAT_OPEN", bms))
	{
		nlwarning("<CSpireCollector::open> Msg name BOTCHAT:DYNCHAT_OPEN not found");
		c.endBotChat();
		return;
	}
	bms.serial(index);
	bms.serial(name);
	bms.serialCont(dynStrings);
	msgout.serialBufferWithSize((uint8*)bms.buffer(), bms.length());
	NLNET::CUnifiedNetwork::getInstance()->send(NLNET::TServiceId(id.getDynamicId()), msgout);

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
	handIn(c, asked, asked.Answers[choice] == AnswerOne ? 1 : asked.Many);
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
	if (bot->getEntityRowId() != asked.Bot || !spireTerms(c, *bot, t))
	{
		c.endBotChat();
		return;
	}
	// the day, the material or the rules changed while the player thought: ask again
	if (t.Spire != asked.Spire || t.Side != asked.Side || t.Day != asked.Day || t.Material != asked.Material
		|| t.MinQuality != asked.MinQuality || t.BatchSize != asked.BatchSize || batches == 0 || batches > t.Allowed)
	{
		open(c);
		return;
	}

	vector<SPIRE_HANDIN::SStack> stacks;
	bagStacks(c, stacks);
	vector<SPIRE_HANDIN::SPick> picks;
	const uint64 units = (uint64)batches * t.BatchSize;
	if (!SPIRE_HANDIN::chooseStacks(stacks, t.Material, t.MinQuality, units, picks))
	{
		TVectorParamCheck params(3);
		setItem(params[0], t.Material);
		setInt(params[1], asInt(t.MinQuality));
		setInt(params[2], asInt(units - min<uint64>(units, SPIRE_HANDIN::unitsOf(stacks, t.Material, t.MinQuality))));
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

	const unsigned points = batches * (unsigned)SpirePointsPerBatch.get();
	const PVP_CLAN::TPVPClan clan = t.Side == SpireSideKami ? PVP_CLAN::Kami : PVP_CLAN::Karavan;
	uint32 day = c.getSpireHandInDay(), earned = c.getSpireHandInPoints();
	SPIRE_HANDIN::addPointsToday(day, earned, t.Day, points);
	c.setSpireHandIn(day, earned);
	c.gainFactionPoint(clan, points);
	c.sendFactionPointGainMessage(clan, points);
	nlinfo("<CSpireCollector> %s hands in %u batches (%u units of material %d) at %s for %s: %u points", c.getId().toString().c_str(), batches,
		(unsigned)units, t.Material, CSpireStore::def(t.Spire).Name, CSpireStore::sideName(t.Side), points);

	TVectorParamCheck done(4);
	setInt(done[0], asInt(batches));
	setInt(done[1], SPIRE_HANDIN::pluralForm(batches));
	done[2].Type = STRING_MANAGER::faction;
	done[2].Enum = PVP_CLAN::getFactionIndex(clan);
	setInt(done[3], asInt(c.getFactionPoint(clan)));
	sendMessage(c, "SPIRE_HANDIN_DONE", done);

	if (result == SpireCameOnline || result == SpireOwnerChanged)
	{
		const bool kami = CSpireManager::getInstance().store().owner(t.Spire) == SpireSideKami;
		if (result == SpireCameOnline)
			sendMessage(c, kami ? "SPIRE_HANDIN_ONLINE_KAMI" : "SPIRE_HANDIN_ONLINE_KARAVAN");
		else
			sendMessage(c, kami ? "SPIRE_HANDIN_OWNER_KAMI" : "SPIRE_HANDIN_OWNER_KARAVAN");
	}
	c.endBotChat();
}
