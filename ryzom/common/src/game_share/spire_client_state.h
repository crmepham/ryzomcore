// Classic+: what the client knows of the faction spires, kept from the list and the updates that the server sends (see CSpireListMsg).
// Plain code without any link to the game so that it can be tested alone; the window code (client/src/spires_window.cpp) holds one.
// The countdowns are kept as the local time they end at, so that an update never shifts the countdowns of the other spires.

#ifndef RY_SPIRE_CLIENT_STATE_H
#define RY_SPIRE_CLIENT_STATE_H

#include <algorithm>

#include "game_share/msg_client_server.h"

class CSpireClientState
{
public:
	/// What an update did: Applied, Ignored (it is old, or there is nothing to apply it to and nothing to ask), NeedList (ask the server for the list)
	enum TResult { Applied = 0, Ignored, NeedList };

	CSpireClientState() : _Has(false), _ChangedAt(0), _DayEnd(0) { clearEnds(); }

	void clear()
	{
		_List = CSpireListMsg();
		_Has = false;
		_ChangedAt = 0;
		_DayEnd = 0;
		clearEnds();
	}

	bool has() const { return _Has; }
	const CSpireListMsg &list() const { return _List; }
	/// the version held, 0 when there is no list
	uint32_t version() const { return _Has ? _List.Version : 0; }
	/// local time (ms) of the last change
	int64_t changedAt() const { return _ChangedAt; }

	/// How long a message was on its way: from the tick it was sent at to the last tick of the server the client knows.
	/// 0 when that makes no sense (no tick, one of the future, hours): then the countdowns start at the arrival.
	static int64_t age(uint32_t sentTick, uint32_t serverTick, int32_t msPerTick)
	{
		const int32_t ticks = (int32_t)(serverTick - sentTick);
		if (sentTick == 0 || ticks <= 0 || msPerTick <= 0)
			return 0;
		const int64_t ms = (int64_t)ticks * msPerTick;
		return ms > 600000 ? 0 : ms;
	}

	/// A list that does not fit the table is refused (false). ageMs: how long it was on its way.
	bool setList(const CSpireListMsg &msg, int64_t nowMs, int64_t ageMs = 0)
	{
		if (msg.Spires.size() != NbSpireDefs || msg.Side > SpireSideKaravan)
			return false;
		_List = msg;
		_Has = true;
		_ChangedAt = nowMs;
		_DayEnd = nowMs - ageMs + (int64_t)msg.SecondsLeft * 1000;
		for (uint32_t i = 0; i < NbSpireDefs; ++i)
			setEnds(i, nowMs - ageMs);
		return true;
	}

	TResult update(const CSpireUpdateMsg &msg, int64_t nowMs, int64_t ageMs = 0)
	{
		if (!_Has)
			return NeedList;
		if (msg.To == _List.Version && msg.From != _List.Version)
			return Ignored;	// the same one again
		if (msg.From != _List.Version)
			return NeedList;
		for (size_t i = 0; i < msg.Changes.size(); ++i)
			if (msg.Changes[i].Index >= NbSpireDefs)
				return Ignored;
		for (size_t i = 0; i < msg.Changes.size(); ++i)
		{
			const uint32_t index = msg.Changes[i].Index;
			_List.Spires[index] = msg.Changes[i].State;
			setEnds(index, nowMs - ageMs);
		}
		_List.Version = msg.To;
		_ChangedAt = nowMs;
		return Applied;
	}

	/// The personal fields. False when there is no list or the side is not valid.
	bool setSelf(const CSpireSelfMsg &msg, int64_t nowMs)
	{
		if (!_Has || msg.Side > SpireSideKaravan)
			return false;
		_List.Side = msg.Side;
		_List.BatchesLeft = msg.BatchesLeft;
		_ChangedAt = nowMs;
		return true;
	}

	/// Seconds until the components asked for change, 0 when the day is over (the server sends the new list)
	uint32_t secondsLeft(int64_t nowMs) const { return _Has ? secondsTo(_DayEnd, nowMs) : 0; }
	/// Seconds until the takeover ends: never 0 while the server says one runs, 0 when none runs
	uint32_t takeoverLeft(uint32_t index, int64_t nowMs) const
	{
		if (!_Has || index >= NbSpireDefs || _TakeoverEnd[index] == 0)
			return 0;
		return std::max<uint32_t>(1, secondsTo(_TakeoverEnd[index], nowMs));
	}
	/// Seconds until a takeover can start, 0 when it can
	uint32_t calmLeft(uint32_t index, int64_t nowMs) const
	{
		if (!_Has || index >= NbSpireDefs || _CalmEnd[index] == 0)
			return 0;
		return secondsTo(_CalmEnd[index], nowMs);
	}

private:
	static uint32_t secondsTo(int64_t endMs, int64_t nowMs)
	{
		if (endMs <= nowMs)
			return 0;
		const int64_t s = (endMs - nowMs + 999) / 1000;
		return s > 0xffffffffll ? 0xffffffffu : (uint32_t)s;
	}

	void clearEnds()
	{
		for (uint32_t i = 0; i < NbSpireDefs; ++i)
			_TakeoverEnd[i] = _CalmEnd[i] = 0;
	}

	void setEnds(uint32_t i, int64_t nowMs)
	{
		_TakeoverEnd[i] = _List.Spires[i].TakeoverLeft == 0 ? 0 : nowMs + (int64_t)_List.Spires[i].TakeoverLeft * 1000;
		_CalmEnd[i] = _List.Spires[i].CalmLeft == 0 ? 0 : nowMs + (int64_t)_List.Spires[i].CalmLeft * 1000;
	}

	CSpireListMsg	_List;
	bool			_Has;
	int64_t			_ChangedAt;
	int64_t			_DayEnd;
	int64_t			_TakeoverEnd[NbSpireDefs];
	int64_t			_CalmEnd[NbSpireDefs];
};

#endif // RY_SPIRE_CLIENT_STATE_H
