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
	// the 8 single, 28 pairs and 56 triples: listed ones give their colour, the others Umber
	uint32 listed = 0, total = 0;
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
		const CColorInfo &info = colorInfo(color);
		if (info.RecipeSize == colors.size() && std::vector<uint8>(info.Recipe, info.Recipe + info.RecipeSize) == colors)
			++listed;
		else
			EXPECT_EQ(13, color);
	}
	EXPECT_EQ(92u, total);
	EXPECT_EQ(32u, listed);

	uint8 color;
	EXPECT_EQ(MixOk, mixOf({ 3, 4 }, GradeBasic, color)); // turquoise and blue: unlisted
	EXPECT_EQ(13, color);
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
	// every pigment counts
	for (uint weak = 0; weak < 3; ++weak)
	{
		std::vector<CPigment> pigments = { CPigment(0, GradeSupreme), CPigment(1, GradeSupreme), CPigment(6, GradeSupreme) };
		pigments[weak].Grade = GradeChoice;
		EXPECT_EQ(MixGradeTooLow, mix(pigments, color));
	}
	// an unlisted triple and a pair have no grade to reach
	EXPECT_EQ(MixOk, mixOf({ 0, 2, 4 }, GradeBasic, color));
	EXPECT_EQ(13, color);
	EXPECT_EQ(MixOk, mixOf({ 0, 6 }, GradeBasic, color));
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
	// stripping: half of the dipping, rounded up
	EXPECT_EQ(5u, stripSeconds(10, 1));
	EXPECT_EQ(8u, stripSeconds(10, 2));
	EXPECT_EQ(18u, stripSeconds(10, 6));
	EXPECT_EQ(0u, stripSeconds(0, 1));
}

TEST(Dyeing, Fees)
{
	EXPECT_EQ(300u, grindFee(3));
	EXPECT_EQ(0u, mixFee(20));
	EXPECT_EQ(3000u, basicFee(250));
	EXPECT_EQ(12000u, advancedFee(250));
	EXPECT_EQ(3000u, stripFee(250));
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
