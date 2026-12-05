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

/**
 * Teleporters. A teleporter is the altar of a destination, identified by the sheet of the teleport ticket
 * the altar sells. A character acquires a teleporter by using its altar and can then teleport to every
 * teleporter it has acquired from any acquired altar.
 */
class CTeleporterManager
{
public:
	static CTeleporterManager & getInstance();

	/// register the altar that gives access to a destination (called when the altar gets its bot description)
	/// (the faction rule of the altar is kept: clan restriction, optional "for neutral", optional fame faction and minimum)
	void registerAltar(const NLMISC::CSheetId & ticket, const NLMISC::CEntityId & altarId, uint32 alias, sint32 x, sint32 y,
		PVP_CLAN::TPVPClan clanRestriction, bool forNeutral, sint32 fameFaction, sint32 fameValue);
	/// forget the altar of a destination (if it is this very altar)
	void unregisterAltar(const NLMISC::CSheetId & ticket, const NLMISC::CEntityId & altarId);

	/// the character uses an altar (START_TRADE_TELEPORT): acquire its teleporter and send the map.
	/// Return false if the altar is not a teleporter (it keeps its ticket shop).
	bool useAltar(CCharacter & character, CCreature & altar);

	/// send just the acquired destinations (no map opened): lets the client know which altars are active
	void sendKnown(CCharacter & character) const;

	/// the client chose a destination (TELEPORTER:GO)
	void go(CCharacter & character, uint32 ticketSheetId);

	/// true if the character is within 10 m of an altar it has acquired (the one it talks to, or any other);
	/// checked when a teleport is asked for and again when its cast ends
	bool isNearAcquiredAltar(CCharacter & character) const;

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

	/// send TELEPORTER:LIST with all the acquired destinations
	void sendList(CCharacter & character, const NLMISC::CSheetId & currentTicket) const;
	/// position of a destination on the map (mm): its altar, else its landing zone
	bool getDestinationPosition(const NLMISC::CSheetId & ticket, sint32 & x, sint32 & y) const;

	/// altars by the ticket sheet of their destination
	std::map<NLMISC::CSheetId, CAltar> _Altars;
};

#endif // RY_TELEPORTER_MANAGER_H
