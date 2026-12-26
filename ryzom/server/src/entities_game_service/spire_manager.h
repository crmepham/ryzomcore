// Classic+: the faction spires. A spire is built by players handing in batches of materials for Kami or Karavan: it comes online
// when both totals together reach its goal, and the side with the higher total owns it. This is the state and the rules only
// (handing in, bonuses and the rest come later). The totals, owner and dates of the spires are shared by the shard and kept in
// one text file written through the backup service (spires.txt in the save directory), read back at start.
// The rules themselves are in spire_store.h. Nothing happens while the variable SpireActive is 0.

#ifndef RY_SPIRE_MANAGER_H
#define RY_SPIRE_MANAGER_H

#include "nel/misc/types_nl.h"
#include "nel/misc/time_nl.h"
#include "spire_store.h"

class CSpireManager
{
public:
	static CSpireManager &getInstance();

	/// The settings now (the variables of the shard)
	static SSpireSettings settings();

	/// Hands in batches for a side (the later hand-in code calls this, once it has taken the materials). Refused until the file has
	/// loaded, while SpireActive is 0 and on a ring shard; why gets the reason. Writes a line in the log for each accepted batch
	/// and each change of owner.
	TSpireResult addBatches(int spire, unsigned side, unsigned batches, std::string &why);

	/// Called every update: asks for the file once, brings spires online, drains, writes the file when it changed (at most every 30 seconds)
	void tickUpdate();

	/// Writes the file now if it changed (service shutdown)
	void flush();

	/// The file arrived (an empty text when there was none)
	void onFileLoaded(const std::string &text);

	bool loaded() const { return _Loaded; }
	CSpireStore &store() { return _Store; }

private:
	CSpireManager() : _LoadRequested(false), _Loaded(false), _LastWrite(0) {}

	bool write();
	void logOnline(int spire);

	CSpireStore		_Store;
	bool			_LoadRequested;
	bool			_Loaded;
	NLMISC::TTime	_LastWrite;
};

#endif // RY_SPIRE_MANAGER_H
