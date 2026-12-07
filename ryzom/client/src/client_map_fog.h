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

#ifndef CL_CLIENT_MAP_FOG_H
#define CL_CLIENT_MAP_FOG_H

#include "nel/misc/types_nl.h"
#include "nel/misc/bit_mem_stream.h"
#include <map>
#include <vector>

/**
 * Classic+ map fog of war, client side: the chunks of explored cells sent by the server
 * (see game_share/map_fog.h). Used by CFogOfWar to build the fog texture of a continent.
 */
class CClientMapFog
{
public:
	CClientMapFog() : _Enabled(false), _Generation(0) { }

	/// forget everything (leaving the game): fog is disabled until the next INIT
	void reset();

	/// MAP_FOG:INIT, replaces the store and enables the fog for this session
	void init(NLMISC::CBitMemStream &impulse);
	/// MAP_FOG:ADD, merges whole chunks
	void add(NLMISC::CBitMemStream &impulse);

	/// true once an INIT was received this session
	bool enabled() const { return _Enabled; }
	/// incremented each time the store changes
	uint32 generation() const { return _Generation; }

	/// is the cell explored
	bool isExplored(sint32 cellX, sint32 cellY) const;
	/// one chunk cache for sequential lookups
	struct CCache { CCache() : Key(0), Bits(nullptr), Valid(false) { } uint32 Key; const uint64 *Bits; bool Valid; };
	/// is the cell explored, with a one chunk cache for sequential lookups
	bool isExplored(sint32 cellX, sint32 cellY, CCache &cache) const;

private:
	struct CChunk { uint64 Bits[4]; };
	void read(NLMISC::CBitMemStream &impulse, bool replace);

	std::map<uint32, CChunk>	_Chunks;
	bool						_Enabled;
	uint32						_Generation;
};

extern CClientMapFog ClientMapFog;

#endif // CL_CLIENT_MAP_FOG_H
