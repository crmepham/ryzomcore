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

#ifndef RY_TELEPORTER_MANAGER_H
#define RY_TELEPORTER_MANAGER_H

#include "nel/misc/sheet_id.h"
#include "nel/misc/entity_id.h"
#include "game_share/pvp_clan.h"
#include <map>

class CCharacter;
class CCreature;
class CStaticItem;

/**
 * Teleporters. A destination is identified by the sheet of its teleport ticket. A character buys a ticket
 * once at the altar of the destination (an altar sells it through its trade page) and keeps it for good:
 * every use of the ticket teleports the character and costs the price of the ticket.
 * The manager keeps the faction rule of each altar (the rule of its ticket) and tells the client which
 * destinations the character owns (TELEPORTER:LIST).
 */
class CTeleporterManager
{
public:
	static CTeleporterManager & getInstance();

	/// register the altar that sells the ticket of a destination (called when the altar gets its bot description)
	/// (the faction rule of the altar is kept: clan restriction, optional "for neutral", optional fame faction and minimum)
	void registerAltar(const NLMISC::CSheetId & ticket, const NLMISC::CEntityId & altarId, uint32 alias, sint32 x, sint32 y,
		PVP_CLAN::TPVPClan clanRestriction, bool forNeutral, sint32 fameFaction, sint32 fameValue);
	/// forget the altar of a destination (if it is this very altar)
	void unregisterAltar(const NLMISC::CSheetId & ticket, const NLMISC::CEntityId & altarId);

	/// send the destinations whose ticket the character owns and may use (TELEPORTER:LIST).
	/// currentTicket is the ticket just bought (the client plays the acquisition tune), Unknown otherwise.
	void sendList(CCharacter & character, const NLMISC::CSheetId & currentTicket = NLMISC::CSheetId::Unknown) const;
	/// same, without a current ticket
	void sendKnown(CCharacter & character) const;

	/// the character uses a teleport ticket of its bag: start the teleport cast (or teleport at once if it is dead).
	/// The ticket is not consumed, the price is spent at the end of the cast.
	void useTicket(CCharacter & character, const CStaticItem & form);

	/// what a use of the ticket costs: with several tickets in the bag one is consumed and nothing is charged,
	/// with the last one it stays and its price is charged.
	/// Return false (with a message when the money is short) if the character cannot pay: no ticket in the bag, or the last one and too few dappers.
	bool canPayUse(CCharacter & character, const CStaticItem & form) const;
	/// Classic+: the dappers a use of the last ticket costs the character (the sheet price lowered by its fame with the faction of the ticket)
	uint32 usePrice(CCharacter & character, const CStaticItem & form) const;
	/// pay a use of the ticket as canPayUse() decided just now (the count is looked at again: it can change while casting)
	void payUse(CCharacter & character, const CStaticItem & form) const;

	/// Classic+: BOTCHAT:SUMMON_MOUNT. In the trade window of a teleporter merchant that sells the ticket, send the mount of the
	/// character to the character, at the altar, for the price of the ticket in the merchant list, after the same cast as a
	/// teleport (finishSummonMount at its end). No ticket is given or used.
	/// The mount is the first one of the character that is alive and not ridden (a stable or the landscape, any continent); it
	/// comes walking from 50 m away behind a Kami, which stops in front of the character, then waits there, not following.
	/// Refused, with a message and no money taken, when there is no such mount, the merchant does not sell the ticket, the altar
	/// rule forbids it or the money is short.
	void summonMount(CCharacter & character, const NLMISC::CSheetId & ticket);

	/// the end of a mount summon cast (CTPTimedAction): pick the mount again, check the money and the fame, then pay the price
	/// and send the mount to the character. The merchant and the ownership of the ticket are not looked at.
	void finishSummonMount(CCharacter & character, const NLMISC::CSheetId & ticket, uint32 price);

	/// TELEPORTER:GO of an old client: refused, a teleport goes through the ticket
	void go(CCharacter & character, uint32 ticketSheetId);

	/// true if the character's current allegiance and fame satisfy the rule of the altar of this destination
	/// (also true if the destination has no registered altar)
	bool canUse(CCharacter & character, const NLMISC::CSheetId & ticket) const;

private:
	struct CAltar
	{
		NLMISC::CEntityId	Id;
		uint32				Alias;
		sint32				X, Y;
		PVP_CLAN::TPVPClan	ClanRestriction;
		bool				ForNeutral;
		sint32				FameFaction;
		sint32				FameValue;
	};

	/// the faction rule of an altar against the current allegiance and fame of a character
	static bool checkRestriction(CCharacter & character, const CAltar & altar);

	/// position of a destination on the map (mm): its altar, else its landing zone. z (mm) is given when asked (0 when not known)
	bool getDestinationPosition(const NLMISC::CSheetId & ticket, sint32 & x, sint32 & y, sint32 * z = NULL) const;

	/// altars by the ticket sheet of their destination
	std::map<NLMISC::CSheetId, CAltar> _Altars;
};

#endif // RY_TELEPORTER_MANAGER_H
