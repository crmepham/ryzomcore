// Classic+: what the Spires window shows, as plain functions without any link to the game so that they can be tested alone.
// The character, the variables and the sending are in spire_manager.cpp (CSpireManager::sendList).

#ifndef RY_SPIRE_WINDOW_H
#define RY_SPIRE_WINDOW_H

#include <stdint.h>
#include <string>

#include "nel/misc/types_nl.h"
#include "game_share/msg_client_server.h"
#include "spire_handin.h"
#include "spire_store.h"

namespace SPIRE_WINDOW
{

/// A value kept between lo and hi
inline int clampInt(int64_t v, int lo, int hi)
{
	return (int)(v < lo ? lo : v > hi ? hi : v);
}

/// The seconds until the next UTC midnight (a whole day exactly at midnight)
inline uint32_t secondsLeft(unsigned now)
{
	return (uint32_t)(CSpireStore::SecondsPerDay - now % (unsigned)CSpireStore::SecondsPerDay);
}

/// What the server knows when it fills the message
struct SInput
{
	SInput() : Active(false), Bonus(0), BatchSize(1), MinQuality(0), Side(SpireSideNone), BatchesLeft(0), Now(0) {}

	bool			Active;
	SSpireSettings	Settings;
	int				Bonus;			///< SpireBonus
	int				BatchSize;		///< SpireBatchSize
	int				MinQuality;		///< SpireMinQuality
	unsigned		Side;			///< TSpireSide of the player
	unsigned		BatchesLeft;	///< while Active only
	unsigned		Now;			///< seconds since 1970 (UTC)
};

/// Fills the whole message
inline void fill(CSpireListMsg &msg, const CSpireStore &store, const SInput &in)
{
	const SSpireSettings s = CSpireStore::sane(in.Settings);
	msg = CSpireListMsg();
	msg.Active = in.Active;
	msg.GoalCapital = (uint16)clampInt(s.GoalCapital, 0, 0xffff);
	msg.GoalLinked = (uint16)clampInt(s.GoalLinked, 0, 0xffff);
	msg.BonusPercent = (uint8)clampInt(in.Bonus, 0, 255);
	msg.TakeoverLead = (uint16)clampInt(s.TakeoverLead, 0, 0xffff);
	msg.TakeoverStop = (uint16)clampInt(s.TakeoverStop, 0, 0xffff);
	msg.LinkPercent = (uint8)clampInt(s.LinkPercent, 0, 255);
	msg.LinkMaxPercent = (uint8)clampInt(s.LinkMaxPercent, 0, 255);
	msg.BatchSize = (uint16)clampInt(in.BatchSize, 1, 0xffff);
	msg.MinQuality = (uint16)clampInt(in.MinQuality, 0, 0xffff);
	msg.Side = (uint8)(in.Side == SpireSideKami || in.Side == SpireSideKaravan ? in.Side : (unsigned)SpireSideNone);
	msg.BatchesLeft = in.Active ? (uint16)clampInt(in.BatchesLeft, 0, 0xffff) : 0;
	msg.SecondsLeft = secondsLeft(in.Now);

	const unsigned day = SPIRE_HANDIN::dayOf(in.Now);
	for (int land = 0; land < (int)CSpireListMsg::NbLands; ++land)
	{
		msg.Components[land] = (uint8)(SPIRE_HANDIN::componentOfDay(day, land) + 1);
		msg.NextComponents[land] = (uint8)(SPIRE_HANDIN::componentOfDay(day + 1, land) + 1);
	}

	msg.Spires.resize(CSpireStore::NbSpires);
	for (int i = 0; i < (int)CSpireStore::NbSpires; ++i)
	{
		CSpireListMsg::SSpire &o = msg.Spires[i];
		o.Stage = (uint8)store.stage(i, in.Settings);
		const bool online = store.isOnline(i);
		o.Owner = (uint8)(online ? store.owner(i) : (unsigned)SpireSideNone);
		o.Kami = store.kami(i);
		o.Karavan = store.karavan(i);
		o.TakeoverLeft = store.takeoverLeft(i, in.Now, in.Settings);
		o.CalmLeft = store.calmLeft(i, in.Now, in.Settings);
	}
}

}

#endif // RY_SPIRE_WINDOW_H
