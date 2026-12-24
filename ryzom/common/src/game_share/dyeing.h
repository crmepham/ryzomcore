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

// Classic+ armour dyeing: the rules shared by the EGS and the client (palette, mixing, fees, sheet names).
// The palette and the numbers are generated from ryzom/tools/scripts/dye_palette.py.

#ifndef RY_DYEING_H
#define RY_DYEING_H

#include "nel/misc/types_nl.h"
#include "nel/misc/sheet_id.h"

#include <string>
#include <vector>

#include "dyeing_constants.h"

namespace DYEING
{
	/// no dye on an item
	const uint8 NoColor = 255;

	/// armour pieces dyed in one request (a full set)
	const uint32 MaxPieces = 6;
	/// bag stacks ground in one request
	const uint32 MaxGrindStacks = 8;
	/// pigments of one mix
	const uint32 MaxPigments = 3;
	/// recipes the Pigment Book keeps (a recipe: the different raw materials of one grinding); when it is full no more are learnt
	const uint32 MaxPigmentRecipes = 512;
	/// sheet ids of one DYEING:PIGMENT_RECIPES message
	const uint32 RecipeSheetsPerMessage = 64;
	/// flag of DYEING:PIGMENT_RECIPES: the recipes replace the list of the client, else they add to it
	const uint8 RecipesReplace = 1;

	/// actions of DYEING:RESULT
	enum TAction { ActionGrind = 0, ActionMix, ActionDye };

	enum TTier { TierBasic = 0, TierMixed, TierRare };

	/// grade of a pigment, that of the raw material (RM_CLASS_TYPE has the same order)
	enum TGrade { GradeBasic = 0, GradeFine, GradeChoice, GradeExcellent, GradeSupreme };

	struct CColorInfo
	{
		const char	*Key;			// "red", as in the sheet names
		uint8		Recipe[3];		// the basic pigment colours, sorted: the first recipe of the colour
		uint8		RecipeSize;
		TTier		Tier;
		uint8		R, G, B;
	};

	/// a combination of basic pigments and the colour it gives; a mixed colour has several
	struct CRecipe
	{
		uint8	Pigments[3];		// basic colours, sorted
		uint8	Size;
		uint8	Color;
	};

	/// \param index 0 to NbRecipes-1, by colour
	const CRecipe &recipe(uint32 index);

	/// a recipe on its own, whatever its place in the list: bit 1 << colour of each of its pigments. The Dye Book is saved like this
	uint8 recipeKey(const CRecipe &recipe);

	/// bytes of a set of recipes in DYEING:STATE, a bit per index
	const uint32 RecipeSetBytes = (NbRecipes + 7) / 8;

	/// \param color 0 to NbColors-1
	const CColorInfo &colorInfo(uint8 color);

	/// basic colours are applied by dipping, the others in the vat
	inline bool isBasicColor(uint8 color) { return color < NbBasicColors; }
	inline bool isAdvancedColor(uint8 color) { return color >= NbBasicColors && color < NbColors; }

	const char *gradeKey(TGrade grade);

	struct CPigment
	{
		CPigment(uint8 color = 0, TGrade grade = GradeBasic) : Color(color), Grade(grade) {}
		uint8	Color;		// basic colour
		TGrade	Grade;
	};

	enum TMixResult
	{
		MixOk = 0,
		MixInvalid,			// not 1 to 3 different basic colours
		MixGradeTooLow		// a rare colour with more than RareMaxLowPigments pigments below RareMinGrade
	};

	/** The dye that 1 to 3 different pigments give: every combination gives one.
	 *  \param color set unless the result is MixInvalid (with MixGradeTooLow it is the colour asked for) */
	TMixResult mix(const std::vector<CPigment> &pigments, uint8 &color);

	inline uint32 grindFee(uint32 pigments) { return GrindFeePerPigment * pigments; }
	inline uint32 mixFee(uint32 dyes) { return MixFeePerDye * dyes; }
	inline uint32 basicFee(uint32 quality) { return BasicFeeBase + BasicFeePerQuality * quality; }
	inline uint32 advancedFee(uint32 quality) { return AdvancedFeeBase + AdvancedFeePerQuality * quality; }
	/// the fee to dye a piece of this quality with this colour
	inline uint32 dyeFee(uint8 color, uint32 quality) { return isBasicColor(color) ? basicFee(quality) : advancedFee(quality); }

	/// seconds to dye several pieces together: the time of one piece, and half of it more for each other piece
	inline uint32 batchSeconds(uint32 pieceSeconds, uint32 pieces) { return pieces < 2 ? pieceSeconds : pieceSeconds + (pieceSeconds * (pieces - 1) + 1) / 2; }

	enum TSheetKind { SheetOther = 0, SheetPigment, SheetDye };

	struct CSheetInfo
	{
		CSheetInfo() : Kind(SheetOther), Color(NoColor), Grade(GradeBasic) {}
		TSheetKind	Kind;
		uint8		Color;
		TGrade		Grade;		// pigments only
	};

	/** "pigment_<colourkey>_<grade>.sitem" or "dye_<colourkey>.sitem" (the extension may be left out).
	 *  A pigment only has a basic colour. */
	bool parseSheetName(const std::string &name, CSheetInfo &info);

	/// the colour and grade of a sheet, false when it is neither a pigment nor a dye (cached)
	bool getSheetInfo(const NLMISC::CSheetId &sheet, CSheetInfo &info);

	std::string pigmentSheetName(uint8 basicColor, TGrade grade);
	std::string dyeSheetName(uint8 color);
}

#endif // RY_DYEING_H
