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

#ifndef CL_ARMOUR_DYE_TEXTURE_H
#define CL_ARMOUR_DYE_TEXTURE_H

/** Classic+ armour dyes. The game data has 8 baked colours of each armour texture (_U1 to _U8); the textures of the
 *	colours _U9 to _U32 do not exist. They are made when they are first loaded, from the beige one (_U2), the user
 *	mask of the texture and the settings in armour_masks.bin (see ryzom/tools/scripts/build_armour_masks.py).
 *	Without that file, or without a mask for a texture, the beige texture is shown.
 */
void initArmourDyeTextures();

#endif // CL_ARMOUR_DYE_TEXTURE_H
