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



#ifndef TELEPORT_TYPES_H
#define TELEPORT_TYPES_H

#include "nel/misc/types_nl.h"
#include <string>


namespace TELEPORT_TYPES
{


//type of a teleport
enum TTeleportType
{
	KAMI,
	KARAVAN,
	NONE,
};


//get the type of a teleport type from a string
TTeleportType getTpTypeFromString(const std::string & str);

// Classic+: the price rules of a teleporter altar, as the EGS variables of the same names have them (defaults here; the server
// passes its own values, the client uses these)
#define TELEPORT_CAPITAL_TICKETS_DEFAULT "tp_kami_pyr.sitem tp_karavan_pyr.sitem tp_kami_yrkanis.sitem tp_karavan_yrkanis.sitem tp_kami_fairhaven.sitem tp_karavan_fairhaven.sitem tp_kami_zora.sitem tp_karavan_zora.sitem"
struct CTicketPriceRules
{
	uint32 CapitalTpPrice;	// base price of the capital tickets (0: the sheet price)
	float BlessingBonus;	// CaravanBlessingMerchantBonus
	CTicketPriceRules() : CapitalTpPrice(2500), BlessingBonus(0.05f) {}
};

// is that ticket sheet name ("tp_kami_pyr.sitem") in the space-separated list of capital tickets
inline bool isCapitalTicket(const std::string &sheetName, const std::string &list = TELEPORT_CAPITAL_TICKETS_DEFAULT)
{
	if (sheetName.empty())
		return false;
	std::string::size_type pos = 0;
	while ((pos = list.find(sheetName, pos)) != std::string::npos)
	{
		const std::string::size_type end = pos + sheetName.size();
		if ((pos == 0 || list[pos - 1] == ' ') && (end == list.size() || list[end] == ' '))
			return true;
		pos = end;
	}
	return false;
}

// Classic+: the price of a use of the last ticket of the bag: what a teleporter altar asks for it. Altars have no faction, so
// the fame changes nothing (no surcharge, no high fame price); the Caravan Blessing lowers it as at every merchant. Shared by
// the server, which charges it, and the client, which shows it. The float steps are those of the altar price (getSellPrice).
inline uint32 getTicketUsePrice(uint32 price, bool capital, bool blessed, const CTicketPriceRules &rules = CTicketPriceRules())
{
	if (capital && rules.CapitalTpPrice > 0)
		price = rules.CapitalTpPrice;
	float factor = 1.0f;
	if (blessed)
		factor *= 1.0f - rules.BlessingBonus;
	return (uint32)((float)price * factor);
}

}

#endif //TELEPORT_TYPES_H

