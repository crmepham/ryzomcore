// Classic+: the faction spires. See spire_manager.h.

#include "stdpch.h"

#include "nel/misc/command.h"
#include "nel/misc/time_nl.h"
#include "nel/misc/variable.h"
#include "game_share/backup_service_interface.h"
#include "server_share/r2_variables.h"

#include "egs_globals.h"
#include "egs_variables.h"
#include "spire_manager.h"

using namespace std;
using namespace NLMISC;
using namespace NLNET;

// Classic+: the settings of the spires, changeable while the shard runs
CVariable<bool> SpireActive("egs", "SpireActive", "Classic+: 1: the spires accept batches and drain; 0: nothing is accepted and nothing drains", false, 0, true);
CVariable<sint32> SpireGoalCapital("egs", "SpireGoalCapital", "Classic+: batches (of both sides together) that a spire of a capital needs to come online", 150, 0, true);
CVariable<sint32> SpireGoalLinked("egs", "SpireGoalLinked", "Classic+: batches (of both sides together) that a linked spire needs to come online", 200, 0, true);
CVariable<sint32> SpireOpenPhase("egs", "SpireOpenPhase", "Classic+: the spires of this phase (1 to 3) and the ones before it can be built", 1, 0, true);
CVariable<sint32> SpireDrainPercent("egs", "SpireDrainPercent", "Classic+: percent that each total of an online spire loses every UTC day", 1, 0, true);
// (for the hand-in and the bonus: not used yet)
CVariable<sint32> SpirePointsPerBatch("egs", "SpirePointsPerBatch", "Classic+: faction points that a batch handed in gives", 5, 0, true);
CVariable<sint32> SpirePointsPerDay("egs", "SpirePointsPerDay", "Classic+: faction points that a character can earn from hand-ins each day", 50, 0, true);
CVariable<sint32> SpireBonus("egs", "SpireBonus", "Classic+: percent of the bonus that the owner of a spire gives to its members", 2, 0, true);

// the file, relative to the save directory of the backup service
static const char *SpireFileName = "spires.txt";
static const TTime WriteIntervalMs = 30000;

//-----------------------------------------------------------------------------
CSpireManager &CSpireManager::getInstance()
{
	static CSpireManager instance;
	return instance;
}

//-----------------------------------------------------------------------------
SSpireSettings CSpireManager::settings()
{
	SSpireSettings s;
	s.GoalCapital = SpireGoalCapital.get();
	s.GoalLinked = SpireGoalLinked.get();
	s.OpenPhase = SpireOpenPhase.get();
	s.DrainPercent = SpireDrainPercent.get();
	return CSpireStore::sane(s);
}

//-----------------------------------------------------------------------------
void CSpireManager::logOnline(int spire)
{
	const SSpireState &s = _Store.state(spire);
	nlinfo("<CSpireManager> %s is online: kami %u karavan %u, owned by %s", CSpireStore::def(spire).Name, s.Kami, s.Karavan, CSpireStore::sideName(s.Owner));
}

//-----------------------------------------------------------------------------
TSpireResult CSpireManager::addBatches(int spire, unsigned side, unsigned batches, string &why)
{
	if (IsRingShard)
	{
		why = "ring shard";
		return SpireRefused;
	}
	if (!_Loaded)
	{
		why = "the spires file has not been read yet";
		return SpireRefused;
	}
	if (!SpireActive.get())
	{
		why = "the spires are not active (SpireActive is 0)";
		return SpireRefused;
	}
	const TSpireResult r = _Store.add(spire, side, batches, (unsigned)CTime::getSecondsSince1970(), settings(), &why);
	if (r == SpireRefused)
		return r;
	const SSpireState &s = _Store.state(spire);
	nlinfo("<CSpireManager> %u batches for %s at %s: kami %u karavan %u", batches, CSpireStore::sideName(side), CSpireStore::def(spire).Name, s.Kami, s.Karavan);
	if (r == SpireCameOnline)
		logOnline(spire);
	else if (r == SpireOwnerChanged)
		nlinfo("<CSpireManager> %s now belongs to %s", CSpireStore::def(spire).Name, CSpireStore::sideName(s.Owner));
	return r;
}

