// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2010-2019  Winch Gate Property Limited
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

#ifndef CL_TELEPORTER_ALTARS_H
#define CL_TELEPORTER_ALTARS_H

#include "nel/misc/vector.h"

#include <string>

class CTeleporterListMsg;

/**
 * The teleporter altars the player has acquired (from the last TELEPORTER:LIST).
 * An altar that is not acquired stands still, without particles.
 */
namespace CTeleporterAltars
{
	/// music jingle played when a destination is acquired (a music file, altarAcquireSound changes it)
	extern std::string AcquireSound;

	/// replace the known altars with the ones of a TELEPORTER:LIST message; plays the acquisition jingle
	/// when the list of an altar has a destination the previous list of this character did not have
	void update(const CTeleporterListMsg &msg);
	/// forget everything (leaving the game): no altar is active until a list arrives
	void clear();
	/// true if an acquired altar stands within a few metres of this position (2D)
	bool isActive(const NLMISC::CVector &pos);
}

#endif // CL_TELEPORTER_ALTARS_H
