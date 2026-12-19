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

#ifndef RY_BUILDER_LOCKS_FILE_H
#define RY_BUILDER_LOCKS_FILE_H

/*
 * The text of the lock file of the dev Builder (leveldesign/primitives/classicplus/builder_locks.txt), read and written with
 * the standard library only (so that it can be tested alone). One lock per line:
 *
 *   bot <alias>      a bot (builder or original file), the alias as (A:<static>:<dynamic>) or as the full number
 *   decor <id>       a decoration
 *
 * Empty lines and lines that start with # are comments; text after a # at the end of a lock line is a comment too. Lines that are
 * neither (a typo) are kept as they are and reported by parse(), never lost by a write. Untouched lines keep their text.
 * A locked object is refused every change by the builder commands; the original primitive files are never touched for a lock.
 */

#include <string>
#include <vector>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace BuilderLocksFile
{

/// "(A:s:d)" in its canonical form (numbers without leading zeros), false if text is not that form
inline bool canonicalAlias(const std::string &text, std::string &canon)
{
	unsigned s = 0, d = 0;
	int n = 0;
	if (sscanf(text.c_str(), "(A:%u:%u)%n", &s, &d, &n) != 2 || n == 0 || (size_t)n != text.size())
		return false;
	char buffer[64];
	snprintf(buffer, sizeof(buffer), "(A:%u:%u)", s, d);
	canon = buffer;
	return true;
}

/// A decimal number (no sign, no spaces), false if text is not one
inline bool parseNumber(const std::string &text, uint32_t &value)
{
	if (text.empty() || text.find_first_not_of("0123456789") != std::string::npos || text.size() > 10)
		return false;
	const unsigned long long v = strtoull(text.c_str(), NULL, 10);
	if (v == 0 || v > 0xffffffffULL)
		return false;
	value = (uint32_t)v;
	return true;
}

class CLockFile
{
public:
	/// Read the text of a file (replaces what the object had). Returns the lines that could not be read in errors ("line N: reason").
	void parse(const std::string &text, std::vector<std::string> *errors = NULL)
	{
		_Lines.clear();
		size_t pos = 0;
		unsigned number = 0;
		while (pos < text.size())
		{
			size_t eol = text.find('\n', pos);
			if (eol == std::string::npos)
				eol = text.size();
			std::string raw = text.substr(pos, eol - pos);
			if (!raw.empty() && raw[raw.size() - 1] == '\r')
				raw.resize(raw.size() - 1);
			pos = eol + 1;
			++number;

			SLine line;
			line.Raw = raw;
			line.IsLock = false;
			line.IsBot = false;
			line.Number = 0;
			const size_t first = raw.find_first_not_of(" \t");
			if (first != std::string::npos && raw[first] != '#')
			{
				std::string error;
				if (parseLine(raw, line, error))
				{
					line.IsLock = true;
				}
				else if (errors)
				{
					char n[32];
					snprintf(n, sizeof(n), "line %u: ", number);
					errors->push_back(std::string(n) + error);
				}
			}
			_Lines.push_back(line);
		}
	}

	/// The text of the file: the untouched lines as they were
	std::string write() const
	{
		std::string out;
		for (size_t i = 0; i < _Lines.size(); ++i)
		{
			out += _Lines[i].Raw;
			out += "\n";
		}
		return out;
	}

	/// A header comment for a file that does not exist yet
	void startNew()
	{
		_Lines.clear();
		SLine line;
		line.IsLock = false;
		line.IsBot = false;
		line.Number = 0;
		line.Raw = "# Classic+ Builder locks: a locked bot or decoration is refused every change by the builder commands. One per line:";
		_Lines.push_back(line);
		line.Raw = "# bot (A:<static>:<dynamic>)   or   bot <full alias number>   or   decor <id>";
		_Lines.push_back(line);
	}

	size_t numLocks() const
	{
		size_t n = 0;
		for (size_t i = 0; i < _Lines.size(); ++i)
			n += _Lines[i].IsLock ? 1 : 0;
		return n;
	}

	/// alias: the canonical "(A:s:d)" of the bot (see canonicalAlias), full: its full alias number (0 if unknown)
	bool isBotLocked(const std::string &alias, uint32_t full) const { return findBot(alias, full) >= 0; }
	bool isDecorLocked(uint32_t id) const { return findDecor(id) >= 0; }

	/// false if it was locked already
	bool lockBot(const std::string &alias, uint32_t full)
	{
		if (findBot(alias, full) >= 0)
			return false;
		SLine line;
		line.IsLock = true;
		line.IsBot = true;
		line.Number = full;
		line.Alias = alias;
		line.Raw = "bot " + alias;
		_Lines.push_back(line);
		return true;
	}

	bool lockDecor(uint32_t id)
	{
		if (findDecor(id) >= 0)
			return false;
		SLine line;
		line.IsLock = true;
		line.IsBot = false;
		line.Number = id;
		char buffer[32];
		snprintf(buffer, sizeof(buffer), "decor %u", (unsigned)id);
		line.Raw = buffer;
		_Lines.push_back(line);
		return true;
	}

	/// false if it was not locked; removes every line of that bot
	bool unlockBot(const std::string &alias, uint32_t full)
	{
		bool any = false;
		for (int i = findBot(alias, full); i >= 0; i = findBot(alias, full))
		{
			_Lines.erase(_Lines.begin() + i);
			any = true;
		}
		return any;
	}

	bool unlockDecor(uint32_t id)
	{
		bool any = false;
		for (int i = findDecor(id); i >= 0; i = findDecor(id))
		{
			_Lines.erase(_Lines.begin() + i);
			any = true;
		}
		return any;
	}

private:
	struct SLine
	{
		std::string Raw;
		bool IsLock;
		bool IsBot;
		uint32_t Number; // the full alias of a bot given as a number, the id of a decoration
		std::string Alias; // the canonical (A:s:d) of a bot given in that form
	};

	static bool parseLine(const std::string &raw, SLine &line, std::string &error)
	{
		std::string text = raw;
		const size_t hash = text.find('#');
		if (hash != std::string::npos)
			text.resize(hash);
		std::vector<std::string> f;
		size_t pos = 0;
		while (pos < text.size())
		{
			while (pos < text.size() && (text[pos] == ' ' || text[pos] == '\t' || text[pos] == '\r'))
				++pos;
			const size_t start = pos;
			while (pos < text.size() && text[pos] != ' ' && text[pos] != '\t' && text[pos] != '\r')
				++pos;
			if (pos > start)
				f.push_back(text.substr(start, pos - start));
		}
		if (f.size() != 2)
		{
			error = "expected 'bot <alias>' or 'decor <id>'";
			return false;
		}
		if (f[0] == "bot")
		{
			line.IsBot = true;
			if (canonicalAlias(f[1], line.Alias))
			{
				line.Number = 0;
				return true;
			}
			line.Alias.clear();
			if (parseNumber(f[1], line.Number))
				return true;
			error = "bad bot alias '" + f[1] + "'";
			return false;
		}
		if (f[0] == "decor")
		{
			line.IsBot = false;
			if (parseNumber(f[1], line.Number))
				return true;
			error = "bad decoration id '" + f[1] + "'";
			return false;
		}
		error = "unknown kind '" + f[0] + "' (bot or decor)";
		return false;
	}

	int findBot(const std::string &alias, uint32_t full) const
	{
		for (size_t i = 0; i < _Lines.size(); ++i)
		{
			const SLine &l = _Lines[i];
			if (!l.IsLock || !l.IsBot)
				continue;
			if ((!l.Alias.empty() && l.Alias == alias) || (l.Alias.empty() && full != 0 && l.Number == full))
				return (int)i;
		}
		return -1;
	}

	int findDecor(uint32_t id) const
	{
		for (size_t i = 0; i < _Lines.size(); ++i)
			if (_Lines[i].IsLock && !_Lines[i].IsBot && _Lines[i].Number == id)
				return (int)i;
		return -1;
	}

	std::vector<SLine> _Lines;
};

} // namespace BuilderLocksFile

#endif // RY_BUILDER_LOCKS_FILE_H
