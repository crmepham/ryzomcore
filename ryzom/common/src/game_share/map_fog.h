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

#ifndef RY_MAP_FOG_H
#define RY_MAP_FOG_H

#include "nel/misc/types_nl.h"
#include <cmath>

/**
 * Classic+ map fog of war: the explored parts of the world, per character.
 *
 * The world (metres, as the client map and CEntityState / 1000) is cut into square cells of
 * MAP_FOG_CELL_SIZE metres on a grid aligned on (0, 0). Cells are grouped in chunks of
 * MAP_FOG_CHUNK_CELLS x MAP_FOG_CHUNK_CELLS; a chunk is a bitmask of 256 bits held in
 * MAP_FOG_CHUNK_WORDS uint64, bit (ly * 16 + lx) for the cell at (lx, ly) inside the chunk,
 * lx growing with x and ly growing with y. Only chunks with an explored cell exist.
 *
 * The EGS marks the cells around the player, saves the chunks with the character and sends them
 * to the client: MAP_FOG:INIT on entering the game (all chunks), MAP_FOG:ADD when cells are newly
 * explored (the changed chunks, whole). Both carry the same body:
 *   std::vector<uint32> keys;  std::vector<uint64> bits;   (serialCont each, in that order)
 * with bits.size() == keys.size() * MAP_FOG_CHUNK_WORDS, chunk i in bits[i*4 .. i*4+3].
 */

static const float  MAP_FOG_CELL_SIZE = 32.f;		// metres
static const sint32 MAP_FOG_CHUNK_CELLS = 16;		// cells on a side of a chunk
static const uint32 MAP_FOG_CHUNK_WORDS = 4;		// uint64 in a chunk (16 * 16 bits)
static const float  MAP_FOG_REVEAL_RADIUS = 100.f;	// metres explored around the player

/// cell coordinates of a world position (metres)
inline sint32 mapFogCell(float metres)
{
	return (sint32)std::floor(metres / MAP_FOG_CELL_SIZE);
}

/// chunk coordinate of a cell coordinate (floor division)
inline sint32 mapFogChunkOfCell(sint32 cell)
{
	return cell >= 0 ? cell / MAP_FOG_CHUNK_CELLS : -((-cell + MAP_FOG_CHUNK_CELLS - 1) / MAP_FOG_CHUNK_CELLS);
}

/// key of a chunk: x in the low 16 bits, y in the high 16 bits, both as sint16
inline uint32 mapFogChunkKey(sint32 chunkX, sint32 chunkY)
{
	return (uint32)(uint16)(sint16)chunkX | ((uint32)(uint16)(sint16)chunkY << 16);
}

inline sint32 mapFogChunkKeyX(uint32 key) { return (sint32)(sint16)(uint16)(key & 0xffff); }
inline sint32 mapFogChunkKeyY(uint32 key) { return (sint32)(sint16)(uint16)(key >> 16); }

/// bit index of a cell inside its chunk (0..255): word = index / 64, bit = index % 64
inline uint32 mapFogBitIndex(sint32 cellX, sint32 cellY)
{
	sint32 lx = cellX - mapFogChunkOfCell(cellX) * MAP_FOG_CHUNK_CELLS;
	sint32 ly = cellY - mapFogChunkOfCell(cellY) * MAP_FOG_CHUNK_CELLS;
	return (uint32)(ly * MAP_FOG_CHUNK_CELLS + lx);
}

#endif // RY_MAP_FOG_H
