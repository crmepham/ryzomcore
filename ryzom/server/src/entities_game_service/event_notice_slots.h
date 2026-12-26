// Classic+ event notices: which notice sits in which of the slots of the database (SERVER:EVENT_NOTICE). No dependency on the service, see
// event_notice_manager.h for what fills it.

#ifndef RYZOM_EVENT_NOTICE_SLOTS_H
#define RYZOM_EVENT_NOTICE_SLOTS_H

#include "nel/misc/types_nl.h"

#include <algorithm>
#include <string>
#include <vector>

/// one event to announce
struct CEventNotice
{
	uint8		Source;		// who says so: with Key, the identity of the event
	std::string	Key;		// the source's own key of the event
	uint8		Type;		// TYPE of the database, 0 = none
	uint32		Start;		// second since 1970, may move
	uint32		End;		// second since 1970
	sint32		X, Y;		// millimetres, 0 0 = no place
	uint32		Sheet;		// sheet id, 0 = none

	CEventNotice() : Source(0), Type(0), Start(0), End(0), X(0), Y(0), Sheet(0) {}

	bool sameEvent(const CEventNotice &other) const { return Source == other.Source && Key == other.Key; }

	/// the order in which free slots are filled: the soonest first
	static bool isSooner(const CEventNotice &a, const CEventNotice &b)
	{
		if (a.Start != b.Start)
			return a.Start < b.Start;
		if (a.Source != b.Source)
			return a.Source < b.Source;
		return a.Key < b.Key;
	}
};

class CEventNoticeSlots
{
public:
	enum { SlotCount = 8 };		// count of EVENT_NOTICE:EV in database.xml

	/// the slot, free when its Type is 0
	const CEventNotice &slot(uint index) const { return _Slots[index]; }

	/// current: every event to announce now. An event stays in the slot it has, the slots of the events that are gone are freed, and the
	/// free slots take the new events, the soonest first. Events for which there is no slot wait.
	void update(const std::vector<CEventNotice> &current)
	{
		std::vector<CEventNotice> waiting = current;

		for (uint s = 0; s < SlotCount; ++s)
		{
			if (_Slots[s].Type == 0)
				continue;
			uint i = 0;
			while (i < waiting.size() && !waiting[i].sameEvent(_Slots[s]))
				++i;
			if (i < waiting.size() && waiting[i].Type != 0)
			{
				_Slots[s] = waiting[i];
				waiting.erase(waiting.begin() + i);
			}
			else
				_Slots[s] = CEventNotice();
		}

		std::sort(waiting.begin(), waiting.end(), CEventNotice::isSooner);

		uint next = 0;
		for (uint s = 0; s < SlotCount; ++s)
		{
			if (_Slots[s].Type != 0)
				continue;
			while (next < waiting.size() && waiting[next].Type == 0)
				++next;
			if (next == waiting.size())
				break;
			_Slots[s] = waiting[next++];
		}
	}

	/// the start to show for an event whose start is computed again and again: once under way it keeps the start it was first seen with
	static uint32 keepStart(uint32 previous, uint32 current, uint32 now)
	{
		return (previous != 0 && previous <= now && current <= now) ? previous : current;
	}

private:
	CEventNotice	_Slots[SlotCount];
};

#endif // RYZOM_EVENT_NOTICE_SLOTS_H
