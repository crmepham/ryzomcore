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

#ifndef RY_BUILDER_DECOR_FILE_H
#define RY_BUILDER_DECOR_FILE_H

/*
 * The text of a decoration file (leveldesign/primitives/classicplus/decor_<region>.txt), read and written with the standard
 * library only (so that it can be tested alone). One decoration per line:
 *
 *   <id> <sheet> <x> <y> <z> <yaw> <pitch> <roll> <scale> <color>
 *
 * id: unique number (unique in the whole shard), sheet: item sheet with its extension (icfsl.sitem), x y z in meters, angles
 * in degrees, scale 1 = the size of the shape, color the item colour index 0..7 or -1 for the default. Empty lines and lines
 * that start with # are comments; text after a # at the end of a decoration line is a comment too. Lines that are neither
 * (a typo) are kept as they are and reported by parse(), never lost by a write.
 * An untouched decoration keeps its line exactly as it was; a changed one is rewritten in place; a new one goes at the end.
 */

#include <string>
#include <vector>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace BuilderDecorFile
{

struct SEntry
{
	SEntry() : Id(0), X(0.f), Y(0.f), Z(0.f), Yaw(0.f), Pitch(0.f), Roll(0.f), Scale(1.f), Color(-1) {}

	uint32_t Id;
	std::string Sheet;
	float X, Y, Z;
	float Yaw, Pitch, Roll;
	float Scale;
	int Color;

	bool operator==(const SEntry &o) const
	{
		return Id == o.Id && Sheet == o.Sheet && X == o.X && Y == o.Y && Z == o.Z && Yaw == o.Yaw && Pitch == o.Pitch && Roll == o.Roll
			&& Scale == o.Scale && Color == o.Color;
	}
};

/// The decoration of a line without comment, false if the line is not one (the reason in error)
inline bool parseLine(const std::string &line, SEntry &entry, std::string &error)
{
	std::string text = line;
	const size_t hash = text.find('#');
	if (hash != std::string::npos)
		text.resize(hash);
	// the fields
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
	if (f.size() != 10)
	{
		error = "expected 10 fields (id sheet x y z yaw pitch roll scale color)";
		return false;
	}
	char *end = NULL;
	const unsigned long id = strtoul(f[0].c_str(), &end, 10);
	if (f[0].empty() || *end != 0 || id == 0 || id > 0xffffffffUL)
	{
		error = "bad id '" + f[0] + "'";
		return false;
	}
	float v[7];
	for (int i = 0; i < 7; ++i)
	{
		const std::string &t = f[2 + i];
		v[i] = (float)strtod(t.c_str(), &end);
		if (t.empty() || *end != 0 || v[i] != v[i] || v[i] > 1e8f || v[i] < -1e8f)
		{
			error = "bad number '" + t + "'";
			return false;
		}
	}
	const long color = strtol(f[9].c_str(), &end, 10);
	if (*end != 0 || color < -1 || color > 7)
	{
		error = "bad color '" + f[9] + "' (-1 or 0..7)";
		return false;
	}
	entry.Id = (uint32_t)id;
	entry.Sheet = f[1];
	entry.X = v[0];
	entry.Y = v[1];
	entry.Z = v[2];
	entry.Yaw = v[3];
	entry.Pitch = v[4];
	entry.Roll = v[5];
	entry.Scale = v[6];
	entry.Color = (int)color;
	return true;
}

inline std::string formatLine(const SEntry &e)
{
	char buffer[512];
	snprintf(buffer, sizeof(buffer), "%u %s %.3f %.3f %.3f %.2f %.2f %.2f %.3f %d", (unsigned)e.Id, e.Sheet.c_str(), e.X, e.Y, e.Z, e.Yaw,
		e.Pitch, e.Roll, e.Scale, e.Color);
	return buffer;
}

class CDecorFile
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
			const bool last = eol == std::string::npos;
			if (last)
				eol = text.size();
			std::string raw = text.substr(pos, eol - pos);
			if (!raw.empty() && raw[raw.size() - 1] == '\r')
				raw.resize(raw.size() - 1);
			pos = eol + 1;
			++number;

			SLine line;
			line.Raw = raw;
			line.IsEntry = false;
			const size_t first = raw.find_first_not_of(" \t");
			if (first != std::string::npos && raw[first] != '#')
			{
				std::string error;
				if (parseLine(raw, line.Entry, error))
					line.IsEntry = true;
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
		line.IsEntry = false;
		line.Raw = "# Classic+ decorations (item models placed with the Builder). One per line:";
		_Lines.push_back(line);
		line.Raw = "# id sheet x y z yaw pitch roll scale color   (meters, degrees, color -1 or 0..7)";
		_Lines.push_back(line);
	}

	size_t numEntries() const
	{
		size_t n = 0;
		for (size_t i = 0; i < _Lines.size(); ++i)
			n += _Lines[i].IsEntry ? 1 : 0;
		return n;
	}

	std::vector<SEntry> entries() const
	{
		std::vector<SEntry> r;
		for (size_t i = 0; i < _Lines.size(); ++i)
			if (_Lines[i].IsEntry)
				r.push_back(_Lines[i].Entry);
		return r;
	}

	const SEntry *find(uint32_t id) const
	{
		for (size_t i = 0; i < _Lines.size(); ++i)
			if (_Lines[i].IsEntry && _Lines[i].Entry.Id == id)
				return &_Lines[i].Entry;
		return NULL;
	}

	/// false if the id exists already
	bool add(const SEntry &e)
	{
		if (find(e.Id))
			return false;
		SLine line;
		line.IsEntry = true;
		line.Entry = e;
		line.Raw = formatLine(e);
		_Lines.push_back(line);
		return true;
	}

	/// Replace the decoration of that id; false if there is none. A line that does not change keeps its text.
	bool update(const SEntry &e)
	{
		for (size_t i = 0; i < _Lines.size(); ++i)
		{
			if (_Lines[i].IsEntry && _Lines[i].Entry.Id == e.Id)
			{
				if (!(_Lines[i].Entry == e))
				{
					_Lines[i].Entry = e;
					_Lines[i].Raw = formatLine(e);
				}
				return true;
			}
		}
		return false;
	}

	bool remove(uint32_t id)
	{
		for (size_t i = 0; i < _Lines.size(); ++i)
		{
			if (_Lines[i].IsEntry && _Lines[i].Entry.Id == id)
			{
				_Lines.erase(_Lines.begin() + i);
				return true;
			}
		}
		return false;
	}

private:
	struct SLine
	{
		std::string Raw;
		bool IsEntry;
		SEntry Entry;
	};
	std::vector<SLine> _Lines;
};

} // namespace BuilderDecorFile

#endif // RY_BUILDER_DECOR_FILE_H
