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

#include "stdpch.h"
#include "teleporter_altars.h"

#include "game_share/msg_client_server.h"

#include <vector>

namespace CTeleporterAltars
{
	// an altar is this close to the position the server gives for it
	static const float MaxDistance = 3.f;

	static std::vector<NLMISC::CVector> Positions;

	void update(const CTeleporterListMsg &msg)
	{
		Positions.clear();
		for (size_t i = 0; i < msg.Destinations.size(); ++i)
			Positions.push_back(NLMISC::CVector(float(msg.Destinations[i].X) * 0.001f, float(msg.Destinations[i].Y) * 0.001f, 0.f));
	}

	void clear()
	{
		Positions.clear();
	}

	bool isActive(const NLMISC::CVector &pos)
	{
		for (size_t i = 0; i < Positions.size(); ++i)
		{
			const float dx = Positions[i].x - pos.x;
			const float dy = Positions[i].y - pos.y;
			if (dx * dx + dy * dy <= MaxDistance * MaxDistance)
				return true;
		}
		return false;
	}
}