//-----------------------------------------------------------------------------
// the file, as the backup service gives it (an empty file name when it does not exist)
class CSpireFileCallback : public IBackupFileReceiveCallback
{
public:
	void callback(const CFileDescription &fileDescription, NLMISC::IStream &dataStream) NL_OVERRIDE
	{
		string text;
		if (!fileDescription.FileName.empty())
		{
			try
			{
				NLMISC::CMemStream &memStream = dynamic_cast<NLMISC::CMemStream &>(dataStream);
				text.assign((const char *)memStream.buffer(), memStream.length());
			}
			catch (...)
			{
				nlwarning("<CSpireManager> Cannot read '%s', starting empty", fileDescription.FileName.c_str());
			}
		}
		CSpireManager::getInstance().onFileLoaded(text);
	}
};

void CSpireManager::onFileLoaded(const string &text)
{
	const unsigned n = _Store.load(text);
	_Loaded = true;
	nlinfo("<CSpireManager> %u spires loaded from '%s' (%u online)", n, SpireFileName, (unsigned)_Store.online().size());
}

//-----------------------------------------------------------------------------
bool CSpireManager::write()
{
	const string text = _Store.serialize();
	CBackupMsgSaveFile msg(SpireFileName, CBackupMsgSaveFile::SaveFile, Bsi);
	msg.DataMsg.serialBuffer((uint8 *)text.data(), (uint)text.size());
	Bsi.sendFile(msg);
	return true;
}

//-----------------------------------------------------------------------------
void CSpireManager::tickUpdate()
{
	if (IsRingShard)
		return;
	if (!_LoadRequested)
	{
		_LoadRequested = true;
		Bsi.requestFile(SpireFileName, new CSpireFileCallback());
		return;
	}
	// nothing is done or written before the file has been read: it would replace the spires it has
	if (!_Loaded)
		return;
	const unsigned now = (unsigned)CTime::getSecondsSince1970();
	if (SpireActive.get())
	{
		const vector<int> came = _Store.update(now, settings());
		for (size_t i = 0; i < came.size(); ++i)
			logOnline(came[i]);
		const unsigned days = _Store.drain(now, settings());
		if (days != 0)
			nlinfo("<CSpireManager> drained %u day(s) at %d percent", days, settings().DrainPercent);
	}
	else
	{
		// nothing drains while the spires are off, and the days that pass are not made up for afterwards
		_Store.skipDrain(now);
	}
	if (!_Store.dirty())
		return;
	const TTime t = CTime::getLocalTime();
	if (t - _LastWrite < WriteIntervalMs)
		return;
	_LastWrite = t;
	if (write())
		_Store.clearDirty();
}

//-----------------------------------------------------------------------------
void CSpireManager::flush()
{
	if (IsRingShard || !_Loaded || !_Store.dirty())
		return;
	if (write())
		_Store.clearDirty();
}

//-----------------------------------------------------------------------------
// admin commands

// a spire from the first argument, with a message when there is none
static int spireArg(const string &name, CLog &log)
{
	const int i = CSpireStore::find(name);
	if (!CSpireStore::valid(i))
		log.displayNL("Spires: no spire called '%s' (try spireShow)", name.c_str());
	return i;
}

// the commands change the state only once the file has been read: the file would replace it
static bool spireReady(CLog &log)
{
	if (IsRingShard || !CSpireManager::getInstance().loaded())
	{
		log.displayNL("Spires: not ready (ring shard, or the spires file has not been read yet)");
		return false;
	}
	return true;
}

