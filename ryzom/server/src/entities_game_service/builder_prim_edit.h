// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2010  Winch Gate Property Limited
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

#ifndef RY_BUILDER_PRIM_EDIT_H
#define RY_BUILDER_PRIM_EDIT_H

/*
 * Dev builder tool: the in-place move of one npc_bot in the XML text of a World Editor primitive file.
 *
 * The files of the game are not rewritten through ligo (that would change their layout and every property it does not
 * know); only the PT and ANGLE tags of the one bot are replaced and every other byte of the text stays, line endings
 * included. A bot is found by the value of its alias child (<ALIAS VALUE="n"/>, the dynamic part of its alias, unique in
 * a file). The tags must have the exact form that ligo writes, otherwise nothing is changed and the reason is given.
 *
 * Only the standard library is used, so that the function can be tested without the service.
 */

#include <string>
#include <cstdio>
#include <cstring>

namespace BuilderPrimEdit
{

/// Position after the tag made of literals[0] number literals[1] number ... literals[nbNumbers], npos if text at pos is not that tag
inline size_t matchTag(const std::string &text, size_t pos, const char *const *literals, size_t nbNumbers)
{
	for (size_t i = 0; i <= nbNumbers; ++i)
	{
		const size_t len = strlen(literals[i]);
		if (pos > text.size() || text.compare(pos, len, literals[i]) != 0)
			return std::string::npos;
		pos += len;
		if (i == nbNumbers)
			break;
		const size_t start = pos;
		while (pos < text.size() && text[pos] != 0 && strchr("+-.0123456789eE", text[pos]))
			++pos;
		if (pos == start)
			return std::string::npos;
	}
	return pos;
}

inline size_t matchPt(const std::string &text, size_t pos)
{
	static const char *const literals[] = { "<PT X=\"", "\" Y=\"", "\" Z=\"", "\"/>" };
	return matchTag(text, pos, literals, 3);
}

inline size_t matchAngle(const std::string &text, size_t pos)
{
	static const char *const literals[] = { "<ANGLE VALUE=\"", "\"/>" };
	return matchTag(text, pos, literals, 1);
}

inline std::string formatFloat(double value)
{
	char buffer[64];
	snprintf(buffer, sizeof(buffer), "%.6f", value);
	return buffer;
}

/**
 * Move the npc_bot whose alias child has VALUE dynamicAlias: its PT becomes x y z and its ANGLE the heading (a bot
 * without ANGLE, which ligo does not write for 0, gets one when the heading is not 0).
 * \return false, with the reason in error and the text unchanged, if the bot is not found exactly once or if its tags
 * are not in the form that ligo writes
 */
inline bool moveBotInText(std::string &text, unsigned int dynamicAlias, double x, double y, double z, double heading, std::string &error)
{
	char needleBuffer[64];
	snprintf(needleBuffer, sizeof(needleBuffer), "<ALIAS VALUE=\"%u\"", dynamicAlias);
	const std::string needle = needleBuffer;

	size_t found = std::string::npos;
	unsigned int count = 0;
	for (size_t pos = text.find(needle); pos != std::string::npos; pos = text.find(needle, pos + 1))
	{
		found = pos;
		++count;
	}
	if (count != 1)
	{
		error = count == 0 ? "alias not found in the file" : "alias found more than once in the file";
		return false;
	}

	// the PT of the point that owns that alias child: the last one before it, with nothing but properties between
	const size_t pt = text.rfind("<PT ", found);
	if (pt == std::string::npos)
	{
		error = "the alias does not belong to a point";
		return false;
	}
	const std::string between = text.substr(pt, found - pt);
	size_t nbChild = 0;
	for (size_t p = between.find("<CHILD"); p != std::string::npos; p = between.find("<CHILD", p + 1))
		++nbChild;
	if (nbChild != 1 || between.find("</CHILD>") != std::string::npos || between.find("<CHILD TYPE=\"CPrimAlias\">") == std::string::npos)
	{
		error = "the alias does not belong to a point";
		return false;
	}
	// it must be an npc_bot
	{
		static const char classTag[] = "<NAME>class</NAME>";
		const size_t cls = between.find("<STRING>npc_bot</STRING>");
		size_t before = cls;
		while (before != std::string::npos && before > 0 && strchr(" \t\r\n", between[before - 1]))
			--before;
		if (cls == std::string::npos || before < sizeof(classTag) - 1 || between.compare(before - (sizeof(classTag) - 1), sizeof(classTag) - 1, classTag) != 0)
		{
			error = "the point is not an npc_bot";
			return false;
		}
	}

	const size_t ptEnd = matchPt(text, pt);
	if (ptEnd == std::string::npos)
	{
		error = "the PT tag is not in the form <PT X=\"..\" Y=\"..\" Z=\"..\"/>";
		return false;
	}
	size_t angle = ptEnd;
	while (angle < text.size() && strchr(" \t\r\n", text[angle]) && text[angle] != 0)
		++angle;
	size_t angleEnd = std::string::npos;
	if (text.compare(angle, 7, "<ANGLE ") == 0)
	{
		angleEnd = matchAngle(text, angle);
		if (angleEnd == std::string::npos || angleEnd > found)
		{
			error = "the ANGLE tag is not in the form <ANGLE VALUE=\"..\"/>";
			return false;
		}
	}

	const std::string newPt = "<PT X=\"" + formatFloat(x) + "\" Y=\"" + formatFloat(y) + "\" Z=\"" + formatFloat(z) + "\"/>";
	const std::string newAngle = "<ANGLE VALUE=\"" + formatFloat(heading) + "\"/>";

	// the angle first: the offsets of the PT stay valid
	if (angleEnd != std::string::npos)
	{
		text.replace(angle, angleEnd - angle, newAngle);
	}
	else if (heading != 0.0)
	{
		const size_t lineStart = text.rfind('\n', pt);
		std::string indent = lineStart == std::string::npos ? text.substr(0, pt) : text.substr(lineStart + 1, pt - lineStart - 1);
		if (indent.find_first_not_of(" \t") != std::string::npos)
			indent.clear();
		const std::string eol = text.compare(ptEnd, 2, "\r\n") == 0 ? "\r\n" : "\n";
		text.insert(ptEnd, eol + indent + newAngle);
	}
	text.replace(pt, ptEnd - pt, newPt);
	return true;
}

} // namespace BuilderPrimEdit

#endif // RY_BUILDER_PRIM_EDIT_H
