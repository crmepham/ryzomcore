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

#include "stdpch.h"
#include "client_map_fog.h"
#include "game_share/map_fog.h"

CClientMapFog ClientMapFog;

void CClientMapFog::reset()
{
	_Chunks.clear();
	_Enabled = false;
	++_Generation;
}

void CClientMapFog::read(NLMISC::CBitMemStream &impulse, bool replace)
{
	std::vector<uint32> keys;
	std::vector<uint64> bits;
	impulse.serialCont(keys);
	impulse.serialCont(bits);

	if (replace)
		_Chunks.clear();

	// ignore a malformed body
	if (bits.size() >= keys.size() * MAP_FOG_CHUNK_WORDS)
	{
		for (size_t i = 0; i < keys.size(); ++i)
		{
			CChunk &chunk = _Chunks[keys[i]];
			for (uint w = 0; w < MAP_FOG_CHUNK_WORDS; ++w)
				chunk.Bits[w] = bits[i * MAP_FOG_CHUNK_WORDS + w];
		}
	}
	++_Generation;
}

void CClientMapFog::init(NLMISC::CBitMemStream &impulse)
{
	read(impulse, true);
	_Enabled = true;
}

void CClientMapFog::add(NLMISC::CBitMemStream &impulse)
{
	read(impulse, false);
}

bool CClientMapFog::isExplored(sint32 cellX, sint32 cellY) const
{
	CCache cache;
	return isExplored(cellX, cellY, cache);
}

bool CClientMapFog::isExplored(sint32 cellX, sint32 cellY, CCache &cache) const
{
	sint32 cx = mapFogChunkOfCell(cellX);
	sint32 cy = mapFogChunkOfCell(cellY);
	if (cx < -32768 || cx > 32767 || cy < -32768 || cy > 32767)
		return false;
	uint32 key = mapFogChunkKey(cx, cy);
	if (!cache.Valid || key != cache.Key)
	{
		cache.Valid = true;
		cache.Key = key;
		std::map<uint32, CChunk>::const_iterator it = _Chunks.find(key);
		cache.Bits = (it != _Chunks.end()) ? it->second.Bits : nullptr;
	}
	if (cache.Bits == nullptr)
		return false;
	uint32 index = mapFogBitIndex(cellX, cellY);
	return ((cache.Bits[index / 64] >> (index % 64)) & 1) != 0;
}
