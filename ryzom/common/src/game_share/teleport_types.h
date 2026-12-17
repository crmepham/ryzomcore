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

// Classic+: the price of a use of the last ticket of the bag, lowered by the fame with the faction of the ticket (Kami or Karavan,
// in displayed points as the client database has them): -2% a point, down to 40% of the price from 30 points (as the high fame
// price of the capital tickets at the merchants). Shared by the server, which charges it, and the client, which shows it.
inline uint32 getTicketUsePrice(uint32 price, sint32 famePoints)
{
	if (famePoints <= 0)
		return price;
	if (famePoints > 30)
		famePoints = 30;
	return price - (uint32)((uint64)price * 2 * (uint32)famePoints / 100);
}

}

#endif //TELEPORT_TYPES_H

