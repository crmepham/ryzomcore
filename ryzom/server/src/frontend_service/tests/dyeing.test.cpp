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

// Classic+ armour dyeing: the rules of game_share/dyeing.h.

#include <gtest/gtest.h>

#include "nel/misc/types_nl.h"

#include <set>
#include <string>
#include <vector>

#include "game_share/dyeing.h"

using namespace DYEING;

namespace /* anonymous */ {

// the colour of the pigments of these basic colours, all of one grade
TMixResult mixOf(const std::vector<uint8> &colors, TGrade grade, uint8 &color)
{
	std::vector<CPigment> pigments;
	for (uint i = 0; i < colors.size(); ++i)
		pigments.push_back(CPigment(colors[i], grade));
	return mix(pigments, color);
}

TEST(Dyeing, Palette)
{
	std::set<std::string> keys;
	uint32 tiers[3] = { 0, 0, 0 };
	for (uint8 c = 0; c < NbColors; ++c)
	{
		keys.insert(colorInfo(c).Key);
		++tiers[colorInfo(c).Tier];
		EXPECT_EQ(colorInfo(c).Tier == TierBasic, isBasicColor(c));
		EXPECT_EQ(!isBasicColor(c), isAdvancedColor(c));
		EXPECT_EQ(colorInfo(c).Tier == TierRare, colorInfo(c).RecipeSize == 3);
	}
	EXPECT_EQ(32u, keys.size());
	EXPECT_EQ(8u, tiers[TierBasic]);
	EXPECT_EQ(16u, tiers[TierMixed]);
	EXPECT_EQ(8u, tiers[TierRare]);
}

TEST(Dyeing, EveryRecipe)
{
	for (uint8 c = 0; c < NbColors; ++c)
	{
		const CColorInfo &info = colorInfo(c);
		std::vector<uint8> recipe(info.Recipe, info.Recipe + info.RecipeSize);
		uint8 color = NoColor;
		EXPECT_EQ(MixOk, mixOf(recipe, GradeSupreme, color));
		EXPECT_EQ(c, color);
		// the order of the pigments does not matter
		std::vector<uint8> reversed(recipe.rbegin(), recipe.rend());
		EXPECT_EQ(MixOk, mixOf(reversed, GradeExcellent, color));
		EXPECT_EQ(c, color);
	}
}

TEST(Dyeing, EveryCombination)
{
	// the 8 single, 28 pairs and 56 triples: each has exactly one recipe. Basic and rare colours have one recipe, mixed ones several
	uint32 total = 0;
	uint32 count[NbColors] = { 0 };
	for (uint set = 1; set < 256; ++set)
	{
		std::vector<uint8> colors;
		for (uint8 c = 0; c < 8; ++c)
			if (set & (1 << c))
				colors.push_back(c);
		if (colors.size() > 3)
			continue;
		++total;
		uint8 color = NoColor;
		const TMixResult result = mixOf(colors, GradeSupreme, color);
		EXPECT_EQ(MixOk, result);
		ASSERT_LT(color, NbColors);
		++count[color];
		uint32 found = 0;
		for (uint32 r = 0; r < NbRecipes; ++r)
			if (std::vector<uint8>(recipe(r).Pigments, recipe(r).Pigments + recipe(r).Size) == colors)
			{
				++found;
				EXPECT_EQ(color, recipe(r).Color);
			}
		EXPECT_EQ(1u, found);
	}
	EXPECT_EQ(92u, total);
	EXPECT_EQ(92u, NbRecipes);
	for (uint8 c = 0; c < NbColors; ++c)
	{
		if (colorInfo(c).Tier == TierMixed)
			EXPECT_GE(count[c], 3u);
		else
			EXPECT_EQ(1u, count[c]);
	}

	uint8 color;
	EXPECT_EQ(MixOk, mixOf({ 3, 4 }, GradeBasic, color)); // turquoise and blue: sky
	EXPECT_EQ(19, color);
	EXPECT_EQ(MixOk, mixOf({ 6, 0 }, GradeBasic, color)); // white and red: rose
	EXPECT_EQ(8, color);
}

TEST(Dyeing, InvalidMixes)
{
	uint8 color;
	EXPECT_EQ(MixInvalid, mixOf({}, GradeSupreme, color));
	EXPECT_EQ(MixInvalid, mixOf({ 0, 1, 2, 3 }, GradeSupreme, color));
	EXPECT_EQ(MixInvalid, mixOf({ 4, 4 }, GradeSupreme, color));
	EXPECT_EQ(MixInvalid, mixOf({ 0, 6, 0 }, GradeSupreme, color));
	EXPECT_EQ(MixInvalid, mixOf({ 8 }, GradeSupreme, color)); // not a basic colour
	std::vector<CPigment> sameColor = { CPigment(2, GradeBasic), CPigment(2, GradeFine) };
	EXPECT_EQ(MixInvalid, mix(sameColor, color));
}

TEST(Dyeing, RareNeedsExcellentPigments)
{
	uint8 color = NoColor;
	EXPECT_EQ(MixGradeTooLow, mixOf({ 0, 1, 6 }, GradeChoice, color));
	EXPECT_EQ(24, color);
	EXPECT_EQ(MixOk, mixOf({ 0, 1, 6 }, GradeExcellent, color));
	// one pigment may be lower, whichever it is, but not two
	for (uint weak = 0; weak < 3; ++weak)
	{
		std::vector<CPigment> pigments = { CPigment(0, GradeSupreme), CPigment(1, GradeExcellent), CPigment(6, GradeSupreme) };
		pigments[weak].Grade = GradeBasic;
		EXPECT_EQ(MixOk, mix(pigments, color));
		EXPECT_EQ(24, color);
		pigments[(weak + 1) % 3].Grade = GradeChoice;
		EXPECT_EQ(MixGradeTooLow, mix(pigments, color));
	}
	// green, turquoise and violet materials are Fine at best: every rare colour can still be made
	for (uint8 c = 0; c < NbColors; ++c)
	{
		if (colorInfo(c).Tier != TierRare)
			continue;
		std::vector<CPigment> pigments;
		for (uint i = 0; i < 3; ++i)
		{
			const uint8 p = colorInfo(c).Recipe[i];
			pigments.push_back(CPigment(p, p == 2 || p == 3 || p == 5 ? GradeFine : GradeSupreme));
		}
		EXPECT_EQ(MixOk, mix(pigments, color));
		EXPECT_EQ(c, color);
	}
	// a triple of a mixed colour and a pair have no grade to reach
	EXPECT_EQ(MixOk, mixOf({ 0, 2, 4 }, GradeBasic, color));
	EXPECT_EQ(13, color);
	EXPECT_EQ(MixOk, mixOf({ 0, 6 }, GradeBasic, color));
}

TEST(Dyeing, RecipeKeys)
{
	// the Dye Book tells the recipes apart by their keys
	std::vector<bool> used(256, false);
	for (uint32 r = 0; r < NbRecipes; ++r)
	{
		const uint8 key = recipeKey(recipe(r));
		EXPECT_FALSE(used[key]) << r;
		used[key] = true;
	}
	EXPECT_EQ(1, recipeKey(recipe(0)));
	const CRecipe redBlack = { { 0, 7, 0 }, 2, 9 };
	EXPECT_EQ(129, recipeKey(redBlack));
}

TEST(Dyeing, Times)
{
	// each piece after the first takes half as long again
	EXPECT_EQ(10u, batchSeconds(10, 0));
	EXPECT_EQ(10u, batchSeconds(10, 1));
	EXPECT_EQ(15u, batchSeconds(10, 2));
	EXPECT_EQ(35u, batchSeconds(10, 6));
	EXPECT_EQ(3600u, batchSeconds(3600, 1));
	EXPECT_EQ(12600u, batchSeconds(3600, 6));
}

TEST(Dyeing, Fees)
{
	EXPECT_EQ(300u, grindFee(3));
	EXPECT_EQ(0u, mixFee(20));
	EXPECT_EQ(3000u, basicFee(250));
	EXPECT_EQ(12000u, advancedFee(250));
	EXPECT_EQ(510u, dyeFee(7, 1));
	EXPECT_EQ(2040u, dyeFee(8, 1));
}

TEST(Dyeing, SheetNames)
{
	CSheetInfo info;
	for (uint8 c = 0; c < NbColors; ++c)
	{
		ASSERT_TRUE(parseSheetName(dyeSheetName(c), info));
		EXPECT_EQ(SheetDye, info.Kind);
		EXPECT_EQ(c, info.Color);
	}
	for (uint8 c = 0; c < NbBasicColors; ++c)
	{
		for (uint g = 0; g < NbGrades; ++g)
		{
			ASSERT_TRUE(parseSheetName(pigmentSheetName(c, (TGrade)g), info));
			EXPECT_EQ(SheetPigment, info.Kind);
			EXPECT_EQ(c, info.Color);
			EXPECT_EQ((TGrade)g, info.Grade);
		}
	}
	EXPECT_EQ("pigment_red_basic.sitem", pigmentSheetName(0, GradeBasic));
	EXPECT_EQ("dye_slate.sitem", dyeSheetName(31));
	EXPECT_TRUE(parseSheetName("Dye_Red", info));

	const char *others[] = { "", "dye_", "dye_pink.sitem", "dye_red.sbrick", "pigment_rose_basic.sitem",
		"pigment_red.sitem", "pigment_red_great.sitem", "pigment_red_basic_x.sitem", "m0001dxacb01.sitem" };
	for (uint i = 0; i < sizeof(others) / sizeof(others[0]); ++i)
	{
		EXPECT_FALSE(parseSheetName(others[i], info)) << others[i];
		EXPECT_EQ(SheetOther, info.Kind);
	}
}

} /* anonymous namespace */

/* end of file */
