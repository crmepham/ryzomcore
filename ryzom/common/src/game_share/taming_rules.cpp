// Classic+ Taming: the rules of what can be tamed, shared by the server and the client (see taming_rules.h).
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
#include "taming_rules.h"

namespace TAMING
{
	//-----------------------------------------------
	// beastClass: the races of the fauna by what they eat (the creature sheets name them the same way: ch... herbivores,
	// cc... carnivores). The kitins, the goo, the flora and the animals of the players are not tameable.
	//-----------------------------------------------
	TBeastClass beastClass(EGSPD::CPeople::TPeople race)
	{
		switch (race)
		{
		case EGSPD::CPeople::Arma:
		case EGSPD::CPeople::Bul:
		case EGSPD::CPeople::Capryni:
		case EGSPD::CPeople::Dag:
		case EGSPD::CPeople::Kakty:
		case EGSPD::CPeople::Mektoub:
		case EGSPD::CPeople::Ryzoholo:
		case EGSPD::CPeople::Vampignon:
		case EGSPD::CPeople::Estrasson:
		case EGSPD::CPeople::Filin:
		case EGSPD::CPeople::Cute:
		case EGSPD::CPeople::Kazoar:
		case EGSPD::CPeople::Lightbird:
		case EGSPD::CPeople::race_h1:
		case EGSPD::CPeople::race_h2:
		case EGSPD::CPeople::race_h3:
		case EGSPD::CPeople::race_h4:
		case EGSPD::CPeople::race_h5:
		case EGSPD::CPeople::race_h6:
		case EGSPD::CPeople::race_h7:
		case EGSPD::CPeople::race_h8:
		case EGSPD::CPeople::race_h9:
		case EGSPD::CPeople::race_h10:
		case EGSPD::CPeople::race_h11:
		case EGSPD::CPeople::race_h12:
			return Herbivore;

		case EGSPD::CPeople::Chonari:
		case EGSPD::CPeople::Cococlaw:
		case EGSPD::CPeople::Hachtaha:
		case EGSPD::CPeople::Varinx:
		case EGSPD::CPeople::Zerx:
		case EGSPD::CPeople::Jungler:
		case EGSPD::CPeople::Regus:
		case EGSPD::CPeople::Diranak:
		case EGSPD::CPeople::Ryzerb:
		case EGSPD::CPeople::Ryzoholok:
		case EGSPD::CPeople::Gibbai:
		case EGSPD::CPeople::Frahar:
		case EGSPD::CPeople::Yber:
		case EGSPD::CPeople::race_c1:
		case EGSPD::CPeople::race_c2:
		case EGSPD::CPeople::race_c3:
		case EGSPD::CPeople::race_c4:
		case EGSPD::CPeople::race_c6:
		case EGSPD::CPeople::race_c7:
			return Carnivore;

		default:
			// race_c5 and Pucetron are kitin, the packers and mounts belong to the players
			return NotTameable;
		}
	}

	//-----------------------------------------------
	// isTameableFaunaSheetName: only ordinary fauna sheets ("ch..." herbivores, "cc..." carnivores and "cb..." birds; the "cd..."
	// sheets stay untameable): no npc, no pet ("c_..."), no named creature or boss. The fauna sheet names end with a level code
	// (cbajb7.creature): 1 to 4 are the ordinary creatures; 5 the named ones, 6 a few special ones, 7 the bosses, 8 the invasion
	// ones (Slayer, Destroyer), 9 Tenwo: none of those is tameable (also their variants, cclgf5_a.creature; the other names,
	// chonari_des_lvl_01.creature, have no level code there).
	//-----------------------------------------------
	bool isTameableFaunaSheetName(const std::string &sheetName)
	{
		if (sheetName.size() < 3 || sheetName[0] != 'c' || (sheetName[1] != 'h' && sheetName[1] != 'c' && sheetName[1] != 'b'))
			return false;
		if (sheetName.size() > 5 && sheetName[5] >= '5' && sheetName[5] <= '9')
			return false;
		return true;
	}
}
