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
#include <cctype>
#include <cstdio>
#include <cstring>
#include <vector>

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


/// One <CHILD ...>...</CHILD> element of the text: where it starts, where it ends (after the closing tag), the index of its parent (-1 for none)
struct CElement
{
	size_t Start, End;
	int Parent;
};

/// All the CHILD elements of the text, false if their tags do not nest
inline bool listElements(const std::string &text, std::vector<CElement> &elements)
{
	std::vector<int> stack;
	size_t pos = 0;
	while (true)
	{
		const size_t open = text.find("<CHILD ", pos);
		const size_t close = text.find("</CHILD>", pos);
		if (open == std::string::npos && close == std::string::npos)
			break;
		if (open != std::string::npos && (close == std::string::npos || open < close))
		{
			CElement e;
			e.Start = open;
			e.End = std::string::npos;
			e.Parent = stack.empty() ? -1 : stack.back();
			const size_t tagEnd = text.find('>', open);
			if (tagEnd == std::string::npos)
				return false;
			elements.push_back(e);
			if (text[tagEnd - 1] == '/')
				elements.back().End = tagEnd + 1; // <CHILD .../>
			else
				stack.push_back((int)elements.size() - 1);
			pos = tagEnd + 1;
		}
		else
		{
			if (stack.empty())
				return false;
			elements[stack.back()].End = close + 8;
			stack.pop_back();
			pos = close + 8;
		}
	}
	return stack.empty();
}

/// The class of an element: its first <NAME>class</NAME><STRING>x</STRING> before its first child, empty if none
inline std::string elementClass(const std::string &text, const std::vector<CElement> &elements, size_t index)
{
	size_t limit = elements[index].End;
	for (size_t i = index + 1; i < elements.size() && elements[i].Start < elements[index].End; ++i)
	{
		if (elements[i].Parent == (int)index)
		{
			limit = elements[i].Start;
			break;
		}
	}
	static const char tag[] = "<NAME>class</NAME>";
	const size_t n = text.find(tag, elements[index].Start);
	if (n == std::string::npos || n >= limit)
		return std::string();
	size_t p = n + sizeof(tag) - 1;
	while (p < text.size() && strchr(" \t\r\n", text[p]) && text[p] != 0)
		++p;
	if (text.compare(p, 8, "<STRING>") != 0)
		return std::string();
	const size_t end = text.find("</STRING>", p);
	return end == std::string::npos ? std::string() : text.substr(p + 8, end - p - 8);
}

/**
 * Remove the npc_bot whose alias child has VALUE dynamicAlias: its element, and the npc_group around it when it is the only
 * bot of that group. The lines of the removed element (with their indentation) go, every other byte stays.
 * \return false, with the reason in error and the text unchanged, if the bot is not found exactly once as an npc_bot point
 */
inline bool removeBotInText(std::string &text, unsigned int dynamicAlias, std::string &error)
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

	std::vector<CElement> elements;
	if (!listElements(text, elements))
	{
		error = "the CHILD tags of the file do not nest";
		return false;
	}
	// the innermost element around the alias is the alias child, its parent the point
	int alias = -1;
	for (size_t i = 0; i < elements.size(); ++i)
	{
		if (elements[i].Start < found && found < elements[i].End)
			alias = (int)i; // elements are in file order, the last one that contains it is the innermost
	}
	if (alias < 0 || text.compare(elements[alias].Start, 25, "<CHILD TYPE=\"CPrimAlias\">") != 0 || elements[alias].Parent < 0)
	{
		error = "the alias does not belong to a point";
		return false;
	}
	const int bot = elements[alias].Parent;
	if (text.compare(elements[bot].Start, 25, "<CHILD TYPE=\"CPrimPoint\">") != 0 || elementClass(text, elements, bot) != "npc_bot")
	{
		error = "the alias does not belong to an npc_bot point";
		return false;
	}

	// the group around it goes too when this is its only bot
	int target = bot;
	const int group = elements[bot].Parent;
	if (group >= 0 && elementClass(text, elements, group) == "npc_group")
	{
		unsigned int nbPoints = 0;
		for (size_t i = group + 1; i < elements.size() && elements[i].Start < elements[group].End; ++i)
		{
			if (elements[i].Parent == group && text.compare(elements[i].Start, 25, "<CHILD TYPE=\"CPrimPoint\">") == 0)
				++nbPoints;
		}
		if (nbPoints == 1)
			target = group;
	}

	size_t from = elements[target].Start;
	size_t to = elements[target].End;
	// whole lines when the element is alone on them
	size_t lineStart = from;
	while (lineStart > 0 && (text[lineStart - 1] == ' ' || text[lineStart - 1] == '\t'))
		--lineStart;
	size_t lineEnd = to;
	if (text.compare(lineEnd, 2, "\r\n") == 0)
		lineEnd += 2;
	else if (lineEnd < text.size() && text[lineEnd] == '\n')
		lineEnd += 1;
	if ((lineStart == 0 || text[lineStart - 1] == '\n') && lineEnd != to)
	{
		from = lineStart;
		to = lineEnd;
	}
	text.erase(from, to - from);
	return true;
}

