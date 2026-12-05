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
#include "sound_manager.h"

#include "nel/misc/command.h"

#include <set>
#include <vector>

extern CSoundManager *SoundMngr;

namespace CTeleporterAltars
{
	// an altar is this close to the position the server gives for it
	static const float MaxDistance = 3.f;

	static std::vector<NLMISC::CVector> Positions;
	// the destinations (ticket sheets) of the last list, and whether a list arrived since entering the game
	static std::set<uint32> Tickets;
	static bool Received = false;

	// jingle played when a destination is acquired: the music of a finished mission
	std::string AcquireSound = "Quest End.ogg";

	void update(const CTeleporterListMsg &msg)
	{
		Positions.clear();
		std::set<uint32> tickets;
		for (size_t i = 0; i < msg.Destinations.size(); ++i)
		{
			Positions.push_back(NLMISC::CVector(float(msg.Destinations[i].X) * 0.001f, float(msg.Destinations[i].Y) * 0.001f, 0.f));
			tickets.insert(msg.Destinations[i].Ticket);
		}

		// the destination of the altar (CurrentTicket) is in the list and was not in the previous one: it was just acquired
		// at that altar. The first list (login), the lists without an altar and destinations that come back after the
		// allegiance or fame changed play nothing
		bool acquired = msg.CurrentTicket != 0 && tickets.find(msg.CurrentTicket) != tickets.end()
			&& Tickets.find(msg.CurrentTicket) == Tickets.end();
		if (Received && acquired && SoundMngr != NULL && !AcquireSound.empty())
			SoundMngr->playEventMusic(AcquireSound, 0, false);

		Tickets.swap(tickets);
		Received = true;
	}

	void clear()
	{
		Positions.clear();
		Tickets.clear();
		Received = false;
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

NLMISC_COMMAND(altarAcquireSound, "set the music jingle played when a teleporter destination is acquired, play it", "[<music file>]")
{
	if (args.size() > 1) return false;
	if (args.size() == 1)
		CTeleporterAltars::AcquireSound = args[0];
	log.displayNL("teleporter acquisition sound: '%s'", CTeleporterAltars::AcquireSound.c_str());
	if (SoundMngr != NULL && !CTeleporterAltars::AcquireSound.empty())
		SoundMngr->playEventMusic(CTeleporterAltars::AcquireSound, 0, false);
	return true;
}
