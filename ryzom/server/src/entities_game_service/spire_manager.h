// Classic+: the faction spires. A spire is built by players handing in batches of materials for Kami or Karavan: it comes online
// when both totals together reach its goal, and the side with the higher total owns it. This is the state and the rules only
// (handing in, bonuses and the rest come later). The totals, owner and dates of the spires are shared by the shard and kept in
// one text file written through the backup service (spires.txt in the save directory), read back at start.
// The rules themselves are in spire_store.h. What the Spires tab of the Hall of Fame shows (the batches handed in by each
// character, the faction points ever earned, the history of the spires) is kept apart in spire_history.txt, see spire_history.h. Nothing happens while the variable SpireActive is 0.

#ifndef RY_SPIRE_MANAGER_H
#define RY_SPIRE_MANAGER_H

#include "nel/misc/types_nl.h"
#include "nel/misc/time_nl.h"
#include <map>
#include "nel/misc/entity_id.h"
#include "nel/misc/log.h"
#include "event_notice_slots.h"
#include "spire_store.h"
#include "spire_history.h"
#include "spire_sync.h"

class CCharacter;

class CSpireManager
{
public:
	static CSpireManager &getInstance();

	/// The settings now (the variables of the shard)
	static SSpireSettings settings();

	/// Hands in batches for a side (the later hand-in code calls this, once it has taken the materials). Refused until the files have
	/// loaded, while SpireActive is 0 and on a ring shard; why gets the reason. Writes a line in the log for each accepted batch
	/// and each change of owner.
	TSpireResult addBatches(int spire, unsigned side, unsigned batches, std::string &why);

	/// SPIRES:REQUEST: the Spires window of a character is open and holds this version of the list (0: none). The character is watched for
	/// 75 seconds; the list (or only what is personal) is sent when it is not up to date, and later the changes are pushed.
	/// Nothing on a ring shard.
	void request(CCharacter &c, uint32 heldVersion);

	/// SPIRES:CLOSE: the window is closed
	void close(CCharacter &c);

	/// A character is gone (logout, another character): it is not watched any more
	void forget(const NLMISC::CEntityId &id);

	/// The number of windows being watched, the version of the list and what was sent (spireWatchers)
	size_t watchers() const { return _Watchers.size(); }
	uint32 version() const { return _Sync.version(); }
	void showWatchers(NLMISC::CLog &log) const;

	/// Hall of Fame: a character handed in real batches (not the link bonus) for a side at a spire, accepted by addBatches just before.
	/// Staff characters are left out as in the Hall of Fame.
	void recordContribution(CCharacter &c, int spire, unsigned side, unsigned batches);

	/// Hall of Fame: the faction points that a character ever earned (it gained some, or logged in) go to the list of points
	void refreshPoints(CCharacter &c);

	/// Called every update: asks for the files once, brings spires online, drains, writes the file when it changed (at most every 30 seconds)
	void tickUpdate();

	/// Writes the file now if it changed (service shutdown)
	void flush();

	/// The file arrived (an empty text when there was none)
	void onFileLoaded(const std::string &text);

	/// The history file arrived (an empty text when there was none)
	void onHistoryLoaded(const std::string &text);

	/// Tells a character that enters the game what stands at the spires (SPIRES:WORLD)
	void sendWorld(CCharacter &c) const;

	/// The event notices of the spires (CEventNoticeManager asks once a second); none while SpireActive is 0
	void getNotices(std::vector<CEventNotice> &notices, uint32 now) const;

	/// Broadcast to everybody that the spires are open (command spireNewsOpen, once at the launch)
	void announceOpen() const;

	/// A spire was raised: sends the banner (SPIRES:RAISED) and the Universe chat line to every character in the game
	void broadcastRaised(int spire, unsigned side) const;

	/// the spires file / the history file has been read
	bool loaded() const { return _Loaded; }
	bool historyLoaded() const { return _HistoryLoaded; }
	CSpireStore &store() { return _Store; }
	/// The batches that a character can still hand in to a side on this day: the limit of the account and the fame of the character
	unsigned batchesLeft(const CCharacter &c, unsigned side, unsigned day) const;
	CSpireHistory &history() { return _History; }

private:
	CSpireManager();

	bool write();
	bool writeHistory();
	/// Sends SPIRES:WORLD to everybody when what stands at a spire changed
	void updateWorld(const SPIRE_SYNC::SGlobals &g);
	/// Broadcast: phrase SPIRE_NEWS_<what>_<KAMI|KARAVAN>, with the region of the spire and, when hours is not 0, the hours left.
	/// audience: the members of that side only, SpireSideNone: everybody
	void announce(int spire, const char *what, unsigned side, unsigned audience, unsigned hours = 0) const;
	void logOnline(int spire);
	void logEvent(int spire, TSpireResult what);
	SPIRE_SYNC::SGlobals globals(unsigned now) const;
	void refreshSync(unsigned now, NLMISC::TTime nowMs);
	void flushWatchers(unsigned now, NLMISC::TTime nowMs);
	bool personalOf(uint64 key, uint8 &side, uint16 &batches) const;
	void sendAction(const SPIRE_SYNC::SAction &a, unsigned now);

	CSpireStore		_Store;
	CSpireHistory	_History;
	CSpireWorldMsg	_World;		///< what the players see in the world at the spires, as last sent
	bool			_LoadRequested;
	bool			_Loaded;
	bool			_HistoryLoaded;
	NLMISC::TTime	_LastWrite;
	NLMISC::TTime	_HistoryLastWrite;
	SPIRE_SYNC::CSpireSync		_Sync;
	SPIRE_SYNC::CSpireWatchers	_Watchers;
	SPIRE_SYNC::SPublished		_LastPublished;
	// the last time the store was looked at in tickUpdate: nothing is done again until the second, the revision or a setting changes
	unsigned		_EvalSecond;
	unsigned		_EvalRevision;
	uint32			_EvalKey;
	// what was sent since the start
	uint64			_SentFull, _SentUpdate, _SentSelf, _BytesFull, _BytesUpdate, _BytesSelf;
};

#endif // RY_SPIRE_MANAGER_H
