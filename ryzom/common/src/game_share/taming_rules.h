// Classic+ Taming: the rules of what can be tamed, shared by the server (the Tame action) and the client (the Bestiary).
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

#ifndef RY_TAMING_RULES_H
#define RY_TAMING_RULES_H

#include "nel/misc/types_nl.h"
#include "people.h"

#include <string>

namespace TAMING
{
	enum TBeastClass
	{
		NotTameable = 0,
		Herbivore,
		Carnivore
	};

	/// the class of a creature race, NotTameable for anything but the herbivores and carnivores of the fauna (no kitin, goo, flora)
	TBeastClass beastClass(EGSPD::CPeople::TPeople race);

	/// true when the name of a creature sheet ("chdfa1.creature", lowercase, with or without the extension) is one of an ordinary
	/// fauna creature the Tame action accepts: "ch" herbivores, "cc" carnivores, "cb" birds, and not a level code 5 to 9 (named
	/// creatures, bosses, invasion creatures) at index 5. This is not enough alone: the race must also have a beast class.
	bool isTameableFaunaSheetName(const std::string &sheetName);
}

#endif // RY_TAMING_RULES_H
