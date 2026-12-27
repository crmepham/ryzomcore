// Classic+: the collectors of the faction spires. At each spire stand a Kami and a Karavan collector (bot chat flag SpireFlag, shop
// categories spire_collector_kami and spire_collector_karavan). A player talks to one and hands in batches of materials for the component of the day;
// the spire gets the batches (CSpireManager::addBatches) and the player gets faction points of that side.
// The collector speaks in the in-scene bubble of the dynamic chat (BOTCHAT:DYNCHAT_OPEN, answered by BOTCHAT:DYNCHAT_SEND) like the Keeper
// of Offerings (caravan_manager.cpp). The answer is checked again completely before anything is taken. The rules are in spire_handin.h.

#ifndef RY_SPIRE_COLLECTOR_H
#define RY_SPIRE_COLLECTOR_H

#include "nel/misc/types_nl.h"
#include "game_share/base_types.h"

#include <map>
#include <vector>

class CCharacter;
class CCreature;

class CSpireCollector
{
public:
	static CSpireCollector &getInstance();

	/// True when the creature is a spire collector (its side is the one of its shop category)
	static bool isCollector(const CCreature &bot);

	/// A player talks to a collector (BOTCHAT:OFFERING_OPEN): refuses with a system message or opens the bubble
	void open(CCharacter &c);

	/// The player answered a bubble (BOTCHAT:DYNCHAT_SEND). True when it was the question of a collector (handled), false when it
	/// belongs to something else.
	bool answer(CCharacter &c, const TDataSetRow &botRow, uint8 choice);

private:
	CSpireCollector() {}

	/// What the collector asked: the terms are the server's, the answer only says which of the offered answers
	struct CAsk
	{
		CAsk() : Spire(-1), Side(0), Day(0), Component(-1), MinQuality(0), BatchSize(0), Many(0), Until(0) {}

		TDataSetRow			Bot;
		int					Spire;
		unsigned			Side;
		unsigned			Day;
		int					Component;
		unsigned			MinQuality;
		unsigned			BatchSize;
		unsigned			Many;		// batches of the answer "Hand in N batches"
		std::vector<uint8>	Answers;	// what each answer offered does (TAnswer)
		uint32				Until;		// second (since 1970) after which the question is no more valid
	};

	std::map<TDataSetRow, CAsk>	_Asks;	// per player

	void handIn(CCharacter &c, const CAsk &asked, unsigned batches);
};

#endif // RY_SPIRE_COLLECTOR_H
