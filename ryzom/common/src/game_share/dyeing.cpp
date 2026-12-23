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
#include "dyeing.h"

#include "nel/misc/common.h"
#include "nel/misc/string_common.h"

#include <algorithm>
#include <map>

using namespace std;
using namespace NLMISC;

namespace DYEING
{

static const CColorInfo Palette[] =
{
#include "dyeing_palette.inl"
};

static const char *GradeKeys[] =
{
#include "dyeing_grades.inl"
};

//-----------------------------------------------------------------------------
const CColorInfo &colorInfo(uint8 color)
{
	nlassert(color < NbColors);
	return Palette[color];
}

//-----------------------------------------------------------------------------
const char *gradeKey(TGrade grade)
{
	nlassert((uint32)grade < NbGrades);
	return GradeKeys[grade];
}

//-----------------------------------------------------------------------------
TMixResult mix(const vector<CPigment> &pigments, uint8 &color)
{
	if (pigments.empty() || pigments.size() > MaxPigments)
		return MixInvalid;

	uint8 recipe[MaxPigments] = { 0, 0, 0 };
	bool allGood = true;
	for (uint i = 0; i < pigments.size(); ++i)
	{
		if (pigments[i].Color >= NbBasicColors || (uint32)pigments[i].Grade >= NbGrades)
			return MixInvalid;
		recipe[i] = pigments[i].Color;
		allGood = allGood && (uint32)pigments[i].Grade >= RareMinGrade;
	}
	sort(recipe, recipe + pigments.size());
	for (uint i = 1; i < pigments.size(); ++i)
	{
		if (recipe[i] == recipe[i - 1])
			return MixInvalid;
	}

	color = (uint8)UnlistedColor;
	for (uint c = 0; c < NbColors; ++c)
	{
		if (Palette[c].RecipeSize == pigments.size() && equal(recipe, recipe + pigments.size(), Palette[c].Recipe))
		{
			color = (uint8)c;
			break;
		}
	}
	return (Palette[color].Tier == TierRare && !allGood) ? MixGradeTooLow : MixOk;
}

//-----------------------------------------------------------------------------
bool parseSheetName(const string &sheetName, CSheetInfo &info)
{
	info = CSheetInfo();
	string name = toLowerAscii(sheetName);
	const string extension = ".sitem";
	if (name.size() > extension.size() && name.compare(name.size() - extension.size(), extension.size(), extension) == 0)
		name.resize(name.size() - extension.size());

	if (name.compare(0, 4, "dye_") == 0)
	{
		const string key = name.substr(4);
		for (uint c = 0; c < NbColors; ++c)
		{
			if (key == Palette[c].Key)
			{
				info.Kind = SheetDye;
				info.Color = (uint8)c;
				return true;
			}
		}
	}
	else if (name.compare(0, 8, "pigment_") == 0)
	{
		for (uint c = 0; c < NbBasicColors; ++c)
		{
			for (uint g = 0; g < NbGrades; ++g)
			{
				if (name == string("pigment_") + Palette[c].Key + "_" + GradeKeys[g])
				{
					info.Kind = SheetPigment;
					info.Color = (uint8)c;
					info.Grade = (TGrade)g;
					return true;
				}
			}
		}
	}
	return false;
}

//-----------------------------------------------------------------------------
bool getSheetInfo(const CSheetId &sheet, CSheetInfo &info)
{
	info = CSheetInfo();
	if (sheet == CSheetId::Unknown)
		return false;

	static map<uint32, CSheetInfo> cache;
	map<uint32, CSheetInfo>::const_iterator it = cache.find(sheet.asInt());
	if (it == cache.end())
	{
		CSheetInfo parsed;
		parseSheetName(sheet.toString(), parsed);
		it = cache.insert(make_pair(sheet.asInt(), parsed)).first;
	}
	info = it->second;
	return info.Kind != SheetOther;
}

//-----------------------------------------------------------------------------
string pigmentSheetName(uint8 basicColor, TGrade grade)
{
	nlassert(basicColor < NbBasicColors);
	return string("pigment_") + Palette[basicColor].Key + "_" + gradeKey(grade) + ".sitem";
}

//-----------------------------------------------------------------------------
string dyeSheetName(uint8 color)
{
	return string("dye_") + colorInfo(color).Key + ".sitem";
}

}