static void showSpire(int i, CLog &log)
{
	const CSpireStore &store = CSpireManager::getInstance().store();
	const SSpireSettings set = CSpireManager::settings();
	const SSpireDef &d = CSpireStore::def(i);
	const SSpireState &s = store.state(i);
	string links;
	for (unsigned k = 0; k < (unsigned)SSpireDef::MaxLinks && d.Links[k]; ++k)
		links += string(k ? " " : "") + d.Links[k];
	log.displayNL("%s (%s, phase %u%s): %s, owner %s, kami %u + karavan %u / goal %u, bonus %s, links: %s", d.Name, d.Land, d.Phase, d.Capital ? ", capital" : "",
		store.isOnline(i) ? "ONLINE" : store.isOpen(i, set) ? "open" : "closed", CSpireStore::sideName(s.Owner), s.Kami, s.Karavan, CSpireStore::goal(i, set), d.Bonus, links.c_str());
}

NLMISC_COMMAND(spireShow, "Classic+: show the spires (all, or one): open or online, owner, totals and goal, phase, bonus, links", "[name]")
{
	if (args.size() > 1)
		return false;
	CSpireManager &m = CSpireManager::getInstance();
	log.displayNL("Spires: %s, file %s, %u online (kami %u, karavan %u), open phase %d", SpireActive.get() ? "active" : "NOT active", m.loaded() ? "read" : "NOT read yet",
		(unsigned)m.store().online().size(), m.store().countOwned(SpireSideKami), m.store().countOwned(SpireSideKaravan), CSpireManager::settings().OpenPhase);
	if (args.size() == 1)
	{
		const int i = spireArg(args[0], log);
		if (i >= 0)
			showSpire(i, log);
		return true;
	}
	for (int i = 0; i < (int)CSpireStore::NbSpires; ++i)
		showSpire(i, log);
	return true;
}

NLMISC_COMMAND(spireAdd, "Classic+: hand in batches for a side at a spire, with the same rules as a player (the spires must be active)", "<name> <kami|karavan> <batches>")
{
	if (args.size() != 3)
		return false;
	if (!spireReady(log))
		return true;
	const int i = spireArg(args[0], log);
	if (i < 0)
		return true;
	const unsigned side = CSpireStore::sideFromName(args[1]);
	unsigned batches = 0;
	if (side == SpireSideNone || !fromString(args[2], batches))
	{
		log.displayNL("Spires: the side is kami or karavan, the batches a number");
		return true;
	}
	string why;
	const TSpireResult r = CSpireManager::getInstance().addBatches(i, side, batches, why);
	if (r == SpireRefused)
		log.displayNL("Spires: refused: %s", why.c_str());
	else
		log.displayNL("Spires: %s", r == SpireCameOnline ? "added, it came online" : r == SpireOwnerChanged ? "added, the owner changed" : "added");
	showSpire(i, log);
	return true;
}

NLMISC_COMMAND(spireSetOwner, "Classic+: give a spire to a side (it goes online if it was not), or 'none': it goes offline and its totals are cleared", "<name> <kami|karavan|none>")
{
	if (args.size() != 2)
		return false;
	if (!spireReady(log))
		return true;
	const int i = spireArg(args[0], log);
	if (i < 0)
		return true;
	const unsigned side = CSpireStore::sideFromName(args[1]);
	if (side == SpireSideNone && args[1] != "none")
	{
		log.displayNL("Spires: the owner is kami, karavan or none");
		return true;
	}
	CSpireManager::getInstance().store().setOwner(i, side, (unsigned)CTime::getSecondsSince1970());
	nlinfo("<CSpireManager> %s set to %s by an admin command", CSpireStore::def(i).Name, CSpireStore::sideName(side));
	showSpire(i, log);
	return true;
}

NLMISC_COMMAND(spireReset, "Classic+: clear a spire (totals, owner, online); the word 'all' clears every spire", "<name|all>")
{
	if (args.size() != 1)
		return false;
	if (!spireReady(log))
		return true;
	CSpireStore &store = CSpireManager::getInstance().store();
	if (args[0] == "all")
	{
		store.resetAll();
		nlinfo("<CSpireManager> every spire reset by an admin command");
		log.displayNL("Spires: all spires reset");
		return true;
	}
	const int i = spireArg(args[0], log);
	if (i < 0)
		return true;
	store.reset(i);
	nlinfo("<CSpireManager> %s reset by an admin command", CSpireStore::def(i).Name);
	showSpire(i, log);
	return true;
}
