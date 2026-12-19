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

#ifndef RY_BUILDER_DECOR_H
#define RY_BUILDER_DECOR_H

#include "builder_decor_file.h"

class CCharacter;

/**
 * Classic+ decorations: static item models placed in the world with the dev Builder and shown to every player.
 *
 * One text file per builder region, decor_<region>.txt (same region names as builder_<region>.primitive, see builder_tool.cpp
 * and builder_decor_file.h for the format). Every file is read once, the first time it is needed (a player enters the game or
 * a builder command runs), from the place the builder writes (BuilderPrimitivePath of the service config) when the shard has
 * one, else where CPath finds it (the primitives search paths). The decorations are kept in memory; the builder commands
 * (builder_tool.cpp, builderDecor*) change them, write the file of the region (a temporary file that replaces it, the
 * first change of a file in a run of the service keeps a copy in <WriteFilesDirectory>/builder_backup/) and tell the
 * players that are in that region (messages DECOR:SET and DECOR:REMOVE). A player gets the decorations of its region
 * (DECOR:LIST, in chunks) when it enters the game and when it changes region. Showing them does not need BuilderEnabled.
 */
class CDecorManager
{
public:
	static CDecorManager &instance();

	/// Read the files of all the regions, once
	void ensureLoaded();

	/// The decoration of that id and the region that has it, NULL if none
	const BuilderDecorFile::SEntry *find(uint32 id, std::string &region);

	/// The decorations of a region
	std::vector<BuilderDecorFile::SEntry> entriesOf(const std::string &region);

	/// The number of decorations of a region
	uint32 count(const std::string &region);

	/// Add a decoration (its Id is chosen here) and write the file; false with the reason in error if it could not be saved
	bool add(const std::string &region, BuilderDecorFile::SEntry &entry, std::string &error);

	/// Replace the decoration of that id (it stays in its region) and write the file
	bool update(const BuilderDecorFile::SEntry &entry, std::string &error);

	/// Delete a decoration and write the file
	bool remove(uint32 id, std::string &error);

	/// Send the decorations of the region of the character (DECOR:LIST); an empty list when it has no region
	void sendTo(CCharacter &character);

	/// The directory the builder writes to (the config of the shard), empty if the shard has none
	static std::string writeDirectory();

private:
	CDecorManager() : _Loaded(false), _MaxId(0) {}

	struct SRegion
	{
		std::string Path; // where the file is or will be written, empty if there is none
		BuilderDecorFile::CDecorFile File;
	};

	SRegion &region(const std::string &name);
	bool save(const std::string &name, std::string &error);
	void broadcastSet(const std::string &region, const BuilderDecorFile::SEntry &entry);
	void broadcastRemove(const std::string &region, uint32 id);

	bool _Loaded;
	uint32 _MaxId;
	std::map<std::string, SRegion> _Regions;
};

/// The builder region of the place of a character ("fyros", "indoors_matis"...), empty with the reason in error if it has none
std::string builderRegionOfCharacter(CCharacter *character, std::string &error);

/// The names of all the builder regions (the continents that have one, and the shared interiors)
void builderAllRegions(std::vector<std::string> &regions);

/// The builder region given by name ("fyros", "indoors_tryker"), empty if it is not one
std::string builderRegionNamed(const std::string &name);

#endif // RY_BUILDER_DECOR_H
