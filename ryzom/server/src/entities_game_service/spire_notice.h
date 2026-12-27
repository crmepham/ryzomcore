// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2026  Winch Gate Property Limited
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

// Classic+ faction spires: the event notices (icons under the compass, see event_notice_manager.h) that follow from the state of the spires.
// Plain rules without any link to the game, so that they can be tested alone. Nothing is kept: a notice is there while the state says so,
// after a restart too, and it is gone as soon as a takeover stops or a spire changes hands.

#ifndef RY_SPIRE_NOTICE_H
#define RY_SPIRE_NOTICE_H

#include <algorithm>
#include <string>
#include <vector>

#include "event_notice_slots.h"
#include "spire_store.h"

namespace SPIRE_NOTICE
{

enum
{
	RaisedSeconds = 3600,	///< how long a new spire is announced
	EndSeconds = 60,		///< a takeover that is due stays until the store has changed the owner
	MaxNotices = 4			///< the spires never take more than half of the slots: up to all of them could be there at once
};

/// SHEET of the database: the spire (index in spireDefs() + 1) and the side that raised it or takes it (TSpireSide)
inline uint32 sheetOf(int spire, unsigned side) { return (uint32)(spire + 1) | (uint32)(side << 8); }

/// The notices of the spires now, the soonest first: the takeovers that end within leadSeconds (their start is the change of
/// owner, for the countdown; a takeover lasts days, which is too long for an icon) and the spires raised within the last hour
inline void collect(const CSpireStore &store, unsigned now, const SSpireSettings &settings, unsigned leadSeconds, uint8 raisedType, uint8 takeoverType, std::vector<CEventNotice> &notices)
{
	std::vector<CEventNotice> found;
	for (int i = 0; i < (int)CSpireStore::NbSpires; ++i)
	{
		if (!store.isOnline(i))
			continue;
		const SSpireState &s = store.state(i);
		CEventNotice n;
		n.X = CSpireStore::def(i).X * 1000;
		n.Y = CSpireStore::def(i).Y * 1000;
		if (store.takeoverRunning(i) && store.takeoverLeft(i, now, settings) <= leadSeconds)
		{
			n.Key = std::string("takeover ") + CSpireStore::def(i).Name;
			n.Type = takeoverType;
			n.Start = now + store.takeoverLeft(i, now, settings);
			n.End = n.Start + EndSeconds;
			n.Sheet = sheetOf(i, CSpireStore::otherSide(s.Owner));
		}
		else if (s.OwnerDate <= s.OnlineDate && now < s.OnlineDate + RaisedSeconds)
		{
			n.Key = std::string("raised ") + CSpireStore::def(i).Name;
			n.Type = raisedType;
			n.Start = s.OnlineDate;
			n.End = s.OnlineDate + RaisedSeconds;
			n.Sheet = sheetOf(i, s.Owner);
		}
		else
			continue;
		found.push_back(n);
	}
	std::sort(found.begin(), found.end(), CEventNotice::isSooner);
	if (found.size() > (size_t)MaxNotices)
		found.resize(MaxNotices);
	notices.insert(notices.end(), found.begin(), found.end());
}

} // namespace SPIRE_NOTICE

#endif // RY_SPIRE_NOTICE_H
