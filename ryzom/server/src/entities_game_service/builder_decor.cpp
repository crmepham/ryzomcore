// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2010  Winch Gate Property Limited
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

// Classic+ decorations, see builder_decor.h

#include "stdpch.h"

#include "builder_decor.h"
#include "nel/misc/path.h"
#include "nel/misc/file.h"
#include "nel/misc/config_file.h"
#include "nel/net/service.h"
#include "nel/net/unified_network.h"
#include "game_share/msg_client_server.h"
#include "player_manager/player_manager.h"
#include "player_manager/player.h"
#include "player_manager/character.h"
#include "egs_globals.h"

#include <fstream>
#include <set>

using namespace std;
using namespace NLMISC;
using namespace NLNET;
using namespace BuilderDecorFile;

namespace
{

/// The decorations in one DECOR:LIST message
const uint DecorChunk = 60;

string decorFileName(const string &region)
{
	return "decor_" + region + ".txt";
}

bool readWholeFile(const string &path, string &text)
{
	ifstream file(path.c_str(), ios::in | ios::binary);
	if (!file)
		return false;
	text.assign((istreambuf_iterator<char>(file)), istreambuf_iterator<char>());
	return true;
}

bool writeWholeFile(const string &path, const string &text)
{
	ofstream file(path.c_str(), ios::out | ios::binary | ios::trunc);
	if (!file)
		return false;
	file.write(text.data(), (streamsize)text.size());
	file.close();
	return !file.fail();
}

/// A copy of the file in <WriteFilesDirectory>/builder_backup/, the first time the file is changed in a run of the service
void backupOnce(const string &path)
{
	static set<string> done;
	if (!CFile::fileExists(path) || !done.insert(path).second)
		return;
	const string dir = IService::getInstance()->WriteFilesDirectory.toString() + "builder_backup/";
	CFile::createDirectoryTree(dir);
	const string backup = dir + CFile::getFilename(path) + NLMISC::toString(".%u.bak", (uint)CTime::getSecondsSince1970());
	if (CFile::copyFile(backup, path))
		nlinfo("Builder: copy of the original %s in %s", CFile::getFilename(path).c_str(), backup.c_str());
	else
		nlwarning("Builder: could not keep a copy of %s in %s", path.c_str(), backup.c_str());
}

CDecorMsg::SDecor toMsg(const SEntry &e)
{
	CDecorMsg::SDecor d;
	d.Id = e.Id;
	d.Sheet = e.Sheet;
	d.X = e.X;
	d.Y = e.Y;
	d.Z = e.Z;
	d.Yaw = e.Yaw;
	d.Pitch = e.Pitch;
	d.Roll = e.Roll;
	d.Scale = e.Scale;
	d.Color = (sint8)e.Color;
	d.Kind = e.IsLight ? 1 : 0;
	d.R = (uint8)e.R;
	d.G = (uint8)e.G;
	d.B = (uint8)e.B;
	d.Radius = e.Radius;
	d.Intensity = e.Intensity;
	d.Flicker = (uint8)e.Flicker;
	d.NightOnly = e.NightOnly;
	return d;
}

template <class T>
void sendDecorMsg(CCharacter &character, const char *name, T &msg)
{
	CMessage msgout("IMPULSION_ID");
	CEntityId id = character.getId();
	msgout.serial(id);
	CBitMemStream bms;
	if (!GenericMsgManager.pushNameToStream(name, bms))
	{
		nlwarning("Decor: msg name %s not found", name);
		return;
	}
	bms.serial(msg);
	msgout.serialBufferWithSize((uint8 *)bms.buffer(), bms.length());
	sendMessageViaMirror(NLNET::TServiceId(id.getDynamicId()), msgout);
}

} // anonymous namespace

CDecorManager &CDecorManager::instance()
{
	static CDecorManager manager;
	return manager;
}

string CDecorManager::writeDirectory()
{
	CConfigFile::CVar *enabled = IService::getInstance()->ConfigFile.getVarPtr("BuilderEnabled");
	CConfigFile::CVar *path = IService::getInstance()->ConfigFile.getVarPtr("BuilderPrimitivePath");
	if (!enabled || enabled->asInt() == 0 || !path || path->asString().empty())
		return string();
	return CPath::standardizePath(path->asString());
}

void CDecorManager::ensureLoaded()
{
	if (_Loaded)
		return;
	_Loaded = true;

	vector<string> names;
	builderAllRegions(names);
	const string dir = writeDirectory();
	uint total = 0;
	for (uint i = 0; i < names.size(); ++i)
	{
		SRegion &r = _Regions[names[i]];
		const string fileName = decorFileName(names[i]);
		r.Path = dir.empty() ? CPath::lookup(fileName, false, false, false) : dir + fileName;
		string text;
		if (!r.Path.empty() && CFile::fileExists(r.Path) && readWholeFile(r.Path, text))
		{
			vector<string> errors;
			r.File.parse(text, &errors);
			for (uint e = 0; e < errors.size(); ++e)
				nlwarning("Decor: %s %s (kept as it is)", fileName.c_str(), errors[e].c_str());
			const vector<SEntry> entries = r.File.entries();
			for (uint e = 0; e < entries.size(); ++e)
				_MaxId = max(_MaxId, (uint32)entries[e].Id);
			total += (uint)entries.size();
		}
		else
		{
			r.File.startNew();
		}
	}
	nlinfo("Decor: %u decorations read, builder write directory '%s'", total, dir.c_str());
}