/// The text escaped for an XML element content
inline std::string xmlEscape(const std::string &s)
{
	std::string r;
	for (size_t i = 0; i < s.size(); ++i)
	{
		switch (s[i])
		{
		case '&': r += "&amp;"; break;
		case '<': r += "&lt;"; break;
		case '>': r += "&gt;"; break;
		case '"': r += "&quot;"; break;
		default: r += s[i];
		}
	}
	return r;
}

/// The reverse of xmlEscape (the entities that it writes)
inline std::string xmlUnescape(const std::string &s)
{
	static const char *const names[] = { "&amp;", "&lt;", "&gt;", "&quot;", "&apos;" };
	static const char chars[] = { '&', '<', '>', '"', '\'' };
	std::string r;
	for (size_t i = 0; i < s.size();)
	{
		bool done = false;
		if (s[i] == '&')
		{
			for (int k = 0; k < 5 && !done; ++k)
			{
				const size_t len = strlen(names[k]);
				if (s.compare(i, len, names[k]) == 0)
				{
					r += chars[k];
					i += len;
					done = true;
				}
			}
		}
		if (!done)
			r += s[i++];
	}
	return r;
}

/// The range of the text where the properties of the npc_bot (alias child VALUE dynamicAlias) are: from its element to its first child
inline bool findBotProperties(const std::string &text, unsigned int dynamicAlias, size_t &from, size_t &to, std::string &error)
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
	std::vector<CElement> elements;
	if (!listElements(text, elements))
	{
		error = "the CHILD tags of the file do not nest";
		return false;
	}
	int alias = -1;
	for (size_t i = 0; i < elements.size(); ++i)
	{
		if (elements[i].Start < found && found < elements[i].End)
			alias = (int)i;
	}
	if (alias < 0 || text.compare(elements[alias].Start, 25, "<CHILD TYPE=\"CPrimAlias\">") != 0 || elements[alias].Parent < 0)
	{
		error = "the alias does not belong to a point";
		return false;
	}
	const int bot = elements[alias].Parent;
	if (text.compare(elements[bot].Start, 25, "<CHILD TYPE=\"CPrimPoint\">") != 0 || elementClass(text, elements, bot) != "npc_bot")
	{
		error = "the alias does not belong to an npc_bot point";
		return false;
	}
	from = elements[bot].Start;
	to = elements[alias].Start;
	for (size_t i = bot + 1; i < elements.size() && elements[i].Start < elements[bot].End; ++i)
	{
		if (elements[i].Parent == bot)
		{
			to = elements[i].Start;
			break;
		}
	}
	return true;
}

/// The property of that name in [from, to): where its tag starts and where it ends (after </PROPERTY>)
inline bool findProperty(const std::string &text, size_t from, size_t to, const char *name, size_t &start, size_t &end)
{
	const std::string nameTag = std::string("<NAME>") + name + "</NAME>";
	for (size_t p = text.find("<PROPERTY ", from); p != std::string::npos && p < to; p = text.find("<PROPERTY ", p + 1))
	{
		const size_t close = text.find("</PROPERTY>", p);
		if (close == std::string::npos)
			return false;
		const size_t n = text.find("<NAME>", p);
		if (n != std::string::npos && n < close && text.compare(n, nameTag.size(), nameTag) == 0)
		{
			start = p;
			end = close + 11;
			return true;
		}
	}
	return false;
}

