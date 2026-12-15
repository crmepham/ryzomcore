// Classic+: the icon of a companion ticket depends on the beast it holds.
//
// A companion is an item (ITEM_TYPE::COMPANION_TICKET), one item sheet for all of them. The client must choose the icon
// from the beast stored on the item, without opening the item info. The server therefore sends, in the ENCHANT leaf of
// the inventory slot (meaningless for a companion: it cannot be enchanted), the index of the beast in this table. The
// table is the file companion_ticket_icons.txt (data_common), read by the server and the client:
//
//    <creature sheet> <icon tga>      one entry per line, '#' starts a comment
//
// The index of an entry is its position (1 based) among the entries of the file. A table with a different order or
// content on the client and on the server gives wrong icons: keep the file in sync, only append new lines.
#ifndef RY_COMPANION_TICKET_ICONS_H
#define RY_COMPANION_TICKET_ICONS_H

#include "nel/misc/types_nl.h"
#include "nel/misc/sheet_id.h"
#include "nel/misc/path.h"
#include "nel/misc/file.h"
#include "nel/misc/common.h"
#include "nel/misc/debug.h"

#include <map>
#include <sstream>
#include <string>
#include <vector>

class CCompanionTicketIcons
{
public:
	/// biggest index: the ENCHANT leaf has 10 bits
	enum { MaxIndex = 1023 };

	static CCompanionTicketIcons &instance()
	{
		static CCompanionTicketIcons inst;
		return inst;
	}

	/// Index (1..MaxIndex) of a beast in the table, 0 if it is not in it. Loads the file on first use.
	uint getIndex(const NLMISC::CSheetId &beast)
	{
		load();
		std::map<NLMISC::CSheetId, uint>::const_iterator it = _Index.find(beast);
		return it == _Index.end() ? 0 : it->second;
	}

	/// Beast (creature sheet) of an index, Unknown if the index is 0 or unknown. Loads the file on first use.
	NLMISC::CSheetId getBeast(uint index)
	{
		load();
		return (index == 0 || index > _Beasts.size()) ? NLMISC::CSheetId::Unknown : _Beasts[index - 1];
	}

	/// Icon file of an index, empty if the index is 0 or unknown. Loads the file on first use.
	const std::string &getIcon(uint index)
	{
		load();
		static const std::string empty;
		return (index == 0 || index > _Icons.size()) ? empty : _Icons[index - 1];
	}

private:
	CCompanionTicketIcons() : _Loaded(false) {}

	void load()
	{
		if (_Loaded)
			return;
		_Loaded = true; // whatever happens: a missing file is reported once

		const std::string path = NLMISC::CPath::lookup("companion_ticket_icons.txt", false, false);
		NLMISC::CIFile file;
		if (path.empty() || !file.open(path, true))
		{
			nlwarning("COMPANION: companion_ticket_icons.txt not found, companion tickets keep the icon of their sheet");
			return;
		}

		char line[1024];
		while (!file.eof() && _Icons.size() < (size_t)MaxIndex)
		{
			file.getline(line, sizeof(line));
			std::string s = line;
			const std::string::size_type comment = s.find('#');
			if (comment != std::string::npos)
				s.resize(comment);
			std::istringstream words(s);
			std::string sheetName, iconName;
			if (!(words >> sheetName >> iconName))
				continue;

			_Icons.push_back(NLMISC::toLowerAscii(iconName));
			const NLMISC::CSheetId beast(NLMISC::toLowerAscii(sheetName));
			_Beasts.push_back(beast);
			if (beast == NLMISC::CSheetId::Unknown)
				nlwarning("COMPANION: companion_ticket_icons.txt: unknown creature sheet '%s'", sheetName.c_str());
			else
				_Index[beast] = (uint)_Icons.size();
		}
	}

	bool _Loaded;
	std::vector<std::string> _Icons;
	std::vector<NLMISC::CSheetId> _Beasts;
	std::map<NLMISC::CSheetId, uint> _Index;
};

#endif // RY_COMPANION_TICKET_ICONS_H