CDecorManager::SRegion &CDecorManager::region(const string &name)
{
	ensureLoaded();
	return _Regions[name];
}

const SEntry *CDecorManager::find(uint32 id, string &regionName)
{
	ensureLoaded();
	for (map<string, SRegion>::iterator it = _Regions.begin(); it != _Regions.end(); ++it)
	{
		const SEntry *e = it->second.File.find(id);
		if (e)
		{
			regionName = it->first;
			return e;
		}
	}
	return NULL;
}

vector<SEntry> CDecorManager::entriesOf(const string &name)
{
	return region(name).File.entries();
}

uint32 CDecorManager::count(const string &name)
{
	return (uint32)region(name).File.numEntries();
}

bool CDecorManager::save(const string &name, string &error)
{
	SRegion &r = region(name);
	if (r.Path.empty())
	{
		error = "no place to write " + decorFileName(name) + " (config BuilderPrimitivePath)";
		return false;
	}
	backupOnce(r.Path);
	const string temp = r.Path + ".builder_tmp";
	if (!writeWholeFile(temp, r.File.write()) || !CFile::replaceFile(r.Path, temp))
	{
		CFile::deleteFile(temp);
		error = "cannot write " + r.Path;
		return false;
	}
	return true;
}

bool CDecorManager::add(const string &name, SEntry &entry, string &error)
{
	SRegion &r = region(name);
	entry.Id = ++_MaxId;
	if (!r.File.add(entry))
	{
		error = "decoration id in use";
		return false;
	}
	if (!save(name, error))
	{
		r.File.remove(entry.Id);
		--_MaxId;
		return false;
	}
	broadcastSet(name, entry);
	return true;
}

bool CDecorManager::update(const SEntry &entry, string &error)
{
	string name;
	const SEntry *old = find(entry.Id, name);
	if (!old)
	{
		error = "no decoration with that id";
		return false;
	}
	SRegion &r = region(name);
	const SEntry previous = *old;
	r.File.update(entry);
	if (!save(name, error))
	{
		r.File.update(previous);
		return false;
	}
	broadcastSet(name, entry);
	return true;
}

bool CDecorManager::remove(uint32 id, string &error)
{
	string name;
	const SEntry *old = find(id, name);
	if (!old)
	{
		error = "no decoration with that id";
		return false;
	}
	SRegion &r = region(name);
	const SEntry previous = *old;
	r.File.remove(id);
	if (!save(name, error))
	{
		r.File.add(previous);
		return false;
	}
	broadcastRemove(name, id);
	return true;
}

void CDecorManager::sendTo(CCharacter &character)
{
	if (!character.getEnterFlag())
		return;
	ensureLoaded();
	string error;
	const string name = builderRegionOfCharacter(&character, error);
	const vector<SEntry> entries = name.empty() ? vector<SEntry>() : entriesOf(name);

	// always at least one message: the first replaces what the client had
	size_t pos = 0;
	bool first = true;
	do
	{
		CDecorListMsg msg;
		msg.Replace = first;
		for (; pos < entries.size() && msg.Decors.size() < DecorChunk; ++pos)
			msg.Decors.push_back(toMsg(entries[pos]));
		sendDecorMsg(character, "DECOR:LIST", msg);
		first = false;
	} while (pos < entries.size());
}

void CDecorManager::broadcastSet(const string &name, const SEntry &entry)
{
	CDecorSetMsg msg;
	msg.Decor = toMsg(entry);
	const CPlayerManager::TMapPlayers &players = PlayerManager.getPlayers();
	for (CPlayerManager::TMapPlayers::const_iterator it = players.begin(); it != players.end(); ++it)
	{
		CCharacter *c = it->second.Player ? it->second.Player->getActiveCharacter() : NULL;
		string error;
		if (c && c->getEnterFlag() && builderRegionOfCharacter(c, error) == name)
			sendDecorMsg(*c, "DECOR:SET", msg);
	}
}

void CDecorManager::broadcastRemove(const string &name, uint32 id)
{
	CDecorRemoveMsg msg;
	msg.Id = id;
	const CPlayerManager::TMapPlayers &players = PlayerManager.getPlayers();
	for (CPlayerManager::TMapPlayers::const_iterator it = players.begin(); it != players.end(); ++it)
	{
		CCharacter *c = it->second.Player ? it->second.Player->getActiveCharacter() : NULL;
		string error;
		if (c && c->getEnterFlag() && builderRegionOfCharacter(c, error) == name)
			sendDecorMsg(*c, "DECOR:REMOVE", msg);
	}
}