/// The raw (escaped) contents of the <STRING> entries of the property text
inline std::vector<std::string> propertyStrings(const std::string &property)
{
	std::vector<std::string> values;
	for (size_t p = property.find("<STRING>"); p != std::string::npos; p = property.find("<STRING>", p))
	{
		const size_t close = property.find("</STRING>", p);
		if (close == std::string::npos)
			break;
		values.push_back(property.substr(p + 8, close - p - 8));
		p = close;
	}
	return values;
}

/**
 * Write the property of the bot with these values (raw, already escaped, one <STRING> each): the property is rewritten if it
 * exists (and removed when values is empty and removeIfEmpty), added before the first child of the bot otherwise.
 */
inline void writeBotProperty(std::string &text, size_t from, size_t to, const char *type, const char *name,
	const std::vector<std::string> &values, bool removeIfEmpty)
{
	const std::string eol = text.find("\r\n") != std::string::npos ? "\r\n" : "\n";
	size_t start = 0, end = 0;
	const bool exists = findProperty(text, from, to, name, start, end);
	size_t lineStart = exists ? start : to;
	while (lineStart > 0 && (text[lineStart - 1] == ' ' || text[lineStart - 1] == '\t'))
		--lineStart;
	const std::string indent = text.substr(lineStart, (exists ? start : to) - lineStart);
	if (exists && values.empty() && removeIfEmpty)
	{
		size_t e = end;
		if (text.compare(e, 2, "\r\n") == 0)
			e += 2;
		else if (e < text.size() && text[e] == '\n')
			e += 1;
		text.erase(lineStart, e - lineStart);
		return;
	}
	if (!exists && values.empty())
		return;
	std::string block = "<PROPERTY TYPE=\"" + std::string(type) + "\">" + eol + indent + "  <NAME>" + name + "</NAME>" + eol;
	for (size_t i = 0; i < values.size(); ++i)
		block += indent + "  <STRING>" + values[i] + "</STRING>" + eol;
	block += indent + "</PROPERTY>";
	if (exists)
		text.replace(start, end - start, block);
	else
		text.insert(lineStart, indent + block + eol); // lineStart is the beginning of the line of the first child
}

/// Set the string property (the name...) of the npc_bot of that dynamic alias, in place
inline bool setBotStringInText(std::string &text, unsigned int dynamicAlias, const char *name, const std::string &value, std::string &error)
{
	size_t from = 0, to = 0;
	if (!findBotProperties(text, dynamicAlias, from, to, error))
		return false;
	std::vector<std::string> values;
	values.push_back(xmlEscape(value));
	writeBotProperty(text, from, to, "string", name, values, false);
	return true;
}

/// Set (or remove when value is empty) the "key : value" entry (just "key" when flag) of the equipment array of the npc_bot of that dynamic alias, in place
inline bool setBotEquipInText(std::string &text, unsigned int dynamicAlias, const char *key, const std::string &value, std::string &error, bool flag = false)
{
	size_t from = 0, to = 0;
	if (!findBotProperties(text, dynamicAlias, from, to, error))
		return false;
	std::vector<std::string> values;
	size_t start = 0, end = 0;
	if (findProperty(text, from, to, "equipment", start, end))
	{
		const std::vector<std::string> all = propertyStrings(text.substr(start, end - start));
		for (size_t i = 0; i < all.size(); ++i)
		{
			const std::string entry = xmlUnescape(all[i]);
			const size_t colon = entry.find(':');
			bool same = false;
			{
				size_t a = 0, b = colon == std::string::npos ? entry.size() : colon;
				while (a < b && strchr(" \t", entry[a]))
					++a;
				while (b > a && strchr(" \t", entry[b - 1]))
					--b;
				const std::string k = entry.substr(a, b - a);
				same = k.size() == strlen(key);
				for (size_t j = 0; same && j < k.size(); ++j)
					same = tolower((unsigned char)k[j]) == tolower((unsigned char)key[j]);
			}
			if (!same)
				values.push_back(all[i]);
		}
	}
	if (!value.empty())
		values.push_back(xmlEscape(flag ? std::string(key) : std::string(key) + " : " + value));
	writeBotProperty(text, from, to, "string_array", "equipment", values, true);
	return true;
}

} // namespace BuilderPrimEdit

#endif // RY_BUILDER_PRIM_EDIT_H
