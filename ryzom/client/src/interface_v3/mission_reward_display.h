// Classic+: text and items of the rewards of a mission, read from a REWARDS branch of the database
// (SERVER:MISSIONS:x:REWARDS, LOCAL:CHOOSE_MISSIONS:x:REWARDS). Shared by the mission journal, the list of the
// missions an NPC offers and its accept window.

#ifndef CL_MISSION_REWARD_DISPLAY_H
#define CL_MISSION_REWARD_DISPLAY_H

#include "nel/misc/types_nl.h"
#include <string>

struct CMissionRewardDisplay
{
	enum { NbItems = 4 };

	/// "516 dappers, 100 xp, +1 Zorai fame" (no items, empty when there is no money, xp or fame)
	std::string	Text;
	sint32		Sheets[NbItems];
	sint32		Quantities[NbItems];
	sint32		Qualities[NbItems];

	CMissionRewardDisplay();
	/// number of reward items
	uint		getNbItems() const;
	bool		isEmpty() const { return Text.empty() && getNbItems() == 0; }
	/// "+2 items": summary of the items for a single line (empty when there is none)
	std::string	getItemsSummary() const;
};

/// Read the rewards from the branch whose path is rewardsPath (e.g. "SERVER:MISSIONS:3:REWARDS"; no trailing ':').
/// Empty path: no reward.
void getMissionRewardDisplay(const std::string &rewardsPath, CMissionRewardDisplay &out);

/// Name of the type of a mission (MISSION_DESC::TOfferType) as in the offer list, empty for none / unknown
std::string getMissionOfferTypeName(sint32 type);

/// Fill a row of 4 mission item cells (c0..c3 under the widget base, values dbPrefix + k, e.g. "UI:TEMP:MISSION_ITEMS:"):
/// icon, have/need in the bag and quality tooltip. Returns true if any cell is used.
bool setMissionItemsRow(const std::string &base, const std::string &dbPrefix, const sint32 *sheets, const sint32 *needs, const sint32 *qualities);

#endif
